// SPDX-License-Identifier: GPL-3.0-or-later
// The tactics interpreter (0x7d458..0x7fc28): a ship's tactics script (+0x550 of the ship) is a
// buffer of tokens (dword type, dword subtype, dword length, then the length's bytes); the
// context: +4 the buffer, +8 its end, +0xc the token at hand, +0x10 the last label, +0x1c the
// debug flag, +0x24 the ship, +0x2c the event queues (one list per page, 10 pages), +0x54 the
// page, +0x58 "read from the buffer", +0x6c the return stack. Types: 0 an event (a condition
// from table 0x1662bc and the token run when it holds; kept in the page's queue), 1 a command
// (the table 0x166374, and a few handled here), 2 a branch, 3 the end of a block. While a
// ship's turn runs: 0x210d90 debug, 0x210d9c the ship, 0x210da0 its target, 0x210da4 its name,
// 0x210d94 "run again" (a transporter ship, kind 2, until 0x210d95 is set).
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// `esp`: each original routine's entry stack pointer (FirePhasers / FireTorpedoes keep buffers in
// their frames).
// 0x7d458(context): the ship's turn: from the page's event queue (0x7d9b2) when the buffer has
// been read through, else the next token(s) (0x7d59e).
void run_tactics(Mem& m, Fallback& fallback, std::uint32_t context, std::uint32_t esp);
// 0x7d59e: the token at hand.
void tactics_step(Mem& m, Fallback& fallback, std::uint32_t context, std::uint32_t esp);
// 0x7d9b2: every event of the page whose condition holds runs its token.
void tactics_events(Mem& m, Fallback& fallback, std::uint32_t context, std::uint32_t esp);
// 0x7dd74: an event token: queued, and run now when its condition holds.
void tactics_event(Mem& m, Fallback& fallback, std::uint32_t context, std::uint32_t esp);

// 0x97545(command): the "engage" control of the player's ship: 0 manual (the ship's orders cleared),
// 1 the computer flies it (+0x554), each redrawing the Engage button on the helm panel and
// restarting the script from the bottom of its return stack (0x7e149) unless held; 2 hold, 3
// release (a waiting script restarted at power level 4, 0x7d55e).
void engage(Mem& m, Fallback& fallback, std::uint32_t command);
// 0x7e500(context, record): the tactics script goes on at the entry of a menu record (+8 its offset
// in the script; kind 0x21 a call: the place after the token at hand kept on the return stack).
void start_tactic(Mem& m, Fallback& fallback, std::uint32_t context, std::uint32_t record);
// 0x7e149(context): the script's event queues and return stack dropped; it goes on from the
// stack's oldest return address.
void restart_tactics(Mem& m, Fallback& fallback, std::uint32_t context);

// The handlers of the tables done natively: returns false for one that is not (then called through).
bool tactic_command(Mem& m, Fallback& fallback, std::uint32_t fn, std::uint32_t args, std::uint32_t esp);
bool tactic_condition(Mem& m, Fallback& fallback, std::uint32_t fn, std::uint32_t args, std::uint8_t& out, std::uint32_t esp);
constexpr std::uint32_t kTacticNative[] = {0x7e7f0, 0x7e80f, 0x7f88c, 0x7f4d3, 0x7f62b, 0x7f4f9, 0x7f5d3, 0x7f97f, 0x7e20e,
                                           0x7f53f, 0x7f653, 0x7f9f5, 0x7fc81, 0x7fca9, 0x809a0, 0x80e37, 0x7fc29, 0x80dbc, 0x802a0, 0x7e85f,
                                           0x7ea1b, 0x7ec6f, 0x7efc6, 0x7f2b1, 0x7fcda, 0x7ff9c, 0x80700, 0x809d1, 0x80be4};

// The tables' function addresses (program addresses) and the call sites that call through them.
constexpr std::uint32_t kTacticConditions = 0x1662bc, kTacticCommands = 0x166374;

}  // namespace afu::space
