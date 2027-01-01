/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * Standing structure effects (structfx.h). Render only: reads the structures (the harvesters unloading at a refinery, a war
 * factory's production) while a frame is recorded and hands plain shapes to gpucfx.h and gpulight.h.
 */

#include "always.h"

#include "structfx.h"
#include "structfxmath.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "accessoptions.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "foundryart.h"
#include "foundrylogic.h"
#include "building3d.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "edgescenery.h"
#include "gameclock.h"
#include "globals.h"
#include "gpucfx.h"
#include "goptions.h"
#include "gpulight.h"
#include "gpumesh.h"
#include "gpupost.h"
#include "house.h"
#include "lampdustmath.h"
#include "lamppost.h"
#include "light.h"
#include "meshbuilding.h"
#include "mission.h"
#include "ownbodylight.h"
#include "ion.h"
#include "skyclouds.h"
#include "renderinterp.h"
#include "scenario.h"
#include "session.h"
#include "spawner.h"
#include "spritefx.h"
#include "shapeset.h"
#include "tactical.h"
#include "terrain.h"
#include "terrainlight.h"
#include "terrtype.h"
#include "unit.h"
#include "vehicle3d.h"
#include "viewdiag.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>


namespace {

namespace SM = StructFxMath;

struct Settling
{
	int Id = 0;					// The structure's ID.
	int Slot = 0;				// Its animation slot holding the upgrade.
	double Start = 0.0;			// RenderInterp::Game_Seconds when it was installed.
	double SeenStart = 0.0;		// RenderInterp::Wall_Seconds when it was installed.
	bool Connected = false;
	double ConnectGame = 0.0;
	double ConnectSeen = 0.0;
	bool HasSeam = false;
	float SeamDx = 0.0f;
	float SeamDy = -6.0f;
	float SpanPx = 6.0f;
	float ZOffset = -18.0f;
	unsigned Seed = 0;
};

std::vector<Settling> _Settling;
int _DropLook = SM::DROP_LOOK_DEFAULT;	// StructFX::Set_Drop_Look (bench runs only; play keeps the default).
bool _DropTrace = false;

bool Drop_Reached(float t, float dur)
{
	return(t >= dur - 1.0e-4f);
}

void Latch_Connected(Settling & s, double game_now, double seen_now, float dur)
{
	if (!s.Connected) {
		s.Connected = true;
		s.ConnectGame = std::min(game_now, s.Start + static_cast<double>(dur));
		s.ConnectSeen = seen_now;
	}
}

struct VentSpot
{
	BuildingClass const * Building = nullptr;
	SM::VentSet const * Set = nullptr;
	SM::VentSet const * Dump = nullptr;	// The refinery's stack that steams while a harvester unloads.
	Coord At;					// The structure's render coordinate.
	float X = 0.0f, Y = 0.0f;	// Its view pixel.
	float H = 0.0f;				// Its height in pixels (the depth's lift, as the body is drawn with).
	float Light[3] = { 1.0f, 1.0f, 1.0f };	// What the structure's art is multiplied by there.
	unsigned Seed = 0;
};

std::vector<VentSpot> _Spots;

// The shader flame of a refinery as it follows the art's frames, and its steam while a harvester unloads; or a war
// factory's steam while it produces.
struct RefineryTrack
{
	int Id = 0;
	float Clock = -1.0f;		// Game seconds of the last update.
	float Dx = 0.0f;			// The art frame's rectangle: base centre from the structure's pixel ...
	float Db = 0.0f;			// ... base row ...
	float Half = 0.0f;			// ... half width and height (0: no flame).
	float Height = 0.0f;
	SM::FlameLook Look;			// The flame drawn, in pixels from the structure's pixel (SM::Flame_Look).
	float Dump = 0.0f;			// Steam level 0 .. 1 (SM::Dump_Level): unloading at a refinery, producing at a factory.
	bool Seen = false;			// Updated this frame.
};

std::vector<RefineryTrack> _Refineries;

// The wind the plumes follow: a screen direction (unit) and a level 0 calm .. 1 storm.
struct PlumeWind
{
	float X = 1.0f;
	float Y = 0.0f;
	float Level = 0.0f;
};


// Half its health or less, as the damaged pictures and models have it.
bool Is_Broken(BuildingClass const & b)
{
	return(GpuMeshBuilding::Health_Stage_Index(static_cast<float>(b.HealthRatio)) >= 2);
}


float Strength(void)
{
	return(std::clamp(Dev_Look(DEVLOOK_STRUCTURE_FX), 0.0f, DEVLOOK_MAX));
}


float Hash(unsigned a, unsigned b)
{
	unsigned h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	return(static_cast<float>(h & 0xFFFFFFu) / static_cast<float>(0x1000000));
}


// What the player may see at a point: in the local radar, mapped, not fogged (as collapsefx.cpp).
bool Visible(Coord const & c)
{
	if (TacticalMap == nullptr) {
		return(false);
	}
	Cell const cell = c.As_Cell();
	if (!Map.In_Radar(cell)) {
		return(false);
	}
	if (Debug_Map || Debug_Unshroud) {
		return(true);
	}
	if (MainWindow) {
		if (!EdgeScenery::Is_Uncovered(cell)) {
			return(false);
		}
	}
	if (Scen != nullptr && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(c)) {
		return(false);
	}
	return(true);
}


void Project(Coord const & c, float & x, float & y)
{
	Point2D p(0, 0);
	TacticalMap->Coord_To_Pixel(c, p);
	x = static_cast<float>(p.X);
	y = static_cast<float>(p.Y);
}


// The weather's wind (ion.cpp): its direction on the screen (east is (1, 0.5), north (1, -0.5) on the ground plane) and
// its level, the light wind storm or the storm level (ion storm, heavy rain or snow, dust storm), whichever is stronger.
// Called once per recorded frame (StructFX::Draw).
PlumeWind Wind(void)
{
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	PlumeWind w;
	float const sx = east + north;
	float const sy = 0.5f * (east - north);
	float const len = std::max(std::sqrt(sx * sx + sy * sy), 0.001f);
	w.X = sx / len;
	w.Y = sy / len;
	float const target = std::clamp(std::max({IonStormClass::Render_Wind_Storm(), IonStormClass::Render_Storm_Darkness(), static_cast<float>(IonStormClass::Sim_Wind_Speed()) / 1024.0f}), 0.0f, 1.0f);
	// Smoothed in game time, so a change of the weather swings the plumes over a second or two; a new game or a load starts
	// at the weather's level (the clock runs backwards or jumps).
	static float level = 0.0f;
	static float clock = -1.0f;
	float const now = static_cast<float>(RenderInterp::Game_Seconds());
	if (clock < 0.0f || now < clock || now - clock > 10.0f) {
		level = target;
	} else {
		level = SM::Wind_Follow(level, target, now - clock);
	}
	clock = now;
	w.Level = level;
	return(w);
}


// A structure with a vent that stands finished and is seen; steam also needs it running and not under EMP (the
// refinery's flame follows its art, which decides for itself).
bool Vent_Building(BuildingClass const * b, SM::VentSet const * & set)
{
	set = nullptr;
	if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr) {
		return(false);
	}
	static constexpr SM::VentSet foundry = {
		"GAREFN", SM::VENT_STEAM, 2, {{-33.0f, -18.0f, 2.6f, -133.0f}, {-27.7f, -20.5f, 2.6f, -133.0f}}
	};
	// Stack mouths projected from GAREFN's hull at (-54, -9.1, 51.2) and (-54, -1.9, 51.2).
	static constexpr SM::VentSet mesh_foundry = {
		"GAREFN", SM::VENT_STEAM, 2, {{-32.6f, -18.2f, 2.6f, -41.9f}, {-27.5f, -20.8f, 2.6f, -39.3f}}
	};
	bool const custom = FoundryArt::Select(*b) != nullptr;
	if ((custom || stricmp(b->Class->IniName, "GAREFN") == 0) && Building3D::Stands_In(*b)) {
		set = &mesh_foundry;
	} else {
		set = custom ? &foundry : SM::Vents_For(b->Class->Graphic_Name());
	}
	if (set == nullptr) {
		set = SM::Factory_Vents_For(b->Class->Graphic_Name());
	}
	if (set == nullptr) {
		set = SM::Mesh_Vents_For(b->Class->Graphic_Name());
		if (set != nullptr && !Building3D::Stands_In(*b)) {
			set = nullptr;
		}
	}
	if (set == nullptr || b->BState == BSTATE_CONSTRUCTION || b->Visual_Character() == VISUAL_HIDDEN) {
		return(false);
	}
	if (set->Kind == SM::VENT_STEAM && (b->Lights_Dark() || b->StunDuration > 0)) {
		return(false);
	}
	return(true);
}


void Draw_Sprite_Fixtures(BuildingClass const & b, float now, float strength)
{
	if (!b.IsActive || b.IsInLimbo || !b.Class || b.Strength <= 0 || b.IsRubble || b.BState == BSTATE_CONSTRUCTION) return;
	bool const silo = b.Class->IsSiloDamage;
	RTTIType const type = b.Class->ToBuild;
	if (!silo && type != RTTI_INFANTRYTYPE && type != RTTI_AIRCRAFTTYPE && type != RTTI_UNITTYPE && type != RTTI_BUILDINGTYPE) return;
	if ((Scen && Scen->Special.IsFogOfWar && b.IsFogged)
		|| !Visible(b.Center_Coord())
		|| b.Visual_Character() == VISUAL_HIDDEN
		|| b.Cloak != UNCLOAKED
		|| Building3D::Stands_In(b)) return;
	Coord const at = b.Render_Coord();

	float x, y;
	Project(at, x, y);
	float const depth = 32768.0f - y - float(Tactical::Z_Lepton_To_Pixel(at.Z));
	if (silo) {
		float fill, blue;
		Building3D::Silo_Levels(b, fill, blue);
		if (fill > 0.005f) {
			float const radius = 4.0f + 12.0f * std::sqrt(fill);
			GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, x - 2.5f, y + 16.0f, radius, radius * 0.5f, 2.0f,
				0.14f, 1.0f - 0.27f * blue, 0.22f + 0.78f * blue, strength * (0.09f + 0.26f * std::sqrt(fill)), depth - 48.0f);
		}
		return;
	}
	float progress;
	bool primary;
	if (!Building3D::Factory_Producing_State(b, progress, primary)) return;
	HousesType const origin = ProductionFaction::Producer_Origin(b);
	bool const nod = origin == HOUSE_BAD || (origin == HOUSE_NONE && b.Class->IniName[0] == 'N');
	bool const infantry = type == RTTI_INFANTRYTYPE;
	float const blink = GpuMeshBuilding::Work_Blink(now, nod && infantry ? 2.5f : 2.2f);
	float const level = strength * (primary ? 0.72f + 0.15f * progress : 0.42f);
	auto lamp = [&](float dx, float dy, float pulse) {
		GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, x + dx, y + dy, 4.0f, 3.0f, 2.0f,
			1.0f, nod ? 0.28f : 0.78f, nod ? 0.08f : 0.24f, level * pulse, depth - 100.0f);
	};
	if (infantry) {
		lamp(nod ? 4.0f : -11.4f, nod ? 8.7f : -10.0f, blink);
		lamp(nod ? 11.7f : 9.0f, nod ? 11.5f : -3.3f, 1.0f - blink);
	} else if (type == RTTI_AIRCRAFTTYPE) {
		lamp(-14.0f, 12.0f, blink);
		lamp(14.0f, 12.0f, primary ? 1.0f - blink : blink);
	} else {
		lamp(0.0f, -16.0f, blink);
	}
}


void Gather(float now = 0.0f, float fixture_strength = 0.0f)
{
	_Spots.clear();
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (b && fixture_strength > 0.0f) Draw_Sprite_Fixtures(*b, now, fixture_strength);
		SM::VentSet const * set = nullptr;
		if (!Vent_Building(b, set)) {
			continue;
		}
		Coord const at = b->Render_Coord();
		if (!Visible(at)) {
			continue;
		}
		VentSpot spot;
		spot.Building = b;
		spot.Set = set;
		spot.Dump = SM::Dump_Vents_For(set->Graphic);
		if (Building3D::Stands_In(*b)) {
			spot.Set = SM::Model_Set_For(spot.Set);
			spot.Dump = SM::Model_Dump_For(spot.Dump);
		}
		spot.At = at;
		Project(at, spot.X, spot.Y);
		spot.H = static_cast<float>(Tactical::Z_Lepton_To_Pixel(at.Z));
		spot.Seed = static_cast<unsigned>(b->ID);
		GpuMeshInstance lit;
		Vehicle3D::Set_Light(*b, Map[b->PositionCell].Display_Object_Brightness(), lit);
		for (int c = 0; c < 3; c++) spot.Light[c] = std::min(lit.Light[c], 1.0f);
		_Spots.push_back(spot);
	}
}


// A puff over vent v of a spot: a box round (cx, cy) whose depth puts it in front of its stack above the near rim and
// behind it below, so the plume rises out of the opening.
void Plume_Box(GpuCfxShape const & s, VentSpot const & spot, SM::Vent const & v, float cx, float cy, float rx, float ry)
{
	float const rim = spot.Y + v.Dy + 0.5f + SM::PLUME_RIM_SHARE * v.HalfPx;
	float const top = cy - ry;
	float const bottom = cy + ry;
	SM::DepthPair const rel = SM::Plume_Rel(top, bottom, rim);
	GpuCfx_Box_Depths(s, cx, cy, rx, ry, SM::Face_Offset(v, spot.Y, spot.H, top, rel.Top), SM::Face_Offset(v, spot.Y, spot.H, bottom, rel.Bottom));
}


// The puffs of one vent; share scales their opacity (1 for a cooling tower).
void Draw_Plume(VentSpot const & spot, SM::Vent const & vent, unsigned salt, float k, float now, PlumeWind const & wind, float share, bool vapour, float puff_half = 0.0f,
	float shade = 1.0f)
{
	float const mx = spot.X + vent.Dx + 0.5f;
	float const my = spot.Y + vent.Dy + 0.5f;
	float const seed = Hash(spot.Seed, 11u + salt);
	float const cycle = SM::STEAM_CYCLE_S;
	if (vapour) {
		// Vapour standing in the mouth.
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_PUFF;
		s.Seed = seed;
		s.Age = 0.3f;
		s.Time = now;
		s.R = 0.90f * spot.Light[0];
		s.G = 0.91f * spot.Light[1];
		s.B = 0.92f * spot.Light[2];
		s.A = std::min(1.0f, 0.30f * k * share * (1.0f - SM::STEAM_STORM_THIN * wind.Level));
		s.P[0] = vent.HalfPx * 1.1f;
		s.P[2] = 0.55f;
		s.Upright = true;
		Plume_Box(s, spot, vent, mx, my - vent.HalfPx * 0.45f, vent.HalfPx * 1.1f, vent.HalfPx * 0.75f);
	}
	for (int i = 0; i < SM::STEAM_PUFFS; i++) {
		SM::Puff const p = SM::Steam_Puff(i, std::max(vent.HalfPx, puff_half), now, seed, cycle, wind.Level);
		float const a = std::min(1.0f, p.Alpha * k * share);
		if (a <= 0.01f) {
			continue;
		}
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_PUFF;
		s.Seed = Hash(spot.Seed, 100u + salt * 16u + static_cast<unsigned>(i));
		s.Age = p.Age;
		s.Time = now;
		float const white = (0.92f - 0.10f * p.Age) * shade;
		s.R = white * spot.Light[0];
		s.G = (white + 0.01f) * spot.Light[1];
		s.B = (white + 0.02f) * spot.Light[2];
		s.A = a;
		s.P[0] = p.RadiusPx;
		s.P[2] = 0.65f;
		s.Upright = true;
		float const sway = 2.0f * std::sin(6.2832f * (p.Age * 0.7f + seed)) * (1.0f - wind.Level);
		// The puff is stretched along the wind: its box grows along the wind's screen direction.
		float const rx = p.RadiusPx * (1.0f + (p.Stretch - 1.0f) * std::fabs(wind.X));
		float const ry = p.RadiusPx * 0.85f * (1.0f + (p.Stretch - 1.0f) * std::fabs(wind.Y));
		Plume_Box(s, spot, vent, mx + wind.X * p.DriftPx + sway, my - p.RisePx + wind.Y * p.DriftPx, rx, ry);
	}
}


void Draw_Steam(VentSpot const & spot, float k, float now, PlumeWind const & wind)
{
	for (int v = 0; v < spot.Set->Count; v++) {
		Draw_Plume(spot, spot.Set->Vents[v], static_cast<unsigned>(v), k, now, wind, 1.0f, true);
	}
}


RefineryTrack & Track_For(BuildingClass const & b)
{
	for (RefineryTrack & t : _Refineries) {
		if (t.Id == b.ID) {
			return(t);
		}
	}
	_Refineries.push_back(RefineryTrack{});
	_Refineries.back().Id = b.ID;
	return(_Refineries.back());
}


// The flame the refinery's art shows now (its ActiveAnimTwo, NAREFN_B), in pixels from the structure's pixel: the frame's
// rectangle as a base centre and size, and the look drawn for that frame (SM::Flame_Look); false while the art shows none
// (the animation's pause, a hidden or blank frame, a detail level it is not drawn at).
bool Art_Flame(VentSpot const & spot, float & dx, float & base, float & half, float & height, SM::FlameLook & look)
{
	AnimClass const * anim = spot.Building->Anims[BANIM_ACTIVE_TWO];
	if (anim == nullptr || anim->Class == nullptr || anim->Delay != 0 || anim->Is_Invisible() || anim->Class->DetailLevel > Options.DetailLevel) {
		return(false);
	}
	ShapeSet const * shapes = static_cast<ShapeSet const *>(anim->Get_Image_Data());
	int const stage = anim->Fetch_Stage();
	int const frame = anim->Class->Start + stage;
	if (shapes == nullptr || frame < 0 || frame >= shapes->Get_Count()) {
		return(false);
	}
	Rect const r = shapes->Get_Rect(frame);
	if (r.Width <= 0 || r.Height <= 0) {
		return(false);
	}
	float ax, ay;
	Project(anim->Render_Coord(), ax, ay);
	// The canvas' top left from the structure's pixel.
	float const cx = ax - static_cast<float>(shapes->Get_Width() / 2) - spot.X;
	float const cy = ay + static_cast<float>(anim->Class->YDrawOffset) - static_cast<float>(shapes->Get_Height() / 2) - spot.Y;
	dx = cx + static_cast<float>(r.X) + 0.5f * static_cast<float>(r.Width);
	base = cy + static_cast<float>(r.Y) + static_cast<float>(r.Height);
	half = 0.5f * static_cast<float>(r.Width);
	height = static_cast<float>(r.Height);
	bool const table = shapes->Get_Width() == SM::FLAME_CANVAS_W && shapes->Get_Height() == SM::FLAME_CANVAS_H
		&& SM::Flame_Look(frame, static_cast<float>(r.Y), look);
	if (!table) {
		// Art of another size: a billow round the upper part of the rectangle over a stem.
		look.BX = static_cast<float>(r.X) + half;
		look.BY = static_cast<float>(r.Y) + 0.4f * height;
		look.BRx = half / SM::FLAME_BALL_SHARE;
		look.BRy = std::max(0.3f * height, SM::FLAME_BALL_ROUND * half) / SM::FLAME_BALL_SHARE;
		look.SX = look.BX;
		look.Base = static_cast<float>(r.Y + r.Height);
		look.SHalf = std::max(0.3f * half, SM::FLAME_STEM_MIN_HALF) / SM::FLAME_STEM_SHARE;
		look.SHeight = height / SM::FLAME_STEM_REACH;
		look.Phase = (anim->Class->Stages > 1) ? std::clamp(static_cast<float>(stage) / static_cast<float>(anim->Class->Stages - 1), 0.0f, 1.0f) : 0.5f;
	}
	look.BX += cx;
	look.BY += cy;
	look.SX += cx;
	look.Base += cy;
	return(true);
}


// The refinery's state this frame: its flame (following the art's frames smoothly) and its steam level.
RefineryTrack const & Refinery_Update(VentSpot const & spot, float now)
{
	RefineryTrack & t = Track_For(*spot.Building);
	float const dt = (t.Clock >= 0.0f && now >= t.Clock) ? now - t.Clock : 1.0f;
	t.Seen = true;
	if (t.Clock == now) {
		return(t);
	}
	t.Clock = now;
	float dx, base, half, height;
	SM::FlameLook look;
	if (Art_Flame(spot, dx, base, half, height, look)) {
		if (t.Half <= 0.0f) {
			// A new burn starts where the art's first frame is.
			t.Dx = dx;
			t.Db = base;
			t.Half = 0.0f;
			t.Height = 0.0f;
			t.Look = look;
		}
		t.Dx = SM::Flame_Follow(t.Dx, dx, dt);
		t.Db = SM::Flame_Follow(t.Db, base, dt);
		t.Half = SM::Flame_Follow(t.Half, half, dt);
		t.Height = SM::Flame_Follow(t.Height, height, dt);
		t.Look.BX = SM::Flame_Follow(t.Look.BX, look.BX, dt);
		t.Look.BY = SM::Flame_Follow(t.Look.BY, look.BY, dt);
		t.Look.BRx = SM::Flame_Follow(t.Look.BRx, look.BRx, dt);
		t.Look.BRy = SM::Flame_Follow(t.Look.BRy, look.BRy, dt);
		t.Look.SX = SM::Flame_Follow(t.Look.SX, look.SX, dt);
		t.Look.Base = SM::Flame_Follow(t.Look.Base, look.Base, dt);
		t.Look.SHalf = SM::Flame_Follow(t.Look.SHalf, look.SHalf, dt);
		t.Look.SHeight = SM::Flame_Follow(t.Look.SHeight, look.SHeight, dt);
		t.Look.Phase = look.Phase;
	} else {
		t.Half = 0.0f;
		t.Height = 0.0f;
	}
	// A harvester unloading here (the simulation's own state, only read).
	bool unloading = false;
	TechnoClass const * contact = spot.Building->Contact_With_Whom();
	if (contact != nullptr && contact->RTTI == RTTI_UNIT) {
		unloading = static_cast<UnitClass const *>(contact)->Is_Actively_Unloading();
	}
	t.Dump = SM::Dump_Level(t.Dump, unloading, dt);
	return(t);
}


// The art's flame as a shader flame: a stem standing on the stack up to the frame's top, and the billow over it, both orange
// (SM::Flame_Look), with a warm glow round the billow.
void Draw_Flame(VentSpot const & spot, RefineryTrack const & t, float k, float now)
{
	float const e = SM::Flame_Strength(t.Half, t.Height);
	if (e <= 0.0f) {
		return;
	}
	SM::Vent const & stack = spot.Set->Vents[0];
	SM::FlameLook const & look = t.Look;
	bool const torch = spot.Set->Kind == SM::VENT_TORCH;
	float const seed = Hash(spot.Seed, 21u);
	// The whole flame sorts just in front of its stack's top (GpuCfx_Upright keeps its base row's depth up the quad; the
	// billow's box follows an upright surface through its centre).
	{
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_FLAME;
		s.Seed = seed;
		s.Time = now;
		s.R = SM::FLAME_TINT_R;
		s.G = SM::FLAME_TINT_G;
		s.B = SM::FLAME_TINT_B;
		s.A = std::min(1.0f, 0.95f * k);
		s.P[0] = look.SHalf;
		s.P[1] = look.SHeight;
		s.P[2] = torch ? -1.0f : 0.0f;
		s.P[3] = SM::FLAME_STEM_HEAT;
		s.P[4] = torch ? 2.0f * (look.BX - look.SX) : 1.0f;
		s.Upright = true;
		float const fx = spot.X + look.SX + 0.5f;
		float const fy = spot.Y + look.Base + 0.5f;
		GpuCfx_Upright(s, fx, fy, s.P[0], s.P[1], SM::Face_Offset(stack, spot.Y, spot.H, fy, -SM::PLUME_FRONT));
	}
	float const bx = spot.X + look.BX + 0.5f;
	float const by = spot.Y + look.BY + 0.5f;
	if (!torch) {
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_FLAME;
		s.Seed = Hash(spot.Seed, 22u);
		s.Time = now;
		s.Age = SM::FLAME_BALL_AGE0 + (SM::FLAME_BALL_AGE1 - SM::FLAME_BALL_AGE0) * look.Phase;
		s.R = SM::FLAME_TINT_R;
		s.G = SM::FLAME_TINT_G;
		s.B = SM::FLAME_TINT_B;
		s.A = std::min(1.0f, 0.95f * k);
		s.P[0] = std::max(look.BRx, look.BRy);
		s.P[2] = 1.0f;
		s.P[3] = SM::FLAME_STEM_HEAT;
		s.P[4] = 1.0f;
		s.Upright = true;
		GpuCfx_Box(s, bx, by, look.BRx, look.BRy, SM::Face_Offset(stack, spot.Y, spot.H, by, -SM::PLUME_FRONT - 1.0f));
	}
	{
		GpuCfxShape g;
		g.List = GPU_CFX_LIGHT;
		g.Blend = GPU_CFX_SCREEN;
		g.Kind = GPU_CFX_GLOW;
		g.Time = now;
		g.R = 1.0f;
		g.G = 0.62f;
		g.B = 0.26f;
		g.A = std::min(1.0f, SM::FLARE_GLOW_A * k * e);
		g.P[1] = 1.3f;
		g.Upright = true;
		GpuCfx_Box(g, bx, by, SM::FLARE_GLOW_PX * e, SM::FLARE_GLOW_PX * 0.85f * e, SM::Face_Offset(stack, spot.Y, spot.H, by, -SM::PLUME_FRONT));
	}
}


void Draw_Dump(VentSpot const & spot, RefineryTrack const & t, float k, float now, PlumeWind const & wind)
{
	if (spot.Dump == nullptr || t.Dump <= 0.0f) {
		return;
	}
	Draw_Plume(spot, spot.Dump->Vents[0], 8u, k, now, wind, SM::DUMP_A * t.Dump, false);
}


// Keep the vents hot through the roll-out after the queue finishes.
RefineryTrack const & Factory_Update(VentSpot const & spot, float now)
{
	RefineryTrack & t = Track_For(*spot.Building);
	float const dt = (t.Clock >= 0.0f && now >= t.Clock) ? now - t.Clock : 1.0f;
	t.Seen = true;
	if (t.Clock == now) {
		return(t);
	}
	t.Clock = now;
	BuildingClass const & b = *spot.Building;
	float progress;
	bool primary;
	bool const producing = Building3D::Factory_Producing_State(b, progress, primary)
		|| (spot.Set->Kind == SM::VENT_FACTORY && (b.Mission == MISSION_UNLOAD
			|| b.Anims[BANIM_PRODUCTION] != nullptr || b.Anims[BANIM_PRE_PRODUCTION] != nullptr));
	t.Dump = SM::Dump_Level(t.Dump, producing, dt);
	return(t);
}


void Draw_Factory(VentSpot const & spot, RefineryTrack const & t, float k, float now, PlumeWind const & wind)
{
	if (t.Dump <= 0.0f) {
		return;
	}
	// Of the two stacks a model has, the wreck keeps one.
	int const count = (Building3D::Stands_In(*spot.Building) && Is_Broken(*spot.Building) && SM::Mesh_Vents_For(spot.Set->Graphic) != nullptr) ? 1 : spot.Set->Count;
	for (int v = 0; v < count; v++) {
		Draw_Plume(spot, spot.Set->Vents[v], 16u + static_cast<unsigned>(v), k, now, wind, SM::FACTORY_A * t.Dump, false, SM::FACTORY_PUFF_HALF);
	}
}


// The platform's flare. It never goes out, so it needs no track; the wind leans it.
RefineryTrack Torch_Flame(VentSpot const & spot, float now, PlumeWind const & wind)
{
	SM::Vent const & mouth = spot.Set->Vents[0];
	float const seed = Hash(spot.Seed, 23u);
	// CAPLATS_A, distance from the mouth to the tip, twelve frames at Rate=220.
	static constexpr float tips[12] = { 29, 30, 32, 28, 29, 28, 29, 30, 27, 29, 30, 32 };
	float const frame = now * TICKS_PER_SECOND / float(std::max(1, Options.Normalize_Delay(900 / 220))) + seed * 12.0f;
	int const i = static_cast<int>(frame) % 12;
	float const lean = 4.0f + 9.0f * wind.Level * wind.X;
	RefineryTrack t;
	t.Half = SM::TORCH_HALF;
	t.Height = tips[i] + (tips[(i + 1) % 12] - tips[i]) * (frame - std::floor(frame));
	t.Look.SX = mouth.Dx;
	t.Look.Base = mouth.Dy + 0.75f;	// The first translucent rows overlap the rim of the pipe.
	t.Look.SHalf = 10.0f + std::abs(lean);
	t.Look.SHeight = t.Height / 0.90f;
	t.Look.BX = mouth.Dx + 0.5f * lean;
	t.Look.BY = mouth.Dy - 0.5f * t.Look.SHeight;
	return(t);
}


void Draw_Torch(VentSpot const & spot, float k, float now, PlumeWind const & wind)
{
	if (Is_Broken(*spot.Building)) {
		Draw_Plume(spot, spot.Set->Vents[0], 24u, k, now, wind, SM::TORCH_SMOKE_A, false, SM::TORCH_SMOKE_HALF, 0.22f);
	} else {
		Draw_Flame(spot, Torch_Flame(spot, now, wind), k, now);
	}
}


// Forgets the refineries and factories not seen this frame (sold, destroyed, scrolled away).
void Prune_Refineries(void)
{
	for (auto it = _Refineries.begin(); it != _Refineries.end();) {
		if (!it->Seen) {
			it = _Refineries.erase(it);
		} else {
			it->Seen = false;
			++it;
		}
	}
}


BuildingClass const * Find_Building(int id)
{
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (b != nullptr && static_cast<int>(b->ID) == id && b->IsActive && !b->IsInLimbo && b->Strength > 0
			&& b->Visual_Character() != VISUAL_HIDDEN) {
			return(b);
		}
	}
	return(nullptr);
}


void Update_Seam(Settling & s, BuildingClass const & b, float bx, float by)
{
	if (s.Slot < 0 || s.Slot >= BANIM_COUNT) {
		return;
	}
	AnimClass const * anim = b.Anims[s.Slot];
	if (anim == nullptr || anim->Class == nullptr) {
		return;
	}
	ShapeSet const * shapes = static_cast<ShapeSet const *>(anim->Get_Image_Data());
	int const frame = anim->Class->Start + anim->Fetch_Stage();
	if (shapes == nullptr || frame < 0 || frame >= shapes->Get_Count()) {
		return;
	}
	Rect const r = shapes->Get_Rect(frame);
	if (r.Width <= 0 || r.Height <= 0) {
		return;
	}
	float ax = 0.0f, ay = 0.0f;
	Project(anim->Render_Coord(), ax, ay);
	float const cx = ax - static_cast<float>(shapes->Get_Width()) * 0.5f;
	float const cy = ay + static_cast<float>(anim->Class->YDrawOffset) - static_cast<float>(shapes->Get_Height()) * 0.5f;
	float const seam_x = cx + static_cast<float>(r.X) + 0.5f * static_cast<float>(r.Width);
	float const seam_y = cy + static_cast<float>(r.Y) + 0.78f * static_cast<float>(r.Height);
	s.SeamDx = seam_x - bx;
	s.SeamDy = seam_y - by;
	s.SpanPx = std::clamp(static_cast<float>(r.Width) * 0.30f, 3.5f, 12.0f);
	float const bottom_row = cy + static_cast<float>(r.Y + r.Height);
	int const height_offset = anim->ZAdjust + anim->Class->YDrawOffset - Tactical::Z_Lepton_To_Pixel(anim->Height) - 2;
	s.ZOffset = (seam_y - bottom_row) + static_cast<float>(height_offset) - (bottom_row - seam_y) / 3.0f - 6.0f;
	s.HasSeam = true;
}


void Draw_Upgrade_Sparks(float k, float now)
{
	if (_Settling.empty()) {
		return;
	}
	double const game_now = RenderInterp::Game_Seconds();
	double const seen_now = RenderInterp::Wall_Seconds();
	SM::DropLook const & look = SM::DROP_LOOKS[_DropLook];
	bool const reduced = AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED;
	float const flash_scale = reduced ? 0.50f : 1.0f;
	for (auto it = _Settling.begin(); it != _Settling.end();) {
		float const t = SM::Drop_Clock(game_now - it->Start, seen_now - it->SeenStart, look.SeenClock);
		float const dur = look.Seconds;
		if (t < -1.0f) {
			it = _Settling.erase(it);
			continue;
		}
		if (!it->Connected && Drop_Reached(t, dur)) {
			Latch_Connected(*it, game_now, seen_now, dur);
		}
		float const dt = it->Connected
			? SM::Drop_Clock(std::max(0.0, game_now - it->ConnectGame), std::max(0.0, seen_now - it->ConnectSeen), true)
			: -1.0f;
		if (it->Connected && dt >= SM::CONNECT_SPARK_S) {
			it = _Settling.erase(it);
			continue;
		}
		BuildingClass const * b = Find_Building(it->Id);
		if (b == nullptr) {
			it = _Settling.erase(it);
			continue;
		}
		Coord const at = b->Render_Coord();
		float bx = 0.0f, by = 0.0f;
		Project(at, bx, by);
		if (t >= 0.0f) {
			Update_Seam(*it, *b, bx, by);
		}
		if (it->Connected && dt >= 0.0f && Visible(at) && GpuCfx_Can_Record(SM::CONNECT_SPARK_COUNT + 3)) {
			float const sx = bx + it->SeamDx;
			float const sy = by + it->SeamDy;
			float const base_z = it->HasSeam ? it->ZOffset : (-static_cast<float>(Tactical::Z_Lepton_To_Pixel(at.Z)) - 18.0f);
			float const flash = SM::Connect_Flash(dt);
			if (flash > 0.01f) {
				float const rad = std::clamp(it->SpanPx * 0.65f, 3.5f, 7.5f);
				for (int side = -1; side <= 1; side += 2) {
					GpuCfxShape g;
					g.List = GPU_CFX_LIGHT;
					g.Blend = GPU_CFX_SCREEN;
					g.Kind = GPU_CFX_GLOW;
					g.Time = now;
					g.R = 1.0f;
					g.G = 0.86f;
					g.B = 0.52f;
					g.A = std::min(1.0f, 0.72f * flash * flash_scale * std::min(k, 1.5f));
					g.P[1] = 1.3f;
					g.Upright = true;
					GpuCfx_Box(g, sx + static_cast<float>(side) * 0.50f * it->SpanPx, sy, rad, rad * 0.85f, base_z - 1.0f);
				}
			}
			for (int i = 0; i < SM::CONNECT_SPARK_COUNT; i++) {
				SM::ConnectSpark const sp = SM::Connect_Spark(it->Seed, i, dt, it->SpanPx);
				if (!sp.Live) {
					continue;
				}
				float const cool = 1.0f - sp.Left;
				GpuCfxShape c;
				c.List = GPU_CFX_LIGHT;
				c.Blend = GPU_CFX_SCREEN;
				c.Kind = GPU_CFX_TRACER;
				c.Time = now;
				c.R = 1.0f;
				c.G = 0.95f - 0.43f * cool;
				c.B = 0.78f - 0.62f * cool;
				c.A = std::min(1.0f, (0.40f + 0.60f * sp.Left) * flash_scale * std::min(k, 1.5f));
				c.P[1] = 0.55f;
				float const z0 = base_z + sp.TailY * (4.0f / 3.0f);
				float const z1 = base_z + sp.HeadY * (4.0f / 3.0f);
				GpuCfx_Line(c, sx + sp.TailX, sy + sp.TailY, sx + sp.HeadX, sy + sp.HeadY, 1.55f, 1.0f, z0, z1);
			}
			if (_DropTrace) {
				DebugString("[UPGRADEDROP] sparks frame=%d id=%d slot=%d dt=%.3f at=%.1f,%.1f span=%.1f\n",
					(int)Frame, it->Id, it->Slot, dt, sx, sy, it->SpanPx);
			}
		}
		++it;
	}
}


struct LampDustFade
{
	float Level = 1.0f;
	unsigned Gen = 0;
};

std::unordered_map<int, LampDustFade> _LampDustFade;
unsigned _LampDustFadeGen = 0;
double _LampDustFadeLast = 0.0;
bool _LampDustFadeInit = false;

float Lamp_Damage_Waver(unsigned seed, float now)
{
	float const phase = now * GpuLightLook::LAMP_DAMAGE_HZ;
	unsigned const step = static_cast<unsigned>(std::floor(phase));
	float const f = phase - std::floor(phase);
	float const u = f * f * (3.0f - 2.0f * f);
	float const a = Hash(seed, 501u + step);
	float const b = Hash(seed, 502u + step);
	return(a + (b - a) * u);
}


void Draw_Lamp_Post_Dust(float now, PlumeWind const & wind)
{
	namespace LD = LampDustMath;
	if (Options.DetailLevel == 0 || Dev_Look(DEVLOOK_LIGHTS) <= 0.0f || Viewdiag_Lamps_Off()) {
		return;
	}
	int const render_night = IonStormClass::Render_Night_Level();
	int const lamp_night_raw = IonStormClass::Night_Lamp_Level();
	float const bld_night = LD::Night_Share(static_cast<float>(std::max(render_night, lamp_night_raw)) / static_cast<float>(TerrainLight::FULL_NIGHT));
	float const ter_night = LD::Night_Share(static_cast<float>(lamp_night_raw) / static_cast<float>(TerrainLight::FULL_NIGHT));
	if (bld_night <= 0.0f && ter_night <= 0.0f) {
		return;
	}

	float wet = 0.0f;
	float rain = 0.0f;
	float snow = 0.0f;
	float dust = 0.0f;
	IonStormClass::Render_Surface_State(wet, rain, snow, dust);
	float const weather_share = LD::Weather_Share(rain, snow, dust, IonStormClass::Render_Ion_Storm(), 0.0f);
	float const twinkle_k = LD::Twinkle_Scale(AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	static SkyClouds::DriftState drift;
	float const drift_speed = (1.5f + 7.0f * wind.Level) * SkyClouds::Wind_Scale(IonStormClass::Sim_Wind_Speed());
	double const seconds = RenderInterp::Game_Seconds();
	// Each mote has its own period, so fade between two moving samples when rebasing.
	static double old_x = 0.0, old_y = 0.0, fade_start = -1.0;
	if (seconds < drift.LastSec) {
		fade_start = -1.0;
	}
	SkyClouds::Step_Drift(drift, seconds, wind.X, -wind.Y, drift_speed);
	if (std::max(std::fabs(drift.OffA), std::fabs(drift.OffB)) >= 4096.0) {
		old_x = drift.OffA;
		old_y = drift.OffB;
		drift.OffA = drift.OffB = 0.0;
		fade_start = seconds;
	}
	float const blend = static_cast<float>(std::clamp(seconds - fade_start, 0.0, 1.0));
	auto draw_dust = [&](GpuCfxShape & shape, float x, float y, float z) {
		float const alpha = shape.A;
		if (blend < 1.0f) {
			shape.A = alpha * (1.0f - blend);
			shape.P[0] = static_cast<float>(old_x + drift.OffA);
			shape.P[1] = static_cast<float>(old_y + drift.OffB);
			GpuCfx_Box(shape, x, y, shape.P[4], shape.Age, z);
		}
		if (blend > 0.0f) {
			shape.A = alpha * blend;
			shape.P[0] = static_cast<float>(drift.OffA);
			shape.P[1] = static_cast<float>(drift.OffB);
			GpuCfx_Box(shape, x, y, shape.P[4], shape.Age, z);
		}
	};
	float const view_w = static_cast<float>(TacticalRect.Width);
	float const view_h = static_cast<float>(TacticalRect.Height);

	unsigned const gen = ++_LampDustFadeGen;
	float const fade_dt = GameClock::Step_Dt(RenderInterp::Game_Seconds(), _LampDustFadeLast, _LampDustFadeInit, 0.1f);

	// Building lamp posts (GALITE, REDLAMP, GRENLAMP, BLUELAMP, YELWLAMP, PURPLAMP, TSTLAMP).
	if (bld_night > 0.0f) {
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass const * b = Buildings[i];
			if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr) {
				continue;
			}
			bool const hidden = (MainWindow && !Debug_Map && b->Visual_Character() == VISUAL_HIDDEN);
			bool const light_enabled = (b->LightSource != nullptr && b->LightSource->Is_Enabled());
			bool const has_alpha = (b->Class->AlphaImageData != nullptr);
			if (!LD::Building_Is_Visible_Lamp_Post(
					b->Class->Graphic_Name(),
					b->Class->IsInvisibleInGame,
					b->Class->IsWall,
					b->BState == BSTATE_CONSTRUCTION,
					b->IsDown,
					hidden,
					b->Class->LightIntensity,
					light_enabled,
					has_alpha)) {
				continue;
			}
			Coord const center = b->Center_Coord();
			if (!Visible(center)) {
				continue;
			}

			float const target = (b->Lights_Dark() || b->StunDuration > 0) ? 0.0f : 1.0f;
			auto it = _LampDustFade.find(b->ID);
			if (it == _LampDustFade.end()) {
				it = _LampDustFade.emplace(b->ID, LampDustFade{ target, gen }).first;
			}
			LampDustFade & st = it->second;
			st.Gen = gen;
			st.Level = LD::Fade_Step(st.Level, target, fade_dt);
			if (st.Level <= 0.01f) {
				continue;
			}

			float cloak = 1.0f;
			if (b->TranslucencyLevel > 0) {
				cloak = 1.0f - std::clamp(static_cast<float>(b->TranslucencyLevel) / 15.0f, 0.0f, 1.0f);
			}
			bool const damaged = (b->Shape_Number() != 0);
			float const waver = damaged ? Lamp_Damage_Waver(static_cast<unsigned>(b->ID), now) : 1.0f;
			float const strength = LD::Post_Strength(bld_night, st.Level, cloak, weather_share, damaged, waver, LD::BASE_STRENGTH);
			if (strength <= LD::MIN_VISIBLE) {
				continue;
			}

			Coord const at = b->Render_Coord();
			float bx = 0.0f, by = 0.0f;
			Project(at, bx, by);
			float const cx = bx + LD::GALITE_OFFSET_X;
			float const cy = by + LD::GALITE_OFFSET_Y;
			if (cx < -LD::GALITE_RX - 8.0f || cy < -LD::GALITE_RY - 8.0f
				|| cx > view_w + LD::GALITE_RX + 8.0f || cy > view_h + LD::GALITE_RY + 8.0f) {
				continue;
			}

			float r = LD::ALPHA_POST_R;
			float g = LD::ALPHA_POST_G;
			float bl = LD::ALPHA_POST_B;
			if (b->Class->LightIntensity > 0) {
				int const rr = std::max(0, b->Class->LightIntensity + b->Class->LightRedTint);
				int const rg = std::max(0, b->Class->LightIntensity + b->Class->LightGreenTint);
				int const rb = std::max(0, b->Class->LightIntensity + b->Class->LightBlueTint);
				int const tint_max = std::max({ rr, rg, rb });
				if (tint_max <= 0) {
					continue;
				}
				float const inv = 1.0f / static_cast<float>(tint_max);
				r = static_cast<float>(rr) * inv;
				g = static_cast<float>(rg) * inv;
				bl = static_cast<float>(rb) * inv;
				if (LampPost::Is_Colorable_Post(b->Class->IniName, b->Class->LightIntensity, b->Class->IsInvisibleInGame)) {
					LampPost::Resolve_Tint(b->LampColor, r, g, bl, r, g, bl);
				}
			}

			float front_gx = 0.0f, front_gy = 0.0f;
			Project(Coord(at.X + CELL_LEPTON, at.Y + CELL_LEPTON, 0), front_gx, front_gy);
			float const foot_y = front_gy - static_cast<float>(Tactical::Z_Lepton_To_Pixel(at.Z));
			float const z = LD::Upright_Depth_Offset(cy, front_gy, foot_y);

			GpuCfxShape s;
			s.List = GPU_CFX_LIGHT;
			s.Blend = GPU_CFX_SCREEN;
			s.Kind = GPU_CFX_LAMP_DUST;
			s.Seed = Hash(static_cast<unsigned>(b->ID), 613u);
			s.Age = LD::GALITE_RY;
			s.Time = now;
			s.R = r;
			s.G = g;
			s.B = bl;
			s.A = strength;
			s.P[2] = static_cast<float>(damaged ? LD::MODE_TWIN_DAMAGED : LD::MODE_TWIN);
			s.P[3] = twinkle_k;
			s.P[4] = LD::GALITE_RX;
			s.Upright = true;
			draw_dust(s, cx + 0.5f, cy + 0.5f, z);
		}
	}

	for (auto it = _LampDustFade.begin(); it != _LampDustFade.end();) {
		if (it->second.Gen != gen) {
			it = _LampDustFade.erase(it);
		} else {
			++it;
		}
	}

	// Terrain street lamps (PNWLAMP01..16).
	if (ter_night > 0.0f) {
		using NL = TerrainLight::NightLampLook;
		DynamicVectorClass<TerrainClass *> const & lamps = LightSourceClass::Night_Terrain();
		for (int i = 0; i < lamps.Count(); i++) {
			TerrainClass const * terrain = lamps[i];
			if (terrain == nullptr || !terrain->IsActive || terrain->IsInLimbo
				|| terrain->Class == nullptr || terrain->Light_Source() == nullptr) {
				continue;
			}
			LightSourceClass const & rule = *terrain->Light_Source();
			if (!rule.IsGpu3DLight || rule.Intensity <= 0) {
				continue;
			}
			int way_x = 0;
			int way_y = 0;
			if (!TerrainLight::Lamp_Arm(terrain->Class->Name(), way_x, way_y)) {
				continue;
			}
			Coord const at = terrain->Center_Coord();
			if (Map.Is_Shrouded_Apparent(at)) {
				continue;
			}
			Cell const cell = terrain->Get_Cell();
			float const lamp_share = SpriteFx_Lamp_Share(*terrain->Class, int(cell.X), int(cell.Y));
			float const strength = LD::Post_Strength(ter_night, lamp_share, 1.0f, weather_share, false, 1.0f, LD::STREET_STRENGTH);
			if (strength <= LD::MIN_VISIBLE) {
				continue;
			}

			int const foot = Map.Get_Height_GL(at);
			Coord const head_at(
				at.X + static_cast<int>(static_cast<float>(way_x * CELL_LEPTON) * NL::HEAD_OUT),
				at.Y + static_cast<int>(static_cast<float>(way_y * CELL_LEPTON) * NL::HEAD_OUT),
				foot);
			float hx = 0.0f, hy_ground = 0.0f;
			Project(head_at, hx, hy_ground);
			float const hy = hy_ground - NL::HEAD_ROWS;
			float const arm_sx = static_cast<float>(way_x - way_y) * 0.89442719f;
			float const cx = hx + arm_sx * LD::PNW_ARM_SHIFT;
			float const cy = hy + LD::PNW_OFFSET_Y;
			if (cx < -LD::PNW_RX - 8.0f || cy < -LD::PNW_RY - 8.0f
				|| cx > view_w + LD::PNW_RX + 8.0f || cy > view_h + LD::PNW_RY + 8.0f) {
				continue;
			}

			TerrainLight::NightLamp const lamp = TerrainLight::Night_Lamp(
				rule.Visibility, rule.Intensity, rule.RedTint, rule.GreenTint, rule.BlueTint);

			float center_gx = 0.0f, center_gy = 0.0f;
			Project(Coord(at.X, at.Y, 0), center_gx, center_gy);
			float const front_gy = center_gy + 12.0f;
			float const foot_y = front_gy - static_cast<float>(Tactical::Z_Lepton_To_Pixel(foot));
			float const z = LD::Upright_Depth_Offset(cy, front_gy, foot_y);

			unsigned const tseed = static_cast<unsigned>(cell.X) * 73856093u ^ static_cast<unsigned>(cell.Y) * 19349663u;
			GpuCfxShape s;
			s.List = GPU_CFX_LIGHT;
			s.Blend = GPU_CFX_SCREEN;
			s.Kind = GPU_CFX_LAMP_DUST;
			s.Seed = Hash(tseed, 647u);
			s.Age = LD::PNW_RY;
			s.Time = now;
			s.R = lamp.Red;
			s.G = lamp.Green;
			s.B = lamp.Blue;
			s.A = strength;
			s.P[2] = static_cast<float>(LD::MODE_SINGLE);
			s.P[3] = twinkle_k;
			s.P[4] = LD::PNW_RX;
			s.Upright = true;
			draw_dust(s, cx + 0.5f, cy + 0.5f, z);
		}
	}
}


void Add_Upgrade_Spark_Lights(float k)
{
	if (_Settling.empty()) {
		return;
	}
	double const game_now = RenderInterp::Game_Seconds();
	double const seen_now = RenderInterp::Wall_Seconds();
	SM::DropLook const & look = SM::DROP_LOOKS[_DropLook];
	bool const reduced = AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED;
	float const flash_scale = reduced ? 0.50f : 1.0f;
	for (Settling & s : _Settling) {
		float const t = SM::Drop_Clock(game_now - s.Start, seen_now - s.SeenStart, look.SeenClock);
		float const dur = look.Seconds;
		if (t < -1.0f) {
			continue;
		}
		if (!s.Connected && Drop_Reached(t, dur)) {
			Latch_Connected(s, game_now, seen_now, dur);
		}
		if (!s.Connected) {
			continue;
		}
		float const dt = SM::Drop_Clock(std::max(0.0, game_now - s.ConnectGame), std::max(0.0, seen_now - s.ConnectSeen), true);
		if (dt < 0.0f || dt >= SM::CONNECT_FLASH_S) {
			continue;
		}
		BuildingClass const * b = Find_Building(s.Id);
		if (b == nullptr) {
			continue;
		}
		Coord const at = b->Render_Coord();
		if (!Visible(at)) {
			continue;
		}
		float bx = 0.0f, by = 0.0f;
		Project(at, bx, by);
		Update_Seam(s, *b, bx, by);
		float const flash = SM::Connect_Flash(dt);
		if (flash <= 0.01f) {
			continue;
		}
		float const strength = 0.24f * flash * flash_scale * std::min(k, 1.5f);
		SM::Vent v{ s.SeamDx, s.SeamDy, 1.0f, 0.0f };
		SM::LeptonOffset const off = SM::Vent_Leptons(v);
		GpuWorldLight w;
		w.Kind = GPU_LIGHT_POINT;
		w.X = static_cast<float>(at.X + off.X);
		w.Y = static_cast<float>(at.Y + off.Y);
		w.Z = static_cast<float>(at.Z + off.Z);
		w.Reach = static_cast<float>(CELL_LEPTON) * 0.85f;
		w.R = std::min(0.92f, strength * 1.0f);
		w.G = std::min(0.92f, strength * 0.84f);
		w.B = std::min(0.92f, strength * 0.50f);
		w.KZ = 1.0f;
		w.ScreenX = bx + s.SeamDx;
		w.ScreenY = by + s.SeamDy;
		w.ScreenR = w.Reach * (33.94f / 256.0f);
		GpuLight_Add(GPU_LIGHT_FLASH, w);
	}
}

}


void StructFX::Upgrade_Installed(BuildingClass const & building, int slot)
{
	if (ScenarioInit != 0 || Frame == 0 || slot < 0) {
		return;
	}
	double const now = RenderInterp::Game_Seconds();
	double const seen = RenderInterp::Wall_Seconds();
	unsigned const seed = static_cast<unsigned>(building.ID) * 2654435761u ^ static_cast<unsigned>(slot * 131 + Frame * 17);
	if (_DropTrace) {
		DebugString("[UPGRADEDROP] installed id=%d slot=%d frame=%d look=%d\n", (int)building.ID, slot, (int)Frame, _DropLook);
	}
	for (Settling & s : _Settling) {
		if (s.Id == building.ID && s.Slot == slot) {
			s.Start = now;
			s.SeenStart = seen;
			s.Connected = false;
			s.ConnectGame = 0.0;
			s.ConnectSeen = 0.0;
			s.HasSeam = false;
			s.Seed = seed;
			return;
		}
	}
	Settling entry;
	entry.Id = static_cast<int>(building.ID);
	entry.Slot = slot;
	entry.Start = now;
	entry.SeenStart = seen;
	entry.Seed = seed;
	_Settling.push_back(entry);
}


void StructFX::Set_Drop_Look(int look, bool trace)
{
	_DropLook = SM::Drop_Look_Index(look);
	_DropTrace = trace;
}


bool StructFX::Upgrade_Pose(AnimClass const & anim, BuildingClass const & owner, int & lift_px, float & opacity)
{
	lift_px = 0;
	opacity = 1.0f;
	if (_Settling.empty() || !SpriteFx_Active()) {
		return(false);
	}
	double const now = RenderInterp::Game_Seconds();
	double const seen = RenderInterp::Wall_Seconds();
	SM::DropLook const & look = SM::DROP_LOOKS[_DropLook];
	for (auto it = _Settling.begin(); it != _Settling.end();) {
		float const t = SM::Drop_Clock(now - it->Start, seen - it->SeenStart, look.SeenClock);
		float const dur = look.Seconds;
		if (t < -1.0f) {
			it = _Settling.erase(it);
			continue;
		}
		if (!it->Connected && Drop_Reached(t, dur)) {
			Latch_Connected(*it, now, seen, dur);
		}
		if (it->Connected && SM::Drop_Clock(std::max(0.0, now - it->ConnectGame), std::max(0.0, seen - it->ConnectSeen), true) >= SM::CONNECT_SPARK_S) {
			it = _Settling.erase(it);
			continue;
		}
		if (it->Id == owner.ID && it->Slot >= 0 && it->Slot < BANIM_COUNT && owner.Anims[it->Slot] == &anim) {
			if (it->Connected) {
				return(false);
			}
			SM::DropPose const pose = SM::Drop_Pose_Look(t, Strength(), _DropLook);
			if (!pose.Active) {
				return(false);
			}
			if (_DropTrace) {
				DebugString("[UPGRADEDROP] frame=%d id=%d slot=%d t=%.3f lift=%.1f opacity=%.2f\n", (int)Frame, it->Id, it->Slot, t, pose.LiftPx, pose.Opacity);
			}
			float lift = pose.LiftPx;
			if (Building3D::Stands_In(owner) && dur > 0.0f) {
				float const settle = std::clamp((t / dur - 0.80f) * 5.0f, 0.0f, 1.0f);
				float const wave = std::sin(3.14159265f * settle);
				lift -= 2.0f * wave * wave;
			}
			lift_px = static_cast<int>(std::lround(lift));
			opacity = pose.Opacity;
			return(true);
		}
		++it;
	}
	return(false);
}


bool StructFX::Replaces_Anim(AnimClass const & anim, BuildingClass const & owner)
{
	if (owner.Anims[BANIM_ACTIVE_TWO] != &anim || !GpuCfx_Recording() || TacticalMap == nullptr || Strength() <= 0.0f) {
		return(false);
	}
	// Only where Draw puts the shader flame: Gather passes a refinery only when its centre is seen.
	SM::VentSet const * set = nullptr;
	return(Vent_Building(&owner, set) && set->Kind == SM::VENT_FLARE && Visible(owner.Render_Coord()));
}


void StructFX::Draw(void)
{
	if (!GpuCfx_Recording() || TacticalMap == nullptr) {
		return;
	}
	float const now = static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 10000.0));
	PlumeWind const wind = Wind();
	Draw_Lamp_Post_Dust(now, wind);
	float const k = Strength();
	if (k <= 0.0f) {
		return;
	}
	Gather(now, GpuPost_Fx_Recording() ? std::min(k, 1.0f) : 0.0f);
	// Bench runs only: the wind and each refinery's flame and steam, every 15 game frames, for the captures' records.
	static int logged = -1;
	bool const log = Viewdiag_Active() && static_cast<int>(Frame) != logged && Frame % 15 == 0;
	if (log) {
		logged = static_cast<int>(Frame);
		DebugString("[STRUCTFX] frame %d wind %.2f (storm %.2f, weather %.2f) dir %.2f,%.2f pace %.2f s\n", static_cast<int>(Frame), wind.Level,
			IonStormClass::Render_Wind_Storm(), IonStormClass::Render_Storm_Darkness(), wind.X, wind.Y, SM::STEAM_CYCLE_S);
	}
	for (VentSpot const & spot : _Spots) {
		if (spot.Set->Kind == SM::VENT_STEAM) {
			Draw_Steam(spot, k, now, wind);
		} else if (spot.Set->Kind == SM::VENT_FACTORY || spot.Set->Kind == SM::VENT_YARD) {
			RefineryTrack const & t = Factory_Update(spot, now);
			Draw_Factory(spot, t, k, now, wind);
			if (log) {
				DebugString("[STRUCTFX] frame %d %s %d steam %.2f\n", static_cast<int>(Frame), spot.Set->Kind == SM::VENT_YARD ? "yard" : "factory", spot.Building->ID, t.Dump);
			}
		} else if (spot.Set->Kind == SM::VENT_TORCH) {
			Draw_Torch(spot, k, now, wind);
		} else {
			RefineryTrack const & t = Refinery_Update(spot, now);
			Draw_Flame(spot, t, k, now);
			Draw_Dump(spot, t, k, now, wind);
			if (log) {
				DebugString("[STRUCTFX] frame %d refinery %d flame %.1fx%.1f at %.1f,%.1f billow %.1f,%.1f dump %.2f\n", static_cast<int>(Frame), spot.Building->ID, 2.0f * t.Half, t.Height, t.Dx, t.Db, t.Look.BX, t.Look.BY, t.Dump);
			}
		}
	}
	Prune_Refineries();
	Draw_Upgrade_Sparks(k, now);
}


void StructFX::Add_Lights(void)
{
	if (!GpuCfx_Recording() || TacticalMap == nullptr) {
		return;
	}
	float const k = Strength();
	if (k <= 0.0f) {
		return;
	}
	Gather();
	float const now = static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 10000.0));
	for (VentSpot const & spot : _Spots) {
		bool const torch = spot.Set->Kind == SM::VENT_TORCH && !Is_Broken(*spot.Building);
		if (spot.Set->Kind != SM::VENT_FLARE && !torch) {
			continue;
		}
		// The light follows the flame the art shows (the same track Draw keeps).
		RefineryTrack const t = torch ? Torch_Flame(spot, now, PlumeWind{}) : Refinery_Update(spot, now);
		float const e = SM::Flame_Strength(t.Half, t.Height);
		if (e <= 0.0f) {
			continue;
		}
		float const s = SM::FLARE_LIGHT * std::min(k, 1.5f) * e;
		// The light stands at the stack top, over the stack and not over the structure's centre.
		SM::LeptonOffset const off = SM::Vent_Leptons(spot.Set->Vents[0]);
		Coord p = spot.At;
		p.X += off.X;
		p.Y += off.Y;
		p.Z += off.Z;
		GpuWorldLight w;
		w.Kind = GPU_LIGHT_POINT;
		w.X = static_cast<float>(p.X);
		w.Y = static_cast<float>(p.Y);
		w.Z = static_cast<float>(p.Z);
		w.Reach = static_cast<float>(CELL_LEPTON) * SM::FLARE_REACH;
		w.R = std::min(0.92f, s * 1.0f);
		w.G = std::min(0.92f, s * 0.62f);
		w.B = std::min(0.92f, s * 0.28f);
		w.KZ = 1.0f;
		w.ScreenX = spot.X + spot.Set->Vents[0].Dx;
		w.ScreenY = spot.Y + spot.Set->Vents[0].Dy;
		w.ScreenR = w.Reach * (33.94f / 256.0f);
		GpuLight_Add(GPU_LIGHT_FLASH, w);
		// The same light on the refinery's own body, which the light above does not reach (ownbodylight.h).
		GpuWorldLight o = w;
		o.Flags = GPU_LIGHT_OWN_BODY | GPU_LIGHT_NOT_UNITS;
		o.KZ = 0.5f;
		o.R *= OwnBodyLight::SHARE;
		o.G *= OwnBodyLight::SHARE;
		o.B *= OwnBodyLight::SHARE;
		o.ScreenR = 0.0f;
		BuildingClass const & b = *spot.Building;
		OwnBodyLight::Building_Key(static_cast<float>(spot.At.X), static_cast<float>(spot.At.Y),
			static_cast<float>(b.Class->Width()), static_cast<float>(b.Class->Height()), o.ScreenX, o.ScreenY);
		GpuLight_Add(GPU_LIGHT_FLASH, o);
	}
	Add_Upgrade_Spark_Lights(k);
}


void StructFX::Clear(void)
{
	_Settling.clear();
	_Spots.clear();
	_Refineries.clear();
	_LampDustFade.clear();
	_LampDustFadeInit = false;
}
