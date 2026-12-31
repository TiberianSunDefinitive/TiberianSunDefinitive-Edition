/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "lightcon.h"

#include "_surface.h"
#include "dsurface.h"
#include "gputerrain.h"
#include "globals.h"
#include "ion.h"
#include "scenario.h"
#include "sun.h"

#include <algorithm>

extern "C" {
	void __cdecl Adjust_Color_555(void * palette, void * translator, int red_tint, int green_tint, int blue_tint, int intensity, bool * tint_mask);
	void __cdecl Adjust_Color_556(void * palette, void * translator, int red_tint, int green_tint, int blue_tint, int intensity, bool * tint_mask);
	void __cdecl Adjust_Color_565(void * palette, void * translator, int red_tint, int green_tint, int blue_tint, int intensity, bool * tint_mask);
	void __cdecl Adjust_Color_655(void * palette, void * translator, int red_tint, int green_tint, int blue_tint, int intensity, bool * tint_mask);
}

bool _default_mask[256] = {
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
	true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,
};

DSurfaceColorMode PrimaryColorMode = COLORMODE_INVALID;


/// <summary>
/// Creates a color conversion object that applies a lighting tint.
/// This routine builds the intensity tables that art is drawn through, tinted as the
/// caller asked. If an ion storm is raging at the time, the storm's tint is used
/// instead and the requested tint is remembered for when the storm passes.
/// </summary>
/// <param name="blitters_created">Have the blitters already been created?</param>
/// <param name="tint_mask">Table flagging which palette entries the tint applies to. NULL
/// requests the default mask, which tints every color.</param>
LightConvertClass::LightConvertClass(PaletteClass const & artpalette, PaletteClass const & screenpalette, Surface const & typicalsurface, int red_tint, int green_tint, int blue_tint, bool blitters_created, bool * tint_mask, int intensity_levels) :
	BASECLASS(artpalette, screenpalette, typicalsurface, intensity_levels, true),
	ArtPalette(artpalette),
	ScreenPalette(screenpalette),
	TintMask(tint_mask),
	Twin(NULL),
	Constructing(true),
	ReferenceCount(0),
	NormalRedTint(red_tint),
	NormalGreenTint(green_tint),
	NormalBlueTint(blue_tint),
	IonRedTint(red_tint),
	IonGreenTint(green_tint),
	IonBlueTint(blue_tint),
	UseIonLighting(false)
{
	if (IntensityLevels >= 1) {
		if (tint_mask == NULL) {
			TintMask = _default_mask;
		}

		if (PrimaryColorMode == COLORMODE_INVALID) {
			PrimaryColorMode = (DSurfaceColorMode)DSurface::Get_Primary_Color_Mode();
		}

		if (IonStormClass::Ion_Tint_In_Drawers()) {	// Not when the storm is a GPU grade (ion.cpp, V6).
			if (red_tint == -1) {
				NormalRedTint = NORMAL_LIGHT;
				NormalGreenTint = NORMAL_LIGHT;
				NormalBlueTint = NORMAL_LIGHT;
			} else {
				NormalRedTint = red_tint;
				NormalGreenTint = green_tint;
				NormalBlueTint = blue_tint;
			}
			Apply_Tint(NORMAL_LIGHT * Scen->IonRedTint / 100, NORMAL_LIGHT * Scen->IonGreenTint / 100, NORMAL_LIGHT * Scen->IonBlueTint / 100, true);
		} else {
			Apply_Tint(red_tint, green_tint, blue_tint, false);
		}

		if (!blitters_created) {
			Create_Blitters();
		}
	}
	Constructing = false;
}


/// <summary>
/// Applies a color tint to the lighting tables.
/// This routine rebuilds every intensity level of the translation table so that art
/// drawn through this converter picks up the new tint. Use this routine when the
/// lighting changes -- when an ion storm rolls in or clears, most notably -- rather
/// than building a fresh converter.
/// </summary>
/// <param name="ion_light">Is this the ion storm tint rather than the normal one?</param>
/// <remarks>A red tint of -1 keeps the tint already remembered for the lighting mode
/// selected, rather than replacing it.</remarks>
void LightConvertClass::Apply_Tint(int red_tint, int green_tint, int blue_tint, bool ion_light)
{
	if (Twin != NULL) {
		Twin->Apply_Tint(red_tint, green_tint, blue_tint, ion_light);
	}

	if (IntensityLevels >= 1) {
		if (TintMask == NULL) {
			TintMask = _default_mask;
		}

		if (red_tint != -1) {
			red_tint = std::min(red_tint, 2000);
			red_tint = std::max(red_tint, 0);
			green_tint = std::min(green_tint, 2000);
			green_tint = std::max(green_tint, 0);
			blue_tint = std::min(blue_tint, 2000);
			blue_tint = std::max(blue_tint, 0);
		}

		if (ion_light) {
			if (red_tint == -1) {
				red_tint = IonRedTint;
				blue_tint = IonBlueTint;
				green_tint = IonGreenTint;
			} else {
				IonRedTint = red_tint;
				IonGreenTint = green_tint;
				IonBlueTint = blue_tint;
			}
			UseIonLighting = true;
		} else {
			if (red_tint == -1) {
				red_tint = NormalRedTint;
				green_tint = NormalGreenTint;
				blue_tint = NormalBlueTint;
			} else {
				NormalRedTint = red_tint;
				NormalGreenTint = green_tint;
				NormalBlueTint = blue_tint;
			}
			UseIonLighting = false;
		}

		int red_step = (int)((double)(NORMAL_LIGHT * red_tint) * (65536.0 / (double)(NORMAL_LIGHT * NORMAL_LIGHT)));
		int green_step = (int)((double)(NORMAL_LIGHT * green_tint) * (65536.0 / (double)(NORMAL_LIGHT * NORMAL_LIGHT)));
		int blue_step = (int)((double)(NORMAL_LIGHT * blue_tint) * (65536.0 / (double)(NORMAL_LIGHT * NORMAL_LIGHT)));

		unsigned short * translator = (unsigned short *)IntensityTranslator;

		// TC32: scales from the identical steps, plus the house-colour ramp (art palette 16..31, 16 = lightest).
		TcLighting.BuildFromSteps(IntensityLevels, red_step, green_step, blue_step);
		{
			unsigned char ramp16[16][3];
			for (int i = 0; i < 16; i++) {
				ramp16[i][0] = (unsigned char)ArtPalette[16 + i].Get_Red();
				ramp16[i][1] = (unsigned char)ArtPalette[16 + i].Get_Green();
				ramp16[i][2] = (unsigned char)ArtPalette[16 + i].Get_Blue();
			}
			TcLighting.SetRampFromIndices16(ramp16);
		}

		int level_count = IntensityLevels - 1;

		int max_level = std::max(30 * IntensityLevels / 200 - 1, 0);
		max_level = std::min(max_level, level_count >> 1);

		int level = 0;

		if (level_count >= 0) {

			int intensity_accum = 0;
			int blue_accum = 0;
			int green_accum = 0;
			int red_accum = 0;

			for (; level <= IntensityLevels - 1; level++) {

				int interp_intensity;
				int interp_red;
				int interp_green;
				int interp_blue;

				if (IntensityLevels > 1) {
					interp_red = red_accum / level_count;
					interp_green = green_accum / level_count;
					interp_blue = blue_accum / level_count;
					if (level > max_level) {
						interp_intensity = 0x10000;
					} else {
						interp_intensity = intensity_accum / max_level;
					}
				} else {
					interp_red = red_step;
					interp_green = green_step;
					interp_blue = blue_step;
					interp_intensity = 0x10000;
				}

				switch (PrimaryColorMode) {
					case COLORMODE_555:
						Adjust_Color_555((void *)&ArtPalette, translator, interp_red, interp_green, interp_blue, interp_intensity, TintMask);
						translator += PaletteClass::COLOR_COUNT;
						break;

					case COLORMODE_556:
						Adjust_Color_556((void *)&ArtPalette, translator, interp_red, interp_green, interp_blue, interp_intensity, TintMask);
						translator += PaletteClass::COLOR_COUNT;
						break;

					case COLORMODE_565:
						Adjust_Color_565((void *)&ArtPalette, translator, interp_red, interp_green, interp_blue, interp_intensity, TintMask);
						translator += PaletteClass::COLOR_COUNT;
						break;

					case COLORMODE_655:
						Adjust_Color_655((void *)&ArtPalette, translator, interp_red, interp_green, interp_blue, interp_intensity, TintMask);
						translator += PaletteClass::COLOR_COUNT;
						break;

					default:
						*translator = 0;
						translator++;
						for (int i = 1; i < PaletteClass::COLOR_COUNT; i++) {
							if (TintMask[i]) {
								red_tint   = (interp_red   * (unsigned char)ArtPalette[i].Get_Red()) >> 16;
								green_tint = (interp_green * (unsigned char)ArtPalette[i].Get_Green()) >> 16;
								blue_tint  = (interp_blue   * (unsigned char)ArtPalette[i].Get_Blue()) >> 16;
							} else {
								red_tint   = (interp_intensity * (unsigned char)ArtPalette[i].Get_Red()) >> 16;
								green_tint = (interp_intensity * (unsigned char)ArtPalette[i].Get_Green()) >> 16;
								blue_tint  = (interp_intensity * (unsigned char)ArtPalette[i].Get_Blue()) >> 16;
							}
							red_tint = std::min(red_tint, 255);
							green_tint = std::min(green_tint, 255);
							blue_tint = std::min(blue_tint, 255);
							*translator = DSurface::Build_Hicolor_Pixel(red_tint, green_tint, blue_tint);
							translator++;
						}
						break;
				}
				red_accum += 2 * red_step;
				green_accum += 2 * green_step;
				blue_accum += 2 * blue_step;
				intensity_accum += 0x10000;
			}
		}
	}

	/*
	 * The tables changed: a new number for the GPU caches that know this drawer. Only a drawer
	 * that was already in use has to tell the others (ion storms, relights); one being made is
	 * new to every cache, so making a tint converter no longer has every colour table checked.
	 */
	Generation = Next_Convert_Generation();
	if (!Constructing) {
		GpuTerrain_Invalidate_Drawers();
	}
}


/// <summary>
/// Destroys the lighting conversion object.
/// </summary>
LightConvertClass::~LightConvertClass(void)
{
	delete Twin;
}


/// <summary>
/// Fetches the converter that gives this one's light to art of another palette.
/// </summary>
/// <param name="artpalette">The palette the art was authored in. It has to outlive the converter, and one converter has
/// a twin for one palette only.</param>
LightConvertClass * LightConvertClass::Twin_For(PaletteClass const & artpalette)
{
	if (Twin == NULL) {
		Twin = new LightConvertClass(artpalette, ScreenPalette, *VisibleSurface, NormalRedTint, NormalGreenTint, NormalBlueTint, true, TintMask, IntensityLevels);
	}
	return(Twin);
}
