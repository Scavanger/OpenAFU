// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/po.h"

namespace afu {
namespace {

// The quoted string in `s`, its escapes resolved, added to `out`.
bool unquote(std::string_view s, std::string& out) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  if (s.size() < 2 || s.front() != '"' || s.back() != '"') return false;
  s = s.substr(1, s.size() - 2);
  for (std::size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '"') return false;
    if (s[i] != '\\') { out += s[i]; continue; }
    if (++i >= s.size()) return false;
    switch (s[i]) {
      case 'n': out += '\n'; break;
      case 'r': out += '\r'; break;
      case 't': out += '\t'; break;
      case '"': case '\\': out += s[i]; break;
      case 'x': {  // written below for other control characters: always two digits
        auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
        if (i + 2 >= s.size() || digit(s[i + 1]) < 0 || digit(s[i + 2]) < 0) return false;
        out += char(digit(s[i + 1]) * 16 + digit(s[i + 2]));
        i += 2;
        break;
      }
      default: return false;
    }
  }
  return true;
}

void quote(std::string& out, std::string_view word, std::string_view text) {
  static const char* hex = "0123456789abcdef";
  auto one = [&out](std::string_view t) {
    out += '"';
    for (const char c : t) {
      const auto b = static_cast<unsigned char>(c);
      if (c == '\n') out += "\\n";
      else if (c == '\r') out += "\\r";
      else if (c == '\t') out += "\\t";
      else if (c == '"' || c == '\\') { out += '\\'; out += c; }
      else if (b < 0x20 || b == 0x7f) { out += "\\x"; out += hex[b >> 4]; out += hex[b & 15]; }
      else out += c;
    }
    out += "\"\n";
  };
  out += word;
  out += ' ';
  const std::size_t nl = text.find('\n');
  if (nl == std::string_view::npos || nl + 1 == text.size()) { one(text); return; }
  one({});  // several lines: one string for each, as gettext writes them
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    const std::size_t n = end == std::string_view::npos ? text.size() : end + 1;
    one(text.substr(0, n));
    text.remove_prefix(n);
  }
}

}  // namespace

std::optional<PoFile> parse_po(std::string_view file, std::string* error) {
  PoFile po;
  PoEntry e;
  enum { None, Context, Id, Text } part = None;
  bool has_id = false, has_text = false;
  int number = 0;
  auto fail = [&](const char* what) -> std::optional<PoFile> {
    if (error) *error = "line " + std::to_string(number) + ": " + what;
    return std::nullopt;
  };
  auto finish = [&] {
    if (has_text) {
      if (e.id.empty() && e.context.empty()) po.header = e.text;
      else po.entries.push_back(std::move(e));
    }
    e = PoEntry{};
    part = None;
    has_id = has_text = false;
  };
  if (file.substr(0, 3) == "\xef\xbb\xbf") file.remove_prefix(3);
  while (!file.empty()) {
    const std::size_t end = file.find('\n');
    std::string_view l = file.substr(0, end);
    file.remove_prefix(end == std::string_view::npos ? file.size() : end + 1);
    ++number;
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ' || l.back() == '\t')) l.remove_suffix(1);
    while (!l.empty() && (l.front() == ' ' || l.front() == '\t')) l.remove_prefix(1);
    if (l.empty()) continue;
    if (l.front() == '#') {
      if (l.substr(0, 2) == "#~" || l.substr(0, 2) == "#|") continue;  // no longer used; the previous original
      if (has_text) finish();
      const char kind = l.size() > 1 ? l[1] : ' ';
      std::string_view rest = l.substr(kind == '.' || kind == ':' || kind == ',' ? 2 : 1);
      if (!rest.empty() && rest.front() == ' ') rest.remove_prefix(1);
      if (kind == '.') e.notes.emplace_back(rest);
      else if (kind == ':') e.places.emplace_back(rest);
      else if (kind == ',') e.fuzzy = e.fuzzy || rest.find("fuzzy") != std::string_view::npos;
      else e.translator.emplace_back(rest);
      continue;
    }
    auto word = [&l](std::string_view w) {
      if (l.substr(0, w.size()) != w || l.size() == w.size() || (l[w.size()] != ' ' && l[w.size()] != '\t' && l[w.size()] != '"')) return false;
      l.remove_prefix(w.size());
      return true;
    };
    if (word("msgctxt")) { if (has_text) finish(); part = Context; }
    else if (word("msgid")) { if (has_text) finish(); part = Id; has_id = true; }
    else if (word("msgstr")) { if (!has_id) return fail("msgstr without msgid"); part = Text; has_text = true; }
    else if (l.front() != '"') return fail("not understood");
    if (part == None) return fail("text outside an entry");
    if (!unquote(l, part == Context ? e.context : part == Id ? e.id : e.text)) return fail("bad quoted text");
  }
  finish();
  return po;
}

std::string write_po(const PoFile& po) {
  std::string out;
  quote(out, "msgid", "");
  quote(out, "msgstr", po.header.empty() ? "Content-Type: text/plain; charset=UTF-8\n" : po.header);
  for (const PoEntry& e : po.entries) {
    out += '\n';
    for (const auto& s : e.translator) out += "# " + s + "\n";
    for (const auto& s : e.notes) out += "#. " + s + "\n";
    for (const auto& s : e.places) out += "#: " + s + "\n";
    if (e.fuzzy) out += "#, fuzzy\n";
    if (!e.context.empty()) quote(out, "msgctxt", e.context);
    quote(out, "msgid", e.id);
    quote(out, "msgstr", e.text);
  }
  return out;
}

}  // namespace afu
