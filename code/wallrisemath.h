/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The arithmetic of a wall section rising out of the ground (wallrise.h). Pure: no engine types.

#include <cmath>
#include <cstring>


namespace WallRiseMath
{
	float const RISE_MS = 930.0f;		// Real milliseconds from the first pixel to full height.
	float const SHAKE_HZ = 30.0f;		// Shake steps a second, real time.
	int const SHAKE_PX = 2;				// Largest sideways shake, logical pixels.


	// Share of the rise done, 0 to 1, after the given real milliseconds.
	inline float Progress(float ms_since_start)
	{
		if (!(ms_since_start > 0.0f)) {
			return(0.0f);
		}
		float const p = ms_since_start / RISE_MS;
		return(p > 1.0f ? 1.0f : p);
	}


	// Pixels the art still sits below its resting place: fast out of the ground, slow as it tops out.
	inline int Sink(int set_height, float progress)
	{
		if (set_height <= 0) {
			return(0);
		}
		float p = progress < 0.0f ? 0.0f : (progress > 1.0f ? 1.0f : progress);
		float const left = 1.0f - p;
		int const sink = (int)std::lround(set_height * left * left);
		return(sink < 0 ? 0 : sink);
	}


	// Sideways offset in pixels; dies down before the rise tops out and is 0 with the shake option off.
	inline int Shake(float ms_since_start, unsigned cell_hash, float progress, bool shake_on)
	{
		static int const pattern[8] = { +1, -1, +1, 0, -1, +1, -1, 0 };
		if (!shake_on || progress >= 0.85f) {
			return(0);
		}
		int const amplitude = progress < 0.5f ? SHAKE_PX : 1;
		float const t = ms_since_start > 0.0f ? ms_since_start : 0.0f;
		unsigned const step = (unsigned)std::floor(t * SHAKE_HZ / 1000.0f);
		return(pattern[(step + (cell_hash & 7u)) & 7u] * amplitude);
	}


	/*
	 * Per column of a w x h frame, the lowest opaque row (palette index not 0), or -1 for an empty
	 * column, into out[w]. Returns the highest opaque row of the frame, or -1 when it is empty.
	 */
	inline int Profile_Plain(unsigned char const * pixels, int w, int h, short * out)
	{
		int top = -1;
		for (int x = 0; x < w; x++) {
			out[x] = -1;
		}
		if (pixels == nullptr) {
			return(top);
		}
		for (int y = 0; y < h; y++) {
			unsigned char const * row = pixels + y * w;
			for (int x = 0; x < w; x++) {
				if (row[x] != 0) {
					out[x] = (short)y;
					if (top < 0) {
						top = y;
					}
				}
			}
		}
		return(top);
	}


	/*
	 * The same for an RLE frame: each row starts with its own length in bytes (the two length
	 * bytes included), and a zero byte is followed by a count of transparent pixels.
	 */
	inline int Profile_Rle(unsigned char const * data, int w, int h, short * out)
	{
		int top = -1;
		for (int x = 0; x < w; x++) {
			out[x] = -1;
		}
		if (data == nullptr) {
			return(top);
		}
		unsigned char const * line = data;
		for (int y = 0; y < h; y++) {
			unsigned short len = 0;
			std::memcpy(&len, line, sizeof(len));
			if (len < 2) {
				break;
			}
			unsigned char const * p = line + 2;
			unsigned char const * const end = line + len;
			int x = 0;
			while (p < end && x < w) {
				unsigned char const value = *p++;
				if (value == 0) {
					if (p >= end) {
						break;
					}
					x += *p++;
				} else {
					out[x++] = (short)y;
					if (top < 0) {
						top = y;
					}
				}
			}
			line += len;
		}
		return(top);
	}


	/*
	 * Depth to add to a strip's height offset so it sorts as the standing section: an RLE frame
	 * takes its depth from its unclipped bottom row, a plain frame from the clipped one, which
	 * loses a depth step every third row cut.
	 */
	inline int Depth_Offset(int sink, int rows_cut, bool rle)
	{
		if (rle) {
			return(sink);
		}
		return(sink - rows_cut - rows_cut / 3);
	}


	/*
	 * The run of neighbouring columns from column on that share one base row: its base and width
	 * (at least 1). False when the run is empty or none of it is above ground at this sink.
	 */
	inline bool Strip(short const * profile, int w, int column, int sink, int & base, int & width)
	{
		base = -1;
		width = 1;
		if (column < 0 || column >= w) {
			return(false);
		}
		base = profile[column];
		while (column + width < w && profile[column + width] == base) {
			width++;
		}
		return(base >= 0 && sink <= base);
	}
}
