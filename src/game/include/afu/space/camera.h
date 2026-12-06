// SPDX-License-Identifier: GPL-3.0-or-later
// The combat camera (space/camera.cpp, 0x8f3d6..0x9112a). The camera record is at [0x211344]:
// +0 view, +4/+8/+0xc angles, +0x1c position, +0x28 the request being followed. Requests: [0x211340],
// 0x32 records of 6 dwords (+0 mode routine, +4 object, +8 view, +0xc priority, +0x10 until (game
// clock), +0x14); the mode routines are listed at 0x167e98. Ships: the object list at [0x211380]
// (+0 count, +0xc the player's ship, +0x10 the ships); a ship has +0x2c its size, +0x12c position,
// +0x150 angles, +0x548 its target, +0x110 0x4000 when gone.
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x8f7cc: the camera for this frame (modes not native yet go to the fallback).
void update_camera(Mem& m, Fallback& fallback);
// 0x8f692: the request with the highest priority still running is followed.
void pick_camera_request(Mem& m);
// 0x8f3d6: ask for camera mode `view` on an object (for 0x16bc ticks).
void request_camera(Mem& m, std::uint32_t object, std::int32_t view);
// 0x8f45c: with automatic cameras on ([0x1896a4]+0x75), a camera request for an object (not
// gone) in shot `shot` (0..0x12; view by 0x167da4) at `priority`, unless that object's last
// request (times 0x2112e8, priorities 0x2112c8 by log number) still runs with a higher
// priority: the first finished request slot (of 0x32) takes it for 0x6d2 ticks, or a MonoPrint
// when none is free.
void push_camera_request(Mem& m, Fallback& fallback, std::uint32_t object, std::int32_t shot, std::int32_t priority);
// 0x8fa44: the first ship the camera is inside (nearer than its size / 1.5), or 0.
std::uint32_t ship_at_camera(Mem& m);
// 0x8fc4d: the free camera, looking at the followed object (or the origin).
void free_camera(Mem& m);
// 0x90c97: behind an object, at a distance, turned by `view` (1/0x4000 turns).
void camera_behind(Mem& m, std::uint32_t object, std::uint32_t view, float distance);
// 0x8fef1 (mode 0) / 0x90eaa (mode 12): behind the ship / behind the ship towards its target.
// Return the original's AL (1: this mode cannot be used now).
std::uint8_t camera_chase(Mem& m);
std::uint8_t camera_over_shoulder(Mem& m);
// 0x90c4b: behind the requested object turned by the camera's turn 0x21133c.
std::uint8_t camera_turned_behind(Mem& m);
// 0x9031e: from the requested ship's saved view (+0x498 position, +0x4a4 angles), backed off by
// its size · 0xfc6e0 and tilted 0x170.
std::uint8_t camera_saved_view(Mem& m);
// 0x91175: the camera above the ships (one ship: 5 sizes above it; more: above the middle of
// their box by 3 times its larger half side).
void camera_above_ships(Mem& m);
// 0x8f924 (the Delete key): every 0x48 ticks, the next ship, and after the last the next shot.
void cycle_camera(Mem& m);
// 0x8fb92: turn the camera's turn (0x21133c) by `step`, at most every 0x12 ticks for the same step.
void turn_camera(Mem& m, std::int32_t step);
// 0x826ff: every panel (6) to be drawn again.
void redraw_panels(Mem& m);
// 0x906a2: straight down from above the ships; the request's +0x14 set (returns whether it is
// clear: never).
std::uint8_t camera_top_view(Mem& m);
// 0x90537: from the object's point +0x1b8 towards the point +0xc4 points at (jumping there once
// within 1000); 1 when the object has no such view (+0x1c4).
std::uint8_t camera_look_at_point(Mem& m);
// 0x907ae: from above the ships, flying in on the object over 300 frames; then shot 0x10.
std::uint8_t camera_fly_in(Mem& m);
// 0x8fe75: the saved view now, then a fresh request (shot 0x10) on the same object for 0x16bc ticks.
std::uint8_t camera_saved_view_request(Mem& m);
// 0x9014c: beside obj, rolled by turn, at dist (mirror flips the side vector).
void camera_beside(Mem& m, std::uint32_t obj, std::uint32_t turn, float dist, bool mirror);
// 0x8ff60 / 0x8ffdb / 0x90059 / 0x900d1: camera_beside at a fixed turn.
std::uint8_t camera_beside_mode(Mem& m, std::uint32_t turn, bool mirror);
// 0x90a80 / 0x90b67: a full turn round the object in 0x3f frames (beside / behind).
std::uint8_t camera_circle(Mem& m, bool behind);
// 0x90e5f / 0x910df / 0x9112a: keep the camera where it is.
std::uint8_t camera_hold(Mem& m);
// 0x8fe04: in front of the object looking back (size · 0xfc6dc).
std::uint8_t camera_front(Mem& m);

}  // namespace afu::space
