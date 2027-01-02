// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

#include "../code/vfxdemo.h"

namespace WP = VfxDemo::WaterPhysics;

static int g_fails = 0;

static void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++g_fails;
	}
}

static bool Near(float a, float b, float eps = 1.0e-4f)
{
	return std::fabs(a - b) <= eps;
}

static void Test_Dispersion_Omega()
{
	float const nan = std::numeric_limits<float>::quiet_NaN();
	float const w_zero = WP::Dispersion_Omega(0.0f, 1.0f);
	float const w_neg = WP::Dispersion_Omega(-2.0f, -5.0f);
	float const w_nan = WP::Dispersion_Omega(nan, nan);
	Expect(std::isfinite(w_zero) && w_zero > 0.0f, "Dispersion_Omega positive finite at k=0");
	Expect(std::isfinite(w_neg) && w_neg > 0.0f, "Dispersion_Omega clamps negative inputs");
	Expect(std::isfinite(w_nan) && w_nan > 0.0f, "Dispersion_Omega guards NaN inputs");
	Expect(Near(w_zero, w_neg, 1.0e-6f), "Dispersion_Omega clamps k<=0 identically");

	// Monotonicity in k for fixed depth.
	float prev = WP::Dispersion_Omega(0.02f, 0.5f);
	float const ks[] = { 0.05f, 0.15f, 0.42f, 1.03f, 2.41f, 3.65f };
	for (float k : ks) {
		float const w = WP::Dispersion_Omega(k, 0.5f);
		Expect(std::isfinite(w) && w > prev, "Dispersion_Omega strictly increases with k");
		prev = w;
	}

	// Monotonic increase with depth via tanh(k*d) for long wave.
	float const wd_shallow = WP::Dispersion_Omega(0.04f, 0.05f);
	float const wd_mid = WP::Dispersion_Omega(0.04f, 0.30f);
	float const wd_deep = WP::Dispersion_Omega(0.04f, 2.00f);
	Expect(wd_shallow < wd_mid && wd_mid < wd_deep, "Dispersion_Omega increases with depth");
	Expect(Near(WP::Dispersion_Omega(0.42f, 2.0f), std::sqrt(9.81f * 0.42f), 1.0e-4f),
		"Dispersion_Omega reaches deep-water limit sqrt(g*k)");
}

static void Test_Shoal_Factors()
{
	float k0 = 0.0f, a0 = 0.0f;
	float k015 = 0.0f, a015 = 0.0f;
	float k035 = 0.0f, a035 = 0.0f;
	float k10 = 0.0f, a10 = 0.0f;
	float k20 = 0.0f, a20 = 0.0f;
	float k80 = 0.0f, a80 = 0.0f;

	WP::Shoal_Factors(0.0f, k0, a0);
	WP::Shoal_Factors(0.15f, k015, a015);
	WP::Shoal_Factors(0.35f, k035, a035);
	WP::Shoal_Factors(1.0f, k10, a10);
	WP::Shoal_Factors(2.0f, k20, a20);
	WP::Shoal_Factors(8.0f, k80, a80);

	Expect(Near(k20, 1.0f) && Near(a20, 1.0f), "Shoal_Factors deep water (d=2.0) equals (1,1)");
	Expect(Near(k80, 1.0f) && Near(a80, 1.0f), "Shoal_Factors deep water (d=8.0) equals (1,1)");
	Expect(Near(k015, 1.45f) && Near(k0, 1.45f), "Shoal_Factors compresses wavelength to 1.45x in shallows");
	Expect(k015 > k035 && k035 > k10 && k10 > k20, "Shoal_Factors k_mul decreases monotonically with depth");
	Expect(Near(a0, 0.15f), "Shoal_Factors damps shoreline amplitude to 0.15x at d=0");
	Expect(a035 >= 1.28f && a035 <= 1.35f, "Shoal_Factors amp_mul peaks in [1.28, 1.35] at d=0.35");
	Expect(a0 < a015 && a015 < a035, "Shoal_Factors amp_mul rises smoothly from shore to peak");
	Expect(a035 > a10 && a10 > a20, "Shoal_Factors amp_mul relaxes smoothly to 1.0 in deep water");

	// Guard negative and NaN inputs.
	float kn = 0.0f, an = 0.0f;
	WP::Shoal_Factors(-3.0f, kn, an);
	Expect(Near(kn, 1.45f) && Near(an, 0.15f), "Shoal_Factors clamps negative depth");
	WP::Shoal_Factors(std::numeric_limits<float>::quiet_NaN(), kn, an);
	Expect(std::isfinite(kn) && std::isfinite(an), "Shoal_Factors guards NaN depth");
}

static void Test_Fetch()
{
	float const amp_creek_calm = WP::Fetch_Amplitude(0.0f, 0.0f, 0.0f);
	float const amp_creek_storm = WP::Fetch_Amplitude(0.0f, 1.0f, 1.0f);
	float const amp_ocean_calm = WP::Fetch_Amplitude(1.0f, 0.0f, 0.0f);
	float const amp_ocean_storm = WP::Fetch_Amplitude(1.0f, 1.0f, 1.0f);
	float const amp_lo = WP::Fetch_Amplitude(-5.0f, -5.0f, -5.0f);
	float const amp_hi = WP::Fetch_Amplitude(5.0f, 5.0f, 5.0f);

	Expect(amp_lo >= 0.30f && amp_hi <= 1.65f, "Fetch_Amplitude strictly bounded [0.30, 1.65]");
	Expect(amp_creek_calm >= 0.30f && amp_ocean_storm <= 1.65f, "Fetch_Amplitude nominal bounds");
	Expect(amp_ocean_calm > amp_creek_calm, "Fetch_Amplitude ocean calm > creek calm");
	Expect(amp_ocean_storm > amp_creek_storm, "Fetch_Amplitude ocean storm > creek storm");
	Expect(amp_creek_storm > amp_creek_calm, "Fetch_Amplitude creek storm > creek calm");
	Expect(amp_ocean_storm > amp_ocean_calm, "Fetch_Amplitude ocean storm > ocean calm");

	float const chop_creek_calm = WP::Fetch_Chop(0.0f, 0.0f, 0.0f);
	float const chop_creek_storm = WP::Fetch_Chop(0.0f, 1.0f, 1.0f);
	float const chop_ocean_calm = WP::Fetch_Chop(1.0f, 0.0f, 0.0f);
	float const chop_ocean_storm = WP::Fetch_Chop(1.0f, 1.0f, 1.0f);
	float const chop_lo = WP::Fetch_Chop(-5.0f, -5.0f, -5.0f);
	float const chop_hi = WP::Fetch_Chop(5.0f, 5.0f, 5.0f);

	Expect(chop_lo >= 0.25f && chop_hi <= 1.0f, "Fetch_Chop strictly bounded [0.25, 1.0]");
	Expect(chop_ocean_calm > chop_creek_calm, "Fetch_Chop ocean calm > creek calm");
	Expect(chop_ocean_storm > chop_creek_storm, "Fetch_Chop ocean storm > creek storm");
	Expect(chop_creek_storm > chop_creek_calm, "Fetch_Chop creek storm > creek calm");
	Expect(chop_ocean_storm > chop_ocean_calm, "Fetch_Chop ocean storm > ocean calm");
}

static void Test_Gerstner_Sample()
{
	// Zero-wind fallback matches normalized (0.70710678, 0.70710678).
	float e0 = 0.0f, dx0 = 0.0f, dy0 = 0.0f, j0 = 0.0f;
	float e1 = 0.0f, dx1 = 0.0f, dy1 = 0.0f, j1 = 0.0f;
	WP::Gerstner_Sample(12.3f, 7.9f, 2.5f, 0.0f, 0.0f, 1.5f, 1.0f, 0.7f, e0, dx0, dy0, j0);
	WP::Gerstner_Sample(12.3f, 7.9f, 2.5f, 0.70710678f, 0.70710678f, 1.5f, 1.0f, 0.7f, e1, dx1, dy1, j1);
	Expect(Near(e0, e1) && Near(dx0, dx1) && Near(dy0, dy1) && Near(j0, j1),
		"Gerstner_Sample zero-wind falls back to diagonal unit wind");

	// Non-finite inputs stay finite.
	float const nan = std::numeric_limits<float>::quiet_NaN();
	WP::Gerstner_Sample(nan, nan, nan, nan, nan, nan, nan, nan, e0, dx0, dy0, j0);
	Expect(std::isfinite(e0) && std::isfinite(dx0) && std::isfinite(dy0) && std::isfinite(j0),
		"Gerstner_Sample guards NaN inputs");

	// Grid sweep across calm creek, deep storm ocean, and shoaling storm ocean.
	auto sweep = [](float depth, float fetch_amp, float sea_state,
		float & min_j, float & max_j, float & rms_eta, float & max_disp) {
		min_j = 1.0e9f;
		max_j = -1.0e9f;
		max_disp = 0.0f;
		double sum_sq = 0.0;
		int count = 0;
		for (int ti = 0; ti < 4; ++ti) {
			float const t = float(ti) * 1.37f;
			for (int gy = 0; gy < 20; ++gy) {
				for (int gx = 0; gx < 20; ++gx) {
					float eta = 0.0f, dx = 0.0f, dy = 0.0f, jac = 0.0f;
					WP::Gerstner_Sample(float(gx) * 0.75f, float(gy) * 0.75f, t,
						0.8f, 0.6f, depth, fetch_amp, sea_state, eta, dx, dy, jac);
					Expect(std::isfinite(eta) && std::isfinite(dx) && std::isfinite(dy) && std::isfinite(jac),
						"Gerstner_Sample output finite across sweep");
					min_j = std::min(min_j, jac);
					max_j = std::max(max_j, jac);
					max_disp = std::max(max_disp, std::hypot(dx, dy));
					sum_sq += double(eta) * double(eta);
					++count;
				}
			}
		}
		rms_eta = float(std::sqrt(sum_sq / double(count)));
	};

	float min_j_c = 0.0f, max_j_c = 0.0f, rms_c = 0.0f, disp_c = 0.0f;
	float min_j_s = 0.0f, max_j_s = 0.0f, rms_s = 0.0f, disp_s = 0.0f;
	float min_j_sh = 0.0f, max_j_sh = 0.0f, rms_sh = 0.0f, disp_sh = 0.0f;
	sweep(1.5f, WP::Fetch_Amplitude(0.0f, 0.1f, 0.0f), 0.0f, min_j_c, max_j_c, rms_c, disp_c);
	sweep(3.0f, WP::Fetch_Amplitude(1.0f, 1.0f, 1.0f), 1.0f, min_j_s, max_j_s, rms_s, disp_s);
	sweep(0.35f, WP::Fetch_Amplitude(1.0f, 1.0f, 1.0f), 1.2f, min_j_sh, max_j_sh, rms_sh, disp_sh);

	Expect(min_j_c > 0.0f && min_j_s > 0.0f && min_j_sh > 0.0f,
		"Gerstner_Sample Jacobian strictly positive (non-inverting)");
	Expect(min_j_s < 0.85f && min_j_sh < 0.85f, "Gerstner_Sample compresses crests (J < 1)");
	Expect(max_j_s > 1.0f, "Gerstner_Sample stretches troughs (J > 1)");
	Expect(rms_s > rms_c * 3.0f, "Gerstner_Sample storm ocean carries far higher wave energy than calm creek");
	Expect(rms_sh > rms_s, "Gerstner_Sample shoaling amplifies crest RMS energy at d=0.35");
	Expect(disp_c < disp_s && disp_s < 2.0f && disp_sh < 2.0f, "Gerstner_Sample horizontal displacement bounded");

	// Shoreline contact damping check.
	float min_j_shore = 0.0f, max_j_shore = 0.0f, rms_shore = 0.0f, disp_shore = 0.0f;
	sweep(0.0f, WP::Fetch_Amplitude(1.0f, 1.0f, 1.0f), 1.0f, min_j_shore, max_j_shore, rms_shore, disp_shore);
	Expect(rms_shore < rms_sh * 0.2f && disp_shore < disp_sh * 0.2f,
		"Gerstner_Sample strongly damps wave motion at shoreline d=0");
}

static void Test_Beer_Lambert()
{
	float tr = 0.0f, tg = 0.0f, tb = 0.0f;
	WP::Beer_Lambert(0.0f, 0.5f, tr, tg, tb);
	Expect(Near(tr, 1.0f) && Near(tg, 1.0f) && Near(tb, 1.0f), "Beer_Lambert d=0 gives (1,1,1)");

	WP::Beer_Lambert(-2.0f, -1.0f, tr, tg, tb);
	Expect(Near(tr, 1.0f) && Near(tg, 1.0f) && Near(tb, 1.0f), "Beer_Lambert clamps negative depth");

	float const depths[] = { 0.1f, 0.5f, 1.5f, 4.0f };
	for (float d : depths) {
		float tr0 = 0.0f, tg0 = 0.0f, tb0 = 0.0f;
		float tr1 = 0.0f, tg1 = 0.0f, tb1 = 0.0f;
		WP::Beer_Lambert(d, 0.0f, tr0, tg0, tb0);
		WP::Beer_Lambert(d, 1.0f, tr1, tg1, tb1);
		Expect(0.0f < tr0 && tr0 < tg0 && tg0 < tb0 && tb0 < 1.0f,
			"Beer_Lambert satisfies 0 < tr < tg < tb < 1 for d > 0");
		Expect(tr1 < tr0 && tg1 < tg0 && tb1 < tb0,
			"Beer_Lambert turbidity monotonically reduces transmittance");
	}
}

static void Test_Schlick_Fresnel()
{
	Expect(Near(WP::Schlick_Fresnel(1.0f), WP::F0_WATER), "Schlick_Fresnel ndotv=1 equals F0_WATER");
	Expect(Near(WP::Schlick_Fresnel(0.0f), 1.0f), "Schlick_Fresnel ndotv=0 equals 1.0");
	Expect(Near(WP::Schlick_Fresnel(2.0f), WP::F0_WATER), "Schlick_Fresnel clamps ndotv > 1");
	Expect(Near(WP::Schlick_Fresnel(-1.0f), 1.0f), "Schlick_Fresnel clamps ndotv < 0");
	Expect(Near(WP::Schlick_Fresnel(std::numeric_limits<float>::quiet_NaN()), 1.0f),
		"Schlick_Fresnel guards NaN");

	float prev = WP::Schlick_Fresnel(0.0f);
	for (int i = 1; i <= 10; ++i) {
		float const f = WP::Schlick_Fresnel(float(i) * 0.1f);
		Expect(f < prev, "Schlick_Fresnel strictly decreases with ndotv");
		prev = f;
	}
}

static void Test_Waterfall_Velocity()
{
	Expect(Near(WP::Waterfall_Velocity(0.0f, 300.0f, 45.0f), 45.0f), "Waterfall_Velocity s=0 equals |v0|");
	Expect(Near(WP::Waterfall_Velocity(0.0f, 300.0f, -45.0f), 45.0f), "Waterfall_Velocity s=0 uses |v0|");

	float const exact = std::sqrt(30.0f * 30.0f + 2.0f * WP::GRAVITY_LEP_S2 * 0.6f * 250.0f);
	Expect(Near(WP::Waterfall_Velocity(0.6f, 250.0f, 30.0f), exact, 1.0e-3f),
		"Waterfall_Velocity matches sqrt(v0^2 + 2*g*s*H)");
	Expect(WP::Waterfall_Velocity(0.2f, 200.0f, 20.0f) < WP::Waterfall_Velocity(0.8f, 200.0f, 20.0f),
		"Waterfall_Velocity increases strictly with s");
	Expect(WP::Waterfall_Velocity(0.5f, 100.0f, 20.0f) < WP::Waterfall_Velocity(0.5f, 400.0f, 20.0f),
		"Waterfall_Velocity increases strictly with drop_lep");
	Expect(Near(WP::Waterfall_Velocity(2.0f, 200.0f, 20.0f), WP::Waterfall_Velocity(1.0f, 200.0f, 20.0f)),
		"Waterfall_Velocity clamps s > 1");
	Expect(Near(WP::Waterfall_Velocity(0.5f, -50.0f, 20.0f), 20.0f),
		"Waterfall_Velocity clamps negative drop_lep");
}

static void Test_Froude_Rapids()
{
	float const narrow = WP::Froude_Rapids(1.2f, 1.0f, 0.0f, false);
	float const wide = WP::Froude_Rapids(1.2f, 4.0f, 0.0f, false);
	float const narrow_wet = WP::Froude_Rapids(1.2f, 1.0f, 1.0f, false);
	float const slope_slow = WP::Froude_Rapids(0.0f, 6.0f, 0.0f, true);
	float const huge = WP::Froude_Rapids(100.0f, 0.5f, 1.0f, false);
	float const zero = WP::Froude_Rapids(-5.0f, 2.0f, -1.0f, false);

	Expect(narrow > wide, "Froude_Rapids narrow channel Venturi boost > wide channel");
	Expect(narrow_wet > narrow, "Froude_Rapids wet runoff boost > dry");
	Expect(slope_slow >= 0.85f && slope_slow <= 1.0f, "Froude_Rapids enforces >= 0.85 on is_wslope");
	Expect(huge >= 0.0f && huge <= 1.0f && Near(huge, 1.0f), "Froude_Rapids clamps upper bound to 1.0");
	Expect(Near(zero, 0.0f), "Froude_Rapids clamps negative speed to 0.0");
}

static void Test_Light_Pillar_Weight()
{
	float const r = 120.0f;
	float const at_center = WP::Light_Pillar_Weight(0.0f, 0.0f, 0.0f, 0.0f, r);
	float const below = WP::Light_Pillar_Weight(0.0f, 0.45f * r, 0.0f, 0.0f, r);
	float const above = WP::Light_Pillar_Weight(0.0f, -0.45f * r, 0.0f, 0.0f, r);
	float const far_below = WP::Light_Pillar_Weight(0.0f, 2.0f * r, 0.0f, 0.0f, r);
	float const side_near = WP::Light_Pillar_Weight(0.08f * r, 0.0f, 0.0f, 0.0f, r);
	float const side_down = WP::Light_Pillar_Weight(0.08f * r, 0.55f * r, 0.0f, 0.0f, r);
	float const tilted_on = WP::Light_Pillar_Weight(0.0f, 0.35f * r, 0.0f, 0.0f, r);
	float const tilted_off = WP::Light_Pillar_Weight(0.0f, 0.35f * r, 0.7f, 0.4f, r);
	float const tilted_shift = WP::Light_Pillar_Weight(0.12f * r, 0.35f * r, 0.7f, 0.0f, r);
	float const zero_reach = WP::Light_Pillar_Weight(0.0f, 10.0f, 0.0f, 0.0f, 0.0f);

	Expect(Near(at_center, 1.0f), "Light_Pillar_Weight peaks at light origin");
	Expect(below > 0.5f && below <= 1.0f, "Light_Pillar_Weight stays strong along pillar below light");
	Expect(above < below * 0.05f, "Light_Pillar_Weight strongly attenuated above light");
	Expect(Near(far_below, 0.0f), "Light_Pillar_Weight decays to zero beyond reach_px");
	Expect(side_down > side_near, "Light_Pillar_Weight widens gently down the pillar");
	Expect(tilted_off < tilted_on, "Light_Pillar_Weight wave normal breaks pillar intensity");
	Expect(tilted_shift > WP::Light_Pillar_Weight(-0.12f * r, 0.35f * r, 0.7f, 0.0f, r),
		"Light_Pillar_Weight wave normal shifts pillar horizontally");
	Expect(Near(zero_reach, 0.0f), "Light_Pillar_Weight returns 0 for non-positive reach");
	Expect(WP::Light_Pillar_Weight(std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f, 0.0f, r) == 0.0f,
		"Light_Pillar_Weight guards NaN");
}

static void Test_Sim_Constants_And_Frame_Defaults()
{
	static_assert(WP::SIM_N == 256, "SIM_N must be 256");
	static_assert(WP::SIM_TEXELS_PER_CELL == 4.0f, "SIM_TEXELS_PER_CELL must be 4.0f");
	static_assert(WP::SIM_VIEWS == 7, "SIM_VIEWS must be 7");
	static_assert(float(WP::SIM_N) / WP::SIM_TEXELS_PER_CELL == 64.0f, "sim grid must cover 64x64 cells");

	VfxDemo::WaterFrame wf;
	Expect(wf.SimOriginCellX == 0, "WaterFrame::SimOriginCellX defaults to 0");
	Expect(wf.SimOriginCellY == 0, "WaterFrame::SimOriginCellY defaults to 0");
	Expect(wf.SimShiftTexX == 0, "WaterFrame::SimShiftTexX defaults to 0");
	Expect(wf.SimShiftTexY == 0, "WaterFrame::SimShiftTexY defaults to 0");
	Expect(wf.SimDt == 0.0f, "WaterFrame::SimDt defaults to 0.0f");
	Expect(wf.SimReset == true, "WaterFrame::SimReset defaults to true");
}

static void Test_Flow_Basis_Transforms()
{
	constexpr float kInvSqrt2 = 0.70710678f;

	// Exact cardinal ground axes -> cell axes -> ground axes.
	float cx = 0.0f, cy = 0.0f, gx = 0.0f, gy = 0.0f;
	WP::Ground_To_Cell_Flow(1.0f, 0.0f, cx, cy);
	Expect(Near(cx, kInvSqrt2) && Near(cy, -kInvSqrt2), "Ground_To_Cell_Flow (1,0) maps to (+1,-1)/sqrt(2)");
	WP::Cell_To_Ground_Flow(cx, cy, gx, gy);
	Expect(Near(gx, 1.0f) && Near(gy, 0.0f), "Flow round-trip for ground (1,0)");

	WP::Ground_To_Cell_Flow(0.0f, 1.0f, cx, cy);
	Expect(Near(cx, kInvSqrt2) && Near(cy, kInvSqrt2), "Ground_To_Cell_Flow (0,1) maps to (+1,+1)/sqrt(2)");
	WP::Cell_To_Ground_Flow(cx, cy, gx, gy);
	Expect(Near(gx, 0.0f) && Near(gy, 1.0f), "Flow round-trip for ground (0,1)");

	// Orthogonality, unit length, and positive orientation (+1 determinant) for both directions.
	float c0x = 0.0f, c0y = 0.0f, c1x = 0.0f, c1y = 0.0f;
	WP::Ground_To_Cell_Flow(1.0f, 0.0f, c0x, c0y);
	WP::Ground_To_Cell_Flow(0.0f, 1.0f, c1x, c1y);
	Expect(Near(c0x * c1x + c0y * c1y, 0.0f), "Ground_To_Cell_Flow basis images are orthogonal");
	Expect(Near(std::hypot(c0x, c0y), 1.0f) && Near(std::hypot(c1x, c1y), 1.0f),
		"Ground_To_Cell_Flow basis images are unit length");
	Expect(Near(c0x * c1y - c0y * c1x, 1.0f), "Ground_To_Cell_Flow preserves right-handed orientation");

	float g0x = 0.0f, g0y = 0.0f, g1x = 0.0f, g1y = 0.0f;
	WP::Cell_To_Ground_Flow(1.0f, 0.0f, g0x, g0y);
	WP::Cell_To_Ground_Flow(0.0f, 1.0f, g1x, g1y);
	Expect(Near(g0x * g1x + g0y * g1y, 0.0f), "Cell_To_Ground_Flow basis images are orthogonal");
	Expect(Near(std::hypot(g0x, g0y), 1.0f) && Near(std::hypot(g1x, g1y), 1.0f),
		"Cell_To_Ground_Flow basis images are unit length");
	Expect(Near(g0x * g1y - g0y * g1x, 1.0f), "Cell_To_Ground_Flow preserves right-handed orientation");

	// Round-trip, norm preservation, and inner-product preservation across cardinals, diagonals, and arbitrary vectors.
	struct Vec2 { float x, y; };
	Vec2 const samples[] = {
		{  0.0f,   0.0f },
		{  1.0f,   0.0f },
		{  0.0f,   1.0f },
		{ -1.0f,   0.0f },
		{  0.0f,  -1.0f },
		{  1.0f,   1.0f },
		{  1.0f,  -1.0f },
		{ -1.0f,   1.0f },
		{ -1.0f,  -1.0f },
		{  kInvSqrt2,  kInvSqrt2 },
		{  kInvSqrt2, -kInvSqrt2 },
		{  3.25f, -7.50f },
		{ -12.4f, -0.80f },
		{  47.5f,  23.25f },
	};
	for (Vec2 const & v : samples) {
		float const tol = 1.0e-4f * std::max(1.0f, std::hypot(v.x, v.y));
		float const len = std::hypot(v.x, v.y);

		WP::Ground_To_Cell_Flow(v.x, v.y, cx, cy);
		Expect(Near(std::hypot(cx, cy), len, tol), "Ground_To_Cell_Flow preserves vector norm");
		WP::Cell_To_Ground_Flow(cx, cy, gx, gy);
		Expect(Near(gx, v.x, tol) && Near(gy, v.y, tol), "Ground->Cell->Ground round-trip matches input");

		WP::Cell_To_Ground_Flow(v.x, v.y, gx, gy);
		Expect(Near(std::hypot(gx, gy), len, tol), "Cell_To_Ground_Flow preserves vector norm");
		WP::Ground_To_Cell_Flow(gx, gy, cx, cy);
		Expect(Near(cx, v.x, tol) && Near(cy, v.y, tol), "Cell->Ground->Cell round-trip matches input");
	}

	// Dot-product invariance for arbitrary non-axis-aligned pairs.
	Vec2 const a{ 3.25f, -7.50f };
	Vec2 const b{ -2.40f, 5.10f };
	float const dot_ab = a.x * b.x + a.y * b.y;
	float acx = 0.0f, acy = 0.0f, bcx = 0.0f, bcy = 0.0f;
	float agx = 0.0f, agy = 0.0f, bgx = 0.0f, bgy = 0.0f;
	WP::Ground_To_Cell_Flow(a.x, a.y, acx, acy);
	WP::Ground_To_Cell_Flow(b.x, b.y, bcx, bcy);
	Expect(Near(acx * bcx + acy * bcy, dot_ab, 1.0e-3f), "Ground_To_Cell_Flow preserves dot product");
	WP::Cell_To_Ground_Flow(a.x, a.y, agx, agy);
	WP::Cell_To_Ground_Flow(b.x, b.y, bgx, bgy);
	Expect(Near(agx * bgx + agy * bgy, dot_ab, 1.0e-3f), "Cell_To_Ground_Flow preserves dot product");

	// Non-finite guards (NaN, +Inf, -Inf), both paired and single-component.
	float const nan = std::numeric_limits<float>::quiet_NaN();
	float const inf = std::numeric_limits<float>::infinity();
	float const bad[] = { nan, inf, -inf };
	for (float bv : bad) {
		WP::Ground_To_Cell_Flow(bv, bv, cx, cy);
		Expect(std::isfinite(cx) && std::isfinite(cy) && Near(cx, 0.0f) && Near(cy, 0.0f),
			"Ground_To_Cell_Flow maps paired non-finite inputs to (0,0)");
		WP::Cell_To_Ground_Flow(bv, bv, gx, gy);
		Expect(std::isfinite(gx) && std::isfinite(gy) && Near(gx, 0.0f) && Near(gy, 0.0f),
			"Cell_To_Ground_Flow maps paired non-finite inputs to (0,0)");

		WP::Ground_To_Cell_Flow(bv, 2.0f, cx, cy);
		Expect(std::isfinite(cx) && std::isfinite(cy) && Near(cx, 2.0f * kInvSqrt2) && Near(cy, 2.0f * kInvSqrt2),
			"Ground_To_Cell_Flow replaces non-finite gx with 0");
		WP::Ground_To_Cell_Flow(2.0f, bv, cx, cy);
		Expect(std::isfinite(cx) && std::isfinite(cy) && Near(cx, 2.0f * kInvSqrt2) && Near(cy, -2.0f * kInvSqrt2),
			"Ground_To_Cell_Flow replaces non-finite gy with 0");

		WP::Cell_To_Ground_Flow(bv, 2.0f, gx, gy);
		Expect(std::isfinite(gx) && std::isfinite(gy) && Near(gx, -2.0f * kInvSqrt2) && Near(gy, 2.0f * kInvSqrt2),
			"Cell_To_Ground_Flow replaces non-finite cx with 0");
		WP::Cell_To_Ground_Flow(2.0f, bv, gx, gy);
		Expect(std::isfinite(gx) && std::isfinite(gy) && Near(gx, 2.0f * kInvSqrt2) && Near(gy, 2.0f * kInvSqrt2),
			"Cell_To_Ground_Flow replaces non-finite cy with 0");
	}
}

static void Test_R5_Continuity_Helpers()
{
	// Brink drawdown depth follows Rouse contraction without collapsing to zero.
	float const d0 = WP::Brink_Drawdown_Depth(2.0f, 0.0f);
	float const d_mid = WP::Brink_Drawdown_Depth(2.0f, 0.5f);
	float const d_lip = WP::Brink_Drawdown_Depth(2.0f, 1.0f);
	Expect(Near(d0, 2.0f), "Brink_Drawdown_Depth unchanged at b=0");
	Expect(d_lip < d_mid && d_mid < d0, "Brink_Drawdown_Depth decreases smoothly toward brink");
	Expect(d_lip >= 0.9f && Near(d_lip, 1.30f, 0.02f), "Brink_Drawdown_Depth stays >= 0.45*d at brink");

	// Nappe thinning preserves mass conservation (1 / sqrt(1 + df * t^2)).
	Expect(Near(WP::Nappe_Thinning(-0.2f, 4.0f), 1.0f), "Nappe_Thinning clamps tau<0 to 1.0");
	Expect(Near(WP::Nappe_Thinning(0.0f, 4.0f), 1.0f), "Nappe_Thinning is 1.0 at lip");
	Expect(WP::Nappe_Thinning(1.0f, 4.0f) < WP::Nappe_Thinning(0.5f, 4.0f), "Nappe_Thinning thins down fall");
	Expect(Near(WP::Nappe_Thinning(1.0f, 3.0f), 0.5f), "Nappe_Thinning exact value at df=3, tau=1");

	// Biphasic foam decay: fast in boil core, persistent in flowing lacy rafts.
	float const dec_core = WP::Biphasic_Foam_Decay(1.2f, 2.0f);
	float const dec_raft_flow = WP::Biphasic_Foam_Decay(0.3f, 2.5f);
	float const dec_raft_calm = WP::Biphasic_Foam_Decay(0.3f, 0.0f);
	Expect(Near(dec_core, 0.62f, 1.0e-3f), "Biphasic_Foam_Decay core equals 0.62");
	Expect(Near(dec_raft_flow, 0.20f, 1.0e-3f), "Biphasic_Foam_Decay flowing raft equals 0.20");
	Expect(Near(dec_raft_calm, 0.30f, 1.0e-3f), "Biphasic_Foam_Decay calm raft equals 0.30");
	Expect(dec_core > dec_raft_calm && dec_raft_calm > dec_raft_flow, "Biphasic_Foam_Decay ordering");

	// Tier byte packing isolates height tiers and marks active falls as (upper_fluid + 128).
	uint8_t const dry = WP::Pack_Tier_Byte(false, false, 4);
	uint8_t const upper_fluid = WP::Pack_Tier_Byte(true, false, 4);
	uint8_t const lower_fluid = WP::Pack_Tier_Byte(true, false, 0);
	uint8_t const upper_fall = WP::Pack_Tier_Byte(false, true, 4);
	Expect(dry == 0u, "Pack_Tier_Byte dry/dammed == 0");
	Expect(upper_fluid != lower_fluid, "Pack_Tier_Byte separates upper vs lower fluid tiers");
	Expect(upper_fall == uint8_t(upper_fluid + 128u), "Pack_Tier_Byte active fall equals upper_fluid + 128");
	Expect(upper_fall != uint8_t(lower_fluid + 128u), "Pack_Tier_Byte active fall never matches lower tier outflow");

	// JONSWAP weighting peaks near kp and damps long rollers on small ponds.
	float const pond_long = WP::Jonswap_Band_Gain(0.42f, 2.05f, 0.35f);
	float const pond_short = WP::Jonswap_Band_Gain(2.41f, 2.05f, 0.35f);
	float const sea_long = WP::Jonswap_Band_Gain(0.42f, 0.46f, 1.70f);
	Expect(pond_long < 0.06f && pond_short > pond_long * 10.0f, "Jonswap_Band_Gain suppresses long swells in ponds");
	Expect(sea_long > 1.0f, "Jonswap_Band_Gain amplifies peaked storm ocean swells");

	// Wave-current Doppler steepness: opposing current steepens, following current flattens.
	float const oppose = WP::Wave_Current_Steepness(-1.0f, 3.0f);
	float const still = WP::Wave_Current_Steepness(0.0f, 3.0f);
	float const follow = WP::Wave_Current_Steepness(1.0f, 3.0f);
	Expect(oppose > still && still > follow && Near(still, 1.0f),
		"Wave_Current_Steepness steepens opposing wind waves and flattens following ones");
}

static void Test_Impact_Shallow_Factors()
{
	float jm = 0.0f, sm = 0.0f, em = 0.0f, mud = 0.0f, wc = 0.0f;
	WP::Impact_Shallow_Factors(1.50f, 0.8f, jm, sm, em, mud, wc);
	Expect(Near(jm, 1.0f) && Near(sm, 1.0f) && Near(em, 1.0f) && Near(mud, 0.0f) && wc > 0.98f,
		"Impact_Shallow_Factors deep water (d=1.5) gives unconstrained (1,1,1,0,~1)");

	float jm35 = 0.0f, sm35 = 0.0f, em35 = 0.0f, mud35 = 0.0f, wc35 = 0.0f;
	WP::Impact_Shallow_Factors(0.35f, 0.8f, jm35, sm35, em35, mud35, wc35);
	Expect(jm35 < 0.45f && sm35 > 1.25f && em35 < 0.80f && mud35 > 0.05f && wc35 < wc,
		"Impact_Shallow_Factors suppresses jet and widens fan at d=0.35");

	float jm10 = 0.0f, sm10 = 0.0f, em10 = 0.0f, mud10 = 0.0f, wc10 = 0.0f;
	WP::Impact_Shallow_Factors(0.10f, 0.8f, jm10, sm10, em10, mud10, wc10);
	Expect(jm10 < 0.20f && sm10 > 1.50f && em10 < 0.60f && mud10 > 0.65f && wc10 < 0.50f,
		"Impact_Shallow_Factors strongly suppresses jet & activates mud sediment at d=0.10");

	// Monotonicity across increasing depth.
	float const depths[] = { 0.0f, 0.08f, 0.15f, 0.25f, 0.35f, 0.50f, 0.65f, 2.0f };
	float prev_j = -1.0f, prev_s = 10.0f, prev_e = -1.0f, prev_m = 10.0f, prev_w = -1.0f;
	for (float d : depths) {
		float j = 0.0f, s = 0.0f, e = 0.0f, m = 0.0f, w = 0.0f;
		WP::Impact_Shallow_Factors(d, 0.6f, j, s, e, m, w);
		Expect(std::isfinite(j) && std::isfinite(s) && std::isfinite(e) && std::isfinite(m) && std::isfinite(w),
			"Impact_Shallow_Factors outputs finite");
		Expect(j >= prev_j - 1.0e-5f && s <= prev_s + 1.0e-5f && e >= prev_e - 1.0e-5f
			&& m <= prev_m + 1.0e-5f && w >= prev_w - 1.0e-5f,
			"Impact_Shallow_Factors monotonic in depth");
		prev_j = j; prev_s = s; prev_e = e; prev_m = m; prev_w = w;
	}

	// NaN and negative depth guards.
	float const nan = std::numeric_limits<float>::quiet_NaN();
	WP::Impact_Shallow_Factors(-2.0f, -1.0f, jm, sm, em, mud, wc);
	Expect(Near(jm, 0.12f) && Near(sm, 1.64f) && Near(em, 0.50f) && mud > 0.50f && wc > 0.30f,
		"Impact_Shallow_Factors clamps negative inputs");
	WP::Impact_Shallow_Factors(nan, nan, jm, sm, em, mud, wc);
	Expect(std::isfinite(jm) && std::isfinite(sm) && std::isfinite(em) && std::isfinite(mud) && std::isfinite(wc),
		"Impact_Shallow_Factors guards NaN inputs");
}

static void Test_Impact_Obliquity()
{
	float dx = 0.0f, dy = 0.0f, beta = 0.0f;
	WP::Impact_Obliquity(0.0f, 0.0f, -500.0f, dx, dy, beta);
	Expect(Near(dx, 0.0f) && Near(dy, 0.0f) && Near(beta, 0.0f),
		"Impact_Obliquity vertical drop gives beta=0");

	WP::Impact_Obliquity(300.0f, 400.0f, -500.0f, dx, dy, beta);
	Expect(Near(dx, 0.6f) && Near(dy, 0.8f) && Near(beta, 0.70710678f, 1.0e-3f),
		"Impact_Obliquity 45 deg entry gives exact unit dir and beta=sin(45)");

	WP::Impact_Obliquity(1200.0f, 0.0f, -30.0f, dx, dy, beta);
	Expect(Near(dx, 1.0f) && Near(dy, 0.0f) && beta <= 0.94f && Near(beta, 0.94f),
		"Impact_Obliquity grazing shot clamps beta <= 0.94");

	float const nan = std::numeric_limits<float>::quiet_NaN();
	WP::Impact_Obliquity(nan, nan, nan, dx, dy, beta);
	Expect(std::isfinite(dx) && std::isfinite(dy) && std::isfinite(beta) && Near(beta, 0.0f),
		"Impact_Obliquity guards NaN");
}

static void Test_Impact_Crown_And_Worthington_PowerLaws()
{
	// Crown expansion & rise-collapse power laws.
	float r = 0.0f, h = 0.0f, cusp = 0.0f;
	WP::Impact_Crown_State(0.0f, 0.58f, 22.0f, 96.0f, 145.0f, r, h, cusp);
	Expect(Near(r, 22.0f) && Near(h, 0.0f) && Near(cusp, 0.0f),
		"Impact_Crown_State at t=0 equals (R0, 0, 0)");

	float r_early = 0.0f, h_early = 0.0f, c_early = 0.0f;
	WP::Impact_Crown_State(0.05f * 0.58f, 0.58f, 22.0f, 96.0f, 145.0f, r_early, h_early, c_early);
	Expect(h_early > 0.45f * 145.0f, "Impact_Crown_State rises explosively (>45% height by tau=0.05)");

	float r_pk = 0.0f, h_pk = 0.0f, c_pk = 0.0f;
	WP::Impact_Crown_State(0.331f * 0.58f, 0.58f, 22.0f, 96.0f, 145.0f, r_pk, h_pk, c_pk);
	Expect(Near(h_pk, 145.0f, 1.5f) && c_pk > 0.70f,
		"Impact_Crown_State peaks at Hmax near tau=0.331 with active rim cusps");

	float prev_r = 22.0f;
	for (int i = 1; i <= 10; ++i) {
		float const t = (float(i) / 10.0f) * 0.58f;
		WP::Impact_Crown_State(t, 0.58f, 22.0f, 96.0f, 145.0f, r, h, cusp);
		Expect(r >= prev_r - 1.0e-4f, "Impact_Crown_State radius expands monotonically");
		prev_r = r;
	}
	Expect(Near(r, 96.0f) && Near(h, 0.0f), "Impact_Crown_State finishes at (Rmax, 0)");

	// Worthington jet delay, spire apex, and base widening on collapse.
	float jh = 0.0f, jr = 0.0f, jap = 0.0f;
	WP::Impact_Worthington_State(0.20f, 0.24f, 0.95f, 295.0f, 28.0f, jh, jr, jap);
	Expect(Near(jh, 0.0f) && Near(jr, 0.0f) && Near(jap, 0.0f),
		"Impact_Worthington_State strictly 0 before cavity collapse");

	float jh_pk = 0.0f, jr_pk = 0.0f, jap_pk = 0.0f;
	WP::Impact_Worthington_State(0.24f + 0.395f * 0.95f, 0.24f, 0.95f, 295.0f, 28.0f, jh_pk, jr_pk, jap_pk);
	Expect(Near(jh_pk, 295.0f, 2.0f) && jap_pk > 0.80f,
		"Impact_Worthington_State peaks at H_jet_max near tau_j=0.395 with peak apical pinch-off");

	float jh_late = 0.0f, jr_late = 0.0f, jap_late = 0.0f;
	WP::Impact_Worthington_State(0.24f + 0.80f * 0.95f, 0.24f, 0.95f, 295.0f, 28.0f, jh_late, jr_late, jap_late);
	Expect(jr_late > jr_pk && jh_late < jh_pk, "Impact_Worthington_State widens and subsides during collapse");

	WP::Impact_Worthington_State(0.24f + 0.95f, 0.24f, 0.95f, 295.0f, 28.0f, jh, jr, jap);
	Expect(Near(jh, 0.0f), "Impact_Worthington_State finishes cleanly at 0");

	float const heff_cr = WP::Impact_Effective_Height(0.18f, 0.58f, 145.0f, 0.24f, 0.95f, 295.0f);
	float const heff_jt = WP::Impact_Effective_Height(0.62f, 0.58f, 145.0f, 0.24f, 0.95f, 295.0f);
	Expect(heff_cr > 130.0f && heff_jt > 280.0f && heff_jt > heff_cr * 1.8f,
		"Impact_Effective_Height tracks Stage 1 crown -> Stage 2 Worthington peak");

	// Cavity collapse delay increases monotonically with cavity radius and depth.
	float const tc_sm = WP::Impact_Cavity_Collapse_Sec(20.0f, 1.5f);
	float const tc_lg = WP::Impact_Cavity_Collapse_Sec(115.0f, 1.5f);
	float const tc_sh = WP::Impact_Cavity_Collapse_Sec(115.0f, 0.1f);
	Expect(tc_sm < tc_lg && tc_sh < tc_lg && tc_sm >= 0.04f && tc_lg <= 0.85f,
		"Impact_Cavity_Collapse_Sec scales monotonically with radius and depth");
}

static void Test_Impact_Drag_Ballistic()
{
	float dx = 0.0f, dy = 0.0f, dz = 0.0f, vx = 0.0f, vy = 0.0f, vz = 0.0f;
	WP::Impact_Drag_Ballistic(0.0f, 120.0f, -80.0f, 400.0f, 50.0f, 20.0f, 0.9f, dx, dy, dz, vx, vy, vz);
	Expect(Near(dx, 0.0f) && Near(dy, 0.0f) && Near(dz, 0.0f) && Near(vx, 120.0f) && Near(vy, -80.0f) && Near(vz, 400.0f),
		"Impact_Drag_Ballistic t=0 exact initial conditions");

	// Large tau limit matches pure vacuum ballistic parabola.
	float const t = 0.35f;
	WP::Impact_Drag_Ballistic(t, 150.0f, -60.0f, 420.0f, 0.0f, 0.0f, 1.0e4f, dx, dy, dz, vx, vy, vz);
	float const z_vac = 420.0f * t - 0.5f * WP::GRAVITY_LEP_S2 * t * t;
	float const vz_vac = 420.0f - WP::GRAVITY_LEP_S2 * t;
	Expect(Near(dx, 150.0f * t, 0.1f) && Near(dz, z_vac, 0.25f) && Near(vz, vz_vac, 0.25f),
		"Impact_Drag_Ballistic large tau matches exact vacuum parabola");

	// Wind pulls horizontal velocity monotonically toward wind vector.
	float vx1 = 0.0f, vy1 = 0.0f, vz1 = 0.0f;
	float vx2 = 0.0f, vy2 = 0.0f, vz2 = 0.0f;
	WP::Impact_Drag_Ballistic(0.3f, 0.0f, 0.0f, 300.0f, 140.0f, -70.0f, 0.5f, dx, dy, dz, vx1, vy1, vz1);
	WP::Impact_Drag_Ballistic(1.2f, 0.0f, 0.0f, 300.0f, 140.0f, -70.0f, 0.5f, dx, dy, dz, vx2, vy2, vz2);
	Expect(vx1 > 0.0f && vx2 > vx1 && vx2 < 140.0f && vy1 < 0.0f && vy2 < vy1 && vy2 > -70.0f,
		"Impact_Drag_Ballistic relaxes horizontal velocity monotonically toward wind");

	// Numerical derivative dz/dt equals analytical vz.
	float const eps = 1.0e-3f;
	float d_m = 0.0f, d_p = 0.0f, vz_c = 0.0f;
	WP::Impact_Drag_Ballistic(0.40f - eps, 80.0f, 20.0f, 360.0f, 30.0f, -10.0f, 0.85f, dx, dy, d_m, vx, vy, vz);
	WP::Impact_Drag_Ballistic(0.40f + eps, 80.0f, 20.0f, 360.0f, 30.0f, -10.0f, 0.85f, dx, dy, d_p, vx, vy, vz);
	WP::Impact_Drag_Ballistic(0.40f,       80.0f, 20.0f, 360.0f, 30.0f, -10.0f, 0.85f, dx, dy, dz,  vx, vy, vz_c);
	float const num_vz = (d_p - d_m) / (2.0f * eps);
	Expect(Near(num_vz, vz_c, 0.5f), "Impact_Drag_Ballistic analytical vz matches finite-difference dz/dt");
}

static void Test_Impact_Dispersive_Wave_Packet()
{
	// Verify outward expansion of BOTH leading crest and packet energy centroid (prevents Rev 11 static-ring bug).
	auto measure_packet = [](float age_s, float c1, float c2, float k1, float k2,
		float & out_outer_r, float & out_centroid_r) {
		float max_e = 0.0f;
		double num = 0.0, den = 0.0;
		float env_arr[225]{};
		for (int idx = 0; idx < 225; ++idx) {
			float const r = float(10 + idx * 4);
			float eta = 0.0f, sr = 0.0f;
			WP::Impact_Wave_Packet_Slope(r, age_s, 2.5f, 22.0f, c1, c2, k1, k2, 0.85f, 0.0f, 0.0f, eta, sr);
			float const e = std::hypot(eta * k1, sr);
			env_arr[idx] = e;
			max_e = std::max(max_e, e);
			double const w = double(e) * double(e);
			num += double(r) * w;
			den += w;
		}
		out_centroid_r = (den > 1.0e-12) ? float(num / den) : 0.0f;
		out_outer_r = 0.0f;
		for (int idx = 224; idx >= 0; --idx) {
			if (env_arr[idx] >= max_e * 0.45f) {
				out_outer_r = float(10 + idx * 4);
				break;
			}
		}
	};
	float o1 = 0.0f, m1 = 0.0f, o2 = 0.0f, m2 = 0.0f, o3 = 0.0f, m3 = 0.0f;
	measure_packet(0.35f, 265.0f, 155.0f, 0.068f, 0.118f, o1, m1);
	measure_packet(0.85f, 265.0f, 155.0f, 0.068f, 0.118f, o2, m2);
	measure_packet(1.45f, 265.0f, 155.0f, 0.068f, 0.118f, o3, m3);
	Expect(o3 > o2 + 100.0f && o2 > o1 + 100.0f,
		"Impact_Wave_Packet_Slope leading wave front strictly expands outward with age");
	Expect(m3 > m2 + 60.0f && m2 > m1 + 60.0f,
		"Impact_Wave_Packet_Slope wave-packet energy centroid strictly expands outward");

	// Verify both Band 1 (lead) and Band 2 (trailing shorter wave) carry distinct energy at t=1.0s.
	float e_lead = 0.0f, s_lead = 0.0f, e_trail = 0.0f, s_trail = 0.0f;
	WP::Impact_Wave_Packet_Slope(22.0f + 265.0f * 1.0f, 1.0f, 2.5f, 22.0f, 265.0f, 155.0f, 0.068f, 0.118f, 0.85f, 0.0f, 0.0f, e_lead, s_lead);
	WP::Impact_Wave_Packet_Slope(22.0f + 155.0f * 1.0f, 1.0f, 2.5f, 22.0f, 265.0f, 155.0f, 0.068f, 0.118f, 0.85f, 0.0f, 0.0f, e_trail, s_trail);
	Expect(std::hypot(e_lead * 0.068f, s_lead) > 2.0e-3f && std::hypot(e_trail * 0.118f, s_trail) > 2.0e-3f,
		"Impact_Wave_Packet_Slope sustains both leading swell and trailing dispersive packet");

	// Shallow water front lags deep water front at identical age.
	float o_deep = 0.0f, m_deep = 0.0f, o_shal = 0.0f, m_shal = 0.0f;
	measure_packet(1.0f, 265.0f, 155.0f, 0.068f, 0.118f, o_deep, m_deep);
	measure_packet(1.0f, 265.0f * 0.49f, 155.0f * 0.49f, 0.088f, 0.153f, o_shal, m_shal);
	Expect(o_shal < o_deep * 0.68f && m_shal < m_deep * 0.72f,
		"Impact_Wave_Packet_Slope shallow wave front and centroid lag deep water");

	// Oblique forward amplitude strictly exceeds backward amplitude, and both remain nonzero.
	float ef = 0.0f, sf = 0.0f, eb = 0.0f, sb = 0.0f;
	float const probe_r = 22.0f + 265.0f * 0.6f + 8.0f;
	WP::Impact_Wave_Packet_Slope(probe_r, 0.6f, 2.5f, 22.0f, 265.0f, 155.0f, 0.068f, 0.118f, 0.85f,  1.0f, 0.75f, ef, sf);
	WP::Impact_Wave_Packet_Slope(probe_r, 0.6f, 2.5f, 22.0f, 265.0f, 155.0f, 0.068f, 0.118f, 0.85f, -1.0f, 0.75f, eb, sb);
	float const mag_f = std::hypot(ef, sf);
	float const mag_b = std::hypot(eb, sb);
	Expect(mag_f > mag_b * 1.45f && mag_b > 1.0e-3f,
		"Impact_Wave_Packet_Slope oblique forward crescent exceeds trailing side while staying positive");

	// Zero beyond max_age and far ahead of lead front.
	float e0 = 1.0f, s0 = 1.0f;
	WP::Impact_Wave_Packet_Slope(150.0f, 2.6f, 2.5f, 22.0f, 265.0f, 155.0f, 0.068f, 0.118f, 0.85f, 0.0f, 0.0f, e0, s0);
	Expect(Near(e0, 0.0f) && Near(s0, 0.0f), "Impact_Wave_Packet_Slope returns 0 past max_age");
	WP::Impact_Wave_Packet_Slope(2000.0f, 0.5f, 2.5f, 22.0f, 265.0f, 155.0f, 0.068f, 0.118f, 0.85f, 0.0f, 0.0f, e0, s0);
	Expect(Near(e0, 0.0f) && Near(s0, 0.0f), "Impact_Wave_Packet_Slope returns 0 far ahead of lead wave");
}

static void Test_Build_Splash_Profile_All_5_Regimes()
{
	static_assert(WP::MAX_WATER_IMPACTS == 48, "MAX_WATER_IMPACTS must be 48");
	static_assert(WP::MAX_SHADER_IMPACTS == 16, "MAX_SHADER_IMPACTS must be 16");

	auto const sa = WP::Build_Splash_Profile(VfxDemo::WATER_IMP_SMALL_ARMS, 1.0f, 1.5f, 400.0f, 0.0f, -300.0f);
	auto const od = WP::Build_Splash_Profile(VfxDemo::WATER_IMP_ORDNANCE,   1.0f, 1.5f, 220.0f, 0.0f, -400.0f);
	auto const hv = WP::Build_Splash_Profile(VfxDemo::WATER_IMP_HEAVY,      1.0f, 1.5f,  80.0f, 0.0f, -500.0f);
	auto const bl = WP::Build_Splash_Profile(VfxDemo::WATER_IMP_BLUFF,      1.0f, 1.5f, 180.0f, 0.0f, -320.0f);

	// Lifetime ordering & SmallArms bounds [0.35, 0.65].
	Expect(sa.LifeSec >= 0.35f && sa.LifeSec <= 0.65f, "SmallArms lifetime within [0.35, 0.65] s");
	Expect(sa.LifeSec < od.LifeSec && od.LifeSec < bl.LifeSec && bl.LifeSec < hv.LifeSec,
		"Regime lifetime hierarchy: SmallArms < Ordnance < BluffFalling < HeavyArtillery");

	// Height & volume hierarchy + Ordnance Worthington ratio [1.75, 2.4] + tight SmallArms whip-jet.
	Expect(sa.JetHeightLep < od.JetHeightLep && od.JetHeightLep < hv.JetHeightLep,
		"Jet height hierarchy: SmallArms < Ordnance < HeavyArtillery");
	Expect(sa.CrownRMaxLep <= 42.0f && sa.FlareRad < 0.45f,
		"SmallArms stays a tight oblique whip-jet rather than a wide flower");
	Expect(od.JetRadiusLep >= 42.0f && hv.JetHeightLep >= 600.0f && hv.JetRadiusLep >= 92.0f,
		"Substantial r3 Ordnance spire & towering HeavyArtillery geyser volume");
	float const ord_ratio = od.JetHeightLep / std::max(od.CrownHeightLep, 1.0f);
	Expect(ord_ratio >= 1.75f && ord_ratio <= 2.4f,
		"Ordnance Worthington jet height is 1.75-2.4x crown height");

	// BluffFalling broad rebound boil aspect ratio (> 2x stockier than slender Ordnance spire) and longest collapse delay.
	float const bluff_aspect = bl.JetRadiusLep / std::max(bl.JetHeightLep, 1.0f);
	float const ord_aspect = od.JetRadiusLep / std::max(od.JetHeightLep, 1.0f);
	Expect(bluff_aspect > ord_aspect * 2.0f,
		"BluffFalling rebound boil is >2x broader than slender Ordnance Worthington spire");
	Expect(bl.CollapseDelaySec > od.CollapseDelaySec && od.CollapseDelaySec > hv.CollapseDelaySec,
		"Cavity collapse delay ordering: BluffFalling > Ordnance > HeavyArtillery");

	// Regime 5 (Shallow / Mud-Bank, dFine=0.15 vs dFine=1.50) across ALL 4 regimes.
	VfxDemo::WaterImpactRegime const regs[4] = {
		VfxDemo::WATER_IMP_SMALL_ARMS, VfxDemo::WATER_IMP_ORDNANCE,
		VfxDemo::WATER_IMP_HEAVY, VfxDemo::WATER_IMP_BLUFF
	};
	for (auto reg : regs) {
		auto const deep = WP::Build_Splash_Profile(reg, 1.0f, 1.50f, 200.0f, 0.0f, -400.0f);
		auto const shal = WP::Build_Splash_Profile(reg, 1.0f, 0.15f, 200.0f, 0.0f, -400.0f);
		Expect(shal.JetHeightLep < 0.25f * deep.JetHeightLep,
			"Shallow mud-bank suppresses vertical Worthington jet (<25% of deep)");
		Expect(shal.CrownRMaxLep > 1.35f * deep.CrownRMaxLep,
			"Shallow mud-bank widens radial splash fan (>135% of deep)");
		Expect(shal.MudFraction > 0.50f && Near(deep.MudFraction, 0.0f),
			"Shallow mud-bank entrains bed sediment (>0.5) while deep stays 0");
		Expect(shal.WaveLeadSpeed < 0.60f * deep.WaveLeadSpeed,
			"Shallow mud-bank slows outgoing dispersive wave speed");
	}

	// Classifier sanity check.
	Expect(WP::Classify_Impact_Regime(12, false, false, 900.0f) == VfxDemo::WATER_IMP_SMALL_ARMS,
		"Classify_Impact_Regime maps MG bullet to SmallArms");
	Expect(WP::Classify_Impact_Regime(55, false, false, 600.0f) == VfxDemo::WATER_IMP_ORDNANCE,
		"Classify_Impact_Regime maps tank shell to Ordnance");
	Expect(WP::Classify_Impact_Regime(150, false, true, 400.0f) == VfxDemo::WATER_IMP_HEAVY,
		"Classify_Impact_Regime maps artillery/explosion to Heavy");
	Expect(WP::Classify_Impact_Regime(35, true, false, 200.0f) == VfxDemo::WATER_IMP_BLUFF,
		"Classify_Impact_Regime maps falling debris to Bluff");

	// NaN/Inf resilience check.
	float const nan = std::numeric_limits<float>::quiet_NaN();
	auto const bad = WP::Build_Splash_Profile(VfxDemo::WATER_IMP_ORDNANCE, nan, nan, nan, nan, nan, nan);
	Expect(std::isfinite(bad.LifeSec) && std::isfinite(bad.CrownHeightLep) && std::isfinite(bad.JetHeightLep)
		&& std::isfinite(bad.WaveLeadSpeed) && std::isfinite(bad.MudFraction),
		"Build_Splash_Profile remains completely finite on NaN inputs");
}

int main()
{
	static_assert(sizeof(VfxDemo::WaterVert) == 48u, "WaterVert must be 48 bytes");
	static_assert(sizeof(VfxDemo::RainVert) == 48u, "RainVert must be 48 bytes");

	Test_Dispersion_Omega();
	Test_Shoal_Factors();
	Test_Fetch();
	Test_Gerstner_Sample();
	Test_Beer_Lambert();
	Test_Schlick_Fresnel();
	Test_Waterfall_Velocity();
	Test_Froude_Rapids();
	Test_Light_Pillar_Weight();
	Test_Sim_Constants_And_Frame_Defaults();
	Test_Flow_Basis_Transforms();
	Test_R5_Continuity_Helpers();
	Test_Impact_Shallow_Factors();
	Test_Impact_Obliquity();
	Test_Impact_Crown_And_Worthington_PowerLaws();
	Test_Impact_Drag_Ballistic();
	Test_Impact_Dispersive_Wave_Packet();
	Test_Build_Splash_Profile_All_5_Regimes();

	if (g_fails != 0) {
		std::fprintf(stderr, "FAILED: %d assertion(s)\n", g_fails);
		return 1;
	}
	std::printf("PASS: all WaterPhysics tests passed\n");
	return 0;
}
