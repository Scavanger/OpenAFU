// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/subtitles.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace afu {
namespace {

constexpr std::int64_t kLastShown = 5000;  // how long a film's last subtitle stays when no time ends it

// Calls f(line) for each line, without its line break and the spaces at its end.
template <class F>
void each_line(std::string_view file, F f) {
  if (file.substr(0, 3) == "\xef\xbb\xbf") file.remove_prefix(3);
  while (!file.empty()) {
    const std::size_t end = std::min(file.find('\n'), file.size());
    std::string_view line = file.substr(0, end);
    file.remove_prefix(std::min(end + 1, file.size()));
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t' || line.back() == '\x1a')) line.remove_suffix(1);
    f(line);
  }
}

bool is_time_line(std::string_view line) {
  if (line.size() < 6 || line[0] != '#') return false;
  constexpr std::string_view kWord = "time";
  for (std::size_t k = 0; k < kWord.size(); ++k)
    if ((line[k + 1] | 0x20) != kWord[k]) return false;
  return line[5] == ' ' || line[5] == '\t';
}

// "00:01:02,345 --> 00:01:04,000"
bool read_times(std::string_view line, std::int64_t& from, std::int64_t& to) {
  const std::string s(line);
  int a[4], b[4];
  char c1, c2;
  if (std::sscanf(s.c_str(), "%d:%d:%d%c%d --> %d:%d:%d%c%d", &a[0], &a[1], &a[2], &c1, &a[3], &b[0], &b[1], &b[2], &c2, &b[3]) != 10) return false;
  if ((c1 != ',' && c1 != '.') || (c2 != ',' && c2 != '.')) return false;
  for (const int* t : {a, b})
    if (t[0] < 0 || t[0] > 99 || t[1] < 0 || t[1] > 59 || t[2] < 0 || t[2] > 59 || t[3] < 0 || t[3] > 999) return false;
  from = ((a[0] * 60 + a[1]) * 60 + a[2]) * std::int64_t(1000) + a[3];
  to = ((b[0] * 60 + b[1]) * 60 + b[2]) * std::int64_t(1000) + b[3];
  return to > from;
}

std::string stamp(std::int64_t ms) {
  char s[48];
  std::snprintf(s, sizeof s, "%02d:%02d:%02d,%03d", int(ms / 3600000), int(ms / 60000 % 60), int(ms / 1000 % 60), int(ms % 1000));
  return s;
}

}  // namespace

std::vector<Subtitle> parse_sub(std::string_view file) {
  std::vector<Subtitle> out;
  bool open = false;
  auto close = [&](std::int64_t at) {  // the text so far ends here
    if (!open) return;
    out.back().to = at;
    if (out.back().text.empty() || at <= out.back().from) out.pop_back();
    open = false;
  };
  each_line(file, [&](std::string_view line) {
    if (is_time_line(line)) {
      const double seconds = std::atof(std::string(line.substr(5)).c_str());
      const std::int64_t at = seconds > 0 && seconds < 36000 ? std::int64_t(seconds * 1000 + 0.5) : 0;
      close(at);
      out.push_back({at, at, {}});
      open = true;
    } else if (open && !line.empty() && line.substr(0, 2) != "//" && line[0] != '#') {
      if (!out.back().text.empty()) out.back().text += '\n';
      out.back().text += line;
    }
  });
  if (open) close(out.back().from + kLastShown);
  return out;
}

std::vector<Subtitle> parse_srt(std::string_view file) {
  std::vector<Subtitle> out;
  bool open = false;
  each_line(file, [&](std::string_view line) {
    std::int64_t from, to;
    if (read_times(line, from, to)) {
      out.push_back({from, to, {}});
      open = true;
    } else if (line.empty()) {
      open = false;  // (the number before the next times belongs to no text)
    } else if (open) {
      if (!out.back().text.empty()) out.back().text += '\n';
      out.back().text += line;
    }
  });
  std::erase_if(out, [](const Subtitle& s) { return s.text.empty(); });
  std::stable_sort(out.begin(), out.end(), [](const Subtitle& a, const Subtitle& b) { return a.from < b.from; });
  return out;
}

std::string write_srt(const std::vector<Subtitle>& list) {
  std::string out;
  for (std::size_t k = 0; k < list.size(); ++k)
    out += std::to_string(k + 1) + "\n" + stamp(list[k].from) + " --> " + stamp(list[k].to) + "\n" + list[k].text + "\n\n";
  return out;
}

int subtitle_at(const std::vector<Subtitle>& list, std::int64_t ms) {
  for (std::size_t k = list.size(); k-- > 0;)  // the latest one wins where two overlap
    if (list[k].from <= ms && ms < list[k].to) return int(k);
  return -1;
}

}  // namespace afu
