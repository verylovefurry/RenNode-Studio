#include "Media.h"

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmsystem.h>
#include <propvarutil.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>

#include "App.h"
#include "Utf.h"

namespace {

constexpr DWORD kSampleRate = 44100;
constexpr WORD kChannels = 2;
constexpr WORD kBitsPerSample = 16;
constexpr size_t kMixChunkFrames = 1024;  // ~23.2 ms per buffer
constexpr int kNumWaveBuffers = 4;
constexpr size_t kMaxCacheBytes = 24u * 1024u * 1024u;  // 24 MiB LRU audio cache

constexpr DWORD kAllStreams = static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS);
constexpr DWORD kAnyStream = static_cast<DWORD>(MF_SOURCE_READER_ANY_STREAM);
constexpr DWORD kFirstAudio = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
constexpr DWORD kFirstVideo = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
constexpr DWORD kMediaSource = static_cast<DWORD>(MF_SOURCE_READER_MEDIASOURCE);

template <class T>
void SafeRelease(T*& p) {
  if (p) {
    p->Release();
    p = nullptr;
  }
}

uint16_t ReadLE16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}
uint32_t ReadLE32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
uint64_t ReadLE64(const uint8_t* p) {
  return static_cast<uint64_t>(ReadLE32(p)) | (static_cast<uint64_t>(ReadLE32(p + 4)) << 32);
}

// ---------------------------------------------------------------------------------------------------
// Native Ogg (Opus / Vorbis) -> in-memory WebM (Matroska) remuxer.
// Windows Media Foundation has built-in WebM/Matroska container + Opus/Vorbis decoders,
// but lacks a registered Ogg byte-stream handler for .ogg / .opus files.

void EbmlWriteId(std::vector<uint8_t>& out, uint32_t id) {
  if (id > 0xFFFFFFu) out.push_back(static_cast<uint8_t>((id >> 24) & 0xFFu));
  if (id > 0xFFFFu) out.push_back(static_cast<uint8_t>((id >> 16) & 0xFFu));
  if (id > 0xFFu) out.push_back(static_cast<uint8_t>((id >> 8) & 0xFFu));
  out.push_back(static_cast<uint8_t>(id & 0xFFu));
}

void EbmlWriteSize(std::vector<uint8_t>& out, uint64_t sz) {
  if (sz < 0x7Fu) {
    out.push_back(static_cast<uint8_t>(0x80u | sz));
  } else if (sz < 0x3FFFu) {
    out.push_back(static_cast<uint8_t>(0x40u | ((sz >> 8) & 0x3Fu)));
    out.push_back(static_cast<uint8_t>(sz & 0xFFu));
  } else if (sz < 0x1FFFFFu) {
    out.push_back(static_cast<uint8_t>(0x20u | ((sz >> 16) & 0x1Fu)));
    out.push_back(static_cast<uint8_t>((sz >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>(sz & 0xFFu));
  } else if (sz < 0x0FFFFFFFu) {
    out.push_back(static_cast<uint8_t>(0x10u | ((sz >> 24) & 0x0Fu)));
    out.push_back(static_cast<uint8_t>((sz >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((sz >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>(sz & 0xFFu));
  } else {
    uint64_t v = 0x0100000000000000ULL | (sz & 0x00FFFFFFFFFFFFFFULL);
    for (int i = 7; i >= 0; --i) out.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFFu));
  }
}

void EbmlWriteUint(std::vector<uint8_t>& out, uint32_t id, uint64_t val) {
  EbmlWriteId(out, id);
  uint8_t buf[8];
  int len = 0;
  do {
    buf[len++] = static_cast<uint8_t>(val & 0xFFu);
    val >>= 8;
  } while (val > 0);
  EbmlWriteSize(out, static_cast<uint64_t>(len));
  for (int i = len - 1; i >= 0; --i) out.push_back(buf[i]);
}

void EbmlWriteFloat64(std::vector<uint8_t>& out, uint32_t id, double val) {
  EbmlWriteId(out, id);
  EbmlWriteSize(out, 8);
  uint64_t bits = 0;
  std::memcpy(&bits, &val, sizeof(bits));
  for (int i = 7; i >= 0; --i) out.push_back(static_cast<uint8_t>((bits >> (i * 8)) & 0xFFu));
}

void EbmlWriteBytes(std::vector<uint8_t>& out, uint32_t id, const void* data, size_t len) {
  EbmlWriteId(out, id);
  EbmlWriteSize(out, static_cast<uint64_t>(len));
  const auto* p = static_cast<const uint8_t*>(data);
  out.insert(out.end(), p, p + len);
}

void EbmlWriteStr(std::vector<uint8_t>& out, uint32_t id, const char* s) {
  EbmlWriteBytes(out, id, s, std::strlen(s));
}

void EbmlWriteMaster(std::vector<uint8_t>& out, uint32_t id, const std::vector<uint8_t>& body) {
  EbmlWriteBytes(out, id, body.data(), body.size());
}

void AppendXiphLaceSize(std::vector<uint8_t>& out, size_t len) {
  while (len >= 255) {
    out.push_back(255);
    len -= 255;
  }
  out.push_back(static_cast<uint8_t>(len));
}

bool RemuxOggToWebm(const std::wstring& path, std::vector<uint8_t>& outWebm) {
  outWebm.clear();
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) return false;
  std::streamsize sz = f.tellg();
  if (sz < 32 || sz > 128 * 1024 * 1024) return false;
  std::vector<uint8_t> raw(static_cast<size_t>(sz));
  f.seekg(0);
  if (!f.read(reinterpret_cast<char*>(raw.data()), sz)) return false;
  if (std::memcmp(raw.data(), "OggS", 4) != 0) return false;

  struct OggPkt {
    std::vector<uint8_t> data;
    uint64_t granule = 0;
  };
  std::vector<OggPkt> pkts;
  std::vector<uint8_t> cur;
  bool hasSerial = false;
  uint32_t targetSerial = 0;
  uint64_t prevGranule = 0;

  size_t pos = 0;
  while (pos + 27 <= raw.size()) {
    if (std::memcmp(raw.data() + pos, "OggS", 4) != 0) {
      ++pos;
      continue;
    }
    uint8_t ver = raw[pos + 4];
    uint8_t htype = raw[pos + 5];
    uint64_t granule = ReadLE64(raw.data() + pos + 6);
    uint32_t serial = ReadLE32(raw.data() + pos + 14);
    uint8_t nSegs = raw[pos + 26];
    if (ver != 0 || pos + 27 + nSegs > raw.size()) break;

    size_t payloadSize = 0;
    for (size_t i = 0; i < nSegs; ++i) payloadSize += raw[pos + 27 + i];
    size_t payloadOff = pos + 27 + nSegs;
    if (payloadOff + payloadSize > raw.size()) break;

    if (!hasSerial) {
      hasSerial = true;
      targetSerial = serial;
    }

    if (serial == targetSerial) {
      if ((htype & 0x01u) == 0 && !cur.empty()) cur.clear();
      size_t startIdx = pkts.size();
      size_t pOff = payloadOff;
      for (size_t i = 0; i < nSegs; ++i) {
        uint8_t seg = raw[pos + 27 + i];
        if (seg > 0) {
          cur.insert(cur.end(), raw.data() + pOff, raw.data() + pOff + seg);
          pOff += seg;
        }
        if (seg < 255) {
          pkts.push_back({std::move(cur), prevGranule});
          cur.clear();
        }
      }
      size_t pageCount = pkts.size() - startIdx;
      if (granule != UINT64_MAX && pageCount > 0) {
        if (granule >= prevGranule) {
          uint64_t delta = granule - prevGranule;
          for (size_t k = 0; k < pageCount; ++k) {
            pkts[startIdx + k].granule = prevGranule + (delta * k) / pageCount;
          }
        }
        prevGranule = granule;
      }
      if (htype & 0x04u) break;  // EOS for primary logical stream
    }
    pos = payloadOff + payloadSize;
  }

  if (pkts.size() < 3) return false;

  bool isOpus = pkts[0].data.size() >= 19 && std::memcmp(pkts[0].data.data(), "OpusHead", 8) == 0;
  bool isVorbis = pkts[0].data.size() >= 30 && pkts[0].data[0] == 1 &&
                  std::memcmp(pkts[0].data.data() + 1, "vorbis", 6) == 0;
  if (!isOpus && !isVorbis) return false;

  uint32_t channels = 2;
  uint32_t sampleRate = 48000;
  uint64_t granuleRate = 48000;
  uint64_t codecDelayNs = 0;
  std::vector<uint8_t> codecPrivate;
  size_t firstAudioPkt = 0;

  if (isOpus) {
    channels = std::max<uint32_t>(1, pkts[0].data[9]);
    uint16_t preSkip = ReadLE16(pkts[0].data.data() + 10);
    sampleRate = 48000;
    granuleRate = 48000;
    codecDelayNs = static_cast<uint64_t>(preSkip) * 1000000000ULL / 48000ULL;
    codecPrivate = pkts[0].data;
    firstAudioPkt = 2;  // skip OpusHead + OpusTags
  } else {
    if (pkts.size() < 4) return false;
    channels = std::max<uint32_t>(1, pkts[0].data[11]);
    sampleRate = ReadLE32(pkts[0].data.data() + 12);
    if (sampleRate == 0) return false;
    granuleRate = sampleRate;
    // Matroska A_VORBIS CodecPrivate: [0x02][xiph(pkt0)][xiph(pkt1)][pkt0][pkt1][pkt2]
    codecPrivate.push_back(2);
    AppendXiphLaceSize(codecPrivate, pkts[0].data.size());
    AppendXiphLaceSize(codecPrivate, pkts[1].data.size());
    codecPrivate.insert(codecPrivate.end(), pkts[0].data.begin(), pkts[0].data.end());
    codecPrivate.insert(codecPrivate.end(), pkts[1].data.begin(), pkts[1].data.end());
    codecPrivate.insert(codecPrivate.end(), pkts[2].data.begin(), pkts[2].data.end());
    firstAudioPkt = 3;  // skip ident + comment + setup
  }

  if (firstAudioPkt >= pkts.size()) return false;

  double totalMs = (prevGranule > 0) ? (static_cast<double>(prevGranule) * 1000.0 / static_cast<double>(granuleRate)) : 1000.0;

  // EBML Header
  std::vector<uint8_t> ebml;
  EbmlWriteUint(ebml, 0x4286, 1);         // EBMLVersion
  EbmlWriteUint(ebml, 0x42F7, 1);         // EBMLReadVersion
  EbmlWriteUint(ebml, 0x42F2, 4);         // EBMLMaxIDLength
  EbmlWriteUint(ebml, 0x42F3, 8);         // EBMLMaxSizeLength
  EbmlWriteStr(ebml, 0x4282, "webm");     // DocType
  EbmlWriteUint(ebml, 0x4287, 4);         // DocTypeVersion
  EbmlWriteUint(ebml, 0x4285, 2);         // DocTypeReadVersion

  // Segment -> Info
  std::vector<uint8_t> info;
  EbmlWriteUint(info, 0x2AD7B1, 1000000);  // TimestampScale = 1ms
  EbmlWriteFloat64(info, 0x4489, totalMs); // Duration

  // Segment -> Tracks -> TrackEntry -> Audio
  std::vector<uint8_t> audioEl;
  EbmlWriteFloat64(audioEl, 0xB5, static_cast<double>(sampleRate));  // SamplingFrequency
  EbmlWriteUint(audioEl, 0x9F, channels);                            // Channels

  std::vector<uint8_t> trackEntry;
  EbmlWriteUint(trackEntry, 0xD7, 1);                                // TrackNumber
  EbmlWriteUint(trackEntry, 0x73C5, 1);                              // TrackUID
  EbmlWriteUint(trackEntry, 0x83, 2);                                // TrackType = audio
  EbmlWriteStr(trackEntry, 0x86, isOpus ? "A_OPUS" : "A_VORBIS");    // CodecID
  EbmlWriteBytes(trackEntry, 0x63A2, codecPrivate.data(), codecPrivate.size());  // CodecPrivate
  if (isOpus) {
    EbmlWriteUint(trackEntry, 0x56AA, codecDelayNs);                 // CodecDelay
    EbmlWriteUint(trackEntry, 0x56BB, 80000000ULL);                  // SeekPreRoll (80ms)
  }
  EbmlWriteMaster(trackEntry, 0xE1, audioEl);

  std::vector<uint8_t> tracks;
  EbmlWriteMaster(tracks, 0xAE, trackEntry);

  // Segment body
  std::vector<uint8_t> seg;
  seg.reserve(raw.size() + 4096);
  EbmlWriteMaster(seg, 0x1549A966, info);
  EbmlWriteMaster(seg, 0x1654AE6B, tracks);

  // Clusters (split every 10s so relative 16-bit signed block timestamp never overflows)
  std::vector<uint8_t> cluster;
  bool clusterOpen = false;
  uint64_t clusterStartMs = 0;
  auto flushCluster = [&]() {
    if (!clusterOpen) return;
    EbmlWriteMaster(seg, 0x1F43B675, cluster);
    cluster.clear();
    clusterOpen = false;
  };

  for (size_t i = firstAudioPkt; i < pkts.size(); ++i) {
    if (pkts[i].data.empty()) continue;
    uint64_t pktMs = (pkts[i].granule * 1000ULL) / granuleRate;
    if (!clusterOpen || pktMs < clusterStartMs || pktMs - clusterStartMs >= 10000ULL) {
      flushCluster();
      clusterStartMs = pktMs;
      EbmlWriteUint(cluster, 0xE7, clusterStartMs);  // Cluster Timestamp
      clusterOpen = true;
    }
    int16_t relMs = static_cast<int16_t>(std::min<uint64_t>(pktMs - clusterStartMs, 32767ULL));
    std::vector<uint8_t> block;
    block.reserve(4 + pkts[i].data.size());
    block.push_back(0x81);  // Track 1 VINT
    block.push_back(static_cast<uint8_t>((static_cast<uint16_t>(relMs) >> 8) & 0xFFu));
    block.push_back(static_cast<uint8_t>(static_cast<uint16_t>(relMs) & 0xFFu));
    block.push_back(0x80);  // Keyframe flag
    block.insert(block.end(), pkts[i].data.begin(), pkts[i].data.end());
    EbmlWriteBytes(cluster, 0xA3, block.data(), block.size());  // SimpleBlock
  }
  flushCluster();

  outWebm.reserve(ebml.size() + seg.size() + 32);
  EbmlWriteMaster(outWebm, 0x1A45DFA3, ebml);
  EbmlWriteMaster(outWebm, 0x18538067, seg);
  return true;
}

bool CreateReaderFromMemoryWebm(const std::vector<uint8_t>& webm, IMFSourceReader*& readerOut) {
  readerOut = nullptr;
  if (webm.empty()) return false;
  IStream* mem = nullptr;
  if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &mem)) || !mem) return false;
  ULONG written = 0;
  HRESULT hr = mem->Write(webm.data(), static_cast<ULONG>(webm.size()), &written);
  if (FAILED(hr) || written != webm.size()) {
    SafeRelease(mem);
    return false;
  }
  LARGE_INTEGER zero{};
  mem->Seek(zero, STREAM_SEEK_SET, nullptr);

  IMFByteStream* bs = nullptr;
  hr = MFCreateMFByteStreamOnStream(mem, &bs);
  SafeRelease(mem);
  if (FAILED(hr) || !bs) return false;

  IMFAttributes* bsa = nullptr;
  if (SUCCEEDED(bs->QueryInterface(IID_PPV_ARGS(&bsa))) && bsa) {
    bsa->SetString(MF_BYTESTREAM_CONTENT_TYPE, L"audio/webm");
    bsa->SetString(MF_BYTESTREAM_ORIGIN_NAME, L"audio.webm");
    SafeRelease(bsa);
  }

  hr = MFCreateSourceReaderFromByteStream(bs, nullptr, &readerOut);
  SafeRelease(bs);
  return SUCCEEDED(hr) && readerOut != nullptr;
}

// Fallback uncompressed PCM/IEEE-float WAV decoder (in case Media Foundation rejects a custom WAV).
bool DecodeWavFallback(const std::wstring& path, DecodedPcm& out, size_t maxSeconds) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) return false;
  std::streamsize sz = f.tellg();
  if (sz < 44 || sz > 256 * 1024 * 1024) return false;
  std::vector<uint8_t> buf(static_cast<size_t>(sz));
  f.seekg(0);
  if (!f.read(reinterpret_cast<char*>(buf.data()), sz)) return false;
  if (std::memcmp(buf.data(), "RIFF", 4) != 0 || std::memcmp(buf.data() + 8, "WAVE", 4) != 0) return false;

  uint16_t fmtTag = 0, ch = 0, bps = 0;
  uint32_t rate = 0;
  const uint8_t* dataPtr = nullptr;
  size_t dataSize = 0;
  size_t pos = 12;
  while (pos + 8 <= buf.size()) {
    uint32_t csz = ReadLE32(buf.data() + pos + 4);
    if (pos + 8 + csz > buf.size()) break;
    if (std::memcmp(buf.data() + pos, "fmt ", 4) == 0 && csz >= 16) {
      fmtTag = ReadLE16(buf.data() + pos + 8);
      ch = ReadLE16(buf.data() + pos + 10);
      rate = ReadLE32(buf.data() + pos + 12);
      bps = ReadLE16(buf.data() + pos + 22);
    } else if (std::memcmp(buf.data() + pos, "data", 4) == 0) {
      dataPtr = buf.data() + pos + 8;
      dataSize = csz;
    }
    pos += 8 + csz + (csz & 1u);
  }
  if (!dataPtr || !rate || (ch != 1 && ch != 2) || (fmtTag != 1 && fmtTag != 3)) return false;
  size_t bytesPerSample = bps / 8;
  if (bytesPerSample == 0 || (fmtTag == 1 && bps != 8 && bps != 16 && bps != 24) || (fmtTag == 3 && bps != 32)) return false;
  size_t srcFrames = dataSize / (bytesPerSample * ch);
  if (srcFrames == 0) return false;

  auto sampleAt = [&](size_t frame, int c) -> float {
    const uint8_t* p = dataPtr + (frame * ch + static_cast<size_t>(std::min(c, static_cast<int>(ch) - 1))) * bytesPerSample;
    if (fmtTag == 3) {
      float fv = 0;
      std::memcpy(&fv, p, 4);
      return std::clamp(fv, -1.0f, 1.0f);
    }
    if (bps == 8) return (static_cast<int>(p[0]) - 128) / 128.0f;
    if (bps == 16) {
      int16_t v = static_cast<int16_t>(ReadLE16(p));
      return v / 32768.0f;
    }
    int32_t v = static_cast<int32_t>(p[0]) | (static_cast<int32_t>(p[1]) << 8) | (static_cast<int32_t>(p[2]) << 16);
    if (v & 0x800000) v |= ~0xFFFFFF;
    return v / 8388608.0f;
  };

  size_t dstFrames = static_cast<size_t>(std::llround(static_cast<double>(srcFrames) * kSampleRate / rate));
  dstFrames = std::min(dstFrames, maxSeconds * kSampleRate);
  out.samples.resize(dstFrames * 2);
  double ratio = static_cast<double>(rate) / kSampleRate;
  for (size_t i = 0; i < dstFrames; ++i) {
    double s = i * ratio;
    size_t idx = std::min(srcFrames - 1, static_cast<size_t>(s));
    float l = sampleAt(idx, 0);
    float r = sampleAt(idx, 1);
    out.samples[i * 2] = static_cast<int16_t>(std::clamp(static_cast<int>(std::lround(l * 32767.0f)), -32768, 32767));
    out.samples[i * 2 + 1] = static_cast<int16_t>(std::clamp(static_cast<int>(std::lround(r * 32767.0f)), -32768, 32767));
  }
  out.durationSec = static_cast<double>(dstFrames) / kSampleRate;
  return true;
}

bool ConfigurePcmOutput(IMFSourceReader* reader, DWORD streamIndex) {
  IMFMediaType* partial = nullptr;
  if (FAILED(MFCreateMediaType(&partial))) return false;
  partial->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
  partial->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
  partial->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kSampleRate);
  partial->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, kChannels);
  partial->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, kBitsPerSample);
  HRESULT hr = reader->SetCurrentMediaType(streamIndex, nullptr, partial);
  SafeRelease(partial);
  if (SUCCEEDED(hr)) return true;

  // Fallback 1: let MF choose integer PCM rate/channels/bits, then we resample/upmix ourselves.
  if (FAILED(MFCreateMediaType(&partial))) return false;
  partial->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
  partial->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
  hr = reader->SetCurrentMediaType(streamIndex, nullptr, partial);
  SafeRelease(partial);
  if (SUCCEEDED(hr)) return true;

  // Fallback 2: accept IEEE 32-bit float output (some MFTs like Opus/Vorbis prefer float).
  if (FAILED(MFCreateMediaType(&partial))) return false;
  partial->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
  partial->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
  hr = reader->SetCurrentMediaType(streamIndex, nullptr, partial);
  SafeRelease(partial);
  return SUCCEEDED(hr);
}

void QueryAudioFormat(IMFSourceReader* reader, DWORD streamIndex, UINT32& rate, UINT32& ch, UINT32& bps, bool& isFloat) {
  IMFMediaType* curType = nullptr;
  if (SUCCEEDED(reader->GetCurrentMediaType(streamIndex, &curType)) && curType) {
    curType->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
    curType->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &ch);
    curType->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bps);
    GUID sub = GUID_NULL;
    if (SUCCEEDED(curType->GetGUID(MF_MT_SUBTYPE, &sub))) {
      isFloat = (sub == MFAudioFormat_Float);
    }
    SafeRelease(curType);
  }
}

void AppendResampledPcm(const uint8_t* data, DWORD bytes, UINT32 srcRate, UINT32 srcCh, UINT32 srcBps, bool isFloat, std::vector<int16_t>& dst) {
  if (!data || !bytes || !srcRate || !srcCh) return;
  if (isFloat && srcBps != 32) return;
  if (!isFloat && srcBps != 16 && srcBps != 8 && srcBps != 32) return;
  size_t stride = (srcBps / 8) * srcCh;
  size_t srcFrames = bytes / stride;
  if (srcFrames == 0) return;

  if (!isFloat && srcRate == kSampleRate && srcCh == kChannels && srcBps == 16) {
    size_t old = dst.size();
    dst.resize(old + srcFrames * 2);
    std::memcpy(dst.data() + old, data, srcFrames * 4);
    return;
  }

  auto readS16 = [&](size_t frame, UINT32 c) -> int16_t {
    const uint8_t* p = data + (frame * srcCh + std::min(c, srcCh - 1)) * (srcBps / 8);
    if (isFloat) {
      float fv = 0.0f;
      std::memcpy(&fv, p, 4);
      fv = std::clamp(fv, -1.0f, 1.0f);
      return static_cast<int16_t>(std::clamp(static_cast<int>(std::lround(fv * 32767.0f)), -32768, 32767));
    }
    if (srcBps == 16) return static_cast<int16_t>(ReadLE16(p));
    if (srcBps == 8) return static_cast<int16_t>((static_cast<int>(p[0]) - 128) << 8);
    int32_t v = static_cast<int32_t>(ReadLE32(p));
    return static_cast<int16_t>(v >> 16);
  };

  size_t outFrames = static_cast<size_t>(std::max<long long>(1LL, std::llround(static_cast<double>(srcFrames) * kSampleRate / srcRate)));
  size_t old = dst.size();
  dst.resize(old + outFrames * 2);
  double ratio = static_cast<double>(srcRate) / kSampleRate;
  for (size_t i = 0; i < outFrames; ++i) {
    size_t idx = std::min(srcFrames - 1, static_cast<size_t>(i * ratio));
    dst[old + i * 2] = readS16(idx, 0);
    dst[old + i * 2 + 1] = readS16(idx, 1);
  }
}

bool QueryDurationSec(IMFSourceReader* reader, double& outSec) {
  PROPVARIANT var;
  PropVariantInit(&var);
  HRESULT hr = reader->GetPresentationAttribute(kMediaSource, MF_PD_DURATION, &var);
  bool ok = false;
  if (SUCCEEDED(hr)) {
    if (var.vt == VT_UI8) {
      outSec = static_cast<double>(var.uhVal.QuadPart) / 10000000.0;
      ok = true;
    } else if (var.vt == VT_I8 && var.hVal.QuadPart >= 0) {
      outSec = static_cast<double>(var.hVal.QuadPart) / 10000000.0;
      ok = true;
    }
  }
  PropVariantClear(&var);
  return ok;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------
// MediaRuntime

MediaRuntime::MediaRuntime() { ok_ = SUCCEEDED(MFStartup(MF_VERSION)); }
MediaRuntime::~MediaRuntime() {
  if (ok_) MFShutdown();
}

// ---------------------------------------------------------------------------------------------------
// Audio decoding

bool DecodeAudioFilePcm(const std::wstring& path, DecodedPcm& out, std::wstring& error, size_t maxSeconds) {
  out.samples.clear();
  out.durationSec = 0.0;
  error.clear();

  IMFSourceReader* reader = nullptr;
  HRESULT hr = MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader);
  if (FAILED(hr) || !reader) {
    std::vector<uint8_t> webmBuf;
    if (RemuxOggToWebm(path, webmBuf)) {
      CreateReaderFromMemoryWebm(webmBuf, reader);
    }
  }
  if (!reader) {
    if (DecodeWavFallback(path, out, maxSeconds)) return true;
    error = tx("오디오를 재생할 수 없는 형식입니다. (Windows 코덱 미지원 또는 파일 손상)");
    return false;
  }

  reader->SetStreamSelection(kAllStreams, FALSE);
  reader->SetStreamSelection(kFirstAudio, TRUE);
  if (!ConfigurePcmOutput(reader, kFirstAudio)) {
    SafeRelease(reader);
    if (DecodeWavFallback(path, out, maxSeconds)) return true;
    error = tx("오디오 디코더 설정에 실패했습니다.");
    return false;
  }

  UINT32 rate = kSampleRate, ch = kChannels, bps = kBitsPerSample;
  bool isFloat = false;
  QueryAudioFormat(reader, kFirstAudio, rate, ch, bps, isFloat);

  const size_t maxSamples = maxSeconds * kSampleRate * kChannels;
  while (out.samples.size() < maxSamples) {
    DWORD flags = 0;
    IMFSample* sample = nullptr;
    hr = reader->ReadSample(kFirstAudio, 0, nullptr, &flags, nullptr, &sample);
    if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
      SafeRelease(sample);
      break;
    }
    if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
      QueryAudioFormat(reader, kFirstAudio, rate, ch, bps, isFloat);
    }
    if (sample) {
      IMFMediaBuffer* buf = nullptr;
      if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buf)) && buf) {
        BYTE* ptr = nullptr;
        DWORD len = 0;
        if (SUCCEEDED(buf->Lock(&ptr, nullptr, &len)) && ptr && len) {
          AppendResampledPcm(ptr, len, rate, ch, bps, isFloat, out.samples);
          buf->Unlock();
        }
        SafeRelease(buf);
      }
      SafeRelease(sample);
    }
  }

  SafeRelease(reader);
  if (out.samples.empty()) {
    if (DecodeWavFallback(path, out, maxSeconds)) return true;
    error = tx("오디오에서 소리를 읽지 못했습니다.");
    return false;
  }
  out.durationSec = static_cast<double>(out.samples.size() / kChannels) / kSampleRate;
  return true;
}

// ---------------------------------------------------------------------------------------------------
// AudioEngine

AudioEngine::AudioEngine() = default;
AudioEngine::~AudioEngine() { shutdown(); }

void AudioEngine::shutdown() {
  stopThread_.store(true, std::memory_order_relaxed);
  if (mixer_.joinable()) mixer_.join();
  std::lock_guard<std::mutex> lk(mu_);
  threadRunning_ = false;
  preview_ = Track{};
  bgm_ = Track{};
  voice_ = Track{};
  sfx_.clear();
  videoAudio_.clear();
  cache_.clear();
  cacheBytes_ = 0;
}

std::shared_ptr<const DecodedPcm> AudioEngine::loadCached(const std::wstring& path, std::wstring& error) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    auto it = cache_.find(path);
    if (it != cache_.end()) {
      it->second.serial = ++cacheClock_;
      return it->second.pcm;
    }
  }
  auto pcm = std::make_shared<DecodedPcm>();
  if (!DecodeAudioFilePcm(path, *pcm, error)) return nullptr;
  size_t bytes = pcm->samples.size() * sizeof(int16_t);
  std::lock_guard<std::mutex> lk(mu_);
  // Evict oldest entries if cache exceeds budget (only cache files <= 12 MiB so huge BGM doesn't wipe SFX).
  if (bytes <= kMaxCacheBytes / 2) {
    while (cacheBytes_ + bytes > kMaxCacheBytes && !cache_.empty()) {
      auto oldest = cache_.begin();
      for (auto it = cache_.begin(); it != cache_.end(); ++it)
        if (it->second.serial < oldest->second.serial) oldest = it;
      cacheBytes_ -= oldest->second.pcm->samples.size() * sizeof(int16_t);
      cache_.erase(oldest);
    }
    cache_[path] = {pcm, ++cacheClock_};
    cacheBytes_ += bytes;
  }
  return pcm;
}

void AudioEngine::ensureMixerThread() {
  if (threadRunning_) return;
  if (mixer_.joinable()) mixer_.join();
  stopThread_.store(false, std::memory_order_relaxed);
  threadRunning_ = true;
  mixer_ = std::thread([this] { mixerLoop(); });
}

bool AudioEngine::hasActiveAudioLocked() const {
  if (preview_.playing && !preview_.paused && preview_.pcm) return true;
  if (bgm_.playing && !bgm_.paused && bgm_.pcm) return true;
  if (voice_.playing && !voice_.paused && voice_.pcm) return true;
  if (!sfx_.empty()) return true;
  if (!videoAudio_.empty()) return true;
  return false;
}

void AudioEngine::mixerLoop() {
  WAVEFORMATEX wfx{};
  wfx.wFormatTag = WAVE_FORMAT_PCM;
  wfx.nChannels = kChannels;
  wfx.nSamplesPerSec = kSampleRate;
  wfx.wBitsPerSample = kBitsPerSample;
  wfx.nBlockAlign = wfx.nChannels * (wfx.wBitsPerSample / 8);
  wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;

  HWAVEOUT hwo = nullptr;
  std::vector<int16_t> bufs[kNumWaveBuffers];
  WAVEHDR hdrs[kNumWaveBuffers]{};
  bool prepared[kNumWaveBuffers]{};
  bool inFlight[kNumWaveBuffers]{};

  auto closeDevice = [&]() {
    if (!hwo) return;
    waveOutReset(hwo);
    for (int i = 0; i < kNumWaveBuffers; ++i) {
      if (prepared[i]) {
        waveOutUnprepareHeader(hwo, &hdrs[i], sizeof(WAVEHDR));
        prepared[i] = false;
      }
      inFlight[i] = false;
    }
    waveOutClose(hwo);
    hwo = nullptr;
  };

  auto openDevice = [&]() -> bool {
    if (hwo) return true;
    if (waveOutOpen(&hwo, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
      hwo = nullptr;
      return false;
    }
    for (int i = 0; i < kNumWaveBuffers; ++i) {
      bufs[i].assign(kMixChunkFrames * kChannels, 0);
      hdrs[i] = WAVEHDR{};
      hdrs[i].lpData = reinterpret_cast<LPSTR>(bufs[i].data());
      hdrs[i].dwBufferLength = static_cast<DWORD>(bufs[i].size() * sizeof(int16_t));
      if (waveOutPrepareHeader(hwo, &hdrs[i], sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
        prepared[i] = true;
        inFlight[i] = false;
      }
    }
    return true;
  };

  int idleTicks = 0;
  std::vector<int32_t> mix(kMixChunkFrames * kChannels);

  while (!stopThread_.load(std::memory_order_relaxed)) {
    bool active = false;
    {
      std::lock_guard<std::mutex> lk(mu_);
      active = hasActiveAudioLocked();
    }

    if (!active) {
      if (hwo) {
        if (++idleTicks > 150) {  // ~1.5s idle: release audio device cleanly
          closeDevice();
          idleTicks = 0;
        }
      }
      Sleep(10);
      continue;
    }
    idleTicks = 0;
    if (!openDevice()) {
      Sleep(50);
      continue;
    }

    bool submitted = false;
    for (int b = 0; b < kNumWaveBuffers; ++b) {
      if (!prepared[b]) continue;
      if (inFlight[b] && !(hdrs[b].dwFlags & WHDR_DONE)) continue;
      inFlight[b] = false;

      std::fill(mix.begin(), mix.end(), 0);
      bool muted = muted_.load(std::memory_order_relaxed);
      float masterVol = std::clamp(playtestVolume_.load(std::memory_order_relaxed), 0.0f, 1.0f);
      bool wroteAny = false;
      auto mixTrack = [&](Track& t, bool respectMute) {
        if (!t.playing || t.paused || !t.pcm || t.pcm->samples.empty()) return;
        wroteAny = true;
        size_t totalFrames = t.pcm->samples.size() / kChannels;
        float gain = (respectMute && muted) ? 0.0f : std::clamp(t.volume, 0.0f, 1.5f) * (respectMute ? masterVol : 1.0f);
        for (size_t f = 0; f < kMixChunkFrames; ++f) {
          if (t.framePos >= totalFrames) {
            if (t.loop && totalFrames > 0) t.framePos = 0;
            else {
              t.playing = false;
              break;
            }
          }
          if (gain > 0.0001f) {
            mix[f * 2] += static_cast<int32_t>(t.pcm->samples[t.framePos * 2] * gain);
            mix[f * 2 + 1] += static_cast<int32_t>(t.pcm->samples[t.framePos * 2 + 1] * gain);
          }
          ++t.framePos;
        }
      };

      {
        std::lock_guard<std::mutex> lk(mu_);
        mixTrack(preview_, false);  // inline AssetView/Inspector preview ignores playtest mute
        mixTrack(bgm_, true);
        mixTrack(voice_, true);
        for (auto it = sfx_.begin(); it != sfx_.end();) {
          mixTrack(*it, true);
          if (!it->playing) it = sfx_.erase(it);
          else ++it;
        }
        if (!videoAudio_.empty()) {
          wroteAny = true;
          float vgain = (videoRespectMute_ && muted) ? 0.0f : std::clamp(videoVolume_, 0.0f, 1.5f) * (videoRespectMute_ ? masterVol : 1.0f);
          size_t count = std::min(videoAudio_.size(), kMixChunkFrames * kChannels);
          for (size_t i = 0; i < count; ++i) {
            int16_t s = videoAudio_.front();
            videoAudio_.pop_front();
            if (vgain > 0.0001f) mix[i] += static_cast<int32_t>(s * vgain);
          }
        }
      }

      if (!wroteAny) break;

      for (size_t i = 0; i < mix.size(); ++i) {
        bufs[b][i] = static_cast<int16_t>(std::clamp(mix[i], -32768, 32767));
      }
      if (waveOutWrite(hwo, &hdrs[b], sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
        inFlight[b] = true;
        submitted = true;
      }
    }

    if (!submitted) Sleep(6);
  }

  closeDevice();
}

bool AudioEngine::playPreview(const std::wstring& path, float volume) {
  std::wstring err;
  auto pcm = loadCached(path, err);
  std::lock_guard<std::mutex> lk(mu_);
  previewError_ = err;
  if (!pcm) {
    preview_ = Track{};
    return false;
  }
  preview_.pcm = pcm;
  preview_.path = path;
  preview_.framePos = 0;
  preview_.volume = volume;
  preview_.loop = false;
  preview_.playing = true;
  preview_.paused = false;
  ensureMixerThread();
  return true;
}

void AudioEngine::togglePreview(const std::wstring& path, float volume) {
  bool same = false, playing = false, paused = false;
  {
    std::lock_guard<std::mutex> lk(mu_);
    same = (preview_.path == path && preview_.pcm != nullptr);
    playing = preview_.playing;
    paused = preview_.paused;
  }
  if (same && playing && !paused) {
    pausePreview();
  } else if (same && playing && paused) {
    resumePreview();
  } else {
    playPreview(path, volume);
  }
}

void AudioEngine::pausePreview() {
  std::lock_guard<std::mutex> lk(mu_);
  if (preview_.playing) preview_.paused = true;
}

void AudioEngine::resumePreview() {
  std::lock_guard<std::mutex> lk(mu_);
  if (preview_.playing) {
    preview_.paused = false;
    ensureMixerThread();
  }
}

void AudioEngine::stopPreview() {
  std::lock_guard<std::mutex> lk(mu_);
  preview_ = Track{};
  previewError_.clear();
}

void AudioEngine::seekPreview(double seconds) {
  std::lock_guard<std::mutex> lk(mu_);
  if (!preview_.pcm) return;
  size_t total = preview_.pcm->samples.size() / kChannels;
  double clamped = std::clamp(seconds, 0.0, preview_.pcm->durationSec);
  preview_.framePos = std::min(total, static_cast<size_t>(std::llround(clamped * kSampleRate)));
}

std::wstring AudioEngine::previewPath() const {
  std::lock_guard<std::mutex> lk(mu_);
  return preview_.path;
}
bool AudioEngine::previewPlaying() const {
  std::lock_guard<std::mutex> lk(mu_);
  return preview_.playing && !preview_.paused;
}
bool AudioEngine::previewPaused() const {
  std::lock_guard<std::mutex> lk(mu_);
  return preview_.playing && preview_.paused;
}
double AudioEngine::previewPosition() const {
  std::lock_guard<std::mutex> lk(mu_);
  if (!preview_.pcm) return 0.0;
  return static_cast<double>(preview_.framePos) / kSampleRate;
}
double AudioEngine::previewDuration() const {
  std::lock_guard<std::mutex> lk(mu_);
  return preview_.pcm ? preview_.pcm->durationSec : 0.0;
}
std::wstring AudioEngine::previewError() const {
  std::lock_guard<std::mutex> lk(mu_);
  return previewError_;
}

void AudioEngine::playBgm(const std::wstring& path, float volume, bool loop) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (bgm_.playing && !bgm_.paused && bgm_.path == path) {
      bgm_.volume = volume;
      bgm_.loop = loop;
      return;
    }
  }
  std::wstring err;
  auto pcm = loadCached(path, err);
  if (!pcm) return;
  std::lock_guard<std::mutex> lk(mu_);
  bgm_.pcm = pcm;
  bgm_.path = path;
  bgm_.framePos = 0;
  bgm_.volume = volume;
  bgm_.loop = loop;
  bgm_.playing = true;
  bgm_.paused = false;
  ensureMixerThread();
}

void AudioEngine::stopBgm() {
  std::lock_guard<std::mutex> lk(mu_);
  bgm_ = Track{};
}

void AudioEngine::playVoice(const std::wstring& path, float volume) {
  std::wstring err;
  auto pcm = loadCached(path, err);
  if (!pcm) return;
  std::lock_guard<std::mutex> lk(mu_);
  voice_.pcm = pcm;
  voice_.path = path;
  voice_.framePos = 0;
  voice_.volume = volume;
  voice_.loop = false;
  voice_.playing = true;
  voice_.paused = false;
  ensureMixerThread();
}

void AudioEngine::stopVoice() {
  std::lock_guard<std::mutex> lk(mu_);
  voice_ = Track{};
}

void AudioEngine::playSfx(const std::wstring& path, float volume) {
  std::wstring err;
  auto pcm = loadCached(path, err);
  if (!pcm) return;
  std::lock_guard<std::mutex> lk(mu_);
  if (sfx_.size() >= 8) sfx_.erase(sfx_.begin());
  Track t;
  t.pcm = pcm;
  t.path = path;
  t.volume = volume;
  t.playing = true;
  sfx_.push_back(std::move(t));
  ensureMixerThread();
}

void AudioEngine::stopPlaytest() {
  std::lock_guard<std::mutex> lk(mu_);
  bgm_ = Track{};
  voice_ = Track{};
  sfx_.clear();
  videoAudio_.clear();
}

void AudioEngine::pushVideoAudio(const int16_t* samples, size_t sampleCount, float volume, bool respectMute) {
  if (!samples || !sampleCount) return;
  std::lock_guard<std::mutex> lk(mu_);
  videoVolume_ = volume;
  videoRespectMute_ = respectMute;
  // Cap queue to ~1.5s to prevent unbounded growth if video runs ahead.
  constexpr size_t kMaxQueue = kSampleRate * kChannels * 3 / 2;
  if (videoAudio_.size() + sampleCount > kMaxQueue) {
    size_t drop = (videoAudio_.size() + sampleCount) - kMaxQueue;
    if (drop >= videoAudio_.size()) videoAudio_.clear();
    else videoAudio_.erase(videoAudio_.begin(), videoAudio_.begin() + static_cast<ptrdiff_t>(drop));
  }
  videoAudio_.insert(videoAudio_.end(), samples, samples + sampleCount);
  videoSamplesReceived_.fetch_add(sampleCount, std::memory_order_relaxed);
  ensureMixerThread();
}

void AudioEngine::clearVideoAudio() {
  std::lock_guard<std::mutex> lk(mu_);
  videoAudio_.clear();
}

void AudioEngine::setMuted(bool muted) { muted_.store(muted, std::memory_order_relaxed); }

void AudioEngine::setPlaytestVolume(float volume) {
  playtestVolume_.store(std::clamp(volume, 0.0f, 1.0f), std::memory_order_relaxed);
}

bool AudioEngine::needsUiTick() const {
  std::lock_guard<std::mutex> lk(mu_);
  return preview_.playing && !preview_.paused;
}

void AudioEngine::forgetFile(const std::wstring& path) {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = cache_.find(path);
  if (it != cache_.end()) {
    cacheBytes_ -= it->second.pcm->samples.size() * sizeof(int16_t);
    cache_.erase(it);
  }
  if (preview_.path == path) preview_ = Track{};
  if (bgm_.path == path) bgm_ = Track{};
  if (voice_.path == path) voice_ = Track{};
}

// ---------------------------------------------------------------------------------------------------
// VideoPlayer

VideoPlayer::~VideoPlayer() {
  stop();
  releaseBitmap();
}

void VideoPlayer::releaseBitmap() {
  SafeRelease(bitmap_);
  bitmapTarget_ = nullptr;
  uploadedSerial_ = 0;
}

bool VideoPlayer::open(const std::wstring& path, AudioEngine* audio, bool loop, bool autoPlay, bool respectMute) {
  stop();
  {
    std::lock_guard<std::mutex> lk(mu_);
    path_ = path;
    error_.clear();
    frameBgra_.clear();
    frameW_ = frameH_ = 0;
    frameSerial_ = 0;
    uploadedSerial_ = 0;
  }
  audio_ = audio;
  loop_ = loop;
  respectMute_ = respectMute;
  ended_.store(false, std::memory_order_relaxed);
  position_.store(0.0, std::memory_order_relaxed);
  duration_.store(0.0, std::memory_order_relaxed);
  seekReq_.store(-1.0, std::memory_order_relaxed);
  stopReq_.store(false, std::memory_order_relaxed);
  playing_.store(autoPlay, std::memory_order_relaxed);
  open_.store(true, std::memory_order_relaxed);

  worker_ = std::thread([this] { decodeLoop(); });
  return true;
}

void VideoPlayer::play() {
  if (!open_.load(std::memory_order_relaxed)) return;
  if (ended_.load(std::memory_order_relaxed)) {
    ended_.store(false, std::memory_order_relaxed);
    seekReq_.store(0.0, std::memory_order_relaxed);
  }
  playing_.store(true, std::memory_order_relaxed);
}

void VideoPlayer::pause() {
  playing_.store(false, std::memory_order_relaxed);
  if (audio_) audio_->clearVideoAudio();
}

void VideoPlayer::toggle() {
  if (playing_.load(std::memory_order_relaxed)) pause();
  else play();
}

void VideoPlayer::seek(double seconds) {
  if (!open_.load(std::memory_order_relaxed)) return;
  ended_.store(false, std::memory_order_relaxed);
  seekReq_.store(std::max(0.0, seconds), std::memory_order_relaxed);
}

void VideoPlayer::stop() {
  stopReq_.store(true, std::memory_order_relaxed);
  playing_.store(false, std::memory_order_relaxed);
  if (worker_.joinable()) worker_.join();
  if (audio_) audio_->clearVideoAudio();
  open_.store(false, std::memory_order_relaxed);
}

bool VideoPlayer::isOpen() const { return open_.load(std::memory_order_relaxed); }
bool VideoPlayer::isPlaying() const { return open_.load(std::memory_order_relaxed) && playing_.load(std::memory_order_relaxed); }
bool VideoPlayer::ended() const { return ended_.load(std::memory_order_relaxed); }
double VideoPlayer::position() const { return position_.load(std::memory_order_relaxed); }
double VideoPlayer::duration() const { return duration_.load(std::memory_order_relaxed); }
std::wstring VideoPlayer::path() const {
  std::lock_guard<std::mutex> lk(mu_);
  return path_;
}
std::wstring VideoPlayer::error() const {
  std::lock_guard<std::mutex> lk(mu_);
  return error_;
}
UINT VideoPlayer::videoWidth() const {
  std::lock_guard<std::mutex> lk(mu_);
  return frameW_;
}
UINT VideoPlayer::videoHeight() const {
  std::lock_guard<std::mutex> lk(mu_);
  return frameH_;
}

namespace {

bool CopySampleToBgra(IMFSample* sample, UINT width, UINT height, LONG stride, std::vector<uint8_t>& outBgra) {
  IMFMediaBuffer* buf = nullptr;
  if (FAILED(sample->ConvertToContiguousBuffer(&buf)) || !buf) return false;
  BYTE* src = nullptr;
  DWORD maxLen = 0, curLen = 0;
  bool ok = false;
  if (SUCCEEDED(buf->Lock(&src, &maxLen, &curLen)) && src) {
    size_t rowBytes = static_cast<size_t>(width) * 4;
    size_t absStride = static_cast<size_t>(stride < 0 ? -stride : stride);
    if (absStride < rowBytes) absStride = rowBytes;
    if (curLen >= absStride * height) {
      outBgra.resize(rowBytes * height);
      for (UINT y = 0; y < height; ++y) {
        UINT srcY = stride < 0 ? (height - 1 - y) : y;
        const uint8_t* srow = src + static_cast<size_t>(srcY) * absStride;
        uint8_t* drow = outBgra.data() + static_cast<size_t>(y) * rowBytes;
        std::memcpy(drow, srow, rowBytes);
        for (UINT x = 0; x < width; ++x) drow[x * 4 + 3] = 0xFF;  // opaque RGB32 -> PBGRA
      }
      ok = true;
    }
    buf->Unlock();
  }
  SafeRelease(buf);
  return ok;
}

bool ConfigureVideoReader(const std::wstring& path, bool withAudio, IMFSourceReader*& readerOut,
                          UINT& width, UINT& height, LONG& stride, bool& hasAudio,
                          UINT32& audRate, UINT32& audCh, UINT32& audBps, bool& audFloat, double& durSec, std::wstring& error) {
  readerOut = nullptr;
  IMFAttributes* attrs = nullptr;
  if (FAILED(MFCreateAttributes(&attrs, 1))) {
    error = tx("비디오 리더 속성을 초기화하지 못했습니다.");
    return false;
  }
  attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
  HRESULT hr = MFCreateSourceReaderFromURL(path.c_str(), attrs, &readerOut);
  SafeRelease(attrs);
  if (FAILED(hr) || !readerOut) {
    error = tx("비디오를 열 수 없습니다. (Windows 코덱 미지원 또는 파일 손상)");
    return false;
  }

  readerOut->SetStreamSelection(kAllStreams, FALSE);
  readerOut->SetStreamSelection(kFirstVideo, TRUE);

  IMFMediaType* vtype = nullptr;
  if (SUCCEEDED(MFCreateMediaType(&vtype))) {
    vtype->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    vtype->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    hr = readerOut->SetCurrentMediaType(kFirstVideo, nullptr, vtype);
    SafeRelease(vtype);
  } else {
    hr = E_FAIL;
  }
  if (FAILED(hr)) {
    SafeRelease(readerOut);
    error = tx("비디오 디코더 설정에 실패했습니다.");
    return false;
  }

  IMFMediaType* curV = nullptr;
  UINT32 w = 0, h = 0;
  stride = 0;
  if (SUCCEEDED(readerOut->GetCurrentMediaType(kFirstVideo, &curV)) && curV) {
    MFGetAttributeSize(curV, MF_MT_FRAME_SIZE, &w, &h);
    UINT32 st = 0;
    if (SUCCEEDED(curV->GetUINT32(MF_MT_DEFAULT_STRIDE, &st))) stride = static_cast<LONG>(st);
    else stride = static_cast<LONG>(w * 4);
    SafeRelease(curV);
  }
  if (w == 0 || h == 0) {
    SafeRelease(readerOut);
    error = tx("비디오 해상도를 읽지 못했습니다.");
    return false;
  }
  width = w;
  height = h;

  hasAudio = false;
  audRate = kSampleRate;
  audCh = kChannels;
  audBps = kBitsPerSample;
  audFloat = false;
  if (withAudio && SUCCEEDED(readerOut->SetStreamSelection(kFirstAudio, TRUE))) {
    if (ConfigurePcmOutput(readerOut, kFirstAudio)) {
      hasAudio = true;
      QueryAudioFormat(readerOut, kFirstAudio, audRate, audCh, audBps, audFloat);
    } else {
      readerOut->SetStreamSelection(kFirstAudio, FALSE);
    }
  }

  durSec = 0.0;
  QueryDurationSec(readerOut, durSec);
  return true;
}

}  // namespace

void VideoPlayer::decodeLoop() {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);

  std::wstring localPath;
  {
    std::lock_guard<std::mutex> lk(mu_);
    localPath = path_;
  }

  IMFSourceReader* reader = nullptr;
  UINT width = 0, height = 0;
  LONG stride = 0;
  bool hasAudio = false;
  UINT32 audRate = kSampleRate, audCh = kChannels, audBps = kBitsPerSample;
  bool audFloat = false;
  double durSec = 0.0;
  std::wstring err;

  if (!ConfigureVideoReader(localPath, audio_ != nullptr, reader, width, height, stride, hasAudio, audRate, audCh, audBps, audFloat, durSec, err)) {
    {
      std::lock_guard<std::mutex> lk(mu_);
      error_ = err;
    }
    playing_.store(false, std::memory_order_relaxed);
    CoUninitialize();
    return;
  }
  duration_.store(durSec, std::memory_order_relaxed);

  using Clock = std::chrono::steady_clock;
  auto baseWall = Clock::now();
  double baseMediaSec = 0.0;
  bool clockSynced = false;
  bool firstFrameShown = false;
  std::vector<uint8_t> tmpBgra;
  std::vector<int16_t> tmpPcm;

  while (!stopReq_.load(std::memory_order_relaxed)) {
    double reqSeek = seekReq_.exchange(-1.0, std::memory_order_relaxed);
    if (reqSeek >= 0.0) {
      PROPVARIANT posVar;
      PropVariantInit(&posVar);
      posVar.vt = VT_I8;
      posVar.hVal.QuadPart = static_cast<LONGLONG>(reqSeek * 10000000.0);
      reader->SetCurrentPosition(GUID_NULL, posVar);
      PropVariantClear(&posVar);
      if (audio_) audio_->clearVideoAudio();
      position_.store(reqSeek, std::memory_order_relaxed);
      clockSynced = false;
      firstFrameShown = false;
    }

    if (!playing_.load(std::memory_order_relaxed) && firstFrameShown) {
      clockSynced = false;
      Sleep(15);
      continue;
    }

    DWORD streamIdx = 0, flags = 0;
    LONGLONG ts = 0;
    IMFSample* sample = nullptr;
    HRESULT hr = reader->ReadSample(kAnyStream, 0, &streamIdx, &flags, &ts, &sample);
    if (FAILED(hr)) {
      SafeRelease(sample);
      break;
    }

    if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
      IMFMediaType* curV = nullptr;
      if (SUCCEEDED(reader->GetCurrentMediaType(kFirstVideo, &curV)) && curV) {
        UINT32 w = 0, h = 0, st = 0;
        if (SUCCEEDED(MFGetAttributeSize(curV, MF_MT_FRAME_SIZE, &w, &h)) && w && h) {
          width = w;
          height = h;
          stride = SUCCEEDED(curV->GetUINT32(MF_MT_DEFAULT_STRIDE, &st)) ? static_cast<LONG>(st) : static_cast<LONG>(w * 4);
        }
        SafeRelease(curV);
      }
      if (hasAudio) {
        QueryAudioFormat(reader, kFirstAudio, audRate, audCh, audBps, audFloat);
      }
    }

    // Identify whether this sample belongs to the video stream or audio stream.
    IMFMediaType* mt = nullptr;
    GUID major = GUID_NULL;
    if (SUCCEEDED(reader->GetCurrentMediaType(streamIdx, &mt)) && mt) {
      mt->GetGUID(MF_MT_MAJOR_TYPE, &major);
      SafeRelease(mt);
    }

    if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
      SafeRelease(sample);
      // Only treat video EOF (or unknown stream EOF) as end of playback; audio may finish slightly earlier.
      if (major == MFMediaType_Audio) continue;
      if (loop_) {
        seekReq_.store(0.0, std::memory_order_relaxed);
        continue;
      }
      playing_.store(false, std::memory_order_relaxed);
      ended_.store(true, std::memory_order_relaxed);
      if (durSec > 0.0) position_.store(durSec, std::memory_order_relaxed);
      Sleep(20);
      continue;
    }

    if (!sample) continue;

    if (major == MFMediaType_Audio && audio_ && playing_.load(std::memory_order_relaxed)) {
      IMFMediaBuffer* buf = nullptr;
      if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buf)) && buf) {
        BYTE* ptr = nullptr;
        DWORD len = 0;
        if (SUCCEEDED(buf->Lock(&ptr, nullptr, &len)) && ptr && len) {
          tmpPcm.clear();
          AppendResampledPcm(ptr, len, audRate, audCh, audBps, audFloat, tmpPcm);
          if (!tmpPcm.empty()) audio_->pushVideoAudio(tmpPcm.data(), tmpPcm.size(), 0.9f, respectMute_);
          buf->Unlock();
        }
        SafeRelease(buf);
      }
    } else if (major == MFMediaType_Video) {
      double ptsSec = static_cast<double>(ts) / 10000000.0;
      if (!clockSynced) {
        baseWall = Clock::now();
        baseMediaSec = ptsSec;
        clockSynced = true;
      } else if (playing_.load(std::memory_order_relaxed)) {
        double targetElapsed = ptsSec - baseMediaSec;
        for (;;) {
          if (stopReq_.load(std::memory_order_relaxed) || !playing_.load(std::memory_order_relaxed) || seekReq_.load(std::memory_order_relaxed) >= 0.0)
            break;
          double wallElapsed = std::chrono::duration<double>(Clock::now() - baseWall).count();
          double waitSec = targetElapsed - wallElapsed;
          if (waitSec <= 0.002) break;
          Sleep(static_cast<DWORD>(std::min(waitSec * 1000.0, 20.0)));
        }
      }

      if (CopySampleToBgra(sample, width, height, stride, tmpBgra)) {
        std::lock_guard<std::mutex> lk(mu_);
        frameBgra_.swap(tmpBgra);
        frameW_ = width;
        frameH_ = height;
        ++frameSerial_;
        firstFrameShown = true;
      }
      position_.store(ptsSec, std::memory_order_relaxed);
    }

    SafeRelease(sample);
  }

  SafeRelease(reader);
  CoUninitialize();
}

void VideoPlayer::draw(Gfx& gfx, const RectF& dst, bool cover) {
  ID2D1HwndRenderTarget* target = gfx.target();
  if (!target) return;

  if (bitmapTarget_ != target) releaseBitmap();

  std::vector<uint8_t> upload;
  UINT w = 0, h = 0;
  uint64_t serial = 0;
  {
    std::lock_guard<std::mutex> lk(mu_);
    serial = frameSerial_;
    w = frameW_;
    h = frameH_;
    if (serial != uploadedSerial_ && !frameBgra_.empty() && w > 0 && h > 0) {
      upload = frameBgra_;
    }
  }

  if (!upload.empty()) {
    D2D1_SIZE_U sz = D2D1::SizeU(w, h);
    if (!bitmap_ || bitmap_->GetPixelSize().width != w || bitmap_->GetPixelSize().height != h) {
      SafeRelease(bitmap_);
      D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
      if (SUCCEEDED(target->CreateBitmap(sz, upload.data(), w * 4, &props, &bitmap_))) {
        bitmapTarget_ = target;
        uploadedSerial_ = serial;
      }
    } else {
      D2D1_RECT_U r = D2D1::RectU(0, 0, w, h);
      if (SUCCEEDED(bitmap_->CopyFromMemory(&r, upload.data(), w * 4))) {
        uploadedSerial_ = serial;
      }
    }
  }

  if (bitmap_) gfx.drawImage(bitmap_, dst, cover);
}

bool VideoPlayer::GrabFirstFrame(const std::wstring& path, UINT& width, UINT& height, std::vector<uint8_t>& bgra) {
  IMFSourceReader* reader = nullptr;
  LONG stride = 0;
  bool hasAudio = false, audFloat = false;
  UINT32 ar = 0, ac = 0, ab = 0;
  double dur = 0;
  std::wstring err;
  if (!ConfigureVideoReader(path, false, reader, width, height, stride, hasAudio, ar, ac, ab, audFloat, dur, err)) return false;

  bool ok = false;
  for (int i = 0; i < 15 && !ok; ++i) {
    DWORD flags = 0;
    IMFSample* sample = nullptr;
    HRESULT hr = reader->ReadSample(kFirstVideo, 0, nullptr, &flags, nullptr, &sample);
    if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
      SafeRelease(sample);
      break;
    }
    if (sample) {
      ok = CopySampleToBgra(sample, width, height, stride, bgra);
      SafeRelease(sample);
    }
  }
  SafeRelease(reader);
  return ok;
}
