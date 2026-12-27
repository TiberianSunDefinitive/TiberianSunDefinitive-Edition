/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "icefx.h"
#include "icefxmath.h"

#include "_keyboar.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_tactica.h"
#include "_xmouse.h"
#include "accessoptions.h"
#include "beacon.h"
#include "buildgrid.h"
#include "buildplan.h"
#include "cell.h"
#include "dialog.h"
#include "dropmode.h"
#include "edgescenery.h"
#include "foot.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "gpupost.h"
#include "gputerrain.h"
#include "house.h"
#include "hud.h"
#include "ion.h"
#include "isotype.h"
#include "isotype.hh"
#include "keyboard.h"
#include "mouse.h"
#include "moveprev.h"
#include "observerzoom.h"
#include "paveplan.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "surface.h"
#include "tactical.h"
#include "techno.h"
#include "unit.h"
#include "unitind.h"
#include "unittype.h"
#include "video.h"
#include "warhead.h"
#include "waterdisp.h"
#include "weapon.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

namespace IM = IceFXMath;
namespace IL = IceFXMath::Look;

struct CrackEvent {
	bool Used = false;
	int FrameNum = 0;
	float Start = -1.0f;
	uint32_t Seed = 0;
	Cell At;
	Coord Pos;
	bool ByVehicle = false;
};

struct BreakEvent {
	bool Used = false;
	int FrameNum = 0;
	float Start = -1.0f;
	uint32_t Seed = 0;
	int CellCount = 0;
	Cell Cells[4];
	Coord Center;
	bool ByVehicle = false;
	bool WaveSent = false;
};

struct RefreezeEvent {
	bool Used = false;
	int FrameNum = 0;
	float Start = -1.0f;
	uint32_t Seed = 0;
	Cell At;
	Coord Pos;
};

CrackEvent _Cracks[IL::CRACK_POOL];
BreakEvent _Breaks[IL::BREAK_POOL];
RefreezeEvent _Refreezes[IL::REFREEZE_POOL];
int _CrackHead = 0;
int _BreakHead = 0;
int _RefreezeHead = 0;
int _LastFrame = -1;
uint32_t _Serial = 1u;

float Clock(void)
{
	return static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 10000.0));
}

void Check_Frame(void)
{
	if (_LastFrame >= 0 && (Frame < _LastFrame || Frame - _LastFrame > 60)) {
		IceFX::Clear();
	}
	_LastFrame = Frame;
}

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
	if (MainWindow && !EdgeScenery::Is_Uncovered(cell)) {
		return false;
	}
	if (Scen != nullptr && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(c)) {
		return false;
	}
	return true;
}

void Project(Coord const & c, float & x, float & y)
{
	Point2D p(0, 0);
	TacticalMap->Coord_To_Pixel(c, p);
	x = static_cast<float>(p.X);
	y = static_cast<float>(p.Y);
}

float Depth(Coord const & c, float bias)
{
	return -static_cast<float>(Tactical::Z_Lepton_To_Pixel(c.Z)) - bias;
}

float Ground_Depth(Coord const & at, float margin)
{
	Cell const cell = at.As_Cell();
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	float x = 0.0f;
	float y = 0.0f;
	Project(g, x, y);
	int stored = 0;
	if (GpuTerrain_Ground_Depth(cell.X, cell.Y, static_cast<int>(x), static_cast<int>(y), &stored)) {
		return static_cast<float>(stored) - (32768.0f - std::floor(y)) - margin;
	}
	return Depth(g, margin);
}

template<typename T>
float Event_Age(T & ev)
{
	float const now = static_cast<float>(RenderInterp::Game_Seconds());
	if (ev.Start < 0.0f) {
		ev.Start = now;
	}
	return now - ev.Start;
}

IM::TileKind Classify_Cell(Cell const & cell)
{
	if (Scen == nullptr || Scen->Theater != THEATER_SNOW || !Map.In_Radar(cell)) {
		return IM::TileKind::None;
	}
	return IM::Classify_Tile(
		true,
		static_cast<int>(Map[cell].ITType),
		static_cast<int>(IsometricTileTypeClass::Ice1Set),
		static_cast<int>(IsometricTileTypeClass::Ice2Set),
		static_cast<int>(IsometricTileTypeClass::Ice3Set),
		ICE_CRACKED,
		ICE_EDGE,
		ICE_COUNT);
}

bool Cell_Has_Bridge(Cell const & cell)
{
	if (!Map.In_Radar(cell)) {
		return false;
	}
	CellClass const & cc = Map[cell];
	return cc.IsUnderBridge || cc.IsBridgeDeck;
}

bool Weapon_Breaks_Ice(WeaponTypeClass const * weapon)
{
	if (weapon == nullptr || weapon->WarheadPtr == nullptr) {
		return false;
	}
	return weapon->WarheadPtr->IsWallDestroyer || weapon->WarheadPtr->IsFire;
}

IM::SelectionProfile Gather_Selection_Profile(bool include_force_attack)
{
	IM::SelectionProfile prof;
	if (Scen == nullptr || Scen->Theater != THEATER_SNOW || Rule == nullptr || PlayerPtr == nullptr || PlayerPtr->IsObserver) {
		return prof;
	}
	if (include_force_attack && Keyboard != nullptr) {
		prof.ForceAttack = Keyboard->Down(Options.KeyForceAttack1) || Keyboard->Down(Options.KeyForceAttack2);
	}
	bool const ice_destr = Scen->IsIceDestruction;
	for (int i = 0; i < CurrentObject.Count(); ++i) {
		ObjectClass const * obj = CurrentObject[i];
		if (obj == nullptr || !obj->IsActive || obj->IsInLimbo || !obj->Is_Techno()) {
			continue;
		}
		TechnoClass const * techno = static_cast<TechnoClass const *>(obj);
		if (techno->House == nullptr || !techno->House->Is_Player_Control()) {
			continue;
		}
		if (obj->RTTI == RTTI_UNIT) {
			UnitClass const * unit = static_cast<UnitClass const *>(obj);
			if (unit->Class != nullptr && !unit->IsSinking && !unit->IsFalling) {
				double const w = unit->Class->Weight;
				if (w >= Rule->IceBreakingWeight) {
					++prof.BreakingVehicleCount;
				} else if (w >= Rule->IceCrackingWeight) {
					++prof.CrackingVehicleCount;
				}
			}
		}
		if (ice_destr && !prof.HasIceBreakerWeapon) {
			WeaponDataStruct const * w0 = techno->Get_Class_Weapon_Data(0);
			WeaponDataStruct const * w1 = techno->Get_Class_Weapon_Data(1);
			if ((w0 != nullptr && Weapon_Breaks_Ice(w0->Weapon)) || (w1 != nullptr && Weapon_Breaks_Ice(w1->Weapon))) {
				prof.HasIceBreakerWeapon = true;
			}
		}
	}
	return prof;
}

bool Hover_UI_Busy(Point2D const & screen_mouse)
{
	if (Debug_Map || Scen == nullptr || Scen->Theater != THEATER_SNOW || PlayerPtr == nullptr || PlayerPtr->IsObserver || TacticalMap == nullptr) {
		return true;
	}
	if (Map.PendingObject != nullptr || Map.IsRepairMode || Map.IsSellMode || Map.IsPowerMode || Map.IsTargettingMode != SUPER_NONE) {
		return true;
	}
	if (Map.Is_Scrolling() || Beacon_Is_Placing() || Drop_LZ_Is_Placing() || PavePlan::Brush_Active() || BuildPlan::Is_Dragging()) {
		return true;
	}
	if (Hud_Wheel_Is_Open() || Hud_Panel_At(screen_mouse) || !Tactical_Screen_Rect().Is_Point_Within(screen_mouse)) {
		return true;
	}
	return false;
}

bool Resolve_Hovered_Ice(Cell & out_cell, IM::TileKind & out_tile, IM::HoverRisk & out_risk, Point2D & out_view_mouse)
{
	out_cell = CELL_NONE;
	out_tile = IM::TileKind::None;
	out_risk = IM::HoverRisk::None;
	if (MouseCursor == nullptr) {
		return false;
	}
	Point2D const screen_mouse = Get_Mouse_Point();
	if (Hover_UI_Busy(screen_mouse)) {
		return false;
	}
	out_view_mouse = Observer_Zoom_Screen_To_View(screen_mouse);
	Cell cell;
	Coord coord;
	ObjectClass * object = nullptr;
	bool fog = false;
	bool shadow = false;
	Map.Resolve_Point(out_view_mouse - TacticalRect.TopLeft, cell, coord, object, fog, shadow);
	if (!Map.In_Local_Radar(cell, true) || shadow || !Map[cell].IsMapped) {
		return false;
	}
	IM::TileKind const tile = Classify_Cell(cell);
	if (tile != IM::TileKind::Intact && tile != IM::TileKind::Cracked) {
		return false;
	}
	IM::SelectionProfile const prof = Gather_Selection_Profile(true);
	if (object != nullptr && !prof.ForceAttack) {
		return false;
	}
	IM::HoverRisk const risk = IM::Evaluate_Hover_Risk(tile, Cell_Has_Bridge(cell), prof);
	if (risk == IM::HoverRisk::None) {
		return false;
	}
	out_cell = cell;
	out_tile = tile;
	out_risk = risk;
	return true;
}

void Emit_Crack_FX(CrackEvent const & ev, float age, float now, float reduce)
{
	if (!Visible(ev.Pos) || !GpuCfx_Can_Record(20)) {
		return;
	}
	Coord ground = ev.Pos;
	ground.Z = Map.Get_Height_GL(ev.Pos);
	float sx = 0.0f;
	float sy = 0.0f;
	Project(ground, sx, sy);
	float const gdepth = Ground_Depth(ground, 1.2f);
	float const web_a = IM::Crack_Web_Alpha(age);

	// 1. Radiating deep-water fracture web snapping outward across the cracked diamond.
	if (web_a > 0.01f) {
		GpuCfxShape crack;
		crack.List = GPU_CFX_GROUND;
		crack.Blend = GPU_CFX_ALPHA;
		crack.Kind = GPU_CFX_SOIL;
		crack.Seed = IM::Hash01(ev.Seed, 11u);
		crack.Age = std::clamp(age / 0.24f, 0.0f, 1.0f);
		crack.Time = now;
		crack.R = 0.06f;
		crack.G = 0.14f;
		crack.B = 0.20f;
		crack.A = 0.92f * web_a;
		crack.P[2] = 2.0f;
		GpuCfx_Box(crack, sx + 0.5f, sy + 0.5f, 32.0f, 16.5f, gdepth);
	}

	// 2. Subtle frosted stress ring (alpha-blended snow dust & ice frost, never an additive glow).
	if (age < 0.85f) {
		float const u = std::clamp(age / 0.85f, 0.0f, 1.0f);
		float const rad = 11.0f + 24.0f * std::sqrt(u);
		float const ra = (1.0f - u) * (1.0f - u) * 0.34f * reduce;
		GpuCfxShape ring;
		ring.List = GPU_CFX_GROUND;
		ring.Blend = GPU_CFX_ALPHA;
		ring.Kind = GPU_CFX_RING;
		ring.Seed = IM::Hash01(ev.Seed, 23u);
		ring.Age = u;
		ring.Time = now;
		ring.R = 0.86f;
		ring.G = 0.92f;
		ring.B = 0.97f;
		ring.A = ra;
		ring.P[2] = 0.82f;
		ring.P[3] = 0.18f * (1.0f - 0.35f * u);
		GpuCfx_Box(ring, sx + 0.5f, sy + 0.5f, rad, rad * 0.52f, gdepth - 0.4f);
	}

	// 3. Subtle crisp crystal glint at the fracture center.
	if (age < 0.38f) {
		float const u = std::clamp(age / 0.38f, 0.0f, 1.0f);
		float const fa = (1.0f - u) * (1.0f - u) * reduce;
		GpuCfxShape glint;
		glint.List = GPU_CFX_WORLD;
		glint.Blend = GPU_CFX_ALPHA;
		glint.Kind = GPU_CFX_GLINT;
		glint.Seed = IM::Hash01(ev.Seed, 37u);
		glint.Age = 1.0f - u;
		glint.Time = now;
		glint.R = 0.88f;
		glint.G = 0.95f;
		glint.B = 1.00f;
		glint.A = 0.42f * fa;
		glint.P[0] = 6.5f;
		glint.P[1] = IM::Hash01(ev.Seed, 41u) * 3.14159265f;
		float const gr = 9.0f + 4.0f * u;
		GpuCfx_Box(glint, sx + 0.5f, sy - 2.0f, gr, gr * 0.85f, Depth(ground, 10.0f));
	}

	// 4. Upward burst of angular ice splinters and cold frost chips.
	if (age < 0.78f) {
		float const u = std::clamp(age / 0.78f, 0.0f, 1.0f);
		float const fade = 1.0f - std::clamp((u - 0.55f) / 0.45f, 0.0f, 1.0f);
		for (int i = 0; i < 8; ++i) {
			float const ang = (6.2831853f * static_cast<float>(i) / 8.0f) + IM::Hash01(ev.Seed, 100u + i) * 0.55f;
			float const spd = 16.0f + 20.0f * IM::Hash01(ev.Seed, 120u + i);
			float const lift = (15.0f + 16.0f * IM::Hash01(ev.Seed, 140u + i)) * (u * (1.0f - u) * 4.0f);
			float const cx = sx + std::cos(ang) * spd * u;
			float const cy = sy + std::sin(ang) * spd * 0.52f * u - lift;
			float const rad = 2.2f + 1.8f * IM::Hash01(ev.Seed, 160u + i);
			GpuCfxShape chip;
			chip.List = GPU_CFX_WORLD;
			chip.Blend = GPU_CFX_ALPHA;
			chip.Kind = GPU_CFX_SOIL;
			chip.Seed = IM::Hash01(ev.Seed, 180u + i);
			chip.Age = u;
			chip.Time = now;
			chip.R = 0.78f;
			chip.G = 0.88f;
			chip.B = 0.96f;
			chip.A = 0.88f * fade;
			chip.P[2] = 0.0f;
			GpuCfx_Box(chip, cx + 0.5f, cy + 0.5f, rad, rad * 0.65f, Depth(ground, 8.0f + lift));
		}
		// Fine frosty powder spray.
		GpuCfxShape spray;
		spray.List = GPU_CFX_WORLD;
		spray.Blend = GPU_CFX_ALPHA;
		spray.Kind = GPU_CFX_SPRAY;
		spray.Seed = IM::Hash01(ev.Seed, 240u);
		spray.Age = u;
		spray.Time = now;
		spray.R = 0.86f;
		spray.G = 0.92f;
		spray.B = 0.98f;
		spray.A = 0.54f * fade;
		spray.P[2] = 0.72f;
		float const sr = 12.0f + 15.0f * u;
		GpuCfx_Box(spray, sx + 0.5f, sy - 6.0f * u, sr, sr * 0.72f, Depth(ground, 10.0f));
	}
}

void Emit_Break_Cell_FX(Coord const & at, uint32_t seed, float age, float now, float reduce)
{
	if (!Visible(at) || !GpuCfx_Can_Record(24)) {
		return;
	}
	Coord ground = at;
	ground.Z = Map.Get_Height_GL(at);
	float sx = 0.0f;
	float sy = 0.0f;
	Project(ground, sx, sy);
	float const gdepth = Ground_Depth(ground, 1.0f);

	// 1. Upright freezing water splash plume erupting as the ice sheet collapses.
	if (age < 1.05f) {
		float const u = std::clamp(age / 1.05f, 0.0f, 1.0f);
		GpuCfxShape plume;
		plume.List = GPU_CFX_WORLD;
		plume.Blend = GPU_CFX_ALPHA;
		plume.Kind = GPU_CFX_SPLASH;
		plume.Seed = IM::Hash01(seed, 301u);
		plume.Age = u;
		plume.Time = now;
		plume.R = 0.76f;
		plume.G = 0.91f;
		plume.B = 1.00f;
		plume.A = 0.88f;
		plume.P[0] = 1.0f;
		plume.P[2] = 0.0f;
		plume.Upright = true;
		GpuCfx_Upright(plume, sx + 0.5f, sy + 2.0f, 22.0f, 38.0f, Depth(ground, 10.0f));
	}

	// 2. Surface foam and shock trough expanding across the opened freezing water.
	if (age < 2.2f) {
		float const u = std::clamp(age / 2.2f, 0.0f, 1.0f);
		GpuCfxShape foam;
		foam.List = GPU_CFX_GROUND;
		foam.Blend = GPU_CFX_ALPHA;
		foam.Kind = GPU_CFX_SPLASH;
		foam.Seed = IM::Hash01(seed, 311u);
		foam.Age = u;
		foam.Time = now;
		foam.R = 0.84f;
		foam.G = 0.95f;
		foam.B = 1.00f;
		foam.A = 0.76f;
		foam.P[2] = 1.0f;
		foam.P[3] = 0.14f;
		float const fr = 18.0f + 22.0f * std::sqrt(u);
		GpuCfx_Box(foam, sx + 0.5f, sy + 0.5f, fr, fr * 0.54f, gdepth);
	}

	// 3. Ballistic shattering ice chunks flying outward from the rupture (matte frosty chunks, no glowing core).
	if (age < 0.95f) {
		float const u = std::clamp(age / 0.95f, 0.0f, 1.0f);
		float const fade = 1.0f - std::clamp((u - 0.58f) / 0.42f, 0.0f, 1.0f);
		for (int i = 0; i < 6; ++i) {
			float const ang = (6.2831853f * static_cast<float>(i) / 6.0f) + IM::Hash01(seed, 330u + i) * 0.65f;
			float const spd = 20.0f + 24.0f * IM::Hash01(seed, 340u + i);
			float const peak = 20.0f + 20.0f * IM::Hash01(seed, 350u + i);
			float const lift = peak * (u * (1.0f - u) * 4.0f);
			float const cx = sx + std::cos(ang) * spd * u;
			float const cy = sy + std::sin(ang) * spd * 0.54f * u - lift;
			float const rad = 2.8f + 2.4f * IM::Hash01(seed, 360u + i);
			GpuCfxShape chunk;
			chunk.List = GPU_CFX_WORLD;
			chunk.Blend = GPU_CFX_ALPHA;
			chunk.Kind = GPU_CFX_SOIL;
			chunk.Seed = IM::Hash01(seed, 370u + i);
			chunk.Age = u;
			chunk.Time = now;
			chunk.R = 0.76f;
			chunk.G = 0.87f;
			chunk.B = 0.95f;
			chunk.A = 0.92f * fade;
			chunk.P[2] = 0.0f;
			GpuCfx_Box(chunk, cx + 0.5f, cy + 0.5f, rad, rad * 0.65f, Depth(ground, 10.0f + lift));
		}
	}

	// 4. Floating angular broken ice floes drifting radially and bobbing in the freezing hole.
	float const floe_a = IM::Break_Floe_Alpha(age);
	if (floe_a > 0.01f) {
		float const spread = IM::Break_Floe_Spread(age);
		for (int i = 0; i < 5; ++i) {
			float const ang = (6.2831853f * static_cast<float>(i) / 5.0f) + IM::Hash01(seed, 410u + i) * 0.55f;
			float const dist = 9.0f + 19.0f * spread + 5.0f * IM::Hash01(seed, 420u + i);
			float const bob = 1.4f * std::sin(3.1f * age + static_cast<float>(i) * 1.3f);
			float const fx = sx + std::cos(ang) * dist;
			float const fy = sy + std::sin(ang) * dist * 0.54f - bob;
			float const rad = 4.0f + 2.8f * IM::Hash01(seed, 430u + i);
			GpuCfxShape floe;
			floe.List = GPU_CFX_WORLD;
			floe.Blend = GPU_CFX_ALPHA;
			floe.Kind = GPU_CFX_SOIL;
			floe.Seed = IM::Hash01(seed, 440u + i);
			floe.Age = std::clamp(age / IL::BREAK_DURATION_S, 0.0f, 1.0f);
			floe.Time = now;
			floe.R = 0.74f;
			floe.G = 0.90f;
			floe.B = 0.99f;
			floe.A = 0.84f * floe_a;
			floe.P[2] = 0.0f;
			GpuCfx_Box(floe, fx + 0.5f, fy + 0.5f, rad, rad * 0.56f, Depth(ground, 3.0f + std::sin(ang) * 1.5f));
		}
	}

	// 5. Cold mist puff rising from the exposed freezing water.
	if (age < 2.6f) {
		float const u = std::clamp(age / 2.6f, 0.0f, 1.0f);
		float east = 1.0f;
		float north = 0.0f;
		IonStormClass::Render_Wind(east, north);
		GpuCfxShape mist;
		mist.List = GPU_CFX_WORLD;
		mist.Blend = GPU_CFX_ALPHA;
		mist.Kind = GPU_CFX_PUFF;
		mist.Seed = IM::Hash01(seed, 460u);
		mist.Age = u;
		mist.Time = now;
		mist.R = 0.84f;
		mist.G = 0.93f;
		mist.B = 1.00f;
		mist.A = 0.32f * std::sin(3.14159265f * u) * reduce;
		mist.P[0] = 14.0f + 16.0f * u;
		mist.P[2] = 0.45f;
		GpuCfx_Box(mist, sx + east * 8.0f * u, sy - 14.0f * u, mist.P[0], mist.P[0] * 0.72f, Depth(ground, 12.0f + 12.0f * u));
	}
}

void Emit_Refreeze_FX(RefreezeEvent const & ev, float age, float now, float reduce)
{
	if (!Visible(ev.Pos) || !GpuCfx_Can_Record(8)) {
		return;
	}
	float const alpha = IM::Refreeze_Alpha(age);
	if (alpha <= 0.01f) {
		return;
	}
	Coord ground = ev.Pos;
	ground.Z = Map.Get_Height_GL(ev.Pos);
	float sx = 0.0f;
	float sy = 0.0f;
	Project(ground, sx, sy);
	float const u = std::clamp(age / IL::REFREEZE_DURATION_S, 0.0f, 1.0f);

	GpuCfxShape ring;
	ring.List = GPU_CFX_GROUND;
	ring.Blend = GPU_CFX_SCREEN;
	ring.Kind = GPU_CFX_RING;
	ring.Seed = IM::Hash01(ev.Seed, 501u);
	ring.Age = u;
	ring.Time = now;
	ring.R = 0.70f;
	ring.G = 0.92f;
	ring.B = 1.00f;
	ring.A = 0.42f * alpha * reduce;
	ring.P[2] = 0.80f;
	ring.P[3] = 0.14f;
	float const rad = 26.0f - 14.0f * u;
	GpuCfx_Box(ring, sx + 0.5f, sy + 0.5f, rad, rad * 0.52f, Ground_Depth(ground, 1.0f));
}

}	// namespace

void IceFX::Note_Crack(Cell const & cell, Coord const & coord, bool by_vehicle)
{
	Check_Frame();
	CrackEvent & ev = _Cracks[_CrackHead];
	_CrackHead = (_CrackHead + 1) % IL::CRACK_POOL;
	ev = {};
	ev.Used = true;
	ev.FrameNum = Frame;
	ev.Start = -1.0f;
	ev.Seed = IM::Hash_U32((++_Serial * 0x9e3779b9u) ^ (static_cast<uint32_t>(cell.X) << 16) ^ static_cast<uint32_t>(cell.Y));
	ev.At = cell;
	ev.Pos = coord;
	ev.ByVehicle = by_vehicle;
}

void IceFX::Note_Break(Cell const * cells, int count, Coord const & center, bool by_vehicle)
{
	Check_Frame();
	if (cells == nullptr || count <= 0) {
		return;
	}
	IM::CellXY raw[4];
	int const capped = std::min(count, 4);
	for (int i = 0; i < capped; ++i) {
		raw[i] = { cells[i].X, cells[i].Y };
	}
	IM::CellXY unique[4];
	int const ucount = IM::Unique_Break_Cells(raw, capped, unique, 4);
	if (ucount <= 0) {
		return;
	}

	BreakEvent & ev = _Breaks[_BreakHead];
	_BreakHead = (_BreakHead + 1) % IL::BREAK_POOL;
	ev = {};
	ev.Used = true;
	ev.FrameNum = Frame;
	ev.Start = -1.0f;
	ev.Seed = IM::Hash_U32((++_Serial * 0x9e3779b9u) ^ (static_cast<uint32_t>(unique[0].X) << 16) ^ static_cast<uint32_t>(unique[0].Y));
	ev.CellCount = ucount;
	for (int i = 0; i < ucount; ++i) {
		ev.Cells[i] = Cell(unique[i].X, unique[i].Y);
	}
	ev.Center = center;
	ev.ByVehicle = by_vehicle;
	ev.WaveSent = false;
}

void IceFX::Note_Refreeze(Cell const & cell, Coord const & coord)
{
	Check_Frame();
	RefreezeEvent & ev = _Refreezes[_RefreezeHead];
	_RefreezeHead = (_RefreezeHead + 1) % IL::REFREEZE_POOL;
	ev = {};
	ev.Used = true;
	ev.FrameNum = Frame;
	ev.Start = -1.0f;
	ev.Seed = IM::Hash_U32((++_Serial * 0x9e3779b9u) ^ (static_cast<uint32_t>(cell.X) << 16) ^ static_cast<uint32_t>(cell.Y));
	ev.At = cell;
	ev.Pos = coord;
}

void IceFX::Render(void)
{
	if (!GpuCfx_Recording() || TacticalMap == nullptr || Scen == nullptr || Scen->Theater != THEATER_SNOW) {
		return;
	}
	Check_Frame();
	float const now = Clock();
	float const reduce = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? 0.45f : 1.0f;

	for (CrackEvent & ev : _Cracks) {
		if (!ev.Used) {
			continue;
		}
		float const age = Event_Age(ev);
		if (age < 0.0f || age >= IL::CRACK_DURATION_S) {
			ev.Used = false;
			continue;
		}
		Emit_Crack_FX(ev, age, now, reduce);
	}

	for (BreakEvent & ev : _Breaks) {
		if (!ev.Used) {
			continue;
		}
		float const age = Event_Age(ev);
		if (age < 0.0f || age >= IL::BREAK_DURATION_S) {
			ev.Used = false;
			continue;
		}
		if (!ev.WaveSent && Visible(ev.Center)) {
			ev.WaveSent = true;
			float const wx = static_cast<float>(ev.Center.X) / CELL_LEPTON_W;
			float const wy = static_cast<float>(ev.Center.Y) / CELL_LEPTON_H;
			float const scale = (ev.CellCount >= 4) ? 1.0f : 0.72f;
			WaterDisp::Impact(WaterDisp::Key(WaterDisp::SPLASH, ev.Seed), wx, wy, 0.58f * scale, 5.4f * scale, 0.75f * scale);
		}
		for (int i = 0; i < ev.CellCount; ++i) {
			if (!Map.In_Radar(ev.Cells[i])) {
				continue;
			}
			Coord const cell_coord = Map[ev.Cells[i]].Cell_Coord();
			Emit_Break_Cell_FX(cell_coord, ev.Seed ^ (static_cast<uint32_t>(i) * 0x45d9f3bu), age, now, reduce);
		}
	}

	for (RefreezeEvent & ev : _Refreezes) {
		if (!ev.Used) {
			continue;
		}
		float const age = Event_Age(ev);
		if (age < 0.0f || age >= IL::REFREEZE_DURATION_S) {
			ev.Used = false;
			continue;
		}
		Emit_Refreeze_FX(ev, age, now, reduce);
	}
}

void IceFX::Add_Lights(void)
{
	// Ice fractures are physical frost and water, not self-luminous; keep world lighting natural.
}

void IceFX::Shake(int & dx, int & dy)
{
	dx = 0;
	dy = 0;
	if (!AccessOptions.ScreenShake || TacticalMap == nullptr || Scen == nullptr || Scen->Theater != THEATER_SNOW) {
		return;
	}
	Check_Frame();
	float best = 0.0f;
	uint32_t seed = 0u;
	float age_best = 0.0f;
	Point2D const view(TacticalMap->TacPixelX + TacticalRect.Width / 2, TacticalMap->TacPixelY + TacticalRect.Height / 2);

	auto consider = [&](Coord const & at, float age, float dur, float amp, uint32_t ev_seed) {
		if (!Visible(at)) {
			return;
		}
		float const env = IM::Shake_Envelope(age, dur, amp);
		if (env <= best) {
			return;
		}
		Point2D const p = TacticalMap->Coord_To_Pixel_Absolute(at);
		float const dist = std::hypot(static_cast<float>(p.X - view.X), static_cast<float>(p.Y - view.Y));
		float const atten = 1.0f / (1.0f + (dist / 420.0f) * (dist / 420.0f));
		float const scaled = env * atten;
		if (scaled > best) {
			best = scaled;
			seed = ev_seed;
			age_best = age;
		}
	};

	for (CrackEvent & ev : _Cracks) {
		if (ev.Used && ev.Start >= 0.0f) {
			consider(ev.Pos, Event_Age(ev), IL::CRACK_SHAKE_S, 1.1f, ev.Seed);
		}
	}
	for (BreakEvent & ev : _Breaks) {
		if (ev.Used && ev.Start >= 0.0f) {
			consider(ev.Center, Event_Age(ev), IL::BREAK_SHAKE_S, (ev.CellCount >= 4) ? 2.4f : 1.7f, ev.Seed);
		}
	}
	if (best < 0.35f) {
		return;
	}
	float const phase = age_best * 42.0f + IM::Hash01(seed, 701u) * 6.2831853f;
	dx = static_cast<int>(std::lround(std::cos(phase) * best));
	dy = static_cast<int>(std::lround(std::sin(phase * 1.3f) * best * 0.75f));
}

char const * IceFX::Hover_Help_Text(Cell const & cell)
{
	if (Scen == nullptr || Scen->Theater != THEATER_SNOW || !Map.In_Local_Radar(cell, true)) {
		return nullptr;
	}
	IM::TileKind const tile = Classify_Cell(cell);
	if (tile != IM::TileKind::Intact && tile != IM::TileKind::Cracked) {
		return nullptr;
	}
	IM::SelectionProfile const prof = Gather_Selection_Profile(true);
	IM::HoverRisk const risk = IM::Evaluate_Hover_Risk(tile, Cell_Has_Bridge(cell), prof);
	return IM::Tooltip_Text(tile, risk);
}

void IceFX::Draw_Hover_Ground(Surface & composite)
{
	if (Scen == nullptr || Scen->Theater != THEATER_SNOW || Rule == nullptr || PlayerPtr == nullptr || PlayerPtr->IsObserver || Debug_Map) {
		return;
	}
	bool const reduce = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	float const pulse = 0.5f + 0.5f * std::sin(static_cast<float>(RenderInterp::Wall_Seconds()) * 5.2f);
	std::vector<BuildGridMark> marks;

	// 1. Highlight risky ice destination cells while a group MovePreview is active.
	if (MovePreview::Plan const * plan = MovePreview::Active_Plan()) {
		marks.reserve(plan->Orders.size());
		for (MovePreview::Order const & order : plan->Orders) {
			if (order.Unit == nullptr || order.Unit->RTTI != RTTI_UNIT || order.Shown == CELL_NONE) {
				continue;
			}
			UnitClass const * unit = static_cast<UnitClass const *>(order.Unit);
			if (unit->Class == nullptr || unit->Class->Weight < Rule->IceCrackingWeight) {
				continue;
			}
			IM::TileKind const tile = Classify_Cell(order.Shown);
			if (tile != IM::TileKind::Intact && tile != IM::TileKind::Cracked) {
				continue;
			}
			if (Cell_Has_Bridge(order.Shown)) {
				continue;
			}
			IM::HoverRisk const risk = (tile == IM::TileKind::Cracked || unit->Class->Weight >= Rule->IceBreakingWeight)
				? IM::HoverRisk::WillBreak
				: IM::HoverRisk::WillCrack;
			IM::MarkVisual const vis = IM::Mark_Style(risk, pulse, reduce);
			BuildGridMark m;
			m.X = order.Shown.X;
			m.Y = order.Shown.Y;
			m.Red = vis.Red;
			m.Green = vis.Green;
			m.Blue = vis.Blue;
			m.Cross = vis.Cross;
			m.FillAlpha = vis.FillAlpha;
			m.EdgeAlpha = vis.EdgeAlpha;
			m.Level = -1;
			marks.push_back(m);
		}
		if (!marks.empty()) {
			BuildGrid_Draw_Marks(composite, marks.data(), static_cast<int>(marks.size()));
		}
		return;
	}

	// 2. Highlight hovered ice cell and nearby cracked hazard cells when heavy vehicles or Ctrl-attack are active.
	Cell hovered;
	IM::TileKind tile = IM::TileKind::None;
	IM::HoverRisk risk = IM::HoverRisk::None;
	Point2D view_mouse;
	if (!Resolve_Hovered_Ice(hovered, tile, risk, view_mouse)) {
		return;
	}
	if (!IM::Is_Active_Risk(risk) && risk != IM::HoverRisk::CrackedNeutral) {
		return;
	}

	IM::MarkVisual const primary = IM::Mark_Style(risk, pulse, reduce);
	BuildGridMark hm;
	hm.X = hovered.X;
	hm.Y = hovered.Y;
	hm.Red = primary.Red;
	hm.Green = primary.Green;
	hm.Blue = primary.Blue;
	hm.Cross = primary.Cross;
	hm.FillAlpha = primary.FillAlpha;
	hm.EdgeAlpha = primary.EdgeAlpha;
	hm.Level = -1;
	marks.push_back(hm);

	if (IM::Is_Active_Risk(risk)) {
		IM::MarkVisual const near_vis = IM::Nearby_Cracked_Style(pulse, reduce);
		for (int dy = -2; dy <= 2; ++dy) {
			for (int dx = -2; dx <= 2; ++dx) {
				if (dx == 0 && dy == 0) {
					continue;
				}
				Cell const nb(hovered.X + dx, hovered.Y + dy);
				if (!Map.In_Local_Radar(nb, true) || !Map[nb].IsMapped || Cell_Has_Bridge(nb)) {
					continue;
				}
				if (Classify_Cell(nb) != IM::TileKind::Cracked) {
					continue;
				}
				BuildGridMark nm;
				nm.X = nb.X;
				nm.Y = nb.Y;
				nm.Red = near_vis.Red;
				nm.Green = near_vis.Green;
				nm.Blue = near_vis.Blue;
				nm.Cross = near_vis.Cross;
				nm.FillAlpha = near_vis.FillAlpha;
				nm.EdgeAlpha = near_vis.EdgeAlpha;
				nm.Level = -1;
				marks.push_back(nm);
			}
		}
	}

	BuildGrid_Draw_Marks(composite, marks.data(), static_cast<int>(marks.size()));
}

void IceFX::Draw_Hover_Hint(Surface & composite)
{
	if (MovePreview::Showing()) {
		return;
	}
	Cell hovered;
	IM::TileKind tile = IM::TileKind::None;
	IM::HoverRisk risk = IM::HoverRisk::None;
	Point2D view_mouse;
	if (!Resolve_Hovered_Ice(hovered, tile, risk, view_mouse)) {
		return;
	}
	char const * const tag = IM::Cursor_Tag(tile, risk);
	if (tag == nullptr) {
		return;
	}

	int x = view_mouse.X - TacticalRect.X + 22;
	int y = view_mouse.Y - TacticalRect.Y + 20;
	int const est_w = static_cast<int>(std::strlen(tag)) * 8 + 16;
	if (x + est_w > TacticalRect.Width - 8) {
		x = std::max(8, view_mouse.X - TacticalRect.X - est_w - 14);
	}
	if (y + 20 > TacticalRect.Height - 8) {
		y = std::max(8, view_mouse.Y - TacticalRect.Y - 22);
	}

	if (UnitInd_Active() && UnitInd_Text(Point2D(x, y), tag, IM::Tag_RGB(risk), 11.0f, 0)) {
		return;
	}

	char const * const scheme_name = (risk == IM::HoverRisk::WillBreak || risk == IM::HoverRisk::WeaponBreak)
		? "Red"
		: ((risk == IM::HoverRisk::WeaponCrack) ? "LightBlue" : "Gold");
	ColorScheme * scheme = Fetch_Scheme_By_Name(scheme_name);
	if (scheme == nullptr) {
		scheme = Fetch_Scheme_By_Name("White");
	}
	if (scheme == nullptr) {
		return;
	}
	TextPrintType const style = TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW);
	VideoUiScope scope;
	Video_Ui_Scope_Rect(TacticalRect.X + x - 4, TacticalRect.Y + y - 4, est_w + 16, 22);
	Fancy_Text_Print("%s", composite, TacticalRect, Point2D(x, y), scheme, TBLACK, style, tag);
}

void IceFX::Clear(void)
{
	for (CrackEvent & ev : _Cracks) {
		ev = {};
	}
	for (BreakEvent & ev : _Breaks) {
		ev = {};
	}
	for (RefreezeEvent & ev : _Refreezes) {
		ev = {};
	}
	_CrackHead = 0;
	_BreakHead = 0;
	_RefreezeHead = 0;
	_LastFrame = -1;
}
