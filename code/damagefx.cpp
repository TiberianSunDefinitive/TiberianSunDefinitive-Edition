/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * GPU world view damage effects (damagefx.h, docs/gpu_combat_effects.md section 23). Render-only:
 * reads the simulation's objects while a frame is recorded and hands plain values to gpusprite.h,
 * gpucfx.h and gpulight.h. Never changes game state, never draws a simulation random number.
 */

#include "always.h"

#include "damagefx.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "_warhead.h"
#include "accessoptions.h"
#include "bridgebuild.h"
#include "goptions.h"
#include "overtype.h"
#include "overlay.hh"
#include "isotype.h"
#include "isotype.hh"
#include "spritefx.h"
#include "terrain.h"
#include "terrtype.h"
#include "aircraft.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "devoptions.h"
#include "globals.h"
#include "gpucfx.h"
#include "gpulight.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "infantry.h"
#include "infatype.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "tactical.h"
#include "techno.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>


namespace {

namespace LD = DamageFxLook;
namespace DL = DamageLook;

float const TWO_PI = 6.2831853f;
float const LEPTONS_TO_PX = 33.94f / 256.0f;	// Ground radius: pixels per lepton.


unsigned Mix(unsigned a, unsigned b)
{
	unsigned h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return h;
}


float Hash(unsigned a, unsigned b = 0)
{
	return static_cast<float>(Mix(a, b) & 0xFFFFFFu) / 16777216.0f;
}


float Clock(void)
{
	return static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 10000.0));
}


float Alpha(void)
{
	return std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
}


// What the player may see at a point (shaderfx.cpp's rule): in the local radar, mapped, not fogged.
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
		if (!Map.In_Local_Radar(cell, true) || (!Session.ObiWan && !Map[cell].IsMapped)) {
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


// A shape lying on the ground at a point, tested against the terrain's own depth there (as shaderfx.cpp's Ground_Depth).
float Ground_Depth(Coord const & at, float margin)
{
	Cell const cell = at.As_Cell();
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	float x, y;
	Project(g, x, y);
	int stored = 0;
	if (GpuTerrain_Ground_Depth(cell.X, cell.Y, static_cast<int>(x), static_cast<int>(y), &stored)) {
		return static_cast<float>(stored) - (32768.0f - std::floor(y)) - margin;
	}
	return Depth(g, margin);
}


bool Seen_Normally(TechnoClass * tech)
{
	return tech != nullptr && tech->Cloak == UNCLOAKED && tech->Visual_Character() == VISUAL_NORMAL;
}


// The structure look's material for a building: its own armor where it is a civilian or tech structure, a gate or wood; military structures keep the metal look.
int Building_Material(BuildingClass const * b, float & scale)
{
	scale = 1.0f;
	if (!Options.DamageDetail || b->Class == nullptr || b->Class->IsFirestormWall) {
		return DL::MATERIAL_METAL;
	}
	BuildingTypeClass const * t = b->Class;
	int const armor = static_cast<int>(t->Armor);
	bool const gate = t->IsGate || t->IsWall || t->IsLaserFencePost;
	int const kind = gate ? DL::KIND_WALL : DL::KIND_STRUCTURE;
	if (armor == DL::ARMOR_WOOD || ((t->IsTechBuilding || gate) && armor == DL::ARMOR_CONCRETE)) {
		scale = DL::Kind_Scale(kind);
		return DL::Material_Of(armor, kind, false);
	}
	return DL::MATERIAL_METAL;
}


int Damage_Tier(int damage)
{
	int tier = 0;
	while (tier < 3 && damage >= LD::TIER_DAMAGE[tier]) {
		tier++;
	}
	return tier;
}


float Dir_Radians(int dir256)
{
	return static_cast<float>(dir256 & 0xFF) * (TWO_PI / 256.0f);
}


int Body_Dir(ObjectClass const * object)
{
	if (object->RTTI == RTTI_UNIT) {
		return static_cast<int>(static_cast<UnitClass const *>(object)->PrimaryFacing.Current().As_Dir256());
	}
	if (object->RTTI == RTTI_AIRCRAFT) {
		return static_cast<int>(static_cast<AircraftClass const *>(object)->SecondaryFacing.Current().As_Dir256());
	}
	return -1;
}


float Object_Radius(ObjectClass const * object)
{
	if (object->RTTI == RTTI_BUILDING) {
		BuildingClass const * b = static_cast<BuildingClass const *>(object);
		int const w = (b->Class != nullptr) ? std::max(1, b->Class->Width()) : 1;
		int const d = (b->Class != nullptr) ? std::max(1, b->Class->Height()) : 1;
		return static_cast<float>(std::min(w, d) * CELL_LEPTON) * 0.42f;
	}
	return (object->RTTI == RTTI_AIRCRAFT) ? 60.0f : 80.0f;
}


/*
 * ---- Per-object render state ------------------------------------------------------------------
 * Keyed by object id. Only render values; an entry not drawn or scanned for a while is dropped.
 */
struct ObjState
{
	int LastSeen = 0;
	int HitFrame = -100000;
	int HitDX = 0, HitDY = 0, HitDZ = 0;	// Leptons from the centre at the hit.
	int HitDir = -1;						// Hull facing at the hit (Dir256), -1 none.
	int HitTier = 0;
	int LastStrength = -1;
	int RiseFrame = -100000;				// Last game frame its strength rose.
	int RepairHitFrame = -100000;			// Last repair weapon hit.
	float Weld = 0.0f;
	unsigned SparkSerial = 0;				// Rendered frame of its last low-health spark draw.
};

std::unordered_map<unsigned, ObjState> _State;
int _LastFrame = -1;
unsigned _RenderSerial = 0;
int _Sparks = 0;


/*
 * Ballistic spark streaks from a point (closed form in game frames, stopping at the ground), LIGHT list.
 */
void Sparks(Coord const & at, int ground, unsigned seed, int count, float speed, float up, float life, float age, float r, float g, float b, float a, float now)
{
	if (age < 0.0f) {
		return;
	}
	for (int i = 0; i < count && _Sparks < LD::MAX_SPARKS; i++) {
		float const h1 = Hash(seed, 300u + static_cast<unsigned>(i));
		float const h2 = Hash(seed, 400u + static_cast<unsigned>(i));
		float const l = life * (0.6f + 0.6f * h2);
		if (age >= l) {
			continue;
		}
		float const ang = TWO_PI * h1;
		float const sp = speed * (0.45f + 0.55f * h2);
		float const vx = std::cos(ang) * sp;
		float const vy = std::sin(ang) * sp;
		float const vz = up * (0.55f + 0.55f * h1);
		auto pos = [&](float t, Coord & c) {
			c = at;
			c.X += static_cast<int>(vx * t);
			c.Y += static_cast<int>(vy * t);
			c.Z += static_cast<int>(vz * t - 1.0f * t * t);
		};
		Coord head, tail;
		pos(age, head);
		pos(std::max(0.0f, age - 0.9f), tail);
		if (head.Z < ground) {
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
		s.A = std::min(1.0f, a * left);
		s.P[1] = 0.6f;
		float const z = Depth(head, 20.0f);
		if (std::abs(hx - tx) + std::abs(hy - ty) < 0.5f) {
			tx = hx;
			ty = hy - 1.0f;
		}
		GpuCfx_Line(s, tx, ty, hx, hy, 2.6f, 1.0f, z, z);
		_Sparks++;
	}
}


void Glow(Coord const & at, float rad, float r, float g, float b, float a, float bias, float now)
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
	s.A = std::min(1.0f, a);
	s.P[1] = 1.4f;
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.8f, Depth(at, bias));
}


// A point on the object's surface picked by hash: within 'reach' of its centre, lifted 'lift0' .. 'lift1' leptons.
Coord Surface_Point(Coord const & center, unsigned seed, float reach, int lift0, int lift1)
{
	float const ang = TWO_PI * Hash(seed, 1u);
	float const rad = reach * (0.2f + 0.8f * Hash(seed, 2u));
	Coord c = center;
	c.X += static_cast<int>(std::cos(ang) * rad);
	c.Y += static_cast<int>(std::sin(ang) * rad);
	c.Z += lift0 + static_cast<int>(static_cast<float>(lift1 - lift0) * Hash(seed, 3u));
	return c;
}


// A vehicle or structure at red health: a short burst of sparks now and then, at a spot that changes each burst.
void Low_Health_Sparks(ObjectClass * object, ObjState & st, float dev)
{
	if (Rule == nullptr || object->RTTI == RTTI_INFANTRY || st.SparkSerial == _RenderSerial) {
		return;
	}
	st.SparkSerial = _RenderSerial;
	if (object->Get_Health_Ratio() > Rule->ConditionRed || object->Get_Health_Ratio() <= 0.0) {
		return;
	}
	unsigned const id = static_cast<unsigned>(object->ID);
	int const period = LD::SPARK_PERIOD + static_cast<int>(Hash(id, 11u) * static_cast<float>(LD::SPARK_PERIOD_SPREAD));
	int const t = Frame + static_cast<int>(Hash(id, 12u) * static_cast<float>(period));
	int const slot = t / period;
	float const age = static_cast<float>(t - slot * period) + Alpha();
	if (age >= LD::SPARK_LIFE) {
		return;
	}
	Coord const center = object->Center_Coord();
	bool const building = object->RTTI == RTTI_BUILDING;
	unsigned const seed = Mix(id, static_cast<unsigned>(slot));
	Coord const at = Surface_Point(center, seed, Object_Radius(object) * 0.6f, building ? 60 : 20, building ? 150 : 50);
	if (!Visible(at)) {
		return;
	}
	Sparks(at, Map.Get_Height_GL(at), seed, LD::SPARK_COUNT, 5.0f, 9.0f, LD::SPARK_LIFE, age, 1.0f, 0.78f, 0.40f, LD::SPARK_A * dev, Clock());
}


/*
 * ---- Blood pools ------------------------------------------------------------------------------
 */
struct BloodPool
{
	Coord At;			// On the ground.
	int Frame;
	unsigned Seed;
	float AwayX, AwayY;	// Unit direction away from the blast, screen pixels.
	bool Used;
};

BloodPool _Pools[LD::POOLS] = {};
int _PoolHead = 0;


void Add_Blood(ShaderFX::HitInfo const & hit)
{
	Coord at = hit.Center;
	int const ground = Map.Get_Height_GL(at);
	if (at.Z - ground > 100 || Map[at.As_Cell()].Land_Type() == LAND_WATER) {
		return;		// On a bridge or in water: no stain.
	}
	at.Z = ground;
	BloodPool & p = _Pools[_PoolHead];
	_PoolHead = (_PoolHead + 1) % LD::POOLS;
	p.At = at;
	p.Frame = Frame;
	p.Seed = Mix(hit.Id, static_cast<unsigned>(Frame));
	float dx = static_cast<float>(hit.Center.X - hit.Blast.X);
	float dy = static_cast<float>(hit.Center.Y - hit.Blast.Y);
	// Leptons to screen: x right is X - Y, y down is (X + Y) / 2.
	float sx = dx - dy;
	float sy = (dx + dy) * 0.5f;
	float const len = std::sqrt(sx * sx + sy * sy);
	if (len < 1.0f) {
		float const ang = TWO_PI * Hash(p.Seed, 5u);
		sx = std::cos(ang);
		sy = std::sin(ang) * 0.5f;
	} else {
		sx /= len;
		sy /= len;
	}
	p.AwayX = sx;
	p.AwayY = sy;
	p.Used = true;
}


void Stain(int list, float x, float y, float rx, float ry, float r, float g, float b, float a, float seed, float rag, float now, float depth)
{
	GpuCfxShape s;
	s.List = list;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_STAIN;
	s.Seed = seed;
	s.Time = now;
	s.R = r;
	s.G = g;
	s.B = b;
	s.A = std::min(1.0f, a);
	s.P[2] = rag;
	GpuCfx_Box(s, x, y, rx, ry, depth);
}


void Draw_Blood(float now, float alpha, float dev)
{
	float const life = LD::POOL_LIFE_S * static_cast<float>(TICKS_PER_SECOND);
	for (int i = 0; i < LD::POOLS; i++) {
		BloodPool & p = _Pools[i];
		if (!p.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - p.Frame) + alpha;
		if (age > life) {
			p.Used = false;
			continue;
		}
		if (age < 0.0f || !Visible(p.At)) {
			continue;
		}
		float const in = std::clamp((age - 3.0f) / LD::POOL_IN_FRAMES, 0.0f, 1.0f);
		float const out = std::clamp((life - age) / (life * LD::POOL_FADE), 0.0f, 1.0f);
		float const k = in * out * dev;
		if (k <= 0.0f) {
			continue;
		}
		float x, y;
		Project(p.At, x, y);
		x += 0.5f;
		y += 0.5f;
		float const depth = Ground_Depth(p.At, 3.0f);
		float const spread = 0.45f + 0.55f * std::sqrt(in);
		float const rad = LD::POOL_PX * (0.85f + 0.3f * Hash(p.Seed, 6u)) * spread;
		Stain(GPU_CFX_GROUND, x, y, rad, rad * 0.5f, LD::BLOOD_R, LD::BLOOD_G, LD::BLOOD_B, LD::POOL_A * k, Hash(p.Seed, 7u), 0.9f, now, depth);
		float const drop_in = std::clamp((age - 2.0f) / 4.0f, 0.0f, 1.0f);
		for (int d = 0; d < LD::POOL_DROPS; d++) {
			unsigned const ds = Mix(p.Seed, 20u + static_cast<unsigned>(d));
			float const spread_ang = (Hash(ds, 1u) - 0.5f) * 1.6f;
			float const ca = std::cos(spread_ang);
			float const sa = std::sin(spread_ang);
			float const dx = p.AwayX * ca - p.AwayY * 2.0f * sa;
			float const dy = (p.AwayX * sa + p.AwayY * 2.0f * ca) * 0.5f;
			float const reach = LD::DROP_REACH_MIN + (LD::DROP_REACH_MAX - LD::DROP_REACH_MIN) * Hash(ds, 2u);
			float const dr = LD::DROP_PX_MIN + (LD::DROP_PX_MAX - LD::DROP_PX_MIN) * Hash(ds, 3u);
			Stain(GPU_CFX_GROUND, x + dx * reach, y + dy * reach, dr, dr * 0.6f, LD::BLOOD_R, LD::BLOOD_G, LD::BLOOD_B,
				LD::DROP_A * drop_in * out * dev, Hash(ds, 4u), 0.5f, now, depth);
		}
	}
}


/*
 * ---- Bullet hits on the ground (FX5) ----------------------------------------------------------
 */
enum SurfaceKind : uint8_t {
	SURF_SOIL = 0,
	SURF_HARD = 1,		// Road, rail, rock, pavement: grey chips and sparks.
	SURF_SNOW = 2,
	SURF_ICE = 3,
	SURF_TIBERIUM = 4
};

struct Pock
{
	Coord At;			// On the ground.
	int Frame;			// The game frame the hit lands (may be a few ahead for a burst).
	unsigned Seed;
	uint8_t Surface;
	bool Used;
};

Pock _Pocks[LD::POCKS] = {};
int _PockHead = 0;
std::unordered_map<int, int> _SeenAnims;		// Anim id -> game frame last seen.


bool Is_Bullet_Hit_Anim(AnimClass const & a)
{
	if (a.Class == nullptr) {
		return false;
	}
	char const * name = a.Class->Name();
	return name != nullptr && (name[0] == 'P' || name[0] == 'p') && (name[1] == 'I' || name[1] == 'i') && (name[2] == 'F' || name[2] == 'f') && (name[3] == 'F' || name[3] == 'f');
}


bool Is_Multi_Hit_Anim(AnimClass const & a)
{
	char const * name = a.Class->Name();
	return std::strlen(name) > 4;
}


// A small-arms hit the shader draws: on the ground, not in water, no vehicle or structure at the point.
bool Ground_Hit(Coord const & at)
{
	Cell const cell = at.As_Cell();
	if (!Map.In_Radar(cell)) {
		return false;
	}
	CellClass const & c = Map[cell];
	if (c.Land_Type() == LAND_WATER || at.Z - Map.Get_Height_GL(at) > LD::GROUND_LIFT || (c.IsUnderBridge && at.Z > Map.Get_Height_GL(at) + BRIDGE_LEPTON_HEIGHT / 2)) {
		return false;
	}
	for (ObjectClass const * o = c.Cell_Occupier(false); o != nullptr; o = o->Next) {
		if (o->RTTI == RTTI_UNIT || o->RTTI == RTTI_BUILDING || o->RTTI == RTTI_AIRCRAFT) {
			Coord const oc = o->Center_Coord();
			if (o->RTTI == RTTI_BUILDING || (std::abs(oc.X - at.X) <= LD::METAL_REACH && std::abs(oc.Y - at.Y) <= LD::METAL_REACH)) {
				return false;
			}
		}
	}
	return true;
}


uint8_t Surface_At(Coord const & at)
{
	LandType const land = Map[at.As_Cell()].Land_Type();
	bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
	switch (land) {
		case LAND_ROAD:
		case LAND_RAILROAD:
		case LAND_ROCK:
		case LAND_WALL:
		case LAND_TUNNEL:
			return SURF_HARD;
		case LAND_ICE:
			return SURF_ICE;
		case LAND_TIBERIUM:
			return SURF_TIBERIUM;
		default:
			return snow ? SURF_SNOW : SURF_SOIL;
	}
}


void Add_Pock(Coord at, int frame, unsigned seed)
{
	at.Z = Map.Get_Height_GL(at);
	Pock & p = _Pocks[_PockHead];
	_PockHead = (_PockHead + 1) % LD::POCKS;
	p.At = at;
	p.Frame = frame;
	p.Seed = seed;
	p.Surface = Surface_At(at);
	p.Used = true;
}


void Track_Bullet_Hits(void)
{
	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass const * a = Anims[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo || !Is_Bullet_Hit_Anim(*a)) {
			continue;
		}
		auto it = _SeenAnims.find(a->ID);
		if (it != _SeenAnims.end()) {
			it->second = Frame;
			continue;
		}
		_SeenAnims[a->ID] = Frame;
		Coord const at = a->Get_Coord();
		if (!Visible(at) || !Ground_Hit(at)) {
			continue;
		}
		unsigned const seed = Mix(static_cast<unsigned>(a->ID), static_cast<unsigned>(at.X) * 73856093u ^ static_cast<unsigned>(at.Y) * 19349663u);
		if (!Is_Multi_Hit_Anim(*a)) {
			Add_Pock(at, Frame, seed);
			continue;
		}
		for (int s = 0; s < LD::MULTI_SHOTS; s++) {
			unsigned const ss = Mix(seed, static_cast<unsigned>(s));
			Coord c = at;
			if (s > 0) {
				float const ang = TWO_PI * Hash(ss, 1u);
				float const rad = static_cast<float>(LD::MULTI_SPREAD) * (0.3f + 0.7f * Hash(ss, 2u));
				c.X += static_cast<int>(std::cos(ang) * rad);
				c.Y += static_cast<int>(std::sin(ang) * rad);
				if (!Map.In_Radar(c.As_Cell()) || !Ground_Hit(c)) {
					continue;
				}
			}
			Add_Pock(c, Frame + s * LD::MULTI_STAGGER, ss);
		}
	}
	for (auto it = _SeenAnims.begin(); it != _SeenAnims.end();) {
		it = (Frame - it->second > 30) ? _SeenAnims.erase(it) : std::next(it);
	}
}


void Surface_Colour(uint8_t surface, float & r, float & g, float & b)
{
	switch (surface) {
		case SURF_HARD: r = 0.60f; g = 0.58f; b = 0.55f; break;
		case SURF_SNOW: r = 0.93f; g = 0.95f; b = 0.99f; break;
		case SURF_ICE: r = 0.86f; g = 0.92f; b = 1.0f; break;
		case SURF_TIBERIUM: r = 0.52f; g = 0.60f; b = 0.36f; break;
		default: r = 0.62f; g = 0.55f; b = 0.42f; break;
	}
}


void Draw_Pocks(float now, float alpha, float dev)
{
	if (dev <= 0.0f) {
		return;
	}
	float const life = LD::POCK_LIFE_S * static_cast<float>(TICKS_PER_SECOND);
	float const puff_life = LD::PUFF_LIFE_S * static_cast<float>(TICKS_PER_SECOND);
	for (int i = 0; i < LD::POCKS; i++) {
		Pock & p = _Pocks[i];
		if (!p.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - p.Frame) + alpha;
		if (age > life) {
			p.Used = false;
			continue;
		}
		if (age < 0.0f || !Visible(p.At)) {
			continue;
		}
		float r, g, b;
		Surface_Colour(p.Surface, r, g, b);
		float x, y;
		Project(p.At, x, y);
		x += 0.5f;
		y += 0.5f;
		bool const hard = p.Surface == SURF_HARD;
		bool const white = p.Surface == SURF_SNOW || p.Surface == SURF_ICE;

		// The pock mark: a small dark dent, gone over the second half of its life.
		float const out = std::clamp((life - age) / (life * 0.5f), 0.0f, 1.0f);
		float const pr = LD::POCK_PX * (0.8f + 0.4f * Hash(p.Seed, 9u)) * (hard ? 0.8f : 1.0f);
		float const dark = white ? 0.55f : 0.30f;
		Stain(GPU_CFX_GROUND, x, y, pr, pr * 0.55f, r * dark, g * dark, b * dark, LD::POCK_A * out * dev, Hash(p.Seed, 10u), 0.6f, now, Ground_Depth(p.At, 3.0f));

		// The puff of dust, snow or stone chips, rising a little and spreading.
		if (age < puff_life) {
			float const u = age / puff_life;
			for (int k = 0; k < 2; k++) {
				unsigned const ks = Mix(p.Seed, 40u + static_cast<unsigned>(k));
				Coord c = p.At;
				c.Z += static_cast<int>(LD::PUFF_RISE * u * (1.0f + 0.6f * static_cast<float>(k)));
				float cx, cy;
				Project(c, cx, cy);
				float const side = (Hash(ks, 1u) - 0.5f) * 6.0f * u * static_cast<float>(k);
				GpuCfxShape s;
				s.List = GPU_CFX_WORLD;
				s.Blend = GPU_CFX_ALPHA;
				s.Kind = GPU_CFX_PUFF;
				s.Seed = Hash(ks, 2u);
				s.Age = u;
				s.Time = now;
				s.R = r;
				s.G = g;
				s.B = b;
				float const rad = (LD::PUFF_PX0 + (LD::PUFF_PX1 - LD::PUFF_PX0) * u) * (k == 0 ? 1.0f : 0.7f) * (hard ? 0.8f : 1.0f);
				s.A = std::min(1.0f, LD::PUFF_A * (1.0f - u) * std::min(1.0f, u / 0.08f) * (k == 0 ? 1.0f : 0.7f) * (hard ? 0.75f : 1.0f) * dev);
				s.P[0] = rad;
				s.P[2] = 0.6f;
				GpuCfx_Box(s, cx + 0.5f + side, cy + 0.5f, rad, rad * 0.75f, Ground_Depth(p.At, 4.0f) - (cy - y));
			}
		}

		// Stone and ice throw a spark or two and a pin-point flash.
		if (hard || p.Surface == SURF_ICE) {
			Coord c = p.At;
			c.Z += 4;
			if (age < 1.5f) {
				Glow(c, 2.5f, 1.0f, 0.90f, 0.70f, 0.6f * (1.0f - age / 1.5f) * dev, 6.0f, now);
			}
			if (hard) {
				Sparks(c, p.At.Z, p.Seed, 2, 6.0f, 8.0f, 5.0f, age, 1.0f, 0.80f, 0.45f, 0.8f * dev, now);
			}
		}
	}
}


/*
 * ---- Bridges struck ---------------------------------------------------------------------------
 */
struct BridgeHit
{
	Coord At;
	int Frame;
	unsigned Seed;
	uint8_t Tier;
	bool Used;
};

BridgeHit _BridgeHits[LD::BRIDGE_HITS] = {};
int _BridgeHead = 0;


void Draw_Bridge_Hits(float now, float alpha, float dev)
{
	float const life = LD::BRIDGE_LIFE_S * static_cast<float>(TICKS_PER_SECOND);
	for (int i = 0; i < LD::BRIDGE_HITS; i++) {
		BridgeHit & h = _BridgeHits[i];
		if (!h.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - h.Frame) + alpha;
		if (age > life) {
			h.Used = false;
			continue;
		}
		if (age < 0.0f || !Visible(h.At)) {
			continue;
		}
		float const tier = static_cast<float>(h.Tier);
		if (age < 2.0f) {
			Glow(h.At, 4.0f + 2.5f * tier, 1.0f, 0.93f, 0.75f, 0.75f * (1.0f - age / 2.0f) * dev, 14.0f, now);
		}
		float const cool = std::max(0.0f, 1.0f - age / 12.0f);
		if (cool > 0.0f) {
			Glow(h.At, 2.5f + 1.5f * tier, 1.0f, 0.42f + 0.25f * cool, 0.12f, 0.55f * cool * cool * dev, 14.0f, now);
		}
		// The scorch lies on the deck, so it goes in the list drawn after the sprites.
		float const out = std::clamp((life - age) / (life * 0.6f), 0.0f, 1.0f);
		float const in = std::clamp(age / 2.0f, 0.0f, 1.0f);
		float x, y;
		Project(h.At, x, y);
		float const rad = LD::BRIDGE_PX + LD::BRIDGE_PX_PER_TIER * tier;
		Stain(GPU_CFX_WORLD, x + 0.5f, y + 0.5f, rad, rad * 0.5f, 0.07f, 0.06f, 0.05f, LD::BRIDGE_A * in * out * dev, Hash(h.Seed, 3u), 0.8f, now, Depth(h.At, 12.0f));
	}
}


/*
 * ---- Repair welding (FX7) ---------------------------------------------------------------------
 */
struct Weld
{
	Coord Center;
	unsigned Id;
	float Level;
	float Radius;
};

std::vector<Weld> _Welds;


bool At_Repair_Depot(UnitClass const * unit)
{
	TechnoClass const * c = unit->Contact_With_Whom();
	return c != nullptr && c->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(c)->Class != nullptr
		&& static_cast<BuildingClass const *>(c)->Class->IsCanUnitRepair;
}


// Once per game frame: which vehicles are being repaired (strength rising at a depot or under a repair weapon).
void Track_Repairs(void)
{
	_Welds.clear();
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass * u = Units[i];
		if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Class == nullptr) {
			continue;
		}
		unsigned const id = static_cast<unsigned>(u->ID);
		auto it = _State.find(id);
		bool const damaged = u->Strength < u->Class->MaxStrength;
		if (it == _State.end()) {
			if (!damaged) {
				continue;
			}
			it = _State.emplace(id, ObjState()).first;
		}
		ObjState & st = it->second;
		st.LastSeen = std::max(st.LastSeen, Frame);
		if (st.LastStrength >= 0 && u->Strength > st.LastStrength) {
			st.RiseFrame = Frame;
		}
		st.LastStrength = u->Strength;
		bool const repairing = Frame - st.RiseFrame <= LD::WELD_HOLD && (Frame - st.RepairHitFrame <= LD::WELD_HOLD || At_Repair_Depot(u));
		st.Weld = repairing ? std::min(1.0f, st.Weld + LD::WELD_RISE) : std::max(0.0f, st.Weld - LD::WELD_FALL);
		if (st.Weld > 0.02f && static_cast<int>(_Welds.size()) < LD::MAX_WELDS && Seen_Normally(u)) {
			Weld w;
			w.Center = u->Center_Coord();
			w.Id = id;
			w.Level = st.Weld;
			w.Radius = Object_Radius(u);
			_Welds.push_back(w);
		}
	}
}


Coord Weld_Point(Weld const & w, int slot)
{
	return Surface_Point(w.Center, Mix(w.Id, 7000u + static_cast<unsigned>(slot)), w.Radius * 0.55f, 24, 60);
}


void Draw_Welds(float now, float alpha, float dev)
{
	for (Weld const & w : _Welds) {
		int const slot = Frame / LD::WELD_SLOT;
		Coord const at = Weld_Point(w, slot);
		if (!Visible(at)) {
			continue;
		}
		float const age = static_cast<float>(Frame - slot * LD::WELD_SLOT) + alpha;
		float const flick = 0.55f + 0.45f * Hash(w.Id, static_cast<unsigned>(now * 30.0f));
		Glow(at, LD::WELD_GLOW_PX * (0.8f + 0.4f * flick), LD::WELD_R, LD::WELD_G, LD::WELD_B, LD::WELD_GLOW_A * w.Level * flick * dev, 20.0f, now);
		Sparks(at, Map.Get_Height_GL(at), Mix(w.Id, static_cast<unsigned>(slot)), LD::WELD_SPARKS, 4.0f, 7.0f, 6.0f, age, 1.0f, 0.90f, 0.62f, 0.9f * w.Level * dev, now);
	}
}


/*
 * ---- Stage-driven damage of bridges, walls and terrain objects ----------------------------------
 * Docs: docs/gpu_damage_look.md. The state is read from the map (overlay frames, wall stages, tile
 * flags); what is kept here is only what a render needs to notice a change.
 */
struct CellState
{
	int Stage = -1;				// Last stage seen (a rise is a hit); -1 not seen yet.
	int HitFrame = -100000;
	int HitDX = 0, HitDY = 0;	// Leptons from the cell's centre.
	int HitTier = 0;
	int BrokenFrame = -100000;	// Game frame a rise broke this piece; far in the past when it was already broken when first seen.
	bool Broken = false;
};

std::unordered_map<int, CellState> _Cells;

struct StageChange
{
	Coord At;
	int Frame;
	unsigned Seed;
	int Material;
	bool Used;
};

StageChange _Changes[DL::Look::MAX_CHANGES] = {};
int _ChangeHead = 0;

struct Smoulder
{
	Coord At;
	float Level;			// 0 .. 1, fading out after the end broke (damagelook.h Ember_Level).
};

std::vector<Smoulder> _Smoulders;		// Broken ends drawn by the last overlay pass.
unsigned _SmoulderSerial = 0;
std::vector<int> _HeadCells;		// Bridge head tiles of the map (found once per map).
bool _HeadsBuilt = false;
std::unordered_map<int, int> _HeadStage;
std::unordered_map<int, int> _HeadBroken;		// Game frame each head tile turned damaged.


int Cell_Key(Cell const & c)
{
	return static_cast<int>(c.X) | (static_cast<int>(c.Y) << 16);
}


void Add_Change(Coord const & at, int material)
{
	StageChange & c = _Changes[_ChangeHead];
	_ChangeHead = (_ChangeHead + 1) % DL::Look::MAX_CHANGES;
	c.At = at;
	c.Frame = Frame;
	c.Seed = Mix(static_cast<unsigned>(at.X) * 73856093u ^ static_cast<unsigned>(at.Y) * 19349663u, static_cast<unsigned>(Frame));
	c.Material = material;
	c.Used = true;
}


void Add_Smoulder(Coord const & at, float level)
{
	if (level <= 0.0f) {
		return;
	}
	if (_SmoulderSerial != _RenderSerial) {
		_SmoulderSerial = _RenderSerial;
		_Smoulders.clear();
	}
	if (static_cast<int>(_Smoulders.size()) < DL::Look::MAX_SMOULDERS) {
		_Smoulders.push_back({ at, level });
	}
}


Coord Deck_Centre(CellClass const & cell, bool deck)
{
	Coord c = cell.Cell_Coord();
	c.Z = Map.Get_Height_GL(c) + (deck ? BRIDGE_LEPTON_HEIGHT : 0);
	return c;
}


void Dust_Colour(int material, float & r, float & g, float & b)
{
	switch (material) {
		case DL::MATERIAL_WOOD: r = 0.50f; g = 0.40f; b = 0.30f; break;
		case DL::MATERIAL_METAL:
		case DL::MATERIAL_STEEL: r = 0.45f; g = 0.44f; b = 0.43f; break;
		default: r = 0.62f; g = 0.59f; b = 0.54f; break;
	}
}


// Dust hanging and chips falling where a piece has just dropped a stage.
void Draw_Changes(float now, float alpha, float dev)
{
	float const life = DL::Look::CHANGE_LIFE_S * static_cast<float>(TICKS_PER_SECOND);
	for (StageChange & ev : _Changes) {
		if (!ev.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - ev.Frame) + alpha;
		if (age > life) {
			ev.Used = false;
			continue;
		}
		if (age < 0.0f || !Visible(ev.At)) {
			continue;
		}
		float r, g, b;
		Dust_Colour(ev.Material, r, g, b);
		float const u = age / life;
		int const ground = Map.Get_Height_GL(ev.At);
		for (int k = 0; k < DL::Look::CHANGE_PUFFS; k++) {
			unsigned const ks = Mix(ev.Seed, 60u + static_cast<unsigned>(k));
			Coord c = ev.At;
			float const ang = TWO_PI * Hash(ks, 1u);
			c.X += static_cast<int>(std::cos(ang) * 50.0f * (0.3f + 0.7f * u));
			c.Y += static_cast<int>(std::sin(ang) * 50.0f * (0.3f + 0.7f * u));
			c.Z += static_cast<int>(30.0f * u + 12.0f * static_cast<float>(k));
			float cx, cy;
			Project(c, cx, cy);
			float const rad = 4.0f + 8.0f * u + 2.0f * Hash(ks, 2u);
			GpuCfxShape s;
			s.List = GPU_CFX_WORLD;
			s.Blend = GPU_CFX_ALPHA;
			s.Kind = GPU_CFX_PUFF;
			s.Seed = Hash(ks, 3u);
			s.Age = u;
			s.Time = now;
			s.R = r;
			s.G = g;
			s.B = b;
			s.A = std::min(1.0f, DL::Look::CHANGE_PUFF_A * (1.0f - u) * std::min(1.0f, u / 0.08f) * dev);
			s.P[0] = rad;
			s.P[2] = 0.6f;
			GpuCfx_Box(s, cx + 0.5f, cy + 0.5f, rad, rad * 0.75f, Depth(c, 16.0f));
		}
		for (int k = 0; k < DL::Look::CHANGE_DEBRIS; k++) {
			unsigned const ks = Mix(ev.Seed, 90u + static_cast<unsigned>(k));
			float const ang = TWO_PI * Hash(ks, 1u);
			float const sp = 1.5f + 2.5f * Hash(ks, 2u);
			float const vz = 4.0f + 5.0f * Hash(ks, 3u);
			float const t = age;
			Coord c = ev.At;
			c.X += static_cast<int>(std::cos(ang) * sp * t);
			c.Y += static_cast<int>(std::sin(ang) * sp * t);
			c.Z += static_cast<int>(vz * t - 1.0f * t * t);
			if (c.Z < ground) {
				continue;
			}
			float cx, cy;
			Project(c, cx, cy);
			float const rad = 1.0f + 0.8f * Hash(ks, 4u);
			GpuCfxShape s;
			s.List = GPU_CFX_WORLD;
			s.Blend = GPU_CFX_ALPHA;
			s.Kind = GPU_CFX_PUFF;
			s.Seed = Hash(ks, 5u);
			s.Time = now;
			s.R = r * 0.45f;
			s.G = g * 0.45f;
			s.B = b * 0.45f;
			s.A = std::min(1.0f, DL::Look::CHANGE_DEBRIS_A * (1.0f - u * u) * dev);
			s.P[0] = rad;
			s.P[2] = 0.2f;
			GpuCfx_Box(s, cx + 0.5f, cy + 0.5f, rad, rad, Depth(c, 14.0f));
		}
	}
}


// Embers and a thread of smoke at the broken ends of bridge spans, on the render clock.
void Draw_Smoulders(float now, float dev)
{
	if (_SmoulderSerial + 2 < _RenderSerial) {
		_Smoulders.clear();
	}
	for (Smoulder const & smoulder : _Smoulders) {
		Coord const & at = smoulder.At;
		if (!Visible(at)) {
			continue;
		}
		unsigned const id = static_cast<unsigned>(at.X) * 73856093u ^ static_cast<unsigned>(at.Y) * 19349663u;
		int const slot = static_cast<int>(now * 0.7f + Hash(id, 4u) * 9.0f);
		float const flick = 0.55f + 0.45f * Hash(id, static_cast<unsigned>(now * 9.0f));
		Coord const spot = Surface_Point(at, Mix(id, static_cast<unsigned>(slot)), 70.0f, 4, 14);
		Glow(spot, 3.0f + 1.5f * flick, 1.0f, 0.45f, 0.12f, DL::Look::SMOULDER_GLOW_A * flick * dev * smoulder.Level, 14.0f, now);
		float const u = std::fmod(now * 0.35f + Hash(id, 6u), 1.0f);
		Coord s0 = spot;
		s0.Z += static_cast<int>(10.0f + 60.0f * u);
		float cx, cy;
		Project(s0, cx, cy);
		float const rad = 3.0f + 6.0f * u;
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_PUFF;
		s.Seed = Hash(id, 7u);
		s.Age = u;
		s.Time = now;
		s.R = 0.30f;
		s.G = 0.29f;
		s.B = 0.28f;
		s.A = std::min(1.0f, DL::Look::SMOULDER_SMOKE_A * (1.0f - u) * std::min(1.0f, u / 0.1f) * dev * smoulder.Level);
		s.P[0] = rad;
		s.P[2] = 0.8f;
		GpuCfx_Box(s, cx + 0.5f, cy + 0.5f, rad, rad * 0.8f, Depth(s0, 18.0f));
	}
}


bool Is_Head_Tile(CellClass const & c)
{
	using Iso = IsometricTileTypeClass;
	auto head_of = [&](IsometricTileType set) {
		int const rel = static_cast<int>(c.ITType) - static_cast<int>(set) + 1;
		return rel == Iso::BridgeTopLeft1 || rel == Iso::BridgeTopLeft2 || rel == Iso::BridgeBottomRight1 || rel == Iso::BridgeBottomRight2
			|| rel == Iso::BridgeTopRight1 || rel == Iso::BridgeTopRight2 || rel == Iso::BridgeBottomLeft1 || rel == Iso::BridgeBottomLeft2;
	};
	if (c.Is_Tile_Bridge() && Iso::BridgeSet != ISOTILE_INVALID && head_of(Iso::BridgeSet)) {
		return true;
	}
	return c.Is_Tile_Train_Bridge() && Iso::TrainBridgeSet != ISOTILE_INVALID && head_of(Iso::TrainBridgeSet);
}


// Bridge heads are ground tiles in the terrain pass: a damaged one gets a decal on the ground list, and its edges smoulder.
void Draw_Heads(float now, float dev)
{
	if (!_HeadsBuilt) {
		_HeadsBuilt = true;
		_HeadCells.clear();
		Map.Reset_Iterator();
		for (CellClass * c = Map.Iterate(); c != nullptr; c = Map.Iterate()) {
			if (c->ITType != ISOTILE_NONE && Is_Head_Tile(*c)) {
				_HeadCells.push_back(Cell_Key(c->CellID));
			}
		}
	}
	for (int key : _HeadCells) {
		CellClass const & c = Map[Cell(key & 0xFFFF, key >> 16)];
		int const stage = DL::Bridge_Head_Look(c.IsBridgeDamaged != 0).Stage;
		Coord at = c.Cell_Coord();
		at.Z = Map.Get_Height_GL(at);
		int & last = _HeadStage.emplace(key, -1).first->second;
		bool const rose = DL::Stage_Rose(last, stage);
		if (rose && Visible(at)) {
			Add_Change(at, DL::MATERIAL_DECK);
		}
		// Embers and smoke last a short while after the head broke, then fade; a head already broken at load stays quiet.
		int & broken = _HeadBroken.emplace(key, -100000).first->second;
		if (rose) {
			broken = Frame;
		}
		float const ember = (stage == 0) ? 0.0f : DL::Ember_Level((static_cast<float>(Frame - broken) + Alpha()) / static_cast<float>(TICKS_PER_SECOND));
		if (stage == 0 || !Visible(at)) {
			continue;
		}
		Add_Smoulder(at, ember);
		float x, y;
		Project(at, x, y);
		GpuCfxShape s;
		s.List = GPU_CFX_GROUND;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_DECAY;
		s.Seed = Hash(static_cast<unsigned>(key), 11u);
		s.Time = now;
		s.A = std::min(1.0f, dev);
		s.P[0] = DL::Stage_Strength(stage, 2) * DL::Look::SCALE_BRIDGE;
		s.P[1] = 0.55f;
		s.P[2] = 0.7f * ember;
		GpuCfx_Box(s, x + 0.5f, y + 0.5f, 24.0f, 12.0f, Ground_Depth(at, 2.0f));
	}
}


/*
 * ---- Bridge repair build-in ---------------------------------------------------------------------
 * A render-side record of when a restored segment appears; the map's own state is only read. Kept per cell
 * for a few seconds, dropped once shown, and never saved, so a loaded game replays nothing.
 */
struct BuildCell
{
	float Start;		// Render clock (seconds) at which the segment appears.
	int NoteFrame;		// Game frame of the repair, to drop records a load leaves behind.
};

struct PendingCell
{
	int Key;
	int Distance;		// Cells from the hut.
};

std::unordered_map<int, BuildCell> _Building;
std::vector<PendingCell> _Pending;		// Segments the running repair restored; timed when it ends.
int _RepairDepth = 0;
int _HutX = 0, _HutY = 0;


// True while the cell's restored bridge segment waits for its turn (its deck and shadow are not drawn).
bool Build_Waiting(CellClass const & cell)
{
	if (_Building.empty()) {
		return false;
	}
	auto const it = _Building.find(Cell_Key(cell.CellID));
	if (it == _Building.end()) {
		return false;
	}
	return !BridgeBuild::Shown(Clock() - it->second.Start);
}


// The repair has ended: its segments appear one after another from the one nearest the hut.
void Time_Pending(void)
{
	if (_Pending.empty()) {
		return;
	}
	int first = _Pending.front().Distance;
	for (PendingCell const & p : _Pending) {
		first = std::min(first, p.Distance);
	}
	float const now = Clock();
	for (PendingCell const & p : _Pending) {
		BuildCell & b = _Building[p.Key];
		b.Start = now + BridgeBuild::Start_Delay(p.Distance, first);
		b.NoteFrame = Frame;
	}
	_Pending.clear();
}


void Prune_Building(void)
{
	if (_Building.empty()) {
		return;
	}
	float const now = Clock();
	for (auto it = _Building.begin(); it != _Building.end();) {
		float const age = now - it->second.Start;
		bool const gone = Frame < it->second.NoteFrame || BridgeBuild::Shown(age) || age < -(BridgeBuild::Look::MAX_DELAY_S + 1.0f);
		it = gone ? _Building.erase(it) : std::next(it);
	}
}


void Clear_All(void)
{
	_Building.clear();
	_Pending.clear();
	_State.clear();
	_SeenAnims.clear();
	_Welds.clear();
	for (BloodPool & p : _Pools) {
		p.Used = false;
	}
	for (Pock & p : _Pocks) {
		p.Used = false;
	}
	for (BridgeHit & h : _BridgeHits) {
		h.Used = false;
	}
	_Cells.clear();
	for (StageChange & c : _Changes) {
		c.Used = false;
	}
	_Smoulders.clear();
	_HeadCells.clear();
	_HeadStage.clear();
	_HeadBroken.clear();
	_HeadsBuilt = false;
}

}


bool DamageFX::Begin_Cell(CellClass const & cell)
{
	OverlayType const ov = cell.Overlay;
	if (ov == OVERLAY_NONE || TacticalMap == nullptr || !Options.DamageDetail || !GpuSprite_Skip_Cpu || !GpuCfx_Recording()) {
		return false;
	}
	float const dev = Dev_Look(DEVLOOK_DAMAGE);
	bool const building = Build_Waiting(cell);
	if (dev <= 0.0f && !building) {
		return false;
	}
	DL::BridgeLook look = { 0, false, false };
	int kind = DL::KIND_WALL;
	int last = 1;
	float strength = 0.0f;
	bool deck = false;
	OverlayTypeClass const * otype = OverlayTypes[ov];
	int armor = static_cast<int>(otype->Armor);
	if (cell.IsBridgeDeck && (ov == OVERLAY_BRIDGE1 || ov == OVERLAY_BRIDGE2 || ov == OVERLAY_RAIL_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE2)) {
		kind = DL::KIND_BRIDGE_HIGH;
		look = DL::High_Bridge_Look(cell.OverlayData);
		last = DL::HIGH_LAST_STAGE;
		deck = true;
		strength = DL::Bridge_Strength(look, last);
	} else if (ov >= OVERLAY_LOWBRIDGE_FIRST && ov <= OVERLAY_LOWBRIDGE_LAST) {
		kind = DL::KIND_BRIDGE_LOW;
		look = DL::Low_Bridge_Look(static_cast<int>(ov) - static_cast<int>(OVERLAY_LOWBRIDGE_FIRST) + 1);
		last = DL::LOW_LAST_STAGE;
		strength = DL::Bridge_Strength(look, last);
	} else if (otype->IsWall) {
		kind = (ov == OVERLAY_FENCE || ov == OVERLAY_BARBWIRE_WALL) ? DL::KIND_FENCE : DL::KIND_WALL;
		strength = DL::Wall_Strength(cell.OverlayData, otype->DamageLevels);
		look.Stage = DL::Wall_Stage(cell.OverlayData);
		last = std::max(1, otype->DamageLevels - 1);
	} else {
		return false;
	}

	Coord const centre = Deck_Centre(cell, deck);
	if (!Visible(centre)) {
		return false;
	}
	int const key = Cell_Key(cell.CellID);
	CellState & st = _Cells[key];
	bool const rose = DL::Stage_Rose(st.Stage, look.Stage);
	if (rose) {
		Add_Change(centre, DL::Material_Of(armor, kind, false));
	}
	// Embers, glow and smoke last a short while after the piece broke, then fade; one already broken when first seen stays quiet.
	float ember = 0.0f;
	if (look.Broken) {
		if (!st.Broken && rose) {
			st.BrokenFrame = Frame;
		}
		ember = DL::Ember_Level((static_cast<float>(Frame - st.BrokenFrame) + Alpha()) / static_cast<float>(TICKS_PER_SECOND));
		Add_Smoulder(centre, ember);
	}
	st.Broken = look.Broken;
	float hit_fade = 0.0f;
	{
		float const age = static_cast<float>(Frame - st.HitFrame) + Alpha();
		if (age >= 0.0f && age < static_cast<float>(DL::Look::HIT_FRAMES)) {
			hit_fade = std::min(0.99f, 1.0f - age / static_cast<float>(DL::Look::HIT_FRAMES));
		}
	}
	if (strength <= 0.0f && hit_fade <= 0.0f && !building) {
		return false;
	}

	int const material = DL::Material_Of(armor, kind, false);
	Coord origin;
	origin.X = 0;
	origin.Y = 0;
	origin.Z = centre.Z;
	float ax, ay;
	Project(origin, ax, ay);
	float params[8] = {};
	params[0] = std::min(1.4f, strength * DL::Kind_Scale(kind)) * dev;
	params[1] = DL::Mode_Word(material, DL::Hash01(static_cast<uint32_t>(kind), 77u));
	params[2] = ax;
	params[3] = ay;
	// A broken end's cue carries its fading as the fraction over 2: 2.00 full embers, 2.49 none (fs_gpusprite.sc Damage_Structure).
	params[4] = look.Sag ? DL::Look::CUE_SAG : ((look.Broken && ember > 0.0f) ? DL::Look::CUE_BROKEN + 0.49f * (1.0f - ember) : DL::Look::CUE_NONE);
	if (hit_fade > 0.0f) {
		Coord hp = centre;
		hp.X += st.HitDX;
		hp.Y += st.HitDY;
		float hx, hy;
		Project(hp, hx, hy);
		float const rad = (LD::HIT_PX + LD::HIT_PX_PER_TIER * static_cast<float>(st.HitTier)) * LD::HIT_PX_BUILDING;
		params[5] = hx - ax;
		params[6] = hy - ay;
		params[7] = std::floor(rad) + hit_fade * std::min(1.0f, dev);
	}
	SpriteFx_Ensure_Frame();
	GpuSprite_Set_Damage(params, building ? 0.0f : -1.0f);
	return true;
}


bool DamageFX::Begin_Cell_Shadow(CellClass const & cell)
{
	OverlayType const ov = cell.Overlay;
	if (ov == OVERLAY_NONE || TacticalMap == nullptr || !Options.DamageDetail || !GpuSprite_Skip_Cpu || !GpuCfx_Recording() || !Build_Waiting(cell)) {
		return false;
	}
	bool const deck = cell.IsBridgeDeck && (ov == OVERLAY_BRIDGE1 || ov == OVERLAY_BRIDGE2 || ov == OVERLAY_RAIL_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE2);
	Coord const centre = Deck_Centre(cell, deck);
	if (!Visible(centre)) {
		return false;
	}
	Coord origin;
	origin.X = 0;
	origin.Y = 0;
	origin.Z = centre.Z;
	float ax, ay;
	Project(origin, ax, ay);
	float params[8] = {};
	params[2] = ax;
	params[3] = ay;
	GpuSprite_Set_Damage(params, 0.0f);
	return true;
}


void DamageFX::Bridge_Repair_Begin(Cell const & hut)
{
	if (_RepairDepth++ == 0) {
		_HutX = hut.X;
		_HutY = hut.Y;
	}
}


void DamageFX::Bridge_Repair_End(void)
{
	if (_RepairDepth > 0 && --_RepairDepth == 0) {
		Time_Pending();
	}
}


void DamageFX::Bridge_Built(Cell const & cell, OverlayType before)
{
	if (_RepairDepth <= 0 || TacticalMap == nullptr || !Options.DamageDetail) {
		return;
	}
	int const key = Cell_Key(cell);
	OverlayType const now = Map[cell].Overlay;
	bool comes_in = (before == OVERLAY_NONE);		// A high or train bridge deck that was missing.
	if (now >= OVERLAY_LOWBRIDGE_FIRST && now <= OVERLAY_LOWBRIDGE_LAST) {
		comes_in = before >= OVERLAY_LOWBRIDGE_FIRST && before <= OVERLAY_LOWBRIDGE_LAST
			&& BridgeBuild::Low_Piece_Comes_In(static_cast<int>(before) - static_cast<int>(OVERLAY_LOWBRIDGE_FIRST) + 1);
	}
	if (!comes_in) {
		_Building.erase(key);		// A standing segment is swapped at once.
		return;
	}
	if (static_cast<int>(_Building.size() + _Pending.size()) >= BridgeBuild::Look::MAX_CELLS) {
		return;
	}
	_Pending.push_back({ key, BridgeBuild::Cell_Distance(cell.X, cell.Y, _HutX, _HutY) });
}


bool DamageFX::Begin_Terrain(TerrainClass const & terrain)
{
	if (TacticalMap == nullptr || !GpuSprite_Skip_Cpu || !GpuCfx_Recording() || terrain.Class == nullptr) {
		return false;
	}
	Coord const centre = terrain.Center_Coord();
	// A tree that burns or has burnt: the fire and its char on the sprite, a look of the fire rather than of damage.
	float burn[8] = {};
	if (Visible(centre) && ShaderFX::Tree_Burn_Look(terrain, burn)) {
		SpriteFx_Ensure_Frame();
		GpuSprite_Set_Damage(burn);
		return true;
	}
	if (!Options.DamageDetail) {
		return false;
	}
	float const dev = Dev_Look(DEVLOOK_DAMAGE);
	if (dev <= 0.0f || terrain.Is_Animating() || !Visible(centre)) {
		return false;
	}
	bool const tree = terrain.Class->IsFlammable;
	int const kind = tree ? DL::KIND_TREE : DL::KIND_TERRAIN;
	float const strength = DL::Health_Strength(static_cast<float>(terrain.Get_Health_Ratio()), DL::Look::TERRAIN_START, DL::Look::TERRAIN_FULL);
	if (strength <= 0.0f) {
		return false;
	}
	unsigned const id = static_cast<unsigned>(terrain.ID);
	float ax, ay;
	Project(centre, ax, ay);
	float params[8] = {};
	params[0] = strength * DL::Kind_Scale(kind) * dev;
	params[1] = DL::Mode_Word(DL::Material_Of(static_cast<int>(terrain.Class->Armor), kind, tree), Hash(id, 77u));
	params[2] = ax;
	params[3] = ay;
	SpriteFx_Ensure_Frame();
	GpuSprite_Set_Damage(params);
	return true;
}


void DamageFX::Cell_Hit(Coord const & at, int strength, WarheadTypeClass const * warhead)
{
	if (TacticalMap == nullptr || !Options.DamageDetail || !GpuCfx_Recording() || strength <= 0 || !Visible(at)) {
		return;
	}
	if (warhead != nullptr && warhead->IsEMEffect) {
		return;
	}
	Cell const cell = at.As_Cell();
	CellClass const & c = Map[cell];
	Cell key_cell = cell;
	if (c.IsUnderBridge) {
		CellClass const * deck = c.IsBridgeDeck ? &c : c.BridgeDeckCell;
		if (deck != nullptr) {
			key_cell = deck->CellID;
		}
	}
	CellState & st = _Cells[Cell_Key(key_cell)];
	Coord const centre = Map[key_cell].Cell_Coord();
	st.HitFrame = Frame;
	st.HitDX = std::clamp(at.X - centre.X, -128, 128);
	st.HitDY = std::clamp(at.Y - centre.Y, -128, 128);
	st.HitTier = Damage_Tier(strength);
}


bool DamageFX::Begin(ObjectClass * object)
{
	if (object == nullptr || TacticalMap == nullptr || !GpuSprite_Skip_Cpu || !GpuCfx_Recording()) {
		return false;
	}
	RTTIType const rtti = object->RTTI;
	if (rtti != RTTI_UNIT && rtti != RTTI_AIRCRAFT && rtti != RTTI_BUILDING && rtti != RTTI_INFANTRY) {
		return false;
	}
	float const dev = Dev_Look(DEVLOOK_DAMAGE);
	// A structure drawn from memory under fog of war must not show its live health.
	if (dev <= 0.0f || !Seen_Normally(static_cast<TechnoClass *>(object)) || !Visible(object->Center_Coord())) {
		return false;
	}
	unsigned const id = static_cast<unsigned>(object->ID);
	float const ratio = static_cast<float>(object->Get_Health_Ratio());
	float damage = std::clamp((LD::START_HEALTH - ratio) / (LD::START_HEALTH - LD::FULL_HEALTH), 0.0f, 1.0f);
	float mode = 0.0f;
	if (rtti == RTTI_BUILDING) {
		float scale = 1.0f;
		mode = static_cast<float>(Building_Material(static_cast<BuildingClass const *>(object), scale));
		damage *= scale;
	}
	if (rtti == RTTI_INFANTRY) {
		InfantryClass const * inf = static_cast<InfantryClass const *>(object);
		bool const cyborg = inf->Class != nullptr && inf->Class->IsCyborg;
		mode = cyborg ? 0.0f : 1.0f;
		damage *= cyborg ? LD::CYBORG_SHARE : 1.0f;
	}
	auto it = _State.find(id);
	ObjState * st = (it != _State.end()) ? &it->second : nullptr;
	float hit_fade = 0.0f;
	if (st != nullptr) {
		st->LastSeen = std::max(st->LastSeen, Frame);
		damage *= 1.0f - LD::REPAIR_CLEAN * st->Weld;
		float const age = static_cast<float>(Frame - st->HitFrame) + Alpha();
		if (age >= 0.0f && age < LD::HIT_LIFE) {
			hit_fade = std::min(0.99f, 1.0f - age / LD::HIT_LIFE);
		}
	} else if (damage > 0.0f) {
		st = &_State.emplace(id, ObjState()).first->second;
		st->LastSeen = Frame;
	}
	if (damage <= 0.0f && hit_fade <= 0.0f) {
		return false;
	}

	Coord const center = object->Center_Coord();
	float ax, ay;
	Project(center, ax, ay);
	int const dir = Body_Dir(object);
	float params[8] = {};
	params[0] = damage * dev;
	params[1] = DL::Mode_Word(static_cast<int>(mode), Hash(id, 77u));
	if (mode >= 1.5f) {
		SpriteFx_Ensure_Frame();
	}
	params[2] = ax;
	params[3] = ay;
	params[4] = (dir >= 0) ? Dir_Radians(dir) + 10.0f : 0.0f;
	if (hit_fade > 0.0f && st != nullptr) {
		float dx = static_cast<float>(st->HitDX);
		float dy = static_cast<float>(st->HitDY);
		if (dir >= 0 && st->HitDir >= 0) {
			float const turn = Dir_Radians(dir - st->HitDir);
			float const c = std::cos(turn);
			float const s = std::sin(turn);
			float const rx = dx * c - dy * s;
			dy = dx * s + dy * c;
			dx = rx;
		}
		Coord hp = center;
		hp.X += static_cast<int>(dx);
		hp.Y += static_cast<int>(dy);
		hp.Z += st->HitDZ;
		float hx, hy;
		Project(hp, hx, hy);
		float const rad = (LD::HIT_PX + LD::HIT_PX_PER_TIER * static_cast<float>(st->HitTier)) * ((rtti == RTTI_BUILDING) ? LD::HIT_PX_BUILDING : 1.0f);
		params[5] = hx - ax;
		params[6] = hy - ay;
		params[7] = std::floor(rad) + hit_fade * std::min(1.0f, dev);
	}
	if (st != nullptr) {
		Low_Health_Sparks(object, *st, dev);
	}
	GpuSprite_Set_Damage(params);
	return true;
}


void DamageFX::End(bool begun)
{
	if (begun) {
		GpuSprite_Set_Damage(nullptr);
	}
}


void DamageFX::Object_Hit(ShaderFX::HitInfo const & hit, ObjectClass const * object, int damage, WarheadTypeClass const * warhead, bool destroyed)
{
	if (!hit.Valid || damage == 0 || TacticalMap == nullptr) {
		return;
	}
	bool const infantry = hit.Rtti == static_cast<int>(RTTI_INFANTRY);
	if (damage < 0) {
		if (hit.Rtti == static_cast<int>(RTTI_UNIT)) {
			_State[hit.Id].RepairHitFrame = Frame;
		}
		return;
	}
	if (infantry) {
		if (destroyed && !hit.Cyborg && (warhead == nullptr || (!warhead->IsFire && !warhead->IsEMEffect))) {
			Add_Blood(hit);
		}
		return;
	}
	if (destroyed) {
		_State.erase(hit.Id);
		return;
	}
	// The point on the object facing the blast, inside its size, a little up its side (as shaderfx.cpp's hit flash).
	float dx = static_cast<float>(hit.Blast.X - hit.Center.X);
	float dy = static_cast<float>(hit.Blast.Y - hit.Center.Y);
	float const d = std::sqrt(dx * dx + dy * dy);
	float const reach = std::min(d, hit.Radius * 0.7f);
	if (d > 1.0f) {
		dx = dx / d * reach;
		dy = dy / d * reach;
	}
	ObjState & st = _State[hit.Id];
	st.LastSeen = Frame;
	st.HitFrame = Frame;
	st.HitDX = static_cast<int>(dx);
	st.HitDY = static_cast<int>(dy);
	int const lift = (hit.Rtti == static_cast<int>(RTTI_BUILDING)) ? 64 : 24;
	st.HitDZ = std::max(0, std::min(hit.Blast.Z - hit.Center.Z, lift * 2)) + lift / 2;
	st.HitTier = Damage_Tier(damage);
	st.HitDir = (object != nullptr) ? Body_Dir(object) : -1;
}


void DamageFX::Bridge_Hit(Coord const & at, int strength, WarheadTypeClass const * warhead)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording() || strength <= 0 || !Visible(at)) {
		return;
	}
	if (warhead != nullptr && warhead->IsEMEffect) {
		return;
	}
	Cell_Hit(at, strength, warhead);
	BridgeHit & h = _BridgeHits[_BridgeHead];
	_BridgeHead = (_BridgeHead + 1) % LD::BRIDGE_HITS;
	h.At = at;
	h.Frame = Frame;
	h.Seed = Mix(static_cast<unsigned>(at.X) * 73856093u ^ static_cast<unsigned>(at.Y) * 19349663u, static_cast<unsigned>(Frame));
	h.Tier = static_cast<uint8_t>(Damage_Tier(strength));
	h.Used = true;
}


bool DamageFX::Replaces_Hit_Anim(AnimClass const & anim)
{
	// With "Tracers and impacts" at 0 no puff is drawn, so the sprite stays.
	if (TacticalMap == nullptr || !GpuCfx_Recording() || Dev_Look(DEVLOOK_COMBAT) <= 0.0f || !Is_Bullet_Hit_Anim(anim)) {
		return false;
	}
	return Ground_Hit(anim.Get_Coord());
}


void DamageFX::Render(void)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording()) {
		return;
	}
	_RenderSerial++;
	_Sparks = 0;
	if (_LastFrame < 0 || Frame < _LastFrame || Frame - _LastFrame > 30) {
		Clear_All();
		_LastFrame = Frame;
	}
	if (Frame != _LastFrame) {
		Track_Bullet_Hits();
		Track_Repairs();
		if ((Frame & 63) == 0) {
			for (auto it = _State.begin(); it != _State.end();) {
				ObjState const & st = it->second;
				bool const stale = Frame - st.LastSeen > 450 && Frame - st.HitFrame > 450 && st.Weld <= 0.0f;
				it = stale ? _State.erase(it) : std::next(it);
			}
		}
		_LastFrame = Frame;
	}
	Prune_Building();
	float const now = Clock();
	float const alpha = Alpha();
	float const dev = Dev_Look(DEVLOOK_DAMAGE);
	Draw_Pocks(now, alpha, Dev_Look(DEVLOOK_COMBAT));
	if (dev <= 0.0f) {
		return;
	}
	Draw_Blood(now, alpha, dev);
	Draw_Bridge_Hits(now, alpha, dev);
	Draw_Welds(now, alpha, dev);
	if (Options.DamageDetail) {
		Draw_Heads(now, dev);
		Draw_Changes(now, alpha, dev);
		Draw_Smoulders(now, dev);
	}
}


void DamageFX::Add_Lights(void)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording()) {
		return;
	}
	float const dev = Dev_Look(DEVLOOK_DAMAGE);
	if (dev <= 0.0f) {
		return;
	}
	for (Weld const & w : _Welds) {
		Coord const at = Weld_Point(w, Frame / LD::WELD_SLOT);
		if (!Visible(at)) {
			continue;
		}
		float const flick = 0.6f + 0.4f * Hash(w.Id, static_cast<unsigned>(Clock() * 30.0f));
		float const k = LD::WELD_LIGHT * w.Level * flick * dev;
		GpuWorldLight l;
		l.Kind = GPU_LIGHT_POINT;
		l.X = static_cast<float>(at.X);
		l.Y = static_cast<float>(at.Y);
		l.Z = static_cast<float>(at.Z);
		l.Reach = LD::WELD_LIGHT_REACH;
		l.R = std::min(0.92f, LD::WELD_R * k);
		l.G = std::min(0.92f, LD::WELD_G * k);
		l.B = std::min(0.92f, LD::WELD_B * k);
		l.KZ = 1.0f;
		float sx = 0.0f;
		float sy = 0.0f;
		Project(at, sx, sy);
		l.ScreenX = sx;
		l.ScreenY = sy;
		l.ScreenR = LD::WELD_LIGHT_REACH * LEPTONS_TO_PX;
		GpuLight_Add(GPU_LIGHT_FLASH, l);
	}
}
