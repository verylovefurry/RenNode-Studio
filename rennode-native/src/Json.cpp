#include "Json.h"

#include <charconv>
#include <cmath>
#include <cstring>

namespace {
const Json kNull;
const std::string kEmpty;
constexpr int kMaxDepth = 200;

void AppendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

class Parser {
 public:
  explicit Parser(std::string_view t) : t_(t) {}
  bool parse(Json& out) {
    skipWs();
    if (!value(out, 0)) return false;
    skipWs();
    return pos_ == t_.size();
  }
  size_t pos() const { return pos_; }

 private:
  void skipWs() {
    while (pos_ < t_.size() && (t_[pos_] == ' ' || t_[pos_] == '\t' || t_[pos_] == '\n' || t_[pos_] == '\r')) ++pos_;
  }
  bool literal(std::string_view word) {
    if (t_.substr(pos_, word.size()) != word) return false;
    pos_ += word.size();
    return true;
  }
  bool hex4(uint32_t& v) {
    if (pos_ + 4 > t_.size()) return false;
    v = 0;
    for (int i = 0; i < 4; ++i) {
      char c = t_[pos_++];
      v <<= 4;
      if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
      else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
      else return false;
    }
    return true;
  }
  bool string(std::string& out) {
    if (pos_ >= t_.size() || t_[pos_] != '"') return false;
    ++pos_;
    while (pos_ < t_.size()) {
      char c = t_[pos_++];
      if (c == '"') return true;
      if (static_cast<unsigned char>(c) < 0x20) return false;
      if (c != '\\') {
        out += c;
        continue;
      }
      if (pos_ >= t_.size()) return false;
      char e = t_[pos_++];
      switch (e) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          uint32_t cp;
          if (!hex4(cp)) return false;
          if (cp >= 0xD800 && cp <= 0xDBFF && t_.substr(pos_, 2) == "\\u") {
            size_t save = pos_;
            pos_ += 2;
            uint32_t lo;
            if (hex4(lo) && lo >= 0xDC00 && lo <= 0xDFFF) cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            else pos_ = save;
          }
          AppendUtf8(out, cp);
          break;
        }
        default: return false;
      }
    }
    return false;
  }
  bool number(Json& out) {
    size_t start = pos_;
    if (t_[pos_] == '-') ++pos_;
    while (pos_ < t_.size() && (isdigit(static_cast<unsigned char>(t_[pos_])) || t_[pos_] == '.' || t_[pos_] == 'e' || t_[pos_] == 'E' || t_[pos_] == '+' || t_[pos_] == '-')) ++pos_;
    double v = 0;
    auto r = std::from_chars(t_.data() + start, t_.data() + pos_, v);
    if (r.ec != std::errc() || r.ptr != t_.data() + pos_) return false;
    out = Json::Number(v);
    return true;
  }
  bool value(Json& out, int depth) {
    if (depth > kMaxDepth || pos_ >= t_.size()) return false;
    char c = t_[pos_];
    if (c == '{') {
      ++pos_;
      out = Json::Object();
      skipWs();
      if (pos_ < t_.size() && t_[pos_] == '}') return ++pos_, true;
      while (true) {
        skipWs();
        std::string key;
        if (!string(key)) return false;
        skipWs();
        if (pos_ >= t_.size() || t_[pos_++] != ':') return false;
        skipWs();
        Json v;
        if (!value(v, depth + 1)) return false;
        out.set(key, std::move(v));
        skipWs();
        if (pos_ >= t_.size()) return false;
        if (t_[pos_] == ',') { ++pos_; continue; }
        if (t_[pos_] == '}') return ++pos_, true;
        return false;
      }
    }
    if (c == '[') {
      ++pos_;
      out = Json::Array();
      skipWs();
      if (pos_ < t_.size() && t_[pos_] == ']') return ++pos_, true;
      while (true) {
        skipWs();
        Json v;
        if (!value(v, depth + 1)) return false;
        out.push(std::move(v));
        skipWs();
        if (pos_ >= t_.size()) return false;
        if (t_[pos_] == ',') { ++pos_; continue; }
        if (t_[pos_] == ']') return ++pos_, true;
        return false;
      }
    }
    if (c == '"') {
      std::string s;
      if (!string(s)) return false;
      out = Json::String(std::move(s));
      return true;
    }
    if (c == 't') return literal("true") && (out = Json::Bool(true), true);
    if (c == 'f') return literal("false") && (out = Json::Bool(false), true);
    if (c == 'n') return literal("null") && (out = Json(), true);
    if (c == '-' || (c >= '0' && c <= '9')) return number(out);
    return false;
  }

  std::string_view t_;
  size_t pos_ = 0;
};

void DumpString(std::string& out, const std::string& s) {
  out += '"';
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          snprintf(buf, sizeof buf, "\\u%04x", c);
          out += buf;
        } else {
          out += static_cast<char>(c);
        }
    }
  }
  out += '"';
}

void Newline(std::string& out, int indent, int depth) {
  out += '\n';
  out.append(static_cast<size_t>(indent * depth), ' ');
}
}  // namespace

std::string FormatJsNumber(double v) {
  if (!std::isfinite(v)) return "null";  // JSON.stringify writes NaN/Infinity as null
  if (v == 0) return "0";                 // also -0
  char buf[64];
  // Shortest round-trip digits in scientific form: d[.ddd]e±x
  auto r = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::scientific);
  std::string sci(buf, r.ptr);
  std::string out;
  size_t i = 0;
  if (sci[0] == '-') {
    out += '-';
    i = 1;
  }
  size_t ePos = sci.find('e');
  std::string digits;
  for (size_t k = i; k < ePos; ++k)
    if (sci[k] != '.') digits += sci[k];
  int exp = std::atoi(sci.c_str() + ePos + 1);
  int k = static_cast<int>(digits.size());
  int n = exp + 1;  // position of the decimal point relative to the digits
  if (k <= n && n <= 21) {
    out += digits;
    out.append(static_cast<size_t>(n - k), '0');
  } else if (0 < n && n <= 21) {
    out += digits.substr(0, static_cast<size_t>(n));
    out += '.';
    out += digits.substr(static_cast<size_t>(n));
  } else if (-6 < n && n <= 0) {
    out += "0.";
    out.append(static_cast<size_t>(-n), '0');
    out += digits;
  } else {
    out += digits[0];
    if (k > 1) {
      out += '.';
      out += digits.substr(1);
    }
    out += 'e';
    out += (n - 1 >= 0) ? '+' : '-';
    out += std::to_string(std::abs(n - 1));
  }
  return out;
}

Json Json::Bool(bool v) {
  Json j;
  j.type_ = Type::Bool;
  j.bool_ = v;
  return j;
}
Json Json::Number(double v) {
  Json j;
  j.type_ = Type::Number;
  j.number_ = v;
  return j;
}
Json Json::String(std::string v) {
  Json j;
  j.type_ = Type::String;
  j.string_ = std::move(v);
  return j;
}
Json Json::Array() {
  Json j;
  j.type_ = Type::Array;
  return j;
}
Json Json::Object() {
  Json j;
  j.type_ = Type::Object;
  return j;
}

const std::string& Json::asString() const { return type_ == Type::String ? string_ : kEmpty; }
size_t Json::size() const { return type_ == Type::Array ? array_.size() : type_ == Type::Object ? object_.size() : 0; }
const Json& Json::operator[](size_t i) const { return (type_ == Type::Array && i < array_.size()) ? array_[i] : kNull; }

Json& Json::push(Json v) {
  if (type_ != Type::Array) *this = Array();
  array_.push_back(std::move(v));
  return array_.back();
}

const Json* Json::find(std::string_view key) const {
  if (type_ != Type::Object) return nullptr;
  for (const auto& m : object_)
    if (m.first == key) return &m.second;
  return nullptr;
}
Json* Json::find(std::string_view key) { return const_cast<Json*>(static_cast<const Json*>(this)->find(key)); }
const Json& Json::operator[](std::string_view key) const {
  const Json* j = find(key);
  return j ? *j : kNull;
}

Json& Json::set(std::string_view key, Json v) {
  if (type_ != Type::Object) *this = Object();
  if (Json* existing = find(key)) return *existing = std::move(v);
  object_.emplace_back(std::string(key), std::move(v));
  return object_.back().second;
}

bool Json::erase(std::string_view key) {
  for (auto it = object_.begin(); it != object_.end(); ++it) {
    if (it->first == key) {
      object_.erase(it);
      return true;
    }
  }
  return false;
}

bool Json::Parse(std::string_view text, Json& out, size_t* errorAt) {
  Parser p(text);
  Json result;
  bool ok = p.parse(result);
  if (ok) out = std::move(result);
  else if (errorAt) *errorAt = p.pos();
  return ok;
}

std::string Json::Dump(int indent) const {
  std::string out;
  dumpTo(out, indent, 0);
  return out;
}

void Json::dumpTo(std::string& out, int indent, int depth) const {
  switch (type_) {
    case Type::Null: out += "null"; break;
    case Type::Bool: out += bool_ ? "true" : "false"; break;
    case Type::Number: out += FormatJsNumber(number_); break;
    case Type::String: DumpString(out, string_); break;
    case Type::Array:
      if (array_.empty()) {
        out += "[]";
        break;
      }
      out += '[';
      for (size_t i = 0; i < array_.size(); ++i) {
        if (i) out += ',';
        if (indent >= 0) Newline(out, indent, depth + 1);
        array_[i].dumpTo(out, indent, depth + 1);
      }
      if (indent >= 0) Newline(out, indent, depth);
      out += ']';
      break;
    case Type::Object:
      if (object_.empty()) {
        out += "{}";
        break;
      }
      out += '{';
      for (size_t i = 0; i < object_.size(); ++i) {
        if (i) out += ',';
        if (indent >= 0) Newline(out, indent, depth + 1);
        DumpString(out, object_[i].first);
        out += indent >= 0 ? ": " : ":";
        object_[i].second.dumpTo(out, indent, depth + 1);
      }
      if (indent >= 0) Newline(out, indent, depth);
      out += '}';
      break;
  }
}
