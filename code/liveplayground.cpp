// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "liveplayground.h"

#include "_convert.h"
#include "_keyboar.h"
#include "_map.h"
#include "_palette.h"
#include "_rect.h"
#include "_tactica.h"
#include "builtype.h"
#include "cell.h"
#include "classlist.h"
#include "dbgprint.h"
#include "draw.h"
#include "dsurface.h"
#include "elevrail.h"
#include "globals.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "isotype.h"
#include "landbook.h"
#include "landbrush.h"
#include "landplan.h"
#include "liveplay.h"
#include "mapland.h"
#include "maplive.h"
#include "mapobjects.h"
#include "mapsession.h"
#include "maptext.h"
#include "observerzoom.h"
#include "overlay.hh"
#include "overtype.h"
#include "palette.h"
#include "scenario.h"
#include "shapeset.h"
#include "shelldraw.h"
#include "shellmapsize.h"
#include "surface.h"
#include "tactical.h"
#include "tc32/tc_registry.hpp"
#include "tc_engine_glue.h"
#include "terrtype.h"
#include "unit.h"
#include "video.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace LivePlay {
namespace Ground {

namespace {

enum class ModeKind {
	NONE,
	TILE_GROUND,
	TILE_SET,
	HEIGHT,
	CLIFF,
	SHORE,
	ROAD,
	RAMP,
	BRIDGE,
	TUNNEL_MOUTH,
	TUNNEL_CONNECT,
	REMOVE,
	COPY_AREA,
	PASTE_AREA
};

struct CopiedObject {
	std::string Section;
	int DX = 0;
	int DY = 0;
	std::string Value;
};

struct AreaClipboard {
	MapLand::Region Region;
	std::vector<CopiedObject> Objects;
	int MinHeight = 0;
	int MaxHeight = 0;
	int Width = 0;
	int Height = 0;

	bool Empty() const { return Region.Empty(); }
};

struct GroundState {
	int Kind = int(GroundKind::TILES);
	int Page = 0;
	int Places = 27;

	ModeKind ActiveMode = ModeKind::NONE;
	int ChoiceId = -1;
	std::string ChoiceName;
	CardInfo ActiveCard;

	int BrushSizeIdx = 0;
	bool TileFill = false;
	int TileVariant = 0;
	int TilePieceCount = 1;
	LandBrush::CliffOptions CliffOpts;
	LandBrush::ShoreOptions ShoreOpts;

	int RampVariant = 0;
	bool BridgeHuts = true;
	bool TunnelOneWay = false;

	std::vector<MapLand::Place> Way;
	std::optional<MapLand::Place> Anchor;
	std::optional<MapLand::Place> CopyCornerA;

	AreaClipboard Clipboard;
	int PasteHeightOffset = 0;

	int PendingKey = 0;

	// Live drag stroke state for Tiles (GROUND brush) and Height.
	bool Dragging = false;
	ModeKind DragMode = ModeKind::NONE;
	int DragChoiceId = -1;
	std::string DragLabel;
	int DragBrushSize = 1;
	MapLand::Place DragStartCell{-1, -1};
	MapLand::Place DragLastCell{-1, -1};
	int StrokeTargetHeight = 0;
	std::string DragWarning;
	MapLand::Land StrokeStartLand;
	MapLand::Land StrokeWorkingLand;
	MapLand::Change StrokeChange;
	std::unordered_map<std::uint64_t, std::size_t> StrokeEditIndex;
	std::vector<MapLand::Place> StrokeCells;
	std::unordered_set<std::uint64_t> StrokeCellSet;

	// Cached theatre book & cards.
	TheaterType CardTheater = THEATER_NONE;
	int CardKindBuilt = -1;
	std::vector<CardInfo> Cards;
	TheaterType KindCacheTheater = THEATER_NONE;
	bool KindCached[int(GroundKind::COUNT)] = {};
	std::vector<CardInfo> KindCards[int(GroundKind::COUNT)];

	// Cached parsed Land & Standing objects, kept in sync with MapSession without per-move reparsing.
	int LandSerial = -1;
	std::uint64_t LandRevision = ~0ull;
	MapLand::Land Land;
	bool LandValid = false;
	std::vector<LandPlan::Standing> Standing;

	// Cached hover preview so mouse moves inside one cell cost zero planner calls.
	bool HoverOverField = false;
	bool HoverCanEdit = false;
	MapLand::Place HoverCell{-1, -1};
	std::uint64_t HoverStateHash = 0;
	bool HoverValid = false;
	LandPlan::Plan HoverPlan;
	std::vector<MapLand::Place> HoverCutCells;
	std::vector<MapLand::Place> HoverObjectCells;
	std::vector<MapLand::Place> HoverJoinCells;
	bool HoverClosedRing = false;
	std::vector<MapLand::Place> HoverRingWay;

	// Test-only pointer override for hidden runs where the OS cursor does not move.
	bool HasTestPointer = false;
	Point2D TestPointer;
};

GroundState G;

constexpr char const * KIND_LABELS[int(GroundKind::COUNT)] = {
	"TILES", "HEIGHT", "CLIFFS", "SHORES", "ROADS", "RAMPS", "BRIDGES", "TUNNELS", "AREA"
};

constexpr char const * KIND_TITLES[int(GroundKind::COUNT)] = {
	"Tiles", "Height", "Cliffs", "Shores", "Roads", "Ramps", "Bridges", "Tunnels", "Area"
};


std::uint64_t Pack_Place(int x, int y) noexcept
{
	return (std::uint64_t(std::uint32_t(y)) << 32) | std::uint32_t(x);
}


int Current_Brush_Size() noexcept
{
	return LandBrush::BRUSH_SIZES[std::clamp(G.BrushSizeIdx, 0, LandBrush::BRUSH_SIZE_COUNT - 1)];
}


LandBrush::HeightOp Height_Op_Of(int choice_id) noexcept
{
	if (choice_id == int(LandBrush::HeightOp::LOWER)) return LandBrush::HeightOp::LOWER;
	if (choice_id == int(LandBrush::HeightOp::FLATTEN)) return LandBrush::HeightOp::FLATTEN;
	return LandBrush::HeightOp::RAISE;
}


std::vector<MapLand::Place> Line_Cells(MapLand::Place a, MapLand::Place b, int max_steps = 24)
{
	std::vector<MapLand::Place> out;
	if (a.X < 0 || a.Y < 0 || a == b) {
		out.push_back(b);
		return out;
	}
	int const dx = std::abs(b.X - a.X);
	int const dy = std::abs(b.Y - a.Y);
	if (std::max(dx, dy) > max_steps) {
		out.push_back(b);
		return out;
	}
	int const sx = (a.X < b.X) ? 1 : -1;
	int const sy = (a.Y < b.Y) ? 1 : -1;
	int err = dx - dy;
	int x = a.X;
	int y = a.Y;
	out.reserve(size_t(std::max(dx, dy)));
	while (x != b.X || y != b.Y) {
		int const e2 = err * 2;
		if (e2 > -dy) { err -= dy; x += sx; }
		if (e2 < dx) { err += dx; y += sy; }
		out.push_back({x, y});
	}
	return out;
}


void Clear_Drag_State()
{
	G.Dragging = false;
	G.DragMode = ModeKind::NONE;
	G.DragChoiceId = -1;
	G.DragLabel.clear();
	G.DragBrushSize = 1;
	G.DragStartCell = {-1, -1};
	G.DragLastCell = {-1, -1};
	G.StrokeTargetHeight = 0;
	G.DragWarning.clear();
	G.StrokeChange = {};
	G.StrokeEditIndex.clear();
	G.StrokeCells.clear();
	G.StrokeCellSet.clear();
}


void Accumulate_Stroke_Delta(MapLand::Change const & delta)
{
	for (MapLand::CellEdit const & e : delta.Edits) {
		std::uint64_t const key = Pack_Place(e.X, e.Y);
		auto const it = G.StrokeEditIndex.find(key);
		if (it != G.StrokeEditIndex.end()) {
			G.StrokeChange.Edits[it->second].After = e.After;
		} else {
			G.StrokeEditIndex.emplace(key, G.StrokeChange.Edits.size());
			G.StrokeChange.Edits.push_back(e);
		}
	}
}


std::uint64_t Mix64(std::uint64_t h, std::uint64_t v) noexcept
{
	return (h ^ v) * 1099511628211ull;
}


void Invalidate_Hover()
{
	G.HoverValid = false;
	G.HoverPlan = {};
	G.HoverCutCells.clear();
	G.HoverObjectCells.clear();
	G.HoverJoinCells.clear();
	G.HoverClosedRing = false;
	G.HoverRingWay.clear();
}


void Invalidate_Land()
{
	G.LandRevision = ~0ull;
	G.LandValid = false;
	G.Standing.clear();
	Invalidate_Hover();
}


TheaterType Current_Theater()
{
	if (Scen != nullptr && Scen->Theater >= THEATER_FIRST && Scen->Theater < THEATER_COUNT) {
		return Scen->Theater;
	}
	return LastTheater;
}


void Build_Standing(MapText::Document const & doc)
{
	G.Standing.clear();
	if (!MapSession::Is_Open()) return;

	std::vector<MapLogic::MapObject> const objs = MapSession::Map().Objects();
	G.Standing.reserve(objs.size());
	for (MapLogic::MapObject const & mo : objs) {
		LandPlan::Standing s;
		s.Section = mo.Section;
		s.Key = mo.Key;
		s.Type = mo.Type;

		if (Compare_NoCase(mo.Section, "Structures") == 0) {
			StructType sid = BuildingTypeClass::From_Name(mo.Type.c_str());
			if (sid != STRUCT_NONE) {
				StructType const placed = BuildingTypeClass::Scenario_Placed_Type(sid);
				if (placed != STRUCT_NONE) sid = placed;
			}
			if (sid != STRUCT_NONE && int(sid) < BuildingTypes.Count() && BuildingTypes[sid] != nullptr) {
				Cell const * list = BuildingTypes[sid]->Occupy_List(false);
				if (list != nullptr) {
					for (; *list != REFRESH_EOL; ++list) {
						s.Cells.push_back({mo.At.X + list->X, mo.At.Y + list->Y});
					}
				}
			}
		} else if (Compare_NoCase(mo.Section, "Terrain") == 0) {
			TerrainType const tid = TerrainTypeClass::From_Name(mo.Type.c_str());
			if (tid != TERRAIN_NONE && int(tid) < TerrainTypes.Count() && TerrainTypes[tid] != nullptr) {
				Cell const * list = TerrainTypes[tid]->Occupy_List(false);
				if (list != nullptr) {
					for (; *list != REFRESH_EOL; ++list) {
						s.Cells.push_back({mo.At.X + list->X, mo.At.Y + list->Y});
					}
				}
			}
		}

		if (s.Cells.empty()) {
			s.Cells.push_back({mo.At.X, mo.At.Y});
		}
		G.Standing.push_back(std::move(s));
	}
	(void)doc;
}


bool Ensure_Land()
{
	if (!MapSession::Is_Open()) {
		G.LandValid = false;
		G.Standing.clear();
		return false;
	}
	int const serial = MapSession::Serial();
	std::uint64_t const rev = MapSession::Revision();
	if (G.LandValid && G.LandSerial == serial && G.LandRevision == rev) {
		return true;
	}
	std::string err;
	MapText::Document const & doc = MapSession::Project().Text();
	G.LandValid = G.Land.Read(doc, err);
	G.LandSerial = serial;
	G.LandRevision = rev;
	if (G.LandValid) {
		Build_Standing(doc);
	} else {
		G.Standing.clear();
		DebugString("LivePlay ground: could not read map ground: %s\n", err.c_str());
	}
	Invalidate_Hover();
	return G.LandValid;
}


void Build_Cards_For_Kind(int kind, std::vector<CardInfo> & out)
{
	out.clear();
	if (kind < 0 || kind >= int(GroundKind::COUNT)) return;

	LandPlan::Book const & book = LandPlan::Game_Book();
	switch (static_cast<GroundKind>(kind)) {
	case GroundKind::TILES: {
		LandBrush::Book const & bbook = LandBrush::Game_Brush_Book();
		std::vector<LandBrush::TileChoice> const choices = LandBrush::Tile_Choices(book, bbook);
		std::unordered_set<int> ground_sets;
		std::unordered_set<std::string> ground_names;
		auto lower_of = [](std::string_view s) {
			std::string s_out(s.size(), '\0');
			for (size_t i = 0; i < s.size(); ++i) s_out[i] = Ascii_Lower(s[i]);
			return s_out;
		};
		for (LandBrush::TileChoice const & tc : choices) {
			if (tc.Kind == LandBrush::TileChoiceKind::GROUND) {
				ground_sets.insert(tc.SetNumber);
				ground_names.insert(lower_of(tc.Card.Name));
			}
		}
		std::unordered_set<std::string> used_names;
		for (LandBrush::TileChoice const & tc : choices) {
			CardKind const ck = (tc.Kind == LandBrush::TileChoiceKind::GROUND) ? CardKind::TILE_GROUND : CardKind::TILE_SET;
			// Drop single-piece SET cards that duplicate an existing GROUND brush (same SetNumber, 1 piece).
			if (ck == CardKind::TILE_SET && tc.PieceCount <= 1 && ground_sets.count(tc.SetNumber) != 0) {
				continue;
			}
			std::string name = tc.Card.Name;
			if (ck == CardKind::TILE_SET) {
				// TileSet0002 is named "Clear" in stock theater INIs while its art is Snow01..04.
				if (Compare_NoCase(name, "Clear") == 0
					&& tc.Card.CardTile >= 0 && tc.Card.CardTile < IsometricTileTypes.Count()
					&& IsometricTileTypes[tc.Card.CardTile] != nullptr
					&& IsometricTileTypes[tc.Card.CardTile]->Filename != nullptr
					&& Compare_NoCase(std::string_view(IsometricTileTypes[tc.Card.CardTile]->Filename).substr(0, 4), "snow") == 0) {
					name = "Snow";
				}
				if (ground_names.count(lower_of(name)) != 0) {
					name += " pieces";
				}
			}
			std::string low = lower_of(name);
			if (used_names.count(low) != 0) {
				int suffix = 2;
				while (used_names.count(lower_of(name + " " + std::to_string(suffix))) != 0) ++suffix;
				name += " " + std::to_string(suffix);
				low = lower_of(name);
			}
			used_names.insert(std::move(low));
			out.push_back({ck, tc.Card.Id, std::move(name), tc.Card.CardTile, tc.Card.CardOverlay, tc.Card.Drives, true, false, tc.PieceCount});
		}
		break;
	}
	case GroundKind::HEIGHT:
		for (LandPlan::Choice const & c : LandBrush::Height_Choices()) {
			out.push_back({CardKind::HEIGHT, c.Id, c.Name, c.CardTile, c.CardOverlay, c.Drives, true, false, 1});
		}
		break;
	case GroundKind::CLIFFS: {
		LandBrush::Book const & bbook = LandBrush::Game_Brush_Book();
		for (LandPlan::Choice const & c : LandBrush::Cliff_Choices(book, bbook)) {
			out.push_back({CardKind::CLIFF, c.Id, c.Name, c.CardTile, c.CardOverlay, c.Drives, true, false, 1});
		}
		break;
	}
	case GroundKind::SHORES: {
		LandBrush::Book const & bbook = LandBrush::Game_Brush_Book();
		for (LandPlan::Choice const & c : LandBrush::Shore_Choices(book, bbook)) {
			out.push_back({CardKind::SHORE, c.Id, c.Name, c.CardTile, c.CardOverlay, c.Drives, true, false, 1});
		}
		break;
	}
	case GroundKind::ROADS:
		for (LandPlan::Choice const & c : LandPlan::Road_Choices(book)) {
			out.push_back({CardKind::ROAD, c.Id, c.Name, c.CardTile, c.CardOverlay, c.Drives, true, false, 1});
		}
		break;
	case GroundKind::RAMPS:
		for (LandPlan::Choice const & c : LandPlan::Ramp_Choices(book)) {
			out.push_back({CardKind::RAMP, c.Id, c.Name, c.CardTile, c.CardOverlay, c.Drives, true, false, 1});
		}
		break;
	case GroundKind::BRIDGES:
		for (LandPlan::Choice const & c : LandPlan::Bridge_Choices(book)) {
			out.push_back({CardKind::BRIDGE, c.Id, c.Name, c.CardTile, c.CardOverlay, c.Drives, true, false, 1});
		}
		break;
	case GroundKind::TUNNELS: {
		std::vector<LandPlan::Choice> const mouths = LandPlan::Tunnel_Choices(book);
		int const sample_tile = mouths.empty() ? -1 : mouths.front().CardTile;
		out.push_back({CardKind::TUNNEL_CONNECT, -1, "Connect tunnel", sample_tile, -1, true, true, false, 1});
		for (LandPlan::Choice const & c : mouths) {
			out.push_back({CardKind::TUNNEL_MOUTH, c.Id, c.Name, c.CardTile, c.CardOverlay, c.Drives, true, false, 1});
		}
		break;
	}
	case GroundKind::AREA:
		out.push_back({CardKind::COPY_AREA, -1, "Copy area", -1, -1, true, true, false, 1});
		out.push_back({CardKind::PASTE_AREA, -1, "Paste area", -1, -1, true, true, false, 1});
		out.push_back({CardKind::MAP_SIZE, -1, "Map size", -1, -1, true, true, false, 1});
		break;
	default:
		break;
	}
}


std::vector<CardInfo> const & Cached_Kind_Cards(int kind)
{
	TheaterType const theater = Current_Theater();
	if (G.KindCacheTheater != theater) {
		G.KindCacheTheater = theater;
		for (int i = 0; i < int(GroundKind::COUNT); ++i) {
			G.KindCached[i] = false;
			G.KindCards[i].clear();
		}
	}
	if (kind < 0 || kind >= int(GroundKind::COUNT)) {
		static std::vector<CardInfo> const empty;
		return empty;
	}
	if (!G.KindCached[kind]) {
		Build_Cards_For_Kind(kind, G.KindCards[kind]);
		G.KindCached[kind] = true;
	}
	return G.KindCards[kind];
}


void Ensure_Cards()
{
	TheaterType const theater = Current_Theater();
	if (G.CardTheater == theater && G.CardKindBuilt == G.Kind) return;
	G.CardTheater = theater;
	G.CardKindBuilt = G.Kind;
	G.Cards = Cached_Kind_Cards(G.Kind);
	G.Page = std::clamp(G.Page, 0, Pages() - 1);
}


bool Is_Card_Active(CardInfo const & card)
{
	switch (card.Kind) {
	case CardKind::TILE_GROUND: return G.ActiveMode == ModeKind::TILE_GROUND && G.ChoiceId == card.ChoiceId;
	case CardKind::TILE_SET: return G.ActiveMode == ModeKind::TILE_SET && G.ChoiceId == card.ChoiceId;
	case CardKind::HEIGHT: return G.ActiveMode == ModeKind::HEIGHT && G.ChoiceId == card.ChoiceId;
	case CardKind::CLIFF: return G.ActiveMode == ModeKind::CLIFF && G.ChoiceId == card.ChoiceId;
	case CardKind::SHORE: return G.ActiveMode == ModeKind::SHORE && G.ChoiceId == card.ChoiceId;
	case CardKind::ROAD: return G.ActiveMode == ModeKind::ROAD && G.ChoiceId == card.ChoiceId;
	case CardKind::RAMP: return G.ActiveMode == ModeKind::RAMP && G.ChoiceId == card.ChoiceId;
	case CardKind::BRIDGE: return G.ActiveMode == ModeKind::BRIDGE && G.ChoiceId == card.ChoiceId;
	case CardKind::TUNNEL_MOUTH: return G.ActiveMode == ModeKind::TUNNEL_MOUTH && G.ChoiceId == card.ChoiceId;
	case CardKind::TUNNEL_CONNECT: return G.ActiveMode == ModeKind::TUNNEL_CONNECT;
	case CardKind::COPY_AREA: return G.ActiveMode == ModeKind::COPY_AREA;
	case CardKind::PASTE_AREA: return G.ActiveMode == ModeKind::PASTE_AREA;
	default: return false;
	}
}


std::string Neutral_House_Name()
{
	std::vector<MapLogic::Row> const map_houses = MapSession::Map().List(MapLogic::Kind::HOUSE);
	for (MapLogic::Row const & h : map_houses) {
		if (Compare_NoCase(h.Id, "Neutral") == 0) return h.Id;
	}
	for (int i = 0; i < Houses.Count(); ++i) {
		if (Houses[i] && Houses[i]->Class && Compare_NoCase(Houses[i]->Class->Name(), "Neutral") == 0) {
			return Houses[i]->Class->Name();
		}
	}
	for (MapLogic::Row const & h : map_houses) {
		if (Compare_NoCase(h.Id, "Civilian") == 0) return h.Id;
	}
	for (int i = 0; i < Houses.Count(); ++i) {
		if (Houses[i] && Houses[i]->Class && Compare_NoCase(Houses[i]->Class->Name(), "Civilian") == 0) {
			return Houses[i]->Class->Name();
		}
	}
	return "Neutral";
}


LandPlan::Plan Plan_Remove_At(MapLand::Place at)
{
	LandPlan::Book const & book = LandPlan::Game_Book();
	LandBrush::Book const & bbook = LandBrush::Game_Brush_Book();
	LandPlan::Plan best_fail;
	auto try_one = [&](LandPlan::Plan && p, LandPlan::Plan & out) -> bool {
		if (p.Can()) {
			out = std::move(p);
			return true;
		}
		if (best_fail.Why.empty() || (p.Why.find("no ") == std::string::npos && p.Why.find("No ") == std::string::npos)) {
			if (!p.Why.empty()) best_fail = std::move(p);
		}
		return false;
	};

	LandPlan::Plan ok;
	if (G.Kind == int(GroundKind::CLIFFS)) {
		if (try_one(LandBrush::Clear_Cliff(G.Land, book, bbook, at, G.Standing), ok)) return ok;
		if (try_one(LandBrush::Clear_Shore(G.Land, book, bbook, at, G.Standing), ok)) return ok;
		if (try_one(LandPlan::Clear_Bridge(G.Land, book, at, G.Standing), ok)) return ok;
		if (try_one(LandPlan::Clear_Road(G.Land, book, at, G.Standing), ok)) return ok;
		if (try_one(LandPlan::Clear_Tunnel(G.Land, book, at, G.Standing), ok)) return ok;
	} else if (G.Kind == int(GroundKind::SHORES)) {
		if (try_one(LandBrush::Clear_Shore(G.Land, book, bbook, at, G.Standing), ok)) return ok;
		if (try_one(LandBrush::Clear_Cliff(G.Land, book, bbook, at, G.Standing), ok)) return ok;
		if (try_one(LandPlan::Clear_Bridge(G.Land, book, at, G.Standing), ok)) return ok;
		if (try_one(LandPlan::Clear_Road(G.Land, book, at, G.Standing), ok)) return ok;
		if (try_one(LandPlan::Clear_Tunnel(G.Land, book, at, G.Standing), ok)) return ok;
	} else if (G.Kind == int(GroundKind::TUNNELS)) {
		if (try_one(LandPlan::Clear_Tunnel(G.Land, book, at, G.Standing), ok)) return ok;
		if (try_one(LandPlan::Clear_Bridge(G.Land, book, at, G.Standing), ok)) return ok;
		if (try_one(LandPlan::Clear_Road(G.Land, book, at, G.Standing), ok)) return ok;
		if (try_one(LandBrush::Clear_Cliff(G.Land, book, bbook, at, G.Standing), ok)) return ok;
		if (try_one(LandBrush::Clear_Shore(G.Land, book, bbook, at, G.Standing), ok)) return ok;
	} else {
		if (try_one(LandPlan::Clear_Bridge(G.Land, book, at, G.Standing), ok)) return ok;
		if (try_one(LandPlan::Clear_Road(G.Land, book, at, G.Standing), ok)) return ok;
		if (try_one(LandPlan::Clear_Tunnel(G.Land, book, at, G.Standing), ok)) return ok;
		if (try_one(LandBrush::Clear_Cliff(G.Land, book, bbook, at, G.Standing), ok)) return ok;
		if (try_one(LandBrush::Clear_Shore(G.Land, book, bbook, at, G.Standing), ok)) return ok;
	}

	if (best_fail.Why.empty() || best_fail.Why.find("There is no ") == 0) {
		best_fail.Why = "No cliff, shore, road, bridge or tunnel here.";
	}
	if (best_fail.Shown.empty()) best_fail.Shown.push_back(at);
	return best_fail;
}


Outcome Commit_Plan(std::string_view label, LandPlan::Plan const & plan, std::string & out_msg)
{
	if (!plan.Can()) {
		out_msg = plan.Why.empty() ? "Cannot do that here." : plan.Why;
		return Outcome::REFUSED;
	}
	if (plan.Cells.Empty() && plan.NewTubes.empty() && plan.GoneTubes.empty()
		&& plan.NewObjects.empty() && plan.GoneObjects.empty()) {
		return Outcome::NONE;
	}

	bool const touched_tubes = !plan.NewTubes.empty() || !plan.GoneTubes.empty();
	bool const touched_objs = !plan.NewObjects.empty() || !plan.GoneObjects.empty();
	std::string const neutral = plan.NewObjects.empty() ? std::string{} : Neutral_House_Name();

	MapLand::Land next_land = G.Land;
	if (!plan.Cells.Empty() && !next_land.Apply(plan.Cells)) {
		out_msg = "Stay inside the map.";
		return Outcome::REFUSED;
	}
	if (touched_tubes) {
		std::vector<int> gone = plan.GoneTubes;
		std::sort(gone.begin(), gone.end(), std::greater<int>());
		gone.erase(std::unique(gone.begin(), gone.end()), gone.end());
		auto & tubes = next_land.Tubes();
		for (int idx : gone) {
			if (idx >= 0 && idx < int(tubes.size())) tubes.erase(tubes.begin() + idx);
		}
		for (MapLand::Tube const & t : plan.NewTubes) {
			tubes.push_back(t);
		}
	}

	bool const changed = MapSession::Change_Text(label, [&](MapText::Document & doc) {
		next_land.Write(doc);
		for (LandPlan::GoneObject const & g : plan.GoneObjects) {
			if (!g.Section.empty() && !g.Key.empty()) doc.Remove(g.Section, g.Key);
		}
		if (!plan.NewObjects.empty()) {
			bool const two_cell = next_land.New_INI_Format() >= 4;
			std::unordered_map<std::string, std::vector<std::string>> section_keys;
			std::unordered_map<std::string, int> key_hints;
			for (LandPlan::Object const & obj : plan.NewObjects) {
				if (!next_land.In_Bounds(obj.At.X, obj.At.Y)) continue;
				if (!two_cell && (obj.At.X < 0 || obj.At.Y < 0 || obj.At.X >= 128 || obj.At.Y >= 128)) continue;
				auto & keys = section_keys[obj.Section];
				if (keys.empty()) {
					for (MapText::Entry const & e : doc.Entries(obj.Section)) keys.push_back(e.Key);
				}
				std::string const key = Next_Free_Object_Key(keys, key_hints[obj.Section]);
				keys.push_back(key);
				doc.Set(obj.Section, key, Format_Structure_Value(neutral, obj.Type, obj.At.X, obj.At.Y, two_cell));
			}
		}
	});

	if (!changed) {
		return Outcome::NONE;
	}

	G.Land = std::move(next_land);
	G.LandSerial = MapSession::Serial();
	G.LandRevision = MapSession::Revision();
	G.LandValid = true;
	if (touched_objs) {
		Build_Standing(MapSession::Project().Text());
	}

	MapSession::Mark_Ground_Dirty();
	if (!plan.Cells.Empty()) MapLive::Show(plan.Cells);
	if (touched_tubes) MapLive::Show_Tubes(G.Land.Tubes());
	MapLive::Finish();
	if (touched_objs) MapObjects::Sync_Live(MapSession::Project().Text());
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	Invalidate_Hover();
	out_msg.clear();
	return Outcome::OK;
}


Outcome Sync_After_Undo_Redo(bool is_undo, std::string & out_msg)
{
	if (G.Dragging) Cancel_Drag();
	if (!Ensure_Land()) {
		out_msg = "The map could not be read.";
		return Outcome::REFUSED;
	}
	std::string const name = is_undo ? MapSession::Project().Undo_Name() : MapSession::Project().Redo_Name();
	if (name.empty()) return Outcome::NONE;

	MapLand::Land const prev = G.Land;
	bool const ok = is_undo ? MapSession::Undo() : MapSession::Redo();
	if (!ok) return Outcome::NONE;

	bool ground_changed = false;
	bool size_changed = false;
	if (!Sync_Land_After_Change(prev, ground_changed, size_changed)) {
		out_msg = "The map could not be read.";
		return Outcome::REFUSED;
	}
	if (size_changed) {
		out_msg = is_undo ? ("Undid: " + name) : ("Redid: " + name);
		return Outcome::RESTART_NEEDED;
	}
	MapObjects::Sync_Live(MapSession::Project().Text());
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	out_msg = (is_undo ? "Undid: " : "Redid: ") + name + ".";
	return Outcome::OK;
}


void Capture_Area(MapLand::Place a, MapLand::Place b)
{
	int const min_x = std::min(a.X, b.X);
	int const max_x = std::max(a.X, b.X);
	int const min_y = std::min(a.Y, b.Y);
	int const max_y = std::max(a.Y, b.Y);
	MapLand::Place const anchor{(min_x + max_x) / 2, (min_y + max_y) / 2};

	AreaClipboard clip;
	clip.Region = G.Land.Copy_Rect(min_x, min_y, max_x, max_y, anchor);
	clip.Width = max_x - min_x + 1;
	clip.Height = max_y - min_y + 1;
	if (!clip.Region.Empty()) {
		clip.MinHeight = clip.Region.Cells.front().Value.Height;
		clip.MaxHeight = clip.MinHeight;
		for (MapLand::RegionCell const & rc : clip.Region.Cells) {
			clip.MinHeight = std::min(clip.MinHeight, int(rc.Value.Height));
			clip.MaxHeight = std::max(clip.MaxHeight, int(rc.Value.Height));
		}
	}

	MapText::Document const & doc = MapSession::Project().Text();
	bool const two_cell = G.Land.New_INI_Format() >= 4;
	for (char const * sec : {"Units", "Infantry", "Aircraft", "Structures", "Terrain", "Smudge"}) {
		for (MapText::Entry const & e : doc.Entries(sec)) {
			int ox = 0, oy = 0;
			if (!Parse_Area_Entry(sec, e.Key, e.Value, two_cell, ox, oy)) continue;
			if (ox < min_x || ox > max_x || oy < min_y || oy > max_y) continue;
			clip.Objects.push_back({sec, ox - anchor.X, oy - anchor.Y, e.Value});
		}
	}

	G.Clipboard = std::move(clip);
	G.PasteHeightOffset = 0;
}


bool Paste_Object_Fits(MapLand::Land const & land, CopiedObject const & obj, int tx, int ty, bool two_cell)
{
	if (!land.In_Bounds(tx, ty)) return false;
	if (!two_cell && (tx < 0 || ty < 0 || tx >= 128 || ty >= 128)) return false;
	if (Compare_NoCase(obj.Section, "Structures") == 0) {
		std::vector<FieldSpan> const fields = Split_Comma_Fields(obj.Value);
		if (fields.size() >= 2) {
			std::string type(obj.Value.substr(fields[1].Start, fields[1].End - fields[1].Start));
			StructType sid = BuildingTypeClass::From_Name(type.c_str());
			if (sid != STRUCT_NONE) {
				StructType const placed = BuildingTypeClass::Scenario_Placed_Type(sid);
				if (placed != STRUCT_NONE) sid = placed;
			}
			if (sid != STRUCT_NONE && int(sid) < BuildingTypes.Count() && BuildingTypes[sid] != nullptr) {
				Cell const * list = BuildingTypes[sid]->Occupy_List(false);
				if (list != nullptr) {
					for (; *list != REFRESH_EOL; ++list) {
						if (!land.In_Bounds(tx + list->X, ty + list->Y)) return false;
					}
				}
			}
		}
	} else if (Compare_NoCase(obj.Section, "Terrain") == 0) {
		std::string_view sv = obj.Value;
		while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) sv.remove_prefix(1);
		while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t')) sv.remove_suffix(1);
		std::string type(sv);
		TerrainType const tid = TerrainTypeClass::From_Name(type.c_str());
		if (tid != TERRAIN_NONE && int(tid) < TerrainTypes.Count() && TerrainTypes[tid] != nullptr) {
			Cell const * list = TerrainTypes[tid]->Occupy_List(false);
			if (list != nullptr) {
				for (; *list != REFRESH_EOL; ++list) {
					if (!land.In_Bounds(tx + list->X, ty + list->Y)) return false;
				}
			}
		}
	}
	return true;
}


Outcome Commit_Paste(MapLand::Place anchor, std::string & out_msg)
{
	if (G.Clipboard.Empty()) {
		out_msg = "Copy an area first.";
		return Outcome::REFUSED;
	}

	MapLand::PasteOptions opts;
	opts.MinHeight = 0;
	opts.MaxHeight = std::max(14, G.Clipboard.MaxHeight);
	opts.IncludeOverlay = true;
	opts.IncludeIce = true;

	MapLand::Land next_land = G.Land;
	MapLand::PasteReport const rep = next_land.Paste_Region(G.Clipboard.Region, anchor, G.PasteHeightOffset, opts);
	if (rep.Placed == 0) {
		out_msg = "Stay inside the map.";
		return Outcome::REFUSED;
	}

	bool const two_cell = next_land.New_INI_Format() >= 4;
	int const stride = two_cell ? 1000 : 128;

	bool const changed = MapSession::Change_Text("Paste area", [&](MapText::Document & doc) {
		next_land.Write(doc);
		if (!G.Clipboard.Objects.empty()) {
			std::unordered_map<std::string, std::vector<std::string>> section_keys;
			std::unordered_map<std::string, int> key_hints;
			for (CopiedObject const & obj : G.Clipboard.Objects) {
				int const tx = anchor.X + obj.DX;
				int const ty = anchor.Y + obj.DY;
				if (!Paste_Object_Fits(next_land, obj, tx, ty, two_cell)) continue;
				if (Compare_NoCase(obj.Section, "Terrain") == 0) {
					doc.Set("Terrain", std::to_string(ty * stride + tx), obj.Value);
				} else {
					auto & keys = section_keys[obj.Section];
					if (keys.empty()) {
						for (MapText::Entry const & e : doc.Entries(obj.Section)) keys.push_back(e.Key);
					}
					std::string const key = Next_Free_Object_Key(keys, key_hints[obj.Section]);
					keys.push_back(key);
					doc.Set(obj.Section, key, Shift_Area_Value(obj.Section, obj.Value, tx, ty, two_cell));
				}
			}
		}
	});

	if (!changed) {
		return Outcome::NONE;
	}

	G.Land = std::move(next_land);
	G.LandSerial = MapSession::Serial();
	G.LandRevision = MapSession::Revision();
	G.LandValid = true;
	if (!G.Clipboard.Objects.empty()) {
		Build_Standing(MapSession::Project().Text());
	}

	MapSession::Mark_Ground_Dirty();
	if (!rep.Applied.Empty()) MapLive::Show(rep.Applied);
	MapLive::Finish();
	if (!G.Clipboard.Objects.empty()) MapObjects::Sync_Live(MapSession::Project().Text());
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	Invalidate_Hover();
	out_msg.clear();
	return Outcome::OK;
}


Outcome Commit_Way(std::string & out_msg)
{
	if (!Ensure_Land()) {
		out_msg = "The map could not be read.";
		return Outcome::REFUSED;
	}
	LandPlan::Book const & book = LandPlan::Game_Book();
	LandBrush::Book const & bbook = LandBrush::Game_Brush_Book();
	if (G.ActiveMode == ModeKind::CLIFF) {
		if (G.Way.empty()) return Outcome::NONE;
		LandBrush::CliffOptions opts = G.CliffOpts;
		if (G.Way.size() >= 4 && G.Way.back() == G.Way.front()) opts.CloseRing = true;
		LandPlan::Plan const plan = LandBrush::Cliff(G.Land, book, bbook, G.ChoiceId, G.Way, opts, G.Standing);
		Outcome const res = Commit_Plan("Place " + G.ChoiceName, plan, out_msg);
		if (res == Outcome::OK) G.Way.clear();
		return res;
	}
	if (G.ActiveMode == ModeKind::SHORE) {
		if (G.Way.empty()) return Outcome::NONE;
		LandBrush::ShoreOptions opts = G.ShoreOpts;
		if (G.Way.size() >= 4 && G.Way.back() == G.Way.front()) opts.CloseRing = true;
		LandPlan::Plan const plan = LandBrush::Shore(G.Land, book, bbook, G.ChoiceId, G.Way, opts, G.Standing);
		Outcome const res = Commit_Plan("Place " + G.ChoiceName, plan, out_msg);
		if (res == Outcome::OK) G.Way.clear();
		return res;
	}
	if (G.ActiveMode == ModeKind::ROAD) {
		if (G.Way.empty()) return Outcome::NONE;
		LandPlan::Plan const plan = LandPlan::Road(G.Land, book, G.ChoiceId, G.Way, G.Standing);
		Outcome const res = Commit_Plan("Lay " + G.ChoiceName, plan, out_msg);
		if (res == Outcome::OK) G.Way.clear();
		return res;
	}
	if (G.ActiveMode == ModeKind::TUNNEL_CONNECT) {
		if (G.Way.size() < 2) {
			out_msg = "Click an entrance mouth and an exit mouth.";
			return Outcome::REFUSED;
		}
		LandPlan::Plan const plan = LandPlan::Tunnel(G.Land, book, G.Way, G.TunnelOneWay, G.Standing);
		Outcome const res = Commit_Plan("Connect tunnel", plan, out_msg);
		if (res == Outcome::OK) G.Way.clear();
		return res;
	}
	return Outcome::NONE;
}


std::uint64_t Compute_Hover_Hash()
{
	std::uint64_t h = 14695981039346656037ull;
	h = Mix64(h, std::uint64_t(G.ActiveMode));
	h = Mix64(h, std::uint64_t(G.Kind));
	h = Mix64(h, std::uint64_t(G.ChoiceId + 16));
	h = Mix64(h, std::uint64_t(G.BrushSizeIdx + 1));
	h = Mix64(h, std::uint64_t(G.TileFill ? 1 : 0));
	h = Mix64(h, std::uint64_t(G.TileVariant + 1));
	h = Mix64(h, std::uint64_t(G.CliffOpts.FlipSide ? 1 : 0));
	h = Mix64(h, std::uint64_t(G.CliffOpts.CloseRing ? 1 : 0));
	h = Mix64(h, std::uint64_t(G.CliffOpts.FillInside ? 1 : 0));
	h = Mix64(h, std::uint64_t(G.CliffOpts.Variant + 1));
	h = Mix64(h, std::uint64_t(G.ShoreOpts.FlipSide ? 1 : 0));
	h = Mix64(h, std::uint64_t(G.ShoreOpts.CloseRing ? 1 : 0));
	h = Mix64(h, std::uint64_t(G.ShoreOpts.FillInside ? 1 : 0));
	h = Mix64(h, std::uint64_t(G.ShoreOpts.Variant + 1));
	h = Mix64(h, std::uint64_t(G.Dragging ? 1 : 0));
	h = Mix64(h, std::uint64_t(G.RampVariant));
	h = Mix64(h, std::uint64_t(G.BridgeHuts ? 1 : 0));
	h = Mix64(h, std::uint64_t(G.TunnelOneWay ? 1 : 0));
	h = Mix64(h, std::uint64_t(G.PasteHeightOffset + 64));
	h = Mix64(h, G.LandRevision);
	h = Mix64(h, std::uint64_t(G.HoverCell.X + 4096));
	h = Mix64(h, std::uint64_t(G.HoverCell.Y + 4096));
	if (G.Anchor) {
		h = Mix64(h, std::uint64_t(G.Anchor->X + 8192));
		h = Mix64(h, std::uint64_t(G.Anchor->Y + 8192));
	}
	if (G.CopyCornerA) {
		h = Mix64(h, std::uint64_t(G.CopyCornerA->X + 16384));
		h = Mix64(h, std::uint64_t(G.CopyCornerA->Y + 16384));
	}
	for (MapLand::Place const & p : G.Way) {
		h = Mix64(h, std::uint64_t(p.X + 32768));
		h = Mix64(h, std::uint64_t(p.Y + 32768));
	}
	return h;
}


void Rebuild_Hover_Plan()
{
	G.HoverPlan = {};
	G.HoverCutCells.clear();
	G.HoverObjectCells.clear();
	G.HoverJoinCells.clear();
	G.HoverClosedRing = false;
	G.HoverRingWay.clear();

	if (!G.HoverOverField || !G.HoverCanEdit || G.ActiveMode == ModeKind::NONE) {
		G.HoverValid = true;
		return;
	}
	if (!Ensure_Land()) {
		G.HoverPlan.Why = "The map ground could not be read.";
		G.HoverValid = true;
		return;
	}

	MapLand::Place const at = G.HoverCell;
	LandPlan::Book const & book = LandPlan::Game_Book();
	LandBrush::Book const & bbook = LandBrush::Game_Brush_Book();

	switch (G.ActiveMode) {
	case ModeKind::TILE_GROUND:
		if (G.TileFill) {
			G.HoverPlan = LandBrush::Tile_Fill(G.Land, book, bbook, G.ChoiceId, at, G.Standing);
		} else {
			G.HoverPlan = LandBrush::Tile_Stamp(G.Land, book, bbook, G.ChoiceId, at, Current_Brush_Size(), 0, G.Standing);
			if (G.HoverPlan.Shown.empty() && G.Land.In_Bounds(at.X, at.Y)) {
				G.HoverPlan.Shown = LandBrush::Brush_Cells(G.Land, at, Current_Brush_Size());
			}
		}
		break;

	case ModeKind::TILE_SET:
		G.HoverPlan = LandBrush::Tile_Stamp(G.Land, book, bbook, G.ChoiceId, at, 1, G.TileVariant, G.Standing);
		if (G.HoverPlan.Shown.empty() && G.Land.In_Bounds(at.X, at.Y)) {
			G.HoverPlan.Shown.push_back(at);
		}
		break;

	case ModeKind::HEIGHT: {
		std::vector<MapLand::Place> const cells = LandBrush::Brush_Cells(G.Land, at, Current_Brush_Size());
		int target_h = 0;
		if (MapLand::Cell const * hc = G.Land.Get(at.X, at.Y)) target_h = hc->Height;
		G.HoverPlan = LandBrush::Height(G.Land, book, bbook, Height_Op_Of(G.ChoiceId), cells, target_h, G.Standing);
		if (G.HoverPlan.Shown.empty()) {
			G.HoverPlan.Shown = cells;
		}
		break;
	}

	case ModeKind::CLIFF: {
		G.HoverJoinCells = LandBrush::Cliff_Open_Ends(G.Land, book, bbook, G.ChoiceId, at, 12);
		if (G.Way.empty()) {
			G.HoverPlan.Shown.push_back(at);
			if (!G.Land.In_Bounds(at.X, at.Y)) G.HoverPlan.Why = "Stay inside the map.";
		} else if (G.Way.size() == 1 && G.Way.front() == at) {
			G.HoverPlan.Shown.push_back(at);
		} else {
			std::vector<MapLand::Place> way = G.Way;
			bool closed = false;
			if (way.size() >= 3 && at == way.front()) {
				way.push_back(at);
				closed = true;
			} else if (way.back() != at) {
				way.push_back(at);
			}
			LandBrush::CliffOptions opts = G.CliffOpts;
			opts.CloseRing = closed || opts.CloseRing;
			G.HoverClosedRing = opts.CloseRing && way.size() >= 4;
			if (G.HoverClosedRing) G.HoverRingWay = way;
			G.HoverPlan = LandBrush::Cliff(G.Land, book, bbook, G.ChoiceId, way, opts, G.Standing);
		}
		break;
	}

	case ModeKind::SHORE: {
		G.HoverJoinCells = LandBrush::Shore_Open_Ends(G.Land, book, bbook, G.ChoiceId, at, 12);
		if (G.Way.empty()) {
			G.HoverPlan.Shown.push_back(at);
			if (!G.Land.In_Bounds(at.X, at.Y)) G.HoverPlan.Why = "Stay inside the map.";
		} else if (G.Way.size() == 1 && G.Way.front() == at) {
			G.HoverPlan.Shown.push_back(at);
		} else {
			std::vector<MapLand::Place> way = G.Way;
			bool closed = false;
			if (way.size() >= 3 && at == way.front()) {
				way.push_back(at);
				closed = true;
			} else if (way.back() != at) {
				way.push_back(at);
			}
			LandBrush::ShoreOptions opts = G.ShoreOpts;
			opts.CloseRing = closed || opts.CloseRing;
			G.HoverClosedRing = opts.CloseRing && way.size() >= 4;
			if (G.HoverClosedRing) G.HoverRingWay = way;
			G.HoverPlan = LandBrush::Shore(G.Land, book, bbook, G.ChoiceId, way, opts, G.Standing);
		}
		break;
	}

	case ModeKind::RAMP:
		G.HoverPlan = LandPlan::Ramp(G.Land, book, G.ChoiceId, at, G.RampVariant, G.Standing);
		break;

	case ModeKind::ROAD: {
		std::vector<MapLand::Place> way = G.Way;
		if (way.empty() || way.back() != at) way.push_back(at);
		G.HoverPlan = LandPlan::Road(G.Land, book, G.ChoiceId, way, G.Standing);
		break;
	}

	case ModeKind::BRIDGE:
		if (!G.Anchor) {
			G.HoverPlan.Shown.push_back(at);
			if (!G.Land.In_Bounds(at.X, at.Y)) G.HoverPlan.Why = "Stay inside the map.";
		} else {
			G.HoverPlan = LandPlan::Bridge(G.Land, book, G.ChoiceId, *G.Anchor, at, G.BridgeHuts, G.Standing);
			for (LandPlan::Object const & obj : G.HoverPlan.NewObjects) {
				G.HoverObjectCells.push_back(obj.At);
			}
		}
		break;

	case ModeKind::TUNNEL_MOUTH:
		G.HoverPlan = LandPlan::Tunnel_Mouth(G.Land, book, G.ChoiceId, at, G.Standing);
		break;

	case ModeKind::TUNNEL_CONNECT:
		if (G.Way.empty()) {
			G.HoverPlan.Shown.push_back(at);
			if (!G.Land.In_Bounds(at.X, at.Y)) {
				G.HoverPlan.Why = "Stay inside the map.";
			} else {
				LandPlan::Plan const probe = LandPlan::Tunnel(G.Land, book, {at, at}, G.TunnelOneWay, G.Standing);
				if (probe.Why == "Start the tunnel on a tunnel mouth.") {
					G.HoverPlan.Why = probe.Why;
				}
			}
		} else {
			std::vector<MapLand::Place> way = G.Way;
			if (way.back() != at) way.push_back(at);
			G.HoverPlan = LandPlan::Tunnel(G.Land, book, way, G.TunnelOneWay, G.Standing);
		}
		break;

	case ModeKind::REMOVE:
		G.HoverPlan = Plan_Remove_At(at);
		break;

	case ModeKind::COPY_AREA:
		if (!G.CopyCornerA) {
			G.HoverPlan.Shown.push_back(at);
			if (!G.Land.In_Bounds(at.X, at.Y)) G.HoverPlan.Why = "Stay inside the map.";
		} else {
			int const x0 = std::min(G.CopyCornerA->X, at.X);
			int const x1 = std::max(G.CopyCornerA->X, at.X);
			int const y0 = std::min(G.CopyCornerA->Y, at.Y);
			int const y1 = std::max(G.CopyCornerA->Y, at.Y);
			for (int y = y0; y <= y1; ++y) {
				for (int x = x0; x <= x1; ++x) {
					if (G.Land.In_Bounds(x, y)) G.HoverPlan.Shown.push_back({x, y});
				}
			}
			if (G.HoverPlan.Shown.empty()) {
				G.HoverPlan.Shown.push_back(at);
				G.HoverPlan.Why = "Stay inside the map.";
			}
		}
		break;

	case ModeKind::PASTE_AREA:
		if (G.Clipboard.Empty()) {
			G.HoverPlan.Shown.push_back(at);
			G.HoverPlan.Why = "Copy an area first.";
		} else {
			int const max_h = std::max(14, G.Clipboard.MaxHeight);
			for (MapLand::RegionCell const & rc : G.Clipboard.Region.Cells) {
				int const tx = at.X + rc.DX;
				int const ty = at.Y + rc.DY;
				if (G.Land.In_Bounds(tx, ty)) {
					G.HoverPlan.Shown.push_back({tx, ty});
					MapLand::Cell after = rc.Value;
					after.Height = static_cast<std::int8_t>(std::clamp(int(rc.Value.Height) + G.PasteHeightOffset, 0, max_h));
					G.HoverPlan.Cells.Edits.push_back({tx, ty, rc.Value, after});
				} else {
					G.HoverCutCells.push_back({tx, ty});
				}
			}
			bool const two_cell = G.Land.New_INI_Format() >= 4;
			for (CopiedObject const & obj : G.Clipboard.Objects) {
				int const tx = at.X + obj.DX;
				int const ty = at.Y + obj.DY;
				if (Paste_Object_Fits(G.Land, obj, tx, ty, two_cell)) G.HoverObjectCells.push_back({tx, ty});
			}
			if (G.HoverPlan.Shown.empty()) {
				G.HoverPlan.Shown.push_back(at);
				G.HoverPlan.Why = "Stay inside the map.";
			}
		}
		break;

	default:
		break;
	}

	G.HoverValid = true;
}


// =============================================================================
// Preview drawing helpers
// =============================================================================

int Preview_Z_For_Cell(MapLand::Place p, std::unordered_map<std::uint64_t, MapLand::Cell const *> const & after_map)
{
	Cell const cell(p.X, p.Y);
	int z = Map.In_Radar(cell) ? Map[cell].Cell_Coord().Z : 0;
	std::uint64_t const key = (std::uint64_t(std::uint32_t(p.Y)) << 32) | std::uint32_t(p.X);
	auto const it = after_map.find(key);
	if (it != after_map.end() && it->second != nullptr) {
		MapLand::Cell const & c = *it->second;
		z = int(c.Height) * LEVEL_LEPTON_H;
		if (c.Tile != MapLand::TILE_NONE) {
			LandPlan::TileShape const & ts = LandPlan::Game_Book().Shape(c.Tile);
			if (ts.Exists() && c.SubTile < ts.Subs.size() && ts.Subs[c.SubTile].Present && ts.Subs[c.SubTile].Ramp != 0) {
				z += LEVEL_LEPTON_H / 2;
			}
		}
		if (c.Overlay != MapLand::OVERLAY_NONE) {
			OverlayType const ov = static_cast<OverlayType>(c.Overlay);
			if (ov == OVERLAY_BRIDGE1 || ov == OVERLAY_BRIDGE2
				|| ov == OVERLAY_RAIL_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE2
				|| Overlay_Is_Narrow_High_Bridge(ov)
				|| ov == OVERLAY_ELEVRAIL_MAX) {
				z += BRIDGE_LEPTON_HEIGHT;
			} else if (ov == OVERLAY_ELEVRAIL_HALF) {
				z += 2 * LEVEL_LEPTON_H;
			}
		}
	}
	return z;
}


bool Cell_To_View_Pixel(MapLand::Place p, int z, Point2D & out_view)
{
	Coord coord(p.X * CELL_LEPTON_W + CELL_LEPTON_W / 2, p.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2, z);
	return TacticalMap->Coord_To_Pixel(coord, out_view);
}


void Draw_Diamond(Surface & surface, Rect const & clip, Point2D const & view_px, float zoom,
	float r, float g, float b, float fill_a, float line_a, float line_w)
{
	Point2D const screen = Observer_Zoom_View_To_Screen(view_px + TacticalRect.Top_Left());
	int const dx_s = int(std::lround(ISO_TILE_PIXEL_W * zoom * 0.5f));
	int const dy_s = int(std::lround(ISO_TILE_PIXEL_H * zoom * 0.5f));
	if (screen.X + dx_s < clip.X || screen.X - dx_s >= clip.X + clip.Width
		|| screen.Y + dy_s < clip.Y || screen.Y - dy_s >= clip.Y + clip.Height) {
		return;
	}

	if (GpuSprite_Skip_Cpu) {
		float const vx = float(view_px.X);
		float const vy = float(view_px.Y);
		float const dx_v = ISO_TILE_PIXEL_W * 0.5f;
		float const dy_v = ISO_TILE_PIXEL_H * 0.5f;
		if (fill_a > 0.0f) {
			GpuPost_Add_Overlay_Quad(vx, vy - dy_v, vx + dx_v, vy, vx, vy + dy_v, vx - dx_v, vy, r, g, b, fill_a);
		}
		GpuPost_Add_Overlay_Line(vx, vy - dy_v, vx + dx_v, vy, line_w, r, g, b, line_a, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(vx + dx_v, vy, vx, vy + dy_v, line_w, r, g, b, line_a, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(vx, vy + dy_v, vx - dx_v, vy, line_w, r, g, b, line_a, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(vx - dx_v, vy, vx, vy - dy_v, line_w, r, g, b, line_a, GPU_WEATHER_ALPHA);
		return;
	}

	int const color = DSurface::Build_Hicolor_Pixel(int(r * 255.0f), int(g * 255.0f), int(b * 255.0f));
	Video_Ui_Scope_Rect(screen.X - dx_s - 2, screen.Y - dy_s - 2, 2 * dx_s + 5, 2 * dy_s + 5);
	for (int sx : {-1, 1}) {
		for (int sy : {-1, 1}) {
			Point2D const a = screen + Point2D(dx_s * sx, 0);
			Point2D const bpt = screen + Point2D(0, dy_s * sy);
			surface.Draw_Line(clip, a + Point2D(0, 1), bpt + Point2D(0, 1), 0);
			surface.Draw_Line(clip, a, bpt, color);
		}
	}
}


void Draw_Segment(Surface & surface, Rect const & clip, Point2D const & va, Point2D const & vb,
	float r, float g, float b, float alpha, float hw)
{
	if (GpuSprite_Skip_Cpu) {
		GpuPost_Add_Overlay_Line(float(va.X), float(va.Y), float(vb.X), float(vb.Y), hw, r, g, b, alpha, GPU_WEATHER_ALPHA);
		return;
	}
	Point2D const sa = Observer_Zoom_View_To_Screen(va + TacticalRect.Top_Left());
	Point2D const sb = Observer_Zoom_View_To_Screen(vb + TacticalRect.Top_Left());
	int const min_x = std::min(sa.X, sb.X) - 2;
	int const min_y = std::min(sa.Y, sb.Y) - 2;
	int const max_x = std::max(sa.X, sb.X) + 2;
	int const max_y = std::max(sa.Y, sb.Y) + 2;
	Rect const vis = Intersect(clip, Rect(min_x, min_y, max_x - min_x + 1, max_y - min_y + 1));
	if (!vis.Is_Valid()) return;
	Video_Ui_Scope_Rect(vis.X, vis.Y, vis.Width, vis.Height);
	int const color = DSurface::Build_Hicolor_Pixel(int(r * 255.0f), int(g * 255.0f), int(b * 255.0f));
	surface.Draw_Line(clip, sa, sb, color);
}


void Draw_Tube_Line(Surface & surface, Rect const & clip, MapLand::Tube const & tube, float r, float g, float b, float alpha, float hw)
{
	std::vector<MapLand::Place> pts;
	pts.reserve(tube.Steps.size() + 2);
	pts.push_back(tube.Enter);
	MapLand::Place cur = tube.Enter;
	for (int d : tube.Steps) {
		cur = MapLand::Adjacent(cur, d);
		pts.push_back(cur);
	}
	if (pts.back() != tube.Exit) pts.push_back(tube.Exit);

	Point2D prev_v;
	bool has_prev = false;
	for (MapLand::Place const & p : pts) {
		Cell const c(p.X, p.Y);
		int const z = Map.In_Radar(c) ? Map[c].Cell_Coord().Z : 0;
		Point2D cur_v;
		if (!Cell_To_View_Pixel(p, z, cur_v)) {
			has_prev = false;
			continue;
		}
		if (has_prev) {
			Draw_Segment(surface, clip, prev_v, cur_v, r, g, b, alpha, hw);
		}
		prev_v = cur_v;
		has_prev = true;
	}
}


// =============================================================================
// Tile / overlay thumbnail rendering from the game's own artwork
// =============================================================================

void Fit_Into_Card(std::vector<std::uint32_t> const & src, int sw, int sh,
	int dw, int dh, std::vector<std::uint32_t> & out)
{
	constexpr std::uint32_t BG = 0xFF0E1215u;
	out.assign(size_t(dw) * size_t(dh), BG);
	if (sw <= 0 || sh <= 0 || src.size() != size_t(sw) * size_t(sh)) return;

	float const pad = 6.0f;
	float const avail_w = std::max(1.0f, float(dw) - pad * 2.0f);
	float const avail_h = std::max(1.0f, float(dh) - pad * 2.0f);
	float const scale = std::min(avail_w / float(sw), avail_h / float(sh));
	int const rw = std::max(1, int(std::lround(float(sw) * scale)));
	int const rh = std::max(1, int(std::lround(float(sh) * scale)));
	int const ox = (dw - rw) / 2;
	int const oy = (dh - rh) / 2;

	for (int dy = 0; dy < rh; ++dy) {
		int const py = oy + dy;
		if (py < 0 || py >= dh) continue;
		float const sy0 = float(dy) * float(sh) / float(rh);
		float const sy1 = std::max(sy0 + 1.0f, float(dy + 1) * float(sh) / float(rh));
		int const iy0 = std::clamp(int(std::floor(sy0)), 0, sh - 1);
		int const iy1 = std::clamp(int(std::ceil(sy1)), iy0 + 1, sh);

		for (int dx = 0; dx < rw; ++dx) {
			int const px = ox + dx;
			if (px < 0 || px >= dw) continue;
			float const sx0 = float(dx) * float(sw) / float(rw);
			float const sx1 = std::max(sx0 + 1.0f, float(dx + 1) * float(sw) / float(rw));
			int const ix0 = std::clamp(int(std::floor(sx0)), 0, sw - 1);
			int const ix1 = std::clamp(int(std::ceil(sx1)), ix0 + 1, sw);

			unsigned sum_r = 0, sum_g = 0, sum_b = 0, sum_a = 0, total = 0;
			for (int sy = iy0; sy < iy1; ++sy) {
				std::uint32_t const * row = src.data() + size_t(sy) * size_t(sw);
				for (int sx = ix0; sx < ix1; ++sx) {
					std::uint32_t const p = row[sx];
					unsigned const a = p >> 24;
					if (a > 0) {
						sum_r += ((p >> 16) & 0xFFu) * a;
						sum_g += ((p >> 8) & 0xFFu) * a;
						sum_b += (p & 0xFFu) * a;
						sum_a += a;
					}
					++total;
				}
			}
			if (sum_a == 0 || total == 0) continue;
			unsigned const avg_a = sum_a / total;
			unsigned const fg_r = sum_r / sum_a;
			unsigned const fg_g = sum_g / sum_a;
			unsigned const fg_b = sum_b / sum_a;
			unsigned const bg_r = (BG >> 16) & 0xFFu;
			unsigned const bg_g = (BG >> 8) & 0xFFu;
			unsigned const bg_b = BG & 0xFFu;
			unsigned const r = (fg_r * avg_a + bg_r * (255u - avg_a)) / 255u;
			unsigned const g = (fg_g * avg_a + bg_g * (255u - avg_a)) / 255u;
			unsigned const b = (fg_b * avg_a + bg_b * (255u - avg_a)) / 255u;
			out[size_t(py) * size_t(dw) + size_t(px)] = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
}


bool Render_Tile_Pixels(int tile_id, int out_w, int out_h, std::vector<std::uint32_t> & out)
{
	if (tile_id < 0 || tile_id >= IsometricTileTypes.Count()) return false;
	IsometricTileTypeClass const * tile = IsometricTileTypes[tile_id];
	if (tile == nullptr) return false;
	IsoTileSet const * set = static_cast<IsoTileSet const *>(tile->Get_Image_Data());
	if (set == nullptr || set->Tile_Count() <= 0) return false;

	PaletteClass const & pal = IsometricTileTypeClass::Ground_Palette(tile->Is_Ground_Art_Borrowed());
	int const count = set->Tile_Count();
	int min_x = 1000000, min_y = 1000000, max_x = -1000000, max_y = -1000000;
	std::vector<int> order;
	order.reserve(size_t(count));

	for (int i = 0; i < count; ++i) {
		IsoTileRecord const * rec = set->Record(i);
		if (rec == nullptr) continue;
		int const lift = 12 * int(rec->Height);
		min_x = std::min(min_x, rec->X);
		min_y = std::min(min_y, rec->Y - lift);
		max_x = std::max(max_x, rec->X + ISO_TILE_PIXEL_W);
		max_y = std::max(max_y, rec->Y - lift + ISO_TILE_PIXEL_H - 1);
		if (rec->IsHasExtraData && rec->ExtraOffset > 0 && rec->ExtraWidth > 0 && rec->ExtraHeight > 0) {
			min_x = std::min(min_x, rec->ExtraX);
			min_y = std::min(min_y, rec->ExtraY - lift);
			max_x = std::max(max_x, rec->ExtraX + rec->ExtraWidth);
			max_y = std::max(max_y, rec->ExtraY - lift + rec->ExtraHeight);
		}
		order.push_back(i);
	}
	if (order.empty() || max_x <= min_x || max_y <= min_y) return false;
	int const sw = max_x - min_x;
	int const sh = max_y - min_y;
	if (sw > 1024 || sh > 1024) return false;

	// Draw subtiles back-to-front by screen Y so closer pieces overlap further ones properly.
	std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
		IsoTileRecord const * ra = set->Record(a);
		IsoTileRecord const * rb = set->Record(b);
		if (ra->Y != rb->Y) return ra->Y < rb->Y;
		return ra->X < rb->X;
	});

	std::vector<std::uint32_t> src(size_t(sw) * size_t(sh), 0u);
	auto put = [&](int x, int y, std::uint8_t idx) {
		if (idx == 0 || x < 0 || y < 0 || x >= sw || y >= sh) return;
		RGBClass const & c = pal[idx];
		src[size_t(y) * size_t(sw) + size_t(x)] = 0xFF000000u
			| (std::uint32_t(c.Get_Red()) << 16)
			| (std::uint32_t(c.Get_Green()) << 8)
			| std::uint32_t(c.Get_Blue());
	};

	for (int idx : order) {
		IsoTileRecord const * rec = set->Record(idx);
		int const lift = 12 * int(rec->Height);
		int const dx = rec->X - min_x;
		int const dy = rec->Y - lift - min_y;
		std::uint8_t const * px = reinterpret_cast<std::uint8_t const *>(rec + 1);
		for (int row = 0; row < 23; ++row) {
			int const half = (row <= 11) ? row : (22 - row);
			int const start = 22 - 2 * half;
			int const run = 4 + 4 * half;
			for (int k = 0; k < run; ++k) {
				put(dx + start + k, dy + row, *px++);
			}
		}
		if (rec->IsHasExtraData && rec->ExtraOffset > 0 && rec->ExtraWidth > 0 && rec->ExtraHeight > 0) {
			int const ex = rec->ExtraX - min_x;
			int const ey = rec->ExtraY - lift - min_y;
			std::uint8_t const * epx = reinterpret_cast<std::uint8_t const *>(rec) + rec->ExtraOffset;
			for (int row = 0; row < rec->ExtraHeight; ++row) {
				for (int col = 0; col < rec->ExtraWidth; ++col) {
					put(ex + col, ey + row, epx[row * rec->ExtraWidth + col]);
				}
			}
		}
	}

	Fit_Into_Card(src, sw, sh, out_w, out_h, out);
	return true;
}


bool Render_Overlay_Pixels(int overlay_id, int out_w, int out_h, std::vector<std::uint32_t> & out)
{
	if (overlay_id < 0 || overlay_id >= OverlayTypes.Count()) return false;
	OverlayTypeClass const * ov = OverlayTypes[overlay_id];
	if (ov == nullptr) return false;
	ShapeSet const * shape = static_cast<ShapeSet const *>(ov->Get_Image_Data());
	if (shape == nullptr || shape->Get_Count() <= 0) return false;

	int const max_probe = std::min(shape->Get_Count(), 16);

	// Prefer the true-color sidecar directly so partial-alpha edges composite over the card background
	// without going through a 16-bit chroma-keyed surface or the wrong palette.
	if (tc32::TcSprite const * sp = Tc32_Sprite(shape)) {
		int const tc_probe = std::min(int(sp->file.frames.size()), max_probe);
		for (int f = 0; f < tc_probe; ++f) {
			tc32::TcFrameRT const * tf = sp->GetFrameScaled(f, 2);
			if (tf == nullptr) tf = sp->GetFrame(f);
			if (tf == nullptr || !tf->present || tf->shadow || tf->w <= 0 || tf->h <= 0
				|| tf->texels.size() != size_t(tf->w) * size_t(tf->h)) {
				continue;
			}
			int min_x = tf->w, min_y = tf->h, max_x = -1, max_y = -1;
			for (int y = 0; y < tf->h; ++y) {
				tc32::TcTexel const * row = tf->texels.data() + size_t(y) * size_t(tf->w);
				for (int x = 0; x < tf->w; ++x) {
					if (row[x].a == 0) continue;
					min_x = std::min(min_x, x);
					min_y = std::min(min_y, y);
					max_x = std::max(max_x, x);
					max_y = std::max(max_y, y);
				}
			}
			if (max_x < min_x || max_y < min_y) continue;
			int const cw = max_x - min_x + 1;
			int const ch = max_y - min_y + 1;
			std::vector<std::uint32_t> cropped(size_t(cw) * size_t(ch), 0u);
			for (int y = 0; y < ch; ++y) {
				tc32::TcTexel const * src_row = tf->texels.data() + size_t(min_y + y) * size_t(tf->w);
				for (int x = 0; x < cw; ++x) {
					tc32::TcTexel const & t = src_row[min_x + x];
					if (t.a == 0) continue;
					cropped[size_t(y) * size_t(cw) + size_t(x)] = (std::uint32_t(t.a) << 24)
						| (std::uint32_t(t.r) << 16)
						| (std::uint32_t(t.g) << 8)
						| std::uint32_t(t.b);
				}
			}
			Fit_Into_Card(cropped, cw, ch, out_w, out_h, out);
			return true;
		}
	}

	// 8-bit SHP fallback decoded directly through the overlay's own ground or scheme palette (index 0 = transparent).
	bool const uses_scheme = ov->IsTiberium || ov->IsWall
		|| ov->HeapID == OVERLAY_VEINS || ov->HeapID == OVERLAY_VEINHOLE_DUMMY;
	PaletteClass const & pal = uses_scheme
		? SchemePalette
		: IsometricTileTypeClass::Ground_Palette(ov->Is_Ground_Art_Borrowed());

	for (int f = 0; f < max_probe; ++f) {
		Rect const r = shape->Get_Rect(f);
		std::uint8_t const * raw = static_cast<std::uint8_t const *>(shape->Get_Data(f));
		if (raw == nullptr || r.Width <= 0 || r.Height <= 0 || r.Width > 512 || r.Height > 512) continue;

		std::vector<std::uint8_t> indices(size_t(r.Width) * size_t(r.Height), 0u);
		if (shape->Is_RLE_Compressed(f)) {
			std::uint8_t const * row_ptr = raw;
			bool ok = true;
			for (int row = 0; row < r.Height && ok; ++row) {
				int const row_len = int(row_ptr[0]) | (int(row_ptr[1]) << 8);
				if (row_len < 2 || row_len > r.Width * 2 + 4) {
					ok = false;
					break;
				}
				std::uint8_t const * q = row_ptr + 2;
				std::uint8_t const * const end = row_ptr + row_len;
				int col = 0;
				while (q < end && col < r.Width) {
					std::uint8_t const v = *q++;
					if (v == 0) {
						if (q >= end) break;
						col += *q++;
					} else {
						indices[size_t(row) * size_t(r.Width) + size_t(col++)] = v;
					}
				}
				row_ptr = end;
			}
			if (!ok) continue;
		} else {
			std::copy(raw, raw + size_t(r.Width) * size_t(r.Height), indices.begin());
		}

		int min_x = r.Width, min_y = r.Height, max_x = -1, max_y = -1;
		for (int y = 0; y < r.Height; ++y) {
			for (int x = 0; x < r.Width; ++x) {
				if (indices[size_t(y) * size_t(r.Width) + size_t(x)] == 0) continue;
				min_x = std::min(min_x, x);
				min_y = std::min(min_y, y);
				max_x = std::max(max_x, x);
				max_y = std::max(max_y, y);
			}
		}
		if (max_x < min_x || max_y < min_y) continue;

		int const cw = max_x - min_x + 1;
		int const ch = max_y - min_y + 1;
		std::vector<std::uint32_t> cropped(size_t(cw) * size_t(ch), 0u);
		for (int y = 0; y < ch; ++y) {
			for (int x = 0; x < cw; ++x) {
				std::uint8_t const idx = indices[size_t(min_y + y) * size_t(r.Width) + size_t(min_x + x)];
				if (idx == 0) continue;
				RGBClass const & c = pal[idx];
				cropped[size_t(y) * size_t(cw) + size_t(x)] = 0xFF000000u
					| (std::uint32_t(c.Get_Red()) << 16)
					| (std::uint32_t(c.Get_Green()) << 8)
					| std::uint32_t(c.Get_Blue());
			}
		}
		Fit_Into_Card(cropped, cw, ch, out_w, out_h, out);
		return true;
	}
	return false;
}


void Draw_Card_Line(std::vector<std::uint32_t> & buf, int w, int h, float x0, float y0, float x1, float y1,
	std::uint32_t rgb, float thickness)
{
	int const min_x = std::max(0, int(std::floor(std::min(x0, x1) - thickness - 1.0f)));
	int const max_x = std::min(w - 1, int(std::ceil(std::max(x0, x1) + thickness + 1.0f)));
	int const min_y = std::max(0, int(std::floor(std::min(y0, y1) - thickness - 1.0f)));
	int const max_y = std::min(h - 1, int(std::ceil(std::max(y0, y1) + thickness + 1.0f)));
	float const dx = x1 - x0, dy = y1 - y0;
	float const len2 = dx * dx + dy * dy;
	float const r0 = float((rgb >> 16) & 0xFFu);
	float const g0 = float((rgb >> 8) & 0xFFu);
	float const b0 = float(rgb & 0xFFu);

	for (int y = min_y; y <= max_y; ++y) {
		for (int x = min_x; x <= max_x; ++x) {
			float const px = float(x) + 0.5f, py = float(y) + 0.5f;
			float const t = len2 > 1e-4f ? std::clamp(((px - x0) * dx + (py - y0) * dy) / len2, 0.0f, 1.0f) : 0.0f;
			float const dist = std::hypot(px - (x0 + dx * t), py - (y0 + dy * t));
			float const cov = std::clamp(thickness + 0.5f - dist, 0.0f, 1.0f);
			if (cov <= 0.0f) continue;
			std::uint32_t & dst = buf[size_t(y) * size_t(w) + size_t(x)];
			float const dr = float((dst >> 16) & 0xFFu);
			float const dg = float((dst >> 8) & 0xFFu);
			float const db = float(dst & 0xFFu);
			unsigned const r = unsigned(std::clamp(r0 * cov + dr * (1.0f - cov), 0.0f, 255.0f));
			unsigned const g = unsigned(std::clamp(g0 * cov + dg * (1.0f - cov), 0.0f, 255.0f));
			unsigned const b = unsigned(std::clamp(b0 * cov + db * (1.0f - cov), 0.0f, 255.0f));
			dst = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
}


void Draw_Card_Diamond(std::vector<std::uint32_t> & buf, int w, int h, float cx, float cy, float rx, float ry,
	std::uint32_t rgb, float thickness)
{
	Draw_Card_Line(buf, w, h, cx, cy - ry, cx + rx, cy, rgb, thickness);
	Draw_Card_Line(buf, w, h, cx + rx, cy, cx, cy + ry, rgb, thickness);
	Draw_Card_Line(buf, w, h, cx, cy + ry, cx - rx, cy, rgb, thickness);
	Draw_Card_Line(buf, w, h, cx - rx, cy, cx, cy - ry, rgb, thickness);
}


bool Render_Action_Pixels(CardInfo const & card, int w, int h, std::vector<std::uint32_t> & out)
{
	out.assign(size_t(w) * size_t(h), 0xFF0E1215u);
	float const cx = w * 0.5f;
	float const cy = h * 0.5f;
	float const u = std::min(float(w) / 128.0f, float(h) / 96.0f);
	constexpr std::uint32_t INK = 0xD8E0DFu;
	constexpr std::uint32_t ACCENT = 0x8ED8A8u;

	if (card.Kind == CardKind::HEIGHT) {
		LandBrush::HeightOp const op = Height_Op_Of(card.ChoiceId);
		if (op == LandBrush::HeightOp::RAISE) {
			Draw_Card_Diamond(out, w, h, cx, cy + 14.0f * u, 36.0f * u, 18.0f * u, INK, 1.8f * u);
			Draw_Card_Diamond(out, w, h, cx, cy - 8.0f * u, 36.0f * u, 18.0f * u, ACCENT, 2.2f * u);
			Draw_Card_Line(out, w, h, cx, cy + 6.0f * u, cx, cy - 30.0f * u, ACCENT, 2.4f * u);
			Draw_Card_Line(out, w, h, cx - 10.0f * u, cy - 19.0f * u, cx, cy - 30.0f * u, ACCENT, 2.4f * u);
			Draw_Card_Line(out, w, h, cx + 10.0f * u, cy - 19.0f * u, cx, cy - 30.0f * u, ACCENT, 2.4f * u);
		} else if (op == LandBrush::HeightOp::LOWER) {
			Draw_Card_Diamond(out, w, h, cx, cy - 14.0f * u, 36.0f * u, 18.0f * u, INK, 1.8f * u);
			Draw_Card_Diamond(out, w, h, cx, cy + 8.0f * u, 36.0f * u, 18.0f * u, ACCENT, 2.2f * u);
			Draw_Card_Line(out, w, h, cx, cy - 6.0f * u, cx, cy + 30.0f * u, ACCENT, 2.4f * u);
			Draw_Card_Line(out, w, h, cx - 10.0f * u, cy + 19.0f * u, cx, cy + 30.0f * u, ACCENT, 2.4f * u);
			Draw_Card_Line(out, w, h, cx + 10.0f * u, cy + 19.0f * u, cx, cy + 30.0f * u, ACCENT, 2.4f * u);
		} else {
			Draw_Card_Diamond(out, w, h, cx, cy, 38.0f * u, 19.0f * u, ACCENT, 2.2f * u);
			Draw_Card_Line(out, w, h, cx - 28.0f * u, cy, cx + 28.0f * u, cy, INK, 2.2f * u);
			Draw_Card_Line(out, w, h, cx, cy - 28.0f * u, cx, cy - 10.0f * u, INK, 2.0f * u);
			Draw_Card_Line(out, w, h, cx - 7.0f * u, cy - 17.0f * u, cx, cy - 10.0f * u, INK, 2.0f * u);
			Draw_Card_Line(out, w, h, cx + 7.0f * u, cy - 17.0f * u, cx, cy - 10.0f * u, INK, 2.0f * u);
			Draw_Card_Line(out, w, h, cx, cy + 28.0f * u, cx, cy + 10.0f * u, INK, 2.0f * u);
			Draw_Card_Line(out, w, h, cx - 7.0f * u, cy + 17.0f * u, cx, cy + 10.0f * u, INK, 2.0f * u);
			Draw_Card_Line(out, w, h, cx + 7.0f * u, cy + 17.0f * u, cx, cy + 10.0f * u, INK, 2.0f * u);
		}
		return true;
	}
	if (card.Kind == CardKind::TUNNEL_CONNECT) {
		if (card.Tile >= 0) {
			Render_Tile_Pixels(card.Tile, w, h, out);
		}
		// Subtle underground route line across the card connecting two endpoints.
		Draw_Card_Line(out, w, h, cx - 34.0f * u, cy + 16.0f * u, cx + 34.0f * u, cy - 16.0f * u, ACCENT, 2.2f * u);
		Draw_Card_Diamond(out, w, h, cx - 34.0f * u, cy + 16.0f * u, 9.0f * u, 5.0f * u, INK, 1.8f * u);
		Draw_Card_Diamond(out, w, h, cx + 34.0f * u, cy - 16.0f * u, 9.0f * u, 5.0f * u, INK, 1.8f * u);
		return true;
	}
	if (card.Kind == CardKind::COPY_AREA) {
		Draw_Card_Diamond(out, w, h, cx - 10.0f * u, cy + 6.0f * u, 30.0f * u, 16.0f * u, INK, 2.0f * u);
		Draw_Card_Diamond(out, w, h, cx + 10.0f * u, cy - 6.0f * u, 30.0f * u, 16.0f * u, ACCENT, 2.0f * u);
		return true;
	}
	if (card.Kind == CardKind::PASTE_AREA) {
		Draw_Card_Diamond(out, w, h, cx, cy + 8.0f * u, 34.0f * u, 18.0f * u, ACCENT, 2.2f * u);
		Draw_Card_Line(out, w, h, cx, cy - 26.0f * u, cx, cy + 2.0f * u, INK, 2.2f * u);
		Draw_Card_Line(out, w, h, cx - 9.0f * u, cy - 8.0f * u, cx, cy + 2.0f * u, INK, 2.2f * u);
		Draw_Card_Line(out, w, h, cx + 9.0f * u, cy - 8.0f * u, cx, cy + 2.0f * u, INK, 2.2f * u);
		return true;
	}
	if (card.Kind == CardKind::MAP_SIZE) {
		Draw_Card_Diamond(out, w, h, cx, cy, 24.0f * u, 13.0f * u, INK, 1.8f * u);
		Draw_Card_Diamond(out, w, h, cx, cy, 42.0f * u, 23.0f * u, ACCENT, 2.0f * u);
		return true;
	}
	return false;
}

} // namespace


void Reset_Session()
{
	G = GroundState{};
}


void On_Restarted()
{
	Clear_Drag_State();
	G.Way.clear();
	G.Anchor.reset();
	G.CopyCornerA.reset();
	G.PendingKey = 0;
	G.CardTheater = THEATER_NONE;
	G.CardKindBuilt = -1;
	G.KindCacheTheater = THEATER_NONE;
	Invalidate_Land();
}


void Clear_Tool()
{
	if (G.Dragging) Cancel_Drag();
	G.ActiveMode = ModeKind::NONE;
	G.ChoiceId = -1;
	G.ChoiceName.clear();
	G.ActiveCard = {};
	G.Way.clear();
	G.Anchor.reset();
	G.CopyCornerA.reset();
	G.PendingKey = 0;
	Invalidate_Hover();
}


bool Tool_Active()
{
	return G.ActiveMode != ModeKind::NONE;
}


int Kind_Count()
{
	return int(GroundKind::COUNT);
}


char const * Kind_Label(int index)
{
	return (index >= 0 && index < int(GroundKind::COUNT)) ? KIND_LABELS[index] : "";
}


char const * Kind_Title(int index)
{
	return (index >= 0 && index < int(GroundKind::COUNT)) ? KIND_TITLES[index] : "";
}


int Active_Kind()
{
	return G.Kind;
}


void Select_Kind(int index)
{
	if (index < 0 || index >= int(GroundKind::COUNT)) return;
	if (G.Kind == index) return;
	G.Kind = index;
	G.Page = 0;
	G.CardKindBuilt = -1;
	Ensure_Cards();
}


void Fit(int places)
{
	G.Places = std::max(1, places);
	if (G.CardKindBuilt >= 0) {
		G.Page = std::clamp(G.Page, 0, Pages() - 1);
	}
}


int Page()
{
	return G.Page;
}


int Pages()
{
	Ensure_Cards();
	return std::max(1, (int(G.Cards.size()) + G.Places - 1) / std::max(1, G.Places));
}


void Turn_Page(int delta)
{
	G.Page = std::clamp(G.Page + delta, 0, Pages() - 1);
}


namespace {

std::string Short_Card_Label(std::string const & name)
{
	static constexpr std::pair<char const *, char const *> SHORT_NAMES[] = {
		{"Two-lane concrete bridge", "2-lane concrete"},
		{"One-lane truss bridge", "1-lane truss"},
		{"Two-track rail bridge", "2-track rail"},
		{"One-track rail bridge", "1-track rail"},
		{"Suspension bridge", "Suspension"},
		{"Low bridge (3 lanes)", "Low bridge (3)"},
		{"Low bridge (2 lanes)", "Low bridge (2)"},
		{"Low bridge (1 lane)", "Low bridge (1)"},
		{"Stone creek bridge", "Stone creek"},
		{"Wide creek bridge", "Wide creek"},
		{"Wooden creek bridge", "Wooden creek"},
		{"Footpath creek bridge", "Stone footpath"},
		{"Wooden footpath bridge", "Wood footpath"},
		{"Low elevated railway", "Low elev. rail"},
		{"High elevated railway", "High elev. rail"},
		{"Concrete road tunnel", "Concrete road"},
		{"Stone rail tunnel", "Stone rail"},
		{"Arch rail tunnel (high)", "Arch rail high"},
		{"Blast rail tunnel (high)", "Blast rail high"},
		{"Rock rail tunnel (high)", "Rock rail high"},
		{"Arch rail tunnel (low)", "Arch rail low"},
		{"Blast rail tunnel (low)", "Blast rail low"},
		{"Rock rail tunnel (low)", "Rock rail low"},
		{"Shinkansen rail tunnel (high)", "Fast rail high"},
		{"Box rail tunnel (low)", "Box rail low"},
	};
	for (auto const & [full, brief] : SHORT_NAMES) {
		if (name == full) return brief;
	}
	return name;
}

} // namespace


bool Card_At(int place, bool can_edit, CardInfo & out, bool full_name)
{
	Ensure_Cards();
	int const idx = G.Page * G.Places + place;
	if (place < 0 || idx < 0 || idx >= int(G.Cards.size())) return false;
	out = G.Cards[size_t(idx)];
	if (!full_name) out.Name = Short_Card_Label(out.Name);
	out.Active = Is_Card_Active(out);
	out.Enabled = can_edit && (out.Kind != CardKind::PASTE_AREA || !G.Clipboard.Empty());
	return true;
}


void Cards_For_Kind(int kind, std::vector<CardInfo> & out)
{
	out = Cached_Kind_Cards(kind);
}


std::string Card_Internal_Id(CardInfo const & card)
{
	std::string out;
	if (card.Tile >= 0 && card.Tile < IsometricTileTypes.Count() && IsometricTileTypes[card.Tile] != nullptr
		&& IsometricTileTypes[card.Tile]->Filename != nullptr) {
		out = IsometricTileTypes[card.Tile]->Filename;
	} else if (card.Overlay >= 0 && card.Overlay < OverlayTypes.Count() && OverlayTypes[card.Overlay] != nullptr
		&& OverlayTypes[card.Overlay]->Name() != nullptr) {
		out = OverlayTypes[card.Overlay]->Name();
	}
	char const * tag = nullptr;
	switch (card.Kind) {
	case CardKind::TILE_GROUND:
	case CardKind::TILE_SET: tag = "Tiles"; break;
	case CardKind::HEIGHT: tag = "Height"; break;
	case CardKind::CLIFF: tag = "Cliff"; break;
	case CardKind::SHORE: tag = "Shore"; break;
	case CardKind::ROAD: tag = "Road"; break;
	case CardKind::RAMP: tag = "Ramp"; break;
	case CardKind::BRIDGE: tag = "Bridge"; break;
	case CardKind::TUNNEL_MOUTH:
	case CardKind::TUNNEL_CONNECT: tag = "Tunnel"; break;
	default: break;
	}
	if (tag != nullptr) {
		if (!out.empty()) out.push_back(' ');
		out.append(tag);
	}
	return out;
}


std::string Card_Short_Name(std::string const & full_name)
{
	return Short_Card_Label(full_name);
}


bool Card_Is_Active(CardInfo const & card)
{
	return Is_Card_Active(card);
}


bool Card_Is_Enabled(CardInfo const & card, bool can_edit)
{
	return can_edit && (card.Kind != CardKind::PASTE_AREA || !G.Clipboard.Empty());
}


bool Card_Tip_For(CardInfo const & card, bool can_edit, char const * blocked_reason, std::string & title, std::string & body)
{
	title = card.Name;
	if (!can_edit && blocked_reason != nullptr && blocked_reason[0] != '\0') {
		body = blocked_reason;
		return true;
	}
	switch (card.Kind) {
	case CardKind::TILE_GROUND:
		body = card.Drives
			? "Click and drag to paint ground. [ and ] change brush size. F toggles Fill."
			: "Vehicles cannot use this. Click and drag to paint. [ and ] change brush size. F toggles Fill.";
		break;
	case CardKind::TILE_SET:
		body = card.PieceCount > 1
			? "Click to place this tile piece. Tab cycles through the pieces in the set."
			: "Click to place this tile piece.";
		break;
	case CardKind::HEIGHT: {
		LandBrush::HeightOp const op = Height_Op_Of(card.ChoiceId);
		if (op == LandBrush::HeightOp::RAISE) {
			body = "Click and drag to raise ground by one level with smooth slopes. [ and ] change brush size.";
		} else if (op == LandBrush::HeightOp::LOWER) {
			body = "Click and drag to lower ground by one level with smooth slopes. [ and ] change brush size.";
		} else {
			body = "Click to sample a height, then drag to level ground to it. [ and ] change brush size.";
		}
		break;
	}
	case CardKind::CLIFF:
		body = "Click points along the cliff, double-click or Enter to place, or click the first point for a plateau. Tab flips high side, F toggles fill, R cycles style.";
		break;
	case CardKind::SHORE:
		body = "Click points along the shore, double-click or Enter to place, or click the first point for a lake. Tab flips water side, F toggles fill, R cycles style.";
		break;
	case CardKind::ROAD:
		body = card.Drives
			? "Click points along the road. Double-click or Enter to lay."
			: "Vehicles cannot use this. Click points along the path. Double-click or Enter to lay.";
		break;
	case CardKind::RAMP:
		body = card.Drives
			? "Click a cliff or slope edge. Tab turns through forms."
			: "Vehicles cannot use this. Click a cliff or slope edge. Tab turns through forms.";
		break;
	case CardKind::BRIDGE:
		body = card.Drives
			? "Click the two banks in a straight line. H toggles repair huts."
			: "Vehicles cannot use this. Click the two ends in a straight line.";
		break;
	case CardKind::TUNNEL_MOUTH:
		body = card.Drives
			? "Click a straight cliff face to place a tunnel mouth."
			: "Vehicles cannot use this. Click a straight cliff face to place a tunnel mouth.";
		break;
	case CardKind::TUNNEL_CONNECT:
		body = "Click one mouth, optional bends, then double-click or press Enter on the other mouth.";
		break;
	case CardKind::COPY_AREA:
		body = "Click two corners to copy ground, overlays and map objects.";
		break;
	case CardKind::PASTE_AREA:
		body = G.Clipboard.Empty()
			? "Copy an area first."
			: "Click to stamp the copied area. PgUp and PgDn change height.";
		break;
	case CardKind::MAP_SIZE:
		body = "Add or cut columns and rows on any side, or set the visible border.";
		break;
	default:
		body.clear();
		break;
	}
	return true;
}


bool Card_Tip(int place, bool can_edit, char const * blocked_reason, std::string & title, std::string & body)
{
	CardInfo card;
	if (!Card_At(place, can_edit, card, true)) return false;
	return Card_Tip_For(card, can_edit, blocked_reason, title, body);
}


bool Is_Copy_Active()
{
	return G.ActiveMode == ModeKind::COPY_AREA || G.ActiveMode == ModeKind::PASTE_AREA;
}


bool Is_Remove_Active()
{
	return G.ActiveMode == ModeKind::REMOVE;
}


bool Has_Clipboard()
{
	return !G.Clipboard.Empty();
}


bool Render_Card_Art(CardInfo const & card, int width, int height, std::vector<std::uint32_t> & out_argb)
{
	if (width <= 0 || height <= 0) return false;
	if (card.Kind == CardKind::HEIGHT || card.Kind == CardKind::TUNNEL_CONNECT || card.Kind == CardKind::COPY_AREA
		|| card.Kind == CardKind::PASTE_AREA || card.Kind == CardKind::MAP_SIZE) {
		return Render_Action_Pixels(card, width, height, out_argb);
	}
	if (card.Tile >= 0 && Render_Tile_Pixels(card.Tile, width, height, out_argb)) return true;
	if (card.Overlay >= 0 && Render_Overlay_Pixels(card.Overlay, width, height, out_argb)) return true;
	out_argb.assign(size_t(width) * size_t(height), 0xFF0E1215u);
	return true;
}


namespace {

Outcome Activate_Card(CardInfo const & card, std::string & out_msg)
{
	if (card.Kind == CardKind::MAP_SIZE) {
		Clear_Tool();
		return Outcome::OPEN_MAP_SIZE;
	}
	if (card.Kind == CardKind::PASTE_AREA) {
		return Start_Paste(out_msg);
	}
	if (card.Kind == CardKind::COPY_AREA) {
		Clear_Tool();
		G.ActiveMode = ModeKind::COPY_AREA;
		G.ActiveCard = card;
		G.ActiveCard.Active = true;
		out_msg.clear();
		return Outcome::OK;
	}

	Clear_Tool();
	G.ChoiceId = card.ChoiceId;
	G.ChoiceName = card.Name;
	G.ActiveCard = card;
	G.ActiveCard.Active = true;
	G.RampVariant = 0;
	G.TileFill = false;
	G.TileVariant = 0;
	G.TilePieceCount = std::max(1, card.PieceCount);
	G.CliffOpts = {};
	G.ShoreOpts = {};
	switch (card.Kind) {
	case CardKind::TILE_GROUND: G.ActiveMode = ModeKind::TILE_GROUND; break;
	case CardKind::TILE_SET: G.ActiveMode = ModeKind::TILE_SET; break;
	case CardKind::HEIGHT: G.ActiveMode = ModeKind::HEIGHT; break;
	case CardKind::CLIFF: G.ActiveMode = ModeKind::CLIFF; break;
	case CardKind::SHORE: G.ActiveMode = ModeKind::SHORE; break;
	case CardKind::ROAD: G.ActiveMode = ModeKind::ROAD; break;
	case CardKind::RAMP: G.ActiveMode = ModeKind::RAMP; break;
	case CardKind::BRIDGE: G.ActiveMode = ModeKind::BRIDGE; break;
	case CardKind::TUNNEL_MOUTH: G.ActiveMode = ModeKind::TUNNEL_MOUTH; break;
	case CardKind::TUNNEL_CONNECT: G.ActiveMode = ModeKind::TUNNEL_CONNECT; break;
	default: break;
	}
	Ensure_Land();
	out_msg.clear();
	return Outcome::OK;
}

} // namespace


Outcome Click_Card(int place, std::string & out_msg)
{
	Ensure_Cards();
	int const idx = G.Page * G.Places + place;
	if (place < 0 || idx < 0 || idx >= int(G.Cards.size())) return Outcome::NONE;
	return Activate_Card(G.Cards[size_t(idx)], out_msg);
}


Outcome Pick_Card(int kind, CardInfo const & card, std::string & out_msg)
{
	if (kind >= 0 && kind < int(GroundKind::COUNT)) {
		Select_Kind(kind);
	}
	return Activate_Card(card, out_msg);
}


Outcome Start_Copy(std::string & out_msg)
{
	if (G.ActiveMode == ModeKind::COPY_AREA || G.ActiveMode == ModeKind::PASTE_AREA) {
		Clear_Tool();
		return Outcome::NONE;
	}
	Clear_Tool();
	G.ActiveMode = ModeKind::COPY_AREA;
	G.ActiveCard = {CardKind::COPY_AREA, -1, "Copy area", -1, -1, true, true, true, 1};
	Ensure_Land();
	out_msg.clear();
	return Outcome::OK;
}


Outcome Start_Paste(std::string & out_msg)
{
	if (G.Clipboard.Empty()) {
		out_msg = "Copy an area first.";
		return Outcome::REFUSED;
	}
	Clear_Tool();
	G.ActiveMode = ModeKind::PASTE_AREA;
	G.ActiveCard = {CardKind::PASTE_AREA, -1, "Paste area", -1, -1, true, true, true, 1};
	Ensure_Land();
	out_msg.clear();
	return Outcome::OK;
}


Outcome Start_Remove(std::string & out_msg)
{
	if (G.ActiveMode == ModeKind::REMOVE) {
		Clear_Tool();
		return Outcome::NONE;
	}
	Clear_Tool();
	G.ActiveMode = ModeKind::REMOVE;
	G.ActiveCard = {CardKind::NONE, -1, "Remove", -1, -1, true, true, true, 1};
	Ensure_Land();
	out_msg.clear();
	return Outcome::OK;
}


Outcome Undo(std::string & out_msg)
{
	return Sync_After_Undo_Redo(true, out_msg);
}


Outcome Redo(std::string & out_msg)
{
	return Sync_After_Undo_Redo(false, out_msg);
}


Outcome Click_Map(Cell const & cell, std::string & out_msg)
{
	if (G.ActiveMode == ModeKind::NONE) return Outcome::NONE;
	if (Supports_Drag()) {
		Outcome const start = Begin_Drag(cell, out_msg);
		if (start != Outcome::OK) return start;
		return End_Drag(out_msg);
	}
	if (!Ensure_Land()) {
		out_msg = "The map ground could not be read.";
		return Outcome::REFUSED;
	}
	MapLand::Place const at{cell.X, cell.Y};
	LandPlan::Book const & book = LandPlan::Game_Book();
	LandBrush::Book const & bbook = LandBrush::Game_Brush_Book();

	switch (G.ActiveMode) {
	case ModeKind::TILE_GROUND: {
		LandPlan::Plan const plan = LandBrush::Tile_Fill(G.Land, book, bbook, G.ChoiceId, at, G.Standing);
		return Commit_Plan("Fill " + G.ChoiceName, plan, out_msg);
	}

	case ModeKind::TILE_SET: {
		LandPlan::Plan const plan = LandBrush::Tile_Stamp(G.Land, book, bbook, G.ChoiceId, at, 1, G.TileVariant, G.Standing);
		return Commit_Plan("Place " + G.ChoiceName, plan, out_msg);
	}

	case ModeKind::CLIFF:
	case ModeKind::SHORE: {
		if (!G.Land.In_Bounds(at.X, at.Y)) {
			out_msg = "Stay inside the map.";
			return Outcome::REFUSED;
		}
		if (!G.Way.empty() && G.Way.back() == at) {
			return Commit_Way(out_msg);
		}
		if (G.Way.size() >= 3 && G.Way.front() == at) {
			G.Way.push_back(at);
			Outcome const res = Commit_Way(out_msg);
			if (res != Outcome::OK) {
				if (!G.Way.empty()) G.Way.pop_back();
				Invalidate_Hover();
			}
			return res;
		}
		G.Way.push_back(at);
		Invalidate_Hover();
		out_msg.clear();
		return Outcome::OK;
	}

	case ModeKind::RAMP: {
		LandPlan::Plan const plan = LandPlan::Ramp(G.Land, book, G.ChoiceId, at, G.RampVariant, G.Standing);
		return Commit_Plan("Place " + G.ChoiceName, plan, out_msg);
	}

	case ModeKind::ROAD: {
		if (!G.Land.In_Bounds(at.X, at.Y)) {
			out_msg = "That lies outside the map.";
			return Outcome::REFUSED;
		}
		if (!G.Way.empty() && G.Way.back() == at) {
			return Commit_Way(out_msg);
		}
		G.Way.push_back(at);
		Invalidate_Hover();
		out_msg.clear();
		return Outcome::OK;
	}

	case ModeKind::BRIDGE: {
		if (!G.Land.In_Bounds(at.X, at.Y)) {
			out_msg = "Stay inside the map.";
			return Outcome::REFUSED;
		}
		if (!G.Anchor) {
			G.Anchor = at;
			Invalidate_Hover();
			out_msg.clear();
			return Outcome::OK;
		}
		LandPlan::Plan const plan = LandPlan::Bridge(G.Land, book, G.ChoiceId, *G.Anchor, at, G.BridgeHuts, G.Standing);
		Outcome const res = Commit_Plan("Place " + G.ChoiceName, plan, out_msg);
		if (res == Outcome::OK) G.Anchor.reset();
		return res;
	}

	case ModeKind::TUNNEL_MOUTH: {
		LandPlan::Plan const plan = LandPlan::Tunnel_Mouth(G.Land, book, G.ChoiceId, at, G.Standing);
		return Commit_Plan("Place " + G.ChoiceName, plan, out_msg);
	}

	case ModeKind::TUNNEL_CONNECT: {
		if (!G.Land.In_Bounds(at.X, at.Y)) {
			out_msg = "Stay inside the map.";
			return Outcome::REFUSED;
		}
		if (G.Way.empty()) {
			LandPlan::Plan const probe = LandPlan::Tunnel(G.Land, book, {at, at}, G.TunnelOneWay, G.Standing);
			if (probe.Why == "Start the tunnel on a tunnel mouth.") {
				out_msg = probe.Why;
				return Outcome::REFUSED;
			}
			G.Way.push_back(at);
			Invalidate_Hover();
			out_msg.clear();
			return Outcome::OK;
		}
		if (G.Way.size() >= 2 && G.Way.back() == at) {
			return Commit_Way(out_msg);
		}
		if (G.Way.back() == at) {
			out_msg = "Click the exit tunnel mouth.";
			return Outcome::REFUSED;
		}
		G.Way.push_back(at);
		Invalidate_Hover();
		out_msg.clear();
		return Outcome::OK;
	}

	case ModeKind::REMOVE: {
		LandPlan::Plan const plan = Plan_Remove_At(at);
		return Commit_Plan("Remove ground piece", plan, out_msg);
	}

	case ModeKind::COPY_AREA: {
		if (!G.Land.In_Bounds(at.X, at.Y)) {
			out_msg = "Stay inside the map.";
			return Outcome::REFUSED;
		}
		if (!G.CopyCornerA) {
			G.CopyCornerA = at;
			Invalidate_Hover();
			out_msg.clear();
			return Outcome::OK;
		}
		Capture_Area(*G.CopyCornerA, at);
		G.CopyCornerA.reset();
		if (G.Clipboard.Empty()) {
			out_msg = "Nothing to copy here.";
			return Outcome::REFUSED;
		}
		G.ActiveMode = ModeKind::PASTE_AREA;
		G.ActiveCard = {CardKind::PASTE_AREA, -1, "Paste area", -1, -1, true, true, true, 1};
		Invalidate_Hover();
		out_msg.clear();
		return Outcome::OK;
	}

	case ModeKind::PASTE_AREA:
		return Commit_Paste(at, out_msg);

	default:
		return Outcome::NONE;
	}
}


bool Supports_Drag()
{
	return (G.ActiveMode == ModeKind::TILE_GROUND && !G.TileFill) || G.ActiveMode == ModeKind::HEIGHT;
}


bool Is_Dragging()
{
	return G.Dragging;
}


namespace {

void Apply_Height_Stroke_Plan(LandPlan::Plan const & plan)
{
	std::vector<MapLand::CellEdit> next_edits;
	next_edits.reserve(plan.Cells.Edits.size());
	std::unordered_map<std::uint64_t, std::size_t> next_index;
	next_index.reserve(plan.Cells.Edits.size() * 2 + 1);
	for (MapLand::CellEdit const & e : plan.Cells.Edits) {
		if (!G.StrokeStartLand.In_Bounds(e.X, e.Y)) continue;
		std::uint64_t const key = Pack_Place(e.X, e.Y);
		auto const it = next_index.find(key);
		if (it != next_index.end()) {
			next_edits[it->second].After = e.After;
		} else {
			MapLand::Cell const * start_cell = G.StrokeStartLand.Get(e.X, e.Y);
			MapLand::Cell const before = start_cell ? *start_cell : e.Before;
			next_index.emplace(key, next_edits.size());
			next_edits.push_back({e.X, e.Y, before, e.After});
		}
	}

	MapLand::Change move_delta;
	move_delta.Edits.reserve(next_edits.size() + G.StrokeChange.Edits.size());

	for (MapLand::CellEdit const & prev : G.StrokeChange.Edits) {
		std::uint64_t const key = Pack_Place(prev.X, prev.Y);
		if (next_index.find(key) != next_index.end()) continue;
		MapLand::Cell const * cur = G.StrokeWorkingLand.Get(prev.X, prev.Y);
		MapLand::Cell const * orig = G.StrokeStartLand.Get(prev.X, prev.Y);
		if (cur != nullptr && orig != nullptr && *cur != *orig) {
			move_delta.Edits.push_back({prev.X, prev.Y, *cur, *orig});
			G.StrokeWorkingLand.Set(prev.X, prev.Y, *orig);
		}
	}

	MapLand::Change compact;
	compact.Edits.reserve(next_edits.size());
	G.StrokeEditIndex.clear();
	G.StrokeEditIndex.reserve(next_edits.size() * 2 + 1);
	for (MapLand::CellEdit const & ne : next_edits) {
		MapLand::Cell const * cur = G.StrokeWorkingLand.Get(ne.X, ne.Y);
		if (cur != nullptr && *cur != ne.After) {
			move_delta.Edits.push_back({ne.X, ne.Y, *cur, ne.After});
			G.StrokeWorkingLand.Set(ne.X, ne.Y, ne.After);
		}
		if (ne.Before != ne.After) {
			G.StrokeEditIndex.emplace(Pack_Place(ne.X, ne.Y), compact.Edits.size());
			compact.Edits.push_back(ne);
		}
	}
	G.StrokeChange = std::move(compact);

	if (!move_delta.Empty()) {
		MapLive::Show(move_delta, true);
	}
}

} // namespace


Outcome Begin_Drag(Cell const & cell, std::string & out_msg)
{
	if (G.Dragging) Cancel_Drag();
	if (!Supports_Drag()) return Outcome::NONE;
	if (!Ensure_Land()) {
		out_msg = "The map ground could not be read.";
		return Outcome::REFUSED;
	}

	MapLand::Place const at{cell.X, cell.Y};
	if (!G.Land.In_Bounds(at.X, at.Y)) {
		out_msg = "Stay inside the map.";
		return Outcome::REFUSED;
	}

	LandPlan::Book const & book = LandPlan::Game_Book();
	LandBrush::Book const & bbook = LandBrush::Game_Brush_Book();

	G.Dragging = true;
	G.DragMode = G.ActiveMode;
	G.DragChoiceId = G.ChoiceId;
	G.DragBrushSize = Current_Brush_Size();
	G.DragStartCell = at;
	G.DragLastCell = at;
	G.DragWarning.clear();
	G.StrokeStartLand = G.Land;
	G.StrokeWorkingLand = G.Land;
	G.StrokeChange = {};
	G.StrokeEditIndex.clear();
	G.StrokeCells.clear();
	G.StrokeCellSet.clear();

	if (G.DragMode == ModeKind::TILE_GROUND) {
		G.DragLabel = "Paint " + G.ChoiceName;
		LandPlan::Plan const plan = LandBrush::Tile_Stamp(G.StrokeWorkingLand, book, bbook, G.DragChoiceId, at, G.DragBrushSize, 0, G.Standing);
		if (!plan.Can()) {
			Clear_Drag_State();
			out_msg = plan.Why.empty() ? "Cannot paint here." : plan.Why;
			return Outcome::REFUSED;
		}
		MapLand::Change delta;
		delta.Edits.reserve(plan.Cells.Edits.size());
		for (MapLand::CellEdit const & e : plan.Cells.Edits) {
			if (!G.StrokeWorkingLand.In_Bounds(e.X, e.Y)) continue;
			MapLand::Cell const * cur = G.StrokeWorkingLand.Get(e.X, e.Y);
			if (cur != nullptr && *cur != e.After) {
				delta.Edits.push_back({e.X, e.Y, *cur, e.After});
				G.StrokeWorkingLand.Set(e.X, e.Y, e.After);
			}
		}
		Accumulate_Stroke_Delta(delta);
		if (!delta.Empty()) {
			MapLive::Show(delta, true);
		}
	} else if (G.DragMode == ModeKind::HEIGHT) {
		LandBrush::HeightOp const op = Height_Op_Of(G.DragChoiceId);
		G.DragLabel = (op == LandBrush::HeightOp::RAISE) ? "Raise ground"
			: (op == LandBrush::HeightOp::LOWER) ? "Lower ground" : "Flatten ground";
		MapLand::Cell const * start_cell = G.StrokeStartLand.Get(at.X, at.Y);
		G.StrokeTargetHeight = start_cell ? int(start_cell->Height) : 0;

		std::vector<MapLand::Place> const cells = LandBrush::Brush_Cells(G.StrokeStartLand, at, G.DragBrushSize);
		G.StrokeCells.reserve(cells.size() * 4);
		for (MapLand::Place const & p : cells) {
			if (G.StrokeCellSet.insert(Pack_Place(p.X, p.Y)).second) {
				G.StrokeCells.push_back(p);
			}
		}
		LandPlan::Plan const plan = LandBrush::Height(G.StrokeStartLand, book, bbook, op, G.StrokeCells, G.StrokeTargetHeight, G.Standing);
		if (!plan.Can()) {
			Clear_Drag_State();
			out_msg = plan.Why.empty() ? "Cannot change height here." : plan.Why;
			return Outcome::REFUSED;
		}
		Apply_Height_Stroke_Plan(plan);
	}

	Invalidate_Hover();
	out_msg.clear();
	return Outcome::OK;
}


Outcome Drag_Move(Cell const & cell, std::string & out_msg)
{
	out_msg.clear();
	if (!G.Dragging) return Outcome::NONE;
	MapLand::Place const at{cell.X, cell.Y};
	if (at == G.DragLastCell) return Outcome::NONE;

	std::vector<MapLand::Place> const steps = Line_Cells(G.DragLastCell, at, 24);
	G.DragLastCell = at;

	LandPlan::Book const & book = LandPlan::Game_Book();
	LandBrush::Book const & bbook = LandBrush::Game_Brush_Book();

	if (G.DragMode == ModeKind::TILE_GROUND) {
		MapLand::Change move_delta;
		std::unordered_map<std::uint64_t, std::size_t> move_index;
		for (MapLand::Place const & step : steps) {
			if (!G.StrokeWorkingLand.In_Bounds(step.X, step.Y)) continue;
			LandPlan::Plan const plan = LandBrush::Tile_Stamp(G.StrokeWorkingLand, book, bbook, G.DragChoiceId, step, G.DragBrushSize, 0, G.Standing);
			if (!plan.Can()) {
				G.DragWarning = plan.Why;
				continue;
			}
			G.DragWarning.clear();
			for (MapLand::CellEdit const & e : plan.Cells.Edits) {
				if (!G.StrokeWorkingLand.In_Bounds(e.X, e.Y)) continue;
				MapLand::Cell const * cur = G.StrokeWorkingLand.Get(e.X, e.Y);
				if (cur == nullptr || *cur == e.After) continue;
				MapLand::Cell const before = *cur;
				G.StrokeWorkingLand.Set(e.X, e.Y, e.After);
				std::uint64_t const key = Pack_Place(e.X, e.Y);
				auto const it = move_index.find(key);
				if (it != move_index.end()) {
					move_delta.Edits[it->second].After = e.After;
				} else {
					move_index.emplace(key, move_delta.Edits.size());
					move_delta.Edits.push_back({e.X, e.Y, before, e.After});
				}
			}
		}
		if (!move_delta.Empty()) {
			Accumulate_Stroke_Delta(move_delta);
			MapLive::Show(move_delta, true);
		}
		return Outcome::NONE;
	}

	if (G.DragMode == ModeKind::HEIGHT) {
		std::vector<MapLand::Place> added;
		std::unordered_set<std::uint64_t> added_keys;
		for (MapLand::Place const & step : steps) {
			for (MapLand::Place const & p : LandBrush::Brush_Cells(G.StrokeStartLand, step, G.DragBrushSize)) {
				std::uint64_t const key = Pack_Place(p.X, p.Y);
				if (G.StrokeCellSet.find(key) != G.StrokeCellSet.end()) continue;
				if (added_keys.insert(key).second) added.push_back(p);
			}
		}
		if (added.empty()) return Outcome::NONE;

		std::size_t const prev_count = G.StrokeCells.size();
		G.StrokeCells.insert(G.StrokeCells.end(), added.begin(), added.end());
		LandBrush::HeightOp const op = Height_Op_Of(G.DragChoiceId);
		LandPlan::Plan const plan = LandBrush::Height(G.StrokeStartLand, book, bbook, op, G.StrokeCells, G.StrokeTargetHeight, G.Standing);
		if (!plan.Can()) {
			G.StrokeCells.resize(prev_count);
			G.DragWarning = plan.Why;
			return Outcome::NONE;
		}
		for (MapLand::Place const & p : added) {
			G.StrokeCellSet.insert(Pack_Place(p.X, p.Y));
		}
		G.DragWarning.clear();
		Apply_Height_Stroke_Plan(plan);
		return Outcome::NONE;
	}

	return Outcome::NONE;
}


Outcome End_Drag(std::string & out_msg)
{
	out_msg.clear();
	if (!G.Dragging) return Outcome::NONE;

	bool const has_edits = !G.StrokeChange.Empty();
	std::string const label = G.DragLabel;

	if (has_edits) {
		bool const changed = MapSession::Change_Text(label, [&](MapText::Document & doc) {
			G.StrokeWorkingLand.Write(doc);
		});
		if (changed) {
			G.Land = std::move(G.StrokeWorkingLand);
			G.LandSerial = MapSession::Serial();
			G.LandRevision = MapSession::Revision();
			G.LandValid = true;
			MapSession::Mark_Ground_Dirty();
		}
		MapLive::Finish();
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	} else {
		MapLive::Finish();
	}

	Clear_Drag_State();
	Invalidate_Hover();
	return has_edits ? Outcome::OK : Outcome::NONE;
}


void Cancel_Drag()
{
	if (!G.Dragging) return;
	if (!G.StrokeChange.Empty()) {
		MapLive::Show(G.StrokeChange.Inverted(), false);
		MapLive::Finish();
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}
	Clear_Drag_State();
	Invalidate_Hover();
}


bool Wants_Key(int key)
{
	if (G.Dragging) return false;
	if (key == (KN_V | KN_CTRL_BIT)) return !G.Clipboard.Empty();
	if (G.ActiveMode == ModeKind::NONE) return false;
	switch (key) {
	case KN_LBRACKET:
	case KN_RBRACKET:
		return G.ActiveMode == ModeKind::TILE_GROUND || G.ActiveMode == ModeKind::HEIGHT;
	case KN_F:
		return G.ActiveMode == ModeKind::TILE_GROUND || G.ActiveMode == ModeKind::CLIFF || G.ActiveMode == ModeKind::SHORE;
	case KN_R:
		return G.ActiveMode == ModeKind::CLIFF || G.ActiveMode == ModeKind::SHORE;
	case KN_TAB:
	case KN_TAB | KN_SHIFT_BIT:
		return G.ActiveMode == ModeKind::RAMP || G.ActiveMode == ModeKind::TUNNEL_CONNECT
			|| G.ActiveMode == ModeKind::TILE_SET || G.ActiveMode == ModeKind::CLIFF || G.ActiveMode == ModeKind::SHORE;
	case KN_RETURN:
		return ((G.ActiveMode == ModeKind::ROAD || G.ActiveMode == ModeKind::CLIFF || G.ActiveMode == ModeKind::SHORE) && !G.Way.empty())
			|| (G.ActiveMode == ModeKind::TUNNEL_CONNECT && G.Way.size() >= 2);
	case KN_BACKSPACE:
		return ((G.ActiveMode == ModeKind::ROAD || G.ActiveMode == ModeKind::TUNNEL_CONNECT
			|| G.ActiveMode == ModeKind::CLIFF || G.ActiveMode == ModeKind::SHORE) && !G.Way.empty())
			|| (G.ActiveMode == ModeKind::BRIDGE && G.Anchor.has_value())
			|| (G.ActiveMode == ModeKind::COPY_AREA && G.CopyCornerA.has_value());
	case KN_H:
		return G.ActiveMode == ModeKind::BRIDGE;
	case KN_PGUP:
	case KN_PGDN:
		return G.ActiveMode == ModeKind::PASTE_AREA;
	default:
		return false;
	}
}


bool Queue_Key(int key)
{
	if (!Wants_Key(key)) return false;
	G.PendingKey = key;
	return true;
}


Outcome Process_Key(std::string & out_msg)
{
	int const key = std::exchange(G.PendingKey, 0);
	if (key == 0 || G.Dragging) return Outcome::NONE;
	if (key == (KN_V | KN_CTRL_BIT)) return Start_Paste(out_msg);
	if (G.ActiveMode == ModeKind::NONE) return Outcome::NONE;

	switch (key) {
	case KN_LBRACKET:
		return Step_Brush_Size(-1) ? Outcome::OK : Outcome::NONE;

	case KN_RBRACKET:
		return Step_Brush_Size(1) ? Outcome::OK : Outcome::NONE;

	case KN_F:
		if (G.ActiveMode == ModeKind::TILE_GROUND) return Toggle_Tile_Fill() ? Outcome::OK : Outcome::NONE;
		return Toggle_Fill_Inside() ? Outcome::OK : Outcome::NONE;

	case KN_R:
		return Step_Edge_Variant(1) ? Outcome::OK : Outcome::NONE;

	case KN_TAB:
	case KN_TAB | KN_SHIFT_BIT: {
		int const delta = (key & KN_SHIFT_BIT) ? -1 : 1;
		if (G.ActiveMode == ModeKind::TILE_SET) return Step_Tile_Piece(delta) ? Outcome::OK : Outcome::NONE;
		if (G.ActiveMode == ModeKind::CLIFF || G.ActiveMode == ModeKind::SHORE) return Toggle_Flip_Side() ? Outcome::OK : Outcome::NONE;
		if (G.ActiveMode == ModeKind::RAMP) return Step_Ramp_Form(delta) ? Outcome::OK : Outcome::NONE;
		if (G.ActiveMode == ModeKind::TUNNEL_CONNECT) return Toggle_Tunnel_One_Way() ? Outcome::OK : Outcome::NONE;
		return Outcome::NONE;
	}

	case KN_RETURN:
		return Commit_Way(out_msg);

	case KN_BACKSPACE:
		if ((G.ActiveMode == ModeKind::ROAD || G.ActiveMode == ModeKind::TUNNEL_CONNECT
			|| G.ActiveMode == ModeKind::CLIFF || G.ActiveMode == ModeKind::SHORE) && !G.Way.empty()) {
			G.Way.pop_back();
			Invalidate_Hover();
			return Outcome::OK;
		}
		if (G.ActiveMode == ModeKind::BRIDGE && G.Anchor) {
			G.Anchor.reset();
			Invalidate_Hover();
			return Outcome::OK;
		}
		if (G.ActiveMode == ModeKind::COPY_AREA && G.CopyCornerA) {
			G.CopyCornerA.reset();
			Invalidate_Hover();
			return Outcome::OK;
		}
		return Outcome::NONE;

	case KN_H:
		return Toggle_Bridge_Huts() ? Outcome::OK : Outcome::NONE;

	case KN_PGUP:
		return Step_Paste_Height(1) ? Outcome::OK : Outcome::NONE;

	case KN_PGDN:
		return Step_Paste_Height(-1) ? Outcome::OK : Outcome::NONE;

	default:
		return Outcome::NONE;
	}
}


void Update_Hover(Point2D const & pointer, bool on_battlefield, bool can_edit)
{
	G.HoverOverField = on_battlefield;
	G.HoverCanEdit = can_edit;

	if (!on_battlefield || !can_edit || G.ActiveMode == ModeKind::NONE || !TacticalMap) {
		G.HoverCell = {-1, -1};
		if (G.HoverValid) Invalidate_Hover();
		return;
	}

	Cell cell = CELL_NONE;
	Coord coord;
	ObjectClass * object = nullptr;
	bool fog = false;
	bool shadow = false;
	if (!Map.Resolve_Point(Observer_Zoom_Screen_To_View(pointer) - TacticalRect.Top_Left(), cell, coord, object, fog, shadow)) {
		cell = TacticalMap->Pixel_To_Cell(Observer_Zoom_Screen_To_View(pointer));
	}
	G.HoverCell = {cell.X, cell.Y};

	if (G.Dragging) {
		G.HoverPlan = {};
		G.HoverPlan.Shown = LandBrush::Brush_Cells(G.StrokeWorkingLand, G.HoverCell, G.DragBrushSize);
		G.HoverPlan.Why = G.DragWarning;
		G.HoverCutCells.clear();
		G.HoverObjectCells.clear();
		G.HoverJoinCells.clear();
		G.HoverClosedRing = false;
		G.HoverRingWay.clear();
		G.HoverValid = true;
		return;
	}

	Ensure_Land();

	std::uint64_t const hash = Compute_Hover_Hash();
	if (G.HoverValid && G.HoverStateHash == hash) return;
	G.HoverStateHash = hash;
	Rebuild_Hover_Plan();
}


void Draw_Preview(Surface & surface)
{
	if (!TacticalMap || G.ActiveMode == ModeKind::NONE) return;
	Rect const & clip = Tactical_Screen_Rect();
	float const zoom = Camera_Zoom();

	// Show existing underground tunnel paths while connecting or removing tunnels.
	if ((G.ActiveMode == ModeKind::TUNNEL_CONNECT || G.ActiveMode == ModeKind::REMOVE) && G.LandValid) {
		for (MapLand::Tube const & tube : G.Land.Tubes()) {
			Draw_Tube_Line(surface, clip, tube, 0.45f, 0.78f, 0.88f, 0.70f, 1.0f);
		}
	}

	if (!G.HoverValid || !G.HoverOverField || !G.HoverCanEdit) return;

	// Draw Cliff_Open_Ends / Shore_Open_Ends join markers so open ends are easy to snap onto.
	if ((G.ActiveMode == ModeKind::CLIFF || G.ActiveMode == ModeKind::SHORE) && !G.HoverJoinCells.empty()) {
		for (MapLand::Place const & jp : G.HoverJoinCells) {
			Cell const c(jp.X, jp.Y);
			int const z = Map.In_Radar(c) ? Map[c].Cell_Coord().Z : 0;
			Point2D view_px;
			if (!Cell_To_View_Pixel(jp, z, view_px)) continue;
			Draw_Diamond(surface, clip, view_px, zoom, 0.28f, 0.92f, 1.00f, 0.20f, 0.95f, 1.3f);
			Draw_Segment(surface, clip, view_px + Point2D(-8, 0), view_px + Point2D(8, 0), 0.28f, 0.92f, 1.00f, 0.95f, 1.2f);
			Draw_Segment(surface, clip, view_px + Point2D(0, -4), view_px + Point2D(0, 4), 0.28f, 0.92f, 1.00f, 0.95f, 1.2f);
		}
	}

	bool const can = G.HoverPlan.Can();
	float const fr = can ? 0.44f : 0.96f;
	float const fg = can ? 0.92f : 0.36f;
	float const fb = can ? 0.58f : 0.30f;

	std::unordered_map<std::uint64_t, MapLand::Cell const *> after_map;
	after_map.reserve(G.HoverPlan.Cells.Edits.size() * 2 + 1);
	for (MapLand::CellEdit const & e : G.HoverPlan.Cells.Edits) {
		after_map[Pack_Place(e.X, e.Y)] = &e.After;
	}

	bool const is_flatten = (G.ActiveMode == ModeKind::HEIGHT && Height_Op_Of(G.ChoiceId) == LandBrush::HeightOp::FLATTEN);
	int flatten_target_z = 0;
	if (is_flatten) {
		int target_h = G.StrokeTargetHeight;
		if (!G.Dragging) {
			if (MapLand::Cell const * hc = G.Land.Get(G.HoverCell.X, G.HoverCell.Y)) target_h = hc->Height;
		}
		flatten_target_z = target_h * LEVEL_LEPTON_H;
	}

	for (MapLand::Place const & p : G.HoverPlan.Shown) {
		int const cur_z = Map.In_Radar(Cell(p.X, p.Y)) ? Map[Cell(p.X, p.Y)].Cell_Coord().Z : 0;
		int const z = !can ? cur_z : (is_flatten ? flatten_target_z : Preview_Z_For_Cell(p, after_map));
		Point2D view_px;
		if (!Cell_To_View_Pixel(p, z, view_px)) continue;
		Draw_Diamond(surface, clip, view_px, zoom, fr, fg, fb, can ? (G.Dragging ? 0.14f : 0.22f) : 0.26f, 0.86f, 0.9f);
		if (is_flatten && can && cur_z != flatten_target_z) {
			Point2D cur_px;
			if (Cell_To_View_Pixel(p, cur_z, cur_px)) {
				Draw_Segment(surface, clip, cur_px, view_px, 0.34f, 0.92f, 0.98f, 0.85f, 1.0f);
			}
		}
	}

	// Highlight the Flatten target-height reference cell at the target elevation plane.
	if (is_flatten) {
		MapLand::Place const ref = G.Dragging ? G.DragStartCell : G.HoverCell;
		Point2D ref_px;
		if (ref.X >= 0 && ref.Y >= 0 && Cell_To_View_Pixel(ref, flatten_target_z, ref_px)) {
			Draw_Diamond(surface, clip, ref_px, zoom, 0.98f, 0.86f, 0.36f, 0.16f, 0.96f, 1.4f);
		}
	}

	// Draw closed-ring fill outline for Cliffs and Shores.
	if ((G.ActiveMode == ModeKind::CLIFF || G.ActiveMode == ModeKind::SHORE)
		&& G.HoverClosedRing && G.HoverRingWay.size() >= 4) {
		bool const fill_on = (G.ActiveMode == ModeKind::CLIFF) ? G.CliffOpts.FillInside : G.ShoreOpts.FillInside;
		float const rr = can ? (fill_on ? 0.36f : 0.98f) : 0.96f;
		float const rg = can ? (fill_on ? 0.90f : 0.84f) : 0.36f;
		float const rb = can ? (fill_on ? 1.00f : 0.36f) : 0.30f;

		if (can && fill_on) {
			std::unordered_set<std::uint64_t> fill_set;
			std::vector<MapLand::Place> fill_cells;
			fill_set.reserve(G.HoverPlan.Cells.Edits.size() * 2 + 1);
			for (MapLand::CellEdit const & e : G.HoverPlan.Cells.Edits) {
				bool const is_fill = (G.ActiveMode == ModeKind::CLIFF)
					? (e.After.Height != e.Before.Height)
					: (e.After != e.Before);
				if (is_fill && fill_set.insert(Pack_Place(e.X, e.Y)).second) {
					fill_cells.push_back({e.X, e.Y});
				}
			}
			float const dx_v = ISO_TILE_PIXEL_W * 0.5f;
			float const dy_v = ISO_TILE_PIXEL_H * 0.5f;
			for (MapLand::Place const & fp : fill_cells) {
				int const z = Preview_Z_For_Cell(fp, after_map);
				Point2D v;
				if (!Cell_To_View_Pixel(fp, z, v)) continue;
				Point2D const top(v.X, v.Y - int(dy_v));
				Point2D const right(v.X + int(dx_v), v.Y);
				Point2D const bottom(v.X, v.Y + int(dy_v));
				Point2D const left(v.X - int(dx_v), v.Y);
				if (fill_set.find(Pack_Place(fp.X, fp.Y - 1)) == fill_set.end()) {
					Draw_Segment(surface, clip, top, right, rr, rg, rb, 0.92f, 1.4f);
				}
				if (fill_set.find(Pack_Place(fp.X + 1, fp.Y)) == fill_set.end()) {
					Draw_Segment(surface, clip, right, bottom, rr, rg, rb, 0.92f, 1.4f);
				}
				if (fill_set.find(Pack_Place(fp.X, fp.Y + 1)) == fill_set.end()) {
					Draw_Segment(surface, clip, bottom, left, rr, rg, rb, 0.92f, 1.4f);
				}
				if (fill_set.find(Pack_Place(fp.X - 1, fp.Y)) == fill_set.end()) {
					Draw_Segment(surface, clip, left, top, rr, rg, rb, 0.92f, 1.4f);
				}
			}
		}

		Point2D prev_v;
		bool has_prev = false;
		for (MapLand::Place const & p : G.HoverRingWay) {
			int const z = can ? Preview_Z_For_Cell(p, after_map)
				: (Map.In_Radar(Cell(p.X, p.Y)) ? Map[Cell(p.X, p.Y)].Cell_Coord().Z : 0);
			Point2D cur_v;
			if (!Cell_To_View_Pixel(p, z, cur_v)) {
				has_prev = false;
				continue;
			}
			if (has_prev) {
				Draw_Segment(surface, clip, prev_v, cur_v, rr, rg, rb, 0.92f, 1.6f);
			}
			prev_v = cur_v;
			has_prev = true;
		}
	}

	// Highlight clipped paste cells in red if a copied area hangs over the map border.
	for (MapLand::Place const & p : G.HoverCutCells) {
		Point2D view_px;
		if (!Cell_To_View_Pixel(p, 0, view_px)) continue;
		Draw_Diamond(surface, clip, view_px, zoom, 0.96f, 0.36f, 0.30f, 0.20f, 0.72f, 0.8f);
	}

	// Mark repair huts or copied objects with an amber inner frame.
	if (can) {
		for (MapLand::Place const & p : G.HoverObjectCells) {
			int const z = Preview_Z_For_Cell(p, after_map);
			Point2D view_px;
			if (!Cell_To_View_Pixel(p, z, view_px)) continue;
			Draw_Diamond(surface, clip, view_px, zoom, 0.98f, 0.82f, 0.34f, 0.14f, 0.92f, 1.1f);
		}
	}

	// Draw planned tunnel paths prominently.
	if (can && !G.HoverPlan.NewTubes.empty()) {
		for (MapLand::Tube const & tube : G.HoverPlan.NewTubes) {
			Draw_Tube_Line(surface, clip, tube, 0.48f, 0.96f, 0.62f, 0.92f, 1.5f);
		}
	}

	// Draw clicked way vertices for roads, tunnels, cliffs and shores.
	if (!G.Way.empty()) {
		Point2D prev_v;
		bool has_prev = false;
		for (MapLand::Place const & p : G.Way) {
			Cell const c(p.X, p.Y);
			int const z = Map.In_Radar(c) ? Map[c].Cell_Coord().Z : 0;
			Point2D cur_v;
			if (!Cell_To_View_Pixel(p, z, cur_v)) {
				has_prev = false;
				continue;
			}
			Draw_Diamond(surface, clip, cur_v, zoom, 0.98f, 0.84f, 0.36f, 0.24f, 0.95f, 1.2f);
			if (has_prev) {
				Draw_Segment(surface, clip, prev_v, cur_v, 0.98f, 0.84f, 0.36f, 0.82f, 1.1f);
			}
			prev_v = cur_v;
			has_prev = true;
		}
	}
}


std::string Advice(bool & out_warning)
{
	out_warning = false;
	if (G.ActiveMode == ModeKind::NONE) return "";

	if (G.Dragging && !G.DragWarning.empty()) {
		out_warning = true;
		return G.DragWarning;
	}
	if (G.HoverOverField && G.HoverValid && !G.HoverPlan.Can() && !G.HoverPlan.Why.empty()) {
		out_warning = true;
		return G.HoverPlan.Why;
	}

	switch (G.ActiveMode) {
	case ModeKind::TILE_GROUND:
		if (G.TileFill) {
			return G.ChoiceName + ": click flat ground to fill. Right-click to stop.";
		}
		if (G.Dragging) {
			return G.ChoiceName + ": release to finish. Right-click or Escape to cancel.";
		}
		return G.ChoiceName + ": click or drag to paint. Right-click to stop.";
	case ModeKind::TILE_SET: {
		std::string piece_label;
		LandBrush::Tile_Variant(LandPlan::Game_Book(), LandBrush::Game_Brush_Book(), G.ChoiceId, G.TileVariant, &piece_label);
		return (piece_label.empty() ? G.ChoiceName : piece_label) + ": click to place. Right-click to stop.";
	}
	case ModeKind::HEIGHT: {
		LandBrush::HeightOp const op = Height_Op_Of(G.ChoiceId);
		if (op == LandBrush::HeightOp::FLATTEN) {
			int target_h = G.StrokeTargetHeight;
			bool has_h = G.Dragging;
			if (!G.Dragging) {
				if (MapLand::Cell const * hc = G.Land.Get(G.HoverCell.X, G.HoverCell.Y)) {
					target_h = hc->Height;
					has_h = true;
				}
			}
			if (G.Dragging) {
				return "Flatten (height " + std::to_string(target_h) + "): release to finish. Right-click or Escape to cancel.";
			}
			return has_h
				? "Flatten (height " + std::to_string(target_h) + "): click and drag to level ground. Right-click to stop."
				: "Flatten: click a height and drag to level ground. Right-click to stop.";
		}
		if (G.Dragging) {
			return G.ChoiceName + ": release to finish. Right-click or Escape to cancel.";
		}
		return G.ChoiceName + ": click or drag on the map. Right-click to stop.";
	}
	case ModeKind::CLIFF:
		return G.Way.empty()
			? G.ChoiceName + ": click points along the cliff. Right-click to stop."
			: G.ChoiceName + ": click more points, click the first for a plateau, or double-click / Enter to place. Backspace undoes a point.";
	case ModeKind::SHORE:
		return G.Way.empty()
			? G.ChoiceName + ": click points along the shore. Right-click to stop."
			: G.ChoiceName + ": click more points, click the first for a lake, or double-click / Enter to place. Backspace undoes a point.";
	case ModeKind::RAMP:
		return G.ChoiceName + ": click a cliff or slope edge. Right-click to stop.";
	case ModeKind::ROAD:
		return G.Way.empty()
			? G.ChoiceName + ": click start, then points along the way. Right-click to stop."
			: G.ChoiceName + ": click more points, or double-click / Enter to lay. Backspace undoes a point.";
	case ModeKind::BRIDGE:
		return !G.Anchor
			? G.ChoiceName + ": click the near bank. Right-click to stop."
			: G.ChoiceName + ": click the far bank. Backspace re-picks the bank.";
	case ModeKind::TUNNEL_MOUTH:
		return G.ChoiceName + ": click a straight cliff face. Right-click to stop.";
	case ModeKind::TUNNEL_CONNECT:
		return G.Way.empty()
			? "Connect tunnel: click the entrance mouth. Right-click to stop."
			: "Connect tunnel: click bends, then double-click / Enter on the exit mouth. Backspace undoes a point.";
	case ModeKind::REMOVE:
		return "Remove: click a cliff, shore, road, bridge or tunnel to clear it. Right-click to stop.";
	case ModeKind::COPY_AREA:
		return !G.CopyCornerA
			? "Copy area: click the first corner. Right-click to stop."
			: "Copy area: click the opposite corner. Backspace re-picks the corner.";
	case ModeKind::PASTE_AREA:
		return "Paste area: click to stamp. Right-click to stop.";
	default:
		return "";
	}
}


bool Active_Tool_Card(CardInfo & out)
{
	if (G.ActiveMode == ModeKind::NONE) return false;
	out = G.ActiveCard;
	if (G.ActiveMode == ModeKind::TILE_SET) {
		int const tile = LandBrush::Tile_Variant(LandPlan::Game_Book(), LandBrush::Game_Brush_Book(), G.ChoiceId, G.TileVariant);
		if (tile >= 0) out.Tile = tile;
	}
	return true;
}


std::string Active_Tool_Subtitle()
{
	switch (G.ActiveMode) {
	case ModeKind::TILE_SET: {
		int const count = std::max(1, G.TilePieceCount);
		if (count > 1) {
			return "Piece " + std::to_string(Tile_Piece_Index() + 1) + " of " + std::to_string(count);
		}
		return "";
	}
	case ModeKind::RAMP: return "Form " + std::to_string(G.RampVariant + 1);
	case ModeKind::PASTE_AREA: {
		char buf[32];
		std::snprintf(buf, sizeof(buf), "Height %+d", G.PasteHeightOffset);
		return G.PasteHeightOffset == 0 ? "Height 0" : std::string(buf);
	}
	default: return "";
	}
}


std::vector<BarOption> Tool_Options()
{
	std::vector<BarOption> out;
	auto add_sizes = [&](bool active_when_size) {
		int const cur = Current_Brush_Size();
		for (int i = 0; i < LandBrush::BRUSH_SIZE_COUNT; ++i) {
			int const sz = LandBrush::BRUSH_SIZES[i];
			std::string const num = std::to_string(sz);
			out.push_back({
				num, BarSign::NONE, BarKind::NUMBER, "[ / ]",
				"Brush " + num + "x" + num,
				"Sets the brush size to " + num + " by " + num + " cells.",
				active_when_size && cur == sz, true, 0, BarAction::BRUSH_SIZE, sz
			});
		}
	};

	switch (G.ActiveMode) {
	case ModeKind::TILE_GROUND:
		add_sizes(!G.TileFill);
		out.push_back({
			"Fill", BarSign::FILL, BarKind::BUTTON, "F",
			"Fill", "Fills connected flat ground of the same kind.",
			G.TileFill, true, 1, BarAction::TILE_FILL, 0
		});
		break;

	case ModeKind::TILE_SET:
		if (Tile_Piece_Count() > 1) {
			out.push_back({
				"Piece", BarSign::PIECE, BarKind::BUTTON, "TAB",
				"Next piece", "Steps to the next piece in this tile set. Shift+Tab goes back.",
				false, true, 0, BarAction::TILE_PIECE, 1
			});
		}
		break;

	case ModeKind::HEIGHT:
		add_sizes(true);
		break;

	case ModeKind::CLIFF:
		out.push_back({
			"Other side", BarSign::FLIP, BarKind::BUTTON, "TAB",
			"Other side", "Flips which side of the cliff is high ground.",
			G.CliffOpts.FlipSide, true, 0, BarAction::FLIP_SIDE, 0
		});
		out.push_back({
			"Fill inside", BarSign::FILL, BarKind::BUTTON, "F",
			"Fill inside", "Raises or lowers the ground inside a closed cliff ring.",
			G.CliffOpts.FillInside, true, 0, BarAction::FILL_INSIDE, 0
		});
		out.push_back({
			"Variant", BarSign::VARIANT, BarKind::BUTTON, "R",
			"Variant", "Switches to another cliff style along the edge.",
			false, true, 0, BarAction::EDGE_VARIANT, 1
		});
		break;

	case ModeKind::SHORE:
		out.push_back({
			"Other side", BarSign::FLIP, BarKind::BUTTON, "TAB",
			"Other side", "Flips which side of the shore is water.",
			G.ShoreOpts.FlipSide, true, 0, BarAction::FLIP_SIDE, 0
		});
		out.push_back({
			"Fill inside", BarSign::FILL, BarKind::BUTTON, "F",
			"Fill inside", "Fills the inside of a closed shore ring with water or land.",
			G.ShoreOpts.FillInside, true, 0, BarAction::FILL_INSIDE, 0
		});
		out.push_back({
			"Variant", BarSign::VARIANT, BarKind::BUTTON, "R",
			"Variant", "Switches to another shore style along the edge.",
			false, true, 0, BarAction::EDGE_VARIANT, 1
		});
		break;

	case ModeKind::RAMP:
		out.push_back({
			"Form", BarSign::FORM, BarKind::BUTTON, "TAB",
			"Form", "Turns through the ramp forms that fit here. Shift+Tab goes back.",
			false, true, 0, BarAction::RAMP_FORM, 1
		});
		break;

	case ModeKind::BRIDGE:
		out.push_back({
			"Repair huts", BarSign::HUTS, BarKind::BUTTON, "H",
			"Repair huts", "Places a repair hut at each end of the bridge where there is room.",
			G.BridgeHuts, true, 0, BarAction::BRIDGE_HUTS, 0
		});
		break;

	case ModeKind::TUNNEL_CONNECT:
		out.push_back({
			G.TunnelOneWay ? "One way" : "Both ways",
			G.TunnelOneWay ? BarSign::ONE_WAY : BarSign::BOTH_WAYS,
			BarKind::BUTTON, "TAB",
			G.TunnelOneWay ? "One way" : "Both ways",
			"Switches between a two-way tunnel and a one-way tunnel.",
			G.TunnelOneWay, true, 0, BarAction::TUNNEL_ONE_WAY, 0
		});
		break;

	case ModeKind::PASTE_AREA:
		out.push_back({
			"Raise", BarSign::RAISE, BarKind::BUTTON, "PGUP",
			"Raise", "Raises the pasted ground by one height level.",
			false, true, 0, BarAction::PASTE_HEIGHT, 1
		});
		out.push_back({
			"Lower", BarSign::LOWER, BarKind::BUTTON, "PGDN",
			"Lower", "Lowers the pasted ground by one height level.",
			false, true, 0, BarAction::PASTE_HEIGHT, -1
		});
		break;

	default:
		break;
	}
	return out;
}


bool Apply_Option(BarAction action, int value)
{
	switch (action) {
	case BarAction::BRUSH_SIZE: return Set_Brush_Size(value);
	case BarAction::TILE_FILL: return Toggle_Tile_Fill();
	case BarAction::TILE_PIECE: return Step_Tile_Piece(value != 0 ? value : 1);
	case BarAction::FLIP_SIDE: return Toggle_Flip_Side();
	case BarAction::FILL_INSIDE: return Toggle_Fill_Inside();
	case BarAction::EDGE_VARIANT: return Step_Edge_Variant(value != 0 ? value : 1);
	case BarAction::RAMP_FORM: return Step_Ramp_Form(value != 0 ? value : 1);
	case BarAction::BRIDGE_HUTS: return Toggle_Bridge_Huts();
	case BarAction::TUNNEL_ONE_WAY: return Toggle_Tunnel_One_Way();
	case BarAction::PASTE_HEIGHT: return Step_Paste_Height(value);
	default: return false;
	}
}


int Brush_Size()
{
	return Current_Brush_Size();
}


bool Set_Brush_Size(int size)
{
	if (G.Dragging) return false;
	if (G.ActiveMode != ModeKind::TILE_GROUND && G.ActiveMode != ModeKind::HEIGHT) return false;
	for (int i = 0; i < LandBrush::BRUSH_SIZE_COUNT; ++i) {
		if (LandBrush::BRUSH_SIZES[i] == size) {
			G.BrushSizeIdx = i;
			if (G.ActiveMode == ModeKind::TILE_GROUND) G.TileFill = false;
			Invalidate_Hover();
			return true;
		}
	}
	return false;
}


bool Step_Brush_Size(int delta)
{
	if (G.Dragging) return false;
	if (G.ActiveMode != ModeKind::TILE_GROUND && G.ActiveMode != ModeKind::HEIGHT) return false;
	G.BrushSizeIdx = Cycle_Index(G.BrushSizeIdx, LandBrush::BRUSH_SIZE_COUNT, delta);
	if (G.ActiveMode == ModeKind::TILE_GROUND) G.TileFill = false;
	Invalidate_Hover();
	return true;
}


bool Is_Tile_Fill()
{
	return G.ActiveMode == ModeKind::TILE_GROUND && G.TileFill;
}


bool Toggle_Tile_Fill()
{
	if (G.Dragging || G.ActiveMode != ModeKind::TILE_GROUND) return false;
	G.TileFill = !G.TileFill;
	Invalidate_Hover();
	return true;
}


int Tile_Piece_Index()
{
	return Cycle_Index(G.TileVariant, std::max(1, G.TilePieceCount), 0);
}


int Tile_Piece_Count()
{
	return std::max(1, G.TilePieceCount);
}


bool Step_Tile_Piece(int delta)
{
	if (G.Dragging || G.ActiveMode != ModeKind::TILE_SET) return false;
	G.TileVariant = Cycle_Index(G.TileVariant, std::max(1, G.TilePieceCount), delta);
	Invalidate_Hover();
	return true;
}


bool Is_Flip_Side()
{
	if (G.ActiveMode == ModeKind::CLIFF) return G.CliffOpts.FlipSide;
	if (G.ActiveMode == ModeKind::SHORE) return G.ShoreOpts.FlipSide;
	return false;
}


bool Toggle_Flip_Side()
{
	if (G.Dragging) return false;
	if (G.ActiveMode == ModeKind::CLIFF) {
		G.CliffOpts.FlipSide = !G.CliffOpts.FlipSide;
		Invalidate_Hover();
		return true;
	}
	if (G.ActiveMode == ModeKind::SHORE) {
		G.ShoreOpts.FlipSide = !G.ShoreOpts.FlipSide;
		Invalidate_Hover();
		return true;
	}
	return false;
}


bool Is_Fill_Inside()
{
	if (G.ActiveMode == ModeKind::CLIFF) return G.CliffOpts.FillInside;
	if (G.ActiveMode == ModeKind::SHORE) return G.ShoreOpts.FillInside;
	return false;
}


bool Toggle_Fill_Inside()
{
	if (G.Dragging) return false;
	if (G.ActiveMode == ModeKind::CLIFF) {
		G.CliffOpts.FillInside = !G.CliffOpts.FillInside;
		Invalidate_Hover();
		return true;
	}
	if (G.ActiveMode == ModeKind::SHORE) {
		G.ShoreOpts.FillInside = !G.ShoreOpts.FillInside;
		Invalidate_Hover();
		return true;
	}
	return false;
}


int Edge_Variant()
{
	if (G.ActiveMode == ModeKind::CLIFF) return G.CliffOpts.Variant;
	if (G.ActiveMode == ModeKind::SHORE) return G.ShoreOpts.Variant;
	return 0;
}


bool Step_Edge_Variant(int delta)
{
	if (G.Dragging) return false;
	if (G.ActiveMode == ModeKind::CLIFF) {
		G.CliffOpts.Variant = std::max(0, G.CliffOpts.Variant + delta);
		Invalidate_Hover();
		return true;
	}
	if (G.ActiveMode == ModeKind::SHORE) {
		G.ShoreOpts.Variant = std::max(0, G.ShoreOpts.Variant + delta);
		Invalidate_Hover();
		return true;
	}
	return false;
}


int Ramp_Form()
{
	return G.RampVariant;
}


bool Step_Ramp_Form(int delta)
{
	if (G.Dragging || G.ActiveMode != ModeKind::RAMP) return false;
	G.RampVariant = std::max(0, G.RampVariant + delta);
	Invalidate_Hover();
	return true;
}


bool Has_Bridge_Huts()
{
	return G.BridgeHuts;
}


bool Toggle_Bridge_Huts()
{
	if (G.Dragging || G.ActiveMode != ModeKind::BRIDGE) return false;
	G.BridgeHuts = !G.BridgeHuts;
	Invalidate_Hover();
	return true;
}


bool Is_Tunnel_One_Way()
{
	return G.TunnelOneWay;
}


bool Toggle_Tunnel_One_Way()
{
	if (G.Dragging || G.ActiveMode != ModeKind::TUNNEL_CONNECT) return false;
	G.TunnelOneWay = !G.TunnelOneWay;
	Invalidate_Hover();
	return true;
}


int Paste_Height_Offset()
{
	return G.PasteHeightOffset;
}


bool Step_Paste_Height(int delta)
{
	if (G.Dragging || G.ActiveMode != ModeKind::PASTE_AREA) return false;
	G.PasteHeightOffset = std::clamp(G.PasteHeightOffset + delta, -14, 14);
	Invalidate_Hover();
	return true;
}


MapLand::Land const * Current_Land()
{
	return Ensure_Land() ? &G.Land : nullptr;
}


std::vector<LandPlan::Standing> const & Current_Standing()
{
	Ensure_Land();
	return G.Standing;
}


bool Commit_Overlay_Plan(std::string_view label, LandPlan::Plan const & plan, std::string & out_msg)
{
	if (!Ensure_Land()) {
		out_msg = "The map ground could not be read.";
		return false;
	}
	Outcome const res = Commit_Plan(label, plan, out_msg);
	return res == Outcome::OK;
}


bool Sync_Land_After_Change(MapLand::Land const & prev, bool & out_ground_changed, bool & out_size_changed)
{
	out_ground_changed = false;
	out_size_changed = false;
	if (G.Dragging) Cancel_Drag();
	std::string err;
	MapLand::Land next;
	if (!next.Read(MapSession::Project().Text(), err)) {
		Invalidate_Land();
		return false;
	}

	G.Way.clear();
	G.Anchor.reset();
	G.CopyCornerA.reset();
	Invalidate_Hover();

	if (next.Size() != prev.Size() || next.Extent() != prev.Extent() || next.Local_Size() != prev.Local_Size()) {
		G.Land = std::move(next);
		G.LandSerial = MapSession::Serial();
		G.LandRevision = MapSession::Revision();
		G.LandValid = true;
		Build_Standing(MapSession::Project().Text());
		out_size_changed = true;
		out_ground_changed = true;
		return true;
	}

	MapLand::Change const diff = MapLand::Land::Diff(prev, next);
	bool const tubes_changed = next.Tubes() != prev.Tubes();

	G.Land = std::move(next);
	G.LandSerial = MapSession::Serial();
	G.LandRevision = MapSession::Revision();
	G.LandValid = true;
	Build_Standing(MapSession::Project().Text());

	if (!diff.Empty() || tubes_changed) {
		out_ground_changed = true;
		MapSession::Mark_Ground_Dirty();
		if (!diff.Empty()) MapLive::Show(diff);
		if (tubes_changed) MapLive::Show_Tubes(G.Land.Tubes());
		MapLive::Finish();
	}
	return true;
}


void Set_Test_Pointer(Point2D const * screen)
{
	if (screen != nullptr) {
		G.HasTestPointer = true;
		G.TestPointer = *screen;
	} else {
		G.HasTestPointer = false;
	}
}


bool Has_Test_Pointer()
{
	return G.HasTestPointer;
}


Point2D Test_Pointer_Or(Point2D const & fallback)
{
	return G.HasTestPointer ? G.TestPointer : fallback;
}

} // namespace Ground
} // namespace LivePlay
