/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "devoptions.h"

#include "bgfxbackend.h"
#include "fpscamera.h"
#include "ini.h"
#include "worldfilter.h"

#include <algorithm>


DevOptionsType DevOptions;


namespace {

char const SECTION[] = "Developer";

struct DevLookInfo {
	char const * Key;
	char const * Label;
};

DevLookInfo const LookInfo[DEVLOOK_COUNT] = {
	{"SunShading", "Sun shading"},
	{"Lights", "Structure lights and lamps"},
	{"VehicleLights", "Vehicle lights"},
	{"LightShadows", "Light-cast shadows"},
	{"Relief", "Material and normal relief"},
	{"Bloom", "Bloom and glow"},
	{"FireGlow", "Fire glow"},
	{"TiberiumGlow", "Tiberium glow"},
	{"Water", "Water"},
	{"CombatEffects", "Tracers and impacts"},
	{"Weather", "Weather and fog"},
	{"ShroudSoftness", "Shroud softness"},
	{"IdleAnimationRate", "Idle animation rate"},
	{"DamageEffects", "Damage, blood and repair"},
	{"Flames", "Shader flames"},
	{"BurrowDirt", "Burrowing earth"},
	{"StructureEffects", "Structure effects"},
	{"Daylight", "Time of day look"},
	{"Haze", "Fog and haze"},
	{"IonStorm", "Ion storm interference"},
	{"GroundVariation", "Ground variation"},
	{"BuildingLamps", "Building lamp light"},
	{"GarrisonEffects", "Garrison fire and dust"},
};

}


char const * Dev_Look_Key(int group)
{
	return(LookInfo[std::clamp(group, 0, DEVLOOK_COUNT - 1)].Key);
}


char const * Dev_Look_Label(int group)
{
	return(LookInfo[std::clamp(group, 0, DEVLOOK_COUNT - 1)].Label);
}


/// <summary>
/// Reads [Debug] Developer and the [Developer] values. A missing key keeps its code default (off,
/// every scale 1); a scale is held to 0 .. DEVLOOK_MAX.
/// </summary>
void DevOptionsType::Load(INIClass const & ini)
{
	Enabled = ini.Get_Bool("Debug", "Developer", false);
	FrameStats = ini.Get_Bool(SECTION, "FrameStats", false);
	InfantryAnimLog = ini.Get_Bool(SECTION, "InfantryAnimLog", false);
	InfantryAnimLogFrames = std::clamp(ini.Get_Int(SECTION, "InfantryAnimLogFrames", 300), 30, 100000);
	HtolDemo = ini.Get_Bool(SECTION, "HtolDemo", false);
	EpicLobby = ini.Get_Bool(SECTION, "EpicLobby", false);
	InfantryPhysics = ini.Get_Bool(SECTION, "InfantryPhysics", true);
	FlightDynamics = ini.Get_Bool(SECTION, "FlightDynamics", true);
	VehicleDynamics = ini.Get_Bool(SECTION, "VehicleDynamics", true);
	CliffJump = ini.Get_Bool(SECTION, "CliffJump", true);
	FpsView = ini.Get_Bool(SECTION, "FpsView", false);
	NetBenchProfile = std::clamp(ini.Get_Int(SECTION, "NetBenchProfile", 0), 0, 6);
	char scaler[32] = {};
	ini.Get_String(SECTION, "WorldScaler", WorldFilter::Name(WorldFilter::SCALER_NONE), scaler, sizeof(scaler));
	WorldScaler = WorldFilter::From_Name(scaler, WorldFilter::SCALER_NONE);
	WorldSharpen = WorldFilter::Clamp_Sharpen(ini.Get_Int(SECTION, "WorldSharpen", 0));
	for (int group = 0; group < DEVLOOK_COUNT; group++) {
		Look[group] = std::clamp(static_cast<float>(ini.Get_Float(SECTION, LookInfo[group].Key, 1.0)), 0.0f, DEVLOOK_MAX);
	}
	Dev_Apply_Frame_Stats();
	Dev_Apply_Fps_View();
}


/// <summary>
/// Writes [Developer] while Developer mode is on; otherwise leaves SUN.INI as it is, so a player
/// who never turns the mode on never gets the section.
/// </summary>
void DevOptionsType::Save(INIClass & ini) const
{
	if (!Enabled) {
		return;
	}
	ini.Put_Bool(SECTION, "FrameStats", FrameStats);
	ini.Put_Bool(SECTION, "InfantryAnimLog", InfantryAnimLog);
	ini.Put_Int(SECTION, "InfantryAnimLogFrames", InfantryAnimLogFrames);
	ini.Put_Bool(SECTION, "HtolDemo", HtolDemo);
	ini.Put_Bool(SECTION, "EpicLobby", EpicLobby);
	ini.Put_Bool(SECTION, "InfantryPhysics", InfantryPhysics);
	ini.Put_Bool(SECTION, "FlightDynamics", FlightDynamics);
	ini.Put_Bool(SECTION, "VehicleDynamics", VehicleDynamics);
	ini.Put_Bool(SECTION, "CliffJump", CliffJump);
	ini.Put_Bool(SECTION, "FpsView", FpsView);
	ini.Put_Int(SECTION, "NetBenchProfile", std::clamp(NetBenchProfile, 0, 6));
	ini.Put_String(SECTION, "WorldScaler", WorldFilter::Name(WorldScaler));
	ini.Put_Int(SECTION, "WorldSharpen", WorldFilter::Clamp_Sharpen(WorldSharpen));
	for (int group = 0; group < DEVLOOK_COUNT; group++) {
		ini.Put_Float(SECTION, LookInfo[group].Key, Look[group]);
	}
}


void DevOptionsType::Reset(void)
{
	for (float & value : Look) {
		value = 1.0f;
	}
}


void Dev_Apply_Frame_Stats(void)
{
	Backend_Set_Stats_Overlay(DevOptions.Enabled && DevOptions.FrameStats);
}


void Dev_Apply_Fps_View(void)
{
	if (!Dev_Fps_View_Enabled() && FpsCamera::Active()) {
		FpsCamera::Exit();
	}
}
