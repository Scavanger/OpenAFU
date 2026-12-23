// SPDX-License-Identifier: GPL-3.0-or-later
// The decoding of video packs, on a made-up clip (tests/data/video_pack: 40 pictures of 128 x 80, picture i all in
// red 6 i, green 240 - 6 i, blue 100; AV1, 10 bits). No game files needed.
//   afu-hd-film-tests <tests/data/video_pack>
//   afu-hd-film-tests <film.fvf> <pack folder>    by hand: a real pack against the game's film (time, speed)
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>
#include <vector>

#include "afu/fvf.h"
#include "hd_film.h"

namespace fs = std::filesystem;
using namespace afu;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %d %s\n", __LINE__, #c); ++failures; } } while (0)

static std::vector<std::uint8_t> read_file(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The picture of exactly this index, waiting for it; null after a failure.
static const HdFilm::Picture* wait_for(HdFilm& f, int index) {
  for (int i = 0; i < 20000; ++i) {
    const auto* p = f.picture(index);
    if (p && p->index == index) return p;
    if (!p && !f.error().empty()) return nullptr;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return nullptr;
}

static int compare(const char* film, const char* folder) {
  const auto file = read_file(film);
  FvfDecoder fvf;
  if (!fvf.open(file)) { std::printf("not a film\n"); return 1; }
  const auto packs = enhance::video_packs_at(folder);
  const auto* entry = packs.empty() ? nullptr : packs[0].find(enhance::crc32(file), fvf.frame_count());
  if (!entry) { std::printf("the pack has no pictures for this film\n"); return 1; }
  {  // how fast it decodes
    HdFilm hd;
    if (!hd.open(*entry)) { std::printf("%s\n", hd.error().c_str()); return 1; }
    const auto t0 = std::chrono::steady_clock::now();
    int n = 0;
    while (n < std::min(hd.pictures(), 900) && wait_for(hd, n)) ++n;
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("%s: %d pictures in %.2f s, %.0f a second %s\n", packs[0].name.c_str(), n, s, n / s, hd.error().c_str());
  }
  // the pack's pictures reduced to 40 x 25 against the film's, some pictures earlier or later
  constexpr int kShift = 4;
  double sum[2 * kShift + 1] = {};
  long count = 0;
  auto reduce = [](const std::uint32_t* rgb, int w, int h) {
    std::vector<double> out(1000);
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) out[std::size_t(y * 25 / h * 40 + x * 40 / w)] += double(rgb[y * w + x] >> 8 & 255) * 1000 / (double(w) * h);
    return out;
  };
  HdFilm hd;
  if (!hd.open(*entry)) return 1;
  std::vector<std::vector<double>> theirs;
  const int frames = std::min(fvf.frame_count() - 1, 600);
  for (int i = 0; i < frames * hd.per_source(); ++i) {
    const auto* p = wait_for(hd, i);
    if (!p) { std::printf("stopped at %d: %s\n", i, hd.error().c_str()); return 1; }
    theirs.push_back(reduce(p->rgb.data(), p->width, p->height));
  }
  for (int k = 0; k < frames && fvf.next(); ++k) {
    const auto ours = reduce(fvf.rgb().data(), 320, 200);
    const int at = k * hd.per_source();
    if (at < kShift || at + kShift >= int(theirs.size())) continue;
    ++count;
    for (int d = -kShift; d <= kShift; ++d)
      for (int i = 0; i < 1000; ++i) sum[d + kShift] += std::abs(ours[std::size_t(i)] - theirs[std::size_t(at + d)][std::size_t(i)]);
  }
  for (int d = -kShift; d <= kShift; ++d) std::printf("  %+d pictures: difference %.3f\n", d, sum[d + kShift] / 1000 / double(std::max(count, 1L)));
  return 0;
}

int main(int argc, char** argv) {
  if (argc == 3) return compare(argv[1], argv[2]);
  if (argc != 2) return 2;
  const auto packs = enhance::video_packs_at(argv[1]);
  CHECK(packs.size() == 1);
  if (packs.empty()) return 1;
  const auto* entry = packs[0].find(0x0000abcd, 20);
  CHECK(entry != nullptr);
  if (!entry) return 1;
  auto right = [](const HdFilm::Picture* p, int i) {
    if (!p || p->index != i || p->width != 128 || p->height != 80 || p->rgb.size() != 128 * 80) return false;
    const std::uint32_t c = p->rgb[40 * 128 + 64];
    return std::abs(int(c >> 16) - 6 * i) <= 6 && std::abs(int(c >> 8 & 255) - (240 - 6 * i)) <= 6 && std::abs(int(c & 255) - 100) <= 6;
  };
  {  // every picture, in its place and colour
    HdFilm f;
    CHECK(f.open(*entry));
    CHECK(f.pictures() == 40 && f.per_source() == 2);
    f.wait_first(5000);
    for (int i = 0; i < 40; ++i) CHECK(right(wait_for(f, i), i));
    CHECK(f.error().empty());
    const auto* last = f.picture(1000);
    CHECK(last && last->index == 39);  // stays at the end
  }
  {  // some left out: the one due, not the one after the last
    HdFilm f;
    CHECK(f.open(*entry));
    for (const int i : {5, 6, 17, 39}) {
      const auto* p = f.picture(i);
      for (int k = 0; k < 5000 && !(p && p->index == i) && f.error().empty(); ++k) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        p = f.picture(i);
      }
      CHECK(right(p, i));
    }
  }
  {  // closed while it decodes
    HdFilm f;
    CHECK(f.open(*entry));
  }
  const fs::path work = fs::temp_directory_path() / "afu-hd-film-tests";
  fs::remove_all(work);
  fs::create_directories(work);
  const auto whole = read_file(entry->video);
  auto with = [&](const std::vector<std::uint8_t>& bytes) {
    std::ofstream(work / "broken.mkv", std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    enhance::PackFilm e = *entry;
    e.video = work / "broken.mkv";
    return e;
  };
  {  // cut off: the pictures before the cut, then a failure
    HdFilm f;
    CHECK(f.open(with({whole.begin(), whole.begin() + std::ptrdiff_t(whole.size() * 2 / 3)})));
    CHECK(right(wait_for(f, 0), 0));
    CHECK(wait_for(f, 39) == nullptr && !f.error().empty());
  }
  {  // shorter than its description says
    enhance::PackFilm e = *entry;
    e.source_frames = 30;
    HdFilm f;
    CHECK(f.open(e));
    CHECK(wait_for(f, 59) == nullptr && !f.error().empty());
  }
  {  // another size than its description says
    enhance::PackFilm e = *entry;
    e.width = 1280;
    HdFilm f;
    CHECK(f.open(e));
    CHECK(wait_for(f, 0) == nullptr && !f.error().empty());
  }
  unsigned seed = 1;
  for (int round = 0; round < 300; ++round) {  // damaged anywhere: no crash, no endless wait
    auto bytes = whole;
    for (int k = 0; k < 4; ++k) {
      seed = seed * 1103515245u + 12345u;
      bytes[(seed >> 8) % bytes.size()] = std::uint8_t(seed >> 24);
    }
    HdFilm f;
    if (!f.open(with(bytes))) continue;
    f.wait_first(2000);
    for (int i = 0; i < 40; i += 5) f.picture(i);
  }
  {
    HdFilm f;
    CHECK(!f.open(with({1, 2, 3})) && !f.error().empty());
  }
  fs::remove_all(work);
  if (!failures) std::puts("hd film: ok");
  return failures != 0;
}
