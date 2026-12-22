// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "afu/bitmaps.h"
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

namespace afu::language {

// Loaded once before starting the script thread. Only presentation uses the
// translated strings. The script records and save data stay in their original encoding.
struct Pack {
  std::filesystem::path text_dir, voice_dir;
  std::unordered_map<std::string, std::string> messages;
  unsigned rejected = 0;
  void load(const std::filesystem::path& root, std::string text_id, std::string voice_id);
  std::string get(const std::string& source, std::string_view context = {}) const;
  std::filesystem::path resource(std::string name) const;
};
extern Pack pack;
std::string action(const std::string& verb, const std::string& item,
                   const std::string& prep = {}, const std::string& target = {});
std::optional<Font> font(std::span<const std::uint8_t> bytes);
}  // namespace afu::language
