// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/tactical_text.h"

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

#include "afu/language.h"

namespace afu::language {
namespace {

constexpr const char* kMessages[] = {
    "Shield {unit} holding at {power}",
    "Shield {unit} penetrated.",
    "Unit {unit} damaged",
    "Unit {unit} damaged by concussion.",
    "Unit {unit} damaged by photon blast.",
    "Photon torpedo penetrated {unit}",
    "Photon torpedo repelled by {unit}",
    "Photon penetration of deck {deck}.",
    "Pwr: {power} MW",
};
constexpr std::size_t kLogLine = 0x32;  // a line of the log (0x92bc8)

using Values = std::vector<std::pair<std::string_view, std::string>>;

// Only what is meant for the battle: a plain entry of the same word may say something else.
const std::string* find(std::string_view context, std::string_view text) {
  const std::string key = std::string(context) + '\004' + std::string(text);
  for (const auto* texts : {&pack.messages, &pack.own})
    if (const auto it = texts->find(key); it != texts->end()) return &it->second;
  return nullptr;
}

const std::string* whole(std::string_view text) {
  if (const auto* t = find("tactical", text)) return t;
  return find("engineering", text);  // the ships' systems
}

bool match(std::string_view message, std::string_view text, Values& values) {
  const bool cut = text.size() == kLogLine;
  while (!message.empty()) {
    const std::string_view words = message.substr(0, message.find('{'));
    if (!text.starts_with(words)) return cut && !values.empty() && !text.empty() && words.starts_with(text);
    text.remove_prefix(words.size());
    message.remove_prefix(words.size());
    if (message.empty()) break;
    const std::string_view name = message.substr(0, message.find('}') + 1);
    message.remove_prefix(name.size());
    const std::string_view next = message.substr(0, message.find('{'));
    const std::size_t n = next.empty() ? text.size() : text.find(next.substr(0, next.find(' ', 1)));
    if (n == text.npos || n == 0) return false;
    if (name != "{unit}" && text.substr(0, n).find_first_not_of("-0123456789.") != text.npos) return false;
    values.emplace_back(name, std::string(text.substr(0, n)));
    text.remove_prefix(n);
  }
  return text.empty();
}

}  // namespace

std::span<const char* const> tactical_messages() { return kMessages; }

std::string tactical(const std::string& text) {
  if (pack.messages.empty()) return text;
  std::string_view s(text);
  while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.remove_suffix(1);
  if (s.empty()) return text;
  if (const auto* t = whole(s)) return *t;
  for (const char* message : kMessages) {
    Values values;
    if (!match(message, s, values)) continue;
    const auto* pattern = find("tactical", message);
    if (!pattern) return text;
    std::string out = *pattern;
    for (const auto& [name, value] : values) {
      const std::size_t at = out.find(name);
      if (at == out.npos || out.rfind(name) != at) return text;  // a placeholder is not there exactly once
      const auto* unit = name == "{unit}" ? whole(value) : nullptr;
      out.replace(at, name.size(), unit ? *unit : value);
    }
    return out;
  }
  return text;
}

}  // namespace afu::language
