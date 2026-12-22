// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/program.h"

#include <algorithm>
#include <cstring>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace afu::space {

namespace {

struct Region {
  std::uint32_t first, end;  // 1.01a addresses (no shift)
  std::int32_t shift;        // + shift = the same place in the other release
  bool has;                  // false: only 1.01a has it (left zero)
};
struct PointerPair {
  std::uint32_t there, ours;
};
struct TextMove {
  std::uint32_t ours, there, length;
};

#include "program_map_early.inc"
#include "program_map_german.inc"

constexpr std::uint32_t kCode101 = 0xd889a, kData101 = 0x1821b0;      // English 1.01a
constexpr std::uint32_t kCodeEarly = 0xd79ca, kDataEarly = 0x181230;  // the earlier English release
constexpr std::uint32_t kCodeGerman = 0xd794a, kDataGerman = 0x1816f0;
constexpr std::uint32_t kCodeBase = 0x10000, kDataBase = 0xf0000;

enum class Release { V101, Early, German, Unknown };

Release release_of(const LeImage& img) {
  if (img.objects.size() != 2) return Release::Unknown;
  const std::uint32_t code = img.objects[0].size, data = img.objects[1].size;
  if (code == kCode101 && data == kData101) return Release::V101;
  if (code == kCodeEarly && data == kDataEarly) return Release::Early;
  if (code == kCodeGerman && data == kDataGerman) return Release::German;
  return Release::Unknown;
}

std::string unknown_text(std::size_t bytes) {
  return "space combat does not know this version of the game program yet (STTNG.OVL, " + std::to_string(bytes) +
         " bytes)";
}

// Another release rebuilt in 1.01a's layout: every region's bytes from where that release has them,
// the moved texts, then every pointer it holds translated to 1.01a's addresses.
LeImage rebuild(const LeImage& there, std::uint32_t shift, std::span<const Region> regions,
                std::span<const PointerPair> pointers, std::span<const TextMove> texts) {
  LeImage out;
  out.objects.resize(2);
  out.objects[0] = {kCodeBase + shift, kCode101, true, std::vector<std::uint8_t>(kCode101)};
  out.objects[1] = {kDataBase + shift, kData101, false, std::vector<std::uint8_t>(kData101)};
  out.entry = there.entry;
  out.stack_top = kDataBase + shift + kData101;
  out.fixups = there.fixups;

  auto object_of = [](std::uint32_t a) { return a < kDataBase ? 0u : 1u; };
  auto base_of = [](std::uint32_t o) { return o == 0 ? kCodeBase : kDataBase; };
  for (const Region& r : regions) {
    if (!r.has) continue;
    const std::uint32_t o = object_of(r.first);
    const LeObject& src = there.objects[o];
    // the part of [first, end) whose counterpart lies inside the same object there
    const std::int64_t lo = std::max<std::int64_t>(r.first, std::int64_t(base_of(o)) - r.shift);
    const std::int64_t hi =
        std::min<std::int64_t>(r.end, std::int64_t(base_of(o)) + std::int64_t(src.size) - r.shift);
    if (lo >= hi) continue;
    std::memcpy(&out.objects[o].bytes[std::size_t(lo - base_of(o))], &src.bytes[std::size_t(lo + r.shift - base_of(o))],
                std::size_t(hi - lo));
  }
  for (const TextMove& t : texts) {
    const std::uint32_t at = t.ours - kDataBase, from = t.there - kDataBase;
    if (at + t.length <= kData101 && from + t.length <= there.objects[1].size)
      std::memcpy(&out.objects[1].bytes[at], &there.objects[1].bytes[from], t.length);
  }

  std::unordered_map<std::uint32_t, std::uint32_t> exact;
  for (const PointerPair& p : pointers) exact.emplace(p.there, p.ours);
  // an address of the other release (no shift) -> 1.01a's; 0 when 1.01a has no such place
  auto ours = [&](std::uint32_t a) -> std::uint32_t {
    if (auto it = exact.find(a); it != exact.end()) return it->second;
    for (const Region& r : regions)
      if (r.has && std::int64_t(a) >= std::int64_t(r.first) + r.shift && std::int64_t(a) < std::int64_t(r.end) + r.shift)
        return std::uint32_t(std::int64_t(a) - r.shift);
    return 0;
  };
  for (const LeFixup& f : there.pointers) {
    const std::uint32_t site = ours(f.site - shift), value = ours(f.value - shift);
    if (site == 0 || value == 0) continue;
    const std::uint32_t o = object_of(site);
    const std::uint32_t at = site - base_of(o);
    if (at + 4 > out.objects[o].size) continue;
    const std::uint32_t v = value + shift;
    std::memcpy(&out.objects[o].bytes[at], &v, 4);
    out.pointers.push_back({site + shift, v});
  }
  return out;
}

}  // namespace

std::string program_release(const std::vector<std::uint8_t>& file) {
  try {
    switch (release_of(relocate_le(file, 0))) {
      case Release::V101: return "1.01a";
      case Release::Early: return "earlier release (moved to 1.01a's layout)";
      case Release::German: return "German release (moved to 1.01a's layout)";
      case Release::Unknown: break;
    }
  } catch (const std::exception&) {
  }
  return "unknown (" + std::to_string(file.size()) + " bytes)";
}

CombatProgram combat_program(const std::vector<std::uint8_t>& file, std::uint32_t shift) {
  LeImage img = relocate_le(file, shift);
  switch (release_of(img)) {
    case Release::V101: return {std::move(img), {}, {}};
    case Release::Early: return {rebuild(img, shift, kEarlyRegions, kEarlyPointers, kEarlyTexts), {}, {}};
    case Release::German: {
      CombatProgram result{rebuild(img, shift, kGermanRegions, kGermanPointers, kGermanTexts), {}, {}};
      // Take whole strings from the player's program before the English layout splits them.
      const auto& data = img.objects[1].bytes;
      for (const TextMove& t : kGermanLiterals) {
        const auto at = t.there - kDataBase;
        if (at + t.length > data.size() || data[at + t.length - 1] != 0)
          throw std::runtime_error("STTNG.OVL: invalid German combat text");
        std::string text(data.begin() + at, data.begin() + at + t.length - 1);
        // The German CD has only the ESC warning. The native menu also reserves F1.
        if (t.ours == 0xfd4f7 && text.find("ESC") != std::string::npos)
          text.replace(text.find("ESC"), 3, "F1");
        result.literals.push_back({t.ours, std::move(text)});
      }
      // The names of the keys (0x16821c) and of what they do (0x168344), which the options screen shows.
      for (const auto& [table, count] : {std::pair{0x16821cu, 0x4au}, std::pair{0x168344u, 0x10u}})
        for (std::uint32_t site = table; site < table + 4 * count; site += 4)
          for (const Region& r : kGermanRegions) {
            if (site < r.first || site >= r.end) continue;
            const std::size_t from = std::size_t(std::int64_t(site) + r.shift - kDataBase);
            std::uint32_t at = 0;
            if (from + 4 <= data.size()) std::memcpy(&at, &data[from], 4);
            at -= kDataBase + shift;
            const auto end = at < data.size() ? std::find(data.begin() + at, data.end(), std::uint8_t(0)) : data.end();
            if (end != data.end()) result.pointed.push_back({site, std::string(data.begin() + at, end)});
          }
      return result;
    }
    case Release::Unknown: break;
  }
  throw std::runtime_error(unknown_text(file.size()));
}

}  // namespace afu::space
