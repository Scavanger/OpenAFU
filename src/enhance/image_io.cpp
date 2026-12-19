// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/enhance/image_io.h"

#include <algorithm>
#include <fstream>

#include "afu/enhance/json.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "../third_party/stb_image_write.h"
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

namespace afu::enhance {

namespace {
void append(void* ctx, void* data, int size) {
  auto* v = static_cast<std::vector<std::uint8_t>*>(ctx);
  const auto* p = static_cast<const std::uint8_t*>(data);
  v->insert(v->end(), p, p + size);
}
}  // namespace

std::vector<std::uint8_t> encode_png(const std::uint8_t* rgba, int width, int height) {
  std::vector<std::uint8_t> out;
  stbi_write_png_to_func(append, &out, width, height, 4, rgba, width * 4);
  return out;
}

bool write_file(const std::string& path, const std::vector<std::uint8_t>& bytes) {
  std::ofstream f(utf8_path(path), std::ios::binary);
  if (!f) return false;
  f.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
  return bool(f);
}

bool write_text(const std::string& path, const std::string& text) {
  return write_file(path, std::vector<std::uint8_t>(text.begin(), text.end()));
}

bool write_png(const std::string& path, const std::uint8_t* rgba, int width, int height) {
  const std::vector<std::uint8_t> png = encode_png(rgba, width, height);
  return !png.empty() && write_file(path, png);
}

}  // namespace afu::enhance
