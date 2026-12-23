// SPDX-License-Identifier: GPL-3.0-or-later
// Language packs from a translated release. All texts here are made up; no game files are needed.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "afu/asset_import.h"
#include "afu/away/screen_text.h"
#include "afu/chart_text.h"
#include "afu/font_letters.h"
#include "afu/language.h"
#include "afu/language_install.h"
#include "afu/po.h"
#include "afu/program_texts.h"
#include "afu/subtitles.h"
#include "afu/tactical_text.h"
#include "afu/text_import.h"
#include "afu/ui_text.h"

namespace fs = std::filesystem;
using namespace afu;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static void test_po() {
  PoFile po;
  PoEntry e;
  e.notes = {"A note"};
  e.places = {"w001c002.bst:3.4"};
  e.context = "object";
  e.id = "Say \"no\"\\\nend";
  e.text = "T\xc3\xbcr";
  po.entries = {e};
  const auto back = parse_po(write_po(po));
  CHECK(back && back->entries.size() == 1);
  if (back && back->entries.size() == 1) {
    const PoEntry& b = back->entries[0];
    CHECK(b.id == e.id && b.text == e.text && b.context == e.context && b.notes == e.notes && b.places == e.places && !b.fuzzy);
  }
  const auto two = parse_po("\xef\xbb\xbfmsgid \"\"\r\nmsgstr \"\"\r\n\"Language: de\\n\"\r\n\r\n#, fuzzy\r\nmsgid \"a\"\r\n\"b\"\r\nmsgstr \"c\"\r\nmsgid \"d\"\nmsgstr \"\"\n#~ msgid \"old\"\n");
  CHECK(two && two->header == "Language: de\n" && two->entries.size() == 2 && two->entries[0].id == "ab" && two->entries[0].fuzzy && !two->entries[1].fuzzy);
  std::string error;
  CHECK(!parse_po("msgid \"a\"\nmsgstr \"b\n", &error) && error.rfind("line 2", 0) == 0);
}

static void test_line() {
  std::string raw = "Good day.   ";
  raw += "@" + std::string(0xfd - raw.size() - 1, '1') + "@";
  CHECK(raw.size() == 0xfe && conversation_line(raw) == "Good day.");
  CHECK(conversation_line("Write to me@home") == "Write to me@home");
}

static GameText line(const char* text, const char* voice, const char* place, const char* check) {
  return {"dialogue.po", text, "", voice, place, check, ""};
}

static void test_import() {
  const std::string long_text(5000, 'x');
  const std::vector<GameText> en = {
      line("Hello.", "a.vac", "f:1", "1"), line("Hello.", "b.vac", "f:2", "2"), line("Hello.", "c.vac", "f:3", "3"),
      {"interface.po", "Door", "object", "", "f:4", "4", ""}, {"interface.po", "Data", "object", "", "f:5", "5", ""},
      line("Gone", "", "f:6", "6"), line("Odd", "", "f:7", "7"),
      {"actions.po", "Use {item} on {target}", "action", "", "f:8", "8", ""},
      {"interface.po", "One\rTwo", "computer", "", "f:9", "9", ""}, line("Long", "", "f:10", "10"),
      line("Bad\x7f", "", "f:11", "11"), line("Box", "", "f:12", "12")};
  const std::vector<GameText> de = {
      line("Box\xb0", "", "f:12", "12"), line("Schlecht", "", "f:11", "11"), line(long_text.c_str(), "", "f:10", "10"),
      {"interface.po", "Eins\rZw\x94lf", "computer", "", "f:9", "9", ""},
      {"actions.po", "{item} mit {target} \x94" "ffnen", "action", "", "f:8", "8", ""}, line("Ungew\x94hnlich", "", "f:7", "8"),
      {"interface.po", "Data", "object", "", "f:5", "5", ""}, {"interface.po", "T\x81r", "object", "", "f:4", "4", ""},
      line("Hal\x05lo.", "c.vac", "f:3", "3"), line("Servus.", "b.vac", "f:2", "2"), line("Hallo.", "a.vac", "f:1", "1")};
  ImportReport r;
  auto files = import_translation(en, de, "de", r);
  CHECK(r.places == 12 && r.translated == 7 && r.same == 1 && r.missing == 1 && r.unsure == 1 && r.ambiguous == 1 && r.unusable == 3);

  // an earlier pack's own translations stay only where the release has none
  PoFile before;
  auto add = [&](const char* id, const char* text) { PoEntry e; e.id = id; e.text = text; before.entries.push_back(e); };
  add("Gone", "Weg");
  add("Hello.", "Moin.");
  add("Extra", "Zusatz");
  add("Unfinished", "");
  CHECK(keep_translations(files["dialogue.po"], before) == 2);

  // as the game reads it
  const fs::path root = fs::temp_directory_path() / ("openafu-import-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(root / "de");
  for (const auto& [name, po] : files) std::ofstream(root / "de" / name, std::ios::binary) << write_po(po);
  auto& pack = language::pack;
  pack.load(root, "de", "original");
  CHECK(pack.rejected == 0);
  CHECK(pack.get("Hello.") == "Hallo." && pack.get("Hello.", "b.vac") == "Servus." && pack.get("Hello.", "a.vac") == "Hallo.");
  CHECK(pack.get("Door", "object") == "T\xfcr" && pack.get("Door") == "Door" && pack.get("Data", "object") == "Data");
  CHECK(pack.get("One\rTwo", "computer") == "Eins\rZw\xf6lf");
  CHECK(language::action("Use", "Key", "on", "Door") == "Key mit T\xfcr \xf6" "ffnen");
  CHECK(pack.get("Odd") == "Odd" && pack.get("Long") == "Long" && pack.get("Box") == "Box");
  CHECK(pack.get("Gone") == "Weg" && pack.get("Extra") == "Zusatz");
  pack = {};
  std::error_code ec;
  fs::remove_all(root, ec);

  ImportReport self;
  for (const auto& [name, po] : import_translation(en, en, "en", self))
    for (const auto& e : po.entries) CHECK(e.text.empty() && !e.fuzzy);
  CHECK(self.translated == 0 && self.unsure == 0 && self.missing == 0 && self.unusable == 0);
}

static void test_letters() {
  for (const int type : {0, 1}) {
    const int h = type ? 16 : 8, w = type ? 9 : 6;
    Font f;
    f.height = std::uint8_t(h);
    f.first = 32;
    f.last = 122;
    f.type = std::uint8_t(type);
    f.data_width = std::uint8_t(type ? w : 0);
    for (int c = 32; c <= 122; ++c) {
      FontGlyph g{std::uint8_t(w), {}};
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
          const bool ink = c != 32 && x > 0 && x < w - 1 && ((y >= (c < 97 ? 0 : h / 3) && y < h * 3 / 4) || (c == 'i' && y == 0));
          g.pixels.push_back(std::uint8_t(type ? (ink ? 0xad : 0x80) : ink));
        }
      f.glyphs.push_back(std::move(g));
    }
    const Font before = f;
    add_accented_letters(f);
    CHECK(f.last == 0xff && f.glyphs.size() == 0xff - 32 + 1);
    for (int c = 32; c <= 122; ++c) CHECK(f.glyph(std::uint8_t(c))->pixels == before.glyph(std::uint8_t(c))->pixels);
    for (int c = 0xc0; c <= 0xff; ++c)
      if (c != 0xf7) CHECK(f.glyph(std::uint8_t(c))->width > 0 && f.glyph(std::uint8_t(c))->pixels.size() == std::size_t(f.glyph(std::uint8_t(c))->width) * h);
    CHECK(f.glyph(0xe9)->pixels != f.glyph('e')->pixels && f.glyph(0xe9)->pixels != f.glyph(0xe8)->pixels);
    CHECK(f.glyph(0xa0)->width == w);
    const Font once = f;
    add_accented_letters(f);  // nothing left to add
    for (std::size_t k = 0; k < f.glyphs.size(); ++k) CHECK(f.glyphs[k].pixels == once.glyphs[k].pixels);
  }
}

static void test_install() {
  const fs::path root = fs::temp_directory_path() / ("openafu-install-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  const fs::path languages = root / "languages";
  fs::create_directories(languages / "de-sample");
  fs::create_directories(root / "new" / "nl" / "voices");
  std::ofstream(languages / "de-sample" / "actions.po") << "msgid \"Look at {item}\"\nmsgstr \"{item} ansehen\"\n";
  std::ofstream(root / "new" / "nl" / "dialogue.po") << "msgid \"Hello.\"\nmsgstr \"Hallo.\"\n";
  std::ofstream(root / "new" / "nl" / "voices" / "a.wav") << "x";
  std::ofstream(root / "new" / "nl" / "voices" / "tool.exe") << "x";

  CHECK(language::is_pack(root / "new" / "nl") && !language::is_pack(root / "new"));
  const auto one = language::install_pack(root / "new" / "nl", languages);
  CHECK(one.id == "nl" && one.text && one.voices && fs::exists(languages / "nl" / "voices" / "a.wav") && !fs::exists(languages / "nl" / "voices" / "tool.exe"));
  CHECK(language::install_pack(root / "new" / "nl", languages).id == "nl-2");  // the first stays as it is
  CHECK(language::install_pack(languages / "nl", languages).id.empty());       // there already
  CHECK(language::install_pack(root / "new", languages).id.empty());

  std::vector<GameText> en, de;
  for (int k = 0; k < 20; ++k) {
    const std::string place = "f:" + std::to_string(k), n = std::to_string(k);
    en.push_back(line(("You have the key and this is door " + n).c_str(), "", place.c_str(), "1"));
    de.push_back(line(("Sie sind der und ich, das ist nicht T\x81r " + n).c_str(), "", place.c_str(), "1"));
  }
  CHECK(language::guess_language(en) == "en" && language::guess_language(de) == "de" && language::guess_language({}).empty());
  const auto made = language::install_translation(en, de, languages);
  CHECK(made.id == "de" && made.text && !made.voices);
  language::Pack pack;
  pack.load(languages, "de", "original");
  CHECK(pack.get("You have the key and this is door 3") == "Sie sind der und ich, das ist nicht T\xfcr 3" && pack.get("Look at {item}") == "{item} ansehen");
  CHECK(language::install_translation(en, de, languages).id == "de-2");
  CHECK(language::install_translation(en, en, languages).id.empty() && language::install_translation(de, en, languages).id.empty());
  std::vector<GameText> elsewhere = de;
  for (auto& t : elsewhere) t.place += "x";
  CHECK(language::install_translation(en, elsewhere, languages).id.empty() && !fs::exists(languages / "de-3"));
  std::error_code ec;
  fs::remove_all(root, ec);
}

static void test_consoles() {
  const std::string file = "# Rec X\r\n   0  10  20 120 8  6     @ONE@\r\n#\r\n 1 1 2 3 4 7\r\n@\r\nTwo\r\nThree@\r\nnonsense @skipped@\r\n\x1a\r\n 2 1 1 1 1 1 @after the end@";
  const auto t = away::parse_screen_texts({file.begin(), file.end()});
  CHECK(t.size() == 2);
  if (t.size() != 2) return;
  CHECK(t[0].record == 0 && t[0].x == 10 && t[0].y == 20 && t[0].w == 120 && t[0].h == 8 && t[0].font == 6 && t[0].text == "ONE");
  CHECK(t[1].record == 1 && t[1].font == 7 && t[1].text == "\nTwo\nThree");
}

static void test_pairing() {
  // equal texts hold the others in place; where the numbers differ nothing is guessed
  const auto p = pair_texts({"a.c", "Yes", "No", "b.c", "One", "Two", "c.c", "End"}, {"a.c", "Ja", "Nein", "b.c", "Eins", "c.c", "Ende"});
  CHECK((p == std::vector<int>{0, 1, 2, 3, -1, -1, 5, 6}));
  CHECK(pair_texts({}, {"x"}).empty());
  const auto none = pair_program_texts({1, 2, 3}, {});
  CHECK(none.original.empty() && none.translated.empty());
}

static void test_charts() {
  auto& pack = language::pack;
  pack = {};
  const std::string star = "This is a class G2 star with an absolute magnitude of 4.5.  It possesses 3 planets, 2 of which are known to be inhabited.  Outpost 9 orbits this system.  ";
  CHECK(language::chart(star) == star);
  auto add = [&](const char* id, const char* text) { pack.messages[std::string("chart\x04") + id] = text; };
  add("This is a class {class} star with an absolute magnitude of {magnitude}.", "Stern {class}, Helligkeit {magnitude}.");
  add("It possesses {count} planets, {inhabited} of which are known to be inhabited.", "{inhabited} von {count} Planeten sind bewohnt.");
  add("Outpost 9", "Posten 9");
  CHECK(language::chart(star) == "Stern G2, Helligkeit 4.5.  2 von 3 Planeten sind bewohnt.  Posten 9 orbits this system.  ");
  CHECK(language::chart("This is a class M1 star with an absolute magnitude of -1.2.  ") == "Stern M1, Helligkeit -1.2.  ");
  CHECK(language::chart("Outpost 9") == "Posten 9" && language::chart("Outpost 91") == "Outpost 91");
  add("Known zone of influence: {count} light-year", "Zone: {count} Lichtjahr");
  add("Known zone of influence: {count} light-years", "Zone: Lichtjahre");  // lacks its placeholder: not used
  CHECK(language::chart("Known zone of influence: 1 light-year") == "Zone: 1 Lichtjahr");
  CHECK(language::chart("Known zone of influence: 5 light-years") == "Known zone of influence: 5 light-years");
  add("{place}: Extreme Radiation & Subspace Distortion danger -- avoid !", "Gefahr bei {place}!");
  CHECK(language::chart("Outpost 9: Extreme Radiation & Subspace Distortion danger -- avoid !  Known zone of influence: 1 light-year") == "Gefahr bei Posten 9!  Zone: 1 Lichtjahr");
  pack = {};
  // German puts the verb last
  const std::vector<GameText> en = {{"actions.po", "open {item} with {target}", "action", "", "1", "", ""}, {"actions.po", "take {item}", "action", "", "2", "", ""}};
  const std::vector<GameText> de = {{"actions.po", "\x94" "ffnen {item} mit {target}", "action", "", "1", "", ""}, {"actions.po", "nehmen {item}", "action", "", "2", "", ""}};
  ImportReport r;
  auto files = import_translation(en, de, "de", r);
  const auto& e = files["actions.po"].entries;
  CHECK(e.size() == 2 && e[0].text == "{item} mit {target} \xc3\xb6" "ffnen" && e[1].text == "{item} nehmen");
  ImportReport other;
  files = import_translation(en, de, "nl", other);
  CHECK(files["actions.po"].entries[1].text == "nehmen {item}");
}

static void test_subtitles() {
  const auto sub = parse_sub("//film\r\n\r\n#Time 4        \r\nOne\r\n// who\r\nTwo \r\n#time 7\r\n\r\n#Time 9\r\nThree\r\n#Time 9.5\r\nFour\r\n");
  CHECK(sub.size() == 3);
  if (sub.size() != 3) return;
  CHECK(sub[0].from == 4000 && sub[0].to == 7000 && sub[0].text == "One\nTwo" && sub[1].to == 9500 && sub[2].from == 9500 && sub[2].to == 14500);
  const auto back = parse_srt(write_srt(sub));
  CHECK(back.size() == 3);
  for (std::size_t k = 0; k < back.size() && k < 3; ++k) CHECK(back[k].from == sub[k].from && back[k].to == sub[k].to && back[k].text == sub[k].text);
  CHECK(subtitle_at(back, 3999) == -1 && subtitle_at(back, 4000) == 0 && subtitle_at(back, 7000) == -1 && subtitle_at(back, 9499) == 1 && subtitle_at(back, 9500) == 2);
  const auto odd = parse_srt("\xef\xbb\xbf" "2\r\n00:01:00.500 --> 00:01:02.000\r\n1984\r\n\r\n1\r\n00:00:01,000 --> 00:00:02,000\r\nfirst\r\n\r\nx\r\n00:00:05,000 --> 00:00:04,000\r\nbackwards\r\n");
  CHECK(odd.size() == 2 && odd[0].text == "first" && odd[1].text == "1984" && odd[1].from == 60500);
  CHECK(parse_srt("").empty() && parse_sub("text without a time").empty());
}

static std::vector<std::uint8_t> sprite_file(std::uint32_t time, std::uint32_t width, std::uint8_t colour) {
  std::vector<std::uint8_t> f;
  auto word = [&](std::uint32_t v) { for (int k = 0; k < 4; ++k) f.push_back(std::uint8_t(v >> 8 * k)); };
  auto name = [&](const char* n) { for (int k = 3; k >= 0; --k) f.push_back(std::uint8_t(n[k])); };
  name("SPRT"); word(0); word(0x100);
  name("TIME"); word(12); word(time);
  name("COMP"); word(20 + width * 2); word(width); word(2); word(4u << 16 | 13);
  f.insert(f.end(), width * 2, colour);
  name("EXIT"); word(8);
  for (int k = 0; k < 4; ++k) f[4 + std::size_t(k)] = std::uint8_t(f.size() >> 8 * k);
  return f;
}

static void test_assets() {
  // a frame in the original's size that sits two rows lower in the other's
  IndexedBitmap a{8, 6, std::vector<std::uint8_t>(48, 1)}, b{8, 8, std::vector<std::uint8_t>(64, 9)};
  for (std::uint32_t x = 0; x < 8; ++x) {
    a.pixels[x] = a.pixels[40 + x] = 5;
    b.pixels[16 + x] = b.pixels[56 + x] = 5;
    for (std::uint32_t y = 3; y < 7; ++y) b.pixels[y * 8 + x] = 1;
  }
  b.pixels[4 * 8 + 3] = 7;  // the lettering
  const auto fitted = fit_picture(a, b);
  CHECK(fitted && fitted->width == 8 && fitted->height == 6 && fitted->pixels[2 * 8 + 3] == 7);
  if (fitted) { auto rest = fitted->pixels; rest[2 * 8 + 3] = 1; CHECK(rest == a.pixels); }
  const IndexedBitmap narrow{6, 6, std::vector<std::uint8_t>(36, 1)}, tiny{2, 2, {1, 1, 1, 1}};
  CHECK(fit_picture(a, narrow) && fit_picture(a, narrow)->pixels.size() == 48 && !fit_picture(tiny, a));
  const auto mrg = write_mrg({a, tiny});
  const auto read = parse_mrg(mrg);
  CHECK(read && read->size() == 2 && (*read)[0].pixels == a.pixels && (*read)[1].width == 2);

  CHECK(same_sprite_layout(sprite_file(3, 4, 1), sprite_file(3, 4, 2)));
  CHECK(!same_sprite_layout(sprite_file(3, 4, 1), sprite_file(4, 4, 1)) && !same_sprite_layout(sprite_file(3, 4, 1), sprite_file(3, 5, 1)));
  const std::vector<std::uint8_t> junk{1, 2, 3};
  CHECK(!same_sprite_layout(junk, junk));

  using Files = std::map<std::string, std::vector<std::uint8_t>>;
  auto bytes = [](const std::string& s) { return std::vector<std::uint8_t>(s.begin(), s.end()); };
  const Files en = {{"a.mrg", write_mrg({a, tiny})}, {"b.spr", sprite_file(1, 4, 1)}, {"c.spr", sprite_file(1, 4, 1)}, {"d.pic", bytes("same")},
                    {"f.pic", bytes("size")}, {"g.bst", bytes("text")}};
  const Files de = {{"a.mrg", write_mrg({b, a})}, {"b.spr", sprite_file(1, 4, 2)}, {"c.spr", sprite_file(2, 4, 2)}, {"d.pic", bytes("same")},
                    {"f.pic", bytes("sizes")}, {"g.bst", bytes("Text")}, {"h.pic", bytes("new")},
                    {"FILM.SUB", bytes("#Time 1\r\nT\x81r\r\n")}};
  auto names = [](const Files& f) { std::vector<std::string> n; for (const auto& [k, v] : f) n.push_back(k); return n; };
  auto reader = [](const Files& f) {
    return [&f](const std::string& n) -> std::optional<std::vector<std::uint8_t>> {
      for (const auto& [k, v] : f) if (k == n || (k == "FILM.SUB" && n == "film.sub")) return v;
      return std::nullopt;
    };
  };
  const auto made = import_assets(names(en), reader(en), names(de), reader(de));
  CHECK(made.pictures == 2 && made.films == 1 && made.files.size() == 3);
  if (made.files.size() != 3) return;
  CHECK(made.files[0].path == "graphics/a.mrg" && made.files[1].path == "graphics/b.spr" && made.files[2].path == "films/film.srt");

  // the computer's buttons, from the panel
  std::vector<IndexedBitmap> buttons(14, IndexedBitmap{121, 43, std::vector<std::uint8_t>(121 * 43, 1)});
  std::vector<std::uint8_t> panel(384 + 640 * 480, 1);
  const Files here = {{"compupnl.ast", panel}, {"compute1.pic", write_mrg(buttons)}};
  panel[384 + (402 + 20) * 640 + 490 + 50] = 7;
  const Files other = {{"compupnl.ast", panel}, {"compute1.pic", write_mrg(buttons)}};
  const auto computer = import_assets(names(here), reader(here), names(other), reader(other));
  CHECK(computer.pictures == 2 && computer.files.size() == 2 && computer.files[1].path == "graphics/compute1.pic");
  if (const auto p = computer.files.size() == 2 ? parse_mrg(computer.files[1].bytes) : std::nullopt; p && p->size() == 14)
    CHECK((*p)[8].pixels[20 * 121 + 50] == 7 && (*p)[9].pixels[20 * 121 + 49] == 7 && (*p)[6].pixels == buttons[6].pixels);

  // in a pack, as the game reads them
  const fs::path root = fs::temp_directory_path() / ("openafu-assets-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(root / "game");
  std::ofstream(root / "game" / "c.spr", std::ios::binary) << "x";
  CHECK(write_assets(root / "de", made.files) && language::is_pack(root / "de"));
  auto& pack = language::pack;
  pack.load(root, "de", "original");
  CHECK(!pack.resource("A.MRG").empty() && !pack.resource("b.spr").empty() && pack.resource("c.spr").empty());
  const auto lines = pack.subtitles("FILM.FVF");
  CHECK(lines.size() == 1 && lines[0].text == "T\xfcr" && pack.subtitles("other.fvf").empty() && pack.subtitles("../film.fvf").empty());
  pack = {};
  std::error_code ec;
  fs::remove_all(root, ec);
}

// A pack from a release lacks what only OpenAFU has: that comes from OpenAFU, unless the pack has its own.
static void test_own_texts() {
  const fs::path root = fs::temp_directory_path() / ("openafu-own-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  for (const char* id : {"a", "b", "c"}) fs::create_directories(root / id);
  const std::string text = "msgid \"x\"\nmsgstr \"y\"\n";
  std::ofstream(root / "a" / "interface.po") << "msgid \"\"\nmsgstr \"\"\n\"MIME-Version: 1.0\\n\"\n\"Language: de\\n\"\n\n" << text;
  std::ofstream(root / "b" / "interface.po") << "msgid \"\"\nmsgstr \"Language: de_DE\\n\"\n\nmsgid \"Look\"\nmsgstr \"Schau\"\n";
  std::ofstream(root / "c" / "interface.po") << "msgid \"\"\nmsgstr \"Language: fr\\n\"\n\n" << text;
  language::Pack pack;
  pack.load(root, "a", "original");
  CHECK(pack.language == "de" && pack.messages.size() == 1 && pack.get("Look", "panel") == "Anschauen" && pack.get("Look") == "Look");
  CHECK(pack.get("Put back {item}", "action") == "{item} zur\xfc" "cklegen" && pack.get("x") == "y");
  pack.load(root, "b", "original");
  CHECK(pack.get("Look", "panel") == "Schau" && pack.get("Use", "panel") == "Verwenden");
  pack.load(root, "c", "original");
  CHECK(pack.language == "fr" && pack.get("Look", "panel") == "Look");
  pack.load(root, "original", "original");
  CHECK(pack.get("Look", "panel") == "Look");
  std::error_code ec;
  fs::remove_all(root, ec);
}

static int count(const std::string& s, const char* what) {
  int n = 0;
  for (auto at = s.find(what); at != s.npos; at = s.find(what, at + 1)) ++n;
  return n;
}

// OpenAFU's own screens: the launcher, combat's F1 menu and Tactical.
static void test_screens() {
  using language::ui;
  auto& pack = language::pack;
  pack = {};
  CHECK(ui("EXIT") == "EXIT" && ui("a {x} b", {{"{x}", "{y}"}, {"{y}", "2"}}) == "a 2 b");
  CHECK(language::ui_counted("12 translations are ready.") == "12 translations are ready." && language::ui_source("folder x + y") == "folder x + y");
  const fs::path root = fs::temp_directory_path() / ("openafu-screens-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(root / "de");
  std::ofstream(root / "de" / "interface.po") << "msgid \"\"\nmsgstr \"Language: de\\n\"\n\nmsgid \"BACK\"\nmsgstr \"Rücken\"\n\nmsgctxt \"launcher\"\nmsgid \"EXIT\"\nmsgstr \"RAUS\"\n";
  language::Pack chosen;
  chosen.load(root, "de", "original");
  CHECK(ui("BACK") == "BACK");
  language::ui_pack(&chosen);  // as the launcher does; the game's own pack stays empty
  CHECK(ui("EXIT") == "RAUS" && ui("BACK") == "ZUR\xc3\x9c" "CK" && ui("not a text") == "not a text");
  CHECK(language::ui_counted("1200 translations, 16 picture files are ready.") == "1200 \xc3\x9c" "bersetzungen und 16 Bilddateien sind bereit.");
  CHECK(language::ui_source("folder C:\\Game + CD image a.iso") == "Ordner C:\\Game + CD-Abbild a.iso");
  CHECK(language::ui_source("a.cue: not a readable CD image") == "a.cue: kein lesbares CD-Abbild");
  language::ui_pack(nullptr);
  CHECK(ui("BACK") == "BACK");
  CHECK(language::upper_utf8("a\xc3\xbc\xc3\x9f\xc3\xb7z") == "A\xc3\x9c\xc3\x9f\xc3\xb7Z" && language::game_letters("a\xc3\xbc") == "a\xfc");
  std::string cut = "a\xc3\xbc";
  language::chop_utf8(cut);
  CHECK(cut == "a");

  // every placeholder of OpenAFU's own texts is in the German too
  for (const auto& [context, text] : language::own_text_list()) {
    const auto it = chosen.own.find(context.empty() ? text : context + '\004' + text);
    CHECK(it != chosen.own.end() && !it->second.empty());
    if (it == chosen.own.end()) continue;
    for (std::size_t at = text.find('{'); at != text.npos; at = text.find('{', at + 1)) {
      const std::string name = text.substr(at, text.find('}', at) + 1 - at);
      if (count(it->second, name.c_str()) != count(text, name.c_str())) { std::printf("FAIL placeholder %s in: %s\n", name.c_str(), text.c_str()); ++failures; }
    }
  }

  CHECK(language::tactical("Weapons nominal") == "Weapons nominal");
  pack.load(root, "de", "original");
  CHECK(language::tactical("Weapons nominal") == "Waffen normal" && language::tactical("not a text") == "not a text");
  pack = {};
  std::error_code ec;
  fs::remove_all(root, ec);
}

int main() {
  test_own_texts();
  test_screens();
  test_subtitles();
  test_assets();
  test_consoles();
  test_pairing();
  test_charts();
  test_letters();
  test_install();
  test_po();
  test_line();
  test_import();
  std::printf("%d failures\n", failures);
  return failures ? 1 : 0;
}
