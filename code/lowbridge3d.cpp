/*
 * The low bridges as models (lowbridge3d.h): which piece stands for which overlay, and their drawing.
 */

#include "always.h"

#include "lowbridge3d.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "building3d.h"
#include "damagefx.h"
#include "draw.h"
#include "frameprof.h"
#include "globals.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "renderinterp.h"
#include "inline.h"
#include "isotype.h"
#include "lightcon.h"
#include "lowbridge.h"
#include "map.h"
#include "meshclip.h"
#include "narrowhigh.h"
#include "scenario.h"
#include "tactical.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <unordered_set>

namespace {

	enum { FAMILY_COUNT = 3 };		// LowBridgeFamily.

	enum PieceType {
		PIECE_DECK,				// A whole row of cells, four of them,
		PIECE_DECK_2,			// so that a long bridge is no stamp.
		PIECE_DECK_3,
		PIECE_DECK_4,
		PIECE_CRACK,			// Damaged at +x,
		PIECE_CRACK_BOTH,		// at both ends.
		PIECE_END,				// Broken off at +x.
		PIECE_RAMP,				// The land is at +x.
		PIECE_RAMP_HURT,
		PIECE_HEAP,				// What is left where a piece is gone.
		PIECE_COUNT
	};

	char const * const _PieceNames[PIECE_COUNT] = {
		"DECK", "DECKB", "DECKC", "DECKD", "CRACK", "CRACK2", "END", "RAMP", "RAMPD", "HEAP"
	};

	struct FamilyStruct {
		char const * Prefix;
		signed char Drawer;			// The lane, by its OverlayData, that draws the whole row, as in the pictures of 1999.
		signed char HalfCells;		// How far from the middle of that lane the middle of the bridge is, half cells.
	};

	FamilyStruct const _Families[FAMILY_COUNT] = {
		{ "LOW", 1, 0 },
		{ "NLOW", 0, 1 },
		{ "TIMBER", 0, 0 }
	};

	/*
	 * By the number of the overlay in its family, 1 to 28 (Low_Bridge_Piece_Index). A piece runs along the x axis of its model.
	 * Quarter turns to the left bring it round: a bridge along cell X takes 0 or 2 of them, one along cell Y takes 3 or 1.
	 */
	struct PlaceStruct {
		PieceType Piece;
		int Turns;
	};

	PlaceStruct const _Places[] = {
		{ PIECE_DECK, 0 }, { PIECE_DECK_2, 0 }, { PIECE_DECK_3, 0 }, { PIECE_DECK_4, 0 },
		{ PIECE_CRACK, 2 }, { PIECE_CRACK, 0 }, { PIECE_CRACK_BOTH, 0 }, { PIECE_END, 2 }, { PIECE_END, 0 },
		{ PIECE_DECK, 3 }, { PIECE_DECK_2, 3 }, { PIECE_DECK_3, 3 }, { PIECE_DECK_4, 3 },
		{ PIECE_CRACK, 3 }, { PIECE_CRACK, 1 }, { PIECE_CRACK_BOTH, 3 }, { PIECE_END, 3 }, { PIECE_END, 1 },
		{ PIECE_RAMP, 0 }, { PIECE_RAMP_HURT, 0 }, { PIECE_RAMP, 2 }, { PIECE_RAMP_HURT, 2 },
		{ PIECE_RAMP, 1 }, { PIECE_RAMP_HURT, 1 }, { PIECE_RAMP, 3 }, { PIECE_RAMP_HURT, 3 },
		{ PIECE_HEAP, 0 }, { PIECE_HEAP, 3 }
	};

	float const PIXEL_RISE = 1.0f / 0.8660254f;		// Mesh units of height a pixel of the screen stands for.
	int const ROAD_PIXELS = 5;						// How high the road lies over the ground, as in the pictures of 1999,
	int const ROAD_LEPTONS = 44;					// and the same for what is on it: the fewest that come to so many pixels.
	int const SINK_PIXELS = 12;						// How far a piece goes down while it sinks.
	int const NEARER = 2;							// Rows a piece is nearer than the ground, as its picture was.
	int const ROOM_WANTED = 256;					// Fewer places than this left among the picture's models, and the bridges stay pictures.

	bool _Wanted[FAMILY_COUNT];						// There is one on the map.
	bool _Ready[FAMILY_COUNT];
	char const * _ActiveEnding[FAMILY_COUNT] = { "", "", "" };
	bool _HasActive[FAMILY_COUNT] = {};
	bool _Stale = true;


	/*
	 * Looks for the families over a new map. One that is laid later, by the map editor, is noted when it is drawn.
	 */
	void Find_Families(void)
	{
		static ScenarioClass const * _last_scen = NULL;
		static long _last_frame = -1;

		if (_Stale || Scen != _last_scen || long(Frame) < _last_frame) {
			std::fill(std::begin(_Wanted), std::end(_Wanted), false);
			Map.For_Each_Cell([](CellClass const & cell) {
				if (Overlay_Is_Any_Low_Bridge(cell.Overlay)) {
					_Wanted[int(Low_Bridge_Family(cell.Overlay))] = true;
				}
			});
			_Stale = false;
			_last_scen = Scen;
		}
		_last_frame = long(Frame);
	}


	void Name_Piece(GpuMeshInstance & inst, int family, PieceType piece, char const * ending)
	{
		std::snprintf(inst.Name, sizeof(inst.Name), "BR3D_%s_%s%s", _Families[family].Prefix, _PieceNames[piece], ending);
		std::snprintf(inst.Path, sizeof(inst.Path), "%s_%s%s.TSM", _Families[family].Prefix, _PieceNames[piece], ending);
	}


	void Name_Piece(GpuMeshInstance & inst, int family, PieceType piece)
	{
		Name_Piece(inst, family, piece, _ActiveEnding[family]);
	}


	/*
	 * Is every model of the family there for this theater/snow ending? Asks for all of them, so that none is thrown out for having been off the view.
	 */
	bool Family_Loaded(int family, char const * ending)
	{
		bool all = true;
		GpuMeshInstance inst;
		for (int piece = 0; piece < PIECE_COUNT; piece++) {
			Name_Piece(inst, family, PieceType(piece), ending);
			all = GpuMesh_Has_Bridge(inst.Name, inst.Path) && all;
		}
		return(all);
	}


	/*
	 * Where the middle of the bridge is from the middle of the cell that draws it, pixels.
	 */
	Point2D Middle_Offset(OverlayType overlay)
	{
		int const half = _Families[int(Low_Bridge_Family(overlay))].HalfCells;
		int const across = Low_Bridge_Is_EW(overlay) ? -(ISO_TILE_PIXEL_W / 4) : ISO_TILE_PIXEL_W / 4;
		return(Point2D(half * across, half * (ISO_TILE_PIXEL_H / 4)));
	}


	bool Add(CellClass const & cell, OverlayType overlay, float sunk, float gone, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness)
	{
		int const family = int(Low_Bridge_Family(overlay));
		PlaceStruct const & what = _Places[Low_Bridge_Piece_Index(overlay) - 1];
		Point2D const offset = Middle_Offset(overlay);

		GpuMeshInstance inst;
		Name_Piece(inst, family, what.Piece);
		inst.IsBuilding = true;
		inst.Upright = true;
		inst.Bridge = true;
		inst.UprightRise = float(ROAD_PIXELS) * PIXEL_RISE;
		inst.Paved = what.Piece != PIECE_HEAP;
		inst.DrawX = float(xpoint.X + ISO_TILE_PIXEL_W / 2 + offset.X);
		inst.DrawY = float(xpoint.Y + ISO_TILE_PIXEL_H / 2 + offset.Y - LEVEL_PIXEL_H_1 * cell.Height);
		Set_Mesh_Clip(inst, cliprect);
		inst.ZAdjust = -NEARER - LEVEL_PIXEL_H_1 * cell.Height;
		inst.SteppedDepthKey = 0x8000 - inst.DrawY + inst.ZAdjust;
		inst.Gone = std::clamp(gone, 0.0f, 1.0f);
		inst.CastShadow = inst.Gone <= 0.0f;

		bool const ion = drawer.UseIonLighting;
		int const tint[3] = {
			ion ? drawer.IonRedTint : drawer.NormalRedTint,
			ion ? drawer.IonGreenTint : drawer.NormalGreenTint,
			ion ? drawer.IonBlueTint : drawer.NormalBlueTint
		};
		for (int channel = 0; channel < 3; channel++) {
			inst.Light[channel] = std::clamp(float(brightness) / 1000.0f, 0.0f, 2.0f) * float(tint[channel]) / 1000.0f;
		}
		float stretch = 1.0f;
		float snow_day = 0.0f;
		GpuSprite_Get_Painted_Shadow(inst.ShadowDark, stretch, snow_day);
		inst.FixtureScale = Building3D::Bridge_Lamps();
		inst.NightWindow = inst.FixtureScale;

		int count = 0;
		int parents[GpuMeshPose::RIG_NODES_MAX] = {};
		float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
		char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
		if (!GpuMesh_Node_List(inst.Name, count, parents, pivots, names)) {
			return(false);
		}
		GpuMeshPose::Mat34 const turned = GpuMeshPose::Mat34::RotZ(float(what.Turns) * 1.57079633f);
		GpuMeshPose::Mat34 const placed = GpuMeshPose::Multiply(GpuMeshPose::Mat34::Translation(0.0f, 0.0f, -sunk * PIXEL_RISE), turned);
		GpuMeshPose::Mat34 nodes[GpuMeshPose::RIG_NODES_MAX] = {};
		std::fill(nodes, nodes + count, placed);
		if (what.Piece == PIECE_HEAP && count > 1) {
			// The broken piles hold a few boards between them. Each
			// rides the water about its own pivot, clear of the piles.
			bool const wet = GpuTerrain_Cell_Is_Water(cell);
			float const t = float(RenderInterp::Game_Seconds());
			for (int i = 1; i < count; ++i) {
				if (names[i] == nullptr || std::strncmp(names[i], "drift", 5) != 0) {
					continue;
				}
				float const phase = 2.37f * i + cell.CellID.X * 0.71f + cell.CellID.Y * 0.43f;
				float const a = t * (0.68f + 0.09f * i) + phase;
				float const b = t * 1.63f - phase;
				float const dx = wet ? 1.45f * std::sin(a) : 0.0f;
				float const dy = wet ? 1.23f * std::cos(0.81f * a + phase) : 0.0f;
				float const dz = wet ? 0.28f * std::sin(b) : 0.0f;
				auto const at = GpuMeshPose::Mat34::Translation(pivots[i][0] + dx, pivots[i][1] + dy, pivots[i][2] + dz);
				auto const yaw = GpuMeshPose::Mat34::RotZ(wet ? 0.24f * std::sin(a - 0.9f) : 0.0f);
				auto const roll = GpuMeshPose::Mat34::RotX(wet ? 0.042f * std::cos(b) : 0.0f);
				nodes[i] = GpuMeshPose::Multiply(placed, GpuMeshPose::Multiply(at, GpuMeshPose::Multiply(yaw, roll)));
			}
		}
		inst.Parts = nodes;
		return(GpuMesh_Add_Instance(inst));
	}
}


void LowBridge3D::Read_Map(void)
{
	_Stale = true;
	std::fill(std::begin(_Ready), std::end(_Ready), false);
	std::fill(std::begin(_ActiveEnding), std::end(_ActiveEnding), "");
	std::fill(std::begin(_HasActive), std::end(_HasActive), false);
}


void LowBridge3D::Preload_Scenario(void)
{
	if (Scen == NULL || !GpuMesh_Available()) {
		return;
	}
	Find_Families();
	char const * const target = Building3D::Bridge_Ending("LOBRDG01");
	for (int family = 0; family < FAMILY_COUNT; family++) {
		if (_Wanted[family] && Family_Loaded(family, target)) {
			_ActiveEnding[family] = target;
			_HasActive[family] = true;
		}
	}
}


void LowBridge3D::Update(void)
{
	std::fill(std::begin(_Ready), std::end(_Ready), false);
	if (Scen == NULL || !GpuSprite_Skip_Cpu || !Building3D::Enabled() || GpuSprite_Ghost_Open() || !GpuMesh_Has_Room()) {
		return;
	}
	Find_Families();
	char const * const target = Building3D::Bridge_Ending("LOBRDG01");
	bool const room = GpuMesh_Remaining_Room() >= ROOM_WANTED;
	for (int family = 0; family < FAMILY_COUNT; family++) {
		if (!_Wanted[family]) {
			continue;
		}
		if (Family_Loaded(family, target)) {
			_ActiveEnding[family] = target;
			_HasActive[family] = true;
			_Ready[family] = room;
		} else if (_HasActive[family] && std::strcmp(_ActiveEnding[family], target) != 0
			&& Family_Loaded(family, _ActiveEnding[family])) {
			// Keep summer/previous 3D low bridge resident as stand-in until all target (_W) pieces load, then swap atomically.
			_Ready[family] = room;
			FrameProf::Add(FrameProf::S_V_Mesh_Standin_Stage, 1.0);
		}
	}
}


bool LowBridge3D::Is_Drawn(CellClass const & cell)
{
	return(GpuSprite_Skip_Cpu && Overlay_Is_Any_Low_Bridge(cell.Overlay) && _Ready[int(Low_Bridge_Family(cell.Overlay))]);
}


Rect LowBridge3D::Render_Rect(CellClass const & cell)
{
	enum { SIDE = 90, UP = 56, DOWN = 52 };		// Three cells across and one along, with railings and shadow.
	if (int(cell.OverlayData) != _Families[int(Low_Bridge_Family(cell.Overlay))].Drawer) {
		return(Rect(0, 0, 0, 0));
	}
	Point2D middle;
	TacticalMap->Coord_To_Pixel(Coord_Whole(Coord(cell.CellID)), middle);
	middle += Middle_Offset(cell.Overlay) + Point2D(0, ISO_TILE_PIXEL_H / 2 + TacticalRect.Y - LEVEL_PIXEL_H_1 * cell.Height);
	return(Rect(middle.X - SIDE, middle.Y - UP, 2 * SIDE, UP + DOWN));
}


bool LowBridge3D::Draw(CellClass const & cell, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness)
{
	if (!Overlay_Is_Any_Low_Bridge(cell.Overlay)) {
		return(false);
	}
	int const family = int(Low_Bridge_Family(cell.Overlay));
	_Wanted[family] = true;
	if (!Is_Drawn(cell)) {
		return(false);
	}
	if (int(cell.OverlayData) != _Families[family].Drawer) {
		return(true);
	}

	/*
	 * Under the fog a cell is drawn once as it was last seen and once as it is, most often twice the same.
	 */
	static std::unordered_set<int> _drawn;
	static unsigned _picture = 0;
	if (_picture != GpuMesh_Picture()) {
		_picture = GpuMesh_Picture();
		_drawn.clear();
	}
	int const key = (cell.CellID.Y * MAP_CELL_W + cell.CellID.X) * 32 + Low_Bridge_Piece_Index(cell.Overlay);
	if (_drawn.count(key) != 0) {
		return(true);
	}
	// A piece of a repaired bridge may have yet to appear.
	if (!DamageFX::Bridge_Waiting(cell) && !Add(cell, cell.Overlay, 0.0f, 0.0f, xpoint, cliprect, drawer, brightness)) {
		return(false);
	}
	_drawn.insert(key);
	return(true);
}


void LowBridge3D::Draw_Sinking(CellClass const & cell, OverlayType before, float gone, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness)
{
	if (!Is_Drawn(cell) || !Overlay_Is_Any_Low_Bridge(before) || int(cell.OverlayData) != _Families[int(Low_Bridge_Family(before))].Drawer || gone >= 1.0f) {
		return;
	}
	Add(cell, before, gone * float(SINK_PIXELS), gone, xpoint, cliprect, drawer, brightness);
}


int LowBridge3D::Lift_Leptons(CellClass const & cell, int sub_x, int sub_y)
{
	if (!Is_Drawn(cell)) {
		return(LowBridge::Visual_Lift_Leptons(cell.Overlay, sub_x, sub_y));
	}
	int const x = std::clamp(sub_x, 0, CELL_LEPTON - 1);
	int const y = std::clamp(sub_y, 0, CELL_LEPTON - 1);
	switch (Low_Bridge_Piece_Index(cell.Overlay)) {
		case 19: case 20: return(ROAD_LEPTONS * (CELL_LEPTON - 1 - x) / CELL_LEPTON);
		case 21: case 22: return(ROAD_LEPTONS * x / CELL_LEPTON);
		case 23: case 24: return(ROAD_LEPTONS * y / CELL_LEPTON);
		case 25: case 26: return(ROAD_LEPTONS * (CELL_LEPTON - 1 - y) / CELL_LEPTON);
		case 27: case 28: return(0);
		default: return(ROAD_LEPTONS);
	}
}
