// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../../ocgapi.h"
#include "checkpoint.h"
duel_checkpoint::duel_checkpoint(duel &owner)
    : owner_(&owner), identity_(owner.checkpoint_identity), native_(new duel(duel::clone_tag{})),
      main_(owner.lua->lua_state), current_(owner.lua->current_state),
      coroutines_(owner.lua->coroutines) {
    auto &saved = *native_;
    saved.clone_constructing = true;
    saved.read_card_callback = owner.read_card_callback;
    saved.read_card_payload = owner.read_card_payload;
    saved.read_script_callback = owner.read_script_callback;
    saved.read_script_payload = owner.read_script_payload;
    saved.handle_message_callback = owner.handle_message_callback;
    saved.handle_message_payload = owner.handle_message_payload;
    saved.read_card_done_callback = owner.read_card_done_callback;
    saved.read_card_done_payload = owner.read_card_done_payload;
    duel_clone capture(owner, saved);
    capture.run_core();
    saved.kept_groups = owner.kept_groups;
    copier_ = std::make_unique<duel_clone>(saved, owner);
    // The copy puts each object back where the owner has it now (ObjectPool::acquire_at), so no pointer the Lua heap
    // holds needs changing after a restore, and none is looked for here.
    for (auto [original, copy] : capture.objects)
        copier_->objects.emplace(copy, const_cast<void *>(original));
    copier_->objects.emplace(&saved.lua->heap, &owner.lua->heap);
    heap_ = owner.lua->heap.snapshot();
}
