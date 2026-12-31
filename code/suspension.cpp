/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "suspension.h"
#include "suspension3d.h"

#include "_map.h"
#include "_surface.h"
#include "_tactica.h"
#include "_theater.h"
#include "airclear.h"
#include "building3d.h"
#include "ccfile.h"
#include "data.h"
#include "draw.h"
#include "globals.h"
#include "gpulight.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "halfcliff.h"
#include "inline.h"
#include "ion.h"
#include "isotype.h"
#include "lightcon.h"
#include "map.h"
#include "overtype.h"
#include "scenario.h"
#include "shapeset.h"
#include "spritefx.h"
#include "tactical.h"
#include "tc32/tc_read_policy.hpp"
#include "tc_engine_glue.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace {

	using namespace SuspensionMath;

	using Suspension3D::AnchorRecord;
	using Suspension3D::DeckRecord;

	struct AirEntry {
		Cell At;
		int RowsAboveValley = 0;
		bool IsEastWest = true;
		int ValleyHeight = 0;
		bool IsTower = false;
	};

	struct CrossingData {
		bool IsEastWest = true;
		int ValleyHeight = 0;
		int TotalU = 0;			// Number of cells between first and last anchor (last anchor u = TotalU).
		Cell FirstDeck;
		std::vector<AnchorRecord> Anchors;
		std::vector<AirEntry> AirCells;
	};

	struct SunDeckEntry {
		bool Included = false;	// true: lanes 0..2 or pier anchor (thin slab). false: excluded across2.
		Cell DeckRef;			// Deck cell that reports standing vs fallen state.
		int ValleyHeight = 0;
	};

	std::vector<CrossingData> _Crossings;
	std::unordered_map<int, DeckRecord> _Decks;
	std::unordered_map<int, int> _TowerRise;
	std::unordered_map<int, SunDeckEntry> _SunCells;
	std::vector<int> _DeckOrder;			// Cell keys in deterministic order for the late pass.


	int Key(Cell const & cell)
	{
		return cell.Y * MAP_CELL_W + cell.X;
	}


	Cell Along(bool ew)
	{
		return ew ? Cell(1, 0) : Cell(0, 1);
	}


	Cell Across(bool ew)
	{
		return ew ? Cell(0, 1) : Cell(1, 0);
	}


	bool Is_Hung_Anchor_Tile(CellClass const & cell)
	{
		return IsometricTileTypeClass::Further_Set(cell.ITType) == HalfCliff::FURTHER_SUSPENSION_BRIDGES
			&& NarrowHigh::Is_Anchor(cell);
	}


	bool Is_Water_Pier_Tile(CellClass const & cell)
	{
		if (IsometricTileTypeClass::Further_Set(cell.ITType) != HalfCliff::FURTHER_SUSPENSION_BRIDGES) {
			return false;
		}
		int const piece = int(cell.ITType) - HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SUSPENSION_BRIDGES].FirstTile;
		return piece == TILE_PIER_WATER_EW || piece == TILE_PIER_WATER_NS;
	}


	ShapeSet const * Load_Theater_Shapes(char const * base_name, int min_frames, int slot_id)
	{
		if (Scen == NULL) {
			return NULL;
		}
		struct Entry {
			TheaterType Theater;
			int Slot;
			ShapeSet const * Shapes;
		};
		static std::vector<Entry> _loaded;		// Kept for session: sprite atlas keys by address.

		for (Entry const & entry : _loaded) {
			if (entry.Theater == Scen->Theater && entry.Slot == slot_id) {
				return entry.Shapes;
			}
		}
		char fullname[_MAX_FNAME + _MAX_EXT];
		_makepath(fullname, NULL, NULL, base_name, Theater_Art_Suffix(base_name, Scen->Theater));
		CCFileClass file(fullname);
		ShapeSet const * shapes = file.Is_Available() ? (ShapeSet const *)Load_Alloc_Data(file) : NULL;
		Tc32_On_Shp_Demand_Loaded(fullname, shapes);
		if (shapes != NULL && shapes->Get_Count() < min_frames) {
			shapes = NULL;
		}
		_loaded.push_back({ Scen->Theater, slot_id, shapes });
		return shapes;
	}


	void Setup_Cell_Drawer(CellClass & cell, LightConvertClass * & drawer, int & alt_brightness)
	{
		if (cell.Drawer == NULL) {
			cell.Init_Drawer();
		}
		drawer = cell.Drawer;
		int brightness = cell.Brightness;
		int tile_brightness = cell.TileBrightness;
		alt_brightness = cell.AltBrightness;
		int red = cell.RedTint;
		int green = cell.GreenTint;
		int blue = cell.BlueTint;
		if (GpuSprite_Light_Frame()) {
			cell.Pick_Gpu_Base_Drawer(drawer, brightness, tile_brightness, alt_brightness, red, green, blue);
			if (drawer == NULL) {
				drawer = cell.Drawer;
			}
		}
	}


	Point2D Cell_Ground_Point(Cell const & cell, int height, Rect const & cliprect)
	{
		Point2D px;
		TacticalMap->Coord_To_Pixel(Coord_Whole(cell), px);
		px -= cliprect.Top_Left();
		px.Y += ISO_TILE_PIXEL_H / 2 + TacticalRect.Y - LEVEL_PIXEL_H_1 * height;
		return px;
	}


	Point2D Map_Shift_Px(bool ew, double du, double dt, double rows)
	{
		double const dx = ew ? du : dt;
		double const dy = ew ? dt : du;
		return Point2D(
			static_cast<int>(std::lround((dx - dy) * static_cast<double>(ISO_TILE_PIXEL_W / 2))),
			static_cast<int>(std::lround((dx + dy) * static_cast<double>(ISO_TILE_PIXEL_H / 2) - rows)));
	}


	// Places SUSPTW canvas anchor MIDDLE=(112,234) at `where`.
	Point2D Tw_Center(Point2D const & where)
	{
		return Point2D(where.X + DRAW_CENTER_SHIFT_X, where.Y + DRAW_CENTER_SHIFT_Y);
	}


	// `shift_up_rows` is `-shift.Y` when drawing at `cell_ground + shift` (0 when unshifted).
	int Upright_Depth(ShapeSet const * shapes, int frame, int ground_row, int base_h, int low, int shift_up_rows)
	{
		Rect const rect = shapes->Get_Rect(frame);
		int const r_bottom = rect.Y + rect.Height - MIDDLE_Y - shift_up_rows;
		int const lift = ground_row - r_bottom;
		int const spread = ground_row - base_h - r_bottom;
		return low - lift - spread / 3;
	}


	bool Is_Deck_Standing(Cell const & cell)
	{
		if (!Map.In_Radar(cell)) {
			return false;
		}
		CellClass const & c = Map[cell];
		return c.IsBridgeDeck && c.Overlay != OVERLAY_NONE;
	}


	void Register_Crossing(std::vector<NarrowHigh::SpanStruct> const & chain)
	{
		if (chain.empty()) {
			return;
		}
		std::vector<int> lengths;
		lengths.reserve(chain.size());
		for (NarrowHigh::SpanStruct const & s : chain) {
			lengths.push_back(s.Length);
		}
		CrossingPlan plan;
		if (!Build_Crossing(lengths, plan)) {
			return;
		}

		int const ci = static_cast<int>(_Crossings.size());
		CrossingData cd;
		cd.IsEastWest = chain.front().IsEastWest;
		cd.FirstDeck = chain.front().Deck_Cell(0);
		cd.ValleyHeight = Map.In_Radar(cd.FirstDeck) ? int(Map[cd.FirstDeck].Height) : 0;
		Cell const step = Along(cd.IsEastWest);
		Cell const cross = Across(cd.IsEastWest);

		int const post_count = static_cast<int>(plan.Posts.size());
		int const span_count = static_cast<int>(plan.Spans.size());
		cd.Anchors.resize(static_cast<size_t>(post_count));

		for (int i = 0; i < post_count; i++) {
			Cell const at = (i < span_count) ? chain[i].From : chain.back().To;
			AnchorRecord & ar = cd.Anchors[i];
			ar.At = at;
			ar.IsEastWest = cd.IsEastWest;
			ar.IsFirst = (i == 0);
			ar.IsLast = (i == post_count - 1);
			ar.IsBank = ar.IsFirst || ar.IsLast;
			ar.IsWet = Map.In_Radar(at) && Is_Water_Pier_Tile(Map[at]);
			ar.Kind = plan.Posts[i].Kind;
			ar.End = ar.IsFirst ? plan.Ends[0] : (ar.IsLast ? plan.Ends[1] : EndKind::NONE);
			ar.OwnerDeck = (i < span_count) ? chain[i].Deck_Cell(0) : chain.back().Deck_Cell(chain.back().Length - 1);
			ar.BankHeight = Map.In_Radar(ar.OwnerDeck) ? int(Map[ar.OwnerDeck].Height) : cd.ValleyHeight;

			if (ar.Kind == PostKind::TOWER) {
				// Four cells of the tower's anchor column: T = -1, 0, 1, 2 (deck cell is T = 1).
				for (int dt = -2; dt <= 1; dt++) {
					Cell const col_cell = at + Cell(cross.X * dt, cross.Y * dt);
					if (Map.In_Radar(col_cell)) {
						int const k = Key(col_cell);
						auto it = _TowerRise.find(k);
						if (it == _TowerRise.end() || it->second < TOP_ROWS) {
							_TowerRise[k] = TOP_ROWS;
						}
					}
				}
			}

			// Interior pier anchor cells join the sun-shadow deck footprint so there is no gap under towers.
			if (!ar.IsBank && Map.In_Radar(at)) {
				Cell const ref_deck = ar.OwnerDeck;
				for (int dt = -1; dt <= 0; dt++) {
					Cell const sc = at + Cell(cross.X * dt, cross.Y * dt);
					if (Map.In_Radar(sc)) {
						_SunCells[Key(sc)] = SunDeckEntry{ true, ref_deck, ar.BankHeight };
					}
				}
				// Far across2 cell stays excluded from the thin sun-shadow slab.
				Cell const far2 = at - cross - cross;
				if (Map.In_Radar(far2)) {
					_SunCells[Key(far2)] = SunDeckEntry{ false, ref_deck, ar.BankHeight };
				}
			}
		}

		int u_cur = 0;
		for (int s = 0; s < span_count; s++) {
			NarrowHigh::SpanStruct const & nh = chain[s];
			SpanPlan const & sp = plan.Spans[s];
			for (int k = 0; k < nh.Length; k++) {
				Cell const dc = nh.Deck_Cell(k);
				DeckRecord dr;
				dr.At = dc;
				dr.CrossingIndex = ci;
				dr.CellIndex = k;
				dr.GlobalU = u_cur + k;
				dr.IsEastWest = cd.IsEastWest;
				dr.Kind = sp.Kind;
				dr.SpanLength = nh.Length;
				dr.ValleyHeight = Map.In_Radar(dc) ? int(Map[dc].Height) : cd.ValleyHeight;
				if (sp.Kind != SpanKind::PLAIN && static_cast<int>(sp.Heights.size()) >= nh.Length + 2) {
					dr.LeftHeight = sp.Heights[k];
					dr.RightHeight = sp.Heights[k + 1];
					dr.LeftSlope = sp.Links[k];
					dr.RightSlope = sp.Links[k + 1];
					dr.HasHanger = std::find(sp.Hangers.begin(), sp.Hangers.end(), k) != sp.Hangers.end();
				}
				// Anchor ownership: first deck cell of each span draws its left anchor; very last deck cell draws the final anchor.
				if (k == 0) {
					dr.DrawAnchorIdx[dr.DrawAnchorCount++] = s;
				}
				if (s == span_count - 1 && k == nh.Length - 1) {
					dr.DrawAnchorIdx[dr.DrawAnchorCount++] = s + 1;
				}
				int const key = Key(dc);
				_Decks[key] = dr;
				_DeckOrder.push_back(key);

				// Thin sun-shadow slab footprint: T lanes 0..2 only (deck cell and across1); exclude across2.
				if (Map.In_Radar(dc)) {
					_SunCells[key] = SunDeckEntry{ true, dc, dr.ValleyHeight };
				}
				Cell const across1 = dc - cross;
				if (Map.In_Radar(across1)) {
					_SunCells[Key(across1)] = SunDeckEntry{ true, dc, dr.ValleyHeight };
				}
				Cell const across2 = across1 - cross;
				if (Map.In_Radar(across2)) {
					_SunCells[Key(across2)] = SunDeckEntry{ false, dc, dr.ValleyHeight };
				}
			}
			u_cur += nh.Length + 1;
		}
		cd.TotalU = u_cur - 1;

		// Aircraft clearance table: every deck cell, every anchor, and 3 cells behind each bank tower.
		std::vector<std::pair<int, int>> const tops = Air_Tops(plan);
		for (auto const & entry : tops) {
			int const u = entry.first;
			int const rows = entry.second;
			Cell const at = cd.FirstDeck + Cell(step.X * u, step.Y * u);
			if (!Map.In_Radar(at)) {
				continue;
			}
			bool is_tower = false;
			for (int i = 0; i < post_count; i++) {
				if (cd.Anchors[i].Kind == PostKind::TOWER && cd.Anchors[i].At == at) {
					is_tower = true;
					break;
				}
			}
			cd.AirCells.push_back(AirEntry{ at, rows, cd.IsEastWest, int(Map[at].Height), is_tower });
		}

		Suspension3D::Register(cd.Anchors, cd.TotalU);
		_Crossings.push_back(std::move(cd));
	}


	void Draw_Tw_Frame(ShapeSet const * shapes, LightConvertClass * drawer, int frame, Point2D const & anchor_px,
		Rect const & cliprect, int depth, ZGradientType zgrad, int alt_brightness, bool is_shadow, bool depth_write, float blend_alpha)
	{
		if (shapes == NULL || frame < 0 || frame >= shapes->Get_Count()) {
			return;
		}
		Point2D const center = Tw_Center(anchor_px);
		ShapeFlags_Type flags = ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL);
		if (is_shadow) {
			flags = ShapeFlags_Type(flags | SHAPE_DARKEN | (depth_write ? SHAPE_ZWRITE : SHAPE_ZGRAD));
		} else {
			flags = ShapeFlags_Type(flags | SHAPE_ALPHA | (depth_write ? SHAPE_ZWRITE : SHAPE_ZGRAD));
		}
		bool faint = false;
		if (!is_shadow && blend_alpha < 0.999f) {
			if (SpriteFx_Active()) {
				faint = SpriteFx_Tag_Frame_Blend(blend_alpha);
			} else if (blend_alpha <= 0.6f) {
				flags = ShapeFlags_Type(flags | SHAPE_TRANSLUCENT50);
			} else {
				flags = ShapeFlags_Type(flags | SHAPE_TRANSLUCENT25);
			}
		}
		if (is_shadow) {
			GpuSprite_Set_Alpha_Shadow(true);
		}
		Draw_Shape(*LogicalSurface, *drawer, shapes, frame, center, cliprect, flags, 0, depth, zgrad, alt_brightness);
		if (is_shadow) {
			GpuSprite_Set_Alpha_Shadow(false);
		}
		SpriteFx_Clear(faint);
	}


	float Suspension_Night_Level(void)
	{
		return std::clamp(static_cast<float>(IonStormClass::Night_Lamp_Level()) / 1024.0f, 0.0f, 1.0f);
	}


	void Begin_Susp_Emissive(float night)
	{
		if (night > 0.01f) {
			GpuSprite_Set_Emissive(night);
		} else {
			GpuSprite_Set_Dark_Lamps(true);
		}
	}


	void End_Susp_Emissive(void)
	{
		GpuSprite_Set_Emissive(0.0f);
		GpuSprite_Set_Dark_Lamps(false);
	}


	void Draw_Mirror_Frame(ShapeSet const * shapes, LightConvertClass * drawer, int frame, Point2D const & anchor_px,
		Rect const & cliprect, int depth, int alt_brightness)
	{
		if (!GpuSprite_Skip_Cpu || shapes == NULL || frame < 0 || frame >= shapes->Get_Count()) {
			return;
		}
		static constexpr float SHOWN_BY_WATER = 0.5f;
		GpuSprite_Set_Mirror_Only(true);
		bool const faint = SpriteFx_Tag_Frame_Blend(SHOWN_BY_WATER);
		Draw_Shape(*LogicalSurface, *drawer, shapes, frame, Tw_Center(anchor_px), cliprect,
			ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZWRITE), 0, depth, ZGRAD_GROUND, alt_brightness);
		SpriteFx_Clear(faint);
		GpuSprite_Set_Mirror_Only(false);
	}

}	// namespace


void Suspension::Clear(void)
{
	Suspension3D::Clear();
	_Crossings.clear();
	_Decks.clear();
	_TowerRise.clear();
	_SunCells.clear();
	_DeckOrder.clear();
}


bool Suspension::Has_Any(void)
{
	return !_Crossings.empty();
}


bool Suspension::Is_Hung_Deck(Cell const & cell)
{
	return !_Decks.empty() && _Decks.find(Key(cell)) != _Decks.end();
}


bool Suspension::Is_Hung_Span(NarrowHigh::SpanStruct const & span)
{
	return span.IsHung;
}


ShapeSet const * Suspension::Deck_Shapes(void)
{
	return Load_Theater_Shapes("SUSPDK", DECK_FRAMES * 2, 0);
}


ShapeSet const * Suspension::Wreck_Shapes(void)
{
	return Load_Theater_Shapes("SUSPWK", WRECK_FRAMES, 1);
}


ShapeSet const * Suspension::Tower_Shapes(void)
{
	return Load_Theater_Shapes("SUSPTW", TW_FRAMES, 2);
}


void Suspension::Read_Map(void)
{
	Clear();
	if (IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_SUSPENSION_BRIDGES] < TILE_COUNT) {
		return;
	}

	Map.Reset_Iterator();
	for (CellClass const * cell = Map.Iterate(); cell != NULL; cell = Map.Iterate()) {
		if (!Is_Hung_Anchor_Tile(*cell)) {
			continue;
		}
		NarrowHigh::SpanStruct first;
		if (!NarrowHigh::Span_From(*cell, first) || !first.IsHung) {
			continue;
		}
		// Start only at the first anchor of a crossing (nothing hung runs into it).
		Cell const prev = first.From - Along(first.IsEastWest);
		if (Map.In_Radar(prev)) {
			NarrowHigh::SpanStruct back;
			if (NarrowHigh::Span_At(prev, back) && back.IsHung && back.IsEastWest == first.IsEastWest) {
				continue;
			}
		}

		std::vector<NarrowHigh::SpanStruct> chain;
		NarrowHigh::SpanStruct cur = first;
		for (int guard = 0; guard < MAP_CELL_W; guard++) {
			chain.push_back(cur);
			NarrowHigh::SpanStruct next;
			if (!Map.In_Radar(cur.To) || !NarrowHigh::Span_From(Map[cur.To], next) || !next.IsHung || next.IsEastWest != first.IsEastWest) {
				break;
			}
			cur = next;
		}
		Register_Crossing(chain);
	}

	if (!_Crossings.empty() && !tc32::BridgeWreckHas3D(GpuTerrain_World_View_Active() && GpuMesh_Available(),
		Building3D::Enabled(), Debug_Map, Building3D::Bridge_Ending("SUSPBR01"), true)) {
		// Preload HD art now when 3D suspension models do not stand in, so the first visible frame does not stall.
		Tc32_Sprite(Deck_Shapes());
		Tc32_Sprite(Wreck_Shapes());
		Tc32_Sprite(Tower_Shapes());
	}
}


int Suspension::Tower_Rise_At(Cell const & cell)
{
	if (_TowerRise.empty()) {
		return 0;
	}
	auto const it = _TowerRise.find(Key(cell));
	return (it != _TowerRise.end()) ? it->second : 0;
}


bool Suspension::Is_Sun_Deck_Cell(Cell const & cell)
{
	return !_SunCells.empty() && _SunCells.find(Key(cell)) != _SunCells.end();
}


bool Suspension::Sun_Deck_Top(Cell const & cell, int & out_leptons)
{
	if (_SunCells.empty()) {
		return false;
	}
	auto const it = _SunCells.find(Key(cell));
	if (it == _SunCells.end()) {
		return false;
	}
	if (!it->second.Included || !Is_Deck_Standing(it->second.DeckRef)) {
		out_leptons = 0;
		return true;
	}
	out_leptons = it->second.ValleyHeight * LEVEL_LEPTON_H + BRIDGE_LEPTON_HEIGHT;
	return true;
}


Rect Suspension::Render_Rect(Point2D const & middle)
{
	return Rect(middle.X - RECT_SIDE, middle.Y - RECT_UP, 2 * RECT_SIDE, RECT_UP + RECT_DOWN);
}


void Suspension::Draw_Deck_Extras(CellClass & cell, Point2D const & xpoint, Rect const & cliprect, bool fallen_pass)
{
	if (_Decks.empty()) {
		return;
	}
	auto const it = _Decks.find(Key(cell.CellID));
	if (it == _Decks.end()) {
		return;
	}
	DeckRecord const & dr = it->second;
	CrossingData const & cd = _Crossings[static_cast<size_t>(dr.CrossingIndex)];

	LightConvertClass * drawer = NULL;
	int alt_brightness = 0;
	Setup_Cell_Drawer(cell, drawer, alt_brightness);
	if (drawer == NULL) {
		return;
	}

	if (Suspension3D::Ready()) {
		Suspension3D::Draw(cell, xpoint, cliprect, *drawer, alt_brightness, dr, cd.Anchors, cd.FirstDeck, cd.TotalU);
		return;
	}
	ShapeSet const * const tw = Tower_Shapes();
	if (tw == NULL) {
		return;
	}
	TheaterArtScope const theater_art(true);

	bool const ew = dr.IsEastWest;
	int const low = -2 - LEVEL_PIXEL_H_1 * dr.ValleyHeight;
	Point2D const deck_ground = Cell_Ground_Point(dr.At, dr.ValleyHeight, cliprect);

	// Water reflection of the deck edge girder under main spans.
	if (!fallen_pass && dr.Kind == SpanKind::MAIN) {
		Draw_Mirror_Frame(tw, drawer, Frame_Edge_In_Water(ew), deck_ground, cliprect, low - DECK_ROWS, alt_brightness);
	}

	// Waiting-to-fall tilted deck pieces (uses waiting delay before let-go) and sunk slabs on water.
	if (fallen_pass) {
		NarrowHigh::SpanStruct span;
		int idx = 0;
		if (NarrowHigh::Fallen_At(cell, span, idx)) {
			float const age = NarrowHigh::Fall_Age(span, idx);
			GpuSprite_Set_Deck(2);		// Only horizontal deck slabs carry the deck tag, never upright towers.
			if (age < 0.0f) {
				int const slot = (idx & 1) ? ((idx & 2) ? 3 : 2) : ((idx & 2) ? 0 : 1);
				Draw_Tw_Frame(tw, drawer, Frame_Tilt(ew, slot), deck_ground, cliprect, low - DECK_ROWS, ZGRAD_GROUND, alt_brightness, false, true, 1.0f);
			} else if (NarrowHigh::Sinks_At(cell) && age >= float(NarrowHigh::FALL_FRAMES)) {
				float const gone = std::clamp((age - float(NarrowHigh::FALL_FRAMES)) / float(NarrowHigh::SINK_FRAMES), 0.0f, 1.0f);
				float const keep = (age < float(NarrowHigh::FALL_FRAMES + NarrowHigh::SINK_FRAMES)) ? 1.0f : 0.72f;
				Draw_Tw_Frame(tw, drawer, Frame_Sunk(ew, dr.CellIndex), deck_ground, cliprect, low, ZGRAD_GROUND, alt_brightness, false, true, keep * (0.65f + 0.35f * gone));
			}
			GpuSprite_Set_Deck(0);
		}
	}

	// Anchor-owned solid tower parts, painted shadows, and water reflections.
	for (int ai = 0; ai < dr.DrawAnchorCount; ai++) {
		AnchorRecord const & ar = cd.Anchors[static_cast<size_t>(dr.DrawAnchorIdx[ai])];
		if (ar.Kind != PostKind::TOWER) {
			continue;
		}
		Point2D const a_ground = Cell_Ground_Point(ar.At, ar.BankHeight, cliprect);
		int const a_low = -2 - LEVEL_PIXEL_H_1 * ar.BankHeight;

		// Water reflection of the tower.
		if (ar.IsWet || !ar.IsBank) {
			Draw_Mirror_Frame(tw, drawer, Frame_Tower_In_Water(ew), a_ground, cliprect, a_low - DECK_ROWS, alt_brightness);
		}

		Draw_Tw_Frame(tw, drawer, Frame_Shadow(ew), a_ground, cliprect, a_low, ZGRAD_GROUND, alt_brightness, true, true, 1.0f);

		// Solid tower legs and bars (write depth).
		if (!ar.IsBank) {
			int const f_under = Frame_Leg_Far_Under(ew);
			Draw_Tw_Frame(tw, drawer, f_under, a_ground, cliprect, Upright_Depth(tw, f_under, GROUND_UNDER_BRACE, 0, a_low, 0), ZGRAD_90DEG, alt_brightness, false, true, 1.0f);
		}
		int const f_far = ar.IsBank ? Frame_Leg_Far_Bank(ew) : Frame_Leg_Far(ew);
		Draw_Tw_Frame(tw, drawer, f_far, a_ground, cliprect, Upright_Depth(tw, f_far, GROUND_FAR_LEG, DECK_ROWS, a_low, 0), ZGRAD_90DEG, alt_brightness, false, true, 1.0f);

		// The pier carries a full span cell between the rear pillar and the front one.
		ShapeSet const * const deck = ar.IsWet && !ar.IsBank ? Deck_Shapes() : nullptr;
		if (deck != nullptr) {
			int const frame = ew ? OVERLAYDATA_BRIDGE_EW_FULL1 : OVERLAYDATA_BRIDGE_NS_FULL1;
			Point2D const center = a_ground - Point2D(0, (ew ? ISO_TILE_PIXEL_H / 2 : ISO_TILE_PIXEL_H) + 1);
			GpuSprite_Set_Deck(2);
			Draw_Shape(*LogicalSurface, *drawer, deck, frame, center, cliprect,
				ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZWRITE), 0, a_low - DECK_ROWS, ZGRAD_GROUND, alt_brightness);
			GpuSprite_Set_Deck(0);
		}

		// A shadow must test just above the pavement without blocking the rear pillar through the rail.
		Draw_Tw_Frame(tw, drawer, Frame_Shadow_Road(ew), a_ground, cliprect, a_low - DECK_ROWS - 1, ZGRAD_GROUND, alt_brightness, true, false, 1.0f);

		int const f_head = Frame_Head(ew);
		Begin_Susp_Emissive(Suspension_Night_Level());
		Draw_Tw_Frame(tw, drawer, f_head, a_ground, cliprect, Upright_Depth(tw, f_head, GROUND_HEAD, 0, a_low, 0), ZGRAD_90DEG, alt_brightness, false, true, 1.0f);
		End_Susp_Emissive();

		int const f_near = ar.IsBank ? Frame_Leg_Near_Bank(ew) : Frame_Leg_Near(ew);
		Draw_Tw_Frame(tw, drawer, f_near, a_ground, cliprect, Upright_Depth(tw, f_near, GROUND_NEAR, 0, a_low, 0), ZGRAD_90DEG, alt_brightness, false, true, 1.0f);
	}

	// Painted cable link shadows for this deck cell (and left anchor link on cell 0).
	if (dr.Kind != SpanKind::PLAIN) {
		for (int side = 0; side < 2; side++) {
			double const dt = (side == 0 ? LINE_FAR_T : LINE_NEAR_T) - 1.5;
			Point2D const p_left = deck_ground + Map_Shift_Px(ew, -1.0, dt, 0.0);
			Draw_Tw_Frame(tw, drawer, Frame_Link_Shadow(ew, dr.LeftSlope), p_left, cliprect, low, ZGRAD_GROUND, alt_brightness, true, true, 1.0f);
			if (dr.CellIndex == dr.SpanLength - 1) {
				Point2D const p_right = deck_ground + Map_Shift_Px(ew, 0.0, dt, 0.0);
				Draw_Tw_Frame(tw, drawer, Frame_Link_Shadow(ew, dr.RightSlope), p_right, cliprect, low, ZGRAD_GROUND, alt_brightness, true, true, 1.0f);
			}
		}
	}

	GpuSprite_Set_Deck(0);
}


void Suspension::Draw_Late(Rect const & cliprect)
{
	if (_DeckOrder.empty() || !cliprect.Is_Valid() || TacticalMap == NULL) {
		return;
	}
	if (Suspension3D::Ready()) {
		// What the walk over the overlays has not reached: something else lies on the ground under a fallen span, or its cell is out of view.
		for (int const key : _DeckOrder) {
			DeckRecord const & dr = _Decks[key];
			if (!Map.In_Radar(dr.At) || !Intersect(cliprect, Render_Rect(Cell_Ground_Point(dr.At, dr.ValleyHeight, cliprect) + cliprect.Top_Left())).Is_Valid()) {
				continue;
			}
			LightConvertClass * drawer = NULL;
			int alt_brightness = 0;
			Setup_Cell_Drawer(Map[dr.At], drawer, alt_brightness);
			if (drawer != NULL) {
				CrossingData const & cd = _Crossings[static_cast<size_t>(dr.CrossingIndex)];
				Point2D xpoint;
				TacticalMap->Coord_To_Pixel(Coord_Whole(dr.At), xpoint);
				xpoint.X -= ISO_TILE_PIXEL_W / 2;
				Suspension3D::Draw(Map[dr.At], xpoint, cliprect, *drawer, alt_brightness, dr, cd.Anchors, cd.FirstDeck, cd.TotalU);
			}
		}
		return;
	}
	ShapeSet const * const tw = Tower_Shapes();
	if (tw == NULL) {
		return;
	}

	TheaterArtScope const theater_art(true);

	// Order: far side (100% alpha) -> near rail -> near side (75% alpha).
	// Every draw in the late pass is upright art (no deck tag) testing depth with NO depth write.
	auto draw_side = [&](int side) {
		bool const is_near = (side == 1);
		float const alpha = is_near ? 0.75f : 1.0f;
		double const dt = (is_near ? LINE_NEAR_T : LINE_FAR_T) - 1.5;
		int const ground_row = is_near ? GROUND_NEAR : GROUND_FAR;
		int const base_h = is_near ? 0 : DECK_ROWS;

		for (int const key : _DeckOrder) {
			DeckRecord const & dr = _Decks[key];
			CrossingData const & cd = _Crossings[static_cast<size_t>(dr.CrossingIndex)];
			if (!Map.In_Radar(dr.At)) {
				continue;
			}
			Point2D const deck_ground = Cell_Ground_Point(dr.At, dr.ValleyHeight, cliprect);
			Rect const reach = Render_Rect(deck_ground + cliprect.Top_Left());
			if (!Intersect(cliprect, reach).Is_Valid()) {
				continue;
			}
			CellClass & cell = Map[dr.At];
			LightConvertClass * drawer = NULL;
			int alt_brightness = 0;
			Setup_Cell_Drawer(cell, drawer, alt_brightness);
			if (drawer == NULL) {
				continue;
			}

			bool const ew = dr.IsEastWest;
			int const low = -2 - LEVEL_PIXEL_H_1 * dr.ValleyHeight;
			bool const standing = Is_Deck_Standing(dr.At);

			// Stays & low bents on owned anchors.
			for (int ai = 0; ai < dr.DrawAnchorCount; ai++) {
				AnchorRecord const & ar = cd.Anchors[static_cast<size_t>(dr.DrawAnchorIdx[ai])];
				if (ar.End == EndKind::NONE) {
					continue;
				}
				Point2D const a_ground = Cell_Ground_Point(ar.At, ar.BankHeight, cliprect);
				int const a_low = -2 - LEVEL_PIXEL_H_1 * ar.BankHeight;
				if (ar.End == EndKind::STAY) {
					int const f = Frame_Stay(ew, ar.IsFirst, is_near);
					int const stay_ground = ground_row + (ar.IsLast ? 38 : (is_near ? 2 : 0));
					Draw_Tw_Frame(tw, drawer, f, a_ground, cliprect, Upright_Depth(tw, f, stay_ground, base_h, a_low, 0), ZGRAD_90DEG, alt_brightness, false, false, alpha);
				} else if (ar.End == EndKind::ANCHOR) {
					int const fb = Frame_Bent(ew, is_near);
					int const fc = Frame_Bent_Cable(ew, ar.IsFirst, is_near);
					int const bc_ground = ground_row + (ar.IsLast ? 14 : 0);
					Draw_Tw_Frame(tw, drawer, fb, a_ground, cliprect, Upright_Depth(tw, fb, ground_row, base_h, a_low, 0), ZGRAD_90DEG, alt_brightness, false, false, 1.0f);
					Draw_Tw_Frame(tw, drawer, fc, a_ground, cliprect, Upright_Depth(tw, fc, bc_ground, base_h, a_low, 0), ZGRAD_90DEG, alt_brightness, false, false, alpha);
				}
			}

			if (dr.Kind == SpanKind::PLAIN) {
				continue;
			}

			// Cable link from left post of this deck cell (and from centre to right anchor on last cell of span).
			// Pass `-shift.Y` so Upright_Depth does not double-count `(du + dt) * 12` from Map_Shift_Px.
			int const elev_left = DECK_ROWS + dr.LeftHeight;
			Point2D const shift_left = Map_Shift_Px(ew, -1.0, dt, elev_left);
			Point2D const p_left = deck_ground + shift_left;
			int const fl = Frame_Link(ew, dr.LeftSlope);
			int const link_left_ground = ground_row - 6;
			Draw_Tw_Frame(tw, drawer, fl, p_left, cliprect, Upright_Depth(tw, fl, link_left_ground, base_h, low, -shift_left.Y), ZGRAD_90DEG, alt_brightness, false, false, alpha);
			if (dr.CellIndex == dr.SpanLength - 1) {
				int const elev_right = DECK_ROWS + dr.RightHeight;
				Point2D const shift_right = Map_Shift_Px(ew, 0.0, dt, elev_right);
				Point2D const p_right = deck_ground + shift_right;
				int const fr = Frame_Link(ew, dr.RightSlope);
				bool const to_tower = (dr.RightHeight + dr.RightSlope >= SADDLE_ROWS);
				int const link_right_ground = ground_row + (to_tower ? (is_near ? 14 : 12) : 6);
				Draw_Tw_Frame(tw, drawer, fr, p_right, cliprect, Upright_Depth(tw, fr, link_right_ground, base_h, low, -shift_right.Y), ZGRAD_90DEG, alt_brightness, false, false, alpha);
			}

			// Hanger (intact or torn), moss drape, and necklace lamp bulb.
			if (dr.HasHanger) {
				int const h = dr.RightHeight;
				bool const damaged = standing && (cell.OverlayData == (ew ? OVERLAYDATA_BRIDGE_EW_DAMAGED : OVERLAYDATA_BRIDGE_NS_DAMAGED));
				bool const torn = (!standing && dr.Kind == SpanKind::MAIN) || damaged;
				if (torn) {
					int const elev = DECK_ROWS + h;
					Point2D const shift_h = Map_Shift_Px(ew, 0.0, dt, elev);
					Point2D const ph = deck_ground + shift_h;
					int const ft = Frame_Hanger_Torn(h, dr.CellIndex);
					Draw_Tw_Frame(tw, drawer, ft, ph, cliprect, Upright_Depth(tw, ft, ground_row, base_h, low, -shift_h.Y), ZGRAD_90DEG, alt_brightness, false, false, alpha);
				} else {
					Point2D const shift_h = Map_Shift_Px(ew, 0.0, dt, DECK_ROWS);
					Point2D const ph = deck_ground + shift_h;
					int const fh = Frame_Hanger(h);
					int const hanger_ground = is_near ? GROUND_NEAR : (GROUND_FAR_LEG - 1);
					Draw_Tw_Frame(tw, drawer, fh, ph, cliprect, Upright_Depth(tw, fh, hanger_ground, base_h, low, -shift_h.Y), ZGRAD_90DEG, alt_brightness, false, false, alpha);
				}
				if ((dr.CellIndex % 3) == 0) {
					int const elev = DECK_ROWS + h;
					Point2D const shift_m = Map_Shift_Px(ew, 0.0, dt, elev);
					Point2D const pm = deck_ground + shift_m;
					int const fm = Frame_Moss(dr.CellIndex);
					Draw_Tw_Frame(tw, drawer, fm, pm, cliprect, Upright_Depth(tw, fm, ground_row, base_h, low, -shift_m.Y), ZGRAD_90DEG, alt_brightness, false, false, 0.9f);
				}
				int const elev_lamp = DECK_ROWS + h;
				Point2D const shift_l = Map_Shift_Px(ew, 0.0, dt, elev_lamp);
				Point2D const pl = deck_ground + shift_l;
				int const lstate = torn ? 0 : Lamp_State(dr.CellIndex, is_near);
				int const flamp = (lstate == 0) ? Frame_Lamp_Out() : (lstate == 1) ? Frame_Lamp_Weak() : Frame_Lamp_Lit();
				if (lstate != 0) {
					Begin_Susp_Emissive(Suspension_Night_Level());
				}
				Draw_Tw_Frame(tw, drawer, flamp, pl, cliprect, Upright_Depth(tw, flamp, ground_row, base_h, low, -shift_l.Y), ZGRAD_90DEG, alt_brightness, false, false, 1.0f);
				if (lstate != 0) {
					End_Susp_Emissive();
				}
			}

			// Street lamp posts every 4 cells (alternating near/far side), clear of towers.
			int const k = dr.GlobalU;
			if (Is_Lamp_Post_Slot(k, cd.TotalU, is_near)) {
				bool clear = true;
				for (AnchorRecord const & ar : cd.Anchors) {
					int const au = ar.IsEastWest ? (ar.At.X - cd.FirstDeck.X) : (ar.At.Y - cd.FirstDeck.Y);
					if (!Lamp_Post_Clear_Of_Anchor(k, au)) {
						clear = false;
						break;
					}
				}
				if (clear && standing) {
					Point2D const pp = deck_ground + Map_Shift_Px(ew, LAMP_HEAD_DU, 0.0, 0.0);
					int const fp = Frame_Lamp_Post(ew, is_near);
					int const lamp_ground_row = is_near ? GROUND_NEAR : GROUND_FAR_LEG;
					Begin_Susp_Emissive(Suspension_Night_Level());
					Draw_Tw_Frame(tw, drawer, fp, pp, cliprect, Upright_Depth(tw, fp, lamp_ground_row, base_h, low, 0), ZGRAD_90DEG, alt_brightness, false, false, 1.0f);
					End_Susp_Emissive();
				}
			}
		}
	};

	// 1. Far cables, hangers, stays, bents, lamp posts.
	draw_side(0);

	// 2. Near rail alone (no depth write so vehicle wheels are never slit or outlined).
	for (int const key : _DeckOrder) {
		DeckRecord const & dr = _Decks[key];
		if (!Map.In_Radar(dr.At)) {
			continue;
		}
		CrossingData const & cd = _Crossings[static_cast<size_t>(dr.CrossingIndex)];
		Point2D const deck_ground = Cell_Ground_Point(dr.At, dr.ValleyHeight, cliprect);
		Rect const reach = Render_Rect(deck_ground + cliprect.Top_Left());
		if (!Intersect(cliprect, reach).Is_Valid()) {
			continue;
		}
		CellClass & cell = Map[dr.At];
		LightConvertClass * drawer = NULL;
		int alt_brightness = 0;
		Setup_Cell_Drawer(cell, drawer, alt_brightness);
		if (drawer == NULL) {
			continue;
		}
		bool const ew = dr.IsEastWest;
		int const low = -2 - LEVEL_PIXEL_H_1 * dr.ValleyHeight;

		// Owned pier and bank end anchors draw the same late-pass near rail so vehicles never clip over them.
		for (int ai = 0; ai < dr.DrawAnchorCount; ai++) {
			AnchorRecord const & ar = cd.Anchors[static_cast<size_t>(dr.DrawAnchorIdx[ai])];
			Point2D const a_ground = Cell_Ground_Point(ar.At, ar.BankHeight, cliprect);
			Point2D const rail_ground = ar.IsBank ? (a_ground + Map_Shift_Px(ew, ar.IsFirst ? 0.40 : -0.40, 0.0, 0.0)) : a_ground;
			int const a_low = -2 - LEVEL_PIXEL_H_1 * ar.BankHeight;
			int const fa_rail = Frame_Rail(ew, 0);
			Draw_Tw_Frame(tw, drawer, fa_rail, rail_ground, cliprect, Upright_Depth(tw, fa_rail, GROUND_RAIL, 0, a_low, 0), ZGRAD_90DEG, alt_brightness, false, false, 1.0f);
		}

		bool const standing = Is_Deck_Standing(dr.At);
		bool const is_main = (dr.Kind == SpanKind::MAIN);
		if (!standing && is_main && dr.CellIndex >= 2 && dr.CellIndex <= dr.SpanLength - 3) {
			continue;
		}
		bool const hurt = standing && (cell.OverlayData == (ew ? OVERLAYDATA_BRIDGE_EW_DAMAGED : OVERLAYDATA_BRIDGE_NS_DAMAGED));
		int f_rail = Frame_Rail(ew, dr.CellIndex);
		if (!standing && is_main && dr.CellIndex == 0) {
			f_rail = Frame_Rail_Torn(ew, true);
		} else if (!standing && is_main && dr.CellIndex == dr.SpanLength - 1) {
			f_rail = Frame_Rail_Torn(ew, false);
		} else if (hurt) {
			f_rail = Frame_Rail_Hurt(ew, dr.CellIndex);
		}
		Draw_Tw_Frame(tw, drawer, f_rail, deck_ground, cliprect, Upright_Depth(tw, f_rail, GROUND_RAIL, 0, low, 0), ZGRAD_90DEG, alt_brightness, false, false, 1.0f);
	}

	// 3. Near cables, hangers, stays, bents, lamp posts (75% opacity).
	draw_side(1);
}


void Suspension::Collect_Night_Lights(float night, float zpx, void (*add_light)(GpuWorldLight const &, void const *))
{
	if (_Crossings.empty() || TacticalMap == NULL || add_light == NULL || night <= 0.0f || zpx <= 0.0f) {
		return;
	}

	auto const view_x = [](float x, float y) { return (x - y) * (24.0f / 256.0f) - static_cast<float>(TacticalMap->TacPixelX); };
	auto const view_row = [](float x, float y) { return (x + y) * (12.0f / 256.0f) - static_cast<float>(TacticalMap->TacPixelY); };
	auto const shift_world = [](float cx, float cy, bool ew, double du, double dt, float & ox, float & oy) {
		ox = cx + static_cast<float>((ew ? du : dt) * static_cast<double>(CELL_LEPTON));
		oy = cy + static_cast<float>((ew ? dt : du) * static_cast<double>(CELL_LEPTON));
	};
	auto const in_view = [&](float sx, float sy, float margin) {
		return sx >= -margin && sy >= -margin
			&& sx <= static_cast<float>(TacticalRect.Width) + margin
			&& sy <= static_cast<float>(TacticalRect.Height) + margin;
	};
	auto const emit_flare = [&](float fx, float fy, float fz, float halo_r, float hr, float hg, float hb, float hstr,
		float core_r, float cr, float cg, float cb, float cstr) {
		if (!in_view(fx, fy, halo_r + 16.0f)) {
			return;
		}
		GpuWorldLight flare;
		flare.Kind = GPU_LIGHT_FLARE;
		// Sprite offsets are continuous. The light shader counts pixel centres from zero.
		flare.X = fx - 0.5f;
		flare.Y = fy - 0.5f;
		flare.Z = fz;
		flare.Reach = halo_r;
		flare.R = hr * hstr;
		flare.G = hg * hstr;
		flare.B = hb * hstr;
		add_light(flare, NULL);
		flare.Reach = core_r;
		flare.R = cr * cstr;
		flare.G = cg * cstr;
		flare.B = cb * cstr;
		add_light(flare, NULL);
	};

	float const lamp_pool_reach = 1.85f * static_cast<float>(CELL_LEPTON);

	// 1. Twin red aviation warning beacons on each tower crown (no tower flood pool).
	for (CrossingData const & cd : _Crossings) {
		bool const ew = cd.IsEastWest;
		for (AnchorRecord const & ar : cd.Anchors) {
			if (ar.Kind != PostKind::TOWER || !Map.In_Radar(ar.At)) {
				continue;
			}
			Coord const ac = Coord_Whole(ar.At);
			if (Map.Is_Shrouded_Apparent(ac)) {
				continue;
			}
			float const acx = static_cast<float>(ar.At.X * CELL_LEPTON + CELL_LEPTON / 2);
			float const acy = static_cast<float>(ar.At.Y * CELL_LEPTON + CELL_LEPTON / 2);
			float const base_z = static_cast<float>(ar.BankHeight * LEVEL_LEPTON_H);

			// The flares on Frame_Head must clear the front pillar cap at GROUND_NEAR.
			float const rows = static_cast<float>(TOP_ROWS);
			float const fz = view_row(acx, acy) + static_cast<float>(GROUND_NEAR) + rows / 3.0f + 14.0f;
			for (int side = 0; side < 2; side++) {
				bool const is_near = (side == 1);
				float tx = 0.0f, ty = 0.0f;
				shift_world(acx, acy, ew, 0.0, is_near ? NECKLACE_DT_NEAR : NECKLACE_DT_FAR, tx, ty);
				emit_flare(view_x(tx, ty), view_row(tx, ty) - base_z * zpx - rows, fz,
					9.5f, 1.00f, 0.10f, 0.06f, 0.40f * night,
					3.0f, 1.00f, 0.36f, 0.24f, 0.86f * night);
			}
		}
	}

	// 2. Street lamp posts (roadway pools + head flares) and cable necklace bulbs.
	for (int const key : _DeckOrder) {
		DeckRecord const & dr = _Decks[key];
		if (!Map.In_Radar(dr.At) || !Is_Deck_Standing(dr.At)) {
			continue;
		}
		Coord const dc = Coord_Whole(dr.At);
		if (Map.Is_Shrouded_Apparent(dc)) {
			continue;
		}
		CrossingData const & cd = _Crossings[static_cast<size_t>(dr.CrossingIndex)];
		bool const ew = dr.IsEastWest;
		float const dcx = static_cast<float>(dr.At.X * CELL_LEPTON + CELL_LEPTON / 2);
		float const dcy = static_cast<float>(dr.At.Y * CELL_LEPTON + CELL_LEPTON / 2);
		float const base_z = static_cast<float>(dr.ValleyHeight * LEVEL_LEPTON_H);
		float const deck_z = base_z + static_cast<float>(BRIDGE_LEPTON_HEIGHT);
		bool const damaged = (Map[dr.At].OverlayData == (ew ? OVERLAYDATA_BRIDGE_EW_DAMAGED : OVERLAYDATA_BRIDGE_NS_DAMAGED));

		for (int side = 0; side < 2; side++) {
			bool const is_near = (side == 1);
			float const ground_row = static_cast<float>(is_near ? GROUND_NEAR : GROUND_FAR);
			float const base_h = is_near ? 0.0f : static_cast<float>(DECK_ROWS);

			if (Is_Lamp_Post_Slot(dr.GlobalU, cd.TotalU, is_near)) {
				bool clear = true;
				for (AnchorRecord const & ar : cd.Anchors) {
					int const au = ar.IsEastWest ? (ar.At.X - cd.FirstDeck.X) : (ar.At.Y - cd.FirstDeck.Y);
					if (!Lamp_Post_Clear_Of_Anchor(dr.GlobalU, au)) {
						clear = false;
						break;
					}
				}
				if (clear) {
					float px = 0.0f, py = 0.0f;
					shift_world(dcx, dcy, ew, LAMP_HEAD_DU, is_near ? LAMP_POOL_DT_NEAR : LAMP_POOL_DT_FAR, px, py);
					float const margin = lamp_pool_reach * (33.94f / static_cast<float>(CELL_LEPTON)) + 96.0f;
					if (in_view(view_x(px, py), view_row(px, py) - deck_z * zpx, margin)) {
						GpuWorldLight pool;
						pool.Kind = GPU_LIGHT_POINT;
						pool.Flags = GPU_LIGHT_PANEL;
						pool.X = px;
						pool.Y = py;
						pool.Z = deck_z + 150.0f;
						pool.Reach = lamp_pool_reach;
						pool.KZ = 1.25f;
						pool.DirX = ew ? 0.0f : (is_near ? -1.0f : 1.0f);
						pool.DirY = ew ? (is_near ? -1.0f : 1.0f) : 0.0f;
						pool.R = 1.00f * (0.82f * night);
						pool.G = 0.68f * (0.82f * night);
						pool.B = 0.26f * (0.82f * night);
						pool.ShadowZ = pool.Z;
						pool.Clear = 64.0f;
						add_light(pool, NULL);
					}

					float hx = 0.0f, hy = 0.0f;
					shift_world(dcx, dcy, ew, LAMP_HEAD_DU, is_near ? LAMP_HEAD_DT_NEAR : LAMP_HEAD_DT_FAR, hx, hy);
					float const rows = static_cast<float>(LAMP_HEAD_ROWS);
					float const fz = view_row(dcx, dcy) + ground_row + (rows - base_h) / 3.0f + 16.0f;
					emit_flare(view_x(hx, hy), view_row(hx, hy) - base_z * zpx - rows, fz,
						12.0f, 1.00f, 0.56f, 0.14f, 0.34f * night,
						3.8f, 1.00f, 0.74f, 0.28f, 0.88f * night);
				}
			}

			if (dr.Kind != SpanKind::PLAIN && dr.HasHanger && !damaged) {
				int const lstate = Lamp_State(dr.CellIndex, is_near);
				if (lstate != 0) {
					// Use the same rounded screen offset as the hanger and its socket.
					float const rows = static_cast<float>(DECK_ROWS + dr.RightHeight);
					Point2D const socket = Map_Shift_Px(ew, 0.0, is_near ? NECKLACE_DT_NEAR : NECKLACE_DT_FAR, rows);
					float const bx = view_x(dcx, dcy) + static_cast<float>(socket.X);
					float const by = view_row(dcx, dcy) - base_z * zpx + static_cast<float>(socket.Y);
					float const fz = view_row(dcx, dcy) + ground_row + (rows - base_h) / 3.0f + 16.0f;
					if (lstate == 2) {
						emit_flare(bx, by, fz,
							6.0f, 1.00f, 0.64f, 0.25f, 0.24f * night,
							2.2f, 1.00f, 0.82f, 0.51f, 0.70f * night);
					} else {
						emit_flare(bx, by, fz,
							4.5f, 1.00f, 0.64f, 0.25f, 0.12f * night,
							1.6f, 1.00f, 0.82f, 0.51f, 0.35f * night);
					}
				}
			}
		}
	}
}


void Suspension::Query_Air_Lift(Coord const & air_pos, int air_px, int agl_px, int fl_px, int & lift)
{
	if (_Crossings.empty() || TacticalMap == NULL) {
		return;
	}
	int const reach = 20 * CELL_LEPTON_W;
	for (CrossingData const & cd : _Crossings) {
		for (AirEntry const & ae : cd.AirCells) {
			int const x0 = ae.At.X * CELL_LEPTON_W;
			int const y0 = ae.At.Y * CELL_LEPTON_H;
			if (std::abs(x0 - int(air_pos.X)) > reach || std::abs(y0 - int(air_pos.Y)) > reach) {
				continue;
			}
			// Across the bridge: T -0.25..2.25 around deck cell (deck cell is T 1..2).
			int const fx0 = ae.IsEastWest ? x0 : (x0 - (5 * CELL_LEPTON_W) / 4);
			int const fy0 = ae.IsEastWest ? (y0 - (5 * CELL_LEPTON_H) / 4) : y0;
			int const fx1 = ae.IsEastWest ? (x0 + CELL_LEPTON_W) : (x0 + (5 * CELL_LEPTON_W) / 4);
			int const fy1 = ae.IsEastWest ? (y0 + (5 * CELL_LEPTON_H) / 4) : (y0 + CELL_LEPTON_H);
			int const top_px = TacticalMap->Z_Lepton_To_Pixel(ae.ValleyHeight * LEVEL_LEPTON_H) + ae.RowsAboveValley;
			int const dist = AirClear::Footprint_Distance(air_pos.X, air_pos.Y, fx0, fy0, fx1, fy1);
			lift = std::max(lift, AirClear::Lift_For(air_px, agl_px, fl_px, top_px, dist));
		}
	}
}


void Suspension::Query_Air_Clamp(Coord const & air_pos, int air_px, int lift,
	int & clamp, int & guard, Point2D const & ref,
	int box_l, int box_t, int box_r, int box_b)
{
	if (_Crossings.empty() || TacticalMap == NULL) {
		return;
	}
	int const reach = 20 * CELL_LEPTON_W;
	for (CrossingData const & cd : _Crossings) {
		for (AirEntry const & ae : cd.AirCells) {
			int const x0 = ae.At.X * CELL_LEPTON_W;
			int const y0 = ae.At.Y * CELL_LEPTON_H;
			if (std::abs(x0 - int(air_pos.X)) > reach || std::abs(y0 - int(air_pos.Y)) > reach) {
				continue;
			}
			Point2D const at = TacticalMap->Coord_To_Pixel_Absolute(Coord_Whole(ae.At)) + Point2D(0, ISO_TILE_PIXEL_H / 2 - LEVEL_PIXEL_H_1 * ae.ValleyHeight);
			int const art_l = at.X - 64;
			int const art_r = at.X + 64;
			int const art_b = at.Y + GROUND_NEAR;
			int const art_t = at.Y - ae.RowsAboveValley;
			if (!AirClear::Boxes_Overlap(box_l, box_t, box_r, box_b, art_l, art_t, art_r, art_b)) {
				continue;
			}
			int const air_xy = int(air_pos.X) + int(air_pos.Y);
			int const fx0 = ae.IsEastWest ? x0 : (x0 - (5 * CELL_LEPTON_W) / 4);
			int const fy0 = ae.IsEastWest ? (y0 - (5 * CELL_LEPTON_H) / 4) : y0;
			int const fx1 = ae.IsEastWest ? (x0 + CELL_LEPTON_W) : (x0 + (5 * CELL_LEPTON_W) / 4);
			int const fy1 = ae.IsEastWest ? (y0 + (5 * CELL_LEPTON_H) / 4) : (y0 + CELL_LEPTON_H);
			int const front_xy = fx1 + fy1;
			int const zadjust = -LEVEL_PIXEL_H_1 * ae.ValleyHeight - 2;
			if (!AirClear::Must_Win(air_px + lift, TacticalMap->Z_Lepton_To_Pixel(ae.ValleyHeight * LEVEL_LEPTON_H) + ae.RowsAboveValley, air_xy, front_xy)) {
				if (air_xy < fx0 + fy0 && ae.IsTower) {
					guard = std::max(guard, AirClear::Guard_For(ref.Y, art_b, zadjust));
				}
				continue;
			}
			int const nearness = AirClear::Structure_Nearness(art_b, art_b, zadjust, std::max(box_t, art_t));
			clamp = std::min(clamp, AirClear::Clamp_For(ref.Y, nearness));
		}
	}
}
