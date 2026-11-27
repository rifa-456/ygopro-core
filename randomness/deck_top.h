// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <vector>

class card;
class field;

/** The cards each deck gives from its top, as the host forces them (YGO-Gym's fork).

    No player sees a deck's order until a card leaves its top or is shown, so every order that agrees with what was
    seen is the same game to both players, whatever the shuffles drew. The host queues, per player, the codes of the
    cards the deck gives from its top, in order. Before each read of a deck's top, every position read that holds no
    placed card takes the next code not placed yet, and the card with it moves there. A code is used up only when its
    card leaves the deck after a read of the top reached it; a card taken from elsewhere, as a search takes one, frees
    its code for another copy. When the deck is shuffled, or the card is moved away from the top inside the deck, the code
    is free again, so a look at the top that takes nothing leaves the order as it was. The deck also settles into that
    order before each step of the duel and after each shuffle, so a script that finds a card by its place in the deck
    before it reads the top, as excavating until a kind of card does, sees the order the reads will give.

    With drawing set, a read that reaches past the queued codes draws each further card from the cards at and below its
    place, as the shuffles could have put any of them there: a card the host names from that deck is picked, as a
    random pick forced by code, and any other read finds the card already there, recorded as a kept draw; a replay
    forces both like any chance result. So a host that rebuilds a logged duel gives each read the cards its log shows
    leaving the deck, step by step, and a look the log shows nothing of leaves the deck as it was. A drawn card keeps its
    place until it leaves, the deck is shuffled, or it moves away from the top, and is then forgotten.
    With drawing set, a shuffle also draws nothing (duel_random_results::fixed_shuffles) and the deck then settles in one
    fixed order of its cards, so two runs that shuffled at other moments or other times hold their unseen cards alike,
    and a read the host names nothing for finds the same card in each. Every card that leaves a deck is listed for the
    host, which tells the cards its log names from those it does not. */
class duel_forced_deck_top {
  public:
    /** Before the duel reads the top count cards of player's deck, give the queued codes to those cards in order: the
        first code still to give goes to the top card, the next to the card below, and so on. A card that has its code,
        or that code as its alias, takes it where it is, so a card put on top after the deck settled keeps its place;
        else the card the code was placed on moves there, or the copy nearest the top that holds no code, or one a later
        code holds, which that code then gives up. Code 0 takes the card already there. A code the deck does not hold
        stops a look and stays queued; when taking is set, the read takes the cards, so the code is counted as missing
        and dropped, and the card already there is read in its stead. With reading unset, as when the deck settles, the
        cards are placed but no read reaches them, as inside a script's check of whether an effect could be activated
        or a condition holds, which is hypothetical. */
    void prepare(field &owner, uint8_t player, uint32_t count, bool taking, bool reading = true);
    /** The card left player's deck. Its code is used up if a read of the top reached it; a card taken from anywhere
        else in the deck, as a search takes one, only frees its code for another copy, since the deck still gives that
        code from its top. With drawing set, the card is listed as departed. */
    void leave(uint8_t player, const card *pcard);
    /** The card with fieldid moved inside player's deck; anywhere but its top, the code placed on it is free again, or
        forgotten if a read drew it. */
    void moved(uint8_t player, uint32_t fieldid, bool to_top) noexcept;
    /** player's deck was shuffled, so every code placed on it is free again, and every code a read drew is forgotten.
        With drawing set, the deck is to be sorted into its fixed order when it next settles. */
    void release(uint8_t player) noexcept;
    /** Place every free code each player's deck holds, as a read of all of them that takes nothing would. A deck
        shuffled since it last settled is first sorted into its fixed order: by a mix of each card's id, which no move
        changes, so the order depends on which cards the deck holds and on nothing a run did. */
    void settle(field &owner);

    /** Placed on no card. Field ids start at 1. */
    static constexpr uint32_t not_placed = 0;
    /** Per player, the codes of the cards the deck has still to give from its top, first to last; 0 for any card. */
    std::vector<uint32_t> codes[2];
    /** Per player and code, the field id of the card the code is placed on, or not_placed. */
    std::vector<uint32_t> placed[2];
    /** Per player and code, whether a read of the deck's top reached the card it is placed on. */
    std::vector<uint8_t> read[2];
    /** Per player and code, whether a read drew it rather than the host queuing it. */
    std::vector<uint8_t> drawn[2];
    /** Per player, how many codes the deck did not hold when a read took its top. */
    uint32_t missing[2] = {0, 0};
    /** Whether a read past the queued codes draws its cards as random picks. */
    bool drawing = false;
    /** Per player, whether the deck was shuffled since it last settled while drawing was set. */
    bool sorting[2] = {false, false};
    /** Per player, the ids (card::cardid) of the cards that left the deck while drawing was set, first to last; the host
        reads and clears them. */
    std::vector<uint32_t> departed[2];

  private:
    /** Removes the code at entry of player's queue. */
    void erase(uint8_t player, std::size_t entry) noexcept;
};
