// SPDX-License-Identifier: GPL-3.0-or-later
// Video packs: their descriptions, finding and choosing them, installing them, and reading their Matroska files.
//   afu-video-pack-tests <tests/data/video_pack>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "afu/enhance/mkv_reader.h"
#include "afu/enhance/video_pack.h"

using namespace afu::enhance;
namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %d %s\n", __LINE__, #c); ++failures; } } while (0)

static void put(const fs::path& p, const std::string& text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}
static std::string get(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
static std::string entry(const std::string& video, const std::string& crc = "0ED80177") {
  return "# made by a tool\r\n[pack]\r\nversion = 1\r\nname = \"Teaser\"\r\nsource_crc = \"" + crc +
         "\"\r\nsource_frames = 1700 # all\r\nframes_per_source_frame = 2\r\nfps = 30\r\nwidth = 1280\r\nheight = 800\r\nvideo = \"" + video +
         "\"\r\nblend = 0.0\r\ncuts = [316, 415]\r\n";
}
static void make_pack(const fs::path& folder, const std::string& name, const std::string& video = "film data") {
  if (!name.empty()) put(folder / "pack.toml", "[video_pack]\nname = \"" + name + "\"\n");
  put(folder / "a.toml", entry("a.mkv"));
  put(folder / "a.mkv", video);
}
static bool empty_but(const fs::path& root, std::size_t n) {
  std::size_t k = 0;
  for ([[maybe_unused]] const auto& e : fs::directory_iterator(root)) ++k;
  return k == n;
}

int main(int argc, char** argv) {
  if (argc != 2) return 2;
  const std::string digits = "123456789";
  CHECK(crc32({reinterpret_cast<const std::uint8_t*>(digits.data()), digits.size()}) == 0xcbf43926u);

  std::string why;
  const auto f = parse_pack_film(entry("0ED80177_teaser.mkv"), "packs", why);
  CHECK(f && f->name == "teaser" && f->source_crc == 0x0ed80177 && f->source_frames == 1700 && f->per_source == 2);
  CHECK(f && f->width == 1280 && f->height == 800 && f->video == fs::path("packs") / "0ED80177_teaser.mkv");
  for (const char* bad : {"../secret.mkv", "..\\\\secret.mkv", "C:x.mkv", "/etc/x", "..", ""}) CHECK(!parse_pack_film(entry(bad), "packs", why) && !why.empty());
  CHECK(!parse_pack_film(entry("a.mkv", "xyz"), "packs", why));
  CHECK(!parse_pack_film("", "packs", why) && !parse_pack_film("not toml [", "packs", why) && !parse_pack_film("[pack]\nversion = 2\n", "packs", why));

  const fs::path work = fs::temp_directory_path() / "afu-video-pack-tests";
  fs::remove_all(work);
  const fs::path root = work / "Enhancements" / "Videos", from = work / "from";
  CHECK(scan_video_packs(root).empty());
  make_pack(root / "beta", "KI (RealESRGAN)");
  make_pack(root / "Alpha", "");
  make_pack(root / ".hidden", "hidden");
  make_pack(root / "off", "off");
  put(root / "nothing" / "readme.txt", "x");
  put(root / "beta" / "lost.toml", entry("lost.mkv", "11111111"));
  std::vector<std::string> notes;
  auto packs = scan_video_packs(root, &notes);
  CHECK(packs.size() == 2 && notes.size() == 3);
  CHECK(packs.size() == 2 && packs[0].id == "Alpha" && packs[0].name == "Alpha" && packs[1].name == "KI (RealESRGAN)" && packs[1].films.size() == 1);
  CHECK(packs[1].find(0x0ed80177, 1700) && !packs[1].find(0x0ed80177, 1699) && !packs[1].find(1, 1700));
  // nothing chosen, or a pack that is gone: the first
  CHECK(select_video_pack(packs, "") == &packs[0] && select_video_pack(packs, "gone") == &packs[0]);
  CHECK(select_video_pack(packs, "beta") == &packs[1] && !select_video_pack(packs, "off") && !select_video_pack({}, ""));

  // installing: a pack, a folder of packs, one that is there already, and what must not change
  make_pack(from / "gamma", "Gamma", std::string(3000000, 'g'));
  make_pack(from / "beta", "New beta", "new");
  put(from / "gamma" / "LICENSE.txt", "terms");
  put(from / "gamma" / "program.exe", "no");
  CHECK(video_packs_at(from / "gamma").size() == 1 && video_packs_at(from / "gamma" / "").size() == 1);
  CHECK(video_packs_at(from).size() == 2 && video_packs_at(work / "missing").empty());
  const std::size_t before = 5;
  CHECK(empty_but(root, before));
  {
    CopyProgress p;
    p.cancel = true;
    const auto r = install_video_packs(video_packs_at(from), root, p);
    CHECK(r.ids.empty() && !r.message.empty() && empty_but(root, before) && get(root / "beta" / "a.mkv") == "film data");
  }
  {
    auto broken = video_packs_at(from);  // a file that goes away meanwhile
    fs::rename(from / "gamma" / "a.mkv", from / "gamma" / "b.mkv");
    CopyProgress p;
    const auto r = install_video_packs(broken, root, p);
    CHECK(r.ids.empty() && !r.message.empty() && empty_but(root, before) && get(root / "beta" / "a.mkv") == "film data");
    fs::rename(from / "gamma" / "b.mkv", from / "gamma" / "a.mkv");
  }
  {
    CopyProgress p;
    const auto found = video_packs_at(from);
    const auto r = install_video_packs(found, root, p);
    CHECK(r.message.empty() && r.ids.size() == 2 && p.done == video_pack_bytes(found));
    CHECK(empty_but(root, before + 1) && get(root / "beta" / "a.mkv") == "new" && !fs::exists(root / "beta" / "lost.toml"));
    CHECK(fs::file_size(root / "gamma" / "a.mkv") == 3000000 && get(root / "gamma" / "LICENSE.txt") == "terms");
    CHECK(!fs::exists(root / "gamma" / "program.exe") && fs::exists(from / "gamma" / "a.mkv"));
    CHECK(scan_video_packs(root).size() == 3);
  }
  {
    CopyProgress p;
    CHECK(!install_video_packs(video_packs_at(root / "gamma"), root, p).message.empty());
    CHECK(fs::file_size(root / "gamma" / "a.mkv") == 3000000);  // installed from itself: left alone
    CHECK(!install_video_packs({}, root, p).message.empty());
  }

  // From a ZIP file (tests/data/video_pack.zip): one pack at its top, named after the file, one in a folder
  const fs::path data = argv[1], zip = data.parent_path() / "video_pack.zip", zips = work / "zips";
  {
    const auto found = video_packs_at(zip);
    CHECK(found.size() == 2 && found[0].id == "video_pack" && found[0].name == "Test clip" && found[1].id == "stored" && found[1].name == "stored");
    CHECK(found.size() == 2 && found[0].films.size() == 1 && found[0].find(0xabcd, 20) && found[0].files.size() == 4);
    CopyProgress stop;
    stop.cancel = true;
    CHECK(!install_video_packs(found, zips, stop).message.empty() && empty_but(zips, 0));
    CopyProgress p;
    const auto r = install_video_packs(found, zips, p);
    CHECK(r.message.empty() && r.ids.size() == 2 && p.done == video_pack_bytes(found) && empty_but(zips, 2));
    auto lines = [](std::string s) {  // (Git gives the .toml the system's line ends; the one in the ZIP file has its own)
      std::erase(s, '\r');
      return s;
    };
    for (const char* pack : {"video_pack", "stored"}) {
      CHECK(get(zips / pack / "0000ABCD_testclip.mkv") == get(data / "0000ABCD_testclip.mkv"));
      CHECK(lines(get(zips / pack / "0000ABCD_testclip.toml")) == lines(get(data / "0000ABCD_testclip.toml")));
    }
    std::string text;  // (longer than the unpacker's memory)
    for (int i = 0; i < 4000; ++i) text += "line " + std::to_string(i) + " of the text, squared " + std::to_string(i * i) + "\n";
    CHECK(get(zips / "video_pack" / "README.md") == text && !fs::exists(zips / "video_pack" / "program.exe") && !fs::exists(work / "escape.txt"));
    CHECK(scan_video_packs(zips).size() == 2);
  }
  {
    const std::string whole = get(zip);
    auto install = [&](const std::string& bytes) {  // what became of it: packs installed, or none and nothing left behind
      fs::remove_all(zips);
      put(work / "x.zip", bytes);
      CopyProgress p;
      const auto r = install_video_packs(video_packs_at(work / "x.zip"), zips, p);
      if (!r.message.empty()) CHECK(r.ids.empty() && (!fs::exists(zips) || empty_but(zips, 0)));
      return r.ids.size();
    };
    auto le = [](std::uint64_t v, int n) {
      std::string s;
      for (int i = 0; i < n; ++i) s += char(v >> (8 * i) & 255);
      return s;
    };
    CHECK(install(whole + "") == 2);
    CHECK(install("") == 0 && install("not a ZIP file, though long enough") == 0 && install(whole.substr(0, whole.size() - 1)) == 0);
    // the same file with its end record's numbers in a ZIP64 one
    const std::size_t end = whole.size() - 22;
    const std::string count = whole.substr(end + 10, 2) + std::string(6, '\0'), length = whole.substr(end + 12, 4) + std::string(4, '\0'),
                      start = whole.substr(end + 16, 4) + std::string(4, '\0');
    const std::string big = whole.substr(0, end) + "PK\x06\x06" + le(44, 8) + le(45, 2) + le(45, 2) + le(0, 8) + count + count + length + start +
                            "PK\x06\x07" + le(0, 4) + le(end, 8) + le(1, 4) + "PK\x05\x06" + le(0, 4) + std::string(12, '\xff') + le(0, 2);
    CHECK(install(big) == 2);
    // a byte of the video changed: found by its checksum
    std::string changed = whole;
    changed[whole.find("0000ABCD_testclip.mkv") + 21 + 1000] ^= 0x10;
    CHECK(install(changed) == 0);
    unsigned seed = 7;
    for (int round = 0; round < 300; ++round) {  // damaged anywhere: no crash, nothing half done
      std::string bytes = whole;
      for (int k = 0; k < 3; ++k) {
        seed = seed * 1103515245u + 12345u;
        const std::size_t back = (seed >> 4) % (round % 2 ? bytes.size() : 1200);  // (every other time in the list at its end)
        bytes[bytes.size() - 1 - back] = char(seed >> 24);
      }
      install(bytes);
    }
  }
  CHECK(!parse_pack_film(entry("\xff\xfe.mkv"), "packs", why));  // not UTF-8

  // Matroska: the clip's 40 packets; cut off anywhere it ends with a reason or early, never with more
  const std::string whole = get(fs::path(argv[1]) / "0000ABCD_testclip.mkv");
  auto packets = [&](const std::string& bytes, std::string& error) {
    put(work / "x.mkv", bytes);
    MkvReader r;
    int n = 0;
    std::vector<std::uint8_t> packet;
    if (r.open(work / "x.mkv"))
      while (r.next(packet)) ++n;
    error = r.error;
    return n;
  };
  std::string error;
  CHECK(packets(whole, error) == 40 && error.empty());
  for (std::size_t n = 0; n < whole.size(); n += 13) CHECK(packets(whole.substr(0, n), error) <= 40);
  CHECK(packets(whole.substr(0, 300), error) == 0 && !error.empty());
  CHECK(packets("", error) == 0 && !error.empty());
  MkvReader none;
  CHECK(!none.open(work / "missing.mkv") && !none.error.empty());
  fs::remove_all(work);
  if (!failures) std::puts("video packs: ok");
  return failures != 0;
}
