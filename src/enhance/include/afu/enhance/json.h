// SPDX-License-Identifier: GPL-3.0-or-later
// A small JSON reader for OpenAFU's enhancement files (ship.json, cinematic scenes). Strict JSON
// (RFC 8259) plus // and /* */ comments, so hand-written files can carry notes. Errors name the line
// and column so a modeller or scene author can find them.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace afu::enhance {

class Json {
 public:
  enum class Type { Null, Bool, Number, String, Array, Object };

  Json() = default;
  static Json number(double d) { Json j; j.type_ = Type::Number; j.num_ = d; return j; }
  static Json string(std::string s) { Json j; j.type_ = Type::String; j.str_ = std::move(s); return j; }
  static Json boolean(bool b) { Json j; j.type_ = Type::Bool; j.bool_ = b; return j; }
  static Json array() { Json j; j.type_ = Type::Array; return j; }
  static Json object() { Json j; j.type_ = Type::Object; return j; }

  // Parses text; on failure returns false with "line L, column C: what" in error.
  static bool parse(const std::string& text, Json& out, std::string& error);
  static bool parse_file(const std::string& path, Json& out, std::string& error);

  Type type() const { return type_; }
  bool is_null() const { return type_ == Type::Null; }
  bool is_bool() const { return type_ == Type::Bool; }
  bool is_number() const { return type_ == Type::Number; }
  bool is_string() const { return type_ == Type::String; }
  bool is_array() const { return type_ == Type::Array; }
  bool is_object() const { return type_ == Type::Object; }

  double as_number(double fallback = 0) const { return is_number() ? num_ : fallback; }
  bool as_bool(bool fallback = false) const { return is_bool() ? bool_ : fallback; }
  const std::string& as_string() const { static const std::string empty; return is_string() ? str_ : empty; }
  std::string as_string(const std::string& fallback) const { return is_string() ? str_ : fallback; }

  // Arrays
  std::size_t size() const { return is_array() ? items_.size() : is_object() ? members_.size() : 0; }
  const Json& operator[](std::size_t i) const;
  const Json& operator[](int i) const { return (*this)[std::size_t(i < 0 ? 0 : i)]; }
  const std::vector<Json>& items() const { return items_; }
  void push(Json j) { items_.push_back(std::move(j)); }

  // Objects (members keep the file's order)
  bool has(const std::string& key) const;
  const Json& operator[](const std::string& key) const;  // a Null value when absent
  const Json& operator[](const char* key) const { return (*this)[std::string(key)]; }
  const std::vector<std::pair<std::string, Json>>& members() const { return members_; }
  void set(const std::string& key, Json j);

  // Helpers for configuration readers
  double num(const std::string& key, double fallback) const { return (*this)[key].as_number(fallback); }
  bool flag(const std::string& key, bool fallback) const { return (*this)[key].as_bool(fallback); }
  std::string str(const std::string& key, const std::string& fallback = {}) const { return (*this)[key].as_string(fallback); }
  // Reads an array of n numbers into out; false (out unchanged) if it is not one.
  bool vec(const std::string& key, float* out, int n) const;

  std::string dump() const;

  // Where the value began in its file (1-based), for messages.
  int line = 0, column = 0;

 private:
  Type type_ = Type::Null;
  bool bool_ = false;
  double num_ = 0;
  std::string str_;
  std::vector<Json> items_;
  std::vector<std::pair<std::string, Json>> members_;
};

// Reads a whole file into a string (false if it cannot be read).
bool read_text_file(const std::string& path, std::string& out);
bool read_binary_file(const std::string& path, std::vector<std::uint8_t>& out);
// A UTF-8 path as a filesystem path (Windows: wide characters).
std::filesystem::path utf8_path(const std::string& path);

}  // namespace afu::enhance
