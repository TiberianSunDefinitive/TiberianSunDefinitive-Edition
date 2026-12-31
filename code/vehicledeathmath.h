/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef VEHICLEDEATHMATH_H
#define VEHICLEDEATHMATH_H

/*
 * Render-only vehicle, walker, and crashing aircraft destruction kinematics,
 * archetype/warhead/environment classification, Option 3A smoldering land husks,
 * multi-layer VXL walker buckling, 2D waist-shear walker topples, and reactive
 * ice/water/shore/swamp sinking math. Pure header: zero engine dependencies.
 */

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdint>

namespace VehicleDeathMath
{

enum class UnitArchetype : uint8_t {
	LightWheeled = 0,	// BGGY, BIKE, PICK, CAR, TDJEEP, fast wheeled hulls.
	HeavyArmor = 1,		// 4TNK, TD*TNK, TTNK, HARV, MCV, NMCV, SONIC, STNK, ART2, TDARTY, TDMLRS, TDM113, TDFTNK, WEED, REPAIR, FV, APC.
	Hovercraft = 2,		// HVR, TKTAXI, TKSHTL, hover chassis. The Mobile Sensor Arrays (LPST, NLPST) drive on tracks.
	Subterranean = 3,	// SUBTANK (Devil's Tongue; SAPC bypasses drill-stall hull via Should_Bypass_Husk).
	VoxelMech = 4,		// HMEC (multi-layer VXL Mammoth Mk. II).
	SpriteWalker = 5	// MMCH, SMECH, JUGG, REAPER, DEFENDER.
};

enum class WarheadEffect : uint8_t {
	Standard = 0,		// Conventional kinetic / HE / AP / fragmentation.
	ThermalEnergy = 1,	// Laser, Obelisk, Ion, Railgun, Tesla, Plasma -> white-hot slag cut + arcs, light vehicles vaporize.
	FireNapalm = 2,		// Flame, Napalm, Firestorm -> fuel-tank rupture engulfed in GPU_CFX_FLAME.
	ChemTib = 3,		// Chemical, Tiberium, Toxin, Vein, Acid -> corrosive green dissolve + GPU_CFX_GOO puddle.
	Sonic = 4,		// Sonic / Disruptor -> high-freq resonance shudder + outward shatter.
	EMP = 5			// Electromagnetic pulse -> cyan overload arcs.
};

enum class DeathEnvironment : uint8_t {
	SolidLand = 0,		// Solid terrain, cliff, concrete, bridge -> smoldering surface husk that slowly sinks and fades.
	BrokenIce = 1,		// Snow ice / cracked ice edge -> radial ice floes, frigid spray, steam hiss, rising bubbles.
	DeepWater = 2,		// Deep water -> tall geyser, radial spray, foam rings, oil/fuel slick, 3.5s rising bubbles.
	ShallowShore = 3,	// Shore / beach shoal -> tilts and settles half-submerged (~46% depth) with lapping surf rings.
	MutatedSwamp = 4	// Mutated swamp -> heavy viscous mire splash, suction bog-down, toxic green gas bubbles.
};

enum class HmecLayerRole : uint8_t {
	Torso = 0,
	LeftLeg = 1,
	RightLeg = 2,
	LeftPod = 3,
	RightPod = 4,
	HeadOrTurret = 5
};

namespace Look
{
	inline constexpr float PI = 3.14159265f;

	// Legacy & shared vehicle death timing constants (kept for CollapseMathTest compatibility).
	inline constexpr float VOXEL_HULL_S = 1.75f;
	inline constexpr float HULL_SINK_S = 0.50f;
	inline constexpr float WALKER_STAGGER_S = 0.32f;
	inline constexpr float WALKER_COLLAPSE_S = 1.35f;
	inline constexpr float TOTAL_LIFE_S = 2.90f;
	inline constexpr float GRAVITY = 480.0f;			// Leptons / s^2 for detached turrets, pods, and scrap.
	inline constexpr float TURRET_VZ_MIN = 215.0f, TURRET_VZ_MAX = 295.0f;
	inline constexpr float TURRET_VXY_MIN = 65.0f, TURRET_VXY_MAX = 130.0f;
	inline constexpr float TURRET_BOUNCE = 0.34f;
	inline constexpr float SCRAP_VZ_MIN = 225.0f, SCRAP_VZ_MAX = 325.0f;
	inline constexpr float SCRAP_VXY_MIN = 115.0f, SCRAP_VXY_MAX = 215.0f;
	inline constexpr float SCRAP_LIFE_S = 1.65f;

	// Smoldering land carcass & slow ground sink/fade timings.
	inline constexpr float HUSK_LINGER_S = 5.75f;			// Smoldering carcass rests on solid land for ~5.75s.
	inline constexpr float HUSK_DISSOLVE_S = 5.25f;			// Slow ground sink & smooth fade into crater over final ~5.25s.
	inline constexpr float HUSK_FAST_CLEAR_S = 0.65f;		// Responsive sink & fade when live unit/building occupies cell.

	// Proposal 1 heavy cook-off window.
	inline constexpr float COOKOFF_MIN_S = 0.25f;
	inline constexpr float COOKOFF_MAX_S = 0.65f;

	// Task 7 reactive sinking timings.
	inline constexpr float WATER_BUBBLE_TAIL_S = 3.50f;		// Rising air-bubble column continues after submergence.
	inline constexpr float OIL_SLICK_LIFE_S = 5.20f;		// Expanding iridescent oil slick lifetime on deep water.
	inline constexpr float SHORE_SETTLE_MAX_SINK = 0.46f;		// Shallow shore wreck rests half-submerged on shoal.
	inline constexpr float SHORE_LINGER_S = 6.20f;			// Shoal half-submerged wreck lingers before dissolving.
	inline constexpr float LIVE_SINK_ANIM_S = 2.15f;		// Reference game-time duration matching live IsSinking descent.

	// Pool capacity.
	inline constexpr int MAX_DEATHS = 384;
	inline constexpr int MAX_AIRCRAFT_CRASHES = 64;
	inline constexpr int MAX_LIVE_SINKS = 96;
}

struct UnitProfile {
	char const * IniName = "";
	bool IsVoxel = false;
	bool HasVoxelTurret = false;
	bool HasShapeTurret = false;
	bool HasIfvTurret = false;
	bool HasTurretFlag = false;
	bool HasVoxelBarrel = false;
	bool IsSubterranean = false;
	bool IsHover = false;
	bool IsMech = false;
	bool IsWheeled = false;
	bool IsTracked = false;
	bool IsHarvester = false;
	bool IsMCV = false;
	int SpeedVal = 0;
	int Cost = 0;
	int Strength = 0;
	bool IsMoving = false;
	float ForwardSpeed = 0.0f;
	bool IsReverse = false;
};

struct TurretDetachmentSpec {
	bool HasTurretPop = false;
	bool HasBarrelPop = false;
	bool UseHullBlowout = false;
};

struct WarheadProfile {
	char const * IniName = "";
	bool IsFire = false;
	bool IsEMEffect = false;
	bool IsSparky = false;
	bool IsConventional = false;
	bool IsTiberiumDestroyer = false;
	bool IsVeinhole = false;
	bool FromEnergyWeapon = false;
};

struct EnvironmentQuery {
	bool OnBridge = false;
	int HeightAGL = 0;
	bool IsWaterLand = false;
	bool IsBeachLand = false;
	bool IsIceTile = false;
	bool IsShoreTile = false;
	bool IsSwampTile = false;
	bool IsSnowTheater = false;
	bool HasAdjacentIce = false;
};

struct HuskTimelineState {
	bool Visible = true;
	bool Dissolving = false;
	float DissolveFraction = 0.0f;		// 0 = solid husk, 1 = gone.
	float CharFactor = 0.0f;		// 0..1 burnt/slag darkening ramp.
	float EmberGlow = 0.0f;			// 0..1 flickering internal ember brightness.
	float SmokeIntensity = 0.0f;		// 0..1 lingering oil smoke plume strength.
	float SinkFraction = 0.0f;		// 0..1 slow ground sink during dissolve on solid land.
};

struct LightWheeledPose {
	float YawSpinRad = 0.0f;
	float RollFlipRad = 0.0f;
	float PitchFlipRad = 0.0f;
	float OffsetX = 0.0f;
	float OffsetY = 0.0f;
	float LiftZ = 0.0f;
	float SkidSpeedNorm = 0.0f;
	float DustIntensity = 0.0f;
	float SparkIntensity = 0.0f;
};

struct HeavyCookoffState {
	float CookoffDurationS = 0.40f;
	bool InCookoff = true;
	bool PopTriggered = false;
	float PostPopTimeS = 0.0f;
	float JetIntensity = 0.0f;
	bool FlashWindow = false;
	float HullPitchRad = 0.0f;
	float HullRollRad = 0.0f;
	float HullLiftZ = 0.0f;
	bool BlowoutChunks = false;
};

struct HoverFailurePose {
	float DropZ = 0.0f;
	float PitchNoseDownRad = 0.0f;
	float RollRad = 0.0f;
	float YawSpinRad = 0.0f;
	float SkidX = 0.0f;
	float SkidY = 0.0f;
	float RoostertailIntensity = 0.0f;
};

struct SubtankStallPose {
	float BuryZ = 0.0f;
	float NoseDownPitchRad = 0.0f;
	float RollRad = 0.0f;
	float DrillShudder = 0.0f;
	float SoilEruptIntensity = 0.0f;
	float NapalmRuptureIntensity = 0.0f;
};

struct HmecLayerPose {
	float OffsetX = 0.0f;
	float OffsetY = 0.0f;
	float OffsetZ = 0.0f;
	float PitchRad = 0.0f;
	float RollRad = 0.0f;
	float YawRad = 0.0f;
	bool PodDetached = false;
	bool SlamImpactWindow = false;
};

struct WalkerWaistTopplePose {
	float ShakePx = 0.0f;
	float OverloadGlow = 0.0f;
	float LowerCrumpleFrac = 0.0f;
	float LowerDropPx = 0.0f;
	float UpperWaistSlipPx = 0.0f;
	float UpperToppleAngleRad = 0.0f;		// Sideways topple up to ~1.40 rad (~80 deg).
	float UpperSideSign = 1.0f;
	float UpperSinkDropPx = 0.0f;
	bool ImpactDustWindow = false;
	bool TurretPopped = false;
	float PostPopTimeS = 0.0f;
};

struct AircraftSpiralPose {
	float RollRad = 0.0f;
	float PitchNoseDownRad = 0.0f;
	float YawSpinRad = 0.0f;
	float ShakeLeptons = 0.0f;
	float FireIntensity = 0.0f;
	float SmokeIntensity = 0.0f;
};

struct AircraftBreakupPose {
	float SkidX = 0.0f;
	float SkidY = 0.0f;
	float YawRad = 0.0f;
	float RollRad = 0.0f;
	float PitchRad = 0.0f;
	float SparkIntensity = 0.0f;
	float DustIntensity = 0.0f;
	float Settling = 0.0f;		// 1 at the impact, 0 once it lies still.
};

struct ReactiveSinkPose {
	float SinkFraction = 0.0f;		// 0 = surface, 1 = completely submerged (capped at SHORE_SETTLE_MAX_SINK on shore).
	float ListPitchRad = 0.0f;		// Nose/tail list angle (forward list on broken ice/water).
	float RollRad = 0.0f;			// Dynamic wave rock / shore tilt.
	float IceFloeSpread = 0.0f;		// Outward push for angular pale-cyan ice floes.
	float IceFloeBobPx = 0.0f;		// Settling bob amplitude on broken ice.
	float PlumeSprayIntensity = 0.0f;	// Vertical spray plume + radial droplets.
	float FoamCollarIntensity = 0.0f;	// Churning waterline collar / surf foam.
	float ShockRingIntensity = 0.0f;	// Expanding surface foam/gas ring intensity.
	float SteamIntensity = 0.0f;		// Cold-water/ice warm engine steam hiss.
	float BubbleColumnIntensity = 0.0f;	// Rising air bubbles (up to 3.5s after submergence).
	float OilSlickRadiusFactor = 0.0f;	// Deep water spreading iridescent oil/fuel slick radius scale.
	float OilSlickAlpha = 0.0f;
	float MireGooIntensity = 0.0f;		// Swamp viscous mire splats & green gas bubbles.
	bool EmitsWaterSubmerge = true;
};


inline float Hash01(uint32_t a, uint32_t b)
{
	uint32_t x = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
	x ^= x >> 15;
	x *= 0x2C1B3C6Du;
	x ^= x >> 12;
	x *= 0x297A2D39u;
	x ^= x >> 15;
	return static_cast<float>(x >> 8) / 16777216.0f;
}


inline float HashSigned(uint32_t a, uint32_t b)
{
	return Hash01(a, b) * 2.0f - 1.0f;
}


inline bool Ascii_Equals_ICase(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) {
		return false;
	}
	while (*a != '\0' && *b != '\0') {
		int const ca = std::toupper(static_cast<unsigned char>(*a));
		int const cb = std::toupper(static_cast<unsigned char>(*b));
		if (ca != cb) {
			return false;
		}
		++a;
		++b;
	}
	return *a == '\0' && *b == '\0';
}


inline bool Ascii_Contains_ICase(char const * haystack, char const * needle)
{
	if (haystack == nullptr || needle == nullptr || *needle == '\0') {
		return false;
	}
	for (char const * p = haystack; *p != '\0'; ++p) {
		char const * h = p;
		char const * n = needle;
		while (*h != '\0' && *n != '\0' &&
			std::toupper(static_cast<unsigned char>(*h)) == std::toupper(static_cast<unsigned char>(*n))) {
			++h;
			++n;
		}
		if (*n == '\0') {
			return true;
		}
	}
	return false;
}


inline bool Equals_Any_ICase(char const * name, std::initializer_list<char const *> list)
{
	for (char const * item : list) {
		if (Ascii_Equals_ICase(name, item)) {
			return true;
		}
	}
	return false;
}


/// Returns true for SAPC: explodes cleanly into subterranean dirt clods & scrap with no lingering hull or drill-stall chassis.
inline bool Should_Bypass_Husk(char const * ini_name)
{
	return Ascii_Equals_ICase(ini_name, "SAPC");
}


/// Classifies a unit snapshot into its destruction physics archetype.
inline UnitArchetype Classify_Archetype(UnitProfile const & p)
{
	if (Ascii_Equals_ICase(p.IniName, "HMEC") || (p.IsVoxel && p.IsMech)) {
		return UnitArchetype::VoxelMech;
	}
	if (p.IsMech || Equals_Any_ICase(p.IniName, {"MMCH", "SMECH", "JUGG", "REAPER", "DEFENDER"})) {
		return UnitArchetype::SpriteWalker;
	}
	if (p.IsHover || Equals_Any_ICase(p.IniName, {"HVR", "TKTAXI", "TKSHTL"})) {
		return UnitArchetype::Hovercraft;
	}
	if (p.IsSubterranean || Equals_Any_ICase(p.IniName, {"SUBTANK", "SAPC"})) {
		return UnitArchetype::Subterranean;
	}
	if (Equals_Any_ICase(p.IniName, {"4TNK", "TD4TNK", "TD2TNK", "TD1TNK", "TTNK", "HARV", "MCV", "NMCV",
		"SONIC", "STNK", "ART2", "TDARTY", "TDMLRS", "TDM113", "TDFTNK", "WEED", "REPAIR", "FV", "APC", "TRAM", "ICBM",
		"TKCLNR", "TKMAIV"})) {
		return UnitArchetype::HeavyArmor;
	}
	if (p.IsHarvester || p.IsMCV) {
		return UnitArchetype::HeavyArmor;
	}
	if (Equals_Any_ICase(p.IniName, {"BGGY", "BIKE", "PICK", "CAR", "TDJEEP", "BUS", "TRUCK", "TRUCKA", "TRUCKB", "AMBU", "COP", "4X4",
		"TKKBOX", "TKKOBV", "TKKTR", "TKSHOB", "TKAMBU", "TKKEI", "TKDELV", "TKSEDN", "TKHATC", "TKMPV", "TKCPEX", "TKCVAN", "TKCROS"})) {
		return UnitArchetype::LightWheeled;
	}
	if (p.IsWheeled && !p.IsTracked && (p.Strength <= 0 || p.Strength <= 260) && p.SpeedVal >= 8) {
		return UnitArchetype::LightWheeled;
	}
	return UnitArchetype::HeavyArmor;
}


/// Determines whether a dying unit pops a detached turret/barrel or uses a multi-chunk hull blowout.
inline TurretDetachmentSpec Evaluate_Turret_Detachment(UnitProfile const & p, UnitArchetype arch)
{
	TurretDetachmentSpec out;
	if (Should_Bypass_Husk(p.IniName) || arch == UnitArchetype::Subterranean) {
		return out;
	}

	bool const known_turreted = Equals_Any_ICase(p.IniName,
		{"4TNK", "TD4TNK", "TD2TNK", "TD1TNK", "TTNK", "SONIC", "TDMLRS", "FV", "HVR", "TDJEEP", "MMCH", "JUGG", "TKCLNR", "TKMAIV"});
	bool const known_barreled = Equals_Any_ICase(p.IniName,
		{"4TNK", "TD4TNK", "TD2TNK", "TD1TNK", "TTNK", "MMCH", "JUGG"});
	bool const has_turret = p.HasVoxelTurret || p.HasShapeTurret || p.HasIfvTurret || p.HasTurretFlag || known_turreted;
	bool const has_barrel = p.HasVoxelBarrel || (has_turret && known_barreled);

	if (arch == UnitArchetype::LightWheeled) {
		out.HasTurretPop = has_turret;
		out.HasBarrelPop = has_barrel;
		return out;
	}
	if (arch == UnitArchetype::Hovercraft) {
		out.HasTurretPop = has_turret;
		out.HasBarrelPop = has_barrel;
		return out;
	}
	if (arch == UnitArchetype::SpriteWalker) {
		out.HasTurretPop = has_turret;
		out.HasBarrelPop = has_turret;
		return out;
	}
	if (arch == UnitArchetype::VoxelMech) {
		out.HasTurretPop = p.HasVoxelTurret;
		out.HasBarrelPop = p.HasVoxelBarrel;
		return out;
	}

	// HeavyArmor: every turreted vehicle pops its turret (+ barrel if equipped); turretless heavies (MCV, NMCV, HARV, etc.) blow out chunks.
	out.HasTurretPop = has_turret;
	out.HasBarrelPop = has_barrel;
	out.UseHullBlowout = !has_turret;
	return out;
}


/// Classifies the killing warhead for Proposal 4 elemental destruction effects.
inline WarheadEffect Classify_Warhead(WarheadProfile const & w)
{
	if (w.IsEMEffect || Ascii_Contains_ICase(w.IniName, "EMP")) {
		return WarheadEffect::EMP;
	}
	if (Ascii_Contains_ICase(w.IniName, "SONIC") || Ascii_Contains_ICase(w.IniName, "DISRUPT")) {
		return WarheadEffect::Sonic;
	}
	if (w.FromEnergyWeapon ||
		Ascii_Contains_ICase(w.IniName, "LASER") ||
		Ascii_Contains_ICase(w.IniName, "OBELISK") ||
		Ascii_Contains_ICase(w.IniName, "ION") ||
		Ascii_Contains_ICase(w.IniName, "RAIL") ||
		Ascii_Contains_ICase(w.IniName, "TESLA") ||
		Ascii_Contains_ICase(w.IniName, "PLASMA") ||
		Ascii_Contains_ICase(w.IniName, "ELEC") ||
		Ascii_Contains_ICase(w.IniName, "LIGHTNING") ||
		(w.IsSparky && !w.IsConventional && !w.IsFire)) {
		return WarheadEffect::ThermalEnergy;
	}
	if ((w.IsFire && !w.IsConventional) ||
		Ascii_Contains_ICase(w.IniName, "FIRE") ||
		Ascii_Contains_ICase(w.IniName, "NAPALM") ||
		Ascii_Contains_ICase(w.IniName, "FLAME") ||
		Ascii_Contains_ICase(w.IniName, "BURN") ||
		Ascii_Contains_ICase(w.IniName, "HELL") ||
		Ascii_Contains_ICase(w.IniName, "TANKOGAS")) {
		return WarheadEffect::FireNapalm;
	}
	if (w.IsVeinhole ||
		Ascii_Contains_ICase(w.IniName, "CHEM") ||
		Ascii_Contains_ICase(w.IniName, "TOXIN") ||
		Ascii_Contains_ICase(w.IniName, "ACID") ||
		Ascii_Contains_ICase(w.IniName, "GAS") ||
		Ascii_Contains_ICase(w.IniName, "TIB") ||
		Ascii_Contains_ICase(w.IniName, "VEIN") ||
		Ascii_Contains_ICase(w.IniName, "SLIME")) {
		return WarheadEffect::ChemTib;
	}
	return WarheadEffect::Standard;
}


/// Returns true if a ThermalEnergy kill completely vaporizes a light chassis instead of leaving a lingering husk.
inline bool Should_Vaporize_Husk(UnitArchetype arch, WarheadEffect wh)
{
	return arch == UnitArchetype::LightWheeled && wh == WarheadEffect::ThermalEnergy;
}


/// Classifies the cell terrain under a dying unit or crashing aircraft for reactive sinking vs solid Option 3A husks.
inline DeathEnvironment Classify_Environment(EnvironmentQuery const & q)
{
	if (q.OnBridge || q.HeightAGL > 104) {
		return DeathEnvironment::SolidLand;
	}
	if (q.IsSwampTile) {
		return DeathEnvironment::MutatedSwamp;
	}
	if (q.IsIceTile || (q.IsSnowTheater && q.IsWaterLand && q.HasAdjacentIce)) {
		return DeathEnvironment::BrokenIce;
	}
	if (q.IsShoreTile || q.IsBeachLand) {
		return DeathEnvironment::ShallowShore;
	}
	if (q.IsWaterLand) {
		return DeathEnvironment::DeepWater;
	}
	return DeathEnvironment::SolidLand;
}


inline float Smoothstep01(float t)
{
	float const u = std::clamp(t, 0.0f, 1.0f);
	return u * u * (3.0f - 2.0f * u);
}

/// Computes smoldering land husk timeline (rests ~5.75s on surface, slowly sinks & fades over ~5.25s, or 0.65s fast-clear when occupied).
inline HuskTimelineState Evaluate_Husk_Timeline(float t, float settle_delay_s, bool has_fast_clear,
	float fast_clear_start_t, WarheadEffect wh)
{
	HuskTimelineState s;
	float const tc = std::max(0.0f, t);
	float const linger_end = std::max(0.1f, settle_delay_s) + Look::HUSK_LINGER_S;

	float normal_dissolve = 0.0f;
	if (tc > linger_end) {
		normal_dissolve = std::clamp((tc - linger_end) / Look::HUSK_DISSOLVE_S, 0.0f, 1.0f);
	}

	float fast_dissolve = 0.0f;
	if (has_fast_clear && tc >= fast_clear_start_t) {
		fast_dissolve = std::clamp((tc - fast_clear_start_t) / Look::HUSK_FAST_CLEAR_S, 0.0f, 1.0f);
	}

	float const raw_u = std::clamp(std::max(normal_dissolve, fast_dissolve), 0.0f, 1.0f);
	float const smooth_u = Smoothstep01(raw_u);
	s.DissolveFraction = smooth_u;
	s.Dissolving = s.DissolveFraction > 0.001f;
	s.Visible = s.DissolveFraction < 0.999f;
	s.SinkFraction = smooth_u;

	float const char_ramp = std::clamp(tc / std::max(0.35f, settle_delay_s), 0.0f, 1.0f);
	s.CharFactor = 0.45f + 0.55f * char_ramp;

	float const fade_env = 1.0f - s.DissolveFraction;
	float const ember_cool = std::clamp(1.0f - (tc - settle_delay_s) / (Look::HUSK_LINGER_S * 0.95f), 0.15f, 1.0f);
	float const flicker = 0.72f + 0.28f * std::sin(13.0f * tc + 3.1f * std::sin(5.7f * tc));
	float const wh_boost = (wh == WarheadEffect::FireNapalm || wh == WarheadEffect::ThermalEnergy) ? 1.25f : 1.0f;
	s.EmberGlow = std::clamp(ember_cool * flicker * fade_env * wh_boost, 0.0f, 1.0f);

	float const smoke_life = std::clamp(1.0f - tc / (linger_end + Look::HUSK_DISSOLVE_S * 0.75f), 0.0f, 1.0f);
	s.SmokeIntensity = smoke_life * fade_env;
	return s;
}


/// Ballistic Z trajectory starting at z0 with upward velocity vz under gravity, rebounding once off ground_z.
/// Returns true while airborne; sets out_t_hit to the time of the primary impact.
inline bool Ballistic_Arc(float z0, float vz, float gravity, float t, float ground_z, float elasticity,
	float & out_z, float & out_t_hit, bool & out_bounced)
{
	out_t_hit = (vz + std::sqrt(std::max(0.0f, vz * vz + 2.0f * gravity * std::max(0.0f, z0 - ground_z)))) / std::max(gravity, 1.0f);
	if (t <= 0.0f) {
		out_z = z0;
		out_bounced = false;
		return true;
	}
	if (t < out_t_hit) {
		out_z = z0 + vz * t - 0.5f * gravity * t * t;
		out_bounced = false;
		return out_z > ground_z + 1.0f;
	}
	out_bounced = true;
	float const v_imp = std::sqrt(std::max(0.0f, vz * vz + 2.0f * gravity * std::max(0.0f, z0 - ground_z)));
	float const v_reb = v_imp * elasticity;
	float const tb = t - out_t_hit;
	float const hang2 = (2.0f * v_reb) / std::max(gravity, 1.0f);
	if (v_reb < 35.0f || tb >= hang2) {
		out_z = ground_z;
		return false;
	}
	out_z = ground_z + v_reb * tb - 0.5f * gravity * tb * tb;
	return out_z > ground_z + 1.0f;
}


/// Damped blast pitch/roll impulse and vertical recoil hop for a dying voxel chassis.
inline void Hull_Heave(float t, uint32_t seed, float & out_pitch, float & out_roll, float & out_lift_px)
{
	float const p_sign = (Hash01(seed, 11u) < 0.5f) ? -1.0f : 1.0f;
	float const r_sign = (Hash01(seed, 12u) < 0.5f) ? -1.0f : 1.0f;
	float const target_pitch = p_sign * (0.20f + 0.16f * Hash01(seed, 13u));
	float const target_roll = r_sign * (0.18f + 0.16f * Hash01(seed, 14u));
	float const settle = 1.0f - std::exp(-6.5f * std::max(t, 0.0f));
	float const ring = std::exp(-5.0f * std::max(t, 0.0f)) * std::sin(22.0f * std::max(t, 0.0f));
	out_pitch = target_pitch * settle + p_sign * 0.16f * ring;
	out_roll = target_roll * settle + r_sign * 0.14f * ring;
	out_lift_px = (t >= 0.0f && t < 0.34f) ? (4.5f * std::sin(Look::PI * t / 0.34f) * std::exp(-3.0f * t)) : 0.0f;
}


/// Smooth fade/sink fraction 0 (full) .. 1 (buried in crater/scorch) over the final HULL_SINK_S seconds.
inline float Hull_Sink_Share(float t, float total_chassis_s)
{
	float const start = total_chassis_s - Look::HULL_SINK_S;
	if (t <= start) {
		return 0.0f;
	}
	float const u = std::clamp((t - start) / Look::HULL_SINK_S, 0.0f, 1.0f);
	return u * u;
}


/// Sprite walker overload stagger + sheared buckling profile over WALKER_COLLAPSE_S.
inline void Walker_Buckle(float t, uint32_t seed, float & out_shake_px, float & out_overload,
	float & out_lean_share, float & out_drop_share)
{
	float const tc = std::max(t, 0.0f);
	if (tc < Look::WALKER_STAGGER_S) {
		float const u = tc / Look::WALKER_STAGGER_S;
		out_overload = 1.0f - 0.35f * u;
		out_shake_px = std::sin(52.0f * tc + Hash01(seed, 21u) * 6.283f) * (3.2f * (0.4f + 0.6f * u));
		out_lean_share = 0.0f;
		out_drop_share = 0.0f;
		return;
	}
	float const u = std::clamp((tc - Look::WALKER_STAGGER_S) / std::max(Look::WALKER_COLLAPSE_S - Look::WALKER_STAGGER_S, 0.01f), 0.0f, 1.0f);
	float const side = (Hash01(seed, 22u) < 0.5f) ? -1.0f : 1.0f;
	out_overload = std::max(0.0f, 0.65f * (1.0f - u * 2.5f));
	out_shake_px = std::sin(40.0f * tc) * (1.2f * (1.0f - u));
	out_lean_share = side * (u * u);
	out_drop_share = u * u;
}


/// Proposal 1: Light wheeled / cycle momentum kinematics (moving spin-out + barrel-roll skid vs stationary upward flip).
inline LightWheeledPose Evaluate_Light_Wheeled(float t, uint32_t seed, bool moving, float speed_norm, float fwd_x, float fwd_y)
{
	LightWheeledPose pose;
	float const tc = std::max(0.0f, t);
	float const spin_dir = (Hash01(seed, 31u) < 0.5f) ? -1.0f : 1.0f;

	if (moving && speed_norm > 0.12f) {
		float const s = std::clamp(speed_norm, 0.15f, 1.5f);
		float const skid_dur = 0.72f + 0.25f * s;
		float const u = std::clamp(tc / skid_dur, 0.0f, 1.0f);
		float const skid_ease = 1.0f - (1.0f - u) * (1.0f - u);
		float const total_skid_lep = (115.0f + 95.0f * Hash01(seed, 32u)) * s;

		// Forward momentum skid with lateral drift whip.
		float const lat_x = -fwd_y;
		float const lat_y = fwd_x;
		float const whip = spin_dir * (22.0f + 18.0f * Hash01(seed, 33u)) * skid_ease;
		pose.OffsetX = fwd_x * total_skid_lep * skid_ease + lat_x * whip;
		pose.OffsetY = fwd_y * total_skid_lep * skid_ease + lat_y * whip;

		pose.YawSpinRad = spin_dir * (2.6f + 2.8f * s) * skid_ease;
		float const roll_target = spin_dir * ((Hash01(seed, 34u) < 0.55f) ? 2.85f : 1.65f);
		pose.RollFlipRad = roll_target * std::clamp(tc / (skid_dur * 0.82f), 0.0f, 1.0f);
		pose.PitchFlipRad = 0.28f * std::sin(Look::PI * u) * (1.0f - 0.5f * u);

		float arc_z = 0.0f;
		float t_hit = 0.0f;
		bool bounced = false;
		Ballistic_Arc(0.0f, 105.0f + 55.0f * s, Look::GRAVITY, tc, 0.0f, 0.28f, arc_z, t_hit, bounced);
		pose.LiftZ = std::max(0.0f, arc_z);

		pose.SkidSpeedNorm = std::max(0.0f, (1.0f - u)) * s;
		pose.DustIntensity = (tc < skid_dur + 0.35f) ? std::clamp(1.0f - tc / (skid_dur + 0.35f), 0.0f, 1.0f) : 0.0f;
		pose.SparkIntensity = (tc < skid_dur) ? (0.4f + 0.6f * (1.0f - u)) : 0.0f;
		return pose;
	}

	// Stationary light kill: violent upward flip & overturned crash landing.
	float const flip_dur = 0.68f;
	float const u = std::clamp(tc / flip_dur, 0.0f, 1.0f);
	float arc_z = 0.0f;
	float t_hit = 0.0f;
	bool bounced = false;
	Ballistic_Arc(0.0f, 168.0f + 46.0f * Hash01(seed, 35u), Look::GRAVITY, tc, 0.0f, 0.24f, arc_z, t_hit, bounced);
	pose.LiftZ = std::max(0.0f, arc_z);
	pose.YawSpinRad = spin_dir * (0.65f + 0.9f * Hash01(seed, 36u)) * u;
	pose.RollFlipRad = spin_dir * (2.55f + 0.60f * Hash01(seed, 37u)) * u;
	pose.PitchFlipRad = -0.35f * std::sin(Look::PI * u) + 0.22f * u;
	pose.DustIntensity = (tc >= t_hit && tc < t_hit + 0.55f) ? (1.0f - (tc - t_hit) / 0.55f) : 0.0f;
	pose.SparkIntensity = (tc < flip_dur * 0.5f) ? (1.0f - 2.0f * tc / flip_dur) : 0.0f;
	return pose;
}


/// Proposal 1: Heavy armor / harvester / MCV / siege staggered 0.25-0.65s internal cook-off & turret/blowout timeline.
inline HeavyCookoffState Evaluate_Heavy_Cookoff(float t, uint32_t seed, bool has_turret)
{
	HeavyCookoffState st;
	float const tc = std::max(0.0f, t);
	float const cook_s = Look::COOKOFF_MIN_S + (Look::COOKOFF_MAX_S - Look::COOKOFF_MIN_S) * Hash01(seed, 41u);
	st.CookoffDurationS = cook_s;
	st.InCookoff = tc < cook_s;
	st.PopTriggered = tc >= cook_s;
	st.PostPopTimeS = std::max(0.0f, tc - cook_s);

	if (tc < cook_s) {
		float const u = tc / cook_s;
		st.JetIntensity = 0.55f + 0.45f * std::sin(28.0f * tc + Hash01(seed, 42u) * 6.283f);
		float const shudder = std::sin(46.0f * tc) * (0.04f + 0.05f * u);
		st.HullPitchRad = shudder;
		st.HullRollRad = -shudder * 0.85f;
		st.HullLiftZ = 0.0f;
		st.FlashWindow = tc >= cook_s - 0.07f;
		st.BlowoutChunks = false;
		return st;
	}

	// Post-cookoff recoil slam + resting pose.
	float const dt = st.PostPopTimeS;
	float lift_px = 0.0f;
	Hull_Heave(dt, seed ^ 0xA511E9B3u, st.HullPitchRad, st.HullRollRad, lift_px);
	st.HullLiftZ = lift_px * 3.2f;
	st.JetIntensity = (dt < 0.75f) ? (0.85f * (1.0f - dt / 0.75f)) : 0.0f;
	st.FlashWindow = dt < 0.16f;
	st.BlowoutChunks = !has_turret;
	return st;
}


/// Proposal 1: Hovercraft cushion failure drop, nose-in yawing skid, and roostertail intensity. It falls the whole height it floated
/// at (leptons), digs its nose in and drops back onto its floor: at rest it leans by a few degrees.
inline HoverFailurePose Evaluate_Hover_Failure(float t, uint32_t seed, bool moving, float speed_norm, float height)
{
	constexpr float DROP_S = 0.28f;
	constexpr float SETTLE_S = 0.46f;
	HoverFailurePose pose;
	float const tc = std::max(0.0f, t);
	float const spin_dir = (Hash01(seed, 51u) < 0.5f) ? -1.0f : 1.0f;

	float const drop_u = std::clamp(tc / DROP_S, 0.0f, 1.0f);
	pose.DropZ = -std::max(height, 0.0f) * (drop_u * drop_u);

	float const skid_dur = moving ? (0.78f + 0.28f * std::clamp(speed_norm, 0.2f, 1.4f)) : 0.55f;
	float const su = std::clamp(tc / skid_dur, 0.0f, 1.0f);
	float const ease = 1.0f - (1.0f - su) * (1.0f - su);

	float const skid_dist = moving ? ((95.0f + 85.0f * Hash01(seed, 52u)) * std::clamp(speed_norm, 0.25f, 1.4f)) : 28.0f;
	pose.SkidX = skid_dist * ease;
	pose.SkidY = spin_dir * (18.0f + 16.0f * Hash01(seed, 53u)) * ease;
	float const tilt = Smoothstep01(drop_u);
	float const settled = Smoothstep01((tc - DROP_S) / SETTLE_S);
	float const nose = 0.28f + 0.14f * Hash01(seed, 54u);
	float const side = 0.24f + 0.18f * Hash01(seed, 55u);
	pose.PitchNoseDownRad = tilt * (nose + (0.12f * nose - nose) * settled);
	pose.RollRad = spin_dir * tilt * (side + (0.12f * side - side) * settled);
	pose.YawSpinRad = spin_dir * (moving ? (1.8f + 1.4f * Hash01(seed, 56u)) : 0.75f) * ease;
	pose.RoostertailIntensity = (tc < skid_dur + 0.25f) ? std::clamp(1.0f - tc / (skid_dur + 0.25f), 0.0f, 1.0f) : 0.0f;
	return pose;
}


/// Proposal 1: SUBTANK (Devil's Tongue) nose-down drill stall half-buried with soil & napalm rupture.
inline SubtankStallPose Evaluate_Subtank_Stall(float t, uint32_t seed)
{
	SubtankStallPose pose;
	float const tc = std::max(0.0f, t);
	float const stall_u = std::clamp(tc / 0.42f, 0.0f, 1.0f);
	float const ease = 1.0f - (1.0f - stall_u) * (1.0f - stall_u);

	pose.NoseDownPitchRad = (0.68f + 0.18f * Hash01(seed, 61u)) * ease;
	float const r_sign = (Hash01(seed, 62u) < 0.5f) ? -1.0f : 1.0f;
	pose.RollRad = r_sign * (0.16f + 0.14f * Hash01(seed, 63u)) * ease;
	pose.BuryZ = -(18.0f + 10.0f * Hash01(seed, 64u)) * ease;
	pose.DrillShudder = (tc < 0.55f) ? std::sin(64.0f * tc) * (1.0f - tc / 0.55f) : 0.0f;
	pose.SoilEruptIntensity = (tc < 1.35f) ? std::clamp(1.0f - tc / 1.35f, 0.0f, 1.0f) : 0.0f;
	pose.NapalmRuptureIntensity = (tc < 1.80f) ? std::clamp(1.0f - tc / 1.80f, 0.0f, 1.0f) : 0.0f;
	return pose;
}


/// Proposal 2: Classifies an HMEC VXL layer from its bind/HVA-space center and bounding box half-extents.
/// Axis convention: +X = nose forward, +Y = left, +Z = up.
inline HmecLayerRole Classify_Hmec_Layer(float cx, float cy, float cz, float half_x, float half_y, float half_z)
{
	if (cz > 2.0f && std::fabs(cy) > 3.6f && half_x > half_y * 0.85f) {
		return (cy > 0.0f) ? HmecLayerRole::LeftPod : HmecLayerRole::RightPod;
	}
	if (cz < -1.0f || (cz < 1.2f && half_z > half_x * 0.78f && std::fabs(cy) > 1.2f)) {
		return (cy >= 0.0f) ? HmecLayerRole::LeftLeg : HmecLayerRole::RightLeg;
	}
	if (cz > 5.0f && half_x < 4.5f && half_y < 4.5f) {
		return HmecLayerRole::HeadOrTurret;
	}
	(void)cx;
	return HmecLayerRole::Torso;
}


/// Proposal 2: Multi-layer VXL kinematics for HMEC (buckling legs, torso ground slam, sheared railgun pods).
inline HmecLayerPose Evaluate_Hmec_Layer(HmecLayerRole role, float t, uint32_t seed)
{
	HmecLayerPose pose;
	float const tc = std::max(0.0f, t);
	float const side = (Hash01(seed, 71u) < 0.5f) ? -1.0f : 1.0f;
	constexpr float STAGGER_S = 0.28f;
	constexpr float SLAM_DUR_S = 0.72f;
	constexpr float SLAM_HIT_T = STAGGER_S + SLAM_DUR_S;

	if (tc < STAGGER_S) {
		float const u = tc / STAGGER_S;
		float const vib = std::sin(58.0f * tc + Hash01(seed, 72u) * 6.283f);
		pose.RollRad = vib * 0.06f * (0.4f + 0.6f * u);
		pose.PitchRad = std::cos(44.0f * tc) * 0.04f * u;
		if (role == HmecLayerRole::LeftPod || role == HmecLayerRole::RightPod) {
			float const pod_t = (role == HmecLayerRole::LeftPod) ? 0.20f : 0.44f;
			if (tc >= pod_t) {
				pose.PodDetached = true;
			}
		}
		return pose;
	}

	float const fall_u = std::clamp((tc - STAGGER_S) / SLAM_DUR_S, 0.0f, 1.0f);
	float const fall_ease = fall_u * fall_u;
	float const post_slam = std::max(0.0f, tc - SLAM_HIT_T);
	float const rebound = (post_slam > 0.0f && post_slam < 0.28f)
		? (std::sin(Look::PI * post_slam / 0.28f) * std::exp(-5.0f * post_slam)) : 0.0f;

	pose.SlamImpactWindow = (tc >= SLAM_HIT_T - 0.04f && tc <= SLAM_HIT_T + 0.14f);

	switch (role) {
		case HmecLayerRole::LeftLeg:
		case HmecLayerRole::RightLeg: {
			float const leg_s = (role == HmecLayerRole::LeftLeg) ? 1.0f : -1.0f;
			pose.PitchRad = (0.34f + 0.22f * leg_s * side) * fall_ease;
			pose.RollRad = leg_s * (0.42f + 0.18f * Hash01(seed, 73u)) * fall_ease;
			pose.YawRad = leg_s * 0.22f * fall_ease;
			pose.OffsetY = leg_s * 14.0f * fall_ease;
			pose.OffsetZ = -10.0f * fall_ease + 2.5f * rebound;
			break;
		}
		case HmecLayerRole::LeftPod:
		case HmecLayerRole::RightPod: {
			float const pod_start = (role == HmecLayerRole::LeftPod) ? 0.20f : 0.44f;
			if (tc < pod_start) {
				pose.PitchRad = 0.05f * std::sin(50.0f * tc);
				break;
			}
			pose.PodDetached = true;
			float const pt = tc - pod_start;
			float const pod_side = (role == HmecLayerRole::LeftPod) ? 1.0f : -1.0f;
			uint32_t const pseed = seed ^ ((role == HmecLayerRole::LeftPod) ? 0x1111u : 0x2222u);
			float const vz = 135.0f + 55.0f * Hash01(pseed, 74u);
			float z = 0.0f;
			float t_hit = 0.0f;
			bool bounced = false;
			bool const airborne = Ballistic_Arc(36.0f, vz, Look::GRAVITY, pt, -6.0f, 0.30f, z, t_hit, bounced);
			float const flight_t = airborne ? pt : std::min(pt, t_hit + 0.22f);
			pose.OffsetY = pod_side * (55.0f + 42.0f * Hash01(pseed, 75u)) * flight_t;
			pose.OffsetX = HashSigned(pseed, 76u) * 38.0f * flight_t;
			pose.OffsetZ = z - 36.0f;
			pose.RollRad = pod_side * (1.25f + 2.8f * flight_t);
			pose.PitchRad = 0.85f * flight_t * HashSigned(pseed, 77u);
			pose.YawRad = pod_side * 1.4f * flight_t;
			break;
		}
		case HmecLayerRole::HeadOrTurret:
		case HmecLayerRole::Torso:
		default: {
			pose.PitchRad = (0.44f + 0.16f * Hash01(seed, 78u)) * fall_ease - 0.08f * rebound;
			pose.RollRad = side * (0.48f + 0.24f * Hash01(seed, 79u)) * fall_ease + side * 0.06f * rebound;
			pose.YawRad = side * 0.24f * fall_ease;
			pose.OffsetX = 16.0f * fall_ease;
			pose.OffsetY = side * 14.0f * fall_ease;
			pose.OffsetZ = -26.0f * fall_ease + 5.0f * rebound;
			break;
		}
	}
	return pose;
}


/// Proposal 2: 2D sprite walker hip/waist horizontal shear + sideways ~80 deg topple + head/turret pop-off.
inline WalkerWaistTopplePose Evaluate_Walker_Waist_Topple(float t, uint32_t seed, bool has_turret)
{
	WalkerWaistTopplePose pose;
	float const tc = std::max(0.0f, t);
	float const side = (Hash01(seed, 81u) < 0.5f) ? -1.0f : 1.0f;
	pose.UpperSideSign = side;

	if (tc < Look::WALKER_STAGGER_S) {
		float const u = tc / Look::WALKER_STAGGER_S;
		pose.OverloadGlow = 1.0f - 0.30f * u;
		pose.ShakePx = std::sin(54.0f * tc + Hash01(seed, 82u) * 6.283f) * (3.2f * (0.35f + 0.65f * u));
		pose.TurretPopped = false;
		return pose;
	}

	float const fall_dur = std::max(Look::WALKER_COLLAPSE_S - Look::WALKER_STAGGER_S, 0.1f);
	float const u = std::clamp((tc - Look::WALKER_STAGGER_S) / fall_dur, 0.0f, 1.0f);
	float const accel = u * u;
	float const impact_rebound = (u >= 0.90f && u <= 1.0f) ? (std::sin(Look::PI * (u - 0.90f) / 0.10f) * 0.045f) : 0.0f;

	pose.OverloadGlow = std::max(0.0f, 0.70f * (1.0f - u * 2.4f));
	pose.ShakePx = std::sin(42.0f * tc) * (1.4f * (1.0f - u));
	pose.LowerCrumpleFrac = std::clamp(u * 1.15f, 0.0f, 1.0f);
	pose.LowerDropPx = 9.0f * pose.LowerCrumpleFrac;
	pose.UpperWaistSlipPx = side * (8.0f + 4.0f * Hash01(seed, 83u)) * accel;
	pose.UpperToppleAngleRad = side * ((1.38f + 0.07f * Hash01(seed, 84u)) * accel - impact_rebound);
	pose.UpperSinkDropPx = 11.0f * accel;
	pose.ImpactDustWindow = (tc >= Look::WALKER_COLLAPSE_S - 0.10f && tc <= Look::WALKER_COLLAPSE_S + 0.12f);

	float const pop_t = Look::WALKER_STAGGER_S + 0.06f;
	pose.TurretPopped = has_turret && tc >= pop_t;
	pose.PostPopTimeS = std::max(0.0f, tc - pop_t);
	return pose;
}


/// Proposal 5: Crashing airborne aircraft spiral/roll modulation in render space.
inline AircraftSpiralPose Evaluate_Aircraft_Spiral(float t, uint32_t seed, bool is_rotorcraft, float speed = 1.0f, int bank = 1)
{
	AircraftSpiralPose pose;
	float const tc = std::max(0.0f, t);
	float const dir = bank < 0 ? -1.0f : 1.0f;
	float const air = std::clamp(speed, 0.0f, 1.0f);
	float const roll_rate = 1.4f + (is_rotorcraft ? 0.35f : 0.8f) * air;
	float const yaw_rate = (is_rotorcraft ? 2.4f : 1.2f) * (0.35f + 0.65f * air);

	pose.RollRad = dir * roll_rate * tc;
	pose.YawSpinRad = dir * yaw_rate * tc;
	pose.PitchNoseDownRad = std::clamp(0.18f + 0.42f * tc, 0.0f, 0.85f);
	pose.ShakeLeptons = 10.0f * std::sin(38.0f * tc + Hash01(seed, 94u) * 6.283f);
	pose.FireIntensity = 0.70f + 0.30f * std::sin(22.0f * tc);
	pose.SmokeIntensity = 0.85f + 0.15f * std::cos(14.0f * tc);
	return pose;
}


/// Proposal 5: Post-impact skidding aircraft fuselage breakup kinematics on land.
inline AircraftBreakupPose Evaluate_Aircraft_Skid_Breakup(float t, uint32_t seed, float forward_speed_lep_s)
{
	AircraftBreakupPose pose;
	float const tc = std::max(0.0f, t);
	float const skid_dur = 0.85f;
	float const u = std::clamp(tc / skid_dur, 0.0f, 1.0f);
	float const ease = 1.0f - (1.0f - u) * (1.0f - u);
	float const spin_dir = (Hash01(seed, 96u) < 0.5f) ? -1.0f : 1.0f;

	float const skid_dist = std::clamp(forward_speed_lep_s * 0.42f, 65.0f, 210.0f);
	pose.SkidX = skid_dist * ease;
	pose.SkidY = spin_dir * 26.0f * ease;
	pose.YawRad = spin_dir * (1.35f + 1.15f * Hash01(seed, 97u)) * ease;
	pose.RollRad = spin_dir * (0.42f + 0.25f * Hash01(seed, 98u)) * ease;
	pose.PitchRad = 0.18f * (1.0f - ease) - 0.12f * ease;
	pose.SparkIntensity = (tc < skid_dur) ? (1.0f - u) : 0.0f;
	pose.DustIntensity = (tc < skid_dur + 0.45f) ? std::clamp(1.0f - tc / (skid_dur + 0.45f), 0.0f, 1.0f) : 0.0f;
	pose.Settling = 1.0f - ease;
	return pose;
}


/// How far an aircraft that struck the ground while rolling is from lying upright: it rolls on the way it did, unless it is nearly upright already.
inline float Roll_Left_To_Upright(float roll)
{
	float const full = 6.2831853f;
	float const turned = std::fmod(std::abs(roll), full);
	float const left = (turned < 0.3f * full) ? turned : turned - full;
	return roll < 0.0f ? -left : left;
}


/// Task 7: Environmentally reactive ice / water / shore / swamp sinking curves and particle envelopes.
inline ReactiveSinkPose Evaluate_Reactive_Sinking(DeathEnvironment env, float t, float sink_duration_s,
	uint32_t seed, bool is_cold_water)
{
	ReactiveSinkPose pose;
	float const tc = std::max(0.0f, t);
	float const dur = std::max(0.35f, sink_duration_s);
	float const raw_u = std::clamp(tc / dur, 0.0f, 1.0f);
	float const side = (Hash01(seed, 101u) < 0.5f) ? -1.0f : 1.0f;

	switch (env) {
		case DeathEnvironment::BrokenIce: {
			// Brief initial fracture hang, then nose-heavy plunge with outward ice floes, steam hiss, and bubbles.
			float const hang_u = std::clamp((tc - 0.14f) / std::max(0.25f, dur - 0.14f), 0.0f, 1.0f);
			pose.SinkFraction = hang_u * hang_u * (3.0f - 2.0f * hang_u);
			pose.ListPitchRad = 0.16f + (0.36f + 0.14f * Hash01(seed, 102u)) * pose.SinkFraction;
			pose.RollRad = side * (0.14f + 0.12f * std::sin(4.2f * tc)) * (0.3f + 0.7f * pose.SinkFraction);

			float const floe_u = std::clamp(tc / 1.15f, 0.0f, 1.0f);
			pose.IceFloeSpread = 1.0f - (1.0f - floe_u) * (1.0f - floe_u);
			pose.IceFloeBobPx = 2.6f * std::sin(3.4f * tc + Hash01(seed, 103u) * 6.283f) * std::clamp(1.0f - tc / 4.5f, 0.15f, 1.0f);

			pose.PlumeSprayIntensity = (tc < 0.85f) ? std::clamp(1.0f - tc / 0.85f, 0.0f, 1.0f) : 0.0f;
			pose.FoamCollarIntensity = (tc < dur + 0.90f) ? std::clamp(1.0f - std::max(0.0f, tc - dur * 0.6f) / (dur * 0.4f + 0.90f), 0.0f, 1.0f) : 0.0f;
			pose.ShockRingIntensity = (tc < 1.35f) ? std::clamp(1.0f - tc / 1.35f, 0.0f, 1.0f) : 0.0f;
			pose.SteamIntensity = (tc < 3.00f) ? std::clamp(1.0f - std::max(0.0f, tc - 0.45f) / 2.55f, 0.0f, 1.0f) : 0.0f;
			float const bub_end = dur + Look::WATER_BUBBLE_TAIL_S;
			pose.BubbleColumnIntensity = (tc < bub_end) ? std::clamp(1.0f - std::max(0.0f, tc - 0.35f) / std::max(0.5f, bub_end - 0.35f), 0.0f, 1.0f) : 0.0f;
			pose.OilSlickRadiusFactor = 0.0f;
			pose.OilSlickAlpha = 0.0f;
			pose.EmitsWaterSubmerge = true;
			break;
		}
		case DeathEnvironment::DeepWater: {
			pose.SinkFraction = raw_u * raw_u;
			pose.ListPitchRad = 0.12f + (0.28f + 0.14f * Hash01(seed, 104u)) * pose.SinkFraction;
			pose.RollRad = side * (0.18f + 0.14f * Hash01(seed, 105u)) * pose.SinkFraction;
			pose.PlumeSprayIntensity = (tc < 0.95f) ? std::clamp(1.0f - tc / 0.95f, 0.0f, 1.0f) : 0.0f;
			pose.FoamCollarIntensity = (tc < dur + 0.85f) ? std::clamp(1.0f - std::max(0.0f, tc - dur * 0.5f) / (dur * 0.5f + 0.85f), 0.0f, 1.0f) : 0.0f;
			pose.ShockRingIntensity = (tc < 1.65f) ? std::clamp(1.0f - tc / 1.65f, 0.0f, 1.0f) : 0.0f;
			pose.SteamIntensity = is_cold_water ? ((tc < 2.20f) ? std::clamp(1.0f - tc / 2.20f, 0.0f, 1.0f) : 0.0f) : 0.0f;
			float const bub_end = dur + Look::WATER_BUBBLE_TAIL_S;
			pose.BubbleColumnIntensity = (tc < bub_end) ? std::clamp(1.0f - std::max(0.0f, tc - 0.25f) / std::max(0.5f, bub_end - 0.25f), 0.0f, 1.0f) : 0.0f;
			float const slick_u = std::clamp(tc / Look::OIL_SLICK_LIFE_S, 0.0f, 1.0f);
			pose.OilSlickRadiusFactor = 0.35f + 2.45f * std::sqrt(slick_u);
			pose.OilSlickAlpha = (tc < 0.45f) ? (tc / 0.45f) : std::clamp(1.0f - (tc - 0.45f) / (Look::OIL_SLICK_LIFE_S - 0.45f), 0.0f, 1.0f);
			pose.EmitsWaterSubmerge = true;
			break;
		}
		case DeathEnvironment::ShallowShore: {
			// Tilts and settles half-submerged onto the shoal rather than plunging into bottomless abyss.
			float const ease = 1.0f - (1.0f - raw_u) * (1.0f - raw_u);
			pose.SinkFraction = Look::SHORE_SETTLE_MAX_SINK * ease;
			pose.ListPitchRad = (0.24f + 0.12f * Hash01(seed, 106u)) * ease;
			pose.RollRad = side * (0.20f + 0.14f * Hash01(seed, 107u)) * ease;
			pose.PlumeSprayIntensity = (tc < 0.60f) ? 0.55f * (1.0f - tc / 0.60f) : 0.0f;
			pose.FoamCollarIntensity = (tc < Look::SHORE_LINGER_S) ? (0.45f + 0.30f * std::sin(2.8f * tc)) * std::clamp(1.0f - tc / Look::SHORE_LINGER_S, 0.1f, 1.0f) : 0.0f;
			pose.ShockRingIntensity = (tc < Look::SHORE_LINGER_S) ? 0.45f * std::clamp(1.0f - tc / Look::SHORE_LINGER_S, 0.0f, 1.0f) : 0.0f;
			pose.BubbleColumnIntensity = (tc < 1.80f) ? 0.35f * (1.0f - tc / 1.80f) : 0.0f;
			pose.EmitsWaterSubmerge = false;
			break;
		}
		case DeathEnvironment::MutatedSwamp: {
			// Viscous suction bog-down + heavy bubbling toxic green swamp-gas mire.
			float const visc_u = std::pow(raw_u, 1.35f);
			pose.SinkFraction = visc_u;
			pose.ListPitchRad = (0.18f + 0.12f * Hash01(seed, 108u)) * visc_u;
			pose.RollRad = side * (0.16f + 0.12f * Hash01(seed, 109u)) * visc_u;
			pose.PlumeSprayIntensity = (tc < 0.55f) ? 0.25f * (1.0f - tc / 0.55f) : 0.0f;
			pose.FoamCollarIntensity = (tc < dur + 1.2f) ? 0.55f * std::clamp(1.0f - tc / (dur + 1.2f), 0.0f, 1.0f) : 0.0f;
			pose.MireGooIntensity = (tc < 3.80f) ? std::clamp(1.0f - std::max(0.0f, tc - 0.5f) / 3.30f, 0.0f, 1.0f) : 0.0f;
			pose.BubbleColumnIntensity = pose.MireGooIntensity * 0.85f;
			pose.EmitsWaterSubmerge = true;
			break;
		}
		case DeathEnvironment::SolidLand:
		default:
			break;
	}
	return pose;
}

}

#endif
