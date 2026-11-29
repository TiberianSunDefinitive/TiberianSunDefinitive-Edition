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
#include <cstdint>

/*
 * House-colour faction logos (manual change record house-colour-logos). The GDI and Nod emblems
 * are flat one-colour pictures; drawn for a player they take that player's colour. Each
 * coloured pixel keeps its own luminance, so edges, shading and highlights survive, and only its
 * hue and saturation come from the house. Grey, white and black pixels stay as they are. Pure
 * presentation: free of engine types so that it can be tested alone.
 */
namespace LogoColor
{
	// A tint of this value draws the picture unchanged.
	uint32_t constexpr NO_TINT = 0xFFFFFFFFu;

	// The least luminance a coloured pixel is lifted to, 0 to 255; the classic Nod red sits at 65.
	int constexpr MIN_LUMA = 64;

	// Saturation (0 to 255) at which a pixel counts as grey, and at which it counts as fully coloured.
	int constexpr GREY_BELOW = 40;
	int constexpr COLOURED_FROM = 140;

	inline int Luma(int red, int green, int blue)
	{
		return((77 * red + 150 * green + 29 * blue + 128) >> 8);
	}

	inline int Luma(uint32_t rgb)
	{
		return(Luma((int)((rgb >> 16) & 255), (int)((rgb >> 8) & 255), (int)(rgb & 255)));
	}

	/// How much of a pixel is colour rather than grey, 0 (grey, white, black) to 255 (colour).
	inline int Colour_Weight(uint32_t rgb)
	{
		int const red = (int)((rgb >> 16) & 255);
		int const green = (int)((rgb >> 8) & 255);
		int const blue = (int)(rgb & 255);
		int const high = std::max(red, std::max(green, blue));
		int const low = std::min(red, std::min(green, blue));
		if (high <= 0) return(0);
		int const saturation = (high - low) * 255 / high;
		return(std::clamp((saturation - GREY_BELOW) * 255 / (COLOURED_FROM - GREY_BELOW), 0, 255));
	}

	/// The colour with the hue and saturation of `rgb` at luminance `luma`, kept inside the gamut by
	/// pulling the channels toward that luminance.
	inline uint32_t Set_Luma(uint32_t rgb, int luma)
	{
		luma = std::clamp(luma, 0, 255);
		int channel[3] = {(int)((rgb >> 16) & 255), (int)((rgb >> 8) & 255), (int)(rgb & 255)};
		int const shift = luma - Luma(channel[0], channel[1], channel[2]);
		for (int & value : channel) value += shift;

		int const l = Luma(channel[0], channel[1], channel[2]);
		int const low = std::min(channel[0], std::min(channel[1], channel[2]));
		int const high = std::max(channel[0], std::max(channel[1], channel[2]));
		for (int & value : channel) {
			if (low < 0 && l - low > 0) value = l + (value - l) * l / (l - low);
			if (high > 255 && high - l > 0) value = l + (value - l) * (255 - l) / (high - l);
			value = std::clamp(value, 0, 255);
		}
		return(((uint32_t)channel[0] << 16) | ((uint32_t)channel[1] << 8) | (uint32_t)channel[2]);
	}

	/// The luminance a coloured pixel of luminance `luma` is drawn at: lifted to `floor` when it is
	/// dark but not so dark that it is an outline or a shadow detail, which stay as they are.
	inline int Floored_Luma(int luma, int floor)
	{
		int const lift = std::max(0, floor - luma);
		int const strength = std::clamp(luma - 16, 0, 32);
		return(luma + lift * strength / 32);
	}

	/// One pixel of the emblem recoloured to `tint`. The result has the pixel's luminance (or the
	/// floor where that is higher) and the tint's hue, in proportion to how coloured the pixel is.
	inline uint32_t Map_Pixel(uint32_t rgb, uint32_t tint, int floor = MIN_LUMA)
	{
		rgb &= 0xFFFFFFu;
		if (tint == NO_TINT) return(rgb);
		int const weight = Colour_Weight(rgb);
		if (weight == 0) return(rgb);
		uint32_t const target = Set_Luma(tint & 0xFFFFFFu, Floored_Luma(Luma(rgb), floor));
		uint32_t result = 0;
		for (int shift = 16; shift >= 0; shift -= 8) {
			int const from = (int)((rgb >> shift) & 255);
			int const to = (int)((target >> shift) & 255);
			result |= (uint32_t)(from + ((to - from) * weight + (to >= from ? 127 : -127)) / 255) << shift;
		}
		return(result);
	}

	/// A house colour brought to full strength for use as a tint: its hue and saturation are kept, its
	/// brightest channel is raised to 255. A colour with no brightness has no hue and gives grey.
	inline uint32_t Tint_Of(int red, int green, int blue)
	{
		red = std::clamp(red, 0, 255);
		green = std::clamp(green, 0, 255);
		blue = std::clamp(blue, 0, 255);
		int const peak = std::max(red, std::max(green, blue));
		if (peak <= 0) return(0x808080u);
		return(((uint32_t)(red * 255 / peak) << 16) | ((uint32_t)(green * 255 / peak) << 8) | (uint32_t)(blue * 255 / peak));
	}
}
