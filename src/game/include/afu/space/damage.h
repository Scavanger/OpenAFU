// SPDX-License-Identifier: GPL-3.0-or-later
// Damage to ships in combat (space/damage.cpp). A ship's engineering record (ship +0x564):
// +0x20 systems (0x9c bytes each: +0x20 kind, 7 a shield, +0x30 strength), +0x24 count, +0x28
// each system's parts lists, +0x4c the ship. Messages go to the ship's log (+0x1c, also kept at
// 0x162a24) at most so often (times per log at 0x210af4 shields, 0x210b14 torpedoes).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x749e7: a new list (ListPushFront 2b4c5, fallback) of the parts in a parts list (+0 part,
// +8 next) on deck `deck` (part +0x28).
std::uint32_t parts_on_deck(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t deck);
// 0x74897: a part of a list picked at random by size (+0x84) among the undamaged (+0x60 = 0):
// a roll over 1.5 × their sizes past all the sizes is a dud (MonoPrint, 0).
std::uint32_t pick_part(Mem& m, Fallback& fallback, std::uint32_t list);
// 0x6e572: a concussion damages a part picked from the list (74897; not kind 10) by its least
// damage plus a random share of it, at most its size ("Unit %s damaged by concussion."); returns
// the part or 0. `frame`: the original's frame pointer (message buffer at frame - 0x5c).
std::uint32_t concussion(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t frame);
// 0x6eca1: the chance (percent) that a hit gets through a shield of this strength, by curve
// `kind` (0..2); any other kind returns the original's uninitialised local (`frame` - 0xc).
std::int32_t shield_leak(Mem& m, std::uint32_t kind, std::int32_t strength, std::uint32_t frame);
// 0x6ff5f: how damaged a ship is in percent: its systems' working (+0x30) over whole (+0x38)
// times 0xf81cb (record 0: the player's, [0x1896a8]).
std::int32_t ship_condition(Mem& m, std::uint32_t record);
// 0x6f793: the crew's voice for a damaged part of this kind (75090, fallback).
void damage_voice(Mem& m, Fallback& fallback, std::uint32_t part);

// 0x6e650: damage through to the ship's core (with `chance`: only sometimes, by frame rate).
// Each by its own roll: shields offline (20%; each may lose up to its size), phasers offline
// (20%; texture swaps), all major systems offline (15%; drives and the like at random up to
// half, the rest fully), warp reactor down (20%), fusion reactor down (20%) — the reactors at
// +0x14b8 / +0x141c for kind 2 (+0x50), else +0xb94 / +0xaf8 — with log messages, cameras and
// the player's voices; 15%: destroyed (7b1c7). Then the ship's status (76b95). `esp`: the
// original's entry esp.
void core_damage(Mem& m, Fallback& fallback, std::uint32_t record, bool chance, std::uint32_t esp);
// 0x6d830: `amount` of weapon damage on shield `which` (the which-th shield system). The player's
// ship hears it (75090 0x12 / 0x13 by the clock's low bit). A shield of 0x28 or more, or more than
// half the amount, takes it: holding, it loses the amount ("Shield %s holding at %4.2f", sound
// 0x7e) and by chance (6eca1) a part behind it is hurt (749e7, 6e572, 6f793); otherwise silence
// (0x31). Penetrated: the ship starts exploding (7a6e0) with a texture swap, a hull hit sound,
// "Shield %s penetrated.", and the rest goes into up to four parts lists behind it (749e7):
// each takes a random share (by frame rate 0x210e10) and one part (74897) is damaged by the rest
// ("Unit %s damaged"); what remains goes deeper (6e650). Then the ship's state (76b95).
// `frame`: the original's frame pointer (entry stack pointer - 0x10): the message is made in
// its local buffer at frame - 0x74.
void shield_damage(Mem& m, Fallback& fallback, std::uint32_t record, std::int32_t which, std::int32_t amount,
                   std::uint32_t frame);

// 0x6def7: a photon torpedo on shield `which`. The player's ship hears it (0x12). A shield of 0x14
// or more repels it, losing 0x19 ("Photon torpedo repelled by %s\n %d", sounds 0x31 / 0x7e).
// Otherwise "Photon torpedo penetrated %s\n", a texture swap, a hull hit sound, and by a roll of
// 100 (+0x19 for a shield worn past twice its size): a slow ship (under speed 1) with its shield
// nearly whole may be destroyed outright (7b1c7) at under 50; else decks 1-8, 9-16 or 17-24 are
// hit (parts lists 0, 0 and 1, or 2: 6e572 each) or, over 75, the ship's core (6e650). Then a
// part of that deck's list (74897) is hit: under 20 nothing, under 60 destroyed, else damaged by
// a random third of its size ("Unit %s damaged by photon blast."). The deck of a roll of exactly
// 75 (or the core, or a destruction roll of 50+) is the original's uninitialised local, read at
// `frame - 0x84`. `frame`: the original's frame pointer; messages in its buffer at frame - 0x78.
void torpedo_damage(Mem& m, Fallback& fallback, std::uint32_t record, std::int32_t which, std::uint32_t frame);

}  // namespace afu::space
