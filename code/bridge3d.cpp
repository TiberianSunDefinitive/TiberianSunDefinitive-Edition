/*
 * The stock elevated bridges as models (bridge3d.h): which piece stands for which frame and tile, and their drawing.
 */

#include "always.h"

#include "bridge3d.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "bridgelight.h"
#include "building3d.h"
#include "damagefx.h"
#include "draw.h"
#include "frameprof.h"
#include "globals.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "inline.h"
#include "isotype.h"
#include "lightcon.h"
#include "lowbridge3d.h"
#include "map.h"
#include "meshclip.h"
#include "narrowbridge3d.h"
#include "suspension3d.h"
#include "scenario.h"
#include "tactical.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <unordered_set>
#include <vector>

namespace {

	enum KindType { ROAD, RAIL, KIND_COUNT };

	enum PieceType {
		PIECE_DECK,				// A whole deck cell,
		PIECE_DECK_WORN,		// and one worn elsewhere, so that a row of them is no stamp.
		PIECE_CRACK,			// Cracked at +x,
		PIECE_CRACK_BOTH,		// at both ends.
		PIECE_END,				// Broken off at +x.
		PIECE_HEAD,				// The land is at -x,
		PIECE_HEAD_FAR,			// at +x.
		PIECE_PIER,
		PIECE_PIER_HURT,		// At its +x side,
		PIECE_PIER_HURT_BOTH,	// at both.
		PIECE_PIER_GONE,
		PIECE_HEAP,				// What lies under a piece that came down.
		PIECE_COUNT
	};

	char const * const _PieceNames[PIECE_COUNT] = {
		"DECK", "DECKB", "CRACK", "CRACK2", "END", "HEAD", "HEADFAR", "PIER", "PIERD", "PIERD2", "PIERX", "HEAP"
	};

	/*
	 * A piece runs along the x axis of its model. Quarter turns to the left bring it round: a bridge along cell X takes 0 or 2 of
	 * them, one along cell Y takes 3 or 1.
	 */
	struct PlaceStruct {
		PieceType Piece;
		int Turns;
	};

	PlaceStruct const _DeckPlaces[] = {		// By the frame of the deck's picture, OVERLAYDATA_BRIDGE_*.
		{ PIECE_DECK, 0 }, { PIECE_DECK_WORN, 0 }, { PIECE_DECK, 0 }, { PIECE_DECK_WORN, 0 },
		{ PIECE_CRACK, 2 }, { PIECE_CRACK, 0 }, { PIECE_CRACK_BOTH, 0 }, { PIECE_END, 2 }, { PIECE_END, 0 },
		{ PIECE_DECK, 3 }, { PIECE_DECK_WORN, 3 }, { PIECE_DECK, 3 }, { PIECE_DECK_WORN, 3 },
		{ PIECE_CRACK, 3 }, { PIECE_CRACK, 1 }, { PIECE_CRACK_BOTH, 3 }, { PIECE_END, 3 }, { PIECE_END, 1 }
	};

	/*
	 * The sixteen tiles of either set. The anchor is the sub-tile the model's origin lies in. Kept are the raised pictures that stay,
	 * the cliff on both sides of a western or northern head; the model stands in front of it. Not where _Walled is set.
	 */
	struct TileStruct {
		PlaceStruct Place;
		signed char Wide, High;		// Cells of the tile.
		signed char Anchor;
		signed char Kept[2];
	};

	TileStruct const _Tiles[] = {
		{ { PIECE_HEAD, 0 }, 3, 5, 7, { 13, 4 } },
		{ { PIECE_HEAD, 0 }, 3, 5, 7, { 13, 4 } },
		{ { PIECE_HEAD_FAR, 0 }, 2, 5, 4, { -1, -1 } },
		{ { PIECE_HEAD, 3 }, 5, 3, 7, { 9, 6 } },
		{ { PIECE_HEAD, 3 }, 5, 3, 7, { 9, 6 } },
		{ { PIECE_HEAD_FAR, 3 }, 5, 2, 2, { -1, -1 } },
		{ { PIECE_PIER, 0 }, 2, 5, 4, { -1, -1 } },
		{ { PIECE_PIER_HURT, 2 }, 2, 5, 4, { -1, -1 } },
		{ { PIECE_PIER_HURT, 0 }, 2, 5, 4, { -1, -1 } },
		{ { PIECE_PIER_HURT_BOTH, 0 }, 2, 5, 4, { -1, -1 } },
		{ { PIECE_PIER_GONE, 0 }, 2, 5, 4, { -1, -1 } },
		{ { PIECE_PIER, 3 }, 5, 2, 2, { -1, -1 } },
		{ { PIECE_PIER_HURT, 1 }, 5, 2, 2, { -1, -1 } },
		{ { PIECE_PIER_HURT, 3 }, 5, 2, 2, { -1, -1 } },
		{ { PIECE_PIER_HURT_BOTH, 3 }, 5, 2, 2, { -1, -1 } },
		{ { PIECE_PIER_GONE, 3 }, 5, 2, 2, { -1, -1 } }
	};

	float const DECK_RISE = 48.0f / 0.8660254f;		// Mesh units from the ground to the road: BRIDGE_CELL_HEIGHT levels.
	int const NEARER = 2;							// Rows a piece is nearer than the ground straight under it, as its picture was.
	int const TROUGH_NEARER = 2;					// And the trough of the rail on the land as much again, for it lies a little lower than the road.
	float const TRACK_RISE = 1.85f;					// The high-detail tracks lie so many pixels higher on their tiles than those of 1999.
	int const SCAN_ROWS = 2;						// Rows of cells looked over again each picture, for a map that is being edited.
	int const ROOM_WANTED = 256;					// Fewer places than this left among the picture's models, and the bridges stay pictures.

	std::vector<int> _Supports;					// The anchor cells of the heads and piers, in the order they were found.
	std::unordered_set<int> _Known;				// The same, to look one up.
	bool _HasDeck[KIND_COUNT] = {};
	bool _Ready[KIND_COUNT];
	char const * _ActiveEnding[KIND_COUNT] = { "", "" };
	bool _HasActive[KIND_COUNT] = {};
	bool _Stale = true;
	int _ScanRow = 0;


	int Key(Cell const & cell)
	{
		return(cell.Y * MAP_CELL_W + cell.X);
	}


	Cell Cell_Of(int key)
	{
		return(Cell(key % MAP_CELL_W, key / MAP_CELL_W));
	}


	/*
	 * The entry of _Tiles a cell's tile has, and whose set it is of; NULL for any other tile.
	 */
	TileStruct const * Tile_Of(CellClass const & cell, KindType & kind)
	{
		IsometricTileType const sets[KIND_COUNT] = { IsometricTileTypeClass::BridgeSet, IsometricTileTypeClass::TrainBridgeSet };
		for (int index = 0; index < KIND_COUNT; index++) {
			if (sets[index] == ISOTILE_INVALID) {
				continue;
			}
			int const number = int(cell.ITType) - int(sets[index]);
			if (number >= 0 && number < int(std::size(_Tiles))) {
				kind = KindType(index);
				return(&_Tiles[number]);
			}
		}
		return(NULL);
	}


	bool Is_Anchor(CellClass const & cell)
	{
		KindType kind = ROAD;
		TileStruct const * const tile = Tile_Of(cell, kind);
		return(tile != NULL && int(cell.SubTile) == int(tile->Anchor));
	}


	/*
	 * Calls visit for each cell of the tile that has this anchor, as far as the map still shows the tile there.
	 */
	template <typename Visit> void For_Each_Of_Tile(CellClass const & anchor, TileStruct const & tile, Visit && visit)
	{
		for (int sub = 0; sub < tile.Wide * tile.High; sub++) {
			Cell const at(anchor.CellID.X + sub % tile.Wide - tile.Anchor % tile.Wide, anchor.CellID.Y + sub / tile.Wide - tile.Anchor / tile.Wide);
			if (Map.Is_Valid(at) && Map[at].ITType == anchor.ITType && int(Map[at].SubTile) == sub) {
				visit(Map[at]);
			}
		}
	}


	void Note_Support(CellClass const & cell)
	{
		if (cell.IsBridgeDeck) {
			if (cell.Is_Overlay_Bridge()) {
				_HasDeck[ROAD] = true;
			} else if (cell.Is_Overlay_Rail_Bridge()) {
				_HasDeck[RAIL] = true;
			}
		}
		if (Is_Anchor(cell) && _Known.insert(Key(cell.CellID)).second) {
			_Supports.push_back(Key(cell.CellID));
		}
	}


	/*
	 * Looks for heads and piers: over the whole map when it is a new one, else over a few rows, and drops those that have gone.
	 */
	void Find_Supports(void)
	{
		static ScenarioClass const * _last_scen = NULL;
		static Rect _last_rect;
		static long _last_frame = -1;

		if (_Stale || Scen != _last_scen || Map.MapRect != _last_rect || long(Frame) < _last_frame) {
			_Supports.clear();
			_Known.clear();
			std::fill(std::begin(_HasDeck), std::end(_HasDeck), false);
			_ScanRow = 0;
			Map.For_Each_Cell([](CellClass const & cell) { Note_Support(cell); });
			_Stale = false;
			_last_scen = Scen;
			_last_rect = Map.MapRect;
		} else {
			int const side = std::min(Map.MapRect.Width + Map.MapRect.Height + 1, int(MAP_CELL_W));
			for (int row = 0; row < SCAN_ROWS && side > 0; row++) {
				_ScanRow = (_ScanRow + 1) % side;
				for (int x = 0; x < side; x++) {
					Cell const at(x, _ScanRow);
					if (Map.Is_Valid(at)) {
						Note_Support(Map[at]);
					}
				}
			}
			_Supports.erase(std::remove_if(_Supports.begin(), _Supports.end(), [](int key) {
				Cell const at = Cell_Of(key);
				if (Map.Is_Valid(at) && Is_Anchor(Map[at])) {
					return(false);
				}
				_Known.erase(key);
				return(true);
			}), _Supports.end());
		}
		_last_frame = long(Frame);
	}


	void Name_Piece(GpuMeshInstance & inst, KindType kind, PieceType piece, char const * ending)
	{
		char const * const set = (kind == RAIL) ? "RAIL" : "ROAD";
		std::snprintf(inst.Name, sizeof(inst.Name), "BR3D_%s_%s%s", set, _PieceNames[piece], ending);
		std::snprintf(inst.Path, sizeof(inst.Path), "%s_%s%s.TSM", set, _PieceNames[piece], ending);
	}


	void Name_Piece(GpuMeshInstance & inst, KindType kind, PieceType piece)
	{
		Name_Piece(inst, kind, piece, _ActiveEnding[kind]);
	}


	/*
	 * Is every model of the set there for this theater/snow ending? Asks for all of them, so that none is thrown out for having been off the view.
	 */
	bool Set_Loaded(KindType kind, char const * ending)
	{
		bool all = true;
		GpuMeshInstance inst;
		for (int piece = 0; piece < PIECE_COUNT; piece++) {
			Name_Piece(inst, kind, PieceType(piece), ending);
			all = GpuMesh_Has_Bridge(inst.Name, inst.Path) && all;
		}
		return(all);
	}


	/*
	 * Where a cell's drawing point puts the origin of its model: the middle of the cell's ground. A railway bridge meets its tracks.
	 */
	void Place(GpuMeshInstance & inst, KindType kind, Point2D const & xpoint, int height, Rect const & cliprect)
	{
		float const rise = (kind == RAIL) ? TRACK_RISE : 0.0f;
		inst.DrawX = float(xpoint.X + ISO_TILE_PIXEL_W / 2);
		inst.DrawY = float(xpoint.Y + ISO_TILE_PIXEL_H / 2 - LEVEL_PIXEL_H_1 * height) - rise;
		Set_Mesh_Clip(inst, cliprect);
		inst.ZAdjust = -NEARER - LEVEL_PIXEL_H_1 * height - int(std::ceil(rise));
		inst.SteppedDepthKey = 0x8000 - inst.DrawY + inst.ZAdjust;
	}


	void Light(GpuMeshInstance & inst, LightConvertClass const & drawer, int brightness)
	{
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
		inst.NightWindow = inst.FixtureScale;		// What its lamps light on the road, if the model has it.
	}


	enum PartsType { PARTS_ALL, PARTS_BUT_TROUGH, PARTS_TROUGH };

	/*
	 * Adds a piece. Where its nodes lie along its own x axis is in place; without one it stands as it was built.
	 */
	bool Add(GpuMeshInstance & inst, KindType kind, PlaceStruct const & what, std::function<GpuMeshPose::Mat34(char const *)> const & place = nullptr,
		PartsType parts = PARTS_ALL)
	{
		Name_Piece(inst, kind, what.Piece);
		inst.IsBuilding = true;
		inst.Upright = true;
		inst.UprightTo = DECK_RISE;
		inst.Bridge = true;
		inst.Paved = what.Piece != PIECE_HEAP && what.Piece != PIECE_PIER_GONE;

		int count = 0;
		int parents[GpuMeshPose::RIG_NODES_MAX] = {};
		float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
		char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
		if (!GpuMesh_Node_List(inst.Name, count, parents, pivots, names)) {
			return(false);
		}
		GpuMeshPose::Mat34 const turned = GpuMeshPose::Mat34::RotZ(float(what.Turns) * 1.57079633f);
		GpuMeshPose::Mat34 nodes[GpuMeshPose::RIG_NODES_MAX] = {};
		for (int node = 0; node < count; node++) {
			nodes[node] = place ? GpuMeshPose::Multiply(turned, place(names[node])) : turned;
			// The cut foot of the piers along cell X is filled in along cell Y, as in the pictures.
			if (std::strcmp(names[node], "foot") == 0 && (what.Turns & 1) == 0) {
				inst.PartsLeftOut |= 1u << node;
			}
			if (parts != PARTS_ALL && (std::strcmp(names[node], "trough") == 0) != (parts == PARTS_TROUGH)) {
				inst.PartsLeftOut |= 1u << node;
			}
		}
		inst.Parts = nodes;
		return(GpuMesh_Add_Instance(inst));
	}


	/*
	 * A stable number 0 .. 1 of a cell, so that no two pieces come down alike.
	 */
	float Chance(Cell const & cell, unsigned salt)
	{
		unsigned hash = unsigned(cell.X) * 73856093u ^ unsigned(cell.Y) * 19349663u ^ salt * 83492791u;
		hash = (hash ^ (hash >> 13)) * 1274126177u;
		return(float((hash ^ (hash >> 16)) & 1023u) / 1023.0f);
	}


	PlaceStruct Broken_Piece(CellClass const & cell, PieceType piece)
	{
		return(PlaceStruct{ piece, cell.IsBridgeEastWest ? 0 : 3 });
	}
}


void Bridge3D::Read_Map(void)
{
	_Stale = true;
	std::fill(std::begin(_HasDeck), std::end(_HasDeck), false);
	std::fill(std::begin(_Ready), std::end(_Ready), false);
	std::fill(std::begin(_ActiveEnding), std::end(_ActiveEnding), "");
	std::fill(std::begin(_HasActive), std::end(_HasActive), false);
}


void Bridge3D::Preload_Scenario(void)
{
	if (Scen == NULL || !GpuMesh_Available()) {
		return;
	}
	Find_Supports();
	bool wanted[KIND_COUNT] = { _HasDeck[ROAD], _HasDeck[RAIL] };
	for (int const key : _Supports) {
		KindType kind = ROAD;
		if (Tile_Of(Map[Cell_Of(key)], kind) != NULL) {
			wanted[kind] = true;
		}
	}
	char const * const target = Building3D::Bridge_Ending("BRIDGE");
	for (int kind = 0; kind < KIND_COUNT; kind++) {
		if (wanted[kind]) {
			if (Set_Loaded(KindType(kind), target)) {
				_ActiveEnding[kind] = target;
				_HasActive[kind] = true;
			}
		}
	}
}


void Bridge3D::Update(void)
{
	std::fill(std::begin(_Ready), std::end(_Ready), false);
	if (Scen == NULL || !GpuSprite_Skip_Cpu || !Building3D::Enabled() || GpuSprite_Ghost_Open() || !GpuMesh_Has_Room()) {
		return;
	}
	Find_Supports();
	bool wanted[KIND_COUNT] = { _HasDeck[ROAD], _HasDeck[RAIL] };
	for (int const key : _Supports) {
		KindType kind = ROAD;
		if (Tile_Of(Map[Cell_Of(key)], kind) != NULL) {
			wanted[kind] = true;
		}
	}
	char const * const target = Building3D::Bridge_Ending("BRIDGE");
	bool const room = GpuMesh_Remaining_Room() >= ROOM_WANTED;
	for (int kind = 0; kind < KIND_COUNT; kind++) {
		if (!wanted[kind]) {
			continue;
		}
		if (Set_Loaded(KindType(kind), target)) {
			_ActiveEnding[kind] = target;
			_HasActive[kind] = true;
			_Ready[kind] = room;
		} else if (_HasActive[kind] && std::strcmp(_ActiveEnding[kind], target) != 0
			&& Set_Loaded(KindType(kind), _ActiveEnding[kind])) {
			// Keep the previously resident 3D bridge variant (e.g. summer) as stand-in until all target (_W) pieces load, then swap atomically.
			_Ready[kind] = room;
			FrameProf::Add(FrameProf::S_V_Mesh_Standin_Stage, 1.0);
		}
	}
}


bool Bridge3D::Covers(CellClass const & cell)
{
	KindType kind = ROAD;
	TileStruct const * const tile = Tile_Of(cell, kind);
	int const sub = int(cell.SubTile);
	bool const walled = std::strcmp(_ActiveEnding[kind], "_TKY") == 0;
	if (tile == NULL || !_Ready[kind] || (!walled && (sub == int(tile->Kept[0]) || sub == int(tile->Kept[1])))) {
		return(false);
	}
	Cell const anchor(cell.CellID.X + tile->Anchor % tile->Wide - sub % tile->Wide, cell.CellID.Y + tile->Anchor / tile->Wide - sub / tile->Wide);
	return(_Known.count(Key(anchor)) != 0 && Map[anchor].ITType == cell.ITType);
}


bool Bridge3D::Is_Deck(CellClass const & cell)
{
	return(GpuSprite_Skip_Cpu && cell.IsBridgeDeck && ((cell.Is_Overlay_Bridge() && _Ready[ROAD]) || (cell.Is_Overlay_Rail_Bridge() && _Ready[RAIL])));
}


bool Bridge3D::Span_Is_Model(CellClass const & cell)
{
	CellClass const * const deck = cell.Get_Bridge_Deck_CellClass();
	return(deck != NULL && (Is_Deck(*deck) || NarrowBridge3D::Is_Span(*deck) || Suspension3D::Is_Deck(deck->CellID)));
}


bool Bridge3D::Road_Is_Model(CellClass const & cell, bool on_bridge)
{
	if (on_bridge) {
		return(Span_Is_Model(cell));
	}
	return(Covers(cell) || NarrowBridge3D::Covers(cell) || LowBridge3D::Is_Drawn(cell));
}


bool Bridge3D::Draw_Deck(CellClass const & cell, int frame, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness)
{
	if (!Is_Deck(cell) || frame < 0 || frame >= int(std::size(_DeckPlaces))) {
		return(false);
	}

	/*
	 * Under the fog a cell is drawn once as it was last seen and once as it is.
	 */
	static std::unordered_set<int> _drawn;
	static unsigned _picture = 0;
	if (_picture != GpuMesh_Picture()) {
		_picture = GpuMesh_Picture();
		_drawn.clear();
	}
	if (!_drawn.insert(Key(cell.CellID)).second) {
		return(true);
	}
	if (DamageFX::Wreck_Clearing(cell.CellID) == 0.0f) {
		return(true);		// This piece of a repaired bridge has yet to appear.
	}

	KindType const kind = cell.Is_Overlay_Rail_Bridge() ? RAIL : ROAD;
	GpuMeshInstance inst;
	Place(inst, kind, xpoint, cell.Height, cliprect);
	Light(inst, drawer, brightness);
	return(Add(inst, kind, _DeckPlaces[frame]));
}


bool Bridge3D::Draw_Falling(CellClass const & cell, bool is_rail, float fallen, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness)
{
	KindType const kind = is_rail ? RAIL : ROAD;
	if (!GpuSprite_Skip_Cpu || !_Ready[kind]) {
		return(false);
	}
	GpuMeshInstance inst;
	Place(inst, kind, xpoint, cell.Height, cliprect);
	Light(inst, drawer, brightness);

	/*
	 * The slab drops and leans over, its rails come off it. They turn about the middle of the road.
	 */
	float const drop = DECK_RISE * fallen * fallen;
	float const pitch = (Chance(cell.CellID, 1) - 0.5f) * 0.36f * fallen;
	float const roll = (Chance(cell.CellID, 2) - 0.5f) * 0.10f * fallen;
	auto const place = [&](char const * node) {
		float loose = 0.0f;
		float swing = 0.0f;
		if (std::strncmp(node, "rail", 4) == 0) {
			bool const is_near = node[4] == 'n';
			loose = (5.0f + 6.0f * Chance(cell.CellID, is_near ? 3 : 4)) * fallen;
			swing = (Chance(cell.CellID, is_near ? 5 : 6) - 0.5f) * 0.30f * fallen;
		}
		GpuMeshPose::Mat34 const lean = GpuMeshPose::Multiply(GpuMeshPose::Mat34::RotY(pitch + swing), GpuMeshPose::Mat34::RotX(roll));
		GpuMeshPose::Mat34 const about = GpuMeshPose::Multiply(lean, GpuMeshPose::Mat34::Translation(0.0f, 0.0f, -DECK_RISE));
		return(GpuMeshPose::Multiply(GpuMeshPose::Mat34::Translation(0.0f, 0.0f, DECK_RISE - drop + loose), about));
	};
	return(Add(inst, kind, Broken_Piece(cell, PIECE_CRACK_BOTH), place));
}


bool Bridge3D::Draw_Heap(CellClass const & cell, bool is_rail, float sunk, float gone, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness)
{
	KindType const kind = is_rail ? RAIL : ROAD;
	if (!GpuSprite_Skip_Cpu || !_Ready[kind]) {
		return(false);
	}
	GpuMeshInstance inst;
	Place(inst, kind, xpoint, cell.Height, cliprect);
	Light(inst, drawer, brightness);
	inst.Gone = std::clamp(gone, 0.0f, 1.0f);
	inst.CastShadow = inst.Gone <= 0.0f;
	PlaceStruct what = Broken_Piece(cell, PIECE_HEAP);
	int const along = cell.IsBridgeEastWest ? cell.CellID.X : cell.CellID.Y;
	what.Turns += 2 * (along & 1);
	return(Add(inst, kind, what, [sunk](char const *) { return(GpuMeshPose::Mat34::Translation(0.0f, 0.0f, -sunk / 0.8660254f)); }));
}


void Bridge3D::Draw_Supports(Rect const & cliprect, std::function<bool(Cell const &)> const & shows)
{
	enum { SIDE = 140, UP = 130, DOWN = 80 };		// How far a head or pier with its shadow reaches from its anchor.
	if (!GpuSprite_Skip_Cpu || (!_Ready[ROAD] && !_Ready[RAIL])) {
		return;
	}
	for (int const key : _Supports) {
		CellClass & cell = Map[Cell_Of(key)];
		KindType kind = ROAD;
		TileStruct const * const tile = Tile_Of(cell, kind);
		if (tile == NULL || !_Ready[kind]) {
			continue;
		}
		Point2D pixel;
		TacticalMap->Coord_To_Pixel(Coord_Whole(Coord(cell.CellID)), pixel);
		pixel.X -= ISO_TILE_PIXEL_W / 2;

		/*
		 * The tile lies partly on the ground and partly at the height of the road. The model stands on the ground.
		 */
		int height = cell.Height;
		bool seen = false;
		For_Each_Of_Tile(cell, *tile, [&](CellClass const & part) {
			height = std::min(height, int(part.Height));
			seen = seen || shows(part.CellID);
		});
		Point2D const foot(pixel.X + ISO_TILE_PIXEL_W / 2, pixel.Y + TacticalRect.Y + ISO_TILE_PIXEL_H / 2 - LEVEL_PIXEL_H_1 * height);
		if (!seen || !Intersect(cliprect, Rect(foot.X - SIDE, foot.Y - UP, 2 * SIDE, UP + DOWN)).Is_Valid()) {
			continue;
		}

		if (cell.Drawer == NULL) {
			cell.Init_Drawer();
		}
		LightConvertClass * drawer = cell.Drawer;
		int brightness = cell.Brightness;
		int tile_brightness = cell.TileBrightness;
		int alt_brightness = cell.AltBrightness;
		int red = cell.RedTint;
		int green = cell.GreenTint;
		int blue = cell.BlueTint;
		if (GpuSprite_Light_Frame()) {
			cell.Pick_Gpu_Base_Drawer(drawer, brightness, tile_brightness, alt_brightness, red, green, blue);
			if (drawer == NULL) {
				drawer = cell.Drawer;
			}
		}
		if (drawer == NULL) {
			continue;
		}
		WeatheringState const weathering = Gpu_Weathering_For_Overlay(true, 0, 0, true);
		WeatheringScope const weather(weathering, weathering.active);
		GpuMeshInstance inst;
		Place(inst, kind, pixel, height, cliprect);
		Light(inst, *drawer, BridgeLight::At_Road(tile_brightness, alt_brightness, cell.Height - height, BRIDGE_CELL_HEIGHT));
		if (kind != RAIL || (tile->Place.Piece != PIECE_HEAD && tile->Place.Piece != PIECE_HEAD_FAR)) {
			Add(inst, kind, tile->Place);
			continue;
		}
		GpuMeshInstance trough = inst;
		Add(inst, kind, tile->Place, nullptr, PARTS_BUT_TROUGH);
		trough.ZAdjust -= TROUGH_NEARER;
		trough.SteppedDepthKey -= float(TROUGH_NEARER);
		trough.CastShadow = false;
		Add(trough, kind, tile->Place, nullptr, PARTS_TROUGH);
	}
}
