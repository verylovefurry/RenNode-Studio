#include "Watermark.h"

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include "Utf.h"
#include "Zip.h"

namespace fs = std::filesystem;

namespace {

// Domain separation salt & masks for RenNode Studio Free Edition forensic verification.
constexpr char kAuthPrefix[] = "RenNodeStudio::FreeEdition::RNF1::";
constexpr char kAuthSalt[] = "::8F3C91D4A7B26E50::RN-FREE-V1";

// XOR mask for 6-uint32 AST/bytecode calibration tuples (keeps constants non-obvious in .rpy/.rpyc).
constexpr uint32_t kTupleXor[6] = {
    0x6A09E667u, 0xBB67AE85u, 0x3C6EF372u, 0xA54FF53Au, 0x510E527Fu, 0x9B05688Cu,
};

// Visible watermark label (split & XOR-encoded across 3 separate .rpy files at runtime).
constexpr char kVisibleLabel[] = "Made with RenNode Studio (Free)";
constexpr uint8_t kVisKeyA = 0x5Au;
constexpr uint8_t kVisKeyB = 0xA7u;
constexpr uint8_t kVisKeyC = 0x3Du;

// PNG private ancillary safe-to-copy chunk type ("rnFd": ancillary, private, reserved-upper, safe-to-copy).
constexpr uint8_t kPngChunkType[4] = {'r', 'n', 'F', 'd'};

uint32_t ReadBE32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}
uint32_t ReadLE32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
void WriteBE32(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>((v >> 24) & 0xFFu);
  p[1] = static_cast<uint8_t>((v >> 16) & 0xFFu);
  p[2] = static_cast<uint8_t>((v >> 8) & 0xFFu);
  p[3] = static_cast<uint8_t>(v & 0xFFu);
}

bool Sha256(const void* data, size_t len, uint8_t out[32]) {
  BCRYPT_ALG_HANDLE alg = nullptr;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return false;
  BCRYPT_HASH_HANDLE hash = nullptr;
  bool ok = false;
  if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
    if (BCryptHashData(hash, const_cast<PUCHAR>(static_cast<const UCHAR*>(data)), static_cast<ULONG>(len), 0) == 0 &&
        BCryptFinishHash(hash, out, 32, 0) == 0) {
      ok = true;
    }
    BCryptDestroyHash(hash);
  }
  BCryptCloseAlgorithmProvider(alg, 0);
  return ok;
}

void ComputeAuthTag(const uint8_t header16[16], uint8_t tag8[8]) {
  std::vector<uint8_t> msg;
  msg.insert(msg.end(), kAuthPrefix, kAuthPrefix + sizeof(kAuthPrefix) - 1);
  msg.insert(msg.end(), header16, header16 + 16);
  msg.insert(msg.end(), kAuthSalt, kAuthSalt + sizeof(kAuthSalt) - 1);
  uint8_t digest[32]{};
  Sha256(msg.data(), msg.size(), digest);
  std::memcpy(tag8, digest, 8);
}

std::wstring LowerW(std::wstring s) {
  CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
  return s;
}

bool EndsWithW(const std::wstring& s, const wchar_t* suffix) {
  size_t n = wcslen(suffix);
  return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

bool ReadBinaryFile(const fs::path& p, std::vector<uint8_t>& out, size_t maxBytes = 128u * 1024u * 1024u) {
  out.clear();
  std::ifstream f(p, std::ios::binary | std::ios::ate);
  if (!f) return false;
  std::streamsize sz = f.tellg();
  if (sz < 0 || static_cast<size_t>(sz) > maxBytes) return false;
  out.resize(static_cast<size_t>(sz));
  f.seekg(0);
  return sz == 0 || static_cast<bool>(f.read(reinterpret_cast<char*>(out.data()), sz));
}

bool WriteBinaryFile(const fs::path& p, const std::vector<uint8_t>& data) {
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  if (!data.empty()) f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  return f.good();
}

// Encodes 24-byte token into 6 uint32_t values (XOR-masked with kTupleXor).
void TokenToWords(const uint8_t raw[24], uint32_t out[6]) {
  for (int i = 0; i < 6; ++i) out[i] = ReadBE32(raw + i * 4) ^ kTupleXor[i];
}

// Attempts to decode 6 uint32_t values back into a verified FreeWatermarkToken.
bool WordsToVerifiedToken(const uint32_t words[6], FreeWatermarkToken& out) {
  uint8_t raw[24];
  for (int i = 0; i < 6; ++i) WriteBE32(raw + i * 4, words[i] ^ kTupleXor[i]);
  return VerifyFreeToken(raw, out);
}

std::string FormatWordsTuple(const uint32_t words[6]) {
  char buf[128];
  snprintf(buf, sizeof(buf), "(0x%08Xu, 0x%08Xu, 0x%08Xu, 0x%08Xu, 0x%08Xu, 0x%08Xu)",
           words[0], words[1], words[2], words[3], words[4], words[5]);
  // Python integer literals do not use 'u' suffix!
  snprintf(buf, sizeof(buf), "(0x%08X, 0x%08X, 0x%08X, 0x%08X, 0x%08X, 0x%08X)",
           words[0], words[1], words[2], words[3], words[4], words[5]);
  return buf;
}

std::string FormatByteTuple(const char* s, size_t start, size_t len, uint8_t xorKey) {
  std::string out = "(";
  for (size_t i = 0; i < len; ++i) {
    if (i > 0) out += ", ";
    char b[16];
    snprintf(b, sizeof(b), "%u", static_cast<unsigned>(static_cast<uint8_t>(s[start + i]) ^ xorKey));
    out += b;
  }
  if (len == 1) out += ",";
  out += ")";
  return out;
}

// ---------------------------------------------------------------------------------------------------
// Layer 3: Trailing-space steganography in .rpy scripts (4 bits per line, space-only, zero tabs!)
// Encoding:
//   Sync marker: two consecutive lines ending with 17 spaces then 18 spaces.
//   Payload: 48 nibbles (24 bytes = 48 * 4 bits), each nibble N (0..15) encoded as (N + 1) trailing spaces.
//   Safe lines: skipped inside triple-quoted strings (""" or ''') and skipped if line ends with '\'.

void EmbedTrailingSpaceStego(std::string& text, const uint8_t raw[24]) {
  // Build the 50 trailing-space counts: [17, 18, nibble0+1, nibble1+1, ..., nibble47+1].
  std::vector<int> counts;
  counts.reserve(50);
  counts.push_back(17);
  counts.push_back(18);
  for (int i = 0; i < 24; ++i) {
    counts.push_back(((raw[i] >> 4) & 0x0F) + 1);
    counts.push_back((raw[i] & 0x0F) + 1);
  }

  // Split lines preserving \n.
  std::vector<std::string> lines;
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t nl = text.find('\n', pos);
    std::string line = (nl == std::string::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    lines.push_back(std::move(line));
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }

  // Find eligible lines (outside triple-quoted strings and not ending with backslash).
  std::vector<size_t> eligible;
  bool inTripleDouble = false, inTripleSingle = false;
  for (size_t i = 0; i < lines.size(); ++i) {
    const std::string& ln = lines[i];
    bool wasTriple = inTripleDouble || inTripleSingle;
    for (size_t k = 0; k + 2 < ln.size(); ++k) {
      if (!inTripleSingle && ln.compare(k, 3, "\"\"\"") == 0) {
        inTripleDouble = !inTripleDouble;
        k += 2;
      } else if (!inTripleDouble && ln.compare(k, 3, "'''") == 0) {
        inTripleSingle = !inTripleSingle;
        k += 2;
      }
    }
    if (wasTriple || inTripleDouble || inTripleSingle) continue;
    // Strip any pre-existing trailing spaces so counts are exact.
    while (!lines[i].empty() && lines[i].back() == ' ') lines[i].pop_back();
    if (!lines[i].empty() && lines[i].back() == '\\') continue;
    eligible.push_back(i);
  }

  // If the script is very short, append subtle blank/comment padding lines so the full 50-line carrier fits cleanly.
  while (eligible.size() < counts.size()) {
    lines.push_back("");
    eligible.push_back(lines.size() - 1);
  }

  // Embed stego counts across the first 50 eligible lines.
  for (size_t c = 0; c < counts.size(); ++c) {
    lines[eligible[c]].append(static_cast<size_t>(counts[c]), ' ');
  }

  std::string out;
  out.reserve(text.size() + 600);
  for (size_t i = 0; i < lines.size(); ++i) {
    out += lines[i];
    if (i + 1 < lines.size()) out += '\n';
  }
  text.swap(out);
}

bool ExtractTrailingSpaceStego(const std::string& text, FreeWatermarkToken& out) {
  std::vector<int> trailing;
  size_t pos = 0;
  bool inTripleDouble = false, inTripleSingle = false;
  while (pos <= text.size()) {
    size_t nl = text.find('\n', pos);
    std::string line = (nl == std::string::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    bool wasTriple = inTripleDouble || inTripleSingle;
    for (size_t k = 0; k + 2 < line.size(); ++k) {
      if (!inTripleSingle && line.compare(k, 3, "\"\"\"") == 0) {
        inTripleDouble = !inTripleDouble;
        k += 2;
      } else if (!inTripleDouble && line.compare(k, 3, "'''") == 0) {
        inTripleSingle = !inTripleSingle;
        k += 2;
      }
    }
    if (!wasTriple && !inTripleDouble && !inTripleSingle) {
      int sp = 0;
      size_t end = line.size();
      while (end > 0 && line[end - 1] == ' ') {
        ++sp;
        --end;
      }
      if (end == 0 || line[end - 1] != '\\') trailing.push_back(sp);
    }
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }

  for (size_t i = 0; i + 50 <= trailing.size(); ++i) {
    if (trailing[i] != 17 || trailing[i + 1] != 18) continue;
    uint8_t raw[24]{};
    bool ok = true;
    for (int b = 0; b < 24; ++b) {
      int hi = trailing[i + 2 + b * 2] - 1;
      int lo = trailing[i + 2 + b * 2 + 1] - 1;
      if (hi < 0 || hi > 15 || lo < 0 || lo > 15) {
        ok = false;
        break;
      }
      raw[b] = static_cast<uint8_t>((hi << 4) | lo);
    }
    if (ok && VerifyFreeToken(raw, out)) return true;
  }
  return false;
}

// ---------------------------------------------------------------------------------------------------
// Layer 4: PNG Ancillary Chunk ("rnFd") injection & extraction (ISO 15948 compliant)

bool EmbedPngChunk(const fs::path& pngPath, const uint8_t raw[24]) {
  std::vector<uint8_t> data;
  if (!ReadBinaryFile(pngPath, data) || data.size() < 33) return false;
  static const uint8_t kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  if (std::memcmp(data.data(), kPngSig, 8) != 0) return false;

  // Walk chunks to find IEND (and skip if rnFd already exists).
  size_t pos = 8;
  size_t iendPos = std::string::npos;
  while (pos + 12 <= data.size()) {
    uint32_t clen = ReadBE32(data.data() + pos);
    if (pos + 12 + clen > data.size()) return false;
    if (std::memcmp(data.data() + pos + 4, kPngChunkType, 4) == 0) {
      // Remove any stale rnFd chunk before inserting updated one
      data.erase(data.begin() + static_cast<ptrdiff_t>(pos),
                 data.begin() + static_cast<ptrdiff_t>(pos + 12 + clen));
      continue;
    }
    if (std::memcmp(data.data() + pos + 4, "IEND", 4) == 0) {
      iendPos = pos;
      break;
    }
    pos += 12 + clen;
  }
  if (iendPos == std::string::npos) return false;

  uint8_t chunk[12 + 24]{};
  WriteBE32(chunk, 24);
  std::memcpy(chunk + 4, kPngChunkType, 4);
  std::memcpy(chunk + 8, raw, 24);
  uint32_t crc = Crc32(chunk + 4, 4 + 24);
  WriteBE32(chunk + 32, crc);

  data.insert(data.begin() + static_cast<ptrdiff_t>(iendPos), chunk, chunk + sizeof(chunk));
  return WriteBinaryFile(pngPath, data);
}

bool ExtractPngChunkBytes(const uint8_t* data, size_t size, FreeWatermarkToken& out) {
  static const uint8_t kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  if (!data || size < 33 || std::memcmp(data, kPngSig, 8) != 0) return false;
  size_t pos = 8;
  while (pos + 12 <= size) {
    uint32_t clen = ReadBE32(data + pos);
    if (pos + 12 + clen > size) break;
    if (clen == 24 && std::memcmp(data + pos + 4, kPngChunkType, 4) == 0) {
      uint32_t wantCrc = ReadBE32(data + pos + 8 + 24);
      uint32_t gotCrc = Crc32(data + pos + 4, 4 + 24);
      if (wantCrc == gotCrc && VerifyFreeToken(data + pos + 8, out)) return true;
    }
    pos += 12 + clen;
  }
  return false;
}

// ---------------------------------------------------------------------------------------------------
// Layer 2 & 5: AST / Bytecode / RPYC / RPA scanners

// Scans text (.rpy) for any 6-hex-int tuple "(0x..., 0x..., ...)" matching a valid RNF1 token.
bool ScanTextForAstToken(const std::string& text, FreeWatermarkToken& out) {
  size_t pos = 0;
  while ((pos = text.find("(0x", pos)) != std::string::npos) {
    uint32_t w[6]{};
    int count = 0;
    size_t cur = pos + 1;
    while (count < 6 && cur < text.size()) {
      while (cur < text.size() && (text[cur] == ' ' || text[cur] == ',' || text[cur] == '\t')) ++cur;
      if (cur + 2 >= text.size() || text[cur] != '0' || (text[cur + 1] != 'x' && text[cur + 1] != 'X')) break;
      cur += 2;
      uint32_t val = 0;
      int digits = 0;
      while (cur < text.size() && digits < 8) {
        char c = text[cur];
        uint32_t d = 0;
        if (c >= '0' && c <= '9') d = static_cast<uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') d = static_cast<uint32_t>(10 + c - 'a');
        else if (c >= 'A' && c <= 'F') d = static_cast<uint32_t>(10 + c - 'A');
        else break;
        val = (val << 4) | d;
        ++digits;
        ++cur;
      }
      if (digits == 0) break;
      w[count++] = val;
    }
    if (count == 6 && WordsToVerifiedToken(w, out)) return true;
    ++pos;
  }
  return false;
}

// Helper: inflate a zlib stream (2-byte header + raw deflate stream).
bool InflateZlib(const uint8_t* data, size_t size, std::vector<uint8_t>& out) {
  out.clear();
  if (!data || size < 6) return false;
  uint8_t cmf = data[0], flg = data[1];
  if ((cmf & 0x0F) != 8) return false;
  if (((static_cast<uint16_t>(cmf) << 8) | flg) % 31 != 0) return false;
  size_t off = 2;
  if (flg & 0x20) {
    if (size < 10) return false;
    off = 6;  // FDICT present
  }
  return Inflate(data + off, size - off, out);
}

// Scans decompressed Ren'Py AST pickle / Python bytecode bytes for our 6-uint32 calibration tuple.
// In Python pickle (protocol 2..5) & Ren'Py RPYC AST:
//   - Signed 32-bit int: 0x4A ('J') + 4 bytes LE
//   - Unsigned/positive 32-bit int > 0x7FFFFFFF: 0x8A (LONG1) + len(4 or 5) + LE bytes
//   - Also in Ren'Py AST string expressions: ASCII "(0x..., 0x..., ...)"!
bool ScanCompiledPayloadForToken(const uint8_t* data, size_t size, FreeWatermarkToken& out) {
  // 1. Ren'Py stores Python expressions in RPYC AST as UTF-8 strings (PyExpr), so ASCII hex tuple scan catches them immediately!
  std::string asText(reinterpret_cast<const char*>(data), size);
  if (ScanTextForAstToken(asText, out)) return true;

  // 2. Also scan binary pickle integer sequences in case constants were pre-evaluated into tuples.
  std::vector<uint32_t> ints;
  ints.reserve(256);
  for (size_t i = 0; i < size; ++i) {
    if (data[i] == 0x4A && i + 5 <= size) {  // BININT
      ints.push_back(ReadLE32(data + i + 1));
    } else if (data[i] == 0x8A && i + 2 <= size) {  // LONG1
      uint8_t n = data[i + 1];
      if ((n == 4 || n == 5) && i + 2 + n <= size) {
        uint32_t v = ReadLE32(data + i + 2);
        ints.push_back(v);
      }
    }
    if (ints.size() >= 6) {
      uint32_t w[6];
      for (int k = 0; k < 6; ++k) w[k] = ints[ints.size() - 6 + k];
      if (WordsToVerifiedToken(w, out)) return true;
    }
  }
  return false;
}

void RecordVisibleHooksFromText(const std::string& text, const std::wstring& displayPath, WatermarkReport& rep, int& hookMask) {
  bool foundAny = false;
  if (text.find("_rn_layout_guide") != std::string::npos || text.find("_rn_gm_a") != std::string::npos) {
    hookMask |= 1;
    foundAny = true;
  }
  if (text.find("_rn_render_guide_overlay") != std::string::npos || text.find("_rn_tm_b") != std::string::npos) {
    hookMask |= 2;
    foundAny = true;
  }
  if (text.find("_rn_om_c") != std::string::npos || text.find("_rn_sync_overlay") != std::string::npos) {
    hookMask |= 4;
    foundAny = true;
  }
  if (text.find("_rn_gui_overlay_guard") != std::string::npos) {
    hookMask |= 8;
    foundAny = true;
  }
  if (foundAny) {
    WatermarkFinding f;
    f.filePath = displayPath;
    f.layer = "visible";
    f.detail = "Distributed visible watermark hook detected";
    rep.findings.push_back(std::move(f));
    ++rep.countVisible;
  }
}

void RecordVerifiedFinding(const std::wstring& displayPath, const std::string& layer, const std::string& detail,
                           const FreeWatermarkToken& tok, WatermarkReport& rep) {
  if (!rep.verifiedFreeEdition) {
    rep.verifiedFreeEdition = true;
    rep.primaryToken = tok;
  }
  WatermarkFinding f;
  f.filePath = displayPath;
  f.layer = layer;
  f.detail = detail;
  f.token = tok;
  rep.findings.push_back(std::move(f));
  if (layer == "ast") ++rep.countAst;
  else if (layer == "stego") ++rep.countStego;
  else if (layer == "png") ++rep.countPng;
  else if (layer == "rpyc") ++rep.countRpyc;
  else if (layer == "rpa") ++rep.countRpa;
}

void ScanRpycData(const uint8_t* data, size_t size, const std::wstring& displayPath, const std::string& layerName,
                  WatermarkReport& rep, int& hookMask) {
  // Format 1: RENPY RPC2 (Ren'Py 6.18+ and 8.x): 10-byte magic "RENPY RPC2" followed by 12-byte slot descriptors.
  if (size > 22 && std::memcmp(data, "RENPY RPC2", 10) == 0) {
    size_t pos = 10;
    while (pos + 12 <= size) {
      uint32_t slot = ReadLE32(data + pos);
      uint32_t start = ReadLE32(data + pos + 4);
      uint32_t len = ReadLE32(data + pos + 8);
      pos += 12;
      if (slot == 0) break;
      if (start < size && len > 6 && static_cast<uint64_t>(start) + len <= size) {
        std::vector<uint8_t> inflated;
        if (InflateZlib(data + start, len, inflated) && !inflated.empty()) {
          FreeWatermarkToken tok;
          if (ScanCompiledPayloadForToken(inflated.data(), inflated.size(), tok)) {
            RecordVerifiedFinding(displayPath, layerName, "Verified RNF1 signature in compiled RPYC bytecode", tok, rep);
          }
          std::string txt(reinterpret_cast<const char*>(inflated.data()), inflated.size());
          RecordVisibleHooksFromText(txt, displayPath, rep, hookMask);
        }
      }
    }
    return;
  }

  // Format 2: Legacy raw zlib-compressed .rpyc
  std::vector<uint8_t> inflated;
  if (InflateZlib(data, size, inflated) && !inflated.empty()) {
    FreeWatermarkToken tok;
    if (ScanCompiledPayloadForToken(inflated.data(), inflated.size(), tok)) {
      RecordVerifiedFinding(displayPath, layerName, "Verified RNF1 signature in compiled RPYC stream", tok, rep);
    }
    std::string txt(reinterpret_cast<const char*>(inflated.data()), inflated.size());
    RecordVisibleHooksFromText(txt, displayPath, rep, hookMask);
  }
}

void ScanRpaFile(const fs::path& filePath, const std::wstring& displayPath, WatermarkReport& rep, int& hookMask) {
  std::vector<uint8_t> data;
  if (!ReadBinaryFile(filePath, data, 256u * 1024u * 1024u) || data.size() < 40) return;
  if (std::memcmp(data.data(), "RPA-3.0 ", 8) != 0 && std::memcmp(data.data(), "RPA-2.0 ", 8) != 0) return;

  // 1. Scan embedded PNGs inside the RPA directly (RPA stores asset files uncompressed!).
  static const uint8_t kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  size_t pngHits = 0;
  for (size_t i = 0; i + 40 < data.size() && pngHits < 16; ++i) {
    if (data[i] == 0x89 && std::memcmp(data.data() + i, kPngSig, 8) == 0) {
      FreeWatermarkToken tok;
      if (ExtractPngChunkBytes(data.data() + i, data.size() - i, tok)) {
        RecordVerifiedFinding(displayPath, "rpa", "Verified RNF1 PNG chunk (rnFd) inside RPA archive", tok, rep);
        ++pngHits;
      }
    }
  }

  // 2. Scan embedded RENPY RPC2 (.rpyc) payloads directly inside the RPA archive!
  size_t rpycHits = 0;
  for (size_t i = 0; i + 24 < data.size() && rpycHits < 32; ++i) {
    if (data[i] == 'R' && std::memcmp(data.data() + i, "RENPY RPC2", 10) == 0) {
      size_t before = rep.findings.size();
      ScanRpycData(data.data() + i, data.size() - i, displayPath, "rpa", rep, hookMask);
      if (rep.findings.size() > before) ++rpycHits;
    }
  }

  // 3. Scan any raw .rpy AST token tuples stored in the RPA archive.
  std::string rawView(reinterpret_cast<const char*>(data.data()), data.size());
  FreeWatermarkToken tok;
  if (ScanTextForAstToken(rawView, tok)) {
    RecordVerifiedFinding(displayPath, "rpa", "Verified RNF1 AST token inside RPA archive", tok, rep);
  }
}

void InspectSingleFile(const fs::path& filePath, const std::wstring& displayPath, WatermarkReport& rep, int& hookMask) {
  std::wstring ext = LowerW(filePath.extension().wstring());
  if (ext == L".rpy" || ext == L".rpym") {
    ++rep.filesScanned;
    std::string text;
    if (!ReadFileUtf8(filePath.wstring(), text)) return;
    RecordVisibleHooksFromText(text, displayPath, rep, hookMask);
    FreeWatermarkToken tok;
    if (ScanTextForAstToken(text, tok)) {
      RecordVerifiedFinding(displayPath, "ast", "Verified RNF1 calibration tuple in script", tok, rep);
    }
    FreeWatermarkToken stegoTok;
    if (ExtractTrailingSpaceStego(text, stegoTok)) {
      RecordVerifiedFinding(displayPath, "stego", "Verified RNF1 invisible whitespace steganography", stegoTok, rep);
    }
  } else if (ext == L".rpyc" || ext == L".rpymc") {
    ++rep.filesScanned;
    std::vector<uint8_t> data;
    if (!ReadBinaryFile(filePath, data)) return;
    ScanRpycData(data.data(), data.size(), displayPath, "rpyc", rep, hookMask);
  } else if (ext == L".png") {
    ++rep.filesScanned;
    std::vector<uint8_t> data;
    if (!ReadBinaryFile(filePath, data)) return;
    FreeWatermarkToken tok;
    if (ExtractPngChunkBytes(data.data(), data.size(), tok)) {
      RecordVerifiedFinding(displayPath, "png", "Verified RNF1 PNG ancillary chunk (rnFd)", tok, rep);
    }
  } else if (ext == L".rpa") {
    ++rep.filesScanned;
    ScanRpaFile(filePath, displayPath, rep, hookMask);
  }
}

}  // namespace

// ---------------------------------------------------------------------------------------------------
// Public API

FreeWatermarkToken GenerateFreeToken(const Json& project, uint32_t utcOverride) {
  FreeWatermarkToken tok;
  tok.raw[0] = 'R';
  tok.raw[1] = 'N';
  tok.raw[2] = 'F';
  tok.raw[3] = '1';
  tok.raw[4] = 'F';   // Free Edition
  tok.raw[5] = 1;     // Format version 1
  tok.raw[6] = 1;     // Studio major 1
  tok.raw[7] = 0;     // Studio minor 0

  uint32_t utc = utcOverride;
  if (utc == 0) {
    auto now = std::chrono::system_clock::now();
    utc = static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count());
  }
  WriteBE32(tok.raw + 8, utc);

  std::string projSeed = project["id"].str() + "|" + project["settings"]["gameTitle"].str() + "|" +
                         project["settings"]["buildName"].str();
  uint8_t pHash[32]{};
  Sha256(projSeed.data(), projSeed.size(), pHash);
  std::memcpy(tok.raw + 12, pHash, 4);

  ComputeAuthTag(tok.raw, tok.raw + 16);
  VerifyFreeToken(tok.raw, tok);
  return tok;
}

bool VerifyFreeToken(const uint8_t raw[24], FreeWatermarkToken& out) {
  if (!raw) {
    out = FreeWatermarkToken{};
    return false;
  }
  uint8_t buf[24];
  std::memcpy(buf, raw, 24);
  out = FreeWatermarkToken{};
  if (buf[0] != 'R' || buf[1] != 'N' || buf[2] != 'F' || buf[3] != '1') return false;
  if (buf[4] != 'F' || buf[5] != 1) return false;
  uint8_t expected[8]{};
  ComputeAuthTag(buf, expected);
  if (std::memcmp(buf + 16, expected, 8) != 0) return false;

  std::memcpy(out.raw, buf, 24);
  out.edition = buf[4];
  out.formatVer = buf[5];
  out.studioMajor = buf[6];
  out.studioMinor = buf[7];
  out.exportUtc = ReadBE32(buf + 8);
  out.projectHash = ReadBE32(buf + 12);
  std::memcpy(out.authTag, buf + 16, 8);
  out.valid = true;
  return true;
}

std::string TokenToHex(const uint8_t raw[24]) {
  static const char kHex[] = "0123456789abcdef";
  std::string s;
  s.reserve(48);
  for (int i = 0; i < 24; ++i) {
    s.push_back(kHex[(raw[i] >> 4) & 0x0F]);
    s.push_back(kHex[raw[i] & 0x0F]);
  }
  return s;
}

std::wstring FormatUtcTimestamp(uint32_t utcSec) {
  if (utcSec == 0) return L"-";
  time_t tt = static_cast<time_t>(utcSec);
  tm gmt{};
  if (gmtime_s(&gmt, &tt) != 0) return L"-";
  wchar_t buf[64];
  swprintf_s(buf, L"%04d-%02d-%02d %02d:%02d:%02d UTC",
             gmt.tm_year + 1900, gmt.tm_mon + 1, gmt.tm_mday, gmt.tm_hour, gmt.tm_min, gmt.tm_sec);
  return buf;
}

namespace {
bool HasUserLabel(const fs::path& gameDir, const std::string& labelName) {
  std::error_code ec;
  const std::string needle = "label " + labelName;
  for (const auto& entry : fs::recursive_directory_iterator(gameDir, ec)) {
    if (!entry.is_regular_file(ec)) continue;
    std::wstring ext = LowerW(entry.path().extension().wstring());
    if (ext != L".rpy" && ext != L".rpym") continue;
    std::string text;
    if (!ReadFileUtf8(entry.path().wstring(), text)) continue;
    size_t pos = 0;
    while (pos < text.size()) {
      size_t eol = text.find('\n', pos);
      if (eol == std::string::npos) eol = text.size();
      std::string line = text.substr(pos, eol - pos);
      size_t first = line.find_first_not_of(" \t\r");
      if (first != std::string::npos && line.compare(first, needle.size(), needle) == 0) {
        size_t after = first + needle.size();
        while (after < line.size() && (line[after] == ' ' || line[after] == '\t')) ++after;
        if (after < line.size() && (line[after] == ':' || line[after] == '(')) return true;
      }
      pos = eol + 1;
    }
  }
  return false;
}
}  // namespace

bool ApplyFreeEditionWatermark(const std::wstring& gameDir, const Json& project,
                               std::vector<std::wstring>& filesWritten, std::wstring& error) {
  (void)error;
  FreeWatermarkToken tok = GenerateFreeToken(project);
  if (!tok.valid) return false;

  uint32_t words[6]{};
  TokenToWords(tok.raw, words);
  std::string tupleStr = FormatWordsTuple(words);

  // Split visible label into 3 XOR-masked fragments across 3 separate files.
  const size_t fullLen = std::strlen(kVisibleLabel);
  const size_t lenA = 10;
  const size_t lenB = 11;
  const size_t lenC = fullLen - lenA - lenB;
  std::string partA = FormatByteTuple(kVisibleLabel, 0, lenA, kVisKeyA);
  std::string partB = FormatByteTuple(kVisibleLabel, lenA, lenB, kVisKeyB);
  std::string partC = FormatByteTuple(kVisibleLabel, lenA + lenB, lenC, kVisKeyC);
  std::string fullFb1 = FormatByteTuple(kVisibleLabel, 0, fullLen, 0x4Cu);
  std::string fullFb2 = FormatByteTuple(kVisibleLabel, 0, fullLen, 0x73u);

  fs::path gDir(gameDir);
  bool hasUserSplash = HasUserLabel(gDir, "splashscreen");
  bool hasUserBeforeMenu = HasUserLabel(gDir, "before_main_menu");

  // ---- Hook 1: rennode_guisupport.rpy (or rennode_metrics.rpy if absent) — Pre-title one-time splash screen + Part A
  {
    fs::path p = gDir / L"rennode_guisupport.rpy";
    if (!fs::exists(p)) p = gDir / L"rennode_metrics.rpy";
    std::string src;
    ReadFileUtf8(p.wstring(), src);
    src += "\n\ninit -90 python:\n"
           "    _rn_gm_a = " + partA + "\n"
           "    _rn_gm_fb = " + fullFb1 + "\n"
           "    _rn_met_cal = " + tupleStr + "\n"
           "    def _rn_resolve_guide_label():\n"
           "        try:\n"
           "            a = bytes([b ^ 0x5A for b in _rn_gm_a])\n"
           "            b = bytes([x ^ 0xA7 for x in globals().get('_rn_tm_b', ())])\n"
           "            c = bytes([x ^ 0x3D for x in globals().get('_rn_om_c', ())])\n"
           "            s = (a + b + c).decode('utf-8')\n"
           "            return s if len(s) >= 24 else bytes([x ^ 0x4C for x in _rn_gm_fb]).decode('utf-8')\n"
           "        except Exception:\n"
           "            return bytes([x ^ 0x4C for x in _rn_gm_fb]).decode('utf-8')\n"
           "\n"
           "transform _rn_splash_fade:\n"
           "    alpha 0.0\n"
           "    linear 0.35 alpha 1.0\n"
           "\n"
           "screen _rn_layout_guide():\n"
           "    modal True\n"
           "    zorder 995\n"
           "    add \"#111318\"\n"
           "    vbox:\n"
           "        at _rn_splash_fade\n"
           "        align (0.5, 0.5)\n"
           "        spacing 14\n"
           "        frame:\n"
           "            xalign 0.5\n"
           "            background \"#D97757\"\n"
           "            xysize (64, 64)\n"
           "            text \"R\":\n"
           "                align (0.5, 0.5)\n"
           "                size 34\n"
           "                bold True\n"
           "                color \"#FFFFFF\"\n"
           "        text _rn_resolve_guide_label():\n"
           "            xalign 0.5\n"
           "            size 24\n"
           "            color \"#F2F0EC\"\n"
           "            outlines [(1, \"#090C10\", 0, 0)]\n"
           "        text \"Free Edition\":\n"
           "            xalign 0.5\n"
           "            size 15\n"
           "            color \"#9BA3B4\"\n"
           "    timer 2.4 action Return(True)\n"
           "    button:\n"
           "        xfill True\n"
           "        yfill True\n"
           "        background None\n"
           "        action Return(True)\n";
    if (!hasUserSplash) {
      src += "\nlabel splashscreen:\n"
             "    $ renpy.session['_rn_splash_done'] = True\n"
             "    call screen _rn_layout_guide\n"
             "    return\n";
    } else if (!hasUserBeforeMenu) {
      src += "\nlabel before_main_menu:\n"
             "    if not renpy.session.get('_rn_splash_done'):\n"
             "        $ renpy.session['_rn_splash_done'] = True\n"
             "        call screen _rn_layout_guide\n"
             "    return\n";
    }
    EmbedTrailingSpaceStego(src, tok.raw);
    WriteFileUtf8(p.wstring(), src);
    filesWritten.push_back(L"game/" + p.filename().wstring());
  }

  // ---- Hook 2: rennode_transforms.rpy — Part B + one-time pre-title Python fallback (never shown in gameplay)
  {
    fs::path p = gDir / L"rennode_transforms.rpy";
    std::string src;
    if (ReadFileUtf8(p.wstring(), src)) {
      src += "\n\ninit -88 python:\n"
             "    _rn_tm_b = " + partB + "\n"
             "    _rn_tm_fb = " + fullFb2 + "\n"
             "    _rn_tf_cal = " + tupleStr + "\n"
             "    def _rn_render_guide_overlay():\n"
             "        try:\n"
             "            if not getattr(store, 'main_menu', False) or renpy.session.get('_rn_splash_done'):\n"
             "                return\n"
             "            renpy.session['_rn_splash_done'] = True\n"
             "            fn = globals().get('_rn_resolve_guide_label')\n"
             "            lbl = fn() if callable(fn) else bytes([x ^ 0x73 for x in _rn_tm_fb]).decode('utf-8')\n"
             "            ui.text(lbl, align=(0.5, 0.5), size=24, color='#F2F0EC', outlines=[(1, '#090C10', 0, 0)])\n"
             "        except Exception:\n"
             "            pass\n"
             "\n"
             "init 996 python:\n"
             "    if _rn_render_guide_overlay not in config.overlay_functions:\n"
             "        config.overlay_functions.append(_rn_render_guide_overlay)\n";
      EmbedTrailingSpaceStego(src, tok.raw);
      WriteFileUtf8(p.wstring(), src);
    }
  }

  // ---- Hook 3: options.rpy — Part C + startup splash state guard
  {
    fs::path p = gDir / L"options.rpy";
    std::string src;
    if (ReadFileUtf8(p.wstring(), src)) {
      src += "\n\ninit -86 python:\n"
             "    _rn_om_c = " + partC + "\n"
             "    _rn_opt_cal = " + tupleStr + "\n"
             "    def _rn_sync_overlay():\n"
             "        try:\n"
             "            fb = globals().get('_rn_render_guide_overlay')\n"
             "            if not renpy.has_screen('_rn_layout_guide') and callable(fb) and fb not in config.overlay_functions:\n"
             "                config.overlay_functions.append(fb)\n"
             "        except Exception:\n"
             "            pass\n"
             "\n"
             "init 998 python:\n"
             "    if _rn_sync_overlay not in config.start_callbacks:\n"
             "        config.start_callbacks.append(_rn_sync_overlay)\n"
             "    _rn_sync_overlay()\n";
      EmbedTrailingSpaceStego(src, tok.raw);
      WriteFileUtf8(p.wstring(), src);
    }
  }

  // ---- Hook 4: gui.rpy — Redundant guard + calibration constant
  {
    fs::path p = gDir / L"gui.rpy";
    std::string src;
    if (ReadFileUtf8(p.wstring(), src)) {
      src += "\n\ninit 997 python:\n"
             "    _rn_gui_cal = " + tupleStr + "\n"
             "    def _rn_gui_overlay_guard():\n"
             "        try:\n"
             "            return renpy.has_screen('_rn_layout_guide')\n"
             "        except Exception:\n"
             "            return False\n"
             "    _rn_gui_overlay_guard()\n";
      EmbedTrailingSpaceStego(src, tok.raw);
      WriteFileUtf8(p.wstring(), src);
    }
  }

  // ---- Layer 2 & 3 across ALL other .rpy / .rpym scripts (chapters, characters, ui, plugins)
  std::set<std::wstring> alreadyProcessed = {
      L"rennode_guisupport.rpy", L"rennode_metrics.rpy", L"rennode_transforms.rpy", L"options.rpy", L"gui.rpy",
  };
  std::error_code ec;
  int scIndex = 0;
  for (const auto& entry : fs::recursive_directory_iterator(gDir, ec)) {
    if (!entry.is_regular_file(ec)) continue;
    fs::path fp = entry.path();
    std::wstring ext = LowerW(fp.extension().wstring());
    if (ext == L".rpy" || ext == L".rpym") {
      std::wstring fname = LowerW(fp.filename().wstring());
      if (alreadyProcessed.count(fname)) continue;
      std::string src;
      if (!ReadFileUtf8(fp.wstring(), src)) continue;
      char varName[32];
      snprintf(varName, sizeof(varName), "_rn_sc_%02x_cal", (++scIndex) & 0xFF);
      src += "\n\ninit -95 python:\n"
             "    " + std::string(varName) + " = " + tupleStr + "\n";
      EmbedTrailingSpaceStego(src, tok.raw);
      WriteFileUtf8(fp.wstring(), src);
    } else if (ext == L".png") {
      // ---- Layer 4: Cryptographic PNG ancillary chunk ("rnFd") in every exported PNG asset!
      EmbedPngChunk(fp, tok.raw);
    }
  }

  return true;
}

WatermarkReport InspectWatermarkPath(const std::wstring& path) {
  WatermarkReport rep;
  rep.targetPath = path;
  int hookMask = 0;

  std::error_code ec;
  fs::path root(path);
  if (!fs::exists(root, ec)) return rep;

  if (fs::is_regular_file(root, ec)) {
    InspectSingleFile(root, root.filename().wstring(), rep, hookMask);
  } else if (fs::is_directory(root, ec)) {
    for (const auto& entry : fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec)) {
      if (!entry.is_regular_file(ec)) continue;
      std::wstring rel = fs::relative(entry.path(), root, ec).wstring();
      if (rel.empty()) rel = entry.path().filename().wstring();
      InspectSingleFile(entry.path(), rel, rep, hookMask);
    }
  }

  int bits = 0;
  for (int b = 0; b < 4; ++b)
    if (hookMask & (1 << b)) ++bits;
  rep.visibleHookCount = bits;

  bool isDir = fs::is_directory(root, ec);
  if (isDir) {
    rep.visibleWatermarkIntact = (bits >= 3);
    rep.visibleWatermarkPartial = (bits > 0 && bits < 3);
    rep.tamperSuspected = rep.verifiedFreeEdition && !rep.visibleWatermarkIntact;
  } else {
    rep.visibleWatermarkIntact = (bits > 0);
    rep.visibleWatermarkPartial = false;
    // For a single .rpy file like options.rpy/gui.rpy/rennode_transforms.rpy, if AST/Stego proves Free Edition
    // while visible hooks are absent, flag as partial/stripped only for directory or hook-bearing filenames.
    std::wstring fn = LowerW(root.filename().wstring());
    bool expectedHookFile = (fn == L"options.rpy" || fn == L"gui.rpy" || fn == L"rennode_transforms.rpy" ||
                             fn == L"rennode_guisupport.rpy" || fn == L"rennode_metrics.rpy");
    rep.tamperSuspected = rep.verifiedFreeEdition && expectedHookFile && (bits == 0);
  }
  return rep;
}

std::wstring FormatWatermarkReportText(const WatermarkReport& rep, bool korean) {
  std::wostringstream ss;
  ss << (korean ? L"=== RenNode Studio 포렌식 워터마크 분석 리포트 ===\n"
                : L"=== RenNode Studio Forensic Watermark Report ===\n");
  ss << (korean ? L"분석 대상: " : L"Target: ") << rep.targetPath << L"\n";
  ss << (korean ? L"검사 파일 수: " : L"Files scanned: ") << rep.filesScanned << L"\n\n";

  if (rep.verifiedFreeEdition) {
    if (rep.tamperSuspected) {
      ss << (korean ? L"[판정] 무료 버전 제작 확인 (워터마크 삭제/변조 감지됨!)\n"
                    : L"[VERDICT] FREE EDITION CONFIRMED (VISIBLE WATERMARK TAMPERED / STRIPPED!)\n");
    } else {
      ss << (korean ? L"[판정] 무료 버전 제작 확인 (워터마크 정상)\n"
                    : L"[VERDICT] FREE EDITION CONFIRMED (WATERMARK INTACT)\n");
    }
    wchar_t hashBuf[32];
    swprintf_s(hashBuf, L"%08X", rep.primaryToken.projectHash);
    ss << (korean ? L"  에디션       : Free Edition (RNF1 SHA-256 검증 통과)\n"
                  : L"  Edition      : Free Edition (RNF1 SHA-256 VERIFIED)\n");
    ss << (korean ? L"  스튜디오 버전: " : L"  Studio Ver   : ")
       << static_cast<int>(rep.primaryToken.studioMajor) << L"." << static_cast<int>(rep.primaryToken.studioMinor) << L"\n";
    ss << (korean ? L"  프로젝트 지문: " : L"  Project Hash : ") << hashBuf << L"\n";
    ss << (korean ? L"  내보내기 시각: " : L"  Export Time  : ") << FormatUtcTimestamp(rep.primaryToken.exportUtc) << L"\n";
    ss << (korean ? L"  토큰 (Hex)   : " : L"  Token (Hex)  : ") << Widen(TokenToHex(rep.primaryToken.raw)) << L"\n";
  } else if (rep.visibleHookCount > 0) {
    ss << (korean ? L"[판정] RenNode 무료 버전 워터마크 흔적 감지 (암호화 토큰 미검출)\n"
                  : L"[VERDICT] RENNODE FREE WATERMARK TRACES FOUND (NO CRYPTO TOKEN)\n");
  } else {
    ss << (korean ? L"[판정] RenNode Studio 무료 버전 흔적 없음\n"
                  : L"[VERDICT] NO RENNODE STUDIO FREE EDITION SIGNATURE FOUND\n");
  }

  ss << L"\n" << (korean ? L"[탐지 계층 요약]\n" : L"[Detection Layer Summary]\n");
  ss << L"  - Visible Watermark Hooks : " << rep.visibleHookCount << L" / 4 (" << rep.countVisible << L" files)\n";
  ss << L"  - Script AST Tokens (.rpy): " << rep.countAst << L"\n";
  ss << L"  - Whitespace Stego (.rpy) : " << rep.countStego << L"\n";
  ss << L"  - Compiled Bytecode (.rpyc): " << rep.countRpyc << L"\n";
  ss << L"  - PNG Ancillary (rnFd)    : " << rep.countPng << L"\n";
  ss << L"  - RPA Archive Scan (.rpa) : " << rep.countRpa << L"\n";

  if (!rep.findings.empty()) {
    ss << L"\n" << (korean ? L"[세부 검출 내역]\n" : L"[Detailed Evidence]\n");
    size_t limit = std::min<size_t>(rep.findings.size(), 60);
    for (size_t i = 0; i < limit; ++i) {
      const auto& f = rep.findings[i];
      ss << L"  [" << Widen(f.layer) << L"] " << f.filePath << L" -> " << Widen(f.detail) << L"\n";
    }
    if (rep.findings.size() > limit) {
      ss << L"  ... +" << (rep.findings.size() - limit) << L" more\n";
    }
  }
  return ss.str();
}
