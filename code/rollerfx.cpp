/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "rollerfx.h"

#include "_bench.h"
#include "_map.h"
#include "_tactica.h"
#include "accessoptions.h"
#include "ambience.h"
#include "bgfxbackend.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "damagefx.h"
#include "damagelook.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "edgescenery.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "idleanim.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "mechprint.h"
#include "overtype.h"
#include "renderinterp.h"
#include "rollerfxmath.h"
#include "scenario.h"
#include "tactical.h"
#include "techno.h"
#include "tertiary.h"
#include "tunnel.h"
#include "unit.h"
#include "unittype.h"
#include "vehicle3d.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <unordered_map>


namespace {

namespace RM = RollerFXMath;
namespace DL = DamageLook;

constexpr int EVENTS = 96;
constexpr int MAX_DRAWN = 360;			// Shapes a frame, every bite together.
constexpr size_t MAX_RIGS = 1024;
constexpr int NEVER = -100000;
constexpr float MESH_UNIT = 256.0f / 33.9411255f;	// Leptons.

constexpr float SPARK_HALF_PX = 0.55f;
constexpr float SPARK_A = 0.85f;
constexpr float EMBER_A = 0.50f;
constexpr float GLOW_PX = 7.0f;
constexpr float GLOW_A = 0.26f;
constexpr float DUST_LIFE = 36.0f;		// Frames.
constexpr float DUST_PX0 = 2.5f, DUST_PX1 = 8.0f;
constexpr float DUST_A = 0.26f;
constexpr float CLOD_A = 0.85f;
constexpr float DEPTH_BIAS = 20.0f;		// As shaderfx.h Impact::HIT_DEPTH_BIAS: on the drum's face.

struct Rig
{
	UnitClass const * Object = nullptr;		// Compared only.
	RM::Drum Drum;
	double Clock = 0.0;
	bool HasClock = false;
	int FirstBite = NEVER;
	int LastBite = NEVER;
	RM::StuffType Stuff = RM::STUFF_FLESH;
};

struct Event
{
	Coord At;						// On the pinch line, at the side the target is.
	float FX = 1.0f, FY = 0.0f;		// The way the nose points, in world coordinates.
	int Ground = 0;
	int Frame = 0;
	uint32_t Seed = 0;
	RM::StuffType Stuff = RM::STUFF_FLESH;
	bool Used = false;
};

std::unordered_map<int, Rig> _Rigs;		// By unit ID.
Event _Events[EVENTS];
int _Head = 0;
int _Drawn = 0;
int _LastFrame = -1;

// Benchmark runs only, for the log line.
int _Bites[4] = {};
long long _Shapes = 0;
int _Calls = 0;
int _LoggedFrame = -1;


/*
 * Real seconds that stand still as soon as the game does: RenderInterp::Wall_Seconds needs half a second to notice a
 * pause, and its game time runs with the game speed, which the drums must not.
 */
double Spin_Clock(void)
{
	static double _Wall = 0.0;
	static double _Game = 0.0;
	static double _Still = 0.0;
	static double _Spin = 0.0;

	double const wall = RenderInterp::Wall_Seconds();
	double const game = RenderInterp::Game_Seconds();
	double const dt = std::max(0.0, wall - _Wall);
	_Still = (game != _Game) ? 0.0 : _Still + dt;
	if (_Still < 0.1) {
		_Spin += dt;
	}
	_Wall = wall;
	_Game = game;
	return(_Spin);
}


Rig & Rig_Of(UnitClass const & unit)
{
	if (_Rigs.size() > MAX_RIGS) {
		_Rigs.clear();
	}
	Rig & rig = _Rigs[unit.ID];
	if (rig.Object != &unit) {
		rig = Rig();
		rig.Object = &unit;
	}
	return(rig);
}


// What the player may see at a point (shaderfx.cpp's rule).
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
	if (MainWindow && ((!Map.In_Local_Radar(cell, true) && !EdgeScenery::Shows(cell)) || Map.Is_Shrouded_Apparent(c))) {
		return(false);
	}
	return(Scen == nullptr || !Scen->Special.IsFogOfWar || !Map.Is_Fogged_Apparent(c));
}


void Project(Coord const & c, float & x, float & y)
{
	Point2D p(0, 0);
	TacticalMap->Coord_To_Pixel(c, p);
	x = static_cast<float>(p.X) + 0.5f;
	y = static_cast<float>(p.Y) + 0.5f;
}


float Depth(Coord const & c, float bias)
{
	return(-static_cast<float>(Tactical::Z_Lepton_To_Pixel(c.Z)) - bias);
}


RM::StuffType Stuff_Of_Material(int material)
{
	switch (material) {
		case DL::MATERIAL_CONCRETE:
		case DL::MATERIAL_ROCK:
		case DL::MATERIAL_DECK:
			return(RM::STUFF_MASONRY);
		case DL::MATERIAL_WOOD:
			return(RM::STUFF_WOOD);
		default:
			return(RM::STUFF_METAL);
	}
}


RM::StuffType Stuff_Of(AbstractClass const * target)
{
	switch (target->RTTI) {
		case RTTI_CELL: {
			OverlayType const overlay = static_cast<CellClass const *>(target)->Overlay;
			if (overlay == OVERLAY_NONE) {
				return(RM::STUFF_FLESH);
			}
			if (overlay == OVERLAY_SANDBAG_WALL) {
				return(RM::STUFF_WOOD);		// Brown dust and clods, no sparks.
			}
			int const kind = (overlay == OVERLAY_FENCE || overlay == OVERLAY_BARBWIRE_WALL) ? DL::KIND_FENCE : DL::KIND_WALL;
			return(Stuff_Of_Material(DL::Material_Of(static_cast<int>(OverlayTypes[overlay]->Armor), kind, false)));
		}
		case RTTI_BUILDING:
			return(Stuff_Of_Material(DamageFX::Structure_Material(*static_cast<BuildingClass const *>(target)->Class)));
		case RTTI_INFANTRY:
			return(static_cast<InfantryClass const *>(target)->Class->IsCyborg ? RM::STUFF_METAL : RM::STUFF_FLESH);
		case RTTI_UNIT:
			return(Ambience::Is_Lifeform(static_cast<TechnoClass const *>(target)) ? RM::STUFF_FLESH : RM::STUFF_METAL);
		default:
			return(RM::STUFF_METAL);
	}
}


// The target's centre, or a structure's footprint cell nearest the vehicle.
Coord Near_Point(TechnoClass const & unit, AbstractClass const * target)
{
	Coord point = target->Center_Coord();
	if (target->RTTI != RTTI_BUILDING) {
		return(point);
	}
	BuildingClass const * building = static_cast<BuildingClass const *>(target);
	Coord const center = unit.Center_Coord();
	double best = 0.0;
	bool found = false;
	for (Cell const * list = building->Occupy_List(); list != NULL && *list != REFRESH_EOL; list++) {
		Coord const at = Cell(building->PositionCell + *list).As_Coord();
		double const d = std::hypot(double(at.X - center.X), double(at.Y - center.Y));
		if (!found || d < best) {
			best = d;
			point = at;
			found = true;
		}
	}
	return(point);
}


Coord World(Event const & e, RM::Offset const & o)
{
	Coord c = e.At;
	c.X += static_cast<int>(-e.FX * o.Back - e.FY * o.Side);
	c.Y += static_cast<int>(-e.FY * o.Back + e.FX * o.Side);
	c.Z += static_cast<int>(o.Up);
	return(c);
}


void Draw_Streaks(Event const & e, RM::Throw const & t, uint32_t salt, int count, float age, float now, float a, bool ember)
{
	for (int i = 0; i < count && _Drawn < MAX_DRAWN; i++) {
		RM::Grain const g = RM::Grain_At(t, e.Seed ^ salt, i, count, age);
		if (!g.Live) {
			continue;
		}
		Coord const head = World(e, g.Head);
		if (head.Z < e.Ground) {
			continue;
		}
		float hx, hy, tx, ty;
		Project(head, hx, hy);
		Project(World(e, g.Tail), tx, ty);
		if (std::abs(hx - tx) + std::abs(hy - ty) < 0.5f) {
			tx = hx;
			ty = hy - 1.0f;
		}
		float const cool = 1.0f - g.Left;
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_SCREEN;
		s.Kind = GPU_CFX_TRACER;
		s.Time = now;
		s.R = 1.0f - (ember ? 0.35f * cool : 0.0f);
		s.G = ember ? 0.50f - 0.32f * cool : 0.90f - 0.44f * cool;
		s.B = ember ? 0.14f - 0.10f * cool : 0.62f - 0.50f * cool;
		s.A = std::min(1.0f, a * (0.25f + 0.75f * g.Left) * std::min(1.0f, g.Left / 0.2f));
		s.P[1] = SPARK_HALF_PX;
		float const z = Depth(head, DEPTH_BIAS);
		GpuCfx_Line(s, tx, ty, hx, hy, SPARK_HALF_PX + 2.0f, 1.0f, z, z);
		_Drawn++;
	}
}


void Draw_Puff(Coord const & at, float rad, float squash, float soft, float seed, float u, float now, float r, float g, float b, float a, float bias)
{
	if (_Drawn >= MAX_DRAWN) {
		return;
	}
	float x, y;
	Project(at, x, y);
	GpuCfxShape s;
	s.List = GPU_CFX_WORLD;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_PUFF;
	s.Seed = seed;
	s.Age = u;
	s.Time = now;
	s.R = r;
	s.G = g;
	s.B = b;
	s.A = std::min(1.0f, a);
	s.P[0] = rad;
	s.P[2] = soft;
	GpuCfx_Box(s, x, y, rad, rad * squash, Depth(at, bias));
	_Drawn++;
}


void Draw_Event(Event const & e, float age, float now, float dev, int level, float const (&shade)[3], float night_a)
{
	RM::Load const load = RM::Load_Of(e.Stuff, e.Seed, level);

	if (load.Dust > 0 && age < DUST_LIFE) {
		float const u = age / DUST_LIFE;
		float const h = RM::Hash(e.Seed, 21u);
		RM::Offset o;
		o.Back = -10.0f + 45.0f * u;
		o.Side = (h * 2.0f - 1.0f) * RM::PINCH_JITTER * (1.0f + u);
		o.Up = -20.0f + 46.0f * u;
		bool const wood = e.Stuff == RM::STUFF_WOOD;
		float const a = DUST_A * std::min(1.0f, u / 0.15f) * (1.0f - u) * night_a * dev;
		Draw_Puff(World(e, o), DUST_PX0 + (DUST_PX1 - DUST_PX0) * std::sqrt(u), 0.75f, 0.7f, h, u, now,
			(wood ? 0.50f : 0.62f) * shade[0], (wood ? 0.40f : 0.59f) * shade[1], (wood ? 0.30f : 0.54f) * shade[2], a, 18.0f);
	}
	for (int i = 0; i < load.Clods; i++) {
		RM::Grain const g = RM::Grain_At(RM::CLOD, e.Seed ^ 0x51EDu, i, load.Clods, age);
		if (!g.Live) {
			continue;
		}
		Coord const at = World(e, g.Head);
		if (at.Z < e.Ground) {
			continue;
		}
		float const h = RM::Hash(e.Seed, 31u + static_cast<uint32_t>(i));
		float const tone = 0.75f + 0.5f * h;
		bool const wood = e.Stuff == RM::STUFF_WOOD;
		Draw_Puff(at, 0.8f + 0.8f * h, 1.0f, 0.15f, h, 0.0f, now,
			(wood ? 0.26f : 0.27f) * tone * shade[0], (wood ? 0.19f : 0.25f) * tone * shade[1], (wood ? 0.12f : 0.22f) * tone * shade[2],
			CLOD_A * std::min(1.0f, g.Left / 0.25f) * dev, 14.0f);
	}

	if (load.Glow && age < 2.0f * RM::PERIOD && _Drawn < MAX_DRAWN) {
		float x, y;
		Project(e.At, x, y);
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_SCREEN;
		s.Kind = GPU_CFX_GLOW;
		s.Time = now;
		s.R = 1.0f;
		s.G = 0.56f;
		s.B = 0.20f;
		s.A = GLOW_A * RM::Glow_Level(age) * dev * (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED ? 0.5f : 1.0f);
		s.P[1] = 1.4f;
		GpuCfx_Box(s, x, y, GLOW_PX, GLOW_PX * 0.8f, Depth(e.At, DEPTH_BIAS));
		_Drawn++;
	}
	Draw_Streaks(e, RM::EMBER, 0xE3B3u, load.Embers, age, now, EMBER_A * dev, true);
	Draw_Streaks(e, RM::SPARK, 0u, load.Sparks, age, now, SPARK_A * dev, false);
}


void Render_Frame(void)
{
	_Drawn = 0;
	if (TacticalMap == nullptr || !GpuCfx_Recording()) {
		return;
	}
	if (_LastFrame >= 0 && (Frame < _LastFrame || Frame - _LastFrame > 30)) {
		for (Event & e : _Events) {
			e.Used = false;
		}
	}
	_LastFrame = Frame;
	float const dev = Dev_Look(DEVLOOK_COMBAT);
	if (dev <= 0.0f) {
		return;
	}
	int const level = std::clamp(static_cast<int>(Options.ImpactSparks), 0, 2);
	float const now = static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 10000.0));
	float const alpha = std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	float tint[3];
	float shade[3];
	IonStormClass::Render_Night_Tint(tint);
	NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, shade);
	float const night_a = NightShade::Alpha(NightShade::Luma(shade));
	for (Event & e : _Events) {
		if (!e.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - e.Frame) + alpha;
		if (age > RM::GRAIN_LIFE_MAX) {
			e.Used = false;
			continue;
		}
		if (age >= 0.0f && Visible(e.At) && GpuCfx_Can_Record(16)) {
			Draw_Event(e, age, now, dev, level, shade, night_a);
		}
	}
}

}


bool RollerFX::Is_Bite(TechnoClass const * source, WarheadTypeClass const * warhead)
{
	return(source != nullptr && source->IsActive && source->Is_Contact_Bite(warhead));
}


void RollerFX::Bite(TechnoClass const & techno, AbstractClass const * target)
{
	if (target == nullptr || techno.RTTI != RTTI_UNIT || TacticalMap == nullptr) {
		return;
	}
	UnitClass const & unit = static_cast<UnitClass const &>(techno);
	RM::StuffType const stuff = Stuff_Of(target);
	_Bites[stuff]++;
	if (MainWindow && !Debug_Map && const_cast<UnitClass &>(unit).Visual_Character() == VISUAL_HIDDEN) {
		return;
	}

	Rig & rig = Rig_Of(unit);
	if (Frame < rig.LastBite || static_cast<float>(Frame - rig.LastBite) > RM::SHUDDER_HOLD + RM::SHUDDER_FADE || rig.Stuff != stuff) {
		rig.FirstBite = Frame;
	}
	rig.LastBite = Frame;
	rig.Stuff = stuff;
	if (stuff == RM::STUFF_FLESH || !GpuCfx_Recording()) {
		return;
	}

	// The pinch line as the body is drawn: with the ramp under it and its pitch while it levels out of the ground.
	float const heading = unit.PrimaryFacing.Current().As_Radian32();
	float const fx = std::cos(heading);
	float const fy = -std::sin(heading);
	Coord const center = unit.Center_Coord();
	Coord const point = Near_Point(unit, target);
	float const side = std::clamp(static_cast<float>(point.X - center.X) * -fy + static_cast<float>(point.Y - center.Y) * fx, -RM::PINCH_SIDE, RM::PINCH_SIDE);
	Matrix3D hull = unit.Locomotion->Draw_Matrix(NULL);
	Vehicle3D::Shown_Hull(unit, hull);
	Vector3 const nose = hull.Rotate_Vector(Vector3(RM::PINCH_FORWARD, -side, RM::PINCH_UP)) + hull.Get_Translation() * MESH_UNIT;

	Event & e = _Events[_Head];
	_Head = (_Head + 1) % EVENTS;
	e.At = unit.Render_Coord() + Coord(static_cast<int>(nose.X), static_cast<int>(-nose.Y), static_cast<int>(nose.Z));
	e.FX = fx;
	e.FY = fy;
	e.Ground = Map.Get_Height_GL(e.At);
	e.Frame = Frame;
	e.Seed = HitSparksMath::Mix(static_cast<uint32_t>(unit.ID) * 2654435761u, static_cast<uint32_t>(Frame));
	e.Stuff = stuff;
	e.Used = true;
}


namespace {

// Turns the drums on by the time since they were last drawn.
RM::Drum const & Turn_Drums(UnitClass const & unit, int count, double step)
{
	Rig & rig = Rig_Of(unit);
	double const clock = Spin_Clock();
	if (rig.HasClock && clock > rig.Clock) {
		TunnelLocomotionClass const * tunnel = dynamic_cast<TunnelLocomotionClass const *>(unit.Locomotion.GetInterfacePtr());
		double speed = 0.0;
		double yaw16 = 0.0;
		if (!RenderInterp::Turn_Motion(&unit, speed, yaw16)) {
			speed = unit.Locomotion->Is_Moving_Now() ? RM::TRAVEL_SPEED : 0.0;
		}
		RM::DriveType const drive = RM::Drive(unit.Is_Immobilized() || unit.IsInLimbo, unit.Has_Contact_Tertiary() && unit.TertiaryTarget != NULL,
			tunnel != NULL && tunnel->Is_Burrowing(), speed);
		RM::Advance(rig.Drum, drive, clock - rig.Clock, count, step);
	}
	rig.Clock = clock;
	rig.HasClock = true;
	return(rig.Drum);
}

}


int RollerFX::Drum_Variant(UnitClass const & unit, int count)
{
	return(RM::Variant(Turn_Drums(unit, count, RM::MAX_STEP), count));
}


float RollerFX::Drum_Angle(UnitClass const & unit)
{
	return(RM::Angle(Turn_Drums(unit, RM::GROOVE_VARIANTS, RM::MODEL_STEP)));
}


void RollerFX::Pose(UnitClass const & unit, IdleAnim::DrawPose & pose)
{
	if (_Rigs.empty()) {
		return;
	}
	auto const it = _Rigs.find(unit.ID);
	if (it == _Rigs.end() || it->second.Object != &unit || Frame < it->second.LastBite) {
		return;
	}
	Rig const & rig = it->second;
	float const behind = static_cast<float>(RenderInterp::Behind());
	float const pitch = RM::Shudder_Pitch(rig.Stuff)
		* RM::Shudder_Level(static_cast<float>(Frame - rig.FirstBite) - behind, static_cast<float>(Frame - rig.LastBite) - behind);
	if (pitch < 0.001f) {
		return;
	}
	double const clock = Spin_Clock();
	float const offset = static_cast<float>(unit.ID & 15);
	pose.Active = true;
	pose.Rotates = true;
	pose.Pitch += pitch * RM::Shudder_Wave(clock, offset);
	pose.Roll += 0.4f * pitch * RM::Shudder_Wave(clock * 0.83, offset + 2.0f);
}


void RollerFX::Render(void)
{
	Render_Frame();
	if (Benches == nullptr) {
		return;
	}
	_Calls++;
	_Shapes += _Drawn;
	if ((Frame & 127) == 0 && Frame != _LoggedFrame) {
		if (_Bites[0] + _Bites[1] + _Bites[2] + _Bites[3] > 0 || _Shapes > 0) {
			DebugString("BENCH rollers frame=%d bites flesh=%d metal=%d masonry=%d wood=%d shapes=%.1f\n", Frame,
				_Bites[RM::STUFF_FLESH], _Bites[RM::STUFF_METAL], _Bites[RM::STUFF_MASONRY], _Bites[RM::STUFF_WOOD],
				static_cast<double>(_Shapes) / _Calls);
		}
		_LoggedFrame = Frame;
		std::fill(std::begin(_Bites), std::end(_Bites), 0);
		_Shapes = 0;
		_Calls = 0;
	}
}


void RollerFX::Clear(void)
{
	_Rigs.clear();
	for (Event & e : _Events) {
		e.Used = false;
	}
	_Head = 0;
	_LastFrame = -1;
}
