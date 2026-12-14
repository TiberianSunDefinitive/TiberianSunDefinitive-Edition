/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A destroyed structure collapsing in place (collapsemath.h): its kind, its bands sinking, its dust.

#include "collapsemath.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	using namespace CollapseMath;

	// Kinds: a power plant (2 x 2, art about 70 px), a war factory (4 x 3), a tower on one cell.
	Check(Kind_Of(2, 2, 70) == KIND_SMALL, "a 2 x 2 structure of ordinary height drops as a small one");
	Check(Kind_Of(4, 3, 110) == KIND_LARGE, "a 4 x 3 structure collapses as a large one");
	Check(Kind_Of(1, 1, 90) == KIND_TALL && Kind_Of(2, 2, 160) == KIND_TALL, "art much taller than its footprint leans as it falls");

	// Bands: every column falls in one, the edges in the first and the last.
	int const width = 100;
	Check(Band_Count(width) == 17 && Band_Of(0, width) == 0 && Band_Of(width - 1, width) == 16, "a 100 px picture has 17 bands of 6 px");
	Check(Band_Of(-20, width) == 0 && Band_Of(width + 20, width) == 16, "columns beside the picture take the nearest band");
	Check(Band_Across(0, width) < -0.9f && Band_Across(16, width) > 0.9f && Band_Across(8, width) == 0.0f, "band positions run from -1 to 1");

	// Sinking: standing during the delay, then down, faster and faster, and out of sight by the end of its life.
	uint32_t const seed = 12345u;
	int const tall = 80;
	for (int k = 0; k < 3; k++) {
		Kind const kind = static_cast<Kind>(k);
		bool standing = true;
		bool falling = true;
		bool gone = true;
		for (int band = 0; band < Band_Count(width); band++) {
			standing = standing && Sink_Px(kind, Look::DELAY_S - 0.01f, seed, band, width, tall) == 0;
			int prev = -1;
			for (float t = 0.0f; t < Life(kind); t += 0.05f) {
				int const s = Sink_Px(kind, t, seed, band, width, tall);
				falling = falling && s >= prev;
				prev = s;
			}
			gone = gone && Sink_Px(kind, Life(kind), seed, band, width, tall) >= tall + 2;
		}
		Check(standing, "every band stands while the blasts go off");
		Check(falling, "and only ever goes down");
		Check(gone, "and is out of sight before the collapse is forgotten");
	}
	float const s0 = Band_Start(KIND_SMALL, 0.0f, seed, 3);
	Check(Band_Sink(KIND_SMALL, s0 + 0.25f * Look::DROP_S[0], s0, seed, 3) < 0.25f, "a band starts slowly and speeds up");

	// A large structure gives way in the middle first.
	float middle = 0.0f;
	float edges = 0.0f;
	for (uint32_t s = 0; s < 64; s++) {
		middle += Band_Start(KIND_LARGE, 0.0f, s, 8);
		edges += Band_Start(KIND_LARGE, 1.0f, s, 16);
	}
	Check(middle < edges, "a large structure's middle starts before its sides");

	// Only a tall one leans, to one side, by up to its share of its rise.
	Check(Lean_Px(KIND_SMALL, 1.0f, 100, seed) == 0.0f && Lean_Px(KIND_LARGE, 1.0f, 100, seed) == 0.0f, "small and large ones do not lean");
	float const lean = Lean_Px(KIND_TALL, 1.0f, 100, seed);
	Check(lean != 0.0f && std::fabs(lean) <= Look::LEAN_SHARE * 100.0f + 1e-3f, "a tall one leans by its share of its rise");

	// Dust: none before the drop, thickest soon after, gone by the end.
	Check(Dust_Level(0.0f) == 0.0f && Dust_Level(Look::DELAY_S + Look::DUST_PEAK_S) > 0.99f, "dust rises once the drop starts");
	Check(Dust_Level(Look::DELAY_S + Look::DUST_S) == 0.0f && Dust_Level(Look::DELAY_S + 0.8f * Look::DUST_S) < 0.1f, "and settles");
	Check(Life(KIND_SMALL) >= Look::DELAY_S + Look::DUST_S, "a collapse lives until its dust has settled");

	// Smoke: starts as the drop starts, outlives the dust and the blasts by far, thins out and stops.
	Check(Smoke_Level(0.0f) == 0.0f && Smoke_Level(Look::SMOKE_START_S + Look::SMOKE_FULL_S) > 0.99f, "smoke builds up once the structure falls");
	Check(Smoke_Level(Look::DELAY_S + Look::DUST_S) > 0.9f, "it is still thick when the dust has settled");
	Check(Smoke_Level(Look::SMOKE_START_S + Look::SMOKE_S - 0.5f * Look::SMOKE_FADE_S) < 0.3f && Smoke_Level(Look::SMOKE_START_S + Look::SMOKE_S) == 0.0f, "then thins out and stops");
	bool thinning = true;
	for (float t = Look::SMOKE_START_S + Look::SMOKE_S - Look::SMOKE_FADE_S; t < Look::SMOKE_START_S + Look::SMOKE_S; t += 0.1f) {
		thinning = thinning && Smoke_Level(t + 0.1f) <= Smoke_Level(t) + 1e-5f;
	}
	Check(thinning, "and only thins while it fades");
	for (int k = 0; k < 3; k++) {
		Check(Life(static_cast<Kind>(k)) >= Look::SMOKE_START_S + Look::SMOKE_S + Look::SMOKE_PUFF_S, "a collapse lives until its last puff of smoke is gone");
	}
	// Puff slots: staggered, each running its life again and again while the smoke lasts.
	int const puffs = Smoke_Puffs(6);
	float age = 0.0f, born = 0.0f;
	int cycle = 0;
	Check(!Smoke_Puff(Look::SMOKE_START_S - 0.1f, 0, puffs, age, born, cycle), "no puff before the smoke starts");
	Check(Smoke_Puff(Look::SMOKE_START_S + 0.1f, 0, puffs, age, born, cycle) && cycle == 0 && age > 0.0f && age < 0.1f, "the first slot puffs at once");
	Check(!Smoke_Puff(Look::SMOKE_START_S + 0.1f, puffs - 1, puffs, age, born, cycle), "the last slot waits its turn");
	bool always = true;
	bool ages = true;
	for (float t = Look::SMOKE_START_S + Look::SMOKE_PUFF_S; t < Look::SMOKE_START_S + 0.5f * Look::SMOKE_S; t += 0.25f) {
		int alive = 0;
		for (int i = 0; i < puffs; i++) {
			if (Smoke_Puff(t, i, puffs, age, born, cycle)) {
				alive++;
				ages = ages && age >= 0.0f && age < 1.0f && std::fabs(born + age * Look::SMOKE_PUFF_S - t) < 1e-3f;
			}
		}
		always = always && alive == puffs;
	}
	Check(always && ages, "while the smoke is thick every slot has a puff, of a sensible age");
	Check(!Smoke_Puff(Look::SMOKE_START_S + Look::SMOKE_S + Look::SMOKE_PUFF_S + 0.1f, 0, puffs, age, born, cycle), "no puff after the smoke has stopped");

	// Parts above the body (a radar dish, a smokestack) sink with it out of sight.
	Check(Sink_Span(10, 90, 30) == 80 && Sink_Span(10, 90, -15) == 105 && Sink_Span(10, 5, 10) == 0, "the sink span reaches the highest part");

	// Counts stay small: the cost of one collapse.
	Check(Skirt_Puffs(1) >= Look::SKIRT_MIN && Skirt_Puffs(100) == Look::SKIRT_MAX, "dust puffs grow with the footprint, to a cap");
	Check(Chunks(100) == Look::CHUNK_MAX && Billows(100) == Look::BILLOW_MAX && Smoke_Puffs(100) == Look::SMOKE_MAX, "pieces, billows and smoke puffs are capped");
	Check(Skirt_Puffs(12) > Skirt_Puffs(4) && Smoke_Puffs(12) > Smoke_Puffs(4), "a bigger structure raises more dust and smoke");

	// Vehicle death math: ballistic arc bounce, chassis heave, sinking, walker buckling.
	{
		float z = 0.0f;
		float t_hit = -1.0f;
		bool bounced = false;
		Check(VehicleDeathMath::Ballistic_Arc(12.0f, 180.0f, 480.0f, 0.25f, 0.0f, 0.34f, z, t_hit, bounced),
			"ballistic arc stays active mid-flight");
		Check(z > 12.0f && !bounced, "upward velocity carries launched turret higher before impact");

		bool still = VehicleDeathMath::Ballistic_Arc(12.0f, 180.0f, 480.0f, 0.90f, 0.0f, 0.34f, z, t_hit, bounced);
		Check(still && bounced && z >= 0.0f && t_hit > 0.0f && t_hit < 0.90f,
			"ballistic arc bounces off the ground with positive rebound");

		float p0 = 0.0f, r0 = 0.0f, l0 = 0.0f;
		float p1 = 0.0f, r1 = 0.0f, l1 = 0.0f;
		VehicleDeathMath::Hull_Heave(0.08f, 0x12345678u, p0, r0, l0);
		VehicleDeathMath::Hull_Heave(1.10f, 0x12345678u, p1, r1, l1);
		Check(l0 > l1 && l1 == 0.0f, "blast heave lifts hull early and settles back cleanly");
		Check(VehicleDeathMath::Hull_Sink_Share(0.20f, VehicleDeathMath::Look::VOXEL_HULL_S) == 0.0f
			&& VehicleDeathMath::Hull_Sink_Share(VehicleDeathMath::Look::VOXEL_HULL_S, VehicleDeathMath::Look::VOXEL_HULL_S) >= 0.999f,
			"hull sink share waits until end-of-life then settles cleanly");

		float shake = 0.0f, overload = 0.0f, lean = 0.0f, drop = 0.0f;
		VehicleDeathMath::Walker_Buckle(0.12f, 0xCAFEBABEu, shake, overload, lean, drop);
		Check(overload > 0.0f && lean == 0.0f && drop == 0.0f,
			"walker overload phase shakes and sparks before buckling");
		VehicleDeathMath::Walker_Buckle(VehicleDeathMath::Look::WALKER_COLLAPSE_S, 0xCAFEBABEu, shake, overload, lean, drop);
		Check(std::fabs(lean) >= 0.99f && drop >= 0.99f && overload == 0.0f,
			"walker buckle finishes full lean and collapse by end of collapse");
	}

	// Phase B/C: archetype mode selection (Blowout, Topple, Implode, Sink) and determinism.
	{
		BuildingProfile c4_factory;
		c4_factory.FootprintW = 4;
		c4_factory.FootprintH = 3;
		c4_factory.ArtHeightPx = 110;
		c4_factory.IsIndustrial = true;
		c4_factory.IsC4Kill = true;
		Check(Select_Mode(c4_factory, seed) == COLLAPSE_BLOWOUT,
			"C4 demolition kill overrides industrial structure to outward blowout");

		BuildingProfile volatile_silo;
		volatile_silo.FootprintW = 1;
		volatile_silo.FootprintH = 1;
		volatile_silo.ArtHeightPx = 45;
		volatile_silo.TiberiumCapacity = 1500;
		volatile_silo.IsVolatile = true;
		Check(Select_Mode(volatile_silo, seed) == COLLAPSE_BLOWOUT,
			"exploding/volatile silo selects outward blowout");

		BuildingProfile turret;
		turret.FootprintW = 1;
		turret.FootprintH = 1;
		turret.ArtHeightPx = 42;
		turret.IsDefense = true;
		turret.IsTurreted = true;
		Mode const turret_mode = Select_Mode(turret, seed);
		Check(turret_mode == COLLAPSE_IMPLODE || turret_mode == COLLAPSE_SINK,
			"small turreted defense crumbles or caves inward cleanly");

		BuildingProfile power_small;
		power_small.FootprintW = 2;
		power_small.FootprintH = 2;
		power_small.ArtHeightPx = 60;
		power_small.PowerOutput = 100;
		Mode const pwr_mode = Select_Mode(power_small, seed);
		Check(pwr_mode == COLLAPSE_IMPLODE || pwr_mode == COLLAPSE_SINK,
			"standard power plant collapses via implosion or sink rather than giant chunks");

		BuildingProfile generic_plain;
		generic_plain.FootprintW = 2;
		generic_plain.FootprintH = 2;
		generic_plain.ArtHeightPx = 64;
		Mode const gen_mode = Select_Mode(generic_plain, seed);
		Check(gen_mode == COLLAPSE_SINK || gen_mode == COLLAPSE_IMPLODE,
			"ordinary small building reserves blowout for C4 and volatile structures");

		BuildingProfile tower;
		tower.FootprintW = 2;
		tower.FootprintH = 2;
		tower.ArtHeightPx = 120;
		tower.IsTower = true;
		tower.IsEnergyDefense = true;
		Check(Select_Mode(tower, seed) == COLLAPSE_TOPPLE,
			"tall radar/obelisk/SAM/tech tower selects asymmetric topple");

		BuildingProfile tall_civ;
		tall_civ.FootprintW = 1;
		tall_civ.FootprintH = 1;
		tall_civ.ArtHeightPx = 105;
		Check(Select_Mode(tall_civ, seed) == COLLAPSE_TOPPLE,
			"tall civilian tower aspect selects asymmetric topple");

		BuildingProfile industrial;
		industrial.FootprintW = 4;
		industrial.FootprintH = 3;
		industrial.ArtHeightPx = 96;
		industrial.IsIndustrial = true;
		industrial.IsRefinery = true;
		Check(Select_Mode(industrial, seed) == COLLAPSE_IMPLODE,
			"large industrial/production structure selects staggered implosion");

		BuildingProfile bunker;
		bunker.FootprintW = 2;
		bunker.FootprintH = 2;
		bunker.ArtHeightPx = 56;
		bunker.IsBunker = true;
		Check(Select_Mode(bunker, seed) == COLLAPSE_SINK,
			"heavy concrete bunker retains enhanced progressive sink");

		// Deterministic across identical inputs without RNG state.
		BuildingProfile generic_small;
		generic_small.FootprintW = 2;
		generic_small.FootprintH = 2;
		generic_small.ArtHeightPx = 64;
		Mode const m_a = Select_Mode(generic_small, 0xABCDEF01u);
		Mode const m_b = Select_Mode(generic_small, 0xABCDEF01u);
		Check(m_a == m_b, "mode selection is strictly deterministic for a fixed seed");
	}

	// Phase C: kind & cause effect classification (Power electric, Tiberium green, Defense capacitor).
	{
		BuildingProfile power;
		power.PowerOutput = 100;
		Check(Effect_Of(power) == EFFECT_POWER, "power plant maps to electrical overload effect");

		BuildingProfile refinery;
		refinery.IsRefinery = true;
		refinery.TiberiumCapacity = 2000;
		Check(Effect_Of(refinery) == EFFECT_TIBERIUM, "refinery/silo maps to Tiberium energy effect");

		BuildingProfile obelisk;
		obelisk.IsEnergyDefense = true;
		Check(Effect_Of(obelisk) == EFFECT_DEFENSE, "obelisk/energy defense maps to capacitor discharge effect");

		BuildingProfile plain;
		Check(Effect_Of(plain) == EFFECT_NONE, "ordinary building maps to standard effect");
	}

	// Irregular sprite chunk fracture partitioning: exact zero-gap, zero-overlap full coverage.
	{
		int const sw = 120;
		int const sh = 90;
		SpriteChunkRect rects[20] = {};
		int const n = Build_Fracture_Rects(sw, sh, 4, 3, seed, rects, 20);
		Check(n == 12, "4x3 fracture partition produces 12 structural chunks");

		int area = 0;
		bool in_bounds = true;
		bool disjoint = true;
		for (int i = 0; i < n; i++) {
			SpriteChunkRect const & r = rects[i];
			area += r.W * r.H;
			if (r.X < 0 || r.Y < 0 || r.W <= 0 || r.H <= 0 || r.X + r.W > sw || r.Y + r.H > sh
				|| r.NormX < -1.0f || r.NormX > 1.0f || r.NormY < -1.0f || r.NormY > 1.0f) {
				in_bounds = false;
			}
			for (int j = i + 1; j < n; j++) {
				SpriteChunkRect const & o = rects[j];
				bool const overlap = (r.X < o.X + o.W) && (r.X + r.W > o.X) && (r.Y < o.Y + o.H) && (r.Y + r.H > o.Y);
				if (overlap) {
					disjoint = false;
				}
			}
		}
		Check(in_bounds && disjoint && area == sw * sh,
			"fracture chunks cover the exact sprite rectangle without gaps or overlaps");
	}

	// Ballistic chunk kinematics: airborne flight, ground bounce, bounded height, and finite termination.
	{
		ChunkParams const cp = Make_Chunk_Params(COLLAPSE_BLOWOUT, EFFECT_POWER, false, 0.6f, -0.6f, 28.0f, Look::BLOWOUT_PRE_S, seed, 3);
		ChunkParams const cp_c4 = Make_Chunk_Params(COLLAPSE_BLOWOUT, EFFECT_POWER, true, 0.6f, -0.6f, 28.0f, Look::BLOWOUT_PRE_C4_S, seed, 3);
		Check(std::hypot(cp_c4.VxPx, cp_c4.GroundVyPx) > std::hypot(cp.VxPx, cp.GroundVyPx),
			"C4 blowout imparts stronger outward impulse than non-C4 shatter");

		ChunkState st;
		Eval_Chunk(cp, 0.0f, st);
		Check(st.Active && !st.Airborne && st.ScreenDxPx == 0.0f && st.ScreenDyPx == 0.0f && st.HeightPx == cp.StartHeightPx,
			"chunk sits cleanly in place before launch");

		bool saw_air = false;
		bool saw_bounce = false;
		bool non_negative_height = true;
		bool finite_pos = true;
		for (float t = cp.StartTime; t < cp.StartTime + cp.Life; t += 0.04f) {
			Eval_Chunk(cp, t, st);
			if (!std::isfinite(st.ScreenDxPx) || !std::isfinite(st.ScreenDyPx) || !std::isfinite(st.HeightPx)) {
				finite_pos = false;
			}
			if (st.HeightPx < -1e-4f) {
				non_negative_height = false;
			}
			if (st.Airborne && !st.Bounced) {
				saw_air = true;
			}
			if (st.Bounced && st.Airborne && st.HeightPx > 0.5f) {
				saw_bounce = true;
			}
		}
		Check(saw_air && saw_bounce && non_negative_height && finite_pos,
			"ballistic chunk flies, rebounds above ground, and stays bounded");

		Eval_Chunk(cp, cp.StartTime + cp.Life + 0.05f, st);
		Check(!st.Active && st.FadeShare == 0.0f,
			"ballistic chunk terminates cleanly at end of life");
	}

	// Tower shear & topple kinematics + stump crumble.
	{
		int const split = Topple_Split_Row(10, 110, seed);
		Check(split >= 18 && split <= 102, "tower fracture split sits mid-height");

		ToppleParams const tp = Make_Topple_Params(seed);
		ToppleSliceState lo, hi, end_st;
		Eval_Topple_Slice(tp, tp.DelayS + 0.6f * tp.FallS, 12.0f, seed, lo);
		Eval_Topple_Slice(tp, tp.DelayS + 0.6f * tp.FallS, 48.0f, seed, hi);
		Check(std::fabs(hi.DxPx) > std::fabs(lo.DxPx) && hi.DyPx > lo.DyPx && !hi.Crashed,
			"upper tower slices arc further sideways and down than lower slices");

		Eval_Topple_Slice(tp, tp.DelayS + tp.FallS + tp.SettleS + 0.05f, 48.0f, seed, end_st);
		Check(end_st.Crashed && end_st.FadeShare == 0.0f,
			"toppled spire finishes crash and settles cleanly");

		int const stump_h = 110 - split;
		int prev_s = -1;
		bool stump_mono = true;
		for (float t = 0.0f; t <= Mode_Life(COLLAPSE_TOPPLE, KIND_TALL); t += 0.1f) {
			int const s = Topple_Stump_Sink_Px(t, seed, 4, width, stump_h);
			stump_mono = stump_mono && (s >= prev_s);
			prev_s = s;
		}
		Check(stump_mono && Topple_Stump_Sink_Px(Mode_Life(COLLAPSE_TOPPLE, KIND_TALL), seed, 4, width, stump_h) >= stump_h + 2,
			"tower stump crumbles monotonically out of sight");
	}

	// Industrial implosion: staggered cook-off blasts and inward wall buckling.
	{
		int const blasts = Implode_Cook_Blast_Count(12);
		bool blasts_ordered = blasts >= 3 && blasts <= 6;
		for (int i = 0; i < blasts; i++) {
			float const tb = Implode_Cook_Blast_Time(i, blasts, seed);
			blasts_ordered = blasts_ordered && (tb > 0.0f && tb < Look::IMPLODE_COOK_S);
		}
		Check(blasts_ordered && Implode_Blast_Pulse(0.25f, 0.20f) > 0.3f && Implode_Blast_Pulse(0.60f, 0.20f) == 0.0f,
			"industrial implosion cook-off blasts fire in stagger and decay cleanly");

		Check(Implode_Band_Start(0.0f, seed, 8) < Implode_Band_Start(1.0f, seed, 16),
			"implosion core starts collapsing before outer walls");
		Check(Implode_Band_Buckle_X(-1.0f, 1.0f, 120) > 0.0f
			&& Implode_Band_Buckle_X(1.0f, 1.0f, 120) < 0.0f
			&& Implode_Band_Buckle_X(0.0f, 1.0f, 120) == 0.0f,
			"implosion pulls outer walls inward toward the core pit");

		// Rapid in-place fracture band collapse for C4 / volatile blowout (zero large rectangular crops).
		float const b_start = Blowout_Band_Start(0.5f, seed, 4, Look::BLOWOUT_PRE_C4_S);
		Check(b_start >= Look::BLOWOUT_PRE_C4_S * 0.5f
			&& Blowout_Band_Sink(b_start + 0.05f, b_start, seed, 4) > 0.0f
			&& Blowout_Band_Sink(b_start + 1.0f, b_start, seed, 4) == 1.0f
			&& std::fabs(Blowout_Band_Shear_X(1.0f, 0.5f, seed, 4, width)) <= 8.0f,
			"blowout bands collapse cleanly downward inside the building footprint");
	}

	// Dynamic GPU flash light curves & lifetime termination.
	{
		LightPulse const lp_pow = Eval_Building_Light(COLLAPSE_BLOWOUT, EFFECT_POWER, false, false, 0.15f, 4, seed);
		Check(lp_pow.Active && lp_pow.B > lp_pow.R && lp_pow.G > lp_pow.R,
			"power plant overload emits cyan-blue GPU flash light");

		LightPulse const lp_tib = Eval_Building_Light(COLLAPSE_IMPLODE, EFFECT_TIBERIUM, false, false, 0.15f, 6, seed);
		Check(lp_tib.Active && lp_tib.G > lp_tib.R && lp_tib.G > lp_tib.B,
			"Tiberium refinery/silo emits emerald-green GPU flash light");

		LightPulse const lp_tib_blue = Eval_Building_Light(COLLAPSE_BLOWOUT, EFFECT_TIBERIUM, false, true, 0.15f, 4, seed);
		Check(lp_tib_blue.Active && lp_tib_blue.B > lp_tib_blue.R && lp_tib_blue.B > lp_tib_blue.G,
			"blue Tiberium storage emits blue GPU flash light");

		LightPulse const lp_def = Eval_Building_Light(COLLAPSE_TOPPLE, EFFECT_DEFENSE, false, false, 0.15f, 2, seed);
		Check(lp_def.Active && lp_def.R > lp_def.G && lp_def.G > lp_def.B,
			"energy defense tower emits red-amber capacitor discharge GPU light");

		LightPulse const lp_c4 = Eval_Building_Light(COLLAPSE_BLOWOUT, EFFECT_NONE, true, false, Look::BLOWOUT_PRE_C4_S, 4, seed);
		Check(lp_c4.Active && lp_c4.R >= lp_c4.G && lp_c4.G > lp_c4.B && lp_c4.Strength > 0.7f,
			"C4 internal kill peaks with bright white-orange ignition pulse");

		Check(!Eval_Building_Light(COLLAPSE_BLOWOUT, EFFECT_POWER, true, false, 5.0f, 4, seed).Active,
			"all GPU flash lights extinguish cleanly after their effect window");

		for (int m = 0; m < 4; m++) {
			float const ml = Mode_Life(static_cast<Mode>(m), KIND_LARGE);
			Check(ml > 2.0f && ml < 30.0f, "mode lifetime stays bounded and finite");
		}
	}

	// The body picture: a structure killed during its build-up keeps a copy when its type frees the build-up art.
	{
		char const type_image[4] = {};
		char const buildup[4] = {};
		char const deploying[4] = {};
		Check(Body_Needs_Own_Copy(buildup, buildup, true, true),
			"a body drawn with build-up art the type frees after use takes its own copy");
		Check(!Body_Needs_Own_Copy(type_image, buildup, true, true) && !Body_Needs_Own_Copy(deploying, buildup, true, true),
			"a finished structure's image and a deploying picture are borrowed");
		Check(!Body_Needs_Own_Copy(buildup, buildup, true, false) && !Body_Needs_Own_Copy(buildup, buildup, false, true),
			"build-up art the type keeps (no FreeBuildup, or loaded with the type) is borrowed");
		Check(!Body_Needs_Own_Copy(type_image, nullptr, true, true) && !Body_Needs_Own_Copy(nullptr, nullptr, true, true),
			"no build-up loaded (a finished structure's type) never asks for a copy");
		Check(Body_Copy_Fits(40, 192, 168, 40, 192, 168), "a copy with the same frames and canvas stands in for the art");
		Check(!Body_Copy_Fits(40, 192, 168, 48, 144, 144) && !Body_Copy_Fits(40, 192, 168, 40, 192, 160)
			&& !Body_Copy_Fits(0, 0, 0, 0, 0, 0), "another set of frames, another canvas or empty art is refused");
	}

	return (Failures == 0) ? 0 : 1;
}
