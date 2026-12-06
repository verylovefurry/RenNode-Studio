#pragma once
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Minimal JSON value with insertion-ordered objects, so a project.json read and written back keeps
// the same key order as the Electron app (JSON.stringify) produced.
class Json {
 public:
  enum class Type { Null, Bool, Number, String, Array, Object };
  using Member = std::pair<std::string, Json>;

  Json() = default;
  static Json Bool(bool v);
  static Json Number(double v);
  static Json String(std::string v);
  static Json Array();
  static Json Object();

  Type type() const { return type_; }
  bool isNull() const { return type_ == Type::Null; }
  bool isString() const { return type_ == Type::String; }
  bool isNumber() const { return type_ == Type::Number; }
  bool isArray() const { return type_ == Type::Array; }
  bool isObject() const { return type_ == Type::Object; }

  bool asBool(bool fallback = false) const { return type_ == Type::Bool ? bool_ : fallback; }
  double asNumber(double fallback = 0) const { return type_ == Type::Number ? number_ : fallback; }
  const std::string& asString() const;
  std::string str(std::string_view fallback = "") const { return type_ == Type::String ? string_ : std::string(fallback); }

  // Arrays
  size_t size() const;
  const Json& operator[](size_t i) const;
  Json& push(Json v);
  const std::vector<Json>& items() const { return array_; }
  std::vector<Json>& items() { return array_; }

  // Objects (missing keys read as a shared null value)
  const Json& operator[](std::string_view key) const;
  Json* find(std::string_view key);
  const Json* find(std::string_view key) const;
  Json& set(std::string_view key, Json v);
  bool erase(std::string_view key);
  const std::vector<Member>& members() const { return object_; }
  std::vector<Member>& members() { return object_; }

  // Parsing reports the byte offset of the first error.
  static bool Parse(std::string_view text, Json& out, size_t* errorAt = nullptr);
  // indent < 0: compact; otherwise pretty-printed with that many spaces (like JSON.stringify).
  std::string Dump(int indent = -1) const;

 private:
  void dumpTo(std::string& out, int indent, int depth) const;

  Type type_ = Type::Null;
  bool bool_ = false;
  double number_ = 0;
  std::string string_;
  std::vector<Json> array_;
  std::vector<Member> object_;
};

// Number text exactly as JavaScript's Number.prototype.toString prints it (shortest round-trip form).
std::string FormatJsNumber(double v);
