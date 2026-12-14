/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Contact darkening field (contactfield.h): only cliff bases, walls and structure perimeters darken.

#include "contactfield.h"

#include <cmath>
#include <cstdio>
#include <functional>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

using namespace ContactField;

int const CELLS = 16;

// Ground from a height in leptons per texel centre (map position in cells).
void Fill(Field & f, std::function<float(float, float)> const & leptons)
{
	Resize(f, CELLS);
	int const side = Side(f);
	for (int ty = 0; ty < side; ++ty) {
		for (int tx = 0; tx < side; ++tx) {
			float const x = (float(tx) + 0.5f) / float(TEXELS);
			float const y = (float(ty) + 0.5f) / float(TEXELS);
			f.Ground[size_t(ty) * size_t(side) + size_t(tx)] = uint16_t(leptons(x, y) * CODE + 0.5f);
		}
	}
}

void Bake(Field & f)
{
	Occluders(f, 0, 0, f.Cells - 1, f.Cells - 1);
	Contact(f, 0, 0, f.Cells - 1, f.Cells - 1);
}

int Max_Raw(Field const & f)
{
	int m = 0;
	for (uint8_t v : f.Raw) {
		m = std::max(m, int(v));
	}
	return m;
}

int Raw_At(Field const & f, int tx, int ty)
{
	return f.Raw[size_t(ty) * size_t(Side(f)) + size_t(tx)];
}

}

int main()
{
	Field f;

	Fill(f, [](float, float) { return 208.0f; });
	Bake(f);
	Check(Max_Raw(f) == 0, "flat ground takes no contact");

	// A plane ramp, one level a cell, as CellClass::Get_Height gives it (continuous across cell borders).
	Fill(f, [](float x, float) { return x * 104.0f; });
	Bake(f);
	Check(Max_Raw(f) == 0, "a plane ramp takes no contact");

	// A ridge: up one level a cell, then down.
	Fill(f, [](float x, float) { return (8.0f - std::abs(x - 8.0f)) * 104.0f; });
	Bake(f);
	Check(Max_Raw(f) == 0, "a crest and the folds beside it take no contact");

	// A valley between two ramps (a concave fold, the lattice the design prototype drew on ramp ground).
	Fill(f, [](float x, float) { return std::abs(x - 8.0f) * 104.0f; });
	Bake(f);
	Check(Max_Raw(f) == 0, "a concave fold between ramps takes no contact");

	// A one-level step is not a cliff.
	Fill(f, [](float x, float) { return x < 8.0f ? 0.0f : 104.0f; });
	Bake(f);
	Check(Max_Raw(f) == 0, "a one-level step takes no contact");

	// A four-level cliff on the border x = 8: the foot darkens, falling off by REACH, the top edge does not.
	Fill(f, [](float x, float) { return x < 8.0f ? 0.0f : 416.0f; });
	Bake(f);
	int const foot = Raw_At(f, 31, 20);
	int const near = Raw_At(f, 29, 20);
	int const far = Raw_At(f, 32 - REACH - 1, 20);
	Check(foot > 0, "the texel at a cliff's foot takes contact");
	Check(near > 0 && near < foot, "contact falls off away from the foot");
	Check(far == 0, "contact ends beyond REACH");
	Check(Raw_At(f, 32, 20) == 0 && Raw_At(f, 34, 20) == 0, "the cliff's top edge takes none (no lip darkening)");
	Check(Texel_Kind(f, 32, 20) == KIND_CLIFF && Texel_Kind(f, 33, 20) == KIND_GROUND, "only the top edge row casts");
	Check(Blurred(f, 32, 20) == 0 && Blurred(f, 31, 20) > 0, "the blur keeps the foot's contact off the cliff's top edge");

	// A structure body: its own texels take none, the ground beside it does, and less on the side its painted
	// shadow covers (map -Y of it).
	Fill(f, [](float, float) { return 0.0f; });
	for (int cy = 6; cy < 10; ++cy) {
		for (int cx = 6; cx < 10; ++cx) {
			f.Kind[size_t(cy) * CELLS + size_t(cx)] = KIND_BODY;
			f.Raise[size_t(cy) * CELLS + size_t(cx)] = uint16_t(400.0f * CODE);
		}
	}
	Bake(f);
	Check(Raw_At(f, 30, 30) == 0 && Blurred(f, 25, 25) == 0, "texels inside a structure take none");
	int const below = Raw_At(f, 31, 23);		// Map -Y of the body: the body lies toward +Y.
	int const above = Raw_At(f, 31, 40);		// Map +Y of it.
	Check(above > 0 && below > 0, "the ground round a structure takes contact");
	Check(below < above, "the side its painted shadow covers takes less");
	Check(Raw_At(f, 31, 23 - REACH) == 0, "a structure's contact ends by REACH");

	// A wall run.
	Fill(f, [](float, float) { return 104.0f; });
	for (int cx = 2; cx < 14; ++cx) {
		f.Kind[size_t(8) * CELLS + size_t(cx)] = KIND_WALL;
		f.Raise[size_t(8) * CELLS + size_t(cx)] = uint16_t(120.0f * CODE);
	}
	Bake(f);
	Check(Raw_At(f, 30, 31) > 0 && Raw_At(f, 30, 36) > 0, "both sides of a wall take contact");
	Check(Raw_At(f, 30, 33) == 0, "the wall's own cell takes none");

	// Off the map: a void neighbour makes no cliff, and void texels take nothing.
	Fill(f, [](float x, float) { return x < 8.0f ? 0.0f : 416.0f; });
	int const side = Side(f);
	for (int ty = 0; ty < side; ++ty) {
		for (int tx = 0; tx < 32; ++tx) {
			f.Ground[size_t(ty) * size_t(side) + size_t(tx)] = VOID_CODE;
		}
	}
	Bake(f);
	Check(Max_Raw(f) == 0, "the map edge casts nothing and takes nothing");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
