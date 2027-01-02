/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * Cosmetic combat effects (see combatfx.h). Render-only: own pool, own random numbers,
 * advanced once per game frame and smoothed by RenderInterp::Alpha(). Never saved,
 * checksummed or read by the simulation.
 *
 * Tuning constants are grouped at the top of the anonymous namespace below and are
 * documented in modernization/docs/effects_overhaul.md.
 */

#include "always.h"

#include "combatfx.h"
#include "vfxdemo.h"

#include "_map.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "aircraft.h"
#include "airctype.h"
#include "animtype.h"
#include "badlandsfloodruntime.h"
#include "bgfxbackend.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "cell.h"
#include "compositedirty.h"
#include "sprite_replace.h"
#include "edgescenery.h"
#include "globals.h"
#include "gpucfx.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "ion.h"
#include "ionblast.h"
#include "ovrlight.h"
#include "partsys.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "damagefx.h"
#include "shaderfx.h"
#include "sun.h"
#include "surface.h"
#include "tactical.h"
#include "techno.h"
#include "unit.h"
#include "vehicle3d.h"
#include "video.h"
#include "warhead.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include "cliffcollapse.h"
#include "hitsparks.h"
#include "icefx.h"
#include "rollerfx.h"

#include <cstring>
#include <unordered_map>


namespace {

/*
 * ---- Tuning ----------------------------------------------------------------------------
 */
static const int FX_PIXEL_BUDGET = 2400000;		// Max smoke/dust pixels touched per frame (4x cap).
static const int FX_MAX_PUFF_RADIUS = 24;		// Hard cap on any puff/glow half width, px.
static const int FX_MAX_RING_RADIUS = 40;		// Shockwave ring half width cap, px.
static const float FX_OPTIONAL_LOAD = 0.75f;	// Above this pool load, trails and damage smoke back off.
static const int FX_TRACER_MAX_PX = 14;			// Longest tracer streak, px.
static const float FX_WIND_SCALE = 0.6f;		// Leptons per tick per unit of the classic smoke wind table.

static const int SPARKS_PER_TIER[4] = { 1, 2, 3, 5 };
static const int SMOKE_PER_TIER[4] = { 0, 1, 2, 4 };
static const int DUST_PER_TIER[4] = { 1, 2, 3, 4 };


enum FxKind : uint8_t {
	FX_SMOKE,	// Alpha blended soft puff that rises and drifts with the wind.
	FX_DUST,	// Alpha blended low puff (ground hits, water mist).
	FX_GLOW,	// Additive soft flash.
	FX_SPARK,	// Additive streak with gravity (sparks, embers, EMP crackle).
	FX_DROP,	// Alpha blended streak with gravity (water droplets).
	FX_RING		// Additive expanding ground ring (shockwave, ripple).
};

enum : uint8_t {
	FXF_BOUNCED = 1
};

struct FxParticle
{
	float X, Y, Z;			// Leptons, this game frame.
	float PX, PY, PZ;		// Leptons, previous game frame.
	float VX, VY, VZ;		// Leptons per game frame.
	float Gravity;			// Added to VZ every frame.
	float Drag;				// Horizontal velocity multiplier every frame.
	float ZDrag;			// Vertical velocity multiplier every frame.
	float WindGain;			// 0 = ignores wind.
	float Floor;			// Ground height for sparks and drops.
	float R0, R1;			// Radius at birth and at death, px.
	uint8_t Cr, Cg, Cb;
	uint8_t Alpha;
	FxKind Kind;
	uint8_t Flags;
	int16_t Age;
	int16_t Life;
	int16_t Delay;			// Frames before it appears (staggered smoke columns).
	bool Active;
};

struct TrackedBullet
{
	BulletClass const * Object;		// Compared only, never dereferenced.
	Coord Prev;
	Coord Curr;
	unsigned Seen;
};

FxParticle _Pool[CombatFX::POOL_MAX];
int _Head = 0;
int _Live = 0;
int _Dropped = 0;
int _LastFrame = -1;
uint32_t _Rng = 0x6D2B79F5u;
float _WindX = 0.0f;
float _WindY = 0.0f;
unsigned _BulletPass = 0;
std::unordered_map<int, TrackedBullet> _Tracked;
unsigned short _Falloff[257];
bool _FalloffReady = false;
// GPU combat effects layer (shaderfx.h group C): the particle being drawn, for its stable look.
float _DrawSeed = 0.0f;		// From the pool slot (stable for the particle's life).
float _DrawAge = 0.0f;		// 0..1 of its life.
float _DrawWarm = 0.0f;		// Warm under-glow of fire smoke, 0..1.


inline uint32_t Fx_Rand(void)
{
	_Rng ^= _Rng << 13;
	_Rng ^= _Rng >> 17;
	_Rng ^= _Rng << 5;
	return(_Rng);
}

inline float Fx_Rand_Float(float lo, float hi)
{
	return(lo + (hi - lo) * static_cast<float>(Fx_Rand() & 0xFFFF) / 65535.0f);
}

inline int Fx_Rand_Int(int lo, int hi)
{
	if (hi <= lo) return(lo);
	return(lo + static_cast<int>(Fx_Rand() % static_cast<uint32_t>(hi - lo + 1)));
}


bool Fx_Enabled(void)
{
	return(TacticalMap != NULL);
}


bool Fx_Cell_Visible(Coord const & coord)
{
	Cell const cell = coord.As_Cell();
	if (!Map.In_Radar(cell)) return(false);
	if (Debug_Map || Debug_Unshroud) return(true);
	CellClass const * cellptr = &Map[EdgeScenery::Rim_Of(cell)];
	if (Scen != NULL && Scen->Special.IsFogOfWar) {
		return(cellptr->IsFogVisible);
	}
	return(cellptr->IsVisible || cellptr->IsMapped);
}


bool Fx_On_Screen(Coord const & coord)
{
	Point2D pt;
	return(TacticalMap != NULL && TacticalMap->Coord_To_Pixel(coord, pt));
}


float Fx_Load(void)
{
	return(static_cast<float>(_Live) / static_cast<float>(CombatFX::POOL_MAX));
}


/*
 * Takes the next slot of the ring. A slot still in use holds the oldest particle, which is
 * dropped to make room.
 */
FxParticle & Fx_Alloc(FxKind kind, float x, float y, float z)
{
	FxParticle & p = _Pool[_Head];
	if (p.Active) {
		_Dropped++;
	} else {
		_Live++;
	}
	_Head = (_Head + 1) % CombatFX::POOL_MAX;
	std::memset(&p, 0, sizeof(p));
	p.Kind = kind;
	p.X = p.PX = x;
	p.Y = p.PY = y;
	p.Z = p.PZ = z;
	p.Drag = 1.0f;
	p.ZDrag = 1.0f;
	p.Life = 10;
	p.Active = true;
	return(p);
}


void Fx_Color(FxParticle & p, int r, int g, int b, int alpha)
{
	p.Cr = static_cast<uint8_t>(std::clamp(r, 0, 255));
	p.Cg = static_cast<uint8_t>(std::clamp(g, 0, 255));
	p.Cb = static_cast<uint8_t>(std::clamp(b, 0, 255));
	p.Alpha = static_cast<uint8_t>(std::clamp(alpha, 0, 255));
}


void Fx_Sparks(Coord const & c, int count, int r, int g, int b, float speed, float up, int life, float floor, float gravity = -2.0f)
{
	for (int i = 0; i < count; i++) {
		float const ang = Fx_Rand_Float(0.0f, 6.2831853f);
		float const sp = speed * Fx_Rand_Float(0.45f, 1.0f);
		FxParticle & p = Fx_Alloc(FX_SPARK, static_cast<float>(c.X), static_cast<float>(c.Y), static_cast<float>(c.Z) + 8.0f);
		p.VX = std::cos(ang) * sp;
		p.VY = std::sin(ang) * sp;
		p.VZ = up * Fx_Rand_Float(0.55f, 1.1f);
		p.Gravity = gravity;
		p.Drag = 0.93f;
		p.ZDrag = 1.0f;
		p.Floor = floor;
		p.Life = static_cast<int16_t>(life + Fx_Rand_Int(0, life / 2));
		int const tone = Fx_Rand_Int(-20, 10);
		Fx_Color(p, r, g + tone, b + tone, 130);
	}
}


void Fx_Smoke(Coord const & c, float r0, float r1, int grey, int alpha, int life, float vz, int delay, float spread, bool warm)
{
	FxParticle & p = Fx_Alloc(FX_SMOKE,
		static_cast<float>(c.X) + Fx_Rand_Float(-spread, spread),
		static_cast<float>(c.Y) + Fx_Rand_Float(-spread, spread),
		static_cast<float>(c.Z) + 10.0f);
	p.VX = Fx_Rand_Float(-0.6f, 0.6f);
	p.VY = Fx_Rand_Float(-0.6f, 0.6f);
	p.VZ = vz;
	p.Drag = 0.97f;
	p.ZDrag = 0.99f;
	p.WindGain = 1.0f;
	p.R0 = r0;
	p.R1 = std::min(r1, static_cast<float>(FX_MAX_PUFF_RADIUS));
	p.Life = static_cast<int16_t>(life + Fx_Rand_Int(0, life / 4));
	p.Delay = static_cast<int16_t>(delay);
	int const tone = grey + Fx_Rand_Int(-6, 6);
	Fx_Color(p, tone + (warm ? 10 : 0), tone + (warm ? 4 : 0), tone + (warm ? 0 : 3), alpha);
}


void Fx_Glow(Coord const & c, float r0, float r1, int r, int g, int b, int alpha, int life, float lift = 0.0f)
{
	FxParticle & p = Fx_Alloc(FX_GLOW, static_cast<float>(c.X), static_cast<float>(c.Y), static_cast<float>(c.Z) + lift);
	p.R0 = std::min(r0, static_cast<float>(FX_MAX_PUFF_RADIUS));
	p.R1 = std::min(r1, static_cast<float>(FX_MAX_PUFF_RADIUS));
	p.Life = static_cast<int16_t>(life);
	Fx_Color(p, r, g, b, alpha);
}


void Fx_Ring(Coord const & c, float r0, float r1, int r, int g, int b, int alpha, int life)
{
	FxParticle & p = Fx_Alloc(FX_RING, static_cast<float>(c.X), static_cast<float>(c.Y), static_cast<float>(c.Z) + 2.0f);
	p.R0 = r0;
	p.R1 = std::min(r1, static_cast<float>(FX_MAX_RING_RADIUS));
	p.Life = static_cast<int16_t>(life);
	Fx_Color(p, r, g, b, alpha);
}


void Fx_Dust(Coord const & c, int count, int tier, int r, int g, int b, int alpha)
{
	for (int i = 0; i < count; i++) {
		float const ang = Fx_Rand_Float(0.0f, 6.2831853f);
		float const sp = (2.0f + static_cast<float>(tier)) * Fx_Rand_Float(0.6f, 1.0f);
		FxParticle & p = Fx_Alloc(FX_DUST, static_cast<float>(c.X), static_cast<float>(c.Y), static_cast<float>(c.Z) + 4.0f);
		p.VX = std::cos(ang) * sp;
		p.VY = std::sin(ang) * sp;
		p.VZ = Fx_Rand_Float(0.5f, 1.2f);
		p.Drag = 0.9f;
		p.ZDrag = 0.92f;
		p.WindGain = 0.3f;
		p.R0 = 3.0f;
		p.R1 = 7.0f + 3.0f * static_cast<float>(tier);
		p.Life = static_cast<int16_t>(18 + 6 * tier + Fx_Rand_Int(0, 6));
		int const tone = Fx_Rand_Int(-8, 8);
		Fx_Color(p, r + tone, g + tone, b + tone, alpha);
	}
}


/*
 * Size tier of a blast from its damage: 0 small arms, 1 light, 2 medium, 3 heavy.
 */
int Fx_Tier(int strength)
{
	if (strength < 25) return(0);
	if (strength < 60) return(1);
	if (strength < 150) return(2);
	return(3);
}


void Fx_Update_Wind(void)
{
	/*
	 * The weather director's one cosmetic wind (west -> east unless the scenario sets
	 * WindDirection), so smoke drifts with the cloud shadows and dust banks. Leptons: X is east,
	 * Y is south; 2 units of the classic smoke wind table.
	 */
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	_WindX = 2.0f * east * FX_WIND_SCALE;
	_WindY = -2.0f * north * FX_WIND_SCALE;
}


void Fx_Advance(FxParticle & p)
{
	if (p.Delay > 0) {
		p.Delay--;
		return;
	}
	p.PX = p.X;
	p.PY = p.Y;
	p.PZ = p.Z;
	p.Age++;
	if (p.Age >= p.Life) {
		p.Active = false;
		_Live--;
		return;
	}
	p.VZ = (p.VZ + p.Gravity) * p.ZDrag;
	p.VX *= p.Drag;
	p.VY *= p.Drag;
	p.X += p.VX;
	p.Y += p.VY;
	p.Z += p.VZ;
	if (p.WindGain > 0.0f) {
		// Wind takes hold as the puff rises clear of the blast.
		float const w = p.WindGain * std::min(1.0f, static_cast<float>(p.Age) / 12.0f);
		p.X += _WindX * w;
		p.Y += _WindY * w;
	}
	if ((p.Kind == FX_SPARK || p.Kind == FX_DROP) && p.Z < p.Floor) {
		if (p.Kind == FX_SPARK && (p.Flags & FXF_BOUNCED) == 0) {
			p.Z = p.Floor;
			p.VZ = -p.VZ * 0.3f;
			p.VX *= 0.5f;
			p.VY *= 0.5f;
			p.Flags |= FXF_BOUNCED;
		} else {
			p.Active = false;
			_Live--;
		}
	}
}


bool Fx_Is_Missile(BulletTypeClass const * type)
{
	return(type != NULL && !type->IsInvisible && !type->IsArcing && (type->ROT > 0 || type->IsVoxel));
}


/*
 * Records where every live projectile is this frame and where it was last frame, and lays
 * vapour trails behind missiles along that segment.
 */
void Fx_Track_Bullets(bool emit)
{
	_BulletPass++;
	bool const trails = emit && Fx_Load() < FX_OPTIONAL_LOAD;
	for (int i = 0; i < Bullets.Count(); i++) {
		BulletClass const * b = Bullets[i];
		if (b == NULL || !b->IsActive || b->IsInLimbo || b->ID <= 0) continue;
		Coord const pos = Vehicle3D::Shot_Place(*b);
		auto found = _Tracked.find(b->ID);
		bool const fresh = (found == _Tracked.end());
		TrackedBullet & t = fresh ? _Tracked[b->ID] : found->second;
		bool const snap = fresh || t.Object != b || t.Seen != _BulletPass - 1
			|| std::abs(pos.X - t.Curr.X) > CELL_LEPTON * 2 || std::abs(pos.Y - t.Curr.Y) > CELL_LEPTON * 2;
		t.Object = b;
		t.Prev = snap ? pos : t.Curr;
		t.Curr = pos;
		t.Seen = _BulletPass;

		if (VfxDemo::Picture.Biome && !snap && Fx_On_Screen(pos) && Fx_Cell_Visible(pos) && Fx_Cell_Visible(t.Prev)) {
			VfxDemo::Trail(t.Prev, pos, Fx_Is_Missile(b->Class) ? 2 : 1);
		}
		if (!trails || snap || !Fx_Is_Missile(b->Class)) continue;
		if (!Fx_On_Screen(pos) || !Fx_Cell_Visible(pos)) continue;

		// Two puffs per frame along the path; one if the art already has a sim trailer.
		int const puffs = (b->Class->Trailer != NULL) ? 1 : 2;
		for (int k = 0; k < puffs; k++) {
			float const f = (puffs == 1) ? 0.5f : static_cast<float>(k) * 0.5f;
			float const x = static_cast<float>(t.Prev.X) + static_cast<float>(t.Curr.X - t.Prev.X) * f;
			float const y = static_cast<float>(t.Prev.Y) + static_cast<float>(t.Curr.Y - t.Prev.Y) * f;
			float const z = static_cast<float>(t.Prev.Z) + static_cast<float>(t.Curr.Z - t.Prev.Z) * f;
			FxParticle & p = Fx_Alloc(FX_SMOKE, x + Fx_Rand_Float(-4.0f, 4.0f), y + Fx_Rand_Float(-4.0f, 4.0f), z);
			p.VZ = 0.4f;
			p.Drag = 0.9f;
			p.ZDrag = 0.98f;
			p.WindGain = 0.6f;
			p.R0 = 2.0f;
			p.R1 = 6.0f;
			p.Life = static_cast<int16_t>(22 + Fx_Rand_Int(0, 10));
			int const tone = 176 + Fx_Rand_Int(-10, 10);
			Fx_Color(p, tone, tone, tone + 6, 80);
		}
	}
	for (auto it = _Tracked.begin(); it != _Tracked.end(); ) {
		if (it->second.Seen != _BulletPass) {
			it = _Tracked.erase(it);
		} else {
			++it;
		}
	}
}


/*
 * Smoke, fire flicker and embers off damaged vehicles and buildings, scaled to the damage,
 * and a little blue crackle off anything stunned by an EM pulse.
 */
void Fx_Damage_Emitters(void)
{
	if (Rule == NULL || Fx_Load() >= FX_OPTIONAL_LOAD) return;
	float const yellow = static_cast<float>(Rule->ConditionYellow);
	float const red = static_cast<float>(Rule->ConditionRed);
	if (yellow <= 0.0f) return;

	for (int i = 0; i < Technos.Count(); i++) {
		TechnoClass const * t = Technos[i];
		if (t == NULL || !t->IsActive || t->IsInLimbo || t->Strength <= 0) continue;
		if (t->RTTI == RTTI_INFANTRY) continue;
		if (t->Cloak != UNCLOAKED) continue;
		if (t->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(t)->CurrentTube >= 0) continue;	// Riding a map tunnel, under the hill.
		if (!t->Not_Underground()) continue;	// A digger below ground.

		float const ratio = static_cast<float>(t->Get_Health_Ratio());
		bool const stunned = t->StunDuration > 0;
		if (ratio > yellow && !stunned) continue;

		Coord const center = t->Center_Coord() + RenderInterp::Aside_Of(t);
		if (!Fx_On_Screen(center) || !Fx_Cell_Visible(center)) continue;

		bool const building = (t->RTTI == RTTI_BUILDING);
		float spread = 24.0f;
		float lift = 40.0f;
		float size = 1.0f;
		if (building) {
			BuildingClass const * bld = static_cast<BuildingClass const *>(t);
			int const w = (bld->Class != NULL) ? std::max(1, bld->Class->Width()) : 1;
			int const h = (bld->Class != NULL) ? std::max(1, bld->Class->Height()) : 1;
			spread = static_cast<float>(std::min(w, h) * CELL_LEPTON) * 0.3f;
			lift = static_cast<float>(LEVEL_LEPTON_H) * 1.5f;
			size = std::clamp(static_cast<float>(w * h) / 4.0f, 0.5f, 1.5f);
		}

		/*
		 * A damaged aircraft in flight or vehicle on the move leaves a smoke trail: a puff every game frame
		 * (every other for a vehicle), grey at yellow health, darker with licks of flame at red.
		 */
		bool trailing = false;
		if (ratio <= yellow && (t->RTTI == RTTI_AIRCRAFT || t->RTTI == RTTI_UNIT)) {
			FootClass * const foot = const_cast<FootClass *>(static_cast<FootClass const *>(t));
			bool const moving = foot->Locomotion != NULL && foot->Locomotion->Is_Moving();
			trailing = (t->RTTI == RTTI_AIRCRAFT) ? (t->HeightAGL > 0 || moving) : (moving && (Frame & 1) == 0);
		}
		if (trailing) {
			bool const heavy = (ratio <= red);
			Coord src = center;
			src.Z += static_cast<int>(t->RTTI == RTTI_AIRCRAFT ? 8.0f : lift);
			Fx_Smoke(src, heavy ? 3.5f : 2.5f, heavy ? 12.0f : 9.0f, heavy ? 34 : 112, heavy ? 120 : 64,
				heavy ? 44 : 34, heavy ? 1.2f : 0.8f, 0, 6.0f, heavy);
			if (heavy && Fx_Rand_Float(0.0f, 1.0f) < 0.55f) {
				Fx_Glow(src, 3.0f, 6.5f, 255, 125, 35, 170, 4, 0.0f);
			}
		} else if (ratio <= yellow) {
			float const damage = std::clamp((yellow - ratio) / yellow, 0.0f, 1.0f);
			float const chance = (building ? 0.12f + 0.30f * damage : 0.08f + 0.22f * damage) * size;
			if (Fx_Rand_Float(0.0f, 1.0f) < chance) {
				Coord src = center;
				src.X += static_cast<int>(Fx_Rand_Float(-spread, spread));
				src.Y += static_cast<int>(Fx_Rand_Float(-spread, spread));
				src.Z += static_cast<int>(lift);
				bool const heavy = (ratio <= red);
				Fx_Smoke(src, building ? 4.0f : 3.0f, (building ? 13.0f : 9.0f) + (heavy ? 3.0f : 0.0f),
					heavy ? 40 : 62, heavy ? 105 : 72, building ? 45 : 36, heavy ? 2.6f : 2.0f, 0, 4.0f, false);

				if (heavy) {
					if (Fx_Rand_Float(0.0f, 1.0f) < 0.45f) {
						Fx_Glow(src, 4.0f, 7.0f, 255, 130, 40, 150, 5, -6.0f);
					}
					if (Fx_Rand_Float(0.0f, 1.0f) < 0.08f) {
						Fx_Sparks(src, 1, 255, 150, 50, 1.6f, 6.0f, 9, static_cast<float>(center.Z), -0.5f);
					}
				}
			}
		}

		if (stunned && Fx_Rand_Float(0.0f, 1.0f) < 0.18f) {
			Coord src = center;
			src.Z += static_cast<int>(lift * 0.6f);
			Fx_Sparks(src, 1, 130, 200, 255, 3.0f, 7.5f, 4, static_cast<float>(center.Z));
		}
	}
}


/*
 * ---- Drawing into the 565 composite --------------------------------------------------
 */
struct FxTarget
{
	Surface * Surf = nullptr;
	char * Base;
	int Pitch;			// Bytes.
	Rect Clip;			// Absolute composite pixels.
	bool Gpu = false;	// GPU world view: record the same shapes (gpupost.h GpuPost_Fx_*) instead.
	int List = 0;		// The GPU list they go to (GPU_FX_WORLD, or GPU_FX_LIGHT for projectiles).
	int OriginX = 0;	// Tactical view origin on the composite (GPU shapes are in view pixels).
	int OriginY = 0;
};


void Fx_Build_Falloff(void)
{
	for (int i = 0; i <= 256; i++) {
		int const t = 256 - i;
		_Falloff[i] = static_cast<unsigned short>((t * t) >> 8);
	}
	_FalloffReady = true;
}


inline void Fx_Put(unsigned short & pixel, int r, int g, int b, int a, bool additive)
{
	unsigned int const p = pixel;
	int const r8 = (p >> 8) & 0xF8;
	int const g8 = (p >> 3) & 0xFC;
	int const b8 = (p << 3) & 0xF8;
	int nr, ng, nb;
	if (additive) {
		// Screen blend, as Glow_Draw: brightens without clipping to flat white.
		int const ar = (r * a) >> 8;
		int const ag = (g * a) >> 8;
		int const ab = (b * a) >> 8;
		nr = r8 + ((ar * (255 - r8)) >> 8);
		ng = g8 + ((ag * (255 - g8)) >> 8);
		nb = b8 + ((ab * (255 - b8)) >> 8);
	} else {
		nr = r8 + (((r - r8) * a) >> 8);
		ng = g8 + (((g - g8) * a) >> 8);
		nb = b8 + (((b - b8) * a) >> 8);
	}
	pixel = static_cast<unsigned short>(((nr & 0xF8) << 8) | ((ng & 0xFC) << 3) | ((nb & 0xF8) >> 3));
}


/*
 * Soft ellipse rx by ry with a (1-d^2)^2 falloff. Returns the pixels scanned.
 */
int Fx_Draw_Soft(FxTarget const & tgt, int cx, int cy, int rx, int ry, int r, int g, int b, int alpha, bool additive)
{
	if (alpha <= 2) return(0);
	rx = std::clamp(rx, 1, FX_MAX_RING_RADIUS);
	ry = std::clamp(ry, 1, rx);
	int const x0 = std::max(cx - rx, tgt.Clip.X);
	int const x1 = std::min(cx + rx, tgt.Clip.X + tgt.Clip.Width - 1);
	int const y0 = std::max(cy - ry, tgt.Clip.Y);
	int const y1 = std::min(cy + ry, tgt.Clip.Y + tgt.Clip.Height - 1);
	if (x0 > x1 || y0 > y1) return(0);
	if (tgt.Gpu && GpuCfx_Recording()) {
		// Combat effects layer (shaderfx.h group C): the same puff or glow, same place, size and
		// opacity, drawn as a noise-shaded smoke puff or a hot-cored glow.
		GpuCfxShape s;
		s.List = (tgt.List == GPU_FX_LIGHT) ? GPU_CFX_LIGHT : GPU_CFX_WORLD;
		s.Blend = additive ? GPU_CFX_SCREEN : GPU_CFX_ALPHA;
		s.Kind = additive ? GPU_CFX_GLOW : GPU_CFX_PUFF;
		s.Seed = _DrawSeed;
		s.Age = _DrawAge;
		s.Time = (static_cast<float>(Frame) + std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f)) / static_cast<float>(TICKS_PER_SECOND);
		s.R = r / 255.0f;
		s.G = g / 255.0f;
		s.B = b / 255.0f;
		// The shader's body is softer than (1 - d^2)^2: a little more opacity keeps the same weight.
		s.A = std::min(1.0f, std::min(alpha, 256) / 256.0f * (additive ? 1.0f : 1.25f));
		s.P[0] = static_cast<float>(rx);
		s.P[1] = 1.0f;
		s.P[2] = ShaderFxLook::Impact::PUFF_TURBULENCE;
		s.P[3] = _DrawWarm;
		GpuCfx_Box(s, static_cast<float>(cx - tgt.OriginX) + 0.5f, static_cast<float>(cy - tgt.OriginY) + 0.5f,
			static_cast<float>(rx) * (additive ? 1.0f : 1.15f), static_cast<float>(ry) * (additive ? 1.0f : 1.15f), GPU_CFX_NO_DEPTH);
		return((x1 - x0 + 1) * (y1 - y0 + 1));
	}
	if (tgt.Gpu) {
		// Same ellipse, (1 - d^2)^2 falloff and blend at 8 bits per channel; pixel centres at +0.5.
		GpuPost_Fx_Ellipse(tgt.List, additive ? GPU_FX_SCREEN : GPU_FX_ALPHA,
			static_cast<float>(cx - tgt.OriginX) + 0.5f, static_cast<float>(cy - tgt.OriginY) + 0.5f,
			static_cast<float>(rx), static_cast<float>(ry), 2.0f,
			r / 255.0f, g / 255.0f, b / 255.0f, std::min(alpha, 256) / 256.0f);
		return((x1 - x0 + 1) * (y1 - y0 + 1));
	}
	CompositeDirty_Mark_Surface(tgt.Surf, Rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1));

	long long const one = 256LL << 16;
	long long const kx = one / (static_cast<long long>(rx) * rx);
	long long const ky = one / (static_cast<long long>(ry) * ry);
	for (int y = y0; y <= y1; y++) {
		long long const dy = y - cy;
		long long const row = dy * dy * ky;
		if ((row >> 16) >= 256) continue;
		unsigned short * line = reinterpret_cast<unsigned short *>(tgt.Base + static_cast<ptrdiff_t>(y) * tgt.Pitch);
		for (int x = x0; x <= x1; x++) {
			long long const dx = x - cx;
			long long const d2 = (row + dx * dx * kx) >> 16;
			if (d2 >= 256) continue;
			int const a = (alpha * _Falloff[d2]) >> 8;
			if (a <= 1) continue;
			Fx_Put(line[x], r, g, b, a, additive);
		}
	}
	return((x1 - x0 + 1) * (y1 - y0 + 1));
}


/*
 * Additive iso ring (rx by rx/2): a soft band around the rim, inner edge at 'inner' of the
 * squared radius (0..256).
 */
int Fx_Draw_Ring(FxTarget const & tgt, int cx, int cy, int rx, int inner, int r, int g, int b, int alpha)
{
	if (alpha <= 2 || rx < 3) return(0);
	rx = std::min(rx, FX_MAX_RING_RADIUS);
	int const ry = std::max(1, rx / 2);
	int const x0 = std::max(cx - rx, tgt.Clip.X);
	int const x1 = std::min(cx + rx, tgt.Clip.X + tgt.Clip.Width - 1);
	int const y0 = std::max(cy - ry, tgt.Clip.Y);
	int const y1 = std::min(cy + ry, tgt.Clip.Y + tgt.Clip.Height - 1);
	if (x0 > x1 || y0 > y1) return(0);

	int const mid = (inner + 256) / 2;
	int const half = std::max(8, (256 - inner) / 2);
	if (tgt.Gpu) {
		if (GpuCfx_Recording()) {
			// ShaderFX renders 3D anisotropic shockwaves, EMP bursts, and water ripples on GPU World View frames.
			return(0);
		}
		// Same band on the squared radius, additive (screen) at 8 bits per channel.
		GpuPost_Fx_Ring(tgt.List, GPU_FX_SCREEN,
			static_cast<float>(cx - tgt.OriginX) + 0.5f, static_cast<float>(cy - tgt.OriginY) + 0.5f,
			static_cast<float>(rx), static_cast<float>(ry), mid / 256.0f, half / 256.0f, false,
			r / 255.0f, g / 255.0f, b / 255.0f, std::min(alpha, 256) / 256.0f);
		return((x1 - x0 + 1) * (y1 - y0 + 1));
	}
	CompositeDirty_Mark_Surface(tgt.Surf, Rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1));

	long long const one = 256LL << 16;
	long long const kx = one / (static_cast<long long>(rx) * rx);
	long long const ky = one / (static_cast<long long>(ry) * ry);
	for (int y = y0; y <= y1; y++) {
		long long const dy = y - cy;
		long long const row = dy * dy * ky;
		if ((row >> 16) >= 256) continue;
		unsigned short * line = reinterpret_cast<unsigned short *>(tgt.Base + static_cast<ptrdiff_t>(y) * tgt.Pitch);
		for (int x = x0; x <= x1; x++) {
			long long const dx = x - cx;
			int const d2 = static_cast<int>((row + dx * dx * kx) >> 16);
			if (d2 >= 256) continue;
			int const dist = std::abs(d2 - mid);
			if (dist >= half) continue;
			int w = 256 - (dist * 256) / half;
			w = (w * w) >> 8;
			int const a = (alpha * w) >> 8;
			if (a <= 1) continue;
			Fx_Put(line[x], r, g, b, a, true);
		}
	}
	return((x1 - x0 + 1) * (y1 - y0 + 1));
}


/*
 * Streak from tail to head, fading in toward the head. At most a couple of dozen pixels.
 */
void Fx_Draw_Streak(FxTarget const & tgt, int x0, int y0, int x1, int y1, int r, int g, int b, int alpha, bool additive)
{
	if (alpha <= 2) return;
	int const dx = x1 - x0;
	int const dy = y1 - y0;
	int const steps = std::min(24, std::max(std::abs(dx), std::abs(dy)));
	if (tgt.Gpu && additive && GpuCfx_Recording()) {
		// Combat effects layer (shaderfx.h group C): sparks and embers as glowing streaks with a hot
		// head, same path, length and opacity as before.
		GpuCfxShape s;
		s.List = (tgt.List == GPU_FX_LIGHT) ? GPU_CFX_LIGHT : GPU_CFX_WORLD;
		s.Blend = GPU_CFX_SCREEN;
		s.Kind = GPU_CFX_TRACER;
		s.R = r / 255.0f;
		s.G = g / 255.0f;
		s.B = b / 255.0f;
		s.A = std::min(1.0f, std::min(alpha, 256) / 256.0f * ShaderFxLook::Impact::SPARK_GAIN);
		s.P[1] = ShaderFxLook::Impact::SPARK_HALF_PX;
		float const hx = static_cast<float>(x1 - tgt.OriginX) + 0.5f;
		float const hy = static_cast<float>(y1 - tgt.OriginY) + 0.5f;
		if (steps == 0) {
			GpuCfxShape d = s;
			d.Kind = GPU_CFX_GLOW;
			GpuCfx_Box(d, hx, hy, 1.0f, 1.0f, GPU_CFX_NO_DEPTH);
		} else {
			GpuCfx_Line(s, static_cast<float>(x0 - tgt.OriginX) + 0.5f, static_cast<float>(y0 - tgt.OriginY) + 0.5f, hx, hy,
				ShaderFxLook::Impact::SPARK_HALF_PX + 1.0f, 1.0f, GPU_CFX_NO_DEPTH, GPU_CFX_NO_DEPTH);
		}
		return;
	}
	if (tgt.Gpu) {
		// One pixel wide, opacity rising from a quarter at the tail to full at the head.
		float const a1 = std::min(alpha, 256) / 256.0f;
		float const a0 = (steps == 0) ? a1 : a1 * 0.25f;
		GpuPost_Fx_Line(tgt.List, additive ? GPU_FX_SCREEN : GPU_FX_ALPHA,
			static_cast<float>(x0 - tgt.OriginX) + 0.5f, static_cast<float>(y0 - tgt.OriginY) + 0.5f,
			static_cast<float>(x1 - tgt.OriginX) + 0.5f, static_cast<float>(y1 - tgt.OriginY) + 0.5f,
			0.5f, r / 255.0f, g / 255.0f, b / 255.0f, a0, a1);
		return;
	}
	CompositeDirty_Mark_Surface(tgt.Surf, Intersect(tgt.Clip, Rect(std::min(x0, x1), std::min(y0, y1), std::abs(x1 - x0) + 1, std::abs(y1 - y0) + 1)));
	for (int i = 0; i <= steps; i++) {
		int const x = (steps == 0) ? x1 : x0 + (dx * i) / steps;
		int const y = (steps == 0) ? y1 : y0 + (dy * i) / steps;
		if (x < tgt.Clip.X || x >= tgt.Clip.X + tgt.Clip.Width || y < tgt.Clip.Y || y >= tgt.Clip.Y + tgt.Clip.Height) continue;
		int const a = (steps == 0) ? alpha : (alpha * (64 + (192 * i) / steps)) >> 8;
		unsigned short * line = reinterpret_cast<unsigned short *>(tgt.Base + static_cast<ptrdiff_t>(y) * tgt.Pitch);
		Fx_Put(line[x], r, g, b, a, additive);
	}
}


bool Fx_Project(float x, float y, float z, Rect const & tactical_rect, Point2D & out)
{
	Coord const c(static_cast<int>(x), static_cast<int>(y), static_cast<int>(z));
	Point2D pt;
	if (!TacticalMap->Coord_To_Pixel(c, pt)) return(false);
	out = Point2D(pt.X + tactical_rect.X, pt.Y + tactical_rect.Y);
	return(true);
}


void Fx_Draw_Particle(FxTarget const & tgt, FxParticle const & p, float a, Rect const & tactical_rect, int & budget)
{
	float const x = p.PX + (p.X - p.PX) * a;
	float const y = p.PY + (p.Y - p.PY) * a;
	float const z = p.PZ + (p.Z - p.PZ) * a;
	Coord const at(static_cast<int>(x), static_cast<int>(y), static_cast<int>(z));
	if (!Fx_Cell_Visible(at)) return;
	Point2D pt;
	if (!Fx_Project(x, y, z, tactical_rect, pt)) return;

	float const age = std::max(0.0f, static_cast<float>(p.Age) - 1.0f + a);
	float const t = std::clamp(age / static_cast<float>(std::max<int16_t>(1, p.Life)), 0.0f, 1.0f);
	float const left = 1.0f - t;

	switch (p.Kind) {
		case FX_SMOKE:
		case FX_DUST: {
			if (budget <= 0) return;
			float const grow = 1.0f - left * left;
			int const rad = static_cast<int>(p.R0 + (p.R1 - p.R0) * grow + 0.5f);
			float const fade = std::min(1.0f, t / 0.12f) * left;
			int const alpha = static_cast<int>(static_cast<float>(p.Alpha) * fade);
			budget -= Fx_Draw_Soft(tgt, pt.X, pt.Y, rad, std::max(1, (rad * 4) / 5), p.Cr, p.Cg, p.Cb, alpha, false);
			break;
		}

		case FX_GLOW: {
			int const rad = static_cast<int>(p.R0 + (p.R1 - p.R0) * t + 0.5f);
			int const alpha = static_cast<int>(static_cast<float>(p.Alpha) * left * left);
			Fx_Draw_Soft(tgt, pt.X, pt.Y, rad, std::max(1, (rad * 3) / 5), p.Cr, p.Cg, p.Cb, alpha, true);
			break;
		}

		case FX_RING: {
			float const grow = 1.0f - left * left;
			int const rad = static_cast<int>(p.R0 + (p.R1 - p.R0) * grow + 0.5f);
			int const alpha = static_cast<int>(static_cast<float>(p.Alpha) * left);
			Fx_Draw_Ring(tgt, pt.X, pt.Y, rad, 150, p.Cr, p.Cg, p.Cb, alpha);
			break;
		}

		case FX_SPARK:
		case FX_DROP: {
			Point2D tail;
			float const k = 0.9f;
			if (!Fx_Project(x - p.VX * k, y - p.VY * k, z - p.VZ * k, tactical_rect, tail)) {
				tail = pt;
			}
			// Embers cool from yellow-orange to dull red.
			int const g = (p.Kind == FX_SPARK) ? static_cast<int>(static_cast<float>(p.Cg) * (1.0f - 0.55f * t)) : p.Cg;
			int const b = (p.Kind == FX_SPARK) ? static_cast<int>(static_cast<float>(p.Cb) * (1.0f - 0.7f * t)) : p.Cb;
			int const alpha = static_cast<int>(static_cast<float>(p.Alpha) * left);
			Fx_Draw_Streak(tgt, tail.X, tail.Y, pt.X, pt.Y, p.Cr, g, b, alpha, p.Kind == FX_SPARK);
			break;
		}
	}
}


/*
 * Tracer glows on shells, exhaust glow on missiles, drawn at the smoothed position.
 */
void Fx_Draw_Projectiles(FxTarget const & tgt, float a, Rect const & tactical_rect)
{
	for (int i = 0; i < Bullets.Count(); i++) {
		BulletClass const * b = Bullets[i];
		if (b == NULL || !b->IsActive || b->IsInLimbo || b->Class == NULL || b->Class->IsInvisible) continue;
		if (tgt.Gpu && ShaderFX::Draws_Bullet(b)) continue;	// Plasma bolts: drawn by the combat effects layer.
		auto found = _Tracked.find(b->ID);
		if (found == _Tracked.end() || found->second.Object != b) continue;
		TrackedBullet const & tb = found->second;

		float const dx = static_cast<float>(tb.Curr.X - tb.Prev.X);
		float const dy = static_cast<float>(tb.Curr.Y - tb.Prev.Y);
		float const dz = static_cast<float>(tb.Curr.Z - tb.Prev.Z);
		float const x = static_cast<float>(tb.Prev.X) + dx * a;
		float const y = static_cast<float>(tb.Prev.Y) + dy * a;
		float const z = static_cast<float>(tb.Prev.Z) + dz * a;
		if (!Fx_Cell_Visible(Coord(static_cast<int>(x), static_cast<int>(y), static_cast<int>(z)))) continue;

		Point2D head;
		if (!Fx_Project(x, y, z, tactical_rect, head)) continue;

		// Tracers and exhaust glows read as light: no weather grade reaches them (video.h scopes).
		Video_Ui_Scope_Rect(head.X - FX_TRACER_MAX_PX - 8, head.Y - FX_TRACER_MAX_PX - 8, 2 * FX_TRACER_MAX_PX + 17, 2 * FX_TRACER_MAX_PX + 17);

		if (Fx_Is_Missile(b->Class)) {
			Point2D tail;
			if (!Fx_Project(x - dx * 0.3f, y - dy * 0.3f, z - dz * 0.3f, tactical_rect, tail)) tail = head;
			Fx_Draw_Soft(tgt, tail.X, tail.Y, 5, 3, 255, 165, 70, 170, true);
			Fx_Draw_Soft(tgt, tail.X, tail.Y, 2, 2, 255, 240, 200, 200, true);
		} else if (b->Class->IsArcing || b->Class->IsDropping || SpriteReplace::Is_Free_Fall_Bomb_Bullet(b->Class->IniName)) {
			// Lobbed shells and falling bombs: a faint hot core only, no streak.
			Fx_Draw_Soft(tgt, head.X, head.Y, 4, 2, 255, 190, 110, 120, true);
		} else {
			Point2D tail;
			if (!Fx_Project(x - dx * 0.8f, y - dy * 0.8f, z - dz * 0.8f, tactical_rect, tail)) tail = head;
			int tx = tail.X - head.X;
			int ty = tail.Y - head.Y;
			int const len = std::max(std::abs(tx), std::abs(ty));
			if (len > FX_TRACER_MAX_PX) {
				tx = (tx * FX_TRACER_MAX_PX) / len;
				ty = (ty * FX_TRACER_MAX_PX) / len;
			}
			Fx_Draw_Streak(tgt, head.X + tx, head.Y + ty, head.X, head.Y, 255, 215, 140, 150, true);
			Fx_Draw_Soft(tgt, head.X, head.Y, 4, 2, 255, 220, 150, 140, true);
		}
	}
}

bool _InBlast = false;


bool Fx_Is_Small_Arms_Warhead(WarheadTypeClass const * wh)
{
	if (wh == NULL || wh->IsConventional || wh->IsFire || wh->IsEMEffect) {
		return false;
	}
	if (Rule != NULL && (wh == Rule->IonCannonWarhead || wh == Rule->NukeWarhead
		|| wh == Rule->IonStormWarhead || wh == Rule->C4Warhead)) {
		return false;
	}
	if (_stricmp(wh->IniName, "SA") == 0 || _stricmp(wh->IniName, "HollowPoint") == 0) {
		return true;
	}
	for (int i = 0; i < wh->ExplosionSet.Count(); ++i) {
		AnimTypeClass const * anim = wh->ExplosionSet[i];
		if (anim == NULL) continue;
		char const * name = anim->Name();
		if (name != NULL
			&& (name[0] == 'P' || name[0] == 'p')
			&& (name[1] == 'I' || name[1] == 'i')
			&& (name[2] == 'F' || name[2] == 'f')
			&& (name[3] == 'F' || name[3] == 'f')) {
			return true;
		}
	}
	return false;
}


bool Fx_Is_Water_Surface(Coord const & coord, int land, int & out_ground_z)
{
	Cell const cell = coord.As_Cell();
	if (!Map.In_Radar(cell)) {
		return false;
	}
	int const ground_z = Map.Get_Height_GL(coord);
	out_ground_z = ground_z;
	CellClass const & c = Map[cell];
	if (c.IsUnderBridge && coord.Z >= ground_z + BRIDGE_LEPTON_HEIGHT / 2) {
		return false;
	}
	if (land == LAND_WATER) {
		return true;
	}
	if (land == LAND_NONE || coord.Z - ground_z >= 2 * LEVEL_LEPTON_H) {
		return false;
	}
	if (c.Land_Type() == LAND_WATER || BadlandsFlood::Is_Closed(cell)) {
		return true;
	}
	return GpuTerrain_Water_Depth_At(coord.X, coord.Y) > 0.05f;
}


void Fx_Record_Vfx_Water_Impact(Coord const & coord, int ground_z, int strength, WarheadTypeClass const * warhead, bool from_blast)
{
	if (!VfxDemo::WaterSim || strength <= 0) {
		return;
	}
	if (!Fx_Cell_Visible(coord)) {
		return;
	}

	VfxDemo::WaterImpactDesc desc{};
	desc.WX = static_cast<float>(coord.X);
	desc.WY = static_cast<float>(coord.Y);
	desc.WZ = static_cast<float>(ground_z);
	desc.AllowMerge = true;

	BulletClass const * best_bullet = NULL;
	if (!from_blast) {
		double best_d2 = static_cast<double>(CELL_LEPTON * 3) * static_cast<double>(CELL_LEPTON * 3);
		bool best_exact = false;
		for (int i = 0; i < Bullets.Count(); ++i) {
			BulletClass const * b = Bullets[i];
			if (b == NULL || !b->IsActive || b->IsInLimbo) continue;
			bool const exact = (b->Strength == strength && b->Warhead == warhead);
			if (best_exact && !exact) continue;
			double const dx = static_cast<double>(b->PositionCoord.X - coord.X);
			double const dy = static_cast<double>(b->PositionCoord.Y - coord.Y);
			double const d2 = dx * dx + dy * dy;
			if ((exact && !best_exact && d2 <= best_d2) || d2 < best_d2) {
				best_d2 = d2;
				best_bullet = b;
				best_exact = exact;
			}
		}
	}

	bool const small_arms = Fx_Is_Small_Arms_Warhead(warhead);
	float const tps = static_cast<float>(TICKS_PER_SECOND);

	if (best_bullet != NULL) {
		double const vx = best_bullet->Velocity.X;
		double const vy = best_bullet->Velocity.Y;
		double const vz = best_bullet->Velocity.Z;
		double const spd_tick = std::sqrt(vx * vx + vy * vy + vz * vz);
		if (spd_tick > 1.0) {
			float const fvx = static_cast<float>(vx) * tps;
			float const fvy = static_cast<float>(vy) * tps;
			float const vh = std::hypot(fvx, fvy);
			float const fvz = std::min(static_cast<float>(vz) * tps, -std::max(40.0f, 0.30f * vh));
			desc.VelX = fvx;
			desc.VelY = fvy;
			desc.VelZ = fvz;
			desc.HasVelocity = true;
		} else {
			auto const found = _Tracked.find(best_bullet->ID);
			if (found != _Tracked.end() && found->second.Object == best_bullet) {
				float const fvx = static_cast<float>(found->second.Curr.X - found->second.Prev.X) * tps;
				float const fvy = static_cast<float>(found->second.Curr.Y - found->second.Prev.Y) * tps;
				float const fvz_raw = static_cast<float>(found->second.Curr.Z - found->second.Prev.Z) * tps;
				float const vh = std::hypot(fvx, fvy);
				if (vh > 15.0f || fvz_raw < -15.0f) {
					desc.VelX = fvx;
					desc.VelY = fvy;
					desc.VelZ = std::min(fvz_raw, -std::max(40.0f, 0.30f * vh));
					desc.HasVelocity = true;
				}
			}
			// Instant-hit (Inviso=yes) projectiles (E1/SMECH/BGGY/MMCH 120mm/lasers) zero Velocity on Unlimbo:
			// recover exact oblique entry vector from firer's Center_Coord to the impact point.
			TechnoClass const * const firer = best_bullet->Get_Payback();
			if (!desc.HasVelocity && firer != NULL
				&& firer->IsActive && !firer->IsInLimbo) {
				Coord const firer_c = firer->Center_Coord();
				int const muzzle_lift = (firer->RTTI == RTTI_INFANTRY) ? 44 : 74;
				float const dx = static_cast<float>(coord.X - firer_c.X);
				float const dy = static_cast<float>(coord.Y - firer_c.Y);
				float const dz = static_cast<float>(ground_z - (firer_c.Z + muzzle_lift));
				float const dist3 = std::sqrt(dx * dx + dy * dy + dz * dz);
				if (dist3 > 8.0f) {
					float const speed_lep_s = small_arms ? 1800.0f : 1100.0f;
					desc.VelX = (dx / dist3) * speed_lep_s;
					desc.VelY = (dy / dist3) * speed_lep_s;
					desc.VelZ = std::min((dz / dist3) * speed_lep_s, -speed_lep_s * 0.22f);
					desc.HasVelocity = true;
				}
			}
		}
	} else if (from_blast) {
		// Check for a crashing aircraft impacting water (fly.cpp -> Combat_Lighting -> CombatFX::Blast).
		double best_d2 = static_cast<double>(CELL_LEPTON * 2) * static_cast<double>(CELL_LEPTON * 2);
		AircraftClass const * crash_air = NULL;
		for (int i = 0; i < Aircraft.Count(); ++i) {
			AircraftClass const * a = Aircraft[i];
			if (a == NULL || !a->IsActive || a->IsInLimbo) continue;
			if (!a->IsRocking && a->Strength > 0) continue;
			double const dx = static_cast<double>(a->PositionCoord.X - coord.X);
			double const dy = static_cast<double>(a->PositionCoord.Y - coord.Y);
			double const d2 = dx * dx + dy * dy;
			if (d2 < best_d2) {
				best_d2 = d2;
				crash_air = a;
			}
		}
		if (crash_air != NULL) {
			double const heading = crash_air->PrimaryFacing.Current().As_Radian();
			float const spd = 280.0f;
			desc.VelX = static_cast<float>(std::cos(heading)) * spd;
			desc.VelY = static_cast<float>(-std::sin(heading)) * spd;
			desc.VelZ = -340.0f;
			desc.HasVelocity = true;
			desc.Regime = VfxDemo::WATER_IMP_HEAVY;
			desc.Strength = 1.35f;
			desc.FootprintLep = 68.0f;
			VfxDemo::Record_Water_Impact_Ex(desc);
			return;
		}
	}

	if (!from_blast && warhead == NULL && best_bullet == NULL) {
		// LeapFX::Landed cliff-leap vehicle plunging into water.
		desc.Regime = VfxDemo::WATER_IMP_BLUFF;
		desc.Strength = std::clamp(static_cast<float>(strength) / 70.0f, 0.70f, 1.45f);
		desc.FootprintLep = 54.0f;
		desc.VelX = 0.0f;
		desc.VelY = 0.0f;
		desc.VelZ = -420.0f;
		desc.HasVelocity = true;
		desc.AllowMerge = false;
	} else if (small_arms) {
		desc.Regime = VfxDemo::WATER_IMP_SMALL_ARMS;
		desc.Strength = std::clamp(0.55f + static_cast<float>(strength) * 0.016f, 0.55f, 1.35f);
		desc.AllowMerge = false;
	} else if (Rule != NULL && (warhead == Rule->IonCannonWarhead || warhead == Rule->NukeWarhead)) {
		desc.Regime = VfxDemo::WATER_IMP_HEAVY;
		desc.Strength = 2.05f;
		desc.FootprintLep = 95.0f;
		desc.VelX = 0.0f;
		desc.VelY = 0.0f;
		desc.VelZ = -1200.0f;
		desc.HasVelocity = true;
		desc.AllowMerge = false;
	} else if (strength >= 95 || (from_blast && strength >= 70)
		|| (warhead != NULL && warhead->SpreadFactor >= 6 && strength >= 60)) {
		// Heavy ordnance / 155mm GAARTY (Dmg=150, ARTYHE Spread=6): never throttled or merged into an earlier rocket.
		desc.Regime = VfxDemo::WATER_IMP_HEAVY;
		desc.Strength = std::clamp(1.15f + static_cast<float>(strength) / 220.0f, 1.55f, 2.05f);
		float const spread = (warhead != NULL) ? static_cast<float>(warhead->SpreadFactor) : 5.0f;
		desc.FootprintLep = std::clamp(52.0f + spread * 4.5f, 65.0f, 96.0f);
		desc.AllowMerge = false;
	} else if (strength < 20 && !from_blast) {
		desc.Regime = VfxDemo::WATER_IMP_SMALL_ARMS;
		desc.Strength = std::clamp(0.45f + static_cast<float>(strength) * 0.025f, 0.45f, 0.95f);
		desc.AllowMerge = false;
	} else {
		// Rockets (HVR), tank shells (MMCH 120mm), grenades (E2): each impact gets its own un-merged splash scaled to caliber.
		desc.Regime = VfxDemo::WATER_IMP_ORDNANCE;
		desc.Strength = std::clamp(0.75f + static_cast<float>(strength) / 75.0f, 0.90f, 1.70f);
		desc.AllowMerge = false;
	}

	VfxDemo::Record_Water_Impact_Ex(desc);
}

} // anonymous namespace


void CombatFX::Impact(Coord const & coord, int strength, WarheadTypeClass const * warhead, int land, bool bright)
{
	if (!Fx_Enabled()) return;
	if (!Fx_Cell_Visible(coord)) return;

	int water_ground_z = 0;
	bool const vfx_water_hit = VfxDemo::WaterSim && Fx_Is_Water_Surface(coord, land, water_ground_z);
	if (vfx_water_hit) {
		Fx_Record_Vfx_Water_Impact(coord, water_ground_z, strength, warhead, _InBlast);
	}
	if (!Fx_On_Screen(coord)) return;

	int const tier = Fx_Tier(strength);
	bool const water = (land == LAND_WATER);
	bool const air = (land == LAND_NONE);
	if (VfxDemo::Picture.Biome && !water && !air) VfxDemo::Impact(coord, strength);
	if (VfxDemo::RainSim && strength >= 35) VfxDemo::Record_Rain_Impulse(coord, strength, false);
	bool const emp = (warhead != NULL && warhead->IsEMEffect);
	bool const fire = (warhead != NULL && warhead->IsFire);
	float const ground = static_cast<float>(Map.Get_Height_GL(coord));
	float const floor = air ? static_cast<float>(coord.Z) - 4000.0f : ground;

	if (emp) {
		Fx_Sparks(coord, 2 + tier, 120, 190, 255, 4.5f + 0.7f * tier, 9.0f, 6, floor);
		if (tier >= 1) {
			Fx_Ring(coord, 6.0f, 18.0f + 8.0f * tier, 110, 180, 255, 90, 8);
		}
		return;
	}

	if (water) {
		if (VfxDemo::WaterSim && GpuTerrain_World_View_Active()) {
			return;
		}
		for (int i = 0; i < 4 + 3 * tier; i++) {
			float const ang = Fx_Rand_Float(0.0f, 6.2831853f);
			float const sp = (2.0f + tier) * Fx_Rand_Float(0.3f, 1.0f);
			FxParticle & p = Fx_Alloc(FX_DROP, static_cast<float>(coord.X), static_cast<float>(coord.Y), ground + 4.0f);
			p.VX = std::cos(ang) * sp;
			p.VY = std::sin(ang) * sp;
			p.VZ = (14.0f + 4.0f * tier) * Fx_Rand_Float(0.6f, 1.1f);
			p.Gravity = -2.2f;
			p.Drag = 0.96f;
			p.Floor = ground;
			p.Life = static_cast<int16_t>(16 + 2 * tier);
			Fx_Color(p, 205, 228, 255, 190);
		}
		Fx_Ring(coord, 4.0f, 14.0f + 8.0f * tier, 170, 210, 245, 80, 14 + 2 * tier);
		for (int i = 0; i < 1 + tier / 2; i++) {
			FxParticle & m = Fx_Alloc(FX_DUST, static_cast<float>(coord.X), static_cast<float>(coord.Y), ground + 6.0f);
			m.VZ = 1.2f;
			m.ZDrag = 0.92f;
			m.WindGain = 0.3f;
			m.R0 = 3.0f;
			m.R1 = 8.0f + 3.0f * tier;
			m.Life = 20;
			Fx_Color(m, 225, 238, 248, 70);
		}
		return;
	}

	// Short warm flash where no dynamic light already marks the hit.
	if (!bright && tier >= 1) {
		Fx_Glow(coord, 6.0f + 3.0f * tier, 9.0f + 4.0f * tier, 255, 200, 120, 170, 3, 6.0f);
	}

	Fx_Sparks(coord, SPARKS_PER_TIER[tier] + (fire ? 1 : 0), 255, fire ? 140 : 185, fire ? 40 : 80,
		3.8f + 1.0f * tier, 9.0f + 2.0f * tier, fire ? 10 : 6, floor);

	if (!air) {
		bool const snow = (Scen != NULL && Scen->Theater == THEATER_SNOW);
		Fx_Dust(coord, DUST_PER_TIER[tier], tier, snow ? 214 : 160, snow ? 224 : 140, snow ? 236 : 108, 58 + 10 * tier);
		if (tier >= 2) {
			bool const big = (tier == 3);
			Fx_Ring(coord, 6.0f, big ? 40.0f : 24.0f, 255, 225, 180, big ? 120 : 70, big ? 8 : 6);
		}
	}

	int smoke = SMOKE_PER_TIER[tier] + (fire && tier > 0 ? 1 : 0);
	if (air) smoke = std::min(smoke, 1);
	for (int i = 0; i < smoke; i++) {
		// A column: puffs leave one after another and rise a little faster each.
		Fx_Smoke(coord, 4.0f + tier, 10.0f + 3.0f * tier, fire ? 52 : 46, 95 + 10 * tier,
			(4 + tier) * TICKS_PER_SECOND / 2 + 30, 3.0f + 0.4f * i, i * 3, 10.0f, fire);
	}
}


void CombatFX::Blast(Coord const & coord, int damage, WarheadTypeClass const * warhead)
{
	if (!Fx_Enabled()) return;
	Cell const cell = coord.As_Cell();
	if (!Map.In_Radar(cell)) return;
	int land = Map[cell].Land_Type();
	if (coord.Z - Map.Get_Height_GL(coord) >= 2 * LEVEL_LEPTON_H) {
		land = LAND_NONE;
	}
	bool const prev_blast = _InBlast;
	_InBlast = true;
	Impact(coord, std::max(damage, 25), warhead, land, warhead != NULL && warhead->IsBright);
	_InBlast = prev_blast;
}


void CombatFX::Crash(Coord const & coord, float heading, float power)
{
	if (!Fx_Enabled()) return;
	if (!Fx_On_Screen(coord) || !Fx_Cell_Visible(coord)) return;

	float const ground = static_cast<float>(Map.Get_Height_GL(coord));
	int const count = static_cast<int>(14.0f * power);
	for (int i = 0; i < count; i++) {
		float const ang = -heading + Fx_Rand_Float(-0.8f, 0.8f);
		float const speed = Fx_Rand_Float(16.0f, 42.0f) * power;
		FxParticle & p = Fx_Alloc(FX_SPARK, static_cast<float>(coord.X) + std::cos(ang) * 30.0f,
			static_cast<float>(coord.Y) + std::sin(ang) * 30.0f, ground + 8.0f);
		p.VX = std::cos(ang) * speed;
		p.VY = std::sin(ang) * speed;
		p.VZ = Fx_Rand_Float(8.0f, 20.0f);
		p.Gravity = -1.8f;
		p.Drag = 0.93f;
		p.Floor = ground;
		p.Life = static_cast<int16_t>(8 + Fx_Rand_Int(0, 5));
		int const tone = Fx_Rand_Int(-25, 10);
		Fx_Color(p, 255, 190 + tone, 96 + tone, 230);
	}
}


void CombatFX::Render(Surface & composite, Rect const & tactical_rect)
{
	/*
	 * GPU world view: tactical.cpp does not call the ground marks, the soft puffs, the ion blast
	 * distortion or the Classic spot lights on the frames the GPU draws the world. Each of them
	 * records its GPU shapes when called on such a frame (once per frame, whoever calls), so they
	 * are called from here, which runs on every rendered frame. Their GPU lists are drawn in the
	 * CPU's order (marks and blasts before the sprites, puffs over them, CombatFX after the puffs).
	 */
	if (GpuSprite_Skip_Cpu && &composite == CompositeSurface && GpuPost_Fx_Recording()) {
		Surface * const saved_logical = LogicalSurface;
		LogicalSurface = &composite;	// As in tactical.cpp's foreground pass, where they are drawn.
		GroundMarkSystem::Render_Ground_Marks(tactical_rect);
		IonBlastClass::Draw_All();
		GroundMarkSystem::Render_Particles(tactical_rect);
		LogicalSurface = saved_logical;
	}

	// GPU world view combat effects layer (shaderfx.h): beams, flashes, tracers, smoke, ... .
	ShaderFX::Render();
	DamageFX::Render();
	HitSparks::Render();
	RollerFX::Render();
	CliffFX::Render();
	IceFX::Render();

	if (!Fx_Enabled()) {
		_LastFrame = Frame;
		return;
	}

	/*
	 * Advance to the current game frame. A jump backwards or a long gap (new scenario,
	 * load) starts afresh; catching up is capped so a stall cannot cost a burst of work.
	 */
	if (_LastFrame < 0 || Frame < _LastFrame || Frame - _LastFrame > 30) {
		if (_LastFrame >= 0) {
			Clear();
		}
		_LastFrame = Frame;
		Fx_Track_Bullets(false);
	} else if (Frame != _LastFrame) {
		int const steps = std::min(Frame - _LastFrame, 3);
		_LastFrame = Frame;
		Fx_Update_Wind();
		for (int s = 0; s < steps; s++) {
			for (int i = 0; i < POOL_MAX; i++) {
				if (_Pool[i].Active) Fx_Advance(_Pool[i]);
			}
		}
		Fx_Track_Bullets(true);
		Fx_Damage_Emitters();
	}

	if (composite.Bytes_Per_Pixel() != 2) return;
	if (_Live <= 0 && Bullets.Count() == 0) return;
	/*
	 * GPU world view: the composite holds no world to blend into, so the same shapes go to the
	 * GPU (gpupost.h GpuPost_Fx_*) in the same order: the particles into the world target over
	 * the sprites (graded with the world), the projectile glows onto the scene after the weather
	 * (never graded). Only the drawing differs; the pool and its random numbers are untouched.
	 */
	bool const gpu = GpuSprite_Skip_Cpu && &composite == CompositeSurface;
	if (gpu && !GpuPost_Fx_Recording()) return;

	Rect const clip = Intersect(tactical_rect, composite.Get_Rect());
	if (!clip.Is_Valid()) return;

	if (!_FalloffReady) {
		Fx_Build_Falloff();
	}

	void * base = NULL;
	if (!gpu) {
		CompositeDirtyKnownLockScope known_lock;
		base = composite.Lock();
		if (base == NULL) return;
	}

	FxTarget tgt;
	tgt.Surf = &composite;
	tgt.Base = static_cast<char *>(base);
	tgt.Pitch = composite.Stride();
	tgt.Clip = clip;
	tgt.Gpu = gpu;
	tgt.List = GPU_FX_WORLD;
	tgt.OriginX = tactical_rect.X;
	tgt.OriginY = tactical_rect.Y;

	float const a = std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	int budget = FX_PIXEL_BUDGET;

	/*
	 * Oldest first within each pass: ground rings and dust, then smoke, then the additive
	 * flashes and sparks on top, then projectile glows.
	 */
	for (int pass = 0; pass < 3; pass++) {
		for (int k = 0; k < POOL_MAX; k++) {
			FxParticle const & p = _Pool[(_Head + k) % POOL_MAX];
			if (!p.Active || p.Delay > 0) continue;
			int const want = (p.Kind == FX_RING || p.Kind == FX_DUST) ? 0 : (p.Kind == FX_SMOKE ? 1 : 2);
			if (want != pass) continue;
			{
				// Stable look per particle for the GPU combat effects layer (render-side hash of the slot).
				int const slot = (_Head + k) % POOL_MAX;
				float const life_t = std::clamp(static_cast<float>(p.Age) / static_cast<float>(std::max<int16_t>(1, p.Life)), 0.0f, 1.0f);
				_DrawSeed = ShaderFX::Hash(static_cast<unsigned>(slot), static_cast<unsigned>(p.Life) * 977u + static_cast<unsigned>(p.Cr));
				_DrawAge = life_t;
				_DrawWarm = (p.Kind == FX_SMOKE && p.Cr > p.Cb + 4) ? ShaderFxLook::Impact::FIRE_SMOKE_WARM * (1.0f - life_t) : 0.0f;
				if (gpu && p.Kind == FX_SMOKE) {
					// A live explosion fireball warms the underside of the smoke round it.
					_DrawWarm = std::max(_DrawWarm, ShaderFX::Blast_Warmth(Coord(static_cast<int>(p.X), static_cast<int>(p.Y), static_cast<int>(p.Z))));
				}
			}
			Fx_Draw_Particle(tgt, p, a, tactical_rect, budget);
		}
	}
	{
		VideoUiScope tracers;	// The projectile glows are drawn inside an interface scope (weather_audit.md section 9).
		tgt.List = GPU_FX_LIGHT;
		Fx_Draw_Projectiles(tgt, a, tactical_rect);
	}

	if (!gpu) {
		composite.Unlock();
	}
}


void CombatFX::Clear(void)
{
	std::memset(_Pool, 0, sizeof(_Pool));
	ShaderFX::Clear();
	HitSparks::Clear();
	RollerFX::Clear();
	_Head = 0;
	_Live = 0;
	_Tracked.clear();
	_Rng = 0x6D2B79F5u;
	_LastFrame = -1;
	_InBlast = false;
}


int CombatFX::Live_Count(void)
{
	return(_Live);
}


int CombatFX::Take_Dropped_Count(void)
{
	int const n = _Dropped;
	_Dropped = 0;
	return(n);
}
