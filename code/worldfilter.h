/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The experimental filters of the zoomed battlefield ([Developer] WorldScaler) and its sharpening ([Developer]
// WorldSharpen, both on the Developer page and acting only in Developer mode, devoptions.h): names, menu labels and hover texts, and the arithmetic the world filter pass uses on the CPU
// side. Pure: no engine types. Presentation only; nothing here reaches the simulation.
//
// The pass itself is Submit_World_Filter in bgfxbackend.cpp with shaders/fs_wscale.sc. It runs only while the
// camera zoom magnifies the battlefield and a filter or the sharpening is chosen; with both off nothing of it
// runs and the zoom draws exactly as before.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <initializer_list>


namespace WorldFilter
{
	// The experimental zoom filters, in menu order. A new filter appends here (and a row in Entries) and
	// picks its program in Submit_World_Filter; the stored name keeps the setting when the order changes.
	enum Scaler
	{
		SCALER_NONE = 0,		// Today's magnification (point at a whole zoom, sharp bilinear between).
		SCALER_PIXEL_AA,		// Area coverage blended in linear light, with the scroll phase held still.
		SCALER_CATMULL_ROM,		// Bicubic Catmull-Rom (16 taps).
		SCALER_LANCZOS2,		// Lanczos2, weights normalised (16 taps).
		SCALER_CATMULL_ROM_VEHICLES,	// Catmull-Rom on voxel vehicles' own pixels only.
		SCALER_LANCZOS2_VEHICLES,	// Lanczos2 on voxel vehicles' own pixels only.
		SCALER_XBR,				// xBR-lv2, anti-aliased edges (Hyllian, MIT).
		SCALER_XBR_NOBLEND,		// xBR-lv2, hard edges.
		SCALER_XBR_DEDITHER,	// xBR-lv2 hard edges over a dither blend written for this engine.
		SCALER_XBRZ,			// xBRZ freescale (Zenju, GPL-3.0; Hyllian's mapping, MIT).
		SCALER_HQ2X,			// HQ2x pattern scaler (LGPL-2.1-or-later), nearest sub-pixel.
		SCALER_HQ4X,			// HQ4x pattern scaler (LGPL-2.1-or-later), nearest sub-pixel.
		SCALER_COUNT
	};

	// The shader family that draws a filter (bgfxbackend.cpp Submit_World_Filter picks the program by it).
	enum Family
	{
		FAMILY_BASIC = 0,	// shaders/fs_wscale.sc: standard, Pixel AA, Catmull-Rom, Lanczos2 (sharpening fused).
		FAMILY_XBR,			// shaders/fs_ws_xbr.sc
		FAMILY_XBRZ,		// shaders/fs_ws_xbrz.sc
		FAMILY_HQX,			// shaders/fs_ws_hqx.sc with the HQx look-up table
		FAMILY_COUNT
	};

	struct Entry
	{
		char const * Name;		// SUN.INI [Developer] WorldScaler value.
		char const * Label;		// The menu value.
		char const * Tip;		// The menu row's hover text while this value is shown.
	};

	inline Entry const & Info(int scaler)
	{
		static Entry const entries[SCALER_COUNT] = {
			{ "None", "Off", "Draws the zoomed-in battlefield with square pixels, as without Developer mode" },
			{ "PixelAA", "Pixel AA", "Keeps the zoomed-in pixels square with clean edges, also while the view scrolls" },
			{ "CatmullRom", "Catmull-Rom", "Makes the zoomed-in battlefield smooth with slightly crisp edges" },
			{ "Lanczos2", "Lanczos2", "Makes the zoomed-in battlefield smooth and sharper, with faint outlines at strong edges" },
			{ "CatmullRomVehicles", "Catmull-Rom vehicles", "Smooths only the vehicles while zoomed in; ground, infantry and structures stay as with Off" },
			{ "Lanczos2Vehicles", "Lanczos2 vehicles", "Smooths and sharpens only the vehicles while zoomed in; the rest stays as with Off" },
			{ "xBR", "xBR-lv2", "Rounds the jagged diagonal edges of the zoomed-in battlefield and softens them" },
			{ "xBRNoBlend", "xBR-lv2 no-blend", "Rounds the jagged diagonal edges of the zoomed-in battlefield and keeps them hard" },
			{ "xBRDedither", "xBR + anti-dither", "Smooths dotted shading away first, then rounds the jagged diagonal edges and keeps them hard" },
			{ "xBRZ", "xBRZ", "Rounds jagged edges evenly at every zoom step" },
			{ "HQ2x", "HQ2x", "Redraws edges and corners smoothly; looks even at 2x and 4x zoom, less so in between" },
			{ "HQ4x", "HQ4x", "Redraws edges and corners smoothly; looks even at 4x zoom, less so below it" },
		};
		return(entries[(scaler >= 0 && scaler < SCALER_COUNT) ? scaler : 0]);
	}

	inline int From_Name(char const * name, int fallback)
	{
		if (name == nullptr) {
			return(fallback);
		}
		for (int i = 0; i < SCALER_COUNT; i++) {
			char const * const want = Info(i).Name;
			size_t n = 0;
			while (want[n] != '\0' && name[n] != '\0' && std::tolower((unsigned char)want[n]) == std::tolower((unsigned char)name[n])) {
				n++;
			}
			if (want[n] == '\0' && name[n] == '\0') {
				return(i);
			}
		}
		return(fallback);
	}

	inline char const * Name(int scaler)
	{
		return(Info(scaler).Name);
	}

	/*
	 * The Developer page's demo of a filter: a picture in the Shell folder, ZOOMDEMO_<name>.PNG, cut from a game
	 * capture at 2x zoom with that filter on (the real shader's output; Off is ZOOMDEMO_None.PNG). The same
	 * piece of the same scene in every picture. Writes the file name into buffer; false if it does not fit.
	 */
	int const DEMO_ZOOM = 2;
	inline bool Demo_File(int scaler, char * buffer, size_t size)
	{
		static char const prefix[] = "ZOOMDEMO_";
		static char const suffix[] = ".PNG";
		char const * const name = Name(scaler);
		size_t at = 0;
		for (char const * part : {prefix, name, suffix}) {
			for (size_t i = 0; part[i] != '\0'; i++) {
				if (at + 1 >= size) {
					if (size > 0) buffer[0] = '\0';
					return(false);
				}
				buffer[at++] = part[i];
			}
		}
		if (at >= size) {
			return(false);
		}
		buffer[at] = '\0';
		return(true);
	}

	// The next value of the menu cycler, wrapping.
	inline int Next(int scaler, int direction)
	{
		int const at = (scaler >= 0 && scaler < SCALER_COUNT) ? scaler : 0;
		int const step = direction < 0 ? -1 : 1;
		return((at + step + SCALER_COUNT) % SCALER_COUNT);
	}

	inline int Family_Of(int scaler)
	{
		switch (scaler) {
			case SCALER_XBR:
			case SCALER_XBR_NOBLEND:
			case SCALER_XBR_DEDITHER:
				return(FAMILY_XBR);
			case SCALER_XBRZ:
				return(FAMILY_XBRZ);
			case SCALER_HQ2X:
			case SCALER_HQ4X:
				return(FAMILY_HQX);
			default:
				return(FAMILY_BASIC);
		}
	}

	/*
	 * The shader's mode for a filter (u_wsParam.x). fs_wscale.sc: 0 standard, 1 Pixel AA, 2 Catmull-Rom,
	 * 3 Lanczos2. fs_ws_xbr.sc: 0 hard edges, 1 anti-aliased, 2 hard edges over the dither blend.
	 * fs_ws_hqx.sc: the HQx factor. fs_ws_xbrz.sc: 0.
	 */
	inline int Mode(int scaler)
	{
		switch (scaler) {
			case SCALER_PIXEL_AA: return(1);
			case SCALER_CATMULL_ROM: return(2);
			case SCALER_LANCZOS2: return(3);
			case SCALER_CATMULL_ROM_VEHICLES: return(2);
			case SCALER_LANCZOS2_VEHICLES: return(3);
			case SCALER_XBR: return(1);
			case SCALER_XBR_NOBLEND: return(0);
			case SCALER_XBR_DEDITHER: return(2);
			case SCALER_HQ2X: return(2);
			case SCALER_HQ4X: return(4);
			default: return(0);
		}
	}

	// The filter changes only the voxel vehicles' own pixels (the material pass's class in the world G-buffer).
	inline bool Vehicles_Only(int scaler)
	{
		return(scaler == SCALER_CATMULL_ROM_VEHICLES || scaler == SCALER_LANCZOS2_VEHICLES);
	}

	// The sharpening is fused into the basic family's texel reads; the edge and pattern scalers decide on
	// the unsharpened picture and draw without it.
	inline bool Takes_Sharpening(int scaler)
	{
		return(Family_Of(scaler) == FAMILY_BASIC);
	}

	// The sampling origin is snapped to whole screen pixels (Snap_Shift) for every experimental filter, so
	// none of them crawls while the view scrolls at a fractional zoom; Off keeps today's sampling exactly.
	// While zoom changes, keep the same sampling origin as the unfiltered overlays.
	inline bool Snaps_Origin(int scaler, bool gliding = false)
	{
		return(!gliding && scaler > SCALER_NONE && scaler < SCALER_COUNT);
	}

	// Sharpening strength in percent, kept to the slider's range and steps.
	int const SHARPEN_STEP = 10;
	inline int Clamp_Sharpen(int percent)
	{
		return(std::clamp(percent, 0, 100));
	}

	inline bool Active(int scaler, int sharpen_percent)
	{
		return((scaler > SCALER_NONE && scaler < SCALER_COUNT) || sharpen_percent > 0);
	}

	/*
	 * Pixel AA's still scroll. Scrolling moves the drawn view in whole map pixels, so at a zoom that is not a
	 * whole number each step moved the texel grid by a fraction of a screen pixel and the one blend column of
	 * each texel edge moved within the texel from frame to frame (the crawl). Sampling the shown part from an
	 * origin moved forward by this amount puts origin * zoom on a whole screen pixel, so every map texel always
	 * lands on the same screen phase and a scroll step moves the picture by whole pixels. The shift is below
	 * one screen pixel (1 / zoom map pixels) and always forward, so the taps never reach left of or above the
	 * drawn view; at a whole zoom on a whole origin it is 0.
	 */
	inline double Snap_Shift(double origin, double zoom)
	{
		if (!(zoom > 0.0)) {
			return(0.0);
		}
		double const screen = origin * zoom;
		double const near_whole = std::round(screen);
		double const whole = std::fabs(screen - near_whole) < 1.0e-6 ? near_whole : std::ceil(screen);
		return(std::clamp(whole / zoom - origin, 0.0, 1.0 / zoom));
	}

	/*
	 * Pixel AA's weight of the right (or lower) texel for the screen pixel whose centre maps to p (map texels,
	 * texel k spans [k, k+1)): the share of the pixel's box, 1 / zoom texels wide, that lies right of the texel
	 * edge nearest its right end. 0 or 1 when the box lies inside one texel. fs_wscale.sc computes the same.
	 */
	inline float Coverage_Right(float p, float zoom, float * edge = nullptr)
	{
		float const half = 0.5f / std::max(zoom, 1.0f);
		float const b = std::floor(p + half);
		if (edge != nullptr) {
			*edge = b;
		}
		float w = std::clamp((p + half - b) * zoom, 0.0f, 1.0f);
		if (w < 1.0e-4f) {
			w = 0.0f;
		} else if (w > 1.0f - 1.0e-4f) {
			w = 1.0f;
		}
		return(w);
	}
}
