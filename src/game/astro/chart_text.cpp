// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/chart_text.h"

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

#include "afu/language.h"

namespace afu::language {
namespace {

// Where one begins like another, the longer one comes first.
constexpr const char* kSentences[] = {
    "This is a class {class} star with an absolute magnitude of {magnitude}.",
    "This is a class {class} white dwarf with an absolute magnitude of {magnitude}.",
    "It belongs to a binary star system, with a class {class} sister star of absolute magnitude {magnitude}.",
    "This star is currently unscanned.",
    "It possesses no planets.",
    "It possesses 1 planet, which is known to be uninhabited.",
    "It possesses 1 planet, which is known to be inhabited.",
    "It possesses {count} planets, neither of which is known to be inhabited.",
    "It possesses {count} planets, none of which is known to be inhabited.",
    "It possesses {count} planets, both of which are known to be inhabited.",
    "It possesses {count} planets, all of which are known to be inhabited.",
    "It possesses {count} planets, {inhabited} of which is known to be inhabited.",
    "It possesses {count} planets, {inhabited} of which are known to be inhabited.",
    "This star system has an asteroid belt.",
    "This is a class {class} moon.",
    "This is a Federation {unit}.",
    "Current status of this unit is: Fully Operational.",
    "Current status of this unit is: Operational -- Awaiting Resupply.",
    "Current status of this unit is: Partially Operational.",
    "Current status of this unit is: Non-operational.",
    "Current status of this unit is: Unknown -- contact lost.  stardate 46254.5.",
    "Federation Outpost destroyed by alien invasion force.",
    "Outpost destroyed by Romulan fleet.",
    "Relay destroyed by Romulan fleet.",
    "Known zone of influence: {count} light-years",
    "Known zone of influence: {count} light-year",
    "This is the ship {place}.",
    "Its current position is {position} in Sector {sector}.",
    "Its current destination is position is {position} in Sector {sector}.",
    "Its current destination is the {place} star system.",
    "Its current destination is {place}.",
    "This sector is aligned with the Federation.",
    "This sector is aligned with the Romulans.",
    "This sector is in the neutral zone.",
    "This sector is in the Z'Tarnis Nebula.",
    "This sector is nonaligned.",
    "Sector {sector}",
    "{place}: Gravity, Radiation, & Subspace Distortion danger -- avoid!",
    "{place}: Reduced sensor range, Hull Erosion danger -- use caution -- possible systems damage in high-gradient areas.",
    "{place}: Subspace Distortion danger -- use warp drive with care -- strong warp drive stress, possible coil failure.",
    "{place}: Extreme Radiation & Subspace Distortion danger -- avoid !",
    "{place} orbits this system.",
};

using Values = std::vector<std::pair<std::string_view, std::string>>;  // "{class}" and what stands there

bool is_number(std::string_view name) { return name == "{count}" || name == "{inhabited}"; }
bool is_name(std::string_view name) { return name == "{place}" || name == "{sector}" || name == "{unit}"; }

// How many characters a placeholder takes at the start of `text` (0: it does not fit); `next` is what follows it.
std::size_t taken(std::string_view name, std::string_view text, std::string_view next) {
  auto run = [&](std::string_view of) { return std::min(text.find_first_not_of(of), text.size()); };
  if (is_number(name)) return run("0123456789");
  if (name == "{position}") return run("0123456789-");
  if (name == "{class}") return run("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
  if (name == "{magnitude}") {
    std::size_t n = run("-0123456789.");
    while (n && text[n - 1] == '.') --n;
    return n;
  }
  const std::size_t n = next.empty() ? text.size() : text.find(next);
  if (n == text.npos) return 0;
  const std::string_view inside = text.substr(0, n);
  return inside.find("  ") == inside.npos && inside.find(". ") == inside.npos ? n : 0;
}

// The length of `sentence` at the start of `text`, 0 if something else is there.
std::size_t match(std::string_view sentence, std::string_view text, Values& values) {
  std::size_t at = 0;
  while (!sentence.empty()) {
    const std::size_t open = std::min(sentence.find('{'), sentence.size());
    if (text.substr(at, open) != sentence.substr(0, open)) return 0;
    at += open;
    sentence.remove_prefix(open);
    if (sentence.empty()) break;
    const std::string_view name = sentence.substr(0, sentence.find('}') + 1);
    sentence.remove_prefix(name.size());
    const std::size_t n = taken(name, text.substr(at), sentence.substr(0, sentence.find('{')));
    if (n == 0) return 0;
    values.emplace_back(name, std::string(text.substr(at, n)));
    at += n;
  }
  return at == text.size() || text[at] == ' ' ? at : 0;
}

// False if a placeholder is not there exactly once.
bool fill(std::string& sentence, const Values& values) {
  std::vector<std::pair<std::size_t, std::size_t>> places;
  for (std::size_t k = 0; k < values.size(); ++k) {
    const std::size_t at = sentence.find(values[k].first);
    if (at == sentence.npos || sentence.rfind(values[k].first) != at) return false;
    places.emplace_back(at, k);
  }
  std::sort(places.rbegin(), places.rend());  // from the end, so that the places before stay right
  for (const auto& [at, k] : places) {
    const auto& [name, value] = values[k];
    sentence.replace(at, name.size(), is_name(name) ? pack.get(value, "chart") : value);
  }
  return true;
}

}  // namespace

std::span<const char* const> chart_sentences() { return kSentences; }

std::string chart(const std::string& text) {
  if (pack.messages.empty() || text.empty()) return text;
  if (std::string whole = pack.get(text, "chart"); whole != text) return whole;
  const std::string_view all(text);
  std::string out;
  for (std::size_t at = 0; at < all.size();) {
    std::size_t used = 0;
    if (all[at] != ' ')
      for (const char* sentence : kSentences) {
        Values values;
        used = match(sentence, all.substr(at), values);
        if (!used) continue;
        std::string shown = pack.get(sentence, "chart");
        if (!fill(shown, values)) {
          shown = sentence;
          fill(shown, values);
        }
        out += shown;
        break;
      }
    if (!used) {  // not one of them: a word further
      used = std::min(all.find(' ', at), all.size() - 1) + 1 - at;
      out += all.substr(at, used);
    }
    at += used;
  }
  return out;
}

}  // namespace afu::language
