/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstring>
#include <vector>

/*
 * Which palette pixels of a structure's art count as light (structlights.cpp), kept free of engine types so the tests
 * can run it. Render-only.
 *
 * Body art: near white, or a strong colour, never the house colour ramp (16..31, which is paint).
 * Overlay animations (blinking lights, glowing panels) also take the whole lamp block 240..255 of the unit palette,
 * which holds the lit and dim steps of every lamp fade (white, grey, green, yellow, orange, red, blue), the house
 * colour pixels that flash over the animation's loop (Flash_Masks), and, for the overlays listed in
 * structlight_overrides.h, a fixed bright end of the house colour ramp.
 */
struct LampPixel
{
	float Red;			// 0..1, the brightest channel at 1.
	float Green;
	float Blue;
	float Bright;		// The brightest channel of the palette colour, 0..1.
	bool Ramp;			// Lit by the overlay rules (lamp block or glow index): needs no brighter-than-surroundings test.
	bool Coloured;		// Saturated colour, as against white or grey: its own patch class on an overlay.
	bool House;			// A house colour ramp pixel (16..31): the owner's colour, not the palette's red.
};

// The colours a body frame's palette indices are looked up in to find what shines.
enum class LampPalette {
	UNIT,				// The units' palette, which most structures are drawn in.
	GROUND,				// The theatre's ground palette.
	BORROWED_GROUND		// The ground palette of the theatre the picture was painted for.
};

/*
 * A structure with TerrainPalette=yes is drawn in the ground's colours, where a unit palette's white or violet is brown
 * or grey. Only a theatre with lamps of the night looks its pixels up there; the others keep the units' palette.
 */
constexpr LampPalette Lamp_Palette_For(bool is_night_lamps, bool is_terrain_palette, bool is_borrowed)
{
	return(!is_night_lamps || !is_terrain_palette ? LampPalette::UNIT : is_borrowed ? LampPalette::BORROWED_GROUND : LampPalette::GROUND);
}

int const LAMP_BLOCK_FIRST = 240;		// First palette index of the lamp block.
int const HOUSE_RAMP_FIRST = 16;
int const HOUSE_RAMP_LAST = 31;

inline bool Lamp_Pixel(int index, int r8, int g8, int b8, bool overlay, int glow_max, LampPixel & out)
{
	if (index <= 0) {
		return(false);
	}
	int const hi = std::max({ r8, g8, b8 });
	int const lo = std::min({ r8, g8, b8 });
	bool ramp = false;
	bool lit = false;
	if (index >= HOUSE_RAMP_FIRST && index <= HOUSE_RAMP_LAST) {
		if (!overlay || glow_max < HOUSE_RAMP_FIRST || index > glow_max) {
			return(false);
		}
		lit = true;
		ramp = true;
	} else {
		bool const white = hi >= 235 && lo >= 200;
		bool const coloured = hi >= 240 && (hi - lo) >= 120;
		lit = white || coloured;
		if (overlay && index >= LAMP_BLOCK_FIRST) {
			lit = true;
			ramp = true;
		}
	}
	if (!lit || hi <= 0) {
		return(false);
	}
	out.Red = float(r8) / float(hi);
	out.Green = float(g8) / float(hi);
	out.Blue = float(b8) / float(hi);
	out.Bright = float(hi) / 255.0f;
	out.Ramp = ramp;
	out.Coloured = (hi - lo) * 2 >= hi;
	out.House = index >= HOUSE_RAMP_FIRST && index <= HOUSE_RAMP_LAST;
	return(true);
}

/*
 * A house colour pixel that the loop's flash test marked lit (Flash_Masks): same record as Lamp_Pixel's ramp pixels.
 */
inline bool Flash_Pixel(int index, int r8, int g8, int b8, LampPixel & out)
{
	int const hi = std::max({ r8, g8, b8 });
	int const lo = std::min({ r8, g8, b8 });
	if (index < HOUSE_RAMP_FIRST || index > HOUSE_RAMP_LAST || hi <= 0) {
		return(false);
	}
	out.Red = float(r8) / float(hi);
	out.Green = float(g8) / float(hi);
	out.Blue = float(b8) / float(hi);
	out.Bright = float(hi) / 255.0f;
	out.Ramp = true;
	out.Coloured = (hi - lo) * 2 >= hi;
	out.House = true;
	return(true);
}

/*
 * Largest connected patch (pixels) that still counts as one lamp: a body lamp 48; an overlay's lamp-block patch 120
 * (the hospital sign's X); a glow patch 400 (a whole glowing streak).
 */
inline int Lamp_Patch_Limit(bool overlay, bool glow)
{
	return(glow ? 400 : (overlay ? 120 : 48));
}

/*
 * Flashing house colour lights. A building's lamp is often painted in the owner's colour ramp (16 brightest .. 31
 * darkest), so no palette entry says "light"; what says it is that the pixel changes while its surroundings stay.
 * Over one animation loop, a position qualifies when something is drawn there in FLASH_INPLACE_PERCENT of the frames
 * (the light sits on its housing and does not travel) and its ramp brightness swings: from its brightest step to its
 * dark state, which is the darkest ramp step shown there, or FLASH_OFF when the pixel is missing in some frames, by at
 * least FLASH_MIN_STEP. The pixel counts as lit in the frames where it is at least half that swing (and at least
 * FLASH_MIN_STEP) brighter than the dark state. The brightest step must reach FLASH_BRIGHT_MAX or brighter. A frame
 * that would light more than FLASH_FRAME_MAX pixels is a shimmering surface, not a lamp, and lights none.
 */
int const FLASH_MIN_STEP = 4;
int const FLASH_BRIGHT_MAX = 24;
int const FLASH_OFF = 32;
int const FLASH_INPLACE_PERCENT = 60;
int const FLASH_FRAME_MAX = 128;
int const FLASH_MIN_PATCH = 3;			// A patch made of flash pixels alone, smaller than this, is noise.

struct LoopFrame
{
	int X;		// The frame rectangle's top left in the shape's canvas.
	int Y;
	int W;
	int H;
	unsigned char const * Pix;		// W x H palette indices, 0 transparent.
};

/*
 * One mask per frame (W x H bytes, 1 = a lit flashing house colour pixel). Empty frames get empty masks.
 */
inline void Flash_Masks(std::vector<LoopFrame> const & frames, std::vector<std::vector<unsigned char>> & masks)
{
	int const n = int(frames.size());
	masks.assign(size_t(n), std::vector<unsigned char>());
	int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
	for (int f = 0; f < n; f++) {
		LoopFrame const & fr = frames[size_t(f)];
		masks[size_t(f)].assign(size_t(std::max(fr.W, 0)) * size_t(std::max(fr.H, 0)), 0);
		if (fr.W > 0 && fr.H > 0 && fr.Pix != nullptr) {
			x0 = std::min(x0, fr.X);
			y0 = std::min(y0, fr.Y);
			x1 = std::max(x1, fr.X + fr.W);
			y1 = std::max(y1, fr.Y + fr.H);
		}
	}
	if (n < 2 || x1 <= x0 || x1 - x0 > 1024 || y1 - y0 > 1024) {
		return;
	}
	int const cw = x1 - x0;
	size_t const size = size_t(cw) * size_t(y1 - y0);
	std::vector<unsigned short> present(size, 0);
	std::vector<unsigned char> lo(size, 255);
	std::vector<unsigned char> hi(size, 0);
	for (LoopFrame const & fr : frames) {
		if (fr.W <= 0 || fr.H <= 0 || fr.Pix == nullptr) {
			continue;
		}
		for (int y = 0; y < fr.H; y++) {
			size_t const row = size_t(fr.Y + y - y0) * size_t(cw) + size_t(fr.X - x0);
			for (int x = 0; x < fr.W; x++) {
				unsigned char const v = fr.Pix[size_t(y) * size_t(fr.W) + size_t(x)];
				if (v == 0) {
					continue;
				}
				size_t const p = row + size_t(x);
				present[p]++;
				if (v >= HOUSE_RAMP_FIRST && v <= HOUSE_RAMP_LAST) {
					lo[p] = std::min(lo[p], v);
					hi[p] = std::max(hi[p], v);
				}
			}
		}
	}
	std::vector<unsigned char> thr(size, 0);
	for (size_t p = 0; p < size; p++) {
		if (int(present[p]) * 100 < n * FLASH_INPLACE_PERCENT || lo[p] > FLASH_BRIGHT_MAX) {
			continue;
		}
		int const off = (int(present[p]) < n) ? FLASH_OFF : int(hi[p]);
		int const swing = off - int(lo[p]);
		if (swing >= FLASH_MIN_STEP) {
			thr[p] = (unsigned char)(off - std::max(FLASH_MIN_STEP, swing / 2));
		}
	}
	for (int f = 0; f < n; f++) {
		LoopFrame const & fr = frames[size_t(f)];
		if (fr.W <= 0 || fr.H <= 0 || fr.Pix == nullptr) {
			continue;
		}
		std::vector<unsigned char> & mask = masks[size_t(f)];
		int lit = 0;
		for (int y = 0; y < fr.H; y++) {
			size_t const row = size_t(fr.Y + y - y0) * size_t(cw) + size_t(fr.X - x0);
			for (int x = 0; x < fr.W; x++) {
				unsigned char const v = fr.Pix[size_t(y) * size_t(fr.W) + size_t(x)];
				if (v >= HOUSE_RAMP_FIRST && v <= HOUSE_RAMP_LAST && v <= thr[row + size_t(x)]) {
					mask[size_t(y) * size_t(fr.W) + size_t(x)] = 1;
					lit++;
				}
			}
		}
		if (lit > FLASH_FRAME_MAX) {
			std::fill(mask.begin(), mask.end(), (unsigned char)0);
		}
	}
}

/*
 * The exceptions (structlight_overrides.h). Structure_Overlay_Glow_Index: the darkest house ramp index that counts as
 * light for an animation type (16..31), 0 for none, or STRUCTURE_NO_FLASH for an animation the flash test must skip.
 * Structure_Is_Crash_Asset: a crash or wreck object, which throws no lamp flares or lights.
 * Structure_Has_No_Streak: a gate or solar panel, which keeps its lamps but throws no lens streak.
 */
struct StructureGlowOverlay
{
	char const * Anim;
	int MaxIndex;
};

int const STRUCTURE_NO_FLASH = -1;

struct StructureGroundLightShare
{
	char const * Anim;
	float Share;
};

struct StructureLampTint
{
	char const * Anim;
	float Red;
	float Green;
	float Blue;
};

#include "structlight_overrides.h"

// The listed lamp colour of an animation (StructureLampTints), or nullptr when the art's colour stands.
inline StructureLampTint const * Structure_Lamp_Tint(char const * anim_name)
{
	if (anim_name == nullptr) {
		return(nullptr);
	}
	for (StructureLampTint const & t : StructureLampTints) {
		if (_strnicmp(anim_name, t.Anim, std::strlen(t.Anim)) == 0) {
			return(&t);
		}
	}
	return(nullptr);
}

inline int Structure_Overlay_Glow_Index(char const * anim_name)
{
	if (anim_name == nullptr) {
		return(0);
	}
	for (StructureGlowOverlay const & g : StructureGlowOverlays) {
		if (_stricmp(g.Anim, anim_name) == 0) {
			return(g.MaxIndex);
		}
	}
	for (char const * n : StructureNoFlashOverlays) {
		if (_stricmp(n, anim_name) == 0) {
			return(STRUCTURE_NO_FLASH);
		}
	}
	return(0);
}

inline bool Structure_Anim_Is_Glint(char const * anim_name)
{
	if (anim_name == nullptr) {
		return(false);
	}
	for (char const * n : StructureGlintAnims) {
		if (_stricmp(n, anim_name) == 0) {
			return(true);
		}
	}
	return(false);
}

// A flag or banner (StructureFlagAnims): cloth, not a light fixture, so it throws no lamp flares or lights.
inline bool Structure_Anim_Is_Flag(char const * anim_name)
{
	if (anim_name == nullptr) {
		return(false);
	}
	for (char const * n : StructureFlagAnims) {
		if (_strnicmp(anim_name, n, std::strlen(n)) == 0) {
			return(true);
		}
	}
	return(false);
}

// An animation whose lamps throw no ground or body light (StructureNoGroundLightAnims): the refinery's top lights keep their flares only.
inline bool Structure_Anim_Has_No_Ground_Light(char const * anim_name)
{
	if (anim_name == nullptr) {
		return(false);
	}
	for (char const * n : StructureNoGroundLightAnims) {
		if (_strnicmp(anim_name, n, std::strlen(n)) == 0) {
			return(true);
		}
	}
	return(false);
}

// The share of their ground light an animation's lamps keep as one steady light (StructureGroundLightShares), 1 for every other.
inline float Structure_Anim_Ground_Light_Share(char const * anim_name)
{
	if (anim_name == nullptr) {
		return(1.0f);
	}
	for (StructureGroundLightShare const & s : StructureGroundLightShares) {
		if (_strnicmp(anim_name, s.Anim, std::strlen(s.Anim)) == 0) {
			return(s.Share);
		}
	}
	return(1.0f);
}

inline bool Structure_Name_Has_Word(char const * name, char const * word)
{
	size_t const len = std::strlen(word);
	for (char const * at = name; *at != '\0'; at++) {
		if (_strnicmp(at, word, len) == 0) {
			return(true);
		}
	}
	return(false);
}

// A structure that keeps its lamps but throws no lens streak (StructureNoStreaks): the gates and the solar panels.
inline bool Structure_Has_No_Streak(char const * ini_name, char const * art_name)
{
	char const * const names[2] = { ini_name, art_name };
	for (char const * name : names) {
		if (name == nullptr || name[0] == '\0') {
			continue;
		}
		for (char const * n : StructureNoStreaks) {
			if (_stricmp(n, name) == 0) {
				return(true);
			}
		}
	}
	return(false);
}

inline bool Structure_Is_Crash_Asset(char const * ini_name, char const * art_name)
{
	char const * const names[2] = { ini_name, art_name };
	for (char const * name : names) {
		if (name == nullptr || name[0] == '\0') {
			continue;
		}
		for (char const * c : StructureCrashAssets) {
			if (_stricmp(c, name) == 0) {
				return(true);
			}
		}
		for (char const * w : StructureCrashWords) {
			if (Structure_Name_Has_Word(name, w)) {
				return(true);
			}
		}
	}
	return(false);
}
