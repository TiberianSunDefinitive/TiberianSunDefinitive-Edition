/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "watersurf.h"

#include <cstdio>

using namespace WaterSurf;

static int Failures = 0;


static void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}


struct TestMap
{
	int N;
	std::vector<uint8_t> Mask, OnMap, Wide, Steep, Out;

	explicit TestMap(int n) : N(n), Mask(size_t(n * n * MASK_SUB * MASK_SUB), 0), OnMap(size_t(n * n), 1), Wide(size_t(n * n), 255), Steep(size_t(n * n), 0) {}
	uint8_t & Texel(int x, int y) { return Mask[size_t(x) + size_t(y) * size_t(N * MASK_SUB)]; }
	void Run(float shift = 0.0f, float steep_shift = 0.0f) { Build(N, Mask.data(), OnMap.data(), Wide.data(), Steep.data(), shift, steep_shift, Out); }
	float Distance(int x, int y) const { return Distance_Of(Out[(size_t(x) + size_t(y) * size_t(N * SUB)) * 4u]); }
	int Bank(int x, int y) const { return Out[(size_t(x) + size_t(y) * size_t(N * SUB)) * 4u + 2u]; }
};


/// The distance of a texel's middle from the nearest texel of the other sort by looking at all of them, before the mean.
static float Plain_Distance(TestMap & map, int x, int y)
{
	int parts = 0;
	for (int k = 0; k < 4; ++k) {
		parts += map.Texel(x * 2 + k % 2, y * 2 + k / 2);
	}
	bool const water = parts >= 2;
	float best = 1.0e9f;
	for (int my = 0; my < map.N * MASK_SUB; ++my) {
		for (int mx = 0; mx < map.N * MASK_SUB; ++mx) {
			if ((map.Texel(mx, my) != 0) != water) {
				float const dx = float(mx) + 0.5f - float(x * 2 + 1);
				float const dy = float(my) + 0.5f - float(y * 2 + 1);
				best = std::min(best, std::sqrt(dx * dx + dy * dy));
			}
		}
	}
	float const away = std::max(best - 0.5f, 0.0f) / float(MASK_SUB);
	return water ? away : -away;
}


int main()
{
	Check(Distance_Byte(-9.0f) == 0 && Distance_Byte(9.0f) == 255 && std::fabs(Distance_Of(Distance_Byte(0.5f)) - 0.5f) < 0.014f, "a distance keeps to a fiftieth of a cell");

	// A straight coast: water from column 40 of 64 on.
	TestMap coast(16);
	for (int y = 0; y < 64; ++y) {
		for (int x = 40; x < 64; ++x) {
			coast.Texel(x, y) = 1;
		}
	}
	for (int y = 0; y < 16; ++y) {
		coast.Steep[size_t(9 + y * 16)] = (y >= 10) ? 255 : 0;
	}
	coast.Run();
	bool straight = true;
	for (int x = 18; x < 30; ++x) {
		straight = straight && std::fabs(coast.Distance(x, 12) - std::clamp((float(x) + 0.5f) * 0.5f - 10.0f, -LAND, SEA)) < 0.07f;
	}
	Check(straight, "a straight coast gives straight lines, land below nought");
	Check(coast.Bank(24, 24) > 250 && coast.Bank(24, 8) == 0 && coast.Bank(19, 24) > 200 && coast.Bank(19, 8) == 0, "water knows how steep its nearest bank is");
	Check(coast.Out[(24 + 8 * 32) * 4 + 1] == 255 && coast.Out[(24 + 8 * 32) * 4 + 3] == 0, "how wide the water is goes along");
	TestMap shifted(coast);
	shifted.Run(0.25f, 0.5f);
	Check(std::fabs(shifted.Distance(22, 12) - coast.Distance(22, 12) - 0.25f) < 0.03f && std::fabs(shifted.Distance(22, 26) - coast.Distance(22, 26) - 0.5f) < 0.03f,
		"the edge can lie further inland than the mask has it, more so at a steep bank");

	// The sea runs on past the map's rim, and land there is no shore.
	TestMap rim(16);
	std::fill(rim.Mask.begin(), rim.Mask.end(), uint8_t(1));
	for (int y = 0; y < 16; ++y) {
		for (int x = 12; x < 16; ++x) {
			rim.OnMap[size_t(x + y * 16)] = 0;
			for (int k = 0; k < 16; ++k) {
				rim.Texel(x * 4 + k % 4, y * 4 + k / 4) = 0;
			}
		}
	}
	rim.Run();
	bool open = true;
	for (int x = 0; x < 24; ++x) {
		open = open && rim.Distance(x, 16) > SEA - 0.001f;
	}
	Check(open, "the map's rim is no shore");

	// Any shape: the same as looking at every texel.
	TestMap blot(12);
	uint32_t seed = 77;
	for (int k = 0; k < 14; ++k) {
		seed = seed * 1664525u + 1013904223u;
		int const cx = int((seed >> 8) % 48u);
		int const cy = int((seed >> 16) % 48u);
		int const r = 2 + int((seed >> 24) % 7u);
		for (int y = 0; y < 48; ++y) {
			for (int x = 0; x < 48; ++x) {
				if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) {
					blot.Texel(x, y) = 1;
				}
			}
		}
	}
	blot.Run();
	float worst = 0.0f;
	for (int y = 1; y < 23; ++y) {
		for (int x = 1; x < 23; ++x) {
			float sum = 0.0f;
			for (int k = 0; k < 9; ++k) {
				float const w = float((2 - std::abs(k % 3 - 1)) * (2 - std::abs(k / 3 - 1))) / 16.0f;
				sum += Plain_Distance(blot, x + k % 3 - 1, y + k / 3 - 1) * w;
			}
			worst = std::max(worst, std::fabs(std::clamp(sum, -LAND, SEA) - blot.Distance(x, y)));
		}
	}
	Check(worst < 0.02f, "any shape has the distances a full search finds");

	// No water, and nothing but water.
	TestMap dry(8);
	dry.Run();
	Check(dry.Distance(5, 5) == -LAND, "land without water lies far inland");

	Check(Wide_Share(0.5f, 0.0f, false) == 0.0f && Wide_Share(0.8f, 0.0f, false) == 1.0f, "a pond has no surf, a wide lake has");
	Check(Wide_Share(0.8f, 0.9f, false) == 0.0f && Wide_Share(0.8f, 0.0f, true) == 0.0f, "nor has a river, however wide");

	float params[PARAM_ROWS * 4];
	Fill_Params(1.0f, params);
	Check(params[0] == 1.0f && params[16] + params[17] < 1.0f && params[27] > 0.0f, "a wave is back in the sea before the next one comes");
	Check((Look::RISE + Look::FALL + Look::DRY) > Look::PERIOD, "the lowest sand never quite dries");

	if (Failures == 0) {
		std::printf("watersurf: all checks passed\n");
	}
	return Failures == 0 ? 0 : 1;
}
