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
#include <cstdint>

/*
 * Sky clouds: a thin layer of high cloud between the player's eye and the battlefield, largely see-through, drawn by
 * the GPU world view as one alpha-blended quad of a tiling wisp texture (bgfxbackend.cpp Submit_Sky_Clouds). The layer
 * lies on the isometric ground plane like the cloud shadows (tactical.cpp), drifts downwind on the game clock, moves
 * faster than the ground when the view scrolls and scales with the ground during zoom. It yields to the weather that already owns the sky (overcast, rain, dust storms, fog, the ion
 * storm), is cut back on Mutated maps and is barely there at night.
 *
 * Render-only: nothing here reaches the simulation.
 */
namespace SkyClouds
{
	constexpr float OPACITY = 0.28f;		// Opacity of a wisp's core at noon, partial cover, 1x.

	constexpr double TILE_ALONG = 3000.0;	// Ground px per texture repeat along the wind (wisps stretched downwind) ...
	constexpr double TILE_ACROSS = 1400.0;	// ... and across it.
	constexpr double WIND = 18.0;			// Ground px per game second downwind (the low cloud shadows move 6).
	constexpr double PARALLAX = 0.35;		// Extra share of a scroll the layer moves past the ground.
	constexpr float ZOOM_GROWTH = 0.0f;		// The layer grows zoom^this times more than the ground.
	constexpr float ZOOM_THIN = 0.35f;		// Opacity falls as 1 / (1 + this * (zoom - 1)): the camera sinks toward the layer.
	constexpr float NIGHT_KEEP = 0.15f;		// Share of the opacity left at full night.
	constexpr float MUTATED_KEEP = 0.55f;	// Share left on Mutated maps, whose own light and storm clouds lead.
	constexpr float MUTATED_TINT[3] = {0.90f, 0.95f, 0.82f};	// A sickly cast there instead of clean white.
	constexpr float COASTAL_TINT[3] = {0.94f, 0.98f, 0.98f};	// Cool silver-mist marine layer for Pacific Northwest.
	constexpr float URBAN_TINT[3] = {0.97f, 0.98f, 1.00f};		// Clean crisp autumn Tokyo sky wisps.
	constexpr float BASE_RGB[3] = {0.97f, 0.98f, 1.0f};		// The layer's own colour in a white noon sun.

	// What the weather and the view are doing this frame (all 0..1 unless noted).
	struct Inputs
	{
		float Night = 0.0f;				// DaylightLookType::Moon.
		float Sun[3] = {1.0f, 1.0f, 1.0f};	// DaylightLookType::Sun, luma 1.
		float SunStrength = 1.0f;		// DaylightLookType::SunStrength.
		float Cover = 0.0f;				// The director's cloud cover.
		float Precip = 0.0f;			// Rain or snow falling.
		float Dust = 0.0f;				// Dust storm or blizzard.
		float Ion = 0.0f;				// Ion storm look (clamped to 1).
		float Fog = 0.0f;				// DaylightLookType::Fog, 0 .. 0.3 (more from an environment mist).
		bool Mutated = false;			// The map wears the Mutated look.
		bool Coastal = false;			// Pacific Northwest coastal marine layer.
		bool Urban = false;				// Tokyo autumn Blue-Zone high sky layer.
		float Zoom = 1.0f;				// Camera zoom, 1 .. 4.
		float Gain = 1.0f;				// Developer page weather slider.
	};

	struct Look
	{
		float Alpha = 0.0f;				// Opacity of a wisp's core; 0 draws nothing.
		float Rgb[3] = {1.0f, 1.0f, 1.0f};
	};

	inline float Smooth(float e0, float e1, float x)
	{
		float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	inline Look Evaluate(Inputs const & in)
	{
		Look out;
		float a = OPACITY * std::clamp(in.Gain, 0.0f, 2.0f);
		if (a <= 0.0f) {
			return out;
		}
		a *= 1.0f - (1.0f - NIGHT_KEEP) * std::clamp(in.Night, 0.0f, 1.0f);
		// The overcast layer's own shadows take over as the cover closes; rain, dust and the ion storm own the sky outright.
		a *= Smooth(0.0f, 0.35f, in.Cover);
		float const cover_hi = in.Coastal ? 0.90f : (in.Urban ? 0.86f : 0.80f);
		a *= 1.0f - 0.85f * Smooth(0.15f, cover_hi, in.Cover);
		a *= 1.0f - std::max({std::clamp(in.Ion, 0.0f, 1.0f), std::clamp(in.Dust, 0.0f, 1.0f), Smooth(0.0f, 0.6f, in.Precip)});
		a *= 1.0f - 0.8f * Smooth(0.0f, 0.3f, in.Fog);
		if (in.Mutated) {
			a *= MUTATED_KEEP;
		}
		float const zoom = std::max(in.Zoom, 1.0f);
		a /= 1.0f + ZOOM_THIN * (zoom - 1.0f);
		out.Alpha = std::clamp(a, 0.0f, 1.0f);

		// Lit by the hour's sun or moon: warm at dusk (full sunset undersides on coastal/autumn clouds), grey under weak sun.
		float const light = 0.45f + 0.55f * std::clamp(in.SunStrength, 0.0f, 1.0f);
		float const sun_weight = (in.Coastal || in.Urban) ? 1.0f : 0.7f;
		for (int c = 0; c < 3; c++) {
			float const sun = 1.0f + (std::clamp(in.Sun[c], 0.0f, 2.0f) - 1.0f) * sun_weight;
			float rgb = BASE_RGB[c] * sun * light;
			if (in.Mutated) {
				rgb *= MUTATED_TINT[c];
			} else if (in.Coastal) {
				rgb *= COASTAL_TINT[c];
			} else if (in.Urban) {
				rgb *= URBAN_TINT[c];
			}
			out.Rgb[c] = std::clamp(rgb, 0.0f, 1.0f);
		}
		return out;
	}

	// How much more than the ground the layer is magnified at a camera zoom.
	inline double Zoom_Growth(float zoom)
	{
		return std::pow(static_cast<double>(std::max(zoom, 1.0f)), static_cast<double>(ZOOM_GROWTH));
	}

	/*
	 * The layer's texture coordinates over the drawn view, as the overlay quads take them: out = {u0, du/dx, du/dy, v0,
	 * dv/dx, dv/dy} per view pixel from the view's top left. tac_x and tac_y are the view's scroll (TacPixelX/Y), seconds
	 * the game clock, (wind_east, wind_north) the unit wind, centre_x and centre_y the middle of the part shown (view
	 * pixels from the top left), about which the zoom growth is taken. parallax is PARALLAX in play. shown_x and shown_y
	 * are the shown part's top left inside the drawn view (the camera zoom's offset, view pixels): the parallax follows
	 * the scroll of what is shown, so a resize of the drawn view that leaves the picture in place leaves the layer too.
	 *
	 * A view pixel (x, y) of the world maps to the 2:1 diamond axes a = (px + 2 py) / 2, b = (2 py - px) / 2, which are
	 * then turned to lie along and across the wind (tactical.cpp, the cloud shadows).
	 */
	inline void Layer_Uv(double tac_x, double tac_y, double seconds, float wind_east, float wind_north, float zoom,
		double centre_x, double centre_y, float out[6], double parallax = PARALLAX, double shown_x = 0.0, double shown_y = 0.0)
	{
		double const px = tac_x * (1.0 + parallax) + shown_x * parallax;
		double const py = tac_y * (1.0 + parallax) + shown_y * parallax;
		double const a0 = (px + 2.0 * py) * 0.5;
		double const b0 = (2.0 * py - px) * 0.5;
		double const wa = static_cast<double>(wind_east);
		double const wb = -static_cast<double>(wind_north);
		double const along0 = a0 * wa + b0 * wb;
		double const across0 = b0 * wa - a0 * wb;
		double const along_dx = 0.5 * (wa - wb);
		double const along_dy = wa + wb;
		double const across_dx = -0.5 * (wa + wb);
		double const across_dy = wa - wb;

		// At the centre the layer is where the scroll and the clock put it; around it, it is spread wider by the zoom growth.
		double const uc = (along0 + along_dx * centre_x + along_dy * centre_y - seconds * WIND) / TILE_ALONG + 0.61;
		double const vc = (across0 + across_dx * centre_x + across_dy * centre_y) / TILE_ACROSS + 0.27;
		double const grow = Zoom_Growth(zoom);
		double const du_dx = along_dx / (TILE_ALONG * grow);
		double const du_dy = along_dy / (TILE_ALONG * grow);
		double const dv_dx = across_dx / (TILE_ACROSS * grow);
		double const dv_dy = across_dy / (TILE_ACROSS * grow);
		double const u0 = uc - du_dx * centre_x - du_dy * centre_y;
		double const v0 = vc - dv_dx * centre_x - dv_dy * centre_y;
		out[0] = static_cast<float>(u0 - std::floor(u0));
		out[1] = static_cast<float>(du_dx);
		out[2] = static_cast<float>(du_dy);
		out[3] = static_cast<float>(v0 - std::floor(v0));
		out[4] = static_cast<float>(dv_dx);
		out[5] = static_cast<float>(dv_dy);
	}

	inline float Wind_Scale(int speed)
	{
		return 0.35f + 1.3f * static_cast<float>(speed) / 1024.0f;
	}

	struct DriftState
	{
		double OffA = 0.0;
		double OffB = 0.0;
		double LastSec = -1.0;
		bool Init = false;
	};

	inline void Step_Drift(DriftState & st, double seconds, float wind_east, float wind_north, double speed)
	{
		if (!st.Init || seconds < st.LastSec || seconds - st.LastSec > 2.0) {
			if (!st.Init || seconds < st.LastSec) {
				st.OffA = 0.0;
				st.OffB = 0.0;
			}
			st.LastSec = seconds;
			st.Init = true;
			return;
		}
		double const dt = seconds - st.LastSec;
		st.OffA += static_cast<double>(wind_east) * speed * dt;
		st.OffB += static_cast<double>(-wind_north) * speed * dt;
		st.LastSec = seconds;
	}

	struct BankDrift {
		DriftState Drift;
		double East = 1.0, North = 0.0;
	};

	// Rotate around the visible centre so wind changes never swing a distant map origin through the view.
	inline void Step_Bank(BankDrift & bank, double seconds, float east, float north, double speed, double a, double b)
	{
		DriftState & drift = bank.Drift;
		if (drift.Init && seconds >= drift.LastSec) {
			double const de = east - bank.East;
			double const dn = north - bank.North;
			drift.OffA += a * de - b * dn;
			drift.OffB += b * de + a * dn;
		}
		bank.East = east;
		bank.North = north;
		Step_Drift(drift, seconds, 1.0f, 0.0f, speed);
	}

	inline void Layer_Uv_Integrated(double tac_x, double tac_y, DriftState const & drift, float wind_east, float wind_north, float zoom,
		double centre_x, double centre_y, float out[6], double parallax = PARALLAX, double shown_x = 0.0, double shown_y = 0.0)
	{
		(void)wind_east;
		(void)wind_north;
		double const px = tac_x * (1.0 + parallax) + shown_x * parallax;
		double const py = tac_y * (1.0 + parallax) + shown_y * parallax;
		double const a0 = (px + 2.0 * py) * 0.5;
		double const b0 = (2.0 * py - px) * 0.5;
		double const along_dx = 0.5;
		double const along_dy = 1.0;
		double const across_dx = -0.5;
		double const across_dy = 1.0;

		double const uc = (a0 + along_dx * centre_x + along_dy * centre_y - drift.OffA) / TILE_ALONG + 0.61;
		double const vc = (b0 + across_dx * centre_x + across_dy * centre_y - drift.OffB) / TILE_ACROSS + 0.27;
		double const grow = Zoom_Growth(zoom);
		double const du_dx = along_dx / (TILE_ALONG * grow);
		double const du_dy = along_dy / (TILE_ALONG * grow);
		double const dv_dx = across_dx / (TILE_ACROSS * grow);
		double const dv_dy = across_dy / (TILE_ACROSS * grow);
		out[0] = static_cast<float>(uc - du_dx * centre_x - du_dy * centre_y);
		out[1] = static_cast<float>(du_dx);
		out[2] = static_cast<float>(du_dy);
		out[3] = static_cast<float>(vc - dv_dx * centre_x - dv_dy * centre_y);
		out[4] = static_cast<float>(dv_dx);
		out[5] = static_cast<float>(dv_dy);
	}

	inline void Layer_Uv_Drift(double tac_x, double tac_y, double drift_along, double drift_across, float base_east, float base_north, float zoom,
		double centre_x, double centre_y, float out[6], double parallax = PARALLAX, double shown_x = 0.0, double shown_y = 0.0)
	{
		double const px = tac_x * (1.0 + parallax) + shown_x * parallax;
		double const py = tac_y * (1.0 + parallax) + shown_y * parallax;
		double const a0 = (px + 2.0 * py) * 0.5;
		double const b0 = (2.0 * py - px) * 0.5;
		double const wa = static_cast<double>(base_east);
		double const wb = -static_cast<double>(base_north);
		double const along0 = a0 * wa + b0 * wb;
		double const across0 = b0 * wa - a0 * wb;
		double const along_dx = 0.5 * (wa - wb);
		double const along_dy = wa + wb;
		double const across_dx = -0.5 * (wa + wb);
		double const across_dy = wa - wb;

		double const uc = (along0 + along_dx * centre_x + along_dy * centre_y - drift_along) / TILE_ALONG + 0.61;
		double const vc = (across0 + across_dx * centre_x + across_dy * centre_y - drift_across) / TILE_ACROSS + 0.27;
		double const grow = Zoom_Growth(zoom);
		double const du_dx = along_dx / (TILE_ALONG * grow);
		double const du_dy = along_dy / (TILE_ALONG * grow);
		double const dv_dx = across_dx / (TILE_ACROSS * grow);
		double const dv_dy = across_dy / (TILE_ACROSS * grow);
		double const u0 = uc - du_dx * centre_x - du_dy * centre_y;
		double const v0 = vc - dv_dx * centre_x - dv_dy * centre_y;
		out[0] = static_cast<float>(u0 - std::floor(u0));
		out[1] = static_cast<float>(du_dx);
		out[2] = static_cast<float>(du_dy);
		out[3] = static_cast<float>(v0 - std::floor(v0));
		out[4] = static_cast<float>(dv_dx);
		out[5] = static_cast<float>(dv_dy);
	}

	/*
	 * The wisp texture's opacity (0..255) from a tileable greyscale noise of size x size (cloudnoise.h, white = cloud):
	 * two octaves of it, cut so most of the sky is open and the rest is soft-edged wisps. Tiles as the noise does.
	 */
	inline void Build_Wisps(unsigned char const * noise, int size, unsigned char * alpha)
	{
		int const mask = size - 1;
		for (int y = 0; y < size; y++) {
			for (int x = 0; x < size; x++) {
				float const n1 = static_cast<float>(noise[y * size + x]) / 255.0f;
				float const n2 = static_cast<float>(noise[((y * 2 + 89) & mask) * size + ((x * 2 + 41) & mask)]) / 255.0f;
				float const n = 0.7f * n1 + 0.3f * n2;
				float const s = Smooth(0.45f, 0.88f, n);
				alpha[y * size + x] = static_cast<unsigned char>(std::pow(s, 1.25f) * 255.0f + 0.5f);
			}
		}
	}
}
