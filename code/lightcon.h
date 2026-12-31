/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "convert.h"

#include <cstddef>

#include "tc32/tc_light.hpp"  // TC32 sidecar lighting scales


class Surface;
class PaletteClass;


class LightConvertClass : public ConvertClass
{
		typedef ConvertClass BASECLASS;

	public:
		LightConvertClass(PaletteClass const & artpalette, PaletteClass const & screenpalette, Surface const & typicalsurface, int red_tint = 1000, int green_tint = 1000, int blue_tint = 1000, bool blitters_created = false, bool * tint_mask = NULL, int intensity_levels = NUM_INTENSITY_LEVELS);
		virtual ~LightConvertClass(void) override;

		virtual void Apply_Tint(int red_tint, int green_tint, int blue_tint, bool ion_light);

		virtual LightConvertClass const * As_Light_Convert(void) const override {return(this);}

		void Add_Reference(void) {ReferenceCount++;}
		void Remove_Reference(void) {ReferenceCount--;}

		LightConvertClass * Twin_For(PaletteClass const & artpalette);

	private:
		/*
		 * This is the palette that the artwork being drawn was authored in. Every color of
		 * it is run through the tint and the lighting level to build the intensity
		 * translation tables that the art is finally drawn through.
		 */
		PaletteClass const & ArtPalette;

		/// Unused
		PaletteClass const & ScreenPalette;

		bool * TintMask; /// colors with "true" are tinted, colors with "false" are just shaded

		/*
		 * This converter gives the same light to art that was authored in another palette. It is
		 * made when it is first asked for, takes every change of the tint and goes with this one.
		 */
		LightConvertClass * Twin;

		/*
		 * Whether the constructor is still building the first tables. Nobody can have cached a
		 * drawer that is only being made (it has a new Generation too), so its first Apply_Tint
		 * leaves the GPU colour tables of the other drawers alone.
		 */
		bool Constructing;
	public:
		/// TC32 true-colour lighting scales, rebuilt in Apply_Tint from the same steps as the 8-bit tables.
		tc32::TcLight TcLighting;
		int Tc_Levels(void) const {return IntensityLevels;}

		/// Read-only inputs of the colour tables, for the GPU true-colour tables (gputerrain.cpp).
		PaletteClass const & Get_Art_Palette(void) const {return(ArtPalette);}
		bool const * Get_Tint_Mask(void) const {return(TintMask);}

		/*
		 * This is the running count of the cells currently drawing through this converter.
		 * Cells claim a share as they adopt the lighting it represents and give it up again
		 * when their lighting changes.
		 */
		int ReferenceCount;

		/*
		 * These are the red, green and blue components of the tint that applies under
		 * ordinary lighting, expressed in thousandths -- 1000 leaves the color alone. They
		 * are kept while an ion storm overrides them, so that the normal lighting can be put
		 * back when the storm passes.
		 */
		int NormalRedTint;
		int NormalGreenTint;
		int NormalBlueTint;

		/*
		 * These are the red, green and blue components of the tint that applies while an ion
		 * storm is raging, in the same thousandths as the normal tint. They are remembered
		 * so that a later request can ask for the storm tint again without naming it.
		 */
		int IonRedTint;
		int IonGreenTint;
		int IonBlueTint;

		/*
		 * If the tables are currently built from the ion storm tint rather than the normal
		 * one, then this flag will be true.
		 */
		bool UseIonLighting;
};
