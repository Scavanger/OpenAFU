// SPDX-License-Identifier: GPL-3.0-or-later
// A translated release of the game turned into a language pack (assets/languages/README.md): the texts of both
// releases are collected with their places, and paired by place.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "afu/po.h"

namespace afu {

using GameFileReader = std::function<std::optional<std::vector<std::uint8_t>>(const std::string& name)>;

struct GameText {
  std::string file;     // the pack's file it belongs to: dialogue.po, interface.po or actions.po
  std::string text;     // as in the game's files
  std::string context;  // what the engine looks it up under: "object", "computer", "action", "console", "chart" ..., or empty
  std::string voice;    // the voice file spoken with it, if there is exactly one
  std::string place;    // where it is: the same in every language's release
  std::string check;    // the engine's other fields there: the same in every language's release
  std::string note;     // for the translator (UTF-8)
};

// The translated releases are written in code page 437. Stray control characters, which are not drawn, are dropped.
std::string cp437_to_utf8(std::string_view text);

// The line of a conversation as it is shown (step.cpp): without the voice codes some end in.
std::string conversation_line(const std::string& raw);

// Conversations, objects and their descriptions, the library computer, consoles and the star charts' names. `names`: all of the game's files.
std::vector<GameText> collect_game_texts(const std::vector<std::string>& names, const GameFileReader& read);

struct ImportReport {
  std::size_t places = 0, translated = 0, same = 0, missing = 0, unsure = 0, ambiguous = 0, unusable = 0;
  std::vector<std::string> lines;
};
// The pack's files by name. Where the fields around a text differ the entry is marked fuzzy; one text translated
// in several ways gets its most frequent translation, and the others under their voice file.
std::map<std::string, PoFile> import_translation(const std::vector<GameText>& original, const std::vector<GameText>& translated,
                                                 std::string_view language, ImportReport& report);

// Takes over the translations of an earlier file that `po` has none for; returns how many.
std::size_t keep_translations(PoFile& po, const PoFile& before);

}  // namespace afu
