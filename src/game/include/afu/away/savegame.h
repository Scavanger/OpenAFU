// The original's save files (savegame\savegame.N, written by 0x10265 adminmnu.cpp): "STTNG_GAME\0",
// then 9 blocks (u32 type, u32 size counting itself, data): computer, astro, movie, regions,
// conversations (0x9d98f), sensors, object diffs (0xaf290: save 0xad94e, load 0xae294), space, loader.
// Here: what the away-team screen needs from them.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace afu::away {

// One entry of the diff list (0x2115d8; DiffFind 0xad84a): the record as the original keeps it
// (+0 object id, +4 type, +0xc next, data from +0x10). Types: 1 (0x34 bytes) object fields,
// 2 (0xe4) the whole object, 4 (0x24) phaser data, 8 (0x1c) object moved to a screen (+0x10 sector,
// +0x14 screen), 0x10 (0x38) screen info.
struct SaveDiff {
  std::int32_t id = 0;
  std::uint32_t type = 0;
  std::vector<std::uint8_t> rec;
};

struct SaveGame {
  std::array<std::vector<std::uint8_t>, 9> blocks;
  // object diffs block
  std::int32_t clock = 0;                      // GameClock when saved; the records' times are relative to it
  std::vector<SaveDiff> diffs;
  std::uint8_t world_flag = 0;                 // world +0
  std::int32_t phaser_setting = 0;             // world +0x18
  std::int32_t current = -1;                   // world +8 / +0x10 (the selected character)
  std::int32_t world4 = -1, screen = -1, sector = -1, world28 = -1, world2c = -1, world30 = -1, world34 = -1, world38 = -1;
  std::vector<std::array<std::uint8_t, 0x18>> queue0, queue1;   // waiting events
  // objects in the away team (0x7c), the room (0x78) and list 0xa4: 0xe4-byte records (layout of type 2)
  std::array<std::vector<std::vector<std::uint8_t>>, 3> objects;
  std::vector<std::pair<std::int32_t, std::int32_t>> listed;
  // loader block (0x9e025): (id, data) until -1; id 5 = the phaser bar's slot (0x20fdc8)
  std::int16_t choice_x = -1, choice_y = -1;  // loader id 0 (0x102f14): where the choice list was last left
  std::int16_t speech_x = -1, speech_y = -1;  // loader id 1 (0x102f18): where the speech box was last left
  std::int32_t phaser_slot = 0;  // (list kind, object id): 3 inventory, 5 action squares, ...
  std::int32_t autowarp = 0;     // loader id 3 (0x210350): an autowarp asked for
  std::int8_t warp_films = 1;    // loader id 4 (0x159ebc): how many warp-out films the game has shown
  // the diff block after the lists' end (kind 0x11): world +0x60 (1), +0x64 (4), +0x68 (12), +0xb8 (1),
  // the object at +0xbc (id or -1), +0xc4, +0xc0 (4 each), +0xc8 (8), +0xe4 (4), then the triggers
  // (0xa6a29) and the strings of world +0xe8 (length, text; -1)
  std::vector<std::uint8_t> tail;
};

// The regions block (0x3ff9c): the walk regions' states per screen (world +0xd8 records: sector,
// screen, count, one state byte per region in file order; 0x3fbb7 makes one on the first visit).
struct RegionRecord {
  std::int32_t sector = 0, screen = 0;
  std::vector<std::uint8_t> states;
  std::vector<std::uint8_t> extra;  // the 3 bytes after the states that the original writes with them
};
std::vector<RegionRecord> parse_region_records(const SaveGame& s);

std::optional<SaveGame> parse_savegame(std::span<const std::uint8_t> file);
// The bytes of a save file from its 9 blocks (0x10265: "STTNG_GAME\0", then type, size, data).
std::vector<std::uint8_t> build_savegame(const std::array<std::vector<std::uint8_t>, 9>& blocks);
// The diff of this type for this object (DiffFind); types 8 and 0x10 also need the sector to match.
const SaveDiff* find_diff(const SaveGame& s, std::int32_t id, std::uint32_t type, std::int32_t sector);

}  // namespace afu::away
