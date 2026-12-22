// SPDX-License-Identifier: GPL-3.0-or-later
// Language packs from a translated release. All texts here are made up; no game files are needed.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "afu/font_letters.h"
#include "afu/language.h"
#include "afu/language_install.h"
#include "afu/po.h"
#include "afu/text_import.h"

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

int main() {
  test_letters();
  test_install();
  test_po();
  test_line();
  test_import();
  std::printf("%d failures\n", failures);
  return failures ? 1 : 0;
}
