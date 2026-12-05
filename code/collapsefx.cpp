/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "collapsefx.h"

#include "_convert.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_voxel.h"
#include "_weapon.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "collapsemath.h"
#include "dbgprint.h"
#include "draw.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "gpusprite.h"
#include "house.h"
#include "lightcon.h"
#include "ion.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "shapeset.h"
#include "stimer.h"
#include "tactical.h"
#include "voxdrsys.h"
#include "voxel.h"
#include "wallrisemath.h"
#include "turretsink.h"

#include <algorithm>
#include <cmath>
#include <vector>


namespace
{

namespace CL = CollapseMath::Look;

constexpr int MAX_PARTS = 24;			// The body, its bib and doors, and every animation drawn with it (BANIM_COUNT and more).
constexpr int MAX_VOXELS = 3;			// A voxel turret: barrel behind, turret, barrel in front.

enum PartDrawer {
	DRAWER_OBJECT = 0,					// The structure's own palette (house colours or the cell's), as Techno_Draw_Object.
	DRAWER_ANIM = 1						// AnimDrawer, as an animation without a drawer of its own.
};

/*
 * One picture drawn with the structure: the body, the bib (a war factory's front), the door and the floor under it
 * of a factory letting a vehicle out, and each animation standing on it (radar dish, lights, turbines and other
 * upgrades, smokestacks, a turret drawn as a sprite), at its own offset from the body's draw point.
 */
struct Part
{
	ShapeSet const * Shape = nullptr;
	int Frame = 0;
	int ZAdjust = 0;					// Depth offset over the structure's (its height in the world included).
	int Light = 0;						// Brightness the part was drawn with.
	PartDrawer Drawer = DRAWER_OBJECT;
	Point2D Offset;						// Its draw point less the body's, view pixels.
	ZGradientType Grad = ZGRAD_90DEG;
	bool ZWrite = false;
	bool Wreck = false;					// Drawn with the wreck look (the structure's own art; not its lights).
	std::vector<short> Base;			// The frame's lowest opaque row in each column (-1 empty), frame rect rows.
	int Top = 0;						// The frame's highest opaque row in its rect.
};

/*
 * A voxel turret (BuildingClass::Draw_Extras: a deployed Tick Tank or artillery): the model, its pose and where it
 * sits, rendered again each frame as a projectile's model is (BulletClass::Draw_Voxel), since the structure is gone.
 */
struct VoxelPart
{
	VoxelDataStruct const * Data = nullptr;
	Matrix3D Matrix;
	Point2D Offset;
	int ZAdjust = 0;
	int Light = 0;
};

struct Collapse
{
	int StartFrame = 0;
	Coord Draw;							// BuildingClass::Render_Coord: the point its picture is centred on.
	Coord Centre;
	Cell At;							// BuildingClass::PositionCell, for its cell drawer.
	int Scheme = -1;					// House colour scheme (-1: the cell drawer, a terrain-palette structure).
	int W = 1;
	int H = 1;
	CollapseMath::Kind Kind = CollapseMath::KIND_SMALL;
	uint32_t Seed = 0;
	int PartCount = 0;
	Part Parts[MAX_PARTS];				// Parts[0] is the body.
	int VoxelCount = 0;
	VoxelPart Voxels[MAX_VOXELS];
	bool ZShape = true;					// The body is drawn against the building z-shape (narrower than 6 cells).
	Point2D ZPoint;						// ... at this offset (BuildingClass::Draw_It).
	int Top = 0;						// The body frame's highest opaque row ...
	int Bottom = 0;						// ... and its lowest.
	int Span = 0;						// Pixels the whole picture sinks by (collapsemath.h Sink_Span).
	Rect Body;							// The body frame's rectangle in its shape.
	int ShapeW = 0;
	int ShapeH = 0;
};

std::vector<Collapse> _Collapses;


// What the player may see at a point (as damagefx.cpp): in the local radar, mapped, not fogged.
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


float Clock(void)
{
	return static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 10000.0));
}


// Seconds of game time since the structure died, between game frames.
float Seconds(Collapse const & c)
{
	return (static_cast<float>(Frame - c.StartFrame) + RenderInterp::Alpha()) / static_cast<float>(TICKS_PER_SECOND);
}


bool Skips(BuildingTypeClass const & type)
{
	return type.IsInvisibleInGame || type.IsWall || type.IsLaserFence || type.IsLaserFencePost || type.IsFirestormWall || type.IsGate;
}


// Reads a part's frame: its lowest opaque row in each column and its highest row. False for an empty frame.
bool Read_Profile(Part & part)
{
	ShapeSet const * shape = part.Shape;
	if (shape == nullptr || part.Frame < 0 || part.Frame >= shape->Get_Count()) {
		return false;
	}
	Rect const rect = shape->Get_Rect(part.Frame);
	unsigned char const * data = static_cast<unsigned char const *>(shape->Get_Data(part.Frame));
	if (data == nullptr || rect.Width <= 0 || rect.Height <= 0 || rect.Width > 2048 || rect.Height > 2048) {
		return false;
	}
	part.Base.assign(static_cast<size_t>(rect.Width), -1);
	part.Top = shape->Is_RLE_Compressed(part.Frame)
		? WallRiseMath::Profile_Rle(data, rect.Width, rect.Height, part.Base.data())
		: WallRiseMath::Profile_Plain(data, rect.Width, rect.Height, part.Base.data());
	return part.Top >= 0;
}


bool Read_Body(Collapse & c)
{
	Part & body = c.Parts[0];
	if (!Read_Profile(body)) {
		return false;
	}
	c.Top = body.Top;
	c.Bottom = -1;
	for (short const base : body.Base) {
		c.Bottom = std::max(c.Bottom, static_cast<int>(base));
	}
	c.Body = body.Shape->Get_Rect(body.Frame);
	c.ShapeW = body.Shape->Get_Width();
	c.ShapeH = body.Shape->Get_Height();
	return c.Bottom >= c.Top;
}


// The palette the body is drawn with, found again each frame as TechnoClass::Object_Converter finds it.
ConvertClass * Body_Converter(Collapse const & c)
{
	if (c.Scheme >= 0) {
		if (c.Scheme < ColorSchemes.Count() && ColorSchemes[c.Scheme] != nullptr && ColorSchemes[c.Scheme]->Converter != nullptr) {
			return ColorSchemes[c.Scheme]->Converter;
		}
		return nullptr;
	}
	CellClass & cell = Map[c.At];
	if (cell.Drawer == nullptr) {
		cell.Init_Drawer();
	}
	return cell.Drawer;
}


/*
 * One part's picture drawn in vertical bands of the body (collapsemath.h), each moved down by how far its band has
 * sunk and cut at the lowest base line under it (the body's or the part's own, whichever is lower), as WallRise::Draw
 * lowers a wall, so it goes down into its footprint. The depth stays the standing structure's (WallRiseMath::Depth_Offset).
 */
void Draw_Part(Collapse const & c, Part const & part, ConvertClass & convert, bool body, float t, int lean, int height_offset)
{
	ShapeSet const * shape = part.Shape;
	Rect const rect = shape->Get_Rect(part.Frame);
	if (rect.Width <= 0 || rect.Height <= 0) {
		return;
	}
	Point2D point(0, 0);
	TacticalMap->Coord_To_Pixel(c.Draw, point);
	Rect const & clip = TacticalRect;
	bool const rle = shape->Is_RLE_Compressed(part.Frame);
	int const px = point.X + part.Offset.X;
	int const py = point.Y + part.Offset.Y;
	int const left = clip.X + px - shape->Get_Width() / 2 + rect.X;
	int const top = clip.Y + py - shape->Get_Height() / 2 + rect.Y;
	int const body_left = clip.X + point.X - c.ShapeW / 2 + c.Body.X;
	int const body_top = clip.Y + point.Y - c.ShapeH / 2 + c.Body.Y;
	int const width = c.Body.Width;
	ShapeSet const * zshape = (body && c.ZShape) ? static_cast<ShapeSet const *>(BuildingTypeClass::BuildingZShape) : nullptr;
	ShapeFlags_Type const flags = ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD | (part.ZWrite ? SHAPE_ZWRITE : 0));

	for (int column = 0; column < rect.Width;) {
		int const band = CollapseMath::Band_Of(left + column - body_left, width);
		// The run of this part's columns in the same band, cut at the lowest base row under it.
		int run = 1;
		while (column + run < rect.Width && CollapseMath::Band_Of(left + column + run - body_left, width) == band) {
			run++;
		}
		int base = -1;
		for (int x = std::max(0, left + column - body_left); x < std::min(width, left + column + run - body_left); x++) {
			base = std::max(base, static_cast<int>(c.Parts[0].Base[static_cast<size_t>(x)]));
		}
		int cut_row = body_top + ((base >= 0) ? base : c.Bottom);
		if (!body) {
			int own = -1;
			for (int x = column; x < column + run && x < static_cast<int>(part.Base.size()); x++) {
				own = std::max(own, static_cast<int>(part.Base[static_cast<size_t>(x)]));
			}
			if (own >= 0) {
				cut_row = std::max(cut_row, top + own);
			}
		}
		int const sink = CollapseMath::Sink_Px(c.Kind, t, c.Seed, band, width, c.Span);
		if (top + sink <= cut_row) {
			Rect const window = Intersect(clip, Rect(left + lean + column, top, run, cut_row - top + 1));
			if (window.Is_Valid()) {
				int const cut = std::max(0, (top + sink + rect.Height) - (window.Y + window.Height));
				Point2D const at(clip.X + px + lean - window.X, clip.Y + py + sink - window.Y);
				int const z = height_offset + WallRiseMath::Depth_Offset(sink, cut, rle);
				Draw_Shape(*LogicalSurface, convert, shape, part.Frame, at, window, flags, nullptr, z, part.Grad, part.Light, zshape, 0, c.ZPoint);
			}
		}
		column += run;
	}
}


/*
 * A voxel turret rendered again (as BulletClass::Draw_Voxel renders a projectile's model) and drawn with the band of
 * the body under its draw point: moved down by how far that band has sunk and cut at the body's base line there.
 */
void Draw_Voxel_Part(Collapse const & c, VoxelPart const & part, ConvertClass & convert, float t, int lean, int height_offset)
{
	VoxelLibrary * voxlib = part.Data->VoxLib;
	MotionLibrary * motlib = part.Data->MotLib;
	if (voxlib == nullptr || voxlib->Load_Failed()) {
		return;
	}
	Point2D point(0, 0);
	TacticalMap->Coord_To_Pixel(c.Draw, point);
	Rect const & clip = TacticalRect;
	int const body_left = clip.X + point.X - c.ShapeW / 2 + c.Body.X;
	int const body_top = clip.Y + point.Y - c.ShapeH / 2 + c.Body.Y;
	int const width = c.Body.Width;
	int const x = clip.X + point.X + part.Offset.X;
	int const band = CollapseMath::Band_Of(x - body_left, width);
	int const column = std::clamp(x - body_left, 0, width - 1);
	int const base = c.Parts[0].Base[static_cast<size_t>(column)];
	int const cut_row = body_top + ((base >= 0) ? base : c.Bottom);
	int const sink = CollapseMath::Sink_Px(c.Kind, t, c.Seed, band, width, c.Span);

	VoxelDrawSystem::Precalculate_Light(voxlib, 0, 0, part.Matrix, VoxelLightSource);
	VoxelDrawSystem::Reset();
	for (unsigned layer = 0; layer < voxlib->Get_Layer_Count(); layer++) {
		Matrix3D const matrix = (motlib != nullptr) ? part.Matrix * motlib->Get_Layer_Matrix(layer, 0) : part.Matrix;
		VoxelDrawSystem::Prep_For_Object(voxlib, layer, 0, VoxelCameraMatrix * matrix);
	}
	SurfaceRegion const region = VoxelDrawSystem::Render();
	Point2D const at = region.Point + Point2D(point.X + part.Offset.X + lean, point.Y + part.Offset.Y + sink);
	Rect const window = Intersect(clip, Rect(clip.X, clip.Y, clip.Width, std::max(0, cut_row - clip.Y + 1)));
	if (!window.Is_Valid() || at.Y + clip.Y > cut_row) {
		return;
	}
	ShapeFlags_Type const flags = ShapeFlags_Type(SHAPE_ALPHA | SHAPE_ZGRAD);
	Blit_Block(*LogicalSurface, convert, *VoxelDrawSystem::Get_Surface(), region.Bounds, at, window, nullptr, convert.Blitter_From_Flags(flags),
		height_offset + sink, ZGRAD_90DEG, part.Light);
}


void Draw_Picture(Collapse const & c, float t)
{
	ConvertClass * convert = Body_Converter(c);
	if (convert == nullptr) {
		return;
	}
	int const zlepton = -Tactical::Z_Lepton_To_Pixel(c.Draw.Z);
	float const mid = CollapseMath::Band_Sink(c.Kind, t, CollapseMath::Band_Start(c.Kind, 0.0f, c.Seed, 0), c.Seed, 0);
	int const rise = (c.Bottom - c.Top) - CollapseMath::FOOT_PX_PER_CELL * (c.W + c.H);
	int const lean = static_cast<int>(std::lround(CollapseMath::Lean_Px(c.Kind, mid, rise, c.Seed)));

	// The wreck look of the damage pass (fs_gpusprite.sc Damage_Colour, metal at full damage) on the structure's own art.
	float ax, ay;
	Project(c.Centre, ax, ay);
	float params[8] = {};
	params[0] = 1.2f;
	params[1] = std::min(0.999f, CollapseMath::Hash01(c.Seed, 77u));
	params[2] = ax;
	params[3] = ay;
	for (int i = 0; i < c.PartCount; i++) {
		Part const & part = c.Parts[i];
		ConvertClass * pconvert = (part.Drawer == DRAWER_OBJECT) ? convert : AnimDrawer;
		if (pconvert == nullptr) {
			continue;
		}
		GpuSprite_Set_Damage(part.Wreck ? params : nullptr);
		Draw_Part(c, part, *pconvert, i == 0, t, lean, zlepton + part.ZAdjust - 2);
	}
	GpuSprite_Set_Damage(nullptr);
	for (int i = 0; i < c.VoxelCount; i++) {
		Draw_Voxel_Part(c, c.Voxels[i], *convert, t, lean, zlepton + c.Voxels[i].ZAdjust - 2);
	}
}


void Puff(float x, float y, float rad, float a, float r, float g, float b, uint32_t seed, float age, float now, float z)
{
	GpuCfxShape s;
	s.List = GPU_CFX_WORLD;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_PUFF;
	s.Seed = CollapseMath::Hash01(seed, 5u);
	s.Age = std::clamp(age, 0.0f, 1.0f);
	s.Time = now;
	s.R = r;
	s.G = g;
	s.B = b;
	s.A = std::clamp(a, 0.0f, 1.0f);
	s.P[0] = rad;
	s.P[2] = 0.75f;
	// Dust and smoke stand in the air: their depth follows an upright surface through the anchor, so the ground or a
	// rise behind the wreck does not cut their upper part off.
	s.Upright = true;
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.8f, z);
}


/*
 * Dust rolling out round the footprint and billowing off the falling top, dark pieces flung off it, and smoke rising
 * from the wreck for a long while after. The dust is the colour of the ground: grey-tan, pale on snow; the smoke is
 * dark grey and drifts with the wind.
 */
void Draw_Dust(Collapse const & c, float t)
{
	float const level = CollapseMath::Dust_Level(t);
	float const now = Clock();
	bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
	float const dr = snow ? 0.74f : 0.46f;
	float const dg = snow ? 0.75f : 0.43f;
	float const db = snow ? 0.78f : 0.38f;
	int const cells = c.W * c.H;
	float const u = std::clamp((t - CL::DELAY_S) / CL::DUST_S, 0.0f, 1.0f);
	float const grow = 1.0f - (1.0f - u) * (1.0f - u);
	float const size = 1.0f + 0.10f * std::sqrt(static_cast<float>(cells));
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);

	if (level > 0.0f) {
		int const skirt = CollapseMath::Skirt_Puffs(cells);
		float const perimeter = 2.0f * static_cast<float>(c.W + c.H);
		Coord const corner = Coord(c.At, 0) - Coord(CELL_LEPTON_W / 2, CELL_LEPTON_H / 2, 0);
		for (int i = 0; i < skirt; i++) {
			// A walk round the footprint's four sides in cells from its top corner, pushed out as the dust spreads.
			float p = perimeter * (static_cast<float>(i) + CollapseMath::Hash01(c.Seed, 200u + i)) / static_cast<float>(skirt);
			float fx, fy;
			if (p < c.W) { fx = p; fy = 0.0f; }
			else if ((p -= c.W) < c.H) { fx = static_cast<float>(c.W); fy = p; }
			else if ((p -= c.H) < c.W) { fx = static_cast<float>(c.W) - p; fy = static_cast<float>(c.H); }
			else { p -= c.W; fx = 0.0f; fy = static_cast<float>(c.H) - p; }
			float const push = 1.0f + 0.45f * grow;
			Coord at = corner;
			at.X += static_cast<int>((0.5f * c.W + (fx - 0.5f * c.W) * push) * CELL_LEPTON_W);
			at.Y += static_cast<int>((0.5f * c.H + (fy - 0.5f * c.H) * push) * CELL_LEPTON_H);
			at.Z = Map.Get_Height_GL(at);
			if (!Visible(at)) {
				continue;
			}
			float x, y;
			Project(at, x, y);
			float const rad = (CL::SKIRT_PX + CL::SKIRT_GROW_PX * grow * (0.8f + 0.4f * CollapseMath::Hash01(c.Seed, 300u + i))) * size;
			// The depth of the ground it stands on: one row nearer for each row its anchor rose.
			Puff(x + east * 10.0f * grow, y - CL::SKIRT_RISE_PX * grow, rad, CL::DUST_A * level, dr, dg, db, c.Seed + 400u + i, u, now, Depth(at, 4.0f + CL::SKIRT_RISE_PX * grow));
		}
	}

	float x0, y0;
	Project(c.Centre, x0, y0);
	float const tall = static_cast<float>(c.Span);
	float const width = static_cast<float>(c.Body.Width);

	// Smoke: puffs leaving the wreck one after another, rising, spreading, thinning and drifting downwind.
	int const puffs = CollapseMath::Smoke_Puffs(cells);
	for (int i = 0; i < puffs; i++) {
		float age = 0.0f;
		float born = 0.0f;
		int cycle = 0;
		if (!CollapseMath::Smoke_Puff(t, i, puffs, age, born, cycle)) {
			continue;
		}
		float const strength = CollapseMath::Smoke_Level(born);
		if (strength <= 0.0f) {
			continue;
		}
		uint32_t const seed = c.Seed + 1500u + static_cast<uint32_t>(i) * 97u + static_cast<uint32_t>(cycle) * 7919u;
		float const sx = x0 + (CollapseMath::Hash01(seed, 1u) - 0.5f) * width * 0.6f;
		float const sy = y0 - 4.0f - 6.0f * CollapseMath::Hash01(seed, 2u);
		float const rise = CL::SMOKE_RISE_PX * (0.8f + 0.4f * CollapseMath::Hash01(seed, 3u)) * (1.0f - (1.0f - age) * (1.0f - age) * 0.6f) * age;
		float const drift = east * CL::SMOKE_DRIFT_PX * age * age + 6.0f * std::sin(6.2832f * (age + CollapseMath::Hash01(seed, 4u)));
		float const rad = (CL::SMOKE_PX + CL::SMOKE_GROW_PX * std::sqrt(age)) * size;
		float const a = CL::SMOKE_A * strength * std::min(1.0f, age / 0.12f) * (1.0f - age) * (1.0f - age * 0.3f);
		float const grey = 0.20f + 0.08f * age;
		Puff(sx + drift, sy - rise, rad, a, grey, grey * 0.97f, grey * 0.94f, seed, age, now, Depth(c.Centre, 14.0f + std::max(0.0f, y0 - (sy - rise))));
	}

	float const fall_t = t - CL::DELAY_S;
	if (fall_t <= 0.0f || fall_t >= CL::BILLOW_S) {
		return;
	}
	int const billows = CollapseMath::Billows(cells);
	float const bu = fall_t / CL::BILLOW_S;
	for (int i = 0; i < billows; i++) {
		float const sx = x0 + (CollapseMath::Hash01(c.Seed, 500u + i) - 0.5f) * width * 0.8f;
		float const sy = y0 - tall * (0.15f + 0.3f * CollapseMath::Hash01(c.Seed, 600u + i)) * (1.0f - bu);
		float const rad = (CL::BILLOW_PX + CL::BILLOW_GROW_PX * std::sqrt(bu)) * size;
		float const a = CL::DUST_A * 0.85f * (1.0f - bu) * (1.0f - 0.5f * bu) * std::min(1.0f, fall_t / 0.25f);
		float const by = sy - CL::BILLOW_RISE_PX * bu;
		Puff(sx + east * 16.0f * bu, by, rad, a, dr * 0.9f, dg * 0.9f, db * 0.9f, c.Seed + 700u + i, bu, now, Depth(c.Centre, 10.0f + std::max(0.0f, y0 - by)));
	}
	int const chunks = CollapseMath::Chunks(cells);
	for (int i = 0; i < chunks; i++) {
		float const ct = fall_t - 0.4f * CollapseMath::Hash01(c.Seed, 800u + i);
		if (ct <= 0.0f || ct >= CL::CHUNK_S) {
			continue;
		}
		float const vx = (2.0f * CollapseMath::Hash01(c.Seed, 900u + i) - 1.0f) * CL::CHUNK_VX;
		float const vy = -CL::CHUNK_VY * (0.3f + 0.7f * CollapseMath::Hash01(c.Seed, 1000u + i));
		float const sx = x0 + (CollapseMath::Hash01(c.Seed, 1100u + i) - 0.5f) * width * 0.8f;
		float const sy = y0 - tall * (0.3f + 0.5f * CollapseMath::Hash01(c.Seed, 1200u + i));
		float const px = sx + vx * ct;
		float const py = std::min(sy + vy * ct + 0.5f * CL::CHUNK_G * ct * ct, y0 + 6.0f);
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_GLOW;
		s.Seed = CollapseMath::Hash01(c.Seed, 1300u + i);
		s.Time = now;
		s.R = 0.16f;
		s.G = 0.15f;
		s.B = 0.14f;
		s.A = 0.9f * (1.0f - ct / CL::CHUNK_S);
		s.P[1] = 1.0f;
		float const rad = 1.2f + 1.0f * CollapseMath::Hash01(c.Seed, 1400u + i);
		GpuCfx_Box(s, px + 0.5f, py + 0.5f, rad, rad, Depth(c.Centre, 12.0f));
	}
}

}


namespace
{

// A part drawn as Techno_Draw_Object draws it (the structure's palette), at the body's draw point.
bool Add_Object_Part(Collapse & c, ShapeSet const * shape, int frame, int zadjust, ZGradientType grad, bool zwrite, int light)
{
	if (shape == nullptr || c.PartCount >= MAX_PARTS || shape->Get_Count() <= 0) {
		return false;
	}
	Part & part = c.Parts[c.PartCount];
	part.Shape = shape;
	part.Frame = std::clamp(frame, 0, shape->Get_Count() - 1);
	part.ZAdjust = zadjust;
	part.Light = light;
	part.Drawer = DRAWER_OBJECT;
	part.Grad = grad;
	part.ZWrite = zwrite;
	part.Wreck = true;
	if (!Read_Profile(part)) {
		return false;
	}
	c.PartCount++;
	return true;
}


// A part drawn as AnimClass::Draw_It draws one of the structure's animations, at the animation's own place.
bool Add_Anim_Part(Collapse & c, BuildingClass const & building, AnimClass const & anim)
{
	AnimTypeClass const * type = anim.Class;
	if (type == nullptr || type->IsTiled || anim.Delay != 0 || c.PartCount >= MAX_PARTS) {
		return false;
	}
	ShapeSet const * shape = static_cast<ShapeSet const *>(anim.Get_Image_Data());
	int const frame = type->Start + anim.Fetch_Stage();
	if (shape == nullptr || frame < 0 || frame >= shape->Get_Count()) {
		return false;
	}
	Part & part = c.Parts[c.PartCount];
	part.Shape = shape;
	part.Frame = frame;
	// AnimClass::Draw_It: ZAdjust + YDrawOffset less its own height; Draw_Picture adds the structure's height back.
	part.ZAdjust = anim.ZAdjust + type->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(anim.Height) + TacticalMap->Z_Lepton_To_Pixel(c.Draw.Z);
	part.Offset = TacticalMap->Coord_To_Pixel_Absolute(anim.Render_Coord()) - TacticalMap->Coord_To_Pixel_Absolute(building.Render_Coord()) + Point2D(0, type->YDrawOffset);
	part.Grad = type->IsFlat ? ZGRAD_GROUND : ZGRAD_90DEG;
	part.ZWrite = false;
	part.Wreck = false;
	if (anim.AlternativeDrawer != nullptr && c.Scheme >= 0) {
		part.Drawer = DRAWER_OBJECT;
		part.Light = type->IsUseNormalLight ? NORMAL_LIGHT : static_cast<int>(anim.AlternativeBrightness);
	} else {
		part.Drawer = DRAWER_ANIM;
		part.Light = type->IsUseNormalLight ? NORMAL_LIGHT : Map[anim.Render_Coord().As_Cell()].TileBrightness;
	}
	if (!Read_Profile(part)) {
		return false;
	}
	c.PartCount++;
	return true;
}


void Add_Voxel(Collapse & c, VoxelDataStruct const & data, Matrix3D const & matrix, Point2D const & offset, int zadjust, int light)
{
	if (data.VoxLib == nullptr || c.VoxelCount >= MAX_VOXELS) {
		return;
	}
	VoxelPart & v = c.Voxels[c.VoxelCount++];
	v.Data = &data;
	v.Matrix = Get_Isometric_View_Matrix() * matrix;
	v.Offset = offset;
	v.ZAdjust = zadjust;
	v.Light = light;
}


// The voxel turret and barrel as BuildingClass::Draw_Extras poses them (a deployed Tick Tank or artillery).
void Add_Voxel_Turret(Collapse & c, BuildingClass const & building)
{
	BuildingTypeClass const & type = *building.Class;
	// A lowered laser turret is where its drawing last put it (turretsink.h).
	TurretSinkLogic::Pose const sink = TurretSink::Pose(&building);
	if (sink.TurretHidden) {
		return;
	}
	Point2D const at = type.AnimData[BANIM_TURRET].Location + Point2D(0, sink.TurretDrop);
	int const light = building.Apparent_Brightness(Map[c.At].TileBrightness);
	WeaponDataStruct const * weapon = building.Get_Class_Weapon_Data(0);
	if (type.IsTurretAnimAVoxel) {
		int const zadjust = type.AnimData[BANIM_TURRET].ZAdjust;
		Matrix3D matrix;
		matrix.Make_Identity();
		Vector3 flh(0.0f, 0.0f, 0.0f);
		if (weapon != nullptr) {
			flh = Vector3(static_cast<float>(weapon->FireFLH.X / (type.TurretNotExportedOnGround ? -8 : 8)), 0.0f, static_cast<float>(weapon->FireFLH.Z / (type.TurretNotExportedOnGround ? -8 : 8)));
		}
		bool const has_barrel = type.AuxVoxel2.VoxLib != nullptr && type.AuxVoxel2.MotLib != nullptr;
		if (type.AuxVoxel.VoxLib != nullptr) {
			matrix.Rotate_Z(VoxelFacing::Exact_Radian(building.PrimaryFacing.Current()));
			matrix.Translate_X(type.TurretOffset / 8);
			if (building.IsInRecoilState) {
				matrix.Translate_X(-2);
			}
			Matrix3D barrel = matrix;
			Vector3 const shift(matrix.Get_X_Translation(), matrix.Get_Y_Translation(), matrix.Get_Z_Translation());
			barrel.Translate(-shift);
			if (type.TurretNotExportedOnGround) {
				barrel.Translate(-flh);
			}
			barrel.Rotate_Y(-(building.BarrelPitch.Current().As_Radian32()));
			barrel.Translate(flh);
			barrel.Translate(shift);
			int const dir4 = building.PrimaryFacing.Current().As_Dir4();
			bool const barrel_behind = dir4 <= 0 || dir4 >= 3;
			if (has_barrel && barrel_behind) {
				Add_Voxel(c, type.AuxVoxel2, barrel, at, zadjust, light);
			}
			Add_Voxel(c, type.AuxVoxel, matrix, at, zadjust, light);
			if (has_barrel && !barrel_behind) {
				Add_Voxel(c, type.AuxVoxel2, barrel, at, zadjust, light);
			}
		} else if (has_barrel) {
			matrix.Rotate_Z(VoxelFacing::Exact_Radian(building.PrimaryFacing.Current()));
			if (type.TurretNotExportedOnGround) {
				matrix.Translate(-flh);
			}
			matrix.Rotate_Y(-(building.BarrelPitch.Current().As_Radian32()));
			matrix.Translate(flh);
			Add_Voxel(c, type.AuxVoxel2, matrix, at, zadjust, light);
		}
	} else if (type.IsBarrelAnimAVoxel && type.AuxVoxel2.VoxLib != nullptr && type.AuxVoxel2.MotLib != nullptr) {
		Add_Voxel(c, type.AuxVoxel2, building.Get_Barrel_Matrix(), at, -21, light);
	}
}

}


void CollapseFX::Building_Removed(BuildingClass const & building)
{
	if (!Options.BuildingCollapse || !GpuSprite_Skip_Cpu || TacticalMap == nullptr || building.Class == nullptr || building.IsInLimbo) {
		return;
	}
	BuildingTypeClass const & type = *building.Class;
	if (Skips(type) || building.Strength != 0 || building.Get_Mission() == MISSION_DECONSTRUCTION || !Visible(building.Center_Coord())) {
		return;
	}
	if (MainWindow && !Debug_Map && building.Visual_Character() == VISUAL_HIDDEN) {
		return;
	}
	bool const unloading = building.Get_Mission() == MISSION_UNLOAD;
	ShapeSet const * shape = static_cast<ShapeSet const *>(building.Get_Image_Data());
	int body_zadjust = type.NormalZAdjust;
	if (unloading && type.DeployingAnim != nullptr) {
		// A factory letting a vehicle out is drawn with its deploying picture (BuildingClass::Draw_It).
		shape = type.DeployingAnim;
		body_zadjust = 0;
	}
	if (shape == nullptr || shape->Get_Count() <= 0) {
		return;
	}
	Collapse c;
	c.StartFrame = Frame;
	c.Draw = building.Render_Coord();
	c.Centre = building.Center_Coord();
	c.At = building.PositionCoord.As_Cell();
	c.Scheme = (!type.IsTerrainPalette && building.House != nullptr) ? building.House->Scheme : -1;
	c.W = std::max(1, type.Width());
	c.H = std::max(1, type.Height());
	c.Seed = static_cast<uint32_t>(building.ID) * 2654435761u + 0x5BD1E995u;
	c.ZShape = type.Width() < 6;
	c.ZPoint = Point2D(144, 172) + type.ZShapePointMove;
	c.ZPoint -= TacticalMap->Coord_To_Pixel_Absolute(Coord(type.Width() * CELL_LEPTON - CELL_LEPTON, type.Height() * CELL_LEPTON - CELL_LEPTON, 0));

	// The last picture the structure was drawn with (BuildingClass::Draw_It), lit as TechnoClass::Techno_Draw_Object lit it.
	int shapenum = building.Shape_Number();
	if (!unloading) {
		TurretSink::Body(&building, shape, shapenum);
	}
	int const brightness = IonStormClass::Night_Object_Brightness(Map[c.At].TileBrightness + type.ExtraLight);
	Part & body = c.Parts[0];
	body.Shape = shape;
	body.Frame = (shapenum < shape->Get_Count() / 2) ? shapenum : shape->Get_Count() / 2;
	body.ZAdjust = body_zadjust;
	body.Light = brightness;
	body.ZWrite = true;
	body.Wreck = true;
	c.PartCount = 1;
	if (!Read_Body(c)) {
		return;
	}
	bool const damaged = building.HealthRatio <= Rule->ConditionYellow;
	// The bib (a war factory's front, laid over the vehicle leaving it) and, while a vehicle leaves, the floor under the
	// door and the door itself (BuildingClass::Draw_It, Draw_Extras).
	bool const bib = building.BState != BSTATE_CONSTRUCTION && Add_Object_Part(c, type.BibShape, shapenum, -1, ZGRAD_GROUND, true, brightness);
	bool const under = unloading && Add_Object_Part(c, type.UnderDoorAnim, damaged ? 1 : 0, 0, ZGRAD_GROUND, true, brightness);
	bool door = false;
	if (unloading && type.DoorAnim != nullptr && type.DoorStages > 0) {
		DoorClass const & d = building.Door;
		if (d.Is_Door_Closed() || d.Is_Door_Opening() || d.Is_Door_Closing() || d.Is_Door_Open()) {
			int frame = static_cast<int>(d.Percent_Complete() * type.DoorStages);
			if (d.Is_Door_Closing()) {
				frame = type.DoorStages - frame;
			}
			if (d.Is_Door_Closed()) {
				frame = 0;
			}
			frame = std::clamp(frame, 0, type.DoorStages - 1);
			if (damaged && type.IsDamagedDoor) {
				frame += type.DoorStages;
			}
			door = Add_Object_Part(c, type.DoorAnim, frame, -5, ZGRAD_GROUND, false, IonStormClass::Night_Object_Brightness(Map[c.At].TileBrightness));
		}
	}
	// Every animation standing on it or laid round it at its own offset: a radar dish, lights, turbines and the other
	// upgrades (an upgrade is drawn as one of the structure's animations), smokestacks, a turret drawn as a sprite.
	int anims = 0;
	for (int i = 0; i < BANIM_COUNT; i++) {
		AnimClass const * anim = building.Anims[i];
		if (anim == nullptr) {
			continue;
		}
		// A voxel barrel's sprite turret is kept hidden and drawn by Draw_Extras; every other hidden one is not drawn.
		bool const turret_sprite = i == BANIM_TURRET && type.IsBarrelAnimAVoxel;
		if (anim->Is_Invisible() && !turret_sprite) {
			continue;
		}
		if (Add_Anim_Part(c, building, *anim)) {
			anims++;
		}
	}
	Add_Voxel_Turret(c, building);

	// The whole picture sinks from its highest part down to the body's base line.
	int parts_top = c.Top;
	for (int i = 1; i < c.PartCount; i++) {
		Part const & part = c.Parts[i];
		Rect const r = part.Shape->Get_Rect(part.Frame);
		parts_top = std::min(parts_top, (part.Offset.Y - part.Shape->Get_Height() / 2 + r.Y + part.Top) - (-c.ShapeH / 2 + c.Body.Y));
	}
	for (int i = 0; i < c.VoxelCount; i++) {
		parts_top = std::min(parts_top, (c.Voxels[i].Offset.Y - 30) - (-c.ShapeH / 2 + c.Body.Y));
	}
	c.Span = CollapseMath::Sink_Span(c.Top, c.Bottom, parts_top);
	c.Kind = CollapseMath::Kind_Of(c.W, c.H, c.Bottom - c.Top);
	DebugString("[COLLAPSE] %s %dx%d art %d px tall, kind %d, %d parts (bib %d, under door %d, door %d, anims %d, upgrades %d), %d voxels, sinks %d px\n",
		type.IniName.c_str(), c.W, c.H, c.Bottom - c.Top, static_cast<int>(c.Kind), c.PartCount, bib ? 1 : 0, under ? 1 : 0, door ? 1 : 0, anims,
		building.UpgradeLevel, c.VoxelCount, c.Span);
	if (static_cast<int>(_Collapses.size()) >= CL::MAX_COLLAPSES) {
		_Collapses.erase(_Collapses.begin());
	}
	_Collapses.push_back(std::move(c));
}


void CollapseFX::Draw(void)
{
	if (_Collapses.empty()) {
		return;
	}
	for (size_t i = 0; i < _Collapses.size();) {
		Collapse const & c = _Collapses[i];
		float const t = Seconds(c);
		if (t < -1.0f || t > CollapseMath::Life(c.Kind) || !Options.BuildingCollapse) {
			_Collapses.erase(_Collapses.begin() + static_cast<std::ptrdiff_t>(i));
			continue;
		}
		i++;
	}
	if (!GpuSprite_Skip_Cpu || !GpuCfx_Recording() || TacticalMap == nullptr || LogicalSurface == nullptr) {
		return;
	}
	for (Collapse const & c : _Collapses) {
		if (!Visible(c.Centre)) {
			continue;
		}
		float const t = std::max(0.0f, Seconds(c));
		Draw_Picture(c, t);
		Draw_Dust(c, t);
	}
}


void CollapseFX::Clear(void)
{
	_Collapses.clear();
}
