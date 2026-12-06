#include "Js.h"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
const std::string kEmpty;
}

bool JV::truthy() const {
  if (!p_) return false;
  switch (p_->type()) {
    case Json::Type::Null: return false;
    case Json::Type::Bool: return p_->asBool();
    case Json::Type::Number: {
      double d = p_->asNumber();
      return d != 0 && !std::isnan(d);
    }
    case Json::Type::String: return !p_->asString().empty();
    default: return true;
  }
}

std::string JV::str() const {
  if (!p_) return "undefined";
  switch (p_->type()) {
    case Json::Type::Null: return "null";
    case Json::Type::Bool: return p_->asBool() ? "true" : "false";
    case Json::Type::Number: return NumStr(p_->asNumber());
    case Json::Type::String: return p_->asString();
    case Json::Type::Array: {
      // Array.prototype.toString joins items with commas (null/undefined become empty).
      std::string out;
      for (size_t i = 0; i < p_->size(); ++i) {
        if (i) out += ',';
        JV item(&p_->items()[i]);
        if (!item.nullish()) out += item.str();
      }
      return out;
    }
    default: return "[object Object]";
  }
}

double JV::num() const {
  if (!p_) return NAN;
  switch (p_->type()) {
    case Json::Type::Null: return 0;
    case Json::Type::Bool: return p_->asBool() ? 1 : 0;
    case Json::Type::Number: return p_->asNumber();
    case Json::Type::String: {
      std::string t = Trim(p_->asString());
      if (t.empty()) return 0;
      double v = 0;
      auto r = std::from_chars(t.data(), t.data() + t.size(), v);
      return (r.ec == std::errc() && r.ptr == t.data() + t.size()) ? v : NAN;
    }
    default: return NAN;
  }
}

std::string JV::q() const {
  if (!p_) return "undefined";
  return p_->Dump();
}

const std::string& JV::s() const { return isStr() ? p_->asString() : kEmpty; }

bool JV::strictEq(JV o) const {
  if (!p_ || !o.p_) return !p_ && !o.p_;
  if (p_->type() != o.p_->type()) return false;
  switch (p_->type()) {
    case Json::Type::Null: return true;
    case Json::Type::Bool: return p_->asBool() == o.p_->asBool();
    case Json::Type::Number: return p_->asNumber() == o.p_->asNumber();
    case Json::Type::String: return p_->asString() == o.p_->asString();
    default: return p_ == o.p_;  // objects compare by identity
  }
}

std::string Or(JV v, std::string_view def) { return v.truthy() ? v.str() : std::string(def); }
std::string Or(JV a, JV b, std::string_view def) { return a.truthy() ? a.str() : b.truthy() ? b.str() : std::string(def); }
double OrNum(JV v, double def) { return v.truthy() ? v.num() : def; }
double Nullish(JV v, double def) { return v.nullish() ? def : v.num(); }

std::string NumStr(double v) {
  if (std::isnan(v)) return "NaN";
  if (std::isinf(v)) return v > 0 ? "Infinity" : "-Infinity";
  return FormatJsNumber(v);
}

double Round(double v) {
  // Math.round: halves round up (toward +Infinity); -0.4 → -0.
  if (std::isnan(v) || std::isinf(v)) return v;
  double f = std::floor(v);
  return (v - f >= 0.5) ? f + 1 : f;
}

double Max(double a, double b) {
  if (std::isnan(a) || std::isnan(b)) return NAN;
  return a > b ? a : b;
}

std::string ToFixed(double v, int digits) {
  // Number.prototype.toFixed: the n for which n / 10^f - x is closest to zero; on a tie the larger n.
  if (std::isnan(v)) return "NaN";
  if (std::fabs(v) >= 1e21) return NumStr(v);
  bool neg = v < 0;
  double a = std::fabs(v);
  // The exact decimal expansion of the double (MSVC prints exact digits), then round half up by hand.
  char buf[512];
  snprintf(buf, sizeof buf, "%.120f", a);
  std::string s = buf;
  size_t dot = s.find('.');
  std::string intPart = s.substr(0, dot);
  std::string frac = s.substr(dot + 1);
  std::string keep = intPart + frac.substr(0, static_cast<size_t>(digits));
  bool roundUp = frac.size() > static_cast<size_t>(digits) && frac[static_cast<size_t>(digits)] >= '5';
  if (roundUp) {
    int i = static_cast<int>(keep.size()) - 1;
    while (i >= 0) {
      if (keep[static_cast<size_t>(i)] == '9') {
        keep[static_cast<size_t>(i)] = '0';
        --i;
      } else {
        ++keep[static_cast<size_t>(i)];
        break;
      }
    }
    if (i < 0) keep.insert(keep.begin(), '1');
  }
  size_t intLen = keep.size() - static_cast<size_t>(digits);
  std::string out = keep.substr(0, intLen);
  if (digits > 0) out += "." + keep.substr(intLen);
  // "-0.00" is printed for small negatives, like JavaScript.
  if (neg && v != 0) out = "-" + out;
  return out;
}

std::string Quote(std::string_view s) { return Json::String(std::string(s)).Dump(); }

char32_t DecodeUtf8(std::string_view s, size_t& i) {
  unsigned char c = static_cast<unsigned char>(s[i]);
  char32_t cp;
  int extra;
  if (c < 0x80) { cp = c; extra = 0; }
  else if ((c >> 5) == 0x6) { cp = c & 0x1F; extra = 1; }
  else if ((c >> 4) == 0xE) { cp = c & 0x0F; extra = 2; }
  else if ((c >> 3) == 0x1E) { cp = c & 0x07; extra = 3; }
  else { ++i; return 0xFFFD; }
  ++i;
  for (int k = 0; k < extra && i < s.size(); ++k, ++i) cp = (cp << 6) | (static_cast<unsigned char>(s[i]) & 0x3F);
  return cp;
}

std::u16string ToUtf16(std::string_view s) {
  std::u16string out;
  for (size_t i = 0; i < s.size();) {
    char32_t cp = DecodeUtf8(s, i);
    if (cp >= 0x10000) {
      cp -= 0x10000;
      out += static_cast<char16_t>(0xD800 + (cp >> 10));
      out += static_cast<char16_t>(0xDC00 + (cp & 0x3FF));
    } else {
      out += static_cast<char16_t>(cp);
    }
  }
  return out;
}

bool IsJsSpace(char32_t c) {
  // WhiteSpace and LineTerminator code points of ECMAScript (used by trim and \s).
  return c == 0x09 || c == 0x0A || c == 0x0B || c == 0x0C || c == 0x0D || c == 0x20 || c == 0xA0 || c == 0x1680 ||
         (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000 || c == 0xFEFF;
}

std::string Trim(std::string_view s) {
  size_t start = 0;
  while (start < s.size()) {
    size_t j = start;
    if (!IsJsSpace(DecodeUtf8(s, j))) break;
    start = j;
  }
  return TrimEnd(s.substr(start));
}

std::string TrimEnd(std::string_view s) {
  size_t end = 0, i = 0;
  while (i < s.size()) {
    char32_t c = DecodeUtf8(s, i);
    if (!IsJsSpace(c)) end = i;
  }
  return std::string(s.substr(0, end));
}

std::string Lower(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size();) {
    size_t start = i;
    char32_t c = DecodeUtf8(s, i);
    if (c >= 'A' && c <= 'Z') out += static_cast<char>(c - 'A' + 'a');
    else if (c == 0x212A) out += 'k';                 // KELVIN SIGN lowercases to ASCII k
    else if (c == 0x0130) out += "i\xCC\x87";         // İ → i + combining dot
    else out.append(s.substr(start, i - start));
  }
  return out;
}
