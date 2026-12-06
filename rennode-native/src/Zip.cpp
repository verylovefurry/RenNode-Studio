#include "Zip.h"

#include <windows.h>

#include <cstring>

namespace {
// ---- CRC-32 (IEEE 802.3, reflected polynomial 0xEDB88320)
struct CrcTable {
  uint32_t t[256];
  CrcTable() {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
  }
};
const CrcTable g_crc;

// ---- inflate

// Bit reader over the deflate stream: bits are taken least-significant first.
struct Bits {
  const uint8_t* p;
  size_t n, pos = 0;
  uint32_t buf = 0;
  int count = 0;
  bool overrun = false;
  int need(int k) {
    while (count < k) {
      if (pos >= n) {
        overrun = true;
        return 0;
      }
      buf |= static_cast<uint32_t>(p[pos++]) << count;
      count += 8;
    }
    int v = static_cast<int>(buf & ((1u << k) - 1));
    buf >>= k;
    count -= k;
    return v;
  }
  void alignByte() {
    buf = 0;
    count = 0;
  }
};

// Canonical Huffman code: number of codes per length and the symbols ordered by code.
struct Huffman {
  uint16_t count[16] = {};
  uint16_t symbol[320] = {};
};

// Builds the code from code lengths; false when the lengths describe an over-subscribed code.
bool Build(Huffman& h, const uint8_t* lengths, int n) {
  std::memset(h.count, 0, sizeof h.count);
  for (int i = 0; i < n; ++i) ++h.count[lengths[i]];
  h.count[0] = 0;
  int left = 1;
  for (int len = 1; len < 16; ++len) {
    left <<= 1;
    left -= h.count[len];
    if (left < 0) return false;
  }
  uint16_t offs[16] = {};
  for (int len = 1; len < 15; ++len) offs[len + 1] = static_cast<uint16_t>(offs[len] + h.count[len]);
  for (int i = 0; i < n; ++i)
    if (lengths[i]) h.symbol[offs[lengths[i]]++] = static_cast<uint16_t>(i);
  return true;
}

// Reads one symbol: walks code lengths 1..15, comparing the code read so far with the first code of
// each length (codes of one length are consecutive in canonical order).
int Decode(Bits& b, const Huffman& h) {
  int code = 0, first = 0, index = 0;
  for (int len = 1; len < 16; ++len) {
    code |= b.need(1);
    if (b.overrun) return -1;
    int cnt = h.count[len];
    if (code - first < cnt) return h.symbol[index + code - first];
    index += cnt;
    first += cnt;
    first <<= 1;
    code <<= 1;
  }
  return -1;
}

const uint16_t kLenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const uint8_t kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const uint16_t kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

constexpr size_t kMaxInflateBytes = 512u * 1024u * 1024u;  // 512 MiB zip-bomb cap

bool Codes(Bits& b, std::vector<uint8_t>& out, const Huffman& lit, const Huffman& dist, size_t maxOut) {
  for (;;) {
    int sym = Decode(b, lit);
    if (sym < 0) return false;
    if (sym < 256) {
      if (out.size() >= maxOut) return false;
      out.push_back(static_cast<uint8_t>(sym));
    } else if (sym == 256) {
      return true;
    } else {
      sym -= 257;
      if (sym >= 29) return false;
      size_t len = kLenBase[sym] + static_cast<size_t>(b.need(kLenExtra[sym]));
      int ds = Decode(b, dist);
      if (ds < 0 || ds >= 30) return false;
      size_t d = kDistBase[ds] + static_cast<size_t>(b.need(kDistExtra[ds]));
      if (b.overrun || d > out.size() || len > maxOut - out.size()) return false;
      size_t from = out.size() - d;
      for (size_t i = 0; i < len; ++i) out.push_back(out[from + i]);  // may overlap itself
    }
  }
}

bool Stored(Bits& b, std::vector<uint8_t>& out, size_t maxOut) {
  b.alignByte();
  if (b.pos > b.n || b.n - b.pos < 4) return false;
  uint16_t len = static_cast<uint16_t>(b.p[b.pos] | (b.p[b.pos + 1] << 8));
  uint16_t nlen = static_cast<uint16_t>(b.p[b.pos + 2] | (b.p[b.pos + 3] << 8));
  b.pos += 4;
  if (len != static_cast<uint16_t>(~nlen) || len > b.n - b.pos || len > maxOut - out.size()) return false;
  out.insert(out.end(), b.p + b.pos, b.p + b.pos + len);
  b.pos += len;
  return true;
}

bool Fixed(Bits& b, std::vector<uint8_t>& out, size_t maxOut) {
  struct FixedTables {
    Huffman lit, dist;
    FixedTables() {
      uint8_t l[288];
      for (int i = 0; i < 144; ++i) l[i] = 8;
      for (int i = 144; i < 256; ++i) l[i] = 9;
      for (int i = 256; i < 280; ++i) l[i] = 7;
      for (int i = 280; i < 288; ++i) l[i] = 8;
      Build(lit, l, 288);
      uint8_t d[30];
      for (int i = 0; i < 30; ++i) d[i] = 5;
      Build(dist, d, 30);
    }
  };
  static const FixedTables kFixed;
  return Codes(b, out, kFixed.lit, kFixed.dist, maxOut);
}

bool Dynamic(Bits& b, std::vector<uint8_t>& out, size_t maxOut) {
  static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  int nlen = b.need(5) + 257, ndist = b.need(5) + 1, ncode = b.need(4) + 4;
  if (b.overrun || nlen > 286 || ndist > 30) return false;
  uint8_t lengths[320] = {};
  for (int i = 0; i < ncode; ++i) lengths[order[i]] = static_cast<uint8_t>(b.need(3));
  Huffman lencode;
  if (b.overrun || !Build(lencode, lengths, 19)) return false;
  int index = 0;
  while (index < nlen + ndist) {
    int sym = Decode(b, lencode);
    if (sym < 0) return false;
    if (sym < 16) {
      lengths[index++] = static_cast<uint8_t>(sym);
    } else {
      uint8_t len = 0;
      int repeat;
      if (sym == 16) {
        if (index == 0) return false;
        len = lengths[index - 1];
        repeat = 3 + b.need(2);
      } else if (sym == 17) {
        repeat = 3 + b.need(3);
      } else {
        repeat = 11 + b.need(7);
      }
      if (b.overrun || index + repeat > nlen + ndist) return false;
      while (repeat--) lengths[index++] = len;
    }
  }
  if (lengths[256] == 0) return false;  // no end-of-block code
  Huffman lit, dist;
  if (!Build(lit, lengths, nlen) || !Build(dist, lengths + nlen, ndist)) return false;
  return Codes(b, out, lit, dist, maxOut);
}

uint16_t U16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t U32(const uint8_t* p) { return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24); }
uint64_t U64(const uint8_t* p) { return static_cast<uint64_t>(U32(p)) | (static_cast<uint64_t>(U32(p + 4)) << 32); }

void Put16(std::vector<uint8_t>& v, uint16_t x) {
  v.push_back(static_cast<uint8_t>(x));
  v.push_back(static_cast<uint8_t>(x >> 8));
}
void Put32(std::vector<uint8_t>& v, uint32_t x) {
  Put16(v, static_cast<uint16_t>(x));
  Put16(v, static_cast<uint16_t>(x >> 16));
}
}  // namespace

uint32_t Crc32(const uint8_t* data, size_t size, uint32_t crc) {
  crc = ~crc;
  for (size_t i = 0; i < size; ++i) crc = g_crc.t[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

bool Inflate(const uint8_t* data, size_t size, std::vector<uint8_t>& out, size_t expectedSize) {
  out.clear();
  size_t maxOut = expectedSize ? std::min(expectedSize, kMaxInflateBytes) : kMaxInflateBytes;
  if (expectedSize) out.reserve(std::min<size_t>(expectedSize, 16u * 1024u * 1024u));
  Bits b{data, size};
  int last;
  do {
    last = b.need(1);
    int type = b.need(2);
    if (b.overrun) return false;
    bool ok = type == 0 ? Stored(b, out, maxOut) : type == 1 ? Fixed(b, out, maxOut) : type == 2 ? Dynamic(b, out, maxOut) : false;
    if (!ok) return false;
  } while (!last);
  return true;
}

// ---------------------------------------------------------------------------------------------------
// ZipReader

ZipReader::~ZipReader() { close(); }

void ZipReader::close() {
  if (data_ && mapped_) UnmapViewOfFile(data_);
  if (mapping_) CloseHandle(mapping_);
  if (file_ && file_ != INVALID_HANDLE_VALUE) CloseHandle(file_);
  data_ = nullptr;
  mapping_ = nullptr;
  file_ = nullptr;
  size_ = 0;
  mapped_ = false;
  entries_.clear();
}

bool ZipReader::open(const std::wstring& path) {
  close();
  auto fail = [&]() {
    close();
    return false;
  };
  file_ = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (file_ == INVALID_HANDLE_VALUE) {
    file_ = nullptr;
    return false;
  }
  LARGE_INTEGER sz{};
  GetFileSizeEx(file_, &sz);
  size_ = static_cast<uint64_t>(sz.QuadPart);
  if (size_ < 22) return fail();
  mapping_ = CreateFileMappingW(file_, nullptr, PAGE_READONLY, 0, 0, nullptr);
  if (!mapping_) return fail();
  data_ = static_cast<const uint8_t*>(MapViewOfFile(mapping_, FILE_MAP_READ, 0, 0, 0));
  if (!data_) return fail();
  mapped_ = true;
  if (!parseCentralDirectory()) return fail();
  return true;
}

bool ZipReader::openMemory(const uint8_t* data, size_t size) {
  close();
  if (!data || size < 22) return false;
  data_ = data;
  size_ = size;
  mapped_ = false;
  if (!parseCentralDirectory()) {
    close();
    return false;
  }
  return true;
}

bool ZipReader::parseCentralDirectory() {
  // End of central directory: the last "PK\5\6" within the final 64 KiB + 22 bytes.
  uint64_t eocd = UINT64_MAX;
  uint64_t lowest = size_ > 65557 ? size_ - 65557 : 0;
  for (uint64_t i = size_ - 22 + 1; i-- > lowest;)
    if (U32(data_ + i) == 0x06054b50) {
      eocd = i;
      break;
    }
  if (eocd == UINT64_MAX) return false;
  uint64_t count = U16(data_ + eocd + 10), cdSize = U32(data_ + eocd + 12), cdOffset = U32(data_ + eocd + 16);
  // ZIP64 end of central directory (locator just before the classic record).
  if ((count == 0xFFFF || cdOffset == 0xFFFFFFFF) && eocd >= 20 && U32(data_ + eocd - 20) == 0x07064b50) {
    uint64_t z64 = U64(data_ + eocd - 20 + 8);
    if (z64 <= size_ && size_ - z64 >= 56 && U32(data_ + z64) == 0x06064b50) {
      count = U64(data_ + z64 + 32);
      cdSize = U64(data_ + z64 + 40);
      cdOffset = U64(data_ + z64 + 48);
    }
  }
  if (cdOffset > size_ || cdSize > size_ - cdOffset) return false;
  uint64_t p = cdOffset;
  for (uint64_t i = 0; i < count; ++i) {
    if (p > size_ || size_ - p < 46 || U32(data_ + p) != 0x02014b50) return false;
    Entry e;
    e.method = U16(data_ + p + 10);
    e.crc = U32(data_ + p + 16);
    e.compressedSize = U32(data_ + p + 20);
    e.size = U32(data_ + p + 24);
    uint16_t nameLen = U16(data_ + p + 28), extraLen = U16(data_ + p + 30), commentLen = U16(data_ + p + 32);
    e.localOffset = U32(data_ + p + 42);
    uint64_t recLen = 46ULL + nameLen + extraLen + commentLen;
    if (recLen > size_ - p) return false;
    e.name.assign(reinterpret_cast<const char*>(data_ + p + 46), nameLen);
    for (char& c : e.name)
      if (c == '\\') c = '/';
    e.isDir = !e.name.empty() && e.name.back() == '/';
    // ZIP64 extra field (id 1): bounds-checked with 32-bit cursor so it can never wrap or read OOB.
    const uint8_t* x = data_ + p + 46 + nameLen;
    for (uint32_t off = 0; off + 4u <= extraLen;) {
      uint16_t id = U16(x + off), len = U16(x + off + 2);
      uint32_t next = off + 4u + len;
      if (next > extraLen) break;
      if (id == 1) {
        const uint8_t* f = x + off + 4;
        uint32_t used = 0;
        if (e.size == 0xFFFFFFFF && used + 8u <= len) e.size = U64(f + used), used += 8;
        if (e.compressedSize == 0xFFFFFFFF && used + 8u <= len) e.compressedSize = U64(f + used), used += 8;
        if (e.localOffset == 0xFFFFFFFF && used + 8u <= len) e.localOffset = U64(f + used), used += 8;
      }
      off = next;
    }
    entries_.push_back(e);
    p += recLen;
  }
  return true;
}

bool ZipReader::read(const Entry& e, std::vector<uint8_t>& out) const {
  out.clear();
  if (!data_ || e.localOffset > size_ || size_ - e.localOffset < 30 || U32(data_ + e.localOffset) != 0x04034b50) return false;
  uint64_t hdrExtra = 30ULL + U16(data_ + e.localOffset + 26) + U16(data_ + e.localOffset + 28);
  if (hdrExtra > size_ - e.localOffset) return false;
  uint64_t start = e.localOffset + hdrExtra;
  if (e.compressedSize > size_ - start || e.size > kMaxInflateBytes) return false;
  const uint8_t* src = data_ + start;
  if (e.method == 0) {
    out.assign(src, src + e.compressedSize);
  } else if (e.method == 8) {
    if (!Inflate(src, static_cast<size_t>(e.compressedSize), out, static_cast<size_t>(e.size))) return false;
  } else {
    return false;
  }
  return out.size() == e.size && Crc32(out.data(), out.size()) == e.crc;
}

// ---------------------------------------------------------------------------------------------------
// ZipWriter (stored entries, UTF-8 names)

void ZipWriter::add(const std::string& name, const std::vector<uint8_t>& data) { items_.push_back({name, data, Crc32(data.data(), data.size())}); }

void ZipWriter::add(const std::string& name, const std::string& text) { add(name, std::vector<uint8_t>(text.begin(), text.end())); }

bool ZipWriter::save(const std::wstring& path) const {
  std::vector<uint8_t> out, cd;
  SYSTEMTIME t;
  GetLocalTime(&t);
  uint16_t dosTime = static_cast<uint16_t>((t.wHour << 11) | (t.wMinute << 5) | (t.wSecond / 2));
  uint16_t dosDate = static_cast<uint16_t>(((t.wYear - 1980) << 9) | (t.wMonth << 5) | t.wDay);
  for (const Item& it : items_) {
    uint32_t offset = static_cast<uint32_t>(out.size());
    Put32(out, 0x04034b50);
    Put16(out, 20);
    Put16(out, 0x0800);  // UTF-8 names
    Put16(out, 0);       // stored
    Put16(out, dosTime);
    Put16(out, dosDate);
    Put32(out, it.crc);
    Put32(out, static_cast<uint32_t>(it.data.size()));
    Put32(out, static_cast<uint32_t>(it.data.size()));
    Put16(out, static_cast<uint16_t>(it.name.size()));
    Put16(out, 0);
    out.insert(out.end(), it.name.begin(), it.name.end());
    out.insert(out.end(), it.data.begin(), it.data.end());

    Put32(cd, 0x02014b50);
    Put16(cd, 20);
    Put16(cd, 20);
    Put16(cd, 0x0800);
    Put16(cd, 0);
    Put16(cd, dosTime);
    Put16(cd, dosDate);
    Put32(cd, it.crc);
    Put32(cd, static_cast<uint32_t>(it.data.size()));
    Put32(cd, static_cast<uint32_t>(it.data.size()));
    Put16(cd, static_cast<uint16_t>(it.name.size()));
    Put16(cd, 0);
    Put16(cd, 0);
    Put16(cd, 0);
    Put16(cd, 0);
    Put32(cd, 0);
    Put32(cd, offset);
    cd.insert(cd.end(), it.name.begin(), it.name.end());
  }
  uint32_t cdOffset = static_cast<uint32_t>(out.size());
  out.insert(out.end(), cd.begin(), cd.end());
  Put32(out, 0x06054b50);
  Put16(out, 0);
  Put16(out, 0);
  Put16(out, static_cast<uint16_t>(items_.size()));
  Put16(out, static_cast<uint16_t>(items_.size()));
  Put32(out, static_cast<uint32_t>(cd.size()));
  Put32(out, cdOffset);
  Put16(out, 0);
  HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  DWORD written = 0;
  BOOL ok = WriteFile(f, out.data(), static_cast<DWORD>(out.size()), &written, nullptr);
  CloseHandle(f);
  return ok && written == out.size();
}
