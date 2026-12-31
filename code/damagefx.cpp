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
#include "narrowhigh.h"
#include "bridgeimpact.h"
#include "overtype.h"
#include "overlay.hh"
#include "isotype.h"
#include "isotype.hh"
#include "spritefx.h"
#include "terrain.h"
#include "terrtype.h"
#include "aircraft.h"
#include "airctype.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "devoptions.h"
#include "edgescenery.h"
#include "globals.h"
#include "gpucfx.h"
#include "bridge3d.h"
#include "gpulight.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "infantry.h"
#include "infatype.h"
#include "renderinterp.h"
#include "rules.h"
#include "vehicle3d.h"
#include "scenario.h"
#include "session.h"
#include "tactical.h"
#include "techno.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "waterdisp.h"
#include "viewdiag.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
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
		if (!EdgeScenery::Is_Uncovered(cell)) {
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


// Genuinely wooden civilian structures (rules.ini assigns Armor=wood to 70+ steel/concrete faction buildings for balance).
bool Is_Wooden_Civilian_Building(BuildingTypeClass const * t)
{
	if (t == nullptr) {
		return false;
	}
	char const * n = t->IniName;
	return stricmp(n, "ABAN01") == 0
		|| stricmp(n, "ABAN05") == 0
		|| stricmp(n, "ABAN06") == 0
		|| stricmp(n, "ABAN10") == 0
		|| stricmp(n, "ABAN11") == 0
		|| stricmp(n, "ABAN12") == 0
		|| stricmp(n, "ABAN13") == 0
		|| stricmp(n, "CABHUT") == 0;
}


// The structure look's material for a building: only genuinely wooden civilian buildings take MATERIAL_WOOD;
// military/industrial/tech structures with Armor=wood route cleanly to concrete (pads/urban blocks) or steel.
int Type_Material(BuildingTypeClass const * t, float & scale)
{
	scale = 1.0f;
	if (t == nullptr || t->IsFirestormWall) {
		return DL::MATERIAL_METAL;
	}
	int const armor = static_cast<int>(t->Armor);
	bool const gate = t->IsGate || t->IsWall || t->IsLaserFencePost;
	int const kind = gate ? DL::KIND_WALL : DL::KIND_STRUCTURE;
	if (armor == DL::ARMOR_WOOD) {
		scale = DL::Kind_Scale(kind);
		if (Is_Wooden_Civilian_Building(t)) {
			return DL::MATERIAL_WOOD;
		}
		if (t->IsFlat || strnicmp(t->IniName, "CITY", 4) == 0 || strnicmp(t->IniName, "ABAN", 4) == 0
			|| strnicmp(t->IniName, "CA", 2) == 0 || strnicmp(t->IniName, "CT", 2) == 0) {
			return DL::MATERIAL_CONCRETE;
		}
		return DL::MATERIAL_STEEL;
	}
	if ((t->IsTechBuilding || gate) && armor == DL::ARMOR_CONCRETE) {
		scale = DL::Kind_Scale(kind);
		return DL::Material_Of(armor, kind, false);
	}
	return DL::MATERIAL_METAL;
}


int Building_Material(BuildingClass const * b, float & scale)
{
	if (!Options.DamageDetail) {
		scale = 1.0f;
		return DL::MATERIAL_METAL;
	}
	return Type_Material(b->Class, scale);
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
	Coord center = object->Center_Coord();
	unsigned short heading = 0;
	RenderInterp::Rolled_Aside(object, center, heading);		// Beside its place while it rolls round.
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
	bool Crushed;
	bool Used;
};

BloodPool _Pools[LD::POOLS] = {};
int _PoolHead = 0;


void Add_Blood(ShaderFX::HitInfo const & hit, bool crushed = false)
{
	Coord at = hit.Center;
	int const ground = Map.Get_Height_GL(at);
	if (at.Z - ground > 100 || Map[at.As_Cell()].Land_Type() == LAND_WATER || GpuTerrain_Water_Share_At(at.X, at.Y) > 0.5f) {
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
	p.Crushed = crushed;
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
		static constexpr float IMPACT_POOL_IN_FRAMES = 6.0f;
		float const in = p.Crushed
			? std::clamp((age - 1.0f) / LD::CRUSH_POOL_IN_FRAMES, 0.0f, 1.0f)
			: std::clamp(age / IMPACT_POOL_IN_FRAMES, 0.0f, 1.0f);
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
		if (p.Crushed) {
			float const rad = LD::CRUSH_POOL_PX * (0.85f + 0.3f * Hash(p.Seed, 6u)) * spread;
			float const sm_rad = LD::CRUSH_SMEAR_PX * (0.85f + 0.3f * Hash(p.Seed, 8u)) * spread;
			Stain(GPU_CFX_GROUND, x, y, rad, rad * 0.5f, LD::CRUSH_BLOOD_R, LD::CRUSH_BLOOD_G, LD::CRUSH_BLOOD_B,
				LD::CRUSH_POOL_A * k, Hash(p.Seed, 7u), 0.9f, now, depth);
			Stain(GPU_CFX_GROUND, x + p.AwayX * LD::CRUSH_SMEAR_FWD_PX, y + p.AwayY * LD::CRUSH_SMEAR_FWD_PX * 0.5f,
				sm_rad, sm_rad * 0.48f, LD::CRUSH_BLOOD_R, LD::CRUSH_BLOOD_G, LD::CRUSH_BLOOD_B,
				LD::CRUSH_POOL_A * k * 0.85f, Hash(p.Seed, 9u), 0.85f, now, depth);
			Stain(GPU_CFX_GROUND, x - p.AwayX * LD::CRUSH_SMEAR_BACK_PX, y - p.AwayY * LD::CRUSH_SMEAR_BACK_PX * 0.5f,
				sm_rad * 0.78f, sm_rad * 0.38f, LD::CRUSH_BLOOD_R, LD::CRUSH_BLOOD_G, LD::CRUSH_BLOOD_B,
				LD::CRUSH_POOL_A * k * 0.78f, Hash(p.Seed, 10u), 0.85f, now, depth);
			float const drop_in = std::clamp((age - 1.0f) / 3.0f, 0.0f, 1.0f);
			for (int d = 0; d < LD::CRUSH_POOL_DROPS; d++) {
				unsigned const ds = Mix(p.Seed, 20u + static_cast<unsigned>(d));
				float const spread_ang = (Hash(ds, 1u) - 0.5f) * 2.2f;
				float const ca = std::cos(spread_ang);
				float const sa = std::sin(spread_ang);
				float const dx = p.AwayX * ca - p.AwayY * 2.0f * sa;
				float const dy = (p.AwayX * sa + p.AwayY * 2.0f * ca) * 0.5f;
				float const reach = LD::CRUSH_DROP_REACH_MIN + (LD::CRUSH_DROP_REACH_MAX - LD::CRUSH_DROP_REACH_MIN) * Hash(ds, 2u);
				float const dr = LD::CRUSH_DROP_PX_MIN + (LD::CRUSH_DROP_PX_MAX - LD::CRUSH_DROP_PX_MIN) * Hash(ds, 3u);
				Stain(GPU_CFX_GROUND, x + dx * reach, y + dy * reach, dr, dr * 0.6f, LD::CRUSH_BLOOD_R, LD::CRUSH_BLOOD_G, LD::CRUSH_BLOOD_B,
					LD::CRUSH_DROP_A * drop_in * out * dev, Hash(ds, 4u), 0.5f, now, depth);
			}
		} else {
			float const rad = LD::POOL_PX * (0.85f + 0.3f * Hash(p.Seed, 6u)) * spread;
			Stain(GPU_CFX_GROUND, x, y, rad, rad * 0.5f, LD::BLOOD_R, LD::BLOOD_G, LD::BLOOD_B, LD::POOL_A * k, Hash(p.Seed, 7u), 0.9f, now, depth);
			float const drop_in = std::clamp(age / 3.0f, 0.0f, 1.0f);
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
}


/*
 * ---- Bullet hits on the ground (FX5) ----------------------------------------------------------
 */
enum SurfaceKind : uint8_t {
	SURF_SOIL = 0,
	SURF_HARD = 1,		// Road, rail, rock, pavement: grey chips and sparks.
	SURF_SNOW = 2,
	SURF_ICE = 3,
	SURF_TIBERIUM = 4,
	SURF_WATER = 5		// Open water ricochet splash jet + ripple ring.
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

struct Ricochet
{
	Coord At;
	int Ground;
	int Frame;
	unsigned Seed;
	bool Used;
	bool Building;
};

static constexpr int RICOCHETS = 64;
Ricochet _Ricochets[RICOCHETS] = {};
int _RicochetHead = 0;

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


// Open water hit with no vehicle, structure, aircraft, or bridge deck at the impact point.
bool Water_Hit(Coord const & at)
{
	Cell const cell = at.As_Cell();
	if (!Map.In_Radar(cell)) {
		return false;
	}
	CellClass const & c = Map[cell];
	if (c.Land_Type() != LAND_WATER && GpuTerrain_Water_Depth_At(at.X, at.Y) <= 0.05f) {
		return false;
	}
	int const ground_z = Map.Get_Height_GL(at);
	if (c.IsUnderBridge && at.Z > ground_z + BRIDGE_LEPTON_HEIGHT / 2) {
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
	return at.Z - ground_z <= LD::GROUND_LIFT;
}


void Add_Ricochet(Coord at, int frame, unsigned seed)
{
	Ricochet & r = _Ricochets[_RicochetHead];
	_RicochetHead = (_RicochetHead + 1) % RICOCHETS;
	r.At = at;
	r.Ground = Map.Get_Height_GL(at);
	r.Frame = frame;
	r.Seed = seed;
	r.Used = true;
	r.Building = Map.In_Radar(at.As_Cell()) && Map[at.As_Cell()].Cell_Building() != nullptr;
}


void Add_Pock(Coord at, int frame, unsigned seed, bool water = false)
{
	at.Z = Map.Get_Height_GL(at);
	Pock & p = _Pocks[_PockHead];
	_PockHead = (_PockHead + 1) % LD::POCKS;
	p.At = at;
	p.Frame = frame;
	p.Seed = seed;
	p.Surface = water ? SURF_WATER : Surface_At(at);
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
		if (!Visible(at)) {
			continue;
		}
		bool const water = Water_Hit(at);
		unsigned const seed = Mix(static_cast<unsigned>(a->ID), static_cast<unsigned>(at.X) * 73856093u ^ static_cast<unsigned>(at.Y) * 19349663u);
		bool const ground = !water && Ground_Hit(at);
		if (!Is_Multi_Hit_Anim(*a)) {
			if (water) {
				Add_Pock(at, Frame, seed, true);
			} else if (ground) {
				Add_Pock(at, Frame, seed);
			} else {
				Add_Ricochet(at, Frame, seed);
			}
			continue;
		}
		int const multi_count = water ? 4 : LD::MULTI_SHOTS;
		float const skip_ang = TWO_PI * Hash(seed, 77u);
		float const skip_dx = std::cos(skip_ang);
		float const skip_dy = std::sin(skip_ang);
		for (int s = 0; s < multi_count; s++) {
			unsigned const ss = Mix(seed, static_cast<unsigned>(s));
			Coord c = at;
			if (s > 0) {
				if (water) {
					float const step = 42.0f * static_cast<float>(s);
					c.X += static_cast<int>(skip_dx * step);
					c.Y += static_cast<int>(skip_dy * step);
				} else {
					float const ang = TWO_PI * Hash(ss, 1u);
					float const rad = static_cast<float>(ground ? LD::MULTI_SPREAD : (LD::MULTI_SPREAD / 2)) * (0.3f + 0.7f * Hash(ss, 2u));
					c.X += static_cast<int>(std::cos(ang) * rad);
					c.Y += static_cast<int>(std::sin(ang) * rad);
				}
				if (!Map.In_Radar(c.As_Cell())) {
					continue;
				}
				if (water && !Water_Hit(c)) {
					continue;
				}
				if (ground && !Ground_Hit(c)) {
					continue;
				}
			}
			if (water) {
				Add_Pock(c, Frame + s * LD::MULTI_STAGGER, ss, true);
			} else if (ground) {
				Add_Pock(c, Frame + s * LD::MULTI_STAGGER, ss);
			} else {
				Add_Ricochet(c, Frame + s * LD::MULTI_STAGGER, ss);
			}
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
		case SURF_WATER: r = 0.80f; g = 0.92f; b = 0.98f; break;
		default: r = 0.62f; g = 0.55f; b = 0.42f; break;
	}
}


void Draw_Pocks(float now, float alpha, float dev)
{
	if (dev <= 0.0f) {
		return;
	}
	float const life = LD::POCK_LIFE_S * static_cast<float>(TICKS_PER_SECOND);
	float const water_life = 28.0f;
	float const puff_life = LD::PUFF_LIFE_S * static_cast<float>(TICKS_PER_SECOND);
	for (int i = 0; i < LD::POCKS; i++) {
		Pock & p = _Pocks[i];
		if (!p.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - p.Frame) + alpha;
		bool const water = p.Surface == SURF_WATER;
		if (age > (water ? water_life : life)) {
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
		if (water) {
			// Concentric surface ripple ring.
			float const light = ShaderFX::Water_Light();
			float const ru = std::clamp(age / water_life, 0.0f, 1.0f);
			float const rx = 12.0f + 16.0f * Hash(p.Seed, 3u);
			GpuCfxShape ring;
			ring.List = GPU_CFX_GROUND;
			ring.Blend = GPU_CFX_ALPHA;
			ring.Kind = GPU_CFX_SPLASH;
			ring.Seed = Hash(p.Seed, 4u);
			ring.Age = ru;
			ring.Time = now;
			ring.R = 0.82f * light;
			ring.G = 0.93f * light;
			ring.B = light;
			ring.A = 0.65f * (1.0f - ru) * dev;
			ring.P[1] = light;
			ring.P[2] = 1.0f;
			ring.P[3] = 0.07f;
			GpuCfx_Box(ring, x, y, rx, rx * 0.52f, Ground_Depth(p.At, 2.0f));
			// Sharp upward water jet needle + fine mist droplets.
			if (age < 10.0f) {
				float const ju = age / 10.0f;
				float const jet_h = (11.0f + 9.0f * Hash(p.Seed, 5u)) * std::sin(3.14159265f * ju);
				if (jet_h > 1.0f) {
					GpuCfxShape jet;
					jet.List = GPU_CFX_WORLD;
					jet.Blend = GPU_CFX_ALPHA;
					jet.Kind = GPU_CFX_PUFF;
					jet.Seed = Hash(p.Seed, 6u);
					jet.Age = ju;
					jet.Time = now;
					jet.R = 0.92f * light;
					jet.G = 0.97f * light;
					jet.B = light;
					jet.A = 0.72f * (1.0f - ju) * dev;
					jet.P[0] = 1.6f;
					jet.P[2] = 0.3f;
					GpuCfx_Box(jet, x, y - jet_h * 0.5f, 1.8f + 1.2f * ju, jet_h * 0.5f + 1.0f, Ground_Depth(p.At, 4.0f) - jet_h * 0.5f);
				}
				Sparks(p.At, p.At.Z, p.Seed, 3, 5.5f, 9.0f, 8.0f, age, 0.88f * light, 0.96f * light, light, 0.75f * dev, now);
			}
			continue;
		}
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

	// Metallic ricochet sparks and pinpoint flash for small-arms impacts on vehicles, structures, and bridges.
	for (int i = 0; i < RICOCHETS; i++) {
		Ricochet & r = _Ricochets[i];
		if (!r.Used) {
			continue;
		}
		float const age = static_cast<float>(Frame - r.Frame) + alpha;
		float const life = r.Building ? LD::RICOCHET_LIFE_BUILDING : LD::RICOCHET_LIFE;
		if (age > life * 1.3f) {
			r.Used = false;
			continue;
		}
		if (age < 0.0f || !Visible(r.At)) {
			continue;
		}
		Coord c = r.At;
		c.Z += 8;
		float const flash_px = r.Building ? LD::RICOCHET_FLASH_PX_BUILDING : LD::RICOCHET_FLASH_PX;
		if (age < 2.2f) {
			float const f = 1.0f - age / 2.2f;
			Glow(c, flash_px + 1.4f * (1.0f - f), 1.0f, 0.90f, 0.60f, 0.85f * f * dev, 26.0f, now);
		}
		Sparks(c, r.Ground, r.Seed, r.Building ? LD::RICOCHET_SPARKS_BUILDING : LD::RICOCHET_SPARKS, 10.5f, 9.5f, life, age, 1.0f, 0.82f, 0.42f, 0.95f * dev, now);
		if (age < 6.0f) {
			float const u = age / 6.0f;
			float cx, cy;
			Project(c, cx, cy);
			GpuCfxShape s;
			s.List = GPU_CFX_WORLD;
			s.Blend = GPU_CFX_ALPHA;
			s.Kind = GPU_CFX_PUFF;
			s.Seed = Hash(r.Seed, 91u);
			s.Age = u;
			s.Time = now;
			s.R = 0.72f;
			s.G = 0.70f;
			s.B = 0.68f;
			float const rad = 2.4f + 3.2f * u;
			s.A = std::min(1.0f, 0.24f * (1.0f - u) * std::min(1.0f, u / 0.12f) * dev);
			s.P[0] = rad;
			s.P[2] = 0.6f;
			if (Viewdiag_Ricochet_Mark()) {
				s.R = 1.0f;
				s.G = 0.0f;
				s.B = 0.0f;
				s.A = 1.0f;
			}
			// Ground_Depth is the depth at the ground point's row; the puff sits higher, by the hit's height.
			Coord ground = c;
			ground.Z = Map.Get_Height_GL(c);
			float gx, gy;
			Project(ground, gx, gy);
			GpuCfx_Box(s, cx + 0.5f, cy + 0.5f - 2.0f * u, rad, rad * 0.85f, Ground_Depth(c, 22.0f) - (std::floor(gy) - std::floor(cy)));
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
		Cell const cell = h.At.As_Cell();
		if (age > life || !Map.In_Radar(cell) || !Map[cell].IsUnderBridge) {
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
	for (int i = 0; i < Aircraft.Count(); i++) {
		AircraftClass * a = Aircraft[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo || a->Class == nullptr) {
			continue;
		}
		unsigned const id = static_cast<unsigned>(a->ID);
		auto it = _State.find(id);
		bool const damaged = a->Strength < a->Class->MaxStrength;
		if (it == _State.end()) {
			if (!damaged) {
				continue;
			}
			it = _State.emplace(id, ObjState()).first;
		}
		ObjState & st = it->second;
		st.LastSeen = std::max(st.LastSeen, Frame);
		if (st.LastStrength >= 0 && a->Strength > st.LastStrength) {
			st.RiseFrame = Frame;
		}
		st.LastStrength = a->Strength;
		bool const repairing = Frame - st.RiseFrame <= LD::WELD_HOLD && Frame - st.RepairHitFrame <= LD::WELD_HOLD;
		st.Weld = repairing ? std::min(1.0f, st.Weld + LD::WELD_RISE) : std::max(0.0f, st.Weld - LD::WELD_FALL);
		if (st.Weld > 0.02f && static_cast<int>(_Welds.size()) < LD::MAX_WELDS && Seen_Normally(a)) {
			Weld w;
			w.Center = a->Center_Coord();
			w.Id = id;
			w.Level = st.Weld;
			w.Radius = Object_Radius(a);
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
		Coord at = Weld_Point(w, slot);
		float level = w.Level;
		float burn = 1.0f;
		if (Vehicle3D::Repair_Weld(w.Id, at, burn)) {
			if (burn <= 0.01f) {
				continue;
			}
			level *= burn;
		}
		if (!Visible(at)) {
			continue;
		}
		float const age = static_cast<float>(Frame - slot * LD::WELD_SLOT) + alpha;
		float const flick = 0.55f + 0.45f * Hash(w.Id, static_cast<unsigned>(now * 30.0f));
		Glow(at, LD::WELD_GLOW_PX * (0.8f + 0.4f * flick), LD::WELD_R, LD::WELD_G, LD::WELD_B, LD::WELD_GLOW_A * level * flick * dev, 20.0f, now);
		Sparks(at, Map.Get_Height_GL(at), Mix(w.Id, static_cast<unsigned>(slot)), LD::WELD_SPARKS, 4.0f, 7.0f, 6.0f, age, 1.0f, 0.90f, 0.62f, 0.9f * level * dev, now);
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
std::vector<int> _HeadCells;		// Bridge head & middle pier tiles of the map (found once per map).
bool _HeadsBuilt = false;
std::unordered_map<int, int> _HeadStage;
std::unordered_map<int, int> _HeadBroken;		// Game frame each head tile turned damaged.
DL::BridgeAccumTable _BridgeAccum;				// Render-only cumulative segment stress & blast scorch.
int _LastExplosionFrame = -1;
Coord _LastExplosionCoord = Coord(-1, -1, -1);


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


// The pieces of a narrow elevated bridge coming down (Span_Piece_Fell).
struct FallenPiece {
	Coord Deck;
	int Ground;
	int Started;
	float Delay;
	unsigned Seed;
	bool Steel;
	bool End;
	bool Water;		// It comes down on water: a splash, no dust or lumps.
	bool Ice;		// It breaks through ice, which throws up its own water (icefx.cpp).
	float Crown;	// The size of its splash; 1 is that of a tank shell.
	Coord Splash;	// Its middle, where it meets the water.
	bool Low = false;	// A wooden low bridge: it lies on the ground already.
	int SplashCount = 1;	// The wave and the drops are shared by the pieces next to each other.
	Coord SplashCentre;
	float SplashDelay = 0.0f;
};
std::vector<FallenPiece> _FallenPieces;


// As MapClass::Ice_Solidification_AI asks it before it breaks the ice under a piece.
bool Breaks_Ice(CellClass const & cell)
{
	return Scen->Theater == THEATER_SNOW && !cell.Is_Tile_Water() && MapClass::Is_Tile_Water_Ice(cell.ITType);
}


void Add_Fallen_Piece(FallenPiece piece)
{
	piece.SplashCentre = piece.Deck;
	piece.SplashDelay = piece.Delay;
	if (piece.Water) {
		for (FallenPiece & group : _FallenPieces) {
			if (!group.Water || group.Started != piece.Started || group.Low != piece.Low || group.Ice != piece.Ice ||
				group.Ground != piece.Ground) {
				continue;
			}
			int const dx = piece.Deck.X - group.SplashCentre.X;
			int const dy = piece.Deck.Y - group.SplashCentre.Y;
			if (!BridgeImpact::Share_Splash(group.SplashCount, std::abs(dx) + std::abs(dy), CELL_LEPTON, std::abs(group.Delay - piece.Delay))) {
				continue;
			}
			++group.SplashCount;
			group.SplashCentre.X += dx / group.SplashCount;
			group.SplashCentre.Y += dy / group.SplashCount;
			group.SplashDelay = std::min(group.SplashDelay, piece.Delay);
			piece.SplashCount = 0;
			break;
		}
	}
	_FallenPieces.push_back(piece);
}


void Draw_Fallen_Pieces(float now, float alpha, float dev)
{
	constexpr float DROP = static_cast<float>(NarrowHigh::FALL_FRAMES);
	constexpr float DUST_STONE = 60.0f, DUST_STEEL = 26.0f;		// Game frames the dust hangs.
	constexpr float GRAVITY = 1.0f;								// Leptons a frame, squared, as in Sparks.
	constexpr float CROWN = 16.0f;								// Game frames the splash of a piece stands.

	for (auto it = _FallenPieces.begin(); it != _FallenPieces.end();) {
		it = (Frame < it->Started || Frame - it->Started > 110) ? _FallenPieces.erase(it) : std::next(it);
	}
	for (FallenPiece const & piece : _FallenPieces) {
		float const age = static_cast<float>(Frame - piece.Started) + alpha - piece.Delay;
		if (age < 0.0f || !Visible(piece.Deck)) {
			continue;
		}
		Coord ground = piece.Deck;
		ground.Z = piece.Ground;
		float landed = piece.Low ? age : age - DROP;
		float const seen = std::min(1.0f, dev);

		// Steel: sparks where the members shear off the pier, and again as the frame hits the ground.
		if (piece.Steel) {
			if (piece.End) {
				Sparks(piece.Deck, piece.Ground, piece.Seed, 10, 9.0f, 9.0f, 14.0f, age, 1.0f, 0.72f, 0.34f, 0.85f * seen, now);
			}
			if (!piece.Water) {
				Sparks(ground, piece.Ground, piece.Seed ^ 0x5Au, 9, 12.0f, 10.0f, 12.0f, landed, 1.0f, 0.66f, 0.28f, 0.80f * seen, now);
			}
		}

		// Water: a crown where and when the piece goes under, and one wave and one spray of drops for the pieces beside each other.
		if (piece.Water) {
			if (!piece.Ice && landed >= 0.0f && landed < CROWN) {
				ShaderFX::Water_Splash(piece.Seed, piece.Splash, piece.Crown, landed / CROWN, now);
			}
			landed += piece.Delay - piece.SplashDelay;
			ground.X = piece.SplashCentre.X;
			ground.Y = piece.SplashCentre.Y;
			if (!piece.Ice && piece.SplashCount && landed >= 0.0f && landed < 8.0f) {
				float const heavy = 1.0f + 0.25f * static_cast<float>(std::min(piece.SplashCount, 5) - 1);
				WaterDisp::Impact(WaterDisp::Key(WaterDisp::FALLEN, piece.Seed), static_cast<float>(ground.X) / CELL_LEPTON_W, static_cast<float>(ground.Y) / CELL_LEPTON_H,
					0.55f * heavy, 7.0f * heavy, 0.6f);
			}
		}

		// Lumps thrown up from the landing: pale concrete, or a few dark pieces of plate. From water, drops of spray.
		if (landed >= 0.0f && piece.SplashCount) {
			int const lumps = piece.Water ? (piece.Low ? 7 : 14) + 3 * (piece.SplashCount - 1) : piece.Steel ? 4 : piece.Low ? 6 : 12;
			for (int k = 0; k < lumps; k++) {
				unsigned const ks = Mix(piece.Seed, 120u + static_cast<unsigned>(k));
				float const ang = TWO_PI * Hash(ks, 1u);
				float const sp = 4.0f + 8.0f * Hash(ks, 2u);
				float const vz = 7.0f + 10.0f * Hash(ks, 3u);
				Coord c = ground;
				c.X += static_cast<int>(std::cos(ang) * (40.0f + sp * landed));
				c.Y += static_cast<int>(std::sin(ang) * (40.0f + sp * landed));
				c.Z += static_cast<int>(vz * landed - GRAVITY * landed * landed);
				if (c.Z < piece.Ground) {
					continue;
				}
				float cx, cy;
				Project(c, cx, cy);
				float const rad = (piece.Steel ? 0.9f : 1.3f) + 1.2f * Hash(ks, 4u);
				float const shade = 0.75f + 0.35f * Hash(ks, 6u);
				GpuCfxShape s;
				s.List = GPU_CFX_WORLD;
				s.Blend = GPU_CFX_ALPHA;
				s.Kind = GPU_CFX_PUFF;
				s.Seed = Hash(ks, 5u);
				s.Time = now;
				s.R = (piece.Steel ? 0.24f : 0.60f) * shade;
				s.G = (piece.Steel ? 0.19f : 0.58f) * shade;
				s.B = (piece.Steel ? 0.16f : 0.53f) * shade;
				s.A = 0.95f * seen;
				if (piece.Low) {
					s.R = 0.42f * shade;
					s.G = 0.31f * shade;
					s.B = 0.20f * shade;
				}
				if (piece.Water) {
					s.R = 0.74f * shade;
					s.G = 0.82f * shade;
					s.B = 0.88f * shade;
					s.A = 0.70f * seen;
				}
				s.P[0] = rad;
				s.P[2] = 0.15f;
				GpuCfx_Box(s, cx + 0.5f, cy + 0.5f, rad, rad, Depth(c, 14.0f));
			}
		}

		// Dust: a little off the break, then the cloud rolling out of the landing.
		float const life = piece.Steel ? DUST_STEEL : DUST_STONE;
		int const puffs = (piece.Steel || piece.Low) ? 3 : 8;
		for (int k = 0; k < puffs + 1; k++) {
			bool const off = (k == puffs);
			if (piece.Water && !off) {
				continue;
			}
			float const at = off ? age : landed;
			float const u = at / (off ? 22.0f : life);
			if (u < 0.0f || u >= 1.0f) {
				continue;
			}
			unsigned const ks = Mix(piece.Seed, 160u + static_cast<unsigned>(k));
			float const ang = TWO_PI * Hash(ks, 1u);
			float const out = (1.0f - (1.0f - u) * (1.0f - u)) * (piece.Steel ? 90.0f : 170.0f) * (0.35f + 0.65f * Hash(ks, 2u));
			Coord c = off ? piece.Deck : ground;
			c.X += static_cast<int>(std::cos(ang) * out);
			c.Y += static_cast<int>(std::sin(ang) * out);
			c.Z += static_cast<int>(off ? -60.0f * u : 18.0f + 70.0f * u * Hash(ks, 3u));
			float cx, cy;
			Project(c, cx, cy);
			float const rad = (piece.Steel ? 6.0f : 9.0f) + (piece.Steel ? 8.0f : 17.0f) * std::sqrt(u);
			GpuCfxShape s;
			s.List = GPU_CFX_WORLD;
			s.Blend = GPU_CFX_ALPHA;
			s.Kind = GPU_CFX_PUFF;
			s.Seed = Hash(ks, 4u);
			s.Age = u;
			s.Time = now;
			Dust_Colour(piece.Low ? DL::MATERIAL_WOOD : piece.Steel ? DL::MATERIAL_STEEL : DL::MATERIAL_DECK, s.R, s.G, s.B);
			s.A = std::min(1.0f, (piece.Steel ? 0.22f : 0.42f) * (1.0f - u) * std::min(1.0f, u / 0.05f) * seen);
			s.P[0] = rad;
			s.P[2] = 0.7f;
			GpuCfx_Box(s, cx + 0.5f, cy + 0.5f, rad, rad * 0.75f, Depth(c, 18.0f));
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


bool Parse_Bridge_Tile(CellClass const & c, bool & is_train, bool & is_head, bool & is_middle, int & stage, bool & destroyed, DL::BridgeAxis & axis)
{
	using Iso = IsometricTileTypeClass;
	is_train = false;
	is_head = false;
	is_middle = false;
	stage = 0;
	destroyed = false;
	axis = DL::BRIDGE_AXIS_NONE;
	IsometricTileType set = ISOTILE_INVALID;
	if (c.Is_Tile_Bridge() && Iso::BridgeSet != ISOTILE_INVALID) {
		set = Iso::BridgeSet;
		is_train = false;
	} else if (c.Is_Tile_Train_Bridge() && Iso::TrainBridgeSet != ISOTILE_INVALID) {
		set = Iso::TrainBridgeSet;
		is_train = true;
	} else {
		// The ends and piers of the narrow bridges are never hurt, so each is a whole head.
		NarrowHigh::PieceType const piece = NarrowHigh::Piece(c);
		if (piece == NarrowHigh::PIECE_NONE || piece == NarrowHigh::PIECE_ROAD) {
			return false;
		}
		is_head = true;
		axis = (piece <= NarrowHigh::PIECE_PIER_EW) ? DL::BRIDGE_AXIS_EW : DL::BRIDGE_AXIS_NS;
		return true;
	}
	int const rel = static_cast<int>(c.ITType) - static_cast<int>(set) + 1;
	if (rel == Iso::BridgeTopLeft1 || rel == Iso::BridgeTopLeft2 || rel == Iso::BridgeBottomRight1 || rel == Iso::BridgeBottomRight2) {
		is_head = true;
		axis = DL::BRIDGE_AXIS_EW;
		stage = c.IsBridgeDamaged ? 2 : 0;
		return true;
	}
	if (rel == Iso::BridgeTopRight1 || rel == Iso::BridgeTopRight2 || rel == Iso::BridgeBottomLeft1 || rel == Iso::BridgeBottomLeft2) {
		is_head = true;
		axis = DL::BRIDGE_AXIS_NS;
		stage = c.IsBridgeDamaged ? 2 : 0;
		return true;
	}
	if (Iso::BridgeMiddle1 != ISOTILE_INVALID && rel >= Iso::BridgeMiddle1 && rel <= Iso::BridgeMiddle1 + 4) {
		int const m = rel - Iso::BridgeMiddle1;
		is_middle = true;
		axis = DL::BRIDGE_AXIS_EW;
		destroyed = (m >= 4);
		stage = (m == 0) ? 0 : ((m <= 2) ? 1 : ((m == 3) ? 2 : 3));
		return true;
	}
	if (Iso::BridgeMiddle2 != ISOTILE_INVALID && rel >= Iso::BridgeMiddle2 && rel <= Iso::BridgeMiddle2 + 4) {
		int const m = rel - Iso::BridgeMiddle2;
		is_middle = true;
		axis = DL::BRIDGE_AXIS_NS;
		destroyed = (m >= 4);
		stage = (m == 0) ? 0 : ((m <= 2) ? 1 : ((m == 3) ? 2 : 3));
		return true;
	}
	return false;
}


bool Is_Head_Tile(CellClass const & c)
{
	bool is_train = false, is_head = false, is_middle = false, destroyed = false;
	int stage = 0;
	DL::BridgeAxis axis = DL::BRIDGE_AXIS_NONE;
	return Parse_Bridge_Tile(c, is_train, is_head, is_middle, stage, destroyed, axis) && (is_head || is_middle);
}


DL::BridgeStyle Classify_Cell_Bridge(CellClass const & c, int * low_idx = nullptr, int * low_end_idx = nullptr)
{
	if (low_idx != nullptr) {
		*low_idx = 0;
	}
	if (low_end_idx != nullptr) {
		*low_end_idx = 0;
	}
	OverlayType const ov = c.Overlay;
	if (ov != OVERLAY_NONE && OverlayTypes[ov] != nullptr) {
		OverlayTypeClass const * ot = OverlayTypes[ov];
		if (Overlay_Is_Truss(ov)) {
			return DL::BRIDGE_STYLE_RAIL;
		}
		// Its names say it, and are read letter by letter: kept for each type, since every wall and fence in view asks in every picture.
		struct NamedStyle
		{
			std::string Name;
			std::string Graphic;
			DL::BridgeStyle Style = DL::BRIDGE_STYLE_NONE;
			bool IsKnown = false;
		};
		static std::unordered_map<int, NamedStyle> _styles;
		NamedStyle & named = _styles[static_cast<int>(ov)];
		char const * const own_name = (ot->Name() != nullptr) ? ot->Name() : "";
		char const * const own_graphic = (ot->Graphic_Name() != nullptr) ? ot->Graphic_Name() : "";
		if (!named.IsKnown || named.Name != own_name || named.Graphic != own_graphic) {
			named.IsKnown = true;
			named.Name = own_name;
			named.Graphic = own_graphic;
			named.Style = DL::Classify_Bridge_Overlay(
				ot->Name(), ot->Graphic_Name(), static_cast<int>(ov),
				static_cast<int>(OVERLAY_LOWBRIDGE_FIRST), static_cast<int>(OVERLAY_LOWBRIDGE_LAST),
				static_cast<int>(OVERLAY_LOWBRIDGE_FAKE_END1), static_cast<int>(OVERLAY_LOWBRIDGE_FAKE_END4),
				static_cast<int>(OVERLAY_BRIDGE1), static_cast<int>(OVERLAY_BRIDGE2),
				static_cast<int>(OVERLAY_RAIL_BRIDGE1), static_cast<int>(OVERLAY_RAIL_BRIDGE2));
		}
		DL::BridgeStyle style = named.Style;
		if (style == DL::BRIDGE_STYLE_NONE) {
			if (Overlay_Is_Any_Low_Bridge(ov)) {
				style = DL::BRIDGE_STYLE_LOW;
			} else if (Low_Bridge_End_Index(ov) != 0) {
				style = DL::BRIDGE_STYLE_LOW_END;
			}
		}
		if (style == DL::BRIDGE_STYLE_LOW && low_idx != nullptr) {
			if (Overlay_Is_Any_Low_Bridge(ov)) {
				*low_idx = Low_Bridge_Piece_Index(ov);
			} else {
				*low_idx = DL::Parse_Low_Bridge_Index(ot->Name());
			}
		} else if (style == DL::BRIDGE_STYLE_LOW_END && low_end_idx != nullptr) {
			if (Low_Bridge_End_Index(ov) != 0) {
				*low_end_idx = Low_Bridge_End_Index(ov);
			} else {
				*low_end_idx = DL::Parse_Low_Bridge_End_Index(ot->Name());
			}
		}
		if (style != DL::BRIDGE_STYLE_NONE) {
			return style;
		}
	}
	if (c.Is_Tile_Train_Bridge()) {
		return DL::BRIDGE_STYLE_RAIL;
	}
	// The one-lane truss is steel, standing or fallen; its ends and piers are concrete.
	CellClass const * const over = c.IsUnderBridge ? c.Get_Bridge_Deck_CellClass() : nullptr;
	if (over != nullptr && Overlay_Is_Truss(over->Overlay)) {
		return DL::BRIDGE_STYLE_RAIL;
	}
	NarrowHigh::SpanStruct fallen;
	int fallen_index = 0;
	if (c.WasUnderBridge && NarrowHigh::Fallen_At(c, fallen, fallen_index) && fallen.Lanes == 1) {
		return DL::BRIDGE_STYLE_RAIL;
	}
	if (c.Is_Tile_Bridge() || c.Is_Tile_Narrow_Bridge()) {
		return DL::BRIDGE_STYLE_HIGH;
	}
	if (c.WasUnderBridge || c.IsUnderBridge || c.IsBridgeDeck) {
		return DL::BRIDGE_STYLE_HIGH;
	}
	return DL::BRIDGE_STYLE_NONE;
}


bool Is_Bridge_Destroyed_At(Cell const & pos)
{
	if (!Map.In_Radar(pos)) {
		return false;
	}
	CellClass const & c = Map[pos];
	int low_idx = 0;
	DL::BridgeStyle const style = Classify_Cell_Bridge(c, &low_idx);
	if (style == DL::BRIDGE_STYLE_LOW && DL::Is_Low_Bridge_Gap_Index(low_idx)) {
		return true;
	}
	bool is_train = false, is_head = false, is_middle = false, destroyed = false;
	int stage = 0;
	DL::BridgeAxis tile_axis = DL::BRIDGE_AXIS_NONE;
	if (Parse_Bridge_Tile(c, is_train, is_head, is_middle, stage, destroyed, tile_axis) && is_middle && destroyed) {
		return true;
	}
	if (c.WasUnderBridge && !c.IsUnderBridge && !c.IsBridgeDeck) {
		return true;
	}
	return false;
}


DL::BridgeAxis Infer_High_Axis(Cell const & pos)
{
	CellClass const & c = Map[pos];
	if (c.IsUnderBridge || c.IsBridgeDeck) {
		return c.IsBridgeEastWest ? DL::BRIDGE_AXIS_EW : DL::BRIDGE_AXIS_NS;
	}
	bool is_train = false, is_head = false, is_middle = false, destroyed = false;
	int stage = 0;
	DL::BridgeAxis tile_axis = DL::BRIDGE_AXIS_NONE;
	if (Parse_Bridge_Tile(c, is_train, is_head, is_middle, stage, destroyed, tile_axis) && tile_axis != DL::BRIDGE_AXIS_NONE) {
		return tile_axis;
	}
	for (int d = -3; d <= 3; ++d) {
		Cell px(pos.X, pos.Y + d);
		if (Map.In_Radar(px) && (Map[px].IsUnderBridge || Map[px].IsBridgeDeck)) {
			return Map[px].IsBridgeEastWest ? DL::BRIDGE_AXIS_EW : DL::BRIDGE_AXIS_NS;
		}
		Cell py(pos.X + d, pos.Y);
		if (Map.In_Radar(py) && (Map[py].IsUnderBridge || Map[py].IsBridgeDeck)) {
			return Map[py].IsBridgeEastWest ? DL::BRIDGE_AXIS_EW : DL::BRIDGE_AXIS_NS;
		}
	}
	auto run_len = [&](int dx, int dy) {
		int len = 0;
		for (int s = -6; s <= 6; ++s) {
			Cell p(pos.X + dx * s, pos.Y + dy * s);
			if (Map.In_Radar(p) && (Map[p].WasUnderBridge || Map[p].IsUnderBridge)) {
				len++;
			}
		}
		return len;
	};
	return (run_len(1, 0) >= run_len(0, 1)) ? DL::BRIDGE_AXIS_EW : DL::BRIDGE_AXIS_NS;
}


DL::BridgeSegmentKey Resolve_Bridge_Segment(Cell const & pos, DL::BridgeStyle * out_style = nullptr)
{
	if (!Map.In_Radar(pos)) {
		return {};
	}
	CellClass const & c = Map[pos];
	int low_idx = 0, low_end_idx = 0;
	DL::BridgeStyle style = Classify_Cell_Bridge(c, &low_idx, &low_end_idx);
	if (style == DL::BRIDGE_STYLE_NONE) {
		if (out_style != nullptr) {
			*out_style = DL::BRIDGE_STYLE_NONE;
		}
		return {};
	}

	if (style == DL::BRIDGE_STYLE_LOW || style == DL::BRIDGE_STYLE_LOW_END) {
		DL::BridgeAxis axis = DL::Low_Bridge_Axis(low_idx);
		if (axis == DL::BRIDGE_AXIS_NONE) {
			DL::BridgeAxis const candidates[4] = {
				DL::BRIDGE_AXIS_EW, DL::BRIDGE_AXIS_NS, DL::BRIDGE_AXIS_DIAG_NE, DL::BRIDGE_AXIS_DIAG_NW
			};
			int best_score = 0;
			for (DL::BridgeAxis cand : candidates) {
				int dx = 0, dy = 0;
				DL::Bridge_Step(cand, dx, dy);
				int score = 0;
				for (int s = -2; s <= 2; ++s) {
					if (s == 0) continue;
					Cell nb(pos.X + dx * s, pos.Y + dy * s);
					if (!Map.In_Radar(nb)) continue;
					int nlow = 0, nend = 0;
					DL::BridgeStyle nst = Classify_Cell_Bridge(Map[nb], &nlow, &nend);
					if (nst == DL::BRIDGE_STYLE_LOW || nst == DL::BRIDGE_STYLE_LOW_END) {
						score += (DL::Low_Bridge_Axis(nlow) == cand) ? 3 : 1;
					}
				}
				if (score > best_score) {
					best_score = score;
					axis = cand;
				}
			}
			if (axis == DL::BRIDGE_AXIS_NONE) {
				axis = DL::BRIDGE_AXIS_EW;
			}
		}
		int dx = 0, dy = 0;
		DL::Bridge_Step(axis, dx, dy);
		int const pdx = -dy;
		int const pdy = dx;
		auto is_low = [&](int x, int y) {
			Cell q(x, y);
			if (!Map.In_Radar(q)) return false;
			DL::BridgeStyle s = Classify_Cell_Bridge(Map[q]);
			return s == DL::BRIDGE_STYLE_LOW || s == DL::BRIDGE_STYLE_LOW_END;
		};
		int pmin = 0, pmax = 0;
		while (pmin > -3 && is_low(pos.X + pdx * (pmin - 1), pos.Y + pdy * (pmin - 1))) {
			pmin--;
		}
		while (pmax < 3 && is_low(pos.X + pdx * (pmax + 1), pos.Y + pdy * (pmax + 1))) {
			pmax++;
		}
		int const pmid = (pmin + pmax) / 2;
		if (out_style != nullptr) {
			*out_style = style;
		}
		return DL::Make_Bridge_Key(axis, pos.X + pdx * pmid, pos.Y + pdy * pmid);
	}

	// High or train bridge: resolve deck centerline (for deck, across1/2/back, destroyed gap, head or middle pier).
	DL::BridgeAxis const axis = Infer_High_Axis(pos);
	int dx = 0, dy = 0;
	DL::Bridge_Step(axis, dx, dy);
	int const pdx = -dy;
	int const pdy = dx;

	Cell center = pos;
	if (c.IsBridgeDeck) {
		center = c.CellID;
	} else if (c.BridgeDeckCell != nullptr) {
		center = c.BridgeDeckCell->CellID;
	} else {
		// Scan perpendicular & along span for an intact deck centerline cell first.
		bool found_deck = false;
		for (int along = 0; along <= 6 && !found_deck; ++along) {
			for (int sign = (along == 0 ? 1 : -1); sign <= 1 && !found_deck; sign += 2) {
				int const ax_off = along * sign;
				for (int p = -3; p <= 3; ++p) {
					Cell probe(pos.X + dx * ax_off + pdx * p, pos.Y + dy * ax_off + pdy * p);
					if (!Map.In_Radar(probe)) continue;
					CellClass const & pc = Map[probe];
					if (pc.IsBridgeDeck || pc.BridgeDeckCell != nullptr) {
						Cell const deck_c = pc.IsBridgeDeck ? pc.CellID : pc.BridgeDeckCell->CellID;
						if (axis == DL::BRIDGE_AXIS_EW) {
							center = Cell(pos.X, deck_c.Y);
						} else {
							center = Cell(deck_c.X, pos.Y);
						}
						if (style == DL::BRIDGE_STYLE_HIGH && Classify_Cell_Bridge(Map[deck_c]) == DL::BRIDGE_STYLE_RAIL) {
							style = DL::BRIDGE_STYLE_RAIL;
						}
						found_deck = true;
						break;
					}
				}
			}
		}
		if (!found_deck) {
			// Entire local span destroyed: walk perpendicular to max WasUnderBridge and step back 1 cell (back -> deck).
			int pmax = 0;
			while (pmax < 4) {
				Cell next_c(pos.X + pdx * (pmax + 1), pos.Y + pdy * (pmax + 1));
				if (!Map.In_Radar(next_c) || (!Map[next_c].WasUnderBridge && !Map[next_c].IsUnderBridge)) {
					break;
				}
				pmax++;
			}
			int pmin = 0;
			while (pmin > -4) {
				Cell prev_c(pos.X + pdx * (pmin - 1), pos.Y + pdy * (pmin - 1));
				if (!Map.In_Radar(prev_c) || (!Map[prev_c].WasUnderBridge && !Map[prev_c].IsUnderBridge)) {
					break;
				}
				pmin--;
			}
			if (pmax - pmin >= 2) {
				int const deck_p = pmax - 1;
				center = Cell(pos.X + pdx * deck_p, pos.Y + pdy * deck_p);
			}
		}
	}

	if (out_style != nullptr) {
		*out_style = style;
	}
	return DL::Make_Bridge_Key(axis, center.X, center.Y);
}


bool Neighbor_Gap_Destroyed(DL::BridgeSegmentKey const & key)
{
	if (!key.Valid()) {
		return false;
	}
	for (int d = -1; d <= 1; d += 2) {
		int nx = 0, ny = 0;
		if (DL::Cell_From_Bridge_Key(DL::Offset_Bridge_Key(key, d), nx, ny)) {
			if (Is_Bridge_Destroyed_At(Cell(nx, ny))) {
				return true;
			}
		}
	}
	return false;
}


void Reset_Bridge_Span_State(Cell const & seed_cell, DL::BridgeSegmentKey const & key)
{
	if (!key.Valid()) {
		return;
	}
	int const seg = static_cast<int>(key.SegOffset);
	_BridgeAccum.Reset_Span(key, seg - 48, seg + 48);
	int dx = 0, dy = 0;
	DL::Bridge_Step(static_cast<DL::BridgeAxis>(key.Axis), dx, dy);
	int const pdx = -dy;
	int const pdy = dx;
	int cx = 0, cy = 0;
	if (!DL::Cell_From_Bridge_Key(key, cx, cy)) {
		cx = seed_cell.X;
		cy = seed_cell.Y;
	}
	for (int s = -48; s <= 48; ++s) {
		for (int p = -3; p <= 3; ++p) {
			Cell const c(cx + dx * s + pdx * p, cy + dy * s + pdy * p);
			if (!Map.In_Radar(c)) {
				continue;
			}
			int const ck = Cell_Key(c);
			_Cells.erase(ck);
			_HeadStage.erase(ck);
			_HeadBroken.erase(ck);
		}
	}
}


DL::WarheadProfile Build_Warhead_Profile(WarheadTypeClass const * warhead)
{
	DL::WarheadProfile wp;
	if (warhead == nullptr) {
		return wp;
	}
	wp.ConcreteMod = static_cast<float>(warhead->Modifier[::ARMOR_CONCRETE]);
	wp.WoodMod = static_cast<float>(warhead->Modifier[::ARMOR_WOOD]);
	wp.SteelMod = static_cast<float>(warhead->Modifier[::ARMOR_STEEL]);
	wp.IsWallDestroyer = warhead->IsWallDestroyer;
	wp.IsWoodDestroyer = warhead->IsWoodDestroyer;
	wp.IsFire = warhead->IsFire;
	wp.IsSparky = warhead->IsSparky;
	wp.IsEMEffect = warhead->IsEMEffect;
	wp.IsConventional = warhead->IsConventional;
	wp.IsBright = warhead->IsBright;
	wp.IsOrganic = warhead->IsOrganic;
	char const * nm = warhead->Name();
	wp.IsPlasmaOrEnergy = DL::detail::Contains_NoCase(nm, "Plasma")
		|| DL::detail::Contains_NoCase(nm, "Laser")
		|| DL::detail::Contains_NoCase(nm, "Sonic")
		|| DL::detail::Contains_NoCase(nm, "Ion")
		|| DL::detail::Contains_NoCase(nm, "Rail");
	return wp;
}


void Accumulate_Bridge_Impact(Coord const & at, int strength, WarheadTypeClass const * warhead)
{
	if (TacticalMap == nullptr || strength <= 0 || warhead == nullptr || !warhead->IsWallDestroyer || warhead->IsEMEffect) {
		return;
	}
	if (Scen != nullptr && !Scen->Special.IsDestroyBridges) {
		return;
	}
	DL::WarheadProfile const wp = Build_Warhead_Profile(warhead);
	Cell const hit_cell = at.As_Cell();
	if (!Map.In_Radar(hit_cell)) {
		return;
	}
	DL::BridgeStyle style = DL::BRIDGE_STYLE_NONE;
	DL::BridgeSegmentKey const direct_key = Resolve_Bridge_Segment(hit_cell, &style);
	if (direct_key.Valid() && style != DL::BRIDGE_STYLE_NONE) {
		DL::BridgeImpactWeights const w = DL::Warhead_Bridge_Weights(wp, strength, style);
		if (w.StressDelta > 0.0f || w.ScorchDelta > 0.0f) {
			_BridgeAccum.Apply_Hit(direct_key, w.StressDelta, w.ScorchDelta, 1.0f);
		}
		return;
	}
	// Explosion adjacent to a bridge or shore head: bleed attenuated stress & scorch into nearby canonical segments.
	DL::BridgeSegmentKey seen[8];
	int seen_count = 0;
	for (int dy = -1; dy <= 1; ++dy) {
		for (int dx = -1; dx <= 1; ++dx) {
			if (dx == 0 && dy == 0) {
				continue;
			}
			Cell const nb(hit_cell.X + dx, hit_cell.Y + dy);
			DL::BridgeStyle nstyle = DL::BRIDGE_STYLE_NONE;
			DL::BridgeSegmentKey const nkey = Resolve_Bridge_Segment(nb, &nstyle);
			if (!nkey.Valid() || nstyle == DL::BRIDGE_STYLE_NONE) {
				continue;
			}
			bool dup = false;
			for (int k = 0; k < seen_count; ++k) {
				if (seen[k] == nkey) {
					dup = true;
					break;
				}
			}
			if (dup || seen_count >= 8) {
				continue;
			}
			seen[seen_count++] = nkey;
			DL::BridgeImpactWeights const w = DL::Warhead_Bridge_Weights(wp, strength, nstyle);
			if (w.StressDelta <= 0.0f && w.ScorchDelta <= 0.0f) {
				continue;
			}
			float const dist_scale = (dx != 0 && dy != 0) ? 0.42f : 0.58f;
			_BridgeAccum.Apply_Hit(nkey, w.StressDelta, w.ScorchDelta, dist_scale);
		}
	}
}


// Heavily stressed bridge segments periodically shed falling spall/splinters/sparks below deck, rippling water beneath.
void Draw_Bridge_Trickle(double game_seconds, float dev)
{
	if (dev <= 0.0f || TacticalMap == nullptr || !GpuCfx_Can_Record(8)) {
		return;
	}
	int processed = 0;
	int const hw = _BridgeAccum.Active_High_Water();
	for (int i = 0; i < hw && processed < 96; ++i) {
		DL::BridgeAccumTable::SlotEntry const & ent = _BridgeAccum.Entry_At(i);
		if (!ent.Used || ent.State.Stress <= DL::Look::BRIDGE_TRICKLE_MIN_STRESS) {
			continue;
		}
		int cx = 0, cy = 0;
		if (!DL::Cell_From_Bridge_Key(ent.Key, cx, cy)) {
			continue;
		}
		Cell const cell(cx, cy);
		if (!Map.In_Radar(cell) || Is_Bridge_Destroyed_At(cell)) {
			continue;
		}
		CellClass const & c = Map[cell];
		DL::BridgeStyle const style = Classify_Cell_Bridge(c);
		bool const suspended = (style == DL::BRIDGE_STYLE_LOW && c.Overlay != OVERLAY_NONE)
			|| ((style == DL::BRIDGE_STYLE_HIGH || style == DL::BRIDGE_STYLE_RAIL) && c.IsBridgeDeck);
		if (!suspended) {
			continue;
		}
		bool const elevated = (style == DL::BRIDGE_STYLE_HIGH || style == DL::BRIDGE_STYLE_RAIL);
		Coord const deck_at = Deck_Centre(c, elevated);
		if (!Visible(deck_at)) {
			continue;
		}
		processed++;
		int const ground = Map.Get_Height_GL(deck_at);
		bool const over_water = c.Land_Type() == LAND_WATER || c.Is_Tile_Water() || c.Is_Tile_With_Water();
		float const excess = DL::Clamp01((ent.State.Stress - DL::Look::BRIDGE_TRICKLE_MIN_STRESS) / (DL::Look::BRIDGE_STRESS_MAX - DL::Look::BRIDGE_TRICKLE_MIN_STRESS));
		int const streams = (ent.State.Stress > 0.82f) ? 2 : 1;
		unsigned const base_id = static_cast<unsigned>(cx) * 73856093u ^ static_cast<unsigned>(cy) * 19349663u ^ static_cast<unsigned>(ent.Key.Axis);
		float const now_f = static_cast<float>(std::fmod(game_seconds, 10000.0));
		if (now_f < 0.0f) {
			continue;
		}
		for (int k = 0; k < streams && GpuCfx_Can_Record(4); ++k) {
			double const period = 2.0 + 1.3 * static_cast<double>(Hash(base_id, static_cast<unsigned>(10 + k)));
			double const t_shifted = game_seconds + period * static_cast<double>(Hash(base_id, static_cast<unsigned>(20 + k)));
			if (t_shifted < 0.0) {
				continue;
			}
			int const slot = static_cast<int>(std::floor(t_shifted / period));
			double const t_rel = t_shifted - static_cast<double>(slot) * period;
			unsigned const ev_seed = Mix(base_id, static_cast<unsigned>(slot) * 31u + static_cast<unsigned>(k));
			int const z0 = elevated ? std::max(ground + 48, deck_at.Z - 48) : (ground + 34);
			double const drop_z = static_cast<double>(std::max(16, z0 - ground));
			double const grav = 540.0;
			double const fall_t = std::sqrt(2.0 * drop_z / grav);
			double const splash_t = 0.72;
			if (t_rel > fall_t + splash_t) {
				continue;
			}
			float const ang = TWO_PI * Hash(ev_seed, 1u);
			float const off_r = 24.0f + 72.0f * Hash(ev_seed, 2u);
			float const drift_x = std::cos(ang) * off_r;
			float const drift_y = std::sin(ang) * off_r;
			if (t_rel < fall_t) {
				double const u = t_rel / std::max(0.05, fall_t);
				Coord p = deck_at;
				p.X += static_cast<int>(drift_x + (Hash(ev_seed, 3u) - 0.5f) * 28.0f * static_cast<float>(u));
				p.Y += static_cast<int>(drift_y + (Hash(ev_seed, 4u) - 0.5f) * 28.0f * static_cast<float>(u));
				p.Z = z0 - static_cast<int>(0.5 * grav * t_rel * t_rel);
				float px = 0.0f, py = 0.0f;
				Project(p, px, py);
				float r = 0.56f, g = 0.53f, b = 0.49f;
				if (style == DL::BRIDGE_STYLE_LOW) {
					float const ch = DL::Clamp01(ent.State.Scorch);
					r = 0.48f * (1.0f - 0.65f * ch);
					g = 0.36f * (1.0f - 0.65f * ch);
					b = 0.24f * (1.0f - 0.65f * ch);
				} else if (style == DL::BRIDGE_STYLE_RAIL) {
					r = 0.42f;
					g = 0.27f;
					b = 0.19f;
				}
				float const rad = 1.2f + 0.7f * Hash(ev_seed, 5u);
				float const fade_in = static_cast<float>(std::min(1.0, u / 0.12));
				float const alpha_k = (0.28f + 0.28f * excess) * fade_in * std::min(1.0f, dev);
				GpuCfxShape sp;
				sp.List = GPU_CFX_WORLD;
				sp.Blend = GPU_CFX_ALPHA;
				sp.Kind = GPU_CFX_PUFF;
				sp.Seed = Hash(ev_seed, 6u);
				sp.Age = static_cast<float>(u);
				sp.Time = now_f;
				sp.R = r;
				sp.G = g;
				sp.B = b;
				sp.A = std::min(0.65f, alpha_k);
				sp.P[0] = rad;
				sp.P[2] = 0.25f;
				GpuCfx_Box(sp, px + 0.5f, py + 0.5f, rad, rad, Depth(p, 0.0f));
				if (style == DL::BRIDGE_STYLE_RAIL && ent.State.Stress > 0.72f && Hash(ev_seed, 7u) > 0.45f) {
					Coord prev = p;
					prev.Z = std::min(z0, p.Z + 18);
					float ptx = 0.0f, pty = 0.0f;
					Project(prev, ptx, pty);
					GpuCfxShape tr;
					tr.List = GPU_CFX_LIGHT;
					tr.Blend = GPU_CFX_SCREEN;
					tr.Kind = GPU_CFX_TRACER;
					tr.Time = now_f;
					tr.R = 1.0f;
					tr.G = 0.52f;
					tr.B = 0.16f;
					tr.A = std::min(0.65f, 0.45f * excess * std::min(1.0f, dev));
					tr.P[1] = 0.5f;
					GpuCfx_Line(tr, ptx, pty, px, py, 1.5f, 0.7f, Depth(p, 2.0f), Depth(prev, 2.0f));
				}
			} else if (over_water) {
				float const su = static_cast<float>((t_rel - fall_t) / splash_t);
				Coord water_at = deck_at;
				water_at.X += static_cast<int>(drift_x + (Hash(ev_seed, 3u) - 0.5f) * 28.0f);
				water_at.Y += static_cast<int>(drift_y + (Hash(ev_seed, 4u) - 0.5f) * 28.0f);
				water_at.Z = ground;
				float wx = 0.0f, wy = 0.0f;
				Project(water_at, wx, wy);
				float const rx = 6.5f + 3.0f * Hash(ev_seed, 8u);
				GpuCfxShape rip;
				rip.List = GPU_CFX_GROUND;
				rip.Blend = GPU_CFX_ALPHA;
				rip.Kind = GPU_CFX_SPLASH;
				rip.Seed = Hash(ev_seed, 9u);
				rip.Age = DL::Clamp01(su);
				rip.Time = now_f;
				float const light = ShaderFX::Water_Light();
				rip.R = 0.74f * light;
				rip.G = 0.84f * light;
				rip.B = 0.90f * light;
				rip.A = std::min(0.45f, (0.24f + 0.18f * excess) * std::min(1.0f, dev));
				rip.P[1] = light;
				rip.P[2] = 1.0f;
				rip.P[3] = 0.08f;
				GpuCfx_Box(rip, wx + 0.5f, wy + 0.5f, rx, rx * 0.52f, Ground_Depth(water_at, 2.0f));
			}
		}
	}
}


// Bridge heads & middle piers are ground tiles in the terrain pass: damaged or scorched ones get a decal on the ground list.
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
		bool is_train = false, is_head = false, is_middle = false, destroyed = false;
		int stage = 0;
		DL::BridgeAxis tile_axis = DL::BRIDGE_AXIS_NONE;
		if (!Parse_Bridge_Tile(c, is_train, is_head, is_middle, stage, destroyed, tile_axis)) {
			continue;
		}
		if (!is_head && !is_middle) {
			continue;
		}
		DL::BridgeStyle style = is_train ? DL::BRIDGE_STYLE_RAIL : DL::BRIDGE_STYLE_HIGH;
		DL::BridgeSegmentKey const seg_key = Resolve_Bridge_Segment(c.CellID, &style);
		bool const borders_gap = Neighbor_Gap_Destroyed(seg_key);
		DL::BridgeSegmentState const * existing = _BridgeAccum.Find(seg_key);
		if (existing != nullptr && ((existing->LastStage > 0 && stage == 0) || (existing->WasDestroyed && !destroyed))) {
			Reset_Bridge_Span_State(c.CellID, seg_key);
			existing = nullptr;
		}
		Coord at = c.Cell_Coord();
		at.Z = Map.Get_Height_GL(at);
		int & last = _HeadStage.emplace(key, -1).first->second;
		bool const rose = DL::Stage_Rose(last, stage);
		if (rose && Visible(at)) {
			Add_Change(at, is_train ? DL::MATERIAL_STEEL : DL::MATERIAL_DECK);
		}
		// Embers and smoke last a short while after the head/pier broke, then fade; one already broken at load stays quiet.
		int & broken = _HeadBroken.emplace(key, -100000).first->second;
		if (rose) {
			broken = Frame;
		}
		float const ember = (stage == 0) ? 0.0f : DL::Ember_Level((static_cast<float>(Frame - broken) + Alpha()) / static_cast<float>(TICKS_PER_SECOND));
		float stress = (existing != nullptr) ? existing->Stress : 0.0f;
		float scorch = (existing != nullptr) ? existing->Scorch : 0.0f;
		if (stage > 0) {
			scorch = std::max(scorch, 0.55f);
		}
		DL::Gap_Edge_Boost(stress, scorch, borders_gap);
		float const stage_str = DL::Stage_Strength(stage, is_middle ? 3 : 2);
		float const cv = std::min(1.4f, std::max(stage_str, stress) * DL::Look::SCALE_BRIDGE);
		if (stage > 0 || destroyed || borders_gap) {
			DL::BridgeSegmentState & st = _BridgeAccum.Get_Or_Create(seg_key);
			st.LastStage = std::max(st.LastStage, stage);
			st.WasDestroyed = st.WasDestroyed || destroyed;
			st.BorderedGap = st.BorderedGap || borders_gap;
		}
		if ((cv <= 0.005f && scorch <= 0.005f) || !Visible(at)) {
			continue;
		}
		if (stage > 0 && ember > 0.0f) {
			Add_Smoulder(at, ember);
		}
		// Narrow piers never take damage. Under a replacement model
		// the tile is soil, so neither can carry a deck's rebar.
		if (NarrowHigh::Piece(c) != NarrowHigh::PIECE_NONE || Bridge3D::Covers(c)) {
			continue;
		}
		float x, y;
		Project(at, x, y);
		GpuCfxShape s;
		s.List = GPU_CFX_GROUND;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_DECAY;
		s.Seed = Hash(static_cast<unsigned>(key), 11u);
		s.Time = now;
		s.A = std::min(1.0f, dev);
		s.P[0] = std::max(cv, scorch > 0.01f ? 0.08f : 0.0f);
		s.P[1] = DL::Clamp01(scorch);
		s.P[2] = (stage > 0) ? (0.7f * ember) : 0.0f;
		s.P[3] = is_train ? 1.0f : 0.0f;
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


// The wrecks under narrow elevated bridges being rebuilt: each leaves as its new deck piece appears.
struct LeavingWreck {
	float Start;
	int NoteFrame;
	bool Dusted;
};
std::unordered_map<int, LeavingWreck> _LeavingWrecks;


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
		if (Overlay_Is_High_Deck(Map[Cell(p.Key & 0xFFFF, p.Key >> 16)].Overlay)) {
			_LeavingWrecks[p.Key] = { b.Start, Frame, false };
		}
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


void Prune_Wrecks(void)
{
	float const now = Clock();
	for (auto it = _LeavingWrecks.begin(); it != _LeavingWrecks.end();) {
		LeavingWreck & wreck = it->second;
		float const age = now - wreck.Start;
		CellClass const & cell = Map[Cell(it->first & 0xFFFF, it->first >> 16)];
		if (Frame < wreck.NoteFrame || age > BridgeBuild::Look::WRECK_CLEAR_S || age < -(BridgeBuild::Look::MAX_DELAY_S + 1.0f) || !cell.IsBridgeDeck) {
			it = _LeavingWrecks.erase(it);
			continue;
		}
		if (age >= 0.0f && !wreck.Dusted) {
			wreck.Dusted = true;
			if (!NarrowHigh::Sinks_At(cell)) {
				Add_Change(Deck_Centre(cell, false), Overlay_Is_Truss(cell.Overlay) ? DL::MATERIAL_STEEL : DL::MATERIAL_DECK);
			}
		}
		++it;
	}
}


void Clear_All(void)
{
	_LeavingWrecks.clear();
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
	for (Ricochet & r : _Ricochets) {
		r.Used = false;
	}
	for (BridgeHit & h : _BridgeHits) {
		h.Used = false;
	}
	_Cells.clear();
	for (StageChange & c : _Changes) {
		c.Used = false;
	}
	_Smoulders.clear();
	_FallenPieces.clear();
	_HeadCells.clear();
	_HeadStage.clear();
	_HeadBroken.clear();
	_HeadsBuilt = false;
	_BridgeAccum.Clear();
	_LastExplosionFrame = -1;
	_LastExplosionCoord = Coord(-1, -1, -1);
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
	int low_idx = 0;
	int low_end_idx = 0;
	DL::BridgeStyle const bstyle = Classify_Cell_Bridge(cell, &low_idx, &low_end_idx);
	bool is_bridge = false;
	bool destroyed_gap = false;
	if (cell.IsBridgeDeck && (bstyle == DL::BRIDGE_STYLE_HIGH || bstyle == DL::BRIDGE_STYLE_RAIL)) {
		kind = DL::KIND_BRIDGE_HIGH;
		look = DL::High_Bridge_Look(cell.OverlayData);
		last = DL::HIGH_LAST_STAGE;
		deck = true;
		is_bridge = true;
		strength = DL::Bridge_Strength(look, last);
	} else if (bstyle == DL::BRIDGE_STYLE_LOW || Overlay_Is_Any_Low_Bridge(ov)) {
		kind = DL::KIND_BRIDGE_LOW;
		int const piece_idx = Overlay_Is_Any_Low_Bridge(ov) ? Low_Bridge_Piece_Index(ov) : low_idx;
		look = DL::Low_Bridge_Look(piece_idx);
		last = DL::LOW_LAST_STAGE;
		is_bridge = true;
		destroyed_gap = DL::Is_Low_Bridge_Gap_Index(piece_idx);
		strength = DL::Bridge_Strength(look, last);
	} else if (bstyle == DL::BRIDGE_STYLE_LOW_END) {
		kind = DL::KIND_BRIDGE_HEAD;
		look = { 0, false, false };
		last = DL::LOW_LAST_STAGE;
		is_bridge = true;
		strength = 0.0f;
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
	int const material = is_bridge ? DL::Bridge_Material(bstyle, armor) : DL::Material_Of(armor, kind, false);
	float stress = 0.0f;
	float scorch = 0.0f;
	DL::BridgeSegmentKey seg_key;
	if (is_bridge) {
		seg_key = Resolve_Bridge_Segment(cell.CellID);
		bool const borders_gap = Neighbor_Gap_Destroyed(seg_key);
		DL::BridgeSegmentState const * existing = _BridgeAccum.Find(seg_key);
		if (existing != nullptr && !destroyed_gap
			&& ((existing->LastStage > 0 && look.Stage == 0)
				|| existing->WasDestroyed
				|| (existing->BorderedGap && !borders_gap && look.Stage == 0))) {
			Reset_Bridge_Span_State(cell.CellID, seg_key);
			existing = nullptr;
		}
		if (existing != nullptr) {
			stress = existing->Stress;
			scorch = existing->Scorch;
		}
		if (look.Stage > 0 || destroyed_gap || borders_gap) {
			DL::BridgeSegmentState & bs = _BridgeAccum.Get_Or_Create(seg_key);
			bs.LastStage = look.Stage;
			bs.WasDestroyed = bs.WasDestroyed || destroyed_gap;
			bs.BorderedGap = bs.BorderedGap || borders_gap;
		}
		DL::Gap_Edge_Boost(stress, scorch, borders_gap || look.Broken);
	}

	int const key = Cell_Key(cell.CellID);
	CellState & st = _Cells[key];
	bool const rose = DL::Stage_Rose(st.Stage, look.Stage);
	if (rose) {
		Add_Change(centre, material);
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
	float const combined_strength = is_bridge ? std::max(strength, stress) : strength;
	float self_cv_raw = combined_strength * DL::Kind_Scale(kind);
	if (is_bridge && scorch > 0.01f) {
		self_cv_raw = std::max(self_cv_raw, 0.05f);
	}
	float const self_cv = std::min(1.4f, self_cv_raw) * dev;

	// Along-span neighbor damage/scorch for smooth C0-continuous interpolation across bridge cell seams.
	bool has_span = false;
	float span_prev_cv = self_cv;
	float span_next_cv = self_cv;
	float span_prev_scorch = scorch;
	float span_next_scorch = scorch;
	if (is_bridge && seg_key.Valid()) {
		auto sample_neighbor = [&](int delta, float & out_cv, float & out_scorch) {
			DL::BridgeSegmentKey const nk = DL::Offset_Bridge_Key(seg_key, delta);
			int nx = 0, ny = 0;
			if (!DL::Cell_From_Bridge_Key(nk, nx, ny) || !Map.In_Radar(Cell(nx, ny))) {
				out_cv = 0.0f;
				out_scorch = 0.0f;
				return;
			}
			CellClass const & nc = Map[Cell(nx, ny)];
			int nlow_idx = 0, nlow_end = 0;
			DL::BridgeStyle const nstyle = Classify_Cell_Bridge(nc, &nlow_idx, &nlow_end);
			if (nstyle == DL::BRIDGE_STYLE_NONE) {
				// Off the bridge onto a shore head/ramp: feather damage cleanly to 0.
				out_cv = 0.0f;
				out_scorch = 0.0f;
				return;
			}
			bool n_gap = false;
			DL::BridgeLook nlook = { 0, false, false };
			float nstr = 0.0f;
			if (nc.IsBridgeDeck && (nstyle == DL::BRIDGE_STYLE_HIGH || nstyle == DL::BRIDGE_STYLE_RAIL)) {
				nlook = DL::High_Bridge_Look(nc.OverlayData);
				nstr = DL::Bridge_Strength(nlook, DL::HIGH_LAST_STAGE);
			} else if (nstyle == DL::BRIDGE_STYLE_LOW || Overlay_Is_Any_Low_Bridge(nc.Overlay)) {
				int const pidx = Overlay_Is_Any_Low_Bridge(nc.Overlay) ? Low_Bridge_Piece_Index(nc.Overlay) : nlow_idx;
				nlook = DL::Low_Bridge_Look(pidx);
				n_gap = DL::Is_Low_Bridge_Gap_Index(pidx);
				nstr = DL::Bridge_Strength(nlook, DL::LOW_LAST_STAGE);
			} else if (nstyle == DL::BRIDGE_STYLE_HIGH || nstyle == DL::BRIDGE_STYLE_RAIL) {
				// Destroyed high-bridge gap cell (no deck): hold self edge strength up to the break.
				n_gap = true;
			}
			if (n_gap) {
				out_cv = self_cv;
				out_scorch = scorch;
				return;
			}
			DL::BridgeSegmentState const * ns = _BridgeAccum.Find(nk);
			float n_stress = (ns != nullptr) ? ns->Stress : 0.0f;
			float n_scorch = (ns != nullptr) ? ns->Scorch : 0.0f;
			bool const n_borders = Neighbor_Gap_Destroyed(nk);
			DL::Gap_Edge_Boost(n_stress, n_scorch, n_borders || nlook.Broken);
			float const n_comb = std::max(nstr, n_stress);
			float n_cv_raw = n_comb * DL::Kind_Scale(kind);
			if (n_scorch > 0.01f) {
				n_cv_raw = std::max(n_cv_raw, 0.05f);
			}
			out_cv = std::min(1.4f, n_cv_raw) * dev;
			out_scorch = std::clamp(n_scorch, 0.0f, 1.0f);
		};
		sample_neighbor(-1, span_prev_cv, span_prev_scorch);
		sample_neighbor(+1, span_next_cv, span_next_scorch);
		has_span = true;
	}
	bool const any_span_dmg = has_span && (span_prev_cv > 0.0f || span_next_cv > 0.0f || span_prev_scorch > 0.0f || span_next_scorch > 0.0f);
	if (combined_strength <= 0.0f && scorch <= 0.0f && hit_fade <= 0.0f && !building && !any_span_dmg) {
		return false;
	}

	Coord origin;
	origin.X = 0;
	origin.Y = 0;
	origin.Z = centre.Z;
	float ax, ay;
	Project(origin, ax, ay);
	float params[8] = {};
	float cv_raw = combined_strength * DL::Kind_Scale(kind);
	if (is_bridge && scorch > 0.01f) {
		cv_raw = std::max(cv_raw, 0.05f);
	}
	params[0] = std::min(1.4f, cv_raw) * dev;
	uint32_t const seed_key = is_bridge ? static_cast<uint32_t>(bstyle) : static_cast<uint32_t>(kind);
	params[1] = DL::Mode_Word(material, DL::Hash01(seed_key, 77u));
	params[2] = ax;
	params[3] = ay;
	// A broken end's cue carries its fading as the fraction over 2 (or 3..5 with blast scorch); fs_gpusprite.sc decodes both.
	params[4] = is_bridge
		? DL::Pack_Bridge_Cue(look.Sag, look.Broken && ember > 0.0f, ember, scorch)
		: (look.Sag ? DL::Look::CUE_SAG : ((look.Broken && ember > 0.0f) ? DL::Look::CUE_BROKEN + 0.49f * (1.0f - ember) : DL::Look::CUE_NONE));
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
	float span[4] = {};
	if (has_span) {
		int scx = cell.CellID.X, scy = cell.CellID.Y;
		DL::Cell_From_Bridge_Key(seg_key, scx, scy);
		Coord seg_centre(scx * CELL_LEPTON + CELL_LEPTON / 2, scy * CELL_LEPTON + CELL_LEPTON / 2, centre.Z);
		float cx_px = 0.0f, cy_px = 0.0f;
		Project(seg_centre, cx_px, cy_px);
		float const qx = cx_px - ax;
		float const qy = cy_px - ay;
		float akx = 0.0f, aky = 0.0f;
		switch (static_cast<DL::BridgeAxis>(seg_key.Axis)) {
			case DL::BRIDGE_AXIS_EW: akx = 1.0f / 48.0f; aky = 1.0f / 24.0f; break;
			case DL::BRIDGE_AXIS_NS: akx = -1.0f / 48.0f; aky = 1.0f / 24.0f; break;
			case DL::BRIDGE_AXIS_DIAG_NE: akx = 1.0f / 48.0f; aky = 0.0f; break;
			case DL::BRIDGE_AXIS_DIAG_NW: akx = 0.0f; aky = 1.0f / 24.0f; break;
			default: break;
		}
		auto pack_pair = [](float a, float b, float max_v) {
			int const qa = std::clamp(static_cast<int>(std::lround(std::clamp(a / max_v, 0.0f, 1.0f) * 1023.0f)), 0, 1023);
			int const qb = std::clamp(static_cast<int>(std::lround(std::clamp(b / max_v, 0.0f, 1.0f) * 1023.0f)), 0, 1023);
			return static_cast<float>(qa + 1024 * qb);
		};
		span[0] = qx * akx + qy * aky;
		span[1] = -static_cast<float>(seg_key.Axis);	// Negative so p11.y > 0.5 (ground apron test) never triggers.
		span[2] = pack_pair(span_prev_cv, span_next_cv, 1.4f);
		span[3] = pack_pair(span_prev_scorch, span_next_scorch, 1.0f);
	}
	SpriteFx_Ensure_Frame();
	GpuSprite_Set_Damage(params, building ? 0.0f : -1.0f, 0.0f, has_span ? span : nullptr);
	return true;
}


bool DamageFX::Begin_Cell_Shadow(CellClass const & cell)
{
	OverlayType const ov = cell.Overlay;
	if (ov == OVERLAY_NONE || TacticalMap == nullptr || !Options.DamageDetail || !GpuSprite_Skip_Cpu || !GpuCfx_Recording() || !Build_Waiting(cell)) {
		return false;
	}
	bool const deck = cell.IsBridgeDeck && Overlay_Is_High_Deck(ov);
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
	DL::BridgeSegmentKey const bkey = Resolve_Bridge_Segment(cell);
	if (bkey.Valid()) {
		Reset_Bridge_Span_State(cell, bkey);
	}
	int const key = Cell_Key(cell);
	OverlayType const now = Map[cell].Overlay;
	bool comes_in = (before == OVERLAY_NONE);		// A high or train bridge deck that was missing.
	if (Overlay_Is_Any_Low_Bridge(now)) {
		comes_in = Overlay_Is_Any_Low_Bridge(before)
			&& BridgeBuild::Low_Piece_Comes_In(Low_Bridge_Piece_Index(before));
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


bool DamageFX::Bridge_Waiting(CellClass const & cell)
{
	return(GpuSprite_Skip_Cpu && GpuCfx_Recording() && Build_Waiting(cell));
}


float DamageFX::Wreck_Clearing(Cell const & cell)
{
	if (_LeavingWrecks.empty() || !GpuSprite_Skip_Cpu || !GpuCfx_Recording()) {
		return -1.0f;
	}
	auto const it = _LeavingWrecks.find(Cell_Key(cell));
	if (it == _LeavingWrecks.end()) {
		return -1.0f;
	}
	float const part = (Clock() - it->second.Start) / BridgeBuild::Look::WRECK_CLEAR_S;
	return part < 1.0f ? std::max(0.0f, part) : -1.0f;
}


void DamageFX::Span_Piece_Fell(Cell const & cell, int lanes, float delay, bool end)
{
	if (TacticalMap == nullptr || !Options.DamageDetail || _FallenPieces.size() >= 128) {
		return;
	}
	Coord deck = Deck_Centre(Map[cell], false);
	int const ground = deck.Z;
	deck.Z += BRIDGE_LEPTON_HEIGHT;
	unsigned const seed = static_cast<unsigned>(cell.X) * 73856093u ^ static_cast<unsigned>(cell.Y) * 19349663u ^ static_cast<unsigned>(Frame) * 83492791u;
	Coord splash = deck;
	splash.Z = ground;
	if (lanes == 2) {
		// The deck row is the nearer one of the two.
		(Map[cell].IsBridgeEastWest ? splash.Y : splash.X) -= CELL_LEPTON / 2;
	}
	float const crown = (lanes == 1 ? 0.85f : lanes == 2 ? 1.15f : 1.45f) * (0.9f + 0.2f * Hash(seed, 7u));
	bool const water = NarrowHigh::Sinks_At(Map[cell]);
	Add_Fallen_Piece({ deck, ground, Frame, delay, seed, lanes == 1, end, water, water && Breaks_Ice(Map[cell]), crown, splash });
}


void DamageFX::Low_Piece_Fell(Cell const & cell)
{
	if (TacticalMap == nullptr || !Options.DamageDetail || _FallenPieces.size() >= 128) {
		return;
	}
	Coord const at = Deck_Centre(Map[cell], false);
	unsigned const seed = static_cast<unsigned>(cell.X) * 73856093u ^ static_cast<unsigned>(cell.Y) * 19349663u ^ static_cast<unsigned>(Frame) * 83492791u;
	bool const water = NarrowHigh::Sinks_At(Map[cell]);
	Add_Fallen_Piece({ at, at.Z, Frame, 0.0f, seed, false, false, water, water && Breaks_Ice(Map[cell]), 0.7f * (0.9f + 0.2f * Hash(seed, 7u)), at, true });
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
	if (Frame != _LastExplosionFrame || at != _LastExplosionCoord) {
		Accumulate_Bridge_Impact(at, strength, warhead);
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


int DamageFX::Structure_Material(BuildingTypeClass const & type)
{
	float scale;
	return Type_Material(&type, scale);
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


void DamageFX::Object_Crushed(ShaderFX::HitInfo const & hit)
{
	if (!hit.Valid || TacticalMap == nullptr || hit.Rtti != static_cast<int>(RTTI_INFANTRY) || hit.Cyborg) {
		return;
	}
	Add_Blood(hit, true);
}


void DamageFX::Corpse_Landed(Coord const & at, unsigned id, float vx, float vy)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording() || !Map.In_Radar(at.As_Cell())) {
		return;
	}
	int const ground = Map.Get_Height_GL(at);
	if (at.Z - ground > 100 || Map[at.As_Cell()].Land_Type() == LAND_WATER || GpuTerrain_Water_Share_At(at.X, at.Y) > 0.5f || !Visible(at)) {
		return;
	}
	BloodPool & p = _Pools[_PoolHead];
	_PoolHead = (_PoolHead + 1) % LD::POOLS;
	p.At = Coord(at.X, at.Y, ground);
	p.Frame = Frame;
	p.Seed = Mix(id ^ 0x5A17u, static_cast<unsigned>(Frame));
	float sx = vx - vy;
	float sy = (vx + vy) * 0.5f;
	float const len = std::sqrt(sx * sx + sy * sy);
	if (len < 0.1f) {
		float const ang = TWO_PI * Hash(p.Seed, 5u);
		sx = std::cos(ang);
		sy = std::sin(ang) * 0.5f;
	} else {
		sx /= len;
		sy /= len;
	}
	p.AwayX = sx;
	p.AwayY = sy;
	p.Crushed = false;
	p.Used = true;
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


void DamageFX::Explosion_Hit(Coord const & at, int strength, WarheadTypeClass const * warhead)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording() || strength <= 0 || !Options.DamageDetail) {
		return;
	}
	if (warhead != nullptr && warhead->IsEMEffect) {
		return;
	}
	_LastExplosionFrame = Frame;
	_LastExplosionCoord = at;
	Accumulate_Bridge_Impact(at, strength, warhead);
}


bool DamageFX::Replaces_Hit_Anim(AnimClass const & anim)
{
	// With "Tracers and impacts" at 0 no shader hit is drawn, so the sprite stays.
	if (TacticalMap == nullptr || !GpuCfx_Recording() || Dev_Look(DEVLOOK_COMBAT) <= 0.0f || !Is_Bullet_Hit_Anim(anim)) {
		return false;
	}
	Coord const at = anim.Get_Coord();
	if (!Map.In_Radar(at.As_Cell())) {
		return false;
	}
	return true;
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
	Prune_Wrecks();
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
		Draw_Fallen_Pieces(now, alpha, dev);
		Draw_Smoulders(now, dev);
		Draw_Bridge_Trickle(RenderInterp::Game_Seconds(), dev);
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
		Coord at = Weld_Point(w, Frame / LD::WELD_SLOT);
		float level = w.Level;
		float burn = 1.0f;
		if (Vehicle3D::Repair_Weld(w.Id, at, burn)) {
			if (burn <= 0.01f) {
				continue;
			}
			level *= burn;
		}
		if (!Visible(at)) {
			continue;
		}
		float const flick = 0.6f + 0.4f * Hash(w.Id, static_cast<unsigned>(Clock() * 30.0f));
		float const k = LD::WELD_LIGHT * level * flick * dev;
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
