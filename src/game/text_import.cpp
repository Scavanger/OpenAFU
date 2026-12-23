// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/text_import.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>

#include "afu/astro/universe.h"
#include "afu/away/screen_text.h"
#include "afu/away/script_host.h"
#include "afu/bridge/computer.h"
#include "afu/conversation.h"
#include "afu/maps.h"
#include "afu/records.h"
#include "afu/script/layout.h"

namespace afu {
namespace {

using away::voice_file_name;
using script::rd_i16;
using script::rd_i32;

std::string cstr(const RecordImage& m, std::size_t at, std::size_t room) {
  std::string s;
  for (std::size_t k = 0; k < room && at + k < m.size() && m[at + k]; ++k) s += char(m[at + k]);
  return s;
}

bool has_letters(const std::string& s) {
  return std::any_of(s.begin(), s.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c & 0x80); });
}

std::string lower(std::string s) {
  for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32);
  return s;
}

struct Collector {
  std::vector<GameText> out;
  std::map<std::int32_t, std::string> names;

  std::string name_of(std::int32_t id) const {
    const auto it = names.find(id);
    return it == names.end() ? std::string() : cp437_to_utf8(it->second);
  }
  void add(std::string text, std::string context, std::string voice, std::string place, std::string check, std::string note) {
    if (has_letters(text)) out.push_back({context == "object" || context == "computer" || context == "console" || context == "chart" || context == "film" || context == "tactical" ? "interface.po" : context == "action" ? "actions.po" : "dialogue.po",
                                      std::move(text), std::move(context), std::move(voice), std::move(place), std::move(check), std::move(note)});
  }

  void results(const std::vector<Result>& list, const std::string& place) {
    for (std::size_t k = 0; k < list.size(); ++k) {
      const Result& r = list[k];
      const RecordImage& m = r.image;
      const std::string at = place + ".r" + std::to_string(k);
      if (r.type == std::uint16_t(RecordType::Alter) && m.size() >= 0xc4) {
        const std::string check = std::to_string(rd_i32(m, 0x14));
        add(cstr(m, 0x38, 0x14), "object", {}, at + ".name", check, "New name of an object.");
        const std::string text = cstr(m, 0x4c, 100);
        if (text.size() > 1 && text[0] == '1' && !std::strchr("@~^!|", text[1])) {  // spoken (alter.cpp)
          const std::int32_t who = rd_i32(m, 0x14);
          add(text.substr(1), {}, voice_file_name('t', who, rd_i32(m, 0xbc), rd_i16(m, 0xc0), rd_i32(m, 0xb8)), at + ".say", check, name_of(who));
        } else {
          talk_text(text, at + ".text", check);
        }
      } else if (r.type == std::uint16_t(RecordType::Choice) && m.size() >= 0xa0) {
        add(cstr(m, 0x18, 100), {}, {}, at + ".ask", {}, "Question with two answers.");
        add(cstr(m, 0x7c, 0x10), {}, {}, at + ".a", {}, "Answer.");
        add(cstr(m, 0x8c, 0x10), {}, {}, at + ".b", {}, "Answer.");
        results(r.choice_a, at + ".a");
        results(r.choice_b, at + ".b");
      }
    }
  }
  void blocks(const std::vector<ResultBlock>& list, const std::string& place) {
    for (std::size_t k = 0; k < list.size(); ++k) results(list[k].results, place + "." + std::to_string(k));
  }
  // What an object says when talked to; most name a conversation or a crew member's advice instead.
  void talk_text(const std::string& text, const std::string& place, const std::string& check) {
    if (!text.empty() && !std::strchr("@~^!|1", text[0])) add(text, {}, {}, place, check, "Said when talked to.");
  }

  void object(const std::string& file, const ObjectFile& o) {
    const std::string id = std::to_string(rd_i32(o.header, 0));
    const std::string name = cstr(o.header, 0x48, 0x14);
    if (name.empty() || name[0] != '[') add(name, "object", {}, file + ":name", id, "Name of an object or a person.");
    talk_text(cstr(o.header, 0x5c, 0x62), file + ":talk", id);
    if (o.header[0xbe] == '-') {  // "-verb-preposition-" (0x378c4)
      std::size_t end = 0xbd;
      while (end > 0x5c && o.header[end] != '-') --end;
      std::size_t start = end - 1;
      while (start > 0x5c && o.header[start] != '-') --start;
      const std::string verb(o.header.begin() + std::ptrdiff_t(start + 1), o.header.begin() + std::ptrdiff_t(end));
      const std::string prep(o.header.begin() + std::ptrdiff_t(end + 1), o.header.begin() + 0xbe);
      add(verb + " {item}", "action", {}, file + ":use", id, "Status line. {item}: " + cp437_to_utf8(name));
      if (!prep.empty()) add(verb + " {item} " + prep + " {target}", "action", {}, file + ":use-on", id, "Status line. {item}: " + cp437_to_utf8(name));
    }
    for (std::size_t k = 0; k < o.descriptions.size(); ++k) {
      const RecordImage& m = o.descriptions[k].image;
      std::string who, voice, check;
      int speakers = 0;
      for (std::size_t s = 0; s < 0xf; ++s) {
        check += std::to_string(m[s]) + ",";
        if (m[s] >= 0xf) continue;
        ++speakers;
        who += (who.empty() ? "" : ", ") + name_of(m[s]);
        voice = voice_file_name('l', m[s], rd_i32(m, 0xac), rd_i16(m, 0xb0), rd_i32(m, 0xa8));
      }
      check += std::to_string(rd_i32(m, 0xac)) + "," + std::to_string(rd_i16(m, 0xb0)) + "," + std::to_string(rd_i32(m, 0xa8));
      add(cstr(m, 0xf, 0x96), {}, speakers == 1 ? voice : std::string(), file + ":look." + std::to_string(k), check,
          (who.empty() ? std::string() : who + " ") + "looking at " + cp437_to_utf8(name));
    }
    static const char* kLists[4] = {"use", "get", "look", "timer"};
    for (std::size_t k = 0; k < 4; ++k) blocks(o.lists[k], file + ":" + kLists[k]);
  }

  void library(const bridge::Library& lib) {
    for (std::size_t k = 0; k < lib.nodes.size(); ++k) {
      const auto& n = lib.nodes[k];
      const std::string at = "computer.db:" + std::to_string(k);
      const std::string check = std::to_string(n.flags) + "," + std::to_string(n.children_count) + "," + n.place;
      add(n.name, "computer", {}, at + ".name", check, "Library computer: topic.");
      add(n.heading, "computer", {}, at + ".heading", check, "Library computer: heading.");
      add(n.text, "computer", {}, at + ".text", check, "Library computer: entry.");
    }
  }

  void console(const std::string& file, const std::vector<away::ScreenText>& texts) {
    for (std::size_t k = 0; k < texts.size(); ++k) {
      const away::ScreenText& t = texts[k];
      add(t.text, "console", {}, file + ":" + std::to_string(k), std::to_string(t.record) + "," + std::to_string(t.font),
          "On a console, " + std::to_string(t.w) + " x " + std::to_string(t.h) + " pixels, 16 a line.");
    }
  }

  // The names of what is on the star charts. Star systems and sectors have proper names, which no release translates.
  void charts(const astro::Universe& u) {
    for (std::size_t s = 0; s < u.sectors.size(); ++s) {
      const std::string at = "astro.db:" + std::to_string(s);
      const astro::Sector& sector = u.sectors[s];
      add(sector.text, "chart", {}, at + ".text", {}, "Star charts: about a sector.");
      for (std::size_t k = 0; k < sector.things.size(); ++k)
        add(sector.things[k].name, "chart", {}, at + ".thing" + std::to_string(k), std::to_string(sector.things[k].kind), "Star charts: name.");
      for (std::size_t k = 0; k < sector.systems.size(); ++k)  // "3 text": of planet 3 (planet_text)
        if (const std::string& text = sector.systems[k].text[2]; text.size() > 2)
          add(text.substr(2), "chart", {}, at + ".system" + std::to_string(k), text.substr(0, 1), "Star charts: about a planet or a station.");
    }
    for (const auto* list : {&u.places_a, &u.places_b})
      for (std::size_t k = 0; k < list->size(); ++k)
        add((*list)[k].name, "chart", {}, std::string("astro.db:") + (list == &u.places_a ? "a" : "b") + std::to_string(k), std::to_string((*list)[k].kind),
            "Star charts: name.");
  }

  // The tactics scripts of the battle (tactics.cpp): records of a kind, a command and a size. Some print into the
  // ship's log, some are headings or entries of the maneuver menu.
  void tactics(const std::string& file, const std::vector<std::uint8_t>& b) {
    static constexpr char kHead[] = "TACTICS";
    if (b.size() < 0x6b || !std::equal(kHead, kHead + 7, b.begin())) return;
    for (std::size_t at = 0x6b, n = 0; at + 12 <= b.size(); ++n) {
      const std::size_t kind = std::uint32_t(rd_i32(b, at)), command = std::uint32_t(rd_i32(b, at + 4)), size = std::uint32_t(rd_i32(b, at + 8));
      if (size > b.size() - at - 12) return;
      const bool log = kind == 1 && command == 0x25 && size > 4, menu = ((kind == 1 && command == 0x28) || (kind == 2 && command == 1)) && size > 0x10;
      if (log || menu) {
        const std::size_t text = log ? 4 : 0x10;
        add(cstr(b, at + 12 + text, size - text), "tactical", {}, file + ":" + std::to_string(n), {}, log ? "Tactical: in the ship's log." : "Tactical: the maneuver menu.");
      }
      at += 12 + size;
    }
  }

  void conversation(const std::string& file, const Conversation& c) {
    for (std::size_t s = 0; s < c.situations.size(); ++s) {
      const auto& list = c.situations[s].responses;  // newest first
      for (auto r = list.rbegin(); r != list.rend(); ++r) {
        const std::string at = file + ":" + std::to_string(s) + "." + std::to_string(r->id);
        const std::string check = std::to_string(r->f08) + "," + std::to_string(r->f0c) + "," + std::to_string(r->f10) + "," + std::to_string(r->who_can_say) +
                                  "," + std::to_string(r->f18) + "," + std::to_string(r->f1c) + "," + std::to_string(r->f34) + "," + std::to_string(r->f38);
        std::string who;
        int one = -1, speakers = 0;
        if (r->who_can_say == 0xffffffffu) who = "anyone";
        else
          for (int k = 0; k < 16; ++k)
            if (r->who_can_say >> k & 1) { one = k; ++speakers; who += (who.empty() ? "" : ", ") + name_of(k); }
        const bool numbers = r->f0c < 0xfb || r->f0c > 0xfd;  // else voice codes in the text, or none (step.cpp)
        add(conversation_line(r->text), {}, speakers == 1 && numbers ? voice_file_name(0, one, r->f0c, std::int16_t(r->f10), r->f08) : std::string(),
            at, check, who);
        std::int32_t id = r->f34;
        if (id > 0x1f && id < 0x31) id -= 0x20;
        else if (id >= 0x30 && id <= 0x40) id -= 0x30;
        for (std::size_t k = 0; k < r->texts.size(); ++k) {
          const ConvText& t = r->texts[k];
          std::string text = t.text.substr(0, t.text.find('\0'));
          std::string reply = std::to_string(t.f04) + "," + std::to_string(t.f08) + "," + std::to_string(t.f0c);
          const bool goes_on = k == 0 && r->texts.size() > 1 && text.size() >= 0xfd && text[0xfd < text.size() ? 0xfd : 0] == '>';
          if (goes_on) {  // two texts, shown as one
            text.pop_back();
            text += r->texts[1].text.substr(0, r->texts[1].text.find('\0'));
          }
          add(text, {}, voice_file_name(0, id, t.f08, t.f0c, t.f04), at + ".reply" + std::to_string(k), reply, name_of(id));
          if (goes_on) ++k;
        }
        blocks(r->results, at);
      }
    }
  }
};

struct Group {  // every place of one text
  const GameText* first = nullptr;
  std::vector<const GameText*> all;
};

std::vector<Group> group(const std::vector<GameText>& texts) {
  std::vector<Group> out;
  std::unordered_map<std::string, std::size_t> at;
  for (const GameText& t : texts) {
    const auto [it, fresh] = at.try_emplace(t.context + '\x04' + t.text, out.size());
    if (fresh) out.push_back({&t, {}});
    out[it->second].all.push_back(&t);
  }
  return out;
}

void put_utf8(std::string& out, unsigned c) {
  if (c < 0x80) { out += char(c); return; }
  if (c < 0x800) { out += char(0xc0 | c >> 6); out += char(0x80 | (c & 0x3f)); return; }
  out += char(0xe0 | c >> 12);
  out += char(0x80 | (c >> 6 & 0x3f));
  out += char(0x80 | (c & 0x3f));
}

// An original text as the pack reader finds it again: it takes the game's bytes as Latin-1 and refuses control
// characters and 0x7f..0x9f (language.cpp). Empty: this text cannot be looked up.
std::string lookup_id(const std::string& text) {
  std::string out;
  for (const char ch : text) {
    const auto c = static_cast<unsigned char>(ch);
    if ((c >= 0x7f && c < 0xa0) || (c < 0x20 && c != '\n' && c != '\r' && c != '\t')) return {};
    put_utf8(out, c);
  }
  return out;
}

// What the pack reader accepts as a translation: Latin-1 characters, at most 4096 bytes.
const char* problem_with(const std::string& utf8) {
  if (utf8.size() > 4096) return "too long for a language pack";
  for (std::size_t i = 0; i < utf8.size(); ++i) {
    const auto c = static_cast<unsigned char>(utf8[i]);
    if (c == 0xc2 || c == 0xc3) { ++i; continue; }
    if (c >= 0x7f || (c < 0x20 && c != '\n' && c != '\r' && c != '\t')) return "has a character that cannot be shown";
  }
  return nullptr;
}

// "open {item} with {target}" with the verb last, as German says it and the German release shows it.
std::string verb_last(std::string s) {
  const std::size_t item = s.find(" {item}");
  if (item == s.npos || item == 0 || s.back() != '}') return s;
  return s.substr(item + 1) + " " + s.substr(0, item);
}

PoEntry entry(const GameText& t, std::string id) {
  PoEntry e;
  if (t.context != "action") e.context = t.context;  // (the placeholders tell those apart, as in the exported templates)
  e.id = std::move(id);
  if (!t.note.empty()) e.notes.push_back(t.note);
  if (!t.voice.empty()) e.notes.push_back("Voice: " + t.voice);
  return e;
}

}  // namespace

std::string cp437_to_utf8(std::string_view text) {
  static constexpr unsigned short kHigh[128] = {
      0xc7, 0xfc, 0xe9, 0xe2, 0xe4, 0xe0, 0xe5, 0xe7, 0xea, 0xeb, 0xe8, 0xef, 0xee, 0xec, 0xc4, 0xc5,
      0xc9, 0xe6, 0xc6, 0xf4, 0xf6, 0xf2, 0xfb, 0xf9, 0xff, 0xd6, 0xdc, 0xa2, 0xa3, 0xa5, 0x20a7, 0x192,
      0xe1, 0xed, 0xf3, 0xfa, 0xf1, 0xd1, 0xaa, 0xba, 0xbf, 0x2310, 0xac, 0xbd, 0xbc, 0xa1, 0xab, 0xbb,
      0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255d, 0x255c, 0x255b, 0x2510,
      0x2514, 0x2534, 0x252c, 0x251c, 0x2500, 0x253c, 0x255e, 0x255f, 0x255a, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256c, 0x2567,
      0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256b, 0x256a, 0x2518, 0x250c, 0x2588, 0x2584, 0x258c, 0x2590, 0x2580,
      0x3b1, 0xdf, 0x393, 0x3c0, 0x3a3, 0x3c3, 0xb5, 0x3c4, 0x3a6, 0x398, 0x3a9, 0x3b4, 0x221e, 0x3c6, 0x3b5, 0x2229,
      0x2261, 0xb1, 0x2265, 0x2264, 0x2320, 0x2321, 0xf7, 0x2248, 0xb0, 0x2219, 0xb7, 0x221a, 0x207f, 0xb2, 0x25a0, 0xa0};
  std::string out;
  for (const char ch : text) {
    const auto c = static_cast<unsigned char>(ch);
    if ((c < 0x20 && c != '\n' && c != '\r' && c != '\t') || c == 0x7f) continue;  // no font has a picture for these
    put_utf8(out, c < 0x80 ? c : kHigh[c - 0x80]);
  }
  return out;
}

std::string conversation_line(const std::string& raw) {
  std::string s = raw.substr(0, raw.find('\0'));
  if (s.size() == 0xfe && s[0xfd] == '@') {
    const std::size_t open = s.rfind('@', 0xfc);
    s.resize(open == std::string::npos ? 0 : open);
    while (s.size() > 1 && s.back() == ' ') s.pop_back();
  }
  return s;
}

std::vector<GameText> collect_game_texts(const std::vector<std::string>& names, const GameFileReader& read) {
  Collector c;
  std::vector<std::string> sorted;
  for (const std::string& n : names) sorted.push_back(lower(n));
  std::sort(sorted.begin(), sorted.end());
  sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
  std::vector<std::pair<std::string, ObjectFile>> objects;
  for (const std::string& n : sorted) {
    if (n.size() != 12 || n.compare(0, 2, "o_") != 0 || n.compare(8, 4, ".bst") != 0) continue;
    const auto f = read(n);
    auto o = f ? parse_object_file(*f) : std::nullopt;
    if (!o) continue;
    c.names[rd_i32(o->header, 0)] = cstr(o->header, 0x48, 0x14);
    objects.emplace_back(n, std::move(*o));
  }
  for (const auto& [n, o] : objects) c.object(n, o);
  for (const std::string& n : sorted) {
    if (n.size() != 12 || n.compare(8, 4, ".bst") != 0) continue;
    if (n.compare(0, 2, "p_") == 0) {
      const auto f = read(n);
      const auto p = f ? parse_phaser_file(*f) : std::nullopt;
      if (!p) continue;
      c.blocks(p->stun, n + ":stun");
      c.blocks(p->gtp, n + ":gtp");
      c.blocks(p->kill, n + ":kill");
      continue;
    }
    if (n.compare(0, 2, "t_") == 0) {
      if (const auto f = read(n)) c.console(n, away::parse_screen_texts(*f));
      continue;
    }
    if (n[0] != 'w' || n[4] != 'c') continue;
    Conversation conv;
    conv.world = std::int8_t(std::strtol(n.substr(1, 3).c_str(), nullptr, 16));
    conv.number = std::int8_t(std::strtol(n.substr(5, 3).c_str(), nullptr, 10));
    const auto f = read(n);
    if (f && load_conversation(conv, *f, true)) c.conversation(n, conv);
  }
  for (const std::string& n : sorted)
    if (n.ends_with(".bin"))
      if (const auto f = read(n)) c.tactics(n, *f);
  if (const auto f = read("computer.db")) c.library(bridge::load_library(*f));
  if (const auto f = read("astro.db"))
    if (const auto u = astro::load_universe(*f, {})) c.charts(*u);
  if (const auto f = read("movie.map"))
    if (const auto m = parse_movie_map(*f, false))
      for (const auto& e : *m) c.add(e.comment, "film", {}, "movie.map:" + std::to_string(e.id), lower(e.file), "Title of a film in the holodeck's list.");
  return std::move(c.out);
}

std::map<std::string, PoFile> import_translation(const std::vector<GameText>& original, const std::vector<GameText>& translated,
                                                 std::string_view language, ImportReport& report) {
  std::unordered_map<std::string, const GameText*> there;
  for (const GameText& t : translated) there.emplace(t.place, &t);
  std::map<std::string, PoFile> files;
  for (const char* name : {"dialogue.po", "interface.po", "actions.po"})
    files[name].header = "Project-Id-Version: OpenAFU\nMIME-Version: 1.0\nContent-Type: text/plain; charset=UTF-8\n"
                         "Content-Transfer-Encoding: 8bit\nLanguage: " + std::string(language) + "\n";
  for (const Group& g : group(original)) {
    const GameText& first = *g.first;
    const std::string id = lookup_id(first.text);
    struct Version { std::string text; std::vector<const GameText*> at; std::size_t sure = 0; };
    std::vector<Version> versions;
    for (const GameText* t : g.all) {
      ++report.places;
      const auto it = there.find(t->place);
      if (it == there.end()) {
        ++report.missing;
        report.lines.push_back("no counterpart: " + t->place);
        continue;
      }
      const GameText& other = *it->second;
      if (other.text == t->text) { ++report.same; continue; }
      std::string text = cp437_to_utf8(other.text);
      if (first.context == "action" && (language == "de" || language.substr(0, 3) == "de-" || language.substr(0, 3) == "de_")) text = verb_last(std::move(text));
      const char* problem = id.empty() ? "the original has a character packs cannot look up" : problem_with(text);
      if (problem) {
        ++report.unusable;
        report.lines.push_back(std::string("left out, ") + problem + ": " + t->place);
        continue;
      }
      ++report.translated;
      const bool sure = other.check == t->check;
      if (!sure) {
        ++report.unsure;
        report.lines.push_back("other fields differ: " + t->place);
      }
      auto v = std::find_if(versions.begin(), versions.end(), [&](const Version& x) { return x.text == text; });
      if (v == versions.end()) v = versions.insert(versions.end(), Version{text, {}, 0});
      v->at.push_back(t);
      v->sure += sure;
    }
    if (id.empty()) continue;
    std::stable_sort(versions.begin(), versions.end(), [](const Version& a, const Version& b) {
      return std::pair(a.sure != 0, a.at.size()) > std::pair(b.sure != 0, b.at.size());
    });
    std::vector<PoEntry>& out = files[first.file].entries;
    PoEntry e = entry(first, id);
    const std::size_t shown = std::min<std::size_t>(g.all.size(), 8);
    for (std::size_t k = 0; k < shown; ++k) e.places.push_back(g.all[k]->place);
    if (g.all.size() > shown) e.notes.push_back("In " + std::to_string(g.all.size()) + " places.");
    if (!versions.empty()) {
      e.text = versions[0].text;
      e.fuzzy = versions[0].sure == 0;
    }
    out.push_back(std::move(e));
    if (versions.size() < 2) continue;
    ++report.ambiguous;
    std::set<std::string> voices;
    for (std::size_t k = 1; k < versions.size(); ++k)
      for (const GameText* t : versions[k].at) {
        const bool by_voice = t->context.empty() && !t->voice.empty();
        report.lines.push_back("translated differently elsewhere: " + t->place + (by_voice ? "" : " (left out: no voice file to tell it by)"));
        if (!by_voice || !voices.insert(t->voice).second) continue;
        PoEntry other = entry(*t, id);
        other.places.push_back(t->place);
        other.context = t->voice;
        other.text = versions[k].text;
        other.fuzzy = versions[k].sure == 0;
        out.push_back(std::move(other));
      }
  }
  return files;
}

std::size_t keep_translations(PoFile& po, const PoFile& before) {
  std::unordered_map<std::string, std::size_t> at;
  for (std::size_t k = 0; k < po.entries.size(); ++k) at.emplace(po.entries[k].context + '\x04' + po.entries[k].id, k);
  std::size_t kept = 0;
  for (const PoEntry& e : before.entries) {
    if (e.text.empty()) continue;
    const auto it = at.find(e.context + '\x04' + e.id);
    if (it == at.end()) {
      po.entries.push_back(e);
    } else {
      PoEntry& now = po.entries[it->second];
      if (!now.text.empty()) continue;
      now.text = e.text;
      now.fuzzy = e.fuzzy;
      now.translator = e.translator;
    }
    ++kept;
  }
  return kept;
}

}  // namespace afu
