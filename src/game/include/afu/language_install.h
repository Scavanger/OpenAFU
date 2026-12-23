// SPDX-License-Identifier: GPL-3.0-or-later
// What the launcher's INSTALL LANGUAGE PACK does: copies a finished pack into the languages folder, or makes one
// from a translated release of the game. A pack that is already there is never changed: the new one gets a name of
// its own (de, de-2, ...).
#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "afu/asset_import.h"
#include "afu/program_texts.h"
#include "afu/text_import.h"

namespace afu::language {

struct Installed {
  std::string id;       // the pack's folder in languages; empty: nothing was installed
  std::string message;  // what was done, or why not
  bool text = false, voices = false;  // what the pack has
};

bool is_pack(const std::filesystem::path& folder);
Installed install_pack(const std::filesystem::path& folder, const std::filesystem::path& languages);

// "en", "de", "fr", "es" or "it" by the texts' most common words; empty if none stands out.
std::string guess_language(const std::vector<GameText>& texts);
// `labels`: from the two releases' programs. Those of the example pack for that language come first. `assets`: the
// other release's pictures and film subtitles.
Installed install_translation(const std::vector<GameText>& original, const std::vector<GameText>& translated,
                              const std::filesystem::path& languages, const ProgramTexts& labels = {}, const PackAssets& assets = {});

}  // namespace afu::language
