#pragma once
#include <cstdint>
#include <string>
#include <vector>

// ZIP archives without third-party code: a reader (stored and deflate entries, ZIP64 sizes/offsets)
// with its own inflate (RFC 1951) and CRC-32 check, and a writer that stores entries uncompressed.

uint32_t Crc32(const uint8_t* data, size_t size, uint32_t crc = 0);

// Decompresses a raw deflate stream; false on corrupt data.
bool Inflate(const uint8_t* data, size_t size, std::vector<uint8_t>& out, size_t expectedSize = 0);

class ZipReader {
 public:
  struct Entry {
    std::string name;  // forward slashes, as stored
    uint16_t method = 0;
    uint32_t crc = 0;
    uint64_t compressedSize = 0, size = 0, localOffset = 0;
    bool isDir = false;
  };
  ~ZipReader();
  bool open(const std::wstring& path);
  // Reads a ZIP already resident in memory (caller keeps `data` alive while ZipReader is open).
  bool openMemory(const uint8_t* data, size_t size);
  const std::vector<Entry>& entries() const { return entries_; }
  // Decompressed bytes of an entry, CRC-checked; false when unsupported or corrupt.
  bool read(const Entry& e, std::vector<uint8_t>& out) const;

 private:
  void close();
  bool parseCentralDirectory();
  void* file_ = nullptr;
  void* mapping_ = nullptr;
  const uint8_t* data_ = nullptr;
  uint64_t size_ = 0;
  bool mapped_ = false;
  std::vector<Entry> entries_;
};

class ZipWriter {
 public:
  void add(const std::string& name, const std::vector<uint8_t>& data);
  void add(const std::string& name, const std::string& text);
  bool save(const std::wstring& path) const;

 private:
  struct Item {
    std::string name;
    std::vector<uint8_t> data;
    uint32_t crc;
  };
  std::vector<Item> items_;
};
