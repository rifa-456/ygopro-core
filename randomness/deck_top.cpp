// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../ocgapi.h"
#include "../duel.h"
#include "../field.h"
#include "../card.h"
#include "../interpreter.h"

#include <algorithm>
#include <iterator>

namespace {
// The place of a card in a shuffled deck's fixed order: SplitMix64's finalizer (Steele, Lea and Flood 2014) of its id, a
// bijection, so no two cards tie and the order looks shuffled though no draw made it.
uint64_t fixed_place(const card *pcard) {
    uint64_t mixed = pcard->cardid + 0x9E3779B97F4A7C15ULL;
    mixed = (mixed ^ (mixed >> 30)) * 0xBF58476D1CE4E5B9ULL;
    mixed = (mixed ^ (mixed >> 27)) * 0x94D049BB133111EBULL;
    return mixed ^ (mixed >> 31);
}

bool holds(const std::vector<uint32_t> &ids, const card *pcard) {
    return std::find(ids.begin(), ids.end(), pcard->cardid) != ids.end();
}

void forget(std::vector<uint32_t> &ids, const card *pcard) {
    ids.erase(std::remove(ids.begin(), ids.end(), pcard->cardid), ids.end());
}
}

void duel_forced_deck_top::prepare(field &owner, uint8_t player, uint32_t count, bool resting) {
    // A script's check sees the cards where they are, and draws, records and fixes none, so the read the effect makes
    // when it runs takes the cards the host names.
    if (player > 1 || !drawing || owner.pduel->lua->checking > 0)
        return;
    auto &deck = owner.player[player].list_main;
    auto &known = seen[player];
    auto &results = owner.pduel->random_results;
    const auto place = (static_cast<uint32_t>(resting ? player + 2 : player) << 16) | LOCATION_DECK;
    bool moved = false;
    for (std::size_t depth = 0; depth < count && depth < deck.size(); ++depth) {
        const auto top = deck.size() - 1 - depth;
        if (holds(known, deck[top]))
            continue;
        // The shuffles could have put any unread card at or below this position here.
        card_set below;
        for (std::size_t index = 0; index <= top; ++index)
            if (!holds(known, deck[index]))
                below.insert(deck[index]);
        int32_t chosen = 0;
        if (results.chances.empty() && !results.keeps(below, place) && results.named(below, place)) {
            chosen = results.pick(*owner.pduel, below, {}, place, OCG_DRAW_NAMED);
        } else {
            // Recorded, so that a replay finds the same card whatever order its deck is in.
            const auto here = static_cast<int32_t>(std::distance(below.begin(), below.find(deck[top])));
            const duel_random_results::drawing kept(results, OCG_DRAW_KEPT);
            chosen = results.next_or(*owner.pduel, 0, static_cast<int32_t>(below.size()) - 1, here);
        }
        auto *picked = *std::next(below.begin(), chosen);
        const auto found = static_cast<std::size_t>(std::find(deck.begin(), deck.end(), picked) - deck.begin());
        if (found != top) {
            std::swap(deck[found], deck[top]);
            moved = true;
        }
        known.push_back(picked->cardid);
    }
    if (moved)
        owner.reset_sequence(player, LOCATION_DECK);
}

void duel_forced_deck_top::leave(uint8_t player, const card *pcard) {
    if (player > 1)
        return;
    if (drawing)
        departed[player].push_back(pcard->cardid);
    forget(seen[player], pcard);
}

void duel_forced_deck_top::moved(uint8_t player, const card *pcard, bool to_top) noexcept {
    if (player > 1 || to_top)
        return;
    forget(seen[player], pcard);
}

void duel_forced_deck_top::release(const field &owner, uint8_t player) noexcept {
    if (player > 1)
        return;
    for (const auto *pcard : owner.player[player].list_main)
        forget(seen[player], pcard);
    if (drawing)
        sorting[player] = true;
}

void duel_forced_deck_top::settle(field &owner) {
    for (uint8_t player = 0; player < 2; ++player) {
        if (!sorting[player])
            continue;
        sorting[player] = false;
        auto &deck = owner.player[player].list_main;
        std::sort(deck.begin(), deck.end(),
                  [](const card *one, const card *other) { return fixed_place(one) < fixed_place(other); });
        owner.reset_sequence(player, LOCATION_DECK);
    }
}

int OCG_DuelDrawDeckTops(OCG_Duel ocg_duel, int enabled) {
    if (!ocg_duel)
        return OCG_RANDOM_INVALID_ARGUMENT;
    auto &target = *static_cast<duel *>(ocg_duel);
    target.forced_deck_top.drawing = enabled != 0;
    target.random_results.fixed_shuffles = enabled != 0;
    return OCG_RANDOM_SUCCESS;
}
