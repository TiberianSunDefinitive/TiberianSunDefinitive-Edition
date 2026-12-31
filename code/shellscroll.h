/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "shellscreen.h"

#include <algorithm>


class ShellRowScrollClass
{
	public:
		static constexpr float WIDTH = 32.0f;

		// Register a vertical drag hit over the last WIDTH units of the list when the bar is visible.
		bool Draw(ShellCanvasClass & canvas, float right, float y, float height, int count, int visible, int offset, bool hover)
		{
			if (height <= 0.0f || visible <= 0 || count <= visible) {
				Maximum = 0;
				Release();
				return(false);
			}
			Maximum = count - visible;
			Thumb = std::max(std::min(0.5f, 48.0f / height), (float)visible / count);
			Top = (1.0f - Thumb) * std::clamp(offset, 0, Maximum) / Maximum;
			float const x = right - WIDTH * 0.5f - 4.0f;
			canvas.Fill(x, y, 8.0f, height, SHELL_RULE);
			canvas.Fill(x, y + Top * height, 8.0f, Thumb * height, hover || Held ? Shell_Highlight(canvas) : SHELL_SOFT);
			return(true);
		}

		int Drag(float fraction)
		{
			if (Maximum <= 0) return(0);
			if (!Held) {
				// A track click centres the thumb, while a grab keeps the pointer on the same spot.
				Grab = fraction >= Top && fraction <= Top + Thumb ? fraction - Top : Thumb * 0.5f;
				Held = true;
			}
			float const position = std::clamp((fraction - Grab) / (1.0f - Thumb), 0.0f, 1.0f);
			return((int)(position * Maximum + 0.5f));
		}

		void Release(void) {Held = false;}

	private:
		int Maximum = 0;
		float Thumb = 0.0f;
		float Top = 0.0f;
		float Grab = 0.0f;
		bool Held = false;
};
