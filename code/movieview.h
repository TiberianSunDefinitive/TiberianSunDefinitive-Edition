/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Movie filter and display shape choices ([Video] MovieFilter, [Video] MovieShape) and the
// destination rectangle arithmetic for full-screen movies. Pure header: no engine types,
// presentation only, and directly unit-tested by tests/movieview.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>


namespace MovieView
{
	enum Filter
	{
		FILTER_SHARP = 0,
		FILTER_SMOOTH,
		FILTER_RESTORE,
		FILTER_RESTORE_DEDITHER,
		FILTER_AI_CLEARREALITY,
		FILTER_AI_CLEARREALITY_SOFT,
		FILTER_COUNT
	};

	enum Shape
	{
		SHAPE_ORIGINAL = 0,
		SHAPE_CRT_4X3,
		SHAPE_FILL,
		SHAPE_COUNT
	};

	struct Entry
	{
		char const * Name;
		char const * Label;
		char const * Tip;
	};

	struct Rect
	{
		int X = 0;
		int Y = 0;
		int Width = 0;
		int Height = 0;
	};

	// Codec-aware restoration tuning constants for fs_vqa_restore.sc and fs_vqa_present.sc.
	inline constexpr float DEBLOCK_STRENGTH = 0.65f;
	inline constexpr float EDGE_CUTOFF = 0.18f;
	inline constexpr float DEDITH_STRENGTH = 1.0f;
	inline constexpr float DEDITH_THRESHOLD = 0.072f;
	inline constexpr float CAS_SHARPEN = 0.35f;

	inline Entry const & Filter_Info(int filter)
	{
		static Entry const entries[FILTER_COUNT] = {
			{ "Sharp", "Sharp", "Enlarges cutscenes on the GPU with crisp pixel edges and no smoothing." },
			{ "Smooth", "Smooth", "Enlarges cutscenes on the GPU with smooth anti-ringed Catmull-Rom filtering." },
			{ "Restore", "Restore", "Softens VQA block seams on the GPU, sharpens detail, and enlarges with anti-ringed Catmull-Rom." },
			{ "RestoreDeDither", "Restore + de-dither", "Smooths 15-bit dithering and VQA block seams on the GPU before sharpening and enlarging." },
			{ "AiClearReality", "AI (ClearReality)", "De-dithers and deblocks VQAs, then runs live 4x SPAN ClearReality neural super-resolution on the GPU." },
			{ "AiClearRealitySoft", "AI (ClearReality Soft)", "De-dithers and deblocks VQAs, then runs live 4x SPAN ClearReality Soft neural super-resolution on the GPU." },
		};
		return(entries[(filter >= 0 && filter < FILTER_COUNT) ? filter : FILTER_RESTORE]);
	}

	inline char const * Filter_Name(int filter)
	{
		return(Filter_Info(filter).Name);
	}

	inline int Filter_From_Name(char const * name, int fallback)
	{
		if (name == nullptr) {
			return(fallback);
		}
		for (int i = 0; i < FILTER_COUNT; i++) {
			char const * const want = Filter_Info(i).Name;
			std::size_t n = 0;
			while (want[n] != '\0' && name[n] != '\0'
				&& std::tolower(static_cast<unsigned char>(want[n])) == std::tolower(static_cast<unsigned char>(name[n]))) {
				n++;
			}
			if (want[n] == '\0' && name[n] == '\0') {
				return(i);
			}
		}
		return(fallback);
	}

	inline int Filter_Next(int filter, int direction)
	{
		int const at = (filter >= 0 && filter < FILTER_COUNT) ? filter : FILTER_RESTORE;
		int const step = direction < 0 ? -1 : 1;
		return((at + step + FILTER_COUNT) % FILTER_COUNT);
	}

	inline bool Filter_Uses_Ai(int filter)
	{
		return(filter == FILTER_AI_CLEARREALITY || filter == FILTER_AI_CLEARREALITY_SOFT);
	}

	inline int Filter_Ai_Variant(int filter)
	{
		if (filter == FILTER_AI_CLEARREALITY) {
			return(0);
		}
		if (filter == FILTER_AI_CLEARREALITY_SOFT) {
			return(1);
		}
		return(-1);
	}

	inline bool Filter_Uses_Restore(int filter)
	{
		return(filter == FILTER_RESTORE || filter == FILTER_RESTORE_DEDITHER || Filter_Uses_Ai(filter));
	}

	inline bool Filter_Uses_DeDither(int filter)
	{
		return(filter == FILTER_RESTORE_DEDITHER || Filter_Uses_Ai(filter));
	}

	inline Entry const & Shape_Info(int shape)
	{
		static Entry const entries[SHAPE_COUNT] = {
			{ "Original", "Original (16:10)", "Fits cutscenes to the screen with square pixels (16:10 for classic 640x400 movies)." },
			{ "4:3", "4:3", "Fits classic 640x400 cutscenes to a 4:3 CRT proportion, with black bars on wider screens." },
			{ "Fill", "Fill", "Stretches cutscenes to cover the entire display." },
		};
		return(entries[(shape >= 0 && shape < SHAPE_COUNT) ? shape : SHAPE_ORIGINAL]);
	}

	inline char const * Shape_Name(int shape)
	{
		return(Shape_Info(shape).Name);
	}

	inline int Shape_From_Name(char const * name, int fallback)
	{
		if (name == nullptr) {
			return(fallback);
		}
		for (int i = 0; i < SHAPE_COUNT; i++) {
			char const * const want = Shape_Info(i).Name;
			std::size_t n = 0;
			while (want[n] != '\0' && name[n] != '\0'
				&& std::tolower(static_cast<unsigned char>(want[n])) == std::tolower(static_cast<unsigned char>(name[n]))) {
				n++;
			}
			if (want[n] == '\0' && name[n] == '\0') {
				return(i);
			}
		}
		if (std::tolower(static_cast<unsigned char>(name[0])) == 'c'
			&& std::tolower(static_cast<unsigned char>(name[1])) == 'r'
			&& std::tolower(static_cast<unsigned char>(name[2])) == 't'
			&& name[3] == '\0') {
			return(SHAPE_CRT_4X3);
		}
		return(fallback);
	}

	inline int Shape_Next(int shape, int direction)
	{
		int const at = (shape >= 0 && shape < SHAPE_COUNT) ? shape : SHAPE_ORIGINAL;
		int const step = direction < 0 ? -1 : 1;
		return((at + step + SHAPE_COUNT) % SHAPE_COUNT);
	}

	/// <summary>
	/// Computes the centered destination rectangle on screen for a movie frame under the chosen shape.
	/// </summary>
	inline Rect Compute_Rect(int movie_width, int movie_height, int screen_width, int screen_height, int shape)
	{
		if (movie_width <= 0 || movie_height <= 0 || screen_width <= 0 || screen_height <= 0) {
			return(Rect{ 0, 0, 0, 0 });
		}

		int const mode = (shape >= 0 && shape < SHAPE_COUNT) ? shape : SHAPE_ORIGINAL;
		if (mode == SHAPE_FILL) {
			return(Rect{ 0, 0, screen_width, screen_height });
		}

		double const src_aspect = static_cast<double>(movie_width) / static_cast<double>(movie_height);
		double target_dar = src_aspect;
		if (mode == SHAPE_CRT_4X3) {
			// Classic 320x200 / 640x400 (1.6) and 4:3 streams map to 4:3 CRT proportion;
			// explicitly widescreen replacements (such as 1280x720) keep their authored aspect.
			if (std::abs(src_aspect - 1.6) <= 0.05 || std::abs(src_aspect - (4.0 / 3.0)) <= 0.05) {
				target_dar = 4.0 / 3.0;
			}
		}

		double const screen_aspect = static_cast<double>(screen_width) / static_cast<double>(screen_height);
		int dest_w = 0;
		int dest_h = 0;

		if (screen_aspect > target_dar) {
			dest_h = screen_height;
			dest_w = static_cast<int>(std::floor(static_cast<double>(dest_h) * target_dar + 0.5));
			if (dest_w > screen_width) {
				dest_w = screen_width;
			}
			if (dest_w > 1 && (dest_w % 2) != 0) {
				dest_w--;
			}
		} else {
			dest_w = screen_width;
			dest_h = static_cast<int>(std::floor(static_cast<double>(dest_w) / target_dar + 0.5));
			if (dest_h > screen_height) {
				dest_h = screen_height;
			}
			if (dest_h > 1 && (dest_h % 2) != 0) {
				dest_h--;
			}
		}

		int const dest_x = (screen_width - dest_w) / 2;
		int const dest_y = (screen_height - dest_h) / 2;
		return(Rect{ dest_x, dest_y, dest_w, dest_h });
	}
}
