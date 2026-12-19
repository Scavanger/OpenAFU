// SPDX-License-Identifier: GPL-3.0-or-later
// PNG writing for tools and screenshots (stb_image_write, public domain / MIT).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace afu::enhance {

// rgba: width x height x 4 bytes, top row first.
std::vector<std::uint8_t> encode_png(const std::uint8_t* rgba, int width, int height);
bool write_png(const std::string& path, const std::uint8_t* rgba, int width, int height);
bool write_file(const std::string& path, const std::vector<std::uint8_t>& bytes);
bool write_text(const std::string& path, const std::string& text);
// PNG or JPEG bytes to RGBA8 (top row first).
bool decode_image(const std::vector<std::uint8_t>& bytes, int& width, int& height, std::vector<std::uint8_t>& rgba);

}  // namespace afu::enhance
