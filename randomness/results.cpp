// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../ocgapi.h"
#include "../card.h"
#include "../duel.h"

#include <algorithm>
#include <iterator>
#include <new>

namespace {
// Takes the next result of a queue for a draw in [low, high]; one outside it means the queue was meant for other
// draws, so the queue is dropped.
bool take(std::deque<int32_t> &queue, int32_t low, int32_t high, int32_t &result, bool &refused) {
    const auto candidate = queue.front();
    queue.pop_front();
    if (candidate >= low && candidate <= high) {
        result = candidate;
        return true;
    }
    refused = true;
    queue.clear();
    return false;
}

// Gives an order the ids of the cards a shuffle moves: a card that is not among them stands for a copy that is. The
// order is empty when it does not fit them.
std::vector<uint32_t> fitted(std::vector<uint32_t> order, std::vector<const card *> moved) {
    if (order.size() != moved.size())
        return {};
    const auto place = [](auto &cards, auto fits) { return std::find_if(cards.begin(), cards.end(), fits); };
    std::vector<uint32_t *> others;
    for (auto &id : order) {
        const auto found = place(moved, [&](const card *pcard) { return pcard->cardid == id; });
        if (found == moved.end())
            others.push_back(&id);
        else
            moved.erase(found);
    }
    for (auto *id : others) {
        const auto copy = place(moved, [&](const card *pcard) {
            return std::any_of(pcard->pduel->cards.begin(), pcard->pduel->cards.end(), [&](const card *other) {
                return other->cardid == *id && other->data.code == pcard->data.code;
            });
        });
        if (copy == moved.end())
            return {};
        *id = (*copy)->cardid;
        moved.erase(copy);
    }
    return order;
}
}

int32_t duel_random_results::next(duel &owner, int32_t low, int32_t high) {
    return next_or(owner, low, high, -1);
}

int32_t duel_random_results::next_or(duel &owner, int32_t low, int32_t high, int32_t otherwise) {
    if (fixed_shuffles && shuffles_ > 0)
        return low;
    int32_t result = 0;
    bool was_forced = false;
    const bool chance = shuffles_ == 0;
    auto *own = kind_ == OCG_DRAW_COIN ? &coins : kind_ == OCG_DRAW_DIE ? &dice : nullptr;
    if (chance && !chances.empty())
        was_forced = take(chances, low, high, result, refused);
    else if (chance && own && !own->empty())
        was_forced = take(*own, low, high, result, refused);
    else if (!forced.empty())
        was_forced = take(forced, low, high, result, refused);
    if (!was_forced && otherwise >= low && otherwise <= high) {
        result = otherwise;
    } else if (!was_forced) {
        drawing_ = true;
        result = owner.get_next_integer(low, high);
        drawing_ = false;
    }
    if (recording)
        recorded.push_back({low, high, result, static_cast<uint32_t>(was_forced), static_cast<uint32_t>(chance), kind_});
    return result;
}

bool duel_random_results::named(const card_set &from, uint32_t place) const {
    for (std::size_t index = 0; index < cards.size() && index < places.size(); ++index) {
        if (places[index] != place)
            continue;
        for (auto *pcard : from)
            if (pcard->data.code == cards[index] || (pcard->data.alias && pcard->data.alias == cards[index]))
                return true;
    }
    return false;
}

bool duel_random_results::keeps(const card_set &from, uint32_t place) {
    const auto count = std::min(cards.size(), places.size());
    bool any = false;
    for (std::size_t index = 0; index < count && !any; ++index)
        any = places[index] == place && cards[index] == 0;
    if (!any)
        return false;
    for (std::size_t index = 0; index < cards.size() && index < places.size();) {
        if (places[index] != place) {
            ++index;
            continue;
        }
        const auto code = cards[index];
        bool held = false;
        for (auto *pcard : from)
            held = held || (code != 0 && (pcard->data.code == code || (pcard->data.alias && pcard->data.alias == code)));
        if (held)
            return false;
        cards.erase(cards.begin() + static_cast<std::ptrdiff_t>(index));
        places.erase(places.begin() + static_cast<std::ptrdiff_t>(index));
        if (code == 0)
            return true;
    }
    return false;
}

int32_t duel_random_results::pick(duel &owner, const card_set &from, const card_set &taken, uint32_t deck, uint32_t kind) {
    const auto high = static_cast<int32_t>(from.size()) - 1;
    // A chance result forced by number is a replay's, which picks as the run it replays did.
    if (chances.empty() && shuffles_ == 0) {
        for (auto queued = card_ids.begin(); !deck && queued != card_ids.end(); ++queued) {
            int32_t place = 0;
            for (auto *pcard : from) {
                if (pcard->cardid == *queued && !taken.count(pcard)) {
                    card_ids.erase(queued);
                    if (recording)
                        recorded.push_back({0, high, place, 1, 1, kind});
                    return place;
                }
                ++place;
            }
        }
        for (auto queued = cards.begin(); queued != cards.end(); ++queued) {
            const auto index = static_cast<std::size_t>(queued - cards.begin());
            const auto where = index < places.size() ? places[index] : 0;
            if (deck && where != deck)
                continue;
            int32_t place = 0;
            for (auto *pcard : from) {
                const auto named = pcard->data.code == *queued || (pcard->data.alias && pcard->data.alias == *queued);
                const auto there = deck || where == 0 ||
                                   where == ((static_cast<uint32_t>(pcard->current.controler) << 16) |
                                             pcard->current.location);
                if (named && there && !taken.count(pcard)) {
                    if (index < places.size())
                        places.erase(places.begin() + static_cast<std::ptrdiff_t>(index));
                    cards.erase(queued);
                    if (recording)
                        recorded.push_back({0, high, place, 1, 1, kind});
                    return place;
                }
                ++place;
            }
        }
    }
    const drawing scope(*this, OCG_DRAW_CARD);
    return owner.get_next_integer(0, high);
}

void duel_random_results::arrange(card *const *moved, int32_t count, const uint8_t *zones) {
    if (fixed_shuffles || !forced.empty() || (orders.empty() && last_orders.empty()))
        return;
    std::vector<uint32_t> held;
    std::transform(moved, moved + count, std::back_inserter(held), [](const card *pcard) { return pcard->cardid; });
    const auto *order = take_order({moved, moved + count}, held);
    if (!order)
        return;
    for (int32_t draw = 0; draw < count - 1; ++draw) {
        const auto place = zones ? count - 1 - draw : draw;
        // Each place of set cards stands for a zone, and their order goes by ascending zone.
        const auto rank =
            zones ? std::count_if(zones, zones + count, [&](uint8_t zone) { return zone < zones[place]; }) : place;
        const auto wanted = std::find(held.begin(), held.end(), *(order->begin() + rank));
        forced.push_back(static_cast<int32_t>(wanted - held.begin()));
        std::iter_swap(held.begin() + place, wanted);
    }
}

const std::vector<uint32_t> *duel_random_results::take_order(const std::vector<const card *> &moved,
                                                             const std::vector<uint32_t> &ids) {
    const auto fits = [&](const std::vector<uint32_t> &order) {
        return std::is_permutation(order.begin(), order.end(), ids.begin(), ids.end());
    };
    const auto shares = [&](const std::vector<uint32_t> &order) {
        return std::find_first_of(order.begin(), order.end(), ids.begin(), ids.end()) != order.end();
    };
    const auto fits_copies = [&](const std::vector<uint32_t> &order) { return !fitted(order, moved).empty(); };
    auto found = std::find_if(orders.begin(), orders.end(), fits);
    if (found == orders.end()) {
        const auto last = std::find_if(last_orders.begin(), last_orders.end(), fits);
        if (last != last_orders.end())
            return &*last;
        found = std::find_if(orders.begin(), orders.end(), fits_copies);
        if (found == orders.end())
            return nullptr;
    }
    last_orders.erase(std::remove_if(last_orders.begin(), last_orders.end(), shares), last_orders.end());
    last_orders.push_back(fitted(*found, moved));
    orders.erase(std::remove_if(orders.begin(), found, shares), std::next(found));
    return &last_orders.back();
}

int OCG_DuelForceRandomResults(OCG_Duel ocg_duel, const int32_t *results, uint32_t count) {
    if (!ocg_duel || (count && !results))
        return OCG_RANDOM_INVALID_ARGUMENT;
    auto &forced = static_cast<duel *>(ocg_duel)->random_results.forced;
    try {
        forced.insert(forced.end(), results, results + count);
    } catch (const std::bad_alloc &) {
        return OCG_RANDOM_ALLOCATION_FAILED;
    }
    return OCG_RANDOM_SUCCESS;
}

int OCG_DuelForceChanceResults(OCG_Duel ocg_duel, const int32_t *results, uint32_t count) {
    if (!ocg_duel || (count && !results))
        return OCG_RANDOM_INVALID_ARGUMENT;
    auto &chances = static_cast<duel *>(ocg_duel)->random_results.chances;
    try {
        chances.insert(chances.end(), results, results + count);
    } catch (const std::bad_alloc &) {
        return OCG_RANDOM_ALLOCATION_FAILED;
    }
    return OCG_RANDOM_SUCCESS;
}

namespace {
template <typename T>
int replaced(std::deque<T> &queue, const T *values, uint32_t count) {
    try {
        queue.assign(values, values + count);
    } catch (const std::bad_alloc &) {
        return OCG_RANDOM_ALLOCATION_FAILED;
    }
    return OCG_RANDOM_SUCCESS;
}
}

int OCG_DuelForceCoinResults(OCG_Duel ocg_duel, const int32_t *results, uint32_t count) {
    if (!ocg_duel || (count && !results))
        return OCG_RANDOM_INVALID_ARGUMENT;
    return replaced(static_cast<duel *>(ocg_duel)->random_results.coins, results, count);
}

int OCG_DuelForceDieResults(OCG_Duel ocg_duel, const int32_t *results, uint32_t count) {
    if (!ocg_duel || (count && !results))
        return OCG_RANDOM_INVALID_ARGUMENT;
    return replaced(static_cast<duel *>(ocg_duel)->random_results.dice, results, count);
}

int OCG_DuelForceRandomCards(OCG_Duel ocg_duel, const uint32_t *codes, uint32_t count) {
    if (!ocg_duel || (count && !codes))
        return OCG_RANDOM_INVALID_ARGUMENT;
    static_cast<duel *>(ocg_duel)->random_results.places.clear();
    return replaced(static_cast<duel *>(ocg_duel)->random_results.cards, codes, count);
}

int OCG_DuelForceRandomCardsFrom(OCG_Duel ocg_duel, const uint32_t *codes, const uint32_t *places, uint32_t count) {
    if (!ocg_duel || (count && (!codes || !places)))
        return OCG_RANDOM_INVALID_ARGUMENT;
    auto &results = static_cast<duel *>(ocg_duel)->random_results;
    const auto status = replaced(results.cards, codes, count);
    return status == OCG_RANDOM_SUCCESS ? replaced(results.places, places, count) : status;
}

int OCG_DuelForceRandomCardIds(OCG_Duel ocg_duel, const uint32_t *ids, uint32_t count) {
    if (!ocg_duel || (count && !ids))
        return OCG_RANDOM_INVALID_ARGUMENT;
    return replaced(static_cast<duel *>(ocg_duel)->random_results.card_ids, ids, count);
}

int OCG_DuelForceShuffles(OCG_Duel ocg_duel, const uint32_t *cards, const uint32_t *sizes, uint32_t count) {
    if (!ocg_duel || (count && (!cards || !sizes)))
        return OCG_RANDOM_INVALID_ARGUMENT;
    auto &results = static_cast<duel *>(ocg_duel)->random_results;
    auto &orders = results.orders;
    if (!count)
        results.last_orders.clear();
    try {
        orders.clear();
        for (uint32_t index = 0; index < count; ++index) {
            orders.emplace_back(cards, cards + sizes[index]);
            cards += sizes[index];
        }
    } catch (const std::bad_alloc &) {
        return OCG_RANDOM_ALLOCATION_FAILED;
    }
    return OCG_RANDOM_SUCCESS;
}

int OCG_DuelRecordRandomResults(OCG_Duel ocg_duel) {
    if (!ocg_duel)
        return OCG_RANDOM_INVALID_ARGUMENT;
    static_cast<duel *>(ocg_duel)->random_results.recording = true;
    return OCG_RANDOM_SUCCESS;
}

int OCG_DuelGetRandomResults(OCG_Duel ocg_duel, OCG_RandomResult *output, uint32_t capacity, uint32_t *count) {
    if (!ocg_duel || !count || (capacity && !output))
        return OCG_RANDOM_INVALID_ARGUMENT;
    const auto &results = static_cast<duel *>(ocg_duel)->random_results;
    const auto &recorded = results.recorded;
    *count = static_cast<uint32_t>(recorded.size());
    std::copy_n(recorded.begin(), std::min<std::size_t>(capacity, recorded.size()), output);
    return results.refused ? OCG_RANDOM_REFUSED : OCG_RANDOM_SUCCESS;
}
