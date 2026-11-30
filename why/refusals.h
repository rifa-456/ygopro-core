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
	not_summonable_card,
	summon_count,
	summon_cost,
	cannot_summon,
	summon_procedure,
	no_procedure,
	form_changed,
	summoned_this_turn,
	attacked,
	not_in_monster_zone,
	not_face_down,
	player_cannot_flip_summon,
	cannot_flip_summon,
	cannot_change_position,
	flip_summon_cost,
	on_field,
	revive_limit,
	pendulum_face_up,
	player_cannot_special_summon,
	cannot_special_summon,
	special_summon_cost,
	not_a_monster,
	special_summon_condition,
	cannot_set,
	set_procedure,
	set_cost,
	monster_set,
	player_cannot_set,
	link_monster,
	player_cannot_change_position,
	cannot_attack,
	cannot_announce_attack,
	attack_cost,
};

/** The name of each refusal, in the enum's order. */
inline constexpr const char* refusal_names[] = {
	"not_an_action",
	"count_limit",
	"not_controller",
	"unique_on_field",
	"damage_step",
	"damage_calculation",
	"no_zone",
	"already_face_up",
	"equipping",
	"zone_not_allowed",
	"no_monster_zone",
	"no_pendulum_zone",
	"no_spell_zone",
	"normal_spell_off_turn",
	"needs_permission",
	"forbidden",
	"cannot_trigger",
	"private_knowledge",
	"continuous_equip",
	"face_down",
	"not_enabled",
	"in_overlay",
	"hidden_card",
	"battle_destroyed",
	"not_in_range",
	"disabled",
	"not_owner",
	"cannot_activate",
	"activate_cost",
	"symbolic_zone",
	"condition",
	"cost",
	"target",
	"not_summonable_card",
	"summon_count",
	"summon_cost",
	"cannot_summon",
	"summon_procedure",
	"no_procedure",
	"form_changed",
	"summoned_this_turn",
	"attacked",
	"not_in_monster_zone",
	"not_face_down",
	"player_cannot_flip_summon",
	"cannot_flip_summon",
	"cannot_change_position",
	"flip_summon_cost",
	"on_field",
	"revive_limit",
	"pendulum_face_up",
	"player_cannot_special_summon",
	"cannot_special_summon",
	"special_summon_cost",
	"not_a_monster",
	"special_summon_condition",
	"cannot_set",
	"set_procedure",
	"set_cost",
	"monster_set",
	"player_cannot_set",
	"link_monster",
	"player_cannot_change_position",
	"cannot_attack",
	"cannot_announce_attack",
	"attack_cost",
};

/** One refusal noted: why, and the effect it concerns (the one that bans, or the one whose function refused), if a
    check knows one. */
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
