// SPDX-License-Identifier: AGPL-3.0-or-later
#include "clone/persistence/api.h"
#include "support/duel_fixture.h"

#include <algorithm>
#include <numeric>
#include <string>

using namespace ocg::test;

namespace {
constexpr uint32_t not_in_deck = 100000001;

using Order = std::vector<uint32_t>;

card_vector &deck(duel &d, uint8_t player = 0) {
    return d.game_field->player[player].list_main;
}

// The ids of a pile's cards, first to last.
Order lying(const card_vector &pile) {
    Order ids;
    for (const auto *pcard : pile)
        ids.push_back(pcard->cardid);
    return ids;
}

// The ids of a pile's cards, last to first.
Order reversed(const card_vector &pile) {
    auto ids = lying(pile);
    std::reverse(ids.begin(), ids.end());
    return ids;
}

void force(duel &d, const std::vector<Order> &orders) {
    std::vector<uint32_t> cards, sizes;
    for (const auto &order : orders) {
        cards.insert(cards.end(), order.begin(), order.end());
        sizes.push_back(static_cast<uint32_t>(order.size()));
    }
    require(OCG_DuelForceShuffles(&d, cards.data(), sizes.data(), static_cast<uint32_t>(sizes.size())) ==
                OCG_RANDOM_SUCCESS,
            "orders refused");
}

void statuses(Host &host) {
    auto source = setup(host, not_in_deck);
    const uint32_t one = 1;
    require(OCG_DuelForceShuffles(nullptr, &one, &one, 1) == OCG_RANDOM_INVALID_ARGUMENT, "no duel accepted");
    require(OCG_DuelForceShuffles(source.get(), nullptr, &one, 1) == OCG_RANDOM_INVALID_ARGUMENT, "no cards accepted");
    require(OCG_DuelForceShuffles(source.get(), &one, nullptr, 1) == OCG_RANDOM_INVALID_ARGUMENT, "no sizes accepted");
    require(OCG_DuelForceShuffles(source.get(), nullptr, nullptr, 0) == OCG_RANDOM_SUCCESS, "no orders refused");
}

// A shuffle leaves a deck in the order given last, which may be given before the duel starts.
void ordered(Host &host) {
    Order wanted;
    auto source = setup(host, not_in_deck, 0, [&](duel &d) {
        wanted = reversed(deck(d));
        force(d, {lying(deck(d))});
        force(d, {wanted});
    });
    source->game_field->shuffle(0, LOCATION_DECK);
    require(lying(deck(*source)) == wanted, "the deck does not lie as ordered");
}

// An order tells two copies of a card apart: here they change places, and no other card moves.
void copies(Host &host) {
    auto source = setup(host, not_in_deck);
    auto &pile = deck(*source);
    source->game_field->move_card(0, source->game_field->player[0].list_grave.front(), LOCATION_DECK, 0);
    require(pile.front()->data.code == pile.back()->data.code, "the deck holds no two copies");
    auto wanted = lying(pile);
    std::swap(wanted.front(), wanted.back());
    force(*source, {wanted});
    source->game_field->shuffle(0, LOCATION_DECK);
    require(lying(pile) == wanted, "the copies did not change places");
}

// An order that names a card which is elsewhere fits a pile that holds a copy of it instead, but gives way to one that
// names the pile's own cards.
void other_copy(Host &host) {
    auto source = setup(host, not_in_deck);
    auto &pile = deck(*source);
    auto *elsewhere = source->game_field->player[0].list_grave.front();
    const auto copy = std::find_if(pile.begin(), pile.end(),
                                   [&](const card *pcard) { return pcard->data.code == elsewhere->data.code; });
    require(copy != pile.end(), "the deck holds no copy of the card elsewhere");
    const auto own = lying(pile), wanted = reversed(pile);
    auto named = wanted, unknown = wanted;
    std::replace(named.begin(), named.end(), (*copy)->cardid, elsewhere->cardid);
    std::replace(unknown.begin(), unknown.end(), (*copy)->cardid, 0U);
    force(*source, {unknown, named, own});
    source->game_field->shuffle(0, LOCATION_DECK);
    require(lying(pile) == own, "an order of copies went ahead of one of the deck's own cards");
    force(*source, {unknown, named});
    std::rotate(pile.begin(), pile.begin() + 1, pile.end());
    source->random_results.last_orders.clear();
    source->game_field->shuffle(0, LOCATION_DECK);
    require(lying(pile) == wanted, "the copy did not take the place of the card named");
}

// The draws that lead to an order are recorded as forced and not as chance, and lead another duel to it that was given
// no order.
void replayed(Host &host) {
    auto source = setup(host, not_in_deck);
    auto follower = clone(*source, host);
    const auto wanted = reversed(deck(*source));
    OCG_DuelRecordRandomResults(source.get());
    force(*source, {wanted});
    source->game_field->shuffle(0, LOCATION_DECK);
    std::vector<int32_t> results;
    for (const auto &draw : source->random_results.recorded) {
        require(draw.forced && !draw.chance, "a draw of an ordered shuffle recorded wrong");
        results.push_back(draw.result);
    }
    require(results.size() == wanted.size() - 1, "an ordered shuffle drew another number of results");
    OCG_DuelForceRandomResults(follower.get(), results.data(), static_cast<uint32_t>(results.size()));
    follower->game_field->shuffle(0, LOCATION_DECK);
    require(lying(deck(*follower)) == wanted, "the draws replayed led to another order");
}

// The face-up cards at the end of an Extra Deck are not shuffled, so its order does not list them. The deck's cards
// stand in for an Extra Deck's here, the last one face-up.
void extra_deck(Host &host) {
    auto source = setup(host, not_in_deck);
    auto &side = source->game_field->player[0];
    side.list_extra.swap(side.list_main);
    side.extra_p_count = 1;
    auto wanted = lying(side.list_extra);
    const auto face_up = wanted.back();
    wanted.pop_back();
    std::reverse(wanted.begin(), wanted.end());
    force(*source, {wanted});
    source->game_field->shuffle(0, LOCATION_EXTRA);
    wanted.push_back(face_up);
    require(lying(side.list_extra) == wanted, "the Extra Deck does not lie as ordered");
}

// Set cards come to lie in each order given, by ascending zone, although their zones do not ascend with their ids.
void set_cards(Host &host) {
    auto source = setup(host, not_in_deck);
    const auto &zones = source->game_field->player[0].list_mzone;
    Order wanted;
    for (const auto zone : std::vector<uint8_t>{4, 0, 3}) {
        auto *pcard = deck(*source).front();
        source->game_field->move_card(0, pcard, LOCATION_MZONE, zone);
        pcard->current.position = POS_FACEDOWN_DEFENSE;
        wanted.push_back(pcard->cardid);
    }
    // Once done, the function yields to the engine, which fails outside an effect.
    const std::string shuffle = "pcall(Duel.ShuffleSetCard, Duel.GetFieldGroup(0, LOCATION_MZONE, 0))";
    do {
        force(*source, {wanted});
        OCG_LoadScript(source.get(), shuffle.data(), static_cast<uint32_t>(shuffle.size()), "shuffle");
        require(lying({zones[0], zones[3], zones[4]}) == wanted, "the set cards do not lie as ordered");
    } while (std::next_permutation(wanted.begin(), wanted.end()));
}

// A shuffle takes the order of its own cards, whatever orders of other piles come before it.
void two_piles(Host &host) {
    auto source = setup(host, not_in_deck);
    const auto first = reversed(deck(*source, 0)), second = reversed(deck(*source, 1));
    force(*source, {second, first});
    source->game_field->shuffle(0, LOCATION_DECK);
    source->game_field->shuffle(1, LOCATION_DECK);
    require(lying(deck(*source, 0)) == first && lying(deck(*source, 1)) == second, "a deck took no order of its own");
}

// An order that lacks a card of the pile or repeats one is left alone, and the shuffle draws as it would without.
void unfit(Host &host) {
    auto source = setup(host, not_in_deck);
    auto plain = clone(*source, host);
    auto lacking = reversed(deck(*source)), repeating = lacking;
    lacking.pop_back();
    repeating.back() = repeating.front();
    force(*source, {lacking, repeating});
    for (auto *d : {source.get(), plain.get()})
        d->game_field->shuffle(0, LOCATION_DECK);
    require(lying(deck(*source)) == lying(deck(*plain)), "the shuffle drew otherwise");
    require(source->get_next_integer(0, 1000) == plain->get_next_integer(0, 1000), "random state differs");
    require(source->random_results.orders.size() == 2, "an order that does not fit was dropped");
}

// With no order left for it, a shuffle leaves its cards in the order taken last for them again, although another pile
// was shuffled in between.
void again(Host &host) {
    auto source = setup(host, not_in_deck);
    auto &pile = deck(*source);
    const auto wanted = reversed(pile);
    force(*source, {wanted, reversed(deck(*source, 1))});
    source->game_field->shuffle(0, LOCATION_DECK);
    source->game_field->shuffle(1, LOCATION_DECK);
    std::rotate(pile.begin(), pile.begin() + 3, pile.end());
    source->game_field->shuffle(0, LOCATION_DECK);
    require(lying(pile) == wanted, "the last order was not used again");
    OCG_DuelRecordRandomResults(source.get());
    source->game_field->move_card(0, pile.back(), LOCATION_HAND, 0);
    source->game_field->shuffle(0, LOCATION_DECK);
    require(!source->random_results.recorded.front().forced, "the last order was used for other cards");
}

// An order taken gives way to one that shares a card with it: the deck's cards were elsewhere in between.
void outdated(Host &host) {
    auto source = setup(host, not_in_deck);
    auto &pile = deck(*source);
    const auto whole = reversed(pile);
    const Order rest(whole.begin(), whole.end() - 1);
    auto *top = pile.front();
    require(top->cardid == whole.back(), "the deck's first card is not last in the order");
    force(*source, {whole, rest});
    source->game_field->shuffle(0, LOCATION_DECK);
    source->game_field->move_card(0, top, LOCATION_HAND, 0);
    source->game_field->shuffle(0, LOCATION_DECK);
    require(lying(pile) == rest, "the next order was not taken");
    source->game_field->move_card(0, top, LOCATION_DECK, 0);
    OCG_DuelRecordRandomResults(source.get());
    source->game_field->shuffle(0, LOCATION_DECK);
    require(!source->random_results.recorded.front().forced, "an outdated order was taken again");
}

// An order taken outlives a call that gives other orders. A call that gives none forgets it.
void forgotten(Host &host) {
    auto source = setup(host, not_in_deck);
    const auto &draws = source->random_results.recorded;
    OCG_DuelRecordRandomResults(source.get());
    force(*source, {reversed(deck(*source, 0))});
    source->game_field->shuffle(0, LOCATION_DECK);
    force(*source, {reversed(deck(*source, 1))});
    source->game_field->shuffle(0, LOCATION_DECK);
    require(draws.back().forced, "the last order was forgotten when others were given");
    force(*source, {});
    source->game_field->shuffle(0, LOCATION_DECK);
    require(!draws.back().forced, "the last order was not forgotten");
}

// The orders before the one taken that share a card with it are dropped. Those of other cards stay, and so do later
// ones of the same cards, for its next shuffles.
void dropped(Host &host) {
    auto source = setup(host, not_in_deck);
    const auto wanted = reversed(deck(*source, 0)), next = lying(deck(*source, 0)), other = reversed(deck(*source, 1));
    force(*source, {{wanted.begin() + 1, wanted.end()}, other, wanted, next});
    source->game_field->shuffle(0, LOCATION_DECK);
    require(lying(deck(*source)) == wanted, "a later order was not taken");
    require(source->random_results.orders == std::deque<Order>{other, next}, "the orders left are wrong");
    source->game_field->shuffle(0, LOCATION_DECK);
    require(lying(deck(*source)) == next, "the next shuffle did not take the next order");
}

// An Extra Deck whose cards are all face-up moves none in a shuffle, which takes an empty order, and takes it once.
void no_card(Host &host) {
    auto source = setup(host, not_in_deck);
    auto &side = source->game_field->player[0];
    side.list_extra.swap(side.list_main);
    side.extra_p_count = static_cast<uint32_t>(side.list_extra.size());
    const auto other = reversed(deck(*source, 1));
    force(*source, {{}, other});
    source->game_field->shuffle(0, LOCATION_EXTRA);
    require(source->random_results.orders == std::deque<Order>{other}, "the orders left are wrong");
}

// A hand of one card draws nothing and takes its order all the same, so an earlier order of that card is dropped.
void one_card(Host &host) {
    auto source = setup(host, not_in_deck);
    const auto hand = lying(source->game_field->player[0].list_hand);
    require(hand.size() == 1, "the fixture's hand is not one card");
    force(*source, {{hand.front(), deck(*source).front()->cardid}, hand});
    source->game_field->shuffle(0, LOCATION_HAND);
    require(source->random_results.orders.empty(), "the hand took no order");
}

// No order is taken while results are forced, as a replay forces them, nor while shuffles are fixed.
void unused(Host &host) {
    auto source = setup(host, not_in_deck);
    const auto before = lying(deck(*source));
    std::vector<int32_t> unmoved(before.size() - 1);
    std::iota(unmoved.begin(), unmoved.end(), 0);
    force(*source, {reversed(deck(*source))});
    OCG_DuelForceRandomResults(source.get(), unmoved.data(), static_cast<uint32_t>(unmoved.size()));
    source->game_field->shuffle(0, LOCATION_DECK);
    require(lying(deck(*source)) == before, "an order went ahead of forced results");
    OCG_DuelDrawDeckTops(source.get(), 1);
    source->game_field->shuffle(0, LOCATION_DECK);
    require(source->random_results.orders.size() == 1, "a fixed shuffle took an order");
}

// Clones, snapshots and checkpoints carry the orders left and the one taken last.
void carried(Host &host) {
    auto source = setup(host, not_in_deck);
    const auto last = reversed(deck(*source, 0)), left = reversed(deck(*source, 1));
    force(*source, {last, left});
    source->game_field->shuffle(0, LOCATION_DECK);
    std::rotate(deck(*source).begin(), deck(*source).begin() + 3, deck(*source).end());
    auto copy = clone(*source, host);
    auto loaded = ocg::persistence::load(ocg::persistence::save(*source), callbacks(host));
    OCG_Checkpoint checkpoint = nullptr;
    require(OCG_CreateCheckpoint(&checkpoint, source.get()) == OCG_CHECKPOINT_SUCCESS, "capture failed");
    source->game_field->shuffle(1, LOCATION_DECK);
    require(OCG_RestoreCheckpoint(source.get(), checkpoint) == OCG_CHECKPOINT_SUCCESS, "restore failed");
    OCG_DestroyCheckpoint(checkpoint);
    for (auto *d : {source.get(), copy.get(), loaded.get()}) {
        d->game_field->shuffle(0, LOCATION_DECK);
        d->game_field->shuffle(1, LOCATION_DECK);
        require(lying(deck(*d, 0)) == last, "the order taken last not carried");
        require(lying(deck(*d, 1)) == left, "the order left not carried");
    }
}
}

int main(int argc, char **argv) {
    try {
        require(argc == 3, "expected scripts and fixtures paths");
        Host host;
        host.scripts = argv[1];
        host.fixtures = argv[2];
        host.load_cards();
        statuses(host);
        ordered(host);
        copies(host);
        other_copy(host);
        replayed(host);
        extra_deck(host);
        set_cards(host);
        two_piles(host);
        unfit(host);
        again(host);
        outdated(host);
        forgotten(host);
        dropped(host);
        no_card(host);
        one_card(host);
        unused(host);
        carried(host);
        require(host.errors.empty(), "script errors");
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
