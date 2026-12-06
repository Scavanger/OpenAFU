// SPDX-License-Identifier: GPL-3.0-or-later
// Script-layer ports connected to the running game (see natives_script.cpp).
#pragma once
#include <cstdint>

#include "afu/dos/shadow.h"

namespace afu::dos {

uint64_t native_evaluate_condition(NativeCall& c);  // EvaluateCondition 0xa5939
uint64_t native_exec_beam_down(NativeCall& c);      // ExecBeamDown 0xa49bb
uint64_t native_exec_trigger(NativeCall& c);        // ExecTrigger 0xa4a86
uint64_t native_exec_planet(NativeCall& c);         // ExecPlanet 0xa5047
uint64_t native_exec_conversation(NativeCall& c);  // ExecConversation 0xa4cd4
uint64_t native_exec_communicate(NativeCall& c);   // ExecCommunicate 0xa4b4f
uint64_t native_sprite_step(NativeCall& c);
uint64_t native_project_vertex(NativeCall& c);     // ProjectVertex 0xc87b8 (natives_space.cpp)        // SpriteStep 0x25029 (natives_sprite.cpp)
uint64_t native_exec_path(NativeCall& c);          // ExecPath 0xa45f0
uint64_t native_exec_encounter(NativeCall& c);      // ExecEncounter 0xa50a6 (takes no arguments)

}  // namespace afu::dos
