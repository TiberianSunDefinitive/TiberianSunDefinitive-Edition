#include "lineclip.h"

#include <cstdio>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

bool Inside(int x, int y, int rx, int ry, int rw, int rh)
{
	return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

}

int main()
{
	using LineClip::Clip_Line_To_Rect;

	// Degenerate rects rejected cleanly
	{
		int x0 = 0, y0 = 0, x1 = 10, y1 = 10;
		Expect(!Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 0, 10), "zero width rejected");
		Expect(!Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 0), "zero height rejected");
		Expect(!Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, -5, 10), "negative width rejected");
		Expect(!Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, -5), "negative height rejected");
	}

	// Single points (inside & outside)
	{
		int x0 = 5, y0 = 5, x1 = 5, y1 = 5;
		Expect(Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10) && x0 == 5 && y0 == 5 && x1 == 5 && y1 == 5, "inside point kept");
		int ox0 = 10, oy0 = 5, ox1 = 10, oy1 = 5;
		Expect(!Clip_Line_To_Rect(ox0, oy0, ox1, oy1, 0, 0, 10, 10), "just-outside right edge point rejected");
		int oy2 = 10;
		ox0 = 5; ox1 = 5; oy0 = 10;
		Expect(!Clip_Line_To_Rect(ox0, oy0, ox1, oy2, 0, 0, 10, 10), "just-outside bottom edge point rejected");
	}

	// Inclusive boundary edges
	{
		int x0 = 0, y0 = 0, x1 = 9, y1 = 0;
		Expect(Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10) && x0 == 0 && y0 == 0 && x1 == 9 && y1 == 0, "top edge inclusive");
		x0 = 0; y0 = 9; x1 = 9; y1 = 9;
		Expect(Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10) && x0 == 0 && y0 == 9 && x1 == 9 && y1 == 9, "bottom edge inclusive");
		x0 = 0; y0 = 0; x1 = 0; y1 = 9;
		Expect(Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10) && x0 == 0 && y0 == 0 && x1 == 0 && y1 == 9, "left edge inclusive");
		x0 = 9; y0 = 0; x1 = 9; y1 = 9;
		Expect(Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10) && x0 == 9 && y0 == 0 && x1 == 9 && y1 == 9, "right edge inclusive");
	}

	// Horizontal and vertical crossing and reversed
	{
		int x0 = -5, y0 = 5, x1 = 20, y1 = 5;
		Expect(Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10) && x0 == 0 && y0 == 5 && x1 == 9 && y1 == 5, "horizontal crossing");
		x0 = 20; y0 = 5; x1 = -5; y1 = 5;
		Expect(Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10) && x0 == 9 && y0 == 5 && x1 == 0 && y1 == 5, "reversed horizontal crossing");
		x0 = 5; y0 = -5; x1 = 5; y1 = 20;
		Expect(Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10) && x0 == 5 && y0 == 0 && x1 == 5 && y1 == 9, "vertical crossing");
		x0 = 5; y0 = 20; x1 = 5; y1 = -5;
		Expect(Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10) && x0 == 5 && y0 == 9 && x1 == 5 && y1 == 0, "reversed vertical crossing");
	}

	// Diagonal crossing and corner grazing
	{
		int x0 = -10, y0 = -10, x1 = 19, y1 = 19;
		Expect(Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10) && x0 == 0 && y0 == 0 && x1 == 9 && y1 == 9, "diagonal clipped cleanly");
		x0 = -1; y0 = 1; x1 = 1; y1 = -1;
		Expect(Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10) && Inside(x0, y0, 0, 0, 10, 10) && Inside(x1, y1, 0, 0, 10, 10), "corner graze accepted inside");
		x0 = -10; y0 = 5; x1 = 5; y1 = -10;
		Expect(!Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10), "outside corner miss rejected");
	}

	// Extreme coordinates and steep/shallow lines always terminate inside bounds
	{
		int x0 = -1000000, y0 = -999999, x1 = 1000000, y1 = 1000001;
		Expect(Clip_Line_To_Rect(x0, y0, x1, y1, 10, 20, 100, 80), "extreme diagonal accepted");
		Expect(Inside(x0, y0, 10, 20, 100, 80) && Inside(x1, y1, 10, 20, 100, 80), "extreme diagonal stays inside rect");

		int sx0 = 10, sy0 = -500000, sx1 = 11, sy1 = 500000;
		Expect(Clip_Line_To_Rect(sx0, sy0, sx1, sy1, 10, 20, 100, 80), "steep line terminates");
		Expect(Inside(sx0, sy0, 10, 20, 100, 80) && Inside(sx1, sy1, 10, 20, 100, 80), "steep line inside rect");
	}

	// Completely outside lines rejected
	{
		int x0 = -50, y0 = -50, x1 = -10, y1 = 50;
		Expect(!Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10), "left outside rejected");
		x0 = 20; y0 = 0; x1 = 30; y1 = 30;
		Expect(!Clip_Line_To_Rect(x0, y0, x1, y1, 0, 0, 10, 10), "right outside rejected");
	}

	return failures == 0 ? 0 : 1;
}
