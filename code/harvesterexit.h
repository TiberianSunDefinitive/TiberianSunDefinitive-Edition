#pragma once

namespace HarvesterExit {

inline bool Should_Auto_Harvest_On_Factory_Exit(
	bool response_not_negative,
	bool auto_seek,
	bool is_tiberium_harvester,
	bool is_vein_harvester,
	bool is_human,
	bool is_weapons_factory)
{
	return response_not_negative
		&& auto_seek
		&& (is_tiberium_harvester || is_vein_harvester)
		&& is_human
		&& is_weapons_factory;
}

inline bool Should_Allow_Clear_Factory_Nav(
	bool target_is_null,
	bool at_exit_cell,
	bool off_factory_building)
{
	return target_is_null && (at_exit_cell || off_factory_building);
}

inline bool Should_Abort_Hover_Step_After_PCP(
	bool active,
	bool in_limbo,
	bool falling,
	bool head_to_cleared)
{
	return !active || in_limbo || falling || head_to_cleared;
}

inline bool Matches_Resource_Rally(
	bool is_tiberium_harvester,
	bool is_vein_harvester,
	bool cell_is_tiberium,
	bool cell_is_weeds)
{
	return (is_tiberium_harvester && cell_is_tiberium)
		|| (is_vein_harvester && cell_is_weeds);
}

}
