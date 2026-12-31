/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The preview pictures beside the rows of Options (optionpreview.h): the file of a setting at its value, and how
// a picture is fitted to its pane.

#include "optionpreview.h"

#include <cmath>
#include <cstdio>
#include <set>

using namespace OptionPreview;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) ++Failures;
}


static bool Near(double a, double b)
{
	return(std::fabs(a - b) < 0.0001);
}


static void Test_Stems(void)
{
	Check(Stem(Subject::Screen, 7) == "display", "the game picture has one file whatever the value");
	Check(Stem(Subject::AntiAlias, 2) == "aa_2" && Stem(Subject::Anisotropy, 3) == "aniso_3" && Stem(Subject::Supersampling, 0) == "ssaa_0",
		"a mode is named by the option's own number");
	Check(Stem(Subject::Crowds, 3) == "crowds_3" && Stem(Subject::Crowds, 9) == "crowds_3" && Stem(Subject::Grass, -4) == "grass_0",
		"a value outside the setting's range takes the nearest picture");
	Check(Stem(Subject::Collapse, -1) == "collapse_off" && Stem(Subject::Collapse, 0) == "collapse_0" && Stem(Subject::Collapse, 2) == "collapse_2",
		"the collapse is off or one of its styles");
	Check(Stem(Subject::None, 0).empty(), "a setting without a picture has no file");
}


static void Test_Steps(void)
{
	Check(Stem(Subject::Sharpening, 0) == "sharp_00" && Stem(Subject::Sharpening, 50) == "sharp_50" && Stem(Subject::Sharpening, 100) == "sharp_100",
		"sharpening has a picture for every tenth");
	Check(Stem(Subject::Sharpening, 34) == "sharp_30" && Stem(Subject::Sharpening, 35) == "sharp_40", "a value between takes the nearer tenth");
	Check(Stem(Subject::SoftEdge, 5) == "shroud_05" && Stem(Subject::SoftEdge, 40) == "shroud_40", "the soft edge runs from half a cell to four");
	Check(Stem(Subject::SoftEdge, 22) == "shroud_20" && Stem(Subject::SoftEdge, 23) == "shroud_25" && Stem(Subject::SoftEdge, 0) == "shroud_05",
		"a width between takes the nearer half cell");
}


static void Test_Interface(void)
{
	std::set<std::string> names;
	for (int bars = 0; bars < 4; bars++) {
		for (int bits = 0; bits < 8; bits++) names.insert(Units_Stem(bars, (bits & 4) != 0, (bits & 2) != 0, (bits & 1) != 0));
	}
	Check(names.size() == 32, "the units' picture differs for every combination");
	Check(Units_Stem(1, true, false, true) == "units_1101", "bars, indicators, hidden objects, target lines in that order");
	Check(Units_Stem(1, true, false, true, 3) == "units_1101_3" && Units_Stem(1, true, false, true, 0) == "units_1101" && Units_Stem(1, false, false, true, 3) == "units_1001",
		"a look of its own is named last, and only the sharp indicators have one");
	Check(Side_Stem(true, false) == "side_10" && Side_Stem(false, true) == "side_01", "captions, then the colours");
}


static void Test_Pages(void)
{
	bool good = true;
	for (Page page : {Page::Display, Page::World, Page::Animation}) {
		PictureType const * const first = Find(Default_Subject(page));
		good = good && first != nullptr && first->On == page;
	}
	Check(good, "each Video page opens with a picture of its own");
	Check(Default_Subject(Page::None) == Subject::None && Parts(Page::None) == 0, "a page without a pane has no picture");

	std::set<Subject> seen;
	for (PictureType const & picture : Pictures) seen.insert(picture.Of);
	Check(seen.size() == sizeof(Pictures) / sizeof(Pictures[0]), "no setting is listed twice");

	BoxType const whole = Pane(Page::Interface);
	BoxType const units = Pane(Page::Interface, 0);
	BoxType const side = Pane(Page::Interface, 1);
	Check(Near(units.X, whole.X) && Near(units.X + units.W, side.X) && Near(side.X + side.W, whole.X + whole.W) && Near(side.H, whole.H),
		"the two parts of the Interface pane fill it side by side");
	Check(Near(whole.Y - Pane(Page::Display).Y, 200.0) && Near(whole.Y + whole.H, Pane(Page::Display).Y + Pane(Page::Display).H),
		"the Interface pane starts two rows lower than the Display one and ends with it");
	Check(Near(Pane(Page::World).Y, 340.0) && Near(Pane(Page::World, 0).H, 1394.0) && Near(Pane(Page::Display).Y, 874.0),
		"the pane is tall beside one column and low under a group");
}


static void Test_Cover(void)
{
	BoxType const cut = Cover(960, 944, 952, 930);
	Check(Near(cut.X, 4.0) && Near(cut.Y, 7.0) && Near(cut.W, 952.0) && Near(cut.H, 930.0), "a picture a few pixels larger is cut, not resampled");
	BoxType const small = Cover(960, 944, 714, 697);
	Check(Near(small.W, 960.0) && small.H < 944.0 && Near(small.Y * 2.0 + small.H, 944.0) && Near(small.W / small.H, 714.0 / 697.0),
		"a smaller pane shows the full width, the height cut evenly");
	BoxType const large = Cover(960, 690, 1428, 1026);
	Check(Near(large.W / large.H, 1428.0 / 1026.0) && large.W <= 960.0 && large.H <= 690.0, "a larger pane is covered in its own proportion");
	BoxType const upper = Cover(660, 684, 988, 926, true);
	Check(Near(upper.Y, 0.0) && Near(upper.W, 660.0) && upper.H < 684.0 && Near(upper.W / upper.H, 988.0 / 926.0), "from the top, only the lower edge is cut");
	Check(Near(Cover(0, 10, 10, 10).W, 0.0), "an empty picture covers nothing");
}


static void Test_Loupe(void)
{
	Check(Loupe_Factor(320, 230, 714, 513) == 3 && Loupe_Factor(320, 230, 952, 684) == 3 && Loupe_Factor(320, 230, 1428, 1026) == 5,
		"loupe pixels are repeated often enough to fill the pane");
	Check(Loupe_Factor(960, 690, 714, 513) == 1, "a loupe picture is never shrunk");
}


static void Test_Screen(void)
{
	ScreenType const plain = Fit_Screen(960, 690, 1428, 1026, false);
	Check(Near(plain.Scale, 2.5) && plain.X == 0 && plain.Y == 0 && plain.W == 1428 && plain.H == 1026, "without integer scaling the picture fills the screen 2.5 times");
	ScreenType const whole = Fit_Screen(960, 690, 1428, 1026, true);
	Check(Near(whole.Scale, 2.0) && whole.W == 1142 && whole.H == 820 && whole.X == 143 && whole.Y == 103, "integer scaling draws it twice, a border around it");
	ScreenType const vast = Fit_Screen(960, 690, 2856, 2052, false);
	Check(vast.Scale > 2.5 && 960 * vast.Scale >= 2856.0 && 690 * vast.Scale >= 2052.0, "a pane larger than the picture raises the scale");
}


static void Test_Taps(void)
{
	bool same = true;
	for (int at = 0; at < 40; at++) {
		double const position = (at + 0.5) / 2.0;
		TapType const plain = Tap(position, 2.0, Filter::Nearest);
		for (Filter filter : {Filter::Linear, Filter::PixelArt}) {
			TapType const tap = Tap(position, 2.0, filter);
			int const main = tap.Share < 0.5 ? tap.A : tap.B;
			same = same && main == plain.A && (tap.A == tap.B || Near(tap.Share, 0.0) || Near(tap.Share, 1.0));
		}
	}
	Check(same, "at twice the size every filter repeats whole pixels");

	bool nearest = true;
	bool pixelart = true;
	bool linear = true;
	int blends[2] = {};
	for (int at = 0; at < 50; at++) {
		double const position = (at + 0.5) / 2.5;
		TapType const plain = Tap(position, 2.5, Filter::Nearest);
		TapType const sharp = Tap(position, 2.5, Filter::PixelArt);
		TapType const soft = Tap(position, 2.5, Filter::Linear);
		nearest = nearest && plain.A == (int)std::floor(position) && plain.A == plain.B;
		pixelart = pixelart && sharp.B == sharp.A + 1 && sharp.Share >= 0.0 && sharp.Share <= 1.0;
		linear = linear && soft.B - soft.A >= 0 && soft.B - soft.A <= 1 && soft.Share >= 0.0 && soft.Share < 1.0;
		blends[0] += sharp.Share > 0.0001 && sharp.Share < 0.9999;
		blends[1] += soft.A != soft.B && soft.Share > 0.0001;
	}
	Check(nearest, "nearest reads one pixel");
	Check(pixelart && blends[0] > 0 && blends[0] <= 20, "pixel art blends at the seams of pixels only");
	Check(linear && blends[1] >= blends[0], "linear blends at least as widely");
}


int main(void)
{
	Test_Stems();
	Test_Steps();
	Test_Interface();
	Test_Pages();
	Test_Cover();
	Test_Loupe();
	Test_Screen();
	Test_Taps();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
