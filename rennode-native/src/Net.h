#pragma once
#include <cstdint>
#include <functional>
#include <string>

// HTTPS with Windows' own WinHTTP (redirects followed), and SHA-256 with Windows' CNG.

// GET a text resource; false with `error` set on failure (network, non-200 status).
bool HttpGetText(const std::wstring& url, std::string& body, std::wstring& error);

// Sends a JSON API request (GET or POST) with optional Bearer token and desktop client header.
// Returns true if an HTTP response was received (even 4xx/5xx, reported in `statusOut`), false on network failure.
bool HttpJsonRequest(const std::wstring& method, const std::wstring& url, const std::string& jsonBody,
                     const std::string& bearerToken, int& statusOut, std::string& responseBody, std::wstring& error);

// Downloads to `dest`, reporting received/total bytes (total 0 when unknown) about five times a second.
bool HttpDownload(const std::wstring& url, const std::wstring& dest, const std::function<void(uint64_t received, uint64_t total)>& progress,
                  std::wstring& error);

// Uploads a binary file (application/octet-stream) with optional Bearer token.
bool HttpBinaryUpload(const std::wstring& method, const std::wstring& url, const std::wstring& filePath,
                      const std::string& bearerToken, int& statusOut, std::string& responseBody, std::wstring& error);

// Downloads binary content into `destPath` using Bearer token (atomic write via .tmp).
bool HttpBinaryDownload(const std::wstring& url, const std::wstring& destPath, const std::string& bearerToken,
                        int& statusOut, std::wstring& error);

// Lower-case hex SHA-256 of a file; empty on failure.
std::string Sha256File(const std::wstring& path);
