#pragma once
#include <string>
#include <string_view>

#include "Json.h"

// JavaScript value semantics over Json, so code ported from the TypeScript compiler/parser reads the
// same and produces byte-identical text. A JV is a view: nullptr means `undefined`.
class JV {
 public:
  JV() = default;
  JV(const Json* p) : p_(p) {}
  JV(const Json& j) : p_(&j) {}

  JV operator[](std::string_view key) const { return p_ && p_->isObject() ? JV(p_->find(key)) : JV(); }
  JV operator[](size_t i) const { return p_ && p_->isArray() && i < p_->size() ? JV(&p_->items()[i]) : JV(); }

  const Json* json() const { return p_; }
  bool undef() const { return !p_; }
  bool nullish() const { return !p_ || p_->isNull(); }  // == null
  bool isStr() const { return p_ && p_->isString(); }
  bool isNum() const { return p_ && p_->isNumber(); }
  bool isBool() const { return p_ && p_->type() == Json::Type::Bool; }
  bool isArr() const { return p_ && p_->isArray(); }
  bool isObj() const { return p_ && p_->isObject(); }
  size_t length() const { return p_ && p_->isArray() ? p_->size() : 0; }

  bool truthy() const;                       // Boolean(x)
  std::string str() const;                   // String(x)  (undefined → "undefined")
  double num() const;                        // Number(x)
  std::string q() const;                     // JSON.stringify(x) (undefined → "undefined" as in a template)
  const std::string& s() const;              // the string itself, or "" when not a string
  bool is(std::string_view lit) const { return isStr() && p_->asString() == lit; }  // x === 'lit'
  bool strictEq(JV o) const;                 // x === y for primitives (undefined === undefined)

 private:
  const Json* p_ = nullptr;
};

// `x || def` where the result is used as a string / number.
std::string Or(JV v, std::string_view def);
std::string Or(JV a, JV b, std::string_view def);
double OrNum(JV v, double def);        // Number(x || def)
double Nullish(JV v, double def);      // Number(x ?? def)

// Number formatting exactly as JavaScript prints it.
std::string NumStr(double v);              // String(n): NaN, Infinity, 1e+21, 0.1 …
std::string ToFixed(double v, int digits); // n.toFixed(d)
double Round(double v);                    // Math.round
double Max(double a, double b);            // Math.max (NaN wins)

std::string Quote(std::string_view s);     // JSON.stringify(string)
std::string Trim(std::string_view s);      // String.prototype.trim (JS whitespace, UTF-8)
std::string TrimEnd(std::string_view s);   // .replace(/\s+$/, '')
std::string Lower(std::string_view s);     // toLowerCase where the result is then filtered to ASCII
bool IsJsSpace(char32_t c);

// UTF-8 helpers
char32_t DecodeUtf8(std::string_view s, size_t& i);  // advances i past one code point
std::u16string ToUtf16(std::string_view s);
