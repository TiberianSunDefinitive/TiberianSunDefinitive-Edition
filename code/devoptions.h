/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <type_traits>

class INIClass;

// Shader effect groups the Developer page scales (modernization/docs/developer_options.md).
enum DevLookType {
	DEVLOOK_SUN,			// Sun and moon shading.
	DEVLOOK_LIGHTS,			// Structure lights, lamps and light tower pools.
	DEVLOOK_VEHICLE_LIGHTS,	// Head- and taillights of vehicles and infantry.
	DEVLOOK_SHADOWS,		// Shadows cast from lights (structures, ground and units).
	DEVLOOK_RELIEF,			// Material normals and ground relief.
	DEVLOOK_BLOOM,			// HDR bloom and the emissive glow of buildings.
	DEVLOOK_FIRE,			// Light spilled by fires, Firestorm walls and laser fences.
	DEVLOOK_TIBERIUM,		// Tiberium fields, silos, motes, living Tiberium ground and Tiberium creatures.
	DEVLOOK_WATER,			// Water shading, foam, caustics and light reflections on water.
	DEVLOOK_COMBAT,			// Weapon beams, tracers, muzzle flashes, impacts and their flash lights.
	DEVLOOK_WEATHER,		// Weather grade, precipitation, lightning flash, cloud shadows and dust fog.
	DEVLOOK_SHROUD,			// Soft shroud edge width and haze.
	DEVLOOK_IDLE_RATE,		// How often idle vehicle animations start.
	DEVLOOK_DAMAGE,			// Damage marks, low-health sparks, blood stains and repair welding.
	DEVLOOK_FLAMES,			// Shader flames that replace the fire sprites, their embers, smoke and ground light.
	DEVLOOK_BURROW,			// Cracks, flung earth and dust of units surfacing and diving.
	DEVLOOK_STRUCTURE_FX,	// Radar dishes, Firestorm generator, cooling tower steam, refinery flare, upgrades settling and collapse smoke.
	DEVLOOK_DAYLIGHT,		// The hour's look: sun colour and strength, colour ramp, painted shadow darkness and length.
	DEVLOOK_HAZE,			// Fog, Tiberium field haze and midday heat haze.
	DEVLOOK_ION_STORM,		// Ion storm interference on the view and radiance on metal.
	DEVLOOK_GROUND_VARIATION,	// Large-scale brightness and warmth variation of plain ground.
	DEVLOOK_BUILDING_LAMPS,	// Structure lamps lighting their building and the ground, lamp bloom and the night rim on buildings.
	DEVLOOK_GARRISON,		// Window fire, tracers and door dust of garrisoned structures.

	DEVLOOK_COUNT
};

/*
 * Developer settings, read from SUN.INI [Debug] Developer and [Developer]. Local presentation only:
 * nothing the simulation reads, nothing in a save, a recording or a network packet. They stay plain
 * data and outside OptionsClass, which init.cpp writes raw into RECORD.BIN. With Developer off every
 * scale is 1 and the frame stats overlay is off, whatever [Developer] holds.
 */
struct DevOptionsType
{
	bool Enabled = false;
	bool FrameStats = false;
	bool InfantryAnimLog = false;
	int InfantryAnimLogFrames = 300;
	bool HtolDemo = false;
	bool EpicLobby = false;			// Test Epic online lobby in Multiplayer; off unless enabled in Developer options.
	bool InfantryPhysics = true;	// Deterministic infantry collisions and knockback (infantryphysics.h); skirmish toggle under Developer mode.
	bool FlightDynamics = true;		// Flight inertia, smooth 3D attitude, separation, wind drift, and crash arcs (flightdynamics.h). Off only in Developer mode.
	bool VehicleDynamics = true;	// Ground vehicle mass/payload, hill momentum, traction, hover drift, and 3D suspension (vehicledynamics.h). Off only in Developer mode.
	bool CliffJump = true;	// Soldiers clicked off a cliff ten times jump (cliffjump.h): whether this machine counts the clicks. Off only in Developer mode.
	bool FpsView = false;	// Experimental first-person perspective view (fpscamera.h); off unless enabled in Developer options.
	int NetBenchProfile = 0;
	float Look[DEVLOOK_COUNT] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
	int WorldScaler = 0;	// The zoomed battlefield's experimental filter (WorldFilter::Scaler, worldfilter.h); [Developer] WorldScaler by name.
	int WorldSharpen = 0;	// Its zoom sharpening in percent, 0 off; [Developer] WorldSharpen.

	void Load(INIClass const & ini);
	void Save(INIClass & ini) const;
	void Reset(void);
};

static_assert(std::is_trivially_copyable_v<DevOptionsType>, "DevOptionsType must stay plain data");
static_assert(DEVLOOK_COUNT == 23, "DevOptionsType::Look's initialiser lists every group");

extern DevOptionsType DevOptions;

float const DEVLOOK_MAX = 2.0f;

// The INI key under [Developer] and the Developer page label of a group.
char const * Dev_Look_Key(int group);
char const * Dev_Look_Label(int group);

// The multiplier on a group's shipped strength: 1 unless Developer mode is on.
inline float Dev_Look(int group)
{
	return(DevOptions.Enabled ? DevOptions.Look[group] : 1.0f);
}

// The experimental zoom filter and its sharpening as they act: off unless Developer mode is on.
inline int Dev_World_Scaler(void)
{
	return(DevOptions.Enabled ? DevOptions.WorldScaler : 0);
}

inline int Dev_World_Sharpen(void)
{
	return(DevOptions.Enabled ? DevOptions.WorldSharpen : 0);
}

// The frame stats overlay follows Developer mode and FrameStats; call after either changes.
void Dev_Apply_Frame_Stats(void);

// Whether HTOL demo rules (Airstrip) are active from Developer options.
inline bool Dev_Htol_Demo_Enabled(void)
{
	return(DevOptions.Enabled && DevOptions.HtolDemo);
}

// Whether the test Epic online lobby entry is shown in Multiplayer.
inline bool Dev_Epic_Lobby_Enabled(void)
{
	return(DevOptions.Enabled && DevOptions.EpicLobby);
}

// Pure predicate governing the experimental first-person perspective view toggle.
inline bool Dev_Fps_View_Active(bool dev_enabled, bool dev_fps_view) noexcept
{
	return(dev_enabled && dev_fps_view);
}

// Whether the experimental first-person perspective view is enabled from Developer options.
inline bool Dev_Fps_View_Enabled(void)
{
	return(Dev_Fps_View_Active(DevOptions.Enabled, DevOptions.FpsView));
}

// Exits active FPS perspective view immediately when Developer mode or FpsView turns off.
void Dev_Apply_Fps_View(void);

// Pure predicate governing HTOL.INI application in rules loading and match hashing.
inline bool Dev_Htol_Rule_Active(bool is_definitive, bool is_skirmish, bool dev_enabled, bool dev_htol_demo, bool bench_htol_test)
{
	return(is_definitive && is_skirmish && ((dev_enabled && dev_htol_demo) || bench_htol_test));
}

// Whether flight dynamics are enabled in Developer options (defaults to on when Developer mode is off).
inline bool Dev_Flight_Dynamics_Enabled(void)
{
	return(!DevOptions.Enabled || DevOptions.FlightDynamics);
}

// Pure predicate governing flight dynamics simulation: default on in Definitive Skirmish/WDT and Multiplayer.
inline bool Dev_Flight_Dynamics_Sim_Active(
	bool is_definitive,
	bool is_skirmish,
	bool is_multiplayer,
	bool dev_enabled,
	bool dev_flight_dynamics,
	bool bench_flight_test)
{
	if (!is_definitive) {
		return(false);
	}
	if (is_multiplayer) {
		return(true);
	}
	if (is_skirmish) {
		return((!dev_enabled || dev_flight_dynamics) || bench_flight_test);
	}
	return(false);
}

// Whether ground vehicle dynamics are enabled in Developer options (defaults to on when Developer mode is off).
inline bool Dev_Vehicle_Dynamics_Enabled(void)
{
	return(!DevOptions.Enabled || DevOptions.VehicleDynamics);
}

// Pure predicate governing ground vehicle dynamics simulation: default on in Definitive Skirmish/WDT and Multiplayer.
inline bool Dev_Vehicle_Dynamics_Sim_Active(
	bool is_definitive,
	bool is_skirmish,
	bool is_multiplayer,
	bool dev_enabled,
	bool dev_vehicle_dynamics,
	bool bench_vehicle_test)
{
	if (!is_definitive) {
		return(false);
	}
	if (is_multiplayer) {
		return(true);
	}
	if (is_skirmish) {
		return((!dev_enabled || dev_vehicle_dynamics) || bench_vehicle_test);
	}
	return(false);
}
