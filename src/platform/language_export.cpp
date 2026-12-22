// SPDX-License-Identifier: GPL-3.0-or-later
#include "language_export.h"
#include "afu/language.h"
#include "afu/away/script_host.h"
#include "afu/bridge/bridge.h"
#include "afu/bridge/computer.h"
#include "afu/conversation.h"
#include "afu/program_texts.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <set>

namespace afu::language {
namespace {
using Catalogue = std::map<std::string, std::set<std::string>>;
std::string escape(const std::string& s) {
  std::string out;
  for (unsigned char c : s) {
    if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if (c == '\t') out += "\\t";
    else if (c >= 160) {
      out += char(192 | (c >> 6));
      out += char(128 | (c & 63));
    } else {
      if (c == '"' || c == '\\') out += '\\';
      out += char(c);
    }
  }
  return out;
}

bool write(const std::filesystem::path& path, const Catalogue& entries) {
  std::ofstream out(path, std::ios::binary);
  out << "msgid \"\"\nmsgstr \"\"\n\"Project-Id-Version: OpenAFU\\n\"\n"
         "\"Content-Type: text/plain; charset=UTF-8\\n\"\n";
  for (const auto& [id, refs] : entries) {
    if (id.find_first_not_of(" \r\n\t") == id.npos) continue;
    if (std::any_of(id.begin(), id.end(), [](unsigned char c) {
          return (c >= 127 && c < 160) || (c < 32 && c != '\n' && c != '\r' && c != '\t' && c != 4);
        })) continue;
    out << '\n';
    for (const auto& r : refs) out << "#. " << r << '\n';
    const auto context = id.find('\x04');  // as in Pack::messages
    if (context != id.npos) out << "msgctxt \"" << escape(id.substr(0, context)) << "\"\n";
    out << "msgid \"" << escape(context == id.npos ? id : id.substr(context + 1)) << "\"\nmsgstr \"\"\n";
  }
  out.close();
  return bool(out);
}

std::string field(const RecordImage& bytes, std::size_t pos, std::size_t n) {
  auto first = bytes.begin()+pos;
  return {first, std::find(first, first+n, 0)};
}
std::string speaker(int id) {
  static constexpr const char* names[] = {"Picard","Riker","Data","Troi","Worf","Crusher","La Forge","Carlstrom","Butler","Computer"};
  return id >= 0 && id < 10 ? names[id] : "speaker " + std::to_string(id);
}
}  // namespace

bool export_catalogue(const dos::GameFiles& game, const std::filesystem::path& output) {
  Catalogue dialogue, ui, actions, captions;
  dialogue["There is no response to our hail"].insert("Bridge Worf fe0402a8.vac");
  dialogue["The room is empty."].insert("Bridge Worf fe0400a4.vac");
  dialogue["No records"].insert("Bridge");
  for (auto s : {"Look at {item}", "Talk to {item}", "Walk to {item}", "Use {item}",
                 "Put back {item}", "Use {item} on {target}"})
    actions[s].insert("Keep each placeholder once. Change their order as needed.");
  for (auto s : {"Game paused", "Scroll for new save", "Select game to load", "Select slot to save",
                 "Press Enter to save", "Start new game", "Quit game", "Select sound volume",
                 "SECTOR:", "Bridge", "Engineering", "Transporter", "Holodeck", "Move here", "Menu",
                 "Look", "Talk", "Use", "Walk", "Hail", "On Screen", "Ignore That", "Open Channels",
                 "Phaser on stun", "Phaser on low setting", "Phaser on medium setting", "Phaser on high setting",
                 "Captain, we are being hailed.", "Captain, we are picking up something on a subspace frequency.",
                 "Captain, we are being hailed by the planet.", "Captain, we are picking up something from a beacon."})
    ui[s].insert("Interface");
  for (const auto& t : program_text_list()) ui[t.context.empty() ? t.text : t.context + '\x04' + t.text].insert("Label");
  for (const auto& [context, text] : language::own_text_list())
    if ((context == "panel" || context == "tactical" || context == "launcher") && (context != "panel" || !ui.contains(text)))
      ui[context + '\x04' + text].insert(context == "tactical" ? "Tactical" : context == "launcher" ? "OpenAFU's launcher and menus" : "Only in OpenAFU");
    else if (context.empty()) ui[text].insert("Interface");
  // the consoles of the wide layouts, which only OpenAFU has
  for (auto s : {"PREVIOUS DESTINATIONS", "No destinations", "SECTOR", "DEST.", "ARRIVED", "IMPULSE", "WARP", "LY LEFT", "PREVIOUS", "BRIDGE", "VIEW",
                 "SCREEN", "AWAY TEAM", "EQUIPMENT", "CLEAR PAD", "DONE", "AWAY KIT", "Empty", "PROGRAMS", "PLAY", "No programs", "GALAXY", "SYSTEM",
                 "TACTICAL", "TACTICAL   /   VIEW", "SPLIT", "FULL", "RELATIVE POSITION", "TORPEDOES", "PHASERS", "SYSTEMS", "CONN", "ALERT STATUS:"})
    ui[std::string("panel\x04") + s].insert("Wide consoles");
  for (const auto& t : collect_game_texts(game.resource_names(), [&](const std::string& n) { return game.resource(n); }))
    if (t.context == "console" || t.context == "chart" || t.context == "film" || t.context == "tactical") ui[t.context + '\x04' + t.text].insert(t.place + ". " + t.note);
  for (const auto& h : bridge::kHotspots) ui[h.name].insert("Bridge");
  if (auto data = game.resource("computer.db")) {
    auto library = bridge::load_library(*data);
    for (std::size_t i = 0; i < library.nodes.size(); ++i) {
      const auto& node = library.nodes[i];
      auto ref = "computer.db entry " + std::to_string(i);
      ui[node.name].insert(ref + " topic");
      ui[node.heading].insert(ref + " heading");
      ui[node.text].insert(ref + " text");
    }
  }
  auto names = game.resource_names();
  for (const auto& file : names) {
    if (file.ends_with(".vac")) captions[file].insert("Optional caption for standalone voice playback");
    if (!file.ends_with(".bst")) continue;
    const bool conversation = file.size() == 12 && file[0] == 'w' && file[4] == 'c' && file.find_first_not_of("0123456789", 5) == 8;
    if (!conversation && !file.starts_with("o_")) continue;
    auto data = game.resource(file);
    if (!data) continue;
    if (conversation) {
      Conversation c;
      if (!load_conversation(c, *data, true)) continue;
      int situation = -1;
      for (const auto& sit : c.situations) {
        ++situation;
        for (const auto& r : sit.responses) {
          auto ref = file + " situation " + std::to_string(situation) + " response " + std::to_string(r.id);
          auto question = r.text;
          if (question.size() == 254 && question.back() == '@') {
            auto at = question.rfind('@', 252);
            if (at != question.npos) {
              question.resize(at);
              while (!question.empty() && question.back() == ' ') question.pop_back();
            }
          }
          std::string who;
          for (int i = 0; i < 10; ++i) {
            if (!(r.who_can_say & (1u << i))) continue;
            auto voice = away::voice_file_name(0, i, r.f0c, std::int16_t(r.f10), r.f08);
            if (std::binary_search(names.begin(), names.end(), voice))
              who += " " + speaker(i) + " " + voice;
          }
          dialogue[question].insert(ref + " choice" + who);
          if (r.texts.empty()) continue;
          int id = r.f34;
          if (id > 31 && id <= 48) id -= 32;
          auto reply = r.texts[0].text;
          const bool joined = reply.size() == 254 && reply.back() == '>' && r.texts.size() > 1;
          if (joined) { reply.pop_back(); reply += r.texts[1].text; }
          for (const auto& t : r.texts) {
            const auto voice = away::voice_file_name(0, id, t.f08, t.f0c, t.f04);
            dialogue[reply].insert(ref + " reply " + speaker(id) + " " + voice);
            if (joined) break;
          }
        }
      }
    } else if (auto obj = parse_object_file(*data)) {
      auto name = field(obj->header, 0x48, 20);
      if (!name.empty() && name.front() != '[') ui[name].insert("Object " + file);
      const auto& m = obj->header;
      if (m[0xbe] == '-') {
        auto s = std::string(m.begin()+0x5c, m.begin()+0xbe);
        auto b = s.rfind('-'), a = b && b != s.npos ? s.rfind('-', b-1) : s.npos;
        if (a != s.npos) {
          auto key = s.substr(a+1,b-a-1) + " {item}";
          actions[key].insert(file);
          if (b+1 < s.size()) actions[key+" "+s.substr(b+1)+" {target}"].insert(file);
        }
      }
      for (const auto& d : obj->descriptions) {
        const auto& image = d.image;
        auto text = field(image, 0xf, 0xa5-0xf);
        std::int32_t a, c;
        std::int16_t b;
        std::memcpy(&a, &image[0xac], 4);
        std::memcpy(&b, &image[0xb0], 2);
        std::memcpy(&c, &image[0xa8], 4);
        std::string voices;
        for (int i = 0; i <= 9; ++i) {
          if (std::find(image.begin(), image.begin()+15, i) == image.begin()+15) continue;
          auto voice = away::voice_file_name('l', i, a, b, c);
          if (std::binary_search(names.begin(), names.end(), voice)) voices += " " + speaker(i) + " " + voice;
        }
        dialogue[text].insert(file + " description" + voices);
      }
    }
  }
  std::error_code ec;
  if (dialogue.size() <= 3 || !std::filesystem::create_directories(output, ec)) return false;
  std::ofstream files(output / "resources.txt");
  for (const auto& file : names)
    if (file.ends_with(".vac") || file.ends_with(".mrg") || file.ends_with(".img") ||
        file.ends_with(".pic") || file.ends_with(".fon") || file.ends_with(".rm") ||
        (file.starts_with("sb") && file.ends_with(".scr"))) files << file << '\n';
  files.close();
  return files && write(output / "captions.pot", captions) && write(output / "dialogue.pot", dialogue) && write(output / "interface.pot", ui) &&
         write(output / "actions.pot", actions);
}
}  // namespace afu::language
