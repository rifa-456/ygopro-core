/*
 * Copyright (c) 2019, Dylam De La Torre, (DyXel)
 * Copyright (c) 2019-2025, Edoardo Lolletti (edo9300) <edoardo762@gmail.com>
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef OCGAPI_H
#define OCGAPI_H
#include "ocgapi_types.h"
#include "clone/profiling/metrics.h"

#ifdef __cplusplus
#define EXTERN_C extern "C"
#else
#define EXTERN_C
#endif

#if defined(OCGCORE_EXPORT_FUNCTIONS)
#if defined(_WIN32)
#define OCGAPI EXTERN_C __declspec(dllexport)
#else
#define OCGAPI EXTERN_C __attribute__ ((visibility ("default")))
#endif
#else
#define OCGAPI EXTERN_C
#endif

/*** CORE INFORMATION ***/
OCGAPI void OCG_GetVersion(int* major, int* minor);

/*** DUEL CREATION AND DESTRUCTION ***/
OCGAPI int OCG_CreateDuel(OCG_Duel* out_ocg_duel, const OCG_DuelOptions* options_ptr);
/*** CLONING, CHECKPOINTS, RE-IDENTIFICATION AND RANDOM RESULTS (YGO-Gym's fork) ***
   Every function here returns a status from ocgapi_types.h, and all but the random results work on a duel
   waiting for a response (OCG_DUEL_STATUS_AWAITING). Different duels may be used from different threads at
   once; one duel, and the checkpoints of one duel, from one thread at a time. */
/* A copy of an awaiting duel that plays on exactly as the source would, its random state included. The copy
   is a duel of its own: destroy it with OCG_DestroyDuel. The callbacks are the copy's, as in OCG_DuelOptions. */
OCGAPI int OCG_CloneDuel(OCG_Duel* output, OCG_Duel source, const OCG_CloneCallbacks* callbacks);
/* The same, with the engine's random state and Lua's math.random both reseeded from seed. */
OCGAPI int OCG_CloneDuelWithSeed(OCG_Duel* output, OCG_Duel source, const OCG_CloneCallbacks* callbacks, uint64_t seed);
/* Capture an awaiting duel to restore later. The checkpoint belongs to its duel: destroy it with
   OCG_DestroyCheckpoint, before or after the duel. */
OCGAPI int OCG_CreateCheckpoint(OCG_Checkpoint* output, OCG_Duel owner);
OCGAPI void OCG_DestroyCheckpoint(OCG_Checkpoint checkpoint);
/* Return the duel that captured the checkpoint to that moment; it must be awaiting or ended. A checkpoint can be
   restored any number of times. A failed reconstruction invalidates the duel; only destruction is then
   supported. */
OCGAPI int OCG_RestoreCheckpoint(OCG_Duel owner, OCG_Checkpoint checkpoint);
/* The same, with the random state reseeded from seed instead of the captured one. */
OCGAPI int OCG_RestoreCheckpointWithSeed(OCG_Duel owner, OCG_Checkpoint checkpoint, uint64_t seed);
/* Give a card in a deck or hand, or a face-down card, the identity and initial effects of another card.
   In a tag duel, controllers 2 and 3 are the partners of 0 and 1 who rest now.
   Effects the card registered outside itself are left in place. After OCG_IDENTITY_FAILED or
   OCG_IDENTITY_ALLOCATION_FAILED the card may be half changed: restore a checkpoint or destroy the duel. */
OCGAPI int OCG_ReidentifyCard(OCG_Duel duel, uint8_t controller, uint32_t location, uint32_t sequence, uint32_t code);
/* Every random event (a shuffle, a coin, a die, a random pick) draws its results one at a time. Give the duel's
   next draws these results, in order: each draw takes the next one instead of the random state, which does not
   advance. Results already given and not yet drawn come first. A result outside the range its draw asks for is
   refused: that draw and the later ones use the random state, the results left are dropped, and
   OCG_DuelGetRandomResults returns OCG_RANDOM_REFUSED from then on. Allowed before OCG_StartDuel. */
OCGAPI int OCG_DuelForceRandomResults(OCG_Duel duel, const int32_t* results, uint32_t count);
/* Give the duel's next chance draws these results, in order: the draws outside any shuffle (a coin, a die, a
   random pick) take them ahead of any result forced by OCG_DuelForceRandomResults, and shuffles never take them.
   Results already given and not yet drawn come first; a result outside its draw's range is refused as there.
   Allowed before OCG_StartDuel. */
OCGAPI int OCG_DuelForceChanceResults(OCG_Duel duel, const int32_t* results, uint32_t count);
/* Make the duel's next coin tosses take these results, 1 for heads, or its next die rolls these, replacing any left:
   a toss or a roll takes the next one of its kind unless a chance result is forced ahead of it. A result outside its
   draw's range is refused as there. Allowed before OCG_StartDuel. */
OCGAPI int OCG_DuelForceCoinResults(OCG_Duel duel, const int32_t* results, uint32_t count);
OCGAPI int OCG_DuelForceDieResults(OCG_Duel duel, const int32_t* results, uint32_t count);
/* Make the duel's next random picks of cards take these cards, by code, replacing any left: a pick takes the first
   card queued that the cards it picks from hold and that it has not picked already, and leaves the others queued;
   with none of them, or a chance result forced ahead of it, it draws as any draw does. A queued card is taken once.
   The pick is recorded as a forced draw of the picked card's place among the cards picked from. Allowed before
   OCG_StartDuel. */
OCGAPI int OCG_DuelForceRandomCards(OCG_Duel duel, const uint32_t* codes, uint32_t count);
/* As OCG_DuelForceRandomCards, with where each card is to be taken from: its controller times 0x10000 plus its
   location, or 0 for anywhere, so a card a host's log shows leaving a deck is taken only from that deck. With
   OCG_DuelDrawDeckTops, the cards queued from a deck are the cards the next reads of its top find, first to last.
   Code 0 with a deck's place stands for a position whose card the host does not know, and keeps the card already
   there; once one is queued, the cards queued for that deck are read in order, one per position, and a code the deck
   no longer holds is dropped. In a tag duel, controllers 0 and 1 are the partners who play when the card is read or
   picked, and 2 and 3 are the partners of 0 and 1 who rest, for the hands they are dealt while the duel starts. */
OCGAPI int OCG_DuelForceRandomCardsFrom(OCG_Duel duel, const uint32_t* codes, const uint32_t* places, uint32_t count);
/* As OCG_DuelForceRandomCards, by the cards' ids, which tell two copies of a card apart, instead of their codes. A
   card's id is the number it was created with (card::cardid, Card.GetCardID in a script). It replaces any ids left
   and leaves the cards queued by code, which go behind the ids. Allowed before OCG_StartDuel. */
OCGAPI int OCG_DuelForceRandomCardIds(OCG_Duel duel, const uint32_t* ids, uint32_t count);
/* Give the duel's next shuffles the orders they leave their cards in, replacing any left. cards holds the orders one
   after another, sizes the length of each. An order lists the ids of all the cards one shuffle moves: a pile's first
   to last, so a deck's top card comes last, and without the face-up cards of an Extra Deck, which are not shuffled;
   the face-down cards a script shuffles on the field (Duel.ShuffleSetCard) by ascending zone. A shuffle takes the
   first order left that holds exactly the cards it moves. Orders before it that share a card with it are dropped,
   since their shuffle will not come any more; others stay. When none left fits, the shuffle takes the order taken last
   for exactly its cards again, even one an earlier call gave, unless one that shares a card with it was taken since.
   Failing that, it takes the first order left that names copies of its cards, by code, where it does not name the
   cards themselves: a script may have taken another copy of a card out of the pile than the one the host knows of.
   Otherwise it draws as any shuffle does. A count of 0 also forgets the orders taken, which leaves every shuffle to
   chance again. The draws that lead to an order are recorded as forced, so OCG_DuelForceRandomResults alone replays
   them. While results are forced there, or with OCG_DuelDrawDeckTops, no order is taken. Allowed before
   OCG_StartDuel. */
OCGAPI int OCG_DuelForceShuffles(OCG_Duel duel, const uint32_t* cards, const uint32_t* sizes, uint32_t count);
/* Record every draw from now on, forced or not: its range, its result, whether it was a chance draw and what it was
   for. Allowed before OCG_StartDuel. */
OCGAPI int OCG_DuelRecordRandomResults(OCG_Duel duel);
/* Copy the first draws recorded, up to capacity, into output, oldest first, and set count to how many there are. */
OCGAPI int OCG_DuelGetRandomResults(OCG_Duel duel, OCG_RandomResult* output, uint32_t capacity, uint32_t* count);
/* With enabled nonzero, make each read of a deck's top (a draw, a mill, a look at its top cards, a group of them or
   their sorting) draw the card of every position it reaches that no earlier read drew, from the unread cards at and
   below it, recorded and forced like any other random pick: an OCG_DRAW_NAMED draw for a card the host names from that
   deck with OCG_DuelForceRandomCardsFrom, an OCG_DRAW_KEPT one for the card already there when the host names none. A
   host that rebuilds a logged duel names the cards the log shows, or forces the results a run drew. A drawn card keeps
   its place until it leaves, the deck is shuffled, or it moves away from the top. A shuffle then draws nothing and a
   shuffled deck settles in one fixed order of its cards, so no run's shuffles decide which card a read the host names
   nothing for finds. Off by default, so a duel's draws are its shuffles' alone. Allowed before OCG_StartDuel, so the
   opening hands are drawn this way. */
OCGAPI int OCG_DuelDrawDeckTops(OCG_Duel duel, int enabled);
/* From now on, note each call by which a script is handed a field id (Card.GetFieldID, Card.GetRealFieldID,
   Effect.GetFieldID) or learns the order of a hand, Graveyard, banished pile or Extra Deck (Card.GetSequence or
   Card.GetPreviousSequence of a card there, Duel.GetFieldCard there), in the duel's state, which a copy keeps; the
   notes so far are dropped, and the count of field ids handed out is kept. A host that keys states by the order of
   their field ids, or by the cards a pile holds, tells by them which states a script may have told apart. */
OCGAPI int OCG_DuelWatchReads(OCG_Duel duel);
/* Timers and counters of the cloning phases, compiled in with OCG_CLONE_PROFILING; Enabled is 0 without. */
OCGAPI int OCG_CloneProfileEnabled(void);
OCGAPI int OCG_CloneProfileBegin(void);
OCGAPI int OCG_CloneProfileEnd(OCG_CloneProfileRecord* output);
OCGAPI void OCG_DestroyDuel(OCG_Duel ocg_duel);
OCGAPI void OCG_DuelNewCard(OCG_Duel ocg_duel, const OCG_NewCardInfo* info_ptr);
OCGAPI void OCG_StartDuel(OCG_Duel ocg_duel);

/*** DUEL PROCESSING AND QUERYING ***/
OCGAPI int OCG_DuelProcess(OCG_Duel ocg_duel);
OCGAPI void* OCG_DuelGetMessage(OCG_Duel ocg_duel, uint32_t* length);
OCGAPI void OCG_DuelSetResponse(OCG_Duel ocg_duel, const void* buffer, uint32_t length);
OCGAPI int OCG_LoadScript(OCG_Duel ocg_duel, const char* buffer, uint32_t length, const char* name);

OCGAPI uint32_t OCG_DuelQueryCount(OCG_Duel ocg_duel, uint8_t team, uint32_t loc);
OCGAPI void* OCG_DuelQuery(OCG_Duel ocg_duel, uint32_t* length, const OCG_QueryInfo* info_ptr);
OCGAPI void* OCG_DuelQueryLocation(OCG_Duel ocg_duel, uint32_t* length, const OCG_QueryInfo* info_ptr);
OCGAPI void* OCG_DuelQueryField(OCG_Duel ocg_duel, uint32_t* length);

#undef OCGAPI
#undef EXTERN_C

#endif /* OCGAPI_H */
