// SPDX-License-Identifier: GPL-3.0-or-later
// Film subtitles. A language pack has them as SubRip files (films/teaser.srt, UTF-8); the translated releases of the
// game have their own .sub files, which the importer turns into those.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace afu {

struct Subtitle {
  std::int64_t from = 0, to = 0;  // milliseconds from the film's start; shown while from <= t < to
  std::string text;               // lines separated by \n
};

// The game's .sub files: "#Time <seconds>" lines, each followed by the text shown from then on (none: nothing is
// shown), and "//" remarks. The bytes of the text are kept as they are (code page 437).
std::vector<Subtitle> parse_sub(std::string_view file);

// SubRip. Entries that cannot be read are skipped; the result is in order of time.
std::vector<Subtitle> parse_srt(std::string_view file);
std::string write_srt(const std::vector<Subtitle>& list);

// The subtitle shown at that time, or -1.
int subtitle_at(const std::vector<Subtitle>& list, std::int64_t ms);

}  // namespace afu
