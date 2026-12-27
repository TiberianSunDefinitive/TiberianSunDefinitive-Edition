/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies SuspensionMath (suspension_math.h) against work/pnw/suspension/suspension_set.json,
// tile set 180 twin mapping (halfcliff.h), and thin-slab Deck_Cover / Deck_Shelter math (sunshadow.h).

#include "halfcliff.h"
#include "sunshadow.h"
#include "suspension_math.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Vec_Eq(std::vector<int> const & a, std::vector<int> const & b)
{
	return a == b;
}

int main()
{
	using namespace SuspensionMath;

	// 1. Span eligibility (12..30, side spans >= 3).
	Check(!Hangs({11})[0], "span 11 does not hang");
	Check(Hangs({12})[0] && Hangs({30})[0], "spans 12 and 30 hang");
	Check(!Hangs({31})[0], "span 31 does not hang");
	Check(Hangs({3, 12, 3}) == std::vector<bool>({false, true, false}), "side spans of 3 allow main span 12");
	Check(Hangs({2, 12, 3}) == std::vector<bool>({false, false, false}), "side span of 2 blocks main span");

	// 2. Main span cable curves and link slopes against suspension_set.json.
	CrossingPlan c12;
	Check(Build_Crossing({12}, c12), "crossing [12] builds");
	Check(Vec_Eq(c12.Spans[0].Heights, {126, 92, 64, 42, 25, 14, 8, 8, 14, 25, 42, 64, 92, 126}),
		"span 12 cable heights match suspension_set.json");
	Check(Vec_Eq(c12.Spans[0].Links, {-34, -28, -22, -17, -11, -6, 0, 6, 11, 17, 22, 28, 34}),
		"span 12 link slopes match suspension_set.json");
	Check(c12.Ends[0] == EndKind::STAY && c12.Ends[1] == EndKind::STAY, "span 12 bank ends are stays");

	CrossingPlan c16;
	Check(Build_Crossing({16}, c16), "crossing [16] builds");
	Check(Vec_Eq(c16.Spans[0].Heights, {126, 100, 77, 57, 41, 28, 18, 11, 8, 8, 11, 18, 28, 41, 57, 77, 100, 126}),
		"span 16 cable heights match suspension_set.json");
	Check(Vec_Eq(c16.Spans[0].Links, {-26, -23, -20, -16, -13, -10, -7, -3, 0, 3, 7, 10, 13, 16, 20, 23, 26}),
		"span 16 link slopes match suspension_set.json");

	CrossingPlan c24;
	Check(Build_Crossing({24}, c24), "crossing [24] builds");
	Check(Vec_Eq(c24.Spans[0].Heights, {126, 108, 92, 77, 64, 52, 42, 33, 26, 20, 16, 13, 12, 12, 13, 16, 20, 26, 33, 42, 52, 64, 77, 92, 108, 126}),
		"span 24 cable heights match suspension_set.json");

	// All spans 12..30 satisfy height/slope invariants.
	bool curves_ok = true;
	for (int n = SHORTEST; n <= LONGEST; n++) {
		CrossingPlan c;
		curves_ok = curves_ok && Build_Crossing({n}, c);
		SpanPlan const & sp = c.Spans[0];
		curves_ok = curves_ok && static_cast<int>(sp.Heights.size()) == n + 2
			&& static_cast<int>(sp.Links.size()) == n + 1
			&& sp.Heights.front() == SADDLE_ROWS && sp.Heights.back() == SADDLE_ROWS;
		for (int k = 1; k <= n; k++) {
			curves_ok = curves_ok && sp.Heights[k] >= LOW_ROWS && sp.Heights[k] <= SADDLE_ROWS;
		}
		for (int d : sp.Links) {
			curves_ok = curves_ok && d >= -STEEPEST && d <= STEEPEST;
		}
	}
	Check(curves_ok, "all main spans 12..30 stay within [LOW, SADDLE] and [-40, +40]");

	// Side span beside main 12.
	CrossingPlan c5_12_6;
	Check(Build_Crossing({5, 12, 6}, c5_12_6), "crossing [5, 12, 6] builds");
	Check(c5_12_6.Ends[0] == EndKind::ANCHOR && c5_12_6.Ends[1] == EndKind::ANCHOR, "side-span ends are low bents/anchors");
	Check(c5_12_6.Posts[0].Kind == PostKind::BENT && c5_12_6.Posts[1].Kind == PostKind::TOWER
		&& c5_12_6.Posts[2].Kind == PostKind::TOWER && c5_12_6.Posts[3].Kind == PostKind::BENT, "posts for [5, 12, 6]");
	Check(c5_12_6.Spans[0].Kind == SpanKind::SIDE && c5_12_6.Spans[1].Kind == SpanKind::MAIN && c5_12_6.Spans[2].Kind == SpanKind::SIDE,
		"span kinds for [5, 12, 6]");

	// 3. Air_Tops includes stays behind bank towers and full tower crown (178).
	auto const tops12 = Air_Tops(c12);
	Check(tops12.size() == 20, "air_tops([12]) has 2 anchors + 12 deck + 6 stay cells");
	Check(tops12[0] == std::make_pair(-4, 62) && tops12[1] == std::make_pair(-3, 107) && tops12[2] == std::make_pair(-2, 152)
		&& tops12[3] == std::make_pair(-1, 178) && tops12[4] == std::make_pair(0, 157) && tops12[5] == std::make_pair(1, 126)
		&& tops12[10] == std::make_pair(6, 59) && tops12[15] == std::make_pair(11, 157),
		"left backstay, tower crown, and span-12 deck heights match layout.py");
	Check(tops12[16] == std::make_pair(12, 178) && tops12[17] == std::make_pair(13, 152)
		&& tops12[18] == std::make_pair(14, 107) && tops12[19] == std::make_pair(15, 62),
		"right tower crown & backstay heights match layout.py");
	auto const tops_5_12_6 = Air_Tops(c5_12_6);
	Check(tops_5_12_6.size() == 27 && tops_5_12_6[0] == std::make_pair(-1, 57) && tops_5_12_6[6] == std::make_pair(5, 178)
		&& tops_5_12_6[19] == std::make_pair(18, 178) && tops_5_12_6[26] == std::make_pair(25, 57),
		"air_tops([5, 12, 6]) matches suspension_set.json");

	// 4. Exact SUSPTW frame index map (536 frames, matching suspension_set.json).
	Check(Frame_Leg_Near(true) == 0 && Frame_Leg_Near_Bank(true) == 1 && Frame_Head(true) == 4
		&& Frame_Shadow(true) == 5 && Frame_Shadow_Road(true) == 6 && Frame_Tower_In_Water(true) == 11
		&& Frame_Leg_Far_Under(true) == 12 && Frame_Rail(true, 0) == 19 && Frame_Rail_Torn(true, false) == 26
		&& Frame_Edge_In_Water(true) == 27 && Frame_Lamp_Post(true, false) == 29, "EW structural frame indices");
	Check(Frame_Link(true, -40) == 30 && Frame_Link_Shadow(true, -40) == 31
		&& Frame_Link(true, 0) == 110 && Frame_Link(true, 40) == 190 && Frame_Link_Shadow(true, 40) == 191
		&& Frame_Tilt(true, 0) == 192 && Frame_Tilt(true, 3) == 195 && Frame_Sunk(true, 0) == 196 && Frame_Sunk(true, 2) == 198,
		"EW link, tilt, and sunk frame indices");
	Check(Frame_Leg_Near(false) == 199 && Frame_Tower_In_Water(false) == 210 && Frame_Leg_Far_Under(false) == 211
		&& Frame_Rail(false, 0) == 218 && Frame_Link(false, -40) == 229 && Frame_Link(false, 0) == 309
		&& Frame_Link_Shadow(false, 40) == 390 && Frame_Tilt(false, 0) == 391 && Frame_Sunk(false, 2) == 397,
		"NS frame indices");
	Check(Frame_Hanger(8) == 398 && Frame_Hanger(126) == 516
		&& Frame_Hanger_Torn(8, 0) == 517 && Frame_Hanger_Torn(75, 2) == 528
		&& Frame_Lamp_Lit() == 529 && Frame_Lamp_Weak() == 530 && Frame_Lamp_Out() == 531
		&& Frame_Moss(0) == 532 && Frame_Moss(3) == 535 && Frame_Moss(3) + 1 == TW_FRAMES,
		"shared hanger, torn hanger, lamp, and moss frame indices total 536");
	int shadow_count = 0;
	for (int f = 0; f < TW_FRAMES; f++) {
		if (Is_Shadow_Frame(f)) {
			shadow_count++;
		}
	}
	Check(shadow_count == 166, "SUSPTW shadow frame count is 166 (2 * (2 + 81))");

	// 5. Random layout chooser.
	int p0 = -1, p1 = -1;
	auto const always = [](int) { return true; };
	Check(Random_Layout(11, always, p0, p1) == -1 && Random_Layout(17, always, p0, p1) == -1 && Random_Layout(31, always, p0, p1) == -1,
		"random_layout declines gaps 11, 17..19, 31");
	Check(Random_Layout(12, always, p0, p1) == 0 && Random_Layout(16, always, p0, p1) == 0,
		"random_layout uses 1 span with bank towers for gaps 12..16");
	Check(Random_Layout(20, always, p0, p1) == 2 && p0 == 4 && p1 == 17,
		"random_layout(20) places piers at (4, 17) -> spans [3, 12, 3]");
	Check(Random_Layout(30, always, p0, p1) == 2 && p0 == 7 && p1 == 24,
		"random_layout(30) places piers at (7, 24) -> spans [6, 16, 6]");
	Check(Random_Layout(20, [](int at) { return at != 4; }, p0, p1) == -1,
		"random_layout(20) refuses when pier cell cannot stand");

	// 6. Tile set 180 registration and twins in halfcliff.h.
	Check(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SUSPENSION_BRIDGES].Set == TILE_SET
		&& HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SUSPENSION_BRIDGES].FirstTile == FIRST_TILE
		&& HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SUSPENSION_BRIDGES].Room == TILE_ROOM,
		"FURTHER_SUSPENSION_BRIDGES matches {180, 5100, 24}");
	bool twins_ok = true;
	for (int p = 0; p < TILE_COUNT; p++) {
		HalfCliff::PlainPiece const pp = HalfCliff::Plain_Piece(HalfCliff::FURTHER_SUSPENSION_BRIDGES, p);
		if (TWINS[p] >= 0) {
			twins_ok = twins_ok && pp.Set == HalfCliff::PlainSet::NARROW_BRIDGE && pp.Piece == TWINS[p];
		} else {
			twins_ok = twins_ok && pp.Set == HalfCliff::PlainSet::NONE;
		}
	}
	Check(twins_ok, "set 180 twins match TWINS table piece by piece");

	// 7. Thin-slab SunShadow Deck_Cover / Deck_Shelter encoding.
	uint16_t const raw_thick = SunShadow::Pack_Deck_Code(SunShadow::Fine_Code(SunShadow::BRIDGE_LEPTONS), false);
	uint16_t const raw_thin = SunShadow::Pack_Deck_Code(SunShadow::Fine_Code(SunShadow::BRIDGE_LEPTONS), true);
	Check(!SunShadow::Deck_Code_Is_Thin(raw_thick) && SunShadow::Deck_Code_Is_Thin(raw_thin)
		&& SunShadow::Deck_Code_Top(raw_thick) == SunShadow::BRIDGE_LEPTONS
		&& SunShadow::Deck_Code_Top(raw_thin) == SunShadow::BRIDGE_LEPTONS
		&& SunShadow::Pack_Deck_Code(0, true) == 0,
		"Pack_Deck_Code stores thin bit cleanly in bit 0 without altering height");

	// Under a thin slab at z = 200 (above thick underside 136, below thin underside 346):
	// thick returns 0, thin returns > 0!
	int const side = 16;
	std::vector<uint16_t> decks(side * side, 0), reach_thick(side * side, 0), reach_thin(side * side, 0);
	for (int x = 0; x < side; x++) {
		decks[8 * side + x] = 1;
		decks[9 * side + x] = 1;
	}
	std::fill(reach_thick.begin(), reach_thick.end(), raw_thick);
	std::fill(reach_thin.begin(), reach_thin.end(), raw_thin);
	SunShadow::Fine f_thick; f_thick.Side = side; f_thick.Decks = decks.data(); f_thick.DeckReach = reach_thick.data();
	SunShadow::Fine f_thin; f_thin.Side = side; f_thin.Decks = decks.data(); f_thin.DeckReach = reach_thin.data();
	SunShadow::State const noon = SunShadow::Make_State(true, 0.5f, 1.0f);
	float const cov_thick = SunShadow::Deck_Cover(f_thick, 8.5f, 7.5f, 200.0f, noon);
	float const cov_thin = SunShadow::Deck_Cover(f_thin, 8.5f, 7.5f, 200.0f, noon);
	float const sh_thick = SunShadow::Deck_Shelter(f_thick, 8.5f, 8.5f, 200.0f, noon);
	float const sh_thin = SunShadow::Deck_Shelter(f_thin, 8.5f, 8.5f, 200.0f, noon);
	Check(cov_thick == 0.0f && cov_thin > 0.5f, "thin slab shades z=200 where thick slab cuts out");
	Check(sh_thick == 0.0f && sh_thin > 0.0f, "thin slab shelters z=200 where thick slab cuts out");

	// Above thin underside (z = 340, 340 + 16 = 356 >= 346): returns 0.
	Check(SunShadow::Deck_Cover(f_thin, 8.5f, 7.5f, 340.0f, noon) == 0.0f, "thin slab excludes receivers above underside - bias");

	// 8. Night street lamp post placement and anchor clearance helpers.
	Check(!Is_Lamp_Post_Slot(1, 20, false) && !Is_Lamp_Post_Slot(1, 20, true), "lamp post excludes u < 2");
	Check(!Is_Lamp_Post_Slot(19, 20, false) && !Is_Lamp_Post_Slot(19, 20, true), "lamp post excludes u >= total_u - 1");
	Check(Is_Lamp_Post_Slot(2, 20, false) && !Is_Lamp_Post_Slot(2, 20, true), "lamp post u=2 is far side");
	Check(!Is_Lamp_Post_Slot(6, 20, false) && Is_Lamp_Post_Slot(6, 20, true), "lamp post u=6 is near side");
	Check(Is_Lamp_Post_Slot(10, 20, false) && !Is_Lamp_Post_Slot(10, 20, true), "lamp post u=10 is far side");
	Check(!Is_Lamp_Post_Slot(3, 20, false) && !Is_Lamp_Post_Slot(3, 20, true), "lamp post skips off-cadence slots");
	Check(!Lamp_Post_Clear_Of_Anchor(6, 6) && !Lamp_Post_Clear_Of_Anchor(6, 5) && Lamp_Post_Clear_Of_Anchor(6, 4),
		"lamp post clears tower anchors within 0.8 cells");

	// A cell projects to 24 columns in either orientation. Leave at least three
	// between a street lamp head and the nearest cable socket on its side.
	for (double dt : { LAMP_HEAD_DT_NEAR - NECKLACE_DT_NEAR, LAMP_HEAD_DT_FAR - NECKLACE_DT_FAR }) {
		double const x = LAMP_HEAD_DU - dt;
		Check(std::abs(x - std::round(x)) * 24.0 >= 3.0, "street lamp clears the cable sockets");
	}

	// 9. Stacking depth ordering invariants against SUSPBR/SUSPDK and deck vehicles.
	Check(GROUND_FAR_LEG < GROUND_HEAD && GROUND_HEAD + 3 <= GROUND_NEAR,
		"the portal clears the rear pillar and stays behind the near pillar across the three-row depth cycle");
	Check(GROUND_FAR_LEG < GROUND_FAR
		&& GROUND_UNDER_BRACE > GROUND_FAR && GROUND_UNDER_BRACE < GROUND_NEAR
		&& GROUND_RAIL < GROUND_NEAR && GROUND_RAIL > GROUND_UNDER_BRACE,
		"stacking depth constants preserve far_leg < far < under_brace < rail < near");

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
