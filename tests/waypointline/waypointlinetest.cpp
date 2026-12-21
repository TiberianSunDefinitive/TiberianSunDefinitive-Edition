/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #462, #464 and #465 (waypoint/rally lines and waypoint label).

#include "waypointline.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_File(char const * relative_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + relative_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		return {};
	}
	return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string Slice_Function(std::string const & src, char const * start_marker, char const * end_marker)
{
	std::size_t const start = src.find(start_marker);
	if (start == std::string::npos) {
		return {};
	}
	std::size_t const end = src.find(end_marker, start);
	if (end == std::string::npos) {
		return src.substr(start);
	}
	return src.substr(start, end - start);
}

void Test_Pattern_And_Passes(void)
{
	bool const expected[16] = {
		true, true, true, true, true,
		false, false, false,
		true, true, true, true, true,
		false, false, false
	};
	bool copied[WaypointLine::PATTERN_LENGTH]{};
	WaypointLine::Copy_Dash_Pattern(copied);
	bool matches = WaypointLine::PATTERN_LENGTH == 16;
	for (int i = 0; i < 16; i++) {
		matches = matches && WaypointLine::DASH_PATTERN[i] == expected[i] && copied[i] == expected[i];
	}
	Check(matches, "dash pattern and copy match 5-on 3-off x2 layout");

	Check(WaypointLine::RALLY_STEP_MS == 32u && WaypointLine::WAYPOINT_STEP_MS == 64u,
		"rally and waypoint step rates are 32 ms and 64 ms");
	Check(WaypointLine::UI_SCOPE_PAD == 6, "UI scope pad covers +2 shadow offset");

	auto const & p = WaypointLine::STROKE_PASSES;
	Check(p[0].Dy == 2 && p[0].IsShadow
		&& p[1].Dy == 1 && !p[1].IsShadow
		&& p[2].Dy == 0 && !p[2].IsShadow,
		"stroke passes run shadow +2, color +1, color 0");
}

void Test_Dash_Phase(void)
{
	Check(WaypointLine::Dash_Phase(1234u, 0u) == 0, "step_ms=0 returns phase 0");
	Check(WaypointLine::Dash_Phase(0u, WaypointLine::RALLY_STEP_MS) == 0, "rally phase starts at 0");
	Check(WaypointLine::Dash_Phase(32u, WaypointLine::RALLY_STEP_MS) == 15, "rally phase steps backward at 32 ms");
	Check(WaypointLine::Dash_Phase(64u, WaypointLine::RALLY_STEP_MS) == 14, "rally phase advances again at 64 ms");
	Check(WaypointLine::Dash_Phase(32u, WaypointLine::WAYPOINT_STEP_MS) == 0, "waypoint phase holds within 64 ms");
	Check(WaypointLine::Dash_Phase(64u, WaypointLine::WAYPOINT_STEP_MS) == 15, "waypoint phase steps backward at 64 ms");

	bool all_in_range = true;
	for (unsigned step = 0; step < 48u; step++) {
		int const pr = WaypointLine::Dash_Phase(step * WaypointLine::RALLY_STEP_MS, WaypointLine::RALLY_STEP_MS);
		int const pw = WaypointLine::Dash_Phase(step * WaypointLine::WAYPOINT_STEP_MS, WaypointLine::WAYPOINT_STEP_MS);
		if (pr < 0 || pr >= WaypointLine::PATTERN_LENGTH || pw < 0 || pw >= WaypointLine::PATTERN_LENGTH) {
			all_in_range = false;
		}
	}
	Check(all_in_range, "Dash_Phase always stays within [0, 15]");

	int const rally_before = WaypointLine::Dash_Phase(0xFFFFFFFFu, WaypointLine::RALLY_STEP_MS);
	int const rally_after = WaypointLine::Dash_Phase(0u, WaypointLine::RALLY_STEP_MS);
	Check((rally_before + WaypointLine::PATTERN_LENGTH - 1) % WaypointLine::PATTERN_LENGTH == rally_after,
		"rally phase wraps seamlessly across 32-bit clock rollover");

	int const wp_before = WaypointLine::Dash_Phase(0xFFFFFFFFu, WaypointLine::WAYPOINT_STEP_MS);
	int const wp_after = WaypointLine::Dash_Phase(0u, WaypointLine::WAYPOINT_STEP_MS);
	Check((wp_before + WaypointLine::PATTERN_LENGTH - 1) % WaypointLine::PATTERN_LENGTH == wp_after,
		"waypoint phase wraps seamlessly across 32-bit clock rollover");
}

void Test_Source_Contracts(void)
{
	std::string const tactical_raw = Read_File("code/tactical.cpp");
	Check(!tactical_raw.empty(), "tactical.cpp is readable");

	std::string tactical;
	tactical.reserve(tactical_raw.size());
	for (char c : tactical_raw) {
		if (c != '\r') {
			tactical.push_back(c);
		}
	}

	std::string const rally = Slice_Function(tactical, "void Tactical::Draw_Rally_Points(bool inshroud)", "void Tactical::Draw_Waypoints(bool inshroud)");
	std::string const wp = Slice_Function(tactical, "void Tactical::Draw_Waypoints(bool inshroud)", "void Tactical::Debug_Draw_Occupier_Links(void)");
	Check(!rally.empty() && !wp.empty(), "located Draw_Rally_Points and Draw_Waypoints bodies");

	Check(rally.find("Spawner_Render_Clock_Ms()") != std::string::npos
		&& rally.find("timeGetTime(") == std::string::npos,
		"Draw_Rally_Points uses Spawner_Render_Clock_Ms instead of timeGetTime");
	Check(wp.find("Spawner_Render_Clock_Ms()") != std::string::npos
		&& wp.find("timeGetTime(") == std::string::npos,
		"Draw_Waypoints uses Spawner_Render_Clock_Ms instead of timeGetTime");

	Check(rally.find("Point2D seg_start(start.X, start.Y + pass.Dy);") != std::string::npos
		&& rally.find("Clip_Line_To_Rect(seg_start, seg_end, TacticalRect)") != std::string::npos
		&& rally.find("Draw_Masked_Dashed_Line(seg_start, seg_end, stroke_color, pattern, phase, inshroud)") != std::string::npos,
		"Draw_Rally_Points copies per pass, clips copy and preserves inshroud");

	Check(wp.find("Point2D seg_start(pixel.X, pixel.Y + pass.Dy);") != std::string::npos
		&& wp.find("Clip_Line_To_Rect(seg_start, seg_end, TacticalRect)") != std::string::npos
		&& wp.find("Draw_Masked_Dashed_Line(\n\t\t\t\t\t\t\t\tseg_start, seg_end, stroke_color, pattern, phase, inshroud)") != std::string::npos
		&& wp.find("Draw_Masked_Line(seg_start, seg_end, stroke_color, inshroud)") != std::string::npos,
		"Draw_Waypoints copies per pass and preserves inshroud on all paths");

	Check(wp.find("Fetch_Scheme_By_Name(\"White\")") != std::string::npos
		&& wp.find("ColorSchemes[LTGREY]") != std::string::npos
		&& wp.find("TPF_CENTER | TPF_EFNT | TPF_FULLSHADOW") != std::string::npos,
		"Draw_Waypoints uses White scheme with LTGREY fallback and TPF_FULLSHADOW");
	Check(wp.find("if (pass.Dy == 0 || !have_phase)") != std::string::npos,
		"Draw_Waypoints advances phase from primary pass with clipped fallback");
}

}

int main(void)
{
	Test_Pattern_And_Passes();
	Test_Dash_Phase();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
