/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>

/*
 * HDR10 output (bgfxbackend.cpp, shaders/fs_present_hdr10.sc): the settings and the encoding, with no
 * engine types, so they can be tested alone. Presentation only. The finished SDR frame is shown at paper
 * white: sRGB decoded, scaled so SDR white is paper white, converted from BT.709 to BT.2020 primaries and
 * written with the SMPTE ST 2084 (PQ) curve. World pixels above KNEE may be raised towards the peak.
 * fs_present_hdr10.sc computes exactly this; keep the two in step.
 */
namespace HdrEncode
{
	enum Mode : int
	{
		MODE_AUTO = 0,		// HDR10 while the window's display is in HDR mode.
		MODE_ON = 1,		// HDR10 whatever the display reports.
		MODE_OFF = 2,		// Always the 8-bit SDR back buffer.
		MODE_COUNT = 3
	};

	constexpr float PQ_MAX_NITS = 10000.0f;
	constexpr float PQ_M1 = 2610.0f / 16384.0f;
	constexpr float PQ_M2 = 2523.0f / 4096.0f * 128.0f;
	constexpr float PQ_C1 = 3424.0f / 4096.0f;
	constexpr float PQ_C2 = 2413.0f / 4096.0f * 32.0f;
	constexpr float PQ_C3 = 2392.0f / 4096.0f * 32.0f;

	// SDR linear level (of white) above which a world pixel is raised towards the peak.
	constexpr float KNEE = 0.75f;
	// Snow theatre keeps diffuse snow below blowout by raising the knee and capping highlight ratio.
	constexpr float SNOW_KNEE = 0.90f;
	constexpr float SNOW_MAX_RATIO = 1.45f;

	inline float Effective_Knee(bool snow)
	{
		return snow ? SNOW_KNEE : KNEE;
	}

	inline float Effective_Peak(float paper_white, float peak, bool snow)
	{
		if (peak <= paper_white) {
			return paper_white;
		}
		return snow ? std::min(peak, paper_white * SNOW_MAX_RATIO) : peak;
	}

	constexpr float DEFAULT_PAPER_WHITE = 200.0f;	// When Windows reports no SDR white level.
	constexpr float DEFAULT_PEAK = 1000.0f;		// When the display reports no peak.
	constexpr float MIN_PAPER_WHITE = 80.0f;
	constexpr float MAX_PAPER_WHITE = 1000.0f;

	// Setting values offered on the options screen. Paper white 0 = Windows' SDR content brightness;
	// peak 0 = what the display reports, -1 = no highlight expansion.
	constexpr int PAPER_WHITE_CHOICES[] = { 0, 80, 100, 120, 160, 200, 240, 280, 320, 400 };
	constexpr int PEAK_CHOICES[] = { -1, 0, 400, 600, 800, 1000, 1500, 2000, 4000 };
	constexpr int PEAK_OFF = -1;
	constexpr int PEAK_DISPLAY = 0;
	// Default of [Video] HdrPeakBrightness: the display's reported peak. The expansion lifts any world pixel
	// at sRGB 225 or more (snow fields, pale concrete, glows), not only emissive highlights; the owner chose
	// it on (2026-12-10). A lightning flash never lifts a pixel more than it was lifted before the flash
	// (Expand_Flashed).
	constexpr int DEFAULT_PEAK_SETTING = PEAK_DISPLAY;

	inline bool Wanted(int mode, bool display_hdr, bool renderer_ok)
	{
		if (!renderer_ok) {
			return(false);
		}
		switch (mode) {
			case MODE_ON: return(true);
			case MODE_OFF: return(false);
			default: return(display_hdr);
		}
	}

	inline float Paper_White(int setting, float system_white)
	{
		float const nits = setting > 0 ? float(setting) : (system_white > 0.0f ? system_white : DEFAULT_PAPER_WHITE);
		return(std::clamp(nits, MIN_PAPER_WHITE, MAX_PAPER_WHITE));
	}

	// The brightest a world highlight may become; never below paper white (no expansion at paper white).
	inline float Peak(int setting, float display_peak, float paper_white)
	{
		float nits = paper_white;
		if (setting > 0) {
			nits = float(setting);
		} else if (setting == 0) {
			nits = display_peak > 0.0f ? display_peak : DEFAULT_PEAK;
		}
		return(std::clamp(nits, paper_white, PQ_MAX_NITS));
	}

	/*
	 * Steps a choice list in the order of the level each choice gives (level(choice) in nits), from the entry nearest
	 * to value, wrapping at the ends. A choice that follows the system (paper white 0, peak 0) sits at the level the
	 * system gives, so one step from it goes to the next brighter or dimmer level, not to the far end of the list.
	 * Equal levels keep the list's order.
	 */
	template<int N, typename Level>
	inline int Step_By_Level(int const (&choices)[N], int value, int direction, Level level)
	{
		int order[N];
		for (int i = 0; i < N; i++) {
			order[i] = i;
		}
		std::stable_sort(order, order + N, [&](int a, int b) { return(level(choices[a]) < level(choices[b])); });
		int at = -1;
		for (int k = 0; k < N && at < 0; k++) {
			if (choices[order[k]] == value) {
				at = k;
			}
		}
		if (at < 0) {
			float const want = level(value);
			at = 0;
			for (int k = 1; k < N; k++) {
				if (std::fabs(level(choices[order[k]]) - want) < std::fabs(level(choices[order[at]]) - want)) {
					at = k;
				}
			}
		}
		return(choices[order[(at + (direction < 0 ? N - 1 : 1)) % N]]);
	}

	// The options page's paper white row: Windows' white (system_white, 0 when unknown) sits where its level is.
	inline int Step_Paper_White(int value, int direction, float system_white)
	{
		return(Step_By_Level(PAPER_WHITE_CHOICES, value, direction, [&](int c) { return(Paper_White(c, system_white)); }));
	}

	// The options page's peak row: Off first (nothing raised), the display's peak where its level is.
	inline int Step_Peak(int value, int direction, float display_peak, float paper_white)
	{
		return(Step_By_Level(PEAK_CHOICES, value, direction,
			[&](int c) { return(c < 0 ? 0.0f : Peak(c, display_peak, paper_white)); }));
	}

	inline float Srgb_To_Linear(float c)
	{
		return(c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f));
	}

	inline float Linear_To_Srgb(float l)
	{
		return(l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f);
	}

	inline float Pq_Encode(float nits)
	{
		float const y = std::clamp(nits / PQ_MAX_NITS, 0.0f, 1.0f);
		float const ym = std::pow(y, PQ_M1);
		return(std::pow((PQ_C1 + PQ_C2 * ym) / (1.0f + PQ_C3 * ym), PQ_M2));
	}

	inline float Pq_Decode(float code)
	{
		float const e = std::pow(std::clamp(code, 0.0f, 1.0f), 1.0f / PQ_M2);
		float const y = std::pow(std::max(e - PQ_C1, 0.0f) / (PQ_C2 - PQ_C3 * e), 1.0f / PQ_M1);
		return(y * PQ_MAX_NITS);
	}

	inline void Bt709_To_Bt2020(float const in[3], float out[3])
	{
		out[0] = 0.6274040f * in[0] + 0.3292820f * in[1] + 0.0433136f * in[2];
		out[1] = 0.0690970f * in[0] + 0.9195400f * in[1] + 0.0113612f * in[2];
		out[2] = 0.0163916f * in[0] + 0.0880132f * in[1] + 0.8955950f * in[2];
	}

	/*
	 * The level, in units of paper white, a world pixel whose brightest linear channel is m is shown at.
	 * Below the knee nothing changes; above it the level rises smoothly (same slope at the knee) to the
	 * effective peak at m = 1. world is 0 for the interface (never raised) up to 1 for a pixel wholly of the world.
	 */
	inline float Expand(float m, float world, float paper_white, float peak, bool snow = false)
	{
		float const knee = Effective_Knee(snow);
		float const eff_peak = Effective_Peak(paper_white, peak, snow);
		if (m <= knee || world <= 0.0f || eff_peak <= paper_white) {
			return(m);
		}
		float const t = std::min((m - knee) / (1.0f - knee), 1.0f);
		return(m + std::clamp(world, 0.0f, 1.0f) * (eff_peak / paper_white - 1.0f) * t * t);
	}

	/*
	 * A pixel under a lightning flash (the storm's multiplying flash, the sky flash of an atmosphere event):
	 * m is its brightest linear channel now, m_before the same channel just before the flash was drawn. It
	 * is lifted by the lesser of the ratio it had before the flash and the ratio it has now (the ratio grows
	 * with the value, so that is the ratio of the lesser value), and never above the peak. So a flash that
	 * turns the ground white in SDR shows that white at paper white, as in SDR, a pixel that was already
	 * lifted keeps its lift through the flash, and a pixel something darkened after the copy (the soft
	 * shroud, a blended edge of the zoom) is never lifted by its brighter past. With m_before == m this is
	 * Expand.
	 */
	inline float Expand_Flashed(float m, float m_before, float world, float paper_white, float peak, bool snow = false)
	{
		// m * (Expand(m_before) / m_before), written as m plus a lift that is exactly 0 where world == 0, as
		// fs_present_hdr10.sc does (a ratio m_before / m_before is not exactly 1 on every GPU).
		m_before = std::min(m_before, m);
		if (m_before <= 0.0f) {
			return(m);
		}
		float const eff_peak = Effective_Peak(paper_white, peak, snow);
		float const lift = Expand(m_before, world, paper_white, peak, snow) - m_before;
		return(std::max(m, std::min(m + m * lift / m_before, std::max(eff_peak / paper_white, 1.0f))));
	}

	// One 8-bit SDR pixel to its three PQ code values (0 to 1), as the encode pass writes them.
	inline void Encode_Pixel(int r8, int g8, int b8, float world, float paper_white, float peak, float out[3], bool snow = false)
	{
		float lin[3] = { Srgb_To_Linear(r8 / 255.0f), Srgb_To_Linear(g8 / 255.0f), Srgb_To_Linear(b8 / 255.0f) };
		float const m = std::max(lin[0], std::max(lin[1], lin[2]));
		if (m > 0.0f) {
			float const scale = Expand(m, world, paper_white, peak, snow) / m;
			for (float & c : lin) {
				c *= scale;
			}
		}
		float wide[3];
		Bt709_To_Bt2020(lin, wide);
		for (int i = 0; i < 3; i++) {
			out[i] = Pq_Encode(wide[i] * paper_white);
		}
	}
}
