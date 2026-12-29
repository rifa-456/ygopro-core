// SPDX-License-Identifier: AGPL-3.0-or-later
#include "clone/graph/copy.h"
#include "clone/persistence/api.h"
#include "support/duel_fixture.h"

#include "interpreter.h"
#include "lua.h"
#include "lauxlib.h"

#include <algorithm>
#include <array>
#include <string>

using namespace ocg::test;

namespace {
constexpr uint32_t not_in_deck = 100000001;

// Bottom card first, as list_main stores them.
std::vector<uint32_t> deck_codes(duel &d, uint8_t player) {
    std::vector<uint32_t> codes;
    for (const auto *pcard : d.game_field->player[player].list_main)
        codes.push_back(pcard->data.code);
    return codes;
}

uint32_t top(duel &d, uint8_t player, std::size_t depth = 0) {
    const auto &deck = d.game_field->player[player].list_main;
    return deck[deck.size() - 1 - depth]->data.code;
}

std::vector<uint32_t> hand_codes(duel &d, uint8_t player) {
    std::vector<uint32_t> codes;
    for (const auto *pcard : d.game_field->player[player].list_hand)
        codes.push_back(pcard->data.code);
    std::sort(codes.begin(), codes.end());
    return codes;
}

// Names the cards the next reads of player's deck find, top first; 0 for a card the host does not know.
void name(duel &d, uint8_t player, const std::vector<uint32_t> &codes) {
    const std::vector<uint32_t> places(codes.size(), (static_cast<uint32_t>(player) << 16) | LOCATION_DECK);
    require(OCG_DuelForceRandomCardsFrom(&d, codes.data(), places.data(), static_cast<uint32_t>(codes.size())) ==
                OCG_RANDOM_SUCCESS,
            "cards not named");
}

DuelPtr drawing(Host &host) {
    auto source = setup(host, not_in_deck);
    require(OCG_DuelDrawDeckTops(source.get(), 1) == OCG_RANDOM_SUCCESS, "drawing not set");
    return source;
}

// Groups the top count cards of player's deck, as excavating cards do.
void read_top(duel &d, uint8_t player, int count) {
    const auto chunk = "Duel.GetDecktopGroup(" + std::to_string(player) + "," + std::to_string(count) + ")";
    require(OCG_LoadScript(&d, chunk.data(), static_cast<uint32_t>(chunk.size()), "read_top") != 0, "read failed");
    // The query leaves the duel at its decision; loading the chunk only cleared the status that says so.
    d.last_status = OCG_DUEL_STATUS_AWAITING;
}

// Moves the top card of player's deck to the hand, as a draw does after its read.
void take_top(duel &d, uint8_t player) {
    d.game_field->move_card(player, d.game_field->player[player].list_main.back(), LOCATION_HAND, 0);
}

// The opening hands are drawn like any other read, so the cards named before the duel starts are the hand.
void opening_hand(Host &host) {
    std::vector<uint32_t> wanted;
    auto source = setup(host, not_in_deck, 2, [&](duel &d) {
        const auto deck = deck_codes(d, 0);
        wanted = {deck[0], deck[2]};
        OCG_DuelDrawDeckTops(&d, 1);
        name(d, 0, wanted);
    });
    std::sort(wanted.begin(), wanted.end());
    auto hand = hand_codes(*source, 0);
    hand.erase(std::remove(hand.begin(), hand.end(), not_in_deck), hand.end());
    require(hand == wanted, "the opening hand is not the named cards");
}

// The cards a duel drew from its decks because they were named, as OCG_DRAW_NAMED draws.
std::size_t card_draws(duel &d) {
    return static_cast<std::size_t>(std::count_if(d.random_results.recorded.begin(), d.random_results.recorded.end(),
                                                  [](const OCG_RandomResult &draw) { return draw.kind == OCG_DRAW_NAMED; }));
}

// A read draws a card the host names from the deck as a recorded pick, and the card keeps its place: a second read of
// it draws nothing, and a name left over waits for the next card read.
void drawn(Host &host) {
    auto source = drawing(host);
    const auto deck = deck_codes(*source, 0);
    require(OCG_DuelDrawDeckTops(nullptr, 1) == OCG_RANDOM_INVALID_ARGUMENT, "no duel accepted");
    OCG_DuelRecordRandomResults(source.get());
    name(*source, 0, {not_in_deck, deck[3], deck[0], deck[5]});
    read_top(*source, 0, 2);
    require(top(*source, 0) == deck[3] && top(*source, 0, 1) == deck[0], "the named cards not drawn in order");
    require(card_draws(*source) == 2, "each draw not recorded as one pick");
    read_top(*source, 0, 2);
    require(top(*source, 0) == deck[3] && top(*source, 0, 1) == deck[0] && card_draws(*source) == 2,
            "a drawn card drawn again");
    read_top(*source, 0, 3);
    require(top(*source, 0, 2) == deck[5] && card_draws(*source) == 3, "the name left over not given to the next card");
}

// The cards a look showed and a shuffle put back are forgotten: the next read finds the card the host names next, not
// one of them, as after a card that shows the deck's top three, takes one and shuffles the others back.
void looked_then_shuffled(Host &host) {
    auto source = drawing(host);
    const auto deck = deck_codes(*source, 0);
    name(*source, 0, {deck[0], deck[2], deck[4], deck[6]});
    read_top(*source, 0, 3);
    require(top(*source, 0) == deck[0] && top(*source, 0, 1) == deck[2] && top(*source, 0, 2) == deck[4],
            "the named cards not shown");
    take_top(*source, 0);
    source->game_field->shuffle(0, LOCATION_DECK);
    require(source->forced_deck_top.seen[0].empty(), "a shuffle kept the cards a look drew");
    read_top(*source, 0, 1);
    require(top(*source, 0) == deck[6], "the read after the shuffle found a card the look showed");
}

// The card a read takes is forgotten with it, and the next read draws the next card named.
void taken(Host &host) {
    auto source = drawing(host);
    const auto deck = deck_codes(*source, 0);
    name(*source, 0, {deck[0], deck[2]});
    source->forced_deck_top.prepare(*source->game_field, 0, 1);
    take_top(*source, 0);
    require(source->forced_deck_top.seen[0].empty(), "the taken card not forgotten");
    read_top(*source, 0, 1);
    require(top(*source, 0) == deck[2], "the next named card not drawn");
}

// A card moved to the bottom is forgotten, and the card under it is the new top: a read draws that one.
void moved_to_bottom(Host &host) {
    auto source = drawing(host);
    const auto deck = deck_codes(*source, 0);
    name(*source, 0, {deck[0], deck[2]});
    read_top(*source, 0, 2);
    auto *first = source->game_field->player[0].list_main.back();
    source->game_field->move_card(0, first, LOCATION_DECK, 1);
    require(source->game_field->player[0].list_main.front() == first, "card not moved to the bottom");
    require(source->forced_deck_top.seen[0].size() == 1, "the moved card not forgotten");
    read_top(*source, 0, 1);
    require(top(*source, 0) == deck[2], "the card under the moved one is not the top");
}

// A card found by its alias, as an alternate artwork stands for the card it shows.
void alias(Host &host) {
    auto aliased = host;
    const auto deck = deck_codes(*setup(host, not_in_deck), 0);
    const uint32_t original = 999999999;
    aliased.definitions[deck[3]].alias = original;
    auto source = drawing(aliased);
    name(*source, 0, {original});
    read_top(*source, 0, 1);
    require(top(*source, 0) == deck[3], "the card with the alias not drawn");
}

// A card the game puts on top of a deck is read before the cards an earlier look drew, which stay under it.
void put_on_top(Host &host) {
    auto source = drawing(host);
    const auto deck = deck_codes(*source, 0);
    name(*source, 0, {deck[2]});
    read_top(*source, 0, 1);
    auto &main = source->game_field->player[0].list_main;
    auto *looked = main.back();
    auto *returned = main[0];
    source->game_field->move_card(0, returned, LOCATION_HAND, 0);
    source->game_field->move_card(0, returned, LOCATION_DECK, 0);
    require(main.back() == returned, "card not put on top");
    read_top(*source, 0, 2);
    require(main.back() == returned && main[main.size() - 2] == looked, "a read moved the card put on top");
}

// Clones, snapshots and checkpoints carry the cards a read drew.
void carried(Host &host) {
    auto source = drawing(host);
    const auto deck = deck_codes(*source, 0);
    name(*source, 0, {deck[0], deck[1]});
    read_top(*source, 0, 1);
    auto copy = clone(*source, host);
    auto loaded = ocg::persistence::load(ocg::persistence::save(*source), callbacks(host));
    OCG_Checkpoint checkpoint = nullptr;
    require(OCG_CreateCheckpoint(&checkpoint, source.get()) == OCG_CHECKPOINT_SUCCESS, "capture failed");
    read_top(*source, 0, 2);
    require(OCG_RestoreCheckpoint(source.get(), checkpoint) == OCG_CHECKPOINT_SUCCESS, "restore failed");
    OCG_DestroyCheckpoint(checkpoint);
    for (auto *d : {source.get(), copy.get(), loaded.get()}) {
        require(d->forced_deck_top.seen[0].size() == 1, "the card drawn not carried");
        read_top(*d, 0, 2);
        require(top(*d, 0) == deck[0] && top(*d, 0, 1) == deck[1], "the drawn card or the name left not carried");
    }
}

// A card forced with where it is to be taken from is drawn only from there: one named from the other player's deck is
// passed over for the next.
void drawn_from(Host &host) {
    auto source = setup(host, not_in_deck);
    const auto deck = deck_codes(*source, 0);
    OCG_DuelDrawDeckTops(source.get(), 1);
    const std::array<uint32_t, 2> named{deck[0], deck[2]};
    const std::array<uint32_t, 2> places{(1u << 16) | LOCATION_DECK, LOCATION_DECK};
    require(OCG_DuelForceRandomCardsFrom(source.get(), named.data(), places.data(), 2) == OCG_RANDOM_SUCCESS,
            "cards not forced");
    read_top(*source, 0, 1);
    require(top(*source, 0) == deck[2], "a card named from another place drawn");
    require(OCG_DuelForceRandomCardsFrom(source.get(), named.data(), nullptr, 2) == OCG_RANDOM_INVALID_ARGUMENT,
            "no places accepted");
}

// A card named from anywhere, as a log's activation names one, is no card from the deck's top: the read keeps the card
// there, recorded as a kept draw.
void kept(Host &host) {
    auto source = setup(host, not_in_deck);
    const auto deck = deck_codes(*source, 0);
    OCG_DuelDrawDeckTops(source.get(), 1);
    OCG_DuelRecordRandomResults(source.get());
    const auto there = top(*source, 0);
    const std::array<uint32_t, 1> named{deck[0]};
    OCG_DuelForceRandomCards(source.get(), named.data(), 1);
    read_top(*source, 0, 1);
    require(top(*source, 0) == there, "a card named from anywhere drawn from the deck");
    require(source->random_results.recorded.size() == 1 && source->random_results.recorded[0].kind == OCG_DRAW_KEPT,
            "the card kept not recorded");
}

// A script's check of whether an effect could be activated reads no card: a look at the deck's top inside one draws,
// records and fixes nothing, so the read the effect makes when it runs takes the card the host names.
void checked(Host &host) {
    auto source = setup(host, not_in_deck);
    const auto deck = deck_codes(*source, 0);
    OCG_DuelDrawDeckTops(source.get(), 1);
    OCG_DuelRecordRandomResults(source.get());
    const auto there = top(*source, 0);
    const auto named = *std::find_if(deck.begin(), deck.end(), [&](uint32_t code) { return code != there; });
    const std::array<uint32_t, 1> codes{named};
    const std::array<uint32_t, 1> places{LOCATION_DECK};
    require(OCG_DuelForceRandomCardsFrom(source.get(), codes.data(), places.data(), 1) == OCG_RANDOM_SUCCESS,
            "cards not forced");
    const std::string chunk = "deck_top_check = function() return #Duel.GetDecktopGroup(0, 3) == 3 end";
    require(OCG_LoadScript(source.get(), chunk.data(), static_cast<uint32_t>(chunk.size()), "check") != 0,
            "check not loaded");
    source->last_status = OCG_DUEL_STATUS_AWAITING;
    auto *state = source->lua->lua_state;
    lua_getglobal(state, "deck_top_check");
    const auto check = luaL_ref(state, LUA_REGISTRYINDEX);
    require(source->lua->check_condition(check, 0), "the check failed");
    luaL_unref(state, LUA_REGISTRYINDEX, check);
    require(top(*source, 0) == there && source->random_results.recorded.empty(),
            "a check drew a card");
    read_top(*source, 0, 1);
    require(top(*source, 0) == named, "the read after a check did not take the named card");
}

// A 0 queued from a deck stands for a position whose card the host does not know: the reads take the cards queued
// from that deck in order, one per position from its top, the 0 keeping the card already there.
void kept_by_position(Host &host) {
    auto source = setup(host, not_in_deck);
    const auto deck = deck_codes(*source, 0);
    OCG_DuelDrawDeckTops(source.get(), 1);
    OCG_DuelRecordRandomResults(source.get());
    const auto there = top(*source, 0);
    std::vector<uint32_t> others;
    for (const auto code : deck)
        if (code != there && std::find(others.begin(), others.end(), code) == others.end())
            others.push_back(code);
    require(others.size() >= 2, "the deck has too few different cards");
    const std::array<uint32_t, 3> named{0, others[0], others[1]};
    const std::array<uint32_t, 3> places{LOCATION_DECK, LOCATION_DECK, LOCATION_DECK};
    require(OCG_DuelForceRandomCardsFrom(source.get(), named.data(), places.data(), 3) == OCG_RANDOM_SUCCESS,
            "cards not forced");
    read_top(*source, 0, 3);
    require(top(*source, 0) == there && top(*source, 0, 1) == others[0] && top(*source, 0, 2) == others[1],
            "the reads did not take the queued cards by position");
    const auto &recorded = source->random_results.recorded;
    require(recorded.size() == 3 && recorded[0].kind == OCG_DRAW_KEPT && recorded[1].kind == OCG_DRAW_NAMED,
            "the kept position not recorded as kept");
}

// A run's draws replayed as chance results draw the same cards; without drawing set, a read draws nothing.
void replayed(Host &host) {
    auto source = setup(host, not_in_deck);
    OCG_DuelDrawDeckTops(source.get(), 1);
    OCG_DuelRecordRandomResults(source.get());
    auto copy = clone(*source, host);
    read_top(*source, 0, 3);
    std::vector<int32_t> results;
    for (const auto &draw : source->random_results.recorded)
        results.push_back(draw.result);
    require(results.size() == 3, "each card read not drawn");
    require(OCG_DuelForceChanceResults(copy.get(), results.data(), 3) == OCG_RANDOM_SUCCESS, "results not forced");
    read_top(*copy, 0, 3);
    for (std::size_t depth = 0; depth < 3; ++depth)
        require(top(*copy, 0, depth) == top(*source, 0, depth), "a replay drew another card");
    auto plain = setup(host, not_in_deck);
    OCG_DuelRecordRandomResults(plain.get());
    read_top(*plain, 0, 3);
    require(card_draws(*plain) == 0, "a read drew without drawing set");
}

std::vector<uint32_t> deck_ids(duel &d, uint8_t player) {
    std::vector<uint32_t> ids;
    for (const auto *pcard : d.game_field->player[player].list_main)
        ids.push_back(pcard->cardid);
    return ids;
}

// With drawing set, a shuffle draws nothing and the deck settles in one fixed order of its cards: decks holding the
// same cards in other orders, shuffled other numbers of times, end alike, and the duel's random state stays as it was.
void fixed_order(Host &host) {
    auto source = setup(host, not_in_deck);
    OCG_DuelDrawDeckTops(source.get(), 1);
    OCG_DuelRecordRandomResults(source.get());
    auto copy = clone(*source, host);
    auto unshuffled = clone(*source, host);
    auto &deck = copy->game_field->player[0].list_main;
    std::reverse(deck.begin(), deck.end());
    copy->game_field->reset_sequence(0, LOCATION_DECK);
    source->game_field->shuffle(0, LOCATION_DECK);
    copy->game_field->shuffle(0, LOCATION_DECK);
    copy->game_field->shuffle(0, LOCATION_DECK);
    require(deck_ids(*source, 0) == deck_ids(*copy, 0), "two shuffled decks of the same cards differ");
    require(deck_ids(*source, 0) != deck_ids(*unshuffled, 0), "a shuffle left the deck in its order");
    require(source->random_results.recorded.empty(), "a shuffle recorded a draw");
    require(source->get_next_integer(0, 1000000) == unshuffled->get_next_integer(0, 1000000),
            "a shuffle moved the random state");
    auto plain = setup(host, not_in_deck);
    auto plain_copy = clone(*plain, host);
    plain->game_field->shuffle(0, LOCATION_DECK);
    require(plain->get_next_integer(0, 1000000) != plain_copy->get_next_integer(0, 1000000),
            "a shuffle without drawing set drew nothing");
}

// With drawing set, each card that leaves a deck is listed by its id; the list survives a copy and a save.
void departed(Host &host) {
    auto source = setup(host, not_in_deck);
    OCG_DuelDrawDeckTops(source.get(), 1);
    const auto leaving = source->game_field->player[0].list_main.back()->cardid;
    take_top(*source, 0);
    require(source->forced_deck_top.departed[0] == std::vector<uint32_t>{leaving} &&
                source->forced_deck_top.departed[1].empty(),
            "the card that left the deck not listed");
    source->game_field->shuffle(0, LOCATION_DECK);
    source->forced_deck_top.sorting[1] = true;
    auto copy = clone(*source, host);
    auto loaded = ocg::persistence::load(ocg::persistence::save(*source), callbacks(host));
    for (auto *d : {copy.get(), loaded.get()})
        require(d->forced_deck_top.departed[0] == source->forced_deck_top.departed[0] &&
                    d->forced_deck_top.sorting[1] && d->random_results.fixed_shuffles,
                "departures, a sort under way or fixed shuffles not carried");
    auto plain = setup(host, not_in_deck);
    take_top(*plain, 0);
    require(plain->forced_deck_top.departed[0].empty(), "a card listed without drawing set");
}

// A card that a swap of the deck and the graveyard sends away is forgotten: put back on the deck, it is drawn like any
// other, though the one card that was in the graveyard made a deck too small to shuffle.
void swapped_with_the_graveyard(Host &host) {
    auto source = drawing(host);
    const auto deck = deck_codes(*source, 0);
    const auto buried = source->game_field->player[0].list_grave.front()->data.code;
    name(*source, 0, {deck[1]});
    read_top(*source, 0, 1);
    auto *looked = source->game_field->player[0].list_main.back();
    source->game_field->swap_deck_and_grave(0);
    require(source->forced_deck_top.departed[0].size() == deck.size(), "the cards swapped away not listed");
    source->game_field->move_card(0, looked, LOCATION_DECK, 0);
    name(*source, 0, {buried});
    read_top(*source, 0, 1);
    require(top(*source, 0) == buried, "a card back from the graveyard kept as if a read had drawn it there");
}

// Partners of a tag duel have a deck each. Each is dealt the cards named for them, though both decks hold them all, and
// a name left over is not given to the other. A shuffle of one's deck keeps what a look showed of the other's, and an
// effect that takes a card of the one who rests has it forgotten.
void partners(Host &host) {
    std::vector<uint32_t> deck;
    auto source = setup(host, not_in_deck, 2, [&](duel &d) {
        deck = deck_codes(d, 0);
        for (uint8_t team = 0; team < 2; ++team)
            for (const auto code : deck) {
                OCG_NewCardInfo card{};
                card.team = card.con = team;
                card.duelist = 1;
                card.code = code;
                card.loc = LOCATION_DECK;
                OCG_DuelNewCard(&d, &card);
            }
        OCG_DuelDrawDeckTops(&d, 1);
        constexpr uint32_t resting = (2u << 16) | LOCATION_DECK;
        const std::array<uint32_t, 5> named{deck[0], deck[2], deck[4], deck[1], deck[3]};
        const std::array<uint32_t, 5> places{resting, resting, resting, LOCATION_DECK, LOCATION_DECK};
        require(OCG_DuelForceRandomCardsFrom(&d, named.data(), places.data(), 5) == OCG_RANDOM_SUCCESS,
                "cards not named");
    });
    auto &side = source->game_field->player[0];
    const auto &hand = side.extra_lists_hand.front();
    require(hand[0]->data.code == deck[0] && hand[1]->data.code == deck[2], "the resting hand is not the named cards");
    const auto held = hand_codes(*source, 0);
    require(std::count(held.begin(), held.end(), deck[1]) && std::count(held.begin(), held.end(), deck[3]),
            "the hand of the partner who plays is not the named cards");
    require(source->forced_deck_top.seen[0].empty(), "the cards dealt not forgotten");
    name(*source, 0, {deck[5], deck[4]});
    read_top(*source, 0, 2);
    const std::vector<card *> looked(side.list_main.end() - 2, side.list_main.end());
    require(looked[1]->data.code == deck[5] && looked[0]->data.code == deck[4], "the named cards not shown");
    source->game_field->tag_swap(0);
    read_top(*source, 0, 1);
    require(source->forced_deck_top.seen[0].size() == 3, "a look at one partner's deck not kept beside the other's");
    source->game_field->shuffle(0, LOCATION_DECK);
    require(source->forced_deck_top.seen[0] == std::vector<uint32_t>{looked[1]->cardid, looked[0]->cardid},
            "a shuffle forgot the cards seen of the resting partner's deck");
    source->game_field->move_card(0, looked[1], LOCATION_GRAVE, 0);
    require(source->forced_deck_top.seen[0] == std::vector<uint32_t>{looked[0]->cardid} &&
                source->forced_deck_top.departed[0].back() == looked[1]->cardid,
            "a card taken from the resting partner's deck not forgotten");
}
}

int main(int argc, char **argv) {
    try {
        require(argc == 3, "expected scripts and fixtures paths");
        Host host;
        host.scripts = argv[1];
        host.fixtures = argv[2];
        host.load_cards();
        opening_hand(host);
        drawn(host);
        looked_then_shuffled(host);
        taken(host);
        moved_to_bottom(host);
        alias(host);
        put_on_top(host);
        carried(host);
        drawn_from(host);
        kept(host);
        kept_by_position(host);
        checked(host);
        replayed(host);
        fixed_order(host);
        departed(host);
        swapped_with_the_graveyard(host);
        partners(host);
        require(host.errors.empty(), "script errors");
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
