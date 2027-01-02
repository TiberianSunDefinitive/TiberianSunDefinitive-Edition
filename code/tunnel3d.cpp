/*
 * The mouths of the stock tunnels as models (tunnel3d.h): where they are, what they stand for, and their drawing.
 */

#include "always.h"

#include "tunnel3d.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "building3d.h"
#include "cliff3d.h"
#include "damagefx.h"
#include "draw.h"
#include "frameprof.h"
#include "globals.h"
#include "gpulight.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "inline.h"
#include "isotype.h"
#include "lightcon.h"
#include "map.h"
#include "meshclip.h"
#include "ramp.hh"
#include "scenario.h"
#include "tactical.h"
#include "tunnelset.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <unordered_set>
#include <vector>

namespace {

	/*
	 * The four floors, in the order of tunnelset.h. A model's origin is the middle of the axis cell of the tunnel's own land, at the
	 * height of the road. The side piece of a mouth that opens towards the viewer lies Side cells further along the cliff.
	 */
	struct MouthStruct {
		char const * Name;
		signed char Wide, High;		// Cells of the tile.
		signed char Anchor;			// The sub-tile the origin lies in.
		signed char HillX, HillY;	// From the anchor to the first cell of the hill behind it.
	};

	MouthStruct const _Mouths[TunnelSet::FLOORS] = {
		{ "W", 3, 5, 6, 3, 0 },
		{ "N", 5, 3, 2, 0, 3 },
		{ "E", 3, 4, 6, -1, 0 },
		{ "S", 4, 3, 2, 0, -1 }
	};

	enum { SIDE_ALONG = 4, SIDE_LONG = 3 };			// Where the side piece begins and how many cells it has.
	enum PartType { PART_BODY, PART_TOP, PART_COUNT };

	/*
	 * Rows a part is nearer than the ground straight under it. The walls and the rock are as near as they are. The roof is a good
	 * deal nearer: a walker that goes in reaches higher than the roof, and its head would stand out of the hill.
	 */
	int const _Nearer[PART_COUNT] = { 5, 20 };

	int const HILL_LEVELS = 4;						// How far the hill stands above the road.
	int const SCAN_ROWS = 2;						// Rows of cells looked over again each picture, for a map that is being edited.
	int const ROOM_WANTED = 128;					// Fewer places than this left among the picture's models, and the mouths stay pictures.

	std::vector<int> _Anchors;						// The anchor cells of the mouths, in the order they were found.
	std::unordered_set<int> _Known;					// The same, to look one up.
	bool _Ready = false;
	char const * _ActiveEnding = "";				// Building3D::Bridge_Ending currently displayed.
	bool _HasActive = false;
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
	 * The piece of a stock tunnel a cell's tile is, NO_PIECE for any other tile.
	 */
	int Piece_Of(CellClass const & cell)
	{
		if (cell.ITType == ISOTILE_NONE || cell.ITType == ISOTILE_INVALID || IsometricTileTypeClass::Further_Set(cell.ITType) >= 0) {
			return(TunnelSet::NO_PIECE);
		}
		return(IsometricTileTypeClass::Tunnel_At(cell.ITType).Piece);
	}


	/*
	 * The anchor of the mouth whose floor or side piece a cell is, as far as its tile tells. False for any other cell.
	 */
	bool Anchor_Of(CellClass const & cell, Cell & anchor)
	{
		int const piece = Piece_Of(cell);
		if (piece == TunnelSet::NO_PIECE) {
			return(false);
		}
		int const sub = int(cell.SubTile);
		int floor = piece;
		int x = 0;
		int y = 0;
		if (piece == TunnelSet::SIDE_OF_EAST) {
			floor = TunnelSet::OPEN_EAST;
			x = sub;
			y = SIDE_ALONG;
		} else if (piece == TunnelSet::SIDE_OF_SOUTH) {
			floor = TunnelSet::OPEN_SOUTH;
			x = SIDE_ALONG;
			y = sub;
		} else {
			x = sub % _Mouths[floor].Wide;
			y = sub / _Mouths[floor].Wide;
		}
		MouthStruct const & mouth = _Mouths[floor];
		anchor = Cell(cell.CellID.X - x + mouth.Anchor % mouth.Wide, cell.CellID.Y - y + mouth.Anchor / mouth.Wide);
		return(true);
	}


	/*
	 * Is this the anchor of a whole mouth? One that a map has cut keeps its tiles.
	 */
	bool Is_Mouth(CellClass const & cell)
	{
		int const floor = Piece_Of(cell);
		if (floor < 0 || floor >= TunnelSet::FLOORS || int(cell.SubTile) != int(_Mouths[floor].Anchor)) {
			return(false);
		}
		MouthStruct const & mouth = _Mouths[floor];
		for (int sub = 0; sub < mouth.Wide * mouth.High; sub++) {
			Cell const at(cell.CellID.X + sub % mouth.Wide - mouth.Anchor % mouth.Wide, cell.CellID.Y + sub / mouth.Wide - mouth.Anchor / mouth.Wide);
			if (!Map.Is_Valid(at) || Map[at].ITType != cell.ITType || int(Map[at].SubTile) != sub) {
				return(false);
			}
		}
		return(true);
	}


	void Note_Mouth(CellClass const & cell)
	{
		if (Is_Mouth(cell) && _Known.insert(Key(cell.CellID)).second) {
			_Anchors.push_back(Key(cell.CellID));
		}
	}


	/*
	 * Looks for mouths: over the whole map when it is a new one, else over a few rows, and drops those that have gone.
	 */
	void Find_Mouths(void)
	{
		static ScenarioClass const * _last_scen = NULL;
		static Rect _last_rect;
		static long _last_frame = -1;

		if (_Stale || Scen != _last_scen || Map.MapRect != _last_rect || long(Frame) < _last_frame) {
			_Anchors.clear();
			_Known.clear();
			_ScanRow = 0;
			Map.For_Each_Cell([](CellClass const & cell) { Note_Mouth(cell); });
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
						Note_Mouth(Map[at]);
					}
				}
			}
			_Anchors.erase(std::remove_if(_Anchors.begin(), _Anchors.end(), [](int key) {
				Cell const at = Cell_Of(key);
				if (Map.Is_Valid(at) && Is_Mouth(Map[at])) {
					return(false);
				}
				_Known.erase(key);
				return(true);
			}), _Anchors.end());
		}
		_last_frame = long(Frame);
	}


	void Name_Part(GpuMeshInstance & inst, int floor, int part, char const * ending)
	{
		char const * const top = (part == PART_TOP) ? "_TOP" : "";
		std::snprintf(inst.Name, sizeof(inst.Name), "TUN3D_%s%s%s", _Mouths[floor].Name, top, ending);
		std::snprintf(inst.Path, sizeof(inst.Path), "TUN_%s%s%s.TSM", _Mouths[floor].Name, top, ending);
	}


	void Name_Part(GpuMeshInstance & inst, int floor, int part)
	{
		Name_Part(inst, floor, part, _ActiveEnding);
	}


	/*
	 * Is every model there for this theater/snow ending? Asks for all of them, so that none is thrown out for having been off the view.
	 */
	bool Set_Loaded(char const * ending)
	{
		bool all = true;
		GpuMeshInstance inst;
		for (int floor = 0; floor < TunnelSet::FLOORS; floor++) {
			for (int part = 0; part < PART_COUNT; part++) {
				Name_Part(inst, floor, part, ending);
				all = GpuMesh_Has_Bridge(inst.Name, inst.Path) && all;
			}
		}
		return(all);
	}


	/*
	 * The light of a cell as its raised picture takes it.
	 */
	LightConvertClass * Light_Of(CellClass & cell, int & brightness)
	{
		if (cell.Drawer == NULL) {
			cell.Init_Drawer();
		}
		LightConvertClass * drawer = cell.Drawer;
		brightness = cell.AltBrightness;
		if (GpuSprite_Light_Frame()) {
			int plain = cell.Brightness;
			int tile = cell.TileBrightness;
			int red = cell.RedTint;
			int green = cell.GreenTint;
			int blue = cell.BlueTint;
			cell.Pick_Gpu_Base_Drawer(drawer, plain, tile, brightness, red, green, blue);
			if (drawer == NULL) {
				drawer = cell.Drawer;
			}
		}
		return(drawer);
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
		inst.NightWindow = inst.FixtureScale;
	}


	/*
	 * Adds one part of a mouth, its origin at this point of the view.
	 */
	void Add(GpuMeshInstance & inst, Cell const & anchor, int floor, int part, Point2D const & foot, int height, Rect const & cliprect)
	{
		Name_Part(inst, floor, part);
		inst.IsBuilding = true;
		inst.Upright = true;
		inst.Adjoins = true;
		inst.GroundShadowOff = true;		// The hill behind it throws the shadow (docs/gpu_lighting.md); the road under the roof is painted dark.
		inst.DrawX = float(foot.X);
		inst.DrawY = float(foot.Y);
		Set_Mesh_Clip(inst, cliprect);
		inst.ZAdjust = -_Nearer[part] - LEVEL_PIXEL_H_1 * height;
		inst.SteppedDepthKey = 0x8000 - inst.DrawY + inst.ZAdjust;

		int count = 0;
		int parents[GpuMeshPose::RIG_NODES_MAX] = {};
		float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
		char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
		if (!GpuMesh_Node_List(inst.Name, count, parents, pivots, names)) {
			return;
		}
		GpuMeshPose::Mat34 nodes[GpuMeshPose::RIG_NODES_MAX] = {};
		for (int node = 0; node < count; node++) {
			nodes[node] = GpuMeshPose::Mat34::RotZ(0.0f);
		}
		inst.Parts = nodes;
		if ((floor == TunnelSet::OPEN_EAST || floor == TunnelSet::OPEN_SOUTH)
			&& Cliff3D::Draw_Joined_Tunnel(anchor, floor == TunnelSet::OPEN_EAST, part == PART_TOP, inst)) return;
		GpuMesh_Add_Instance(inst);
	}
}


void Tunnel3D::Read_Map(void)
{
	_Stale = true;
	_Ready = false;
	_ActiveEnding = "";
	_HasActive = false;
}


void Tunnel3D::Preload_Scenario(void)
{
	if (Scen == NULL || !GpuMesh_Available()) {
		return;
	}
	Find_Mouths();
	if (_Anchors.empty()) {
		return;
	}
	char const * const target = Building3D::Bridge_Ending("TUNNEL01");
	if (Set_Loaded(target)) {
		_ActiveEnding = target;
		_HasActive = true;
	}
}


void Tunnel3D::Update(void)
{
	_Ready = false;
	if (Scen == NULL || !GpuSprite_Skip_Cpu || !Building3D::Enabled() || GpuSprite_Ghost_Open() || !GpuMesh_Has_Room()) {
		return;
	}
	Find_Mouths();
	if (_Anchors.empty()) {
		return;
	}
	char const * const target = Building3D::Bridge_Ending("TUNNEL01");
	bool const room = GpuMesh_Remaining_Room() >= ROOM_WANTED;
	if (Set_Loaded(target)) {
		_ActiveEnding = target;
		_HasActive = true;
		_Ready = room;
	} else if (_HasActive && std::strcmp(_ActiveEnding, target) != 0 && Set_Loaded(_ActiveEnding)) {
		// Keep previously loaded summer/winter 3D tunnel mouths resident as stand-in until all target (_W) pieces load.
		_Ready = room;
		FrameProf::Add(FrameProf::S_V_Mesh_Standin_Stage, 1.0);
	}
}


bool Tunnel3D::Has_Separate_Sides(void)
{
	if (!_Ready) return false;
	GpuMeshInstance inst;
	for (int const floor : { TunnelSet::OPEN_SOUTH, TunnelSet::OPEN_EAST }) {
		Name_Part(inst, floor, PART_BODY);
		if (!GpuMesh_Has_Tunnel_Shell(inst.Name)) return false;
	}
	return true;
}


bool Tunnel3D::Covers(CellClass const & cell)
{
	Cell anchor;
	return(_Ready && Anchor_Of(cell, anchor) && _Known.count(Key(anchor)) != 0);
}


bool Tunnel3D::Roof_Covered(Cell const & at, int number)
{
	for (int y = 0; _Ready && y <= 2; ++y) {
		for (int x = 0; x <= 2; ++x) {
			Cell const near_cell(at.X + x, at.Y + y);
			if (Map.Is_Valid(near_cell) && Piece_Of(Map[near_cell]) == number - 1 && Covers(Map[near_cell])) {
				return(true);
			}
		}
	}
	return(false);
}


bool Tunnel3D::Lid(CellClass const & cell, int & height, Cell & from)
{
	int const piece = _Ready ? Piece_Of(cell) : TunnelSet::NO_PIECE;
	if (piece == TunnelSet::NO_PIECE) {
		return(false);
	}

	// Continue the upper ground as far as the concrete on either side of the hill.
	bool const side = piece == TunnelSet::SIDE_OF_EAST || piece == TunnelSet::SIDE_OF_SOUTH;
	int const floor = side ? (piece == TunnelSet::SIDE_OF_EAST ? TunnelSet::OPEN_EAST : TunnelSet::OPEN_SOUTH) : piece;
	bool const front = floor == TunnelSet::OPEN_EAST || floor == TunnelSet::OPEN_SOUTH;
	bool const east_west = floor == TunnelSet::OPEN_WEST || floor == TunnelSet::OPEN_EAST;
	MouthStruct const & mouth = _Mouths[floor];
	int const x = int(cell.SubTile) % mouth.Wide;
	int const y = int(cell.SubTile) / mouth.Wide;
	int const into = side ? int(cell.SubTile) : (east_west ? x : y);
	int const along = side ? SIDE_ALONG : (east_west ? y : x);
	if (into != (front ? 0 : std::min(mouth.Wide, mouth.High) - 1)) {
		return(false);
	}
	Cell anchor;
	if (!Anchor_Of(cell, anchor) || _Known.count(Key(anchor)) == 0 || cell.Height != Map[anchor].Height) {
		return(false);
	}

	/*
	 * The nearest ground of the hill's own height, seen from the row behind the mouth. Where the hill goes on rising there is none:
	 * then level ground further up, which looks the same. At the far end of a rear mouth, where the concrete is over, its straight
	 * edge would stand out against the low ground behind it.
	 */
	height = int(cell.Height) + HILL_LEVELS;
	for (bool const above : { false, true }) {
		if (above && !front && along == 0) {
			break;
		}
		for (int away = 0; away < 3; away++) {
			for (int step = 0; step <= 2 * std::max(mouth.Wide, mouth.High); step++) {
				int const aside = along + ((step & 1) ? (step + 1) / 2 : -(step / 2));
				int const deep = (front ? -1 : 1) * (1 + away);
				Cell const at = east_west
					? Cell(cell.CellID.X + deep, cell.CellID.Y + aside - along)
					: Cell(cell.CellID.X + aside - along, cell.CellID.Y + deep);
				if (Map.Is_Valid(at) && (above ? int(Map[at].Height) > height : int(Map[at].Height) == height) && Map[at].Ramp == RAMP_NONE
					&& Map[at].Land_Type() != LAND_ROCK && Map[at].Land_Type() != LAND_WATER && Map[at].Overlay == OVERLAY_NONE
					&& Piece_Of(Map[at]) == TunnelSet::NO_PIECE) {
					from = at;
					return(true);
				}
			}
		}
	}
	return(false);
}


void Tunnel3D::Draw(Rect const & cliprect, std::function<bool(Cell const &)> const & shows)
{
	enum { SIDE = 170, UP = 130, DOWN = 130 };		// How far a mouth reaches from its anchor.
	if (!GpuSprite_Skip_Cpu || !_Ready) {
		return;
	}
	for (int const key : _Anchors) {
		CellClass & cell = Map[Cell_Of(key)];
		int const floor = Piece_Of(cell);
		if (floor < 0 || floor >= TunnelSet::FLOORS) {
			continue;
		}
		MouthStruct const & mouth = _Mouths[floor];
		bool seen = false;
		for (int sub = 0; sub < mouth.Wide * mouth.High && !seen; sub++) {
			seen = shows(Cell(cell.CellID.X + sub % mouth.Wide - mouth.Anchor % mouth.Wide, cell.CellID.Y + sub / mouth.Wide - mouth.Anchor / mouth.Wide));
		}
		Point2D pixel;
		TacticalMap->Coord_To_Pixel(Coord_Whole(Coord(cell.CellID)), pixel);
		int const height = int(cell.Height);
		Point2D const foot(pixel.X, pixel.Y + ISO_TILE_PIXEL_H / 2 - LEVEL_PIXEL_H_1 * height);
		if (!seen || !Intersect(cliprect, Rect(foot.X - SIDE, foot.Y + TacticalRect.Y - UP, 2 * SIDE, UP + DOWN)).Is_Valid()) {
			continue;
		}

		int brightness = 0;
		LightConvertClass * const drawer = Light_Of(cell, brightness);
		if (drawer == NULL) {
			continue;
		}

		/*
		 * Higher ground is lighter. The mouth reaches from the road to the hill and takes the middle of the two.
		 */
		Cell const above(cell.CellID.X + mouth.HillX, cell.CellID.Y + mouth.HillY);
		if (Map.Is_Valid(above) && int(Map[above].Height) == height + HILL_LEVELS) {
			int hill = 0;
			if (Light_Of(Map[above], hill) != NULL) {
				brightness = (brightness + hill) / 2;
			}
		}
		WeatheringState const weathering = Gpu_Weathering_For_Overlay(true, 0, 0, true);
		WeatheringScope const weather(weathering, weathering.active);
		for (int part = 0; part < PART_COUNT; part++) {
			GpuMeshInstance inst;
			Light(inst, *drawer, brightness);
			Add(inst, cell.CellID, floor, part, foot, height, cliprect);
		}
	}
}


void Tunnel3D::Collect_Night_Lights(float night, float zpx, void (*add_light)(GpuWorldLight const &, void const *))
{
	/*
	 * Client-only dynamic night lighting for viewer-facing 3D tunnel mouths (OPEN_EAST, OPEN_SOUTH).
	 * Lamp coordinates match the baked fixtures in source3d/light/lamps.py (1 cell = 33.9411255 mesh units).
	 * Winter ("_W") and unbaked theater variants are skipped until they carry lamp fixtures.
	 *
	 * Roof-bleed invariants (fs_worldlight.sc):
	 *   - Never set GPU_LIGHT_SOFT (ignores Z and projects flat onto the roof/hill).
	 *   - Keep DirX = DirY = 0 on GPU_LIGHT_PANEL so PNW/night-lamp Panel_Side does not expand reach by 1.7x.
	 *   - Keep Z <= road_z + 105 and KZ = 2.3 with Reach <= 405: even worst-case Panel_Side roof height
	 *     (~road_z + 364) and Emit_Tunnel_Lid hill height (road_z + 416) satisfy dz * KZ >> Reach -> exact 0 bleed.
	 */
	if (!_Ready || _Anchors.empty() || TacticalMap == NULL || add_light == nullptr || night <= 0.004f || zpx <= 0.0f) {
		return;
	}
	if (_ActiveEnding == nullptr || _ActiveEnding[0] != '\0') {
		return;
	}

	float const n = std::clamp(night, 0.0f, 1.0f);
	float const mesh_to_lepton = static_cast<float>(CELL_LEPTON) / 33.9411255f;
	float const view_w = static_cast<float>(TacticalRect.Width);
	float const view_h = static_cast<float>(TacticalRect.Height);

	auto const view_x = [](float x, float y) {
		return (x - y) * (24.0f / 256.0f) - static_cast<float>(TacticalMap->TacPixelX);
	};
	auto const view_row = [](float x, float y) {
		return (x + y) * (12.0f / 256.0f) - static_cast<float>(TacticalMap->TacPixelY);
	};
	auto const in_view = [&](float sx, float sy, float margin) {
		return sx >= -margin && sy >= -margin && sx <= view_w + margin && sy <= view_h + margin;
	};

	auto const emit_pool = [&](float wx, float wy, float wz, float reach, float kz, float r, float g, float b, float strength) {
		float const s = strength * n;
		if (std::max({ r, g, b }) * s * 255.0f < 3.0f) {
			return;
		}
		float const margin = reach * (33.94f / static_cast<float>(CELL_LEPTON)) + 96.0f;
		if (!in_view(view_x(wx, wy), view_row(wx, wy) - wz * zpx, margin)) {
			return;
		}
		GpuWorldLight pool;
		pool.Kind = GPU_LIGHT_POINT;
		pool.Flags = GPU_LIGHT_PANEL | GPU_LIGHT_SHADOW;
		pool.X = wx;
		pool.Y = wy;
		pool.Z = wz;
		pool.Reach = reach;
		pool.KZ = kz;
		pool.DirX = 0.0f;
		pool.DirY = 0.0f;
		pool.R = std::min(1.0f, r * s);
		pool.G = std::min(1.0f, g * s);
		pool.B = std::min(1.0f, b * s);
		pool.ShadowZ = wz;
		pool.Clear = 128.0f;
		add_light(pool, nullptr);
	};

	auto const emit_flare = [&](float fx, float fy, float fz, float halo_r, float hr, float hg, float hb, float hstr,
		float core_r, float cr, float cg, float cb, float cstr) {
		if (!in_view(fx, fy, halo_r + 16.0f)) {
			return;
		}
		GpuWorldLight flare;
		flare.Kind = GPU_LIGHT_FLARE;
		flare.X = fx - 0.5f;
		flare.Y = fy - 0.5f;
		flare.Z = fz;
		flare.Reach = halo_r;
		flare.R = std::min(1.0f, hr * hstr * n);
		flare.G = std::min(1.0f, hg * hstr * n);
		flare.B = std::min(1.0f, hb * hstr * n);
		add_light(flare, nullptr);
		flare.Reach = core_r;
		flare.R = std::min(1.0f, cr * cstr * n);
		flare.G = std::min(1.0f, cg * cstr * n);
		flare.B = std::min(1.0f, cb * cstr * n);
		add_light(flare, nullptr);
	};

	for (int const key : _Anchors) {
		Cell const anchor = Cell_Of(key);
		if (!Map.Is_Valid(anchor) || !Map.In_Radar(anchor)) {
			continue;
		}
		CellClass const & cell = Map[anchor];
		int const floor = Piece_Of(cell);
		if (floor != TunnelSet::OPEN_EAST && floor != TunnelSet::OPEN_SOUTH) {
			continue;
		}
		bool const east = (floor == TunnelSet::OPEN_EAST);
		Cell const front_cell(anchor.X + (east ? 2 : 0), anchor.Y + (east ? 0 : 2));
		if (Map.Is_Shrouded_Apparent(Coord_Whole(anchor))
			&& (!Map.Is_Valid(front_cell) || Map.Is_Shrouded_Apparent(Coord_Whole(front_cell)))) {
			continue;
		}

		int const height = int(cell.Height);
		float const ox = static_cast<float>(anchor.X * CELL_LEPTON + CELL_LEPTON / 2);
		float const oy = static_cast<float>(anchor.Y * CELL_LEPTON + CELL_LEPTON / 2);
		float const road_z = static_cast<float>(height * LEVEL_LEPTON_H);

		// Quick mouth-level viewport reject before emitting per-mouth lights and flares.
		float const mid_x = ox + (east ? 50.0f * mesh_to_lepton : 0.0f);
		float const mid_y = oy + (east ? 0.0f : 50.0f * mesh_to_lepton);
		if (!in_view(view_x(mid_x, mid_y), view_row(mid_x, mid_y) - road_z * zpx, 260.0f)) {
			continue;
		}

		// Mouth-local (u across: +u viewer-side near wall, -u visible far wall; d along: +d out of mouth).
		auto const to_world = [&](float u, float d, float & wx, float & wy) {
			float const along = d * mesh_to_lepton;
			float const across = u * mesh_to_lepton;
			wx = ox + (east ? along : across);
			wy = oy + (east ? across : along);
		};

		// 1. Two interior warm-amber pools inset inside the road lane on both sides (u = +/-24, d = 30):
		//    the +u light represents bounce from the hidden viewer-side interior wall onto the camera-facing flank
		//    of passing vehicles/infantry; the -u light warms the far lane/tracks next to the visible wall.
		//    Low blue ratio compensates for cool-blue night moonlight on neutral steel hulls and dark rail ties.
		for (float const side : { -24.0f, 24.0f }) {
			float lx = 0.0f, ly = 0.0f;
			to_world(side, 30.0f, lx, ly);
			emit_pool(lx, ly, road_z + 100.0f, 385.0f, 2.3f, 1.00f, 0.48f, 0.12f, 0.96f);
		}

		// 2. Threshold/apron spill light just past the front lip (u = 0, d = 75):
		//    warms the road apron, lane markings, steel rails, and vehicles entering/leaving the overhang.
		{
			float ax = 0.0f, ay = 0.0f;
			to_world(0.0f, 75.0f, ax, ay);
			emit_pool(ax, ay, road_z + 105.0f, 405.0f, 2.3f, 1.00f, 0.52f, 0.14f, 0.74f);
		}

		// 3. Subtle fixture flares aligned to the baked lip bezels and jamb clearance markers (lamps.py:55-84).
		Point2D pixel;
		TacticalMap->Coord_To_Pixel(Coord_Whole(Coord(anchor)), pixel);
		Point2D const foot(pixel.X, pixel.Y + ISO_TILE_PIXEL_H / 2 - LEVEL_PIXEL_H_1 * height);
		auto const to_screen = [&](float u, float d, float zm, float & fx, float & fy) {
			float const xm = east ? d : u;
			float const ym = east ? -u : -d;
			float const rx = 0.70710678f * (xm + ym);
			float const ry = 0.70710678f * (-xm + ym);
			fx = static_cast<float>(foot.X) + rx;
			fy = static_cast<float>(foot.Y) - (0.5f * ry + 0.86602540f * zm);
		};
		float const height_rows = static_cast<float>(LEVEL_PIXEL_H_1 * height);

		// Two recessed underside lip lamps (u = +/-27.8, d = 69.4, z = 52.68; PART_TOP _Nearer = 20).
		for (float const side : { -27.8f, 27.8f }) {
			float fx = 0.0f, fy = 0.0f;
			to_screen(side, 69.4f, 52.68f, fx, fy);
			float const fz = fy + height_rows + 0.86602540f * 52.68f + static_cast<float>(_Nearer[PART_TOP]) + 6.0f;
			emit_flare(fx, fy, fz,
				7.0f, 1.00f, 0.64f, 0.24f, 0.20f,
				2.4f, 1.00f, 0.84f, 0.48f, 0.42f);
		}

		// Two front jamb amber clearance markers (u = +/-59.1, d = 69.5, z = 14.6; PART_BODY _Nearer = 5).
		for (float const side : { -59.1f, 59.1f }) {
			float fx = 0.0f, fy = 0.0f;
			to_screen(side, 69.5f, 14.6f, fx, fy);
			float const fz = fy + height_rows + 0.86602540f * 14.6f + static_cast<float>(_Nearer[PART_BODY]) + 6.0f;
			emit_flare(fx, fy, fz,
				4.5f, 1.00f, 0.45f, 0.14f, 0.18f,
				1.8f, 1.00f, 0.68f, 0.30f, 0.36f);
		}
	}
}
