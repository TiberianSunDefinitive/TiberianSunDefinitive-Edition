/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include "atmosphere.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>

/// <summary>
/// Presentation-only ecology, steering, wingbeat cadence, and visibility math for
/// ambient and reactive birds. Contains no engine dependencies or simulation state.
/// </summary>
namespace BirdMath {

	enum Species : uint8_t {
		SPECIES_JAY = 0,
		SPECIES_RAVEN,
		SPECIES_GULL,
		SPECIES_EAGLE,
		SPECIES_GOOSE,
		SPECIES_COUNT
	};

	enum Mode : uint8_t {
		MODE_AUTO = 0,
		MODE_NONE,
		MODE_SPARSE,
		MODE_RICH
	};

	struct EcologyBlock {
		uint16_t Trees = 0;
		uint16_t Shore = 0;
		uint16_t River = 0;
		uint16_t Fall = 0;
		uint16_t Tiberium = 0;
		uint16_t Contamination = 0;
		float Heat = 0.0f;
		float SampleTreeX = 0.0f;
		float SampleTreeY = 0.0f;
		float SampleWaterX = 0.0f;
		float SampleWaterY = 0.0f;
		uint32_t Stamp = 0;
		float CooledRuinTimer = 0.0f;
	};

	struct EnvironmentState {
		int Env = Atmosphere::ENV_TEMPERATE;
		bool IsMutated = false;
		float Hour = 12.0f;
		float Moon = 0.0f;			// 0 day .. 1 night.
		float Rain = 0.0f;
		float Snow = 0.0f;
		float Dust = 0.0f;
		float WindStorm = 0.0f;
		float IonLevel = 0.0f;
		bool IonActive = false;
		bool IonWarning = false;
		float WindEast = 1.0f;
		float WindNorth = 0.0f;
		float Zoom = 1.0f;
		bool ReduceFlashes = false;
		Mode ModeOverride = MODE_AUTO;
	};

	inline bool Str_Eq_NoCase(char const * a, char const * b)
	{
		if (a == nullptr || b == nullptr) {
			return false;
		}
		while (*a != '\0' && *b != '\0') {
			unsigned char const ca = static_cast<unsigned char>(*a++);
			unsigned char const cb = static_cast<unsigned char>(*b++);
			if (std::tolower(ca) != std::tolower(cb)) {
				return false;
			}
		}
		return *a == *b;
	}

	inline Mode Mode_From_Name(char const * name)
	{
		if (Str_Eq_NoCase(name, "None") || Str_Eq_NoCase(name, "Off") || Str_Eq_NoCase(name, "No")) {
			return MODE_NONE;
		}
		if (Str_Eq_NoCase(name, "Sparse") || Str_Eq_NoCase(name, "Low")) {
			return MODE_SPARSE;
		}
		if (Str_Eq_NoCase(name, "Rich") || Str_Eq_NoCase(name, "High") || Str_Eq_NoCase(name, "Full")) {
			return MODE_RICH;
		}
		return MODE_AUTO;
	}

	inline uint32_t Hash_U32(uint32_t x)
	{
		x ^= x >> 16;
		x *= 0x7FEB352Du;
		x ^= x >> 15;
		x *= 0x846CA68Bu;
		x ^= x >> 16;
		return x;
	}

	inline float Hash_Float(uint32_t x)
	{
		return static_cast<float>(Hash_U32(x) & 0xFFFFFFu) / static_cast<float>(0x1000000u);
	}

	inline float Smoothstep(float e0, float e1, float x)
	{
		if (e1 <= e0) {
			return x >= e1 ? 1.0f : 0.0f;
		}
		float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	inline float Flap_Value(Species sp, float clock_s, float seed, bool flushing, bool reduce_flashes)
	{
		constexpr float TWO_PI = 6.283185307179586f;
		float freq = 3.0f;
		float cycle_s = 5.0f;
		float active_share = 0.5f;
		float amp = 1.0f;

		switch (sp) {
			case SPECIES_JAY:
				freq = flushing ? 6.8f : 5.6f;
				cycle_s = 2.6f;
				active_share = flushing ? 0.85f : 0.58f;
				amp = 1.0f;
				break;
			case SPECIES_RAVEN:
				freq = flushing ? 5.2f : 3.4f;
				cycle_s = 4.6f;
				active_share = flushing ? 0.90f : 0.45f;
				amp = flushing ? 1.0f : 0.92f;
				break;
			case SPECIES_GULL:
				freq = flushing ? 4.4f : 2.9f;
				cycle_s = 6.2f;
				active_share = flushing ? 0.78f : 0.24f;
				amp = 0.88f;
				break;
			case SPECIES_EAGLE:
				freq = 2.0f;
				cycle_s = 11.0f;
				active_share = 0.12f;
				amp = 0.65f;
				break;
			case SPECIES_GOOSE:
				freq = 3.9f;
				cycle_s = 5.0f;
				active_share = 0.92f;
				amp = 0.92f;
				break;
			default:
				break;
		}

		float const t = std::max(0.0f, clock_s) + seed * 17.3f;
		float const phase = std::fmod(t / cycle_s, 1.0f);
		float const envelope = (phase < active_share)
			? (Smoothstep(0.0f, 0.08f, phase) * (1.0f - Smoothstep(std::max(0.09f, active_share - 0.10f), active_share, phase)))
			: 0.0f;
		float const raw = std::sin(t * freq * TWO_PI) * envelope * amp;
		float const calm = reduce_flashes ? 0.55f : 1.0f;
		return std::clamp(raw * calm, -1.0f, 1.0f);
	}

	inline float Cruise_Speed(Species species, float sample)
	{
		float const t = std::clamp(sample, 0.0f, 1.0f);
		switch (species) {
			case SPECIES_EAGLE: return 0.90f + 0.35f * t;
			case SPECIES_GULL: return 1.00f + 0.40f * t;
			case SPECIES_RAVEN: return 1.10f + 0.45f * t;
			case SPECIES_GOOSE: return 1.35f + 0.45f * t;
			default: return 1.20f + 0.50f * t;
		}
	}


	inline float Ecology_Multiplier(EnvironmentState const & env)
	{
		if (env.Env != Atmosphere::ENV_PACIFICNW || env.ModeOverride == MODE_NONE) {
			return 0.0f;
		}
		if (env.IonActive || env.IonLevel > 0.35f) {
			return 0.0f;
		}
		if (env.Rain > 0.65f || env.Snow > 0.55f || env.Dust > 0.45f || env.Moon > 0.85f) {
			return 0.0f;
		}

		float const base = env.IsMutated ? 0.12f : 1.0f;
		float dawn = 1.0f;
		if (env.Hour >= 5.5f && env.Hour <= 8.5f) {
			float const dist = std::fabs(env.Hour - 7.0f) / 1.5f;
			dawn = 1.0f + 0.28f * (1.0f - std::clamp(dist, 0.0f, 1.0f));
		}

		float weather = 1.0f;
		if (env.Rain > 0.45f) {
			weather *= 1.0f - Smoothstep(0.45f, 0.65f, env.Rain);
		} else if (env.Rain > 0.08f) {
			// Light PNW drizzle keeps sparse ravens and gulls aloft.
			weather *= 0.85f;
		}
		if (env.Snow > 0.20f) {
			weather *= 1.0f - Smoothstep(0.20f, 0.55f, env.Snow);
		}
		if (env.Dust > 0.15f) {
			weather *= 1.0f - Smoothstep(0.15f, 0.45f, env.Dust);
		}
		if (env.WindStorm > 0.35f) {
			weather *= 1.0f - 0.65f * Smoothstep(0.35f, 0.90f, env.WindStorm);
		}
		if (env.Moon > 0.35f) {
			weather *= 1.0f - Smoothstep(0.35f, 0.85f, env.Moon);
		}

		float override_scale = 1.0f;
		if (env.ModeOverride == MODE_SPARSE) {
			override_scale = 0.5f;
		} else if (env.ModeOverride == MODE_RICH) {
			override_scale = 1.35f;
		}

		return std::clamp(base * dawn * weather * override_scale, 0.0f, 1.4f);
	}

	inline bool Block_Clean_For_Species(Species sp, EcologyBlock const & blk)
	{
		switch (sp) {
			case SPECIES_JAY:
				return blk.Trees >= 2 && blk.Tiberium == 0 && blk.Contamination == 0 && blk.Heat < 0.15f;
			case SPECIES_GULL:
				return (blk.Shore >= 2 || blk.River >= 2 || blk.Fall >= 1)
					&& blk.Tiberium == 0 && blk.Contamination == 0 && blk.Heat < 0.20f;
			case SPECIES_RAVEN:
				return blk.Trees >= 1 && blk.Tiberium <= 1 && blk.Contamination == 0 && blk.Heat < 0.20f;
			case SPECIES_EAGLE:
				return (blk.Trees >= 2 || blk.Shore >= 2 || blk.River >= 2)
					&& blk.Tiberium == 0 && blk.Contamination == 0 && blk.Heat < 0.25f;
			case SPECIES_GOOSE:
				return blk.Tiberium == 0 && blk.Contamination == 0 && blk.Heat < 0.25f;
			default:
				return false;
		}
	}

	inline void Apply_Disturbance(
		EcologyBlock * grid,
		int gw,
		int gh,
		int x0,
		int y0,
		int block_cells,
		float cell_x,
		float cell_y,
		float radius_cells,
		float strength)
	{
		if (grid == nullptr || gw <= 0 || gh <= 0 || block_cells <= 0 || radius_cells <= 0.0f || strength <= 0.0f) {
			return;
		}
		int const min_bx = std::max(0, static_cast<int>(std::floor((cell_x - radius_cells - static_cast<float>(x0)) / static_cast<float>(block_cells))));
		int const max_bx = std::min(gw - 1, static_cast<int>(std::floor((cell_x + radius_cells - static_cast<float>(x0)) / static_cast<float>(block_cells))));
		int const min_by = std::max(0, static_cast<int>(std::floor((cell_y - radius_cells - static_cast<float>(y0)) / static_cast<float>(block_cells))));
		int const max_by = std::min(gh - 1, static_cast<int>(std::floor((cell_y + radius_cells - static_cast<float>(y0)) / static_cast<float>(block_cells))));
		float const inv_r = 1.0f / radius_cells;

		for (int by = min_by; by <= max_by; ++by) {
			for (int bx = min_bx; bx <= max_bx; ++bx) {
				float const bcx = static_cast<float>(x0 + bx * block_cells) + static_cast<float>(block_cells) * 0.5f;
				float const bcy = static_cast<float>(y0 + by * block_cells) + static_cast<float>(block_cells) * 0.5f;
				float const dist = std::hypot(bcx - cell_x, bcy - cell_y);
				if (dist > radius_cells + static_cast<float>(block_cells) * 0.5f) {
					continue;
				}
				float const falloff = 1.0f - std::clamp(dist * inv_r, 0.0f, 1.0f);
				EcologyBlock & blk = grid[by * gw + bx];
				float const added = strength * std::max(0.25f, falloff);
				blk.Heat = std::clamp(blk.Heat + added, 0.0f, 1.0f);
				if (added >= 0.35f) {
					blk.CooledRuinTimer = 0.0f;
				}
			}
		}
	}

	inline void Decay_Heat(EcologyBlock * grid, int count, float dt_s)
	{
		if (grid == nullptr || count <= 0 || dt_s <= 0.0f) {
			return;
		}
		float const heat_decay = dt_s / 45.0f;
		for (int i = 0; i < count; ++i) {
			EcologyBlock & blk = grid[i];
			if (blk.Heat > 0.0f) {
				float const next = std::max(0.0f, blk.Heat - heat_decay);
				blk.Heat = next;
				if (next <= 0.02f) {
					blk.CooledRuinTimer = std::min(blk.CooledRuinTimer + dt_s, 600.0f);
				}
			} else if (blk.CooledRuinTimer > 0.0f) {
				blk.CooledRuinTimer = std::min(blk.CooledRuinTimer + dt_s, 600.0f);
			}
		}
	}

	inline void Compute_Avoidance(
		float cell_x,
		float cell_y,
		EcologyBlock const * grid,
		int gw,
		int gh,
		int x0,
		int y0,
		int block_cells,
		float & steer_x,
		float & steer_y)
	{
		steer_x = 0.0f;
		steer_y = 0.0f;
		if (grid == nullptr || gw <= 0 || gh <= 0 || block_cells <= 0) {
			return;
		}
		int const cbx = std::clamp(static_cast<int>(std::floor((cell_x - static_cast<float>(x0)) / static_cast<float>(block_cells))), 0, gw - 1);
		int const cby = std::clamp(static_cast<int>(std::floor((cell_y - static_cast<float>(y0)) / static_cast<float>(block_cells))), 0, gh - 1);
		float const range = static_cast<float>(block_cells) * 2.5f;

		for (int by = std::max(0, cby - 2); by <= std::min(gh - 1, cby + 2); ++by) {
			for (int bx = std::max(0, cbx - 2); bx <= std::min(gw - 1, cbx + 2); ++bx) {
				EcologyBlock const & blk = grid[by * gw + bx];
				float const hazard =
					static_cast<float>(blk.Tiberium) * 0.45f
					+ static_cast<float>(blk.Contamination) * 0.70f
					+ blk.Heat * 2.5f;
				if (hazard <= 0.01f) {
					continue;
				}
				float const bcx = static_cast<float>(x0 + bx * block_cells) + static_cast<float>(block_cells) * 0.5f;
				float const bcy = static_cast<float>(y0 + by * block_cells) + static_cast<float>(block_cells) * 0.5f;
				float const dx = cell_x - bcx;
				float const dy = cell_y - bcy;
				float const dist = std::hypot(dx, dy);
				if (dist > range) {
					continue;
				}
				float const weight = (1.0f - dist / range) * hazard;
				if (dist > 0.05f) {
					steer_x += (dx / dist) * weight;
					steer_y += (dy / dist) * weight;
				}
			}
		}

		float const mag = std::hypot(steer_x, steer_y);
		if (mag > 1.0f) {
			steer_x /= mag;
			steer_y /= mag;
		}
	}

	/// How many pixels a plant's picture rises above the point it is drawn at. The picture is centred there, moved down by its fudge.
	constexpr int Plant_Rise(int picture_height, int top_row, int draw_fudge)
	{
		return std::max(0, picture_height / 2 - top_row - draw_fudge);
	}

	/// Is this place (leptons from the trunk) under a crown so many pixels wide? A cell's diagonal is 362 leptons and 48 pixels.
	constexpr bool Is_Under_Crown(int dx, int dy, int width_px)
	{
		int64_t const reach = static_cast<int64_t>(width_px) * 362 / 96;
		return static_cast<int64_t>(dx) * dx + static_cast<int64_t>(dy) * dy <= reach * reach;
	}

	inline float Altitude_Alpha(Species sp, float age_frac, float altitude_leptons, float shroud_clear, float zoom)
	{
		if (shroud_clear <= 0.0f) {
			return 0.0f;
		}
		float const life_in = Smoothstep(0.0f, 0.14f, age_frac);
		float const life_out = 1.0f - Smoothstep(0.76f, 1.0f, age_frac);
		float const haze = 1.0f - 0.38f * Smoothstep(400.0f, 1800.0f, altitude_leptons);
		float base = 0.80f;
		switch (sp) {
			case SPECIES_JAY:
				base = 0.90f;
				break;
			case SPECIES_RAVEN:
				base = 0.88f;
				break;
			case SPECIES_GULL:
				base = 0.84f;
				break;
			case SPECIES_EAGLE:
				base = 0.78f;
				break;
			case SPECIES_GOOSE:
				base = 0.62f;
				break;
			default:
				break;
		}
		float const zoom_fade = 0.42f + 0.58f * Smoothstep(0.50f, 1.15f, zoom);
		return std::clamp(base * life_in * life_out * haze * std::clamp(shroud_clear, 0.0f, 1.0f) * zoom_fade, 0.0f, 1.0f);
	}

} // namespace BirdMath
