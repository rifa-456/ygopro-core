// SPDX-License-Identifier: AGPL-3.0-or-later
#include "collector.h"
#include <initializer_list>
#include "lgc.h"
#include "lstate.h"
namespace ocg::lua_clone {
bool rest(lua_State *state, bool collect) {
    auto *global = G(state);
    const bool ran = collect || global->gcstate != GCSpause;
    if (ran)
        lua_gc(state, LUA_GCCOLLECT, 0);
    // An incremental collector at rest holds every object it may free in its current white, and no other colour
    // but the gray of the objects it never frees: the other white is those same objects with the two bits
    // exchanged, as the sweep of one more cycle would leave them.
    if (global->gckind == KGC_INC && global->gcstate == GCSpause &&
        luaC_white(global) != bitmask(WHITE0BIT)) {
        for (auto *list : {global->allgc, global->finobj, global->tobefnz})
            for (auto *object = list; object; object = object->next)
                if (iswhite(object))
                    changewhite(object);
        global->currentwhite = cast_byte(otherwhite(global));
    }
    return ran;
}
} // namespace ocg::lua_clone
