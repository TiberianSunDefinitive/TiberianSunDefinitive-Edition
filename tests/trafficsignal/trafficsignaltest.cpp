/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for the pure-logic BC traffic signal and crossing state machine (trafficsignal.h).

#include "terrainlight.h"
#include "trafficsignal.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <utility>
#include <vector>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

namespace {

using namespace TrafficSignal;

// A few junctions and poles on an empty map.
struct Town
{
	std::vector<Site> Sites;
	std::map<std::pair<int, int>, Pole> Poles;

	void Junction(int x, int y, int width, char const * prefix, unsigned corners = 15)
	{
		static char const * const TOKYO[] = {"TKYSIGN01", "TKYSIGN02", "TKYSIGN03", "TKYSIGN04"};
		static char const * const NORTHWEST[] = {"PNWTRF01", "PNWTRF02", "PNWTRF03", "PNWTRF04"};
		bool const tokyo = std::strcmp(prefix, "TKYSIGN") == 0;
		Sites.push_back({x, y, width, width});
		for (int i = 0; i < 4; ++i) {
			if ((corners & (1u << i)) == 0) continue;
			int const px = CORNERS[i][0] < 0 ? x - 1 : x + width;
			int const py = CORNERS[i][1] < 0 ? y - 1 : y + width;
			// As in the rules: the first and the third pole say cycle_ns in Tokyo and cycle_ew in the Pacific Northwest.
			bool const ew = tokyo ? i % 2 == 1 : i % 2 == 0;
			Poles[{px, py}] = {ew ? Mode::CYCLE_EW : Mode::CYCLE_NS, tokyo ? TOKYO[i] : NORTHWEST[i]};
		}
	}

	auto Site_At() const
	{
		return [this](int x, int y) {
			for (Site const & site : Sites) {
				if (x >= site.X && x < site.X + site.Width && y >= site.Y && y < site.Y + site.Height) return site;
			}
			return Site();
		};
	}

	auto Pole_At() const
	{
		return [this](int x, int y) {
			auto const found = Poles.find({x, y});
			return found == Poles.end() ? Pole() : found->second;
		};
	}

	bool Car(int x, int y, int dx, int dy, int tick) const { return Car_Must_Wait(x, y, dx, dy, tick, Site_At(), Pole_At()); }
	bool Walker(int x, int y, int dx, int dy, int per_cell, int tick) const { return Walker_Must_Wait(x, y, dx, dy, per_cell, tick, Site_At(), Pole_At()); }

	// What the pole that a driver on this road looks at shows.
	int Shown(int px, int py, int tick) const
	{
		Pole const pole = Pole_At()(px, py);
		Site const site = Site_Of_Pole(pole, px, py, Site_At());
		return Cross_Signal(site.X, site.Y, pole.Kind == Mode::CYCLE_EW ? Axis::ALONG_X : Axis::ALONG_Y, tick).Frame;
	}
};


// The way a car comes in from each arm (east, north, west, south).
constexpr int INWARD[4][2] = {{-1, 0}, {0, 1}, {1, 0}, {0, -1}};


void Test_Every_Arm(char const * prefix, int width)
{
	Town town;
	int const x = 91;
	int const y = 130;
	town.Junction(x, y, width, prefix);
	bool cars_see_their_light = true, walkers_safe = true, walkers_get_over = true, inside_drives_on = true, both_go = false;
	for (int side = 0; side < 4; ++side) {
		int const dx = INWARD[side][0];
		int const dy = INWARD[side][1];
		bool walked = false;
		for (int lane = 0; lane < width; ++lane) {
			int const edge_x = dx > 0 ? x : dx < 0 ? x + width - 1 : x + lane;
			int const edge_y = dy > 0 ? y : dy < 0 ? y + width - 1 : y + lane;
			// The two poles whose arm lies across this road.
			int const first = dx != 0 ? 1 : 0;
			for (int tick = 0; tick < 2 * CROSS_CYCLE_TICKS; ++tick) {
				bool const wait = town.Car(edge_x - 2 * dx, edge_y - 2 * dy, dx, dy, tick);
				for (int i = first; i < 4; i += 2) {
					int const frame = town.Shown(CORNERS[i][0] < 0 ? x - 1 : x + width, CORNERS[i][1] < 0 ? y - 1 : y + width, tick);
					cars_see_their_light &= wait == (frame != 0);
				}
				inside_drives_on &= !town.Car(edge_x - dx, edge_y - dy, dx, dy, tick) && !town.Car(edge_x, edge_y, dx, dy, tick)
					&& !town.Car(edge_x - 2 * dx, edge_y - 2 * dy, -dx, -dy, tick) && !town.Car(edge_x - 3 * dx, edge_y - 3 * dy, dx, dy, tick);
				both_go |= !wait && !town.Car(x + 1 - 2 * dy - (dy > 0 ? 1 : 0) + (dy < 0 ? width - 2 : 0), y + 1 - 2 * dx - (dx > 0 ? 1 : 0) + (dx < 0 ? width - 2 : 0), dy, dx, tick);
				// Somebody crosses this arm, on the zebra or one cell further out.
				for (int out = 1; out <= 2; ++out) {
					int const per_cell = 24;
					if (town.Walker(edge_x - out * dx, edge_y - out * dy, dy, dx, per_cell, tick)) continue;
					walked = true;
					for (int later = 0; later < width * per_cell; ++later) {
						walkers_safe &= town.Car(edge_x - 2 * dx, edge_y - 2 * dy, dx, dy, tick + later);
					}
				}
			}
		}
		walkers_get_over &= walked;
	}
	char text[120];
	std::snprintf(text, sizeof(text), "%s, %d cells wide: each car stops when the pole it looks at is not green", prefix, width);
	Check(cars_see_their_light, text);
	Check(inside_drives_on, "... never on the zebra, in the junction, leaving it or a cell too early");
	Check(!both_go, "... and never do both roads have green");
	Check(walkers_get_over, "... on every arm the walkers get their turn");
	Check(walkers_safe, "... and are over before that arm's cars go");
}


void Test_Neighbours()
{
	for (int gap = 1; gap <= 4; ++gap) {
		Town town;
		// 95 and 98 lie in different blocks of the phase, so the two lights differ.
		int const second = 95 + 2 + gap;
		town.Junction(95, 60, 2, "TKYSIGN");
		town.Junction(second, 60, 2, "TKYSIGN");
		bool own = true, eastbound = true, saw_wait = false, saw_go = false;
		for (auto const & [at, pole] : town.Poles) {
			Site const site = Site_Of_Pole(pole, at.first, at.second, town.Site_At());
			int const number = pole.Name[8] - '1';
			own &= site.Is_Any() && at.first == (CORNERS[number][0] < 0 ? site.X - 1 : site.X + 2);
		}
		int const stop = gap >= 2 ? second - 2 : second - 1;
		for (int tick = 0; tick < CROSS_CYCLE_TICKS; ++tick) {
			bool const wait = town.Car(stop, 60, 1, 0, tick);
			eastbound &= wait == (Cross_Signal(second, 60, Axis::ALONG_X, tick).Colour != Light::GREEN);
			saw_wait |= wait;
			saw_go |= !wait;
		}
		char text[120];
		std::snprintf(text, sizeof(text), "Two junctions %d apart: every pole keeps to its own", gap);
		Check(own, text);
		Check(eastbound && saw_wait && saw_go, "... and a car between them obeys the one ahead");
	}
}


void Test_Missing_And_Turned_Poles()
{
	for (unsigned corners : {1u, 2u, 4u, 8u}) {
		Town whole, worn;
		whole.Junction(40, 40, 2, "TKYSIGN");
		worn.Junction(40, 40, 2, "TKYSIGN", corners);
		bool same = true;
		for (int tick = 0; tick < CROSS_CYCLE_TICKS; ++tick) {
			same &= whole.Car(38, 40, 1, 0, tick) == worn.Car(38, 40, 1, 0, tick) && whole.Car(41, 38, 0, 1, tick) == worn.Car(41, 38, 0, 1, tick);
		}
		Check(same, "One pole left of a junction still rules both of its roads");
	}
	Town dark;
	dark.Junction(40, 40, 2, "TKYSIGN", 0);
	Check(!dark.Car(38, 40, 1, 0, 0) && !dark.Car(38, 40, 1, 0, 105) && !dark.Walker(39, 40, 0, 1, 24, 0), "Without a pole nobody waits");

	Town turned;
	turned.Junction(40, 40, 2, "TKYSIGN", 0);
	turned.Poles[{42, 39}] = {Mode::CYCLE_NS, "TKYSIGN01"};
	Site const site = Site_Of_Pole(turned.Poles[{42, 39}], 42, 39, turned.Site_At());
	Check(site.X == 40 && site.Y == 40, "A pole at another corner than its number says finds its junction all the same");
}


void Test_Crossing()
{
	Town town;
	town.Sites.push_back({70, 71, 1, 2});	// A zebra over a road along x, with its poles one cell along the kerb from it.
	town.Poles[{71, 70}] = {Mode::BC_PED_NS, "PNWPED04"};
	town.Poles[{69, 73}] = {Mode::BC_PED_NS, "PNWPED02"};
	bool same = true, cars = true, walkers = true, half_way = true;
	for (int tick = 0; tick < WALK_CYCLE_TICKS; ++tick) {
		Signal const signal = Walk_Signal(70, 71, tick);
		for (auto const & [at, pole] : town.Poles) {
			same &= Site_Of_Pole(pole, at.first, at.second, town.Site_At()) == town.Sites[0];
		}
		cars &= town.Car(69, 71, 1, 0, tick) == (signal.Frame <= 2 ? false : true) && town.Car(71, 72, -1, 0, tick) == (signal.Frame > 2);
		bool const starts = !town.Walker(70, 71, 0, 1, 24, tick);
		walkers &= !starts || signal.Frame == 4;
		for (int later = 0; starts && later < 48; ++later) {
			half_way &= town.Car(69, 71, 1, 0, tick + later);
		}
	}
	Check(same, "Both poles of a crossing take the zebra's time");
	Check(cars, "Cars stop before the zebra at amber and red");
	Check(walkers, "People step off only while the walking man shows");
	Check(half_way, "... and are over before the cars go");
}


void Test_Tokyo_Ped_GreenWave_StopSigns_And_RailBlock()
{
	// TKYPED01..04 pedestrian indicators & Site_Of_Pole corner resolution on Tokyo crosswalks (T-03).
	Check(Pedestrian_Indicator("TKYPED01") && Pedestrian_Indicator("tkyped04") && !Pedestrian_Indicator("TKYPED05"),
		"Pedestrian_Indicator recognizes TKYPED01..04 case-insensitively");

	Town tokyo_ped;
	tokyo_ped.Sites.push_back({80, 50, 1, 2});	// 2-lane EW road crosswalk.
	tokyo_ped.Poles[{79, 49}] = {Mode::BC_PED_EW, "TKYPED01"};
	tokyo_ped.Poles[{81, 52}] = {Mode::BC_PED_EW, "TKYPED03"};
	bool ped_sites_ok = true;
	bool ped_cars_ok = true;
	for (int tick = 0; tick < WALK_CYCLE_TICKS; ++tick) {
		Signal const sig = Walk_Signal(80, 50, tick, true);
		for (auto const & [at, pole] : tokyo_ped.Poles) {
			ped_sites_ok &= Site_Of_Pole(pole, at.first, at.second, tokyo_ped.Site_At()) == tokyo_ped.Sites[0];
		}
		ped_cars_ok &= Car_Must_Wait(79, 50, 1, 0, tick, tokyo_ped.Site_At(), tokyo_ped.Pole_At(), true) == (sig.Colour != Light::GREEN);
	}
	Check(ped_sites_ok && ped_cars_ok, "TKYPED01..04 bind to Tokyo crosswalk site and govern cars");

	// Stateless Tokyo arterial green wave vs PNW 6x6 hash preservation.
	Check(Tokyo_Green_Wave_Phase(10, 20, CROSS_CYCLE_TICKS) == ((10 + 20) * 6) % CROSS_CYCLE_TICKS,
		"Tokyo_Green_Wave_Phase computes ((origin_x + origin_y) * 6) % cycle");
	Check(Tokyo_Green_Wave_Phase(-5, 2, CROSS_CYCLE_TICKS) == CROSS_CYCLE_TICKS - 18,
		"Tokyo_Green_Wave_Phase wraps negative sums into [0, cycle)");
	// Adjacent junctions 2 cells apart along an arterial stay in the same PNW 6x6 block (same phase when flag=false)
	// but differ cleanly by 12 ticks under the Tokyo green wave (flag=true).
	int const pnw_a = Cycle_Tick(12, 18, 0, CROSS_CYCLE_TICKS, false);
	int const pnw_b = Cycle_Tick(14, 18, 0, CROSS_CYCLE_TICKS, false);
	int const tky_a = Cycle_Tick(12, 18, 0, CROSS_CYCLE_TICKS, true);
	int const tky_b = Cycle_Tick(14, 18, 0, CROSS_CYCLE_TICKS, true);
	Check(pnw_a == pnw_b && ((tky_b - tky_a + CROSS_CYCLE_TICKS) % CROSS_CYCLE_TICKS) == 12,
		"Tokyo arterial green wave shifts phase +6/cell while preserving PNW 6x6 hash");

	// TKYSTOP01..04 directional LHT stop signs.
	Check(Is_Stop_Sign_Prop("TKYSTOP01") && Is_Stop_Sign_Prop("tkystop04") && Is_Stop_Sign_Prop("TKYSGN01") && !Is_Stop_Sign_Prop("TKYSIGN01"),
		"Is_Stop_Sign_Prop identifies TKYSTOP01..04 and TKYSGN01..02");
	Check(Stop_Sign_Matches_Approach("TKYSTOP01", 0, -1) && !Stop_Sign_Matches_Approach("TKYSTOP01", 0, 1)
		&& Stop_Sign_Matches_Approach("TKYSTOP02", -1, 0) && !Stop_Sign_Matches_Approach("TKYSTOP02", 1, 0)
		&& Stop_Sign_Matches_Approach("TKYSTOP03", 0, 1) && !Stop_Sign_Matches_Approach("TKYSTOP03", 0, -1)
		&& Stop_Sign_Matches_Approach("TKYSTOP04", 1, 0) && !Stop_Sign_Matches_Approach("TKYSTOP04", -1, 0),
		"TKYSTOP01..04 match N/W/S/E approaches exclusively");

	// Mode::RAIL_BLOCK (D5): Parse_Mode, Is_Active_Mode, Rail_Block_Frame, Light_Tint (Green/Amber/Red).
	Check(Parse_Mode("rail_block") == Mode::RAIL_BLOCK && Parse_Mode("RAIL_BLOCK") == Mode::RAIL_BLOCK
		&& Is_Active_Mode(Mode::RAIL_BLOCK),
		"Parse_Mode and Is_Active_Mode support Mode::RAIL_BLOCK");
	Check(Rail_Block_Frame(0, 3) == 0 && Rail_Block_Frame(1, 3) == 1 && Rail_Block_Frame(2, 3) == 2
		&& Rail_Block_Frame(2, 2) == 1 && Rail_Block_Frame(-1, 3) == 0,
		"Rail_Block_Frame maps Green=0, Amber=1, Red=2 and clamps safely");
	float r = 0.0f, g = 0.0f, b = 0.0f, s = 0.0f;
	Light_Tint(Mode::RAIL_BLOCK, 0, r, g, b, s);
	bool const rb_green = (s > 0.5f && g > r && g > b);
	Light_Tint(Mode::RAIL_BLOCK, 1, r, g, b, s);
	bool const rb_amber = (s > 0.5f && r > b && g > b);
	Light_Tint(Mode::RAIL_BLOCK, 2, r, g, b, s);
	bool const rb_red = (s > 0.5f && r > g && r > b);
	Check(rb_green && rb_amber && rb_red, "RAIL_BLOCK Light_Tint emits Green/Amber/Red for frames 0/1/2");

	// Unified 1.15 Hz rail crossing cadence (~0.8696 s period -> half-period ~0.4348 s).
	int const c0 = Frame_Of(Mode::RAIL_GATE, 0.10, 5, 5, 4, true, 0.4f);
	int const c1 = Frame_Of(Mode::RAIL_GATE, 0.55, 5, 5, 4, true, 0.4f);
	int const c2 = Frame_Of(Mode::RAIL_GATE, 0.98, 5, 5, 4, true, 0.4f);
	Check(c0 == 2 && c1 == 3 && c2 == 2, "RAIL_GATE alternates closed flashers at unified 1.15 Hz cadence");
}

} // namespace


int main()
{

	Check(Parse_Mode("cycle_ew") == Mode::CYCLE_EW && Parse_Mode("CYCLE_NS") == Mode::CYCLE_NS, "Parse_Mode handles case-insensitive cycle modes");
	Check(Parse_Mode("flash_red") == Mode::FLASH_RED && Parse_Mode("flash_amber") == Mode::FLASH_AMBER, "Parse_Mode handles failsafe flash modes");
	Check(Parse_Mode("short_erratic") == Mode::SHORT_ERRATIC && Parse_Mode("bc_ped_ew") == Mode::BC_PED_EW && Parse_Mode("bc_ped_ns") == Mode::BC_PED_NS, "Parse_Mode handles short and BC ped modes");
	Check(Parse_Mode("special_xwalk") == Mode::SPECIAL_XWALK && Parse_Mode("rail_gate") == Mode::RAIL_GATE && Parse_Mode("rail_stuck") == Mode::RAIL_STUCK, "Parse_Mode handles crosswalk and rail modes");
	Check(Parse_Mode("dead") == Mode::DEAD && Parse_Mode("static") == Mode::STATIC && Parse_Mode("unknown") == Mode::NONE && Parse_Mode(nullptr) == Mode::NONE, "Parse_Mode handles dead, static, and invalid");
	Check(Is_Active_Mode(Mode::CYCLE_EW) && Is_Active_Mode(Mode::RAIL_STUCK) && !Is_Active_Mode(Mode::DEAD) && !Is_Active_Mode(Mode::STATIC) && !Is_Active_Mode(Mode::NONE), "Is_Active_Mode distinguishes active vs inactive");

	// All four corners of one 6x6 intersection block share the exact same phase offset.
	double const p0 = Intersection_Phase_Offset(12, 18);
	Check(p0 == Intersection_Phase_Offset(15, 20) && p0 == Intersection_Phase_Offset(17, 23), "corners inside one intersection block share phase");

	// EW and NS cycles must never show green or amber simultaneously across a full 14s cycle.
	bool conflict = false;
	bool saw_ew_g = false, saw_ew_y = false, saw_ns_g = false, saw_ns_y = false, saw_all_red = false;
	for (int step = 0; step <= 280; ++step) {
		double const t = step * 0.05;
		int const ew = Frame_Of(Mode::CYCLE_EW, t, 12, 18, 4, false, 1.0f);
		int const ns = Frame_Of(Mode::CYCLE_NS, t, 12, 18, 4, false, 1.0f);
		bool const ew_go = (ew == 0 || ew == 1);
		bool const ns_go = (ns == 0 || ns == 1);
		if (ew_go && ns_go) conflict = true;
		saw_ew_g |= (ew == 0);
		saw_ew_y |= (ew == 1);
		saw_ns_g |= (ns == 0);
		saw_ns_y |= (ns == 1);
		saw_all_red |= (ew == 3 && ns == 3);
	}
	Check(!conflict && saw_ew_g && saw_ew_y && saw_ns_g && saw_ns_y && saw_all_red, "EW/NS cycle covers all phases with zero green/amber conflicts");

	for (char const * prefix : {"TKYSIGN", "PNWTRF"}) {
		for (int width : {2, 3}) {
			Test_Every_Arm(prefix, width);
		}
	}
	Test_Neighbours();
	Test_Missing_And_Turned_Poles();
	Test_Crossing();
	Test_Tokyo_Ped_GreenWave_StopSigns_And_RailBlock();

	bool rest_ok = true;
	for (int tick = -500; tick < 1000; ++tick) {
		for (Axis axis : {Axis::ALONG_X, Axis::ALONG_Y}) {
			Signal const now = Cross_Signal(33, 71, axis, tick);
			rest_ok &= now.Rest > 0 && Cross_Signal(33, 71, axis, tick + now.Rest - 1).Colour == now.Colour
				&& Cross_Signal(33, 71, axis, tick + now.Rest).Colour != now.Colour;
		}
		Signal const now = Walk_Signal(33, 71, tick);
		rest_ok &= now.Rest > 0 && Walk_Signal(33, 71, tick + now.Rest - 1).Colour == now.Colour && Walk_Signal(33, 71, tick + now.Rest).Colour != now.Colour;
	}
	Check(rest_ok, "The rest time ends with the colour, before the first tick as well");

	for (int facing = 0; facing < 4; ++facing) {
		Check(PNW_Pedestrian_Pole(1, facing) == nullptr, "One-lane roads never receive BC pedestrian poles");
		char const * const pole = PNW_Pedestrian_Pole(2, facing);
		Check(pole && std::strncmp(pole, "PNWPED", 6) == 0 && Pedestrian_Indicator(pole),
			"Multi-lane crossings use pedestrian signals and exclude blinking yellow beacons");
	}
	for (Mode mode : {Mode::BC_PED_EW, Mode::BC_PED_NS}) {
		double const cycle = 24.0 * (1.0 - Intersection_Phase_Offset(7, 13));
		double const samples[] = {0.25, 0.75, 14.5, 16.5, 18.0, 22.0};
		for (int i = 0; i < 6; ++i) {
			int const f = Frame_Of(mode, cycle + samples[i], 7, 13, 6, false, 1.0f);
			Check(f == i, "The crossing's pictures follow each other");
		}
	}

	// BC flashing-green half-signal alternates 0 and 1 during its rest period, then cycles 2->3->4->5.
	bool ped_flash_0 = false, ped_flash_1 = false, ped_2 = false, ped_3 = false, ped_4 = false, ped_5 = false;
	bool ped_order_ok = true;
	int ped_prev = Frame_Of(Mode::BC_PED_EW, 0.0, 0, 0, 6, false, 1.0f);
	for (int step = 0; step < 480; ++step) {
		int const f = Frame_Of(Mode::BC_PED_EW, step * 0.1, 0, 0, 6, false, 1.0f);
		ped_flash_0 |= (f == 0);
		ped_flash_1 |= (f == 1);
		ped_2 |= (f == 2);
		ped_3 |= (f == 3);
		ped_4 |= (f == 4);
		ped_5 |= (f == 5);
		// Steady phases only advance 2->3->4->5 and then return to the flashing rest.
		if (ped_prev >= 2 && f != ped_prev && f != ped_prev + 1 && !(ped_prev == 5 && f <= 1)) ped_order_ok = false;
		if (ped_prev <= 1 && f >= 3) ped_order_ok = false;
		ped_prev = f;
	}
	Check(ped_flash_0 && ped_flash_1 && ped_2 && ped_3 && ped_4 && ped_5, "BC pedestrian half-signal visits all 6 frames including flash rest");
	Check(ped_order_ok, "BC pedestrian cycle advances flash -> green -> amber -> red -> flash");
	Check(Frame_Of(Mode::BC_PED_NS, 1.0, 0, 0, 2, false, 1.0f) <= 1, "BC pedestrian cycle clamps to short bodies");

	// Failsafe flash toggles 0/1 at 1 Hz and turns light tint OFF on frame 1.
	float r = 0.0f, g = 0.0f, b = 0.0f, s = 0.0f;
	Light_Tint(Mode::FLASH_RED, 0, r, g, b, s);
	Check(s > 0.5f && r > g && r > b, "FLASH_RED frame 0 emits red light");
	Light_Tint(Mode::FLASH_RED, 1, r, g, b, s);
	Check(s == 0.0f, "FLASH_RED frame 1 turns light off");
	Light_Tint(Mode::CYCLE_EW, 0, r, g, b, s);
	Check(s > 0.5f && g > r && g > b, "CYCLE_EW frame 0 emits emerald green light");
	Light_Tint(Mode::CYCLE_EW, 1, r, g, b, s);
	Check(s > 0.5f && r > b && g > b, "CYCLE_EW frame 1 emits amber light");
	Light_Tint(Mode::SHORT_ERRATIC, 2, r, g, b, s);
	Check(s == 0.0f, "SHORT_ERRATIC frame 2 is dark");
	Light_Tint(Mode::BC_PED_EW, 0, r, g, b, s);
	Check(s > 0.5f && g > r && g > b, "BC_PED frame 0 emits green light");
	Light_Tint(Mode::BC_PED_EW, 1, r, g, b, s);
	Check(s == 0.0f, "BC_PED frame 1 flashing green off-phase turns light off");
	Light_Tint(Mode::BC_PED_EW, 2, r, g, b, s);
	Check(s > 0.5f && g > r && g > b, "BC_PED frame 2 steady green");
	Light_Tint(Mode::BC_PED_EW, 3, r, g, b, s);
	Check(s > 0.5f && r > b && g > b && r > g, "BC_PED frame 3 steady amber");
	for (int frame = 4; frame <= 5; ++frame) {
		Light_Tint(Mode::BC_PED_NS, frame, r, g, b, s);
		Check(s > 0.5f && r > g && r > b, "BC_PED frames 4 and 5 steady red (pedestrian walk)");
	}
	// No blinking-yellow pedestrian mode: the BC ped cycle never shows amber during the flashing rest.
	bool ped_rest_amber = false;
	for (int step = 0; step < 140; ++step) {
		int const f = Frame_Of(Mode::BC_PED_EW, step * 0.1, 0, 0, 6, false, 1.0f);
		if (f > 1) continue;
		Light_Tint(Mode::BC_PED_EW, f, r, g, b, s);
		ped_rest_amber |= (s > 0.0f && r > g);
	}
	Check(!ped_rest_amber, "BC_PED flashing rest is green only, never blinking yellow");
	Light_Tint(Mode::SPECIAL_XWALK, 0, r, g, b, s);
	Check(s > 0.5f && r > 0.8f && g > 0.8f && b > 0.7f, "SPECIAL_XWALK emits warm white downlight");

	// Rail gate stays upright idle when no train approaches, lowers at far approach, alternates closed near crossing.
	Check(Frame_Of(Mode::RAIL_GATE, 0.2, 5, 5, 4, false, 0.1f) == 0, "RAIL_GATE idles upright when no train approaches");
	Check(Frame_Of(Mode::RAIL_GATE, 0.2, 5, 5, 4, true, 0.85f) == 1, "RAIL_GATE lowers at far train approach");
	int const rg_a = Frame_Of(Mode::RAIL_GATE, 0.1, 5, 5, 4, true, 0.4f);
	int const rg_b = Frame_Of(Mode::RAIL_GATE, 0.6, 5, 5, 4, true, 0.4f);
	Check((rg_a == 2 && rg_b == 3) || (rg_a == 3 && rg_b == 2), "RAIL_GATE alternates closed flashers near crossing");
	Light_Tint(Mode::RAIL_GATE, 0, r, g, b, s);
	Check(s == 0.0f, "RAIL_GATE frame 0 idle has no light");
	Light_Tint(Mode::RAIL_GATE, 2, r, g, b, s);
	Check(s > 0.5f && r > g, "RAIL_GATE closed frame emits crimson red light");

	// Signal arms match PNWLAMP convention (+X, -Y, -X, +Y).
	int ax = 0, ay = 0;
	Check(Signal_Arm("PNWTRF01", ax, ay) && ax == 1 && ay == 0, "PNWTRF01 arm points +X");
	Check(Signal_Arm("PNWTRF06", ax, ay) && ax == 0 && ay == -1, "PNWTRF06 arm points -Y");
	Check(!Signal_Arm("pnwped03", ax, ay) && Pedestrian_Indicator("pnwped03"), "pnwped03 is a pedestrian indicator regardless of case");
	Check(!Signal_Arm("PNWSPX02", ax, ay) && Pedestrian_Indicator("PNWSPX02"), "PNWSPX02 is a pedestrian indicator");
	Check(!Pedestrian_Indicator("PNWTRF01") && !Pedestrian_Indicator(nullptr), "Pedestrian indicators exclude traffic arms and null names");
	Check(Signal_Arm("PNWXNG04", ax, ay) && ax == 0 && ay == 1, "PNWXNG04 arm points +Y");
	Check(TerrainLight::Lamp_Arm("TKYLMP01", ax, ay) && ax == 1 && ay == 0
		&& TerrainLight::Lamp_Arm("TKYLMP12", ax, ay) && ax == 0 && ay == 1, "Tokyo streetlamps have overhead arms");
	Check(!TerrainLight::Lamp_Arm("TKYLMP13", ax, ay) && !TerrainLight::Lamp_Arm("TKYLMP14", ax, ay),
		"Low Tokyo bollards have no directional arm");
	Check(Signal_Arm("TKYSIGN01", ax, ay) && ax == 1 && ay == 0, "TKYSIGN01 arm points +X");
	Check(Signal_Arm("TKYSIGN02", ax, ay) && ax == 0 && ay == -1, "TKYSIGN02 arm points -Y");
	Check(Signal_Arm("TKYXNG03", ax, ay) && ax == -1 && ay == 0, "TKYXNG03 arm points -X");
	Check(Signal_Arm("TKYXNG04", ax, ay) && ax == 0 && ay == 1, "TKYXNG04 arm points +Y");
	Check(!Signal_Arm("PNWTRF17", ax, ay) && !Signal_Arm("PNWLAMP01", ax, ay) && !Signal_Arm(nullptr, ax, ay), "Signal_Arm rejects leaning/non-signal names");
	Check(Is_Rail_Crossing_Prop("PNWXNG01") && Is_Rail_Crossing_Prop("PNWXNG07C") && Is_Rail_Crossing_Prop("TKYXNG01") && Is_Rail_Crossing_Prop("TKYXNG04")
		&& Is_Rail_Crossing_Prop("JPSB61") && Is_Rail_Crossing_Prop("JPSB61R") && Is_Rail_Crossing_Prop("JPSB62") && Is_Rail_Crossing_Prop("jpsb62r")
		&& Is_Rail_Crossing_Prop("TKGATE") && Is_Rail_Crossing_Prop("tkgate_e") && Is_Rail_Crossing_Prop("JPGATE") && Is_Rail_Crossing_Prop("jpgate_e")
		&& !Is_Rail_Crossing_Prop("PNWXNG09") && !Is_Rail_Crossing_Prop("TKYXNG05") && !Is_Rail_Crossing_Prop("JPSB63") && !Is_Rail_Crossing_Prop("TKGATE2")
		&& !Is_Rail_Crossing_Prop("JPGATE2") && !Is_Rail_Crossing_Prop("PNWTRF01") && !Is_Rail_Crossing_Prop("TKYSIGN01"),
		"Is_Rail_Crossing_Prop matches PNWXNG01..08, TKYXNG01..04, JPSB61/62[R], and TKGATE/JPGATE[_E]");

	bool span = false;
	Check(Is_Rail_Overhead_Prop("JPRP10", &span) && span, "JPRP10 is overhead rail bridge span");
	Check(Is_Rail_Overhead_Prop("jprp10b", &span) && span, "JPRP10B is overhead rail bridge span");
	Check(Is_Rail_Overhead_Prop("JPRC04", &span) && span, "JPRC04 catenary wire is overhead span");
	Check(Is_Rail_Overhead_Prop("JPRC04B", &span) && span, "JPRC04B catenary wire is overhead span");
	Check(Is_Rail_Overhead_Prop("JPRC09", &span) && span && Is_Rail_Overhead_Prop("JPRC09B", &span) && span, "JPRC09/09B building cantilever spans are overhead spans");
	Check(Is_Rail_Overhead_Prop("JPRC10", &span) && span && Is_Rail_Overhead_Prop("JPRC10B", &span) && span, "JPRC10/10B island canopy cantilever spans are overhead spans");
	Check(Is_Rail_Overhead_Prop("JPRC01", &span) && !span && Is_Rail_Overhead_Prop("JPRC03B", &span) && !span, "JPRC01..03[B] catenary masts/portals are overhead props");
	Check(!Is_Rail_Overhead_Prop("JPRP01") && !Is_Rail_Overhead_Prop("JPRP11") && !Is_Rail_Overhead_Prop("JPRC05") && !Is_Rail_Overhead_Prop("TREE01") && !Is_Rail_Overhead_Prop(nullptr),
		"Ground platforms, signals, and trees are not overhead rail spans");

	std::printf("%d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
