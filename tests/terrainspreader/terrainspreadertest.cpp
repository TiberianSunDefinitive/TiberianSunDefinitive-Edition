/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "terrainspreader.h"

#include <cstdio>
#include <limits>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	// Default detection ensures unmodified Blossom Trees take the stock path.
	TerrainSpreader::Config def;
	Check(TerrainSpreader::Is_Default(def), "default config detected as default");
	auto tweaked = def;
	tweaked.Scattered = true;
	Check(!TerrainSpreader::Is_Default(tweaked), "scattered flag breaks default");
	tweaked = def;
	tweaked.Range = 2;
	Check(!TerrainSpreader::Is_Default(tweaked), "range change breaks default");
	tweaked = def;
	tweaked.StageFalloff = 0.5;
	Check(!TerrainSpreader::Is_Default(tweaked), "falloff change breaks default");

	// Sanitize clamps, swaps inverted pairs, resets NaN/Inf/negative falloff.
	TerrainSpreader::Config dirty;
	dirty.Range = 999;
	dirty.StageMin = 8;
	dirty.StageMax = 3;
	dirty.CountMin = 5;
	dirty.CountMax = -2;
	dirty.StageFalloff = std::numeric_limits<double>::quiet_NaN();
	auto clean = TerrainSpreader::Sanitize(dirty);
	Check(clean.Range == TerrainSpreader::MAX_RANGE, "range clamps to MAX_RANGE");
	Check(clean.StageMin == 3 && clean.StageMax == 8, "inverted stage pair swaps cleanly");
	Check(clean.CountMin == 0 && clean.CountMax == 5, "negative count clamps and swaps cleanly");
	Check(clean.StageFalloff == 0.0, "NaN falloff resets to 0.0");

	dirty.Range = -4;
	dirty.StageFalloff = -1.5;
	clean = TerrainSpreader::Sanitize(dirty);
	Check(clean.Range == 0 && clean.StageFalloff == 0.0, "negative range and falloff clamp to 0");

	// Parse_Pair covers "a,b", "a", trailing comma, whitespace, empty, malformed.
	int lo = 0, hi = 0;
	Check(TerrainSpreader::Parse_Pair("2,6", 5, 5, lo, hi) && lo == 2 && hi == 6, "parses comma-separated pair");
	Check(TerrainSpreader::Parse_Pair(" 4 , 9 ", 5, 5, lo, hi) && lo == 4 && hi == 9, "parses spaced pair");
	Check(TerrainSpreader::Parse_Pair("7", 5, 5, lo, hi) && lo == 7 && hi == 7, "single value sets both min and max");
	Check(TerrainSpreader::Parse_Pair("3,", 5, 5, lo, hi) && lo == 3 && hi == 3, "trailing comma duplicates first value");
	Check(!TerrainSpreader::Parse_Pair("", 5, 8, lo, hi) && lo == 5 && hi == 8, "empty string keeps defaults");
	Check(!TerrainSpreader::Parse_Pair(nullptr, 5, 8, lo, hi) && lo == 5 && hi == 8, "null string keeps defaults");
	Check(!TerrainSpreader::Parse_Pair("abc", 5, 8, lo, hi) && lo == 5 && hi == 8, "non-numeric string keeps defaults");
	Check(!TerrainSpreader::Parse_Pair("2;4", 5, 8, lo, hi) && lo == 5 && hi == 8, "wrong separator keeps defaults");

	// Ring falloff rounding and clamping.
	Check(TerrainSpreader::Stage_For_Ring(5, 0.0, 3, 12) == 5, "zero falloff keeps rolled stage");
	Check(TerrainSpreader::Stage_For_Ring(5, 1.5, 1, 12) == 3, "falloff 1.5 at ring 1 floors 3.5 to 3");
	Check(TerrainSpreader::Stage_For_Ring(5, 1.5, 2, 12) == 2, "falloff 1.5 at ring 2 keeps exact 2");
	Check(TerrainSpreader::Stage_For_Ring(5, 3.0, 3, 12) == 0, "excess falloff clamps to stage 0");
	Check(TerrainSpreader::Stage_For_Ring(20, 0.0, 0, 12) == 11, "stage clamps to frame_count - 1");
	Check(TerrainSpreader::Stage_For_Ring(5, std::numeric_limits<double>::infinity(), 2, 12) == 5, "infinite falloff treated as 0");

	// Disc and ring geometry.
	Check(TerrainSpreader::In_Disc(3, 4, 5), "disc includes exact radius boundary");
	Check(!TerrainSpreader::In_Disc(4, 4, 5), "disc excludes cells outside radius");
	Check(!TerrainSpreader::In_Disc(0, 0, -1), "negative radius disc is empty");
	Check(TerrainSpreader::In_Ring(0, 0, 0), "ring 0 contains origin only");
	Check(!TerrainSpreader::In_Ring(1, 0, 0), "ring 0 excludes neighbors");
	Check(TerrainSpreader::In_Ring(1, 0, 1) && TerrainSpreader::In_Ring(1, 1, 1), "ring 1 includes distance 1 and sqrt(2)");
	Check(!TerrainSpreader::In_Ring(2, 0, 1) && TerrainSpreader::In_Ring(2, 0, 2), "distance 2 falls in ring 2");

	// Deterministic Fisher-Yates shuffle matches identical RNG streams.
	std::vector<int> a{0, 1, 2, 3, 4, 5, 6, 7};
	std::vector<int> b = a;
	unsigned seed_a = 12345u, seed_b = 12345u;
	auto next_rng = [](unsigned & s, int lo_v, int hi_v) {
		s = s * 1664525u + 1013904223u;
		return(lo_v + static_cast<int>(s % static_cast<unsigned>(hi_v - lo_v + 1)));
	};
	TerrainSpreader::Deterministic_Shuffle(a, [&](int x, int y) { return(next_rng(seed_a, x, y)); });
	TerrainSpreader::Deterministic_Shuffle(b, [&](int x, int y) { return(next_rng(seed_b, x, y)); });
	Check(a == b, "deterministic shuffle matches for identical RNG seed");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
