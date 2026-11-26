// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../../ocgapi.h"
#include "checkpoint.h"
bool duel_checkpoint::belongs_to(const duel &owner) const noexcept {
    return &owner == owner_ && !identity_.expired() &&
           identity_.lock() == owner.checkpoint_identity;
}
void duel_checkpoint::copy_interpreter() {
    auto &source = *native_->lua;
    auto &target = *owner_->lua;
    for (auto [v, type] : source.params) {
        if (type == LuaParam::CARD || type == LuaParam::EFFECT || type == LuaParam::GROUP ||
            type == LuaParam::DELETED)
            v.ptr = copier_->objects.at(v.ptr);
        target.params.emplace_back(v, type);
    }
    target.no_action = source.no_action;
    target.call_depth = source.call_depth;
    target.weak_lua_references = source.weak_lua_references;
    target.loaded_scripts_table = source.loaded_scripts_table;
    target.clone_safe = source.clone_safe;
    static_cast<lua_obj &>(target.deleted) = static_cast<const lua_obj &>(source.deleted);
    target.deleted.pduel = owner_;
    target.coroutines = coroutines_;
    target.lua_state = main_;
    target.current_state = current_;
}
void duel_checkpoint::restore(std::optional<uint64_t> seed) {
    auto &target = *owner_;
    target.clone_constructing = true;
    try {
        delete target.game_field;
        target.game_field = nullptr;
        for (auto *p : target.cards)
            delete p;
        target.cards.clear();
        for (auto *p : target.effects)
            delete p;
        target.effects.clear();
        for (auto *p : target.groups)
            delete p;
        target.groups.clear();
        for (auto *p : target.cloned_chain_counters)
            delete p;
        target.cloned_chain_counters.clear();
        target.assumes.clear();
        target.uncopy.clear();
        target.lua->params.clear();
        target.lua->coroutines.clear();
        copier_->counters.clear();
        OCG_DuelOptions options{};
        // Every object is built where it was when the checkpoint was taken: the Lua heap comes back byte for byte,
        // and what it holds of pointers to them is right as it stands.
        target.storage.rewind();
        target.game_field = ::new (target.storage.acquire_at(copier_->objects.at(native_->game_field),
                                                             ocg::memory::ObjectKind::Field))
            field(&target, options);
        copier_->allocate_objects();
        target.storage.settle();
        copier_->copy_objects();
        copier_->copy_field();
        copier_->copy_metadata();
        copy_interpreter();
        target.lua->heap.restore(heap_);
        target.last_status = native_->last_status;
        target.kept_groups = native_->kept_groups;
        target.clone_constructing = false;
        if (seed)
            duel_clone::reseed(target, *seed);
    } catch (...) {
        invalidate(target);
        throw;
    }
}
void duel_checkpoint::invalidate(duel &target) noexcept {
    target.clone_constructing = true;
    target.has_ended = true;
    target.last_status = -1;
    target.checkpoint_identity.reset();
    if (target.lua) {
        target.lua->lua_state = nullptr;
        target.lua->current_state = nullptr;
        target.lua->heap.release_all();
    }
}
