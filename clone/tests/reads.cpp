// SPDX-License-Identifier: AGPL-3.0-or-later
#include <string>

#include "clone/persistence/api.h"
#include "lua.h"
#include "support/duel_fixture.h"

using namespace ocg::test;

namespace {
constexpr uint32_t not_in_deck = 100000001;

// Runs a chunk of Lua in the duel and returns its global result, or -1 when it set none.
lua_Integer run(duel &d, const std::string &chunk) {
    const auto text = "result = nil " + chunk;
    require(OCG_LoadScript(&d, text.data(), static_cast<uint32_t>(text.size()), "reads") != 0, "chunk failed");
    // The query leaves the duel at its decision; loading the chunk only cleared the status that says so.
    d.last_status = OCG_DUEL_STATUS_AWAITING;
    auto *L = d.lua->lua_state;
    lua_getglobal(L, "result");
    const auto result = lua_isinteger(L, -1) ? lua_tointeger(L, -1) : -1;
    lua_pop(L, 1);
    return result;
}

const std::string in_hand = "Duel.GetFieldGroup(0,LOCATION_HAND,0):GetFirst()";
const std::string in_deck = "Duel.GetFieldGroup(0,LOCATION_DECK,0):GetFirst()";
const std::string in_grave = "Duel.GetFieldGroup(0,LOCATION_GRAVE,0):GetFirst()";

// Unwatched, no call is noted.
void unwatched(Host &host) {
    auto d = setup(host, not_in_deck);
    run(*d, "result = " + in_hand + ":GetFieldID() + " + in_hand + ":GetSequence()");
    require(!d->reads.field_ids && d->reads.piles == 0, "a read noted while the duel was not watched");
}

// Watched, each function that hands out a field id is noted, and still returns what it did.
void field_ids(Host &host) {
    for (const auto *call : {":GetFieldID()", ":GetRealFieldID()"}) {
        auto d = setup(host, not_in_deck);
        require(OCG_DuelWatchReads(d.get()) == OCG_RANDOM_SUCCESS, "watch failed");
        const auto *pcard = d->game_field->player[0].list_hand.front();
        const auto expected = std::string(call) == ":GetFieldID()" ? pcard->fieldid : pcard->fieldid_r;
        require(run(*d, "result = " + in_hand + call) == expected, "a watched call returned another id");
        require(d->reads.field_ids && d->reads.piles == 0, "a field id read not noted");
    }
    auto d = setup(host, not_in_deck);
    OCG_DuelWatchReads(d.get());
    const auto registered =
        "local c = " + in_hand +
        " local e = Effect.CreateEffect(c) e:SetType(EFFECT_TYPE_SINGLE) e:SetCode(EFFECT_UPDATE_ATTACK)"
        " c:RegisterEffect(e) result = e:GetFieldID()";
    require(run(*d, registered) > 0, "no effect id");
    require(d->reads.field_ids, "an effect's id read not noted");
}

// Watched, a sequence read in a pile notes the pile, and one in the Deck or a zone notes nothing.
void piles(Host &host) {
    auto d = setup(host, not_in_deck);
    OCG_DuelWatchReads(d.get());
    run(*d, "result = " + in_deck + ":GetSequence()");
    require(d->reads.piles == 0 && !d->reads.field_ids, "a Deck sequence read noted as a pile's");
    const auto *pcard = d->game_field->player[0].list_hand.front();
    require(run(*d, "result = " + in_hand + ":GetSequence()") == pcard->current.sequence,
            "a watched sequence read returned another sequence");
    require(d->reads.piles == LOCATION_HAND, "a hand sequence read not noted");
    run(*d, "result = " + in_grave + ":GetPreviousSequence()");
    require(d->reads.piles == LOCATION_HAND, "a previous sequence noted for the pile the card is in");
    run(*d, "local c = Duel.GetFieldCard(0,LOCATION_GRAVE,0) result = c and c:GetCode() or 0");
    require(d->reads.piles == (LOCATION_HAND | LOCATION_GRAVE), "a Graveyard card found by sequence not noted");
}

// Watching again starts the notes over from the count of ids handed out so far, and wraps nothing twice.
void again(Host &host) {
    auto d = setup(host, not_in_deck);
    OCG_DuelWatchReads(d.get());
    run(*d, "result = " + in_hand + ":GetFieldID() + " + in_hand + ":GetSequence()");
    OCG_DuelWatchReads(d.get());
    require(!d->reads.field_ids && d->reads.piles == 0, "notes kept when watching again");
    require(d->reads.since == d->game_field->infos.field_id, "the count of ids handed out not kept");
    auto *L = d->lua->lua_state;
    lua_getglobal(L, "Card");
    lua_getfield(L, -1, "GetFieldID");
    require(lua_getupvalue(L, -1, 1) != nullptr && lua_getupvalue(L, -1, 1) == nullptr, "a function wrapped twice");
    lua_settop(L, 0);
    run(*d, "result = " + in_hand + ":GetFieldID()");
    require(d->reads.field_ids, "a read after watching again not noted");
}

// The notes are the duel's state: a copy and a saved duel keep them, and a copy keeps watching.
void carried(Host &host) {
    auto source = setup(host, not_in_deck);
    OCG_DuelWatchReads(source.get());
    run(*source, "result = " + in_hand + ":GetSequence()");
    auto copy = clone(*source, host);
    auto loaded = ocg::persistence::load(ocg::persistence::save(*source), callbacks(host));
    for (auto *d : {copy.get(), loaded.get()}) {
        require(d->reads.piles == LOCATION_HAND && !d->reads.field_ids && d->reads.since == source->reads.since &&
                    d->reads.watching,
                "notes not carried");
        run(*d, "result = " + in_hand + ":GetFieldID()");
        require(d->reads.field_ids, "a copy no longer watched");
    }
    require(!source->reads.field_ids, "a copy's read noted in its source");
}
}

int main(int argc, char **argv) {
    try {
        require(argc == 3, "expected scripts and fixtures paths");
        Host host;
        host.scripts = argv[1];
        host.fixtures = argv[2];
        host.load_cards();
        unwatched(host);
        field_ids(host);
        piles(host);
        again(host);
        carried(host);
        require(host.errors.empty(), "script errors");
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
