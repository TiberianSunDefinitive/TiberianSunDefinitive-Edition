#pragma once

namespace TEventBuilding {

inline bool Building_Exists(
	int structure_index,
	int type_count,
	bool has_type,
	bool is_insignificant,
	int active_building_count)
{
	return structure_index >= 0
		&& structure_index < type_count
		&& has_type
		&& !is_insignificant
		&& active_building_count > 0;
}

inline bool Building_Does_Not_Exist(
	int structure_index,
	int type_count,
	bool has_type,
	int active_building_count)
{
	return structure_index >= 0
		&& structure_index < type_count
		&& has_type
		&& active_building_count == 0;
}

}
