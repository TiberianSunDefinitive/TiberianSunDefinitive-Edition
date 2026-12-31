/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Soft shroud & fog mask (see shroudfx.h for the overview).
//
// Mask layout: the texture covers cell space [0, N) x [0, N) (N = PlayRect width + height + 2,
// which bounds every In_Radar / In_Local_Radar cell) at S texels per cell along each axis, so a
// texel centre sits at ((i + 0.5) / S) cells and the GPU's bilinear filter interpolates between
// them. Each texel is BGRA8: r the haze noise, g the fog coverage, b the shroud coverage,
// a the elevation relative to nearby cells. Coverage is the cells' eased levels (0..255) blurred with a smooth compact kernel (see
// Build_Tables); fs_shroud.sc reconstructs it with a cubic B-spline and turns it into darkness per
// pixel (docs/shroud_edge_smoothing.md). It used to hold the finished transmission and haze.
//
// Per cell the module keeps dual targets and eased levels (0..255) for unexplored shroud and
// explored fog, driven by state changes rather than visible draw calls so off-screen updates
// stay current. A screen-space vignette fades terrain and haze into black inside the playable
// edge box (anchored to Play_Area_World_Rect so all four borders are smooth and sawtooth-free);
// the shader evaluates it per pixel from the box passed in the shader constants.
//
// When active, the CPU skips SHROUD.SHP/FOG.SHP draws so Z=0 alpha cutouts never slice elevated
// cliffs, and this layer owns the black mask (alpha 0 on unexplored), fog dim, border vignette,
// and haze, one mask cell per map cell at its ground-level (Z=0) screen position, the same space the cell
// flags and MapClass::Sight_From use.

#include "always.h"
#include "shroudfx.h"
#include "_bench.h"
#include "_map.h"
#include "_tactica.h"
#include "bench.h"
#include "bench.hh"
#include "cell.h"
#include "cheats.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "edgescenery.h"
#include "house.h"
#include "shroudnoise.h"
#include "globals.h"
#include "gputerrain.h"
#include "ion.h"
#include "mapbounds.h"
#include "renderinterp.h"
#include "rulegate.h"
#include "scenario.h"
#include "session.h"
#include "spawner.h"
#include "special.h"
#include "sun.h"
#include "tactical.h"
#include "video.h"

#include <algorithm>
#include <cmath>
#include <vector>


namespace {

const int MAX_SUB = 4;							// Texels per cell along an axis, at most.
const int MAX_TEXTURE = 4096;					// The mask never exceeds this many texels per side (keeps sub=4 on all map sizes).
static_assert(MAX_SUB * (999 + 2) <= MAX_TEXTURE, "the largest map (width + height 999) keeps every texel a cell has");
const int MAX_RADIUS = 4;							// Cells whose shroud/fog can reach a texel.
const int MAX_SPAN = MAX_RADIUS * 2 + 1;
const float REVEAL_TICKS = 2.0f;				// Simulation ticks for a cell's shroud or fog to clear (0.13 s at 15 ticks/s), under the 5 ticks a Speed=20 Orca takes per cell.
const float HIDE_TICKS = 6.0f;					// Simulation ticks for fog to return over ground no longer seen (0.40 s). Was 5.
const float DRIFT_RADIANS_PER_TICK = 0.04f;		// Phase speed of the edge drift: one cycle in about 10 s at 15 ticks/s.
const float DRIFT_AMPLITUDE = 0.0f;		// Off: the user found any edge movement extremely distracting (2026-11-15). Was 0.04.			// Coverage added to the edge by the drift, at most (about 0.04 cell of edge movement).
const float FOG_DIM = 0.50f;					// Brightness reduction applied to explored fogged terrain.
const float HAZE_R = 0.26f;						// Haze tint at full intensity (the noise spans 20-100% of it).
const float HAZE_G = 0.28f;
const float HAZE_B = 0.36f;

float _FeatherCells = 0.5f;						// Configurable edge feather width in cells [0.5 .. _Radius].
float _BorderCells = 0.25f;						// Configurable screen-space border vignette width (48px units).
float _HazeScale = 1.0f;						// Configurable haze intensity multiplier [0 .. 2].
bool _DebugOverlay = false;
int _Radius = 1;								// Cells whose shroud/fog can reach a texel: ceil(feather), 1 .. MAX_RADIUS.
int _Span = 3;

int _N = 0;										// Cells per side of the covered square.
int _S = 0;										// Texels per cell along an axis.
int _TW = 0;									// Texels per side of the mask.

std::vector<int> _ScreenOwner;					// Projected source cell index (wy * _N + wx) per mask cell, or -1.
std::vector<int> _OuterSource;					// Per mask cell outside the play area and apron: the nearest cell inside them, or -1.
std::vector<int> _OuterHead;					// Per cell inside: the first outside cell that copies it, or -1 (chained by _OuterNext).
std::vector<int> _OuterNext;
std::vector<unsigned char> _ShroudTarget;		// 0 = mapped (Explored/Visible), 255 = Unexplored.
std::vector<unsigned char> _ShroudLevel;		// Eased shroud level, 0 .. 255.
std::vector<unsigned char> _FogTarget;			// 0 = not fogged, 255 = Explored (fogged).
std::vector<unsigned char> _FogLevel;			// Eased fog level, 0 .. 255.
std::vector<unsigned char> _InActive;			// Cell is in _Active.
std::vector<int> _Active;						// Cells whose shroud or fog level is still easing.
std::vector<unsigned int> _DirtyStamp;			// == _Stamp when the cell is already in _Dirty.
std::vector<int> _Dirty;						// Cells whose texels need rebuilding.
std::vector<unsigned int> _Texels;				// The whole mask, BGRA8 packed little endian.
unsigned int _Stamp = 1;
const int MASK_TILE = 32;							// Cells per side of an upload tile.
std::vector<int> _TileBox;						// Per tile: min x, min y, max x, max y of the rebuilt cells.
std::vector<unsigned char> _TileUsed;
std::vector<int> _TilesTouched;

float _Kernel[MAX_SUB * MAX_SUB][MAX_SPAN * MAX_SPAN];	// Share of a texel's smoothing kernel that falls on a neighbour cell (sums to 1).
float _KernelRadius = 0.65f;					// Support radius of the kernel in cells.
float _RampLow = 0.17f;							// Coverage at which the ramp starts (recessed outward into the shrouded side).
float _RampHigh = 0.83f;						// Coverage at which the mask is fully dark (clamped so a lone 1x1 cell stays 100% opaque).
int _TableS = 0;
// The wide tail (Soft edge width past SHROUD_FEATHER_NARROW_MAX): a second coverage of the same eased levels,
// blurred with a kernel of _WideKernelRadius cells onto the mask's texel grid. fs_shroud.sc reads it through the
// one-cell edge's ramp (MapBounds::Shroud_Tail_Darkness).
float _OptionFeather = 0.5f;					// The option's own value, before the Developer softness scale.
float _WideKernelRadius = 0.0f;					// 0: no tail (every option value up to 1.2).
int _WideRadius = 0;							// Cells whose levels reach a wide texel: ceil(_WideKernelRadius).
int _WideSpan = 1;
float _WideKernel[MAX_SUB][MAX_SPAN];			// Separable: share of a texel's wide kernel on the cell d away along one axis.
std::vector<unsigned short> _WideTexels;		// RG8 little endian: r wide shroud coverage, g wide fog coverage.
std::vector<unsigned int> _WideDirtyStamp;
std::vector<int> _WideDirty;
bool _WideUploadAll = false;
bool _WideTexture = false;
bool _CostLog = false;							// [Benchmark] ShroudCost: log the rebuild cost per 128 frames.
unsigned long long _CostNarrowClk = 0;
unsigned long long _CostWideClk = 0;
unsigned long long _CostResyncClk = 0;
unsigned long long _CostResyncMaxClk = 0;
long long _CostNarrowCells = 0;
long long _CostWideCells = 0;
long long _CostWideTexels = 0;
int _CostFrames = 0;
int _CostResyncs = 0;
float _DriftPhase = 0.0f;
float _FadeCarryUp = 0.0f;

bool _Snap = false;
bool _ReplaceEdges = false;
bool _NeedResync = true;
bool _UploadAll = false;
int _LastFrame = -100000;
Rect _LastLocalRect;
bool _HaveSimTick = false;
double _LastSimTick = 0.0;
float _FadeCarry = 0.0f;

float _EdgeLeft = 0.0f;
float _EdgeRight = 0.0f;
float _EdgeTop = 0.0f;
float _EdgeBottom = 0.0f;
float _SoftInner[4] = {};						// The soft edge's Inner and Haze boxes: left, right, top, bottom. On a closed side Haze is the Outer line.
float _SoftOuter[4] = {};
float _SoftOpen[4] = {};						// 1 on the sides the land goes on beyond (edgescenery.h): haze closes there, not shroud.
bool _HasSoftEdge = false;
std::vector<int> _GroundEnd;					// Per cell column (x - y, from 1 - map width up): where the map's ground ends at the bottom, world pixels, smoothed (Refresh_Ground_End).
int _GroundReach = MapBounds::NO_BOTTOM_REACH;	// The furthest down the ground goes in any column between the playable sides.
std::vector<int> _TopLine;						// Per cell column (as _GroundEnd): where raised ground and cliff art of the first rows reach at the top, smoothed (Refresh_Ground_End).
int _TopReach = MapBounds::NO_TOP_REACH;		// The highest the top line goes in any column between the playable sides.
int const TOP_LINE_FRAMES = 30;					// Game frames between two reads of the top line (Refresh_Ground_End).
float _BorderPxX = 1.0f;
float _BorderPxY = 1.0f;
bool _HasBorder = false;


/// <summary>
/// Integral of the 1D biweight kernel (1 - x^2)^2 on [-1, 1], normalised, up to x (clamped).
/// Zero at -1, 0.5 at 0, one at +1; smooth to the second derivative at both ends.
/// </summary>
float Kernel_Cdf(float x)
{
	return(MapBounds::Shroud_Kernel_Cdf(x));
}


/// <summary>
/// Smoothing tables. The mask holds, per texel, the unexplored (and fogged) cells' levels blurred
/// with a separable biweight kernel of radius Rk cells, so the weight of a neighbour cell is the
/// product of two kernel integrals over its square. The shader turns that blurred "coverage" into
/// a darkness with a smoothstep from _RampLow to _RampHigh. The ramp is shifted outward into the
/// shrouded side by SHROUD_EDGE_RECESS_CELLS while tightening the kernel radius so a lone 1x1
/// unexplored cell center still evaluates to 100% opaque black (zero leak).
/// </summary>
void Build_Tables(int sub)
{
	if (_TableS == sub) {
		return;
	}
	_TableS = sub;
	/*
	 * Option values up to 1.2 build exactly the edge they always did, whatever the Developer softness scale
	 * makes of them. Past 1.2 the one-cell edge stays at its widest and the wide tail widens the fade.
	 */
	bool const tail = _OptionFeather > MapBounds::SHROUD_FEATHER_NARROW_MAX + 1.0e-4f;
	float const narrow = tail ? std::min(_FeatherCells, MapBounds::SHROUD_FEATHER_NARROW_MAX) : _FeatherCells;
	MapBounds::Shroud_Ramp_Params(narrow, (float)MAX_RADIUS, _KernelRadius, _RampLow, _RampHigh, sub);
	_WideKernelRadius = tail ? MapBounds::Shroud_Wide_Kernel_Radius(_FeatherCells, (float)MAX_RADIUS) : 0.0f;
	if (_WideKernelRadius > 0.0f) {
		_WideRadius = std::min(std::max((int)std::ceil(_WideKernelRadius), 1), MAX_RADIUS);
		_WideSpan = _WideRadius * 2 + 1;
		for (int s = 0; s < sub; s++) {
			for (int d = -_WideRadius; d <= _WideRadius; d++) {
				_WideKernel[s][d + _WideRadius] = MapBounds::Shroud_Wide_Kernel_Weight(_WideKernelRadius, sub, s, d);
			}
		}
	} else {
		_WideRadius = 0;
		_WideSpan = 1;
	}
	_Radius = std::min(std::max((int)std::ceil(_KernelRadius), 1), MAX_RADIUS);
	_Span = _Radius * 2 + 1;
	float const inv = 1.0f / _KernelRadius;
	for (int sy = 0; sy < sub; sy++) {
		for (int sx = 0; sx < sub; sx++) {
			int const s = sy * sub + sx;
			float const px = ((float)sx + 0.5f) / (float)sub;
			float const py = ((float)sy + 0.5f) / (float)sub;
			for (int dy = -_Radius; dy <= _Radius; dy++) {
				float const wy = Kernel_Cdf(((float)(dy + 1) - py) * inv) - Kernel_Cdf(((float)dy - py) * inv);
				for (int dx = -_Radius; dx <= _Radius; dx++) {
					float const wx = Kernel_Cdf(((float)(dx + 1) - px) * inv) - Kernel_Cdf(((float)dx - px) * inv);
					_Kernel[s][(dy + _Radius) * _Span + (dx + _Radius)] = wx * wy;
				}
			}
		}
	}
}


/// <summary>
/// Height in levels of the bottom-most map cell of a cell column (x - y), or -1 when the map has no such column.
/// </summary>
int Bottom_Cell_Height(int column)
{
	int const last = Map.PlayRect.Width + 2 * Map.PlayRect.Height;
	int const row = ((last + column) & 1) ? last - 1 : last;
	int const x = (row + column) / 2;
	int const y = (row - column) / 2;
	if (x < 0 || y < 0 || x >= MAP_CELL_W || y >= MAP_CELL_H || !Map.In_Radar(Cell(x, y))) {
		return(-1);
	}
	return(Map[Cell(x, y)].Height);
}


int _GroundFrame = -1;
int _TopFrame = -1;

/// <summary>
/// Reads where the map's ground ends at the bottom of every cell column. High ground at the foot of the map is
/// drawn lifted up the screen and the map has no cells to fill the room below it, so the soft edge closes there
/// before the ground does. Also reads the top line (_TopLine): raised ground and cliff art on the first playable
/// rows lift it. Read again when the map or the game frame changed, or when forced.
/// </summary>
void Refresh_Ground_End(bool force)
{
	static Rect _play;
	static Rect _local;
	if (!force && _GroundFrame == Frame && !(_play != Map.PlayRect) && !(_local != Map.LocalRect)) {
		return;
	}
	bool const moved = force || _play != Map.PlayRect || _local != Map.LocalRect;
	_GroundFrame = Frame;
	_play = Map.PlayRect;
	_local = Map.LocalRect;

	int const w = Map.PlayRect.Width;
	_GroundEnd.clear();
	_GroundReach = MapBounds::NO_BOTTOM_REACH;
	if (w < 2 || Map.PlayRect.Height <= 0) {
		_TopLine.clear();
		_TopReach = MapBounds::NO_TOP_REACH;
		return;
	}
	static std::vector<int> raw;
	raw.assign((size_t)(2 * w - 1), MapBounds::NO_BOTTOM_REACH);
	for (int c = 1 - w; c <= w - 1; c++) {
		int const levels = Bottom_Cell_Height(c);
		if (levels >= 0) {
			raw[(size_t)(c + w - 1)] = MapBounds::Bottom_Ground_End(w, Map.PlayRect.Height, levels);
		}
	}
	MapBounds::Even_Ground_End(raw, _GroundEnd);
	int reach = MapBounds::NO_BOTTOM_REACH;
	for (int c = 2 * Map.LocalRect.X - w; c <= 2 * (Map.LocalRect.X + Map.LocalRect.Width) - w; c++) {
		if (c >= 1 - w && c <= w - 1 && _GroundEnd[(size_t)(c + w - 1)] < MapBounds::NO_BOTTOM_REACH / 2) {
			reach = std::min(reach, _GroundEnd[(size_t)(c + w - 1)]);
		}
	}
	_GroundReach = reach;

	/*
	 * The top: ground standing high and cliff art on the first playable rows is drawn lifted up the screen, over
	 * the line the shroud is complete on when flat. The line rises with it per column (MapBounds::Top_Art_Line),
	 * so playable art stays in view while the margin above it stays under the shroud. The cells' height and
	 * art change rarely, so the walk (32 rows) runs on a new map or view rectangle, when forced, and otherwise
	 * every TOP_LINE_FRAMES game frames.
	 */
	if (!force && !moved && _TopLine.size() == (size_t)(2 * w - 1) && Frame >= _TopFrame && Frame - _TopFrame < TOP_LINE_FRAMES) {
		return;
	}
	_TopFrame = Frame;
	static std::vector<int> top_raw;
	static std::vector<int> top_line;
	int const first_row = w + 2 * Map.LocalRect.Y + 1;
	MapBounds::Top_Art_Line(w, first_row, [](int x, int y, int & pixels) {
		Cell const cell(x, y);
		if (x < 0 || y < 0 || x >= MAP_CELL_W || y >= MAP_CELL_H || !Map.In_Radar(cell) || !Map.In_Local_Radar(cell, true)) {
			return(false);
		}
		pixels = Map[cell].Render_Rise();
		return(true);
	}, top_raw);
	MapBounds::Even_Line(top_raw, top_line, MapBounds::TOP_LINE_REACH);
	if (top_line != _TopLine) {
		_TopLine = top_line;
	}
	_TopReach = MapBounds::NO_TOP_REACH;
	for (int c = 2 * Map.LocalRect.X - w; c <= 2 * (Map.LocalRect.X + Map.LocalRect.Width) - w; c++) {
		if (c >= 1 - w && c <= w - 1) {
			_TopReach = std::min(_TopReach, _TopLine[(size_t)(c + w - 1)]);
		}
	}
	int const min_top = std::max(
		MapBounds::Edge_Box(MapBounds::Map_Area(w, Map.PlayRect.Height)).Y,
		(ISO_TILE_PIXEL_H / 2) * (first_row + 1 - MapBounds::TOP_HALF_ROWS));
	_TopReach = std::max(_TopReach, min_top);
}


/// <summary>
/// The soft edge's bottom ramp (MapBounds::Bottom_Ramp) at a point of the mask given in cells.
/// </summary>
void Update_Border_Metrics(void)
{
	_HasBorder = false;
	if (TacticalMap == NULL) {
		return;
	}
	// A cell is 48 px wide and 24 px tall, so the same fraction of a cell is a different number of
	// pixels on each axis. A width of zero still leaves a hard cut at the play-area edge.
	_BorderPxX = std::max(1.0f, _BorderCells * (float)ISO_TILE_PIXEL_W);
	_BorderPxY = std::max(1.0f, _BorderCells * (float)ISO_TILE_PIXEL_H);
	Rect const play = TacticalMap->Play_Area_World_Rect();
	// The rect runs through the outer tips of the outermost playable cells. The edge box is the line through
	// their centres, half a cell inside it: the mask is read on that line for everything past it, so the
	// state of the outermost playable cells carries straight outward.
	MapBounds::Box const edge = MapBounds::Edge_Box(MapBounds::Box{ play.X, play.Y, play.Width, play.Height });
	_EdgeLeft = (float)edge.X;
	_EdgeRight = (float)(edge.X + edge.Width);
	_EdgeTop = (float)edge.Y;
	_EdgeBottom = (float)(edge.Y + edge.Height);
	_HasBorder = (_EdgeRight > _EdgeLeft && _EdgeBottom > _EdgeTop);

	MapBounds::SoftEdge soft;
	_HasSoftEdge = _HasBorder && ShroudFX_Soft_Edge(soft);
	if (_HasSoftEdge) {
		_SoftInner[0] = (float)soft.Inner.X;
		_SoftInner[1] = (float)(soft.Inner.X + soft.Inner.Width);
		_SoftInner[2] = (float)soft.Inner.Y;
		_SoftInner[3] = (float)(soft.Inner.Y + soft.Inner.Height);
		_SoftOuter[0] = (float)soft.Haze.X;
		_SoftOuter[1] = (float)(soft.Haze.X + soft.Haze.Width);
		_SoftOuter[2] = (float)soft.Haze.Y;
		_SoftOuter[3] = (float)(soft.Haze.Y + soft.Haze.Height);
		for (int side = 0; side < MapBounds::SIDE_COUNT; side++) {
			_SoftOpen[side] = (soft.Open & MapBounds::Side_Bit(side)) != 0 ? 1.0f : 0.0f;
		}
	}
}


/// <summary>
/// Visibility of the Z=0 screen position of a cell. The cell flags are kept in "apparent" space:
/// MapClass::Sight_From already shifts the centre of a reveal by the viewer's height, and the
/// classic shroud is drawn at Z=0, so a cell's flags describe the ground-level screen position
/// of that cell, not where its (possibly raised) terrain is drawn. The mask uses them the same
/// way. Projecting them again by terrain height would shift every reveal on raised ground by
/// the lift, and would claim the strip above the top of the map as revealed. The playable area
/// at Z=0 is the flat In_Local_Radar test, which is what Play_Area_World_Rect describes.
/// </summary>
const int MAX_LIFT_STEPS = 16;					// Diagonal steps searched for the terrain lifted over a cell.

CellVisibility Flag_Visibility(CellClass const & cellref);

/// <summary>
/// Can the reveal code (Sight_From / Map_Cell) ever map this cell? It uses the height-aware
/// In_Local_Radar, so near the top of the map a cell on raised ground is never mapped even
/// though its ground-level position is inside the playable area.
/// </summary>
inline bool Mappable(Cell const & cell)
{
	return(Map.In_Playable_Radar(cell));
}

bool Is_Apron(Cell const & cell);

CellVisibility Mask_Visibility(Cell const & cell)
{
	if (!Map.In_Local_Radar(cell, false)) {
		if (!Is_Apron(cell)) {
			return(CellVisibility::Unexplored);
		}
		/*
		 * Apron: as revealed as the most revealed playable cell it shares an edge with.
		 */
		CellVisibility best = CellVisibility::Unexplored;
		static Cell const _sides[4] = {Cell(1, 0), Cell(-1, 0), Cell(0, 1), Cell(0, -1)};
		for (Cell const & d : _sides) {
			Cell const n(cell.X + d.X, cell.Y + d.Y);
			if (Mappable(n)) {
				CellVisibility const v = Flag_Visibility(Map[n]);
				if (v == CellVisibility::Visible) {
					return(v);
				}
				if (v == CellVisibility::Explored) {
					best = v;
				}
			}
		}
		return(best);
	}
	if (!Mappable(cell)) {
		/*
		 * Never mapped, but raised terrain from further down the map is drawn over this spot
		 * (a cell is lifted half a cell up the diagonal per height level). Show it as that
		 * terrain's row is revealed: take the first mappable cell down the diagonal.
		 */
		for (int k = 1; k <= MAX_LIFT_STEPS; k++) {
			Cell const below(cell.X + k, cell.Y + k);
			if (Mappable(below)) {
				return(Flag_Visibility(Map[below]));
			}
		}
		return(CellVisibility::Unexplored);
	}
	return(Flag_Visibility(Map[cell]));
}


CellVisibility Flag_Visibility(CellClass const & cellref)
{
	if (!cellref.IsMapped && !cellref.IsVisible) {
		return(CellVisibility::Unexplored);
	}
	if (Scen != NULL && Scen->Special.IsFogOfWar && !Session.ObiWan && !cellref.IsFogMapped && !cellref.IsFogVisible) {
		return(CellVisibility::Explored);
	}
	return(CellVisibility::Visible);
}


/// <summary>
/// The mask cell's own index when it lies inside the playable area, otherwise -1 (always shrouded).
/// </summary>
int Resolve_Screen_Owner(int cx, int cy)
{
	if (cx < 0 || cy < 0 || cx >= _N || cy >= _N) {
		return(-1);
	}
	Cell const cell(cx, cy);
	return((Map.In_Local_Radar(cell, false) || Is_Apron(cell)) ? (cy * _N + cx) : -1);
}


/// <summary>
/// One ring of backdrop cells around the playable area: outside it (by the height-aware test the
/// tile pass uses), sharing an edge with a cell inside it. Drawn as terrain only, so the diamond
/// sawtooth at the edge of the play area is filled and the soft edge can lie outside it.
/// </summary>
bool Is_Apron(Cell const & cell)
{
	if (cell.X <= 0 || cell.Y <= 0 || cell.X >= MAP_CELL_W - 1 || cell.Y >= MAP_CELL_W - 1) {
		return(false);
	}
	if (Map.In_Playable_Radar(cell)) {
		return(false);
	}
	return(Map.In_Playable_Radar(Cell(cell.X + 1, cell.Y)) || Map.In_Playable_Radar(Cell(cell.X - 1, cell.Y)) ||
		Map.In_Playable_Radar(Cell(cell.X, cell.Y + 1)) || Map.In_Playable_Radar(Cell(cell.X, cell.Y - 1)));
}


bool _WorldClip = false;						// The soft edge is drawn this frame (fs_shroud.sc u_shApron.x).


void Mark_Dirty_Around(int cx, int cy)
{
	int const x0 = std::max(cx - _Radius, 0);
	int const x1 = std::min(cx + _Radius, _N - 1);
	int const y0 = std::max(cy - _Radius, 0);
	int const y1 = std::min(cy + _Radius, _N - 1);
	for (int y = y0; y <= y1; y++) {
		for (int x = x0; x <= x1; x++) {
			int const i = y * _N + x;
			if (_DirtyStamp[i] != _Stamp) {
				_DirtyStamp[i] = _Stamp;
				_Dirty.push_back(i);
			}
		}
	}
	// The wide tail's texels reach further.
	if (_WideRadius > 0 && !_WideTexels.empty()) {
		int const wx0 = std::max(cx - _WideRadius, 0);
		int const wx1 = std::min(cx + _WideRadius, _N - 1);
		int const wy0 = std::max(cy - _WideRadius, 0);
		int const wy1 = std::min(cy + _WideRadius, _N - 1);
		for (int y = wy0; y <= wy1; y++) {
			for (int x = wx0; x <= wx1; x++) {
				int const i = y * _N + x;
				if (_WideDirtyStamp[i] != _Stamp) {
					_WideDirtyStamp[i] = _Stamp;
					_WideDirty.push_back(i);
				}
			}
		}
	}
}


/// <summary>
/// RGB stores haze noise, fog and shroud. Alpha stores the local relief biased by 128.
/// </summary>
inline unsigned int Pack(float noise, float fog, float shroud, unsigned int elevation)
{
	auto const q = [](float v) { return((unsigned int)(std::min(std::max(v, 0.0f), 1.0f) * 255.0f + 0.5f)); };
	return((elevation << 24) | (q(noise) << 16) | (q(fog) << 8) | q(shroud));
}


/// <summary>
/// Map-anchored haze noise for one texel (Shroud_Haze_Noise, which the presenter also bakes for the
/// ground past the mask). Static, so the cloud never moves.
/// </summary>
inline float Haze_Noise(int gx, int gy)
{
	return(Shroud_Haze_Noise(gx, gy, _S));
}


void Rebuild_Cell(int cx, int cy)
{
	int s_level[MAX_SPAN * MAX_SPAN];
	int f_level[MAX_SPAN * MAX_SPAN];
	bool s_uniform = true;
	bool f_uniform = true;
	for (int dy = -_Radius; dy <= _Radius; dy++) {
		for (int dx = -_Radius; dx <= _Radius; dx++) {
			int const x = cx + dx;
			int const y = cy + dy;
			int const idx = (dy + _Radius) * _Span + (dx + _Radius);
			int sl = 255;
			int fl = 0;
			if (x >= 0 && y >= 0 && x < _N && y < _N) {
				int const ci = y * _N + x;
				sl = _ShroudLevel[ci];
				fl = _FogLevel[ci];
			}
			s_level[idx] = sl;
			f_level[idx] = fl;
			s_uniform = s_uniform && sl == s_level[0];
			f_uniform = f_uniform && fl == f_level[0];
		}
	}

	unsigned int * row = &_Texels[(size_t)cy * (size_t)_S * (size_t)_TW + (size_t)cx * (size_t)_S];
	Cell const cell(cx, cy);
	// Sight_From has already shifted a plateau. Bend only where the terrain rises or falls.
	unsigned int elevation = 128u;
	if (Map.In_Local_Radar(cell, false)) {
		int const h = Map[cell].Height;
		auto const height = [h](Cell const & n) { return Map.In_Local_Radar(n, false) ? int(Map[n].Height) : h; };
		int const relief = 4 * h - height(Cell(cx - 1, cy)) - height(Cell(cx + 1, cy))
			- height(Cell(cx, cy - 1)) - height(Cell(cx, cy + 1));
		elevation = unsigned(128 + 31 * std::clamp(relief, -4, 4));
	}

	/*
	 * Away from any change in level the blurred coverage is the level itself (the kernel sums
	 * to one), so only the haze noise differs between texels.
	 */
	if (s_uniform && f_uniform) {
		float const s_cov = (float)s_level[0] * (1.0f / 255.0f);
		float const f_cov = (float)f_level[0] * (1.0f / 255.0f);
		for (int sy = 0; sy < _S; sy++) {
			for (int sx = 0; sx < _S; sx++) {
				row[sy * _TW + sx] = Pack(Haze_Noise(cx * _S + sx, cy * _S + sy), f_cov, s_cov, elevation);
			}
		}
		return;
	}

	for (int sy = 0; sy < _S; sy++) {
		for (int sx = 0; sx < _S; sx++) {
			int const s = sy * _S + sx;
			float const * w = _Kernel[s];
			float s_cov = 0.0f;
			float f_cov = 0.0f;
			for (int k = 0; k < _Span * _Span; k++) {
				s_cov += (float)s_level[k] * w[k];
				f_cov += (float)f_level[k] * w[k];
			}
			row[sy * _TW + sx] = Pack(Haze_Noise(cx * _S + sx, cy * _S + sy), f_cov * (1.0f / 255.0f), s_cov * (1.0f / 255.0f), elevation);
		}
	}
}


// The time stamp counter, for the [Benchmark] ShroudCost log only.
inline unsigned long long Cost_Clock(void)
{
	if (!_CostLog) {
		return(0);
	}
	unsigned int high = 0;
	unsigned int const low = Get_CPU_Clock(high);
	return(((unsigned long long)high << 32) | low);
}


// One texel of the wide tail, RG8 little endian: r shroud coverage, g fog coverage (rounded as Pack rounds).
inline unsigned short Pack_Wide(float fog, float shroud)
{
	auto const q = [](float v) { return((unsigned int)(std::min(std::max(v, 0.0f), 1.0f) * 255.0f + 0.5f)); };
	return((unsigned short)((q(fog) << 8) | q(shroud)));
}


/// <summary>
/// One cell's texels of the wide tail's coverage, the levels blurred with the wide kernel
/// (separable: along x per row of cells, then along y). Cells off the mask count as unexplored, as in Rebuild_Cell.
/// </summary>
void Rebuild_Wide_Cell(int cx, int cy)
{
	int const r = _WideRadius;
	int const span = _WideSpan;
	float s_level[MAX_SPAN * MAX_SPAN];
	float f_level[MAX_SPAN * MAX_SPAN];
	bool uniform = true;
	for (int dy = -r; dy <= r; dy++) {
		for (int dx = -r; dx <= r; dx++) {
			int const x = cx + dx;
			int const y = cy + dy;
			int const idx = (dy + r) * span + (dx + r);
			int sl = 255;
			int fl = 0;
			if (x >= 0 && y >= 0 && x < _N && y < _N) {
				int const ci = y * _N + x;
				sl = _ShroudLevel[ci];
				fl = _FogLevel[ci];
			}
			s_level[idx] = (float)sl;
			f_level[idx] = (float)fl;
			uniform = uniform && s_level[idx] == s_level[0] && f_level[idx] == f_level[0];
		}
	}
	unsigned short * row = &_WideTexels[(size_t)cy * (size_t)_S * (size_t)_TW + (size_t)cx * (size_t)_S];
	if (uniform) {
		unsigned short const t = Pack_Wide(f_level[0] * (1.0f / 255.0f), s_level[0] * (1.0f / 255.0f));
		for (int sy = 0; sy < _S; sy++) {
			for (int sx = 0; sx < _S; sx++) {
				row[sy * _TW + sx] = t;
			}
		}
		return;
	}
	// Along x: per row of cells and texel column.
	float hs[MAX_SPAN][MAX_SUB];
	float hf[MAX_SPAN][MAX_SUB];
	for (int dy = 0; dy < span; dy++) {
		float const * sl = &s_level[dy * span];
		float const * fl = &f_level[dy * span];
		for (int sx = 0; sx < _S; sx++) {
			float const * w = _WideKernel[sx];
			float a = 0.0f;
			float b = 0.0f;
			for (int dx = 0; dx < span; dx++) {
				a += sl[dx] * w[dx];
				b += fl[dx] * w[dx];
			}
			hs[dy][sx] = a;
			hf[dy][sx] = b;
		}
	}
	// Along y.
	for (int sy = 0; sy < _S; sy++) {
		float const * w = _WideKernel[sy];
		for (int sx = 0; sx < _S; sx++) {
			float a = 0.0f;
			float b = 0.0f;
			for (int dy = 0; dy < span; dy++) {
				a += hs[dy][sx] * w[dy];
				b += hf[dy][sx] * w[dy];
			}
			row[sy * _TW + sx] = Pack_Wide(b * (1.0f / 255.0f), a * (1.0f / 255.0f));
		}
	}
}


/// <summary>
/// Cells past the apron ring copy the nearest cell inside it (a breadth-first spread outward), so the
/// coverage the blur carries past the map edge is the edge's own: a revealed edge is not dimmed by the
/// always-hidden cells beyond it, and an unexplored one stays dark.
/// </summary>
void Build_Outer_Sources(void)
{
	size_t const cells = (size_t)_N * (size_t)_N;
	_OuterSource.assign(cells, -1);
	_OuterHead.assign(cells, -1);
	_OuterNext.assign(cells, -1);
	std::vector<int> queue;
	queue.reserve(cells);
	for (int i = 0; i < (int)cells; i++) {
		if (_ScreenOwner[i] >= 0) {
			_OuterSource[i] = i;
			queue.push_back(i);
		}
	}
	for (size_t q = 0; q < queue.size(); q++) {
		int const i = queue[q];
		int const x = i % _N;
		int const y = i / _N;
		int const next[4] = {x > 0 ? i - 1 : -1, x < _N - 1 ? i + 1 : -1, y > 0 ? i - _N : -1, y < _N - 1 ? i + _N : -1};
		for (int n : next) {
			if (n >= 0 && _OuterSource[n] < 0) {
				_OuterSource[n] = _OuterSource[i];
				queue.push_back(n);
			}
		}
	}
	for (int i = 0; i < (int)cells; i++) {
		int const src = _OuterSource[i];
		if (_ScreenOwner[i] >= 0) {
			_OuterSource[i] = -1;
		} else if (src >= 0) {
			_OuterNext[i] = _OuterHead[src];
			_OuterHead[src] = i;
		}
	}
}


void Resync(void)
{
	Refresh_Ground_End(true);
	Update_Border_Metrics();
	for (int y = 0; y < _N; y++) {
		for (int x = 0; x < _N; x++) {
			int const i = y * _N + x;
			_ScreenOwner[i] = Resolve_Screen_Owner(x, y);
		}
	}
	Build_Outer_Sources();
	for (int y = 0; y < _N; y++) {
		for (int x = 0; x < _N; x++) {
			int const i = y * _N + x;
			int const owner = _ScreenOwner[i];

			CellVisibility vis = CellVisibility::Unexplored;
			if (owner >= 0) {
				vis = Mask_Visibility(Cell(x, y));
			} else if (_OuterSource[i] >= 0) {
				vis = Mask_Visibility(Cell(_OuterSource[i] % _N, _OuterSource[i] / _N));
			}
			unsigned char const st = (vis == CellVisibility::Unexplored) ? 255 : 0;
			unsigned char const ft = (vis == CellVisibility::Explored) ? 255 : 0;
			_ShroudTarget[i] = st;
			_ShroudLevel[i] = st;
			_FogTarget[i] = ft;
			_FogLevel[i] = ft;
			_InActive[i] = 0;
		}
	}
	_Active.clear();
	_Dirty.clear();
	_WideDirty.clear();
	for (int y = 0; y < _N; y++) {
		for (int x = 0; x < _N; x++) {
			Rebuild_Cell(x, y);
		}
	}
	if (_WideRadius > 0 && !_WideTexels.empty()) {
		for (int y = 0; y < _N; y++) {
			for (int x = 0; x < _N; x++) {
				Rebuild_Wide_Cell(x, y);
			}
		}
		_WideUploadAll = true;
	}
	_UploadAll = true;
	_NeedResync = false;
}

}	// namespace


namespace {

void Set_Target(int mi, unsigned char st, unsigned char ft, bool immediate);

void Note_One(Cell const & cell, bool immediate)
{
	if (cell.X < 0 || cell.Y < 0 || cell.X >= _N || cell.Y >= _N) {
		return;
	}
	int const mi = cell.Y * _N + cell.X;
	if (_ScreenOwner[mi] < 0) {
		return;	// Outside the playable area: follows its source cell (Build_Outer_Sources).
	}
	CellVisibility const vis = Mask_Visibility(cell);
	unsigned char const st = (vis == CellVisibility::Unexplored) ? 255 : 0;
	unsigned char const ft = (vis == CellVisibility::Explored) ? 255 : 0;

	Set_Target(mi, st, ft, immediate);
	if (mi < (int)_OuterHead.size()) {
		for (int o = _OuterHead[mi]; o >= 0; o = _OuterNext[o]) {
			Set_Target(o, st, ft, immediate);
		}
	}
}


void Set_Target(int mi, unsigned char st, unsigned char ft, bool immediate)
{
	if (_ShroudTarget[mi] == st && _FogTarget[mi] == ft) {
		if (immediate && (_ShroudLevel[mi] != st || _FogLevel[mi] != ft)) {
			_ShroudLevel[mi] = st;
			_FogLevel[mi] = ft;
			Mark_Dirty_Around(mi % _N, mi / _N);
		}
		return;
	}

	_ShroudTarget[mi] = st;
	_FogTarget[mi] = ft;
	if (immediate) {
		_ShroudLevel[mi] = st;
		_FogLevel[mi] = ft;
	} else if (!_InActive[mi]) {
		_InActive[mi] = 1;
		_Active.push_back(mi);
	}
	Mark_Dirty_Around(mi % _N, mi / _N);
}

}	// namespace


void ShroudFX_Note_Cell(Cell const & cell, bool snap)
{
	if (_NeedResync || _N <= 0 || cell.X < 0 || cell.Y < 0 || cell.X >= _N || cell.Y >= _N) {
		return;
	}
	bool const immediate = snap || _Snap;
	Note_One(cell, immediate);

	/*
	 * Unmappable cells up the diagonal borrow this cell's state (see Mask_Visibility).
	 */
	for (int k = 1; k <= MAX_LIFT_STEPS; k++) {
		Cell const above(cell.X - k, cell.Y - k);
		if (above.X < 0 || above.Y < 0 || Mappable(above) || !Map.In_Local_Radar(above, false)) {
			break;
		}
		Note_One(above, immediate);
	}

	/*
	 * Apron cells beside this one borrow its state too.
	 */
	static Cell const _sides[4] = {Cell(1, 0), Cell(-1, 0), Cell(0, 1), Cell(0, -1)};
	for (Cell const & d : _sides) {
		Cell const n(cell.X + d.X, cell.Y + d.Y);
		if (Is_Apron(n)) {
			Note_One(n, immediate);
		}
	}
}


bool ShroudFX_Is_Apron(Cell const & cell)
{
	return(Is_Apron(cell));
}


bool ShroudFX_Raised_Top_Cell(Cell const & cell)
{
	(void)cell;
	return(false);
}


bool ShroudFX_Soft_Edge(MapBounds::SoftEdge & edge)
{
	// Land beyond the edge shows in the 8-bit view too.
	unsigned const open = EdgeScenery::Open_Sides();
	if (!_ReplaceEdges || (open == 0 && !GpuTerrain_World_View_Active()) || Map.PlayRect.Width <= 0 || Map.PlayRect.Height <= 0) {
		return(false);
	}
	MapBounds::Box const play = MapBounds::Play_Area(Map.PlayRect.Width, Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height);
	Refresh_Ground_End(false);
	// The Options shroud border width sets how far into the playable area the shroud closes.
	float const feather = MapBounds::Border_Feather_Cells(_BorderCells);
	int const feather_x = (int)std::lround(feather * (float)ISO_TILE_PIXEL_W);
	int const feather_y = (int)std::lround(feather * (float)ISO_TILE_PIXEL_H);
	MapBounds::SoftEdge const soft = MapBounds::Soft_Edge(play, MapBounds::Map_Area(Map.PlayRect.Width, Map.PlayRect.Height), feather_x, feather_y, _GroundReach, _TopReach, open);
	if (soft.Inner.Width <= 0 || soft.Inner.Height <= 0) {
		return(false);
	}
	edge = soft;
	return(true);
}


bool ShroudFX_Map_Clip_Params(float * out)
{
	if (!GpuTerrain_World_View_Active() || Map.PlayRect.Width <= 0) {
		return(false);
	}
	MapBounds::Box const play = MapBounds::Play_Area(Map.PlayRect.Width, Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height);
	MapBounds::SoftEdge soft;
	MapBounds::Box const edge = ShroudFX_Soft_Edge(soft) ? soft.Haze : MapBounds::Edge_Box(play);
	if (edge.Width <= 0 || edge.Height <= 0) {
		return(false);
	}
	out[0] = (float)edge.X;
	out[1] = (float)(edge.X + edge.Width);
	out[2] = (float)edge.Y;
	out[3] = (float)(edge.Y + edge.Height);
	out[4] = 1.0f;
	out[5] = 0.0f;
	out[6] = 0.0f;
	out[7] = 0.0f;
	return(true);
}


void ShroudFX_Border_Pixels(int & x, int & y)
{
	// The view may scroll out to the apron's straight edge, whatever the fade width.
	x = ISO_TILE_PIXEL_W / 2;
	y = ISO_TILE_PIXEL_H / 2;
}


void ShroudFX_Resync(void)
{
	_NeedResync = true;
	_GroundFrame = -1;
	_TopFrame = -1;
}


void ShroudFX_Configure(float feather_cells, float border_cells, float haze_scale)
{
	// The Developer page's softness scale goes below the option's own 0.5 cell floor, to 0.1.
	float const soft = Dev_Look(DEVLOOK_SHROUD);
	float const f = std::min(std::max(std::max(feather_cells, 0.5f) * soft, 0.1f), (float)MAX_RADIUS);
	float const b = std::min(std::max(border_cells, 0.0f), 8.0f);
	float const h = std::min(std::max(haze_scale * soft, 0.0f), 2.0f);

	float const option = std::min(std::max(feather_cells, 0.5f), (float)MAX_RADIUS);
	if (f != _FeatherCells || option != _OptionFeather) {
		_FeatherCells = f;
		_OptionFeather = option;
		_TableS = 0;
		_NeedResync = true;
	}
	if (b != _BorderCells) {
		_BorderCells = b;
		_NeedResync = true;
	}
	_HazeScale = h;
}


void ShroudFX_Set_Bench(bool cost_log)
{
	_CostLog = cost_log;
}


void ShroudFX_Toggle_Debug_Overlay(void)
{
	_DebugOverlay = !_DebugOverlay;
}


bool ShroudFX_Debug_Overlay_Enabled(void)
{
	return(_DebugOverlay);
}


void ShroudFX_Set_Debug_Overlay(bool enabled)
{
	_DebugOverlay = enabled;
}


bool ShroudFX_Replaces_Edges(void)
{
	return(_ReplaceEdges);
}


void ShroudFX_Begin_Shroud_Pass(bool fullredraw)
{
	/*
	 * Observers and sessions with no shroud take the overlay too, for the edge fade and the far apron.
	 */
	_ReplaceEdges = Video_Shroud_Overlay_Available()
		&& Scen != NULL
		&& !Debug_Map;
	_Snap = fullredraw;
}


void ShroudFX_End_Shroud_Pass(void)
{
	_Snap = false;
}


/// <summary>
/// Can nothing on this map be hidden from the local player? Observers, the "I can see everything"
/// cheat, and games that start revealed (or were revealed) with no shroud regrowth.
/// </summary>
static bool No_Shroud_Session(void)
{
	if (Session.ObiWan || Scen == NULL || PlayerPtr == NULL) {
		return(Session.ObiWan != 0);
	}
	if (Cheats::Is_On(PlayerPtr, CHEAT_SEE_EVERYTHING)) {
		return(true);
	}
	return(!Scen->Special.IsShadowGrow && (!Scen->Special.IsShroud || PlayerPtr->IsVisionary));
}


/// <summary>
/// Debug log only: one line at the start of each session and then every 1800 frames with what decides the map edge
/// (soft edge on or off, observer, apron, the play box, the clip the lights and glows are cut to, the view).
/// It is written when the soft edge is off too, which the [SHROUD_EDGE] line is not.
/// </summary>
static void Log_Edge_State(Rect const & tacticalrect, int tacpixelx, int tacpixely)
{
	static int _state_log_frame = -100000;
	if (Frame >= _state_log_frame && Frame - _state_log_frame < 1800) {
		return;
	}
	_state_log_frame = Frame;
	MapBounds::Box const play = MapBounds::Play_Area(Map.PlayRect.Width, Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height);
	MapBounds::SoftEdge soft;
	bool const has_soft = ShroudFX_Soft_Edge(soft);
	MapBounds::Box const clip = MapBounds::To_View(has_soft ? soft.Haze : MapBounds::Edge_Box(play), tacticalrect.X, tacticalrect.Y, tacpixelx, tacpixely);
	// How many columns between the playable sides have ground that ends above the soft edge's bottom line, and above the playable tips,
	// and how many have a top line lifted above the flat one (raised ground or cliff art on the first rows).
	int columns = 0;
	int short_of_outer = 0;
	int short_of_play = 0;
	int top_lifted = 0;
	int const flat_top = MapBounds::Edge_Box(play).Y;
	int const w = Map.PlayRect.Width;
	for (int c = 2 * Map.LocalRect.X - w; has_soft && c <= 2 * (Map.LocalRect.X + Map.LocalRect.Width) - w; c++) {
		if (c >= 1 - w && c + w - 1 < (int)_GroundEnd.size()) {
			columns++;
			short_of_outer += _GroundEnd[(size_t)(c + w - 1)] < soft.Outer.Y + soft.Outer.Height ? 1 : 0;
			short_of_play += _GroundEnd[(size_t)(c + w - 1)] < play.Y + play.Height ? 1 : 0;
		}
		if (c >= 1 - w && c + w - 1 < (int)_TopLine.size()) {
			top_lifted += _TopLine[(size_t)(c + w - 1)] < flat_top ? 1 : 0;
		}
	}
	DebugString("[EDGE_STATE] frame=%d replace_edges=%d overlay_available=%d obiwan=%d no_shroud=%d world_view=%d has_border=%d soft_edge=%d play=%d,%d,%d,%d soft_inner=%d,%d,%d,%d soft_outer=%d,%d,%d,%d bottom_reach=%d columns=%d ground_short_of_outer=%d ground_short_of_play=%d top_reach=%d top_lifted=%d open_sides=%X edge_clip_in_view=%d,%d,%d,%d view=%d,%d,%d,%d pixel=%d,%d\n",
		Frame, _ReplaceEdges ? 1 : 0, Video_Shroud_Overlay_Available() ? 1 : 0, Session.ObiWan ? 1 : 0, No_Shroud_Session() ? 1 : 0,
		GpuTerrain_World_View_Active() ? 1 : 0, _HasBorder ? 1 : 0, has_soft ? 1 : 0,
		play.X, play.Y, play.Width, play.Height,
		has_soft ? soft.Inner.X : 0, has_soft ? soft.Inner.Y : 0, has_soft ? soft.Inner.Width : 0, has_soft ? soft.Inner.Height : 0,
		has_soft ? soft.Outer.X : 0, has_soft ? soft.Outer.Y : 0, has_soft ? soft.Outer.Width : 0, has_soft ? soft.Outer.Height : 0,
		_GroundReach == MapBounds::NO_BOTTOM_REACH ? -1 : _GroundReach, columns, short_of_outer, short_of_play,
		_TopReach == MapBounds::NO_TOP_REACH ? -1 : _TopReach, top_lifted, has_soft ? soft.Open : 0u,
		clip.X, clip.Y, clip.Width, clip.Height,
		tacticalrect.X, tacticalrect.Y, tacticalrect.Width, tacticalrect.Height, tacpixelx, tacpixely);
}


// The haze the land beyond the edge fades into where the view is larger than the map: the fog colour of the hour and
// the weather, somewhat cooler, soft by day and dark at night. These are the brightness of the finished picture.
float const EDGE_HAZE_DAY = 0.42f;
float const EDGE_HAZE_NIGHT = 0.10f;
float const EDGE_HAZE_OVERCAST = 0.80f;			// What is left of it under a closed sky.
float const EDGE_HAZE_TINT[3] = {0.94f, 1.01f, 1.06f};

static void Edge_Haze_Color(float (& rgb)[3])
{
	DaylightLookType look;
	IonStormClass::Render_Daylight_Look(look);
	float const luma = std::max(0.2126f * look.FogRgb[0] + 0.7152f * look.FogRgb[1] + 0.0722f * look.FogRgb[2], 0.05f);
	float const light = (EDGE_HAZE_DAY + (EDGE_HAZE_NIGHT - EDGE_HAZE_DAY) * look.Moon) * (1.0f + (EDGE_HAZE_OVERCAST - 1.0f) * look.Cover);
	for (int i = 0; i < 3; i++) {
		rgb[i] = std::clamp(look.FogRgb[i] / luma * look.SkyRel[i] * EDGE_HAZE_TINT[i] * light, 0.0f, 1.0f);
	}
}


void ShroudFX_Update(Rect const & tacticalrect, int tacpixelx, int tacpixely)
{
	BStart(BENCH_SHROUDFX);
	_WorldClip = false;
	Log_Edge_State(tacticalrect, tacpixelx, tacpixely);

	if (!_ReplaceEdges) {
		_NeedResync = true;	// Pick the state up afresh once the layer is back.
		_HaveSimTick = false;
		float const zero_uv[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		Video_Set_Shroud_Overlay(0, 0, 0, 0, zero_uv, 0.0f, 0.0f, 0.0f);
		BEnd(BENCH_SHROUDFX);
		return;
	}

	int n = Map.PlayRect.Width + Map.PlayRect.Height + 2;
	n = std::min(std::max(n, 8), (int)MAP_CELL_W);
	int sub = std::min(MAX_SUB, std::max(1, MAX_TEXTURE / n));

	if (n != _N || sub != _S) {
		_N = n;
		_S = sub;
		_TW = n * sub;
		size_t const cells = (size_t)n * (size_t)n;
		_ScreenOwner.assign(cells, -1);
		_ShroudTarget.assign(cells, 255);
		_ShroudLevel.assign(cells, 255);
		_FogTarget.assign(cells, 0);
		_FogLevel.assign(cells, 0);
		_InActive.assign(cells, 0);
		_DirtyStamp.assign(cells, 0);
		_Active.clear();
		_Dirty.clear();
		_Texels.assign((size_t)_TW * (size_t)_TW, 0xFF000000u);
		_WideDirtyStamp.assign(cells, 0);
		_WideDirty.clear();
		_WideTexels.clear();
		_TableS = 0;
		_NeedResync = true;
	}
	if (_TableS != _S) {
		Build_Tables(_S);
	}
	// The wide tail's buffer exists only while the option is past 1.2.
	if (_WideRadius > 0 && _WideTexels.size() != (size_t)_TW * (size_t)_TW) {
		_WideTexels.assign((size_t)_TW * (size_t)_TW, (unsigned short)0x00FFu);
		_WideDirty.clear();
		_NeedResync = true;
	} else if (_WideRadius == 0 && !_WideTexels.empty()) {
		_WideTexels.clear();
		_WideTexels.shrink_to_fit();
		_WideDirty.clear();
	}
	if (_LastLocalRect != Map.LocalRect) {
		_LastLocalRect = Map.LocalRect;
		_NeedResync = true;
	}
	if (Frame < _LastFrame || Frame > _LastFrame + 60) {
		_NeedResync = true;	// New scenario, a load or a long gap: snap to the current state.
	}
	if (_NeedResync) {
		Refresh_Ground_End(true);
	}
	// Not only on a resync: the edge box and the far apron must never be a map or a view behind.
	Update_Border_Metrics();

	int const texture = Video_Set_Shroud_Mask_Size(_TW, _TW);
	if (texture == 0) {
		BEnd(BENCH_SHROUDFX);
		return;
	}
	if (texture == 2) {
		_UploadAll = true;
	}
	int const wide_texture = Video_Set_Shroud_Wide_Size(_WideRadius > 0 ? _TW : 0, _WideRadius > 0 ? _TW : 0);
	_WideTexture = wide_texture != 0;
	if (wide_texture == 2) {
		_WideUploadAll = true;
	}

	double const sim_tick = (double)Frame + (double)std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	double delta_ticks = 0.0;
	if (_HaveSimTick) {
		delta_ticks = std::clamp(sim_tick - _LastSimTick, 0.0, (double)std::max(REVEAL_TICKS, HIDE_TICKS));
	}
	_LastSimTick = sim_tick;
	_HaveSimTick = true;

	if (_NeedResync) {
		unsigned long long const t0 = Cost_Clock();
		Resync();
		unsigned long long const clk = Cost_Clock() - t0;
		_CostResyncClk += clk;
		_CostResyncMaxClk = std::max(_CostResyncMaxClk, clk);
		_CostResyncs++;
	} else if (!_Active.empty()) {
		/*
		 * Ease changed cells in simulation-tick time (Frame + sub-tick alpha) so reveal/fog
		 * fade speed scales automatically with GameSpeed (including unpaced full speed).
		 */
		/*
		 * Clearing (the level falls: ground revealed, fog lifting) is quicker than covering
		 * (the level rises: fog returning, ground re-shrouded), so a moving unit's edge goes out
		 * promptly. The blur that makes the edge smooth is spatial only: it adds no delay.
		 */
		_FadeCarry += (float)delta_ticks * 255.0f / REVEAL_TICKS;
		_FadeCarryUp += (float)delta_ticks * 255.0f / HIDE_TICKS;
		int const step = (int)_FadeCarry;
		int const step_up = (int)_FadeCarryUp;
		_FadeCarry -= (float)step;
		_FadeCarryUp -= (float)step_up;
		if (step > 0 || step_up > 0) {
			for (size_t a = 0; a < _Active.size(); ) {
				int const i = _Active[a];
				int const st = _ShroudTarget[i];
				int sl = _ShroudLevel[i];
				sl = sl < st ? std::min(sl + step_up, st) : std::max(sl - step, st);
				_ShroudLevel[i] = (unsigned char)sl;

				int const ft = _FogTarget[i];
				int fl = _FogLevel[i];
				fl = fl < ft ? std::min(fl + step_up, ft) : std::max(fl - step, ft);
				_FogLevel[i] = (unsigned char)fl;

				Mark_Dirty_Around(i % _N, i / _N);
				if (sl == st && fl == ft) {
					_InActive[i] = 0;
					_Active[a] = _Active.back();
					_Active.pop_back();
				} else {
					a++;
				}
			}
		}
	} else {
		_FadeCarry = 0.0f;
		_FadeCarryUp = 0.0f;
	}
	// Frozen while the game is paused (no tick passes). The wrap, 5 turns, is a whole turn of every
	// phase term in fs_shroud.sc, so it does not jump.
	_DriftPhase = std::fmod(_DriftPhase + (float)delta_ticks * DRIFT_RADIANS_PER_TICK, 31.4159265f);

	unsigned long long const cost_n0 = Cost_Clock();
	_CostNarrowCells += (long long)_Dirty.size();
	if (!_Dirty.empty()) {
		/*
		 * Upload per tile rather than one box around every change, so units changing the shroud at
		 * opposite ends of a big map do not re-send most of the mask every frame.
		 */
		int const tiles = (_N + MASK_TILE - 1) / MASK_TILE;
		if ((int)_TileBox.size() != tiles * tiles * 4) {
			_TileBox.assign((size_t)tiles * tiles * 4, 0);
			_TileUsed.assign((size_t)tiles * tiles, 0);
		}
		_TilesTouched.clear();
		for (int i : _Dirty) {
			int const x = i % _N;
			int const y = i / _N;
			Rebuild_Cell(x, y);
			int const tile = (y / MASK_TILE) * tiles + (x / MASK_TILE);
			int * box = &_TileBox[(size_t)tile * 4];
			if (!_TileUsed[tile]) {
				_TileUsed[tile] = 1;
				_TilesTouched.push_back(tile);
				box[0] = x;
				box[1] = y;
				box[2] = x;
				box[3] = y;
			} else {
				box[0] = std::min(box[0], x);
				box[1] = std::min(box[1], y);
				box[2] = std::max(box[2], x);
				box[3] = std::max(box[3], y);
			}
		}
		_Dirty.clear();
		for (int tile : _TilesTouched) {
			int const * box = &_TileBox[(size_t)tile * 4];
			if (!_UploadAll) {
				Video_Update_Shroud_Mask(box[0] * _S, box[1] * _S, (box[2] - box[0] + 1) * _S, (box[3] - box[1] + 1) * _S, _Texels.data(), _TW);
			}
			_TileUsed[tile] = 0;
		}
	}
	if (_UploadAll) {
		Video_Update_Shroud_Mask(0, 0, _TW, _TW, _Texels.data(), _TW);
		_UploadAll = false;
	}
	unsigned long long const cost_w0 = Cost_Clock();
	_CostNarrowClk += cost_w0 - cost_n0;
	_CostWideCells += _WideTexels.empty() ? 0 : (long long)_WideDirty.size();
	// The same for the wide tail, per tile.
	if (!_WideDirty.empty() && !_WideTexels.empty()) {
		int const tiles = (_N + MASK_TILE - 1) / MASK_TILE;
		if ((int)_TileBox.size() != tiles * tiles * 4) {
			_TileBox.assign((size_t)tiles * tiles * 4, 0);
			_TileUsed.assign((size_t)tiles * tiles, 0);
		}
		_TilesTouched.clear();
		for (int i : _WideDirty) {
			int const x = i % _N;
			int const y = i / _N;
			Rebuild_Wide_Cell(x, y);
			int const tile = (y / MASK_TILE) * tiles + (x / MASK_TILE);
			int * box = &_TileBox[(size_t)tile * 4];
			if (!_TileUsed[tile]) {
				_TileUsed[tile] = 1;
				_TilesTouched.push_back(tile);
				box[0] = x;
				box[1] = y;
				box[2] = x;
				box[3] = y;
			} else {
				box[0] = std::min(box[0], x);
				box[1] = std::min(box[1], y);
				box[2] = std::max(box[2], x);
				box[3] = std::max(box[3], y);
			}
		}
		for (int tile : _TilesTouched) {
			int const * box = &_TileBox[(size_t)tile * 4];
			if (!_WideUploadAll && _WideTexture) {
				Video_Update_Shroud_Wide(box[0] * _S, box[1] * _S, (box[2] - box[0] + 1) * _S, (box[3] - box[1] + 1) * _S, _WideTexels.data(), _TW);
				_CostWideTexels += (long long)(box[2] - box[0] + 1) * _S * (box[3] - box[1] + 1) * _S;
			}
			_TileUsed[tile] = 0;
		}
	}
	_WideDirty.clear();
	if (_WideUploadAll && _WideTexture && !_WideTexels.empty()) {
		Video_Update_Shroud_Wide(0, 0, _TW, _TW, _WideTexels.data(), _TW);
		_WideUploadAll = false;
	}
	_CostWideClk += Cost_Clock() - cost_w0;
	if (_CostLog && ++_CostFrames >= 128) {
		// Time stamp counter ticks (not wall time: the simulation never reads it); divide by the counter's rate.
		DebugString("[SHROUD_COST] frame=%d frames=%d option=%.2f feather=%.2f wide_kr=%.3f N=%d S=%d narrow_cells=%lld narrow_tsc=%llu wide_cells=%lld wide_tsc=%llu wide_upload_texels=%lld resyncs=%d resync_tsc=%llu resync_max_tsc=%llu\n",
			(int)Frame, _CostFrames, _OptionFeather, _FeatherCells, _WideKernelRadius, _N, _S, _CostNarrowCells, _CostNarrowClk, _CostWideCells, _CostWideClk, _CostWideTexels,
			_CostResyncs, _CostResyncClk, _CostResyncMaxClk);
		_CostFrames = 0;
		_CostNarrowCells = 0;
		_CostWideCells = 0;
		_CostWideTexels = 0;
		_CostNarrowClk = 0;
		_CostWideClk = 0;
		_CostResyncClk = 0;
		_CostResyncMaxClk = 0;
		_CostResyncs = 0;
	}

	if (++_Stamp == 0) {
		std::fill(_DirtyStamp.begin(), _DirtyStamp.end(), 0u);
		std::fill(_WideDirtyStamp.begin(), _WideDirtyStamp.end(), 0u);
		_Stamp = 1;
	}

	/*
	 * The overlay covers the whole tactical view. Outside the playable area the mask is black
	 * (unexplored cells plus the border term), so objects, glows and lights drawn out there are
	 * hidden along with the void. Map screen pixel (px, py) to cell (px / W + py / H, py / H - px / W) / N.
	 */
	Rect const clip = tacticalrect;
	if (clip.Width <= 0 || clip.Height <= 0) {
		float const zero_uv[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		Video_Set_Shroud_Overlay(0, 0, 0, 0, zero_uv, 0.0f, 0.0f, 0.0f);
		_LastFrame = Frame;
		BEnd(BENCH_SHROUDFX);
		return;
	}

	double const n_inv = 1.0 / (double)_N;
	double const iw = 1.0 / (double)ISO_TILE_PIXEL_W;
	double const ih = 1.0 / (double)ISO_TILE_PIXEL_H;
	double const px = (double)tacpixelx + (double)(clip.X - tacticalrect.X);
	double const py = (double)tacpixely + (double)(clip.Y - tacticalrect.Y);
	float const uv[6] = {
		(float)((px * iw + py * ih) * n_inv), (float)(iw * n_inv), (float)(ih * n_inv),
		(float)((py * ih - px * iw) * n_inv), (float)(-iw * n_inv), (float)(ih * n_inv)
	};
	/*
	 * Constants for fs_shroud.sc. The drift is kept below the ramp start so it cannot light or
	 * darken ground that is not on an edge; the border box is the one the old bake used.
	 */
	_WorldClip = _HasSoftEdge;
	float edge_haze[3] = {};
	if (_HasSoftEdge && EdgeScenery::Open_Sides() != 0) {
		Edge_Haze_Color(edge_haze);
	}
	float const params[36] = {
		(float)_TW, (float)_N, _DriftPhase, std::min(DRIFT_AMPLITUDE, 0.4f * _RampLow),
		_EdgeLeft, _EdgeRight, _EdgeTop, _EdgeBottom,
		_BorderPxX, _BorderPxY, _HasBorder ? 1.0f : 0.0f, FOG_DIM,
		_RampLow, _RampHigh, 1.0f, (_WideRadius > 0 && _WideTexture && !_WideTexels.empty()) ? 1.0f : 0.0f,	// u_shRamp.w: the wide tail.
		_WorldClip ? 1.0f : 0.0f, (float)_TW, (float)_N, float(ISO_TILE_PIXEL_W),
		_SoftInner[0], _SoftInner[1], _SoftInner[2], _SoftInner[3],
		_SoftOuter[0], _SoftOuter[1], _SoftOuter[2], _SoftOuter[3],
		_SoftOpen[0], _SoftOpen[1], _SoftOpen[2], _SoftOpen[3],
		edge_haze[0], edge_haze[1], edge_haze[2], 0.0f
	};
	Video_Set_Shroud_Params(params);

	// Map edge diagnosis (R5): the mask coverage fs_shroud.sc holds past the box (read on the outermost cells' centre line).
	static int _edge_log_frame = -100000;
	if (_HasBorder && (Frame < _edge_log_frame || Frame - _edge_log_frame >= 900)) {
		_edge_log_frame = Frame;
		auto const cov = [](float wx, float wy, int & s, int & f) {
			float const cx = wy / 24.0f + wx / 48.0f;
			float const cy = wy / 24.0f - wx / 48.0f;
			int const tx = (int)std::floor(cx * (float)_S);
			int const ty = (int)std::floor(cy * (float)_S);
			s = f = -1;
			if (tx >= 0 && ty >= 0 && tx < _TW && ty < _TW) {
				unsigned int const t = _Texels[(size_t)ty * _TW + tx];
				s = (int)(t & 0xFFu);
				f = (int)((t >> 8) & 0xFFu);
			}
		};
		int ts, tf, ls, lf, cs, cf;
		cov(0.5f * (_EdgeLeft + _EdgeRight), _EdgeTop, ts, tf);
		cov(_EdgeLeft, 0.5f * (_EdgeTop + _EdgeBottom), ls, lf);
		cov(_EdgeLeft, _EdgeTop, cs, cf);
		DebugString("[SHROUD_EDGE] frame=%d soft_edge=%.2f feather=%.2f ramp_lo=%.3f wide_kr=%.3f no_shroud=%d fog_of_war=%d shroud/fog of 255 past the box: top=%d/%d left=%d/%d corner=%d/%d\n",
			Frame, _WorldClip ? 1.0f : 0.0f, _FeatherCells, _RampLow, _WideKernelRadius, No_Shroud_Session() ? 1 : 0,
			(Scen != NULL && Scen->Special.IsFogOfWar) ? 1 : 0, ts, tf, ls, lf, cs, cf);
	}
	// The soft edge is shroud like any other, so its cloud shows in a session with nothing else hidden too.
	// Without it and with nothing that can be hidden there is no cloud: the map edge fades into the dark backdrop.
	float const haze = (No_Shroud_Session() && !_WorldClip) ? 0.0f : _HazeScale;
	Video_Set_Shroud_Overlay(clip.X, clip.Y, clip.Width, clip.Height, uv,
		HAZE_R * haze, HAZE_G * haze, HAZE_B * haze);

	_LastFrame = Frame;
	BEnd(BENCH_SHROUDFX);
}
