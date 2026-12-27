/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Vehicle movement dust classification, gauge geometry, dusk/night shading,
// and convoy massing coalescence math (vehicledustmath.h).

#include "vehicledustmath.h"

#include <cmath>
#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-74s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Near(float a, float b, float eps = 1e-4f)
{
	return std::fabs(a - b) < eps;
}

int main()
{
	using namespace VehicleDustMath;

	// 1. _Scale_To_256 fixed-point speed conversion.
	Check(Scale_Speed_To_256(3) == 7, "Speed=3 (MCV/MOBWAR) scales to 7");
	Check(Scale_Speed_To_256(4) == 10, "Speed=4 (Mammoth/Disruptor) scales to 10");
	Check(Scale_Speed_To_256(5) == 12, "Speed=5 (Artillery/SAPC/Devil) scales to 12");
	Check(Scale_Speed_To_256(6) == 15 && TRACK_FAST_SPEED_256 == 15, "Speed=6 threshold scales to 15");

	// 2. Unit classification & exclusions.
	auto const buggy = Classify_Vehicle(true, false, false, false, false, false, true, false, false, SPEED_KIND_WHEEL, Scale_Speed_To_256(10));
	Check(buggy.Eligible && Near(buggy.Strength, WHEEL_K) && !buggy.CanPivotDust, "wheeled buggy gets full WHEEL_K without pivot dust");

	auto const fast_tank = Classify_Vehicle(true, false, false, false, false, false, true, false, false, SPEED_KIND_TRACK, Scale_Speed_To_256(6));
	Check(fast_tank.Eligible && Near(fast_tank.Strength, TRACK_FAST_K) && fast_tank.CanPivotDust, "Speed=6 tank gets fast track profile and pivot dust");

	auto const heavy_tank = Classify_Vehicle(true, false, false, false, false, false, true, false, false, SPEED_KIND_TRACK, Scale_Speed_To_256(4));
	Check(heavy_tank.Eligible && Near(heavy_tank.Strength, TRACK_HEAVY_K) && heavy_tank.LoftScale < fast_tank.LoftScale,
		"Speed=4 Mammoth Tank gets lower heavy-track profile instead of passing Speed>=6");

	auto const apc_dry = Classify_Vehicle(true, false, false, false, false, false, true, false, false, SPEED_KIND_AMPHIBIOUS, Scale_Speed_To_256(8));
	Check(apc_dry.Eligible && Near(apc_dry.Strength, TRACK_FAST_K), "dry amphibious APC raises tracked travel dust");

	auto const apc_wet = Classify_Vehicle(true, false, false, false, false, false, true, true, false, SPEED_KIND_AMPHIBIOUS, Scale_Speed_To_256(8));
	Check(!apc_wet.Eligible, "submerged or wet shoreline APC suppresses dry dust");

	auto const weeder = Classify_Vehicle(true, false, false, false, false, false, true, false, true, SPEED_KIND_TRACK, Scale_Speed_To_256(5));
	Check(weeder.Eligible && Near(weeder.Strength, HARVEST_K), "harvester and vein weeder share HARVEST_K");

	Check(!Classify_Vehicle(false, false, false, false, false, false, true, false, false, SPEED_KIND_WHEEL, Scale_Speed_To_256(8)).Eligible,
		"non-vehicles (Visceroids/Reaper) are excluded even when defaulted to SPEED_WHEEL");
	Check(!Classify_Vehicle(true, true, false, false, false, false, true, false, false, SPEED_KIND_TRACK, Scale_Speed_To_256(8)).Eligible,
		"trains are excluded");
	Check(!Classify_Vehicle(true, false, true, false, false, false, true, false, false, SPEED_KIND_HOVER, Scale_Speed_To_256(8)).Eligible,
		"Limpet drones are excluded");
	Check(!Classify_Vehicle(true, false, false, true, false, false, true, false, false, SPEED_KIND_WHEEL, Scale_Speed_To_256(25)).Eligible,
		"flyers (Hunter-Seeker drones defaulted to SPEED_WHEEL) are excluded");
	Check(!Classify_Vehicle(true, false, false, false, false, false, false, false, false, SPEED_KIND_TRACK, Scale_Speed_To_256(6)).Eligible,
		"cloaked Stealth Tank or stealth-field unit (!can_leave_marks) is excluded");

	// 3. Per-hull emitter layout (single-stream bike vs wide dual-track heavy).
	auto const bike = Emitter_Layout(2, -2, 32, 0);
	Check(bike.SingleStream && std::fabs(bike.LateralLeptons) <= 1.0f, "narrow centerline motorcycle gauge emits a single center stream");

	auto const mcv_left = Emitter_Layout(78, -78, 76, 0);
	auto const mcv_right = Emitter_Layout(78, -78, 76, 1);
	Check(!mcv_left.SingleStream && Near(mcv_left.LateralLeptons, -78.0f) && Near(mcv_right.LateralLeptons, 78.0f) && mcv_left.BackLeptons > bike.BackLeptons,
		"wide heavy vehicle emits from outer track centers and further aft than compact bike");

	// 4. Cornering slip roost boost.
	auto const straight = Slip_Response(0, 18.0f, 3.0f);
	Check(Near(straight.StrengthMul, 1.0f) && Near(straight.OutwardSpeedLpt, 0.0f), "straight driving adds no corner slip boost");

	auto const hard_right = Slip_Response(8, 18.0f, 3.0f);
	Check(hard_right.StrengthMul > 1.20f && hard_right.OutwardSpeedLpt > 15.0f && hard_right.OutwardSign == -1,
		"hard clockwise turn boosts dust and throws roost outward to the left");

	// 5. Surface material palettes.
	Check(!Surface_Look(SURF_NONE).Emits, "non-dusty surface (water/rock/wall/rail) emits nothing");
	Check(Surface_Look(SURF_SAND).AlphaScale > Surface_Look(SURF_GRASS).AlphaScale, "desert sand raises stronger dust than grass turf");
	Check(Surface_Look(SURF_ROAD).Emits && Surface_Look(SURF_ROAD).AlphaScale < 0.30f, "paved road raises only a faint dry shoulder film");
	Check(Surface_Look(SURF_TIBERIUM).G > Surface_Look(SURF_TIBERIUM).R, "Tiberium dust carries olive-green crystal tint");

	// 6. Dusk / night & local lamp shading.
	float const dirt[3] = { 0.62f, 0.55f, 0.42f };
	float const day_shade[3] = { 1.0f, 1.0f, 1.0f };
	float const night_shade[3] = { 0.35f, 0.38f, 0.46f };
	float const neutral_sun[3] = { 1.0f, 1.0f, 1.0f };
	float const dusk_sun[3] = { 1.25f, 0.88f, 0.62f };

	auto const unlit_night = Shade_Lit_Dust(dirt, night_shade, false, neutral_sun, 0.36f);
	auto const lit_day = Shade_Lit_Dust(dirt, day_shade, false, neutral_sun, 1.0f);
	Check(unlit_night.R < lit_day.R * 0.45f && unlit_night.AlphaMul < 0.72f,
		"unlit night dust darkens and fades with terrain so it never glows");

	auto const lamp_lit_night = Shade_Lit_Dust(dirt, night_shade, false, neutral_sun, 0.95f);
	Check(lamp_lit_night.R > unlit_night.R * 1.6f && lamp_lit_night.AlphaMul > unlit_night.AlphaMul,
		"dust inside a streetlamp or headlight pool catches local illumination at night");

	float const dusk_shade[3] = { 0.68f, 0.64f, 0.62f };
	auto const dusk_neutral = Shade_Lit_Dust(dirt, dusk_shade, false, neutral_sun, 0.65f);
	auto const dusk_warm = Shade_Lit_Dust(dirt, dusk_shade, true, dusk_sun, 0.65f);
	Check(dusk_warm.R > dusk_neutral.R && dusk_warm.B < dusk_neutral.B,
		"dusk sunlight warms dust trails toward amber/crimson");

	Check(Water_Night_Shade(0.36f, 0.36f) < 0.60f && Near(Water_Night_Shade(1.0f, 1.0f), 1.0f),
		"water spray shade dims smoothly at night while staying full at midday");

	// 7. Ring newest-first traversal covers entire pool without index-0 dead-zone.
	Check(Ring_Newest_Index(2900, 3072, 0) == 2899 && Ring_Newest_Index(0, 3072, 0) == 3071,
		"newest-first ring index visits latest slots above MAX_DRAWN=2560 and wraps cleanly");

	// 8. Massing grid throttling, perimeter preservation, convoy veil, and hover attenuation.
	MassGrid grid;
	grid.Clear();
	// 3x3 block of dense buckets, 4 vehicles per bucket (36 vehicles in tight formation).
	for (int gy = 4; gy <= 6; ++gy) {
		for (int gx = 4; gx <= 6; ++gx) {
			float const sx = (static_cast<float>(gx) + 0.5f) * MassGrid::CELL_W_PX - EMIT_MARGIN_PX;
			float const sy = (static_cast<float>(gy) + 0.5f) * MassGrid::CELL_H_PX - EMIT_MARGIN_PX;
			for (int k = 0; k < 4; ++k) {
				grid.Add_Vehicle(sx, sy, 1000.0f, 1000.0f, 0.0f, 0.62f, 0.55f, 0.42f, 1.0f, false);
				grid.Add_Hover(sx, sy);
			}
		}
	}

	float const center_sx = 5.5f * MassGrid::CELL_W_PX - EMIT_MARGIN_PX;
	float const center_sy = 5.5f * MassGrid::CELL_H_PX - EMIT_MARGIN_PX;
	bool center_perim = true;
	int const center_density = grid.Query_Vehicle_Neighborhood(center_sx, center_sy, 1.0f, 0.0f, center_perim);
	Check(!center_perim && center_density >= 10, "interior convoy bucket detects high density and non-perimeter status");

	float const tail_sx = 6.5f * MassGrid::CELL_W_PX - EMIT_MARGIN_PX;
	float const tail_sy = 5.5f * MassGrid::CELL_H_PX - EMIT_MARGIN_PX;
	bool tail_perim = false;
	int const tail_density = grid.Query_Vehicle_Neighborhood(tail_sx, tail_sy, 1.0f, 0.0f, tail_perim);
	Check(tail_perim && tail_density >= 6, "trailing-edge convoy bucket is recognized as perimeter");

	auto const solo_resp = Evaluate_Massing(1, true, 0.9f);
	auto const interior_resp = Evaluate_Massing(center_density, false, 0.65f);
	auto const perim_resp = Evaluate_Massing(tail_density, true, 0.50f);
	Check(solo_resp.EmitPuff && Near(solo_resp.AlphaScale, 1.0f), "solo vehicle emits at 100% rate and alpha");
	Check(!interior_resp.EmitPuff && interior_resp.AlphaScale < 0.45f && interior_resp.LoftScale < 0.60f,
		"dense interior unit throttles discrete world puffs and lowers alpha/loft to preserve hull silhouettes");
	Check(perim_resp.EmitPuff && perim_resp.AlphaScale > interior_resp.AlphaScale && perim_resp.SizeScale > 1.0f,
		"perimeter convoy unit keeps visible outer roost plumes");

	Check(Near(Convoy_Veil_Strength(2), 0.0f) && Convoy_Veil_Strength(4) > 0.60f && Convoy_Veil_Strength(25) <= 0.88f,
		"under-hull convoy ground veil activates at 3+ vehicles per bucket and saturates sublinearly");

	int const hover_density = grid.Query_Hover_Density(center_sx, center_sy);
	Check(Near(Hover_Mass_Scale(1), 1.0f) && Hover_Mass_Scale(hover_density) < 0.40f,
		"massed Hover MLRS cushions attenuate land dust alpha while lone craft keeps 1.0");

	std::printf("%d failure(s)\n", Failures);
	return (Failures == 0) ? 0 : 1;
}
