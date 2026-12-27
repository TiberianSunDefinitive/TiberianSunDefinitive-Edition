/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * Sharp sparks off struck vehicles and structures (hitsparks.h). Render-only: reads the objects and
 * weapons it is handed and hands plain values to gpucfx.h. Never changes game state, never draws a
 * simulation random number.
 */

#include "always.h"

#include "hitsparks.h"

#include "hitsparksmath.h"

#include "_bench.h"
#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "accessoptions.h"
#include "ambience.h"
#include "bench.h"
#include "building.h"
#include "builtype.h"
#include "bullettype.h"
#include "cell.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "edgescenery.h"
#include "fxaudio.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "laser.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "tactical.h"
#include "techno.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>
#include <cmath>
#include <cstdint>


namespace {

namespace HM = HitSparksMath;

static constexpr int EVENTS = 192;
static constexpr int MAX_DRAWN = 1200;			// Streaks and arc pieces a frame, every event together.
// Height of the hit above the object's position (leptons): low and high bounds by kind.
static constexpr int UNIT_LIFT_MIN = 10, UNIT_LIFT_MAX = 70;
static constexpr int BUILDING_LIFT_MIN = 16, BUILDING_LIFT_MAX = 200;
static constexpr int AIR_LIFT_MIN = 0, AIR_LIFT_MAX = 40;
// Looks.
static constexpr float FIRE_HALF_PX = 0.7f;
static constexpr float FIRE_A = 1.0f;
static constexpr float ARC_CORE_PX = 0.55f;
static constexpr float ARC_GLOW_PX = 1.5f;
static constexpr float ARC_JAG_PX = 0.7f;
static constexpr float ARC_A = 0.95f;
static constexpr float DEPTH_BIAS = 20.0f;		// As shaderfx.h Impact::HIT_DEPTH_BIAS: on the object's face.
static constexpr float REDUCED = 0.55f;			// Arc strength kept with Reduce flashes.

struct Event
{
	Coord At;
	int Ground = 0;
	int Frame = 0;
	uint32_t Seed = 0;
	float Facing = 0.0f;		// World angle from the hit toward where the shot came from.
	HM::Plan Plan;
	bool Used = false;
};

Event _Events[EVENTS];
int _Head = 0;
int _Drawn = 0;
int _LastFrame = -1;


int Level(void)
{
	return std::clamp(Options.ImpactSparks, 0, 2);
}


// What the player may see at a point (shaderfx.cpp's rule).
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


uint32_t Coord_Key(Coord const & c)
{
	return static_cast<uint32_t>(c.X) * 73856093u ^ static_cast<uint32_t>(c.Y) * 19349663u ^ static_cast<uint32_t>(c.Z) * 83492791u;
}


// The weapon of the firer that carries this warhead (elite weapons included), or null.
WeaponTypeClass const * Weapon_Of(TechnoClass const * source, WarheadTypeClass const * warhead)
{
	if (source == nullptr || !source->IsActive || warhead == nullptr) {
		return nullptr;
	}
	for (int which = 0; which < 2; which++) {
		WeaponDataStruct const * data = source->Get_Class_Weapon_Data(which);
		if (data != nullptr && data->Weapon != nullptr && data->Weapon->WarheadPtr == warhead) {
			return data->Weapon;
		}
	}
	return nullptr;
}


HM::Shot Read_Shot(WeaponTypeClass const * weapon, WarheadTypeClass const * warhead, TechnoClass const * source, int damage)
{
	HM::Shot s;
	s.Damage = damage;
	if (weapon != nullptr) {
		s.Laser = weapon->IsLaser;
		s.BigLaser = weapon->IsBigLaser;
		s.Railgun = weapon->IsRailgun;
		s.Sonic = weapon->IsSonic;
		s.FireStream = weapon->UseFireParticles;
		s.Repair = weapon->UseSparkParticles || weapon->Attack < 0;
		s.Homing = weapon->Bullet != nullptr && weapon->Bullet->ROT > 0;
		s.Damage = weapon->Attack;
	}
	if (source != nullptr && source->IsActive && source->RTTI == RTTI_UNIT) {
		UnitClass const * unit = static_cast<UnitClass const *>(source);
		s.Discharge = unit->Class != nullptr && unit->Class->IsJellyfish;
	}
	if (warhead != nullptr) {
		s.Fire = warhead->IsFire;
		s.Sparky = warhead->IsSparky;
		s.Conventional = warhead->IsConventional;
		s.Emp = warhead->IsEMEffect;
		s.IonCannon = (Rule != nullptr && warhead == Rule->IonCannonWarhead);
		s.Firestorm = (Rule != nullptr && warhead == Rule->FirestormWarhead);
	}
	if (damage < 0) {
		s.Repair = true;
	}
	return s;
}


/*
 * Where a shot from 'start' that ended at 'end' strikes a body of 'radius' round 'center' (HitSparksMath::Place_Hit),
 * lifted into the body's height range. False when the shot did not strike the body (only its splash reached it).
 * 'splash' comes back true for an area strike's victim, placed on its side facing 'end'.
 */
bool Hit_Point(Coord const & center, float radius, Coord const & start, Coord const & end, bool on_footprint, bool area,
	int lift_min, int lift_max, Coord & at, bool & splash)
{
	HM::Spot const s = HM::Place_Hit(static_cast<float>(center.X), static_cast<float>(center.Y), radius,
		static_cast<float>(start.X), static_cast<float>(start.Y), static_cast<float>(end.X), static_cast<float>(end.Y), on_footprint, area);
	if (!s.Show) {
		return false;
	}
	at.X = static_cast<int>(s.X);
	at.Y = static_cast<int>(s.Y);
	at.Z = s.Splash ? end.Z + static_cast<int>(static_cast<float>(center.Z - end.Z) * s.T)
		: start.Z + static_cast<int>(static_cast<float>(end.Z - start.Z) * s.T);
	at.Z = std::clamp(at.Z, center.Z + lift_min, center.Z + lift_max);
	splash = s.Splash;
	return true;
}


// The blast fell on a cell of this structure's footprint (combat.cpp Explosion_Damage counts that as a direct hit).
bool On_Footprint(Coord const & blast, unsigned id)
{
	Cell const cell = blast.As_Cell();
	if (!Map.In_Radar(cell)) {
		return false;
	}
	BuildingClass const * b = Map[cell].Cell_Building();
	return b != nullptr && static_cast<unsigned>(b->ID) == id;
}


// The last shot recorded through Struck: one shot (one Explosion_Damage call) records one event at most.
struct LastShot
{
	int Frame = -1;
	Coord Blast;
	void const * Warhead = nullptr;
	void const * Source = nullptr;
};
LastShot _Last;


void Lifts(int rtti, int & lo, int & hi)
{
	if (rtti == RTTI_BUILDING) {
		lo = BUILDING_LIFT_MIN;
		hi = BUILDING_LIFT_MAX;
	} else if (rtti == RTTI_AIRCRAFT) {
		lo = AIR_LIFT_MIN;
		hi = AIR_LIFT_MAX;
	} else {
		lo = UNIT_LIFT_MIN;
		hi = UNIT_LIFT_MAX;
	}
}


// The beam a laser shot is drawn with: the newest draw that ends at the blast.
LaserDrawClass const * Beam_To(Coord const & blast)
{
	for (int i = LaserDrawClass::LaserDraws.Count() - 1; i >= 0; i--) {
		LaserDrawClass const * l = LaserDrawClass::LaserDraws[i];
		if (l != nullptr && std::abs(l->End.X - blast.X) <= 32 && std::abs(l->End.Y - blast.Y) <= 32) {
			return l;
		}
	}
	return nullptr;
}


void Record(Coord const & at, Coord const & from, HM::Plan const & plan, uint32_t id)
{
	Event & e = _Events[_Head];
	_Head = (_Head + 1) % EVENTS;
	e.At = at;
	e.Ground = Map.Get_Height_GL(at);
	e.Frame = Frame;
	e.Seed = HM::Mix(id * 2654435761u ^ Coord_Key(at), static_cast<uint32_t>(Frame));
	float const fx = static_cast<float>(from.X - at.X);
	float const fy = static_cast<float>(from.Y - at.Y);
	e.Facing = (std::abs(fx) + std::abs(fy) > 1.0f) ? std::atan2(fy, fx) : 6.2831853f * HM::Hash(e.Seed, 7u);
	e.Plan = plan;
	e.Used = true;
	if (Options.IsFoleyDestruction) {
		int imp_kind = (plan.Arcs > 0) ? static_cast<int>(FxAudio::IMP_EMP)
			: (plan.Kind == HM::KIND_FIRE ? static_cast<int>(FxAudio::IMP_FIRESTORM) : static_cast<int>(FxAudio::IMP_ARMOR));
		Ambience::On_Hit_Impact(at, imp_kind, (Level() >= 2) ? 1.0f : 0.78f);
	}
}


Coord Offset(Coord const & at, HM::Point3 const & p)
{
	Coord c = at;
	c.X += static_cast<int>(p.X);
	c.Y += static_cast<int>(p.Y);
	c.Z += static_cast<int>(p.Z);
	return c;
}


void Draw_Fire(Event const & e, float age, float now, float dev)
{
	HM::Plan const & p = e.Plan;
	int const bursts = HM::Bursts(p.Hold);
	float const life_max = HM::FIRE_LIFE_MAX * p.Life;
	for (int k = 0; k < bursts; k++) {
		float const a = age - static_cast<float>(k * HM::BURST_PERIOD);
		if (a < 0.0f) {
			break;
		}
		if (a >= life_max) {
			continue;
		}
		uint32_t const seed = HM::Mix(e.Seed, 1000u + static_cast<uint32_t>(k));
		for (int i = 0; i < p.Fire && _Drawn < MAX_DRAWN; i++) {
			HM::Streak const s = HM::Fire_Streak(seed, i, a, e.Facing, p.Speed, p.Life);
			if (!s.Live) {
				continue;
			}
			Coord const head = Offset(e.At, s.Head);
			if (head.Z < e.Ground) {
				continue;
			}
			Coord const tail = Offset(e.At, s.Tail);
			float hx, hy, tx, ty;
			Project(head, hx, hy);
			Project(tail, tx, ty);
			if (std::abs(hx - tx) + std::abs(hy - ty) < 0.5f) {
				ty = hy - 1.0f;
				tx = hx;
			}
			// White hot at first, cooling to orange.
			float const cool = 1.0f - s.Left;
			GpuCfxShape c;
			c.List = GPU_CFX_LIGHT;
			c.Blend = GPU_CFX_SCREEN;
			c.Kind = GPU_CFX_TRACER;
			c.Time = now;
			c.R = 1.0f;
			c.G = 0.94f - 0.42f * cool;
			c.B = 0.74f - 0.60f * cool;
			c.A = std::min(1.0f, FIRE_A * (0.35f + 0.65f * s.Left) * dev);
			c.P[1] = FIRE_HALF_PX;
			float const z = Depth(head, DEPTH_BIAS);
			GpuCfx_Line(c, tx, ty, hx + 0.5f, hy + 0.5f, FIRE_HALF_PX + 2.0f, 1.0f, z, z);
			_Drawn++;
		}
	}
}


void Draw_Arcs(Event const & e, int tick, float now, float dev)
{
	HM::Plan const & p = e.Plan;
	if (p.Arcs <= 0 || tick < 0 || static_cast<float>(tick) >= static_cast<float>(p.Hold) + HM::ARC_TAIL) {
		return;
	}
	bool const reduced = AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED;
	// Reduce flashes: each shape holds two frames and none goes dark between.
	int const shape_tick = reduced ? tick / 2 : tick;
	float const tail = std::clamp((static_cast<float>(p.Hold) + HM::ARC_TAIL - static_cast<float>(tick)) / HM::ARC_TAIL, 0.0f, 1.0f);
	float const strength = ARC_A * tail * dev * (reduced ? REDUCED : 1.0f);
	for (int j = 0; j < p.Arcs; j++) {
		HM::Point3 pts[HM::ARC_POINTS];
		if (!HM::Arc_Shape(e.Seed, j, shape_tick, e.Facing, pts) && !reduced) {
			continue;
		}
		if (reduced) {
			HM::Arc_Shape(HM::Mix(e.Seed, 77u), j, shape_tick, e.Facing, pts);
		}
		float px[HM::ARC_POINTS];
		float py[HM::ARC_POINTS];
		float pz[HM::ARC_POINTS];
		for (int k = 0; k < HM::ARC_POINTS; k++) {
			Coord c = Offset(e.At, pts[k]);
			c.Z = std::max(c.Z, e.Ground);
			Project(c, px[k], py[k]);
			pz[k] = Depth(c, DEPTH_BIAS);
		}
		for (int k = 0; k + 1 < HM::ARC_POINTS && _Drawn < MAX_DRAWN; k++) {
			GpuCfxShape s;
			s.List = GPU_CFX_LIGHT;
			s.Blend = GPU_CFX_SCREEN;
			s.Kind = GPU_CFX_LIGHTNING;
			s.Seed = HM::Hash(e.Seed, 50u + static_cast<uint32_t>(j * 8 + k + shape_tick * 64));
			s.Age = 0.0f;
			s.Time = now;
			s.R = 0.62f;
			s.G = 0.80f;
			s.B = 1.0f;
			// Thinner and fainter toward the arc's far end.
			float const u = static_cast<float>(k) / static_cast<float>(HM::ARC_POINTS - 1);
			s.A = std::min(1.2f, strength * (1.0f - 0.45f * u));
			s.P[1] = ARC_CORE_PX * (1.0f - 0.35f * u);
			s.P[2] = ARC_GLOW_PX;
			s.P[3] = ARC_JAG_PX;
			s.P[4] = 0.0f;
			float const pad = ARC_GLOW_PX * 3.1f + ARC_CORE_PX * 2.0f;
			GpuCfx_Line(s, px[k] + 0.5f, py[k] + 0.5f, px[k + 1] + 0.5f, py[k + 1] + 0.5f, ARC_JAG_PX + pad, pad, pz[k], pz[k + 1]);
			_Drawn++;
		}
	}
}


bool Shows(ObjectClass const & object)
{
	if (!object.Is_Techno()) {
		return false;
	}
	RTTIType const rtti = object.RTTI;
	if (rtti != RTTI_UNIT && rtti != RTTI_AIRCRAFT && rtti != RTTI_BUILDING) {
		return false;
	}
	if (MainWindow && !Debug_Map && const_cast<TechnoClass &>(static_cast<TechnoClass const &>(object)).Visual_Character() == VISUAL_HIDDEN) {
		return false;
	}
	return Visible(object.Center_Coord());
}


float Radius_Of(ObjectClass const & object)
{
	if (object.RTTI == RTTI_BUILDING) {
		BuildingClass const & b = static_cast<BuildingClass const &>(object);
		int const w = (b.Class != nullptr) ? std::max(1, b.Class->Width()) : 1;
		int const d = (b.Class != nullptr) ? std::max(1, b.Class->Height()) : 1;
		return static_cast<float>(std::min(w, d) * CELL_LEPTON) * 0.42f;
	}
	return 80.0f;
}

}


void HitSparks::Struck(ShaderFX::HitInfo const & hit, int damage, WarheadTypeClass const * warhead, TechnoClass const * source)
{
	if (!hit.Valid || warhead == nullptr || TacticalMap == nullptr || Level() <= 0 || Dev_Look(DEVLOOK_COMBAT) <= 0.0f) {
		return;
	}
	if (hit.Rtti != RTTI_UNIT && hit.Rtti != RTTI_AIRCRAFT && hit.Rtti != RTTI_BUILDING) {
		return;
	}
	if (damage <= 0) {
		return;
	}
	WeaponTypeClass const * weapon = Weapon_Of(source, warhead);
	HM::Shot const shot = Read_Shot(weapon, warhead, source, damage);
	LaserDrawClass const * beam = (weapon != nullptr && weapon->IsLaser) ? Beam_To(hit.Blast) : nullptr;
	HM::Plan const plan = HM::Plan_For(shot, (weapon != nullptr && weapon->IsLaser) ? static_cast<int>(weapon->LaserDuration) : 0, hit.Rtti == RTTI_BUILDING, Level());
	if (plan.Kind == HM::KIND_NONE) {
		return;
	}
	// One event a shot: a second object of the same blast (a held beam's neighbours) adds none.
	bool const area = shot.IonCannon;
	if (!area && _Last.Frame == static_cast<int>(Frame) && _Last.Blast == hit.Blast && _Last.Warhead == warhead && _Last.Source == source) {
		return;
	}
	int lo, hi;
	Lifts(hit.Rtti, lo, hi);
	Coord from = hit.Blast;
	if (beam != nullptr) {
		from = beam->Start;
	} else if (source != nullptr && source->IsActive) {
		from = source->Fire_Coord(0);
	} else {
		from.Z += 256;
	}
	Coord const end = (beam != nullptr) ? beam->End : hit.Blast;
	bool const on_footprint = (hit.Rtti == RTTI_BUILDING) && On_Footprint(hit.Blast, hit.Id);
	Coord at;
	bool splash = false;
	if (!Hit_Point(hit.Center, hit.Radius, from, end, on_footprint, area, lo, hi, at, splash) || !Visible(at)) {
		return;
	}
	_Last.Frame = static_cast<int>(Frame);
	_Last.Blast = hit.Blast;
	_Last.Warhead = warhead;
	_Last.Source = source;
	Record(at, splash ? end : from, plan, hit.Id);
}


namespace {

// A hit that bypasses Explosion_Damage: the shot ends in the object, so it always strikes it.
void Direct(ObjectClass const & object, Coord const & from, HM::Shot const & shot)
{
	HM::Plan const plan = HM::Plan_For(shot, 0, object.RTTI == RTTI_BUILDING, Level());
	if (plan.Kind == HM::KIND_NONE) {
		return;
	}
	int lo, hi;
	Lifts(object.RTTI, lo, hi);
	Coord const center = object.Center_Coord();
	Coord at;
	bool splash = false;
	if (!Hit_Point(center, Radius_Of(object), from, center, false, false, lo, hi, at, splash) || !Visible(at)) {
		return;
	}
	Record(at, from, plan, static_cast<uint32_t>(object.ID));
}

}


void HitSparks::Struck_Direct(ObjectClass const & object, Coord const & from, WeaponTypeClass const * weapon, WarheadTypeClass const * warhead)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording() || Level() <= 0 || Dev_Look(DEVLOOK_COMBAT) <= 0.0f || warhead == nullptr || !Shows(object)) {
		return;
	}
	Direct(object, from, Read_Shot(weapon, warhead, nullptr, (weapon != nullptr) ? weapon->AmbientDamage : 1));
}


void HitSparks::Pulsed(ObjectClass const & object, Coord const & center)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording() || Level() <= 0 || Dev_Look(DEVLOOK_COMBAT) <= 0.0f || !Shows(object)) {
		return;
	}
	HM::Shot shot;
	shot.Emp = true;
	Direct(object, center, shot);
}


namespace {

/*
 * Benchmark runs only: the CPU time of Render (Benchmark units, CPU clock / 16, as the "BENCH combatfx" line) and the
 * lines it hands the GPU, logged every 128 game frames as one "BENCH hitsparks" line, so the cost can be read without
 * the frame time's noise. Diagnostics, never game state.
 */
struct RenderCost
{
	int Calls = 0;
	long long Lines = 0;
	int MaxLines = 0;
	int LoggedFrame = -1;
};
RenderCost _Cost;
Benchmark _Timer;


void Render_Frame(void)
{
	_Drawn = 0;
	if (TacticalMap == nullptr || !GpuCfx_Recording()) {
		return;
	}
	if (_LastFrame >= 0 && (Frame < _LastFrame || Frame - _LastFrame > 30)) {
		HitSparks::Clear();
	}
	_LastFrame = Frame;
	float const dev = Dev_Look(DEVLOOK_COMBAT);
	if (dev <= 0.0f) {
		return;
	}
	float const now = static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 10000.0));
	float const alpha = std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	for (Event & e : _Events) {
		if (!e.Used) {
			continue;
		}
		int const tick = Frame - e.Frame;
		float const age = static_cast<float>(tick) + alpha;
		float const end = static_cast<float>(e.Plan.Hold) + std::max(HM::FIRE_LIFE_MAX * e.Plan.Life, HM::ARC_TAIL) + 1.0f;
		if (age > end) {
			e.Used = false;
			continue;
		}
		if (!Visible(e.At) || !GpuCfx_Can_Record(8)) {
			continue;
		}
		if (e.Plan.Fire > 0) {
			Draw_Fire(e, age, now, dev);
		}
		Draw_Arcs(e, tick, now, dev);
	}
}


void Note_Cost(void)
{
	_Cost.Calls++;
	_Cost.Lines += _Drawn;
	_Cost.MaxLines = std::max(_Cost.MaxLines, _Drawn);
	if ((Frame & 127) == 0 && Frame != _Cost.LoggedFrame && _Cost.Calls > 0) {
		int live = 0;
		for (Event const & e : _Events) {
			live += e.Used ? 1 : 0;
		}
		DebugString("BENCH hitsparks calls=%d mean=%u lines=%.1f maxlines=%d events=%d level=%d\n",
			_Cost.Calls, _Timer.Value(), static_cast<double>(_Cost.Lines) / _Cost.Calls, _Cost.MaxLines, live, Level());
		int const logged = Frame;
		_Cost = RenderCost();
		_Cost.LoggedFrame = logged;
		_Timer.Reset();
	}
}

}


void HitSparks::Render(void)
{
	if (Benches != nullptr) {
		_Timer.Begin();
		Render_Frame();
		_Timer.End();
		Note_Cost();
		return;
	}
	Render_Frame();
}


void HitSparks::Clear(void)
{
	for (Event & e : _Events) {
		e.Used = false;
	}
	_Head = 0;
	_LastFrame = -1;
	_Last = LastShot();
}


int HitSparks::Drawn_Count(void)
{
	return _Drawn;
}
