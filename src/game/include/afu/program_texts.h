// SPDX-License-Identifier: GPL-3.0-or-later
// The texts a release keeps in its program (STTNG.OVL): labels, the pause menu, the star charts' sentences.
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "afu/text_import.h"

namespace afu {

// The texts packs know from the program, in English (context and text).
std::vector<GameText> program_text_list();

struct ProgramTexts {
  std::vector<GameText> original, translated;  // paired by place, for import_translation
  std::size_t missing = 0;                     // texts not found in one of the two programs
};
// `english`, `other`: the STTNG.OVL files. The programs hold their texts in the same order, so the texts between two
// that are the same in both (file names, messages) belong together when there are equally many. That needs no addresses
// and works with any release. Nothing is found in a file that is not such a program.
ProgramTexts pair_program_texts(const std::vector<std::uint8_t>& english, const std::vector<std::uint8_t>& other);

// The pairing itself: for each text of `a` its index in `b`, or -1.
std::vector<int> pair_texts(const std::vector<std::string>& a, const std::vector<std::string>& b);

}  // namespace afu
