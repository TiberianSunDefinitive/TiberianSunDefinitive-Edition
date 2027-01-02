/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "tiberium3d.h"

#include "_map.h"
#include "_rect.h"
#include "animtype.h"
#include "cell.h"
#include "coord.h"
#include "globals.h"
#include "goptions.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "ion.h"
#include "map.h"
#include "meshbuilding.h"
#include "observerzoom.h"
#include "overlay.h"
#include "overtype.h"
#include "ramp.hh"
#include "scheme.h"
#include "session.h"
#include "shroudfx.h"
#include "tc_engine_glue.h"
#include "terrain.h"
#include "terrtype.h"
#include "tiberium.h"
#include "tibmodels.h"
#include "veins3d.h"
#include "viewdiag.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>

namespace Tiberium3D {
namespace {
constexpr int TIB3D_MAX_INSTANCES = 512;
unsigned picture = 0;
int submitted = 0;

// A field takes none of the places the frame has for single models.
bool Field_Active(void)
{
	return Options.HdArtwork && Tc32_Is_Shown() && GpuSprite_Skip_Cpu && GpuTerrain_World_View_Active()
		&& GpuTerrain_True_Colour_Frame() && GpuMesh_Available();
}

bool Available(CellClass const & cell)
{
	return Options.HdArtwork && Tc32_Is_Shown() && GpuSprite_Skip_Cpu && GpuTerrain_World_View_Active()
		&& GpuMesh_Available() && Is_Cell_Visible(cell) && GpuMesh_Remaining_Room() > 512;
}

int Species(TiberiumType type)
{
	char const * name = nullptr;
	if (type != TIBERIUM_RIPARIUS && type != TIBERIUM_VINIFERA && type < Tiberiums.Count() && Tiberiums[type]) {
		int const color = Tiberiums[type]->Color;
		if (color >= 0 && color < ColorSchemes.Count() && ColorSchemes[color]) name = ColorSchemes[color]->Name;
	}
	return Visual_Species(type, name);
}

// The same for every cell of a picture: the names are looked up once for each kind.
int Field_Species(TiberiumType type)
{
	static signed char known[64];
	static unsigned known_in = ~0u;
	if (known_in != GpuMesh_Picture()) {
		known_in = GpuMesh_Picture();
		std::fill(std::begin(known), std::end(known), static_cast<signed char>(-1));
	}
	if (int(type) >= int(std::size(known))) return Species(type);
	if (known[type] < 0) known[type] = static_cast<signed char>(Species(type));
	return known[type];
}


void Select_Model(GpuMeshInstance & inst, int species, int variant, bool low, bool monolith)
{
	static char const * const colors[] = { "GREEN", "BLUE", "RED" };
	if (monolith) {
		std::snprintf(inst.Name, sizeof(inst.Name), "BIGBLUE_3D");
	} else {
		std::snprintf(inst.Name, sizeof(inst.Name), "TIB_%s_%02d%s", colors[species], variant + 1, low ? "_LO" : "");
	}
	std::snprintf(inst.Path, sizeof(inst.Path), "%s.TSM", inst.Name);
}


bool Submit(CellClass const & cell, int species, Point2D point, Rect const & clip, int z, int brightness, bool monolith)
{
	auto const pose = GpuMeshPose::Evaluate_Tiberium_Cluster(cell.CellID.X, cell.CellID.Y, species,
		cell.OverlayData, cell.Ramp, float(IonStormClass::Render_Night_Level()) / 1024.0f,
		IonStormClass::Is_Ion_Storm_Active(), cell.IsFogged, !(Viewdiag_Effects_Off() & VIEWDIAG_OFF_TIBERIUM_GLOW));
	GpuMeshInstance inst;
	float const t = monolith ? 1.0f : GpuMeshBuilding::Lod_Transition_Share(Camera_Zoom(), 1.25f, 1.55f);
	bool const low = t < 0.5f;
	Select_Model(inst, species, pose.Variant, low, monolith);
	bool const ready = GpuMesh_Has_Tiberium(inst.Name, inst.Path);
	if (!ready) {
		if (monolith) return false;
		bool const missing_low = low && GpuMesh_Settled_Key(inst.Name);
		Select_Model(inst, species, pose.Variant, !low, false);
		// Only a confirmed missing low mesh warrants starting a second load.
		if (!missing_low && !GpuMesh_Settled_Key(inst.Name)) return false;
		if (!GpuMesh_Has_Tiberium(inst.Name, inst.Path)) return false;
	}

	inst.IsBuilding = true;
	inst.CastShadow = monolith;
	inst.FixtureScale = pose.FixtureScale;
	inst.DrawX = float(point.X);
	inst.DrawY = float(point.Y);
	inst.ClipX0 = clip.X;
	inst.ClipY0 = clip.Y;
	inst.ClipX1 = clip.X + clip.Width;
	inst.ClipY1 = clip.Y + clip.Height;
	inst.ZAdjust = z;
	inst.SteppedDepthKey = float(0x8000 + z - point.Y);
	for (float & channel : inst.Light) channel = std::clamp(float(brightness) / 1000, 0.0f, 2.0f);
	auto root = GpuMeshPose::Mat34::Identity();
	if (!monolith) {
		root = GpuMeshPose::Multiply(pose.Tilt, GpuMeshPose::Mat34::RotZ(pose.Yaw));
		for (float & value : root.M) value *= pose.Scale;
		// The pods are sunk into the ground. Zoomed in, the depth test alone leaves about five pixels of them standing in front of it.
		float const nx = pose.Tilt.M[2];
		float const ny = pose.Tilt.M[6];
		inst.Floor[0] = 0.70710678f * (nx + ny);
		inst.Floor[1] = 1.41421356f * (nx - ny);
		inst.Floor[2] = pose.Tilt.M[10] + 1.22474487f * (nx - ny);
		inst.Floor[3] = 0.3f;
	}
	inst.Parts = &root;
	inst.PartCount = 1;
	if (ready && !monolith && GpuMeshBuilding::Lod_Transition_Active(t) && GpuMesh_Remaining_Room() > 514) {
		GpuMeshInstance other = inst;
		Select_Model(other, species, pose.Variant, !low, false);
		// Proactively request the LOD partner as soon as the zoom enters the transition range so it loads ahead of the midpoint.
		if (GpuMesh_Has_Tiberium(other.Name, other.Path)) {
			auto & outgoing = low ? inst : other;
			auto & incoming = low ? other : inst;
			outgoing.LodDither = -t;
			incoming.LodDither = t;
			return GpuMesh_Add_Instance(outgoing) && GpuMesh_Add_Instance(incoming);
		}
	}
	return GpuMesh_Add_Instance(inst);
}
}

void Preload_Scenario(void)
{
	if (!Options.HdArtwork || !GpuMesh_Available()) return;
	bool present[3] = {};
	bool monolith = false;
	bool veins = false;
	// Scan the cell array without disturbing the map iterator.
	for (int i = 0; i < Map.Array.Length(); ++i) {
		CellClass const * cell = Map.Array[i];
		if (!cell || cell->Overlay < 0 || cell->Overlay >= OverlayTypes.Count() || !OverlayTypes[cell->Overlay]) continue;
		if (Overlay_Is_Loose(cell->Overlay)) {
			// CellClass::Draw_Overlay draws these as meshes, and this is the only scan of the map for models.
			char name[64];
			Overlay_Model_Name(cell->Overlay, false, name, sizeof(name));
			Overlay_Model_Name(cell->Overlay, true, name, sizeof(name));
			continue;
		}
		veins = veins || cell->Overlay == OVERLAY_VEINS || cell->Overlay == OVERLAY_VEINHOLE;
		monolith = monolith || Is_Large_Crystal(OverlayTypes[cell->Overlay]->CellAnim);
		TiberiumType const type = Which_Tiberium_Type(cell->Overlay);
		if (type >= 0) present[Species(type)] = true;
	}

	// A spawner can introduce a colour that has no crystals on the initial map.
	for (int i = 0; i < Terrains.Count(); ++i) {
		TerrainClass const * terrain = Terrains[i];
		if (!terrain || !terrain->IsActive || !terrain->Class) continue;
		monolith = monolith || Is_Large_Crystal(*terrain->Class);
		int const type = terrain->Class->TiberiumToSpawn;
		if (terrain->Class->IsTiberiumSpawn && type >= 0 && type < Tiberiums.Count()) {
			present[Species(static_cast<TiberiumType>(type))] = true;
		}
	}
	TibModels::Preload(present);
	Veins3D::Preload(veins);
	GpuMeshInstance inst;
	for (int species = 0; species < 3; ++species) {
		if (!present[species] || TibModels::Is_Field(species)) continue;
		for (int variant = 0; variant < (species == 2 ? 2 : 4); ++variant) {
			for (bool low : { false, true }) {
				Select_Model(inst, species, variant, low, false);
				GpuMesh_Has_Tiberium(inst.Name, inst.Path);
			}
		}
	}
	if (monolith) {
		Select_Model(inst, 1, 0, false, true);
		GpuMesh_Has_Tiberium(inst.Name, inst.Path);
	}
}


bool Is_Large_Crystal(AnimTypeClass const * anim)
{
	return anim != nullptr && stricmp(anim->IniName, "BIGBLUE") == 0;
}


/// Rules that add terrain types ahead of Firestorm's give it another number than TERRAIN_BIGBLUE3.
bool Is_Large_Crystal(TerrainTypeClass const & terrain)
{
	return stricmp(terrain.IniName, "BIGBLUE3") == 0;
}


bool Is_Cell_Visible(CellClass const & cell)
{
	if (Debug_Map) return true;
	if (!Session.ObiWan && cell.Height == 0 && cell.Ramp == RAMP_NONE && cell.IsMapped && Map.In_Local_Radar(cell.CellID, true)) {
		return true;
	}
	Coord const coord = cell.Cell_Coord();
	int const level = coord.Z / LEVEL_LEPTON_H;
	auto const is_open = [](int x, int y) {
		if (x < 0 || y < 0 || x >= MAP_CELL_W || y >= MAP_CELL_H) return false;
		return !Map.Is_Shrouded_Apparent(Coord(Cell(x, y)));
	};
	return Visible_Near_Shroud(cell.CellID.X, cell.CellID.Y, level, ShroudFX_Replaces_Edges(), is_open);
}


bool Draw_Cell(CellClass const & cell, TiberiumType type, Point2D point, Rect const & clip, int z)
{
	if (type < 0 || !Field_Active()) return false;
	int const species = Field_Species(type);
	// A cell deep in opaque shroud whose species has a ready or loading 3D field draws nothing (neither 3D nor 2D picture).
	if (!Is_Cell_Visible(cell)) return TibModels::Is_Field(species);
	Rect const viewport(clip.X - TacticalRect.X, clip.Y - TacticalRect.Y, clip.Width, clip.Height);
	// Undo the crystal sprite's half-tile lift to place ROOT on the ground.
	point += Point2D(viewport.X, viewport.Y + ISO_TILE_PIXEL_H / 2);
	TibModels::AnswerType const answer = TibModels::Add(cell, species, point.X, point.Y, viewport, z);
	if (answer != TibModels::ANSWER_ABSENT) return answer == TibModels::ANSWER_TAKEN;
	if (!cell.OverlayData || !Available(cell)) return false;
	if (picture != GpuMesh_Picture()) {
		picture = GpuMesh_Picture();
		submitted = 0;
	}
	if (submitted >= TIB3D_MAX_INSTANCES) return false;
	int const light = int(1000 * IonStormClass::Render_Tiberium_Share(false));
	if (!Submit(cell, species, point, viewport, z, light, false)) return false;
	++submitted;
	return true;
}

bool Is_Field_Cell(CellClass const & cell, TiberiumType type)
{
	if (type < 0 || !Field_Active()) return false;
	int const species = Field_Species(type);
	return Is_Cell_Visible(cell) ? TibModels::Is_Drawn(species) : TibModels::Is_Field(species);
}

bool Has_Field(TiberiumType type)
{
	return type >= 0 && Options.HdArtwork && Tc32_Is_Shown() && GpuTerrain_World_View_Active()
		&& GpuMesh_Available() && TibModels::Is_Field(Field_Species(type));
}

bool Draw_Monolith(CellClass const & cell, Point2D point, Rect const & clip, int z)
{
	if (!Available(cell)) return false;
	Rect const viewport(clip.X - TacticalRect.X, clip.Y - TacticalRect.Y, clip.Width, clip.Height);
	point += Point2D(viewport.X, viewport.Y);
	return Submit(cell, 1, point, viewport, z, int(1000 * IonStormClass::Render_Tiberium_Share(false)), true);
}
}
