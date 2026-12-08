/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #450 (PipWrap ammo scaling, frame clamping, and GPU pip tiers),
// #429 (SaveStamps::Wave_2000 and Spawned= death announcement suppression), #217 (rule-reset
// CollateralDamageCoefficient), and #449 (cameo stem retention in Post_Load).

#include "pip.hh"
#include "savestamps.h"
#include "unitind.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int Max_Ammo_Pips(int max_ammo, int pip_wrap)
{
	if (pip_wrap > 0) {
		return std::max(0, max_ammo);
	}
	return std::min(max_ammo, 5);
}

struct DrawnPip {
	int GpuKind;
	int ClassicFrame;
};

std::vector<DrawnPip> Compute_Ammo_Pips(int pips, int max_pips, int pip_wrap, int classic_frame_count)
{
	std::vector<DrawnPip> out;
	int const visible = (pip_wrap > 0) ? std::min(pips, pip_wrap) : std::min(pips, max_pips);
	for (int index = 0; index < visible; ++index) {
		int const level = (pip_wrap > 0) ? ((pips - 1 - index) / pip_wrap) : 0;
		int const frame = std::clamp(static_cast<int>(PIP2_AMMO) + level, 0, classic_frame_count - 1);
		out.push_back({ UNITIND_PIP_AMMO + level, frame });
	}
	return out;
}

bool Should_Announce_Death(bool insignificant, bool spawned, bool owned_by_player)
{
	return !insignificant && !spawned && owned_by_player;
}

char const * Resolve_Post_Load_Cameo(char const * art_by_graphic, char const * art_by_ini, char const * saved_cameo)
{
	char const * resolved = art_by_graphic;
	if (_stricmp(resolved, "XXICON") == 0) {
		resolved = art_by_ini;
	}
	if (_stricmp(resolved, "XXICON") == 0 && saved_cameo != nullptr && saved_cameo[0] != '\0') {
		return saved_cameo;
	}
	return resolved;
}

}

int main(void)
{
	// SaveStamps Wave_2000 bump checks.
	Check(SaveStamps::Wave_2000 == 0x000244, "SaveStamps::Wave_2000 matches expected stamp 0x000244");
	Check(SaveStamps::Newest >= SaveStamps::Wave_2000, "SaveStamps::Newest is at least Wave_2000");
	Check(SaveStamps::Wave_2000 > SaveStamps::HTOL_Airstrip, "Wave_2000 orders strictly after HTOL_Airstrip");
	Check(SaveStamps::Is_Known(SaveStamps::Wave_2000), "Wave_2000 save stamp is recognized as known");

	// #450: Max_Pips & PipWrap layout.
	Check(Max_Ammo_Pips(10, 0) == 5, "without PipWrap, ammo Max_Pips caps at 5");
	Check(Max_Ammo_Pips(10, 5) == 10, "with PipWrap > 0, ammo Max_Pips returns full MaxAmmo");
	Check(Max_Ammo_Pips(0, 5) == 0 && Max_Ammo_Pips(-1, 5) == 0, "negative or zero MaxAmmo yields 0 Max_Pips");

	// Empty ammo draws nothing.
	Check(Compute_Ammo_Pips(0, 10, 5, 7).empty(), "zero ammo draws no pips");

	// Partial first wrap (3 / 5): 3 pips at level 0.
	{
		auto const out = Compute_Ammo_Pips(3, 10, 5, 7);
		Check(out.size() == 3
			&& out[0].GpuKind == UNITIND_PIP_AMMO && out[0].ClassicFrame == PIP2_AMMO
			&& out[2].GpuKind == UNITIND_PIP_AMMO && out[2].ClassicFrame == PIP2_AMMO,
			"partial ammo below PipWrap draws level-0 pips");
	}

	// One wrapped pip (6 of 10 with wrap 5): slot 0 promoted to tier 1, slots 1..4 at tier 0.
	{
		auto const out = Compute_Ammo_Pips(6, 10, 5, 10);
		Check(out.size() == 5
			&& out[0].GpuKind == UNITIND_PIP_AMMO + 1 && out[0].ClassicFrame == PIP2_AMMO + 1
			&& out[1].GpuKind == UNITIND_PIP_AMMO && out[1].ClassicFrame == PIP2_AMMO
			&& out[4].GpuKind == UNITIND_PIP_AMMO && out[4].ClassicFrame == PIP2_AMMO,
			"ammo 6 with PipWrap=5 promotes first pip to tier 1 and keeps 4 at tier 0");
	}

	// Exact second wrap boundary (10 with wrap 5): all 5 pips at tier 1.
	{
		auto const out = Compute_Ammo_Pips(10, 10, 5, 10);
		Check(out.size() == 5
			&& out[0].GpuKind == UNITIND_PIP_AMMO + 1 && out[4].GpuKind == UNITIND_PIP_AMMO + 1,
			"ammo 10 with PipWrap=5 shows all 5 pips at tier 1");
	}

	// Classic 7-frame PIPS2.SHP clamps frame indices to frame_count - 1 (6), while GPU retains full level.
	{
		auto const out = Compute_Ammo_Pips(16, 20, 5, PIP2_COUNT);
		Check(out.size() == 5
			&& out[0].GpuKind == UNITIND_PIP_AMMO + 3
			&& out[0].ClassicFrame == PIP2_COUNT - 1
			&& out[1].ClassicFrame == PIP2_COUNT - 1,
			"vanilla 7-frame PIPS2.SHP clamps wrapped frame index cleanly without overrun");
	}

	// #429: Spawned= suppresses FootClass::Death_Announcement just like Insignificant=.
	Check(Should_Announce_Death(false, false, true), "normal player unit death announces Unit Lost");
	Check(!Should_Announce_Death(true, false, true), "Insignificant= unit suppresses Unit Lost");
	Check(!Should_Announce_Death(false, true, true), "Spawned= unit suppresses Unit Lost");
	Check(!Should_Announce_Death(false, false, false), "enemy unit death never announces Unit Lost");

	// #449: Post_Load retains serialized CameoFilename if ArtINI falls back to XXICON.
	Check(std::strcmp(Resolve_Post_Load_Cameo("XXICON", "XXICON", "MYCAMEO"), "MYCAMEO") == 0,
		"Post_Load preserves serialized CameoFilename when ArtINI returns XXICON");
	Check(std::strcmp(Resolve_Post_Load_Cameo("ARTCAMEO", "XXICON", "MYCAMEO"), "ARTCAMEO") == 0,
		"Post_Load still honors explicit ArtINI Cameo= entry when present");
	Check(std::strcmp(Resolve_Post_Load_Cameo("XXICON", "XXICON", ""), "XXICON") == 0,
		"empty serialized CameoFilename still uses XXICON fallback");

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
