// SPDX-License-Identifier: GPL-3.0-or-later
// The game's sound manager over the sound driver (0x74bb4..0x75acd): three voice channels at
// 0x164be4 (0x14 bytes: +0 the sound, +4 how it plays — 1 a preloaded sound, 2 / 5 loaded and
// started (5 looping), 4, -1 none —, +8 when it started, +0xc its category, +0x10 the queue of
// waiting sounds), [0x164be0] the channel last used; the sound table 0x164c4c (0x84 sounds of 0x14
// bytes: +0 category, +4 file name, +8 preloaded sound, +0xc not again before, +0x10 extra wait);
// category volumes 0x164c20. [0x189558] sound on, [0x189559] music on. The driver (0x22350 play,
// 0x221b8 unload, 0x225b8 playing?, 0x226b0 volume, 0x22708 load and play, 0x22474 stop, 0x22828,
// 0x234a4 queue service) stays the platform's.
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x74bb4(sound, how, index, steal, volume): 0 music (0x22828), 1 a preloaded sound, 2 / 4 / 5 a
// file (5 looping) on a free channel (0x75719), 3 everything stopped, 6 that sound stopped.
std::uint32_t play_sound(Mem& m, Fallback& fallback, std::uint32_t sound, std::int32_t how, std::uint32_t index,
                         std::uint8_t steal, std::uint32_t volume);
// 0x75719(steal): a free channel (an idle one is cleared), or with `steal` the most recent without
// a queue; -1 none.
std::int32_t free_channel(Mem& m, Fallback& fallback, std::uint8_t steal);
// 0x759d9(category): 1 when such a sound is playing or must not play now.
std::uint8_t sound_busy(Mem& m, Fallback& fallback, std::uint32_t category);
// 0x75090(id, steal): the sound of the table, unless too soon or busy; not again for 0x5af + extra.
void sound_by_id(Mem& m, Fallback& fallback, std::int32_t id, std::uint8_t steal);
// 0x7515c(id, delay, steal): the sound after a delay (queue [0x210d4c]).
void sound_later(Mem& m, Fallback& fallback, std::int32_t id, std::int32_t delay, std::uint8_t steal);
// 0x75217(category): that category's channel stopped and its queue freed.
void stop_category(Mem& m, Fallback& fallback, std::uint32_t category);
// 0x75383(id, steal): after the current channel's sound (its queue), else now.
void sound_after(Mem& m, Fallback& fallback, std::int32_t id, std::uint8_t steal);
// 0x756a4: once a frame: the driver's queue, then the channels' queues (0x75451) and the delayed
// sounds (0x752e0), unless the player's ship is gone (+0x28 bit 0x80).
void sound_service(Mem& m, Fallback& fallback);
void channel_queues(Mem& m, Fallback& fallback);
void delayed_sounds(Mem& m, Fallback& fallback);

// 0x7435b(engineering mode, level, event): the engineer's voice reports for a system event (the
// alarm 0x6b, "engineering" 0x47, then the event's line) and its level (low / critical lines).
void engineering_voice(Mem& m, Fallback& fallback, std::int32_t mode, std::int32_t level, std::uint32_t event);

}  // namespace afu::space
