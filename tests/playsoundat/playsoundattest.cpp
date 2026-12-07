/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #432: TrigSound::Select_Target (Building > Terrain > fixed Coord)
// and TrigSound::Registry handle lifecycle (detach immediate stop vs non-fatal detach, pruning,
// and scenario clear/end stop).

#include "always.h"
#include "trigsound.h"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct FakeObject {
	int ID;
};

} // namespace

int main(void)
{
	/*
	 * Cell attachment precedence: Building > Terrain > nullptr (fixed world Coord).
	 */
	FakeObject bldg{1};
	FakeObject terrain{2};

	Check(TrigSound::Select_Target(&bldg, &terrain) == &bldg,
		"Select_Target prefers Building over Terrain when both exist");
	Check(TrigSound::Select_Target<FakeObject *, FakeObject *>(nullptr, &terrain) == &terrain,
		"Select_Target falls back to Terrain when no Building exists");
	Check(TrigSound::Select_Target<FakeObject *, FakeObject *>(nullptr, nullptr) == nullptr,
		"Select_Target leaves Target null for fixed-Coord playback on empty cell");

	/*
	 * Registry lifecycle: immediate handle stop on Detach_Matching(true), ignoring (false),
	 * preserving fixed-coord and unrelated objects, pruning, and Clear_All.
	 */
	TrigSound::Registry<FakeObject *> reg;
	Coord const loc(512, 768, 0);

	reg.Record(&bldg, loc, VOC_NONE, 101);
	reg.Record(&bldg, loc, VOC_NONE, 102);
	reg.Record(&terrain, loc, VOC_NONE, 201);
	reg.Record(nullptr, loc, VOC_NONE, 301);

	Check(reg.Items().size() == 4, "recorded 4 active trigger sound handles");

	std::vector<int> stopped;
	auto stop_handle = [&](int handle) {
		if (handle >= 0) {
			stopped.push_back(handle);
		}
	};

	reg.Detach_Matching(false, [&](FakeObject * ptr) { return(ptr == &bldg); }, stop_handle);
	Check(stopped.empty() && reg.Items().size() == 4,
		"non-fatal detach (all=false) leaves attached sounds active");

	reg.Detach_Matching(true, [&](FakeObject * ptr) { return(ptr == &bldg); }, stop_handle);
	Check(stopped.size() == 2 &&
		std::find(stopped.begin(), stopped.end(), 101) != stopped.end() &&
		std::find(stopped.begin(), stopped.end(), 102) != stopped.end(),
		"destructive detach (all=true) stops all sounds attached to target immediately");
	Check(reg.Items().size() == 2,
		"detached entries removed while preserving terrain and fixed-Coord sounds");

	reg.Prune([](auto const & entry) { return(entry.Handle == 201); });
	Check(reg.Items().size() == 1 && reg.Items()[0].Target == nullptr && reg.Items()[0].Handle == 301,
		"Prune drops finished handles without affecting live fixed-Coord handle");

	stopped.clear();
	reg.Clear_All(stop_handle);
	Check(stopped.size() == 1 && stopped[0] == 301 && reg.Items().empty(),
		"Clear_All (Clear_Scenario / End_Match) stops remaining handles and empties registry");

	for (int i = 0; i < static_cast<int>(TrigSound::Registry<FakeObject *>::MAX_ENTRIES) + 10; ++i) {
		reg.Record(nullptr, loc, VOC_NONE, i);
	}
	Check(reg.Items().size() == TrigSound::Registry<FakeObject *>::MAX_ENTRIES,
		"Registry caps concurrent tracked sounds cleanly at MAX_ENTRIES (128)");

	std::printf("\n%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
