/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for amphibious APC marine <-> land transitions and orientation/face-affected splashing.

#include "amphibfxmath.h"

#include <cmath>
#include <cstdio>

namespace {

using namespace AmphibFXMath;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-74s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		++Failures;
	}
}

bool Near(float a, float b, float eps = 1.0e-3f)
{
	return(std::fabs(a - b) <= eps);
}

void Test_Hull_Axes(void)
{
	// North: As_Radian() = +pi/2 -> Forward (0, -1), Starboard East (+1, 0).
	HullAxes const n = Axes_From_Heading(PI * 0.5f);
	Check(Near(n.Forward.X, 0.0f) && Near(n.Forward.Y, -1.0f), "North facing forward points world -Y");
	Check(Near(n.Starboard.X, 1.0f) && Near(n.Starboard.Y, 0.0f), "North facing starboard points world +X (East)");

	// East: As_Radian() = 0 -> Forward (+1, 0), Starboard South (0, +1).
	HullAxes const e = Axes_From_Heading(0.0f);
	Check(Near(e.Forward.X, 1.0f) && Near(e.Forward.Y, 0.0f), "East facing forward points world +X");
	Check(Near(e.Starboard.X, 0.0f) && Near(e.Starboard.Y, 1.0f), "East facing starboard points world +Y (South)");

	// South: As_Radian() = -pi/2 -> Forward (0, +1), Starboard West (-1, 0).
	HullAxes const s = Axes_From_Heading(-PI * 0.5f);
	Check(Near(s.Forward.X, 0.0f) && Near(s.Forward.Y, 1.0f), "South facing forward points world +Y");
	Check(Near(s.Starboard.X, -1.0f) && Near(s.Starboard.Y, 0.0f), "South facing starboard points world -X (West)");

	// Orthogonality on diagonal heading.
	HullAxes const ne = Axes_From_Heading(PI * 0.25f);
	float const dot = ne.Forward.X * ne.Starboard.X + ne.Forward.Y * ne.Starboard.Y;
	Check(Near(dot, 0.0f), "Diagonal hull axes are orthogonal");
}

void Test_Deck_Continuity_And_Hysteresis(void)
{
	// Continuous deck height across APC.VXL <-> APCW.VXL swap.
	float const draft = 5.0f;
	TransitionState st;
	st.Initialized = true;
	st.Submersion = 0.50f;
	st.PlungeAge = 5.0f;
	st.ExitAge = 5.0f;
	HullSamples const flat{ 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };

	st.UsingWaterHull = false;
	HullPose const land_pose = Evaluate_Pose(st, flat, 0.0f, 0.0f, 0.0f, 0.0f, draft, true);
	float const land_deck_z = draft + land_pose.OffsetZVox;

	st.UsingWaterHull = true;
	HullPose const water_pose = Evaluate_Pose(st, flat, 0.0f, 0.0f, 0.0f, 0.0f, draft, true);
	float const water_deck_z = 0.0f + water_pose.OffsetZVox;

	Check(Near(land_deck_z, water_deck_z, 0.05f), "APC and APCW top deck heights match across swap midpoint");

	// Hysteresis prevents flicker when oscillating between SWAP_TO_LAND and SWAP_TO_WATER.
	TransitionState hst;
	Step_Transition(hst, HullSamples{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, 0.05f, 8.0f, 1.0f, true);
	Check(!hst.UsingWaterHull, "Dry start uses land hull");

	for (int i = 0; i < 16; ++i) {
		Step_Transition(hst, HullSamples{ 0.80f, 0.80f, 0.80f, 0.80f, 0.80f }, 0.05f, 4.0f, 1.0f, true);
	}
	Check(!hst.UsingWaterHull, "Submersion below SWAP_TO_WATER stays on land hull with water-plane clip");

	for (int i = 0; i < 20; ++i) {
		Step_Transition(hst, HullSamples{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }, 0.05f, 8.0f, 1.0f, true);
	}
	Check(hst.UsingWaterHull, "Submersion past SWAP_TO_WATER switches cleanly to water hull");

	for (int i = 0; i < 18; ++i) {
		Step_Transition(hst, HullSamples{ 0.78f, 0.78f, 0.78f, 0.78f, 0.78f }, 0.05f, 4.0f, 1.0f, true);
	}
	Check(hst.UsingWaterHull, "Hysteresis holds water hull above SWAP_TO_LAND");

	for (int i = 0; i < 24; ++i) {
		Step_Transition(hst, HullSamples{ 0.10f, 0.10f, 0.10f, 0.10f, 0.10f }, 0.05f, 8.0f, 1.0f, true);
	}
	Check(!hst.UsingWaterHull, "Climbing onto land switches cleanly back to land hull");
}

void Test_Orientation_Pitch_And_Roll(void)
{
	// Forward entry: bow wetter than stern -> nose pitches down (PitchRad < 0).
	TransitionState entry;
	Step_Transition(entry, HullSamples{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, 0.05f, 10.0f, 1.0f, true);
	HullSamples const bow_in{ 0.35f, 0.85f, 0.05f, 0.35f, 0.35f };
	Step_Transition(entry, bow_in, 0.08f, 10.0f, 1.0f, true);
	HullPose const entry_pose = Evaluate_Pose(entry, bow_in, 0.0f, 0.0f, 10.0f, 0.0f, DEFAULT_DRAFT_VOX, true);
	Check(entry_pose.PitchRad < -0.10f, "Forward land->marine entry pitches bow downward");

	// Forward exit: stern wetter than bow -> nose pitches up climbing bank (PitchRad > 0).
	TransitionState exit_st;
	Step_Transition(exit_st, HullSamples{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }, 0.05f, 10.0f, 1.0f, true);
	HullSamples const bow_out{ 0.45f, 0.05f, 0.85f, 0.45f, 0.45f };
	Step_Transition(exit_st, bow_out, 0.08f, 10.0f, 1.0f, true);
	HullPose const exit_pose = Evaluate_Pose(exit_st, bow_out, 0.0f, 0.0f, 10.0f, 0.0f, DEFAULT_DRAFT_VOX, true);
	Check(exit_pose.PitchRad > 0.10f, "Forward marine->land exit pitches bow upward onto bank");

	// Oblique crossing: starboard wetter than port -> positive roll dips starboard.
	TransitionState ob;
	ob.Initialized = true;
	ob.Submersion = 0.4f;
	ob.PlungeAge = 5.0f;
	ob.ExitAge = 5.0f;
	HullSamples const stbd_wet{ 0.4f, 0.4f, 0.4f, 0.9f, 0.1f };
	HullSamples const port_wet{ 0.4f, 0.4f, 0.4f, 0.1f, 0.9f };
	HullPose const p_stbd = Evaluate_Pose(ob, stbd_wet, 0.0f, 0.0f, 0.0f, 0.0f, DEFAULT_DRAFT_VOX, true);
	HullPose const p_port = Evaluate_Pose(ob, port_wet, 0.0f, 0.0f, 0.0f, 0.0f, DEFAULT_DRAFT_VOX, true);
	Check(p_stbd.RollRad > 0.08f, "Oblique starboard-wet shoreline rolls starboard downward");
	Check(p_port.RollRad < -0.08f, "Oblique port-wet shoreline rolls port downward");
}

void Test_Orientation_And_Face_Splashing(void)
{
	HullAxes const north = Axes_From_Heading(PI * 0.5f);	// Forward (0, -1), Starboard (+1, 0).

	// 1. Head-on forward entry: symmetric bow-cheek plumes oriented forward-outward (starboard +X, port -X).
	TransitionState entry;
	Step_Transition(entry, HullSamples{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, 0.05f, 10.0f, 1.0f, true);
	HullSamples const sym_in{ 0.35f, 0.85f, 0.05f, 0.35f, 0.35f };
	Step_Transition(entry, sym_in, 0.08f, 10.0f, 1.0f, true);
	FaceSplashPlan const p_headon = Compute_Face_Splash(entry, sym_in, north, Vec2{ 0.0f, -10.0f }, 10.0f, 0.0f, true);
	Check(p_headon.Regime == REGIME_ENTRY, "Forward water entry selects REGIME_ENTRY");
	Check(p_headon.Count >= 3, "Forward water entry emits bow cheeks and bow crest");
	Check(p_headon.Jets[0].Face == FACE_BOW && p_headon.Jets[1].Face == FACE_BOW, "Forward entry leading jets originate on FACE_BOW");
	Check(p_headon.Jets[0].ThrowDir.X > 0.3f && p_headon.Jets[1].ThrowDir.X < -0.3f, "Bow cheeks part water symmetrically outward left and right");
	Check(Near(p_headon.Jets[0].Intensity, p_headon.Jets[1].Intensity, 0.02f), "Head-on entry has balanced port/starboard cheek intensity");

	// 2. Oblique entry (starboard hits water first): starboard cheek stronger than port cheek.
	HullSamples const ob_in{ 0.35f, 0.80f, 0.10f, 0.90f, 0.15f };
	FaceSplashPlan const p_oblique = Compute_Face_Splash(entry, ob_in, north, Vec2{ 0.0f, -10.0f }, 10.0f, 0.0f, true);
	Check(p_oblique.Jets[0].Intensity > p_oblique.Jets[1].Intensity * 1.4f, "Oblique starboard-first entry amplifies starboard cheek splash");

	// 3. Reverse entry (stern-first into water): leading jets originate on FACE_STERN with wider blunt spread.
	TransitionState rev;
	Step_Transition(rev, HullSamples{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, 0.05f, 10.0f, -1.0f, true);
	HullSamples const stern_in{ 0.35f, 0.05f, 0.85f, 0.35f, 0.35f };
	Step_Transition(rev, stern_in, 0.08f, 10.0f, -1.0f, true);
	FaceSplashPlan const p_rev = Compute_Face_Splash(rev, stern_in, north, Vec2{ 0.0f, 10.0f }, 10.0f, 0.0f, true);
	Check(p_rev.Regime == REGIME_ENTRY, "Reverse water entry selects REGIME_ENTRY");
	Check(p_rev.Count >= 2 && p_rev.Jets[0].Face == FACE_STERN, "Reverse entry shifts leading impact splash to FACE_STERN");
	Check(p_rev.Jets[0].Spread > p_headon.Jets[0].Spread, "Blunt stern entry throws wider spread than tapered bow");

	// 4. Marine -> land exit: stern emits aft prop-wash, bow emits climb-out cascade.
	TransitionState exit_st;
	Step_Transition(exit_st, HullSamples{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }, 0.05f, 10.0f, 1.0f, true);
	HullSamples const bow_out{ 0.55f, 0.10f, 0.95f, 0.55f, 0.55f };
	Step_Transition(exit_st, bow_out, 0.08f, 10.0f, 1.0f, true);
	FaceSplashPlan const p_exit = Compute_Face_Splash(exit_st, bow_out, north, Vec2{ 0.0f, -10.0f }, 10.0f, 0.0f, true);
	Check(p_exit.Regime == REGIME_EXIT, "Marine->land climb-out selects REGIME_EXIT");
	bool has_stern_wash = false;
	bool has_bow_cascade = false;
	for (int i = 0; i < p_exit.Count; ++i) {
		if (p_exit.Jets[i].Face == FACE_STERN && p_exit.Jets[i].ThrowDir.Y > 0.3f && !p_exit.Jets[i].Cascade) {
			has_stern_wash = true;
		}
		if (p_exit.Jets[i].Face == FACE_BOW && p_exit.Jets[i].Cascade) {
			has_bow_cascade = true;
		}
	}
	Check(has_stern_wash, "Marine->land exit emits aft-directed stern wash into the water");
	Check(has_bow_cascade, "Marine->land exit emits bow climb-out water cascade");

	// 5. Turning while cruising in water biases splash toward outer turning cheek.
	TransitionState cruise;
	Step_Transition(cruise, HullSamples{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }, 0.05f, 9.0f, 1.0f, true);
	HullSamples const deep{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
	FaceSplashPlan const p_turn = Compute_Face_Splash(cruise, deep, north, Vec2{ 0.0f, -9.0f }, 9.0f, 1.2f, true);
	Check(p_turn.Regime == REGIME_CRUISE, "Moving in deep water selects REGIME_CRUISE");
	Check(p_turn.Count >= 2 && p_turn.Jets[0].Intensity > p_turn.Jets[1].Intensity * 1.25f, "Port turn amplifies outer starboard cheek bow spray");

	// 6. Stationary unit on dry land emits no splash.
	TransitionState dry;
	Step_Transition(dry, HullSamples{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, 0.05f, 0.0f, 1.0f, true);
	FaceSplashPlan const p_dry = Compute_Face_Splash(dry, HullSamples{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, north, Vec2{ 0.0f, 0.0f }, 0.0f, 0.0f, true);
	Check(p_dry.Regime == REGIME_NONE && p_dry.Count == 0, "Stationary dry unit emits no splashes");
}

void Test_Wake_And_Waterline_Smoothness(void)
{
	// Bow-only in water (stern still dry) keeps rear wake off until stern enters water.
	TransitionState wst;
	Step_Transition(wst, HullSamples{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, 0.05f, 8.0f, 1.0f, true);
	for (int i = 0; i < 6; ++i) {
		Step_Transition(wst, HullSamples{ 0.45f, 1.0f, 0.0f, 0.45f, 0.45f }, 0.05f, 8.0f, 1.0f, true);
	}
	Check(Near(Wake_Factor(wst), 0.0f), "Rear wake stays off while only the bow is in water and stern is dry");

	// Once the stern enters water, rear wake builds gradually rather than popping to full strength.
	Step_Transition(wst, HullSamples{ 0.90f, 1.0f, 0.85f, 0.90f, 0.90f }, 0.10f, 8.0f, 1.0f, true);
	float const w_early = Wake_Factor(wst);
	for (int i = 0; i < 8; ++i) {
		Step_Transition(wst, HullSamples{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }, 0.08f, 8.0f, 1.0f, true);
	}
	float const w_mid = Wake_Factor(wst);
	for (int i = 0; i < 25; ++i) {
		Step_Transition(wst, HullSamples{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }, 0.10f, 8.0f, 1.0f, true);
	}
	float const w_full = Wake_Factor(wst);
	Check(w_early < 0.08f && w_mid > w_early && w_mid < 0.70f && w_full > 0.90f, "Rear wake eases in gradually after stern enters water");

	TransitionState st;
	st.Initialized = true;
	st.PlungeAge = 5.0f;
	st.ExitAge = 5.0f;
	HullSamples const flat{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };

	st.Submersion = 0.35f;
	st.UsingWaterHull = false;
	st.WetCarry = 0.85f;
	HullPose const p_wade = Evaluate_Pose(st, flat, 0.0f, 0.0f, 0.0f, 0.0f, DEFAULT_DRAFT_VOX, true);
	Check(p_wade.WaterlinePx > 1.5f, "Wading land hull receives elevated waterline across submerging tracks");
	Check(p_wade.WaterClipOn && p_wade.WaterClipPx > 0.0f, "Wading land hull enables water-plane voxel clipping");
	Check(Near(p_wade.WetSheen, 0.85f), "Post-exit hull carries wet sheen into sprite shader");

	st.UsingWaterHull = true;
	HullPose const p_float = Evaluate_Pose(st, flat, 0.0f, 0.0f, 0.0f, 0.0f, DEFAULT_DRAFT_VOX, true);
	Check(!p_float.WaterClipOn, "Floating water hull disables land-wheel clip");
}

}	// namespace

int main(void)
{
	Test_Hull_Axes();
	Test_Deck_Continuity_And_Hysteresis();
	Test_Orientation_Pitch_And_Roll();
	Test_Orientation_And_Face_Splashing();
	Test_Wake_And_Waterline_Smoothness();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
