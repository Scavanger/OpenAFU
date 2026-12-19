// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/enhance/json.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace afu::enhance {

namespace {

const Json& null_json() {
  static const Json n;
  return n;
}

struct Parser {
  const std::string& s;
  std::size_t i = 0;
  int line = 1, col = 1;
  std::string error;
  int depth = 0;

  explicit Parser(const std::string& text) : s(text) {}

  bool fail(const std::string& what) {
    if (error.empty()) error = "line " + std::to_string(line) + ", column " + std::to_string(col) + ": " + what;
    return false;
  }
  char peek() const { return i < s.size() ? s[i] : '\0'; }
  char get() {
    if (i >= s.size()) return '\0';
    const char c = s[i++];
    if (c == '\n') { ++line; col = 1; } else ++col;
    return c;
  }
  bool skip_space() {
    for (;;) {
      const char c = peek();
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { get(); continue; }
      if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') {
        while (i < s.size() && peek() != '\n') get();
        continue;
      }
      if (c == '/' && i + 1 < s.size() && s[i + 1] == '*') {
        get(); get();
        while (i + 1 < s.size() && !(s[i] == '*' && s[i + 1] == '/')) get();
        if (i + 1 >= s.size()) return fail("comment not closed");
        get(); get();
        continue;
      }
      return true;
    }
  }
  static void put_utf8(std::string& out, std::uint32_t cp) {
    if (cp < 0x80) out += char(cp);
    else if (cp < 0x800) { out += char(0xc0 | (cp >> 6)); out += char(0x80 | (cp & 0x3f)); }
    else if (cp < 0x10000) { out += char(0xe0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3f)); out += char(0x80 | (cp & 0x3f)); }
    else { out += char(0xf0 | (cp >> 18)); out += char(0x80 | ((cp >> 12) & 0x3f)); out += char(0x80 | ((cp >> 6) & 0x3f)); out += char(0x80 | (cp & 0x3f)); }
  }
  bool hex4(std::uint32_t& v) {
    v = 0;
    for (int k = 0; k < 4; ++k) {
      const char c = get();
      v <<= 4;
      if (c >= '0' && c <= '9') v |= std::uint32_t(c - '0');
      else if (c >= 'a' && c <= 'f') v |= std::uint32_t(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') v |= std::uint32_t(c - 'A' + 10);
      else return fail("bad \\u escape");
    }
    return true;
  }
  bool string(std::string& out) {
    get();  // "
    for (;;) {
      if (i >= s.size()) return fail("text not closed (missing \")");
      const char c = get();
      if (c == '"') return true;
      if (static_cast<unsigned char>(c) < 0x20) return fail("control character inside text");
      if (c != '\\') { out += c; continue; }
      const char e = get();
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
          std::uint32_t cp;
          if (!hex4(cp)) return false;
          if (cp >= 0xd800 && cp < 0xdc00 && peek() == '\\') {
            get();
            if (get() != 'u') return fail("bad surrogate pair");
            std::uint32_t lo;
            if (!hex4(lo)) return false;
            cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
          }
          put_utf8(out, cp);
          break;
        }
        default: return fail(std::string("unknown escape \\") + e);
      }
    }
  }
  bool value(Json& out) {
    if (!skip_space()) return false;
    if (++depth > 200) return fail("nested too deeply");
    const int l = line, c = col;
    const char ch = peek();
    bool ok = true;
    if (ch == '{') {
      out = Json::object();
      get();
      if (!skip_space()) return false;
      if (peek() == '}') get();
      else
        for (;;) {
          if (!skip_space()) return false;
          if (peek() != '"') return fail("expected a \"name\" in braces");
          std::string key;
          if (!string(key)) return false;
          if (!skip_space()) return false;
          if (get() != ':') return fail("expected ':' after \"" + key + "\"");
          Json v;
          if (!value(v)) return false;
          if (out.has(key)) return fail("\"" + key + "\" appears twice");
          out.set(key, std::move(v));
          if (!skip_space()) return false;
          const char d = get();
          if (d == '}') break;
          if (d != ',') return fail("expected ',' or '}' (a missing comma?)");
        }
    } else if (ch == '[') {
      out = Json::array();
      get();
      if (!skip_space()) return false;
      if (peek() == ']') get();
      else
        for (;;) {
          Json v;
          if (!value(v)) return false;
          out.push(std::move(v));
          if (!skip_space()) return false;
          const char d = get();
          if (d == ']') break;
          if (d != ',') return fail("expected ',' or ']' (a missing comma?)");
        }
    } else if (ch == '"') {
      std::string str;
      ok = string(str);
      out = Json::string(std::move(str));
    } else if (ch == 't' && s.compare(i, 4, "true") == 0) {
      for (int k = 0; k < 4; ++k) get();
      out = Json::boolean(true);
    } else if (ch == 'f' && s.compare(i, 5, "false") == 0) {
      for (int k = 0; k < 5; ++k) get();
      out = Json::boolean(false);
    } else if (ch == 'n' && s.compare(i, 4, "null") == 0) {
      for (int k = 0; k < 4; ++k) get();
      out = Json();
    } else if (ch == '-' || (ch >= '0' && ch <= '9')) {
      const std::size_t start = i;
      if (peek() == '-') get();
      while ((peek() >= '0' && peek() <= '9') || peek() == '.' || peek() == 'e' || peek() == 'E' || peek() == '+' || peek() == '-') get();
      const std::string num = s.substr(start, i - start);
      char* end = nullptr;
      const double d = std::strtod(num.c_str(), &end);
      if (!end || *end != '\0' || !std::isfinite(d)) return fail("bad number '" + num + "'");
      out = Json::number(d);
    } else if (ch == '\0') {
      return fail("unexpected end of file");
    } else {
      return fail(std::string("unexpected character '") + ch + "'");
    }
    out.line = l;
    out.column = c;
    --depth;
    return ok;
  }
};

void dump_string(std::ostringstream& o, const std::string& s) {
  o << '"';
  for (const char c : s) {
    switch (c) {
      case '"': o << "\\\""; break;
      case '\\': o << "\\\\"; break;
      case '\n': o << "\\n"; break;
      case '\t': o << "\\t"; break;
      case '\r': o << "\\r"; break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof buf, "\\u%04x", unsigned(c));
          o << buf;
        } else o << c;
    }
  }
  o << '"';
}

void dump_value(std::ostringstream& o, const Json& j) {
  switch (j.type()) {
    case Json::Type::Null: o << "null"; break;
    case Json::Type::Bool: o << (j.as_bool() ? "true" : "false"); break;
    case Json::Type::Number: {
      char buf[32];
      std::snprintf(buf, sizeof buf, "%.9g", j.as_number());
      o << buf;
      break;
    }
    case Json::Type::String: dump_string(o, j.as_string()); break;
    case Json::Type::Array: {
      o << '[';
      for (std::size_t k = 0; k < j.items().size(); ++k) {
        if (k) o << ',';
        dump_value(o, j.items()[k]);
      }
      o << ']';
      break;
    }
    case Json::Type::Object: {
      o << '{';
      bool first = true;
      for (const auto& [key, v] : j.members()) {
        if (!first) o << ',';
        first = false;
        dump_string(o, key);
        o << ':';
        dump_value(o, v);
      }
      o << '}';
      break;
    }
  }
}

}  // namespace

bool Json::parse(const std::string& text, Json& out, std::string& error) {
  Parser p(text);
  std::size_t start = 0;
  if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xef && static_cast<unsigned char>(text[1]) == 0xbb &&
      static_cast<unsigned char>(text[2]) == 0xbf)
    start = 3;  // UTF-8 byte order mark (Notepad)
  p.i = start;
  Json v;
  if (!p.value(v) || !p.skip_space()) { error = p.error; return false; }
  if (p.i != text.size()) { p.fail("extra text after the end"); error = p.error; return false; }
  out = std::move(v);
  return true;
}

bool Json::parse_file(const std::string& path, Json& out, std::string& error) {
  std::string text;
  if (!read_text_file(path, text)) { error = "cannot read " + path; return false; }
  if (!parse(text, out, error)) { error = path + ": " + error; return false; }
  return true;
}

const Json& Json::operator[](std::size_t i) const { return is_array() && i < items_.size() ? items_[i] : null_json(); }

bool Json::has(const std::string& key) const {
  for (const auto& m : members_)
    if (m.first == key) return true;
  return false;
}

const Json& Json::operator[](const std::string& key) const {
  for (const auto& m : members_)
    if (m.first == key) return m.second;
  return null_json();
}

void Json::set(const std::string& key, Json j) {
  for (auto& m : members_)
    if (m.first == key) { m.second = std::move(j); return; }
  members_.emplace_back(key, std::move(j));
}

bool Json::vec(const std::string& key, float* out, int n) const {
  const Json& a = (*this)[key];
  if (!a.is_array() || int(a.size()) != n) return false;
  for (int k = 0; k < n; ++k)
    if (!a[std::size_t(k)].is_number()) return false;
  for (int k = 0; k < n; ++k) out[k] = float(a[std::size_t(k)].as_number());
  return true;
}

std::string Json::dump() const {
  std::ostringstream o;
  dump_value(o, *this);
  return o.str();
}

std::filesystem::path utf8_path(const std::string& path) {
  return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(path.data()), path.size()));
}

bool read_text_file(const std::string& path, std::string& out) {
  std::ifstream f(utf8_path(path), std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

bool read_binary_file(const std::string& path, std::vector<std::uint8_t>& out) {
  std::ifstream f(utf8_path(path), std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  const std::streamoff n = f.tellg();
  if (n < 0) return false;
  f.seekg(0);
  out.resize(std::size_t(n));
  if (n > 0) f.read(reinterpret_cast<char*>(out.data()), n);
  return bool(f) || f.eof();
}

}  // namespace afu::enhance
