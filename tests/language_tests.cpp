// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/language.h"
#include "afu/away/script_host.h"
#include "afu/away/speech.h"
#include <chrono>
#include <fstream>
#include <iostream>

#define CHECK(x) do { if (!(x)) { std::cerr << "Failed at " << __LINE__ << ": " #x "\n"; return 1; } } while (0)
int main() {
  using namespace afu;
  namespace fs = std::filesystem;
  auto& pack = language::pack;
  auto root = fs::temp_directory_path() / ("afu-language-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(root/"de"/"graphics");
  fs::create_directories(root/"dub"/"voices");
  std::ofstream(root/"de"/"dialogue.po") << R"po(msgid ""
msgstr ""
"Content-Type: text/plain; charset=UTF-8\n"

msgid "Hello"
msgstr "Hallo"

msgctxt "test.vac"
msgid "Hello"
msgstr ""
"Guten "
"Tag"

#, fuzzy
msgid "Stale"
msgstr "Alt"

msgid "Broken"
msgstr "\x00"

msgid "Bye"
msgstr "Auf \"Wiedersehen\""
)po";
  std::ofstream(root/"de"/"actions.po") << "msgid \"Use {item} on {target}\"\nmsgstr \"{target}: {item} benutzen\"\n\n"
      "msgid \"Look at {item}\"\nmsgstr \"oops\"\n\nmsgid \"Door\"\nmsgstr \"T\xc3\xbcr\"\n";
  std::ofstream(root/"de"/"graphics"/"foo.img") << "new";
  std::ofstream(root/"de"/"graphics"/"foo.bst") << "bad";
  std::ofstream(root/"dub"/"voices"/"test.vac") << "dub";
  std::ofstream(root/"foo.img") << "old";
  std::ofstream(root/"foo.bst") << "script";
  pack.load(root, "../de", "");
  CHECK(pack.text_dir.empty() && pack.get("Hello") == "Hello");
  CHECK(language::action("Use","A","on","B") == "Use A on B");
  pack.load(root,"de","original");
  CHECK(pack.resource("test.vac").empty());
  CHECK(pack.get("Stale") == "Stale" && pack.get("Broken") == "Broken");
  CHECK(pack.get("Bye") == "Auf \"Wiedersehen\"");
  CHECK(language::action("Use","Key","on","Door") == "T\xfcr: Key benutzen");
  CHECK(language::action("Look at","Key") == "Look at Key");
  CHECK(pack.resource("../foo.img").empty());
  auto data = away::find_game_file({root},"FOO.IMG");
  CHECK(data && std::string(data->begin(),data->end()) == "new");
  data = away::find_game_file({root},"foo.bst");
  CHECK(data && std::string(data->begin(),data->end()) == "script");
  pack.load(root,"de","dub");
  data = away::find_game_file({root},"TEST.VAC");
  CHECK(data && std::string(data->begin(),data->end()) == "dub");
  away::ScriptRunner runner;
  int selected = -1;
  runner.post([&] {
    away::Speech s;
    s.text = "Hello";
    s.voice_file = "test.vac";
    runner.say(s);
    selected = runner.choose({"Hello", "Unchanged"});
  });
  runner.frame();
  CHECK(runner.line() && runner.line()->text == "Guten Tag" && runner.line()->voice_file == "test.vac");
  CHECK(runner.said.front().text == "Hello");
  runner.answer(0);
  runner.frame();
  CHECK(runner.menu() && runner.menu()->at(0) == "Hallo" && runner.menu()->at(1) == "Unchanged");
  runner.answer(1);
  runner.frame();
  CHECK(selected == 1);
  std::vector<std::uint8_t> bytes{1,8,32,122,9,0,0,0,0};
  for (int c = 32; c <= 122; ++c) bytes.insert(bytes.end(), {6,0,0,0x78,0x44,0x44,0x44,0x78,0});
  auto f = language::font(bytes);
  CHECK(f && away::text_width(*f, "\xc4\xd6\xdc\xe4\xf6\xfc\xdf") == 42);
  std::vector<std::uint8_t> colour{1,8,32,122,65,0,0,1,8};
  for (int c = 32; c <= 122; ++c) {
    colour.push_back(8);
    colour.insert(colour.end(), 24, 128);
    colour.insert(colour.end(), 40, 173);
  }
  auto coloured = language::font(colour);
  CHECK(coloured && coloured->glyph(228) && coloured->glyph(228)->pixels[1] == 173);
  CHECK(coloured->glyph(228)->pixels[3] == 128 && coloured->glyph(228)->pixels[4] == 173);
  pack.load(root,"original","original");
  CHECK(!language::font(bytes)->glyph(228));
  fs::remove_all(root);
  return 0;
}
