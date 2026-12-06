#pragma once
#include <string>
#include <string_view>

// UTF-8 is the app's text format (JSON, .rpy, locale tables); Windows APIs take UTF-16.
std::wstring Widen(std::string_view utf8);
std::string Narrow(std::wstring_view utf16);

// Whole-file reads/writes; ReadFileUtf8 returns false when the file cannot be opened.
bool ReadFileUtf8(const std::wstring& path, std::string& out);
bool WriteFileUtf8(const std::wstring& path, std::string_view data);
