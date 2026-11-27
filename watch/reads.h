// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>

class duel;

/** What a duel's scripts have read of its field ids and of the order of its piles (YGO-Gym's fork).

    A host that keys a duel's states by the order of the field ids they hold rather than their numbers, or by the
    cards a pile holds rather than their order, takes two states for one game as long as nothing can tell them apart.
    The core itself only compares field ids, and keeps a pile's order for scripts alone. A script is handed a field id
    only by Card.GetFieldID, Card.GetRealFieldID or Effect.GetFieldID, and learns a pile's order only from the sequence
    of a card in it, or of a card that left it (Card.GetSequence, Card.GetPreviousSequence), or from the card found at
    a sequence there (Duel.GetFieldCard). Once a duel is watched, each of those calls is noted here before it runs, so
    a host knows which of its states a script may have told apart. The notes are part of the duel's state: a copy keeps
    them, and a run that never read keeps none.

    A host that rebuilds runs from one state on takes up the notes there: every run from it shares what was read
    before, and every id handed out before is the same in each, as the cards and effects that hold it are. */
class duel_reads {
  public:
    /** Note from now on: wrap the duel's Lua functions that hand out field ids or pile places, the first time, so
        that each call is noted, then drop the notes so far and keep the count of field ids handed out. */
    void watch(duel &owner);

    /** Whether a script was handed a field id since the notes began, or the id of an effect, which comes from the
        same count. */
    bool field_ids = false;
    /** The piles whose order a script read since the notes began, as a mask of LOCATION_HAND, LOCATION_GRAVE,
        LOCATION_REMOVED and LOCATION_EXTRA. */
    uint32_t piles = 0;
    /** The first field id handed out since the notes began: an id below it is one every run from there holds alike. */
    uint32_t since = 0;
    /** Whether the duel's Lua functions are wrapped. */
    bool watching = false;
};
