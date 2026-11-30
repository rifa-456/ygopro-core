// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <vector>

class effect;

/** Why the core refuses an action (YGO-Gym's fork): one value per check that may return false.

    A host that plays a story the engine refuses asks why: it turns the recorder on, calls the core's own check for
    the action it wanted, and reads what the check noted before it returned false. Each check notes the first test it
    fails at, with the effect that bans the action or whose function refused it. The checks themselves are unchanged. */
enum class refusal : uint16_t {
	not_an_action,
	count_limit,
	not_controller,
	unique_on_field,
	damage_step,
	damage_calculation,
	no_zone,
	already_face_up,
	equipping,
	zone_not_allowed,
	no_monster_zone,
	no_pendulum_zone,
	no_spell_zone,
	normal_spell_off_turn,
	needs_permission,
	forbidden,
	cannot_trigger,
	private_knowledge,
	continuous_equip,
	face_down,
	not_enabled,
	in_overlay,
	hidden_card,
	battle_destroyed,
	not_in_range,
	disabled,
	not_owner,
	cannot_activate,
	activate_cost,
	symbolic_zone,
	condition,
	cost,
	target,
};

/** One refusal noted: why, and the effect it concerns (the one that bans, or the one whose function refused). */
struct refused {
	refusal why;
	const effect* by;
};

/** What a duel's checks noted while a host recorded, in the order they failed. */
class duel_refusals {
  public:
	/** Notes a refusal while recording and returns false, the value the check returns. */
	int32_t no(refusal why, const effect* by) {
		if(recording)
			noted.push_back({why, by});
		return 0;
	}

	/** Whether checks note their refusals. */
	bool recording = false;
	std::vector<refused> noted;
};
