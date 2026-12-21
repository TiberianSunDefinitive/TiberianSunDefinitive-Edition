/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #474 (UI.INI TextLabelOutline and TextLabelBackgroundTransparency).

#include "textlabelstyle.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_File(char const * relative_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + relative_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		return {};
	}
	return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

void Test_Clamp_Transparency(void)
{
	Check(TextLabelStyle::Clamp_Transparency(-5) == 0, "negative transparency clamps to 0");
	Check(TextLabelStyle::Clamp_Transparency(0) == 0, "0 transparency stays 0");
	Check(TextLabelStyle::Clamp_Transparency(50) == 50, "50 transparency stays 50");
	Check(TextLabelStyle::Clamp_Transparency(100) == 100, "100 transparency stays 100");
	Check(TextLabelStyle::Clamp_Transparency(150) == 100, "transparency above 100 clamps to 100");
	Check(!TextLabelStyle::Use_Translucent_Background(0), "0 transparency disables translucent background");
	Check(TextLabelStyle::Use_Translucent_Background(1), "positive transparency enables translucent background");
}

void Test_Apply_Outline(void)
{
	int const shadow_mask = static_cast<int>(TPF_NOSHADOW | TPF_DROPSHADOW | TPF_FULLSHADOW | TPF_LIGHTSHADOW);
	for (TextPrintType flag : {TPF_FULLSHADOW, TPF_DROPSHADOW, TPF_LIGHTSHADOW, TPF_NOSHADOW}) {
		TextPrintType const style = static_cast<TextPrintType>(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_CENTER | flag);
		Check(TextLabelStyle::Apply_Outline(style, true) == style, "outline=true preserves shadow flags unchanged");
		TextPrintType const stripped = TextLabelStyle::Apply_Outline(style, false);
		Check((static_cast<int>(stripped) & shadow_mask) == static_cast<int>(TPF_NOSHADOW),
			"outline=false clears every other shadow bit and sets TPF_NOSHADOW");
		Check((static_cast<int>(stripped) & ~shadow_mask) == (static_cast<int>(style) & ~shadow_mask),
			"outline=false preserves font, alignment and gradient flags");
	}
}

void Test_Background_Rect(void)
{
	auto const left = TextLabelStyle::Compute_Background_Rect(
		10, 20, 80, 12, -1, TPF_6PT_GRAD, 0, 0, 640, 480, false, 0);
	Check(left.X == 10 && left.Y == 20 && left.Width == 80 && left.Height == 12,
		"left-aligned unclipped rect matches text bounds");

	auto const empty = TextLabelStyle::Compute_Background_Rect(
		10, 20, 0, 12, -1, TPF_6PT_GRAD, 0, 0, 640, 480, false, 0);
	Check(!empty.Is_Valid(), "zero-width text yields empty rect");

	auto const trimmed = TextLabelStyle::Compute_Background_Rect(
		10, 20, 80, 12, -1, TPF_6PT_GRAD, 0, 0, 640, 480, true, 6);
	Check(trimmed.Width == 74, "trailing space trims background width");

	auto const clamped = TextLabelStyle::Compute_Background_Rect(
		10, 20, 80, 12, 50, TPF_6PT_GRAD, 0, 0, 640, 480, false, 0);
	Check(clamped.Width == 50, "positive PixWidth caps background width");

	auto const zero_pix = TextLabelStyle::Compute_Background_Rect(
		10, 20, 80, 12, 0, TPF_6PT_GRAD, 0, 0, 640, 480, false, 0);
	Check(!zero_pix.Is_Valid(), "PixWidth=0 yields empty rect");

	auto const centered = TextLabelStyle::Compute_Background_Rect(
		100, 20, 40, 12, -1, static_cast<TextPrintType>(TPF_6PT_GRAD | TPF_CENTER), 0, 0, 640, 480, false, 0);
	Check(centered.X == 80 && centered.Width == 40, "TPF_CENTER centers background rect");

	auto const right = TextLabelStyle::Compute_Background_Rect(
		100, 20, 40, 12, -1, static_cast<TextPrintType>(TPF_6PT_GRAD | TPF_RIGHT), 0, 0, 640, 480, false, 0);
	Check(right.X == 60 && right.Width == 40, "TPF_RIGHT right-aligns background rect");

	auto const partial = TextLabelStyle::Compute_Background_Rect(
		-10, 475, 40, 12, -1, TPF_6PT_GRAD, 0, 0, 640, 480, false, 0);
	Check(partial.X == 0 && partial.Y == 475 && partial.Width == 30 && partial.Height == 5,
		"rect clips cleanly against surface edges");

	auto const offscreen = TextLabelStyle::Compute_Background_Rect(
		700, 20, 40, 12, -1, TPF_6PT_GRAD, 0, 0, 640, 480, false, 0);
	Check(!offscreen.Is_Valid(), "offscreen rect yields invalid box");
}

void Test_Source_Contracts(void)
{
	std::string const txtlabel = Read_File("code/txtlabel.cpp");
	Check(!txtlabel.empty(), "txtlabel.cpp is readable");
	Check(txtlabel.find("Text != NULL && Text[0] != '\\0'") != std::string::npos,
		"txtlabel.cpp guards empty strings before indexing Text[len - 1]");
	Check(txtlabel.find("TextLabelStyle::Apply_Outline") != std::string::npos
		&& txtlabel.find("TextLabelStyle::Compute_Background_Rect") != std::string::npos,
		"txtlabel.cpp routes outline and box geometry through TextLabelStyle");
	Check(txtlabel.find("int back = Options.TextBackgroundColor;") != std::string::npos,
		"txtlabel.cpp preserves Options.TextBackgroundColor when transparency is 0");
}

}

int main(void)
{
	Test_Clamp_Transparency();
	Test_Apply_Outline();
	Test_Background_Rect();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
