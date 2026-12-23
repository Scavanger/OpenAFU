// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/away/screen_text.h"

#include <cstdio>

namespace afu::away {

std::vector<ScreenText> parse_screen_texts(const std::vector<std::uint8_t>& file) {
  std::vector<ScreenText> out;
  const std::size_t n = file.size();
  const char* data = reinterpret_cast<const char*>(file.data());
  std::size_t p = 0;
  while (p < n) {
    while (p < n && (data[p] == '\r' || data[p] == '\n')) ++p;
    if (p >= n || data[p] == 0x1a) break;
    if (data[p] == '#') {
      while (p < n && data[p] != '\n') ++p;
      if (p < n) ++p;
      continue;
    }
    std::string header;
    while (p < n && data[p] != '@') header += data[p++];
    if (p >= n) break;
    ++p;
    ScreenText t;
    const bool ok = std::sscanf(header.c_str(), "%d %d %d %d %d %d", &t.record, &t.x, &t.y, &t.w, &t.h, &t.font) == 6;
    while (p < n && data[p] != '@') {
      if (data[p] == '\r') {
        if (p + 1 < n && data[p + 1] == '\n') ++p;
        t.text += '\n';
      } else {
        t.text += data[p];
      }
      ++p;
    }
    if (p < n) ++p;
    if (ok) out.push_back(std::move(t));
  }
  return out;
}

}  // namespace afu::away
