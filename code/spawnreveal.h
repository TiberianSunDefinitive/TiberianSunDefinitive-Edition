#pragma once

namespace SpawnReveal {

inline constexpr int REVEAL_RADIUS = 2;

// Matches the local view reveal rule for weapon fire when RevealOnFire=yes is set on a spawner weapon.
inline constexpr bool Should_Reveal_Local_View(
	bool is_spawner_weapon,
	bool reveal_on_fire,
	bool has_target_owner,
	bool target_owner_is_player_control,
	bool firer_owned_by_player,
	bool firer_discovered_by_player,
	bool cell_shrouded,
	bool cell_fogged,
	bool firer_is_aircraft)
{
	if (!is_spawner_weapon || !reveal_on_fire || !has_target_owner || !target_owner_is_player_control) {
		return(false);
	}
	return((!firer_owned_by_player && !firer_discovered_by_player)
		|| ((cell_shrouded || cell_fogged) && (!firer_is_aircraft || !firer_owned_by_player)));
}

// Mirrors Explored::Note_Shot gating for human target houses when a spawner weapon sets RevealOnFire=yes.
inline constexpr bool Should_Note_Explored_Shot(
	bool is_spawner_weapon,
	bool reveal_on_fire,
	bool has_target_owner,
	bool target_owner_is_human)
{
	return(is_spawner_weapon && reveal_on_fire && has_target_owner && target_owner_is_human);
}

}
