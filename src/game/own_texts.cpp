// SPDX-License-Identifier: GPL-3.0-or-later
// OpenAFU's own translations of texts that no translated release has: the controls only OpenAFU draws, and a few
// texts the releases left in English. A language pack's own entries always win (Pack::get).
#include "afu/language.h"

namespace afu::language {
namespace {

struct OwnText {
  const char* context;
  const char* text;
  const char* german;  // Latin-1, as the fonts have it
};
constexpr OwnText kOwn[] = {
    {"", "Phaser on stun", "Phaser auf Bet\xe4ubung"},
    {"", "Scroll for new save", "F\xfcr neuen Platz scrollen"},
    {"", "On Screen", "Auf den Schirm"},
    {"", "Open Channels", "Kanal \xf6" "ffnen"},
    {"", "Ignore That", "Ignorieren"},
    {"", "Captain, we are being hailed.", "Captain, wir werden gerufen."},
    {"", "Captain, we are picking up something on a subspace frequency.", "Captain, wir empfangen etwas auf einer Subraumfrequenz."},
    {"", "Captain, we are being hailed by the planet.", "Captain, wir werden vom Planeten gerufen."},
    {"", "Captain, we are picking up something from a beacon.", "Captain, wir empfangen etwas von einer Boje."},
    {"", "No available conversations.", "Keine Konversationen vorhanden."},
    {"", "Chorus", "Alle"},
    {"action", "Put back {item}", "{item} zur\xfc" "cklegen"},
    {"panel", "Look", "Anschauen"},
    {"panel", "Use", "Verwenden"},
    {"panel", "Talk", "Sprechen"},
    {"panel", "Walk", "Gehen"},
    {"panel", "Menu", "Men\xfc"},
    {"panel", "Hail", "Rufen"},
    {"panel", "Move here", "Hier ablegen"},
    {"panel", "AWAY TEAM", "AUSSENTEAM"},
    {"panel", "ACTIONS", "AKTIONEN"},
    {"panel", "INVENTORY", "INVENTAR"},
    {"panel", "PHASER", "PHASER"},
    {"panel", "TEAM", "TEAM"},
    {"panel", "ITEMS", "INV."},
    {"panel", "Active", "Aktiv"},
    {"panel", "Stun", "Bet\xe4ub."},
    {"panel", "Low", "Niedrig"},
    {"panel", "Medium", "Mittel"},
    {"panel", "High", "Hoch"},
    {"panel", "Up", "Auf"},
    {"panel", "Down", "Ab"},
    {"panel", "of", "von"},
    {"panel", "PREVIOUS DESTINATIONS", "LETZTE ZIELE"},
    {"panel", "No destinations", "Keine Ziele"},
    {"panel", "SECTOR", "SEKTOR"},
    {"panel", "DEST.", "ZIEL"},
    {"panel", "ARRIVED", "ANKUNFT"},
    {"panel", "IMPULSE", "IMPULS"},
    {"panel", "WARP", "WARP"},
    {"panel", "LY LEFT", "REST LJ"},
    {"panel", "LEFT:", "REST:"},
    {"panel", "LY", "LJ"},
    {"panel", "PREVIOUS", "LETZTES"},
    {"panel", "ALL", "Alle"},
    {"panel", "BRIDGE", "BR\xdc" "CKE"},
    {"panel", "VIEW", "SICHT"},
    {"panel", "SCREEN", "SCHIRM"},
    {"panel", "EQUIPMENT", "GER\xc4TE"},
    {"panel", "SHIP'S EQUIPMENT", "SCHIFFSVORRAT"},
    {"panel", "AWAY KIT", "GEP\xc4" "CK"},
    {"panel", "CLEAR PAD", "PLATZ LEEREN"},
    {"panel", "PAD", "PLATZ"},
    {"panel", "DONE", "FERTIG"},
    {"panel", "Empty", "Leer"},
    {"panel", "Click an item to move it between lists.", "Gegenstand anklicken, um ihn zu verschieben."},
    {"panel", "PROGRAMS", "PROGRAMME"},
    {"panel", "PROGRAM", "PROGRAMM"},
    {"panel", "PLAY", "START"},
    {"panel", "No programs", "Keine Programme"},
    {"panel", "GALAXY", "GALAXIS"},
    {"panel", "SYSTEM", "SYSTEM"},
    {"panel", "TACTICAL", "TAKTIK"},
    {"panel", "TACTICAL   /   VIEW", "TAKTIK   /   SICHT"},
    {"panel", "SPLIT", "GETEILT"},
    {"panel", "FULL", "VOLL"},
    {"panel", "RELATIVE POSITION", "RELATIVE POSITION"},
    {"panel", "TORPEDOES", "TORPEDOS"},
    {"panel", "PHASERS", "PHASER"},
    {"panel", "SYSTEMS", "SYSTEME"},
    {"panel", "CONN", "STEUERUNG"},
    {"panel", "ALERT STATUS:", "ALARMSTATUS:"},
};

}  // namespace

std::vector<std::pair<std::string, std::string>> own_text_list() {
  std::vector<std::pair<std::string, std::string>> out;
  for (const OwnText& t : kOwn) out.emplace_back(t.context, t.text);
  return out;
}

std::unordered_map<std::string, std::string> own_texts(std::string_view language) {
  std::unordered_map<std::string, std::string> out;
  if (language != "de") return out;
  for (const OwnText& t : kOwn) out[*t.context ? std::string(t.context) + '\004' + t.text : std::string(t.text)] = t.german;
  return out;
}

}  // namespace afu::language
