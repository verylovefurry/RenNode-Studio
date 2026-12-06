#include <windows.h>
#include <objbase.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

#include "../src/Media.h"
#include "../src/Utf.h"

namespace fs = std::filesystem;

namespace {
void WriteLe16(std::vector<uint8_t>& b, uint16_t v) {
  b.push_back(static_cast<uint8_t>(v & 0xFF));
  b.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}
void WriteLe32(std::vector<uint8_t>& b, uint32_t v) {
  b.push_back(static_cast<uint8_t>(v & 0xFF));
  b.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
  b.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
  b.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
}

bool WriteTestWav(const fs::path& p) {
  const uint32_t rate = 22050;
  const uint16_t ch = 1;
  const uint16_t bps = 16;
  const uint32_t frames = rate / 2;  // 0.5 sec
  const uint32_t dataBytes = frames * ch * (bps / 8);
  std::vector<uint8_t> buf;
  buf.insert(buf.end(), {'R', 'I', 'F', 'F'});
  WriteLe32(buf, 36 + dataBytes);
  buf.insert(buf.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
  WriteLe32(buf, 16);
  WriteLe16(buf, 1);  // PCM
  WriteLe16(buf, ch);
  WriteLe32(buf, rate);
  WriteLe32(buf, rate * ch * (bps / 8));
  WriteLe16(buf, ch * (bps / 8));
  WriteLe16(buf, bps);
  buf.insert(buf.end(), {'d', 'a', 't', 'a'});
  WriteLe32(buf, dataBytes);
  for (uint32_t i = 0; i < frames; ++i) {
    double s = std::sin(2.0 * 3.1415926535 * 440.0 * i / rate);
    int16_t v = static_cast<int16_t>(s * 16000.0);
    WriteLe16(buf, static_cast<uint16_t>(v));
  }
  std::ofstream f(p, std::ios::binary);
  f.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
  return f.good();
}

int PeakAmplitude(const std::vector<int16_t>& samples) {
  int peak = 0;
  for (int16_t s : samples) {
    int a = std::abs(static_cast<int>(s));
    if (a > peak) peak = a;
  }
  return peak;
}
}  // namespace

int wmain() {
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  int failed = 0;
  {
    MediaRuntime rt;
    if (!rt.ok()) {
      printf("FAIL: MediaRuntime init failed\n");
      CoUninitialize();
      return 1;
    }

    fs::path tmp = fs::temp_directory_path() / L"rennode_media_test.wav";
    if (!WriteTestWav(tmp)) {
      printf("FAIL: could not write test wav\n");
      return 1;
    }

    DecodedPcm pcm;
    std::wstring err;
    if (!DecodeAudioFilePcm(tmp.wstring(), pcm, err)) {
      printf("FAIL WAV decode: %s\n", Narrow(err).c_str());
      ++failed;
    } else if (pcm.durationSec < 0.45 || pcm.durationSec > 0.55 || pcm.samples.size() < 40000 || PeakAmplitude(pcm.samples) < 1000) {
      printf("FAIL WAV duration=%.3f samples=%zu peak=%d\n", pcm.durationSec, pcm.samples.size(), PeakAmplitude(pcm.samples));
      ++failed;
    } else {
      printf("PASS WAV decode: %.3fs (%zu samples, peak=%d)\n", pcm.durationSec, pcm.samples.size(), PeakAmplitude(pcm.samples));
    }

    // Verify AudioEngine actually mixes and advances playback position (catches waveOutPrepareHeader WHDR_DONE bug).
    {
      AudioEngine engine;
      if (!engine.playPreview(tmp.wstring(), 0.0f)) {  // zero gain so test stays silent while exercising full waveOutWrite pipeline
        printf("FAIL AudioEngine playPreview(wav): %s\n", Narrow(engine.previewError()).c_str());
        ++failed;
      } else {
        Sleep(200);
        double pos = engine.previewPosition();
        if (pos < 0.04) {
          printf("FAIL AudioEngine playback did not advance (pos=%.4fs)\n", pos);
          ++failed;
        } else {
          printf("PASS AudioEngine mixer playback advanced: pos=%.3fs\n", pos);
        }
      }
      engine.stopPreview();
    }

    std::error_code ec;
    fs::remove(tmp, ec);

    // Test real project audio & video assets (.opus, .ogg, .webm) when present on disk.
    const wchar_t* realFiles[] = {
        L"C:\\AI\\\xB80C\xD30C\xC774 \xBCF4\xC870\\projects\\proj_mwvjhzrr\\assets\\audio\\pong_beep.opus",
        L"C:\\AI\\\xB80C\xD30C\xC774 \xBCF4\xC870\\projects\\proj_mwvjhzrr\\assets\\audio\\punch.opus",
        L"C:\\AI\\\xB80C\xD30C\xC774 \xBCF4\xC870\\projects\\proj_mwvjhzrr\\assets\\audio\\renpyallstars.ogg",
        L"C:\\AI\\\xB80C\xD30C\xC774 \xBCF4\xC870\\projects\\proj_mwxb3tx4\\assets\\audio\\sunflower-slow-drag.ogg",
        L"C:\\AI\\\xB80C\xD30C\xC774 \xBCF4\xC870\\projects\\proj_mwxb3tx4\\assets\\audio\\tower_clock.ogg",
        L"C:\\AI\\\xB80C\xD30C\xC774 \xBCF4\xC870\\projects\\proj_mwvjhzrr\\assets\\video\\oa4_launch.webm",
    };
    for (const wchar_t* rf : realFiles) {
      if (!fs::exists(rf, ec)) continue;
      DecodedPcm spcm;
      std::wstring serr;
      if (!DecodeAudioFilePcm(rf, spcm, serr)) {
        printf("FAIL real audio %s: %s\n", Narrow(fs::path(rf).filename().wstring()).c_str(), Narrow(serr).c_str());
        ++failed;
      } else {
        int peak = PeakAmplitude(spcm.samples);
        if (peak < 100) {
          printf("FAIL real audio %s silent (peak=%d)\n", Narrow(fs::path(rf).filename().wstring()).c_str(), peak);
          ++failed;
        } else {
          printf("PASS real audio %s: %.2fs (%zu samples, peak=%d)\n",
                 Narrow(fs::path(rf).filename().wstring()).c_str(), spcm.durationSec, spcm.samples.size(), peak);
        }
      }
    }

    fs::path webm = L"C:\\AI\\\xB80C\xD30C\xC774 \xBCF4\xC870\\projects\\proj_mwvjhzrr\\assets\\video\\oa4_launch.webm";
    if (fs::exists(webm, ec)) {
      UINT vw = 0, vh = 0;
      std::vector<uint8_t> frame;
      if (VideoPlayer::GrabFirstFrame(webm.wstring(), vw, vh, frame)) {
        printf("PASS real video %s: %ux%u\n", Narrow(webm.filename().wstring()).c_str(), vw, vh);
      } else {
        printf("FAIL real video %s: GrabFirstFrame failed\n", Narrow(webm.filename().wstring()).c_str());
        ++failed;
      }

      AudioEngine eng;
      eng.setMuted(true);  // keep test quiet while still exercising decode+mixer pipeline
      VideoPlayer vp;
      vp.open(webm.wstring(), &eng, false, true, true);
      Sleep(350);
      if (!vp.error().empty() || vp.videoWidth() == 0 || eng.videoSamplesReceived() < 10000) {
        printf("FAIL VideoPlayer live playback: err=%s w=%u audioSamples=%llu\n",
               Narrow(vp.error()).c_str(), vp.videoWidth(),
               static_cast<unsigned long long>(eng.videoSamplesReceived()));
        ++failed;
      } else {
        printf("PASS VideoPlayer live playback: %ux%u pos=%.2fs dur=%.2fs audioSamples=%llu\n",
               vp.videoWidth(), vp.videoHeight(), vp.position(), vp.duration(),
               static_cast<unsigned long long>(eng.videoSamplesReceived()));
      }
      vp.stop();
    }
  }
  CoUninitialize();
  return failed ? 1 : 0;
}
