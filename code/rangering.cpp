/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "rangering.h"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "_map.h"
#include "_xmouse.h"
#include "_rect.h"
#include "_rules.h"
#include "_tactica.h"
#include "building.h"
#include "builtype.h"
#include "bullettype.h"
#include "cell.h"
#include "combat.h"
#include "coord.h"
#include "globals.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "house.h"
#include "mouse.h"
#include "object.h"
#include "observerview.h"
#include "observerzoom.h"
#include "suprtype.h"
#include "warhead.h"
#include "rect.h"
#include "renderinterp.h"
#include "rules.h"
#include "scanwave.h"
#include "scenario.h"
#include "scheme.h"
#include "shaderfx.h"
#include "super.h"
#include "tactical.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unitind.h"
#include "unittype.h"
#include "weapon.h"


namespace {

/*
 * Reach. Every ring is RR_N samples round the unit, evenly spaced in angle. A ring's radius at
 * each sample is worked out for the height of the ground there (see Max_Reach and Min_Reach),
 * so it is a true circle only on level ground. The rings are rebuilt when their unit has moved
 * RR_MOVE_LEPTONS (a sixteenth of a cell), and the shroud test is repeated every
 * RR_SHROUD_FRAMES game frames. At most RR_MAX_UNITS units are shown; selected qualifying units
 * past that (in selection order) get no ring.
 */
int const RR_N = 128;
int const RR_MAX_UNITS = 32;
int const RR_MOVE_LEPTONS = 16;
int const RR_SHROUD_FRAMES = 6;
int const RR_ROW = 4;							// Tint rows, in pixels, as the build grid's GPU fill.
int const RR_HATCH_EVERY = 3;					// The dead zone's hatch: one thin line every third row.
float const RR_EPS = 6.0f;						// Leptons: "inside another unit's reach" must be clearly inside.
float const RR_DUPLICATE = 24.0f;				// Leptons: two units this close show one ring.
float const RR_TWO_PI = 6.28318530718f;

/*
 * Look. Quiet next to the King of the Hill zone (gamemode.cpp: edge 0.95 at 1 px, fill 0.22):
 * thin lines, the player's colour (lightened a third toward white for the lines, as the zone's
 * edge is), low opacity, no pulse. Alphas are at full fade-in.
 */
float const RR_FADE_SECONDS = 0.15f;
float const RR_MAX_HALF_WIDTH = 0.75f;			// Pixels.
float const RR_MIN_HALF_WIDTH = 0.60f;
float const RR_MAX_ALPHA = 0.42f;
float const RR_MIN_ALPHA = 0.30f;
float const RR_GROUP_MAX_ALPHA = 0.46f;			// The group's one outline.
float const RR_GROUP_MIN_ALPHA = 0.30f;			// Where the group's fire is excluded.
float const RR_BAND_ALPHA = 0.035f;				// The tint between the rings.
float const RR_DEAD_HATCH_ALPHA = 0.10f;		// The dead zone's hatch lines.
float const RR_PREVIEW_SCALE = 0.85f;			// A deploy preview is drawn a little lighter.
float const RR_DASH_ON = 9.0f;					// Pixels.
float const RR_DASH_OFF = 7.0f;
float const RR_LIGHTEN = 0.34f;					// Share of white in the line colour.

struct Rgb { float R; float G; float B; };

struct Entry {
	void const * Key = nullptr;
	bool Active = false;
	bool Was = false;				// Active last frame.
	int Kind = 0;					// RR_KIND_ARTILLERY or RR_KIND_EMPULSE.
	int Radius = 0;					// RR_KIND_EMPULSE: the cannon's range in leptons, the same in every direction.
	bool Preview = false;			// A vehicle that has to deploy and has not: dashed, untinted.
	bool Dash = false;				// RR_KIND_PLACE: drawn dashed.
	int Style = 0;					// RR_KIND_PLACE: 0 house colour, 1 amber, 2 orange, 3 sky blue.
	float Strength = 1.0f;			// RR_KIND_PLACE: share of the usual ring opacity.
	bool HasMin = false;
	float Alpha = 0.0f;
	float FillAlpha = 0.0f;
	int CX = 0;						// The unit's centre, leptons, when the rings were built.
	int CY = 0;
	int CZ = 0;
	int CGZ = 0;					// ...the ground's height there...
	float CAX = 0.0f;				// ...and where that is, absolute map pixels.
	float CAY = 0.0f;
	bool CVis = false;
	int BuiltFrame = -1;
	int ShroudFrame = -1;
	float PeakMax = 0.0f;
	WeaponTypeClass const * Weapon = nullptr;
	float RMax[RR_N];
	float RMin[RR_N];
	int OWX[RR_N]; int OWY[RR_N]; int OWZ[RR_N];
	int IWX[RR_N]; int IWY[RR_N]; int IWZ[RR_N];
	float OAX[RR_N]; float OAY[RR_N];
	float IAX[RR_N]; float IAY[RR_N];
	bool Fine = false;				// Placed for a zoomed view: to the part of a map pixel.
	unsigned char OVis[RR_N];
	unsigned char IVis[RR_N];
	unsigned char OMask[RR_N];
	unsigned char IMask[RR_N];
};

std::vector<Entry> _Entries;
bool _MaskDirty = true;
int _LastActive = 0;
bool _HaveTime = false;
std::chrono::steady_clock::time_point _LastTime;
float _Cos[RR_N];
float _Sin[RR_N];
bool _TrigReady = false;

struct WeaponInfo {
	int Range;
	int Min;
	bool Arc;
	int Speed;
	double Gravity;
};

int const RR_KIND_ARTILLERY = 0;
int const RR_KIND_EMPULSE = 1;
int const RR_KIND_SENSOR = 2;					// A sensor array's detection radius; never grouped, never tinted.
int const RR_KIND_PLACE = 3;					// A defense's reach while it is carried for placement; never grouped, never tinted.
int const RR_PLACE_SLOTS = 8;
float const RR_PLACE_HUE_SHARE = 0.4f;			// Share of the style's colour in a placement ring.
float const RR_PLACE_FAINT = 0.5f;				// Strength of a ring for something not buildable yet, or on a tower the cursor is not over.
float const RR_EM_FILL_ALPHA = 0.045f;			// The tint inside the EM pulse range while a target is being chosen.
float const RR_EM_CURSOR_ALPHA = 0.26f;			// The pulse's area of effect at the cursor.
float const RR_EM_CURSOR_HALF_WIDTH = 0.60f;
int const RR_EM_CURSOR_N = 48;

struct Pick {
	WeaponTypeClass const * Weapon;
	bool Preview;
	int Kind;
	int Radius;
	int CX;				// RR_KIND_EMPULSE, RR_KIND_PLACE: the centre, in leptons.
	int CY;
	void const * Key;	// RR_KIND_PLACE: the entry's identity.
	bool Flat;			// RR_KIND_PLACE: one circle of Radius leptons (the pulse cannon) rather than weapon geometry.
	bool Dash;
	int Style;
	float Strength;
};

struct P2 { float X; float Y; };


WeaponInfo Info_Of(WeaponTypeClass const * weapon)
{
	WeaponInfo info;
	info.Range = (int)weapon->Range;
	info.Min = (int)weapon->MinimumRange;
	info.Arc = (weapon->Bullet != NULL && weapon->Bullet->IsArcing);
	info.Speed = (int)weapon->MaxSpeed;
	info.Gravity = (weapon->Bullet != NULL && weapon->Bullet->IsFloater) ? Get_Floater_Gravity() : (double)Rule->Gravity;
	return(info);
}


/*
 * The farthest horizontal distance, in leptons, at which a target standing dz leptons above
 * (negative: below) the unit can be fired on. This is TechnoTypeClass::In_Range (techtype.cpp)
 * solved for the distance:
 *   a lobbed weapon (arcing projectile) has no range test at all there, only the question of
 *   whether the shot can reach (Is_Projectile_Trajectory_Valid, using the speed
 *   WeaponTypeClass::Init_Max_Speed derived from the Range and gravity). The reach comes out of
 *   the same formula's discriminant and is checked against the function itself;
 *   any other weapon is held to its Range less a third of a cell, measured in three dimensions,
 *   and cannot hit a target higher above it than the horizontal distance to it.
 * Extra reach the simulation allows against a building (half its size) is not included: the
 * ring is for units.
 */
float Max_Reach(WeaponInfo const & w, int dz)
{
	if (w.Range <= 0) {
		return(0.0f);
	}
	if (w.Arc) {
		double const v = (double)w.Speed;
		double const g = w.Gravity;
		if (v <= 0.0 || g <= 0.0) {
			return(0.0f);
		}
		double const d0 = v * v * v * v - 2.0 * v * v * (double)dz * g;
		if (d0 <= 0.0) {
			return(0.0f);
		}
		int candidate = (int)(std::sqrt(d0) / g);
		for (int step = 0; step < 48 && candidate > 0; step++) {
			if (Is_Projectile_Trajectory_Valid(w.Speed, candidate, dz, w.Gravity)) {
				/*
				**	The shell could physically arrive this far (about 1.2 x Range on level
				**	ground), but units only engage out to the weapon's rules Range, and the
				**	user found the longer ring inaccurate in play (2026-11-15). The ring is
				**	therefore never drawn past the rules Range.
				*/
				return((float)std::min(candidate, w.Range));
			}
			candidate -= std::max(1, candidate / 32);
		}
		return(0.0f);
	}
	double const range = (double)(w.Range - CELL_LEPTON / 3);
	double const rise = (double)dz;
	if (range <= 0.0 || std::fabs(rise) >= range) {
		return(0.0f);
	}
	double const reach = std::sqrt(range * range - rise * rise);
	if (rise > 0.0 && reach <= rise) {
		return(0.0f);
	}
	return((float)reach);
}


// The shortest horizontal distance a target dz leptons above the unit can be fired on: the
// simulation refuses targets whose three dimensional distance is under the minimum range.
float Min_Reach(WeaponInfo const & w, int dz)
{
	double const m = (double)w.Min;
	double const rise = (double)dz;
	return((float)(m > std::fabs(rise) ? std::sqrt(m * m - rise * rise) : 0.0));
}


bool Ground_Height(int x, int y, int & z)
{
	if (x < 0 || y < 0) {
		return(false);
	}
	Cell const cell((short)(x / CELL_LEPTON_W), (short)(y / CELL_LEPTON_H));
	if (!Map.In_Radar(cell)) {
		return(false);
	}
	CellClass * cellptr = &Map[cell];
	if (!Map.In_Local_Radar(cellptr)) {
		return(false);
	}
	z = (int)cellptr->Get_Height(Point2D(x % CELL_LEPTON_W, y % CELL_LEPTON_H));
	return(true);
}


WeaponTypeClass const * Weapon_Of_Type(TechnoTypeClass const * type, bool elite)
{
	WeaponTypeClass const * weapon = NULL;
	if (elite) {
		WeaponDataStruct const * data = type->Get_Weapon(2);
		weapon = (data != NULL) ? data->Weapon : NULL;
	}
	if (weapon == NULL) {
		WeaponDataStruct const * data = type->Get_Weapon(0);
		weapon = (data != NULL) ? data->Weapon : NULL;
	}
	return(weapon);
}


/*
 * Which selected objects get rings, decided from the rules data the simulation itself reads:
 *   a vehicle whose type must deploy to fire (UnitTypeClass::IsDeployToFire, "DeployToFire=")
 *   qualifies undeployed, as a preview of the weapon of the structure it deploys into
 *   (DeploysInto, Get_Weapon: the weapon the simulation will fire once it has deployed);
 *   that structure itself qualifies once deployed (its type's UndeploysInto is a deploy to
 *   fire vehicle), with its own weapon;
 *   a vehicle that merely has a weapon with a minimum range (Hover MLRS, Reaper) gets no ring:
 *   the user ruled them out (2026-11-15).
 * Buildings that are not the deployed form of such a vehicle (a garrisoned tower with a minimum
 * range, say) are not units and get no ring. The EM pulse cannon is a separate kind (Qualify_Em).
 */
bool Qualify(ObjectClass * object, Pick & pick)
{
	if (object->RTTI == RTTI_UNIT) {
		UnitClass * unit = (UnitClass *)object;
		if (unit->Class == NULL) {
			return(false);
		}
		if (unit->Class->IsDeployToFire) {
			WeaponTypeClass const * weapon = NULL;
			if (unit->Class->DeploysInto != NULL) {
				weapon = Weapon_Of_Type(unit->Class->DeploysInto, unit->Veterancy.Is_Elite());
			}
			if (weapon == NULL) {
				WeaponDataStruct const * data = unit->Get_Class_Weapon_Data(0);
				weapon = (data != NULL) ? data->Weapon : NULL;
			}
			if (weapon == NULL || weapon->Bullet == NULL || weapon->Range <= 0) {
				return(false);
			}
			pick.Weapon = weapon;
			pick.Preview = true;
			return(true);
		}
		/*
		**	Vehicles that merely have a minimum range but do not deploy to fire (Hover MLRS,
		**	Reaper) get no rings: the user ruled them out (2026-11-15). Rings are for deploy
		**	to fire artillery only.
		*/
		return(false);
	}
	if (object->RTTI == RTTI_BUILDING) {
		BuildingClass * building = (BuildingClass *)object;
		if (building->Class == NULL || building->Class->UndeploysInto == NULL || !building->Class->UndeploysInto->IsDeployToFire) {
			return(false);
		}
		WeaponDataStruct const * data = building->Get_Class_Weapon_Data(0);
		WeaponTypeClass const * weapon = (data != NULL) ? data->Weapon : NULL;
		if (weapon == NULL || weapon->Bullet == NULL || weapon->Range <= 0) {
			return(false);
		}
		pick.Weapon = weapon;
		pick.Preview = false;
		return(true);
	}
	return(false);
}


void Ready_Trig(void)
{
	if (_TrigReady) {
		return;
	}
	for (int k = 0; k < RR_N; k++) {
		float const angle = RR_TWO_PI * (float)k / (float)RR_N;
		_Cos[k] = std::cos(angle);
		_Sin[k] = std::sin(angle);
	}
	_TrigReady = true;
}


bool Shrouded_At(int x, int y, int z)
{
	return(Map.Is_Shrouded_Apparent(Coord(x, y, z)));
}


// Does the view show parts of a map pixel?
bool Fine_Places(void)
{
	return(Camera_Buffer_Zoom() > 1.001f);
}


// Where a point is drawn, absolute map pixels; with the part of a pixel in a zoomed view, as the models have it.
P2 Drawn_Pixel(int x, int y, int z)
{
	Coord const coord(x, y, z);
	Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(coord);
	float rest_x = 0.0f;
	float rest_y = 0.0f;
	RenderInterp::Draw_Rest(coord, 0.0f, rest_x, rest_y);
	return(P2{ (float)pixel.X + rest_x, (float)pixel.Y + rest_y });
}


void Place_Rings(Entry & e)
{
	e.Fine = Fine_Places();
	P2 const centre = Drawn_Pixel(e.CX, e.CY, e.CGZ);
	e.CAX = centre.X;
	e.CAY = centre.Y;
	for (int k = 0; k < RR_N; k++) {
		P2 const outer = Drawn_Pixel(e.OWX[k], e.OWY[k], e.OWZ[k]);
		e.OAX[k] = outer.X;
		e.OAY[k] = outer.Y;
		if (e.HasMin) {
			P2 const inner = Drawn_Pixel(e.IWX[k], e.IWY[k], e.IWZ[k]);
			e.IAX[k] = inner.X;
			e.IAY[k] = inner.Y;
		}
	}
}


/*
 * Works the rings out for a unit standing at centre. For each sample the ground height at the
 * point is read, the reach for that height worked out, and the point moved there; done twice,
 * since the height depends on where the point lands. A sample outside the playable map, under
 * the shroud, or that the weapon cannot reach at that height is left out (OVis / IVis 0).
 */
void Build_Geometry(Entry & e, Pick const & pick, Coord const & centre)
{
	Ready_Trig();
	WeaponInfo const info = Info_Of(pick.Weapon);
	e.Weapon = pick.Weapon;
	e.Kind = RR_KIND_ARTILLERY;
	e.Radius = 0;
	e.Preview = pick.Preview;
	e.HasMin = (info.Min > 0);
	e.CX = centre.X;
	e.CY = centre.Y;
	e.CZ = centre.Z;
	e.BuiltFrame = Frame;
	e.ShroudFrame = Frame;
	e.PeakMax = 0.0f;

	int cz = 0;
	if (!Ground_Height(e.CX, e.CY, cz)) {
		cz = e.CZ;
	}
	e.CGZ = cz;
	e.CVis = !Shrouded_At(e.CX, e.CY, cz);

	for (int k = 0; k < RR_N; k++) {
		float const c = _Cos[k];
		float const s = _Sin[k];

		float r = Max_Reach(info, 0);
		bool ok = true;
		int gz = e.CZ;
		int x = e.CX;
		int y = e.CY;
		for (int pass = 0; pass < 2; pass++) {
			x = e.CX + (int)std::lround(c * r);
			y = e.CY + (int)std::lround(s * r);
			if (!Ground_Height(x, y, gz)) {
				ok = false;
				break;
			}
			r = Max_Reach(info, gz - e.CZ);
		}
		if (ok) {
			x = e.CX + (int)std::lround(c * r);
			y = e.CY + (int)std::lround(s * r);
			ok = Ground_Height(x, y, gz);
		}
		e.RMax[k] = r;
		e.PeakMax = std::max(e.PeakMax, r);
		e.OWX[k] = x;
		e.OWY[k] = y;
		e.OWZ[k] = gz;
		e.OVis[k] = (ok && r >= 1.0f && !Shrouded_At(x, y, gz)) ? 1 : 0;

		if (e.HasMin) {
			float rm = Min_Reach(info, 0);
			bool iok = true;
			int iz = e.CZ;
			int ix = e.CX;
			int iy = e.CY;
			for (int pass = 0; pass < 2; pass++) {
				ix = e.CX + (int)std::lround(c * rm);
				iy = e.CY + (int)std::lround(s * rm);
				if (!Ground_Height(ix, iy, iz)) {
					iok = false;
					break;
				}
				rm = Min_Reach(info, iz - e.CZ);
			}
			if (iok) {
				ix = e.CX + (int)std::lround(c * rm);
				iy = e.CY + (int)std::lround(s * rm);
				iok = Ground_Height(ix, iy, iz);
			}
			rm = std::min(rm, r);
			e.RMin[k] = rm;
			e.IWX[k] = ix;
			e.IWY[k] = iy;
			e.IWZ[k] = iz;
			e.IVis[k] = (iok && rm >= 1.0f && !Shrouded_At(ix, iy, iz)) ? 1 : 0;
		} else {
			e.RMin[k] = 0.0f;
			e.IVis[k] = 0;
		}
		e.OMask[k] = 1;
		e.IMask[k] = 1;
	}
	Place_Rings(e);
}


/*
 * An EM pulse cannon's range: one circle of pick.Radius leptons round the centre of the
 * cannon's position cell. The distance is flat (the simulation's test, SuperWeaponTypeClass::
 * What_Action in suprtype.cpp, compares cell offsets and ignores height), so the radius is
 * the same in every direction; only the drawn points follow the ground. No minimum range.
 */
void Build_Em_Geometry(Entry & e, Pick const & pick)
{
	Ready_Trig();
	e.Kind = pick.Kind;
	e.Weapon = pick.Weapon;
	e.Preview = pick.Preview;
	e.HasMin = false;
	e.Radius = pick.Radius;
	e.CX = pick.CX;
	e.CY = pick.CY;
	e.BuiltFrame = Frame;
	e.ShroudFrame = Frame;
	e.PeakMax = (float)pick.Radius;

	int cz = 0;
	if (!Ground_Height(e.CX, e.CY, cz)) {
		cz = 0;
	}
	e.CZ = cz;
	e.CGZ = cz;
	e.CVis = !Shrouded_At(e.CX, e.CY, cz);
	for (int k = 0; k < RR_N; k++) {
		int const x = e.CX + (int)std::lround(_Cos[k] * (float)e.Radius);
		int const y = e.CY + (int)std::lround(_Sin[k] * (float)e.Radius);
		int gz = 0;
		bool const ok = Ground_Height(x, y, gz);
		e.RMax[k] = (float)e.Radius;
		e.RMin[k] = 0.0f;
		e.OWX[k] = x;
		e.OWY[k] = y;
		e.OWZ[k] = gz;
		e.OVis[k] = (ok && !Shrouded_At(x, y, gz)) ? 1 : 0;
		e.IVis[k] = 0;
		e.OMask[k] = 1;
		e.IMask[k] = 1;
	}
	Place_Rings(e);
}


// The same rings, the shroud looked at again (the ground has not changed).
void Refresh_Shroud(Entry & e)
{
	e.ShroudFrame = Frame;
	e.CVis = !Shrouded_At(e.CX, e.CY, e.CZ);
	for (int k = 0; k < RR_N; k++) {
		if (e.OVis[k] && Shrouded_At(e.OWX[k], e.OWY[k], e.OWZ[k])) {
			e.OVis[k] = 0;
		}
		if (e.HasMin && e.IVis[k] && Shrouded_At(e.IWX[k], e.IWY[k], e.IWZ[k])) {
			e.IVis[k] = 0;
		}
	}
}


// Angle of (x, y) in radians, within about 0.0002 of std::atan2: the sample lookups below
// interpolate between samples 0.05 rad apart, so this is far finer than they need.
float Fast_Atan2(float y, float x)
{
	float const ax = std::fabs(x);
	float const ay = std::fabs(y);
	float const mx = std::max(ax, ay);
	if (mx <= 0.0f) {
		return(0.0f);
	}
	float const a = std::min(ax, ay) / mx;
	float const s = a * a;
	float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
	if (ay > ax) {
		r = 1.57079637f - r;
	}
	if (x < 0.0f) {
		r = 3.14159274f - r;
	}
	return((y < 0.0f) ? -r : r);
}


/*
 * Is the point strictly inside what unit b can fire on (outside its minimum range and inside
 * its maximum, by more than RR_EPS leptons)? Used to keep a group's outline to the edge of the
 * ground at least one unit covers.
 */
bool Covered_By(Entry const & b, int px, int py)
{
	float const dx = (float)(px - b.CX);
	float const dy = (float)(py - b.CY);
	float const d2 = dx * dx + dy * dy;
	float const peak = b.PeakMax + RR_EPS;
	if (d2 >= peak * peak) {
		return(false);
	}
	float const d = std::sqrt(d2);
	float angle = Fast_Atan2(dy, dx);
	if (angle < 0.0f) {
		angle += RR_TWO_PI;
	}
	float const f = angle * ((float)RR_N / RR_TWO_PI);
	int const k0 = ((int)f) % RR_N;
	int const k1 = (k0 + 1) % RR_N;
	float const t = f - std::floor(f);
	float const rmax = b.RMax[k0] + (b.RMax[k1] - b.RMax[k0]) * t;
	if (d >= rmax - RR_EPS) {
		return(false);
	}
	if (b.HasMin) {
		float const rmin = b.RMin[k0] + (b.RMin[k1] - b.RMin[k0]) * t;
		if (d <= rmin + RR_EPS) {
			return(false);
		}
	}
	return(true);
}


/*
 * A group's outline: the edge of the union of what its units can fire on. A sample on a unit's
 * outer ring (or inner ring) stays only where no other unit's firing area strictly covers it;
 * so the outer outline is the edge of the combined reach, and an inner ring survives only
 * where every other unit also leaves the ground unreachable, which is the combined dead zone.
 * Two units on the same spot show one ring (the later one is dropped).
 */
void Compute_Masks(void)
{
	_MaskDirty = false;
	for (size_t a = 0; a < _Entries.size(); a++) {
		Entry & ea = _Entries[a];
		if (!ea.Active) {
			continue;
		}
		bool duplicate = false;
		for (size_t b = 0; b < a && !duplicate; b++) {
			Entry const & eb = _Entries[b];
			if (!eb.Active || eb.Kind != ea.Kind) {
				continue;
			}
			float const dx = (float)(ea.CX - eb.CX);
			float const dy = (float)(ea.CY - eb.CY);
			if (dx * dx + dy * dy < RR_DUPLICATE * RR_DUPLICATE && std::fabs(ea.PeakMax - eb.PeakMax) < RR_DUPLICATE) {
				duplicate = true;
			}
		}
		for (int k = 0; k < RR_N; k++) {
			bool outer_in = duplicate;
			bool inner_in = duplicate;
			for (size_t b = 0; b < _Entries.size() && !(outer_in && (inner_in || !ea.HasMin)); b++) {
				if (b == a || !_Entries[b].Active || _Entries[b].Kind != ea.Kind) {
					continue;
				}
				Entry const & eb = _Entries[b];
				if (!outer_in && ea.OVis[k] && Covered_By(eb, ea.OWX[k], ea.OWY[k])) {
					outer_in = true;
				}
				if (!inner_in && ea.HasMin && ea.IVis[k] && Covered_By(eb, ea.IWX[k], ea.IWY[k])) {
					inner_in = true;
				}
			}
			ea.OMask[k] = outer_in ? 0 : 1;
			ea.IMask[k] = inner_in ? 0 : 1;
		}
	}
}


// ---- Drawing ----------------------------------------------------------------------------------

struct View {
	float W;
	float H;
	float ScrollX;
	float ScrollY;
};


inline void Line_To_Gpu(View const & view, float x0, float y0, float x1, float y1, float half, Rgb const & rgb, float alpha)
{
	if (alpha <= 0.002f) {
		return;
	}
	if ((x0 < -4.0f && x1 < -4.0f) || (y0 < -4.0f && y1 < -4.0f) || (x0 > view.W + 4.0f && x1 > view.W + 4.0f) || (y0 > view.H + 4.0f && y1 > view.H + 4.0f)) {
		return;
	}
	// Drawn after the zoom, in display pixels, under the units' own indicators, which are recorded later in the frame.
	UnitInd_Line(x0, y0, x1, y1, UnitInd_Is_Zoomed() ? half * UnitInd_Scale() : half, rgb.R, rgb.G, rgb.B, alpha);
}


// A run of samples a[k] (every stride-th) as thin lines; dashed when the unit is only a preview.
// A segment is drawn only where both its ends are shown, so a ring breaks at the shroud.
void Stroke_Ring(View const & view, float const * ax, float const * ay, unsigned char const * vis, unsigned char const * mask, bool use_mask, int stride, bool dashed, float half, Rgb const & rgb, float alpha)
{
	float phase = 0.0f;
	for (int k = 0; k < RR_N; k += stride) {
		int const j = (k + stride) % RR_N;
		bool const shown = vis[k] && vis[j] && (!use_mask || (mask[k] && mask[j]));
		if (!shown) {
			phase = 0.0f;
			continue;
		}
		float const x0 = ax[k] - view.ScrollX;
		float const y0 = ay[k] - view.ScrollY;
		float const x1 = ax[j] - view.ScrollX;
		float const y1 = ay[j] - view.ScrollY;
		if (!dashed) {
			Line_To_Gpu(view, x0, y0, x1, y1, half, rgb, alpha);
			continue;
		}
		float const dx = x1 - x0;
		float const dy = y1 - y0;
		float const length = std::sqrt(dx * dx + dy * dy);
		if (length < 0.01f) {
			continue;
		}
		float const period = RR_DASH_ON + RR_DASH_OFF;
		float position = 0.0f;
		while (position < length) {
			float const p = std::fmod(phase, period);
			if (p < RR_DASH_ON) {
				float const piece = std::min(RR_DASH_ON - p, length - position);
				float const t0 = position / length;
				float const t1 = (position + piece) / length;
				Line_To_Gpu(view, x0 + dx * t0, y0 + dy * t0, x0 + dx * t1, y0 + dy * t1, half, rgb, alpha);
				position += piece;
				phase += piece;
			} else {
				float const piece = std::min(period - p, length - position);
				position += piece;
				phase += piece;
			}
		}
		phase = std::fmod(phase, period);
	}
}


std::vector<std::vector<float>> _Cross;


// The height of the tint's rows, map pixels.
int Tint_Row(void)
{
	return(UnitInd_Is_Zoomed() ? 1 : RR_ROW);
}


/*
 * Even-odd scanline fill of closed polygons into the overlay's rectangles, one RR_ROW tall row
 * at a time (the way the build grid's GPU fill does its quads), so a ring with a hole, or a
 * ring broken by the shroud, fills without seams. With hatch set, only every RR_HATCH_EVERY-th
 * row is drawn and as a one pixel line: the dead zone's marking.
 *
 * A zoomed view takes one map pixel a row (Tint_Row), since four would stand out as steps beside
 * a ring drawn in display pixels.
 */
void Fill_Polygons(View const & view, std::vector<std::vector<P2>> const & polys, Rgb const & rgb, float alpha, bool hatch)
{
	if (alpha <= 0.002f || polys.empty()) {
		return;
	}
	int const row = Tint_Row();
	int const rows = (int)std::ceil(view.H / (float)row);
	if (rows <= 0) {
		return;
	}
	if ((int)_Cross.size() < rows) {
		_Cross.resize((size_t)rows);
	}
	for (int r = 0; r < rows; r++) {
		_Cross[(size_t)r].clear();
	}
	for (std::vector<P2> const & poly : polys) {
		size_t const count = poly.size();
		if (count < 3) {
			continue;
		}
		for (size_t i = 0; i < count; i++) {
			P2 const & a = poly[i];
			P2 const & b = poly[(i + 1) % count];
			if (a.Y == b.Y) {
				continue;
			}
			float const top = std::min(a.Y, b.Y);
			float const bottom = std::max(a.Y, b.Y);
			int const r0 = std::max((int)std::ceil((top - 0.5f * row) / (float)row), 0);
			int const r1 = std::min((int)std::ceil((bottom - 0.5f * row) / (float)row) - 1, rows - 1);
			for (int r = r0; r <= r1; r++) {
				float const sy = (float)(r * row) + 0.5f * row;
				_Cross[(size_t)r].push_back(a.X + (sy - a.Y) * (b.X - a.X) / (b.Y - a.Y));
			}
		}
	}
	for (int r = 0; r < rows; r++) {
		std::vector<float> & xs = _Cross[(size_t)r];
		if (xs.size() < 2) {
			continue;
		}
		// The hatch lies on the second pixel of its row, whatever the height the rows are counted in.
		if (hatch && ((r * row) % (RR_HATCH_EVERY * RR_ROW)) != (row < RR_ROW ? 1 : 0)) {
			continue;
		}
		std::sort(xs.begin(), xs.end());
		float const y0 = (float)(r * row) + ((hatch && row == RR_ROW) ? 1.0f : 0.0f);
		float const y1 = hatch ? y0 + 1.0f : (float)((r + 1) * row);
		for (size_t i = 0; i + 1 < xs.size(); i += 2) {
			float const lo = std::max(xs[i], 0.0f);
			float const hi = std::min(xs[i + 1], view.W);
			if (hi > lo) {
				if (hatch && UnitInd_Is_Zoomed()) {
					UnitInd_Line(lo, y0 + 0.5f, hi, y0 + 0.5f, 0.5f * UnitInd_Scale(), rgb.R, rgb.G, rgb.B, alpha);
				} else {
					GpuPost_Add_Overlay_Rect(lo, y0, hi, y1, rgb.R, rgb.G, rgb.B, alpha);
				}
			}
		}
	}
}


/*
 * The union of several polygons (the EM pulse cannons' ranges): each polygon is cut into its
 * own spans row by row (even-odd), and the spans of a row are merged, so ground two cannons
 * both reach is tinted once.
 */
void Fill_Union(View const & view, std::vector<std::vector<P2>> const & polys, Rgb const & rgb, float alpha)
{
	if (alpha <= 0.002f || polys.empty()) {
		return;
	}
	int const row = Tint_Row();
	int const rows = (int)std::ceil(view.H / (float)row);
	if (rows <= 0) {
		return;
	}
	static std::vector<std::vector<std::pair<float, float>>> spans;
	if ((int)spans.size() < rows) {
		spans.resize((size_t)rows);
	}
	if ((int)_Cross.size() < rows) {
		_Cross.resize((size_t)rows);
	}
	for (int r = 0; r < rows; r++) {
		spans[(size_t)r].clear();
	}
	for (std::vector<P2> const & poly : polys) {
		size_t const count = poly.size();
		if (count < 3) {
			continue;
		}
		for (int r = 0; r < rows; r++) {
			_Cross[(size_t)r].clear();
		}
		for (size_t i = 0; i < count; i++) {
			P2 const & a = poly[i];
			P2 const & b = poly[(i + 1) % count];
			if (a.Y == b.Y) {
				continue;
			}
			float const top = std::min(a.Y, b.Y);
			float const bottom = std::max(a.Y, b.Y);
			int const r0 = std::max((int)std::ceil((top - 0.5f * row) / (float)row), 0);
			int const r1 = std::min((int)std::ceil((bottom - 0.5f * row) / (float)row) - 1, rows - 1);
			for (int r = r0; r <= r1; r++) {
				float const sy = (float)(r * row) + 0.5f * row;
				_Cross[(size_t)r].push_back(a.X + (sy - a.Y) * (b.X - a.X) / (b.Y - a.Y));
			}
		}
		for (int r = 0; r < rows; r++) {
			std::vector<float> & xs = _Cross[(size_t)r];
			if (xs.size() < 2) {
				continue;
			}
			std::sort(xs.begin(), xs.end());
			for (size_t i = 0; i + 1 < xs.size(); i += 2) {
				spans[(size_t)r].push_back(std::make_pair(xs[i], xs[i + 1]));
			}
		}
	}
	for (int r = 0; r < rows; r++) {
		std::vector<std::pair<float, float>> & line = spans[(size_t)r];
		if (line.empty()) {
			continue;
		}
		std::sort(line.begin(), line.end());
		float lo = line[0].first;
		float hi = line[0].second;
		float const y0 = (float)(r * row);
		float const y1 = (float)((r + 1) * row);
		for (size_t i = 1; i <= line.size(); i++) {
			if (i < line.size() && line[i].first <= hi) {
				hi = std::max(hi, line[i].second);
				continue;
			}
			float const a = std::max(lo, 0.0f);
			float const b = std::min(hi, view.W);
			if (b > a) {
				GpuPost_Add_Overlay_Rect(a, y0, b, y1, rgb.R, rgb.G, rgb.B, alpha);
			}
			if (i < line.size()) {
				lo = line[i].first;
				hi = line[i].second;
			}
		}
	}
}


inline P2 Screen_Point(View const & view, float ax, float ay)
{
	return(P2{ ax - view.ScrollX, ay - view.ScrollY });
}


/*
 * The tint of one unit: the band between the rings (outer ring then inner ring, even-odd) and
 * the hatch of the dead zone inside. Sectors whose ring samples are not all shown (shroud, map
 * edge) are left out, so the tint stops where the lines do.
 */
void Fill_Entry(View const & view, Entry const & e, Rgb const & fill, float fill_alpha, std::vector<std::vector<P2>> * collect = nullptr)
{
	auto good = [&](int k) {
		int const j = (k + 1) % RR_N;
		return(e.OVis[k] && e.OVis[j] && (!e.HasMin || (e.IVis[k] && e.IVis[j])));
	};
	int start = -1;
	for (int k = 0; k < RR_N; k++) {
		if (!good(k)) {
			start = k;
			break;
		}
	}
	P2 const centre = Screen_Point(view, e.CAX, e.CAY);
	static std::vector<std::vector<P2>> band;
	static std::vector<std::vector<P2>> dead;
	band.clear();
	dead.clear();

	if (start < 0) {
		std::vector<P2> outer;
		outer.reserve(RR_N);
		for (int k = 0; k < RR_N; k++) {
			outer.push_back(Screen_Point(view, e.OAX[k], e.OAY[k]));
		}
		band.push_back(std::move(outer));
		if (e.HasMin) {
			std::vector<P2> inner;
			inner.reserve(RR_N);
			for (int k = 0; k < RR_N; k++) {
				inner.push_back(Screen_Point(view, e.IAX[k], e.IAY[k]));
			}
			band.push_back(inner);
			dead.push_back(std::move(inner));
		}
	} else {
		// Runs of good sectors, walked round from a bad one: a run of len sectors starting at
		// first has len + 1 samples, first .. first + len.
		auto emit = [&](int first, int len) {
			std::vector<P2> poly;
			std::vector<P2> hole;
			for (int i = 0; i <= len; i++) {
				int const s = (first + i) % RR_N;
				poly.push_back(Screen_Point(view, e.OAX[s], e.OAY[s]));
			}
			if (e.HasMin) {
				for (int i = len; i >= 0; i--) {
					int const s = (first + i) % RR_N;
					poly.push_back(Screen_Point(view, e.IAX[s], e.IAY[s]));
				}
				for (int i = 0; i <= len; i++) {
					int const s = (first + i) % RR_N;
					hole.push_back(Screen_Point(view, e.IAX[s], e.IAY[s]));
				}
				hole.push_back(centre);
				dead.push_back(std::move(hole));
			} else {
				poly.push_back(centre);
			}
			band.push_back(std::move(poly));
		};
		int run_first = -1;
		int run_len = 0;
		for (int i = 1; i <= RR_N; i++) {
			int const k = (start + i) % RR_N;
			if (good(k)) {
				if (run_first < 0) {
					run_first = k;
				}
				run_len++;
			} else if (run_first >= 0) {
				emit(run_first, run_len);
				run_first = -1;
				run_len = 0;
			}
		}
	}
	if (collect != nullptr) {
		// The caller fills the union of several entries' polygons itself (Fill_Union).
		for (std::vector<P2> & poly : band) {
			collect->push_back(poly);
		}
		return;
	}
	Fill_Polygons(view, band, fill, RR_BAND_ALPHA * fill_alpha, false);
	if (e.HasMin) {
		Fill_Polygons(view, dead, fill, RR_DEAD_HATCH_ALPHA * fill_alpha, true);
	}
}


Rgb Line_Colour_Of(HouseClass const * house)
{
	if (house == NULL) {
		float r = (float)PlayerPtr->RemapColorRGB.Get_Red() / 255.0f;
		float g = (float)PlayerPtr->RemapColorRGB.Get_Green() / 255.0f;
		float b = (float)PlayerPtr->RemapColorRGB.Get_Blue() / 255.0f;
		return(Rgb{ r + (1.0f - r) * RR_LIGHTEN, g + (1.0f - g) * RR_LIGHTEN, b + (1.0f - b) * RR_LIGHTEN });
	}
	RGBClass c = house->RemapColorRGB;
	if (c == RGBClass(0, 0, 0) && house->Scheme >= 0 && house->Scheme < ColorSchemes.Count() && ColorSchemes[house->Scheme] != NULL) {
		c = RGBClass(ColorSchemes[house->Scheme]->HSV);
	}
	float const r = (float)c.Get_Red() / 255.0f;
	float const g = (float)c.Get_Green() / 255.0f;
	float const b = (float)c.Get_Blue() / 255.0f;
	return(Rgb{ r + (1.0f - r) * RR_LIGHTEN, g + (1.0f - g) * RR_LIGHTEN, b + (1.0f - b) * RR_LIGHTEN });
}


Rgb Line_Colour(void)
{
	return(Line_Colour_Of(PlayerPtr));
}


Rgb Fill_Colour(void)
{
	return(Rgb{ (float)PlayerPtr->RemapColorRGB.Get_Red() / 255.0f, (float)PlayerPtr->RemapColorRGB.Get_Green() / 255.0f, (float)PlayerPtr->RemapColorRGB.Get_Blue() / 255.0f });
}

Rgb Place_Colour(Rgb const & line, int style)
{
	static Rgb const hue[4] = { { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.74f, 0.25f }, { 1.0f, 0.42f, 0.22f }, { 0.35f, 0.72f, 1.0f } };
	if (style <= 0 || style > 3) {
		return(line);
	}
	Rgb const & h = hue[style];
	float const k = RR_PLACE_HUE_SHARE;
	return(Rgb{ line.R + (h.R - line.R) * k, line.G + (h.G - line.G) * k, line.B + (h.B - line.B) * k });
}

}	// namespace


namespace {

/*
 * The EM pulse. While the player is choosing where to fire it (Map.IsTargettingMode names the
 * EM pulse super weapon, the state the targeting cursor works in: scroll.cpp calls
 * SuperWeaponTypeClass::What_Action) every powered cannon of the player's own gets its range
 * drawn; with no targeting going on, the selected cannons do.
 */
bool Em_Targeting(void)
{
	int const mode = (int)Map.IsTargettingMode;
	return(mode >= 0 && mode < SuperWeaponTypes.Count() && SuperWeaponTypes[mode] != NULL && SuperWeaponTypes[mode]->Type == SUPER_EM_PULSE);
}


/*
 * The cannons What_Action (suprtype.cpp) lets the cursor accept: buildings of the EM pulse
 * cannon type (IsEMPulseCannon) of the local player that are powered on. Its range is the
 * weapon's Range in whole cells (an integer division, as there), measured from the cannon's
 * position cell, which is where the circle is centred.
 */
bool Qualify_Em(BuildingClass * building, Pick & pick)
{
	if (building == NULL || building->IsInLimbo || building->Class == NULL || !building->Class->IsEMPulseCannon
		|| building->House != PlayerPtr || !building->Is_Weapon_Powered_On(0)) {
		return(false);
	}
	WeaponDataStruct const * data = building->Get_Class_Weapon_Data();
	WeaponTypeClass const * weapon = (data != NULL) ? data->Weapon : NULL;
	if (weapon == NULL) {
		return(false);
	}
	int const cells = (int)weapon->Range / CELL_LEPTON;
	if (cells <= 0) {
		return(false);
	}
	Cell const where = building->PositionCell;
	pick.Weapon = weapon;
	pick.Preview = false;
	pick.Kind = RR_KIND_EMPULSE;
	pick.Radius = cells * CELL_LEPTON;
	pick.CX = (int)where.X * CELL_LEPTON_W + CELL_LEPTON_W / 2;
	pick.CY = (int)where.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2;
	return(true);
}


/*
 * A sensor array's detection circle, as BuildingClass::Enable_Sensor_Array marks it: the cells
 * within CloakRadiusInCells of the building's centre cell, so the same flat radius. A powered
 * array of the player's own draws solid; a mobile sensor unit previews the radius of the array
 * it deploys into, dashed. Uses Build_Em_Geometry (a fixed radius round a cell centre).
 */
bool Qualify_Sensor(ObjectClass * object, Pick & pick)
{
	BuildingTypeClass const * type = NULL;
	bool preview = false;
	if (object->RTTI == RTTI_BUILDING) {
		BuildingClass * building = (BuildingClass *)object;
		if (building->Class == NULL || !building->Class->IsSensorArray || !building->Is_Powered_On()) {
			return(false);
		}
		type = building->Class;
	} else if (object->RTTI == RTTI_UNIT) {
		UnitClass * unit = (UnitClass *)object;
		if (unit->Class == NULL || unit->Class->DeploysInto == NULL || !unit->Class->DeploysInto->IsSensorArray) {
			return(false);
		}
		type = unit->Class->DeploysInto;
		preview = true;
	} else {
		return(false);
	}
	if (type->CloakRadiusInCells <= 0) {
		return(false);
	}
	Cell const where = object->Center_Coord().As_Cell();
	pick.Weapon = NULL;
	pick.Preview = preview;
	pick.Kind = RR_KIND_SENSOR;
	pick.Radius = (int)type->CloakRadiusInCells * CELL_LEPTON;
	pick.CX = (int)where.X * CELL_LEPTON_W + CELL_LEPTON_W / 2;
	pick.CY = (int)where.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2;
	return(true);
}


// The radar sweep: spokes from the centre to the ring, trailing the leading one, as the old CPU indicator drew them.
void Draw_Sensor_Sweep(View const & view, Entry const & e, Rgb const & rgb, float alpha)
{
	static float const trail[4] = { 0.05f, 0.2f, 0.4f, 1.0f };
	if (!e.CVis) {
		return;
	}
	for (int i = 0; i < 4; i++) {
		float const angle = std::fmod((float)(i + Frame) * 0.005f, RR_TWO_PI);
		float const f = angle * ((float)RR_N / RR_TWO_PI);
		int const k0 = ((int)f) % RR_N;
		int const k1 = (k0 + 1) % RR_N;
		if (!e.OVis[k0] || !e.OVis[k1]) {
			continue;
		}
		float const t = f - std::floor(f);
		float const ex = (float)e.OAX[k0] + (float)(e.OAX[k1] - e.OAX[k0]) * t;
		float const ey = (float)e.OAY[k0] + (float)(e.OAY[k1] - e.OAY[k0]) * t;
		Line_To_Gpu(view, (float)e.CAX - view.ScrollX, (float)e.CAY - view.ScrollY, ex - view.ScrollX, ey - view.ScrollY, RR_MAX_HALF_WIDTH, rgb, alpha * trail[i]);
	}
}


bool Placing_Defense(void)
{
	return(PlayerPtr != NULL && Map.PendingObject != NULL && Map.PendingObject->RTTI == RTTI_BUILDINGTYPE && Map.PendingHouse == PlayerPtr->HeapID && Map.ZoneCell != CELL_NONE);
}


int _PlaceSlot[RR_PLACE_SLOTS];


void Add_Place(std::vector<ObjectClass *> & chosen, std::vector<Pick> & picks, WeaponTypeClass const * weapon, int cx, int cy, bool flat, float strength)
{
	if (weapon == NULL || weapon->Range <= 0 || (int)chosen.size() >= RR_MAX_UNITS) {
		return;
	}
	int slot = 0;
	for (size_t i = 0; i < picks.size(); i++) {
		if (picks[i].Kind == RR_KIND_PLACE) {
			slot++;
		}
	}
	if (slot >= RR_PLACE_SLOTS) {
		return;
	}
	bool const aa = (weapon->Bullet != NULL && weapon->Bullet->IsAntiAircraft);
	bool const arc = (weapon->Bullet != NULL && weapon->Bullet->IsArcing);
	Pick pick = { weapon, false, RR_KIND_PLACE, 0, cx, cy, &_PlaceSlot[slot], flat, false, 0, strength };
	if (flat) {
		pick.Radius = (int)weapon->Range / CELL_LEPTON * CELL_LEPTON;
		pick.Dash = true;
	} else if (aa) {
		pick.Style = 3;
		pick.Dash = true;
	} else if (arc) {
		pick.Style = 2;
		pick.Dash = true;
	} else {
		pick.Style = 1;
	}
	chosen.push_back(NULL);
	picks.push_back(pick);
}


/*
 * The reach of the defense the player is carrying for placement, from the same rules data the
 * simulation reads. A plain defense and the pulse cannon show one ring at the footprint; a base
 * structure that takes an upgrade (the Component Tower) shows one ring per weapon-bearing
 * upgrade, the unbuildable ones fainter; an upgrade shows its ring on the tower under the cursor,
 * or faintly on every tower that can take it.
 */
void Qualify_Pending(std::vector<ObjectClass *> & chosen, std::vector<Pick> & picks)
{
	if (!Placing_Defense()) {
		return;
	}
	BuildingTypeClass const * t = (BuildingTypeClass const *)Map.PendingObject;
	Cell const top_left = Map.ZoneCell + Map.ZoneOffset;
	int const cx = (int)top_left.X * CELL_LEPTON_W + CELL_LEPTON_W / 2 + (t->Width() - 1) * (CELL_LEPTON_W / 2);
	int const cy = (int)top_left.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2 + (t->Height(0) - 1) * (CELL_LEPTON_H / 2);

	if (t->IsEMPulseCannon) {
		Add_Place(chosen, picks, Weapon_Of_Type(t, false), (int)top_left.X * CELL_LEPTON_W + CELL_LEPTON_W / 2, (int)top_left.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2, true, 1.0f);
		return;
	}

	if (!t->PowersUpBuilding.empty()) {
		WeaponTypeClass const * weapon = Weapon_Of_Type(t, false);
		if (weapon == NULL) {
			return;
		}
		BuildingClass * under = Map[top_left].Cell_Building();
		if (under != NULL && !under->IsInLimbo && under->Can_Upgrade(t, PlayerPtr)) {
			Coord const c = under->Center_Coord();
			Add_Place(chosen, picks, weapon, c.X, c.Y, false, 1.0f);
			return;
		}
		int hosts = 0;
		for (int index = 0; index < Buildings.Count() && hosts < RR_PLACE_SLOTS; index++) {
			BuildingClass * host = Buildings[index];
			if (host != NULL && !host->IsInLimbo && host->House == PlayerPtr && host->Can_Upgrade(t, PlayerPtr)) {
				Coord const c = host->Center_Coord();
				Add_Place(chosen, picks, weapon, c.X, c.Y, false, RR_PLACE_FAINT);
				hosts++;
			}
		}
		return;
	}

	bool upgrades = false;
	int const owner_bit = 1 << HouseTypes.ID(PlayerPtr->Class);
	for (int index = 0; index < BuildingTypes.Count(); index++) {
		BuildingTypeClass const * up = BuildingTypes[index];
		if (up == NULL || up->PowersUpBuilding.empty() || stricmp(up->PowersUpBuilding, t->IniName) || up->IsUnbuildable || !(up->Get_Ownable() & owner_bit)) {
			continue;
		}
		WeaponTypeClass const * weapon = Weapon_Of_Type(up, false);
		if (weapon == NULL) {
			continue;
		}
		upgrades = true;
		Add_Place(chosen, picks, weapon, cx, cy, false, PlayerPtr->Can_Build(up, false, false) > 0 ? 1.0f : RR_PLACE_FAINT);
	}
	if (upgrades || t->UndeploysInto != NULL) {
		return;
	}
	WeaponTypeClass const * weapon = Weapon_Of_Type(t, false);
	if (weapon != NULL && weapon->Bullet != NULL) {
		Add_Place(chosen, picks, weapon, cx, cy, false, 1.0f);
	}
}


float _CursorAlpha = 0.0f;
int _CursorCX = 0;
int _CursorCY = 0;
int _CursorRadius = 0;


// The pulse's area of effect (the warhead's Spread, in cells) round the cell under the cursor.
void Draw_Cursor_Circle(View const & view, Rgb const & rgb, float alpha)
{
	if (alpha <= 0.002f || _CursorRadius <= 0) {
		return;
	}
	float px[RR_EM_CURSOR_N];
	float py[RR_EM_CURSOR_N];
	bool vis[RR_EM_CURSOR_N];
	for (int k = 0; k < RR_EM_CURSOR_N; k++) {
		float const angle = RR_TWO_PI * (float)k / (float)RR_EM_CURSOR_N;
		int const x = _CursorCX + (int)std::lround(std::cos(angle) * (float)_CursorRadius);
		int const y = _CursorCY + (int)std::lround(std::sin(angle) * (float)_CursorRadius);
		int gz = 0;
		bool const ok = Ground_Height(x, y, gz);
		P2 const pixel = Drawn_Pixel(x, y, gz);
		px[k] = pixel.X - view.ScrollX;
		py[k] = pixel.Y - view.ScrollY;
		vis[k] = ok && !Shrouded_At(x, y, gz);
	}
	for (int k = 0; k < RR_EM_CURSOR_N; k++) {
		int const j = (k + 1) % RR_EM_CURSOR_N;
		if (vis[k] && vis[j]) {
			Line_To_Gpu(view, px[k], py[k], px[j], py[j], RR_EM_CURSOR_HALF_WIDTH, rgb, alpha);
		}
	}
}


/*
 * Support power areas: the ring at the cursor while a support power that acts on an area is
 * being aimed, and the ring of each radar scan the player or an ally fired, for a while after.
 */
float const RR_AREA_ALPHA = 0.60f;
float const RR_AREA_HALF_WIDTH = 0.90f;
int const RR_AREA_N = 64;
float const RR_SCAN_SHOW_SECONDS = 3.0f;
float const RR_SCAN_FADE_SECONDS = 1.0f;
int const RR_SCAN_MAX = 8;

struct ScanMark {
	int CX;
	int CY;
	int Radius;
	Rgb Colour;
	double Since;
	int CreatedFrame;
	HousesType House;
};
std::vector<ScanMark> _Scans;
int _LastScanFrame = -1;
double _LastScanSeconds = -1.0;
HouseClass const * _LastScanPlayer = nullptr;
HousesType _LastScanPlayerHouse = HOUSE_NONE;
HouseClass const * _LastScanWatched = nullptr;
bool _LastScanIsObserver = false;
bool _LastScanSpectating = false;
unsigned _LastScanSessionSerial = 0u;
int _LastScanScenarioNum = -1;
int _LastScanUniqueId = -1;
std::string _LastScanScenarioName;

void Reset_Scan_Session(void)
{
	_Scans.clear();
	_LastScanFrame = -1;
	_LastScanSeconds = -1.0;
	_LastScanPlayer = nullptr;
	_LastScanPlayerHouse = HOUSE_NONE;
	_LastScanWatched = nullptr;
	_LastScanIsObserver = false;
	_LastScanSpectating = false;
	_LastScanSessionSerial = 0u;
	_LastScanScenarioNum = -1;
	_LastScanUniqueId = -1;
	_LastScanScenarioName.clear();
}

void Sync_Scan_Session(double game_now)
{
	if (Debug_Map || PlayerPtr == NULL || TacticalMap == NULL || Scen == NULL) {
		Reset_Scan_Session();
		return;
	}
	unsigned const session_serial = ShaderFX::Session_Serial();
	HousesType const player_house = PlayerPtr->HeapID;
	bool const is_observer = PlayerPtr->IsObserver;
	bool const spectating = Observer_View_Spectating();
	HouseClass const * const watched = Observer_View_House();
	char const * const scen_name = Scen->ScenarioName;
	int const scen_num = Scen->Scenario;
	int const unique_id = Scen->UniqueID;

	bool const frame_jump = (_LastScanFrame >= 0 && (Frame < _LastScanFrame || Frame - _LastScanFrame > 180));
	bool const time_jump = (_LastScanSeconds >= 0.0
		&& (game_now + 0.01 < _LastScanSeconds || game_now - _LastScanSeconds > (double)RR_SCAN_SHOW_SECONDS + 1.0));
	// Detect save-load at an equal/later frame where Frame jumped without matching presentation clock elapsed time.
	bool const clock_skew = (_LastScanFrame >= 0 && _LastScanSeconds >= 0.0
		&& Frame > _LastScanFrame + 15 && (game_now - _LastScanSeconds) < 0.10);

	if (_LastScanSessionSerial != session_serial
		|| _LastScanPlayer != PlayerPtr
		|| _LastScanPlayerHouse != player_house
		|| _LastScanIsObserver != is_observer
		|| _LastScanSpectating != spectating
		|| _LastScanWatched != watched
		|| _LastScanScenarioNum != scen_num
		|| (_LastScanUniqueId >= 0 && unique_id < _LastScanUniqueId)
		|| _LastScanScenarioName != scen_name
		|| frame_jump
		|| time_jump
		|| clock_skew) {
		_Scans.clear();
	}
	_LastScanSessionSerial = session_serial;
	_LastScanPlayer = PlayerPtr;
	_LastScanPlayerHouse = player_house;
	_LastScanIsObserver = is_observer;
	_LastScanSpectating = spectating;
	_LastScanWatched = watched;
	_LastScanScenarioNum = scen_num;
	_LastScanUniqueId = unique_id;
	_LastScanScenarioName = scen_name;
	_LastScanFrame = Frame;
	_LastScanSeconds = game_now;
}
float _AreaAlpha = 0.0f;
int _AreaCX = 0;
int _AreaCY = 0;
int _AreaRadius = 0;
bool _AreaDiamond = false;
std::chrono::steady_clock::time_point _AreaLast;
bool _AreaHaveTime = false;

/*
 * Arrival path: while a power whose craft fly in from the map edge is aimed, a chevron where they
 * cross into the play area and a dashed line from there to the aim, ending in an arrowhead.
 */
float const RR_ENTRY_ALPHA = 0.70f;
float const RR_ENTRY_HALF_WIDTH = 0.80f;
float const RR_ENTRY_CHEVRON_PX = 11.0f;
float const RR_ENTRY_DASH_PX = 10.0f;
float const RR_ENTRY_GAP_PX = 7.0f;
int const RR_ENTRY_STEP = 64;						// Leptons per step when looking for the play area's edge.
float _EntryAlpha = 0.0f;
bool _EntryValid = false;
int _EntryEX = 0;									// Where the path enters the play area (leptons).
int _EntryEY = 0;
int _EntryAX = 0;									// The aim (leptons).
int _EntryAY = 0;
int _EntryRadius = 0;


/*
 * The area a support power or super weapon acts on, in leptons from the target cell's centre. A
 * support power's is SuperWeaponTypeClass::Area_Radius, the figure the simulation uses: a circle,
 * except a seeding run's, a diamond (|dx| + |dy| cells, as combat.cpp plants it). Each reaches to
 * the outer edge of its last cell. 0 for a power that does not act on an area.
 */
int Support_Area(SuperWeaponTypeClass const * type, bool & diamond)
{
	diamond = false;
	if (type == NULL) {
		return(0);
	}
	// The Ion Cannon and the missiles strike through Explosion_Damage, which reaches 1.5 cells from the impact.
	if (type->Type == SUPER_ION_CANNON || type->Type == SUPER_MULTI_MISSILE || type->Type == SUPER_CHEM_MISSILE) {
		return(CELL_LEPTON + CELL_LEPTON / 2);
	}
	if (!type->IsSupportPower) {
		return(0);
	}
	int const radius = type->Area_Radius(PlayerPtr);
	if (radius <= 0) {
		return(0);
	}
	if (type->Type == SUPER_SEED_TIBERIUM && type->Aircraft != NULL) {
		WeaponTypeClass const * weapon = Weapon_Of_Type(type->Aircraft, false);
		diamond = weapon != NULL && weapon->WarheadPtr != NULL && weapon->WarheadPtr->SeedTiberium >= 0;
	}
	return(radius * CELL_LEPTON + CELL_LEPTON / 2);
}


// The outline on the ground, following its height; drawn over the shroud too, since a scan may be aimed there.
void Draw_Area(View const & view, int cx, int cy, int radius, bool diamond, Rgb const & rgb, float alpha)
{
	if (alpha <= 0.002f || radius <= 0) {
		return;
	}
	float px[RR_AREA_N];
	float py[RR_AREA_N];
	bool vis[RR_AREA_N];
	for (int k = 0; k < RR_AREA_N; k++) {
		float dx;
		float dy;
		if (diamond) {
			int const side = k / (RR_AREA_N / 4);
			float const t = (float)(k % (RR_AREA_N / 4)) / (float)(RR_AREA_N / 4);
			static float const corner[5][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 0 } };
			dx = corner[side][0] + (corner[side + 1][0] - corner[side][0]) * t;
			dy = corner[side][1] + (corner[side + 1][1] - corner[side][1]) * t;
		} else {
			float const angle = RR_TWO_PI * (float)k / (float)RR_AREA_N;
			dx = std::cos(angle);
			dy = std::sin(angle);
		}
		int const x = cx + (int)std::lround(dx * (float)radius);
		int const y = cy + (int)std::lround(dy * (float)radius);
		int gz = 0;
		vis[k] = Ground_Height(x, y, gz);
		P2 const pixel = Drawn_Pixel(x, y, gz);
		px[k] = pixel.X - view.ScrollX;
		py[k] = pixel.Y - view.ScrollY;
	}
	for (int k = 0; k < RR_AREA_N; k++) {
		int const j = (k + 1) % RR_AREA_N;
		if (vis[k] && vis[j]) {
			Line_To_Gpu(view, px[k], py[k], px[j], py[j], RR_AREA_HALF_WIDTH, rgb, alpha);
		}
	}
}


/*
 * The point where the line from the entry cell to the aim first reaches a shown cell of the play
 * area. False when no step of the line does.
 */
bool Find_Entry_Edge(Cell const & entry, int ax, int ay, int & ex, int & ey)
{
	int const sx = (int)entry.X * CELL_LEPTON_W + CELL_LEPTON_W / 2;
	int const sy = (int)entry.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2;
	float const dx = (float)(ax - sx);
	float const dy = (float)(ay - sy);
	float const length = std::sqrt(dx * dx + dy * dy);
	int const steps = (int)(length / (float)RR_ENTRY_STEP);
	for (int k = 0; k <= steps; k++) {
		float const t = (steps > 0) ? (float)k / (float)steps : 1.0f;
		int const x = sx + (int)std::lround(dx * t);
		int const y = sy + (int)std::lround(dy * t);
		int z = 0;
		if (Ground_Height(x, y, z)) {
			ex = x;
			ey = y;
			return(true);
		}
	}
	return(false);
}


void Ground_Pixel(View const & view, int x, int y, float & px, float & py)
{
	int z = 0;
	Ground_Height(x, y, z);
	P2 const pixel = Drawn_Pixel(x, y, z);
	px = pixel.X - view.ScrollX;
	py = pixel.Y - view.ScrollY;
}


// A chevron of two strokes pointing along (ux, uy) with its tip at (x, y).
void Draw_Chevron(View const & view, float x, float y, float ux, float uy, float size, Rgb const & rgb, float alpha)
{
	float const bx = x - ux * size;
	float const by = y - uy * size;
	float const nx = -uy * size * 0.6f;
	float const ny = ux * size * 0.6f;
	Line_To_Gpu(view, bx + nx, by + ny, x, y, RR_ENTRY_HALF_WIDTH * 1.4f, rgb, alpha);
	Line_To_Gpu(view, bx - nx, by - ny, x, y, RR_ENTRY_HALF_WIDTH * 1.4f, rgb, alpha);
}


void Draw_Entry_Path(View const & view, Rgb const & rgb, float alpha)
{
	if (alpha <= 0.002f || !_EntryValid) {
		return;
	}
	float x0, y0, x1, y1;
	Ground_Pixel(view, _EntryEX, _EntryEY, x0, y0);
	Ground_Pixel(view, _EntryAX, _EntryAY, x1, y1);
	float const dx = x1 - x0;
	float const dy = y1 - y0;
	float const length = std::sqrt(dx * dx + dy * dy);
	if (length < 4.0f) {
		return;
	}
	float const ux = dx / length;
	float const uy = dy / length;

	// The line stops at the area ring (its radius measured along the line on the ground).
	float stop = length;
	if (_EntryRadius > 0) {
		float const lx = (float)(_EntryAX - _EntryEX);
		float const ly = (float)(_EntryAY - _EntryEY);
		float const ground = std::sqrt(lx * lx + ly * ly);
		if (ground > 1.0f) {
			stop = length * std::max(0.0f, 1.0f - (float)_EntryRadius / ground);
		}
	}
	Draw_Chevron(view, x0 + ux * RR_ENTRY_CHEVRON_PX, y0 + uy * RR_ENTRY_CHEVRON_PX, ux, uy, RR_ENTRY_CHEVRON_PX, rgb, alpha);
	float const start = RR_ENTRY_CHEVRON_PX * 1.5f;
	for (float s = start; s < stop - RR_ENTRY_CHEVRON_PX * 0.5f; s += RR_ENTRY_DASH_PX + RR_ENTRY_GAP_PX) {
		float const e = std::min(s + RR_ENTRY_DASH_PX, stop);
		Line_To_Gpu(view, x0 + ux * s, y0 + uy * s, x0 + ux * e, y0 + uy * e, RR_ENTRY_HALF_WIDTH, rgb, alpha * 0.8f);
	}
	if (stop > start) {
		Draw_Chevron(view, x0 + ux * stop, y0 + uy * stop, ux, uy, RR_ENTRY_CHEVRON_PX * 0.7f, rgb, alpha);
	}
}


/*
 * The radar scan's reveal wave (scanwave.h): while a scan of the local player's, an ally's or (for an observer) anyone's
 * is opening the shroud, its front is drawn at the distance the reveal has reached, over the shroud like the area ring.
 * The front is never behind the cells already opened: it is drawn up to one game frame ahead of the latest tick.
 */
int const RR_WAVE_N = 128;
float const RR_WAVE_ALPHA = 0.85f;
float const RR_WAVE_HALF_WIDTH = 1.10f;
int const RR_WAVE_FIELD_LINES = 7;					// The field front: the front and a band of fainter lines behind it.
float const RR_WAVE_FIELD_STEP = 26.0f;				// Leptons between the band's lines.


bool Scan_Wave_Shown(SuperClass const * super, Coord & coord, int & radius, int & elapsed, int & frames)
{
	if (super == NULL || super->House == NULL || !super->Scan_Wave(coord, radius, elapsed, frames)) {
		return(false);
	}
	return(super->House == PlayerPtr || PlayerPtr->IsObserver || PlayerPtr->Is_Ally(super->House));
}


bool Any_Scan_Wave(void)
{
	for (int index = 0; index < SuperWeapons.Count(); index++) {
		Coord coord;
		int radius = 0;
		int elapsed = 0;
		int frames = 0;
		if (Scan_Wave_Shown(SuperWeapons[index], coord, radius, elapsed, frames)) {
			return(true);
		}
	}
	return(false);
}


void Draw_Wave_Ring(View const & view, int cx, int cy, float radius, float half, Rgb const & rgb, float alpha)
{
	if (alpha <= 0.002f || radius < 8.0f) {
		return;
	}
	float px[RR_WAVE_N];
	float py[RR_WAVE_N];
	bool vis[RR_WAVE_N];
	for (int k = 0; k < RR_WAVE_N; k++) {
		float const angle = RR_TWO_PI * (float)k / (float)RR_WAVE_N;
		int const x = cx + (int)std::lround(std::cos(angle) * radius);
		int const y = cy + (int)std::lround(std::sin(angle) * radius);
		int gz = 0;
		vis[k] = Ground_Height(x, y, gz);
		P2 const pixel = Drawn_Pixel(x, y, gz);
		px[k] = pixel.X - view.ScrollX;
		py[k] = pixel.Y - view.ScrollY;
	}
	for (int k = 0; k < RR_WAVE_N; k++) {
		int const j = (k + 1) % RR_WAVE_N;
		if (vis[k] && vis[j]) {
			Line_To_Gpu(view, px[k], py[k], px[j], py[j], half, rgb, alpha);
		}
	}
}


void Draw_Scan_Waves(View const & view)
{
	float const behind = (float)RenderInterp::Behind();
	for (int index = 0; index < SuperWeapons.Count(); index++) {
		SuperClass const * super = SuperWeapons[index];
		Coord coord;
		int radius = 0;
		int elapsed = 0;
		int frames = 0;
		if (!Scan_Wave_Shown(super, coord, radius, elapsed, frames)) {
			continue;
		}
		Rgb const rgb = Line_Colour_Of(super->House);
		float const t = std::max((float)elapsed, (float)elapsed + 1.0f - behind);
		float const front = ScanWave::Front_Leptons(t, radius, frames);
		float const alpha = RR_WAVE_ALPHA * ScanWave::Front_Alpha(t, frames);
		Cell const cell = coord.As_Cell();
		int const cx = (int)cell.X * CELL_LEPTON_W + CELL_LEPTON_W / 2;
		int const cy = (int)cell.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2;
		if (super->Class != NULL && super->Class->RevealWaveLook == ScanWave::LOOK_RING) {
			Draw_Wave_Ring(view, cx, cy, front, RR_WAVE_HALF_WIDTH, rgb, alpha);
			continue;
		}
		Draw_Wave_Ring(view, cx, cy, front, RR_WAVE_HALF_WIDTH * 1.6f, rgb, alpha);
		for (int line = 1; line < RR_WAVE_FIELD_LINES; line++) {
			float const fall = 1.0f - (float)line / (float)RR_WAVE_FIELD_LINES;
			Draw_Wave_Ring(view, cx, cy, front - RR_WAVE_FIELD_STEP * (float)line, RR_WAVE_HALF_WIDTH, rgb, alpha * 0.55f * fall * fall);
		}
	}
}


void Draw_Support_Areas(void)
{
	using namespace std::chrono;
	steady_clock::time_point const now = steady_clock::now();
	float dt = _AreaHaveTime ? std::clamp(duration<float>(now - _AreaLast).count(), 0.0f, 0.1f) : 0.0f;
	_AreaLast = now;
	_AreaHaveTime = true;

	bool aiming = false;
	bool entry_shown = false;
	int const mode = (int)Map.IsTargettingMode;
	Point2D mouse;
	bool const over_view = Camera_Zoom_Mouse(mouse);
	if (mode >= 0 && mode < SuperWeaponTypes.Count() && over_view) {
		bool diamond = false;
		SuperWeaponTypeClass const * type = SuperWeaponTypes[mode];
		int const radius = Support_Area(type, diamond);
		bool const from_edge = SuperClass::Support_Arrives_From_Edge(type);
		Cell const cell = (radius > 0 || from_edge) ? Map.Click_Cell_Calc(mouse) : CELL_NONE;
		if (cell != CELL_NONE && radius > 0) {
			aiming = true;
			_AreaCX = (int)cell.X * CELL_LEPTON_W + CELL_LEPTON_W / 2;
			_AreaCY = (int)cell.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2;
			_AreaRadius = radius;
			_AreaDiamond = diamond;
		}
		if (cell != CELL_NONE && from_edge) {
			int const ax = (int)cell.X * CELL_LEPTON_W + CELL_LEPTON_W / 2;
			int const ay = (int)cell.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2;
			Cell const entry = SuperClass::Support_Arrival_Cell(PlayerPtr, cell);
			int ex = 0;
			int ey = 0;
			if (entry != CELL_NONE && Find_Entry_Edge(entry, ax, ay, ex, ey)) {
				entry_shown = true;
				_EntryValid = true;
				_EntryEX = ex;
				_EntryEY = ey;
				_EntryAX = ax;
				_EntryAY = ay;
				_EntryRadius = radius;
			}
		}
	}
	float const step = dt / RR_FADE_SECONDS;
	_AreaAlpha = aiming ? std::min(_AreaAlpha + step, 1.0f) : std::max(_AreaAlpha - step, 0.0f);
	_EntryAlpha = entry_shown ? std::min(_EntryAlpha + step, 1.0f) : std::max(_EntryAlpha - step, 0.0f);

	double const game_now = RenderInterp::Game_Seconds();
	Sync_Scan_Session(game_now);
	for (size_t i = 0; i < _Scans.size();) {
		float const age = static_cast<float>(game_now - _Scans[i].Since);
		HousesType const sh = _Scans[i].House;
		HouseClass const * const owner = (PlayerPtr != NULL && sh >= HOUSE_FIRST && (int)sh < Houses.Count()) ? Houses[sh] : NULL;
		bool const permitted = owner != NULL && (owner == PlayerPtr || PlayerPtr->IsObserver || PlayerPtr->Is_Ally(owner));
		if (!permitted || age < -0.05f || age >= RR_SCAN_SHOW_SECONDS || Frame < _Scans[i].CreatedFrame || Frame - _Scans[i].CreatedFrame > 240) {
			_Scans.erase(_Scans.begin() + (std::ptrdiff_t)i);
		} else {
			i++;
		}
	}
	bool const waves = Any_Scan_Wave();
	if (_AreaAlpha <= 0.0f && _EntryAlpha <= 0.0f && _Scans.empty() && !waves) {
		return;
	}

	View view;
	view.W = (float)TacticalRect.Width;
	view.H = (float)TacticalRect.Height;
	view.ScrollX = (float)TacticalMap->TacPixelX - 0.5f;
	view.ScrollY = (float)TacticalMap->TacPixelY - 0.5f;
	Rgb const line = Line_Colour();
	Draw_Area(view, _AreaCX, _AreaCY, _AreaRadius, _AreaDiamond, line, RR_AREA_ALPHA * _AreaAlpha);
	Draw_Entry_Path(view, line, RR_ENTRY_ALPHA * _EntryAlpha);
	for (ScanMark const & scan : _Scans) {
		float const age = std::max(0.0f, static_cast<float>(game_now - scan.Since));
		float const fade = std::clamp((RR_SCAN_SHOW_SECONDS - age) / RR_SCAN_FADE_SECONDS, 0.0f, 1.0f) * std::clamp(age / RR_FADE_SECONDS, 0.0f, 1.0f);
		Draw_Area(view, scan.CX, scan.CY, scan.Radius, false, scan.Colour, RR_AREA_ALPHA * fade);
	}
	if (waves) {
		Draw_Scan_Waves(view);
	}
}

}	// namespace


void RangeRing_Note_Scan(Cell const & cell, int radius, HouseClass const * house)
{
	double const game_now = RenderInterp::Game_Seconds();
	Sync_Scan_Session(game_now);
	if (PlayerPtr == NULL || house == NULL || radius <= 0 || !(house == PlayerPtr || PlayerPtr->IsObserver || PlayerPtr->Is_Ally(house))) {
		return;
	}
	if ((int)_Scans.size() >= RR_SCAN_MAX) {
		_Scans.erase(_Scans.begin());
	}
	_Scans.push_back(ScanMark{
		(int)cell.X * CELL_LEPTON_W + CELL_LEPTON_W / 2,
		(int)cell.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2,
		radius * CELL_LEPTON + CELL_LEPTON / 2,
		Line_Colour_Of(house),
		game_now,
		(int)Frame,
		house->HeapID
	});
}


void RangeRing_Draw(void)
{
	/*
	 * Only while the GPU draws the world, for a real player, never in the map editor.
	 */
	if (Debug_Map || PlayerPtr == NULL || TacticalMap == NULL || !GpuSprite_Skip_Cpu) {
		if (!_Entries.empty()) {
			_Entries.clear();
		}
		Reset_Scan_Session();
		_HaveTime = false;
		_CursorAlpha = 0.0f;
		_AreaAlpha = 0.0f;
		_EntryAlpha = 0.0f;
		return;
	}
	Draw_Support_Areas();

	// Nothing selected, no EM pulse being aimed and nothing fading: nothing to do.
	bool const em_targeting = Em_Targeting();
	if (CurrentObject.Count() == 0 && _Entries.empty() && !em_targeting && !Placing_Defense()) {
		return;
	}

	/*
	 * This frame's qualifying objects of the local player's own: selected deploy-to-fire
	 * artillery (in selection order), then EM pulse cannons (all powered ones while an EM
	 * pulse is being aimed, otherwise the selected ones).
	 */
	static std::vector<ObjectClass *> chosen;
	static std::vector<Pick> picks;
	chosen.clear();
	picks.clear();
	for (int index = 0; index < CurrentObject.Count() && (int)chosen.size() < RR_MAX_UNITS; index++) {
		ObjectClass * object = CurrentObject[index];
		if (object == NULL || object->IsInLimbo || object->Owner_HouseClass() != PlayerPtr) {
			continue;
		}
		Pick pick = { NULL, false, RR_KIND_ARTILLERY, 0, 0, 0 };
		if (Qualify(object, pick)) {
			chosen.push_back(object);
			picks.push_back(pick);
		}
	}
	if (em_targeting) {
		for (int index = 0; index < Buildings.Count() && (int)chosen.size() < RR_MAX_UNITS; index++) {
			Pick pick = { NULL, false, RR_KIND_EMPULSE, 0, 0, 0 };
			if (Qualify_Em(Buildings[index], pick)) {
				chosen.push_back(Buildings[index]);
				picks.push_back(pick);
			}
		}
	} else {
		for (int index = 0; index < CurrentObject.Count() && (int)chosen.size() < RR_MAX_UNITS; index++) {
			ObjectClass * object = CurrentObject[index];
			if (object == NULL || object->RTTI != RTTI_BUILDING) {
				continue;
			}
			Pick pick = { NULL, false, RR_KIND_EMPULSE, 0, 0, 0 };
			if (Qualify_Em((BuildingClass *)object, pick)) {
				chosen.push_back(object);
				picks.push_back(pick);
			}
		}
	}
	for (int index = 0; index < CurrentObject.Count() && (int)chosen.size() < RR_MAX_UNITS; index++) {
		ObjectClass * object = CurrentObject[index];
		if (object == NULL || object->IsInLimbo || object->Owner_HouseClass() != PlayerPtr) {
			continue;
		}
		Pick pick = { NULL, false, RR_KIND_SENSOR, 0, 0, 0 };
		if (Qualify_Sensor(object, pick)) {
			chosen.push_back(object);
			picks.push_back(pick);
		}
	}
	Qualify_Pending(chosen, picks);
	if (chosen.empty() && _Entries.empty()) {
		_CursorAlpha = 0.0f;
		return;
	}

	// Time, for the fades: wall clock, so a paused game still fades.
	using namespace std::chrono;
	steady_clock::time_point const now = steady_clock::now();
	float dt = 0.0f;
	if (_HaveTime) {
		dt = std::clamp(duration<float>(now - _LastTime).count(), 0.0f, 0.1f);
	}
	_LastTime = now;
	_HaveTime = true;
	float const step = dt / RR_FADE_SECONDS;

	for (Entry & e : _Entries) {
		e.Was = e.Active;
		e.Active = false;
	}
	for (size_t i = 0; i < chosen.size(); i++) {
		void const * key = (picks[i].Kind == RR_KIND_PLACE) ? picks[i].Key : chosen[i];
		Entry * entry = NULL;
		for (Entry & e : _Entries) {
			if (e.Key == key) {
				entry = &e;
				break;
			}
		}
		if (entry == NULL) {
			_Entries.emplace_back();
			entry = &_Entries.back();
			entry->Key = key;
			entry->BuiltFrame = -1;
			_MaskDirty = true;
		}
		if (!entry->Was) {
			_MaskDirty = true;
		}
		entry->Active = true;

		if (picks[i].Kind == RR_KIND_PLACE) {
			Pick const & p = picks[i];
			if (entry->BuiltFrame < 0 || entry->Kind != RR_KIND_PLACE || entry->Weapon != p.Weapon || entry->Radius != p.Radius || entry->CX != p.CX || entry->CY != p.CY || entry->Style != p.Style || entry->Strength != p.Strength) {
				if (p.Flat) {
					Build_Em_Geometry(*entry, p);
				} else {
					int gz = 0;
					if (!Ground_Height(p.CX, p.CY, gz)) {
						gz = 0;
					}
					Build_Geometry(*entry, p, Coord(p.CX, p.CY, gz));
					entry->Kind = RR_KIND_PLACE;
				}
				entry->Preview = false;
				entry->Dash = p.Dash;
				entry->Style = p.Style;
				entry->Strength = p.Strength;
				_MaskDirty = true;
			} else if (Frame - entry->ShroudFrame >= RR_SHROUD_FRAMES || Frame < entry->ShroudFrame) {
				Refresh_Shroud(*entry);
				_MaskDirty = true;
			}
			continue;
		}
		if (picks[i].Kind == RR_KIND_EMPULSE || picks[i].Kind == RR_KIND_SENSOR) {
			if (entry->BuiltFrame < 0 || entry->Kind != picks[i].Kind || entry->Preview != picks[i].Preview || entry->Weapon != picks[i].Weapon || entry->Radius != picks[i].Radius || entry->CX != picks[i].CX || entry->CY != picks[i].CY) {
				Build_Em_Geometry(*entry, picks[i]);
				_MaskDirty = true;
			} else if (Frame - entry->ShroudFrame >= RR_SHROUD_FRAMES || Frame < entry->ShroudFrame) {
				Refresh_Shroud(*entry);
				_MaskDirty = true;
			}
			continue;
		}

		Coord const centre = chosen[i]->Center_Coord();
		bool const moved = std::abs(centre.X - entry->CX) + std::abs(centre.Y - entry->CY) >= RR_MOVE_LEPTONS || std::abs(centre.Z - entry->CZ) >= RR_MOVE_LEPTONS;
		if (entry->BuiltFrame < 0 || moved || entry->Weapon != picks[i].Weapon || entry->Preview != picks[i].Preview) {
			Build_Geometry(*entry, picks[i], centre);
			_MaskDirty = true;
		} else if (Frame - entry->ShroudFrame >= RR_SHROUD_FRAMES || Frame < entry->ShroudFrame) {
			Refresh_Shroud(*entry);
			_MaskDirty = true;
		}
	}

	// A selection of several of one kind draws as one outline; the kinds are kept apart.
	int active_of[3] = { 0, 0, 0 };
	int active = 0;
	for (Entry const & e : _Entries) {
		if (e.Active) {
			active_of[e.Kind == RR_KIND_EMPULSE ? 1 : ((e.Kind == RR_KIND_SENSOR || e.Kind == RR_KIND_PLACE) ? 2 : 0)]++;
			active++;
		}
		if (e.Was && !e.Active) {
			_MaskDirty = true;
		}
	}
	if (active != _LastActive) {
		_MaskDirty = true;
		_LastActive = active;
	}
	bool const group_of[3] = { active_of[0] >= 2, active_of[1] >= 2, false };

	// Fade in and out. The artillery tint is only for a lone, deployed unit; the EM pulse's
	// only while a target is being chosen.
	for (size_t i = 0; i < _Entries.size();) {
		Entry & e = _Entries[i];
		bool const em = (e.Kind == RR_KIND_EMPULSE);
		float const target = e.Active ? 1.0f : 0.0f;
		if (e.Alpha < target) {
			e.Alpha = std::min(e.Alpha + step, target);
		} else if (e.Alpha > target) {
			e.Alpha = std::max(e.Alpha - step, target);
		}
		float const fill_target = (e.Kind == RR_KIND_SENSOR || e.Kind == RR_KIND_PLACE) ? 0.0f : em ? ((e.Active && em_targeting) ? 1.0f : 0.0f) : ((e.Active && !group_of[0] && !e.Preview) ? 1.0f : 0.0f);
		if (e.FillAlpha < fill_target) {
			e.FillAlpha = std::min(e.FillAlpha + step, fill_target);
		} else if (e.FillAlpha > fill_target) {
			e.FillAlpha = std::max(e.FillAlpha - step, fill_target);
		}
		if (!e.Active && e.Alpha <= 0.0f) {
			_Entries.erase(_Entries.begin() + (std::ptrdiff_t)i);
			_MaskDirty = true;
			continue;
		}
		i++;
	}
	if (_Entries.empty()) {
		_CursorAlpha = 0.0f;
		return;
	}
	if ((group_of[0] || group_of[1]) && _MaskDirty) {
		Compute_Masks();
	}
	for (Entry & e : _Entries) {
		if (e.Fine != Fine_Places()) {
			Place_Rings(e);
		}
	}

	View view;
	view.W = (float)TacticalRect.Width;
	view.H = (float)TacticalRect.Height;
	view.ScrollX = (float)TacticalMap->TacPixelX - 0.5f;
	view.ScrollY = (float)TacticalMap->TacPixelY - 0.5f;
	Rgb const line = Line_Colour();
	Rgb const fill = Fill_Colour();

	/*
	 * The EM pulse's area of effect at the cursor: only while aiming and only where the cursor
	 * itself says the target is in range, by the same test (What_Action): the powered cannon
	 * nearest the cell (Distance, as the cursor and SuperClass::Place pick it), and the cell
	 * offset to that cannon's position cell inside its whole-cell range. Reads the cursor
	 * position the cursor code reads (Click_Cell_Calc); touches no input handling.
	 */
	bool cursor_ok = false;
	Point2D mouse;
	if (em_targeting && Camera_Zoom_Mouse(mouse)) {
		Cell const cell = Map.Click_Cell_Calc(mouse);
		if (cell != CELL_NONE) {
			BuildingClass * nearest = NULL;
			int nearest_index = -1;
			int best = INT_MAX;
			for (size_t i = 0; i < chosen.size(); i++) {
				if (picks[i].Kind != RR_KIND_EMPULSE) {
					continue;
				}
				int const d = chosen[i]->Distance(&Map[cell]);
				if (d < best) {
					best = d;
					nearest = (BuildingClass *)chosen[i];
					nearest_index = (int)i;
				}
			}
			if (nearest != NULL) {
				int const cells = picks[(size_t)nearest_index].Radius / CELL_LEPTON;
				Cell const from = nearest->PositionCell;
				int const dx = (int)cell.X - (int)from.X;
				int const dy = (int)cell.Y - (int)from.Y;
				WarheadTypeClass const * warhead = picks[(size_t)nearest_index].Weapon->WarheadPtr;
				if (dx * dx + dy * dy < cells * cells && warhead != NULL && warhead->SpreadFactor > 0) {
					cursor_ok = true;
					_CursorCX = (int)cell.X * CELL_LEPTON_W + CELL_LEPTON_W / 2;
					_CursorCY = (int)cell.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2;
					_CursorRadius = (int)warhead->SpreadFactor * CELL_LEPTON;
				}
			}
		}
	}
	if (cursor_ok) {
		_CursorAlpha = std::min(_CursorAlpha + step, 1.0f);
	} else {
		_CursorAlpha = std::max(_CursorAlpha - step, 0.0f);
	}

	// The EM pulse's tint: the union of the cannons' ranges, once.
	{
		static std::vector<std::vector<P2>> em_polys;
		em_polys.clear();
		float em_fill = 0.0f;
		for (Entry const & e : _Entries) {
			if (e.Kind == RR_KIND_EMPULSE && e.FillAlpha > 0.0f) {
				Fill_Entry(view, e, fill, e.FillAlpha, &em_polys);
				em_fill = std::max(em_fill, e.FillAlpha);
			}
		}
		Fill_Union(view, em_polys, fill, RR_EM_FILL_ALPHA * em_fill);
	}

	for (Entry const & e : _Entries) {
		bool const em = (e.Kind == RR_KIND_EMPULSE);
		bool const sensor = (e.Kind == RR_KIND_SENSOR);
		bool const place = (e.Kind == RR_KIND_PLACE);
		// A selected unit draws as part of its group's outline; one fading out as itself.
		bool const use_mask = e.Active && group_of[em ? 1 : ((sensor || place) ? 2 : 0)];
		float const scale = e.Alpha * ((e.Preview || place) ? RR_PREVIEW_SCALE : 1.0f) * (place ? e.Strength : 1.0f);
		Rgb const ring = place ? Place_Colour(line, e.Style) : line;
		bool const dashed = e.Preview || (place && e.Dash);
		if (!em && !sensor && e.FillAlpha > 0.0f && !e.Preview) {
			Fill_Entry(view, e, fill, e.FillAlpha);
		}
		Stroke_Ring(view, e.OAX, e.OAY, e.OVis, e.OMask, use_mask, 1, dashed, RR_MAX_HALF_WIDTH, ring, scale * (use_mask ? RR_GROUP_MAX_ALPHA : RR_MAX_ALPHA));
		if (e.HasMin) {
			Stroke_Ring(view, e.IAX, e.IAY, e.IVis, e.IMask, use_mask, 2, dashed, RR_MIN_HALF_WIDTH, ring, scale * (use_mask ? RR_GROUP_MIN_ALPHA : RR_MIN_ALPHA));
		}
		if (sensor && !e.Preview) {
			Draw_Sensor_Sweep(view, e, line, scale * RR_MAX_ALPHA);
		}
	}
	if (_CursorAlpha > 0.0f) {
		Draw_Cursor_Circle(view, line, RR_EM_CURSOR_ALPHA * _CursorAlpha);
	}
}
