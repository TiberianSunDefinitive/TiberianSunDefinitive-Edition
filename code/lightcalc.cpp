/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "lightcalc.h"

#include "globals.h"
#include "goptions.h"
#include "sun.h"

#include <algorithm>
#include <cmath>


/// <summary>
/// A 16.16 fixed point scale held in an int. Where many lights pile up the scale passes the int range (above 32767 times
/// full light); converting it unchecked wrapped to a negative number and the cell drew black. It stops at the largest
/// value instead, which is far over the full brightness every user of it clamps to.
/// </summary>
static int Fixed_16_16(double scale)
{
	return scale >= 2147483647.0 ? 2147483647 : static_cast<int>(scale);
}


/// <summary>
/// A light level times a 16.16 intensity, held inside the int range. Past it the product wrapped to a negative number and
/// the cell drew black; it stops at the range's end instead, far over the full brightness the callers clamp to.
/// </summary>
static int Scale_By_Intensity(int light, int intensity)
{
	long long const scaled = (static_cast<long long>(light) * static_cast<long long>(intensity)) >> 16;
	return static_cast<int>(std::clamp<long long>(scaled, -2147483647LL, 2147483647LL));
}


/// <summary>
/// Normalizes a tile lighting tint to its strongest channel.
/// This routine is used by the cell lighting recalculation so that the tint handed to a
/// tile drawer always peaks at full strength, with the brightness taken out of the tint
/// folded into the light level instead. The caller uses the reported intensity to bring
/// any other brightness values it is tracking for the cell into line.
/// </summary>
/// <param name="intensity">Filled in with the scale divided out of the tint, expressed in
/// 16.16 fixed point.</param>
/// <param name="light">The light level for the tile. It is scaled to suit the normalized
/// tint and limited to full brightness.</param>
/// <param name="red">The red tint level, where 1000 is full strength.</param>
/// <param name="green">The green tint level, where 1000 is full strength.</param>
/// <param name="blue">The blue tint level, where 1000 is full strength.</param>
void Adjust_Tile_RGB(int & intensity, int & light, int & red, int & green, int & blue)
{
	double temp;

	red = std::max(red, 0);
	green = std::max(green, 0);
	blue = std::max(blue, 0);

	intensity = 65536;

	if (red != NORMAL_LIGHT || green != red || blue != red) {
		if (green <= red && red >= blue) {
			temp = ((double)red * 65536) / NORMAL_LIGHT;
			intensity = Fixed_16_16(temp);

			if (intensity < 66) {
				intensity = 65536;
				red = NORMAL_LIGHT;
				green = NORMAL_LIGHT;
				blue = NORMAL_LIGHT;
				light = 0;
			} else {
				red = NORMAL_LIGHT;

				green = static_cast<int>(((double)green * 65536.0) / temp);
				blue = static_cast<int>(((double)blue * 65536.0) / temp);

				light = Scale_By_Intensity(light, intensity);
			}
		} else if (green >= red && green >= blue) {
			temp = ((double)green * 65536) / NORMAL_LIGHT;
			intensity = Fixed_16_16(temp);

			if (intensity < 66) {
				intensity = 65536;
				red = NORMAL_LIGHT;
				green = NORMAL_LIGHT;
				blue = NORMAL_LIGHT;
				light = 0;
			} else {
				green = NORMAL_LIGHT;

				red = static_cast<int>(((double)red * 65536.0) / (double)intensity);
				blue = static_cast<int>(((double)blue * 65536.0) / (double)intensity);

				light = Scale_By_Intensity(light, intensity);
			}
		} else {
			temp = ((double)blue * 65536) / NORMAL_LIGHT;
			intensity = Fixed_16_16(temp);

			if (intensity < 66) {
				intensity = 65536;
				red = NORMAL_LIGHT;
				green = NORMAL_LIGHT;
				blue = NORMAL_LIGHT;
				light = 0;
			} else {
				blue = NORMAL_LIGHT;

				red = static_cast<int>(((double)red * 65536.0) / (double)intensity);
				green = static_cast<int>(((double)green * 65536.0) / (double)intensity);

				light = Scale_By_Intensity(light, intensity);
			}
		}
	}

	light = std::clamp(light, 0, 2000);
}


/// <summary>
/// Clamps and quantizes a tile lighting tint.
/// This routine is used before a tint is looked up in a tile's drawer cache. The tint is
/// rounded to a step set by the detail level so neighboring shades share one drawer.
/// </summary>
/// <param name="red">The red tint level, where 1000 is full strength.</param>
/// <param name="green">The green tint level, where 1000 is full strength.</param>
/// <param name="blue">The blue tint level, where 1000 is full strength.</param>
void Clamp_Tile_RGB(int & red, int & green, int & blue)
{
	red = std::clamp(red, 0, 2000);
	green = std::clamp(green, 0, 2000);
	blue = std::clamp(blue, 0, 2000);

	/// Apply smooth quantization based on DetailLevel without color banding
	switch (Options.DetailLevel) {

		case 0:
			red &= ~((1 << 5) - 1);
			red += (red >> 5);

			green &= ~((1 << 5) - 1);
			green += (green >> 5);

			blue &= ~((1 << 5) - 1);
			blue += (blue >> 5);
			break;

		case 1:
			red &= ~((1 << 4) - 1);
			red += (red >> 6);

			green &= ~((1 << 4) - 1);
			green += (green >> 6);

			blue &= ~((1 << 4) - 1);
			blue += (blue >> 6);
			break;

		default:
			// Each distinct tint is a drawer with its own colour tables, and the GPU view holds a fixed number of them.
			red &= ~((1 << 4) - 1);
			red += (red >> 6);

			green &= ~((1 << 4) - 1);
			green += (green >> 6);

			blue &= ~((1 << 4) - 1);
			blue += (blue >> 6);
			break;
	}

	red = std::clamp(red, 0, 2000);
	green = std::clamp(green, 0, 2000);
	blue = std::clamp(blue, 0, 2000);
}


/// <summary>
/// Converts blackbody color temperature in Kelvin to linear RGB multipliers.
/// Uses the Planckian locus approximation (Tanner-Helland curve) to ensure
/// smooth, continuous spectral temperature modulation.
/// </summary>
void Color_Temperature_To_RGB(float kelvin, float & r, float & g, float & b)
{
	float k = std::clamp(kelvin, 1000.0f, 40000.0f) / 100.0f;

	// Red channel
	if (k <= 66.0f) {
		r = 1.0f;
	} else {
		float tr = k - 60.0f;
		r = (329.698727446f * std::pow(tr, -0.1332047592f)) / 255.0f;
		r = std::clamp(r, 0.0f, 1.0f);
	}

	// Green channel
	if (k <= 66.0f) {
		g = (99.4708025861f * std::log(k) - 161.1195681661f) / 255.0f;
	} else {
		float tg = k - 60.0f;
		g = (288.1221695283f * std::pow(tg, -0.0755148492f)) / 255.0f;
	}
	g = std::clamp(g, 0.0f, 1.0f);

	// Blue channel
	if (k >= 66.0f) {
		b = 1.0f;
	} else if (k <= 19.0f) {
		b = 0.0f;
	} else {
		float tb = k - 10.0f;
		b = (138.5177312231f * std::log(tb) - 305.0447927307f) / 255.0f;
		b = std::clamp(b, 0.0f, 1.0f);
	}
}


/// <summary>
/// Evaluates ambient light luminance scale and RGB color temperature modulation
/// for dynamic weather illumination states.
/// </summary>
void Calculate_Weather_Illumination(int weather_type, float base_ambient, float & out_ambient, float & out_r, float & out_g, float & out_b, unsigned long frame, float lightning_flash)
{
	base_ambient = std::max(0.0f, base_ambient);
	float const flash = std::clamp(lightning_flash, 0.0f, 1.0f);

	switch (weather_type) {
		case 1: // WEATHER_ILLUM_OVERCAST: Cool slate-grey diffuse overcast
			out_ambient = base_ambient * 0.80f;
			out_r = 0.84f;
			out_g = 0.89f;
			out_b = 0.98f;
			break;

		case 2: // WEATHER_ILLUM_RAIN: Atmospheric storm rain with cool blue-slate ambient
			out_ambient = base_ambient * 0.74f;
			out_r = 0.80f;
			out_g = 0.86f;
			out_b = 1.02f;
			break;

		case 3: // WEATHER_ILLUM_THUNDERSTORM_LIGHTNING: Storm base + intense full-screen flash decaying smoothly
			out_ambient = base_ambient * (0.72f + flash * 0.85f);
			out_r = 0.80f + flash * 0.75f;
			out_g = 0.86f + flash * 0.85f;
			out_b = 1.02f + flash * 1.05f;
			break;

		case 4: { // WEATHER_ILLUM_ION_STORM: Iconic Tiberian Sun electric yellow-amber glow with oscillating ambient pulse
			float const pulse = 0.72f + 0.14f * std::sin(static_cast<float>(frame) * 0.12f) + flash * 0.65f;
			float const shimmer = 0.04f * std::sin(static_cast<float>(frame) * 0.40f);
			out_ambient = base_ambient * pulse;
			out_r = 1.35f + shimmer + flash * 0.45f;
			out_g = 0.95f + shimmer * 0.75f + flash * 0.50f;
			out_b = 0.35f + flash * 0.75f;
			break;
		}

		case 5: // WEATHER_ILLUM_NIGHT_DUSK: Deep indigo ambient with vibrant local light highlights
			out_ambient = base_ambient * 0.42f;
			out_r = 0.48f;
			out_g = 0.55f;
			out_b = 1.25f;
			break;

		case 6: // WEATHER_ILLUM_SNOW: Crisp arctic snow flurries with cool blue-white ambient tint
			out_ambient = base_ambient * 0.95f;
			out_r = 0.88f;
			out_g = 0.95f;
			out_b = 1.12f;
			break;

		case 7: // WEATHER_ILLUM_TIBERIUM_SPORE: scenario brightness kept, barely green tint
			out_ambient = base_ambient;
			out_r = 0.97f;
			out_g = 1.03f;
			out_b = 0.97f;
			break;

		case 9: // WEATHER_ILLUM_BLIZZARD: dim, flat, cold blue-white light under a white-out
			out_ambient = base_ambient * 0.80f;
			out_r = 0.86f;
			out_g = 0.93f;
			out_b = 1.16f;
			break;

		case 8: // WEATHER_ILLUM_DUST_STORM: Warm desert dust storm with rich amber-ochre haze
			out_ambient = base_ambient * 0.78f;
			out_r = 1.18f;
			out_g = 0.92f;
			out_b = 0.62f;
			break;

		case 0: // WEATHER_ILLUM_CLEAR: High-contrast directional sunlight with crisp shadows
		default:
			out_ambient = base_ambient * (1.00f + flash * 0.75f);
			out_r = 1.00f + flash * 0.55f;
			out_g = 0.99f + flash * 0.65f;
			out_b = 0.96f + flash * 0.80f;
			break;
	}
}
