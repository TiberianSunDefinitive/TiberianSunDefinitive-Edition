// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landplan.h"

#include "halfcliff.h"
#include "overlay.hh"
#include "ramp.hh"
#include "rampcorners.h"
#include "rmgramps.h"
#include "rmgslopes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <queue>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

namespace LandPlan {

namespace {

enum RampChoiceId {
	CHOICE_CLIFF = 0,
	CHOICE_HALF = 1,
	CHOICE_CURVED = 2,
	CHOICE_CURVED_ROAD = 3,
	CHOICE_SLOPE = 4,
};

constexpr int SIDE_DX[4] = {0, 1, 0, -1};		// NORTH, EAST, SOUTH, WEST
constexpr int SIDE_DY[4] = {-1, 0, 1, 0};

// Matches RampType 1..4 (WEST=1, NORTH=2, EAST=3, SOUTH=4) for our Side (NORTH=0, EAST=1, SOUTH=2, WEST=3).
constexpr int RAMP_FOR_SIDE[4] = {RAMP_NORTH, RAMP_EAST, RAMP_SOUTH, RAMP_WEST};

// Matches RMGRamps::SIDE_* (SIDE_S=0, SIDE_E=1, SIDE_N=2, SIDE_W=3).
constexpr int RMG_RAMP_SIDE[4] = {RMGRamps::SIDE_N, RMGRamps::SIDE_E, RMGRamps::SIDE_S, RMGRamps::SIDE_W};

// Matches RMGRoads::NORTH/EAST/SOUTH/WEST (0, 1, 2, 3 — identical to LandPlan::Side).
constexpr int FULL_BACK_DX[6] = {0, -1, 2, 1, -1, 1};		// cell.cpp:1575-1580
constexpr int FULL_BACK_DY[6] = {-1, 0, 2, 1, 1, -1};

constexpr int MAX_SLOPE_TRACE = 400;

struct CellState {
	std::int32_t Tile = MapLand::TILE_NONE;
	std::uint8_t SubTile = 0;
	int Height = 0;
	std::int32_t Overlay = MapLand::OVERLAY_NONE;
	std::uint8_t OverlayData = 0;
	int Ramp = 0;
	Ground Kind = Ground::CLEAR;
	bool Present = false;
};

struct Patch {
	Place At;
	std::int32_t Tile = MapLand::TILE_NONE;
	std::uint8_t SubTile = 0;
	int Height = 0;
	bool ClearOverlay = true;
};

std::uint64_t Pack_Place(int x, int y) noexcept
{
	return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32)
		| static_cast<std::uint32_t>(y);
}

int Wrap_Variant(int variant, int count) noexcept
{
	if (count <= 0) return 0;
	int const m = variant % count;
	return m < 0 ? m + count : m;
}

bool Is_Tiberium_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_LARGE_TIBERIUM01 && ov <= OVERLAY_LARGE_TIBERIUM12)
		|| (ov >= OVERLAY_TIBERIUM01 && ov <= OVERLAY_TIBERIUM20)
		|| (ov >= OVERLAY_TIBERIUM2_01 && ov <= OVERLAY_TIBERIUM2_20)
		|| (ov >= OVERLAY_TIBERIUM3_01 && ov <= OVERLAY_TIBERIUM3_20);
}

bool Is_Bridge_Overlay(std::int32_t ov) noexcept
{
	return ov == OVERLAY_BRIDGE1 || ov == OVERLAY_BRIDGE2
		|| ov == OVERLAY_RAIL_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE2
		|| (ov >= OVERLAY_LOWBRIDGE_01 && ov <= OVERLAY_LOWBRIDGE_28)
		|| (ov >= OVERLAY_LOWBRIDGE_FAKE_END1 && ov <= OVERLAY_LOWBRIDGE_FAKE_END4)
		|| (ov >= OVERLAY_NARROW_LOWBRIDGE_01 && ov <= OVERLAY_NARROW_LOWBRIDGE_E4)
		|| (ov >= OVERLAY_SINGLE_LOWBRIDGE_01 && ov <= OVERLAY_SINGLE_LOWBRIDGE_E4)
		|| (ov >= OVERLAY_HIGHBRIDGE_TWO_EW && ov <= OVERLAY_ELEVRAIL_RAMP);
}

bool Is_Rail_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_TRAIN_01 && ov <= OVERLAY_TRAIN_16)
		|| (ov >= OVERLAY_TRAIN_TUNNEL_01 && ov <= OVERLAY_TRAIN_TUNNEL_04);
}

bool Is_Wall_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_SANDBAG_WALL && ov <= OVERLAY_WOOD_WALL)
		|| ov == OVERLAY_FENCE || ov == OVERLAY_NOD_WALL;
}

char const * Overlay_Block_Reason(std::int32_t ov) noexcept
{
	if (ov == MapLand::OVERLAY_NONE || Is_Tiberium_Overlay(ov)) return nullptr;
	if (Is_Bridge_Overlay(ov)) return "A bridge is in the way.";
	if (Is_Rail_Overlay(ov)) return "A railway is in the way.";
	if (Is_Wall_Overlay(ov)) return "A wall is in the way.";
	return "Something is in the way.";
}

CellState Read_Cell(Land const & land, Book const & book, int x, int y)
{
	CellState out;
	MapLand::Cell const * const c = land.Get(x, y);
	if (c == nullptr) return out;
	out.Present = true;
	out.Tile = c->Tile;
	out.SubTile = c->SubTile;
	out.Height = c->Height;
	out.Overlay = c->Overlay;
	out.OverlayData = c->OverlayData;
	if (c->Tile != MapLand::TILE_NONE) {
		TileShape const & shape = book.Shape(c->Tile);
		if (shape.Exists() && c->SubTile < shape.Subs.size() && shape.Subs[c->SubTile].Present) {
			SubShape const & sub = shape.Subs[c->SubTile];
			out.Ramp = sub.Ramp;
			out.Kind = sub.Kind;
		}
	}
	return out;
}

CellState State_From_Patch(Land const & land, Book const & book, Patch const & p)
{
	CellState out = Read_Cell(land, book, p.At.X, p.At.Y);
	out.Present = true;
	out.Tile = p.Tile;
	out.SubTile = p.SubTile;
	out.Height = p.Height;
	if (p.ClearOverlay) {
		out.Overlay = MapLand::OVERLAY_NONE;
		out.OverlayData = 0;
	}
	out.Ramp = 0;
	out.Kind = Ground::CLEAR;
	if (p.Tile != MapLand::TILE_NONE) {
		TileShape const & shape = book.Shape(p.Tile);
		if (shape.Exists() && p.SubTile < shape.Subs.size() && shape.Subs[p.SubTile].Present) {
			SubShape const & sub = shape.Subs[p.SubTile];
			out.Ramp = sub.Ramp;
			out.Kind = sub.Kind;
		}
	}
	return out;
}

// Fast zero-copy view of Land with a small list of pending cell edits overlaid.
class OverlayView {
public:
	OverlayView(Land const & land, Book const & book, std::vector<Patch> const & patches)
		: LandRef(land), BookRef(book)
	{
		if (patches.empty()) return;
		MinX = MaxX = patches[0].At.X;
		MinY = MaxY = patches[0].At.Y;
		for (Patch const & p : patches) {
			MinX = std::min(MinX, p.At.X);
			MaxX = std::max(MaxX, p.At.X);
			MinY = std::min(MinY, p.At.Y);
			MaxY = std::max(MaxY, p.At.Y);
		}
		GridW = MaxX - MinX + 1;
		GridH = MaxY - MinY + 1;
		States.reserve(patches.size());
		if (static_cast<std::int64_t>(GridW) * GridH <= 4096) {
			UseGrid = true;
			Grid.assign(static_cast<std::size_t>(GridW * GridH), -1);
			for (Patch const & p : patches) {
				int const idx = (p.At.Y - MinY) * GridW + (p.At.X - MinX);
				if (Grid[static_cast<std::size_t>(idx)] >= 0) {
					States[static_cast<std::size_t>(Grid[static_cast<std::size_t>(idx)])] = State_From_Patch(land, book, p);
				} else {
					Grid[static_cast<std::size_t>(idx)] = static_cast<int>(States.size());
					States.push_back(State_From_Patch(land, book, p));
				}
			}
		} else {
			Map.reserve(patches.size() * 2 + 1);
			for (Patch const & p : patches) {
				Map[Pack_Place(p.At.X, p.At.Y)] = State_From_Patch(land, book, p);
			}
		}
	}

	CellState At(int x, int y) const
	{
		if (UseGrid) {
			if (x >= MinX && x <= MaxX && y >= MinY && y <= MaxY) {
				int const slot = Grid[static_cast<std::size_t>((y - MinY) * GridW + (x - MinX))];
				if (slot >= 0) return States[static_cast<std::size_t>(slot)];
			}
			return Read_Cell(LandRef, BookRef, x, y);
		}
		auto const it = Map.find(Pack_Place(x, y));
		if (it != Map.end()) return it->second;
		return Read_Cell(LandRef, BookRef, x, y);
	}

	bool Is_Half_Rock(CellState const & s) const
	{
		if (s.Kind != Ground::ROCK || s.Tile == MapLand::TILE_NONE) return false;
		if (HalfCliff::Role_Of_Tile(s.Tile) != HalfCliff::Role::NONE) return true;
		int const further = HalfCliff::Further_Of_Tile(s.Tile);
		if (further < 0) return false;
		if (further == HalfCliff::FURTHER_RETAINING_WALLS || HalfCliff::Is_Half_Slope(further)) return true;
		if (further == HalfCliff::FURTHER_CURVED_RAMPS) {
			int const piece = s.Tile - HalfCliff::FURTHER_SETS[further].FirstTile;
			return RMGRamps::Is_Half_Bank_Cell(piece, s.SubTile);
		}
		if (further == HalfCliff::FURTHER_SLOPE_FLANKS) {
			int const piece = s.Tile - HalfCliff::FURTHER_SETS[further].FirstTile;
			return !HalfCliff::Is_Flank_Full(piece);
		}
		return false;
	}

	// Effective ground after CellClass::Recalc_Attributes cliff-back rules (cell.cpp:1574-1589, 7162-7174).
	Ground Effective_Ground(int x, int y) const
	{
		CellState const s = At(x, y);
		if (!s.Present) return Ground::ROCK;
		if (Is_Wall_Overlay(s.Overlay)) return Ground::ROCK;
		Ground g = s.Kind;
		bool const back_sensitive = (g == Ground::CLEAR || g == Ground::WATER || g == Ground::BEACH || g == Ground::ICE);
		if (!back_sensitive) return g;

		for (int i = 0; i < 6; ++i) {
			CellState const n = At(x + FULL_BACK_DX[i], y + FULL_BACK_DY[i]);
			if (n.Present && n.Height >= s.Height + 4) {
				return Ground::ROCK;
			}
		}

		if (s.Ramp == 0) {
			HalfCliff::BackNeighbour nb[HalfCliff::BACK_NEIGHBOURS];
			for (int i = 0; i < HalfCliff::BACK_NEIGHBOURS; ++i) {
				CellState const n = At(x + HalfCliff::BACK_DX[i], y + HalfCliff::BACK_DY[i]);
				nb[i].Height = n.Present ? n.Height : 0;
				nb[i].HalfRock = n.Present && n.Height >= s.Height + HalfCliff::LEVELS && Is_Half_Rock(n);
			}
			if (HalfCliff::Back_Row_Closed(s.Height, false, nb)) {
				return Ground::ROCK;
			}
		}
		return g;
	}

	bool Drivable(int x, int y) const
	{
		if (!LandRef.In_Bounds(x, y)) return false;
		Ground const g = Effective_Ground(x, y);
		return g == Ground::CLEAR || g == Ground::ROUGH || g == Ground::ROAD || g == Ground::BEACH || g == Ground::ICE;
	}

	// FootClass::Can_Reach (foot.cpp:4070-4081) between two adjacent cells.
	bool Can_Step(int x1, int y1, int x2, int y2) const
	{
		if (!Drivable(x1, y1) || !Drivable(x2, y2)) return false;
		CellState const a = At(x1, y1);
		CellState const b = At(x2, y2);
		return RMGRamps::Can_Reach(a.Height, a.Ramp, b.Height, b.Ramp);
	}

private:
	Land const & LandRef;
	Book const & BookRef;
	int MinX = 0, MaxX = -1, MinY = 0, MaxY = -1;
	int GridW = 0, GridH = 0;
	bool UseGrid = false;
	std::vector<int> Grid;
	std::vector<CellState> States;
	std::unordered_map<std::uint64_t, CellState> Map;
};

bool Corners_Match(CellState const & a, CellState const & b, int side) noexcept
{
	int const ra = (a.Ramp >= 0 && a.Ramp < RampCorners::COUNT) ? a.Ramp : 0;
	int const rb = (b.Ramp >= 0 && b.Ramp < RampCorners::COUNT) ? b.Ramp : 0;
	int ca[4], cb[4];
	for (int i = 0; i < 4; ++i) {
		ca[i] = a.Height + RampCorners::Levels[ra][i];
		cb[i] = b.Height + RampCorners::Levels[rb][i];
	}
	switch (side) {
	case NORTH: return ca[0] == cb[3] && ca[1] == cb[2];
	case EAST:  return ca[1] == cb[0] && ca[2] == cb[3];
	case SOUTH: return ca[3] == cb[0] && ca[2] == cb[1];
	case WEST:  return ca[0] == cb[1] && ca[3] == cb[2];
	default: return false;
	}
}

int Ramp_From_Corners(int const c[4], int & out_height) noexcept
{
	int lo = c[0], hi = c[0];
	for (int i = 1; i < 4; ++i) {
		if (c[i] < lo) lo = c[i];
		if (c[i] > hi) hi = c[i];
	}
	if (hi - lo > 2) return -1;
	int rel[4] = {c[0] - lo, c[1] - lo, c[2] - lo, c[3] - lo};
	for (int r = 0; r < RampCorners::COUNT - 2; ++r) {
		if (RampCorners::Levels[r][0] == rel[0] && RampCorners::Levels[r][1] == rel[1]
			&& RampCorners::Levels[r][2] == rel[2] && RampCorners::Levels[r][3] == rel[3]) {
			out_height = lo;
			return r;
		}
	}
	return -1;
}

bool Has_Tube_At(Land const & land, Place p) noexcept
{
	for (MapLand::Tube const & t : land.Tubes()) {
		if (t.Enter == p || t.Exit == p) return true;
	}
	return false;
}

bool Equal_NoCase(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		unsigned char ca = static_cast<unsigned char>(a[i]);
		unsigned char cb = static_cast<unsigned char>(b[i]);
		if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + ('a' - 'A'));
		if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + ('a' - 'A'));
		if (ca != cb) return false;
	}
	return true;
}

char const * Standing_Reason(Standing const & s) noexcept
{
	if (Equal_NoCase(s.Section, "Structures")) return "A building is in the way.";
	if (Equal_NoCase(s.Section, "Terrain")) return "A tree is in the way.";
	if (Equal_NoCase(s.Section, "Units") || Equal_NoCase(s.Section, "Infantry") || Equal_NoCase(s.Section, "Aircraft")) {
		return "A unit is in the way.";
	}
	return "Something is in the way.";
}

bool Is_Standing_Reason(std::string_view why) noexcept
{
	return why == "A building is in the way." || why == "A tree is in the way."
		|| why == "A unit is in the way." || why == "Something is in the way.";
}

struct StandingIndex {
	std::unordered_map<std::uint64_t, char const *> Map;

	explicit StandingIndex(std::vector<Standing> const & list)
	{
		if (list.empty()) return;
		for (Standing const & s : list) {
			char const * const why = Standing_Reason(s);
			for (Place const & p : s.Cells) {
				Map.emplace(Pack_Place(p.X, p.Y), why);
			}
		}
	}

	char const * At(Place p) const noexcept
	{
		if (Map.empty()) return nullptr;
		auto const it = Map.find(Pack_Place(p.X, p.Y));
		return it == Map.end() ? nullptr : it->second;
	}
};

char const * Cell_Blocked_Reason(Land const & land, Book const & book, StandingIndex const & standing, Place p, bool allow_rock)
{
	if (!land.In_Bounds(p.X, p.Y)) return "Not enough room for a ramp here.";
	if (Has_Tube_At(land, p)) return "A tunnel is in the way.";
	if (char const * const st_why = standing.At(p)) return st_why;
	CellState const s = Read_Cell(land, book, p.X, p.Y);
	if (char const * ov_why = Overlay_Block_Reason(s.Overlay)) return ov_why;
	if (s.Kind == Ground::WATER) return "Water is in the way.";
	if (s.Kind == Ground::TUNNEL) return "A tunnel is in the way.";
	if (s.Kind == Ground::RAIL) return "A railway is in the way.";
	if (!allow_rock && s.Kind == Ground::ROCK) return "Use a cliff ramp on a cliff edge.";
	return nullptr;
}

// Identifies whether a tile belongs to a plain/slope cliff or half-cliff set with RMGSlopes 40-piece layout.
struct CliffTileInfo {
	int SetFirst = -1;
	int PlainPiece = -1;
	bool IsFull = false;
	HalfCliff::SlopeKind SlopeKind = HalfCliff::SlopeKind::NONE;
};

CliffTileInfo Identify_Cliff_Tile(Book const & book, std::int32_t tile)
{
	CliffTileInfo info;
	if (tile == MapLand::TILE_NONE) return info;

	if (TileSet const * cs = book.Set("CliffSet")) {
		if (tile >= cs->First && tile < cs->First + cs->Count && tile - cs->First < RMGSlopes::PIECES) {
			info.SetFirst = cs->First;
			info.PlainPiece = tile - cs->First;
			info.IsFull = true;
			return info;
		}
	}
	if (TileSet const * hcs = book.Set("HalfCliffSet")) {
		if (tile >= hcs->First && tile < hcs->First + hcs->Count && tile - hcs->First < RMGSlopes::PIECES) {
			info.SetFirst = hcs->First;
			info.PlainPiece = tile - hcs->First;
			info.IsFull = false;
			return info;
		}
	}
	int const further = HalfCliff::Further_Of_Tile(tile);
	if (further >= 0) {
		int const first = HalfCliff::FURTHER_SETS[further].FirstTile;
		int const piece = tile - first;
		HalfCliff::PlainPiece const pp = HalfCliff::Plain_Piece(further, piece);
		if (pp.Set == HalfCliff::PlainSet::CLIFF || pp.Set == HalfCliff::PlainSet::HALF_CLIFF) {
			info.SetFirst = first;
			info.PlainPiece = pp.Piece;
			info.IsFull = (pp.Set == HalfCliff::PlainSet::CLIFF);
			info.SlopeKind = HalfCliff::Slope_Kind_Of(further);
			return info;
		}
	}
	return info;
}

// Stamps all present subtiles of 'tile' at (ox, oy) with base height 'low'.
bool Append_Tile_Patches(Book const & book, std::int32_t tile, int ox, int oy, int low, std::vector<Patch> & patches, std::int32_t replace_lane_tile = MapLand::TILE_NONE, int replace_mode = 0)
{
	TileShape const & shape = book.Shape(tile);
	if (!shape.Exists()) return false;
	for (int sy = 0; sy < shape.Height; ++sy) {
		for (int sx = 0; sx < shape.Width; ++sx) {
			int const sub = sy * shape.Width + sx;
			SubShape const & ss = shape.Subs[static_cast<std::size_t>(sub)];
			if (!ss.Present) continue;
			// Matches IsometricTileClass::Mark (isotile.cpp:78-105) for SlopeSetPieces +5 and +8.
			bool const swap_p5 = (replace_mode == 5 && sx == 0);
			bool const swap_p8 = (replace_mode == 8 && sy == 0);
			if ((swap_p5 || swap_p8) && replace_lane_tile != MapLand::TILE_NONE) {
				patches.push_back(Patch{{ox + sx, oy + sy}, replace_lane_tile, 0, low + ss.Height, true});
			} else {
				patches.push_back(Patch{{ox + sx, oy + sy}, tile, static_cast<std::uint8_t>(sub), low + ss.Height, true});
			}
		}
	}
	return true;
}

// Splits any 2-cell straight cliff/half-cliff/slope piece clipped by 'patches' into its 1-cell straight twin.
void Mend_Clipped_Cliffs(Land const & land, Book const & book, int side, int low, int drop, std::vector<Patch> & patches)
{
	std::set<std::uint64_t> covered;
	for (Patch const & p : patches) {
		covered.insert(Pack_Place(p.At.X, p.At.Y));
	}

	int const single_piece = RMGSlopes::Single_Of(side);
	bool const has_foot = (side == SOUTH || side == EAST);
	int const along_dx = (side == NORTH || side == SOUTH) ? 1 : 0;
	int const along_dy = (side == NORTH || side == SOUTH) ? 0 : 1;

	std::vector<Patch> extra;
	std::set<std::uint64_t> mended;

	auto check_neighbor = [&](int nx, int ny) {
		if (!land.In_Bounds(nx, ny)) return;
		if (covered.count(Pack_Place(nx, ny)) || mended.count(Pack_Place(nx, ny))) return;
		CellState const s = Read_Cell(land, book, nx, ny);
		if (s.Tile == MapLand::TILE_NONE) return;
		CliffTileInfo const ci = Identify_Cliff_Tile(book, s.Tile);
		if (ci.PlainPiece < 0 || ci.IsFull != (drop == 4)) return;
		if (RMGSlopes::Edge_Of(ci.PlainPiece) != side) return;
		// Only 2-cell-long straight pieces can be cut in half along the cliff.
		if (ci.PlainPiece == single_piece) return;

		TileShape const & orig = book.Shape(s.Tile);
		if (!orig.Exists() || s.SubTile >= orig.Subs.size()) return;
		int const ox = nx - (s.SubTile % orig.Width);
		int const oy = ny - (s.SubTile / orig.Width);

		// Verify this 2-cell piece actually had its other half overwritten by our ramp.
		bool hit = false;
		for (int sy = 0; sy < orig.Height && !hit; ++sy) {
			for (int sx = 0; sx < orig.Width && !hit; ++sx) {
				if (covered.count(Pack_Place(ox + sx, oy + sy))) hit = true;
			}
		}
		if (!hit) return;

		std::int32_t const single_tile = ci.SetFirst + single_piece;
		TileShape const & single_shape = book.Shape(single_tile);
		if (!single_shape.Exists()) return;

		// Locate the rim cell of this surviving 1-cell column/row.
		int rx = nx;
		int ry = ny;
		if (has_foot && s.Height == low) {
			rx -= SIDE_DX[side];
			ry -= SIDE_DY[side];
		}
		if (!land.In_Bounds(rx, ry) || covered.count(Pack_Place(rx, ry)) || mended.count(Pack_Place(rx, ry))) return;
		if (has_foot && (!land.In_Bounds(rx + SIDE_DX[side], ry + SIDE_DY[side])
			|| covered.count(Pack_Place(rx + SIDE_DX[side], ry + SIDE_DY[side])))) {
			return;
		}
		// Replace the surviving half with the 1-cell straight piece from the same set.
		for (int sy = 0; sy < single_shape.Height; ++sy) {
			for (int sx = 0; sx < single_shape.Width; ++sx) {
				int const sub = sy * single_shape.Width + sx;
				SubShape const & ss = single_shape.Subs[static_cast<std::size_t>(sub)];
				if (!ss.Present) continue;
				int const px = rx + sx;
				int const py = ry + sy;
				extra.push_back(Patch{{px, py}, single_tile, static_cast<std::uint8_t>(sub), low + ss.Height, false});
				mended.insert(Pack_Place(px, py));
			}
		}
	};

	for (Patch const & p : patches) {
		check_neighbor(p.At.X - along_dx, p.At.Y - along_dy);
		check_neighbor(p.At.X + along_dx, p.At.Y + along_dy);
	}
	patches.insert(patches.end(), extra.begin(), extra.end());
}

// Checks every touched cell and its border for:
// 1. All patched cells in bounds & unblocked.
// 2. No passable-to-passable step without a slope, and shared corner heights match.
// 3. BFS with FootClass::Can_Reach connects low_entries to high_exits.
bool Validate_Candidate(
	Land const & land,
	Book const & book,
	StandingIndex const & standing,
	std::vector<Patch> const & patches,
	std::vector<Place> const & low_entries,
	std::vector<Place> const & high_exits,
	int expected_low,
	int expected_hi,
	bool allow_rock_overwrite,
	bool check_corners,
	std::string & why)
{
	if (patches.empty()) {
		why = "Nothing to change here.";
		return false;
	}

	int min_x = patches[0].At.X, max_x = patches[0].At.X;
	int min_y = patches[0].At.Y, max_y = patches[0].At.Y;

	for (Patch const & p : patches) {
		if (char const * blocked = Cell_Blocked_Reason(land, book, standing, p.At, allow_rock_overwrite)) {
			why = blocked;
			return false;
		}
		if (p.Height < 0 || p.Height > 127) {
			why = "The ground height cannot go there.";
			return false;
		}
		min_x = std::min(min_x, p.At.X);
		max_x = std::max(max_x, p.At.X);
		min_y = std::min(min_y, p.At.Y);
		max_y = std::max(max_y, p.At.Y);
	}
	for (Place const & p : low_entries) {
		if (!land.In_Bounds(p.X, p.Y)) {
			why = "Not enough room for a ramp here.";
			return false;
		}
		min_x = std::min(min_x, p.X); max_x = std::max(max_x, p.X);
		min_y = std::min(min_y, p.Y); max_y = std::max(max_y, p.Y);
	}
	for (Place const & p : high_exits) {
		if (!land.In_Bounds(p.X, p.Y)) {
			why = "Not enough room for a ramp here.";
			return false;
		}
		min_x = std::min(min_x, p.X); max_x = std::max(max_x, p.X);
		min_y = std::min(min_y, p.Y); max_y = std::max(max_y, p.Y);
	}

	OverlayView const view(land, book, patches);

	// No step without a slope or cliff across every modified cell and its 4-neighbours.
	for (Patch const & p : patches) {
		if (!view.Drivable(p.At.X, p.At.Y)) continue;
		CellState const a = view.At(p.At.X, p.At.Y);
		bool const a_multi = a.Tile != MapLand::TILE_NONE && book.Shape(a.Tile).Subs.size() > 1;
		for (int side = 0; side < 4; ++side) {
			int const nx = p.At.X + SIDE_DX[side];
			int const ny = p.At.Y + SIDE_DY[side];
			if (!land.In_Bounds(nx, ny)) continue;
			if (!view.Drivable(nx, ny)) continue;
			CellState const b = view.At(nx, ny);
			if (!RMGRamps::Can_Reach(a.Height, a.Ramp, b.Height, b.Ramp)) {
				why = "The ground around the edge is not level.";
				return false;
			}
			// Internal edges inside a single shipped multi-cell tile (e.g. ramp05.sno) are authored as one piece.
			bool const same_multi = a_multi && a.Tile == b.Tile;
			if (check_corners && !same_multi && !Corners_Match(a, b, side)) {
				why = "The ground around the edge is not level.";
				return false;
			}
		}
	}

	// Verify vehicles can drive from low_entries to high_exits via FootClass::Can_Reach.
	int const bx0 = min_x - 2;
	int const by0 = min_y - 2;
	int const bw = (max_x + 2) - bx0 + 1;
	int const bh = (max_y + 2) - by0 + 1;
	std::vector<unsigned char> goal(static_cast<std::size_t>(bw * bh), 0);
	bool any_goal = false;
	for (Place const & hi : high_exits) {
		if (!view.Drivable(hi.X, hi.Y) || view.At(hi.X, hi.Y).Height != expected_hi) continue;
		goal[static_cast<std::size_t>((hi.Y - by0) * bw + (hi.X - bx0))] = 1;
		any_goal = true;
	}
	if (!any_goal) {
		why = "A nearby cliff blocks the way up.";
		return false;
	}

	std::vector<unsigned char> seen(static_cast<std::size_t>(bw * bh), 0);
	std::queue<Place> q;
	for (Place const & e : low_entries) {
		if (!view.Drivable(e.X, e.Y) || view.At(e.X, e.Y).Height != expected_low) continue;
		int const idx = (e.Y - by0) * bw + (e.X - bx0);
		if (!seen[static_cast<std::size_t>(idx)]) {
			seen[static_cast<std::size_t>(idx)] = 1;
			q.push(e);
		}
	}
	if (q.empty()) {
		why = "A nearby cliff blocks the way up.";
		return false;
	}

	bool reached = false;
	while (!q.empty() && !reached) {
		Place const cur = q.front();
		q.pop();
		for (int side = 0; side < 4; ++side) {
			int const nx = cur.X + SIDE_DX[side];
			int const ny = cur.Y + SIDE_DY[side];
			if (nx < bx0 || ny < by0 || nx >= bx0 + bw || ny >= by0 + bh) continue;
			int const idx = (ny - by0) * bw + (nx - bx0);
			if (seen[static_cast<std::size_t>(idx)]) continue;
			if (!view.Can_Step(cur.X, cur.Y, nx, ny)) continue;
			if (goal[static_cast<std::size_t>(idx)]) {
				reached = true;
				break;
			}
			seen[static_cast<std::size_t>(idx)] = 1;
			q.push(Place{nx, ny});
		}
	}
	if (!reached) {
		why = "A nearby cliff blocks the way up.";
		return false;
	}
	return true;
}

Plan Build_Plan(Land const & land, std::vector<Patch> const & patches)
{
	Plan plan;
	std::unordered_map<std::uint64_t, Patch> dedup;
	std::vector<std::uint64_t> order;
	for (Patch const & p : patches) {
		std::uint64_t const key = Pack_Place(p.At.X, p.At.Y);
		if (dedup.find(key) == dedup.end()) {
			order.push_back(key);
		}
		dedup[key] = p;
	}
	for (std::uint64_t const key : order) {
		Patch const & p = dedup[key];
		plan.Shown.push_back(p.At);
		MapLand::Cell const * const before = land.Get(p.At.X, p.At.Y);
		if (before == nullptr) continue;
		MapLand::Cell after = *before;
		after.Present = true;
		after.Tile = p.Tile;
		after.SubTile = p.SubTile;
		after.Height = static_cast<std::int8_t>(p.Height);
		if (p.ClearOverlay) {
			after.Overlay = MapLand::OVERLAY_NONE;
			after.OverlayData = 0;
		}
		if (after != *before) {
			plan.Cells.Edits.push_back(MapLand::CellEdit{p.At.X, p.At.Y, *before, after});
		}
	}
	return plan;
}

struct EdgeHit {
	Place Rim;		// High-side cell on the edge.
	int Side = NORTH;
	int Low = 0;
	int Drop = 0;
	int Dist = 0;
	int Run = 0;
};

int Measure_Straight_Run(Land const & land, Place rim, int side, int low, int drop)
{
	int const adx = (side == NORTH || side == SOUTH) ? 1 : 0;
	int const ady = (side == NORTH || side == SOUTH) ? 0 : 1;
	int const hi = low + drop;
	int run = 1;
	for (int sign : {-1, 1}) {
		for (int step = 1; step <= 20; ++step) {
			int const rx = rim.X + sign * adx * step;
			int const ry = rim.Y + sign * ady * step;
			int const lx = rx + SIDE_DX[side];
			int const ly = ry + SIDE_DY[side];
			MapLand::Cell const * const hc = land.Get(rx, ry);
			MapLand::Cell const * const lc = land.Get(lx, ly);
			if (hc == nullptr || lc == nullptr || hc->Height != hi || lc->Height != low) break;
			++run;
		}
	}
	return run;
}

std::vector<EdgeHit> Find_Edges(Land const & land, Place at, int want_drop, bool any_step = false)
{
	std::vector<EdgeHit> hits;
	std::set<std::uint64_t> seen;

	auto consider = [&](Place rim, int side, int dist) {
		int const lx = rim.X + SIDE_DX[side];
		int const ly = rim.Y + SIDE_DY[side];
		MapLand::Cell const * const hc = land.Get(rim.X, rim.Y);
		MapLand::Cell const * const lc = land.Get(lx, ly);
		if (hc == nullptr || lc == nullptr) return;
		int const drop = hc->Height - lc->Height;
		if (any_step) {
			if (drop < 1 || drop > 4) return;
		} else {
			if (drop != want_drop) return;
		}
		std::uint64_t const key = (Pack_Place(rim.X, rim.Y) << 2) ^ static_cast<std::uint64_t>(side);
		if (!seen.insert(key).second) return;
		int const run = Measure_Straight_Run(land, rim, side, lc->Height, drop);
		hits.push_back(EdgeHit{rim, side, lc->Height, drop, dist, run});
	};

	for (int side = 0; side < 4; ++side) {
		// Distance 0: clicked right on rim or right on low cell beside rim.
		consider(at, side, 0);
		consider(Place{at.X - SIDE_DX[side], at.Y - SIDE_DY[side]}, side, 0);
		// Distance 1: clicked 1 cell behind rim or 1 cell in front of foot.
		consider(Place{at.X + SIDE_DX[side], at.Y + SIDE_DY[side]}, side, 1);
		consider(Place{at.X - 2 * SIDE_DX[side], at.Y - 2 * SIDE_DY[side]}, side, 1);
	}

	std::sort(hits.begin(), hits.end(), [](EdgeHit const & a, EdgeHit const & b) {
		if (a.Dist != b.Dist) return a.Dist < b.Dist;
		if (a.Drop != b.Drop) return a.Drop < b.Drop;
		if (a.Run != b.Run) return a.Run > b.Run;
		return a.Side < b.Side;
	});
	return hits;
}

HalfCliff::SlopeKind Detect_Flank_Slope_Kind(Land const & land, Book const & book, Place left_rim, Place right_rim)
{
	CliffTileInfo const a = Identify_Cliff_Tile(book, Read_Cell(land, book, left_rim.X, left_rim.Y).Tile);
	if (a.SlopeKind != HalfCliff::SlopeKind::NONE) return a.SlopeKind;
	CliffTileInfo const b = Identify_Cliff_Tile(book, Read_Cell(land, book, right_rim.X, right_rim.Y).Tile);
	return b.SlopeKind;
}

std::int32_t Choose_Flank_Tile(Book const & book, std::int32_t plain_tile, int twin_piece, bool is_full, HalfCliff::SlopeKind slope_kind)
{
	if (slope_kind == HalfCliff::SlopeKind::NONE || twin_piece < 0 || twin_piece >= 4) {
		return plain_tile;
	}
	int const flank_idx = HalfCliff::Flank_For_Twin(slope_kind, is_full, twin_piece);
	if (flank_idx < 0) return plain_tile;
	int const flank_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SLOPE_FLANKS].FirstTile;
	std::int32_t const cand = flank_first + flank_idx;
	return book.Shape(cand).Exists() ? cand : plain_tile;
}

// ---------------------------------------------------------------------------
// 1. Full cliff ramp (SlopeSetPieces, drop = 4)
// ---------------------------------------------------------------------------

Plan Plan_Cliff_Ramp(Land const & land, Book const & book, StandingIndex const & standing, Place at, int variant)
{
	TileSet const * const slope_set = book.Set("SlopeSetPieces");
	TileSet const * const ramp_set = book.Set("RampBase");
	if (slope_set == nullptr || slope_set->Count < 10 || ramp_set == nullptr || ramp_set->Count < 4) {
		Plan fail;
		fail.Shown.push_back(at);
		fail.Why = "This theatre does not have cliff ramps.";
		return fail;
	}

	std::vector<EdgeHit> const edges = Find_Edges(land, at, 4);
	if (edges.empty()) {
		Plan fail;
		fail.Shown.push_back(at);
		fail.Why = "Click a cliff edge.";
		return fail;
	}

	std::vector<Plan> valid_plans;
	std::string best_why;
	std::vector<Place> best_shown;

	// Preferred widths: 3 lanes (default), 2 lanes (narrow), 4 lanes, 5 lanes.
	constexpr int MID_OPTIONS[] = {1, 0, 2, 3};
	constexpr int SHIFTS[] = {0, -1, 1};

	for (EdgeHit const & edge : edges) {
		for (int const mid_lanes : MID_OPTIONS) {
			int const total_along = 6 + mid_lanes;
			bool found_width = false;

			for (int const shift : SHIFTS) {
				std::vector<Patch> patches;
				std::vector<Place> low_entries;
				std::vector<Place> high_exits;

				int const ss = slope_set->First;
				int const rb = ramp_set->First;
				int const low = edge.Low;
				int const ramp_tile = rb + RAMP_FOR_SIDE[edge.Side] - 1;

				if (edge.Side == SOUTH) {
					int const oy = edge.Rim.Y - 1;
					int const ox = edge.Rim.X - total_along / 2 + shift;
					auto const sk = Detect_Flank_Slope_Kind(land, book, {ox - 1, edge.Rim.Y}, {ox + total_along, edge.Rim.Y});
					std::int32_t const t0 = Choose_Flank_Tile(book, ss + 0, 0, true, sk);
					std::int32_t const t1 = Choose_Flank_Tile(book, ss + 1, 1, true, sk);
					Append_Tile_Patches(book, t0, ox, oy, low, patches);
					for (int m = 0; m < mid_lanes; ++m) {
						for (int r = 0; r < 4; ++r) {
							patches.push_back(Patch{{ox + 3 + m, oy + r}, ramp_tile, 0, low + (3 - r), true});
						}
					}
					Append_Tile_Patches(book, t1, ox + 3 + mid_lanes, oy, low, patches);
					for (int x = ox + 2; x <= ox + 3 + mid_lanes; ++x) {
						high_exits.push_back(Place{x, oy - 1});
						low_entries.push_back(Place{x, oy + 4});
					}
				} else if (edge.Side == EAST) {
					int const ox = edge.Rim.X - 1;
					int const oy = edge.Rim.Y - total_along / 2 + shift;
					auto const sk = Detect_Flank_Slope_Kind(land, book, {edge.Rim.X, oy - 1}, {edge.Rim.X, oy + total_along});
					std::int32_t const t3 = Choose_Flank_Tile(book, ss + 3, 3, true, sk);
					std::int32_t const t2 = Choose_Flank_Tile(book, ss + 2, 2, true, sk);
					Append_Tile_Patches(book, t3, ox, oy, low, patches);
					for (int m = 0; m < mid_lanes; ++m) {
						for (int c = 0; c < 4; ++c) {
							patches.push_back(Patch{{ox + c, oy + 3 + m}, ramp_tile, 0, low + (3 - c), true});
						}
					}
					Append_Tile_Patches(book, t2, ox, oy + 3 + mid_lanes, low, patches);
					for (int y = oy + 2; y <= oy + 3 + mid_lanes; ++y) {
						high_exits.push_back(Place{ox - 1, y});
						low_entries.push_back(Place{ox + 4, y});
					}
				} else if (edge.Side == NORTH) {
					int const oy = edge.Rim.Y - 2;
					int const ox = edge.Rim.X - total_along / 2 + shift;
					Append_Tile_Patches(book, ss + 4, ox, oy, low, patches);
					for (int m = 0; m < mid_lanes; ++m) {
						for (int r = 0; r < 4; ++r) {
							patches.push_back(Patch{{ox + 3 + m, oy + r}, ramp_tile, 0, low + r, true});
						}
					}
					Append_Tile_Patches(book, ss + 5, ox + 3 + mid_lanes, oy, low, patches, ramp_tile, 5);
					Append_Tile_Patches(book, ss + 6, ox + 3 + mid_lanes + 1, oy + 2, low, patches);
					for (int x = ox + 2; x <= ox + 3 + mid_lanes; ++x) {
						low_entries.push_back(Place{x, oy - 1});
						high_exits.push_back(Place{x, oy + 4});
					}
				} else {
					int const ox = edge.Rim.X - 2;
					int const oy = edge.Rim.Y - total_along / 2 + shift;
					Append_Tile_Patches(book, ss + 7, ox, oy, low, patches);
					for (int m = 0; m < mid_lanes; ++m) {
						for (int c = 0; c < 4; ++c) {
							patches.push_back(Patch{{ox + c, oy + 3 + m}, ramp_tile, 0, low + c, true});
						}
					}
					Append_Tile_Patches(book, ss + 8, ox, oy + 3 + mid_lanes, low, patches, ramp_tile, 8);
					Append_Tile_Patches(book, ss + 9, ox + 2, oy + 3 + mid_lanes + 1, low, patches);
					for (int y = oy + 2; y <= oy + 3 + mid_lanes; ++y) {
						low_entries.push_back(Place{ox - 1, y});
						high_exits.push_back(Place{ox + 4, y});
					}
				}

				Mend_Clipped_Cliffs(land, book, edge.Side, low, 4, patches);

				std::string why;
				if (Validate_Candidate(land, book, standing, patches, low_entries, high_exits, low, low + 4, true, true, why)) {
					valid_plans.push_back(Build_Plan(land, patches));
					found_width = true;
					break;
				}
				if (best_why.empty() || (Is_Standing_Reason(why) && !Is_Standing_Reason(best_why))) {
					best_why = why;
					best_shown.clear();
					for (Patch const & p : patches) {
						if (land.In_Bounds(p.At.X, p.At.Y)) best_shown.push_back(p.At);
					}
				}
			}
			(void)found_width;
		}
		if (!valid_plans.empty()) break;
	}

	if (!valid_plans.empty()) {
		return valid_plans[static_cast<std::size_t>(Wrap_Variant(variant, static_cast<int>(valid_plans.size())))];
	}

	Plan fail;
	fail.Shown = best_shown.empty() ? std::vector<Place>{at} : std::move(best_shown);
	fail.Why = best_why.empty() ? "A cliff ramp does not fit here." : best_why;
	return fail;
}

// ---------------------------------------------------------------------------
// 2. Half-cliff ramp (HalfCliffRamps, drop = 2)
// ---------------------------------------------------------------------------

Plan Plan_Half_Ramp(Land const & land, Book const & book, StandingIndex const & standing, Place at, int variant)
{
	TileSet const * const hr_set = book.Set("HalfCliffRamps") ? book.Set("HalfCliffRamps") : book.Set(HalfCliff::RAMP_SET);
	TileSet const * const ramp_set = book.Set("RampBase");
	if (hr_set == nullptr || hr_set->Count < 8 || ramp_set == nullptr || ramp_set->Count < 4) {
		Plan fail;
		fail.Shown.push_back(at);
		fail.Why = "This theatre does not have half-cliff ramps.";
		return fail;
	}

	std::vector<EdgeHit> const edges = Find_Edges(land, at, HalfCliff::LEVELS);
	if (edges.empty()) {
		Plan fail;
		fail.Shown.push_back(at);
		fail.Why = "Click a half-cliff edge.";
		return fail;
	}

	std::vector<Plan> valid_plans;
	std::string best_why;
	std::vector<Place> best_shown;

	constexpr int MID_OPTIONS[] = {1, 0, 2, 3};
	constexpr int SHIFTS[] = {0, -1, 1};

	for (EdgeHit const & edge : edges) {
		for (int const mid_lanes : MID_OPTIONS) {
			int const total_along = 4 + mid_lanes;
			for (int const shift : SHIFTS) {
				std::vector<Patch> patches;
				std::vector<Place> low_entries;
				std::vector<Place> high_exits;

				int const hr = hr_set->First;
				int const rb = ramp_set->First;
				int const low = edge.Low;
				int const ramp_tile = rb + RAMP_FOR_SIDE[edge.Side] - 1;

				if (edge.Side == SOUTH) {
					int const oy = edge.Rim.Y;
					int const ox = edge.Rim.X - total_along / 2 + shift;
					auto const sk = Detect_Flank_Slope_Kind(land, book, {ox - 1, oy}, {ox + total_along, oy});
					std::int32_t const t2 = Choose_Flank_Tile(book, hr + 2, 2, false, sk);
					std::int32_t const t3 = Choose_Flank_Tile(book, hr + 3, 3, false, sk);
					Append_Tile_Patches(book, t2, ox, oy, low, patches);
					for (int m = 0; m < mid_lanes; ++m) {
						patches.push_back(Patch{{ox + 2 + m, oy + 0}, ramp_tile, 0, low + 1, true});
						patches.push_back(Patch{{ox + 2 + m, oy + 1}, ramp_tile, 0, low + 0, true});
					}
					Append_Tile_Patches(book, t3, ox + 2 + mid_lanes, oy, low, patches);
					for (int x = ox + 1; x <= ox + 2 + mid_lanes; ++x) {
						high_exits.push_back(Place{x, oy - 1});
						low_entries.push_back(Place{x, oy + 2});
					}
				} else if (edge.Side == EAST) {
					int const ox = edge.Rim.X;
					int const oy = edge.Rim.Y - total_along / 2 + shift;
					auto const sk = Detect_Flank_Slope_Kind(land, book, {ox, oy - 1}, {ox, oy + total_along});
					std::int32_t const t0 = Choose_Flank_Tile(book, hr + 0, 0, false, sk);
					std::int32_t const t1 = Choose_Flank_Tile(book, hr + 1, 1, false, sk);
					Append_Tile_Patches(book, t0, ox, oy, low, patches);
					for (int m = 0; m < mid_lanes; ++m) {
						patches.push_back(Patch{{ox + 0, oy + 2 + m}, ramp_tile, 0, low + 1, true});
						patches.push_back(Patch{{ox + 1, oy + 2 + m}, ramp_tile, 0, low + 0, true});
					}
					Append_Tile_Patches(book, t1, ox, oy + 2 + mid_lanes, low, patches);
					for (int y = oy + 1; y <= oy + 2 + mid_lanes; ++y) {
						high_exits.push_back(Place{ox - 1, y});
						low_entries.push_back(Place{ox + 2, y});
					}
				} else if (edge.Side == WEST) {
					int const ox = edge.Rim.X - 1;
					int const oy = edge.Rim.Y - total_along / 2 + shift;
					Append_Tile_Patches(book, hr + 4, ox, oy, low, patches);
					for (int m = 0; m < mid_lanes; ++m) {
						patches.push_back(Patch{{ox + 0, oy + 2 + m}, ramp_tile, 0, low + 0, true});
						patches.push_back(Patch{{ox + 1, oy + 2 + m}, ramp_tile, 0, low + 1, true});
					}
					Append_Tile_Patches(book, hr + 5, ox, oy + 2 + mid_lanes, low, patches);
					for (int y = oy + 1; y <= oy + 2 + mid_lanes; ++y) {
						low_entries.push_back(Place{ox - 1, y});
						high_exits.push_back(Place{ox + 2, y});
					}
				} else {
					int const oy = edge.Rim.Y - 1;
					int const ox = edge.Rim.X - total_along / 2 + shift;
					Append_Tile_Patches(book, hr + 6, ox, oy, low, patches);
					for (int m = 0; m < mid_lanes; ++m) {
						patches.push_back(Patch{{ox + 2 + m, oy + 0}, ramp_tile, 0, low + 0, true});
						patches.push_back(Patch{{ox + 2 + m, oy + 1}, ramp_tile, 0, low + 1, true});
					}
					Append_Tile_Patches(book, hr + 7, ox + 2 + mid_lanes, oy, low, patches);
					for (int x = ox + 1; x <= ox + 2 + mid_lanes; ++x) {
						low_entries.push_back(Place{x, oy - 1});
						high_exits.push_back(Place{x, oy + 2});
					}
				}

				Mend_Clipped_Cliffs(land, book, edge.Side, low, HalfCliff::LEVELS, patches);

				std::string why;
				if (Validate_Candidate(land, book, standing, patches, low_entries, high_exits, low, low + HalfCliff::LEVELS, true, true, why)) {
					valid_plans.push_back(Build_Plan(land, patches));
					break;
				}
				if (best_why.empty() || (Is_Standing_Reason(why) && !Is_Standing_Reason(best_why))) {
					best_why = why;
					best_shown.clear();
					for (Patch const & p : patches) {
						if (land.In_Bounds(p.At.X, p.At.Y)) best_shown.push_back(p.At);
					}
				}
			}
		}
		if (!valid_plans.empty()) break;
	}

	if (!valid_plans.empty()) {
		return valid_plans[static_cast<std::size_t>(Wrap_Variant(variant, static_cast<int>(valid_plans.size())))];
	}

	Plan fail;
	fail.Shown = best_shown.empty() ? std::vector<Place>{at} : std::move(best_shown);
	fail.Why = best_why.empty() ? "A half-cliff ramp does not fit here." : best_why;
	return fail;
}

// ---------------------------------------------------------------------------
// 3. Curved ramps (set 128, drop = 4 or 2, earth or road)
// ---------------------------------------------------------------------------

Plan Plan_Curved_Ramp(Land const & land, Book const & book, StandingIndex const & standing, Place at, int variant, bool road_only)
{
	TileSet const * const curved = book.Set(RMGRamps::SET_NUMBER);
	bool const available = curved != nullptr && (road_only
		? RMGRamps::Are_Road_Pieces_Populated(curved->Count)
		: RMGRamps::Are_Earth_Pieces_Populated(curved->Count));
	if (!available) {
		Plan fail;
		fail.Shown.push_back(at);
		fail.Why = "This theatre does not have curved ramps.";
		return fail;
	}

	std::vector<EdgeHit> edges = Find_Edges(land, at, 4);
	std::vector<EdgeHit> const half_edges = Find_Edges(land, at, HalfCliff::LEVELS);
	edges.insert(edges.end(), half_edges.begin(), half_edges.end());
	std::sort(edges.begin(), edges.end(), [](EdgeHit const & a, EdgeHit const & b) {
		if (a.Dist != b.Dist) return a.Dist < b.Dist;
		if (a.Run != b.Run) return a.Run > b.Run;
		return a.Drop > b.Drop;
	});

	if (edges.empty()) {
		Plan fail;
		fail.Shown.push_back(at);
		fail.Why = "Click a cliff or half-cliff edge.";
		return fail;
	}

	std::vector<Plan> valid_plans;
	std::string best_why;
	std::vector<Place> best_shown;

	for (EdgeHit const & edge : edges) {
		std::vector<int> shapes;
		if (road_only) {
			if (edge.Drop == 4) shapes = {RMGRamps::SHAPE_ROAD_SWEEP, RMGRamps::SHAPE_ROAD_S_BEND};
			else shapes = {RMGRamps::SHAPE_LOW_ROAD_SWEEP, RMGRamps::SHAPE_LOW_ROAD_S_BEND};
		} else {
			if (edge.Drop == 4) shapes = {RMGRamps::SHAPE_SWEEP, RMGRamps::SHAPE_S_BEND, RMGRamps::SHAPE_WIDE_SWEEP, RMGRamps::SHAPE_CLIMB};
			else shapes = {RMGRamps::SHAPE_LOW_SWEEP, RMGRamps::SHAPE_LOW_S_BEND};
		}

		int const rmg_side = RMG_RAMP_SIDE[edge.Side];
		int const anchor_line = (edge.Side == SOUTH || edge.Side == EAST)
			? ((edge.Side == SOUTH ? edge.Rim.Y : edge.Rim.X) + 1)
			: (edge.Side == NORTH ? edge.Rim.Y : edge.Rim.X);
		int const mid_along = (edge.Side == SOUTH || edge.Side == NORTH) ? edge.Rim.X : edge.Rim.Y;

		for (int const shape : shapes) {
			for (int mirrored = 0; mirrored <= 1; ++mirrored) {
				int const piece = RMGRamps::Piece_Index(shape, rmg_side, mirrored);
				if (!RMGRamps::Is_Piece_Populated(piece, curved->Count)) continue;
				std::int32_t const tile = curved->First + piece;
				if (!book.Shape(tile).Exists()) continue;

				RMGRamps::PieceInfo const & info = RMGRamps::PIECES[piece];
				int ox = 0;
				int oy = 0;
				RMGRamps::Compute_Origin(info, anchor_line, mid_along, ox, oy);

				std::vector<Patch> patches;
				Append_Tile_Patches(book, tile, ox, oy, edge.Low, patches);
				Mend_Clipped_Cliffs(land, book, edge.Side, edge.Low, edge.Drop, patches);

				std::vector<Place> low_entries;
				std::vector<Place> high_exits;
				for (int i = 0; i < info.FootCount; ++i) {
					low_entries.push_back(Place{ox + info.Foot[i].X, oy + info.Foot[i].Y});
				}
				for (int i = 0; i < info.TopCount; ++i) {
					high_exits.push_back(Place{ox + info.Top[i].X, oy + info.Top[i].Y});
				}

				std::string why;
				if (Validate_Candidate(land, book, standing, patches, low_entries, high_exits, edge.Low, edge.Low + edge.Drop, true, true, why)) {
					valid_plans.push_back(Build_Plan(land, patches));
				} else if (best_why.empty() || (Is_Standing_Reason(why) && !Is_Standing_Reason(best_why))) {
					best_why = why;
					best_shown.clear();
					for (Patch const & p : patches) {
						if (land.In_Bounds(p.At.X, p.At.Y)) best_shown.push_back(p.At);
					}
				}
			}
		}
		if (!valid_plans.empty()) break;
	}

	if (!valid_plans.empty()) {
		return valid_plans[static_cast<std::size_t>(Wrap_Variant(variant, static_cast<int>(valid_plans.size())))];
	}

	Plan fail;
	fail.Shown = best_shown.empty() ? std::vector<Place>{at} : std::move(best_shown);
	fail.Why = best_why.empty() ? "A curved ramp does not fit here." : best_why;
	return fail;
}

// ---------------------------------------------------------------------------
// 4. Single-cell slopes between two levels (RampBase)
// ---------------------------------------------------------------------------

// Solves the 1-level rim along a straight run [a0..a1] (either outward on low side or inward on high side).
bool Build_Straight_One_Level_Slope(
	Land const & land,
	Book const & book,
	EdgeHit const & edge,
	bool inward,
	int ramp_first,
	std::vector<Patch> & patches,
	std::vector<Place> & low_entries,
	std::vector<Place> & high_exits)
{
	int const side = edge.Side;
	int const adx = (side == NORTH || side == SOUTH) ? 1 : 0;
	int const ady = (side == NORTH || side == SOUTH) ? 0 : 1;
	int const hi = edge.Low + 1;
	int const low = edge.Low;

	auto is_step_at = [&](int delta) -> bool {
		int const rx = edge.Rim.X + adx * delta;
		int const ry = edge.Rim.Y + ady * delta;
		int const lx = rx + SIDE_DX[side];
		int const ly = ry + SIDE_DY[side];
		if (!land.In_Bounds(rx, ry) || !land.In_Bounds(lx, ly)) return false;
		CellState const hs = Read_Cell(land, book, rx, ry);
		CellState const ls = Read_Cell(land, book, lx, ly);
		if (hs.Height != hi || ls.Height != low || hs.Ramp != 0 || ls.Ramp != 0) return false;
		if (hs.Kind == Ground::ROCK || ls.Kind == Ground::ROCK || hs.Kind == Ground::WATER || ls.Kind == Ground::WATER) return false;
		return true;
	};

	if (!is_step_at(0)) return false;
	int d0 = 0;
	while (d0 > -MAX_SLOPE_TRACE && is_step_at(d0 - 1)) --d0;
	int d1 = 0;
	while (d1 < MAX_SLOPE_TRACE && is_step_at(d1 + 1)) ++d1;

	// Build O(1) vertex height query around the straight strip so corner pieces at both ends are exact.
	int const sdx = SIDE_DX[side];
	int const sdy = SIDE_DY[side];
	bool const horiz = (side == NORTH || side == SOUTH);
	int const a0 = (horiz ? edge.Rim.X : edge.Rim.Y) + d0;
	int const a1 = (horiz ? edge.Rim.X : edge.Rim.Y) + d1;
	int const strip_c = (horiz ? edge.Rim.Y : edge.Rim.X) + (inward ? 0 : (horiz ? sdy : sdx));
	int const high_c = (horiz ? edge.Rim.Y : edge.Rim.X) - (inward ? (horiz ? sdy : sdx) : 0);

	std::vector<Place> strip;
	strip.reserve(static_cast<std::size_t>(d1 - d0 + 1));
	for (int d = d0; d <= d1; ++d) {
		int const x = edge.Rim.X + adx * d + (inward ? 0 : sdx);
		int const y = edge.Rim.Y + ady * d + (inward ? 0 : sdy);
		strip.push_back(Place{x, y});
	}

	auto cell_corners = [&](int x, int y, int out_c[4]) {
		CellState const s = Read_Cell(land, book, x, y);
		int const r = (s.Ramp >= 0 && s.Ramp < RampCorners::COUNT) ? s.Ramp : 0;
		for (int i = 0; i < 4; ++i) out_c[i] = s.Height + RampCorners::Levels[r][i];
	};

	auto vertex_level = [&](int vx, int vy) -> int {
		int const va = horiz ? vx : vy;
		int const vc = horiz ? vy : vx;
		if (va >= a0 && va <= a1 + 1 && (vc == high_c || vc == high_c + 1)) {
			return hi;
		}
		constexpr int OFF[4][2] = {{0, 0}, {-1, 0}, {-1, -1}, {0, -1}};
		constexpr int COR[4] = {0, 1, 2, 3};
		for (int k = 0; k < 4; ++k) {
			int const cx = vx + OFF[k][0];
			int const cy = vy + OFF[k][1];
			if (!land.In_Bounds(cx, cy)) continue;
			int const ca = horiz ? cx : cy;
			int const cc_ax = horiz ? cy : cx;
			if (cc_ax == strip_c && ca >= a0 - 1 && ca <= a1 + 1) continue;
			int cc[4];
			cell_corners(cx, cy, cc);
			if (cc[COR[k]] == hi) return hi;
		}
		return low;
	};

	auto emit_cell = [&](int cx, int cy, bool must_be_slope) -> bool {
		if (!land.In_Bounds(cx, cy)) return false;
		int const c[4] = {
			vertex_level(cx, cy),
			vertex_level(cx + 1, cy),
			vertex_level(cx + 1, cy + 1),
			vertex_level(cx, cy + 1),
		};
		int h = 0;
		int const ramp = Ramp_From_Corners(c, h);
		if (ramp < 0) return false;
		if (must_be_slope && ramp == 0) return false;
		if (ramp == 0) return true;
		patches.push_back(Patch{{cx, cy}, ramp_first + ramp - 1, 0, h, true});
		return true;
	};

	for (Place const & p : strip) {
		if (!emit_cell(p.X, p.Y, true)) return false;
		if (land.In_Bounds(p.X + sdx, p.Y + sdy)) low_entries.push_back(Place{p.X + sdx, p.Y + sdy});
		if (land.In_Bounds(p.X - sdx, p.Y - sdy)) high_exits.push_back(Place{p.X - sdx, p.Y - sdy});
	}

	// Optional end-cap corner pieces beside the strip if they are passable flat low cells.
	for (Place const & cap : {
		Place{strip.front().X - adx, strip.front().Y - ady},
		Place{strip.back().X + adx, strip.back().Y + ady}
	}) {
		if (!land.In_Bounds(cap.X, cap.Y)) continue;
		CellState const cs = Read_Cell(land, book, cap.X, cap.Y);
		if (cs.Kind == Ground::ROCK || cs.Kind == Ground::WATER || cs.Ramp != 0) continue;
		if (cs.Height != low && !(inward && cs.Height == hi)) continue;
		emit_cell(cap.X, cap.Y, false);
	}
	return !patches.empty();
}

// Solves the connected 1-level boundary around a bounded raised terrace (outward or inward).
bool Build_Contour_One_Level_Slope(
	Land const & land,
	Book const & book,
	EdgeHit const & edge,
	bool inward,
	int ramp_first,
	std::vector<Patch> & patches,
	std::vector<Place> & low_entries,
	std::vector<Place> & high_exits)
{
	int const hi = edge.Low + 1;
	int const low = edge.Low;

	auto is_hi = [&](int x, int y) -> bool {
		if (!land.In_Bounds(x, y)) return false;
		CellState const s = Read_Cell(land, book, x, y);
		return s.Height == hi && s.Ramp == 0 && s.Kind != Ground::ROCK && s.Kind != Ground::WATER;
	};
	auto is_low = [&](int x, int y) -> bool {
		if (!land.In_Bounds(x, y)) return false;
		CellState const s = Read_Cell(land, book, x, y);
		return s.Height == low && s.Ramp == 0 && s.Kind != Ground::ROCK && s.Kind != Ground::WATER;
	};

	// BFS along contiguous 1-level boundary cells (8-connected high cells that touch a low cell).
	std::set<std::uint64_t> high_rim;
	std::queue<Place> q;
	if (!is_hi(edge.Rim.X, edge.Rim.Y)) return false;
	high_rim.insert(Pack_Place(edge.Rim.X, edge.Rim.Y));
	q.push(edge.Rim);

	auto touches_low = [&](int x, int y) -> bool {
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				if ((dx != 0 || dy != 0) && is_low(x + dx, y + dy)) return true;
			}
		}
		return false;
	};

	while (!q.empty()) {
		Place const cur = q.front();
		q.pop();
		if (static_cast<int>(high_rim.size()) > MAX_SLOPE_TRACE) return false;
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				if (dx == 0 && dy == 0) continue;
				int const nx = cur.X + dx;
				int const ny = cur.Y + dy;
				if (!is_hi(nx, ny) || !touches_low(nx, ny)) continue;
				if (high_rim.insert(Pack_Place(nx, ny)).second) {
					q.push(Place{nx, ny});
				}
			}
		}
	}

	// Candidate cells to slope:
	// Outward: every low cell 8-adjacent to high_rim.
	// Inward: every cell in high_rim itself.
	std::set<std::uint64_t> targets;
	if (inward) {
		targets = high_rim;
	} else {
		for (std::uint64_t const key : high_rim) {
			int const hx = static_cast<int>(static_cast<std::uint32_t>(key >> 32));
			int const hy = static_cast<int>(static_cast<std::uint32_t>(key & 0xFFFFFFFFu));
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					if (is_low(hx + dx, hy + dy)) {
						targets.insert(Pack_Place(hx + dx, hy + dy));
					}
				}
			}
		}
	}
	if (targets.empty()) return false;

	// Vertex height is 'hi' iff any untouched high cell shares the vertex.
	auto vertex_is_hi = [&](int vx, int vy) -> bool {
		constexpr int OFF[4][2] = {{0, 0}, {-1, 0}, {-1, -1}, {0, -1}};
		for (int k = 0; k < 4; ++k) {
			int const cx = vx + OFF[k][0];
			int const cy = vy + OFF[k][1];
			if (targets.count(Pack_Place(cx, cy))) continue;
			if (is_hi(cx, cy)) return true;
		}
		return false;
	};

	for (std::uint64_t const key : targets) {
		int const cx = static_cast<int>(static_cast<std::uint32_t>(key >> 32));
		int const cy = static_cast<int>(static_cast<std::uint32_t>(key & 0xFFFFFFFFu));
		int const c[4] = {
			vertex_is_hi(cx, cy) ? hi : low,
			vertex_is_hi(cx + 1, cy) ? hi : low,
			vertex_is_hi(cx + 1, cy + 1) ? hi : low,
			vertex_is_hi(cx, cy + 1) ? hi : low,
		};
		int h = 0;
		int const ramp = Ramp_From_Corners(c, h);
		if (ramp < 0) return false;
		if (ramp == 0) {
			if (h != Read_Cell(land, book, cx, cy).Height) {
				TileSet const * const clear_set = book.Set("ClearTile");
				std::int32_t const clear_tile = (clear_set != nullptr && clear_set->Count > 0) ? clear_set->First : 0;
				patches.push_back(Patch{{cx, cy}, clear_tile, 0, h, true});
			}
		} else {
			patches.push_back(Patch{{cx, cy}, ramp_first + ramp - 1, 0, h, true});
		}
	}

	int const sdx = SIDE_DX[edge.Side];
	int const sdy = SIDE_DY[edge.Side];
	int const sx = edge.Rim.X + (inward ? 0 : sdx);
	int const sy = edge.Rim.Y + (inward ? 0 : sdy);
	low_entries.push_back(Place{sx + sdx, sy + sdy});
	high_exits.push_back(Place{sx - sdx, sy - sdy});
	return !patches.empty();
}

// Multi-level smooth single-cell ramp for raw uncliffed steps (drop = 2..4).
bool Build_Multi_Level_Slope(
	Land const & land,
	Book const & book,
	EdgeHit const & edge,
	int into_high,
	int ramp_first,
	std::vector<Patch> & patches,
	std::vector<Place> & low_entries,
	std::vector<Place> & high_exits)
{
	int const side = edge.Side;
	int const adx = (side == NORTH || side == SOUTH) ? 1 : 0;
	int const ady = (side == NORTH || side == SOUTH) ? 0 : 1;
	int const sdx = SIDE_DX[side];
	int const sdy = SIDE_DY[side];
	int const drop = edge.Drop;
	int const hi = edge.Low + drop;
	int const low = edge.Low;

	auto is_raw_step = [&](int delta) -> bool {
		int const rx = edge.Rim.X + adx * delta;
		int const ry = edge.Rim.Y + ady * delta;
		int const lx = rx + sdx;
		int const ly = ry + sdy;
		if (!land.In_Bounds(rx, ry) || !land.In_Bounds(lx, ly)) return false;
		CellState const hs = Read_Cell(land, book, rx, ry);
		CellState const ls = Read_Cell(land, book, lx, ly);
		if (hs.Height != hi || ls.Height != low || hs.Ramp != 0 || ls.Ramp != 0) return false;
		if (hs.Kind == Ground::ROCK || ls.Kind == Ground::ROCK || hs.Kind == Ground::WATER || ls.Kind == Ground::WATER) return false;
		return true;
	};

	if (!is_raw_step(0)) return false;
	int d0 = 0;
	while (d0 > -MAX_SLOPE_TRACE && is_raw_step(d0 - 1)) --d0;
	int d1 = 0;
	while (d1 < MAX_SLOPE_TRACE && is_raw_step(d1 + 1)) ++d1;

	int const ramp_tile = ramp_first + RAMP_FOR_SIDE[side] - 1;
	for (int d = d0; d <= d1; ++d) {
		int const start_x = edge.Rim.X + adx * d + sdx * (1 - into_high);
		int const start_y = edge.Rim.Y + ady * d + sdy * (1 - into_high);
		for (int step = 0; step < drop; ++step) {
			int const px = start_x + sdx * step;
			int const py = start_y + sdy * step;
			if (!land.In_Bounds(px, py)) continue;
			patches.push_back(Patch{{px, py}, ramp_tile, 0, hi - 1 - step, true});
		}
		if (land.In_Bounds(start_x - sdx, start_y - sdy)) high_exits.push_back(Place{start_x - sdx, start_y - sdy});
		if (land.In_Bounds(start_x + sdx * drop, start_y + sdy * drop)) low_entries.push_back(Place{start_x + sdx * drop, start_y + sdy * drop});
	}
	return !patches.empty() && !low_entries.empty() && !high_exits.empty();
}

Plan Plan_Single_Slope(Land const & land, Book const & book, StandingIndex const & standing, Place at, int variant)
{
	TileSet const * const ramp_set = book.Set("RampBase");
	if (ramp_set == nullptr || ramp_set->Count < 16) {
		Plan fail;
		fail.Shown.push_back(at);
		fail.Why = "This theatre does not have ground slopes.";
		return fail;
	}

	std::vector<EdgeHit> const edges = Find_Edges(land, at, 1, true);
	if (edges.empty()) {
		Plan fail;
		fail.Shown.push_back(at);
		fail.Why = "Click an edge between two levels.";
		return fail;
	}

	std::vector<Plan> valid_plans;
	std::string best_why;
	std::vector<Place> best_shown;

	auto try_add = [&](EdgeHit const & edge, std::vector<Patch> const & patches, std::vector<Place> const & lows, std::vector<Place> const & highs) {
		std::string why;
		if (Validate_Candidate(land, book, standing, patches, lows, highs, edge.Low, edge.Low + edge.Drop, false, true, why)) {
			Plan candidate = Build_Plan(land, patches);
			for (Plan const & existing : valid_plans) {
				if (existing.Cells == candidate.Cells) return;
			}
			valid_plans.push_back(std::move(candidate));
		} else if (best_why.empty() || (Is_Standing_Reason(why) && !Is_Standing_Reason(best_why))) {
			best_why = why;
			best_shown.clear();
			for (Patch const & p : patches) {
				if (land.In_Bounds(p.At.X, p.At.Y)) best_shown.push_back(p.At);
			}
		}
	};

	for (EdgeHit const & edge : edges) {
		CellState const hs = Read_Cell(land, book, edge.Rim.X, edge.Rim.Y);
		CellState const ls = Read_Cell(land, book, edge.Rim.X + SIDE_DX[edge.Side], edge.Rim.Y + SIDE_DY[edge.Side]);
		if (hs.Kind == Ground::ROCK || ls.Kind == Ground::ROCK) {
			if (best_why.empty()) best_why = "Use a cliff ramp on a cliff edge.";
			continue;
		}
		if (edge.Drop == 1) {
			for (bool const inward : {false, true}) {
				std::vector<Patch> patches;
				std::vector<Place> lows, highs;
				if (Build_Straight_One_Level_Slope(land, book, edge, inward, ramp_set->First, patches, lows, highs)) {
					try_add(edge, patches, lows, highs);
				}
			}
			if (valid_plans.empty()) {
				for (bool const inward : {false, true}) {
					std::vector<Patch> patches;
					std::vector<Place> lows, highs;
					if (Build_Contour_One_Level_Slope(land, book, edge, inward, ramp_set->First, patches, lows, highs)) {
						try_add(edge, patches, lows, highs);
					}
				}
			}
		} else {
			for (int into_high = 0; into_high <= edge.Drop; ++into_high) {
				std::vector<Patch> patches;
				std::vector<Place> lows, highs;
				if (Build_Multi_Level_Slope(land, book, edge, into_high, ramp_set->First, patches, lows, highs)) {
					try_add(edge, patches, lows, highs);
				}
			}
		}
		if (!valid_plans.empty()) break;
	}

	if (!valid_plans.empty()) {
		return valid_plans[static_cast<std::size_t>(Wrap_Variant(variant, static_cast<int>(valid_plans.size())))];
	}

	Plan fail;
	fail.Shown = best_shown.empty() ? std::vector<Place>{at} : std::move(best_shown);
	fail.Why = best_why.empty() ? "A slope does not fit here." : best_why;
	return fail;
}

} // namespace

std::vector<Choice> Ramp_Choices(Book const & book)
{
	std::vector<Choice> choices;
	TileSet const * const ramp_set = book.Set("RampBase");

	if (TileSet const * const slope_set = book.Set("SlopeSetPieces")) {
		if (slope_set->Count >= 10 && ramp_set != nullptr && ramp_set->Count >= 4) {
			choices.push_back(Choice{CHOICE_CLIFF, "Cliff ramp", slope_set->First, -1, true});
		}
	}
	TileSet const * const hr_set = book.Set("HalfCliffRamps") ? book.Set("HalfCliffRamps") : book.Set(HalfCliff::RAMP_SET);
	if (hr_set != nullptr && hr_set->Count >= 8 && ramp_set != nullptr && ramp_set->Count >= 4) {
		choices.push_back(Choice{CHOICE_HALF, "Half-cliff ramp", hr_set->First + 2, -1, true});
	}
	if (TileSet const * const curved = book.Set(RMGRamps::SET_NUMBER)) {
		if (RMGRamps::Are_Earth_Pieces_Populated(curved->Count)) {
			choices.push_back(Choice{CHOICE_CURVED, "Curved ramp", curved->First, -1, true});
		}
		if (RMGRamps::Are_Road_Pieces_Populated(curved->Count)) {
			choices.push_back(Choice{CHOICE_CURVED_ROAD, "Curved road ramp", curved->First + RMGRamps::EARTH_PIECE_COUNT, -1, true});
		}
	}
	if (ramp_set != nullptr && ramp_set->Count >= 16) {
		choices.push_back(Choice{CHOICE_SLOPE, "Ground slope", ramp_set->First + RAMP_SOUTH - 1, -1, true});
	}
	return choices;
}

Plan Ramp(Land const & land, Book const & book, int choice, Place at, int variant, std::vector<Standing> const & standing)
{
	if (!land.In_Bounds(at.X, at.Y)) {
		Plan fail;
		fail.Shown.push_back(at);
		fail.Why = "That spot is outside the map.";
		return fail;
	}
	StandingIndex const standing_idx(standing);
	switch (choice) {
	case CHOICE_CLIFF:       return Plan_Cliff_Ramp(land, book, standing_idx, at, variant);
	case CHOICE_HALF:        return Plan_Half_Ramp(land, book, standing_idx, at, variant);
	case CHOICE_CURVED:      return Plan_Curved_Ramp(land, book, standing_idx, at, variant, false);
	case CHOICE_CURVED_ROAD: return Plan_Curved_Ramp(land, book, standing_idx, at, variant, true);
	case CHOICE_SLOPE:       return Plan_Single_Slope(land, book, standing_idx, at, variant);
	default: {
		Plan fail;
		fail.Shown.push_back(at);
		fail.Why = "Choose a ramp first.";
		return fail;
	}
	}
}

}
