/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * GPU world view combat effects (shaderfx.h, docs/gpu_combat_effects.md). Render-only: reads
 * the simulation's objects while a frame is recorded and hands plain values to gpucfx.h and
 * gpulight.h. Never changes game state, never draws a simulation random number.
 */

#include "always.h"

#include "shaderfx.h"
#include "badlandsfloodruntime.h"
#include "burrowtrailmath.h"
#include "cratemath.h"
#include "gaslook.h"
#include "vfxdemo.h"
#include "sprite_replace.h"
#include "tibglow.h"
#include "vehdroppod.h"
#include "vehicledustmath.h"

#include "_map.h"
#include "_tactica.h"
#include "_theater.h"
#include "aircraft.h"
#include "amphibfx.h"
#include "anim.h"
#include "airctype.h"
#include "bgfxbackend.h"
#include "building.h"
#include "building3d.h"
#include "buildingcover.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "cell.h"
#include "cfxdepth.h"
#include "contrail.h"
#include "crate.h"
#include "devoptions.h"
#include "edgescenery.h"
#include "elevrail.h"
#include "ebolt.h"
#include "empfxmath.h"
#include "empsparkle.h"
#include "empulse.h"
#include "liqtibfxmath.h"
#include "nukefxmath.h"
#include "gasfx.h"
#include "globals.h"
#include "gpucfx.h"
#include "cfxfragment.h"
#include "gpubirds.h"
#include "gpucrowds.h"
#include "roadtraffic.h"
#include "simcrowd.h"
#include "gpulight.h"
#include "gpumesh.h"
#include "scenario.h"
#include "shapeset.h"
#include "shpmeta.h"
#include "treemesh.h"
#include "meshbuilding.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "goptions.h"
#include "gputerrain.h"
#include "building3d.h"
#include "growthlight.h"
#include "gpugrass.h"
#include "habitatmap.h"
#include "house.h"
#include "ilocos.h"
#include "infantry.h"
#include "infantry3d.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "ionblast.h"
#include "isotype.h"
#include "light.h"
#include "lightcon.h"
#include "lowbridge3d.h"
#include "overtype.h"
#include "overlay.hh"
#include "_rect.h"
#include "_rules.h"
#include "_vanim.h"
#include "_warhead.h"
#include "accessoptions.h"
#include "airjet.h"
#include "animtype.h"
#include "collapsefx.h"
#include "combat.h"
#include "rect.h"
#include "rules.h"
#include "scheme.h"
#include "tiberium.h"
#include "unit.h"
#include "unittype.h"
#include "vanim.h"
#include "viewdiag.h"
#include "vanimtype.h"
#include "warhead.h"
#include "laser.h"
#include "mechprint.h"
#include "particle.h"
#include "partsys.h"
#include "psystype.h"
#include "ptype.h"
#include "railfx.h"
#include "railtraffic.h"
#include "urbandirector.h"
#include "renderinterp.h"
#include "rgb.h"
#include "scenario.h"
#include "session.h"
#include "shapeset.h"
#include "shockmath.h"
#include "smudtype.h"
#include "spraynozzle.h"
#include "spritefx.h"
#include "stimer.h"
#include "structfx.h"
#include "tactical.h"
#include "techno.h"
#include "trackgap.h"
#include "trackmath.h"
#include "turretsink.h"
#include "terrain.h"
#include "terrtype.h"
#include "trafficsignal.h"
#include "treeburn.h"
#include "treelift.h"
#include "tube.hh"
#include "unitactivity.h"
#include "unitlamps.h"
#include "veingrip.h"
#include "veins3d.h"
#include "veintree.h"
#include "vector.h"
#include "vehicle3d.h"
#include "voxel.h"
#include "isoviewup.h"
#include "matrix3d.h"
#include "waterdisp.h"
#include "wave.h"
#include "weapon.h"
#include "wildlife.h"
#include "wildlight.h"
#include "_voxel.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

static void Wander_Sparks(void);


namespace {

namespace LB = ShaderFxLook::Beam;

unsigned _Serial = 0;		// GpuPost_Fx_Serial of the frame the counters below belong to.
int _Beams = 0;
int _Bolts = 0;
int _Curtains = 0;
int _Flashes = 0;
int _Tracers = 0;
int _Puffs = 0;
int _Motes = 0;
int _Sparks = 0;
int _Clouds = 0;
int _Shimmers = 0;
int _Hazes = 0;
std::vector<EMPulseClass const *> _EmpDrawn;	// Pulses this picture shows already.

static const float LEPTONS_TO_PX = 33.94f / 256.0f;	// Ground radius: pixels per lepton.


void Frame_Counters(void)
{
	unsigned const serial = GpuPost_Fx_Serial();
	if (serial != _Serial) {
		_Serial = serial;
		_Beams = 0;
		_Bolts = 0;
		_Curtains = 0;
		_Flashes = 0;
		_Tracers = 0;
		_Puffs = 0;
		_Motes = 0;
		_Sparks = 0;
		_Clouds = 0;
		_Shimmers = 0;
		_Hazes = 0;
		_EmpDrawn.clear();
	}
}


float Clock(void)
{
	// Wrapped so the shaders' sin(t * k) keeps float precision in long sessions.
	return static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 10000.0));
}


// Accessibility "Reduce flashes": the share of brightness explosion and meteor flashes keep.
float Flash_Scale(void)
{
	return (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? ShaderFxLook::Blast::REDUCED_FLASH : 1.0f;
}


/*
 * Where an object's effects sit: the interpolated coordinate the body is drawn at, or the raw
 * tick coordinate when it is not tracked.
 */
Coord Draw_Position(ObjectClass const * object)
{
	Coord c = object->Render_Coord();
	RenderInterp::Lerp(object, c);
	return c;
}


/*
 * What the player may see at a point: the rules the light gather uses for transient glows
 * (tactical.cpp): inside the local radar and mapped (unless debugging or observing), and not
 * under fog.
 */
bool Visible(Coord const & c)
{
	if (TacticalMap == nullptr) {
		return false;
	}
	Cell const cell = c.As_Cell();
	if (!Map.In_Radar(cell)) {
		return false;
	}
	if (Debug_Map || Debug_Unshroud) {
		return true;
	}
	if (MainWindow) {
		if ((!Map.In_Local_Radar(cell, true) && !EdgeScenery::Shows(cell)) || Map.Is_Shrouded_Apparent(c)) {
			return false;
		}
	}
	if (Scen != nullptr && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(c)) {
		return false;
	}
	return true;
}


// ---- VfxWater Rev 12 splash capture & Stock coordination (render-only, zero sim mutations) ----
inline bool VfxWater_Active(void)
{
	return VfxDemo::WaterSim && GpuSprite_Skip_Cpu;
}

bool Water_Surface_At(Coord const & at, int * out_ground_z = nullptr, bool ignore_bridge_z = false)
{
	Cell const cell = at.As_Cell();
	if (!Map.In_Radar(cell)) {
		return false;
	}
	int const gz = Map.Get_Height_GL(at);
	if (out_ground_z != nullptr) {
		*out_ground_z = gz;
	}
	CellClass const & c = Map[cell];
	if (!ignore_bridge_z && c.IsUnderBridge && at.Z >= gz + BRIDGE_LEPTON_HEIGHT / 2) {
		return false;
	}
	if (c.Land_Type() == LAND_WATER || BadlandsFlood::Is_Closed(cell)) {
		return true;
	}
	if (GpuTerrain_Water_Depth_At(at.X, at.Y) > 0.05f) {
		return true;
	}
	return GpuTerrain_Water_Share_At(at.X, at.Y) > 0.5f;
}

struct VfxSplashSeenEntry
{
	int LastFrame = -9999;
	float LastU = -1.0f;
	uint32_t Epoch = 0u;
};

struct WaterDebrisTrack
{
	Coord At;
	float Vx = 0.0f;
	float Vy = 0.0f;
	float Vz = 0.0f;
	int Seen = 0;
	bool Voxel = false;
};

struct WaterUnitTrack
{
	Coord Prev;
	Coord Curr;
	int Seen = 0;
	int LastChurnFrame = -9999;
	float Weight = 1.0f;
	int MaxStrength = 200;
	bool WasFalling = false;
	bool WasSinking = false;
};

struct WaterInfTrack
{
	Coord Prev;
	Coord Curr;
	int Seen = 0;
	bool Airborne = false;
};

struct WaterAirTrack
{
	Coord Prev;
	Coord Curr;
	int Seen = 0;
	int MaxStrength = 200;
};

std::unordered_map<uint64_t, VfxSplashSeenEntry> _VfxSplashSeen;
std::unordered_map<uint64_t, WaterDebrisTrack> _WaterDebris;
std::unordered_map<int, WaterUnitTrack> _WaterUnits;
std::unordered_map<int, WaterInfTrack> _WaterInfantry;
std::unordered_map<int, WaterAirTrack> _WaterAircraft;
int _WaterTrackFrame = -1;

void Track_Meteors(void);

void Clear_Water_Splash_Trackers(void)
{
	_VfxSplashSeen.clear();
	_WaterDebris.clear();
	_WaterUnits.clear();
	_WaterInfantry.clear();
	_WaterAircraft.clear();
	_WaterTrackFrame = -1;
}

bool Claim_Vfx_Splash_Key(uint64_t base_key, float u, uint64_t & out_source_key)
{
	if (_VfxSplashSeen.size() > 512u) {
		for (auto it = _VfxSplashSeen.begin(); it != _VfxSplashSeen.end(); ) {
			it = (Frame < it->second.LastFrame || Frame - it->second.LastFrame > 90) ? _VfxSplashSeen.erase(it) : std::next(it);
		}
	}
	auto found = _VfxSplashSeen.find(base_key);
	if (found == _VfxSplashSeen.end()) {
		_VfxSplashSeen[base_key] = VfxSplashSeenEntry{ Frame, u, 0u };
		out_source_key = base_key;
		return true;
	}
	VfxSplashSeenEntry & ent = found->second;
	bool const restarted = (Frame < ent.LastFrame) || (Frame - ent.LastFrame > 30) || (u < ent.LastU - 0.25f);
	ent.LastFrame = Frame;
	ent.LastU = u;
	if (!restarted) {
		return false;
	}
	ent.Epoch = (ent.Epoch + 1u) & 0xFFu;
	out_source_key = base_key ^ (static_cast<uint64_t>(ent.Epoch) << 48);
	return true;
}

void Track_Water_Splash_Entities(void)
{
	if (!VfxDemo::WaterSim || TacticalMap == nullptr) {
		return;
	}
	if (_WaterTrackFrame == Frame) {
		return;
	}
	if (_WaterTrackFrame >= 0 && (Frame < _WaterTrackFrame || Frame - _WaterTrackFrame > 30)) {
		Clear_Water_Splash_Trackers();
	}
	_WaterTrackFrame = Frame;
	Track_Meteors();

	float const tps = static_cast<float>(TICKS_PER_SECOND);

	// 1. Non-meteor bouncing VoxelAnims (turrets, hull chunks, PIECE, barrels) and bouncing Anims.
	for (int i = 0; i < VoxelAnims.Count(); ++i) {
		VoxelAnimClass const * v = VoxelAnims[i];
		if (v == nullptr || !v->IsActive || v->Class == nullptr || v->Class->IsMeteor) {
			continue;
		}
		uint64_t const key = (1ULL << 32) | static_cast<uint32_t>(v->ID);
		WaterDebrisTrack & tr = _WaterDebris[key];
		tr.At = Coord(static_cast<int>(v->MyCoord.X), static_cast<int>(v->MyCoord.Y), static_cast<int>(v->MyCoord.Z));
		tr.Vx = static_cast<float>(v->Velocity.X) * tps;
		tr.Vy = static_cast<float>(v->Velocity.Y) * tps;
		tr.Vz = static_cast<float>(v->Velocity.Z - v->Gravity) * tps;
		tr.Seen = Frame;
		tr.Voxel = true;
	}
	for (int i = 0; i < Anims.Count(); ++i) {
		AnimClass const * a = Anims[i];
		if (a == nullptr || !a->IsActive || !a->IsBouncing || a->Class == nullptr || a->Class->IsMeteor) {
			continue;
		}
		uint64_t const key = static_cast<uint32_t>(a->ID);
		WaterDebrisTrack & tr = _WaterDebris[key];
		tr.At = Coord(static_cast<int>(a->Bounce.MyCoord.X), static_cast<int>(a->Bounce.MyCoord.Y), static_cast<int>(a->Bounce.MyCoord.Z));
		tr.Vx = static_cast<float>(a->Bounce.Velocity.X) * tps;
		tr.Vy = static_cast<float>(a->Bounce.Velocity.Y) * tps;
		tr.Vz = static_cast<float>(a->Bounce.Velocity.Z - a->Bounce.Gravity) * tps;
		tr.Seen = Frame;
		tr.Voxel = false;
	}
	for (auto it = _WaterDebris.begin(); it != _WaterDebris.end(); ) {
		if (it->second.Seen != Frame) {
			int const gap = Frame - it->second.Seen;
			if (gap >= 1 && gap <= 3) {
				WaterDebrisTrack const & tr = it->second;
				int gz = tr.At.Z;
				Coord hit = tr.At;
				if (Water_Surface_At(hit, &gz, true) && tr.At.Z - gz <= BRIDGE_LEPTON_HEIGHT / 2 + 120) {
					hit.Z = gz;
					if (Visible(hit)) {
						VfxDemo::WaterImpactDesc desc{};
						desc.SourceKey = (4ULL << 56) | (it->first & 0x00FFFFFFFFFFFFFFULL);
						desc.WX = static_cast<float>(hit.X);
						desc.WY = static_cast<float>(hit.Y);
						desc.WZ = static_cast<float>(gz);
						desc.VelX = std::clamp(tr.Vx, -650.0f, 650.0f);
						desc.VelY = std::clamp(tr.Vy, -650.0f, 650.0f);
						desc.VelZ = std::clamp(tr.Vz, -800.0f, -180.0f);
						desc.HasVelocity = true;
						desc.Regime = VfxDemo::WATER_IMP_BLUFF;
						desc.Strength = tr.Voxel ? 0.65f : 0.45f;
						desc.FootprintLep = tr.Voxel ? 30.0f : 22.0f;
						desc.AllowMerge = true;
						VfxDemo::Record_Water_Impact_Ex(desc);
					}
				}
			}
			it = _WaterDebris.erase(it);
		} else {
			++it;
		}
	}

	// 2. Falling & sinking Units (bridge collapse plunges, ice breaks, sustained sinking churn).
	for (int i = 0; i < Units.Count(); ++i) {
		UnitClass const * u = Units[i];
		if (u == nullptr || !u->IsActive || u->IsInLimbo || u->ID <= 0 || u->Class == nullptr) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<UnitClass *>(u)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		Coord const cur = u->PositionCoord;
		auto found = _WaterUnits.find(u->ID);
		bool const fresh = (found == _WaterUnits.end());
		WaterUnitTrack & tr = fresh ? _WaterUnits[u->ID] : found->second;
		if (fresh) {
			tr.Prev = cur;
			tr.LastChurnFrame = -9999;
		} else {
			tr.Prev = tr.Curr;
		}
		tr.Curr = cur;
		tr.Seen = Frame;
		tr.Weight = static_cast<float>(u->Class->Weight);
		tr.MaxStrength = std::max(u->Class->MaxStrength, 100);
		float const mass_scale = std::clamp(
			0.5f * std::sqrt(std::max(tr.Weight, 0.5f) / 2.5f)
			+ 0.5f * std::sqrt(static_cast<float>(tr.MaxStrength) / 400.0f),
			0.65f, 1.55f);

		if (u->IsSinking) {
			int gz = cur.Z;
			if (!tr.WasSinking && Water_Surface_At(cur, &gz, true)) {
				Coord hit(cur.X, cur.Y, gz);
				if (Visible(hit) && !VfxDemo::Has_Recent_Water_Impact(hit, 96.0f, 0.20f)) {
					VfxDemo::WaterImpactDesc desc{};
					desc.SourceKey = (5ULL << 56) | static_cast<uint64_t>(static_cast<uint32_t>(u->ID));
					desc.WX = static_cast<float>(hit.X);
					desc.WY = static_cast<float>(hit.Y);
					desc.WZ = static_cast<float>(gz);
					desc.VelZ = -260.0f;
					desc.HasVelocity = true;
					desc.Regime = VfxDemo::WATER_IMP_BLUFF;
					desc.Strength = std::clamp(1.05f * mass_scale, 0.80f, 1.65f);
					desc.FootprintLep = std::clamp(56.0f * mass_scale, 42.0f, 92.0f);
					desc.AllowMerge = false;
					VfxDemo::Record_Water_Impact_Ex(desc);
				}
				tr.LastChurnFrame = Frame;
			} else if (Frame - tr.LastChurnFrame >= 8 && Water_Surface_At(cur, &gz, true)) {
				Coord hit(cur.X, cur.Y, gz);
				if (Visible(hit)) {
					VfxDemo::WaterImpactDesc desc{};
					desc.SourceKey = 0u;
					desc.WX = static_cast<float>(hit.X);
					desc.WY = static_cast<float>(hit.Y);
					desc.WZ = static_cast<float>(gz);
					desc.VelZ = -140.0f;
					desc.HasVelocity = true;
					desc.Regime = VfxDemo::WATER_IMP_BLUFF;
					desc.Strength = std::clamp(0.28f * mass_scale, 0.20f, 0.50f);
					desc.FootprintLep = std::clamp(32.0f * mass_scale, 22.0f, 54.0f);
					desc.AllowMerge = false;
					VfxDemo::Record_Water_Impact_Ex(desc);
				}
				tr.LastChurnFrame = Frame;
			}
		}
		tr.WasFalling = u->IsFalling;
		tr.WasSinking = u->IsSinking;
	}
	for (auto it = _WaterUnits.begin(); it != _WaterUnits.end(); ) {
		if (it->second.Seen != Frame) {
			WaterUnitTrack const & tr = it->second;
			int const gap = Frame - tr.Seen;
			if (tr.WasFalling && gap >= 1 && gap <= 3) {
				int gz = tr.Curr.Z;
				if (Water_Surface_At(tr.Curr, &gz, true) && tr.Curr.Z - gz <= BRIDGE_LEPTON_HEIGHT + 2 * LEVEL_LEPTON_H) {
					Coord hit(tr.Curr.X, tr.Curr.Y, gz);
					if (Visible(hit)) {
						float const mass_scale = std::clamp(
							0.5f * std::sqrt(std::max(tr.Weight, 0.5f) / 2.5f)
							+ 0.5f * std::sqrt(static_cast<float>(tr.MaxStrength) / 400.0f),
							0.65f, 1.55f);
						VfxDemo::WaterImpactDesc desc{};
						desc.SourceKey = (5ULL << 56) | static_cast<uint64_t>(static_cast<uint32_t>(it->first));
						desc.WX = static_cast<float>(hit.X);
						desc.WY = static_cast<float>(hit.Y);
						desc.WZ = static_cast<float>(gz);
						desc.VelX = std::clamp(static_cast<float>(tr.Curr.X - tr.Prev.X) * tps, -500.0f, 500.0f);
						desc.VelY = std::clamp(static_cast<float>(tr.Curr.Y - tr.Prev.Y) * tps, -500.0f, 500.0f);
						desc.VelZ = std::clamp(static_cast<float>(tr.Curr.Z - tr.Prev.Z) * tps, -900.0f, -340.0f);
						desc.HasVelocity = true;
						desc.Regime = VfxDemo::WATER_IMP_BLUFF;
						desc.Strength = std::clamp(1.25f * mass_scale, 0.90f, 1.85f);
						desc.FootprintLep = std::clamp(62.0f * mass_scale, 46.0f, 95.0f);
						desc.AllowMerge = false;
						VfxDemo::Record_Water_Impact_Ex(desc);
					}
				}
			}
			it = _WaterUnits.erase(it);
		} else {
			++it;
		}
	}

	// 3. Falling / tumbling / knockback Infantry plunging into water.
	for (int i = 0; i < Infantry.Count(); ++i) {
		InfantryClass const * inf = Infantry[i];
		if (inf == nullptr || !inf->IsActive || inf->IsInLimbo || inf->ID <= 0) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<InfantryClass *>(inf)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		bool const airborne = inf->IsFalling || inf->Doing == DO_TUMBLE || inf->HeightAGL > 10;
		auto found = _WaterInfantry.find(inf->ID);
		if (!airborne && found == _WaterInfantry.end()) {
			continue;
		}
		Coord const cur = inf->PositionCoord;
		WaterInfTrack & tr = (found == _WaterInfantry.end()) ? _WaterInfantry[inf->ID] : found->second;
		if (found == _WaterInfantry.end()) {
			tr.Prev = cur;
		} else {
			tr.Prev = tr.Curr;
		}
		tr.Curr = cur;
		tr.Seen = Frame;
		if (!airborne && tr.Airborne) {
			int gz = cur.Z;
			if (Water_Surface_At(cur, &gz, false)) {
				Coord hit(cur.X, cur.Y, gz);
				if (Visible(hit)) {
					VfxDemo::WaterImpactDesc desc{};
					desc.SourceKey = (6ULL << 56) | static_cast<uint64_t>(static_cast<uint32_t>(inf->ID));
					desc.WX = static_cast<float>(hit.X);
					desc.WY = static_cast<float>(hit.Y);
					desc.WZ = static_cast<float>(gz);
					desc.VelX = std::clamp(static_cast<float>(tr.Curr.X - tr.Prev.X) * tps, -480.0f, 480.0f);
					desc.VelY = std::clamp(static_cast<float>(tr.Curr.Y - tr.Prev.Y) * tps, -480.0f, 480.0f);
					desc.VelZ = std::clamp(static_cast<float>(tr.Curr.Z - tr.Prev.Z) * tps, -760.0f, -260.0f);
					desc.HasVelocity = true;
					desc.Regime = VfxDemo::WATER_IMP_BLUFF;
					desc.Strength = 0.62f;
					desc.FootprintLep = 26.0f;
					desc.AllowMerge = false;
					VfxDemo::Record_Water_Impact_Ex(desc);
				}
			}
		}
		tr.Airborne = airborne;
	}
	for (auto it = _WaterInfantry.begin(); it != _WaterInfantry.end(); ) {
		if (it->second.Seen != Frame) {
			WaterInfTrack const & tr = it->second;
			int const gap = Frame - tr.Seen;
			if (tr.Airborne && gap >= 1 && gap <= 3) {
				int gz = tr.Curr.Z;
				if (Water_Surface_At(tr.Curr, &gz, true) && tr.Curr.Z - gz <= BRIDGE_LEPTON_HEIGHT + 2 * LEVEL_LEPTON_H) {
					Coord hit(tr.Curr.X, tr.Curr.Y, gz);
					if (Visible(hit)) {
						VfxDemo::WaterImpactDesc desc{};
						desc.SourceKey = (6ULL << 56) | static_cast<uint64_t>(static_cast<uint32_t>(it->first));
						desc.WX = static_cast<float>(hit.X);
						desc.WY = static_cast<float>(hit.Y);
						desc.WZ = static_cast<float>(gz);
						desc.VelX = std::clamp(static_cast<float>(tr.Curr.X - tr.Prev.X) * tps, -480.0f, 480.0f);
						desc.VelY = std::clamp(static_cast<float>(tr.Curr.Y - tr.Prev.Y) * tps, -480.0f, 480.0f);
						desc.VelZ = std::clamp(static_cast<float>(tr.Curr.Z - tr.Prev.Z) * tps, -760.0f, -280.0f);
						desc.HasVelocity = true;
						desc.Regime = VfxDemo::WATER_IMP_BLUFF;
						desc.Strength = 0.62f;
						desc.FootprintLep = 26.0f;
						desc.AllowMerge = false;
						VfxDemo::Record_Water_Impact_Ex(desc);
					}
				}
			}
			it = _WaterInfantry.erase(it);
		} else if (!it->second.Airborne) {
			it = _WaterInfantry.erase(it);
		} else {
			++it;
		}
	}

	// 4. Crashing Aircraft (IsRocking / Strength <= 0) plunging diagonally into water.
	for (int i = 0; i < Aircraft.Count(); ++i) {
		AircraftClass const * a = Aircraft[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo || a->ID <= 0 || a->Class == nullptr) {
			continue;
		}
		if (!a->IsRocking && a->Strength > 0) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<AircraftClass *>(a)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		Coord const cur = a->PositionCoord;
		auto found = _WaterAircraft.find(a->ID);
		WaterAirTrack & tr = (found == _WaterAircraft.end()) ? _WaterAircraft[a->ID] : found->second;
		tr.Prev = (found == _WaterAircraft.end()) ? cur : tr.Curr;
		tr.Curr = cur;
		tr.Seen = Frame;
		tr.MaxStrength = std::max(a->Class->MaxStrength, 150);
	}
	for (auto it = _WaterAircraft.begin(); it != _WaterAircraft.end(); ) {
		if (it->second.Seen != Frame) {
			WaterAirTrack const & tr = it->second;
			int const gap = Frame - tr.Seen;
			if (gap >= 1 && gap <= 3) {
				int gz = tr.Curr.Z;
				if (Water_Surface_At(tr.Curr, &gz, true)) {
					Coord hit(tr.Curr.X, tr.Curr.Y, gz);
					if (Visible(hit)) {
						VfxDemo::WaterImpactDesc desc{};
						desc.SourceKey = (7ULL << 56) | static_cast<uint64_t>(static_cast<uint32_t>(it->first));
						desc.WX = static_cast<float>(hit.X);
						desc.WY = static_cast<float>(hit.Y);
						desc.WZ = static_cast<float>(gz);
						desc.VelX = std::clamp(static_cast<float>(tr.Curr.X - tr.Prev.X) * tps, -700.0f, 700.0f);
						desc.VelY = std::clamp(static_cast<float>(tr.Curr.Y - tr.Prev.Y) * tps, -700.0f, 700.0f);
						desc.VelZ = std::clamp(static_cast<float>(tr.Curr.Z - tr.Prev.Z) * tps, -900.0f, -320.0f);
						desc.HasVelocity = true;
						desc.Regime = VfxDemo::WATER_IMP_HEAVY;
						desc.Strength = std::clamp(1.10f + static_cast<float>(tr.MaxStrength) / 600.0f, 1.15f, 1.75f);
						desc.FootprintLep = 70.0f;
						desc.AllowMerge = true;
						VfxDemo::Record_Water_Impact_Ex(desc);
					}
				}
			}
			it = _WaterAircraft.erase(it);
		} else {
			++it;
		}
	}
}


// View pixels (the tactical rectangle's top left is 0, 0) of a world point.
void Project(Coord const & c, float & x, float & y)
{
	Point2D p(0, 0);
	TacticalMap->Coord_To_Pixel(c, p);
	x = static_cast<float>(p.X);
	y = static_cast<float>(p.Y);
}


// Depth offset of a world point (vs_cfx.sc): the CPU's depth-line convention (laser.cpp).
float Depth(Coord const & c, float bias = 2.0f)
{
	return -static_cast<float>(Tactical::Z_Lepton_To_Pixel(c.Z)) - bias;
}


// Projectiles match BulletClass::Draw_It's -30 ZAdjust so shots, tracers, and missiles clear
// flat building pads/ramps while still occluding behind taller foreground structures.
float const PROJECTILE_NEARER = 30.0f;

float Projectile_Depth(Coord const & c, float extra_bias = 0.0f)
{
	return -static_cast<float>(Tactical::Z_Lepton_To_Pixel(c.Z)) - PROJECTILE_NEARER - extra_bias;
}


/*
 * Depth offset for a shape lying on the ground or water surface at a point: calibrated against
 * the terrain pass's own depth at that cell (GpuTerrain_Ground_Depth, read-only), so the shape
 * passes the depth test on ground at its own height and fails where terrain, a cliff or a
 * building stands in front of it. margin moves it that many depth units toward the viewer.
 * Falls back to the depth-line convention (Depth) where the tile gives no depth there.
 */
float Ground_Depth(Coord const & at, float margin)
{
	Cell const cell = at.As_Cell();
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	float x, y;
	Project(g, x, y);
	int stored = 0;
	if (GpuTerrain_Ground_Depth(cell.X, cell.Y, static_cast<int>(x), static_cast<int>(y), &stored)) {
		// vs_cfx.sc: depth = 0x8000 - row + offset.
		return static_cast<float>(stored) - (32768.0f - std::floor(y)) - margin;
	}
	return Depth(g, margin);
}


// Ground_Depth for a shape drawn at pixel row 'row' above a ground point: keeps the same effective depth along the quad.
float Ground_Depth_Row(Coord const & at, float margin, float row)
{
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	float x, y;
	Project(g, x, y);
	return Ground_Depth(at, margin) + (row - std::floor(y));
}


/*
 * Heat shimmer (gpupost.h GpuPost_Fx_Scene_Heat, kind 5 of the scene pass): only where the source
 * and every point SAFE_LEPTONS round it are seen, so nothing is ever bent across a shroud or fog
 * edge; the scene pass runs before the shroud and every interface layer, so the interface is
 * never distorted.
 */
bool Can_Shimmer(Coord const & at, float px)
{
	namespace LH = ShaderFxLook::Heat;
	if (_Shimmers >= LH::MAX_SHIMMERS || px <= 0.05f || !GpuPost_Fx_Scene_Recording()) {
		return false;
	}
	int const s = static_cast<int>(LH::SAFE_LEPTONS);
	return Visible(at) && Visible(Coord(at.X + s, at.Y, at.Z)) && Visible(Coord(at.X - s, at.Y, at.Z))
		&& Visible(Coord(at.X, at.Y + s, at.Z)) && Visible(Coord(at.X, at.Y - s, at.Z));
}


// lift_px raises the centre above the point; the depth is the point's own and 'nearer' before that, so a building standing in
// front is not bent.
void Shimmer(Coord const & at, float lift_px, float rx, float ry, float px, unsigned seed, float nearer = 12.0f)
{
	namespace LH = ShaderFxLook::Heat;
	if (!Can_Shimmer(at, px)) {
		return;
	}
	float x, y;
	Project(at, x, y);
	float const z = 32768.0f - y + Depth(at, nearer);
	GpuPost_Fx_Scene_Heat(x + 0.5f, y - lift_px + 0.5f, rx, ry, px, LH::RISE, Clock(), ShaderFX::Hash(seed, 61u), z);
	_Shimmers++;
}


// The shimmer of a flier's jet or engine at its own place in the view, with its own depth offset there and what 'own' adds to
// that among the fliers: the machine it belongs to is not bent where it is nearer. seen_at: the machine, for what the player sees.
void Shimmer_On(Coord const & seen_at, float x, float y, float z, float own, float rx, float ry, float px, unsigned seed)
{
	namespace LH = ShaderFxLook::Heat;
	if (!Can_Shimmer(seen_at, px)) {
		return;
	}
	float const key = 32768.0f - y + z;
	GpuPost_Fx_Scene_Heat(x + 0.5f, y + 0.5f, rx, ry, px, LH::RISE, Clock(), ShaderFX::Hash(seed, 61u), key, false, key + own);
	_Shimmers++;
}


// Ambient haze (Heat MAX_HAZES): the shimmer over the ground; untested against depth by default,
// or depth-tested against bridges/structures when depth_tested is true (e.g. Tiberium field shimmer).
void Haze_Shimmer(Coord const & at, float rx, float ry, float px, unsigned seed, bool depth_tested = false)
{
	namespace LH = ShaderFxLook::Heat;
	if (_Hazes >= LH::MAX_HAZES || px <= 0.05f || !GpuPost_Fx_Scene_Recording() || !Visible(at)) {
		return;
	}
	float x, y;
	Project(at, x, y);
	float z = GPU_FX_NO_DEPTH;
	if (depth_tested) {
		z = 32768.0f - y + Ground_Depth(at, 3.0f);
	}
	GpuPost_Fx_Scene_Heat(x + 0.5f, y + 0.5f, rx, ry, px, LH::HAZE_RISE, Clock(), ShaderFX::Hash(seed, 67u), z, depth_tested);
	_Hazes++;
}


void Rgb_Unit(RGBClass const & c, float & r, float & g, float & b)
{
	int const m = std::max({ int(c.Get_Red()), int(c.Get_Green()), int(c.Get_Blue()), 1 });
	r = static_cast<float>(c.Get_Red()) / static_cast<float>(m);
	g = static_cast<float>(c.Get_Green()) / static_cast<float>(m);
	b = static_cast<float>(c.Get_Blue()) / static_cast<float>(m);
}


float Life_Fade(float age, float hold)
{
	if (age <= hold) {
		return 1.0f;
	}
	float const f = std::clamp(1.0f - (age - hold) / std::max(1.0f - hold, 0.01f), 0.0f, 1.0f);
	return f * f;
}


float Laser_Age(LaserDrawClass const & l)
{
	float const stage = static_cast<float>(l.Fetch_Stage()) + std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	return std::clamp(stage / static_cast<float>(std::max(l.Duration, 1)), 0.0f, 1.0f);
}


bool Laser_Visible(LaserDrawClass const & l)
{
	if (l.FxStyle == LaserDrawClass::FX_LIGHTNING || l.FxStyle == LaserDrawClass::FX_ION_LIGHTNING) {
		return Visible(l.FxAnchor);
	}
	return Visible(l.Start) || Visible(l.End);
}


unsigned Coord_Key(Coord const & c)
{
	return static_cast<unsigned>(c.X) * 73856093u ^ static_cast<unsigned>(c.Y) * 19349663u ^ static_cast<unsigned>(c.Z) * 83492791u;
}


/*
 * FLASH lights spaced along a beam, so it lights what it passes (gpulight.h; the HDR and the
 * bloom take them like any flash).
 */
void Beam_Lights(Coord const & a, Coord const & b, float r, float g, float bl, float strength)
{
	if (strength <= 0.01f) {
		return;
	}
	float const len = static_cast<float>((b - a).Length());
	int const n = std::clamp(static_cast<int>(len / LB::LIGHT_SPACING_LEPTONS) + 1, 1, LB::LIGHT_MAX_PER_BEAM);
	for (int i = 0; i < n; i++) {
		float const t = (n == 1) ? 0.5f : static_cast<float>(i) / static_cast<float>(n - 1);
		Coord const at = Lerp(a, b, t);
		if (!Visible(at)) {
			continue;
		}
		GpuWorldLight l;
		l.Kind = GPU_LIGHT_POINT;
		l.X = static_cast<float>(at.X);
		l.Y = static_cast<float>(at.Y);
		l.Z = static_cast<float>(at.Z);
		l.Reach = LB::LIGHT_REACH_LEPTONS;
		l.R = std::min(0.92f, r * strength);
		l.G = std::min(0.92f, g * strength);
		l.B = std::min(0.92f, bl * strength);
		l.KZ = 1.0f;
		float sx = 0.0f;
		float sy = 0.0f;
		Project(at, sx, sy);
		l.ScreenX = sx;
		l.ScreenY = sy;
		l.ScreenR = LB::LIGHT_REACH_LEPTONS * LEPTONS_TO_PX;
		GpuLight_Add(GPU_LIGHT_FLASH, l);
	}
}


// The ion storm slider on the Developer page, halved with Reduce flashes.
float Bolt_Scale(void)
{
	return std::min(Dev_Look(DEVLOOK_ION_STORM), 1.5f) * (IonStormClass::Render_Ion_Calm() ? 0.5f : 1.0f);
}


float Bolt_Ion_Share(LaserDrawClass const & l)
{
	if (l.FxStyle == LaserDrawClass::FX_ION_LIGHTNING) {
		return 1.0f;
	}
	return std::clamp(IonStormClass::Render_Tiberium_Charge(), 0.0f, 1.0f);
}


float Bolt_Envelope(float age, unsigned bolt_key, bool is_ion, bool calm)
{
	if (calm) {
		return Life_Fade(age, LB::BOLT_HOLD);
	}
	// Blinding return stroke -> brief inter-stroke dip -> dart re-strike surge -> ionized plasma decay.
	float const h = ShaderFX::Hash(bolt_key, 0x71A5u);
	float const restrike = (is_ion || h > 0.35f) ? (0.76f + 0.28f * h) : 0.48f;
	if (age < 0.16f) {
		float const u = age / 0.16f;
		return 1.08f - 0.34f * u * u;
	}
	if (age < 0.28f) {
		float const u = (age - 0.16f) / 0.12f;
		return 0.42f + 0.26f * (1.0f - u);
	}
	if (age < 0.46f) {
		float const u = (age - 0.28f) / 0.18f;
		return 0.38f + (restrike - 0.38f) * std::sin(3.14159265f * u);
	}
	float const u = std::clamp((age - 0.46f) / 0.54f, 0.0f, 1.0f);
	return 0.62f * std::pow(1.0f - u, 1.65f);
}


/*
 * A Tiberium-charged strike wakes the Tiberium around it: each visible Tiberium cell within
 * BOLT_TIBERIUM_RADIUS cells glows briefly in the cloud glow colour, peaking a little after the
 * strike, as a small FLASH light on the crystals.
 */
void Bolt_Tiberium_Answer(Coord const & strike, StormPaletteType const & palette, float age, float ion_k)
{
	float const answer = std::max(palette.TiberiumAnswer, ion_k * 0.55f) * Bolt_Scale();
	if (answer <= 0.01f) {
		return;
	}
	float const swell = (age < 0.2f) ? age / 0.2f : std::max(0.0f, 1.0f - (age - 0.2f) / 0.8f);
	float const strength = LB::BOLT_ION_STRIKE_LIGHT * answer * swell;
	if (strength <= 0.01f) {
		return;
	}
	Cell const centre = strike.As_Cell();
	int const radius = LB::BOLT_TIBERIUM_RADIUS;
	int lit = 0;
	for (int dy = -radius; dy <= radius && lit < LB::BOLT_TIBERIUM_LIGHTS; dy++) {
		for (int dx = -radius; dx <= radius && lit < LB::BOLT_TIBERIUM_LIGHTS; dx++) {
			if (dx * dx + dy * dy > radius * radius) {
				continue;
			}
			Cell const cell(centre.X + dx, centre.Y + dy);
			if (!Map.In_Radar(cell)) {
				continue;
			}
			CellClass const & here = Map[cell];
			if (here.Tiberium_Type_Here() == TIBERIUM_NONE) {
				continue;
			}
			Coord at = here.Center_Coord();
			at.Z = here.Height * LEVEL_LEPTON_H + LEVEL_LEPTON_H / 2;
			if (!Visible(at)) {
				continue;
			}
			float const s = strength * (1.0f - 0.6f * std::sqrt(static_cast<float>(dx * dx + dy * dy)) / static_cast<float>(radius));
			GpuWorldLight w;
			w.Kind = GPU_LIGHT_POINT;
			w.X = static_cast<float>(at.X);
			w.Y = static_cast<float>(at.Y);
			w.Z = static_cast<float>(at.Z);
			w.Reach = LB::BOLT_TIBERIUM_REACH_LEPTONS;
			w.R = std::min(0.92f, palette.CloudGlow[0] * s);
			w.G = std::min(0.92f, palette.CloudGlow[1] * s);
			w.B = std::min(0.92f, palette.CloudGlow[2] * s);
			w.KZ = 1.0f;
			float sx = 0.0f;
			float sy = 0.0f;
			Project(at, sx, sy);
			w.ScreenX = sx;
			w.ScreenY = sy;
			w.ScreenR = LB::BOLT_TIBERIUM_REACH_LEPTONS * LEPTONS_TO_PX;
			GpuLight_Add(GPU_LIGHT_FLASH, w);
			lit++;
		}
	}
}


/*
 * One FLASH light for the strike (the first segment) and a faint one on every 12th segment, so
 * the sky and cloud around the bolt are lit without 133 lights per bolt. Ion strikes carry the
 * highest intensity and an emerald-green light spill.
 */
void Bolt_Light(LaserDrawClass const & l)
{
	bool const ground = (l.Start.X == l.FxAnchor.X && l.Start.Y == l.FxAnchor.Y && l.Start.Z == l.FxAnchor.Z);
	if (!ground && Coord_Key(l.End) % LB::BOLT_SKY_LIGHT_EVERY != 0) {
		return;
	}
	float const age = Laser_Age(l);
	float const ion_k = Bolt_Ion_Share(l);
	bool const is_ion = (ion_k > 0.35f);
	float const fade = Bolt_Envelope(age, Coord_Key(l.FxAnchor), is_ion, IonStormClass::Render_Ion_Calm());
	float const base_light = LB::BOLT_STRIKE_LIGHT + (LB::BOLT_ION_STRIKE_LIGHT - LB::BOLT_STRIKE_LIGHT) * ion_k;
	float const strength = base_light * fade * (ground ? 1.0f : LB::BOLT_SKY_LIGHT) * Bolt_Scale();
	if (strength <= 0.01f) {
		return;
	}
	StormPaletteType palette;
	IonStormClass::Render_Storm_Palette(palette);
	StormPaletteType const & ion_pal = IonStormClass::Storm_Palette(STORM_KIND_TIBERIUM);
	float const r = palette.StrikeLight[0] + (ion_pal.StrikeLight[0] - palette.StrikeLight[0]) * ion_k;
	float const g = palette.StrikeLight[1] + (ion_pal.StrikeLight[1] - palette.StrikeLight[1]) * ion_k;
	float const b = palette.StrikeLight[2] + (ion_pal.StrikeLight[2] - palette.StrikeLight[2]) * ion_k;
	Coord const at = ground ? l.Start : l.End;
	float const reach = LB::BOLT_STRIKE_REACH_LEPTONS + (LB::BOLT_ION_REACH_LEPTONS - LB::BOLT_STRIKE_REACH_LEPTONS) * ion_k;
	GpuWorldLight w;
	w.Kind = GPU_LIGHT_POINT;
	w.X = static_cast<float>(at.X);
	w.Y = static_cast<float>(at.Y);
	w.Z = static_cast<float>(at.Z);
	w.Reach = reach;
	w.R = std::min(0.95f, r * strength);
	w.G = std::min(0.95f, g * strength);
	w.B = std::min(0.95f, b * strength);
	w.KZ = 1.0f;
	float sx = 0.0f;
	float sy = 0.0f;
	Project(at, sx, sy);
	w.ScreenX = sx;
	w.ScreenY = sy;
	w.ScreenR = reach * LEPTONS_TO_PX;
	GpuLight_Add(GPU_LIGHT_FLASH, w);
	if (ground) {
		StormPaletteType const & tib_pal = is_ion ? ion_pal : palette;
		Bolt_Tiberium_Answer(l.Start, tib_pal, age, ion_k);
	}
}


// The effects shader paints a charged bolt green. In a storm of another colour the piece is laid as plain lightning,
// which takes the shape's colour along its core, and soft glows of that colour stand in for the halo.
void Add_Bolt_Piece(GpuCfxShape s, float x0, float y0, float x1, float y1, float across, float pad)
{
	float const ion_k = s.P[4];
	if (ion_k > 0.0f && !IonStormClass::Storm_Palette(STORM_KIND_TIBERIUM).IsBoltGreen) {
		float const length = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
		float const radius = s.P[2] * 2.4f;
		GpuCfxShape glow = s;
		glow.Kind = GPU_CFX_GLOW;
		glow.A = std::min(1.0f, 0.30f * ion_k * s.A * length / std::max(radius, 1.0f));
		glow.P[1] = 1.0f;
		GpuCfx_Box(glow, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, radius, radius, GPU_CFX_NO_DEPTH);
		s.P[2] = std::min(s.P[2], 2.5f);
		s.P[4] = 0.0f;
	}
	GpuCfx_Line(s, x0, y0, x1, y1, across, pad, GPU_CFX_NO_DEPTH, GPU_CFX_NO_DEPTH);
}


void Add_Bolt_Strike_Corona(Coord const & strike, GpuCfxShape const & base, float ion_k, float env, float scale, bool calm, float now)
{
	float sx = 0.0f;
	float sy = 0.0f;
	Project(strike, sx, sy);
	unsigned const key = Coord_Key(strike);
	StormPaletteType const & plain = IonStormClass::Storm_Palette(STORM_KIND_ORDINARY);
	StormPaletteType const & charged = IonStormClass::Storm_Palette(STORM_KIND_TIBERIUM);
	auto paint = [ion_k](GpuCfxShape & shape, float const from[3], float const to[3]) {
		shape.R = from[0] + (to[0] - from[0]) * ion_k;
		shape.G = from[1] + (to[1] - from[1]) * ion_k;
		shape.B = from[2] + (to[2] - from[2]) * ion_k;
	};

	// 1. Central strike flash core.
	GpuCfxShape core = base;
	core.Kind = GPU_CFX_GLOW;
	paint(core, plain.StrikeCore, charged.StrikeCore);
	core.A = std::min(1.0f, (0.48f + 0.30f * ion_k) * env * scale);
	core.P[1] = 2.0f + 0.8f * ion_k;
	float const core_r = LB::BOLT_CORONA_PX + (LB::BOLT_ION_CORONA_PX - LB::BOLT_CORONA_PX) * ion_k;
	GpuCfx_Box(core, sx, sy, core_r * 1.1f, core_r * 0.56f, GPU_CFX_NO_DEPTH);

	// 2. Soft translucent elliptical ground halo around the impact.
	GpuCfxShape dome = base;
	dome.Kind = GPU_CFX_GLOW;
	paint(dome, plain.StrikeDome, charged.StrikeDome);
	dome.A = std::min(1.0f, (0.09f + 0.14f * ion_k) * env * scale);
	dome.P[1] = 1.15f;
	float const dome_r = core_r * (2.10f + 0.65f * ion_k);
	GpuCfx_Box(dome, sx, sy - 2.0f, dome_r * 1.25f, dome_r * 0.72f, GPU_CFX_NO_DEPTH);

	if (calm || _Bolts + 18 > LB::MAX_BOLT_SEGMENTS) {
		return;
	}
	// 3. Expanding ionized shock ring on the ground.
	if (base.Age < 0.72f) {
		float const ru = std::clamp(base.Age / 0.72f, 0.0f, 1.0f);
		float const rr = (18.0f + 24.0f * ion_k) * (0.30f + 0.70f * ru);
		GpuCfxShape ring = dome;
		ring.Kind = GPU_CFX_RING;
		paint(ring, plain.StrikeRing, charged.StrikeRing);
		ring.A = std::min(1.0f, (0.24f + 0.34f * ion_k) * (1.0f - ru) * scale);
		ring.P[2] = 0.72f;
		ring.P[3] = 0.13f + 0.07f * ion_k;
		GpuCfx_Box(ring, sx, sy + 1.0f, rr, rr * 0.54f, GPU_CFX_NO_DEPTH);
		_Bolts++;
	}

	// 4. Radiating 2-segment jagged ground discharge arcs on the isometric ground plane.
	int const arcs = (ion_k > 0.35f) ? 8 : 6 + static_cast<int>(key % 3u);
	float const t_fade = std::max(0.0f, 1.0f - base.Age / 0.78f);
	if (t_fade > 0.05f) {
		float const two_pi = 6.2831853f;
		for (int a_i = 0; a_i < arcs; ++a_i) {
			float const h0 = ShaderFX::Hash(key, 0x3A10u + static_cast<unsigned>(a_i));
			float const h1 = ShaderFX::Hash(key, 0x3B20u + static_cast<unsigned>(a_i));
			float const h2 = ShaderFX::Hash(key, 0x3C30u + static_cast<unsigned>(a_i));
			float const ang0 = two_pi * (static_cast<float>(a_i) + 0.20f + 0.60f * h0) / static_cast<float>(arcs);
			float const ang1 = ang0 + (h2 - 0.5f) * 0.95f;
			float const ar1 = (10.0f + 12.0f * ion_k) * (0.72f + 0.55f * h1);
			float const ar2 = (12.0f + 16.0f * ion_k) * (0.68f + 0.65f * h2);
			float const mx = sx + std::cos(ang0) * ar1;
			float const my = sy + std::sin(ang0) * ar1 * 0.56f;
			float const ex = mx + std::cos(ang1) * ar2;
			float const ey = my + std::sin(ang1) * ar2 * 0.56f;

			GpuCfxShape arc = base;
			arc.Kind = GPU_CFX_LIGHTNING;
			arc.Seed = h0;
			arc.Time = now;
			arc.A = std::min(1.0f, base.A * t_fade * (0.78f + 0.24f * ion_k));
			arc.P[1] = 0.74f + 0.36f * ion_k;
			arc.P[2] = 3.8f + 4.8f * ion_k;
			arc.P[3] = 2.8f + 1.8f * ion_k;
			arc.P[4] = ion_k;
			float const apad = arc.P[2] * 3.1f + arc.P[1] * 2.0f;
			float const aw = arc.P[3] + apad;
			Add_Bolt_Piece(arc, sx, sy, mx, my, aw, apad);
			_Bolts++;

			arc.Seed = h2;
			arc.A *= 0.68f;
			arc.P[1] = std::max(0.45f, arc.P[1] * 0.68f);
			arc.P[2] *= 0.72f;
			float const apad2 = arc.P[2] * 3.1f + arc.P[1] * 2.0f;
			Add_Bolt_Piece(arc, mx, my, ex, ey, arc.P[3] + apad2, apad2);
			_Bolts++;
		}
	}
}


void Add_Bolt_Fork(GpuCfxShape const & base, float x1, float y1, float ux, float uy, float height_u, unsigned h, float ion_k, bool is_ion)
{
	(void)is_ion;
	int const steps = (((h >> 22) & 3u) != 0) ? 4 : 3;
	if (_Bolts + steps + 3 > LB::MAX_BOLT_SEGMENTS) {
		return;
	}
	float const side = ((h >> 4) & 1u) ? 1.0f : -1.0f;
	float cur_x = x1;
	float cur_y = y1;
	float dir_x = ux;
	// Ensure forked branches propagate downward across the sky rather than horizontal/upward.
	float dir_y = std::max(0.28f, std::fabs(uy));
	float const dn = std::sqrt(dir_x * dir_x + dir_y * dir_y);
	dir_x /= dn;
	dir_y /= dn;

	static float const step_scale[4] = { 1.00f, 0.80f, 0.62f, 0.46f };
	static float const width_scale[4] = { 0.72f, 0.56f, 0.42f, 0.32f };
	static float const alpha_scale[4] = { 0.92f, 0.72f, 0.52f, 0.34f };
	float const base_len = ((ion_k > 0.35f) ? LB::BOLT_ION_FORK_LEN_PX : LB::BOLT_FORK_LEN_PX) * (0.68f + 0.62f * height_u);
	for (int s_i = 0; s_i < steps; ++s_i) {
		unsigned const sh = h ^ (static_cast<unsigned>(s_i + 1) * 0x9E3779B9u);
		float const rand_u = static_cast<float>((sh >> 5) & 63u) / 63.0f;
		float const turn = (s_i == 0)
			? (side * (0.52f + 0.48f * rand_u))
			: (side * ((sh & 2u) ? 1.0f : -0.82f) * (0.30f + 0.54f * rand_u));
		float const cs = std::cos(turn);
		float const sn = std::sin(turn);
		float ndx = dir_x * cs - dir_y * sn;
		float ndy = std::max(0.22f, dir_x * sn + dir_y * cs);
		float const nn = std::sqrt(ndx * ndx + ndy * ndy);
		dir_x = ndx / nn;
		dir_y = ndy / nn;

		float const seg_len = base_len * step_scale[s_i] * (0.80f + 0.40f * static_cast<float>((sh >> 11) & 63u) / 63.0f);
		float const nx = cur_x + dir_x * seg_len;
		float const ny = cur_y + dir_y * seg_len;

		GpuCfxShape f = base;
		f.Seed = ShaderFX::Hash(sh, 0x4F1Bu);
		f.A = base.A * LB::BOLT_FORK_STRENGTH * alpha_scale[s_i];
		f.P[1] = std::max(0.46f, base.P[1] * width_scale[s_i]);
		f.P[2] = base.P[2] * (0.48f + 0.36f * width_scale[s_i]);
		f.P[3] = std::max(2.6f, base.P[3] * (0.75f + 0.55f * width_scale[s_i]));
		f.P[4] = ion_k;
		float const pad = f.P[2] * 3.1f + f.P[1] * 2.0f;
		float const across = f.P[3] + pad;
		Add_Bolt_Piece(f, cur_x, cur_y, nx, ny, across, pad);
		_Bolts++;

		bool const want_twig = (s_i == 0 && ((sh >> 19) & 1u) == 0)
			|| (s_i == 1 && ((sh >> 19) & 3u) == 0);
		if (want_twig && _Bolts + 2 <= LB::MAX_BOLT_SEGMENTS) {
			float const sub_turn = -side * (0.50f + 0.38f * static_cast<float>((sh >> 21) & 15u) / 15.0f);
			float const sc = std::cos(sub_turn);
			float const ss = std::sin(sub_turn);
			float sx_dir = dir_x * sc - dir_y * ss;
			float sy_dir = std::max(0.20f, dir_x * ss + dir_y * sc);
			float const snn = std::sqrt(sx_dir * sx_dir + sy_dir * sy_dir);
			sx_dir /= snn;
			sy_dir /= snn;
			float const sub1 = seg_len * 0.72f;
			float const tx1 = nx + sx_dir * sub1;
			float const ty1 = ny + sy_dir * sub1;

			GpuCfxShape sub = f;
			sub.Seed = ShaderFX::Hash(sh, 0x7A21u);
			sub.A = f.A * 0.72f;
			sub.P[1] = std::max(0.38f, f.P[1] * 0.72f);
			sub.P[2] = f.P[2] * 0.65f;
			sub.P[3] = std::max(2.0f, f.P[3] * 0.85f);
			float const sub_pad = sub.P[2] * 3.1f + sub.P[1] * 2.0f;
			Add_Bolt_Piece(sub, nx, ny, tx1, ty1, sub.P[3] + sub_pad, sub_pad);
			_Bolts++;

			if (_Bolts < LB::MAX_BOLT_SEGMENTS) {
				float const t2_turn = side * (0.38f + 0.24f * static_cast<float>((sh >> 25) & 7u) / 7.0f);
				float const c2 = std::cos(t2_turn);
				float const s2 = std::sin(t2_turn);
				float t2x = sx_dir * c2 - sy_dir * s2;
				float t2y = std::max(0.20f, sx_dir * s2 + sy_dir * c2);
				float const n2 = std::sqrt(t2x * t2x + t2y * t2y);
				float const sub2 = sub1 * 0.65f;
				sub.Seed = ShaderFX::Hash(sh, 0x9C43u);
				sub.A *= 0.62f;
				sub.P[1] = std::max(0.20f, sub.P[1] * 0.72f);
				float const sub2_pad = sub.P[2] * 3.1f + sub.P[1] * 2.0f;
				Add_Bolt_Piece(sub, tx1, ty1, tx1 + t2x / n2 * sub2, ty1 + t2y / n2 * sub2, sub.P[3] + sub2_pad, sub2_pad);
				_Bolts++;
			}
		}
		cur_x = nx;
		cur_y = ny;
	}
}


/*
 * One lightning bolt segment as GPU_CFX_LIGHTNING in the LIGHT list (shroud-clipped per pixel).
 * Ion strikes receive maximum intensity, green halo/corona, and richer multi-tier branching;
 * non-damaging ambient strikes render crisper cool blue-white bolts with lighter branching.
 */
void Draw_Bolt_Segment(LaserDrawClass const & laser)
{
	if (!Laser_Visible(laser) || _Bolts >= LB::MAX_BOLT_SEGMENTS) {
		return;
	}
	float const scale = Bolt_Scale();
	if (scale <= 0.01f) {
		return;
	}
	float const age = Laser_Age(laser);
	float const ion_k = Bolt_Ion_Share(laser);
	bool const is_ion = (ion_k > 0.35f);
	bool const calm = IonStormClass::Render_Ion_Calm();
	unsigned const bolt_key = Coord_Key(laser.FxAnchor);
	float const env = Bolt_Envelope(age, bolt_key, is_ion, calm);
	if (env <= 0.01f) {
		return;
	}

	float x0, y0, x1, y1;
	Project(laser.Start, x0, y0);
	Project(laser.End, x1, y1);
	StormPaletteType palette;
	IonStormClass::Render_Storm_Palette(palette);
	StormPaletteType const & ion_pal = IonStormClass::Storm_Palette(STORM_KIND_TIBERIUM);
	float const r0 = palette.Bolt[0] + (ion_pal.Bolt[0] - palette.Bolt[0]) * ion_k;
	float const g0 = palette.Bolt[1] + (ion_pal.Bolt[1] - palette.Bolt[1]) * ion_k;
	float const b0 = palette.Bolt[2] + (ion_pal.Bolt[2] - palette.Bolt[2]) * ion_k;
	float const r1 = palette.BoltAfter[0] + (ion_pal.BoltAfter[0] - palette.BoltAfter[0]) * ion_k;
	float const g1 = palette.BoltAfter[1] + (ion_pal.BoltAfter[1] - palette.BoltAfter[1]) * ion_k;
	float const b1 = palette.BoltAfter[2] + (ion_pal.BoltAfter[2] - palette.BoltAfter[2]) * ion_k;
	float const after = std::clamp((age - LB::BOLT_HOLD) / (1.0f - LB::BOLT_HOLD), 0.0f, 1.0f);

	float const height_u = std::clamp(static_cast<float>(laser.Start.Z - laser.FxAnchor.Z) / (180.0f * LEVEL_LEPTON_H), 0.0f, 1.0f);
	float const taper = (1.16f - 0.34f * height_u);
	float const core_px = (LB::BOLT_CORE_PX + (LB::BOLT_ION_CORE_PX - LB::BOLT_CORE_PX) * ion_k) * taper;
	float const glow_px = (LB::BOLT_GLOW_PX + (LB::BOLT_ION_GLOW_PX - LB::BOLT_GLOW_PX) * ion_k) * (1.08f - 0.24f * height_u);
	float const jag_px = LB::BOLT_JAG_PX + (LB::BOLT_ION_JAG_PX - LB::BOLT_JAG_PX) * ion_k;
	float const strength = LB::BOLT_STRENGTH + (LB::BOLT_ION_STRENGTH - LB::BOLT_STRENGTH) * ion_k;
	float const now = Clock();

	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_SCREEN;
	s.Kind = GPU_CFX_LIGHTNING;
	s.Seed = ShaderFX::Hash(Coord_Key(laser.Start), Coord_Key(laser.End));
	s.Age = age;
	s.Time = now;
	s.R = r0 + (r1 - r0) * after;
	s.G = g0 + (g1 - g0) * after;
	s.B = b0 + (b1 - b0) * after;
	s.A = std::min(1.35f, strength * env * scale);
	s.P[1] = core_px;
	s.P[2] = glow_px;
	s.P[3] = jag_px;
	s.P[4] = ion_k;
	float const pad = glow_px * 3.1f + core_px * 2.0f;
	float const across = jag_px + pad;
	Add_Bolt_Piece(s, x0, y0, x1, y1, across, pad);
	_Bolts++;

	bool const ground = (laser.Start.X == laser.FxAnchor.X && laser.Start.Y == laser.FxAnchor.Y && laser.Start.Z == laser.FxAnchor.Z);
	if (ground) {
		Add_Bolt_Strike_Corona(laser.FxAnchor, s, ion_k, env, scale, calm, now);
		return;
	}
	if (height_u < 0.14f) {
		return;
	}
	unsigned h = Coord_Key(laser.Start) ^ (Coord_Key(laser.End) * 2654435761u);
	h ^= h >> 15;
	h *= 2246822519u;
	h ^= h >> 13;
	unsigned const fork_every = is_ion ? LB::BOLT_ION_FORK_EVERY : LB::BOLT_FORK_EVERY;
	if (h % fork_every != 0) {
		return;
	}
	float const dx = x1 - x0;
	float const dy = y1 - y0;
	float const len = std::sqrt(dx * dx + dy * dy);
	if (len >= 2.0f) {
		Add_Bolt_Fork(s, x1, y1, -dx / len, -dy / len, height_u, h, ion_k, is_ion);
	}
}


void Glow_Box(float x, float y, float rx, float ry, float r, float g, float b, float a, float z, float now, float sharpness);


void Draw_Sonic_Waves(float now)
{
	for (int wi = 0; wi < Waves.Count(); wi++) {
		WaveClass const * w = Waves[wi];
		if (w == nullptr || w->Fetch_Wave_Type() != WAVE_SONIC || _Beams >= LB::MAX_BEAMS) {
			continue;
		}
		float const head = std::clamp(static_cast<float>(w->Fetch_Progress()), 0.0f, 1.0f);
		float const tail = std::clamp(static_cast<float>(w->Fetch_Fade_Progress()), 0.0f, head);
		if (head - tail < 0.01f) {
			continue;
		}
		Coord const start = Vehicle3D::Wave_Start(*w);		// Out of the emitter of a tank drawn as a 3D model.
		Coord const end = w->Fetch_End();
		Coord const a = Lerp(start, end, tail);
		Coord const b = Lerp(start, end, head);
		bool const see_tail = Visible(a);
		bool const see_head = Visible(b);
		if (!see_tail && !see_head) {
			continue;
		}
		// The same fade as the wave's glows (tactical.cpp): the train dims as its tail retracts.
		float fade = 1.0f;
		if (!w->Is_Wave_Active()) {
			fade = std::clamp((head - tail) / std::max(head, 0.05f), 0.0f, 1.0f);
		}
		fade *= std::clamp(static_cast<float>(w->Fetch_Wave_Life()) / 20.0f, 0.0f, 1.0f);
		if (fade <= 0.02f) {
			continue;
		}
		float x0, y0, x1, y1;
		Project(a, x0, y0);
		Project(b, x1, y1);
		// Keep the fronts anchored to the muzzle when the trailing edge pulls away.
		float offset = 0.0f;
		if (tail > 0.0f) {
			float sx, sy;
			Project(start, sx, sy);
			offset = std::hypot(x0 - sx, y0 - sy);
		}
		float const strength = fade * Flash_Scale();
		float const z0 = Depth(a, LB::LASER_DEPTH_MARGIN);
		float const z1 = Depth(b, LB::LASER_DEPTH_MARGIN);
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_SONIC;
		s.Seed = ShaderFX::Hash(Coord_Key(start), 0u);
		s.Time = now;
		s.Age = head;
		s.R = 0.34f;
		s.G = 0.73f;
		s.B = 1.0f;
		s.A = LB::SONIC_STRENGTH * strength;
		float const phase = (now * LB::SONIC_SPEED_PX - offset) / LB::SONIC_WAVELENGTH_PX + s.Seed;
		s.P[1] = LB::SONIC_HALF_PX + LB::SONIC_HALF_GROW_PX * tail;
		s.P[2] = LB::SONIC_HALF_PX + LB::SONIC_HALF_GROW_PX * head;
		s.P[3] = phase - std::floor(phase);
		s.P[4] = LB::SONIC_WAVELENGTH_PX;
		s.Upright = true;
		GpuCfx_Line(s, x0, y0, x1, y1, s.P[2] * 1.8f, s.P[2], z0, z1);

		if (see_tail && tail == 0.0f) {
			float const flare = 1.0f - std::min(1.0f, head * 3.0f);
			Glow_Box(x0, y0, 17.0f, 14.0f, 0.49f, 0.58f, 1.0f, (0.72f + 0.28f * flare) * strength, z0, now, 2.5f);
			Glow_Box(x0, y0, 32.0f, 2.2f, 0.48f, 0.59f, 1.0f, 0.52f * flare * strength, z0, now, 1.0f);
		}
		if (see_head && head == 1.0f) {
			float const contact = Depth(b, LB::SONIC_IMPACT_DEPTH_MARGIN);
			Glow_Box(x1, y1, 23.0f, 19.0f, 0.66f, 0.85f, 1.0f, 0.90f * strength, contact, now, 2.0f);
		}
		_Beams++;
	}
}


float Ion_Ramp(float v)
{
	return std::clamp(v, 0.0f, 1.0f);
}


// Strength of the strike's lights: full to LIGHT_PEAK_FRAMES, then falling.
float Ion_Light_Fade(float t)
{
	namespace LN = ShaderFxLook::Ion;
	float const f = 1.0f - Ion_Ramp((t - LN::LIGHT_PEAK_FRAMES) / LN::LIGHT_FALL_FRAMES);
	return f * f;
}


// A ground shape of the strike (list and kind given), as a flattened box on the ground's own depth.
void Ion_Ground_Shape(Coord const & g, int list, int kind, float r, float gr, float b, float a, float radius_px, float p2, float p3, float seed, float now, float margin = 4.0f)
{
	if (a <= 0.01f || radius_px < 1.0f) {
		return;
	}
	float x, y;
	Project(g, x, y);
	GpuCfxShape s;
	s.List = list;
	s.Blend = (list == GPU_CFX_GROUND) ? GPU_CFX_ALPHA : GPU_CFX_SCREEN;
	s.Kind = kind;
	s.Seed = seed;
	s.Time = now;
	s.R = r;
	s.G = gr;
	s.B = b;
	s.A = a;
	s.P[1] = 1.4f;
	s.P[2] = p2;
	s.P[3] = p3;
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, radius_px, radius_px * 0.5f, Ground_Depth(g, margin));
}


void Draw_Ion_Front(Coord const & g, float r, float gr, float b, float a, float radius_px, float wall_px, float age, float seed, float now);


/*
 * The ion cannon strike, as a pure function of each IonBlastClass's age and place: a column of
 * light from the sky, a hot centre glow, two shock rings and a scorch. The sprite animations stay
 * underneath as the base layer. Nothing here writes the blast.
 */
void Draw_Ion_Blasts(float now, float alpha)
{
	namespace LN = ShaderFxLook::Ion;
	for (int i = 0; i < IonBlastClass::IonBlasts.Count(); i++) {
		Coord at;
		int life = 0;
		if (!IonBlastClass::Fetch_Render_State(i, at, life) || !Visible(at)) {
			continue;
		}
		float const t = static_cast<float>(life) + alpha;
		Coord g = at;
		g.Z = Map.Get_Height_GL(at);
		float const seed = ShaderFX::Hash(static_cast<unsigned>(at.X), static_cast<unsigned>(at.Y));

		if (VfxWater_Active() && life <= 2) {
			int gz = g.Z;
			if (Water_Surface_At(g, &gz)) {
				uint64_t const ion_key = (8ULL << 56) | static_cast<uint64_t>(
					(static_cast<uint32_t>(at.X) * 73856093u) ^ (static_cast<uint32_t>(at.Y) * 19349663u));
				VfxDemo::WaterImpactDesc desc{};
				desc.SourceKey = ion_key;
				desc.WX = static_cast<float>(at.X);
				desc.WY = static_cast<float>(at.Y);
				desc.WZ = static_cast<float>(gz);
				desc.VelZ = -1200.0f;
				desc.HasVelocity = true;
				desc.Regime = VfxDemo::WATER_IMP_HEAVY;
				desc.Strength = 1.95f;
				desc.FootprintLep = 95.0f;
				desc.AllowMerge = true;
				VfxDemo::Record_Water_Impact_Ex(desc);
			}
		}

		// Column.
		float const fade = 1.0f - Ion_Ramp((t - LN::COLUMN_THIN_BY) / (LN::COLUMN_GONE_BY - LN::COLUMN_THIN_BY));
		if (fade > 0.01f) {
			float w = LN::COLUMN_W_START + (LN::COLUMN_W_PEAK - LN::COLUMN_W_START) * Ion_Ramp(t / LN::COLUMN_DESCENT);
			if (t > LN::COLUMN_DESCENT) {
				w = LN::COLUMN_W_PEAK + (LN::COLUMN_W_THIN - LN::COLUMN_W_PEAK) * Ion_Ramp((t - LN::COLUMN_DESCENT) / (LN::COLUMN_THIN_BY - LN::COLUMN_DESCENT));
			}
			float x, y;
			Project(g, x, y);
			float const top = y - LN::COLUMN_HEIGHT_PX;
			float const head = top + (y - top) * Ion_Ramp((t + 0.6f) / LN::COLUMN_DESCENT);
			float const z0 = Ground_Depth_Row(g, 4.0f, top);
			float const z1 = Ground_Depth_Row(g, 4.0f, head);
			float const lum = LN::COLUMN_STRENGTH * fade * fade;

			GpuCfxShape s;
			s.List = GPU_CFX_LIGHT;
			s.Blend = GPU_CFX_SCREEN;
			s.Kind = GPU_CFX_BEAM;
			s.Seed = seed;
			s.Age = 1.0f - fade;
			s.Time = now;
			s.R = 0.55f;
			s.G = 0.75f;
			s.B = 1.0f;
			s.A = lum;
			s.P[1] = w * 0.35f;
			s.P[2] = w * 0.55f;
			s.P[3] = LN::COLUMN_FLICKER;
			GpuCfx_Line(s, x, top, x, head, s.P[2] * 4.0f + s.P[1] * 2.0f, 4.0f, z0, z1);
			s.R = 1.0f;
			s.G = 1.0f;
			s.B = 1.0f;
			s.A = std::min(1.0f, lum * 1.15f);
			s.P[1] = w * 0.18f;
			s.P[2] = w * 0.15f;
			GpuCfx_Line(s, x, top, x, head, s.P[2] * 4.0f + s.P[1] * 3.0f, 4.0f, z0, z1);
			_Beams += 2;
		}

		// Hot centre.
		float const glow = Ion_Ramp(t / LN::GLOW_RISE) * (1.0f - Ion_Ramp((t - LN::GLOW_RISE) / (LN::GLOW_FRAMES - LN::GLOW_RISE)));
		Ion_Ground_Shape(g, GPU_CFX_LIGHT, GPU_CFX_GLOW, 0.75f, 0.88f, 1.0f, LN::GLOW_STRENGTH * glow, LN::GLOW_CELLS * LN::CELL_PX, 0.0f, 0.0f, seed, now);

		// Shock rings, each a front of light standing on the ground it crosses (the band's centre, 0.88 of the old box).
		float const u1 = Ion_Ramp(t / LN::RING1_FRAMES);
		Draw_Ion_Front(g, 0.55f, 0.78f, 1.0f, LN::RING_STRENGTH * (1.0f - u1) * Ion_Ramp(t * 2.0f),
			0.88f * LN::RING1_CELLS * LN::CELL_PX * std::max(0.02f, 1.0f - (1.0f - u1) * (1.0f - u1)),
			LN::FRONT_PX * std::pow(1.0f - u1, 0.6f) * Ion_Ramp(t * 2.0f), u1, seed, now);
		float const u2 = Ion_Ramp((t - LN::RING2_DELAY) / LN::RING2_FRAMES);
		if (u2 > 0.0f) {
			Draw_Ion_Front(g, 0.45f, 0.65f, 1.0f, LN::RING_STRENGTH * 0.7f * (1.0f - u2),
				0.88f * LN::RING2_CELLS * LN::CELL_PX * std::max(0.02f, 1.0f - (1.0f - u2) * (1.0f - u2)),
				LN::FRONT_PX * LN::RING2_FRONT_SHARE * std::pow(1.0f - u2, 0.6f), u2, ShaderFX::Hash(static_cast<unsigned>(seed * 65536.0f), 7u), now);
		}

		// Scorch under the sprites.
		float const burn = Ion_Ramp(t / LN::SCORCH_IN) * (1.0f - Ion_Ramp((t - LN::SCORCH_OUT_FROM) / (LN::SCORCH_END - LN::SCORCH_OUT_FROM)));
		Ion_Ground_Shape(g, GPU_CFX_GROUND, GPU_CFX_STAIN, 0.03f, 0.05f, 0.12f, LN::SCORCH_STRENGTH * burn, LN::SCORCH_CELLS * LN::CELL_PX, 0.7f, 0.0f, seed, now);
	}
}


// FLASH lights of the strike: one at the ground and two up the column, past the 500 damage clamp of the blast's own light.
void Ion_Lights(float alpha)
{
	namespace LN = ShaderFxLook::Ion;
	for (int i = 0; i < IonBlastClass::IonBlasts.Count(); i++) {
		Coord at;
		int life = 0;
		if (!IonBlastClass::Fetch_Render_State(i, at, life) || !Visible(at)) {
			continue;
		}
		float const k = Ion_Light_Fade(static_cast<float>(life) + alpha);
		if (k <= 0.01f) {
			continue;
		}
		at.Z = Map.Get_Height_GL(at);
		for (int n = 0; n < 3; n++) {
			Coord p = at;
			p.Z += (n == 0) ? 0 : 700 * n;
			float const share = (n == 0) ? 1.0f : LN::LIGHT_COLUMN_SHARE;
			float const reach = (n == 0) ? LN::LIGHT_REACH_LEPTONS : LN::LIGHT_COLUMN_REACH_LEPTONS;
			GpuWorldLight w;
			w.Kind = GPU_LIGHT_POINT;
			w.X = static_cast<float>(p.X);
			w.Y = static_cast<float>(p.Y);
			w.Z = static_cast<float>(p.Z);
			w.Reach = reach;
			w.R = std::min(0.92f, 0.6f * k * share);
			w.G = std::min(0.92f, 0.8f * k * share);
			w.B = std::min(0.92f, 1.0f * k * share);
			w.KZ = 1.0f;
			float sx = 0.0f;
			float sy = 0.0f;
			Project(p, sx, sy);
			w.ScreenX = sx;
			w.ScreenY = sy;
			w.ScreenR = reach * LEPTONS_TO_PX;
			GpuLight_Add(GPU_LIGHT_FLASH, w);
		}
	}
}


void Draw_Walls(float now, float alpha)
{
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	for (int bi = 0; bi < Buildings.Count() && _Curtains < LB::MAX_CURTAINS; bi++) {
		BuildingClass const * b = Buildings[bi];
		if (b == nullptr || b->IsInLimbo || b->Class == nullptr) {
			continue;
		}
		bool const wall = b->Class->IsFirestormWall && b->House != nullptr && b->House->FirestormDefenseActivated;
		// A live section glows in full; a section still rising glows up with its beam's charge (laserfence.h Rise_Glow).
		float fence_share = 0.0f;
		if (b->Class->IsLaserFence) {
			if (b->IsOn && b->Is_Powered_On() && b->LaserFenceFrame < 8) {
				fence_share = 1.0f;
			} else if (b->LaserFenceRise > 0) {
				fence_share = b->Laser_Fence_Rise_Glow(alpha);
			}
		}
		bool const fence = fence_share > 0.0f;
		bool const post = b->Class->IsLaserFencePost && b->IsOn && b->Is_Powered_On();
		if (!wall && !fence && !post) {
			continue;
		}
		// The draw's own rules: a hidden (cloaked) wall glows nowhere; nothing under fog or shroud.
		if (MainWindow && !Debug_Map && b->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		Coord const center = b->Center_Coord();
		if (!Visible(center)) {
			continue;
		}
		if (post) {
			Coord top = center;
			top.Z += static_cast<int>(LB::FENCE_POST_HEIGHT_LEPTONS);
			float px, py;
			Project(top, px, py);
			float const cell_phase = static_cast<float>(ShaderFX::Hash(static_cast<unsigned>(center.X), static_cast<unsigned>(center.Y)));
			float const pulse = 0.9f + 0.1f * std::sin(now * 5.0f + cell_phase * 6.283f);
			GpuCfxShape o;
			o.List = GPU_CFX_LIGHT;
			o.Blend = GPU_CFX_SCREEN;
			o.Kind = GPU_CFX_GLOW;
			o.Seed = cell_phase;
			o.Time = now;
			o.R = 0.3f;
			o.G = 0.75f;
			o.B = 1.0f;
			o.A = LB::FENCE_POST_STRENGTH * pulse * (b->LaserFenceFrame != 0 ? 1.4f : 1.0f);
			o.P[1] = 1.4f;
			o.Upright = true;
			GpuCfx_Box(o, px + 0.5f, py + 0.5f, LB::FENCE_POST_RADIUS_PX, LB::FENCE_POST_RADIUS_PX, Depth(top, 8.0f));
			_Curtains++;
			continue;
		}
		float x, y;
		Project(center, x, y);
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_SCREEN;
		s.Seed = ShaderFX::Hash(static_cast<unsigned>(center.X), static_cast<unsigned>(center.Y));
		s.Time = now;
		if (wall) {
			// The curtain stands over the wall's own cell for exactly as long as the wall is up.
			s.Kind = GPU_CFX_CURTAIN;
			s.R = LB::CURTAIN_R;
			s.G = LB::CURTAIN_G;
			s.B = LB::CURTAIN_B;
			s.A = LB::CURTAIN_STRENGTH;
			s.P[0] = LB::CURTAIN_HALF_W_PX * 2.0f;
			s.P[1] = LB::CURTAIN_HEIGHT_PX;
			GpuCfx_Upright(s, x, y + 6.0f, LB::CURTAIN_HALF_W_PX, LB::CURTAIN_HEIGHT_PX, Depth(center, 10.0f));
		} else {
			/*
			 * Laser fence section: each of the art's three beams takes a bright red-hot core along its cell, and one soft
			 * red halo wraps the three (glow, not a wider hard line), stronger and wider at night. The run hums: its glow
			 * swells slowly, every section of the run in phase, over the shader's crackling flicker along the beam.
			 */
			bool const east_west = (static_cast<int>(b->PrimaryFacing.Current().As_Dir8()) & 3) == FACING_E;
			Coord a = center;
			Coord e = center;
			int const half = CELL_LEPTON / 2;
			if (east_west) {
				a.X -= half;
				e.X += half;
			} else {
				a.Y -= half;
				e.Y += half;
			}
			// Sections of one run share a seed (its row or column) so their flicker and hum stay in phase.
			Cell const fence_cell = center.As_Cell();
			unsigned const run = east_west ? static_cast<unsigned>(fence_cell.Y) : static_cast<unsigned>(fence_cell.X);
			s.Seed = ShaderFX::Hash(run, east_west ? 1u : 2u);
			float const hum = 1.0f + LB::FENCE_HUM * std::sin(now * 6.2831853f * LB::FENCE_HUM_HZ + s.Seed * 6.2831853f);
			float const k = fence_share * hum;

			s.Kind = GPU_CFX_BEAM;
			s.Upright = true;	// The beams, their halo and their sparks stand over the fence, not on the ground in front of it.
			for (float const height : LB::FENCE_BEAM_LEPTONS) {
				Coord ca = a;
				Coord ce = e;
				ca.Z += static_cast<int>(height);
				ce.Z += static_cast<int>(height);
				float x0, y0, x1, y1;
				Project(ca, x0, y0);
				Project(ce, x1, y1);
				GpuCfxShape core = s;
				core.R = LB::FENCE_CORE_R;
				core.G = LB::FENCE_CORE_G;
				core.B = LB::FENCE_CORE_B;
				core.A = (LB::FENCE_CORE_STRENGTH + (LB::FENCE_CORE_NIGHT - LB::FENCE_CORE_STRENGTH) * night) * k;
				core.P[1] = LB::FENCE_CORE_PX;
				core.P[2] = LB::FENCE_CORE_GLOW_PX;
				core.P[3] = LB::FENCE_FLICKER;
				GpuCfx_Line(core, x0, y0, x1, y1, LB::FENCE_CORE_GLOW_PX * 4.0f, 0.0f, Depth(ca, 6.0f), Depth(ce, 6.0f));
			}

			Coord ha = a;
			Coord he = e;
			ha.Z += static_cast<int>(LB::FENCE_BEAM_LEPTONS[1]);
			he.Z += static_cast<int>(LB::FENCE_BEAM_LEPTONS[1]);
			float x0, y0, x1, y1;
			Project(ha, x0, y0);
			Project(he, x1, y1);
			GpuCfxShape halo = s;
			halo.R = LB::FENCE_HALO_R;
			halo.G = LB::FENCE_HALO_G;
			halo.B = LB::FENCE_HALO_B;
			halo.A = (LB::FENCE_HALO_STRENGTH + (LB::FENCE_HALO_NIGHT - LB::FENCE_HALO_STRENGTH) * night) * k;
			halo.P[1] = -1.0f;	// No core of its own (fs_cfx.sc): the three beams' cores are drawn above.
			halo.P[2] = LB::FENCE_HALO_PX + (LB::FENCE_HALO_NIGHT_PX - LB::FENCE_HALO_PX) * night;
			halo.P[3] = LB::FENCE_FLICKER * 0.5f;
			GpuCfx_Line(halo, x0, y0, x1, y1, halo.P[2] * 4.0f, 0.0f, Depth(ha, 6.0f), Depth(he, 6.0f));

			Coord ground = center;
			ground.Z = Map.Get_Height_GL(center);
			GpuCfxShape floor_glow;
			floor_glow.List = GPU_CFX_GROUND;
			floor_glow.Blend = GPU_CFX_SCREEN;
			floor_glow.Kind = GPU_CFX_GLOW;
			floor_glow.Seed = s.Seed;
			floor_glow.Time = now;
			floor_glow.R = LB::FENCE_HALO_R;
			floor_glow.G = LB::FENCE_HALO_G * 1.5f;
			floor_glow.B = LB::FENCE_HALO_B * 1.5f;
			floor_glow.A = (LB::FENCE_GROUND_STRENGTH + (LB::FENCE_GROUND_NIGHT - LB::FENCE_GROUND_STRENGTH) * night) * k;
			floor_glow.P[1] = 1.4f;
			float gx, gy;
			Project(ground, gx, gy);
			GpuCfx_Box(floor_glow, gx + 0.5f, gy + 0.5f, east_west ? LB::FENCE_GROUND_W_PX : LB::FENCE_GROUND_H_PX * 1.6f,
				LB::FENCE_GROUND_H_PX, Ground_Depth(ground, 3.0f));

			// The floor glow lies under the sprites, so the section's own striped base hides it: the halo's red on the
			// base is drawn over the sprite, along the section's own cell only.
			Coord ba = a;
			Coord be = e;
			ba.Z = ground.Z;
			be.Z = ground.Z;
			float bx0, by0, bx1, by1;
			Project(ba, bx0, by0);
			Project(be, bx1, by1);
			GpuCfxShape strip = s;
			strip.R = LB::FENCE_HALO_R;
			strip.G = LB::FENCE_HALO_G;
			strip.B = LB::FENCE_HALO_B;
			strip.A = (LB::FENCE_HALO_STRENGTH + (LB::FENCE_HALO_NIGHT - LB::FENCE_HALO_STRENGTH) * night) * k;
			strip.P[1] = -1.0f;
			strip.P[2] = LB::FENCE_BASE_PX;
			strip.P[3] = 0.0f;
			GpuCfx_Line(strip, bx0, by0 + LB::FENCE_BASE_DY_PX, bx1, by1 + LB::FENCE_BASE_DY_PX, LB::FENCE_BASE_PX * 4.0f, 0.0f,
				Depth(ba, LB::FENCE_BASE_BIAS), Depth(be, LB::FENCE_BASE_BIAS));

			if (fence_share >= 1.0f && ShaderFX::Hash(static_cast<unsigned>(Frame / 4), static_cast<unsigned>(center.X ^ (center.Y << 7))) < LB::FENCE_SPARK_RATE) {
				GpuCfxShape spark = s;
				spark.List = GPU_CFX_WORLD;
				spark.Blend = GPU_CFX_SCREEN;
				spark.Kind = GPU_CFX_SPRAY;
				spark.R = 1.0f;
				spark.G = 0.55f;
				spark.B = 0.4f;
				spark.A = 0.7f;
				spark.P[2] = 0.6f;
				Coord at = center;
				at.Z += static_cast<int>(LB::FENCE_BEAM_LEPTONS[1]);
				float sx, sy;
				Project(at, sx, sy);
				GpuCfx_Box(spark, sx + 0.5f, sy + 0.5f, 7.0f, 6.0f, Depth(at, 8.0f));
			}
		}
		_Curtains++;
	}
}


/*
 * Bullets tracked per game frame (render-only, like combatfx.cpp's tracker), so their drawn
 * position is smoothed between game frames. Compared by pointer only, never dereferenced
 * after they leave the Bullets list.
 */
namespace LHR = ShaderFxLook::HoverRocket;
namespace LBS = ShaderFxLook::BallisticShell;

enum BulletTrailKind : uint8_t {
	BTRAIL_NONE = 0,
	BTRAIL_HOVER_ROCKET = 1,
	BTRAIL_ARTY_155 = 2,
	BTRAIL_JUGG_90 = 3,
	BTRAIL_DRAGON_MISSILE = 4,
	BTRAIL_MULTI_MISSILE = 5,
	BTRAIL_CHEM_MISSILE = 6,
	BTRAIL_SHELL_120MM = 7
};

struct BulletTrailSpec {
	int MaxTrails;
	int MaxKnots;
	int MaxPuffs;
	float KnotStepLeptons;
	float PuffStepLeptons;
	float TrailLifeS;
	float SmokeRiseLeptons;
	float SmokeWindLeptons;
	float SmokeRadMinPx;
	float SmokeRadGrowPx;
	float SmokeA;
	float BodyLenPx;
	float BodyTailPx;
	float BodyHalfWPx;
	float LightReachLeptons;
	float LightStrength;
};

BulletTrailSpec const & Bullet_Trail_Spec(BulletTrailKind kind)
{
	static BulletTrailSpec const hover_spec = {
		LHR::MAX_TRAILS, LHR::MAX_KNOTS, LHR::MAX_PUFFS_PER_TRAIL,
		LHR::KNOT_STEP_LEPTONS, LHR::PUFF_STEP_LEPTONS, LHR::TRAIL_LIFE_S,
		LHR::SMOKE_RISE_LEPTONS, LHR::SMOKE_WIND_LEPTONS,
		LHR::SMOKE_RAD_MIN_PX, LHR::SMOKE_RAD_GROW_PX, LHR::SMOKE_A,
		LHR::BODY_LEN_PX, LHR::BODY_TAIL_PX, LHR::BODY_HALF_W_PX,
		LHR::LIGHT_REACH_LEPTONS, LHR::LIGHT_STRENGTH
	};
	static BulletTrailSpec const arty_spec = {
		LBS::MAX_TRAILS, LBS::MAX_KNOTS, LBS::MAX_PUFFS_PER_TRAIL,
		LBS::KNOT_STEP_LEPTONS, LBS::PUFF_STEP_LEPTONS, LBS::ARTY_TRAIL_LIFE_S,
		LBS::SMOKE_RISE_LEPTONS, LBS::SMOKE_WIND_LEPTONS,
		LBS::ARTY_SMOKE_RAD_MIN_PX, LBS::ARTY_SMOKE_RAD_GROW_PX, LBS::ARTY_SMOKE_A,
		LBS::ARTY_BODY_LEN_PX, LBS::ARTY_BODY_TAIL_PX, LBS::ARTY_BODY_HALF_W_PX,
		LBS::ARTY_LIGHT_REACH_LEPTONS, LBS::ARTY_LIGHT_STRENGTH
	};
	static BulletTrailSpec const jugg_spec = {
		LBS::MAX_TRAILS, LBS::MAX_KNOTS, LBS::MAX_PUFFS_PER_TRAIL,
		LBS::KNOT_STEP_LEPTONS, LBS::PUFF_STEP_LEPTONS, LBS::JUGG_TRAIL_LIFE_S,
		LBS::SMOKE_RISE_LEPTONS, LBS::SMOKE_WIND_LEPTONS,
		LBS::JUGG_SMOKE_RAD_MIN_PX, LBS::JUGG_SMOKE_RAD_GROW_PX, LBS::JUGG_SMOKE_A,
		LBS::JUGG_BODY_LEN_PX, LBS::JUGG_BODY_TAIL_PX, LBS::JUGG_BODY_HALF_W_PX,
		LBS::JUGG_LIGHT_REACH_LEPTONS, LBS::JUGG_LIGHT_STRENGTH
	};
	static BulletTrailSpec const dragon_spec = {
		LHR::MAX_TRAILS, LHR::MAX_KNOTS, LHR::MAX_PUFFS_PER_TRAIL,
		34.0f, 34.0f, 1.18f,
		72.0f, 52.0f,
		2.2f, 7.4f, 0.40f,
		5.2f, 2.0f, 1.10f,
		220.0f, 0.36f
	};
	static BulletTrailSpec const multi_spec = {
		LHR::MAX_TRAILS, LHR::MAX_KNOTS, LHR::MAX_PUFFS_PER_TRAIL,
		36.0f, 36.0f, 1.38f,
		88.0f, 58.0f,
		2.8f, 9.2f, 0.46f,
		6.2f, 2.4f, 1.35f,
		280.0f, 0.48f
	};
	static BulletTrailSpec const chem_spec = {
		LHR::MAX_TRAILS, LHR::MAX_KNOTS, LHR::MAX_PUFFS_PER_TRAIL,
		36.0f, 36.0f, 1.32f,
		78.0f, 54.0f,
		2.6f, 8.6f, 0.44f,
		6.0f, 2.2f, 1.30f,
		260.0f, 0.42f
	};
	static BulletTrailSpec const shell120_spec = {
		LBS::MAX_TRAILS, 18, 12,
		42.0f, 36.0f, 0.40f,
		32.0f, 28.0f,
		1.5f, 3.4f, 0.26f,
		5.8f, 1.5f, 1.15f,
		130.0f, 0.22f
	};
	switch (kind) {
		case BTRAIL_ARTY_155: return arty_spec;
		case BTRAIL_JUGG_90: return jugg_spec;
		case BTRAIL_DRAGON_MISSILE: return dragon_spec;
		case BTRAIL_MULTI_MISSILE: return multi_spec;
		case BTRAIL_CHEM_MISSILE: return chem_spec;
		case BTRAIL_SHELL_120MM: return shell120_spec;
		default: return hover_spec;
	}
}

struct Tracked
{
	BulletClass const * Object;
	Coord Prev;
	Coord Curr;
	int Seen;
	BulletTrailKind TrailKind = BTRAIL_NONE;
	float VelX = 0.0f;
	float VelY = 0.0f;
	float VelZ = 0.0f;
	float PrevHeld = 0.0f;		// How near it still is to the muzzle of a 3D model (Vehicle3D::Shot_Left), a tick ago and now.
	float Held = 0.0f;
};
std::unordered_map<int, Tracked> _Bullets;
int _BulletFrame = -1;

struct TrailKnot
{
	Coord At;
	float TimeSec = 0.0f;
};

struct BulletTrail
{
	BulletClass const * Object = nullptr;
	int SeenFrame = 0;
	bool Active = false;
	BulletTrailKind Kind = BTRAIL_NONE;
	bool HasShadow = false;
	bool IsOnBridge = false;
	float SpawnSec = 0.0f;
	float LastSeenSec = 0.0f;
	Coord Head;
	Coord PrevHead;
	float VelX = 0.0f;
	float VelY = 0.0f;
	float VelZ = 0.0f;
	unsigned Seed = 0;
	std::vector<TrailKnot> Knots;
};
std::unordered_map<int, BulletTrail> _BulletTrails;


SpriteReplace::BulletVisualKind Bullet_Visual_Kind(BulletClass const * b)
{
	if (b == nullptr || b->Class == nullptr) {
		return SpriteReplace::BULLET_VIS_NONE;
	}
	bool const is_free_fall = b->Class->IsDropping
		|| SpriteReplace::Is_Free_Fall_Bomb_Bullet(b->Class->IniName);
	return SpriteReplace::Classify_Bullet(
		b->Class->Name(),
		b->Class->Graphic_Name(),
		b->Class->IsInvisible,
		b->Is_Hover_Rocket(),
		b->Resolve_Shader_Shell_Kind(),
		is_free_fall);
}


bool Is_Crystal_Shard(BulletClass const * b)
{
	return Bullet_Visual_Kind(b) == SpriteReplace::BULLET_VIS_CRYSTAL_SHARD;
}


BulletTrailKind Bullet_Trail_Kind(BulletClass const * b)
{
	if (b == nullptr) {
		return BTRAIL_NONE;
	}
	switch (Bullet_Visual_Kind(b)) {
		case SpriteReplace::BULLET_VIS_HOVER_ROCKET: return BTRAIL_HOVER_ROCKET;
		case SpriteReplace::BULLET_VIS_ARTY_155: return BTRAIL_ARTY_155;
		case SpriteReplace::BULLET_VIS_JUGG_90: return BTRAIL_JUGG_90;
		case SpriteReplace::BULLET_VIS_DRAGON_MISSILE: return BTRAIL_DRAGON_MISSILE;
		case SpriteReplace::BULLET_VIS_MULTI_MISSILE: return BTRAIL_MULTI_MISSILE;
		case SpriteReplace::BULLET_VIS_CHEM_MISSILE: return BTRAIL_CHEM_MISSILE;
		case SpriteReplace::BULLET_VIS_SHELL_120MM: return BTRAIL_SHELL_120MM;
		default: break;
	}
	auto found = _Bullets.find(b->ID);
	if (found != _Bullets.end() && found->second.Object == b) {
		return found->second.TrailKind;
	}
	return BTRAIL_NONE;
}


void Append_Trail_Knot(std::vector<TrailKnot> & knots, Coord const & pos, float time_sec, float min_step, int max_knots)
{
	if (!knots.empty()) {
		Coord const & last = knots.back().At;
		double const dx = static_cast<double>(pos.X - last.X);
		double const dy = static_cast<double>(pos.Y - last.Y);
		double const dz = static_cast<double>(pos.Z - last.Z);
		if (dx * dx + dy * dy + dz * dz < static_cast<double>(min_step) * static_cast<double>(min_step)) {
			return;
		}
	}
	if (static_cast<int>(knots.size()) >= max_knots) {
		knots.erase(knots.begin());
	}
	knots.push_back(TrailKnot{ pos, time_sec });
}


void Track_Bullets(void)
{
	if (Frame == _BulletFrame) {
		return;
	}
	bool const gap = (_BulletFrame < 0 || Frame < _BulletFrame || Frame - _BulletFrame > 30);
	_BulletFrame = Frame;
	float const sim_sec = static_cast<float>(Frame) / static_cast<float>(TICKS_PER_SECOND);
	if (gap) {
		_Bullets.clear();
		_BulletTrails.clear();
	}
	for (int i = 0; i < Bullets.Count(); i++) {
		BulletClass const * b = Bullets[i];
		if (b == nullptr || !b->IsActive || b->IsInLimbo || b->ID <= 0) {
			continue;
		}
		Coord const pos = Vehicle3D::Shot_Place(*b);		// Its own place, or on its way there from the muzzle of a 3D model.
		auto found = _Bullets.find(b->ID);
		bool const fresh = found == _Bullets.end();
		int const tick_gap = (!fresh && found->second.Object == b) ? (Frame - found->second.Seen) : 0;
		bool const bridged = tick_gap >= 1 && tick_gap <= 8;
		Tracked & t = fresh ? _Bullets[b->ID] : found->second;
		bool const snap = fresh || t.Object != b || t.Seen != Frame - 1
			|| std::abs(pos.X - t.Curr.X) > CELL_LEPTON * 2 || std::abs(pos.Y - t.Curr.Y) > CELL_LEPTON * 2;
		bool const trail_snap = fresh || t.Object != b || !bridged
			|| std::abs(pos.X - t.Curr.X) > CELL_LEPTON * 2 * tick_gap
			|| std::abs(pos.Y - t.Curr.Y) > CELL_LEPTON * 2 * tick_gap;
		float const held = Vehicle3D::Shot_Left(*b);
		t.Object = b;
		t.Prev = snap ? pos : t.Curr;
		t.Curr = pos;
		t.PrevHeld = snap ? held : t.Held;
		t.Held = held;
		t.Seen = Frame;
		Coord const drift = Vehicle3D::Shot_Drift(*b);
		t.VelX = static_cast<float>(b->Velocity.X + drift.X);
		t.VelY = static_cast<float>(b->Velocity.Y + drift.Y);
		t.VelZ = static_cast<float>(b->Velocity.Z + drift.Z);

		BulletTrailKind trail_kind = Bullet_Trail_Kind(b);
		if (trail_kind == BTRAIL_NONE && !fresh && !trail_snap) {
			trail_kind = t.TrailKind;
		}
		t.TrailKind = trail_kind;
		if (trail_kind != BTRAIL_NONE) {
			BulletTrailSpec const & spec = Bullet_Trail_Spec(trail_kind);
			auto tfound = _BulletTrails.find(b->ID);
			bool const tnew = (tfound == _BulletTrails.end()) || tfound->second.Object != b || tfound->second.Kind != trail_kind || trail_snap;
			if (!tnew || static_cast<int>(_BulletTrails.size()) < spec.MaxTrails * 2) {
				BulletTrail & rt = _BulletTrails[b->ID];
				if (tnew) {
					rt = BulletTrail();
					rt.Object = b;
					rt.Kind = trail_kind;
					rt.SpawnSec = sim_sec;
					rt.Seed = static_cast<unsigned>(b->ID) * 2654435761u ^ static_cast<unsigned>(Frame) * 40503u;
					rt.Knots.push_back(TrailKnot{ pos, sim_sec });
				}
				rt.SeenFrame = Frame;
				rt.Active = true;
				rt.HasShadow = (b->Class == nullptr || b->Class->IsShadow);
				rt.IsOnBridge = b->IsOnBridge;
				if (tnew) {
					rt.PrevHead = pos;
				} else if (tick_gap > 1) {
					rt.PrevHead = Coord(
						pos.X - (pos.X - rt.Head.X) / tick_gap,
						pos.Y - (pos.Y - rt.Head.Y) / tick_gap,
						pos.Z - (pos.Z - rt.Head.Z) / tick_gap);
				} else {
					rt.PrevHead = rt.Head;
				}
				rt.Head = pos;
				rt.VelX = t.VelX;
				rt.VelY = t.VelY;
				rt.VelZ = t.VelZ;
				rt.LastSeenSec = sim_sec;
				Append_Trail_Knot(rt.Knots, pos, sim_sec, spec.KnotStepLeptons, spec.MaxKnots);
			}
		}
	}
	for (auto it = _Bullets.begin(); it != _Bullets.end(); ) {
		if (it->second.Seen != Frame) {
			it = _Bullets.erase(it);
		} else {
			++it;
		}
	}
	for (auto it = _BulletTrails.begin(); it != _BulletTrails.end(); ) {
		BulletTrail & rt = it->second;
		BulletTrailSpec const & spec = Bullet_Trail_Spec(rt.Kind);
		if (rt.SeenFrame != Frame) {
			if (rt.Active) {
				rt.Active = false;
				Append_Trail_Knot(rt.Knots, rt.Head, rt.LastSeenSec, 8.0f, spec.MaxKnots);
			}
			if (sim_sec - rt.LastSeenSec > spec.TrailLifeS + 0.1f) {
				it = _BulletTrails.erase(it);
				continue;
			}
		}
		++it;
	}
}


void Bullet_Trail_Lights(float alpha)
{
	Track_Bullets();
	for (auto const & kv : _BulletTrails) {
		BulletTrail const & rt = kv.second;
		if (!rt.Active || rt.Kind == BTRAIL_NONE) {
			continue;
		}
		Coord const at = Lerp(rt.PrevHead, rt.Head, alpha);
		if (!Visible(at)) {
			continue;
		}
		BulletTrailSpec const & spec = Bullet_Trail_Spec(rt.Kind);
		bool const chem = (rt.Kind == BTRAIL_CHEM_MISSILE);
		GpuWorldLight w;
		w.Kind = GPU_LIGHT_POINT;
		w.X = static_cast<float>(at.X);
		w.Y = static_cast<float>(at.Y);
		w.Z = static_cast<float>(at.Z);
		w.Reach = spec.LightReachLeptons;
		w.R = (chem ? 0.36f : 0.96f) * spec.LightStrength;
		w.G = (chem ? 0.98f : 0.56f) * spec.LightStrength;
		w.B = (chem ? 0.28f : 0.18f) * spec.LightStrength;
		w.KZ = 1.0f;
		float sx = 0.0f;
		float sy = 0.0f;
		Project(at, sx, sy);
		w.ScreenX = sx;
		w.ScreenY = sy;
		w.ScreenR = spec.LightReachLeptons * LEPTONS_TO_PX;
		GpuLight_Add(GPU_LIGHT_FLASH, w);
	}
}


void Compute_Trail_Aft_Vector(BulletTrail const & rt, Coord const & live_head, float hx, float hy, float & ax, float & ay)
{
	Coord const ahead(
		live_head.X + static_cast<int>(rt.VelX * 4.0f),
		live_head.Y + static_cast<int>(rt.VelY * 4.0f),
		live_head.Z + static_cast<int>(rt.VelZ * 4.0f));
	float fx = 0.0f, fy = 0.0f;
	Project(ahead, fx, fy);
	ax = hx - fx;
	ay = hy - fy;
	float alen = std::sqrt(ax * ax + ay * ay);
	if (alen < 0.25f) {
		float px = 0.0f, py = 0.0f;
		Project(rt.PrevHead, px, py);
		ax = px - hx;
		ay = py - hy;
		alen = std::sqrt(ax * ax + ay * ay);
	}
	if (alen < 0.25f) {
		ax = 0.0f;
		ay = 1.0f;
	} else {
		ax /= alen;
		ay /= alen;
	}
}


/*
 * Hover MLRS shader rockets (HVR) and Artillery 155mm / Juggernaut Jugg90mm ballistic shells:
 * draws a curved volumetric smoke ribbon that drifts downwind and lingers after impact, plus an
 * oriented steel casing + nose glint, motor exhaust / hot base-bleed tracer, and ground shadow.
 */
void Draw_Bullet_Trails(float now, float alpha)
{
	if (_BulletTrails.empty()) {
		return;
	}
	float const time_sec = (static_cast<float>(Frame) + alpha) / static_cast<float>(TICKS_PER_SECOND);
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);

	for (auto const & kv : _BulletTrails) {
		BulletTrail const & rt = kv.second;
		if (rt.Knots.empty() || rt.Kind == BTRAIL_NONE) {
			continue;
		}
		BulletTrailSpec const & spec = Bullet_Trail_Spec(rt.Kind);
		bool const ballistic = (rt.Kind == BTRAIL_ARTY_155 || rt.Kind == BTRAIL_JUGG_90 || rt.Kind == BTRAIL_SHELL_120MM);
		bool const chem = (rt.Kind == BTRAIL_CHEM_MISSILE);
		Coord const live_head = rt.Active ? Lerp(rt.PrevHead, rt.Head, alpha) : rt.Head;
		float const live_sec = rt.Active ? time_sec : rt.LastSeenSec;

		// Build polyline points oldest -> newest (including the live interpolated head).
		constexpr int MAX_POLY = LBS::MAX_KNOTS + 1;
		TrailKnot poly[MAX_POLY];
		int count = 0;
		int const max_knots = std::min(spec.MaxKnots, MAX_POLY - 1);
		for (size_t k = 0; k < rt.Knots.size() && count < max_knots; k++) {
			poly[count++] = rt.Knots[k];
		}
		if (rt.Active && count > 0) {
			Coord const & back = poly[count - 1].At;
			if (live_head.X != back.X || live_head.Y != back.Y || live_head.Z != back.Z) {
				poly[count++] = TrailKnot{ live_head, live_sec };
			}
		}

		// Emit volumetric smoke ribbon along the curved path (walk backwards from head, capping count).
		struct PuffSample {
			Coord At;
			float Born;
			unsigned Idx;
		};
		constexpr int MAX_SAMPLES = LBS::MAX_PUFFS_PER_TRAIL;
		PuffSample samples[MAX_SAMPLES];
		int scount = 0;
		int const max_puffs = std::min(spec.MaxPuffs, MAX_SAMPLES);
		unsigned sample_idx = 0;
		for (int seg = count - 2; seg >= 0 && scount < max_puffs; seg--) {
			Coord const & a = poly[seg].At;
			Coord const & b = poly[seg + 1].At;
			double const dx = static_cast<double>(b.X - a.X);
			double const dy = static_cast<double>(b.Y - a.Y);
			double const dz = static_cast<double>(b.Z - a.Z);
			double const dist = std::sqrt(dx * dx + dy * dy + dz * dz);
			int const steps = std::max(1, static_cast<int>(std::ceil(dist / static_cast<double>(spec.PuffStepLeptons))));
			for (int s = steps - 1; s >= 0 && scount < max_puffs; s--) {
				float const f = (static_cast<float>(s) + 0.5f) / static_cast<float>(steps);
				float const born = poly[seg].TimeSec + (poly[seg + 1].TimeSec - poly[seg].TimeSec) * f;
				float const age_s = time_sec - born;
				if (age_s >= 0.0f && age_s < spec.TrailLifeS) {
					unsigned const seed = chem && VfxDemo::WeatherStudy ? static_cast<unsigned>(born * 240.0f) : sample_idx;
					samples[scount++] = PuffSample{ Lerp(a, b, f), born, seed };
				}
				sample_idx++;
			}
		}

		// Draw oldest tail puffs first so warmer younger smoke sits naturally near the projectile.
		float const scatter_base = ballistic ? 6.0f : 10.0f;
		float const scatter_grow = ballistic ? 20.0f : 36.0f;
		float const hot_window = ballistic ? 0.09f : 0.14f;
		for (int si = scount - 1; si >= 0 && _Puffs < ShaderFxLook::Gun::MAX_PUFFS; si--) {
			float const age_s = time_sec - samples[si].Born;
			float const u = std::clamp(age_s / spec.TrailLifeS, 0.0f, 1.0f);
			float const h1 = ShaderFX::Hash(rt.Seed, 101u + samples[si].Idx);
			float const h2 = ShaderFX::Hash(rt.Seed, 211u + samples[si].Idx);
			float const jx = (h1 - 0.5f) * (scatter_base + scatter_grow * u);
			float const jy = (h2 - 0.5f) * (scatter_base + scatter_grow * u);
			Coord sc = samples[si].At;
			sc.X += static_cast<int>(jx + east * spec.SmokeWindLeptons * u * u);
			sc.Y += static_cast<int>(jy - north * spec.SmokeWindLeptons * u * u);
			sc.Z += static_cast<int>(spec.SmokeRiseLeptons * age_s * (0.75f + 0.5f * h1));
			if (!Visible(sc)) {
				continue;
			}
			float px = 0.0f, py = 0.0f;
			Project(sc, px, py);
			bool const hot = rt.Active && age_s < hot_window;
			float const hot_k = hot ? (1.0f - age_s / hot_window) : 0.0f;
			float const grey = (ballistic ? 0.68f : 0.58f) - (ballistic ? 0.16f : 0.18f) * u;
			GpuCfxShape p;
			p.List = GPU_CFX_WORLD;
			p.Blend = GPU_CFX_ALPHA;
			p.Kind = GPU_CFX_PUFF;
			p.Seed = h1;
			p.Age = u;
			p.Time = now;
			if (chem) {
				p.R = (grey * 0.65f) + hot_k * 0.18f;
				p.G = (grey * 1.10f) + hot_k * 0.30f;
				p.B = (grey * 0.52f) + hot_k * 0.08f;
			} else {
				p.R = grey + hot_k * (ballistic ? 0.24f : 0.28f);
				p.G = grey + hot_k * (ballistic ? 0.12f : 0.14f);
				p.B = grey * 1.02f - hot_k * 0.06f;
			}
			p.A = spec.SmokeA * std::min(1.0f, age_s / 0.025f) * (1.0f - u) * (1.0f - 0.4f * u);
			p.P[0] = spec.SmokeRadMinPx + spec.SmokeRadGrowPx * std::sqrt(u) * (0.82f + 0.36f * h2);
			p.P[2] = ballistic ? 0.52f : 0.65f;
			p.P[3] = chem ? 0.0f : (ballistic ? 0.58f : 0.72f) * hot_k;
			if (chem && VfxDemo::WeatherStudy) {
				float const vapour = (1.0f - u) * (0.65f + h2 * 0.35f);
				p.R = 0.17f + 0.20f * vapour + 0.52f * hot_k;
				p.G = 0.25f + 0.40f * vapour + 0.32f * hot_k;
				p.B = 0.19f + 0.05f * vapour + 0.21f * hot_k;
				p.P[0] *= 1.1f + 0.55f * u;
				p.A *= 0.89f + 0.35f * vapour;
			}
			p.Upright = true;
			GpuCfx_Box(p, px + 0.5f, py + 0.5f, p.P[0], p.P[0] * 0.85f, Projectile_Depth(sc, -6.0f));
			_Puffs++;
		}

		if (!rt.Active || !Visible(live_head)) {
			continue;
		}

		// Ground shadow underneath ballistic shells, matching bridge-deck height rules.
		if (ballistic && rt.HasShadow) {
			int height_gl = Map.Get_Height_GL(live_head);
			int height_agl = live_head.Z - height_gl;
			if (!rt.IsOnBridge && Map[live_head].IsUnderBridge && height_agl >= BRIDGE_LEPTON_HEIGHT) {
				height_agl -= BRIDGE_LEPTON_HEIGHT;
				height_gl += BRIDGE_LEPTON_HEIGHT;
			}
			if (height_agl > 0) {
				Coord ground = live_head;
				ground.Z = height_gl;
				if (Visible(ground)) {
					float gx = 0.0f, gy = 0.0f;
					Project(ground, gx, gy);
					float const alt_k = std::clamp(static_cast<float>(height_agl) / LBS::SHADOW_ALT_SCALE_LEPTONS, 0.0f, 1.0f);
					float const base_r = (rt.Kind == BTRAIL_ARTY_155) ? LBS::ARTY_SHADOW_PX
						: ((rt.Kind == BTRAIL_JUGG_90) ? LBS::JUGG_SHADOW_PX : 3.2f);
					float const sr = base_r * (1.0f + 0.35f * alt_k);
					GpuCfxShape sh;
					sh.List = GPU_CFX_GROUND;
					sh.Blend = GPU_CFX_ALPHA;
					sh.Kind = GPU_CFX_STAIN;
					sh.Seed = ShaderFX::Hash(rt.Seed, 71u);
					sh.Time = now;
					sh.R = 0.02f;
					sh.G = 0.02f;
					sh.B = 0.03f;
					sh.A = LBS::SHADOW_A * (1.0f - 0.48f * alt_k);
					sh.P[2] = 0.35f;
					GpuCfx_Box(sh, gx + 0.5f, gy + 0.5f, sr, sr * 0.55f, Ground_Depth(ground, 2.0f));
				}
			}
		}

		float hx = 0.0f, hy = 0.0f;
		Project(live_head, hx, hy);
		float ax = 0.0f, ay = 1.0f;
		Compute_Trail_Aft_Vector(rt, live_head, hx, hy, ax, ay);
		float const z = Projectile_Depth(live_head, 0.0f);

		// 1. Sleek steel casing aligned along velocity.
		GpuCfxShape body;
		body.List = GPU_CFX_WORLD;
		body.Blend = GPU_CFX_ALPHA;
		body.Kind = GPU_CFX_TRACER;
		body.Time = now;
		body.R = ballistic ? 0.28f : 0.36f;
		body.G = ballistic ? 0.31f : 0.39f;
		body.B = ballistic ? 0.35f : 0.44f;
		body.A = ballistic ? 0.98f : 0.96f;
		body.P[1] = spec.BodyHalfWPx;
		GpuCfx_Line(body,
			hx + ax * spec.BodyTailPx, hy + ay * spec.BodyTailPx,
			hx - ax * spec.BodyLenPx, hy - ay * spec.BodyLenPx,
			spec.BodyHalfWPx + 1.5f, 0.8f, z, z);

		// 2. Crisp nose glint for high-contrast readability over dark or bright terrain.
		if (_Tracers < ShaderFxLook::Gun::MAX_TRACERS) {
			GpuCfxShape glint;
			glint.List = GPU_CFX_LIGHT;
			glint.Blend = GPU_CFX_SCREEN;
			glint.Kind = GPU_CFX_TRACER;
			glint.Time = now;
			glint.R = ballistic ? 1.0f : 0.92f;
			glint.G = ballistic ? 0.92f : 0.95f;
			glint.B = ballistic ? 0.76f : 1.0f;
			glint.A = ballistic ? 0.78f : 0.72f;
			glint.P[1] = ballistic ? 0.70f : 0.65f;
			GpuCfx_Line(glint,
				hx + ax * 0.5f, hy + ay * 0.5f,
				hx - ax * (spec.BodyLenPx * 0.85f), hy - ay * (spec.BodyLenPx * 0.85f),
				2.0f, 0.5f, z - 1.0f, z - 1.0f);
			_Tracers++;
		}

		// 3. Exhaust flame (missiles) or hot base-bleed tracer + glow (155mm / Jugg90mm / 120mm).
		float const noz_x = hx + ax * spec.BodyTailPx;
		float const noz_y = hy + ay * spec.BodyTailPx;
		if (ballistic) {
			bool const arty = (rt.Kind == BTRAIL_ARTY_155);
			bool const shell120 = (rt.Kind == BTRAIL_SHELL_120MM);
			float const tracer_len = arty ? LBS::ARTY_TRACER_LEN_PX : (shell120 ? 12.5f : LBS::JUGG_TRACER_LEN_PX);
			float const tracer_w = arty ? LBS::ARTY_TRACER_HALF_W_PX : (shell120 ? 0.90f : LBS::JUGG_TRACER_HALF_W_PX);
			float const glow_px = arty ? LBS::ARTY_BASE_GLOW_PX : (shell120 ? 3.4f : LBS::JUGG_BASE_GLOW_PX);
			if (_Tracers < ShaderFxLook::Gun::MAX_TRACERS) {
				GpuCfxShape tr;
				tr.List = GPU_CFX_LIGHT;
				tr.Blend = GPU_CFX_SCREEN;
				tr.Kind = GPU_CFX_TRACER;
				tr.Time = now;
				tr.R = 1.0f;
				tr.G = shell120 ? 0.80f : 0.62f;
				tr.B = shell120 ? 0.36f : 0.20f;
				tr.A = shell120 ? 0.95f : 0.92f;
				tr.P[1] = tracer_w;
				GpuCfx_Line(tr,
					noz_x + ax * tracer_len, noz_y + ay * tracer_len,
					noz_x, noz_y,
					tracer_w + 2.5f, 1.0f, z, z);
				_Tracers++;
			}
			GpuCfxShape bglow;
			bglow.List = GPU_CFX_LIGHT;
			bglow.Blend = GPU_CFX_SCREEN;
			bglow.Kind = GPU_CFX_GLOW;
			bglow.Time = now;
			bglow.R = 1.0f;
			bglow.G = shell120 ? 0.78f : 0.68f;
			bglow.B = shell120 ? 0.34f : 0.24f;
			bglow.A = shell120 ? 0.54f : 0.60f;
			bglow.P[1] = 1.7f;
			GpuCfx_Box(bglow, noz_x + 0.5f, noz_y + 0.5f, glow_px, glow_px * 0.85f, z);
		} else {
			bool const dragon = (rt.Kind == BTRAIL_DRAGON_MISSILE);
			float const jet_len = dragon ? 9.5f : (chem ? 11.5f : LHR::PLUME_LEN_PX);
			float const jet_w = dragon ? 1.30f : (chem ? 1.55f : LHR::PLUME_HALF_W_PX);
			float const glow_px = dragon ? 4.8f : LHR::NOZZLE_GLOW_PX;
			GpuCfxShape jet;
			jet.List = GPU_CFX_LIGHT;
			jet.Blend = GPU_CFX_SCREEN;
			jet.Kind = GPU_CFX_JET;
			jet.Seed = ShaderFX::Hash(rt.Seed, 17u);
			jet.Time = now;
			jet.R = chem ? 0.45f : 1.0f;
			jet.G = chem ? 1.0f : 0.64f;
			jet.B = chem ? 0.30f : 0.22f;
			jet.A = 0.94f;
			jet.P[0] = jet_len;
			jet.P[1] = jet_w;
			GpuCfx_Oriented(jet, noz_x, noz_y, ax, ay, -1.8f, jet_len + 1.5f, jet_w * 3.4f, z, z);

			GpuCfxShape nglow;
			nglow.List = GPU_CFX_LIGHT;
			nglow.Blend = GPU_CFX_SCREEN;
			nglow.Kind = GPU_CFX_GLOW;
			nglow.Time = now;
			nglow.R = chem ? 0.48f : 1.0f;
			nglow.G = chem ? 1.0f : 0.74f;
			nglow.B = chem ? 0.32f : 0.30f;
			nglow.A = 0.56f;
			nglow.P[1] = 1.8f;
			GpuCfx_Box(nglow, noz_x + 0.5f, noz_y + 0.5f, glow_px, glow_px * 0.85f, z);
		}
	}
}


bool Is_Plasma(BulletClass const * b)
{
	return Bullet_Visual_Kind(b) == SpriteReplace::BULLET_VIS_TORPEDO_PLASMA;
}


/*
 * Plasma bolts (ProtonTorpedo, ProtonBlast, ProtonBlastAA / TORPEDO):
 * a pulsing luminous head and soft trailing tail replacing TORPEDO.SHP.
 */
void Draw_Plasma(float now, float alpha)
{
	if (Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return;
	}
	for (int i = 0; i < Bullets.Count() && _Beams < LB::MAX_BEAMS; i++) {
		BulletClass const * b = Bullets[i];
		if (b == nullptr || !b->IsActive || b->IsInLimbo || !Is_Plasma(b)) {
			continue;
		}
		auto found = _Bullets.find(b->ID);
		if (found == _Bullets.end() || found->second.Object != b) {
			continue;
		}
		Tracked const & t = found->second;
		Coord const at = Lerp(t.Prev, t.Curr, alpha);
		if (!Visible(at)) {
			continue;
		}
		float hx, hy, px, py;
		Project(at, hx, hy);
		Project(t.Prev, px, py);
		float dx = px - hx;
		float dy = py - hy;
		float const len = std::sqrt(dx * dx + dy * dy);
		if (len > 0.5f) {
			dx /= len;
			dy /= len;
		} else {
			dx = 0.0f;
			dy = 1.0f;
		}
		bool const blast = SpriteReplace::Contains_No_Case(b->Class->Name(), "Blast");
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_SCREEN;
		s.Kind = GPU_CFX_PLASMA;
		s.Seed = ShaderFX::Hash(static_cast<unsigned>(b->ID), 7u);
		s.Time = now;
		s.R = blast ? 0.72f : 0.48f;
		s.G = blast ? 0.58f : 0.94f;
		s.B = 1.0f;
		s.A = std::min(1.0f, LB::PLASMA_STRENGTH * 1.15f);
		s.P[0] = LB::PLASMA_TAIL_PX;
		s.P[1] = LB::PLASMA_HEAD_PX * (blast ? 1.45f : 1.08f);
		// Local y runs backwards from the head along the flight path.
		GpuCfx_Oriented(s, hx, hy, dx, dy, -s.P[1] * 2.5f, LB::PLASMA_TAIL_PX + s.P[1], s.P[1] * 2.5f, Projectile_Depth(at, 0.0f), Projectile_Depth(at, 0.0f));
		_Beams++;
	}
}


/*
 * Live Fiend crystal shard projectiles (DogShard / CRYSTAL4):
 * refractive glowing green crystalline shard streak replacing CRYSTAL4.SHP.
 */
void Draw_Bullet_Shards(float now, float alpha)
{
	if (Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return;
	}
	for (int i = 0; i < Bullets.Count() && _Beams < LB::MAX_BEAMS - 1; i++) {
		BulletClass const * b = Bullets[i];
		if (b == nullptr || !b->IsActive || b->IsInLimbo || !Is_Crystal_Shard(b)) {
			continue;
		}
		auto found = _Bullets.find(b->ID);
		if (found == _Bullets.end() || found->second.Object != b) {
			continue;
		}
		Tracked const & t = found->second;
		Coord const at = Lerp(t.Prev, t.Curr, alpha);
		if (!Visible(at)) {
			continue;
		}
		float hx = 0.0f, hy = 0.0f, px = 0.0f, py = 0.0f;
		Project(at, hx, hy);
		Project(t.Prev, px, py);
		float dx = px - hx;
		float dy = py - hy;
		float const len = std::sqrt(dx * dx + dy * dy);
		if (len > 0.5f) {
			dx /= len;
			dy /= len;
		} else {
			dx = 0.0f;
			dy = 1.0f;
		}
		float const z = Projectile_Depth(at, 0.0f);
		unsigned const id = static_cast<unsigned>(b->ID);

		GpuCfxShape shard;
		shard.List = GPU_CFX_WORLD;
		shard.Blend = GPU_CFX_ALPHA;
		shard.Kind = GPU_CFX_SHARD;
		shard.Seed = ShaderFX::Hash(id, 37u);
		shard.Time = now;
		shard.R = 0.26f;
		shard.G = 0.94f;
		shard.B = 0.34f;
		shard.A = 0.96f;
		shard.P[0] = 16.0f;
		shard.P[1] = 2.6f;
		GpuCfx_Oriented(shard, hx, hy, dx, dy, -4.5f, 17.5f, 4.5f, z, z);

		GpuCfxShape glow = shard;
		glow.List = GPU_CFX_LIGHT;
		glow.Blend = GPU_CFX_SCREEN;
		glow.R = 0.45f;
		glow.G = 1.0f;
		glow.B = 0.48f;
		glow.A = 0.78f;
		glow.P[0] = 20.0f;
		glow.P[1] = 3.4f;
		GpuCfx_Oriented(glow, hx, hy, dx, dy, -5.5f, 21.0f, 6.0f, z, z);

		if (GpuCfx_Can_Record(1)) {
			GpuCfxShape glint;
			glint.List = GPU_CFX_LIGHT;
			glint.Blend = GPU_CFX_SCREEN;
			glint.Kind = GPU_CFX_GLINT;
			glint.Seed = ShaderFX::Hash(id, 41u);
			glint.Age = 0.9f;
			glint.Time = now;
			glint.R = 0.65f;
			glint.G = 1.0f;
			glint.B = 0.58f;
			glint.A = 0.65f;
			glint.P[0] = 8.0f;
			glint.P[1] = ShaderFX::Hash(id, 43u) * 3.14159f;
			GpuCfx_Box(glint, hx + 0.5f, hy + 0.5f, 6.5f, 6.5f, z + 1.0f);
		}
		_Beams++;
	}
}


/*
 * ---- Group B: gunfire ------------------------------------------------------------------
 * Shots are remembered when the weapon fires (TechnoClass::Fire_At, render-only call) with the
 * muzzle and target points of that moment; flashes, tracers and smoke are then pure functions of
 * the shot's age in game frames (smoothed), so a paused game holds still and nothing advances
 * outside the simulation's own frames.
 */
namespace LG = ShaderFxLook::Gun;

enum ShotClass : uint8_t {
	SHOT_NONE = 0,
	SHOT_RIFLE,
	SHOT_MG,
	SHOT_CANNON,
	SHOT_MISSILE,
	SHOT_LOB
};

struct Shot
{
	Coord Muzzle;
	Coord Target;
	int Frame;
	unsigned Seed;
	float Size;			// 0..1 (cannon / artillery smoke and flash size from damage).
	float Tracer;		// Tracer strength (0 = none).
	float Stagger;		// Game frames between pulses of a stream shot.
	uint8_t Class;
	uint8_t Tracers;	// 0, 1 or 2 per pulse.
	uint8_t Pulses;		// 1, or LG::STREAM_PULSES for a stream shot.
	bool Heavy;			// A heavy gun's shot: a bigger, longer flash with a bloom (LG::HEAVY_*).
	bool OwnFlame;		// The firer is a 3D vehicle or soldier that draws its muzzle flame itself (gpumuzzle.h).
	bool HasBackblast;	// Rocket pod stern backblast (TDMLRS, HVR).
	Coord BackblastAt;
	float BackblastDx;
	float BackblastDy;
	bool Used;
};

Shot _Shots[LG::EVENTS];
int _ShotHead = 0;


uint8_t Classify(TechnoClass const & firer, WeaponTypeClass const & w)
{
	if (w.IsLaser || w.IsRailgun || w.IsSonic || w.IsElectric || w.UseFireParticles || w.UseSparkParticles) {
		return SHOT_NONE;		// Beams have their own emitter glow; flamers their own fire.
	}
	BulletTypeClass const * b = w.Bullet;
	if (b == nullptr) {
		return SHOT_NONE;
	}
	char const * name = b->Name();
	if (name != nullptr && std::strstr(name, "Proton") != nullptr) {
		return SHOT_NONE;		// Plasma bolts (group A).
	}
	if (b->ROT > 0 && !b->IsInvisible) {
		return SHOT_MISSILE;
	}
	if (b->IsArcing || w.IsLobber) {
		return SHOT_LOB;
	}
	if (b->IsDropping || SpriteReplace::Is_Free_Fall_Bomb_Bullet(b->IniName)) {
		return SHOT_NONE;		// Bombs fall; nothing leaves a muzzle.
	}
	if (!b->IsInvisible) {
		return SHOT_CANNON;		// A visible shell (Cannon projectiles).
	}
	if (firer.RTTI == RTTI_INFANTRY) {
		return (w.Attack >= 60) ? SHOT_CANNON : SHOT_RIFLE;
	}
	return (w.Attack >= 40) ? SHOT_CANNON : SHOT_MG;	// Instant-hit cannons (120mm) vs machine guns.
}


void Shot_Look(uint8_t cls, float & len, float & w, float & life, float & a, float & r, float & g, float & b)
{
	switch (cls) {
		case SHOT_RIFLE: len = LG::RIFLE_LEN; w = LG::RIFLE_W; life = LG::RIFLE_LIFE; a = LG::RIFLE_A; r = 1.0f; g = 0.84f; b = 0.48f; break;
		case SHOT_MG: len = LG::MG_LEN; w = LG::MG_W; life = LG::MG_LIFE; a = LG::MG_A; r = 1.0f; g = 0.82f; b = 0.45f; break;
		case SHOT_CANNON: len = LG::CANNON_LEN; w = LG::CANNON_W; life = LG::CANNON_LIFE; a = LG::CANNON_A; r = 1.0f; g = 0.68f; b = 0.30f; break;
		case SHOT_MISSILE: len = LG::MISSILE_LEN; w = LG::MISSILE_W; life = LG::MISSILE_LIFE; a = LG::MISSILE_A; r = 1.0f; g = 0.60f; b = 0.25f; break;
		default: len = LG::LOB_LEN; w = LG::LOB_W; life = LG::LOB_LIFE; a = LG::LOB_A; r = 1.0f; g = 0.66f; b = 0.28f; break;
	}
}


void Draw_Shot(Shot & s, float now, float alpha, float wind_x, float wind_y)
{
	float const age = static_cast<float>(Frame - s.Frame) + alpha;
	if (age < 0.0f) {
		return;
	}
	float len, w, life, a, cr, cg, cb;
	Shot_Look(s.Class, len, w, life, a, cr, cg, cb);
	if (s.Heavy) {
		len *= LG::HEAVY_LEN_K;
		w *= LG::HEAVY_W_K;
		life += LG::HEAVY_LIFE_ADD;
		a = std::min(1.0f, a * 1.1f);
	}
	bool const smoky = (s.Class == SHOT_CANNON || s.Class == SHOT_LOB || s.Class == SHOT_MISSILE);
	float const smoke_life = (LG::SMOKE_LIFE_S + LG::SMOKE_LIFE_SIZE_S * s.Size + LG::SMOKE_STAGGER_S * (LG::SMOKE_PUFFS + 3)) * static_cast<float>(TICKS_PER_SECOND);
	float const dist = static_cast<float>((s.Target - s.Muzzle).Length());
	float const tracer_life = (s.Tracers > 0) ? dist / LG::TRACER_SPEED + LG::TRACER_FADE : 0.0f;
	bool const cannon_tracer = s.Class == SHOT_CANNON;
	float const tracer_len = cannon_tracer ? LG::TRACER_CANNON_LEN_PX : LG::TRACER_LEN_PX;
	float const tracer_w = cannon_tracer ? LG::TRACER_CANNON_W_PX : LG::TRACER_W_PX;
	float const end = std::max({ life, smoky ? smoke_life + 6.0f : 0.0f, tracer_life }) + s.Stagger * static_cast<float>(s.Pulses - 1);
	if (age > end) {
		s.Used = false;
		return;
	}

	float mx, my, tx, ty;
	Project(s.Muzzle, mx, my);
	Project(s.Target, tx, ty);
	float dx = tx - mx;
	float dy = ty - my;
	float const dl = std::sqrt(dx * dx + dy * dy);
	if (dl > 0.5f) {
		dx /= dl;
		dy /= dl;
	} else {
		dx = 0.0f;
		dy = 1.0f;
	}
	bool const muzzle_seen = Visible(s.Muzzle);

	if (s.HasBackblast && age < 22.0f && Visible(s.BackblastAt)) {
		float bxp = 0.0f, byp = 0.0f;
		Project(s.BackblastAt, bxp, byp);
		float const bdz = Projectile_Depth(s.BackblastAt, -2.0f);
		float const bdx = 0.70710678f * (s.BackblastDx - s.BackblastDy);
		float const bdy = 0.35355339f * (s.BackblastDx + s.BackblastDy);
		float const blen = std::max(std::hypot(bdx, bdy), 1.0e-4f);
		float const ux = bdx / blen, uy = bdy / blen;
		if (age < 4.5f) {
			float const f = 1.0f - age / 4.5f;
			GpuCfxShape bf;
			bf.List = GPU_CFX_LIGHT;
			bf.Blend = GPU_CFX_SCREEN;
			bf.Kind = GPU_CFX_MUZZLE;
			bf.Seed = ShaderFX::Hash(s.Seed, 71u);
			bf.Age = age / 4.5f;
			bf.Time = now;
			bf.R = 1.0f; bf.G = 0.68f; bf.B = 0.30f;
			bf.A = 0.65f * f * f;
			bf.P[0] = 10.0f * (0.65f + 0.35f * f);
			bf.P[1] = 3.8f;
			GpuCfx_Oriented(bf, bxp, byp, ux, uy, -2.0f, bf.P[0] + 2.0f, 8.0f, bdz, bdz);
		}
		for (int k = 0; k < 3; ++k) {
			float const ka = age - float(k) * 1.1f;
			if (ka < 0.0f || ka >= 18.0f) continue;
			float const u = ka / 18.0f;
			float const travel = (6.0f + float(k) * 6.0f) * (1.0f - (1.0f - u) * (1.0f - u));
			float const rad = 3.5f + 9.5f * u + float(k) * 1.2f;
			GpuCfxShape bp;
			bp.List = GPU_CFX_WORLD;
			bp.Blend = GPU_CFX_ALPHA;
			bp.Kind = GPU_CFX_PUFF;
			bp.Seed = ShaderFX::Hash(s.Seed, 80u + unsigned(k));
			bp.Age = u;
			bp.Time = now;
			bp.R = 0.78f; bp.G = 0.74f; bp.B = 0.68f;
			bp.A = 0.42f * (1.0f - u) * std::min(1.0f, ka / 1.5f);
			bp.P[0] = rad;
			bp.P[2] = 0.6f;
			GpuCfx_Box(bp, bxp + ux * travel, byp + uy * travel - 3.0f * u, rad, rad * 0.7f, bdz);
		}
	}

	// A stream shot repeats its flash and tracer over the gap to the next real shot.
	for (int pulse = 0; pulse < std::max<int>(s.Pulses, 1); pulse++) {
		float const pa = age - s.Stagger * static_cast<float>(pulse);
		if (pa < 0.0f) {
			break;
		}
		unsigned const pseed = s.Seed + 0x9E3779B9u * static_cast<unsigned>(pulse);

		// Muzzle flash.
		if (muzzle_seen && !s.OwnFlame && pa < life && _Flashes < LG::MAX_FLASHES) {
			float const f = 1.0f - pa / life;
			float const grow = (s.Class == SHOT_CANNON || s.Class == SHOT_LOB) ? (0.7f + 0.5f * s.Size) : 1.0f;
			GpuCfxShape fl;
			fl.List = GPU_CFX_LIGHT;
			fl.Blend = GPU_CFX_SCREEN;
			fl.Kind = GPU_CFX_MUZZLE;
			fl.Seed = ShaderFX::Hash(pseed, static_cast<unsigned>(s.Frame));
			fl.Age = pa / life;
			fl.Time = now;
			fl.R = cr;
			fl.G = cg;
			fl.B = cb;
			fl.A = a * f * std::sqrt(f);
			fl.P[0] = len * grow * (0.75f + 0.25f * f);
			fl.P[1] = w * grow;
			fl.P[2] = 0.0f;
			float const z = Projectile_Depth(s.Muzzle, 0.0f);
			GpuCfx_Oriented(fl, mx, my, dx, dy, -fl.P[1] * 1.1f, fl.P[0] + 2.0f, fl.P[1] * 2.6f, z, z);
			_Flashes++;
			bool const gun = s.Class == SHOT_CANNON || s.Class == SHOT_LOB;
			if ((s.Heavy || gun) && _Flashes < LG::MAX_FLASHES) {
				GpuCfxShape bloom;
				bloom.List = GPU_CFX_LIGHT;
				bloom.Blend = GPU_CFX_SCREEN;
				bloom.Kind = GPU_CFX_GLOW;
				bloom.Time = now;
				bloom.R = 1.0f;
				bloom.G = 0.80f;
				bloom.B = 0.48f;
				bloom.A = (s.Heavy ? LG::HEAVY_GLOW_A : LG::GUN_GLOW_A * (0.6f + 0.4f * s.Size)) * f;
				bloom.P[1] = 1.4f;
				float const rad = (s.Heavy ? LG::HEAVY_GLOW_PX : LG::GUN_GLOW_PX * (0.55f + 0.45f * s.Size)) * (0.7f + 0.3f * f);
				GpuCfx_Box(bloom, mx + dx * 3.0f + 0.5f, my + dy * 3.0f + 0.5f, rad, rad * 0.8f, z);
				_Flashes++;
			}
		}

		// Tracers along the firing line.
		for (int k = 0; k < s.Tracers && _Tracers < LG::MAX_TRACERS; k++) {
			float const travel = (pa - 0.15f * static_cast<float>(k)) * LG::TRACER_SPEED;
			if (travel <= 0.0f || dist < 1.0f || travel > dist + LG::TRACER_SPEED * LG::TRACER_FADE) {
				continue;
			}
			Coord target = s.Target;
			if (k > 0) {
				float const h = ShaderFX::Hash(pseed, 31u + static_cast<unsigned>(k)) - 0.5f;
				target.X += static_cast<int>(h * 2.0f * LG::TRACER_SPREAD_LEPTONS);
				target.Y -= static_cast<int>(h * 2.0f * LG::TRACER_SPREAD_LEPTONS);
			}
			Coord const head = Lerp(s.Muzzle, target, std::min(travel / dist, 1.0f));
			if (!Visible(head)) {
				continue;
			}
			float fade = 1.0f;
			if (travel > dist) {
				fade = std::clamp(1.0f - (travel - dist) / (LG::TRACER_SPEED * LG::TRACER_FADE), 0.0f, 1.0f);
			}
			float hx, hy, ex, ey;
			Project(head, hx, hy);
			Project(target, ex, ey);
			float ux = ex - mx;
			float uy = ey - my;
			float const ul = std::sqrt(ux * ux + uy * uy);
			if (ul < 0.5f) {
				continue;
			}
			ux /= ul;
			uy /= ul;
			// The streak never reaches back past the muzzle.
			float const back = std::min(tracer_len, std::sqrt((hx - mx) * (hx - mx) + (hy - my) * (hy - my)));
			if (back < 1.0f) {
				continue;
			}
			GpuCfxShape tr;
			tr.List = GPU_CFX_LIGHT;
			tr.Blend = GPU_CFX_SCREEN;
			tr.Kind = GPU_CFX_TRACER;
			tr.Time = now;
			tr.R = 1.0f;
			tr.G = 0.86f;
			tr.B = 0.55f;
			tr.A = s.Tracer * fade;
			tr.P[1] = tracer_w;
			float const t_head = std::min(travel / dist, 1.0f);
			float const frac_back = std::clamp(back / std::max(ul, 1.0f), 0.0f, t_head);
			Coord const tail = Lerp(s.Muzzle, target, t_head - frac_back);
			float const z_tail = Projectile_Depth(tail, 0.0f);
			float const z_head = Projectile_Depth(head, 0.0f);
			GpuCfx_Line(tr, hx - ux * back, hy - uy * back, hx, hy, tracer_w + 2.5f, 1.0f, z_tail, z_head);
			_Tracers++;
		}
	}

	// Barrel smoke: a light plume blown out of the muzzle along the shot (muzzle to target), slowing, spreading,
	// rising and thinning; gone in 0.6 s for a light gun, 1.2 s for a heavy one.
	if (smoky && muzzle_seen) {
		float const tsec = age / static_cast<float>(TICKS_PER_SECOND);
		float fx = static_cast<float>(s.Target.X - s.Muzzle.X);
		float fy = static_cast<float>(s.Target.Y - s.Muzzle.Y);
		float const fl = std::sqrt(fx * fx + fy * fy);
		if (fl > 1.0f) {
			fx /= fl;
			fy /= fl;
		} else {
			fx = 0.0f;
			fy = 0.0f;
		}
		bool const missile = s.Class == SHOT_MISSILE;
		int const puffs = missile ? 2 : LG::SMOKE_PUFFS + static_cast<int>(3.0f * s.Size + 0.5f);
		float const life_s = LG::SMOKE_LIFE_S + LG::SMOKE_LIFE_SIZE_S * s.Size;
		float const reach = (LG::SMOKE_REACH + LG::SMOKE_REACH_SIZE * s.Size) * (missile ? 0.5f : 1.0f);
		for (int i = 0; i < puffs && _Puffs < LG::MAX_PUFFS; i++) {
			float const tp = tsec - LG::SMOKE_STAGGER_S * static_cast<float>(i);
			if (tp <= 0.0f || tp >= life_s) {
				continue;
			}
			float const u = tp / life_s;
			float const h1 = ShaderFX::Hash(s.Seed, 101u + static_cast<unsigned>(i));
			float const h2 = ShaderFX::Hash(s.Seed, 211u + static_cast<unsigned>(i));
			// The lead puff is blown furthest; the ones after it less, so the plume trails back to the muzzle.
			float const share = 1.0f - LG::SMOKE_TRAIN * static_cast<float>(i) / static_cast<float>(std::max(puffs, 1));
			float const along = reach * share * (0.85f + 0.3f * h2) * (1.0f - std::exp(-LG::SMOKE_DRAG * tp));
			float const side = (h1 - 0.5f) * (6.0f + LG::SMOKE_SPREAD * along) * 2.0f;
			float const drift = std::min(tp, 1.0f) * tp;
			Coord at = s.Muzzle;
			at.X += static_cast<int>(fx * along - fy * side + wind_x * LG::SMOKE_WIND * drift);
			at.Y += static_cast<int>(fy * along + fx * side + wind_y * LG::SMOKE_WIND * drift);
			at.Z += static_cast<int>(LG::SMOKE_RISE * tp * (0.8f + 0.4f * h1));
			if (!Visible(at)) {
				continue;
			}
			float px, py;
			Project(at, px, py);
			float const r1 = LG::SMOKE_R1_PX + 5.0f * s.Size;
			float const grow = 1.0f - (1.0f - u) * (1.0f - u);
			float const rad = LG::SMOKE_R0_PX + (r1 - LG::SMOKE_R0_PX) * grow;
			GpuCfxShape p;
			p.List = GPU_CFX_WORLD;
			p.Blend = GPU_CFX_ALPHA;
			p.Kind = GPU_CFX_PUFF;
			p.Seed = h1;
			p.Age = u;
			p.Time = now;
			float const grey = LG::SMOKE_GREY * (0.92f + 0.16f * h2);
			p.R = grey;
			p.G = grey;
			p.B = grey * 1.02f;
			float const thin = (1.0f - u) * std::sqrt(1.0f - u);
			p.A = LG::SMOKE_A * (0.75f + 0.25f * s.Size) * thin * std::min(1.0f, u / 0.06f) * (missile ? 0.7f : 1.0f);
			p.P[0] = rad;
			p.P[2] = 0.55f;
			p.P[3] = std::max(0.0f, 1.0f - tp / 0.18f) * 0.7f;
			GpuCfx_Box(p, px, py, rad, rad * 0.85f, Depth(at, 4.0f));
			_Puffs++;
		}
	}
}


/*
 * ---- Group C: hits on vehicles and structures, infantry kills --------------------------
 * Recorded by Explosion_Damage (combat.cpp) with the damage actually dealt; drawn as pure
 * functions of the event's age. Positions are captured at the moment of the hit.
 */
namespace LI = ShaderFxLook::Impact;

enum HitKind : uint8_t {
	HIT_METAL = 0,		// Vehicle, aircraft or structure struck.
	HIT_BLOOD = 1,		// Infantry killed.
	HIT_CYBORG = 2		// Cyborg killed: sparks instead of blood.
};

struct HitEvent
{
	Coord At;			// Hit point (on the object), or the infantryman's position.
	int Ground;			// Ground height under it (leptons).
	int Frame;
	unsigned Seed;
	uint8_t Kind;
	uint8_t Tier;
	bool Used;
	bool Wet;			// On water, which keeps no stain.
};

HitEvent _Hits[LI::EVENTS];
int _HitHead = 0;
int _HitsDrawn = 0;


int Damage_Tier(int damage)
{
	int tier = 0;
	while (tier < 3 && damage >= LI::TIER_DAMAGE[tier]) {
		tier++;
	}
	return tier;
}


/*
 * A light in front of a structure (BuildingCover::Blast_Box_Depths). The LIGHT list has a hard depth test, so the part
 * below BuildingCover::Flat_Row lies on the ground's own depth, as a light with no structure behind it does.
 */
void Covered_Box(GpuCfxShape const & s, Coord const & at, float origin_y, float cx, float cy, float rx, float ry, float z_origin)
{
	float const FLAT_BIAS = 8.0f;
	float const z_flat = std::max(z_origin, Depth(at, FLAT_BIAS));
	float const top = cy - ry;
	float const bottom = cy + ry;
	float const flat = std::clamp(BuildingCover::Flat_Row(origin_y, z_origin, z_flat), top, bottom);
	float const ly = (flat - cy) / ry;
	float const x[4] = { cx - rx, cx + rx, cx + rx, cx - rx };
	float const lx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
	if (flat > top) {
		float z_top = 0.0f, z_bot = 0.0f;
		BuildingCover::Blast_Box_Depths(origin_y, 0.5f * (top + flat), 0.5f * (flat - top), z_origin, z_top, z_bot);
		GpuCfx_Quad(s, x, { top, top, flat, flat }, lx, { -1.0f, -1.0f, ly, ly }, { z_top, z_top, z_bot, z_bot });
	}
	if (flat < bottom) {
		GpuCfx_Quad(s, x, { flat, flat, bottom, bottom }, lx, { ly, ly, 1.0f, 1.0f }, { z_flat, z_flat, z_flat, z_flat });
	}
}


void Glow_At(Coord const & at, float rad, float r, float g, float b, float a, float bias, float now, bool covered = false)
{
	float x, y;
	Project(at, x, y);
	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_SCREEN;
	s.Kind = GPU_CFX_GLOW;
	s.Time = now;
	s.R = r;
	s.G = g;
	s.B = b;
	s.A = a;
	s.P[1] = 1.4f;
	float const z = Depth(at, bias);
	if (covered) {
		Covered_Box(s, at, y, x + 0.5f, y + 0.5f, rad, rad * 0.8f, z);
	} else {
		GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.8f, z);
	}
}


/*
 * Fire glow of a burning tree: follows the tree's upright depth plane above Glow_Flat_Row so foreground
 * structures occlude it cleanly, and transitions continuously to ground depth below so bare ground in
 * front never shows a hard horizontal clip line.
 */
void Tree_Glow_At(Coord const & at, float foot_y, float ground_z, float rad, float r, float g, float b, float a, float margin, float now)
{
	float x, y;
	Project(at, x, y);
	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_SCREEN;
	s.Kind = GPU_CFX_GLOW;
	s.Time = now;
	s.R = r;
	s.G = g;
	s.B = b;
	s.A = a;
	s.P[1] = 1.4f;
	float const cx = x + 0.5f;
	float const cy = y + 0.5f;
	float const rx = rad;
	float const ry = rad * 0.8f;
	float const top = cy - ry;
	float const bottom = cy + ry;
	float const flat = std::clamp(TreeBurn::Glow_Flat_Row(foot_y, margin), top, bottom);
	float const ly = (flat - cy) / ry;
	float const xs[4] = { cx - rx, cx + rx, cx + rx, cx - rx };
	float const lxs[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
	float const tree_z = ground_z - 1.0f;
	if (flat > top) {
		float const z_top = TreeBurn::Upright_Cfx_Offset(foot_y, tree_z, top, margin);
		float const z_mid = TreeBurn::Upright_Cfx_Offset(foot_y, tree_z, flat, margin);
		GpuCfx_Quad(s, xs, { top, top, flat, flat }, lxs, { -1.0f, -1.0f, ly, ly }, { z_top, z_top, z_mid, z_mid });
	}
	if (flat < bottom) {
		float const z_flat = ground_z - 1.0f;
		GpuCfx_Quad(s, xs, { flat, flat, bottom, bottom }, lxs, { ly, ly, 1.0f, 1.0f }, { z_flat, z_flat, z_flat, z_flat });
	}
}

int Structure_Cover(Coord const & at, ObjectClass const * host = nullptr, float reach_x = 36.0f)
{
	return std::max(Vehicle3D::Cover(at), Building3D::Cover(at, host, reach_x));
}


// Ballistic spark streaks thrown from a point (closed form in game frames; stop at the ground).
void Spark_Fan(HitEvent const & h, int count, float speed, float up, float life, float age, float r, float g, float b, float a, float now, float tail_frames = 0.9f, float half_px = LI::SPARK_HALF_PX)
{
	for (int i = 0; i < count && _Tracers < LG::MAX_TRACERS; i++) {
		float const h1 = ShaderFX::Hash(h.Seed, 300u + static_cast<unsigned>(i));
		float const h2 = ShaderFX::Hash(h.Seed, 400u + static_cast<unsigned>(i));
		float const l = life * (0.6f + 0.6f * h2);
		if (age >= l) {
			continue;
		}
		float const ang = 6.2831853f * h1;
		float const sp = speed * (0.45f + 0.55f * h2);
		float const vx = std::cos(ang) * sp;
		float const vy = std::sin(ang) * sp;
		float const vz = up * (0.55f + 0.55f * h1);
		auto pos = [&](float t, Coord & c) {
			c = h.At;
			c.X += static_cast<int>(vx * t);
			c.Y += static_cast<int>(vy * t);
			c.Z += static_cast<int>(vz * t - 1.0f * t * t);
		};
		Coord head, tail;
		pos(age, head);
		pos(std::max(0.0f, age - tail_frames), tail);
		if (head.Z < h.Ground || !Visible(head)) {
			continue;
		}
		float hx, hy, tx, ty;
		Project(head, hx, hy);
		Project(tail, tx, ty);
		float const left = 1.0f - age / l;
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_SCREEN;
		s.Kind = GPU_CFX_TRACER;
		s.Time = now;
		s.R = r;
		s.G = g * (1.0f - 0.4f * (1.0f - left));
		s.B = b * (1.0f - 0.6f * (1.0f - left));
		s.A = a * left;
		s.P[1] = half_px;
		float const z = Depth(head, LI::HIT_DEPTH_BIAS);
		if (std::abs(hx - tx) + std::abs(hy - ty) < 0.5f) {
			tx = hx;
			ty = hy - 1.0f;
		}
		GpuCfx_Line(s, tx, ty, hx, hy, half_px + 2.0f, 1.0f, z, z);
		_Tracers++;
	}
}


void Draw_Hit(HitEvent & h, float now, float alpha)
{
	float const age = static_cast<float>(Frame - h.Frame) + alpha;
	if (age < 0.0f) {
		return;
	}
	float const tier = static_cast<float>(h.Tier);
	if (h.Kind == HIT_METAL) {
		if (age > LI::HOT_LIFE) {
			h.Used = false;
			return;
		}
		if (!Visible(h.At)) {
			return;
		}
		int const hit_cover = Structure_Cover(h.At, nullptr, 18.0f);
		float const hit_bias = BuildingCover::Effective_Bias(LI::HIT_DEPTH_BIAS, hit_cover, 4.0f);
		if (age < LI::FLASH_LIFE) {
			float const f = 1.0f - age / LI::FLASH_LIFE;
			Glow_At(h.At, LI::FLASH_PX + LI::FLASH_PX_PER_TIER * tier, 1.0f, 0.93f, 0.75f, LI::FLASH_A * f, hit_bias, now, hit_cover > 0);
		}
		// The struck spot glows hot and cools (a scorch that fades; nothing stays on the object).
		float const u = age / LI::HOT_LIFE;
		float const cool = (1.0f - u) * (1.0f - u);
		Glow_At(h.At, LI::HOT_PX + LI::HOT_PX_PER_TIER * tier, 1.0f, 0.42f + 0.25f * cool, 0.12f, LI::HOT_A * cool * (0.6f + 0.15f * tier), hit_bias, now, hit_cover > 0);
		return;
	}

	float const stain_life = LI::STAIN_LIFE_S * static_cast<float>(TICKS_PER_SECOND);
	if (age > std::max(stain_life, LI::BLOOD_LIFE + 10.0f)) {
		h.Used = false;
		return;
	}
	if (!Visible(h.At)) {
		return;
	}
	if (h.Kind == HIT_CYBORG) {
		if (age < LI::FLASH_LIFE) {
			Glow_At(h.At, LI::FLASH_PX, 0.65f, 0.85f, 1.0f, LI::FLASH_A * (1.0f - age / LI::FLASH_LIFE), 10.0f, now);
		}
		Spark_Fan(h, static_cast<int>(LI::CYBORG_SPARKS), 3.8f, 7.5f, 6.0f, age, 0.75f, 0.9f, 1.0f, 0.50f, now, 0.55f);
		if (age > 14.0f) {
			h.Used = false;
		}
		return;
	}

	// Blood: a short spray with the death animation's first frames, then a ground stain that fades.
	if (age < LI::BLOOD_LIFE) {
		float const u = age / LI::BLOOD_LIFE;
		Coord at = h.At;
		at.Z += 28 + static_cast<int>(10.0f * u);
		float x, y;
		Project(at, x, y);
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_SPRAY;
		s.Seed = ShaderFX::Hash(h.Seed, 77u);
		s.Time = now;
		s.R = 0.42f;
		s.G = 0.03f;
		s.B = 0.02f;
		s.A = LI::BLOOD_A * (1.0f - u);
		s.P[2] = 0.6f;
		float const rad = LI::BLOOD_SPRAY_PX * (0.45f + 0.55f * u);
		GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.75f, Depth(at, 10.0f));
	}
	float const in = std::clamp((age - 3.0f) / 6.0f, 0.0f, 1.0f);
	float const out = std::clamp((stain_life - age) / (stain_life * 0.5f), 0.0f, 1.0f);
	if (in * out > 0.0f && !h.Wet) {
		Coord g = h.At;
		g.Z = h.Ground;
		float x, y;
		Project(g, x, y);
		GpuCfxShape s;
		s.List = GPU_CFX_GROUND;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_STAIN;
		s.Seed = ShaderFX::Hash(h.Seed, 91u);
		s.Time = now;
		s.R = 0.26f;
		s.G = 0.02f;
		s.B = 0.02f;
		s.A = LI::STAIN_A * in * out;
		s.P[2] = 0.8f;
		float const rad = LI::STAIN_PX * (0.6f + 0.4f * in);
		// Tested at the ground's own depth: a cliff or building in front hides it (was untested).
		GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.5f, Ground_Depth(g, 3.0f));
	}
}


void Draw_Hits(float now, float alpha)
{
	_HitsDrawn = 0;
	for (int i = 0; i < LI::EVENTS && _HitsDrawn < LI::MAX_DRAWN; i++) {
		HitEvent & h = _Hits[i];
		if (h.Used) {
			Draw_Hit(h, now, alpha);
			_HitsDrawn++;
		}
	}
}


/*
 * ---- Group D: aircraft heat trails --------------------------------------------------------
 * Speed from the aircraft's own position, sampled once per game frame (render-side tracker).
 */
namespace LA = ShaderFxLook::Air;

struct AirTrack
{
	Coord Prev;
	Coord Curr;
	int Seen;
	Coord From;		// Where it was when last seen, however many ticks ago.
};
std::unordered_map<int, AirTrack> _Air;
int _AirFrame = -1;


bool Contains_No_Case(char const * hay, char const * needle)
{
	if (hay == nullptr || needle == nullptr) {
		return false;
	}
	size_t const n = std::strlen(needle);
	for (char const * p = hay; *p != '\0'; ++p) {
		size_t i = 0;
		while (i < n && p[i] != '\0' && std::toupper(static_cast<unsigned char>(p[i])) == std::toupper(static_cast<unsigned char>(needle[i]))) {
			++i;
		}
		if (i == n) {
			return true;
		}
	}
	return false;
}


/*
 * The aircraft aircraft.cpp Draw_Rotors gives the Orca fan blur discs (its is_orca test, kept
 * identical): not a dual-rotor type (Orca transport, transport, carryall, art named CARRY or
 * ORCATRAN), and an Orca or Orca bomber, or art named ORCA without a rotor (Orca fighter etc.).
 */
bool Is_Orca_Fan(AircraftClass const & a)
{
	AircraftTypeClass const * t = a.Class;
	if (t == nullptr) {
		return false;
	}
	char const * gname = t->Graphic_Name();
	bool const dual = (t->HeapID == AIRCRAFT_ORCATRAN || t->HeapID == AIRCRAFT_TRNSPORT || t->IsCarryall
		|| Contains_No_Case(gname, "CARRY") || Contains_No_Case(gname, "ORCATRAN"));
	return !dual && (t->HeapID == AIRCRAFT_ORCA || t->HeapID == AIRCRAFT_ORCAB || (Contains_No_Case(gname, "ORCA") && !t->IsRotorEquipped));
}


// The mouths a type's jets come out of on its stock voxel (shaderfx.h Jet, Dropship): none for a type without lift fans.
struct MouthTable
{
	float const (*At)[4] = nullptr;
	int Count = 0;
	float TrailPx = ShaderFxLook::Vapour::ORCA_PX;	// Half width of the trails its last pair leaves.
};


MouthTable Air_Mouths(AircraftClass const & a, bool as_model = false)
{
	namespace LJ = ShaderFxLook::Jet;
	namespace LV = ShaderFxLook::Vapour;
	static MouthTable const orca = { LJ::ORCA, 2, LV::ORCA_PX };
	static MouthTable const orcab = { LJ::ORCAB, 2, LV::ORCAB_PX };
	static MouthTable const orcab_2 = { LJ::ORCAB_2, 1, LV::ORCAB_PX };
	static MouthTable const orcatran = { LJ::ORCATRAN, 4, LV::ORCATRAN_PX };
	static MouthTable const carryall = { LJ::CARRYALL, 4, LV::CARRYALL_PX };
	static MouthTable const dropship = { ShaderFxLook::Dropship::NOZZLES, ShaderFxLook::Dropship::NOZZLE_COUNT, 0.0f };
	AircraftTypeClass const * t = a.Class;
	if (t == nullptr) {
		return MouthTable();
	}
	if (t->IsDropship) {
		return dropship;
	}
	char const * gname = t->Graphic_Name();
	if (Is_Orca_Fan(a)) {
		if (t->HeapID == AIRCRAFT_ORCAB || Contains_No_Case(gname, "ORCAB")) {
			char const * const look = (as_model && gname != nullptr && gname[0] != '\0') ? Vehicle3D::Look(a, gname) : nullptr;
			bool const single_duct = (look != nullptr && SpriteReplace::Equals_No_Case(look, "ORCAB_2") && Vehicle3D::Stands_In(a, look));
			return single_duct ? orcab_2 : orcab;
		}
		return orca;
	}
	// The Orca Transport and the Carryall: aircraft.cpp Draw_Rotors draws no rotor for these types.
	if (Contains_No_Case(gname, "ORCATRAN")) {
		return orcatran;
	}
	if (Contains_No_Case(gname, "TRNSPORT") || Contains_No_Case(gname, "CARRY")) {
		return carryall;
	}
	if (t->HeapID == AIRCRAFT_ORCATRAN) {
		return orcatran;
	}
	return (t->HeapID == AIRCRAFT_TRNSPORT || t->IsCarryall) ? carryall : MouthTable();
}


/*
 * How a flier's body was drawn in this frame (ShaderFX::Note_Aircraft), for what comes out of it: its jets, its engine's light and
 * the start of its trails sit in the picture of the body, not beside it, whatever it does (airjet.h).
 */
struct AirPose
{
	static constexpr int DUCTS = GpuMeshPose::VehicleParts::DUCTS_MAX;
	AirJet::Body Body;
	GpuMeshPose::Mat34 Frames[DUCTS];	// What each mouth is fixed to: the fan of a model, or the hull.
	AirJet::Mouth Mouths[DUCTS];
	int Ducts = 0;
	int Lift = 0;						// Pixels it was raised over a tall structure (airclear.h).
	bool AsModel = false;
	bool Loaded = false;				// A Carryall with a vehicle under it ...
	bool LoadAsModel = false;			// ... and that is a model.
};
std::unordered_map<int, AirPose> _AirPoses;		// By aircraft ID, of the bodies drawn since the last frame's effects.


void Pose_Mouths(AircraftClass const & a, AirPose & pose)
{
	if (pose.AsModel && a.Class != nullptr && !a.Class->IsDropship) {
		char const * const gname = a.Class->Graphic_Name();
		char const * const look = (gname != nullptr && gname[0] != '\0') ? Vehicle3D::Look(a, gname) : nullptr;
		if (look != nullptr && SpriteReplace::Equals_No_Case(look, "ORCAB_2") && Vehicle3D::Stands_In(a, look)) {
			GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(look);
			float const (* const pivots)[3] = GpuMesh_Pivots(look);
			if (parts != nullptr && pivots != nullptr && parts->DuctCount > 0) {
				pose.Ducts = std::min(parts->DuctCount, AirPose::DUCTS);
				for (int k = 0; k < pose.Ducts; k++) {
					GpuMeshPose::Duct const & duct = parts->Ducts[k];
					pose.Frames[k] = pose.Body.Hull;
					pose.Mouths[k] = AirJet::Mouth{
						pivots[duct.Node][0],
						pivots[duct.Node][1],
						pivots[duct.Node][2] - duct.Down,
						duct.Radius
					};
				}
				return;
			}
		}
	}
	MouthTable const table = Air_Mouths(a, pose.AsModel);
	pose.Ducts = std::min(table.Count, AirPose::DUCTS);
	for (int k = 0; k < pose.Ducts; k++) {
		pose.Frames[k] = pose.Body.Hull;
		pose.Mouths[k] = AirJet::Mouth{ table.At[k][0], table.At[k][1], table.At[k][2], table.At[k][3] };
	}
}


// A body standing level at a point, bob pixels lower on the screen.
AirJet::Body Level_Body(Coord const & at, DirType const & facing, float bob)
{
	AirJet::Body body;
	Coord const ahead = Move_Coord(at, facing, 1024);
	float const x = static_cast<float>(ahead.X - at.X) / 1024.0f;
	float const y = static_cast<float>(at.Y - ahead.Y) / 1024.0f;
	body.Hull.M[0] = body.Hull.M[5] = x;
	body.Hull.M[1] = -y;
	body.Hull.M[4] = y;
	Project(at, body.X, body.Y);
	body.Y += bob;
	body.ZAdjust = -static_cast<float>(Tactical::Z_Lepton_To_Pixel(at.Z));
	return body;
}


// The pose a flier was drawn in. One that was not, being out of the view, is taken to stand level at 'at'.
AirPose const & Air_Pose(AircraftClass const & a, Coord const & at)
{
	auto const found = _AirPoses.find(a.ID);
	if (found != _AirPoses.end()) {
		return found->second;
	}
	static AirPose level;
	level = AirPose();
	level.Body = Level_Body(at, a.SecondaryFacing.Current(), 0.0f);
	if (a.Class != nullptr && !a.Class->IsDropship) {
		char const * const gname = a.Class->Graphic_Name();
		char const * const look = (gname != nullptr && gname[0] != '\0') ? Vehicle3D::Look(a, gname) : nullptr;
		level.AsModel = (look != nullptr && Vehicle3D::Takes_Over(a, look));
	}
	Pose_Mouths(a, level);
	return level;
}


/*
 * One jet out of a mouth: it comes into sight at the lower edge of the ring and runs down and, by lean, aft; its depth is its own,
 * so that whatever of the machine or of its load is nearer covers it (fs_cfx.sc JET). s has its look, P[0] and P[1] with it.
 * Its shimmer goes with it, shimmer_px 0 for none.
 */
void Draw_Air_Jet(AirPose const & pose, int duct, GpuCfxShape s, float lean, Coord const & seen_at, float shimmer_rx, float shimmer_ry, float shimmer_px, unsigned shimmer_seed)
{
	namespace LJ = ShaderFxLook::Jet;
	AirJet::Jet jet = AirJet::Find(pose.Body, pose.Frames[duct], pose.Mouths[duct], lean);
	float own = 0.0f;		// From its depth among the things on the ground to its depth among the fliers.
	if (pose.Loaded) {
		if (!pose.AsModel) {
			own = (jet.Side > 0.0f) ? LJ::LOAD_NEARER : 0.0f;
			jet.Z -= own;
		} else if (jet.Side <= 0.0f) {
			// A model steps toward the viewer with its load under it (vehicle3d.cpp Stack): the far jets do not, and stay behind the load.
			jet.Z += pose.Body.Stack.Step + (pose.LoadAsModel ? LJ::LOAD_BEHIND - GpuMeshPose::STACK_UNDER : 0.0f);
		}
	}
	float const len = s.P[0];
	float const half_w = s.P[1];
	s.Age = own;
	s.P[2] = pose.Mouths[duct].R;
	s.P[3] = jet.Tilt;
	s.P[4] = jet.Half;
	float const from = -half_w * 2.0f;
	float const to = len + 2.0f;
	GpuCfx_Oriented(s, jet.X + 0.5f, jet.Y + 0.5f, jet.DirX, jet.DirY, from, to, half_w * 3.5f, jet.Z + jet.Slope * from, jet.Z + jet.Slope * to);
	float const mid = len * 0.6f;
	Shimmer_On(seen_at, jet.X + jet.DirX * mid, jet.Y + jet.DirY * mid, jet.Z + jet.Slope * mid, own, shimmer_rx, shimmer_ry, shimmer_px, shimmer_seed);
}


// 0 = no trail, 1 = GDI jet (Orca family: two side exhausts), 2 = GDI single exhaust
// (transport, carryall), 3 = Banshee.
int Air_Style(AircraftClass const & a)
{
	AircraftTypeClass const * t = a.Class;
	if (t == nullptr) {
		return 0;
	}
	char const * name = t->Name();
	if (Contains_No_Case(name, "SCRIN") || Contains_No_Case(name, "BANSHEE")) {
		return 3;
	}
	if (t->IsHTOL || t->HeapID == AIRCRAFT_ORCA || t->HeapID == AIRCRAFT_ORCAB || Contains_No_Case(name, "ORCAF") || (Contains_No_Case(name, "ORCA") && !Contains_No_Case(name, "TRAN"))) {
		return 1;
	}
	if (t->HeapID == AIRCRAFT_ORCATRAN || t->HeapID == AIRCRAFT_TRNSPORT || t->IsCarryall || Contains_No_Case(name, "ORCATRAN")) {
		return 2;
	}
	return 0;
}


// Prev is kept one game frame behind Curr: when the view skipped frames (a fast run or a busy machine), the move is spread
// over them, so the speed the trails read is per game frame either way.
void Air_Track_Step(int id, Coord const & pos)
{
	auto found = _Air.find(id);
	int const gap = (found != _Air.end()) ? Frame - found->second.Seen : 0;
	if (found == _Air.end() || gap < 1 || gap > 8) {
		_Air[id] = AirTrack{ pos, pos, Frame, pos };
		return;
	}
	AirTrack & t = found->second;
	t.From = t.Curr;
	t.Prev = Coord(pos.X - (pos.X - t.Curr.X) / gap, pos.Y - (pos.Y - t.Curr.Y) / gap, pos.Z - (pos.Z - t.Curr.Z) / gap);
	t.Curr = pos;
	t.Seen = Frame;
}


void Track_Air(void)
{
	if (Frame == _AirFrame) {
		return;
	}
	if (_AirFrame < 0 || Frame < _AirFrame || Frame - _AirFrame > 30) {
		_Air.clear();
	}
	_AirFrame = Frame;
	for (int i = 0; i < Aircraft.Count(); i++) {
		AircraftClass const * a = Aircraft[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo) {
			continue;
		}
		Air_Track_Step(a->ID, a->PositionCoord);
	}
	for (int i = 0; i < Infantry.Count(); i++) {
		InfantryClass const * a = Infantry[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo || a->Class == nullptr || !a->Class->IsJumpJet || a->HeightAGL <= 0) {
			continue;
		}
		Air_Track_Step(a->ID, a->PositionCoord);
	}
	for (auto it = _Air.begin(); it != _Air.end(); ) {
		if (it->second.Seen != Frame) {
			it = _Air.erase(it);
		} else {
			++it;
		}
	}
}


/*
 * Jumpjet infantry in flight (JumpjetTrail): the GDI aircraft's jet, hot spot and contrail at a soldier's scale, from
 * the pack behind the body. Nothing for a soldier on the ground, hidden, or under shroud and fog.
 */
bool _JumpjetTrailsOn = true;		// Bench only.


void Draw_Jumpjets(float now)
{
	if (!_JumpjetTrailsOn) {
		return;
	}
	namespace LJT = ShaderFxLook::JumpjetTrail;
	namespace LJ = ShaderFxLook::Jet;
	int trails = 0;
	for (int i = 0; i < Infantry.Count() && trails < LJT::MAX_TRAILS; i++) {
		InfantryClass const * a = Infantry[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo || a->Class == nullptr || !a->Class->IsJumpJet || a->HeightAGL <= 0 || a->Strength <= 0) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<InfantryClass *>(a)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		Coord const at = Draw_Position(a);
		if (!Visible(at)) {
			continue;
		}
		float bob = 0.0f;
		{
			InfantryClass * body_obj = const_cast<InfantryClass *>(a);
			if (body_obj->Locomotion) {
				bob = static_cast<float>(body_obj->Locomotion->Draw_Point().Y);
			}
		}
		float speed = 0.0f;
		float climb = 0.0f;
		auto found = _Air.find(a->ID);
		if (found != _Air.end()) {
			Coord d = found->second.Curr - found->second.Prev;
			climb = std::abs(static_cast<float>(d.Z));
			d.Z = 0;
			speed = static_cast<float>(d.Length());
		}
		float const k = std::clamp(speed / LJT::FULL_SPEED, 0.0f, 1.0f);
		DirType const body = a->PrimaryFacing.Current();
		DirType const aft(static_cast<Dir256>((static_cast<int>(body.As_Dir256()) + 128) & 0xFF));
		Infantry3D::PackShown worn;
		bool const modelled = Infantry3D::Pack_Shown(*a, worn);
		Coord const pack = Move_Coord(at, aft, static_cast<int>(LJT::PACK_BACK_LEPTONS));
		float ex, ey, tx, ty;
		Project(pack, ex, ey);
		Project(Move_Coord(pack, aft, 256), tx, ty);
		ey += bob - LJT::PACK_LIFT_PX;
		ty += bob - LJT::PACK_LIFT_PX;
		float dx = tx - ex;
		float dy = ty - ey;
		float const dl = std::sqrt(dx * dx + dy * dy);
		if (dl < 0.5f) {
			continue;
		}
		dx /= dl;
		dy /= dl;
		trails++;

		// Thrust under the pack: down while hovering, leaning aft with speed (the Orca jet, smaller).
		float const kc = std::clamp(climb / LJ::CLIMB_FULL, 0.0f, 1.0f);
		float const jlen = (LJ::LEN_HOVER_PX + LJ::LEN_SPEED_PX * k + LJ::LEN_CLIMB_PX * kc) * LJT::JET_SCALE;
		float const jhalf = LJ::HALF_W_PX * LJT::JET_SCALE;
		float jx = dx * LJ::AFT_TILT * k;
		float jy = 1.0f + dy * LJ::AFT_TILT * k;
		float const jl = std::sqrt(jx * jx + jy * jy);
		jx /= std::max(jl, 0.001f);
		jy /= std::max(jl, 0.001f);
		// The pack hangs behind the soldier: his picture covers it, its jet and its light when he faces the viewer.
		AirJet::Body const stands = Level_Body(at, body, bob);
		float const pack_at[3] = { -LJT::PACK_BACK_LEPTONS * LEPTONS_TO_PX * stands.Hull.M[0], -LJT::PACK_BACK_LEPTONS * LEPTONS_TO_PX * stands.Hull.M[4],
			LJT::PACK_LIFT_PX / GpuMeshPose::SIN_60 };
		float pack_z = AirJet::Offset(stands, pack_at) - LJT::PACK_NEARER;
		float const fall = jy * 4.0f / 3.0f;		// The depth offset of an upright line down the screen, for each pixel.
		GpuCfxShape j;
		j.List = GPU_CFX_LIGHT;
		j.Blend = GPU_CFX_SCREEN;
		j.Kind = GPU_CFX_JET;
		j.Seed = ShaderFX::Hash(static_cast<unsigned>(a->ID), 170u);
		j.Time = now;
		j.R = LJ::R;
		j.G = LJ::G;
		j.B = LJ::B;
		j.A = std::min(1.0f, LJ::A_HOVER + LJ::A_SPEED * k + LJ::A_CLIMB * kc);
		j.P[0] = jlen;
		j.P[1] = jhalf;
		j.P[2] = 1.0f;
		j.P[4] = -1.0f;		// No ring round it.
		AirPose pose;
		if (modelled) {
			pose.AsModel = true;
			pose.Body.Hull = stands.Hull;
			pose.Body.X = worn.DrawX;
			pose.Body.Y = worn.DrawY;
			pose.Body.ZAdjust = worn.ZAdjust;
			pose.Ducts = 2;
			for (int n = 0; n < pose.Ducts; n++) {
				pose.Frames[n] = worn.Frame;
				pose.Mouths[n] = AirJet::Mouth{ worn.Nozzles.At[n][0], worn.Nozzles.At[n][1], worn.Nozzles.At[n][2], worn.Nozzles.Radius[n] };
				j.Seed = ShaderFX::Hash(static_cast<unsigned>(a->ID), 170u + static_cast<unsigned>(n) * 3u);
				Draw_Air_Jet(pose, n, j, LJT::NOZZLE_TILT * k, at, 0.0f, 0.0f, 0.0f, 0u);
			}
		} else {
			GpuCfx_Oriented(j, ex + 0.5f, ey + 0.5f, jx, jy, -jhalf * 2.0f, jlen + 2.0f, jhalf * 3.5f,
					pack_z - fall * jhalf * 2.0f, pack_z + fall * (jlen + 2.0f));
		}

		// Contrail and hot spot, as the GDI aircraft's (Draw_Aircraft); a wounded soldier trails none. The two nozzles of a model share them.
		float const len = LJT::TRAIL_MIN_PX + (LJT::TRAIL_PX - LJT::TRAIL_MIN_PX) * k;
		float const share = modelled ? LJT::NOZZLE_SHARE : 1.0f;
		float const strength = LJT::A * (0.45f + 0.55f * k) * share;
		for (int n = 0; n < (modelled ? pose.Ducts : 1); n++) {
			Coord from = pack;
			if (modelled) {
				float mouth[3];
				pose.Frames[n].Transform_Point(pose.Mouths[n].X, pose.Mouths[n].Y, pose.Mouths[n].Z, mouth[0], mouth[1], mouth[2]);
				from = Coord(at.X + static_cast<int>(mouth[0] / LEPTONS_TO_PX), at.Y - static_cast<int>(mouth[1] / LEPTONS_TO_PX), at.Z);
				AirJet::Jet const jet = AirJet::Find(pose.Body, pose.Frames[n], pose.Mouths[n], LJT::NOZZLE_TILT * k);
				ex = jet.X;
				ey = jet.Y;
				pack_z = jet.Z - LJT::PACK_NEARER;
			}
			GpuCfxShape s;
			s.List = GPU_CFX_LIGHT;
			s.Blend = GPU_CFX_SCREEN;
			s.Kind = GPU_CFX_HEAT;
			s.Seed = ShaderFX::Hash(static_cast<unsigned>(a->ID), 171u + static_cast<unsigned>(n) * 3u);
			s.Time = now;
			s.R = LA::GDI_R;
			s.G = LA::GDI_G;
			s.B = LA::GDI_B;
			s.A = strength;
			s.P[1] = LJT::TRAIL_W_PX * share;
			s.P[3] = pack_z - Ground_Depth_Row(from, LA::DEPTH_MARGIN, ey);
			s.P[4] = GPU_CFX_FLIER;
			if (Rule == nullptr || a->Get_Health_Ratio() > Rule->ConditionYellow) {
				GpuCfx_Line(s, ex + dx * len, ey + dy * len, ex, ey, s.P[1] * 2.5f, 1.0f,
						Ground_Depth_Row(from, LA::DEPTH_MARGIN, ey + dy * len), Ground_Depth_Row(from, LA::DEPTH_MARGIN, ey));
			}
			GpuCfxShape g = s;
			g.Kind = GPU_CFX_GLOW;
			g.A = strength * 1.3f;
			g.P[1] = 1.4f;
			GpuCfx_Box(g, ex + 0.5f, ey + 0.5f, LJT::GLOW_PX * share, LJT::GLOW_PX * 0.8f * share, Ground_Depth_Row(from, LA::DEPTH_MARGIN, ey + 0.5f));
		}
	}
}


/*
 * Contrails: each exhaust of a healthy aircraft under way leaves a line of points in the world, drawn as one ribbon that
 * widens, drifts downwind and thins out where it was laid, also after the aircraft has turned, landed or been shot down.
 */
namespace LV = ShaderFxLook::Vapour;

struct VapourPoint
{
	Coord At;
	float Born;		// Simulation tick.
	float Dist;		// Pixels along the trail, for the shader's noise.
	float K;		// Strength 0..1.
	float Clear;	// Depth toward the viewer (Vapour::CLEAR_K).
	float Lift;		// Pixels the body was drawn above its flight height (airclear.h).
	float Own;		// From its depth over the ground to the one the body has there (Vapour_Points).
	bool Start;		// Not joined to the point before it.
	float Off[3] = { 0.0f, 0.0f, 0.0f };	// Leptons it was pushed by aircraft flying through ...
	float Vel[3] = { 0.0f, 0.0f, 0.0f };	// ... is still moving a tick ...
	float Step[3] = { 0.0f, 0.0f, 0.0f };	// ... and moved in each of the ticks just passed.
	float Stir = 0.0f;						// 0..1, how torn it is.
};

struct VapourTrail
{
	std::vector<VapourPoint> Points;
	int Laid = -1;		// The tick being laid, -1 when the aircraft has stopped.
	Coord Head;			// The exhaust where the body is drawn this frame ...
	float HeadLift = 0.0f;	// ... and the body's lift ...
	float HeadOwn = 0.0f;	// ... and its depth there (VapourPoint Own).
	bool HasHead = false;
	bool Banshee = false;
	float HalfPx = 2.0f;	// Half width at the exhaust.
};
std::unordered_map<int, VapourTrail> _Vapour;		// By aircraft ID x 2 + side (0 port, 1 starboard).
int _VapourFrame = -1;
float _VapourCrowd = 1.0f;		// Share of the strength left to each trail when there are many.
bool _ContrailsOn = true;		// Bench only.


// The engines in the rear of a type without lift fans, each with its own light: the Banshee's one, or the two of its 3D model, and the Firehawk's two.
MouthTable Air_Exhausts(AircraftClass const & a, bool banshee, bool as_model)
{
	static MouthTable const engine = { &ShaderFxLook::Air::ENGINE, 1, LV::BANSHEE_PX };
	static MouthTable const slots = { ShaderFxLook::Air::SLOTS, 2, LV::BANSHEE_PX };
	static MouthTable const pair = { ShaderFxLook::Air::EXHAUSTS, 2, LV::ORCA_PX };
	if (banshee) {
		return as_model ? slots : engine;
	}
	return (a.Class != nullptr && a.Class->IsHTOL && Air_Mouths(a).Count == 0) ? pair : MouthTable();
}


/*
 * The port and starboard points a flier sheds its vapour from with its centre at 'at': behind the last mouths on each side of the
 * body as it is drawn (one in its middle serves both), or its two exhausts. own: from a point's depth over the ground (Depth) to the
 * one that body has there (AirJet::Offset).
 */
void Vapour_Points(AircraftClass const & a, AirPose const & pose, bool banshee, Coord const & at, Coord (&points)[2], float (&own)[2])
{
	MouthTable const exhausts = Air_Exhausts(a, banshee, pose.AsModel);
	float const (* const edges)[4] = banshee ? LV::BANSHEE : (exhausts.Count == 2) ? exhausts.At : ShaderFxLook::Jet::ORCA;
	GpuMeshPose::Mat34 const & hull = pose.Body.Hull;
	float start[2][3];
	for (int e = 0; e < 2; e++) {
		float const (&edge)[4] = edges[e];
		AirJet::Behind(pose.Body, hull, AirJet::Mouth{ edge[0], edge[1], edge[2], edge[3] }, start[e]);
	}
	AirJet::Trail_Starts(pose.Body, banshee ? 0 : pose.Ducts, pose.Frames, pose.Mouths, start);
	for (int e = 0; e < 2; e++) {
		points[e].X = at.X + static_cast<int>(start[e][0] / LEPTONS_TO_PX);
		points[e].Y = at.Y - static_cast<int>(start[e][1] / LEPTONS_TO_PX);
		points[e].Z = at.Z + static_cast<int>(start[e][2] / LEPTONS_TO_PX);
		own[e] = start[e][2] * GpuMeshPose::SIN_60 / -3.0f;
	}
}


// Moves the vapour that aircraft and jumpjet infantry have flown through since the last tick seen.
void Stir_Vapour(int ticks)
{
	struct Mover { int Id; Coord From, To; float Force; };
	static std::vector<Mover> movers;
	movers.clear();
	auto const add = [](TechnoClass const * t) {
		auto const track = _Air.find(t->ID);
		if (track == _Air.end() || track->second.From == track->second.Curr) {
			return;
		}
		// One the player cannot see must not show in the vapour.
		if ((MainWindow && !Debug_Map && const_cast<TechnoClass *>(t)->Visual_Character() == VISUAL_HIDDEN) || !Visible(track->second.Curr)) {
			return;
		}
		float const dx = static_cast<float>(track->second.Curr.X - track->second.Prev.X);
		float const dy = static_cast<float>(track->second.Curr.Y - track->second.Prev.Y);
		float const dz = static_cast<float>(track->second.Curr.Z - track->second.Prev.Z);
		float const force = std::min(std::sqrt(dx * dx + dy * dy + dz * dz) / Contrail::SPEED_FULL, 1.0f);
		movers.push_back(Mover{ t->ID, track->second.From, track->second.Curr, force });
	};
	for (int i = 0; i < Aircraft.Count(); i++) {
		if (Aircraft[i] != nullptr && Aircraft[i]->IsActive && !Aircraft[i]->IsInLimbo && Aircraft[i]->HeightAGL > 0) {
			add(Aircraft[i]);
		}
	}
	for (int i = 0; i < Infantry.Count(); i++) {
		InfantryClass const * a = Infantry[i];
		if (a != nullptr && a->IsActive && !a->IsInLimbo && a->Class != nullptr && a->Class->IsJumpJet && a->HeightAGL > 0) {
			add(a);
		}
	}
	float const kept = std::pow(Contrail::STIR_DRAG, static_cast<float>(ticks));
	float const moved = (1.0f - kept) / (1.0f - Contrail::STIR_DRAG);
	int const reach = static_cast<int>(Contrail::STIR_REACH);
	for (auto & kv : _Vapour) {
		std::vector<VapourPoint> & points = kv.second.Points;
		Coord lo = points.front().At;
		Coord hi = lo;
		for (VapourPoint & p : points) {
			for (int n = 0; n < 3; n++) {
				p.Step[n] = p.Vel[n] * moved / static_cast<float>(ticks);
				p.Off[n] += p.Vel[n] * moved;
				p.Vel[n] *= kept;
			}
			lo.X = std::min(lo.X, p.At.X);
			lo.Y = std::min(lo.Y, p.At.Y);
			hi.X = std::max(hi.X, p.At.X);
			hi.Y = std::max(hi.Y, p.At.Y);
		}
		for (Mover const & m : movers) {
			if (std::max(m.From.X, m.To.X) < lo.X - reach || std::min(m.From.X, m.To.X) > hi.X + reach
					|| std::max(m.From.Y, m.To.Y) < lo.Y - reach || std::min(m.From.Y, m.To.Y) > hi.Y + reach) {
				continue;
			}
			// An aircraft does not stir what it has only just laid itself.
			float const oldest = static_cast<float>(Frame) - ((m.Id == kv.first / 2) ? LV::OWN_STIR_TICKS : 2.0f);
			float const left = static_cast<float>(std::min(m.From.X, m.To.X) - reach);
			float const right = static_cast<float>(std::max(m.From.X, m.To.X) + reach);
			float const top = static_cast<float>(std::min(m.From.Y, m.To.Y) - reach);
			float const bottom = static_cast<float>(std::max(m.From.Y, m.To.Y) + reach);
			for (VapourPoint & p : points) {
				if (p.Born > oldest) {
					break;
				}
				float const x = static_cast<float>(p.At.X) + p.Off[0];
				float const y = static_cast<float>(p.At.Y) + p.Off[1];
				if (x < left || x > right || y < top || y > bottom) {
					continue;
				}
				Contrail::Push push = Contrail::Stir(static_cast<float>(m.From.X), static_cast<float>(m.From.Y), static_cast<float>(m.From.Z),
						static_cast<float>(m.To.X), static_cast<float>(m.To.Y), static_cast<float>(m.To.Z),
						x, y, static_cast<float>(p.At.Z) + p.Off[2]);
				if (push.Stir <= 0.0f) {
					continue;
				}
				push.X *= m.Force;
				push.Y *= m.Force;
				push.Z *= m.Force;
				push.Stir *= m.Force;
				// The strongest push counts, so a slow aircraft does not sweep the vapour along with it for ever.
				float const scale = std::max(push.Stir - p.Stir, 0.15f * push.Stir);
				float const swirl = (ShaderFX::Hash(static_cast<unsigned>(kv.first), static_cast<unsigned>(p.Born)) - 0.5f) * Contrail::STIR_PUSH;
				p.Vel[0] += (push.X - push.Y / Contrail::STIR_PUSH * swirl) * scale;
				p.Vel[1] += (push.Y + push.X / Contrail::STIR_PUSH * swirl) * scale;
				p.Vel[2] += (push.Z + swirl * 0.6f * push.Stir) * scale;
				p.Stir = std::max(p.Stir, push.Stir);
			}
		}
	}
}


float Vapour_Clear(Coord const & at, float lift)
{
	float const up = static_cast<float>(Tactical::Z_Lepton_To_Pixel(std::max(static_cast<int>(at.Z - Map.Get_Height_GL(at)), 0)));
	return std::min(2.0f + LV::CLEAR_K * (up + lift), LV::CLEAR_MAX);
}


// Strength of the contrail an aircraft lays this tick, 0 for none.
float Vapour_Strength(AircraftClass const & a, AirTrack const & track)
{
	if (a.HeightAGL <= 0 || a.Strength <= 0) {
		return 0.0f;
	}
	// A damaged aircraft trails smoke instead (combatfx.cpp Fx_Damage_Emitters).
	if (Rule != nullptr && a.Get_Health_Ratio() <= Rule->ConditionYellow) {
		return 0.0f;
	}
	if (MainWindow && !Debug_Map && const_cast<AircraftClass &>(a).Visual_Character() == VISUAL_HIDDEN) {
		return 0.0f;
	}
	float const dx = static_cast<float>(track.Curr.X - track.Prev.X);
	float const dy = static_cast<float>(track.Curr.Y - track.Prev.Y);
	return Contrail::Speed_Strength(std::sqrt(dx * dx + dy * dy));
}


void Lay_Vapour(VapourTrail & t, Coord const & at, float k, float lift, float own)
{
	bool const start = t.Laid < 0 || t.Points.empty();
	t.Laid = Frame;
	VapourPoint p{ at, static_cast<float>(Frame), 0.0f, start ? 0.0f : k, Vapour_Clear(at, lift), lift, own, start };
	if (!start) {
		VapourPoint const & last = t.Points.back();
		float const dx = static_cast<float>(at.X - last.At.X);
		float const dy = static_cast<float>(at.Y - last.At.Y);
		float const dz = static_cast<float>(at.Z - last.At.Z);
		float px = 0.0f;
		float py = 0.0f;
		if (!last.Start && t.Points.size() > 1) {
			Coord const & before = t.Points[t.Points.size() - 2].At;
			px = static_cast<float>(last.At.X - before.X);
			py = static_cast<float>(last.At.Y - before.Y);
		}
		if (!Contrail::Needs_Point(dx, dy, dz, px, py)) {
			return;
		}
		p.Dist = last.Dist + std::sqrt(dx * dx + dy * dy + dz * dz) * LEPTONS_TO_PX;
	}
	t.Points.push_back(p);
}


// Every frame: where the exhausts of the aircraft laying vapour are drawn. Once a tick: new points, and the old ones dropped.
void Track_Vapour(void)
{
	bool const tick = Frame != _VapourFrame;
	int const ticks = std::clamp(static_cast<int>(Frame) - _VapourFrame, 1, 30);
	if (tick && (_VapourFrame < 0 || Frame < _VapourFrame || Frame - _VapourFrame > 30)) {
		_Vapour.clear();
	}
	_VapourFrame = Frame;
	for (auto & kv : _Vapour) {
		kv.second.HasHead = false;
	}
	for (int i = 0; i < Aircraft.Count() && _ContrailsOn; i++) {
		AircraftClass const * a = Aircraft[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo) {
			continue;
		}
		int const style = Is_Orca_Fan(*a) ? 1 : Air_Style(*a);
		auto const track = _Air.find(a->ID);
		if (style == 0 || track == _Air.end()) {
			continue;
		}
		auto const drawn = _AirPoses.find(a->ID);
		bool const laying = tick && Vapour_Strength(*a, track->second) > 0.0f;
		float const lift = (drawn != _AirPoses.end()) ? static_cast<float>(drawn->second.Lift) : (laying ? static_cast<float>(a->Clear_Lift()) : 0.0f);
		AirPose const & pose = Air_Pose(*a, a->PositionCoord);
		bool const banshee = (style == 3);
		Coord points[2];
		float own[2];
		float const k = laying ? Vapour_Strength(*a, track->second) : 0.0f;
		if (k > 0.0f) {
			Vapour_Points(*a, pose, banshee, a->PositionCoord + RenderInterp::Aside_Of(a), points, own);
			for (int e = 0; e < 2; e++) {
				int const key = a->ID * 2 + e;
				auto found = _Vapour.find(key);
				if (found == _Vapour.end()) {
					if (static_cast<int>(_Vapour.size()) >= LV::MAX_TRAILS) {
						break;
					}
					found = _Vapour.emplace(key, VapourTrail()).first;
					found->second.Banshee = banshee;
					found->second.HalfPx = banshee ? LV::BANSHEE_PX : Air_Mouths(*a, pose.AsModel).TrailPx;
				}
				Lay_Vapour(found->second, points[e], k, lift, own[e]);
			}
		}
		Vapour_Points(*a, pose, banshee, Draw_Position(a), points, own);
		for (int e = 0; e < 2; e++) {
			auto const found = _Vapour.find(a->ID * 2 + e);
			if (found != _Vapour.end() && found->second.Laid == Frame) {
				found->second.Head = points[e];
				found->second.HeadLift = lift;
				found->second.HeadOwn = own[e];
				found->second.HasHead = true;
			}
		}
	}
	if (!tick) {
		return;
	}
	for (auto it = _Vapour.begin(); it != _Vapour.end(); ) {
		VapourTrail & t = it->second;
		if (t.Laid >= 0 && t.Laid != Frame) {
			// The aircraft stopped laying: the open end tapers off, and a later run starts a piece of its own.
			t.Points.back().K = 0.0f;
			t.Laid = -1;
		}
		size_t gone = 0;
		while (gone + 1 < t.Points.size() && static_cast<float>(Frame) - t.Points[gone + 1].Born >= Contrail::LIFE_TICKS) {
			gone++;
		}
		t.Points.erase(t.Points.begin(), t.Points.begin() + static_cast<std::ptrdiff_t>(gone));
		if (static_cast<float>(Frame) - t.Points.back().Born >= Contrail::LIFE_TICKS) {
			it = _Vapour.erase(it);
		} else {
			++it;
		}
	}
	Stir_Vapour(ticks);
	float const over = std::max(static_cast<float>(_Vapour.size()) - LV::CROWD_FREE, 0.0f);
	float const crowd = 1.0f / std::sqrt(1.0f + over / LV::CROWD_HALF);
	_VapourCrowd += (crowd - _VapourCrowd) * std::min(0.06f * static_cast<float>(ticks), 1.0f);		// Eased, so that a trail ending does not show in the others.
}


void Draw_Contrails(void)
{
	Track_Vapour();
	if (_Vapour.empty()) {
		return;
	}
	struct Node {
		float X, Y, Z;
		float U;		// Share of the life gone.
		float Dist;
		float K;
		float Own;		// Added to Z for the depth among the fliers.
		float W;		// Half width, pixels.
		float Stir;
		float Loose;	// Share drawn as puffs (Contrail::Loose).
		bool Start;
	};
	static std::vector<Node> nodes;
	static std::vector<VapourPoint> points;
	float const shown = static_cast<float>(static_cast<double>(Frame) - RenderInterp::Behind());		// The tick the bodies are drawn at (RenderInterp::Lerp).
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	auto const dim = [night](float share) { return 1.0f + (share - 1.0f) * night; };
	float const pad = (Contrail::SPREAD_PX + Contrail::STIR_SPREAD_PX) * 2.0f;
	float const right = static_cast<float>(TacticalRect.Width) + pad;
	float const bottom = static_cast<float>(TacticalRect.Height) + pad;
	float const late = static_cast<float>(Frame) - shown;
	float const strength = LV::A * dim(LV::NIGHT_A) * _VapourCrowd;
	int pieces = 0;

	for (auto const & kv : _Vapour) {
		VapourTrail const & t = kv.second;
		points.clear();
		for (VapourPoint const & p : t.Points) {
			// The newest points can be ahead of the body, which is drawn some ticks behind the simulation.
			if (p.Born <= shown) {
				points.push_back(p);
			}
		}
		if (points.empty()) {
			continue;
		}
		if (t.HasHead) {
			VapourPoint head = points.back();
			float const dx = static_cast<float>(t.Head.X - head.At.X);
			float const dy = static_cast<float>(t.Head.Y - head.At.Y);
			head = VapourPoint{ t.Head, shown, head.Dist + std::sqrt(dx * dx + dy * dy) * LEPTONS_TO_PX, 0.0f, head.Clear, t.HeadLift, t.HeadOwn, false };
			points.push_back(head);
		}

		size_t const count = points.size();
		float const mirror = (kv.first & 1) != 0 ? 1.0f : -1.0f;
		float const phase = ShaderFX::Hash(static_cast<unsigned>(kv.first / 2), 191u) * 6.2831853f;	// One for the pair, so that it swings together.
		nodes.clear();
		for (size_t i = 0; i < count; i++) {
			VapourPoint const & p = points[i];
			float const age = std::max(shown - p.Born, 0.0f);
			Node n;
			n.U = std::min(age / Contrail::LIFE_TICKS, 1.0f);
			n.Dist = p.Dist;
			n.Stir = p.Stir;
			n.Start = p.Start;
			// Across the way flown, for the meander.
			Coord const & from = points[(i > 0 && !p.Start) ? i - 1 : i].At;
			Coord const & to = points[(i + 1 < count && !points[i + 1].Start) ? i + 1 : i].At;
			float const wx = static_cast<float>(to.X - from.X);
			float const wy = static_cast<float>(to.Y - from.Y);
			float const way = std::max(std::sqrt(wx * wx + wy * wy), 1.0f);
			float side = 0.0f;
			float up = 0.0f;
			Contrail::Wander(p.Dist, age, phase, mirror, side, up);
			Coord at = p.At;
			at.X += static_cast<int>(east * LV::WIND_LEPTONS * n.U - wy / way * side + p.Off[0] - p.Step[0] * late);
			at.Y += static_cast<int>(-north * LV::WIND_LEPTONS * n.U + wx / way * side + p.Off[1] - p.Step[1] * late);
			at.Z += static_cast<int>(up + p.Off[2] - p.Step[2] * late);
			Project(at, n.X, n.Y);
			n.Y -= p.Lift;
			n.K = Visible(at) ? p.K * Contrail::Fade(age) * (1.0f - 0.45f * p.Stir) : 0.0f;
			n.Z = Depth(at, p.Clear) - p.Lift;
			n.Own = p.Own + p.Clear;
			// Denser and thinner knots along the line, more so as it ages.
			float const lumps = 1.0f + 0.28f * std::min(n.U * 2.5f, 1.0f) * std::sin(p.Dist * 0.071f + phase * 4.0f + mirror);
			n.W = Contrail::Half_Width(age, t.HalfPx, p.Stir) * lumps;
			n.Loose = Contrail::Loose(age, p.Stir);
			nodes.push_back(n);
		}
		// The line cannot fold back on itself: puffs take over at a sharp bend.
		for (size_t i = 1; i + 1 < count; i++) {
			if (nodes[i].Start || nodes[i + 1].Start) {
				continue;
			}
			float const ax = nodes[i].X - nodes[i - 1].X;
			float const ay = nodes[i].Y - nodes[i - 1].Y;
			float const bx = nodes[i + 1].X - nodes[i].X;
			float const by = nodes[i + 1].Y - nodes[i].Y;
			float const both = std::sqrt((ax * ax + ay * ay) * (bx * bx + by * by));
			if (ax * bx + ay * by < 0.55f * both) {
				nodes[i - 1].Loose = nodes[i].Loose = nodes[i + 1].Loose = 1.0f;
			}
		}

		float const seed = ShaderFX::Hash(static_cast<unsigned>(kv.first), 190u);
		float const red = (t.Banshee ? LV::BANSHEE_R : LV::R) * dim(LV::NIGHT_R);
		float const green = (t.Banshee ? LV::BANSHEE_G : LV::G) * dim(LV::NIGHT_G);
		float const blue = (t.Banshee ? LV::BANSHEE_B : LV::B) * dim(LV::NIGHT_B);
		// A corner of the ribbon at a point, square to the way through it, so the pieces that meet there share an edge.
		auto const corner = [&](size_t at, float hand) {
			size_t const from = (at > 0 && !nodes[at].Start) ? at - 1 : at;
			size_t const to = (at + 1 < count && !nodes[at + 1].Start) ? at + 1 : at;
			Node const & n = nodes[at];
			float const tx = nodes[to].X - nodes[from].X;
			float const ty = nodes[to].Y - nodes[from].Y;
			float const len = std::sqrt(tx * tx + ty * ty);
			float const w = n.W * 1.6f * hand;		// The frayed edge reaches past the half width.
			float const ox = (len > 0.01f) ? -ty / len * w : 0.0f;
			float const oy = (len > 0.01f) ? tx / len * w : w;
			return GpuCfxCorner{ n.X + ox + 0.5f, n.Y + oy + 0.5f, n.Z + oy,	// The depth of the trail's own row.
				{ w, n.Dist, n.W, n.K * (1.0f - n.Loose) }, { seed, n.U, n.Stir }, { 0.0f, n.Own, GPU_CFX_FLIER },
				{ red, green, blue, strength } };
		};
		for (size_t i = 0; i + 1 < count && pieces < LV::MAX_PIECES && GpuCfx_Can_Record(1); i++) {
			Node const & a = nodes[i];
			Node const & b = nodes[i + 1];
			if (b.Start || (a.K * (1.0f - a.Loose) <= 0.003f && b.K * (1.0f - b.Loose) <= 0.003f)) {
				continue;
			}
			if (std::max(a.X, b.X) < -pad || std::max(a.Y, b.Y) < -pad || std::min(a.X, b.X) > right || std::min(a.Y, b.Y) > bottom) {
				continue;
			}
			GpuCfxCorner const corners[4] = { corner(i, -1.0f), corner(i, 1.0f), corner(i + 1, 1.0f), corner(i + 1, -1.0f) };
			float const turn = (corners[1].X - corners[0].X) * (corners[2].X - corners[3].X) + (corners[1].Y - corners[0].Y) * (corners[2].Y - corners[3].Y);
			if (turn <= 0.0f) {
				continue;
			}
			GpuCfx_Corners(GPU_CFX_WORLD, GPU_CFX_ALPHA, GPU_CFX_CONTRAIL, corners);
			pieces++;
		}
		for (size_t i = 0; i < count && pieces < LV::MAX_PIECES && GpuCfx_Can_Record(1); i++) {
			Node const & n = nodes[i];
			float const k = n.K * n.Loose * LV::PUFF_A;
			if (k <= 0.003f) {
				continue;
			}
			unsigned const id = static_cast<unsigned>(points[i].Born) * 2u + static_cast<unsigned>(kv.first) * 977u;
			float const h0 = ShaderFX::Hash(id, 192u);
			float const h1 = ShaderFX::Hash(id, 193u);
			float const h2 = ShaderFX::Hash(id, 194u);
			float const far_px = LV::PUFF_DRIFT_PX * (n.U + 0.35f * n.Stir) * n.Loose;
			float const x = n.X + (h0 - 0.5f) * 2.0f * far_px;
			float const y = n.Y + (h1 - 0.5f) * 1.4f * far_px;
			float const rad = n.W * LV::PUFF_R * (0.75f + 0.5f * h2);
			if (x < -rad || y < -rad || x > right + rad || y > bottom + rad) {
				continue;
			}
			float const z = n.Z + (y - n.Y);
			auto const at = [&](float lx, float ly) {
				return GpuCfxCorner{ x + lx * rad, y + ly * rad, z + ly * rad, { lx, ly, n.W, k }, { h2, n.U, n.Stir }, { 1.0f, n.Own, GPU_CFX_FLIER },
					{ red, green, blue, strength } };
			};
			GpuCfxCorner const corners[4] = { at(-1.0f, -1.0f), at(1.0f, -1.0f), at(1.0f, 1.0f), at(-1.0f, 1.0f) };
			GpuCfx_Corners(GPU_CFX_WORLD, GPU_CFX_ALPHA, GPU_CFX_CONTRAIL, corners);
			pieces++;
		}
	}
}


void Draw_Aircraft(float now)
{
	int trails = 0;
	for (int i = 0; i < Aircraft.Count() && trails < LA::MAX_TRAILS; i++) {
		AircraftClass const * a = Aircraft[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo || (a->HeightAGL <= 0 && !(a->Class != nullptr && a->Class->IsHTOL && const_cast<AircraftClass *>(a)->Locomotion && const_cast<AircraftClass *>(a)->Locomotion->Get_Status() == 0))) {
			continue;
		}
		int const style = Is_Orca_Fan(*a) ? 1 : Air_Style(*a);	// Every Orca-fan type gets its jets.
		if (style == 0) {
			continue;
		}
		// Exactly what the draw shows: nothing for a hidden (cloaked) aircraft or under shroud and fog.
		if (MainWindow && !Debug_Map && const_cast<AircraftClass *>(a)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		Coord const at = Draw_Position(a);
		if (!Visible(at)) {
			continue;
		}
		AirPose const & pose = Air_Pose(*a, at);
		float speed = 0.0f;
		float climb = 0.0f;
		auto found = _Air.find(a->ID);
		if (found != _Air.end()) {
			Coord d = found->second.Curr - found->second.Prev;
			climb = std::abs(static_cast<float>(d.Z));
			d.Z = 0;
			speed = static_cast<float>(d.Length());
		}
		float const k = std::clamp(speed / LA::FULL_SPEED, 0.0f, 1.0f);
		bool const banshee = (style == 3);
		float const low = 1.0f - static_cast<float>(a->HeightAGL) / static_cast<float>(4 * LEVEL_LEPTON_H);
		if (!banshee && low > 0.0f && a->HeightAGL > 0 && WaterDisp::On() && Map.In_Radar(at.As_Cell()) && GpuTerrain_Cell_Is_Water(Map[at.As_Cell()])) {
			WaterDisp::Press(0x40000000u | static_cast<uint32_t>(a->ID), static_cast<float>(at.X) / CELL_LEPTON_W, static_cast<float>(at.Y) / CELL_LEPTON_H,
				0.75f, 0.7f * low * (1.0f - 0.6f * k));
		}

		/*
		 * Orca family: the shader jets replace the fan blur discs (aircraft.cpp Draw_Rotors asks
		 * Replaces_Orca_Fans). The Orca Transport and the Carryall get the same jet at each of
		 * their four lift ducts. One thrust plume out of the underside of each, pointing down while
		 * hovering and leaning aft with speed, longer and hotter with throttle (speed, climbing or
		 * descending); off when landed (HeightAGL 0, as the rest of this loop).
		 */
		if (!a->Class->IsDropship && Air_Mouths(*a).Count > 0) {
			namespace LJ = ShaderFxLook::Jet;
			float const kc = std::clamp(climb / LJ::CLIMB_FULL, 0.0f, 1.0f);
			float const ja = std::min(1.0f, LJ::A_HOVER + LJ::A_SPEED * k + LJ::A_CLIMB * kc);
			for (int h = 0; h < pose.Ducts; h++) {
				GpuCfxShape j;
				j.List = GPU_CFX_LIGHT;
				j.Blend = GPU_CFX_SCREEN;
				j.Kind = GPU_CFX_JET;
				j.Seed = ShaderFX::Hash(static_cast<unsigned>(a->ID), 70u + static_cast<unsigned>(h));
				j.Time = now;
				j.R = LJ::R;
				j.G = LJ::G;
				j.B = LJ::B;
				j.A = ja;
				j.P[0] = LJ::LEN_HOVER_PX + LJ::LEN_SPEED_PX * k + LJ::LEN_CLIMB_PX * kc;
				j.P[1] = LJ::HALF_W_PX;
				Draw_Air_Jet(pose, h, j, LJ::AFT_TILT * k, at, ShaderFxLook::Heat::ENGINE_R_PX, ShaderFxLook::Heat::ENGINE_R_PX * 1.2f,
					ShaderFxLook::Heat::ENGINE_PX * (0.6f + 0.4f * ja), static_cast<unsigned>(a->ID) * 2u + static_cast<unsigned>(h));
			}
			trails++;
		}

		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_SCREEN;
		s.Time = now;
		s.R = banshee ? LA::BANSHEE_R : LA::GDI_R;
		s.G = banshee ? LA::BANSHEE_G : LA::GDI_G;
		s.B = banshee ? LA::BANSHEE_B : LA::GDI_B;
		s.A = (banshee ? LA::BANSHEE_A : LA::GDI_A) * (0.45f + 0.55f * k);
		s.P[4] = GPU_CFX_FLIER;
		// An engine in the trailing edge: seen from behind, less from the sides, and not through the hull from ahead.
		MouthTable const exhausts = Air_Exhausts(*a, banshee, pose.AsModel);
		float const seen = AirJet::Seen_Aft(pose.Body, LA::ENGINE_SEEN_SIDE, LA::ENGINE_SEEN_BEHIND);
		for (int e = 0; e < exhausts.Count; e++) {
			float mouth[3];
			pose.Body.Hull.Transform_Point(exhausts.At[e][0], exhausts.At[e][1], exhausts.At[e][2], mouth[0], mouth[1], mouth[2]);
			float mx = 0.0f;
			float my = 0.0f;
			AirJet::On_Screen(mouth, mx, my);
			mx += pose.Body.X;
			my += pose.Body.Y;
			float const mz = AirJet::Offset(pose.Body, mouth) - LA::DEPTH_MARGIN;
			GpuCfxShape g = s;
			g.Kind = GPU_CFX_GLOW;
			g.Seed = ShaderFX::Hash(static_cast<unsigned>(a->ID), static_cast<unsigned>(e));
			g.A = s.A * 1.3f * seen;
			g.P[1] = 1.4f;
			g.Upright = true;
			GpuCfx_Box(g, mx + 0.5f, my + 0.5f, LA::ENGINE_GLOW_PX * ((exhausts.Count == 1) ? 1.3f : 1.0f), LA::ENGINE_GLOW_PX * 0.8f, mz);
			if (banshee) {
				Shimmer_On(at, mx, my, mz, 0.0f, ShaderFxLook::Heat::ENGINE_R_PX, ShaderFxLook::Heat::ENGINE_R_PX * 0.8f,
					ShaderFxLook::Heat::ENGINE_PX * (0.5f + 0.5f * k) / static_cast<float>(exhausts.Count), static_cast<unsigned>(a->ID) * 2u + 101u + static_cast<unsigned>(e));
			}
			trails++;
		}
		// Draw_Contrails lays the vapour; this short streak stands in for it only in pictures taken without.
		if (_ContrailsOn || (Rule != nullptr && a->Get_Health_Ratio() <= Rule->ConditionYellow)) {
			continue;
		}
		Coord engines[2];
		float own[2];
		Vapour_Points(*a, pose, banshee, at, engines, own);
		DirType const aft(static_cast<Dir256>((static_cast<int>(a->SecondaryFacing.Current().As_Dir256()) + 128) & 0xFF));
		float const len = LA::TRAIL_MIN_PX + (LA::TRAIL_PX - LA::TRAIL_MIN_PX) * k;
		s.Kind = GPU_CFX_HEAT;
		s.P[1] = LA::TRAIL_W_PX * (banshee ? 1.2f : 1.0f);
		for (int e = 0; e < 2; e++) {
			float ex, ey, tx, ty;
			Project(engines[e], ex, ey);
			Project(Move_Coord(engines[e], aft, 256), tx, ty);
			float dx = tx - ex;
			float dy = ty - ey;
			float const dl = std::sqrt(dx * dx + dy * dy);
			if (dl < 0.5f) {
				continue;
			}
			dx /= dl;
			dy /= dl;
			s.Seed = ShaderFX::Hash(static_cast<unsigned>(a->ID), static_cast<unsigned>(e));
			float const z = Ground_Depth_Row(engines[e], LA::DEPTH_MARGIN, ey);
			s.P[3] = Depth(engines[e], 0.0f) + own[e] - z;
			// Local y from the trail's end (0) to the engine (len): strongest at the engine.
			GpuCfx_Line(s, ex + dx * len, ey + dy * len, ex, ey, s.P[1] * 2.5f, 1.0f, z + dy * len, z);
		}
	}
}


/*
 * ---- Follow-up: dust trails of light vehicles, heat shimmer over burning objects and blasts --
 */
namespace LD = ShaderFxLook::Dust;

struct DustPuff
{
	Coord At;
	int Frame;
	unsigned Seed;
	float K;			// Strength 0..1 (vehicle class x speed).
	float Vx;			// Outward burst displacement over life (leptons).
	float Vy;
	float Scale;		// Radius multiplier.
	float LifeS;		// Lifetime seconds (0 = LD::LIFE_S).
	float R;
	float G;
	float B;
	float AlphaK;
	float LoftScale;
	bool Used;
};
DustPuff _Dust[LD::POOL];
int _DustHead = 0;

struct ConvoyVeil
{
	Coord At;
	int Frame;
	unsigned Seed;
	float Strength;
	float R;
	float G;
	float B;
	float AlphaK;
	bool Used;
};
ConvoyVeil _ConvoyVeils[LD::CONVOY_POOL];
int _ConvoyVeilHead = 0;
VehicleDustMath::MassGrid _MassGrid;

struct UnitTrack
{
	Coord Prev;
	Coord Curr;
	int Seen;
	float Slime;		// Distance travelled since the last slime mark.
	int Gap = 1;		// Game frames between Prev and Curr: more than one when ticks were not drawn.
	int Side;			// Alternating foot or track side of the next print.
	float Step;			// Distance travelled since the last walker footfall dust burst.
	int StepSide;		// Alternating foot of the next walker dust burst.
	int Landed = -1;	// The last footfall seen of a walker drawn as a model (MechPrint::Last_Footfall).
	Dir256 PrevFacing = DIR_N;
};
std::unordered_map<int, UnitTrack> _UnitTracks;
int _UnitFrame = -1;

namespace LK = ShaderFxLook::Dig;

// One dive or one surfacing of a digger: where it happened, from when to when the unit was at it, and what it looked like.
struct DigEvent
{
	Coord At;
	int Frame;
	int End;		// Frame the unit was through (fully down, or fully out); -1 while it is still at it.
	int Sink;		// Dive: frame the unit started to sink (the nose is in the ground until then); -1 if not seen.
	int Breach;		// Surface: frame the unit broke the surface (HeightAGL > -50); -1 during pre-breach heave.
	float DigInS;	// Dive: seconds the nose-down turn takes, for a site whose sinking has not started yet.
	unsigned Seed;
	int Kind;		// 0 dive, 1 surface.
	int Id;			// The digging unit, -1 when unknown.
	int Dir;		// The unit's facing, 0..255.
	float W;		// Half width of its footprint, pixels.
	bool Used;
};

DigEvent _Digs[LK::EVENTS];
int _DigHead = 0;

// What a digging unit has been seen doing; found by unit ID.
struct BurrowTrack
{
	int Rec = -1;			// Index in _Digs of the site it has open, or -1.
	int Seen = 0;
};
std::unordered_map<int, BurrowTrack> _Burrows;

namespace LBT = BurrowTrailMath::Look;

// One ground sample along a subterranean unit's settling furrow behind its moving ridge.
struct FurrowNode
{
	Coord At;
	float DirX = 1.0f;
	float DirY = 0.0f;
	float W = LBT::W_DEFAULT_PX;
	float TravelU = 0.0f;
	double StampSec = 0.0;
	unsigned Seed = 0u;
	int UnitId = -1;
	int HouseId = -1;
	int PrevIdx = -1;
	BurrowTrailMath::SurfaceMode Surface = BurrowTrailMath::SurfaceMode::NONE;
	bool Used = false;
};

FurrowNode _Furrows[LBT::NODE_POOL];
int _FurrowHead = 0;

struct UndergroundTrail
{
	int UnitId = -1;
	int HouseId = -1;
	int Seen = 0;
	int LastNodeIdx = -1;
	Coord PrevPos;
	Coord ExitAt;
	float DirX = 1.0f;
	float DirY = 0.0f;
	float W = LBT::W_DEFAULT_PX;
	float CarryLeptons = 0.0f;
	float TravelPx = 0.0f;
	float LastSpeed = 0.0f;
	float LastTickDt = 0.016f;
	double StartSec = 0.0;
	double LastSeenSec = 0.0;
	double ExitSec = -1.0;
	unsigned Seed = 0u;
	bool Active = false;
	bool HasHeading = false;
};
std::unordered_map<int, UndergroundTrail> _UnderTrails;

struct SensorOutlineState
{
	float Fade = 0.0f;
	double LastSec = 0.0;
	unsigned Serial = 0u;
};
std::unordered_map<int, SensorOutlineState> _SensorOutlines;
unsigned _SensorOutlineSerial = 0u;
double _SensorOutlinePrevSec = -1.0;

namespace LS = ShaderFxLook::Slime;

struct SlimeMark
{
	Coord At;
	int Frame;
	unsigned Seed;
	float K;			// Size factor: 1 small visceroid, LARGE_K large.
	bool Used;
};

SlimeMark _Slime[LS::POOL];
int _SlimeHead = 0;

namespace LGO = ShaderFxLook::Goo;

// A puddle left by a Chem Spray hit: the CHEMSPLT animation it was made from is only read, never kept.
struct GooPuddle
{
	Coord At;
	Coord Hit;			// Where its latest animation stands (At is on the ground under it).
	int Frame;			// Game frame it was first seen.
	int LastSeen;		// Last game frame its animation was still alive.
	AnimClass const * Source;
	unsigned Seed;
	float K;			// Size factor 0.8 .. 1.2.
	bool Used;
};

GooPuddle _Puddles[LGO::PUDDLES];
int _PuddleHead = 0;
float _GooSun[3] = { LGO::FALLBACK_SUN[0], LGO::FALLBACK_SUN[1], LGO::FALLBACK_SUN[2] };

namespace LP = ShaderFxLook::Prints;

struct PrintMark
{
	Coord At;
	float Stamp;		// Snow-scaled seconds (_PrintClock) when it was pressed in.
	unsigned Seed;
	float Heading;
	bool Left;
	float Rx, Ry;		// Half size in pixels.
	float A;
	bool Used;
};

PrintMark _Prints[LP::POOL];
int _PrintHead = 0;
float _PrintClock = 0.0f;
double _PrintWall = -1.0;

struct FootTrack
{
	Coord Prev;
	Coord Curr;
	int Seen;
	float Dist;
	int Side;
};
std::unordered_map<int, FootTrack> _FootTracks;

namespace LF = ShaderFxLook::Floater;

struct FloaterDischarge
{
	Coord Muzzle;
	Coord Target;
	int Unit;
	int Frame;
	unsigned Seed;
	bool Used;
};

FloaterDischarge _Discharges[LF::EVENTS];
int _DischargeHead = 0;

namespace LZ = ShaderFxLook::Fiend;

struct FiendShard
{
	Coord Muzzle;
	Coord Target;
	float SpineX;
	float SpineY;
	int Unit;
	int Frame;
	unsigned Seed;
	bool Used;
};

FiendShard _Shards[LZ::EVENTS];
int _ShardHead = 0;


float Shard_Age(FiendShard const & d, float alpha)
{
	return static_cast<float>(Frame - d.Frame) + alpha;
}


// A short pale-green streak that runs from the dog toward its target, with a second thinner line beside it.
void Draw_Shards(float now, float alpha)
{
	for (int i = 0; i < LZ::EVENTS; i++) {
		FiendShard & d = _Shards[i];
		if (!d.Used) {
			continue;
		}
		float const age = Shard_Age(d, alpha);
		if (age >= LZ::LIFE_FRAMES) {
			d.Used = false;
			continue;
		}
		if (age < 0.0f || !Visible(d.Muzzle) || _Bolts >= LB::MAX_BOLT_SEGMENTS - 2) {
			continue;
		}
		float x0, y0, x1, y1;
		Project(d.Muzzle, x0, y0);
		x0 += d.SpineX;
		y0 += d.SpineY;
		Project(d.Target, x1, y1);
		float dx = x1 - x0;
		float dy = y1 - y0;
		float const len = std::max(std::sqrt(dx * dx + dy * dy), 1.0f);
		dx /= len;
		dy /= len;
		float const side = (ShaderFX::Hash(d.Seed, 3u) * 2.0f - 1.0f) * LZ::SPREAD_PX;
		float const k = age / LZ::LIFE_FRAMES;
		float const head = std::min(len, LZ::REACH_PX * std::sqrt(k));
		float const tail = std::max(0.0f, head - LZ::LENGTH_PX * (1.0f - k));
		float const z0 = Depth(d.Muzzle);
		float const z1 = Depth(d.Target);
		for (int n = 0; n < 2; n++) {
			float const off = side + (n == 0 ? 0.0f : 2.0f);
			GpuCfxShape s;
			s.List = GPU_CFX_LIGHT;
			s.Blend = GPU_CFX_SCREEN;
			s.Kind = GPU_CFX_BEAM;
			s.Seed = ShaderFX::Hash(d.Seed, 60u + static_cast<unsigned>(n));
			s.Age = age;
			s.Time = now;
			s.R = LZ::R;
			s.G = LZ::G;
			s.B = LZ::B;
			s.A = LZ::A * (1.0f - k) * (n == 0 ? 1.0f : 0.6f);
			s.P[1] = LZ::CORE_PX * (n == 0 ? 1.0f : 0.6f);
			s.P[2] = LZ::GLOW_PX;
			s.P[3] = LZ::FLICKER;
			float const ta = tail / len;
			float const tb = head / len;
			GpuCfx_Line(s, x0 + dx * tail - dy * off, y0 + dy * tail + dx * off, x0 + dx * head - dy * off, y0 + dy * head + dx * off,
				s.P[2] * 4.0f + s.P[1] * 3.0f, 2.0f, z0 + (z1 - z0) * ta, z0 + (z1 - z0) * tb);
			_Bolts++;
		}
	}
}


float Discharge_Level(FloaterDischarge const & d, float alpha)
{
	float const age = static_cast<float>(Frame - d.Frame) + alpha;
	return std::clamp(1.0f - age / LF::DISCHARGE_FRAMES, 0.0f, 1.0f);
}


// The crackling arc of a discharge: three segments with the inner points thrown sideways, redrawn differently every frame.
void Draw_Discharges(float now, float alpha)
{
	for (int i = 0; i < LF::EVENTS; i++) {
		FloaterDischarge & d = _Discharges[i];
		if (!d.Used) {
			continue;
		}
		float const k = Discharge_Level(d, alpha);
		if (k <= 0.0f) {
			d.Used = false;
			continue;
		}
		if (!Visible(d.Muzzle) || _Bolts >= LB::MAX_BOLT_SEGMENTS - 3) {
			continue;
		}
		float x0, y0, x1, y1;
		Project(d.Muzzle, x0, y0);
		y0 -= LF::LIFT_PX;
		Project(d.Target, x1, y1);
		float const dx = x1 - x0;
		float const dy = y1 - y0;
		float const len = std::max(std::sqrt(dx * dx + dy * dy), 1.0f);
		float const nx = -dy / len;
		float const ny = dx / len;
		unsigned const step = static_cast<unsigned>(now * 24.0f);
		float px[4] = { x0, 0.0f, 0.0f, x1 };
		float py[4] = { y0, 0.0f, 0.0f, y1 };
		for (int n = 1; n <= 2; n++) {
			float const t = static_cast<float>(n) / 3.0f;
			float const j = (ShaderFX::Hash(d.Seed ^ step, static_cast<unsigned>(n)) * 2.0f - 1.0f) * LF::ARC_JAG_PX;
			px[n] = x0 + dx * t + nx * j;
			py[n] = y0 + dy * t + ny * j;
		}
		float const z0 = Depth(d.Muzzle);
		float const z1 = Depth(d.Target);
		for (int n = 0; n < 3; n++) {
			GpuCfxShape s;
			s.List = GPU_CFX_LIGHT;
			s.Blend = GPU_CFX_SCREEN;
			s.Kind = GPU_CFX_BEAM;
			s.Seed = ShaderFX::Hash(d.Seed, 40u + static_cast<unsigned>(n));
			s.Age = static_cast<float>(Frame - d.Frame) + alpha;
			s.Time = now;
			s.R = LF::ARC_R;
			s.G = LF::ARC_G;
			s.B = LF::ARC_B;
			s.A = LF::ARC_A * k;
			s.P[1] = LF::ARC_CORE_PX;
			s.P[2] = LF::ARC_GLOW_PX;
			s.P[3] = LF::ARC_FLICKER;
			float const ta = static_cast<float>(n) / 3.0f;
			float const tb = static_cast<float>(n + 1) / 3.0f;
			GpuCfx_Line(s, px[n], py[n], px[n + 1], py[n + 1], s.P[2] * 4.0f + s.P[1] * 3.0f, 2.0f, z0 + (z1 - z0) * ta, z0 + (z1 - z0) * tb);
			_Bolts++;
		}
	}
}


bool On_View(Coord const & c, float margin);


bool Is_Walker_Unit(UnitTypeClass const & t)
{
	return t.Speed == SPEED_FOOT
		|| t.Locomotor == CLSID_MechLocomotion
		|| t.Locomotor == CLSID_WalkLocomotion
		|| Vehicle3D::Is_Reaper(t.Graphic_Name())
		|| Vehicle3D::Is_Defender(t.Graphic_Name());
}


VehicleDustMath::VehicleProfile Classify_Dust_Vehicle(UnitClass const & u)
{
	UnitTypeClass const * t = u.Class;
	if (t == nullptr) {
		return VehicleDustMath::VehicleProfile{};
	}
	bool const is_flyer = (t->Locomotor == CLSID_FlyerLocomotion
		|| t->Locomotor == CLSID_JumpjetLocomotion
		|| t->Locomotor == CLSID_BallisticLocomotion
		|| t->Locomotor == CLSID_RocketLocomotion
		|| t->Locomotor == CLSID_TeleportLocomotion);
	bool const is_hover_or_float = (t->Locomotor == CLSID_HoverLocomotion
		|| t->Locomotor == CLSID_LevitateLocomotion
		|| t->Locomotor == CLSID_ShipLocomotion
		|| t->Speed == SPEED_HOVER
		|| t->Speed == SPEED_FLOAT);

	VehicleDustMath::SpeedKind speed_kind = VehicleDustMath::SPEED_KIND_OTHER;
	switch (t->Speed) {
		case SPEED_WHEEL:
			speed_kind = VehicleDustMath::SPEED_KIND_WHEEL;
			break;
		case SPEED_TRACK:
			speed_kind = VehicleDustMath::SPEED_KIND_TRACK;
			break;
		case SPEED_AMPHIBIOUS:
			speed_kind = VehicleDustMath::SPEED_KIND_AMPHIBIOUS;
			break;
		case SPEED_HOVER:
			speed_kind = VehicleDustMath::SPEED_KIND_HOVER;
			break;
		case SPEED_FLOAT:
			speed_kind = VehicleDustMath::SPEED_KIND_FLOAT;
			break;
		default:
			break;
	}
	return VehicleDustMath::Classify_Vehicle(
		u.Considered_Vehicle(),
		t->IsTrain,
		t->IsLimpetDrone,
		is_flyer,
		is_hover_or_float,
		Is_Walker_Unit(*t),
		GroundMarkSystem::Can_Leave_Marks(&u),
		AmphibFX::Suppress_Dry_Dust(u),
		t->IsToHarvest || t->IsToVeinHarvest,
		speed_kind,
		static_cast<int>(t->MaxSpeed));
}


VehicleDustMath::SurfaceStyle Dust_Surface(Coord const & c)
{
	Cell const cell = c.As_Cell();
	if (!Map.In_Radar(cell)) {
		return VehicleDustMath::SurfaceStyle{};
	}
	bool const snow = (Scen != nullptr && Scen->Theater == THEATER_SNOW);
	LandType const land = Map[cell].Land_Type();
	switch (land) {
		case LAND_WATER:
		case LAND_ROCK:
		case LAND_WALL:
		case LAND_TUNNEL:
		case LAND_RAILROAD:
			return VehicleDustMath::SurfaceStyle{};
		case LAND_ICE:
			return VehicleDustMath::Surface_Look(VehicleDustMath::SURF_ICE);
		case LAND_ROAD:
			return VehicleDustMath::Surface_Look(VehicleDustMath::SURF_ROAD);
		case LAND_TIBERIUM:
			return VehicleDustMath::Surface_Look(snow ? VehicleDustMath::SURF_SNOW : VehicleDustMath::SURF_TIBERIUM);
		case LAND_WEEDS:
			return VehicleDustMath::Surface_Look(snow ? VehicleDustMath::SURF_SNOW : VehicleDustMath::SURF_WEEDS);
		case LAND_BEACH:
			return VehicleDustMath::Surface_Look(snow ? VehicleDustMath::SURF_SNOW : VehicleDustMath::SURF_SAND);
		case LAND_CLEAR:
		case LAND_ROUGH: {
			if (snow) {
				return VehicleDustMath::Surface_Look(VehicleDustMath::SURF_SNOW);
			}
			int const gclass = GpuTerrain_Ground_Class_At(cell.X, cell.Y);
			if (gclass == GROUND_SAND || gclass == GROUND_LAT_SAND || GpuTerrain_Cell_Is_Sand(cell.X, cell.Y)) {
				return VehicleDustMath::Surface_Look(VehicleDustMath::SURF_SAND);
			}
			if (gclass == GROUND_GREEN || gclass == GROUND_LAT_GREEN) {
				return VehicleDustMath::Surface_Look(VehicleDustMath::SURF_GRASS);
			}
			if (gclass == GROUND_CRYSTAL || gclass == GROUND_SWAMP || gclass == GROUND_MOLD) {
				return VehicleDustMath::Surface_Look(VehicleDustMath::SURF_TIBERIUM);
			}
			return VehicleDustMath::Surface_Look(VehicleDustMath::SURF_DIRT);
		}
		default:
			return VehicleDustMath::SurfaceStyle{};
	}
}


bool Snow_Ground(Coord const & c)
{
	if (Scen == nullptr || Scen->Theater != THEATER_SNOW) {
		return false;
	}
	Cell const cell = c.As_Cell();
	if (!Map.In_Radar(cell)) {
		return false;
	}
	auto const land = Map[cell].Land_Type();
	return land == LAND_CLEAR || land == LAND_ROUGH;
}


void Add_Print(Coord const & at, DirType const & facing, bool left, unsigned seed)
{
	PrintMark & m = _Prints[_PrintHead];
	_PrintHead = (_PrintHead + 1) % LP::POOL;
	m.At = at;
	m.At.Z = Map.Get_Height_GL(at);
	m.Stamp = _PrintClock;
	m.Seed = seed;
	m.Heading = float(facing.As_Radian());
	m.Left = left;
	m.Rx = LP::FOOT_RX_PX;
	m.Ry = LP::FOOT_RY_PX;
	m.A = LP::FOOT_A;
	m.Used = true;
}


Coord Side_Of(Coord const & pos, DirType const & body, bool right, float leptons)
{
	DirType const lat(static_cast<Dir256>((static_cast<int>(body.As_Dir256()) + (right ? 64 : 192)) & 0xFF));
	return Move_Coord(pos, lat, static_cast<int>(leptons));
}


// Moving walkers kick up an alternating scaled radial dust/snow burst on each footfall.
void Walker_Dust(
	UnitClass const & u,
	Coord const & pos,
	float speed,
	UnitTrack & track,
	bool dry,
	VehicleDustMath::SurfaceStyle const & surf,
	VehicleDustMath::MassResponse const & mass)
{
	UnitTypeClass const * t = u.Class;
	if (t == nullptr || !Is_Walker_Unit(*t) || t->IsRestsOnGround || u.HeightAGL > 16 || u.IsOnBridge
		|| (u.IsInTransport && u.IsInLimbo) || u.IsSinking
		|| ShaderFX::Is_Underground_Or_Buried(u.In_Which_Layer() != LAYER_GROUND, u.HeightAGL)
		|| speed < LD::WALKER_MIN_SPEED || speed > CELL_LEPTON) {
		return;
	}
	if (!GroundMarkSystem::Can_Leave_Marks(&u)) {
		return;
	}
	float v_side = 0.0f, v_scale = 0.0f, v_stride = 0.0f;
	bool const have_3d = Vehicle3D::Walker_Foot(u, v_side, v_scale, v_stride);
	float const foot_px = (t->MaxSize > 0)
		? std::clamp(static_cast<float>(t->MaxSize) * LP::WALKER_PX_PER_SIZE, LP::WALKER_MIN_PX, LP::WALKER_MAX_PX)
		: LP::WALKER_RX_PX;
	float const foot_scale = have_3d ? v_scale : (foot_px / LP::WALKER_RX_PX);
	float const spacing = have_3d ? v_stride : (foot_px * (LP::WALKER_SPACING / LP::WALKER_RX_PX));
	track.Step += speed;
	// A model kicks it up where and when its foot comes down; as often as before, though its feet may be quicker.
	MechPrint::Footfall const * const fall = MechPrint::Last_Footfall(u.ID);
	bool const lands = fall != nullptr && track.Landed >= 0 && fall->Count > track.Landed;
	track.Landed = (fall != nullptr) ? fall->Count : -1;
	if (track.Step < spacing) {
		return;
	}
	if (fall != nullptr && !lands) {
		track.Step = std::min(track.Step, 2.0f * spacing);
		return;
	}
	track.Step = std::fmod(track.Step, spacing);
	if (!dry || !surf.Emits || !mass.EmitPuff) {
		return;
	}
	if (MainWindow && !Debug_Map && const_cast<UnitClass &>(u).Visual_Character() == VISUAL_HIDDEN) {
		return;
	}
	if (!Visible(pos) || !On_View(pos, VehicleDustMath::EMIT_MARGIN_PX)) {
		return;
	}
	track.StepSide ^= 1;
	float const side_off = have_3d ? v_side : (foot_px * (LP::WALKER_SIDE / LP::WALKER_RX_PX));
	Coord const foot = (fall != nullptr) ? Coord(fall->X, fall->Y, fall->Z) : Side_Of(pos, u.PrimaryFacing.Current(), track.StepSide != 0, side_off);
	unsigned const base_seed = static_cast<unsigned>(u.ID) * 2654435761u ^ static_cast<unsigned>(Frame) * 193u;
	float const k_base = LD::WALKER_K * std::clamp(0.7f + 0.3f * foot_scale, 0.7f, 1.0f);
	float const ring = LD::WALKER_RING_LEPTONS * foot_scale;
	float const burst = LD::WALKER_BURST_LEPTONS * foot_scale;
	float const step_ang = 6.2831853f / static_cast<float>(LD::WALKER_BURST_PUFFS);
	float const rot = ShaderFX::Hash(base_seed, 1u) * step_ang;
	for (int k = 0; k < LD::WALKER_BURST_PUFFS; k++) {
		float const j = ShaderFX::Hash(base_seed, 10u + static_cast<unsigned>(k));
		float const h = ShaderFX::Hash(base_seed, 20u + static_cast<unsigned>(k));
		float const ang = rot + (static_cast<float>(k) + (j - 0.5f) * 0.5f) * step_ang;
		float const ca = std::cos(ang);
		float const sa = std::sin(ang);
		DustPuff & p = _Dust[_DustHead];
		_DustHead = (_DustHead + 1) % LD::POOL;
		p.At = foot;
		p.At.X += static_cast<int>(std::lround(ca * ring));
		p.At.Y += static_cast<int>(std::lround(sa * ring));
		p.At.Z = Map.Get_Height_GL(p.At);
		float const speed_k = 0.7f + 0.6f * h;
		p.Vx = ca * burst * speed_k;
		p.Vy = sa * burst * speed_k;
		p.Frame = Frame;
		p.Seed = base_seed ^ (static_cast<unsigned>(k) * 0x9E3779B9u);
		p.K = k_base;
		p.Scale = (LD::WALKER_SCALE_BASE + LD::WALKER_SCALE_FOOT * foot_scale) * (0.85f + 0.3f * h) * mass.SizeScale;
		p.LifeS = LD::WALKER_LIFE_S;
		p.R = surf.R;
		p.G = surf.G;
		p.B = surf.B;
		p.AlphaK = surf.AlphaScale * mass.AlphaScale;
		p.LoftScale = mass.LoftScale;
		p.Used = true;
	}
}


// Infantry leave small paired footprints, one foot at a time.
void Track_Feet(void)
{
	if (Scen == nullptr || Scen->Theater != THEATER_SNOW) {
		_FootTracks.clear();
		return;
	}
	for (int i = 0; i < Infantry.Count(); i++) {
		InfantryClass const * u = Infantry[i];
		if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Class == nullptr
			|| u->Class->IsDoggie || u->Class->HabitatTerms.IsLocked) {
			continue;
		}
		Coord const pos = u->PositionCoord;
		auto found = _FootTracks.find(u->ID);
		if (found == _FootTracks.end() || !TrackGap::Bridged(found->second.Seen, Frame, Options.HdArtwork ? LS::TRACK_GAP_MAX : 1)) {
			_FootTracks[u->ID] = FootTrack{ pos, pos, Frame, 0.0f, 0 };
			continue;
		}
		FootTrack & ft = found->second;
		int const gap = std::max(1, static_cast<int>(Frame) - ft.Seen);
		ft.Prev = ft.Curr;
		ft.Curr = pos;
		ft.Seen = Frame;
		Coord d = ft.Curr - ft.Prev;
		d.Z = 0;
		float const moved = static_cast<float>(d.Length());
		float const speed = moved / static_cast<float>(gap);
		if (speed < LP::MIN_SPEED || speed > CELL_LEPTON || u->Doing == DO_CRAWL || u->HeightAGL > 16 || u->IsOnBridge
			|| ShaderFX::Is_Underground_Or_Buried(u->In_Which_Layer() != LAYER_GROUND, u->HeightAGL) || u->CurrentTube >= 0) {
			continue;
		}
		if (Options.HdArtwork) {
			ft.Dist = TrackGap::Lay_Marks(ft.Dist, moved, LP::FOOT_SPACING, [&](float at) {
				if (!GroundMarkSystem::Can_Leave_Marks(u)
					|| (MainWindow && !Debug_Map && const_cast<InfantryClass *>(u)->Visual_Character() == VISUAL_HIDDEN)) return;
				Coord p = ft.Prev;
				p.X += int(std::lround(d.X * (at / moved)));
				p.Y += int(std::lround(d.Y * (at / moved)));
				if (!Visible(p) || !Snow_Ground(p) || GpuTerrain_Water_Share_At(p.X, p.Y) > 0.5f || Map[p.As_Cell()].Is_Tile_Cliff()) return;
				ft.Side ^= 1;
				Add_Print(p, u->PrimaryFacing.Current(), ft.Side == 0, 0u);
			});
			continue;
		}
		ft.Dist += moved;
		if (ft.Dist < LP::FOOT_SPACING) {
			continue;
		}
		ft.Dist = std::fmod(ft.Dist, LP::FOOT_SPACING);
		if (!GroundMarkSystem::Can_Leave_Marks(u)) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<InfantryClass *>(u)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		if (!Visible(pos) || !Snow_Ground(pos)) {
			continue;
		}
		ft.Side ^= 1;
		unsigned const seed = static_cast<unsigned>(u->ID) * 2654435761u ^ static_cast<unsigned>(Frame) * 97u;
		Add_Print(Side_Of(pos, u->PrimaryFacing.Current(), ft.Side != 0, LP::FOOT_SIDE), u->PrimaryFacing.Current(), ft.Side == 0, seed);
	}
	for (auto it = _FootTracks.begin(); it != _FootTracks.end(); ) {
		if (it->second.Seen != Frame) {
			it = _FootTracks.erase(it);
		} else {
			++it;
		}
	}
}


// Half width of a digging unit's footprint in pixels, from its model's largest size.
float Burrow_Half_Width(UnitClass const & u)
{
	if (u.Class != nullptr && (_stricmp(u.Class->Graphic_Name(), "MNTK") == 0 || _stricmp(u.Class->IniName, "MNTK") == 0)) {
		return LK::W_MONTAUK_PX;
	}
	int const size = (u.Class != nullptr) ? u.Class->MaxSize : 0;
	if (size <= 0) {
		return LK::W_DEFAULT_PX;
	}
	return std::clamp(static_cast<float>(size) * LK::W_PER_SIZE, LK::W_MIN_PX, LK::W_MAX_PX);
}


float Burrow_Trail_Width(UnitClass const & u)
{
	bool const is_mntk = (u.Class != nullptr)
		&& (_stricmp(u.Class->Graphic_Name(), "MNTK") == 0 || _stricmp(u.Class->IniName, "MNTK") == 0);
	int const size = (u.Class != nullptr) ? u.Class->MaxSize : 0;
	return(BurrowTrailMath::Trail_Half_Width_Px(is_mntk, size));
}


BurrowTrailMath::SurfaceMode BurrowTrail_Surface(Coord const & at)
{
	Cell const cell = at.As_Cell();
	if (!Map.In_Radar(cell)) {
		return(BurrowTrailMath::SurfaceMode::NONE);
	}
	CellClass const & c = Map[cell];
	bool const has_building = (c.Cell_Building() != nullptr);
	bool const is_bridge = c.IsBridgeDeck || c.IsUnderBridge || c.Is_Overlay_Bridge() || c.Is_Overlay_Rail_Bridge();
	bool allow_burrowing = true;
	if (c.ITType >= ISOTILE_FIRST && c.ITType < IsometricTileTypes.Count() && IsometricTileTypes[c.ITType] != nullptr) {
		allow_burrowing = IsometricTileTypes[c.ITType]->IsAllowBurrowing;
	}
	LandType const land = c.Land_Type();
	int const gclass = GpuTerrain_Ground_Class_At(cell.X, cell.Y);
	bool const is_ice = (land == LAND_ICE) || (gclass == GROUND_ICE) || (gclass == GROUND_ICE_CRACKED);
	bool const is_water = (land == LAND_WATER) || BadlandsFlood::Is_Closed(cell);
	return(BurrowTrailMath::Classify_Surface(
		true,
		has_building,
		is_bridge,
		allow_burrowing,
		is_water,
		land == LAND_ROAD,
		land == LAND_RAILROAD,
		land == LAND_TUNNEL,
		land == LAND_ROCK,
		land == LAND_WALL,
		is_ice));
}


bool BurrowTrail_House_Friendly(HouseClass const * house)
{
	if (Debug_Map || Session.ObiWan) {
		return(true);
	}
	if (house == nullptr) {
		return(false);
	}
	if (house == PlayerPtr || house->Is_Player_Control()) {
		return(true);
	}
	return(PlayerPtr != nullptr && PlayerPtr->Is_Ally(house));
}


void BurrowTrail_Ground_Hidden(Coord const & at, bool & shrouded, bool & fogged)
{
	shrouded = false;
	fogged = false;
	Cell const cell = at.As_Cell();
	if (!Map.In_Radar(cell)) {
		shrouded = true;
		return;
	}
	if (Debug_Map || Debug_Unshroud || Session.ObiWan) {
		return;
	}
	if (MainWindow) {
		if ((!Map.In_Local_Radar(cell, true) && !EdgeScenery::Shows(cell)) || Map.Is_Shrouded_Apparent(at)) {
			shrouded = true;
		}
	}
	if (Scen != nullptr && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(at)) {
		fogged = true;
	}
}


bool BurrowTrail_Cell_Sensed(Cell const & cell)
{
	if (PlayerPtr == nullptr || !Map.In_Radar(cell)) {
		return(false);
	}
	CellClass const & c = Map[cell];
	if (c.Is_Sensed(PlayerPtr->HeapID)) {
		return(true);
	}
	for (int i = 0; i < Houses.Count(); ++i) {
		HouseClass const * ally = Houses[i];
		if (ally != nullptr && ally != PlayerPtr && PlayerPtr->Is_Ally(ally) && ally->Shares_View_With(PlayerPtr)
			&& c.Is_Sensed(ally->HeapID)) {
			return(true);
		}
	}
	return(false);
}


bool BurrowTrail_Entitled_Unit(UnitClass const & u, Coord const & at)
{
	if (u.House == nullptr || PlayerPtr == nullptr) {
		return(false);
	}
	bool const is_friendly = u.IsOwnedByPlayer || BurrowTrail_House_Friendly(u.House);
	bool const cell_sensed = BurrowTrail_Cell_Sensed(at.As_Cell());
	bool const visual_hidden = (const_cast<UnitClass &>(u).Visual_Character() == VISUAL_HIDDEN);
	bool shrouded = false;
	bool fogged = false;
	BurrowTrail_Ground_Hidden(at, shrouded, fogged);
	return(BurrowTrailMath::Can_Show_Unit(is_friendly, cell_sensed, u.HeightAGL, visual_hidden, shrouded, fogged));
}


bool BurrowTrail_Entitled_Node(int house_id, Coord const & at)
{
	if (PlayerPtr == nullptr) {
		return(false);
	}
	HouseClass const * house = (house_id >= 0 && house_id < Houses.Count()) ? Houses[house_id] : nullptr;
	bool const is_friendly = BurrowTrail_House_Friendly(house);
	bool const cell_sensed = BurrowTrail_Cell_Sensed(at.As_Cell());
	bool shrouded = false;
	bool fogged = false;
	BurrowTrail_Ground_Hidden(at, shrouded, fogged);
	return(BurrowTrailMath::Can_Show_Furrow_Node(is_friendly, cell_sensed, shrouded, fogged));
}


void Stamp_Furrow_Node(UndergroundTrail & tr, Coord const & raw_at, double stamp_sec, float travel_px)
{
	Coord g = raw_at;
	g.Z = Map.Get_Height_GL(raw_at);
	BurrowTrailMath::SurfaceMode const surf = BurrowTrail_Surface(g);
	if (surf != BurrowTrailMath::SurfaceMode::SOIL) {
		tr.LastNodeIdx = -1;
		return;
	}
	int prev_idx = -1;
	if (tr.LastNodeIdx >= 0 && tr.LastNodeIdx < LBT::NODE_POOL) {
		FurrowNode const & prev = _Furrows[tr.LastNodeIdx];
		if (prev.Used && prev.UnitId == tr.UnitId && prev.Surface == BurrowTrailMath::SurfaceMode::SOIL
			&& stamp_sec >= prev.StampSec && (stamp_sec - prev.StampSec) < 1.5) {
			long long const dx = static_cast<long long>(g.X) - prev.At.X;
			long long const dy = static_cast<long long>(g.Y) - prev.At.Y;
			int const dist = static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
			int const dz = g.Z - prev.At.Z;
			if (dist <= 2) {
				return;
			}
			if (BurrowTrailMath::Can_Connect_Nodes(dist, dz)) {
				prev_idx = tr.LastNodeIdx;
			}
		}
	}
	int const idx = _FurrowHead;
	_FurrowHead = (_FurrowHead + 1) % LBT::NODE_POOL;
	FurrowNode & n = _Furrows[idx];
	n.At = g;
	n.DirX = tr.DirX;
	n.DirY = tr.DirY;
	n.W = tr.W;
	float const half_w = std::max(tr.W * LBT::FURROW_HALF_W_K, 4.0f);
	n.TravelU = travel_px / half_w;
	n.StampSec = stamp_sec;
	n.Seed = tr.Seed;
	n.UnitId = tr.UnitId;
	n.HouseId = tr.HouseId;
	n.PrevIdx = prev_idx;
	n.Surface = surf;
	n.Used = true;
	tr.LastNodeIdx = idx;
}


// Follows one digger each game frame: closes the dig site it has open once it is through (underground for a dive,
// at rest for a surfacing), and tracks its moving ridge and settling furrow while travelling underground.
void Burrow_Watch(UnitClass const & u, int gap)
{
	BurrowTrack & b = _Burrows[u.ID];
	b.Seen = Frame;
	bool const moving = u.Locomotion != nullptr && u.Locomotion->Is_Moving();
	bool const under = u.In_Which_Layer() == LAYER_UNDERGROUND;
	if (b.Rec >= 0) {
		DigEvent & e = _Digs[b.Rec];
		if (!e.Used || e.Id != u.ID || e.End >= 0) {
			b.Rec = -1;
		} else if (!moving || (e.Kind == 0 && under) || (e.Kind == 1 && !u.Locomotion->Is_Surfacing())) {
			// A queued order can start the next dig or drive in the tick the surfacing ends, so 'moving' alone may never drop.
			e.End = Frame;
			b.Rec = -1;
		}
	}

	double const now_s = RenderInterp::Game_Seconds();
	Coord const pos = u.PositionCoord;
	if (under) {
		UndergroundTrail & tr = _UnderTrails[u.ID];
		bool const starting = !tr.Active;
		tr.UnitId = u.ID;
		tr.HouseId = (u.House != nullptr) ? static_cast<int>(u.House->HeapID) : -1;
		tr.Seen = Frame;
		tr.W = Burrow_Trail_Width(u);

		float hx = tr.DirX;
		float hy = tr.DirY;
		bool got_dir = false;
		if (!starting) {
			got_dir = BurrowTrailMath::Heading_From_Step(pos.X - tr.PrevPos.X, pos.Y - tr.PrevPos.Y, hx, hy);
		}
		if (!got_dir && u.Locomotion != nullptr) {
			Coord const dst = u.Locomotion->Destination();
			if (dst != COORD_NONE) {
				got_dir = BurrowTrailMath::Heading_From_Step(dst.X - pos.X, dst.Y - pos.Y, hx, hy);
			}
		}
		if (!got_dir) {
			Coord const fv = Move_Coord(Coord(0, 0, 0), u.PrimaryFacing.Current(), 1024);
			float const ang = std::atan2(static_cast<float>(fv.Y), static_cast<float>(fv.X));
			hx = std::cos(ang);
			hy = std::sin(ang);
		}

		if (starting) {
			tr.Active = true;
			tr.ExitSec = -1.0;
			tr.StartSec = now_s;
			tr.LastSeenSec = now_s;
			tr.LastTickDt = 0.016f;
			tr.PrevPos = pos;
			tr.CarryLeptons = 0.0f;
			tr.TravelPx = 0.0f;
			tr.LastSpeed = 0.0f;
			tr.LastNodeIdx = -1;
			tr.Seed = static_cast<unsigned>(u.ID) * 2654435761u ^ static_cast<unsigned>(Frame) * 83492791u;
			tr.DirX = hx;
			tr.DirY = hy;
			tr.HasHeading = true;
			if (BurrowTrail_Entitled_Unit(u, pos)) {
				Stamp_Furrow_Node(tr, pos, now_s, 0.0f);
			}
		} else {
			BurrowTrailMath::Smooth_Heading(tr.DirX, tr.DirY, hx, hy, 0.38f);
			long long const dx = static_cast<long long>(pos.X) - tr.PrevPos.X;
			long long const dy = static_cast<long long>(pos.Y) - tr.PrevPos.Y;
			float const moved = static_cast<float>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
			int const step_gap = std::max(gap, 1);
			double const elapsed = (tr.LastSeenSec > 0.0) ? std::clamp(now_s - tr.LastSeenSec, 0.004, 0.5) : 0.016;
			tr.LastSeenSec = now_s;
			tr.LastTickDt = static_cast<float>(elapsed / static_cast<double>(step_gap));
			tr.LastSpeed = moved / static_cast<float>(step_gap);
			if (moved > 0.0f && moved <= static_cast<float>(LBT::MAX_BRIDGE_LEPTONS) * 2.0f) {
				Coord const from = tr.PrevPos;
				float const prev_travel = tr.TravelPx;
				tr.TravelPx += moved * LEPTONS_TO_PX;
				tr.CarryLeptons = TrackGap::Lay_Marks(tr.CarryLeptons, moved, LBT::NODE_SPACING_LEPTONS, [&](float at) {
					float const share = std::clamp(at / std::max(moved, 1.0f), 0.0f, 1.0f);
					Coord p = from;
					p.X += static_cast<int>(static_cast<float>(pos.X - from.X) * share);
					p.Y += static_cast<int>(static_cast<float>(pos.Y - from.Y) * share);
					if (!BurrowTrail_Entitled_Unit(u, p)) {
						tr.LastNodeIdx = -1;
						return;
					}
					double const stamp = now_s - static_cast<double>(1.0f - share) * elapsed;
					Stamp_Furrow_Node(tr, p, stamp, prev_travel + at * LEPTONS_TO_PX);
				});
			} else if (moved > static_cast<float>(LBT::MAX_BRIDGE_LEPTONS) * 2.0f) {
				tr.LastNodeIdx = -1;
			}
			tr.PrevPos = pos;
		}
	} else {
		auto found = _UnderTrails.find(u.ID);
		if (found != _UnderTrails.end()) {
			UndergroundTrail & tr = found->second;
			tr.Seen = Frame;
			tr.LastSeenSec = now_s;
			if (tr.Active) {
				if (BurrowTrail_Entitled_Unit(u, pos)) {
					Stamp_Furrow_Node(tr, pos, now_s, tr.TravelPx);
				}
				tr.Active = false;
				tr.ExitSec = now_s;
				tr.ExitAt = pos;
				tr.ExitAt.Z = Map.Get_Height_GL(pos);
			}
		}
	}
}


// Forgets diggers that were not seen this frame (destroyed, loaded away); their open sites are closed.
void Burrow_Sweep(void)
{
	double const now_s = RenderInterp::Game_Seconds();
	for (auto it = _Burrows.begin(); it != _Burrows.end(); ) {
		if (it->second.Seen != Frame) {
			int const rec = it->second.Rec;
			if (rec >= 0 && _Digs[rec].Used && _Digs[rec].Id == it->first && _Digs[rec].End < 0) {
				_Digs[rec].End = Frame;
			}
			it = _Burrows.erase(it);
		} else {
			++it;
		}
	}
	for (auto it = _UnderTrails.begin(); it != _UnderTrails.end(); ) {
		UndergroundTrail const & tr = it->second;
		bool const gone = (tr.Seen != Frame);
		bool const done = (!tr.Active && (tr.ExitSec < 0.0 || (now_s - tr.ExitSec) > static_cast<double>(LBT::EXIT_BLEND_S) + 0.15));
		if (gone || done) {
			it = _UnderTrails.erase(it);
		} else {
			++it;
		}
	}
}


/*
 * Once per game frame: each light vehicle moving over dry dusty ground leaves a puff behind one
 * of its sides (alternating). Only vehicles the player sees, on ground the player sees.
 */
void Track_Units(void)
{
	if (Frame == _UnitFrame) {
		return;
	}
	if (_UnitFrame < 0 || Frame < _UnitFrame || Frame - _UnitFrame > 30) {
		_UnitTracks.clear();
		_Burrows.clear();
		_UnderTrails.clear();
		_SensorOutlines.clear();
		_SensorOutlinePrevSec = -1.0;
		for (int i = 0; i < LBT::NODE_POOL; ++i) {
			_Furrows[i].Used = false;
		}
		_FurrowHead = 0;
		_MassGrid.Clear();
		for (int i = 0; i < LK::EVENTS; i++) {
			if (_Digs[i].Used && _Digs[i].End < 0) {
				_Digs[i].End = Frame;
			}
		}
	}
	_UnitFrame = Frame;
	_MassGrid.Clear();
	float wet = 0.0f, rain = 0.0f, snowfall = 0.0f, film = 0.0f;
	IonStormClass::Render_Surface_State(wet, rain, snowfall, film);
	bool const dry = wet < LD::WET_LIMIT;
	float const view_w = (TacticalMap != nullptr) ? static_cast<float>(TacticalRect.Width) : 0.0f;
	float const view_h = (TacticalMap != nullptr) ? static_cast<float>(TacticalRect.Height) : 0.0f;

	struct PendingDustUnit
	{
		UnitClass const * Unit = nullptr;
		Coord Pos;
		int Veer = 0;			// How much farther round it is drawn than it stands, 16 bit.
		float Sx = 0.0f;
		float Sy = 0.0f;
		float Speed = 0.0f;
		int SignedTurn = 0;
		bool IsWalker = false;
		bool Pivoting = false;
		VehicleDustMath::VehicleProfile Profile{};
		VehicleDustMath::SurfaceStyle Surf{};
	};
	static std::vector<PendingDustUnit> _Pending;
	_Pending.clear();

	for (int i = 0; i < Units.Count(); i++) {
		UnitClass const * u = Units[i];
		if (u == nullptr || !u->IsActive || u->IsInLimbo) {
			continue;
		}
		// Where it is drawn: beside its place while it rolls round instead of turning on the spot.
		Coord pos = u->PositionCoord;
		unsigned short const true_heading = static_cast<unsigned short>(u->PrimaryFacing.Current().As_Int());
		unsigned short drawn_heading = true_heading;
		bool const aside = RenderInterp::Rolled_Aside(u, pos, drawn_heading);
		DirType const drawn_facing = aside ? DirType(static_cast<int>(drawn_heading)) : u->PrimaryFacing.Current();
		Dir256 const curr_facing = drawn_facing.As_Dir256();
		auto found = _UnitTracks.find(u->ID);
		float speed = 0.0f;		// Leptons a game frame.
		int gap = 1;			// Game frames since the unit was last tracked: more than one when frames were not drawn.
		int signed_turn = 0;
		if (found == _UnitTracks.end() || !TrackGap::Bridged(found->second.Seen, Frame, LS::TRACK_GAP_MAX)) {
			UnitTrack init{};
			init.Prev = pos;
			init.Curr = pos;
			init.Seen = Frame;
			init.PrevFacing = curr_facing;
			_UnitTracks[u->ID] = init;
		} else {
			gap = Frame - found->second.Seen;
			signed_turn = static_cast<int>(static_cast<int8_t>(static_cast<uint8_t>(curr_facing - found->second.PrevFacing))) / std::max(gap, 1);
			found->second.Gap = gap;
			found->second.Prev = found->second.Curr;
			found->second.Curr = pos;
			found->second.Seen = Frame;
			found->second.PrevFacing = curr_facing;
			Coord d = found->second.Curr - found->second.Prev;
			d.Z = 0;
			speed = static_cast<float>(d.Length()) / static_cast<float>(gap);
		}
		if (u->CurrentTube >= 0) {
			speed = 0.0f;		// Riding a map tunnel: it is under the hill, so it presses and kicks up nothing on top of it.
			signed_turn = 0;
		}
		if ((u->Class != nullptr && u->Class->IsSubterranean) || u->In_Which_Layer() == LAYER_UNDERGROUND) {
			Burrow_Watch(*u, gap);
		}
		if (speed > 0.0f && speed <= CELL_LEPTON && u->Class != nullptr && (u->Class->IsSmallVisceroid || u->Class->IsLargeVisceroid)) {
			UnitTrack & track = _UnitTracks[u->ID];
			float const moved = speed * static_cast<float>(gap);
			bool const lays = u->HeightAGL >= 0 && u->HeightAGL <= 16 && !u->IsOnBridge && u->In_Which_Layer() == LAYER_GROUND
				&& On_View(pos, VehicleDustMath::EMIT_MARGIN_PX)
				&& (!MainWindow || Debug_Map || const_cast<UnitClass *>(u)->Visual_Character() != VISUAL_HIDDEN);
			// A mark every SPACING_LEPTONS along the whole path since the last drawn frame, so ticks that were not drawn leave theirs too.
			Coord const from = track.Prev;
			track.Slime = TrackGap::Lay_Marks(track.Slime, moved, LS::SPACING_LEPTONS, [&](float at) {
				float const share = std::clamp(at / std::max(moved, 1.0f), 0.0f, 1.0f);
				Coord p = from;
				p.X += static_cast<int>(static_cast<float>(pos.X - from.X) * share);
				p.Y += static_cast<int>(static_cast<float>(pos.Y - from.Y) * share);
				if (!lays || !Visible(p) || Map[p.As_Cell()].Land_Type() == LAND_WATER) {
					return;
				}
				int const made = TrackGap::Mark_Tick(Frame, gap, at, moved);
				SlimeMark & m = _Slime[_SlimeHead];
				_SlimeHead = (_SlimeHead + 1) % LS::POOL;
				m.At = p;
				m.At.Z = Map.Get_Height_GL(p);
				m.Frame = made;
				m.Seed = static_cast<unsigned>(u->ID) * 2654435761u ^ static_cast<unsigned>(made) * 97u ^ static_cast<unsigned>(at);
				m.K = u->Class->IsLargeVisceroid ? LS::LARGE_K : 1.0f;
				m.Used = true;
			});
		}

		float sx = 0.0f, sy = 0.0f;
		Project(pos, sx, sy);
		if (!VehicleDustMath::In_View_Margin(sx, sy, view_w, view_h, VehicleDustMath::EMIT_MARGIN_PX)) {
			continue;
		}

		if (u->Class != nullptr && u->Class->Locomotor == CLSID_HoverLocomotion
			&& u->HeightAGL > 0 && !u->IsOnBridge && u->Cloak == UNCLOAKED && Visible(pos)
			&& Map[pos.As_Cell()].Land_Type() != LAND_WATER) {
			_MassGrid.Add_Hover(sx, sy);
		}

		if (u->Class != nullptr && Is_Walker_Unit(*u->Class) && speed >= LD::WALKER_MIN_SPEED && speed <= CELL_LEPTON) {
			VehicleDustMath::SurfaceStyle const surf = Dust_Surface(pos);
			if (dry && surf.Emits && !u->IsOnBridge && u->HeightAGL <= 16 && Visible(pos)
				&& GroundMarkSystem::Can_Leave_Marks(u)) {
				_MassGrid.Add_Vehicle(sx, sy, static_cast<float>(pos.X), static_cast<float>(pos.Y), static_cast<float>(pos.Z),
					surf.R, surf.G, surf.B, surf.AlphaScale * LD::WALKER_K, surf.IsSnow);
			}
			PendingDustUnit item{};
			item.Unit = u;
			item.Pos = pos;
			item.Sx = sx;
			item.Sy = sy;
			item.Speed = speed;
			item.IsWalker = true;
			item.Surf = surf;
			_Pending.push_back(item);
			continue;
		}

		if (!dry || u->IsOnBridge || u->HeightAGL > 16 || speed > CELL_LEPTON) {
			continue;
		}
		bool const under = (u->In_Which_Layer() == LAYER_UNDERGROUND);
		if (ShaderFX::Is_Underground_Or_Buried(under, u->HeightAGL)) {
			continue;
		}
		if (u->Locomotion == nullptr || !UnitLamps::On_Surface(u->Class != nullptr && u->Class->IsSubterranean, under, u->HeightAGL, u->Locomotion->Is_Surfacing())) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<UnitClass *>(u)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		VehicleDustMath::VehicleProfile const profile = Classify_Dust_Vehicle(*u);
		if (!profile.Eligible) {
			continue;
		}
		bool const moving_dust = (speed >= LD::MIN_SPEED);
		bool const pivot_dust = (!moving_dust && profile.CanPivotDust && std::abs(signed_turn) >= 2 && u->PrimaryFacing.Is_Rotating());
		if (!moving_dust && !pivot_dust) {
			continue;
		}
		VehicleDustMath::SurfaceStyle const surf = Dust_Surface(pos);
		if (!surf.Emits || !Visible(pos)) {
			continue;
		}
		if (moving_dust) {
			_MassGrid.Add_Vehicle(sx, sy, static_cast<float>(pos.X), static_cast<float>(pos.Y), static_cast<float>(pos.Z),
				surf.R, surf.G, surf.B, surf.AlphaScale * profile.Strength, surf.IsSnow);
		}
		PendingDustUnit item{};
		item.Unit = u;
		item.Pos = pos;
		item.Veer = static_cast<short>(static_cast<unsigned short>(drawn_heading - true_heading));
		item.Sx = sx;
		item.Sy = sy;
		item.Speed = speed;
		item.SignedTurn = signed_turn;
		item.Pivoting = pivot_dust;
		item.Profile = profile;
		item.Surf = surf;
		_Pending.push_back(item);
	}

	for (PendingDustUnit const & item : _Pending) {
		UnitClass const * u = item.Unit;
		DirType body = u->Travel_Facing();
		if (item.Veer != 0) {
			body = DirType(static_cast<int>(static_cast<unsigned short>(body.As_Int() + item.Veer)));
		}
		DirType const aft(static_cast<Dir256>((static_cast<int>(body.As_Dir256()) + 128) & 0xFF));
		Coord const aft_pt = Move_Coord(item.Pos, aft, 128);
		float ax = item.Sx, ay = item.Sy;
		Project(aft_pt, ax, ay);
		float aft_sx = ax - item.Sx;
		float aft_sy = ay - item.Sy;
		float const aft_len = std::sqrt(aft_sx * aft_sx + aft_sy * aft_sy);
		if (aft_len > 0.001f) {
			aft_sx /= aft_len;
			aft_sy /= aft_len;
		}
		bool is_perimeter = true;
		int const density = _MassGrid.Query_Vehicle_Neighborhood(item.Sx, item.Sy, aft_sx, aft_sy, is_perimeter);
		unsigned const tick_seed = static_cast<unsigned>(u->ID) * 2654435761u ^ static_cast<unsigned>(Frame) * 131u;
		VehicleDustMath::MassResponse const mass = VehicleDustMath::Evaluate_Massing(
			density, is_perimeter, ShaderFX::Hash(tick_seed, 17u));

		if (item.IsWalker) {
			Walker_Dust(*u, item.Pos, item.Speed, _UnitTracks[u->ID], dry, item.Surf, mass);
			continue;
		}

		int const emit_every = item.Pivoting ? 4 : LD::EMIT_EVERY;
		if (((Frame + u->ID) % emit_every) != 0 || !mass.EmitPuff) {
			continue;
		}

		int m_back = 0, m_side = 0;
		bool m_single = false;
		float m_width = 1.0f;
		bool const have_3d = Vehicle3D::Dust_Contact(*u, u->IsReverseDriving, m_back, m_side, m_single, m_width);
		TrackGauge const gauge = GroundMarkSystem::Track_Gauge(u);
		int const side = ((Frame / emit_every) + u->ID) & 1;
		int const max_size = (u->Class != nullptr) ? u->Class->MaxSize : 0;
		VehicleDustMath::EmitterOffsets const emit = VehicleDustMath::Emitter_Layout(
			gauge.Left, gauge.Right, max_size, side);

		Coord spawn = Move_Coord(item.Pos, aft, have_3d ? m_back : static_cast<int>(std::lround(emit.BackLeptons)));
		float lat_lpt = have_3d ? (m_single ? 0.0f : (side ? float(m_side) : -float(m_side))) : emit.LateralLeptons;
		if ((have_3d && m_single) || (!have_3d && emit.SingleStream)) {
			lat_lpt += (ShaderFX::Hash(tick_seed, 5u) - 0.5f) * 8.0f;
		}
		if (std::fabs(lat_lpt) >= 1.0f) {
			DirType const lat_dir(static_cast<Dir256>((static_cast<int>(body.As_Dir256()) + (lat_lpt >= 0.0f ? 64 : 192)) & 0xFF));
			spawn = Move_Coord(spawn, lat_dir, static_cast<int>(std::lround(std::fabs(lat_lpt))));
		}
		spawn.Z = Map.Get_Height_GL(spawn);

		VehicleDustMath::SlipBoost const slip = item.Pivoting
			? VehicleDustMath::SlipBoost{ 1.0f, 18.0f, side ? 1 : -1 }
			: VehicleDustMath::Slip_Response(item.SignedTurn, item.Speed, LD::MIN_SPEED);

		float vx = 0.0f;
		float vy = 0.0f;
		if (slip.OutwardSpeedLpt > 0.01f && slip.OutwardSign != 0) {
			DirType const out_dir(static_cast<Dir256>((static_cast<int>(body.As_Dir256()) + (slip.OutwardSign > 0 ? 64 : 192)) & 0xFF));
			Coord const delta = Move_Coord(Coord(0, 0, 0), out_dir, static_cast<int>(std::lround(slip.OutwardSpeedLpt)));
			vx = static_cast<float>(delta.X);
			vy = static_cast<float>(delta.Y);
		}

		float const speed_k = item.Pivoting
			? VehicleDustMath::PIVOT_K
			: item.Profile.Strength * std::clamp((item.Speed - LD::MIN_SPEED) / (LD::FULL_SPEED - LD::MIN_SPEED), 0.18f, 1.0f);

		DustPuff & p = _Dust[_DustHead];
		_DustHead = (_DustHead + 1) % LD::POOL;
		p.At = spawn;
		p.Vx = vx;
		p.Vy = vy;
		p.Frame = Frame;
		p.Seed = tick_seed;
		p.K = std::min(1.25f, speed_k * slip.StrengthMul);
		p.Scale = (have_3d ? m_width : 1.0f) * mass.SizeScale * (slip.StrengthMul > 1.05f ? (0.95f + 0.12f * slip.StrengthMul) : 1.0f);
		p.LifeS = item.Pivoting ? 0.65f : 0.0f;
		p.R = item.Surf.R;
		p.G = item.Surf.G;
		p.B = item.Surf.B;
		p.AlphaK = item.Surf.AlphaScale * mass.AlphaScale;
		p.LoftScale = (item.Pivoting ? 0.45f : item.Profile.LoftScale) * mass.LoftScale;
		p.Used = true;
	}

	if (dry) {
		for (int by = 0; by < VehicleDustMath::MassGrid::ROWS; ++by) {
			for (int bx = 0; bx < VehicleDustMath::MassGrid::COLS; ++bx) {
				VehicleDustMath::MassGrid::Bucket const & cell = _MassGrid.Cells[by][bx];
				if (cell.Vehicles < 3 || ((Frame + bx * 7 + by * 13) % 4) != 0) {
					continue;
				}
				float const inv = 1.0f / static_cast<float>(cell.Vehicles);
				unsigned const vseed = static_cast<unsigned>(bx * 73856093u) ^ static_cast<unsigned>(by * 19349663u) ^ static_cast<unsigned>(Frame * 83492791u);
				Coord centre(
					static_cast<int>(std::lround(cell.SumX * inv + (ShaderFX::Hash(vseed, 1u) - 0.5f) * 96.0f)),
					static_cast<int>(std::lround(cell.SumY * inv + (ShaderFX::Hash(vseed, 2u) - 0.5f) * 96.0f)),
					0);
				if (!Map.In_Radar(centre.As_Cell()) || !Visible(centre)) {
					continue;
				}
				centre.Z = Map.Get_Height_GL(centre);
				ConvoyVeil & v = _ConvoyVeils[_ConvoyVeilHead];
				_ConvoyVeilHead = (_ConvoyVeilHead + 1) % LD::CONVOY_POOL;
				v.At = centre;
				v.Frame = Frame;
				v.Seed = vseed;
				v.Strength = VehicleDustMath::Convoy_Veil_Strength(static_cast<int>(cell.Vehicles));
				v.R = cell.SumR * inv;
				v.G = cell.SumG * inv;
				v.B = cell.SumB * inv;
				v.AlphaK = std::clamp(cell.SumAlpha * inv, 0.25f, 1.15f);
				v.Used = true;
			}
		}
	}

	for (auto it = _UnitTracks.begin(); it != _UnitTracks.end(); ) {
		if (it->second.Seen != Frame) {
			it = _UnitTracks.erase(it);
		} else {
			++it;
		}
	}
	Burrow_Sweep();
	Track_Feet();
}


void Draw_Dust(float now, float alpha)
{
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	float tint[3];
	float shade[3];
	IonStormClass::Render_Night_Tint(tint);
	NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, shade);
	GpuSunState sun;
	bool const sun_on = GpuSprite_Get_Sun(sun);
	float const sun_rgb[3] = {
		sun_on ? sun.Rgb[0] : 1.0f,
		sun_on ? sun.Rgb[1] : 1.0f,
		sun_on ? sun.Rgb[2] : 1.0f
	};
	float const view_w = static_cast<float>(TacticalRect.Width);
	float const view_h = static_cast<float>(TacticalRect.Height);
	float const tps = static_cast<float>(TICKS_PER_SECOND);

	// Shared ground-layer convoy dust veil under massed vehicle columns (never covers unit hulls).
	int veils_drawn = 0;
	float const veil_life = VehicleDustMath::CONVOY_VEIL_LIFE_S * tps;
	for (int n = 0; n < LD::CONVOY_POOL && veils_drawn < LD::CONVOY_MAX_DRAWN; ++n) {
		int const idx = VehicleDustMath::Ring_Newest_Index(_ConvoyVeilHead, LD::CONVOY_POOL, n);
		ConvoyVeil & v = _ConvoyVeils[idx];
		if (!v.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - v.Frame) + alpha;
		if (age < 0.0f) {
			continue;
		}
		if (age >= veil_life) {
			v.Used = false;
			continue;
		}
		float const u = age / veil_life;
		float const ts = age / tps;
		float const h1 = ShaderFX::Hash(v.Seed, 3u);
		Coord at = v.At;
		at.X += static_cast<int>(east * LD::WIND * 1.15f * ts + (h1 - 0.5f) * 32.0f * u);
		at.Y += static_cast<int>(-north * LD::WIND * 1.15f * ts + (ShaderFX::Hash(v.Seed, 4u) - 0.5f) * 32.0f * u);
		Cell const cell = at.As_Cell();
		if (!Map.In_Radar(cell) || !Visible(at)) {
			continue;
		}
		at.Z = Map.Get_Height_GL(at);
		float x = 0.0f, y = 0.0f;
		Project(at, x, y);
		float const rad = VehicleDustMath::CONVOY_VEIL_R0_PX
			+ (VehicleDustMath::CONVOY_VEIL_R1_PX - VehicleDustMath::CONVOY_VEIL_R0_PX) * (1.0f - (1.0f - u) * (1.0f - u));
		if (!VehicleDustMath::In_View_Margin(x, y, view_w, view_h, rad)) {
			continue;
		}
		float const cell_shade = static_cast<float>(GpuTerrain_Cell_Shade(Map[cell])) / 127.0f;
		float const base_rgb[3] = { v.R, v.G, v.B };
		VehicleDustMath::ShadedDust const lit = VehicleDustMath::Shade_Lit_Dust(base_rgb, shade, sun_on, sun_rgb, cell_shade);
		float const fade = (1.0f - u) * std::min(1.0f, u / 0.16f);
		GpuCfxShape s;
		s.List = GPU_CFX_GROUND;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_PUFF;
		s.Seed = h1;
		s.Age = u;
		s.Time = now;
		s.R = lit.R;
		s.G = lit.G;
		s.B = lit.B;
		s.A = VehicleDustMath::CONVOY_VEIL_A * v.Strength * v.AlphaK * fade * lit.AlphaMul;
		s.P[0] = rad;
		s.P[2] = 0.78f;
		GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.52f, Ground_Depth(at, 3.0f));
		veils_drawn++;
	}

	int drawn = 0;
	for (int n = 0; n < LD::POOL && drawn < LD::MAX_DRAWN; n++) {
		int const i = VehicleDustMath::Ring_Newest_Index(_DustHead, LD::POOL, n);
		DustPuff & p = _Dust[i];
		if (!p.Used) {
			continue;
		}
		float const life = (p.LifeS > 0.0f ? p.LifeS : LD::LIFE_S) * tps;
		float const age = static_cast<float>(Frame - p.Frame) + alpha;
		if (age < 0.0f) {
			continue;
		}
		if (age >= life) {
			p.Used = false;
			continue;
		}
		float const u = age / life;
		float const ts = age / tps;
		float const h1 = ShaderFX::Hash(p.Seed, 3u);
		float const burst_u = 1.0f - (1.0f - u) * (1.0f - u);
		float const scale = (p.Scale > 0.0f) ? p.Scale : 1.0f;
		float const loft_k = (p.LoftScale > 0.0f) ? p.LoftScale : 1.0f;
		Coord at = p.At;
		at.X += static_cast<int>(east * LD::WIND * ts + p.Vx * burst_u + (h1 - 0.5f) * 20.0f * u);
		at.Y += static_cast<int>(-north * LD::WIND * ts + p.Vy * burst_u + (ShaderFX::Hash(p.Seed, 4u) - 0.5f) * 20.0f * u);
		at.Z += static_cast<int>((p.LifeS > 0.0f ? LD::WALKER_LOFT : 10.0f * loft_k) * (0.7f + 0.5f * scale) * u);
		Cell const cell = at.As_Cell();
		if (!Map.In_Radar(cell) || !Visible(at)) {
			continue;
		}
		float x = 0.0f, y = 0.0f;
		Project(at, x, y);
		float const rad = (LD::R0_PX + (LD::R1_PX - LD::R0_PX) * (1.0f - (1.0f - u) * (1.0f - u))) * (0.7f + 0.3f * p.K) * scale;
		if (!VehicleDustMath::In_View_Margin(x, y, view_w, view_h, rad)) {
			continue;
		}
		float const cell_shade = static_cast<float>(GpuTerrain_Cell_Shade(Map[cell])) / 127.0f;
		float const base_rgb[3] = { p.R, p.G, p.B };
		VehicleDustMath::ShadedDust const lit = VehicleDustMath::Shade_Lit_Dust(base_rgb, shade, sun_on, sun_rgb, cell_shade);
		float const alpha_k = (p.AlphaK > 0.0f) ? p.AlphaK : 1.0f;
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_PUFF;
		s.Seed = h1;
		s.Age = u;
		s.Time = now;
		s.R = lit.R;
		s.G = lit.G;
		s.B = lit.B;
		s.A = LD::A * p.K * (1.0f - u) * std::min(1.0f, u / 0.1f) * alpha_k * lit.AlphaMul;
		s.P[0] = rad;
		s.P[2] = 0.7f;
		GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.6f, Ground_Depth_Row(at, 4.0f, y));
		drawn++;
	}
}


/*
 * ---- Dropships (aircraft types with IsDropship) ---------------------------------------------
 * Render-side tracker of each ship's height and speed once per game frame (it also leaves the
 * vapour puffs and the touchdown and lift-off bursts), then pure functions of those and of the
 * event ages. Nothing here writes game state or draws a simulation random number.
 */
namespace LDS = ShaderFxLook::Dropship;

struct DropTrack
{
	Coord Prev;
	Coord Curr;
	int PrevH;
	int CurrH;
	int Seen;
	int LandFrame;		// Game frame of the last touchdown.
	float Speed;		// Leptons per game frame over the ground.
	float Vz;			// Leptons of height per game frame (climb positive).
	float Thrust;		// Engine thrust 0..1, spooling.
};

std::unordered_map<int, DropTrack> _Drops;
int _DropFrame = -1;

struct DropPuff
{
	Coord At;
	int Frame;
	unsigned Seed;
	float K;			// Strength 0..1 (thrust) and size.
	float Blow;			// Leptons the jets push it down.
	int Floor;			// Height it is not pushed below.
	bool Used;
};

DropPuff _DropPuffs[LDS::POOL];
int _DropPuffHead = 0;

struct DropBlast
{
	Coord At;			// On the ground under the ship.
	int Frame;
	unsigned Seed;
	int Kind;			// 0 touchdown, 1 lift-off.
	bool Used;
};

DropBlast _DropBlasts[LDS::EVENTS];
int _DropBlastHead = 0;


bool Is_Dropship(AircraftClass const & a)
{
	return a.IsActive && !a.IsInLimbo && a.Class != nullptr && a.Class->IsDropship;
}


bool On_View(Coord const & c, float margin)
{
	float x, y;
	Project(c, x, y);
	return x > -margin && y > -margin && x < static_cast<float>(TacticalRect.Width) + margin && y < static_cast<float>(TacticalRect.Height) + margin;
}


DirType Dir_Plus(DirType const & d, int add)
{
	return DirType(static_cast<Dir256>((static_cast<int>(d.As_Dir256()) + add) & 0xFF));
}


// The two lift nozzles, port then starboard.
void Dship_Nozzles(Coord const & at, DirType const & body, Coord out[LDS::NOZZLE_COUNT])
{
	Coord const fore = Move_Coord(at, body, static_cast<int>(LDS::NOZZLE_FORE));
	Coord const aft = Move_Coord(at, Dir_Plus(body, 128), static_cast<int>(LDS::NOZZLE_AFT));
	out[0] = Move_Coord(fore, Dir_Plus(body, 192), static_cast<int>(LDS::NOZZLE_FORE_SIDE));
	out[1] = Move_Coord(fore, Dir_Plus(body, 64), static_cast<int>(LDS::NOZZLE_FORE_SIDE));
	out[2] = Move_Coord(aft, Dir_Plus(body, 192), static_cast<int>(LDS::NOZZLE_AFT_SIDE));
	out[3] = Move_Coord(aft, Dir_Plus(body, 64), static_cast<int>(LDS::NOZZLE_AFT_SIDE));
}


// Ground class under a point: 0 dust, 1 snow powder, 2 pavement, 3 water or shore, 4 off the map.
// strength is the land share of the dust (wet ground gives little).
int Dship_Surface(Coord const & at, float wet_cut, float & strength)
{
	strength = 1.0f;
	Cell const cell = at.As_Cell();
	if (!Map.In_Radar(cell)) {
		strength = 0.0f;
		return 4;
	}
	CellClass const & cc = Map[cell];
	if (cc.Land_Type() == LAND_WATER || cc.Is_Tile_With_Water()) {
		return 3;
	}
	int mode = 0;
	switch (cc.Land_Type()) {
		case LAND_ROAD:
		case LAND_RAILROAD:
			mode = 2;
			strength = LDS::PAVEMENT_K;
			break;
		case LAND_ROCK:
			strength = LDS::ROCK_K;
			break;
		case LAND_ICE:
			mode = 1;
			strength = LDS::ICE_K;
			break;
		default:
			break;
	}
	if (mode == 0 && Scen != nullptr && Scen->Theater == THEATER_SNOW) {
		mode = 1;
		strength = LDS::SNOW_K;
	}
	strength *= wet_cut;
	return mode;
}


float Dship_Wet_Cut(void)
{
	float wet = 0.0f, rain = 0.0f, snowfall = 0.0f, film = 0.0f;
	IonStormClass::Render_Surface_State(wet, rain, snowfall, film);
	return std::max(0.0f, 1.0f - wet * ShaderFxLook::Cushion::WET_CUT);
}


void Add_Drop_Puff(Coord const & at, int frame, unsigned seed, float k, float blow)
{
	DropPuff & p = _DropPuffs[_DropPuffHead];
	_DropPuffHead = (_DropPuffHead + 1) % LDS::POOL;
	p.At = at;
	p.Frame = frame;
	p.Seed = seed;
	p.K = k;
	p.Blow = blow;
	p.Floor = Map.Get_Height_GL(at) + static_cast<int>(LDS::FLOOR_LIFT);
	p.Used = true;
}


void Add_Drop_Blast(Coord const & ground, int kind, unsigned seed)
{
	DropBlast & e = _DropBlasts[_DropBlastHead];
	_DropBlastHead = (_DropBlastHead + 1) % LDS::EVENTS;
	e.At = ground;
	e.Frame = Frame;
	e.Seed = seed;
	e.Kind = kind;
	e.Used = true;
}


// Once per game frame (tolerating a few skipped between rendered frames): speed, climb, thrust,
// touchdowns and lift-offs, and the vapour puffs left at the nozzles along the path flown.
void Track_Dropships(void)
{
	if (Frame == _DropFrame) {
		return;
	}
	if (_DropFrame < 0 || Frame < _DropFrame || Frame - _DropFrame > 30) {
		_Drops.clear();
	}
	_DropFrame = Frame;
	for (int i = 0; i < Aircraft.Count(); i++) {
		AircraftClass const * a = Aircraft[i];
		if (a == nullptr || !Is_Dropship(*a)) {
			continue;
		}
		Coord const pos = a->Render_Coord();
		int const h = std::max(0, static_cast<int>(a->HeightAGL));
		auto found = _Drops.find(a->ID);
		if (found == _Drops.end() || Frame - found->second.Seen > 4) {
			DropTrack n;
			n.Prev = pos;
			n.Curr = pos;
			n.PrevH = h;
			n.CurrH = h;
			n.Seen = Frame;
			n.LandFrame = Frame - 100000;
			n.Speed = 0.0f;
			n.Vz = 0.0f;
			n.Thrust = (h > 0) ? 0.5f : 0.0f;
			_Drops[a->ID] = n;
			continue;
		}
		DropTrack & t = found->second;
		int const gap = std::max(1, Frame - t.Seen);
		t.Prev = t.Curr;
		t.PrevH = t.CurrH;
		t.Curr = pos;
		t.CurrH = h;
		t.Seen = Frame;
		Coord d = t.Curr - t.Prev;
		d.Z = 0;
		t.Speed = static_cast<float>(d.Length()) / static_cast<float>(gap);
		t.Vz = static_cast<float>(t.CurrH - t.PrevH) / static_cast<float>(gap);

		float target = 0.0f;
		if (h > 0) {
			float const k = std::clamp(t.Speed / LDS::FULL_SPEED, 0.0f, 1.0f);
			float const kc = std::clamp(t.Vz / LDS::CLIMB_FULL, 0.0f, 1.0f);
			float const kd = std::clamp(-t.Vz / LDS::DESCENT_FULL, 0.0f, 1.0f);
			target = std::min(1.0f, LDS::THRUST_BASE + LDS::THRUST_SPEED * k + LDS::THRUST_CLIMB * kc + LDS::THRUST_DESCENT * kd);
		}
		t.Thrust += std::clamp(target - t.Thrust, -LDS::SPOOL_DOWN * static_cast<float>(gap), LDS::SPOOL_UP * static_cast<float>(gap));

		bool const touched = (t.PrevH > 0 && t.CurrH <= 0);
		bool const lifted = (t.PrevH <= 0 && t.CurrH > 0);
		if (touched) {
			t.LandFrame = Frame;
		}
		bool const shown = (!MainWindow || Debug_Map || const_cast<AircraftClass *>(a)->Visual_Character() != VISUAL_HIDDEN)
			&& Visible(pos) && On_View(pos, LDS::VIEW_MARGIN_PX);
		if (!shown) {
			continue;
		}
		unsigned const id = static_cast<unsigned>(a->ID);
		if (touched || lifted) {
			Coord ground = pos;
			ground.Z = Map.Get_Height_GL(pos);
			Add_Drop_Blast(ground, lifted ? 1 : 0, id * 2654435761u ^ static_cast<unsigned>(Frame) * 97u);
		}
		if (h > 0 && t.Thrust >= LDS::THRUST_MIN) {
			Coord nz[LDS::NOZZLE_COUNT];
			AirJet::Body dbody;
			GpuMeshPose::Mat34 dframes[GpuMeshPose::VehicleParts::DUCTS_MAX];
			AirJet::Mouth dmouths[GpuMeshPose::VehicleParts::DUCTS_MAX];
			int const dcount = Vehicle3D::Shown_Ducts(*a, dbody, dframes, dmouths);
			if (dcount >= LDS::NOZZLE_COUNT) {
				for (int n = 0; n < LDS::NOZZLE_COUNT; ++n) {
					float wx = 0.0f, wy = 0.0f, wz = 0.0f;
					dframes[n].Transform_Point(dmouths[n].X, dmouths[n].Y, dmouths[n].Z, wx, wy, wz);
					nz[n] = Coord(pos.X + static_cast<int>(std::lround(wx / LEPTONS_TO_PX)),
						pos.Y - static_cast<int>(std::lround(wy / LEPTONS_TO_PX)),
						pos.Z + static_cast<int>(std::lround(wz / LEPTONS_TO_PX)));
				}
			} else {
				Dship_Nozzles(pos, a->SecondaryFacing.Current(), nz);
			}
			int const steps = std::min(gap, 4);
			float const blow = LDS::BLOW * (1.0f - LDS::BLOW_SPEED_CUT * std::clamp(t.Speed / LDS::FULL_SPEED, 0.0f, 1.0f));
			for (int step = steps - 1; step >= 0; step--) {
				int const f = Frame - step;
				if (((f + a->ID) % LDS::EMIT_EVERY) != 0) {
					continue;
				}
				float const frac = 1.0f - static_cast<float>(step) / static_cast<float>(gap);
				Coord const shift = Lerp(t.Prev, t.Curr, frac) - t.Curr;
				for (int n = 0; n < LDS::NOZZLE_COUNT; n++) {
					Coord at = nz[n];
					at.X += shift.X;
					at.Y += shift.Y;
					at.Z += shift.Z;
					Add_Drop_Puff(at, f, id * 2654435761u ^ static_cast<unsigned>(f) * 97u ^ static_cast<unsigned>(n) * 0x9E3779B9u, t.Thrust, blow);
				}
			}
		}
	}
	for (auto it = _Drops.begin(); it != _Drops.end(); ) {
		if (Frame - it->second.Seen > 4) {
			it = _Drops.erase(it);
		} else {
			++it;
		}
	}
}


// 0..1 of the downwash reaching the ground: grows as the ship comes down, full at touchdown, then dies away.
float Dship_Ground_Level(DropTrack const & t, int height, float alpha)
{
	if (height > 0) {
		float const near_ground = std::clamp(1.0f - static_cast<float>(height) / LDS::BLAST_H, 0.0f, 1.0f);
		return std::pow(near_ground, LDS::BLAST_POWER) * (0.6f + 0.4f * t.Thrust);
	}
	float const age = (static_cast<float>(Frame - t.LandFrame) + alpha) / (LDS::SETTLE_S * static_cast<float>(TICKS_PER_SECOND));
	if (age >= 1.0f) {
		return 0.0f;
	}
	return (1.0f - age) * (1.0f - age);
}


// The hover craft's dust shape (kind 16) under the ship, sized by how near the ground it is.
void Dship_Blast(unsigned id, Coord const & centre, float radius_px, float level, int mode, float land)
{
	namespace LC = ShaderFxLook::Cushion;
	int water_bits = 0;
	int level_bits = 0;
	if (mode == 3) {
		water_bits |= 256;
	}
	float const sample = radius_px / LEPTONS_TO_PX * 0.62f;
	auto const watery = [](CellClass const & cc) {
		return cc.Land_Type() == LAND_WATER || cc.Is_Tile_With_Water();
	};
	for (int k = 0; k < 8; k++) {
		float const a = static_cast<float>(k) * 0.78539816f;
		float const c = std::cos(a);
		float const s = std::sin(a);
		Coord p = centre;
		p.X += static_cast<int>((c + s) * sample * 0.70710678f);
		p.Y += static_cast<int>((s - c) * sample * 0.70710678f);
		Cell const pc = p.As_Cell();
		if (!Map.In_Radar(pc)) {
			continue;
		}
		if (watery(Map[pc])) {
			water_bits |= (1 << k);
		}
		if (std::abs(Map.Get_Height_GL(p) - centre.Z) <= static_cast<int>(LDS::LEVEL_TOLERANCE)) {
			level_bits |= (1 << k);
		}
	}
	float x, y;
	Project(centre, x, y);
	GpuCfxShape s;
	s.List = GPU_CFX_GROUND;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_CUSHION;
	s.Seed = ShaderFX::Hash(id, 17u);
	s.Time = Clock();
	bool const snow = (mode == 1);
	s.R = snow ? LC::SNOW_R : LC::LAND_R;
	s.G = snow ? LC::SNOW_G : LC::LAND_G;
	s.B = snow ? LC::SNOW_B : LC::LAND_B;
	s.A = ((mode == 3) ? LC::A_WATER : LDS::DUST_A) * level;
	s.P[0] = 0.0f;
	s.P[1] = std::min(land, 1.0f);
	s.P[2] = static_cast<float>(water_bits);
	s.P[3] = static_cast<float>(level_bits);
	s.P[4] = static_cast<float>((mode == 3) ? 0 : std::min(mode, 2)) * 10.0f;
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, radius_px, radius_px * 0.5f, Ground_Depth(centre, LC::DEPTH_MARGIN));
}


void Draw_Dropships(float now, float alpha)
{
	Track_Dropships();
	float const wet_cut = Dship_Wet_Cut();
	int full = 0;
	for (int i = 0; i < Aircraft.Count(); i++) {
		AircraftClass const * a = Aircraft[i];
		if (a == nullptr || !Is_Dropship(*a)) {
			continue;
		}
		auto found = _Drops.find(a->ID);
		if (found == _Drops.end()) {
			continue;
		}
		DropTrack const & t = found->second;
		if (MainWindow && !Debug_Map && const_cast<AircraftClass *>(a)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		Coord const at = Draw_Position(a);
		if (!Visible(at) || !On_View(at, LDS::VIEW_MARGIN_PX)) {
			continue;
		}
		bool const detailed = (full < LDS::MAX_SHIPS);
		full++;
		unsigned const id = static_cast<unsigned>(a->ID);
		int const height = std::max(0, static_cast<int>(a->HeightAGL));
		float const k = std::clamp(t.Speed / LDS::FULL_SPEED, 0.0f, 1.0f);
		float const kc = std::clamp(t.Vz / LDS::CLIMB_FULL, 0.0f, 1.0f);
		float const kd = std::clamp(-t.Vz / LDS::DESCENT_FULL, 0.0f, 1.0f);
		float const thrust = std::clamp(t.Thrust, 0.0f, 1.0f);

		// Ground blast: larger and stronger as the ship comes down, strongest at touchdown, settling after.
		Coord centre = at;
		centre.Z = Map.Get_Height_GL(at);
		float const level = Dship_Ground_Level(t, height, alpha);
		float blast_r = LDS::DUST_R_MIN_PX;
		if (level > 0.02f) {
			float land = 1.0f;
			int const mode = Dship_Surface(centre, wet_cut, land);
			blast_r = LDS::DUST_R_MIN_PX + (LDS::DUST_R_MAX_PX - LDS::DUST_R_MIN_PX) * std::sqrt(level);
			if (mode != 4 && (mode == 3 || land > 0.01f)) {
				Dship_Blast(id, centre, blast_r, level, mode, land);
			}
			if (mode == 3) {
				WaterDisp::Press(0x20000000u | id, static_cast<float>(centre.X) / CELL_LEPTON_W, static_cast<float>(centre.Y) / CELL_LEPTON_H,
					std::min(blast_r / 60.0f, 2.2f), 1.6f * level);
			}
			if (detailed && mode == 2 && height < LDS::SHIMMER_GROUND_H) {
				Shimmer(centre, 4.0f, blast_r * 0.6f, blast_r * 0.3f, LDS::SHIMMER_PX * level, id + 311u);
			}
		}
		if (detailed && height > 0 && height < LDS::SHIMMER_GROUND_H && level > 0.15f) {
			Shimmer(centre, 4.0f, blast_r * 0.55f, blast_r * 0.28f, ShaderFxLook::Heat::ENGINE_PX * 1.4f * level, id + 313u);
		}

		if (thrust <= 0.05f) {
			continue;
		}
		// Plumes: pointing down while hovering, leaning aft with speed, longer and hotter climbing or braking.
		float const near_ground = 0.35f + 0.65f * std::clamp(static_cast<float>(height) / 300.0f, 0.0f, 1.0f);
		float const jlen = (LDS::JET_HOVER_PX + LDS::JET_SPEED_PX * k + LDS::JET_CLIMB_PX * kc + LDS::JET_DESCENT_PX * kd) * (0.35f + 0.65f * thrust) * near_ground;
		float const ja = std::min(1.0f, LDS::JET_A * (0.35f + 0.9f * thrust)) * near_ground;
		AirPose const & pose = Air_Pose(*a, at);
		for (int n = 0; n < pose.Ducts; n++) {
			GpuCfxShape j;
			j.List = GPU_CFX_LIGHT;
			j.Blend = GPU_CFX_SCREEN;
			j.Kind = GPU_CFX_JET;
			j.Seed = ShaderFX::Hash(id, 90u + static_cast<unsigned>(n));
			j.Time = now;
			j.R = LDS::JET_R;
			j.G = LDS::JET_G;
			j.B = LDS::JET_B;
			j.A = ja;
			j.P[0] = jlen;
			j.P[1] = LDS::JET_HALF_W_PX;
			// Heat shimmer under each engine, and behind it once the ship is moving.
			Draw_Air_Jet(pose, n, j, LDS::AFT_TILT * k, at, LDS::SHIMMER_RX_PX, LDS::SHIMMER_RY_PX,
				detailed ? LDS::SHIMMER_PX * (0.5f + 0.5f * thrust) : 0.0f, id * 8u + static_cast<unsigned>(n));
			if (detailed && k > 0.15f) {
				float behind[3];
				AirJet::Behind(pose.Body, pose.Frames[n], pose.Mouths[n], behind);
				for (int m = 0; m < 3; m++) {
					behind[m] -= pose.Body.Hull.M[m * 4] * LDS::SHIMMER_AFT_LEPTONS * LEPTONS_TO_PX;
				}
				float bx = 0.0f;
				float by = 0.0f;
				AirJet::On_Screen(behind, bx, by);
				Shimmer_On(at, pose.Body.X + bx, pose.Body.Y + by, AirJet::Offset(pose.Body, behind), 0.0f, LDS::SHIMMER_RX_PX, LDS::SHIMMER_RY_PX * 0.8f,
					LDS::SHIMMER_PX * 0.7f * k * thrust, id * 8u + 4u + static_cast<unsigned>(n));
			}
		}
	}
}


// The vapour left at the nozzles: hot and glowing at birth, then a widening grey-blue vapour that rises a little,
// spreads and drifts with the wind for LIFE_S seconds. Newest first, so a crowded sky drops the oldest.
void Draw_Drop_Vapour(float now, float alpha)
{
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	float tint[3];
	float shade[3];
	IonStormClass::Render_Night_Tint(tint);
	NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, shade);
	float const night_a = NightShade::Alpha(NightShade::Luma(shade));
	float const tps = static_cast<float>(TICKS_PER_SECOND);
	float const life = LDS::LIFE_S * tps;
	int drawn = 0;
	int glows = 0;
	for (int n = 0; n < LDS::POOL && drawn < LDS::MAX_DRAWN; n++) {
		DropPuff & p = _DropPuffs[(_DropPuffHead + LDS::POOL - 1 - n) % LDS::POOL];
		if (!p.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - p.Frame) + alpha;
		if (age < 0.0f) {
			continue;
		}
		if (age >= life) {
			p.Used = false;
			continue;
		}
		float const u = age / life;
		float const ts = age / tps;
		float const h1 = ShaderFX::Hash(p.Seed, 3u);
		float const h2 = ShaderFX::Hash(p.Seed, 4u);
		float const h3 = ShaderFX::Hash(p.Seed, 5u);
		float const spread = LDS::DIFFUSE * std::sqrt(u);
		Coord at = p.At;
		at.X += static_cast<int>(east * LDS::WIND * ts + (h1 - 0.5f) * 2.0f * spread);
		at.Y += static_cast<int>(-north * LDS::WIND * ts + (h2 - 0.5f) * 2.0f * spread);
		at.Z = std::max(at.Z - static_cast<int>(p.Blow * (1.0f - std::exp(-age / LDS::BLOW_FRAMES))), p.Floor);
		at.Z += static_cast<int>(LDS::RISE * (1.0f - std::exp(-ts * 1.2f)) / 1.2f * (0.6f + 0.8f * h3));
		if (!Visible(at)) {
			continue;
		}
		float x, y;
		Project(at, x, y);
		float const rad = (LDS::R0_PX + (LDS::R1_PX - LDS::R0_PX) * (1.0f - (1.0f - u) * (1.0f - u))) * (0.7f + 0.5f * p.K) * (0.85f + 0.3f * h3);
		if (x < -rad || y < -rad || x > static_cast<float>(TacticalRect.Width) + rad || y > static_cast<float>(TacticalRect.Height) + rad) {
			continue;
		}
		float const hot = std::clamp(1.0f - u / LDS::HOT_FRAC, 0.0f, 1.0f);
		float const fade = std::pow(1.0f - u, 1.5f) * std::min(1.0f, u / 0.05f);
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_PUFF;
		s.Seed = h1;
		s.Age = u;
		s.Time = now;
		s.R = LDS::COOL_R * shade[0] + (LDS::HOT_R - LDS::COOL_R * shade[0]) * hot;
		s.G = LDS::COOL_G * shade[1] + (LDS::HOT_G - LDS::COOL_G * shade[1]) * hot;
		s.B = LDS::COOL_B * shade[2] + (LDS::HOT_B - LDS::COOL_B * shade[2]) * hot;
		s.A = LDS::A * (0.5f + 0.5f * p.K) * fade * (night_a + (1.0f - night_a) * hot);
		s.P[0] = rad;
		s.P[2] = 0.62f;
		s.P[3] = 0.0f;
		GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.85f, Depth(at, 6.0f));
		drawn++;
		if (LDS::HOT_A > 0.0f && hot > 0.05f && glows < LDS::MAX_GLOWS) {
			GpuCfxShape g = s;
			g.List = GPU_CFX_LIGHT;
			g.Blend = GPU_CFX_SCREEN;
			g.Kind = GPU_CFX_GLOW;
			g.R = LDS::HOT_R;
			g.G = LDS::HOT_G;
			g.B = LDS::HOT_B;
			g.A = LDS::HOT_A * hot * hot * (0.5f + 0.5f * p.K);
			g.P[1] = 1.6f;
			float const gr = rad * 0.6f;
			GpuCfx_Box(g, x + 0.5f, y + 0.5f, gr, gr, Depth(at, 4.0f));
			glows++;
		}
	}
}


// Touchdown and lift-off: a ring of dust (snow powder, spray on water, little on pavement) thrown along the ground
// from under the ship, and a few billows that rise and spread. Pure functions of the event's age.
void Draw_Drop_Blasts(float now, float alpha)
{
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	float tint[3];
	float night_shade[3];
	IonStormClass::Render_Night_Tint(tint);
	NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, night_shade);
	float const night_luma = NightShade::Luma(night_shade);
	float const night_a = NightShade::Alpha(night_luma);
	float const water_shade = VehicleDustMath::Water_Night_Shade(night_luma, night_luma);
	float const wet_cut = Dship_Wet_Cut();
	float const tps = static_cast<float>(TICKS_PER_SECOND);
	namespace LC = ShaderFxLook::Cushion;
	for (int i = 0; i < LDS::EVENTS; i++) {
		DropBlast & e = _DropBlasts[i];
		if (!e.Used) {
			continue;
		}
		bool const lift = (e.Kind == 1);
		float const life = (lift ? LDS::LIFT_S : LDS::TOUCH_S) * tps;
		float const age = static_cast<float>(Frame - e.Frame) + alpha;
		if (age < 0.0f) {
			continue;
		}
		if (age >= life) {
			e.Used = false;
			continue;
		}
		float const size = lift ? LDS::LIFT_K : 1.0f;
		float const reach = LDS::BURST_LEPTONS * size;
		if (!Visible(e.At) || !On_View(e.At, reach * LEPTONS_TO_PX * 1.4f + 60.0f)) {
			continue;
		}
		float const u = age / life;
		float const ts = age / tps;
		float const out = reach * (1.0f - std::exp(-ts * LDS::PUSH_RATE));
		float const grow = 1.0f - (1.0f - u) * (1.0f - u);
		float const fade = std::pow(1.0f - u, 1.3f) * std::min(1.0f, u / 0.04f);
		float centre_land = 1.0f;
		int const centre_mode = Dship_Surface(e.At, wet_cut, centre_land);

		if (centre_mode == 3) {
			if (u < 0.4f) {
				WaterDisp::Impact(WaterDisp::Key(WaterDisp::TOUCHDOWN, e.Seed), static_cast<float>(e.At.X) / CELL_LEPTON_W, static_cast<float>(e.At.Y) / CELL_LEPTON_H,
					1.1f * size, 6.0f * size, 0.5f);
			}
			// Water: two pressure rings run out over the surface.
			for (int r = 0; r < 2; r++) {
				float const rt = ts - 0.25f * static_cast<float>(r);
				if (rt <= 0.0f) {
					continue;
				}
				float const front = reach * (1.0f - std::exp(-rt * 2.0f)) * LEPTONS_TO_PX / 0.86f;
				GpuCfxShape s;
				s.List = GPU_CFX_GROUND;
				s.Blend = GPU_CFX_ALPHA;
				s.Kind = GPU_CFX_RING;
				s.Seed = ShaderFX::Hash(e.Seed, 200u + static_cast<unsigned>(r));
				s.Age = u;
				s.Time = now;
				s.R = 0.88f * water_shade;
				s.G = 0.95f * water_shade;
				s.B = 1.0f * water_shade;
				s.A = 0.5f * std::pow(1.0f - u, 1.5f) * (r == 0 ? 1.0f : 0.6f) * night_a;
				s.P[2] = 0.86f;
				s.P[3] = 0.13f;
				float sx, sy;
				Project(e.At, sx, sy);
				GpuCfx_Box(s, sx + 0.5f, sy + 0.5f, front, front * 0.5f, Ground_Depth(e.At, 3.0f));
			}
		}

		for (int n = 0; n < LDS::RING_PUFFS + LDS::BILLOWS; n++) {
			bool const billow = (n >= LDS::RING_PUFFS);
			float const h1 = ShaderFX::Hash(e.Seed, 10u + static_cast<unsigned>(n));
			float const h2 = ShaderFX::Hash(e.Seed, 40u + static_cast<unsigned>(n));
			float const h3 = ShaderFX::Hash(e.Seed, 70u + static_cast<unsigned>(n));
			float ang;
			float dist;
			if (billow) {
				ang = h1 * 6.2831853f;
				dist = reach * 0.22f * h2;
			} else {
				ang = (static_cast<float>(n) + (h1 - 0.5f) * 0.9f) * (6.2831853f / static_cast<float>(LDS::RING_PUFFS));
				dist = out * (0.8f + 0.4f * h2);
			}
			Coord g = e.At;
			g.X += static_cast<int>(std::cos(ang) * dist + east * LDS::WIND * ts);
			g.Y += static_cast<int>(std::sin(ang) * dist - north * LDS::WIND * ts);
			g.Z = Map.Get_Height_GL(g);
			if (std::abs(g.Z - e.At.Z) > static_cast<int>(LDS::LEVEL_TOLERANCE) || !Visible(g)) {
				continue;
			}
			float land = 1.0f;
			int const mode = Dship_Surface(g, wet_cut, land);
			if (mode == 4 || (mode != 3 && land <= 0.02f)) {
				continue;
			}
			Coord at = g;
			at.Z += static_cast<int>(billow ? 40.0f + LDS::BILLOW_RISE * grow * (0.6f + 0.4f * h3) : 25.0f + 80.0f * grow * h3);
			float x, y;
			Project(at, x, y);
			float rad = (LDS::BURST_R0_PX + (LDS::BURST_R1_PX - LDS::BURST_R0_PX) * grow) * size * (0.75f + 0.5f * h3);
			if (billow) {
				rad *= 1.4f;
			}
			if (mode == 2) {
				rad *= 0.7f;
			} else if (mode == 1) {
				rad *= 1.15f;
			}
			GpuCfxShape s;
			s.List = GPU_CFX_WORLD;
			s.Blend = GPU_CFX_ALPHA;
			s.Age = u;
			s.Time = now;
			s.Seed = h1;
			if (mode == 3) {
				if (billow) {
					continue;
				}
				s.Kind = GPU_CFX_SPRAY;
				s.R = 0.90f * water_shade;
				s.G = 0.96f * water_shade;
				s.B = 1.0f * water_shade;
				s.A = LDS::BURST_A * 1.2f * fade * night_a;
				s.P[2] = 0.8f;
			} else {
				s.Kind = GPU_CFX_PUFF;
				bool const snow = (mode == 1);
				float const shade = (mode == 2) ? 0.82f : 1.0f;
				s.R = (snow ? LC::SNOW_R : LC::LAND_R) * shade * night_shade[0];
				s.G = (snow ? LC::SNOW_G : LC::LAND_G) * shade * night_shade[1];
				s.B = (snow ? LC::SNOW_B : LC::LAND_B) * shade * night_shade[2];
				s.A = LDS::BURST_A * land * fade * (billow ? 0.8f : 1.0f) * night_a;
				s.P[0] = rad;
				s.P[2] = 0.7f;
			}
			GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.6f, Ground_Depth_Row(g, 4.0f, y));
		}
	}
}


// A soft light on the ground under each engine, strongest when the ship is low and the day is dark.
void Dropship_Lights(void)
{
	Track_Dropships();
	if (Scen == nullptr) {
		return;
	}
	float const ambient = std::clamp(static_cast<float>(Scen->CurrentAmbientLight) / 100.0f, 0.0f, 1.2f);
	float const dark = std::clamp((1.0f - ambient) / LDS::LIGHT_DARK_SPAN, 0.0f, 1.0f);
	float const level = LDS::LIGHT_DAY_FLOOR + (1.0f - LDS::LIGHT_DAY_FLOOR) * dark;
	int lit = 0;
	for (int i = 0; i < Aircraft.Count() && lit < LDS::LIGHT_SHIPS; i++) {
		AircraftClass const * a = Aircraft[i];
		if (a == nullptr || !Is_Dropship(*a)) {
			continue;
		}
		auto found = _Drops.find(a->ID);
		if (found == _Drops.end() || found->second.Thrust < 0.08f) {
			continue;
		}
		float const near_ground = std::clamp(1.0f - static_cast<float>(a->HeightAGL) / LDS::LIGHT_H, 0.0f, 1.0f);
		if (near_ground < 0.03f) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<AircraftClass *>(a)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		Coord const at = Draw_Position(a);
		if (!Visible(at) || !On_View(at, LDS::VIEW_MARGIN_PX)) {
			continue;
		}
		lit++;
		Coord nz[LDS::NOZZLE_COUNT];
		Dship_Nozzles(at, a->SecondaryFacing.Current(), nz);
		float const strength = LDS::LIGHT_A * level * found->second.Thrust * (0.25f + 0.75f * near_ground);
		for (int n = 0; n < LDS::NOZZLE_COUNT; n++) {
			Coord p = nz[n];
			p.Z = Map.Get_Height_GL(p) + 60;
			GpuWorldLight w;
			w.Kind = GPU_LIGHT_POINT;
			w.X = static_cast<float>(p.X);
			w.Y = static_cast<float>(p.Y);
			w.Z = static_cast<float>(p.Z);
			w.Reach = static_cast<float>(CELL_LEPTON) * LDS::LIGHT_REACH_CELLS * (0.7f + 0.5f * near_ground);
			w.R = std::min(0.92f, LDS::LIGHT_R * strength);
			w.G = std::min(0.92f, LDS::LIGHT_G * strength);
			w.B = std::min(0.92f, LDS::LIGHT_B * strength);
			w.KZ = 1.0f;
			float sx = 0.0f;
			float sy = 0.0f;
			Project(p, sx, sy);
			w.ScreenX = sx;
			w.ScreenY = sy;
			w.ScreenR = w.Reach * LEPTONS_TO_PX;
			GpuLight_Add(GPU_LIGHT_FLASH, w);
		}
	}
}


void Soil_Colour(bool snow, float scale, float & r, float & g, float & b)
{
	r = (snow ? LD::SNOW_R : LD::R) * scale;
	g = (snow ? LD::SNOW_G : LD::G) * scale;
	b = (snow ? LD::SNOW_B : LD::B) * scale;
}


// Surface material classification & exposed subsoil / primary shard / dust colours at a burrow site (keys GPU_CFX_BURROW mat 0..4).
// Returns: 0 dirt/rough/rock, 1 grass sod, 2 sand, 3 snow crust, 4 Tiberium/crystal/swamp/mold.
int Burrow_Material(Coord const & at, float (&subsoil)[3], float (&shard_bright)[3], float (&dust)[3], float & dust_k)
{
	Cell const cell = at.As_Cell();
	bool const in_map = Map.In_Radar(cell);
	bool const snow = Snow_Ground(at);
	bool const tib_land = in_map && Map[cell].Land_Type() == LAND_TIBERIUM;
	int const gclass = in_map ? GpuTerrain_Ground_Class_At(cell.X, cell.Y) : GROUND_NONE;
	bool const is_sand = !snow && in_map && (gclass == GROUND_SAND || gclass == GROUND_LAT_SAND || GpuTerrain_Cell_Is_Sand(cell.X, cell.Y));
	bool const is_grass = !snow && (gclass == GROUND_GREEN || gclass == GROUND_LAT_GREEN);
	bool const is_tib = tib_land || (!snow && (gclass == GROUND_CRYSTAL || gclass == GROUND_SWAMP || gclass == GROUND_MOLD));

	int mat = 0;
	dust_k = 1.0f;
	if (snow) {
		mat = 3;
		// Cold grey-brown permafrost exposed inside the snow breach; bright blue-white snow chunks & crisp powder dust.
		subsoil[0] = 0.46f;
		subsoil[1] = 0.44f;
		subsoil[2] = 0.42f;
		shard_bright[0] = 0.84f;
		shard_bright[1] = 0.89f;
		shard_bright[2] = 0.96f;
		dust[0] = 0.90f;
		dust[1] = 0.94f;
		dust[2] = 0.99f;
		dust_k = 1.25f;
	} else if (is_tib) {
		mat = 4;
		subsoil[0] = 0.28f;
		subsoil[1] = 0.34f;
		subsoil[2] = 0.18f;
		shard_bright[0] = 0.34f;
		shard_bright[1] = 0.44f;
		shard_bright[2] = 0.22f;
		dust[0] = std::min(1.0f, (LD::R + (LK::TIB_R - LD::R) * LK::TIB_TINT) * 1.12f);
		dust[1] = std::min(1.0f, (LD::G + (LK::TIB_G - LD::G) * LK::TIB_TINT) * 1.12f);
		dust[2] = std::min(1.0f, (LD::B + (LK::TIB_B - LD::B) * LK::TIB_TINT) * 1.12f);
		dust_k = 0.90f;
	} else if (is_sand) {
		mat = 2;
		// Warm ochre-tan displaced sand; wide pale sand dust cloud.
		subsoil[0] = 0.66f;
		subsoil[1] = 0.56f;
		subsoil[2] = 0.38f;
		shard_bright[0] = 0.78f;
		shard_bright[1] = 0.68f;
		shard_bright[2] = 0.48f;
		dust[0] = std::min(1.0f, subsoil[0] * 1.22f);
		dust[1] = std::min(1.0f, subsoil[1] * 1.20f);
		dust[2] = std::min(1.0f, subsoil[2] * 1.16f);
		dust_k = 1.38f;
	} else if (is_grass) {
		mat = 1;
		// Moist dark loam under grass turf so peeled green sod contrasts crisply against torn earth.
		subsoil[0] = 0.32f;
		subsoil[1] = 0.24f;
		subsoil[2] = 0.16f;
		shard_bright[0] = 0.38f;
		shard_bright[1] = 0.36f;
		shard_bright[2] = 0.22f;
		dust[0] = LD::R * 0.96f;
		dust[1] = LD::G * 0.94f;
		dust[2] = LD::B * 0.88f;
		dust_k = 0.82f;
	} else {
		mat = 0;
		// Bare dirt / rough / rock: earthy brown subsoil and sunlit dry tan dust.
		subsoil[0] = LD::R * 0.80f;
		subsoil[1] = LD::G * 0.76f;
		subsoil[2] = LD::B * 0.70f;
		shard_bright[0] = LD::R * 0.96f;
		shard_bright[1] = LD::G * 0.92f;
		shard_bright[2] = LD::B * 0.84f;
		dust[0] = std::min(1.0f, LD::R * LK::DUST_LIGHTEN);
		dust[1] = std::min(1.0f, LD::G * LK::DUST_LIGHTEN);
		dust[2] = std::min(1.0f, LD::B * LK::DUST_LIGHTEN);
		dust_k = 1.12f;
	}

	// Match local terrain lighting (day/night/shadow/cell shade) while keeping airborne dust airy and legible.
	float shade = 1.0f;
	if (in_map) {
		shade = std::clamp(static_cast<float>(GpuTerrain_Cell_Shade(Map[cell])) / 127.0f, 0.28f, 1.28f);
	}
	float const dust_shade = std::clamp(shade, 0.28f, 1.25f);
	dust_k *= std::clamp(0.45f + 0.55f * shade, 0.45f, 1.0f);
	GpuSunState sun;
	float sr = 1.0f, sg = 1.0f, sb = 1.0f;
	if (GpuSprite_Get_Sun(sun)) {
		sr = sun.Rgb[0];
		sg = sun.Rgb[1];
		sb = sun.Rgb[2];
	}
	for (int c = 0; c < 3; ++c) {
		float const sun_c = (c == 0 ? sr : (c == 1 ? sg : sb));
		subsoil[c] = std::clamp(subsoil[c] * sun_c * shade, 0.0f, 1.0f);
		shard_bright[c] = std::clamp(shard_bright[c] * sun_c * shade, 0.0f, 1.0f);
		dust[c] = std::clamp(dust[c] * sun_c * dust_shade, 0.0f, 1.0f);
	}
	return mat;
}


// Sun azimuth angle in screen/ground-ellipse coordinates (x right, y down toward the viewer), radians.
float Burrow_Sun_Angle(void)
{
	GpuSunState sun;
	if (GpuSprite_Get_Sun(sun)) {
		return std::atan2(-sun.View[1], sun.View[0]);
	}
	Vector3 const l = VoxelLightSource;
	return std::atan2(static_cast<float>(-l.Y), static_cast<float>(l.X));
}


// The ground point 'px' pixels (along the ground) from 'from' in the world direction 'ang'.
Coord Ground_Offset(Coord const & from, float ang, float px)
{
	Coord c = from;
	float const leptons = px / LEPTONS_TO_PX;
	c.X += static_cast<int>(std::cos(ang) * leptons);
	c.Y += static_cast<int>(std::sin(ang) * leptons);
	c.Z = Map.Get_Height_GL(c);
	return c;
}


// World direction of a facing, radians in the ground axes Ground_Offset takes.
float Dir_Angle(int dir)
{
	Coord const v = Move_Coord(Coord(0, 0, 0), DirType(static_cast<Dir256>(dir & 0xFF)), 1024);
	return std::atan2(static_cast<float>(v.Y), static_cast<float>(v.X));
}


float Dig_Mix(float a, float b, float t)
{
	return a + (b - a) * t;
}


// How much of the earth a dig throws at s seconds into it: a dive starts gently and peaks as the nose goes in; a
// surfacing bursts at once and trickles on while the tail comes out.
float Dig_Profile(int kind, float s)
{
	if (kind == 0) {
		return std::min(1.0f, 0.35f + 1.3f * s) * ((s > 2.0f) ? std::exp(-(s - 2.0f) / 1.2f) : 1.0f);
	}
	return 0.25f + 0.75f * std::exp(-s / 0.9f);
}


// Gives a soil shape the frame's sun or moon: its direction in view axes (x right, y up the screen, z toward the viewer,
// from the world light through the isometric basis) in P[0], P[1], P[3], the day or night level in P[4], and its colour
// on the soil colour. Without the sun shading it takes the voxel light at full level, as the goo does.
void Soil_Light(GpuCfxShape & s)
{
	GpuSunState sun;
	float lv[3] = { 0.0f, 0.0f, 1.0f };
	float level = 1.0f;
	if (GpuSprite_Get_Sun(sun)) {
		lv[0] = sun.View[0];
		lv[1] = sun.View[1];
		lv[2] = sun.View[2];
		level = std::clamp(sun.Strength / std::max(Dev_Look(DEVLOOK_SUN), 0.01f), 0.35f, 1.0f);
		s.R *= sun.Rgb[0];
		s.G *= sun.Rgb[1];
		s.B *= sun.Rgb[2];
	} else {
		Vector3 const l = VoxelLightSource;
		float const ll = std::sqrt(l.X * l.X + l.Y * l.Y + l.Z * l.Z);
		if (ll >= 1.0e-4f) {
			lv[0] = static_cast<float>(l.X) / ll;
			lv[1] = static_cast<float>(l.Y) / ll;
			lv[2] = static_cast<float>(l.Z) / ll;
		}
	}
	s.P[0] = lv[0];
	s.P[1] = lv[1];
	s.P[3] = lv[2];
	s.P[4] = level;
}


// A puff of dust centred on the screen point (x, y).
void Soil_Puff(float x, float y, float rad, float a, float seed, float u, float const (&rgb)[3], float z, float now)
{
	GpuCfxShape s;
	s.List = GPU_CFX_WORLD;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_PUFF;
	s.Seed = seed;
	s.Age = u;
	s.Time = now;
	s.R = rgb[0];
	s.G = rgb[1];
	s.B = rgb[2];
	s.A = a;
	s.P[0] = rad;
	s.P[2] = 0.7f;
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.75f, z);
}


// One displaced real-terrain burrow collar quad (fs_cfx.sc kind 32): rear/ground pass (GPU_CFX_GROUND) or
// upturned south/front lip pass (GPU_CFX_WORLD, over the emerging/diving unit's lower hull).
void Burrow_Collar(
	float x,
	float y,
	float rad,
	float lift_px,
	float age,
	float hole_open,
	int mat,
	bool front_pass,
	float sun_ang,
	float plow_ang,
	float a,
	float seed,
	float const (&subsoil)[3],
	float z,
	float now)
{
	if (a <= 0.004f) {
		return;
	}
	float const ry = rad * 0.5f;
	float const top_pad = std::min(ry * 0.30f, lift_px + 4.0f);
	float const ly_top = -1.0f - (top_pad / std::max(ry, 1.0f));
	float const qx[4] = { x - rad, x + rad, x + rad, x - rad };
	float const qy[4] = { y - ry - top_pad, y - ry - top_pad, y + ry, y + ry };
	float const lx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
	float const ly[4] = { ly_top, ly_top, 1.0f, 1.0f };
	float const qz[4] = { z, z, z, z };
	GpuCfxShape s;
	s.List = front_pass ? GPU_CFX_WORLD : GPU_CFX_GROUND;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_BURROW;
	s.Seed = seed;
	s.Age = age;
	s.Time = now;
	s.R = subsoil[0];
	s.G = subsoil[1];
	s.B = subsoil[2];
	s.A = a;
	s.P[0] = lift_px;
	s.P[1] = hole_open;
	s.P[2] = static_cast<float>(mat) + (front_pass ? 8.0f : 0.0f);
	s.P[3] = sun_ang;
	s.P[4] = plow_ang;
	GpuCfx_Quad(s, qx, qy, lx, ly, qz);
}


// One angular two-toned tumbling crust shard or fine grit fleck (fs_cfx.sc kind 33): top face sampled from
// s_cfxGround at launch pixel (launch_x, launch_y), underside shaded from exposed subsoil.
// Optionally casts a subtle ground-plane drop shadow when airborne (lift > 2 px) to ground its 3D height.
void Burrow_Shard(
	float cx,
	float cy,
	float lift,
	float rc,
	float launch_x,
	float launch_y,
	bool grit,
	bool ground_list,
	float u_flight,
	float sun_ang,
	float spin_rad,
	float a,
	float seed,
	float const (&subsoil)[3],
	float z,
	float z_ground,
	float now)
{
	if (a <= 0.004f || rc <= 0.25f) {
		return;
	}
	// Soft ground-plane drop shadow directly beneath airborne crust slabs so they read as 3D debris above the map.
	if (!grit && !ground_list && lift > 2.0f && u_flight < 0.98f) {
		float const h_fade = std::clamp(1.0f - lift / 90.0f, 0.28f, 1.0f);
		float const sr = rc * (0.95f + 0.25f * (1.0f - h_fade));
		GpuCfxShape sh;
		sh.List = GPU_CFX_GROUND;
		sh.Blend = GPU_CFX_ALPHA;
		sh.Kind = GPU_CFX_STAIN;
		sh.Seed = seed;
		sh.Time = now;
		sh.R = 0.04f;
		sh.G = 0.04f;
		sh.B = 0.05f;
		sh.A = 0.34f * h_fade * a;
		sh.P[2] = 0.25f;
		GpuCfx_Box(sh, cx + 0.5f, cy + lift + 1.0f, sr, sr * 0.52f, z_ground - 0.6f);
	}
	GpuCfxShape cs;
	cs.List = ground_list ? GPU_CFX_GROUND : GPU_CFX_WORLD;
	cs.Blend = GPU_CFX_ALPHA;
	cs.Kind = GPU_CFX_CRUST_SHARD;
	cs.Seed = seed;
	cs.Age = u_flight;
	cs.Time = now;
	cs.R = subsoil[0];
	cs.G = subsoil[1];
	cs.B = subsoil[2];
	cs.A = a;
	cs.P[0] = launch_x;
	cs.P[1] = launch_y;
	cs.P[2] = grit ? 1.0f : 0.0f;
	cs.P[3] = sun_ang;
	cs.P[4] = spin_rad;
	GpuCfx_Box(cs, cx + 0.5f, cy + 0.5f, rc, rc * (grit ? 0.9f : 0.82f), z);
}


// Everything a dig displaces and throws up, as a pure function of its age: pre-breach ground heave dome,
// fractured upturned collar of real terrain (rear + hull-hugging front lip), angular two-toned crust shards
// with ground drop shadows, high-speed grit spray, cascading hull runoff, settled scar rubble, and rich dust/powder.
void Burrow_Site(DigEvent const & e, float ts, float te, bool open, float now)
{
	bool const surface = (e.Kind == 1);
	float const tps = static_cast<float>(TICKS_PER_SECOND);
	float const W = e.W;
	float const linger = surface ? LK::LINGER_SURFACE_S : LK::LINGER_DIVE_S;
	float const gone = open ? 1.0f : std::clamp((te + linger + LK::FADE_S - ts) / LK::FADE_S, 0.0f, 1.0f);
	float const slump = open ? 0.0f : std::clamp((ts - te) / std::max(linger * 0.55f, 0.5f), 0.0f, 1.0f);
	float const burrow_k = Dev_Look(DEVLOOK_BURROW);
	if (gone <= 0.004f || burrow_k <= 0.004f) {
		return;
	}

	Coord g = e.At;
	g.Z = Map.Get_Height_GL(e.At);
	float x, y;
	Project(g, x, y);
	float const zg = Ground_Depth(g, 3.0f);

	float subsoil[3];
	float shard_bright[3];
	float dust[3];
	float dust_mat_k = 1.0f;
	int const mat = Burrow_Material(g, subsoil, shard_bright, dust, dust_mat_k);
	bool const is_sand = (mat == 2);
	bool const is_snow = (mat == 3);
	float const seed = ShaderFX::Hash(e.Seed, 5u);
	float const fwd = Dir_Angle(e.Dir);
	float const sun_ang = Burrow_Sun_Angle();
	auto H = [&e](unsigned n) { return ShaderFX::Hash(e.Seed, n); };

	// Picks underside colour for a shard: on snow, 75% compressed white/blue-grey snow chunks, 25% permafrost mud.
	auto pick_shard_col = [&](float roll, float shade, float (&out)[3]) {
		float const * src = (is_snow ? (roll < 0.75f ? shard_bright : subsoil) : (roll < 0.35f ? shard_bright : subsoil));
		out[0] = std::min(1.0f, src[0] * shade);
		out[1] = std::min(1.0f, src[1] * shade);
		out[2] = std::min(1.0f, src[2] * shade);
	};

	// Dive directional plow azimuth in screen ground-ellipse axes; surfacing is radial (-100 disables plow bias).
	float plow_ang = -100.0f;
	if (!surface) {
		Coord const tip = Ground_Offset(g, fwd, W);
		float tx = x, ty = y;
		Project(tip, tx, ty);
		plow_ang = std::atan2((ty - y) * 2.0f, tx - x);
	}

	// Breach timeline: surfacing starts with an intact pre-breach heave dome until e.Breach; diving fractures at once.
	bool const breached = !surface || (e.Breach >= 0);
	float const breach_s = (surface && e.Breach >= 0) ? std::max(0.0f, static_cast<float>(e.Breach - e.Frame) / tps) : 0.0f;
	float const tb = breached ? std::max(0.0f, ts - breach_s) : 0.0f;
	float const teb = breached ? std::max(0.0f, te - breach_s) : 0.0f;

	// Collar shader phase: age 0..0.28 pre-breach heave swell, 0.28..1.0 torn upturned crust plates + spoil apron.
	float collar_age = 0.0f;
	float lift_px = 0.0f;
	float hole_open = 0.0f;
	if (!breached) {
		float const hr = std::clamp(ts / LK::HEAVE_RAMP_S, 0.0f, 1.0f);
		float const ease = 1.0f - (1.0f - hr) * (1.0f - hr);
		collar_age = 0.28f * ease;
		lift_px = W * LK::COLLAR_LIFT_HEAVE_K * ease * (1.0f - slump) * (is_sand ? 0.85f : 1.0f);
		hole_open = 0.0f;
	} else if (surface) {
		float const open_u = std::clamp(tb / LK::BREACH_OPEN_S, 0.0f, 1.0f);
		collar_age = 0.30f + 0.70f * (1.0f - (1.0f - open_u) * (1.0f - open_u));
		float const peak_lift = W * LK::COLLAR_LIFT_SURFACE_K * (is_sand ? 0.78f : 1.0f);
		float const rise = 0.55f + 0.45f * open_u;
		lift_px = peak_lift * rise * (1.0f - (1.0f - LK::COLLAR_SCAR_SHARE) * slump);
		hole_open = std::min(1.0f, tb / 0.14f);
		if (!open) {
			hole_open *= std::clamp(1.0f - (ts - te) / LK::SURFACE_HOLE_CLOSE_S, 0.0f, 1.0f);
		}
	} else {
		float const digin_s = (e.Sink >= 0) ? std::max(0.15f, static_cast<float>(e.Sink - e.Frame) / tps) : e.DigInS;
		float const dive_u = std::clamp(ts / std::max(digin_s, 0.25f), 0.0f, 1.0f);
		collar_age = 0.28f + 0.72f * (1.0f - (1.0f - dive_u) * (1.0f - dive_u));
		float const peak_lift = W * LK::COLLAR_LIFT_DIVE_K * (is_sand ? 0.80f : 1.0f);
		lift_px = peak_lift * (0.35f + 0.65f * dive_u) * (1.0f - (1.0f - LK::COLLAR_SCAR_SHARE) * slump);
		hole_open = std::min(1.0f, ts / 0.30f);
		if (!open) {
			hole_open *= std::clamp(1.0f - (ts - te) / LK::DIVE_HOLE_CLOSE_S, 0.0f, 1.0f);
		}
	}
	lift_px *= std::min(burrow_k, 1.35f);

	// 1. Displaced real-terrain crust collar: ground/rear pass + hull-hugging upturned south/front spoil lip.
	float const collar_rad = W * LK::COLLAR_K * (is_sand ? 1.08f : 1.0f);
	float const collar_a = std::min(1.0f, burrow_k) * std::min(1.0f, ts / 0.06f) * gone;
	Burrow_Collar(x + 0.5f, y + 0.5f, collar_rad, lift_px, collar_age, hole_open, mat, false, sun_ang, plow_ang, collar_a, seed, subsoil, zg - 0.5f, now);
	if (breached && hole_open > 0.03f && lift_px > 1.5f) {
		float const front_a = collar_a * std::clamp(hole_open * 1.5f, 0.0f, 1.0f);
		Burrow_Collar(x + 0.5f, y + 0.5f, collar_rad, lift_px, collar_age, hole_open, mat, true, sun_ang, plow_ang, front_a, seed, subsoil, zg - lift_px - 8.0f, now);
	}

	float const size_k = W / LK::W_DEFAULT_PX;

	// Pre-breach tremor: tiny hopping grit flecks & subtle powder wisps shaking off the swelling ground before breakout.
	if (!breached) {
		int const tmax = static_cast<int>(std::floor(ts * 20.0f));
		int const tmin = std::max(0, tmax - 18);
		for (int k = tmin; k <= tmax; ++k) {
			unsigned const kk = 4200u + static_cast<unsigned>(k) * 8u;
			float const sk = static_cast<float>(k) / 20.0f;
			float const a = ts - sk;
			float const tf = 0.28f + 0.22f * H(kk);
			if (a < 0.0f || a >= tf) {
				continue;
			}
			float const u = a / tf;
			float const ang = H(kk + 1u) * 6.2831853f;
			float const r0 = W * (0.15f + 0.55f * H(kk + 2u));
			Coord const src = Ground_Offset(g, ang, r0);
			float sx, sy;
			Project(src, sx, sy);
			float const lift = 4.0f * W * (0.14f + 0.22f * H(kk + 3u)) * u * (1.0f - u);
			float const rc = Dig_Mix(LK::GRIT_PX_MIN, LK::GRIT_PX_MAX, H(kk + 4u)) * size_k;
			float sc[3];
			pick_shard_col(H(kk + 6u), 0.95f, sc);
			Burrow_Shard(sx, sy - lift, lift, rc, sx, sy, true, false, u, sun_ang, (H(kk + 5u) - 0.5f) * 8.0f, 0.85f * (1.0f - u) * gone, H(kk + 6u), sc, zg - 1.5f - lift, zg, now);
		}
		if (ts > 0.04f) {
			float const u = std::min(1.0f, ts / LK::HEAVE_RAMP_S);
			for (int m = 0; m < 5; ++m) {
				unsigned const mk = 4600u + static_cast<unsigned>(m) * 4u;
				float const ang = (static_cast<float>(m) + 0.6f * (H(mk) - 0.5f)) * 1.2566371f + seed * 6.2831853f;
				Coord const at = Ground_Offset(g, ang, W * (0.30f + 0.55f * u));
				float px, py;
				Project(at, px, py);
				py -= W * 0.10f * u;
				Soil_Puff(px, py, W * (0.30f + 0.28f * u), 0.30f * dust_mat_k * u * gone, H(mk + 1u), u, dust, zg - 1.5f, now);
			}
		}
		return;
	}

	// 2. Persistent landed spoil rubble resting around the breached scar perimeter (shows where displaced volume settled).
	if (tb > 0.25f) {
		float const rubble_in = std::clamp((tb - 0.25f) / 0.35f, 0.0f, 1.0f);
		for (int j = 0; j < LK::SCAR_CLODS; ++j) {
			unsigned const jk = 5200u + static_cast<unsigned>(j) * 7u;
			float const ang = (static_cast<float>(j) + 0.72f * (H(jk) - 0.5f)) * (6.2831853f / static_cast<float>(LK::SCAR_CLODS)) + seed * 6.2831853f;
			float const dist = W * (0.68f + 0.72f * H(jk + 1u));
			Coord const at = Ground_Offset(g, ang, dist);
			float rx, ry;
			Project(at, rx, ry);
			float const rc = Dig_Mix(1.9f, 3.6f, H(jk + 2u)) * size_k;
			float sc[3];
			pick_shard_col(H(jk + 3u), Dig_Mix(0.86f, 1.08f, H(jk + 4u)), sc);
			// Small ground contact shadow right under each settled clod.
			GpuCfxShape sh;
			sh.List = GPU_CFX_GROUND;
			sh.Blend = GPU_CFX_ALPHA;
			sh.Kind = GPU_CFX_STAIN;
			sh.Seed = H(jk + 5u);
			sh.Time = now;
			sh.R = 0.05f;
			sh.G = 0.05f;
			sh.B = 0.06f;
			sh.A = 0.30f * rubble_in * gone;
			sh.P[2] = 0.3f;
			GpuCfx_Box(sh, rx + 1.0f, ry + 1.2f, rc * 1.15f, rc * 0.60f, zg - 0.55f);
			Burrow_Shard(rx, ry, 0.0f, rc, rx, ry, false, true, 1.0f, sun_ang, H(jk + 6u) * 6.283f, 0.90f * rubble_in * gone, H(jk + 5u), sc, zg - 0.75f, zg, now);
		}
	}

	// 3. Shock ring on initial breakout / dive start.
	if (tb < LK::RING_S) {
		float const u = tb / LK::RING_S;
		float const ease = 1.0f - (1.0f - u) * (1.0f - u);
		float const rad = W * LK::RING_K * std::max(0.05f, ease);
		GpuCfxShape s;
		s.List = GPU_CFX_GROUND;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_RING;
		s.Seed = seed;
		s.Time = now;
		s.R = dust[0] * LK::RING_DARK;
		s.G = dust[1] * LK::RING_DARK;
		s.B = dust[2] * LK::RING_DARK;
		s.A = LK::RING_A * dust_mat_k * (1.0f - u) * std::min(1.0f, tb / 0.06f) * gone;
		s.P[1] = 1.4f;
		s.P[2] = 0.85f;
		s.P[3] = 0.14f;
		GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.5f, zg - 1.0f);
	}

	// 4. Angular tumbling crust shards with ground drop shadows (heavier slabs stay lower & closer to the rim).
	{
		float const mat_slab_k = is_sand ? 0.35f : 1.0f;
		float const rate = (LK::CLOD_RATE_BASE + LK::CLOD_RATE_PER_W * W) * mat_slab_k;
		float const digin_s = (e.Sink >= 0) ? static_cast<float>(e.Sink - e.Frame) / tps : e.DigInS;
		int const kmax = static_cast<int>(std::floor(std::min(tb, teb) * rate));
		int const kmin = std::max({ 0, kmax - LK::CLODS_MAX + 1, static_cast<int>(std::floor((tb - (LK::FLIGHT_MAX_S + LK::LAND_S)) * rate)) });
		for (int k = kmin; k <= kmax; ++k) {
			unsigned const kk = 200u + static_cast<unsigned>(k) * 10u;
			float const sk = static_cast<float>(k) / rate;
			if (H(kk) > Dig_Profile(e.Kind, sk)) {
				continue;
			}
			float const tf = Dig_Mix(LK::FLIGHT_MIN_S, LK::FLIGHT_MAX_S, H(kk + 1u));
			float const a = tb - sk;
			if (a < 0.0f || a >= tf + LK::LAND_S) {
				continue;
			}
			float const u = std::min(1.0f, a / tf);
			float ang = H(kk + 2u) * 6.2831853f;
			if (!surface && H(kk + 3u) < LK::FORWARD_SHARE) {
				ang = fwd + (H(kk + 4u) - 0.5f) * LK::FORWARD_SPREAD;
			}
			bool const is_chunk = (H(kk + 8u) < LK::CHUNK_SHARE);
			float const reach = W * Dig_Mix(LK::REACH_MIN_K, LK::REACH_MAX_K, H(kk + 5u)) * (is_chunk ? 0.78f : 1.0f);
			float const apex = W * Dig_Mix(LK::RISE_MIN_K, LK::RISE_MAX_K, H(kk + 6u)) * (is_chunk ? 0.70f : 1.0f);
			Coord origin = g;
			if (!surface) {
				float const nose = std::max(0.0f, 1.0f - sk / std::max(digin_s, 0.1f));
				if (nose > 0.0f) {
					origin = Ground_Offset(g, fwd, W * nose);
				}
			}
			float const r0 = 0.30f * W;
			Coord const src = Ground_Offset(origin, ang, r0);
			float lx, ly;
			Project(src, lx, ly);
			Coord const at = Ground_Offset(origin, ang, r0 + (reach - r0) * u);
			float cx, cy;
			Project(at, cx, cy);
			float const lift = 4.0f * apex * u * (1.0f - u);
			float const q = H(kk + 7u);
			float rc = Dig_Mix(LK::CLOD_PX_MIN, LK::CLOD_PX_MAX, q * q) * size_k * (is_chunk ? LK::CHUNK_K : 1.0f);
			float sc[3];
			pick_shard_col(H(kk + 8u), Dig_Mix(LK::CLOD_DARK_MIN, LK::CLOD_DARK_MAX, H(kk + 9u)), sc);
			float const spin = ((H(kk + 8u) < 0.5f) ? 1.0f : -1.0f) * (5.5f + 8.5f * H(kk + 9u));
			float const alpha = LK::CLOD_A * std::min(1.0f, a / 0.03f) * ((a > tf) ? 1.0f - (a - tf) / LK::LAND_S : 1.0f) * gone;
			Burrow_Shard(cx, cy - lift, lift, rc, lx, ly, false, false, u, sun_ang, spin, alpha, q, sc, zg - 1.5f - lift, zg, now);
		}
	}

	// 5. High-speed fine grit / sand / snow-pellet spray.
	{
		float const grate = LK::GRIT_RATE * (is_sand ? 1.75f : 1.0f);
		int const gmax = static_cast<int>(std::floor(std::min(tb, teb) * grate));
		int const gmin = std::max({ 0, gmax - LK::GRIT_MAX + 1, static_cast<int>(std::floor((tb - 0.85f) * grate)) });
		for (int k = gmin; k <= gmax; ++k) {
			unsigned const kk = 2200u + static_cast<unsigned>(k) * 8u;
			float const sk = static_cast<float>(k) / grate;
			if (H(kk) > Dig_Profile(e.Kind, sk)) {
				continue;
			}
			float const tf = 0.36f + 0.40f * H(kk + 1u);
			float const a = tb - sk;
			if (a < 0.0f || a >= tf) {
				continue;
			}
			float const u = a / tf;
			float ang = H(kk + 2u) * 6.2831853f;
			if (!surface && H(kk + 3u) < LK::FORWARD_SHARE) {
				ang = fwd + (H(kk + 4u) - 0.5f) * LK::FORWARD_SPREAD;
			}
			float const reach = W * Dig_Mix(1.0f, 3.0f, H(kk + 5u));
			float const apex = W * Dig_Mix(0.65f, 1.95f, H(kk + 6u));
			Coord const src = Ground_Offset(g, ang, 0.25f * W);
			float lx, ly;
			Project(src, lx, ly);
			Coord const at = Ground_Offset(g, ang, 0.25f * W + reach * u);
			float cx, cy;
			Project(at, cx, cy);
			float const lift = 4.0f * apex * u * (1.0f - u);
			float const rc = Dig_Mix(LK::GRIT_PX_MIN, LK::GRIT_PX_MAX, H(kk + 7u)) * size_k;
			float sc[3];
			pick_shard_col(H(kk + 7u), 0.96f, sc);
			float const alpha = 0.88f * std::min(1.0f, a / 0.02f) * (1.0f - u * u) * gone;
			Burrow_Shard(cx, cy - lift, lift, rc, lx, ly, true, false, u, sun_ang, (H(kk + 7u) - 0.5f) * 14.0f, alpha, H(kk + 7u), sc, zg - 1.5f - lift, zg, now);
		}
	}

	// 6. Cascading hull runoff: loose dirt/snow sliding off the emerging vehicle back into the breach collar.
	if (surface) {
		float const r_end = teb + LK::RUNOFF_AFTER_S;
		int const rmax = static_cast<int>(std::floor(std::min(tb, r_end) * LK::RUNOFF_RATE));
		int const rmin = std::max(0, static_cast<int>(std::floor((tb - 0.55f) * LK::RUNOFF_RATE)));
		for (int k = rmin; k <= rmax; ++k) {
			unsigned const kk = 5800u + static_cast<unsigned>(k) * 7u;
			float const sk = static_cast<float>(k) / LK::RUNOFF_RATE;
			if (sk < 0.12f) {
				continue;
			}
			float const tf = 0.30f + 0.24f * H(kk);
			float const a = tb - sk;
			if (a < 0.0f || a >= tf) {
				continue;
			}
			float const u = a / tf;
			float const off_x = (H(kk + 1u) - 0.5f) * W * 1.15f;
			float const start_h = W * (0.30f + 0.55f * H(kk + 2u));
			float const drift_x = ((off_x >= 0.0f) ? 1.0f : -1.0f) * W * (0.12f + 0.24f * H(kk + 3u)) * u;
			float const drop_y = start_h * u * u;
			float const cur_h = std::max(0.0f, start_h - drop_y);
			float const px = x + off_x + drift_x;
			float const py = y + W * 0.12f * (H(kk + 4u) - 0.3f) - cur_h;
			float const rc = Dig_Mix(1.0f, 2.2f, H(kk + 5u)) * size_k;
			float sc[3];
			pick_shard_col(H(kk + 6u), 0.94f, sc);
			float const env = std::min(1.0f, u / 0.15f) * (1.0f - u * u) * std::clamp(1.0f - (sk - teb) / LK::RUNOFF_AFTER_S, 0.0f, 1.0f);
			Burrow_Shard(px, py, cur_h, rc, x + off_x * 0.5f, y, true, false, u, sun_ang, (H(kk + 6u) - 0.5f) * 10.0f, 0.90f * env * gone, H(kk + 5u), sc, zg - cur_h - 6.0f, zg, now);
		}
	}

	float wet = 0.0f, rain = 0.0f, snowfall = 0.0f, film = 0.0f;
	IonStormClass::Render_Surface_State(wet, rain, snowfall, film);
	float const wet_k = 1.0f - LK::WET_DUST_CUT * std::clamp(wet, 0.0f, 1.0f);

	// 7. Surfacing breakout burst: wide parabolic slab fountain + grit spray + dense hull-seam & radial blowout dust/powder.
	if (surface && burrow_k > 0.0f) {
		int const count = static_cast<int>(static_cast<float>(LK::BURST_CLODS + static_cast<int>(W / LK::BURST_W_PER)) * (is_sand ? 0.45f : 1.0f) * std::min(burrow_k, 1.5f));
		for (int k = 0; k < count; ++k) {
			unsigned const kk = 3000u + static_cast<unsigned>(k) * 10u;
			float const sk = LK::BURST_S * H(kk);
			float const tf = Dig_Mix(LK::BURST_FLIGHT_MIN_S, LK::BURST_FLIGHT_MAX_S, H(kk + 1u));
			float const a = tb - sk;
			if (a < 0.0f || a >= tf + LK::LAND_S) {
				continue;
			}
			float const u = std::min(1.0f, a / tf);
			float const ang = H(kk + 2u) * 6.2831853f;
			bool const is_chunk = (H(kk + 8u) < LK::CHUNK_SHARE);
			float const reach = W * Dig_Mix(LK::BURST_REACH_MIN_K, LK::BURST_REACH_MAX_K, H(kk + 5u)) * (is_chunk ? 0.78f : 1.0f);
			float const apex = W * Dig_Mix(LK::BURST_RISE_MIN_K, LK::BURST_RISE_MAX_K, H(kk + 6u)) * (is_chunk ? 0.68f : 1.0f);
			Coord const src = Ground_Offset(g, ang, 0.22f * W);
			float lx, ly;
			Project(src, lx, ly);
			Coord const at = Ground_Offset(g, ang, 0.22f * W + (reach - 0.22f * W) * u);
			float cx, cy;
			Project(at, cx, cy);
			float const lift = 4.0f * apex * u * (1.0f - u);
			float const q = H(kk + 7u);
			float rc = Dig_Mix(LK::CLOD_PX_MIN, LK::CLOD_PX_MAX, q * q) * size_k * (is_chunk ? LK::CHUNK_K : 1.0f);
			float sc[3];
			pick_shard_col(H(kk + 8u), Dig_Mix(LK::CLOD_DARK_MIN, LK::CLOD_DARK_MAX, H(kk + 9u)), sc);
			float const spin = ((H(kk + 8u) < 0.5f) ? 1.0f : -1.0f) * (6.0f + 10.0f * H(kk + 9u));
			float const alpha = LK::CLOD_A * std::min(1.0f, a / 0.03f) * ((a > tf) ? 1.0f - (a - tf) / LK::LAND_S : 1.0f) * gone;
			Burrow_Shard(cx, cy - lift, lift, rc, lx, ly, false, false, u, sun_ang, spin, alpha, q, sc, zg - 1.5f - lift, zg, now);
		}
		int const gcount = static_cast<int>(static_cast<float>(LK::BURST_GRIT) * (is_sand ? 1.6f : 1.0f) * std::min(burrow_k, 1.5f));
		for (int k = 0; k < gcount; ++k) {
			unsigned const kk = 3800u + static_cast<unsigned>(k) * 8u;
			float const sk = LK::BURST_S * 0.7f * H(kk);
			float const tf = 0.42f + 0.50f * H(kk + 1u);
			float const a = tb - sk;
			if (a < 0.0f || a >= tf) {
				continue;
			}
			float const u = a / tf;
			float const ang = H(kk + 2u) * 6.2831853f;
			float const reach = W * Dig_Mix(0.85f, 2.95f, H(kk + 3u));
			float const apex = W * Dig_Mix(1.1f, 2.4f, H(kk + 4u));
			Coord const src = Ground_Offset(g, ang, 0.2f * W);
			float lx, ly;
			Project(src, lx, ly);
			Coord const at = Ground_Offset(g, ang, 0.2f * W + reach * u);
			float cx, cy;
			Project(at, cx, cy);
			float const lift = 4.0f * apex * u * (1.0f - u);
			float const rc = Dig_Mix(LK::GRIT_PX_MIN, LK::GRIT_PX_MAX, H(kk + 5u)) * size_k;
			float sc[3];
			pick_shard_col(H(kk + 6u), 0.98f, sc);
			Burrow_Shard(cx, cy - lift, lift, rc, lx, ly, true, false, u, sun_ang, (H(kk + 6u) - 0.5f) * 16.0f, 0.90f * (1.0f - u * u) * gone, H(kk + 5u), sc, zg - 1.5f - lift, zg, now);
		}
		// Tight hull-hugging blowout powder/dust cloud that softens the voxel-to-ground emergence seam.
		if (tb < LK::SEAM_DUST_S) {
			float const u = tb / LK::SEAM_DUST_S;
			float const out = 1.0f - (1.0f - u) * (1.0f - u);
			for (int m = 0; m < LK::SEAM_DUST; ++m) {
				unsigned const mk = 6200u + static_cast<unsigned>(m) * 4u;
				float const ang = (static_cast<float>(m) + 0.7f * (H(mk) - 0.5f)) * (6.2831853f / static_cast<float>(LK::SEAM_DUST)) + seed * 6.2831853f;
				Coord const at = Ground_Offset(g, ang, W * (0.18f + 0.55f * out));
				float px, py;
				Project(at, px, py);
				py -= W * (0.12f + 0.52f * u);
				float const rad = W * (0.48f + 0.60f * std::sqrt(u)) * (0.85f + 0.30f * H(mk + 1u));
				float const sa = std::min(0.92f, LK::SEAM_DUST_A * dust_mat_k * burrow_k) * (1.0f - u) * std::min(1.0f, u / 0.05f) * wet_k * gone;
				Soil_Puff(px, py, rad, sa, H(mk + 2u), u, dust, zg - 6.0f, now);
			}
		}
		// Wide ground-hugging radial blowout dust/powder curtain.
		if (tb < LK::BURST_DUST_S) {
			float const u = tb / LK::BURST_DUST_S;
			float const out = 1.0f - (1.0f - u) * (1.0f - u);
			for (int m = 0; m < LK::BURST_DUST; ++m) {
				unsigned const mk = 3600u + static_cast<unsigned>(m) * 4u;
				float const ang = (static_cast<float>(m) + 0.6f * (H(mk) - 0.5f)) * (6.2831853f / static_cast<float>(LK::BURST_DUST));
				Coord const at = Ground_Offset(g, ang, W * (0.45f + (LK::BURST_DUST_REACH_K - 0.45f) * out));
				float px, py;
				Project(at, px, py);
				py -= W * (0.10f + 0.36f * u);
				float const rad = W * (0.42f + 0.70f * std::sqrt(u)) * (0.85f + 0.3f * H(mk + 1u));
				float const ba = std::min(0.90f, LK::BURST_DUST_A * dust_mat_k * burrow_k) * (1.0f - u) * std::min(1.0f, u / 0.06f) * wet_k * gone;
				Soil_Puff(px, py, rad, ba, H(mk + 2u), u, dust, zg - 3.0f, now);
			}
		}
	}

	// 8. Material-tuned dust rolling off along the ground and rising from the breach.
	{
		float const dgone = gone * dust_mat_k * wet_k;
		float const emit_to = std::min(tb, teb);
		int const mmax = static_cast<int>(std::floor(emit_to * LK::ROLL_RATE));
		int const mmin = std::max(0, static_cast<int>(std::floor((tb - LK::ROLL_LIFE_S) * LK::ROLL_RATE)));
		for (int m = mmin; m <= mmax; ++m) {
			unsigned const mk = 600u + static_cast<unsigned>(m) * 6u;
			float const sm = static_cast<float>(m) / LK::ROLL_RATE;
			if (H(mk) > Dig_Profile(e.Kind, sm) * 0.9f) {
				continue;
			}
			float const a = tb - sm;
			if (a < 0.0f || a >= LK::ROLL_LIFE_S) {
				continue;
			}
			float const u = a / LK::ROLL_LIFE_S;
			float const reach = W * Dig_Mix(LK::ROLL_REACH_MIN_K, LK::ROLL_REACH_MAX_K, H(mk + 2u));
			float const d = 0.32f * W + (reach - 0.32f * W) * (1.0f - (1.0f - u) * (1.0f - u));
			Coord const at = Ground_Offset(g, H(mk + 1u) * 6.2831853f, d);
			float px, py;
			Project(at, px, py);
			py -= W * (0.08f + 0.44f * u);
			float const rad = W * Dig_Mix(LK::ROLL_R0_K, LK::ROLL_R1_K, std::sqrt(u));
			Soil_Puff(px, py, rad, std::min(0.88f, LK::ROLL_A * dgone) * (1.0f - u) * std::min(1.0f, u / 0.10f), H(mk + 3u), u, dust, zg - 3.0f, now);
		}
		int const pmax = static_cast<int>(std::floor(emit_to * LK::PLUME_RATE));
		int const pmin = std::max(0, static_cast<int>(std::floor((tb - LK::PLUME_LIFE_S) * LK::PLUME_RATE)));
		for (int m = pmin; m <= pmax; ++m) {
			unsigned const mk = 1400u + static_cast<unsigned>(m) * 6u;
			float const sm = static_cast<float>(m) / LK::PLUME_RATE;
			if (H(mk) > Dig_Profile(e.Kind, sm)) {
				continue;
			}
			float const a = tb - sm;
			if (a < 0.0f || a >= LK::PLUME_LIFE_S) {
				continue;
			}
			float const u = a / LK::PLUME_LIFE_S;
			Coord const at = Ground_Offset(g, H(mk + 1u) * 6.2831853f, W * (0.25f * H(mk + 2u) + 0.45f * u));
			float px, py;
			Project(at, px, py);
			py -= W * LK::PLUME_RISE_K * std::pow(u, 0.8f);
			float const rad = W * Dig_Mix(LK::PLUME_R0_K, LK::PLUME_R1_K, std::sqrt(u));
			Soil_Puff(px, py, rad, std::min(0.86f, LK::PLUME_A * dgone) * (1.0f - u) * std::min(1.0f, u / 0.08f), H(mk + 3u), u, dust, zg - 3.5f, now);
		}
	}
}


// Dives and surfacings of diggers: the sites are drawn newest first, only where the player can see the ground (the
// original DIG animation was drawn on the same terms), for as long as the unit is at it and a while after.
void Draw_Digs(float now, float alpha)
{
	float const tps = static_cast<float>(TICKS_PER_SECOND);
	int drawn = 0;
	for (int n = 0; n < LK::EVENTS; n++) {
		DigEvent & e = _Digs[(_DigHead - 1 - n + LK::EVENTS) % LK::EVENTS];
		if (!e.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - e.Frame) + alpha;
		if (age < 0.0f) {
			continue;
		}
		if (e.End < 0 && age > LK::STALE_S * tps) {
			e.End = Frame;
		}
		bool const open = e.End < 0;
		float const ts = age / tps;
		float const te = open ? ts : std::min(ts, static_cast<float>(e.End - e.Frame) / tps);
		float const linger = (e.Kind == 1) ? LK::LINGER_SURFACE_S : LK::LINGER_DIVE_S;
		if (!open && ts >= te + linger + LK::FADE_S) {
			e.Used = false;
			continue;
		}
		if (drawn >= LK::MAX_SITES || !Visible(e.At)) {
			continue;
		}
		drawn++;
		Burrow_Site(e, ts, te, open, now);
	}
}


// Projects one world ground point with exact SoftTerrain lift & depth (matching Emit_Soft_Mesh) and cliff clamping.
void Project_Burrow_Ground(Coord const & raw, int ref_z, float margin, float & px, float & py, float & pz)
{
	Coord g = raw;
	int const gz = Map.Get_Height_GL(raw);
	g.Z = (std::abs(gz - ref_z) > LEVEL_LEPTON_H) ? ref_z : gz;
	Project(g, px, py);
	Cell const cell = g.As_Cell();
	bool const soft_meshed = Map.In_Radar(cell) && GpuTerrain_Soft_Cell_Meshed(cell.X, cell.Y);
	if (GpuTerrain_Soft_Mesh_Active()) {
		float const dh = GpuTerrain_Soft_Delta_Levels(g.X, g.Y);
		if (std::fabs(dh) > 0.002f) {
			py -= dh * static_cast<float>(LEVEL_PIXEL_H_1);
		}
	}
	px += 0.5f;
	py += 0.5f;
	if (soft_meshed) {
		// Emit_Soft_Mesh stores Depth = 32767 - y_flat; vs_cfx.sc computes 32768 - py + offset.
		float fx0 = 0.0f, y_flat = 0.0f;
		Project(Coord(g.X, g.Y, 0), fx0, y_flat);
		pz = (py - (y_flat + 0.5f)) - 1.0f - margin;
	} else {
		pz = Ground_Depth_Row(g, margin, py);
	}
}


void Emit_Furrow_Segment(
	Coord const & a_at,
	float a_dx,
	float a_dy,
	float a_w,
	float a_u,
	float a_age_s,
	float a_end_fade,
	Coord const & b_at,
	float b_dx,
	float b_dy,
	float b_w,
	float b_u,
	float b_age_s,
	float b_end_fade,
	unsigned seed,
	float sun_ang,
	float burrow_k,
	float now)
{
	float const alpha_a = BurrowTrailMath::Furrow_Alpha(a_age_s) * std::min(1.0f, burrow_k) * a_end_fade;
	float const alpha_b = BurrowTrailMath::Furrow_Alpha(b_age_s) * std::min(1.0f, burrow_k) * b_end_fade;
	if (alpha_a <= 0.004f && alpha_b <= 0.004f) {
		return;
	}
	Coord mid((a_at.X + b_at.X) / 2, (a_at.Y + b_at.Y) / 2, 0);
	mid.Z = Map.Get_Height_GL(mid);
	float subsoil[3];
	float shard_bright[3];
	float dust[3];
	float dust_mat_k = 1.0f;
	int const mat = Burrow_Material(mid, subsoil, shard_bright, dust, dust_mat_k);
	float const sand_k = (mat == 2) ? 0.80f : 1.0f;
	float const lift_scale = std::min(burrow_k, 1.35f) * sand_k;
	float const lift_a = a_w * LBT::FURROW_LIFT_K * BurrowTrailMath::Furrow_Relief_Share(a_age_s) * lift_scale * a_end_fade;
	float const lift_b = b_w * LBT::FURROW_LIFT_K * BurrowTrailMath::Furrow_Relief_Share(b_age_s) * lift_scale * b_end_fade;

	float const hw_a = (a_w * LBT::FURROW_HALF_W_K) / LEPTONS_TO_PX;
	float const hw_b = (b_w * LBT::FURROW_HALF_W_K) / LEPTONS_TO_PX;
	// World right perpendicular (-fy, fx) maps to ground-ellipse right (-sfwd.y, sfwd.x).
	int const arx = static_cast<int>(std::lround(-a_dy * hw_a));
	int const ary = static_cast<int>(std::lround( a_dx * hw_a));
	int const brx = static_cast<int>(std::lround(-b_dy * hw_b));
	int const bry = static_cast<int>(std::lround( b_dx * hw_b));

	Coord const wc[4] = {
		Coord(a_at.X - arx, a_at.Y - ary, a_at.Z),
		Coord(a_at.X + arx, a_at.Y + ary, a_at.Z),
		Coord(b_at.X + brx, b_at.Y + bry, b_at.Z),
		Coord(b_at.X - brx, b_at.Y - bry, b_at.Z)
	};
	int const ref_z[4] = { a_at.Z, a_at.Z, b_at.Z, b_at.Z };

	float seg_dx = static_cast<float>(b_at.X - a_at.X);
	float seg_dy = static_cast<float>(b_at.Y - a_at.Y);
	float const seg_len = std::sqrt(seg_dx * seg_dx + seg_dy * seg_dy);
	if (seg_len > 1.0f) {
		seg_dx /= seg_len;
		seg_dy /= seg_len;
	} else {
		seg_dx = b_dx;
		seg_dy = b_dy;
	}
	float const fwd_ang = std::atan2(seg_dx + seg_dy, seg_dx - seg_dy);
	float const seed_f = ShaderFX::Hash(seed, 5u);
	float const mode_f = static_cast<float>(mat) + 8.0f;
	float const settle_a = BurrowTrailMath::Furrow_Settle_Age(a_age_s);
	float const settle_b = BurrowTrailMath::Furrow_Settle_Age(b_age_s);

	float const lx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
	float const ly[4] = { a_u, a_u, b_u, b_u };
	float const lifts[4] = { lift_a, lift_a, lift_b, lift_b };
	float const ages[4] = { settle_a, settle_a, settle_b, settle_b };
	float const alphas[4] = { alpha_a, alpha_a, alpha_b, alpha_b };

	GpuCfxCorner corners[4];
	for (int k = 0; k < 4; ++k) {
		float px = 0.0f, py = 0.0f, pz = 0.0f;
		Project_Burrow_Ground(wc[k], ref_z[k], 2.6f, px, py, pz);
		corners[k].X = px;
		corners[k].Y = py;
		corners[k].Z = pz;
		corners[k].T0[0] = lx[k];
		corners[k].T0[1] = ly[k];
		corners[k].T0[2] = lifts[k];
		corners[k].T0[3] = 0.0f;
		corners[k].T1[0] = seed_f;
		corners[k].T1[1] = ages[k];
		corners[k].T1[2] = now;
		corners[k].T2[0] = mode_f;
		corners[k].T2[1] = sun_ang;
		corners[k].T2[2] = fwd_ang;
		corners[k].Rgba[0] = subsoil[0];
		corners[k].Rgba[1] = subsoil[1];
		corners[k].Rgba[2] = subsoil[2];
		corners[k].Rgba[3] = alphas[k];
	}
	GpuCfx_Corners(GPU_CFX_GROUND, GPU_CFX_ALPHA, GPU_CFX_BURROW_RIDGE, corners);
}


// Emits an enemy digger's own 3D silhouette outline at ground level on top of the ridge when detected by a sensor.
void Emit_Sensor_Outline(UnitClass const & u, UndergroundTrail const & tr, Coord const & g, float fade, float pulse)
{
	if (fade <= 0.002f || u.Class == nullptr || u.House == nullptr || TacticalMap == nullptr) {
		return;
	}
	char const * const raw_name = u.Class->Graphic_Name();
	if (raw_name == nullptr || raw_name[0] == '\0') {
		return;
	}
	char const * const model = Vehicle3D::Look(u, raw_name);
	if (model == nullptr || !GpuMesh_Available() || !GpuMesh_Has_Room() || GpuMesh_Rig(model) != GpuMeshPose::RIG_VEHICLE) {
		return;
	}

	Point2D pt(0, 0);
	TacticalMap->Coord_To_Pixel(g, pt);
	float soft_lift = 0.0f;
	if (GpuTerrain_Soft_Mesh_Active()) {
		float const dh = GpuTerrain_Soft_Delta_Levels(g.X, g.Y);
		if (std::fabs(dh) > 0.002f) {
			soft_lift = dh * static_cast<float>(LEVEL_PIXEL_H_1);
		}
	}
	float rest_x = 0.0f;
	float rest_y = 0.0f;
	RenderInterp::Draw_Rest(g, 0.0f, rest_x, rest_y);

	float yaw = 0.0f;
	if (tr.HasHeading) {
		yaw = std::atan2(-tr.DirY, tr.DirX);
	} else {
		yaw = static_cast<float>(VoxelFacing::Exact_Radian(u.PrimaryFacing.Current()));
	}
	Matrix3D hull_mtx(true);
	hull_mtx.Rotate_Z(yaw);
	Cell const cell = g.As_Cell();
	if (Map.In_Radar(cell)) {
		int const ramp = Map[cell].Ramp;
		if (ramp != 0) {
			hull_mtx = Get_Slope_Matrix(ramp) * hull_mtx;
		}
	}
	GpuMeshPose::Mat34 hull;
	for (int r = 0; r < 3; ++r) {
		hull.M[r * 4 + 0] = hull_mtx[r].X;
		hull.M[r * 4 + 1] = hull_mtx[r].Y;
		hull.M[r * 4 + 2] = hull_mtx[r].Z;
		hull.M[r * 4 + 3] = hull_mtx[r].W;
	}

	GpuMeshInstance inst;
	std::strncpy(inst.Name, model, sizeof(inst.Name) - 1);
	inst.Name[sizeof(inst.Name) - 1] = '\0';
	inst.SensorOutline = true;
	inst.Card = true;
	inst.CastShadow = false;
	inst.Vehicle.Hull = hull;
	if (u.Class->IsTurretEquipped) {
		inst.Vehicle.HasTurret = true;
		inst.Vehicle.Turret = hull;
		inst.Vehicle.TurretX = static_cast<float>(u.Class->TurretOffset / 8);
	}

	// Keep the Montauk's mouth hood shut while travelling underground.
	GpuMeshShown special_shown;
	if (_stricmp(model, "MNTK") == 0 && GpuMesh_Pose(inst, special_shown)) {
		int const n_hood = GpuMesh_Node(model, "hood");
		if (n_hood >= 0 && n_hood < special_shown.NodeCount) {
			special_shown.Nodes[n_hood] = GpuMeshPose::Multiply(special_shown.Nodes[n_hood], GpuMeshPose::Mat34::RotY(GpuMeshPose::Montauk_Mouth_Rad(0.0f)));
		}
		inst.Parts = special_shown.Nodes;
	}

	inst.DrawX = static_cast<float>(pt.X) + rest_x;
	inst.DrawY = static_cast<float>(pt.Y) - soft_lift + rest_y;
	inst.ZAdjust = -Tactical::Z_Lepton_To_Pixel(g.Z);
	inst.SteppedDepthKey = static_cast<float>(0x8000 + inst.ZAdjust) - inst.DrawY;
	inst.ClipX0 = 0;
	inst.ClipY0 = 0;
	inst.ClipX1 = TacticalRect.Width;
	inst.ClipY1 = TacticalRect.Height;

	// Use the scheme's base HSV hue (full house colour, not the desaturated bright text ramp in RemapColorRGB).
	RGBClass rgb = u.House->RemapColorRGB;
	if (u.House->Scheme >= 0 && u.House->Scheme < ColorSchemes.Count() && ColorSchemes[u.House->Scheme] != nullptr) {
		rgb = static_cast<RGBClass>(ColorSchemes[u.House->Scheme]->HSV);
	}
	float cr = 0.0f, cg = 0.0f, cb = 0.0f;
	BurrowTrailMath::Sensor_Outline_Color(
		static_cast<float>(rgb.Get_Red()) / 255.0f,
		static_cast<float>(rgb.Get_Green()) / 255.0f,
		static_cast<float>(rgb.Get_Blue()) / 255.0f,
		cr, cg, cb);
	inst.SensorColor[0] = cr;
	inst.SensorColor[1] = cg;
	inst.SensorColor[2] = cb;
	inst.SensorColor[3] = fade;
	inst.SensorPulse = pulse;
	GpuMesh_Add_Instance(inst);
}


// Moving broken soil ridges, settling furrows (~3s), head crumbs, and dust for subterranean units travelling
// underground. Strictly honours live viewer entitlement (owner, allies, or sensors) on every ridge and furrow node.
void Draw_Underground_Trails(float now, float alpha)
{
	(void)alpha;
	if (!ShaderFX::Draws_Underground_Trail()) {
		_SensorOutlines.clear();
		_SensorOutlinePrevSec = -1.0;
		return;
	}
	double const now_s = RenderInterp::Game_Seconds();
	float const frame_dt_s = (_SensorOutlinePrevSec >= 0.0 && now_s >= _SensorOutlinePrevSec)
		? static_cast<float>(std::clamp(now_s - _SensorOutlinePrevSec, 0.0, 0.1))
		: 0.016f;
	_SensorOutlinePrevSec = now_s;
	++_SensorOutlineSerial;
	float const sensor_pulse = BurrowTrailMath::Sensor_Outline_Pulse(now_s);
	float const burrow_k = Dev_Look(DEVLOOK_BURROW);
	float const sun_ang = Burrow_Sun_Angle();
	float const view_w = static_cast<float>(TacticalRect.Width);
	float const view_h = static_cast<float>(TacticalRect.Height);
	float wet = 0.0f, rain = 0.0f, snowfall = 0.0f, film = 0.0f;
	IonStormClass::Render_Surface_State(wet, rain, snowfall, film);
	float const wet_k = 1.0f - LK::WET_DUST_CUT * std::clamp(wet, 0.0f, 1.0f);

	// Track which furrow nodes have a valid live successor so open ribbon ends feather smoothly into the ground.
	bool has_next[LBT::NODE_POOL] = {};
	for (int i = 0; i < LBT::NODE_POOL; ++i) {
		FurrowNode const & n = _Furrows[i];
		if (!n.Used || n.PrevIdx < 0 || n.PrevIdx >= LBT::NODE_POOL || n.Surface != BurrowTrailMath::SurfaceMode::SOIL) {
			continue;
		}
		float const age_b = static_cast<float>(now_s - n.StampSec);
		if (age_b < 0.0f || age_b >= LBT::FURROW_SETTLE_S) {
			continue;
		}
		FurrowNode const & prev = _Furrows[n.PrevIdx];
		if (prev.Used && prev.UnitId == n.UnitId && prev.Surface == BurrowTrailMath::SurfaceMode::SOIL && prev.StampSec <= n.StampSec
			&& BurrowTrail_Entitled_Node(n.HouseId, prev.At) && BurrowTrail_Entitled_Node(n.HouseId, n.At)
			&& BurrowTrail_Surface(prev.At) == BurrowTrailMath::SurfaceMode::SOIL
			&& BurrowTrail_Surface(n.At) == BurrowTrailMath::SurfaceMode::SOIL) {
			has_next[n.PrevIdx] = true;
		}
	}
	for (auto const & kv : _UnderTrails) {
		UndergroundTrail const & tr = kv.second;
		if (tr.Active && tr.LastNodeIdx >= 0 && tr.LastNodeIdx < LBT::NODE_POOL) {
			has_next[tr.LastNodeIdx] = true;
		}
	}

	// Pass 1: Settling furrow ribbon segments behind active and recently surfaced diggers.
	for (int i = 0; i < LBT::NODE_POOL; ++i) {
		FurrowNode & n = _Furrows[i];
		if (!n.Used) {
			continue;
		}
		float const age_b = static_cast<float>(now_s - n.StampSec);
		if (age_b < 0.0f) {
			continue;
		}
		if (age_b >= LBT::FURROW_SETTLE_S) {
			n.Used = false;
			continue;
		}
		if (n.PrevIdx < 0 || n.PrevIdx >= LBT::NODE_POOL || n.Surface != BurrowTrailMath::SurfaceMode::SOIL) {
			continue;
		}
		FurrowNode const & prev = _Furrows[n.PrevIdx];
		if (!prev.Used || prev.UnitId != n.UnitId || prev.Surface != BurrowTrailMath::SurfaceMode::SOIL || prev.StampSec > n.StampSec) {
			continue;
		}
		float const age_a = std::min(static_cast<float>(now_s - prev.StampSec), LBT::FURROW_SETTLE_S);
		if (age_a < 0.0f) {
			continue;
		}
		if (!BurrowTrail_Entitled_Node(n.HouseId, prev.At) || !BurrowTrail_Entitled_Node(n.HouseId, n.At)) {
			continue;
		}
		if (BurrowTrail_Surface(prev.At) != BurrowTrailMath::SurfaceMode::SOIL
			|| BurrowTrail_Surface(n.At) != BurrowTrailMath::SurfaceMode::SOIL) {
			continue;
		}
		long long const dx = static_cast<long long>(n.At.X) - prev.At.X;
		long long const dy = static_cast<long long>(n.At.Y) - prev.At.Y;
		int const dist = static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
		if (!BurrowTrailMath::Can_Connect_Nodes(dist, n.At.Z - prev.At.Z)) {
			continue;
		}
		float mx = 0.0f, my = 0.0f;
		Coord mid((prev.At.X + n.At.X) / 2, (prev.At.Y + n.At.Y) / 2, (prev.At.Z + n.At.Z) / 2);
		Project(mid, mx, my);
		float const pad = std::max(n.W, prev.W) * 2.5f + 48.0f;
		if (mx < -pad || my < -pad || mx > view_w + pad || my > view_h + pad) {
			continue;
		}
		// Feather open ribbon ends smoothly into the ground where a ribbon starts or terminates at a road/cliff/building.
		bool const prev_has_pred = (prev.PrevIdx >= 0 && prev.PrevIdx < LBT::NODE_POOL
			&& _Furrows[prev.PrevIdx].Used && _Furrows[prev.PrevIdx].UnitId == n.UnitId
			&& _Furrows[prev.PrevIdx].Surface == BurrowTrailMath::SurfaceMode::SOIL
			&& BurrowTrail_Entitled_Node(n.HouseId, _Furrows[prev.PrevIdx].At)
			&& BurrowTrail_Surface(_Furrows[prev.PrevIdx].At) == BurrowTrailMath::SurfaceMode::SOIL);
		float const fade_a = prev_has_pred ? 1.0f : 0.0f;
		float const fade_b = has_next[i] ? 1.0f : 0.0f;
		Emit_Furrow_Segment(
			prev.At, prev.DirX, prev.DirY, prev.W, prev.TravelU, age_a, fade_a,
			n.At, n.DirX, n.DirY, n.W, n.TravelU, age_b, fade_b,
			n.Seed, sun_ang, burrow_k, now);
	}

	if (_UnderTrails.empty()) {
		_SensorOutlines.clear();
		return;
	}

	// Map currently active underground units by ID so we never keep raw unit pointers across ticks.
	static std::unordered_map<int, UnitClass const *> active_units;
	active_units.clear();
	for (int i = 0; i < Units.Count(); ++i) {
		UnitClass const * u = Units[i];
		if (u != nullptr && u->IsActive && !u->IsInLimbo && u->In_Which_Layer() == LAYER_UNDERGROUND) {
			active_units[u->ID] = u;
		}
	}

	// Pass 2: Live furrow bridge, moving directional soil ridge, head crumbs, and dust (or faint dust on unliftable ground).
	for (auto const & kv : _UnderTrails) {
		UndergroundTrail const & tr = kv.second;
		UnitClass const * active_unit = nullptr;
		Coord draw_pos;
		float scale = 1.0f;
		float speed_k = 0.0f;
		bool entitled = false;
		if (tr.Active) {
			auto const uf = active_units.find(tr.UnitId);
			if (uf == active_units.end()) {
				continue;
			}
			active_unit = uf->second;
			draw_pos = Draw_Position(active_unit);
			entitled = BurrowTrail_Entitled_Unit(*active_unit, draw_pos);
			scale = BurrowTrailMath::Ridge_Entry_Scale(static_cast<float>(now_s - tr.StartSec));
			speed_k = std::clamp(tr.LastSpeed / 16.0f, 0.0f, 1.0f);
		} else {
			float const since_exit = static_cast<float>(now_s - tr.ExitSec);
			scale = BurrowTrailMath::Ridge_Exit_Scale(since_exit);
			if (scale <= 0.004f) {
				continue;
			}
			draw_pos = tr.ExitAt;
			entitled = BurrowTrail_Entitled_Node(tr.HouseId, draw_pos);
			speed_k = 0.0f;
		}
		if (!entitled) {
			continue;
		}

		Coord g = draw_pos;
		g.Z = Map.Get_Height_GL(draw_pos);
		BurrowTrailMath::SurfaceMode const surf = BurrowTrail_Surface(g);
		if (surf == BurrowTrailMath::SurfaceMode::NONE) {
			continue;
		}

		// Update enemy-sensed silhouette fade before screen culling so panning onto a detected digger does not re-fade.
		float sensor_fade = 0.0f;
		if (active_unit != nullptr && active_unit->House != nullptr && PlayerPtr != nullptr) {
			bool const is_friendly = active_unit->IsOwnedByPlayer || BurrowTrail_House_Friendly(active_unit->House);
			bool const cell_sensed = BurrowTrail_Cell_Sensed(g.As_Cell());
			bool const visual_hidden = (const_cast<UnitClass *>(active_unit)->Visual_Character() == VISUAL_HIDDEN);
			bool shrouded = false;
			bool fogged = false;
			BurrowTrail_Ground_Hidden(g, shrouded, fogged);
			bool const want_outline = BurrowTrailMath::Should_Highlight_Enemy_Sensor(
				true, is_friendly, cell_sensed, active_unit->HeightAGL, visual_hidden, shrouded, fogged, surf);
			if (want_outline) {
				SensorOutlineState & so = _SensorOutlines[active_unit->ID];
				float const dt = (so.Serial == 0u)
					? frame_dt_s
					: ((now_s >= so.LastSec) ? static_cast<float>(std::clamp(now_s - so.LastSec, 0.0, 0.1)) : frame_dt_s);
				so.Fade = BurrowTrailMath::Sensor_Outline_Fade_Step(so.Fade, true, dt);
				so.LastSec = now_s;
				so.Serial = _SensorOutlineSerial;
				sensor_fade = BurrowTrailMath::Sensor_Outline_Fade_Curve(so.Fade);
			}
		}

		float gx = 0.0f, gy = 0.0f, gz = 0.0f;
		Project_Burrow_Ground(g, g.Z, 2.2f, gx, gy, gz);
		float const W = tr.W;
		float const pad = W * 3.0f + 64.0f;
		if (gx < -pad || gy < -pad || gx > view_w + pad || gy > view_h + pad) {
			continue;
		}
		if (active_unit != nullptr && sensor_fade > 0.002f) {
			Emit_Sensor_Outline(*active_unit, tr, g, sensor_fade, sensor_pulse);
		}

		float const fx = tr.DirX;
		float const fy = tr.DirY;
		float const rx = -fy;
		float const ry = fx;
		float const extra_lpt = static_cast<float>(draw_pos.X - tr.PrevPos.X) * fx
			+ static_cast<float>(draw_pos.Y - tr.PrevPos.Y) * fy;
		float const draw_travel_px = tr.TravelPx + extra_lpt * LEPTONS_TO_PX;

		float subsoil[3];
		float shard_bright[3];
		float dust[3];
		float dust_mat_k = 1.0f;
		int const mat = Burrow_Material(g, subsoil, shard_bright, dust, dust_mat_k);
		bool const is_sand = (mat == 2);
		bool const is_snow = (mat == 3);
		float const size_k = W / LBT::W_DEFAULT_PX;
		auto H = [&tr](unsigned n) { return ShaderFX::Hash(tr.Seed, n); };

		if (surf == BurrowTrailMath::SurfaceMode::SOIL) {
			// Live furrow bridge from the latest stamped furrow node straight into the moving ridge.
			if (tr.Active && tr.LastNodeIdx >= 0 && tr.LastNodeIdx < LBT::NODE_POOL) {
				FurrowNode const & prev = _Furrows[tr.LastNodeIdx];
				if (prev.Used && prev.UnitId == tr.UnitId && prev.Surface == BurrowTrailMath::SurfaceMode::SOIL) {
					float const age_a = static_cast<float>(now_s - prev.StampSec);
					if (age_a >= 0.0f && age_a < LBT::FURROW_SETTLE_S
						&& BurrowTrail_Entitled_Node(tr.HouseId, prev.At)
						&& BurrowTrail_Surface(prev.At) == BurrowTrailMath::SurfaceMode::SOIL) {
						long long const dx = static_cast<long long>(g.X) - prev.At.X;
						long long const dy = static_cast<long long>(g.Y) - prev.At.Y;
						int const dist = static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
						if (BurrowTrailMath::Can_Connect_Nodes(dist, g.Z - prev.At.Z)) {
							float const cur_u = draw_travel_px / std::max(W * LBT::FURROW_HALF_W_K, 4.0f);
							float const live_fade_a = (prev.PrevIdx >= 0) ? 1.0f : 0.0f;
							Emit_Furrow_Segment(
								prev.At, prev.DirX, prev.DirY, prev.W, prev.TravelU, age_a, live_fade_a,
								g, fx, fy, W, cur_u, 0.0f, 1.0f,
								tr.Seed, sun_ang, burrow_k * scale, now);
						}
					}
				}
			}

			// Moving directional broken soil ridge split into two lengthwise quads (-1..0 and 0..+1) so it bends cleanly over convex ramp crests.
			float const half_w_px = W * LBT::RIDGE_HALF_W_K;
			float const rear_px = W * LBT::RIDGE_REAR_K;
			float const front_px = W * LBT::RIDGE_FRONT_K;
			float const hw_lpt = half_w_px / LEPTONS_TO_PX;
			float const rear_lpt = rear_px / LEPTONS_TO_PX;
			float const front_lpt = front_px / LEPTONS_TO_PX;
			float const mid_lpt = 0.5f * (front_lpt - rear_lpt);

			Coord const r_back_l(g.X + static_cast<int>(std::lround(-fx * rear_lpt  - rx * hw_lpt)), g.Y + static_cast<int>(std::lround(-fy * rear_lpt  - ry * hw_lpt)), g.Z);
			Coord const r_back_r(g.X + static_cast<int>(std::lround(-fx * rear_lpt  + rx * hw_lpt)), g.Y + static_cast<int>(std::lround(-fy * rear_lpt  + ry * hw_lpt)), g.Z);
			Coord const r_mid_l (g.X + static_cast<int>(std::lround( fx * mid_lpt   - rx * hw_lpt)), g.Y + static_cast<int>(std::lround( fy * mid_lpt   - ry * hw_lpt)), g.Z);
			Coord const r_mid_r (g.X + static_cast<int>(std::lround( fx * mid_lpt   + rx * hw_lpt)), g.Y + static_cast<int>(std::lround( fy * mid_lpt   + ry * hw_lpt)), g.Z);
			Coord const r_fwd_l (g.X + static_cast<int>(std::lround( fx * front_lpt - rx * hw_lpt)), g.Y + static_cast<int>(std::lround( fy * front_lpt - ry * hw_lpt)), g.Z);
			Coord const r_fwd_r (g.X + static_cast<int>(std::lround( fx * front_lpt + rx * hw_lpt)), g.Y + static_cast<int>(std::lround( fy * front_lpt + ry * hw_lpt)), g.Z);

			float bx_l, by_l, bz_l, bx_r, by_r, bz_r;
			float mx_l, my_l, mz_l, mx_r, my_r, mz_r;
			float fx_l, fy_l, fz_l, fx_r, fy_r, fz_r;
			Project_Burrow_Ground(r_back_l, g.Z, 4.0f, bx_l, by_l, bz_l);
			Project_Burrow_Ground(r_back_r, g.Z, 4.0f, bx_r, by_r, bz_r);
			Project_Burrow_Ground(r_mid_l,  g.Z, 4.5f, mx_l, my_l, mz_l);
			Project_Burrow_Ground(r_mid_r,  g.Z, 4.5f, mx_r, my_r, mz_r);
			Project_Burrow_Ground(r_fwd_l,  g.Z, 4.0f, fx_l, fy_l, fz_l);
			Project_Burrow_Ground(r_fwd_r,  g.Z, 4.0f, fx_r, fy_r, fz_r);

			float const half_len_px = std::max(0.5f * (rear_px + front_px), 4.0f);
			float const travel_u = (draw_travel_px / half_len_px) * 1.45f;
			float const lift_px = W * LBT::RIDGE_LIFT_K * scale * std::min(burrow_k, 1.35f) * (is_sand ? 0.80f : 1.0f);
			float const fwd_ang = std::atan2(fx + fy, fx - fy);

			GpuCfxShape s;
			s.List = GPU_CFX_GROUND;
			s.Blend = GPU_CFX_ALPHA;
			s.Kind = GPU_CFX_BURROW_RIDGE;
			s.Seed = H(5u);
			s.Age = speed_k;
			s.Time = now;
			s.R = subsoil[0];
			s.G = subsoil[1];
			s.B = subsoil[2];
			s.A = std::min(1.0f, burrow_k) * scale;
			s.P[0] = lift_px;
			s.P[1] = travel_u;
			s.P[2] = static_cast<float>(mat);
			s.P[3] = sun_ang;
			s.P[4] = fwd_ang;

			float const qx0[4] = { bx_l, bx_r, mx_r, mx_l };
			float const qy0[4] = { by_l, by_r, my_r, my_l };
			float const lx0[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
			float const ly0[4] = { -1.0f, -1.0f, 0.0f, 0.0f };
			float const qz0[4] = { bz_l, bz_r, mz_r, mz_l };
			GpuCfx_Quad(s, qx0, qy0, lx0, ly0, qz0);

			float const qx1[4] = { mx_l, mx_r, fx_r, fx_l };
			float const qy1[4] = { my_l, my_r, fy_r, fy_l };
			float const lx1[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
			float const ly1[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
			float const qz1[4] = { mz_l, mz_r, fz_r, fz_l };
			GpuCfx_Quad(s, qx1, qy1, lx1, ly1, qz1);

			// Small hopping crumbs and low earthy dust right at the moving ridge's prow.
			if (tr.Active && speed_k > 0.08f && scale > 0.15f) {
				float const ts = static_cast<float>(now_s - tr.StartSec);
				float const lpt_per_s = tr.LastSpeed / std::max(tr.LastTickDt, 0.008f);
				float const rate_prob = std::clamp(speed_k * (0.75f + 0.25f * size_k), 0.0f, 1.0f);

				int const kmax = static_cast<int>(std::floor(ts * LBT::CRUMB_RATE));
				int const kmin = std::max(0, static_cast<int>(std::floor((ts - LBT::CRUMB_FLIGHT_MAX_S) * LBT::CRUMB_RATE)));
				for (int k = kmin; k <= kmax; ++k) {
					unsigned const kk = 7100u + static_cast<unsigned>(k) * 9u;
					if (H(kk) > rate_prob) {
						continue;
					}
					float const sk = static_cast<float>(k) / LBT::CRUMB_RATE;
					float const tf = Dig_Mix(LBT::CRUMB_FLIGHT_MIN_S, LBT::CRUMB_FLIGHT_MAX_S, H(kk + 1u));
					float const age_c = ts - sk;
					if (age_c < 0.0f || age_c >= tf) {
						continue;
					}
					float const u = age_c / tf;
					float const prow_f = (0.30f + 0.65f * H(kk + 2u)) * W / LEPTONS_TO_PX - age_c * lpt_per_s;
					float const prow_s = (H(kk + 3u) - 0.5f) * 0.95f * W / LEPTONS_TO_PX;
					Coord src(
						g.X + static_cast<int>(std::lround(fx * prow_f + rx * prow_s)),
						g.Y + static_cast<int>(std::lround(fy * prow_f + ry * prow_s)),
						g.Z);
					src.Z = Map.Get_Height_GL(src);
					if (BurrowTrail_Surface(src) != BurrowTrailMath::SurfaceMode::SOIL
						|| !BurrowTrail_Entitled_Node(tr.HouseId, src)) {
						continue;
					}
					float const side_sign = (prow_s >= 0.0f) ? 1.0f : -1.0f;
					float const out_s = side_sign * (0.28f + 0.45f * H(kk + 4u)) * W / LEPTONS_TO_PX * u;
					float const out_f = (0.12f + 0.30f * H(kk + 5u)) * W / LEPTONS_TO_PX * u;
					Coord at(
						src.X + static_cast<int>(std::lround(fx * out_f + rx * out_s)),
						src.Y + static_cast<int>(std::lround(fy * out_f + ry * out_s)),
						src.Z);
					float sx = 0.0f, sy = 0.0f, sz_src = 0.0f;
					float cx = 0.0f, cy = 0.0f, cz_g = 0.0f;
					Project_Burrow_Ground(src, g.Z, 2.0f, sx, sy, sz_src);
					Project_Burrow_Ground(at, g.Z, 2.0f, cx, cy, cz_g);
					float const apex = W * Dig_Mix(LBT::CRUMB_RISE_MIN_K, LBT::CRUMB_RISE_MAX_K, H(kk + 6u));
					float const lift = 4.0f * apex * u * (1.0f - u);
					float const cr_rad = Dig_Mix(LBT::CRUMB_PX_MIN, LBT::CRUMB_PX_MAX, H(kk + 7u)) * (0.85f + 0.25f * size_k);
					float sc[3];
					float const * src_c = (is_snow ? (H(kk + 8u) < 0.72f ? shard_bright : subsoil) : (H(kk + 8u) < 0.35f ? shard_bright : subsoil));
					sc[0] = src_c[0];
					sc[1] = src_c[1];
					sc[2] = src_c[2];
					float const cr_a = LBT::CRUMB_A * std::min(1.0f, u / 0.12f) * (1.0f - u * u) * scale * std::min(1.0f, burrow_k);
					Burrow_Shard(cx, cy - lift, lift, cr_rad, sx, sy, true, false, u, sun_ang, (H(kk + 8u) - 0.5f) * 12.0f, cr_a, H(kk + 7u), sc, cz_g - 2.0f - lift, cz_g, now);
				}

				int const mmax = static_cast<int>(std::floor(ts * LBT::HEAD_DUST_RATE));
				int const mmin = std::max(0, static_cast<int>(std::floor((ts - LBT::HEAD_DUST_LIFE_S) * LBT::HEAD_DUST_RATE)));
				for (int m = mmin; m <= mmax; ++m) {
					unsigned const mk = 8500u + static_cast<unsigned>(m) * 7u;
					if (H(mk) > rate_prob) {
						continue;
					}
					float const sm = static_cast<float>(m) / LBT::HEAD_DUST_RATE;
					float const age_d = ts - sm;
					if (age_d < 0.0f || age_d >= LBT::HEAD_DUST_LIFE_S) {
						continue;
					}
					float const u = age_d / LBT::HEAD_DUST_LIFE_S;
					float const prow_f = (0.35f + 0.55f * H(mk + 1u)) * W / LEPTONS_TO_PX - age_d * lpt_per_s;
					float const prow_s = (H(mk + 2u) - 0.5f) * 0.80f * W / LEPTONS_TO_PX;
					Coord at(
						g.X + static_cast<int>(std::lround(fx * prow_f + rx * prow_s)),
						g.Y + static_cast<int>(std::lround(fy * prow_f + ry * prow_s)),
						g.Z);
					at.Z = Map.Get_Height_GL(at);
					if (BurrowTrail_Surface(at) != BurrowTrailMath::SurfaceMode::SOIL
						|| !BurrowTrail_Entitled_Node(tr.HouseId, at)) {
						continue;
					}
					float px = 0.0f, py = 0.0f, pz = 0.0f;
					Project_Burrow_Ground(at, g.Z, 3.0f, px, py, pz);
					float const rise = W * (0.06f + 0.26f * u);
					float const rad = W * Dig_Mix(LBT::HEAD_DUST_R0_K, LBT::HEAD_DUST_R1_K, std::sqrt(u)) * (0.85f + 0.30f * H(mk + 3u));
					float const da = std::min(0.65f, LBT::HEAD_DUST_A * dust_mat_k * wet_k * burrow_k) * scale * (1.0f - u) * std::min(1.0f, u / 0.12f);
					Soil_Puff(px, py - rise, rad, da, H(mk + 4u), u, dust, pz - rise * 0.5f, now);
				}
			}
		} else {
			// Unliftable surface (pavement, road, bridge, water, ice, rock, wall): faint dust only, no soil lift or furrow.
			if (tr.Active && speed_k > 0.08f && scale > 0.15f) {
				Cell const cell = g.As_Cell();
				bool const wet_surf = Map.In_Radar(cell) && (Map[cell].Land_Type() == LAND_WATER || BadlandsFlood::Is_Closed(cell));
				float faint_rgb[3];
				if (wet_surf) {
					float const shade = Map.In_Radar(cell)
						? std::clamp(static_cast<float>(GpuTerrain_Cell_Shade(Map[cell])) / 127.0f, 0.35f, 1.15f)
						: 0.9f;
					faint_rgb[0] = std::min(1.0f, 0.72f * shade);
					faint_rgb[1] = std::min(1.0f, 0.76f * shade);
					faint_rgb[2] = std::min(1.0f, 0.80f * shade);
				} else {
					faint_rgb[0] = dust[0] * 0.86f + 0.08f;
					faint_rgb[1] = dust[1] * 0.86f + 0.08f;
					faint_rgb[2] = dust[2] * 0.86f + 0.08f;
				}
				float const ts = static_cast<float>(now_s - tr.StartSec);
				float const lpt_per_s = tr.LastSpeed / std::max(tr.LastTickDt, 0.008f);
				float const rate_prob = std::clamp(speed_k * (0.70f + 0.30f * size_k), 0.0f, 1.0f);
				int const mmax = static_cast<int>(std::floor(ts * LBT::FAINT_DUST_RATE));
				int const mmin = std::max(0, static_cast<int>(std::floor((ts - LBT::FAINT_DUST_LIFE_S) * LBT::FAINT_DUST_RATE)));
				for (int m = mmin; m <= mmax; ++m) {
					unsigned const mk = 9400u + static_cast<unsigned>(m) * 7u;
					if (H(mk) > rate_prob) {
						continue;
					}
					float const sm = static_cast<float>(m) / LBT::FAINT_DUST_RATE;
					float const age_d = ts - sm;
					if (age_d < 0.0f || age_d >= LBT::FAINT_DUST_LIFE_S) {
						continue;
					}
					float const u = age_d / LBT::FAINT_DUST_LIFE_S;
					float const off_f = (H(mk + 1u) - 0.35f) * 0.65f * W / LEPTONS_TO_PX - age_d * lpt_per_s;
					float const off_s = (H(mk + 2u) - 0.5f) * 0.70f * W / LEPTONS_TO_PX;
					Coord at(
						g.X + static_cast<int>(std::lround(fx * off_f + rx * off_s)),
						g.Y + static_cast<int>(std::lround(fy * off_f + ry * off_s)),
						g.Z);
					at.Z = Map.Get_Height_GL(at);
					if (BurrowTrail_Surface(at) != BurrowTrailMath::SurfaceMode::DUST_ONLY
						|| !BurrowTrail_Entitled_Node(tr.HouseId, at)) {
						continue;
					}
					float px = 0.0f, py = 0.0f, pz = 0.0f;
					Project_Burrow_Ground(at, g.Z, 3.0f, px, py, pz);
					float const rise = W * (0.04f + 0.18f * u);
					float const rad = W * Dig_Mix(LBT::FAINT_DUST_R0_K, LBT::FAINT_DUST_R1_K, std::sqrt(u)) * (0.85f + 0.30f * H(mk + 3u));
					float const da = std::min(0.32f, LBT::FAINT_DUST_A * wet_k * burrow_k) * scale * (1.0f - u) * std::min(1.0f, u / 0.14f);
					Soil_Puff(px, py - rise, rad, da, H(mk + 4u), u, faint_rgb, pz - rise * 0.5f, now);
				}
			}
		}
	}

	// Any enemy digger no longer actively detected loses its outline state at once so re-entry fades in fresh.
	for (auto it = _SensorOutlines.begin(); it != _SensorOutlines.end(); ) {
		if (it->second.Serial != _SensorOutlineSerial) {
			it = _SensorOutlines.erase(it);
		} else {
			++it;
		}
	}
}


// Direction to the sun in ground axes (x right, y toward the viewer, z up), from the engine's voxel light the way
// tactical.cpp's sun state takes it, so the goo catches the light the painted art and the shadows agree with.
void Goo_Sun_Update(void)
{
	Vector3 const l = VoxelLightSource;
	float const ll = std::sqrt(l.X * l.X + l.Y * l.Y + l.Z * l.Z);
	float s[3] = { LGO::FALLBACK_SUN[0], LGO::FALLBACK_SUN[1], LGO::FALLBACK_SUN[2] };
	if (ll >= 1.0e-4f) {
		float up_y = 0.866f;
		float up_z = 0.5f;
		IsoView::View_Up(up_y, up_z);
		float const vx = static_cast<float>(l.X) / ll;
		float const vy = static_cast<float>(l.Y) / ll;
		float const vz = static_cast<float>(l.Z) / ll;
		s[0] = vx;
		s[1] = -vy * up_z + vz * up_y;
		s[2] = vy * up_y + vz * up_z;
	}
	s[2] = std::max(s[2], LGO::SUN_MIN_Z);
	float const len = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
	for (int i = 0; i < 3; i++) {
		_GooSun[i] = s[i] / len;
	}
}


// One goo blob on the ground list (fs_cfx.sc kind 18). wet is 1 fresh .. 0 dried; strength is its overall opacity.
void Goo_Draw(float x, float y, float rad, float wet, float seed, float now, float r, float g, float b, float strength, float depth)
{
	GpuCfxShape s;
	s.List = GPU_CFX_GROUND;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_GOO;
	s.Age = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? 1.0f : 0.0f;
	s.Seed = seed;
	s.Time = now;
	s.R = r;
	s.G = g;
	s.B = b;
	s.A = strength;
	s.P[0] = rad;
	s.P[1] = std::clamp(wet, 0.0f, 1.0f);
	s.P[2] = _GooSun[0];
	s.P[3] = _GooSun[1];
	s.P[4] = _GooSun[2];
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.5f, depth);
}


// The faint Tiberium glow of fresh goo: additive, after the lights, so it stays visible at night (a little by day).
void Goo_Glow(float x, float y, float rad, float strength, float night, float depth)
{
	float const level = strength * LGO::GLOW_A * (LGO::GLOW_DAY + (1.0f - LGO::GLOW_DAY) * night);
	if (level < 0.004f) {
		return;
	}
	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_SCREEN;
	s.Kind = GPU_CFX_GLOW;
	s.R = LGO::GLOW_R;
	s.G = LGO::GLOW_G;
	s.B = LGO::GLOW_B;
	s.A = level;
	s.P[1] = 1.0f;
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.5f, depth);
}


// Visceroid slime: liquid goo marks (wet sheen, thick slow ripple, translucent rim, bubbles) that glisten while fresh and dry
// out over GLOSS_DRY of their life; marks were made on visible land only.
void Draw_Slime(float now, float alpha)
{
	if ((Viewdiag_Effects_Off() & VIEWDIAG_OFF_SLIME) != 0) {
		return;
	}
	float const life = LS::LIFE_S * static_cast<float>(TICKS_PER_SECOND);
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	int drawn = 0;
	for (int i = 0; i < LS::POOL && drawn < LS::MAX_DRAWN; i++) {
		SlimeMark & m = _Slime[i];
		if (!m.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - m.Frame) + alpha;
		if (age < 0.0f) {
			continue;
		}
		if (age >= life) {
			m.Used = false;
			continue;
		}
		if (!Visible(m.At)) {
			continue;
		}
		float const u = age / life;
		float const fresh = std::min(1.0f, u / LS::FRESH);
		float x, y;
		Project(m.At, x, y);
		float const rad = LS::RADIUS_PX * m.K * (0.85f + 0.15f * fresh);
		float const depth = Ground_Depth(m.At, LS::DEPTH_MARGIN);
		float const wet = std::clamp(1.0f - u / LS::GLOSS_DRY, 0.0f, 1.0f);
		float const strength = LS::BODY_A * (1.0f - u) * (1.0f - u * 0.4f) * fresh;
		Goo_Draw(x, y, rad, wet, ShaderFX::Hash(m.Seed, 3u), now, LS::BODY_R, LS::BODY_G, LS::BODY_B, strength, depth);
		if (u < LGO::GLOW_LIFE) {
			Goo_Glow(x, y, rad * 0.8f, (1.0f - u / LGO::GLOW_LIFE) * fresh, night, depth);
		}
		drawn++;
	}
}


// Chem Spray puddles. Each CHEMSPLT animation alive (the Chemical warhead's splash) leaves one green puddle where it
// burst; the animation is matched by address and place so one burst makes one puddle. A burst on or near a live puddle
// wets that one again instead of stacking another on it.
bool Is_Chem_Splash(AnimClass const & a)
{
	return a.Class != nullptr && Contains_No_Case(a.Class->Name(), "CHEMSPLT");
}


void Track_Puddles(void)
{
	int const life = static_cast<int>(LGO::PUDDLE_LIFE_S * static_cast<float>(TICKS_PER_SECOND));
	int const settled = static_cast<int>(LGO::PUDDLE_SPREAD_S * static_cast<float>(TICKS_PER_SECOND) + 0.5f);
	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass const * a = Anims[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo || !Is_Chem_Splash(*a)) {
			continue;
		}
		Coord const at = a->Get_Coord();
		bool known = false;
		for (int k = 0; k < LGO::PUDDLES; k++) {
			GooPuddle & p = _Puddles[k];
			if (p.Used && p.Source == a && p.Hit.X == at.X && p.Hit.Y == at.Y && Frame - p.LastSeen <= 6) {
				p.LastSeen = Frame;
				known = true;
				break;
			}
		}
		if (known || !Visible(at) || Map[at.As_Cell()].Land_Type() == LAND_WATER) {
			continue;
		}
		int const ground = Map.Get_Height_GL(at);
		if (at.Z - ground > LGO::PUDDLE_MAX_LIFT) {
			continue;
		}
		GooPuddle * merge = nullptr;
		for (int k = 0; k < LGO::PUDDLES && merge == nullptr; k++) {
			GooPuddle & p = _Puddles[k];
			if (p.Used && Frame - p.Frame < life && std::abs(p.At.X - at.X) <= LGO::PUDDLE_MERGE_LEPTONS
				&& std::abs(p.At.Y - at.Y) <= LGO::PUDDLE_MERGE_LEPTONS) {
				merge = &p;
			}
		}
		if (merge != nullptr) {
			merge->Frame = std::max(merge->Frame, Frame - settled);
			merge->Hit = at;
			merge->LastSeen = Frame;
			merge->Source = a;
			continue;
		}
		GooPuddle & p = _Puddles[_PuddleHead];
		_PuddleHead = (_PuddleHead + 1) % LGO::PUDDLES;
		p.At = at;
		p.At.Z = ground;
		p.Hit = at;
		p.Frame = Frame;
		p.LastSeen = Frame;
		p.Source = a;
		p.Seed = static_cast<unsigned>(at.X) * 73856093u ^ static_cast<unsigned>(at.Y) * 19349663u ^ static_cast<unsigned>(Frame) * 83492791u;
		p.K = 0.8f + 0.4f * ShaderFX::Hash(p.Seed, 7u);
		p.Used = true;
	}
}


void Draw_Puddles(float now, float alpha)
{
	float const life = LGO::PUDDLE_LIFE_S * static_cast<float>(TICKS_PER_SECOND);
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	for (int i = 0; i < LGO::PUDDLES; i++) {
		GooPuddle & p = _Puddles[i];
		if (!p.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - p.Frame) + alpha;
		if (age < 0.0f) {
			continue;
		}
		if (age >= life) {
			p.Used = false;
			continue;
		}
		if (!Visible(p.At)) {
			continue;
		}
		float const u = age / life;
		float const secs = age / static_cast<float>(TICKS_PER_SECOND);
		float const spread = std::min(1.0f, secs / LGO::PUDDLE_SPREAD_S);
		float const rad = LGO::PUDDLE_RADIUS_PX * p.K * (0.45f + 0.55f * (1.0f - (1.0f - spread) * (1.0f - spread)));
		float const fresh = std::min(1.0f, secs / LGO::PUDDLE_FRESH_S);
		float const fade = 1.0f - std::max(0.0f, (u - 0.75f) / 0.25f);
		float const wet = std::clamp(1.0f - u / LGO::PUDDLE_DRY, 0.0f, 1.0f);
		float x, y;
		Project(p.At, x, y);
		float const depth = Ground_Depth(p.At, LS::DEPTH_MARGIN);
		Goo_Draw(x, y, rad, wet, ShaderFX::Hash(p.Seed, 3u), now, LGO::PUDDLE_R, LGO::PUDDLE_G, LGO::PUDDLE_B, LGO::PUDDLE_A * fresh * fade, depth);
		if (u < LGO::GLOW_LIFE) {
			Goo_Glow(x, y, rad * 0.8f, (1.0f - u / LGO::GLOW_LIFE) * fresh, night, depth);
		}
	}
}


// Pressed snow: dark blue-shadowed marks on the ground layer, fading on the snow clock (game time, moderated in snowfall).
void Draw_Prints(float now)
{
	float wet = 0.0f, rain = 0.0f, snowfall = 0.0f, film = 0.0f;
	IonStormClass::Render_Surface_State(wet, rain, snowfall, film);
	float const snow_rate = std::clamp(snowfall, 0.0f, 1.0f);
	double const wall = RenderInterp::Game_Seconds();
	if (_PrintWall >= 0.0) {
		float const dt = std::clamp(static_cast<float>(wall - _PrintWall), 0.0f, 1.0f);
		_PrintClock += dt * (1.0f + LP::SNOWFALL_RATE * snow_rate);
	}
	_PrintWall = wall;
	// Pressed snow is a daylight colour: at night it takes the ground's share, or the prints show paler than the snow.
	float tint[3];
	float shade[3];
	IonStormClass::Render_Night_Tint(tint);
	NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, shade);
	GpuSunState sun;
	bool const lit = GpuSprite_Get_Sun(sun);
	int drawn = 0;
	int quads = 0;
	for (int i = 0; i < LP::POOL && drawn < LP::MAX_DRAWN && quads < LP::MAX_QUADS; i++) {
		PrintMark & m = _Prints[i];
		if (!m.Used) {
			continue;
		}
		float const age = std::max(0.0f, _PrintClock - m.Stamp);
		if (age >= LP::LIFE_S) {
			m.Used = false;
			continue;
		}
		if (!Visible(m.At)) {
			continue;
		}
		float const u = age / LP::LIFE_S;
		// Hold crisp pressed-snow legibility across early/mid life before smoothly filling in toward the end.
		float const life_fade = (1.0f - u * u) * std::clamp((1.0f - u) * 2.25f, 0.0f, 1.0f);
		float const alpha = m.A * life_fade * std::min(1.0f, age / LP::FRESH_S);
		if (alpha <= 0.005f) {
			continue;
		}
		if (!GpuCfx_Can_Record(1)) {
			break;
		}
		float x, y;
		if (Options.HdArtwork) {
			Cell const cell = m.At.As_Cell();
			CellClass const & cellptr = Map[cell];
			bool const soft = GpuTerrain_Soft_Cell_Meshed(cell.X, cell.Y);
			double const lift = soft ? GpuTerrain_Soft_Delta_Levels(m.At.X, m.At.Y) * TrackMath::LEVEL_LEPTON_D : 0.0;
			int const low_lift = (Overlay_Is_Any_Low_Bridge(cellptr.Overlay) || Low_Bridge_End_Index(cellptr.Overlay) > 0)
				? LowBridge3D::Lift_Leptons(cellptr, m.At.X & 0xFF, m.At.Y & 0xFF)
				: 0;
			double const height = Map.Get_Height_GL(m.At) + lift + static_cast<double>(low_lift);
			TrackMath::Project_World(m.At.X, m.At.Y, height, TacticalMap->TacPixelX, TacticalMap->TacPixelY, x, y);
			if (x < -6.0f || y < -6.0f || x > TacticalRect.Width + 6.0f || y > TacticalRect.Height + 6.0f) continue;
			bool const slope = soft || cellptr.Ramp != 0 || low_lift > 0;
			float const depth = slope ? -float(height * TrackMath::Z_PX_PER_LEPTON) - TrackMath::DEPTH_MARGIN_SLOPE
				: Ground_Depth(m.At, LP::DEPTH_MARGIN);
			GpuCfx_Boot_Print(x, y, depth, m.Heading, m.Left, true, shade, alpha,
				lit ? sun.Ground[0] : -0.45f, lit ? sun.Ground[1] : -0.50f);
			++quads;
			++drawn;
			continue;
		}
		Project(m.At, x, y);
		float const depth = Ground_Depth(m.At, LP::DEPTH_MARGIN);
		GpuCfxShape s;
		s.List = GPU_CFX_GROUND;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_STAIN;
		s.Seed = ShaderFX::Hash(m.Seed, 7u);
		s.Time = now;
		s.R = LP::R * shade[0];
		s.G = LP::G * shade[1];
		s.B = LP::B * shade[2];
		s.A = alpha;
		// Tighter raggedness + compact 1.10x box sharpens track edge falloff in screen pixels.
		s.P[2] = 0.12f;
		GpuCfx_Box(s, x + 0.5f, y + 0.5f, m.Rx * 1.10f, m.Ry * 1.10f, depth);
		quads++;
		if (m.Rx >= 2.8f && quads < LP::MAX_QUADS && GpuCfx_Can_Record(1)) {
			// Crisp pressed-rut shoulder band reinforces the outer tread/tire wall for sharp edge contrast.
			GpuCfxShape rim = s;
			rim.Kind = GPU_CFX_RING;
			rim.A = std::min(1.0f, alpha * 0.44f);
			rim.P[2] = 0.58f;
			rim.P[3] = 0.28f;
			GpuCfx_Box(rim, x + 0.5f, y + 0.5f, m.Rx * 1.06f, m.Ry * 1.06f, depth);
			quads++;
		}
		drawn++;
	}
}


// What kind of shader wake a unit carries now: 0 none, 1 amphibious or floating hull, 2 hover craft (the
// cushion hoverfx.cpp asks for), 3 levitating craft. An animal makes one only
// while it swims.
int Wake_Kind(UnitClass const * u)
{
	namespace LW = ShaderFxLook::Wake;
	if (u == nullptr || !u->IsActive || u->IsInLimbo || u->IsSinking || u->IsInTransport || u->Class == nullptr || u->IsOnBridge
		|| ShaderFX::Is_Underground_Or_Buried(u->In_Which_Layer() == LAYER_UNDERGROUND, u->HeightAGL)) {
		return 0;
	}
	int kind = 0;
	if (u->Locomotion != nullptr) {
		IPersistPtr loco(u->Locomotion);
		CLSID clsid;
		if (SUCCEEDED(loco->GetClassID(&clsid))) {
			if (clsid == CLSID_HoverLocomotion) {
				kind = 2;
			} else if (clsid == CLSID_LevitateLocomotion) {
				kind = 3;
			}
		}
	}
	if (kind == 0 && (u->Class->Speed == SPEED_AMPHIBIOUS || u->Class->Speed == SPEED_FLOAT)) {
		kind = 1;
	}
	if (kind == 0 || (u->Class->HabitatTerms.IsLocked && (kind == 3 || u->HideDepth > 0 || !u->Locomotion->Is_Moving()))) {
		return 0;
	}
	if (kind == 1 && u->HeightAGL > LW::MAX_HEIGHT) {
		return 0;
	}
	if (kind == 2 && (u->HeightAGL <= 0 || u->Cloak != UNCLOAKED)) {
		return 0;
	}
	if (MainWindow && !Debug_Map && const_cast<UnitClass *>(u)->Visual_Character() == VISUAL_HIDDEN) {
		return 0;
	}
	CellClass const & cell = Map[Draw_Position(u).As_Cell()];
	bool const on_water_cell = (cell.Land_Type() == LAND_WATER || cell.Is_Tile_With_Water());
	if (!on_water_cell && !(kind == 1 && AmphibFX::Is_Amphibious(*u) && AmphibFX::Wake_Factor(*u) > 0.02f)) {
		return 0;
	}
	return kind;
}


// Water wake under amphibious, floating and levitating hulls, drawn through the hover cushion's water shapes.
void Draw_Wakes(void)
{
	namespace LW = ShaderFxLook::Wake;
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass const * u = Units[i];
		int const kind = Wake_Kind(u);
		if (kind != 1 && kind != 3) {
			continue;
		}
		float const wake_fade = (kind == 1 && AmphibFX::Is_Amphibious(*u)) ? AmphibFX::Wake_Factor(*u) : 1.0f;
		if (wake_fade <= 0.02f) {
			continue;
		}
		Coord at = Draw_Position(u);
		if (!Visible(at)) {
			continue;
		}
		float speed = 0.0f;
		auto found = _UnitTracks.find(u->ID);
		if (found != _UnitTracks.end()) {
			Coord d = found->second.Curr - found->second.Prev;
			d.Z = 0;
			speed = static_cast<float>(d.Length()) / static_cast<float>(std::max(found->second.Gap, 1));
		}
		bool const moving = speed > LW::MOVING_SPEED;
		at.Z = Map.Get_Height_GL(at);
		float x, y;
		Project(at, x, y);
		ShaderFX::Hover_Cushion(x, y, true, moving, static_cast<int>(u->PrimaryFacing.Current().As_Dir8()),
			static_cast<unsigned>(reinterpret_cast<uintptr_t>(u)) >> 4, (moving ? 1.0f : LW::IDLE_STRENGTH) * wake_fade, LW::RADIUS_SCALE, u);
	}
}


// Shimmer over vehicles and structures in red health (they burn: CombatFX draws their flicker).
void Draw_Burning(void)
{
	namespace LH = ShaderFxLook::Heat;
	if (Rule == nullptr) {
		return;
	}
	float const red = static_cast<float>(Rule->ConditionRed);
	for (int i = 0; i < Technos.Count() && _Shimmers < LH::MAX_SHIMMERS; i++) {
		TechnoClass const * t = Technos[i];
		if (t == nullptr || !t->IsActive || t->IsInLimbo || t->Strength <= 0 || t->RTTI == RTTI_INFANTRY || t->RTTI == RTTI_AIRCRAFT) {
			continue;
		}
		if (t->Cloak != UNCLOAKED || static_cast<float>(t->Get_Health_Ratio()) > red) {
			continue;
		}
		if (t->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(t)->CurrentTube >= 0) {
			continue;		// Riding a map tunnel, under the hill.
		}
		if (MainWindow && !Debug_Map && const_cast<TechnoClass *>(t)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		bool const building = (t->RTTI == RTTI_BUILDING);
		Shimmer(t->Center_Coord(), LH::BURN_LIFT_PX * (building ? 1.6f : 1.0f), LH::BURN_RX * (building ? 1.5f : 1.0f), LH::BURN_RY * (building ? 1.4f : 1.0f),
			LH::BURN_PX, static_cast<unsigned>(t->ID));
	}
}


// Faint shimmer above fresh explosions, for their flash light's life.
void Draw_Blast_Shimmer(void)
{
	namespace LH = ShaderFxLook::Heat;
	auto const & lights = LightSourceClass::Get_Dynamic_Lights();
	for (int i = 0; i < lights.Count() && _Shimmers < LH::MAX_SHIMMERS; i++) {
		auto const & l = lights[i];
		if (l.Kind != DLIGHT_EXPLOSION || l.RemainingFrames <= 0) {
			continue;
		}
		float const life = std::clamp(static_cast<float>(l.RemainingFrames) / static_cast<float>(std::max(1, l.TotalFrames)), 0.0f, 1.0f);
		Shimmer(l.Position, LH::BLAST_LIFT_PX, LH::BLAST_RX, LH::BLAST_RY, LH::BLAST_PX * life,
			static_cast<unsigned>(l.Position.X) * 31u + static_cast<unsigned>(l.Position.Y));
	}
}



// Floaters: a soft Tiberium-green light on the ground under each one at night, brighter for a moment as it discharges.
void Floater_Lights(float alpha)
{
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	if (night < 0.03f) {
		return;
	}
	float const swell = std::sin(Clock() * LF::LIGHT_PULSE_HZ * 6.2831853f);
	int count = 0;
	for (int i = 0; i < Units.Count() && count < LF::MAX_LIGHTS; i++) {
		UnitClass const * u = Units[i];
		if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->Class == nullptr || !u->Class->IsJellyfish
			|| ShaderFX::Is_Underground_Or_Buried(u->In_Which_Layer() == LAYER_UNDERGROUND, u->HeightAGL)) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<UnitClass *>(u)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		Coord at = Draw_Position(u);
		if (!Visible(at)) {
			continue;
		}
		float boost = 1.0f;
		for (int n = 0; n < LF::EVENTS; n++) {
			if (_Discharges[n].Used && _Discharges[n].Unit == u->ID) {
				boost += (LF::LIGHT_BOOST - 1.0f) * Discharge_Level(_Discharges[n], alpha);
			}
		}
		float const s = LF::LIGHT_NIGHT * night * boost * (1.0f + LF::LIGHT_PULSE * swell) * Dev_Look(DEVLOOK_TIBERIUM);
		GpuWorldLight l;
		l.Kind = GPU_LIGHT_POINT;
		l.X = static_cast<float>(at.X);
		l.Y = static_cast<float>(at.Y);
		l.Z = static_cast<float>(Map.Get_Height_GL(at)) + LF::LIGHT_HEIGHT;
		l.Reach = static_cast<float>(CELL_LEPTON) * LF::LIGHT_REACH_CELLS;
		l.KZ = 1.0f;
		l.R = std::min(0.9f, LF::LIGHT_R * s);
		l.G = std::min(0.9f, LF::LIGHT_G * s);
		l.B = std::min(0.9f, LF::LIGHT_B * s);
		GpuLight_Add(GPU_LIGHT_WORLD, l);
		count++;
	}
}


// Visceroids: a faint Tiberium-green light on the ground under each one at night, swelling slowly with its own phase.
void Visceroid_Lights(void)
{
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	if (night < 0.03f) {
		return;
	}
	float const clock = Clock();
	int count = 0;
	for (int i = 0; i < Units.Count() && count < LGO::MAX_LIGHTS; i++) {
		UnitClass const * u = Units[i];
		if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->Class == nullptr
			|| !(u->Class->IsSmallVisceroid || u->Class->IsLargeVisceroid)
			|| ShaderFX::Is_Underground_Or_Buried(u->In_Which_Layer() == LAYER_UNDERGROUND, u->HeightAGL)) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<UnitClass *>(u)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		Coord at = Draw_Position(u);
		if (!Visible(at)) {
			continue;
		}
		float const phase = ShaderFX::Hash(static_cast<unsigned>(u->ID), 9157u) * 6.2831853f;
		float const swell = std::sin(clock * LGO::LIGHT_PULSE_HZ * 6.2831853f + phase);
		float const size = u->Class->IsLargeVisceroid ? 1.4f : 1.0f;
		float const s = LGO::LIGHT_NIGHT * night * size * (1.0f + LGO::LIGHT_PULSE * swell) * Dev_Look(DEVLOOK_TIBERIUM);
		GpuWorldLight l;
		l.Kind = GPU_LIGHT_POINT;
		l.X = static_cast<float>(at.X);
		l.Y = static_cast<float>(at.Y);
		l.Z = static_cast<float>(Map.Get_Height_GL(at)) + LGO::LIGHT_HEIGHT;
		l.Reach = static_cast<float>(CELL_LEPTON) * LGO::LIGHT_REACH_CELLS * size;
		l.KZ = 1.0f;
		l.R = std::min(0.9f, LGO::LIGHT_R * s);
		l.G = std::min(0.9f, LGO::LIGHT_G * s);
		l.B = std::min(0.9f, LGO::LIGHT_B * s);
		GpuLight_Add(GPU_LIGHT_WORLD, l);
		count++;
	}
}


// The animals with WildGlow=: a faint light on the ground under each that is not hidden or still in its drop pod, by night or in an ion storm.
void Wild_Lights(void)
{
	namespace LA = ShaderFxLook::Fauna;
	int count = 0;
	auto const add = [&count](FootClass const * f) {
		if (f == nullptr || !f->IsActive || f->IsInLimbo || f->Strength <= 0 || f->TClass == nullptr || !f->TClass->HabitatTerms.IsLocked
			|| Wildlife::Is_Hidden(f) || Habitat::Is_In_Pod(*f) || ShaderFX::Is_Underground_Or_Buried(f->In_Which_Layer() == LAYER_UNDERGROUND, f->HeightAGL)) {
			return;
		}
		WildLight::Glow glow;
		if (!WildLight::Glow_Of(*f, glow) || glow.Rgb[0] + glow.Rgb[1] + glow.Rgb[2] <= 0.0f) {
			return;
		}
		float s = glow.Power * glow.Darkness * glow.Factor * Dev_Look(DEVLOOK_TIBERIUM);
		if (f->RTTI == RTTI_UNIT) {
			UnitClass const & u = static_cast<UnitClass const &>(*f);
			s *= 1.0f - std::clamp(static_cast<float>(u.HideDepth) / static_cast<float>(std::max(u.Class->HideFrames, 1)), 0.0f, 1.0f);
		}
		if (s < 0.002f || (MainWindow && !Debug_Map && const_cast<FootClass *>(f)->Visual_Character() == VISUAL_HIDDEN)) {
			return;
		}
		Coord const at = Draw_Position(f);
		if (!Visible(at)) {
			return;
		}
		GpuWorldLight l;
		l.Kind = GPU_LIGHT_POINT;
		l.X = static_cast<float>(at.X);
		l.Y = static_cast<float>(at.Y);
		l.Reach = static_cast<float>(CELL_LEPTON) * glow.Reach;
		l.Z = static_cast<float>(Map.Get_Height_GL(at)) + std::min(LA::LIGHT_HEIGHT, l.Reach * LA::LIGHT_HEIGHT_SHARE);
		l.KZ = 1.0f;
		l.R = std::min(0.9f, glow.Rgb[0] * s);
		l.G = std::min(0.9f, glow.Rgb[1] * s);
		l.B = std::min(0.9f, glow.Rgb[2] * s);
		GpuLight_Add(GPU_LIGHT_WORLD, l);
		count++;
	};
	for (int i = 0; i < Units.Count() && count < LA::MAX_LIGHTS; i++) {
		add(Units[i]);
	}
	for (int i = 0; i < Infantry.Count() && count < LA::MAX_LIGHTS; i++) {
		add(Infantry[i]);
	}
}


namespace LE = ShaderFxLook::Emp;

bool Is_Emp_Ball(BulletClass const * b)
{
	return Bullet_Visual_Kind(b) == SpriteReplace::BULLET_VIS_PULSE_BALL;
}


// A crisp jagged crackling EMP arc between two view points; it is redrawn differently at ARC_STEP_HZ.
void Emp_Arc_Styled(float x0, float y0, float x1, float y1, float z0, float z1, unsigned seed, float now, float a, float core_px, float glow_px, float jag_px, float r, float g, float b)
{
	if (_Bolts >= LB::MAX_BOLT_SEGMENTS - 2 || a <= 0.01f) {
		return;
	}
	bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	float const hz = reduced ? (LE::ARC_STEP_HZ * 0.4f) : LE::ARC_STEP_HZ;
	unsigned const step = static_cast<unsigned>(now * hz);
	float const dx = x1 - x0;
	float const dy = y1 - y0;
	float const len = std::max(std::sqrt(dx * dx + dy * dy), 1.0f);
	int const segs = (len > 14.0f) ? 2 : 1;
	float const j = (ShaderFX::Hash(seed ^ step, 91u) * 2.0f - 1.0f) * jag_px * 0.65f;
	float const mx = x0 + dx * 0.5f - dy / len * j;
	float const my = y0 + dy * 0.5f + dx / len * j;
	float const mz = 0.5f * (z0 + z1);
	float const px[3] = { x0, (segs == 2) ? mx : x1, x1 };
	float const py[3] = { y0, (segs == 2) ? my : y1, y1 };
	float const pz[3] = { z0, (segs == 2) ? mz : z1, z1 };
	for (int n = 0; n < segs; n++) {
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_SCREEN;
		s.Kind = GPU_CFX_LIGHTNING;
		s.Seed = ShaderFX::Hash(seed ^ step, 80u + static_cast<unsigned>(n));
		s.Age = 0.0f;
		s.Time = now;
		s.R = r;
		s.G = g;
		s.B = b;
		s.A = a;
		s.P[1] = core_px;
		s.P[2] = glow_px;
		s.P[3] = (segs == 2) ? (jag_px * 0.85f) : jag_px;
		s.P[4] = 0.0f;
		float const pad = s.P[2] * 3.1f + s.P[1] * 2.0f;
		float const across = s.P[3] + pad;
		GpuCfx_Line(s, px[n], py[n], px[n + 1], py[n + 1], across, pad, pz[n], pz[n + 1]);
		_Bolts++;
	}
}


void Emp_Arc(float x0, float y0, float x1, float y1, float z, unsigned seed, float now, float a)
{
	Emp_Arc_Styled(x0, y0, x1, y1, z, z, seed, now, a, LE::ARC_CORE_PX, LE::ARC_GLOW_PX, LE::JAG_PX, LE::R, LE::G, LE::B);
}


// The pulse ball in flight (PulsPr / PULSBALL): vivid crackling electrical plasma orb, ionised trail, forked arcs and ground glow, replacing PULSBALL.SHP.
void Draw_Emp_Balls(float now, float alpha)
{
	if (Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return;
	}
	for (int i = 0; i < Bullets.Count(); i++) {
		BulletClass const * b = Bullets[i];
		if (b == nullptr || !b->IsActive || b->IsInLimbo || !Is_Emp_Ball(b)) {
			continue;
		}
		auto found = _Bullets.find(b->ID);
		if (found == _Bullets.end() || found->second.Object != b) {
			continue;
		}
		Tracked const & t = found->second;
		Coord const at = Lerp(t.Prev, t.Curr, alpha);
		if (!Visible(at)) {
			continue;
		}
		float hx, hy, px, py;
		Project(at, hx, hy);
		Project(t.Prev, px, py);
		float dx = px - hx;
		float dy = py - hy;
		float const len = std::sqrt(dx * dx + dy * dy);
		if (len > 0.5f) {
			dx /= len;
			dy /= len;
		} else {
			dx = 0.0f;
			dy = 1.0f;
		}
		unsigned const id = static_cast<unsigned>(b->ID);
		float const z = Depth(at, 8.0f);
		if (_Beams < LB::MAX_BEAMS - 2) {
			for (int n = 0; n < 2; n++) {
				GpuCfxShape s;
				s.List = GPU_CFX_LIGHT;
				s.Blend = GPU_CFX_SCREEN;
				s.Kind = GPU_CFX_PLASMA;
				s.Seed = ShaderFX::Hash(id, 11u + static_cast<unsigned>(n));
				s.Time = now;
				s.R = (n == 0) ? LE::VIOLET_R : 0.68f;
				s.G = (n == 0) ? 0.64f : 0.94f;
				s.B = 1.0f;
				s.A = (n == 0) ? std::min(1.0f, LE::HALO_A * 1.25f) : std::min(1.0f, LE::TRAIL_A * 1.35f);
				s.P[0] = (n == 0) ? LE::TAIL_PX : LE::TAIL_PX * 2.1f;
				s.P[1] = (n == 0) ? LE::HEAD_PX * 1.28f : LE::HEAD_PX * 0.58f;
				GpuCfx_Oriented(s, hx, hy, dx, dy, -s.P[1] * 2.5f, s.P[0] + s.P[1], s.P[1] * 2.5f, z, z);
				_Beams++;
			}
			// Outer electric cobalt corona + incandescent white-cyan inner core replacing PULSBALL.SHP sprite silhouette.
			GpuCfxShape corona;
			corona.List = GPU_CFX_LIGHT;
			corona.Blend = GPU_CFX_SCREEN;
			corona.Kind = GPU_CFX_GLOW;
			corona.Seed = ShaderFX::Hash(id, 17u);
			corona.Time = now;
			corona.R = 0.34f;
			corona.G = 0.68f;
			corona.B = 1.0f;
			corona.A = 0.72f;
			corona.P[1] = 1.35f;
			GpuCfx_Box(corona, hx + 0.5f, hy + 0.5f, LE::HEAD_PX * 2.35f, LE::HEAD_PX * 2.15f, z);

			GpuCfxShape core;
			core.List = GPU_CFX_LIGHT;
			core.Blend = GPU_CFX_SCREEN;
			core.Kind = GPU_CFX_GLOW;
			core.Seed = ShaderFX::Hash(id, 19u);
			core.Time = now;
			core.R = 0.84f;
			core.G = 0.97f;
			core.B = 1.0f;
			core.A = 0.98f;
			core.P[1] = 2.5f;
			GpuCfx_Box(core, hx + 0.5f, hy + 0.5f, LE::HEAD_PX * 1.45f, LE::HEAD_PX * 1.45f, z + 1.0f);
		}
		unsigned const step = static_cast<unsigned>(now * LE::ARC_STEP_HZ);
		for (int n = 0; n < LE::BALL_ARCS + 2; n++) {
			float const ang = ShaderFX::Hash(id ^ step, 20u + static_cast<unsigned>(n)) * 6.2831853f;
			float const reach = LE::BALL_ARC_PX * (0.60f + 0.70f * ShaderFX::Hash(id ^ step, 30u + static_cast<unsigned>(n)));
			float const ex = hx + std::cos(ang) * reach;
			float const ey = hy + std::sin(ang) * reach * 0.82f;
			Emp_Arc_Styled(hx, hy, ex, ey, z, z, id + static_cast<unsigned>(n) * 131u, now, LE::ARC_A,
				LE::BOLT_CORE_PX * 0.78f, LE::BOLT_GLOW_PX * 0.72f, LE::JAG_PX * 1.15f, LE::R, LE::G, LE::B);
			if ((n & 1) == 0) {
				float const fang = ang + (ShaderFX::Hash(id ^ step, 40u + static_cast<unsigned>(n)) - 0.5f) * 1.35f;
				float const freach = reach * 0.52f;
				float const mx = hx + (ex - hx) * 0.58f;
				float const my = hy + (ey - hy) * 0.58f;
				Emp_Arc(mx, my, mx + std::cos(fang) * freach, my + std::sin(fang) * freach * 0.82f, z,
					id + static_cast<unsigned>(n) * 197u, now, LE::ARC_A * 0.78f);
			}
		}
		Coord g = at;
		g.Z = Map.Get_Height_GL(at);
		Ion_Ground_Shape(g, GPU_CFX_LIGHT, GPU_CFX_GLOW, LE::R, LE::G, LE::B, LE::GROUND_GLOW_A, LE::GROUND_GLOW_PX, 0.0f, 0.0f,
			ShaderFX::Hash(id, 5u), now);
	}
}


/*
 * The EM pulse's picture is the animation of 1999 that its warhead plays: PULSEFX1 or PULSEFX2 for the cannon, MEMPFX for the mobile pulse.
 * The animation says which one it is and how far it has come; its shapes are drawn again at the view's own resolution (fs_cfx.sc kind 40): the
 * flash upright, the disc and the ring over the ground out to the edge of the effect area. A pulse that came without one shows PULSEFX1.
 */
enum EmpPictureKind
{
	EMP_PICTURE_NONE,
	EMP_PICTURE_VIOLET,
	EMP_PICTURE_CYAN,
	EMP_PICTURE_RING
};

struct EmpPicture
{
	EmpPictureKind Kind;
	float Frame;			// Of its animation, smoothed between game frames.
};

unsigned _EmpAnimated[LE::PULSES] = {};		// Pulses whose animation has been seen: nothing takes its place once it is over.
int _EmpAnimatedNext = 0;
unsigned _EmpBare[LE::PULSES] = {};			// Pulses that have none, whose disc has been begun in its place.
int _EmpBareNext = 0;

float Anim_Progress_Now(AnimClass const & anim, float alpha);
Coord Front_Point(Coord const & at, float radius_px, float phi);


EmpPicture Emp_Picture_Of(AnimClass const & anim, float alpha)
{
	if (anim.Class == nullptr) {
		return EmpPicture{ EMP_PICTURE_NONE, 0.0f };
	}
	auto const is = [&anim](char const * name) {
		return SpriteReplace::Match_Any(anim.Class->Name(), anim.Class->Graphic_Name(), name);
	};
	EmpPictureKind const kind = is("PULSEFX1") ? EMP_PICTURE_VIOLET : (is("PULSEFX2") ? EMP_PICTURE_CYAN : (is("MEMPFX") ? EMP_PICTURE_RING : EMP_PICTURE_NONE));
	return EmpPicture{ kind, (kind != EMP_PICTURE_NONE) ? Anim_Progress_Now(anim, alpha) * static_cast<float>(anim.Class->Stages) : 0.0f };
}


// Did this animation begin with a pulse of that age? Another shot at the same cell has one of its own.
bool Emp_Began_With(AnimClass const & anim, int age)
{
	int const rate = anim.Fetch_Rate();
	int const ticks = (anim.Fetch_Stage() + 1) * rate - anim.Fetch_Timer();
	return rate > 0 && std::abs(ticks - age) <= 1;
}


// What a pulse shows at this moment; false when it has nothing to show any more.
bool Emp_Picture_Now(EMPulseClass const & pulse, float alpha, EmpPicture & out)
{
	int const age = pulse.Frames_Alive();
	if (pulse.Radius_Cells() <= 0 || age < 0 || age >= EmpFxMath::PICTURE_TICKS) {
		return false;
	}
	Cell const cell = pulse.Center_Cell();
	unsigned const key = Coord_Key(Coord(cell.X, cell.Y, Frame - age));
	auto const is_noted = [key](unsigned const (& keys)[LE::PULSES]) { return std::find(std::begin(keys), std::end(keys), key) != std::end(keys); };
	auto const note = [key](unsigned (& keys)[LE::PULSES], int & next) {
		keys[next] = key;
		next = (next + 1) % LE::PULSES;
	};
	bool const animated = is_noted(_EmpAnimated);
	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass const * a = Anims[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo || a->Center_Coord().As_Cell() != cell || !Emp_Began_With(*a, age)) {
			continue;
		}
		out = Emp_Picture_Of(*a, alpha);
		if (out.Kind != EMP_PICTURE_NONE) {
			if (!animated) {
				note(_EmpAnimated, _EmpAnimatedNext);
			}
			return true;
		}
	}
	if (animated) {
		return false;
	}
	if (!is_noted(_EmpBare)) {
		if (age >= static_cast<int>(EmpFxMath::RING_FRAMES)) {
			return false;		// Its animation may have ended before the game was saved.
		}
		note(_EmpBare, _EmpBareNext);
	}
	out = EmpPicture{ EMP_PICTURE_VIOLET, static_cast<float>(age) + alpha };
	return out.Frame < EmpFxMath::VIOLET_FRAMES;
}


// Lays a shape over the ground out to reach_px, a quad for each cell of it that is seen, so that it follows slopes and goes round the feet of
// what stands in it. Its local coordinates are pixels on the ground from the middle, along the view's axes.
void Draw_Emp_Ground(GpuCfxShape const & s, Coord const & at, float reach_px)
{
	struct Corner
	{
		bool Set;
		float X, Y, Z, Lx, Ly;
	};
	Cell const mid = at.As_Cell();
	float const cell_px = EmpFxMath::Full_Radius_Px(1);
	int const n = std::min(static_cast<int>(reach_px / cell_px) + 2, LE::PULSE_MAX_CELLS);
	int const side = 2 * n + 2;
	std::vector<Corner> corners(static_cast<size_t>(side) * static_cast<size_t>(side));
	auto const local_x = [&at](Coord const & c) { return static_cast<float>((c.X - at.X) - (c.Y - at.Y)) * 0.70710678f * LEPTONS_TO_PX; };
	auto const local_y = [&at](Coord const & c) { return static_cast<float>((c.X - at.X) + (c.Y - at.Y)) * 0.70710678f * LEPTONS_TO_PX; };
	auto const corner = [&](int i, int j) -> Corner const & {
		Corner & c = corners[static_cast<size_t>(j) * static_cast<size_t>(side) + static_cast<size_t>(i)];
		if (!c.Set) {
			Coord p((mid.X - n + i) * CELL_LEPTON_W, (mid.Y - n + j) * CELL_LEPTON_H, 0);
			p.Z = Map.Get_Height_GL(p);
			Project(p, c.X, c.Y);
			c.Z = Ground_Depth(p, LE::PULSE_RISE);
			c.Lx = local_x(p);
			c.Ly = local_y(p);
			c.Set = true;
		}
		return c;
	};
	float const view_w = static_cast<float>(TacticalRect.Width);
	float const view_h = static_cast<float>(TacticalRect.Height);
	for (int j = 0; j < side - 1; j++) {
		for (int i = 0; i < side - 1; i++) {
			Cell const cell(mid.X - n + i, mid.Y - n + j);
			Coord c = cell.As_Coord();
			if (std::hypot(local_x(c), local_y(c)) > reach_px + cell_px * 0.75f || !Map.In_Radar(cell)) {
				continue;
			}
			c.Z = Map.Get_Height_GL(c);
			if (!Visible(c)) {
				continue;
			}
			Corner const & c0 = corner(i, j);
			Corner const & c1 = corner(i + 1, j);
			Corner const & c2 = corner(i + 1, j + 1);
			Corner const & c3 = corner(i, j + 1);
			float const x[4] = { c0.X, c1.X, c2.X, c3.X };
			float const y[4] = { c0.Y, c1.Y, c2.Y, c3.Y };
			auto const xs = std::minmax({ x[0], x[1], x[2], x[3] });
			auto const ys = std::minmax({ y[0], y[1], y[2], y[3] });
			if (xs.second < 0.0f || ys.second < 0.0f || xs.first > view_w || ys.first > view_h) {
				continue;
			}
			if (!GpuCfx_Can_Record(1)) {
				return;
			}
			float const lx[4] = { c0.Lx, c1.Lx, c2.Lx, c3.Lx };
			float const ly[4] = { c0.Ly, c1.Ly, c2.Ly, c3.Ly };
			float const z[4] = { c0.Z, c1.Z, c2.Z, c3.Z };
			GpuCfx_Quad(s, x, y, lx, ly, z);
		}
	}
}


// One moment of a pulse whose effect area is full_px wide from its middle.
void Draw_Emp_Picture(Coord const & at, float full_px, EmpPicture const & pic, unsigned seed_id)
{
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	if (pic.Kind == EMP_PICTURE_NONE || full_px < 1.0f || !On_View(g, std::max(full_px, EmpFxMath::DISC_FULL_PX) * 1.2f)) {
		return;
	}
	bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	GpuCfxShape s;
	s.List = GPU_CFX_WORLD;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_EMP_PULSE;
	s.Seed = ShaderFX::Hash(seed_id, 17u);
	s.A = reduced ? LE::PULSE_REDUCED_A : 1.0f;

	if (pic.Kind == EMP_PICTURE_RING) {
		s.Age = pic.Frame;
		s.P[0] = EmpFxMath::Ring_Radius_Px(pic.Frame, full_px);
		s.P[2] = 2.0f;
		s.P[4] = EmpFxMath::Ring_Band_Px(pic.Frame, full_px);
		Draw_Emp_Ground(s, g, s.P[0] + s.P[4]);
		return;
	}

	bool const cyan = (pic.Kind == EMP_PICTURE_CYAN);
	s.P[1] = cyan ? 1.0f : 0.0f;
	float const disc = pic.Frame + (cyan ? EmpFxMath::CYAN_LEAD : 0.0f);
	if (disc >= EmpFxMath::DISC_FROM && disc < EmpFxMath::DISC_END) {
		s.Age = disc;
		s.P[0] = EmpFxMath::Disc_Radius_Px(disc, full_px);
		s.P[2] = 1.0f;
		s.P[3] = reduced ? LE::BOLT_HOLD_REDUCED : 1.0f;
		s.P[4] = s.P[0] / EmpFxMath::Disc_Radius_1999_Px(disc);
		Draw_Emp_Ground(s, g, s.P[0] * LE::DISC_EDGE);
	}

	float const left = EmpFxMath::Flash_Strength(pic.Frame, cyan);
	if (left <= 0.01f || !Visible(g)) {
		return;
	}
	float const scale = std::min(1.0f, full_px / EmpFxMath::DISC_FULL_PX);
	s.Age = pic.Frame;
	s.A *= left;
	s.P[0] = EmpFxMath::Flash_Radius_Px(pic.Frame, cyan) * scale;
	s.P[2] = 0.0f;
	s.P[3] = 0.0f;
	s.P[4] = EmpFxMath::Flash_Points_Px(pic.Frame, cyan) * scale;
	float cx = 0.0f, cy = 0.0f;
	Project(g, cx, cy);
	cx += 0.5f;
	cy += 0.5f - LE::FLASH_LIFT_PX * scale;
	float const h = s.P[0] * LE::FLASH_HALO;
	float const w = std::max(h, s.P[4] + 2.0f);
	float const z = Ground_Depth(g, LE::FLASH_NEAR);
	// It stands over the middle: above that point it keeps one depth, below it the ground's, or the ground nearer to the viewer would cut it off.
	for (int k = 0; k < 2; k++) {
		float const top = (k == 0) ? -h : 0.0f;
		float const end = (k == 0) ? 0.0f : h;
		float const x[4] = { cx - w, cx + w, cx + w, cx - w };
		float const y[4] = { cy + top, cy + top, cy + end, cy + end };
		float const lx[4] = { -w, w, w, -w };
		float const ly[4] = { top, top, end, end };
		float const zz[4] = { z + top, z + top, z, z };
		GpuCfx_Quad(s, x, y, lx, ly, zz);
	}
}


// Draws a pulse, once in a picture.
void Draw_Emp_Pulse(EMPulseClass const & pulse, EmpPicture const & pic)
{
	if (std::find(_EmpDrawn.begin(), _EmpDrawn.end(), &pulse) == _EmpDrawn.end()) {
		_EmpDrawn.push_back(&pulse);
		Coord const at = pulse.Center_Cell().As_Coord();
		Draw_Emp_Picture(at, EmpFxMath::Full_Radius_Px(pulse.Radius_Cells()), pic, Coord_Key(at));
	}
}


// Those whose animation has not been drawn (Render_Emp_Pulse_Anim): its middle is out of view, or there is none.
void Draw_Emp_Pulses(float alpha)
{
	if (Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return;
	}
	// With less room left the old animations are drawn.
	for (int i = 0; i < EMPulseClass::EMPulses.Count() && GpuCfx_Can_Record(LE::PULSE_MIN_QUADS); i++) {
		EMPulseClass const * p = EMPulseClass::EMPulses[i];
		EmpPicture pic;
		if (p != nullptr && Emp_Picture_Now(*p, alpha, pic)) {
			Draw_Emp_Pulse(*p, pic);
		}
	}
}


void Emp_Flash_Light(Coord const & p, float reach, float strength, float r = LE::R, float g = LE::G, float b = LE::B)
{
	GpuWorldLight w;
	w.Kind = GPU_LIGHT_POINT;
	w.X = static_cast<float>(p.X);
	w.Y = static_cast<float>(p.Y);
	w.Z = static_cast<float>(p.Z);
	w.Reach = reach;
	w.R = std::min(0.92f, r * strength);
	w.G = std::min(0.92f, g * strength);
	w.B = std::min(0.92f, b * strength);
	w.KZ = 1.0f;
	float sx = 0.0f;
	float sy = 0.0f;
	Project(p, sx, sy);
	w.ScreenX = sx;
	w.ScreenY = sy;
	w.ScreenR = reach * LEPTONS_TO_PX;
	GpuLight_Add(GPU_LIGHT_FLASH, w);
}


// A light that rides with each ball, and those of the pulse: the flash's in its middle, and some that run outwards with the disc or the ring.
void Emp_Lights(float alpha)
{
	Track_Bullets();
	float const flash_k = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? 0.55f : 1.0f;
	for (int i = 0; i < Bullets.Count(); i++) {
		BulletClass const * b = Bullets[i];
		if (b == nullptr || !b->IsActive || b->IsInLimbo || !Is_Emp_Ball(b)) {
			continue;
		}
		auto found = _Bullets.find(b->ID);
		if (found == _Bullets.end() || found->second.Object != b) {
			continue;
		}
		Coord const at = Lerp(found->second.Prev, found->second.Curr, alpha);
		if (Visible(at)) {
			Emp_Flash_Light(at, static_cast<float>(CELL_LEPTON) * LE::BALL_LIGHT_REACH, LE::BALL_LIGHT);
		}
	}
	for (int i = 0; i < EMPulseClass::EMPulses.Count(); i++) {
		EMPulseClass const * p = EMPulseClass::EMPulses[i];
		EmpPicture pic;
		if (p == nullptr || !Emp_Picture_Now(*p, alpha, pic)) {
			continue;
		}
		bool const cyan = (pic.Kind == EMP_PICTURE_CYAN);
		bool const ring = (pic.Kind == EMP_PICTURE_RING);
		float const cells = static_cast<float>(p->Radius_Cells());
		float const full_px = EmpFxMath::Full_Radius_Px(p->Radius_Cells());
		float const strength = std::clamp(cells / 8.0f, 0.35f, 1.0f) * flash_k;
		Coord g = p->Center_Cell().As_Coord();
		g.Z = Map.Get_Height_GL(g);
		float const flash = ring ? 0.0f : EmpFxMath::Flash_Light(pic.Frame, cyan) * strength;
		if (flash > 0.01f && Visible(g)) {
			Emp_Flash_Light(Coord(g.X, g.Y, g.Z + 180), static_cast<float>(CELL_LEPTON) * std::min(LE::FLASH_REACH, cells + 1.5f),
				LE::FLASH_STRENGTH * flash, LE::FLASH_R, LE::FLASH_G, LE::FLASH_B);
		}
		// Lights that run outwards under the rim of the disc or the ring.
		float const disc = pic.Frame + (cyan ? EmpFxMath::CYAN_LEAD : 0.0f);
		float const wave = (ring ? EmpFxMath::Ring_Light(pic.Frame) : EmpFxMath::Disc_Light(disc)) * strength;
		if (wave <= 0.01f) {
			continue;
		}
		float const wave_px = (ring ? EmpFxMath::Ring_Radius_Px(pic.Frame, full_px) : EmpFxMath::Disc_Radius_Px(disc, full_px)) * 0.8f;
		float const reach = static_cast<float>(CELL_LEPTON) * std::min(LE::WAVE_LIGHT_REACH, cells * 0.45f + 1.0f);
		for (int n = 0; n < LE::WAVE_LIGHTS; n++) {
			Coord wp = Front_Point(g, wave_px, 6.2831853f * static_cast<float>(n) / static_cast<float>(LE::WAVE_LIGHTS));
			if (Visible(wp)) {
				wp.Z += 110;
				Emp_Flash_Light(wp, reach, LE::WAVE_LIGHT_STRENGTH * wave, LE::WAVE_R, LE::WAVE_G, LE::WAVE_B);
			}
		}
	}
}


/*
 * ---- Meteor storms ----------------------------------------------------------------------
 * Meteors are anims with IsMeteor: AnimClass (METLARGE, METSMALL: the shower action) and
 * VoxelAnimClass (METEOR01, METEOR02: the impact action). Their art stays; this adds a hot core and flame
 * along the true path, embers and smoke, a spot of light and a dark patch at the landing point
 * that grow as it comes down, and a flash, shock rings, dust and a glowing scorch when it lands.
 * Their state (BounceClass: position, velocity, gravity) is only read, once per game frame, into a
 * render-side table; a landing is the entry disappearing. A frame draws at most MAX_FULL + MAX_LITE
 * meteors: a full one is 15 quads and 2 lights, a lite one 4 quads.
 */
namespace LM = ShaderFxLook::Meteor;

struct MeteorTrack
{
	int Id;
	bool Voxel;
	bool Big;
	bool Tib;
	float X, Y, Z;			// Position after the last game frame (leptons).
	float Dx, Dy, Dz;		// Travel in one game frame.
	float Remaining;		// Game frames of fall left from that position.
	Coord Ground;			// Where it comes down.
	int Seen;				// Game frame of the last update.
};

struct MeteorImpact
{
	Coord At;
	int Frame;
	unsigned Seed;
	bool Big;
	bool Tib;
	bool Water;
	bool Used;
};

struct MeteorDraw
{
	MeteorTrack const * M;
	float X, Y, Z;			// Smoothed position of the body.
	float Rem;				// Smoothed game frames until it lands.
	bool Body;
	bool Spot;
};

std::unordered_map<uintptr_t, MeteorTrack> _Meteors;
int _MeteorFrame = -1;
MeteorImpact _Impacts[LM::IMPACTS];
int _ImpactHead = 0;


// Ground height under a point; false for a point off the map, where nothing is read.
bool Meteor_Height(float x, float y, int & h)
{
	if (x < 0.0f || y < 0.0f || x >= static_cast<float>(MAP_CELL_W * CELL_LEPTON) || y >= static_cast<float>(MAP_CELL_H * CELL_LEPTON)) {
		return false;
	}
	Coord const c(static_cast<int>(x), static_cast<int>(y), 0);
	if (!Map.Is_Valid(c.As_Cell())) {
		return false;
	}
	h = Map.Get_Height_GL(c);
	return true;
}


void Meteor_Predict(MeteorTrack & m)
{
	m.Ground = Coord(static_cast<int>(m.X), static_cast<int>(m.Y), 0);
	m.Remaining = 999.0f;
	if (m.Dz > -0.5f) {
		return;
	}
	float t = 0.0f;
	int h = 0;
	for (int i = 0; i < 4; i++) {
		if (Meteor_Height(m.X + m.Dx * t, m.Y + m.Dy * t, h)) {
			t = std::clamp((m.Z - static_cast<float>(h)) / -m.Dz, 0.0f, 400.0f);
		}
	}
	m.Remaining = t;
	m.Ground = Coord(static_cast<int>(m.X + m.Dx * t), static_cast<int>(m.Y + m.Dy * t), h);
}


// A meteor that vanished close to the ground (or into a structure on the way) has landed.
void Meteor_Landed(MeteorTrack const & m)
{
	if (m.Remaining > LM::CRATER_WINDOW) {
		return;
	}
	Coord at = m.Ground;
	int h = 0;
	if (m.Remaining > 3.0f) {
		at = Coord(static_cast<int>(m.X + m.Dx), static_cast<int>(m.Y + m.Dy), static_cast<int>(m.Z + m.Dz));
		if (Meteor_Height(static_cast<float>(at.X), static_cast<float>(at.Y), h)) {
			at.Z = std::max<int>(at.Z, h);
		}
	}
	if (!Meteor_Height(static_cast<float>(at.X), static_cast<float>(at.Y), h)) {
		return;
	}
	MeteorImpact & e = _Impacts[_ImpactHead];
	_ImpactHead = (_ImpactHead + 1) % LM::IMPACTS;
	e.At = at;
	e.Frame = std::min(Frame, m.Seen + std::max(1, static_cast<int>(std::ceil(m.Remaining))));
	e.Seed = static_cast<unsigned>(m.Id) * 2654435761u ^ static_cast<unsigned>(at.X) * 73856093u ^ static_cast<unsigned>(at.Y) * 19349663u;
	e.Big = m.Big;
	e.Tib = m.Tib;
	e.Water = Map[at].Land_Type() == LAND_WATER;
	e.Used = true;

	if (VfxDemo::WaterSim && Visible(at)) {
		int gz = at.Z;
		if (Water_Surface_At(at, &gz, true)) {
			float const tps = static_cast<float>(TICKS_PER_SECOND);
			VfxDemo::WaterImpactDesc desc{};
			desc.SourceKey = (9ULL << 56) | static_cast<uint64_t>(static_cast<uint32_t>(m.Id));
			desc.WX = static_cast<float>(at.X);
			desc.WY = static_cast<float>(at.Y);
			desc.WZ = static_cast<float>(gz);
			desc.VelX = std::clamp(m.Dx * tps, -900.0f, 900.0f);
			desc.VelY = std::clamp(m.Dy * tps, -900.0f, 900.0f);
			desc.VelZ = std::clamp(m.Dz * tps, -1600.0f, -260.0f);
			desc.HasVelocity = true;
			desc.Regime = VfxDemo::WATER_IMP_HEAVY;
			desc.Strength = m.Big ? 1.65f : 1.35f;
			desc.FootprintLep = m.Big ? 76.0f : 60.0f;
			desc.AllowMerge = false;
			VfxDemo::Record_Water_Impact_Ex(desc);
		}
	}
}


void Note_Meteor(void const * object, int id, bool voxel, bool big, bool tib, BounceClass const & b)
{
	uintptr_t const key = reinterpret_cast<uintptr_t>(object);
	auto found = _Meteors.find(key);
	if (found != _Meteors.end() && (found->second.Id != id || found->second.Voxel != voxel)) {
		Meteor_Landed(found->second);
		_Meteors.erase(found);
		found = _Meteors.end();
	}
	MeteorTrack & m = (found == _Meteors.end()) ? _Meteors[key] : found->second;
	m.Id = id;
	m.Voxel = voxel;
	m.Big = big;
	m.Tib = tib;
	m.X = b.MyCoord.X;
	m.Y = b.MyCoord.Y;
	m.Z = b.MyCoord.Z;
	m.Dx = b.Velocity.X;
	m.Dy = b.Velocity.Y;
	// The bounce step applies gravity before moving and gives it back after (Bounce_AI), so the path is steeper than Velocity.
	m.Dz = static_cast<float>(b.Velocity.Z - b.Gravity);
	m.Seen = Frame;
	Meteor_Predict(m);
}


// Once per game frame: reads every meteor in flight; an entry that is gone has landed.
void Track_Meteors(void)
{
	if (_MeteorFrame == Frame) {
		return;
	}
	_MeteorFrame = Frame;
	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass const * a = Anims[i];
		if (a == nullptr || !a->IsActive || !a->IsBouncing || a->Class == nullptr || !a->Class->IsMeteor) {
			continue;
		}
		// The small meteor carries the Tiberium (art.ini METSMALL).
		Note_Meteor(a, a->ID, false, !Contains_No_Case(a->Class->Name(), "SMALL"), a->Class->IsTiberium, a->Bounce);
	}
	for (int i = 0; i < VoxelAnims.Count(); i++) {
		VoxelAnimClass const * v = VoxelAnims[i];
		if (v == nullptr || !v->IsActive || v->Class == nullptr || !v->Class->IsMeteor) {
			continue;
		}
		Note_Meteor(v, v->ID, true, v->Class->IsTiberium, v->Class->IsTiberium, *v);
	}
	for (auto it = _Meteors.begin(); it != _Meteors.end();) {
		if (it->second.Seen != Frame) {
			// Frames can pass between renders (unfocused window): a landing still counts if it fell due within that gap.
			int const gap = Frame - it->second.Seen;
			if (gap > 0 && static_cast<float>(gap) <= it->second.Remaining + 3.0f) {
				Meteor_Landed(it->second);
			}
			it = _Meteors.erase(it);
		} else {
			++it;
		}
	}
}


// The meteors worth drawing this frame, nearest to landing first.
void Gather_Meteors(float alpha, std::vector<MeteorDraw> & out)
{
	out.clear();
	float const view_w = static_cast<float>(TacticalRect.Width);
	float const view_h = static_cast<float>(TacticalRect.Height);
	float const margin = LM::TRAIL_MAX_PX + 80.0f;
	for (auto const & entry : _Meteors) {
		MeteorTrack const & m = entry.second;
		MeteorDraw d;
		d.M = &m;
		// Anims are not smoothed by RenderInterp, so the body stays on the tick position the art is drawn at.
		d.X = m.X;
		d.Y = m.Y;
		d.Z = m.Z;
		d.Rem = std::max(0.0f, m.Remaining - alpha);
		Coord const at(static_cast<int>(d.X), static_cast<int>(d.Y), static_cast<int>(d.Z));
		int h = 0;
		d.Body = Meteor_Height(d.X, d.Y, h) && Visible(at);
		d.Spot = d.Rem < LM::APPROACH_FRAMES && Visible(m.Ground);
		float x, y, gx, gy;
		Project(at, x, y);
		Project(m.Ground, gx, gy);
		d.Body = d.Body && x > -margin && x < view_w + margin && y > -margin && y < view_h + margin;
		d.Spot = d.Spot && gx > -margin && gx < view_w + margin && gy > -margin && gy < view_h + margin;
		if (d.Body || d.Spot) {
			out.push_back(d);
		}
	}
	std::sort(out.begin(), out.end(), [](MeteorDraw const & a, MeteorDraw const & b) {
		return a.Rem < b.Rem || (a.Rem == b.Rem && a.M->Id < b.M->Id);
	});
}


float Meteor_Size(MeteorTrack const & m)
{
	return m.Big ? 1.0f : LM::SMALL_SCALE;
}


float Meteor_Approach(float remaining)
{
	float const a = std::clamp(1.0f - remaining / LM::APPROACH_FRAMES, 0.0f, 1.0f);
	return a * a * (3.0f - 2.0f * a);
}


// The body: hot core, flame fading from white through yellow to red, embers and smoke along the real path.
void Draw_Meteor_Body(MeteorDraw const & d, bool full, float now, float alpha)
{
	MeteorTrack const & m = *d.M;
	float const size = Meteor_Size(m);
	unsigned const id = static_cast<unsigned>(m.Id) * 2u + (m.Voxel ? 1u : 0u);
	auto path = [&](float frames_back) {
		return Coord(static_cast<int>(d.X - m.Dx * frames_back), static_cast<int>(d.Y - m.Dy * frames_back), static_cast<int>(d.Z - m.Dz * frames_back));
	};
	Coord const at = path(0.0f);
	float hx, hy, bx, by;
	Project(at, hx, hy);
	Project(path(1.0f), bx, by);
	float ux = 0.0f;
	float uy = -1.0f;
	float frames = LM::TRAIL_FRAMES;
	float trail = 60.0f;
	float const step = std::sqrt((bx - hx) * (bx - hx) + (by - hy) * (by - hy));
	if (step > 0.2f) {
		ux = (bx - hx) / step;
		uy = (by - hy) / step;
		frames = std::clamp(LM::TRAIL_FRAMES, LM::TRAIL_MIN_PX / step, LM::TRAIL_MAX_PX / step);
		trail = frames * step;
	}
	float const flicker = 0.9f + 0.1f * std::sin(now * 37.0f + ShaderFX::Hash(id, 3u) * 6.2831853f);
	float const z0 = Depth(at, 8.0f);

	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_SCREEN;
	s.Time = now;
	s.Kind = GPU_CFX_JET;
	for (int n = 0; n < (full ? 2 : 1); n++) {
		float const w = (n == 0 ? LM::OUT_HALF_W : LM::IN_HALF_W) * size;
		float const len = (n == 0) ? trail : trail * 0.5f;
		s.Seed = ShaderFX::Hash(id, 31u + static_cast<unsigned>(n));
		s.R = 1.0f;
		s.G = (n == 0) ? 0.32f : 0.78f;
		s.B = (n == 0) ? 0.07f : 0.34f;
		s.A = (n == 0 ? LM::OUT_A : LM::IN_A) * flicker;
		s.P[0] = len;
		s.P[1] = w;
		GpuCfx_Oriented(s, hx + 0.5f, hy + 0.5f, ux, uy, -w * 2.0f, len + 2.0f, w * 3.5f, z0, Depth(path(frames * len / trail), 8.0f));
	}

	s.Kind = GPU_CFX_GLOW;
	s.Seed = ShaderFX::Hash(id, 5u);
	s.P[1] = 1.4f;
	s.R = 1.0f;
	s.G = 0.86f;
	s.B = 0.55f;
	s.A = LM::HEAD_A * flicker;
	GpuCfx_Box(s, hx + 0.5f, hy + 0.5f, LM::HEAD_PX * size, LM::HEAD_PX * size * 0.8f, z0);
	if (full) {
		s.P[1] = 1.0f;
		s.G = 0.38f;
		s.B = 0.08f;
		s.A = LM::HALO_A * flicker;
		GpuCfx_Box(s, hx + 0.5f, hy + 0.5f, LM::HALO_PX * size, LM::HALO_PX * size * 0.8f, z0 - 1.0f);
	}
	if (!full) {
		return;
	}

	// Embers: each slot restarts when its life ends, thrown a little to the side and dropping.
	float const clock = static_cast<float>(Frame) + alpha;
	float const px = -uy;
	float const py = ux;
	for (int k = 0; k < LM::EMBERS; k++) {
		float const ph = clock / LM::EMBER_LIFE + static_cast<float>(k) / static_cast<float>(LM::EMBERS) + ShaderFX::Hash(id, 6u);
		float const slot = std::floor(ph);
		float const u = ph - slot;
		unsigned const seed = id * 131u + static_cast<unsigned>(slot) * 17u + static_cast<unsigned>(k);
		Coord const p = path(u * LM::EMBER_LIFE * 0.85f);
		float ex, ey;
		Project(p, ex, ey);
		float const side = ShaderFX::Hash(seed, 1u) * 2.0f - 1.0f;
		ex += px * side * LM::EMBER_SPREAD_PX * u;
		ey += py * side * LM::EMBER_SPREAD_PX * u + LM::EMBER_DROP_PX * u * u;
		GpuCfxShape e;
		e.List = GPU_CFX_LIGHT;
		e.Blend = GPU_CFX_SCREEN;
		e.Kind = GPU_CFX_MOTE;
		e.Seed = ShaderFX::Hash(seed, 2u);
		e.Time = now;
		e.R = 1.0f;
		e.G = 0.62f - 0.35f * u;
		e.B = 0.14f;
		e.A = 0.95f * std::pow(1.0f - u, 1.3f);
		float const rad = LM::EMBER_PX * size * (1.6f - 0.7f * u);
		GpuCfx_Box(e, ex + 0.5f, ey + 0.5f, rad, rad, Depth(p, 8.0f));
	}

	// Smoke: dark puffs strung back along the path, spreading and climbing as they age.
	for (int k = 0; k < LM::SMOKE; k++) {
		float const ph = clock / LM::SMOKE_LIFE + static_cast<float>(k) / static_cast<float>(LM::SMOKE) + ShaderFX::Hash(id, 7u);
		float const slot = std::floor(ph);
		float const u = ph - slot;
		unsigned const seed = id * 71u + static_cast<unsigned>(slot) * 13u + static_cast<unsigned>(k);
		float const age = u * LM::SMOKE_LIFE;
		Coord p = path(2.0f + age);
		p.Z += static_cast<int>(age * LM::SMOKE_RISE);
		float sx, sy;
		Project(p, sx, sy);
		GpuCfxShape g;
		g.List = GPU_CFX_WORLD;
		g.Blend = GPU_CFX_ALPHA;
		g.Kind = GPU_CFX_PUFF;
		g.Seed = ShaderFX::Hash(seed, 4u);
		g.Time = now;
		g.R = 0.22f + 0.12f * u;
		g.G = 0.19f + 0.11f * u;
		g.B = 0.17f + 0.10f * u;
		g.A = LM::SMOKE_A * (1.0f - u) * std::clamp(u * 5.0f, 0.0f, 1.0f);
		g.P[2] = 0.5f;
		g.P[3] = 0.55f * (1.0f - u);
		float const rad = (LM::SMOKE_PX0 + (LM::SMOKE_PX1 - LM::SMOKE_PX0) * u) * size;
		GpuCfx_Box(g, sx + 0.5f, sy + 0.5f, rad, rad, Depth(p, 10.0f));
	}
}


// Before it lands: a dark patch and a hot spot of light on the ground, both strengthening with the approach.
void Draw_Meteor_Spot(MeteorDraw const & d, float now)
{
	MeteorTrack const & m = *d.M;
	float const ap = Meteor_Approach(d.Rem);
	if (ap <= 0.01f) {
		return;
	}
	float const size = Meteor_Size(m);
	float const seed = ShaderFX::Hash(static_cast<unsigned>(m.Id), 91u);
	Ion_Ground_Shape(m.Ground, GPU_CFX_GROUND, GPU_CFX_STAIN, 0.02f, 0.02f, 0.03f, LM::SHADOW_A * ap, LM::SHADOW_PX * size * (1.5f - 0.5f * ap), 0.5f, 0.0f, seed, now);
	Ion_Ground_Shape(m.Ground, GPU_CFX_LIGHT, GPU_CFX_GLOW, 1.0f, 0.46f, 0.12f, LM::SPOT_GLOW_A * ap * ap, LM::SPOT_GLOW_PX * size * (0.5f + 0.7f * ap), 0.0f, 0.0f, seed, now);
}


void Draw_Meteors(float now, float alpha)
{
	Track_Meteors();
	if (_Meteors.empty()) {
		return;
	}
	static std::vector<MeteorDraw> list;
	Gather_Meteors(alpha, list);
	int const total = std::min<int>(static_cast<int>(list.size()), LM::MAX_FULL + LM::MAX_LITE);
	for (int i = 0; i < total; i++) {
		if (list[static_cast<size_t>(i)].Body) {
			Draw_Meteor_Body(list[static_cast<size_t>(i)], i < LM::MAX_FULL, now, alpha);
		}
		if (list[static_cast<size_t>(i)].Spot) {
			Draw_Meteor_Spot(list[static_cast<size_t>(i)], now);
		}
	}
}


// Landing: flash, two shock rings, dust, a glowing afterglow and a scorch that lasts.
void Draw_Meteor_Impacts(float now, float alpha)
{
	Track_Meteors();
	int drawn = 0;
	int index = _ImpactHead;
	for (int n = 0; n < LM::IMPACTS && drawn < LM::MAX_IMPACTS_DRAWN; n++) {
		index = (index + LM::IMPACTS - 1) % LM::IMPACTS;
		MeteorImpact & e = _Impacts[index];
		if (!e.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - e.Frame) + alpha;
		if (age < 0.0f || age > LM::SCORCH_FRAMES) {
			e.Used = false;
			continue;
		}
		if (!Visible(e.At)) {
			continue;
		}
		drawn++;
		float const size = e.Big ? 1.0f : LM::SMALL_SCALE;
		float const seed = ShaderFX::Hash(e.Seed, 17u);
		Coord g = e.At;

		if (age < LM::FLASH_FRAMES) {
			float const f = 1.0f - age / LM::FLASH_FRAMES;
			Ion_Ground_Shape(g, GPU_CFX_LIGHT, GPU_CFX_GLOW, e.Tib ? 0.8f : 1.0f, e.Tib ? 1.0f : 0.9f, e.Tib ? 0.8f : 0.7f, LM::FLASH_A * f * Flash_Scale(),
				LM::FLASH_CELLS * ShaderFxLook::Ion::CELL_PX * size * (1.0f - 0.4f * f), 0.0f, 0.0f, seed, now);
			Coord up = g;
			up.Z += 50;
			Glow_At(up, 42.0f * size, 1.0f, 0.95f, 0.8f, 0.9f * f * Flash_Scale(), 8.0f, now);
		}

		if (!(e.Water && VfxWater_Active())) {
			for (int ring = 0; ring < 2; ring++) {
				float const u = Ion_Ramp((age - (ring == 0 ? 0.0f : LM::RING2_DELAY)) / LM::RING_FRAMES);
				if (u <= 0.0f || u >= 1.0f) {
					continue;
				}
				float const radius = LM::RING_CELLS * ShaderFxLook::Ion::CELL_PX * size * (ring == 0 ? 1.0f : 0.7f) * std::max(0.02f, 1.0f - (1.0f - u) * (1.0f - u));
				float const a = LM::RING_A * (ring == 0 ? 1.0f : 0.6f) * (1.0f - u) * Ion_Ramp(age * 2.0f);
				float r = 1.0f, gr = 0.72f, b = 0.42f;
				if (e.Water) {
					r = 0.8f;
					gr = 0.92f;
					b = 1.0f;
				} else if (e.Tib) {
					r = 0.6f;
					gr = 1.0f;
					b = 0.6f;
				}
				Ion_Ground_Shape(g, GPU_CFX_LIGHT, GPU_CFX_RING, r, gr, b, a, radius, 0.88f, 0.10f, seed, now);
			}
		}
		if (e.Water) {
			continue;
		}

		float const du = age / LM::DUST_FRAMES;
		if (du < 1.0f) {
			for (int k = 0; k < LM::DUST; k++) {
				float const ang = ShaderFX::Hash(e.Seed, 10u + static_cast<unsigned>(k)) * 6.2831853f;
				float const reach = LM::DUST_LEPTONS * size * (1.0f - (1.0f - du) * (1.0f - du)) * (0.45f + 0.55f * ShaderFX::Hash(e.Seed, 30u + static_cast<unsigned>(k)));
				Coord p = g;
				p.X += static_cast<int>(std::cos(ang) * reach);
				p.Y += static_cast<int>(std::sin(ang) * reach);
				p.Z += static_cast<int>(LM::DUST_RISE * du * (0.5f + 0.5f * ShaderFX::Hash(e.Seed, 50u + static_cast<unsigned>(k))));
				float x, y;
				Project(p, x, y);
				GpuCfxShape s;
				s.List = GPU_CFX_WORLD;
				s.Blend = GPU_CFX_ALPHA;
				s.Kind = GPU_CFX_PUFF;
				s.Seed = ShaderFX::Hash(e.Seed, 70u + static_cast<unsigned>(k));
				s.Time = now;
				s.R = e.Tib ? 0.38f : 0.46f;
				s.G = e.Tib ? 0.46f : 0.39f;
				s.B = e.Tib ? 0.32f : 0.31f;
				s.A = LM::DUST_A * (1.0f - du) * Ion_Ramp(age * 0.7f);
				s.P[2] = 0.45f;
				s.P[3] = 0.6f * (1.0f - du) * (1.0f - du);
				float const rad = (16.0f + 30.0f * du) * size;
				GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad, Depth(p, 10.0f));
			}
		}

		if (age < LM::AFTERGLOW_FRAMES) {
			float const k = (1.0f - age / LM::AFTERGLOW_FRAMES) * (1.0f - age / LM::AFTERGLOW_FRAMES);
			Ion_Ground_Shape(g, GPU_CFX_LIGHT, GPU_CFX_GLOW, e.Tib ? 0.35f : 1.0f, e.Tib ? 1.0f : 0.42f, e.Tib ? 0.45f : 0.10f,
				LM::AFTERGLOW_A * k * Ion_Ramp(age * 0.5f), LM::AFTERGLOW_CELLS * ShaderFxLook::Ion::CELL_PX * size * (0.7f + 0.3f * k), 0.0f, 0.0f, seed, now);
		}

		float const in = Ion_Ramp(age / 3.0f);
		float const out = 1.0f - Ion_Ramp((age - LM::SCORCH_FADE_FROM) / (LM::SCORCH_FRAMES - LM::SCORCH_FADE_FROM));
		Ion_Ground_Shape(g, GPU_CFX_GROUND, GPU_CFX_STAIN, e.Tib ? 0.02f : 0.03f, e.Tib ? 0.05f : 0.025f, e.Tib ? 0.03f : 0.02f, LM::SCORCH_A * in * out,
			LM::SCORCH_CELLS * ShaderFxLook::Ion::CELL_PX * size, 0.8f, 0.0f, seed, now);
	}
}


void Meteor_Light(Coord const & p, float reach_cells, float r, float g, float b)
{
	GpuWorldLight w;
	w.Kind = GPU_LIGHT_POINT;
	w.Flags |= GPU_LIGHT_SHADOW;
	w.X = static_cast<float>(p.X);
	w.Y = static_cast<float>(p.Y);
	w.Z = static_cast<float>(p.Z);
	w.ShadowZ = w.Z + GpuLightLook::SHADOW_FLASH_LIFT;
	w.Clear = GpuLightLook::SHADOW_FLASH_CLEAR;
	w.Reach = static_cast<float>(CELL_LEPTON) * reach_cells;
	w.R = std::min(0.92f, r);
	w.G = std::min(0.92f, g);
	w.B = std::min(0.92f, b);
	w.KZ = 1.0f;
	float sx = 0.0f;
	float sy = 0.0f;
	Project(p, sx, sy);
	w.ScreenX = sx;
	w.ScreenY = sy;
	w.ScreenR = w.Reach * LEPTONS_TO_PX;
	GpuLight_Add(GPU_LIGHT_FLASH, w);
}


// A light on the meteor and one at its landing point (growing as it nears) for the nearest MAX_LIT; flash and afterglow lights for landings.
void Meteor_Lights(float alpha)
{
	Track_Meteors();
	static std::vector<MeteorDraw> list;
	if (!_Meteors.empty()) {
		Gather_Meteors(alpha, list);
		int const lit = std::min<int>(static_cast<int>(list.size()), LM::MAX_LIT);
		for (int i = 0; i < lit; i++) {
			MeteorDraw const & d = list[static_cast<size_t>(i)];
			float const size = Meteor_Size(*d.M);
			if (d.Body) {
				float const k = LM::BODY_LIGHT * size;
				Meteor_Light(Coord(static_cast<int>(d.X), static_cast<int>(d.Y), static_cast<int>(d.Z)), LM::BODY_LIGHT_REACH * size, k, k * 0.52f, k * 0.18f);
			}
			if (d.Spot) {
				float const ap = Meteor_Approach(d.Rem);
				if (ap > 0.02f) {
					float const k = LM::GROUND_LIGHT * ap * ap;
					Coord p = d.M->Ground;
					p.Z += 80;
					Meteor_Light(p, LM::GROUND_LIGHT_REACH * size * (0.4f + 0.6f * ap), k, k * 0.5f, k * 0.18f);
				}
			}
		}
	}
	int afterglow = 0;
	int index = _ImpactHead;
	for (int n = 0; n < LM::IMPACTS; n++) {
		index = (index + LM::IMPACTS - 1) % LM::IMPACTS;
		MeteorImpact const & e = _Impacts[index];
		if (!e.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - e.Frame) + alpha;
		if (age < 0.0f || age > LM::AFTERGLOW_LIGHT_FRAMES || !Visible(e.At)) {
			continue;
		}
		float const size = e.Big ? 1.0f : LM::SMALL_SCALE;
		if (age < 10.0f) {
			float const f = (1.0f - age / 10.0f) * (1.0f - age / 10.0f);
			Coord p = e.At;
			p.Z += 120;
			float const k = LM::FLASH_LIGHT * f * Flash_Scale();
			Meteor_Light(p, LM::FLASH_LIGHT_REACH * size, e.Tib ? k * 0.6f : k, e.Tib ? k : k * 0.72f, e.Tib ? k * 0.6f : k * 0.42f);
		}
		if (!e.Water && afterglow < LM::MAX_AFTERGLOW_LIGHTS) {
			float const f = 1.0f - age / LM::AFTERGLOW_LIGHT_FRAMES;
			float const k = LM::AFTERGLOW_LIGHT * f * f;
			Coord p = e.At;
			p.Z += 60;
			Meteor_Light(p, LM::AFTERGLOW_LIGHT_REACH * size, e.Tib ? k * 0.35f : k, e.Tib ? k : k * 0.42f, e.Tib ? k * 0.45f : k * 0.1f);
			afterglow++;
		}
	}
}


void Draw_Shots(float now, float alpha)
{
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	for (int i = 0; i < LG::EVENTS; i++) {
		Shot & s = _Shots[i];
		if (s.Used) {
			Draw_Shot(s, now, alpha, east, -north);
		}
	}
}

/*
 * ---- Explosions ---------------------------------------------------------------------------
 * Every explosion fireball is an AnimClass of a type some warhead lists in AnimList. Once per game
 * frame Track_Fireballs reads the live ones into a render-side table (nothing is written back, no
 * random number is drawn) and everything below is a pure function of an event's age: the glow
 * round the fireball, the shock ring (a bending ring and a dust ring), the light, the ground glow,
 * the debris and the warm underside of nearby smoke. The fireball's own colours are lifted by
 * AnimClass::Draw_It through Tag_Explosion_Anim. The size is the art's own width, scaled by what
 * the blast was (a kill, a crash, a charge, a storm strike), found from marks the simulation's
 * calls leave (Blast_Note, Object_Hit). Meteor landings and bullet hits are left out.
 */
namespace LX = ShaderFxLook::Blast;

enum FireSource : uint8_t {
	FIRE_IMPACT = 0,
	FIRE_KILL_VEHICLE = 1,
	FIRE_KILL_BUILDING = 2,
	FIRE_OWN = 3,
	FIRE_DEMO = 4,
	FIRE_STORM = 5,
	FIRE_BLUE_TIB = 6,
	FIRE_BLUE_HARV = 7
};

struct FireType
{
	bool Eligible = false;
	float Width = 0.0f;		// The art's canvas, pixels.
};

struct Fireball
{
	bool Used = false;
	bool Gone = false;		// The animation has ended; the rest of the effect plays on.
	bool Meteor = false;	// A meteor's landing: its own effect draws.
	bool Shock = false;
	bool Ground = false;
	bool Light = false;
	bool SimLit = false;	// The simulation's own explosion light (and its shimmer, Draw_Blast_Shimmer) is there.
	uint8_t Source = FIRE_IMPACT;
	Coord At;
	int YOff = 0;			// The art's own vertical draw offset.
	int Frame = 0;			// Game frame the fireball began (a late first sight counts back by its stage).
	int Seen = 0;
	int AnimId = 0;
	uintptr_t Key = 0;
	float Width = 0.0f;
	float K = 0.0f;
	float Impact = 1.0f;	// Shock front size share of a projectile's hit (ShockMath::Impact_Share); 1 for every other blast.
	float Life = 0.0f;		// Game frames the animation runs.
	unsigned Seed = 0;
};

/*
 * [Debug] CollapseFlash=<percent>, hidden, for comparing strengths: scales the glows and lights of the blasts of a
 * structure's death (100, the default, is today's look). Presentation only.
 */
float Death_Flash_Scale(Fireball const & f)
{
	static float setting = -1.0f;
	if (setting < 0.0f) {
		setting = static_cast<float>(std::clamp(ConfigINI.Get_Int("Debug", "CollapseFlash", 100), 0, 200)) / 100.0f;
	}
	return ((f.Source == FIRE_KILL_BUILDING) ? setting : 1.0f) * CollapseFX::Blast_Share(f.At);
}

struct FireMark
{
	bool Used = false;
	Coord At;
	int Frame = 0;
	int Window = LX::MATCH_FRAMES;
	float Mult = 1.0f;
	float Radius = 0.0f;
	float Impact = 1.0f;
	uint8_t Source = FIRE_IMPACT;
};

struct DebrisThrow
{
	bool Used = false;
	bool BlueTib = false;
	Coord At;
	int Ground = 0;
	int Frame = 0;
	unsigned Seed = 0;
	int Count = 0;
	float Speed = 0.0f;
};

struct FireWarm
{
	float X, Y, Z, Reach, Heat;
};

Fireball _Fires[LX::EVENTS];
int _FireHead = 0;
std::unordered_map<uintptr_t, int> _FireOf;
std::unordered_map<AnimTypeClass const *, FireType> _FireTypes;
// Keyed by type address, so it is cleared with the other caches when types are rebuilt: a new type at a freed address must not inherit a fire's size.
std::unordered_map<AnimTypeClass const *, float> _FireSizes;
FireMark _Marks[LX::MARKS];
int _MarkHead = 0;
DebrisThrow _Throws[LX::DEBRIS_EVENTS];
int _ThrowHead = 0;
int _FireFrame = -1;
FireWarm _Warm[LX::MAX_WARM];
int _WarmCount = 0;


// Size 0..1 of a ground fire or burning-object flame animation, 0 for any other animation.
float Ground_Fire_Size(AnimTypeClass const * type)
{
	auto found = _FireSizes.find(type);
	if (found != _FireSizes.end()) {
		return found->second;
	}
	struct Named { char const * Name; float Size; };
	static Named const names[] = { {"FIRE4", 0.30f}, {"FIRE3", 0.45f}, {"FIRE2", 0.70f}, {"FIRE1", 0.80f},
		{"BURN-S", 0.55f}, {"BURN-M", 0.80f}, {"BURN-L", 1.0f}, {"FLAMEGUY", 0.55f} };
	float size = 0.0f;
	for (Named const & n : names) {
		if (_stricmp(type->Name(), n.Name) == 0) {
			size = n.Size;
		}
	}
	if (size <= 0.0f && Rule != nullptr) {
		if (type == Rule->SmallFire) {
			size = 0.45f;
		} else if (type == Rule->LargeFire) {
			size = 0.75f;
		} else if (type == Rule->FlamingInfantry || type->IsFlamingGuy) {
			size = 0.55f;
		}
	}
	return _FireSizes.emplace(type, size).first->second;
}


FireType const & Fire_Type(AnimTypeClass const * type)
{
	static FireType const none;
	if (Ground_Fire_Size(type) > 0.0f) {
		return none;
	}
	auto found = _FireTypes.find(type);
	if (found != _FireTypes.end()) {
		return found->second;
	}
	ShapeSet const * shapes = static_cast<ShapeSet const *>(type->Get_Image_Data());
	if (shapes == nullptr) {
		return none;
	}
	FireType t;
	t.Width = static_cast<float>(std::max(shapes->Get_Width(), shapes->Get_Height()));
	// An EMP warhead's art is a pulse with its own effect, even where another warhead lists it too (Firestorm's Stinger lists PULSEFX).
	bool listed = false;
	bool pulse = false;
	for (int i = 0; i < Warheads.Count(); i++) {
		WarheadTypeClass const * w = Warheads[i];
		if (w != nullptr && w->ExplosionSet.Is_In_List(type)) {
			(w->IsEMEffect ? pulse : listed) = true;
		}
	}
	bool const splash = (Rule != nullptr && Rule->SplashList.Is_In_List(type));
	t.Eligible = listed && !pulse && !splash && t.Width >= LX::MIN_PX && !Contains_No_Case(type->Name(), "PIFF");
	return _FireTypes.emplace(type, t).first->second;
}


void Add_Mark(Coord const & at, float mult, float radius, uint8_t source, float impact = 1.0f, int window = LX::MATCH_FRAMES)
{
	FireMark & m = _Marks[_MarkHead];
	_MarkHead = (_MarkHead + 1) % LX::MARKS;
	m.Used = true;
	m.At = at;
	m.Frame = Frame;
	m.Window = window;
	m.Mult = mult;
	m.Radius = radius;
	m.Impact = impact;
	m.Source = source;
}


bool Is_Blue_Source(uint8_t source)
{
	return source == FIRE_BLUE_TIB || source == FIRE_BLUE_HARV;
}


/*
 * The largest mark close in time and place to a fireball's first frame (a kill's mark is not undone by the collateral
 * blast after it); between projectile hits of the same multiplier, the heaviest hit.
 */
bool Find_Mark(Coord const & at, float & mult, uint8_t & source, float & impact)
{
	bool found = false;
	int index = _MarkHead;
	for (int n = 0; n < LX::MARKS; n++) {
		index = (index + LX::MARKS - 1) % LX::MARKS;
		FireMark const & m = _Marks[index];
		if (!m.Used || std::abs(Frame - m.Frame) > m.Window) {
			continue;
		}
		float const dx = static_cast<float>(at.X - m.At.X);
		float const dy = static_cast<float>(at.Y - m.At.Y);
		float const reach = LX::MATCH_LEPTONS + m.Radius;
		if (dx * dx + dy * dy > reach * reach) {
			continue;
		}
		bool const cand_blue = Is_Blue_Source(m.Source);
		bool const cur_blue = found && Is_Blue_Source(source);
		if (!found
			|| (cand_blue && !cur_blue)
			|| (cand_blue == cur_blue && (m.Mult > mult || (m.Mult == mult && m.Impact > impact)))) {
			mult = m.Mult;
			source = m.Source;
			impact = m.Impact;
			found = true;
		}
	}
	return found;
}


bool Find_Blue_Tiberium_Mark(Coord const & at, float & out_scale, bool & out_harvester)
{
	bool found = false;
	int index = _MarkHead;
	for (int n = 0; n < LX::MARKS; n++) {
		index = (index + LX::MARKS - 1) % LX::MARKS;
		FireMark const & m = _Marks[index];
		if (!m.Used || !Is_Blue_Source(m.Source) || std::abs(Frame - m.Frame) > m.Window) {
			continue;
		}
		float const dx = static_cast<float>(at.X - m.At.X);
		float const dy = static_cast<float>(at.Y - m.At.Y);
		float const reach = 224.0f + m.Radius;
		if (dx * dx + dy * dy <= reach * reach) {
			bool const harv = (m.Source == FIRE_BLUE_HARV);
			if (!found || (harv && !out_harvester) || m.Mult > out_scale) {
				out_scale = m.Mult;
				out_harvester = harv;
				found = true;
			}
		}
	}
	return found;
}


bool Throw_Near(Coord const & at, int frame)
{
	for (DebrisThrow const & d : _Throws) {
		if (!d.Used || std::abs(d.Frame - frame) > static_cast<int>(LX::NEAR_FRAMES)) {
			continue;
		}
		float const dx = static_cast<float>(at.X - d.At.X);
		float const dy = static_cast<float>(at.Y - d.At.Y);
		if (dx * dx + dy * dy < LX::NEAR_LEPTONS * LX::NEAR_LEPTONS) {
			return true;
		}
	}
	return false;
}


void Add_Throw(Coord const & at, int lift, int count, float speed, bool blue_tib = false)
{
	DebrisThrow & d = _Throws[_ThrowHead];
	_ThrowHead = (_ThrowHead + 1) % LX::DEBRIS_EVENTS;
	d.Used = true;
	d.BlueTib = blue_tib;
	d.At = at;
	d.Ground = Map.Get_Height_GL(at);
	d.At.Z = std::max(at.Z, d.Ground) + lift;
	d.Frame = Frame;
	d.Seed = static_cast<unsigned>(at.X) * 73856093u ^ static_cast<unsigned>(at.Y) * 19349663u ^ static_cast<unsigned>(Frame) * 83492791u;
	d.Count = count;
	d.Speed = speed;
}


// A flag of another fireball of the same place and moment (a building's several fireballs share one ring, light and ground glow).
bool Fire_Near(Fireball const & self, bool Fireball::* flag)
{
	int const max_frames = (flag == &Fireball::Shock) ? 13 : static_cast<int>(LX::NEAR_FRAMES);
	float const max_dist = (flag == &Fireball::Shock) ? 440.0f : LX::NEAR_LEPTONS;
	for (Fireball const & f : _Fires) {
		if (!f.Used || &f == &self || !(f.*flag) || std::abs(f.Frame - self.Frame) > max_frames) {
			continue;
		}
		float const dx = static_cast<float>(self.At.X - f.At.X);
		float const dy = static_cast<float>(self.At.Y - f.At.Y);
		if (dx * dx + dy * dy < max_dist * max_dist) {
			return true;
		}
	}
	return false;
}


bool Explosion_Light_Near(Coord const & at)
{
	auto const & lights = LightSourceClass::Get_Dynamic_Lights();
	for (int i = 0; i < lights.Count(); i++) {
		auto const & l = lights[i];
		if (l.Kind != DLIGHT_EXPLOSION || l.RemainingFrames <= 0) {
			continue;
		}
		float const dx = static_cast<float>(at.X - l.Position.X);
		float const dy = static_cast<float>(at.Y - l.Position.Y);
		if (dx * dx + dy * dy < 384.0f * 384.0f) {
			return true;
		}
	}
	return false;
}


bool Meteor_Landing_Near(Coord const & at)
{
	for (MeteorImpact const & e : _Impacts) {
		if (!e.Used || std::abs(Frame - e.Frame) > LX::METEOR_FRAMES) {
			continue;
		}
		float const dx = static_cast<float>(at.X - e.At.X);
		float const dy = static_cast<float>(at.Y - e.At.Y);
		if (dx * dx + dy * dy < LX::METEOR_LEPTONS * LX::METEOR_LEPTONS) {
			return true;
		}
	}
	return false;
}


void Begin_Fireball(AnimClass const & a, FireType const & type)
{
	Fireball & f = _Fires[_FireHead];
	if (f.Used) {
		_FireOf.erase(f.Key);
	}
	f = Fireball();
	f.Used = true;
	f.Key = reinterpret_cast<uintptr_t>(&a);
	f.AnimId = a.ID;
	f.At = a.Render_Coord() + Vehicle3D::Struck_Shift(a);
	f.YOff = a.Class->YDrawOffset;
	int const rate = std::max(1, a.Fetch_Rate());
	f.Frame = Frame - a.Fetch_Stage() * rate;
	f.Seen = Frame;
	f.Life = std::clamp(static_cast<float>(std::max(1, a.Class->Stages) * rate), LX::MIN_LIFE, LX::MAX_LIFE);
	f.Width = type.Width;
	f.Seed = static_cast<unsigned>(f.At.X) * 73856093u ^ static_cast<unsigned>(f.At.Y) * 19349663u ^ static_cast<unsigned>(Frame) * 83492791u ^ static_cast<unsigned>(a.ID);

	float mult = 1.0f;
	uint8_t source = FIRE_IMPACT;
	float impact = 1.0f;
	Find_Mark(f.At, mult, source, impact);
	f.Source = source;
	f.Impact = impact;
	f.K = type.Width * mult / LX::PX_PER_K;
	f.Meteor = Meteor_Landing_Near(f.At);
	_FireOf[f.Key] = _FireHead;
	_FireHead = (_FireHead + 1) % LX::EVENTS;
	if (f.Meteor || f.K < LX::K_GLOW) {
		return;
	}
	bool const water = Map[f.At].Land_Type() == LAND_WATER;
	// An air burst (a hit on an aircraft) puts no ring or glow on the ground below; the height test is BulletClass::Detonate's.
	bool const air = f.At.Z - Map.Get_Height_GL(f.At) >= 2 * LEVEL_LEPTON_H;
	if (water && !air && !VfxWater_Active()) {
		float const k = std::min(f.K * std::clamp(impact, 0.5f, 1.5f), 3.0f);
		WaterDisp::Impact(WaterDisp::Key(WaterDisp::FIREBALL, f.Seed), static_cast<float>(f.At.X) / CELL_LEPTON_W, static_cast<float>(f.At.Y) / CELL_LEPTON_H,
			0.28f + 0.34f * k, 8.0f * k, 0.55f * k);
	}
	bool const blue_src = Is_Blue_Source(source);
	f.SimLit = Explosion_Light_Near(f.At);
	f.Shock = (blue_src || f.K >= LX::K_SHOCK) && !air && !Fire_Near(f, &Fireball::Shock);
	f.Ground = (blue_src || f.K >= LX::K_BIG) && !water && !air && !Fire_Near(f, &Fireball::Ground);
	f.Light = (blue_src || (f.K >= LX::K_LIGHT && !f.SimLit)) && !Fire_Near(f, &Fireball::Light);
	if (blue_src && !Throw_Near(f.At, Frame)) {
		bool const harv = (source == FIRE_BLUE_HARV);
		Add_Throw(f.At, harv ? 42 : 24, harv ? 18 : 10, LX::DEBRIS_SPEED * (harv ? 1.40f : 1.15f), true);
	} else if ((source == FIRE_OWN || source == FIRE_DEMO) && f.K >= LX::K_BIG && !Throw_Near(f.At, Frame)) {
		Add_Throw(f.At, 24, LX::DEBRIS_OWN, LX::DEBRIS_SPEED);
	}
}


// Once per game frame: the live fireballs, and the end of those whose animation is gone.
void Track_Fireballs(void)
{
	if (_FireFrame == Frame) {
		return;
	}
	if (_FireFrame >= 0 && Frame < _FireFrame) {
		for (Fireball & f : _Fires) {
			f = Fireball();
		}
		_FireOf.clear();
	}
	_FireFrame = Frame;
	Track_Meteors();
	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass const * a = Anims[i];
		if (a == nullptr || !a->IsActive || a->Class == nullptr || a->IsBouncing || a->IsBuildingAnim || a->xObject != nullptr) {
			continue;
		}
		FireType const & type = Fire_Type(a->Class);
		if (!type.Eligible) {
			continue;
		}
		auto found = _FireOf.find(reinterpret_cast<uintptr_t>(a));
		if (found != _FireOf.end()) {
			Fireball & f = _Fires[found->second];
			if (f.Used && f.AnimId == a->ID) {
				f.Seen = Frame;
				continue;
			}
			_FireOf.erase(found);
		}
		if (a->Delay > 0 || !Visible(a->Render_Coord())) {
			continue;
		}
		Begin_Fireball(*a, type);
	}
	for (Fireball & f : _Fires) {
		if (!f.Used) {
			continue;
		}
		if (f.Seen != Frame && !f.Gone) {
			f.Gone = true;
			_FireOf.erase(f.Key);
		}
		if (Frame - f.Frame > static_cast<int>(LX::GROUND_FRAMES) + static_cast<int>(LX::MAX_LIFE)) {
			f.Used = false;
			_FireOf.erase(f.Key);
		}
	}
}


// 0 .. 1 over the fireball's life: a quick rise, a hold, then cooling to nothing.
float Fire_Heat(float u)
{
	if (u >= 1.0f) {
		return 0.0f;
	}
	float const rise = Ion_Ramp(u / LX::HEAT_RISE);
	float const cool = 1.0f - Ion_Ramp((u - LX::HEAT_COOL_FROM) / (1.0f - LX::HEAT_COOL_FROM));
	return rise * rise * (3.0f - 2.0f * rise) * cool * cool;
}


void Fire_Colour(float u, float & r, float & g, float & b)
{
	float const k = Ion_Ramp(u);
	r = 1.0f;
	g = 0.82f - 0.52f * k;
	b = 0.45f - 0.35f * k;
}


void Glow_Box_Covered(Coord const & at, float x, float y, float origin_y, float rx, float ry, float r, float g, float b, float a, float z_origin, float now, float sharpness)
{
	if (a <= 0.01f) {
		return;
	}
	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_SCREEN;
	s.Kind = GPU_CFX_GLOW;
	s.Time = now;
	s.R = r;
	s.G = g;
	s.B = b;
	s.A = a;
	s.P[1] = sharpness;
	Covered_Box(s, at, origin_y, x + 0.5f, y + 0.5f, rx, ry, z_origin);
}


// An additive glow ellipse in view pixels in the LIGHT list (ungraded, tested against the world depth).
void Glow_Box(float x, float y, float rx, float ry, float r, float g, float b, float a, float z, float now, float sharpness)
{
	if (a <= 0.01f) {
		return;
	}
	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_SCREEN;
	s.Kind = GPU_CFX_GLOW;
	s.Time = now;
	s.R = r;
	s.G = g;
	s.B = b;
	s.A = a;
	s.P[1] = sharpness;
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, rx, ry, z);
}


// A flattened shape lying on the ground at g, on the ground's own depth (as Ion_Ground_Shape, with the blend given).
void Ground_Shape(Coord const & g, int list, int blend, int kind, float r, float gr, float b, float a, float radius_px, float p2, float p3, float seed, float now)
{
	if (a <= 0.01f || radius_px < 1.0f) {
		return;
	}
	float x, y;
	Project(g, x, y);
	GpuCfxShape s;
	s.List = list;
	s.Blend = blend;
	s.Kind = kind;
	s.Seed = seed;
	s.Time = now;
	s.R = r;
	s.G = gr;
	s.B = b;
	s.A = a;
	s.P[1] = 1.4f;
	s.P[2] = p2;
	s.P[3] = p3;
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, radius_px, radius_px * 0.5f, Ground_Depth(g, 4.0f));
}


// True when the ring's whole reach (a circle of the given radius in leptons round at) is seen: nothing is bent across a shroud or fog edge.
bool Ring_Seen(Coord const & at, float radius_leptons)
{
	if (!Visible(at)) {
		return false;
	}
	for (int i = 0; i < 8; i++) {
		float const ang = 0.7853982f * static_cast<float>(i);
		if (!Visible(Coord(at.X + static_cast<int>(std::cos(ang) * radius_leptons), at.Y + static_cast<int>(std::sin(ang) * radius_leptons), at.Z))) {
			return false;
		}
	}
	return true;
}


/*
 * [Debug] ShockFront=<percent>, hidden, for comparing strengths: scales the height, dust and bend of an explosion's
 * standing front (100, the default, is the built look). Presentation only.
 */
float Shock_Front_Scale(void)
{
	static float setting = -1.0f;
	if (setting < 0.0f) {
		setting = static_cast<float>(std::clamp(ConfigINI.Get_Int("Debug", "ShockFront", 100), 0, 300)) / 100.0f;
	}
	return setting;
}


// The share of dust the ground at a point throws up: none from water, less from roads, rock, ice and walls.
float Ground_Dust_Share(Coord const & at)
{
	Cell const cell = at.As_Cell();
	if (!Map.In_Radar(cell)) {
		return 0.0f;
	}
	CellClass const & c = Map[cell];
	switch (c.Land_Type()) {
		case LAND_WATER:
			return 0.0f;
		case LAND_ROAD:
		case LAND_ROCK:
		case LAND_ICE:
		case LAND_WALL:
		case LAND_RAILROAD:
		case LAND_TUNNEL:
			return LX::PAVED_DUST;
		default:
			return c.Is_Tile_With_Water() ? 0.0f : 1.0f;
	}
}


// The ground point a front of radius_px (horizontal radius on screen) reaches at screen angle phi round the blast.
Coord Front_Point(Coord const & at, float radius_px, float phi)
{
	// A world circle shows as the 2:1 ellipse; screen angle phi is world angle phi - 45 degrees.
	float const r = radius_px / LEPTONS_TO_PX;
	float const theta = phi - 0.7853982f;
	Coord p(at.X + static_cast<int>(std::lround(std::cos(theta) * r)), at.Y + static_cast<int>(std::lround(std::sin(theta) * r)), 0);
	p.Z = Map.Get_Height_GL(p);
	return p;
}


/*
 * One shock ring of the Ion Cannon strike (Draw_Ion_Blasts) as a front of light standing on the ground: pieces round
 * the blast, each on the ground under its own point and at its own depth, so the front climbs slopes, drops down
 * cliffs and is hidden by whatever stands in front of it; each piece is an upright wall (fs_cfx kind 30), taller on
 * the near side than the far side, in the ring's own colour, in the LIGHT list as the flat ring was.
 */
void Draw_Ion_Front(Coord const & g, float r, float gr, float b, float a, float radius_px, float wall_px, float age, float seed, float now)
{
	namespace LN = ShaderFxLook::Ion;
	constexpr int N = LN::FRONT_PIECES;
	if (a <= 0.01f || radius_px < 1.0f || !GpuCfx_Can_Record(N)) {
		return;
	}
	float px[N + 1], py[N + 1], pz[N + 1], ph[N + 1];
	for (int i = 0; i <= N; i++) {
		float const phi = 6.2831853f * static_cast<float>(i) / static_cast<float>(N);
		Coord const p = Front_Point(g, radius_px, phi);
		Project(p, px[i], py[i]);
		pz[i] = Ground_Depth(p, 4.0f);
		ph[i] = std::max(2.0f, wall_px * (LN::FRONT_FAR + (1.0f - LN::FRONT_FAR) * (0.5f + 0.5f * std::sin(phi))));
	}
	for (int i = 0; i < N; i++) {
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_SCREEN;
		s.Kind = GPU_CFX_SHOCK_FRONT;
		s.Seed = seed;
		s.Age = age;
		s.Time = now;
		s.R = r;
		s.G = gr;
		s.B = b;
		s.A = std::min(1.0f, a);
		s.P[0] = radius_px;
		s.P[2] = 2.0f;
		float const a0 = 6.2831853f * static_cast<float>(i) / static_cast<float>(N);
		float const a1 = 6.2831853f * static_cast<float>(i + 1) / static_cast<float>(N);
		float const x[4] = { px[i] + 0.5f, px[i + 1] + 0.5f, px[i + 1] + 0.5f, px[i] + 0.5f };
		float const y[4] = { py[i] + 0.5f, py[i + 1] + 0.5f, py[i + 1] - ph[i + 1] + 0.5f, py[i] - ph[i] + 0.5f };
		float const lx[4] = { a0, a1, a1, a0 };
		float const ly[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
		// An upright surface keeps its base row's depth all the way up (GpuCfx_Upright).
		float const z[4] = { pz[i], pz[i + 1], pz[i + 1] - ph[i + 1], pz[i] - ph[i] };
		GpuCfx_Quad(s, x, y, lx, ly, z);
	}
}


int _FrontTouches = 0;		// Objects stirred this frame (Draw_Fireballs resets it).


// An ion storm strike's ring keeps the 26.12.13 look: a flat dust ring and a flat bending ring at the strike's own height.
void Draw_Storm_Ring(Fireball const & f, float age, float now, float radius, float fade)
{
	Coord g = f.At;
	g.Z = Map.Get_Height_GL(f.At);
	float const seed = ShaderFX::Hash(f.Seed, 23u);
	if (Map[f.At].Land_Type() != LAND_WATER) {
		float r, gr, b;
		Soil_Colour(Snow_Ground(g), 1.0f, r, gr, b);
		Ground_Shape(g, GPU_CFX_WORLD, GPU_CFX_ALPHA, GPU_CFX_RING, r * 1.15f, gr * 1.15f, b * 1.15f, LX::STORM_DUST_A * fade * Ion_Ramp(age * 2.0f),
			radius / 0.88f, 0.88f, LX::STORM_DUST_BAND, seed, now);
	}
	if (!GpuPost_Fx_Scene_Recording()) {
		return;
	}
	float const half_px = LX::STORM_BEND_HALF_PX_BASE + LX::STORM_BEND_HALF_PX_PER_K * f.K;
	float const quad = radius + half_px + 2.0f;
	if (!Ring_Seen(f.At, quad / LEPTONS_TO_PX)) {
		return;
	}
	float gx, gy;
	Project(g, gx, gy);
	float const z = 32768.0f - gy + Ground_Depth(g, 4.0f);
	float const bend = std::min(LX::BEND_PX_MAX, LX::BEND_PX_BASE + LX::BEND_PX_PER_K * f.K) * fade * Ion_Ramp(age * 2.0f);
	GpuPost_Fx_Scene_Ring(gx + 0.5f, gy + 0.5f, quad, radius / quad, half_px / quad, bend, seed, z);
}


/*
 * The shock of an explosion as a front standing on the ground (docs/gpu_combat_effects.md section 20.6): pieces round
 * the blast, each on the ground under its own point, so the front climbs slopes, drops down cliffs and is hidden by
 * whatever stands in front of it. Each piece is a low wall of dust, taller on the near side than the far side, that
 * bends the picture behind it; dust rises where the front has passed (none from water, less from paving) and is
 * stirred at the foot of the units it reaches.
 */
void Draw_Fire_Ring(Fireball const & f, float age, float now, float gain = 1.0f)
{
	// A projectile's hit is drawn at the size its impact earns (shockmath.h), not its art's: a light hit's front is small.
	float const ring_k = ShockMath::Ring_K(f.K, f.Impact);
	float const strength = ShockMath::Ring_Strength(f.Impact) * gain;
	float const dur = LX::RING_FRAMES_BASE + LX::RING_FRAMES_PER_K * std::min(ring_k, 1.4f);
	float const v = age / dur;
	if (v >= 1.0f) {
		return;
	}
	float const k = std::min(ring_k, 1.4f);
	float const reach = std::min(LX::RING_MAX_PX, LX::RING_BASE_PX + LX::RING_PX_PER_PX * ring_k * LX::PX_PER_K);
	float const front = 1.0f - (1.0f - v) * (1.0f - v);
	float const radius = std::max(5.0f, reach * front);
	float const fade = std::pow(1.0f - v, 1.45f);
	if (f.Source == FIRE_STORM) {
		Draw_Storm_Ring(f, age, now, radius, fade);
		return;
	}
	float const setting = Shock_Front_Scale();
	if (setting <= 0.0f) {
		return;
	}
	float const scale = setting * strength;
	float const ramp = Ion_Ramp(age * 2.0f);
	float const seed = ShaderFX::Hash(f.Seed, 23u);
	bool const blue_ring = Is_Blue_Source(f.Source);
	bool const blue_harv = (f.Source == FIRE_BLUE_HARV);
	int const origin_z = Map.Get_Height_GL(f.At);
	float const shell_px = ShockMath::Skirt_Thickness_Px(radius, k, v) * std::clamp(0.75f + 0.25f * setting, 0.6f, 1.45f);

	constexpr int N = LX::FRONT_PIECES;
	float ix[N + 1], iy[N + 1], iz[N + 1];
	float ox[N + 1], oy[N + 1], oz[N + 1], olift[N + 1];
	float bx_in[N + 1], by_in[N + 1], bkey_in[N + 1];
	float bx_out[N + 1], by_out[N + 1], bkey_out[N + 1];
	float lobe[N + 1], dust_lobe[N + 1], r_local[N + 1];
	Coord pt_mid[N + 1];
	bool seen[N + 1];

	for (int i = 0; i <= N; i++) {
		float const phi = 6.2831853f * static_cast<float>(i) / static_cast<float>(N);
		float const warp = ShockMath::Azimuth_Warp(phi, seed, v);
		float const r_probe = radius * warp;
		Coord const probe = Front_Point(f.At, r_probe, phi);
		float const slope_reach = ShockMath::Slope_Reach_Scale(origin_z, probe.Z);
		float const pile = ShockMath::Slope_Pileup(origin_z, probe.Z);
		float const r_mid = std::max(4.0f, r_probe * slope_reach);
		float const loc_shell = std::min(shell_px * (0.85f + 0.25f * warp), r_mid * 0.66f);
		float const r_in = std::max(1.5f, r_mid - 0.62f * loc_shell);
		float const r_out = r_mid + 0.38f * loc_shell;

		Coord const p_in = Front_Point(f.At, r_in, phi);
		Coord const p_out = Front_Point(f.At, r_out, phi);
		pt_mid[i] = Front_Point(f.At, r_mid, phi);
		r_local[i] = r_mid;
		seen[i] = Visible(p_out) && Visible(p_in);

		Project(p_in, ix[i], iy[i]);
		Project(p_out, ox[i], oy[i]);
		iz[i] = Ground_Depth(p_in, 4.0f);
		float const oz_ground = Ground_Depth(p_out, 4.0f);

		float const lb = ShockMath::Lobe_Energy(phi, seed, v) * pile;
		lobe[i] = lb;
		dust_lobe[i] = lb * Ground_Dust_Share(pt_mid[i]);

		// Keep dome lift bounded under 0.28 of radial shell span so T x W never crosses zero at oblique limbs.
		float const near_share = LX::FRONT_FAR + (1.0f - LX::FRONT_FAR) * (0.5f + 0.5f * std::sin(phi));
		olift[i] = std::min(loc_shell * 0.26f, (4.0f + 7.5f * k) * near_share * (0.45f + 0.55f * lb) * std::pow(1.0f - v, 0.55f) * ramp);
		oz[i] = oz_ground - olift[i];

		// Wider refractive air-pressure shell for scene distortion.
		float const r_bin = std::max(1.0f, r_mid - 0.88f * loc_shell);
		float const r_bout = r_mid + 0.52f * loc_shell;
		Coord const pb_in = Front_Point(f.At, r_bin, phi);
		Coord const pb_out = Front_Point(f.At, r_bout, phi);
		Project(pb_in, bx_in[i], by_in[i]);
		Project(pb_out, bx_out[i], by_out[i]);
		float const blift = olift[i] * 1.25f;
		by_out[i] -= blift;
		bkey_in[i] = 32768.0f - by_in[i] + Ground_Depth(pb_in, 4.0f);
		bkey_out[i] = 32768.0f - (by_out[i] + blift) + Ground_Depth(pb_out, 4.0f);
	}

	// 1. Ground-scoured turbulent dust & debris Mach billows (broken into irregular surging lobes, never a closed ring).
	if (GpuCfx_Can_Record(N)) {
		for (int i = 0; i < N; i++) {
			if (!seen[i] || !seen[i + 1] || std::max(dust_lobe[i], dust_lobe[i + 1]) <= 0.02f) {
				continue;
			}
			float r, gr, b;
			Soil_Colour(Snow_Ground(pt_mid[i]), 1.0f, r, gr, b);
			if (blue_ring) {
				// Subtle shattered blue-crystal mineral scatter in scoured soil (no neon ring outline).
				r = r * 0.76f + 0.06f;
				gr = gr * 0.76f + 0.17f;
				b = b * 0.76f + 0.26f;
			}
			float const a0 = 6.2831853f * static_cast<float>(i) / static_cast<float>(N);
			float const a1 = 6.2831853f * static_cast<float>(i + 1) / static_cast<float>(N);
			GpuCfxShape s;
			s.List = GPU_CFX_WORLD;
			s.Blend = GPU_CFX_ALPHA;
			s.Kind = GPU_CFX_SHOCK_FRONT;
			s.Seed = seed;
			s.Age = v;
			s.Time = now;
			s.R = std::min(1.0f, r * 1.08f);
			s.G = std::min(1.0f, gr * 1.08f);
			s.B = std::min(1.0f, b * 1.08f);
			s.A = std::min(0.92f, 0.96f * fade * ramp * scale);
			s.P[0] = 0.5f * (r_local[i] + r_local[i + 1]);
			s.P[1] = dust_lobe[i];
			s.P[2] = 0.0f;
			s.P[3] = dust_lobe[i + 1];
			s.P[4] = a0;
			float const x[4] = { ix[i] + 0.5f, ix[i + 1] + 0.5f, ox[i + 1] + 0.5f, ox[i] + 0.5f };
			float const y[4] = { iy[i] + 0.5f, iy[i + 1] + 0.5f, oy[i + 1] - olift[i + 1] + 0.5f, oy[i] - olift[i] + 0.5f };
			float const lx[4] = { a0, a1, a1, a0 };
			float const ly[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
			float const z[4] = { iz[i], iz[i + 1], oz[i + 1], oz[i] };
			GpuCfx_Quad(s, x, y, lx, ly, z);
		}
	}

	// 2. Fleeting transonic Wilson condensation / ionized vapor wisps only along peak overpressure lobes early in expansion.
	float const wilson_span = blue_ring ? 0.44f : 0.30f;
	if ((blue_ring || ring_k >= 0.72f) && v < wilson_span && GpuCfx_Can_Record(N)) {
		float const wu = v / wilson_span;
		float const flash = Flash_Scale();
		float const wa = (blue_harv ? 0.52f : (blue_ring ? 0.40f : 0.24f)) * std::pow(1.0f - wu, 1.35f) * ramp * flash * std::min(setting, 1.6f);
		if (wa > 0.015f) {
			for (int i = 0; i < N; i++) {
				if (!seen[i] || !seen[i + 1] || std::max(lobe[i], lobe[i + 1]) <= 0.28f) {
					continue;
				}
				float const a0 = 6.2831853f * static_cast<float>(i) / static_cast<float>(N);
				float const a1 = 6.2831853f * static_cast<float>(i + 1) / static_cast<float>(N);
				GpuCfxShape w;
				w.List = GPU_CFX_LIGHT;
				w.Blend = GPU_CFX_SCREEN;
				w.Kind = GPU_CFX_SHOCK_FRONT;
				w.Seed = ShaderFX::Hash(f.Seed, 41u);
				w.Age = wu;
				w.Time = now;
				w.R = blue_ring ? 0.34f : 0.86f;
				w.G = blue_ring ? 0.84f : 0.90f;
				w.B = blue_ring ? 1.00f : 0.96f;
				w.A = wa;
				w.P[0] = 0.5f * (r_local[i] + r_local[i + 1]);
				w.P[1] = lobe[i];
				w.P[2] = 1.0f;
				w.P[3] = lobe[i + 1];
				w.P[4] = a0;
				float const x[4] = { ix[i] + 0.5f, ix[i + 1] + 0.5f, ox[i + 1] + 0.5f, ox[i] + 0.5f };
				float const y[4] = { iy[i] + 0.5f, iy[i + 1] + 0.5f, oy[i + 1] - olift[i + 1] * 1.15f + 0.5f, oy[i] - olift[i] * 1.15f + 0.5f };
				float const lx[4] = { a0, a1, a1, a0 };
				float const ly[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
				float const z[4] = { iz[i], iz[i + 1], oz[i + 1] - olift[i + 1] * 0.15f, oz[i] - olift[i] * 0.15f };
				GpuCfx_Quad(w, x, y, lx, ly, z);
			}
		}
	}

	// 3. Asymmetric N-wave air refraction across the pressure shell, weighted by directional overpressure lobes.
	float const bend_mult = blue_harv ? 1.25f : (blue_ring ? 1.12f : 1.0f);
	float const bend = std::min(LX::FRONT_BEND_PX_MAX, (LX::FRONT_BEND_PX_BASE + LX::FRONT_BEND_PX_PER_K * ring_k) * bend_mult) * fade * ramp * scale;
	if (GpuPost_Fx_Scene_Recording() && bend > 0.05f && Ring_Seen(f.At, (radius * 1.26f + 6.0f) / LEPTONS_TO_PX)) {
		for (int i = 0; i < N; i++) {
			float const a0 = 6.2831853f * static_cast<float>(i) / static_cast<float>(N);
			float const a1 = 6.2831853f * static_cast<float>(i + 1) / static_cast<float>(N);
			float const rx0 = std::cos(a0), ry0 = 0.5f * std::sin(a0);
			float const rx1 = std::cos(a1), ry1 = 0.5f * std::sin(a1);
			float const rl0 = std::max(0.001f, std::sqrt(rx0 * rx0 + ry0 * ry0));
			float const rl1 = std::max(0.001f, std::sqrt(rx1 * rx1 + ry1 * ry1));
			float const w0 = 0.32f + 0.68f * std::min(lobe[i], 1.15f);
			float const w1 = 0.32f + 0.68f * std::min(lobe[i + 1], 1.15f);
			float const x[4] = { bx_in[i] + 0.5f, bx_in[i + 1] + 0.5f, bx_out[i + 1] + 0.5f, bx_out[i] + 0.5f };
			float const y[4] = { by_in[i] + 0.5f, by_in[i + 1] + 0.5f, by_out[i + 1] + 0.5f, by_out[i] + 0.5f };
			float const dx[4] = { (rx0 / rl0) * w0, (rx1 / rl1) * w1, (rx1 / rl1) * w1, (rx0 / rl0) * w0 };
			float const dy[4] = { (ry0 / rl0) * w0, (ry1 / rl1) * w1, (ry1 / rl1) * w1, (ry0 / rl0) * w0 };
			float const key[4] = { bkey_in[i], bkey_in[i + 1], bkey_out[i + 1], bkey_out[i] };
			GpuPost_Fx_Scene_Bend_Quad(x, y, dx, dy, bend, seed, key);
		}
	}

	// 4. Camera-facing volumetric dust billows erupted asymmetrically inside the active blowout surges (never an even circle).
	float const life = dur * 0.88f;
	int const puff_slots = blue_harv ? 18 : (blue_ring ? 14 : 12);
	float wx = 0.0f, wy = 0.0f;
	IonStormClass::Render_Wind(wx, wy);
	for (int n = 0; n < puff_slots && _Puffs < LG::MAX_PUFFS; n++) {
		float const h0 = ShaderFX::Hash(f.Seed, 300u + static_cast<unsigned>(n));
		float const h1 = ShaderFX::Hash(f.Seed, 320u + static_cast<unsigned>(n));
		float const h2 = ShaderFX::Hash(f.Seed, 340u + static_cast<unsigned>(n));
		float const phi = h0 * 6.2831853f;
		float const kick = dur * (0.06f + 0.52f * h1);
		float const vk = kick / dur;
		float const lobe_k = ShockMath::Lobe_Energy(phi, seed, vk);
		if (lobe_k < 0.22f) {
			continue;
		}
		float const pu = (age - kick) / life;
		if (pu <= 0.0f || pu >= 1.0f) {
			continue;
		}
		float const warp_k = ShockMath::Azimuth_Warp(phi, seed, vk);
		float const rk_base = std::max(4.0f, reach * (1.0f - (1.0f - vk) * (1.0f - vk))) * warp_k;
		Coord const probe_k = Front_Point(f.At, rk_base, phi);
		float const rk = rk_base * ShockMath::Slope_Reach_Scale(origin_z, probe_k.Z) * (0.66f + 0.36f * h2) * (1.0f + 0.20f * pu);
		Coord const p = Front_Point(f.At, rk, phi);
		float const dust = Ground_Dust_Share(p);
		if (dust <= 0.0f || !Visible(p)) {
			continue;
		}
		float x, y;
		Project(p, x, y);
		float r, gr, b;
		Soil_Colour(Snow_Ground(p), 1.0f, r, gr, b);
		if (blue_ring) {
			r = r * 0.72f + 0.07f;
			gr = gr * 0.72f + 0.20f;
			b = b * 0.72f + 0.30f;
		}
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_PUFF;
		s.Seed = h2;
		s.Age = pu;
		s.Time = now;
		s.R = r;
		s.G = gr;
		s.B = b;
		s.A = std::min(0.88f, LX::KICK_A * (0.55f + 0.60f * lobe_k) * dust * std::pow(1.0f - pu, 1.4f) * Ion_Ramp(pu * 5.5f) * scale);
		s.P[0] = (LX::KICK_PX + LX::KICK_PX_PER_K * k) * (0.72f + 0.52f * lobe_k) * (0.58f + 0.88f * pu);
		s.P[2] = 0.74f;
		s.Upright = false;
		float const drift_x = wx * 10.0f * pu;
		float const drift_y = wy * 5.0f * pu;
		GpuCfx_Box(s, x + drift_x + 0.5f, y + drift_y - LX::KICK_RISE_PX * (0.7f + 0.5f * lobe_k) * pu + 0.5f,
			s.P[0], s.P[0] * 0.82f, Ground_Depth(p, 2.0f));
		_Puffs++;
	}

	// Dust stirred at the foot of the units and soldiers the front is passing now.
	float const r_lep = radius / LEPTONS_TO_PX;
	float const band = 96.0f;
	for (int i = 0; i < Technos.Count() && _FrontTouches < LX::MAX_TOUCHES && _Puffs < LG::MAX_PUFFS; i++) {
		TechnoClass const * t = Technos[i];
		if (t == nullptr || !t->IsActive || t->IsInLimbo || (t->RTTI != RTTI_UNIT && t->RTTI != RTTI_INFANTRY)) {
			continue;
		}
		Coord p = t->Render_Coord();
		float const dx = static_cast<float>(p.X - f.At.X);
		float const dy = static_cast<float>(p.Y - f.At.Y);
		float const d2 = dx * dx + dy * dy;
		float const inner = std::max(0.0f, r_lep - band);
		if (d2 >= (r_lep + band) * (r_lep + band) || d2 <= inner * inner) {
			continue;
		}
		float const touch = 1.0f - std::abs(std::sqrt(d2) - r_lep) / band;
		if (touch <= 0.0f) {
			continue;
		}
		p.Z = Map.Get_Height_GL(p);
		if (t->Render_Coord().Z - p.Z >= LEVEL_LEPTON_H || !Visible(p)) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<TechnoClass *>(t)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}
		float const dust = Ground_Dust_Share(p);
		if (dust <= 0.0f) {
			continue;
		}
		float x, y;
		Project(p, x, y);
		float r, gr, b;
		Soil_Colour(Snow_Ground(p), 1.0f, r, gr, b);
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_PUFF;
		s.Seed = ShaderFX::Hash(static_cast<unsigned>(t->ID), f.Seed);
		s.Age = v;
		s.Time = now;
		s.R = r;
		s.G = gr;
		s.B = b;
		s.A = std::min(1.0f, LX::TOUCH_A * touch * dust * fade * scale);
		s.P[0] = LX::TOUCH_PX * (t->RTTI == RTTI_UNIT ? 1.4f : 0.8f);
		s.P[2] = 0.7f;
		s.Upright = false;
		float const len = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
		float const out_x = (dx - dy) / len;
		float const out_y = 0.5f * (dx + dy) / len;
		GpuCfx_Box(s, x + out_x * 4.0f + 0.5f, y + out_y * 4.0f - 2.0f + 0.5f, s.P[0], s.P[0] * 0.7f, Ground_Depth(p, 2.0f));
		_Puffs++;
		_FrontTouches++;
	}
}


void Draw_Fireballs(float now, float alpha)
{
	Track_Fireballs();
	_WarmCount = 0;
	float const view_w = static_cast<float>(TacticalRect.Width);
	float const view_h = static_cast<float>(TacticalRect.Height);
	float const fire_scale = Flash_Scale();
	int drawn = 0;
	int rings = 0;
	_FrontTouches = 0;
	int index = _FireHead;
	for (int n = 0; n < LX::EVENTS && drawn < LX::MAX_DRAWN; n++) {
		index = (index + LX::EVENTS - 1) % LX::EVENTS;
		Fireball const & f = _Fires[index];
		if (!f.Used || f.Meteor || f.K < LX::K_GLOW || !Visible(f.At)) {
			continue;
		}
		float const age = std::max(0.0f, static_cast<float>(Frame - f.Frame) + alpha);
		float x, y0;
		Project(f.At, x, y0);
		float const y = y0 + static_cast<float>(f.YOff);
		float const margin = LX::RING_MAX_PX + 60.0f;
		if (x < -margin || x > view_w + margin || y < -margin || y > view_h + margin) {
			continue;
		}
		drawn++;
		float const radius = 0.5f * f.Width;
		float const u = age / f.Life;
		float const heat = f.Gone ? 0.0f : Fire_Heat(u);
		float const size_share = 0.6f + 0.4f * std::min(f.K, 1.2f);
		float const scale = fire_scale * Death_Flash_Scale(f);
		bool const blue_fire = Is_Blue_Source(f.Source);
		if (heat > 0.02f) {
			float r, g, b;
			if (blue_fire) {
				float const ku = Ion_Ramp(u);
				r = 0.24f - 0.12f * ku;
				g = 0.82f - 0.32f * ku;
				b = 1.0f;
			} else {
				Fire_Colour(u, r, g, b);
			}
			float const halo_mult = (f.Source == FIRE_BLUE_HARV) ? 0.92f : (blue_fire ? 0.82f : 1.0f);
			int const fire_cover = Structure_Cover(f.At, nullptr, radius * LX::HALO_RX * halo_mult);
			float const z = Depth(f.At, BuildingCover::Effective_Bias(LX::DEPTH_BIAS, fire_cover, 4.0f));
			float const halo_a = blue_fire ? (LX::HALO_A * 0.55f) : LX::HALO_A;
			float const core_a = blue_fire ? (LX::CORE_A * 0.42f) : LX::CORE_A;
			if (fire_cover > 0) {
				Glow_Box_Covered(f.At, x, y, y0, radius * LX::HALO_RX * halo_mult, radius * LX::HALO_RY * halo_mult, r, g, b, std::min(0.85f, halo_a * heat * size_share * scale), z, now, 1.4f);
				Glow_Box_Covered(f.At, x, y, y0, radius * LX::CORE_RX * halo_mult, radius * LX::CORE_RY * halo_mult,
					blue_fire ? 0.76f : 1.0f, blue_fire ? 0.94f : 0.95f, blue_fire ? 1.0f : 0.75f,
					std::min(0.80f, core_a * heat * heat * scale), z, now, 2.5f);
			} else {
				Glow_Box(x, y, radius * LX::HALO_RX * halo_mult, radius * LX::HALO_RY * halo_mult, r, g, b, std::min(0.85f, halo_a * heat * size_share * scale), z, now, 1.4f);
				Glow_Box(x, y, radius * LX::CORE_RX * halo_mult, radius * LX::CORE_RY * halo_mult,
					blue_fire ? 0.76f : 1.0f, blue_fire ? 0.94f : 0.95f, blue_fire ? 1.0f : 0.75f,
					std::min(0.80f, core_a * heat * heat * scale), z, now, 2.5f);
			}
			if (_WarmCount < LX::MAX_WARM && !blue_fire) {
				FireWarm & w = _Warm[_WarmCount++];
				w.X = static_cast<float>(f.At.X);
				w.Y = static_cast<float>(f.At.Y);
				w.Z = static_cast<float>(f.At.Z);
				w.Reach = radius * LX::WARM_REACH / LEPTONS_TO_PX;
				w.Heat = heat;
			}
			if (f.K >= LX::K_SHOCK && !f.SimLit) {
				Shimmer(f.At, radius * 0.6f, radius * 0.9f, radius * 1.1f, LX::SHIMMER_PX * std::min(f.K, 1.2f) * (1.0f - u), f.Seed);
			}
		}
		if (f.Shock && rings < LX::MAX_RINGS && age < LX::RING_FRAMES_BASE + LX::RING_FRAMES_PER_K * 1.4f) {
			rings++;
			Draw_Fire_Ring(f, age, now);
		}
	}
}


/*
 * Presentation-only early ground blast scorch/crater preview decal (#17): provides immediate ground
 * impact feedback on frames before AnimClass::Middle() places the authoritative Smudge, using a pure
 * cosmetic hash of cell/coord with zero RNG calls and zero cell/simulation mutation.
 */
void Draw_Early_Blast_Ground_Previews(float now, float alpha)
{
	if (Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return;
	}
	float tint[3];
	float shade[3];
	IonStormClass::Render_Night_Tint(tint);
	NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, shade);

	int drawn = 0;
	for (int i = 0; i < Anims.Count() && drawn < 48; i++) {
		AnimClass const * const a = Anims[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo || a->Delay > 0 || a->IsBouncing
			|| a->IsBuildingAnim || a->xObject != nullptr || a->Is_Invisible() || a->Class == nullptr) {
			continue;
		}
		AnimTypeClass const * const cls = a->Class;
		if ((!cls->IsScorcher && !cls->IsCraterForming) || cls->IsReverse || a->HeightAGL >= 30) {
			continue;
		}
		int mid_frame = -1;
		if (!cls->HasExplicitMiddleFrames) {
			mid_frame = cls->Biggest;
		} else {
			for (int m = 0; m < cls->MiddleFrames.Count(); m++) {
				int const mf = cls->MiddleFrames[m];
				if (mf > cls->Start && (mid_frame < 0 || mf < mid_frame)) {
					mid_frame = mf;
				}
			}
		}
		if (mid_frame <= cls->Start || (cls->Stages > 0 && mid_frame >= cls->Start + cls->Stages)) {
			continue;
		}
		int const cur_frame = cls->Start + a->Fetch_Stage();
		if (cur_frame < cls->Start || cur_frame >= mid_frame) {
			continue;
		}
		Coord const center = a->Center_Coord();
		Cell const cell = center.As_Cell();
		if (!Map.In_Radar(cell) || !Visible(center)) {
			continue;
		}
		CellClass const & c = Map[cell];
		if (c.Smudge != SMUDGE_NONE || c.Cell_Building() != nullptr
			|| c.Land_Type() == LAND_WATER || c.Is_Tile_With_Water()) {
			continue;
		}

		unsigned const h_seed = static_cast<unsigned>(cell.X) * 73856093u
			^ static_cast<unsigned>(cell.Y) * 19349663u
			^ static_cast<unsigned>(center.X & 0xFF) * 83492791u
			^ static_cast<unsigned>(center.Y & 0xFF) * 2654435761u;
		bool const as_crater = cls->IsCraterForming && (!cls->IsScorcher || ShaderFX::Hash(h_seed, 1u) >= 0.5f);
		if (!SmudgeTypeClass::Any_Can_Place_Here(cell, as_crater)) {
			continue;		// A road, a slope or a Tiberium field takes no mark.
		}
		if (!GpuCfx_Can_Record(as_crater ? 2 : 1)) {
			break;
		}

		int w_px = 30;
		int h_px = 30;
		if (ShapeSet const * const shp = static_cast<ShapeSet const *>(cls->Get_Image_Data())) {
			int const rf = (mid_frame < shp->Get_Count()) ? mid_frame : 0;
			if (rf < shp->Get_Count()) {
				Rect const rc = shp->Get_Rect(rf);
				if (rc.Width > 0) w_px = rc.Width;
				if (rc.Height > 0) h_px = rc.Height;
			}
		}
		float const max_rx = cls->IsForceBigCraters ? 30.0f : 24.0f;
		float const base_rx = std::clamp(0.32f * static_cast<float>(std::max(w_px, h_px)), 10.0f, max_rx)
			* (0.92f + 0.16f * ShaderFX::Hash(h_seed, 2u));
		float const span = static_cast<float>(std::max(1, mid_frame - cls->Start));
		float const prog = std::clamp((static_cast<float>(cur_frame - cls->Start) + alpha) / span, 0.0f, 1.0f);
		float const env = std::min(1.0f, 0.52f + 0.72f * prog);
		float const rx = base_rx * (0.86f + 0.14f * prog);

		Coord g = center;
		g.Z = Map.Get_Height_GL(center);
		float gx = 0.0f, gy = 0.0f;
		Project(g, gx, gy);
		if (!On_View(g, rx + 32.0f)) {
			continue;
		}
		float const gz = Ground_Depth(g, 3.5f);

		GpuCfxShape stain;
		stain.List = GPU_CFX_GROUND;
		stain.Blend = GPU_CFX_ALPHA;
		stain.Kind = GPU_CFX_STAIN;
		stain.Seed = ShaderFX::Hash(h_seed, 7u);
		stain.Time = now;
		stain.R = (as_crater ? 0.055f : 0.045f) * shade[0];
		stain.G = (as_crater ? 0.048f : 0.040f) * shade[1];
		stain.B = (as_crater ? 0.042f : 0.036f) * shade[2];
		stain.A = (as_crater ? 0.62f : 0.54f) * env;
		stain.P[2] = as_crater ? 0.45f : 0.72f;
		GpuCfx_Box(stain, gx + 0.5f, gy + 0.5f, rx, rx * 0.5f, gz);

		if (as_crater) {
			float sr = 0.0f, sg = 0.0f, sb = 0.0f;
			Soil_Colour(Snow_Ground(g), 1.0f, sr, sg, sb);
			GpuCfxShape rim;
			rim.List = GPU_CFX_GROUND;
			rim.Blend = GPU_CFX_ALPHA;
			rim.Kind = GPU_CFX_RING;
			rim.Seed = ShaderFX::Hash(h_seed, 11u);
			rim.Time = now;
			rim.R = sr * 0.52f * shade[0];
			rim.G = sg * 0.50f * shade[1];
			rim.B = sb * 0.48f * shade[2];
			rim.A = 0.46f * env;
			rim.P[2] = 0.66f;
			rim.P[3] = 0.24f;
			GpuCfx_Box(rim, gx + 0.5f, gy + 0.5f, rx * 0.94f, rx * 0.47f, gz);
		}
		drawn++;
	}
}


// Extra shadow-casting flash lights (via Meteor_Light with GPU_LIGHT_SHADOW), where no sim explosion light is already present.
void Fire_Lights(float alpha)
{
	Track_Fireballs();
	float const scale = Flash_Scale();
	int lit = 0;
	int index = _FireHead;
	for (int n = 0; n < LX::EVENTS && lit < LX::MAX_LIGHTS; n++) {
		index = (index + LX::EVENTS - 1) % LX::EVENTS;
		Fireball const & f = _Fires[index];
		if (!f.Used || !f.Light || f.Meteor) {
			continue;
		}
		float const dur = LX::LIGHT_FRAMES_BASE + LX::LIGHT_FRAMES_PER_K * std::min(f.K, 1.4f);
		float const v = std::max(0.0f, (static_cast<float>(Frame - f.Frame) + alpha) / dur);
		if (v >= 1.0f || !Visible(f.At)) {
			continue;
		}
		float const k = (LX::LIGHT_BASE + LX::LIGHT_PER_K * std::min(f.K, 1.6f)) * (1.0f - v) * (1.0f - v) * scale * Death_Flash_Scale(f);
		Coord p = f.At;
		p.Z += static_cast<int>(LX::LIGHT_LIFT);
		if (Is_Blue_Source(f.Source)) {
			float const boost = (f.Source == FIRE_BLUE_HARV) ? 1.45f : 1.18f;
			Meteor_Light(p, (LX::LIGHT_REACH_BASE + LX::LIGHT_REACH_PER_K * std::min(f.K, 1.7f)) * boost,
				k * 0.30f * boost, k * 0.84f * boost, k * 1.15f * boost);
		} else {
			Meteor_Light(p, LX::LIGHT_REACH_BASE + LX::LIGHT_REACH_PER_K * std::min(f.K, 1.4f), k, k * 0.72f, k * 0.38f);
		}
		lit++;
	}
}


/*
 * ---- Ground fires -------------------------------------------------------------------------
 * Every live fire animation (FIRE1-4 left by napalm and flame weapons, the sticky BURN anims and
 * the flames of burning objects, flaming infantry) is read from the anim list once per frame.
 * The sprite is lifted in AnimClass::Draw_It (Tag_Fire_Anim); here each fire gets a glow, and
 * fires within CELL_MERGE cells share one light, one heat shimmer and one smoke wisp so a field
 * of fifty costs at most MAX_FIRES glows, MAX_LIGHTS lights, MAX_SHIMMERS shimmers and
 * MAX_WISPS wisps. Nothing is written to the simulation and no random number is drawn.
 */
namespace LFR = ShaderFxLook::Fire;

/*
 * ---- Burning trees -----------------------------------------------------------------------
 * A tree's fire is one animation attached to it (TerrainClass::Catch_Fire). In the GPU world view it is drawn via
 * Tree_Burn_Look and fs_gpusprite.sc: a front spreads over the sprite's pixels from where the fire was lit (preheat,
 * combustion fissures, char and ember specks), an expanded non-depth pass advects turbulent flames off burning foliage
 * (Burn_Tree_Flames), and glowing embers, heat shimmer and smoke rise above the crown (Tree_Flames, treeburn.h). Tree_Lit
 * remembers when and from where; the silhouette is read from the sprite frame being drawn. The record outlives the fire,
 * so the char stays.
 */
struct TreeFireState
{
	int Lit = 0;						// Game frame the tree caught fire.
	bool HasFrom = false;
	Coord From;							// Where the fire came from (a neighbour, the blast); else the tree's foot.
	ShapeSet const * Shape = nullptr;	// The sprite the silhouette was read from (null: not read yet).
	int ShapeFrame = -1;
	float LitX = 0.0f;					// Where the fire was lit, sprite frame pixels.
	float LitY = 0.0f;
	TreeBurn::Shape Burn;
	float Fade = 1.0f;					// The fire animation's level when last drawn (Tree_Fire_Fade).
	int OutFrame = -1;					// Game frame the fire was first seen out (-1 while it burns).
};

std::unordered_map<int, TreeFireState> _TreeFires;		// By tree ID.
int _HitObject = -1;		// The object Explosion_Damage is about to damage (Hit_Prepare), and the blast.
Coord _HitBlast;
bool _TreeBurnOn = true;		// Bench only: off draws a burning tree as one flame.


// The tree a fire animation burns on, or null.
TerrainClass const * Burning_Tree(AnimClass const & anim)
{
	ObjectClass const * host = anim.xObject;
	if (host == nullptr || host->RTTI != RTTI_TERRAIN || !host->IsActive || host->IsInLimbo) {
		return nullptr;
	}
	TerrainClass const * tree = static_cast<TerrainClass const *>(host);
	return (tree->Class != nullptr) ? tree : nullptr;
}


// The record of a burning tree. One never seen catching fire (a loaded game) is taken as engulfed already.
TreeFireState & Tree_Fire_State(TerrainClass const & tree)
{
	auto found = _TreeFires.find(tree.ID);
	if (found == _TreeFires.end()) {
		TreeFireState s;
		s.Lit = Frame - TreeBurn::ENGULF_FRAMES - TreeBurn::GROW_FRAMES;
		found = _TreeFires.emplace(tree.ID, s).first;
	}
	return found->second;
}


// 1 while the fire burns, falling to 0 over the last link of its animation chain (FIRE2 -> FIRE3: the fire dying down).
float Tree_Fire_Fade(AnimClass const & anim)
{
	if (anim.Class == nullptr || anim.Class->ChainTo != nullptr) {
		return 1.0f;
	}
	int const loops = std::max(1, anim.Class->Loops);
	int const stages = std::max(1, anim.Class->Stages);
	float const left = static_cast<float>(std::max(0, static_cast<int>(anim.Loops) - 1)) + 1.0f - static_cast<float>(anim.Fetch_Stage()) / static_cast<float>(stages);
	return std::clamp(left / static_cast<float>(loops), 0.0f, 1.0f);
}


// The sprite frame TerrainClass::Draw_It draws for a tree.
int Tree_Frame(TerrainClass const & tree)
{
	if (tree.Is_Crumbling()) {
		return tree.Fetch_Stage() + 1;
	}
	return (tree.Strength < 2) ? 1 : 0;
}


// The frame's top left in view pixels, as TerrainClass::Draw_It centres the sprite.
void Tree_Frame_Origin(TerrainClass const & tree, ShapeSet const & shapes, Rect const & r, float & ox, float & oy)
{
	float px, py;
	Project(tree.Render_Coord(), px, py);
	Cell const cell = tree.Get_Cell();
	int const lift = Map.In_Radar(cell) ? TreeLift_Pixels(Map[cell]) : 0;
	ox = px - static_cast<float>(shapes.Get_Width() / 2) + static_cast<float>(r.X);
	oy = py + static_cast<float>(tree.Class->Draw_Fudge() - lift) - static_cast<float>(shapes.Get_Height() / 2) + static_cast<float>(r.Y);
}


// Metadata fallback helper for trees whose base .SHP is absent.
static ShpMeta::Entry const * Tree_Shp_Meta(TerrainClass const & tree)
{
	if (tree.Class == nullptr || Scen == nullptr) {
		return nullptr;
	}
	char meta_name[MAX_PATH] = {};
	char meta_fallback[MAX_PATH] = {};
	if (tree.Class->IsTheater) {
		_makepath(meta_name, NULL, NULL, tree.Class->Graphic_Name(), Theater_Art_Suffix(tree.Class->Graphic_Name(), Scen->Theater));
		_makepath(meta_fallback, NULL, NULL, tree.Class->Graphic_Name(), Theater_Art_Suffix(tree.Class->Graphic_Name(), THEATER_TEMPERATE));
	} else {
		_makepath(meta_name, NULL, NULL, tree.Class->Graphic_Name(), ".SHP");
	}
	return ShpMeta::Find_Loaded(meta_name, meta_fallback);
}

static bool Tree_Meta_Bounds(TerrainClass const & tree, int & out_cw, int & out_ch, Rect & out_rect)
{
	if (ShpMeta::Entry const * const meta = Tree_Shp_Meta(tree)) {
		ShpMeta::Rect4 const r = meta->Rect0.Is_Valid() ? meta->Rect0 : meta->UnionRect;
		if (meta->W > 0 && meta->H > 0 && r.Is_Valid()) {
			out_cw = meta->W;
			out_ch = meta->H;
			out_rect = Rect(r.X, r.Y, r.Width, r.Height);
			return true;
		}
	}
	TreeMesh::Model model;
	if (tree.Class != nullptr && TreeMesh::Find(*tree.Class, 0, model)) {
		out_cw = 96;
		out_ch = 96;
		out_rect = Rect(24, 12, 48, 72);
		return true;
	}
	return false;
}

// Reads the silhouette of the frame a burning tree is drawn with, and where on it the fire was lit.
void Tree_Read_Shape(TerrainClass const & tree, TreeFireState & state)
{
	ShapeSet const * shapes = static_cast<ShapeSet const *>(tree.Get_Image_Data());
	state.Shape = shapes;
	state.Burn = TreeBurn::Shape();
	if (shapes == nullptr || shapes->Get_Count() <= 0) {
		int cw = 0, ch = 0;
		Rect r;
		if (!Tree_Meta_Bounds(tree, cw, ch, r)) {
			return;
		}
		state.ShapeFrame = Tree_Frame(tree);
		float px = 0.0f, py = 0.0f;
		Project(tree.Render_Coord(), px, py);
		Cell const cell = tree.Get_Cell();
		int const lift = Map.In_Radar(cell) ? TreeLift_Pixels(Map[cell]) : 0;
		float const ox = px - static_cast<float>(cw / 2) + static_cast<float>(r.X);
		float const oy = py + static_cast<float>(tree.Class->Draw_Fudge() - lift) - static_cast<float>(ch / 2) + static_cast<float>(r.Y);
		state.LitX = 0.5f * static_cast<float>(r.Width);
		state.LitY = static_cast<float>(r.Height);
		if (state.HasFrom) {
			float fx = 0.0f, fy = 0.0f;
			Project(state.From, fx, fy);
			state.LitX = fx - ox;
			state.LitY = fy - oy;
		}
		std::vector<uint8_t> solid(static_cast<size_t>(r.Width) * static_cast<size_t>(r.Height), 1u);
		state.Burn = TreeBurn::Read_Shape(solid.data(), r.Width, r.Height, state.LitX, state.LitY);
		return;
	}
	int const frame = std::clamp(Tree_Frame(tree), 0, std::max(0, shapes->Get_Count() / 2 - 1));
	state.ShapeFrame = Tree_Frame(tree);
	Rect const r = shapes->Get_Rect(frame);
	unsigned char const * data = static_cast<unsigned char const *>(shapes->Get_Data(frame));
	if (data == nullptr || r.Width <= 0 || r.Height <= 0 || r.Width > 1024 || r.Height > 1024) {
		return;
	}
	static std::vector<uint8_t> mask;
	mask.assign(static_cast<size_t>(r.Width) * static_cast<size_t>(r.Height), 0);
	if (!shapes->Is_RLE_Compressed(frame)) {
		for (size_t i = 0; i < mask.size(); i++) {
			mask[i] = (data[i] != 0) ? 1 : 0;
		}
	} else {
		unsigned char const * line = data;
		for (int y = 0; y < r.Height; y++) {
			int const length = line[0] | (line[1] << 8);
			if (length < 2) {
				break;
			}
			unsigned char const * p = line + 2;
			unsigned char const * const end = line + length;
			int x = 0;
			while (p < end && x < r.Width) {
				unsigned char const value = *p++;
				if (value == 0) {
					if (p >= end) {
						break;
					}
					x += *p++;
				} else {
					mask[static_cast<size_t>(y) * static_cast<size_t>(r.Width) + static_cast<size_t>(x)] = 1;
					x++;
				}
			}
			line = end;
		}
	}
	float ox, oy;
	Tree_Frame_Origin(tree, *shapes, r, ox, oy);
	state.LitX = 0.5f * static_cast<float>(r.Width);
	state.LitY = static_cast<float>(r.Height);
	if (state.HasFrom) {
		float fx, fy;
		Project(state.From, fx, fy);
		state.LitX = fx - ox;
		state.LitY = fy - oy;
	}
	state.Burn = TreeBurn::Read_Shape(mask.data(), r.Width, r.Height, state.LitX, state.LitY);
}


// The record of a tree that burns or has burnt, its silhouette read from the frame drawn now; null for any other tree.
TreeFireState * Tree_Burn_State(TerrainClass const & tree)
{
	TreeFireState * state = nullptr;
	auto found = _TreeFires.find(tree.ID);
	if (found != _TreeFires.end()) {
		state = &found->second;
	} else if (tree.Is_On_Fire()) {
		state = &Tree_Fire_State(tree);
	} else {
		return nullptr;
	}
	if (state->Shape != static_cast<ShapeSet const *>(tree.Get_Image_Data()) || state->ShapeFrame != Tree_Frame(tree)) {
		Tree_Read_Shape(tree, *state);
	}
	return state;
}


// Game frames since the tree was lit, between game frames.
float Tree_Fire_Age(TreeFireState const & state)
{
	return static_cast<float>(Frame - state.Lit) + RenderInterp::Alpha();
}


// Share 0..1 of a fire animation's own size its glow and light take: the burning share of a tree, 1 for any other fire.
float Tree_Fire_Share(AnimClass const & anim)
{
	TerrainClass const * tree = Burning_Tree(anim);
	if (tree == nullptr || !_TreeBurnOn) {
		return 1.0f;
	}
	TreeFireState & state = Tree_Fire_State(*tree);
	if (state.Shape == nullptr || state.Burn.Reach <= 0.0f) {
		return 0.5f;
	}
	return std::max(0.15f, TreeBurn::Burning_Share(state.Burn.Reach, Tree_Fire_Age(state), Tree_Fire_Fade(anim)));
}


struct FireSpot
{
	Coord At;
	float Size;
	float Flicker;
	unsigned Seed;
	bool Own;			// A burning object's own spill light is already near.
	bool Tree = false;	// Attached to a burning TerrainClass tree.
	float FootY = 0.0f;	// Tree foot screen row (tactical pixels, TreeLift applied).
	float GroundZ = 0.0f;	// Tree ground depth offset (-Height + TreeLift::Depth).
};

struct FireCluster
{
	float X = 0.0f, Y = 0.0f, Z = 0.0f;
	float Heat = 0.0f;
	float Flicker = 0.0f;
	int Count = 0;
	int Free = 0;		// Fires in it that are not near a burning object.
	int Trees = 0;		// Fires in it attached to burning trees.
	float TreeFootY = 0.0f;
	float TreeGroundZ = 0.0f;
	float TreeWeight = 0.0f;
	unsigned Seed = 0;
};

// The flicker of one fire for the frame it is on: a hash of the animation's stage, so it changes as the flames do.
float Fire_Flicker(AnimClass const & a)
{
	float const stage = static_cast<float>(a.Fetch_Stage());
	float const amp = LFR::FLICKER * ((AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? ShaderFxLook::Blast::REDUCED_FLASH : 1.0f);
	return 1.0f + amp * (ShaderFX::Hash(static_cast<unsigned>(a.ID), static_cast<unsigned>(stage) + 11u) - 0.5f);
}

// Gathers the visible fires of this frame; returns their clusters in the given vector.
int Gather_Fires(std::vector<FireSpot> & spots, std::vector<FireCluster> & clusters)
{
	spots.clear();
	clusters.clear();
	static std::vector<std::pair<Coord, float>> burning;
	burning.clear();
	bool any = false;
	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass const * a = Anims[i];
		if (a != nullptr && a->IsActive && a->Class != nullptr && Ground_Fire_Size(a->Class) > 0.0f) {
			any = true;
			break;
		}
	}
	if (!any) {
		return 0;
	}
	if (Rule != nullptr) {
		float const red = static_cast<float>(Rule->ConditionRed);
		for (int i = 0; i < Technos.Count() && static_cast<int>(burning.size()) < LFR::MAX_BURNING; i++) {
			TechnoClass const * t = Technos[i];
			if (t == nullptr || !t->IsActive || t->IsInLimbo || t->Strength <= 0 || t->RTTI == RTTI_INFANTRY || t->RTTI == RTTI_AIRCRAFT) {
				continue;
			}
			if (static_cast<float>(t->Get_Health_Ratio()) <= red) {
				burning.emplace_back(t->Center_Coord(), (t->RTTI == RTTI_BUILDING) ? LFR::OWN_LIGHT_CELLS_BUILDING : LFR::OWN_LIGHT_CELLS_UNIT);
			}
		}
	}
	for (int i = 0; i < Anims.Count() && static_cast<int>(spots.size()) < LFR::MAX_FIRES; i++) {
		AnimClass const * a = Anims[i];
		if (a == nullptr || !a->IsActive || a->Class == nullptr || a->IsBouncing || a->IsBuildingAnim || a->Is_Invisible() || a->Delay > 0) {
			continue;
		}
		float const size = Ground_Fire_Size(a->Class);
		if (size <= 0.0f) {
			continue;
		}
		Coord const at = a->Center_Coord();
		if (!Visible(at) || CollapseFX::Is_Drowned(at)) {
			continue;
		}
		FireSpot s;
		s.At = at;
		s.Size = size * Tree_Fire_Share(*a);
		s.Flicker = Fire_Flicker(*a);
		s.Seed = static_cast<unsigned>(a->ID);
		s.Own = false;
		if (TerrainClass const * const tree = Burning_Tree(*a)) {
			float tx, ty;
			Project(tree->Render_Coord(), tx, ty);
			Cell const cell = tree->Get_Cell();
			int const lift = Map.In_Radar(cell) ? TreeLift_Pixels(Map[cell]) : 0;
			s.Tree = true;
			s.FootY = ty - static_cast<float>(lift);
			s.GroundZ = static_cast<float>(-TacticalMap->Z_Lepton_To_Pixel(tree->Height) + TreeLift::Depth(lift));
		}
		for (auto const & b : burning) {
			float const dx = static_cast<float>(at.X - b.first.X);
			float const dy = static_cast<float>(at.Y - b.first.Y);
			float const reach = b.second * static_cast<float>(CELL_LEPTON);
			if (dx * dx + dy * dy < reach * reach) {
				s.Own = true;
				break;
			}
		}
		spots.push_back(s);
	}
	static std::unordered_map<long long, int> grid;
	grid.clear();
	float const square = LFR::CELL_MERGE * static_cast<float>(CELL_LEPTON);
	for (FireSpot const & s : spots) {
		long long const key = (static_cast<long long>(std::floor(static_cast<float>(s.At.X) / square)) << 32)
			^ static_cast<long long>(static_cast<unsigned>(static_cast<int>(std::floor(static_cast<float>(s.At.Y) / square))));
		auto it = grid.find(key);
		if (it == grid.end()) {
			it = grid.emplace(key, static_cast<int>(clusters.size())).first;
			clusters.emplace_back();
			clusters.back().Seed = s.Seed;
		}
		FireCluster & c = clusters[static_cast<size_t>(it->second)];
		float const w = s.Size;
		c.X += static_cast<float>(s.At.X) * w;
		c.Y += static_cast<float>(s.At.Y) * w;
		c.Z += static_cast<float>(s.At.Z) * w;
		c.Heat += w;
		c.Flicker += s.Flicker * w;
		c.Count++;
		if (!s.Own) {
			c.Free++;
		}
		if (s.Tree) {
			c.Trees++;
			c.TreeFootY += s.FootY * w;
			c.TreeGroundZ += s.GroundZ * w;
			c.TreeWeight += w;
		}
	}
	for (FireCluster & c : clusters) {
		c.X /= c.Heat;
		c.Y /= c.Heat;
		c.Z /= c.Heat;
		c.Flicker /= c.Heat;
		if (c.TreeWeight > 0.0f) {
			c.TreeFootY /= c.TreeWeight;
			c.TreeGroundZ /= c.TreeWeight;
		}
	}
	return static_cast<int>(spots.size());
}

std::vector<FireSpot> _FireSpots;
std::vector<FireCluster> _FireClusters;


// One merged warm light per cluster (the strongest MAX_LIGHTS), none where a burning object's own light is.
void Ground_Fire_Lights(void)
{
	Gather_Fires(_FireSpots, _FireClusters);
	std::vector<FireCluster const *> order;
	for (FireCluster const & c : _FireClusters) {
		if (c.Free > 0) {
			order.push_back(&c);
		}
	}
	size_t const keep = std::min<size_t>(order.size(), LFR::MAX_LIGHTS);
	std::partial_sort(order.begin(), order.begin() + static_cast<std::ptrdiff_t>(keep), order.end(),
		[](FireCluster const * a, FireCluster const * b) { return a->Heat > b->Heat; });
	float const scale = Flash_Scale();
	for (size_t i = 0; i < keep; i++) {
		FireCluster const & c = *order[i];
		float const heat = std::min(c.Heat, LFR::HEAT_CAP);
		float const k = (LFR::LIGHT_BASE + LFR::LIGHT_PER_HEAT * heat) * c.Flicker * scale;
		Coord p(static_cast<int>(c.X), static_cast<int>(c.Y), static_cast<int>(c.Z) + static_cast<int>(LFR::LIGHT_LIFT));
		Meteor_Light(p, LFR::LIGHT_REACH_BASE + LFR::LIGHT_REACH_PER_HEAT * heat, k, k * 0.62f, k * 0.26f);
	}
}


void Draw_Ground_Fires(float now)
{
	Gather_Fires(_FireSpots, _FireClusters);
	if (_FireSpots.empty()) {
		return;
	}
	/*
	 * Overlapping glows screen-blend toward white, so each fire's glow is shared out by the fires
	 * whose halos cover it (sizes weighted by (1 - d^2/R^2)^2): a stack is no brighter at its
	 * centre than STACK_GAIN single fires, and spreads over the whole stack instead.
	 */
	for (FireSpot const & s : _FireSpots) {
		float const halo = LFR::HALO_PX + LFR::HALO_PX_PER_SIZE * s.Size;
		float const reach = halo * LFR::LEPTONS_PER_HALO_PX;
		float local = 0.0f;
		for (FireSpot const & o : _FireSpots) {
			float const dx = static_cast<float>(o.At.X - s.At.X);
			float const dy = static_cast<float>(o.At.Y - s.At.Y);
			float const q = (dx * dx + dy * dy) / (reach * reach);
			if (q < 1.0f) {
				local += o.Size * (1.0f - q) * (1.0f - q);
			}
		}
		float const share = (local > LFR::STACK_GAIN) ? LFR::STACK_GAIN / local : 1.0f;
		Coord at = s.At;
		at.Z += static_cast<int>(LFR::GLOW_LIFT);
		float const body = (0.5f + 0.5f * s.Size) * share;
		if (s.Tree) {
			Tree_Glow_At(at, s.FootY, s.GroundZ, halo, 1.0f, 0.55f, 0.18f, LFR::HALO_A * body * s.Flicker, 0.0f, now);
			Tree_Glow_At(at, s.FootY, s.GroundZ, halo * LFR::CORE_SHARE, 1.0f, 0.86f, 0.52f, LFR::CORE_A * body * s.Flicker, TreeBurn::GLOW_CORE_MARGIN, now);
		} else {
			int const fire_cover = Structure_Cover(s.At, nullptr, halo);
			float const glow_bias = BuildingCover::Effective_Bias(8.0f, fire_cover, 4.0f);
			Glow_At(at, halo, 1.0f, 0.55f, 0.18f, LFR::HALO_A * body * s.Flicker, glow_bias, now, fire_cover > 0);
			Glow_At(at, halo * LFR::CORE_SHARE, 1.0f, 0.86f, 0.52f, LFR::CORE_A * body * s.Flicker, glow_bias, now, fire_cover > 0);
		}
		// The ground the flame stands on, lit in a flattened warm patch (shared out like the glow).
		Coord g = s.At;
		g.Z = Map.Get_Height_GL(s.At);
		float gx, gy;
		Project(g, gx, gy);
		GpuCfxShape pool;
		pool.List = GPU_CFX_LIGHT;
		bool const lift = GpuCfx_Lift_Wanted();
		pool.Blend = lift ? GPU_CFX_LIFT : GPU_CFX_SCREEN;
		pool.Kind = GPU_CFX_GLOW;
		pool.Time = now;
		pool.R = 1.0f;
		pool.G = 0.50f;
		pool.B = 0.16f;
		pool.A = std::min(1.0f, LFR::POOL_A * body * s.Flicker * Dev_Look(DEVLOOK_FLAMES)) * (lift ? GpuLightLook::POOL_MULT_GAIN : 1.0f);
		pool.P[1] = 1.0f;
		float const prx = halo * LFR::POOL_RX_PER_HALO;
		GpuCfx_Box(pool, gx + 0.5f, gy + 0.5f, prx, prx * 0.5f, Ground_Depth(g, s.Tree ? 1.0f : 2.0f));
	}
	int shimmers = 0;
	int wisps = 0;
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	for (FireCluster const & c : _FireClusters) {
		bool const all_trees = (c.Trees > 0 && c.Trees == c.Count);
		Coord const at(static_cast<int>(c.X), static_cast<int>(c.Y), static_cast<int>(c.Z));
		if (c.Free > 0 && c.Heat >= LFR::SHIMMER_HEAT && shimmers < LFR::MAX_SHIMMERS) {
			float const h = std::min(c.Heat, LFR::HEAT_CAP);
			Shimmer(at, 18.0f + 4.0f * h, 12.0f + 5.0f * h, 16.0f + 6.0f * h, LFR::SHIMMER_PX, c.Seed, all_trees ? 4.0f : 12.0f);
			shimmers++;
		}
		if (c.Heat < LFR::WISP_HEAT || wisps >= LFR::MAX_WISPS) {
			continue;
		}
		wisps++;
		for (int j = 0; j < 2; j++) {
			float const phase = now / LFR::WISP_CYCLE_S + 0.5f * static_cast<float>(j) + ShaderFX::Hash(c.Seed, 91u);
			float const u = phase - std::floor(phase);
			Coord p = at;
			p.Z += static_cast<int>(40.0f + LFR::WISP_RISE * u);
			p.X += static_cast<int>(east * 60.0f * u);
			p.Y += static_cast<int>(-north * 60.0f * u);
			if (!Visible(p)) {
				continue;
			}
			float x, y;
			Project(p, x, y);
			float const rad = 4.0f + 7.0f * u;
			GpuCfxShape s;
			s.List = GPU_CFX_WORLD;
			s.Blend = GPU_CFX_ALPHA;
			s.Kind = GPU_CFX_PUFF;
			s.Seed = ShaderFX::Hash(c.Seed, 92u + static_cast<unsigned>(j));
			s.Age = u;
			s.Time = now;
			s.R = 0.34f;
			s.G = 0.30f;
			s.B = 0.28f;
			s.A = LFR::WISP_A * std::min(1.0f, c.Heat) * (1.0f - u) * std::min(1.0f, u / 0.15f);
			s.P[0] = rad;
			s.P[2] = 0.7f;
			s.P[3] = 0.8f * (1.0f - u);
			if (all_trees) {
				s.Upright = true;
				float const wz = TreeBurn::Upright_Cfx_Offset(c.TreeFootY, c.TreeGroundZ - 1.0f, y + 0.5f, 0.0f);
				GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.8f, wz);
			} else {
				int const wisp_cover = Structure_Cover(at, nullptr, rad + 8.0f);
				float const wz = Depth(p, BuildingCover::Effective_Bias(6.0f, wisp_cover, 4.0f));
				if (wisp_cover > 0) {
					float z_top = 0.0f, z_bot = 0.0f;
					BuildingCover::Blast_Box_Depths(y, y + 0.5f, rad * 0.8f, wz, z_top, z_bot);
					GpuCfx_Box_Depths(s, x + 0.5f, y + 0.5f, rad, rad * 0.8f, z_top, z_bot);
				} else {
					GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.8f, wz);
				}
			}
		}
	}
}


/*
 * ---- Shader flames (FX2) ------------------------------------------------------------------
 * A fire animation or a burning-fuel particle is drawn as fs_cfx.sc kind 20 in its sprite's place, from the bounds of
 * the sprite frame it would have shown this frame, so the flame starts, grows, flickers and dies with the art's own
 * timing and covers the same ground. The bounds jump between frames; the drawn size follows them over SMOOTH_S. Glow,
 * light, shimmer and wisps stay with the ground fire code above.
 */
namespace LFL = ShaderFxLook::Flame;

struct FlameTrack
{
	float Dx = 0.0f, Db = 0.0f;		// Flame centre and base from the animation's point, view pixels.
	float Half = 0.0f, Height = 0.0f;
	float Clock = 0.0f;
};

std::unordered_map<int, FlameTrack> _Flames;
unsigned _FlameSerial = 0;
int _FlameCount = 0;
int _BallCount = 0;
int _FlameSmoke = 0;

void Flame_Counters(void)
{
	unsigned const serial = GpuPost_Fx_Serial();
	if (serial != _FlameSerial) {
		_FlameSerial = serial;
		_FlameCount = 0;
		_BallCount = 0;
		_FlameSmoke = 0;
	}
}


float Flame_Flicker(void)
{
	return (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? ShaderFxLook::Blast::REDUCED_FLASH : 1.0f;
}


void Flame_Prune(float now)
{
	for (auto it = _Flames.begin(); it != _Flames.end();) {
		if (now < it->second.Clock || now - it->second.Clock > LFL::FORGET_S) {
			it = _Flames.erase(it);
		} else {
			++it;
		}
	}
}


// A wisp of dark smoke curling off the top of a flame (two puffs a cycle), leaning with the wind.
void Flame_Smoke(float cx, float top, float half, float heat, unsigned id, float z, float now)
{
	if (_FlameSmoke >= LFL::MAX_SMOKE) {
		return;
	}
	_FlameSmoke++;
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	float const k = std::min(1.0f, Dev_Look(DEVLOOK_FLAMES));
	for (int j = 0; j < 2; j++) {
		float const phase = now / LFL::SMOKE_CYCLE_S + 0.5f * static_cast<float>(j) + ShaderFX::Hash(id, 71u);
		float const u = phase - std::floor(phase);
		float const rise = (LFL::SMOKE_RISE_PX + half) * u;
		float const rad = 0.45f * half + (3.0f + 0.6f * half) * u;
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_PUFF;
		s.Seed = ShaderFX::Hash(id, 72u + static_cast<unsigned>(j));
		s.Age = u;
		s.Time = now;
		s.R = 0.26f;
		s.G = 0.24f;
		s.B = 0.23f;
		s.A = LFL::SMOKE_A * k * (0.5f + 0.5f * heat) * (1.0f - u) * std::min(1.0f, u / 0.15f);
		s.P[0] = rad;
		s.P[2] = 0.7f;
		s.P[3] = 0.6f * (1.0f - u);
		float const sy = top - rise + 0.5f;
		float z_top = 0.0f, z_bot = 0.0f;
		BuildingCover::Blast_Box_Depths(top, sy, rad * 0.85f, z, z_top, z_bot);
		GpuCfx_Box_Depths(s, cx + east * 9.0f * u + 0.5f, sy, rad, rad * 0.85f, z_top, z_bot);
	}
}


int _TreeFlameCount = 0;
unsigned _TreeFlameSerial = 0;


// Falling rain's toll on the flames' look, 1 dry .. 1 - RAIN_SHRINK in a downpour.
float Rain_Flame_Scale(void)
{
	float wet, rain, snow, dust;
	IonStormClass::Render_Surface_State(wet, rain, snow, dust);
	return 1.0f - LFL::RAIN_SHRINK * std::clamp(rain, 0.0f, 1.0f);
}


/*
 * A burning tree's atmospheric companions: glowing embers drifting up off the crown, heat shimmer, and smoke above,
 * each sorting just in front of its own tree and behind anything nearer than the tree (flames render in fs_gpusprite.sc).
 */
bool Tree_Flames(AnimClass const & anim, TerrainClass const & tree, float size, float now)
{
	unsigned const serial = GpuPost_Fx_Serial();
	if (serial != _TreeFlameSerial) {
		_TreeFlameSerial = serial;
		_TreeFlameCount = 0;
	}
	Flame_Counters();
	TreeFireState * found = Tree_Burn_State(tree);
	if (found == nullptr) {
		return false;
	}
	TreeFireState & state = *found;
	ShapeSet const * shapes = state.Shape;
	TreeBurn::Shape const & burn = state.Burn;
	if (burn.Reach <= 0.0f || _TreeFlameCount + 2 * LFL::TREE_EMBERS > LFL::MAX_TREE_FLAMES) {
		return false;
	}
	float ox = 0.0f, oy = 0.0f;
	if (shapes != nullptr) {
		int const frame = std::clamp(state.ShapeFrame, 0, std::max(0, shapes->Get_Count() / 2 - 1));
		Rect const r = shapes->Get_Rect(frame);
		Tree_Frame_Origin(tree, *shapes, r, ox, oy);
	} else {
		int cw = 0, ch = 0;
		Rect r;
		if (!Tree_Meta_Bounds(tree, cw, ch, r)) {
			return false;
		}
		float fx = 0.0f, fy = 0.0f;
		Project(tree.Render_Coord(), fx, fy);
		Cell const cell = tree.Get_Cell();
		int const lift = Map.In_Radar(cell) ? TreeLift_Pixels(Map[cell]) : 0;
		ox = fx - static_cast<float>(cw / 2) + static_cast<float>(r.X);
		oy = fy + static_cast<float>(tree.Class->Draw_Fudge() - lift) - static_cast<float>(ch / 2) + static_cast<float>(r.Y);
	}
	float const age = Tree_Fire_Age(state);
	float const fade = Tree_Fire_Fade(anim);
	state.Fade = fade;
	state.OutFrame = -1;
	float const wet = Rain_Flame_Scale();
	float const tall = std::max(burn.Bottom - burn.Top, 1.0f);
	/*
	 * Embers and smoke follow the tree's upright depth plane (matching both 3D tree meshes and 2D upright trees) so
	 * neither their lower halves nor downwind-drifting embers poke in front of foreground buildings.
	 */
	float px, py;
	Project(tree.Render_Coord(), px, py);
	Cell const cell = tree.Get_Cell();
	int const lift = Map.In_Radar(cell) ? TreeLift_Pixels(Map[cell]) : 0;
	float const foot_y = py - static_cast<float>(lift);
	float const tree_z_off = static_cast<float>(-TacticalMap->Z_Lepton_To_Pixel(tree.Height) + TreeLift::Depth(lift) - 1);
	auto const z_at = [&](float cy, float margin) {
		return TreeBurn::Upright_Cfx_Offset(foot_y, tree_z_off, cy, margin);
	};
	float const heat = TreeBurn::Heat(burn.Reach, age, fade) * wet;
	float const share = TreeBurn::Burning_Share(burn.Reach, age, fade) * wet;
	float const top_row = oy + burn.Top;
	float const mid_x = ox + 0.5f * (burn.Left + burn.Right);
	float const width = burn.Right - burn.Left;
	// Drive burning 3D tree flames directly in ShaderFX so TreeMesh requires no GpuSprite_Set_Flames_Only 2D sprite pass.
	TreeMesh::Model mesh_model;
	if (tree.Class != nullptr && !tree.Class->Has_Traffic_Signal() && TreeMesh::Find(*tree.Class, 0, mesh_model) && share > 0.05f) {
		float const k = std::min(1.0f, Dev_Look(DEVLOOK_FLAMES));
		int const tongues = std::clamp(2 + static_cast<int>(std::ceil(4.0f * share)), 2, 6);
		unsigned const id = static_cast<unsigned>(tree.ID);
		for (int t = 0; t < tongues && _TreeFlameCount < LFL::MAX_TREE_FLAMES; ++t) {
			float const ph = now * (1.8f + 0.7f * ShaderFX::Hash(id, 40u + static_cast<unsigned>(t))) + ShaderFX::Hash(id, 50u + static_cast<unsigned>(t));
			float const pulse = 0.72f + 0.28f * std::sin(ph * 6.2831853f);
			float const fx = mid_x + (ShaderFX::Hash(id, 30u + static_cast<unsigned>(t)) - 0.5f) * width * 0.75f;
			float const fy = top_row + tall * (0.18f + 0.55f * ShaderFX::Hash(id, 35u + static_cast<unsigned>(t)));
			float const rx = std::max(5.0f, width * (0.18f + 0.14f * ShaderFX::Hash(id, 45u + static_cast<unsigned>(t)))) * (0.55f + 0.45f * share) * pulse;
			float const ry = std::max(8.0f, tall * (0.22f + 0.14f * ShaderFX::Hash(id, 48u + static_cast<unsigned>(t)))) * (0.55f + 0.45f * share) * pulse;
			float const fz = z_at(fy, LFL::TREE_DEPTH_MARGIN * 1.1f);
			GpuCfxShape fl;
			fl.List = GPU_CFX_LIGHT;
			fl.Blend = GPU_CFX_SCREEN;
			fl.Kind = GPU_CFX_GLOW;
			fl.Upright = true;
			fl.R = 1.0f;
			fl.G = 0.52f + 0.22f * pulse;
			fl.B = 0.12f;
			fl.A = std::min(1.0f, 0.72f * k * share * pulse);
			GpuCfx_Box(fl, fx, fy, rx, ry, fz);
			++_TreeFlameCount;
		}
	}
	// Embers: each slot restarts when its life ends, lofted off the burning crown, then floating downwind as it cools.
	int const embers = std::min(LFL::TREE_EMBERS, static_cast<int>(std::ceil(static_cast<float>(LFL::TREE_EMBERS) * share)));
	if (embers > 0) {
		float east = 1.0f;
		float north = 0.0f;
		IonStormClass::Render_Wind(east, north);
		unsigned const id = static_cast<unsigned>(tree.ID);
		for (int k = 0; k < embers; k++) {
			float const life = LFL::TREE_EMBER_LIFE_S * (0.75f + 0.5f * ShaderFX::Hash(id, 60u + static_cast<unsigned>(k)));
			float const ph = now / life + ShaderFX::Hash(id, 70u + static_cast<unsigned>(k));
			float const slot = std::floor(ph);
			unsigned const seed = id * 131u + static_cast<unsigned>(slot) * 17u + static_cast<unsigned>(k);
			TreeBurn::Ember const em = TreeBurn::Ember_At(ph - slot, ShaderFX::Hash(seed, 3u), ShaderFX::Hash(seed, 5u), east);
			float const sx = mid_x + (ShaderFX::Hash(seed, 1u) - 0.5f) * width * 0.8f;
			float const sy = top_row + tall * (0.10f + 0.35f * ShaderFX::Hash(seed, 2u));
			float const ex = sx + em.Dx;
			float const ey = sy + em.Dy;
			_TreeFlameCount += 2;
			GpuCfxShape e;
			e.List = GPU_CFX_LIGHT;
			// Its body is laid over what is behind it, so it shows on bright ground by day as well (a screen blend fades out there).
			e.Blend = GPU_CFX_ALPHA;
			e.Kind = GPU_CFX_MOTE;
			e.Upright = true;
			e.Seed = ShaderFX::Hash(seed, 4u);
			e.Time = now;
			// Amber cooling to a dull red; a slow, deep breathing glow rather than a twinkle.
			e.R = 1.0f - 0.25f * em.Cool;
			e.G = 0.52f - 0.34f * em.Cool;
			e.B = 0.12f - 0.09f * em.Cool;
			e.A = LFL::TREE_EMBER_A * em.Glow;
			e.P[0] = LFL::TREE_EMBER_BREATH;
			e.P[1] = LFL::TREE_EMBER_BREATH_RATE;
			e.P[2] = 1.0f;
			float const rad = LFL::TREE_EMBER_PX * em.Size;
			float const ez = z_at(ey + 0.5f, LFL::TREE_DEPTH_MARGIN * TreeBurn::Taper_X(ex - px));
			GpuCfx_Box(e, ex + 0.5f, ey + 0.5f, rad, rad, ez);
			// A soft warm halo round it, which reads as glow in the dark.
			GpuCfxShape g = e;
			g.Blend = GPU_CFX_SCREEN;
			g.Kind = GPU_CFX_GLOW;
			g.A = LFL::TREE_EMBER_HALO_A * em.Glow;
			g.P[0] = 0.0f;
			g.P[1] = 0.5f;
			g.P[2] = 0.0f;
			float const halo = rad * LFL::TREE_EMBER_HALO;
			GpuCfx_Box(g, ex + 0.5f, ey + 0.5f, halo, halo, ez);
		}
	}
	if (heat > 0.22f && _FlameSmoke < LFL::MAX_SMOKE) {
		_FlameSmoke++;
		float east = 1.0f;
		float north = 0.0f;
		IonStormClass::Render_Wind(east, north);
		float const k = std::min(1.0f, Dev_Look(DEVLOOK_FLAMES));
		float const half = std::max(5.0f, LFL::TREE_SMOKE_SHARE * width);
		unsigned const id = static_cast<unsigned>(anim.ID);
		for (int j = 0; j < 3; j++) {
			float const phase = now / (LFL::SMOKE_CYCLE_S * 1.15f) + static_cast<float>(j) / 3.0f + ShaderFX::Hash(id, 71u);
			float const u = phase - std::floor(phase);
			float const rise = (30.0f + half * 1.3f) * u;
			float const rad = 0.48f * half + (3.5f + 0.65f * half) * u;
			GpuCfxShape s;
			s.List = GPU_CFX_WORLD;
			s.Blend = GPU_CFX_ALPHA;
			s.Kind = GPU_CFX_PUFF;
			s.Upright = true;
			s.Seed = ShaderFX::Hash(id, 72u + static_cast<unsigned>(j));
			s.Age = u;
			s.Time = now;
			s.R = 0.19f;
			s.G = 0.18f;
			s.B = 0.17f;
			s.A = 0.30f * k * (0.45f + 0.55f * heat) * (1.0f - u) * std::min(1.0f, u / 0.16f);
			s.P[0] = rad;
			s.P[2] = 0.75f;
			s.P[3] = 0.72f * (1.0f - u);
			float const sx = mid_x + east * 11.0f * u + (ShaderFX::Hash(id, 75u + static_cast<unsigned>(j)) - 0.5f) * half * 0.45f;
			float const sy = top_row - rise;
			GpuCfx_Box(s, sx + 0.5f, sy + 0.5f, rad, rad * 0.85f, z_at(sy + 0.5f, 0.0f));
		}
	}
	if (heat > 0.30f) {
		Shimmer(tree.Center_Coord(), 0.55f * tall + static_cast<float>(lift), std::max(10.0f, 0.45f * width), std::max(12.0f, 0.45f * tall),
			ShaderFxLook::Heat::BURN_PX * 0.85f * heat, static_cast<unsigned>(tree.ID) + 901u, 4.0f);
	}
	return true;
}


// The Devil's Tongue's two nozzles, from the model (SUBTANK.VXL: a tube along each side ends beside the drum at its front).
// Presentation only: the one weapon, its stream and its damage are the simulation's. Leptons, in the unit's frame:
// forward, to each side, up.
static bool Is_Nozzle_Tank(UnitClass const & unit)
{
	if (unit.Class == nullptr) {
		return false;
	}
	char const * const name = unit.Class->Name();
	if (_stricmp(name, LFL::NOZZLE_TYPE) == 0) {
		return true;
	}
	if (_stricmp(name, "TDFTNK") == 0 || _stricmp(name, "FTNK") == 0) {
		Coord dummy[2];
		return Vehicle3D::Nozzles(unit, dummy);
	}
	return false;
}


// Bench only ([Benchmark] NozzleTune): replaces the nozzle place, for measuring against the drawn model without a rebuild.
static float _NozzleForward = LFL::NOZZLE_FORWARD, _NozzleSide = LFL::NOZZLE_SIDE, _NozzleUp = LFL::NOZZLE_UP;


// The world points of the two side nozzles of a Devil's Tongue: from the unit's own place along the way its gun points (its muzzle), to each side and up. False for any other unit.
static bool Nozzle_Points_Of(UnitClass const & unit, Coord (&out)[2])
{
	if (!unit.IsActive || !Is_Nozzle_Tank(unit)) {
		return false;
	}
	if (Vehicle3D::Nozzles(unit, out)) {
		return true;		// Drawn as a 3D model: its own two mouths.
	}
	Coord const base = unit.Render_Coord();
	Coord const muzzle = unit.Fire_Coord(0);
	float const mx = static_cast<float>(muzzle.X - base.X);
	float const my = static_cast<float>(muzzle.Y - base.Y);
	float const len = std::sqrt(mx * mx + my * my);
	if (len < 1.0f) {
		return false;
	}
	float const fx = mx / len;
	float const fy = my / len;
	for (int side = 0; side < 2; side++) {
		float const lateral = (side == 0 ? -1.0f : 1.0f) * _NozzleSide;
		out[side] = base;
		out[side].X += static_cast<int>(std::lround(fx * _NozzleForward - fy * lateral));
		out[side].Y += static_cast<int>(std::lround(fy * _NozzleForward + fx * lateral));
		out[side].Z += static_cast<int>(std::lround(_NozzleUp));
	}
	return true;
}


// Where a fuel particle's flame is drawn: from the nozzle on each side (2) or from the stream's own start (1). The offsets
// are screen pixels from the stream's own start; they ease away as the particle ages, so the two flames close on the one
// stream the simulation throws and each leaves its nozzle.
static int Flame_Origins(ParticleClass const & particle, float age, float (&dx)[2], float (&dy)[2])
{
	ParticleSystemClass const * system = particle.System;
	AbstractClass const * source = (system != nullptr) ? system->Source_Object() : nullptr;
	if (source == nullptr || source->RTTI != RTTI_UNIT) {
		return 1;
	}
	UnitClass const & unit = *static_cast<UnitClass const *>(source);
	Coord nozzle[2];
	if (!Nozzle_Points_Of(unit, nozzle)) {
		return 1;
	}
	float mxp, myp;
	Project(unit.Fire_Coord(0), mxp, myp);
	float const settle = 1.0f - std::clamp(age / LFL::NOZZLE_EASE, 0.0f, 1.0f);
	for (int side = 0; side < 2; side++) {
		float nx, ny;
		Project(nozzle[side], nx, ny);
		dx[side] = (nx - mxp) * settle;
		dy[side] = (ny - myp) * settle;
	}
	return 2;
}


// Smoothly normalized progress 0..1 along a Fire_Behavior particle's path (falls back to StateAI).
static float Stream_Progress(ParticleClass const & particle, int span)
{
	if (particle.Class != nullptr && particle.Class->IsNormalized && particle.FireTarget != COORD_NONE) {
		Coord const total = particle.FireTarget - particle.FireOrigin;
		float const total_len = std::sqrt(static_cast<float>(total.X) * static_cast<float>(total.X)
			+ static_cast<float>(total.Y) * static_cast<float>(total.Y)
			+ static_cast<float>(total.Z) * static_cast<float>(total.Z));
		if (total_len > 16.0f) {
			Coord const cur = particle.PositionCoord - particle.FireOrigin;
			float const cur_len = std::sqrt(static_cast<float>(cur.X) * static_cast<float>(cur.X)
				+ static_cast<float>(cur.Y) * static_cast<float>(cur.Y)
				+ static_cast<float>(cur.Z) * static_cast<float>(cur.Z));
			int const dmg_span = std::max(1, static_cast<int>(particle.Class->FinalDamageState) - static_cast<int>(particle.Class->StartStateAI));
			float const end_ratio = static_cast<float>(span) / static_cast<float>(dmg_span);
			return std::clamp(cur_len / (total_len * end_ratio), 0.0f, 1.0f);
		}
	}
	return std::clamp(static_cast<float>(particle.StateAI - particle.Class->StartStateAI) / static_cast<float>(span), 0.0f, 1.0f);
}


// Finds the immediately trailing (younger, closer to muzzle) particle in the same Fire_AI stream,
// or the muzzle / short synthetic tail if this particle is the youngest alive.
static bool Stream_Prev_Point(ParticleClass const & particle, int span, float cur_age,
	Coord & prev_coord, float & prev_age, bool & has_unit_muzzle)
{
	ParticleSystemClass const * sys = particle.System;
	has_unit_muzzle = false;
	if (sys == nullptr || particle.Class == nullptr) {
		return false;
	}
	ParticleClass const * best = nullptr;
	DynamicVectorClass<ParticleClass *> const & list = sys->Particles();
	for (int i = 0; i < list.Count(); ++i) {
		ParticleClass const * q = list[i];
		if (q == nullptr || q == &particle || !q->IsActive || q->IsInLimbo || q->IsToDie || q->Class != particle.Class) {
			continue;
		}
		// Spawned later => higher remaining speed (Deacc reduces Speed uniformly each frame).
		if (q->Speed > particle.Speed + 1.0e-4f) {
			if (best == nullptr || q->Speed < best->Speed - 1.0e-4f
				|| (std::fabs(q->Speed - best->Speed) <= 1.0e-4f && q->ID > best->ID)) {
				best = q;
			}
		} else if (particle.Class->Deacc <= 0.0f && q->StateAI < particle.StateAI) {
			if (best == nullptr || q->StateAI > best->StateAI) {
				best = q;
			}
		}
	}
	if (best != nullptr) {
		Coord const d = particle.PositionCoord - best->PositionCoord;
		float const dist = std::sqrt(static_cast<float>(d.X) * static_cast<float>(d.X)
			+ static_cast<float>(d.Y) * static_cast<float>(d.Y)
			+ static_cast<float>(d.Z) * static_cast<float>(d.Z));
		if (dist <= 450.0f) {
			prev_coord = best->PositionCoord;
			prev_age = Stream_Progress(*best, span);
			has_unit_muzzle = true;
			return true;
		}
	}
	AbstractClass const * source = sys->Source_Object();
	if (!sys->IsMarkedForDeletion && source != nullptr && source->Is_Techno() && static_cast<TechnoClass const *>(source)->IsActive) {
		Coord const muzzle = static_cast<TechnoClass const *>(source)->Fire_Coord(0);
		Coord const d = particle.PositionCoord - muzzle;
		float const dist = std::sqrt(static_cast<float>(d.X) * static_cast<float>(d.X)
			+ static_cast<float>(d.Y) * static_cast<float>(d.Y)
			+ static_cast<float>(d.Z) * static_cast<float>(d.Z));
		if (dist <= 450.0f) {
			prev_coord = muzzle;
			prev_age = 0.0f;
			has_unit_muzzle = true;
			return true;
		}
	}
	if (particle.MovementDirection.Length() > 0.1f && cur_age > 0.01f) {
		float const back = std::clamp(particle.Speed * 3.5f, 32.0f, 120.0f);
		prev_coord = particle.PositionCoord - Coord(
			static_cast<int>(std::lround(particle.MovementDirection.X * back)),
			static_cast<int>(std::lround(particle.MovementDirection.Y * back)),
			static_cast<int>(std::lround(particle.MovementDirection.Z * back)));
		prev_age = std::max(0.0f, cur_age - 0.16f);
		return true;
	}
	return false;
}


// Offsets on screen from Fire_Coord(0) for two side nozzles at a given stream age (SUBTANK) or a single origin.
static int Stream_Offsets_At_Age(ParticleClass const & particle, float age, float (&dx)[2], float (&dy)[2])
{
	return Flame_Origins(particle, age, dx, dy);
}


// A burning-fuel stream segment of a fire warhead (e.g. Devil's Tongue); true: its sprite is left out.
bool Flame_Particle(ParticleClass const & particle)
{
	if (particle.Class->Warhead == nullptr || !particle.Class->Warhead->IsFire || Dev_Look(DEVLOOK_FLAMES) <= 0.0f) {
		return false;
	}
	Flame_Counters();
	if (_BallCount >= LFL::MAX_BALLS) {
		return false;
	}
	Coord const at = particle.PositionCoord;
	if (!Visible(at)) {
		return true;
	}
	int const span = std::max(1, static_cast<int>(particle.Class->EndStateAI) - static_cast<int>(particle.Class->StartStateAI));
	float const age = Stream_Progress(particle, span);
	float x1, y1;
	Project(at, x1, y1);
	float odx1[2] = {}, ody1[2] = {};
	int const origins = Stream_Offsets_At_Age(particle, age, odx1, ody1);
	float const share = (origins > 1) ? LFL::NOZZLE_SHARE : 1.0f;

	Coord prev_at;
	float prev_age = 0.0f;
	bool has_muzzle = false;
	if (!Stream_Prev_Point(particle, span, age, prev_at, prev_age, has_muzzle)) {
		float const rad = 10.0f + 12.0f * age;
		int const c1 = Structure_Cover(at, nullptr, rad + 8.0f);
		float const zb = Depth(at, BuildingCover::Effective_Bias(30.0f, c1, rad));
		for (int o = 0; o < origins && _BallCount < LFL::MAX_BALLS; o++) {
			_BallCount++;
			GpuCfxShape s;
			s.List = GPU_CFX_LIGHT;
			s.Blend = GPU_CFX_ALPHA;
			s.Kind = GPU_CFX_FLAME;
			s.Seed = ShaderFX::Hash(static_cast<unsigned>(particle.ID), 17u + static_cast<unsigned>(o));
			s.Age = age;
			s.Time = Clock();
			s.A = LFL::A * share * (1.0f - 0.6f * std::clamp((age - 0.55f) / 0.45f, 0.0f, 1.0f));
			s.P[0] = rad;
			s.P[2] = 1.0f;
			s.P[3] = 1.0f - 0.5f * age;
			s.P[4] = Flame_Flicker();
			if (c1 > 0) {
				Covered_Box(s, at, y1, x1 + odx1[o] + 0.5f, y1 + ody1[o] + 0.5f, rad, rad, zb);
			} else {
				GpuCfx_Box(s, x1 + odx1[o] + 0.5f, y1 + ody1[o] + 0.5f, rad, rad, zb);
			}
		}
		return true;
	}
	float x0, y0;
	Project(prev_at, x0, y0);
	float odx0[2] = {}, ody0[2] = {};
	if (origins > 1 && has_muzzle) {
		Stream_Offsets_At_Age(particle, prev_age, odx0, ody0);
	} else if (origins > 1) {
		odx0[0] = odx1[0]; ody0[0] = ody1[0];
		odx0[1] = odx1[1]; ody0[1] = ody1[1];
	}
	// If the newest particle just spawned on the muzzle, step ahead slightly so tick 0 still emits an ignition core.
	float fwd_dx = 0.0f, fwd_dy = 0.0f;
	if (std::hypot(x1 - x0, y1 - y0) < 2.5f && particle.MovementDirection.Length() > 0.1f) {
		Coord const tip = at + Coord(
			static_cast<int>(std::lround(particle.MovementDirection.X * 48.0f)),
			static_cast<int>(std::lround(particle.MovementDirection.Y * 48.0f)),
			static_cast<int>(std::lround(particle.MovementDirection.Z * 48.0f)));
		float tx, ty;
		Project(tip, tx, ty);
		fwd_dx = tx - x1;
		fwd_dy = ty - y1;
	}

	float const w_scale = (origins > 1) ? 0.85f : 1.0f;
	float const hw0 = (5.8f + 20.0f * std::pow(prev_age, 0.72f)) * w_scale;
	float const hw1 = (5.8f + 20.0f * std::pow(age, 0.72f)) * w_scale;
	float const across = std::max(hw0, hw1) * 1.15f;
	float const pad = std::clamp(0.45f * std::max(hw0, hw1), 3.0f, 10.0f);
	int const c0 = Structure_Cover(prev_at, nullptr, hw0 + 10.0f);
	int const c1 = Structure_Cover(at, nullptr, hw1 + 10.0f);
	float z0 = Depth(prev_at, BuildingCover::Effective_Bias(30.0f, c0, across));
	float z1 = Depth(at, BuildingCover::Effective_Bias(30.0f, c1, across));
	BuildingCover::Line_Segment_Depths(y0, y1, c0, c1, z0, z1);
	unsigned const stream_id = (particle.System != nullptr) ? static_cast<unsigned>(particle.System->ID) : static_cast<unsigned>(particle.ID);
	float const fl = Flame_Flicker();

	for (int o = 0; o < origins && _BallCount < LFL::MAX_BALLS; o++) {
		_BallCount++;
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_FLAME;
		s.Seed = ShaderFX::Hash(stream_id, 17u + static_cast<unsigned>(o));
		s.Age = prev_age;
		s.Time = Clock();
		s.A = LFL::A * share * (1.0f - 0.55f * std::clamp((age - 0.62f) / 0.38f, 0.0f, 1.0f));
		s.P[1] = hw0;
		s.P[2] = 2.0f + 0.5f * fl;
		s.P[3] = hw1;
		s.P[4] = age;
		GpuCfx_Line(s, x0 + odx0[o] + 0.5f, y0 + ody0[o] + 0.5f,
			x1 + odx1[o] + fwd_dx + 0.5f, y1 + ody1[o] + fwd_dy + 0.5f, across, pad, z0, z1);
	}
	return true;
}


// A pressurized chemical liquid stream segment (e.g. WEEDGUY ChemSpray); true: its sprite is left out.
bool Chem_Stream_Particle(ParticleClass const & particle)
{
	if (Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return false;
	}
	Flame_Counters();
	if (_BallCount >= LFL::MAX_BALLS) {
		return false;
	}
	Coord const at = particle.PositionCoord;
	if (!Visible(at)) {
		return true;
	}
	int const span = std::max(1, static_cast<int>(particle.Class->EndStateAI) - static_cast<int>(particle.Class->StartStateAI));
	float const age = Stream_Progress(particle, span);
	float x1, y1;
	Project(at, x1, y1);
	Coord prev_at;
	float prev_age = 0.0f;
	bool has_muzzle = false;
	if (!Stream_Prev_Point(particle, span, age, prev_at, prev_age, has_muzzle)) {
		_BallCount++;
		float const rad = 3.0f + 2.5f * age;
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_SPRAY;
		s.Seed = ShaderFX::Hash(static_cast<unsigned>(particle.ID), 43u);
		s.Age = age;
		s.Time = Clock();
		s.R = 0.25f;
		s.G = 0.95f;
		s.B = 0.25f;
		s.A = 0.85f * (1.0f - 0.55f * age);
		s.P[2] = 0.7f;
		GpuCfx_Box(s, x1 + 0.5f, y1 + 0.5f, rad, rad * 0.75f, Depth(at, 30.0f));
		return true;
	}
	float x0, y0;
	Project(prev_at, x0, y0);
	float fwd_dx = 0.0f, fwd_dy = 0.0f;
	if (std::hypot(x1 - x0, y1 - y0) < 2.5f && particle.MovementDirection.Length() > 0.1f) {
		Coord const tip = at + Coord(
			static_cast<int>(std::lround(particle.MovementDirection.X * 42.0f)),
			static_cast<int>(std::lround(particle.MovementDirection.Y * 42.0f)),
			static_cast<int>(std::lround(particle.MovementDirection.Z * 42.0f)));
		float tx, ty;
		Project(tip, tx, ty);
		fwd_dx = tx - x1;
		fwd_dy = ty - y1;
	}
	// A soldier drawn as a model sprays from the nozzle in his hands.
	AbstractClass const * const source = (particle.System != nullptr) ? particle.System->Source_Object() : nullptr;
	float nozzle[2];
	if (source != nullptr && source->RTTI == RTTI_INFANTRY && Infantry3D::Spray_Offset(*static_cast<InfantryClass const *>(source), nozzle)) {
		x0 += nozzle[0] * SprayNozzle::Share(prev_age);
		y0 += nozzle[1] * SprayNozzle::Share(prev_age);
		x1 += nozzle[0] * SprayNozzle::Share(age);
		y1 += nozzle[1] * SprayNozzle::Share(age);
	}
	// A narrow liquid jet, not a flame tongue: about a third of the old width (the flame stream reaches ~26 px half width).
	float const hw0 = 1.6f + 3.4f * std::pow(prev_age, 1.1f);
	float const hw1 = 1.6f + 3.4f * std::pow(age, 1.1f);
	float const across = std::max(hw0, hw1) * 1.15f;
	float const pad = std::clamp(0.45f * std::max(hw0, hw1), 2.5f, 8.0f);
	unsigned const stream_id = (particle.System != nullptr) ? static_cast<unsigned>(particle.System->ID) : static_cast<unsigned>(particle.ID);

	_BallCount++;
	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_CHEM_SPRAY;
	s.Seed = ShaderFX::Hash(stream_id, 43u);
	s.Age = prev_age;
	s.Time = Clock();
	s.A = 0.92f * (1.0f - 0.50f * std::clamp((age - 0.65f) / 0.35f, 0.0f, 1.0f));
	s.P[1] = hw0;
	s.P[3] = hw1;
	s.P[4] = age;
	GpuCfx_Line(s, x0 + 0.5f, y0 + 0.5f, x1 + fwd_dx + 0.5f, y1 + fwd_dy + 0.5f, across, pad, Depth(prev_at, 30.0f), Depth(at, 30.0f));
	return true;
}


/*
 * ---- Firestorm generator (R10) ------------------------------------------------------------
 * Read from the generator's active animation (it is drawn only while the generator is powered and seen): energy crawls
 * along both coils toward the green lights at their tips, and while its house's Firestorm wall is up the coils burn
 * brighter, the tips swell and a soft glow and a light settle over the generator. The wall level is followed over
 * RAMP_S so the glow rises and falls rather than switching.
 */
namespace LGN = ShaderFxLook::Generator;

struct GeneratorGlow
{
	float Level = 0.0f;
	float Clock = -1.0f;
};

struct GeneratorSpot
{
	Coord At;
	float X = 0.0f, Y = 0.0f;		// Centre of the animation's canvas, view pixels.
	float Wall = 0.0f;				// 0 .. 1, the Firestorm wall coming up.
	unsigned Seed = 0;
};

std::unordered_map<int, GeneratorGlow> _Generators;
std::vector<GeneratorSpot> _GenSpots;
unsigned _GenSerial = 0;

void Gather_Generators(void)
{
	unsigned const serial = GpuPost_Fx_Serial();
	if (serial == _GenSerial) {
		return;
	}
	_GenSerial = serial;
	_GenSpots.clear();
	if (Rule == nullptr || Rule->GDIFirestormGenerator == nullptr) {
		return;
	}
	float const now = Clock();
	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass const * a = Anims[i];
		if (a == nullptr || !a->IsActive || !a->IsBuildingAnim || a->Class == nullptr || a->Building_Owner() == nullptr || a->Is_Invisible()) {
			continue;
		}
		BuildingClass const * b = a->Building_Owner();
		if (b->Class != Rule->GDIFirestormGenerator || b->IsInLimbo || b->Strength <= 0 || b->Lights_Dark() || b->Visual_Character() == VISUAL_HIDDEN || Building3D::Stands_In(*b)) {
			continue;
		}
		bool dup = false;
		for (GeneratorSpot const & g : _GenSpots) {
			dup = dup || g.Seed == static_cast<unsigned>(b->ID);
		}
		Coord const at = a->Render_Coord();
		if (dup || !Visible(at)) {
			continue;
		}
		GeneratorGlow & gg = _Generators[b->ID];
		float const target = (b->House != nullptr && b->House->FirestormDefenseActivated) ? 1.0f : 0.0f;
		float const dt = (gg.Clock >= 0.0f && now >= gg.Clock) ? std::min(now - gg.Clock, 1.0f) : 0.0f;
		gg.Level = (gg.Clock < 0.0f) ? target : gg.Level + (target - gg.Level) * (1.0f - std::exp(-dt / LGN::RAMP_S));
		gg.Clock = now;
		GeneratorSpot g;
		g.At = at;
		Project(at, g.X, g.Y);
		g.Y += static_cast<float>(a->Class->YDrawOffset);
		g.Wall = gg.Level;
		g.Seed = static_cast<unsigned>(b->ID);
		_GenSpots.push_back(g);
	}
	if (_Generators.size() > 64) {
		for (auto it = _Generators.begin(); it != _Generators.end();) {
			it = (now - it->second.Clock > 10.0f || now < it->second.Clock) ? _Generators.erase(it) : std::next(it);
		}
	}
}


void Draw_Generators(float now)
{
	Gather_Generators();
	float const k = Dev_Look(DEVLOOK_STRUCTURE_FX);
	if (k <= 0.0f) {
		return;
	}
	for (GeneratorSpot const & g : _GenSpots) {
		float const w = g.Wall;
		float const z = Depth(g.At, 14.0f);
		float const tips[2][2] = { { LGN::TIP_L_X, LGN::TIP_L_Y }, { LGN::TIP_R_X, LGN::TIP_R_Y } };
		for (int c = 0; c < 2; c++) {
			float const tx = g.X + tips[c][0] + 0.5f;
			float const ty = g.Y + tips[c][1] + 0.5f;
			// Energy crawling up the coil: the sonic band's travelling fronts, running from the base toward the tip.
			GpuCfxShape s;
			s.List = GPU_CFX_LIGHT;
			s.Blend = GPU_CFX_SCREEN;
			s.Kind = GPU_CFX_SONIC;
			s.Seed = ShaderFX::Hash(g.Seed, 30u + static_cast<unsigned>(c));
			s.Time = now;
			s.R = LGN::R;
			s.G = LGN::G;
			s.B = LGN::B;
			s.A = std::min(1.0f, (LGN::COIL_A_IDLE + (LGN::COIL_A_ACTIVE - LGN::COIL_A_IDLE) * w) * k);
			s.P[1] = 1.6f + 0.8f * w;
			s.P[2] = 5.0f;
			s.P[3] = 9.0f + 10.0f * w;
			s.Upright = true;	// The coils, their tips and the halo stand up on the generator, not on the ground south of it.
			GpuCfx_Line(s, tx + LGN::COIL_DX * LGN::COIL_PX, ty + LGN::COIL_DY * LGN::COIL_PX, tx, ty, 3.0f, 1.0f, z, z);
			float const pulse = 0.85f + 0.15f * std::sin(now * (2.2f + 2.0f * w) + 2.1f * static_cast<float>(c) + 6.283f * s.Seed);
			GpuCfxShape t;
			t.List = GPU_CFX_LIGHT;
			t.Blend = GPU_CFX_SCREEN;
			t.Kind = GPU_CFX_GLOW;
			t.Time = now;
			t.R = LGN::R;
			t.G = LGN::G;
			t.B = LGN::B;
			t.A = std::min(1.0f, (LGN::TIP_A_IDLE + (LGN::TIP_A_ACTIVE - LGN::TIP_A_IDLE) * w) * pulse * k);
			t.P[1] = 1.6f;
			t.Upright = true;
			float const tr = LGN::TIP_PX_IDLE + (LGN::TIP_PX_ACTIVE - LGN::TIP_PX_IDLE) * w;
			GpuCfx_Box(t, tx, ty, tr, tr, z);
		}
		if (w > 0.01f) {
			GpuCfxShape h;
			h.List = GPU_CFX_LIGHT;
			h.Blend = GPU_CFX_SCREEN;
			h.Kind = GPU_CFX_GLOW;
			h.Time = now;
			h.R = LGN::R;
			h.G = LGN::G;
			h.B = LGN::B;
			h.A = std::min(1.0f, LGN::HALO_A_ACTIVE * w * k);
			h.P[1] = 1.0f;
			h.Upright = true;
			GpuCfx_Box(h, g.X + LGN::HALO_X + 0.5f, g.Y + LGN::HALO_Y + 0.5f, LGN::HALO_PX, LGN::HALO_PX * 0.75f, z);
		}
	}
}


// While the wall is up, a cool light over each generator for the light pass.
void Generator_Lights(void)
{
	Gather_Generators();
	float const k = Dev_Look(DEVLOOK_STRUCTURE_FX);
	for (GeneratorSpot const & g : _GenSpots) {
		float const s = LGN::LIGHT_ACTIVE * g.Wall * k;
		if (s > 0.01f) {
			Coord p = g.At;
			p.Z += 120;
			Meteor_Light(p, LGN::LIGHT_REACH, s * LGN::R, s * LGN::G, s * LGN::B);
		}
	}
}


void Draw_Debris(float now, float alpha)
{
	int drawn = 0;
	int index = _ThrowHead;
	for (int n = 0; n < LX::DEBRIS_EVENTS && drawn < LX::MAX_DEBRIS; n++) {
		index = (index + LX::DEBRIS_EVENTS - 1) % LX::DEBRIS_EVENTS;
		DebrisThrow & d = _Throws[index];
		if (!d.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - d.Frame) + alpha;
		if (age > LX::DEBRIS_LIFE * 1.3f) {
			d.Used = false;
			continue;
		}
		if (age < 0.0f || !Visible(d.At)) {
			continue;
		}
		drawn++;
		HitEvent h{};
		h.At = d.At;
		h.Ground = d.Ground;
		h.Frame = d.Frame;
		h.Seed = d.Seed;
		h.Kind = HIT_METAL;
		h.Used = true;
		Spark_Fan(h, d.Count, d.Speed, LX::DEBRIS_UP * (d.BlueTib ? 1.25f : 1.0f), LX::DEBRIS_LIFE * (d.BlueTib ? 1.20f : 1.0f), age,
			d.BlueTib ? 0.34f : 1.0f, d.BlueTib ? 0.86f : 0.62f, d.BlueTib ? 1.0f : 0.22f,
			LX::DEBRIS_A * Flash_Scale(), now, LX::DEBRIS_TAIL * (d.BlueTib ? 1.35f : 1.0f), LX::DEBRIS_HALF_PX * (d.BlueTib ? 1.25f : 1.0f));
	}
}


// A destroyed vehicle or structure (Object_Hit): sizes its fireball and throws debris.
void Fire_Kill(ShaderFX::HitInfo const & hit)
{
	bool const building = (hit.Rtti == static_cast<int>(RTTI_BUILDING));
	float const mult = building ? std::min(LX::MULT_BUILDING_MAX, LX::MULT_KILL_BUILDING + LX::MULT_BUILDING_CELL * static_cast<float>(hit.Cells - 1)) : LX::MULT_KILL_VEHICLE;
	Add_Mark(hit.Center, mult, hit.Radius, building ? FIRE_KILL_BUILDING : FIRE_KILL_VEHICLE);
	int const count = building ? std::min(LX::DEBRIS_MAX, LX::DEBRIS_BUILDING + LX::DEBRIS_PER_CELL * (hit.Cells - 1)) : LX::DEBRIS_VEHICLE;
	Add_Throw(hit.Center, building ? 80 : 40, count, LX::DEBRIS_SPEED * (building ? 1.15f : 1.0f));
}

// ---- Drop Pods (descending pods & landing flares) ----------------------------------------
struct PodTrail
{
	FootClass const * Object = nullptr;
	int SeenFrame = 0;
	bool Active = false;
	bool Heavy = false;
	float LastSeenSec = 0.0f;
	int HeightAGL = 0;
	int PrevHeightAGL = 0;
	Coord Head;
	Coord PrevHead;
	Coord Vel;
	unsigned Seed = 0;
	std::vector<TrailKnot> Knots;
};
std::unordered_map<uint64_t, PodTrail> _PodTrails;
int _PodFrame = -1;

struct PodLanding
{
	Coord At;
	int Frame = 0;
	unsigned Seed = 0;
	bool Heavy = false;
	bool Used = false;
};
constexpr int POD_LANDINGS_MAX = 24;
PodLanding _PodLandings[POD_LANDINGS_MAX];
int _PodLandingHead = 0;

uint64_t Pod_Trail_Key(FootClass const & foot)
{
	return (static_cast<uint64_t>(static_cast<uint32_t>(foot.RTTI)) << 32) | static_cast<uint32_t>(foot.ID);
}

bool Is_Descending_Drop_Pod(FootClass const * foot)
{
	if (foot == nullptr || !foot->IsActive || foot->IsInLimbo || foot->HeightAGL <= 0 || foot->Locomotion == nullptr) {
		return false;
	}
	IPersistPtr persist(foot->Locomotion);
	CLSID clsid = {};
	return persist != nullptr && SUCCEEDED(persist->GetClassID(&clsid)) && clsid == CLSID_BallisticLocomotion;
}

void Record_Pod_Sample(FootClass const & foot, float sim_sec)
{
	Coord const pos = foot.PositionCoord;
	uint64_t const key = Pod_Trail_Key(foot);
	auto found = _PodTrails.find(key);
	bool const fresh = (found == _PodTrails.end()) || found->second.Object != &foot || (Frame - found->second.SeenFrame > 8);
	PodTrail & pt = _PodTrails[key];
	if (fresh) {
		pt = PodTrail();
		pt.Object = &foot;
		pt.Heavy = (foot.RTTI == RTTI_UNIT);
		pt.Seed = static_cast<unsigned>(foot.ID) * 2654435761u ^ static_cast<unsigned>(Frame) * 977u;
		pt.PrevHead = pos;
		pt.Head = pos;
		pt.PrevHeightAGL = foot.HeightAGL;
		pt.HeightAGL = foot.HeightAGL;
		pt.Knots.push_back(TrailKnot{ pos, sim_sec });
	} else {
		if (pt.SeenFrame != Frame) {
			pt.PrevHead = pt.Head;
			pt.PrevHeightAGL = pt.HeightAGL;
			Coord const delta = pos - pt.Head;
			if (delta.X != 0 || delta.Y != 0 || delta.Z != 0) {
				pt.Vel = delta;
			}
		}
		pt.Head = pos;
		pt.HeightAGL = foot.HeightAGL;
	}
	pt.SeenFrame = Frame;
	pt.Active = true;
	pt.LastSeenSec = sim_sec;
	Append_Trail_Knot(pt.Knots, pos, sim_sec, 42.0f, 36);
}

void Track_Drop_Pods(void)
{
	if (Frame == _PodFrame) {
		return;
	}
	if (_PodFrame < 0 || Frame < _PodFrame || Frame - _PodFrame > 30) {
		_PodTrails.clear();
	}
	_PodFrame = Frame;
	float const sim_sec = static_cast<float>(Frame) / static_cast<float>(TICKS_PER_SECOND);
	for (int i = 0; i < Infantry.Count(); i++) {
		InfantryClass const * inf = Infantry[i];
		if (Is_Descending_Drop_Pod(inf)) {
			Record_Pod_Sample(*inf, sim_sec);
		}
	}
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass const * unit = Units[i];
		if (Is_Descending_Drop_Pod(unit)) {
			Record_Pod_Sample(*unit, sim_sec);
		}
	}
	for (auto it = _PodTrails.begin(); it != _PodTrails.end(); ) {
		PodTrail & pt = it->second;
		if (pt.SeenFrame != Frame) {
			if (pt.Active) {
				pt.Active = false;
				Append_Trail_Knot(pt.Knots, pt.Head, pt.LastSeenSec, 12.0f, 36);
			}
			if (sim_sec - pt.LastSeenSec > 1.95f) {
				it = _PodTrails.erase(it);
				continue;
			}
		}
		++it;
	}
}

// Organic multi-layer billowing dust-kick plume for drop pod touchdown (no geometric ring).
void Emit_Drop_Dust_Plume(Coord const & g, unsigned seed, float u, float now, bool with_flash, bool with_clods, float scale = 1.0f)
{
	float gx = 0.0f, gy = 0.0f;
	Project(g, gx, gy);
	float const z_ground = Ground_Depth(g, 2.0f);

	if (with_flash && u < 0.55f) {
		float const fu = u / 0.55f;
		float const fenv = (1.0f - fu) * (1.0f - fu);
		Ion_Ground_Shape(g, GPU_CFX_LIGHT, GPU_CFX_GLOW, 1.0f, 0.72f, 0.30f, 0.78f * fenv * Flash_Scale(),
			20.0f * scale * (0.55f + 0.45f * fu), 0.0f, 0.0f, ShaderFX::Hash(seed, 3u), now, 2.0f);
	}

	float sr = 0.0f, sg = 0.0f, sb = 0.0f;
	Soil_Colour(Snow_Ground(g), 1.0f, sr, sg, sb);
	float const ease = 1.0f - (1.0f - u) * (1.0f - u);
	float const rise_env = std::sin(std::clamp(u, 0.0f, 1.0f) * 2.3561945f);
	float const fade_in = std::min(1.0f, u / 0.12f);
	float const fade_out = (1.0f - u) * (1.0f - 0.35f * u);
	float const under_glow = (u < 0.25f) ? ((1.0f - u / 0.25f) * 0.75f * Flash_Scale()) : 0.0f;

	int const billow_count = (scale > 1.2f) ? 18 : 12;
	for (int k = 0; k < billow_count && _Puffs < ShaderFxLook::Gun::MAX_PUFFS; k++) {
		float const h0 = ShaderFX::Hash(seed, 100u + static_cast<unsigned>(k));
		float const h1 = ShaderFX::Hash(seed, 130u + static_cast<unsigned>(k));
		float const h2 = ShaderFX::Hash(seed, 160u + static_cast<unsigned>(k));
		float const h3 = ShaderFX::Hash(seed, 190u + static_cast<unsigned>(k));
		float const ang = (static_cast<float>(k) + 0.15f + 0.70f * h0) * (6.2831853f / static_cast<float>(billow_count));
		float const max_reach = (24.0f + 22.0f * h1) * scale;
		float const dist = 4.0f * scale + max_reach * ease;
		float const loft = (6.0f + 8.0f * h2) * scale * rise_env;
		float const px = gx + std::cos(ang) * dist;
		float const py = gy + std::sin(ang) * dist * 0.5f - loft;
		float const shade = 0.86f + 0.22f * h3;

		GpuCfxShape p;
		p.List = GPU_CFX_WORLD;
		p.Blend = GPU_CFX_ALPHA;
		p.Kind = GPU_CFX_PUFF;
		p.Seed = h1;
		p.Age = u;
		p.Time = now;
		p.R = std::min(1.0f, sr * shade);
		p.G = std::min(1.0f, sg * shade);
		p.B = std::min(1.0f, sb * shade);
		p.A = (0.44f + 0.14f * h3) * fade_in * fade_out;
		p.P[0] = (7.5f + 5.5f * h2) * (0.55f + 0.65f * ease) * (0.55f + 0.45f * scale);
		p.P[2] = 0.68f;
		p.P[3] = under_glow * (0.65f + 0.35f * (1.0f - h1));
		p.Upright = false;
		GpuCfx_Box(p, px + 0.5f, py + 0.5f, p.P[0], p.P[0] * 0.78f, z_ground - 0.5f - 0.25f * static_cast<float>(k & 3));
		_Puffs++;
	}

	if (with_clods && u < 0.68f) {
		float const cu = u / 0.68f;
		float const arc_y = 4.0f * cu * (1.0f - cu);
		int const clods = (scale > 1.2f) ? 9 : 5;
		for (int c = 0; c < clods; c++) {
			float const ch0 = ShaderFX::Hash(seed, 220u + static_cast<unsigned>(c));
			float const ch1 = ShaderFX::Hash(seed, 240u + static_cast<unsigned>(c));
			float const ch2 = ShaderFX::Hash(seed, 260u + static_cast<unsigned>(c));
			float const ang = (static_cast<float>(c) + 0.2f + 0.6f * ch0) * (6.2831853f / static_cast<float>(clods));
			float const reach = (18.0f + 22.0f * ch1) * scale * cu;
			float const peak = (10.0f + 11.0f * ch2) * scale;
			float const cx = gx + std::cos(ang) * reach;
			float const cy = gy + std::sin(ang) * reach * 0.5f - peak * arc_y;

			GpuCfxShape clod;
			clod.List = GPU_CFX_WORLD;
			clod.Blend = GPU_CFX_ALPHA;
			clod.Kind = GPU_CFX_SOIL;
			clod.Seed = ch0;
			clod.Time = now;
			clod.R = std::min(1.0f, sr * 0.85f);
			clod.G = std::min(1.0f, sg * 0.85f);
			clod.B = std::min(1.0f, sb * 0.85f);
			clod.A = 0.82f * std::min(1.0f, cu / 0.1f) * (1.0f - cu * cu);
			clod.P[2] = 0.0f;
			Soil_Light(clod);
			float const r_clod = (2.0f + 1.4f * ch2) * (0.75f + 0.25f * scale);
			GpuCfx_Box(clod, cx + 0.5f, cy + 0.5f, r_clod, r_clod * 0.85f, z_ground - 2.0f);

			if (cu < 0.60f && _Tracers < ShaderFxLook::Gun::MAX_TRACERS) {
				float const su = cu / 0.60f;
				float const sreach = (14.0f + 16.0f * ch2) * scale * su;
				float const sx0 = gx + std::cos(ang) * sreach;
				float const sy0 = gy + std::sin(ang) * sreach * 0.5f - (7.0f + 6.0f * ch1) * scale * (4.0f * su * (1.0f - su));
				float const vx = std::cos(ang) * 4.5f * scale;
				float const vy = std::sin(ang) * 2.25f * scale - 2.0f * (1.0f - 2.0f * su);
				GpuCfxShape tr;
				tr.List = GPU_CFX_LIGHT;
				tr.Blend = GPU_CFX_SCREEN;
				tr.Kind = GPU_CFX_TRACER;
				tr.Time = now;
				tr.R = 1.0f;
				tr.G = 0.72f;
				tr.B = 0.30f;
				tr.A = 0.80f * (1.0f - su) * Flash_Scale();
				tr.P[1] = 0.75f;
				GpuCfx_Line(tr, sx0, sy0, sx0 + vx, sy0 + vy, 2.2f * (0.8f + 0.2f * scale), 0.8f, z_ground - 2.0f, z_ground - 2.0f);
				_Tracers++;
			}
		}
	}
}

void Draw_Drop_Pods(float now, float alpha)
{
	Track_Drop_Pods();
	if (Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return;
	}
	float const time_sec = (static_cast<float>(Frame) + alpha) / static_cast<float>(TICKS_PER_SECOND);
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);

	// 1. Reentry contrail ribbon & plasma bow-shock cone on descending pods.
	for (auto const & kv : _PodTrails) {
		PodTrail const & pt = kv.second;
		if (pt.Knots.empty()) {
			continue;
		}
		Coord const live_head = pt.Active ? Lerp(pt.PrevHead, pt.Head, alpha) : pt.Head;
		float const live_sec = pt.Active ? time_sec : pt.LastSeenSec;

		TrailKnot poly[38];
		int count = 0;
		for (size_t k = 0; k < pt.Knots.size() && count < 36; k++) {
			poly[count++] = pt.Knots[k];
		}
		if (pt.Active && count > 0) {
			Coord const & back = poly[count - 1].At;
			if (live_head.X != back.X || live_head.Y != back.Y || live_head.Z != back.Z) {
				poly[count++] = TrailKnot{ live_head, live_sec };
			}
		}

		for (int seg = count - 2; seg >= 0 && _Puffs < ShaderFxLook::Gun::MAX_PUFFS; seg--) {
			Coord const & a = poly[seg].At;
			Coord const & b = poly[seg + 1].At;
			double const dx = static_cast<double>(b.X - a.X);
			double const dy = static_cast<double>(b.Y - a.Y);
			double const dz = static_cast<double>(b.Z - a.Z);
			double const dist = std::sqrt(dx * dx + dy * dy + dz * dz);
			int const steps = std::clamp(static_cast<int>(std::ceil(dist / 48.0)), 1, 8);
			for (int s = steps - 1; s >= 0 && _Puffs < ShaderFxLook::Gun::MAX_PUFFS; s--) {
				float const f = (static_cast<float>(s) + 0.5f) / static_cast<float>(steps);
				float const born = poly[seg].TimeSec + (poly[seg + 1].TimeSec - poly[seg].TimeSec) * f;
				float const age_s = time_sec - born;
				if (age_s < 0.0f || age_s >= 1.85f) {
					continue;
				}
				float const u = age_s / 1.85f;
				float const h1 = ShaderFX::Hash(pt.Seed, 31u + static_cast<unsigned>(seg * 13 + s));
				float const h2 = ShaderFX::Hash(pt.Seed, 71u + static_cast<unsigned>(seg * 13 + s));
				Coord sc = Lerp(a, b, f);
				sc.X += static_cast<int>((h1 - 0.5f) * (16.0f + 44.0f * u) + east * 75.0f * u * u);
				sc.Y += static_cast<int>((h2 - 0.5f) * (16.0f + 44.0f * u) - north * 75.0f * u * u);
				sc.Z += static_cast<int>(90.0f * age_s);
				if (!Visible(sc)) {
					continue;
				}
				float px = 0.0f, py = 0.0f;
				Project(sc, px, py);
				float const hot_k = (pt.Active && age_s < 0.25f) ? (1.0f - age_s / 0.25f) : 0.0f;
				float const grey = 0.62f - 0.16f * u;
				GpuCfxShape p;
				p.List = GPU_CFX_WORLD;
				p.Blend = GPU_CFX_ALPHA;
				p.Kind = GPU_CFX_PUFF;
				p.Seed = h1;
				p.Age = u;
				p.Time = now;
				p.R = grey + hot_k * 0.32f;
				p.G = grey + hot_k * 0.16f;
				p.B = grey * 1.02f - hot_k * 0.08f;
				float const heavy_s = pt.Heavy ? 1.45f : 1.0f;
				p.A = 0.52f * std::min(1.0f, age_s / 0.03f) * (1.0f - u) * (1.0f - 0.3f * u);
				p.P[0] = (4.5f + 13.0f * std::sqrt(u) * (0.85f + 0.35f * h2)) * heavy_s;
				p.P[2] = 0.62f;
				p.P[3] = 0.85f * hot_k;
				p.Upright = false;
				Coord sc_g = sc;
				sc_g.Z = Map.Get_Height_GL(sc);
				float const puff_z = std::min(Depth(sc, -5.0f), Ground_Depth(sc_g, 1.5f));
				GpuCfx_Box(p, px + 0.5f, py + 0.5f, p.P[0], p.P[0] * 0.85f, puff_z);
				_Puffs++;
			}
		}

		if (!pt.Active || !Visible(live_head)) {
			continue;
		}
		float hx = 0.0f, hy = 0.0f;
		Project(live_head, hx, hy);
		// Reentry wake points upward-back along (-vel).
		Coord const aft_coord = live_head - ((pt.Vel.X != 0 || pt.Vel.Y != 0 || pt.Vel.Z != 0) ? pt.Vel : Coord(-40, 20, -60));
		float ax = 0.0f, ay = 0.0f;
		Project(aft_coord, ax, ay);
		float vx = ax - hx;
		float vy = ay - hy;
		float const vlen = std::sqrt(vx * vx + vy * vy);
		if (vlen > 0.5f) {
			vx /= vlen;
			vy /= vlen;
		} else {
			vx = -0.35f;
			vy = -0.94f;
		}
		Coord head_g = live_head;
		head_g.Z = Map.Get_Height_GL(live_head);
		float const ground_cap = Ground_Depth(head_g, 1.5f);
		float const z_aft = std::min(Depth(live_head, -5.0f), ground_cap);
		float const z_glow = std::min(Depth(live_head, -6.0f), ground_cap);

		float const live_agl = static_cast<float>(pt.PrevHeightAGL) + static_cast<float>(pt.HeightAGL - pt.PrevHeightAGL) * alpha;
		float const retro = VehDropPod::Retro_Burn_Factor(static_cast<int>(live_agl), pt.Heavy);
		float const wash = VehDropPod::Retro_Ground_Wash(static_cast<int>(live_agl), pt.Heavy);
		float const entry_fade = 1.0f - 0.85f * retro;

		float const bow_s = pt.Heavy ? 1.32f : 1.0f;
		float const aft_lead = pt.Heavy ? 8.0f : 2.0f;
		// Hot incandescent plasma bow-shock flaring backward behind the pod's heat shield (fades once retro-braking slows the pod).
		if (entry_fade > 0.08f) {
			GpuCfxShape jet;
			jet.List = GPU_CFX_LIGHT;
			jet.Blend = GPU_CFX_SCREEN;
			jet.Kind = GPU_CFX_JET;
			jet.Seed = ShaderFX::Hash(pt.Seed, 17u);
			jet.Time = now;
			jet.R = 1.0f;
			jet.G = 0.62f;
			jet.B = 0.22f;
			jet.A = (pt.Heavy ? 0.78f : 0.92f) * entry_fade;
			jet.P[0] = 28.0f * bow_s;
			jet.P[1] = 4.6f;
			GpuCfx_Oriented(jet, hx, hy, vx, vy, aft_lead, 30.0f * bow_s, 11.5f * bow_s, z_aft, z_aft);

			if (_Beams < LB::MAX_BEAMS) {
				GpuCfxShape plasma;
				plasma.List = GPU_CFX_LIGHT;
				plasma.Blend = GPU_CFX_SCREEN;
				plasma.Kind = GPU_CFX_PLASMA;
				plasma.Seed = ShaderFX::Hash(pt.Seed, 19u);
				plasma.Time = now;
				plasma.R = 1.0f;
				plasma.G = 0.58f;
				plasma.B = 0.20f;
				plasma.A = (pt.Heavy ? 0.68f : 0.82f) * entry_fade;
				plasma.P[0] = 32.0f * bow_s;
				plasma.P[1] = 6.2f;
				GpuCfx_Oriented(plasma, hx, hy, vx, vy, aft_lead + 1.0f, 36.0f * bow_s, 11.0f * bow_s, z_aft, z_aft);
				_Beams++;
			}

			GpuCfxShape glow;
			glow.List = GPU_CFX_LIGHT;
			glow.Blend = GPU_CFX_SCREEN;
			glow.Kind = GPU_CFX_GLOW;
			glow.Time = now;
			glow.R = 1.0f;
			glow.G = 0.68f;
			glow.B = 0.26f;
			glow.A = (pt.Heavy ? 0.42f : 0.60f) * entry_fade * Flash_Scale();
			glow.P[1] = 1.6f;
			GpuCfx_Box(glow, hx + vx * (pt.Heavy ? 9.0f : 5.0f) + 0.5f, hy + vy * (pt.Heavy ? 9.0f : 5.0f) + 0.5f, 12.5f * bow_s, 10.5f * bow_s, z_glow);
		}

		// Last-minute vehicular retro-boost: forward-downward braking rocket plumes + pre-touchdown ground dust wash.
		if (retro > 0.02f) {
			float gx = hx, gy = hy;
			Project(head_g, gx, gy);
			float const gdx = gx - hx;
			float const gdy = gy - hy;
			float const gdist = std::sqrt(gdx * gdx + gdy * gdy);
			float rx = -vx * 0.45f;
			float ry = -vy * 0.45f + 0.55f;
			if (gdist > 1.0f) {
				rx = (gdx / gdist) * 0.55f + (-vx) * 0.45f;
				ry = (gdy / gdist) * 0.55f + (-vy) * 0.45f;
			}
			float const rlen = std::sqrt(rx * rx + ry * ry);
			if (rlen > 0.01f) {
				rx /= rlen;
				ry /= rlen;
			} else {
				rx = 0.0f;
				ry = 1.0f;
			}
			float const px_perp = -ry;
			float const py_perp = rx;
			// Start retro plumes at the pod's lower rim/shoulder thrusters so they clear the hull's depth buffer cleanly.
			float const z_nozzle = std::min(Depth(live_head, 14.0f), Ground_Depth(head_g, 4.0f));
			float const z_tip = Ground_Depth(head_g, 3.0f);
			float const rem_dist = std::max(14.0f, gdist - 8.0f);
			float const main_len = std::clamp(44.0f * (0.72f + 0.36f * retro), 18.0f, rem_dist + 10.0f);
			float const side_len = std::clamp(34.0f * (0.72f + 0.34f * retro), 14.0f, rem_dist + 6.0f);

			// Central retro-braking core jet blasting downward from the heatshield collar toward the landing zone.
			GpuCfxShape rjet;
			rjet.List = GPU_CFX_LIGHT;
			rjet.Blend = GPU_CFX_SCREEN;
			rjet.Kind = GPU_CFX_JET;
			rjet.Seed = ShaderFX::Hash(pt.Seed, 83u);
			rjet.Time = now;
			rjet.R = 1.0f;
			rjet.G = 0.78f;
			rjet.B = 0.34f;
			rjet.A = 0.96f * retro;
			rjet.P[0] = main_len;
			rjet.P[1] = 4.0f;
			GpuCfx_Oriented(rjet, hx + rx * 13.0f, hy + ry * 13.0f, rx, ry, 0.0f, main_len, 9.5f * (0.80f + 0.25f * retro), z_nozzle, z_tip);

			// Twin angled shoulder retro-thruster jets flaring outward-downward from the pod's side nacelles.
			for (int side = -1; side <= 1; side += 2) {
				float const s = static_cast<float>(side);
				float const sx = hx + px_perp * (12.0f * s) + rx * 8.0f;
				float const sy = hy + py_perp * (12.0f * s) + ry * 8.0f;
				float const jx = rx + px_perp * (0.34f * s);
				float const jy = ry + py_perp * (0.34f * s);
				float const jl = std::sqrt(jx * jx + jy * jy);
				GpuCfxShape sjet = rjet;
				sjet.Seed = ShaderFX::Hash(pt.Seed, side < 0 ? 89u : 97u);
				sjet.G = 0.66f;
				sjet.B = 0.24f;
				sjet.A = 0.92f * retro;
				sjet.P[0] = side_len;
				GpuCfx_Oriented(sjet, sx, sy, jx / jl, jy / jl, 0.0f, side_len, 6.4f, z_nozzle, z_tip);
			}

			if (_Beams < LB::MAX_BEAMS) {
				GpuCfxShape rplasma;
				rplasma.List = GPU_CFX_LIGHT;
				rplasma.Blend = GPU_CFX_SCREEN;
				rplasma.Kind = GPU_CFX_PLASMA;
				rplasma.Seed = ShaderFX::Hash(pt.Seed, 101u);
				rplasma.Time = now;
				rplasma.R = 1.0f;
				rplasma.G = 0.68f;
				rplasma.B = 0.24f;
				rplasma.A = 0.84f * retro;
				rplasma.P[0] = main_len * 1.05f;
				rplasma.P[1] = 5.0f;
				GpuCfx_Oriented(rplasma, hx + rx * 12.0f, hy + ry * 12.0f, rx, ry, 0.0f, main_len * 1.05f, 11.5f, z_nozzle, z_tip);
				_Beams++;
			}

			// Bright hot thruster bloom under the lower nozzle collar (offset cleanly below the hull so armor detail stays crisp).
			GpuCfxShape rglow;
			rglow.List = GPU_CFX_LIGHT;
			rglow.Blend = GPU_CFX_SCREEN;
			rglow.Kind = GPU_CFX_GLOW;
			rglow.Time = now;
			rglow.R = 1.0f;
			rglow.G = 0.78f;
			rglow.B = 0.36f;
			rglow.A = 0.56f * retro * Flash_Scale();
			rglow.P[1] = 1.7f;
			GpuCfx_Box(rglow, hx + rx * 16.0f + 0.5f, hy + ry * 16.0f + 0.5f, 13.5f, 11.0f, z_nozzle);

			// Continuous pre-touchdown ground impingement glow & billowing radial dust/snow wash.
			if (wash > 0.04f && Visible(head_g)) {
				Ion_Ground_Shape(head_g, GPU_CFX_LIGHT, GPU_CFX_GLOW, 1.0f, 0.72f, 0.28f,
					0.68f * wash * retro * Flash_Scale(), 20.0f + 18.0f * wash, 0.0f, 0.0f,
					ShaderFX::Hash(pt.Seed, 107u), now, 2.0f);

				float sr = 0.0f, sg = 0.0f, sb = 0.0f;
				Soil_Colour(Snow_Ground(head_g), 1.0f, sr, sg, sb);
				float const z_wash = Ground_Depth(head_g, 2.5f);
				constexpr int WASH_PUFFS = 16;
				for (int k = 0; k < WASH_PUFFS && _Puffs < ShaderFxLook::Gun::MAX_PUFFS; k++) {
					float const h0 = ShaderFX::Hash(pt.Seed, 210u + static_cast<unsigned>(k));
					float const h1 = ShaderFX::Hash(pt.Seed, 240u + static_cast<unsigned>(k));
					float const h2 = ShaderFX::Hash(pt.Seed, 270u + static_cast<unsigned>(k));
					float const cycle = std::fmod(now * 2.2f + h0, 1.0f);
					float const ease = 1.0f - (1.0f - cycle) * (1.0f - cycle);
					float const ang = (static_cast<float>(k) + 0.2f + 0.6f * h1) * (6.2831853f / static_cast<float>(WASH_PUFFS));
					float const reach = (16.0f + 34.0f * wash) * (0.75f + 0.45f * h2);
					float const dist = 5.0f + reach * ease;
					float const loft = (3.5f + 8.5f * wash) * std::sin(cycle * 3.1415926f);
					float const wx = gx + std::cos(ang) * dist;
					float const wy = gy + std::sin(ang) * dist * 0.5f - loft;
					float const env = std::min(1.0f, cycle / 0.14f) * (1.0f - cycle);

					GpuCfxShape wp;
					wp.List = GPU_CFX_WORLD;
					wp.Blend = GPU_CFX_ALPHA;
					wp.Kind = GPU_CFX_PUFF;
					wp.Seed = h1;
					wp.Age = cycle;
					wp.Time = now;
					wp.R = std::min(1.0f, sr * (0.92f + 0.16f * h2));
					wp.G = std::min(1.0f, sg * (0.92f + 0.16f * h2));
					wp.B = std::min(1.0f, sb * (0.92f + 0.16f * h2));
					wp.A = 0.60f * wash * retro * env;
					wp.P[0] = (7.5f + 7.0f * wash) * (0.55f + 0.65f * ease);
					wp.P[2] = 0.66f;
					wp.P[3] = 0.50f * wash * retro * (1.0f - cycle);
					wp.Upright = false;
					GpuCfx_Box(wp, wx + 0.5f, wy + 0.5f, wp.P[0], wp.P[0] * 0.76f, z_wash - 0.4f);
					_Puffs++;
				}
			}
		}
	}

	// 2. Retro-blast touchdown flash & billowing soil/snow dust-kick plume (ground-hugging so the landed pod hull stays clear).
	for (int i = 0; i < POD_LANDINGS_MAX; i++) {
		PodLanding & e = _PodLandings[i];
		if (!e.Used) {
			continue;
		}
		float const age_s = SpriteReplace::Game_Elapsed_Seconds(Frame, e.Frame, alpha, TICKS_PER_SECOND);
		if (age_s >= 12.0f) {
			e.Used = false;
			continue;
		}
		float const life_s = e.Heavy ? 1.05f : 0.85f;
		if (age_s >= life_s) {
			continue;
		}
		if (!Visible(e.At)) {
			continue;
		}
		float const u = age_s / life_s;
		Coord g = e.At;
		g.Z = Map.Get_Height_GL(e.At);
		// Heavy vehicular pods retro-brake into a cushioned touchdown: wide billowing thruster wash without violent crater-clod debris.
		Emit_Drop_Dust_Plume(g, e.Seed, u, now, true, !e.Heavy, e.Heavy ? 1.40f : 1.0f);
	}
}

void Drop_Pod_Lights(float alpha)
{
	if (Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return;
	}
	Track_Drop_Pods();
	for (auto const & kv : _PodTrails) {
		PodTrail const & pt = kv.second;
		if (!pt.Active) {
			continue;
		}
		Coord const at = Lerp(pt.PrevHead, pt.Head, alpha);
		if (!Visible(at)) {
			continue;
		}
		float const live_agl = static_cast<float>(pt.PrevHeightAGL) + static_cast<float>(pt.HeightAGL - pt.PrevHeightAGL) * alpha;
		float const retro = VehDropPod::Retro_Burn_Factor(static_cast<int>(live_agl), pt.Heavy);
		float const wash = VehDropPod::Retro_Ground_Wash(static_cast<int>(live_agl), pt.Heavy);
		// During retro-burn, shift the single point light smoothly downward toward the ground wash
		// instead of stacking a second light on the hull (which overexposes closely-grouped pods at night).
		Coord light_at = at;
		float light_k = 0.72f;
		if (pt.Heavy && retro > 0.05f) {
			int const g_z = Map.Get_Height_GL(at) + 36;
			light_at.Z = static_cast<int>(static_cast<float>(at.Z) * (1.0f - 0.75f * retro) + static_cast<float>(g_z) * (0.75f * retro));
			light_k = 0.58f + 0.14f * wash;
		}
		GpuWorldLight w;
		w.Kind = GPU_LIGHT_POINT;
		w.X = static_cast<float>(light_at.X);
		w.Y = static_cast<float>(light_at.Y);
		w.Z = static_cast<float>(light_at.Z);
		w.Reach = pt.Heavy ? 460.0f : 340.0f;
		w.R = 1.0f * light_k * Flash_Scale();
		w.G = (pt.Heavy && retro > 0.05f ? 0.66f : 0.56f) * light_k * Flash_Scale();
		w.B = (pt.Heavy && retro > 0.05f ? 0.24f : 0.18f) * light_k * Flash_Scale();
		w.KZ = 1.0f;
		Project(light_at, w.ScreenX, w.ScreenY);
		w.ScreenR = w.Reach * LEPTONS_TO_PX;
		GpuLight_Add(GPU_LIGHT_FLASH, w);
	}
	for (int i = 0; i < POD_LANDINGS_MAX; i++) {
		PodLanding const & e = _PodLandings[i];
		if (!e.Used) {
			continue;
		}
		float const age_s = SpriteReplace::Game_Elapsed_Seconds(Frame, e.Frame, alpha, TICKS_PER_SECOND);
		float const flash_s = e.Heavy ? 0.65f : 0.45f;
		if (age_s >= flash_s || !Visible(e.At)) {
			continue;
		}
		float const k = 1.0f - age_s / flash_s;
		GpuWorldLight w;
		w.Kind = GPU_LIGHT_POINT;
		w.X = static_cast<float>(e.At.X);
		w.Y = static_cast<float>(e.At.Y);
		w.Z = static_cast<float>(e.At.Z + 32);
		w.Reach = e.Heavy ? 560.0f : 380.0f;
		w.R = 1.0f * 0.85f * k * Flash_Scale();
		w.G = 0.62f * 0.85f * k * Flash_Scale();
		w.B = 0.22f * 0.85f * k * Flash_Scale();
		w.KZ = 1.0f;
		Project(e.At, w.ScreenX, w.ScreenY);
		w.ScreenR = w.Reach * LEPTONS_TO_PX;
		GpuLight_Add(GPU_LIGHT_FLASH, w);
	}
}

// ---- Animation replacements (smoke, splash, wake, firestorm, EMP, rings, Tiberium/veins) ----
Coord Anim_Draw_Coord(AnimClass const & anim)
{
	Coord at = anim.Render_Coord();
	int host_dx, host_dy, host_dz;
	if (!anim.IsBuildingAnim && Vehicle3D::Anim_Shift(anim, host_dx, host_dy, host_dz)) {
		at = Coord(at.X + host_dx, at.Y + host_dy, at.Z + host_dz);
	}
	return at;
}

float Anim_Progress_Now(AnimClass const & anim, float alpha)
{
	int const stages = (anim.Class != nullptr) ? anim.Class->Stages : 1;
	return SpriteReplace::Anim_Progress(anim.Fetch_Stage(), stages, anim.Fetch_Timer(), anim.Fetch_Rate(), 0, alpha);
}

int Tiberium_Cell_Species(Coord const & coord)
{
	Cell const cell = coord.As_Cell();
	if (!Map.In_Radar(cell)) {
		return 0;
	}
	CellClass const & c = Map[cell];
	if (c.Overlay >= OVERLAY_TIBERIUM2_01 && c.Overlay <= OVERLAY_TIBERIUM2_12) {
		return 1;
	}
	if (c.Overlay >= OVERLAY_TIBERIUM3_01 && c.Overlay <= OVERLAY_TIBERIUM3_12) {
		return 2;
	}
	int const tib = static_cast<int>(c.Tiberium_Type_Here());
	return (tib >= 0 && tib <= 2) ? tib : 0;
}

// The ring shader also fills a disc at radius zero. A tapered quad clips the same gradient to a metal facet.
struct EffectPlane {
	float X, Y, Z, Dx, Dy;

	void Face(float start, float end, float back, float front, float r, float g, float b, bool round = false) const
	{
		GpuCfxShape face;
		face.List = GPU_CFX_WORLD;
		face.Blend = GPU_CFX_ALPHA;
		face.Kind = GPU_CFX_RING;
		face.P[3] = 5.0f;
		face.R = r;
		face.G = g;
		face.B = b;
		float const x[] = { X + Dx * start + Dy * back, X + Dx * start - Dy * back,
			X + Dx * end - Dy * front, X + Dx * end + Dy * front };
		float const y[] = { Y + Dy * start - Dx * back, Y + Dy * start + Dx * back,
			Y + Dy * end + Dx * front, Y + Dy * end - Dx * front };
		float const z[] = { Z, Z, Z, Z };
		float const radius = round ? 1.0f : 0.45f;
		float const lx[] = { -radius, radius, radius, -radius };
		float const ly[] = { -radius, -radius, radius, radius };
		GpuCfx_Quad(face, x, y, lx, ly, z);
	}
};


/*
 * held is 1 while the bomb hangs in the bomber's belly and 0 once it falls free. In the bay it has its true depth, so the plane
 * covers it, and lies as the plane does; the nose goes down as it drops away.
 */
bool Draw_Orca_Bomb(BulletClass const & bullet, Coord const & at, Coord const & prev, Coord const & curr, float held)
{
	if (!bullet.Class || !bullet.Warhead || !SpriteReplace::Equals_No_Case(bullet.Class->IniName, "Cannon2")
		|| !SpriteReplace::Equals_No_Case(bullet.Warhead->IniName, "ORCAHE")) return false;
	auto const * source = bullet.Get_Payback();
	if (source) {
		if (source->RTTI != RTTI_AIRCRAFT) return false;
		auto const * source_ac = static_cast<AircraftClass const *>(source);
		if (!source_ac->Class || source_ac->Class->HeapID != AIRCRAFT_ORCAB) return false;
	}
	if (!GpuMesh_Available() || !GpuMesh_Has_Model("ORCABOMB") || !GpuMesh_Has_Room()
		|| !Building3D::Single_Node_Model("ORCABOMB")) return false;

	float vx = float(bullet.Velocity.X), vy = float(bullet.Velocity.Y), vz = float(bullet.Velocity.Z);
	if (vx == 0 && vy == 0 && vz == 0) {
		vx = float(curr.X - prev.X);
		vy = float(curr.Y - prev.Y);
		vz = float(curr.Z - prev.Z);
	}
	GpuMeshPose::Mat34 parts[GpuMeshPose::RIG_NODES_MAX] = {};
	parts[0] = GpuMeshBuilding::Bomb_Pose(vx, vy, vz * (1.0f - held));
	GpuMeshInstance inst;
	std::strcpy(inst.Name, "ORCABOMB");
	inst.Parts = parts;
	Project(at, inst.DrawX, inst.DrawY);
	inst.Flies = true;
	inst.ClipX0 = 0;
	inst.ClipY0 = 0;
	inst.ClipX1 = TacticalRect.Width;
	inst.ClipY1 = TacticalRect.Height;
	inst.ZAdjust = int(Projectile_Depth(at, -PROJECTILE_NEARER * held));
	inst.SteppedDepthKey = 0x8000 - inst.DrawY + inst.ZAdjust;
	Coord ground = at;
	ground.Z = Map.Get_Height_GL(at);
	auto const & cell = Map[ground.As_Cell()];
	float const level = std::clamp(float(cell.Display_Object_Brightness()) / 1000.0f, 0.0f, 2.0f);
	for (float & channel : inst.Light) channel = level;
	if (auto const * drawer = cell.Drawer) {
		bool const ion = drawer->UseIonLighting;
		inst.Light[0] *= float(ion ? drawer->IonRedTint : drawer->NormalRedTint) / 1000.0f;
		inst.Light[1] *= float(ion ? drawer->IonGreenTint : drawer->NormalGreenTint) / 1000.0f;
		inst.Light[2] *= float(ion ? drawer->IonBlueTint : drawer->NormalBlueTint) / 1000.0f;
	}
	inst.CastShadow = inst.GroundShadow = cell.IsMapped && cell.IsVisible && !cell.IsFogged && Visible(ground) && bullet.Class->IsShadow;
	if (inst.CastShadow) {
		Project(ground, inst.ShadowX, inst.ShadowY);
		inst.ShadowZAdjust = -Tactical::Z_Lepton_To_Pixel(ground.Z);
		inst.ShadowLift = std::max(0.0f, float(at.Z - ground.Z) * LEPTONS_TO_PX);
	}
	return GpuMesh_Add_Instance(inst);
}

// The shadow BulletClass::Draw_It lays under a thrown object drawn from its picture, on the ground or the bridge below it.
void Projectile_Shadow(BulletClass const & bullet, Coord const & at, float rx, float ry)
{
	if (bullet.Class && !bullet.Class->IsShadow) return;
	Coord ground = at;
	ground.Z = Map.Get_Height_GL(at);
	if (!bullet.IsOnBridge && Map[at.As_Cell()].IsUnderBridge && at.Z - ground.Z >= BRIDGE_LEPTON_HEIGHT) {
		ground.Z += BRIDGE_LEPTON_HEIGHT;
	}
	if (at.Z <= ground.Z || !Visible(ground)) return;
	float x, y;
	Project(ground, x, y);
	GpuCfxShape shadow;
	shadow.List = GPU_CFX_GROUND;
	shadow.Blend = GPU_CFX_ALPHA;
	shadow.Kind = GPU_CFX_STAIN;
	shadow.Seed = ShaderFX::Hash(static_cast<unsigned>(bullet.ID), 71u);
	shadow.Time = Clock();
	shadow.R = 0.02f;
	shadow.G = 0.02f;
	shadow.B = 0.03f;
	shadow.A = LBS::SHADOW_A;
	shadow.P[2] = 0.35f;
	GpuCfx_Box(shadow, x + 0.5f, y + 0.5f, rx, ry, (ground.Z > Map.Get_Height_GL(at)) ? Depth(ground) : Ground_Depth(ground, 2.0f));
}


bool Render_Projectile(BulletClass const & bullet, SpriteReplace::BulletVisualKind kind, SpriteReplace::ProjectileStyle style)
{
	auto const found = _Bullets.find(bullet.ID);
	if (found == _Bullets.end() || found->second.Object != &bullet) return false;
	auto const & track = found->second;
	float const alpha = std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	Coord const at = Lerp(track.Prev, track.Curr, alpha);
	if (!Visible(at)) return true;
	if (kind == SpriteReplace::BULLET_VIS_BOMB_120MM
		&& Draw_Orca_Bomb(bullet, at, track.Prev, track.Curr, track.PrevHeld + (track.Held - track.PrevHeld) * alpha)) return true;
	bool const disc = kind == SpriteReplace::BULLET_VIS_DISCUS;
	if (disc && !GpuCfx_Can_Record(10)) return false;
	Projectile_Shadow(bullet, at, style.HalfLength, disc ? style.HalfWidth : 0.5f * style.HalfLength);
	float const now = Clock();
	float const seed = ShaderFX::Hash(static_cast<unsigned>(bullet.ID), 91u);
	float const angle = style.Spin == 0.0f ? 1.57079633f : seed * 6.2831853f + now * style.Spin;
	float const l = style.HalfLength;
	float const w = style.HalfWidth;
	if (disc) {
		float px = 0.0f, py = 0.0f, px0 = 0.0f, py0 = 0.0f, px1 = 0.0f, py1 = 0.0f;
		Project(at, px, py);
		Project(track.Prev, px0, py0);
		Project(track.Curr, px1, py1);
		float const fdx = px1 - px0;
		float const fdy = py1 - py0;
		float const flen = std::hypot(fdx, fdy);
		float const ux = (flen > 0.25f) ? (fdx / flen) : 1.0f;
		float const uy = (flen > 0.25f) ? (fdy / flen) : 0.0f;
		// Keep the thrown disc flat in isometric 2:1 perspective (tiny aerodynamic bank only; never end-over-end oval tumbling).
		float const bank = (flen > 0.25f) ? std::clamp(ux * 0.08f, -0.08f, 0.08f) : 0.0f;
		float const cb = std::cos(bank);
		float const sb = std::sin(bank);
		float const cx = px + 0.5f;
		float const cy = py + 0.5f;
		float const z = Projectile_Depth(at);

		// Subtle amber-white aerodynamic slipstream wake behind the spinning rim.
		if (flen > 0.25f) {
			float const trail_len = std::clamp(flen * 2.5f, 6.0f, 16.0f);
			GpuCfxShape wake;
			wake.List = GPU_CFX_LIGHT;
			wake.Blend = GPU_CFX_SCREEN;
			wake.Kind = GPU_CFX_TRACER;
			wake.Time = now;
			wake.R = 1.0f;
			wake.G = 0.72f;
			wake.B = 0.28f;
			wake.A = 0.30f;
			wake.P[1] = 1.50f;
			GpuCfx_Line(wake, cx - ux * trail_len, cy - uy * trail_len, cx - ux * 1.4f, cy - uy * 1.4f, 3.2f, 1.0f, z + 0.6f, z + 0.3f);

			wake.R = 1.0f;
			wake.G = 0.93f;
			wake.B = 0.78f;
			wake.A = 0.38f;
			wake.P[1] = 0.65f;
			float const inner_len = trail_len * 0.76f;
			GpuCfx_Line(wake, cx - ux * inner_len, cy - uy * inner_len, cx - ux * 1.0f, cy - uy * 1.0f, 2.0f, 0.8f, z + 0.5f, z + 0.2f);
		}

		// 3D beveled isometric 2:1 metallic tactical disc body (shadowed lower thickness rim + sharpened steel bevel + GDI hub).
		EffectPlane const under_plane{ cx, cy + 0.80f, z + 0.25f, cb, sb };
		under_plane.Face(-l, l, w, w, 0.13f, 0.16f, 0.20f, true);

		EffectPlane const disc_plane{ cx, cy, z, cb, sb };
		disc_plane.Face(-l, l, w, w, 0.30f, 0.35f, 0.42f, true);

		EffectPlane const top_bevel{ cx - 0.20f, cy - 0.16f, z - 0.05f, cb, sb };
		top_bevel.Face(-l * 0.84f, l * 0.84f, w * 0.82f, w * 0.82f, style.R, style.G, style.B, true);

		GpuCfxShape rim_ring;
		rim_ring.List = GPU_CFX_WORLD;
		rim_ring.Blend = GPU_CFX_ALPHA;
		rim_ring.Kind = GPU_CFX_RING;
		rim_ring.Time = now;
		rim_ring.R = 0.91f;
		rim_ring.G = 0.95f;
		rim_ring.B = 0.99f;
		rim_ring.A = 0.72f;
		rim_ring.P[2] = 0.80f;
		rim_ring.P[3] = 0.12f;
		float const rim_x[4] = {
			cx - cb * l + sb * w,
			cx - cb * l - sb * w,
			cx + cb * l - sb * w,
			cx + cb * l + sb * w
		};
		float const rim_y[4] = {
			cy - sb * l - cb * w,
			cy - sb * l + cb * w,
			cy + sb * l + cb * w,
			cy + sb * l - cb * w
		};
		float const rim_lx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
		float const rim_ly[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
		float const rim_z[4] = { z - 0.10f, z - 0.10f, z - 0.10f, z - 0.10f };
		GpuCfx_Quad(rim_ring, rim_x, rim_y, rim_lx, rim_ly, rim_z);

		disc_plane.Face(-l * 0.40f, l * 0.40f, w * 0.40f, w * 0.40f, 0.20f, 0.18f, 0.15f, true);

		GpuCfxShape hub;
		hub.List = GPU_CFX_LIGHT;
		hub.Blend = GPU_CFX_SCREEN;
		hub.Kind = GPU_CFX_GLOW;
		hub.Time = now;
		hub.R = 1.0f;
		hub.G = 0.70f;
		hub.B = 0.20f;
		hub.A = 0.68f * Flash_Scale();
		hub.P[1] = 2.4f;
		GpuCfx_Box(hub, cx, cy - 0.10f, 1.85f, 1.05f, z - 0.18f);

		// High-RPM specular rim glint orbiting the flat 2:1 foreshortened bevel perimeter.
		float const ca = std::cos(angle);
		float const sa = std::sin(angle);
		float const lx_rim = ca * l * 0.84f;
		float const ly_rim = sa * w * 0.84f;
		float const gx = cx + cb * lx_rim - sb * ly_rim;
		float const gy = cy + sb * lx_rim + cb * ly_rim;
		float const sun_catch = 0.52f + 0.48f * std::clamp(-0.62f * ca - 0.48f * sa + 0.25f, 0.0f, 1.0f);
		GpuCfxShape glint;
		glint.List = GPU_CFX_LIGHT;
		glint.Blend = GPU_CFX_SCREEN;
		glint.Kind = GPU_CFX_GLINT;
		glint.Time = now;
		glint.Seed = seed;
		glint.Age = sun_catch;
		glint.R = 0.95f;
		glint.G = 0.98f;
		glint.B = 1.0f;
		glint.A = 0.84f * sun_catch * Flash_Scale();
		glint.P[0] = 9.0f;
		glint.P[1] = std::atan2(ca * w, -sa * l) + bank;
		GpuCfx_Box(glint, gx, gy, 3.3f, 2.1f, z - 0.28f);
		return true;
	}
	EffectPlane plane{0, 0, Projectile_Depth(at), std::cos(angle), std::sin(angle)};
	Project(at, plane.X, plane.Y);
	bool const web = kind == SpriteReplace::BULLET_VIS_WEB;
	if (web) {
		plane.Face(-l, l, w, w, 0.08f, 0.14f, 0.19f, true);
		plane.Face(-l * 0.80f, l * 0.80f, w * 0.72f, w * 0.72f, style.R, style.G, style.B, true);
		GpuCfxShape glint;
		glint.Kind = GPU_CFX_GLINT;
		glint.Time = now;
		glint.Seed = seed;
		glint.Age = 1.0f;
		glint.P[0] = 9.0f;
		glint.P[1] = now * 4.0f;
		GpuCfx_Box(glint, plane.X, plane.Y, 6.0f, 6.0f, plane.Z);
	} else {
		bool const bomb = kind == SpriteReplace::BULLET_VIS_BOMB_120MM;
		if (bomb) plane.Face(-l, -l * 0.32f, w * 1.28f, w * 0.4f, 0.45f, 0.52f, 0.57f);
		plane.Face(bomb ? -l * 0.68f : -l, l, w, bomb ? w * 0.55f : w, 0.11f, 0.15f, 0.17f, bomb);
		plane.Face(-l * 0.52f, l * 0.75f, w * 0.55f, w * 0.38f, 0.48f, 0.56f, 0.59f);
		plane.Face(-0.6f, 1.0f, w * 0.88f, w * 0.83f, style.R, style.G, style.B);
	}
	return true;
}


bool Render_Fragment_Or_Flash(AnimClass const & anim, Coord const & at, int zadjust,
	SpriteReplace::AnimClassification cls, float u, float now)
{
	float x, y;
	Project(at, x, y);
	y += static_cast<float>(anim.Class->YDrawOffset);
	float const z = Depth(at) + static_cast<float>(zadjust);
	GpuCfxShape fx;
	fx.Time = now;
	fx.Seed = ShaderFX::Hash(static_cast<unsigned>(anim.ID), 53u + cls.SubKind);
	if (cls.Kind == SpriteReplace::ANIM_REP_MUZZLE) {
		auto const dir = SpriteReplace::Muzzle_Direction(cls.SubKind);
		Point2D const shift = Vehicle3D::Flash_Shift(anim);
		x += static_cast<float>(shift.X);
		y += static_cast<float>(shift.Y);
		fx.Kind = GPU_CFX_MUZZLE;
		fx.Age = u;
		fx.G = 0.72f;
		fx.B = 0.30f;
		fx.A = (1.0f - u) * Flash_Scale();
		fx.P[0] = 10.0f - 4.0f * u;
		fx.P[1] = 2.3f;
		float const muzzle_z = z + static_cast<float>(shift.Y);
		GpuCfx_Oriented(fx, x, y, dir.X, dir.Y, -3.0f, 12.0f, 6.0f, muzzle_z, muzzle_z);
		return true;
	}
	float const l = SpriteReplace::Fragment_Half_Length(cls);
	float const angle = fx.Seed * 6.2831853f + now * (5.0f + 8.0f * fx.Seed);
	float const dx = std::cos(angle), dy = std::sin(angle);
	if (cls.Kind == SpriteReplace::ANIM_REP_METEOR_SHARD) {
		fx.List = GPU_CFX_WORLD;
		fx.Blend = GPU_CFX_ALPHA;
		fx.Kind = GPU_CFX_SHARD;
		fx.R = 0.27f;
		fx.B = 0.47f;
		fx.P[0] = l * 1.5f;
		fx.P[1] = 2.4f;
		GpuCfx_Oriented(fx, x - dx * 2.0f, y - dy * 2.0f, dx, dy, -4.0f, l * 1.5f, 3.0f, z, z);
		return true;
	}
	if (!GpuCfx_Can_Record(1)) return false;
	fx.List = GPU_CFX_WORLD;
	fx.Blend = GPU_CFX_ALPHA;
	float const tone = 0.40f + 0.19f * fx.Seed;
	fx.R = tone;
	fx.G = tone * 0.97f;
	fx.B = tone * 0.91f;
	fx.A = 1.0f;
	Cfx_Fragment(fx, x, y, z, l * 1.24f, l * 0.73f, angle, angle * 1.25f, true);
	return true;
}


bool Render_Smoke_Anim(AnimClass const & anim, Coord const & at, int zadjust, uint8_t style, float u, float now)
{
	if (_Puffs >= LG::MAX_PUFFS - 2 || !GpuCfx_Can_Record(3)) {
		return false;
	}
	bool const steam = (style == SpriteReplace::SMOKE_STYLE_STEAM);
	bool const dark = (style == SpriteReplace::SMOKE_STYLE_DARK);
	bool const signal = (style == SpriteReplace::SMOKE_STYLE_SIGNAL);
	bool const meteor = (style == SpriteReplace::SMOKE_STYLE_METEOR);
	unsigned const id = static_cast<unsigned>(anim.ID);

	if (signal) {
		if (_Puffs >= LG::MAX_PUFFS - 8 || !GpuCfx_Can_Record(11)) {
			return false;
		}
		float px = 0.0f, py = 0.0f;
		Project(at, px, py);
		// Deflect signal smoke outward when a dropship or carryall hovers overhead.
		float dwx = 0.0f, dwy = 0.0f, dws = 0.0f;
		for (int ai = 0; ai < Aircraft.Count(); ai++) {
			AircraftClass const * a = Aircraft[ai];
			if (a == nullptr || !a->IsActive || a->IsInLimbo || a->HeightAGL <= 0 || a->HeightAGL > 420) continue;
			Coord const ap = a->Center_Coord();
			float const dx = static_cast<float>(at.X - ap.X);
			float const dy = static_cast<float>(at.Y - ap.Y);
			float const dist = std::sqrt(dx * dx + dy * dy);
			if (dist < 420.0f) {
				float const s = (1.0f - std::clamp(static_cast<float>(a->HeightAGL) / 420.0f, 0.0f, 1.0f)) * (1.0f - dist / 420.0f);
				if (s > dws) {
					dws = s;
					dwx = (dist > 8.0f) ? (dx / dist) : 0.707f;
					dwy = (dist > 8.0f) ? (dy / dist) : 0.707f;
				}
			}
		}
		float const s_dwx = (dwx - dwy) * 0.707f;
		float const s_dwy = (dwx + dwy) * 0.353f;
		float const z = Depth(at, 6.0f) + static_cast<float>(zadjust);
		for (int k = 0; k < 8 && _Puffs < LG::MAX_PUFFS; k++) {
			float const h1 = ShaderFX::Hash(id, 11u + static_cast<unsigned>(k));
			float const h2 = ShaderFX::Hash(id, 29u + static_cast<unsigned>(k));
			float const su = std::fmod(now * 0.30f + static_cast<float>(k) * 0.125f + h1 * 0.06f, 1.0f);
			float const rise = (5.0f + 42.0f * su) * (1.0f - 0.50f * dws) * (0.90f + 0.20f * h2);
			float const curl = std::sin(su * 5.2f + h1 * 6.2831853f) * (2.5f + 4.0f * su);
			float const wx = (12.0f + 9.0f * h1) * su + curl + s_dwx * 36.0f * dws * su;
			float const wy = -rise + s_dwy * 22.0f * dws * su;
			GpuCfxShape p;
			p.List = GPU_CFX_WORLD;
			p.Blend = GPU_CFX_ALPHA;
			p.Kind = GPU_CFX_PUFF;
			p.Seed = h1;
			p.Age = su;
			p.Time = now;
			p.R = 0.24f + 0.20f * (1.0f - su);
			p.G = 0.54f + 0.28f * (1.0f - su);
			p.B = 0.28f + 0.18f * (1.0f - su);
			p.A = 0.45f * std::sin(std::clamp(su, 0.0f, 1.0f) * 3.14159265f);
			p.P[0] = (9.0f + 14.5f * su) * (0.88f + 0.24f * h2) * (1.0f + 0.35f * dws);
			p.P[2] = 0.68f;
			float const base_lit = std::max(0.0f, 1.0f - su * 2.4f);
			p.P[3] = base_lit * base_lit * 0.85f;
			p.Upright = false;
			GpuCfx_Box(p, px + wx + 0.5f, py + wy + 0.5f, p.P[0], p.P[0] * 0.86f, z);
			_Puffs++;
		}
		// Ground canister flame core + LZ strobe halo.
		float const pulse = 0.68f + 0.32f * std::sin(now * 9.0f + ShaderFX::Hash(id, 3u) * 6.2831853f);
		GpuCfxShape flare;
		flare.List = GPU_CFX_LIGHT;
		flare.Blend = GPU_CFX_SCREEN;
		flare.Kind = GPU_CFX_GLOW;
		flare.Time = now;
		flare.R = 0.52f;
		flare.G = 1.00f;
		flare.B = 0.56f;
		flare.A = 0.72f * pulse;
		flare.P[1] = 2.2f;
		flare.Upright = true;
		GpuCfx_Box(flare, px + 0.5f, py - 1.0f, 10.5f, 9.0f, Depth(at, 10.0f));

		GpuCfxShape ring;
		ring.List = GPU_CFX_LIGHT;
		ring.Blend = GPU_CFX_SCREEN;
		ring.Kind = GPU_CFX_RING;
		ring.Time = now;
		ring.R = 0.28f;
		ring.G = 1.00f;
		ring.B = 0.44f;
		ring.A = 0.28f * pulse;
		ring.P[2] = 0.68f;
		ring.P[3] = 0.10f;
		GpuCfx_Box(ring, px + 0.5f, py + 0.5f, 20.0f, 10.0f, Ground_Depth(at, 2.0f));
		return true;
	}

	float const env = std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159265f);
	float const alpha_base = (steam ? 0.42f : (dark ? 0.54f : 0.46f)) * std::max(0.15f, env);
	int const lobes = 2;
	for (int k = 0; k < lobes && _Puffs < LG::MAX_PUFFS; k++) {
		float const h1 = ShaderFX::Hash(id, 11u + static_cast<unsigned>(k));
		float const h2 = ShaderFX::Hash(id, 29u + static_cast<unsigned>(k));
		Coord sc = at;
		float const rise = 14.0f * u * (0.7f + 0.5f * static_cast<float>(k));
		sc.X += static_cast<int>((h1 - 0.5f) * 44.0f);
		sc.Y += static_cast<int>((h2 - 0.5f) * 44.0f);
		float px = 0.0f, py = 0.0f;
		Project(sc, px, py);
		float const origin_y = py;
		py -= rise;
		GpuCfxShape p;
		p.List = GPU_CFX_WORLD;
		p.Blend = GPU_CFX_ALPHA;
		p.Kind = GPU_CFX_PUFF;
		p.Seed = h1;
		p.Age = u;
		p.Time = now;
		if (steam) {
			p.R = 0.88f;
			p.G = 0.92f;
			p.B = 0.96f;
		} else if (dark) {
			p.R = 0.34f - 0.06f * u;
			p.G = 0.35f - 0.06f * u;
			p.B = 0.37f - 0.05f * u;
		} else {
			p.R = 0.56f - 0.10f * u;
			p.G = 0.57f - 0.10f * u;
			p.B = 0.59f - 0.09f * u;
		}
		p.A = alpha_base * (1.0f - 0.22f * static_cast<float>(k));
		p.P[0] = (steam ? 9.0f : 10.5f) * (0.65f + 0.55f * u) * (0.85f + 0.3f * h2);
		p.P[2] = 0.65f;
		p.P[3] = meteor ? (1.0f - u) * 0.85f : 0.0f;
		p.Upright = false;
		float puff_z = Depth(at, 4.0f) + static_cast<float>(zadjust);
		if (anim.Is_Gpu_Trailer()) {
			Coord g = at;
			g.Z = Map.Get_Height_GL(at);
			puff_z = std::min(Depth(at, -5.0f), Ground_Depth(g, 1.5f));
			GpuCfx_Box(p, px + 0.5f, py + 0.5f, p.P[0], p.P[0] * 0.86f, puff_z);
		} else if (zadjust < 0) {
			float z_top = 0.0f, z_bot = 0.0f;
			BuildingCover::Blast_Box_Depths(origin_y, py + 0.5f, p.P[0] * 0.86f, puff_z, z_top, z_bot);
			GpuCfx_Box_Depths(p, px + 0.5f, py + 0.5f, p.P[0], p.P[0] * 0.86f, z_top, z_bot);
		} else {
			GpuCfx_Box(p, px + 0.5f, py + 0.5f, p.P[0], p.P[0] * 0.86f, puff_z);
		}
		_Puffs++;
	}
	return true;
}

bool Draw_Water_Splash(unsigned id, Coord const & at, int zadjust, float scale, float u, float now)
{
	if (!GpuCfx_Can_Record(3)) {
		return false;
	}
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	float gx = 0.0f, gy = 0.0f;
	Project(g, gx, gy);
	float const cx = gx + 0.5f;
	float const cy = gy + 0.5f;
	float const ground_z = Ground_Depth(g, 4.0f);
	float const base_z = Depth(at, 8.0f) + static_cast<float>(zadjust);

	// Directional 3D sun vector in ground/isometric axes + time-of-day ambient night/storm shade.
	float sun[3] = { LGO::FALLBACK_SUN[0], LGO::FALLBACK_SUN[1], LGO::FALLBACK_SUN[2] };
	{
		Vector3 const vl = VoxelLightSource;
		float const vlen = std::sqrt(vl.X * vl.X + vl.Y * vl.Y + vl.Z * vl.Z);
		if (vlen >= 1.0e-4f) {
			float up_y = 0.866f, up_z = 0.5f;
			IsoView::View_Up(up_y, up_z);
			float const vx = static_cast<float>(vl.X) / vlen;
			float const vy = static_cast<float>(vl.Y) / vlen;
			float const vz = static_cast<float>(vl.Z) / vlen;
			sun[0] = vx;
			sun[1] = -vy * up_z + vz * up_y;
			sun[2] = std::max(vy * up_y + vz * up_z, LGO::SUN_MIN_Z);
			float const sl = std::sqrt(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]);
			sun[0] /= sl;
			sun[1] /= sl;
			sun[2] /= sl;
		}
	}
	float tint[3];
	float shade[3];
	IonStormClass::Render_Night_Tint(tint);
	NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, shade);
	auto lit_water = [&](float ndotl, float & or_r, float & or_g, float & or_b) {
		float const k = std::clamp(0.42f + 0.68f * ndotl, 0.0f, 1.0f);
		or_r = (0.40f + 0.54f * k) * shade[0];
		or_g = (0.64f + 0.34f * k) * shade[1];
		or_b = (0.80f + 0.20f * k) * shade[2];
	};
	float const white = NightShade::Luma(shade);

	// 1. Expanding 2:1 isometric ground foam ring & outer capillary swell on GROUND list.
	GpuCfxShape ring;
	ring.List = GPU_CFX_GROUND;
	ring.Blend = GPU_CFX_ALPHA;
	ring.Kind = GPU_CFX_SPLASH;
	ring.Seed = ShaderFX::Hash(id, 13u);
	ring.Age = u;
	ring.Time = now;
	lit_water(0.55f * sun[2] + 0.20f, ring.R, ring.G, ring.B);
	ring.A = 0.84f;
	ring.P[0] = scale;
	ring.P[1] = white;
	ring.P[2] = 1.0f;
	ring.P[3] = 0.062f;
	float const ring_r = 37.0f * scale;
	GpuCfx_Box(ring, cx, cy, ring_r, ring_r * 0.5f, ground_z);

	float const outer_env = std::min(1.0f, u * 9.0f) * (1.0f - u);
	if (outer_env > 0.02f) {
		GpuCfxShape crest;
		crest.List = GPU_CFX_GROUND;
		crest.Blend = GPU_CFX_ALPHA;
		crest.Kind = GPU_CFX_RING;
		crest.Seed = ShaderFX::Hash(id, 17u);
		crest.Time = now;
		lit_water(0.65f * sun[2] + 0.25f, crest.R, crest.G, crest.B);
		crest.A = 0.42f * outer_env;
		crest.P[2] = 0.20f + 0.70f * std::sqrt(std::clamp(u, 0.001f, 1.0f));
		crest.P[3] = 0.072f * (1.0f - 0.32f * u);
		float const crest_r = 44.0f * scale;
		GpuCfx_Box(crest, cx, cy, crest_r, crest_r * 0.5f, ground_z);
	}

	// 2. The water itself (fs_cfx.sc Water_Burst), in radii of its foot: upright over the hit, with the near side of the foot lying on the water.
	constexpr float HALF_W = 1.42f, FOOT = 0.62f, TOP = 3.05f;
	float const foot_r = 22.5f * scale;
	GpuCfxShape burst;
	burst.List = GPU_CFX_WORLD;
	burst.Blend = GPU_CFX_ALPHA;
	burst.Kind = GPU_CFX_SPLASH;
	burst.Seed = ShaderFX::Hash(id, 29u);
	burst.Age = u;
	burst.Time = now;
	burst.R = shade[0];
	burst.G = shade[1];
	burst.B = shade[2];
	burst.A = 0.97f;
	burst.P[0] = HALF_W;
	burst.P[1] = -FOOT;
	burst.P[2] = 0.0f;
	burst.P[3] = TOP;
	burst.P[4] = foot_r;
	// Water_Burst measures the distance to the scene from the plane through the hit.
	GpuCfx_Upright(burst, cx, cy + FOOT * foot_r, HALF_W * foot_r, (TOP + FOOT) * foot_r, base_z + FOOT * foot_r);
	return true;
}

// The water gives way where something falls in, as long as the crown rises.
void Press_Water(unsigned id, Coord const & at, float scale, float u)
{
	if (u < 0.4f) {
		WaterDisp::Impact(WaterDisp::Key(WaterDisp::SPLASH, id), static_cast<float>(at.X) / CELL_LEPTON_W, static_cast<float>(at.Y) / CELL_LEPTON_H,
			0.45f * scale, 2.6f * scale * scale, 0.35f * scale);
	}
}

bool Render_Water_Splash_Anim(AnimClass const & anim, Coord const & at, int zadjust, uint8_t tier, float u, float now)
{
	float const scale = (tier == 1) ? 1.38f : ((tier == 3) ? 0.72f : 1.0f);
	unsigned const id = static_cast<unsigned>(anim.ID);
	if (VfxWater_Active()) {
		Track_Water_Splash_Entities();
		int gz = at.Z;
		if (Water_Surface_At(at, &gz, true)) {
			uint64_t source_key = 0u;
			uint64_t const anim_key = (1ULL << 56) | static_cast<uint64_t>(static_cast<uint32_t>(anim.ID));
			if (Claim_Vfx_Splash_Key(anim_key, u, source_key) && Visible(at)) {
				Coord hit(at.X, at.Y, gz);
				// Avoid clobbering richer velocity/regime already recorded by CombatFX::Impact, Meteor_Landed, or entity trackers.
				if (!VfxDemo::Has_Recent_Water_Impact(hit, 48.0f, 0.14f)) {
					VfxDemo::WaterImpactDesc desc{};
					desc.SourceKey = source_key;
					desc.WX = static_cast<float>(hit.X);
					desc.WY = static_cast<float>(hit.Y);
					desc.WZ = static_cast<float>(gz);
					if (tier == 1) {
						desc.Regime = VfxDemo::WATER_IMP_BLUFF;
						desc.Strength = 1.25f;
						desc.FootprintLep = 60.0f;
					} else if (tier == 3) {
						desc.Regime = VfxDemo::WATER_IMP_BLUFF;
						desc.Strength = 0.62f;
						desc.FootprintLep = 26.0f;
					} else {
						desc.Regime = VfxDemo::WATER_IMP_ORDNANCE;
						desc.Strength = 0.90f;
						desc.FootprintLep = 36.0f;
					}
					float const est_dur = (tier == 1) ? 0.90f : ((tier == 3) ? 0.55f : 0.70f);
					desc.InitialAgeSec = (u > 0.15f) ? (u * est_dur) : 0.0f;
					desc.AllowMerge = (tier != 1);
					VfxDemo::Record_Water_Impact_Ex(desc);
				}
			}
			// Suppress Stock WaterDisp rings under VfxWater so PASS 2 dispersive wave packets & PASS 4 NS own the surface.
			return true;
		}
	}
	if (!Draw_Water_Splash(id, at, zadjust, scale, u, now)) {
		return false;
	}
	Press_Water(id, at, scale, u);
	return true;
}

bool Render_Water_Wake_Ring(AnimClass const & anim, Coord const & at, float u, float now)
{
	if (VfxWater_Active() && VfxDemo::Has_Recent_Water_Impact(at, 128.0f, 2.5f)) {
		return true;
	}
	if (!GpuCfx_Can_Record(1)) {
		return false;
	}
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	float gx = 0.0f, gy = 0.0f;
	Project(g, gx, gy);
	unsigned const id = static_cast<unsigned>(anim.ID);
	GpuCfxShape ring;
	ring.List = GPU_CFX_GROUND;
	ring.Blend = GPU_CFX_ALPHA;
	ring.Kind = GPU_CFX_SPLASH;
	ring.Seed = ShaderFX::Hash(id, 53u);
	ring.Age = u;
	ring.Time = now;
	float const light = ShaderFX::Water_Light();
	ring.R = 0.76f * light;
	ring.G = 0.90f * light;
	ring.B = 0.98f * light;
	ring.A = 0.66f;
	ring.P[0] = 0.85f;
	ring.P[1] = light;
	ring.P[2] = 1.0f;
	ring.P[3] = 0.075f;
	GpuCfx_Box(ring, gx + 0.5f, gy + 0.5f, 24.0f, 12.0f, Ground_Depth(g, 3.0f));
	return true;
}

bool Render_Firestorm_Hit_Anim(AnimClass const & anim, Coord const & at, float u, float now)
{
	if (!GpuCfx_Can_Record(6)) {
		return false;
	}
	float px = 0.0f, py = 0.0f;
	Project(at, px, py);
	float const z = Depth(at, 12.0f);
	float const fade = 1.0f - u;
	unsigned const id = static_cast<unsigned>(anim.ID);

	GpuCfxShape glow;
	glow.List = GPU_CFX_LIGHT;
	glow.Blend = GPU_CFX_SCREEN;
	glow.Kind = GPU_CFX_GLOW;
	glow.Seed = ShaderFX::Hash(id, 7u);
	glow.Time = now;
	glow.R = 0.45f;
	glow.G = 0.84f;
	glow.B = 1.0f;
	glow.A = 0.95f * fade * Flash_Scale();
	glow.P[1] = 2.0f;
	GpuCfx_Box(glow, px + 0.5f, py + 0.5f, 22.0f * (0.7f + 0.5f * u), 18.0f * (0.7f + 0.5f * u), z);

	GpuCfxShape ring;
	ring.List = GPU_CFX_LIGHT;
	ring.Blend = GPU_CFX_SCREEN;
	ring.Kind = GPU_CFX_RING;
	ring.Seed = ShaderFX::Hash(id, 11u);
	ring.Time = now;
	ring.R = 0.65f;
	ring.G = 0.92f;
	ring.B = 1.0f;
	ring.A = 0.82f * fade * Flash_Scale();
	ring.P[2] = 0.15f + 0.72f * u;
	ring.P[3] = 0.12f;
	float const rad = 28.0f * (0.4f + 0.8f * u);
	GpuCfx_Box(ring, px + 0.5f, py + 0.5f, rad, rad * 0.82f, z + 1.0f);

	for (int s = 0; s < 5 && _Tracers < LG::MAX_TRACERS; s++) {
		float const ang = ShaderFX::Hash(id, 30u + static_cast<unsigned>(s)) * 6.2831853f;
		float const spd = 16.0f + 22.0f * ShaderFX::Hash(id, 50u + static_cast<unsigned>(s));
		float const d0 = spd * u * 0.65f;
		float const d1 = d0 + 8.0f * (1.0f - 0.5f * u);
		GpuCfxShape tr;
		tr.List = GPU_CFX_LIGHT;
		tr.Blend = GPU_CFX_SCREEN;
		tr.Kind = GPU_CFX_TRACER;
		tr.Time = now;
		tr.R = 0.62f;
		tr.G = 0.90f;
		tr.B = 1.0f;
		tr.A = 0.90f * fade;
		tr.P[1] = 1.05f;
		GpuCfx_Line(tr,
			px + std::cos(ang) * d0, py + std::sin(ang) * d0 * 0.75f,
			px + std::cos(ang) * d1, py + std::sin(ang) * d1 * 0.75f,
			3.0f, 1.0f, z + 1.0f, z + 1.0f);
		_Tracers++;
	}
	return true;
}

// The pulse's own animation shows its pulse. One without a pulse, as other warheads play them, keeps its size of 1999.
bool Render_Emp_Pulse_Anim(AnimClass const & anim, Coord const & at, float alpha)
{
	if (!GpuCfx_Can_Record(LE::PULSE_MIN_QUADS)) {
		return false;
	}
	for (int i = 0; i < EMPulseClass::EMPulses.Count(); i++) {
		EMPulseClass const * p = EMPulseClass::EMPulses[i];
		EmpPicture shown;
		if (p != nullptr && p->Center_Cell() == at.As_Cell() && Emp_Began_With(anim, p->Frames_Alive()) && Emp_Picture_Now(*p, alpha, shown)) {
			Draw_Emp_Pulse(*p, shown);
			return true;
		}
	}
	EmpPicture const pic = Emp_Picture_Of(anim, alpha);
	Draw_Emp_Picture(at, (pic.Kind == EMP_PICTURE_RING) ? EmpFxMath::RING_FULL_PX : EmpFxMath::DISC_FULL_PX, pic, static_cast<unsigned>(anim.ID));
	return true;
}

// The sparks on what a pulse has disabled: the lines of EMP_FX01, frame by frame, as fine light.
bool Render_Emp_Sparkle_Anim(AnimClass const & anim, Coord const & at, int zadjust, float now)
{
	if (!SpriteReplace::Match_Any(anim.Class->Name(), anim.Class->Graphic_Name(), "EMP_FX01")) {
		return false;		// The rules name another animation for them.
	}
	bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	int frame = std::max(anim.Fetch_Stage(), 0) % EmpSparkle::FRAMES;
	if (reduced) {
		frame -= frame % 3;
	}
	int const first = EmpSparkle::FIRST[frame];
	int const last = EmpSparkle::FIRST[frame + 1];
	if (!GpuCfx_Can_Record(last - first + 1)) {
		return false;
	}
	float px = 0.0f, py = 0.0f;
	Project(at, px, py);
	py += static_cast<float>(anim.Class->YDrawOffset);
	float const z = Depth(at, LE::SPARK_NEAR) + static_cast<float>(zadjust);

	GpuCfxShape s;
	s.List = GPU_CFX_WORLD;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_BEAM;
	s.Time = now;
	s.R = LE::SPARK_R;
	s.G = LE::SPARK_G;
	s.B = LE::SPARK_B;
	s.A = LE::SPARK_A * (reduced ? LE::PULSE_REDUCED_A : 1.0f);
	s.P[1] = LE::SPARK_CORE_PX;
	s.P[2] = LE::SPARK_GLOW_PX;
	for (int i = first; i < last; i++) {
		EmpSparkle::Line const & l = EmpSparkle::LINES[i];
		float const y0 = 0.5f * static_cast<float>(l.Y0);
		float const y1 = 0.5f * static_cast<float>(l.Y1);
		GpuCfx_Line(s, px + 0.5f * static_cast<float>(l.X0), py + y0, px + 0.5f * static_cast<float>(l.X1), py + y1, 3.2f, 1.5f, z + y0, z + y1);
	}

	GpuCfxShape glow;
	glow.List = GPU_CFX_LIGHT;
	glow.Blend = GPU_CFX_SCREEN;
	glow.Kind = GPU_CFX_GLOW;
	glow.Time = now;
	glow.R = LE::SPARK_R;
	glow.G = LE::SPARK_G;
	glow.B = LE::SPARK_B;
	glow.A = ((last - first >= LE::SPARK_BOLT_LINES) ? LE::SPARK_LIGHT_A : LE::SPARK_LIGHT_A * 0.35f) * (reduced ? 0.5f : 1.0f);
	glow.P[1] = 1.4f;
	glow.Upright = true;
	GpuCfx_Box(glow, px, py, LE::SPARK_LIGHT_PX, LE::SPARK_LIGHT_PX, z);
	return true;
}

bool Render_Shock_Ring_Anim(AnimClass const & anim, Coord const & at, bool is_pod_ring, uint8_t sub, float u, float now)
{
	if (!GpuCfx_Can_Record(5)) {
		return false;
	}
	unsigned const id = static_cast<unsigned>(anim.ID);
	float const fade = 1.0f - u;
	float const spread = std::sqrt(std::clamp(u, 0.01f, 1.0f));
	if (is_pod_ring && sub == 0) {
		// PODRING sky atmosphere entry portal shockwave (behind any pod descending through it).
		float px = 0.0f, py = 0.0f;
		Project(at, px, py);
		Coord g = at;
		g.Z = Map.Get_Height_GL(at);
		float const z = std::min(Depth(at, -4.0f), Ground_Depth(g, 2.0f));
		GpuCfxShape ring;
		ring.List = GPU_CFX_LIGHT;
		ring.Blend = GPU_CFX_SCREEN;
		ring.Kind = GPU_CFX_RING;
		ring.Seed = ShaderFX::Hash(id, 17u);
		ring.Time = now;
		ring.R = 1.0f;
		ring.G = 0.72f;
		ring.B = 0.36f;
		ring.A = 0.86f * fade * Flash_Scale();
		ring.P[2] = 0.76f;
		ring.P[3] = 0.14f;
		float const rad = 42.0f * (0.25f + 0.75f * spread);
		GpuCfx_Box(ring, px + 0.5f, py + 0.5f, rad, rad * 0.58f, z);

		GpuCfxShape glow = ring;
		glow.Kind = GPU_CFX_GLOW;
		glow.R = 0.58f;
		glow.G = 0.86f;
		glow.B = 1.0f;
		glow.A = 0.55f * fade * Flash_Scale();
		glow.P[1] = 1.8f;
		GpuCfx_Box(glow, px + 0.5f, py + 0.5f, 24.0f, 15.0f, z);
		return true;
	}
	// Ground dust/rotor shock billows (DROPLAND, CARYLAND, CLDRNGSM/MD/L1/L2).
	float const max_rad = is_pod_ring ? (sub == 2 ? 46.0f : 38.0f) : (sub == 0 ? 24.0f : (sub == 1 ? 34.0f : 48.0f));
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	float gx = 0.0f, gy = 0.0f;
	Project(g, gx, gy);

	float sr = 0.0f, sg = 0.0f, sb = 0.0f;
	Soil_Colour(Snow_Ground(g), 1.0f, sr, sg, sb);
	float const ease = 1.0f - (1.0f - u) * (1.0f - u);
	float const rad = max_rad * (0.18f + 0.82f * ease);
	float const env = std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159265f);
	int const count = is_pod_ring ? 8 : (sub == 2 ? 8 : 6);
	for (int k = 0; k < count && _Puffs < LG::MAX_PUFFS; k++) {
		float const h0 = ShaderFX::Hash(id, 40u + static_cast<unsigned>(k));
		float const h1 = ShaderFX::Hash(id, 60u + static_cast<unsigned>(k));
		float const h2 = ShaderFX::Hash(id, 80u + static_cast<unsigned>(k));
		float const ang = (static_cast<float>(k) + 0.15f + 0.70f * h0) * (6.2831853f / static_cast<float>(count));
		float const dist_px = rad * (0.55f + 0.45f * h1);
		float const px = gx + std::cos(ang) * dist_px;
		float const py = gy + std::sin(ang) * dist_px * 0.5f - (4.5f + 5.0f * h2) * ease;
		float const shade = 0.85f + 0.24f * h2;
		GpuCfxShape p;
		p.List = GPU_CFX_WORLD;
		p.Blend = GPU_CFX_ALPHA;
		p.Kind = GPU_CFX_PUFF;
		p.Seed = ShaderFX::Hash(id, 100u + static_cast<unsigned>(k));
		p.Age = u;
		p.Time = now;
		p.R = std::min(1.0f, sr * shade);
		p.G = std::min(1.0f, sg * shade);
		p.B = std::min(1.0f, sb * shade);
		p.A = (0.38f + 0.14f * h1) * env;
		p.P[0] = (is_pod_ring ? 9.5f : 7.5f + 2.2f * static_cast<float>(sub)) * (0.55f + 0.60f * ease) * (0.85f + 0.30f * h0);
		p.P[2] = 0.68f;
		p.Upright = false;
		GpuCfx_Box(p, px + 0.5f, py + 0.5f, p.P[0], p.P[0] * 0.76f, Ground_Depth(g, 2.0f));
		_Puffs++;
	}
	return true;
}

bool Render_Drop_Landing_Anim(AnimClass const & anim, Coord const & at, uint8_t is_exp, float u, float now)
{
	if (!GpuCfx_Can_Record(1)) {
		return false;
	}
	unsigned const id = static_cast<unsigned>(anim.ID);
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);

	// Ground crater scorch & residual blast mark.
	float const scorch_fade = is_exp ? (1.0f - u) : std::clamp(1.2f - u, 0.0f, 1.0f);
	Ion_Ground_Shape(g, GPU_CFX_GROUND, GPU_CFX_STAIN, 0.03f, 0.025f, 0.02f, 0.52f * scorch_fade, 24.0f, 0.75f, 0.0f, ShaderFX::Hash(id, 11u), now);

	// Avoid duplicating dust billows when Draw_Drop_Pods is already driving an active touchdown entry here.
	bool has_active_landing = false;
	for (int i = 0; i < POD_LANDINGS_MAX; i++) {
		PodLanding const & e = _PodLandings[i];
		if (!e.Used) continue;
		long long const dx = static_cast<long long>(e.At.X - g.X);
		long long const dy = static_cast<long long>(e.At.Y - g.Y);
		if (dx * dx + dy * dy <= 192LL * 192LL) {
			has_active_landing = true;
			break;
		}
	}
	if (!has_active_landing && GpuCfx_Can_Record(16)) {
		float const flare_u = std::clamp(u * (is_exp ? 1.0f : 2.5f), 0.0f, 1.0f);
		if (flare_u < 0.99f) {
			Emit_Drop_Dust_Plume(g, id, flare_u, now, true, true);
		}
	}
	return true;
}

bool Render_Blue_Tiberium_Fireball_Anim(AnimClass const & anim, Coord const & at, int zadjust, float base_diam, float mark_scale, bool harvester, float u, float now)
{
	if (!GpuCfx_Can_Record(18)) {
		return false;
	}
	unsigned const id = static_cast<unsigned>(anim.ID);
	float const scale_mult = std::clamp(mark_scale, 0.95f, harvester ? 1.85f : 1.40f);
	float const diam = std::max(28.0f, base_diam * (harvester ? (0.95f + 0.38f * scale_mult) : (0.92f + 0.22f * scale_mult)));
	float const rad = diam * 0.58f;
	float const k = std::clamp(diam / 48.0f, 0.65f, 2.25f);
	float const flash = Flash_Scale();
	float px = 0.0f, py = 0.0f;
	Project(at, px, py);
	float const origin_y = py;
	py += (anim.Class != nullptr) ? static_cast<float>(anim.Class->YDrawOffset) : 0.0f;
	float const z_fire = Depth(at, 10.0f) + static_cast<float>(zadjust);

	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	bool const near_ground = (at.Z - g.Z) < 2 * LEVEL_LEPTON_H;
	bool const water = near_ground && Map.In_Radar(g.As_Cell()) && (Map[g.As_Cell()].Land_Type() == LAND_WATER || Map[g.As_Cell()].Is_Tile_With_Water());
	if (near_ground && !water) {
		Ion_Ground_Shape(g, GPU_CFX_GROUND, GPU_CFX_STAIN, 0.03f, 0.07f, 0.13f, 0.50f * (1.0f - u * 0.80f), rad * 1.12f, 0.78f, 0.0f, ShaderFX::Hash(id, 7u), now);
		Ground_Shape(g, GPU_CFX_LIGHT, GPU_CFX_SCREEN, GPU_CFX_GLOW, 0.16f, 0.74f, 1.0f,
			0.30f * (1.0f - u) * (1.0f - u) * flash, rad * (harvester ? 1.45f : 1.20f), 0.0f, 0.0f, ShaderFX::Hash(id, 11u), now);
		if (u < 0.80f) {
			float const du = u / 0.80f;
			float const ease = 1.0f - (1.0f - du) * (1.0f - du);
			float sr = 0.0f, sg = 0.0f, sb = 0.0f;
			Soil_Colour(Snow_Ground(g), 1.0f, sr, sg, sb);
			int const dust_n = harvester ? 7 : 5;
			float const jet_base = ShaderFX::Hash(id, 27u) * 6.2831853f;
			float gx = 0.0f, gy = 0.0f;
			Project(g, gx, gy);
			for (int d = 0; d < dust_n && _Puffs < LG::MAX_PUFFS; d++) {
				float const h0 = ShaderFX::Hash(id, 30u + static_cast<unsigned>(d));
				float const h1 = ShaderFX::Hash(id, 45u + static_cast<unsigned>(d));
				float const jet_axis = jet_base + static_cast<float>(d % 3) * 1.92f;
				float const ang = jet_axis + (h0 - 0.5f) * 1.05f;
				float const dist = rad * (0.40f + 0.95f * ease) * (0.65f + 0.65f * h1);
				GpuCfxShape dp;
				dp.List = GPU_CFX_WORLD;
				dp.Blend = GPU_CFX_ALPHA;
				dp.Kind = GPU_CFX_PUFF;
				dp.Seed = h1;
				dp.Age = du;
				dp.Time = now;
				dp.R = sr * 0.72f + 0.08f;
				dp.G = sg * 0.72f + 0.22f;
				dp.B = sb * 0.72f + 0.34f;
				dp.A = 0.44f * (1.0f - du) * std::min(1.0f, du * 5.0f + 0.25f);
				dp.P[0] = (8.0f + 5.5f * k) * (0.6f + 0.55f * ease);
				dp.P[2] = 0.68f;
				dp.P[3] = 0.0f;
				dp.Upright = false;
				GpuCfx_Box(dp, gx + std::cos(ang) * dist + 0.5f, gy + std::sin(ang) * dist * 0.5f - 5.0f * ease + 0.5f, dp.P[0], dp.P[0] * 0.78f, Ground_Depth(g, 2.0f));
				_Puffs++;
			}
		}
	}

	// Volumetric Blue Tiberium crystalline plasma fireball (fs_cfx.sc GPU_CFX_BLAST mode p2 = 3).
	GpuCfxShape blast;
	blast.List = GPU_CFX_WORLD;
	blast.Blend = GPU_CFX_ALPHA;
	blast.Kind = GPU_CFX_BLAST;
	blast.Seed = ShaderFX::Hash(id, 13u);
	blast.Age = u;
	blast.Time = now;
	blast.R = 1.0f;
	blast.G = 1.0f;
	blast.B = 1.0f;
	blast.A = 0.97f;
	blast.P[0] = rad;
	blast.P[2] = 3.0f;
	blast.P[3] = flash * (harvester ? 1.15f : 0.95f);
	blast.Upright = false;
	{
		float const bcy = py - rad * 0.16f + 0.5f;
		float const bry = rad * 1.12f;
		float z_top = 0.0f, z_bot = 0.0f;
		BuildingCover::Blast_Box_Depths(origin_y, bcy, bry, z_fire, z_top, z_bot);
		GpuCfx_Box_Depths(blast, px + 0.5f, bcy, rad * 1.22f, bry, z_top, z_bot);
	}

	// Tight diamond-cyan ignition flash + crystal diffraction star without washing out the multi-lobe plasma billows.
	if (u < 0.36f) {
		float const fu = u / 0.36f;
		GpuCfxShape glow;
		glow.List = GPU_CFX_LIGHT;
		glow.Blend = GPU_CFX_SCREEN;
		glow.Kind = GPU_CFX_GLOW;
		glow.Time = now;
		glow.R = 0.28f - 0.14f * fu;
		glow.G = 0.84f - 0.22f * fu;
		glow.B = 1.0f;
		glow.A = 0.56f * (1.0f - fu) * (1.0f - fu) * flash;
		glow.P[1] = 2.4f;
		{
			float const gcy = py - rad * 0.08f + 0.5f;
			float const gry = rad * 0.62f;
			Covered_Box(glow, at, origin_y, px + 0.5f, gcy, rad * (0.72f + 0.34f * fu), gry, z_fire - 1.0f);
		}

		if (u < 0.26f && GpuCfx_Can_Record(1)) {
			float const gu = u / 0.26f;
			GpuCfxShape glint;
			glint.List = GPU_CFX_LIGHT;
			glint.Blend = GPU_CFX_SCREEN;
			glint.Kind = GPU_CFX_GLINT;
			glint.Seed = ShaderFX::Hash(id, 19u);
			glint.Age = 1.0f - gu;
			glint.Time = now;
			glint.R = 0.58f;
			glint.G = 0.92f;
			glint.B = 1.0f;
			glint.A = 0.78f * (1.0f - gu) * flash;
			glint.P[0] = 4.8f;
			glint.P[1] = ShaderFX::Hash(id, 23u) * 3.14159f;
			float const gr = rad * (harvester ? 1.05f : 0.84f);
			float const gcy = py - rad * 0.10f + 0.5f;
			Covered_Box(glint, at, origin_y, px + 0.5f, gcy, gr, gr * 0.85f, z_fire - 1.5f);
		}
	}

	// Snapping electric blue plasma discharge arcs cracking out of the crystal blast core.
	if (u < 0.44f && _Beams < LB::MAX_BEAMS - 4) {
		float const au = u / 0.44f;
		unsigned const step = static_cast<unsigned>(now * 22.0f);
		int const arcs = harvester ? 5 : 3;
		float const arc_y = py - rad * 0.12f;
		float const arc_z = BuildingCover::Shifted_Depth(z_fire - 1.2f, origin_y, arc_y);
		for (int a_i = 0; a_i < arcs; a_i++) {
			float const ang = ShaderFX::Hash(id ^ step, 160u + static_cast<unsigned>(a_i)) * 6.2831853f;
			float const reach = rad * (0.75f + 0.70f * ShaderFX::Hash(id ^ step, 180u + static_cast<unsigned>(a_i)));
			Emp_Arc(px, arc_y,
				px + std::cos(ang) * reach,
				arc_y + std::sin(ang) * reach * 0.68f,
				arc_z, id + static_cast<unsigned>(a_i) * 97u, now,
				LE::ARC_A * (1.0f - au * 0.75f) * flash);
		}
	}

	// Ionized blue-tinted crystal vapor billows rising above large blasts.
	if (diam >= 42.0f) {
		int const plumes = harvester ? 4 : ((diam >= 68.0f) ? 3 : 2);
		for (int p_i = 0; p_i < plumes && _Puffs < LG::MAX_PUFFS; p_i++) {
			float const h0 = ShaderFX::Hash(id, 70u + static_cast<unsigned>(p_i));
			float const h1 = ShaderFX::Hash(id, 85u + static_cast<unsigned>(p_i));
			float const ang = h0 * 6.2831853f;
			float const off_x = std::cos(ang) * rad * (0.26f + 0.38f * u);
			float const rise_y = rad * (0.26f + 0.60f * u) * (0.8f + 0.4f * h1);
			GpuCfxShape sp;
			sp.List = GPU_CFX_WORLD;
			sp.Blend = GPU_CFX_ALPHA;
			sp.Kind = GPU_CFX_PUFF;
			sp.Seed = h0;
			sp.Age = u;
			sp.Time = now;
			sp.R = 0.16f;
			sp.G = 0.25f;
			sp.B = 0.36f;
			sp.A = 0.50f * std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159265f);
			sp.P[0] = rad * (0.40f + 0.40f * u);
			sp.P[2] = 0.72f;
			sp.P[3] = 0.0f;
			sp.Upright = false;
			float const spy = py - rise_y + 0.5f;
			float z_top = 0.0f, z_bot = 0.0f;
			BuildingCover::Blast_Box_Depths(origin_y, spy, sp.P[0] * 0.88f, z_fire - 0.5f, z_top, z_bot);
			GpuCfx_Box_Depths(sp, px + off_x + 0.5f, spy, sp.P[0], sp.P[0] * 0.88f, z_top, z_bot);
			_Puffs++;
		}
	}

	// Refractive faceted NeonBlue crystal shards (GPU_CFX_SHARD) flying outward in irregular directional sprays.
	if (u < 0.92f) {
		float const eu = u / 0.92f;
		int const shards = harvester ? 12 : ((diam >= 56.0f) ? 8 : 5);
		float const spray_base = ShaderFX::Hash(id, 105u) * 6.2831853f;
		for (int s_i = 0; s_i < shards && _Tracers < LG::MAX_TRACERS && GpuCfx_Can_Record(2); s_i++) {
			float const h0 = ShaderFX::Hash(id, 110u + static_cast<unsigned>(s_i));
			float const h1 = ShaderFX::Hash(id, 130u + static_cast<unsigned>(s_i));
			float const cluster_ang = spray_base + static_cast<float>(s_i % 3) * 1.88f;
			float const ang = cluster_ang + (h0 - 0.5f) * 1.35f;
			float const spd = rad * (0.85f + 1.55f * h1);
			float const arc_h = rad * (0.55f + 0.45f * h0);
			float const ex = px + std::cos(ang) * spd * eu;
			float const ey = py + std::sin(ang) * spd * 0.55f * eu - arc_h * (4.0f * eu * (1.0f - eu));
			float const vx = std::cos(ang) * spd;
			float const vy = std::sin(ang) * spd * 0.55f - arc_h * 4.0f * (1.0f - 2.0f * eu);
			float const vlen = std::max(0.5f, std::sqrt(vx * vx + vy * vy));
			float const tdx = -vx / vlen;
			float const tdy = -vy / vlen;
			float const slen = (7.0f + 5.0f * h1) * std::min(k, 1.5f) * (1.0f - 0.35f * eu);
			float const shw = (1.5f + 0.9f * h0) * std::min(k, 1.4f);

			GpuCfxShape sh;
			sh.List = GPU_CFX_LIGHT;
			sh.Blend = GPU_CFX_SCREEN;
			sh.Kind = GPU_CFX_SHARD;
			sh.Seed = h1;
			sh.Time = now;
			sh.R = 0.22f;
			sh.G = 0.80f;
			sh.B = 1.0f;
			sh.A = 0.95f * (1.0f - eu * eu) * flash;
			sh.P[0] = slen;
			sh.P[1] = shw;
			float const sz = BuildingCover::Shifted_Depth(z_fire - 1.2f, origin_y, ey);
			GpuCfx_Oriented(sh, ex, ey, tdx, tdy, -shw * 1.6f, slen + 1.5f, shw * 1.8f, sz, sz);
			_Tracers++;
		}
	}
	return true;
}

bool Render_Explosion_Fireball_Anim(AnimClass const & anim, Coord const & at, int zadjust, uint8_t tier_px, float u, float now)
{
	float blue_scale = 1.0f;
	bool blue_harv = false;
	bool const is_chain_blue = (anim.Class != nullptr && anim.Class->IsTiberiumChainReaction && Tiberium_Cell_Species(at) == 1);
	if (is_chain_blue || Find_Blue_Tiberium_Mark(at, blue_scale, blue_harv)) {
		return Render_Blue_Tiberium_Fireball_Anim(anim, at, zadjust, static_cast<float>(tier_px), blue_scale, blue_harv, u, now);
	}
	if (!GpuCfx_Can_Record(13)) {
		return false;
	}
	unsigned const id = static_cast<unsigned>(anim.ID);
	float const diam = std::max(20.0f, static_cast<float>(tier_px));
	float const rad = diam * 0.56f;
	float const k = std::clamp(diam / 50.0f, 0.55f, 1.85f);
	float const flash = Flash_Scale();
	float px = 0.0f, py = 0.0f;
	Project(at, px, py);
	float const origin_y = py;
	py += (anim.Class != nullptr) ? static_cast<float>(anim.Class->YDrawOffset) : 0.0f;
	float const z_fire = Depth(at, 10.0f) + static_cast<float>(zadjust);

	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	bool const near_ground = (at.Z - g.Z) < 2 * LEVEL_LEPTON_H;
	bool const water = near_ground && Map.In_Radar(g.As_Cell()) && (Map[g.As_Cell()].Land_Type() == LAND_WATER || Map[g.As_Cell()].Is_Tile_With_Water());
	if (near_ground && !water) {
		Ion_Ground_Shape(g, GPU_CFX_GROUND, GPU_CFX_STAIN, 0.03f, 0.025f, 0.02f, 0.44f * (1.0f - u * 0.85f), rad * 0.95f, 0.78f, 0.0f, ShaderFX::Hash(id, 7u), now);
		if (u < 0.75f) {
			float const du = u / 0.75f;
			float const ease = 1.0f - (1.0f - du) * (1.0f - du);
			float sr = 0.0f, sg = 0.0f, sb = 0.0f;
			Soil_Colour(Snow_Ground(g), 1.0f, sr, sg, sb);
			int const dust_n = (diam >= 58.0f) ? 4 : 3;
			for (int d = 0; d < dust_n && _Puffs < LG::MAX_PUFFS; d++) {
				float const h0 = ShaderFX::Hash(id, 30u + static_cast<unsigned>(d));
				float const h1 = ShaderFX::Hash(id, 45u + static_cast<unsigned>(d));
				float const ang = (static_cast<float>(d) + 0.2f + 0.6f * h0) * (6.2831853f / static_cast<float>(dust_n));
				float const dist = rad * (0.45f + 0.65f * ease) * (0.8f + 0.4f * h1);
				float gx = 0.0f, gy = 0.0f;
				Project(g, gx, gy);
				GpuCfxShape dp;
				dp.List = GPU_CFX_WORLD;
				dp.Blend = GPU_CFX_ALPHA;
				dp.Kind = GPU_CFX_PUFF;
				dp.Seed = h1;
				dp.Age = du;
				dp.Time = now;
				dp.R = sr;
				dp.G = sg;
				dp.B = sb;
				dp.A = 0.38f * (1.0f - du) * std::min(1.0f, du * 5.0f + 0.2f);
				dp.P[0] = (7.5f + 5.0f * k) * (0.6f + 0.5f * ease);
				dp.P[2] = 0.66f;
				dp.P[3] = (1.0f - du) * 0.55f * flash;
				dp.Upright = false;
				GpuCfx_Box(dp, gx + std::cos(ang) * dist + 0.5f, gy + std::sin(ang) * dist * 0.5f - 4.0f * ease + 0.5f, dp.P[0], dp.P[0] * 0.78f, Ground_Depth(g, 2.0f));
				_Puffs++;
			}
		}
	}

	// The fire and the smoke it turns into. The world's grade would paint the fire blue and green at night: it keeps its hue here, and the
	// light the grade takes from it comes back over the graded picture.
	float grade[3];
	GpuPost_World_Grade(grade);
	float const least = std::min({ grade[0], grade[1], grade[2] });
	GpuCfxShape blast;
	blast.List = GPU_CFX_WORLD;
	blast.Blend = GPU_CFX_ALPHA;
	blast.Kind = GPU_CFX_BLAST;
	blast.Seed = ShaderFX::Hash(id, 13u);
	blast.Age = u;
	blast.Time = now;
	blast.R = least / grade[0];
	blast.G = least / grade[1];
	blast.B = least / grade[2];
	blast.A = 0.98f;
	blast.P[0] = rad;
	blast.P[1] = std::max(0.0f, static_cast<float>(at.Z - g.Z) * (LEVEL_PIXEL_H_1 / 0.8660254f) / static_cast<float>(LEVEL_LEPTON_H) / rad);
	blast.P[2] = 0.0f;
	blast.P[3] = flash;
	// The picture plane through the impact holds the impact's key all over: the ball's rays end at the scene as seen from it.
	auto draw_ball = [&]() {
		float const middle = py - rad * 0.14f + 0.5f;
		float const half = rad * 1.08f;
		GpuCfx_Box_Depths(blast, px + 0.5f, middle, rad * 1.18f, half,
			BuildingCover::Shifted_Depth(z_fire, origin_y, middle - half), BuildingCover::Shifted_Depth(z_fire, origin_y, middle + half));
	};
	draw_ball();
	if (least < 0.9f) {
		blast.List = GPU_CFX_LIGHT;
		blast.Blend = GPU_CFX_SCREEN;
		blast.R = blast.G = blast.B = 1.0f;
		blast.A = std::min(1.0f, (1.0f - least) * 1.3f);
		blast.P[2] = 4.0f;
		draw_ball();
	}

	// Hot early additive flash core.
	if (u < 0.45f) {
		float const fu = u / 0.45f;
		GpuCfxShape glow;
		glow.List = GPU_CFX_LIGHT;
		glow.Blend = GPU_CFX_SCREEN;
		glow.Kind = GPU_CFX_GLOW;
		glow.Time = now;
		glow.R = 1.0f;
		glow.G = 0.80f - 0.30f * fu;
		glow.B = 0.45f - 0.30f * fu;
		glow.A = 0.85f * (1.0f - fu) * (1.0f - fu) * flash;
		glow.P[1] = 2.2f;
		Covered_Box(glow, at, origin_y, px + 0.5f, py + 0.5f, rad * (0.75f + 0.45f * fu), rad * 0.70f, z_fire - 1.0f);
	}

	// Flying glowing embers arcing outward.
	if (u < 0.85f) {
		float const eu = u / 0.85f;
		int const embers = (diam >= 65.0f) ? 6 : 4;
		for (int e_i = 0; e_i < embers && _Tracers < LG::MAX_TRACERS; e_i++) {
			float const h0 = ShaderFX::Hash(id, 110u + static_cast<unsigned>(e_i));
			float const h1 = ShaderFX::Hash(id, 130u + static_cast<unsigned>(e_i));
			float const ang = (static_cast<float>(e_i) + 0.15f + 0.70f * h0) * (6.2831853f / static_cast<float>(embers));
			float const spd = rad * (0.95f + 0.90f * h1);
			float const ex = px + std::cos(ang) * spd * eu;
			float const ey = py + std::sin(ang) * spd * 0.55f * eu - rad * 0.45f * (4.0f * eu * (1.0f - eu));
			GpuCfxShape m;
			m.List = GPU_CFX_LIGHT;
			m.Blend = GPU_CFX_SCREEN;
			m.Kind = GPU_CFX_MOTE;
			m.Seed = h1;
			m.Time = now;
			m.R = 1.0f;
			m.G = 0.68f - 0.32f * eu;
			m.B = 0.22f - 0.16f * eu;
			m.A = 0.90f * (1.0f - eu * eu) * flash;
			m.P[0] = 0.35f;
			m.P[1] = 1.0f;
			m.P[2] = 1.0f;
			float const mr = 1.6f + 0.8f * k * (1.0f - 0.5f * eu);
			GpuCfx_Box(m, ex + 0.5f, ey + 0.5f, mr, mr, BuildingCover::Shifted_Depth(z_fire - 1.0f, origin_y, ey));
			_Tracers++;
		}
	}
	return true;
}

bool Render_Explosion_Smoke_Puff_Anim(AnimClass const & anim, Coord const & at, int zadjust, uint8_t sub, float u, float now)
{
	bool const dirt_style = (sub & 0x80u) != 0;
	if (!dirt_style) {
		float blue_scale = 1.0f;
		bool blue_harv = false;
		if (Find_Blue_Tiberium_Mark(at, blue_scale, blue_harv)) {
			return Render_Blue_Tiberium_Fireball_Anim(anim, at, zadjust, static_cast<float>(sub & 0x7Fu), blue_scale, blue_harv, u, now);
		}
	}
	if (!GpuCfx_Can_Record(9)) {
		return false;
	}
	float const diam = std::max(16.0f, static_cast<float>(sub & 0x7Fu));
	float const rad = diam * 0.56f;
	float const k = std::clamp(diam / 42.0f, 0.55f, 1.55f);
	float const flash = Flash_Scale();
	unsigned const id = static_cast<unsigned>(anim.ID);
	float px = 0.0f, py = 0.0f;
	Project(at, px, py);
	float const origin_y = py;
	py += (anim.Class != nullptr) ? static_cast<float>(anim.Class->YDrawOffset) : 0.0f;
	float const z_burst = Depth(at, 8.0f) + static_cast<float>(zadjust);

	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	bool const near_ground = (at.Z - g.Z) < 2 * LEVEL_LEPTON_H;
	float sr = 0.42f, sg = 0.41f, sb = 0.40f;
	if (near_ground || dirt_style) {
		Soil_Colour(Snow_Ground(g), 1.0f, sr, sg, sb);
	}

	// Brief ground scorch for concussive artillery / HE bursts.
	if (near_ground && Map.In_Radar(g.As_Cell()) && Map[g.As_Cell()].Land_Type() != LAND_WATER) {
		Ion_Ground_Shape(g, GPU_CFX_GROUND, GPU_CFX_STAIN, 0.03f, 0.025f, 0.02f, 0.36f * (1.0f - u * 0.85f), rad * 0.85f, 0.78f, 0.0f, ShaderFX::Hash(id, 5u), now);
	}

	// Main concussive billowing smoke/dirt burst (covers Juggernaut ARTYHE, XGRY*, S_TUMU*, S_BANG*, DIRTEXPL).
	GpuCfxShape burst;
	burst.List = GPU_CFX_WORLD;
	burst.Blend = GPU_CFX_ALPHA;
	burst.Kind = GPU_CFX_BLAST;
	burst.Seed = ShaderFX::Hash(id, 17u);
	burst.Age = u;
	burst.Time = now;
	if (dirt_style) {
		burst.R = sr;
		burst.G = sg;
		burst.B = sb;
	} else {
		float const soil_mix = near_ground ? 0.32f : 0.0f;
		burst.R = 0.34f + (sr - 0.34f) * soil_mix;
		burst.G = 0.34f + (sg - 0.34f) * soil_mix;
		burst.B = 0.36f + (sb - 0.36f) * soil_mix;
	}
	burst.A = 0.90f;
	burst.P[0] = rad;
	burst.P[2] = 1.0f;
	burst.P[3] = dirt_style ? (0.35f * flash) : (0.75f * flash);
	burst.Upright = false;
	{
		float const bcy = py - rad * 0.14f + 0.5f;
		float const bry = rad * 1.05f;
		float z_top = 0.0f, z_bot = 0.0f;
		BuildingCover::Blast_Box_Depths(origin_y, bcy, bry, z_burst, z_top, z_bot);
		GpuCfx_Box_Depths(burst, px + 0.5f, bcy, rad * 1.15f, bry, z_top, z_bot);
	}

	// Brief concussive flash at the center early in the burst.
	if (!dirt_style && u < 0.28f) {
		float const fu = u / 0.28f;
		GpuCfxShape glow;
		glow.List = GPU_CFX_LIGHT;
		glow.Blend = GPU_CFX_SCREEN;
		glow.Kind = GPU_CFX_GLOW;
		glow.Time = now;
		glow.R = 1.0f;
		glow.G = 0.74f;
		glow.B = 0.34f;
		glow.A = 0.72f * (1.0f - fu) * (1.0f - fu) * flash;
		glow.P[1] = 2.4f;
		Covered_Box(glow, at, origin_y, px + 0.5f, py + 0.5f, rad * 0.65f, rad * 0.52f, z_burst - 1.0f);
	}

	// Surrounding outward-surging smoke & dust billows.
	float const ease = 1.0f - (1.0f - u) * (1.0f - u);
	float const puff_env = std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159265f);
	for (int p_i = 0; p_i < 4 && _Puffs < LG::MAX_PUFFS; p_i++) {
		float const h0 = ShaderFX::Hash(id, 40u + static_cast<unsigned>(p_i));
		float const h1 = ShaderFX::Hash(id, 55u + static_cast<unsigned>(p_i));
		float const ang = (static_cast<float>(p_i) + 0.2f + 0.6f * h0) * (6.2831853f / 4.0f);
		float const dist = rad * (0.28f + 0.65f * ease) * (0.8f + 0.4f * h1);
		float const rise = rad * 0.32f * ease * (0.7f + 0.5f * h0);
		GpuCfxShape p;
		p.List = GPU_CFX_WORLD;
		p.Blend = GPU_CFX_ALPHA;
		p.Kind = GPU_CFX_PUFF;
		p.Seed = h1;
		p.Age = u;
		p.Time = now;
		p.R = dirt_style ? sr : (0.38f + (sr - 0.38f) * 0.25f);
		p.G = dirt_style ? sg : (0.38f + (sg - 0.38f) * 0.25f);
		p.B = dirt_style ? sb : (0.40f + (sb - 0.40f) * 0.25f);
		p.A = 0.46f * puff_env;
		p.P[0] = (6.5f + 4.5f * k) * (0.55f + 0.60f * ease);
		p.P[2] = 0.68f;
		p.P[3] = (!dirt_style && u < 0.25f) ? ((1.0f - u / 0.25f) * 0.60f * flash) : 0.0f;
		p.Upright = false;
		float const pcy = py + std::sin(ang) * dist * 0.52f - rise + 0.5f;
		float z_top = 0.0f, z_bot = 0.0f;
		BuildingCover::Blast_Box_Depths(origin_y, pcy, p.P[0] * 0.80f, z_burst - 0.5f, z_top, z_bot);
		GpuCfx_Box_Depths(p, px + std::cos(ang) * dist + 0.5f, pcy, p.P[0], p.P[0] * 0.80f, z_top, z_bot);
		_Puffs++;
	}

	// Flung debris / hot sparks early in the detonation.
	if (u < 0.50f) {
		float const tu = u / 0.50f;
		for (int t_i = 0; t_i < 3 && _Tracers < LG::MAX_TRACERS; t_i++) {
			float const h0 = ShaderFX::Hash(id, 90u + static_cast<unsigned>(t_i));
			float const h1 = ShaderFX::Hash(id, 105u + static_cast<unsigned>(t_i));
			float const ang = (static_cast<float>(t_i) + 0.2f + 0.6f * h0) * (6.2831853f / 3.0f);
			float const spd = rad * (0.75f + 0.80f * h1);
			float const sx0 = px + std::cos(ang) * spd * tu;
			float const sy0 = py + std::sin(ang) * spd * 0.5f * tu - rad * 0.35f * (4.0f * tu * (1.0f - tu));
			float const sx1 = sx0 + std::cos(ang) * 4.5f;
			float const sy1 = sy0 + std::sin(ang) * 2.25f - 2.0f * (1.0f - 2.0f * tu);
			GpuCfxShape tr;
			tr.List = GPU_CFX_LIGHT;
			tr.Blend = GPU_CFX_SCREEN;
			tr.Kind = GPU_CFX_TRACER;
			tr.Time = now;
			tr.R = 1.0f;
			tr.G = 0.72f;
			tr.B = 0.32f;
			tr.A = 0.75f * (1.0f - tu) * flash;
			tr.P[1] = 0.85f;
			GpuCfx_Line(tr, sx0, sy0, sx1, sy1, 2.4f, 0.8f,
				BuildingCover::Shifted_Depth(z_burst - 1.0f, origin_y, sy0),
				BuildingCover::Shifted_Depth(z_burst - 1.0f, origin_y, sy1));
			_Tracers++;
		}
	}
	return true;
}

bool Render_Explosion_Spark_Anim(AnimClass const & anim, Coord const & at, int zadjust, uint8_t tier_px, float u, float now)
{
	if (!GpuCfx_Can_Record(8)) {
		return false;
	}
	float const diam = std::max(16.0f, static_cast<float>(tier_px));
	float const scale = std::clamp(diam / 26.0f, 0.65f, 1.85f);
	float const flash = Flash_Scale();
	unsigned const id = static_cast<unsigned>(anim.ID);
	float px = 0.0f, py = 0.0f;
	Project(at, px, py);
	float const origin_y = py;
	py += (anim.Class != nullptr) ? static_cast<float>(anim.Class->YDrawOffset) : 0.0f;
	float const z = Depth(at, 10.0f) + static_cast<float>(zadjust);

	// Crisp kinetic impact flash.
	if (u < 0.42f) {
		float const fu = u / 0.42f;
		GpuCfxShape glow;
		glow.List = GPU_CFX_LIGHT;
		glow.Blend = GPU_CFX_SCREEN;
		glow.Kind = GPU_CFX_GLOW;
		glow.Time = now;
		glow.R = 1.0f;
		glow.G = 0.86f - 0.25f * fu;
		glow.B = 0.55f - 0.35f * fu;
		glow.A = 0.92f * (1.0f - fu) * (1.0f - fu) * flash;
		glow.P[1] = 3.4f;
		Covered_Box(glow, at, origin_y, px + 0.5f, py + 0.5f, 9.5f * scale, 8.0f * scale, z - 1.0f);
	}

	// Velocity-stretched AP sparks spraying outward.
	if (u < 0.72f) {
		float const su = u / 0.72f;
		int const sparks = (diam >= 36.0f) ? 6 : 4;
		for (int s_i = 0; s_i < sparks && _Tracers < LG::MAX_TRACERS; s_i++) {
			float const h0 = ShaderFX::Hash(id, 20u + static_cast<unsigned>(s_i));
			float const h1 = ShaderFX::Hash(id, 35u + static_cast<unsigned>(s_i));
			float const ang = (static_cast<float>(s_i) + 0.15f + 0.70f * h0) * (6.2831853f / static_cast<float>(sparks));
			float const spd = (12.0f + 16.0f * h1) * scale;
			float const d0 = spd * su * 0.72f;
			float const d1 = d0 + (4.5f + 3.5f * h1) * scale * (1.0f - 0.5f * su);
			float const sy0 = py + std::sin(ang) * d0 * 0.68f - 4.0f * su * (1.0f - su);
			float const sy1 = py + std::sin(ang) * d1 * 0.68f - 4.0f * su * (1.0f - su);
			GpuCfxShape tr;
			tr.List = GPU_CFX_LIGHT;
			tr.Blend = GPU_CFX_SCREEN;
			tr.Kind = GPU_CFX_TRACER;
			tr.Time = now;
			tr.R = 1.0f;
			tr.G = 0.84f - 0.22f * su;
			tr.B = 0.46f - 0.30f * su;
			tr.A = 0.94f * (1.0f - su) * flash;
			tr.P[1] = 0.85f * std::min(scale, 1.35f);
			GpuCfx_Line(tr,
				px + std::cos(ang) * d0, sy0,
				px + std::cos(ang) * d1, sy1,
				2.6f, 0.9f,
				BuildingCover::Shifted_Depth(z - 1.0f, origin_y, sy0),
				BuildingCover::Shifted_Depth(z - 1.0f, origin_y, sy1));
			_Tracers++;
		}
	}

	// Dark kinetic soot wisp rising off the hit.
	int const wisps = (diam >= 36.0f) ? 2 : 1;
	for (int w_i = 0; w_i < wisps && _Puffs < LG::MAX_PUFFS; w_i++) {
		float const h0 = ShaderFX::Hash(id, 60u + static_cast<unsigned>(w_i));
		GpuCfxShape p;
		p.List = GPU_CFX_WORLD;
		p.Blend = GPU_CFX_ALPHA;
		p.Kind = GPU_CFX_PUFF;
		p.Seed = h0;
		p.Age = u;
		p.Time = now;
		p.R = 0.26f;
		p.G = 0.26f;
		p.B = 0.28f;
		p.A = 0.40f * std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159265f);
		p.P[0] = (5.5f + 2.5f * static_cast<float>(w_i)) * scale * (0.65f + 0.55f * u);
		p.P[2] = 0.70f;
		p.Upright = false;
		float const wcy = py - (5.0f + 6.0f * h0) * scale * u + 0.5f;
		float z_top = 0.0f, z_bot = 0.0f;
		BuildingCover::Blast_Box_Depths(origin_y, wcy, p.P[0] * 0.82f, z, z_top, z_bot);
		GpuCfx_Box_Depths(p, px + (h0 - 0.5f) * 7.0f * scale + 0.5f, wcy, p.P[0], p.P[0] * 0.82f, z_top, z_bot);
		_Puffs++;
	}
	return true;
}

bool Render_Chem_Splash_Anim(AnimClass const & anim, Coord const & at, int zadjust, float u, float now)
{
	if (!GpuCfx_Can_Record(6)) {
		return false;
	}
	unsigned const id = static_cast<unsigned>(anim.ID);
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	float gx = 0.0f, gy = 0.0f;
	Project(g, gx, gy);

	// Toxic-lime ground splatter stain.
	Ion_Ground_Shape(g, GPU_CFX_GROUND, GPU_CFX_STAIN, 0.16f, 0.78f, 0.12f, 0.48f * (1.0f - u * 0.75f), 20.0f * (0.65f + 0.40f * std::sqrt(std::max(u, 0.02f))), 0.80f, 0.0f, ShaderFX::Hash(id, 13u), now);

	// Upright procedural toxic-lime droplet crown & acid splash jets.
	GpuCfxShape splash;
	splash.List = GPU_CFX_WORLD;
	splash.Blend = GPU_CFX_ALPHA;
	splash.Kind = GPU_CFX_BLAST;
	splash.Seed = ShaderFX::Hash(id, 29u);
	splash.Age = u;
	splash.Time = now;
	splash.R = 0.24f;
	splash.G = 0.92f;
	splash.B = 0.20f;
	splash.A = 0.92f;
	splash.P[0] = 1.0f;
	splash.P[2] = 2.0f;
	splash.Upright = true;
	GpuCfx_Upright(splash, gx + 0.5f, gy + 2.0f, 20.0f, 30.0f, Depth(at, 8.0f) + static_cast<float>(zadjust));

	// Billowing toxic-lime mist puffs.
	float const mist_env = std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159265f);
	for (int k = 0; k < 3 && _Puffs < LG::MAX_PUFFS; k++) {
		float const h0 = ShaderFX::Hash(id, 47u + static_cast<unsigned>(k));
		float const h1 = ShaderFX::Hash(id, 63u + static_cast<unsigned>(k));
		float const ang = (static_cast<float>(k) + 0.2f + 0.6f * h0) * (6.2831853f / 3.0f);
		float const dist = (6.0f + 12.0f * u) * (0.7f + 0.5f * h1);
		GpuCfxShape mist;
		mist.List = GPU_CFX_WORLD;
		mist.Blend = GPU_CFX_ALPHA;
		mist.Kind = GPU_CFX_PUFF;
		mist.Seed = h1;
		mist.Age = u;
		mist.Time = now;
		mist.R = 0.34f;
		mist.G = 0.92f;
		mist.B = 0.22f;
		mist.A = 0.38f * mist_env;
		mist.P[0] = (9.0f + 4.0f * h0) * (0.55f + 0.65f * u);
		mist.P[2] = 0.60f;
		mist.Upright = false;
		float const mcy = gy + std::sin(ang) * dist * 0.5f - 7.0f * u + 0.5f;
		float z_top = 0.0f, z_bot = 0.0f;
		BuildingCover::Blast_Box_Depths(gy, mcy, mist.P[0] * 0.82f, Depth(at, 9.0f) + static_cast<float>(zadjust), z_top, z_bot);
		GpuCfx_Box_Depths(mist, gx + std::cos(ang) * dist + 0.5f, mcy, mist.P[0], mist.P[0] * 0.82f, z_top, z_bot);
		_Puffs++;
	}
	return true;
}

bool Render_Pulsball_Charge_Anim(AnimClass const & anim, Coord const & at, float u, float now)
{
	if (_Beams >= LB::MAX_BEAMS - 2 || !GpuCfx_Can_Record(6)) {
		return false;
	}
	float px = 0.0f, py = 0.0f;
	Project(at, px, py);
	float const z = Depth(at, 14.0f);
	float const grow = std::sin(std::clamp(u, 0.05f, 0.98f) * 3.14159265f);
	unsigned const id = static_cast<unsigned>(anim.ID);
	unsigned const step = static_cast<unsigned>(now * LE::ARC_STEP_HZ);

	GpuCfxShape orb;
	orb.List = GPU_CFX_LIGHT;
	orb.Blend = GPU_CFX_SCREEN;
	orb.Kind = GPU_CFX_PLASMA;
	orb.Seed = ShaderFX::Hash(id, 13u);
	orb.Time = now;
	orb.R = LE::R;
	orb.G = LE::G;
	orb.B = 1.0f;
	orb.A = 0.95f * std::max(0.25f, grow);
	orb.P[0] = 6.0f;
	orb.P[1] = 5.5f + 7.5f * grow;
	GpuCfx_Oriented(orb, px, py, 0.0f, 1.0f, -orb.P[1] * 2.2f, orb.P[1] * 2.4f, orb.P[1] * 2.2f, z, z);
	_Beams++;

	GpuCfxShape core;
	core.List = GPU_CFX_LIGHT;
	core.Blend = GPU_CFX_SCREEN;
	core.Kind = GPU_CFX_GLOW;
	core.Time = now;
	core.R = 0.82f;
	core.G = 0.97f;
	core.B = 1.0f;
	core.A = 0.98f * std::max(0.3f, grow) * Flash_Scale();
	core.P[1] = 2.3f;
	GpuCfx_Box(core, px + 0.5f, py + 0.5f, 14.0f + 12.0f * grow, 12.0f + 10.0f * grow, z + 1.0f);

	for (int n = 0; n < 6; n++) {
		float const ang = ShaderFX::Hash(id ^ step, 20u + static_cast<unsigned>(n)) * 6.2831853f;
		float const reach = (14.0f + 18.0f * grow) * (0.6f + 0.4f * ShaderFX::Hash(id ^ step, 35u + static_cast<unsigned>(n)));
		Emp_Arc_Styled(px, py, px + std::cos(ang) * reach, py + std::sin(ang) * reach * 0.82f, z, z,
			id + static_cast<unsigned>(n) * 83u, now, LE::ARC_A,
			LE::BOLT_CORE_PX * 0.75f, LE::BOLT_GLOW_PX * 0.75f, LE::JAG_PX * 1.15f, LE::R, LE::G, 1.0f);
	}
	return true;
}

bool Render_Twinkle_Anim(AnimClass const & anim, Coord const & at, float u, float now)
{
	if (!GpuCfx_Can_Record(2)) {
		return false;
	}
	int const species = Tiberium_Cell_Species(at);
	float const cr = ShaderFxLook::Tib::SPECIES_RGB[species][0];
	float const cg = ShaderFxLook::Tib::SPECIES_RGB[species][1];
	float const cb = ShaderFxLook::Tib::SPECIES_RGB[species][2];
	float px = 0.0f, py = 0.0f;
	Project(at, px, py);
	float const z = Ground_Depth(at, 2.15f);
	unsigned const id = static_cast<unsigned>(anim.ID);
	float const env = std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159265f);

	GpuCfxShape glint;
	glint.List = GPU_CFX_LIGHT;
	glint.Blend = GPU_CFX_SCREEN;
	glint.Kind = GPU_CFX_GLINT;
	glint.Seed = ShaderFX::Hash(id, 17u);
	glint.Age = env;
	glint.Time = now;
	glint.R = cr + (1.0f - cr) * 0.45f;
	glint.G = cg + (1.0f - cg) * 0.45f;
	glint.B = cb + (1.0f - cb) * 0.45f;
	glint.A = 0.88f * std::max(0.20f, env);
	glint.P[0] = 9.0f;
	glint.P[1] = ShaderFX::Hash(id, 23u) * 3.14159f;
	GpuCfx_Box(glint, px + 0.5f, py + 0.5f, 8.5f, 8.5f, z);

	GpuCfxShape glow;
	glow.List = GPU_CFX_LIGHT;
	glow.Blend = GPU_CFX_SCREEN;
	glow.Kind = GPU_CFX_GLOW;
	glow.Time = now;
	glow.R = cr;
	glow.G = cg;
	glow.B = cb;
	glow.A = 0.36f * env;
	glow.P[1] = 1.6f;
	GpuCfx_Box(glow, px + 0.5f, py + 0.5f, 10.0f, 8.5f, z);
	return true;
}

bool Render_TreeSpore_Anim(AnimClass const & anim, Coord const & at, float u, float now)
{
	if (_Puffs >= LG::MAX_PUFFS - 2 || !GpuCfx_Can_Record(5)) {
		return false;
	}
	int const species = Tiberium_Cell_Species(at);
	float const cr = ShaderFxLook::Tib::SPECIES_RGB[species][0];
	float const cg = ShaderFxLook::Tib::SPECIES_RGB[species][1];
	float const cb = ShaderFxLook::Tib::SPECIES_RGB[species][2];
	unsigned const id = static_cast<unsigned>(anim.ID);
	float px = 0.0f, py = 0.0f;
	Project(at, px, py);
	float const z = Depth(at, 4.0f);
	float const env = std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159265f);

	for (int k = 0; k < 2 && _Puffs < LG::MAX_PUFFS; k++) {
		float const h1 = ShaderFX::Hash(id, 13u + static_cast<unsigned>(k));
		GpuCfxShape p;
		p.List = GPU_CFX_WORLD;
		p.Blend = GPU_CFX_ALPHA;
		p.Kind = GPU_CFX_PUFF;
		p.Seed = h1;
		p.Age = u;
		p.Time = now;
		p.R = 0.38f + 0.35f * cr;
		p.G = 0.72f + 0.25f * cg;
		p.B = 0.28f + 0.35f * cb;
		p.A = 0.42f * env;
		p.P[0] = (12.0f + 10.0f * u) * (0.85f + 0.3f * h1);
		p.P[2] = 0.62f;
		p.Upright = false;
		GpuCfx_Box(p, px + (h1 - 0.5f) * 14.0f, py - 10.0f * u, p.P[0], p.P[0] * 0.85f, z);
		_Puffs++;
	}
	for (int m = 0; m < 4 && _Motes < ShaderFxLook::Tib::MAX_MOTES; m++) {
		float const ang = static_cast<float>(m) * 1.57f + ShaderFX::Hash(id, 40u + static_cast<unsigned>(m)) * 0.8f;
		float const dist = 6.0f + 18.0f * u;
		GpuCfxShape mote;
		mote.List = GPU_CFX_LIGHT;
		mote.Blend = GPU_CFX_SCREEN;
		mote.Kind = GPU_CFX_MOTE;
		mote.Seed = ShaderFX::Hash(id, 70u + static_cast<unsigned>(m));
		mote.Time = now;
		mote.R = 0.52f + 0.45f * cr;
		mote.G = 0.96f;
		mote.B = 0.35f + 0.55f * cb;
		mote.A = 0.85f * env;
		mote.P[0] = 0.20f;
		mote.P[1] = 1.2f;
		GpuCfx_Box(mote, px + std::cos(ang) * dist, py + std::sin(ang) * dist * 0.65f - 12.0f * u, 4.5f, 4.5f, z + 1.0f);
		_Motes++;
	}
	return true;
}

namespace LVT = ShaderFxLook::VeinTendril;

// Cells whose vein attack was drawn, with the render second it was last drawn: whoever stands there is being hurt by the veins.
std::unordered_map<int, float> _VeinHot;
// Tendrils on each unit the veins have hurt (by object id); render state only.
std::unordered_map<int, VeinGrip::Grip> _VeinGrips;
bool _TendrilsOn = LVT::DEFAULT_ON;
int _TendrilSettingsAge = 1000000;

int Vein_Cell_Key(Cell const & c)
{
	return (static_cast<int>(c.X) & 0xFFFF) | (static_cast<int>(c.Y) << 16);
}

float Tendril_Seconds(void)
{
	return static_cast<float>(RenderInterp::Game_Seconds());
}

// The vein attack animation stands on the corner of its cell (CellClass::Trigger_Veins).
void Vein_Hot_Note(AnimClass const & anim)
{
	Coord c = anim.Get_Coord();
	c.X += CELL_LEPTON_W / 2;
	c.Y += CELL_LEPTON_H / 2;
	_VeinHot[Vein_Cell_Key(c.As_Cell())] = Tendril_Seconds();
}

// [AudioVisual] VeinTendrils= of the rules, read from the active rules file now and then so that it also holds in a loaded save.
void Tendril_Settings(void)
{
	if (++_TendrilSettingsAge < 120) {
		return;
	}
	_TendrilSettingsAge = 0;
	_TendrilsOn = (RuleINI != nullptr) ? RuleINI->Get_Bool("AudioVisual", "VeinTendrils", LVT::DEFAULT_ON) : LVT::DEFAULT_ON;
}

bool Tendril_Hover(UnitClass const & u)
{
	if (u.Locomotion == nullptr) {
		return false;
	}
	IPersistPtr loco(u.Locomotion);
	CLSID clsid;
	return SUCCEEDED(loco->GetClassID(&clsid)) && (clsid == CLSID_HoverLocomotion || clsid == CLSID_LevitateLocomotion);
}

// Who the veins can hurt (CellClass::Trigger_Veins) and the player can see.
bool Tendril_Target(TechnoClass const & t)
{
	if (!t.IsActive || t.IsInLimbo || t.Strength <= 0 || t.HeightAGL > 5 || t.TClass == nullptr || t.TClass->IsImmuneToVeins
		|| t.Has_Ability(ABILITY_VEIN_PROOF)
		|| ShaderFX::Is_Underground_Or_Buried(t.In_Which_Layer() == LAYER_UNDERGROUND, t.HeightAGL)) {
		return false;
	}
	return !(MainWindow && !Debug_Map && t.Visual_Character() == VISUAL_HIDDEN);
}

// Root candidates: two points on every vein cell round the unit's cell, each leaning the way its branch runs out from the hole.
// A point under the hull is moved out to min_leptons from the unit, so the tendril shows; it is kept only if it is still on veins.
int Tendril_Roots(Cell const & at, Coord const & unit, float min_leptons, VeinGrip::Root (&out)[VeinGrip::MAX_ROOTS])
{
	int n = 0;
	for (int dy = -1; dy <= 1; ++dy) {
		for (int dx = -1; dx <= 1; ++dx) {
			Cell c = at;
			c.X += dx;
			c.Y += dy;
			if (!Map.In_Radar(c) || Map[c].Overlay != OVERLAY_VEINS) {
				continue;
			}
			float lx = 0.0f;
			float ly = 0.0f;
			int const to_parent = SpriteFx_Vein_To_Parent(c.X, c.Y);
			if (to_parent >= 0 && to_parent < VeinTree::DIR_COUNT) {
				int const bx = -VeinTree::DIR_DX[to_parent];
				int const by = -VeinTree::DIR_DY[to_parent];
				float const sx = 24.0f * static_cast<float>(bx - by);
				float const sy = 12.0f * static_cast<float>(bx + by);
				float const l = std::sqrt(sx * sx + sy * sy);
				lx = sx / l;
				ly = sy / l;
			}
			for (int k = 0; k < 2 && n < VeinGrip::MAX_ROOTS; ++k) {
				unsigned const h = static_cast<unsigned>(c.X) * 73856093u ^ static_cast<unsigned>(c.Y) * 19349663u ^ static_cast<unsigned>(k + 1) * 83492791u;
				VeinGrip::Root r;
				r.X = c.X * CELL_LEPTON_W + CELL_LEPTON_W / 2 + static_cast<int>((ShaderFX::Hash(h, 1u) - 0.5f) * 150.0f);
				r.Y = c.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2 + static_cast<int>((ShaderFX::Hash(h, 2u) - 0.5f) * 150.0f);
				float ox = static_cast<float>(r.X - unit.X);
				float oy = static_cast<float>(r.Y - unit.Y);
				float const d = std::sqrt(ox * ox + oy * oy);
				if (d < min_leptons) {
					if (d < 1.0f) {
						float const ang = ShaderFX::Hash(h, 3u) * 6.2831853f;
						ox = std::cos(ang);
						oy = std::sin(ang);
					} else {
						ox /= d;
						oy /= d;
					}
					r.X = unit.X + static_cast<int>(ox * min_leptons);
					r.Y = unit.Y + static_cast<int>(oy * min_leptons);
					Coord const moved(r.X, r.Y, 0);
					Cell const mc = moved.As_Cell();
					if (!Map.In_Radar(mc) || Map[mc].Overlay != OVERLAY_VEINS) {
						continue;
					}
				}
				r.LeanX = lx;
				r.LeanY = ly;
				out[n++] = r;
			}
		}
	}
	return n;
}

// The held unit as the tendrils see it: its ground point on screen, the depth offset of the ground there, the half width of
// its hull's ground ellipse and the height band the tips latch in.
struct TendrilHull
{
	float Cx = 0.0f, Cy = 0.0f, Oc = 0.0f;
	float W = 0.0f, Grab = 0.0f, RootW = 0.0f;
	bool Infantry = false;
};

void Draw_Tendril(VeinGrip::Tendril const & t, TendrilHull const & hull, float sec, float now, int ux, int uy)
{
	using namespace VeinGrip;
	Coord root(t.At.X, t.At.Y, 0);
	root.Z = Map.Get_Height_GL(root);
	float rx = 0.0f, ry = 0.0f;
	Project(root, rx, ry);
	float const o_root = Ground_Depth(root, 0.0f);
	float const age = sec - t.Start;
	float const seedf = Unit_Float(t.Seed);

	// The grip point: on the hull's ground ellipse, turned toward the root, raised up the grab band.
	float const vx = rx - hull.Cx;
	float const vy = (ry - hull.Cy) * 2.0f;
	float const face = (vx * vx + vy * vy > 1.0f) ? std::atan2(vy, vx) : seedf * 6.2831853f;
	float const th = face + t.Around * LVT::GRAB_SPREAD;
	float const lift = t.Rise * hull.Grab;
	float tipx = hull.Cx + std::cos(th) * hull.W;
	float tipy = hull.Cy + std::sin(th) * hull.W * 0.5f - lift;
	float tiph = lift;
	float o_tip = hull.Oc;
	float strain = 0.0f;
	float alpha = 1.0f;
	float width_k = 1.0f;
	float arc = LVT::ARC;
	float contact = 0.0f;
	float fray_amt = 0.0f;		// How far the cords have splayed to their own grip points (0: one tight braid).
	float const ph = now * LVT::SWAY_HZ * 6.2831853f + seedf * 6.2831853f;

	if (t.Phase == PHASE_LUNGE) {
		float const u = std::clamp(age / LUNGE_S, 0.0f, 1.0f);
		float const out = Lunge_Reach(u);
		tipx = rx + (tipx - rx) * out;
		tipy = ry + (tipy + lift - ry) * out - lift * std::min(out, 1.0f);
		tiph = lift * std::min(out, 1.0f);
		arc = LVT::LUNGE_ARC;
		width_k = 0.6f + 0.4f * u;
		contact = std::clamp((u - 0.7f) / 0.3f, 0.0f, 1.0f);
		fray_amt = contact;
	} else if (t.Phase == PHASE_HELD) {
		strain = Strain(Stretch(t, ux, uy), t.Release);
		float const sw = (1.0f - strain) * LVT::SWAY_PX;
		tipx += std::sin(ph) * sw;
		tipy += std::cos(ph * 0.7f) * sw * 0.5f;
		float const sh = strain * strain * LVT::SHAKE_PX;
		tipx += std::sin(now * LVT::SHAKE_HZ * 6.2831853f + seedf * 40.0f) * sh;
		tipy += std::cos(now * LVT::SHAKE_HZ * 5.1f + seedf * 17.0f) * sh;
		width_k = 1.0f - LVT::STRAIN_THIN * strain;
		arc *= 1.0f - 0.85f * strain;
		contact = 1.0f;
		fray_amt = 1.0f;
	} else if (t.Phase == PHASE_SNAP) {
		float const u = std::clamp(age / SNAP_S, 0.0f, 1.0f);
		Coord torn(static_cast<int>(static_cast<float>(t.At.X) + t.SnapX), static_cast<int>(static_cast<float>(t.At.Y) + t.SnapY), 0);
		torn.Z = Map.Get_Height_GL(torn);
		float tx = 0.0f, ty = 0.0f;
		Project(torn, tx, ty);
		ty -= lift;
		o_tip = Ground_Depth(torn, 0.0f);
		if (u < 0.5f && GpuCfx_Can_Record(1)) {
			GpuCfxShape p;
			p.List = GPU_CFX_WORLD;
			p.Blend = GPU_CFX_ALPHA;
			p.Kind = GPU_CFX_PUFF;
			p.Seed = seedf;
			p.Age = u * 2.0f;
			p.Time = now;
			p.R = 0.50f;
			p.G = 0.66f;
			p.B = 0.24f;
			p.A = LVT::PUFF_A * (1.0f - u * 2.0f);
			p.P[0] = LVT::PUFF_PX * (0.7f + 0.6f * u);
			p.P[2] = 0.70f;
			GpuCfx_Box(p, tx, ty - 2.0f * u, p.P[0], p.P[0] * 0.8f, o_tip - CfxDepth::Upright_Offset(lift) - LVT::VEIN_DEPTH_MARGIN);
		}
		float const out = Snap_Out(u);
		float const whip = Snap_Whip(u);
		float const dx = tx - rx;
		float const dy = ty - ry;
		tipx = rx + dx * out - dy * whip;
		tipy = ry + dy * out + dx * whip;
		tiph = lift * out;
		alpha = 1.0f - std::clamp((u - 0.55f) / 0.45f, 0.0f, 1.0f);
		width_k = 0.5f + 0.5f * out;
		arc = LVT::ARC * 0.5f;
		fray_amt = 0.3f * (1.0f - u);
	} else {
		return;
	}

	float const dx = tipx - rx;
	float const dy = tipy - ry;
	float const len = std::sqrt(dx * dx + dy * dy);
	if (len < 1.0f || alpha <= 0.01f) {
		return;
	}
	// Fewer cords and pieces when the frame's effect budget runs low, none when even those do not fit.
	// Effects recorded after the tendrils (puddles, dust, structure effects, ground fires, crates) keep a reserve.
	int const spare = std::max(0, static_cast<int>(GpuCfx_Remaining_Quads()) - VeinGrip::RESERVE_QUADS);
	VeinGrip::CordPlan const plan = VeinGrip::Plan_Cords(spare, hull.Infantry);
	if (plan.Cords <= 0 || !GpuCfx_Can_Record(VeinGrip::Cord_Quads(plan))) {
		return;
	}
	float lean_x = t.At.LeanX;
	float lean_y = t.At.LeanY;
	if (lean_x == 0.0f && lean_y == 0.0f) {
		float const side = (seedf < 0.5f) ? -1.0f : 1.0f;
		lean_x = -dy / len * side;
		lean_y = dx / len * side;
	}
	float const slack = 1.0f - strain;
	float const writhe = LVT::WRITHE_PX * slack;
	// The shared path, a cubic: out of the root along the branch and up, then into the grip point.
	float const c1x = rx + lean_x * len * LVT::LEAN * slack + std::sin(ph * 1.3f + 1.0f) * writhe;
	float const c1y = ry + lean_y * len * LVT::LEAN * slack * 0.5f - len * arc + std::cos(ph * 1.1f) * writhe * 0.5f;
	float const c2x = tipx - dx * 0.3f + std::sin(ph * 0.9f + 2.0f) * writhe;
	float const c2y = tipy - dy * 0.3f - len * arc * 0.5f;

	// Each cord frays toward its own grip point, spread round the hull from the tendril's (sway and drag carry them all).
	float const base_x = hull.Cx + std::cos(th) * hull.W;
	float const base_y = hull.Cy + std::sin(th) * hull.W * 0.5f - lift;
	float const scale = hull.RootW / LVT::ROOT_W_PX;
	float const turns = VeinGrip::Braid_Turns(len);
	int const nseg = plan.Segments;
	int const ncord = plan.Cords;

	struct Piece
	{
		float X0, Y0, X1, Y1, Z0, Z1, W0, W1, Along, Front;
		int Cord;
	};
	Piece pieces[VeinGrip::CORDS * VeinGrip::CORD_SEGMENTS];
	static_assert(VeinGrip::CORDS == 4 && VeinGrip::CORD_SEGMENTS == 8);
	Veins3D::Braid braid;
	float cord_r[VeinGrip::CORDS];
	float cord_g[VeinGrip::CORDS];
	float cord_b[VeinGrip::CORDS];
	float cord_seed[VeinGrip::CORDS];
	int count = 0;
	for (int k = 0; k < ncord; ++k) {
		uint32_t const ch = VeinGrip::Mix(t.Seed, 50u + static_cast<uint32_t>(k));
		float const th_k = th + (static_cast<float>(k) - 0.5f * static_cast<float>(ncord - 1)) * LVT::FRAY_SPREAD;
		// A cord ending on the near half of the hull is drawn in front of it; one on the far half goes behind it.
		float const tip_margin_k = (std::sin(th_k) >= 0.0f) ? LVT::VEIN_DEPTH_MARGIN : LVT::DEPTH_MARGIN;
		float const lift_k = lift * (1.0f + (VeinGrip::Unit_Float(VeinGrip::Mix(ch, 1u)) * 2.0f - 1.0f) * LVT::FRAY_LIFT_VAR);
		float const off_x = (hull.Cx + std::cos(th_k) * hull.W - base_x) * fray_amt;
		float const off_y = (hull.Cy + std::sin(th_k) * hull.W * 0.5f - lift_k - base_y) * fray_amt;
		float const tone = 1.0f + (VeinGrip::Unit_Float(VeinGrip::Mix(ch, 2u)) * 2.0f - 1.0f) * LVT::CORD_TONE;
		float const hue = (VeinGrip::Unit_Float(VeinGrip::Mix(ch, 3u)) * 2.0f - 1.0f) * LVT::CORD_TONE * 0.5f;
		cord_r[k] = LVT::R * tone * (1.0f + hue);
		cord_g[k] = LVT::G * tone;
		cord_b[k] = LVT::B * tone * (1.0f - hue);
		cord_seed[k] = VeinGrip::Unit_Float(ch);
		float const phase = 6.2831853f * (static_cast<float>(k) / static_cast<float>(ncord) + seedf);

		float lx = 0.0f, ly = 0.0f, lz = 0.0f, lw = 0.0f, lf = 0.0f;
		float along = 0.0f;
		for (int i = 0; i <= nseg; ++i) {
			float const s = static_cast<float>(i) / static_cast<float>(nseg);
			float const a = 1.0f - s;
			float const sx = a * a * a * rx + 3.0f * a * a * s * c1x + 3.0f * a * s * s * c2x + s * s * s * tipx;
			float const sy = a * a * a * ry + 3.0f * a * a * s * c1y + 3.0f * a * s * s * c2y + s * s * s * tipy;
			float tx = 3.0f * a * a * (c1x - rx) + 6.0f * a * s * (c2x - c1x) + 3.0f * s * s * (tipx - c2x);
			float ty = 3.0f * a * a * (c1y - ry) + 6.0f * a * s * (c2y - c1y) + 3.0f * s * s * (tipy - c2y);
			float const tl = std::sqrt(tx * tx + ty * ty);
			if (tl > 1.0e-3f) {
				tx /= tl;
				ty /= tl;
			} else {
				tx = dx / len;
				ty = dy / len;
			}
			float const half_w = (hull.RootW + (LVT::TIP_W_PX - hull.RootW) * s) * width_k;
			float const ang = phase + 6.2831853f * turns * s;
			float const fray = VeinGrip::Fray(s);
			float const r = VeinGrip::Braid_Radius(half_w, s, strain);
			float const x = sx - ty * r * std::sin(ang) + off_x * fray;
			float const y = sy + tx * r * std::sin(ang) + off_y * fray;
			// Height over the ground: the rise of the grip point plus how far the path bows above the straight line.
			float const h = std::max(0.0f, tiph * s + (ry + dy * s - sy));
			float const z = o_root + (o_tip - o_root) * s - CfxDepth::Upright_Offset(h)
				- (LVT::VEIN_DEPTH_MARGIN + (tip_margin_k - LVT::VEIN_DEPTH_MARGIN) * s);
			float const w = (LVT::CORD_ROOT_W_PX + (LVT::CORD_TIP_W_PX - LVT::CORD_ROOT_W_PX) * s) * scale * width_k;
			float const front = std::cos(ang) * (1.0f - fray);
			if (i > 0) {
				Piece & pc = pieces[count++];
				pc.X0 = lx;
				pc.Y0 = ly;
				pc.X1 = x;
				pc.Y1 = y;
				pc.Z0 = lz;
				pc.Z1 = z;
				pc.W0 = lw;
				pc.W1 = w;
				pc.Along = along;
				pc.Front = 0.5f * (lf + front);
				pc.Cord = k;
				along += std::sqrt((x - lx) * (x - lx) + (y - ly) * (y - ly));
			} else {
				along = 0.0f;
			}
			// The same guide as the fallback, before its artificial depth margins. Account for the climb from root to unit.
			braid.Cord[k][i] = { x, y, h + (o_root - o_tip) * s, w, front * r, along };
			lx = x;
			ly = y;
			lz = z;
			lw = w;
			lf = front;
		}
		// Contact shadow under the cord's own grip point.
		if (contact > 0.0f) {
			GpuCfxShape shadow;
			shadow.List = GPU_CFX_WORLD;
			shadow.Blend = GPU_CFX_ALPHA;
			shadow.Kind = GPU_CFX_STAIN;
			shadow.Seed = cord_seed[k];
			shadow.Time = now;
			shadow.R = 0.05f;
			shadow.G = 0.03f;
			shadow.B = 0.02f;
			shadow.A = LVT::SHADOW_A * contact * alpha;
			float const sr = LVT::SHADOW_PX * scale;
			GpuCfx_Box(shadow, lx, ly + 0.5f, sr, sr * 0.6f, lz + 0.5f);
		}
	}

	if (Veins3D::Draw_Grip(Map[root.As_Cell()], braid, ncord, nseg, cord_seed, hull.Infantry, rx, ry, o_root, sec, alpha)) {
		return;
	}
	// The braid: pieces on the far side of the shared path first, so the cords cross over and under each other.
	for (int i = 1; i < count; ++i) {
		Piece const pc = pieces[i];
		int j = i - 1;
		while (j >= 0 && pieces[j].Front > pc.Front) {
			pieces[j + 1] = pieces[j];
			--j;
		}
		pieces[j + 1] = pc;
	}
	GpuCfxShape cord;
	cord.List = GPU_CFX_WORLD;
	cord.Blend = GPU_CFX_ALPHA;
	cord.Kind = GPU_CFX_TENDRIL;
	cord.Time = hull.Infantry ? -1.0f : sec;
	cord.A = alpha;
	for (int i = 0; i < count; ++i) {
		Piece const & pc = pieces[i];
		cord.Seed = cord_seed[pc.Cord];
		cord.R = cord_r[pc.Cord];
		cord.G = cord_g[pc.Cord];
		cord.B = cord_b[pc.Cord];
		// Age carries the braid shade: 1 on the near side of the path, 1 - BRAID_SHADE on the far side.
		cord.Age = 1.0f - LVT::BRAID_SHADE * (0.5f - 0.5f * pc.Front);
		float const wmax = std::max(pc.W0, pc.W1);
		cord.P[1] = pc.W0;
		cord.P[2] = pc.W1;
		cord.P[3] = pc.Along;
		cord.P[4] = strain;
		GpuCfx_Line(cord, pc.X0, pc.Y0, pc.X1, pc.Y1, wmax + 1.0f, wmax, pc.Z0, pc.Z1);
	}
}

// Tendrils out of the veins onto every unit they are hurting (plan-vein-tendrils.md stage C): drawing only.
void Draw_Vein_Tendrils(float now)
{
	Tendril_Settings();
	if (!_TendrilsOn) {
		_VeinHot.clear();
		_VeinGrips.clear();
		return;
	}
	if (_VeinHot.empty() && _VeinGrips.empty()) {
		return;
	}
	float const sec = Tendril_Seconds();
	for (auto it = _VeinHot.begin(); it != _VeinHot.end();) {
		float const age = sec - it->second;
		it = (age > LVT::HOT_S * 4.0f || age < -1.0f) ? _VeinHot.erase(it) : std::next(it);
	}

	auto visit = [&](TechnoClass const & t, bool infantry, TendrilHull hull) {
		if (!Tendril_Target(t)) {
			return;
		}
		Coord const pos = Draw_Position(&t);
		Cell const cell = pos.As_Cell();
		// The attack starts as the unit enters a cell and is drawn a moment later, when a moving unit may already be in the
		// next one: a hot cell counts for a unit whose centre is within HOT_REACH_LEPTONS of the cell's centre.
		// Only a unit standing on veins: a neighbour of a hurt unit, or one that has left the patch, starts no grip.
		bool const on_veins = Map.In_Radar(cell) && (Map[cell].Overlay == OVERLAY_VEINS || Map[cell].Overlay == OVERLAY_VEINHOLE_DUMMY);
		bool hurt = false;
		for (int dy = -1; dy <= 1 && on_veins && !hurt; ++dy) {
			for (int dx = -1; dx <= 1 && !hurt; ++dx) {
				Cell c = cell;
				c.X += dx;
				c.Y += dy;
				auto const hot = _VeinHot.find(Vein_Cell_Key(c));
				if (hot == _VeinHot.end() || sec - hot->second > LVT::HOT_S || sec < hot->second - 1.0f) {
					continue;
				}
				float const ox = static_cast<float>(pos.X - (c.X * CELL_LEPTON_W + CELL_LEPTON_W / 2));
				float const oy = static_cast<float>(pos.Y - (c.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2));
				hurt = ox * ox + oy * oy <= LVT::HOT_REACH_LEPTONS * LVT::HOT_REACH_LEPTONS;
			}
		}
		if (!Visible(pos)) {
			return;
		}
		auto found = _VeinGrips.find(t.ID);
		if (found == _VeinGrips.end()) {
			if (!hurt || static_cast<int>(_VeinGrips.size()) >= LVT::MAX_UNITS) {
				return;
			}
			found = _VeinGrips.emplace(t.ID, VeinGrip::Grip{}).first;
			VeinGrip::Init(found->second, static_cast<uint32_t>(t.ID), infantry, sec);
		}
		VeinGrip::Grip & g = found->second;
		VeinGrip::Root roots[VeinGrip::MAX_ROOTS];
		float const min_leptons = std::min(hull.W * LVT::LEPTONS_PER_PX + LVT::ROOT_CLEAR_PX * LVT::LEPTONS_PER_PX * (infantry ? 0.5f : 1.0f),
			LVT::ROOT_MAX_LEPTONS);
		int const root_count = (hurt && VeinGrip::Holding(g) < g.Target) ? Tendril_Roots(cell, pos, min_leptons, roots) : 0;
		VeinGrip::Step(g, sec, pos.X, pos.Y, hurt, roots, root_count);
		if (VeinGrip::Idle(g)) {
			if (!hurt && sec - g.LastHurt > VeinGrip::GRACE_S) {
				_VeinGrips.erase(found);
			}
			return;
		}
		Coord ground = pos;
		ground.Z = Map.Get_Height_GL(pos);
		Project(ground, hull.Cx, hull.Cy);
		hull.Oc = Ground_Depth(ground, 0.0f);
		for (VeinGrip::Tendril const & tendril : g.T) {
			if (tendril.Phase != VeinGrip::PHASE_FREE) {
				Draw_Tendril(tendril, hull, sec, now, pos.X, pos.Y);
			}
		}
	};

	for (int i = 0; i < Units.Count(); i++) {
		UnitClass const * u = Units[i];
		if (u == nullptr || u->Class == nullptr || Tendril_Hover(*u)) {
			continue;
		}
		TendrilHull hull;
		float const size = static_cast<float>(std::max(u->Class->MaxSize, 8));
		hull.W = std::clamp(size * LVT::HULL_W_PER_SIZE, LVT::HULL_W_MIN_PX, LVT::HULL_W_MAX_PX);
		hull.Grab = std::clamp(size * LVT::HULL_H_PER_SIZE, LVT::HULL_H_MIN_PX, LVT::HULL_H_MAX_PX) * LVT::GRAB_SHARE;
		hull.RootW = LVT::ROOT_W_PX;
		visit(*u, false, hull);
	}
	for (int i = 0; i < Infantry.Count(); i++) {
		InfantryClass const * u = Infantry[i];
		if (u == nullptr) {
			continue;
		}
		TendrilHull hull;
		hull.W = LVT::INF_HALF_W_PX;
		hull.Grab = LVT::INF_GRAB_PX;
		hull.RootW = LVT::INF_ROOT_W_PX;
		hull.Infantry = true;
		visit(*u, true, hull);
	}

	// A unit that died, left the map, went out of sight or stopped being drawn takes its tendrils with it.
	for (auto it = _VeinGrips.begin(); it != _VeinGrips.end();) {
		float const idle = sec - it->second.LastStep;
		it = (idle > VeinGrip::STALE_S || idle < -1.0f) ? _VeinGrips.erase(it) : std::next(it);
	}
}


bool Render_VeinAttack_Anim(AnimClass const & anim, Coord const & at, float u, float now)
{
	Vein_Hot_Note(anim);
	if (_Puffs >= LG::MAX_PUFFS - 2 || !GpuCfx_Can_Record(5)) {
		return false;
	}
	unsigned const id = static_cast<unsigned>(anim.ID);
	float px = 0.0f, py = 0.0f;
	Project(at, px, py);
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	float const z = Ground_Depth(g, 2.15f);
	// Steady and without a ground ring: a pulse spreading from a hurt unit read as unnatural; the tendrils show the attack.
	float const pulse = 0.86f;

	for (int k = 0; k < 2 && _Puffs < LG::MAX_PUFFS; k++) {
		float const h1 = ShaderFX::Hash(id, 17u + static_cast<unsigned>(k));
		GpuCfxShape p;
		p.List = GPU_CFX_WORLD;
		p.Blend = GPU_CFX_ALPHA;
		p.Kind = GPU_CFX_PUFF;
		p.Seed = h1;
		p.Age = u;
		p.Time = now;
		p.R = 0.54f;
		p.G = 0.58f;
		p.B = 0.22f;
		p.A = 0.52f * pulse;
		p.P[0] = 15.0f;
		p.P[2] = 0.70f;
		p.Upright = false;
		GpuCfx_Box(p, px + (h1 - 0.5f) * 16.0f, py - 5.0f - 4.0f * pulse, p.P[0], p.P[0] * 0.78f, z);
		_Puffs++;
	}

	for (int m = 0; m < 3 && _Motes < ShaderFxLook::Tib::MAX_MOTES; m++) {
		float const phase = std::fmod(now * 1.4f + ShaderFX::Hash(id, 50u + static_cast<unsigned>(m)), 1.0f);
		float const ang = ShaderFX::Hash(id, 60u + static_cast<unsigned>(m)) * 6.2831853f;
		GpuCfxShape mote;
		mote.List = GPU_CFX_LIGHT;
		mote.Blend = GPU_CFX_SCREEN;
		mote.Kind = GPU_CFX_MOTE;
		mote.Seed = ShaderFX::Hash(id, 80u + static_cast<unsigned>(m));
		mote.Time = now;
		mote.R = 0.88f;
		mote.G = 0.72f;
		mote.B = 0.24f;
		mote.A = 0.82f * std::sin(phase * 3.14159f);
		mote.P[0] = 0.25f;
		mote.P[1] = 1.4f;
		GpuCfx_Box(mote, px + std::cos(ang) * 14.0f * phase, py + std::sin(ang) * 9.0f * phase - 10.0f * phase, 4.2f, 4.2f, z);
		_Motes++;
	}
	return true;
}

void Judge_Wake_Anims(void);

struct CrateEvent
{
	bool Used = false;
	int Kind = 0;		// 0 appear, 1 disappear, 2 capture
	Coord At;
	Cell Where;
	double StartSeconds = 0.0;
	float DurationSeconds = 1.0f;
	float R = 1.0f;
	float G = 0.85f;
	float B = 0.30f;
	float Power = 1.0f;
	unsigned Seed = 0u;
};
constexpr int CRATE_EVENTS_MAX = 64;
CrateEvent _CrateEvents[CRATE_EVENTS_MAX];
int _CrateEventHead = 0;

void Push_Crate_Event(int kind, Coord const & coord, Cell const & cell, float duration_s, float r, float g, float b, float power)
{
	if (TacticalMap == nullptr) {
		return;
	}
	for (int i = 0; i < CRATE_EVENTS_MAX; i++) {
		if (_CrateEvents[i].Used && _CrateEvents[i].Where == cell && _CrateEvents[i].Kind == 0) {
			_CrateEvents[i].Used = false;
		}
	}
	CrateEvent & e = _CrateEvents[_CrateEventHead];
	_CrateEventHead = (_CrateEventHead + 1) % CRATE_EVENTS_MAX;
	e.Used = true;
	e.Kind = kind;
	e.At = coord;
	e.Where = cell;
	e.StartSeconds = RenderInterp::Game_Seconds();
	e.DurationSeconds = duration_s;
	e.R = r;
	e.G = g;
	e.B = b;
	e.Power = power;
	e.Seed = static_cast<unsigned>(cell.X) * 73856093u ^ static_cast<unsigned>(cell.Y) * 19349663u ^ static_cast<unsigned>(Frame);
}

void Draw_Crate_Effects(float now)
{
	double const clock_s = RenderInterp::Game_Seconds();
	float const flash = Flash_Scale();

	// 1. Transient appear, disappear, and capture events.
	for (int i = 0; i < CRATE_EVENTS_MAX; i++) {
		CrateEvent & e = _CrateEvents[i];
		if (!e.Used) {
			continue;
		}
		if (clock_s < e.StartSeconds) {
			e.StartSeconds = clock_s;
		}
		float const elapsed = static_cast<float>(clock_s - e.StartSeconds);
		if (elapsed >= e.DurationSeconds) {
			e.Used = false;
			continue;
		}
		if (!Visible(e.At) || !CrateMath::Event_Drawable(e.Kind, e.Kind != 0 || Cell_Has_Crate(e.Where))) {
			continue;
		}
		float const u = CrateMath::Progress(elapsed, e.DurationSeconds);
		Coord g = e.At;
		g.Z = Map.Get_Height_GL(e.At);
		float px = 0.0f;
		float py = 0.0f;
		Project(g, px, py);
		float const gz = Ground_Depth(g, 8.0f);

		if (e.Kind == 0) {
			float const env = CrateMath::Appear_Envelope(u) * flash;
			GpuCfxShape beam;
			beam.List = GPU_CFX_LIGHT;
			beam.Blend = GPU_CFX_SCREEN;
			beam.Kind = GPU_CFX_CRATE_FX;
			beam.Seed = ShaderFX::Hash(e.Seed, 1u);
			beam.Age = u;
			beam.Time = now;
			beam.R = e.R;
			beam.G = e.G;
			beam.B = e.B;
			beam.A = 0.88f * env;
			beam.P[0] = 0.0f;
			beam.P[1] = 0.56f;
			GpuCfx_Upright(beam, px + 0.5f, py + 2.0f, 22.0f, 56.0f, gz);

			Ion_Ground_Shape(g, GPU_CFX_LIGHT, GPU_CFX_RING, e.R, e.G, e.B, 0.62f * env, 10.0f + 18.0f * u, 0.72f, 0.14f, ShaderFX::Hash(e.Seed, 2u), now, 3.0f);

			for (int m = 0; m < 6 && _Motes < ShaderFxLook::Tib::MAX_MOTES; m++) {
				float const h0 = ShaderFX::Hash(e.Seed, 10u + static_cast<unsigned>(m));
				float const h1 = ShaderFX::Hash(e.Seed, 20u + static_cast<unsigned>(m));
				float const mu = std::clamp((u - h0 * 0.25f) / 0.75f, 0.0f, 1.0f);
				if (mu <= 0.0f || mu >= 1.0f) {
					continue;
				}
				float const ang = h1 * 6.2831853f + mu * 1.4f;
				float const rad = (6.0f + 8.0f * h0) * (1.0f - 0.3f * mu);
				GpuCfxShape mote;
				mote.List = GPU_CFX_LIGHT;
				mote.Blend = GPU_CFX_SCREEN;
				mote.Kind = GPU_CFX_MOTE;
				mote.Seed = ShaderFX::Hash(e.Seed, 30u + static_cast<unsigned>(m));
				mote.Time = now;
				mote.R = e.R;
				mote.G = e.G;
				mote.B = e.B;
				mote.A = 0.85f * std::sin(mu * 3.14159265f) * flash;
				mote.P[0] = 0.30f;
				mote.P[1] = 1.6f;
				GpuCfx_Box(mote, px + std::cos(ang) * rad, py + std::sin(ang) * rad * 0.52f - (4.0f + 28.0f * mu), 4.0f, 4.0f, gz);
				_Motes++;
			}
		} else if (e.Kind == 1) {
			float const env = CrateMath::Disappear_Envelope(u) * flash;
			GpuCfxShape col;
			col.List = GPU_CFX_LIGHT;
			col.Blend = GPU_CFX_SCREEN;
			col.Kind = GPU_CFX_CRATE_FX;
			col.Seed = ShaderFX::Hash(e.Seed, 1u);
			col.Age = u;
			col.Time = now;
			col.R = e.R;
			col.G = e.G;
			col.B = e.B;
			col.A = 0.85f * env;
			col.P[0] = 1.0f;
			col.P[1] = 0.62f;
			GpuCfx_Upright(col, px + 0.5f, py + 2.0f, 22.0f, 52.0f, gz);

			Ion_Ground_Shape(g, GPU_CFX_LIGHT, GPU_CFX_RING, e.R, e.G, e.B, 0.55f * env, std::max(6.0f, 22.0f - 14.0f * u), 0.72f, 0.15f, ShaderFX::Hash(e.Seed, 2u), now, 3.0f);

			for (int m = 0; m < 8 && _Motes < ShaderFxLook::Tib::MAX_MOTES; m++) {
				float const h0 = ShaderFX::Hash(e.Seed, 40u + static_cast<unsigned>(m));
				float const h1 = ShaderFX::Hash(e.Seed, 50u + static_cast<unsigned>(m));
				float const mu = std::clamp((u - h0 * 0.20f) / 0.80f, 0.0f, 1.0f);
				if (mu <= 0.0f || mu >= 1.0f) {
					continue;
				}
				float const ang = h1 * 6.2831853f;
				float const rad = 6.0f + (10.0f + 8.0f * h0) * mu;
				GpuCfxShape mote;
				mote.List = GPU_CFX_LIGHT;
				mote.Blend = GPU_CFX_SCREEN;
				mote.Kind = GPU_CFX_MOTE;
				mote.Seed = ShaderFX::Hash(e.Seed, 60u + static_cast<unsigned>(m));
				mote.Time = now;
				mote.R = e.R;
				mote.G = e.G;
				mote.B = e.B;
				mote.A = 0.78f * (1.0f - mu) * flash;
				mote.P[0] = 0.25f;
				mote.P[1] = 1.2f;
				mote.P[2] = 1.0f;
				GpuCfx_Box(mote, px + std::cos(ang) * rad, py + std::sin(ang) * rad * 0.52f - (4.0f + 26.0f * mu), 3.8f, 3.8f, gz);
				_Motes++;
			}
		} else {
			float const env = CrateMath::Capture_Envelope(u) * flash * e.Power;
			GpuCfxShape beam;
			beam.List = GPU_CFX_LIGHT;
			beam.Blend = GPU_CFX_SCREEN;
			beam.Kind = GPU_CFX_CRATE_FX;
			beam.Seed = ShaderFX::Hash(e.Seed, 1u);
			beam.Age = u;
			beam.Time = now;
			beam.R = e.R;
			beam.G = e.G;
			beam.B = e.B;
			beam.A = std::min(1.0f, 0.94f * env);
			beam.P[0] = 2.0f;
			beam.P[1] = 0.72f;
			GpuCfx_Upright(beam, px + 0.5f, py + 2.0f, 26.0f, 76.0f, gz);

			Ion_Ground_Shape(g, GPU_CFX_LIGHT, GPU_CFX_RING, e.R, e.G, e.B, std::min(1.0f, 0.84f * env), 10.0f + 36.0f * std::sqrt(std::max(u, 0.02f)), 0.76f, 0.16f, ShaderFX::Hash(e.Seed, 2u), now, 3.0f);
			Ion_Ground_Shape(g, GPU_CFX_LIGHT, GPU_CFX_GLOW, e.R, e.G, e.B, std::min(1.0f, 0.68f * env), 24.0f * (0.55f + 0.55f * u), 0.0f, 0.0f, ShaderFX::Hash(e.Seed, 3u), now, 3.0f);

			if (u < 0.65f) {
				float const su = 1.0f - u / 0.65f;
				GpuCfxShape star;
				star.List = GPU_CFX_LIGHT;
				star.Blend = GPU_CFX_SCREEN;
				star.Kind = GPU_CFX_GLINT;
				star.Seed = ShaderFX::Hash(e.Seed, 4u);
				star.Age = su;
				star.Time = now;
				star.R = e.R;
				star.G = e.G;
				star.B = e.B;
				star.A = std::min(1.0f, 0.92f * su * su * flash);
				star.P[0] = 5.0f;
				star.P[1] = u * 1.1f + star.Seed * 3.14159f;
				float const sr = 20.0f * (0.75f + 0.45f * u);
				GpuCfx_Box(star, px + 0.5f, py - 8.0f, sr, sr, gz);
			}

			for (int m = 0; m < 10 && _Motes < ShaderFxLook::Tib::MAX_MOTES; m++) {
				float const h0 = ShaderFX::Hash(e.Seed, 70u + static_cast<unsigned>(m));
				float const h1 = ShaderFX::Hash(e.Seed, 80u + static_cast<unsigned>(m));
				float const mu = std::clamp((u - h0 * 0.12f) / 0.88f, 0.0f, 1.0f);
				if (mu <= 0.0f || mu >= 1.0f) {
					continue;
				}
				float const ang = h1 * 6.2831853f;
				float const rad = (6.0f + 22.0f * mu) * (0.65f + 0.55f * h0);
				GpuCfxShape mote;
				mote.List = GPU_CFX_LIGHT;
				mote.Blend = GPU_CFX_SCREEN;
				mote.Kind = GPU_CFX_MOTE;
				mote.Seed = ShaderFX::Hash(e.Seed, 90u + static_cast<unsigned>(m));
				mote.Time = now;
				mote.R = e.R;
				mote.G = e.G;
				mote.B = e.B;
				mote.A = std::min(1.0f, 0.92f * (1.0f - mu) * flash);
				mote.P[0] = 0.30f;
				mote.P[1] = 1.8f;
				GpuCfx_Box(mote, px + std::cos(ang) * rad, py + std::sin(ang) * rad * 0.52f - (6.0f + 34.0f * mu), 4.2f, 4.2f, gz);
				_Motes++;
			}
		}
	}

	// 2. Live pre-despawn telegraph on expiring random map crates (never mission/unit crates).
	int const warn_ticks = CrateMath::Warn_Window_Ticks(TICKS_PER_SECOND);
	int const crate_count = Map.Crate_Count();
	for (int i = 0; i < crate_count; i++) {
		CrateClass const & crate = Map.Crate_At(i);
		if (!crate.Is_Valid()) {
			continue;
		}
		Cell const cell = crate.Where();
		float const warn = CrateMath::Warn_Strength_If_Crate(crate.Remaining_Ticks(), warn_ticks, Cell_Has_Crate(cell));
		if (warn <= 0.0f) {
			continue;
		}
		if (!Map.In_Radar(cell)) {
			continue;
		}
		Coord const gc = Map[cell].Cell_Coord();
		if (!Visible(gc)) {
			continue;
		}
		Coord g = gc;
		g.Z = Map.Get_Height_GL(gc);
		unsigned const cseed = static_cast<unsigned>(cell.X) * 73856093u ^ static_cast<unsigned>(cell.Y) * 19349663u;
		float const phase = now * (4.0f + 6.0f * warn) + ShaderFX::Hash(cseed, 1u) * 6.2831853f;
		float const pulse = 0.5f + 0.5f * std::sin(phase);
		Ion_Ground_Shape(g, GPU_CFX_LIGHT, GPU_CFX_RING, 1.00f, 0.66f, 0.18f, 0.44f * warn * (0.50f + 0.50f * pulse) * flash, 15.0f + 5.0f * pulse, 0.72f, 0.15f, ShaderFX::Hash(cseed, 2u), now, 3.0f);

		float px = 0.0f;
		float py = 0.0f;
		Project(g, px, py);
		float const gz = Ground_Depth(g, 8.0f);
		for (int m = 0; m < 2 && _Motes < ShaderFxLook::Tib::MAX_MOTES; m++) {
			float const mp = std::fmod(now * 1.1f + ShaderFX::Hash(cseed, 10u + static_cast<unsigned>(m)), 1.0f);
			float const ang = ShaderFX::Hash(cseed, 20u + static_cast<unsigned>(m)) * 6.2831853f;
			GpuCfxShape mote;
			mote.List = GPU_CFX_LIGHT;
			mote.Blend = GPU_CFX_SCREEN;
			mote.Kind = GPU_CFX_MOTE;
			mote.Seed = ShaderFX::Hash(cseed, 30u + static_cast<unsigned>(m));
			mote.Time = now;
			mote.R = 1.00f;
			mote.G = 0.72f;
			mote.B = 0.20f;
			mote.A = 0.65f * warn * std::sin(mp * 3.14159265f) * flash;
			mote.P[0] = 0.28f;
			mote.P[1] = 1.5f;
			mote.P[2] = 1.0f;
			GpuCfx_Box(mote, px + std::cos(ang) * 11.0f, py + std::sin(ang) * 6.0f - 18.0f * mp, 3.5f, 3.5f, gz);
			_Motes++;
		}
	}
}

void Crate_Lights(void)
{
	double const clock_s = RenderInterp::Game_Seconds();
	float const flash = Flash_Scale();
	for (int i = 0; i < CRATE_EVENTS_MAX; i++) {
		CrateEvent const & e = _CrateEvents[i];
		if (!e.Used || !Visible(e.At) || !CrateMath::Event_Drawable(e.Kind, e.Kind != 0 || Cell_Has_Crate(e.Where))) {
			continue;
		}
		float const elapsed = static_cast<float>(std::max(0.0, clock_s - e.StartSeconds));
		if (elapsed >= e.DurationSeconds) {
			continue;
		}
		float const u = CrateMath::Progress(elapsed, e.DurationSeconds);
		float strength = 0.0f;
		float reach = 220.0f;
		if (e.Kind == 0) {
			strength = 0.45f * CrateMath::Appear_Envelope(u);
			reach = 220.0f;
		} else if (e.Kind == 1) {
			strength = 0.40f * CrateMath::Disappear_Envelope(u);
			reach = 200.0f;
		} else {
			if (u >= 0.65f) {
				continue;
			}
			float const k = 1.0f - u / 0.65f;
			strength = 0.85f * k * k * e.Power;
			reach = 320.0f;
		}
		strength *= flash;
		if (strength <= 0.02f) {
			continue;
		}
		GpuWorldLight w;
		w.Kind = GPU_LIGHT_POINT;
		w.X = static_cast<float>(e.At.X);
		w.Y = static_cast<float>(e.At.Y);
		w.Z = static_cast<float>(e.At.Z + 48);
		w.Reach = reach;
		w.R = e.R * strength;
		w.G = e.G * strength;
		w.B = e.B * strength;
		w.KZ = 1.0f;
		Project(e.At, w.ScreenX, w.ScreenY);
		w.ScreenR = w.Reach * LEPTONS_TO_PX;
		GpuLight_Add(GPU_LIGHT_FLASH, w);
	}
}

namespace LNK = ShaderFxLook::Nuke;

struct NukeEvent
{
	bool Used = false;
	Coord At;
	int RadiusCells = NukeFxMath::DEFAULT_RADIUS_CELLS;
	int DetonateFrame = 0;
	unsigned Seed = 0;
};

NukeEvent _NukeEvents[LNK::NUKE_SLOTS];
int _NukeEventHead = 0;

void Nuke_Flash_Light(Coord const & p, float reach, float r, float g, float b, float strength)
{
	if (strength <= 0.015f || reach <= 1.0f) {
		return;
	}
	GpuWorldLight w;
	w.Kind = GPU_LIGHT_POINT;
	w.X = static_cast<float>(p.X);
	w.Y = static_cast<float>(p.Y);
	w.Z = static_cast<float>(p.Z);
	w.Reach = reach;
	w.R = std::min(0.96f, r * strength);
	w.G = std::min(0.96f, g * strength);
	w.B = std::min(0.96f, b * strength);
	w.KZ = 1.0f;
	Project(p, w.ScreenX, w.ScreenY);
	w.ScreenR = reach * LEPTONS_TO_PX;
	GpuLight_Add(GPU_LIGHT_FLASH, w);
}

// Smooth 3D hemisphere mesh (zero cliff-edge vertical folds, lifted depth over uphill plateaus).
void Draw_Nuke_Dome_Mesh(GpuCfxShape const & dome, Coord const & g, float cx, float cy_ground, float cz_ground,
	float radius_px, float base_lift_px, float apex_lift_px, bool center_seen)
{
	constexpr int N = LNK::DOME_SLICES;
	static_assert((N % 2) == 0, "DOME_SLICES must be even");
	if (!GpuCfx_Can_Record(N / 2 + N)) {
		return;
	}

	float const mid_rho = NukeFxMath::MID_RING_RHO;
	float const out_rho = NukeFxMath::OUTER_PAD_RHO;
	float const mid_zn = std::sqrt(std::max(0.0f, 1.0f - mid_rho * mid_rho));
	float const mid_lift = base_lift_px + apex_lift_px * mid_zn;
	float const top_lift = base_lift_px + apex_lift_px;

	float const cy_dome = cy_ground - top_lift;
	float const cz_dome = cz_ground - top_lift * 1.32f;

	auto dome_pt = [&](float r_px, float phi, float lift_px, float & sx, float & sy, float & sz, Coord & gp) {
		gp = Front_Point(g, r_px, phi);
		Coord const flat_pt(gp.X, gp.Y, g.Z);
		Project(flat_pt, sx, sy);
		sy -= lift_px;
		float const z_sphere = cz_ground - lift_px * 1.32f;
		if (gp.Z > g.Z) {
			sz = std::min(z_sphere, Ground_Depth_Row(gp, 5.0f, sy));
		} else {
			sz = z_sphere;
		}
	};

	float mx[N + 1], my[N + 1], mz[N + 1], mlx[N + 1], mly[N + 1];
	float ox[N + 1], oy[N + 1], oz[N + 1], olx[N + 1], oly[N + 1];
	bool mseen[N + 1], rseen[N + 1];

	for (int i = 0; i <= N; i++) {
		float const phi = 6.2831853f * static_cast<float>(i) / static_cast<float>(N);
		float const cs = std::cos(phi);
		float const sn = std::sin(phi);
		Coord pm, po;
		dome_pt(radius_px * mid_rho, phi, mid_lift, mx[i], my[i], mz[i], pm);
		dome_pt(radius_px * out_rho, phi, base_lift_px, ox[i], oy[i], oz[i], po);
		Coord const pr = Front_Point(g, radius_px, phi);
		mseen[i] = Visible(pm);
		rseen[i] = Visible(pr);
		mlx[i] = cs * mid_rho;
		mly[i] = sn * mid_rho;
		olx[i] = cs * out_rho;
		oly[i] = sn * out_rho;
	}

	for (int j = 0; j < N / 2; j++) {
		int const i0 = j * 2;
		int const i1 = i0 + 1;
		int const i2 = i0 + 2;
		if (!center_seen && !mseen[i0] && !mseen[i1] && !mseen[i2]) {
			continue;
		}
		float const x[4] = { cx + 0.5f, mx[i0] + 0.5f, mx[i1] + 0.5f, mx[i2] + 0.5f };
		float const y[4] = { cy_dome + 0.5f, my[i0] + 0.5f, my[i1] + 0.5f, my[i2] + 0.5f };
		float const lx[4] = { 0.0f, mlx[i0], mlx[i1], mlx[i2] };
		float const ly[4] = { 0.0f, mly[i0], mly[i1], mly[i2] };
		float const z[4] = { cz_dome, mz[i0], mz[i1], mz[i2] };
		GpuCfx_Quad(dome, x, y, lx, ly, z);
	}

	for (int i = 0; i < N; i++) {
		if (!mseen[i] && !mseen[i + 1] && !rseen[i] && !rseen[i + 1]) {
			continue;
		}
		float const x[4] = { mx[i] + 0.5f, mx[i + 1] + 0.5f, ox[i + 1] + 0.5f, ox[i] + 0.5f };
		float const y[4] = { my[i] + 0.5f, my[i + 1] + 0.5f, oy[i + 1] + 0.5f, oy[i] + 0.5f };
		float const lx[4] = { mlx[i], mlx[i + 1], olx[i + 1], olx[i] };
		float const ly[4] = { mly[i], mly[i + 1], oly[i + 1], oly[i] };
		float const z[4] = { mz[i], mz[i + 1], oz[i + 1], oz[i] };
		GpuCfx_Quad(dome, x, y, lx, ly, z);
	}
}

void Draw_Nuke_Detonations(float now, float alpha)
{
	if (Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return;
	}
	bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	float const flash_k = reduced ? 0.52f : 1.0f;

	float wind_e = 1.0f, wind_n = 0.0f;
	IonStormClass::Render_Wind(wind_e, wind_n);

	GpuSunState sun;
	float sun_r = 1.0f, sun_g = 0.96f, sun_b = 0.90f;
	float sun_vx = -0.62f, sun_vy = 0.45f;
	if (GpuSprite_Get_Sun(sun)) {
		sun_r = std::clamp(0.45f + 0.65f * sun.Rgb[0], 0.40f, 1.15f);
		sun_g = std::clamp(0.42f + 0.65f * sun.Rgb[1], 0.38f, 1.12f);
		sun_b = std::clamp(0.42f + 0.65f * sun.Rgb[2], 0.38f, 1.12f);
		float const vlen = std::sqrt(sun.View[0] * sun.View[0] + sun.View[1] * sun.View[1]);
		if (vlen > 0.01f) {
			sun_vx = sun.View[0] / vlen;
			sun_vy = -sun.View[1] / vlen;
		}
	}

	for (int idx = 0; idx < LNK::NUKE_SLOTS; idx++) {
		NukeEvent & e = _NukeEvents[idx];
		if (!e.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - e.DetonateFrame) + alpha;
		if (age < -NukeFxMath::REENTRY_FRAMES) {
			continue;
		}
		if (age >= NukeFxMath::TOTAL_EVENT_FRAMES) {
			e.Used = false;
			continue;
		}
		float const full_px = NukeFxMath::Full_Radius_Px(e.RadiusCells);
		if (full_px < 12.0f) {
			continue;
		}
		Coord g = e.At;
		g.Z = Map.Get_Height_GL(e.At);
		if (!On_View(g, full_px * 1.45f + 220.0f)) {
			continue;
		}

		bool const center_seen = Visible(g);
		float const seed = ShaderFX::Hash(e.Seed, 19u);
		float cx = 0.0f, cy_ground = 0.0f;
		Project(g, cx, cy_ground);
		float const cz_ground = Ground_Depth(g, 5.0f);

		// Stage 0: Pre-detonation hypersonic atmospheric re-entry warhead streak (-14 .. 0 frames).
		float const re_u = NukeFxMath::Reentry_Progress(age);
		if (re_u >= 0.0f) {
			if (center_seen && GpuCfx_Can_Record(5)) {
				float const rem = 1.0f - re_u;
				float const wx = cx + LNK::REENTRY_DX_PX * rem;
				float const wy = cy_ground + LNK::REENTRY_DY_PX * rem;
				float dir_x = -LNK::REENTRY_DX_PX;
				float dir_y = -LNK::REENTRY_DY_PX;
				float const dlen = std::sqrt(dir_x * dir_x + dir_y * dir_y);
				dir_x /= std::max(dlen, 1.0f);
				dir_y /= std::max(dlen, 1.0f);
				float const wake = LNK::REENTRY_WAKE_PX * (0.45f + 0.55f * re_u);
				float const tx = wx - dir_x * wake;
				float const ty = wy - dir_y * wake;
				float const wz = cz_ground - (cy_ground - wy) - 18.0f;
				float const tz = cz_ground - (cy_ground - ty) - 18.0f;

				GpuCfxShape trail;
				trail.List = GPU_CFX_LIGHT;
				trail.Blend = GPU_CFX_SCREEN;
				trail.Kind = GPU_CFX_RAIL;
				trail.Seed = seed;
				trail.Time = now;
				trail.R = 1.00f;
				trail.G = 0.62f;
				trail.B = 0.22f;
				trail.A = (0.72f + 0.28f * re_u) * flash_k;
				trail.P[1] = 2.4f;
				trail.P[2] = 12.5f;
				trail.P[3] = 0.35f;
				GpuCfx_Line(trail, tx + 0.5f, ty + 0.5f, wx + 0.5f, wy + 0.5f, 18.0f, 4.0f, tz, wz);

				GpuCfxShape cone;
				cone.List = GPU_CFX_LIGHT;
				cone.Blend = GPU_CFX_SCREEN;
				cone.Kind = GPU_CFX_JET;
				cone.Seed = ShaderFX::Hash(e.Seed, 23u);
				cone.Time = now;
				cone.R = 1.00f;
				cone.G = 0.78f;
				cone.B = 0.36f;
				cone.A = 0.92f * flash_k;
				cone.P[0] = 52.0f;
				cone.P[1] = 4.2f;
				GpuCfx_Oriented(cone, wx + 0.5f, wy + 0.5f, -dir_x, -dir_y, -5.0f, 54.0f, 14.0f, wz, wz - dir_y * 54.0f);

				GpuCfxShape tip;
				tip.List = GPU_CFX_LIGHT;
				tip.Blend = GPU_CFX_SCREEN;
				tip.Kind = GPU_CFX_GLINT;
				tip.Seed = ShaderFX::Hash(e.Seed, 29u);
				tip.Age = re_u;
				tip.Time = now;
				tip.R = 1.00f;
				tip.G = 0.90f;
				tip.B = 0.68f;
				tip.A = 0.95f * flash_k;
				tip.P[0] = 6.5f;
				tip.P[1] = 0.25f;
				GpuCfx_Box(tip, wx + 0.5f, wy + 0.5f, 18.0f + 10.0f * re_u, 14.0f + 8.0f * re_u, wz - 2.0f);

				// Growing pre-impact thermal spot on Ground Zero.
				Glow_Box(cx, cy_ground, 16.0f + 38.0f * re_u * re_u, 9.0f + 20.0f * re_u * re_u,
					1.00f, 0.56f, 0.16f, 0.65f * re_u * re_u * flash_k, cz_ground - 1.0f, now, 1.5f);
			}
			continue;
		}

		float const mach_share = NukeFxMath::Mach_Blast_Radius_Share(age);
		float const mach_px = std::max(14.0f, full_px * mach_share);
		float const dflash = NukeFxMath::Double_Flash_Intensity(age, reduced);

		// Stage 1: Molten trinitite Ground Zero crater & radial charred blast apron (GROUND list, before sprites).
		float const crater_env = NukeFxMath::Crater_Envelope(age);
		if (crater_env > 0.005f && GpuCfx_Can_Record(1)) {
			float const crater_rx = std::min(NukeFxMath::Crater_Radius_Px(full_px), mach_px * 1.04f);
			GpuCfxShape crater;
			crater.List = GPU_CFX_GROUND;
			crater.Blend = GPU_CFX_ALPHA;
			crater.Kind = GPU_CFX_NUKE;
			crater.Seed = seed;
			crater.Age = std::clamp(age / NukeFxMath::CRATER_FRAMES, 0.0f, 1.0f);
			crater.Time = now;
			crater.R = 1.0f;
			crater.G = 1.0f;
			crater.B = 1.0f;
			crater.A = 0.94f * crater_env;
			crater.P[0] = crater_rx;
			crater.P[1] = NukeFxMath::Crater_Molten_Glow(age);
			crater.P[2] = 2.0f;
			crater.P[3] = sun_vx;
			crater.P[4] = sun_vy;
			GpuCfx_Box(crater, cx + 0.5f, cy_ground + 0.5f, crater_rx, crater_rx * 0.5f, GPU_CFX_NO_DEPTH);
		}

		// Stage 2: Full-AOE (1.00 * full_px = 11-cell) terrain-climbing Mach dust & fire-skirt front + surging billows.
		if (age < NukeFxMath::MACH_TOTAL_FRAMES + 6.0f) {
			float const v = std::clamp(age / (NukeFxMath::MACH_TOTAL_FRAMES + 6.0f), 0.0f, 1.0f);
			float const fade = std::pow(1.0f - v, 1.25f);
			float const ramp = Ion_Ramp(age * 2.5f);
			float const fire_mix = std::clamp(1.0f - age / 18.0f, 0.0f, 1.0f);
			float const shell_px = std::clamp(22.0f + mach_px * 0.14f * (1.0f - 0.35f * v), 16.0f, 64.0f);

			constexpr int NF = LNK::FRONT_PIECES;
			if (GpuCfx_Can_Record(NF)) {
				float ix[NF + 1], iy[NF + 1], iz[NF + 1];
				float ox[NF + 1], oy[NF + 1], oz[NF + 1], olift[NF + 1];
				float dust_lobe[NF + 1], r_loc[NF + 1];
				Coord pt_mid[NF + 1];
				bool seen[NF + 1];

				for (int i = 0; i <= NF; i++) {
					float const phi = 6.2831853f * static_cast<float>(i) / static_cast<float>(NF);
					float const warp = 0.96f + 0.06f * std::sin(phi * 3.0f + seed * 19.0f) + 0.03f * std::cos(phi * 7.0f - v * 4.0f);
					float const r_mid = std::max(8.0f, mach_px * std::min(warp, 1.02f));
					float const r_in = std::max(2.0f, r_mid - 0.60f * shell_px);
					float const r_out = r_mid + 0.40f * shell_px;

					Coord const p_in = Front_Point(g, r_in, phi);
					Coord const p_out = Front_Point(g, r_out, phi);
					pt_mid[i] = Front_Point(g, r_mid, phi);
					r_loc[i] = r_mid;
					seen[i] = Visible(p_in) && Visible(p_out);

					Project(p_in, ix[i], iy[i]);
					Project(p_out, ox[i], oy[i]);
					iz[i] = Ground_Depth(p_in, 4.0f);
					float const oz_g = Ground_Depth(p_out, 4.0f);

					float const lb = 0.72f + 0.28f * ShaderFX::Hash(e.Seed, 100u + static_cast<unsigned>(i));
					dust_lobe[i] = lb * std::max(0.35f, Ground_Dust_Share(pt_mid[i]));
					float const near_share = 0.52f + 0.48f * (0.5f + 0.5f * std::sin(phi));
					olift[i] = std::min(shell_px * 0.27f, (14.0f + 16.0f * (1.0f - 0.45f * v)) * near_share * ramp);
					oz[i] = oz_g - olift[i];
				}

				for (int i = 0; i < NF; i++) {
					if (!seen[i] || !seen[i + 1]) {
						continue;
					}
					float sr = 0.55f, sg = 0.48f, sb = 0.38f;
					Soil_Colour(Snow_Ground(pt_mid[i]), 1.0f, sr, sg, sb);
					sr = std::min(1.0f, sr * (1.0f - 0.45f * fire_mix) + 1.00f * fire_mix * 0.75f);
					sg = std::min(1.0f, sg * (1.0f - 0.45f * fire_mix) + 0.56f * fire_mix * 0.75f);
					sb = std::min(1.0f, sb * (1.0f - 0.45f * fire_mix) + 0.16f * fire_mix * 0.75f);

					float const a0 = 6.2831853f * static_cast<float>(i) / static_cast<float>(NF);
					float const a1 = 6.2831853f * static_cast<float>(i + 1) / static_cast<float>(NF);
					GpuCfxShape wall;
					wall.List = GPU_CFX_WORLD;
					wall.Blend = GPU_CFX_ALPHA;
					wall.Kind = GPU_CFX_SHOCK_FRONT;
					wall.Seed = seed;
					wall.Age = v * 0.85f;
					wall.Time = now;
					wall.R = sr;
					wall.G = sg;
					wall.B = sb;
					wall.A = std::min(0.94f, 0.96f * fade * ramp);
					wall.P[0] = 0.5f * (r_loc[i] + r_loc[i + 1]);
					wall.P[1] = dust_lobe[i];
					wall.P[2] = 0.0f;
					wall.P[3] = dust_lobe[i + 1];
					wall.P[4] = a0;
					float const qx[4] = { ix[i] + 0.5f, ix[i + 1] + 0.5f, ox[i + 1] + 0.5f, ox[i] + 0.5f };
					float const qy[4] = { iy[i] + 0.5f, iy[i + 1] + 0.5f, oy[i + 1] - olift[i + 1] + 0.5f, oy[i] - olift[i] + 0.5f };
					float const qlx[4] = { a0, a1, a1, a0 };
					float const qly[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
					float const qz[4] = { iz[i], iz[i + 1], oz[i + 1], oz[i] };
					GpuCfx_Quad(wall, qx, qy, qlx, qly, qz);
				}
			}

			// Surging scoured dust & fire-lit smoke billows trailing across the entire 11-cell blast circle.
			for (int b = 0; b < LNK::DUST_BILLOWS && GpuCfx_Can_Record(1); b++) {
				float const h1 = ShaderFX::Hash(e.Seed, 200u + static_cast<unsigned>(b));
				float const h2 = ShaderFX::Hash(e.Seed, 240u + static_cast<unsigned>(b));
				float const h3 = ShaderFX::Hash(e.Seed, 280u + static_cast<unsigned>(b));
				float const phi = (static_cast<float>(b) + (h1 - 0.5f) * 0.75f) * (6.2831853f / static_cast<float>(LNK::DUST_BILLOWS));
				float const r_puff = mach_px * (0.72f + 0.28f * h2);
				Coord bp = Front_Point(g, r_puff, phi);
				bp.X += static_cast<int>(wind_e * age * 1.4f);
				bp.Y -= static_cast<int>(wind_n * age * 1.4f);
				if (!Visible(bp)) {
					continue;
				}
				bp.Z += static_cast<int>(18.0f + 58.0f * v * (0.6f + 0.4f * h3));
				float bx = 0.0f, by = 0.0f;
				Project(bp, bx, by);
				float sr = 0.50f, sg = 0.45f, sb = 0.37f;
				Soil_Colour(Snow_Ground(bp), 1.0f, sr, sg, sb);
				float const rad = (16.0f + 28.0f * std::sqrt(v)) * (0.80f + 0.45f * h3);
				GpuCfxShape puff;
				puff.List = GPU_CFX_WORLD;
				puff.Blend = GPU_CFX_ALPHA;
				puff.Kind = GPU_CFX_PUFF;
				puff.Seed = h1;
				puff.Age = v;
				puff.Time = now;
				puff.R = sr * 0.86f;
				puff.G = sg * 0.84f;
				puff.B = sb * 0.82f;
				puff.A = 0.72f * fade * ramp;
				puff.P[0] = rad;
				puff.P[2] = 0.68f;
				puff.P[3] = std::clamp(0.85f * (1.0f - v * 0.8f), 0.0f, 1.0f);
				GpuCfx_Box(puff, bx + 0.5f, by + 0.5f, rad, rad * 0.78f, Depth(bp, 8.0f));
			}
		}

		// Stage 3: Full-AOE (11-cell) supersonic Mach thermal shock dome, Wilson vapor cloud & N-wave refraction.
		float const mach_env = NukeFxMath::Mach_Dome_Envelope(age);
		if (mach_env > 0.005f) {
			float const mach_u = std::clamp(age / NukeFxMath::MACH_TOTAL_FRAMES, 0.0f, 1.0f);
			float const mach_lift = NukeFxMath::Dome_Apex_Lift_Px(mach_px, mach_u);
			GpuCfxShape mach_dome;
			mach_dome.List = GPU_CFX_LIGHT;
			mach_dome.Blend = GPU_CFX_SCREEN;
			mach_dome.Kind = GPU_CFX_NUKE;
			mach_dome.Seed = ShaderFX::Hash(e.Seed, 37u);
			mach_dome.Age = mach_u;
			mach_dome.Time = now;
			mach_dome.R = 1.0f;
			mach_dome.G = 0.75f;
			mach_dome.B = 0.35f;
			mach_dome.A = 0.94f * mach_env * (reduced ? 0.76f : 1.0f);
			mach_dome.P[0] = mach_px;
			mach_dome.P[1] = NukeFxMath::Wilson_Vapor_Envelope(age);
			mach_dome.P[2] = 1.0f;
			mach_dome.P[3] = flash_k;
			mach_dome.P[4] = NukeFxMath::Mach_Boundary_Surge(age);
			Draw_Nuke_Dome_Mesh(mach_dome, g, cx, cy_ground, cz_ground, mach_px, 0.0f, mach_lift, center_seen);

			if (GpuPost_Fx_Scene_Recording()) {
				float const half_px = LNK::BEND_HALF_PX * std::clamp(full_px / 320.0f, 0.55f, 1.20f);
				float const quad = mach_px + half_px + 4.0f;
				float const bend = LNK::BEND_PX * mach_env * Ion_Ramp(age * 2.5f) * (reduced ? 0.55f : 1.0f);
				if (bend > 0.05f && Ring_Seen(g, quad / LEPTONS_TO_PX)) {
					float const rz = 32768.0f - cy_ground + Ground_Depth(g, 4.0f);
					GpuPost_Fx_Scene_Ring(cx + 0.5f, cy_ground + 0.5f, quad, mach_px / quad, half_px / quad, bend, seed, rz);
				}
			}
		}

		// Stage 4: Towering 30-degree isometric 3D raymarched Mushroom Cloud + 3D world-space base & rim billows.
		float const plume_env = NukeFxMath::Plume_Envelope(age);
		if (plume_env > 0.005f && GpuCfx_Can_Record(24)) {
			float const prog = std::max(0.0f, NukeFxMath::Plume_Progress(age));
			float const plume_h = NukeFxMath::Plume_Height_Px(full_px, age);
			float const plume_hw = NukeFxMath::Plume_Half_Width_Px(full_px, age);
			float const fire_heat = NukeFxMath::Plume_Fire_Heat(age);

			// 3D world-space afterwind dust billows swirling inward around Ground Zero (interleaved in 3D depth).
			for (int b = 0; b < 18 && GpuCfx_Can_Record(1); b++) {
				float const h1 = ShaderFX::Hash(e.Seed, 410u + static_cast<unsigned>(b));
				float const h2 = ShaderFX::Hash(e.Seed, 450u + static_cast<unsigned>(b));
				float const h3 = ShaderFX::Hash(e.Seed, 490u + static_cast<unsigned>(b));
				float const cyc = std::fmod(now * (0.36f + 0.18f * h1) + h2, 1.0f);
				// Spirals inward from 3.4 cells toward the stem throat and climbs up into the column base!
				float const phi = (static_cast<float>(b) * 0.34906585f) + cyc * 1.15f + h3 * 0.5f;
				float const dist_px = full_px * (0.34f * (1.0f - 0.62f * cyc)) * (0.85f + 0.30f * h1);
				Coord bp = Front_Point(g, dist_px, phi);
				if (!Visible(bp)) {
					continue;
				}
				bp.Z += static_cast<int>(12.0f + 135.0f * std::pow(cyc, 1.65f));
				float bx = 0.0f, by = 0.0f;
				Project(bp, bx, by);
				float sr = 0.48f, sg = 0.43f, sb = 0.36f;
				Soil_Colour(Snow_Ground(bp), 1.0f, sr, sg, sb);
				float const rad = (18.0f + 18.0f * std::sin(cyc * 3.14159265f)) * (0.80f + 0.40f * h3);

				GpuCfxShape sw;
				sw.List = GPU_CFX_WORLD;
				sw.Blend = GPU_CFX_ALPHA;
				sw.Kind = GPU_CFX_PUFF;
				sw.Seed = h1;
				sw.Age = cyc;
				sw.Time = now;
				sw.R = sr * 0.78f * sun_r;
				sw.G = sg * 0.76f * sun_g;
				sw.B = sb * 0.74f * sun_b;
				sw.A = 0.68f * plume_env * std::sin(cyc * 3.14159265f) * (1.0f - 0.25f * prog);
				sw.P[0] = rad;
				sw.P[2] = 0.72f;
				sw.P[3] = std::clamp(fire_heat * (0.35f + 0.55f * cyc), 0.0f, 0.95f);
				GpuCfx_Box(sw, bx + 0.5f, by + 0.5f, rad, rad * 0.76f, Depth(bp, 7.0f));
			}

			// Ground Zero projects to y_quad = 0.18; pass isotropic vertical aspect ratio (total_quad_h / plume_hw) in P[4]!
			float const drift_x = wind_e * prog * 14.0f;
			float const below_px = plume_h * (0.18f / 0.82f);
			float const total_quad_h = plume_h + below_px;
			float const px0 = cx + drift_x - plume_hw + 0.5f;
			float const px1 = cx + drift_x + plume_hw + 0.5f;
			float const py_bot = cy_ground + below_px + 0.5f;
			float const py_top = cy_ground - plume_h + 0.5f;
			float const z_ground = Ground_Depth(g, 6.0f);
			float const z_bot = z_ground + below_px;
			float const z_top = z_bot - total_quad_h;

			float const qx[4] = { px0, px1, px1, px0 };
			float const qy[4] = { py_top, py_top, py_bot, py_bot };
			float const qlx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
			float const qly[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
			float const qz[4] = { z_top, z_top, z_bot, z_bot };

			GpuCfxShape cloud;
			cloud.List = GPU_CFX_LIGHT;
			cloud.Blend = GPU_CFX_ALPHA;
			cloud.Kind = GPU_CFX_NUKE;
			cloud.Seed = ShaderFX::Hash(e.Seed, 53u);
			cloud.Age = prog;
			cloud.Time = now;
			cloud.R = sun_r;
			cloud.G = sun_g;
			cloud.B = sun_b;
			cloud.A = plume_env;
			cloud.P[0] = plume_hw;
			cloud.P[1] = fire_heat * (reduced ? 0.76f : 1.0f);
			cloud.P[2] = 3.0f;
			cloud.P[3] = sun_vx;
			cloud.P[4] = total_quad_h / std::max(plume_hw, 1.0f);
			GpuCfx_Quad(cloud, qx, qy, qlx, qly, qz);

			// Swirling incandescent embers & glowing ash motes drawn up the 3D stem and tumbling around the 3D torus rim.
			if (center_seen && fire_heat > 0.06f) {
				for (int m = 0; m < LNK::PLUME_EMBERS && _Motes < ShaderFxLook::Tib::MAX_MOTES && GpuCfx_Can_Record(1); m++) {
					float const h1 = ShaderFX::Hash(e.Seed, 310u + static_cast<unsigned>(m));
					float const h2 = ShaderFX::Hash(e.Seed, 350u + static_cast<unsigned>(m));
					float const h3 = ShaderFX::Hash(e.Seed, 390u + static_cast<unsigned>(m));
					float const cyc = std::fmod(now * (0.42f + 0.25f * h1) + h2, 1.0f);
					float const ang3d = now * 1.35f + h3 * 6.2831853f;
					float const rad3d = (cyc < 0.58f)
						? (0.10f + 0.08f * cyc) * plume_hw
						: (0.16f + 0.48f * ((cyc - 0.58f) / 0.42f)) * plume_hw;
					float const ex = cx + drift_x + std::cos(ang3d) * rad3d;
					float const ey = cy_ground - plume_h * (0.04f + 0.72f * std::pow(cyc, 0.80f)) + std::sin(ang3d) * rad3d * 0.50f;
					float const ez = z_ground - (cy_ground - ey) - std::sin(ang3d) * rad3d * 0.55f - 8.0f;

					GpuCfxShape ember;
					ember.List = GPU_CFX_LIGHT;
					ember.Blend = GPU_CFX_SCREEN;
					ember.Kind = GPU_CFX_MOTE;
					ember.Seed = h1;
					ember.Time = now;
					ember.R = 1.00f;
					ember.G = 0.58f + 0.30f * h2;
					ember.B = 0.14f;
					ember.A = 0.85f * plume_env * fire_heat * std::sin(cyc * 3.14159265f) * flash_k;
					ember.P[0] = 0.35f;
					ember.P[1] = 2.2f;
					ember.P[2] = 1.0f;
					float const er = 2.4f + 2.6f * h3;
					GpuCfx_Box(ember, ex + 0.5f, ey + 0.5f, er, er, ez);
					_Motes++;
				}
			}
		}

		// Stage 5: 3D boiling Ground Zero nuclear fireball hemisphere lifting smoothly into the Mushroom Cap (0 .. 68 frames).
		float const fb_env = NukeFxMath::Fireball_Envelope(age);
		if (fb_env > 0.005f) {
			float const fb_u = std::clamp(age / NukeFxMath::FIREBALL_FRAMES, 0.0f, 1.0f);
			float const fb_px = std::max(14.0f, full_px * NukeFxMath::Fireball_Radius_Share(age));
			float const fb_lift = NukeFxMath::Fireball_Lift_Px(full_px, age);
			float const fb_apex = NukeFxMath::Dome_Apex_Lift_Px(fb_px, fb_u * 0.5f);

			GpuCfxShape fb;
			fb.List = GPU_CFX_LIGHT;
			fb.Blend = GPU_CFX_ALPHA;
			fb.Kind = GPU_CFX_NUKE;
			fb.Seed = ShaderFX::Hash(e.Seed, 61u);
			fb.Age = fb_u;
			fb.Time = now;
			fb.R = 1.0f;
			fb.G = 0.85f;
			fb.B = 0.55f;
			fb.A = fb_env;
			fb.P[0] = fb_px;
			fb.P[1] = std::clamp((age - 4.0f) / (NukeFxMath::FIREBALL_FRAMES * 0.82f), 0.0f, 1.0f);
			fb.P[2] = 0.0f;
			fb.P[3] = flash_k;
			fb.P[4] = dflash;
			Draw_Nuke_Dome_Mesh(fb, g, cx, cy_ground, cz_ground, fb_px, fb_lift, fb_apex, center_seen);

			if (center_seen && GpuCfx_Can_Record(1)) {
				Glow_Box(cx, cy_ground - fb_lift - fb_apex * 0.42f, fb_px * 1.42f, fb_px * 0.96f,
					1.00f, 0.56f, 0.14f, std::min(0.92f, 0.78f * fb_env * flash_k),
					cz_ground - (fb_lift + fb_apex) * 1.35f - 2.0f, now, 1.25f);
			}
		}

		// Stage 6: Bhangmeter nuclear double-flash optical bloom & horizontal ignition flare (0 .. 26 frames).
		if (dflash > 0.01f && center_seen && GpuCfx_Can_Record(2)) {
			float const bloom_rx = full_px * (0.72f + 0.48f * dflash);
			Glow_Box(cx, cy_ground - 26.0f, bloom_rx, bloom_rx * 0.62f,
				1.00f, 0.92f, 0.72f, std::min(0.94f, 0.88f * dflash),
				cz_ground - 120.0f, now, 1.15f);

			if (age < 12.0f) {
				float const sf = (1.0f - age / 12.0f) * dflash;
				GpuCfxShape spike;
				spike.List = GPU_CFX_LIGHT;
				spike.Blend = GPU_CFX_SCREEN;
				spike.Kind = GPU_CFX_GLINT;
				spike.Seed = ShaderFX::Hash(e.Seed, 73u);
				spike.Age = sf;
				spike.Time = now;
				spike.R = 1.00f;
				spike.G = 0.94f;
				spike.B = 0.78f;
				spike.A = std::min(0.95f, 0.92f * sf);
				spike.P[0] = 9.0f;
				spike.P[1] = 0.0f;
				GpuCfx_Box(spike, cx + 0.5f, cy_ground - 22.0f + 0.5f, full_px * 0.85f, full_px * 0.24f, cz_ground - 140.0f);
			}
		}
	}
}

void Nuke_Lights(float alpha)
{
	bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	float const flash_k = reduced ? 0.52f : 1.0f;

	for (int idx = 0; idx < LNK::NUKE_SLOTS; idx++) {
		NukeEvent const & e = _NukeEvents[idx];
		if (!e.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - e.DetonateFrame) + alpha;
		if (age < -NukeFxMath::REENTRY_FRAMES || age >= NukeFxMath::TOTAL_EVENT_FRAMES) {
			continue;
		}
		Coord g = e.At;
		g.Z = Map.Get_Height_GL(e.At);
		float const r_cells = static_cast<float>(e.RadiusCells);
		float const full_px = NukeFxMath::Full_Radius_Px(e.RadiusCells);

		// Pre-detonation descending warhead light.
		float const re_u = NukeFxMath::Reentry_Progress(age);
		if (re_u >= 0.0f) {
			if (Visible(g)) {
				Coord lp = g;
				lp.Z += static_cast<int>((1.0f - re_u) * 620.0f + 90.0f);
				Nuke_Flash_Light(lp, static_cast<float>(CELL_LEPTON) * 6.5f, 1.00f, 0.76f, 0.36f,
					(0.45f + 0.55f * re_u) * flash_k);
			}
			continue;
		}

		// 1. Ground Zero bhangmeter double-flash & core fireball light covering the full blast basin.
		float const dflash = NukeFxMath::Double_Flash_Intensity(age, reduced);
		float const fb_env = NukeFxMath::Fireball_Envelope(age);
		float const core_s = std::max(dflash * LNK::FLASH_LIGHT_STRENGTH, fb_env * 0.95f * flash_k);
		if (core_s > 0.02f && Visible(g)) {
			Coord lp = g;
			lp.Z += 240;
			float const reach = static_cast<float>(CELL_LEPTON) * (r_cells + 4.5f);
			float const white_mix = std::clamp(dflash, 0.0f, 1.0f);
			Nuke_Flash_Light(lp, reach,
				1.00f,
				0.58f + 0.38f * white_mix,
				0.18f + 0.68f * white_mix,
				core_s);
		}

		// 2. High-altitude ascending Mushroom Cap firelight casting dramatic high-angle warm glow across roofs & cliffs.
		float const plume_env = NukeFxMath::Plume_Envelope(age);
		float const fire_heat = NukeFxMath::Plume_Fire_Heat(age);
		float const plume_s = LNK::PLUME_LIGHT_STRENGTH * plume_env * fire_heat * flash_k;
		if (plume_s > 0.02f && Visible(g)) {
			float const prog = std::max(0.0f, NukeFxMath::Plume_Progress(age));
			Coord hp = g;
			hp.Z += static_cast<int>(240.0f + 520.0f * (1.0f - std::pow(1.0f - prog, 2.0f)));
			Nuke_Flash_Light(hp, static_cast<float>(CELL_LEPTON) * (r_cells + 3.5f),
				1.00f, 0.52f, 0.14f, plume_s);
		}

		// 3. Six travelling perimeter wavefront lights riding the expanding 11-cell Mach shockfront.
		float const mach_env = NukeFxMath::Mach_Dome_Envelope(age);
		if (mach_env > 0.02f && e.RadiusCells >= 4) {
			float const wave_px = full_px * NukeFxMath::Mach_Blast_Radius_Share(age) * 0.95f;
			float const surge = NukeFxMath::Mach_Boundary_Surge(age);
			float const ws = LNK::WAVE_LIGHT_STRENGTH * mach_env * (0.82f + 0.28f * surge) * flash_k;
			float const lreach = static_cast<float>(CELL_LEPTON) * std::min(6.5f, r_cells * 0.45f + 1.2f);
			for (int n = 0; n < LNK::WAVE_LIGHTS; n++) {
				float const phi = 6.2831853f * static_cast<float>(n) / static_cast<float>(LNK::WAVE_LIGHTS) + age * 0.015f;
				Coord wp = Front_Point(g, wave_px, phi);
				if (Visible(wp)) {
					wp.Z += 130;
					Nuke_Flash_Light(wp, lreach, 1.00f, 0.66f, 0.24f, ws);
				}
			}
		}
	}
}

namespace LLT = ShaderFxLook::LiqTib;

struct LiqTibEvent
{
	bool Used = false;
	Coord At;
	int RadiusCells = LiqTibFxMath::DEFAULT_RADIUS_CELLS;
	int DetonateFrame = 0;
	unsigned Seed = 0;
};

LiqTibEvent _LiqTibEvents[LLT::SLOTS];
int _LiqTibEventHead = 0;

void Draw_LiqTib_Detonations(float now, float alpha)
{
	if (Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return;
	}
	bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	float const flash_k = reduced ? 0.52f : 1.0f;

	float wind_e = 1.0f, wind_n = 0.0f;
	IonStormClass::Render_Wind(wind_e, wind_n);

	GpuSunState sun;
	float sun_r = 1.0f, sun_g = 0.98f, sun_b = 0.94f;
	float sun_vx = -0.62f, sun_vy = 0.45f;
	if (GpuSprite_Get_Sun(sun)) {
		sun_r = std::clamp(0.45f + 0.65f * sun.Rgb[0], 0.40f, 1.15f);
		sun_g = std::clamp(0.45f + 0.65f * sun.Rgb[1], 0.40f, 1.15f);
		sun_b = std::clamp(0.42f + 0.65f * sun.Rgb[2], 0.38f, 1.12f);
		float const vlen = std::sqrt(sun.View[0] * sun.View[0] + sun.View[1] * sun.View[1]);
		if (vlen > 0.01f) {
			sun_vx = sun.View[0] / vlen;
			sun_vy = -sun.View[1] / vlen;
		}
	}

	for (int idx = 0; idx < LLT::SLOTS; idx++) {
		LiqTibEvent & e = _LiqTibEvents[idx];
		if (!e.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - e.DetonateFrame) + alpha;
		if (age < -LiqTibFxMath::MISSILE_FRAMES) {
			continue;
		}
		if (age >= LiqTibFxMath::TOTAL_EVENT_FRAMES) {
			e.Used = false;
			continue;
		}
		float const full_px = LiqTibFxMath::Full_Radius_Px(e.RadiusCells);
		if (full_px < 12.0f) {
			continue;
		}
		Coord g = e.At;
		g.Z = Map.Get_Height_GL(e.At);
		if (!On_View(g, full_px * 1.45f + 240.0f)) {
			continue;
		}

		bool const center_seen = Visible(g);
		float const seed = ShaderFX::Hash(e.Seed, 23u);
		float cx = 0.0f, cy_ground = 0.0f;
		Project(g, cx, cy_ground);
		float const cz_ground = Ground_Depth(g, 5.0f);

		// Stage 0: Incoming pressurized Liquid-Tiberium missile descent trailing emerald aerosol droplets (-14 .. 0 frames).
		float const ms_u = LiqTibFxMath::Missile_Progress(age);
		if (ms_u >= 0.0f) {
			if (center_seen && GpuCfx_Can_Record(10)) {
				float const rem = 1.0f - ms_u;
				float const wx = cx + LLT::MISSILE_DX_PX * rem;
				float const wy = cy_ground + LLT::MISSILE_DY_PX * rem;
				float dir_x = -LLT::MISSILE_DX_PX;
				float dir_y = -LLT::MISSILE_DY_PX;
				float const dlen = std::sqrt(dir_x * dir_x + dir_y * dir_y);
				dir_x /= std::max(dlen, 1.0f);
				dir_y /= std::max(dlen, 1.0f);
				float const wake = LLT::MISSILE_WAKE_PX * (0.45f + 0.55f * ms_u);
				float const tx = wx - dir_x * wake;
				float const ty = wy - dir_y * wake;
				float const wz = cz_ground - (cy_ground - wy) - 18.0f;
				float const tz = cz_ground - (cy_ground - ty) - 18.0f;

				GpuCfxShape trail;
				trail.List = GPU_CFX_LIGHT;
				trail.Blend = GPU_CFX_SCREEN;
				trail.Kind = GPU_CFX_RAIL;
				trail.Seed = seed;
				trail.Time = now;
				trail.R = 0.16f;
				trail.G = 1.00f;
				trail.B = 0.36f;
				trail.A = (0.76f + 0.24f * ms_u) * flash_k;
				trail.P[1] = 2.5f;
				trail.P[2] = 13.5f;
				trail.P[3] = 0.42f;
				GpuCfx_Line(trail, tx + 0.5f, ty + 0.5f, wx + 0.5f, wy + 0.5f, 19.0f, 4.0f, tz, wz);

				GpuCfxShape cone;
				cone.List = GPU_CFX_LIGHT;
				cone.Blend = GPU_CFX_SCREEN;
				cone.Kind = GPU_CFX_JET;
				cone.Seed = ShaderFX::Hash(e.Seed, 29u);
				cone.Time = now;
				cone.R = 0.42f;
				cone.G = 1.00f;
				cone.B = 0.48f;
				cone.A = 0.96f * flash_k;
				cone.P[0] = 74.0f;
				cone.P[1] = 6.2f;
				GpuCfx_Oriented(cone, wx + 0.5f, wy + 0.5f, -dir_x, -dir_y, -6.0f, 76.0f, 19.0f, wz, wz - dir_y * 76.0f);

				// Faceted emerald Liquid-Tiberium warhead body diving ahead of the pressurized contrail.
				GpuCfxShape body;
				body.List = GPU_CFX_LIGHT;
				body.Blend = GPU_CFX_SCREEN;
				body.Kind = GPU_CFX_SHARD;
				body.Seed = ShaderFX::Hash(e.Seed, 30u);
				body.Time = now;
				body.R = 0.34f;
				body.G = 1.00f;
				body.B = 0.46f;
				body.A = 0.98f * flash_k;
				body.P[0] = 30.0f;
				body.P[1] = 5.4f;
				GpuCfx_Oriented(body, wx + 0.5f, wy + 0.5f, -dir_x, -dir_y, -6.0f, 34.0f, 9.5f, wz - 1.5f, wz - 1.5f);

				GpuCfxShape tip;
				tip.List = GPU_CFX_LIGHT;
				tip.Blend = GPU_CFX_SCREEN;
				tip.Kind = GPU_CFX_GLINT;
				tip.Seed = ShaderFX::Hash(e.Seed, 31u);
				tip.Age = ms_u;
				tip.Time = now;
				tip.R = 0.72f;
				tip.G = 1.00f;
				tip.B = 0.78f;
				tip.A = 0.96f * flash_k;
				tip.P[0] = 6.8f;
				tip.P[1] = -0.25f;
				GpuCfx_Box(tip, wx + 0.5f, wy + 0.5f, 19.0f + 10.0f * ms_u, 15.0f + 8.0f * ms_u, wz - 2.0f);

				// Shedding glowing green Liquid-T droplets along the wake.
				for (int d = 0; d < 6 && _Motes < ShaderFxLook::Tib::MAX_MOTES && GpuCfx_Can_Record(1); d++) {
					float const hd = ShaderFX::Hash(e.Seed, 80u + static_cast<unsigned>(d));
					float const back = (static_cast<float>(d) + 0.5f) / 6.0f * wake;
					float const jx = (ShaderFX::Hash(e.Seed, 90u + static_cast<unsigned>(d)) - 0.5f) * 14.0f;
					GpuCfxShape drop;
					drop.List = GPU_CFX_LIGHT;
					drop.Blend = GPU_CFX_SCREEN;
					drop.Kind = GPU_CFX_MOTE;
					drop.Seed = hd;
					drop.Time = now;
					drop.R = 0.24f;
					drop.G = 1.00f;
					drop.B = 0.40f;
					drop.A = 0.85f * (1.0f - back / std::max(wake, 1.0f)) * flash_k;
					drop.P[0] = 0.30f;
					drop.P[1] = 2.5f;
					drop.P[2] = 1.0f;
					GpuCfx_Box(drop, wx - dir_x * back + jx + 0.5f, wy - dir_y * back + 0.5f, 3.6f, 3.6f, wz + back * 0.5f);
					_Motes++;
				}

				// Sub-surface emerald catalyst resonance glow intensifying at Ground Zero prior to impact.
				Glow_Box(cx, cy_ground, 18.0f + 44.0f * ms_u * ms_u, 10.0f + 22.0f * ms_u * ms_u,
					0.12f, 0.98f, 0.32f, 0.72f * ms_u * ms_u * flash_k, cz_ground - 1.0f, now, 1.4f);
			}
			continue;
		}

		float const shock_share = LiqTibFxMath::Shock_Radius_Share(age);
		float const shock_px = std::max(14.0f, full_px * shock_share);
		float const eflash = LiqTibFxMath::Emerald_Flash_Intensity(age, reduced);

		// Stage 1: C&C 3 Sub-Critical Implosion Pinch (0 .. 3.5 frames) pulling energy inward before eruption!
		float const pinch_share = LiqTibFxMath::Implosion_Pinch_Share(age);
		if (pinch_share > 0.0f && center_seen && GpuCfx_Can_Record(4)) {
			float const prx = full_px * pinch_share;
			GpuCfxShape iring;
			iring.List = GPU_CFX_LIGHT;
			iring.Blend = GPU_CFX_SCREEN;
			iring.Kind = GPU_CFX_RING;
			iring.Seed = seed;
			iring.Age = age / LiqTibFxMath::IMPLOSION_FRAMES;
			iring.Time = now;
			iring.R = 0.30f;
			iring.G = 1.00f;
			iring.B = 0.48f;
			iring.A = 0.92f * flash_k;
			iring.P[2] = 0.84f;
			iring.P[3] = 0.14f;
			GpuCfx_Box(iring, cx + 0.5f, cy_ground + 0.5f, prx, prx * 0.5f, cz_ground - 6.0f);

			for (int k = 0; k < 5 && _Bolts < LB::MAX_BOLT_SEGMENTS - 2; k++) {
				float const phi = 6.2831853f * static_cast<float>(k) / 5.0f + age * 0.35f;
				Emp_Arc_Styled(cx + std::cos(phi) * prx, cy_ground + std::sin(phi) * prx * 0.5f,
					cx, cy_ground - 6.0f, cz_ground - 4.0f, cz_ground - 10.0f,
					e.Seed + 41u + static_cast<unsigned>(k) * 19u, now, 0.92f * flash_k,
					1.6f, 7.5f, 6.0f, 0.22f, 1.00f, 0.42f);
			}
		}

		// Stage 2: Bubbling Liquid-Ichor cauldron & radial emerald crystal-vein fracture apron (GROUND list).
		float const crater_env = LiqTibFxMath::Crater_Envelope(age);
		if (crater_env > 0.005f && GpuCfx_Can_Record(1)) {
			float const crater_rx = std::min(LiqTibFxMath::Crater_Radius_Px(full_px), shock_px * 1.04f);
			GpuCfxShape crater;
			crater.List = GPU_CFX_GROUND;
			crater.Blend = GPU_CFX_ALPHA;
			crater.Kind = GPU_CFX_LIQTIB;
			crater.Seed = seed;
			crater.Age = std::clamp(age / LiqTibFxMath::CRATER_FRAMES, 0.0f, 1.0f);
			crater.Time = now;
			crater.R = 1.0f;
			crater.G = 1.0f;
			crater.B = 1.0f;
			crater.A = 0.95f * crater_env;
			crater.P[0] = crater_rx;
			crater.P[1] = LiqTibFxMath::Crater_Ichor_Glow(age);
			crater.P[2] = 2.0f;
			crater.P[3] = sun_vx;
			crater.P[4] = sun_vy;
			GpuCfx_Box(crater, cx + 0.5f, cy_ground + 0.5f, crater_rx, crater_rx * 0.5f, GPU_CFX_NO_DEPTH);
		}

		// Stage 3: Smoke-free radial sprays of 3D arcing pressurized Liquid-Tiberium jets (GPU_CFX_CHEM_SPRAY) & faceted crystal shards!
		if (age < LiqTibFxMath::SHOCK_TOTAL_FRAMES + 4.0f) {
			float const lu = std::clamp(age / (LiqTibFxMath::SHOCK_TOTAL_FRAMES + 4.0f), 0.0f, 1.0f);
			float const jet_fade = std::sin(std::min(1.0f, age / 4.0f) * 1.5707963f) * std::pow(1.0f - lu, 1.15f);

			// 22 parabolic 3D arcing pressurized emerald Liquid-Tiberium streams splashing across the 11-cell zone!
			for (int j = 0; j < 22 && GpuCfx_Can_Record(3); j++) {
				float const hj0 = ShaderFX::Hash(e.Seed, 210u + static_cast<unsigned>(j));
				float const hj1 = ShaderFX::Hash(e.Seed, 250u + static_cast<unsigned>(j));
				float const hj2 = ShaderFX::Hash(e.Seed, 290u + static_cast<unsigned>(j));
				float const phi = (static_cast<float>(j) + (hj0 - 0.5f) * 0.75f) * (6.2831853f / 22.0f);
				float const max_reach = full_px * (0.34f + 0.62f * hj1);
				float const peak_arc = 42.0f + 86.0f * hj2;

				// Sliding liquid stream window [s0 .. s1] flying along the parabolic trajectory!
				float const head_s = std::min(1.05f, lu * (1.35f + 0.35f * hj0));
				float const tail_s = std::max(0.0f, head_s - (0.42f + 0.16f * hj2));
				if (head_s > tail_s + 0.03f) {
					constexpr int SEGS = 2;
					for (int sg = 0; sg < SEGS; sg++) {
						float const u_a = tail_s + (head_s - tail_s) * (static_cast<float>(sg) / static_cast<float>(SEGS));
						float const u_b = tail_s + (head_s - tail_s) * (static_cast<float>(sg + 1) / static_cast<float>(SEGS));
						float const ca = std::min(u_a, 1.0f);
						float const cb = std::min(u_b, 1.0f);
						float const xa = cx + std::cos(phi) * max_reach * ca;
						float const ya = cy_ground + std::sin(phi) * max_reach * 0.50f * ca - peak_arc * (4.0f * ca * (1.0f - ca));
						float const xb = cx + std::cos(phi) * max_reach * cb;
						float const yb = cy_ground + std::sin(phi) * max_reach * 0.50f * cb - peak_arc * (4.0f * cb * (1.0f - cb));
						float const za = cz_ground - (cy_ground - ya) * 0.55f - 8.0f;
						float const zb = cz_ground - (cy_ground - yb) * 0.55f - 8.0f;
						float const hw_a = 4.2f + 5.8f * ca;
						float const hw_b = 4.2f + 5.8f * cb;

						GpuCfxShape stream;
						stream.List = GPU_CFX_LIGHT;
						stream.Blend = GPU_CFX_SCREEN;
						stream.Kind = GPU_CFX_CHEM_SPRAY;
						stream.Seed = hj0;
						stream.Age = static_cast<float>(sg) / static_cast<float>(SEGS);
						stream.Time = now;
						stream.R = 0.22f + 0.22f * hj2;
						stream.G = 1.00f;
						stream.B = 0.36f + 0.16f * hj1;
						stream.A = 0.92f * jet_fade * flash_k;
						stream.P[1] = hw_a;
						stream.P[3] = hw_b;
						stream.P[4] = static_cast<float>(sg + 1) / static_cast<float>(SEGS);
						GpuCfx_Line(stream, xa + 0.5f, ya + 0.5f, xb + 0.5f, yb + 0.5f, std::max(hw_a, hw_b) * 1.25f, 3.0f, za, zb);
					}

					// Glowing green liquid-ichor splash puddle droplets where each pressurized jet lands on the ground!
					if (head_s >= 0.94f && head_s <= 1.05f && GpuCfx_Can_Record(1)) {
						float const lx = cx + std::cos(phi) * max_reach;
						float const ly = cy_ground + std::sin(phi) * max_reach * 0.50f;
						GpuCfxShape sp;
						sp.List = GPU_CFX_LIGHT;
						sp.Blend = GPU_CFX_SCREEN;
						sp.Kind = GPU_CFX_SPRAY;
						sp.Seed = hj1;
						sp.Time = now;
						sp.R = 0.24f;
						sp.G = 1.00f;
						sp.B = 0.38f;
						sp.A = 0.88f * jet_fade * flash_k;
						sp.P[2] = 0.9f;
						GpuCfx_Box(sp, lx + 0.5f, ly + 0.5f, 18.0f, 10.0f, cz_ground - 3.0f);
					}
				}
			}

			// Ballistic sprays of razor-sharp faceted emerald Tiberium crystal shards (GPU_CFX_SHARD) hurled out to 1.00 * full_px!
			if (age < 38.0f) {
				float const su = age / 38.0f;
				for (int s_i = 0; s_i < LLT::CRYSTAL_SHARDS && _Tracers < LG::MAX_TRACERS && GpuCfx_Can_Record(1); s_i++) {
					float const h0 = ShaderFX::Hash(e.Seed, 510u + static_cast<unsigned>(s_i));
					float const h1 = ShaderFX::Hash(e.Seed, 560u + static_cast<unsigned>(s_i));
					float const h2 = ShaderFX::Hash(e.Seed, 610u + static_cast<unsigned>(s_i));
					float const ang = (static_cast<float>(s_i) + h0 * 0.85f) * (6.2831853f / static_cast<float>(LLT::CRYSTAL_SHARDS));
					float const reach_px = full_px * (0.38f + 0.62f * h1);
					float const arc_h = (38.0f + 82.0f * h2);
					float const ex = cx + std::cos(ang) * reach_px * su;
					float const ey = cy_ground + std::sin(ang) * reach_px * 0.50f * su - arc_h * (4.0f * su * (1.0f - su));
					float const vx = std::cos(ang) * reach_px;
					float const vy = std::sin(ang) * reach_px * 0.50f - arc_h * 4.0f * (1.0f - 2.0f * su);
					float const vlen = std::max(0.5f, std::sqrt(vx * vx + vy * vy));
					float const tdx = -vx / vlen;
					float const tdy = -vy / vlen;
					float const slen = (12.0f + 10.0f * h1) * (1.0f - 0.28f * su);
					float const shw = 2.2f + 1.5f * h0;
					float const sz = cz_ground - (cy_ground - ey) * 0.45f - 8.0f;

					GpuCfxShape sh;
					sh.List = GPU_CFX_LIGHT;
					sh.Blend = GPU_CFX_SCREEN;
					sh.Kind = GPU_CFX_SHARD;
					sh.Seed = h1;
					sh.Time = now;
					sh.R = 0.22f + 0.25f * h2;
					sh.G = 1.00f;
					sh.B = 0.38f + 0.22f * h0;
					sh.A = 0.96f * (1.0f - su * su) * flash_k;
					sh.P[0] = slen;
					sh.P[1] = shw;
					GpuCfx_Oriented(sh, ex + 0.5f, ey + 0.5f, tdx, tdy, -shw * 1.6f, slen + 2.0f, shw * 2.0f, sz, sz);
					_Tracers++;
				}
			}
		}

		// Stage 4: Full-AOE (11-cell) 3D neon-emerald exothermic shock dome, catalyst ripple, emerald arcs & N-wave refraction.
		float const dome_env = LiqTibFxMath::Shock_Dome_Envelope(age);
		if (dome_env > 0.005f) {
			float const shock_u = std::clamp(age / LiqTibFxMath::SHOCK_TOTAL_FRAMES, 0.0f, 1.0f);
			float const shock_lift = LiqTibFxMath::Dome_Apex_Lift_Px(shock_px, shock_u);
			float const lock_s = LiqTibFxMath::Boundary_Resonance_Surge(age);

			GpuCfxShape edome;
			edome.List = GPU_CFX_LIGHT;
			edome.Blend = GPU_CFX_SCREEN;
			edome.Kind = GPU_CFX_LIQTIB;
			edome.Seed = ShaderFX::Hash(e.Seed, 41u);
			edome.Age = shock_u;
			edome.Time = now;
			edome.R = 0.22f;
			edome.G = 1.00f;
			edome.B = 0.42f;
			edome.A = 0.95f * dome_env * (reduced ? 0.76f : 1.0f);
			edome.P[0] = shock_px;
			edome.P[1] = LiqTibFxMath::Catalyst_Ripple_Share(age);
			edome.P[2] = 1.0f;
			edome.P[3] = flash_k;
			edome.P[4] = lock_s;
			Draw_Nuke_Dome_Mesh(edome, g, cx, cy_ground, cz_ground, shock_px, 0.0f, shock_lift, center_seen);

			// Crackling emerald catalyst plasma discharges dancing along the expanding 11-cell perimeter!
			unsigned const step = static_cast<unsigned>(now * (reduced ? 8.0f : 18.0f));
			for (int n = 0; n < 8 && _Bolts < LB::MAX_BOLT_SEGMENTS - 3; n++) {
				unsigned const k = e.Seed * 43u + static_cast<unsigned>(n) * 167u;
				if (ShaderFX::Hash(k, step) > 0.76f) {
					continue;
				}
				float const phi_a = (static_cast<float>(n) + ShaderFX::Hash(k ^ step, 11u) * 0.8f) * (6.2831853f / 8.0f);
				float const phi_b = phi_a + (0.28f + 0.25f * ShaderFX::Hash(k ^ step, 12u));
				Coord const pa = Front_Point(g, shock_px * 0.97f, phi_a);
				Coord const pb = Front_Point(g, shock_px * 0.97f, phi_b);
				if (!Visible(pa) || !Visible(pb)) {
					continue;
				}
				float xa = 0.0f, ya = 0.0f, xb = 0.0f, yb = 0.0f;
				Project(Coord(pa.X, pa.Y, g.Z), xa, ya);
				Project(Coord(pb.X, pb.Y, g.Z), xb, yb);
				Emp_Arc_Styled(xa, ya - 3.0f, xb, yb - 3.0f, cz_ground - 4.0f, cz_ground - 4.0f,
					k + 73u, now, 0.92f * dome_env * flash_k, 1.5f, 7.2f, 5.5f, 0.20f, 1.00f, 0.40f);
			}

			if (GpuPost_Fx_Scene_Recording()) {
				float const half_px = LLT::BEND_HALF_PX * std::clamp(full_px / 320.0f, 0.55f, 1.20f);
				float const quad = shock_px + half_px + 4.0f;
				float const bend = LLT::BEND_PX * dome_env * Ion_Ramp(age * 2.5f) * (reduced ? 0.55f : 1.0f);
				if (bend > 0.05f && Ring_Seen(g, quad / LEPTONS_TO_PX)) {
					float const rz = 32768.0f - cy_ground + Ground_Depth(g, 4.0f);
					GpuPost_Fx_Scene_Ring(cx + 0.5f, cy_ground + 0.5f, quad, shock_px / quad, half_px / quad, bend, seed, rz);
				}
			}
		}

		// Stage 5: Smoke-Free 30-degree 3D Raymarched C&C 3 Crystal Monolith Cluster, Liquid Splash Crown & Sarajevo Sky-Beacon!
		float const plume_env = LiqTibFxMath::Plume_Envelope(age);
		if (plume_env > 0.005f && GpuCfx_Can_Record(20)) {
			float const prog = std::max(0.0f, LiqTibFxMath::Plume_Progress(age));
			float const plume_h = LiqTibFxMath::Plume_Height_Px(full_px, age);
			float const plume_hw = LiqTibFxMath::Plume_Half_Width_Px(full_px, age);
			float const lum_k = LiqTibFxMath::Plume_Luminescence(age);
			float const z_ground = Ground_Depth(g, 6.0f);

			float const drift_x = 0.0f; // Anchored directly on the 3D Ground Zero crystal spire cluster!
			float const below_px = plume_h * (0.17f / 0.83f);
			float const total_quad_h = plume_h + below_px;
			float const px0 = cx - plume_hw + 0.5f;
			float const px1 = cx + plume_hw + 0.5f;
			float const py_bot = cy_ground + below_px + 0.5f;
			float const py_top = cy_ground - plume_h + 0.5f;
			float const z_bot = z_ground + below_px;
			float const z_top = z_bot - total_quad_h;

			float const qx[4] = { px0, px1, px1, px0 };
			float const qy[4] = { py_top, py_top, py_bot, py_bot };
			float const qlx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
			float const qly[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
			float const qz[4] = { z_top, z_top, z_bot, z_bot };

			GpuCfxShape pillar;
			pillar.List = GPU_CFX_LIGHT;
			pillar.Blend = GPU_CFX_ALPHA;
			pillar.Kind = GPU_CFX_LIQTIB;
			pillar.Seed = ShaderFX::Hash(e.Seed, 59u);
			pillar.Age = prog;
			pillar.Time = now;
			pillar.R = sun_r;
			pillar.G = sun_g;
			pillar.B = sun_b;
			pillar.A = plume_env;
			pillar.P[0] = plume_hw;
			pillar.P[1] = lum_k * (reduced ? 0.76f : 1.0f);
			pillar.P[2] = 3.0f;
			pillar.P[3] = sun_vx;
			pillar.P[4] = total_quad_h / std::max(plume_hw, 1.0f);
			GpuCfx_Quad(pillar, qx, qy, qlx, qly, qz);

			// Crackling emerald Tiberium catalyst lightning arcs climbing the Sarajevo sky-beacon & Ground Zero crystal spires!
			if (center_seen && lum_k > 0.06f) {
				unsigned const a_step = static_cast<unsigned>(now * (reduced ? 8.0f : 16.0f));
				for (int a_i = 0; a_i < 6 && _Bolts < LB::MAX_BOLT_SEGMENTS - 3; a_i++) {
					unsigned const ak = e.Seed * 71u + static_cast<unsigned>(a_i) * 193u;
					if (ShaderFX::Hash(ak, a_step) > 0.78f) {
						continue;
					}
					if (a_i < 3) {
						// Helical ion-discharge arcs climbing up the Sarajevo sky-beacon!
						float const y0 = plume_h * (0.08f + 0.45f * ShaderFX::Hash(ak ^ a_step, 13u));
						float const y1 = y0 + plume_h * (0.18f + 0.18f * ShaderFX::Hash(ak ^ a_step, 17u));
						float const ang0 = ShaderFX::Hash(ak ^ a_step, 23u) * 6.2831853f;
						float const ang1 = ang0 + 1.8f;
						float const r_b = plume_hw * 0.11f;
						Emp_Arc_Styled(cx + std::cos(ang0) * r_b, cy_ground - y0,
							cx + std::cos(ang1) * r_b * 0.8f, cy_ground - y1,
							z_ground - y0 - 6.0f, z_ground - y1 - 6.0f,
							ak + 31u, now, 0.90f * plume_env * lum_k * flash_k,
							1.5f, 7.0f, 5.8f, 0.22f, 1.00f, 0.44f);
					} else {
						// Radial crystal-resonance arcs snapping between the 3D crystal monolith cluster and surrounding fallout crystals!
						float const phi0 = ShaderFX::Hash(ak ^ a_step, 29u) * 6.2831853f;
						float const r_out = plume_hw * (0.34f + 0.44f * ShaderFX::Hash(ak ^ a_step, 37u));
						Emp_Arc_Styled(cx + std::cos(phi0) * 18.0f, cy_ground - 26.0f,
							cx + std::cos(phi0 + 0.25f) * r_out, cy_ground + std::sin(phi0 + 0.25f) * r_out * 0.50f - 4.0f,
							z_ground - 28.0f, z_ground - 4.0f,
							ak + 53u, now, 0.86f * plume_env * lum_k * flash_k,
							1.4f, 6.5f, 5.2f, 0.18f, 1.00f, 0.38f);
					}
				}
			}

			// Rising bioluminescent emerald Liquid-Ichor droplets & 4-point star crystal diffraction glints swirling up the beacon!
			if (center_seen && lum_k > 0.05f) {
				for (int m = 0; m < LLT::PLUME_MOTES && _Motes < ShaderFxLook::Tib::MAX_MOTES && GpuCfx_Can_Record(1); m++) {
					float const h1 = ShaderFX::Hash(e.Seed, 770u + static_cast<unsigned>(m));
					float const h2 = ShaderFX::Hash(e.Seed, 810u + static_cast<unsigned>(m));
					float const h3 = ShaderFX::Hash(e.Seed, 850u + static_cast<unsigned>(m));
					float const cyc = std::fmod(now * (0.50f + 0.30f * h1) + h2, 1.0f);
					float const ang3d = now * 1.85f + h3 * 6.2831853f;
					float const rad3d = (0.08f + 0.28f * (1.0f - 0.55f * cyc)) * plume_hw * (0.65f + 0.55f * h1);
					float const ex = cx + std::cos(ang3d) * rad3d;
					float const ey = cy_ground - plume_h * (0.03f + 0.90f * std::pow(cyc, 0.80f)) + std::sin(ang3d) * rad3d * 0.50f;
					float const ez = z_ground - (cy_ground - ey) - std::sin(ang3d) * rad3d * 0.55f - 8.0f;

					GpuCfxShape spore;
					spore.List = GPU_CFX_LIGHT;
					spore.Blend = GPU_CFX_SCREEN;
					if ((m & 3) == 0) {
						spore.Kind = GPU_CFX_GLINT;
						spore.Seed = h1;
						spore.Age = std::sin(cyc * 3.14159265f);
						spore.Time = now;
						spore.R = 0.52f;
						spore.G = 1.00f;
						spore.B = 0.64f;
						spore.A = 0.88f * plume_env * lum_k * spore.Age * flash_k;
						spore.P[0] = 6.2f;
						spore.P[1] = now * 2.6f + h3 * 3.14159f;
						GpuCfx_Box(spore, ex + 0.5f, ey + 0.5f, 8.0f + 4.0f * h2, 8.0f + 4.0f * h2, ez);
					} else {
						spore.Kind = GPU_CFX_MOTE;
						spore.Seed = h1;
						spore.Time = now;
						spore.R = 0.22f + 0.30f * h2;
						spore.G = 1.00f;
						spore.B = 0.36f + 0.24f * h3;
						spore.A = 0.90f * plume_env * lum_k * std::sin(cyc * 3.14159265f) * flash_k;
						spore.P[0] = 0.35f;
						spore.P[1] = 2.4f;
						spore.P[2] = 1.0f;
						float const er = 2.6f + 3.0f * h3;
						GpuCfx_Box(spore, ex + 0.5f, ey + 0.5f, er, er, ez);
					}
					_Motes++;
				}
			}
		}

		// Stage 6: Ground-anchored 3D translucent pressurized Liquid-Ichor bubble (0 .. 24 frames, SCREEN — never floats like a fireball!).
		float const core_env = LiqTibFxMath::Core_Dome_Envelope(age);
		if (core_env > 0.005f) {
			float const cu = std::clamp(age / LiqTibFxMath::CORE_DOME_FRAMES, 0.0f, 1.0f);
			float const core_px = std::max(14.0f, full_px * LiqTibFxMath::Core_Dome_Radius_Share(age));
			float const core_lift = 0.0f;
			float const core_apex = LiqTibFxMath::Dome_Apex_Lift_Px(core_px, cu * 0.5f);

			GpuCfxShape ic;
			ic.List = GPU_CFX_LIGHT;
			ic.Blend = GPU_CFX_SCREEN;
			ic.Kind = GPU_CFX_LIQTIB;
			ic.Seed = ShaderFX::Hash(e.Seed, 67u);
			ic.Age = cu;
			ic.Time = now;
			ic.R = 0.45f;
			ic.G = 1.00f;
			ic.B = 0.58f;
			ic.A = core_env;
			ic.P[0] = core_px;
			ic.P[1] = std::clamp((age - 3.5f) / (LiqTibFxMath::CORE_DOME_FRAMES * 0.80f), 0.0f, 1.0f);
			ic.P[2] = 0.0f;
			ic.P[3] = flash_k;
			ic.P[4] = eflash;
			Draw_Nuke_Dome_Mesh(ic, g, cx, cy_ground, cz_ground, core_px, core_lift, core_apex, center_seen);

			if (center_seen && GpuCfx_Can_Record(1)) {
				Glow_Box(cx, cy_ground - core_lift - core_apex * 0.40f, core_px * 1.45f, core_px * 0.98f,
					0.12f, 0.98f, 0.34f, std::min(0.94f, 0.82f * core_env * flash_k),
					cz_ground - (core_lift + core_apex) * 1.35f - 2.0f, now, 1.25f);
			}
		}

		// Stage 7: Exothermic emerald-white flash bloom & crystalline star flare (0 .. 24 frames).
		if (eflash > 0.01f && center_seen && GpuCfx_Can_Record(2)) {
			float const brx = full_px * (0.74f + 0.48f * eflash);
			Glow_Box(cx, cy_ground - 26.0f, brx, brx * 0.62f,
				0.42f, 1.00f, 0.58f, std::min(0.94f, 0.88f * eflash),
				cz_ground - 125.0f, now, 1.15f);

			if (age >= 2.0f && age < 14.0f) {
				float const sf = (1.0f - (age - 2.0f) / 12.0f) * eflash;
				GpuCfxShape spike;
				spike.List = GPU_CFX_LIGHT;
				spike.Blend = GPU_CFX_SCREEN;
				spike.Kind = GPU_CFX_GLINT;
				spike.Seed = ShaderFX::Hash(e.Seed, 79u);
				spike.Age = sf;
				spike.Time = now;
				spike.R = 0.68f;
				spike.G = 1.00f;
				spike.B = 0.76f;
				spike.A = std::min(0.96f, 0.94f * sf);
				spike.P[0] = 8.5f;
				spike.P[1] = 0.0f;
				GpuCfx_Box(spike, cx + 0.5f, cy_ground - 24.0f + 0.5f, full_px * 0.88f, full_px * 0.26f, cz_ground - 145.0f);
			}
		}
	}
}

void LiqTib_Lights(float alpha)
{
	bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	float const flash_k = reduced ? 0.52f : 1.0f;

	for (int idx = 0; idx < LLT::SLOTS; idx++) {
		LiqTibEvent const & e = _LiqTibEvents[idx];
		if (!e.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - e.DetonateFrame) + alpha;
		if (age < -LiqTibFxMath::MISSILE_FRAMES || age >= LiqTibFxMath::TOTAL_EVENT_FRAMES) {
			continue;
		}
		Coord g = e.At;
		g.Z = Map.Get_Height_GL(e.At);
		float const r_cells = static_cast<float>(e.RadiusCells);
		float const full_px = LiqTibFxMath::Full_Radius_Px(e.RadiusCells);

		float const ms_u = LiqTibFxMath::Missile_Progress(age);
		if (ms_u >= 0.0f) {
			if (Visible(g)) {
				Coord lp = g;
				lp.Z += static_cast<int>((1.0f - ms_u) * 610.0f + 90.0f);
				Nuke_Flash_Light(lp, static_cast<float>(CELL_LEPTON) * 6.8f, 0.20f, 1.00f, 0.40f,
					(0.48f + 0.52f * ms_u) * flash_k);
			}
			continue;
		}

		// 1. Radioactive emerald-lime Ground Zero flash & bubbling Ichor basin light.
		float const eflash = LiqTibFxMath::Emerald_Flash_Intensity(age, reduced);
		float const core_env = LiqTibFxMath::Core_Dome_Envelope(age);
		float const core_s = std::max(eflash * LLT::FLASH_LIGHT_STRENGTH, core_env * 0.96f * flash_k);
		if (core_s > 0.02f && Visible(g)) {
			Coord lp = g;
			lp.Z += 240;
			float const wm = std::clamp(eflash, 0.0f, 1.0f);
			Nuke_Flash_Light(lp, static_cast<float>(CELL_LEPTON) * (r_cells + 4.5f),
				0.14f + 0.52f * wm,
				1.00f,
				0.32f + 0.46f * wm,
				core_s);
		}

		// 2. High-altitude Sarajevo Emerald Sky-Pillar beacon light bathing buildings, cliffs & Tiberium crystals in green!
		float const plume_env = LiqTibFxMath::Plume_Envelope(age);
		float const lum_k = LiqTibFxMath::Plume_Luminescence(age);
		float const pil_s = LLT::PILLAR_LIGHT_STRENGTH * plume_env * lum_k * flash_k;
		if (pil_s > 0.02f && Visible(g)) {
			float const prog = std::max(0.0f, LiqTibFxMath::Plume_Progress(age));
			Coord hp = g;
			hp.Z += static_cast<int>(260.0f + 580.0f * (1.0f - std::pow(1.0f - prog, 2.0f)));
			Nuke_Flash_Light(hp, static_cast<float>(CELL_LEPTON) * (r_cells + 3.8f),
				0.14f, 0.98f, 0.34f, pil_s);
		}

		// 3. Six travelling neon-emerald wavefront lights riding the expanding 11-cell exothermic shockfront.
		float const dome_env = LiqTibFxMath::Shock_Dome_Envelope(age);
		if (dome_env > 0.02f && e.RadiusCells >= 4) {
			float const wave_px = full_px * LiqTibFxMath::Shock_Radius_Share(age) * 0.95f;
			float const surge = LiqTibFxMath::Boundary_Resonance_Surge(age);
			float const ws = LLT::WAVE_LIGHT_STRENGTH * dome_env * (0.84f + 0.28f * surge) * flash_k;
			float const lreach = static_cast<float>(CELL_LEPTON) * std::min(6.8f, r_cells * 0.46f + 1.2f);
			for (int n = 0; n < LLT::WAVE_LIGHTS; n++) {
				float const phi = 6.2831853f * static_cast<float>(n) / static_cast<float>(LLT::WAVE_LIGHTS) + age * 0.018f;
				Coord wp = Front_Point(g, wave_px, phi);
				if (Visible(wp)) {
					wp.Z += 130;
					Nuke_Flash_Light(wp, lreach, 0.18f, 1.00f, 0.38f, ws);
				}
			}
		}
	}
}

struct StorageRuptureEvent
{
	bool Used = false;
	Coord At;
	int StartFrame = 0;
	unsigned Seed = 0;
	LiqTibFxMath::StorageRupturePlan Plan;
};

constexpr int STORAGE_RUPTURE_SLOTS = 24;
StorageRuptureEvent _StorageRuptures[STORAGE_RUPTURE_SLOTS];
int _StorageRuptureHead = 0;

void Draw_Tiberium_Storage_Ruptures(float now, float alpha)
{
	if (Dev_Look(DEVLOOK_COMBAT) <= 0.0f && Dev_Look(DEVLOOK_TIBERIUM) <= 0.0f) {
		return;
	}
	bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	float const flash_k = reduced ? 0.55f : 1.0f;

	GpuSunState sun;
	float sun_r = 1.0f, sun_g = 0.98f, sun_b = 0.94f;
	float sun_vx = -0.62f, sun_vy = 0.45f;
	if (GpuSprite_Get_Sun(sun)) {
		sun_r = std::clamp(0.45f + 0.65f * sun.Rgb[0], 0.40f, 1.15f);
		sun_g = std::clamp(0.45f + 0.65f * sun.Rgb[1], 0.40f, 1.15f);
		sun_b = std::clamp(0.42f + 0.65f * sun.Rgb[2], 0.38f, 1.12f);
		float const vlen = std::sqrt(sun.View[0] * sun.View[0] + sun.View[1] * sun.View[1]);
		if (vlen > 0.01f) {
			sun_vx = sun.View[0] / vlen;
			sun_vy = -sun.View[1] / vlen;
		}
	}

	for (int idx = 0; idx < STORAGE_RUPTURE_SLOTS; idx++) {
		StorageRuptureEvent & e = _StorageRuptures[idx];
		if (!e.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - e.StartFrame) + alpha;
		if (age < 0.0f) {
			continue;
		}
		LiqTibFxMath::StorageRupturePlan const & p = e.Plan;
		float const max_life = std::max(p.StainFrames, p.VentTotalFrames + 4.0f);
		if (age >= max_life) {
			e.Used = false;
			continue;
		}
		Coord g = e.At;
		g.Z = Map.Get_Height_GL(e.At);
		if (!On_View(g, p.DomeRadiusPx * 1.4f + 90.0f) || !Visible(g)) {
			continue;
		}

		float const seed = ShaderFX::Hash(e.Seed, 17u);
		float const bm = p.BlueVisualMix;
		float const p2_tint = 0.45f * bm;
		float cx = 0.0f, cy_ground = 0.0f;
		Project(g, cx, cy_ground);
		float const cz_ground = Ground_Depth(g, 5.0f);

		float const shock_share = LiqTibFxMath::Rupture_Shock_Share(age, p.ShockArrivalFrames);
		float const shock_px = std::max(10.0f, p.DomeRadiusPx * shock_share);

		// 1. Vitreous radial crystal-fissure ground splash stain (fades cleanly after ~4..5.5s).
		if (age < p.StainFrames && GpuCfx_Can_Record(1)) {
			float const su = age / p.StainFrames;
			float const stain_env = LiqTibFxMath::Smooth01(0.0f, 0.04f, su) * (1.0f - LiqTibFxMath::Smooth01(0.55f, 1.0f, su));
			float const stain_rx = std::min(p.DomeRadiusPx * 0.80f, shock_px * 1.04f);
			if (stain_env > 0.01f) {
				GpuCfxShape stain;
				stain.List = GPU_CFX_GROUND;
				stain.Blend = GPU_CFX_ALPHA;
				stain.Kind = GPU_CFX_LIQTIB;
				stain.Seed = seed;
				stain.Age = su;
				stain.Time = now;
				stain.R = 1.0f;
				stain.G = 1.0f;
				stain.B = 1.0f;
				stain.A = (0.72f + 0.18f * p.FillRatio) * stain_env;
				stain.P[0] = stain_rx;
				stain.P[1] = std::pow(1.0f - su, 1.65f) * (0.70f + 0.30f * p.FillRatio);
				stain.P[2] = 2.0f + p2_tint;
				stain.P[3] = sun_vx;
				stain.P[4] = sun_vy;
				GpuCfx_Box(stain, cx + 0.5f, cy_ground + 0.5f, stain_rx, stain_rx * 0.5f, GPU_CFX_NO_DEPTH);
			}
		}

		// 2. Compact tactical 3D crystalline exothermic shock dome (~1.3..3.1 cells, ~1.2..1.4s).
		if (age < p.ShockTotalFrames) {
			float const du = age / p.ShockTotalFrames;
			float const dome_env = LiqTibFxMath::Smooth01(0.0f, 0.08f, du) * std::pow(1.0f - du, 1.35f);
			if (dome_env > 0.01f) {
				float const lift = LiqTibFxMath::Dome_Apex_Lift_Px(shock_px, du);
				GpuCfxShape dome;
				dome.List = GPU_CFX_LIGHT;
				dome.Blend = GPU_CFX_SCREEN;
				dome.Kind = GPU_CFX_LIQTIB;
				dome.Seed = ShaderFX::Hash(e.Seed, 31u);
				dome.Age = du;
				dome.Time = now;
				dome.R = 0.18f * (1.0f - bm) + 0.16f * bm;
				dome.G = 1.00f * (1.0f - bm) + 0.80f * bm;
				dome.B = 0.38f * (1.0f - bm) + 1.00f * bm;
				dome.A = (0.72f + 0.20f * p.FillRatio) * dome_env * (reduced ? 0.72f : 1.0f);
				dome.P[0] = shock_px;
				dome.P[1] = std::clamp((age - 1.5f) / p.ShockArrivalFrames, 0.0f, 1.02f);
				dome.P[2] = 1.0f + p2_tint;
				dome.P[3] = flash_k;
				dome.P[4] = (1.0f - std::abs(age - p.ShockArrivalFrames) / 5.0f > 0.0f)
					? std::clamp(1.0f - std::abs(age - p.ShockArrivalFrames) / 5.0f, 0.0f, 1.0f)
					: 0.0f;
				Draw_Nuke_Dome_Mesh(dome, g, cx, cy_ground, cz_ground, shock_px, 0.0f, lift, true);

				// Subtle air-pressure refraction ring on larger loaded ruptures.
				if (GpuPost_Fx_Scene_Recording() && p.FillRatio >= 0.35f) {
					float const half_px = 14.0f;
					float const quad = shock_px + half_px + 3.0f;
					float const bend = (1.6f + 1.2f * p.FillRatio) * dome_env * (reduced ? 0.5f : 1.0f);
					if (bend > 0.05f) {
						float const rz = 32768.0f - cy_ground + Ground_Depth(g, 4.0f);
						GpuPost_Fx_Scene_Ring(cx + 0.5f, cy_ground + 0.5f, quad, shock_px / quad, half_px / quad, bend, seed, rz);
					}
				}
			}
		}

		// 3. Light spray of parabolic pressurized Tiberium slurry jets (GPU_CFX_CHEM_SPRAY) & faceted crystal shards (GPU_CFX_SHARD).
		float const jet_life = p.ShockTotalFrames + 3.0f;
		if (age < jet_life) {
			float const lu = age / jet_life;
			float const jfade = std::sin(std::min(1.0f, age / 2.5f) * 1.5707963f) * std::pow(1.0f - lu, 1.20f);
			for (int j = 0; j < p.LiquidJetCount && GpuCfx_Can_Record(2); j++) {
				float const hj0 = ShaderFX::Hash(e.Seed, 110u + static_cast<unsigned>(j));
				float const hj1 = ShaderFX::Hash(e.Seed, 140u + static_cast<unsigned>(j));
				float const hj2 = ShaderFX::Hash(e.Seed, 170u + static_cast<unsigned>(j));
				// Per-jet species pick so a mixed Green+Blue Silo blasts BOTH blue Cruentus and green Riparius slurry streams!
				bool const jet_blue = p.HasBlue && ((static_cast<float>(j) + 0.5f) / static_cast<float>(p.LiquidJetCount) <= p.BlueShare + 0.12f);
				float const phi = (static_cast<float>(j) + (hj0 - 0.5f) * 0.70f) * (6.2831853f / static_cast<float>(p.LiquidJetCount));
				float const reach = p.DomeRadiusPx * (0.42f + 0.56f * hj1);
				float const arc_h = (p.IsSilo ? 28.0f : 20.0f) + 34.0f * hj2;
				float const head_s = std::min(1.04f, lu * (1.35f + 0.30f * hj0));
				float const tail_s = std::max(0.0f, head_s - 0.46f);
				if (head_s <= tail_s + 0.04f) {
					continue;
				}
				float const ca = std::min(tail_s, 1.0f);
				float const cb = std::min(head_s, 1.0f);
				float const xa = cx + std::cos(phi) * reach * ca;
				float const ya = cy_ground + std::sin(phi) * reach * 0.50f * ca - arc_h * (4.0f * ca * (1.0f - ca));
				float const xb = cx + std::cos(phi) * reach * cb;
				float const yb = cy_ground + std::sin(phi) * reach * 0.50f * cb - arc_h * (4.0f * cb * (1.0f - cb));
				float const za = cz_ground - (cy_ground - ya) * 0.55f - 7.0f;
				float const zb = cz_ground - (cy_ground - yb) * 0.55f - 7.0f;

				GpuCfxShape st;
				st.List = GPU_CFX_LIGHT;
				st.Blend = GPU_CFX_SCREEN;
				st.Kind = GPU_CFX_CHEM_SPRAY;
				st.Seed = hj0;
				st.Age = 0.1f;
				st.Time = now;
				st.R = jet_blue ? 0.18f : 0.22f;
				st.G = jet_blue ? 0.78f : 1.00f;
				st.B = jet_blue ? 1.00f : 0.36f;
				st.A = 0.86f * jfade * flash_k;
				st.P[1] = 2.8f + 2.4f * ca;
				st.P[3] = 2.8f + 3.0f * cb;
				st.P[4] = 0.95f;
				GpuCfx_Line(st, xa + 0.5f, ya + 0.5f, xb + 0.5f, yb + 0.5f, 7.5f, 2.2f, za, zb);
			}

			for (int s_i = 0; s_i < p.CrystalShardCount && _Tracers < LG::MAX_TRACERS && GpuCfx_Can_Record(1); s_i++) {
				float const h0 = ShaderFX::Hash(e.Seed, 210u + static_cast<unsigned>(s_i));
				float const h1 = ShaderFX::Hash(e.Seed, 250u + static_cast<unsigned>(s_i));
				float const h2 = ShaderFX::Hash(e.Seed, 290u + static_cast<unsigned>(s_i));
				bool const sh_blue = p.HasBlue && ((static_cast<float>(s_i) + 0.5f) / static_cast<float>(p.CrystalShardCount) <= p.BlueShare + 0.12f);
				float const ang = (static_cast<float>(s_i) + h0 * 0.85f) * (6.2831853f / static_cast<float>(p.CrystalShardCount));
				float const reach_px = p.DomeRadiusPx * (0.45f + 0.60f * h1);
				float const arc_h = 22.0f + 42.0f * h2;
				float const ex = cx + std::cos(ang) * reach_px * lu;
				float const ey = cy_ground + std::sin(ang) * reach_px * 0.50f * lu - arc_h * (4.0f * lu * (1.0f - lu));
				float const vx = std::cos(ang) * reach_px;
				float const vy = std::sin(ang) * reach_px * 0.50f - arc_h * 4.0f * (1.0f - 2.0f * lu);
				float const vlen = std::max(0.5f, std::sqrt(vx * vx + vy * vy));
				float const slen = (8.5f + 6.5f * h1) * (1.0f - 0.30f * lu);
				float const shw = 1.7f + 1.1f * h0;
				float const sz = cz_ground - (cy_ground - ey) * 0.45f - 7.0f;

				GpuCfxShape sh;
				sh.List = GPU_CFX_LIGHT;
				sh.Blend = GPU_CFX_SCREEN;
				sh.Kind = GPU_CFX_SHARD;
				sh.Seed = h1;
				sh.Time = now;
				sh.R = sh_blue ? 0.22f : 0.24f;
				sh.G = sh_blue ? 0.82f : 1.00f;
				sh.B = sh_blue ? 1.00f : 0.38f;
				sh.A = 0.90f * (1.0f - lu * lu) * flash_k;
				sh.P[0] = slen;
				sh.P[1] = shw;
				GpuCfx_Oriented(sh, ex + 0.5f, ey + 0.5f, -vx / vlen, -vy / vlen, -shw * 1.5f, slen + 1.5f, shw * 1.9f, sz, sz);
				_Tracers++;
			}
		}

		// 4. Compact 3D crystal-shard burst & pressurized vat/tank blowout ion-flare (Submode 4: p2 = 4.0 + 0.45 * bm, ~2..3s).
		if (age < p.VentTotalFrames && GpuCfx_Can_Record(5)) {
			float const vu = age / p.VentTotalFrames;
			float const vent_env = LiqTibFxMath::Smooth01(0.0f, 0.07f, vu) * (1.0f - LiqTibFxMath::Smooth01(0.58f, 1.0f, vu));
			if (vent_env > 0.01f) {
				float const grow = 0.68f + 0.32f * (1.0f - std::pow(1.0f - vu, 2.2f));
				float const vh = p.VentHeightPx * grow;
				float const vhw = p.VentHalfWidthPx * (0.78f + 0.22f * vu);
				float const below_px = vh * (0.17f / 0.83f);
				float const total_h = vh + below_px;
				float const z_bot = cz_ground + below_px;
				float const z_top = z_bot - total_h;

				float const qx[4] = { cx - vhw + 0.5f, cx + vhw + 0.5f, cx + vhw + 0.5f, cx - vhw + 0.5f };
				float const qy[4] = { cy_ground - vh + 0.5f, cy_ground - vh + 0.5f, cy_ground + below_px + 0.5f, cy_ground + below_px + 0.5f };
				float const qlx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
				float const qly[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
				float const qz[4] = { z_top, z_top, z_bot, z_bot };

				GpuCfxShape vent;
				vent.List = GPU_CFX_LIGHT;
				vent.Blend = GPU_CFX_ALPHA;
				vent.Kind = GPU_CFX_LIQTIB;
				vent.Seed = ShaderFX::Hash(e.Seed, 53u);
				vent.Age = vu;
				vent.Time = now;
				vent.R = sun_r;
				vent.G = sun_g;
				vent.B = sun_b;
				vent.A = (0.78f + 0.20f * p.FillRatio) * vent_env;
				vent.P[0] = vhw;
				vent.P[1] = std::pow(1.0f - vu, 0.95f) * (reduced ? 0.72f : 1.0f);
				vent.P[2] = 4.0f + p2_tint;
				vent.P[3] = sun_vx;
				vent.P[4] = total_h / std::max(vhw, 1.0f);
				GpuCfx_Quad(vent, qx, qy, qlx, qly, qz);

				// 2..3 crisp crystal-overload arcs snapping off the ruptured tank / silo vat.
				unsigned const a_step = static_cast<unsigned>(now * (reduced ? 8.0f : 16.0f));
				for (int k = 0; k < 3 && _Bolts < LB::MAX_BOLT_SEGMENTS - 2; k++) {
					unsigned const ak = e.Seed * 59u + static_cast<unsigned>(k) * 131u;
					if (ShaderFX::Hash(ak, a_step) > 0.72f) {
						continue;
					}
					float const phi0 = ShaderFX::Hash(ak ^ a_step, 19u) * 6.2831853f;
					float const r_arc = vhw * (0.38f + 0.45f * ShaderFX::Hash(ak ^ a_step, 23u));
					Emp_Arc_Styled(cx, cy_ground - vh * 0.22f,
						cx + std::cos(phi0) * r_arc, cy_ground + std::sin(phi0) * r_arc * 0.50f - 3.0f,
						cz_ground - vh * 0.25f - 4.0f, cz_ground - 4.0f,
						ak + 37u, now, 0.80f * vent_env * (1.0f - 0.5f * vu) * flash_k,
						1.2f, 5.2f, 4.0f,
						0.18f * (1.0f - bm) + 0.22f * bm,
						1.00f * (1.0f - bm) + 0.84f * bm,
						0.38f * (1.0f - bm) + 1.00f * bm);
				}
			}
		}
	}
}

void Storage_Rupture_Lights(float alpha)
{
	bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	float const flash_k = reduced ? 0.52f : 1.0f;

	for (int idx = 0; idx < STORAGE_RUPTURE_SLOTS; idx++) {
		StorageRuptureEvent const & e = _StorageRuptures[idx];
		if (!e.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - e.StartFrame) + alpha;
		LiqTibFxMath::StorageRupturePlan const & p = e.Plan;
		if (age < 0.0f || age >= p.VentTotalFrames) {
			continue;
		}
		Coord g = e.At;
		g.Z = Map.Get_Height_GL(e.At);
		if (!Visible(g)) {
			continue;
		}
		float const u = age / p.VentTotalFrames;
		// Blue Harvesters already register Blue_Tiberium_Lighting; keep extra rupture light restrained there so it adds hue without clipping.
		float const base_gain = (!p.IsSilo && p.HasBlue) ? 0.42f : 0.78f;
		float const s = base_gain * (0.55f + 0.45f * p.FillRatio) * std::pow(1.0f - u, 1.55f) * flash_k;
		if (s > 0.02f) {
			Coord lp = g;
			lp.Z += 110;
			float const bm = p.BlueVisualMix;
			Nuke_Flash_Light(lp, static_cast<float>(CELL_LEPTON) * (p.DomeRadiusCells + 1.6f),
				0.14f * (1.0f - bm) + 0.16f * bm,
				0.98f * (1.0f - bm) + 0.78f * bm,
				0.34f * (1.0f - bm) + 1.00f * bm,
				s);
		}
	}
}

bool Rail_Is_Locomotive(UnitClass const * u)
{
	if (u == nullptr || u->Class == nullptr || !u->Class->IsTrain) {
		return false;
	}
	if (u->Class->HeapID == UNIT_LOCOMOTIVE) {
		return true;
	}
	char const * name = u->Class->Name();
	if (name != nullptr && (_stricmp(name, "LOCOMOTIVE") == 0
		|| _stricmp(name, "JPEMU1") == 0 || _stricmp(name, "JPEXP1") == 0
		|| _stricmp(name, "JPLOC1") == 0 || _stricmp(name, "JPFRTL") == 0
		|| _stricmp(name, "TKSHNK") == 0
		|| _stricmp(name, "TKCOMM") == 0
		|| _stricmp(name, "TKMAINT") == 0)) {
		return true;
	}
	bool const is_towed_car = (name != nullptr && (_stricmp(name, "TRAINCAR") == 0
		|| _stricmp(name, "CARGOCAR") == 0
		|| _stricmp(name, "JPEMU2") == 0 || _stricmp(name, "JPEXP2") == 0
		|| _stricmp(name, "JPFRTC") == 0 || _stricmp(name, "JPFRTT") == 0
		|| _stricmp(name, "TKPASS") == 0
		|| _stricmp(name, "TKDOUB") == 0
		|| _stricmp(name, "TKCONT") == 0
		|| _stricmp(name, "TKTANK") == 0
		|| _stricmp(name, "TKARMD") == 0));
	return !u->IsFollowing && !is_towed_car;
}


bool Rail_Is_Passenger_Car(UnitClass const * u)
{
	if (u == nullptr || u->Class == nullptr || !u->Class->IsTrain) {
		return false;
	}
	char const * name = u->Class->Name();
	return name != nullptr && (_stricmp(name, "TRAINCAR") == 0
		|| _stricmp(name, "JPEMU1") == 0 || _stricmp(name, "JPEMU2") == 0
		|| _stricmp(name, "JPEXP1") == 0 || _stricmp(name, "JPEXP2") == 0
		|| _stricmp(name, "JPLOC1") == 0
		|| _stricmp(name, "TKPASS") == 0
		|| _stricmp(name, "TKDOUB") == 0
		|| _stricmp(name, "TKCOMM") == 0
		|| _stricmp(name, "TKSHNK") == 0);
}


bool Rail_Is_Grade_Crossing_Cell(Cell const & cell_id)
{
	if (!Map.In_Radar(cell_id)) {
		return false;
	}
	CellClass const & cell = Map[cell_id];
	if (Overlay_Is_Elevated_Rail(cell.Overlay)) {
		return false;
	}
	bool const is_rail = (cell.Land_Type() == LAND_RAILROAD)
		|| (cell.Overlay >= OVERLAY_TRAIN_FIRST && cell.Overlay <= OVERLAY_TRAIN_LAST);
	if (!is_rail) {
		return false;
	}
	static int const ox[4] = { 1, -1, 0, 0 };
	static int const oy[4] = { 0, 0, 1, -1 };
	for (int d = 0; d < 4; ++d) {
		Cell const nb(static_cast<short>(cell_id.X + ox[d]), static_cast<short>(cell_id.Y + oy[d]));
		if (!Map.In_Radar(nb)) {
			continue;
		}
		// Match actual road tiles only; concrete yards/plazas/sidewalks (PaveTile / MiscPaveTile) also
		// carry LAND_ROAD but are not at-grade road crossings.
		CellClass const & nc = Map[nb];
		if (nc.Is_Tile_Paved_Road() || nc.Is_Tile_Paved_Road_End() || nc.Is_Tile_Paved_Road_Slope()
			|| nc.Is_Tile_Dirt_Road() || nc.Is_Tile_Narrow_Road()) {
			return true;
		}
	}
	return false;
}


// True only when an actual rail crossing signal/gate/guard prop stands adjacent to cross_cell
// and cross_cell is that guard's nearest elevation-compatible grade crossing.
static bool Has_Rail_Crossing_Guard(Cell const & cross_cell)
{
	if (!Map.In_Radar(cross_cell)) {
		return false;
	}
	auto cell_has_crossing_guard = [](Cell const & c) {
		CellClass const & cell = Map[c];
		for (ObjectClass const * obj = cell.Cell_Occupier(); obj != nullptr; obj = obj->Next) {
			if (obj->RTTI == RTTI_TERRAIN) {
				TerrainClass const * const t = static_cast<TerrainClass const *>(obj);
				if (t->IsActive && !t->IsInLimbo && t->Class != nullptr) {
					TrafficSignal::Mode const mode = t->Class->TrafficSignalMode;
					if (mode == TrafficSignal::Mode::RAIL_GATE || mode == TrafficSignal::Mode::RAIL_STUCK) {
						return true;
					}
					if (mode == TrafficSignal::Mode::NONE
						&& (TrafficSignal::Is_Rail_Crossing_Prop(t->Class->Name())
							|| TrafficSignal::Is_Rail_Crossing_Prop(t->Class->Graphic_Name()))) {
						return true;
					}
				}
			}
		}
		BuildingClass const * const b = cell.Cell_Building();
		if (b != nullptr && b->IsActive && !b->IsInLimbo && b->Strength > 0 && b->Class != nullptr) {
			if (TrafficSignal::Is_Rail_Crossing_Prop(b->Class->Name())
				|| TrafficSignal::Is_Rail_Crossing_Prop(b->Class->Graphic_Name())) {
				return true;
			}
		}
		OverlayType const ov = cell.Overlay;
		if (ov != OVERLAY_NONE && static_cast<int>(ov) < OverlayTypes.Count() && OverlayTypes[ov] != nullptr) {
			if (TrafficSignal::Is_Rail_Crossing_Prop(OverlayTypes[ov]->Name())
				|| TrafficSignal::Is_Rail_Crossing_Prop(OverlayTypes[ov]->Graphic_Name())) {
				return true;
			}
		}
		return false;
	};
	auto guard_associates_with = [](Cell const & guard_cell, Cell const & target_crossing, int target_d2) {
		int const guard_h = static_cast<int>(Map[guard_cell].Height);
		if (std::abs(guard_h - static_cast<int>(Map[target_crossing].Height)) > 1) {
			return false;
		}
		int best_d2 = 99;
		for (int oy = -2; oy <= 2; ++oy) {
			for (int ox = -2; ox <= 2; ++ox) {
				int const d2 = ox * ox + oy * oy;
				if (d2 > 5 || d2 >= best_d2) {
					continue;
				}
				Cell const other(static_cast<short>(guard_cell.X + ox), static_cast<short>(guard_cell.Y + oy));
				if (!Map.In_Radar(other) || std::abs(guard_h - static_cast<int>(Map[other].Height)) > 1) {
					continue;
				}
				if (Rail_Is_Grade_Crossing_Cell(other) || RailTraffic::Is_Crossing_Warning_Active(other)) {
					best_d2 = d2;
				}
			}
		}
		return target_d2 <= best_d2;
	};

	for (int dy = -2; dy <= 2; ++dy) {
		for (int dx = -2; dx <= 2; ++dx) {
			int const d2 = dx * dx + dy * dy;
			if (d2 > 5) {
				continue;
			}
			Cell const c(static_cast<short>(cross_cell.X + dx), static_cast<short>(cross_cell.Y + dy));
			if (!Map.In_Radar(c)) {
				continue;
			}
			if (cell_has_crossing_guard(c) && guard_associates_with(c, cross_cell, d2)) {
				return true;
			}
		}
	}
	return false;
}


struct ActiveRailCrossingLight {
	Cell Where;
	uint32_t WarnStartFrame = 0u;
};


bool Query_Active_Crossing_Near(Cell const & cell, int max_chebyshev, uint32_t & out_warn_start_frame)
{
	out_warn_start_frame = 0u;
	UrbanDirectorMath::PresentationSnapshot const & snap = UrbanDirector::Get_Presentation_Snapshot();
	if (snap.Cap != UrbanDirectorMath::Capability::Disabled) {
		for (uint8_t ci = 0u; ci < snap.CrossingCount; ++ci) {
			UrbanDirectorMath::CrossingRuntime const & rt = snap.CrossingStates[ci];
			if ((rt.Flags & UrbanDirectorMath::XFLAG_ACTIVE) == 0u) {
				continue;
			}
			UrbanDirectorMath::GradeCrossingDef const & def = snap.Crossings[ci];
			if (cell.X >= def.SpanMinX - max_chebyshev && cell.X <= def.SpanMaxX + max_chebyshev
				&& cell.Y >= def.SpanMinY - max_chebyshev && cell.Y <= def.SpanMaxY + max_chebyshev) {
				out_warn_start_frame = rt.WarnStartFrame;
				return true;
			}
		}
		return false;
	}
	for (int dy = -max_chebyshev; dy <= max_chebyshev; ++dy) {
		for (int dx = -max_chebyshev; dx <= max_chebyshev; ++dx) {
			Cell const nb(static_cast<short>(cell.X + dx), static_cast<short>(cell.Y + dy));
			if (Map.In_Radar(nb) && RailTraffic::Is_Crossing_Warning_Active(nb)) {
				return true;
			}
		}
	}
	return false;
}


int Collect_Active_Rail_Crossings(ActiveRailCrossingLight * out_cells, int max_cells)
{
	int count = 0;
	auto try_add = [&](Cell const & c, uint32_t warn_start_frame, bool guard_verified) {
		if (count >= max_cells || !Map.In_Radar(c)) {
			return;
		}
		CellClass const & cell = Map[c];
		if (!Debug_Map && !Debug_Unshroud && !cell.IsMapped) {
			return;
		}
		Coord const cc = cell.Cell_Coord();
		if (!Visible(cc) || !On_View(cc, 160.0f)) {
			return;
		}
		for (int k = 0; k < count; ++k) {
			if (out_cells[k].Where == c) {
				return;
			}
		}
		if (!guard_verified && !Has_Rail_Crossing_Guard(c)) {
			return;
		}
		out_cells[count++] = { c, warn_start_frame };
	};

	// Unified single-source-of-truth path: read UrbanDirector's PresentationSnapshot directly
	// (eliminates redundant per-frame Units scan & 5x5 Has_Rail_Crossing_Guard scan, T-10 / U-04).
	UrbanDirectorMath::PresentationSnapshot const & snap = UrbanDirector::Get_Presentation_Snapshot();
	if (snap.Cap != UrbanDirectorMath::Capability::Disabled) {
		for (uint8_t ci = 0u; ci < snap.CrossingCount && count < max_cells; ++ci) {
			UrbanDirectorMath::CrossingRuntime const & rt = snap.CrossingStates[ci];
			if ((rt.Flags & UrbanDirectorMath::XFLAG_ACTIVE) == 0u
				|| (rt.Flags & UrbanDirectorMath::XFLAG_HAS_GUARD_PROP) == 0u) {
				continue;
			}
			UrbanDirectorMath::GradeCrossingDef const & def = snap.Crossings[ci];
			try_add(Cell(static_cast<short>(def.CellX), static_cast<short>(def.CellY)), rt.WarnStartFrame, true);
		}
		return count;
	}

	// Fallback when UrbanDirector is Disabled (Classic / Campaign / non-urban maps).
	std::vector<Cell> warned;
	RailTraffic::Collect_Warning_Crossings(warned);
	for (Cell const & wc : warned) {
		if (count >= max_cells) {
			break;
		}
		try_add(wc, 0u, false);
	}

	for (int i = 0; i < Units.Count() && count < max_cells; ++i) {
		UnitClass const * u = Units[i];
		if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->Class == nullptr || !u->Class->IsTrain) {
			continue;
		}
		if (u->CurrentTube >= TUBE_FIRST || u->Cloak != UNCLOAKED) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<UnitClass *>(u)->Visual_Character() != VISUAL_NORMAL) {
			continue;
		}
		Coord const pos = Draw_Position(u);
		if (!Visible(pos)) {
			continue;
		}
		Cell const cell_id = pos.As_Cell();
		if (Rail_Is_Grade_Crossing_Cell(cell_id)) {
			try_add(cell_id, 0u, false);
		}
		if (!Rail_Is_Locomotive(u) || !UnitActivity::Under_Way(const_cast<UnitClass *>(u))) {
			continue;
		}
		float const speed01 = std::clamp(static_cast<float>(u->Speed), 0.0f, 1.0f);
		if (speed01 <= 0.02f) {
			continue;
		}
		Coord const ahead = Move_Coord(pos, u->PrimaryFacing.Current(), CELL_LEPTON);
		float const dir_x = static_cast<float>(ahead.X - pos.X);
		float const dir_y = static_cast<float>(ahead.Y - pos.Y);
		int const r = RailFX::CROSSING_APPROACH_CELLS;
		for (int dy = -r; dy <= r && count < max_cells; ++dy) {
			for (int dx = -r; dx <= r && count < max_cells; ++dx) {
				int const cx = static_cast<int>(cell_id.X) + dx;
				int const cy = static_cast<int>(cell_id.Y) + dy;
				if (!RailFX::Is_Approaching_Crossing(cell_id.X, cell_id.Y, dir_x, dir_y, speed01, cx, cy, r)) {
					continue;
				}
				Cell const cc(static_cast<short>(cx), static_cast<short>(cy));
				if (Rail_Is_Grade_Crossing_Cell(cc)) {
					try_add(cc, 0u, false);
				}
			}
		}
	}
	return count;
}


// Simulation-aligned seconds matching UrbanDirector's WarnStartFrame epoch (Frame - RenderInterp::Behind()) / 15.0,
// clamped >= 0 so save-loads and multi-match sessions never desync or freeze crossing lamps.
double Rail_Sim_Seconds(void)
{
	return std::max(0.0, (static_cast<double>(Frame) - RenderInterp::Behind()) / static_cast<double>(TICKS_PER_SECOND));
}


// Alternating grade-crossing warning point lights (unified 1.15 Hz from WarnStartFrame) and subtle night cabin spill.
void Rail_Lights(void)
{
	double const clock_s = Rail_Sim_Seconds();
	float const flash = Flash_Scale();
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);

	ActiveRailCrossingLight crossings[16];
	int const n = Collect_Active_Rail_Crossings(crossings, 16);
	if (n > 0) {
		float const base_s = (0.24f + 0.36f * night) * flash;
		for (int i = 0; i < n; ++i) {
			float lamp_a = 0.0f, lamp_b = 0.0f;
			RailFX::Crossing_Pulse_From_Warn_Frame(
				clock_s, crossings[i].WarnStartFrame, TICKS_PER_SECOND, true, lamp_a, lamp_b);
			Coord const center = Map[crossings[i].Where].Cell_Coord();
			int const gz = Map.Get_Height_GL(center);
			if (lamp_a > 0.02f) {
				GpuWorldLight la;
				la.Kind = GPU_LIGHT_POINT;
				la.X = static_cast<float>(center.X - 76);
				la.Y = static_cast<float>(center.Y - 48);
				la.Z = static_cast<float>(gz + 56);
				la.Reach = 250.0f;
				la.KZ = 1.0f;
				la.R = std::min(0.95f, 1.00f * base_s * lamp_a);
				la.G = std::min(0.95f, 0.16f * base_s * lamp_a);
				la.B = std::min(0.95f, 0.08f * base_s * lamp_a);
				GpuLight_Add(GPU_LIGHT_WORLD, la);
			}
			if (lamp_b > 0.02f) {
				GpuWorldLight lb;
				lb.Kind = GPU_LIGHT_POINT;
				lb.X = static_cast<float>(center.X + 76);
				lb.Y = static_cast<float>(center.Y + 48);
				lb.Z = static_cast<float>(gz + 56);
				lb.Reach = 250.0f;
				lb.KZ = 1.0f;
				lb.R = std::min(0.95f, 1.00f * base_s * lamp_b);
				lb.G = std::min(0.95f, 0.16f * base_s * lamp_b);
				lb.B = std::min(0.95f, 0.06f * base_s * lamp_b);
				GpuLight_Add(GPU_LIGHT_WORLD, lb);
			}
		}
	}

	if (night > 0.12f) {
		int cabin_count = 0;
		for (int i = 0; i < Units.Count() && cabin_count < 24; ++i) {
			UnitClass const * u = Units[i];
			if (!Rail_Is_Passenger_Car(u) || !u->IsActive || u->IsInLimbo || u->Strength <= 0
				|| u->CurrentTube >= TUBE_FIRST || u->Cloak != UNCLOAKED) {
				continue;
			}
			if (MainWindow && !Debug_Map && const_cast<UnitClass *>(u)->Visual_Character() != VISUAL_NORMAL) {
				continue;
			}
			Coord const pos = Draw_Position(u);
			if (!Visible(pos) || !On_View(pos, 160.0f)) {
				continue;
			}
			float const s = 0.14f * night * Dev_Look(DEVLOOK_VEHICLE_LIGHTS);
			if (s <= 0.01f) {
				continue;
			}
			GpuWorldLight cab;
			cab.Kind = GPU_LIGHT_POINT;
			cab.X = static_cast<float>(pos.X);
			cab.Y = static_cast<float>(pos.Y);
			cab.Z = static_cast<float>(pos.Z + 42);
			cab.Reach = 155.0f;
			cab.KZ = 1.0f;
			cab.R = std::min(0.9f, 1.00f * s);
			cab.G = std::min(0.9f, 0.78f * s);
			cab.B = std::min(0.9f, 0.44f * s);
			GpuLight_Add(GPU_LIGHT_WORLD, cab);
			cabin_count++;
		}
	}
}


// Presentation-only rail visual effects: electric guide-rail contact arc sparks (crossing caution lights are strictly guarded-only).
void Draw_Rail_Effects(float now)
{
	float const flash = Flash_Scale();

	// Blue-white electric guide-rail contact arc sparks on curves and MonorailSlopes (no exhaust smoke).
	uint32_t const spark_bucket = static_cast<uint32_t>(now * 14.0f);
	for (int i = 0; i < Units.Count(); ++i) {
		UnitClass const * u = Units[i];
		if (!Rail_Is_Locomotive(u) || !u->IsActive || u->IsInLimbo || u->Strength <= 0
			|| u->CurrentTube >= TUBE_FIRST || u->Cloak != UNCLOAKED) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<UnitClass *>(u)->Visual_Character() != VISUAL_NORMAL) {
			continue;
		}
		if (!UnitActivity::Under_Way(const_cast<UnitClass *>(u))) {
			continue;
		}
		float const speed01 = std::clamp(static_cast<float>(u->Speed), 0.0f, 1.0f);
		if (speed01 < RailFX::SPARK_MIN_SPEED) {
			continue;
		}
		Coord const pos = Draw_Position(u);
		if (!Visible(pos) || !On_View(pos, 160.0f)) {
			continue;
		}

		uint32_t const uid = static_cast<uint32_t>(u->ID);
		DirType const fwd = u->PrimaryFacing.Current();
		DirType const back = fwd.Right_180();
		Cell const cell_id = pos.As_Cell();

		bool on_curve = false;
		bool on_slope = false;
		if (Map.In_Radar(cell_id)) {
			CellClass const & cell = Map[cell_id];
			on_curve = RailFX::Is_Curve_Rail_Overlay(
				static_cast<int>(cell.Overlay),
				static_cast<int>(OVERLAY_TRAIN_05),
				static_cast<int>(OVERLAY_TRAIN_12))
				|| (ElevRail::Is_Elevated_Deck(cell.Overlay) && ElevRail::Is_Curve_Deck_Data(cell.OverlayData));
			on_slope = ((IsometricTileTypeClass::MonorailSlopes != ISOTILE_INVALID)
				&& (cell.ITType >= IsometricTileTypeClass::MonorailSlopes)
				&& (cell.ITType < IsometricTileTypeClass::MonorailSlopes + 4))
				|| ElevRail::Is_Elevated_Ramp(cell.Overlay);
		}

		if (RailFX::Spark_Should_Emit(uid, spark_bucket, speed01, on_curve, on_slope) && GpuCfx_Can_Record(2)) {
			float const h_end = ShaderFX::Hash(uid ^ spark_bucket, 11u);
			float const h_side = ShaderFX::Hash(uid ^ spark_bucket, 23u);
			Coord shoe = Move_Coord(pos, (h_end < 0.5f) ? fwd : back, 56);
			shoe = Move_Coord(shoe, (h_side < 0.5f) ? fwd.Left_90() : fwd.Right_90(), 20);
			shoe.Z = pos.Z + 8;
			float sx = 0.0f, sy = 0.0f;
			Project(shoe, sx, sy);
			float const z = Depth(shoe, 10.0f);

			GpuCfxShape spark;
			spark.List = GPU_CFX_WORLD;
			spark.Blend = GPU_CFX_SCREEN;
			spark.Kind = GPU_CFX_SPRAY;
			spark.Seed = ShaderFX::Hash(uid ^ spark_bucket, 37u);
			spark.Age = std::fmod(now * 14.0f, 1.0f);
			spark.Time = now;
			spark.R = 0.62f;
			spark.G = 0.86f;
			spark.B = 1.00f;
			spark.A = (0.45f + 0.30f * speed01) * flash;
			spark.P[2] = 0.65f;
			spark.Upright = true;
			GpuCfx_Box(spark, sx + 0.5f, sy + 0.5f, 6.5f, 5.0f, z);
			Glow_Box(sx, sy, 4.2f, 3.2f, 0.84f, 0.94f, 1.00f, (0.38f + 0.25f * speed01) * flash, z - 1.0f, now, 2.2f);
		}
	}

	// Night & storm-dusk emissive LED head bloom for wayside 3-aspect ABS rail block signals (JPRC05 / JPRC05B).
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	float const bloom_dark = std::clamp(std::max(night, 0.45f * IonStormClass::Render_Storm_Darkness()), 0.0f, 1.0f);
	if (bloom_dark > 0.08f && Terrains.Count() > 0) {
		int bloom_count = 0;
		for (int i = 0; i < Terrains.Count() && bloom_count < 48; ++i) {
			TerrainClass const * t = Terrains[i];
			if (t == nullptr || !t->IsActive || t->IsInLimbo || t->Class == nullptr
				|| t->Class->TrafficSignalMode != TrafficSignal::Mode::RAIL_BLOCK) {
				continue;
			}
			Coord const at = t->Render_Coord();
			if (!Visible(at) || !On_View(at, 120.0f)) {
				continue;
			}
			Cell const cell = t->Get_Cell();
			ShapeSet const * const shape = static_cast<ShapeSet const *>(t->Class->Get_Image_Data());
			int meta_count = 0;
			if (shape == nullptr) {
				if (ShpMeta::Entry const * const meta = Tree_Shp_Meta(*t)) {
					meta_count = meta->Count;
				}
			}
			int const body_frames = (shape != nullptr) ? std::max(1, shape->Get_Count() / 2) : (meta_count > 0 ? std::max(1, meta_count / 2) : 3);
			int const sig_frame = t->Class->Traffic_Signal_Frame(cell, body_frames);
			float sr = 0.0f, sg = 0.0f, sb = 0.0f, sshare = 0.0f;
			TrafficSignal::Light_Tint(TrafficSignal::Mode::RAIL_BLOCK, sig_frame, sr, sg, sb, sshare);
			float const strength = bloom_dark * sshare * flash;
			if (strength <= 0.02f || !GpuCfx_Can_Record(2)) {
				continue;
			}

			// Active lens offset on the 3-aspect JPRC05/05B mast head (0=Green bottom, 1=Amber mid, 2=Red top).
			float const head_y_px = (sig_frame == 0) ? 19.0f : ((sig_frame == 1) ? 21.5f : 24.0f);
			float sx = 0.0f, sy = 0.0f;
			Project(at, sx, sy);
			float const lz = Depth(at, 28.0f);

			GpuCfxShape halo;
			halo.List = GPU_CFX_LIGHT;
			halo.Blend = GPU_CFX_SCREEN;
			halo.Kind = GPU_CFX_GLOW;
			halo.R = sr;
			halo.G = sg;
			halo.B = sb;
			halo.A = std::min(1.0f, 0.58f * strength);
			halo.P[1] = 1.20f;
			GpuCfx_Box(halo, sx, sy - head_y_px, 11.5f, 11.5f, lz);

			GpuCfxShape core = halo;
			core.R = 0.45f + 0.55f * sr;
			core.G = 0.45f + 0.55f * sg;
			core.B = 0.45f + 0.55f * sb;
			core.A = std::min(1.0f, 0.85f * strength);
			core.P[1] = 1.85f;
			GpuCfx_Box(core, sx, sy - head_y_px, 4.5f, 4.5f, lz - 1.0f);
			bloom_count++;
		}
	}
}


void Project_Transport_Hull_Point(
	Vehicle3D::TransportDoorFx const & fx,
	float lx,
	float ly,
	float lz,
	float nearer_bias,
	float & out_sx,
	float & out_sy,
	float & out_z)
{
	float wx = 0.0f, wy = 0.0f, wz = 0.0f;
	fx.Hull.Transform_Point(lx, ly, lz, wx, wy, wz);
	float const rx = 0.70710678f * (wx + wy);
	float const ry = 0.70710678f * (-wx + wy);
	out_sx = static_cast<float>(fx.DrawPoint.X) + rx + 0.5f;
	out_sy = static_cast<float>(fx.DrawPoint.Y) - (0.5f * ry + 0.86602540f * wz) + 0.5f;
	out_z = static_cast<float>(fx.ZAdjust) - GpuMeshPose::LIFT_PER_WORLD_Z * wz - 2.0f - nearer_bias;
}


void Transport_Hull_View_Normal(
	Vehicle3D::TransportDoorFx const & fx,
	float nx_l,
	float ny_l,
	float nz_l,
	float & out_vx,
	float & out_vy,
	float & out_vz)
{
	float wnx = 0.0f, wny = 0.0f, wnz = 0.0f;
	fx.Hull.Rotate_Vec(nx_l, ny_l, nz_l, wnx, wny, wnz);
	float const nrx = 0.70710678f * (wnx + wny);
	float const nry = 0.70710678f * (-wnx + wny);
	out_vx = nrx;
	out_vy = 0.5f * nry + 0.86602540f * wnz;
	out_vz = -0.86602540f * nry + 0.5f * wnz;
	float const len = std::sqrt(out_vx * out_vx + out_vy * out_vy + out_vz * out_vz);
	if (len > 1.0e-4f) {
		out_vx /= len;
		out_vy /= len;
		out_vz /= len;
	}
}


void Emit_Transport_Solid_Quad(
	int list,
	int blend,
	float const (&sx)[4],
	float const (&sy)[4],
	float const (&sz)[4],
	float const (&rgb01)[4][4],
	float now)
{
	static float const u0[4] = { -0.06f, 0.06f, 0.06f, -0.06f };
	static float const v0[4] = { -0.06f, -0.06f, 0.06f, 0.06f };
	GpuCfxCorner corners[4] = {};
	for (int k = 0; k < 4; ++k) {
		corners[k].X = sx[k];
		corners[k].Y = sy[k];
		corners[k].Z = sz[k];
		corners[k].T0[0] = u0[k];
		corners[k].T0[1] = v0[k];
		corners[k].T0[2] = 0.0f;
		corners[k].T0[3] = 0.0f;
		corners[k].T1[0] = 0.0f;
		corners[k].T1[1] = 0.0f;
		corners[k].T1[2] = now;
		corners[k].T2[0] = 0.0f;
		corners[k].T2[1] = 50.0f;
		corners[k].T2[2] = 0.0f;
		corners[k].Rgba[0] = rgb01[k][0];
		corners[k].Rgba[1] = rgb01[k][1];
		corners[k].Rgba[2] = rgb01[k][2];
		corners[k].Rgba[3] = rgb01[k][3];
	}
	GpuCfx_Corners(list, blend, GPU_CFX_RING, corners);
}


// Subtle warm interior troop-bay spill point light behind open 3D ground transports (stronger at night).
void Transport_Door_Lights(void)
{
	float const look_scale = Dev_Look(DEVLOOK_VEHICLE_LIGHTS);
	if (look_scale <= 0.01f) {
		return;
	}
	Vehicle3D::TransportDoorFx doors[Vehicle3D::MAX_TRANSPORT_DOORS];
	int const count = Vehicle3D::Transport_Doors_For_Fx(doors, Vehicle3D::MAX_TRANSPORT_DOORS);
	if (count <= 0) {
		return;
	}
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	float const flash = Flash_Scale();

	for (int i = 0; i < count; ++i) {
		Vehicle3D::TransportDoorFx const & fx = doors[i];
		if (fx.Open <= 0.03f || fx.CabinGlow <= 0.02f || !Visible(fx.WorldCoord)) {
			continue;
		}
		float const out_sign = fx.Front ? 1.0f : -1.0f;
		float wx = 0.0f, wy = 0.0f, wz = 0.0f;
		fx.Hull.Transform_Point(fx.HingeX + 0.5f * fx.LeanX + out_sign * 3.6f, 0.0f, 0.5f * (fx.HingeZ + fx.TopZ), wx, wy, wz);
		Coord const light_at(
			fx.WorldCoord.X + static_cast<int>(std::lround(wx / LEPTONS_TO_PX)),
			fx.WorldCoord.Y - static_cast<int>(std::lround(wy / LEPTONS_TO_PX)),
			fx.WorldCoord.Z + static_cast<int>(std::lround((wz + fx.LiftPx / GpuMeshPose::SIN_60) / LEPTONS_TO_PX)));
		if (!Visible(light_at) || !On_View(light_at, 140.0f)) {
			continue;
		}
		float const s = (0.09f + 0.24f * night) * fx.CabinGlow * fx.Open * look_scale * flash;
		if (s <= 0.01f) {
			continue;
		}
		GpuWorldLight bay;
		bay.Kind = GPU_LIGHT_POINT;
		bay.X = static_cast<float>(light_at.X);
		bay.Y = static_cast<float>(light_at.Y);
		bay.Z = static_cast<float>(light_at.Z);
		bay.Reach = 148.0f;
		bay.KZ = 1.0f;
		bay.R = std::min(0.88f, 1.00f * s);
		bay.G = std::min(0.88f, 0.66f * s);
		bay.B = std::min(0.88f, 0.26f * s);
		GpuLight_Add(GPU_LIGHT_WORLD, bay);
	}
}


// 3D-projected recessed rear troop bay, subtle warm cabin glow, hinged steel ramp plate, and boarding soldier step-in ghosts.
void Draw_Transport_Doors(float now)
{
	Vehicle3D::TransportDoorFx doors[Vehicle3D::MAX_TRANSPORT_DOORS];
	Vehicle3D::TransportGhostFx ghosts[Vehicle3D::MAX_TRANSPORT_GHOSTS];
	int ghost_count = 0;
	int const door_count = Vehicle3D::Transport_Doors_For_Fx(
		doors,
		Vehicle3D::MAX_TRANSPORT_DOORS,
		ghosts,
		Vehicle3D::MAX_TRANSPORT_GHOSTS,
		&ghost_count);
	if (door_count <= 0) {
		return;
	}

	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	float const flash = Flash_Scale();
	float sun_vx = -0.48f, sun_vy = 0.58f, sun_vz = 0.66f;
	GpuSunState sun;
	if (GpuSprite_Get_Sun(sun)) {
		float const slen = std::sqrt(sun.View[0] * sun.View[0] + sun.View[1] * sun.View[1] + sun.View[2] * sun.View[2]);
		if (slen > 0.05f) {
			sun_vx = sun.View[0] / slen;
			sun_vy = sun.View[1] / slen;
			sun_vz = sun.View[2] / slen;
		}
	}

	auto const smooth01 = [](float u) {
		float const t = std::clamp(u, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	};

	for (int di = 0; di < door_count; ++di) {
		Vehicle3D::TransportDoorFx const & fx = doors[di];
		if (!Visible(fx.WorldCoord) || !On_View(fx.WorldCoord, 160.0f) || !GpuCfx_Can_Record(10)) {
			continue;
		}

		float const out_sign = fx.Front ? 1.0f : -1.0f;
		float const hw = std::max(fx.HalfWidth, 2.5f);
		float const z0 = fx.HingeZ;
		float const z1 = fx.Front ? std::max(fx.TopZ, z0 + 0.5f) : std::max(fx.TopZ, z0 + 4.5f);
		float const dz = z1 - z0;
		float const ramp_len = (fx.Front || fx.LeanX != 0.0f) ? std::max(std::hypot(fx.LeanX, dz), 3.0f) : dz;

		float rvx = 0.0f, rvy = 0.0f, rvz = 0.0f;
		Transport_Hull_View_Normal(fx, out_sign, 0.0f, 0.0f, rvx, rvy, rvz);

		// 1. Dark recessed troop-bay interior & warm/amber cabin light. A model with a ramp has a bay behind it.
		if (fx.Open > 0.015f) {
			float const bay_open_a = std::clamp(fx.Open * 1.45f, 0.0f, 0.94f);
			float const warm_k = fx.CabinGlow * (0.28f + 0.56f * night);

			if (!fx.HasRiggedRamp && rvz > 0.025f) {
				float const bay_bot_x = fx.HingeX + out_sign * 0.12f;
				float const bay_top_x = fx.HingeX + fx.LeanX + out_sign * 0.12f;
				float const bay_hw = hw * 0.94f;
				float bx[4], by[4], bz[4];
				Project_Transport_Hull_Point(fx, bay_top_x,  bay_hw, z1, 1.10f, bx[0], by[0], bz[0]);
				Project_Transport_Hull_Point(fx, bay_top_x, -bay_hw, z1, 1.10f, bx[1], by[1], bz[1]);
				Project_Transport_Hull_Point(fx, bay_bot_x, -bay_hw, z0, 1.10f, bx[2], by[2], bz[2]);
				Project_Transport_Hull_Point(fx, bay_bot_x,  bay_hw, z0, 1.10f, bx[3], by[3], bz[3]);

				float const face_vis = std::clamp((rvz - 0.025f) / 0.18f, 0.25f, 1.0f);
				float const ba = bay_open_a * face_vis;
				float const top_r = 0.026f + 0.045f * warm_k;
				float const top_g = 0.024f + 0.028f * warm_k;
				float const top_b = 0.024f + 0.010f * warm_k;
				float const bot_r = 0.055f + 0.220f * warm_k;
				float const bot_g = 0.044f + 0.135f * warm_k;
				float const bot_b = 0.036f + 0.048f * warm_k;
				float const bay_rgba[4][4] = {
					{ top_r, top_g, top_b, ba },
					{ top_r, top_g, top_b, ba },
					{ bot_r, bot_g, bot_b, ba },
					{ bot_r, bot_g, bot_b, ba }
				};
				Emit_Transport_Solid_Quad(GPU_CFX_WORLD, GPU_CFX_ALPHA, bx, by, bz, bay_rgba, now);

				// Warm amber interior dome fixture glow recessed inside the upper troop bay.
				float gx = 0.0f, gy = 0.0f, gz = 0.0f;
				Project_Transport_Hull_Point(fx, fx.HingeX + 0.58f * fx.LeanX + out_sign * 0.28f, 0.0f, z0 + 0.58f * dz, 1.25f, gx, gy, gz);
				float const dome_a = std::clamp((0.18f + 0.42f * night) * fx.CabinGlow * fx.Open * face_vis * flash, 0.0f, 0.72f);
				if (dome_a > 0.01f) {
					Glow_Box(gx - 0.5f, gy - 0.5f, 5.2f + 1.4f * night, 4.4f + 1.2f * night, 1.00f, 0.68f, 0.26f, dome_a, gz, now, 1.8f);
				}
			}

			// Subtle warm cabin ground spill outside the open hatch.
			if (rvz > -0.55f) {
				float spx = 0.0f, spy = 0.0f, spz = 0.0f;
				Project_Transport_Hull_Point(fx, fx.HingeX + out_sign * (0.52f * ramp_len), 0.0f, fx.GroundZ + 0.20f, 0.55f, spx, spy, spz);
				float const spill_a = std::clamp((0.08f + 0.26f * night) * fx.CabinGlow * fx.Open * flash, 0.0f, 0.46f);
				if (spill_a > 0.01f) {
					GpuCfxShape spill;
					spill.List = GPU_CFX_LIGHT;
					spill.Blend = GpuCfx_Lift_Wanted() ? GPU_CFX_LIFT : GPU_CFX_SCREEN;
					spill.Kind = GPU_CFX_GLOW;
					spill.Time = now;
					spill.R = 1.00f;
					spill.G = 0.68f;
					spill.B = 0.28f;
					spill.A = spill_a;
					spill.P[1] = 1.35f;
					GpuCfx_Box(spill, spx, spy, 8.5f + 2.5f * night, 4.8f + 1.4f * night, spz);
				}
			}
		}

		// 2. Crisp 3D-projected hinged steel ramp plate when the .TSM does not yet have a rigged ramp node.
		GpuMeshPose::TransportDoorPlace door_place = { "", fx.HingeX, hw, z0, z1, fx.GroundZ, fx.LeanX, fx.Front };
		float const rot = fx.Open * GpuMeshPose::Transport_Door_Full_Open_Rad(door_place);
		float const cr = std::cos(rot);
		float const sr = std::sin(rot);
		float const vec_x = cr * fx.LeanX + sr * dz;
		float const vec_z = -sr * fx.LeanX + cr * dz;
		float const vec_len = std::max(std::hypot(vec_x, vec_z), 1.0e-4f);
		float const dir_x = vec_x / vec_len;
		float const dir_z = vec_z / vec_len;
		float const hng_x = fx.HingeX + out_sign * 0.16f;
		float const hng_z = z0;
		float const tip_x = hng_x + vec_x;
		float const tip_z = hng_z + vec_z;

		if (!fx.HasRiggedRamp && fx.Open > 0.01f && GpuCfx_Can_Record(6)) {
			// Ground contact shadow beneath the lowered steel ramp plate.
			if (fx.Open > 0.30f) {
				float const sh_a = 0.38f * smooth01((fx.Open - 0.30f) / 0.70f);
				float sx_sh[4], sy_sh[4], sz_sh[4];
				float const sh_z = fx.GroundZ + 0.06f;
				float const sh_tip_x = hng_x + vec_x * 1.03f;
				Project_Transport_Hull_Point(fx, hng_x,     hw * 0.96f, sh_z, 0.35f, sx_sh[0], sy_sh[0], sz_sh[0]);
				Project_Transport_Hull_Point(fx, hng_x,    -hw * 0.96f, sh_z, 0.35f, sx_sh[1], sy_sh[1], sz_sh[1]);
				Project_Transport_Hull_Point(fx, sh_tip_x, -hw * 0.92f, sh_z, 0.35f, sx_sh[2], sy_sh[2], sz_sh[2]);
				Project_Transport_Hull_Point(fx, sh_tip_x,  hw * 0.92f, sh_z, 0.35f, sx_sh[3], sy_sh[3], sz_sh[3]);
				float const sh_rgba[4][4] = {
					{ 0.02f, 0.02f, 0.03f, sh_a },
					{ 0.02f, 0.02f, 0.03f, sh_a },
					{ 0.02f, 0.02f, 0.03f, sh_a * 0.72f },
					{ 0.02f, 0.02f, 0.03f, sh_a * 0.72f }
				};
				Emit_Transport_Solid_Quad(GPU_CFX_WORLD, GPU_CFX_ALPHA, sx_sh, sy_sh, sz_sh, sh_rgba, now);
			}

			// Inner walk-on tread normal (-out_sign * dir_z, 0, +out_sign * dir_x) vs outer armor plate normal.
			float ivx = 0.0f, ivy = 0.0f, ivz = 0.0f;
			Transport_Hull_View_Normal(fx, -out_sign * dir_z, 0.0f, out_sign * dir_x, ivx, ivy, ivz);
			bool const tread_side = (ivz >= 0.0f);
			float const nvx = tread_side ? ivx : -ivx;
			float const nvy = tread_side ? ivy : -ivy;
			float const nvz = tread_side ? ivz : -ivz;
			float const ndotl = std::clamp(nvx * sun_vx + nvy * sun_vy + nvz * sun_vz, 0.0f, 1.0f);
			float const face_shade = fx.CellLight * (0.46f + 0.58f * ndotl) * (tread_side ? 0.88f : 1.04f);
			float const bay_warm = tread_side ? (fx.CabinGlow * fx.Open * (0.12f + 0.24f * night)) : 0.0f;

			float const hng_hw = hw * 0.93f;
			float const tip_hw = hw * 0.88f;
			float rx_p[4], ry_p[4], rz_p[4];
			Project_Transport_Hull_Point(fx, hng_x,  hng_hw, hng_z, 1.45f, rx_p[0], ry_p[0], rz_p[0]);
			Project_Transport_Hull_Point(fx, hng_x, -hng_hw, hng_z, 1.45f, rx_p[1], ry_p[1], rz_p[1]);
			Project_Transport_Hull_Point(fx, tip_x, -tip_hw, tip_z, 1.45f, rx_p[2], ry_p[2], rz_p[2]);
			Project_Transport_Hull_Point(fx, tip_x,  tip_hw, tip_z, 1.45f, rx_p[3], ry_p[3], rz_p[3]);

			float const hr = std::clamp(fx.ArmorTint[0] * face_shade * 0.92f + bay_warm * 0.95f, 0.04f, 1.0f);
			float const hg = std::clamp(fx.ArmorTint[1] * face_shade * 0.92f + bay_warm * 0.62f, 0.04f, 1.0f);
			float const hb = std::clamp(fx.ArmorTint[2] * face_shade * 0.92f + bay_warm * 0.24f, 0.04f, 1.0f);
			float const tr = std::clamp(fx.ArmorTint[0] * face_shade * 1.06f, 0.05f, 1.0f);
			float const tg = std::clamp(fx.ArmorTint[1] * face_shade * 1.06f, 0.05f, 1.0f);
			float const tb = std::clamp(fx.ArmorTint[2] * face_shade * 1.06f, 0.05f, 1.0f);
			float const ramp_rgba[4][4] = {
				{ hr, hg, hb, 0.98f },
				{ hr, hg, hb, 0.98f },
				{ tr, tg, tb, 0.98f },
				{ tr, tg, tb, 0.98f }
			};
			Emit_Transport_Solid_Quad(GPU_CFX_WORLD, GPU_CFX_ALPHA, rx_p, ry_p, rz_p, ramp_rgba, now);

			// Raised steel side-rail bevels and leading-edge lip highlight.
			float lvx = 0.0f, lvy = 0.0f, lvz = 0.0f;
			Transport_Hull_View_Normal(fx, 0.0f, 1.0f, 0.0f, lvx, lvy, lvz);
			float const left_sun = std::clamp(0.65f + 0.55f * (lvx * sun_vx + lvy * sun_vy + lvz * sun_vz), 0.55f, 1.35f);
			float const right_sun = std::clamp(0.65f - 0.55f * (lvx * sun_vx + lvy * sun_vy + lvz * sun_vz), 0.55f, 1.35f);
			float const rail_w = 0.62f;
			for (int side = 0; side < 2; ++side) {
				float const sgn = (side == 0) ? 1.0f : -1.0f;
				float const k_lit = ((side == 0) ? left_sun : right_sun) * std::max(face_shade, 0.30f * fx.CellLight) * 1.24f;
				float const rr = std::clamp(fx.ArmorTint[0] * k_lit + 0.06f * fx.CellLight, 0.06f, 1.0f);
				float const rg = std::clamp(fx.ArmorTint[1] * k_lit + 0.06f * fx.CellLight, 0.06f, 1.0f);
				float const rb = std::clamp(fx.ArmorTint[2] * k_lit + 0.06f * fx.CellLight, 0.06f, 1.0f);
				float bx_r[4], by_r[4], bz_r[4];
				Project_Transport_Hull_Point(fx, hng_x, sgn * hng_hw,            hng_z, 1.62f, bx_r[0], by_r[0], bz_r[0]);
				Project_Transport_Hull_Point(fx, hng_x, sgn * (hng_hw - rail_w), hng_z, 1.62f, bx_r[1], by_r[1], bz_r[1]);
				Project_Transport_Hull_Point(fx, tip_x, sgn * (tip_hw - rail_w), tip_z, 1.62f, bx_r[2], by_r[2], bz_r[2]);
				Project_Transport_Hull_Point(fx, tip_x, sgn * tip_hw,            tip_z, 1.62f, bx_r[3], by_r[3], bz_r[3]);
				float const rail_rgba[4][4] = {
					{ rr, rg, rb, 0.96f },
					{ rr, rg, rb, 0.96f },
					{ rr, rg, rb, 0.96f },
					{ rr, rg, rb, 0.96f }
				};
				Emit_Transport_Solid_Quad(GPU_CFX_WORLD, GPU_CFX_ALPHA, bx_r, by_r, bz_r, rail_rgba, now);
			}

			// Leading-edge steel ramp lip bevel.
			{
				float const lip_s0 = std::max(vec_len - 0.55f, 0.0f);
				float const lip_x0 = hng_x + lip_s0 * dir_x;
				float const lip_z0 = hng_z + lip_s0 * dir_z;
				float const lr = std::clamp(tr * 1.24f + 0.05f * fx.CellLight, 0.08f, 1.0f);
				float const lg = std::clamp(tg * 1.24f + 0.05f * fx.CellLight, 0.08f, 1.0f);
				float const lb = std::clamp(tb * 1.24f + 0.05f * fx.CellLight, 0.08f, 1.0f);
				float lx_q[4], ly_q[4], lz_q[4];
				Project_Transport_Hull_Point(fx, lip_x0,  tip_hw, lip_z0, 1.64f, lx_q[0], ly_q[0], lz_q[0]);
				Project_Transport_Hull_Point(fx, lip_x0, -tip_hw, lip_z0, 1.64f, lx_q[1], ly_q[1], lz_q[1]);
				Project_Transport_Hull_Point(fx, tip_x,  -tip_hw, tip_z,  1.64f, lx_q[2], ly_q[2], lz_q[2]);
				Project_Transport_Hull_Point(fx, tip_x,   tip_hw, tip_z,  1.64f, lx_q[3], ly_q[3], lz_q[3]);
				float const lip_rgba[4][4] = {
					{ lr, lg, lb, 0.94f },
					{ lr, lg, lb, 0.94f },
					{ lr, lg, lb, 0.94f },
					{ lr, lg, lb, 0.94f }
				};
				Emit_Transport_Solid_Quad(GPU_CFX_WORLD, GPU_CFX_ALPHA, lx_q, ly_q, lz_q, lip_rgba, now);
			}

			// Lateral anti-slip tread bars across the inner walk-on deck when visible.
			if (tread_side && ivz > 0.06f && GpuCfx_Can_Record(3)) {
				static float const TREAD_SHARES[3] = { 0.25f, 0.50f, 0.75f };
				float const gr = std::clamp(fx.ArmorTint[0] * face_shade * 0.48f, 0.02f, 0.65f);
				float const gg = std::clamp(fx.ArmorTint[1] * face_shade * 0.48f, 0.02f, 0.65f);
				float const gb = std::clamp(fx.ArmorTint[2] * face_shade * 0.48f, 0.02f, 0.65f);
				for (float share : TREAD_SHARES) {
					float const s_a = (share - 0.028f) * vec_len;
					float const s_b = (share + 0.028f) * vec_len;
					float const tread_hw = (hng_hw + (tip_hw - hng_hw) * share) - rail_w * 1.15f;
					if (tread_hw <= 0.5f) {
						continue;
					}
					float tx_q[4], ty_q[4], tz_q[4];
					Project_Transport_Hull_Point(fx, hng_x + s_a * dir_x,  tread_hw, hng_z + s_a * dir_z, 1.66f, tx_q[0], ty_q[0], tz_q[0]);
					Project_Transport_Hull_Point(fx, hng_x + s_a * dir_x, -tread_hw, hng_z + s_a * dir_z, 1.66f, tx_q[1], ty_q[1], tz_q[1]);
					Project_Transport_Hull_Point(fx, hng_x + s_b * dir_x, -tread_hw, hng_z + s_b * dir_z, 1.66f, tx_q[2], ty_q[2], tz_q[2]);
					Project_Transport_Hull_Point(fx, hng_x + s_b * dir_x,  tread_hw, hng_z + s_b * dir_z, 1.66f, tx_q[3], ty_q[3], tz_q[3]);
					float const tread_rgba[4][4] = {
						{ gr, gg, gb, 0.88f },
						{ gr, gg, gb, 0.88f },
						{ gr * 1.45f, gg * 1.45f, gb * 1.45f, 0.88f },
						{ gr * 1.45f, gg * 1.45f, gb * 1.45f, 0.88f }
					};
					Emit_Transport_Solid_Quad(GPU_CFX_WORLD, GPU_CFX_ALPHA, tx_q, ty_q, tz_q, tread_rgba, now);
				}
			}
		}

		// 3. Boarding soldier ghost figures stepping smoothly from StartWorld up the moving rear ramp into the recessed bay (~0.28s).
		for (int gi = 0; gi < ghost_count; ++gi) {
			Vehicle3D::TransportGhostFx const & g = ghosts[gi];
			if (g.IsQuadruped || g.TransportId != fx.TransportId || !Visible(g.StartWorld) || !GpuCfx_Can_Record(3)) {
				continue;
			}
			float const u = std::clamp(g.Progress, 0.0f, 1.0f);
			// Smooth brisk stride progression: steady climb up the ramp and into the dark bay without snapping.
			float const s = 0.32f * u + 0.68f * (1.0f - (1.0f - u) * (1.0f - u));

			float x0_raw = 0.0f, y0_raw = 0.0f;
			Project(g.StartWorld, x0_raw, y0_raw);
			float const x0 = x0_raw + 0.5f;
			float const y0 = y0_raw + 0.5f;
			float const z_start = Ground_Depth_Row(g.StartWorld, 3.2f, y0_raw);

			float x_sill = 0.0f, y_sill = 0.0f, z_sill = 0.0f;
			Project_Transport_Hull_Point(fx, fx.HingeX + out_sign * 0.65f, g.LateralMeshY * 0.72f, z0 + 0.35f, 1.95f, x_sill, y_sill, z_sill);

			float x_bay = 0.0f, y_bay = 0.0f, z_bay = 0.0f;
			Project_Transport_Hull_Point(fx, fx.HingeX - out_sign * 3.40f, g.LateralMeshY * 0.38f, z0 + 0.85f, 1.05f, x_bay, y_bay, z_bay);

			float const inv_s = 1.0f - s;
			float const w0 = inv_s * inv_s;
			float const w1 = 2.0f * inv_s * s;
			float const w2 = s * s;
			float const foot_x = w0 * x0 + w1 * x_sill + w2 * x_bay;
			float const foot_y = w0 * y0 + w1 * y_sill + w2 * y_bay - 0.9f * std::fabs(std::sin(u * 2.5f * GpuMeshPose::PI_F));
			float const foot_z = w0 * z_start + w1 * z_sill + w2 * z_bay;

			// Ducking scale & bay-shadow absorption as the soldier enters the recessed troop bay (zero abrupt pop-out).
			float const enter_u = smooth01((u - 0.36f) / 0.64f);
			float const duck_scale = 1.0f - 0.24f * enter_u;
			float const bay_dark = 1.0f - 0.84f * smooth01((u - 0.42f) / 0.54f);
			float const deep_absorb = 1.0f - smooth01((u - 0.74f) / 0.26f);
			float const cabin_rim = fx.CabinGlow * (0.20f + 0.35f * night) * std::sin(smooth01((u - 0.25f) / 0.65f) * GpuMeshPose::PI_F);

			float const fig_h = std::max(15.2f * g.HeightScale * duck_scale, 6.5f);
			float const fig_hw = std::max(0.45f * fig_h * g.WidthScale, 3.0f);
			float const dx_screen = (x_bay - x0);
			float const facing_sign = (dx_screen >= 0.0f) ? 0.10f : -0.10f;	// |p4| < 0.15 keeps umbrella off in GPU_CFX_CROWD.
			float const stride = std::sin(u * 2.5f * 2.0f * GpuMeshPose::PI_F + ShaderFX::Hash(g.Seed, 7u) * 6.2831853f);

			// Boot contact shadow on the ramp / ground.
			{
				GpuCfxShape bsh;
				bsh.List = GPU_CFX_WORLD;
				bsh.Blend = GPU_CFX_ALPHA;
				bsh.Kind = GPU_CFX_CROWD;
				bsh.Seed = ShaderFX::Hash(g.Seed, 11u);
				bsh.Time = now;
				bsh.A = 0.34f * deep_absorb * (1.0f - 0.5f * enter_u);
				bsh.P[0] = fig_h;
				bsh.P[2] = 1.0f;
				GpuCfx_Box(bsh, foot_x, foot_y, fig_hw * 0.68f, fig_hw * 0.34f, foot_z + 0.15f);
			}

			float const lit = fx.CellLight * bay_dark;
			GpuCfxShape fig;
			fig.List = GPU_CFX_WORLD;
			fig.Blend = GPU_CFX_ALPHA;
			fig.Kind = GPU_CFX_CROWD;
			fig.Seed = ShaderFX::Hash(g.Seed, 19u);
			fig.Age = 0.0f;
			fig.Time = now;
			fig.R = std::clamp(g.Color[0] * lit + cabin_rim * 0.95f, 0.02f, 1.0f);
			fig.G = std::clamp(g.Color[1] * lit + cabin_rim * 0.62f, 0.02f, 1.0f);
			fig.B = std::clamp(g.Color[2] * lit + cabin_rim * 0.24f, 0.02f, 1.0f);
			fig.A = std::clamp(0.96f * deep_absorb, 0.0f, 1.0f);
			fig.P[0] = fig_h;
			fig.P[1] = stride;
			fig.P[2] = 0.0f;
			fig.P[3] = 1.0f;
			fig.P[4] = facing_sign;
			GpuCfx_Upright(fig, foot_x, foot_y, fig_hw, fig_h, foot_z);

			if (g.IsCyborg && deep_absorb > 0.08f) {
				GpuCfxShape visor;
				visor.List = GPU_CFX_LIGHT;
				visor.Blend = GPU_CFX_SCREEN;
				visor.Kind = GPU_CFX_GLOW;
				visor.Time = now;
				visor.R = g.Accent[0];
				visor.G = g.Accent[1];
				visor.B = g.Accent[2];
				visor.A = 0.52f * deep_absorb * flash;
				visor.P[1] = 2.2f;
				GpuCfx_Box(visor, foot_x + facing_sign * 4.0f, foot_y - 0.76f * fig_h, 1.8f, 1.4f, foot_z - 0.76f * fig_h - 0.2f);
			}
		}
	}
}

} // namespace


float ShaderFX::Hash(unsigned a, unsigned b)
{
	uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
	h ^= h >> 16;
	h *= 0x85EBCA6Bu;
	h ^= h >> 13;
	h *= 0xC2B2AE35u;
	h ^= h >> 16;
	return static_cast<float>(h & 0xFFFFFFu) / 16777216.0f;
}


float ShaderFX::Floater_Discharge(int unit_id)
{
	float level = 0.0f;
	float const alpha = std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	for (int i = 0; i < LF::EVENTS; i++) {
		if (_Discharges[i].Used && _Discharges[i].Unit == unit_id) {
			level = std::max(level, Discharge_Level(_Discharges[i], alpha));
		}
	}
	return level;
}


float ShaderFX::Fiend_Flare(int infantry_id)
{
	float level = 0.0f;
	float const alpha = std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	for (int i = 0; i < LZ::EVENTS; i++) {
		if (_Shards[i].Used && _Shards[i].Unit == infantry_id) {
			level = std::max(level, std::clamp(1.0f - Shard_Age(_Shards[i], alpha) / LZ::LIFE_FRAMES, 0.0f, 1.0f));
		}
	}
	return level;
}


void ShaderFX::Add_Lights(void)
{
	if (!GpuCfx_Recording() || TacticalMap == nullptr) {
		return;
	}
	for (int i = 0; i < LaserDrawClass::LaserDraws.Count(); i++) {
		LaserDrawClass const * l = LaserDrawClass::LaserDraws[i];
		if (l == nullptr || l->FxStyle == LaserDrawClass::FX_LEGACY || !Laser_Visible(*l)) {
			continue;
		}
		if (l->FxStyle == LaserDrawClass::FX_LIGHTNING || l->FxStyle == LaserDrawClass::FX_ION_LIGHTNING) {
			Bolt_Light(*l);
			continue;
		}
		bool const rail = (l->FxStyle == LaserDrawClass::FX_RAIL);
		float r, g, b;
		Rgb_Unit(l->InnerColor, r, g, b);
		float const fade = Life_Fade(Laser_Age(*l), rail ? LB::RAIL_HOLD : LB::LASER_HOLD);
		Beam_Lights(Vehicle3D::Beam_Start(l->Start), l->End, r, g, b, LB::LIGHT_STRENGTH * fade * (rail ? 1.1f : 1.0f));
	}
	Ion_Lights(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f));
	Floater_Lights(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f));
	Visceroid_Lights();
	Wild_Lights();
	Emp_Lights(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f));
	Nuke_Lights(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f));
	LiqTib_Lights(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f));
	Storage_Rupture_Lights(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f));
	StructFX::Add_Lights();
	Bullet_Trail_Lights(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f));
	Meteor_Lights(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f));
	Fire_Lights(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f));
	Ground_Fire_Lights();
	Generator_Lights();
	Dropship_Lights();
	Drop_Pod_Lights(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f));
	Crate_Lights();
	Rail_Lights();
	Transport_Door_Lights();
}


struct LeapFront
{
	bool Used = false;
	Fireball Front;
	float Strength = 0.0f;
};
constexpr int LEAP_FRONTS_MAX = 32;
LeapFront _LeapFronts[LEAP_FRONTS_MAX];
int _LeapFrontHead = 0;


static void Draw_Leap_Fronts(float now, float alpha)
{
	for (LeapFront & e : _LeapFronts) {
		if (!e.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - e.Front.Frame) - 1.0f + alpha;
		if (age < -1.0f || age > 40.0f) {
			e.Used = false;
			continue;
		}
		if (age >= 0.0f && Visible(e.Front.At)) {
			// A front this small starts narrower than its wall is tall and would show as a disc: skip those frames.
			Draw_Fire_Ring(e.Front, age + 2.0f, now, e.Strength);
		}
	}
}


/*
 * Midday heat haze over sand (L5, docs/gpu_lighting.md section 20): a grid of wavering patches over
 * the view's sand cells while the hour's look gives heat (midday, clear, no rain, storm or fog).
 */
static void Draw_Heat_Haze(void)
{
	namespace LH = ShaderFxLook::Heat;
	DaylightLookType look;
	IonStormClass::Render_Daylight_Look(look);
	float const heat = look.Heat * Dev_Look(DEVLOOK_HAZE);
	if (heat <= 0.01f || TacticalMap == nullptr) {
		return;
	}
	int const w = TacticalRect.Width;
	int const h = TacticalRect.Height;
	unsigned n = 0;
	for (float y = LH::HEAT_GRID_PX * 0.5f; y < float(h) && _Hazes < LH::MAX_HAZES; y += LH::HEAT_GRID_PX) {
		float const down = std::clamp(y / float(std::max(h, 1)), 0.0f, 1.0f);
		float const px = (LH::HEAT_TOP_PX + (LH::HEAT_BOTTOM_PX - LH::HEAT_TOP_PX) * down) * heat;
		for (float x = LH::HEAT_GRID_PX * 0.5f; x < float(w) && _Hazes < LH::MAX_HAZES; x += LH::HEAT_GRID_PX) {
			Cell const cell = TacticalMap->Pixel_To_Cell(Point2D(TacticalRect.X + int(x), TacticalRect.Y + int(y)));
			if (!GpuTerrain_Cell_Is_Sand(cell.X, cell.Y)) {
				continue;
			}
			Haze_Shimmer(Map[cell].Cell_Coord(), LH::HEAT_RX, LH::HEAT_RY, px, 0x4EA7u + (++n));
		}
	}
}


/*
 * Render-only Blue Tiberium chain-reaction pre-detonation crackle (on delayed INVISO fuses over
 * Blue Tiberium cells) and flying NeonBlue CRYSTAL1..4 shard trails.
 */
static void Draw_Blue_Tiberium_Reactions(float now, float alpha)
{
	if (Dev_Look(DEVLOOK_COMBAT) <= 0.0f && Dev_Look(DEVLOOK_TIBERIUM) <= 0.0f) {
		return;
	}
	float const flash = Flash_Scale();
	int fuses_drawn = 0;
	int shards_drawn = 0;
	unsigned const arc_step = static_cast<unsigned>(now * 20.0f);

	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass const * a = Anims[i];
		if (a == nullptr || !a->IsActive || a->Class == nullptr) {
			continue;
		}

		// 1. Pre-detonation crystal overload crackle on delayed INVISO fuses sitting on Blue Tiberium cells.
		if (a->Delay > 0 && fuses_drawn < 36 && _stricmp(a->Class->IniName, "INVISO") == 0) {
			Coord const at = a->Center_Coord();
			if (Tiberium_Cell_Species(at) != 1 || !Visible(at) || !GpuCfx_Can_Record(4)) {
				continue;
			}
			fuses_drawn++;
			unsigned const id = static_cast<unsigned>(a->ID);
			float const rem = std::max(0.0f, static_cast<float>(a->Delay) - alpha);
			float const charge = 1.0f - std::clamp(rem / 18.0f, 0.0f, 0.82f);
			float const pulse = 0.72f + 0.28f * std::sin(now * 26.0f + ShaderFX::Hash(id, 3u) * 6.2831853f);
			Coord g = at;
			g.Z = Map.Get_Height_GL(at);
			float px = 0.0f, py = 0.0f;
			Project(g, px, py);
			float const z = Ground_Depth(g, 3.0f);

			Glow_Box(px, py - 2.0f, 16.0f + 8.0f * charge, 10.0f + 5.0f * charge,
				0.18f, 0.78f, 1.0f, (0.34f + 0.44f * charge) * pulse * flash, z, now, 1.6f);

			if (_Beams < LB::MAX_BEAMS - 2) {
				int const arcs = (rem < 8.0f) ? 2 : 1;
				for (int k = 0; k < arcs; k++) {
					float const a0 = ShaderFX::Hash(id ^ arc_step, 17u + static_cast<unsigned>(k)) * 6.2831853f;
					float const a1 = a0 + 1.4f + 1.8f * ShaderFX::Hash(id ^ arc_step, 29u + static_cast<unsigned>(k));
					float const r0 = 5.0f + 8.0f * ShaderFX::Hash(id ^ arc_step, 41u + static_cast<unsigned>(k));
					float const r1 = 6.0f + 10.0f * charge;
					Emp_Arc(px + std::cos(a0) * r0, py + std::sin(a0) * r0 * 0.55f - 2.0f,
						px + std::cos(a1) * r1, py + std::sin(a1) * r1 * 0.55f - 5.0f * charge,
						z - 1.0f, id + static_cast<unsigned>(k) * 67u, now, LE::ARC_A * (0.55f + 0.45f * charge) * flash);
				}
			}

			if (rem < 10.0f && GpuCfx_Can_Record(1)) {
				GpuCfxShape glint;
				glint.List = GPU_CFX_LIGHT;
				glint.Blend = GPU_CFX_SCREEN;
				glint.Kind = GPU_CFX_GLINT;
				glint.Seed = ShaderFX::Hash(id, 53u);
				glint.Age = charge;
				glint.Time = now;
				glint.R = 0.52f;
				glint.G = 0.92f;
				glint.B = 1.0f;
				glint.A = 0.72f * charge * pulse * flash;
				glint.P[0] = 5.2f;
				glint.P[1] = now * 3.2f + ShaderFX::Hash(id, 61u) * 3.14159f;
				GpuCfx_Box(glint, px + 0.5f, py - 3.0f + 0.5f, 8.5f + 4.5f * charge, 8.5f + 4.5f * charge, z - 1.2f);
			}
			continue;
		}

		// 2. Luminous faceted NeonBlue crystal wake on airborne bouncing CRYSTAL1..4 shards.
		if (a->IsBouncing && a->Class->IsTiberium && a->AlternativeDrawer != nullptr && shards_drawn < 32) {
			bool is_blue_drawer = false;
			for (int t = 0; t < Tiberiums.Count(); ++t) {
				TiberiumClass const * tptr = Tiberiums[t];
				if (tptr != nullptr && tptr->Color >= 0 && tptr->Color < ColorSchemes.Count()
					&& ColorSchemes[tptr->Color] != nullptr
					&& ColorSchemes[tptr->Color]->Converter == a->AlternativeDrawer) {
					char const * sname = ColorSchemes[tptr->Color]->Name;
					if (t == TIBERIUM_CRUENTUS || t == TIBERIUM_VINIFERA
						|| (sname != nullptr && (Contains_No_Case(sname, "Blue") || Contains_No_Case(sname, "Cyan")))) {
						is_blue_drawer = true;
					}
					break;
				}
			}
			if (!is_blue_drawer) {
				continue;
			}
			Coord const cur = a->Render_Coord();
			if (!Visible(cur) || !GpuCfx_Can_Record(3)) {
				continue;
			}
			shards_drawn++;
			unsigned const id = static_cast<unsigned>(a->ID);
			Vector3 const vel = a->Bounce.Velocity;
			Coord const prev(
				cur.X - static_cast<int>(vel.X * 1.5f),
				cur.Y - static_cast<int>(vel.Y * 1.5f),
				cur.Z - static_cast<int>(vel.Z * 1.5f));
			float hx = 0.0f, hy = 0.0f, tx = 0.0f, ty = 0.0f;
			Project(cur, hx, hy);
			Project(prev, tx, ty);
			float dx = tx - hx;
			float dy = ty - hy;
			float const len = std::sqrt(dx * dx + dy * dy);
			if (len > 0.5f) {
				dx /= len;
				dy /= len;
			} else {
				dx = 0.0f;
				dy = 1.0f;
			}
			float const z = Projectile_Depth(cur, 0.0f);

			GpuCfxShape sh;
			sh.List = GPU_CFX_LIGHT;
			sh.Blend = GPU_CFX_SCREEN;
			sh.Kind = GPU_CFX_SHARD;
			sh.Seed = ShaderFX::Hash(id, 37u);
			sh.Time = now;
			sh.R = 0.24f;
			sh.G = 0.84f;
			sh.B = 1.0f;
			sh.A = 0.92f * flash;
			sh.P[0] = 15.0f;
			sh.P[1] = 2.8f;
			GpuCfx_Oriented(sh, hx, hy, dx, dy, -4.5f, 16.5f, 5.0f, z, z);

			Glow_Box(hx, hy, 9.5f, 7.5f, 0.20f, 0.78f, 1.0f, 0.62f * flash, z + 0.5f, now, 2.0f);

			GpuCfxShape glint;
			glint.List = GPU_CFX_LIGHT;
			glint.Blend = GPU_CFX_SCREEN;
			glint.Kind = GPU_CFX_GLINT;
			glint.Seed = ShaderFX::Hash(id, 43u);
			glint.Age = 0.9f;
			glint.Time = now;
			glint.R = 0.66f;
			glint.G = 0.95f;
			glint.B = 1.0f;
			glint.A = 0.78f * flash;
			glint.P[0] = 5.5f;
			glint.P[1] = now * 5.0f + ShaderFX::Hash(id, 59u) * 3.14159f;
			GpuCfx_Box(glint, hx + 0.5f, hy + 0.5f, 7.0f, 7.0f, z - 0.5f);
		}
	}
}


void ShaderFX::Render(void)
{
	if (!GpuCfx_Recording() || TacticalMap == nullptr) {
		return;
	}
	Frame_Counters();
	Track_Bullets();
	Track_Water_Splash_Entities();
	float const now = Clock();
	float const alpha = std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	Draw_Sonic_Waves(now);
	Draw_Ion_Blasts(now, alpha);
	Draw_Walls(now, alpha);
	Draw_Plasma(now, alpha);
	Draw_Bullet_Shards(now, alpha);
	Draw_Blue_Tiberium_Reactions(now, alpha);
	Draw_Bullet_Trails(now, alpha);
	Draw_Emp_Balls(now, alpha);
	Draw_Emp_Pulses(alpha);
	Draw_Nuke_Detonations(now, alpha);
	Draw_LiqTib_Detonations(now, alpha);
	Draw_Tiberium_Storage_Ruptures(now, alpha);
	Draw_Meteors(now, alpha);
	Draw_Meteor_Impacts(now, alpha);
	Draw_Early_Blast_Ground_Previews(now, alpha);
	Draw_Fireballs(now, alpha);
	Draw_Leap_Fronts(now, alpha);
	Draw_Debris(now, alpha);
	Draw_Shots(now, alpha);
	Draw_Hits(now, alpha);
	Track_Air();
	Draw_Contrails();
	Draw_Aircraft(now);
	Draw_Jumpjets(now);
	Track_Units();
	Draw_Wakes();
	AmphibFX::Draw_Splashes(now);
	Judge_Wake_Anims();
	Draw_Digs(now, alpha);
	Draw_Underground_Trails(now, alpha);
	Draw_Vein_Tendrils(now);
	Goo_Sun_Update();
	Draw_Heat_Haze();
	GasFX::Draw();
	Wander_Sparks();
	Draw_Slime(now, alpha);
	Track_Puddles();
	Draw_Puddles(now, alpha);
	Draw_Prints(now);
	Draw_Discharges(now, alpha);
	Draw_Shards(now, alpha);
	Draw_Dust(now, alpha);
	Draw_Dropships(now, alpha);
	Draw_Drop_Vapour(now, alpha);
	Draw_Drop_Blasts(now, alpha);
	Draw_Drop_Pods(now, alpha);
	Draw_Burning();
	Draw_Blast_Shimmer();
	Draw_Ground_Fires(now);
	Flame_Prune(now);
	Draw_Generators(now);
	StructFX::Draw();
	Draw_Crate_Effects(now);
	Draw_Rail_Effects(now);
	Draw_Transport_Doors(now);
	GpuBirds::Render();
	SimCrowd::Render_Accessories();
	RoadTraffic::Render_FX();
	GpuCrowds::Render();
	_AirPoses.clear();
}


void ShaderFX::Dig_Event(Coord const & at, int kind, TechnoClass const * unit)
{
	if (TacticalMap == nullptr) {
		return;
	}
	bool const pre_breach = (kind == 2);
	int const eff_kind = pre_breach ? 1 : kind;
	UnitClass const * u = (unit != nullptr && unit->RTTI == RTTI_UNIT) ? static_cast<UnitClass const *>(unit) : nullptr;
	float const half_width = (u != nullptr) ? Burrow_Half_Width(*u) : LK::W_DEFAULT_PX;
	if (Visible(at)) {
		GpuGrass_Stamp_Burrow(at.X, at.Y, LK::GRASS_TRAMPLE_CELLS * std::max(1.0f, half_width / LK::W_DEFAULT_PX));
		GpuBirds::Disturb(at, 0.8f, 6.0f);
	}
	BurrowTrack * track = nullptr;
	if (u != nullptr) {
		track = &_Burrows[u->ID];
		track->Seen = Frame;
		if (track->Rec >= 0) {
			DigEvent & open = _Digs[track->Rec];
			if (open.Used && open.Id == u->ID && open.End < 0) {
				if (eff_kind == 0 && open.Kind == 0) {
					if (open.Sink < 0) {
						open.Sink = Frame;
					}
					return;
				}
				if (kind == 1 && open.Kind == 1 && open.Breach < 0) {
					// Pre-breach heave transitions seamlessly into the surfacing breakout on the same site & fracture seed.
					open.Breach = Frame;
					open.At = at;
					open.Dir = static_cast<int>(u->PrimaryFacing.Current().As_Dir256());
					return;
				}
				open.End = Frame;
			}
			track->Rec = -1;
		}
	}
	int const index = _DigHead;
	DigEvent & e = _Digs[index];
	_DigHead = (_DigHead + 1) % LK::EVENTS;
	e.At = at;
	e.Frame = Frame;
	e.End = (u != nullptr) ? -1 : Frame + static_cast<int>(LK::FALLBACK_S * static_cast<float>(TICKS_PER_SECOND));
	e.Sink = -1;
	e.Breach = pre_breach ? -1 : Frame;
	e.DigInS = 0.6f;
	if (u != nullptr && u->Class != nullptr && u->Class->ROT > 0) {
		e.DigInS = static_cast<float>(64.0 / u->Class->ROT / std::max(Rule->TunnelSpeed, 0.1)) / static_cast<float>(TICKS_PER_SECOND);
	}
	e.Seed = static_cast<unsigned>(at.X) * 73856093u ^ static_cast<unsigned>(at.Y) * 19349663u ^ static_cast<unsigned>(Frame) * 83492791u ^ static_cast<unsigned>(eff_kind);
	e.Kind = eff_kind;
	e.Id = (u != nullptr) ? u->ID : -1;
	e.Dir = (u != nullptr) ? static_cast<int>(u->PrimaryFacing.Current().As_Dir256()) : 0;
	e.W = half_width;
	e.Used = true;
	if (track != nullptr) {
		track->Rec = index;
	}
}


bool ShaderFX::Replaces_Dig_Anim(void)
{
	return TacticalMap != nullptr && GpuCfx_Recording();
}


bool ShaderFX::Draws_Underground_Trail(void)
{
	return Options.BurrowTrail && TacticalMap != nullptr && GpuCfx_Recording() && GpuTerrain_True_Colour_Frame() && Dev_Look(DEVLOOK_BURROW) > 0.004f;
}


namespace {
struct WakeVerdict {
	Coord At;
	bool Hide;
	int Seen;
};
std::unordered_map<AnimClass const *, WakeVerdict> _WakeVerdicts;
int _WakeVerdictFrame = -1;


// Decided once, the first GPU frame the sprite exists, and kept: a wake whose unit dies or leaves the
// water then fades out hidden instead of popping into view.
bool Wake_Verdict(AnimClass const & anim)
{
	Coord const at = anim.Get_Coord();
	auto found = _WakeVerdicts.find(&anim);
	if (found != _WakeVerdicts.end() && found->second.At == at) {
		found->second.Seen = Frame;
		return found->second.Hide;
	}
	bool hide = false;
	long long const reach = ShaderFxLook::Wake::ANIM_REACH + 88;
	for (int i = 0; i < Units.Count() && !hide; i++) {
		UnitClass const * u = Units[i];
		if (Wake_Kind(u) == 0) {
			continue;
		}
		Coord const p = Draw_Position(u);
		long long const dx = p.X - at.X;
		long long const dy = p.Y - at.Y;
		hide = dx * dx + dy * dy <= reach * reach;
	}
	_WakeVerdicts[&anim] = WakeVerdict{ at, hide, Frame };
	return hide;
}


// Every wake sprite is judged in the frame it appears, on screen or not, so one scrolled into view later is
// not judged against where its unit has gone since.
void Judge_Wake_Anims(void)
{
	if (Rule == nullptr || Rule->Wake == nullptr || _WakeVerdictFrame == Frame) {
		return;
	}
	_WakeVerdictFrame = Frame;
	for (auto it = _WakeVerdicts.begin(); it != _WakeVerdicts.end();) {
		if (Frame - it->second.Seen > 300) {
			it = _WakeVerdicts.erase(it);
		} else {
			++it;
		}
	}
	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass const * a = Anims[i];
		if (a != nullptr && a->IsActive && a->Class == Rule->Wake) {
			Wake_Verdict(*a);
		}
	}
}
}


void ShaderFX::Water_Splash(unsigned id, Coord const & at, float share)
{
	if (VfxWater_Active()) {
		Coord g = at;
		g.Z = Map.Get_Height_GL(at);
		if (Visible(g)) {
			uint64_t source_key = 0u;
			uint64_t const base_key = (2ULL << 56) | static_cast<uint64_t>(id);
			if (Claim_Vfx_Splash_Key(base_key, share, source_key)) {
				VfxDemo::WaterImpactDesc desc{};
				desc.SourceKey = source_key;
				desc.WX = static_cast<float>(g.X);
				desc.WY = static_cast<float>(g.Y);
				desc.WZ = static_cast<float>(g.Z);
				desc.VelZ = -340.0f;
				desc.HasVelocity = true;
				desc.Regime = VfxDemo::WATER_IMP_BLUFF;
				desc.Strength = 0.62f;
				desc.FootprintLep = 26.0f;
				desc.InitialAgeSec = (share > 0.15f) ? (share * 0.90f) : 0.0f;
				desc.AllowMerge = false;
				VfxDemo::Record_Water_Impact_Ex(desc);
			}
			Frame_Counters();
		}
		return;
	}
	if (GpuCfx_Recording() && Visible(at)) {
		static constexpr float SCALE = 0.4f;
		Frame_Counters();
		Press_Water(id, at, SCALE, share);
		Draw_Water_Splash(id, at, 0, SCALE, share, Clock());
	}
}


bool ShaderFX::Replaces_Wake_Anim(AnimClass const & anim)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording() || anim.Class == nullptr || Dev_Look(DEVLOOK_WATER) <= 0.0f) {
		return false;
	}
	bool const is_rule_wake = (Rule != nullptr && anim.Class == Rule->Wake);
	if (is_rule_wake && Wake_Verdict(anim)) {
		return true;
	}
	if (!is_rule_wake
		&& !SpriteReplace::Match_Any(anim.Class->Name(), anim.Class->Graphic_Name(), "WAKE1")
		&& !SpriteReplace::Match_Any(anim.Class->Name(), anim.Class->Graphic_Name(), "WAKE2")) {
		return false;
	}
	if (anim.Is_Invisible() || (!anim.IsBuildingAnim && anim.Class->DetailLevel > Options.DetailLevel)
		|| (anim.IsFogged && anim.Class->IsShouldFogRemove)) {
		return false;
	}
	Coord const at = Anim_Draw_Coord(anim);
	if (!Visible(at)) {
		return true;
	}
	Frame_Counters();
	float const alpha = std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	float const u = Anim_Progress_Now(anim, alpha);
	return Render_Water_Wake_Ring(anim, at, u, Clock());
}


bool ShaderFX::Replaces_Ion_Blast(void)
{
	return TacticalMap != nullptr && GpuCfx_Recording() && Dev_Look(DEVLOOK_COMBAT) > 0.0f && GpuCfx_Can_Record(2);
}


bool ShaderFX::Replaces_Firestorm_Anim(AnimClass const & anim)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording() || anim.Class == nullptr || Dev_Look(DEVLOOK_FIRE) <= 0.0f || !GpuCfx_Can_Record(2)) {
		return false;
	}
	bool const rule_curtain = (Rule != nullptr && (anim.Class == Rule->FirestormActiveAnim || anim.Class == Rule->FirestormIdleAnim || anim.Class == Rule->FirestormGroundAnim));
	if (rule_curtain) {
		return true;
	}
	return SpriteReplace::Match_Any(anim.Class->Name(), anim.Class->Graphic_Name(), "GAFSDF_A")
		|| SpriteReplace::Match_Any(anim.Class->Name(), anim.Class->Graphic_Name(), "FSIDLE")
		|| SpriteReplace::Match_Any(anim.Class->Name(), anim.Class->Graphic_Name(), "FSGRND");
}


bool ShaderFX::Replaced_Anim(AnimClass const & anim, int zadjust)
{
	// Only the draw path can commit a turret to the sprite fallback before its owner draws.
	if (anim.IsBuildingAnim && Building3D::Enabled()) Building3D::Note_Turret_Sprite(anim);
	if (TacticalMap == nullptr || anim.Class == nullptr) {
		return false;
	}
	// Gate TKGATE TKAN_XING and damaged TKAN_XINGD crossing beacons strictly on active UrbanDirector crossing warnings
	// at unified 1.15 Hz from WarnStartFrame using simulation time (fixes T-10 forever-looping beacons & epoch desync).
	auto is_tkan_xing = [](char const * s) {
		return s != nullptr && (_stricmp(s, "TKAN_XING") == 0 || _stricmp(s, "TKAN_XINGD") == 0);
	};
	if (is_tkan_xing(anim.Class->Name()) || is_tkan_xing(anim.Class->Graphic_Name())) {
		Coord const at = Anim_Draw_Coord(anim);
		uint32_t warn_start_frame = 0u;
		if (!Query_Active_Crossing_Near(at.As_Cell(), 3, warn_start_frame)) {
			return true;
		}
		if (!GpuCfx_Recording()) {
			return false;
		}
		if (!Visible(at) || !On_View(at, 160.0f)) {
			return true;
		}
		float lamp_a = 0.0f, lamp_b = 0.0f;
		RailFX::Crossing_Pulse_From_Warn_Frame(
			Rail_Sim_Seconds(), warn_start_frame, TICKS_PER_SECOND, true, lamp_a, lamp_b);
		float const flash = Flash_Scale();
		auto emit_beacon = [&](float ox_px, float strength) {
			if (strength <= 0.02f || !GpuCfx_Can_Record(1)) return;
			float sx = 0.0f, sy = 0.0f;
			Project(at, sx, sy);
			GpuCfxShape glow;
			glow.List = GPU_CFX_LIGHT;
			glow.Blend = GPU_CFX_SCREEN;
			glow.Kind = GPU_CFX_GLOW;
			glow.R = 1.00f;
			glow.G = 0.14f;
			glow.B = 0.08f;
			glow.A = std::min(1.0f, 0.85f * strength * flash);
			glow.P[1] = 1.25f;
			GpuCfx_Box(glow, sx + ox_px, sy - 6.0f, 13.0f, 13.0f, Depth(at, 36.0f));
		};
		emit_beacon(-5.5f, lamp_a);
		emit_beacon(5.5f, lamp_b);
		return true;
	}
	if (!GpuCfx_Recording()) {
		return false;
	}
	if (anim.Is_Invisible()
		|| (!anim.IsBuildingAnim && anim.Class->DetailLevel > Options.DetailLevel)
		|| (anim.IsFogged && anim.Class->IsShouldFogRemove)) {
		return false;
	}
	bool const is_splash_rule = (Rule != nullptr && Rule->SplashList.Is_In_List(anim.Class));
	bool const is_wake_rule = (Rule != nullptr && anim.Class == Rule->Wake);
	bool const is_fs_curtain = (Rule != nullptr && (anim.Class == Rule->FirestormActiveAnim || anim.Class == Rule->FirestormIdleAnim || anim.Class == Rule->FirestormGroundAnim));
	bool const is_fs_air = (Rule != nullptr && anim.Class == Rule->FirestormAirAnim);
	bool const is_ion_rule = anim.Is_Gpu_Ion() || (Rule != nullptr && (anim.Class == Rule->IonBlast || anim.Class == Rule->IonBeam));
	bool const is_emp_sparkle = (Rule != nullptr && anim.Class == Rule->EMPulseSparkles);
	bool const is_drop_mark = (Rule != nullptr && (anim.Class == Rule->DropPodPuff || Rule->DropPod.Is_In_List(anim.Class)));
	bool const is_atm_entry = (Rule != nullptr && anim.Class == Rule->AtmosphereEntry);
	bool const is_vein_attack = (Rule != nullptr && anim.Class == Rule->VeinAttack);

	SpriteReplace::AnimClassification const cls = SpriteReplace::Classify_Anim(
		anim.Class->Name(), anim.Class->Graphic_Name(),
		is_splash_rule, is_wake_rule, is_fs_curtain, is_fs_air,
		is_ion_rule, is_emp_sparkle, is_drop_mark, is_atm_entry, is_vein_attack);
	if (cls.Kind == SpriteReplace::ANIM_REP_NONE) {
		return false;
	}

	auto slider_value = [](SpriteReplace::DevSliderGroup grp) -> float {
		switch (grp) {
			case SpriteReplace::SLIDER_WATER: return Dev_Look(DEVLOOK_WATER);
			case SpriteReplace::SLIDER_TIBERIUM: return Dev_Look(DEVLOOK_TIBERIUM);
			case SpriteReplace::SLIDER_FIRE: return Dev_Look(DEVLOOK_FIRE);
			default: return Dev_Look(DEVLOOK_COMBAT);
		}
	};

	float const look = slider_value(SpriteReplace::Dev_Slider_For_Anim(cls.Kind));
	if (!SpriteReplace::Should_Replace(true, look, GpuCfx_Remaining_Quads(), 1)) {
		return false;
	}

	if (cls.Kind == SpriteReplace::ANIM_REP_ION_BLAST) {
		return Replaces_Ion_Blast();
	}
	if (cls.Kind == SpriteReplace::ANIM_REP_WAKE) {
		return Replaces_Wake_Anim(anim);
	}

	Coord const at = Anim_Draw_Coord(anim);
	if (cls.Kind == SpriteReplace::ANIM_REP_FIRESTORM_CURTAIN) {
		if (!Replaces_Firestorm_Anim(anim)) {
			return false;
		}
		if (cls.SubKind == 1 && Dev_Look(DEVLOOK_COMBAT) > 0.0f && Visible(at)) {
			Frame_Counters();
			float const alpha = std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
			Render_Firestorm_Hit_Anim(anim, at, Anim_Progress_Now(anim, alpha), Clock());
		}
		return true;
	}

	if (!Visible(at) && cls.Kind != SpriteReplace::ANIM_REP_EMP_PULSE) {
		return false;
	}
	Frame_Counters();
	float const now = Clock();
	float const alpha = std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	float const u = Anim_Progress_Now(anim, alpha);

	switch (cls.Kind) {
		case SpriteReplace::ANIM_REP_MUZZLE:
		case SpriteReplace::ANIM_REP_METAL:
		case SpriteReplace::ANIM_REP_METEOR_SHARD:
			return Render_Fragment_Or_Flash(anim, at, zadjust, cls, u, now);
		case SpriteReplace::ANIM_REP_SMOKE:
			return Render_Smoke_Anim(anim, at, zadjust, cls.SubKind, u, now);
		case SpriteReplace::ANIM_REP_WATER_SPLASH:
			return Render_Water_Splash_Anim(anim, at, zadjust, cls.SubKind, u, now);
		case SpriteReplace::ANIM_REP_FIRESTORM_AIR:
			return Render_Firestorm_Hit_Anim(anim, at, u, now);
		case SpriteReplace::ANIM_REP_EMP_PULSE:
			return Render_Emp_Pulse_Anim(anim, at, alpha);
		case SpriteReplace::ANIM_REP_EMP_SPARKLE:
			return Render_Emp_Sparkle_Anim(anim, at, zadjust, now);
		case SpriteReplace::ANIM_REP_POD_RING:
			return Render_Shock_Ring_Anim(anim, at, true, cls.SubKind, u, now);
		case SpriteReplace::ANIM_REP_DUST_RING:
			return Render_Shock_Ring_Anim(anim, at, false, cls.SubKind, u, now);
		case SpriteReplace::ANIM_REP_DROP_LANDING:
			return Render_Drop_Landing_Anim(anim, at, cls.SubKind, u, now);
		case SpriteReplace::ANIM_REP_PULSBALL_CHARGE:
			return Render_Pulsball_Charge_Anim(anim, at, u, now);
		case SpriteReplace::ANIM_REP_TWINKLE:
			return Render_Twinkle_Anim(anim, at, u, now);
		case SpriteReplace::ANIM_REP_TREESPORE:
			return Render_TreeSpore_Anim(anim, at, u, now);
		case SpriteReplace::ANIM_REP_VEIN_ATTACK:
			return Render_VeinAttack_Anim(anim, at, u, now);
		case SpriteReplace::ANIM_REP_EXPLOSION_FIREBALL:
			return Render_Explosion_Fireball_Anim(anim, at, zadjust, cls.SubKind, u, now);
		case SpriteReplace::ANIM_REP_EXPLOSION_SMOKE_PUFF:
			return Render_Explosion_Smoke_Puff_Anim(anim, at, zadjust, cls.SubKind, u, now);
		case SpriteReplace::ANIM_REP_EXPLOSION_SPARK:
			return Render_Explosion_Spark_Anim(anim, at, zadjust, cls.SubKind, u, now);
		case SpriteReplace::ANIM_REP_CHEM_SPLASH:
			return Render_Chem_Splash_Anim(anim, at, zadjust, u, now);
		default:
			return false;
	}
}


bool ShaderFX::Harvester_Scoop(UnitClass const & harvester, Coord const & scoop_coord, int zadjust, bool blue)
{
	float const look = std::max(Dev_Look(DEVLOOK_TIBERIUM), Dev_Look(DEVLOOK_COMBAT));
	if (TacticalMap == nullptr || !GpuCfx_Recording() || look <= 0.0f) {
		return false;
	}
	Frame_Counters();
	if (!Visible(scoop_coord) || _Puffs >= LG::MAX_PUFFS - 2 || _Tracers >= LG::MAX_TRACERS - 4 || !GpuCfx_Can_Record(8)) {
		return false;
	}
	int const species = blue ? 1 : 0;
	float const cr = ShaderFxLook::Tib::SPECIES_RGB[species][0];
	float const cg = ShaderFxLook::Tib::SPECIES_RGB[species][1];
	float const cb = ShaderFxLook::Tib::SPECIES_RGB[species][2];
	float const now = Clock();
	unsigned const id = static_cast<unsigned>(harvester.ID);
	float hx = 0.0f, hy = 0.0f;
	Project(harvester.Render_Coord(), hx, hy);
	float px = 0.0f, py = 0.0f;
	Project(scoop_coord, px, py);
	float fx = px - hx;
	float fy = py - hy;
	float const flen = std::sqrt(fx * fx + fy * fy);
	if (flen > 0.5f) {
		fx /= flen;
		fy /= flen;
	} else {
		fx = 0.0f;
		fy = 1.0f;
	}
	float const ix = px + fx * 3.0f;
	float const iy = py + fy * 3.0f;
	// Ground crystal intake depth: ahead of flat ground/crystals (-2.0) and strictly behind the Harvester's lifted hull (-3..-20).
	(void)zadjust;
	float const z = Ground_Depth(scoop_coord, 2.25f);
	float const scoop_ang = std::atan2(fy, fx);

	// 1. Crushed Tiberium crystal dust emerging at the scoop teeth on the ground.
	for (int k = 0; k < 2 && _Puffs < LG::MAX_PUFFS; k++) {
		float const h1 = ShaderFX::Hash(id, 13u + static_cast<unsigned>(k));
		float const phase = std::fmod(now * 1.8f + h1, 1.0f);
		GpuCfxShape p;
		p.List = GPU_CFX_WORLD;
		p.Blend = GPU_CFX_ALPHA;
		p.Kind = GPU_CFX_PUFF;
		p.Seed = h1;
		p.Age = phase;
		p.Time = now;
		p.R = 0.18f + 0.55f * cr;
		p.G = 0.22f + 0.62f * cg;
		p.B = 0.18f + 0.52f * cb;
		p.A = 0.36f * std::sin(phase * 3.14159f);
		p.P[0] = 5.0f + 3.8f * phase;
		p.P[2] = 0.65f;
		p.Upright = false;
		GpuCfx_Box(p, ix + (h1 - 0.5f) * 7.0f, iy + 1.0f - 2.5f * phase, p.P[0], p.P[0] * 0.65f, z);
		_Puffs++;
	}

	// 2. Luminous crystal intake glow hugging the ground crystals at the scoop teeth.
	GpuCfxShape glow;
	glow.List = GPU_CFX_LIGHT;
	glow.Blend = GPU_CFX_SCREEN;
	glow.Kind = GPU_CFX_GLOW;
	glow.Time = now;
	glow.R = cr + (1.0f - cr) * 0.25f;
	glow.G = cg + (1.0f - cg) * 0.25f;
	glow.B = cb + (1.0f - cb) * 0.25f;
	glow.A = 0.46f * (0.78f + 0.22f * std::sin(now * 14.0f + ShaderFX::Hash(id, 5u) * 6.283f));
	glow.P[1] = 1.8f;
	GpuCfx_Box(glow, ix + 0.5f, iy + 0.5f, 8.5f, 5.5f, z);

	// 3. Flying crushed crystal sparks and diffraction glints radiating forward/outward from the intake.
	for (int s = 0; s < 4 && _Tracers < LG::MAX_TRACERS; s++) {
		float const cycle = now * 3.2f + ShaderFX::Hash(id, 30u + static_cast<unsigned>(s)) * 7.0f;
		unsigned const slot = static_cast<unsigned>(std::floor(cycle));
		float const u = cycle - static_cast<float>(slot);
		float const ang = scoop_ang + (ShaderFX::Hash(id ^ slot, 40u + static_cast<unsigned>(s)) - 0.5f) * 1.9f;
		float const reach = 9.0f + 8.0f * ShaderFX::Hash(id ^ slot, 55u + static_cast<unsigned>(s));
		float const d0 = reach * u * 0.7f;
		float const d1 = d0 + 4.5f * (1.0f - 0.4f * u);
		GpuCfxShape tr;
		tr.List = GPU_CFX_LIGHT;
		tr.Blend = GPU_CFX_SCREEN;
		tr.Kind = GPU_CFX_TRACER;
		tr.Time = now;
		tr.R = cr + (1.0f - cr) * 0.50f;
		tr.G = cg + (1.0f - cg) * 0.50f;
		tr.B = cb + (1.0f - cb) * 0.50f;
		tr.A = 0.85f * (1.0f - u);
		tr.P[1] = 0.85f;
		GpuCfx_Line(tr,
			ix + std::cos(ang) * d0, iy + std::sin(ang) * d0 * 0.70f,
			ix + std::cos(ang) * d1, iy + std::sin(ang) * d1 * 0.70f,
			2.2f, 0.7f, z, z);
		_Tracers++;
	}
	GpuCfxShape glint;
	glint.List = GPU_CFX_LIGHT;
	glint.Blend = GPU_CFX_SCREEN;
	glint.Kind = GPU_CFX_GLINT;
	glint.Seed = ShaderFX::Hash(id, 77u);
	glint.Age = 0.8f;
	glint.Time = now;
	glint.R = cr + (1.0f - cr) * 0.4f;
	glint.G = cg + (1.0f - cg) * 0.4f;
	glint.B = cb + (1.0f - cb) * 0.4f;
	glint.A = 0.65f;
	glint.P[0] = 6.0f;
	glint.P[1] = ShaderFX::Hash(id, 88u) * 3.14159f;
	GpuCfx_Box(glint, ix + 0.5f, iy + 0.5f, 5.5f, 5.5f, z);
	return true;
}


void ShaderFX::Drop_Pod_Track(FootClass const & pod)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording() || !Is_Descending_Drop_Pod(&pod)) {
		return;
	}
	float const sim_sec = static_cast<float>(Frame) / static_cast<float>(TICKS_PER_SECOND);
	Record_Pod_Sample(pod, sim_sec);
}


void ShaderFX::Drop_Pod_Land(Coord const & coord, bool heavy)
{
	if (TacticalMap == nullptr) {
		return;
	}
	PodLanding & e = _PodLandings[_PodLandingHead];
	_PodLandingHead = (_PodLandingHead + 1) % POD_LANDINGS_MAX;
	e.At = coord;
	e.Frame = Frame;
	e.Seed = static_cast<unsigned>(coord.X) * 2654435761u ^ static_cast<unsigned>(coord.Y) * 40503u ^ static_cast<unsigned>(Frame);
	e.Heavy = heavy;
	e.Used = true;

	if (VfxDemo::WaterSim && Visible(coord)) {
		int gz = coord.Z;
		if (Water_Surface_At(coord, &gz)) {
			VfxDemo::WaterImpactDesc desc{};
			desc.SourceKey = 0u;
			desc.WX = static_cast<float>(coord.X);
			desc.WY = static_cast<float>(coord.Y);
			desc.WZ = static_cast<float>(gz);
			desc.VelZ = -900.0f;
			desc.HasVelocity = true;
			desc.Regime = VfxDemo::WATER_IMP_HEAVY;
			desc.Strength = heavy ? 1.55f : 1.15f;
			desc.FootprintLep = heavy ? 68.0f : 48.0f;
			desc.AllowMerge = true;
			VfxDemo::Record_Water_Impact_Ex(desc);
		}
	}
}


void ShaderFX::Leap_Front(Coord const & at, float size, float strength)
{
	if (TacticalMap == nullptr || strength <= 0.0f) {
		return;
	}
	LeapFront & e = _LeapFronts[_LeapFrontHead];
	_LeapFrontHead = (_LeapFrontHead + 1) % LEAP_FRONTS_MAX;
	e.Front = Fireball();
	e.Front.At = at;
	e.Front.Frame = Frame;
	e.Front.K = size;
	e.Front.Seed = static_cast<unsigned>(at.X) * 2654435761u ^ static_cast<unsigned>(at.Y) * 40503u ^ static_cast<unsigned>(Frame);
	e.Strength = strength;
	e.Used = true;
}


void ShaderFX::Crate_Appear(Coord const & coord, Cell const & cell)
{
	Push_Crate_Event(0, coord, cell, CrateMath::APPEAR_SECONDS, 0.42f, 0.92f, 1.00f, 1.0f);
}


void ShaderFX::Crate_Disappear(Coord const & coord, Cell const & cell)
{
	Push_Crate_Event(1, coord, cell, CrateMath::DISAPPEAR_SECONDS, 1.00f, 0.72f, 0.24f, 1.0f);
}


void ShaderFX::Crate_Capture(Coord const & coord, int crate_type, bool is_silver)
{
	float r = 1.0f;
	float g = 0.85f;
	float b = 0.30f;
	float power = 1.0f;
	CrateMath::Capture_Theme(crate_type, is_silver, r, g, b, power);
	Push_Crate_Event(2, coord, coord.As_Cell(), CrateMath::CAPTURE_SECONDS, r, g, b, power);
}


void ShaderFX::Crate_Clear(void)
{
	for (int i = 0; i < CRATE_EVENTS_MAX; i++) {
		_CrateEvents[i].Used = false;
	}
	_CrateEventHead = 0;
}


bool ShaderFX::Replaces_Orca_Fans(AircraftClass const & aircraft)
{
	return TacticalMap != nullptr && GpuCfx_Recording() && Is_Orca_Fan(aircraft);
}


bool ShaderFX::Hover_Cushion(float vx, float vy, bool water, bool moving, int dir8, unsigned seed, float strength, float radius_scale, UnitClass const * unit)
{
	namespace LC = ShaderFxLook::Cushion;
	if (TacticalMap == nullptr || !GpuCfx_Recording()) {
		return false;
	}
	if (strength <= 0.0f) {
		return true;		// Settled: nothing, as before.
	}
	if (!VehicleDustMath::In_View_Margin(
		vx, vy,
		static_cast<float>(TacticalRect.Width),
		static_cast<float>(TacticalRect.Height),
		140.0f)) {
		return true;
	}
	Frame_Counters();
	UnitClass const * craft = unit;
	if (craft == nullptr) {
		for (int i = 0; i < Units.Count(); i++) {
			UnitClass const * u = Units[i];
			if (u != nullptr && static_cast<unsigned>(reinterpret_cast<uintptr_t>(u)) >> 4 == seed) {
				craft = u;
				break;
			}
		}
	}
	if (craft == nullptr) {
		return false;
	}
	Coord centre = Draw_Position(craft);
	centre.Z = Map.Get_Height_GL(centre);
	int const h0 = centre.Z;

	/*
	 * Directions are in the unsquashed ground frame (screen x, screen y doubled): a world vector
	 * (x, y) is (x - y, x + y) there. The hull follows the body facing; the air and the trail follow
	 * the smoothed direction of travel (the facing while the craft is not underway), so a turn swings
	 * the plume and a stop lets it settle: the speed share eases down over FALL_S.
	 */
	(void)dir8;
	auto const ground_dir = [](float wx, float wy, float & gx, float & gy) {
		float const sx = wx - wy;
		float const sy = wx + wy;
		float const len = std::sqrt(sx * sx + sy * sy);
		gx = len > 1.0e-4f ? sx / len : 0.0f;
		gy = len > 1.0e-4f ? sy / len : 1.0f;
	};
	float speed = 0.0f;
	float travel_x = 0.0f;
	float travel_y = 0.0f;
	auto found = _UnitTracks.find(craft->ID);
	if (found != _UnitTracks.end()) {
		Coord dd = found->second.Curr - found->second.Prev;
		dd.Z = 0;
		float const per = 1.0f / static_cast<float>(std::max(found->second.Gap, 1));
		speed = static_cast<float>(dd.Length()) * per;
		travel_x = static_cast<float>(dd.X) * per;
		travel_y = static_cast<float>(dd.Y) * per;
	}
	float const face = static_cast<float>(static_cast<int>(craft->PrimaryFacing.Current().As_Dir256())) * (6.2831853f / 256.0f);
	float fx = 0.0f;
	float fy = 1.0f;
	ground_dir(std::sin(face), -std::cos(face), fx, fy);
	bool const underway = moving && speed > 0.5f;
	float const k_target = underway ? std::clamp(std::max(speed / LC::SPEED_FULL, LC::MOVE_FLOOR), 0.0f, 1.0f) : 0.0f;
	float tx = fx;
	float ty = fy;
	if (underway && speed > 1.5f) {
		ground_dir(travel_x, travel_y, tx, ty);
	}
	struct HoverState
	{
		float K = 0.0f;
		float Hx = 0.0f;
		float Hy = 1.0f;
		double Seen = 0.0;
		int SampleFrame = -1;
		Cell SampleCell = CELL_NONE;
		int WaterBits = 0;
		int LevelBits = 0;
		int LandMode = 0;
		float LandBase = 1.0f;
	};
	static std::unordered_map<int, HoverState> _HoverStates;
	static double _HoverPrune = 0.0;
	double const now = RenderInterp::Game_Seconds();
	if (now - _HoverPrune > 2.0 || now < _HoverPrune) {
		_HoverPrune = now;
		for (auto it = _HoverStates.begin(); it != _HoverStates.end(); ) {
			it = (now - it->second.Seen > LC::STATE_KEEP_S || now < it->second.Seen) ? _HoverStates.erase(it) : std::next(it);
		}
	}
	bool const hull = craft->Class != nullptr && (craft->Class->Speed == SPEED_AMPHIBIOUS || craft->Class->Speed == SPEED_FLOAT);
	auto state = _HoverStates.find(craft->ID);
	if (state == _HoverStates.end()) {
		HoverState init{};
		init.K = hull ? 0.0f : k_target;
		init.Hx = tx;
		init.Hy = ty;
		init.Seen = now;
		state = _HoverStates.emplace(craft->ID, init).first;
	} else {
		HoverState & hs = state->second;
		float const dt = static_cast<float>(std::clamp(now - hs.Seen, 0.0, 0.25));
		hs.K += (k_target - hs.K) * (1.0f - std::exp(-dt / (k_target > hs.K ? LC::RISE_S : LC::FALL_S)));
		float const turn = 1.0f - std::exp(-dt / LC::TURN_S);
		hs.Hx += (tx - hs.Hx) * turn;
		hs.Hy += (ty - hs.Hy) * turn;
		float const hl = std::sqrt(hs.Hx * hs.Hx + hs.Hy * hs.Hy);
		if (hl > 1.0e-3f) {
			hs.Hx /= hl;
			hs.Hy /= hl;
		} else {
			hs.Hx = tx;
			hs.Hy = ty;
		}
		hs.Seen = now;
	}
	float const k_move = state->second.K;
	float const ax = -state->second.Hx;
	float const ay = -state->second.Hy;
	float const cx = vx;
	float const cy = vy;

	auto const watery = [](CellClass const & cc) {
		return cc.Land_Type() == LAND_WATER || cc.Is_Tile_With_Water();
	};
	auto const hull_water_at = [&](Coord const & pt) {
		Cell const pc = pt.As_Cell();
		if (!Map.In_Radar(pc)) {
			return false;
		}
		float const fine = GpuTerrain_Water_Depth_At(pt.X, pt.Y);
		if (fine >= 0.0f) {
			return fine > 0.04f || Map[pc].Land_Type() == LAND_WATER;
		}
		return watery(Map[pc]);
	};

	Cell const centre_cell = centre.As_Cell();
	HoverState & hs_cache = state->second;
	if (hs_cache.SampleFrame != Frame || hs_cache.SampleCell != centre_cell) {
		int wbits = 0;
		int lbits = 0;
		bool const c_water = hull ? hull_water_at(centre) : (water || (Map.In_Radar(centre_cell) && watery(Map[centre_cell])));
		if (c_water) {
			wbits |= 256;
		}
		for (int k = 0; k < 8; k++) {
			float const a = static_cast<float>(k) * 0.78539816f;
			float const c = std::cos(a);
			float const s = std::sin(a);
			Coord p = centre;
			p.X += static_cast<int>((c + s) * LC::SAMPLE_LEPTONS * 0.70710678f);
			p.Y += static_cast<int>((s - c) * LC::SAMPLE_LEPTONS * 0.70710678f);
			Cell const pc = p.As_Cell();
			if (!Map.In_Radar(pc)) {
				continue;
			}
			if (hull ? hull_water_at(p) : watery(Map[pc])) {
				wbits |= (1 << k);
			}
			if (std::abs(Map.Get_Height_GL(p) - h0) <= static_cast<int>(LC::LEVEL_TOLERANCE)) {
				lbits |= (1 << k);
			}
		}
		float land_base = LC::DUSTY;
		int land_mode = 0;
		bool const snow_theatre = (Scen != nullptr && Scen->Theater == THEATER_SNOW);
		if (Map.In_Radar(centre_cell)) {
			switch (Map[centre_cell].Land_Type()) {
				case LAND_ROAD:
				case LAND_RAILROAD:
					land_base = LC::PAVEMENT;
					land_mode = 2;
					break;
				case LAND_ROCK:
					land_base = LC::ROCK;
					break;
				case LAND_ICE:
					land_base = LC::ICE;
					land_mode = 1;
					break;
				default:
					break;
			}
		}
		if (snow_theatre && land_mode == 0) {
			land_base = LC::SNOW;
			land_mode = 1;
		}
		hs_cache.SampleFrame = Frame;
		hs_cache.SampleCell = centre_cell;
		hs_cache.WaterBits = wbits;
		hs_cache.LevelBits = lbits;
		hs_cache.LandMode = land_mode;
		hs_cache.LandBase = land_base;
	}

	int const water_bits = hs_cache.WaterBits;
	int const level_bits = hs_cache.LevelBits;
	bool const centre_water = (water_bits & 256) != 0;
	int const mode = hs_cache.LandMode;
	float land = hs_cache.LandBase;
	float base_rgb[3] = { LC::LAND_R, LC::LAND_G, LC::LAND_B };
	if (mode == 1) {
		base_rgb[0] = LC::SNOW_R;
		base_rgb[1] = LC::SNOW_G;
		base_rgb[2] = LC::SNOW_B;
	} else if (!hull && Map.In_Radar(centre_cell)) {
		VehicleDustMath::SurfaceStyle const surf = Dust_Surface(centre);
		if (surf.Emits && !surf.IsSnow) {
			base_rgb[0] = surf.R;
			base_rgb[1] = surf.G;
			base_rgb[2] = surf.B;
		}
	}

	float wet = 0.0f, rain = 0.0f, snowfall = 0.0f, film = 0.0f;
	IonStormClass::Render_Surface_State(wet, rain, snowfall, film);
	land *= std::max(0.0f, 1.0f - wet * LC::WET_CUT);
	if (hull) {
		// Amphibious/floating hulls have no hover fans and must never blow land dust onto dry shores.
		land = 0.0f;
	}

	float tint[3];
	float night_shade[3];
	IonStormClass::Render_Night_Tint(tint);
	NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, night_shade);
	GpuSunState sun;
	bool const sun_on = GpuSprite_Get_Sun(sun);
	float const sun_rgb[3] = {
		sun_on ? sun.Rgb[0] : 1.0f,
		sun_on ? sun.Rgb[1] : 1.0f,
		sun_on ? sun.Rgb[2] : 1.0f
	};
	float const cell_shade = Map.In_Radar(centre_cell)
		? static_cast<float>(GpuTerrain_Cell_Shade(Map[centre_cell])) / 127.0f
		: 1.0f;
	VehicleDustMath::ShadedDust const lit = VehicleDustMath::Shade_Lit_Dust(base_rgb, night_shade, sun_on, sun_rgb, cell_shade);
	float const water_shade = VehicleDustMath::Water_Night_Shade(NightShade::Luma(night_shade), cell_shade);
	float const hover_mass = hull ? 1.0f : VehicleDustMath::Hover_Mass_Scale(_MassGrid.Query_Hover_Density(cx, cy));
	land *= lit.AlphaMul * hover_mass;
	float const r = lit.R;
	float const g = lit.G;
	float const b = lit.B;

	float const lift = std::clamp(strength, 0.0f, 1.0f);
	// The craft's own bounce (HeightAGL around HoverHeight) breathes the patch by a few percent.
	float breath = 1.0f;
	if (Rule->HoverHeight > 0 && !hull) {
		float const rel = (static_cast<float>(craft->HeightAGL) - static_cast<float>(Rule->HoverHeight)) / static_cast<float>(Rule->HoverHeight);
		breath = 1.0f + LC::BREATH * std::clamp(rel, -1.0f, 1.0f);
	}
	float const rad = radius_scale * LC::RADIUS_PX * breath * (LC::RADIUS_LOW + (1.0f - LC::RADIUS_LOW) * std::sqrt(lift));
	float aft_turn = std::atan2(ay, ax) / 6.2831853f;
	aft_turn -= std::floor(aft_turn);

	float hull_turn = std::atan2(fy, fx) / 6.2831853f;
	hull_turn -= std::floor(hull_turn);
	int const hull_q = static_cast<int>(hull_turn * 128.0f + 0.5f) & 127;

	// The extra 0.5 on the packed integers keeps interpolation across the quad from crossing one.
	GpuCfxShape s;
	s.List = GPU_CFX_GROUND;		// Under every sprite: it can never cover the craft or another unit.
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_CUSHION;
	s.Seed = ShaderFX::Hash(static_cast<unsigned>(craft->ID), 17u);
	s.Age = std::clamp(1.0f - water_shade, 0.0f, 0.75f);
	s.Time = Clock();
	s.R = r;
	s.G = g;
	s.B = b;
	float const water_alpha_shade = std::clamp(0.55f + 0.45f * water_shade, 0.55f, 1.0f);
	s.A = (centre_water ? LC::A_WATER * water_alpha_shade : LC::A_LAND) * lift * breath * (0.85f + 0.3f * k_move);
	s.P[0] = k_move;
	s.P[1] = std::min(land, 1.0f);
	s.P[2] = static_cast<float>(water_bits) + 0.5f;
	s.P[3] = static_cast<float>(level_bits + hull_q * 256) + 0.5f;
	s.P[4] = static_cast<float>(mode) * 10.0f + std::min(aft_turn, 0.999f);
	// Depth of the surface under the hull (not the craft's height): terrain, cliffs and buildings
	// in front hide it; level_bits keep it off ground at another height.
	float const depth = Ground_Depth(centre, LC::DEPTH_MARGIN);
	GpuCfx_Box(s, cx, cy, rad, rad * 0.5f, depth);

	// Ground-frame unit vector aft, as screen and world directions.
	float const ss = std::sqrt(ax * ax + 0.25f * ay * ay);
	float const ux = ax / ss;
	float const uy = 0.5f * ay / ss;
	float const ws = std::sqrt(ay * ay + 0.25f * ax * ax);
	float const wdx = (ax + ay) * 0.70710678f;
	float const wdy = (ay - ax) * 0.70710678f;

	if (centre_water && !craft->IsOnBridge && !Map[centre.As_Cell()].Is_Overlay_Low_Bridge() && Visible(centre)) {
		uint32_t const key = static_cast<uint32_t>(craft->ID) + 1u;
		float const wx = static_cast<float>(centre.X) / CELL_LEPTON_W;
		float const wy = static_cast<float>(centre.Y) / CELL_LEPTON_H;
		if (hull) {
			WaterDisp::Hull(key, wx, wy, -wdx, -wdy, k_move, 0.42f, 0.29f);
		} else {
			WaterDisp::Press(key, wx, wy, 0.46f, 0.8f * lift);
			WaterDisp::Hull(key, wx, wy, -wdx, -wdy, 0.7f * k_move, 0.44f, 0.36f);
		}
	}

	// The plume behind the stern: four ground samples along it say water or land and cut it where
	// the ground rises or falls away.
	if (k_move >= LC::TRAIL_MIN_K) {
		float const stern = LC::HULL_HALF_LEN * rad;
		float const length_scale = hull ? (0.18f + 0.82f * lift) : 1.0f;
		float const length = (LC::TRAIL_MIN_PX + LC::TRAIL_LEN_PX * k_move) * length_scale;
		int trail_water = 0;
		int trail_level = 0;
		for (int i = 0; i < 4; i++) {
			float const g_px = stern + (static_cast<float>(i) + 0.5f) * 0.25f * length;
			Coord p = centre;
			p.X += static_cast<int>(wdx * g_px * LC::LEPTONS_PER_PX);
			p.Y += static_cast<int>(wdy * g_px * LC::LEPTONS_PER_PX);
			if (!Map.In_Radar(p.As_Cell())) {
				continue;
			}
			if (hull ? hull_water_at(p) : watery(Map[p.As_Cell()])) {
				trail_water |= (1 << i);
			}
			if (std::abs(Map.Get_Height_GL(p) - h0) <= static_cast<int>(LC::LEVEL_TOLERANCE)) {
				trail_level |= (1 << i);
			}
		}
		if (!hull || trail_water != 0) {
			float const land_k = std::min(land, 1.0f) * (mode == 2 ? 0.18f : 1.0f);
			GpuCfxShape t = s;
			t.Kind = GPU_CFX_HOVER_TRAIL;
			// Water strength overall; the land segments' own share in P[4], so a shore trail keeps the ground's factors.
			t.A = LC::TRAIL_A_WATER * water_alpha_shade * lift * k_move;
			t.P[0] = length * ss;
			t.P[1] = ws;
			t.P[2] = static_cast<float>(trail_water) + 0.5f;
			t.P[3] = static_cast<float>(trail_level + mode * 16) + 0.5f;
			t.P[4] = hull ? 0.0f : (LC::TRAIL_A_LAND * land_k / (LC::TRAIL_A_WATER * water_alpha_shade));
			// The shader measures along from the stern, so the quad's origin is the stern.
			float const s0 = stern * ss;
			float const across = std::max(1.8f * LC::TRAIL_HALF_W1 * ws, LC::TRAIL_HALF_W0 * ws + 0.34f * t.P[0] + 12.0f);
			GpuCfx_Oriented(t, cx + ux * s0, cy + uy * s0, ux, uy, -3.0f, t.P[0], across, depth, depth);
		}
	}

	// Heat haze behind the fans: where the engines blow aft, a little more as it moves. Hover craft take at
	// most half the frame's shimmer budget so fires and explosions keep theirs.
	if (!hull && _Shimmers < ShaderFxLook::Heat::MAX_SHIMMERS / 2) {
		float const haze_k = (mode == 2 ? LC::PAVEMENT_HAZE_K : 1.0f) * lift;
		Coord fans = centre;
		fans.X += static_cast<int>(wdx * LC::HAZE_BACK_LEPTONS);
		fans.Y += static_cast<int>(wdy * LC::HAZE_BACK_LEPTONS);
		Shimmer(fans, LC::HAZE_LIFT_PX, LC::HAZE_RX, LC::HAZE_RY, LC::HAZE_PX * haze_k * (0.45f + 0.55f * k_move), static_cast<unsigned>(craft->ID) + 211u, 0.0f);
		if (k_move > 0.3f) {
			Coord wake = centre;
			wake.X += static_cast<int>(wdx * LC::HAZE2_BACK_LEPTONS);
			wake.Y += static_cast<int>(wdy * LC::HAZE2_BACK_LEPTONS);
			Shimmer(wake, LC::HAZE_LIFT_PX * 0.7f, LC::HAZE_RX * 1.3f, LC::HAZE_RY, LC::HAZE_PX * haze_k * (k_move - 0.3f), static_cast<unsigned>(craft->ID) + 311u);
		}
	}
	return true;
}


bool ShaderFX::Tracks_Bullet_Trailer(BulletClass const & bullet)
{
	return SpriteReplace::Marks_Trailer_Anim(Bullet_Visual_Kind(&bullet));
}


bool ShaderFX::Draws_Bullet(BulletClass const * bullet)
{
	if (!GpuCfx_Recording() || Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return false;
	}
	Track_Bullets();
	return SpriteReplace::Projectile_Style(Bullet_Visual_Kind(bullet)).HalfLength > 0.0f
		|| Is_Plasma(bullet) || Is_Emp_Ball(bullet) || Is_Crystal_Shard(bullet) || Bullet_Trail_Kind(bullet) != BTRAIL_NONE;
}


bool ShaderFX::Replaces_Bullet_Sprite(BulletClass const & bullet)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording() || Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return false;
	}
	Track_Bullets();
	auto const kind = Bullet_Visual_Kind(&bullet);
	int const min_quads = (kind == SpriteReplace::BULLET_VIS_DISCUS) ? 10 : 5;
	if (!GpuCfx_Can_Record(min_quads)) {
		return false;
	}
	auto const style = SpriteReplace::Projectile_Style(kind);
	if (style.HalfLength > 0.0f) {
		return Render_Projectile(bullet, kind, style);
	}
	if (Bullet_Trail_Kind(&bullet) != BTRAIL_NONE) {
		auto found = _BulletTrails.find(bullet.ID);
		return found != _BulletTrails.end() && found->second.Object == &bullet;
	}
	if (Is_Plasma(&bullet) || Is_Emp_Ball(&bullet) || Is_Crystal_Shard(&bullet)) {
		auto found = _Bullets.find(bullet.ID);
		if (found == _Bullets.end() || found->second.Object != &bullet) {
			return false;
		}
		int active_beams = 0;
		for (int i = 0; i < Bullets.Count(); i++) {
			BulletClass const * b = Bullets[i];
			if (b == &bullet) {
				return active_beams < LB::MAX_BEAMS - 1;
			}
			if (b != nullptr && b->IsActive && !b->IsInLimbo && (Is_Plasma(b) || Is_Emp_Ball(b) || Is_Crystal_Shard(b))) {
				active_beams++;
			}
		}
	}
	return false;
}


ShaderFX::HitInfo ShaderFX::Hit_Prepare(ObjectClass const & object, Coord const & blast)
{
	_HitObject = object.ID;
	_HitBlast = blast;
	HitInfo h;
	if (TacticalMap == nullptr || !GpuCfx_Recording() || !object.Is_Techno()) {
		return h;
	}
	RTTIType const rtti = object.RTTI;
	if (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY && rtti != RTTI_AIRCRAFT && rtti != RTTI_BUILDING) {
		return h;
	}
	// What the player is shown, before the damage: a hidden (cloaked, stealthed) object reacts to nothing.
	if (MainWindow && !Debug_Map && const_cast<TechnoClass &>(static_cast<TechnoClass const &>(object)).Visual_Character() == VISUAL_HIDDEN) {
		return h;
	}
	h.Center = object.Center_Coord();
	if (!Visible(h.Center)) {
		return h;
	}
	h.Valid = true;
	h.Rtti = static_cast<int>(rtti);
	h.Id = static_cast<unsigned>(object.ID);
	h.Blast = blast;
	switch (rtti) {
		case RTTI_BUILDING: {
			BuildingClass const & b = static_cast<BuildingClass const &>(object);
			int const w = (b.Class != nullptr) ? std::max(1, b.Class->Width()) : 1;
			int const d = (b.Class != nullptr) ? std::max(1, b.Class->Height()) : 1;
			h.Radius = static_cast<float>(std::min(w, d) * CELL_LEPTON) * 0.42f;
			h.Cells = w * d;
			break;
		}
		case RTTI_INFANTRY: {
			InfantryClass const & i = static_cast<InfantryClass const &>(object);
			h.Radius = 32.0f;
			h.Cyborg = (i.Class != nullptr && i.Class->IsCyborg);
			break;
		}
		default:
			h.Radius = 80.0f;
			break;
	}
	return h;
}


void ShaderFX::Object_Hit(HitInfo const & hit, int damage, WarheadTypeClass const * warhead, bool destroyed)
{
	if (!hit.Valid || damage <= 0 || TacticalMap == nullptr) {
		return;
	}
	bool const infantry = (hit.Rtti == static_cast<int>(RTTI_INFANTRY));
	if (infantry && !destroyed) {
		return;		// Infantry: kills only.
	}
	if (infantry && warhead != nullptr && (warhead->IsFire || warhead->IsEMEffect)) {
		return;		// Burned (the fire death shows its own art) or a pulse: no blood.
	}
	if (destroyed && (hit.Rtti == static_cast<int>(RTTI_UNIT) || hit.Rtti == static_cast<int>(RTTI_BUILDING))) {
		Fire_Kill(hit);
	}
	HitEvent & e = _Hits[_HitHead];
	_HitHead = (_HitHead + 1) % LI::EVENTS;
	e.Frame = Frame;
	e.Seed = hit.Id * 2246822519u ^ static_cast<unsigned>(Frame) * 3266489917u;
	e.Tier = static_cast<uint8_t>(Damage_Tier(damage));
	e.Ground = Map.Get_Height_GL(hit.Center);
	if (infantry) {
		e.Kind = hit.Cyborg ? HIT_CYBORG : HIT_BLOOD;
		e.At = hit.Center;
		float const water = GpuTerrain_Water_Share_At(e.At.X, e.At.Y);
		e.Wet = (water >= 0.0f) ? (water > 0.5f) : (Map[e.At.As_Cell()].Land_Type() == LAND_WATER);
	} else {
		// The point on the object facing the blast, inside its size, a little up its side.
		float dx = static_cast<float>(hit.Blast.X - hit.Center.X);
		float dy = static_cast<float>(hit.Blast.Y - hit.Center.Y);
		float const d = std::sqrt(dx * dx + dy * dy);
		float const reach = std::min(d, hit.Radius * 0.8f);
		if (d > 1.0f) {
			dx = dx / d * reach;
			dy = dy / d * reach;
		}
		e.Kind = HIT_METAL;
		e.At = hit.Center;
		e.At.X += static_cast<int>(dx);
		e.At.Y += static_cast<int>(dy);
		int const lift = (hit.Rtti == static_cast<int>(RTTI_BUILDING)) ? 64 : 24;
		e.At.Z = std::max(hit.Center.Z, std::min(hit.Blast.Z, hit.Center.Z + lift * 2)) + lift / 2;
	}
	e.Used = true;
}


bool ShaderFX::Replaces_Muzzle_Anim(AnimClass const & anim)
{
	return(anim.Is_Gpu_Muzzle() && TacticalMap != nullptr && GpuCfx_Recording() && Dev_Look(DEVLOOK_COMBAT) > 0.0f && GpuCfx_Can_Record(2));
}


bool ShaderFX::Replaces_Trailer_Anim(AnimClass const & anim)
{
	return(anim.Is_Gpu_Trailer() && TacticalMap != nullptr && GpuCfx_Recording() && Dev_Look(DEVLOOK_COMBAT) > 0.0f);
}


ShaderFX::MuzzleFlash ShaderFX::Muzzle_Flash(TechnoClass const & firer, WeaponTypeClass const & weapon)
{
	uint8_t const cls = (TacticalMap != nullptr && GpuCfx_Recording()) ? Classify(firer, weapon) : SHOT_NONE;
	return(cls == SHOT_NONE ? MuzzleFlash::NONE : (cls == SHOT_RIFLE || cls == SHOT_MG) ? MuzzleFlash::RIFLE : MuzzleFlash::BIG);
}


bool ShaderFX::Weapon_Fired(TechnoClass const & firer, WeaponTypeClass const & weapon, Coord const & muzzle, Coord const & target, bool * flash_drawn)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording()) {
		return false;
	}
	if (firer.RTTI == RTTI_UNIT && static_cast<UnitClass const &>(firer).Class->IsJellyfish) {
		// A Floater discharges instead of firing a muzzle tracer; what is hidden or unseen leaves nothing.
		if ((!MainWindow || Debug_Map || const_cast<TechnoClass &>(firer).Visual_Character() != VISUAL_HIDDEN) && Visible(muzzle)) {
			FloaterDischarge & d = _Discharges[_DischargeHead];
			_DischargeHead = (_DischargeHead + 1) % LF::EVENTS;
			d.Muzzle = muzzle;
			d.Target = target;
			d.Unit = firer.ID;
			d.Frame = Frame;
			d.Seed = static_cast<unsigned>(firer.ID) * 2654435761u ^ static_cast<unsigned>(Frame) * 40503u;
			d.Used = true;
		}
		return true;
	}
	if (firer.RTTI == RTTI_INFANTRY && static_cast<InfantryClass const &>(firer).Class->IsDoggie) {
		// A Fiend's shards get a crystalline streak instead of a rifle tracer; what is hidden or unseen leaves nothing.
		if ((!MainWindow || Debug_Map || const_cast<TechnoClass &>(firer).Visual_Character() != VISUAL_HIDDEN) && Visible(muzzle)) {
			FiendShard & d = _Shards[_ShardHead];
			_ShardHead = (_ShardHead + 1) % LZ::EVENTS;
			int const shape = InfantryClass::HumanShape[DirType(firer.PrimaryFacing.Current()).As_Dir32()] & 7;
			d.Muzzle = muzzle;
			d.Target = target;
			d.SpineX = LZ::SPINE_PX[shape][0];
			d.SpineY = LZ::SPINE_PX[shape][1];
			d.Unit = firer.ID;
			d.Frame = Frame;
			d.Seed = static_cast<unsigned>(firer.ID) * 2654435761u ^ static_cast<unsigned>(Frame) * 40503u;
			d.Used = true;
		}
		return true;
	}
	uint8_t const cls = Classify(firer, weapon);
	if (cls == SHOT_NONE) {
		return false;
	}
	if (flash_drawn != nullptr) {
		*flash_drawn = true;
	}
	// A shot from an object the player is not shown leaves nothing (cloak, stealth generator).
	if (MainWindow && !Debug_Map && const_cast<TechnoClass &>(firer).Visual_Character() == VISUAL_HIDDEN) {
		return true;
	}
	if (!Visible(muzzle)) {
		return true;
	}
	Shot & s = _Shots[_ShotHead];
	_ShotHead = (_ShotHead + 1) % LG::EVENTS;
	s.Muzzle = muzzle;
	s.Target = target;
	s.Frame = Frame;
	s.Class = cls;
	s.OwnFlame = (firer.RTTI == RTTI_UNIT && static_cast<UnitClass const &>(firer).Shows_Own_Flame())
		|| (firer.RTTI == RTTI_INFANTRY && Infantry3D::Shows_Own_Flame(static_cast<InfantryClass const &>(firer), weapon));
	s.Seed = static_cast<unsigned>(firer.ID) * 2654435761u ^ static_cast<unsigned>(Frame) * 40503u;
	s.Size = std::clamp(static_cast<float>(weapon.Attack) / LG::CANNON_SIZE_DAMAGE, 0.0f, 1.0f);
	s.Heavy = (cls == SHOT_CANNON || cls == SHOT_LOB) && static_cast<float>(weapon.Attack) >= LG::HEAVY_DAMAGE
		&& (firer.RTTI == RTTI_BUILDING || Is_Heavy_Vehicle(&firer));
	s.Tracers = 0;
	s.Tracer = 0.0f;
	s.Pulses = 1;
	s.Stagger = 0.0f;
	if (cls == SHOT_MG && weapon.ROF <= LG::STREAM_ROF) {
		// A tower's shot stands for several rounds: pulses spread over the mean gap to its next shot
		// (ROF + 0..2 delay, rechecked every 2 frames). A vehicle's shots already come at the gun's cadence.
		if (firer.RTTI == RTTI_BUILDING) {
			s.Pulses = LG::STREAM_PULSES;
			s.Stagger = static_cast<float>(weapon.ROF + 2) / static_cast<float>(LG::STREAM_PULSES);
		}
		s.Tracers = 1;
		s.Tracer = LG::TRACER_A_MIN + LG::TRACER_A_DAMAGE * 0.5f;
	} else if (cls == SHOT_RIFLE || cls == SHOT_MG) {
		// Density follows the weapon: rate of fire and class (a Vulcan tower throws many, a rifleman few).
		float const chance = (cls == SHOT_MG) ? LG::TRACER_CHANCE_MG : LG::TRACER_CHANCE_RIFLE;
		if (ShaderFX::Hash(s.Seed, 5u) < chance) {
			s.Tracers = 1;
			if (cls == SHOT_MG && weapon.ROF <= LG::FAST_ROF) {
				s.Tracers = 2;
			}
		}
		s.Tracer = LG::TRACER_A_MIN + LG::TRACER_A_DAMAGE * std::clamp(static_cast<float>(weapon.Attack) / 40.0f, 0.0f, 1.0f);
	} else if (cls == SHOT_CANNON && weapon.Bullet != nullptr && weapon.Bullet->IsInvisible && static_cast<int>(weapon.Range) >= 2 * CELL_LEPTON) {
		// An instant-hit cannon has no shell on screen; a visible shell is its own streak (Fx_Draw_Projectiles).
		// Melee and self-destruct weapons (SlimeAttack, SuicideBomb: under two cells) fire nothing that flies.
		s.Tracers = 1;
		s.Tracer = LG::TRACER_CANNON_A;
	}
	s.HasBackblast = (cls == SHOT_MISSILE) && Vehicle3D::Backblast(firer, s.BackblastAt, s.BackblastDx, s.BackblastDy);
	s.Used = true;
	return true;
}


void ShaderFX::Blast_Note(Coord const & at, int damage, WarheadTypeClass const * warhead)
{
	(void)damage;
	if (TacticalMap == nullptr || !GpuCfx_Recording()) {
		return;
	}
	if (Rule != nullptr && warhead != nullptr && warhead == Rule->IonStormWarhead) {
		Add_Mark(at, LX::MULT_STORM, 0.0f, FIRE_STORM);
	} else if (Rule != nullptr && warhead != nullptr && warhead == Rule->C4Warhead) {
		Add_Mark(at, LX::MULT_DEMO, 0.0f, FIRE_DEMO);
	} else {
		Add_Mark(at, LX::MULT_OWN, 0.0f, FIRE_OWN);
	}
	GpuBirds::Disturb(at, 1.0f, 9.0f);
}


void ShaderFX::Blue_Tiberium_Blast_Note(Coord const & at, float scale, bool harvester)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording()) {
		return;
	}
	float const mult = std::clamp(scale, 0.90f, 2.00f) * (harvester ? 1.32f : 1.22f);
	float const radius = harvester ? 560.0f : 192.0f;
	int const window = harvester ? 26 : 12;
	Add_Mark(at, mult, radius, harvester ? FIRE_BLUE_HARV : FIRE_BLUE_TIB, harvester ? 1.35f : 1.15f, window);
}


void ShaderFX::Impact_Note(Coord const & at, int damage, WarheadTypeClass const * warhead, AnimTypeClass const * anim)
{
	if (TacticalMap == nullptr || warhead == nullptr || anim == nullptr || !GpuCfx_Recording()) {
		return;
	}
	// Only hits whose fireball can stand a front take a mark, so small arms fire never pushes a kill's mark out of the ring.
	FireType const & type = Fire_Type(anim);
	if (!type.Eligible || type.Width / LX::PX_PER_K < LX::K_SHOCK) {
		return;
	}
	Add_Mark(at, 1.0f, 0.0f, FIRE_IMPACT, ShockMath::Impact_Share(ShockMath::Blast_Weight(damage, warhead->SpreadFactor)));
	GpuBirds::Disturb(at, 0.7f, 7.0f);
}


bool ShaderFX::Tag_Explosion_Anim(AnimClass const & anim)
{
	if (TacticalMap == nullptr || anim.Class == nullptr || !GpuCfx_Recording()) {
		return false;
	}
	Track_Fireballs();
	auto found = _FireOf.find(reinterpret_cast<uintptr_t>(&anim));
	if (found == _FireOf.end()) {
		return false;
	}
	Fireball const & f = _Fires[found->second];
	if (!f.Used || f.AnimId != anim.ID || f.Meteor || f.K < LX::K_GLOW) {
		return false;
	}
	float const progress = static_cast<float>(anim.Fetch_Stage()) / static_cast<float>(std::max(1, anim.Class->Stages));
	float const strength = (LX::SPRITE_STRENGTH_MIN + (1.0f - LX::SPRITE_STRENGTH_MIN) * std::min(f.K, 1.0f)) * Flash_Scale();
	return SpriteFx_Tag_Explosion(progress, strength, ShaderFX::Hash(f.Seed, 3u));
}


bool ShaderFX::Tag_Fire_Anim(AnimClass const & anim)
{
	if (TacticalMap == nullptr || anim.Class == nullptr || !GpuCfx_Recording()) {
		return false;
	}
	float const size = Ground_Fire_Size(anim.Class);
	if (size <= 0.0f) {
		return false;
	}
	float const phase = std::fmod(static_cast<float>(anim.Fetch_Stage()) / static_cast<float>(std::max(1, anim.Class->Stages)), 1.0f);
	float const strength = LFR::SPRITE_MIN + (1.0f - LFR::SPRITE_MIN) * size;
	return SpriteFx_Tag_Fire(phase, strength, 0.49f * ShaderFX::Hash(static_cast<unsigned>(anim.ID), 5u), AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
}


bool ShaderFX::Tag_Energy_Death_Anim(AnimClass const & anim)
{
	if (TacticalMap == nullptr || anim.Class == nullptr || anim.Class != AnimTypes[ANIM_ELECT_DIE] || !GpuCfx_Recording()) {
		return false;
	}
	static constexpr int BURN_OUT_FRAMES = TICKS_PER_SECOND * 2;
	struct Burn { int Start = 0; int Lit = -1; };
	static std::unordered_map<int, Burn> burns;
	int const now = static_cast<int>(Frame);
	if (burns.size() > 256) {
		burns.clear();
	}
	auto found = burns.find(anim.ID);
	if (found == burns.end() || now < found->second.Start) {
		found = burns.insert_or_assign(anim.ID, Burn{ now, -1 }).first;
	}
	Burn & burn = found->second;
	float const progress = std::clamp(static_cast<float>(now - burn.Start) / static_cast<float>(BURN_OUT_FRAMES), 0.0f, 1.0f);
	float const left = 1.0f - progress;
	if (burn.Lit != now && Visible(anim.Render_Coord())) {
		burn.Lit = now;
		Coord at = anim.Render_Coord();
		at.Z += 40;
		LightSourceClass::Register_Explosion_Light(at, static_cast<int>(40.0f + 40.0f * left), 500, 800, 1400, 3);
	}
	return SpriteFx_Tag_Explosion(progress, (0.25f + 0.75f * left) * Flash_Scale(), ShaderFX::Hash(static_cast<unsigned>(anim.ID), 7u));
}


void ShaderFX::Bench_Tree_Burn(bool on)
{
	_TreeBurnOn = on;
}


void ShaderFX::Note_Aircraft(AircraftClass const & aircraft, Matrix3D const & hull, Point2D const & drawn, int zadjust, int lift, bool as_model)
{
	// A ghost of it stands elsewhere, and what comes out of the machine does not come out of that.
	if (!GpuCfx_Recording() || GpuSprite_Ghost_Open()) {
		return;
	}
	AirPose & pose = _AirPoses[aircraft.ID];
	pose = AirPose();
	pose.Lift = lift;
	pose.AsModel = as_model;
	if (as_model) {
		pose.Ducts = Vehicle3D::Shown_Ducts(aircraft, pose.Body, pose.Frames, pose.Mouths);
	} else {
		for (int row = 0; row < 3; row++) {
			pose.Body.Hull.M[row * 4 + 0] = hull[row].X;
			pose.Body.Hull.M[row * 4 + 1] = hull[row].Y;
			pose.Body.Hull.M[row * 4 + 2] = hull[row].Z;
			pose.Body.Hull.M[row * 4 + 3] = hull[row].W;
		}
		pose.Body.X = static_cast<float>(drawn.X);
		pose.Body.Y = static_cast<float>(drawn.Y);
		pose.Body.ZAdjust = static_cast<float>(zadjust);
	}
	if (pose.Ducts == 0) {
		Pose_Mouths(aircraft, pose);
	}
	if (UnitClass const * load = aircraft.Toted_Vehicle()) {
		pose.Loaded = true;
		pose.LoadAsModel = load->Class != nullptr && Vehicle3D::Stands_In(*load, Vehicle3D::Look(*load, load->Class->Graphic_Name()));
	}
}


unsigned _SessionSerial = 1u;

void ShaderFX::Contrail_Clear(void)
{
	++_SessionSerial;
	_Air.clear();
	_AirFrame = -1;
	_Vapour.clear();
	_VapourFrame = -1;
	_AirPoses.clear();
	_VapourCrowd = 1.0f;
}


void ShaderFX::Burrow_Clear(void)
{
	_Burrows.clear();
	_UnderTrails.clear();
	_SensorOutlines.clear();
	_SensorOutlinePrevSec = -1.0;
	for (int i = 0; i < LBT::NODE_POOL; ++i) {
		_Furrows[i].Used = false;
	}
	_FurrowHead = 0;
}


unsigned ShaderFX::Session_Serial(void)
{
	return _SessionSerial;
}


void ShaderFX::Bench_Contrails(bool on)
{
	_ContrailsOn = on;
}


void ShaderFX::Bench_Jumpjet_Trails(bool on)
{
	_JumpjetTrailsOn = on;
}


void ShaderFX::Tree_Lit(ObjectClass const & tree, Coord const & from)
{
	if (_TreeFires.size() > 4096) {
		_TreeFires.clear();
	}
	TreeFireState state;
	state.Lit = Frame;
	if (from != COORD_NONE) {
		state.HasFrom = true;
		state.From = from;
	} else if (_HitObject == tree.ID) {
		state.HasFrom = true;
		state.From = _HitBlast;
	}
	_HitObject = -1;
	_TreeFires[tree.ID] = state;
	GpuBirds::Disturb(tree.Center_Coord(), 0.9f, 7.0f);
}


bool ShaderFX::Tree_Burn_Look(TerrainClass const & tree, float (&params)[8])
{
	if (!_TreeBurnOn || TacticalMap == nullptr || tree.Class == nullptr || !GpuCfx_Recording()) {
		return false;
	}
	TreeFireState * state = Tree_Burn_State(tree);
	if (state == nullptr || state->Burn.Reach <= 0.0f) {
		return false;
	}
	float ox = 0.0f, oy = 0.0f;
	if (state->Shape != nullptr) {
		int const frame = std::clamp(state->ShapeFrame, 0, std::max(0, state->Shape->Get_Count() / 2 - 1));
		Rect const r = state->Shape->Get_Rect(frame);
		Tree_Frame_Origin(tree, *state->Shape, r, ox, oy);
	} else {
		int cw = 0, ch = 0;
		Rect r;
		if (!Tree_Meta_Bounds(tree, cw, ch, r)) {
			return false;
		}
		float fx = 0.0f, fy = 0.0f;
		Project(tree.Render_Coord(), fx, fy);
		Cell const cell = tree.Get_Cell();
		int const lift = Map.In_Radar(cell) ? TreeLift_Pixels(Map[cell]) : 0;
		ox = fx - static_cast<float>(cw / 2) + static_cast<float>(r.X);
		oy = fy + static_cast<float>(tree.Class->Draw_Fudge() - lift) - static_cast<float>(ch / 2) + static_cast<float>(r.Y);
	}
	float const age = Tree_Fire_Age(*state);
	float level = 0.0f;
	float embers = 0.0f;
	if (tree.Is_On_Fire()) {
		state->OutFrame = -1;
		level = std::clamp(state->Fade * Rain_Flame_Scale() * std::min(1.0f, Dev_Look(DEVLOOK_FLAMES)), 0.0f, 1.0f);
	} else {
		if (state->OutFrame < 0) {
			state->OutFrame = Frame;
		}
		embers = TreeBurn::Ember_Glow(Frame - state->OutFrame);
	}
	// The front stops where the fire went out, so the char keeps its extent.
	float const front = TreeBurn::Front(tree.Is_On_Fire() ? age : std::min(age, static_cast<float>(state->OutFrame - state->Lit)), state->Burn.Reach);
	float px, py;
	Project(tree.Render_Coord(), px, py);
	Cell const cell = tree.Get_Cell();
	int const lift = Map.In_Radar(cell) ? TreeLift_Pixels(Map[cell]) : 0;
	float const foot_y = py - static_cast<float>(lift);
	float const z_off = static_cast<float>(-TacticalMap->Z_Lepton_To_Pixel(tree.Height) + RenderInterp::DrawZAdjust + TreeLift::Depth(lift) - 1);
	params[0] = 1.0f + embers;
	params[1] = 7.0f + std::min(0.999f, Hash(static_cast<unsigned>(tree.ID), 77u));
	params[2] = ox + state->LitX;
	params[3] = oy + state->LitY;
	params[4] = front;
	params[5] = level;
	params[6] = state->Burn.Reach;
	params[7] = TreeBurn::Upright_Key0(foot_y, z_off);
	return true;
}


bool ShaderFX::Flame_Anim(AnimClass const & anim, int zadjust)
{
	// At a Developer strength of 0 the fire sprites come back rather than the fires vanishing.
	if (TacticalMap == nullptr || anim.Class == nullptr || anim.Is_Invisible() || !GpuCfx_Recording() || Dev_Look(DEVLOOK_FLAMES) <= 0.0f) {
		return false;
	}
	float const size = Ground_Fire_Size(anim.Class);
	if (size <= 0.0f) {
		return false;
	}
	bool const guy = anim.Class->IsFlamingGuy || (Rule != nullptr && anim.Class == Rule->FlamingInfantry);
	// The burning man's HD sheet holds his flames.
	if (anim.Class->IsFlamingGuy && Infantry_Anim_Sheet(*anim.Class) != nullptr) {
		return false;
	}
	ShapeSet const * shapes = static_cast<ShapeSet const *>(anim.Get_Image_Data());
	Coord at = anim.Render_Coord();
	int host_dx, host_dy, host_dz;
	if (!anim.IsBuildingAnim && Vehicle3D::Anim_Shift(anim, host_dx, host_dy, host_dz)) {
		at = Coord(at.X + host_dx, at.Y + host_dy, at.Z + host_dz);
	}
	if (shapes == nullptr || !Visible(at)) {
		return false;
	}
	if (!guy && CollapseFX::Is_Drowned(at)) {
		return true;
	}
	Flame_Counters();
	float const now = Clock();
	if (TerrainClass const * tree = _TreeBurnOn ? Burning_Tree(anim) : nullptr) {
		if (Tree_Flames(anim, *tree, size, now)) {
			return true;
		}
	}
	if (_FlameCount >= LFL::MAX_FLAMES) {
		return false;
	}
	int const frame = anim.Class->Start + anim.Fetch_Stage();
	Rect const r = (frame >= 0 && frame < shapes->Get_Count()) ? shapes->Get_Rect(frame) : Rect(0, 0, 0, 0);
	auto found = _Flames.find(anim.ID);
	if (r.Width <= 0 || r.Height <= 0) {
		// A blank frame: the fire is between flames.
		if (found != _Flames.end()) {
			found->second.Clock = now;
		}
		return !guy;
	}
	_FlameCount++;
	float x, y;
	Project(at, x, y);
	float const share = guy ? LFL::GUY_SHARE : Rain_Flame_Scale();
	float const left = x - static_cast<float>(shapes->Get_Width() / 2) + static_cast<float>(r.X);
	float const top = y + static_cast<float>(anim.Class->YDrawOffset) - static_cast<float>(shapes->Get_Height() / 2) + static_cast<float>(r.Y);
	FlameTrack want;
	want.Dx = left + 0.5f * static_cast<float>(r.Width) - x;
	want.Db = top + static_cast<float>(r.Height) - y;
	want.Half = 0.5f * static_cast<float>(r.Width) * share * LFL::WIDEN;
	want.Height = static_cast<float>(r.Height) * share * LFL::HEIGHTEN;
	want.Clock = now;
	if (found == _Flames.end()) {
		found = _Flames.emplace(anim.ID, want).first;
	} else {
		FlameTrack & tr = found->second;
		float const dt = (now >= tr.Clock) ? std::min(now - tr.Clock, 0.5f) : 0.5f;
		float const k = 1.0f - std::exp(-dt / LFL::SMOOTH_S);
		tr.Dx += (want.Dx - tr.Dx) * k;
		tr.Db += (want.Db - tr.Db) * k;
		tr.Half += (want.Half - tr.Half) * k;
		tr.Height += (want.Height - tr.Height) * k;
		tr.Clock = now;
	}
	FlameTrack const & tr = found->second;
	float const cx = x + tr.Dx;
	float const base = y + tr.Db;
	// The whole flame sorts at the animation's own point (Upright keeps the base row's depth up the quad), or at its foot
	// where that is further down the screen: the ground in between would cut it off in a straight line.
	// A burning tree's anim carries ZAdjust = -20 from TerrainClass::Catch_Fire; clamp so fallback flames never pierce foreground buildings.
	int const eff_zadjust = (Burning_Tree(anim) != nullptr) ? std::max(zadjust, 0) : zadjust;
	float const z = Depth(at, LFL::DEPTH_BIAS) + static_cast<float>(eff_zadjust) + std::min(base - y, 0.0f);
	float const seed = ShaderFX::Hash(static_cast<unsigned>(anim.ID), 23u);
	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_FLAME;
	s.Seed = seed;
	s.Time = now;
	s.A = LFL::A;
	s.P[0] = tr.Half;
	s.P[1] = tr.Height;
	s.P[2] = 0.0f;
	s.P[3] = size;
	s.P[4] = Flame_Flicker();
	GpuCfx_Upright(s, cx + 0.5f, base + 0.5f, tr.Half, tr.Height, z);
	if (!guy) {
		float const top_row = base - 0.75f * tr.Height;
		Flame_Smoke(cx, top_row, tr.Half, size, static_cast<unsigned>(anim.ID), z - (base - top_row), now);
	}
	return !guy;
}


float ShaderFX::Blast_Warmth(Coord const & at)
{
	float best = 0.0f;
	for (int i = 0; i < _WarmCount; i++) {
		FireWarm const & w = _Warm[i];
		float const dx = static_cast<float>(at.X) - w.X;
		float const dy = static_cast<float>(at.Y) - w.Y;
		float const dz = 0.5f * (static_cast<float>(at.Z) - w.Z);
		float const d = std::sqrt(dx * dx + dy * dy + dz * dz);
		if (d >= w.Reach) {
			continue;
		}
		float const k = 1.0f - d / w.Reach;
		best = std::max(best, w.Heat * k * k);
	}
	return std::min(LX::WARM_MAX, best);
}


static void Gas_Anchors_Clear(void);


void ShaderFX::Clear(void)
{
	GpuBirds::Clear();
	AmphibFX::Clear();
	for (Fireball & f : _Fires) {
		f = Fireball();
	}
	_FireHead = 0;
	_FireOf.clear();
	_FireTypes.clear();
	_FireSizes.clear();
	_FireFrame = -1;
	_TreeFires.clear();
	std::fill(std::begin(_EmpAnimated), std::end(_EmpAnimated), 0u);
	_EmpAnimatedNext = 0;
	std::fill(std::begin(_EmpBare), std::end(_EmpBare), 0u);
	_EmpBareNext = 0;
	_HitObject = -1;
	for (FireMark & m : _Marks) {
		m = FireMark();
	}
	_MarkHead = 0;
	for (DebrisThrow & d : _Throws) {
		d = DebrisThrow();
	}
	_ThrowHead = 0;
	_WarmCount = 0;
	for (int i = 0; i < LG::EVENTS; i++) {
		_Shots[i].Used = false;
	}
	_ShotHead = 0;
	for (int i = 0; i < LI::EVENTS; i++) {
		_Hits[i].Used = false;
	}
	_HitHead = 0;
	for (int i = 0; i < LK::EVENTS; i++) {
		_Digs[i].Used = false;
	}
	_DigHead = 0;
	_Burrows.clear();
	_UnderTrails.clear();
	_SensorOutlines.clear();
	_SensorOutlinePrevSec = -1.0;
	for (int i = 0; i < LBT::NODE_POOL; ++i) {
		_Furrows[i].Used = false;
	}
	_FurrowHead = 0;
	for (int i = 0; i < LS::POOL; i++) {
		_Slime[i].Used = false;
	}
	_SlimeHead = 0;
	for (int i = 0; i < LGO::PUDDLES; i++) {
		_Puddles[i].Used = false;
	}
	_PuddleHead = 0;
	for (int i = 0; i < LD::POOL; i++) {
		_Dust[i].Used = false;
	}
	_DustHead = 0;
	for (int i = 0; i < LD::CONVOY_POOL; i++) {
		_ConvoyVeils[i].Used = false;
	}
	_ConvoyVeilHead = 0;
	_UnitTracks.clear();
	_UnitFrame = -1;
	_MassGrid.Clear();
	for (int i = 0; i < LP::POOL; i++) {
		_Prints[i].Used = false;
	}
	_PrintHead = 0;
	_FootTracks.clear();
	for (int i = 0; i < LF::EVENTS; i++) {
		_Discharges[i].Used = false;
	}
	_DischargeHead = 0;
	for (int i = 0; i < LZ::EVENTS; i++) {
		_Shards[i].Used = false;
	}
	_ShardHead = 0;
	_Bullets.clear();
	_BulletTrails.clear();
	_BulletFrame = -1;
	_Meteors.clear();
	_MeteorFrame = -1;
	for (int i = 0; i < LM::IMPACTS; i++) {
		_Impacts[i].Used = false;
	}
	_ImpactHead = 0;
	_Drops.clear();
	_DropFrame = -1;
	for (int i = 0; i < LDS::POOL; i++) {
		_DropPuffs[i].Used = false;
	}
	_DropPuffHead = 0;
	for (int i = 0; i < LDS::EVENTS; i++) {
		_DropBlasts[i].Used = false;
	}
	_DropBlastHead = 0;
	Contrail_Clear();
	_PodTrails.clear();
	_PodFrame = -1;
	for (int i = 0; i < POD_LANDINGS_MAX; i++) {
		_PodLandings[i].Used = false;
	}
	_PodLandingHead = 0;
	for (LeapFront & e : _LeapFronts) {
		e.Used = false;
	}
	_LeapFrontHead = 0;
	Crate_Clear();
	Nuke_Clear();
	Liquid_Tiberium_Clear();
	Gas_Anchors_Clear();
	Clear_Water_Splash_Trackers();
}


bool ShaderFX::Laser(LaserDrawClass const & laser)
{
	if (laser.FxStyle == LaserDrawClass::FX_LEGACY || TacticalMap == nullptr || !GpuCfx_Recording()) {
		return false;
	}
	Frame_Counters();
	if (laser.FxStyle == LaserDrawClass::FX_LIGHTNING || laser.FxStyle == LaserDrawClass::FX_ION_LIGHTNING) {
		Draw_Bolt_Segment(laser);
		return true;
	}
	if (!Laser_Visible(laser) || _Beams >= LB::MAX_BEAMS) {
		return true;
	}
	bool const rail = (laser.FxStyle == LaserDrawClass::FX_RAIL);
	bool const big = (laser.FxStyle == LaserDrawClass::FX_BIG_LASER);
	float const age = Laser_Age(laser);
	float const fade = Life_Fade(age, rail ? LB::RAIL_HOLD : LB::LASER_HOLD);
	if (fade <= 0.01f) {
		return true;
	}
	Coord const start = Vehicle3D::Beam_Start(laser.Start);
	float x0, y0, x1, y1;
	Project(start, x0, y0);
	Project(laser.End, x1, y1);
	float r, g, b;
	Rgb_Unit(laser.InnerColor, r, g, b);

	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_SCREEN;
	s.Kind = rail ? GPU_CFX_RAIL : GPU_CFX_BEAM;
	s.Seed = ShaderFX::Hash(Coord_Key(laser.Start), Coord_Key(laser.End));
	s.Age = age;
	s.Time = Clock();
	// The glow a touch lighter than the pure weapon colour, so pure red / blue still reads as light.
	s.R = r + (1.0f - r) * 0.12f;
	s.G = g + (1.0f - g) * 0.12f;
	s.B = b + (1.0f - b) * 0.12f;
	s.A = (rail ? LB::RAIL_STRENGTH : LB::LASER_STRENGTH) * fade;
	s.P[1] = rail ? LB::RAIL_CORE_PX : (big ? LB::BIG_CORE_PX : LB::LASER_CORE_PX);
	s.P[2] = rail ? LB::RAIL_GLOW_PX : (big ? LB::BIG_GLOW_PX : LB::LASER_GLOW_PX);
	s.P[3] = rail ? LB::LASER_FLICKER * 0.4f : LB::LASER_FLICKER;
	// Depths as the CPU line used them (start raised by the firer's ZAdjust), plus emitter
	// footprint clearance so a 2x2 Obelisk spire never occludes its own southward beam.
	float const start_margin = 2.0f + LB::LASER_DEPTH_MARGIN
		+ (rail ? 0.0f : (big ? LB::BIG_START_DEPTH_MARGIN : LB::LASER_START_DEPTH_MARGIN));
	float z0 = static_cast<float>(laser.ZAdjust) + Depth(start, start_margin);
	float const z1 = Depth(laser.End, 2.0f + LB::LASER_DEPTH_MARGIN);
	float const across = s.P[2] * 4.0f + s.P[1] * 3.0f;
	float const pad = 2.0f;

	float lens_x, lens_y;
	TurretSinkLogic::GunPose gun{};
	if (TurretSink::Lens(laser.FxSource, lens_x, lens_y, gun)) {
		// Out of the lens of a gun with a picture or a model of its own, at the depth the shot's own start has. Where the gun is in front of the
		// beam only the glow round it shows.
		z0 += lens_y - y0;
		x0 = lens_x;
		y0 = lens_y;
		float const length = std::max(std::hypot(x1 - x0, y1 - y0), 0.01f);
		float const slope = (z1 - z0) / length;
		TurretSinkLogic::BeamPart parts[TurretSinkLogic::BEAM_PARTS];
		int const count = TurretSinkLogic::Beam_Parts(gun, length, pad, parts);
		s.P[0] = length;
		for (int i = 0; i < count; i++) {
			TurretSinkLogic::BeamPart const & part = parts[i];
			GpuCfxShape piece = s;
			if (part.Behind) {
				piece.P[1] = 0.0f;
			}
			GpuCfx_Oriented(piece, x0, y0, (x1 - x0) / length, (y1 - y0) / length, part.From, part.To, across, z0 + slope * part.From, z0 + slope * part.To);
		}
	} else {
		GpuCfx_Line(s, x0, y0, x1, y1, across, pad, z0, z1);
	}

	// A brief hot spot where the beam leaves the emitter.
	if (age < 0.35f) {
		GpuCfxShape d = s;
		d.Kind = GPU_CFX_GLOW;
		d.A = s.A * (1.0f - age / 0.35f) * 0.8f;
		d.P[1] = 1.5f;
		float const rad = s.P[2] * 2.2f;
		GpuCfx_Box(d, x0, y0, rad, rad * 0.8f, z0);
	}
	_Beams++;
	return true;
}


bool ShaderFX::Electric_Bolt(EBoltDrawClass const & bolt)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording()) {
		return false;
	}
	Frame_Counters();
	if (!Visible(bolt.Start) && !Visible(bolt.End)) {
		return true;
	}
	float const fade = EBoltStyle::Fade_Intensity(bolt.Age, bolt.Lifetime);
	if (fade <= 0.01f) {
		return true;
	}
	EBoltStyle::Point3 const start_pt{bolt.Start.X, bolt.Start.Y, bolt.Start.Z};
	EBoltStyle::Point3 const end_pt{bolt.End.X, bolt.End.Y, bolt.End.Z};
	std::uint32_t const frame_seed = bolt.Seed ^ (static_cast<std::uint32_t>(bolt.Age) * 0x9E3779B9u);
	std::vector<EBoltStyle::Polyline> const lines = EBoltStyle::Generate_Lines(start_pt, end_pt, bolt.Params, frame_seed);

	float const clock = Clock();
	for (EBoltStyle::Polyline const & poly : lines) {
		if (poly.Points.size() < 2) {
			continue;
		}
		float const r = static_cast<float>(poly.Color.R) / 255.0f;
		float const g = static_cast<float>(poly.Color.G) / 255.0f;
		float const b = static_cast<float>(poly.Color.B) / 255.0f;
		bool const core_line = (poly.LineIndex == 0);
		std::size_t const seg_count = poly.Points.size() - 1;
		for (std::size_t i = 0; i < seg_count && _Beams < LB::MAX_BEAMS; ++i) {
			Coord const a(poly.Points[i].X, poly.Points[i].Y, poly.Points[i].Z);
			Coord const b_coord(poly.Points[i + 1].X, poly.Points[i + 1].Y, poly.Points[i + 1].Z);
			float x0, y0, x1, y1;
			Project(a, x0, y0);
			Project(b_coord, x1, y1);

			GpuCfxShape s;
			s.List = GPU_CFX_LIGHT;
			s.Blend = GPU_CFX_SCREEN;
			s.Kind = GPU_CFX_BEAM;
			s.Seed = frame_seed ^ static_cast<unsigned>(i * 2654435761u + poly.LineIndex * 37u + poly.Iteration * 131u);
			s.Age = 1.0f - fade;
			s.Time = clock;
			s.R = r + (1.0f - r) * 0.12f;
			s.G = g + (1.0f - g) * 0.12f;
			s.B = b + (1.0f - b) * 0.12f;
			s.A = (core_line ? 1.0f : 0.72f) * fade;
			s.P[1] = core_line ? 1.0f : 0.75f;
			s.P[2] = core_line ? 3.5f : 2.6f;
			s.P[3] = LB::LASER_FLICKER;
			float const z0 = static_cast<float>(bolt.ZAdjust) * (1.0f - static_cast<float>(i) / static_cast<float>(seg_count)) + Depth(a, 2.0f + LB::LASER_DEPTH_MARGIN);
			float const z1 = static_cast<float>(bolt.ZAdjust) * (1.0f - static_cast<float>(i + 1) / static_cast<float>(seg_count)) + Depth(b_coord, 2.0f + LB::LASER_DEPTH_MARGIN);
			GpuCfx_Line(s, x0, y0, x1, y1, s.P[2] * 4.0f + s.P[1] * 3.0f, 2.0f, z0, z1);
			_Beams++;
		}
	}
	return true;
}


void ShaderFX::Water_Splash(unsigned id, Coord const & at, float scale, float u, float now)
{
	if (VfxWater_Active()) {
		Coord g = at;
		g.Z = Map.Get_Height_GL(at);
		if (Visible(g)) {
			uint64_t source_key = 0u;
			uint64_t const base_key = (3ULL << 56) | static_cast<uint64_t>(id);
			if (Claim_Vfx_Splash_Key(base_key, u, source_key)) {
				VfxDemo::WaterImpactDesc desc{};
				desc.SourceKey = source_key;
				desc.WX = static_cast<float>(g.X);
				desc.WY = static_cast<float>(g.Y);
				desc.WZ = static_cast<float>(g.Z);
				desc.VelZ = -440.0f * std::clamp(scale, 0.75f, 1.40f);
				desc.HasVelocity = true;
				desc.Regime = VfxDemo::WATER_IMP_BLUFF;
				desc.Strength = std::clamp(1.05f * scale, 0.95f, 1.65f);
				desc.FootprintLep = std::clamp(58.0f * scale, 55.0f, 95.0f);
				desc.InitialAgeSec = (u > 0.15f) ? (u * 0.95f) : 0.0f;
				desc.AllowMerge = false;
				VfxDemo::Record_Water_Impact_Ex(desc);
			}
		}
		return;
	}
	Draw_Water_Splash(id, at, 0, scale, u, now);
}


float ShaderFX::Water_Light(void)
{
	float tint[3];
	float shade[3];
	IonStormClass::Render_Night_Tint(tint);
	NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, shade);
	return NightShade::Luma(shade);
}


bool ShaderFX::Replaces_Laser_Waves(void)
{
	return GpuCfx_Recording();
}


bool ShaderFX::Rail_Crossing_Has_Guard(Cell const & cell)
{
	UrbanDirectorMath::PresentationSnapshot const & snap = UrbanDirector::Get_Presentation_Snapshot();
	if (snap.Cap != UrbanDirectorMath::Capability::Disabled) {
		for (uint8_t ci = 0u; ci < snap.CrossingCount; ++ci) {
			UrbanDirectorMath::GradeCrossingDef const & def = snap.Crossings[ci];
			if ((def.Flags & UrbanDirectorMath::XFLAG_HAS_GUARD_PROP) == 0u) continue;
			if (cell.X >= def.SpanMinX - 2 && cell.X <= def.SpanMaxX + 2
				&& cell.Y >= def.SpanMinY - 2 && cell.Y <= def.SpanMaxY + 2) {
				return true;
			}
		}
		return false;
	}
	return Has_Rail_Crossing_Guard(cell);
}


bool ShaderFX::Rail_Particle(ParticleClass const & particle, int red, int green, int blue)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording()) {
		return false;
	}
	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_SCREEN;
	s.Kind = GPU_CFX_GLOW;
	s.R = std::clamp(red, 0, 255) / 255.0f;
	s.G = std::clamp(green, 0, 255) / 255.0f;
	s.B = std::clamp(blue, 0, 255) / 255.0f;
	float const peak = std::max({ s.R, s.G, s.B, 0.001f });
	s.R /= peak;
	s.G /= peak;
	s.B /= peak;
	s.A = LB::RAIL_COIL_STRENGTH * peak;	// The particle's own fade (already in its colour) sets the strength.
	s.P[1] = 1.2f;
	auto const glow = [&s](Coord const & place) {
		float x, y;
		Project(place, x, y);
		GpuCfx_Box(s, x + 0.5f, y + 0.5f, LB::RAIL_COIL_PX, LB::RAIL_COIL_PX, Depth(place, 50.0f));
	};
	glow(Vehicle3D::Beam_Place(particle.PositionCoord));
	if (Coord twin; Vehicle3D::Twin_Place(particle.PositionCoord, twin)) {
		glow(twin);
	}
	return true;
}


bool ShaderFX::Spark_Particle(ParticleClass const & particle, int red, int green, int blue)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording() || particle.Class == nullptr || Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return false;
	}
	Frame_Counters();
	if (_Tracers >= LG::MAX_TRACERS || !GpuCfx_Can_Record(1)) {
		return false;
	}
	if (red < 0 || green < 0 || blue < 0) {
		if (particle.Color.Get_Red() != 0 || particle.Color.Get_Green() != 0 || particle.Color.Get_Blue() != 0) {
			float const fade = (particle.Class->MaxEC > 0)
				? std::clamp(static_cast<float>(particle.RemainingEC) / static_cast<float>(particle.Class->MaxEC), 0.0f, 1.0f)
				: 1.0f;
			red = static_cast<int>(particle.Color.Get_Red() * fade);
			green = static_cast<int>(particle.Color.Get_Green() * fade);
			blue = static_cast<int>(particle.Color.Get_Blue() * fade);
		} else if (particle.Class->ColorList.Count() > 0) {
			int const idx = std::clamp(particle.ColorIndex, 0, particle.Class->ColorList.Count() - 1);
			int const idx2 = std::min(idx + 1, particle.Class->ColorList.Count() - 1);
			RGBClass const & c1 = (idx == 0) ? particle.Color : particle.Class->ColorList[idx];
			RGBClass const & c2 = particle.Class->ColorList[idx2];
			double const a = std::clamp(particle.ColorAccum, 0.0, 1.0);
			red = static_cast<int>(c1.Get_Red() * (1.0 - a) + c2.Get_Red() * a);
			green = static_cast<int>(c1.Get_Green() * (1.0 - a) + c2.Get_Green() * a);
			blue = static_cast<int>(c1.Get_Blue() * (1.0 - a) + c2.Get_Blue() * a);
		} else {
			red = 255;
			green = 190;
			blue = 90;
		}
	}

	float ur = 1.0f, ug = 0.78f, ub = 0.35f, intensity = 1.0f;
	SpriteReplace::Spark_Color_Intensity(red, green, blue, ur, ug, ub, intensity);
	float const now = Clock();
	float hx = 0.0f, hy = 0.0f, px = 0.0f, py = 0.0f;
	Coord place = particle.PositionCoord;
	int repair_spark = -1;
	if (particle.System != nullptr && particle.System->Source_Object() != nullptr) {
		repair_spark = Vehicle3D::Repair_Spark(particle.System->Source_Object(), particle.PositionCoord, particle.System->PositionCoord, place);
		if (repair_spark == 0) {
			return true;
		}
	}
	if (repair_spark < 0) {
		place = Vehicle3D::Beam_Place(particle.PositionCoord);
	}
	Coord const prev_coord = place - Coord(
		static_cast<int>(std::lround(particle.MovementDirection.X)),
		static_cast<int>(std::lround(particle.MovementDirection.Y)),
		static_cast<int>(std::lround(particle.MovementDirection.Z)));
	Project(place, hx, hy);
	Project(prev_coord, px, py);

	float vx = hx - px;
	float vy = hy - py;
	float const vlen = std::sqrt(vx * vx + vy * vy);
	float dx = 0.0f;
	float dy = -1.0f;
	if (vlen > 0.15f) {
		dx = vx / vlen;
		dy = vy / vlen;
	} else {
		float const ang = ShaderFX::Hash(static_cast<unsigned>(particle.ID), 19u) * 6.2831853f;
		dx = std::cos(ang);
		dy = std::sin(ang);
	}
	bool const large = SpriteReplace::Contains_No_Case(particle.Class->Name(), "Large")
		|| SpriteReplace::Contains_No_Case(particle.Class->Name(), "Firestorm");
	float const len = SpriteReplace::Spark_Streak_Length(vx, vy, large);
	float const z = Depth(place, 50.0f);
	float const life_t = (particle.Class->MaxEC > 0)
		? std::clamp(static_cast<float>(particle.RemainingEC) / static_cast<float>(particle.Class->MaxEC), 0.0f, 1.0f)
		: 1.0f;
	float const alpha = std::clamp((0.24f + 0.16f * life_t) * intensity, 0.12f, 0.48f);

	GpuCfxShape tracer;
	tracer.List = GPU_CFX_LIGHT;
	tracer.Blend = GPU_CFX_SCREEN;
	tracer.Kind = GPU_CFX_TRACER;
	tracer.Seed = ShaderFX::Hash(static_cast<unsigned>(particle.ID), 31u);
	tracer.Time = now;
	tracer.R = ur;
	tracer.G = ug;
	tracer.B = ub;
	tracer.A = alpha;
	tracer.P[1] = large ? 0.80f : 0.58f;
	GpuCfx_Line(tracer, hx - dx * len, hy - dy * len, hx, hy, large ? 1.6f : 1.2f, 0.6f, z, z);

	_Tracers++;
	return true;
}


/*
 * ---- Group E: Tiberium motes, gas and smoke clouds ----------------------------------------
 */

// One Tiberium spark slot (ShaderFxLook::Tib SPARK_*): chance is the cycle's chance to spark, lift where it starts.
static void Tiberium_Spark(Coord const & base, int species, float chance, float lift, unsigned hash, float now)
{
	namespace LT = ShaderFxLook::Tib;
	if (chance <= 0.0f || _Sparks >= LT::MAX_SPARKS) {
		return;
	}
	TibGlow::Spark const spark = TibGlow::Spark_Slot(hash, now, chance, LT::SPARK_PERIOD_S, LT::SPARK_PERIOD_SPAN, LT::SPARK_LIFE_S);
	if (!spark.Lit) {
		return;
	}
	unsigned const key = spark.Key;
	float const t = spark.Age;
	Coord at = base;
	at.X += static_cast<int>((ShaderFX::Hash(key, 65u) - 0.5f) * 2.0f * LT::SPARK_SPREAD);
	at.Y += static_cast<int>((ShaderFX::Hash(key, 66u) - 0.5f) * 2.0f * LT::SPARK_SPREAD);
	at.Z += static_cast<int>(lift + LT::SPARK_RISE * t);
	float x, y;
	Project(at, x, y);
	int const screen_h = (TacticalScreenRect.Height > 0) ? TacticalScreenRect.Height : TacticalRect.Height;
	float const res = std::clamp(std::pow(static_cast<float>(screen_h) / 1080.0f, LT::MOTE_RES_EXP), LT::MOTE_RES_MIN, LT::MOTE_RES_MAX);
	float const env = TibGlow::Spark_Envelope(t);
	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_SCREEN;
	s.Kind = GPU_CFX_MOTE;
	s.Seed = ShaderFX::Hash(key, 67u);
	s.Time = now;
	species = std::clamp(species, 0, 2);
	s.R = LT::SPECIES_RGB[species][0] + (1.0f - LT::SPECIES_RGB[species][0]) * LT::SPARK_WHITE;
	s.G = LT::SPECIES_RGB[species][1] + (1.0f - LT::SPECIES_RGB[species][1]) * LT::SPARK_WHITE;
	s.B = LT::SPECIES_RGB[species][2] + (1.0f - LT::SPECIES_RGB[species][2]) * LT::SPARK_WHITE;
	s.A = LT::SPARK_A * env;
	s.P[0] = 0.10f;
	s.P[1] = 2.0f;
	float const rad = LT::SPARK_PX * res;
	Cell const spark_cell = at.As_Cell();
	bool const under_bridge = Map.In_Radar(spark_cell) && Map[spark_cell].IsUnderBridge
		&& at.Z < (Map[spark_cell].Height + BRIDGE_CELL_HEIGHT) * LEVEL_LEPTON_H;
	Coord ground_at = base;
	ground_at.Z = Map.Get_Height_GL(base);
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * LT::SPARK_STREAK, Ground_Depth(ground_at, under_bridge ? 1.0f : 2.15f));
	_Sparks++;
}


// The lights that wander over bogs and beside growth that shines, on clear nights (ShaderFxLook::Tib SPARK_WISP_*).
static void Wander_Sparks(void)
{
	namespace LT = ShaderFxLook::Tib;
	if (TacticalMap == nullptr || Options.DetailLevel == 0 || !GpuCfx_Recording() || !GpuTerrain_Has_Growth_Light()
		|| (Viewdiag_Effects_Off() & VIEWDIAG_OFF_GROWTH_LIGHT) != 0) {
		return;
	}
	float const night = GrowthLight::Share(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f);
	float wet = 0.0f;
	float rain = 0.0f;
	float snow = 0.0f;
	float dust = 0.0f;
	IonStormClass::Render_Surface_State(wet, rain, snow, dust);
	float const foul = std::max({ rain * 3.0f, snow * 3.0f, dust * 2.0f, IonStormClass::Render_Ion_Storm() * 2.0f, IonStormClass::Render_Wind_Storm() });
	float const strength = night * std::clamp(1.0f - foul, 0.0f, 1.0f) * std::clamp(Dev_Look(DEVLOOK_WEATHER), 0.0f, 1.0f);
	if (strength <= 0.01f) {
		return;
	}

	// The cells that have one, looked for again when the view has moved on or after a while.
	struct Place
	{
		unsigned Rank;
		Cell At;
	};
	static std::vector<Place> _places;
	static Point2D _from(INT_MIN, INT_MIN);
	static double _next = 0.0;
	static int const REACH = 96;
	Point2D corner;
	TacticalMap->Coord_To_Pixel(Coord(0, 0, 0), corner);
	double const now = RenderInterp::Game_Seconds();
	if (std::abs(corner.X - _from.X) > REACH / 2 || std::abs(corner.Y - _from.Y) > REACH / 2 || now >= _next || now < _next - 4.0) {
		_from = corner;
		_next = now + 2.0;
		_places.clear();
		int const v0 = (-corner.Y - REACH) / 12;
		int const v1 = (TacticalRect.Height - corner.Y + REACH) / 12 + 14;		// High ground stands up to 14 rows above its place.
		int const u0 = (-corner.X - REACH) / 24;
		int const u1 = (TacticalRect.Width - corner.X + REACH) / 24;
		for (int v = v0; v <= v1; ++v) {
			for (int u = u0 + ((u0 ^ v) & 1); u <= u1; u += 2) {
				Cell const cell((v + u) / 2, (v - u) / 2);
				unsigned const rank = static_cast<unsigned>(cell.X) * 0x9E3779B1u ^ static_cast<unsigned>(cell.Y) * 0x85EBCA6Bu;
				if (ShaderFX::Hash(rank, 71u) >= LT::SPARK_WISP_SHARE || !Map.In_Radar(cell)) {
					continue;
				}
				CellClass const & here = Map[cell];
				if ((here.Is_Tile_Swamp() || GpuTerrain_Tile_Shines(int(here.ITType)))
					&& !GrowthLight::Has_Lamps(IsometricTileTypeClass::Further_Set(here.ITType), here.Is_Tile_High_Bridge())) {
					_places.push_back({ rank, cell });
				}
			}
		}
		std::sort(_places.begin(), _places.end(), [](Place const & a, Place const & b) {
			return ShaderFX::Hash(a.Rank, 73u) < ShaderFX::Hash(b.Rank, 73u);
		});
	}

	int left = LT::MAX_SPARK_WISPS;
	for (Place const & place : _places) {
		if (left <= 0) {
			break;
		}
		Coord at = place.At.As_Coord();
		at.Z = Map.Get_Height_GL(at);
		Coord const ground = at;
		GrowthLight::Wisp const wisp = GrowthLight::Wisp_At(place.Rank, now);
		at.X += static_cast<int>(wisp.X);
		at.Y += static_cast<int>(wisp.Y);
		at.Z += static_cast<int>(wisp.Z);
		float x, y;
		Project(at, x, y);
		if (x < -8.0f || y < -8.0f || x > static_cast<float>(TacticalRect.Width) + 8.0f || y > static_cast<float>(TacticalRect.Height) + 8.0f
			|| Map.Is_Shrouded_Apparent(ground) || (Scen != nullptr && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(ground))) {
			continue;
		}
		--left;
		float const mixed = ShaderFX::Hash(place.Rank, 72u);
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_SCREEN;
		s.Kind = GPU_CFX_MOTE;
		s.Seed = mixed;
		s.Time = Clock();
		s.R = LT::SPARK_WISP_RGB[0][0] + (LT::SPARK_WISP_RGB[1][0] - LT::SPARK_WISP_RGB[0][0]) * mixed;
		s.G = LT::SPARK_WISP_RGB[0][1] + (LT::SPARK_WISP_RGB[1][1] - LT::SPARK_WISP_RGB[0][1]) * mixed;
		s.B = LT::SPARK_WISP_RGB[0][2] + (LT::SPARK_WISP_RGB[1][2] - LT::SPARK_WISP_RGB[0][2]) * mixed;
		float const depth = Ground_Depth(ground, 2.15f);
		s.A = LT::SPARK_WISP_HALO_A * strength * wisp.Bright;
		GpuCfx_Box(s, x + 0.5f, y + 0.5f, LT::SPARK_WISP_HALO_PX, LT::SPARK_WISP_HALO_PX, depth);
		s.A = LT::SPARK_WISP_A * strength * wisp.Bright;
		GpuCfx_Box(s, x + 0.5f, y + 0.5f, LT::SPARK_WISP_PX, LT::SPARK_WISP_PX, depth);
	}
}


// The share of the sparks' night chance at the current light (all of it at full night, SPARK_DAY by day).
static float Tiberium_Spark_Light(void)
{
	namespace LT = ShaderFxLook::Tib;
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	return (LT::SPARK_DAY + (1.0f - LT::SPARK_DAY) * night) * std::clamp(Dev_Look(DEVLOOK_TIBERIUM), 0.0f, 1.0f) * IonStormClass::Render_Tiberium_Share(false);
}


void ShaderFX::Tiberium_Plant(Coord const & at, int species, int weight, unsigned hash)
{
	namespace LT = ShaderFxLook::Tib;
	if (TacticalMap == nullptr || !GpuCfx_Recording() || weight <= 0) {
		return;
	}
	Frame_Counters();
	if (Scen != nullptr && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(at)) {
		return;
	}
	float const chance = LT::SPARK_CHANCE * LT::SPARK_PLANT_CHANCE * std::min(static_cast<float>(weight) / 256.0f, 1.0f) * Tiberium_Spark_Light();
	float const now = Clock();
	// Two slots: a plant's crystals stand together, so its sparks come a little more often than a cell's.
	Tiberium_Spark(at, species, std::min(chance, 1.0f), LT::SPARK_PLANT_LIFT, hash, now);
	Tiberium_Spark(at, species, std::min(chance * 0.5f, 1.0f), LT::SPARK_PLANT_LIFT, hash * 0x2C1B3C6Du + 0x297A2D39u, now);
}


void ShaderFX::Tiberium_Cell(Coord const & cell_center, int species, float richness, unsigned hash)
{
	namespace LT = ShaderFxLook::Tib;
	if (TacticalMap == nullptr || !GpuCfx_Recording()) {
		return;
	}
	Frame_Counters();
	if (richness <= 0.0f) {
		return;
	}
	static unsigned tib_serial = 0;
	static bool tib_fog = false;
	static float tib_haze_k = 0.0f;
	static float tib_res = 1.0f;
	static int tib_res_h = -1;
	static float tib_spark_light = 0.0f;
	static float tib_now = 0.0f;
	if (tib_serial != _Serial) {
		tib_serial = _Serial;
		tib_fog = (Scen != nullptr && Scen->Special.IsFogOfWar);
		tib_haze_k = Dev_Look(DEVLOOK_HAZE);
		int const screen_h = (TacticalScreenRect.Height > 0) ? TacticalScreenRect.Height : TacticalRect.Height;
		if (screen_h != tib_res_h) {
			tib_res_h = screen_h;
			tib_res = std::clamp(std::pow(static_cast<float>(tib_res_h) / 1080.0f, LT::MOTE_RES_EXP), LT::MOTE_RES_MIN, LT::MOTE_RES_MAX);
		}
		tib_spark_light = Tiberium_Spark_Light();
		tib_now = Clock();
	}
	// Live motes only where the field is seen now (none under fog or shroud).
	if (tib_fog && Map.Is_Fogged_Apparent(cell_center)) {
		return;
	}
	species = std::clamp(species, 0, 2);
	float const now = tib_now;
	if (tib_haze_k > 0.0f) {
		// Field haze (L4): one patch per 2 x 2 cells, from the cell at its even corner.
		namespace LH = ShaderFxLook::Heat;
		Cell const cell = cell_center.As_Cell();
		if ((cell.X & 1) == 0 && (cell.Y & 1) == 0) {
			Coord at = cell_center;
			at.X += CELL_LEPTON / 2;
			at.Y += CELL_LEPTON / 2;
			float const px = (LH::TIB_HAZE_PX + (LH::TIB_HAZE_RICH_PX - LH::TIB_HAZE_PX) * std::clamp(richness, 0.0f, 1.0f)) * tib_haze_k;
			Haze_Shimmer(at, LH::TIB_HAZE_RX, LH::TIB_HAZE_RY, px, hash, true);
		}
	}
	if (_Motes < LT::MAX_MOTES) {
		float const expected = LT::MOTE_PER_CELL * richness;
		int count = static_cast<int>(expected) + (ShaderFX::Hash(hash, 1u) < expected - std::floor(expected) ? 1 : 0);
		count = std::min(count, LT::MOTE_MAX_PER_CELL);
		float const res = tib_res;
		for (int m = 0; m < count && _Motes < LT::MAX_MOTES; m++) {
			float const h1 = ShaderFX::Hash(hash, 10u + static_cast<unsigned>(m));
			float const h2 = ShaderFX::Hash(hash, 20u + static_cast<unsigned>(m));
			float const h3 = ShaderFX::Hash(hash, 30u + static_cast<unsigned>(m));
			float const period = LT::MOTE_PERIOD_S + 2.0f * h3;
			float const phase = now / period + h1;
			float const t = phase - std::floor(phase);
			// A new spot each cycle (stable within the cycle): the cycle number feeds the hash.
			unsigned const cycle = static_cast<unsigned>(static_cast<int>(std::floor(phase)));
			float const ox = (ShaderFX::Hash(hash ^ cycle * 0x9E3779B9u, 40u + static_cast<unsigned>(m)) - 0.5f) * 2.0f * LT::MOTE_SPREAD;
			float const oy = (ShaderFX::Hash(hash ^ cycle * 0x85EBCA6Bu, 50u + static_cast<unsigned>(m)) - 0.5f) * 2.0f * LT::MOTE_SPREAD;
			Coord at = cell_center;
			at.X += static_cast<int>(ox);
			at.Y += static_cast<int>(oy);
			at.Z += static_cast<int>(LT::MOTE_RISE * t + 8.0f);
			float x, y;
			Project(at, x, y);
			GpuCfxShape s;
			s.List = GPU_CFX_LIGHT;
			s.Blend = GPU_CFX_SCREEN;
			s.Kind = GPU_CFX_MOTE;
			s.Seed = h2;
			s.Time = now;
			s.R = LT::SPECIES_RGB[species][0];
			s.G = LT::SPECIES_RGB[species][1];
			s.B = LT::SPECIES_RGB[species][2];
			s.A = LT::MOTE_A * std::sin(3.14159265f * t) * (0.6f + 0.4f * richness);
			s.P[0] = LT::MOTE_TWINKLE;
			s.P[1] = LT::MOTE_TWINKLE_RATE;
			float const rad = LT::MOTE_PX * res * (0.8f + 0.5f * h2);
			Cell const mote_cell = at.As_Cell();
			bool const under_bridge = Map.In_Radar(mote_cell) && Map[mote_cell].IsUnderBridge
				&& at.Z < (Map[mote_cell].Height + BRIDGE_CELL_HEIGHT) * LEVEL_LEPTON_H;
			Coord ground_at = at;
			ground_at.Z = Map.Get_Height_GL(at);
			GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad, Ground_Depth(ground_at, under_bridge ? 1.0f : 2.15f));
			_Motes++;
		}
	}
	if (tib_spark_light > 0.0f && _Sparks < LT::MAX_SPARKS) {
		float const spark = LT::SPARK_CHANCE * std::pow(std::clamp(richness, 0.0f, 1.0f), LT::SPARK_GROWTH_EXP) * tib_spark_light;
		Tiberium_Spark(cell_center, species, spark, LT::SPARK_LIFT, hash * 0x85EBCA6Bu + 0xC2B2AE35u, now);
	}
}


// Does this particle type only ever appear as another type's NextParticle (its cloud already stands when it
// appears)? A type a particle system holds is also spawned fresh, so it is not.
static bool Gas_Follows_Another(ParticleTypeClass const * type)
{
	int index = -1;
	for (int i = 0; i < ParticleTypes.Count(); i++) {
		if (ParticleTypes[i] == type) {
			index = i;
			break;
		}
	}
	if (index < 0) {
		return false;
	}
	for (int i = 0; i < ParticleSystemTypes.Count(); i++) {
		if (ParticleSystemTypes[i] != nullptr && static_cast<int>(ParticleSystemTypes[i]->HoldsWhat) == index) {
			return false;
		}
	}
	for (int i = 0; i < ParticleTypes.Count(); i++) {
		if (ParticleTypes[i] != nullptr && static_cast<int>(ParticleTypes[i]->NextParticle) == index) {
			return true;
		}
	}
	return false;
}


/*
 * Render-only, by particle ID: the field point (absolute world pixels) at a drawn gas particle's centre. It is set
 * where the particle is first drawn and kept while the simulation moves it (GasDrift, sinking, wind), so the pattern
 * travels with its cloud instead of the cloud sliding over a still pattern; clouds that start together share one
 * field. A later stage takes over the field of the particle it replaced, so the chain does not jump between stages.
 */
struct GasAnchor
{
	ParticleTypeClass const * Type;
	Coord Last;
	Point2D World;
	float FieldX;
	float FieldY;
	long Seen;
	long BirthFrame;
	unsigned Seed;
	bool HadPredecessor;
	bool Taken;
};
static std::unordered_map<int, GasAnchor> _GasAnchors;
static long _GasAnchorFrame = -1;
static long const GAS_ANCHOR_KEEP_FRAMES = 45;


static void Gas_Anchors_Clear(void)
{
	_GasAnchors.clear();
	_GasAnchorFrame = -1;
}


static void Gas_Anchor(ParticleClass const & particle, Point2D const & world, float & fx, float & fy, bool & had_pred, long & birth_frame, unsigned & seed)
{
	long const now = static_cast<long>(Frame);
	if (now != _GasAnchorFrame) {
		bool const restarted = now < _GasAnchorFrame;
		_GasAnchorFrame = now;
		for (auto it = _GasAnchors.begin(); it != _GasAnchors.end();) {
			if (restarted || now - it->second.Seen > GAS_ANCHOR_KEEP_FRAMES) {
				it = _GasAnchors.erase(it);
			} else {
				++it;
			}
		}
	}
	int const id = particle.Fetch_ID();
	auto found = _GasAnchors.find(id);
	if (found == _GasAnchors.end()) {
		GasAnchor fresh{ particle.Class, particle.PositionCoord, world, static_cast<float>(world.X), static_cast<float>(world.Y), now, now, static_cast<unsigned>(id), false, false };
		int index = -1;
		for (int i = 0; i < ParticleTypes.Count(); i++) {
			if (ParticleTypes[i] == particle.Class) {
				index = i;
				break;
			}
		}
		// The particle this one replaced: the nearest just-gone one whose NextParticle it is, at its offset.
		GasAnchor * from = nullptr;
		int best = 129;
		for (auto & entry : _GasAnchors) {
			GasAnchor & e = entry.second;
			if (index < 0 || e.Taken || e.Seen >= now || now - e.Seen > 4 || static_cast<int>(e.Type->NextParticle) != index) {
				continue;
			}
			Point3D const off = e.Type->NextParticleOffset;
			int const d = std::abs(e.Last.X + off.X - particle.PositionCoord.X) + std::abs(e.Last.Y + off.Y - particle.PositionCoord.Y)
				+ std::abs(e.Last.Z + off.Z - particle.PositionCoord.Z);
			if (d < best) {
				best = d;
				from = &e;
			}
		}
		if (from != nullptr) {
			from->Taken = true;
			fresh.HadPredecessor = true;
			fresh.BirthFrame = from->BirthFrame;
			fresh.Seed = from->Seed;
			fresh.FieldX = from->FieldX + static_cast<float>(world.X - from->World.X);
			fresh.FieldY = from->FieldY + static_cast<float>(world.Y - from->World.Y);
		}
		found = _GasAnchors.emplace(id, fresh).first;
	}
	GasAnchor & a = found->second;
	a.Last = particle.PositionCoord;
	a.World = world;
	a.Seen = now;
	fx = a.FieldX;
	fy = a.FieldY;
	had_pred = a.HadPredecessor;
	birth_frame = a.BirthFrame;
	seed = a.Seed;
}


// A continuous strip of the existing cloud field. Each row shares its edge with
// the next so the texture and depth stay continuous through the constriction.
static void Gas_Funnel(GpuCfxShape stream, float x, float top, float bottom, float depth, float roll, float wind, bool uphill)
{
	float const phase = stream.P[2];
	float const clock = stream.Time * 3.6f + phase;
	float const span = bottom - top;
	if (span <= 0.0f) return;

	struct Row { float Left, Right, Y, V, Depth; };
	auto section = [&](float t) {
		float const flow = uphill ? 1.0f - t : t;
		float const wave = clock - flow * 5.2f;
		float const bend = 4.0f * t * (1.0f - t);
		float const centre = x + roll * (1.0f - t) + bend * (4.0f * wind + 3.0f * std::sin(wave));
		float const waist = flow - 0.55f;
		float const width = (uphill ? 10.0f : 13.0f) + 56.0f * waist * waist + 2.2f * std::cos(wave);
		float const y = top + span * t;
		// The shader moves toward negative local Y. Reverse its field on descent.
		return Row{centre - width, centre + width, y, 0.76f - 1.52f * flow,
			depth + CfxDepth::Upright_Offset(y - top)};
	};
	constexpr int slices = 6;
	Row a = section(0.0f);
	for (int i = 1; i <= slices; ++i) {
		Row const b = section(float(i) / slices);
		float const xs[4] = {a.Left, a.Right, b.Right, b.Left};
		float const ys[4] = {a.Y, a.Y, b.Y, b.Y};
		float const u[4] = {-1.0f, 1.0f, 1.0f, -1.0f};
		float const v[4] = {a.V, a.V, b.V, b.V};
		float const z[4] = {a.Depth, a.Depth, b.Depth, b.Depth};
		GpuCfx_Quad(stream, xs, ys, u, v, z);
		a = b;
	}
}


/*
 * Modern HD gas cloud (fs_cfx.sc kind 21, G2 + G1 + G3 + G4): soft depth-faded ground miasma skirt,
 * dark light-absorbing Viridian core with caustic filaments, refractive heat-haze, sparse motes, and
 * night-adaptive emerald seam glow. Anchors persist across particle stage chains via Gas_Anchor.
 */
static void Gas_Cloud_Hd(
	GpuCfxShape & base,
	ParticleClass const & particle,
	float const (&sun)[3],
	float const (&shade)[3],
	GasLook::Weights w,
	float base_r,
	float base_g,
	float base_b,
	float air_y)
{
	namespace LT = ShaderFxLook::Tib;
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Base_Wind(east, north);
	// Map wind to screen axes: leptons X east, Y south; screen right is +X -Y, screen down is +X +Y at half scale.
	float const wx = east + north;
	float const wy = 0.5f * (east - north);
	bool const fluid = VfxDemo::Plume && particle.Class->BehavesLike == BEHAVIOR_GAS;
	Coord const prev = fluid ? VfxDemo::Gas_Previous(particle.Fetch_ID(), particle.PositionCoord) : particle.PositionCoord;
	float const alpha = fluid ? RenderInterp::Alpha() : 1.0f;
	Coord const at = fluid ? Lerp(prev, particle.PositionCoord, alpha) : particle.PositionCoord;
	Coord ground_at = at;
	ground_at.Z = Map.Get_Height_GL(at);
	Cell const cell = at.As_Cell();
	bool const on_bridge = Map.In_Radar(cell) && Map[cell].IsUnderBridge && at.Z >= ground_at.Z + BRIDGE_LEPTON_HEIGHT / 2;
	if (on_bridge) {
		ground_at.Z += BRIDGE_LEPTON_HEIGHT;
	}
	float gx = 0.0f;
	float gy = 0.0f;
	VfxDemo::GasSpill spill{};
	bool const spilling = fluid && VfxDemo::Gas_Spill(particle.Fetch_ID(), alpha, spill);
	// A descending skirt pools below the lip. On ascent the lighter core leads instead.
	bool const uphill = spill.Front > spill.Tail;
	float const skirt = std::min(spill.Front, spill.Tail);
	float const body = std::max(spill.Front, spill.Tail);
	Project(ground_at, gx, gy);
	if (spilling) {
		// Project planar travel separately so a cliff step never enters the XY interpolation.
		float x0, y0, x1, y1;
		Project(Coord(prev.X, prev.Y, 0), x0, y0);
		Project(Coord(particle.PositionCoord.X, particle.PositionCoord.Y, 0), x1, y1);
		gx = x0 + (x1 - x0) * alpha;
		gy = y0 + (y1 - y0) * alpha - body;
		ground_at.Z = Tactical::Pixel_To_Z_Lepton(int(body + 0.5f));
	} else if (fluid && alpha < 1.0f) {
		// Projection rounds to a pixel, so interpolate the projected endpoints too.
		auto foot = [](Coord c) {
			int const z = Map.Get_Height_GL(c);
			Cell const cell = c.As_Cell();
			bool const deck = Map.In_Radar(cell) && Map[cell].IsUnderBridge && c.Z >= z + BRIDGE_LEPTON_HEIGHT / 2;
			c.Z = z + (deck ? BRIDGE_LEPTON_HEIGHT : 0);
			return c;
		};
		float x0, y0, x1, y1;
		Project(foot(prev), x0, y0);
		Project(foot(particle.PositionCoord), x1, y1);
		gx = x0 + (x1 - x0) * alpha;
		gy = y0 + (y1 - y0) * alpha;
	}

	Point2D const world = TacticalMap->Coord_To_Pixel_Absolute(at);
	float fx = 0.0f;
	float fy = 0.0f;
	bool had_pred = false;
	long birth_frame = static_cast<long>(Frame);
	unsigned gas_seed = static_cast<unsigned>(particle.ID);
	Gas_Anchor(particle, world, fx, fy, had_pred, birth_frame, gas_seed);
	(void)air_y;
	float const chain_age = std::clamp(static_cast<float>(static_cast<long>(Frame) - birth_frame) / 18.0f, 0.0f, 1.0f);
	float eased_lift = LT::GAS_HD_CORE_LIFT_PX * (had_pred ? 1.0f : (chain_age * chain_age * (3.0f - 2.0f * chain_age)));
	float rise = 0.0f;
	float roll = 0.0f;
	float spread = 1.0f;
	float jet = 0.0f, jet_x = 0.0f, jet_y = 0.0f;
	float const phase_seed = ShaderFX::Hash(gas_seed, 87u) * 6.2831853f;
	if (VfxDemo::WeatherStudy) {
		bool const weak = particle.Class->BehavesLike == BEHAVIOR_WEAKGAS;
		bool const last = particle.Class->NextParticle == PARTICLE_NONE;
		bool const held = !last && !particle.Class->DeleteOnStateLimit && !Gas_Follows_Another(particle.Class);
		float const ticks = std::max(0.0f, float(VfxDemo::Gas_Age(particle.Fetch_ID())) - float(RenderInterp::Behind()));
		auto ease = [](float x) {
			x = std::clamp(x, 0.0f, 1.0f);
			return x * x * (3.0f - 2.0f * x);
		};
		// A GasCloud1 released directly and one inheriting a mouth puff share the same type.
		if (held) {
			float const growth = had_pred ? 1.0f : ease(ticks / (weak ? 9.0f : 7.0f));
			w.FloorAlpha = weak ? 0.72f * growth : 0.45f + 0.55f * growth;
			w.FloorScale = 0.60f + 0.40f * growth;
			w.CoreAlpha = (weak ? 0.34f : 0.82f) * (had_pred ? 1.0f : ease(ticks / (weak ? 8.0f : 4.0f)));
			w.MoteShare = growth * (weak ? 0.40f : 1.0f);
			w.Shimmer = growth * (weak ? 0.45f : 1.0f);
			if (!had_pred && !weak && !fluid) {
				float const speed = 0.8f + 0.4f * ShaderFX::Hash(gas_seed, 15u);
				rise = ease(ticks * speed / 8.0f) * (1.0f - ease((ticks * speed - 8.0f) / 24.0f));
				spread += 0.24f * rise;
			}
		}
		float const phase = ShaderFX::Hash(gas_seed, 31u) * 6.2831853f;
		roll = std::sin(base.Time * 1.9f + phase) * (2.0f + 4.0f * rise);
		eased_lift = LT::GAS_HD_CORE_LIFT_PX * (had_pred || last ? 1.0f : ease(ticks / (held ? 8.0f : 18.0f)));
		eased_lift += rise * (14.0f + 16.0f * ShaderFX::Hash(gas_seed, 73u));
		if (weak) eased_lift *= 0.60f;
		w.Shimmer *= 0.47f;
		base_r *= 0.90f + rise * 0.46f;
		base_g *= 1.05f + rise * 0.18f;
		base_b *= 1.16f;
		if (fluid) {
			float const heat = ShaderFX::Hash(gas_seed, 52u);
			float const lag = 0.25f + 2.8f * ShaderFX::Hash(gas_seed, 17u);
			float const local = std::max(0.0f, ticks - lag);
			bool const released = held && !had_pred;
			float const fill = released ? ease(local / (4.0f + 5.0f * heat)) : 1.0f;
			float const surge = released ? ease(local / (6.0f + 6.0f * heat)) : 0.0f;
			float const sink = 1.0f - ease((local - 10.0f) / (23.0f + 14.0f * heat));
			rise = surge * sink;
			float const impulse = std::max(0.0f, ticks - 0.26f * lag);
			jet = released ? ease(impulse / 1.8f) * (1.0f - ease((impulse - 1.8f) / (6.0f + 4.0f * heat))) : 0.0f;
			float const reach = (16.0f + 22.0f * heat) * (1.0f - std::exp(-impulse * 0.50f));
			jet_x = std::cos(phase_seed) * reach;
			jet_y = std::sin(phase_seed) * reach * 0.43f;
			if (held) {
				w.FloorAlpha = 0.48f + 0.36f * fill;
				w.FloorScale = 0.52f + 0.48f * fill + 0.08f * jet;
				w.CoreAlpha = fill * 0.88f;
				w.Shimmer = 0.20f * fill + 0.34f * jet;
				w.MoteShare = fill;
			}
			float const swell = std::sin(base.Time * (0.83f + heat * 0.45f) + phase_seed);
			float const age_lift = released ? fill : (had_pred || last ? 1.0f : ease(ticks / 15.0f));
			eased_lift = age_lift * (9.0f + 2.4f * swell) + rise * (18.0f + 27.0f * heat);
			roll = jet_x * jet * 0.60f + wx * (rise * 7.0f + 2.8f * swell) + 2.1f * std::cos(phase_seed + base.Time * 1.47f);
			spread = 1.08f + 0.18f * rise + 0.045f * swell;
		}
	}

	// Sample airborne depth while crossing a ledge. Ground_Depth would snap back to the tile.
	auto gas_depth = [&](float height, float bias) {
		if (spilling) return -height - bias;
		return on_bridge ? Depth(ground_at, bias) : Ground_Depth(ground_at, bias);
	};
	float const gap = body - skirt;
	float const reach = std::clamp(gap / 30.0f, 0.0f, 1.0f);
	float const funnel = reach * reach * (3.0f - 2.0f * reach);
	float const moving = std::min(spill.Speed / (uphill ? 4.8f : 6.5f), 1.0f);
	float const pinch = funnel * moving;
	float const seed_wind = std::atan2(wy, wx) / 6.2831853f + 0.5f;
	float const sun_ang = std::atan2(sun[1], sun[0]);
	float const now = base.Time;

	bool const in_fluid = fluid && VfxDemo::Gas_In_Fluid(particle.Fetch_ID());
	if (fluid && VfxDemo::FluidSim) {
		float sun_vx = -0.60f, sun_vy = -0.25f, sun_vz = 0.76f;
		GpuSunState gsun{};
		if (GpuSprite_Get_Sun(gsun)) {
			float const g0 = gsun.Ground[0];
			float const g1 = gsun.Ground[1];
			float const g2 = gsun.Ground[2];
			sun_vx = (g0 - g1) * 0.70710678f;
			sun_vy = (-g0 - g1) * 0.70710678f;
			sun_vz = g2;
		} else {
			float up_y = 0.866f, up_z = 0.5f;
			IsoView::View_Up(up_y, up_z);
			float const g0 = sun[0];
			float const g1 = -sun[1] * up_z + sun[2] * up_y;
			float const g2 = sun[1] * up_y + sun[2] * up_z;
			sun_vx = (g0 - g1) * 0.70710678f;
			sun_vy = (-g0 - g1) * 0.70710678f;
			sun_vz = g2;
		}
		VfxDemo::Set_Chem_Look(sun_vx, sun_vy, sun_vz, shade[0], shade[1], shade[2], base_r, base_g, base_b, w.Darkness);
	}

	// Layer 0: ground-hugging miasma skirt with night-adaptive emerald ground seam (GPU_CFX_LIGHT for s_cfxDepth soft fade).
	if (!in_fluid && w.FloorAlpha > 0.01f) {
		GpuCfxShape fl = base;
		fl.List = GPU_CFX_LIGHT;
		fl.Blend = GPU_CFX_ALPHA;
		fl.Kind = GPU_CFX_GAS_HD;
		fl.Upright = false;
		fl.Seed = seed_wind;
		fl.Age = w.Erosion;
		fl.R = base_r * shade[0];
		fl.G = base_g * shade[1];
		fl.B = base_b * shade[2];
		float const pool = uphill ? 1.0f - 0.28f * funnel : 1.0f + 0.12f * funnel - 0.76f * pinch;
		fl.A = LT::GAS_HD_FLOOR_A * w.FloorAlpha * (1.0f - (uphill ? 0.12f * funnel : 0.30f * pinch));
		float const frx = LT::GAS_HD_FLOOR_RX_PX * w.FloorScale * pool;
		float const fry = LT::GAS_HD_FLOOR_RY_PX * w.FloorScale * (1.0f - 0.27f * funnel);
		fl.P[0] = frx;
		fl.P[1] = w.Darkness + (fluid ? 4.0f : 0.0f);
		fl.P[2] = fluid ? phase_seed : fx;
		fl.P[3] = sun_ang;
		fl.P[4] = fluid ? jet : fy;
		float const fz = gas_depth(skirt, LT::GAS_HD_FLOOR_DEPTH_BIAS);
		GpuCfx_Box(fl, gx + 0.5f, gy + gap + 0.5f - LT::GAS_HD_FLOOR_LIFT_PX, frx, fry, fz);
	}

	// Layer 1: dark light-absorbing Viridian core and rising caustic filaments.
	if (!in_fluid && (w.CoreAlpha > 0.01f || jet > 0.005f)) {
		GpuCfxShape core = base;
		core.List = GPU_CFX_LIGHT;
		core.Blend = GPU_CFX_ALPHA;
		core.Kind = GPU_CFX_GAS_HD;
		core.Upright = true;
		core.Seed = seed_wind;
		core.Age = w.Erosion;
		core.R = base_r * shade[0];
		core.G = base_g * shade[1];
		core.B = base_b * shade[2];
		core.A = LT::GAS_HD_CORE_A * w.CoreAlpha;
		float const crown = uphill ? 1.0f - 0.23f * funnel - 0.38f * pinch : 1.0f - 0.25f * funnel;
		float const crx = LT::GAS_HD_CORE_RX_PX * (0.85f + 0.15f * w.FloorScale) * spread * crown;
		float const cry = LT::GAS_HD_CORE_RY_PX * (0.85f + 0.15f * w.FloorScale) * (1.0f + rise * 0.62f) * (1.0f - 0.28f * funnel);
		core.P[0] = crx;
		core.P[1] = (fluid ? 6.0f : 2.0f) + w.Darkness;
		core.P[2] = fluid ? phase_seed : fx;
		core.P[3] = sun_ang;
		core.P[4] = fluid ? rise : fy - eased_lift;
		float const cy = gy - eased_lift;
		float const cz = gas_depth(body, LT::GAS_HD_CORE_DEPTH_BIAS)
			+ CfxDepth::Upright_Offset(cy - gy);
		if (funnel > 0.01f && w.CoreAlpha > 0.01f) {
			GpuCfxShape stream = core;
			stream.A *= funnel * (uphill ? 0.76f : 0.95f);
			Gas_Funnel(stream, gx + 0.5f, cy, gy + gap, cz, roll, wx, uphill);
		}
		core.A *= 1.0f - (uphill ? 0.42f : 0.20f) * funnel;
		if (w.CoreAlpha > 0.01f) GpuCfx_Box(core, gx + roll + 0.5f, cy + 0.5f, crx, cry, cz);
		if (fluid && jet > 0.005f) {
			GpuCfxShape spray = core;
			spray.P[1] = 8.0f + w.Darkness;
			spray.P[4] = jet;
			spray.R *= 1.18f;
			spray.G *= 0.84f;
			spray.B *= 1.30f;
			spray.A = 0.48f * jet;
			float const radius = 8.0f + 0.30f * (std::abs(jet_x) + 2.0f * std::abs(jet_y)) + 5.0f * jet;
			GpuCfx_Box(spray, gx + jet_x, gy + jet_y - 22.0f * jet, radius, radius * 1.45f, cz);
		}
	}

	// Layer 2: G1 refractive heat-haze over active gas, skipped near shroud edges.
	if (w.Shimmer > 0.05f) {
		int const safe = static_cast<int>(ShaderFxLook::Heat::SAFE_LEPTONS);
		if (Visible(Coord(ground_at.X + safe, ground_at.Y, ground_at.Z))
			&& Visible(Coord(ground_at.X - safe, ground_at.Y, ground_at.Z))
			&& Visible(Coord(ground_at.X, ground_at.Y + safe, ground_at.Z))
			&& Visible(Coord(ground_at.X, ground_at.Y - safe, ground_at.Z))) {
			Haze_Shimmer(ground_at, LT::GAS_HD_SHIMMER_RX, LT::GAS_HD_SHIMMER_RY,
				LT::GAS_HD_SHIMMER_PX * w.Shimmer, gas_seed, true);
		}
	}

	// Layer 3: G1 sparse drifting aerosol motes.
	if (w.MoteShare > 0.05f && _Motes < LT::MAX_MOTES) {
		unsigned const pid = gas_seed;
		int const mote_count = (w.MoteShare > 0.55f) ? 2 : 1;
		float const mr = base_r * 0.35f + 0.72f * 0.65f;
		float const mg = base_g * 0.35f + 1.00f * 0.65f;
		float const mb = base_b * 0.35f + 0.42f * 0.65f;
		float const mz = gas_depth(body, 20.0f);
		for (int m = 0; m < mote_count && _Motes < LT::MAX_MOTES; ++m) {
			float const h1 = ShaderFX::Hash(pid, 101u + static_cast<unsigned>(m));
			float const h2 = ShaderFX::Hash(pid, 113u + static_cast<unsigned>(m));
			float const h3 = ShaderFX::Hash(pid, 127u + static_cast<unsigned>(m));
			float const period = LT::GAS_HD_MOTE_PERIOD_S * (0.85f + 0.4f * h3);
			float const phase = now / period + h1;
			float const mt = phase - std::floor(phase);
			unsigned const cycle = static_cast<unsigned>(static_cast<int>(std::floor(phase)));
			float const ox = (ShaderFX::Hash(pid ^ cycle * 0x9E3779B9u, 131u + static_cast<unsigned>(m)) - 0.5f) * 180.0f;
			float const oy = (ShaderFX::Hash(pid ^ cycle * 0x85EBCA6Bu, 149u + static_cast<unsigned>(m)) - 0.5f) * 180.0f;
			Coord mp = ground_at;
			mp.X += static_cast<int>(ox + east * 36.0f * mt);
			mp.Y += static_cast<int>(oy - north * 36.0f * mt);
			mp.Z += static_cast<int>(16.0f + LT::GAS_HD_MOTE_RISE * mt);
			float mx = 0.0f;
			float my = 0.0f;
			Project(mp, mx, my);
			GpuCfxShape ms;
			ms.List = GPU_CFX_LIGHT;
			ms.Blend = GPU_CFX_SCREEN;
			ms.Kind = GPU_CFX_MOTE;
			ms.Seed = h2;
			ms.Time = now;
			ms.R = mr;
			ms.G = mg;
			ms.B = mb;
			ms.A = LT::GAS_HD_MOTE_A * w.MoteShare * std::sin(3.14159265f * mt);
			ms.P[0] = 0.25f;
			ms.P[1] = 0.6f;
			float const mrad = LT::GAS_HD_MOTE_PX * (0.8f + 0.5f * h2);
			GpuCfx_Box(ms, mx + 0.5f, my + 0.5f, mrad, mrad, mz);
			_Motes++;
		}
	}
}


bool ShaderFX::Nozzle_Points(UnitClass const & unit, Coord (&out)[2])
{
	return Nozzle_Points_Of(unit, out);
}


void ShaderFX::Bench_Nozzle(float forward, float side, float up)
{
	_NozzleForward = forward;
	_NozzleSide = side;
	_NozzleUp = up;
}


bool ShaderFX::Particle_Cloud(ParticleClass const & particle)
{
	namespace LT = ShaderFxLook::Tib;
	if (TacticalMap == nullptr || particle.Class == nullptr || !GpuCfx_Recording()) {
		return false;
	}
	int const behaves = static_cast<int>(particle.Class->BehavesLike);
	bool const gas = (behaves == BEHAVIOR_GAS || behaves == BEHAVIOR_WEAKGAS);
	bool const smoke = (behaves == BEHAVIOR_SMOKE);
	if (behaves == BEHAVIOR_FIRE) {
		if (particle.Class->Warhead != nullptr && particle.Class->Warhead->IsFire) {
			// True fire particles get heat shimmer and twin-nozzle / jet-stream rendering.
			namespace LH = ShaderFxLook::Heat;
			Frame_Counters();
			Shimmer(particle.PositionCoord, LH::FIRE_LIFT_PX,
				LH::FIRE_RX, LH::FIRE_RY, LH::FIRE_PX, static_cast<unsigned>(particle.ID));
			return Flame_Particle(particle);
		}
		return Chem_Stream_Particle(particle);
	}
	if (!gas && !smoke) {
		return false;
	}
	Frame_Counters();
	if (_Clouds >= LT::MAX_CLOUDS) {
		return false;		// Over budget: the sprite is drawn as before.
	}
	Coord const at = particle.PositionCoord;
	if (!Visible(at)) {
		return true;
	}
	int const max_ec = std::max(particle.Class->MaxEC, 1);
	float const left = std::clamp(static_cast<float>(particle.RemainingEC) / static_cast<float>(max_ec), 0.0f, 1.0f);
	float const age = 1.0f - left;
	float x, y;
	Project(at, x, y);
	GpuCfxShape s;
	s.List = GPU_CFX_WORLD;
	s.Blend = GPU_CFX_ALPHA;
	s.Seed = ShaderFX::Hash(static_cast<unsigned>(particle.ID), 13u);
	s.Age = age;
	s.Time = Clock();
	if (gas) {
		// Covers the cell the particle damages, for as long as the particle lives; never fainter
		// than GAS_A_MIN_ACTIVE while it can still do damage.
		float r = LT::GAS_R, g = LT::GAS_G, b = LT::GAS_B;
		if (particle.Class->ColorList.Count() > 0) {
			RGBClass const c = particle.Class->ColorList[0];
			if (c.Get_Red() + c.Get_Green() + c.Get_Blue() > 30) {
				r = c.Get_Red() / 255.0f;
				g = c.Get_Green() / 255.0f;
				b = c.Get_Blue() / 255.0f;
			}
		}
		bool const active = particle.Class->Damage != 0 && particle.StateAI <= static_cast<char>(particle.Class->FinalDamageState);
		bool const hd = SpriteFx_Active();
		if (hd) {
			float tint[3];
			float shade[3];
			IonStormClass::Render_Night_Tint(tint);
			NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, shade);
			float const night_luma = NightShade::Luma(shade);
			bool const first_stage = !Gas_Follows_Another(particle.Class) && particle.Class->NextParticle != PARTICLE_NONE;
			bool const last_stage = particle.Class->NextParticle == PARTICLE_NONE;
			// RemainingEC can start above MaxEC and stay there for the entire formation animation.
			float const stage = static_cast<float>(particle.StateAI) / std::max(1, static_cast<int>(particle.Class->EndStateAI));
			float const growth = particle.Class->DeleteOnStateLimit ? std::max(age, stage) : age;
			float eff_left = last_stage ? std::min(left, std::max(0.0f, 1.0f - stage)) : left;
			if (VfxDemo::Plume && last_stage && behaves == BEHAVIOR_GAS) {
				float const period = float(std::max(1, int(particle.Class->StateAIAdvance) + (particle.Fetch_ID() & 1)));
				float const age_ticks = std::max(0.0f, float(VfxDemo::Gas_Age(particle.Fetch_ID())) - float(RenderInterp::Behind()));
				float const life = std::max(1.0f, period * float(particle.Class->EndStateAI) - period + 1.0f);
				eff_left = std::clamp(std::min(left, 1.0f - age_ticks / life), 0.0f, 1.0f);
			}
			GasLook::Weights const w = GasLook::Evaluate(first_stage, last_stage, active, behaves == BEHAVIOR_WEAKGAS, growth, eff_left, night_luma);
			s.R = r;
			s.G = g;
			s.B = b;
			Soil_Light(s);
			float const sun[3] = { s.P[0], s.P[1], s.P[3] };
			Gas_Cloud_Hd(s, particle, sun, shade, w, r, g, b, y);
			_Clouds++;
			return true;
		}
		float fade = std::min(1.0f, age / 0.12f) * std::min(1.0f, left / 0.35f);
		if (active) {
			fade = std::max(fade, LT::GAS_A_MIN_ACTIVE / LT::GAS_A);
		}
		s.Kind = GPU_CFX_GAS;
		s.R = r;
		s.G = g;
		s.B = b;
		s.A = LT::GAS_A * fade * (behaves == BEHAVIOR_WEAKGAS ? 0.7f : 1.0f);
		Soil_Light(s);
		float const sun[3] = { s.P[0], s.P[1], s.P[3] };
		s.P[0] = LT::GAS_HALF_W_PX;
		s.P[1] = sun[0];
		s.P[2] = 1.0f;
		s.P[3] = sun[1];
		s.P[4] = sun[2];
		// The billows stand on the cell: the quad's middle is a third of its half width above the ground.
		GpuCfx_Box(s, x + 0.5f, y + 0.5f - LT::GAS_HALF_W_PX / 3.0f, LT::GAS_HALF_W_PX, LT::GAS_HALF_W_PX * 0.9f, Depth(at, 30.0f));
	} else {
		float const grow = 1.0f - left * left;
		float const rad = LT::SMOKE_R0_PX + (LT::SMOKE_R1_PX - LT::SMOKE_R0_PX) * grow;
		float const grey = LT::SMOKE_GREY * (0.9f + 0.2f * s.Seed);
		s.Kind = GPU_CFX_PUFF;
		s.R = grey;
		s.G = grey;
		s.B = grey * 1.03f;
		s.A = LT::SMOKE_A * std::min(1.0f, age / 0.1f) * left;
		s.P[0] = rad;
		s.P[2] = ShaderFxLook::Impact::PUFF_TURBULENCE;
		// Particles are drawn this high above their point (ParticleClass::Draw_It height_offset).
		float const origin_y = y;
		y -= 15.0f + static_cast<float>(Tactical::Z_Lepton_To_Pixel(particle.Height));
		int const smoke_cover = Structure_Cover(at, nullptr, rad + 8.0f);
		float const sz = Depth(at, BuildingCover::Effective_Bias(30.0f, smoke_cover, 4.0f));
		if (smoke_cover > 0) {
			float z_top = 0.0f, z_bot = 0.0f;
			BuildingCover::Blast_Box_Depths(origin_y, y + 0.5f, rad * 0.85f, sz, z_top, z_bot);
			GpuCfx_Box_Depths(s, x + 0.5f, y + 0.5f, rad, rad * 0.85f, z_top, z_bot);
		} else {
			GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.85f, sz);
		}
	}
	_Clouds++;
	return true;
}


void ShaderFX::Nuke_Detonation(Coord const & center, int radius_cells, int detonate_frame)
{
	int const clamped_r = std::clamp(radius_cells, 2, 30);
	for (int i = 0; i < LNK::NUKE_SLOTS; i++) {
		NukeEvent & existing = _NukeEvents[i];
		if (existing.Used && existing.DetonateFrame == detonate_frame
			&& std::abs(existing.At.X - center.X) < 64 && std::abs(existing.At.Y - center.Y) < 64) {
			existing.RadiusCells = clamped_r;
			return;
		}
	}
	NukeEvent & e = _NukeEvents[_NukeEventHead];
	_NukeEventHead = (_NukeEventHead + 1) % LNK::NUKE_SLOTS;
	e.Used = true;
	e.At = center;
	e.RadiusCells = clamped_r;
	e.DetonateFrame = detonate_frame;
	e.Seed = static_cast<unsigned>(center.X) * 73856093u ^ static_cast<unsigned>(center.Y) * 19349663u ^ static_cast<unsigned>(detonate_frame) * 83492791u;
	if (TacticalMap != nullptr && Visible(center)) {
		GpuGrass_Stamp_Burrow(center.X, center.Y, std::min(9.0f, static_cast<float>(clamped_r) * 0.72f));
		if (VfxDemo::WaterSim) {
			int gz = center.Z;
			if (Water_Surface_At(center, &gz, true)) {
				VfxDemo::WaterImpactDesc desc{};
				desc.SourceKey = (10ULL << 56) | static_cast<uint64_t>(e.Seed);
				desc.WX = static_cast<float>(center.X);
				desc.WY = static_cast<float>(center.Y);
				desc.WZ = static_cast<float>(gz);
				desc.VelZ = -1400.0f;
				desc.HasVelocity = true;
				desc.Regime = VfxDemo::WATER_IMP_HEAVY;
				desc.Strength = 2.15f;
				desc.FootprintLep = 110.0f;
				desc.AllowMerge = true;
				VfxDemo::Record_Water_Impact_Ex(desc);
			}
		}
	}
}


void ShaderFX::Nuke_Clear(void)
{
	for (int i = 0; i < LNK::NUKE_SLOTS; i++) {
		_NukeEvents[i].Used = false;
	}
	_NukeEventHead = 0;
}


void ShaderFX::Liquid_Tiberium_Detonation(Coord const & center, int radius_cells, int detonate_frame)
{
	int const clamped_r = std::clamp(radius_cells, 2, 30);
	for (int i = 0; i < LLT::SLOTS; i++) {
		LiqTibEvent & existing = _LiqTibEvents[i];
		if (existing.Used && existing.DetonateFrame == detonate_frame
			&& std::abs(existing.At.X - center.X) < 64 && std::abs(existing.At.Y - center.Y) < 64) {
			existing.RadiusCells = clamped_r;
			return;
		}
	}
	LiqTibEvent & e = _LiqTibEvents[_LiqTibEventHead];
	_LiqTibEventHead = (_LiqTibEventHead + 1) % LLT::SLOTS;
	e.Used = true;
	e.At = center;
	e.RadiusCells = clamped_r;
	e.DetonateFrame = detonate_frame;
	e.Seed = static_cast<unsigned>(center.X) * 73856093u ^ static_cast<unsigned>(center.Y) * 19349663u ^ static_cast<unsigned>(detonate_frame) * 2654435761u;
	if (TacticalMap != nullptr && Visible(center)) {
		GpuGrass_Stamp_Burrow(center.X, center.Y, std::min(9.5f, static_cast<float>(clamped_r) * 0.75f));
		if (VfxDemo::WaterSim) {
			int gz = center.Z;
			if (Water_Surface_At(center, &gz, true)) {
				VfxDemo::WaterImpactDesc desc{};
				desc.SourceKey = (11ULL << 56) | static_cast<uint64_t>(e.Seed);
				desc.WX = static_cast<float>(center.X);
				desc.WY = static_cast<float>(center.Y);
				desc.WZ = static_cast<float>(gz);
				desc.VelZ = -1400.0f;
				desc.HasVelocity = true;
				desc.Regime = VfxDemo::WATER_IMP_HEAVY;
				desc.Strength = 2.15f;
				desc.FootprintLep = 110.0f;
				desc.AllowMerge = true;
				VfxDemo::Record_Water_Impact_Ex(desc);
			}
		}
	}
}


void ShaderFX::Liquid_Tiberium_Clear(void)
{
	for (int i = 0; i < LLT::SLOTS; i++) {
		_LiqTibEvents[i].Used = false;
	}
	_LiqTibEventHead = 0;
	for (int i = 0; i < STORAGE_RUPTURE_SLOTS; i++) {
		_StorageRuptures[i].Used = false;
	}
	_StorageRuptureHead = 0;
}


void ShaderFX::Tiberium_Storage_Rupture(Coord const & center, int total_amount, int blue_amount, int capacity, bool is_silo, bool is_refinery)
{
	if (TacticalMap == nullptr || total_amount <= 0) {
		return;
	}
	LiqTibFxMath::StorageRupturePlan const plan = LiqTibFxMath::Evaluate_Storage_Rupture(
		total_amount, blue_amount, capacity, is_silo, is_refinery);
	if (!plan.Active) {
		return;
	}
	StorageRuptureEvent & e = _StorageRuptures[_StorageRuptureHead];
	_StorageRuptureHead = (_StorageRuptureHead + 1) % STORAGE_RUPTURE_SLOTS;
	e.Used = true;
	e.At = center;
	e.StartFrame = static_cast<int>(Frame);
	e.Seed = static_cast<unsigned>(center.X) * 73856093u ^ static_cast<unsigned>(center.Y) * 19349663u ^ static_cast<unsigned>(Frame) * 2654435761u;
	e.Plan = plan;
}
