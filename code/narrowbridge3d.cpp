/*
 * The narrow elevated bridges as models (narrowbridge3d.h):
 * one-lane steel truss (road and railway) and two-lane concrete (road and railway),
 * whole, damaged, falling, torn end stubs, wrecks on land/water/ice, piers and bank heads.
 */

#include "always.h"

#include "narrowbridge3d.h"
#include "suspension3d.h"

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
#include <vector>

namespace {

	enum KindType {
		KIND_TRUSS_ROAD,	// One-lane steel truss road (TRUSS_*).
		KIND_TRUSS_RAIL,	// One-lane steel truss railway (RTRUSS_*).
		KIND_WIDE_ROAD,		// Two-lane concrete road (NROAD_*).
		KIND_WIDE_RAIL,		// Two-lane concrete railway (NRAIL_*).
		KIND_COUNT
	};

	char const * const _KindPrefix[KIND_COUNT] = {
		"TRUSS", "RTRUSS", "NROAD", "NRAIL"
	};

	enum TrussPieceType {
		TP_END,				// Intact sloped end portal bay (portal in node "portal").
		TP_BAY,				// Intact interior Pratt bay (post+strut in node "post").
		TP_MID,				// Intact center X-braced bay (post+strut in node "post").
		TP_ENDD,			// Damaged sloped end portal bay.
		TP_BAYD,			// Damaged interior bay (bent/broken chord & cracked slab).
		TP_MIDD,			// Damaged center bay (blast hole & torn X-bracing).
		TP_STUB,			// Torn end stub left hanging from bank or pier.
		TP_WRECK,			// Collapsed steel truss & concrete rubble on ground/water.
		TP_WRECKB,			// Second wreck variant so long fallen spans do not repeat.
		TP_PIER,			// Plain pitted concrete block pier.
		TP_HEAD,			// West/north bank abutment (land at -x, span starts at x = 0).
		TP_HEADFAR,			// East/south bank abutment (span ends at x = 0, land at +x).
		TP_COUNT
	};

	char const * const _TrussPieceNames[TP_COUNT] = {
		"END", "BAY", "MID", "ENDD", "BAYD", "MIDD", "STUB", "WRECK", "WRECKB", "PIER", "HEAD", "HEADFAR"
	};

	enum WidePieceType {
		WP_DECK,			// Intact two-lane deck cell.
		WP_DECKB,			// Alternate worn whole deck cell.
		WP_CRACK,			// Cracked at +x end (transition cell).
		WP_CRACK2,			// Cracked/damaged at both ends (hit cell and falling piece).
		WP_STUB,			// Torn concrete deck stub with rebar & bent rails at +x break.
		WP_WRECK,			// Collapsed concrete slabs & bent rails on ground/water.
		WP_WRECKB,			// Second wreck variant.
		WP_PIER,			// Narrowed concrete pier with deck, rails, cut foot ("foot" node).
		WP_HEAD,			// West/north bank head (land at -x, deck to +C/2).
		WP_HEADFAR,			// East/south bank head (deck from -C/2, land at +x).
		WP_COUNT
	};

	char const * const _WidePieceNames[WP_COUNT] = {
		"DECK", "DECKB", "CRACK", "CRACK2", "STUB", "WRECK", "WRECKB", "PIER", "HEAD", "HEADFAR"
	};

	struct WidePlaceStruct {
		WidePieceType Piece;
		int Turns;
	};

	// Matches Bridge3D::_DeckPlaces and NHBRDG frame order (OVERLAYDATA_BRIDGE_*).
	WidePlaceStruct const _WideDeckPlaces[] = {
		{ WP_DECK, 0 }, { WP_DECKB, 0 }, { WP_DECK, 0 }, { WP_DECKB, 0 },
		{ WP_CRACK, 2 }, { WP_CRACK, 0 }, { WP_CRACK2, 0 }, { WP_STUB, 2 }, { WP_STUB, 0 },
		{ WP_DECK, 3 }, { WP_DECKB, 3 }, { WP_DECK, 3 }, { WP_DECKB, 3 },
		{ WP_CRACK, 3 }, { WP_CRACK, 1 }, { WP_CRACK2, 3 }, { WP_STUB, 3 }, { WP_STUB, 1 }
	};

	/*
	 * Support tile table for the 6 head/pier pieces within each kind (west, east, EW pier, north, south, NS pier).
	 * Kept lists sub-tiles whose raised picture carries cliff rock beside the bank and stays visible behind the model, except where _Walled is set.
	 */
	struct SupportTileStruct {
		int Piece;			// TP_HEAD/HEADFAR/PIER for truss kinds; WP_HEAD/HEADFAR/PIER for wide kinds.
		int Turns;
		signed char Wide, High;
		signed char Anchor;
		signed char Kept[4];
	};

	SupportTileStruct const _WideTiles[6] = {
		{ WP_HEAD, 0, 3, 4, 7, { 1, 10, -1, -1 } },			// NHRD01 / NHRD25: west head (far cliff 1; near cliff 10).
		{ WP_HEADFAR, 0, 2, 4, 4, { -1, -1, -1, -1 } },		// NHRD02 / NHRD26: east head.
		{ WP_PIER, 0, 2, 4, 4, { -1, -1, -1, -1 } },		// NHRD03 / NHRD27: east-west pier.
		{ WP_HEAD, 3, 4, 3, 6, { 4, 7, -1, -1 } },			// NHRD04 / NHRD28: north head (far cliff 4; near cliff 7).
		{ WP_HEADFAR, 3, 4, 2, 2, { -1, -1, -1, -1 } },		// NHRD05 / NHRD29: south head.
		{ WP_PIER, 3, 4, 2, 2, { -1, -1, -1, -1 } }			// NHRD06 / NHRD30: north-south pier.
	};

	SupportTileStruct const _TrussTiles[6] = {
		{ TP_HEAD, 0, 3, 3, 4, { 1, 2, 7, -1 } },			// NHRD13 / NHRD31: west head (far cliff 1, 2; near cliff 7).
		{ TP_HEADFAR, 0, 2, 3, 2, { 0, -1, -1, -1 } },		// NHRD14 / NHRD32: east head (far cliff 0).
		{ TP_PIER, 0, 2, 3, 2, { -1, -1, -1, -1 } },		// NHRD15 / NHRD33: east-west pier.
		{ TP_HEAD, 3, 3, 3, 4, { 3, 5, 6, -1 } },			// NHRD16 / NHRD34: north head (far cliff 3, 6; near cliff 5).
		{ TP_HEADFAR, 3, 3, 2, 1, { 0, -1, -1, -1 } },		// NHRD17 / NHRD35: south head (far cliff 0).
		{ TP_PIER, 3, 3, 2, 1, { -1, -1, -1, -1 } }			// NHRD18 / NHRD36: north-south pier.
	};

	float const DECK_RISE = 48.0f / 0.8660254f;		// Mesh units from ground to road: BRIDGE_CELL_HEIGHT levels.
	float const TRACK_RISE = 1.85f;					// High-detail railway tracks sit this many pixels higher than 1999.
	int const NEARER = 2;							// Rows a piece is nearer than the ground straight under it.
	int const TROUGH_NEARER = 2;					// Extra bias for the dipped railway trough on landward bank heads.
	int const SCAN_ROWS = 2;						// Rows refreshed each picture, for maps being edited.
	int const ROOM_WANTED = 256;					// Reserve room in the model buffer before swapping from pictures.

	std::vector<int> _Supports;						// Anchor cells of all narrow heads and piers found on the map.
	std::unordered_set<int> _Known;					// Same set, for O(1) lookup from terrain workers.
	bool _Ready[KIND_COUNT] = {};
	char const * _ActiveEnding[KIND_COUNT] = { "", "", "", "" };
	bool _HasActive[KIND_COUNT] = {};
	bool _Stale = true;
	int _ScanRow = 0;


	bool Is_Truss_Kind(KindType kind)
	{
		return(kind == KIND_TRUSS_ROAD || kind == KIND_TRUSS_RAIL);
	}


	bool Is_Rail_Kind(KindType kind)
	{
		return(kind == KIND_TRUSS_RAIL || kind == KIND_WIDE_RAIL);
	}


	int Piece_Count(KindType kind)
	{
		return(Is_Truss_Kind(kind) ? int(TP_COUNT) : int(WP_COUNT));
	}


	char const * Piece_Name(KindType kind, int piece)
	{
		return(Is_Truss_Kind(kind) ? _TrussPieceNames[piece] : _WidePieceNames[piece]);
	}


	KindType Kind_Of_Span(NarrowHigh::SpanStruct const & span)
	{
		if (span.Lanes == 1) {
			return(span.IsRail ? KIND_TRUSS_RAIL : KIND_TRUSS_ROAD);
		}
		return(span.IsRail ? KIND_WIDE_RAIL : KIND_WIDE_ROAD);
	}


	int Key(Cell const & cell)
	{
		return(cell.Y * MAP_CELL_W + cell.X);
	}


	Cell Cell_Of(int key)
	{
		return(Cell(key % MAP_CELL_W, key / MAP_CELL_W));
	}


	float Chance(Cell const & cell, unsigned salt)
	{
		unsigned hash = unsigned(cell.X) * 73856093u ^ unsigned(cell.Y) * 19349663u ^ salt * 83492791u;
		hash = (hash ^ (hash >> 13)) * 1274126177u;
		return(float((hash ^ (hash >> 16)) & 1023u) / 1023.0f);
	}


	/*
	 * Support tile descriptor for NarrowBridgeSet tiles (0..5 wide road, 12..17 truss road, 24..29 wide rail, 30..35 truss rail).
	 * Uses the cell's own ITType (not Plain_Twin), so set-180 suspension bridges are never matched.
	 */
	SupportTileStruct const * Tile_Of(CellClass const & cell, KindType & kind)
	{
		if (IsometricTileTypeClass::NarrowBridgeSet == ISOTILE_INVALID) {
			return(NULL);
		}
		int const num = int(cell.ITType) - int(IsometricTileTypeClass::NarrowBridgeSet);
		if (num >= 0 && num < 6) {
			kind = KIND_WIDE_ROAD;
			return(&_WideTiles[num]);
		}
		if (num >= int(NarrowHigh::TILES) && num < int(NarrowHigh::TILES) + 6) {
			kind = KIND_TRUSS_ROAD;
			return(&_TrussTiles[num - int(NarrowHigh::TILES)]);
		}
		if (num >= int(NarrowHigh::RAIL_FIRST) && num < int(NarrowHigh::RAIL_FIRST) + 6) {
			kind = KIND_WIDE_RAIL;
			return(&_WideTiles[num - int(NarrowHigh::RAIL_FIRST)]);
		}
		if (num >= int(NarrowHigh::RAIL_FIRST) + int(NarrowHigh::RAIL_TILES)
			&& num < int(NarrowHigh::RAIL_FIRST) + 2 * int(NarrowHigh::RAIL_TILES)) {
			kind = KIND_TRUSS_RAIL;
			return(&_TrussTiles[num - int(NarrowHigh::RAIL_FIRST) - int(NarrowHigh::RAIL_TILES)]);
		}
		return(NULL);
	}


	bool Is_Anchor(CellClass const & cell)
	{
		KindType kind = KIND_TRUSS_ROAD;
		SupportTileStruct const * const tile = Tile_Of(cell, kind);
		return(tile != NULL && int(cell.SubTile) == int(tile->Anchor));
	}


	template <typename Visit> void For_Each_Of_Tile(CellClass const & anchor, SupportTileStruct const & tile, Visit && visit)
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
		if (Is_Anchor(cell) && _Known.insert(Key(cell.CellID)).second) {
			_Supports.push_back(Key(cell.CellID));
		}
	}


	void Find_Supports(void)
	{
		static ScenarioClass const * _last_scen = NULL;
		static Rect _last_rect;
		static long _last_frame = -1;

		if (_Stale || Scen != _last_scen || Map.MapRect != _last_rect || long(Frame) < _last_frame) {
			_Supports.clear();
			_Known.clear();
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


	void Name_Piece(GpuMeshInstance & inst, KindType kind, int piece, char const * ending)
	{
		char const * const prefix = _KindPrefix[kind];
		char const * const pname = Piece_Name(kind, piece);
		std::snprintf(inst.Name, sizeof(inst.Name), "BR3D_%s_%s%s", prefix, pname, ending);
		std::snprintf(inst.Path, sizeof(inst.Path), "%s_%s%s.TSM", prefix, pname, ending);
	}


	void Name_Piece(GpuMeshInstance & inst, KindType kind, int piece)
	{
		Name_Piece(inst, kind, piece, _ActiveEnding[kind]);
	}


	/*
	 * Queries every model of this set for this theater/snow ending so none is evicted while off-screen; a set stands in only when 100% loaded.
	 */
	bool Set_Loaded(KindType kind, char const * ending)
	{
		bool all = true;
		GpuMeshInstance inst;
		int const count = Piece_Count(kind);
		for (int piece = 0; piece < count; piece++) {
			Name_Piece(inst, kind, piece, ending);
			all = GpuMesh_Has_Bridge(inst.Name, inst.Path) && all;
		}
		return(all);
	}


	/*
	 * Two-lane bridges put their deck row on the near lane; shifting by half a cell toward the far lane
	 * places the model origin on the exact geometric centerline between the two lanes so every piece is symmetric.
	 */
	Point2D Wide_Center_Shift(bool is_east_west)
	{
		return(is_east_west ? Point2D(ISO_TILE_PIXEL_W / 4, -(ISO_TILE_PIXEL_H / 4))
			: Point2D(-(ISO_TILE_PIXEL_W / 4), -(ISO_TILE_PIXEL_H / 4)));
	}


	void Place(GpuMeshInstance & inst, KindType kind, Point2D const & xpoint, int height, Rect const & cliprect, bool grounded_wreck = false)
	{
		float const rise = (Is_Rail_Kind(kind) && !grounded_wreck) ? TRACK_RISE : 0.0f;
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


	bool Is_Wreck_Piece(KindType kind, int piece)
	{
		if (Is_Truss_Kind(kind)) {
			return(piece == TP_WRECK || piece == TP_WRECKB);
		}
		return(piece == WP_WRECK || piece == WP_WRECKB);
	}


	bool Add(GpuMeshInstance & inst, KindType kind, int piece, int turns,
		char const * omit = nullptr,
		std::function<GpuMeshPose::Mat34(char const *)> const & pose = nullptr,
		PartsType parts = PARTS_ALL)
	{
		Name_Piece(inst, kind, piece);
		bool const is_truss = Is_Truss_Kind(kind);
		bool const is_wreck = Is_Wreck_Piece(kind, piece);
		inst.IsBuilding = true;
		inst.Upright = true;
		inst.UprightTo = DECK_RISE;
		inst.Bridge = true;
		inst.Paved = !is_wreck;

		int count = 0;
		int parents[GpuMeshPose::RIG_NODES_MAX] = {};
		float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
		char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
		if (!GpuMesh_Node_List(inst.Name, count, parents, pivots, names)) {
			return(false);
		}
		GpuMeshPose::Mat34 const turned = GpuMeshPose::Mat34::Quarters_Z(turns & 3);
		GpuMeshPose::Mat34 nodes[GpuMeshPose::RIG_NODES_MAX] = {};
		for (int node = 0; node < count; node++) {
			nodes[node] = pose ? GpuMeshPose::Multiply(turned, pose(names[node])) : turned;
			if (omit != nullptr && std::strcmp(names[node], omit) == 0) {
				inst.PartsLeftOut |= 1u << node;
			}
			// Two-lane concrete heads and piers share Bridge3D's cut foot along cell X, filled in along cell Y.
			if (!is_truss && std::strcmp(names[node], "foot") == 0 && (turns & 1) == 0) {
				inst.PartsLeftOut |= 1u << node;
			}
			if (parts != PARTS_ALL && (std::strcmp(names[node], "trough") == 0) != (parts == PARTS_TROUGH)) {
				inst.PartsLeftOut |= 1u << node;
			}
		}
		inst.Parts = nodes;
		return(GpuMesh_Add_Instance(inst));
	}


	void Emit_Truss_Bay(KindType kind, NarrowHigh::SpanStruct const & span, bool damaged, int bay, int bays,
		Point2D const & at, int height, Rect const & cliprect, LightConvertClass const & drawer, int brightness)
	{
		int const base_turn = span.IsEastWest ? 0 : 3;
		int piece = damaged ? int(TP_BAYD) : int(TP_BAY);
		int dt = 0;
		char const * omit = nullptr;
		if (bay == 0) {
			piece = damaged ? int(TP_ENDD) : int(TP_END);
			dt = 0;
		} else if (bay == bays - 1) {
			piece = damaged ? int(TP_ENDD) : int(TP_END);
			dt = 2;
			if (bays == 2) {
				omit = "portal";
			}
		} else if ((bays & 1) != 0 && bay == (bays - 1) / 2) {
			piece = damaged ? int(TP_MIDD) : int(TP_MID);
			dt = 0;
			if (bay + 1 >= bays - 1) {
				omit = "post";
			}
		} else if (bay < bays / 2) {
			piece = damaged ? int(TP_BAYD) : int(TP_BAY);
			dt = 0;
			if (bay + 1 >= bays - 1) {
				omit = "post";
			}
		} else {
			piece = damaged ? int(TP_BAYD) : int(TP_BAY);
			dt = 2;
			if (bay <= (bays + 1) / 2) {
				omit = "post";
			}
		}

		GpuMeshInstance inst;
		Place(inst, kind, at, height, cliprect);
		Light(inst, drawer, brightness);
		Add(inst, kind, piece, (base_turn + dt) & 3, omit);
	}
}


void NarrowBridge3D::Read_Map(void)
{
	_Stale = true;
	std::fill(std::begin(_Ready), std::end(_Ready), false);
	std::fill(std::begin(_ActiveEnding), std::end(_ActiveEnding), "");
	std::fill(std::begin(_HasActive), std::end(_HasActive), false);
}


void NarrowBridge3D::Preload_Scenario(void)
{
	if (Scen == NULL || !GpuMesh_Available()) {
		return;
	}
	Find_Supports();
	bool wanted[KIND_COUNT] = {};
	for (int const key : _Supports) {
		KindType kind = KIND_TRUSS_ROAD;
		if (Tile_Of(Map[Cell_Of(key)], kind) != NULL) {
			wanted[kind] = true;
		}
	}
	char const * const target = Building3D::Bridge_Ending("NHRD01");
	for (int kind = 0; kind < KIND_COUNT; kind++) {
		if (wanted[kind] && Set_Loaded(KindType(kind), target)) {
			_ActiveEnding[kind] = target;
			_HasActive[kind] = true;
		}
	}
}


void NarrowBridge3D::Update(void)
{
	std::fill(std::begin(_Ready), std::end(_Ready), false);
	if (Scen == NULL || !GpuSprite_Skip_Cpu || !Building3D::Enabled() || GpuSprite_Ghost_Open() || !GpuMesh_Has_Room()) {
		return;
	}
	Find_Supports();
	bool wanted[KIND_COUNT] = {};
	for (int const key : _Supports) {
		KindType kind = KIND_TRUSS_ROAD;
		if (Tile_Of(Map[Cell_Of(key)], kind) != NULL) {
			wanted[kind] = true;
		}
	}
	char const * const target = Building3D::Bridge_Ending("NHRD01");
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
			// Keep summer/previous 3D narrow bridge resident as stand-in until all target (_W) pieces load, then swap atomically.
			_Ready[kind] = room;
			FrameProf::Add(FrameProf::S_V_Mesh_Standin_Stage, 1.0);
		}
	}
}


bool NarrowBridge3D::Covers(CellClass const & cell, bool replace_bank)
{
	if (Suspension3D::Covers(cell)) {
		return(true);
	}
	KindType kind = KIND_TRUSS_ROAD;
	SupportTileStruct const * const tile = Tile_Of(cell, kind);
	if (tile == NULL || !_Ready[kind]) {
		return(false);
	}
	int const sub = int(cell.SubTile);
	bool const walled = std::strcmp(_ActiveEnding[kind], "_TKY") == 0;
	for (signed char const kept : tile->Kept) {
		if (!replace_bank && !walled && kept >= 0 && sub == int(kept)) {
			return(false);
		}
	}
	Cell const anchor(cell.CellID.X + tile->Anchor % tile->Wide - sub % tile->Wide, cell.CellID.Y + tile->Anchor / tile->Wide - sub / tile->Wide);
	return(_Known.count(Key(anchor)) != 0 && Map[anchor].ITType == cell.ITType);
}


bool NarrowBridge3D::Draw_Truss(CellClass const & cell, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness)
{
	if (!GpuSprite_Skip_Cpu) {
		return(false);
	}
	NarrowHigh::SpanStruct span;
	if (!NarrowHigh::Span_At(cell.CellID, span) || span.Lanes != 1 || span.IsHung || !span.IsWhole) {
		return(false);
	}
	KindType const kind = Kind_Of_Span(span);
	if (!_Ready[kind] || GpuMesh_Remaining_Room() < 2) {
		return(false);
	}
	if (DamageFX::Wreck_Clearing(cell.CellID) == 0.0f) {
		return(true);		// Repair has not yet put this piece back visually.
	}

	bool damaged = false;
	int const damaged_data = span.IsEastWest ? OVERLAYDATA_BRIDGE_EW_DAMAGED : OVERLAYDATA_BRIDGE_NS_DAMAGED;
	Cell const step_cell = span.Step();
	for (int k = 1; k <= span.Length; k++) {
		Cell const at = span.From + Cell(step_cell.X * k, step_cell.Y * k);
		if (Map.Is_Valid(at) && Map[at].OverlayData == damaged_data) {
			damaged = true;
			break;
		}
	}

	static std::unordered_set<int> _drawn;
	static unsigned _picture = 0;
	if (_picture != GpuMesh_Picture()) {
		_picture = GpuMesh_Picture();
		_drawn.clear();
	}

	int const bays = span.Length + 1;
	int const slice = span.IsEastWest ? cell.CellID.X - span.From.X : cell.CellID.Y - span.From.Y;
	Point2D const half(span.IsEastWest ? (ISO_TILE_PIXEL_W / 4) : -(ISO_TILE_PIXEL_W / 4), ISO_TILE_PIXEL_H / 4);
	int const from_key = Key(span.From);

	for (int side = 0; side < 2; side++) {
		int const bay = (side == 0) ? (slice - 1) : slice;
		if (bay < 0 || bay >= bays) {
			continue;
		}
		if (!_drawn.insert(from_key * 64 + bay).second) {
			continue;
		}
		int const sign = (side == 0) ? -1 : 1;
		Point2D const at = xpoint + Point2D(sign * half.X, sign * half.Y);
		Emit_Truss_Bay(kind, span, damaged, bay, bays, at, cell.Height, cliprect, drawer, brightness);
	}
	return(true);
}


namespace {
	bool Wide_Deck_Span(CellClass const & cell, NarrowHigh::SpanStruct & span)
	{
		return(GpuSprite_Skip_Cpu && cell.IsBridgeDeck && Overlay_Is_Narrow_High_Bridge(cell.Overlay) && !Overlay_Is_Truss(cell.Overlay)
			&& NarrowHigh::Span_At(cell.CellID, span) && span.Lanes == 2 && !span.IsHung && _Ready[Kind_Of_Span(span)]);
	}
}


bool NarrowBridge3D::Is_Deck(CellClass const & cell)
{
	NarrowHigh::SpanStruct span;
	return(Wide_Deck_Span(cell, span));
}


bool NarrowBridge3D::Is_Span(CellClass const & deck)
{
	NarrowHigh::SpanStruct span;
	return(GpuSprite_Skip_Cpu && deck.IsBridgeDeck && Overlay_Is_Narrow_High_Bridge(deck.Overlay) && NarrowHigh::Span_At(deck.CellID, span)
		&& !span.IsHung && (span.Lanes == 2 || (span.Lanes == 1 && span.IsWhole)) && _Ready[Kind_Of_Span(span)]);
}


bool NarrowBridge3D::Draw_Deck(CellClass const & cell, int frame, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness)
{
	NarrowHigh::SpanStruct span;
	if (!Wide_Deck_Span(cell, span)) {
		return(false);
	}
	KindType const kind = Kind_Of_Span(span);
	int const raw_frame = span.IsRail ? (frame - int(NarrowHigh::RAIL_DECK_FRAMES)) : frame;
	if (raw_frame < 0 || raw_frame >= int(std::size(_WideDeckPlaces))) {
		return(false);
	}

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
		return(true);
	}

	Point2D const at = xpoint + Wide_Center_Shift(span.IsEastWest);
	GpuMeshInstance inst;
	Place(inst, kind, at, cell.Height, cliprect);
	Light(inst, drawer, brightness);
	WidePlaceStruct const & what = _WideDeckPlaces[raw_frame];
	return(Add(inst, kind, int(what.Piece), what.Turns));
}


bool NarrowBridge3D::Draw_Fallen(CellClass const & cell, NarrowHigh::SpanStruct const & span, int index, float clearing,
	Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness)
{
	enum { SINK = 7, SINK_WATER = 12 };
	if (!GpuSprite_Skip_Cpu || span.IsHung || (span.Lanes != 1 && span.Lanes != 2)) {
		return(false);
	}
	KindType const kind = Kind_Of_Span(span);
	if (!_Ready[kind] || GpuMesh_Remaining_Room() < 3) {
		return(false);
	}

	static std::unordered_set<int> _drawn;
	static unsigned _picture = 0;
	if (_picture != GpuMesh_Picture()) {
		_picture = GpuMesh_Picture();
		_drawn.clear();
	}
	if (!_drawn.insert(Key(cell.CellID)).second) {
		return(true);
	}

	WeatheringState const weathering = Gpu_Weathering_For_Overlay(true, 0, 0, true);
	WeatheringScope const weather(weathering, weathering.active);

	bool const is_truss = Is_Truss_Kind(kind);
	int const base_turn = span.IsEastWest ? 0 : 3;
	Point2D const at = is_truss ? xpoint : (xpoint + Wide_Center_Shift(span.IsEastWest));
	float const age = cell.IsBridgeDeck ? 1.0e6f : NarrowHigh::Fall_Age(span, index);

	if (age < float(NarrowHigh::FALL_FRAMES)) {
		float const fallen = std::max(age, 0.0f) / float(NarrowHigh::FALL_FRAMES);
		float const drop = DECK_RISE * fallen * fallen;
		float const pitch = (Chance(cell.CellID, 1) - 0.5f) * (is_truss ? 0.24f : 0.36f) * fallen;
		float const roll = (Chance(cell.CellID, 2) - 0.5f) * (is_truss ? 0.14f : 0.10f) * fallen;
		auto const pose = [&](char const * node) {
			float loose = 0.0f;
			float swing = 0.0f;
			if (!is_truss && std::strncmp(node, "rail", 4) == 0) {
				bool const is_near = node[4] == 'n';
				loose = (5.0f + 6.0f * Chance(cell.CellID, is_near ? 3 : 4)) * fallen;
				swing = (Chance(cell.CellID, is_near ? 5 : 6) - 0.5f) * 0.30f * fallen;
			}
			GpuMeshPose::Mat34 const lean = GpuMeshPose::Multiply(GpuMeshPose::Mat34::RotY(pitch + swing), GpuMeshPose::Mat34::RotX(roll));
			GpuMeshPose::Mat34 const about = GpuMeshPose::Multiply(lean, GpuMeshPose::Mat34::Translation(0.0f, 0.0f, -DECK_RISE));
			return(GpuMeshPose::Multiply(GpuMeshPose::Mat34::Translation(0.0f, 0.0f, DECK_RISE - drop + loose), about));
		};
		GpuMeshInstance inst;
		Place(inst, kind, at, cell.Height, cliprect);
		Light(inst, drawer, brightness);
		if (is_truss) {
			bool const mid = (index == span.Length / 2);
			Add(inst, kind, mid ? int(TP_MIDD) : int(TP_BAYD), base_turn, nullptr, pose);
		} else {
			Add(inst, kind, int(WP_CRACK2), base_turn, nullptr, pose);
		}
	} else {
		bool const sinks = NarrowHigh::Sinks_At(cell);
		if (!sinks || age < float(NarrowHigh::FALL_FRAMES + NarrowHigh::SINK_FRAMES)) {
			float const gone = sinks ? (age - float(NarrowHigh::FALL_FRAMES)) / float(NarrowHigh::SINK_FRAMES) : clearing;
			float const sunk = std::clamp(gone, 0.0f, 1.0f) * float(sinks ? SINK_WATER : SINK);
			GpuMeshInstance inst;
			Place(inst, kind, at, cell.Height, cliprect, true);
			Light(inst, drawer, brightness);
			inst.Gone = std::clamp(gone, 0.0f, 1.0f);
			inst.CastShadow = inst.Gone <= 0.0f;
			int const along = span.IsEastWest ? cell.CellID.X : cell.CellID.Y;
			int const turns = (base_turn + 2 * ((along >> 1) & 1)) & 3;
			int const wreck_piece = is_truss
				? ((index & 1) ? int(TP_WRECKB) : int(TP_WRECK))
				: ((index & 1) ? int(WP_WRECKB) : int(WP_WRECK));
			Add(inst, kind, wreck_piece, turns, nullptr,
				[sunk](char const *) { return(GpuMeshPose::Mat34::Translation(0.0f, 0.0f, -sunk / 0.8660254f)); });
		}
	}

	// Torn stubs hanging off the bank or pier at either end of the collapsed span, while not yet being cleared by repair.
	Point2D const half(span.IsEastWest ? (ISO_TILE_PIXEL_W / 4) : -(ISO_TILE_PIXEL_W / 4), ISO_TILE_PIXEL_H / 4);
	for (int end = 0; end < 2 && clearing <= 0.0f; end++) {
		if (index != (end == 0 ? 0 : span.Length - 1)) {
			continue;
		}
		int const turns = (base_turn + (end == 0 ? 0 : 2)) & 3;
		Point2D const stub_at = is_truss
			? (xpoint + Point2D((end == 0 ? -1 : 1) * half.X, (end == 0 ? -1 : 1) * half.Y))
			: at;
		GpuMeshInstance inst;
		Place(inst, kind, stub_at, cell.Height, cliprect);
		Light(inst, drawer, brightness);
		Add(inst, kind, is_truss ? int(TP_STUB) : int(WP_STUB), turns);
	}
	return(true);
}


void NarrowBridge3D::Draw_Supports(Rect const & cliprect, std::function<bool(Cell const &)> const & shows)
{
	enum { SIDE = 140, UP = 130, DOWN = 80 };
	if (!GpuSprite_Skip_Cpu) {
		return;
	}
	bool any = false;
	for (bool const r : _Ready) {
		any = any || r;
	}
	if (!any) {
		return;
	}

	for (int const key : _Supports) {
		CellClass & cell = Map[Cell_Of(key)];
		KindType kind = KIND_TRUSS_ROAD;
		SupportTileStruct const * const tile = Tile_Of(cell, kind);
		if (tile == NULL || !_Ready[kind]) {
			continue;
		}
		Point2D pixel;
		TacticalMap->Coord_To_Pixel(Coord_Whole(Coord(cell.CellID)), pixel);
		pixel.X -= ISO_TILE_PIXEL_W / 2;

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
		bool const is_ew = (tile->Turns & 1) == 0;
		Point2D const at = Is_Truss_Kind(kind) ? pixel : (pixel + Wide_Center_Shift(is_ew));
		GpuMeshInstance inst;
		Place(inst, kind, at, height, cliprect);
		Light(inst, *drawer, BridgeLight::At_Road(tile_brightness, alt_brightness, cell.Height - height, BRIDGE_CELL_HEIGHT));

		bool const is_head = Is_Truss_Kind(kind)
			? (tile->Piece == TP_HEAD || tile->Piece == TP_HEADFAR)
			: (tile->Piece == WP_HEAD || tile->Piece == WP_HEADFAR);
		if (!Is_Rail_Kind(kind) || !is_head) {
			Add(inst, kind, tile->Piece, tile->Turns);
			continue;
		}
		// Railway heads dip their trough below the land road height; draw the trough slightly nearer so ground diamonds never poke through.
		GpuMeshInstance trough = inst;
		Add(inst, kind, tile->Piece, tile->Turns, nullptr, nullptr, PARTS_BUT_TROUGH);
		trough.ZAdjust -= TROUGH_NEARER;
		trough.SteppedDepthKey -= float(TROUGH_NEARER);
		trough.CastShadow = false;
		Add(trough, kind, tile->Piece, tile->Turns, nullptr, nullptr, PARTS_TROUGH);
	}
}
