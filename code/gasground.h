// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
#pragma once

#include "groundvar.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

/*
 * Where the poison gas of a map lies and how thick it is (atmosphere.h KIND_POISON_GAS; presentation only, tests/gasground): over swamp, round
 * gas vents and in hollows, which higher ground closes in. The places come from the map alone. Each has two puffs that swell, drift on with the
 * wind and thin in turn, so together they are always one. Which places have gas is a slow noise that wanders with the wind: it lies in patches.
 */
namespace GasGround
{
	struct Look
	{
		static constexpr int HOLLOW_REACH = 8;			// In a hollow the ground stands higher within so many cells ...
		static constexpr int HOLLOW_LEVELS = 2;			// ... by at least so many levels ...
		static constexpr int HOLLOW_SIDES = 5;			// ... on so many of the eight sides,
		static constexpr int HOLLOW_BROAD = 11;			// and so does it at that many of the 25 cells round it, which the mere foot of a cliff has not.
		static constexpr int VENT_REACH = 2;			// Cells round a vent that have gas.
		static constexpr float APART = 2.1f;			// Two places are at least so many cells from each other.

		static constexpr float RADIUS = 2.5f;			// What a puff covers from its middle, in cells.
		static constexpr float LIFE = 22.0f;			// Seconds from a puff of a place to its next but one.
		static constexpr float DRIFT = 2.4f;			// Cells the wind carries a puff in that time.
		static constexpr float HEIGHT = 7.0f;			// Its middle over the ground, pixels at 1x.

		static constexpr float PATCH = 9.0f;			// The patches follow a noise of waves this long, in cells:
		static constexpr float PATCH_FROM = 0.38f;		// none up to this value of it,
		static constexpr float PATCH_FULL = 0.58f;		// whole from this one on.
		static constexpr float PATCH_DRIFT = 0.10f;		// Cells a second the wind carries them.

		static constexpr float MOST = 0.22f;			// The most of the ground the gas may hide,
		static constexpr float PUFF = 0.155f;		// which leaves this much for one puff,
		static constexpr float BY_DAY = 0.85f;			// and this share of it by day in quiet weather.
		static constexpr float LIGHT = 1.00f;			// The gas is never darker than this share of daylight: at half of it the night hides it.

		static constexpr float MOST_OF_UNITS = 0.12f;	// The most of a unit the gas may hide,
		static constexpr float STIRRED = 0.42f;			// so this share of a puff stays where one stands in its middle ...
		static constexpr float STIR_FROM = 0.4f;		// ... and up to so many radii of the puff from it,
		static constexpr float STIR_FREE = 1.6f;		// and all of it at this distance.
		static constexpr float BODY = 14.0f;			// The middle of a unit's body over the ground, pixels at 1x.
	};


	// What there is to know of a cell.
	struct Spot
	{
		uint8_t Level = 0;
		bool IsGround = false;		// On the map, and no open water.
		bool IsSwamp = false;
		bool IsVent = false;
	};


	// A place of gas, in cells.
	struct Place
	{
		float X = 0.0f;
		float Y = 0.0f;
		uint32_t Seed = 0;
	};


	/// How much of a puff is there so far through its life (0 .. 1). Two of them half a life apart are one whole.
	inline float Swell(float life)
	{
		float const s = std::sin(3.14159265f * life);
		return s * s;
	}


	/// How much gas there is at a map position (cells) in air that the wind has carried this far, 0 .. 1.
	inline float Patch(uint32_t seed, float x, float y, float carried_x, float carried_y)
	{
		float const n = GroundVar::Value_Noise((x - carried_x) / Look::PATCH, (y - carried_y) / Look::PATCH, seed + 41u);
		float const t = std::clamp((n - Look::PATCH_FROM) / (Look::PATCH_FULL - Look::PATCH_FROM), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}


	/// The strength of all gas: thicker at night and the nearer an ion storm is (both 0 .. 1).
	inline float Strength(float night, float storm)
	{
		return Look::BY_DAY + (1.0f - Look::BY_DAY) * std::clamp(std::max(night, storm), 0.0f, 1.0f);
	}


	/// How much of a puff stays with a unit at this distance from its middle, in radii of the puff.
	inline float Stirred(float apart)
	{
		float const t = std::clamp((apart - Look::STIR_FROM) / (Look::STIR_FREE - Look::STIR_FROM), 0.0f, 1.0f);
		return Look::STIRRED + (1.0f - Look::STIRRED) * t * t * (3.0f - 2.0f * t);
	}


	/// Is a cell closed in by higher ground?
	inline bool Is_Closed_In(std::vector<Spot> const & spots, int size, int x, int y)
	{
		static constexpr int STEPS[8][2] = { { 0, -1 }, { 1, -1 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 } };
		int const high = int(spots[size_t(y) * size_t(size) + size_t(x)].Level) + Look::HOLLOW_LEVELS;
		int sides = 0;
		for (int side = 0; side < 8 && sides + 8 - side >= Look::HOLLOW_SIDES; ++side) {
			for (int step = 1; step <= Look::HOLLOW_REACH; ++step) {
				int const nx = x + step * STEPS[side][0];
				int const ny = y + step * STEPS[side][1];
				if (nx < 0 || ny < 0 || nx >= size || ny >= size) {
					break;
				}
				if (int(spots[size_t(ny) * size_t(size) + size_t(nx)].Level) >= high) {
					++sides;
					break;
				}
			}
		}
		return sides >= Look::HOLLOW_SIDES;
	}


	/// The places of the gas on a map of size x size cells: one at every vent, the others strewn over swamp, hollows and the ground round the vents.
	inline std::vector<Place> Find_Places(std::vector<Spot> const & spots, int size, uint32_t seed)
	{
		size_t const cells = size_t(size) * size_t(size);
		auto const index = [size](int x, int y) { return size_t(y) * size_t(size) + size_t(x); };
		auto const count = [size](int x, int y, int reach, auto && test) {
			int found = 0;
			for (int ny = std::max(y - reach, 0); ny <= std::min(y + reach, size - 1); ++ny) {
				for (int nx = std::max(x - reach, 0); nx <= std::min(x + reach, size - 1); ++nx) {
					found += test(nx, ny) ? 1 : 0;
				}
			}
			return found;
		};
		std::vector<uint8_t> closed(cells, uint8_t(0));
		for (int y = 0; y < size; ++y) {
			for (int x = 0; x < size; ++x) {
				closed[index(x, y)] = (spots[index(x, y)].IsGround && Is_Closed_In(spots, size, x, y)) ? 1 : 0;
			}
		}

		std::vector<std::pair<uint32_t, uint32_t>> found;		// A turn by chance, before all others for vents, and the cell.
		for (int y = 0; y < size; ++y) {
			for (int x = 0; x < size; ++x) {
				Spot const & spot = spots[index(x, y)];
				if (spot.IsGround && (spot.IsSwamp
						|| (closed[index(x, y)] != 0 && count(x, y, 2, [&](int nx, int ny) { return closed[index(nx, ny)] != 0; }) >= Look::HOLLOW_BROAD)
						|| count(x, y, Look::VENT_REACH, [&](int nx, int ny) { return spots[index(nx, ny)].IsVent; }) > 0)) {
					found.push_back({ spot.IsVent ? 0u : (GroundVar::Hash(uint32_t(x), uint32_t(y), seed) | 1u), uint32_t(index(x, y)) });
				}
			}
		}
		std::sort(found.begin(), found.end());

		std::vector<Place> places;
		std::vector<int32_t> at(cells, -1);
		for (std::pair<uint32_t, uint32_t> const & one : found) {
			int const x = int(one.second % uint32_t(size));
			int const y = int(one.second / uint32_t(size));
			Place place;
			place.Seed = GroundVar::Hash(uint32_t(x), uint32_t(y), seed + 7u);
			place.X = float(x) + ((one.first == 0u) ? 0.5f : float(place.Seed & 255u) * (1.0f / 256.0f));
			place.Y = float(y) + ((one.first == 0u) ? 0.5f : float(place.Seed >> 8 & 255u) * (1.0f / 256.0f));
			int const near_by = count(x, y, int(Look::APART) + 1, [&](int nx, int ny) {
				int32_t const other = at[index(nx, ny)];
				return other >= 0 && std::hypot(places[size_t(other)].X - place.X, places[size_t(other)].Y - place.Y) < Look::APART;
			});
			if (near_by == 0) {
				at[one.second] = int32_t(places.size());
				places.push_back(place);
			}
		}
		return places;
	}
}
