#include <windows.h>
#include <objbase.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

#include "../src/AnimatedImages.h"
#include "../src/Utf.h"

namespace fs = std::filesystem;

namespace {

uint32_t Crc32(const uint8_t* data, size_t len) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) {
    c ^= data[i];
    for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
  }
  return c ^ 0xFFFFFFFFu;
}

void PushBE32(std::vector<uint8_t>& v, uint32_t x) {
  v.push_back(static_cast<uint8_t>((x >> 24) & 0xFF));
  v.push_back(static_cast<uint8_t>((x >> 16) & 0xFF));
  v.push_back(static_cast<uint8_t>((x >> 8) & 0xFF));
  v.push_back(static_cast<uint8_t>(x & 0xFF));
}

void PushChunk(std::vector<uint8_t>& out, const char type[4], const std::vector<uint8_t>& data) {
  PushBE32(out, static_cast<uint32_t>(data.size()));
  size_t tpos = out.size();
  out.insert(out.end(), type, type + 4);
  out.insert(out.end(), data.begin(), data.end());
  PushBE32(out, Crc32(out.data() + tpos, 4 + data.size()));
}

// Builds a minimal valid 2-frame 2x2 APNG using stored zlib block (no external deps).
std::vector<uint8_t> MakeTestApng() {
  // 2x2 RGBA raw scanlines: 2 rows * (1 filter byte + 8 RGBA bytes) = 18 bytes
  auto makeZlib = [](uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    uint8_t raw[18] = {0, r, g, b, a, r, g, b, a, 0, r, g, b, a, r, g, b, a};
    // Adler32
    uint32_t s1 = 1, s2 = 0;
    for (uint8_t x : raw) {
      s1 = (s1 + x) % 65521;
      s2 = (s2 + s1) % 65521;
    }
    uint32_t adler = (s2 << 16) | s1;
    std::vector<uint8_t> z = {0x78, 0x01, 0x01, 18, 0, static_cast<uint8_t>(~18 & 0xFF), 0xFF};
    z.insert(z.end(), raw, raw + 18);
    PushBE32(z, adler);
    return z;
  };

  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  // IHDR 2x2 RGBA 8-bit
  std::vector<uint8_t> ihdr = {0, 0, 0, 2, 0, 0, 0, 2, 8, 6, 0, 0, 0};
  PushChunk(png, "IHDR", ihdr);
  // acTL: 2 frames, infinite loop
  std::vector<uint8_t> actl = {0, 0, 0, 2, 0, 0, 0, 0};
  PushChunk(png, "acTL", actl);
  // fcTL seq=0, 2x2 at 0,0, delay 5/100s
  std::vector<uint8_t> fctl0 = {0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 0, 100, 0, 0};
  PushChunk(png, "fcTL", fctl0);
  PushChunk(png, "IDAT", makeZlib(255, 0, 0, 255));
  // fcTL seq=1, 2x2 at 0,0, delay 12/100s
  std::vector<uint8_t> fctl1 = {0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 12, 0, 100, 0, 0};
  PushChunk(png, "fcTL", fctl1);
  // fdAT seq=2 + zlib
  std::vector<uint8_t> fdat = {0, 0, 0, 2};
  auto z2 = makeZlib(0, 255, 0, 255);
  fdat.insert(fdat.end(), z2.begin(), z2.end());
  PushChunk(png, "fdAT", fdat);
  PushChunk(png, "IEND", {});
  return png;
}

}  // namespace

int main() {
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  int failures = 0;

  fs::path tmp = fs::temp_directory_path() / L"rennode_anim_test";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp / L"assets" / L"images", ec);

  // 1. Test synthetic 2-frame APNG
  {
    auto apng = MakeTestApng();
    fs::path dst = tmp / L"assets" / L"images" / L"test.apng";
    std::ofstream f(dst, std::ios::binary);
    f.write(reinterpret_cast<const char*>(apng.data()), static_cast<std::streamsize>(apng.size()));
    f.close();

    ExtractedAnimation out;
    std::wstring err;
    bool ok = ExtractAndSaveAnimation(tmp.wstring(), "assets/images/test.apng", out, err);
    if (!ok || out.frames.size() != 2 || out.delays.size() != 2) {
      std::printf("FAIL APNG: ok=%d frames=%zu err=%s\n", ok, out.frames.size(), Narrow(err).c_str());
      ++failures;
    } else {
      std::printf("PASS APNG: %zu frames (%.2fs, %.2fs) -> %s\n", out.frames.size(), out.delays[0], out.delays[1], out.imageName.c_str());
    }
  }

  // 2. Test real GIF & animated WebP from workspace test folder if present
  fs::path testDir = fs::current_path().parent_path() / L"테스트용 움직이는 이미지";
  if (fs::exists(testDir)) {
    struct Case { const wchar_t* file; const char* rel; };
    Case cases[] = {
        {L"cat-cat-dance.gif", "assets/images/cat-cat-dance.gif"},
        {L"sample-animated-200x200.webp", "assets/images/sample-animated-200x200.webp"},
    };
    for (const auto& c : cases) {
      fs::path src = testDir / c.file;
      if (!fs::exists(src)) continue;
      fs::copy_file(src, tmp / L"assets" / L"images" / c.file, fs::copy_options::overwrite_existing, ec);
      ExtractedAnimation out;
      std::wstring err;
      bool ok = ExtractAndSaveAnimation(tmp.wstring(), c.rel, out, err);
      if (!ok || out.frames.size() <= 1) {
        std::printf("FAIL %s: ok=%d frames=%zu err=%s\n", c.rel, ok, out.frames.size(), Narrow(err).c_str());
        ++failures;
      } else {
        std::printf("PASS %s: %zu frames (first delay %.3fs) -> %s\n", c.rel, out.frames.size(), out.delays[0], out.imageName.c_str());
      }
    }
  }

  fs::remove_all(tmp, ec);
  CoUninitialize();
  return failures == 0 ? 0 : 1;
}
