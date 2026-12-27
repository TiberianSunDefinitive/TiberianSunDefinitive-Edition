/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for the pure-logic BC traffic signal and crossing state machine (trafficsignal.h).

#include "trafficsignal.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	using namespace TrafficSignal;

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

	for (int width : {2, 3}) {
		int const x = width == 2 ? 90 : 89;
		int const y = width == 2 ? 90 : 130;
		int px[] = {x - 1, x - 1, x + width, x + width};
		int py[] = {y - 1, y + width, y + width, y - 1};
		char const * const names[] = {"TKYSIGN01", "TKYSIGN02", "TKYSIGN03", "TKYSIGN04"};
		for (int i = 0; i < 4; ++i) {
			Tokyo_Junction_Origin(names[i], px[i], py[i], [=](int cx, int cy) {
				return cx >= x && cx < x + width && cy >= y && cy < y + width ? width : 0;
			});
			Check(px[i] == x && py[i] == y, "Tokyo signal resolves its own intersection across phase boundaries");
		}
		bool overlap = false;
		for (int ms = 0; ms < 14000; ++ms) {
			int frames[4];
			for (int i = 0; i < 4; ++i) {
				frames[i] = Frame_Of(i % 2 ? Mode::CYCLE_EW : Mode::CYCLE_NS, ms * .001, px[i], py[i], 4, false, 1.0f);
			}
			overlap |= frames[0] != frames[2] || frames[1] != frames[3] || (frames[0] < 2 && frames[1] < 2);
		}
		Check(!overlap, "Tokyo opposite approaches agree and crossing traffic never shares green or amber");
	}
	int pole_x = 11, pole_y = 17;
	Tokyo_Junction_Origin("PNWTRF01", pole_x, pole_y, [](int, int) { return 2; });
	Tokyo_Junction_Origin("TKYSIGN01", pole_x, pole_y, [](int, int) { return 0; });
	Check(pole_x == 11 && pole_y == 17, "Standalone and non-Tokyo signals keep their original phase");

	// BC flashing-green half-signal alternates 0 and 1 during its rest period, then cycles 2->3->4->5.
	bool ped_flash_0 = false, ped_flash_1 = false, ped_2 = false, ped_3 = false, ped_4 = false, ped_5 = false;
	for (int step = 0; step < 240; ++step) {
		int const f = Frame_Of(Mode::BC_PED_EW, step * 0.1, 0, 0, 6, false, 1.0f);
		ped_flash_0 |= (f == 0);
		ped_flash_1 |= (f == 1);
		ped_2 |= (f == 2);
		ped_3 |= (f == 3);
		ped_4 |= (f == 4);
		ped_5 |= (f == 5);
	}
	Check(ped_flash_0 && ped_flash_1 && ped_2 && ped_3 && ped_4 && ped_5, "BC pedestrian half-signal visits all 6 frames including flash rest");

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
	Light_Tint(Mode::BC_PED_EW, 1, r, g, b, s);
	Check(s == 0.0f, "BC_PED frame 1 flashing green off-phase turns light off");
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
	Check(Signal_Arm("pnwped03", ax, ay) && ax == -1 && ay == 0, "pnwped03 arm points -X case-insensitive");
	Check(Signal_Arm("PNWSPX02", ax, ay) && ax == 0 && ay == -1, "PNWSPX02 arm points -Y");
	Check(Signal_Arm("PNWXNG04", ax, ay) && ax == 0 && ay == 1, "PNWXNG04 arm points +Y");
	Check(Signal_Arm("TKYSIGN01", ax, ay) && ax == 1 && ay == 0, "TKYSIGN01 arm points +X");
	Check(Signal_Arm("TKYSIGN02", ax, ay) && ax == 0 && ay == -1, "TKYSIGN02 arm points -Y");
	Check(Signal_Arm("TKYXNG03", ax, ay) && ax == -1 && ay == 0, "TKYXNG03 arm points -X");
	Check(Signal_Arm("TKYXNG04", ax, ay) && ax == 0 && ay == 1, "TKYXNG04 arm points +Y");
	Check(!Signal_Arm("PNWTRF17", ax, ay) && !Signal_Arm("PNWLAMP01", ax, ay) && !Signal_Arm(nullptr, ax, ay), "Signal_Arm rejects leaning/non-signal names");
	Check(Is_Rail_Crossing_Prop("PNWXNG01") && Is_Rail_Crossing_Prop("PNWXNG07C") && Is_Rail_Crossing_Prop("TKYXNG01") && Is_Rail_Crossing_Prop("TKYXNG04")
		&& Is_Rail_Crossing_Prop("JPSB61") && Is_Rail_Crossing_Prop("JPSB61R") && Is_Rail_Crossing_Prop("JPSB62") && Is_Rail_Crossing_Prop("jpsb62r")
		&& !Is_Rail_Crossing_Prop("PNWXNG09") && !Is_Rail_Crossing_Prop("TKYXNG05") && !Is_Rail_Crossing_Prop("JPSB63") && !Is_Rail_Crossing_Prop("PNWTRF01") && !Is_Rail_Crossing_Prop("TKYSIGN01"),
		"Is_Rail_Crossing_Prop matches PNWXNG01..08, TKYXNG01..04, and JPSB61/61R/62/62R");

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
