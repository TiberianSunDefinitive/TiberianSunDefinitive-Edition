#include "burrowtrailmath.h"

#include <cmath>
#include <cstdio>

namespace {

int _Failures = 0;

void Check(bool ok, char const * what)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", what);
		++_Failures;
	}
}

void Check_Near(float a, float b, float eps, char const * what)
{
	if (std::fabs(a - b) > eps) {
		std::fprintf(stderr, "FAIL: %s (got %.5f, want %.5f)\n", what, a, b);
		++_Failures;
	}
}

}

int main(void)
{
	using namespace BurrowTrailMath;

	// Surface classification: nothing over buildings or off-map, faint dust on unliftable ground, soil on open ground and ramps.
	Check(Classify_Surface(false, false, false, true, false, false, false, false, false, false, false) == SurfaceMode::NONE, "off-map -> NONE");
	Check(Classify_Surface(true, true, false, true, false, false, false, false, false, false, false) == SurfaceMode::NONE, "building -> NONE");
	Check(Classify_Surface(true, true, true, false, true, true, false, false, false, false, false) == SurfaceMode::NONE, "building beats bridge/water/road");
	Check(Classify_Surface(true, false, true, true, false, false, false, false, false, false, false) == SurfaceMode::DUST_ONLY, "bridge -> DUST_ONLY");
	Check(Classify_Surface(true, false, false, false, false, false, false, false, false, false, false) == SurfaceMode::DUST_ONLY, "pavement (!allow_burrowing) -> DUST_ONLY");
	Check(Classify_Surface(true, false, false, true, true, false, false, false, false, false, false) == SurfaceMode::DUST_ONLY, "water -> DUST_ONLY");
	Check(Classify_Surface(true, false, false, true, false, true, false, false, false, false, false) == SurfaceMode::DUST_ONLY, "road -> DUST_ONLY");
	Check(Classify_Surface(true, false, false, true, false, false, true, false, false, false, false) == SurfaceMode::DUST_ONLY, "rail -> DUST_ONLY");
	Check(Classify_Surface(true, false, false, true, false, false, false, true, false, false, false) == SurfaceMode::DUST_ONLY, "tunnel -> DUST_ONLY");
	Check(Classify_Surface(true, false, false, true, false, false, false, false, true, false, false) == SurfaceMode::DUST_ONLY, "rock -> DUST_ONLY");
	Check(Classify_Surface(true, false, false, true, false, false, false, false, false, true, false) == SurfaceMode::DUST_ONLY, "wall -> DUST_ONLY");
	Check(Classify_Surface(true, false, false, true, false, false, false, false, false, false, true) == SurfaceMode::DUST_ONLY, "ice -> DUST_ONLY");
	Check(Classify_Surface(true, false, false, true, false, false, false, false, false, false, false) == SurfaceMode::SOIL, "open ground / ramp -> SOIL");

	// Viewer entitlement: exact match with existing underground visibility rules.
	Check(Can_Show_Unit(true, false, -464, false, false, false), "owner/ally visible");
	Check(!Can_Show_Unit(true, false, -464, false, true, false), "owner hidden under shroud");
	Check(!Can_Show_Unit(true, false, -464, false, false, true), "owner hidden under fog");
	Check(!Can_Show_Unit(true, false, -464, true, false, false), "VISUAL_HIDDEN suppressed");
	Check(!Can_Show_Unit(false, false, -464, false, false, false), "enemy without sensor hidden");
	Check(Can_Show_Unit(false, true, -464, false, false, false), "enemy with sensor visible underground");
	Check(!Can_Show_Unit(false, true, -10, false, false, false), "enemy shallow agl >= -20 not sensed as underground");
	Check(!Can_Show_Unit(false, true, -464, false, false, true), "sensed enemy hidden under fog");

	// Per-node live entitlement for furrows: drops immediately when sensor, alliance, or vision is lost.
	Check(Can_Show_Furrow_Node(true, false, false, false), "friendly furrow visible");
	Check(Can_Show_Furrow_Node(false, true, false, false), "sensed enemy furrow visible");
	Check(!Can_Show_Furrow_Node(false, false, false, false), "unsensed enemy furrow hidden");
	Check(!Can_Show_Furrow_Node(false, true, true, false), "shrouded furrow hidden");
	Check(!Can_Show_Furrow_Node(false, true, false, true), "fogged furrow hidden");

	// Width scaling: Montauk wider than APC / Devil's Tongue.
	float const w_apc = Trail_Half_Width_Px(false, 42);
	float const w_sub = Trail_Half_Width_Px(false, 48);
	float const w_mntk = Trail_Half_Width_Px(true, 48);
	Check(w_mntk > w_sub * 1.4f, "Montauk clearly wider than Devil's Tongue");
	Check(w_mntk > w_apc * 1.5f, "Montauk clearly wider than APC");
	Check_Near(Trail_Half_Width_Px(false, 0), Look::W_DEFAULT_PX, 1.0e-4f, "default width when MaxSize <= 0");

	// Settlement curves over ~3 seconds.
	Check_Near(Furrow_Alpha(0.0f), 1.0f, 1.0e-4f, "fresh furrow full alpha");
	Check(Furrow_Alpha(1.5f) > 0.3f && Furrow_Alpha(1.5f) < 0.85f, "mid-settle furrow fades");
	Check_Near(Furrow_Alpha(Look::FURROW_SETTLE_S), 0.0f, 1.0e-4f, "settled furrow gone at 3s");
	Check_Near(Furrow_Alpha(-0.1f), 0.0f, 1.0e-4f, "negative age hidden");
	Check(Furrow_Relief_Share(0.0f) > Furrow_Relief_Share(1.0f), "relief slumps over time");
	Check_Near(Furrow_Relief_Share(Look::FURROW_SETTLE_S), 0.0f, 1.0e-4f, "relief zero at 3s");

	// Entry / exit handoff ramps.
	Check_Near(Ridge_Entry_Scale(0.0f), 0.35f, 1.0e-4f, "entry starts blended");
	Check_Near(Ridge_Entry_Scale(Look::ENTRY_RAMP_S), 1.0f, 1.0e-4f, "entry reaches full");
	Check_Near(Ridge_Exit_Scale(0.0f), 1.0f, 1.0e-4f, "exit starts full");
	Check_Near(Ridge_Exit_Scale(Look::EXIT_BLEND_S), 0.0f, 1.0e-4f, "exit reaches zero");

	// Heading and segment connectivity across ramps vs cliff height steps.
	float ux = 0.0f, uy = 0.0f;
	Check(!Heading_From_Step(0, 0, ux, uy), "zero step ignored");
	Check(Heading_From_Step(30, -40, ux, uy), "non-zero step yields heading");
	Check_Near(ux, 0.6f, 1.0e-4f, "heading ux");
	Check_Near(uy, -0.8f, 1.0e-4f, "heading uy");
	Smooth_Heading(ux, uy, 1.0f, 0.0f, 0.5f);
	Check_Near(ux * ux + uy * uy, 1.0f, 1.0e-4f, "smoothed heading stays unit length");

	Check(Can_Connect_Nodes(42, 0), "flat consecutive nodes connect");
	Check(Can_Connect_Nodes(42, 104), "one-level ramp step connects");
	Check(!Can_Connect_Nodes(42, 208), "two-level cliff breaks ribbon");
	Check(!Can_Connect_Nodes(500, 0), "large teleport gap breaks ribbon");
	Check(!Can_Connect_Nodes(1, 0), "coincident nodes do not form degenerate quad");

	// Round 2: sensed enemy underground silhouette outline rules.
	Check(Should_Highlight_Enemy_Sensor(true, false, true, -464, false, false, false, SurfaceMode::SOIL), "sensed enemy on soil highlighted");
	Check(Should_Highlight_Enemy_Sensor(true, false, true, -464, false, false, false, SurfaceMode::DUST_ONLY), "sensed enemy on pavement/road/bridge highlighted");
	Check(!Should_Highlight_Enemy_Sensor(true, false, true, -464, false, false, false, SurfaceMode::NONE), "sensed enemy under building hidden");
	Check(!Should_Highlight_Enemy_Sensor(true, true, true, -464, false, false, false, SurfaceMode::SOIL), "owner/ally never highlighted even under sensor");
	Check(!Should_Highlight_Enemy_Sensor(true, false, false, -464, false, false, false, SurfaceMode::SOIL), "unsensed enemy never highlighted");
	Check(!Should_Highlight_Enemy_Sensor(false, false, true, -464, false, false, false, SurfaceMode::SOIL), "BurrowTrail off disables sensor outline");
	Check(!Should_Highlight_Enemy_Sensor(true, false, true, -10, false, false, false, SurfaceMode::SOIL), "shallow agl >= -20 not highlighted");
	Check(!Should_Highlight_Enemy_Sensor(true, false, true, -464, true, false, false, SurfaceMode::SOIL), "VISUAL_HIDDEN not highlighted");
	Check(!Should_Highlight_Enemy_Sensor(true, false, true, -464, false, true, false, SurfaceMode::SOIL), "shrouded enemy not highlighted");
	Check(!Should_Highlight_Enemy_Sensor(true, false, true, -464, false, false, true, SurfaceMode::SOIL), "fogged enemy not highlighted");

	// Fade-in (~0.25 s) and instant cut-out (0 s) when detection is lost.
	float fade = 0.0f;
	fade = Sensor_Outline_Fade_Step(fade, true, 0.125f);
	Check_Near(fade, 0.5f, 1.0e-4f, "sensor outline halfway in at 0.125 s");
	Check_Near(Sensor_Outline_Fade_Curve(fade), 0.5f, 1.0e-4f, "smoothstep curve at 0.5");
	fade = Sensor_Outline_Fade_Step(fade, true, 0.125f);
	Check_Near(fade, 1.0f, 1.0e-4f, "sensor outline full at 0.25 s");
	Check_Near(Sensor_Outline_Fade_Curve(fade), 1.0f, 1.0e-4f, "smoothstep curve at 1.0");
	fade = Sensor_Outline_Fade_Step(fade, false, 0.016f);
	Check_Near(fade, 0.0f, 1.0e-4f, "sensor outline cuts out at once on loss");
	Check_Near(Sensor_Outline_Fade_Curve(0.0f), 0.0f, 1.0e-4f, "smoothstep curve at 0.0");

	// Calm ~1 Hz pulse, never fully gone.
	float pulse_min = 10.0f;
	float pulse_max = 0.0f;
	for (int i = 0; i <= 100; ++i) {
		float const p = Sensor_Outline_Pulse(static_cast<double>(i) * 0.01);
		if (p < pulse_min) pulse_min = p;
		if (p > pulse_max) pulse_max = p;
	}
	Check_Near(pulse_min, Look::SENSOR_OUTLINE_PULSE_MIN, 0.01f, "pulse trough matches floor and never hits zero");
	Check_Near(pulse_max, Look::SENSOR_OUTLINE_PULSE_MAX, 0.01f, "pulse peak reaches 1.0");
	Check(pulse_min >= 0.5f, "pulse never drops below half visibility");
	Check_Near(Sensor_Outline_Pulse(0.0), Sensor_Outline_Pulse(1.0), 1.0e-4f, "pulse period is 1.0 s");

	// Contrast-safe house colour lift preserves hue while keeping dark colours readable.
	float cr = 0.0f, cg = 0.0f, cb = 0.0f;
	Sensor_Outline_Color(1.0f, 0.85f, 0.10f, cr, cg, cb);
	Check_Near(cr, 1.0f, 1.0e-4f, "bright yellow red unchanged");
	Check_Near(cg, 0.85f, 1.0e-4f, "bright yellow green unchanged");
	Sensor_Outline_Color(0.95f, 0.05f, 0.05f, cr, cg, cb);
	Check_Near(cr, 0.95f, 1.0e-4f, "vivid crimson red unchanged");
	Check_Near(cg, 0.05f, 1.0e-4f, "vivid crimson green not washed out to pink");
	Sensor_Outline_Color(0.08f, 0.10f, 0.35f, cr, cg, cb);
	float const lifted_luma = 0.299f * cr + 0.587f * cg + 0.114f * cb;
	Check(lifted_luma >= Look::SENSOR_OUTLINE_MIN_LUMA - 0.03f && cb > cr && cb > cg, "dark blue lifted while keeping blue hue");
	Sensor_Outline_Color(0.0f, 0.0f, 0.0f, cr, cg, cb);
	Check(cr >= 0.25f && cg >= 0.25f && cb >= 0.25f, "pure black lifted to legible neutral");

	if (_Failures > 0) {
		std::fprintf(stderr, "BurrowTrailMathTest FAILED (%d failures)\n", _Failures);
		return(1);
	}
	std::printf("BurrowTrailMathTest PASSED\n");
	return(0);
}
