/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "movieview.h"

#include <cstdio>

namespace {

int _Failures = 0;

void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAIL: %s\n", what);
		_Failures++;
	}
}

void Check_Rect(MovieView::Rect const & r, int x, int y, int w, int h, char const * what)
{
	if (r.X != x || r.Y != y || r.Width != w || r.Height != h) {
		std::printf("FAIL: %s (got %d,%d %dx%d, want %d,%d %dx%d)\n",
			what, r.X, r.Y, r.Width, r.Height, x, y, w, h);
		_Failures++;
	}
}

}	// namespace


int main(void)
{
	// Filter names round-trip case-insensitively and wrap cleanly.
	for (int f = 0; f < MovieView::FILTER_COUNT; f++) {
		Check(MovieView::Filter_From_Name(MovieView::Filter_Name(f), -1) == f, "filter round-trip");
		Check(MovieView::Filter_Info(f).Label != nullptr && MovieView::Filter_Info(f).Label[0] != '\0', "filter label");
		Check(MovieView::Filter_Info(f).Tip != nullptr && MovieView::Filter_Info(f).Tip[0] != '\0', "filter tip");
	}
	Check(MovieView::Filter_From_Name("restore", -1) == MovieView::FILTER_RESTORE, "filter case-insensitive");
	Check(MovieView::Filter_From_Name("restorededither", -1) == MovieView::FILTER_RESTORE_DEDITHER, "dedither case-insensitive");
	Check(MovieView::Filter_From_Name("aiclearreality", -1) == MovieView::FILTER_AI_CLEARREALITY, "ai clearreality case-insensitive");
	Check(MovieView::Filter_From_Name("aiclearrealitysoft", -1) == MovieView::FILTER_AI_CLEARREALITY_SOFT, "ai clearreality soft case-insensitive");
	Check(MovieView::Filter_From_Name("unknown", MovieView::FILTER_SMOOTH) == MovieView::FILTER_SMOOTH, "filter fallback");
	Check(MovieView::Filter_From_Name(nullptr, MovieView::FILTER_SHARP) == MovieView::FILTER_SHARP, "filter null fallback");
	Check(MovieView::Filter_Next(MovieView::FILTER_COUNT - 1, 1) == 0, "filter wrap forward");
	Check(MovieView::Filter_Next(0, -1) == MovieView::FILTER_COUNT - 1, "filter wrap backward");
	Check(!MovieView::Filter_Uses_Restore(MovieView::FILTER_SHARP), "sharp no restore");
	Check(!MovieView::Filter_Uses_Restore(MovieView::FILTER_SMOOTH), "smooth no restore");
	Check(MovieView::Filter_Uses_Restore(MovieView::FILTER_RESTORE), "restore uses restore");
	Check(!MovieView::Filter_Uses_DeDither(MovieView::FILTER_RESTORE), "restore default no dedither");
	Check(MovieView::Filter_Uses_Restore(MovieView::FILTER_RESTORE_DEDITHER), "restore+dedither uses restore");
	Check(MovieView::Filter_Uses_DeDither(MovieView::FILTER_RESTORE_DEDITHER), "restore+dedither uses dedither");
	Check(!MovieView::Filter_Uses_Ai(MovieView::FILTER_RESTORE_DEDITHER), "restore+dedither not ai");
	Check(MovieView::Filter_Ai_Variant(MovieView::FILTER_RESTORE) == -1, "restore no ai variant");
	Check(MovieView::Filter_Uses_Ai(MovieView::FILTER_AI_CLEARREALITY), "ai cr uses ai");
	Check(MovieView::Filter_Ai_Variant(MovieView::FILTER_AI_CLEARREALITY) == 0, "ai cr variant 0");
	Check(MovieView::Filter_Uses_Restore(MovieView::FILTER_AI_CLEARREALITY), "ai cr uses restore");
	Check(MovieView::Filter_Uses_DeDither(MovieView::FILTER_AI_CLEARREALITY), "ai cr uses dedither");
	Check(MovieView::Filter_Uses_Ai(MovieView::FILTER_AI_CLEARREALITY_SOFT), "ai cr soft uses ai");
	Check(MovieView::Filter_Ai_Variant(MovieView::FILTER_AI_CLEARREALITY_SOFT) == 1, "ai cr soft variant 1");

	// Shape names round-trip and accept the CRT alias.
	for (int s = 0; s < MovieView::SHAPE_COUNT; s++) {
		Check(MovieView::Shape_From_Name(MovieView::Shape_Name(s), -1) == s, "shape round-trip");
		Check(MovieView::Shape_Info(s).Label != nullptr && MovieView::Shape_Info(s).Label[0] != '\0', "shape label");
		Check(MovieView::Shape_Info(s).Tip != nullptr && MovieView::Shape_Info(s).Tip[0] != '\0', "shape tip");
	}
	Check(MovieView::Shape_From_Name("original", -1) == MovieView::SHAPE_ORIGINAL, "shape original");
	Check(MovieView::Shape_From_Name("4:3", -1) == MovieView::SHAPE_CRT_4X3, "shape 4:3");
	Check(MovieView::Shape_From_Name("CRT", -1) == MovieView::SHAPE_CRT_4X3, "shape CRT alias");
	Check(MovieView::Shape_From_Name("FILL", -1) == MovieView::SHAPE_FILL, "shape fill");
	Check(MovieView::Shape_From_Name("bogus", MovieView::SHAPE_ORIGINAL) == MovieView::SHAPE_ORIGINAL, "shape fallback");
	Check(MovieView::Shape_Next(MovieView::SHAPE_COUNT - 1, 1) == 0, "shape wrap forward");
	Check(MovieView::Shape_Next(0, -1) == MovieView::SHAPE_COUNT - 1, "shape wrap backward");

	// Classic 640x400 movie on 1920x1080 (16:9).
	Check_Rect(MovieView::Compute_Rect(640, 400, 1920, 1080, MovieView::SHAPE_ORIGINAL), 96, 0, 1728, 1080, "640x400 original on 1080p");
	Check_Rect(MovieView::Compute_Rect(640, 400, 1920, 1080, MovieView::SHAPE_CRT_4X3), 240, 0, 1440, 1080, "640x400 4:3 on 1080p");
	Check_Rect(MovieView::Compute_Rect(640, 400, 1920, 1080, MovieView::SHAPE_FILL), 0, 0, 1920, 1080, "640x400 fill on 1080p");

	// Classic 640x400 movie on 3840x2160 (4K 16:9).
	Check_Rect(MovieView::Compute_Rect(640, 400, 3840, 2160, MovieView::SHAPE_ORIGINAL), 192, 0, 3456, 2160, "640x400 original on 4K");
	Check_Rect(MovieView::Compute_Rect(640, 400, 3840, 2160, MovieView::SHAPE_CRT_4X3), 480, 0, 2880, 2160, "640x400 4:3 on 4K");
	Check_Rect(MovieView::Compute_Rect(640, 400, 3840, 2160, MovieView::SHAPE_FILL), 0, 0, 3840, 2160, "640x400 fill on 4K");

	// Classic 640x400 movie on 1280x1024 (5:4 letterboxed).
	Check_Rect(MovieView::Compute_Rect(640, 400, 1280, 1024, MovieView::SHAPE_ORIGINAL), 0, 112, 1280, 800, "640x400 original on 5:4");
	Check_Rect(MovieView::Compute_Rect(640, 400, 1280, 1024, MovieView::SHAPE_CRT_4X3), 0, 32, 1280, 960, "640x400 4:3 on 5:4");

	// Classic 640x400 movie on 3440x1440 (21:9 ultrawide).
	Check_Rect(MovieView::Compute_Rect(640, 400, 3440, 1440, MovieView::SHAPE_ORIGINAL), 568, 0, 2304, 1440, "640x400 original on 21:9");
	Check_Rect(MovieView::Compute_Rect(640, 400, 3440, 1440, MovieView::SHAPE_CRT_4X3), 760, 0, 1920, 1440, "640x400 4:3 on 21:9");

	// Widescreen 1280x720 MP4 replacement keeps 16:9 under both Original and 4:3.
	Check_Rect(MovieView::Compute_Rect(1280, 720, 1920, 1080, MovieView::SHAPE_ORIGINAL), 0, 0, 1920, 1080, "1280x720 original on 1080p");
	Check_Rect(MovieView::Compute_Rect(1280, 720, 1920, 1080, MovieView::SHAPE_CRT_4X3), 0, 0, 1920, 1080, "1280x720 4:3 preserves 16:9");

	// Small transmission 140x110 (1.2727 aspect) in cutscene archive full screen.
	MovieView::Rect const small = MovieView::Compute_Rect(140, 110, 1920, 1080, MovieView::SHAPE_ORIGINAL);
	Check(small.Height == 1080 && small.Width == 1374 && small.X == 273 && small.Y == 0, "140x110 original on 1080p");

	// Degenerate dimensions return empty rect.
	Check_Rect(MovieView::Compute_Rect(0, 400, 1920, 1080, MovieView::SHAPE_ORIGINAL), 0, 0, 0, 0, "zero movie width");
	Check_Rect(MovieView::Compute_Rect(640, 400, 1920, 0, MovieView::SHAPE_FILL), 0, 0, 0, 0, "zero screen height");

	std::printf("movieview: %s (%d failure(s))\n", _Failures == 0 ? "PASS" : "FAIL", _Failures);
	return(_Failures == 0 ? 0 : 1);
}
