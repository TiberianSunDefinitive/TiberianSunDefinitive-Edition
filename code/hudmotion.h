/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "holoanim.h"
#include "rect.h"

namespace HudMotion {

class Shift
{
	public:
		void Begin(int direction, unsigned now)
		{
			Direction = (direction > 0) - (direction < 0);
			Start = now;
		}

		int Pixels(unsigned now, float distance, bool instant)
		{
			unsigned const elapsed = now - Start;
			if (instant || elapsed >= 150) Direction = 0;
			if (!Direction) return 0;
			return (int)std::lround(Direction * distance * (1.0f - HoloAnim::Travel(elapsed / 150.0f)));
		}

	private:
		int Direction = 0;
		unsigned Start = 0;
};


// Reverse a moving panel from its current position, even across a clock wrap.
class Motion
{
	public:
		float Sample(bool opening, unsigned now, bool instant)
		{
			unsigned const duration = 200;
			if (instant) {
				Opening = opening;
				Start = now - duration;
				Ready = true;
				return(opening ? 1.0f : 0.0f);
			} else if (!Ready) {
				Opening = opening;
				Start = opening ? now : now - duration;
				Ready = true;
			} else if (Opening != opening) {
				Start = now - (duration - std::min(now - Start, duration));
				Opening = opening;
			}
			float const t = HoloAnim::Travel((float)(now - Start) / duration);
			return(Opening ? t : 1.0f - t);
		}

	private:
		unsigned Start = 0;
		bool Opening = false;
		bool Ready = false;
};


inline Rect Between(Rect const & origin, Rect const & target, float t)
{
	auto at = [t](int from, int to) {return (int)std::lround(std::lerp((float)from, (float)to, t));};
	return Rect(at(origin.X, target.X), at(origin.Y, target.Y), at(origin.Width, target.Width), at(origin.Height, target.Height));
}


inline Rect Sample_Area(Rect const & area, int width, int height)
{
	if (area.Width == width && area.Height == height) return Rect(0, 0, width, height);
	auto const sample = HoloAnim::Fit({0, 0, (float)width, (float)height}, {0, 0, (float)area.Width, (float)area.Height});
	int const w = std::clamp((int)std::lround(sample.W), 1, width);
	int const h = std::clamp((int)std::lround(sample.H), 1, height);
	return Rect((width - w) / 2, (height - h) / 2, w, h);
}


// Keep the incoming edge pinned inside the card so moving the artwork never exposes the empty drawer.
inline HoloAnim::Panel Cameo_Crop(int offset, bool vertical, int width, int height)
{
	float const extent = (float)std::max(1, vertical ? height : width);
	float const size = extent / (extent + std::abs((float)offset));
	float const edge = offset < 0 ? 1.0f - size : 0.0f;
	float const centre = (1.0f - size) * 0.5f;
	return {vertical ? centre : edge, vertical ? edge : centre, size, size};
}

}
