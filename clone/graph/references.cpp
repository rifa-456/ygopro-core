// SPDX-License-Identifier: AGPL-3.0-or-later
#include "references.h"

#include <algorithm>
#include <iterator>
#include "../../card.h"
#include "../../duel.h"
#include "../../field.h"

namespace ocg::graph {

void release_effect(duel& owner, effect* peffect) {
    for(auto* pcard : owner.cards) {
        for(auto* state : {&pcard->current, &pcard->previous, &pcard->temp})
            if(state->reason_effect == peffect)
                state->reason_effect = nullptr;
        auto& related = pcard->relate_effect;
        for(auto relation = related.begin(); relation != related.end();)
            relation = relation->first == peffect ? related.erase(relation) : std::next(relation);
    }
    // The card keeps its entry, or the effect would be granted to it again.
    for(auto& [granting, gains] : owner.game_field->effects.grant_effect.unsorted)
        for(auto& [pcard, granted] : gains)
            if(granted == peffect)
                granted = nullptr;
    auto& core = owner.game_field->core;
    std::replace(core.select_effects.begin(), core.select_effects.end(), peffect, static_cast<effect*>(nullptr));
    core.tpchain.remove_if([peffect](const chain& entry) { return entry.triggering_effect == peffect; });
    core.dec_count_reserve.erase(std::remove(core.dec_count_reserve.begin(), core.dec_count_reserve.end(), peffect),
        core.dec_count_reserve.end());
}

} // namespace ocg::graph
