// SPDX-License-Identifier: GPL-3.0-or-later
// The original's linked lists (lib 0x2ae75..0x2b76f): nodes of three dwords (+0 item, +4 spare,
// +8 next) taken from pools of 0x200 16-byte cells ("EEFR" free / "EDUS" used before each node);
// the pools are chained (+0x2018 next, +0x201c previous) from [0x20fb8c], the current one. Each
// pool keeps +0x2000 the next cell to try, +0x2004 its free cells, +0x2008 "may be freed", +0x200c
// the clock at its last use, +0x2010 / +0x2014 the range of its nodes. Memory itself (AllocZeroed
// 0x276ec, Free 0x27714) stays the platform's.
#pragma once
#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x2b000 ListNodeAlloc: a node from the current pool (0x2ae75 makes the first; 0x2b318 tidies
// when fewer than 20 cells are free or the cursor is past 0x1ec).
std::uint32_t list_node_alloc(Mem& m, Fallback& fallback);
// 0x2b1e3 ListNodeFree.
void list_node_free(Mem& m, Fallback& fallback, std::uint32_t node);
// 0x2b4c5 ListPushFront(list, item): a new node in front; returns it.
std::uint32_t list_push_front(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t item);
// 0x2b4fa ListPushBack(list, item): a new node at the end; returns the list.
std::uint32_t list_push_back(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t item);
// 0x2b5fd ListFreeAll(list, fn): every node freed, fn (a program address, 0 none) called with each item.
void list_free_all(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t fn);
// 0x2b76f ListRemove(list, item): the first node with the item taken out; returns the list.
std::uint32_t list_remove(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t item);

}  // namespace afu::space
