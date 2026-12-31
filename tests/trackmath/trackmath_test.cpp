/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "trackmath.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace
{
	int _Failures = 0;

	void Expect(bool cond, char const * msg)
	{
		if (!cond) {
			std::fprintf(stderr, "FAIL: %s\n", msg);
			++_Failures;
		}
	}

	bool Near(double a, double b, double eps = 1.0e-5)
	{
		return std::fabs(a - b) <= eps;
	}
}

int main()
{
	// Quality defaults, names, INI parsing, and cyclic stepping.
	Expect(TrackMath::QUALITY_DEFAULT == TrackMath::QUALITY_HIGH, "default quality is High");
	Expect(std::strcmp(TrackMath::Quality_Name(TrackMath::QUALITY_OFF), "Off") == 0, "Off label");
	Expect(std::strcmp(TrackMath::Quality_Name(TrackMath::QUALITY_STANDARD), "Standard") == 0, "Standard label");
	Expect(std::strcmp(TrackMath::Quality_Name(TrackMath::QUALITY_HIGH), "High") == 0, "High label");
	Expect(TrackMath::Quality_From_Name(nullptr) == TrackMath::QUALITY_HIGH, "null defaults to High");
	Expect(TrackMath::Quality_From_Name("") == TrackMath::QUALITY_HIGH, "empty defaults to High");
	Expect(TrackMath::Quality_From_Name("unknown") == TrackMath::QUALITY_HIGH, "unknown defaults to High");
	Expect(TrackMath::Quality_From_Name("OFF") == TrackMath::QUALITY_OFF, "Off case-insensitive");
	Expect(TrackMath::Quality_From_Name("0") == TrackMath::QUALITY_OFF, "0 parses to Off");
	Expect(TrackMath::Quality_From_Name("standard") == TrackMath::QUALITY_STANDARD, "standard parses");
	Expect(TrackMath::Quality_From_Name("Low") == TrackMath::QUALITY_STANDARD, "Low aliases Standard");
	Expect(TrackMath::Quality_From_Name("1") == TrackMath::QUALITY_STANDARD, "1 parses to Standard");
	Expect(TrackMath::Quality_From_Name("high") == TrackMath::QUALITY_HIGH, "high parses");
	Expect(TrackMath::Quality_From_Name("2") == TrackMath::QUALITY_HIGH, "2 parses to High");
	Expect(TrackMath::Cycle_Quality(TrackMath::QUALITY_HIGH, 1) == TrackMath::QUALITY_OFF, "High + 1 wraps to Off");
	Expect(TrackMath::Cycle_Quality(TrackMath::QUALITY_HIGH, -1) == TrackMath::QUALITY_STANDARD, "High - 1 goes to Standard");
	Expect(TrackMath::Cycle_Quality(TrackMath::QUALITY_OFF, -1) == TrackMath::QUALITY_HIGH, "Off - 1 wraps to High");

	// Surface gating: drivable cliff/half-cliff ramps pass, steep rock faces and water block.
	Expect(!TrackMath::Cell_Blocks_Tracks(false, false, false, false, true, 1), "drivable cliff ramp allows tracks");
	Expect(TrackMath::Cell_Blocks_Tracks(false, false, false, false, true, 0), "flat cliff face blocks tracks");
	Expect(TrackMath::Cell_Blocks_Tracks(false, false, false, true, true, 1), "rock bank cell on ramp blocks tracks");
	Expect(TrackMath::Cell_Blocks_Tracks(false, true, false, false, false, 0), "water blocks tracks");
	Expect(TrackMath::Cell_Blocks_Tracks(false, false, true, false, false, 0), "tunnel blocks tracks");
	Expect(!TrackMath::Cell_Blocks_Tracks(true, true, false, true, true, 0), "bridge deck over water/cliff allows tracks");

	// Knot spacing tightens on turns and ramp/surface changes.
	Expect(TrackMath::Min_Segment_Distance(0, false) == TrackMath::MIN_SEG_LEPTONS, "straight spacing");
	Expect(TrackMath::Min_Segment_Distance(4, false) == TrackMath::TURN_SEG_GENTLE_LEPTONS, "gentle turn spacing");
	Expect(TrackMath::Min_Segment_Distance(10, false) == TrackMath::TURN_SEG_SHARP_LEPTONS, "sharp turn spacing");
	Expect(TrackMath::Min_Segment_Distance(0, true) == TrackMath::SURFACE_SPLIT_LEPTONS, "slope/surface split spacing");
	Expect(TrackMath::Abs_Turn_Dir256(254, 2) == 4, "wrapped Dir256 turn delta");

	// Reversal detection.
	Expect(!TrackMath::Is_Reversal(20.0f, 0.0f, 18.0f, 4.0f), "forward motion not reversal");
	Expect(TrackMath::Is_Reversal(20.0f, 0.0f, -15.0f, 1.0f), "reverse motion detected");

	// Shared-vertex miter continuity: segment 0 end edge == segment 1 start edge bit-for-bit across a bend.
	double const r0 = 0.25;
	double const r1 = 0.65;
	double const r2 = 1.05;
	TrackMath::StripGroundCorners const s0 = TrackMath::Build_Strip_Ground(1000.0, 2000.0, r0, 1020.0, 2015.0, r1, 60.0f, 40.0f);
	TrackMath::StripGroundCorners const s1 = TrackMath::Build_Strip_Ground(1020.0, 2015.0, r1, 1030.0, 2040.0, r2, 60.0f, 40.0f);
	Expect(!s0.Folded && !s1.Folded, "gentle bend strips are not folded");
	Expect(s0.X[3] == s1.X[0] && s0.Y[3] == s1.Y[0], "shared right miter vertex is bit-for-bit identical");
	Expect(s0.X[2] == s1.X[1] && s0.Y[2] == s1.Y[1], "shared left miter vertex is bit-for-bit identical");
	Expect(Near(s0.U[0], -(1.0 + s0.PadRatio)) && Near(s0.U[1], 1.0 + s0.PadRatio), "normalized cross coordinates include pad");

	// Tight inner pivot (left turn 0 -> +1.1 with left/inner strip at +90) triggers bowtie fold guard and produces a clean non-crossing quad.
	TrackMath::StripGroundCorners const pivot = TrackMath::Build_Strip_Ground(1000.0, 2000.0, 0.0, 1004.0, 2000.0, 1.1, 90.0f, 36.0f);
	Expect(pivot.Folded, "tight inner pivot detects edge fold");
	double const erx = pivot.X[3] - pivot.X[0], ery = pivot.Y[3] - pivot.Y[0];
	double const elx = pivot.X[2] - pivot.X[1], ely = pivot.Y[2] - pivot.Y[1];
	double const wx = pivot.X[1] - pivot.X[0], wy = pivot.Y[1] - pivot.Y[0];
	Expect(erx * elx + ery * ely > 0.0, "fold fallback keeps both side edges parallel and aligned");
	Expect(std::fabs(erx * wy - ery * wx) > 1.0, "fold fallback keeps non-degenerate quad area");

	// In-place tracked tank pivot sweeps clean mitered arc connecting arriving and departing straight tracks.
	Expect(TrackMath::Pivot_Arc_Leptons(TrackMath::PIVOT_STEP_DIR256, 65, -65) > 15.0f, "in-place tank pivot sweeps positive tread arc");
	Expect(TrackMath::Pivot_Arc_Leptons(TrackMath::PIVOT_STEP_DIR256, 0, 0) == 0.0f, "single-strip vehicle has zero pivot arc");
	TrackMath::StripGroundCorners const arrive = TrackMath::Build_Strip_Ground(970.0, 2000.0, 0.0, 1000.0, 2000.0, 0.0, 65.0f, 36.0f);
	TrackMath::StripGroundCorners const piv_arc = TrackMath::Build_Strip_Ground(1000.0, 2000.0, 0.0, 1000.0, 2000.0, 0.30, 65.0f, 36.0f);
	Expect(!piv_arc.Folded, "moderate in-place tank pivot step is not folded");
	Expect(arrive.X[3] == piv_arc.X[0] && arrive.Y[3] == piv_arc.Y[0], "pivot arc shares right vertex with arriving straight");
	Expect(arrive.X[2] == piv_arc.X[1] && arrive.Y[2] == piv_arc.Y[1], "pivot arc shares left vertex with arriving straight");

	// Projection and ramp depth consistency: vs_cfx offset round-trips to Corner_Depth_Direct.
	float vx0 = 0.0f, vy0 = 0.0f, vx1 = 0.0f, vy1 = 0.0f;
	TrackMath::Project_World(2560.0, 2560.0, 208.0, 0.0, 0.0, vx0, vy0);
	TrackMath::Project_World(2816.0, 2560.0, 312.0, 0.0, 0.0, vx1, vy1);
	Expect(Near(vy0, vy1, 1.0e-3), "ramp rising +x keeps constant screen row");
	double const g0 = TrackMath::Ground_Row_At_Zero(2560.0, 2560.0, 0.0);
	double const g1 = TrackMath::Ground_Row_At_Zero(2816.0, 2560.0, 0.0);
	float const d0 = TrackMath::Corner_Depth_Direct(g0, false, 0, TrackMath::DEPTH_MARGIN_SLOPE);
	float const d1 = TrackMath::Corner_Depth_Direct(g1, false, 0, TrackMath::DEPTH_MARGIN_SLOPE);
	Expect(Near(d0 - d1, 12.0, 1.0e-3), "uphill +x ramp endpoint is 12 depth units nearer despite equal screen row");
	float const off1 = TrackMath::Corner_Depth_Cfx_Offset(d1, vy1);
	Expect(Near((32768.0f - vy1) + off1, d1, 1.0e-3), "vs_cfx depth offset round-trips to direct depth");

	// Fade curve holds fresh marks then decays linearly to zero.
	Expect(Near(TrackMath::Fade_Factor(900, 900), 1.0), "fresh mark full strength");
	Expect(Near(TrackMath::Fade_Factor(650, 900), 1.0), "mark inside hold window stays full strength");
	Expect(TrackMath::Fade_Factor(300, 900) > 0.0f && TrackMath::Fade_Factor(300, 900) < 1.0f, "late mark fades smoothly");
	Expect(TrackMath::Fade_Factor(0, 900) == 0.0f, "expired mark is zero");

	// Sun projection across strip: East-heading vehicle has left pointing screen-up (-y), so upper-left sun (-x, -y) gives sun_across > 0.
	double const east_rad = 0.7853981633974483;	// Dir256=32 (NE in map -> screen East): fwd=(+0.707, -0.707), left=(-0.707, -0.707) -> screen (0, -1).
	Expect(TrackMath::Sun_Across(east_rad, -0.45f, -0.50f) > 0.5f, "upper-left sun lies toward vehicle left on East-bound strip");
	Expect(TrackMath::Sun_Across(east_rad, 0.0f, 0.0f) == 0.0f, "overhead sun gives zero across projection");

	// Wide snow displacement pad keeps bit-for-bit miter continuity, turn plow bias points outward, and snowfall accelerates drift fill-in.
	TrackMath::StripGroundCorners const sw0 = TrackMath::Build_Strip_Ground(1000.0, 2000.0, r0, 1020.0, 2015.0, r1, 65.0f, 38.0f, true);
	TrackMath::StripGroundCorners const sw1 = TrackMath::Build_Strip_Ground(1020.0, 2015.0, r1, 1030.0, 2040.0, r2, 65.0f, 38.0f, true);
	Expect(sw0.U[1] > 2.4f, "wide snow pad reaches outer drifted snow pillows");
	Expect(sw0.X[3] == sw1.X[0] && sw0.Y[3] == sw1.Y[0], "wide snow right miter vertex is bit-for-bit identical");
	Expect(sw0.X[2] == sw1.X[1] && sw0.Y[2] == sw1.Y[1], "wide snow left miter vertex is bit-for-bit identical");
	Expect(TrackMath::Turn_Plow_Bias(0.0, 0.25) < -0.5f, "left turn piles snow toward right/outside (-u)");
	Expect(TrackMath::Turn_Plow_Bias(0.25, 0.0) > 0.5f, "right turn piles snow toward left/outside (+u)");
	Expect(TrackMath::Snow_Drift_Age(450, 900, 1.0f) > TrackMath::Snow_Drift_Age(450, 900, 0.0f), "active snowfall accelerates snow-drift fill-in");
	Expect(TrackMath::Snow_Drift_Age(0, 900, 0.0f) == 1.0f, "expired snow track reaches full drift fill");

	if (_Failures != 0) {
		std::fprintf(stderr, "%d trackmath checks failed\n", _Failures);
		return 1;
	}
	return 0;
}
