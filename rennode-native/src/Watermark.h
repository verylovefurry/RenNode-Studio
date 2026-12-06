#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "Json.h"

// Multi-layer Free Edition watermarking & forensic attribution for RenNode Studio exports.
// Zero third-party dependencies: uses Windows BCrypt SHA-256 + native Zip.h Crc32/Inflate.
//
// Layers embedded on export:
//   1. Visible in-game watermark distributed across 4 files (split/XOR-masked payload,
//      primary overlay screen + independent Python overlay_functions fallback + start/load watchdogs).
//   2. Compiled-safe AST/bytecode forensic fingerprints (6-uint32 XOR-masked RNF1 token tuples)
//      embedded in GUI, options, transforms, characters, plugins, and every chapter script so
//      they survive .rpy -> .rpyc compilation and .rpa archiving even if visible watermarks are removed.
//   3. Invisible trailing-space steganography encoding the RNF1 token in .rpy scripts.
//   4. Cryptographically signed PNG ancillary chunk ("rnFd", safe-to-copy) in every exported .png.
//
// Forensic analyzer (InspectPath / InspectFile) inspects single files (.rpy, .rpym, .rpyc, .rpymc,
// .png, .rpa) or entire exported/built game directories and verifies SHA-256 authentication tags.

struct FreeWatermarkToken {
  uint8_t raw[24]{};
  uint8_t edition = 0;       // 'F' (0x46) = Free
  uint8_t formatVer = 1;
  uint8_t studioMajor = 1;
  uint8_t studioMinor = 0;
  uint32_t exportUtc = 0;
  uint32_t projectHash = 0;
  uint8_t authTag[8]{};
  bool valid = false;
};

struct WatermarkFinding {
  std::wstring filePath;     // relative or absolute display path
  std::string layer;         // "visible", "ast", "stego", "png", "rpyc", "rpa"
  std::string detail;
  FreeWatermarkToken token;  // valid==true for cryptographically verified forensic findings
};

struct WatermarkReport {
  std::wstring targetPath;
  size_t filesScanned = 0;
  bool verifiedFreeEdition = false;
  bool visibleWatermarkIntact = false;
  bool visibleWatermarkPartial = false;
  bool tamperSuspected = false;  // forensic proof found, but visible watermark stripped/damaged
  int visibleHookCount = 0;      // out of 4 distributed hook parts (A, B, C, D)
  FreeWatermarkToken primaryToken;

  size_t countAst = 0;
  size_t countStego = 0;
  size_t countPng = 0;
  size_t countRpyc = 0;
  size_t countRpa = 0;
  size_t countVisible = 0;

  std::vector<WatermarkFinding> findings;
};

// Generates a signed 24-byte Free Edition token for a project export.
FreeWatermarkToken GenerateFreeToken(const Json& project, uint32_t utcOverride = 0);

// Cryptographically verifies a raw 24-byte RNF1 token using SHA-256.
bool VerifyFreeToken(const uint8_t raw[24], FreeWatermarkToken& out);

// Applies all watermark + forensic attribution layers to an exported Ren'Py `game/` directory.
bool ApplyFreeEditionWatermark(const std::wstring& gameDir, const Json& project,
                               std::vector<std::wstring>& filesWritten, std::wstring& error);

// Forensic inspection of a single file (.rpy, .rpyc, .png, .rpa) or an entire directory tree.
WatermarkReport InspectWatermarkPath(const std::wstring& path);

// Formats a human-readable forensic report (UTF-16, suitable for CLI stdout or clipboard copy).
std::wstring FormatWatermarkReportText(const WatermarkReport& report, bool korean = true);

// Helper: encodes/decodes token to 48-char lowercase hex.
std::string TokenToHex(const uint8_t raw[24]);
std::wstring FormatUtcTimestamp(uint32_t utcSec);
