#pragma once
#include <cstdint>
#include <functional>
#include <string>

// HTTPS with Windows' own WinHTTP (redirects followed), and SHA-256 with Windows' CNG.

// GET a text resource; false with `error` set on failure (network, non-200 status).
bool HttpGetText(const std::wstring& url, std::string& body, std::wstring& error);

// Downloads to `dest`, reporting received/total bytes (total 0 when unknown) about five times a second.
bool HttpDownload(const std::wstring& url, const std::wstring& dest, const std::function<void(uint64_t received, uint64_t total)>& progress,
                  std::wstring& error);

// Lower-case hex SHA-256 of a file; empty on failure.
std::string Sha256File(const std::wstring& path);
