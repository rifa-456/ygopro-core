// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <vector>

class card;
class field;

/** The cards a deck gives from its top, drawn when they are read (YGO-Gym's fork).

    No player sees a deck's order until a card leaves its top or is shown, so every order that agrees with what was
    seen is the same game to both players, whatever the shuffles drew. With drawing set, a deck's order is therefore
    decided one card at a time: each read of a deck's top (a draw, a mill, a look at its top cards) draws the card of
    every position it reaches that no earlier read drew, from the unread cards at and below that position. A card the
    host names from that deck (OCG_DuelForceRandomCardsFrom) is picked; a read the host names nothing for finds the card
    already there, recorded as a kept draw. A replay forces both like any chance result. So a host that rebuilds a logged
    duel names, before each step, the cards its log shows the deck giving next, and a look the log shows nothing of
    leaves the deck as it was.

    A card a read drew keeps its place until it leaves the deck, moves away from the top inside it, or the deck is
    shuffled; it is then forgotten, so the cards a look showed and a shuffle put back are drawn again like any other.
    A shuffle draws nothing (duel_random_results::fixed_shuffles) and the deck then settles in one fixed order of its
    cards, so two runs that shuffled at other moments hold their unread cards alike. Every card that leaves a deck is
    listed for the host, which tells the cards its log names from those it does not. */
class duel_forced_deck_top {
  public:
    /** Before the duel reads the top count cards of player's deck, draw the card of each of those positions that no
        read drew yet. Nothing is drawn inside a script's check of whether an effect could be activated or a condition
        holds, which is hypothetical, nor with drawing unset. resting says that the deck is that of a tag duel's
        resting partner, put in play for this read: the host names its cards apart, with controller 2 or 3. */
    void prepare(field &owner, uint8_t player, uint32_t count, bool resting = false);
    /** The card left player's deck: it is forgotten and, with drawing set, listed as departed. */
    void leave(uint8_t player, const card *pcard);
    /** The card moved inside player's deck; anywhere but its top, it is forgotten. */
    void moved(uint8_t player, const card *pcard, bool to_top) noexcept;
    /** player's deck was shuffled, so every card a read drew from it is forgotten; those of the deck of a tag duel's
        resting partner are not. With drawing set, the deck is to be sorted into its fixed order when it next
        settles. */
    void release(const field &owner, uint8_t player) noexcept;
    /** Sort each deck shuffled since it last settled into its fixed order: by a mix of each card's id, which no move
        changes, so the order depends on which cards the deck holds and on nothing a run did. */
    void settle(field &owner);

    /** Per player, the ids (card::cardid) of the cards of the deck that a read drew and that are still where it found
        them, in a tag duel those of both partners' decks. */
    std::vector<uint32_t> seen[2];
    /** Whether a read of a deck's top draws its cards. */
    bool drawing = false;
    /** Per player, whether the deck was shuffled since it last settled while drawing was set. */
    bool sorting[2] = {false, false};
    /** Per player, the ids (card::cardid) of the cards that left the deck while drawing was set, first to last; the host
        reads and clears them. */
    std::vector<uint32_t> departed[2];
};
