/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "gasground.h"

#include <cstdio>

using namespace GasGround;

static int Failures = 0;


static void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}


static int const N = 64;


/// Plain ground, every cell at the level that a function gives.
template <class LEVEL_OF>
static std::vector<Spot> Ground(LEVEL_OF && level_of)
{
	std::vector<Spot> spots(size_t(N * N));
	for (int y = 0; y < N; ++y) {
		for (int x = 0; x < N; ++x) {
			spots[size_t(y * N + x)].Level = uint8_t(level_of(x, y));
			spots[size_t(y * N + x)].IsGround = true;
		}
	}
	return spots;
}


static void Test_Places(void)
{
	Check(Find_Places(Ground([](int, int) { return 4; }), N, 1u).empty(), "level ground has no gas");
	Check(Find_Places(Ground([](int x, int) { return x < 30 ? 0 : 4; }), N, 1u).empty(), "nor has the foot of a straight cliff");

	auto const in_basin = [](int x, int y) { return x >= 20 && x < 33 && y >= 25 && y < 36; };
	std::vector<Spot> const basin = Ground([&](int x, int y) { return in_basin(x, y) ? 2 : 6; });
	std::vector<Place> const places = Find_Places(basin, N, 1u);
	bool inside = !places.empty();
	for (Place const & place : places) {
		inside = inside && in_basin(int(place.X), int(place.Y));
	}
	Check(inside, "it lies in a hollow");
	std::vector<Spot> flooded = basin;
	for (Spot & spot : flooded) {
		spot.IsGround = spot.Level > 2;
	}
	Check(Find_Places(flooded, N, 1u).empty(), "but not over open water");

	std::vector<Spot> vent = Ground([](int, int) { return 0; });
	vent[size_t(12 * N + 40)].IsVent = true;
	std::vector<Place> const by_vent = Find_Places(vent, N, 1u);
	Check(!by_vent.empty() && by_vent[0].X == 40.5f && by_vent[0].Y == 12.5f, "and at every vent");

	std::vector<Spot> swamp = Ground([](int, int) { return 0; });
	for (Spot & spot : swamp) {
		spot.IsSwamp = true;
	}
	std::vector<Place> const all_over = Find_Places(swamp, N, 1u);
	bool apart = true;
	for (size_t i = 0; i < all_over.size(); ++i) {
		for (size_t k = 0; k < i; ++k) {
			apart = apart && std::hypot(all_over[i].X - all_over[k].X, all_over[i].Y - all_over[k].Y) >= Look::APART;
		}
	}
	std::printf("%d places on %d cells of swamp\n", int(all_over.size()), N * N);
	Check(apart && int(all_over.size()) > N * N / 20, "a swamp is full of places, none beside another");
	std::vector<Place> const again = Find_Places(swamp, N, 1u);
	std::vector<Place> const other = Find_Places(swamp, N, 2u);
	Check(again.size() == all_over.size() && again[5].X == all_over[5].X && again[5].Seed == all_over[5].Seed, "the same map has the same places");
	Check(other.size() != all_over.size() || other[5].X != all_over[5].X, "another one has others");
}


/// How much the gas of all places hides at a position and a moment, with a unit's body at another or none.
static float Hidden(std::vector<Place> const & places, float moment, float x, float y, float const * unit)
{
	float clear = 1.0f;
	for (Place const & place : places) {
		for (int half = 0; half < 2; ++half) {
			float const turn = moment + float(place.Seed & 1023u) * (1.0f / 1024.0f) + 0.5f * float(half);
			float const life = turn - std::floor(turn);
			float const carried = Look::DRIFT * (life - 0.5f);
			float const puff_x = place.X + 0.8f * carried;
			float const puff_y = place.Y + 0.6f * carried;
			float const t = std::clamp(std::hypot(puff_x - x, puff_y - y) / Look::RADIUS, 0.0f, 1.0f);
			float const stays = (unit != nullptr) ? Stirred(std::hypot(puff_x - unit[0], puff_y - unit[1]) / Look::RADIUS) : 1.0f;
			clear *= 1.0f - Look::PUFF * Swell(life) * stays * (1.0f - t * t * (3.0f - 2.0f * t));
		}
	}
	return 1.0f - clear;
}


static void Test_Thickness(void)
{
	Check(std::fabs(Swell(0.2f) + Swell(0.7f) - 1.0f) < 0.001f && Swell(0.0f) < 0.001f && Swell(1.0f) < 0.001f, "two puffs in turn are one whole");
	Check(Strength(0.0f, 0.0f) < Strength(0.5f, 0.0f) && Strength(0.5f, 0.0f) < Strength(0.0f, 1.0f) && Strength(1.0f, 1.0f) == 1.0f, "gas is thicker at night and before a storm");

	std::vector<Spot> swamp = Ground([](int, int) { return 0; });
	for (Spot & spot : swamp) {
		spot.IsSwamp = true;
	}
	std::vector<Place> const places = Find_Places(swamp, N, 3u);
	float most = 0.0f;
	double sum = 0.0;
	int count = 0;
	for (int moment = 0; moment < 6; ++moment) {
		for (float y = 20.0f; y < 44.0f; y += 0.5f) {
			for (float x = 20.0f; x < 44.0f; x += 0.5f) {
				float const hidden = Hidden(places, float(moment) * 0.17f, x, y, nullptr);
				most = std::max(most, hidden);
				sum += double(hidden);
				++count;
			}
		}
	}
	std::printf("gas over a swamp hides %.0f%% of the ground, at most %.0f%%\n", 100.0 * sum / count, 100.0f * most);
	Check(most <= Look::MOST && sum / count > 0.05, "all gas together is thin, and there to see");

	// A tall body reaches half a puff's radius up the screen and down.
	static constexpr float UP = 0.55f * 0.7071f * Look::RADIUS;
	float most_of_units = 0.0f;
	for (int moment = 0; moment < 6; ++moment) {
		for (float y = 20.0f; y < 44.0f; y += 0.7f) {
			for (float x = 20.0f; x < 44.0f; x += 0.7f) {
				float const unit[2] = { x, y };
				for (int part = -1; part <= 1; ++part) {
					most_of_units = std::max(most_of_units, Hidden(places, float(moment) * 0.17f, x + float(part) * UP, y + float(part) * UP, unit));
				}
			}
		}
	}
	std::printf("and at most %.0f%% of a unit\n", 100.0f * most_of_units);
	Check(most_of_units <= Look::MOST_OF_UNITS && Stirred(1.0f) > Stirred(0.7f) && Stirred(Look::STIR_FREE) == 1.0f, "it is thinner where a unit stands in it");
}


static void Test_Patches(void)
{
	int bare = 0;
	int full = 0;
	for (int y = 0; y < 200; ++y) {
		for (int x = 0; x < 200; ++x) {
			float const here = Patch(5u, float(x), float(y), 0.0f, 0.0f);
			bare += (here < 0.05f) ? 1 : 0;
			full += (here > 0.95f) ? 1 : 0;
		}
	}
	Check(bare > 200 * 200 / 6 && full > 200 * 200 / 6, "it lies in patches with clear air between them");
	Check(std::fabs(Patch(5u, 30.0f, 40.0f, 0.0f, 0.0f) - Patch(5u, 33.0f, 38.0f, 3.0f, -2.0f)) < 0.001f, "which the wind carries on");
}


int main(void)
{
	Test_Places();
	Test_Thickness();
	Test_Patches();
	if (Failures == 0) {
		std::printf("gasground: all passed\n");
	}
	return Failures == 0 ? 0 : 1;
}
