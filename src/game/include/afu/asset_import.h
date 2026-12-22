// SPDX-License-Identifier: GPL-3.0-or-later
// The pictures and film subtitles of a translated release, as files for a language pack (text_import.h has the texts).
#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "afu/bitmaps.h"
#include "afu/text_import.h"

namespace afu {

struct PackFile {
  std::string path;  // in the pack: graphics/space.mrg, films/teaser.srt
  std::vector<std::uint8_t> bytes;
};

struct PackAssets {
  std::vector<PackFile> files;
  std::size_t pictures = 0, films = 0;  // how many of each
  std::vector<std::string> lines;       // for the import report
};

// What differs in the other release and can be used in its place. Its pictures come in the original's sizes: the
// game's program knows where each goes, and that is the English one.
PackAssets import_assets(const std::vector<std::string>& names, const GameFileReader& original,
                         const std::vector<std::string>& other_names, const GameFileReader& other);

// Writes them into the pack; files that are there stay. False if one could not be written.
bool write_assets(const std::filesystem::path& pack, const std::vector<PackFile>& files);

// `other` in the size of `original`: laid where most of its pixels agree with the original, cut to its edges, and
// filled up with it. nullopt when the two sizes are too far apart to be the same picture.
std::optional<IndexedBitmap> fit_picture(const IndexedBitmap& original, const IndexedBitmap& other);

// Whether two sprite files run the same script with pictures of the same sizes, so that one can replace the other.
bool same_sprite_layout(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b);

std::vector<std::uint8_t> write_mrg(const std::vector<IndexedBitmap>& pictures);

}  // namespace afu
