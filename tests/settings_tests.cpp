// SPDX-License-Identifier: GPL-3.0-or-later
// The drawing settings as openafu.ini keeps them.
#include "display.h"
#include "loading_screen.h"

#include <algorithm>
#include <cstdio>

// display.cpp shows this while models load; the settings need neither it nor its lettering.
std::vector<std::uint32_t> afu::platform::loading_picture(int, int, const std::string&, const std::string&) { return {}; }

using afu::platform::GraphicsSettings;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %d %s\n", __LINE__, #c); ++failures; } } while (0)

static bool has(const GraphicsSettings& s, const char* line) {
  const auto lines = s.lines();
  return std::find(lines.begin(), lines.end(), line) != lines.end();
}

int main() {
  GraphicsSettings s;
  CHECK(s.upscaling == 0 && s.crt == 0);
  CHECK(s.lines().size() == 2);  // defaults are not written
  const char* up[] = {"upscaling=off", "upscaling=lanczos", "upscaling=xbr"};
  const char* crt[] = {"crt=off", "crt=soft", "crt=strong"};
  for (int i = 0; i < 3; ++i) {
    CHECK(GraphicsSettings::is_setting(up[i]) && GraphicsSettings::is_setting(crt[i]));
    CHECK(s.read_line(up[i]) && s.upscaling == i);
    CHECK(s.read_line(crt[i]) && s.crt == i);
    CHECK(has(s, up[i]) == (i > 0) && has(s, crt[i]) == (i > 0));
    GraphicsSettings again;
    for (const auto& l : s.lines()) again.read_line(l);
    again.after_reading();
    CHECK(again.lines() == s.lines());
  }
  CHECK(s.read_line("upscaling=XBR\r") && s.upscaling == 2);
  CHECK(s.read_line("upscaling=nonsense") && s.upscaling == 0);
  // hdvideos= names a folder, whose capitals count
  CHECK(GraphicsSettings::is_setting("hdvideos=video-Lanczos") && s.hd_videos.empty() && !has(s, "hdvideos="));
  CHECK(s.read_line("hdvideos=video-Lanczos\r") && s.hd_videos == "video-Lanczos" && has(s, "hdvideos=video-Lanczos"));
  CHECK(s.read_line("hdvideos=OFF") && s.hd_videos == "off" && has(s, "hdvideos=off"));
  s.reset_enhancements();
  CHECK(s.upscaling == 0 && s.crt == 0 && s.hd_videos.empty());
  if (!failures) std::puts("settings: ok");
  return failures != 0;
}
