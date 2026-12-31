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
#include <cmath>


/// <summary>
/// A place in the tactical window with its fraction: 0,0 is the corner of the window and 0.5,0.5 the middle of its first pixel.
/// </summary>
struct ActionSpot
{
	float X = 0.0f;
	float Y = 0.0f;
};


namespace ActionLineMath
{
	/// <summary>
	/// Cuts a line to a window without moving what is left of it: the direction stays that of the whole line, however far its
	/// ends lie outside.
	/// </summary>
	/// <param name="cut">Gets the share of the line, 0 to 1, that was cut away at its start.</param>
	/// <returns>bool; Is any of the line in the window?</returns>
	inline bool Clip(ActionSpot & start, ActionSpot & end, float width, float height, float & cut)
	{
		double const dx = double(end.X) - start.X;
		double const dy = double(end.Y) - start.Y;
		double from = 0.0;
		double to = 1.0;
		auto side = [&](double toward, double room) {
			if (toward == 0.0) {
				return(room >= 0.0);
			}
			double const at = room / toward;
			if (toward < 0.0) {
				from = std::max(from, at);
			} else {
				to = std::min(to, at);
			}
			return(from <= to);
		};
		cut = 0.0f;
		if (!side(-dx, start.X) || !side(dx, double(width) - start.X) || !side(-dy, start.Y) || !side(dy, double(height) - start.Y)) {
			return(false);
		}
		ActionSpot const whole = start;
		start = ActionSpot{ float(whole.X + dx * from), float(whole.Y + dy * from) };
		end = ActionSpot{ float(whole.X + dx * to), float(whole.Y + dy * to) };
		cut = float(from);
		return(true);
	}


	/// <summary>
	/// Moves the dash pattern on by the steps that were cut away at the start, so that the dashes in view stay where they are
	/// while the start of the line leaves the window. offset and slide are those of ActionDash::Runs.
	/// </summary>
	inline void Skip_Dashes(int & offset, float & slide, float skipped)
	{
		float const ahead = skipped - slide;
		float const whole = std::ceil(ahead);
		offset += int(whole);
		slide = whole - ahead;
	}


	/// <summary>
	/// How far above its draw point the middle of a standing model appears, in pixels.
	/// </summary>
	inline float Middle_Rise(float low, float high)
	{
		return(0.8660254f * 0.5f * (low + high));
	}
}
