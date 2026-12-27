/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Which palette pixels of a structure's art count as light (structlightrules.h).

#include "structlightrules.h"

#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main(void)
{
	LampPixel p;

	// Body art: near white and strong colour only, never the house colour ramp or index 0.
	Check(Lamp_Pixel(100, 250, 250, 250, false, 0, p), "body: white is lit");
	Check(Lamp_Pixel(101, 255, 40, 20, false, 0, p) && p.Coloured && !p.Ramp, "body: strong red is lit and coloured");
	Check(!Lamp_Pixel(102, 120, 120, 120, false, 0, p), "body: mid grey is not lit");
	Check(!Lamp_Pixel(0, 255, 255, 255, false, 0, p), "index 0 is transparent");
	Check(!Lamp_Pixel(20, 255, 255, 255, false, 0, p), "body: house colour ramp is paint");
	Check(!Lamp_Pixel(245, 20, 140, 20, false, 0, p), "body: the dim lamp block steps are not lit");

	// Overlay: the lamp block counts whole, dim steps included, and needs no contrast test.
	Check(Lamp_Pixel(245, 20, 140, 20, true, 0, p) && p.Ramp, "overlay: a dim green lamp block step is lit");
	Check(Lamp_Pixel(242, 90, 90, 90, true, 0, p) && p.Ramp && !p.Coloured, "overlay: a grey lamp fade tail is lit, not coloured");
	Check(!Lamp_Pixel(239, 90, 90, 90, true, 0, p), "overlay: index 239 is outside the lamp block");
	Check(!Lamp_Pixel(24, 200, 30, 30, true, 0, p), "overlay: the house ramp is paint without a glow entry");

	// Glow overlays: the ramp up to the animation's index.
	Check(Lamp_Pixel(20, 200, 30, 30, true, 24, p) && p.Ramp, "glow overlay: ramp step 20 under limit 24 is lit");
	Check(Lamp_Pixel(24, 120, 20, 20, true, 24, p), "glow overlay: the limit step itself is lit");
	Check(!Lamp_Pixel(25, 100, 15, 15, true, 24, p), "glow overlay: a step past the limit is not");
	Check(!Lamp_Pixel(20, 200, 30, 30, false, 24, p), "a body never takes a glow ramp");
	Check(Lamp_Pixel(24, 200, 30, 30, true, 24, p) && p.Red == 1.0f && p.Green < 0.2f, "glow colour is normalised to the brightest channel");

	// The palette a body's pixels are looked up in.
	Check(Lamp_Palette_For(true, true, false) == LampPalette::GROUND, "palette: a terrain palette structure of a theatre with night lamps goes by the ground");
	Check(Lamp_Palette_For(true, true, true) == LampPalette::BORROWED_GROUND, "palette: one painted for another theatre by that one's ground");
	Check(Lamp_Palette_For(true, false, true) == LampPalette::UNIT, "palette: any other structure by the units' palette");
	Check(Lamp_Palette_For(false, true, false) == LampPalette::UNIT && Lamp_Palette_For(false, true, true) == LampPalette::UNIT, "palette: the other theatres keep the units' palette");

	// Patch limits and the glow table.
	Check(Lamp_Patch_Limit(false, false) == 48, "body patch limit");
	Check(Lamp_Patch_Limit(true, false) > 48, "overlay patch limit is larger");
	Check(Lamp_Patch_Limit(true, true) > Lamp_Patch_Limit(true, false), "glow patch limit is larger still");
	Check(Structure_Overlay_Glow_Index("NTPYRA_A") >= 16, "NTPYRA_A has a glow ramp");
	Check(Structure_Anim_Has_No_Ground_Light("NAREFN_C") && Structure_Anim_Has_No_Ground_Light("NAREFN_CD"), "the refinery top lights throw no ground light");
	Check(Structure_Anim_Has_No_Ground_Light("NAWEAP_A") && Structure_Anim_Has_No_Ground_Light("naweap_ad")
		&& Structure_Anim_Has_No_Ground_Light("NTWEAP_A") && Structure_Anim_Has_No_Ground_Light("NTWEAP_AD"),
		"Nod war factory production blinks throw no ground light");
	Check(!Structure_Anim_Has_No_Ground_Light("GAPOWR_A") && !Structure_Anim_Has_No_Ground_Light(nullptr), "other animations keep their ground light");
	Check(Structure_Anim_Ground_Light_Share("NAHAND_B") == 0.5f && Structure_Anim_Ground_Light_Share("nahand_bd") == 0.5f,
		"the Hand of Nod antenna lamps keep half their ground light, damaged too");
	Check(Structure_Anim_Ground_Light_Share("NAHAND_A") == 1.0f && Structure_Anim_Ground_Light_Share("NAPOWR_A") == 1.0f
		&& Structure_Anim_Ground_Light_Share("body") == 1.0f && Structure_Anim_Ground_Light_Share(nullptr) == 1.0f,
		"the hand light, other animations and body lamps keep their whole ground light");
	Check(Structure_Overlay_Glow_Index("ntpyra_a") == Structure_Overlay_Glow_Index("NTPYRA_A"), "glow lookup ignores case");
	Check(Structure_Overlay_Glow_Index("GAHPAD_A") == 0, "a lamp block overlay needs no glow entry");
	Check(Structure_Overlay_Glow_Index(nullptr) == 0, "no name, no glow");


	// Flash masks on synthetic loops: 8 x 4 frames; the housing is ramp 24, the lamp at (2,1) flashes to ramp 17 in frames 1 and 5.
	{
		int const W = 8, H = 4, N = 8;
		std::vector<std::vector<unsigned char>> pix(N, std::vector<unsigned char>(W * H, 0));
		std::vector<LoopFrame> frames;
		for (int f = 0; f < N; f++) {
			for (int i = 0; i < W * H; i++) pix[f][i] = 24;
			if (f == 1 || f == 5) { pix[f][1 * W + 2] = 17; pix[f][1 * W + 3] = 17; pix[f][2 * W + 2] = 17; pix[f][2 * W + 3] = 17; }
			frames.push_back(LoopFrame{ 10, 20, W, H, pix[f].data() });
		}
		std::vector<std::vector<unsigned char>> masks;
		Flash_Masks(frames, masks);
		int lit1 = 0, lit0 = 0;
		for (int i = 0; i < W * H; i++) { lit1 += masks[1][i]; lit0 += masks[0][i]; }
		Check(lit1 == 4 && lit0 == 0, "flash: the lamp pixels are lit in the flash frames only");
		Check(masks[1][0] == 0, "flash: the housing never lights");
		Check(masks[5][1 * W + 2] == 1 && masks[2][1 * W + 2] == 0, "flash: a repeating flash lights the same place each time");

		// A steady painted pixel (same ramp step in every frame) is paint.
		for (int f = 0; f < N; f++) { pix[f].assign(W * H, 18); }
		Flash_Masks(frames, masks);
		int steady = 0;
		for (auto const & m : masks) for (unsigned char v : m) steady += v;
		Check(steady == 0, "flash: steady ramp paint is not light");

		// Seen in under 60% of the loop, a pixel travels: not a lamp.
		for (int f = 0; f < N; f++) { pix[f].assign(W * H, 0); if (f < 3) pix[f][0] = 18; }
		Flash_Masks(frames, masks);
		Check(masks[0][0] == 0 && masks[3][0] == 0, "flash: a pixel seen in under 60% of the loop is not a lamp");
		// Out for one frame: lit in the others.
		for (int f = 0; f < N; f++) { pix[f].assign(W * H, 0); if (f != 3) pix[f][0] = 18; }
		Flash_Masks(frames, masks);
		Check(masks[0][0] == 1 && masks[3][0] == 0, "flash: a light that goes out for a frame lights in the others");

		// A frame that would light too many pixels is a shimmering surface.
		int const BW = 40, BH = 8;
		std::vector<std::vector<unsigned char>> big(2, std::vector<unsigned char>(BW * BH, 28));
		for (int i = 0; i < BW * BH; i++) big[1][i] = 17;
		std::vector<LoopFrame> bf = { LoopFrame{ 0, 0, BW, BH, big[0].data() }, LoopFrame{ 0, 0, BW, BH, big[1].data() } };
		Flash_Masks(bf, masks);
		Check(masks[1][0] == 0, "flash: a frame lighting more than FLASH_FRAME_MAX pixels lights none");

		unsigned char a[2] = { 28, 28 };
		unsigned char b[2] = { 17, 17 };
		std::vector<LoopFrame> three = { LoopFrame{ 5, 5, 2, 1, a }, LoopFrame{ 5, 5, 2, 1, b }, LoopFrame{ 5, 5, 2, 1, a } };
		Flash_Masks(three, masks);
		Check(masks[1][0] == 1 && masks[0][0] == 0, "flash: dark, bright, dark lights the bright frame");
		Check(!Flash_Pixel(100, 255, 255, 255, p), "flash pixels are ramp pixels only");
		Check(Flash_Pixel(17, 255, 30, 30, p) && p.House && p.Red == 1.0f, "a flash pixel is a house colour light");
	}

	// Exceptions.
	Check(Structure_Overlay_Glow_Index("GADEPT_C1") == STRUCTURE_NO_FLASH, "a listed overlay skips the flash test");
	Check(Structure_Is_Crash_Asset("CACRSH03", nullptr) && Structure_Is_Crash_Asset("c_kodiak", "C_KODIAK") && Structure_Is_Crash_Asset("UFO", "UFO"), "crash sites, the Kodiak crash and the Scrin ship are crash assets");
	Check(Structure_Is_Crash_Asset("SOMEWRECK2", nullptr) && Structure_Is_Crash_Asset("X", "BIGDEBRIS"), "a crash word anywhere in a name counts");
	Check(!Structure_Is_Crash_Asset("GAPOWR", "GAPOWR") && !Structure_Is_Crash_Asset("NAWEAP", "NAWEAP") && !Structure_Is_Crash_Asset(nullptr, nullptr), "ordinary structures are not crash assets");

	Check(Structure_Has_No_Streak("GAGATE_A", nullptr) && Structure_Has_No_Streak("gagate_b", "GAGATE_B") && Structure_Has_No_Streak("NAGATE_A", "NAGATE_A") && Structure_Has_No_Streak("X", "NAGATE_B"),
		"every gate (GDI and Nod, both facings) throws no streak");
	Check(Structure_Has_No_Streak("CA0018", nullptr) && Structure_Has_No_Streak("CA0019", nullptr) && Structure_Has_No_Streak("CA0020", "CA0020") && Structure_Has_No_Streak("CA0021", nullptr), "every solar panel throws no streak");
	Check(!Structure_Has_No_Streak("GAPOWR", "GAPOWR") && !Structure_Has_No_Streak("CA0017", nullptr) && !Structure_Has_No_Streak("CA0022", nullptr) && !Structure_Has_No_Streak("GAGATE", nullptr) && !Structure_Has_No_Streak(nullptr, nullptr),
		"other structures keep their streaks, and names match whole");
	Check(!Structure_Is_Crash_Asset("GAGATE_A", "GAGATE_A") && !Structure_Is_Crash_Asset("CA0018", nullptr), "gates and solar panels are not crash assets: they keep their other lamp effects");

	StructureLampTint const * const tint = Structure_Lamp_Tint("gapowr_ad");
	Check(tint != nullptr && tint->Blue < 1.0f && Structure_Lamp_Tint("GAPOWR_B") == nullptr && Structure_Lamp_Tint(nullptr) == nullptr, "a listed tower light and its damaged variant take the listed colour");

	// Flags and banners are cloth, not light fixtures (owner picture 10: the Civilian Armory flag).
	Check(Structure_Anim_Is_Flag("CAARMR_A") && Structure_Anim_Is_Flag("caarmr_a"), "the Armory flag is a flag");
	Check(!Structure_Anim_Is_Flag("GAPILE_A") && !Structure_Anim_Is_Flag("GASPOT_A") && !Structure_Anim_Is_Flag(nullptr), "beacon and tower lamps are not flags");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
