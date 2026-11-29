/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The ion storm's aurora light, colour and exposure (ionaurora.h): range, shape, curtain length, no repeat in space or time, steadiness, green to amber light on ground that keeps its own colour, how dark the storm is.

#include "ionaurora.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

float const CELL = 48.0f;		// A cell on the ground plane (map pixels, y doubled).
float const HUE_AMBER = 36.0f;	// The storm's colours lie between amber ...
float const HUE_GREEN = 102.0f;	// ... and green, degrees of hue.

float Luma(float const rgb[3])
{
	return 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2];
}

// Hue in degrees, 0 red, 60 yellow, 120 green; -1 for a grey.
float Hue(float const rgb[3])
{
	float const hi = std::max(rgb[0], std::max(rgb[1], rgb[2]));
	float const lo = std::min(rgb[0], std::min(rgb[1], rgb[2]));
	if (hi - lo < 1.0e-6f) {
		return -1.0f;
	}
	float h;
	if (hi == rgb[0]) {
		h = (rgb[1] - rgb[2]) / (hi - lo);
	} else if (hi == rgb[1]) {
		h = 2.0f + (rgb[2] - rgb[0]) / (hi - lo);
	} else {
		h = 4.0f + (rgb[0] - rgb[1]) / (hi - lo);
	}
	h *= 60.0f;
	return (h < 0.0f) ? h + 360.0f : h;
}

bool In_Family(float const rgb[3])
{
	float const h = Hue(rgb);
	return h >= HUE_AMBER && h <= HUE_GREEN && rgb[2] <= rgb[0] && rgb[2] <= rgb[1];
}

// The stock storm missions' ion tint, percent a channel.
int const MISSION_TINT[3] = { 162, 125, 34 };

// What the shader shows for a pixel c of the storm-free picture whose cells the storm left at current of storm_free, under aurora light of strength light
// and colour light_rgb, where the storm's warmth is warm, on a map with ion tint tint (null: none authored) and the day's dim day_dim, at tuning strength tune.
void Storm_Pixel(float const c[3], int storm_free, int current, float light, float const light_rgb[3], float out[3], float warm = 0.5f, int const * tint = nullptr,
	float day_dim = IonAurora::DIM_DAY, float tune = 1.0f)
{
	float gain = IonAurora::Exposure_Gain(storm_free, current, IonAurora::Storm_Dim(storm_free, day_dim, tune), 1.0f, 2.2f);
	float raw[3];
	for (int i = 0; i < 3; ++i) {
		raw[i] = c[i] * static_cast<float>(current) / static_cast<float>(storm_free);
	}
	if (gain > 1.0f) {
		gain = 1.0f + (gain - 1.0f) * (1.0f - IonAurora::Fire_Hold(raw[0], raw[2]));
	}
	static int const neutral_tint[3] = { 100, 100, 100 };
	float amber[3], grade[3];
	IonAurora::Grade_Amber((tint != nullptr) ? tint : neutral_tint, amber);
	IonAurora::Grade(warm, IonAurora::Grade_Share(1.0f, tune), amber, grade);
	float e[3];
	for (int i = 0; i < 3; ++i) {
		e[i] = IonAurora::Expose(raw[i], gain) * grade[i];
	}
	float const lum = Luma(e);
	float const night = IonAurora::Night_Share(storm_free);
	float const bright = IonAurora::Night_Bright(lum, night);
	float const soft = IonAurora::LIGHT_SOFTEN * bright;
	float const strength = light * IonAurora::Aurora_Gain(storm_free, tune);
	float const grey = Luma(light_rgb);
	float const neutral = IonAurora::Neutral(lum, night, grey * strength);
	for (int i = 0; i < 3; ++i) {
		float const base = e[i] + (lum - e[i]) * neutral;
		float const l = (light_rgb[i] + (grey - light_rgb[i]) * soft) * IonAurora::Light_Taken(lum, bright) * strength;
		out[i] = std::min(base + (base * IonAurora::LIGHT_MUL + IonAurora::LIGHT_ADD) * l, 1.0f);
	}
}

float Light_At(float gx, float gy, float t)
{
	float drift[3];
	IonAurora::Drift(static_cast<double>(t), drift);
	return IonAurora::Light(gx, gy, t, drift, 0.0f, true).Light;
}

// Correlation of a with itself moved by lag samples.
float Correlation(std::vector<float> const & a, std::vector<float> const & b)
{
	double ma = 0.0, mb = 0.0;
	size_t const n = a.size();
	for (size_t i = 0; i < n; ++i) {
		ma += a[i];
		mb += b[i];
	}
	ma /= static_cast<double>(n);
	mb /= static_cast<double>(n);
	double sab = 0.0, saa = 0.0, sbb = 0.0;
	for (size_t i = 0; i < n; ++i) {
		sab += (a[i] - ma) * (b[i] - mb);
		saa += (a[i] - ma) * (a[i] - ma);
		sbb += (b[i] - mb) * (b[i] - mb);
	}
	return (saa > 0.0 && sbb > 0.0) ? static_cast<float>(sab / std::sqrt(saa * sbb)) : 1.0f;
}

// The field over a patch of 40 by 40 points, 6 cells apart (240 cells a side), from (ox, oy) at time t.
std::vector<float> Patch(float ox, float oy, float t)
{
	std::vector<float> v;
	v.reserve(1600);
	for (int y = 0; y < 40; ++y) {
		for (int x = 0; x < 40; ++x) {
			v.push_back(Light_At(ox + static_cast<float>(x) * 6.0f * CELL, oy + static_cast<float>(y) * 6.0f * CELL, t));
		}
	}
	return v;
}

}	// namespace

int main()
{
	// Range and cover.
	{
		float lo = 1.0e9f, hi = -1.0e9f;
		double sum = 0.0;
		int dark = 0, lit = 0, bright = 0, count = 0, bad_rgb = 0;
		float drift[3];
		for (int ti = 0; ti < 12; ++ti) {
			float const t = static_cast<float>(ti) * 137.0f;
			IonAurora::Drift(static_cast<double>(t), drift);
			for (int y = 0; y < 60; ++y) {
				for (int x = 0; x < 60; ++x) {
					IonAurora::Sample const s = IonAurora::Light(static_cast<float>(x) * 5.0f * CELL, static_cast<float>(y) * 5.0f * CELL, t, drift, 0.0f, true);
					lo = std::min(lo, s.Light);
					hi = std::max(hi, s.Light);
					sum += s.Light;
					dark += (s.Light < 0.02f) ? 1 : 0;
					lit += (s.Light > 0.10f) ? 1 : 0;
					bright += (s.Light > 0.25f) ? 1 : 0;
					bad_rgb += (s.Rgb[0] < 0.0f || s.Rgb[1] < 0.0f || s.Rgb[2] < 0.0f || (s.Light > 0.001f && !In_Family(s.Rgb))) ? 1 : 0;
					++count;
				}
			}
		}
		float const mean = static_cast<float>(sum / count);
		std::printf("light: min %.3f max %.3f mean %.3f, below 0.02: %.1f%%, above 0.10: %.1f%%, above 0.25: %.1f%%\n", lo, hi, mean, 100.0 * dark / count,
			100.0 * lit / count, 100.0 * bright / count);
		Check(lo >= 0.0f, "the light is never negative (it cannot darken)");
		Check(hi <= IonAurora::WASH_SHARE + IonAurora::FILAMENT_SHARE * 1.15f + 0.001f, "the light stays under a band plus one filament");
		Check(hi > 0.8f * IonAurora::WASH_SHARE, "a band reaches near its full light somewhere");
		Check(mean > 0.08f && mean < 0.22f, "the mean light is a modest share");
		Check(dark * 4 > count, "at least a quarter of the ground has no aurora at a time");
		Check(lit * 4 > count && lit * 10 < count * 6, "between a quarter and six tenths of the ground are lit at a time");
		Check(bright * 5 < count * 2 && bright * 10 > count, "between a tenth and two fifths of the ground are under bright aurora at a time");
		Check(bad_rgb == 0, "the light's colour is never negative and always between green and amber");
	}

	// Light and unlit ground lie side by side: across 80 cells (a zoomed-out view) both are nearly always in sight.
	{
		int views = 0, both = 0;
		float drift[3];
		for (int ti = 0; ti < 6; ++ti) {
			float const t = 50.0f + static_cast<float>(ti) * 211.0f;
			IonAurora::Drift(static_cast<double>(t), drift);
			for (int vy = 0; vy < 8; ++vy) {
				for (int vx = 0; vx < 8; ++vx) {
					bool unlit = false, lit = false;
					for (int y = 0; y < 23; ++y) {
						for (int x = 0; x < 40; ++x) {
							float const l = IonAurora::Light((static_cast<float>(vx) * 90.0f + static_cast<float>(x) * 2.0f) * CELL,
								(static_cast<float>(vy) * 100.0f + static_cast<float>(y) * 4.0f) * CELL, t, drift, 0.0f, true).Light;
							unlit = unlit || l < 0.02f;
							lit = lit || l > 0.6f * IonAurora::WASH_SHARE;
						}
					}
					++views;
					both += (unlit && lit) ? 1 : 0;
				}
			}
		}
		std::printf("shape: %d of %d views of 80 by 45 cells hold both lit and unlit ground\n", both, views);
		Check(both * 3 > views * 2, "most zoomed-out views hold a lit band and unlit ground at once");
	}

	// Up close (a view of 40 by 45 cells) there is always a curtain in sight: a tenth of the view is clearly lit.
	{
		int views = 0, held = 0;
		float worst = 1.0f;
		float drift[3];
		std::vector<float> v;
		for (int ti = 0; ti < 6; ++ti) {
			float const t = 20.0f + static_cast<float>(ti) * 173.0f;
			IonAurora::Drift(static_cast<double>(t), drift);
			for (int vy = 0; vy < 6; ++vy) {
				for (int vx = 0; vx < 6; ++vx) {
					v.clear();
					for (int y = 0; y < 30; ++y) {
						for (int x = 0; x < 40; ++x) {
							v.push_back(IonAurora::Light((static_cast<float>(vx) * 57.0f + static_cast<float>(x)) * CELL, (static_cast<float>(vy) * 71.0f + static_cast<float>(y) * 1.5f) * CELL, t,
								drift, 0.0f, false).Light);
						}
					}
					std::nth_element(v.begin(), v.begin() + static_cast<long>(v.size() * 9 / 10), v.end());
					float const p90 = v[v.size() * 9 / 10];
					worst = std::min(worst, p90);
					++views;
					held += (p90 > 0.15f) ? 1 : 0;
				}
			}
		}
		std::printf("shape: the 90th percentile of the light in a view of 40 by 45 cells is above 0.15 in %d of %d views, lowest %.3f\n", held, views, worst);
		Check(held * 100 >= views * 97, "nearly every zoomed-in view has a tenth of its ground under clear aurora light");
		Check(worst > 0.08f, "and none is without any");
	}

	// No curtain is long: lit patches (light above 0.18, fine rays held still) in a view of 80 by 89 cells span under a third of its width.
	{
		int const W = 320;
		int const H = 178;
		int patches = 0, long_ones = 0;
		float longest = 0.0f;
		float drift[3];
		std::vector<unsigned char> lit(static_cast<size_t>(W) * H);
		std::vector<int> stack;
		for (int ti = 0; ti < 10; ++ti) {
			float const t = 15.0f + static_cast<float>(ti) * 131.0f;
			float const ox = static_cast<float>((ti * 7919) % 40000);
			float const oy = static_cast<float>((ti * 104729) % 40000);
			IonAurora::Drift(static_cast<double>(t), drift);
			for (int y = 0; y < H; ++y) {
				for (int x = 0; x < W; ++x) {
					lit[static_cast<size_t>(y) * W + x] = IonAurora::Light(ox + static_cast<float>(x) * 0.25f * CELL, oy + static_cast<float>(y) * 0.5f * CELL, t, drift, 0.0f, false).Light > 0.18f ? 1 : 0;
				}
			}
			for (int start = 0; start < W * H; ++start) {
				if (lit[start] != 1) {
					continue;
				}
				int x0 = W, x1 = 0, y0 = H, y1 = 0;
				stack.assign(1, start);
				lit[start] = 2;
				while (!stack.empty()) {
					int const at = stack.back();
					stack.pop_back();
					int const x = at % W;
					int const y = at / W;
					x0 = std::min(x0, x);
					x1 = std::max(x1, x);
					y0 = std::min(y0, y);
					y1 = std::max(y1, y);
					int const next[4] = { (x > 0) ? at - 1 : -1, (x < W - 1) ? at + 1 : -1, (y > 0) ? at - W : -1, (y < H - 1) ? at + W : -1 };
					for (int const n : next) {
						if (n >= 0 && lit[n] == 1) {
							lit[n] = 2;
							stack.push_back(n);
						}
					}
				}
				float const span = std::max(static_cast<float>(x1 - x0 + 1) * 0.25f, static_cast<float>(y1 - y0 + 1) * 0.5f);
				if (span > 2.0f) {
					++patches;
					long_ones += (span > 27.0f) ? 1 : 0;
					longest = std::max(longest, span);
				}
			}
		}
		std::printf("shape: of %d lit patches %d span over 27 cells (a third of a zoomed-out view), the longest %.1f cells\n", patches, long_ones, longest);
		Check(patches > 100 && long_ones * 100 < patches * 4, "under one lit patch in twenty-five is longer than a third of a zoomed-out view");
		Check(longest < 60.0f, "and none spans a zoomed-out view (two curtains may touch, none runs on)");
	}

	// No curtain runs straight across a view: along a straight line of 40 cells the light almost never stays above half a curtain's (fine rays held still).
	{
		float drift[3];
		int lines = 0, straight40 = 0, straight80 = 0;
		for (int ti = 0; ti < 3; ++ti) {
			float const t = 10.0f + static_cast<float>(ti) * 367.0f;
			IonAurora::Drift(static_cast<double>(t), drift);
			for (int i = 0; i < 6000; ++i) {
				float const ox = static_cast<float>((i * 7919) % 28800);
				float const oy = static_cast<float>((i * 104729) % 28800);
				float const angle = static_cast<float>(i % 180) * 0.0174533f;
				float const dx = std::cos(angle) * CELL;
				float const dy = std::sin(angle) * CELL;
				int run = 0;
				for (int k = 0; k <= 80; ++k) {
					if (IonAurora::Light(ox + dx * static_cast<float>(k), oy + dy * static_cast<float>(k), t, drift, 0.0f, false).Light <= 0.5f * (IonAurora::WASH_SHARE + 0.5f * IonAurora::FILAMENT_SHARE)) {
						break;
					}
					++run;
				}
				++lines;
				straight40 += (run > 40) ? 1 : 0;
				straight80 += (run > 80) ? 1 : 0;
			}
		}
		std::printf("shape: of %d straight lines, %d stay lit over 40 cells and %d over 80\n", lines, straight40, straight80);
		Check(straight40 * 100 < lines, "under one straight line in a hundred stays in a curtain for 40 cells");
		Check(straight80 * 2000 < lines, "and under one in two thousand for 80 cells: no band crosses a zoomed-out view");
	}

	// Slow life: with the fine rays held still, lit ground changes by over a third within 20 seconds, and by little in one.
	{
		double change20 = 0.0, change1 = 0.0, level = 0.0;
		int count = 0;
		float d0[3], d1[3], d20[3];
		for (int ti = 0; ti < 3; ++ti) {
			float const t = 50.0f + static_cast<float>(ti) * 350.0f;
			IonAurora::Drift(static_cast<double>(t), d0);
			IonAurora::Drift(static_cast<double>(t) + 1.0, d1);
			IonAurora::Drift(static_cast<double>(t) + 20.0, d20);
			for (int i = 0; i < 4000; ++i) {
				float const gx = static_cast<float>((i * 7919) % 28800);
				float const gy = static_cast<float>((i * 104729) % 28800);
				float const a = IonAurora::Light(gx, gy, t, d0, 0.0f, false).Light;
				float const b = IonAurora::Light(gx, gy, t + 20.0f, d20, 0.0f, false).Light;
				if (a > 0.10f || b > 0.10f) {
					change20 += std::fabs(b - a);
					change1 += std::fabs(IonAurora::Light(gx, gy, t + 1.0f, d1, 0.0f, false).Light - a);
					level += std::max(a, b);
					++count;
				}
			}
		}
		std::printf("life: lit ground changes by %.0f%% of its light in 20 s and %.1f%% in 1 s (fine rays held still)\n", 100.0 * change20 / level, 100.0 * change1 / level);
		Check(count > 1000 && change20 > 0.35 * level, "the curtains visibly move and swell within 20 seconds");
		Check(change1 < 0.10 * level, "and slowly: under 10 percent in a second");
	}

	// A surge lifts the light around the strike and nowhere else.
	{
		float drift[3];
		IonAurora::Drift(40.0, drift);
		bool ok = true;
		for (int i = 0; i < 400; ++i) {
			float const gx = static_cast<float>(i) * 211.0f;
			float const gy = static_cast<float>(i % 37) * 517.0f;
			float const calm = IonAurora::Light(gx, gy, 40.0f, drift, 0.0f, true).Light;
			float const surged = IonAurora::Light(gx, gy, 40.0f, drift, 1.0f, true).Light;
			ok = ok && std::fabs(surged - (calm * (1.0f + IonAurora::SURGE_GAIN) + IonAurora::SURGE_GLOW)) < 1.0e-4f;
		}
		Check(ok, "at the strike a full surge multiplies the light by 1 + SURGE_GAIN and adds SURGE_GLOW");
		Check(IonAurora::Surge_Local(0.0f, 0.0f) == 1.0f, "the surge is whole where the bolt landed");
		Check(IonAurora::Surge_Local(60.0f * CELL, 0.0f) < 0.01f && IonAurora::Surge_Local(0.0f, 60.0f * CELL) < 0.01f, "60 cells from the strike nothing of it is left");
		Check(IonAurora::Surge_Local(10.0f * CELL, 0.0f) > 0.8f && IonAurora::Surge_Local(25.0f * CELL, 0.0f) < 0.4f, "it covers about 25 cells around the strike");
	}

	// Colour: bands run green with amber edges, the surge is amber-white, and the storm wanders between green and amber.
	{
		float core[3], edge[3], warm_core[3], warm_edge[3];
		IonAurora::Band_Rgb(0.0f, 1.0f, core);
		IonAurora::Band_Rgb(0.0f, 0.0f, edge);
		IonAurora::Band_Rgb(1.0f, 1.0f, warm_core);
		IonAurora::Band_Rgb(1.0f, 0.0f, warm_edge);
		std::printf("colour: core %.0f, edge %.0f degrees where greenest; core %.0f, edge %.0f where warmest; surge %.0f\n", Hue(core), Hue(edge), Hue(warm_core), Hue(warm_edge),
			Hue(IonAurora::SURGE_RGB));
		Check(Hue(core) > 90.0f && Hue(edge) < Hue(core) - 15.0f, "where the storm is greenest a band has a green core and a warmer edge");
		Check(Hue(warm_edge) < 45.0f && Hue(warm_core) > Hue(warm_edge) + 10.0f, "where it is warmest the edge is amber and the core yellow");
		bool family = true;
		for (int w = 0; w <= 20; ++w) {
			for (int b = 0; b <= 20; ++b) {
				float rgb[3];
				IonAurora::Band_Rgb(static_cast<float>(w) / 20.0f, static_cast<float>(b) / 20.0f, rgb);
				family = family && In_Family(rgb);
			}
		}
		Check(family, "every band colour lies between green and amber, blue lowest");
		Check(In_Family(IonAurora::SURGE_RGB) && Hue(IonAurora::SURGE_RGB) < 50.0f && IonAurora::SURGE_RGB[2] > 0.5f, "the surge's light is amber-white");

		// One place over 20 minutes reaches both ends and moves within tens of seconds, never in a jump.
		float lo = 1.0f, hi = 0.0f, jump = 0.0f;
		double moved = 0.0;
		int steps = 0;
		float drift[3];
		IonAurora::Drift(0.0, drift);
		float prev = IonAurora::Warmth(9000.0f, 7000.0f, 0.0f, drift);
		for (int i = 1; i <= 240; ++i) {
			float const t = static_cast<float>(i) * 5.0f;
			IonAurora::Drift(static_cast<double>(t), drift);
			float const w = IonAurora::Warmth(9000.0f, 7000.0f, t, drift);
			lo = std::min(lo, w);
			hi = std::max(hi, w);
			if (i % 6 == 0) {
				moved += std::fabs(w - prev);
				prev = w;
				++steps;
			}
			float d2[3];
			IonAurora::Drift(static_cast<double>(t) + 1.0 / 60.0, d2);
			jump = std::max(jump, std::fabs(IonAurora::Warmth(9000.0f, 7000.0f, t + 1.0f / 60.0f, d2) - w));
		}
		// Across a zoomed-out view of 80 cells at one time.
		double spread = 0.0;
		int views = 0;
		for (int ti = 0; ti < 6; ++ti) {
			float const t = 30.0f + static_cast<float>(ti) * 97.0f;
			IonAurora::Drift(static_cast<double>(t), drift);
			for (int v = 0; v < 20; ++v) {
				float vlo = 1.0f, vhi = 0.0f;
				for (int x = 0; x <= 16; ++x) {
					float const w = IonAurora::Warmth((static_cast<float>(v) * 130.0f + static_cast<float>(x) * 5.0f) * CELL, static_cast<float>(v) * 70.0f * CELL, t, drift);
					vlo = std::min(vlo, w);
					vhi = std::max(vhi, w);
				}
				spread += vhi - vlo;
				++views;
			}
		}
		std::printf("warmth: one place over 20 minutes %.2f .. %.2f, mean change in 30 s %.3f, largest in 1/60 s %.5f; mean spread across 80 cells %.2f\n", lo, hi,
			moved / steps, jump, spread / views);
		Check(lo < 0.25f && hi > 0.75f, "one place goes from the green end to the amber end within 20 minutes");
		Check(moved / steps > 0.05, "its colour moves within tens of seconds");
		Check(jump < 0.002f, "and never jumps between frames");
		Check(spread / views > 0.15, "the colour differs from place to place across a zoomed-out view");
	}

	// The storm's weather light: away from a curtain the whole scene is markedly darker and coloured between green and amber, by day and at night, on any ground.
	{
		static float const none[3] = { 0.0f, 0.0f, 0.0f };
		float const earth[3] = { 0.36f, 0.30f, 0.22f };
		float const grass[3] = { 0.22f, 0.33f, 0.14f };
		float const snow[3] = { 0.62f, 0.70f, 0.81f };			// Clear daylight snow, measured in a capture.
		float const night_earth[3] = { 0.10f, 0.09f, 0.07f };
		float const night_snow[3] = { 0.275f, 0.348f, 0.495f };	// Clear night snow, measured in a capture.
		struct Case { float const * Rgb; int Free; int Current; char const * Name; };
		Case const cases[6] = { { earth, 100, 70, "earth by day" }, { grass, 100, 70, "grass by day" }, { snow, 100, 80, "snow by day" }, { earth, 100, 100, "earth, cells not darkened" },
			{ night_earth, 30, 22, "earth at night" }, { night_snow, 30, 24, "snow at night" } };
		bool coloured = true, level_day = true, level_night = true;
		for (Case const & k : cases) {
			for (int w = 0; w <= 2; ++w) {
				for (int m = 0; m < 2; ++m) {
					float out[3];
					Storm_Pixel(k.Rgb, k.Free, k.Current, 0.0f, none, out, static_cast<float>(w) * 0.5f, (m == 1) ? MISSION_TINT : nullptr);
					float const bg = (out[2] / out[1]) / (k.Rgb[2] / k.Rgb[1]);
					float const level = Luma(out) / Luma(k.Rgb);
					if (w == 1) {
						std::printf("unlit %-26s %-12s blue over green %.3f of clear's, level %.3f of clear\n", k.Name, (m == 1) ? "mission tint" : "no tint", bg, level);
					}
					coloured = coloured && bg < 0.75f && out[2] / out[0] < 0.80f * k.Rgb[2] / k.Rgb[0];
					if (k.Free >= 85) {
						level_day = level_day && level >= 0.55f && level <= 0.68f;
					} else {
						level_night = level_night && level >= 0.78f && level <= 0.90f;
					}
				}
			}
		}
		Check(coloured, "unlit ground is coloured: blue falls under three quarters of its clear share against green and under four fifths against red");
		Check(level_day, "by day unlit ground is at 55 to 68 percent of clear daylight: markedly darker");
		Check(level_night, "at night unlit ground is at 78 to 90 percent of a clear night");

		// The colour itself lies between green and amber wherever the storm's warmth is, with the mission tint and without one.
		{
			bool family = true, level = true;
			float amber[3], mission[3];
			static int const neutral_tint[3] = { 100, 100, 100 };
			static int const cool_tint[3] = { 81, 81, 100 };
			IonAurora::Grade_Amber(neutral_tint, amber);
			IonAurora::Grade_Amber(MISSION_TINT, mission);
			for (int w = 0; w <= 10; ++w) {
				float a[3], b[3];
				IonAurora::Grade(static_cast<float>(w) / 10.0f, 1.0f, amber, a);
				IonAurora::Grade(static_cast<float>(w) / 10.0f, 1.0f, mission, b);
				family = family && In_Family(a) && In_Family(b);
				level = level && std::fabs(Luma(a) - 1.0f) < 1.0e-4f && std::fabs(Luma(b) - 1.0f) < 1.0e-4f;
			}
			Check(family, "the storm's colour lies between green and amber, blue lowest, everywhere and on a map with the stock mission tint");
			Check(level, "the colour is at luma 1: the dim alone sets how dark the storm is");
			float end[3], cool[3], grey[3];
			IonAurora::Grade(1.0f, 1.0f, mission, end);
			Check(std::fabs(end[0] / end[1] - 162.0f / 125.0f) < 1.0e-3f && std::fabs(end[2] / end[1] - 34.0f / 125.0f) < 1.0e-3f, "at its amber end and full share the colour is the map's own ion tint");
			IonAurora::Grade_Amber(cool_tint, cool);
			IonAurora::Grade_Amber(neutral_tint, grey);
			Check(Hue(cool) < 50.0f && cool[0] == grey[0] && cool[2] == grey[2], "a map with a blue ion tint or none gets the stock amber: never a cool grey storm");
			float off[3];
			IonAurora::Grade(0.5f, IonAurora::Grade_Share(0.0f), amber, off);
			Check(off[0] == 1.0f && off[1] == 1.0f && off[2] == 1.0f, "without a storm the scene keeps its colour");
		}

		// Whatever the ground and the hour, no channel of the storm's picture away from the aurora is brighter than the same pixel in clear weather.
		float worst = 0.0f;
		for (int free = 20; free <= 200; free += 20) {
			for (int current = free / 4; current <= free; current += std::max(free / 8, 1)) {
				for (int r = 0; r <= 5; ++r) {
					for (int g = 0; g <= 5; ++g) {
						for (int b = 0; b <= 5; ++b) {
							float const c[3] = { static_cast<float>(r) / 5.0f, static_cast<float>(g) / 5.0f, static_cast<float>(b) / 5.0f };
							for (int m = 0; m < 4; ++m) {
								float out[3];
								Storm_Pixel(c, free, current, 0.0f, none, out, (m & 1) ? 1.0f : 0.0f, (m & 2) ? MISSION_TINT : nullptr);
								for (int i = 0; i < 3; ++i) {
									worst = std::max(worst, out[i] - c[i]);
								}
							}
						}
					}
				}
			}
		}
		std::printf("grade: largest rise of a channel over the same pixel in clear weather %.5f\n", worst);
		Check(worst <= 1.0e-5f, "away from the aurora no channel of the storm picture is brighter than the same pixel in clear weather");
	}

	// The bench tuning value scales colour, darkness and aurora together.
	{
		static float const none[3] = { 0.0f, 0.0f, 0.0f };
		float const earth[3] = { 0.30f, 0.25f, 0.18f };
		float green[3];
		IonAurora::Band_Rgb(0.0f, 1.0f, green);
		float const day_dim = IonAurora::Day_Dim(50, 87);
		float prev_level = 2.0f, prev_blue = 2.0f, prev_lift = 0.0f;
		bool ordered = true;
		float const tunes[3] = { 0.6f, 1.0f, 1.5f };
		for (float const tune : tunes) {
			float unlit[3], lit[3];
			Storm_Pixel(earth, 100, 70, 0.0f, none, unlit, 0.75f, MISSION_TINT, day_dim, tune);
			Storm_Pixel(earth, 100, 70, IonAurora::WASH_SHARE, green, lit, 0.75f, MISSION_TINT, day_dim, tune);
			float const level = Luma(unlit) / Luma(earth);
			float const blue = (unlit[2] / unlit[1]) / (earth[2] / earth[1]);
			float const lift = Luma(lit) / Luma(unlit);
			std::printf("strength %.1f: unlit earth by day %.3f of clear, blue over green %.3f of clear's, a curtain lifts it %.2f times\n", tune, level, blue, lift);
			ordered = ordered && level < prev_level - 0.05f && blue < prev_blue - 0.05f && lift > prev_lift + 0.1f;
			prev_level = level;
			prev_blue = blue;
			prev_lift = lift;
		}
		Check(ordered, "a higher strength gives a darker, more coloured scene and a stronger aurora");
		Check(std::fabs(day_dim - 50.0f / 87.0f) < 1.0e-5f && IonAurora::Day_Dim(100, 100) == IonAurora::DIM_DAY && IonAurora::Day_Dim(20, 100) == IonAurora::DIM_MAP_LO
			&& IonAurora::Day_Dim(90, 100) == IonAurora::DIM_MAP_HI, "the day's dim is the map's storm ambient over its ambient within limits, DIM_DAY where it authors none");
		Check(IonAurora::Storm_Dim(100, 0.5f, 10.0f) == IonAurora::DIM_FLOOR, "no strength darkens the picture below DIM_FLOOR");
	}

	// Under a curtain the ground is lit: brighter than in clear weather, in the light's colour, without blowing out.
	{
		static float const none[3] = { 0.0f, 0.0f, 0.0f };
		float const peak = IonAurora::WASH_SHARE + IonAurora::FILAMENT_SHARE * 1.15f;
		float const earth[3] = { 0.30f, 0.25f, 0.18f };
		float green[3], amber[3], lit[3], unlit[3], warm_lit[3], streak[3];
		IonAurora::Band_Rgb(0.0f, 1.0f, green);
		IonAurora::Band_Rgb(1.0f, 0.0f, amber);
		Storm_Pixel(earth, 100, 70, IonAurora::WASH_SHARE, green, lit);
		Storm_Pixel(earth, 100, 70, IonAurora::WASH_SHARE, amber, warm_lit);
		Storm_Pixel(earth, 100, 70, peak, green, streak);
		Storm_Pixel(earth, 100, 70, 0.0f, none, unlit);
		std::printf("day: earth unlit %.2f, under the middle of a curtain %.2f (amber %.2f), under its brightest ray %.2f of clear daylight\n", Luma(unlit) / Luma(earth), Luma(lit) / Luma(earth),
			Luma(warm_lit) / Luma(earth), Luma(streak) / Luma(earth));
		Check(Luma(lit) > 1.6f * Luma(unlit) && Luma(warm_lit) > 1.6f * Luma(unlit), "by day earth under the middle of a curtain is over 1.6 times as bright as the storm's ground beside it");
		Check(Luma(lit) > 1.05f * Luma(earth) && Luma(lit) < 1.35f * Luma(earth) && Luma(streak) < 1.60f * Luma(earth), "that is 5 to 35 percent over clear daylight, under its brightest ray under 60");
		// A third of a curtain's light (where the 90th percentile of a view lies) already stands out from the storm's ground.
		float third[3];
		Storm_Pixel(earth, 100, 70, 0.34f, green, third);
		Check(Luma(third) > 1.4f * Luma(unlit), "light of a third of full strength, as a tenth of any view has, lifts earth by two fifths over the storm's ground");
		Check(lit[1] / unlit[1] > 1.8f && lit[1] / unlit[1] > lit[0] / unlit[0] + 0.3f, "earth under a green curtain gains over four fifths in green and clearly less in red");
		Check(warm_lit[0] / unlit[0] > warm_lit[2] / unlit[2] + 0.4f, "under an amber one it gains most in red and least in blue");

		// At night.
		float const night_earth[3] = { 0.10f, 0.09f, 0.07f };
		float n_lit[3], n_third[3], n_unlit[3];
		Storm_Pixel(night_earth, 30, 22, IonAurora::WASH_SHARE, green, n_lit);
		Storm_Pixel(night_earth, 30, 22, 0.34f, green, n_third);
		Storm_Pixel(night_earth, 30, 22, 0.0f, none, n_unlit);
		std::printf("night: earth under the middle of a curtain %.2f, under a third of that light %.2f of the storm's ground beside it\n", Luma(n_lit) / Luma(n_unlit), Luma(n_third) / Luma(n_unlit));
		Check(Luma(n_third) > 1.5f * Luma(n_unlit) && Luma(n_third) < 2.0f * Luma(n_unlit), "at night light of a third of full strength lifts earth 1.5 to 2 times over the storm's ground");
		Check(Luma(n_lit) < 2.4f * Luma(n_unlit), "and the middle of a curtain by under 2.4 times");
		Check(IonAurora::LIGHT_ADD * peak * (1.0f + IonAurora::NIGHT_GAIN) < 0.07f, "on black the aurora adds under 7 percent of full light: a glow in the air, not paint");

		// Snow: the same light on snow that keeps its own colour; bright snow is not blown out and not lime.
		float const snow[3] = { 0.62f, 0.70f, 0.81f };
		float const white[3] = { 0.90f, 0.92f, 0.95f };
		float const night_snow[3] = { 0.275f, 0.348f, 0.495f };
		bool below = true, lifted = true, night_ok = true;
		float greenest = 0.0f, warmest = 0.0f;
		float snow_unlit[3], white_unlit[3], n_snow_unlit[3];
		Storm_Pixel(snow, 100, 80, 0.0f, none, snow_unlit);
		Storm_Pixel(white, 100, 80, 0.0f, none, white_unlit);
		Storm_Pixel(night_snow, 30, 24, 0.0f, none, n_snow_unlit);
		for (int w = 0; w <= 10; ++w) {
			for (int b = 0; b <= 10; ++b) {
				float rgb[3], band[3], top[3], third_snow[3], n_band[3];
				IonAurora::Band_Rgb(static_cast<float>(w) / 10.0f, static_cast<float>(b) / 10.0f, rgb);
				Storm_Pixel(snow, 100, 80, IonAurora::WASH_SHARE, rgb, band);
				Storm_Pixel(snow, 100, 80, 0.34f, rgb, third_snow);
				Storm_Pixel(white, 100, 80, peak, rgb, top);
				Storm_Pixel(night_snow, 30, 24, IonAurora::WASH_SHARE, rgb, n_band);
				below = below && Luma(top) < 1.0f * Luma(white) && top[1] < 1.0f && top[2] < 1.0f;
				lifted = lifted && Luma(third_snow) > 1.25f * Luma(snow_unlit) && Luma(band) > 1.4f * Luma(snow_unlit);
				greenest = std::max(greenest, std::max(band[1] / band[0] / (snow_unlit[1] / snow_unlit[0]), n_band[1] / n_band[0] / (n_snow_unlit[1] / n_snow_unlit[0])));
				warmest = std::max(warmest, std::max(band[0] / band[1] / (snow_unlit[0] / snow_unlit[1]), n_band[0] / n_band[1] / (n_snow_unlit[0] / n_snow_unlit[1])));
				night_ok = night_ok && Luma(n_band) > 1.4f * Luma(n_snow_unlit) && Luma(n_band) < 1.8f * Luma(n_snow_unlit);
			}
		}
		std::printf("snow: under a curtain green over red rises by at most %.3f times over the storm's snow, red over green by at most %.3f\n", greenest, warmest);
		Check(below, "the whitest snow under the brightest ray by day stays under its clear daylight level, green and blue under full light");
		Check(lifted, "snow by day under a curtain is over two fifths brighter than the storm's snow beside it");
		Check(greenest < 1.25f && warmest < 1.25f, "the aurora shifts the storm's snow toward green or amber by under a quarter");
		Check(night_ok, "snow at night under a curtain is 1.4 to 1.8 times as bright as the storm's snow beside it");
	}

	// Firelight takes none of the exposure's gain: a fire's pool in a storm is no brighter than the same pool in clear weather.
	{
		Check(IonAurora::Fire_Hold(0.85f, 0.20f) == 1.0f && IonAurora::Fire_Hold(0.70f, 0.22f) == 1.0f, "an orange pool counts as firelight in full");
		Check(IonAurora::Fire_Hold(0.25f, 0.15f) == 0.0f && IonAurora::Fire_Hold(0.42f, 0.25f) == 0.0f, "daylight earth as the storm's cells show it does not");
		Check(IonAurora::Fire_Hold(0.525f, 0.29f) < 0.05f, "desert sand hardly");
		Check(IonAurora::Fire_Hold(0.60f, 0.62f) == 0.0f && IonAurora::Fire_Hold(0.95f, 0.90f) == 0.0f, "snow and white light not at all");
		// A fire adds light L to ground the storm's cells show at 70 percent: clear shows ground + L.
		static float const none[3] = { 0.0f, 0.0f, 0.0f };
		float const ground[3] = { 0.36f, 0.30f, 0.22f };
		float const fire[3] = { 0.50f, 0.26f, 0.06f };
		float worst = 0.0f, core = 0.0f;
		for (int k = 0; k <= 30; ++k) {
			float const strength = static_cast<float>(k) / 20.0f;
			float clear[3], cells[3], out[3];
			for (int i = 0; i < 3; ++i) {
				clear[i] = std::min(ground[i] + fire[i] * strength, 1.0f);
				// Storm_Pixel scales its input by 70 of 100; the fire's light is not scaled by the cells.
				cells[i] = std::min((ground[i] * 0.70f + fire[i] * strength) / 0.70f, 1.0f / 0.70f);
			}
			Storm_Pixel(cells, 100, 70, 0.0f, none, out);
			float const over = Luma(out) / Luma(clear);
			worst = std::max(worst, over);
			if (clear[0] >= 0.75f) {
				core = std::max(core, over);
			}
		}
		std::printf("fire: a pool by day in a storm over the same pool in clear weather, at most %.3f; where clear shows red at 0.75 or more %.3f\n", worst, core);
		Check(core <= 1.0f + 1.0e-4f, "the bright part of a fire's pool is no brighter in a storm than in clear weather");
		Check(worst <= 1.06f, "and its dim rim by under 6 percent");
	}

	// Lightning in an ion storm: real flashes, as strong as a plain storm's by day and at night.
	{
		Check(IonAurora::Flash_Far(100, 0.0f) == 1.0f && IonAurora::Flash_Near(100, 0.0f) == 1.0f, "without an ion storm a flash is a plain storm's");
		Check(std::fabs(IonAurora::Flash_Far(100, 1.0f) - IonAurora::FLASH_FAR_DAY) < 1.0e-6f && std::fabs(IonAurora::Flash_Far(20, 1.0f) - IonAurora::FLASH_FAR_NIGHT) < 1.0e-6f,
			"in a full ion storm the far lift is FLASH_FAR_DAY by day and FLASH_FAR_NIGHT at night");
		Check(IonAurora::Flash_Far(100, 1.0f) == 1.0f && IonAurora::Flash_Far(20, 1.0f) == 1.0f, "a flash lifts the whole view as much as a plain storm's, by day and at night");
		Check(IonAurora::Flash_Near(100, 1.0f) == 1.0f && IonAurora::Flash_Near(20, 1.0f) == 1.0f && IonAurora::FLASH_RADIUS == 1.0f, "the strike's own glow is as strong and reaches as far as a plain storm's");
	}

	// No repeat in space: a patch moved by 60 to 1000 cells along either axis or the diagonal is a different picture.
	{
		std::vector<float> const base = Patch(3000.0f, 5000.0f, 20.0f);
		float worst = 0.0f;
		for (int lag = 60; lag <= 1000; lag += 20) {
			float const d = static_cast<float>(lag) * CELL;
			worst = std::max(worst, std::fabs(Correlation(base, Patch(3000.0f + d, 5000.0f, 20.0f))));
			worst = std::max(worst, std::fabs(Correlation(base, Patch(3000.0f, 5000.0f + d, 20.0f))));
			worst = std::max(worst, std::fabs(Correlation(base, Patch(3000.0f + d, 5000.0f + d, 20.0f))));
		}
		std::printf("space: worst correlation with a moved patch %.3f\n", worst);
		Check(worst < 0.60f, "no patch repeats within 1000 cells");
		Check(Correlation(base, Patch(3000.0f + CELL, 5000.0f, 20.0f)) > 0.9f, "a cell away the picture is nearly the same");
		// No hard edge anywhere: the light's steepest step over a quarter of a cell, along either axis.
		float step = 0.0f;
		float drift[3];
		IonAurora::Drift(20.0, drift);
		for (int row = 0; row < 100; ++row) {
			float prev_x = 0.0f, prev_y = 0.0f;
			for (int i = 0; i < 1600; ++i) {
				float const along = static_cast<float>(i) * 0.25f * CELL;
				float const across = static_cast<float>(row) * 3.0f * CELL;
				float const lx = IonAurora::Light(along, across, 20.0f, drift, 0.0f, true).Light;
				float const ly = IonAurora::Light(across, along, 20.0f, drift, 0.0f, true).Light;
				if (i > 0) {
					step = std::max(step, std::max(std::fabs(lx - prev_x), std::fabs(ly - prev_y)));
				}
				prev_x = lx;
				prev_y = ly;
			}
		}
		std::printf("space: steepest step of the light over a quarter of a cell %.3f\n", step);
		Check(step < 0.13f, "no hard edge: the light never rises by more than a fifth of its range within a quarter of a cell");
	}

	// No repeat in time: the same patch 1 to 20 minutes later is a different picture, and a second later nearly the same.
	{
		std::vector<float> const base = Patch(3000.0f, 5000.0f, 100.0f);
		float worst = 0.0f;
		for (int dt = 60; dt <= 1200; dt += 15) {
			worst = std::max(worst, std::fabs(Correlation(base, Patch(3000.0f, 5000.0f, 100.0f + static_cast<float>(dt)))));
		}
		std::printf("time: worst correlation with the same patch 1 to 20 minutes later %.3f\n", worst);
		Check(worst < 0.60f, "the picture does not come back within 20 minutes");
		Check(Correlation(base, Patch(3000.0f, 5000.0f, 101.0f)) > 0.9f, "a second later the picture is nearly the same (slow)");
	}

	// Steady from frame to frame, also ten hours into a session (the clock is a float of seconds).
	{
		float worst = 0.0f;
		float const starts[3] = { 5.0f, 3600.0f, 36000.0f };
		for (float const start : starts) {
			for (int i = 0; i < 300; ++i) {
				float const gx = static_cast<float>(i) * 173.0f;
				float const gy = static_cast<float>((i * 7) % 300) * 91.0f;
				float prev = Light_At(gx, gy, start);
				for (int f = 1; f <= 30; ++f) {
					float const now = Light_At(gx, gy, start + static_cast<float>(f) / 60.0f);
					worst = std::max(worst, std::fabs(now - prev));
					prev = now;
				}
			}
		}
		std::printf("frames: largest change of the light in 1/60 s %.4f\n", worst);
		Check(worst < 0.01f, "the light never jumps between frames, ten hours in included");
	}

	// The drifting parameters stay in range and move slowly.
	{
		bool ok = true;
		float step = 0.0f;
		float prev[3];
		IonAurora::Drift(0.0, prev);
		for (int i = 1; i < 20000; ++i) {
			float d[3];
			IonAurora::Drift(static_cast<double>(i) * 0.1, d);
			ok = ok && d[0] >= -0.21f && d[0] <= 0.91f && d[1] >= 0.19f && d[1] <= 0.81f && d[2] >= 0.74f && d[2] <= 1.26f;
			for (int c = 0; c < 3; ++c) {
				step = std::max(step, std::fabs(d[c] - prev[c]));
				prev[c] = d[c];
			}
		}
		Check(ok, "heading, warmth and activity stay in range");
		Check(step < 0.01f, "they change by under 0.01 in a tenth of a second");
	}

	// The heading turns the field about the map's origin: ground 300 cells away must not sweep faster than the wash drifts.
	{
		float turn = 0.0f;
		float prev[3];
		IonAurora::Drift(0.0, prev);
		for (int i = 1; i < 14400; ++i) {
			float d[3];
			IonAurora::Drift(static_cast<double>(i) * 0.5, d);
			turn = std::max(turn, std::fabs(d[0] - prev[0]) / 0.5f);
			prev[0] = d[0];
		}
		float const sweep = turn * 300.0f * CELL;
		std::printf("heading: fastest turn %.5f rad/s, sweep 300 cells out %.1f px/s\n", turn, sweep);
		Check(sweep < IonAurora::DRIFT * IonAurora::SCALE_PX * 2.0f, "far ground sweeps under twice the curtains' own drift");
	}

	// Exposure.
	{
		Check(std::fabs(IonAurora::Exposure_Gain(100, 60, 0.85f, 1.0f, 2.2f) - 100.0f / 60.0f * 0.85f) < 1.0e-4f, "a storm ambient of 60 under 100 is lifted to 85 percent");
		Check(IonAurora::Exposure_Gain(100, 60, 0.85f, 0.0f, 2.2f) == 1.0f, "no storm: no gain");
		Check(std::fabs(IonAurora::Exposure_Gain(100, 100, 0.85f, 1.0f, 2.2f) - 0.85f) < 1.0e-5f, "cells not yet darkened are dimmed to 85 percent");
		Check(std::fabs(IonAurora::Exposure_Gain(100, 20, 0.85f, 1.0f, 2.2f) - 2.2f * 0.85f) < 1.0e-4f, "the lift of the storm's ambient is capped");
		Check(std::fabs(IonAurora::Exposure_Gain(60, 100, 0.85f, 1.0f, 2.2f) - 0.85f) < 1.0e-5f, "cells brighter than the storm-free level are not lifted");
		bool monotone = true, kept = true, lifted = true;
		for (float g = 1.0f; g <= 2.2f; g += 0.1f) {
			float prev = -1.0f;
			for (int i = 0; i <= 100; ++i) {
				float const c = static_cast<float>(i) / 100.0f;
				float const e = IonAurora::Expose(c, g);
				monotone = monotone && e > prev;
				lifted = lifted && e >= c - 1.0e-6f && e <= 1.0f + 1.0e-6f;
				prev = e;
			}
			kept = kept && std::fabs(IonAurora::Expose(1.0f, g) - 1.0f) < 1.0e-6f && IonAurora::Expose(0.0f, g) == 0.0f;
		}
		Check(monotone, "the exposure curve keeps the order of tones");
		Check(kept, "the exposure curve keeps black at black and full light at full light");
		Check(lifted, "a gain above 1 never darkens a tone and never passes full light");
		Check(std::fabs(IonAurora::Expose(0.1f, 1.5f) / 0.1f - 1.5f) < 0.08f, "dark tones take nearly the whole gain");
		Check(std::fabs(IonAurora::Expose(0.4f, 0.85f) - 0.34f) < 1.0e-6f, "a gain under 1 is a plain multiply");
	}

	// How dark the storm is, by day and at night.
	{
		float const dim_night = 1.0f - (1.0f - IonAurora::DIM_DAY) * IonAurora::DIM_NIGHT_SHARE;
		Check(std::fabs(IonAurora::Storm_Dim(100) - IonAurora::DIM_DAY) < 1.0e-6f && std::fabs(IonAurora::Storm_Dim(200) - IonAurora::DIM_DAY) < 1.0e-6f, "by day the storm shows the ground at DIM_DAY");
		Check(std::fabs(IonAurora::Storm_Dim(30) - dim_night) < 1.0e-6f && std::fabs(IonAurora::Storm_Dim(0) - dim_night) < 1.0e-6f, "at night it takes DIM_NIGHT_SHARE of the day's darkening");
		Check(IonAurora::DIM_DAY >= 0.55f && IonAurora::DIM_DAY <= 0.70f, "a storm by day leaves 55 to 70 percent of clear daylight: markedly darker");
		Check(dim_night >= 0.80f && dim_night <= 0.90f, "a storm at night leaves 80 to 90 percent of a clear night");
		bool ordered = true, capped = true;
		for (int a = 0; a <= 200; ++a) {
			ordered = ordered && IonAurora::Storm_Dim(a + 1) <= IonAurora::Storm_Dim(a) + 1.0e-6f;
			capped = capped && IonAurora::Storm_Dim(a) <= dim_night + 1.0e-6f && IonAurora::Storm_Dim(a) >= IonAurora::DIM_DAY - 1.0e-6f;
		}
		Check(ordered, "the dim falls steadily from night to day");
		Check(capped, "the dim stays between day's and night's and never lifts the ground");
		// Ground lit by the scenario ambient: clear shows c, the storm's cells show c * current / storm_free, then the exposure.
		float worst = 0.0f;
		for (int storm_free = 20; storm_free <= 200; storm_free += 5) {
			for (int current = 6; current <= storm_free; current += 2) {
				for (float share = 0.0f; share <= 1.0f; share += 0.25f) {
					float const gain = IonAurora::Exposure_Gain(storm_free, current, IonAurora::Storm_Dim(storm_free), share, 2.2f);
					for (int i = 1; i <= 50; ++i) {
						float const c = static_cast<float>(i) / 50.0f;
						float const storm = IonAurora::Expose(c * static_cast<float>(current) / static_cast<float>(storm_free), gain);
						worst = std::max(worst, storm / c / std::max(IonAurora::Storm_Dim(storm_free), 1.0f));
					}
				}
			}
		}
		std::printf("exposure: brightest storm ground over the same ground without a storm, over the dim where it lifts %.3f\n", worst);
		Check(worst <= 1.0f + 1.0e-5f, "the storm's exposure never shows ground brighter than the same ground without a storm");

		Check(IonAurora::Aurora_Gain(100) == 1.0f && std::fabs(IonAurora::Aurora_Gain(20) - (1.0f + IonAurora::NIGHT_GAIN)) < 1.0e-6f, "the aurora's strength at night is 1 + NIGHT_GAIN");
		Check(IonAurora::Tiberium_Share(100, 0.0f) == 1.0f && IonAurora::Tiberium_Share(20, 0.0f) == 1.0f, "no storm leaves Tiberium as it is");
		Check(std::fabs(IonAurora::Tiberium_Share(100, 1.0f) - IonAurora::TIBERIUM_DAY) < 1.0e-6f && std::fabs(IonAurora::Tiberium_Share(20, 1.0f) - IonAurora::TIBERIUM_NIGHT) < 1.0e-6f,
			"a full storm dims Tiberium a little by day and more at night");
		bool halo = true;
		for (int a = 0; a <= 200; a += 5) {
			halo = halo && IonAurora::Tiberium_Share(a, 1.0f) * std::min(IonAurora::Storm_Dim(a), 1.0f) >= 0.50f;
		}
		Check(halo, "Tiberium's haze and light dim with the ground and keep at least half of their clear strength at any hour");
	}

	std::printf("%s\n", (Failures == 0) ? "ionaurora: all checks passed" : "ionaurora: FAILED");
	return (Failures == 0) ? 0 : 1;
}
