// SPDX-License-Identifier: GPL-3.0-or-later
// Accented letters for the game's fonts, which have none: made from the font's own letters for language packs.
#pragma once
#include "afu/bitmaps.h"

namespace afu {

// Adds the Latin-1 letters and signs (0xa0..0xff) the font has no picture for; those it has stay as they are.
void add_accented_letters(Font& font);

}  // namespace afu
