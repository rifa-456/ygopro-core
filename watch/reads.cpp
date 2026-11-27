// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../ocgapi.h"
#include "../duel.h"
#include "../field.h"
#include "../card.h"
#include "../scriptlib.h"

namespace {
constexpr uint32_t piles = LOCATION_HAND | LOCATION_GRAVE | LOCATION_REMOVED | LOCATION_EXTRA;

duel_reads &reads_of(lua_State *L) {
    return scriptlib::lua_get<duel *>(L)->reads;
}

/** The card a call was made on, or none when its first argument is not a card. */
const card *card_of(lua_State *L) {
    return scriptlib::lua_get<card *>(L, 1);
}

/** Calls the wrapped function, held as the wrapper's upvalue, with the wrapper's arguments, and returns its results. */
int forward(lua_State *L) {
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
    return lua_gettop(L);
}

int field_id(lua_State *L) {
    reads_of(L).field_ids = true;
    return forward(L);
}

int sequence(lua_State *L) {
    if (const auto *pcard = card_of(L))
        reads_of(L).piles |= pcard->current.location & piles;
    return forward(L);
}

int previous_sequence(lua_State *L) {
    if (const auto *pcard = card_of(L))
        reads_of(L).piles |= pcard->previous.location & piles;
    return forward(L);
}

int field_card(lua_State *L) {
    if (lua_isinteger(L, 2))
        reads_of(L).piles |= static_cast<uint32_t>(lua_tointeger(L, 2)) & piles;
    return forward(L);
}

/** Replaces table[name] with wrapper, which calls the function it replaced. */
void wrap(lua_State *L, const char *table, const char *name, lua_CFunction wrapper) {
    lua_getglobal(L, table);
    lua_getfield(L, -1, name);
    lua_pushcclosure(L, wrapper, 1);
    lua_setfield(L, -2, name);
    lua_pop(L, 1);
}
}

void duel_reads::watch(duel &owner) {
    if (!watching) {
        auto *L = owner.lua->lua_state;
        wrap(L, "Card", "GetFieldID", field_id);
        wrap(L, "Card", "GetRealFieldID", field_id);
        wrap(L, "Effect", "GetFieldID", field_id);
        wrap(L, "Card", "GetSequence", sequence);
        wrap(L, "Card", "GetPreviousSequence", previous_sequence);
        wrap(L, "Duel", "GetFieldCard", field_card);
        watching = true;
    }
    field_ids = false;
    piles = 0;
    since = owner.game_field->infos.field_id;
}

int OCG_DuelWatchReads(OCG_Duel ocg_duel) {
    if (!ocg_duel)
        return OCG_RANDOM_INVALID_ARGUMENT;
    auto &target = *static_cast<duel *>(ocg_duel);
    target.reads.watch(target);
    return OCG_RANDOM_SUCCESS;
}
