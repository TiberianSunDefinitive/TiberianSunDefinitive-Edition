/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "quarantine.h"

#include <cstdio>
#include <random>
#include <vector>

namespace {

int _Failures = 0;

void Check(bool cond, char const * what)
{
	std::printf("%-80s %s\n", what, cond ? "ok" : "FAILED");
	if (!cond) {
		++_Failures;
	}
}

void Check_Exemptions()
{
	using namespace Quarantine;
	// Neutral commercial/residential Tokyo buildings black out inside a quarantine ring.
	Check(!Is_Exempt_Structure("TKCRP1S", false, true), "neutral corporate tower is blacked out");
	Check(!Is_Exempt_Structure("TKKNB1E", false, true), "neutral konbini is blacked out");
	Check(!Is_Exempt_Structure("TKIZK1N", false, true), "neutral izakaya is blacked out");
	Check(!Is_Exempt_Structure("TKMNS1W", false, true), "neutral manshon is blacked out");
	Check(!Is_Exempt_Structure("", false, true), "empty neutral name is not exempt");

	// Player-owned buildings, tech structures, GDI/OLL/civic emergency facilities, and TKQ* quarantine structures stay powered.
	Check(Is_Exempt_Structure("TKCRP1S", false, false), "player-garrisoned civilian tower is exempt");
	Check(Is_Exempt_Structure("TKSHRN1", true, true), "neutral tech building is exempt");
	Check(Is_Exempt_Structure("TKGDICS", false, true), "GDI checkpoint stays powered");
	Check(Is_Exempt_Structure("TKSCRBS", false, true), "GDI sonic air-scrubber stays powered");
	Check(Is_Exempt_Structure("TKMIC4S", false, true), "GDI sensor pylon stays powered");
	Check(Is_Exempt_Structure("TKHOSPS", false, true), "Tokyo hospital stays powered");
	Check(Is_Exempt_Structure("TKFIRES", false, true), "Tokyo fire station stays powered");
	Check(Is_Exempt_Structure("CAOSLO", false, true), "OLL Blue Tiberium silo stays powered");
	Check(Is_Exempt_Structure("TKQMSNS", false, true), "shrouded quarantine manshon keeps hazard beacons lit");
	Check(Is_Exempt_Structure("TKQPYLS", false, true), "GDI sonic containment pylon stays powered");
	Check(Is_Exempt_Structure("GAWEAP", false, true), "GDI military building stays powered");
}

void Check_Proximity_And_Trees()
{
	using namespace Quarantine;
	Check(Proximity_Stage(0.0f, 0u) == 2 && Proximity_Stage(1.5f, 0x8000u) == 2, "close Tiberium cells select stage 2");
	Check(Proximity_Stage(4.5f, 0x8000u) == 1, "mid-ring Tiberium cells select stage 1");
	Check(Proximity_Stage(9.0f, 0u) == 0 && Proximity_Stage(15.0f, 0xFFFFu) == 0, "clean blocks far from Tiberium stay strictly stage 0");

	Check(Should_Use_Proximity_Stage(true, false, true), "Blue Zone uses proximity staging for staged urban tiles");
	Check(!Should_Use_Proximity_Stage(true, false, false), "Blue Zone skips proximity staging when tile has no stages");
	Check(!Should_Use_Proximity_Stage(false, false, true), "non-Blue-Zone theaters preserve ambient noise staging");
	Check(Should_Use_Proximity_Stage(false, true, false), "farm tiles keep proximity staging in all theaters");

	std::mt19937 rng(2030);
	auto roll = [&](int lo, int hi) { return(std::uniform_int_distribution<int>(lo, hi)(rng)); };
	int stage2_near = 0, stage0_far = 0;
	for (int i = 0; i < 100; ++i) {
		if (BlueZone_Tree_Stage(80, 0, roll) == 2) ++stage2_near;
		if (BlueZone_Tree_Stage(900, 0, roll) == 0) ++stage0_far;
	}
	Check(stage2_near >= 55, "park trees right beside Tiberium mostly crystallize to stage 2");
	Check(stage0_far == 100, "park trees far from Tiberium stay 100% healthy stage 0");
}

void Check_Pad_Planning()
{
	using namespace Quarantine;
	PadPlanInput in;
	in.Width = 64;
	in.Height = 64;
	in.Symmetry = RMGSymmetry::Mode::Rot180;
	in.CenterSum = 63;
	size_t const N = size_t(in.Width) * size_t(in.Height);
	in.ValidMask.assign(N, 1);
	in.WaterMask.assign(N, 0);
	in.HillMask.assign(N, 0);
	in.ParkMask.assign(N, 0);
	in.RiverbankMask.assign(N, 0);
	in.TiberiumMask.assign(N, 0);

	auto idx = [&](int x, int y) { return(size_t(y) * size_t(in.Width) + size_t(x)); };

	// 1. Symmetric OLL Blue Vinifera field pair (urban)
	for (int dy = 0; dy < 4; ++dy) {
		for (int dx = 0; dx < 4; ++dx) {
			in.TiberiumMask[idx(12 + dx, 12 + dy)] = 2;
			in.TiberiumMask[idx(in.CenterSum - (12 + dx), in.CenterSum - (12 + dy))] = 2;
		}
	}
	// 2. Symmetric Municipal Green Riparius field pair (urban)
	for (int dy = 0; dy < 3; ++dy) {
		for (int dx = 0; dx < 4; ++dx) {
			in.TiberiumMask[idx(44 + dx, 14 + dy)] = 1;
			in.TiberiumMask[idx(in.CenterSum - (44 + dx), in.CenterSum - (14 + dy))] = 1;
		}
	}
	// 3. Symmetric Park Green field pair (breach cordon, no poured concrete basin)
	for (int dy = -2; dy <= 5; ++dy) {
		for (int dx = -2; dx <= 5; ++dx) {
			in.ParkMask[idx(28 + dx, 10 + dy)] = 1;
			in.ParkMask[idx(in.CenterSum - (28 + dx), in.CenterSum - (10 + dy))] = 1;
		}
	}
	for (int dy = 0; dy < 3; ++dy) {
		for (int dx = 0; dx < 3; ++dx) {
			in.TiberiumMask[idx(28 + dx, 10 + dy)] = 1;
			in.TiberiumMask[idx(in.CenterSum - (28 + dx), in.CenterSum - (10 + dy))] = 1;
		}
	}

	PadPlanOutput const out = Plan_Quarantine_Pads(in);
	Check(out.BluePadFields == 2, "two OLL Blue Vinifera pad fields detected");
	Check(out.MunicipalPadFields == 2, "two urban Municipal Green pad fields detected");
	Check(out.BreachFields == 2, "two park Green Breach Cordon fields detected");
	Check(out.PadCells > 0 && out.ThroatCells >= 8, "containment pads carve wide harvester entry throats");
	Check(out.ShoulderCells > 0, "Blue Vinifera pads reserve buildable decon apron shoulders");

	// Verify park breach fields stay on natural soil (PAD_NONE) while marking breach ring (QuarantineZone == 2).
	Check(out.PadTile[idx(29, 11)] == PAD_NONE, "park breach field stays on natural soil without concrete pad");
	Check(out.QuarantineZone[idx(26, 10)] == 2 || out.QuarantineZone[idx(33, 10)] == 2, "park breach field stamps QuarantineZone=2 breach rim");

	// Verify OLL Blue field uses Blue blast slabs (PAD_BLUE_0..+3) and Municipal Green uses PAD_INTERIOR.
	Check(out.PadTile[idx(13, 13)] >= PAD_BLUE_0 && out.PadTile[idx(13, 13)] < PAD_BLUE_0 + PAD_BLUE_COUNT, "Blue Vinifera interior uses OLL blast basin tiles");
	Check(out.PadTile[idx(45, 15)] == PAD_INTERIOR, "Municipal Green interior uses brushed ferro-concrete slab");

	// Verify Rot180 symmetry on pad presence, throat presence, decon shoulders, and quarantine rings.
	bool sym_ok = true;
	for (int y = 0; y < in.Height && sym_ok; ++y) {
		for (int x = 0; x < in.Width; ++x) {
			size_t const k1 = idx(x, y);
			size_t const k2 = idx(in.CenterSum - x, in.CenterSum - y);
			bool const p1 = out.PadTile[k1] != PAD_NONE;
			bool const p2 = out.PadTile[k2] != PAD_NONE;
			bool const t1 = out.PadTile[k1] >= PAD_THROAT_N && out.PadTile[k1] <= PAD_THROAT_W;
			bool const t2 = out.PadTile[k2] >= PAD_THROAT_N && out.PadTile[k2] <= PAD_THROAT_W;
			if (p1 != p2 || t1 != t2 || out.QuarantineZone[k1] != out.QuarantineZone[k2]) {
				std::printf("  SYM MISMATCH at (%d,%d)<->(%d,%d): pad=%u/%u qz=%u/%u tib=%u/%u\n",
					x, y, in.CenterSum - x, in.CenterSum - y,
					out.PadTile[k1], out.PadTile[k2],
					out.QuarantineZone[k1], out.QuarantineZone[k2],
					in.TiberiumMask[k1], in.TiberiumMask[k2]);
				sym_ok = false;
				break;
			}
		}
	}
	Check(sym_ok, "Rot180 symmetry holds across pads, harvester throats, shoulders, and rings");

	// 4. Verify diamond/irregular Tiberium blob near a diagonal canal/bridge regularizes cleanly
	//    without 1-cell sawtooth corners and stays strictly clear of water/hills with a closed curb.
	PadPlanInput in2;
	in2.Width = 40;
	in2.Height = 40;
	size_t const N2 = size_t(in2.Width) * size_t(in2.Height);
	in2.ValidMask.assign(N2, 1);
	in2.WaterMask.assign(N2, 0);
	in2.HillMask.assign(N2, 0);
	in2.TiberiumMask.assign(N2, 0);
	auto idx2 = [&](int x, int y) { return(size_t(y) * size_t(in2.Width) + size_t(x)); };
	for (int t = 0; t < 40; ++t) {
		if (t + 2 < 40) in2.WaterMask[idx2(t, 28 - t / 3)] = 1;
	}
	// Diamond-shaped Tiberium blob that previously caused 45-degree 1-cell sawtooth steps.
	for (int dy = -3; dy <= 3; ++dy) {
		for (int dx = -3; dx <= 3; ++dx) {
			if (std::abs(dx) + std::abs(dy) <= 3) {
				in2.TiberiumMask[idx2(18 + dx, 18 + dy)] = 1;
			}
		}
	}
	PadPlanOutput const out2 = Plan_Quarantine_Pads(in2);
	bool water_clear = true;
	bool curb_closed = true;
	int inner_corners = 0;
	for (int y = 1; y + 1 < in2.Height; ++y) {
		for (int x = 1; x + 1 < in2.Width; ++x) {
			uint8_t const pt = out2.PadTile[idx2(x, y)];
			if (pt == PAD_NONE) continue;
			if (pt >= PAD_INNER_NE && pt <= PAD_INNER_NW) ++inner_corners;
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					if (in2.WaterMask[idx2(x + dx, y + dy)] != 0) water_clear = false;
					if (pt == PAD_INTERIOR && out2.PadTile[idx2(x + dx, y + dy)] == PAD_NONE) curb_closed = false;
				}
			}
		}
	}
	Check(water_clear, "pad curbs and shoulders stay >= 1 cell clear of water/canals");
	Check(curb_closed, "every pad interior cell is enclosed by an unbroken perimeter curb");
	Check(inner_corners <= 2, "diamond Tiberium blob regularizes to clean orthogonal basin without sawtooth steps");
}

void Check_Fallout_Patina()
{
	using namespace Quarantine;
	Check(Fallout_Factor(-1, false) == 0.0f, "negative distance gives zero fallout patina");
	Check(Fallout_Factor(6, false) == 0.0f && Fallout_Factor(12, true) == 0.0f, "structures beyond FALLOUT_REACH stay completely pristine");
	Check(Fallout_Factor(1, false) == 1.0f, "civilian building directly bordering Tiberium takes full patina");
	Check(Fallout_Factor(2, false) > Fallout_Factor(3, false) && Fallout_Factor(3, false) > Fallout_Factor(5, false) && Fallout_Factor(5, false) > 0.0f,
		"fallout patina decays smoothly from 1 to 5 cells");
	Check(Fallout_Factor(1, true) > 0.45f && Fallout_Factor(1, true) < 0.70f,
		"actively scrubbed GDI/OLL facilities take moderated base patina near Tiberium");
	Check(!Is_Actively_Scrubbed("TKCRP1S", false, true), "evacuated corporate tower is not actively scrubbed");
	Check(!Is_Actively_Scrubbed("TKQBRCS", false, true), "breached arcade takes full fallout patina");
	Check(!Is_Actively_Scrubbed("TKQMSNS", false, true), "shrouded quarantine manshon takes full fallout patina");
	Check(Is_Actively_Scrubbed("TKGDICS", false, true), "GDI checkpoint is actively scrubbed");
	Check(Is_Actively_Scrubbed("TKQDCNS", false, true), "GDI mobile decon airlock is actively scrubbed");
}

void Check_Spawners()
{
	using namespace Quarantine;
	Check(std::string(Spawner_Name_For_Species(true, 0)) == "TIBTRE01", "Riparius variant 0 selects TIBTRE01");
	Check(std::string(Spawner_Name_For_Species(true, 1)) == "TIBTRE02", "Riparius variant 1 selects TIBTRE02");
	Check(std::string(Spawner_Name_For_Species(true, 2)) == "TIBTRE03", "Riparius variant 2 selects TIBTRE03");
	Check(std::string(Spawner_Name_For_Species(true, -1)) == "TIBTRE01", "negative Riparius variant clamps to TIBTRE01");
	Check(std::string(Spawner_Name_For_Species(false, 0)) == "BIGBLUE3", "Vinifera selects BIGBLUE3");
	Check(std::string(Spawner_Name_For_Species(false, 2)) == "BIGBLUE3", "Vinifera always selects BIGBLUE3 regardless of variant");
}

} // namespace

int main()
{
	Check_Exemptions();
	Check_Proximity_And_Trees();
	Check_Pad_Planning();
	Check_Fallout_Patina();
	Check_Spawners();
	std::printf("%s\n", _Failures == 0 ? "PASS" : "FAIL");
	return(_Failures == 0 ? 0 : 1);
}
