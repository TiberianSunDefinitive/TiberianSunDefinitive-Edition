#pragma once

#include <cstddef>
#include <cstdio>

// Presentation-only helpers for WaterAlt= voxel selection and independent part loading.
namespace VoxelAlt {

inline bool Ascii_Equal_Ignore_Case(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) {
		return false;
	}
	while (*a != '\0' && *b != '\0') {
		unsigned char ca = static_cast<unsigned char>(*a);
		unsigned char cb = static_cast<unsigned char>(*b);
		if (ca >= 'a' && ca <= 'z') {
			ca = static_cast<unsigned char>(ca - ('a' - 'A'));
		}
		if (cb >= 'a' && cb <= 'z') {
			cb = static_cast<unsigned char>(cb - ('a' - 'A'));
		}
		if (ca != cb) {
			return false;
		}
		++a;
		++b;
	}
	return *a == '\0' && *b == '\0';
}

inline bool Default_Water_Alt(char const * ini_name)
{
	return Ascii_Equal_Ignore_Case(ini_name, "APC");
}

inline bool Should_Use_Water_Model(
	bool is_water_alt,
	bool has_water_voxel,
	bool on_water,
	bool on_bridge,
	int height_agl,
	int level_height,
	bool is_carried = false)
{
	return !is_carried && is_water_alt && has_water_voxel && on_water && !on_bridge && height_agl < level_height;
}

inline bool Should_Use_NoSpawn_Model(
	bool is_no_spawn_alt,
	bool has_no_spawn_voxel,
	bool is_spawner,
	int docked_count)
{
	return(is_no_spawn_alt && has_no_spawn_voxel && is_spawner && docked_count <= 0);
}

inline bool Format_Part_Name(char const * graphic_name, char const * suffix, char * out, std::size_t out_size)
{
	if (graphic_name == nullptr || graphic_name[0] == '\0' || out == nullptr || out_size == 0) {
		return false;
	}
	char const * safe_suffix = (suffix != nullptr) ? suffix : "";
	int const written = std::snprintf(out, out_size, "%s%s", graphic_name, safe_suffix);
	return written > 0 && static_cast<std::size_t>(written) < out_size;
}

struct LoadOutcome {
	bool KeepBody = false;
	bool KeepTurret = false;
	bool KeepBarrel = false;
	bool KeepWater = false;
};

inline LoadOutcome Resolve_Load_Outcome(
	bool body_ok,
	bool want_turret,
	bool turret_ok,
	bool want_barrel,
	bool barrel_ok,
	bool want_water,
	bool water_ok)
{
	if (!body_ok) {
		return LoadOutcome{};
	}
	return LoadOutcome{
		true,
		want_turret && turret_ok,
		want_barrel && barrel_ok,
		want_water && water_ok
	};
}

}
