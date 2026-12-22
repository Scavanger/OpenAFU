// SPDX-License-Identifier: GPL-3.0-or-later
// The texts of the battle (Tactical) in the language pack's words. The game's memory keeps the English ones.
#pragma once
#include <span>
#include <string>

namespace afu::language {

// The messages the program fills in, with placeholders ("Unit {unit} damaged").
std::span<const char* const> tactical_messages();
// A text of the battle as it is shown: a whole one, or one of the messages with its values. The same if the pack
// has none. Log lines the original has cut off at 50 characters are recognised too.
std::string tactical(const std::string& text);

}  // namespace afu::language
