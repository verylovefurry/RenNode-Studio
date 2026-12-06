#include "AnimatedImages.h"

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <sstream>

#include "App.h"
#include "Utf.h"

namespace {

bool EnsureDirTree(const std::wstring& dir) {
  int r = SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
  return r == ERROR_SUCCESS || r == ERROR_ALREADY_EXISTS || r == ERROR_FILE_EXISTS;
}

void RemoveDirTree(const std::wstring& dir) {
  std::error_code ec;
  std::filesystem::remove_all(std::filesystem::path(dir), ec);
}

template <class T>
void Release(T*& p) {
  if (p) {
    p->Release();
    p = nullptr;
  }
}

std::string LowerAscii(std::string s) {
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return s;
}

std::wstring ToBackslash(std::wstring s) {
  for (wchar_t& c : s)
    if (c == L'/') c = L'\\';
  return s;
}

// Same FNV-1a 32-bit hash over UTF-16 code units as core/studioService.ts saveAnimationFrames.
std::string HashBase36(const std::string& sourceRel) {
  std::wstring w = Widen(sourceRel);
  uint32_t h = 2166136261u;
  for (wchar_t c : w) {
    h ^= static_cast<uint32_t>(c);
    h *= 16777619u;
  }
  if (h == 0) return "0";
  static const char kDigits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
  std::string out;
  while (h > 0) {
    out.push_back(kDigits[h % 36]);
    h /= 36;
  }
  std::reverse(out.begin(), out.end());
  return out;
}

uint32_t ReadBE32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}
uint16_t ReadBE16(const uint8_t* p) {
  return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}
uint32_t ReadLE32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
uint32_t ReadLE24(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16);
}
void WriteBE32(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>((v >> 24) & 0xFF);
  p[1] = static_cast<uint8_t>((v >> 16) & 0xFF);
  p[2] = static_cast<uint8_t>((v >> 8) & 0xFF);
  p[3] = static_cast<uint8_t>(v & 0xFF);
}
void WriteLE32(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFF);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
  p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
  p[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}
void WriteLE24(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFF);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
  p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
}

uint32_t PngCrc32(const uint8_t* data, size_t len) {
  static uint32_t table[256];
  static bool ready = false;
  if (!ready) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      table[i] = c;
    }
    ready = true;
  }
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}

void AppendPngChunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t len) {
  uint8_t hdr[8];
  WriteBE32(hdr, static_cast<uint32_t>(len));
  std::memcpy(hdr + 4, type, 4);
  out.insert(out.end(), hdr, hdr + 8);
  size_t typePos = out.size() - 4;
  if (len > 0 && data) out.insert(out.end(), data, data + len);
  uint32_t crc = PngCrc32(out.data() + typePos, 4 + len);
  uint8_t crcBuf[4];
  WriteBE32(crcBuf, crc);
  out.insert(out.end(), crcBuf, crcBuf + 4);
}

bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>& out) {
  HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER sz{};
  bool ok = GetFileSizeEx(h, &sz) && sz.QuadPart > 0 && sz.QuadPart <= 128LL * 1024 * 1024;
  if (ok) {
    out.resize(static_cast<size_t>(sz.QuadPart));
    DWORD got = 0;
    ok = ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &got, nullptr) && got == out.size();
  }
  CloseHandle(h);
  return ok;
}

// Straight BGRA alpha-over compositing onto canvas (canvas is straight BGRA).
void BlitBgra(std::vector<uint8_t>& canvas, UINT cw, UINT ch,
              const std::vector<uint8_t>& src, UINT sw, UINT sh,
              int dx, int dy, bool blendOver) {
  for (UINT y = 0; y < sh; ++y) {
    int ty = dy + static_cast<int>(y);
    if (ty < 0 || static_cast<UINT>(ty) >= ch) continue;
    for (UINT x = 0; x < sw; ++x) {
      int tx = dx + static_cast<int>(x);
      if (tx < 0 || static_cast<UINT>(tx) >= cw) continue;
      const uint8_t* sp = &src[(static_cast<size_t>(y) * sw + x) * 4];
      uint8_t* dp = &canvas[(static_cast<size_t>(ty) * cw + tx) * 4];
      if (!blendOver) {
        dp[0] = sp[0];
        dp[1] = sp[1];
        dp[2] = sp[2];
        dp[3] = sp[3];
      } else {
        uint32_t sa = sp[3];
        if (sa == 0) continue;
        if (sa == 255 || dp[3] == 0) {
          dp[0] = sp[0];
          dp[1] = sp[1];
          dp[2] = sp[2];
          dp[3] = sp[3];
        } else {
          uint32_t da = dp[3];
          uint32_t inv = 255 - sa;
          uint32_t oa = sa + (da * inv + 127) / 255;
          if (oa == 0) {
            dp[0] = dp[1] = dp[2] = dp[3] = 0;
          } else {
            for (int c = 0; c < 3; ++c) {
              uint32_t num = sp[c] * sa * 255 + dp[c] * da * inv;
              dp[c] = static_cast<uint8_t>(std::min<uint32_t>(255, (num + (oa * 255) / 2) / (oa * 255)));
            }
            dp[3] = static_cast<uint8_t>(std::min<uint32_t>(255, oa));
          }
        }
      }
    }
  }
}

void ClearRectBgra(std::vector<uint8_t>& canvas, UINT cw, UINT ch, int rx, int ry, UINT rw, UINT rh, uint32_t bgra = 0) {
  uint8_t b = static_cast<uint8_t>(bgra & 0xFF);
  uint8_t g = static_cast<uint8_t>((bgra >> 8) & 0xFF);
  uint8_t r = static_cast<uint8_t>((bgra >> 16) & 0xFF);
  uint8_t a = static_cast<uint8_t>((bgra >> 24) & 0xFF);
  for (UINT y = 0; y < rh; ++y) {
    int ty = ry + static_cast<int>(y);
    if (ty < 0 || static_cast<UINT>(ty) >= ch) continue;
    for (UINT x = 0; x < rw; ++x) {
      int tx = rx + static_cast<int>(x);
      if (tx < 0 || static_cast<UINT>(tx) >= cw) continue;
      uint8_t* dp = &canvas[(static_cast<size_t>(ty) * cw + tx) * 4];
      dp[0] = b;
      dp[1] = g;
      dp[2] = r;
      dp[3] = a;
    }
  }
}

bool DecodeWicFrameToBgra(IWICImagingFactory* wic, IWICBitmapFrameDecode* frame,
                          UINT& w, UINT& h, std::vector<uint8_t>& out) {
  w = h = 0;
  if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || w > 16384 || h > 16384) return false;
  IWICFormatConverter* conv = nullptr;
  bool ok = false;
  if (SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
      SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
    UINT stride = w * 4;
    out.resize(static_cast<size_t>(stride) * h);
    ok = SUCCEEDED(conv->CopyPixels(nullptr, stride, static_cast<UINT>(out.size()), out.data()));
  }
  Release(conv);
  return ok;
}

bool DecodeMemoryToBgra(IWICImagingFactory* wic, const uint8_t* data, size_t size,
                        UINT& w, UINT& h, std::vector<uint8_t>& out) {
  IWICStream* stream = nullptr;
  IWICBitmapDecoder* dec = nullptr;
  IWICBitmapFrameDecode* frame = nullptr;
  bool ok = false;
  if (SUCCEEDED(wic->CreateStream(&stream)) &&
      SUCCEEDED(stream->InitializeFromMemory(const_cast<BYTE*>(data), static_cast<DWORD>(size))) &&
      SUCCEEDED(wic->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &dec)) &&
      SUCCEEDED(dec->GetFrame(0, &frame))) {
    ok = DecodeWicFrameToBgra(wic, frame, w, h, out);
  }
  Release(frame);
  Release(dec);
  Release(stream);
  return ok;
}

bool EncodeBgraToPngFile(IWICImagingFactory* wic, const std::wstring& path,
                         UINT w, UINT h, const std::vector<uint8_t>& bgra) {
  IWICStream* stream = nullptr;
  IWICBitmapEncoder* enc = nullptr;
  IWICBitmapFrameEncode* frame = nullptr;
  bool ok = false;
  if (SUCCEEDED(wic->CreateStream(&stream)) &&
      SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
      SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
      SUCCEEDED(enc->Initialize(stream, WICBitmapEncoderNoCache)) &&
      SUCCEEDED(enc->CreateNewFrame(&frame, nullptr)) &&
      SUCCEEDED(frame->Initialize(nullptr)) &&
      SUCCEEDED(frame->SetSize(w, h))) {
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    if (SUCCEEDED(frame->SetPixelFormat(&fmt)) &&
        SUCCEEDED(frame->WritePixels(h, w * 4, static_cast<UINT>(bgra.size()), const_cast<BYTE*>(bgra.data()))) &&
        SUCCEEDED(frame->Commit()) &&
        SUCCEEDED(enc->Commit())) {
      ok = true;
    }
  }
  Release(frame);
  Release(enc);
  Release(stream);
  return ok;
}

bool ReadMetaUint(IWICMetadataQueryReader* q, const wchar_t* name, uint32_t& out) {
  if (!q) return false;
  PROPVARIANT v;
  PropVariantInit(&v);
  bool ok = false;
  if (SUCCEEDED(q->GetMetadataByName(name, &v))) {
    if (v.vt == VT_UI1) { out = v.bVal; ok = true; }
    else if (v.vt == VT_UI2) { out = v.uiVal; ok = true; }
    else if (v.vt == VT_UI4) { out = v.ulVal; ok = true; }
    else if (v.vt == VT_I2 && v.iVal >= 0) { out = static_cast<uint32_t>(v.iVal); ok = true; }
    else if (v.vt == VT_I4 && v.lVal >= 0) { out = static_cast<uint32_t>(v.lVal); ok = true; }
  }
  PropVariantClear(&v);
  return ok;
}

struct FrameSaver {
  IWICImagingFactory* wic = nullptr;
  std::wstring absDir;
  std::string relDir;
  std::vector<std::string> rels;
  std::vector<double> delays;

  bool prepareDir() {
    RemoveDirTree(absDir);
    return EnsureDirTree(absDir);
  }

  bool saveFrame(UINT w, UINT h, const std::vector<uint8_t>& bgra, double delaySec, std::wstring& error) {
    char name[32];
    snprintf(name, sizeof name, "f%03zu.png", rels.size());
    std::wstring dst = absDir + L"\\" + Widen(name);
    if (!EncodeBgraToPngFile(wic, dst, w, h, bgra)) {
      error = tx("애니메이션 프레임을 저장하지 못했습니다.");
      return false;
    }
    rels.push_back(relDir + "/" + name);
    delays.push_back(std::max(0.02, delaySec > 0.0 ? delaySec : 0.1));
    return true;
  }
};

// ---- 1. GIF (Windows WIC decoder + GIF logical canvas + disposal) ---------------------------
bool ExtractGif(IWICImagingFactory* wic, const std::wstring& absPath, FrameSaver& saver, std::wstring& error) {
  IWICBitmapDecoder* dec = nullptr;
  if (FAILED(wic->CreateDecoderFromFilename(absPath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) {
    return false;
  }
  UINT count = 0;
  dec->GetFrameCount(&count);
  if (count <= 1) {
    Release(dec);
    return false;  // still image
  }
  if (count > kMaxAnimationFrames) {
    Release(dec);
    error = tx("프레임이 너무 많습니다 ({0}개, 최대 {1}개).", {std::to_wstring(count), std::to_wstring(kMaxAnimationFrames)});
    return false;
  }

  UINT canvasW = 0, canvasH = 0;
  IWICMetadataQueryReader* containerMeta = nullptr;
  if (SUCCEEDED(dec->GetMetadataQueryReader(&containerMeta))) {
    uint32_t lw = 0, lh = 0;
    if (ReadMetaUint(containerMeta, L"/logscrdesc/Width", lw)) canvasW = lw;
    if (ReadMetaUint(containerMeta, L"/logscrdesc/Height", lh)) canvasH = lh;
  }
  Release(containerMeta);

  if (canvasW == 0 || canvasH == 0) {
    IWICBitmapFrameDecode* f0 = nullptr;
    if (SUCCEEDED(dec->GetFrame(0, &f0))) f0->GetSize(&canvasW, &canvasH);
    Release(f0);
  }
  if (canvasW == 0 || canvasH == 0 || canvasW > 16384 || canvasH > 16384) {
    Release(dec);
    return false;
  }

  if (!saver.prepareDir()) {
    Release(dec);
    error = tx("애니메이션 폴더를 만들지 못했습니다.");
    return false;
  }

  std::vector<uint8_t> canvas(static_cast<size_t>(canvasW) * canvasH * 4, 0);
  std::vector<uint8_t> prevCanvas;
  bool ok = true;

  for (UINT i = 0; i < count; ++i) {
    IWICBitmapFrameDecode* frame = nullptr;
    if (FAILED(dec->GetFrame(i, &frame))) {
      ok = false;
      error = tx("GIF 프레임을 읽지 못했습니다.");
      break;
    }
    uint32_t left = 0, top = 0, delayCs = 10, disposal = 0;
    IWICMetadataQueryReader* fm = nullptr;
    if (SUCCEEDED(frame->GetMetadataQueryReader(&fm))) {
      ReadMetaUint(fm, L"/imgdesc/Left", left);
      ReadMetaUint(fm, L"/imgdesc/Top", top);
      if (!ReadMetaUint(fm, L"/grctlext/Delay", delayCs) || delayCs == 0) delayCs = 10;
      ReadMetaUint(fm, L"/grctlext/Disposal", disposal);
    }
    Release(fm);

    UINT fw = 0, fh = 0;
    std::vector<uint8_t> frameBgra;
    if (!DecodeWicFrameToBgra(wic, frame, fw, fh, frameBgra)) {
      Release(frame);
      ok = false;
      error = tx("GIF 프레임을 디코딩하지 못했습니다.");
      break;
    }
    Release(frame);

    if (disposal == 3) prevCanvas = canvas;
    BlitBgra(canvas, canvasW, canvasH, frameBgra, fw, fh, static_cast<int>(left), static_cast<int>(top), true);

    double delaySec = std::max(0.02, static_cast<double>(delayCs) * 0.01);
    if (!saver.saveFrame(canvasW, canvasH, canvas, delaySec, error)) {
      ok = false;
      break;
    }

    if (disposal == 2) {
      ClearRectBgra(canvas, canvasW, canvasH, static_cast<int>(left), static_cast<int>(top), fw, fh, 0);
    } else if (disposal == 3 && !prevCanvas.empty()) {
      canvas = prevCanvas;
    }
  }

  Release(dec);
  return ok;
}

// ---- 2. APNG (Pure C++20 chunk parser + WIC per-frame PNG decode) ---------------------------
struct ApngFrame {
  uint32_t width = 0, height = 0, xOffset = 0, yOffset = 0;
  uint16_t delayNum = 1, delayDen = 10;
  uint8_t disposeOp = 0, blendOp = 0;
  std::vector<std::vector<uint8_t>> idats;
};

bool ExtractApng(IWICImagingFactory* wic, const std::vector<uint8_t>& bytes, FrameSaver& saver, std::wstring& error) {
  static const uint8_t kSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  if (bytes.size() < 33 || std::memcmp(bytes.data(), kSig, 8) != 0) return false;

  std::vector<uint8_t> ihdr;
  std::vector<std::pair<std::string, std::vector<uint8_t>>> sharedChunks;
  uint32_t numFrames = 0;
  std::vector<ApngFrame> frames;
  bool seenActl = false;

  size_t pos = 8;
  while (pos + 12 <= bytes.size()) {
    uint32_t len = ReadBE32(bytes.data() + pos);
    if (pos + 12 + len > bytes.size()) break;
    std::string type(reinterpret_cast<const char*>(bytes.data() + pos + 4), 4);
    const uint8_t* data = bytes.data() + pos + 8;

    if (type == "IHDR" && len == 13) {
      ihdr.assign(data, data + 13);
    } else if (type == "acTL" && len >= 8) {
      seenActl = true;
      numFrames = ReadBE32(data);
    } else if (type == "PLTE" || type == "tRNS" || type == "gAMA" || type == "cHRM" || type == "sRGB" || type == "iCCP") {
      sharedChunks.push_back({type, std::vector<uint8_t>(data, data + len)});
    } else if (type == "fcTL" && len >= 26) {
      ApngFrame f;
      f.width = ReadBE32(data + 4);
      f.height = ReadBE32(data + 8);
      f.xOffset = ReadBE32(data + 12);
      f.yOffset = ReadBE32(data + 16);
      f.delayNum = ReadBE16(data + 20);
      f.delayDen = ReadBE16(data + 22);
      f.disposeOp = data[24];
      f.blendOp = data[25];
      frames.push_back(std::move(f));
    } else if (type == "IDAT") {
      if (!frames.empty()) frames.back().idats.emplace_back(data, data + len);
    } else if (type == "fdAT" && len > 4) {
      if (!frames.empty()) frames.back().idats.emplace_back(data + 4, data + len);
    } else if (type == "IEND") {
      break;
    }
    pos += 12 + len;
  }

  if (!seenActl || ihdr.size() != 13 || frames.size() <= 1) return false;
  if (frames.size() > kMaxAnimationFrames || numFrames > kMaxAnimationFrames) {
    size_t n = std::max<size_t>(frames.size(), numFrames);
    error = tx("프레임이 너무 많습니다 ({0}개, 최대 {1}개).", {std::to_wstring(n), std::to_wstring(kMaxAnimationFrames)});
    return false;
  }

  UINT canvasW = ReadBE32(ihdr.data());
  UINT canvasH = ReadBE32(ihdr.data() + 4);
  if (canvasW == 0 || canvasH == 0 || canvasW > 16384 || canvasH > 16384) return false;

  if (!saver.prepareDir()) {
    error = tx("애니메이션 폴더를 만들지 못했습니다.");
    return false;
  }

  std::vector<uint8_t> canvas(static_cast<size_t>(canvasW) * canvasH * 4, 0);
  std::vector<uint8_t> prevCanvas;

  for (const ApngFrame& f : frames) {
    if (f.idats.empty() || f.width == 0 || f.height == 0) continue;

    // Build a standalone PNG in memory for this frame.
    std::vector<uint8_t> png(kSig, kSig + 8);
    std::vector<uint8_t> fIhdr = ihdr;
    WriteBE32(fIhdr.data(), f.width);
    WriteBE32(fIhdr.data() + 4, f.height);
    AppendPngChunk(png, "IHDR", fIhdr.data(), fIhdr.size());
    for (const auto& sc : sharedChunks) AppendPngChunk(png, sc.first.c_str(), sc.second.data(), sc.second.size());
    for (const auto& idat : f.idats) AppendPngChunk(png, "IDAT", idat.data(), idat.size());
    AppendPngChunk(png, "IEND", nullptr, 0);

    UINT fw = 0, fh = 0;
    std::vector<uint8_t> frameBgra;
    if (!DecodeMemoryToBgra(wic, png.data(), png.size(), fw, fh, frameBgra)) {
      error = tx("APNG 프레임을 디코딩하지 못했습니다.");
      return false;
    }

    if (f.disposeOp == 2) prevCanvas = canvas;
    BlitBgra(canvas, canvasW, canvasH, frameBgra, fw, fh, static_cast<int>(f.xOffset), static_cast<int>(f.yOffset), f.blendOp == 1);

    double den = f.delayDen == 0 ? 100.0 : static_cast<double>(f.delayDen);
    double delaySec = f.delayNum == 0 ? 0.1 : std::max(0.02, static_cast<double>(f.delayNum) / den);
    if (!saver.saveFrame(canvasW, canvasH, canvas, delaySec, error)) return false;

    if (f.disposeOp == 1) {
      ClearRectBgra(canvas, canvasW, canvasH, static_cast<int>(f.xOffset), static_cast<int>(f.yOffset), fw, fh, 0);
    } else if (f.disposeOp == 2 && !prevCanvas.empty()) {
      canvas = prevCanvas;
    }
  }

  return !saver.rels.empty();
}

// ---- 3. Animated WebP (RIFF VP8X/ANIM/ANMF parser + WIC single-frame decode) ----------------
struct WebpFrame {
  uint32_t x = 0, y = 0, w = 0, h = 0, durationMs = 100;
  bool blendOver = true;
  bool disposeBg = false;
  const uint8_t* payload = nullptr;
  size_t payloadLen = 0;
};

bool BuildStandaloneWebp(const WebpFrame& f, std::vector<uint8_t>& out) {
  // Inspect sub-chunks inside ANMF payload (ALPH, VP8 , VP8L)
  bool hasAlph = false;
  size_t pos = 0;
  size_t validEnd = 0;
  while (pos + 8 <= f.payloadLen) {
    uint32_t sz = ReadLE32(f.payload + pos + 4);
    size_t padded = (sz + 1u) & ~1u;
    if (pos + 8 + sz > f.payloadLen) break;
    if (std::memcmp(f.payload + pos, "ALPH", 4) == 0) hasAlph = true;
    validEnd = std::min(f.payloadLen, pos + 8 + padded);
    pos += 8 + padded;
  }
  if (validEnd == 0) return false;

  out.clear();
  if (hasAlph) {
    // Extended WebP requires a VP8X chunk advertising alpha + canvas dimensions.
    uint32_t riffSize = static_cast<uint32_t>(4 + 18 + validEnd);
    out.resize(12 + 18);
    std::memcpy(out.data(), "RIFF", 4);
    WriteLE32(out.data() + 4, riffSize);
    std::memcpy(out.data() + 8, "WEBP", 4);
    std::memcpy(out.data() + 12, "VP8X", 4);
    WriteLE32(out.data() + 16, 10);
    out[20] = 0x10;  // Alpha flag
    out[21] = out[22] = out[23] = 0;
    WriteLE24(out.data() + 24, f.w > 0 ? f.w - 1 : 0);
    WriteLE24(out.data() + 27, f.h > 0 ? f.h - 1 : 0);
    out.insert(out.end(), f.payload, f.payload + validEnd);
  } else {
    uint32_t riffSize = static_cast<uint32_t>(4 + validEnd);
    out.resize(12);
    std::memcpy(out.data(), "RIFF", 4);
    WriteLE32(out.data() + 4, riffSize);
    std::memcpy(out.data() + 8, "WEBP", 4);
    out.insert(out.end(), f.payload, f.payload + validEnd);
  }
  return true;
}

bool ExtractWebp(IWICImagingFactory* wic, const std::vector<uint8_t>& bytes, FrameSaver& saver, std::wstring& error) {
  if (bytes.size() < 20 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WEBP", 4) != 0) {
    return false;
  }

  UINT canvasW = 0, canvasH = 0;
  uint32_t bgBgra = 0;
  bool hasAnim = false;
  std::vector<WebpFrame> frames;

  size_t pos = 12;
  while (pos + 8 <= bytes.size()) {
    uint32_t sz = ReadLE32(bytes.data() + pos + 4);
    size_t padded = (sz + 1u) & ~1u;
    if (pos + 8 + sz > bytes.size()) break;
    const uint8_t* data = bytes.data() + pos + 8;

    if (std::memcmp(bytes.data() + pos, "VP8X", 4) == 0 && sz >= 10) {
      hasAnim = (data[0] & 0x02) != 0;
      canvasW = ReadLE24(data + 4) + 1;
      canvasH = ReadLE24(data + 7) + 1;
    } else if (std::memcmp(bytes.data() + pos, "ANIM", 4) == 0 && sz >= 6) {
      hasAnim = true;
      bgBgra = ReadLE32(data);  // WebP ANIM background color is stored in BGRA byte order
    } else if (std::memcmp(bytes.data() + pos, "ANMF", 4) == 0 && sz > 16) {
      WebpFrame f;
      f.x = ReadLE24(data + 0) * 2;
      f.y = ReadLE24(data + 3) * 2;
      f.w = ReadLE24(data + 6) + 1;
      f.h = ReadLE24(data + 9) + 1;
      f.durationMs = ReadLE24(data + 12);
      uint8_t flags = data[15];
      f.disposeBg = (flags & 0x01) != 0;
      f.blendOver = (flags & 0x02) == 0;  // bit 1 == 0 means alpha blend, 1 means do not blend
      f.payload = data + 16;
      f.payloadLen = sz - 16;
      frames.push_back(f);
    }
    pos += 8 + padded;
  }

  if (!hasAnim || frames.size() <= 1 || canvasW == 0 || canvasH == 0 || canvasW > 16384 || canvasH > 16384) {
    return false;
  }
  if (frames.size() > kMaxAnimationFrames) {
    error = tx("프레임이 너무 많습니다 ({0}개, 최대 {1}개).", {std::to_wstring(frames.size()), std::to_wstring(kMaxAnimationFrames)});
    return false;
  }

  if (!saver.prepareDir()) {
    error = tx("애니메이션 폴더를 만들지 못했습니다.");
    return false;
  }

  std::vector<uint8_t> canvas(static_cast<size_t>(canvasW) * canvasH * 4, 0);
  ClearRectBgra(canvas, canvasW, canvasH, 0, 0, canvasW, canvasH, bgBgra);

  std::vector<uint8_t> singleWebp;
  for (const WebpFrame& f : frames) {
    if (!BuildStandaloneWebp(f, singleWebp)) continue;
    UINT fw = 0, fh = 0;
    std::vector<uint8_t> frameBgra;
    if (!DecodeMemoryToBgra(wic, singleWebp.data(), singleWebp.size(), fw, fh, frameBgra)) {
      error = tx("WebP 프레임을 디코딩하지 못했습니다 (Windows WebP 코덱을 확인하세요).");
      return false;
    }
    BlitBgra(canvas, canvasW, canvasH, frameBgra, fw, fh, static_cast<int>(f.x), static_cast<int>(f.y), f.blendOver);
    double delaySec = f.durationMs == 0 ? 0.1 : std::max(0.02, static_cast<double>(f.durationMs) / 1000.0);
    if (!saver.saveFrame(canvasW, canvasH, canvas, delaySec, error)) return false;

    if (f.disposeBg) {
      ClearRectBgra(canvas, canvasW, canvasH, static_cast<int>(f.x), static_cast<int>(f.y), fw, fh, bgBgra);
    }
  }

  return !saver.rels.empty();
}

}  // namespace

bool MayBeAnimatedImage(const std::string& relPath) {
  size_t dot = relPath.find_last_of('.');
  if (dot == std::string::npos) return false;
  std::string ext = LowerAscii(relPath.substr(dot));
  return ext == ".gif" || ext == ".webp" || ext == ".png" || ext == ".apng";
}

bool ExtractAndSaveAnimation(const std::wstring& projectDir,
                             const std::string& sourceRelPath,
                             ExtractedAnimation& out,
                             std::wstring& error) {
  error.clear();
  if (!MayBeAnimatedImage(sourceRelPath)) return false;

  std::wstring absPath = projectDir + L"\\" + ToBackslash(Widen(sourceRelPath));
  std::vector<uint8_t> bytes;
  if (!ReadFileBytes(absPath, bytes)) return false;

  IWICImagingFactory* wic = nullptr;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) {
    error = tx("이미지 디코더(WIC)를 초기화하지 못했습니다.");
    return false;
  }

  std::string id = HashBase36(sourceRelPath);
  FrameSaver saver;
  saver.wic = wic;
  saver.relDir = "assets/anim/" + id;
  saver.absDir = projectDir + L"\\assets\\anim\\" + Widen(id);

  bool extracted = false;
  if (bytes.size() >= 6 && (std::memcmp(bytes.data(), "GIF87a", 6) == 0 || std::memcmp(bytes.data(), "GIF89a", 6) == 0)) {
    extracted = ExtractGif(wic, absPath, saver, error);
  } else if (bytes.size() >= 12 && std::memcmp(bytes.data(), "RIFF", 4) == 0 && std::memcmp(bytes.data() + 8, "WEBP", 4) == 0) {
    extracted = ExtractWebp(wic, bytes, saver, error);
  } else if (bytes.size() >= 8 && bytes[0] == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' && bytes[3] == 'G') {
    extracted = ExtractApng(wic, bytes, saver, error);
  }

  Release(wic);

  if (!extracted) {
    // Clean up any partial directory on error.
    if (!error.empty()) RemoveDirTree(saver.absDir);
    return false;
  }

  out.imageName = "rn_anim_" + id;
  out.frames = std::move(saver.rels);
  out.delays = std::move(saver.delays);
  return true;
}

int RegisterProjectAnimation(const std::wstring& projectDir,
                             Json& project,
                             const std::string& relPath,
                             std::wstring& error) {
  error.clear();
  if (!MayBeAnimatedImage(relPath)) return 0;
  Json* anims = project.find("animations");
  if (anims && anims->isObject() && anims->find(relPath)) return 0;

  ExtractedAnimation info;
  if (!ExtractAndSaveAnimation(projectDir, relPath, info, error)) {
    return error.empty() ? 0 : -1;
  }

  Json entry = Json::Object();
  entry.set("imageName", Json::String(info.imageName));
  Json frames = Json::Array();
  for (const std::string& f : info.frames) frames.push(Json::String(f));
  entry.set("frames", std::move(frames));
  Json delays = Json::Array();
  for (double d : info.delays) delays.push(Json::Number(d));
  entry.set("delays", std::move(delays));

  if (!anims || !anims->isObject()) {
    project.set("animations", Json::Object());
    anims = project.find("animations");
  }
  anims->set(relPath, std::move(entry));
  return static_cast<int>(info.frames.size());
}

std::string ActiveAnimationFramePath(const Json& project, const std::string& relPath, double nowSec) {
  const Json* anims = project.find("animations");
  if (!anims || !anims->isObject()) return relPath;
  const Json* entry = anims->find(relPath);
  if (!entry || !entry->isObject()) return relPath;
  const Json* frames = entry->find("frames");
  const Json* delays = entry->find("delays");
  if (!frames || !frames->isArray() || frames->size() == 0) return relPath;

  double total = 0.0;
  for (size_t i = 0; i < frames->size(); ++i) {
    double d = (delays && delays->isArray() && i < delays->size() && (*delays)[i].isNumber())
                   ? std::max(0.02, (*delays)[i].asNumber())
                   : 0.1;
    total += d;
  }
  if (total <= 0.0) return (*frames)[0].str();
  double t = std::fmod(std::max(0.0, nowSec), total);
  double acc = 0.0;
  for (size_t i = 0; i < frames->size(); ++i) {
    double d = (delays && delays->isArray() && i < delays->size() && (*delays)[i].isNumber())
                   ? std::max(0.02, (*delays)[i].asNumber())
                   : 0.1;
    acc += d;
    if (t < acc) return (*frames)[i].str();
  }
  return (*frames)[frames->size() - 1].str();
}

bool ProjectHasAnimations(const Json& project) {
  const Json* anims = project.find("animations");
  return anims && anims->isObject() && !anims->members().empty();
}

double AnimNowSec() { return static_cast<double>(GetTickCount64()) * 0.001; }
