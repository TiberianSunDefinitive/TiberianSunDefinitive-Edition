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
#include "flightdynamics.h"

#include "_convert.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_voxel.h"
#include "_weapon.h"
#include "accessoptions.h"
#include "aircraft.h"
#include "ambience.h"
#include "airctype.h"
#include "anim.h"
#include "animtype.h"
#include "artfile.h"
#include "building.h"
#include "building3d.h"
#include "buildingcover.h"
#include "foundryart.h"
#include "builtype.h"
#include "ccfile.h"
#include "cell.h"
#include "collapsemath.h"
#include "collapsesurf.h"
#include "combat.h"
#include "dambreakmath.h"
#include "damagelook.h"
#include "data.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "edgescenery.h"
#include "draw.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "cfxfragment.h"
#include "gpulight.h"
#include "gpumaterial.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "hdpictures.h"
#include "hovertilt.h"
#include "house.h"
#include "ilocos.h"
#include "ion.h"
#include "isotype.h"
#include "lightcon.h"
#include "meshwreck.h"
#include "renderinterp.h"
#include "reversemove.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "shaderfx.h"
#include "shapeset.h"
#include "spritefx.h"
#include "stimer.h"
#include "tactical.h"
#include "tiberium.h"
#include "tc_engine_glue.h"
#include "turretsink.h"
#include "unit.h"
#include "unittype.h"
#include "vanimtype.h"
#include "vehicle3d.h"
#include "voxmeta.h"
#include "voxdrsys.h"
#include "voxel.h"
#include "wallrisemath.h"
#include "warhead.h"
#include "waterdisp.h"
#include "waterdispmath.h"
#include "weapon.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

// tactical.cpp: the light pass's body box, as the boxes a structure breaks by (collapsesurf.h).
bool Collapse_Body_Box(BuildingClass const & building, CollapseSurf::Box & out);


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
	bool IsGroundFlat = false;			// Ground bib / under-door pad: stays flat on ground rather than toppling/flying.
	std::vector<short> Base;			// The frame's lowest opaque row in each column (-1 empty), frame rect rows.
	int Top = 0;						// The frame's highest opaque row in its rect.
	ShapeSet const * Stock = nullptr;	// For a picture only the HD artwork has: the 1999 one it stands in for,
	int StockFrame = 0;					// and its frame.
	int StockZAdjust = 0;				// The body's depth offset with its 1999 picture.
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

struct DebrisRgb
{
	float R = 0.44f;
	float G = 0.42f;
	float B = 0.39f;
};

struct DebrisFragment
{
	float RelX = 0.0f;					// Initial screen offset (px) from c.Centre.
	float RelY = 0.0f;
	float Rx = 3.6f;					// Irregular masonry/steel half-width (px).
	float Ry = 2.8f;					// Irregular masonry/steel half-height (px).
	float R = 0.44f;
	float G = 0.42f;
	float B = 0.39f;
	float SpinRate = 4.0f;
	float SpinPhase = 0.0f;
	bool IsTibCrystal = false;			// Sharp crystalline shard from Tiberium structures.
	bool EmberTrail = false;
	bool ElectricTrail = false;
	CollapseMath::ChunkParams Params;
};

struct VoxelChunk
{
	VoxelDataStruct const * Data = nullptr;
	Matrix3D BaseMatrix = Matrix3D(true);
	Coord Start;
	float Vx = 0.0f, Vy = 0.0f, Vz = 0.0f;
	float Wx = 0.0f, Wy = 0.0f, Wz = 0.0f;
	float StartTime = 0.0f;
	int Light = NORMAL_LIGHT;
	bool Launch = false;
};

struct Collapse
{
	int StartFrame = 0;
	Coord Draw;							// BuildingClass::Render_Coord: the point its picture is centred on.
	Coord Centre;
	Cell At;							// BuildingClass::PositionCell, for its cell drawer.
	int Scheme = -1;					// House colour scheme (-1: the cell drawer, a terrain-palette structure).
	BuildingTypeClass const * Type = nullptr;
	int W = 1;
	int H = 1;
	CollapseMath::Kind Kind = CollapseMath::KIND_SMALL;
	CollapseMath::Mode Mode = CollapseMath::COLLAPSE_SINK;
	CollapseMath::EffectKind Effect = CollapseMath::EFFECT_NONE;
	int DamageMaterial = DamageLook::MATERIAL_METAL;
	bool IsC4Kill = false;
	bool BlueTiberium = false;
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
	int SplitRow = 0;					// Mid-height fracture row inside Body (COLLAPSE_TOPPLE).
	CollapseMath::ToppleParams Topple;
	std::vector<DebrisFragment> Debris;
	std::vector<VoxelChunk> VoxelChunks;
	CollapseSurf::Box Surf;				// The boxes the body breaks by; Variant VARIANT_NONE: today's upright slabs.
	bool IsDam = false;					// Breaks as dambreakmath.h has it.
	float DamLake = 0.0f;				// Leptons the lake behind the dam stands over its foot; 0 for none.
	std::shared_ptr<Building3D::WreckModel const> Model;	// The 3D model it was drawn as, which breaks in the picture's place (building3d.h).
	bool ModelBib = false;				// The bib was a picture under the model.
};

std::vector<Collapse> _Collapses;

void Draw_Voxel_At(VoxelDataStruct const * data, int single_layer, int frame, Matrix3D const & world_mtx,
	Coord const & pos, Rect const & clip_window, ConvertClass & convert, int brightness, bool wreck, Coord const & anchor, uint32_t seed);
void Glow_Burst(Coord const & at, float rad_px, float r, float g, float b, float a, float now, float zbias = 14.0f);
void Emit_Colored_Sparks(Coord const & at, uint32_t seed, float t, float duration, int count, float speed,
	float r, float g, float b, float now);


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
	if (GpuSprite_Light_Frame()) {
		LightConvertClass * base_drawer = nullptr;
		int base_b, base_tb, base_ab, base_r, base_g, base_bl;
		cell.Pick_Gpu_Base_Drawer(base_drawer, base_b, base_tb, base_ab, base_r, base_g, base_bl);
		if (base_drawer != nullptr) {
			return c.Type->Ground_Drawer(base_drawer);
		}
	}
	return c.Type->Ground_Drawer(cell.Drawer);
}


float Building_Flash_Scale(void)
{
	return (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? 0.35f : 1.0f;
}


int Building_Material(BuildingTypeClass const & type)
{
	int const armor = static_cast<int>(type.Armor);
	if (armor == DamageLook::ARMOR_WOOD) {
		return DamageLook::MATERIAL_WOOD;
	}
	if (type.IsTechBuilding && armor == DamageLook::ARMOR_CONCRETE) {
		return DamageLook::MATERIAL_CONCRETE;
	}
	return DamageLook::MATERIAL_METAL;
}


bool Is_Tech_Center(BuildingTypeClass const & type)
{
	return type.IsThreatRatingNode
		|| _stricmp(type.IniName, "GATECH") == 0
		|| _stricmp(type.IniName, "NATECH") == 0
		|| _stricmp(type.IniName, "CABTECH") == 0;
}


bool Has_Blue_Tiberium(Cell const & origin, int w, int h)
{
	for (int dy = -1; dy <= h; dy++) {
		for (int dx = -1; dx <= w; dx++) {
			Cell const cell(origin.X + dx, origin.Y + dy);
			if (!Map.In_Radar(cell)) {
				continue;
			}
			TiberiumType const tib = Map[cell].Tiberium_Type_Here();
			if (tib != TIBERIUM_NONE && tib >= 0 && tib < Tiberiums.Count() && Tiberiums[tib] != nullptr) {
				char const * name = Tiberiums[tib]->IniName;
				if (name != nullptr && (std::strstr(name, "Blue") != nullptr || std::strstr(name, "BLUE") != nullptr
					|| std::strstr(name, "Cyan") != nullptr || std::strstr(name, "Vinifera") != nullptr)) {
					return true;
				}
			}
		}
	}
	return false;
}


void Apply_Debris_Sun_Light(GpuCfxShape & s)
{
	GpuSunState sun;
	float lv[3] = { 0.35f, -0.45f, 0.82f };
	float level = 0.90f;
	if (GpuSprite_Get_Sun(sun)) {
		lv[0] = sun.View[0];
		lv[1] = sun.View[1];
		lv[2] = sun.View[2];
		level = std::clamp(sun.Strength * 1.15f + 0.30f, 0.42f, 1.0f);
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
	float const len = std::sqrt(lv[0] * lv[0] + lv[1] * lv[1] + lv[2] * lv[2]);
	if (len < 1.0e-4f) {
		lv[0] = 0.0f;
		lv[1] = 0.0f;
		lv[2] = 1.0f;
	}
	s.P[0] = lv[0];
	s.P[1] = lv[1];
	s.P[3] = lv[2];
	s.P[4] = level;
}

DebrisRgb Material_Base_Tone(int material, uint32_t seed, int index)
{
	float const v = (CollapseMath::Hash01(seed, 510u + static_cast<uint32_t>(index)) - 0.5f) * 0.14f;
	bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
	DebrisRgb rgb;
	if (material == DamageLook::MATERIAL_WOOD) {
		rgb.R = std::clamp(0.38f + v, 0.12f, 0.85f);
		rgb.G = std::clamp(0.26f + v * 0.8f, 0.10f, 0.80f);
		rgb.B = std::clamp(0.17f + v * 0.6f, 0.08f, 0.75f);
	} else if (material == DamageLook::MATERIAL_CONCRETE) {
		float const base = snow ? 0.54f : 0.47f;
		rgb.R = std::clamp(base + v, 0.14f, 0.88f);
		rgb.G = std::clamp(base - 0.02f + v, 0.14f, 0.88f);
		rgb.B = std::clamp(base - 0.05f + v, 0.14f, 0.88f);
	} else {
		rgb.R = std::clamp(0.37f + v, 0.12f, 0.82f);
		rgb.G = std::clamp(0.39f + v, 0.12f, 0.82f);
		rgb.B = std::clamp(0.42f + v, 0.12f, 0.85f);
	}
	return rgb;
}

int Sample_Body_Palette_Colors(ShapeSet const * shape, int frame, ConvertClass const * convert, int material, uint32_t seed,
	DebrisRgb * out_colors, int max_colors)
{
	if (out_colors == nullptr || max_colors <= 0) {
		return 0;
	}
	int count = 0;
	if (shape != nullptr && convert != nullptr && convert->Bytes_Per_Pixel() == 2 && frame >= 0 && frame < shape->Get_Count()) {
		Rect const rect = shape->Get_Rect(frame);
		unsigned char const * data = static_cast<unsigned char const *>(shape->Get_Data(frame));
		if (data != nullptr && rect.Width > 0 && rect.Height > 0 && rect.Width <= 2048 && rect.Height <= 2048) {
			DebrisRgb const base = Material_Base_Tone(material, seed, 0);
			auto push_idx = [&](unsigned char idx) {
				if (idx == 0 || count >= max_colors) {
					return;
				}
				int const pix = convert->Convert_Pixel(static_cast<int>(idx));
				float const sr = static_cast<float>((pix >> 11) & 31) / 31.0f;
				float const sg = static_cast<float>((pix >> 5) & 63) / 63.0f;
				float const sb = static_cast<float>(pix & 31) / 31.0f;
				float const lum = 0.299f * sr + 0.587f * sg + 0.114f * sb;
				if (lum < 0.04f) {
					return;
				}
				DebrisRgb c;
				c.R = std::clamp(sr * 0.58f + base.R * 0.42f, 0.10f, 0.86f);
				c.G = std::clamp(sg * 0.58f + base.G * 0.42f, 0.10f, 0.86f);
				c.B = std::clamp(sb * 0.58f + base.B * 0.42f, 0.10f, 0.86f);
				out_colors[count++] = c;
			};

			int const y_step = std::max(1, rect.Height / 14);
			int const x_step = std::max(1, rect.Width / 10);
			if (!shape->Is_RLE_Compressed(frame)) {
				for (int y = 0; y < rect.Height && count < max_colors; y += y_step) {
					unsigned char const * row = data + y * rect.Width;
					int const x0 = (y * 7) % x_step;
					for (int x = x0; x < rect.Width && count < max_colors; x += x_step) {
						push_idx(row[x]);
					}
				}
			} else {
				unsigned char const * line = data;
				for (int y = 0; y < rect.Height && count < max_colors; y++) {
					unsigned short len = 0;
					std::memcpy(&len, line, sizeof(len));
					if (len < 2) {
						break;
					}
					if ((y % y_step) == 0) {
						unsigned char const * p = line + 2;
						unsigned char const * const end = line + len;
						int x = 0;
						int next_sample = (y * 7) % x_step;
						while (p < end && count < max_colors) {
							unsigned char const value = *p++;
							if (value == 0) {
								if (p >= end) {
									break;
								}
								x += *p++;
							} else {
								if (x >= next_sample) {
									push_idx(value);
									next_sample = x + x_step;
								}
								x++;
							}
						}
					}
					line += len;
				}
			}
		}
	}
	if (count == 0) {
		int const fallback = std::min(max_colors, 6);
		for (int i = 0; i < fallback; i++) {
			out_colors[count++] = Material_Base_Tone(material, seed, i);
		}
	}
	return count;
}


void Fill_Damage_Params(Collapse const & c, float dx, float dy, float intensity, float * out8)
{
	float ax = 0.0f, ay = 0.0f;
	Project(c.Centre, ax, ay);
	out8[0] = std::clamp(intensity, 0.0f, 1.4f);
	out8[1] = DamageLook::Mode_Word(c.DamageMaterial, CollapseMath::Hash01(c.Seed, 77u));
	out8[2] = ax + dx;
	out8[3] = ay + dy;
}


void Fill_Collapse_Damage_Params(Collapse const & c, float t, float intensity, float ember_fade, float scorch, float * out8)
{
	float ax = 0.0f, ay = 0.0f;
	Project(c.Centre, ax, ay);
	int const mat = (c.DamageMaterial == DamageLook::MATERIAL_METAL) ? DamageLook::MATERIAL_STEEL : c.DamageMaterial;
	out8[0] = std::clamp(intensity, 0.0f, 1.4f);
	out8[1] = DamageLook::Mode_Word(mat, CollapseMath::Hash01(c.Seed, 77u));
	out8[2] = ax;
	out8[3] = ay;
	out8[4] = DamageLook::Pack_Bridge_Cue(false, true, ember_fade, scorch);
	if (t >= 0.0f && t < 0.85f) {
		float const tall = static_cast<float>(std::max(24, c.Bottom - c.Top));
		float const fade = std::clamp(1.0f - t / 0.85f, 0.0f, 0.99f);
		float const rad = std::clamp(static_cast<float>(std::max(c.Body.Width, 24)) * 0.35f, 10.0f, 44.0f);
		out8[5] = 0.0f;
		out8[6] = -tall * 0.25f;
		out8[7] = std::floor(rad) + fade;
	} else {
		out8[5] = 0.0f;
		out8[6] = 0.0f;
		out8[7] = 0.0f;
	}
}


int Cut_Row_For_Run(Collapse const & c, Part const & part, bool body, int left, int top, int body_left, int body_top, int width, int column, int run)
{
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
	return cut_row;
}


void Draw_Part_Window(Collapse const & c, Part const & part, ConvertClass & convert, bool use_zshape,
	int crop_x, int crop_y, int crop_w, int crop_h, int dx, int dy, bool airborne_depth, int air_h_or_sink, int base_z)
{
	ShapeSet const * shape = part.Shape;
	if (shape == nullptr || crop_w <= 0 || crop_h <= 0) {
		return;
	}
	Rect const rect = shape->Get_Rect(part.Frame);
	if (rect.Width <= 0 || rect.Height <= 0) {
		return;
	}
	int const cx = std::clamp(crop_x, 0, rect.Width);
	int const cy = std::clamp(crop_y, 0, rect.Height);
	int const cw = std::min(crop_w, rect.Width - cx);
	int const ch = std::min(crop_h, rect.Height - cy);
	if (cw <= 0 || ch <= 0) {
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
	int const frame_top = top + dy;
	Rect const window = Intersect(clip, Rect(left + dx + cx, frame_top + cy, cw, ch));
	if (!window.Is_Valid()) {
		return;
	}
	int const cut = std::max(0, (frame_top + rect.Height) - (window.Y + window.Height));
	int z = base_z;
	if (airborne_depth) {
		if (rle) {
			int const h_diff = cut - air_h_or_sink;
			z += h_diff + static_cast<int>(std::floor(static_cast<float>(h_diff) / 3.0f));
		} else {
			int const clip_extra = std::max(0, (frame_top + cy + ch) - (window.Y + window.Height));
			int const shift = air_h_or_sink + clip_extra;
			z -= shift + static_cast<int>(std::floor(static_cast<float>(shift) / 3.0f));
		}
	} else {
		z += WallRiseMath::Depth_Offset(air_h_or_sink, cut, rle);
	}
	Point2D const at(clip.X + px + dx - window.X, clip.Y + py + dy - window.Y);
	ShapeSet const * zshape = (use_zshape && c.ZShape) ? static_cast<ShapeSet const *>(BuildingTypeClass::BuildingZShape) : nullptr;
	ShapeFlags_Type const flags = ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD | (part.ZWrite ? SHAPE_ZWRITE : 0));
	Draw_Shape(*LogicalSurface, convert, shape, part.Frame, at, window, flags, nullptr, z, part.Grad, part.Light, zshape, 0, c.ZPoint);
}


/*
 * One part's picture drawn in vertical bands of the body (collapsemath.h), each moved down by how far its band has
 * sunk (or buckled inward for COLLAPSE_IMPLODE) and cut at the lowest base line under it.
 */
void Draw_Band_Part(Collapse const & c, Part const & part, ConvertClass & convert, bool body, float t, int lean, int height_offset, bool implode_mode)
{
	ShapeSet const * shape = part.Shape;
	Rect const rect = shape->Get_Rect(part.Frame);
	if (rect.Width <= 0 || rect.Height <= 0) {
		return;
	}
	Point2D point(0, 0);
	TacticalMap->Coord_To_Pixel(c.Draw, point);
	Rect const & clip = TacticalRect;
	int const px = point.X + part.Offset.X;
	int const py = point.Y + part.Offset.Y;
	int const left = clip.X + px - shape->Get_Width() / 2 + rect.X;
	int const top = clip.Y + py - shape->Get_Height() / 2 + rect.Y;
	int const body_left = clip.X + point.X - c.ShapeW / 2 + c.Body.X;
	int const body_top = clip.Y + point.Y - c.ShapeH / 2 + c.Body.Y;
	int const width = c.Body.Width;

	for (int column = 0; column < rect.Width;) {
		int const band = CollapseMath::Band_Of(left + column - body_left, width);
		int run = 1;
		while (column + run < rect.Width && CollapseMath::Band_Of(left + column + run - body_left, width) == band) {
			run++;
		}
		int const cut_row = Cut_Row_For_Run(c, part, body, left, top, body_left, body_top, width, column, run);
		int sink = 0;
		int dx = lean;
		if (c.Mode == CollapseMath::COLLAPSE_BLOWOUT && !part.IsGroundFlat) {
			float const across = CollapseMath::Band_Across(band, width);
			float const pre = c.IsC4Kill ? CollapseMath::Look::BLOWOUT_PRE_C4_S : CollapseMath::Look::BLOWOUT_PRE_S;
			float const start = CollapseMath::Blowout_Band_Start(across, c.Seed, band, pre);
			float const sink_share = CollapseMath::Blowout_Band_Sink(t, start, c.Seed, band);
			sink = static_cast<int>(std::lround(sink_share * static_cast<float>(std::max(c.Span, 0) + 4)));
			dx = static_cast<int>(std::lround(CollapseMath::Blowout_Band_Shear_X(across, sink_share, c.Seed, band, width)));
		} else if (implode_mode && !part.IsGroundFlat) {
			float const across = CollapseMath::Band_Across(band, width);
			float const start = CollapseMath::Implode_Band_Start(across, c.Seed, band);
			float const sink_share = CollapseMath::Implode_Band_Sink(t, start, c.Seed, band);
			sink = static_cast<int>(std::lround(sink_share * static_cast<float>(std::max(c.Span, 0) + 2)));
			dx = static_cast<int>(std::lround(CollapseMath::Implode_Band_Buckle_X(across, sink_share, width)));
		} else if (part.IsGroundFlat && c.Mode != CollapseMath::COLLAPSE_SINK) {
			float const start = CollapseMath::Band_Start(CollapseMath::KIND_SMALL, 0.0f, c.Seed, band);
			sink = static_cast<int>(std::lround(CollapseMath::Band_Sink(CollapseMath::KIND_SMALL, t, start, c.Seed, band) * 18.0f));
			dx = 0;
		} else {
			sink = CollapseMath::Sink_Px(c.Kind, t, c.Seed, band, width, c.Span);
		}
		if (top + sink <= cut_row) {
			int const max_h = std::min(rect.Height, cut_row - (top + sink) + 1);
			bool const write_z = body && !implode_mode && c.Mode != CollapseMath::COLLAPSE_BLOWOUT && !part.IsGroundFlat;
			Draw_Part_Window(c, part, convert, write_z, column, 0, run, max_h, dx, sink, false, sink, height_offset);
		}
		column += run;
	}
}


/*
 * Asymmetric tower shear & sideways topple (COLLAPSE_TOPPLE): slices above the mid-height fracture line lean and
 * swing sideways along a circular gravity arc while the lower stump crumbles in vertical bands in place.
 */
void Draw_Topple_Part(Collapse const & c, Part const & part, ConvertClass & convert, bool body, float t, int height_offset, float const * damage_params)
{
	ShapeSet const * shape = part.Shape;
	Rect const rect = shape->Get_Rect(part.Frame);
	if (rect.Width <= 0 || rect.Height <= 0) {
		return;
	}
	Point2D point(0, 0);
	TacticalMap->Coord_To_Pixel(c.Draw, point);
	Rect const & clip = TacticalRect;
	int const px = point.X + part.Offset.X;
	int const py = point.Y + part.Offset.Y;
	int const left = clip.X + px - shape->Get_Width() / 2 + rect.X;
	int const top = clip.Y + py - shape->Get_Height() / 2 + rect.Y;
	int const body_left = clip.X + point.X - c.ShapeW / 2 + c.Body.X;
	int const body_top = clip.Y + point.Y - c.ShapeH / 2 + c.Body.Y;
	int const body_bottom_screen = body_top + c.Bottom;
	int const split_screen_y = body_top + c.SplitRow;
	int const width = c.Body.Width;

	// 1. Lower stump below split_screen_y crumbles progressively in vertical bands.
	int const min_lower = std::max(0, split_screen_y - top);
	if (min_lower < rect.Height) {
		if (part.Wreck && damage_params != nullptr) {
			GpuSprite_Set_Damage(damage_params);
		} else {
			GpuSprite_Set_Damage(nullptr);
		}
		int const stump_tall = std::max(0, c.Bottom - c.SplitRow);
		for (int column = 0; column < rect.Width;) {
			int const band = CollapseMath::Band_Of(left + column - body_left, width);
			int run = 1;
			while (column + run < rect.Width && CollapseMath::Band_Of(left + column + run - body_left, width) == band) {
				run++;
			}
			int const cut_row = Cut_Row_For_Run(c, part, body, left, top, body_left, body_top, width, column, run);
			int const sink = CollapseMath::Topple_Stump_Sink_Px(t, c.Seed, band, width, stump_tall);
			int const max_h = std::min(rect.Height - min_lower, cut_row - (top + sink + min_lower) + 1);
			if (max_h > 0 && top + sink + min_lower <= cut_row) {
				Draw_Part_Window(c, part, convert, body, column, min_lower, run, max_h, 0, sink, false, sink, height_offset);
			}
			column += run;
		}
	}

	// 2. Upper tower section above split_screen_y shears & arcs sideways in horizontal slices.
	int const max_upper = std::min(rect.Height, split_screen_y - top);
	if (max_upper > 0) {
		CollapseMath::ToppleSliceState mid_st;
		CollapseMath::Eval_Topple_Slice(c.Topple, t, 0.5f * static_cast<float>(std::max(1, c.SplitRow - c.Top)), c.Seed, mid_st);
		if (mid_st.FadeShare > 0.02f) {
			float upper_dmg[8] = {};
			if (part.Wreck && damage_params != nullptr) {
				Fill_Damage_Params(c, mid_st.DxPx, mid_st.DyPx, 1.15f + 0.25f * mid_st.CrashProgress, upper_dmg);
				GpuSprite_Set_Damage(upper_dmg);
			} else {
				GpuSprite_Set_Damage(nullptr);
			}
			int const floor_row = body_bottom_screen + 8;
			for (int y_rel = 0; y_rel < max_upper; y_rel += CollapseMath::Look::TOPPLE_SLICE_PX) {
				int const slice_h = std::min(CollapseMath::Look::TOPPLE_SLICE_PX, max_upper - y_rel);
				float const row_mid = static_cast<float>(top + y_rel) + 0.5f * static_cast<float>(slice_h);
				float const h_above = static_cast<float>(split_screen_y) - row_mid;
				CollapseMath::ToppleSliceState st;
				CollapseMath::Eval_Topple_Slice(c.Topple, t, h_above, c.Seed, st);
				int const dx = static_cast<int>(std::lround(st.DxPx));
				int const dy = static_cast<int>(std::lround(st.DyPx));
				int const vis_h = std::min(slice_h, floor_row - (top + dy + y_rel) + 1);
				if (vis_h > 0) {
					int const air_h = std::max(0, body_bottom_screen - (top + dy + y_rel + vis_h));
					Draw_Part_Window(c, part, convert, false, 0, y_rel, rect.Width, vis_h, dx, dy, true, air_h, height_offset);
				}
			}
		}
	}
	GpuSprite_Set_Damage(nullptr);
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


void Puff(float x, float y, float rad, float a, float r, float g, float b, uint32_t seed, float age, float now, float z);


// The Developer page's "Structure effects": 0 draws the smoke flat, as before.
float Structure_Fx(void)
{
	return(std::clamp(Dev_Look(DEVLOOK_STRUCTURE_FX), 0.0f, DEVLOOK_MAX));
}


void Draw_Debris_Fragments(Collapse const & c, float t, float now)
{
	if (c.Debris.empty() || !GpuCfx_Recording()) {
		return;
	}
	float x0 = 0.0f, y0 = 0.0f;
	Project(c.Centre, x0, y0);
	bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
	float const dr = snow ? 0.74f : 0.46f;
	float const dg = snow ? 0.75f : 0.43f;
	float const db = snow ? 0.78f : 0.38f;

	for (size_t i = 0; i < c.Debris.size(); i++) {
		DebrisFragment const & df = c.Debris[i];
		if (t < df.Params.StartTime) {
			continue;
		}
		CollapseMath::ChunkState st;
		CollapseMath::Eval_Chunk(df.Params, t, st);
		if (!st.Active || st.FadeShare <= 0.02f) {
			continue;
		}
		float const dt = t - df.Params.StartTime;
		float const cx = x0 + df.RelX + st.ScreenDxPx;
		float const cy = y0 + df.RelY + st.ScreenDyPx - st.HeightPx;
		float const cz = Depth(c.Centre, 6.0f + st.GroundDyPx + st.HeightPx * 0.45f);
		float const seed = CollapseMath::Hash01(c.Seed, 1300u + static_cast<uint32_t>(i));

		if (df.IsTibCrystal) {
			float const ang = df.SpinPhase + (st.Airborne ? df.SpinRate * dt : 0.0f);
			float const ux = std::cos(ang);
			float const uy = std::sin(ang);
			float const len = df.Rx * 2.0f;
			GpuCfxShape cs;
			cs.List = GPU_CFX_LIGHT;
			cs.Blend = GPU_CFX_SCREEN;
			cs.Kind = GPU_CFX_SHARD;
			cs.Seed = seed;
			cs.Time = now;
			cs.R = c.BlueTiberium ? 0.30f : 0.24f;
			cs.G = c.BlueTiberium ? 0.72f : 0.94f;
			cs.B = c.BlueTiberium ? 1.00f : 0.36f;
			cs.A = 0.92f * st.FadeShare;
			cs.P[0] = len;
			cs.P[1] = std::max(0.9f, df.Ry * 0.45f);
			cs.Upright = true;
			GpuCfx_Oriented(cs, cx, cy, ux, uy, -df.Ry * 0.5f, len, df.Ry * 0.9f, cz, cz);
		} else {
			float const tumble = st.Airborne ? (0.72f + 0.28f * std::fabs(std::cos(df.SpinRate * dt + df.SpinPhase))) : 1.0f;
			float const rx = std::max(2.0f, df.Rx * tumble * (0.75f + 0.25f * st.FadeShare));
			float const ry = std::max(1.8f, df.Ry * (st.Airborne ? (1.28f - 0.28f * tumble) : 0.82f) * (0.75f + 0.25f * st.FadeShare));
			float const scorch = std::clamp(dt / 0.85f, 0.0f, 1.0f) * 0.32f;
			GpuCfxShape cs;
			cs.List = GPU_CFX_WORLD;
			cs.Blend = GPU_CFX_ALPHA;
			cs.Kind = GPU_CFX_SOIL;
			cs.Seed = seed;
			cs.Age = std::clamp(dt / std::max(df.Params.Life, 0.1f), 0.0f, 1.0f);
			cs.Time = now;
			cs.R = df.R * (1.0f - scorch) + 0.08f * scorch;
			cs.G = df.G * (1.0f - scorch) + 0.07f * scorch;
			cs.B = df.B * (1.0f - scorch) + 0.07f * scorch;
			cs.A = 0.94f * std::min(1.0f, dt / 0.03f) * st.FadeShare;
			float const spin = df.SpinRate * (dt - st.ImpactAge) + df.SpinPhase;
			Cfx_Fragment(cs, cx + 0.5f, cy + 0.5f, cz, rx, ry, spin, spin * 1.32f, st.Airborne);
		}

		if (st.Airborne) {
			if (st.HeightPx > 5.0f && (i % 3u) == 0u) {
				float const age = std::clamp(dt / std::max(df.Params.Life * 0.55f, 0.1f), 0.0f, 1.0f);
				Puff(cx, cy + 2.0f, 3.0f + 2.8f * st.FadeShare, 0.24f * (1.0f - age) * st.FadeShare, 0.22f, 0.21f, 0.20f,
					c.Seed + 910u + static_cast<uint32_t>(i), age, now, cz + 1.0f);
			}
			if (df.EmberTrail && dt < 0.72f) {
				GpuCfxShape m;
				m.List = GPU_CFX_LIGHT;
				m.Blend = GPU_CFX_SCREEN;
				m.Kind = GPU_CFX_MOTE;
				m.Seed = CollapseMath::Hash01(c.Seed, 950u + static_cast<uint32_t>(i));
				m.Time = now;
				m.R = 1.00f;
				m.G = 0.48f;
				m.B = 0.14f;
				m.A = 0.72f * (1.0f - dt / 0.72f);
				m.P[0] = 0.35f;
				m.P[1] = 1.0f;
				m.P[2] = 1.0f;
				m.Upright = true;
				GpuCfx_Box(m, cx, cy, 4.2f, 4.2f, cz - 1.0f);
			}
			if (df.ElectricTrail && dt < 0.80f) {
				GpuCfxShape m;
				m.List = GPU_CFX_LIGHT;
				m.Blend = GPU_CFX_SCREEN;
				m.Kind = GPU_CFX_GLOW;
				m.Time = now;
				m.R = 0.42f;
				m.G = 0.88f;
				m.B = 1.00f;
				m.A = 0.62f * (1.0f - dt / 0.80f);
				m.P[1] = 1.3f;
				m.Upright = true;
				GpuCfx_Box(m, cx, cy, 5.5f, 5.5f, cz - 1.0f);
			}
		}
		if (st.JustImpacted && (i & 1u) == 0u) {
			float const bi = std::clamp(st.ImpactAge / 0.22f, 0.0f, 1.0f);
			Puff(cx, cy + 2.5f, 4.2f + 5.8f * bi, 0.44f * (1.0f - bi), dr, dg, db,
				c.Seed + 970u + static_cast<uint32_t>(i), bi, now, Depth(c.Centre, 6.0f + std::max(0.0f, st.GroundDyPx)));
		}
	}
}


void Draw_Voxel_Chunks(Collapse const & c, ConvertClass & convert, float t, int lean, int zlepton, float now)
{
	bool const riding = c.Surf.Variant != CollapseSurf::VARIANT_NONE && c.Model == nullptr;	// Draw_Surface_Picture draws the turret on its panel.
	if (c.VoxelChunks.empty()) {
		for (int i = 0; i < c.VoxelCount && !riding; i++) {
			Draw_Voxel_Part(c, c.Voxels[i], convert, t, lean, zlepton + c.Voxels[i].ZAdjust - 2);
		}
		return;
	}
	float const gravity = 480.0f;
	float const life = 1.80f;
	for (size_t i = 0; i < c.VoxelChunks.size(); i++) {
		VoxelChunk const & vc = c.VoxelChunks[i];
		if (!vc.Launch || t < vc.StartTime) {
			if (static_cast<int>(i) < c.VoxelCount && !riding) {
				Draw_Voxel_Part(c, c.Voxels[i], convert, t, lean, zlepton + c.Voxels[i].ZAdjust - 2);
			}
			continue;
		}
		float const dt = t - vc.StartTime;
		if (dt >= life || vc.Data == nullptr || vc.Data->VoxLib == nullptr) {
			continue;
		}
		float const ground_z = static_cast<float>(Map.Get_Height_GL(Coord(
			vc.Start.X + static_cast<int>(vc.Vx * dt),
			vc.Start.Y + static_cast<int>(vc.Vy * dt),
			vc.Start.Z)));
		float z = 0.0f, t_hit = 0.0f;
		bool bounced = false;
		bool const air = VehicleDeathMath::Ballistic_Arc(static_cast<float>(vc.Start.Z), vc.Vz, gravity, dt, ground_z, 0.34f, z, t_hit, bounced);
		float const slide_t = bounced ? std::min(dt, t_hit + (dt - t_hit) * 0.42f) : dt;
		Coord at(
			vc.Start.X + static_cast<int>(vc.Vx * slide_t),
			vc.Start.Y + static_cast<int>(vc.Vy * slide_t),
			static_cast<int>(std::max(z, ground_z)));
		if (!Visible(at)) {
			continue;
		}
		float const spin_t = air ? dt : t_hit;
		Matrix3D mtx = vc.BaseMatrix;
		mtx.Rotate_Z(vc.Wz * spin_t);
		mtx.Rotate_Y(vc.Wy * spin_t);
		mtx.Rotate_X(vc.Wx * spin_t);
		float const fade = std::clamp((dt - (life - 0.30f)) / 0.30f, 0.0f, 1.0f);
		if (fade > 0.0f) {
			at.Z -= static_cast<int>(fade * 26.0f);
		}
		Draw_Voxel_At(vc.Data, -1, 0, mtx, at, TacticalRect, convert, vc.Light, true, c.Centre, c.Seed + 41u + static_cast<uint32_t>(i));
		if (bounced && dt >= t_hit && dt - t_hit < 0.24f) {
			float const bi = (dt - t_hit) / 0.24f;
			float bx = 0.0f, by = 0.0f;
			Project(at, bx, by);
			Puff(bx, by, 5.0f + 7.0f * bi, 0.45f * (1.0f - bi), 0.46f, 0.43f, 0.38f, c.Seed + 49u + static_cast<uint32_t>(i), bi, now, Depth(at, 6.0f));
		}
	}
}


void Draw_Surface_Picture(Collapse const & c, float t, ConvertClass & convert, float const * damage_params);
unsigned int Dissolve_Fade_Flags(float dissolve_u, bool & out_tagged_fx);


void Draw_Picture(Collapse const & c, float t)
{
	float near_key = 0.0f;
	bool const as_model = c.Model != nullptr && Building3D::Draw_Wreck(*c.Model, c.Draw, t, near_key);
	if (as_model) {
		Building3D::Note_Collapse_Cover(int(c.At.X), int(c.At.Y), c.W, c.H, c.Draw.Z, near_key);
	}
	if (c.Parts[0].Shape == nullptr) {
		// A model alone has neither a palette nor a sprite fallback.
		if (as_model) {
			Draw_Debris_Fragments(c, t, Clock());
		}
		return;
	}
	ConvertClass * convert = Body_Converter(c);
	if (convert == nullptr) {
		return;
	}
	if (as_model) {
		int const under = -Tactical::Z_Lepton_To_Pixel(c.Draw.Z);
		for (int i = 1; i < c.PartCount && c.ModelBib; i++) {
			if (c.Parts[i].IsGroundFlat) {
				Draw_Band_Part(c, c.Parts[i], *convert, false, t, 0, under + c.Parts[i].ZAdjust - 2, false);
			}
		}
		Draw_Debris_Fragments(c, t, Clock());
		Draw_Voxel_Chunks(c, *convert, t, 0, under, Clock());
		return;
	}
	if (c.Surf.Variant != CollapseSurf::VARIANT_NONE) {
		// The body broken by its surfaces (option "Collapse style").
		float const prog = std::clamp(t / 1.1f, 0.0f, 1.0f);
		float const intensity = 0.60f + 0.45f * prog;
		float const ember = std::clamp(1.0f - (t - 1.2f) / 2.2f, 0.0f, 1.0f);
		float const scorch = std::clamp(0.30f + 0.45f * prog, 0.0f, 1.0f);
		float sparams[8] = {};
		Fill_Collapse_Damage_Params(c, t, intensity, ember, scorch, sparams);
		Draw_Surface_Picture(c, t, *convert, sparams);
		Draw_Debris_Fragments(c, t, Clock());
		Draw_Voxel_Chunks(c, *convert, t, 0, -Tactical::Z_Lepton_To_Pixel(c.Draw.Z), Clock());
		return;
	}
	int const zlepton = -Tactical::Z_Lepton_To_Pixel(c.Draw.Z);
	float const mid = CollapseMath::Band_Sink(c.Kind, t, CollapseMath::Band_Start(c.Kind, 0.0f, c.Seed, 0), c.Seed, 0);
	int const rise = (c.Bottom - c.Top) - CollapseMath::FOOT_PX_PER_CELL * (c.W + c.H);
	int const lean = static_cast<int>(std::lround(CollapseMath::Lean_Px(c.Kind, mid, rise, c.Seed)));
	float const now = Clock();

	// Classic non-surface collapse: register front cover for the body while it has not finished sinking.
	if (c.PartCount > 0 && c.Parts[0].Shape != nullptr && c.Parts[0].ZWrite && mid < 0.98f) {
		Part const & body = c.Parts[0];
		Rect const rect = body.Shape->Get_Rect(body.Frame);
		if (rect.Width > 0 && rect.Height > 0) {
			Point2D point(0, 0);
			TacticalMap->Coord_To_Pixel(c.Draw, point);
			int const px = point.X + body.Offset.X;
			int const py = point.Y + body.Offset.Y;
			int const bottom_y = py - body.Shape->Get_Height() / 2 + rect.Y + rect.Height - 1;
			int const body_key = 0x8000 - bottom_y + zlepton + body.ZAdjust - 2;
			float min_key = float(body_key) - float(std::max(0, rect.Height - 1)) / 3.0f;
			ShapeSet const * zshape = c.ZShape ? static_cast<ShapeSet const *>(BuildingTypeClass::BuildingZShape) : nullptr;
			if (zshape != nullptr) {
				Rect const zrect = zshape->Get_Rect(0);
				unsigned char const * zdata = static_cast<unsigned char const *>(zshape->Get_Data(0));
				if (zdata != nullptr && zrect.Width > 0 && zrect.Height > 0) {
					int const sx0 = px - body.Shape->Get_Width() / 2 + rect.X;
					int const sy0 = py - body.Shape->Get_Height() / 2 + rect.Y;
					int const zox = px + c.ZPoint.X - zshape->Get_Width() / 2 + zrect.X;
					int const zoy = py + c.ZPoint.Y - zshape->Get_Height() / 2 + zrect.Y;
					int const max_zs = BuildingCover::ZShape_Max_Byte(zdata, zrect.Width, zrect.Height,
						sx0 - zox, sy0 - zoy, sx0 + rect.Width - zox, sy0 + rect.Height - zoy);
					min_key = std::min(min_key, float(body_key - max_zs));
				}
			}
			Building3D::Note_Collapse_Cover(int(c.At.X), int(c.At.Y), c.W, c.H, c.Draw.Z, min_key);
		}
	}

	// The wreck look of the damage pass (fs_gpusprite.sc Damage_Colour) on the structure's own art.
	float params[8] = {};
	Fill_Damage_Params(c, 0.0f, 0.0f, 1.2f, params);

	if (c.Mode == CollapseMath::COLLAPSE_BLOWOUT) {
		for (int i = 0; i < c.PartCount; i++) {
			Part const & part = c.Parts[i];
			ConvertClass * pconvert = (part.Drawer == DRAWER_OBJECT) ? convert : AnimDrawer;
			if (pconvert == nullptr) {
				continue;
			}
			GpuSprite_Set_Damage(part.Wreck ? params : nullptr);
			Draw_Band_Part(c, part, *pconvert, i == 0, t, 0, zlepton + part.ZAdjust - 2, false);
		}
		GpuSprite_Set_Damage(nullptr);
		Draw_Debris_Fragments(c, t, now);
		Draw_Voxel_Chunks(c, *convert, t, 0, zlepton, now);
		return;
	}

	if (c.Mode == CollapseMath::COLLAPSE_TOPPLE) {
		for (int i = 0; i < c.PartCount; i++) {
			Part const & part = c.Parts[i];
			ConvertClass * pconvert = (part.Drawer == DRAWER_OBJECT) ? convert : AnimDrawer;
			if (pconvert == nullptr) {
				continue;
			}
			if (part.IsGroundFlat) {
				GpuSprite_Set_Damage(part.Wreck ? params : nullptr);
				Draw_Band_Part(c, part, *pconvert, false, t, 0, zlepton + part.ZAdjust - 2, false);
			} else {
				Draw_Topple_Part(c, part, *pconvert, i == 0, t, zlepton + part.ZAdjust - 2, params);
			}
		}
		GpuSprite_Set_Damage(nullptr);
		Draw_Debris_Fragments(c, t, now);
		Draw_Voxel_Chunks(c, *convert, t, 0, zlepton, now);
		return;
	}

	bool const implode = (c.Mode == CollapseMath::COLLAPSE_IMPLODE);
	for (int i = 0; i < c.PartCount; i++) {
		Part const & part = c.Parts[i];
		ConvertClass * pconvert = (part.Drawer == DRAWER_OBJECT) ? convert : AnimDrawer;
		if (pconvert == nullptr) {
			continue;
		}
		GpuSprite_Set_Damage(part.Wreck ? params : nullptr);
		Draw_Band_Part(c, part, *pconvert, i == 0, t, implode ? 0 : lean, zlepton + part.ZAdjust - 2, implode);
	}
	GpuSprite_Set_Damage(nullptr);
	Draw_Debris_Fragments(c, t, now);
	Draw_Voxel_Chunks(c, *convert, t, implode ? 0 : lean, zlepton, now);
}


/*
 * The body broken by its surfaces (collapsesurf.h; option "Collapse style", [Video] CollapseStyle). Each panel's
 * piece of a picture is drawn as its affine image (gpusprite.h GpuSprite_Set_Warp), in quads of at most four
 * corners, cut to the picture's frame and to the heap's ground line.
 */
namespace SurfDraw
{
using namespace CollapseSurf;


/*
 * The part of an image inside poly (unmoved pixels from the canvas centre, convex), moved by (A, B) and cut by the
 * heap's ground line (cut < 0: none), handed to quad(screen8, local8) in fans of at most four corners: screen corners
 * and image pixels, both from the image's top left (ox, oy from the canvas centre, w x h pixels).
 */
template <typename Quad>
void Fan(Box const & box, Poly poly, float ox, float oy, float w, float h, float const * A, V2 B, float cut, Quad && quad)
{
	Clip(poly, 1.0f, 0.0f, -ox);
	Clip(poly, -1.0f, 0.0f, ox + w);
	Clip(poly, 0.0f, 1.0f, -oy);
	Clip(poly, 0.0f, -1.0f, oy + h);
	if (poly.n < 3) {
		return;
	}
	for (int i = 0; i < poly.n; i++) {
		V2 & v = poly.v[i];
		v = { A[0] * v.x + A[1] * v.y + B.x, A[2] * v.x + A[3] * v.y + B.y };
	}
	if (cut >= 0.0f) {
		Cut_Ground(box, poly, cut);
		if (poly.n < 3) {
			return;
		}
	}
	float const det = A[0] * A[3] - A[1] * A[2];
	if (std::fabs(det) < 1e-6f) {
		return;
	}
	int const k = poly.n;
	V2 local[POLY_MAX];
	for (int i = 0; i < k; i++) {
		float const dx = poly.v[i].x - B.x, dy = poly.v[i].y - B.y;
		local[i] = { (A[3] * dx - A[1] * dy) / det - ox, (-A[2] * dx + A[0] * dy) / det - oy };
	}
	for (int i = 1; i + 1 < k; i += 2) {
		int const idx[4] = { 0, i, i + 1, std::min(i + 2, k - 1) };
		float sv[8], lv[8];
		for (int j = 0; j < 4; j++) {
			sv[2 * j] = poly.v[idx[j]].x - ox;
			sv[2 * j + 1] = poly.v[idx[j]].y - oy;
			lv[2 * j] = local[idx[j]].x;
			lv[2 * j + 1] = local[idx[j]].y;
		}
		quad(sv, lv);
	}
}


/// A part's frame drawn piece by piece. Returns true if at least one quad survived clipping.
bool Draw_Piece(Collapse const & c, Part const & part, ConvertClass & convert, Poly const & poly, float const * A, V2 B, float cut, int z, int light,
	unsigned int extra = 0)
{
	ShapeSet const * shape = part.Shape;
	if (shape == nullptr) {
		return false;
	}
	Rect const rect = shape->Get_Rect(part.Frame);
	if (rect.Width <= 0 || rect.Height <= 0) {
		return false;
	}
	float const ox = static_cast<float>(part.Offset.X + rect.X - shape->Get_Width() / 2);
	float const oy = static_cast<float>(part.Offset.Y + rect.Y - shape->Get_Height() / 2);
	Point2D point(0, 0);
	TacticalMap->Coord_To_Pixel(c.Draw, point);
	Point2D const at(point.X + part.Offset.X, point.Y + part.Offset.Y);
	// The body writes depth as today's slabs do, so the glows behind it stay hidden (diag-collapse-2211 section 3).
	ShapeFlags_Type const flags = ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD | (part.ZWrite ? SHAPE_ZWRITE : 0) | extra);
	bool drew = false;
	Fan(c.Surf, poly, ox, oy, static_cast<float>(rect.Width), static_cast<float>(rect.Height), A, B, cut, [&](float const * sv, float const * lv) {
		drew = true;
		GpuSprite_Set_Warp(sv, lv);
		Draw_Shape(*LogicalSurface, convert, shape, part.Frame, at, TacticalRect, flags, nullptr, z, part.Grad, light);
		GpuSprite_Clear_Warp();
	});
	return drew;
}


/// The panel whose piece of the picture holds p (pixels from the canvas centre), else the nearest; -1 none.
int Panel_Under(Panel const * panels, Poly const * regions, bool const * ok, int n, V2 p)
{
	int best = -1;
	float best_d = 1e30f;
	for (int i = 0; i < n; i++) {
		if (!ok[i] || panels[i].Face == F_APRON || regions[i].n < 3) {
			continue;
		}
		if (Inside(regions[i], p)) {
			return i;
		}
		V2 m = { 0.0f, 0.0f };
		for (int j = 0; j < regions[i].n; j++) {
			m.x += regions[i].v[j].x / static_cast<float>(regions[i].n);
			m.y += regions[i].v[j].y / static_cast<float>(regions[i].n);
		}
		float const d = (m.x - p.x) * (m.x - p.x) + (m.y - p.y) * (m.y - p.y);
		if (d < best_d) {
			best_d = d;
			best = i;
		}
	}
	return best;
}


/// A voxel turret riding the panel under its draw point: moved with that point, cut at the heap's ground line.
void Draw_Voxel_Riding(Collapse const & c, VoxelPart const & part, ConvertClass & convert, V2 move, int z, float cut)
{
	VoxelLibrary * voxlib = part.Data->VoxLib;
	MotionLibrary * motlib = part.Data->MotLib;
	if (voxlib == nullptr || voxlib->Load_Failed()) {
		return;
	}
	Point2D point(0, 0);
	TacticalMap->Coord_To_Pixel(c.Draw, point);
	Rect const & clip = TacticalRect;
	float const gx = static_cast<float>(part.Offset.X) + move.x;
	int const ground = clip.Y + point.Y + static_cast<int>(std::floor(Ground_Row(c.Surf, gx, cut)));
	VoxelDrawSystem::Precalculate_Light(voxlib, 0, 0, part.Matrix, VoxelLightSource);
	VoxelDrawSystem::Reset();
	for (unsigned layer = 0; layer < voxlib->Get_Layer_Count(); layer++) {
		Matrix3D const matrix = (motlib != nullptr) ? part.Matrix * motlib->Get_Layer_Matrix(layer, 0) : part.Matrix;
		VoxelDrawSystem::Prep_For_Object(voxlib, layer, 0, VoxelCameraMatrix * matrix);
	}
	SurfaceRegion const region = VoxelDrawSystem::Render();
	int const dx = static_cast<int>(std::lround(move.x));
	int const dy = static_cast<int>(std::lround(move.y));
	Point2D const at = region.Point + Point2D(point.X + part.Offset.X + dx, point.Y + part.Offset.Y + dy);
	Rect const window = Intersect(clip, Rect(clip.X, clip.Y, clip.Width, std::max(0, ground - clip.Y + 1)));
	if (!window.Is_Valid() || at.Y + clip.Y > ground) {
		return;
	}
	ShapeFlags_Type const flags = ShapeFlags_Type(SHAPE_ALPHA | SHAPE_ZGRAD);
	Blit_Block(*LogicalSurface, convert, *VoxelDrawSystem::Get_Surface(), region.Bounds, at, window, nullptr, convert.Blitter_From_Flags(flags),
		z, ZGRAD_90DEG, part.Light);
}

}	// namespace SurfDraw


/*
 * The dam (dambreakmath.h): the wall's blocks, each a piece of its own picture with some depth of concrete behind it, and the
 * river painted at its foot, which gives way to the river itself.
 */
void Draw_Dam_Picture(Collapse const & c, float t)
{
	using namespace CollapseSurf;
	ConvertClass * convert = Body_Converter(c);
	if (convert == nullptr) {
		return;
	}
	Part part = c.Parts[0];
	int const z0 = -Tactical::Z_Lepton_To_Pixel(c.Draw.Z) + part.ZAdjust - 2;
	float const ident[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
	float const half_w = 0.5f * DamBreakMath::ART_W, half_h = 0.5f * DamBreakMath::ART_H;

	float const fade = std::clamp((t - 0.25f) / 0.9f, 0.0f, 1.0f);
	if (fade < 0.98f) {
		Part flat = part;
		flat.ZWrite = false;
		bool tagged = false;
		unsigned int const flags = Dissolve_Fade_Flags(fade, tagged);
		for (int col = 0; col <= DamBreakMath::COLS; col++) {
			bool const past = col == DamBreakMath::COLS;
			float const x0 = DamBreakMath::COLUMN_PX[col];
			float const x1 = past ? static_cast<float>(DamBreakMath::ART_W) : DamBreakMath::COLUMN_PX[col + 1];
			Poly p;
			p.Push({ x0 - half_w, (past ? 0.0f : DamBreakMath::Foot_Row(x0)) - half_h });
			p.Push({ x1 - half_w, (past ? 0.0f : DamBreakMath::Foot_Row(x1)) - half_h });
			p.Push({ x1 - half_w, half_h });
			p.Push({ x0 - half_w, half_h });
			SurfDraw::Draw_Piece(c, flat, *convert, p, ident, { 0.0f, 0.0f }, -1.0f, z0, part.Light, flags);
		}
		SpriteFx_Clear(tagged);
	}

	for (int i = 0; i < DamBreakMath::BLOCKS; i++) {
		DamBreakMath::Block const b = DamBreakMath::Make_Block(i / DamBreakMath::ROWS, i % DamBreakMath::ROWS, c.Surf.Zpx, c.Seed);
		DamBreakMath::Pose const pose = DamBreakMath::Block_Pose(b, t);
		if (pose.Gone || (b.Washed && t > b.Start + 0.20f)) {
			continue;
		}
		Panel q;
		for (int k = 0; k < 4; k++) {
			DamBreakMath::Plane_Point(b.Plane, c.Surf.Zpx, b.Cut.v[k], q.P[k]);
		}
		// The broken sides: the same piece again, darker, a little further in each time.
		int const layers = (t > b.Start - 0.5f) ? 7 : 0;
		float const waterline = pose.Moving ? std::max(pose.At[0], 0.0f) : -1.0f;
		float const face = pose.Moving ? 1.15f - 0.40f * std::sin(pose.Tilt) : 1.0f;
		for (int layer = layers; layer >= 0; layer--) {
			q.M = Mul(pose.M, Translate(-8.5f * static_cast<float>(layer), 0.0f, 0.0f));
			float A[4];
			V2 B;
			bool back = false;
			if (!Panel_Map(c.Surf, q, A, B, back)) {
				continue;
			}
			float after[3];
			Apply(q.M, b.Mid, after);
			float const shade = (layer > 0) ? (pose.Moving ? 1.0f : 0.62f) : (back ? 0.8f : face);
			int const light = std::clamp(static_cast<int>(std::lround(static_cast<float>(part.Light) * shade + (pose.Moving ? 110.0f : 0.0f))), 120, 1450);
			SurfDraw::Draw_Piece(c, part, *convert, b.Cut, A, B, waterline, z0 + Key_Shift(c.Surf, b.Mid, after) + layer, light);
		}
	}
	Draw_Debris_Fragments(c, t, Clock());
}


/// World-space unit sun vector derived from GpuSprite_Get_Sun (fallback VoxelLightSource).
void Surface_Sun_World(float * out3)
{
	GpuSunState sun;
	if (GpuSprite_Get_Sun(sun)) {
		float const g0 = sun.Ground[0];
		float const g1 = sun.Ground[1];
		float const g2 = sun.Ground[2];
		out3[0] = (g0 + g1) * 0.70710678f;
		out3[1] = (-g0 + g1) * 0.70710678f;
		out3[2] = g2;
	} else {
		Vector3 const l = VoxelLightSource;
		out3[0] = static_cast<float>(l.X);
		out3[1] = static_cast<float>(l.Y);
		out3[2] = static_cast<float>(l.Z);
	}
	float const len = std::sqrt(out3[0] * out3[0] + out3[1] * out3[1] + out3[2] * out3[2]);
	if (len > 1e-4f) {
		out3[0] /= len;
		out3[1] /= len;
		out3[2] /= len;
	} else {
		out3[0] = 0.5f;
		out3[1] = -0.3f;
		out3[2] = 0.8f;
	}
}


/// Warped painted building shadow that contracts and shears along PAINTED_SHADOW_DIR as the structure falls.
void Draw_Collapse_Shadow(Collapse const & c, CollapseSurf::Box const & box, CollapseSurf::Panel const * panels, int n, float t, float sink_share, ConvertClass & convert, int zlepton)
{
	using namespace CollapseSurf;
	Part const & body = c.Parts[0];
	if (body.Shape == nullptr || body.Shape->Get_Count() < 2) {
		return;
	}
	int const shadow_frame = body.Frame + body.Shape->Get_Count() / 2;
	if (shadow_frame < 0 || shadow_frame >= body.Shape->Get_Count()) {
		return;
	}
	Rect const srect = body.Shape->Get_Rect(shadow_frame);
	if (srect.Width <= 0 || srect.Height <= 0) {
		return;
	}
	float sum_h = 0.0f;
	float sum_rest = 0.0f;
	float topple_dx = 0.0f;
	float topple_dy = 0.0f;
	bool const rigid_topple = Is_Rigid_Topple(box);
	for (int i = 0; i < n; i++) {
		Panel const & q = panels[i];
		if (q.Face != F_ROOF && q.Face != F_WALL_L && q.Face != F_WALL_R) {
			continue;
		}
		float rz = 0.0f, mz = 0.0f;
		for (int k = 0; k < q.N; k++) {
			float mv[3];
			Apply(q.M, q.P[k], mv);
			rz += q.P[k][2];
			mz += mv[2];
		}
		sum_rest += rz;
		sum_h += std::max(0.0f, mz);
	}
	float const height_share = (sum_rest > 1.0f) ? std::clamp(sum_h / sum_rest, 0.0f, 1.0f) : (1.0f - sink_share);
	if (rigid_topple) {
		float const tip_ref[3] = { 0.5f * (box.X0 + box.X1), 0.5f * (box.Y0 + box.Y1), box.MaxTall };
		float tip_mv[3];
		Apply(Topple_Upper_Motion(box, t), tip_ref, tip_mv);
		V2 const u = Proj(box, tip_ref);
		V2 const w = Proj(box, tip_mv);
		topple_dx = w.x - u.x;
		topple_dy = w.y - u.y;
	}
	float A[4];
	V2 B;
	if (!Shadow_Transform(box, height_share, sink_share, topple_dx, topple_dy, A, B)) {
		return;
	}
	float const ox = static_cast<float>(body.Offset.X + srect.X - body.Shape->Get_Width() / 2);
	float const oy = static_cast<float>(body.Offset.Y + srect.Y - body.Shape->Get_Height() / 2);
	Poly whole;
	whole.Push({ ox, oy });
	whole.Push({ ox + srect.Width, oy });
	whole.Push({ ox + srect.Width, oy + srect.Height });
	whole.Push({ ox, oy + srect.Height });
	Point2D point(0, 0);
	TacticalMap->Coord_To_Pixel(c.Draw, point);
	Point2D const at(point.X + body.Offset.X, point.Y + body.Offset.Y);
	ShapeFlags_Type const flags = ShapeFlags_Type(SHAPE_DARKEN | SHAPE_CENTER | SHAPE_WIN_REL);
	GpuSprite_Set_Damage(nullptr);
	SurfDraw::Fan(box, whole, ox, oy, static_cast<float>(srect.Width), static_cast<float>(srect.Height), A, B, -1.0f, [&](float const * sv, float const * lv) {
		GpuSprite_Set_Warp(sv, lv);
		Draw_Shape(*LogicalSurface, convert, body.Shape, shadow_frame, at, TacticalRect, flags, nullptr, zlepton - 4, ZGRAD_GROUND, NORMAL_LIGHT);
		GpuSprite_Clear_Warp();
	});
}


/// Dark charred interior box rendered behind exterior panels so gaps expose solid ember-lit mass instead of white glows.
void Draw_Interior_Core(Collapse const & c, CollapseSurf::Box const & box, float t, float sink, float margin, ConvertClass & convert, int z0)
{
	using namespace CollapseSurf;
	Part core_part = c.Parts[0];
	if (core_part.Shape == nullptr) {
		return;
	}
	core_part.ZWrite = true;
	Panel core_panels[MAX_BLOCKS * 3];
	int const cn = Build_Core(box, t, sink, core_panels, MAX_BLOCKS * 3);
	if (cn <= 0) {
		return;
	}
	float const ember = std::clamp(1.0f - (t - 1.4f) / 2.2f, 0.0f, 1.0f);
	float core_dmg[8] = {};
	Fill_Collapse_Damage_Params(c, t, 1.10f, ember, 0.80f, core_dmg);
	GpuSprite_Set_Damage(core_dmg);
	int const core_light = std::max(220, core_part.Light * 38 / 100);
	for (int i = 0; i < cn; i++) {
		Panel const & cp = core_panels[i];
		float A[4];
		V2 B;
		bool back = false;
		if (!Panel_Map(box, cp, A, B, back)) {
			continue;
		}
		Poly reg = Region(box, cp);
		if (reg.n < 3) {
			continue;
		}
		V2 mid = { 0.0f, 0.0f };
		for (int j = 0; j < reg.n; j++) {
			mid.x += reg.v[j].x / static_cast<float>(reg.n);
			mid.y += reg.v[j].y / static_cast<float>(reg.n);
		}
		float b3[3], a3[3];
		Panel_Point(box, cp, mid, b3, a3);
		int const key = Key_Shift(box, b3, a3) + 12;
		SurfDraw::Draw_Piece(c, core_part, convert, reg, A, B, margin, z0 + key, core_light);
	}
}


void Draw_Surface_Picture(Collapse const & c, float t, ConvertClass & convert, float const * damage_params)
{
	using namespace CollapseSurf;
	Box const & box = c.Surf;
	Panel panels[MAX_PANELS];
	int const n = Build(box, panels);
	float const margin = Margin(box);
	float const sink_start = Sink_Start(box);
	float const top_px = static_cast<float>(-(c.Body.Y + c.Top - c.ShapeH / 2));
	float const depth = std::max(box.MaxTall, top_px / box.Zpx) + (box.X1 + box.Y1 + 2.0f * margin) * (12.0f / 256.0f) / box.Zpx + 64.0f;
	float const sink = depth * Fall((t - sink_start) / SINK_S);
	float const sink_u = std::clamp((t - sink_start) / SINK_S, 0.0f, 1.0f);
	bool const flat_gone = t > sink_start + SINK_S;
	Move(box, t, panels, n, 0.0f);

	// Stagger per-panel sink inside [sink_start, sink_start + SINK_S], then propagate to side strips.
	float panel_sinks[MAX_PANELS] = {};
	for (int i = 0; i < n; i++) {
		Panel & q = panels[i];
		if (q.Face == F_APRON) {
			continue;
		}
		if (q.Face == F_SIDE_L || q.Face == F_SIDE_R) {
			int const wall = (q.Face == F_SIDE_L) ? F_WALL_L : F_WALL_R;
			int const blk = (q.Face == F_SIDE_L) ? 0 : box.Blocks - 1;
			for (int k = 0; k < i; k++) {
				if (panels[k].Face == wall && panels[k].Blk == blk && panels[k].Col == 0 && panels[k].Row == 0) {
					q.M = panels[k].M;
					panel_sinks[i] = panel_sinks[k];
					break;
				}
			}
			continue;
		}
		float const ps = Panel_Sink_Leptons(box, q, t, sink_start, depth);
		panel_sinks[i] = ps;
		if (ps > 0.0f) {
			q.M = Mul(Translate(0.0f, 0.0f, -ps), q.M);
		}
	}

	int const zlepton = -Tactical::Z_Lepton_To_Pixel(c.Draw.Z);
	float const ident[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
	float sun_world[3] = { 0.5f, -0.3f, 0.8f };
	Surface_Sun_World(sun_world);

	Draw_Collapse_Shadow(c, box, panels, n, t, sink_u, convert, zlepton);

	// Each panel's piece of the picture, its map and its depth change (at its middle).
	Poly regions[MAX_PANELS];
	float maps[MAX_PANELS][4];
	V2 shifts[MAX_PANELS];
	bool ok[MAX_PANELS] = {};
	bool back[MAX_PANELS] = {};
	int keys[MAX_PANELS] = {};
	float margins[MAX_PANELS] = {};
	float const bx = static_cast<float>(c.Body.X - c.ShapeW / 2), by = static_cast<float>(c.Body.Y - c.ShapeH / 2);
	for (int i = 0; i < n; i++) {
		Panel const & q = panels[i];
		regions[i] = Region(box, q);
		ok[i] = Panel_Map(box, q, maps[i], shifts[i], back[i]);
		margins[i] = Panel_Ground_Margin(box, q, margin);
		Poly piece = regions[i];
		Clip(piece, 1.0f, 0.0f, -bx);
		Clip(piece, -1.0f, 0.0f, bx + static_cast<float>(c.Body.Width));
		Clip(piece, 0.0f, 1.0f, -by);
		Clip(piece, 0.0f, -1.0f, by + static_cast<float>(c.Body.Height));
		if (piece.n == 0 || q.Face == F_APRON) {
			continue;
		}
		V2 mid = { 0.0f, 0.0f };
		for (int j = 0; j < piece.n; j++) {
			mid.x += piece.v[j].x / static_cast<float>(piece.n);
			mid.y += piece.v[j].y / static_cast<float>(piece.n);
		}
		float b3[3], a3[3];
		Panel_Point(box, q, mid, b3, a3);
		keys[i] = Key_Shift(box, b3, a3);
	}

	for (int pi = 0; pi < c.PartCount; pi++) {
		Part const & part = c.Parts[pi];
		ConvertClass * pconvert = (part.Drawer == DRAWER_OBJECT) ? &convert : AnimDrawer;
		if (pconvert == nullptr || part.Shape == nullptr) {
			continue;
		}
		GpuSprite_Set_Damage(part.Wreck ? damage_params : nullptr);
		int const z0 = zlepton + part.ZAdjust - 2;
		Rect const rect = part.Shape->Get_Rect(part.Frame);
		float const ox = static_cast<float>(part.Offset.X + rect.X - part.Shape->Get_Width() / 2);
		float const oy = static_cast<float>(part.Offset.Y + rect.Y - part.Shape->Get_Height() / 2);
		Poly whole;
		whole.Push({ ox, oy });
		whole.Push({ ox + rect.Width, oy });
		whole.Push({ ox + rect.Width, oy + rect.Height });
		whole.Push({ ox, oy + rect.Height });
		if (part.IsGroundFlat) {
			// The bib and the floor under the door stay flat on the ground and sink with the heap at the end, behind the
			// foundation's front edges.
			float const fall = sink * box.Zpx;
			float const edge = std::max({ 0.0f, static_cast<float>(c.W * CELL_LEPTON) - box.X1, static_cast<float>(c.H * CELL_LEPTON) - box.Y1 }) + 16.0f;
			if (!flat_gone) {
				SurfDraw::Draw_Piece(c, part, *pconvert, whole, ident, { 0.0f, fall }, (fall > 0.0f) ? edge : -1.0f, z0, part.Light);
			}
			continue;
		}
		if (pi == 0) {
			// Draw apron first, then exterior panels (ZWrite), then charred interior core deeper behind gaps.
			bool drew_z = false;
			int min_panel_z = 0;
			auto note_panel_z = [&](int pz) {
				if (!drew_z || pz < min_panel_z) {
					min_panel_z = pz;
					drew_z = true;
				}
			};
			for (int i = 0; i < n; i++) {
				if (!ok[i] || panels[i].Face != F_APRON || flat_gone) {
					continue;
				}
				V2 shift = shifts[i];
				shift.y += sink * box.Zpx;
				int const light = std::clamp(static_cast<int>(std::lround(part.Light * (1.0f - 0.50f * sink_u))), 160, 1450);
				if (SurfDraw::Draw_Piece(c, part, *pconvert, regions[i], maps[i], shift, (sink <= 0.0f) ? -1.0f : margin, z0 + keys[i], light) && part.ZWrite) {
					note_panel_z(z0 + keys[i]);
				}
			}
			for (int i = 0; i < n; i++) {
				if (!ok[i] || panels[i].Face == F_APRON) {
					continue;
				}
				float const ps_u = (depth > 1.0f) ? std::clamp(panel_sinks[i] / depth, 0.0f, 1.0f) : sink_u;
				float const lscale = Panel_Light_Scale(box, panels[i], sun_world, ps_u);
				int const light = std::clamp(static_cast<int>(std::lround(part.Light * lscale)), 160, 1450);
				if (SurfDraw::Draw_Piece(c, part, *pconvert, regions[i], maps[i], shifts[i], margins[i], z0 + keys[i], light) && part.ZWrite) {
					note_panel_z(z0 + keys[i]);
				}
			}
			if (drew_z) {
				Point2D point(0, 0);
				TacticalMap->Coord_To_Pixel(c.Draw, point);
				int const bottom_y = point.Y + part.Offset.Y - part.Shape->Get_Height() / 2 + rect.Y + rect.Height - 1;
				float const min_key = float(0x8000 - bottom_y + min_panel_z) - float(std::max(0, rect.Height - 1)) / 3.0f;
				Building3D::Note_Collapse_Cover(int(c.At.X), int(c.At.Y), c.W, c.H, c.Draw.Z, min_key);
			}
			if (!flat_gone) {
				Draw_Interior_Core(c, box, t, sink, margin, *pconvert, z0);
				GpuSprite_Set_Damage(part.Wreck ? damage_params : nullptr);
			}
			continue;
		}
		// Anything else on the body (door, dish, lamps, turbines, a sprite turret) rides the panel under its foot.
		int lowest = 0;
		for (short const b : part.Base) {
			lowest = std::max(lowest, static_cast<int>(b));
		}
		V2 const foot = Is_Rigid_Topple(box)
			? V2{ ox + rect.Width * 0.5f, oy + rect.Height * 0.25f }
			: V2{ ox + rect.Width * 0.5f, oy + static_cast<float>(lowest) };
		int const best = SurfDraw::Panel_Under(panels, regions, ok, n, foot);
		if (best < 0) {
			continue;
		}
		float b3[3], a3[3];
		Panel_Point(box, panels[best], foot, b3, a3);
		float const ps_u = (depth > 1.0f) ? std::clamp(panel_sinks[best] / depth, 0.0f, 1.0f) : sink_u;
		float const lscale = Panel_Light_Scale(box, panels[best], sun_world, ps_u);
		int const light = std::clamp(static_cast<int>(std::lround(part.Light * lscale)), 160, 1450);
		SurfDraw::Draw_Piece(c, part, *pconvert, whole, maps[best], shifts[best], margins[best], z0 + Key_Shift(box, b3, a3), light);
	}
	GpuSprite_Set_Damage(nullptr);

	// A voxel turret not thrown off rides the panel under its draw point.
	for (int i = 0; i < c.VoxelCount; i++) {
		if (i < static_cast<int>(c.VoxelChunks.size()) && c.VoxelChunks[static_cast<size_t>(i)].Launch && t >= c.VoxelChunks[static_cast<size_t>(i)].StartTime) {
			continue;
		}
		VoxelPart const & vp = c.Voxels[i];
		V2 const at = { static_cast<float>(vp.Offset.X), static_cast<float>(vp.Offset.Y) };
		int const best = SurfDraw::Panel_Under(panels, regions, ok, n, at);
		V2 move = { 0.0f, 0.0f };
		int key = 0;
		float pmargin = margin;
		if (best >= 0) {
			float const * A = maps[best];
			move = { A[0] * at.x + A[1] * at.y + shifts[best].x - at.x, A[2] * at.x + A[3] * at.y + shifts[best].y - at.y };
			float b3[3], a3[3];
			Panel_Point(box, panels[best], at, b3, a3);
			key = Key_Shift(box, b3, a3);
			pmargin = margins[best];
		}
		SurfDraw::Draw_Voxel_Riding(c, vp, convert, move, zlepton + vp.ZAdjust - 2 + key, pmargin);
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


// A puff of the smoke column or the falling dust as a cloud of sun-lit billows (as gas, fs_cfx.sc kind 8); with
// "Structure effects" at 0 the flat puff.
void Lit_Puff(float x, float y, float rad, float a, float r, float g, float b, uint32_t seed, float age, float now, float z)
{
	float const k = Structure_Fx();
	if (k <= 0.0f) {
		Puff(x, y, rad, a, r, g, b, seed, age, now, z);
		return;
	}
	GpuCfxShape s;
	s.List = GPU_CFX_WORLD;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_GAS;
	s.Seed = CollapseMath::Hash01(seed, 5u);
	s.Age = std::clamp(age, 0.0f, 1.0f);
	s.Time = now;
	s.R = r;
	s.G = g;
	s.B = b;
	s.A = std::clamp(a * (0.75f + 0.25f * std::min(k, 2.0f)), 0.0f, 1.0f);
	Apply_Debris_Sun_Light(s);
	float const sun[3] = { s.P[0], s.P[1], s.P[3] };
	float const half = rad * 1.15f;
	s.P[0] = half;
	s.P[1] = sun[0];
	s.P[2] = 1.0f;
	s.P[3] = sun[1];
	s.P[4] = sun[2];
	s.Upright = true;
	// The billows stand on the quad's lower third: its middle is a third of its half width above the anchor.
	GpuCfx_Box(s, x + 0.5f, y + 0.5f - half / 3.0f, half, half * 0.9f, z);
}


/*
 * Kind- and cause-specific secondary visual bursts during collapse:
 *  - C4 internal ignition pulse (white-orange core flash + ring + hot sparks)
 *  - Power plants & turbines (blue-white electrical overload arcs + cyan glow + sparks)
 *  - Refineries & Tiberium silos (emerald/blue energy burst, crystal shards & ground stain)
 *  - Energy / defense towers (red/amber capacitor discharge arcs + coil sparks)
 *  - Industrial implosions (staggered internal cook-off fireballs)
 */
void Draw_Secondary_Effects(Collapse const & c, float t, float now)
{
	float x0 = 0.0f, y0 = 0.0f;
	Project(c.Centre, x0, y0);
	int const cells = std::max(1, c.W * c.H);
	float const size = 1.0f + 0.18f * std::sqrt(static_cast<float>(cells));
	float const width = static_cast<float>(std::max(32, c.Body.Width));
	float const tall = static_cast<float>(std::max(28, c.Bottom - c.Top));
	float const flash_scale = Building_Flash_Scale();

	// 1. C4 / explosive internal core ignition pulse before & across blowout.
	if (c.IsC4Kill && t < CollapseMath::Look::BLOWOUT_PRE_C4_S + 0.34f) {
		float const pre = CollapseMath::Look::BLOWOUT_PRE_C4_S;
		Coord core = c.Centre + Coord(0, 0, 72);
		if (t < pre) {
			float const u = t / std::max(pre, 0.01f);
			Glow_Burst(core, (24.0f + 28.0f * u) * size, 1.00f, 0.86f + 0.08f * u, 0.48f + 0.32f * u, (0.45f + 0.50f * u) * flash_scale, now, 18.0f);
		} else {
			float const u = (t - pre) / 0.34f;
			float const left = 1.0f - u;
			Glow_Burst(core, (48.0f - 14.0f * u) * size, 1.00f, 0.88f, 0.56f, 0.90f * left * left * flash_scale, now, 18.0f);
			GpuCfxShape ring;
			ring.List = GPU_CFX_LIGHT;
			ring.Blend = GPU_CFX_SCREEN;
			ring.Kind = GPU_CFX_RING;
			ring.Time = now;
			ring.R = 1.00f;
			ring.G = 0.74f;
			ring.B = 0.35f;
			ring.A = 0.78f * left * left * flash_scale;
			ring.P[2] = 0.78f;
			ring.P[3] = 0.14f;
			float const r = (18.0f + 56.0f * std::sqrt(u)) * size;
			GpuCfx_Box(ring, x0 + 0.5f, y0 - 12.0f, r, r * 0.62f, Depth(c.Centre, 16.0f));
			Emit_Colored_Sparks(core, c.Seed + 991u, t - pre, 0.34f, 12, 210.0f * size, 1.00f, 0.76f, 0.34f, now);
		}
	}

	// 2. Industrial implosion staggered cook-off fireballs.
	if (c.Mode == CollapseMath::COLLAPSE_IMPLODE && t < CollapseMath::Look::IMPLODE_COOK_S + 0.36f) {
		int const blasts = CollapseMath::Implode_Cook_Blast_Count(cells);
		for (int i = 0; i < blasts; i++) {
			float const tb = CollapseMath::Implode_Cook_Blast_Time(i, blasts, c.Seed);
			float const dt = t - tb;
			if (dt < 0.0f || dt >= 0.36f) {
				continue;
			}
			float const u = dt / 0.36f;
			float const ox = (CollapseMath::Hash01(c.Seed, 1120u + i) - 0.5f) * width * 0.55f;
			float const oy = -tall * (0.18f + 0.42f * CollapseMath::Hash01(c.Seed, 1140u + i));
			float const z = Depth(c.Centre, 16.0f + std::max(0.0f, -oy));
			GpuCfxShape gl;
			gl.List = GPU_CFX_LIGHT;
			gl.Blend = GPU_CFX_SCREEN;
			gl.Kind = GPU_CFX_GLOW;
			gl.Time = now;
			gl.R = 1.00f;
			gl.G = 0.62f;
			gl.B = 0.20f;
			gl.A = std::clamp(0.80f * (1.0f - u) * flash_scale, 0.0f, 1.0f);
			gl.P[1] = 1.4f;
			gl.Upright = true;
			float const gr = (18.0f + 16.0f * std::sqrt(u)) * size;
			GpuCfx_Box(gl, x0 + ox + 0.5f, y0 + oy + 0.5f, gr, gr * 0.85f, z);
			GpuCfxShape fb;
			fb.List = GPU_CFX_WORLD;
			fb.Blend = GPU_CFX_ALPHA;
			fb.Kind = GPU_CFX_PUFF;
			fb.Seed = CollapseMath::Hash01(c.Seed, 1160u + i);
			fb.Age = u;
			fb.Time = now;
			fb.R = 0.24f;
			fb.G = 0.20f;
			fb.B = 0.18f;
			fb.A = 0.72f * (1.0f - u);
			fb.P[0] = (14.0f + 18.0f * std::sqrt(u)) * size;
			fb.P[2] = 0.80f;
			fb.P[3] = 0.90f * (1.0f - u);
			fb.Upright = true;
			GpuCfx_Box(fb, x0 + ox, y0 + oy - 12.0f * u, fb.P[0], fb.P[0] * 0.85f, Depth(c.Centre, 14.0f + std::max(0.0f, -oy)));
		}
	}

	// 3. Power plants & turbines: crackling blue-white electrical overload arcs + cyan glow + sparks.
	if (c.Effect == CollapseMath::EFFECT_POWER && t < CollapseMath::Look::EFFECT_POWER_S) {
		float const env = 1.0f - t / CollapseMath::Look::EFFECT_POWER_S;
		unsigned const step = static_cast<unsigned>(t * 18.0f);
		for (int a = 0; a < 5; a++) {
			if (CollapseMath::Hash01(c.Seed ^ step, 1200u + a) < 0.25f) {
				continue;
			}
			float const sx = x0 + (CollapseMath::Hash01(c.Seed ^ step, 1210u + a) - 0.5f) * width * 0.55f;
			float const sy = y0 - tall * (0.20f + 0.55f * CollapseMath::Hash01(c.Seed ^ step, 1220u + a));
			float const ang = CollapseMath::Hash01(c.Seed ^ step, 1230u + a) * 6.2831853f;
			float const len = (14.0f + 20.0f * CollapseMath::Hash01(c.Seed ^ step, 1240u + a)) * size;
			GpuCfxShape arc;
			arc.List = GPU_CFX_LIGHT;
			arc.Blend = GPU_CFX_SCREEN;
			arc.Kind = GPU_CFX_BEAM;
			arc.Seed = CollapseMath::Hash01(c.Seed ^ step, 1250u + a);
			arc.Time = now;
			arc.R = 0.45f;
			arc.G = 0.90f;
			arc.B = 1.00f;
			arc.A = 0.88f * env * flash_scale;
			arc.P[1] = 0.70f;
			arc.P[2] = 2.8f;
			arc.P[3] = 0.50f;
			float const z = Depth(c.Centre, 18.0f + std::max(0.0f, y0 - sy));
			GpuCfx_Line(arc, sx, sy, sx + std::cos(ang) * len, sy + std::sin(ang) * len * 0.75f, 8.0f, 1.5f, z, z);
		}
		float const snap = 0.55f + 0.45f * CollapseMath::Hash01(c.Seed ^ step, 1260u);
		Glow_Burst(c.Centre + Coord(0, 0, 96), 34.0f * size, 0.40f, 0.88f, 1.00f, 0.65f * env * snap * flash_scale, now, 18.0f);
		Emit_Colored_Sparks(c.Centre + Coord(0, 0, 72), c.Seed + 1270u, t, 0.65f, 10, 190.0f * size, 0.48f, 0.90f, 1.00f, now);
	}

	// 4. Refineries & Tiberium silos: bright emerald/teal (or blue) energy flash, crystal shards & spill stain.
	if (c.Effect == CollapseMath::EFFECT_TIBERIUM) {
		float const tr = c.BlueTiberium ? 0.14f : 0.22f;
		float const tg = c.BlueTiberium ? 0.72f : 0.98f;
		float const tb = c.BlueTiberium ? 1.00f : 0.44f;

		if (t < 3.6f) {
			float const sin = std::clamp(t / 0.18f, 0.0f, 1.0f);
			float const sout = std::clamp((3.6f - t) / 1.4f, 0.0f, 1.0f);
			GpuCfxShape stain;
			stain.List = GPU_CFX_GROUND;
			stain.Blend = GPU_CFX_ALPHA;
			stain.Kind = GPU_CFX_STAIN;
			stain.Seed = CollapseMath::Hash01(c.Seed, 1301u);
			stain.Time = now;
			stain.R = tr * 0.55f;
			stain.G = tg * 0.55f;
			stain.B = tb * 0.55f;
			stain.A = 0.48f * sin * sout;
			stain.P[2] = 0.85f;
			float const srad = 26.0f * size;
			GpuCfx_Box(stain, x0 + 0.5f, y0 + 0.5f, srad, srad * 0.54f, Depth(c.Centre, 2.0f));
		}

		if (t < CollapseMath::Look::EFFECT_TIB_S) {
			float const u = t / CollapseMath::Look::EFFECT_TIB_S;
			float const burst = std::min(1.0f, t / 0.08f) * (1.0f - u) * (1.0f - u);
			Glow_Burst(c.Centre + Coord(0, 0, 72), (32.0f + 26.0f * u) * size, tr, tg, tb, 0.85f * burst * flash_scale, now, 16.0f);
			if (t < 0.75f) {
				float const ru = t / 0.75f;
				GpuCfxShape ring;
				ring.List = GPU_CFX_LIGHT;
				ring.Blend = GPU_CFX_SCREEN;
				ring.Kind = GPU_CFX_RING;
				ring.Time = now;
				ring.R = tr;
				ring.G = tg;
				ring.B = tb;
				ring.A = 0.72f * (1.0f - ru) * (1.0f - ru) * flash_scale;
				ring.P[2] = 0.80f;
				ring.P[3] = 0.14f;
				float const r = (16.0f + 54.0f * std::sqrt(ru)) * size;
				GpuCfx_Box(ring, x0 + 0.5f, y0 + 0.5f, r, r * 0.55f, Depth(c.Centre, 14.0f));
			}
			// Glowing Tiberium crystal / sludge shards flung outward with gravity and ground bounce.
			int const shards = 10;
			for (int s = 0; s < shards; s++) {
				float const ang = (6.2831853f * static_cast<float>(s) / static_cast<float>(shards)) + (CollapseMath::Hash01(c.Seed, 1320u + s) - 0.5f) * 0.6f;
				float const spd = (55.0f + 75.0f * CollapseMath::Hash01(c.Seed, 1340u + s)) * size;
				CollapseMath::ChunkParams sp;
				sp.StartTime = 0.04f + 0.08f * CollapseMath::Hash01(c.Seed, 1360u + s);
				sp.Life = 1.25f;
				sp.StartHeightPx = 12.0f + 16.0f * CollapseMath::Hash01(c.Seed, 1380u + s);
				sp.VxPx = std::cos(ang) * spd;
				sp.GroundVyPx = std::sin(ang) * spd * 0.52f;
				sp.VzPx = 85.0f + 75.0f * CollapseMath::Hash01(c.Seed, 1400u + s);
				sp.Restitution = 0.36f;
				CollapseMath::ChunkState sst;
				CollapseMath::Eval_Chunk(sp, t, sst);
				if (!sst.Active || sst.FadeShare <= 0.02f) {
					continue;
				}
				float const sx = x0 + sst.GroundDxPx;
				float const sy = y0 + sst.GroundDyPx - sst.HeightPx;
				GpuCfxShape m;
				m.List = GPU_CFX_LIGHT;
				m.Blend = GPU_CFX_SCREEN;
				m.Kind = GPU_CFX_MOTE;
				m.Seed = CollapseMath::Hash01(c.Seed, 1420u + s);
				m.Time = now;
				m.R = tr;
				m.G = tg;
				m.B = tb;
				m.A = 0.88f * sst.FadeShare;
				m.P[0] = 0.25f;
				m.P[1] = 1.0f;
				m.P[2] = 0.0f;
				m.Upright = true;
				float const rad = (3.4f + 2.2f * CollapseMath::Hash01(c.Seed, 1440u + s));
				GpuCfx_Box(m, sx, sy, rad, rad, Depth(c.Centre, 12.0f + sst.HeightPx + std::max(0.0f, sst.GroundDyPx)));
			}
		}
	}

	// 5. Energy / defense towers: red-amber capacitor discharge flash & sparking coils.
	if (c.Effect == CollapseMath::EFFECT_DEFENSE && t < CollapseMath::Look::EFFECT_DEFENSE_S) {
		float const env = 1.0f - t / CollapseMath::Look::EFFECT_DEFENSE_S;
		unsigned const step = static_cast<unsigned>(t * 16.0f);
		for (int a = 0; a < 4; a++) {
			if (CollapseMath::Hash01(c.Seed ^ step, 1500u + a) < 0.25f) {
				continue;
			}
			float const sx = x0 + (CollapseMath::Hash01(c.Seed ^ step, 1510u + a) - 0.5f) * width * 0.40f;
			float const sy = y0 - tall * (0.45f + 0.40f * CollapseMath::Hash01(c.Seed ^ step, 1520u + a));
			float const ang = CollapseMath::Hash01(c.Seed ^ step, 1530u + a) * 6.2831853f;
			float const len = (12.0f + 16.0f * CollapseMath::Hash01(c.Seed ^ step, 1540u + a)) * size;
			GpuCfxShape arc;
			arc.List = GPU_CFX_LIGHT;
			arc.Blend = GPU_CFX_SCREEN;
			arc.Kind = GPU_CFX_BEAM;
			arc.Seed = CollapseMath::Hash01(c.Seed ^ step, 1550u + a);
			arc.Time = now;
			arc.R = 1.00f;
			arc.G = 0.30f;
			arc.B = 0.08f;
			arc.A = 0.88f * env * flash_scale;
			arc.P[1] = 0.65f;
			arc.P[2] = 2.6f;
			arc.P[3] = 0.45f;
			float const z = Depth(c.Centre, 18.0f + std::max(0.0f, y0 - sy));
			GpuCfx_Line(arc, sx, sy, sx + std::cos(ang) * len, sy + std::sin(ang) * len * 0.75f, 7.5f, 1.5f, z, z);
		}
		float const osc = 0.55f + 0.45f * std::fabs(std::sin(19.0f * t));
		Glow_Burst(c.Centre + Coord(0, 0, 112), 28.0f * size, 1.00f, 0.34f, 0.10f, 0.72f * env * osc * flash_scale, now, 18.0f);
		Emit_Colored_Sparks(c.Centre + Coord(0, 0, 96), c.Seed + 1570u, t, 0.75f, 10, 185.0f * size, 1.00f, 0.42f, 0.12f, now);
	}
}


/*
 * Surface-driven secondary FX for CollapseSurf collapses: extruded slab edge thickness strips, pre-collapse
 * fracture squib jets, seam-anchored dust/cavity ember glows/sparks, directional ground-slap impact plumes
 * and dust rings, and a front-edge sink dust collar masking the sinking wreck.
 */
void Draw_Surface_Effects(Collapse const & c, float t, float now, float dr, float dg, float db, float east)
{
	using namespace CollapseSurf;
	if (!GpuCfx_Recording() || c.Surf.Variant == VARIANT_NONE) {
		return;
	}
	Box const & box = c.Surf;
	Panel panels[MAX_PANELS];
	int const n = Build(box, panels);
	float const sink_start = Sink_Start(box);
	float const margin = Margin(box);
	float const top_px = static_cast<float>(-(c.Body.Y + c.Top - c.ShapeH / 2));
	float const depth = std::max(box.MaxTall, top_px / box.Zpx) + (box.X1 + box.Y1 + 2.0f * margin) * (12.0f / 256.0f) / box.Zpx + 64.0f;
	Move(box, t, panels, n, 0.0f);

	Point2D origin(0, 0);
	TacticalMap->Coord_To_Pixel(c.Draw, origin);
	float const ox = static_cast<float>(origin.X);
	float const oy = static_cast<float>(origin.Y);
	float const base_z = Depth(c.Draw, 0.0f);
	float const flash_scale = Building_Flash_Scale();
	int const cells = std::max(1, c.W * c.H);
	float const size = 1.0f + 0.14f * std::sqrt(static_cast<float>(cells));

	auto world_to_screen = [&](float const * p3, float & sx, float & sy, float & sz) {
		V2 const pr = Proj(box, p3);
		sx = ox + pr.x;
		sy = oy + pr.y;
		float const rise = p3[2] * box.Zpx;
		sz = base_z - rise * 1.333f;
	};

	float const edge_r = (c.DamageMaterial == DamageLook::MATERIAL_WOOD) ? 0.16f : 0.11f;
	float const edge_g = (c.DamageMaterial == DamageLook::MATERIAL_WOOD) ? 0.12f : 0.10f;
	float const edge_b = (c.DamageMaterial == DamageLook::MATERIAL_WOOD) ? 0.09f : 0.10f;

	// 1. Extruded slab edge thickness strips along exposed broken wall top edges. A model has edges of its own.
	if (!(c.Model != nullptr && Building3D::Enabled()) && t > CL::DELAY_S * 0.65f && t < sink_start + SINK_S) {
		float const bx = static_cast<float>(c.Body.X - c.ShapeW / 2);
		float const by = static_cast<float>(c.Body.Y - c.ShapeH / 2);
		float const bw = static_cast<float>(c.Body.Width);
		float const bh = static_cast<float>(c.Body.Height);
		for (int i = 0; i < n; i++) {
			Panel const & q = panels[i];
			if ((q.Face != F_WALL_L && q.Face != F_WALL_R) || q.Blk < 0 || q.Blk >= box.Blocks || box.Tall[q.Blk] < 45.0f) {
				continue;
			}
			float const ps = Panel_Sink_Leptons(box, q, t, sink_start, depth);
			if (ps >= depth * 0.92f) {
				continue;
			}
			Aff3 const pm = (ps > 0.0f) ? Mul(Translate(0.0f, 0.0f, -ps), q.M) : q.M;
			float const disp = std::fabs(pm.m[0][3]) + std::fabs(pm.m[1][3]) + std::fabs(pm.m[2][3]);
			float const rot_amt = std::fabs(pm.m[0][0] - 1.0f) + std::fabs(pm.m[1][1] - 1.0f) + std::fabs(pm.m[2][2] - 1.0f);
			if (disp < 10.0f && rot_amt < 0.10f) {
				continue;
			}
			Poly reg = Region(box, q);
			Clip(reg, 1.0f, 0.0f, -bx);
			Clip(reg, -1.0f, 0.0f, bx + bw);
			Clip(reg, 0.0f, 1.0f, -by);
			Clip(reg, 0.0f, -1.0f, by + bh);
			if (reg.n < 3) {
				continue;
			}
			float min_x = reg.v[0].x, max_x = reg.v[0].x;
			for (int k = 1; k < reg.n; k++) {
				min_x = std::min(min_x, reg.v[k].x);
				max_x = std::max(max_x, reg.v[k].x);
			}
			float const * a_raw = q.P[q.N - 1];
			float const * b_raw = q.P[q.N - 2];
			V2 const ua = Proj(box, a_raw);
			V2 const ub = Proj(box, b_raw);
			float s0 = 0.0f, s1 = 1.0f;
			float const dx_u = ub.x - ua.x;
			if (std::fabs(dx_u) > 1e-4f) {
				float ta = (min_x - ua.x) / dx_u;
				float tb = (max_x - ua.x) / dx_u;
				if (ta > tb) {
					std::swap(ta, tb);
				}
				s0 = std::max(s0, ta);
				s1 = std::min(s1, tb);
			} else if (ua.x < min_x || ua.x > max_x) {
				continue;
			}
			if (s1 - s0 <= 1e-3f) {
				continue;
			}
			float a[3] = { a_raw[0] + (b_raw[0] - a_raw[0]) * s0, a_raw[1] + (b_raw[1] - a_raw[1]) * s0, a_raw[2] + (b_raw[2] - a_raw[2]) * s0 };
			float b_pt[3] = { a_raw[0] + (b_raw[0] - a_raw[0]) * s1, a_raw[1] + (b_raw[1] - a_raw[1]) * s1, a_raw[2] + (b_raw[2] - a_raw[2]) * s1 };
			float in3[3] = { 0.0f, 0.0f, 0.0f };
			if (q.Face == F_WALL_R) {
				in3[0] = -10.0f;
			} else {
				in3[1] = -10.0f;
			}
			float a_in[3] = { a[0] + in3[0], a[1] + in3[1], a[2] + in3[2] };
			float b_in[3] = { b_pt[0] + in3[0], b_pt[1] + in3[1], b_pt[2] + in3[2] };
			float ma[3], mb[3], mai[3], mbi[3];
			Apply(pm, a, ma);
			Apply(pm, b_pt, mb);
			Apply(pm, a_in, mai);
			Apply(pm, b_in, mbi);
			float qx[4], qy[4], qz[4];
			world_to_screen(ma, qx[0], qy[0], qz[0]);
			world_to_screen(mb, qx[1], qy[1], qz[1]);
			world_to_screen(mbi, qx[2], qy[2], qz[2]);
			world_to_screen(mai, qx[3], qy[3], qz[3]);
			float const edge_len = std::hypot(qx[1] - qx[0], qy[1] - qy[0]);
			if (edge_len < 3.0f) {
				continue;
			}
			float const pmargin = Panel_Ground_Margin(box, q, margin);
			if (qy[0] - oy > Ground_Row(box, qx[0] - ox, pmargin) || qy[1] - oy > Ground_Row(box, qx[1] - ox, pmargin)) {
				continue;
			}
			for (int k = 0; k < 4; k++) {
				qz[k] += 0.5f;
			}
			float const area2 = std::fabs((qx[1] - qx[0]) * (qy[2] - qy[0]) - (qy[1] - qy[0]) * (qx[2] - qx[0]));
			if (area2 < 2.0f) {
				continue;
			}
			GpuCfxShape bevel;
			bevel.List = GPU_CFX_WORLD;
			bevel.Blend = GPU_CFX_ALPHA;
			bevel.Kind = GPU_CFX_SOIL;
			bevel.Seed = CollapseMath::Hash01(c.Seed, 2400u + static_cast<uint32_t>(i));
			bevel.Time = now;
			bevel.R = edge_r;
			bevel.G = edge_g;
			bevel.B = edge_b;
			bevel.A = 0.78f * (1.0f - std::clamp(ps / std::max(depth, 1.0f), 0.0f, 1.0f));
			bevel.P[2] = 0.0f;
			Apply_Debris_Sun_Light(bevel);
			float const lx[4] = { -0.35f, 0.35f, 0.35f, -0.35f };
			float const ly[4] = { -0.35f, -0.35f, 0.35f, 0.35f };
			GpuCfx_Quad(bevel, qx, qy, lx, ly, qz);
		}
	}

	// 2. Pre-collapse squib dust jets (0.12s .. DELAY_S + 0.18s) along wall fracture seams.
	if (t >= 0.12f && t <= CL::DELAY_S + 0.18f) {
		float const ju = (t - 0.12f) / (CL::DELAY_S + 0.06f);
		int emitted = 0;
		for (int i = 0; i < n && emitted < 8; i++) {
			Panel const & q = panels[i];
			if ((q.Face != F_WALL_L && q.Face != F_WALL_R) || q.Row == 0) {
				continue;
			}
			if (((i + q.Col) & 1) != 0) {
				continue;
			}
			float p3[3] = { 0.5f * (q.P[0][0] + q.P[1][0]), 0.5f * (q.P[0][1] + q.P[1][1]), q.P[0][2] };
			float const out = (q.Face == F_WALL_R) ? 1.0f : 0.0f;
			float const outy = (q.Face == F_WALL_L) ? 1.0f : 0.0f;
			p3[0] += out * (26.0f + 95.0f * ju);
			p3[1] += outy * (26.0f + 95.0f * ju);
			float sx, sy, sz;
			world_to_screen(p3, sx, sy, sz);
			float const a = 0.56f * std::min(1.0f, ju / 0.18f) * (1.0f - ju);
			Lit_Puff(sx, sy, (6.0f + 13.0f * ju) * size, a, dr, dg, db, c.Seed + 2500u + static_cast<uint32_t>(i), ju, now, sz - 3.0f);
			emitted++;
		}
	}

	// 3. Active seam dust, warm internal cavity ember glows, and sparks (DELAY_S .. sink_start).
	if (t >= CL::DELAY_S && t < sink_start) {
		float const span_t = std::max(0.1f, sink_start - CL::DELAY_S);
		float const su = std::clamp((t - CL::DELAY_S) / span_t, 0.0f, 1.0f);
		float const dust_env = std::sin(3.1415927f * std::min(1.0f, su * 1.15f)) * (1.0f - 0.35f * su);
		int emitted = 0;
		for (int i = 0; i < n && emitted < 10; i++) {
			Panel const & q = panels[i];
			if ((q.Face != F_WALL_L && q.Face != F_WALL_R && q.Face != F_ROOF) || (i % 3) != 0) {
				continue;
			}
			float mid3[3] = { 0.5f * (q.P[0][0] + q.P[q.N - 1][0]), 0.5f * (q.P[0][1] + q.P[q.N - 1][1]), 0.5f * (q.P[0][2] + q.P[q.N - 1][2]) };
			float moved3[3];
			Apply(q.M, mid3, moved3);
			float sx, sy, sz;
			world_to_screen(moved3, sx, sy, sz);
			float const puff_age = std::fmod(su * 1.8f + CollapseMath::Hash01(c.Seed, 2600u + static_cast<uint32_t>(i)), 1.0f);
			float const pa = 0.34f * dust_env * (1.0f - puff_age * 0.7f);
			if (pa > 0.03f) {
				Lit_Puff(sx + east * 8.0f * puff_age, sy - 6.0f * puff_age, (9.0f + 16.0f * puff_age) * size, pa, dr * 0.92f, dg * 0.90f, db * 0.88f,
					c.Seed + 2650u + static_cast<uint32_t>(i), puff_age, now, sz - 3.0f);
			}
			if ((emitted & 1) == 0 && su < 0.72f) {
				float const glow_a = (0.24f + 0.10f * std::sin(11.0f * t + static_cast<float>(i))) * (1.0f - su / 0.72f) * flash_scale;
				GpuCfxShape gl;
				gl.List = GPU_CFX_LIGHT;
				gl.Blend = GPU_CFX_SCREEN;
				gl.Kind = GPU_CFX_GLOW;
				gl.Time = now;
				gl.R = 1.00f;
				gl.G = 0.44f;
				gl.B = 0.12f;
				gl.A = std::clamp(glow_a, 0.0f, 0.36f);
				gl.P[1] = 1.3f;
				gl.Upright = true;
				float const gr = (11.0f + 9.0f * size);
				GpuCfx_Box(gl, sx, sy, gr, gr * 0.75f, sz + 1.5f);
			}
			if (su < 0.65f && CollapseMath::Hash01(c.Seed ^ static_cast<uint32_t>(t * 14.0f), 2700u + static_cast<uint32_t>(i)) > 0.55f) {
				GpuCfxShape m;
				m.List = GPU_CFX_LIGHT;
				m.Blend = GPU_CFX_SCREEN;
				m.Kind = GPU_CFX_MOTE;
				m.Seed = CollapseMath::Hash01(c.Seed, 2750u + static_cast<uint32_t>(i));
				m.Time = now;
				if (c.Effect == CollapseMath::EFFECT_POWER) {
					m.R = 0.42f; m.G = 0.90f; m.B = 1.00f;
				} else if (c.Effect == CollapseMath::EFFECT_TIBERIUM) {
					m.R = c.BlueTiberium ? 0.18f : 0.24f;
					m.G = c.BlueTiberium ? 0.74f : 0.98f;
					m.B = c.BlueTiberium ? 1.00f : 0.44f;
				} else {
					m.R = 1.00f; m.G = 0.62f; m.B = 0.22f;
				}
				m.A = 0.85f * (1.0f - su / 0.65f);
				m.P[0] = 0.35f;
				m.P[1] = 1.0f;
				m.P[2] = 1.0f;
				m.Upright = true;
				GpuCfx_Box(m, sx + (CollapseMath::Hash01(c.Seed, 2780u + static_cast<uint32_t>(i)) - 0.5f) * 14.0f, sy - 10.0f * su, 3.0f, 3.0f, sz - 4.0f);
			}
			emitted++;
		}
		if (box.Mode == CollapseMath::COLLAPSE_BLOWOUT) {
			float const bcx = 0.5f * (box.X0 + box.X1);
			float const bcy = 0.5f * (box.Y0 + box.Y1);
			float const bcz = 0.35f * box.MaxTall;
			for (int k = 0; k < 4; k++) {
				float const off = (static_cast<float>(k) - 1.5f) * 34.0f;
				float const bp[3] = { bcx + off * 0.7f, bcy - off * 0.7f, bcz + (k & 1) * 14.0f };
				float sx, sy, sz;
				world_to_screen(bp, sx, sy, sz);
				float const page = std::fmod(su * 1.4f + CollapseMath::Hash01(c.Seed, 2680u + static_cast<uint32_t>(k)), 1.0f);
				float const pa = 0.48f * dust_env * (1.0f - page * 0.55f);
				if (pa > 0.03f) {
					Lit_Puff(sx + east * 6.0f * page, sy - 5.0f * page, (12.0f + 15.0f * page) * size, pa,
						dr * 0.68f, dg * 0.65f, db * 0.62f, c.Seed + 2690u + static_cast<uint32_t>(k), page, now, sz - 3.5f);
				}
			}
			if (su < 0.75f) {
				for (int k = 0; k < 2; k++) {
					float const off = (k == 0) ? -22.0f : 22.0f;
					float const gp[3] = { bcx + off * 0.7f, bcy - off * 0.7f, bcz };
					float sx, sy, sz;
					world_to_screen(gp, sx, sy, sz);
					float const ga = (0.30f + 0.12f * std::sin(13.0f * t + static_cast<float>(k) * 2.1f)) * (1.0f - su / 0.75f) * flash_scale;
					GpuCfxShape gl;
					gl.List = GPU_CFX_LIGHT;
					gl.Blend = GPU_CFX_SCREEN;
					gl.Kind = GPU_CFX_GLOW;
					gl.Time = now;
					gl.R = 1.00f;
					gl.G = 0.46f;
					gl.B = 0.14f;
					gl.A = std::clamp(ga, 0.0f, 0.40f);
					gl.P[1] = 1.2f;
					gl.Upright = true;
					float const gr = 13.0f * size;
					GpuCfx_Box(gl, sx, sy, gr, gr * 0.75f, sz + 1.0f);
				}
			}
		}
	}

	// 4. Directional ground-slap impact shockwave plume, dust ring, and gravel spray at actual landing edge.
	{
		float wx = 0.0f, wy = 0.0f;
		float const pulse = Impact_Pulse(box, t, wx, wy);
		float const t_imp = Is_Rigid_Topple(box)
			? Topple_Impact_Time(box)
			: ((box.Variant == VARIANT_FALL || (box.Variant == VARIANT_CRUSH && box.Mode == CollapseMath::COLLAPSE_BLOWOUT))
				? (CL::DELAY_S * ((box.Variant == VARIANT_CRUSH && box.Mode == CollapseMath::COLLAPSE_BLOWOUT) ? 0.55f : 1.0f)
					+ ((box.Variant == VARIANT_CRUSH && box.Mode == CollapseMath::COLLAPSE_BLOWOUT) ? 0.72f : 0.95f))
				: (CL::DELAY_S + 0.65f));
		(void)pulse;
		float const dt = t - t_imp;
		if (dt >= 0.0f && dt < 1.8f) {
			float const iu = dt / 1.8f;
			float const imp3[3] = { wx, wy, 0.0f };
			float ix, iy, iz;
			world_to_screen(imp3, ix, iy, iz);
			float const ring_r = (16.0f + 78.0f * std::sqrt(iu)) * size;
			GpuCfxShape ring;
			ring.List = GPU_CFX_WORLD;
			ring.Blend = GPU_CFX_ALPHA;
			ring.Kind = GPU_CFX_RING;
			ring.Time = now;
			ring.R = dr * 0.95f;
			ring.G = dg * 0.93f;
			ring.B = db * 0.90f;
			ring.A = 0.55f * std::min(1.0f, dt / 0.09f) * (1.0f - iu) * (1.0f - iu);
			ring.P[2] = 0.78f;
			ring.P[3] = 0.18f;
			GpuCfx_Box(ring, ix, iy, ring_r, ring_r * 0.52f, iz - 1.0f);

			for (int k = 0; k < 6; k++) {
				float const f = (static_cast<float>(k) - 2.5f) / 2.5f;
				float const spread = (14.0f + 34.0f * iu) * size;
				float const px = ix + f * spread + east * 10.0f * iu;
				float const py = iy + (CollapseMath::Hash01(c.Seed, 2800u + static_cast<uint32_t>(k)) - 0.5f) * 14.0f - (6.0f + 18.0f * iu);
				float const rad = (10.0f + 22.0f * std::sqrt(iu)) * size;
				float const a = 0.58f * std::min(1.0f, dt / 0.08f) * (1.0f - iu);
				Lit_Puff(px, py, rad, a, dr, dg, db, c.Seed + 2830u + static_cast<uint32_t>(k), iu, now, iz - 5.0f - 10.0f * iu);
			}
			if (dt < 0.95f) {
				float const gu = dt / 0.95f;
				for (int k = 0; k < 8; k++) {
					float const ang = 6.2831853f * CollapseMath::Hash01(c.Seed, 2860u + static_cast<uint32_t>(k));
					float const spd = (42.0f + 58.0f * CollapseMath::Hash01(c.Seed, 2880u + static_cast<uint32_t>(k))) * size;
					float const gx = ix + std::cos(ang) * spd * dt;
					float const gy = iy + std::sin(ang) * spd * 0.45f * dt - (65.0f * dt - 135.0f * dt * dt);
					GpuCfxShape clod;
					clod.List = GPU_CFX_WORLD;
					clod.Blend = GPU_CFX_ALPHA;
					clod.Kind = GPU_CFX_SOIL;
					clod.Seed = CollapseMath::Hash01(c.Seed, 2900u + static_cast<uint32_t>(k));
					clod.Time = now;
					clod.R = dr * 0.55f;
					clod.G = dg * 0.52f;
					clod.B = db * 0.50f;
					clod.A = 0.85f * (1.0f - gu);
					clod.P[2] = 0.0f;
					Cfx_Fragment(clod, gx, std::min(gy, iy + 8.0f), iz - 6.0f, 3.1f, 2.0f, clod.Seed * 6.28f, gu * 3.0f, true);
				}
			}
		}
	}

	// 5. Front-edge sink dust collar and dark rubble clods hiding the ground cut line.
	float const collar_start = sink_start - 0.35f;
	float const collar_end = sink_start + SINK_S + 1.2f;
	if (t >= collar_start && t <= collar_end) {
		float const cu = (t - collar_start) / std::max(0.1f, collar_end - collar_start);
		float const env = std::min(1.0f, (t - collar_start) / 0.35f) * std::min(1.0f, (collar_end - t) / 0.90f);
		float const c_margin = std::min(margin, 0.28f * box.MaxTall + 48.0f);
		int const per_edge = std::clamp(3 + std::max(c.W, c.H), 4, 8);
		for (int e = 0; e < 2; e++) {
			for (int k = 0; k < per_edge; k++) {
				float const u = (static_cast<float>(k) + 0.5f) / static_cast<float>(per_edge);
				float p3[3] = {
					(e == 0) ? (box.X0 + (box.X1 - box.X0) * u) : (box.X1 + c_margin * 0.35f),
					(e == 0) ? (box.Y1 + c_margin * 0.35f) : (box.Y0 + (box.Y1 - box.Y0) * u),
					0.0f
				};
				float sx, sy, sz;
				world_to_screen(p3, sx, sy, sz);
				float const rad = (13.0f + 16.0f * std::sqrt(cu)) * size;
				Lit_Puff(sx + east * 8.0f * cu, sy - 6.0f * cu, rad, 0.52f * env, dr * 0.88f, dg * 0.86f, db * 0.84f,
					c.Seed + 3000u + static_cast<uint32_t>(e * 32 + k), cu, now, sz - 4.0f);
				if ((k & 1) == 0) {
					GpuCfxShape clod;
					clod.List = GPU_CFX_WORLD;
					clod.Blend = GPU_CFX_ALPHA;
					clod.Kind = GPU_CFX_SOIL;
					clod.Seed = CollapseMath::Hash01(c.Seed, 3100u + static_cast<uint32_t>(e * 32 + k));
					clod.Time = now;
					float const scatter = CollapseMath::Hash01(c.Seed, 3200u + static_cast<uint32_t>(e * 32 + k));
					float const rad = 1.8f + 2.9f * clod.Seed;
					clod.R = dr * 0.80f;
					clod.G = dg * 0.78f;
					clod.B = db * 0.73f;
					clod.A = 0.78f * env;
					Cfx_Fragment(clod, sx + (scatter - 0.5f) * 18.0f, sy + (clod.Seed - 0.3f) * 9.0f,
						sz - 3.0f, rad, rad * 0.74f, scatter * 6.28f, clod.Seed * 1.14f, false);
				}
			}
		}
	}
}


/// The flood through the broken dam, the blocks' splashes in the river and the dust off the breaking wall.
void Draw_Dam_Effects(Collapse const & c, float t)
{
	using namespace CollapseSurf;
	float const now = Clock();
	Point2D origin(0, 0);
	TacticalMap->Coord_To_Pixel(c.Draw, origin);
	float const ox = static_cast<float>(origin.X);
	float const oy = static_cast<float>(origin.Y);
	float const base_z = Depth(c.Draw, 0.0f);
	auto seen = [&](float x, float y) {
		Coord at = c.Draw + Coord(static_cast<int>(x), static_cast<int>(y), 0);
		at.Z = Map.Get_Height_GL(at);
		return Visible(at);
	};
	auto place = [&](float x, float y, float z, float & sx, float & sy, float & sz) {
		float const p3[3] = { x, y, z };
		V2 const p = Proj(c.Surf, p3);
		sx = ox + p.x + 0.5f;
		sy = oy + p.y + 0.5f;
		sz = base_z - z * c.Surf.Zpx * 1.333f;
	};

	// White water is as bright as the scene lets it be.
	float const day = 0.15f + 0.58f * std::clamp(static_cast<float>(c.Parts[0].Light) / static_cast<float>(NORMAL_LIGHT), 0.0f, 1.0f);
	float const level = (c.DamLake > 0.0f) ? DamBreakMath::Torrent_Level(t) : 0.0f;
	if (level > 0.01f && GpuCfx_Can_Record(64)) {
		constexpr int STEPS = 9;
		constexpr float LIP_S = 0.26f;		// Seconds of water shown on the lake before the lip.
		float const land = std::sqrt(2.0f * c.DamLake / DamBreakMath::GRAVITY);
		float y0 = 0.0f, y1 = 0.0f;
		DamBreakMath::Torrent_Span(t, y0, y1);
		float const half = 0.5f * (y1 - y0) / CELL_LEPTON;
		float const front = t - DamBreakMath::FIRST_S;
		float const speed = DamBreakMath::FLOW_X * (0.55f + 0.45f * level);
		auto corner = [&](int step, float side) {
			float const s = -LIP_S + (land + 0.08f + LIP_S) * static_cast<float>(step) / static_cast<float>(STEPS);
			float const fall = std::max(s, 0.0f);
			GpuCfxCorner k = {};
			place(speed * s + 30.0f, 0.5f * (y0 + y1) + side * 0.5f * (y1 - y0) * (1.0f + 0.12f * fall),
				c.DamLake + 12.0f - 0.5f * DamBreakMath::GRAVITY * fall * fall, k.X, k.Y, k.Z);
			k.Z -= 3.0f;
			k.T0[0] = side;
			k.T0[1] = s;
			k.T0[2] = half;
			k.T0[3] = level;
			k.T1[0] = CollapseMath::Hash01(c.Seed, 8100u);
			k.T1[1] = front;
			k.T1[2] = std::fmod(now, 100.0f);
			k.T2[0] = land;
			k.Rgba[0] = 0.86f * day;
			k.Rgba[1] = 0.93f * day;
			k.Rgba[2] = 0.98f * day;
			k.Rgba[3] = 1.0f;
			return k;
		};
		for (int i = 0; i < STEPS; i++) {
			GpuCfxCorner const quad[4] = { corner(i, -1.0f), corner(i, 1.0f), corner(i + 1, 1.0f), corner(i + 1, -1.0f) };
			GpuCfx_Corners(GPU_CFX_WORLD, GPU_CFX_ALPHA, GPU_CFX_TORRENT, quad);
		}
		// Where the sheet strikes the river it boils: foam thrown up along the line and mist drifting off it.
		float const foot = speed * land + 30.0f;
		float const boil = level * std::clamp((front - land) / 0.25f, 0.0f, 1.0f);
		for (int i = 0; i < 34 && boil > 0.02f; i++) {
			bool const mist = i >= 20;
			float const life = mist ? 1.5f : 0.55f;
			float const turn = t / life + CollapseMath::Hash01(c.Seed, 8200u + static_cast<uint32_t>(i));
			float const u = turn - std::floor(turn);
			uint32_t const seed = c.Seed ^ (static_cast<uint32_t>(i + 100) * 2654435761u + static_cast<uint32_t>(turn) * 7919u);
			float const side = CollapseMath::Hash01(seed, 1u) * 2.0f - 1.0f;
			float sx = 0.0f, sy = 0.0f, sz = 0.0f;
			float const x = foot + (CollapseMath::Hash01(seed, 2u) - 0.35f) * 110.0f + (mist ? 260.0f : 90.0f) * u;
			float const y = 0.5f * (y0 + y1) + side * 0.52f * (y1 - y0);
			if (!seen(x, y)) {
				continue;
			}
			place(x, y, mist ? 60.0f + 190.0f * u : 20.0f + 150.0f * u * (1.0f - u), sx, sy, sz);
			float const share = std::sin(3.14159265f * u) * boil;
			if (mist) {
				Puff(sx, sy, 17.0f + 24.0f * u, 0.28f * share, 0.72f * day, 0.78f * day, 0.82f * day, seed, u, now, sz - 8.0f);
			} else {
				Puff(sx, sy, 7.0f + 10.0f * u, 0.42f * share, 0.78f * day, 0.84f * day, 0.88f * day, seed, u, now, sz - 6.0f);
			}
		}
	}

	for (int i = 0; i < DamBreakMath::BLOCKS; i++) {
		DamBreakMath::Block const b = DamBreakMath::Make_Block(i / DamBreakMath::ROWS, i % DamBreakMath::ROWS, c.Surf.Zpx, c.Seed);
		uint32_t const seed = c.Seed ^ (static_cast<uint32_t>(i + 1) * 2246822519u);
		float const run = t - b.Start;
		if (b.Washed || run < -0.05f) {
			continue;
		}
		DamBreakMath::Pose const pose = DamBreakMath::Block_Pose(b, t);
		float sx = 0.0f, sy = 0.0f, sz = 0.0f;
		if (run < 0.95f && (i % 2) == 0) {
			// Concrete dust out of the break, left hanging where the block tore loose.
			float const u = std::clamp((run + 0.05f) / 1.0f, 0.0f, 1.0f);
			place(b.Mid[0] + 40.0f + 90.0f * u, b.Mid[1], b.Mid[2] - 40.0f * u, sx, sy, sz);
			Lit_Puff(sx, sy, 9.0f + 17.0f * u, 0.46f * std::min(u / 0.12f, 1.0f) * (1.0f - u), 0.62f * day, 0.60f * day, 0.56f * day, seed + 1u, u, now, sz - 4.0f);
		}
		if (pose.Wet < 0.0f || pose.Wet > 0.75f || (i % 2) != 0 || !seen(pose.At[0], pose.At[1])) {
			continue;
		}
		if (pose.Wet < 0.20f && (i % 3) == 0) {
			WaterDisp::Impact(WaterDisp::Key(WaterDisp::FALLEN, seed), (static_cast<float>(c.Draw.X) + pose.At[0]) / CELL_LEPTON,
				(static_cast<float>(c.Draw.Y) + pose.At[1]) / CELL_LEPTON, 0.55f, 7.0f, 0.5f);
		}
		Coord const wet(c.Draw.X + int(pose.At[0]), c.Draw.Y + int(pose.At[1]), 0);
		ShaderFX::Water_Splash(seed, wet, 0.65f + 0.5f * CollapseMath::Hash01(seed, 2u), pose.Wet / 0.75f, now);
	}
}


/*
 * Dust rolling out round the footprint and billowing off the falling top, dark pieces flung off it, and smoke rising
 * from the wreck for a long while after. The dust is the colour of the ground: grey-tan, pale on snow; the smoke is
 * dark grey and drifts with the wind. Refineries/silos illuminate the dust cloud in Tiberium emerald/blue, and toppling
 * towers throw a directional dust plume when the upper spire crashes.
 */
void Draw_Dust(Collapse const & c, float t)
{
	float const level = CollapseMath::Dust_Level(t);
	float const now = Clock();
	bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
	float dr = snow ? 0.74f : 0.46f;
	float dg = snow ? 0.75f : 0.43f;
	float db = snow ? 0.78f : 0.38f;
	if (c.Effect == CollapseMath::EFFECT_TIBERIUM && t < 2.4f) {
		float const tib_mix = 0.48f * std::max(0.0f, 1.0f - t / 2.4f);
		float const tr = c.BlueTiberium ? 0.14f : 0.22f;
		float const tg = c.BlueTiberium ? 0.72f : 0.96f;
		float const tb = c.BlueTiberium ? 1.00f : 0.45f;
		dr = dr * (1.0f - tib_mix) + tr * tib_mix;
		dg = dg * (1.0f - tib_mix) + tg * tib_mix;
		db = db * (1.0f - tib_mix) + tb * tib_mix;
	}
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
			Puff(x + east * 10.0f * grow, y - CL::SKIRT_RISE_PX * grow, rad, CL::DUST_A * level, dr, dg, db, c.Seed + 400u + i, u, now, Depth(at, 4.0f + CL::SKIRT_RISE_PX * grow));
		}
	}

	float x0, y0;
	Project(c.Centre, x0, y0);
	float const tall = static_cast<float>(c.Span);
	float const width = static_cast<float>(c.Body.Width);

	// Directional crash impact dust plume when a toppled upper tower section slams into the ground.
	if (c.Mode == CollapseMath::COLLAPSE_TOPPLE) {
		float const crash_t = c.Topple.DelayS + c.Topple.FallS;
		float const ct = t - crash_t;
		if (ct >= 0.0f && ct < 2.6f) {
			float const cu = ct / 2.6f;
			float const upper_h = static_cast<float>(std::max(16, c.SplitRow - c.Top));
			float const ca = CL::DUST_A * 0.92f * std::min(1.0f, ct / 0.14f) * (1.0f - cu) * (1.0f - 0.4f * cu);
			for (int i = 0; i < 8; i++) {
				float const along = (0.28f + 0.72f * (static_cast<float>(i) / 7.0f)) * upper_h;
				float const px = x0 + c.Topple.Side * (along + 24.0f * cu) + east * 12.0f * cu;
				float const py = y0 + (CollapseMath::Hash01(c.Seed, 1600u + i) - 0.5f) * 10.0f - 14.0f * cu;
				float const rad = (11.0f + 26.0f * std::sqrt(cu)) * size;
				Lit_Puff(px, py, rad, ca, dr * 0.95f, dg * 0.95f, db * 0.95f, c.Seed + 1620u + i, cu, now, Depth(c.Centre, 8.0f + 14.0f * cu));
			}
		}
	}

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
		Lit_Puff(sx + drift, sy - rise, rad, a, grey, grey * 0.97f, grey * 0.94f, seed, age, now, Depth(c.Centre, 14.0f + std::max(0.0f, y0 - (sy - rise))));
	}

	Draw_Secondary_Effects(c, t, now);
	if (c.Surf.Variant != CollapseSurf::VARIANT_NONE) {
		Draw_Surface_Effects(c, t, now, dr, dg, db, east);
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
		Lit_Puff(sx + east * 16.0f * bu, by, rad, a, dr * 0.9f, dg * 0.9f, db * 0.9f, c.Seed + 700u + i, bu, now, Depth(c.Centre, 10.0f + std::max(0.0f, y0 - by)));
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
bool Add_Object_Part(Collapse & c, ShapeSet const * shape, int frame, int zadjust, ZGradientType grad, bool zwrite, int light, bool ground_flat = false, Point2D const & offset = Point2D(0, 0))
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
	part.Offset = offset;
	part.Grad = grad;
	part.ZWrite = zwrite;
	part.Wreck = true;
	part.IsGroundFlat = ground_flat;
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
	HdPictures::Shown shown = { shape, frame };
	HdPictures::Replace(*type, building.ID, !anim.Is_Disabled(), shown);
	Part & part = c.Parts[c.PartCount];
	part.Shape = shown.Shape;
	part.Frame = shown.Frame;
	part.Stock = shape;
	part.StockFrame = frame;
	// AnimClass::Draw_It: ZAdjust + YDrawOffset less its own height; Draw_Picture adds the structure's height back.
	part.ZAdjust = anim.ZAdjust + type->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(anim.Height) + TacticalMap->Z_Lepton_To_Pixel(c.Draw.Z);
	part.Offset = TacticalMap->Coord_To_Pixel_Absolute(anim.Render_Coord()) - TacticalMap->Coord_To_Pixel_Absolute(building.Render_Coord()) + Point2D(0, type->YDrawOffset);
	part.Grad = type->IsFlat ? ZGRAD_GROUND : ZGRAD_90DEG;
	part.ZWrite = false;
	part.Wreck = false;
	part.IsGroundFlat = type->IsFlat;
	if (anim.AlternativeDrawer != nullptr && c.Scheme >= 0) {
		part.Drawer = DRAWER_OBJECT;
		part.Light = type->IsUseNormalLight
			? NORMAL_LIGHT
			: (GpuSprite_Light_Frame() ? building.Apparent_Brightness(Map[c.At].Display_Object_Brightness()) : static_cast<int>(anim.AlternativeBrightness));
	} else {
		part.Drawer = DRAWER_ANIM;
		part.Light = type->IsUseNormalLight ? NORMAL_LIGHT : Map[anim.Render_Coord().As_Cell()].Display_Object_Brightness();
	}
	if (!Read_Profile(part)) {
		return false;
	}
	c.PartCount++;
	return true;
}


/*
 * The HD artwork was turned off: puts the 1999 pictures back, and leaves out a part that has none. False when the body
 * itself has none (a laser turret on its lift), so there is nothing to show any more.
 */
bool Drop_Hd_Pictures(Collapse & c)
{
	if (HdPictures::Is_Hd_Only(c.Parts[0].Shape)) {
		return false;
	}
	c.Parts[0].ZAdjust = c.Parts[0].StockZAdjust;
	for (int i = 1; i < c.PartCount;) {
		Part & part = c.Parts[i];
		if (HdPictures::Is_Hd_Only(part.Shape)) {
			part.Shape = part.Stock;
			part.Frame = part.StockFrame;
			if (!Read_Profile(part)) {
				std::move(c.Parts + i + 1, c.Parts + c.PartCount, c.Parts + i);
				c.PartCount--;
				continue;
			}
		}
		i++;
	}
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
	int const light = building.Apparent_Brightness(Map[c.At].Display_Object_Brightness());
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

CollapseMath::BuildingProfile Build_Building_Profile(BuildingClass const & building, Collapse const & c)
{
	BuildingTypeClass const & type = *building.Class;
	CollapseMath::BuildingProfile p;
	p.FootprintW = c.W;
	p.FootprintH = c.H;
	p.ArtHeightPx = std::max(1, c.Bottom - c.Top);

	int power = type.Power;
	for (int i = 0; i < BUILDING_UPGRADE_MAX; i++) {
		if (building.Upgrades[i] != nullptr && building.Upgrades[i]->Power > 0) {
			power += building.Upgrades[i]->Power;
		}
	}
	p.PowerOutput = std::max(0, power);
	p.TiberiumCapacity = std::max(0, type.Capacity);
	p.IsRefinery = type.IsRefinery || type.IsSiloDamage;
	p.IsIndustrial = type.IsWeaponsFactory || type.IsConstructionYard || type.IsHelipad || type.IsAirstrip
		|| type.IsCanUnitRepair || type.IsGDIBarracks || type.IsNODBarracks || type.IsRefinery || type.IsWeeder
		|| type.IsNukeSilo || type.Is_Factory();
	p.IsTower = type.IsRadar || type.IsHasChargeAnim || type.IsSAM || type.IsTemple || type.HasSpotlight
		|| (type.IsBaseDefense && type.Upgrades > 0) || Is_Tech_Center(type);
	p.IsDefense = type.IsBaseDefense || type.IsSAM || type.IsHasChargeAnim || type.IsEMPulseCannon;
	p.IsEnergyDefense = type.IsHasChargeAnim || type.IsEMPulseCannon || type.IsSAM
		|| (type.IsBaseDefense && (type.IsPowered || type.Upgrades > 0 || building.UpgradeLevel > 0));
	p.IsTurreted = type.IsTurretEquipped || type.IsTickTank || type.IsArtillary || type.IsJuggernaut
		|| type.IsTurretAnimAVoxel || type.IsBarrelAnimAVoxel;
	p.IsVolatile = type.IsExploding;
	p.IsC4Kill = building.IsGoingToBlow;
	p.IsBunker = (type.Armor == ARMOR_CONCRETE || (Rule != nullptr && &type == Rule->WallTower))
		&& !p.IsIndustrial && !p.IsTower && !p.IsDefense && !p.IsTurreted
		&& p.PowerOutput <= 0 && p.TiberiumCapacity <= 0 && !p.IsRefinery && !p.IsVolatile && !type.IsCanUnitReload;
	return p;
}


void Populate_Voxel_Chunks(Collapse & c, float start_time)
{
	if (c.VoxelCount <= 0) {
		return;
	}
	for (int i = 0; i < c.VoxelCount; i++) {
		VoxelPart const & vp = c.Voxels[i];
		VoxelChunk vc;
		vc.Data = vp.Data;
		vc.BaseMatrix = vp.Matrix;
		vc.Start = c.Centre + Coord(0, 0, 72);
		float const ang = CollapseMath::Hash01(c.Seed, 1710u + static_cast<uint32_t>(i)) * 6.2831853f;
		float const spd = 75.0f + 70.0f * CollapseMath::Hash01(c.Seed, 1730u + static_cast<uint32_t>(i));
		vc.Vx = std::cos(ang) * spd;
		vc.Vy = std::sin(ang) * spd;
		vc.Vz = 210.0f + 80.0f * CollapseMath::Hash01(c.Seed, 1750u + static_cast<uint32_t>(i));
		vc.Wx = (CollapseMath::Hash01(c.Seed, 1770u + static_cast<uint32_t>(i)) * 2.0f - 1.0f) * 7.5f;
		vc.Wy = (CollapseMath::Hash01(c.Seed, 1790u + static_cast<uint32_t>(i)) * 2.0f - 1.0f) * 7.5f;
		vc.Wz = (CollapseMath::Hash01(c.Seed, 1810u + static_cast<uint32_t>(i)) * 2.0f - 1.0f) * 6.0f;
		vc.StartTime = start_time + 0.04f * static_cast<float>(i);
		vc.Light = vp.Light;
		vc.Launch = true;
		c.VoxelChunks.push_back(vc);
	}
}


void Populate_Collapse_Chunks(Collapse & c)
{
	Part const & body = c.Parts[0];
	int const tall = std::max(1, c.Bottom - c.Top);
	int const cells = std::max(1, c.W * c.H);
	float const pre_delay = c.IsC4Kill ? CollapseMath::Look::BLOWOUT_PRE_C4_S : CollapseMath::Look::BLOWOUT_PRE_S;
	c.SplitRow = CollapseMath::Topple_Split_Row(c.Top, c.Bottom, c.Seed);
	c.Topple = CollapseMath::Make_Topple_Params(c.Seed);

	DebrisRgb palette[24] = {};
	int const palette_count = Sample_Body_Palette_Colors(body.Shape, body.Frame, Body_Converter(c), c.DamageMaterial, c.Seed, palette, ARRAY_SIZE(palette));

	int frag_count = 0;
	float launch_delay = pre_delay;
	float ny_min = -0.75f, ny_max = 0.25f;
	float y_bias_px = -static_cast<float>(tall) * 0.22f;
	if (c.Mode == CollapseMath::COLLAPSE_BLOWOUT) {
		frag_count = std::clamp(18 + cells * 4, 22, 42);
		launch_delay = pre_delay;
	} else if (c.Mode == CollapseMath::COLLAPSE_IMPLODE) {
		frag_count = std::clamp(14 + cells * 3, 18, 36);
		launch_delay = pre_delay;
		ny_min = -0.85f;
		ny_max = -0.15f;
		y_bias_px = -static_cast<float>(tall) * 0.34f;
	} else if (c.Mode == CollapseMath::COLLAPSE_TOPPLE) {
		frag_count = 14;
		launch_delay = CollapseMath::Look::TOPPLE_DELAY_S;
		ny_min = -0.60f;
		ny_max = -0.25f;
		y_bias_px = static_cast<float>(c.SplitRow - (c.Top + tall / 2)) * 0.5f - 8.0f;
	} else {
		frag_count = std::clamp(10 + cells * 2, 12, 24);
		launch_delay = CollapseMath::Look::DELAY_S;
		ny_min = -0.70f;
		ny_max = -0.20f;
		y_bias_px = -static_cast<float>(tall) * 0.32f;
	}

	float const spread_x = std::clamp(static_cast<float>(c.Body.Width) * 0.34f, 10.0f, 44.0f);
	float const spread_y = std::clamp(static_cast<float>(tall) * 0.22f, 6.0f, 20.0f);
	for (int i = 0; i < frag_count; i++) {
		uint32_t const idx = static_cast<uint32_t>(i);
		float const nx = (CollapseMath::Hash01(c.Seed, 1100u + idx) * 2.0f - 1.0f) * 0.92f;
		float const ny = ny_min + (ny_max - ny_min) * CollapseMath::Hash01(c.Seed, 1150u + idx);
		float const start_h = std::clamp(static_cast<float>(tall) * (0.20f + 0.65f * (0.5f - ny * 0.5f)), 4.0f, static_cast<float>(std::max(10, tall)));
		DebrisFragment df;
		df.RelX = nx * spread_x;
		df.RelY = y_bias_px + (CollapseMath::Hash01(c.Seed, 1200u + idx) * 2.0f - 1.0f) * spread_y;
		float const base_sz = 2.6f + 3.0f * CollapseMath::Hash01(c.Seed, 1250u + idx);
		float const aspect = 0.60f + 0.55f * CollapseMath::Hash01(c.Seed, 1275u + idx);
		df.Rx = std::clamp(base_sz, 2.2f, 5.8f);
		df.Ry = std::clamp(base_sz * aspect, 1.8f, 4.8f);
		DebrisRgb const & col = palette[i % std::max(1, palette_count)];
		float const shade = 0.85f + 0.30f * CollapseMath::Hash01(c.Seed, 1290u + idx);
		df.R = std::clamp(col.R * shade, 0.08f, 0.90f);
		df.G = std::clamp(col.G * shade, 0.08f, 0.90f);
		df.B = std::clamp(col.B * shade, 0.08f, 0.90f);
		df.SpinRate = (CollapseMath::Hash01(c.Seed, 1310u + idx) < 0.5f ? -1.0f : 1.0f) * (6.0f + 8.0f * CollapseMath::Hash01(c.Seed, 1320u + idx));
		df.SpinPhase = CollapseMath::Hash01(c.Seed, 1340u + idx) * 6.2831853f;
		df.IsTibCrystal = (c.Effect == CollapseMath::EFFECT_TIBERIUM) && ((i % 4) == 0);
		df.EmberTrail = (c.IsC4Kill || c.Mode == CollapseMath::COLLAPSE_BLOWOUT || c.Mode == CollapseMath::COLLAPSE_IMPLODE)
			&& (CollapseMath::Hash01(c.Seed, 820u + idx) < 0.28f);
		df.ElectricTrail = (c.Effect == CollapseMath::EFFECT_POWER) && ((i % 5) == 0);
		df.Params = CollapseMath::Make_Chunk_Params(c.Mode, c.Effect, c.IsC4Kill, nx, ny, start_h, launch_delay, c.Seed, i);
		c.Debris.push_back(df);
	}

	if (c.Mode == CollapseMath::COLLAPSE_BLOWOUT) {
		Populate_Voxel_Chunks(c, pre_delay);
	} else if (c.Mode == CollapseMath::COLLAPSE_IMPLODE) {
		Populate_Voxel_Chunks(c, 0.18f);
	} else if (c.Mode == CollapseMath::COLLAPSE_TOPPLE) {
		Populate_Voxel_Chunks(c, CollapseMath::Look::TOPPLE_DELAY_S);
	}
}

}


namespace
{

// The collapse's own copy of one build-up file (see CollapseMath::Body_Needs_Own_Copy).
struct BuildupCopy
{
	std::string File;	// The file name as read, upper-cased: the copy's content depends on nothing else.
	ShapeSet const * Shape = nullptr;	// Null when the file was missing or did not match the art on first load.
};

/*
 * Loaded the first time a structure dies during a build-up drawn from that file, and kept for the session, as
 * TurretSink keeps its build-up copies: a copy is never freed, since pointer-keyed caches (materials, the sprite atlas,
 * render snapshots on the render thread) may still hold its address. Keyed by the file and not by the type, because
 * the types are rebuilt at every scenario load (a map may change a structure's Image= or add a type that takes another
 * type's heap index). Memory stays at one copy per file.
 */
std::vector<BuildupCopy> _BuildupCopies;


ShapeSet const * Own_Buildup_Copy(BuildingTypeClass const & type, ShapeSet const & art)
{
	if (Scen == nullptr || type.BuildupFilename.empty()) {
		return nullptr;
	}
	// The same file BuildingTypeClass::Get_Buildup_Data read; the type's own pointer and its anim timing are not touched.
	char fullname[MAX_PATH];
	_makepath(fullname, NULL, NULL, type.BuildupFilename, ".SHP");
	type.Theater_Naming_Convention(fullname, Scen->Theater);
	char key[MAX_PATH];
	strncpy(key, fullname, sizeof(key) - 1);
	key[sizeof(key) - 1] = '\0';
	_strupr(key);

	ShapeSet const * shape = nullptr;
	auto const found = std::find_if(_BuildupCopies.begin(), _BuildupCopies.end(),
		[&key](BuildupCopy const & copy) { return copy.File == key; });
	if (found != _BuildupCopies.end()) {
		shape = found->Shape;
	} else {
		BuildupCopy copy;
		copy.File = key;
		ArtFileClass file(fullname);
		if (file.Is_Available()) {
			shape = static_cast<ShapeSet const *>(Load_Alloc_Data(file));
			if (shape != nullptr && CollapseMath::Body_Copy_Fits(art.Get_Count(), art.Get_Width(), art.Get_Height(),
					shape->Get_Count(), shape->Get_Width(), shape->Get_Height())) {
				GpuMaterial_On_Shp_Retrieved(fullname, shape);
				Tc32_On_Shp_Demand_Loaded(fullname, shape);
			} else if (shape != nullptr) {
				delete [] (char *)shape;	// Not the art the building was drawn with: never handed out, so freed at once.
				shape = nullptr;
			}
		}
		copy.Shape = shape;
		_BuildupCopies.push_back(copy);
	}
	// Checked again on every death, cached or not: a copy stands in only for art with its frames and canvas.
	if (shape == nullptr || !CollapseMath::Body_Copy_Fits(art.Get_Count(), art.Get_Width(), art.Get_Height(),
			shape->Get_Count(), shape->Get_Width(), shape->Get_Height())) {
		return nullptr;
	}
	return shape;
}

}


namespace
{

// A broken dam: the wave down the river (waterdisp.h) and the mist over the foot of the breach. Render only.
struct DamBreak
{
	int StartFrame = 0;
	uint32_t Seed = 0;
	Coord Centre;
	int LakeZ = 0;						// Leptons.
	float UpX = 0.0f, UpY = 0.0f, DownX = 0.0f, DownY = 0.0f;	// First water on either side, cells.
	float DirX = 1.0f, DirY = 0.0f;
	float Half = 1.0f;
};
std::vector<DamBreak> _DamBreaks;

constexpr int DAM_REACH = 8;			// Cells looked at on every side for the river.
constexpr float DAM_MIST_S = 4.5f;


/// <summary>
/// Takes note of a dam that is destroyed in sight with a lake behind it and a river at its foot; null for anything else.
/// </summary>
DamBreak const * Note_Dam(BuildingClass const & building)
{
	BuildingTypeClass const & type = *building.Class;
	if ((!Options.WaterDisplacement && !Options.BuildingCollapse) || type.IniName != "CTDAM" || !Visible(building.Center_Coord())) {
		return nullptr;
	}
	Cell const at = building.PositionCoord.As_Cell();
	int const x0 = at.X;
	int const y0 = at.Y;
	int const x1 = x0 + std::max(1, type.Width()) - 1;
	int const y1 = y0 + std::max(1, type.Height()) - 1;
	WaterDispMath::DamSides const sides = WaterDispMath::Find_Dam_Sides(x0, y0, x1, y1, DAM_REACH, [](int x, int y) {
		WaterDispMath::DamCell c;
		Cell const cell(x, y);
		c.Valid = Map.In_Radar(cell);
		if (c.Valid) {
			CellClass const & cc = Map[cell];
			c.Water = GpuTerrain_Cell_Is_Water(cc);
			c.Height = cc.Height;
		}
		return c;
	});
	if (!sides.Found || !sides.DownWater || !sides.UpWater || sides.UpHeight <= sides.DownHeight) {
		return nullptr;
	}
	bool const along_x = sides.DownX != 0.0f;
	float const mid_x = 0.5f * static_cast<float>(x0 + x1 + 1);
	float const mid_y = 0.5f * static_cast<float>(y0 + y1 + 1);
	float const deep = 0.5f * static_cast<float>(along_x ? x1 - x0 + 1 : y1 - y0 + 1);
	float const up = deep + static_cast<float>(std::max(sides.UpCells, 1)) - 0.5f;
	float const down = deep + static_cast<float>(std::max(sides.DownCells, 1)) - 0.5f;
	DamBreak d;
	d.StartFrame = Frame;
	d.Seed = static_cast<uint32_t>(building.ID) * 2654435761u + 0x5BD1E995u;
	d.Centre = building.Center_Coord();
	d.LakeZ = sides.UpHeight * LEVEL_LEPTON_H;
	d.DirX = sides.DownX;
	d.DirY = sides.DownY;
	d.UpX = mid_x - d.DirX * up;
	d.UpY = mid_y - d.DirY * up;
	d.DownX = mid_x + d.DirX * down;
	d.DownY = mid_y + d.DirY * down;
	d.Half = 0.5f * static_cast<float>(along_x ? y1 - y0 + 1 : x1 - x0 + 1);
	_DamBreaks.push_back(d);
	DebugString("[WATERDISP] dam %d,%d gives way toward %.0f,%.0f: water %d cells above it, %d below, levels %d and %d\n",
		x0, y0, d.DirX, d.DirY, sides.UpCells, sides.DownCells, sides.UpHeight, sides.DownHeight);
	return &_DamBreaks.back();
}


void Draw_Dam_Breaks(void)
{
	float const now = Clock();
	for (auto it = _DamBreaks.begin(); it != _DamBreaks.end();) {
		float const t = (static_cast<float>(Frame - it->StartFrame) + RenderInterp::Alpha()) / static_cast<float>(TICKS_PER_SECOND);
		if (t < -1.0f || t > DAM_MIST_S) {
			it = _DamBreaks.erase(it);
			continue;
		}
		DamBreak const & d = *it;
		++it;
		if (!Visible(d.Centre)) {
			continue;
		}
		if (t < 1.0f) {
			WaterDisp::Breach(WaterDisp::Key(WaterDisp::DAM, d.Seed), d.UpX, d.UpY, d.DownX, d.DownY, d.DirX, d.DirY, d.Half);
		}
		// Spray thrown up where the water falls to the lower river, and mist carried down with it.
		float const pour = t - 0.35f;
		if (pour <= 0.0f || !GpuCfx_Can_Record(24)) {
			continue;
		}
		float const force = std::min(pour / 0.25f, 1.0f) * std::clamp(1.0f - pour / (DAM_MIST_S - 0.35f), 0.0f, 1.0f);
		for (int i = 0; i < 20; i++) {
			bool const spray = i < 8;
			float const life = spray ? 0.62f : 1.7f;
			float const turn = pour / life + CollapseMath::Hash01(d.Seed, 900u + static_cast<uint32_t>(i));
			float const u = turn - std::floor(turn);
			if (pour < u * life) {
				continue;		// Its throw began before the water came.
			}
			uint32_t const seed = d.Seed ^ (static_cast<uint32_t>(i) * 2654435761u + static_cast<uint32_t>(turn) * 7919u);
			float const side = (CollapseMath::Hash01(seed, 1u) * 2.0f - 1.0f) * d.Half * 1.1f;
			float const along = (CollapseMath::Hash01(seed, 2u) - 0.4f) * 0.9f + u * (spray ? 0.8f : 2.4f);
			Coord p(static_cast<int>((d.DownX + d.DirX * along - d.DirY * side) * CELL_LEPTON_W), static_cast<int>((d.DownY + d.DirY * along + d.DirX * side) * CELL_LEPTON_H), 0);
			p.Z = Map.Get_Height_GL(p);
			if (!Visible(p)) {
				continue;
			}
			float x = 0.0f, y = 0.0f;
			Project(p, x, y);
			if (spray) {
				float const rad = 13.0f + 17.0f * u;
				float const climb = 34.0f * (1.0f - (1.0f - 2.0f * u) * (1.0f - 2.0f * u)) * (0.6f + 0.6f * CollapseMath::Hash01(seed, 3u));
				GpuCfxShape s;
				s.List = GPU_CFX_WORLD;
				s.Blend = GPU_CFX_ALPHA;
				s.Kind = GPU_CFX_SPRAY;
				s.Seed = CollapseMath::Hash01(seed, 4u);
				s.Age = u;
				s.Time = now;
				s.R = 0.84f;
				s.G = 0.92f;
				s.B = 0.97f;
				s.A = 0.70f * force * (1.0f - u);
				s.P[2] = 0.68f;
				GpuCfx_Box(s, x + 0.5f, y - climb + 0.5f, rad, rad * 1.1f, Depth(p, 10.0f + climb));
			} else {
				float const rise = 6.0f + 30.0f * u;
				Puff(x, y - rise, 18.0f + 26.0f * u, 0.46f * force * std::sin(3.14159265f * u), 0.82f, 0.88f, 0.92f, seed, u, now, Depth(p, 12.0f + rise));
			}
		}
	}
}


bool Break_Deployed(BuildingClass const & building);


uint32_t Collapse_Seed(BuildingClass const & building)
{
	return(static_cast<uint32_t>(building.ID) * 2654435761u + 0x5BD1E995u);
}

}


bool CollapseFX::Is_Falling(BuildingClass const & building)
{
	uint32_t const seed = Collapse_Seed(building);
	return(std::any_of(_Collapses.begin(), _Collapses.end(), [seed](Collapse const & c) { return(c.Seed == seed); }));
}


void CollapseFX::Building_Removed(BuildingClass const & building)
{
	DamBreak const * dam = nullptr;
	if (GpuSprite_Skip_Cpu && TacticalMap != nullptr && building.Class != nullptr && !building.IsInLimbo && building.Strength == 0) {
		dam = Note_Dam(building);
		if (Break_Deployed(building)) {
			return;
		}
	}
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
	int body_zadjust = HdPictures::Body_ZAdjust(type, shape);
	int stock_zadjust = type.NormalZAdjust;
	if (unloading && type.DeployingAnim != nullptr) {
		// A factory letting a vehicle out is drawn with its deploying picture (BuildingClass::Draw_It).
		shape = type.DeployingAnim;
		body_zadjust = 0;
		stock_zadjust = 0;
	}
	Collapse c;
	c.StartFrame = Frame;
	c.Draw = building.Render_Coord();
	c.Centre = building.Center_Coord();
	c.At = building.PositionCoord.As_Cell();
	c.Scheme = (!type.IsTerrainPalette && building.House != nullptr) ? building.House->Scheme : -1;
	c.Type = &type;
	c.W = std::max(1, type.Width());
	c.H = std::max(1, type.Height());
	c.Seed = Collapse_Seed(building);
	c.ZShape = type.Width() < 6;
	c.ZPoint = Point2D(144, 172) + type.ZShapePointMove;
	c.ZPoint -= TacticalMap->Coord_To_Pixel_Absolute(Coord(type.Width() * CELL_LEPTON - CELL_LEPTON, type.Height() * CELL_LEPTON - CELL_LEPTON, 0));

	// The last picture the structure was drawn with (BuildingClass::Draw_It), lit as TechnoClass::Techno_Draw_Object lit it.
	int shapenum = building.Shape_Number();
	if (!unloading && shape != nullptr) {
		TurretSink::Body(&building, shape, shapenum);
	}
	if (CollapseMath::Body_Needs_Own_Copy(shape, type.BuildupData, type.IsDemandLoadBuildup, type.IsFreeBuildup)) {
		// Killed during its build-up: the type frees that art as the building is deleted, so draw a copy that stays.
		shape = Own_Buildup_Copy(type, *shape);
		if (shape == nullptr) {
			return;
		}
	}
	int const brightness = IonStormClass::Night_Object_Brightness(Map[c.At].Display_Object_Brightness() + type.ExtraLight);
	Part & body = c.Parts[0];
	body.Shape = shape;
	body.Frame = shape != nullptr ? std::min(shapenum, shape->Get_Count() / 2) : 0;
	body.ZAdjust = body_zadjust;
	body.StockZAdjust = stock_zadjust;
	body.Light = brightness;
	body.ZWrite = true;
	body.Wreck = true;
	c.PartCount = 1;
	if (!Read_Body(c)) {
		// The model can be here when the theater that carries the picture
		// is not. Use the footprint and height only for dust and timing.
		// This record will stand only if we can capture the actual model.
		if (!Building3D::Enabled()) {
			return;
		}
		body.Shape = nullptr;
		int const half = 12 * (c.W + c.H);
		int const rise = LEVEL_PIXEL_H_1 * std::max(1, type.ZHeight);
		c.ShapeW = 2 * half;
		c.ShapeH = 2 * (half + rise);
		c.Body = Rect(0, 0, c.ShapeW, half + rise);
		c.Bottom = c.Body.Height - 1;
		body.Base.assign(c.ShapeW, static_cast<short>(c.Bottom));
	}
	bool const damaged = building.HealthRatio <= Rule->ConditionYellow;
	// The bib (a war factory's front, laid over the vehicle leaving it) and, while a vehicle leaves, the floor under the
	// door and the door itself (BuildingClass::Draw_It, Draw_Extras).
	auto const * foundry = FoundryArt::Select(building);
	ShapeSet const * apron = foundry != nullptr ? foundry->Apron : type.BibShape;
	bool const bib = building.BState != BSTATE_CONSTRUCTION && Add_Object_Part(c, apron, shapenum, -1, ZGRAD_GROUND, true, brightness, true);
	bool const under = unloading && Add_Object_Part(c, type.UnderDoorAnim, damaged ? 1 : 0, 0, ZGRAD_GROUND, true, brightness, true);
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
			door = Add_Object_Part(c, type.DoorAnim, frame, -5, ZGRAD_GROUND, false, IonStormClass::Night_Object_Brightness(Map[c.At].Display_Object_Brightness()), false);
		}
	}
	// Every animation standing on it or laid round it at its own offset: a radar dish, lights, turbines and the other
	// upgrades (an upgrade is drawn as one of the structure's animations), smokestacks, a turret drawn as a sprite.
	int anims = 0;
	for (int i = 0; i < BANIM_COUNT; i++) {
		AnimClass const * anim = building.Anims[i];
		if (anim == nullptr || (foundry != nullptr && anim->Class != nullptr && FoundryArt::Stock_Animation(anim->Class->IniName))) {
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
	// A laser turret's gun drawn as a picture of its own, as it was last drawn (turretsink.h).
	ShapeSet const * gun = nullptr;
	int gun_frame = 0;
	int gun_zadjust = 0;
	if (TurretSink::Gun(&building, false, gun, gun_frame, gun_zadjust)) {
		Add_Object_Part(c, gun, gun_frame, gun_zadjust, ZGRAD_90DEG, false, brightness, false, type.AnimData[BANIM_TURRET].Location);
	}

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

	CollapseMath::BuildingProfile const profile = Build_Building_Profile(building, c);
	c.Mode = CollapseMath::Select_Mode(profile, c.Seed);
	c.Effect = CollapseMath::Effect_Of(profile);
	c.DamageMaterial = Building_Material(type);
	c.IsC4Kill = profile.IsC4Kill;
	c.BlueTiberium = (c.Effect == CollapseMath::EFFECT_TIBERIUM) && Has_Blue_Tiberium(c.At, c.W, c.H);
	// The cuts are made for the dam's own picture, whose wall faces +X.
	c.IsDam = dam != nullptr && dam->DirX > 0.0f && c.ShapeW == DamBreakMath::ART_W && c.ShapeH == DamBreakMath::ART_H;
	if (c.IsDam) {
		// Concrete, whatever power a map has it make.
		c.DamLake = static_cast<float>(std::max(dam->LakeZ - c.Draw.Z, 0));
		c.Mode = CollapseMath::COLLAPSE_SINK;
		c.Effect = CollapseMath::EFFECT_NONE;
		c.DamageMaterial = DamageLook::MATERIAL_CONCRETE;
	}
	Populate_Collapse_Chunks(c);
	// The body breaks by its surfaces (option "Collapse style"); art the box cannot read keeps today's slabs.
	int const style = std::clamp(Options.CollapseStyle, 0, 2);
	if (c.IsDam) {
		Collapse_Body_Box(building, c.Surf);
		// The ground line of a piece is the row of the river under it, along Y.
		c.Surf.X1 = 0.0f;
		c.Surf.Y1 = 100000.0f;
		c.Surf.Variant = CollapseSurf::VARIANT_NONE;
	} else if (style != 0 && Collapse_Body_Box(building, c.Surf)) {
		c.Surf.Seed = c.Seed;
		c.Surf.Mode = static_cast<int>(c.Mode);
		c.Surf.Variant = (style == 2) ? CollapseSurf::VARIANT_FALL : CollapseSurf::VARIANT_CRUSH;
		DebugString("[COLLAPSE3D] %s variant %d box %.0f,%.0f..%.0f,%.0f zpx %.4f blocks %d tall %.0f %.0f %.0f %.0f strips %.0f..%.0f..%.0f..%.0f..%.0f\n",
			type.IniName.c_str(), c.Surf.Variant, c.Surf.X0, c.Surf.Y0, c.Surf.X1, c.Surf.Y1, c.Surf.Zpx, c.Surf.Blocks,
			c.Surf.Tall[0], c.Surf.Tall[1], c.Surf.Tall[2], c.Surf.Tall[3],
			c.Surf.Left[0], c.Surf.Right[0], c.Surf.Right[1], c.Surf.Right[2], c.Surf.Right[3]);
	}

	if (!c.IsDam) {
		c.Model = Building3D::Take_Wreck(building, static_cast<int>(c.Mode),
			GpuMeshWreck::Times_Of(c.Mode, c.Kind, c.Surf.Variant, CollapseSurf::Is_Rigid_Topple(c.Surf), c.IsC4Kill), c.Seed);
	}
	if (c.Model == nullptr && body.Shape == nullptr) {
		return;
	}
	if (c.Model != nullptr) {
		c.ModelBib = bib && !Building3D::Hides_Bib(building);
		if (Building3D::Hides_Voxel_Turret(building)) {
			c.VoxelCount = 0;		// The gun is one of the model's.
			c.VoxelChunks.clear();
		}
	}

	DebugString("[COLLAPSE] %s %dx%d art %d px tall, kind %d, mode %d, fx %d, c4 %d, %d parts (bib %d, under door %d, door %d, anims %d, upgrades %d), %d voxels, %d debris, %s\n",
		type.IniName.c_str(), c.W, c.H, c.Bottom - c.Top, static_cast<int>(c.Kind), static_cast<int>(c.Mode), static_cast<int>(c.Effect),
		c.IsC4Kill ? 1 : 0, c.PartCount, bib ? 1 : 0, under ? 1 : 0, door ? 1 : 0, anims, building.UpgradeLevel, c.VoxelCount, static_cast<int>(c.Debris.size()), c.Model != nullptr ? "as its model" : "as its picture");
	if (static_cast<int>(_Collapses.size()) >= CL::MAX_COLLAPSES) {
		_Collapses.erase(_Collapses.begin());
	}
	Ambience::On_Building_Collapse(c.Centre, static_cast<int>(c.Mode), static_cast<int>(c.Effect), static_cast<int>(c.DamageMaterial), static_cast<int>(c.Kind), c.IsC4Kill);
	_Collapses.push_back(std::move(c));
}


namespace
{

namespace VDL = VehicleDeathMath::Look;
using VehicleDeathMath::UnitArchetype;
using VehicleDeathMath::WarheadEffect;
using VehicleDeathMath::DeathEnvironment;
using VehicleDeathMath::HmecLayerRole;

constexpr int MAX_SCRAP = 4;
constexpr int MAX_HMEC_LAYERS = 16;

struct ScrapPiece
{
	VoxelAnimTypeClass const * Type = nullptr;
	VoxelDataStruct const * Data = nullptr;
	int Layer = 0;
	Coord Start;
	float Vx = 0.0f, Vy = 0.0f, Vz = 0.0f;
	float Wx = 0.0f, Wy = 0.0f, Wz = 0.0f;
	bool SmokeTrail = false;
	float LaunchDelay = 0.0f;
};

struct HmecLayerSnap
{
	HmecLayerRole Role = HmecLayerRole::Torso;
	Matrix3D HvaMatrix = Matrix3D(true);
	Vector3 Pivot = Vector3(0.0f, 0.0f, 0.0f);
};

struct VehicleDeath
{
	int StartFrame = 0;
	Coord Pos;
	Coord Center;
	Cell At;
	int Scheme = -1;
	uint32_t Seed = 0;
	int Brightness = NORMAL_LIGHT;
	int ZAdjust = 0;
	bool IsVoxel = false;
	bool IsWater = false;
	bool EmBlast = false;
	float Scale = 1.0f;

	// Classification, velocity, warhead, and environment snapshots.
	UnitArchetype Archetype = UnitArchetype::HeavyArmor;
	WarheadEffect Warhead = WarheadEffect::Standard;
	DeathEnvironment Env = DeathEnvironment::SolidLand;
	VehicleDeathMath::TurretDetachmentSpec Detachment;
	bool ColdWater = false;
	bool BypassChassis = false;		// SAPC instant explosion or ThermalEnergy light-vehicle vaporization.
	bool IsAircraftCrashWreck = false;	// Post-impact skidding aircraft fuselage.
	bool MovingAtDeath = false;
	float SpeedNorm = 0.0f;
	float ForwardSpeedLep = 0.0f;
	float FwdX = 1.0f;
	float FwdY = 0.0f;

	// How a hovering craft comes down: from this height over the ground or the deck, as far along its skid as the ground goes on,
	// onto this slope.
	int HoverHeight = 0;
	float SkidShare = 1.0f;
	HoverTilt::Slope RestSlope;
	bool OnDeck = false;

	// Option 3A smoldering land husk occupancy-triggered fast-clear state (game-time only).
	mutable bool FastClearLatched = false;
	mutable float FastClearStartT = 0.0f;
	float TotalLife = VDL::HUSK_LINGER_S + VDL::HUSK_DISSOLVE_S + 1.5f;

	// Voxel hull + detached turret/barrel.
	VoxelDataStruct const * HullData = nullptr;
	int HullFrame = 0;
	Matrix3D HullMatrix = Matrix3D(true);
	bool HasTurret = false;
	VoxelDataStruct const * TurretData = nullptr;
	VoxelDataStruct const * BarrelData = nullptr;
	float TurretOffX = 0.0f;
	float TurretYawRad = 0.0f;
	float BarrelPitchRad = 0.0f;
	Vector3 BarrelOff = Vector3(0.0f, 0.0f, 0.0f);
	Coord TurretStart;
	float TurretVx = 0.0f, TurretVy = 0.0f, TurretVz = 0.0f;
	float TurretWx = 0.0f, TurretWy = 0.0f, TurretWz = 0.0f;

	Vehicle3D::WreckModel Model;	// The 3D model it was drawn as, which breaks in the voxel's place (vehicle3d.h).

	// Multi-layer HMEC VXL snapshot.
	int HmecLayerCount = 0;
	HmecLayerSnap HmecLayers[MAX_HMEC_LAYERS];

	// Tumbling 3D voxel debris scrap (PIECE.VXL / TIRE.VXL).
	int ScrapCount = 0;
	ScrapPiece Scrap[MAX_SCRAP];

	// Sprite walker / mech collapse snapshot (MMCH, SMECH, JUGG, REAPER, DEFENDER).
	Part WalkerBody;
	Part WalkerTurret;
	bool HasWalkerTurret = false;
	int WalkerTop = 0;
	int WalkerBottom = 0;
	Rect WalkerRect;
	int WalkerW = 0;
	int WalkerH = 0;
	float BlueTibLoad = 0.0f;	// 0..1 share of capacity filled with Blue Tiberium at destruction.
	float FallPitch = 0.0f;		// Of an aircraft: how it came down on land.
	float FallRoll = 0.0f;
};

struct AircraftCrash
{
	int Bank = 1;
	float Airspeed = 0.0f;
	int UnitId = 0;
	int StartFrame = 0;
	uint32_t Seed = 0;
	int Scheme = -1;
	int Brightness = NORMAL_LIGHT;
	bool IsRotorcraft = false;
	WarheadEffect Warhead = WarheadEffect::Standard;
	Coord LastCoord;
	float FwdX = 1.0f;
	float FwdY = 0.0f;
	float SpeedLep = 160.0f;
	float LastDrawnSeconds = -1.0f;
	double HitAt = -1.0;		// RenderInterp::Wall_Seconds when its fall was first drawn.
	float Yaw = 0.0f;			// How it was last drawn, on top of its heading.
	float Pitch = 0.0f;
	float Roll = 0.0f;
};

struct LiveSinkEntry
{
	int UnitId = 0;
	int StartFrame = 0;
	uint32_t Seed = 0;
	Coord Pos;
	Coord Center;
	Cell At;
	DeathEnvironment Env = DeathEnvironment::DeepWater;
	bool ColdWater = false;
	bool Ended = false;
	int EndedFrame = 0;
	float Scale = 1.0f;
	float SinkDuration = VDL::LIVE_SINK_ANIM_S;
};

std::vector<VehicleDeath> _VehicleDeaths;
std::vector<AircraftCrash> _AircraftCrashes;
std::vector<LiveSinkEntry> _LiveSinks;

float Vehicle_Seconds(VehicleDeath const & d)
{
	return (static_cast<float>(Frame - d.StartFrame) + RenderInterp::Alpha()) / static_cast<float>(TICKS_PER_SECOND);
}

float Crash_Seconds(int start_frame)
{
	return (static_cast<float>(Frame - start_frame) + RenderInterp::Alpha()) / static_cast<float>(TICKS_PER_SECOND);
}

bool Is_Any_Ice_Cell(CellClass const & cell)
{
	if (cell.Is_Tile_Ice() || cell.Land_Type() == LAND_ICE) {
		return true;
	}
	if (IsometricTileTypeClass::Ice3Set >= 0 &&
		cell.ITType >= IsometricTileTypeClass::Ice3Set &&
		cell.ITType < IsometricTileTypeClass::Ice3Set + ICE3_COUNT) {
		return true;
	}
	if (IsometricTileTypeClass::IceShoreSet >= 0 &&
		cell.ITType >= IsometricTileTypeClass::IceShoreSet &&
		cell.ITType < IsometricTileTypeClass::IceShoreSet + ICE_SHORE_COUNT) {
		return true;
	}
	return false;
}

DeathEnvironment Query_Death_Environment(Coord const & coord, bool on_bridge, int height_agl, bool & out_cold_water)
{
	Cell const cell = coord.As_Cell();
	bool const snow = (Scen != nullptr && Scen->Theater == THEATER_SNOW);
	out_cold_water = snow;
	if (!Map.In_Radar(cell)) {
		return DeathEnvironment::SolidLand;
	}
	CellClass const & c = Map[cell];
	bool adj_ice = false;
	if (snow) {
		for (int f = FACING_FIRST; f < FACING_COUNT; f++) {
			Cell const ac = c.Adjacent_Cell(static_cast<FacingType>(f)).CellID;
			if (Map.In_Radar(ac) && Is_Any_Ice_Cell(Map[ac])) {
				adj_ice = true;
				break;
			}
		}
	}
	VehicleDeathMath::EnvironmentQuery eq;
	eq.OnBridge = on_bridge;
	eq.HeightAGL = height_agl;
	eq.IsWaterLand = (c.Land_Type() == LAND_WATER);
	eq.IsBeachLand = (c.Land_Type() == LAND_BEACH);
	eq.IsIceTile = Is_Any_Ice_Cell(c);
	eq.IsShoreTile = c.Is_Tile_Shore();
	eq.IsSwampTile = c.Is_Tile_Swamp();
	eq.IsSnowTheater = snow;
	eq.HasAdjacentIce = adj_ice;
	return VehicleDeathMath::Classify_Environment(eq);
}

VoxelDataStruct const * Ifv_Turret_Voxel(int turret_index)
{
	static VoxelDataStruct s_turrets[8] = {};
	static bool s_checked[8] = {};
	if (turret_index <= 0 || turret_index >= 8) {
		return nullptr;
	}
	if (!s_checked[turret_index]) {
		s_checked[turret_index] = true;
		char vname[32];
		std::snprintf(vname, sizeof(vname), "FVTUR%d.VXL", turret_index);
		CCFileClass file(vname);
		if (file.Is_Available()) {
			s_turrets[turret_index].VoxLib = new VoxelLibrary(file);
			if (s_turrets[turret_index].VoxLib != nullptr && !s_turrets[turret_index].VoxLib->Load_Failed()) {
				std::snprintf(vname, sizeof(vname), "FVTUR%d.HVA", turret_index);
				CCFileClass hfile(vname);
				if (hfile.Is_Available()) {
					s_turrets[turret_index].MotLib = new MotionLibrary(hfile);
					s_turrets[turret_index].MotLib->Scale(s_turrets[turret_index].VoxLib->Get_Layer_Info(0, 0).Scale);
				}
			} else {
				delete s_turrets[turret_index].VoxLib;
				s_turrets[turret_index].VoxLib = nullptr;
			}
		}
	}
	return (s_turrets[turret_index].VoxLib != nullptr) ? &s_turrets[turret_index] : nullptr;
}

VoxelAnimTypeClass const * Find_Scrap_Type(char const * name)
{
	for (int i = 0; i < VoxelAnimTypes.Count(); i++) {
		VoxelAnimTypeClass const * vt = VoxelAnimTypes[i];
		if (vt != nullptr && _stricmp(vt->IniName, name) == 0 && vt->Voxel.VoxLib != nullptr && !vt->Voxel.VoxLib->Load_Failed()) {
			return vt;
		}
	}
	return nullptr;
}

ConvertClass * Vehicle_Converter(VehicleDeath const & d)
{
	if (d.Scheme >= 0 && d.Scheme < ColorSchemes.Count() && ColorSchemes[d.Scheme] != nullptr && ColorSchemes[d.Scheme]->Converter != nullptr) {
		return ColorSchemes[d.Scheme]->Converter;
	}
	return (VoxelDrawer != nullptr) ? VoxelDrawer : NormalDrawer;
}

unsigned int Dissolve_Translucent_Flag(float dissolve_u)
{
	if (dissolve_u >= 0.72f) {
		return SHAPE_TRANSLUCENT75;
	}
	if (dissolve_u >= 0.42f) {
		return SHAPE_TRANSLUCENT50;
	}
	if (dissolve_u >= 0.14f) {
		return SHAPE_TRANSLUCENT25;
	}
	return 0;
}

int Dissolve_Brightness(int base_brightness, float dissolve_u)
{
	float const dim = 1.0f - 0.78f * std::clamp(dissolve_u, 0.0f, 1.0f);
	return std::max(95, static_cast<int>(std::lround(static_cast<float>(base_brightness) * dim)));
}

unsigned int Dissolve_Fade_Flags(float dissolve_u, bool & out_tagged_fx)
{
	out_tagged_fx = false;
	float const u = std::clamp(dissolve_u, 0.0f, 1.0f);
	if (u < 0.14f) {
		return 0;
	}
	if (SpriteFx_Active()) {
		float const fade_alpha = std::clamp((1.0f - u) / 0.86f, 0.0f, 1.0f);
		out_tagged_fx = SpriteFx_Tag_Frame_Blend(fade_alpha);
		return SHAPE_TRANSLUCENT25;
	}
	return Dissolve_Translucent_Flag(u);
}

void Draw_Voxel_At(VoxelDataStruct const * data, int single_layer, int frame, Matrix3D const & world_mtx,
	Coord const & pos, Rect const & clip_window, ConvertClass & convert, int brightness, bool wreck, Coord const & anchor, uint32_t seed,
	float damage_amount, unsigned int extra_flags, Matrix3D const * override_local_mtx = nullptr, float dissolve_u = -1.0f)
{
	if (data == nullptr || data->VoxLib == nullptr || data->VoxLib->Load_Failed() || !clip_window.Is_Valid()) {
		return;
	}
	VoxelLibrary * voxlib = data->VoxLib;
	MotionLibrary * motlib = data->MotLib;
	unsigned const layer_count = voxlib->Get_Layer_Count();
	if (layer_count == 0) {
		return;
	}
	Matrix3D const view_mtx = Get_Isometric_View_Matrix() * world_mtx;
	unsigned const start_layer = (single_layer >= 0 && static_cast<unsigned>(single_layer) < layer_count) ? static_cast<unsigned>(single_layer) : 0u;
	unsigned const end_layer = (single_layer >= 0 && static_cast<unsigned>(single_layer) < layer_count) ? (start_layer + 1u) : layer_count;
	int const mot_frame = (motlib != nullptr && motlib->Get_Frame_Count() > 0) ? (frame % motlib->Get_Frame_Count()) : 0;

	VoxelDrawSystem::Precalculate_Light(voxlib, start_layer, 0, view_mtx, VoxelLightSource);
	VoxelDrawSystem::Reset();
	for (unsigned layer = start_layer; layer < end_layer; layer++) {
		Matrix3D const layer_mtx = (override_local_mtx != nullptr)
			? (view_mtx * (*override_local_mtx))
			: ((motlib != nullptr) ? (view_mtx * motlib->Get_Layer_Matrix(layer, mot_frame)) : view_mtx);
		VoxelDrawSystem::Prep_For_Object(voxlib, layer, 0, VoxelCameraMatrix * layer_mtx);
	}
	SurfaceRegion const region = VoxelDrawSystem::Render();
	if (region.Bounds.Width <= 0 || region.Bounds.Height <= 0 || VoxelDrawSystem::Get_Surface() == nullptr) {
		return;
	}
	Point2D pt(0, 0);
	TacticalMap->Coord_To_Pixel(pos, pt);
	Point2D const at = region.Point + pt;
	int const zdepth = -Tactical::Z_Lepton_To_Pixel(pos.Z) - 2;

	bool tagged_fx = false;
	unsigned int const lucent_flags = (dissolve_u >= 0.0f) ? Dissolve_Fade_Flags(dissolve_u, tagged_fx) : extra_flags;
	float params[8] = {};
	bool const apply_dmg = wreck && lucent_flags == 0 && damage_amount > 0.01f;
	if (apply_dmg) {
		float ax = 0.0f, ay = 0.0f;
		Project(anchor, ax, ay);
		params[0] = damage_amount;
		params[1] = std::min(0.999f, CollapseMath::Hash01(seed, 77u));
		params[2] = ax;
		params[3] = ay;
	}
	GpuSprite_Set_Damage(apply_dmg ? params : nullptr);
	ShapeFlags_Type const flags = ShapeFlags_Type(SHAPE_ALPHA | SHAPE_ZGRAD | lucent_flags);
	Blit_Block(*LogicalSurface, convert, *VoxelDrawSystem::Get_Surface(), region.Bounds, at, clip_window, nullptr,
		convert.Blitter_From_Flags(flags), zdepth, ZGRAD_90DEG, brightness);
	SpriteFx_Clear(tagged_fx);
	GpuSprite_Set_Damage(nullptr);
}

void Draw_Voxel_At(VoxelDataStruct const * data, int single_layer, int frame, Matrix3D const & world_mtx,
	Coord const & pos, Rect const & clip_window, ConvertClass & convert, int brightness, bool wreck, Coord const & anchor, uint32_t seed)
{
	Draw_Voxel_At(data, single_layer, frame, world_mtx, pos, clip_window, convert, brightness, wreck, anchor, seed, 1.2f, 0u, nullptr);
}

void Glow_Burst(Coord const & at, float rad_px, float r, float g, float b, float a, float now, float zbias)
{
	if (!Visible(at) || a <= 0.01f) {
		return;
	}
	float x = 0.0f, y = 0.0f;
	Project(at, x, y);
	GpuCfxShape s;
	s.List = GPU_CFX_LIGHT;
	s.Blend = GPU_CFX_SCREEN;
	s.Kind = GPU_CFX_GLOW;
	s.Time = now;
	s.R = r;
	s.G = g;
	s.B = b;
	s.A = std::clamp(a, 0.0f, 1.0f);
	s.P[1] = 1.4f;
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad_px, rad_px * 0.85f, Depth(at, zbias));
}

void Emit_Colored_Sparks(Coord const & at, uint32_t seed, float t, float duration, int count, float speed,
	float r, float g, float b, float now)
{
	if (t < 0.0f || t >= duration || !Visible(at)) {
		return;
	}
	float const u = t / duration;
	float const left = 1.0f - u;
	for (int i = 0; i < count; i++) {
		float const ang = CollapseMath::Hash01(seed, 10u + i) * 6.2831853f;
		float const spd = speed * (0.45f + 0.75f * CollapseMath::Hash01(seed, 30u + i));
		float const vz = speed * (0.45f + 0.65f * CollapseMath::Hash01(seed, 50u + i));
		float const d_head = spd * t;
		float const d_tail = spd * std::max(0.0f, t - 0.055f);
		Coord head = at;
		head.X += static_cast<int>(std::cos(ang) * d_head);
		head.Y += static_cast<int>(std::sin(ang) * d_head);
		head.Z = std::max(at.Z, at.Z + static_cast<int>(vz * t - 260.0f * t * t));
		Coord tail = at;
		tail.X += static_cast<int>(std::cos(ang) * d_tail);
		tail.Y += static_cast<int>(std::sin(ang) * d_tail);
		tail.Z = std::max(at.Z, at.Z + static_cast<int>(vz * std::max(0.0f, t - 0.055f) - 260.0f * std::max(0.0f, t - 0.055f) * std::max(0.0f, t - 0.055f)));
		float hx = 0.0f, hy = 0.0f, tx = 0.0f, ty = 0.0f;
		Project(head, hx, hy);
		Project(tail, tx, ty);
		if (std::abs(hx - tx) + std::abs(hy - ty) < 0.8f) {
			tx = hx;
			ty = hy + 1.5f;
		}
		GpuCfxShape tr;
		tr.List = GPU_CFX_LIGHT;
		tr.Blend = GPU_CFX_SCREEN;
		tr.Kind = GPU_CFX_TRACER;
		tr.Time = now;
		tr.R = r;
		tr.G = g;
		tr.B = b;
		tr.A = 0.92f * left;
		tr.P[1] = 0.65f;
		GpuCfx_Line(tr, tx, ty, hx, hy, 2.2f, 0.8f, Depth(head, 16.0f), Depth(head, 16.0f));
	}
}

void Emit_Impact_Sparks(Coord const & at, uint32_t seed, float t, float duration, int count, float speed, bool cyan, float now)
{
	float const left = (duration > 0.0f) ? (1.0f - std::clamp(t / duration, 0.0f, 1.0f)) : 0.0f;
	float const r = cyan ? 0.55f : 1.0f;
	float const g = cyan ? 0.88f : (0.58f + 0.34f * left);
	float const b = cyan ? 1.0f : (0.14f + 0.25f * left);
	Emit_Colored_Sparks(at, seed, t, duration, count, speed, r, g, b, now);
}

void Emit_Upright_Flame(Coord const & at, float half_px, float height_px, float size_scale, float alpha, uint32_t seed, float now, float zbias)
{
	if (!Visible(at) || alpha <= 0.02f) {
		return;
	}
	float fx = 0.0f, fy = 0.0f;
	Project(at, fx, fy);
	GpuCfxShape s;
	s.List = GPU_CFX_WORLD;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_FLAME;
	s.Seed = CollapseMath::Hash01(seed, 3u);
	s.Time = now;
	s.A = std::clamp(alpha, 0.0f, 1.0f);
	s.P[0] = half_px;
	s.P[1] = height_px;
	s.P[2] = 0.0f;
	s.P[3] = size_scale;
	s.P[4] = 1.0f;
	GpuCfx_Upright(s, fx + 0.5f, fy + 0.5f, half_px, height_px, Depth(at, zbias));
}

void Emit_Soil_Clod_Burst(Coord const & at, uint32_t seed, float t, float duration, int count,
	float r, float g, float b, float speed_scale, float now)
{
	if (t < 0.0f || t >= duration || !Visible(at)) {
		return;
	}
	for (int i = 0; i < count; i++) {
		float const ang = (6.2831853f * static_cast<float>(i) / static_cast<float>(count)) + CollapseMath::Hash01(seed, 200u + i) * 0.65f;
		float const hspd = (75.0f + 95.0f * CollapseMath::Hash01(seed, 220u + i)) * speed_scale;
		float const vz = (145.0f + 130.0f * CollapseMath::Hash01(seed, 240u + i)) * speed_scale;
		float cz = 0.0f, th = 0.0f;
		bool bounced = false;
		VehicleDeathMath::Ballistic_Arc(static_cast<float>(at.Z), vz, 460.0f, t, static_cast<float>(at.Z), 0.22f, cz, th, bounced);
		float const fly_t = bounced ? std::min(t, th + (t - th) * 0.25f) : t;
		Coord cpos(
			at.X + static_cast<int>(std::cos(ang) * hspd * fly_t),
			at.Y + static_cast<int>(std::sin(ang) * hspd * fly_t),
			static_cast<int>(cz));
		float sx = 0.0f, sy = 0.0f;
		Project(cpos, sx, sy);
		float const left = std::clamp(1.0f - t / duration, 0.0f, 1.0f);
		float const rad = (3.4f + 3.2f * CollapseMath::Hash01(seed, 260u + i)) * (0.65f + 0.35f * left);
		GpuCfxShape cs;
		cs.List = GPU_CFX_WORLD;
		cs.Blend = GPU_CFX_ALPHA;
		cs.Kind = GPU_CFX_SOIL;
		cs.Seed = CollapseMath::Hash01(seed, 280u + i);
		cs.Age = std::clamp(t / duration, 0.0f, 1.0f);
		cs.Time = now;
		cs.R = r;
		cs.G = g;
		cs.B = b;
		cs.A = 0.88f * std::min(1.0f, t / 0.04f) * left;
		cs.P[2] = 0.0f;
		Cfx_Fragment(cs, sx + 0.5f, sy + 0.5f, Depth(cpos, 10.0f), rad * 0.82f, rad * 0.58f, ang + fly_t * 6.0f, ang + fly_t * 10.0f, true);
	}
}

void Emit_Surface_Ring(Coord const & at, float rad_px, float r, float g, float b, float a, float thick, float now, float zbias)
{
	if (!Visible(at) || a <= 0.01f) {
		return;
	}
	float rx = 0.0f, ry = 0.0f;
	Project(at, rx, ry);
	GpuCfxShape ring;
	ring.List = GPU_CFX_GROUND;
	ring.Blend = GPU_CFX_ALPHA;
	ring.Kind = GPU_CFX_RING;
	ring.Time = now;
	ring.R = r;
	ring.G = g;
	ring.B = b;
	ring.A = std::clamp(a, 0.0f, 1.0f);
	ring.P[2] = 0.80f;
	ring.P[3] = thick;
	GpuCfx_Box(ring, rx + 0.5f, ry + 0.5f, rad_px, rad_px * 0.54f, Depth(at, std::max(4.0f, zbias)));
}

void Emit_Ice_Floes_And_Chips(Coord const & at, uint32_t seed, float t, VehicleDeathMath::ReactiveSinkPose const & sp, float scale, float now)
{
	if (!Visible(at) || t < 0.0f || t > 5.2f) {
		return;
	}
	float const fade = std::clamp((4.8f - t) / 1.1f, 0.0f, 1.0f);
	if (fade <= 0.01f) {
		return;
	}
	// Cracked ice fracture edge underneath sinking vehicle.
	if (t < 3.6f) {
		float const fx_fade = std::clamp((3.6f - t) / 0.9f, 0.0f, 1.0f);
		float bx = 0.0f, by = 0.0f;
		Project(at, bx, by);
		GpuCfxShape crack;
		crack.List = GPU_CFX_GROUND;
		crack.Blend = GPU_CFX_ALPHA;
		crack.Kind = GPU_CFX_SOIL;
		crack.Seed = CollapseMath::Hash01(seed, 411u);
		crack.Age = std::clamp(t / 0.55f, 0.0f, 1.0f);
		crack.Time = now;
		crack.R = 0.22f;
		crack.G = 0.36f;
		crack.B = 0.48f;
		crack.A = 0.62f * fx_fade;
		crack.P[2] = 2.0f;
		float const crad = 24.0f * scale;
		GpuCfx_Box(crack, bx + 0.5f, by + 0.5f, crad, crad * 0.52f, Depth(at, 4.0f));
	}
	Cell const cell = at.As_Cell();
	if (Map.In_Radar(cell) && GpuTerrain_Cell_Is_Water(Map[cell])) {
		Coord const centre = Map[cell].Cell_Coord();
		float px, py;
		Project(centre, px, py);
		Cfx_Floe(px + 0.5f, py + 0.5f, Depth(centre, 4.0f), t, sp.IceFloeSpread,
			std::min(1.0f, t / 0.08f) * fade, CollapseMath::Hash01(seed, 420u), CollapseMath::Hash01(seed, 440u));
	}
}

void Draw_Reactive_Water_FX(Coord const & pos, DeathEnvironment env, bool cold_water,
	float t, float sink_duration, uint32_t seed, float scale, float now)
{
	if (env == DeathEnvironment::SolidLand || !Visible(pos)) {
		return;
	}
	VehicleDeathMath::ReactiveSinkPose const sp =
		VehicleDeathMath::Evaluate_Reactive_Sinking(env, t, sink_duration, seed, cold_water);

	Coord water_pos = pos;
	water_pos.Z = Map.Get_Height_GL(pos);
	float sx = 0.0f, sy = 0.0f;
	Project(water_pos, sx, sy);

	if (env == DeathEnvironment::DeepWater || env == DeathEnvironment::ShallowShore || env == DeathEnvironment::BrokenIce) {
		float const wx = static_cast<float>(pos.X) / CELL_LEPTON_W;
		float const wy = static_cast<float>(pos.Y) / CELL_LEPTON_H;
		float const deep = (env == DeathEnvironment::ShallowShore) ? 0.5f : 1.0f;
		if (sp.PlumeSprayIntensity > 0.02f) {
			WaterDisp::Impact(WaterDisp::Key(WaterDisp::WRECK, seed), wx, wy, 0.42f * scale, 5.0f * deep * scale, 0.5f * deep);
		}
		// The wreck goes on rocking the water as it goes down.
		WaterDisp::Press(0x80000000u | (seed & 0x7FFFFFFFu), wx, wy, 0.40f * scale, 0.45f * deep * sp.FoamCollarIntensity);
	}

	// 1. Broken ice radial floes + icy spray chips.
	if (env == DeathEnvironment::BrokenIce) {
		Emit_Ice_Floes_And_Chips(water_pos, seed, t, sp, scale, now);
		if (t < 0.75f) {
			Emit_Soil_Clod_Burst(water_pos, seed + 51u, t, 0.75f, 4, 0.80f, 0.93f, 1.00f, 0.85f * scale, now);
		}
	}

	// 2. Plume geyser & radial spray droplets (deep water & icy plunge; muted for shore/swamp).
	if (sp.PlumeSprayIntensity > 0.02f) {
		int const col_count = (env == DeathEnvironment::DeepWater || env == DeathEnvironment::BrokenIce) ? 6 : 3;
		float const max_h = (env == DeathEnvironment::DeepWater) ? (46.0f * scale) : (env == DeathEnvironment::BrokenIce ? 34.0f * scale : 18.0f * scale);
		for (int i = 0; i < col_count; i++) {
			float const spread = (CollapseMath::Hash01(seed, 501u + i) - 0.5f) * 14.0f * scale;
			float const climb = max_h * (1.0f - sp.PlumeSprayIntensity) * (0.6f + 0.6f * CollapseMath::Hash01(seed, 511u + i));
			float const rad = (6.0f + 9.0f * (1.0f - sp.PlumeSprayIntensity)) * scale;
			GpuCfxShape gs;
			gs.List = GPU_CFX_WORLD;
			gs.Blend = GPU_CFX_ALPHA;
			gs.Kind = GPU_CFX_SPRAY;
			gs.Seed = CollapseMath::Hash01(seed, 521u + i);
			gs.Age = 1.0f - sp.PlumeSprayIntensity;
			gs.Time = now;
			if (env == DeathEnvironment::MutatedSwamp) {
				gs.R = 0.28f; gs.G = 0.58f; gs.B = 0.20f;
			} else {
				gs.R = 0.84f; gs.G = 0.93f; gs.B = 1.00f;
			}
			gs.A = 0.78f * sp.PlumeSprayIntensity;
			gs.P[2] = 0.68f;
			GpuCfx_Box(gs, sx + spread + 0.5f, sy - climb + 0.5f, rad, rad * 1.15f, Depth(water_pos, 10.0f + climb));
		}
	}

	// 3. Churning waterline foam collar & concentric surface wave rings.
	if (sp.FoamCollarIntensity > 0.02f) {
		float const col_r = (16.0f + 6.0f * std::sin(5.5f * t)) * scale;
		float const fr = (env == DeathEnvironment::MutatedSwamp) ? 0.36f : 0.88f;
		float const fg = (env == DeathEnvironment::MutatedSwamp) ? 0.72f : 0.95f;
		float const fb = (env == DeathEnvironment::MutatedSwamp) ? 0.28f : 1.00f;
		Emit_Surface_Ring(water_pos, col_r, fr, fg, fb, 0.68f * sp.FoamCollarIntensity, 0.22f, now, 3.0f);
		for (int w = 0; w < 2; w++) {
			float const period = 0.95f;
			float const wt = std::fmod(std::max(0.0f, t - 0.35f * static_cast<float>(w)), period) / period;
			float const wr = (14.0f + 34.0f * std::sqrt(wt)) * scale;
			Emit_Surface_Ring(water_pos, wr, fr, fg, fb, 0.52f * sp.ShockRingIntensity * (1.0f - wt), 0.12f, now, 2.0f);
		}
	}

	// 4. Warm engine steam hiss billowing gently above broken ice & freezing snow water.
	if (sp.SteamIntensity > 0.02f) {
		float east = 1.0f, north = 0.0f;
		IonStormClass::Render_Wind(east, north);
		for (int s = 0; s < 4; s++) {
			float const cycle_s = 1.05f;
			float const st = std::fmod(t + cycle_s * static_cast<float>(s) / 4.0f, cycle_s) / cycle_s;
			uint32_t const sseed = seed ^ (700u + static_cast<uint32_t>(s) * 31u);
			float const ox = (CollapseMath::Hash01(sseed, 1u) - 0.5f) * 14.0f * scale + east * 10.0f * st;
			float const oy = -26.0f * st * scale + (CollapseMath::Hash01(sseed, 2u) - 0.5f) * 5.0f;
			float const sr = (6.0f + 12.0f * st) * scale;
			Puff(sx + ox, sy + oy, sr, 0.42f * sp.SteamIntensity * std::sin(3.14159265f * st),
				0.84f, 0.91f, 0.98f, sseed, st, now, Depth(water_pos, 14.0f + st * 20.0f));
		}
	}

	// 5. Expanding dark iridescent oil / fuel slick on deep water.
	if (sp.OilSlickAlpha > 0.02f && sp.OilSlickRadiusFactor > 0.1f) {
		GpuCfxShape oil;
		oil.List = GPU_CFX_GROUND;
		oil.Blend = GPU_CFX_ALPHA;
		oil.Kind = GPU_CFX_STAIN;
		oil.Seed = CollapseMath::Hash01(seed, 601u);
		oil.Time = now;
		oil.R = 0.05f;
		oil.G = 0.08f;
		oil.B = 0.13f;
		oil.A = 0.62f * sp.OilSlickAlpha;
		oil.P[2] = 0.84f;
		float const orad = 14.0f * sp.OilSlickRadiusFactor * scale;
		GpuCfx_Box(oil, sx + 0.5f, sy + 0.5f, orad, orad * 0.52f, Depth(water_pos, 0.8f));

		GpuCfxShape sheen = oil;
		sheen.Seed = CollapseMath::Hash01(seed, 607u);
		sheen.R = 0.16f + 0.10f * std::sin(2.4f * t);
		sheen.G = 0.24f;
		sheen.B = 0.34f + 0.12f * std::cos(1.9f * t);
		sheen.A = 0.22f * sp.OilSlickAlpha;
		GpuCfx_Box(sheen, sx + 0.5f, sy + 0.5f, orad * 0.72f, orad * 0.36f, Depth(water_pos, 1.0f));
	}

	// 6. Mutated swamp viscous toxic green mire puddle & bursting gas bubbles.
	if (sp.MireGooIntensity > 0.02f) {
		GpuCfxShape goo;
		goo.List = GPU_CFX_GROUND;
		goo.Blend = GPU_CFX_ALPHA;
		goo.Kind = GPU_CFX_GOO;
		goo.Age = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? 1.0f : 0.0f;
		goo.Seed = CollapseMath::Hash01(seed, 640u);
		goo.Time = now;
		goo.R = 0.18f;
		goo.G = 0.78f;
		goo.B = 0.24f;
		goo.A = 0.68f * sp.MireGooIntensity;
		float const grad = (18.0f + 10.0f * (1.0f - sp.MireGooIntensity)) * scale;
		goo.P[0] = grad;
		goo.P[1] = 0.90f;
		goo.P[2] = -0.45f;
		goo.P[3] = -0.45f;
		goo.P[4] = 0.75f;
		GpuCfx_Box(goo, sx + 0.5f, sy + 0.5f, grad, grad * 0.54f, Depth(water_pos, 1.5f));
	}

	// 7. Rising underwater air-bubble columns & popping surface rings (deep water, ice, and swamp gas).
	if (sp.BubbleColumnIntensity > 0.02f) {
		bool const gas = (env == DeathEnvironment::MutatedSwamp);
		float const br = gas ? 0.38f : 0.85f;
		float const bg = gas ? 0.96f : 0.95f;
		float const bb = gas ? 0.34f : 1.00f;
		for (int b = 0; b < 6; b++) {
			float const cyc = 0.75f;
			float const bt = std::fmod(t + cyc * static_cast<float>(b) / 6.0f, cyc) / cyc;
			uint32_t const bseed = seed ^ (820u + static_cast<uint32_t>(b) * 37u);
			float const bx = sx + (CollapseMath::Hash01(bseed, 1u) - 0.5f) * 20.0f * scale;
			float const by = sy + (CollapseMath::Hash01(bseed, 2u) - 0.5f) * 8.0f * scale - 10.0f * bt;
			float const b_rad = (2.2f + 1.8f * CollapseMath::Hash01(bseed, 3u)) * (gas ? 1.35f : 1.0f);
			Puff(bx, by, b_rad, 0.70f * sp.BubbleColumnIntensity * (1.0f - bt), br, bg, bb, bseed, bt, now, Depth(water_pos, 8.0f));
			if (bt > 0.65f) {
				float const ru = (bt - 0.65f) / 0.35f;
				Coord pop_c = water_pos;
				pop_c.X += static_cast<int>((CollapseMath::Hash01(bseed, 1u) - 0.5f) * 180.0f * scale);
				pop_c.Y += static_cast<int>((CollapseMath::Hash01(bseed, 2u) - 0.5f) * 90.0f * scale);
				Emit_Surface_Ring(pop_c, (4.0f + 7.5f * ru) * scale, br, bg, bb, 0.55f * sp.BubbleColumnIntensity * (1.0f - ru), 0.16f, now, 3.0f);
			}
		}
	}
}

void Draw_Warhead_Elemental_FX(VehicleDeath const & d, float t, float now)
{
	if (!Visible(d.Center) || d.IsWater) {
		return;
	}
	switch (d.Warhead) {
		case WarheadEffect::ThermalEnergy: {
			// White-hot slag cut + arcs, plus extra blinding sparks when vaporizing light units.
			if (t < 0.75f) {
				float const f = 1.0f - t / 0.75f;
				Glow_Burst(d.Center, (d.BypassChassis ? 34.0f : 26.0f) * d.Scale, 0.92f, 0.96f, 1.00f, 0.88f * f, now, 14.0f);
				Emit_Colored_Sparks(d.Center, d.Seed + 911u, t, 0.75f, d.BypassChassis ? 14 : 9, 210.0f * d.Scale, 0.96f, 0.98f, 1.00f, now);
			}
			if (t < 0.90f) {
				float const arc_f = 1.0f - t / 0.90f;
				float tx = 0.0f, ty = 0.0f;
				Project(d.Center, tx, ty);
				unsigned const step = static_cast<unsigned>(t * 20.0f);
				for (int a = 0; a < 3; a++) {
					if (CollapseMath::Hash01(d.Seed ^ step, 920u + a) < 0.35f) {
						continue;
					}
					float const a0 = CollapseMath::Hash01(d.Seed ^ step, 930u + a) * 6.283f;
					float const len = (10.0f + 12.0f * CollapseMath::Hash01(d.Seed ^ step, 940u + a)) * d.Scale;
					GpuCfxShape arc;
					arc.List = GPU_CFX_LIGHT;
					arc.Blend = GPU_CFX_SCREEN;
					arc.Kind = GPU_CFX_BEAM;
					arc.Seed = CollapseMath::Hash01(d.Seed ^ step, 950u + a);
					arc.Time = now;
					arc.R = 0.85f; arc.G = 0.95f; arc.B = 1.00f;
					arc.A = 0.85f * arc_f;
					arc.P[1] = 0.65f; arc.P[2] = 2.6f; arc.P[3] = 0.45f;
					float const z = Depth(d.Center, 16.0f);
					GpuCfx_Line(arc, tx, ty, tx + std::cos(a0) * len, ty + std::sin(a0) * len * 0.65f, 7.0f, 1.4f, z, z);
				}
			}
			break;
		}
		case WarheadEffect::FireNapalm: {
			// Fuel-tank rupture engulfed in tall billowing GPU_CFX_FLAME plumes.
			if (t < 2.60f) {
				float const fade = std::clamp(1.0f - t / 2.60f, 0.0f, 1.0f);
				for (int f = 0; f < 3; f++) {
					Coord fc = d.Pos + Coord(
						static_cast<int>(VehicleDeathMath::HashSigned(d.Seed, 960u + f) * 75.0f * d.Scale),
						static_cast<int>(VehicleDeathMath::HashSigned(d.Seed, 970u + f) * 75.0f * d.Scale), 0);
					Emit_Upright_Flame(fc, (8.0f + 3.0f * f) * d.Scale, (16.0f + 5.0f * f) * d.Scale * (0.45f + 0.55f * fade),
						1.0f, 0.88f * fade, d.Seed + static_cast<uint32_t>(f) * 29u, now, 12.0f + static_cast<float>(f));
				}
				Glow_Burst(d.Center, 26.0f * d.Scale, 1.00f, 0.56f, 0.16f, 0.65f * fade, now, 12.0f);
			}
			break;
		}
		case WarheadEffect::ChemTib: {
			// Corrosive green dissolve & glowing bubbling GPU_CFX_GOO puddle.
			if (t < 4.50f) {
				float const in_u = std::clamp(t / 0.25f, 0.0f, 1.0f);
				float const out_u = std::clamp((4.50f - t) / 1.10f, 0.0f, 1.0f);
				float gx = 0.0f, gy = 0.0f;
				Coord gc = d.Pos;
				gc.Z = Map.Get_Height_GL(gc);
				Project(gc, gx, gy);
				GpuCfxShape goo;
				goo.List = GPU_CFX_GROUND;
				goo.Blend = GPU_CFX_ALPHA;
				goo.Kind = GPU_CFX_GOO;
				goo.Age = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? 1.0f : 0.0f;
				goo.Seed = CollapseMath::Hash01(d.Seed, 981u);
				goo.Time = now;
				goo.R = 0.20f; goo.G = 0.94f; goo.B = 0.24f;
				goo.A = 0.76f * in_u * out_u;
				float const rad = (17.0f + 7.0f * std::sin(std::min(1.0f, t / 0.8f))) * d.Scale;
				goo.P[0] = rad; goo.P[1] = 0.92f;
				goo.P[2] = -0.45f; goo.P[3] = -0.45f; goo.P[4] = 0.75f;
				GpuCfx_Box(goo, gx + 0.5f, gy + 0.5f, rad, rad * 0.52f, Depth(gc, 2.5f));
				if (t < 1.35f) {
					Emit_Colored_Sparks(d.Center, d.Seed + 987u, t, 1.35f, 7, 135.0f * d.Scale, 0.28f, 0.96f, 0.30f, now);
				}
			}
			break;
		}
		case WarheadEffect::Sonic: {
			// High-freq sonic resonance shudder + outward shatter wave rings.
			if (t < 0.95f) {
				for (int r = 0; r < 2; r++) {
					float const rt = t - 0.16f * static_cast<float>(r);
					if (rt < 0.0f || rt > 0.75f) {
						continue;
					}
					float const u = rt / 0.75f;
					float sx = 0.0f, sy = 0.0f;
					Project(d.Center, sx, sy);
					GpuCfxShape son;
					son.List = GPU_CFX_WORLD;
					son.Blend = GPU_CFX_SCREEN;
					son.Kind = GPU_CFX_SONIC;
					son.Seed = CollapseMath::Hash01(d.Seed, 991u + r);
					son.Time = now;
					son.Age = u;
					son.R = 0.42f; son.G = 0.86f; son.B = 1.00f;
					son.A = 0.72f * (1.0f - u);
					float const rad = (12.0f + 36.0f * std::sqrt(u)) * d.Scale;
					son.P[1] = rad; son.P[2] = 6.0f; son.P[3] = 14.0f;
					GpuCfx_Box(son, sx + 0.5f, sy + 0.5f, rad, rad * 0.65f, Depth(d.Center, 14.0f));
				}
			}
			break;
		}
		case WarheadEffect::EMP: {
			// Snapping cyan electrical EMP overload arcs.
			if (t < 1.25f) {
				float const fade = 1.0f - t / 1.25f;
				float tx = 0.0f, ty = 0.0f;
				Project(d.Center, tx, ty);
				unsigned const step = static_cast<unsigned>(t * 16.0f);
				for (int a = 0; a < 4; a++) {
					if (CollapseMath::Hash01(d.Seed ^ step, 995u + a) < 0.30f) {
						continue;
					}
					float const a0 = CollapseMath::Hash01(d.Seed ^ step, 1005u + a) * 6.283f;
					float const len = (11.0f + 13.0f * CollapseMath::Hash01(d.Seed ^ step, 1015u + a)) * d.Scale;
					GpuCfxShape arc;
					arc.List = GPU_CFX_LIGHT;
					arc.Blend = GPU_CFX_SCREEN;
					arc.Kind = GPU_CFX_BEAM;
					arc.Seed = CollapseMath::Hash01(d.Seed ^ step, 1025u + a);
					arc.Time = now;
					arc.R = 0.38f; arc.G = 0.86f; arc.B = 1.00f;
					arc.A = 0.88f * fade;
					arc.P[1] = 0.65f; arc.P[2] = 2.6f; arc.P[3] = 0.45f;
					float const z = Depth(d.Center, 18.0f);
					GpuCfx_Line(arc, tx, ty, tx + std::cos(a0) * len, ty + std::sin(a0) * len * 0.65f, 8.0f, 1.5f, z, z);
				}
				Glow_Burst(d.Center, 22.0f * d.Scale, 0.40f, 0.88f, 1.00f, 0.68f * fade, now, 15.0f);
			}
			break;
		}
		case WarheadEffect::Standard:
		default:
			break;
	}

	if (d.BlueTibLoad > 0.01f) {
		float const load_k = 0.65f + 0.70f * d.BlueTibLoad;
		if (t < 1.15f) {
			// Asymmetric directional hopper-breach blowout jets rather than concentric geometric rings.
			float sx = 0.0f, sy = 0.0f;
			Project(d.Center, sx, sy);
			float const z_jet = Depth(d.Center, 14.0f);
			int const jets = 2 + (d.BlueTibLoad > 0.55f ? 1 : 0);
			float const base_ang = CollapseMath::Hash01(d.Seed, 1105u) * 6.2831853f;
			for (int j = 0; j < jets; j++) {
				float const hj0 = CollapseMath::Hash01(d.Seed, 1110u + j * 3u);
				float const hj1 = CollapseMath::Hash01(d.Seed, 1111u + j * 3u);
				float const jet_ang = base_ang + static_cast<float>(j) * 1.95f + (hj0 - 0.5f) * 1.15f;
				for (int p = 0; p < 2; p++) {
					float const delay = 0.05f * static_cast<float>(j) + 0.11f * static_cast<float>(p);
					float const dur = 0.72f + 0.24f * hj1;
					float const rt = t - delay;
					if (rt <= 0.0f || rt >= dur) {
						continue;
					}
					float const u = rt / dur;
					float const ease = 1.0f - (1.0f - u) * (1.0f - u);
					float const dist = (10.0f + (36.0f + 18.0f * static_cast<float>(p)) * ease) * d.Scale * load_k * (0.82f + 0.36f * hj1);
					float const ang = jet_ang + (static_cast<float>(p) - 0.5f) * 0.32f;
					GpuCfxShape plume;
					plume.List = GPU_CFX_WORLD;
					plume.Blend = GPU_CFX_ALPHA;
					plume.Kind = GPU_CFX_PUFF;
					plume.Seed = CollapseMath::Hash01(d.Seed, 1120u + j * 4u + p);
					plume.Age = u;
					plume.Time = now;
					plume.R = 0.20f; plume.G = 0.36f; plume.B = 0.48f;
					plume.A = 0.54f * std::pow(1.0f - u, 1.35f) * std::min(1.0f, u * 6.0f) * load_k;
					plume.P[0] = (9.5f + 13.0f * ease) * d.Scale * load_k;
					plume.P[2] = 0.74f;
					plume.Upright = false;
					GpuCfx_Box(plume, sx + std::cos(ang) * dist + 0.5f, sy + std::sin(ang) * dist * 0.52f - 7.0f * ease + 0.5f,
						plume.P[0], plume.P[0] * 0.80f, z_jet);
				}
			}
		}
		if (t < 1.65f) {
			float const sf = 1.0f - t / 1.65f;
			Glow_Burst(d.Center + Coord(0, 0, 26), (34.0f + 16.0f * d.BlueTibLoad) * d.Scale,
				0.26f, 0.84f, 1.00f, 0.92f * sf * sf, now, 17.0f);
			Emit_Colored_Sparks(d.Center + Coord(0, 0, 18), d.Seed + 1123u, t, 1.55f,
				10 + static_cast<int>(8.0f * d.BlueTibLoad), (175.0f + 65.0f * d.BlueTibLoad) * d.Scale,
				0.30f, 0.88f, 1.00f, now);
		}
		if (t < 2.40f) {
			float const fade = 1.0f - t / 2.40f;
			float tx = 0.0f, ty = 0.0f;
			Project(d.Center + Coord(0, 0, 16), tx, ty);
			unsigned const step = static_cast<unsigned>(t * 18.0f);
			for (int a = 0; a < 5; a++) {
				if (CollapseMath::Hash01(d.Seed ^ step, 1140u + a) < 0.25f) {
					continue;
				}
				float const a0 = CollapseMath::Hash01(d.Seed ^ step, 1150u + a) * 6.283f;
				float const len = (14.0f + 18.0f * CollapseMath::Hash01(d.Seed ^ step, 1160u + a)) * d.Scale * load_k;
				GpuCfxShape arc;
				arc.List = GPU_CFX_LIGHT;
				arc.Blend = GPU_CFX_SCREEN;
				arc.Kind = GPU_CFX_BEAM;
				arc.Seed = CollapseMath::Hash01(d.Seed ^ step, 1170u + a);
				arc.Time = now;
				arc.R = 0.28f; arc.G = 0.86f; arc.B = 1.00f;
				arc.A = 0.92f * fade;
				arc.P[1] = 0.75f; arc.P[2] = 3.2f; arc.P[3] = 0.50f;
				float const z = Depth(d.Center, 18.0f);
				GpuCfx_Line(arc, tx, ty, tx + std::cos(a0) * len, ty + std::sin(a0) * len * 0.65f, 9.0f, 1.6f, z, z);
			}
		}
		if (t < 5.20f) {
			float const in_u = std::clamp(t / 0.18f, 0.0f, 1.0f);
			float const out_u = std::clamp((5.20f - t) / 1.40f, 0.0f, 1.0f);
			Coord gc = d.Pos;
			gc.Z = Map.Get_Height_GL(gc);
			float gx = 0.0f, gy = 0.0f;
			Project(gc, gx, gy);
			GpuCfxShape goo;
			goo.List = GPU_CFX_GROUND;
			goo.Blend = GPU_CFX_ALPHA;
			goo.Kind = GPU_CFX_GOO;
			goo.Age = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? 1.0f : 0.0f;
			goo.Seed = CollapseMath::Hash01(d.Seed, 1181u);
			goo.Time = now;
			goo.R = 0.12f; goo.G = 0.68f; goo.B = 1.00f;
			goo.A = 0.72f * in_u * out_u * std::min(1.0f, 0.55f + 0.60f * d.BlueTibLoad);
			float const rad = (20.0f + 12.0f * d.BlueTibLoad) * d.Scale;
			goo.P[0] = rad; goo.P[1] = 0.92f;
			goo.P[2] = -0.45f; goo.P[3] = -0.45f; goo.P[4] = 0.78f;
			GpuCfx_Box(goo, gx + 0.5f, gy + 0.5f, rad, rad * 0.52f, Depth(gc, 2.5f));
		}
	}
}

void Draw_Vehicle_Smoke_And_Scorch(VehicleDeath const & d, float t, float now, float smoke_life_s, float ember_glow, float smoke_strength)
{
	if (t < 0.0f || t > smoke_life_s || !Visible(d.Center)) {
		return;
	}
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);

	// Ground scorch stain under solid-land wrecks (lasts throughout carcass linger and dissolve).
	if (d.Env == DeathEnvironment::SolidLand) {
		float const sin = std::clamp(t / 0.14f, 0.0f, 1.0f);
		float const sout = std::clamp((smoke_life_s - t) / 1.10f, 0.0f, 1.0f);
		if (sin * sout > 0.01f) {
			Coord ground = d.Pos;
			ground.Z = Map.Get_Height_GL(ground);
			float sx = 0.0f, sy = 0.0f;
			Project(ground, sx, sy);
			GpuCfxShape st;
			st.List = GPU_CFX_GROUND;
			st.Blend = GPU_CFX_ALPHA;
			st.Kind = GPU_CFX_STAIN;
			st.Seed = CollapseMath::Hash01(d.Seed, 401u);
			st.Time = now;
			st.R = (d.Warhead == WarheadEffect::ChemTib) ? 0.12f : 0.06f;
			st.G = (d.Warhead == WarheadEffect::ChemTib) ? 0.24f : 0.05f;
			st.B = 0.05f;
			st.A = 0.64f * sin * sout;
			st.P[2] = 0.82f;
			float const rad = 20.0f * d.Scale;
			GpuCfx_Box(st, sx + 0.5f, sy + 0.5f, rad, rad * 0.52f, Depth(ground, 1.5f));
		}
	}

	// Ground dust skirt when impact hits terrain (solid land).
	if (d.Env == DeathEnvironment::SolidLand) {
		float const dust_t = t - 0.10f;
		if (dust_t >= 0.0f && dust_t < 0.95f) {
			float const du = dust_t / 0.95f;
			float const da = 0.52f * std::min(1.0f, dust_t / 0.12f) * (1.0f - du) * (1.0f - du);
			bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
			float const dr = snow ? 0.72f : 0.45f;
			float const dg = snow ? 0.74f : 0.42f;
			float const db = snow ? 0.78f : 0.37f;
			for (int i = 0; i < 6; i++) {
				float const ang = (6.2831853f * static_cast<float>(i) / 6.0f) + CollapseMath::Hash01(d.Seed, 500u + i) * 0.7f;
				float const dist = (7.0f + 16.0f * std::sqrt(du)) * d.Scale;
				float px = 0.0f, py = 0.0f;
				Project(d.Pos, px, py);
				px += std::cos(ang) * dist + east * 4.0f * du;
				py += std::sin(ang) * dist * 0.55f - 6.0f * du;
				float const rad = (6.0f + 9.0f * du) * d.Scale;
				Puff(px, py, rad, da, dr, dg, db, d.Seed + 510u + i, du, now, Depth(d.Pos, 6.0f + 6.0f * du));
			}
		}
	}

	// Flickering smoldering internal embers + lingering oil smoke plume on Option 3A land carcasses.
	if (d.Env == DeathEnvironment::SolidLand && !d.BypassChassis && ember_glow > 0.18f) {
		Emit_Upright_Flame(d.Pos + Coord(0, 0, 12), 5.0f * d.Scale, (8.0f + 6.0f * ember_glow) * d.Scale,
			0.85f, 0.52f * ember_glow, d.Seed + 711u, now, 11.0f);
	}

	if (d.Env == DeathEnvironment::SolidLand || t < 1.25f) {
		int const smoke_slots = 6;
		float const puff_life = 1.25f;
		float const s_env = (d.Env == DeathEnvironment::SolidLand) ? std::max(0.25f, smoke_strength) : 0.45f;
		for (int i = 0; i < smoke_slots; i++) {
			float const u = t - puff_life * static_cast<float>(i) / static_cast<float>(smoke_slots);
			if (u < 0.0f) {
				continue;
			}
			int const cycle = static_cast<int>(std::floor(u / puff_life));
			float const age = (u / puff_life) - static_cast<float>(cycle);
			float const born = t - age * puff_life;
			if (born >= smoke_life_s - puff_life * 0.7f) {
				continue;
			}
			uint32_t const pseed = d.Seed + 800u + static_cast<uint32_t>(i) * 61u + static_cast<uint32_t>(cycle) * 199u;
			float const sx0 = (CollapseMath::Hash01(pseed, 1u) - 0.5f) * 10.0f * d.Scale;
			float const sy0 = (CollapseMath::Hash01(pseed, 2u) - 0.5f) * 5.0f * d.Scale;
			float const rise = (38.0f + 16.0f * CollapseMath::Hash01(pseed, 3u)) * age * d.Scale;
			float const drift = east * 16.0f * age * age;
			float const level = std::min(1.0f, born / 0.25f) * std::clamp((smoke_life_s - born) / 1.1f, 0.0f, 1.0f) * s_env;
			float const a = 0.52f * level * std::min(1.0f, age / 0.10f) * (1.0f - age) * (1.0f - 0.3f * age);
			float const rad = (6.0f + 14.5f * std::sqrt(age)) * d.Scale;
			float px = 0.0f, py = 0.0f;
			Project(d.Center, px, py);
			float const grey = 0.15f + 0.09f * age;
			GpuCfxShape sp;
			sp.List = GPU_CFX_WORLD;
			sp.Blend = GPU_CFX_ALPHA;
			sp.Kind = GPU_CFX_PUFF;
			sp.Seed = CollapseMath::Hash01(pseed, 4u);
			sp.Age = age;
			sp.Time = now;
			sp.R = (d.Warhead == WarheadEffect::ChemTib) ? 0.16f : grey;
			sp.G = (d.Warhead == WarheadEffect::ChemTib) ? 0.34f : (grey * 0.97f);
			sp.B = grey * 0.94f;
			sp.A = std::clamp(a, 0.0f, 1.0f);
			sp.P[0] = rad;
			sp.P[2] = 0.75f;
			sp.P[3] = (born < 0.55f) ? 0.55f * (1.0f - born / 0.55f) * (1.0f - age) : 0.0f;
			sp.Upright = true;
			GpuCfx_Box(sp, px + sx0 + drift + 0.5f, py + sy0 - rise + 0.5f, rad, rad * 0.85f, Depth(d.Center, 12.0f + rise));
		}
	}

	// Initial blast glow & slag sparks.
	if (t < 0.24f) {
		float const f = 1.0f - t / 0.24f;
		Glow_Burst(d.Center, 22.0f * d.Scale * (0.7f + 0.3f * f), 1.0f, d.EmBlast ? 0.82f : 0.62f, d.EmBlast ? 1.0f : 0.24f, 0.78f * f, now, 12.0f);
	}
	Emit_Impact_Sparks(d.Center, d.Seed + 91u, t, 0.42f, 9, 175.0f * d.Scale, d.EmBlast, now);
}

Vehicle3D::WreckLook Model_Look(VehicleDeath const & d, int brightness, float damage, float dissolve, int sunk_leptons);

void Draw_Scrap_Pieces(VehicleDeath const & d, ConvertClass & convert, float t, float now)
{
	if (d.ScrapCount <= 0) {
		return;
	}
	ConvertClass * scrap_conv = (VoxelDrawer != nullptr) ? VoxelDrawer : &convert;
	for (int i = 0; i < d.ScrapCount; i++) {
		ScrapPiece const & sp = d.Scrap[i];
		float const dt = t - sp.LaunchDelay;
		if (dt < 0.0f || dt > VDL::SCRAP_LIFE_S || sp.Data == nullptr || sp.Data->VoxLib == nullptr) {
			continue;
		}
		// A layer number outside the model draws nothing; Draw_Voxel_At would take it as every layer.
		if (static_cast<unsigned>(sp.Layer) >= sp.Data->VoxLib->Get_Layer_Count()) {
			continue;
		}
		float const ground_z = static_cast<float>(Map.Get_Height_GL(Coord(
			sp.Start.X + static_cast<int>(sp.Vx * dt),
			sp.Start.Y + static_cast<int>(sp.Vy * dt),
			sp.Start.Z)));
		float z = 0.0f, t_hit = 0.0f;
		bool bounced = false;
		bool const air = VehicleDeathMath::Ballistic_Arc(static_cast<float>(sp.Start.Z), sp.Vz, VDL::GRAVITY, dt, ground_z, 0.38f, z, t_hit, bounced);
		float const slide_t = bounced ? std::min(dt, t_hit + (dt - t_hit) * 0.45f) : dt;
		Coord at(
			sp.Start.X + static_cast<int>(sp.Vx * slide_t),
			sp.Start.Y + static_cast<int>(sp.Vy * slide_t),
			static_cast<int>(std::max(z, ground_z)));
		if (!Visible(at)) {
			continue;
		}
		float const spin_t = air ? dt : t_hit;
		Matrix3D mtx(true);
		mtx.Rotate_Z(sp.Wz * spin_t);
		mtx.Rotate_Y(sp.Wy * spin_t);
		mtx.Rotate_X(sp.Wx * spin_t);
		float const fade = std::clamp((dt - (VDL::SCRAP_LIFE_S - 0.30f)) / 0.30f, 0.0f, 1.0f);
		unsigned int const lucent = Dissolve_Translucent_Flag(fade);
		int const bright = Dissolve_Brightness(d.Brightness, fade);
		if (sp.Type == nullptr || !Vehicle3D::Draw_Wreck_Scrap(d.Model, *sp.Type, mtx, at, Model_Look(d, bright, 1.2f, fade, 0))) {
			Draw_Voxel_At(sp.Data, sp.Layer, 0, mtx, at, TacticalRect, *scrap_conv, bright, true, d.Center, d.Seed + 300u + static_cast<uint32_t>(i), 1.2f, lucent);
		}
		if (bounced && dt >= t_hit && dt - t_hit < 0.22f) {
			float const bi = (dt - t_hit) / 0.22f;
			float bx = 0.0f, by = 0.0f;
			Project(at, bx, by);
			Puff(bx, by, 4.0f + 5.0f * bi, 0.38f * (1.0f - bi), 0.45f, 0.42f, 0.37f, d.Seed + 350u + i, bi, now, Depth(at, 4.0f));
		}
	}
}

// The look the voxel of this wreck has at this moment, for its 3D model.
Vehicle3D::WreckLook Model_Look(VehicleDeath const & d, int brightness, float damage, float dissolve, int sunk_leptons)
{
	Vehicle3D::WreckLook look;
	look.Brightness = brightness;
	look.Burnt = damage;
	look.Seed = std::min(0.999f, CollapseMath::Hash01(d.Seed, 77u));
	look.Dissolve = dissolve;
	look.Sunk = sunk_leptons;
	return look;
}

void Draw_Detached_Turret(VehicleDeath const & d, ConvertClass & convert, float turret_t, float now)
{
	if (!d.HasTurret || turret_t < 0.0f || turret_t > 2.40f || (d.TurretData == nullptr && d.Model.Turret == 0u)) {
		return;
	}
	float const ground_z = static_cast<float>(Map.Get_Height_GL(Coord(
		d.TurretStart.X + static_cast<int>(d.TurretVx * turret_t),
		d.TurretStart.Y + static_cast<int>(d.TurretVy * turret_t),
		d.TurretStart.Z)));
	float z = 0.0f, t_hit = 0.0f;
	bool bounced = false;
	bool const air = VehicleDeathMath::Ballistic_Arc(static_cast<float>(d.TurretStart.Z), d.TurretVz, VDL::GRAVITY, turret_t, ground_z, VDL::TURRET_BOUNCE, z, t_hit, bounced);
	float const slide_t = bounced ? std::min(turret_t, t_hit + (turret_t - t_hit) * 0.40f) : turret_t;
	Coord tat(
		d.TurretStart.X + static_cast<int>(d.TurretVx * slide_t),
		d.TurretStart.Y + static_cast<int>(d.TurretVy * slide_t),
		static_cast<int>(std::max(z, ground_z)));
	if (!Visible(tat)) {
		return;
	}
	float const spin_t = air ? turret_t : (t_hit + (bounced ? 0.12f : 0.0f));
	Matrix3D tmtx = d.HullMatrix;
	tmtx.Translate_X(d.TurretOffX);
	tmtx.Rotate_Z(d.TurretYawRad + d.TurretWz * spin_t);
	tmtx.Rotate_Y(d.TurretWy * spin_t);
	tmtx.Rotate_X(d.TurretWx * spin_t);
	float const fade = std::clamp((turret_t - 1.95f) / 0.45f, 0.0f, 1.0f);
	unsigned int const lucent = Dissolve_Translucent_Flag(fade);
	int const bright = Dissolve_Brightness(d.Brightness, fade);
	bool const as_model = Vehicle3D::Draw_Wreck_Turret(d.Model, tmtx, tat, Model_Look(d, bright, 1.25f, fade, 0));
	if (!as_model) {
		Draw_Voxel_At(d.TurretData, -1, 0, tmtx, tat, TacticalRect, convert, bright, true, d.Center, d.Seed + 41u, 1.25f, lucent);
	}
	if (!as_model && d.BarrelData != nullptr && d.BarrelData->VoxLib != nullptr && !d.BarrelData->VoxLib->Load_Failed()) {
		Matrix3D bmtx = tmtx;
		bmtx.Translate(d.BarrelOff);
		bmtx.Rotate_Y(-d.BarrelPitchRad);
		Draw_Voxel_At(d.BarrelData, -1, 0, bmtx, tat, TacticalRect, convert, bright, true, d.Center, d.Seed + 43u, 1.25f, lucent);
	}
	if (air) {
		float const step = 0.07f;
		for (int s = 0; s < 5; s++) {
			float const ts = turret_t - static_cast<float>(s) * step;
			if (ts < 0.02f) {
				continue;
			}
			float sz = 0.0f, th = 0.0f;
			bool sb = false;
			VehicleDeathMath::Ballistic_Arc(static_cast<float>(d.TurretStart.Z), d.TurretVz, VDL::GRAVITY, ts, ground_z, VDL::TURRET_BOUNCE, sz, th, sb);
			Coord sc(d.TurretStart.X + static_cast<int>(d.TurretVx * ts), d.TurretStart.Y + static_cast<int>(d.TurretVy * ts), static_cast<int>(sz));
			float px = 0.0f, py = 0.0f;
			Project(sc, px, py);
			float const u = static_cast<float>(s) / 5.0f;
			Puff(px, py, 4.0f + 5.0f * u, 0.42f * (1.0f - u), 0.20f, 0.19f, 0.18f, d.Seed + 600u + s, u, now, Depth(sc, 8.0f));
		}
	}
	if (bounced) {
		float const since = turret_t - t_hit;
		Emit_Impact_Sparks(tat, d.Seed + 650u, since, 0.25f, 5, 110.0f, false, now);
		if (since >= 0.0f && since < 0.30f) {
			float const bi = since / 0.30f;
			float bx = 0.0f, by = 0.0f;
			Project(tat, bx, by);
			Puff(bx, by, 5.0f + 8.0f * bi, 0.45f * (1.0f - bi), 0.46f, 0.43f, 0.38f, d.Seed + 660u, bi, now, Depth(tat, 6.0f));
		}
	}
}

/*
 * The Mammoth's 3D model breaks into its body, with the head and the railguns on it as in the voxel's one section, and its four
 * legs. A leg takes the motion the voxel's thigh has (sections 11, 5, 8 and 2) and stays in one piece from hip to foot.
 */
bool Draw_Hmec_Model(VehicleDeath const & d, float t, int brightness, float damage, float dissolve, int sunk_leptons)
{
	static int const THIGH_LAYER[Vehicle3D::WRECK_PARTS] = { 12, 11, 5, 8, 2 };
	Vehicle3D::WreckPart parts[Vehicle3D::WRECK_PARTS];
	for (int p = 0; p < Vehicle3D::WRECK_PARTS; p++) {
		HmecLayerRole role = HmecLayerRole::Torso;
		if (THIGH_LAYER[p] < d.HmecLayerCount) {
			role = d.HmecLayers[THIGH_LAYER[p]].Role;
		}
		VehicleDeathMath::HmecLayerPose const lp = VehicleDeathMath::Evaluate_Hmec_Layer(role, t, d.Seed);
		parts[p].Yaw = lp.YawRad;
		parts[p].Pitch = lp.PitchRad;
		parts[p].Roll = lp.RollRad;
		parts[p].X = lp.OffsetX;
		parts[p].Y = lp.OffsetY;
		parts[p].Z = lp.OffsetZ;
	}
	Coord at = d.Pos;
	at.Z -= sunk_leptons;
	return Vehicle3D::Draw_Wreck_Parts(d.Model, d.HullMatrix, parts, at, Model_Look(d, brightness, damage, dissolve, sunk_leptons));
}

void Draw_Hmec_Death(VehicleDeath const & d, ConvertClass & convert, float t, float now,
	VehicleDeathMath::HuskTimelineState const & hs)
{
	if (!hs.Visible) {
		return;
	}
	bool const has_vox = d.HullData != nullptr && d.HullData->VoxLib != nullptr && !d.HullData->VoxLib->Load_Failed();
	if (!has_vox && d.Model.Name[0] == '\0') {
		return;
	}
	VoxelLibrary * voxlib = has_vox ? d.HullData->VoxLib : nullptr;
	unsigned int const lucent = Dissolve_Translucent_Flag(hs.DissolveFraction);
	int const bright = Dissolve_Brightness(d.Brightness, hs.DissolveFraction);
	float const dmg = 0.85f + 0.50f * hs.CharFactor;
	Matrix3D const identity(true);
	int const sink_px = static_cast<int>(std::lround(hs.SinkFraction * 24.0f * d.Scale));
	bool const as_model = Draw_Hmec_Model(d, t, bright, dmg, hs.DissolveFraction, sink_px * 12);

	bool slam_pulse = false;
	for (int l = 0; l < d.HmecLayerCount && (!has_vox || l < static_cast<int>(voxlib->Get_Layer_Count())); l++) {
		HmecLayerSnap const & snap = d.HmecLayers[l];
		VehicleDeathMath::HmecLayerPose const lp = VehicleDeathMath::Evaluate_Hmec_Layer(snap.Role, t, d.Seed);
		slam_pulse = slam_pulse || lp.SlamImpactWindow;

		// Build rotated local transform around joint pivot + world displacement.
		Matrix3D local(true);
		local.Translate(snap.Pivot);
		local.Rotate_Z(lp.YawRad);
		local.Rotate_Y(lp.PitchRad);
		local.Rotate_X(lp.RollRad);
		local.Translate(-snap.Pivot);

		Matrix3D world_layer = d.HullMatrix * local * snap.HvaMatrix;
		Matrix3D rot_only = d.HullMatrix;
		Vector3 world_off(lp.OffsetX / 8.0f, lp.OffsetY / 8.0f, lp.OffsetZ / 8.0f);
		Coord layer_pos = d.Pos;
		Vector3 const dworld = rot_only.Rotate_Vector(world_off);
		layer_pos.X += static_cast<int>(dworld.X * 8.0f);
		layer_pos.Y -= static_cast<int>(dworld.Y * 8.0f);
		layer_pos.Z = std::max(Map.Get_Height_GL(layer_pos) - 24, d.Pos.Z + static_cast<int>(dworld.Z * 8.0f));

		Rect hclip = TacticalRect;
		if (sink_px > 0) {
			Point2D ground_pt(0, 0);
			TacticalMap->Coord_To_Pixel(layer_pos, ground_pt);
			layer_pos.Z -= sink_px * 12;
			int const cut_row = TacticalRect.Y + ground_pt.Y + 4;
			hclip = Intersect(hclip, Rect(TacticalRect.X, TacticalRect.Y, TacticalRect.Width, std::max(0, cut_row - TacticalRect.Y)));
		}

		if (!as_model && has_vox) {
			Draw_Voxel_At(d.HullData, l, 0, world_layer, layer_pos, hclip, convert, bright, true, d.Center,
				d.Seed + 70u + static_cast<uint32_t>(l), dmg, lucent, &identity, hs.DissolveFraction);
		}

		// Sparks trailing detached railgun pods during flight.
		if (lp.PodDetached && t < 1.25f) {
			Emit_Impact_Sparks(layer_pos + Coord(0, 0, 28), d.Seed + 140u + static_cast<uint32_t>(l), t, 1.25f, 3, 90.0f, true, now);
		}
	}

	// Ground slam shock dust ring as heavy HMEC torso slams down.
	if (slam_pulse) {
		Emit_Surface_Ring(d.Pos, 34.0f * d.Scale, 0.72f, 0.66f, 0.56f, 0.75f, 0.24f, now, 6.0f);
	}
}

void Draw_Voxel_Death(VehicleDeath const & d, float t, float now)
{
	ConvertClass * convert = Vehicle_Converter(d);
	if (convert == nullptr) {
		return;
	}

	// 1. Subterranean SAPC instant explosion exception: zero lingering hull or drill-stall chassis.
	if (d.BypassChassis) {
		if (d.Archetype == UnitArchetype::Subterranean) {
			Emit_Soil_Clod_Burst(d.Pos, d.Seed + 15u, t, 0.85f, 12, 0.36f, 0.28f, 0.20f, 1.15f * d.Scale, now);
			if (t < 0.38f) {
				Glow_Burst(d.Center, 32.0f * d.Scale, 1.00f, 0.72f, 0.28f, (1.0f - t / 0.38f) * 0.90f, now, 12.0f);
			}
			Emit_Impact_Sparks(d.Center, d.Seed + 25u, t, 0.45f, 12, 210.0f * d.Scale, false, now);
		}
		Draw_Warhead_Elemental_FX(d, t, now);
		Draw_Scrap_Pieces(d, *convert, t, now);
		Draw_Vehicle_Smoke_And_Scorch(d, t, now, 1.60f, 0.0f, 0.35f);
		return;
	}

	// 2. Reactive environmental water / ice / shore / swamp sinking branch.
	if (d.Env != DeathEnvironment::SolidLand) {
		float const sink_dur = (d.Env == DeathEnvironment::MutatedSwamp) ? 2.60f : 1.75f;
		VehicleDeathMath::ReactiveSinkPose const sp =
			VehicleDeathMath::Evaluate_Reactive_Sinking(d.Env, t, sink_dur, d.Seed, d.ColdWater);
		bool const still_above = (d.Env == DeathEnvironment::ShallowShore)
			? (t < VDL::SHORE_LINGER_S + VDL::HUSK_DISSOLVE_S)
			: (sp.SinkFraction < 0.995f);
		if (still_above && d.HullData != nullptr) {
			float shore_diss = 0.0f;
			if (d.Env == DeathEnvironment::ShallowShore && t > VDL::SHORE_LINGER_S) {
				shore_diss = std::clamp((t - VDL::SHORE_LINGER_S) / VDL::HUSK_DISSOLVE_S, 0.0f, 1.0f);
			}
			Matrix3D hull_mtx = d.HullMatrix;
			hull_mtx.Rotate_Y(sp.ListPitchRad);
			hull_mtx.Rotate_X(sp.RollRad);
			Coord water_pos = d.Pos;
			water_pos.Z = Map.Get_Height_GL(d.Pos);
			float const drop_u = std::clamp(t / 0.28f, 0.0f, 1.0f);
			int const hover_z = static_cast<int>(std::lround((1.0f - drop_u) * static_cast<float>(std::max(0, d.Pos.Z - water_pos.Z))));
			Coord hull_at = d.Pos;
			int const sink_px = static_cast<int>(std::lround(sp.SinkFraction * 28.0f));
			hull_at.Z = water_pos.Z + hover_z - sink_px * 12;
			Point2D ground_pt(0, 0);
			TacticalMap->Coord_To_Pixel(water_pos, ground_pt);
			Rect clip = TacticalRect;
			if (sink_px > 0) {
				int const cut_row = clip.Y + ground_pt.Y + 4;
				clip = Intersect(clip, Rect(clip.X, clip.Y, clip.Width, std::max(0, cut_row - clip.Y)));
			}
			Vehicle3D::WreckLook afloat = Model_Look(d, Dissolve_Brightness(d.Brightness, shore_diss), 1.05f, shore_diss, 0);
			afloat.Floats = true;
			bool const as_model = Vehicle3D::Draw_Wreck(d.Model, hull_mtx, !d.Detachment.HasTurretPop || !d.HasTurret, hull_at, afloat);
			if (!as_model) {
				Draw_Voxel_At(d.HullData, -1, d.HullFrame, hull_mtx, hull_at, clip, *convert,
					Dissolve_Brightness(d.Brightness, shore_diss), true, d.Center, d.Seed, 1.05f, Dissolve_Translucent_Flag(shore_diss), nullptr, shore_diss);
			}
			// On shallow shore, attached intact turret/barrel tilts with sinking chassis if it wasn't blown clear.
			if (!as_model && d.HasTurret && !d.Detachment.HasTurretPop && d.TurretData != nullptr) {
				Matrix3D tmtx = hull_mtx;
				tmtx.Translate_X(d.TurretOffX);
				tmtx.Rotate_Z(d.TurretYawRad);
				Draw_Voxel_At(d.TurretData, -1, 0, tmtx, hull_at, clip, *convert,
					Dissolve_Brightness(d.Brightness, shore_diss), true, d.Center, d.Seed + 41u, 1.05f, Dissolve_Translucent_Flag(shore_diss), nullptr, shore_diss);
			}
		}
		if (d.HasTurret && d.Detachment.HasTurretPop) {
			Draw_Detached_Turret(d, *convert, t, now);
		}
		Draw_Reactive_Water_FX(d.Pos, d.Env, d.ColdWater, t, sink_dur, d.Seed, d.Scale, now);
		Draw_Warhead_Elemental_FX(d, t, now);
		return;
	}

	// 3. Solid land Option 3A smoldering carcass + fast-clear occupancy latch (100% game-time!).
	float const settle_s = (d.Archetype == UnitArchetype::HeavyArmor) ? 0.85f
		: (d.Archetype == UnitArchetype::VoxelMech ? 1.05f : 0.78f);
	if (!d.FastClearLatched && Map.In_Radar(d.At) && Map[d.At].Cell_Solid_Occupier() != nullptr) {
		d.FastClearLatched = true;
		d.FastClearStartT = std::max(0.0f, t);
	}
	VehicleDeathMath::HuskTimelineState const hs =
		VehicleDeathMath::Evaluate_Husk_Timeline(t, settle_s, d.FastClearLatched, d.FastClearStartT, d.Warhead);

	if (hs.Visible) {
		unsigned int const lucent = Dissolve_Translucent_Flag(hs.DissolveFraction);
		int const bright = Dissolve_Brightness(d.Brightness, hs.DissolveFraction);
		float const dmg_amt = 0.85f + 0.50f * hs.CharFactor;

		if (d.Archetype == UnitArchetype::VoxelMech && d.HmecLayerCount > 0) {
			Draw_Hmec_Death(d, *convert, t, now, hs);
		} else if (d.HullData != nullptr || d.Model.Name[0] != '\0') {
			Matrix3D hull_mtx = d.HullMatrix;
			Coord hull_at = d.Pos;
			int sunk = 0;		// Leptons it is meant to go into the ground, which its 3D model otherwise lies on.
			float cook_pop_t = 0.0f;
			bool pop_ready = d.HasTurret && d.Detachment.HasTurretPop;

			if (d.Archetype == UnitArchetype::LightWheeled) {
				VehicleDeathMath::LightWheeledPose const lw =
					VehicleDeathMath::Evaluate_Light_Wheeled(t, d.Seed, d.MovingAtDeath, d.SpeedNorm, d.FwdX, d.FwdY);
				hull_at.X += static_cast<int>(lw.OffsetX);
				hull_at.Y += static_cast<int>(lw.OffsetY);
				hull_at.Z = std::max(Map.Get_Height_GL(hull_at), hull_at.Z) + static_cast<int>(lw.LiftZ);
				hull_mtx.Rotate_Z(lw.YawSpinRad);
				hull_mtx.Rotate_Y(lw.PitchFlipRad);
				hull_mtx.Rotate_X(lw.RollFlipRad);
				if (lw.DustIntensity > 0.05f && Visible(hull_at)) {
					float px = 0.0f, py = 0.0f;
					Project(hull_at, px, py);
					Puff(px, py, 7.0f + 7.0f * (1.0f - lw.DustIntensity), 0.45f * lw.DustIntensity, 0.52f, 0.48f, 0.42f, d.Seed + 380u, 1.0f - lw.DustIntensity, now, Depth(hull_at, 6.0f));
				}
				if (lw.SparkIntensity > 0.05f) {
					Emit_Impact_Sparks(hull_at, d.Seed + 390u, t, 0.72f, 5, 130.0f, false, now);
				}
			} else if (d.Archetype == UnitArchetype::Hovercraft) {
				VehicleDeathMath::HoverFailurePose const hp =
					VehicleDeathMath::Evaluate_Hover_Failure(t, d.Seed, d.MovingAtDeath, d.SpeedNorm, static_cast<float>(d.HoverHeight));
				hull_at.X += static_cast<int>((d.FwdX * hp.SkidX - d.FwdY * hp.SkidY) * d.SkidShare);
				hull_at.Y += static_cast<int>((d.FwdY * hp.SkidX + d.FwdX * hp.SkidY) * d.SkidShare);
				// All the way down, over the ground it slides across; its floor ends a little in the dirt.
				int const down = d.HoverHeight + static_cast<int>(hp.DropZ);
				int const floor_z = d.OnDeck ? (d.Pos.Z - d.HoverHeight) : Map.Get_Height_GL(hull_at);
				hull_at.Z = std::max(floor_z - 10, floor_z + down - 10 * (d.HoverHeight - down) / std::max(d.HoverHeight, 1));
				if (d.RestSlope.Angle > 0.0f) {
					Matrix3D slope(true);
					slope.Rotate_Z(d.RestSlope.Toward);
					slope.Rotate_Y(d.RestSlope.Angle * HoverTilt::Share(static_cast<float>(down)));
					slope.Rotate_Z(-d.RestSlope.Toward);
					hull_mtx = slope * hull_mtx;
				}
				hull_mtx.Rotate_Z(hp.YawSpinRad);
				hull_mtx.Rotate_Y(hp.PitchNoseDownRad);
				hull_mtx.Rotate_X(hp.RollRad);
				if (hp.RoostertailIntensity > 0.05f && Visible(hull_at)) {
					float px = 0.0f, py = 0.0f;
					Project(hull_at, px, py);
					Puff(px - d.FwdX * 12.0f, py - d.FwdY * 6.0f, 8.0f + 8.0f * (1.0f - hp.RoostertailIntensity),
						0.50f * hp.RoostertailIntensity, 0.56f, 0.53f, 0.48f, d.Seed + 410u, 1.0f - hp.RoostertailIntensity, now, Depth(hull_at, 6.0f));
				}
			} else if (d.Archetype == UnitArchetype::Subterranean) {
				VehicleDeathMath::SubtankStallPose const ss =
					VehicleDeathMath::Evaluate_Subtank_Stall(t, d.Seed);
				hull_at.Z += static_cast<int>(ss.BuryZ * 6.0f);
				sunk -= static_cast<int>(ss.BuryZ * 6.0f);
				hull_mtx.Rotate_Y(ss.NoseDownPitchRad + ss.DrillShudder * 0.05f);
				hull_mtx.Rotate_X(ss.RollRad);
				if (ss.SoilEruptIntensity > 0.04f) {
					Emit_Soil_Clod_Burst(d.Pos, d.Seed + 425u, t, 1.35f, 8, 0.36f, 0.28f, 0.20f, 0.90f * d.Scale, now);
				}
				if (ss.NapalmRuptureIntensity > 0.05f) {
					Emit_Upright_Flame(d.Pos + Coord(0, 0, 24), 9.0f * d.Scale, 19.0f * d.Scale * ss.NapalmRuptureIntensity,
						1.0f, 0.85f * ss.NapalmRuptureIntensity, d.Seed + 435u, now, 12.0f);
				}
			} else if (d.IsAircraftCrashWreck) {
				VehicleDeathMath::AircraftBreakupPose const ab =
					VehicleDeathMath::Evaluate_Aircraft_Skid_Breakup(t, d.Seed, d.ForwardSpeedLep);
				hull_at.X += static_cast<int>(d.FwdX * ab.SkidX - d.FwdY * ab.SkidY);
				hull_at.Y += static_cast<int>(d.FwdY * ab.SkidX + d.FwdX * ab.SkidY);
				hull_at.Z = Map.Get_Height_GL(hull_at);
				hull_mtx.Rotate_Z(ab.YawRad);
				hull_mtx.Rotate_Y(ab.PitchRad + d.FallPitch * ab.Settling);
				hull_mtx.Rotate_X(ab.RollRad + d.FallRoll * ab.Settling);
				if (ab.DustIntensity > 0.05f && Visible(hull_at)) {
					float px = 0.0f, py = 0.0f;
					Project(hull_at, px, py);
					Puff(px, py, 9.0f + 9.0f * (1.0f - ab.DustIntensity), 0.52f * ab.DustIntensity, 0.45f, 0.42f, 0.38f, d.Seed + 455u, 1.0f - ab.DustIntensity, now, Depth(hull_at, 6.0f));
				}
				if (ab.SparkIntensity > 0.05f) {
					Emit_Impact_Sparks(hull_at, d.Seed + 465u, t, 0.85f, 7, 165.0f, false, now);
				}
			} else {
				// Heavy armor / harvesters / MCVs / siege: staggered internal cook-off before turret pop or chunk blowout!
				float const eff_t = (d.BlueTibLoad > 0.01f) ? (t + 0.35f) : t;
				VehicleDeathMath::HeavyCookoffState const hc =
					VehicleDeathMath::Evaluate_Heavy_Cookoff(eff_t, d.Seed, d.Detachment.HasTurretPop);
				float const heave_boost = 1.0f + 0.55f * d.BlueTibLoad;
				hull_mtx.Rotate_Y(hc.HullPitchRad * heave_boost);
				hull_mtx.Rotate_X(hc.HullRollRad * heave_boost);
				hull_at.Z += static_cast<int>(hc.HullLiftZ * heave_boost);
				cook_pop_t = hc.PostPopTimeS;
				pop_ready = pop_ready && hc.PopTriggered;

				if (hc.InCookoff && hc.JetIntensity > 0.05f) {
					Emit_Upright_Flame(d.Center + Coord(0, 0, 22), 6.0f * d.Scale, 15.0f * d.Scale * hc.JetIntensity,
						0.95f, 0.85f, d.Seed + 470u, now, 14.0f);
				}
				if (hc.FlashWindow) {
					if (d.BlueTibLoad > 0.01f) {
						Glow_Burst(d.Center + Coord(0, 0, 26), (34.0f + 14.0f * d.BlueTibLoad) * d.Scale,
							0.30f, 0.86f, 1.00f, 0.95f, now, 17.0f);
					} else {
						Glow_Burst(d.Center + Coord(0, 0, 24), 26.0f * d.Scale, 1.00f, 0.74f, 0.28f, 0.85f, now, 16.0f);
					}
				}
			}

			// Slowly sink carcass into ground & fade organically during dissolve window.
			int const sink_px = static_cast<int>(std::lround(hs.SinkFraction * 24.0f * d.Scale));
			Rect hull_clip = TacticalRect;
			if (sink_px > 0) {
				Point2D ground_pt(0, 0);
				TacticalMap->Coord_To_Pixel(hull_at, ground_pt);
				hull_at.Z -= sink_px * 12;
				sunk += sink_px * 12;
				int const cut_row = TacticalRect.Y + ground_pt.Y + 4;
				hull_clip = Intersect(hull_clip, Rect(TacticalRect.X, TacticalRect.Y, TacticalRect.Width, std::max(0, cut_row - TacticalRect.Y)));
			}

			bool const as_model = Vehicle3D::Draw_Wreck(d.Model, hull_mtx, !d.Detachment.HasTurretPop || !pop_ready, hull_at,
				Model_Look(d, bright, dmg_amt, hs.DissolveFraction, sunk));
			if (!as_model && d.HullData != nullptr) {
				Draw_Voxel_At(d.HullData, -1, d.HullFrame, hull_mtx, hull_at, hull_clip, *convert, bright, true, d.Center, d.Seed, dmg_amt, lucent, nullptr, hs.DissolveFraction);
			}

			// Attached turret sits on hull cleanly during cook-off window until pop_ready triggers detachment!
			if (!as_model && d.HasTurret && d.TurretData != nullptr && (!d.Detachment.HasTurretPop || !pop_ready)) {
				Matrix3D tmtx = hull_mtx;
				tmtx.Translate_X(d.TurretOffX);
				tmtx.Rotate_Z(d.TurretYawRad);
				Draw_Voxel_At(d.TurretData, -1, 0, tmtx, hull_at, hull_clip, *convert, bright, true, d.Center, d.Seed + 41u, dmg_amt, lucent, nullptr, hs.DissolveFraction);
			}
			if (pop_ready) {
				Draw_Detached_Turret(d, *convert, (d.Archetype == UnitArchetype::HeavyArmor) ? cook_pop_t : t, now);
			}
		}

		if (hs.Dissolving && hs.DissolveFraction < 0.85f && Visible(d.Center)) {
			float ax = 0.0f, ay = 0.0f;
			Project(d.Center, ax, ay);
			Puff(ax, ay - 6.0f * hs.DissolveFraction, (8.0f + 8.0f * hs.DissolveFraction) * d.Scale,
				0.26f * (1.0f - hs.DissolveFraction), 0.26f, 0.25f, 0.24f, d.Seed + 490u, hs.DissolveFraction, now, Depth(d.Center, 10.0f));
		}
	}

	Draw_Warhead_Elemental_FX(d, t, now);
	Draw_Scrap_Pieces(d, *convert, t, now);
	float const smoke_life = hs.Visible
		? (settle_s + VDL::HUSK_LINGER_S + VDL::HUSK_DISSOLVE_S * 0.75f)
		: std::max(1.5f, d.FastClearStartT + VDL::HUSK_FAST_CLEAR_S + 0.4f);
	Draw_Vehicle_Smoke_And_Scorch(d, t, now, smoke_life, hs.EmberGlow, hs.SmokeIntensity);
}

void Draw_Walker_Waist_Topple_Part(VehicleDeath const & d, Part const & part, ConvertClass & convert,
	VehicleDeathMath::WalkerWaistTopplePose const & pose, float sink_fraction, int bright, unsigned int extra_flags)
{
	ShapeSet const * shape = part.Shape;
	if (shape == nullptr || part.Base.empty()) {
		return;
	}
	Rect const rect = shape->Get_Rect(part.Frame);
	if (rect.Width <= 0 || rect.Height <= 0) {
		return;
	}
	Point2D pt(0, 0);
	TacticalMap->Coord_To_Pixel(d.Pos, pt);
	pt += part.Offset;
	Rect const & clip = TacticalRect;
	int const px = pt.X;
	int const py = pt.Y;
	int const half_w = shape->Get_Width() / 2;
	int const half_h = shape->Get_Height() / 2;
	int const left = clip.X + px - half_w + rect.X;
	int const top = clip.Y + py - half_h + rect.Y;
	int const sprite_top = d.WalkerTop;
	int const sprite_bottom = std::max(sprite_top + 6, d.WalkerBottom);
	int const hip_rel = std::clamp(sprite_top + static_cast<int>(std::lround(static_cast<float>(sprite_bottom - sprite_top) * 0.56f)) - rect.Y, 2, rect.Height - 2);
	int const floor_row = clip.Y + py - half_h + d.WalkerRect.Y + sprite_bottom + 4;
	ShapeFlags_Type const flags = ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD | extra_flags);
	int const shake = static_cast<int>(std::lround(pose.ShakePx));
	int const sink_px = static_cast<int>(std::lround(sink_fraction * 22.0f * d.Scale));

	// 1. Lower legs crumple downward while staying anchored to footprint, then sink gently into crater.
	if (hip_rel < rect.Height) {
		int const legs_drop = static_cast<int>(std::lround(pose.LowerDropPx * d.Scale)) + sink_px;
		int const legs_h = rect.Height - hip_rel;
		int const max_vis_h = std::min(legs_h, floor_row - (top + legs_drop + hip_rel) + 1);
		if (max_vis_h > 0) {
			Rect const win = Intersect(clip, Rect(left + shake, top + legs_drop + hip_rel, rect.Width, max_vis_h));
			if (win.Is_Valid()) {
				Point2D const at(clip.X + px + shake - win.X, clip.Y + py + legs_drop - win.Y);
				Draw_Shape(*LogicalSurface, convert, shape, part.Frame, at, win, flags, nullptr, d.ZAdjust - 3, ZGRAD_90DEG, bright);
			}
		}
	}

	// 2. Upper torso shears horizontally at waist & arcs sideways ~80 deg onto ground, sinking cleanly during dissolve.
	float const sin_t = std::sin(pose.UpperToppleAngleRad);
	float const cos_t = std::cos(pose.UpperToppleAngleRad);
	int const slice_px = 3;
	for (int y_rel = 0; y_rel < hip_rel; y_rel += slice_px) {
		int const sh = std::min(slice_px, hip_rel - y_rel);
		float const h_above = static_cast<float>(hip_rel) - (static_cast<float>(y_rel) + 0.5f * static_cast<float>(sh));
		int const dx = shake + static_cast<int>(std::lround((pose.UpperWaistSlipPx + h_above * sin_t) * d.Scale));
		int const dy = static_cast<int>(std::lround((h_above * (1.0f - cos_t) + pose.UpperSinkDropPx) * d.Scale)) + sink_px;
		int const vis_h = std::min(sh, floor_row + 4 - (top + dy + y_rel));
		if (vis_h > 0) {
			Rect const win = Intersect(clip, Rect(left + dx, top + dy + y_rel, rect.Width, vis_h));
			if (win.Is_Valid()) {
				Point2D const at(clip.X + px + dx - win.X, clip.Y + py + dy - win.Y);
				Draw_Shape(*LogicalSurface, convert, shape, part.Frame, at, win, flags, nullptr, d.ZAdjust - 1, ZGRAD_90DEG, bright);
			}
		}
	}
}

void Draw_Walker_Death(VehicleDeath const & d, float t, float now)
{
	ConvertClass * convert = Vehicle_Converter(d);
	if (convert == nullptr) {
		return;
	}

	// Reactive water / ice / shore / swamp sinking for sprite walkers too.
	if (d.Env != DeathEnvironment::SolidLand) {
		float const sink_dur = (d.Env == DeathEnvironment::MutatedSwamp) ? 2.50f : 1.75f;
		VehicleDeathMath::ReactiveSinkPose const sp =
			VehicleDeathMath::Evaluate_Reactive_Sinking(d.Env, t, sink_dur, d.Seed, d.ColdWater);
		bool const still_above = (d.Env == DeathEnvironment::ShallowShore)
			? (t < VDL::SHORE_LINGER_S + VDL::HUSK_DISSOLVE_S)
			: (sp.SinkFraction < 0.995f);
		if (still_above && d.Model.Walks) {
			// Its 3D model goes under as it stood, as a hull does (Draw_Voxel_Death).
			float const fade = (d.Env == DeathEnvironment::ShallowShore)
				? std::clamp((t - VDL::SHORE_LINGER_S) / VDL::HUSK_DISSOLVE_S, 0.0f, 1.0f) : 0.0f;
			Matrix3D list(true);
			list.Rotate_Y(sp.ListPitchRad);
			list.Rotate_X(sp.RollRad);
			Coord at = d.Pos;
			int const water_z = Map.Get_Height_GL(d.Pos);
			float const over = static_cast<float>(std::max(0, d.Pos.Z - water_z)) * (1.0f - std::clamp(t / 0.28f, 0.0f, 1.0f));
			at.Z = water_z + static_cast<int>(std::lround(over)) - static_cast<int>(std::lround(sp.SinkFraction * 40.0f * d.Scale)) * 12;
			Vehicle3D::WreckLook afloat = Model_Look(d, Dissolve_Brightness(d.Brightness, fade), 1.05f, fade, 0);
			afloat.Floats = true;
			Vehicle3D::Draw_Wreck(d.Model, list, true, at, afloat);
		} else if (still_above && d.WalkerBody.Shape != nullptr) {
			int const sink_px = static_cast<int>(std::lround(sp.SinkFraction * 30.0f));
			Point2D pt(0, 0);
			TacticalMap->Coord_To_Pixel(d.Pos, pt);
			pt += d.WalkerBody.Offset;
			Rect const & clip = TacticalRect;
			Rect const wrect = d.WalkerBody.Shape->Get_Rect(d.WalkerBody.Frame);
			int const cut_y = clip.Y + pt.Y + 4;
			Rect const win = Intersect(clip, Rect(clip.X + pt.X - d.WalkerW / 2 + wrect.X, clip.Y + pt.Y - d.WalkerH / 2 + wrect.Y + sink_px, wrect.Width,
				std::max(0, cut_y - (clip.Y + pt.Y - d.WalkerH / 2 + wrect.Y + sink_px))));
			if (win.Is_Valid()) {
				Point2D const at(clip.X + pt.X - win.X, clip.Y + pt.Y + sink_px - win.Y);
				Draw_Shape(*LogicalSurface, *convert, d.WalkerBody.Shape, d.WalkerBody.Frame, at, win,
					ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD), nullptr, d.ZAdjust - 2, ZGRAD_90DEG, d.Brightness);
			}
		}
		Draw_Reactive_Water_FX(d.Pos, d.Env, d.ColdWater, t, sink_dur, d.Seed, d.Scale, now);
		Draw_Warhead_Elemental_FX(d, t, now);
		return;
	}

	if (!d.FastClearLatched && Map.In_Radar(d.At) && Map[d.At].Cell_Solid_Occupier() != nullptr) {
		d.FastClearLatched = true;
		d.FastClearStartT = std::max(0.0f, t);
	}
	VehicleDeathMath::HuskTimelineState const hs =
		VehicleDeathMath::Evaluate_Husk_Timeline(t, VDL::WALKER_COLLAPSE_S, d.FastClearLatched, d.FastClearStartT, d.Warhead);

	VehicleDeathMath::WalkerWaistTopplePose const pose =
		VehicleDeathMath::Evaluate_Walker_Waist_Topple(t, d.Seed, d.HasWalkerTurret || d.BarrelData != nullptr);

	if (hs.Visible && (d.WalkerBody.Shape != nullptr || d.Model.Walks)) {
		float ax = 0.0f, ay = 0.0f;
		Project(d.Center, ax, ay);
		float params[8] = {};
		params[0] = 0.70f + 0.55f * hs.CharFactor;
		params[1] = std::min(0.999f, CollapseMath::Hash01(d.Seed, 77u));
		params[2] = ax;
		params[3] = ay;
		bool tagged_fx = false;
		unsigned int const lucent = Dissolve_Fade_Flags(hs.DissolveFraction, tagged_fx);
		int const bright = Dissolve_Brightness(d.Brightness, hs.DissolveFraction);

		if (d.Model.Walks) {
			int const sunk = static_cast<int>(std::lround(hs.SinkFraction * 24.0f * d.Scale)) * 12;
			Coord at = d.Pos;
			at.Z -= sunk;
			Vehicle3D::Draw_Walker_Wreck(d.Model, t, at, Model_Look(d, bright, params[0], hs.DissolveFraction, sunk));
		}
		GpuSprite_Set_Damage((lucent == 0) ? params : nullptr);
		if (d.WalkerBody.Shape != nullptr) {
			Draw_Walker_Waist_Topple_Part(d, d.WalkerBody, *convert, pose, hs.SinkFraction, bright, lucent);
		}
		if (d.HasWalkerTurret && d.WalkerTurret.Shape != nullptr && !pose.TurretPopped) {
			Draw_Walker_Waist_Topple_Part(d, d.WalkerTurret, *convert, pose, hs.SinkFraction, bright, lucent);
		}
		SpriteFx_Clear(tagged_fx);
		GpuSprite_Set_Damage(nullptr);

		if (pose.OverloadGlow > 0.05f && Visible(d.Center)) {
			Coord torso = d.Center + Coord(0, 0, static_cast<int>(90.0f * d.Scale));
			float tx = 0.0f, ty = 0.0f;
			Project(torso, tx, ty);
			unsigned const step = static_cast<unsigned>(t * 18.0f);
			for (int a = 0; a < 3; a++) {
				if (CollapseMath::Hash01(d.Seed ^ step, 900u + a) < 0.35f) {
					continue;
				}
				float const a0 = CollapseMath::Hash01(d.Seed ^ step, 910u + a) * 6.283f;
				float const len = (9.0f + 10.0f * CollapseMath::Hash01(d.Seed ^ step, 920u + a)) * d.Scale;
				GpuCfxShape arc;
				arc.List = GPU_CFX_LIGHT;
				arc.Blend = GPU_CFX_SCREEN;
				arc.Kind = GPU_CFX_BEAM;
				arc.Seed = CollapseMath::Hash01(d.Seed ^ step, 930u + a);
				arc.Time = now;
				arc.R = 0.55f; arc.G = 0.88f; arc.B = 1.0f;
				arc.A = 0.82f * pose.OverloadGlow;
				arc.P[1] = 0.65f; arc.P[2] = 2.4f; arc.P[3] = 0.45f;
				float const z = Depth(torso, 18.0f);
				GpuCfx_Line(arc, tx + pose.ShakePx, ty, tx + pose.ShakePx + std::cos(a0) * len, ty + std::sin(a0) * len * 0.7f, 8.0f, 1.5f, z, z);
			}
			Glow_Burst(torso, 13.0f * d.Scale, 0.65f, 0.90f, 1.0f, 0.55f * pose.OverloadGlow, now, 16.0f);
		}
		if (pose.ImpactDustWindow) {
			Emit_Surface_Ring(d.Pos, 28.0f * d.Scale, 0.72f, 0.66f, 0.56f, 0.68f, 0.22f, now, 5.0f);
		}
	}

	// Popped sprite walker head/turret & voxel cannon barrel on MMCH / JUGG!
	if (pose.TurretPopped && pose.PostPopTimeS < 2.20f) {
		float const pt = pose.PostPopTimeS;
		float const ground_z = static_cast<float>(Map.Get_Height_GL(d.TurretStart));
		float z = 0.0f, t_hit = 0.0f;
		bool bounced = false;
		bool const air = VehicleDeathMath::Ballistic_Arc(static_cast<float>(d.TurretStart.Z), d.TurretVz, VDL::GRAVITY, pt, ground_z, VDL::TURRET_BOUNCE, z, t_hit, bounced);
		float const slide_t = bounced ? std::min(pt, t_hit + (pt - t_hit) * 0.4f) : pt;
		Coord tat(d.TurretStart.X + static_cast<int>(d.TurretVx * slide_t), d.TurretStart.Y + static_cast<int>(d.TurretVy * slide_t), static_cast<int>(std::max(z, ground_z)));
		if (Visible(tat)) {
			float const fade = std::clamp((pt - 1.75f) / 0.45f, 0.0f, 1.0f);
			unsigned int const lucent = Dissolve_Translucent_Flag(fade);
			int const bright = Dissolve_Brightness(d.Brightness, fade);
			if (d.HasWalkerTurret && d.WalkerTurret.Shape != nullptr) {
				Point2D tpt(0, 0);
				TacticalMap->Coord_To_Pixel(tat, tpt);
				Rect const tw = Intersect(TacticalRect, Rect(TacticalRect.X + tpt.X - 24, TacticalRect.Y + tpt.Y - 24, 48, 48));
				if (tw.Is_Valid()) {
					Point2D const at(TacticalRect.X + tpt.X - tw.X, TacticalRect.Y + tpt.Y - tw.Y);
					Draw_Shape(*LogicalSurface, *convert, d.WalkerTurret.Shape, d.WalkerTurret.Frame, at, tw,
						ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD | lucent), nullptr, d.ZAdjust - 3, ZGRAD_90DEG, bright);
				}
			}
			if (d.BarrelData != nullptr && d.BarrelData->VoxLib != nullptr && !d.BarrelData->VoxLib->Load_Failed()) {
				float const spin_t = air ? pt : t_hit;
				Matrix3D bmtx(true);
				bmtx.Rotate_Z(d.TurretWz * spin_t);
				bmtx.Rotate_Y(d.TurretWy * spin_t);
				bmtx.Rotate_X(d.TurretWx * spin_t);
				Draw_Voxel_At(d.BarrelData, -1, 0, bmtx, tat, TacticalRect, *convert, bright, true, d.Center, d.Seed + 47u, 1.25f, lucent);
			}
		}
	}

	Draw_Warhead_Elemental_FX(d, t, now);
	Draw_Scrap_Pieces(d, *convert, t, now);
	float const smoke_life = hs.Visible
		? (VDL::WALKER_COLLAPSE_S + VDL::HUSK_LINGER_S + VDL::HUSK_DISSOLVE_S * 0.75f)
		: std::max(1.5f, d.FastClearStartT + VDL::HUSK_FAST_CLEAR_S + 0.4f);
	Draw_Vehicle_Smoke_And_Scorch(d, t, now, smoke_life, hs.EmberGlow, hs.SmokeIntensity);
}

void Draw_Aircraft_Crashes(float now)
{
	if (_AircraftCrashes.empty()) {
		return;
	}
	float east = 1.0f, north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	for (size_t i = 0; i < _AircraftCrashes.size();) {
		AircraftCrash const & ac = _AircraftCrashes[i];
		float const t = Crash_Seconds(ac.StartFrame);
		if (t > 12.0f || !Options.VehicleDestruction) {
			_AircraftCrashes.erase(_AircraftCrashes.begin() + static_cast<std::ptrdiff_t>(i));
			continue;
		}
		if (Visible(ac.LastCoord)) {
			// Continuous GPU fire and thick black smoke ribbon trailing behind crashing spiral.
			for (int s = 0; s < 5; s++) {
				float const u = static_cast<float>(s) / 5.0f;
				Coord sc = ac.LastCoord;
				sc.X -= static_cast<int>(ac.FwdX * 36.0f * static_cast<float>(s));
				sc.Y -= static_cast<int>(ac.FwdY * 36.0f * static_cast<float>(s));
				sc.Z += static_cast<int>(18.0f * static_cast<float>(s));
				float sx = 0.0f, sy = 0.0f;
				Project(sc, sx, sy);
				sx += east * 8.0f * u;
				Puff(sx, sy, 6.0f + 13.0f * u, 0.56f * (1.0f - u), 0.16f + 0.08f * u, 0.15f + 0.08f * u, 0.14f + 0.08f * u,
					ac.Seed + 31u + static_cast<uint32_t>(s), u, now, Depth(sc, 14.0f));
			}
			Emit_Upright_Flame(ac.LastCoord, 8.5f, 18.0f, 1.0f, 0.90f, ac.Seed + 17u, now, 16.0f);
			Emit_Impact_Sparks(ac.LastCoord, ac.Seed + 23u, std::fmod(t, 0.35f), 0.35f, 4, 115.0f, false, now);
		}
		i++;
	}
}

void Draw_Live_Sinking_Pool(float now)
{
	if (_LiveSinks.empty()) {
		return;
	}
	for (size_t i = 0; i < _LiveSinks.size();) {
		LiveSinkEntry const & ls = _LiveSinks[i];
		float const t = Crash_Seconds(ls.StartFrame);
		float const tail_limit = ls.Ended
			? (static_cast<float>(ls.EndedFrame - ls.StartFrame) / static_cast<float>(TICKS_PER_SECOND) + VDL::OIL_SLICK_LIFE_S)
			: (ls.SinkDuration + VDL::OIL_SLICK_LIFE_S + 2.0f);
		if (t < -1.0f || t > tail_limit || !Options.VehicleDestruction) {
			_LiveSinks.erase(_LiveSinks.begin() + static_cast<std::ptrdiff_t>(i));
			continue;
		}
		// Once deleted cleanly by UnitClass::AI, CollapseFX continues drawing trailing bubbles/oil/floes here.
		if (ls.Ended && Visible(ls.Center)) {
			Draw_Reactive_Water_FX(ls.Pos, ls.Env, ls.ColdWater, t, ls.SinkDuration, ls.Seed, ls.Scale, now);
		}
		i++;
	}
}

void Draw_Vehicles(void)
{
	if (_VehicleDeaths.empty() && _AircraftCrashes.empty() && _LiveSinks.empty()) {
		return;
	}
	for (size_t i = 0; i < _VehicleDeaths.size();) {
		VehicleDeath const & d = _VehicleDeaths[i];
		float const t = Vehicle_Seconds(d);
		if (t < -1.0f || t > d.TotalLife || !Options.VehicleDestruction) {
			_VehicleDeaths.erase(_VehicleDeaths.begin() + static_cast<std::ptrdiff_t>(i));
			continue;
		}
		i++;
	}
	if (!GpuSprite_Skip_Cpu || !GpuCfx_Recording() || TacticalMap == nullptr || LogicalSurface == nullptr) {
		return;
	}
	float const now = Clock();
	for (VehicleDeath const & d : _VehicleDeaths) {
		if (!Visible(d.Center)) {
			continue;
		}
		float const t = std::max(0.0f, Vehicle_Seconds(d));
		if (d.IsVoxel || d.BypassChassis) {
			Draw_Voxel_Death(d, t, now);
		} else {
			Draw_Walker_Death(d, t, now);
		}
	}
	Draw_Aircraft_Crashes(now);
	Draw_Live_Sinking_Pool(now);
}

}


namespace
{

VehicleDeathMath::WarheadEffect Classify_Warhead_Ptr(WarheadTypeClass const * warhead, TechnoClass const * source = nullptr)
{
	VehicleDeathMath::WarheadProfile wp;
	if (warhead != nullptr) {
		wp.IniName = warhead->IniName;
		wp.IsFire = warhead->IsFire;
		wp.IsEMEffect = warhead->IsEMEffect;
		wp.IsSparky = warhead->IsSparky;
		wp.IsConventional = warhead->IsConventional;
		wp.IsTiberiumDestroyer = warhead->IsTiberiumDestroyer;
		wp.IsVeinhole = warhead->IsVeinhole;
	}
	if (source != nullptr) {
		for (int slot = 0; slot <= 1; slot++) {
			WeaponDataStruct const * wd = source->Get_Class_Weapon_Data(slot);
			if (wd != nullptr && wd->Weapon != nullptr
				&& (warhead == nullptr || wd->Weapon->WarheadPtr == warhead)
				&& (wd->Weapon->IsLaser || wd->Weapon->IsBigLaser || wd->Weapon->IsElectric || wd->Weapon->IsRailgun)) {
				wp.FromEnergyWeapon = true;
				break;
			}
		}
	}
	return VehicleDeathMath::Classify_Warhead(wp);
}

void Populate_Unit_Scrap(VehicleDeath & d, UnitTypeClass const & type, int max_count)
{
	VoxelAnimTypeClass const * piece_type = Find_Scrap_Type("PIECE");
	VoxelAnimTypeClass const * tire_type = Find_Scrap_Type("TIRE");
	bool const wheeled = (d.Archetype == VehicleDeathMath::UnitArchetype::LightWheeled);
	int const desired = std::min(MAX_SCRAP, std::max(2, max_count));
	for (int s = 0; s < desired; s++) {
		bool const want_tire = wheeled ? (s < 2 && tire_type != nullptr)
			: (s == 1 && tire_type != nullptr && type.MaxDebris >= 4 && CollapseMath::Hash01(d.Seed, 80u) > 0.45f);
		VoxelAnimTypeClass const * vt = want_tire ? tire_type : (piece_type != nullptr ? piece_type : tire_type);
		if (vt == nullptr) {
			break;
		}
		ScrapPiece & sp = d.Scrap[d.ScrapCount++];
		sp.Type = vt;
		sp.Data = &vt->Voxel;
		sp.Layer = vt->VoxelIndex;
		sp.Start = d.Center + Coord(0, 0, 48);
		float const ang = (6.2831853f * static_cast<float>(s) / static_cast<float>(desired)) + (CollapseMath::Hash01(d.Seed, 110u + s) - 0.5f) * 1.1f;
		float const spd = (VDL::SCRAP_VXY_MIN + (VDL::SCRAP_VXY_MAX - VDL::SCRAP_VXY_MIN) * CollapseMath::Hash01(d.Seed, 120u + s)) * d.Scale;
		sp.Vx = std::cos(ang) * spd + d.FwdX * d.ForwardSpeedLep * 0.28f;
		sp.Vy = std::sin(ang) * spd + d.FwdY * d.ForwardSpeedLep * 0.28f;
		sp.Vz = (VDL::SCRAP_VZ_MIN + (VDL::SCRAP_VZ_MAX - VDL::SCRAP_VZ_MIN) * CollapseMath::Hash01(d.Seed, 130u + s)) * d.Scale;
		sp.Wx = (CollapseMath::Hash01(d.Seed, 140u + s) * 2.0f - 1.0f) * 11.0f;
		sp.Wy = (CollapseMath::Hash01(d.Seed, 150u + s) * 2.0f - 1.0f) * 11.0f;
		sp.Wz = (CollapseMath::Hash01(d.Seed, 160u + s) * 2.0f - 1.0f) * 10.0f;
		sp.LaunchDelay = 0.0f;
	}
}

LiveSinkEntry * Find_Live_Sink(int unit_id)
{
	for (LiveSinkEntry & ls : _LiveSinks) {
		if (ls.UnitId == unit_id) {
			return &ls;
		}
	}
	return nullptr;
}

LiveSinkEntry & Upsert_Live_Sink(UnitClass const & unit)
{
	if (LiveSinkEntry * existing = Find_Live_Sink(unit.ID)) {
		existing->Pos = unit.Render_Coord();
		existing->Center = unit.Center_Coord();
		existing->At = unit.PositionCoord.As_Cell();
		return *existing;
	}
	if (static_cast<int>(_LiveSinks.size()) >= VDL::MAX_LIVE_SINKS) {
		_LiveSinks.erase(_LiveSinks.begin());
	}
	LiveSinkEntry ls;
	ls.UnitId = unit.ID;
	ls.StartFrame = Frame;
	ls.Seed = static_cast<uint32_t>(unit.ID) * 2654435761u ^ static_cast<uint32_t>(Frame) * 0x9E3779B1u;
	ls.Pos = unit.Render_Coord();
	ls.Center = unit.Center_Coord();
	ls.At = unit.PositionCoord.As_Cell();
	ls.Env = Query_Death_Environment(unit.PositionCoord, unit.IsOnBridge, unit.HeightAGL, ls.ColdWater);
	if (ls.Env == DeathEnvironment::SolidLand) {
		ls.Env = DeathEnvironment::DeepWater;
	}
	ls.Scale = (unit.Class != nullptr && unit.Class->IsCoreDefender) ? 1.45f : 1.0f;
	ls.SinkDuration = (ls.Env == DeathEnvironment::MutatedSwamp) ? 2.60f : VDL::LIVE_SINK_ANIM_S;
	_LiveSinks.push_back(ls);
	return _LiveSinks.back();
}

// Where a hovering craft that has lost its cushion comes to lie (Draw_Voxel_Death).
void Hover_Way_Down(VehicleDeath & d, UnitClass const & unit)
{
	int const STEPS = 8;
	int const STEP_MOST = 40;		// Leptons of height from one step to the next: more is a cliff, and it stops before that.
	d.OnDeck = unit.IsOnBridge;
	d.HoverHeight = std::max(static_cast<int>(unit.HeightAGL), 0);
	d.HullMatrix.Make_Identity();		// Level: the slope is added as it comes down, as it was drawn (Hover_Hull in unit.cpp).
	d.HullMatrix.Rotate_Z(static_cast<float>(VoxelFacing::Exact_Radian(unit.PrimaryFacing.Current())));
	if (d.OnDeck) {
		return;
	}
	VehicleDeathMath::HoverFailurePose const end =
		VehicleDeathMath::Evaluate_Hover_Failure(60.0f, d.Seed, d.MovingAtDeath, d.SpeedNorm, static_cast<float>(d.HoverHeight));
	int height = Map.Get_Height_GL(d.Pos);
	Coord rest = d.Pos;
	d.SkidShare = 0.0f;
	for (int step = 1; step <= STEPS; step++) {
		float const share = static_cast<float>(step) / static_cast<float>(STEPS);
		Coord at = d.Pos;
		at.X += static_cast<int>((d.FwdX * end.SkidX - d.FwdY * end.SkidY) * share);
		at.Y += static_cast<int>((d.FwdY * end.SkidX + d.FwdX * end.SkidY) * share);
		if (!Map.Is_Valid(at.As_Cell())) {
			break;
		}
		int const next = Map.Get_Height_GL(at);
		if (std::abs(next - height) > STEP_MOST) {
			break;
		}
		height = next;
		rest = at;
		d.SkidShare = share;
	}
	Coord const east(HoverTilt::PROBE, 0, 0);
	Coord const south(0, HoverTilt::PROBE, 0);
	d.RestSlope = HoverTilt::Of_Ground(Map.Get_Height_GL(rest + east) - Map.Get_Height_GL(rest - east), Map.Get_Height_GL(rest + south) - Map.Get_Height_GL(rest - south));
}

/*
 * A deployed machine that is drawn as its 3D model (vehicle3d.h) breaks as the machine does, not as a structure: false for all others.
 * With vehicle destruction off it is simply gone, as a machine is.
 */
bool Break_Deployed(BuildingClass const & building)
{
	if (!Vehicle3D::Stands_In(building)) {
		return false;
	}
	if (!Options.VehicleDestruction || !Visible(building.Center_Coord())) {
		return true;
	}
	VehicleDeath d;
	d.StartFrame = Frame;
	d.Pos = building.PositionCoord;
	d.Center = building.Center_Coord();
	d.At = building.PositionCoord.As_Cell();
	d.Scheme = (building.House != nullptr) ? building.House->Scheme : -1;
	d.Seed = static_cast<uint32_t>(building.ID) * 2654435761u ^ static_cast<uint32_t>(Frame) * 0x5BD1E995u;
	d.IsVoxel = true;
	d.Brightness = building.TechnoClass::Apparent_Brightness(
		Map[d.At].Display_Object_Brightness() + (Map[d.At].IsOvershadowed ? -500 : 0) + Rule->ExtraUnitLight);

	double const heading = VoxelFacing::Exact_Radian(DirType(building.Class->Deploy_Facing()));
	d.FwdX = static_cast<float>(std::cos(heading));
	d.FwdY = static_cast<float>(-std::sin(heading));
	d.HullMatrix.Make_Identity();
	d.HullMatrix.Rotate_Z(static_cast<float>(heading));
	if (!Vehicle3D::Take_Wreck(building, d.HullMatrix, d.Model)) {
		return true;
	}

	if (building.Class->IsTickTank && d.Model.Turret != 0u) {
		// Its turret comes off as that of the driving one. The model's nodes stand as they were aimed, so the turret's frame is the hull's.
		d.HasTurret = true;
		d.Detachment.HasTurretPop = true;
		d.Model.TurretFrame = GpuMeshPose::Mat34::Identity();
		float const tang = CollapseMath::Hash01(d.Seed, 31u) * 6.2831853f;
		float const tspd = VDL::TURRET_VXY_MIN + (VDL::TURRET_VXY_MAX - VDL::TURRET_VXY_MIN) * CollapseMath::Hash01(d.Seed, 32u);
		d.TurretStart = d.Pos + Coord(0, 0, 72);
		d.TurretVx = std::cos(tang) * tspd;
		d.TurretVy = std::sin(tang) * tspd;
		d.TurretVz = VDL::TURRET_VZ_MIN + (VDL::TURRET_VZ_MAX - VDL::TURRET_VZ_MIN) * CollapseMath::Hash01(d.Seed, 33u);
		d.TurretWx = (CollapseMath::Hash01(d.Seed, 34u) * 2.0f - 1.0f) * 6.5f;
		d.TurretWy = (CollapseMath::Hash01(d.Seed, 35u) * 2.0f - 1.0f) * 6.5f;
		d.TurretWz = (CollapseMath::Hash01(d.Seed, 36u) * 2.0f - 1.0f) * 5.0f;
	}

	UnitTypeClass const & type = *building.Class->UndeploysInto;
	if (type.IsVoxel && type.Voxel.VoxLib != nullptr && !type.Voxel.VoxLib->Load_Failed()) {
		d.HullData = &type.Voxel;		// Should the 3D models be switched off while the wreck lies there.
	}
	Populate_Unit_Scrap(d, type, type.MaxDebris > 0 ? std::min(3, type.MaxDebris) : 2);
	d.TotalLife = 1.05f + VDL::HUSK_LINGER_S + VDL::HUSK_DISSOLVE_S + 0.85f;

	if (static_cast<int>(_VehicleDeaths.size()) >= VDL::MAX_DEATHS) {
		_VehicleDeaths.erase(_VehicleDeaths.begin());
	}
	Ambience::On_Vehicle_Death(d.Center, static_cast<int>(d.Archetype), static_cast<int>(d.Env), static_cast<int>(d.Warhead), d.Detachment.HasTurretPop);
	_VehicleDeaths.push_back(std::move(d));
	return true;
}

}


void CollapseFX::Unit_Removed(UnitClass const & unit, WarheadTypeClass const * warhead, TechnoClass const * source)
{
	if (!Options.VehicleDestruction || !GpuSprite_Skip_Cpu || TacticalMap == nullptr || unit.Class == nullptr || unit.IsInLimbo) {
		return;
	}
	UnitTypeClass const & type = *unit.Class;
	if (type.IsInvisible || type.IsSmallVisceroid || type.IsLargeVisceroid || type.IsJellyfish || type.IsLimpetDrone || type.HabitatTerms.IsLocked) {
		return;
	}
	Coord const center = unit.Center_Coord();
	if (!Visible(center)) {
		return;
	}
	if (MainWindow && !Debug_Map && const_cast<UnitClass &>(unit).Visual_Character() == VISUAL_HIDDEN) {
		return;
	}

	// If unit died while already mid-live-sink, finish its live sink cleanly instead of double-spawning a solid wreck.
	if (unit.IsSinking) {
		Unit_Sinking_Ended(unit);
	}

	VehicleDeath d;
	d.StartFrame = Frame;
	d.Pos = unit.Render_Coord();
	// One that rolled round instead of turning on the spot is wrecked where it is seen (driveturn.h).
	unsigned short veer_16 = 0;
	unsigned short turret_veer_16 = 0;
	RenderInterp::Rolled_Aside(&unit, d.Pos, veer_16, &turret_veer_16);
	double const veer = double(static_cast<short>(veer_16)) * 3.14159265358979323846 / 32768.0;		// Clockwise.
	double const turret_veer = double(static_cast<short>(turret_veer_16)) * 3.14159265358979323846 / 32768.0;
	d.Center = center + (d.Pos - unit.Render_Coord());
	d.At = unit.PositionCoord.As_Cell();
	d.Scheme = (unit.House != nullptr) ? unit.House->Scheme : -1;
	d.Seed = static_cast<uint32_t>(unit.ID) * 2654435761u ^ static_cast<uint32_t>(Frame) * 0x5BD1E995u;
	d.IsVoxel = type.IsVoxel;
	d.Warhead = Classify_Warhead_Ptr(warhead, source);
	d.EmBlast = (d.Warhead == WarheadEffect::EMP || d.Warhead == WarheadEffect::ThermalEnergy || d.Warhead == WarheadEffect::Sonic);
	d.Scale = type.IsCoreDefender ? 1.45f : 1.0f;
	if (Rule != nullptr && Rule->IsExplosiveHarvester && (Scen == nullptr || !Scen->Special.IsHarvesterImmune)
		&& unit.Storage.Get_Total_Amount() > 0) {
		int blue_amt = 0;
		for (int s = 0; s < Tiberiums.Count(); ++s) {
			if (Is_Blue_Tiberium_Type(Tiberiums[s])) {
				blue_amt += std::max(0, unit.Storage.Get_Amount(s));
			}
		}
		if (blue_amt > 0) {
			int const cap = std::max({ 1, type.Capacity, blue_amt });
			d.BlueTibLoad = std::clamp(static_cast<float>(blue_amt) / static_cast<float>(cap), 0.0f, 1.0f);
			d.EmBlast = true;
		}
	}
	d.Env = Query_Death_Environment(unit.PositionCoord, unit.IsOnBridge, unit.HeightAGL, d.ColdWater);
	d.IsWater = (d.Env != DeathEnvironment::SolidLand);

	// Snapshot motion vector and heading (read-only).
	d.MovingAtDeath = (unit.Locomotion != nullptr && unit.Locomotion->Is_Moving());
	int const app_spd = (unit.Locomotion != nullptr) ? unit.Locomotion->Apparent_Speed() : 0;
	double const heading_rad = unit.PrimaryFacing.Current().As_Radian() - veer;
	float const rev_sign = unit.IsReverseDriving ? -1.0f : 1.0f;
	d.FwdX = static_cast<float>(std::cos(heading_rad)) * rev_sign;
	d.FwdY = static_cast<float>(-std::sin(heading_rad)) * rev_sign;
	d.ForwardSpeedLep = static_cast<float>(std::max(0, app_spd));
	d.SpeedNorm = (app_spd > 0) ? std::clamp(static_cast<float>(app_spd) / 14.0f, 0.15f, 1.5f) : (d.MovingAtDeath ? 0.65f : 0.0f);

	CellClass const & cellptr = Map[unit.PositionCoord.As_Cell()];
	int bright = 0;
	if (((!unit.IsOnBridge && unit.HeightAGL >= BRIDGE_LEPTON_HEIGHT) || (unit.IsOnBridge && unit.HeightAGL >= 0))
		&& (cellptr.IsUnderBridge && ((cellptr.IsBridgeEastWest && cellptr.Adjacent_Cell(FACING_N).IsUnderBridge)
			|| (!cellptr.IsBridgeEastWest && cellptr.Adjacent_Cell(FACING_W).IsUnderBridge)))) {
		bright = Map[d.At].Display_Object_Brightness() + (4 * (IonStormClass::Is_Ion_Storm_Active() ? Scen->IonLevelLight : Scen->LevelLight));
	} else {
		bright = Map[d.At].Display_Object_Brightness() + (Map[d.At].IsOvershadowed ? -500 : 0);
	}
	bright += Rule->ExtraUnitLight;
	d.Brightness = unit.Apparent_Brightness(bright);

	bool shown = false;		// It has the turn below already.
	if (unit.Locomotion != nullptr) {
		d.HullMatrix = unit.Locomotion->Draw_Matrix(nullptr);
		shown = Vehicle3D::Shown_Hull(unit, d.HullMatrix);
	} else {
		d.HullMatrix.Make_Identity();
		d.HullMatrix.Rotate_Z(unit.PrimaryFacing.Current().As_Radian32());
	}
	if (veer != 0.0 && !shown) {
		d.HullMatrix.Rotate_Z(static_cast<float>(-veer));
	}

	bool const has_ifv_tur = (type.IsGunner && unit.TurretIndex > 0 && unit.TurretIndex < 8 && Ifv_Turret_Voxel(unit.TurretIndex) != nullptr);
	bool const has_vox_tur = (type.AuxVoxel.VoxLib != nullptr && !type.AuxVoxel.VoxLib->Load_Failed());
	bool const has_vox_brl = (type.AuxVoxel2.VoxLib != nullptr && type.AuxVoxel2.MotLib != nullptr && !type.AuxVoxel2.VoxLib->Load_Failed());

	VehicleDeathMath::UnitProfile up;
	up.IniName = type.IniName;
	up.IsVoxel = type.IsVoxel;
	up.HasVoxelTurret = type.IsVoxel && (has_vox_tur || has_ifv_tur);
	up.HasShapeTurret = !type.IsVoxel && type.IsTurretEquipped;
	up.HasIfvTurret = has_ifv_tur;
	up.HasTurretFlag = type.IsTurretEquipped;
	up.HasVoxelBarrel = has_vox_brl;
	up.IsSubterranean = (type.Locomotor == CLSID_TunnelLocomotion);
	up.IsHover = (type.Speed == SPEED_HOVER || type.Locomotor == CLSID_HoverLocomotion);
	up.IsMech = (type.Locomotor == CLSID_MechLocomotion || type.Speed == SPEED_FOOT);
	up.IsWheeled = (type.Speed == SPEED_WHEEL || Is_Wheeled_Locomotion(type.Locomotor) || type.Locomotor == CLSID_DriveLocomotion);
	up.IsTracked = (type.Speed == SPEED_TRACK);
	up.IsHarvester = type.IsToHarvest || type.IsToVeinHarvest;
	up.IsMCV = (type.DeploysInto != nullptr);
	up.SpeedVal = static_cast<int>(type.MaxSpeed);
	up.Cost = type.Cost;
	up.Strength = type.MaxStrength;
	up.IsMoving = d.MovingAtDeath;
	up.ForwardSpeed = d.ForwardSpeedLep;
	up.IsReverse = unit.IsReverseDriving;

	d.Archetype = VehicleDeathMath::Classify_Archetype(up);
	d.Detachment = VehicleDeathMath::Evaluate_Turret_Detachment(up, d.Archetype);
	if (d.Archetype == UnitArchetype::Hovercraft) {
		Hover_Way_Down(d, unit);
	}

	// 1. SAPC instant subterranean explosion OR light-vehicle ThermalEnergy vaporization.
	if (VehicleDeathMath::Should_Bypass_Husk(type.IniName) || VehicleDeathMath::Should_Vaporize_Husk(d.Archetype, d.Warhead)) {
		d.BypassChassis = true;
		d.TotalLife = 1.75f;
		Populate_Unit_Scrap(d, type, 3);
		if (static_cast<int>(_VehicleDeaths.size()) >= VDL::MAX_DEATHS) {
			_VehicleDeaths.erase(_VehicleDeaths.begin());
		}
		_VehicleDeaths.push_back(std::move(d));
		return;
	}

	if (type.IsVoxel) {
		if (_stricmp(type.IniName, "APC") == 0 && d.IsWater) {
			d.HullData = &type.AuxVoxel;
		} else {
			d.HullData = &type.Voxel;
		}
		bool const has_hull_vox = d.HullData != nullptr && d.HullData->VoxLib != nullptr && !d.HullData->VoxLib->Load_Failed();
		if (!has_hull_vox) {
			d.HullData = nullptr;
		}
		int const live_frames = (has_hull_vox && d.HullData->MotLib != nullptr && !d.HullData->MotLib->Load_Failed())
			? d.HullData->MotLib->Get_Frame_Count() : 0;
		int const mot_frames = VoxMeta::Resolve_Hva_Frames(live_frames, VoxMeta::Global().Find(type.Graphic_Name()));
		if (mot_frames > 0) {
			d.HullFrame = ReverseMove::Walk_Frame(unit.TotalFramesWalked, 2 * mot_frames) / 2;
		}

		// Snapshot HMEC multi-layer hierarchy roles from live voxel or .TSM nodes.
		if (d.Archetype == UnitArchetype::VoxelMech) {
			if (has_hull_vox) {
				VoxelLibrary * voxlib = d.HullData->VoxLib;
				MotionLibrary * motlib = d.HullData->MotLib;
				unsigned const lcount = std::min(static_cast<unsigned>(MAX_HMEC_LAYERS), voxlib->Get_Layer_Count());
				int const mf = (motlib != nullptr && motlib->Get_Frame_Count() > 0) ? (d.HullFrame % motlib->Get_Frame_Count()) : 0;
				d.HmecLayerCount = static_cast<int>(lcount);
				for (unsigned l = 0; l < lcount; l++) {
					VoxelLibrary::LayerInfoStruct const & li = voxlib->Get_Layer_Info(static_cast<int>(l), 0);
					Matrix3D const hmtx = (motlib != nullptr) ? motlib->Get_Layer_Matrix(l, mf) : Matrix3D(true);
					Vector3 const center_l = hmtx * voxlib->Get_Bounding_Box_Center(static_cast<int>(l), 0);
					float const hx = std::fabs(li.BoxCorner[VOXEL_BOUNDS_TFR].X - li.BoxCorner[VOXEL_BOUNDS_BBL].X) * 0.5f;
					float const hy = std::fabs(li.BoxCorner[VOXEL_BOUNDS_TFR].Y - li.BoxCorner[VOXEL_BOUNDS_BBL].Y) * 0.5f;
					float const hz = std::fabs(li.BoxCorner[VOXEL_BOUNDS_TFR].Z - li.BoxCorner[VOXEL_BOUNDS_BBL].Z) * 0.5f;
					d.HmecLayers[l].HvaMatrix = hmtx;
					d.HmecLayers[l].Pivot = center_l;
					d.HmecLayers[l].Role = VehicleDeathMath::Classify_Hmec_Layer(center_l.X, center_l.Y, center_l.Z, hx, hy, hz);
				}
			} else {
				int node_count = 0;
				int parents[GpuMeshPose::RIG_NODES_MAX] = {};
				float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
				char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
				if (GpuMesh_Node_List(type.Graphic_Name(), node_count, parents, pivots, names) && node_count > 0) {
					float lo[3] = { -10.0f, -10.0f, -10.0f };
					float hi[3] = { 10.0f, 10.0f, 10.0f };
					GpuMesh_Bounds(type.Graphic_Name(), lo, hi);
					float const hx = std::fabs(hi[0] - lo[0]) * 0.5f;
					float const hy = std::fabs(hi[1] - lo[1]) * 0.5f;
					float const hz = std::fabs(hi[2] - lo[2]) * 0.5f;
					int const lcount = std::min(static_cast<int>(MAX_HMEC_LAYERS), node_count);
					d.HmecLayerCount = lcount;
					for (int l = 0; l < lcount; ++l) {
						d.HmecLayers[l].HvaMatrix = Matrix3D(true);
						d.HmecLayers[l].Pivot = Vector3(pivots[l][0], pivots[l][1], pivots[l][2]);
						d.HmecLayers[l].Role = VehicleDeathMath::Classify_Hmec_Layer(pivots[l][0], pivots[l][1], pivots[l][2], hx, hy, hz);
					}
				}
			}
		}

		VoxelDataStruct const * turret_vox = nullptr;
		if (type.IsTurretEquipped || d.Detachment.HasTurretPop) {
			if (type.IsGunner && unit.TurretIndex > 0 && unit.TurretIndex < 8) {
				turret_vox = Ifv_Turret_Voxel(unit.TurretIndex);
			}
			if (turret_vox == nullptr && has_vox_tur) {
				turret_vox = &type.AuxVoxel;
			}
		}
		if (turret_vox != nullptr) {
			d.HasTurret = true;
			d.TurretData = turret_vox;
			d.TurretOffX = static_cast<float>(type.TurretOffset) / 8.0f;
			d.TurretYawRad = VoxelFacing::Turret_Relative(&unit) + static_cast<float>(veer - turret_veer);
			d.BarrelPitchRad = unit.BarrelPitch.Current().As_Radian32();
			if (has_vox_brl) {
				d.BarrelData = &type.AuxVoxel2;
				TPoint3D<int> const & root = type.BarrelOffset;
				if (root.X != 0 || root.Y != 0 || root.Z != 0) {
					d.BarrelOff = Vector3(root.X / 8.0f, root.Y / 8.0f, root.Z / 8.0f);
				} else if (unit.Get_Class_Weapon_Data(0) != nullptr) {
					d.BarrelOff = Vector3(unit.Get_Class_Weapon_Data(0)->FireFLH.X / 8.0f, 0.0f, unit.Get_Class_Weapon_Data(0)->FireFLH.Z / 8.0f);
				}
			}
			float const tang = CollapseMath::Hash01(d.Seed, 31u) * 6.2831853f;
			float const tspd = VDL::TURRET_VXY_MIN + (VDL::TURRET_VXY_MAX - VDL::TURRET_VXY_MIN) * CollapseMath::Hash01(d.Seed, 32u);
			d.TurretStart = d.Center + Coord(0, 0, 72);
			d.TurretVx = std::cos(tang) * tspd + d.FwdX * d.ForwardSpeedLep * 0.25f;
			d.TurretVy = std::sin(tang) * tspd + d.FwdY * d.ForwardSpeedLep * 0.25f;
			d.TurretVz = VDL::TURRET_VZ_MIN + (VDL::TURRET_VZ_MAX - VDL::TURRET_VZ_MIN) * CollapseMath::Hash01(d.Seed, 33u);
			d.TurretWx = (CollapseMath::Hash01(d.Seed, 34u) * 2.0f - 1.0f) * 6.5f;
			d.TurretWy = (CollapseMath::Hash01(d.Seed, 35u) * 2.0f - 1.0f) * 6.5f;
			d.TurretWz = (CollapseMath::Hash01(d.Seed, 36u) * 2.0f - 1.0f) * 5.0f;
		}
		Vehicle3D::Take_Wreck(unit, d.HullMatrix, d.Pos, d.HasTurret, d.TurretOffX, d.TurretYawRad, d.IsWater, d.Model);
		if (!has_hull_vox && d.Model.Name[0] == '\0') {
			return;
		}
	} else if (!Vehicle3D::Take_Walker_Wreck(unit, d.Pos, (CollapseMath::Hash01(d.Seed, 81u) < 0.5f) ? -1.0f : 1.0f,
		CollapseMath::Hash01(d.Seed, 85u), CollapseMath::Hash01(d.Seed, 82u), d.Model)) {
		// The old picture, for a walker without a model.
		ShapeSet const * shape = static_cast<ShapeSet const *>(unit.Get_Image_Data());
		if (shape == nullptr || shape->Get_Count() <= 0) {
			return;
		}
		int facing = (type.Facings == FACING_COUNT) ? Facing_Add(unit.PrimaryFacing.Current().Round_To_8(), FACING_45) : 0;
		int frame = 0;
		if (unit.Locomotion != nullptr && unit.Locomotion->Is_Moving() && type.WalkFrames > 0) {
			int const walk = ReverseMove::Walk_Frame(unit.TotalFramesWalked, type.WalkFrames);
			frame = type.StartWalkFrame + facing * type.WalkFrames + walk;
		} else if (unit.FiringSyncDelay >= 0) {
			frame = type.StartFiringFrame + unit.FiringSyncDelay / 2 + facing * type.FiringFrames;
		} else if (type.StandingFrames == 0) {
			frame = type.StartWalkFrame + facing * type.WalkFrames;
		} else {
			frame = type.StartStandFrame + facing * type.StandingFrames;
		}
		d.WalkerBody.Shape = shape;
		d.WalkerBody.Frame = std::clamp(frame, 0, shape->Get_Count() - 1);
		d.WalkerBody.Light = d.Brightness;
		d.WalkerBody.Drawer = DRAWER_OBJECT;
		d.WalkerBody.Wreck = true;
		if (!Read_Profile(d.WalkerBody)) {
			return;
		}
		d.WalkerTop = d.WalkerBody.Top;
		d.WalkerBottom = -1;
		for (short const base : d.WalkerBody.Base) {
			d.WalkerBottom = std::max(d.WalkerBottom, static_cast<int>(base));
		}
		d.WalkerRect = shape->Get_Rect(d.WalkerBody.Frame);
		d.WalkerW = shape->Get_Width();
		d.WalkerH = shape->Get_Height();
		d.ZAdjust = unit.Get_Z_Adjust();

		if (type.IsTurretEquipped || d.Detachment.HasTurretPop) {
			Dir32 const tdir = unit.SecondaryFacing.Current().As_Dir32();
			int const tframe = static_cast<int>((tdir + 4) % 32U) + 8 * type.WalkFrames;
			if (tframe >= 0 && tframe < shape->Get_Count()) {
				d.WalkerTurret.Shape = shape;
				d.WalkerTurret.Frame = tframe;
				d.WalkerTurret.Light = d.Brightness;
				d.WalkerTurret.Drawer = DRAWER_OBJECT;
				d.WalkerTurret.Wreck = true;
				d.HasWalkerTurret = Read_Profile(d.WalkerTurret);
			}
		}
		if (has_vox_brl || d.HasWalkerTurret) {
			if (has_vox_brl) {
				d.BarrelData = &type.AuxVoxel2;
			}
			float const ang = CollapseMath::Hash01(d.Seed, 51u) * 6.2831853f;
			float const spd = VDL::TURRET_VXY_MIN + 40.0f * CollapseMath::Hash01(d.Seed, 52u);
			d.TurretStart = d.Center + Coord(0, 0, static_cast<int>(90.0f * d.Scale));
			d.TurretVx = std::cos(ang) * spd;
			d.TurretVy = std::sin(ang) * spd;
			d.TurretVz = 220.0f;
			d.TurretWx = 6.0f;
			d.TurretWy = -7.0f;
			d.TurretWz = 4.5f;
		}
	}

	// Scrap bursts (turretless heavy multi-chunk hull blowout gets up to 4 delayed chunks!).
	if (!d.IsWater) {
		int const desired = (d.Detachment.UseHullBlowout || d.BlueTibLoad > 0.01f)
			? MAX_SCRAP
			: (type.MaxDebris > 0 ? std::min(3, type.MaxDebris) : 2);
		Populate_Unit_Scrap(d, type, desired);
		if (d.BlueTibLoad > 0.01f) {
			float const spd_boost = 1.15f + 0.40f * d.BlueTibLoad;
			for (int s = 0; s < d.ScrapCount; s++) {
				d.Scrap[s].Vx *= spd_boost;
				d.Scrap[s].Vy *= spd_boost;
				d.Scrap[s].Vz *= spd_boost;
				d.Scrap[s].LaunchDelay = 0.03f * static_cast<float>(s);
			}
		} else if (d.Detachment.UseHullBlowout) {
			float const cook_s = VDL::COOKOFF_MIN_S + (VDL::COOKOFF_MAX_S - VDL::COOKOFF_MIN_S) * VehicleDeathMath::Hash01(d.Seed, 41u);
			for (int s = 0; s < d.ScrapCount; s++) {
				d.Scrap[s].LaunchDelay = cook_s + 0.04f * static_cast<float>(s);
			}
		}
	}

	if (d.Env == DeathEnvironment::SolidLand) {
		float const base_settle = (d.Archetype == UnitArchetype::SpriteWalker) ? VDL::WALKER_COLLAPSE_S : 1.05f;
		d.TotalLife = base_settle + VDL::HUSK_LINGER_S + VDL::HUSK_DISSOLVE_S + 0.85f;
	} else if (d.Env == DeathEnvironment::ShallowShore) {
		d.TotalLife = VDL::SHORE_LINGER_S + VDL::HUSK_DISSOLVE_S + 0.80f;
	} else {
		d.TotalLife = 2.60f + VDL::WATER_BUBBLE_TAIL_S + 0.50f;
	}

	if (static_cast<int>(_VehicleDeaths.size()) >= VDL::MAX_DEATHS) {
		_VehicleDeaths.erase(_VehicleDeaths.begin());
	}
	Ambience::On_Vehicle_Death(d.Center, static_cast<int>(d.Archetype), static_cast<int>(d.Env), static_cast<int>(d.Warhead),
		d.Detachment.HasTurretPop && !d.Model.Walks);		// Its model falls in one piece.
	_VehicleDeaths.push_back(std::move(d));
}


void CollapseFX::Aircraft_Crashing(AircraftClass const & aircraft, WarheadTypeClass const * warhead, TechnoClass const * source)
{
	if (!Options.VehicleDestruction || !GpuSprite_Skip_Cpu || TacticalMap == nullptr || aircraft.Class == nullptr) {
		return;
	}
	for (AircraftCrash & ac : _AircraftCrashes) {
		if (ac.UnitId == aircraft.ID) {
			ac.StartFrame = Frame;
			ac.LastCoord = aircraft.PositionCoord;
			return;
		}
	}
	if (static_cast<int>(_AircraftCrashes.size()) >= VDL::MAX_AIRCRAFT_CRASHES) {
		_AircraftCrashes.erase(_AircraftCrashes.begin());
	}
	AircraftCrash ac;
	ac.UnitId = aircraft.ID;
	ac.StartFrame = Frame;
	ac.Seed = static_cast<uint32_t>(aircraft.ID) * 2654435761u ^ static_cast<uint32_t>(Frame) * 0x5BD1E995u;
	ac.Scheme = (aircraft.House != nullptr) ? aircraft.House->Scheme : -1;
	ac.IsRotorcraft = aircraft.Class->IsRotorEquipped;
	ac.Warhead = Classify_Warhead_Ptr(warhead, source);
	ac.LastCoord = aircraft.PositionCoord;
	double const heading = aircraft.PrimaryFacing.Current().As_Radian();
	ac.FwdX = static_cast<float>(std::cos(heading));
	ac.FwdY = static_cast<float>(-std::sin(heading));
	int const spd = (aircraft.Locomotion != nullptr) ? aircraft.Locomotion->Apparent_Speed() : static_cast<int>(aircraft.Class->MaxSpeed) * 2;
	ac.Airspeed = std::clamp(float(spd) / std::max(float(aircraft.Class->MaxSpeed), 1.0f), 0.0f, 1.0f);
	ac.Bank = aircraft.RockingSidewaysPerFrame < 0.0f ? -1 : 1;
	ac.SpeedLep = std::clamp(static_cast<float>(spd) * 14.0f, 80.0f, 340.0f);
	if (Visible(aircraft.Center_Coord())) {
		Ambience::On_Aircraft_Crash_Start(static_cast<unsigned>(aircraft.ID), aircraft.PositionCoord);
	}
	_AircraftCrashes.push_back(ac);
}


static void Record_Crash_Bank(int id, int bank)
{
	for (AircraftCrash & crash : _AircraftCrashes) {
		if (crash.UnitId == id) {
			crash.Bank = bank;
			break;
		}
	}
}


static bool const _CrashBankBound = (FlightDynamics::Note_Crash_Bank = Record_Crash_Bank, true);


bool CollapseFX::Is_Aircraft_Spiraling(AircraftClass const & aircraft)
{
	return Options.VehicleDestruction && std::any_of(_AircraftCrashes.begin(), _AircraftCrashes.end(),
		[&](AircraftCrash const & crash) { return crash.UnitId == aircraft.ID; });
}


void CollapseFX::Update_Aircraft_Crash(AircraftClass const & aircraft, Coord const & render_coord, Matrix3D & in_out_matrix)
{
	if (!Options.VehicleDestruction || aircraft.Class == nullptr) {
		return;
	}
	AircraftCrash * found = nullptr;
	for (AircraftCrash & ac : _AircraftCrashes) {
		if (ac.UnitId == aircraft.ID) {
			found = &ac;
			break;
		}
	}
	if (found == nullptr) {
		Aircraft_Crashing(aircraft, nullptr);
		if (_AircraftCrashes.empty() || _AircraftCrashes.back().UnitId != aircraft.ID) {
			return;
		}
		found = &_AircraftCrashes.back();
	}
	float const t = Crash_Seconds(found->StartFrame);
	VehicleDeathMath::AircraftSpiralPose sp =
		VehicleDeathMath::Evaluate_Aircraft_Spiral(t, found->Seed, found->IsRotorcraft, found->Airspeed, found->Bank);
	// It falls out of the lean it flew with.
	double const now = RenderInterp::Wall_Seconds();
	if (found->HitAt < 0.0) {
		found->HitAt = now;
	}
	float lean_pitch = 0.0f;
	float lean_roll = 0.0f;
	float bob = 0.0f;
	if (RenderInterp::Flight_Pose(&aircraft, lean_pitch, lean_roll, bob)) {
		float const left = std::exp(-static_cast<float>(now - found->HitAt) / 0.12f);
		sp.PitchNoseDownRad += left * (lean_pitch - VehicleDeathMath::Evaluate_Aircraft_Spiral(0.0f, found->Seed, found->IsRotorcraft).PitchNoseDownRad);
		sp.RollRad += left * lean_roll;
	}
	in_out_matrix.Rotate_Z(sp.YawSpinRad);
	in_out_matrix.Rotate_Y(sp.PitchNoseDownRad);
	in_out_matrix.Rotate_X(sp.RollRad);
	found->Yaw = sp.YawSpinRad;
	found->Pitch = sp.PitchNoseDownRad;
	found->Roll = sp.RollRad;

	// The way it falls, which bends away from its heading.
	float const way_x = static_cast<float>(render_coord.X - found->LastCoord.X);
	float const way_y = static_cast<float>(render_coord.Y - found->LastCoord.Y);
	float const way = std::hypot(way_x, way_y);
	if (way > 1.0f && way < 256.0f) {
		float const x = found->FwdX + 0.25f * (way_x / way - found->FwdX);
		float const y = found->FwdY + 0.25f * (way_y / way - found->FwdY);
		float const length = std::max(std::hypot(x, y), 0.01f);
		found->FwdX = x / length;
		found->FwdY = y / length;
	}
	found->LastCoord = render_coord;
	if (Visible(render_coord)) {
		Ambience::On_Aircraft_Crash_Move(static_cast<unsigned>(aircraft.ID), render_coord);
	}
	if (aircraft.Locomotion != nullptr) {
		int const app_spd = aircraft.Locomotion->Apparent_Speed();
		if (app_spd > 0) {
			found->SpeedLep = std::clamp(static_cast<float>(app_spd) * 14.0f, 80.0f, 340.0f);
		}
	}
}


void CollapseFX::Aircraft_Impacted(AircraftClass const & aircraft, WarheadTypeClass const * warhead, TechnoClass const * source)
{
	WarheadEffect wh = Classify_Warhead_Ptr(warhead, source);
	float prev_speed = 180.0f;
	bool fell = false;
	float way_x = 0.0f;
	float way_y = 0.0f;
	float yaw = 0.0f;
	float pitch = 0.0f;
	float roll = 0.0f;
	for (size_t i = 0; i < _AircraftCrashes.size(); i++) {
		if (_AircraftCrashes[i].UnitId == aircraft.ID) {
			fell = true;
			way_x = _AircraftCrashes[i].FwdX;
			way_y = _AircraftCrashes[i].FwdY;
			yaw = _AircraftCrashes[i].Yaw;
			pitch = _AircraftCrashes[i].Pitch;
			roll = _AircraftCrashes[i].Roll;
			if (warhead == nullptr) {
				wh = _AircraftCrashes[i].Warhead;
			}
			prev_speed = _AircraftCrashes[i].SpeedLep;
			_AircraftCrashes.erase(_AircraftCrashes.begin() + static_cast<std::ptrdiff_t>(i));
			break;
		}
	}
	if (!Options.VehicleDestruction || !GpuSprite_Skip_Cpu || TacticalMap == nullptr || aircraft.Class == nullptr) {
		Ambience::On_Aircraft_Crash_Impact(static_cast<unsigned>(aircraft.ID), aircraft.Center_Coord(), 0);
		return;
	}
	Coord const center = aircraft.Center_Coord();
	if (!Visible(center)) {
		Ambience::On_Aircraft_Crash_Impact(static_cast<unsigned>(aircraft.ID), center, 0);
		return;
	}
	AircraftTypeClass const & type = *aircraft.Class;
	bool const has_vox = type.Voxel.VoxLib != nullptr && !type.Voxel.VoxLib->Load_Failed();
	if (!type.IsVoxel || (!has_vox && !Vehicle3D::Has_Candidate(type))) {
		Ambience::On_Aircraft_Crash_Impact(static_cast<unsigned>(aircraft.ID), center, 0);
		return;
	}

	VehicleDeath d;
	d.StartFrame = Frame;
	d.Pos = aircraft.PositionCoord;
	d.Pos.Z = Map.Get_Height_GL(d.Pos);
	d.Center = d.Pos;
	d.At = aircraft.PositionCoord.As_Cell();
	d.Scheme = (aircraft.House != nullptr) ? aircraft.House->Scheme : -1;
	d.Seed = static_cast<uint32_t>(aircraft.ID) * 2654435761u ^ static_cast<uint32_t>(Frame) * 0x5BD1E995u;
	d.IsVoxel = true;
	d.IsAircraftCrashWreck = true;
	d.Archetype = UnitArchetype::HeavyArmor;
	d.Warhead = wh;
	d.EmBlast = (wh == WarheadEffect::EMP || wh == WarheadEffect::ThermalEnergy || wh == WarheadEffect::Sonic);
	d.Env = Query_Death_Environment(aircraft.PositionCoord, aircraft.IsOnBridge, 0, d.ColdWater);
	d.IsWater = (d.Env != DeathEnvironment::SolidLand);
	d.ForwardSpeedLep = prev_speed;
	double const heading = aircraft.PrimaryFacing.Current().As_Radian();
	d.FwdX = fell ? way_x : static_cast<float>(std::cos(heading));
	d.FwdY = fell ? way_y : static_cast<float>(-std::sin(heading));
	// It skids on round the way it was turning.
	for (int i = 0; i < 8 && yaw != 0.0f
		&& (VehicleDeathMath::Evaluate_Aircraft_Skid_Breakup(1.0f, d.Seed, d.ForwardSpeedLep).YawRad < 0.0f) != (yaw < 0.0f); i++) {
		d.Seed += 0x9E3779B9u;
	}
	d.MovingAtDeath = true;
	d.SpeedNorm = 1.0f;

	int const cell_bright = Map.In_Radar(d.At) ? Map[d.At].Display_Object_Brightness() : NORMAL_LIGHT;
	d.Brightness = std::clamp(cell_bright + Rule->ExtraAircraftLight, 150, 2000);
	// It lies the way it came down.
	d.HullMatrix.Make_Identity();
	d.HullMatrix.Rotate_Z(static_cast<float>(VoxelFacing::Exact_Radian(aircraft.SecondaryFacing.Current())) + yaw);
	if (d.IsWater) {
		d.HullMatrix.Rotate_Y(pitch);
		d.HullMatrix.Rotate_X(roll);
	} else {
		d.FallPitch = pitch - VehicleDeathMath::Evaluate_Aircraft_Skid_Breakup(0.0f, d.Seed, d.ForwardSpeedLep).PitchRad;
		d.FallRoll = VehicleDeathMath::Roll_Left_To_Upright(roll);
	}
	d.HullData = has_vox ? &type.Voxel : nullptr;
	d.HullFrame = 0;
	Vehicle3D::Take_Wreck(aircraft, d.HullMatrix, d.Pos, false, 0.0f, 0.0f, false, d.Model);
	if (!has_vox && d.Model.Name[0] == '\0') {
		Ambience::On_Aircraft_Crash_Impact(static_cast<unsigned>(aircraft.ID), center, 0);
		return;
	}

	if (!d.IsWater) {
		VoxelAnimTypeClass const * piece_type = Find_Scrap_Type("PIECE");
		if (piece_type != nullptr) {
			for (int s = 0; s < 3; s++) {
				ScrapPiece & sp = d.Scrap[d.ScrapCount++];
				sp.Type = piece_type;
				sp.Data = &piece_type->Voxel;
				sp.Layer = piece_type->VoxelIndex;
				sp.Start = d.Center + Coord(0, 0, 56);
				float const ang = static_cast<float>(std::atan2(-d.FwdY, d.FwdX)) + (CollapseMath::Hash01(d.Seed, 110u + s) - 0.5f) * 1.4f;
				float const spd = 155.0f + 95.0f * CollapseMath::Hash01(d.Seed, 120u + s);
				sp.Vx = std::cos(ang) * spd;
				sp.Vy = -std::sin(ang) * spd;
				sp.Vz = 225.0f + 110.0f * CollapseMath::Hash01(d.Seed, 130u + s);
				sp.Wx = (CollapseMath::Hash01(d.Seed, 140u + s) * 2.0f - 1.0f) * 12.0f;
				sp.Wy = (CollapseMath::Hash01(d.Seed, 150u + s) * 2.0f - 1.0f) * 12.0f;
				sp.Wz = (CollapseMath::Hash01(d.Seed, 160u + s) * 2.0f - 1.0f) * 12.0f;
			}
		}
		d.TotalLife = 0.85f + VDL::HUSK_LINGER_S + VDL::HUSK_DISSOLVE_S + 0.8f;
	} else if (d.Env == DeathEnvironment::ShallowShore) {
		d.TotalLife = VDL::SHORE_LINGER_S + VDL::HUSK_DISSOLVE_S + 0.8f;
	} else {
		d.TotalLife = 2.60f + VDL::WATER_BUBBLE_TAIL_S + 0.5f;
	}

	if (static_cast<int>(_VehicleDeaths.size()) >= VDL::MAX_DEATHS) {
		_VehicleDeaths.erase(_VehicleDeaths.begin());
	}
	Ambience::On_Aircraft_Crash_Impact(static_cast<unsigned>(aircraft.ID), d.Center, static_cast<int>(d.Env));
	_VehicleDeaths.push_back(std::move(d));
}


int CollapseFX::Collect_Smoldering_Fires(Coord * out_coords, bool * out_large, int max_count)
{
	if (out_coords == nullptr || out_large == nullptr || max_count <= 0) {
		return 0;
	}
	int n = 0;
	for (VehicleDeath const & d : _VehicleDeaths) {
		if (n >= max_count) break;
		if (d.IsWater || d.BypassChassis || !Visible(d.Center)) continue;
		float const age = static_cast<float>(std::max(0, static_cast<int>(Frame) - d.StartFrame)) / static_cast<float>(TICKS_PER_SECOND);
		if (age >= 0.4f && age < d.TotalLife - 0.5f) {
			out_coords[n] = d.Center;
			out_large[n] = d.IsAircraftCrashWreck || d.Archetype == UnitArchetype::HeavyArmor || d.Archetype == UnitArchetype::VoxelMech;
			++n;
		}
	}
	for (Collapse const & c : _Collapses) {
		if (n >= max_count) break;
		if (c.IsDam || !Visible(c.Centre)) continue;
		float const age = static_cast<float>(std::max(0, static_cast<int>(Frame) - c.StartFrame)) / static_cast<float>(TICKS_PER_SECOND);
		if (age >= 0.5f && age < 6.5f) {
			out_coords[n] = c.Centre;
			out_large[n] = (c.Kind != CollapseMath::KIND_SMALL);
			++n;
		}
	}
	return n;
}


void CollapseFX::Note_Live_Sinking(UnitClass const & unit)
{
	if (!Options.VehicleDestruction || TacticalMap == nullptr || unit.Class == nullptr) {
		return;
	}
	Upsert_Live_Sink(unit);
}


void CollapseFX::Unit_Sinking_Ended(UnitClass const & unit)
{
	if (!Options.VehicleDestruction) {
		return;
	}
	if (LiveSinkEntry * ls = Find_Live_Sink(unit.ID)) {
		ls->Ended = true;
		ls->EndedFrame = Frame;
		ls->Pos = unit.Render_Coord();
		ls->Center = unit.Center_Coord();
	}
}


void CollapseFX::Live_Sink_Matrix_Adjust(UnitClass const & unit, Matrix3D & in_out_matrix)
{
	if (!unit.IsSinking || !Options.VehicleDestruction || TacticalMap == nullptr) {
		return;
	}
	LiveSinkEntry & ls = Upsert_Live_Sink(unit);
	float const t = Crash_Seconds(ls.StartFrame);
	VehicleDeathMath::ReactiveSinkPose const sp =
		VehicleDeathMath::Evaluate_Reactive_Sinking(ls.Env, t, ls.SinkDuration, ls.Seed, ls.ColdWater);
	in_out_matrix.Rotate_Y(sp.ListPitchRad);
	in_out_matrix.Rotate_X(sp.RollRad);
}


void CollapseFX::Draw_Live_Sinking(UnitClass const & unit)
{
	if (!unit.IsSinking || !Options.VehicleDestruction || !GpuSprite_Skip_Cpu || !GpuCfx_Recording() || TacticalMap == nullptr) {
		return;
	}
	LiveSinkEntry & ls = Upsert_Live_Sink(unit);
	float const t = Crash_Seconds(ls.StartFrame);
	if (Visible(ls.Center)) {
		Draw_Reactive_Water_FX(ls.Pos, ls.Env, ls.ColdWater, t, ls.SinkDuration, ls.Seed, ls.Scale, Clock());
	}
}


void CollapseFX::Add_Lights(void)
{
	if (!GpuCfx_Recording() || TacticalMap == nullptr || (_VehicleDeaths.empty() && _AircraftCrashes.empty() && _Collapses.empty())) {
		return;
	}
	for (VehicleDeath const & d : _VehicleDeaths) {
		float const t = Vehicle_Seconds(d);
		if (t < 0.0f || t >= 1.40f || !Visible(d.Center)) {
			continue;
		}
		float strength = 0.0f;
		float r = 1.00f, g = 0.60f, b = 0.22f;
		if (t < 0.36f) {
			float const f = 1.0f - t / 0.36f;
			strength = 0.75f * f * f * d.Scale;
			if (d.EmBlast) {
				r = 0.52f; g = 0.85f; b = 1.00f;
			} else if (d.Warhead == WarheadEffect::ChemTib) {
				r = 0.24f; g = 0.96f; b = 0.32f;
			}
		} else if (d.Archetype == UnitArchetype::HeavyArmor && !d.IsWater) {
			float const cook_s = VDL::COOKOFF_MIN_S + (VDL::COOKOFF_MAX_S - VDL::COOKOFF_MIN_S) * VehicleDeathMath::Hash01(d.Seed, 41u);
			if (t >= cook_s - 0.06f && t < cook_s + 0.30f) {
				float const f = 1.0f - std::max(0.0f, t - cook_s) / 0.30f;
				strength = 0.82f * f * f * d.Scale;
			}
		}
		if (strength <= 0.01f) {
			continue;
		}
		GpuWorldLight w;
		w.Kind = GPU_LIGHT_POINT;
		w.X = static_cast<float>(d.Center.X);
		w.Y = static_cast<float>(d.Center.Y);
		w.Z = static_cast<float>(d.Center.Z + 64);
		w.Reach = 340.0f * d.Scale;
		w.R = std::min(0.95f, r * strength);
		w.G = std::min(0.95f, g * strength);
		w.B = std::min(0.95f, b * strength);
		w.KZ = 1.0f;
		float sx = 0.0f, sy = 0.0f;
		Project(d.Center, sx, sy);
		w.ScreenX = sx;
		w.ScreenY = sy;
		w.ScreenR = w.Reach * 0.20f;
		GpuLight_Add(GPU_LIGHT_FLASH, w);
	}

	for (AircraftCrash const & ac : _AircraftCrashes) {
		if (!Visible(ac.LastCoord)) {
			continue;
		}
		float const t = Crash_Seconds(ac.StartFrame);
		float const pulse = 0.55f + 0.25f * std::sin(18.0f * t);
		GpuWorldLight w;
		w.Kind = GPU_LIGHT_POINT;
		w.X = static_cast<float>(ac.LastCoord.X);
		w.Y = static_cast<float>(ac.LastCoord.Y);
		w.Z = static_cast<float>(ac.LastCoord.Z + 32);
		w.Reach = 280.0f;
		w.R = 0.92f * pulse;
		w.G = 0.50f * pulse;
		w.B = 0.16f * pulse;
		w.KZ = 1.0f;
		float sx = 0.0f, sy = 0.0f;
		Project(ac.LastCoord, sx, sy);
		w.ScreenX = sx;
		w.ScreenY = sy;
		w.ScreenR = w.Reach * 0.20f;
		GpuLight_Add(GPU_LIGHT_FLASH, w);
	}

	if (!Options.BuildingCollapse) {
		return;
	}
	float const flash_scale = Building_Flash_Scale();
	for (Collapse const & c : _Collapses) {
		float const t = Seconds(c);
		if (t < 0.0f || c.IsDam || !Visible(c.Centre)) {
			continue;
		}
		CollapseMath::LightPulse const pulse = CollapseMath::Eval_Building_Light(
			c.Mode, c.Effect, c.IsC4Kill, c.BlueTiberium, t, c.W * c.H, c.Seed);
		if (!pulse.Active) {
			continue;
		}
		GpuWorldLight w;
		w.Kind = GPU_LIGHT_POINT;
		w.X = static_cast<float>(c.Centre.X);
		w.Y = static_cast<float>(c.Centre.Y);
		w.Z = static_cast<float>(c.Centre.Z) + pulse.HeightLeptons;
		w.Reach = pulse.ReachLeptons;
		w.R = std::min(0.95f, pulse.R * flash_scale);
		w.G = std::min(0.95f, pulse.G * flash_scale);
		w.B = std::min(0.95f, pulse.B * flash_scale);
		w.KZ = 1.0f;
		float sx = 0.0f, sy = 0.0f;
		Project(c.Centre, sx, sy);
		w.ScreenX = sx;
		w.ScreenY = sy;
		w.ScreenR = w.Reach * 0.20f;
		GpuLight_Add(GPU_LIGHT_FLASH, w);
	}
}


void CollapseFX::Draw(void)
{
	Draw_Vehicles();
	if (!_DamBreaks.empty() && GpuSprite_Skip_Cpu && GpuCfx_Recording() && TacticalMap != nullptr && LogicalSurface != nullptr) {
		Draw_Dam_Breaks();
	}
	if (_Collapses.empty()) {
		return;
	}
	for (size_t i = 0; i < _Collapses.size();) {
		Collapse & c = _Collapses[i];
		float const t = Seconds(c);
		if (t < -1.0f || t > CollapseMath::Mode_Life(c.Mode, c.Kind) || !Options.BuildingCollapse || (!Tc32_Is_Shown() && !Drop_Hd_Pictures(c))) {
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
		if (c.IsDam) {
			Draw_Dam_Picture(c, t);
			Draw_Dam_Effects(c, t);
			continue;
		}
		Draw_Picture(c, t);
		Draw_Dust(c, t);
	}
}


bool CollapseFX::Is_Drowned(Coord const & at)
{
	for (Collapse const & c : _Collapses) {
		if (c.IsDam && at.X > c.Draw.X - CELL_LEPTON && at.Y > c.Draw.Y - CELL_LEPTON && at.X < c.Draw.X + (c.W + 1) * CELL_LEPTON && at.Y < c.Draw.Y + (c.H + 1) * CELL_LEPTON) {
			return true;
		}
	}
	return false;
}


float CollapseFX::Blast_Share(Coord const & at)
{
	for (Collapse const & c : _Collapses) {
		if (c.IsDam && Seconds(c) < DamBreakMath::TORRENT_S && at.X > c.Draw.X - CELL_LEPTON && at.Y > c.Draw.Y - CELL_LEPTON && at.X < c.Draw.X + (c.W + 1) * CELL_LEPTON
			&& at.Y < c.Draw.Y + (c.H + 1) * CELL_LEPTON) {
			return 0.22f;
		}
	}
	return 1.0f;
}


void CollapseFX::Shake(int & dx, int & dy)
{
	dx = 0;
	dy = 0;
	if (!Options.BuildingCollapse || !AccessOptions.ScreenShake || _Collapses.empty()) {
		return;
	}
	float sum_x = 0.0f;
	float sum_y = 0.0f;
	for (Collapse const & c : _Collapses) {
		if ((c.Surf.Variant == CollapseSurf::VARIANT_NONE && !c.IsDam) || !Visible(c.Centre)) {
			continue;
		}
		float const t = Seconds(c);
		if (t < 0.0f) {
			continue;
		}
		if (c.IsDam) {
			float const amp = 2.2f * std::clamp((t - DamBreakMath::FIRST_S) / 0.3f, 0.0f, 1.0f) * std::clamp((3.2f - t) / 2.0f, 0.0f, 1.0f);
			sum_x += std::sin(61.0f * t) * amp;
			sum_y += std::cos(47.0f * t) * amp;
			continue;
		}
		float wx = 0.0f, wy = 0.0f;
		float const pulse = CollapseSurf::Impact_Pulse(c.Surf, t, wx, wy);
		if (pulse <= 0.001f) {
			continue;
		}
		float const foot_scale = std::sqrt(static_cast<float>(std::max(1, c.W * c.H))) * 0.55f;
		float const tall_scale = std::clamp(c.Surf.MaxTall / 180.0f, 0.5f, 1.8f);
		float const amp = std::clamp(1.2f + foot_scale * tall_scale * 1.4f, 1.0f, 4.0f) * pulse;
		float const phase = CollapseMath::Hash01(c.Seed, 4100u) * 6.2831853f;
		sum_x += std::sin(73.0f * t + phase) * amp;
		sum_y += std::cos(59.0f * t + phase * 1.37f) * amp;
	}
	dx = static_cast<int>(std::lround(std::clamp(sum_x, -6.0f, 6.0f)));
	dy = static_cast<int>(std::lround(std::clamp(sum_y, -6.0f, 6.0f)));
}


void CollapseFX::Clear(void)
{
	_Collapses.clear();
	_DamBreaks.clear();
	_VehicleDeaths.clear();
	_AircraftCrashes.clear();
	_LiveSinks.clear();
}
