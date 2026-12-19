// SPDX-License-Identifier: GPL-3.0-or-later
// A loading picture in the launcher's manner (lcars.h): shown while something slow is made ready, such as
// the new ship models when a battle begins.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace afu::platform {

// width x height pixels, 0x00RRGGBB, top row first (empty if SDL's software renderer cannot be made).
std::vector<std::uint32_t> loading_picture(int width, int height, const std::string& title, const std::string& detail);

}  // namespace afu::platform
