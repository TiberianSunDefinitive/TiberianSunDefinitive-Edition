/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "alphalighting.h"

#include "vector.h"

#include <algorithm>
#include <cmath>


DynamicVectorClass<AlphaLightingRemapClass *> AlphaLightingRemapClass::AlphaLightingRemaps;


/// <summary>
/// Constructs the alpha lighting remap manager.
/// </summary>
AlphaLightingRemapInitClass::AlphaLightingRemapInitClass(void)
{

}


/// <summary>
/// Destroys the alpha lighting remap manager.
/// The remap tables are shared and counted, so none of them are released here.
/// </summary>
AlphaLightingRemapInitClass::~AlphaLightingRemapInitClass(void)
{

}


/// <summary>
/// Fetches the alpha remap table for the specified band count and color tint.
/// This routine is used by the alpha blitters as they are created. The tables are large,
/// so any blitter asking for a configuration that has already been built is handed the
/// existing table to share rather than a copy of its own.
/// </summary>
/// <param name="count">The number of shading bands the table must cover.</param>
/// <param name="red_tint">Red tint in thousandths.</param>
/// <param name="green_tint">Green tint in thousandths.</param>
/// <param name="blue_tint">Blue tint in thousandths.</param>
/// <returns>Returns with a pointer to the remap table to draw through.</returns>
/// <remarks>Every table fetched must be handed back to Deinit or it will never be freed.</remarks>
AlphaLightingRemapClass *AlphaLightingRemapInitClass::Init(int count, int red_tint, int green_tint, int blue_tint)
{
	for (int i = 0; i < AlphaLightingRemapClass::AlphaLightingRemaps.Count(); i++) {
		AlphaLightingRemapClass * remap = AlphaLightingRemapClass::AlphaLightingRemaps[i];
		if (remap->Count == count &&
			remap->RedTint == red_tint &&
			remap->GreenTint == green_tint &&
			remap->BlueTint == blue_tint) {
			remap->RefCount++;
			return(remap);
		}
	}

	AlphaLightingRemapClass *ptr = new AlphaLightingRemapClass(count, red_tint, green_tint, blue_tint);
	AlphaLightingRemapClass::AlphaLightingRemaps.Add(ptr);
	ptr->RefCount++;
	return(ptr);
}


/// <summary>
/// Releases a remap table fetched from Init.
/// This routine is used by the alpha blitters as they are destroyed. Since the tables
/// are shared, one is only really thrown away when the last blitter using it lets go.
/// </summary>
void AlphaLightingRemapInitClass::Deinit(AlphaLightingRemapClass *ptr)
{
	if (ptr != NULL) {
		AlphaLightingRemapClass *remap = ptr;
		remap->RefCount--;
		if (remap->RefCount == 0) {
			AlphaLightingRemapClass::AlphaLightingRemaps.Delete(remap);
			delete remap;
		}
	}
}


/// <summary>
/// Builds an alpha lighting remap table with smooth tone mapping and anti-banding.
/// This routine fills in the lookup that the alpha blitters draw through. A row is
/// fetched for the lighting level in force and indexed with the alpha buffer value, and
/// the result picks which shading band of the blitter's translation table the pixel is
/// drawn from.
/// </summary>
/// <param name="count">The number of shading bands the translation table provides.</param>
/// <param name="red_tint">Red tint in thousandths (1000 = normal).</param>
/// <param name="green_tint">Green tint in thousandths (1000 = normal).</param>
/// <param name="blue_tint">Blue tint in thousandths (1000 = normal).</param>
AlphaLightingRemapClass::AlphaLightingRemapClass(int count, int red_tint, int green_tint, int blue_tint) :
	Count(count),
	RedTint(red_tint),
	GreenTint(green_tint),
	BlueTint(blue_tint),
	RefCount(0)
{
	if (count <= 1) {
		for (int shade = 0; shade < 256; ++shade) {
			for (int alpha = 0; alpha < 256; ++alpha) {
				Buffer[shade][alpha] = 0;
			}
		}
		return;
	}

	// Compute relative perceptual luminance from color tints (Rec. 709)
	float const tr = static_cast<float>(red_tint) / 1000.0f;
	float const tg = static_cast<float>(green_tint) / 1000.0f;
	float const tb = static_cast<float>(blue_tint) / 1000.0f;
	float const tint_luma = std::clamp(0.299f * tr + 0.587f * tg + 0.114f * tb, 0.2f, 2.0f);

	// Neutral daylight occurs at shade = 127 (level = 1000) and alpha = 127 (ABUFFER_COLOR = 0x7F),
	// which must map to exact midpoint 0.5 of [0 .. count - 1] (1.0x brightness in LightConvertClass).
	for (int shade = 0; shade < 256; ++shade) {
		float const norm_shade = static_cast<float>(shade) / 127.0f;

		for (int alpha = 0; alpha < 256; ++alpha) {
			float const norm_alpha = static_cast<float>(alpha) / 127.0f;
			float const combined_light = norm_shade * norm_alpha * tint_luma;

			// C1-continuous soft-knee tone mapping curve:
			// Exact linear response up to 1.55x daylight (mapped = 0.775), then smooth
			// derivative-matched exponential roll-off into 2.0x highlight band (mapped = 1.0)
			// so bright spotlights and overlapping explosions never band or flat-clip.
			float mapped;
			if (combined_light <= 1.55f) {
				mapped = 0.5f * combined_light;
			} else {
				float const excess = combined_light - 1.55f;
				mapped = 0.775f + 0.225f * (1.0f - std::exp(-excess / 0.45f));
			}

			int band = static_cast<int>(mapped * static_cast<float>(count - 1) + 0.5f);
			band = std::clamp(band, 0, count - 1);

			Buffer[shade][alpha] = static_cast<unsigned short>((static_cast<unsigned char>(band)) << 8);
		}
	}
}


/// <summary>
/// Destroys the alpha lighting remap table.
/// </summary>
AlphaLightingRemapClass::~AlphaLightingRemapClass(void)
{
}


/// <summary>
/// Blends colored lighting tints (red, green, blue, amber) into the alpha lighting buffer
/// without clipping or color banding.
/// </summary>
void Blend_Tint_Into_Alpha_Buffer(unsigned short * alpha_buffer, int pitch, int width, int height, int red_tint, int green_tint, int blue_tint, float intensity)
{
	if (alpha_buffer == NULL || width <= 0 || height <= 0 || pitch <= 0 || intensity <= 0.0f) {
		return;
	}

	float const r = std::clamp(static_cast<float>(red_tint) / 1000.0f, 0.0f, 2.0f);
	float const g = std::clamp(static_cast<float>(green_tint) / 1000.0f, 0.0f, 2.0f);
	float const b = std::clamp(static_cast<float>(blue_tint) / 1000.0f, 0.0f, 2.0f);
	float const luma_tint = (0.299f * r + 0.587f * g + 0.114f * b) * std::clamp(intensity, 0.0f, 2.0f);
	float const factor = std::clamp(luma_tint * 0.5f, 0.0f, 0.95f);

	for (int y = 0; y < height; ++y) {
		unsigned short * row = alpha_buffer + static_cast<size_t>(y) * static_cast<size_t>(pitch);
		for (int x = 0; x < width; ++x) {
			unsigned short const val = row[x];
			float const cur_norm = static_cast<float>(val & 0xFF) / 255.0f;
			// Smooth additive soft-blend: 1 - (1 - cur) * (1 - factor)
			float const blended = 1.0f - (1.0f - cur_norm) * (1.0f - factor);
			int const new_val = static_cast<int>(blended * 255.0f + 0.5f);
			row[x] = static_cast<unsigned short>((val & 0xFF00) | std::clamp(new_val, 0, 255));
		}
	}
}


/// <summary>
/// Blends Tiberian Sun's iconic electric yellow-amber glow into the alpha lighting buffer.
/// </summary>
void Blend_Amber_Lighting_Buffer(unsigned short * alpha_buffer, int pitch, int width, int height, float pulse_intensity)
{
	// Amber tint in thousandths: R=1350, G=950, B=350
	Blend_Tint_Into_Alpha_Buffer(alpha_buffer, pitch, width, height, 1350, 950, 350, pulse_intensity);
}
