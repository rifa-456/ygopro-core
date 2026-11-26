// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "lua.h"
namespace ocg::lua_clone {
/**
 * Brings a state's collector to rest in its first white, and returns whether a collection ran. A full collection runs
 * when asked for, or when a cycle is under way. A cycle ends with every object in the white the last one did not use,
 * so two heaps that hold the same objects differ in a byte of each by how many cycles each has run; with the white
 * always the first, they differ only where their objects do, and one is kept as a few differences from the other
 * (Heap::snapshot).
 */
bool rest(lua_State *state, bool collect);
} // namespace ocg::lua_clone
