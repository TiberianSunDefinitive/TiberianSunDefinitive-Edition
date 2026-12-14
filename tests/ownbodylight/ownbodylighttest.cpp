/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A structure's light on its own body: placement at the lamp's pixel, the building key, falloff and choice (ownbodylight.h).

#include "ownbodylight.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Near(float a, float b, float tol = 1e-2f)
{
	return(std::fabs(a - b) < tol);
}

int main()
{
	using namespace OwnBodyLight;

	// The light pass projects (X, Y, Z) to sx = (X - Y) x 24/256 - tac_x, sy = (X + Y) x 12/256 - tac_y - Z x zpx.
	{
		float const tac_x = 1234.0f, tac_y = 567.0f, zpx = 30.0f / 256.0f;
		float const px = 812.5f, py = 403.5f;
		for (float z : { 0.0f, 208.0f, 625.0f }) {
			float x = 0.0f, y = 0.0f;
			Place_At_Pixel(px, py, tac_x, tac_y, z, zpx, x, y);
			float const sx = (x - y) * (24.0f / 256.0f) - tac_x;
			float const sy = (x + y) * (12.0f / 256.0f) - tac_y - z * zpx;
			Check(Near(sx, px) && Near(sy, py), "the placed light projects back to the lamp's pixel at any height");
		}
	}

	// The key matches the building record's (tactical.cpp lamp key buildings): footprint centre across and into the view.
	{
		float across = 0.0f, into = 0.0f;
		Building_Key(1024.0f, 512.0f, 4.0f, 3.0f, across, into);
		float const cx = 1024.0f + 2.0f * 256.0f, cy = 512.0f + 1.5f * 256.0f;
		Check(Near(across, (cx - cy) * 0.70710678f) && Near(into, (cx + cy) * 0.70710678f), "building key is the footprint centre, rotated");
	}

	// Falloff: full at the lamp, none at the rim and beyond, falling in between.
	Check(Near(Falloff(0.0f, 0.0f, 40.0f), 1.0f), "falloff is 1 at the lamp's pixel");
	Check(Near(Falloff(40.0f, 0.0f, 40.0f), 0.0f) && Near(Falloff(0.0f, 60.0f, 40.0f), 0.0f), "falloff is 0 at the rim and past it");
	Check(Falloff(10.0f, 0.0f, 40.0f) > Falloff(20.0f, 0.0f, 40.0f) && Falloff(20.0f, 0.0f, 40.0f) > Falloff(30.0f, 0.0f, 40.0f), "falloff falls with distance");
	Check(Near(Falloff(12.0f, 0.0f, 40.0f), Falloff(0.0f, 12.0f, 40.0f)), "falloff is round in view pixels");

	// One strength, partial.
	Check(SHARE > 0.0f && SHARE < 1.0f, "own body share is partial");

	// The strongest few, equals by place, so the choice holds from frame to frame.
	{
		std::vector<Candidate> list;
		float const strengths[] = { 0.2f, 0.5f, 0.5f, 0.1f, 0.4f };
		float const places[] = { 5.0f, 9.0f, 3.0f, 1.0f, 2.0f };
		for (int i = 0; i < 5; i++) {
			Candidate c;
			c.Strength = strengths[i];
			c.ViewX = places[i];
			c.Index = i;
			list.push_back(c);
		}
		std::vector<Candidate> again = list;
		Keep_Strongest(list, 3);
		Check(list.size() == 3, "keeps PER_BUILDING at most");
		Check(list[0].Index == 2 && list[1].Index == 1 && list[2].Index == 4, "strongest first, equals left to right");
		std::reverse(again.begin(), again.end());
		Keep_Strongest(again, 3);
		Check(again[0].Index == 2 && again[1].Index == 1 && again[2].Index == 4, "the choice does not depend on the gathering order");
		std::vector<Candidate> few(1);
		Keep_Strongest(few, 3);
		Check(few.size() == 1, "fewer than the limit are all kept");
	}

	if (Failures != 0) {
		std::printf("%d check(s) FAILED\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
