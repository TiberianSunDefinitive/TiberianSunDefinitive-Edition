#pragma once

namespace HarvesterRetry {

inline bool Should_Clear_Tiberium_Short(bool found_resource, bool is_tiberium_harvester)
{
	return found_resource && is_tiberium_harvester;
}

inline bool Should_Deliver_Partial_Load(
	bool auto_seek,
	bool is_tiberium_harvester,
	bool is_vein_harvester,
	double resource_load)
{
	return auto_seek && (is_tiberium_harvester || is_vein_harvester) && resource_load > 0.0;
}

inline bool Should_Retry_From_Idle(
	bool auto_seek,
	bool is_tiberium_harvester,
	bool is_vein_harvester,
	bool has_dock)
{
	return auto_seek && (is_tiberium_harvester || is_vein_harvester) && has_dock;
}

inline bool Should_Resume_From_Guard(
	bool is_human,
	bool is_tiberium_harvester,
	bool is_vein_harvester,
	bool has_dock,
	bool tiberium_short,
	bool dropped_from_team)
{
	if (!is_human && (is_tiberium_harvester || is_vein_harvester) && has_dock && !(is_tiberium_harvester && tiberium_short)) {
		return true;
	}
	return is_vein_harvester && dropped_from_team;
}

}
