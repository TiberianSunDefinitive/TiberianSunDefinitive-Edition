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
#include <cstddef>
#include <vector>

/*
 * The order in which the things on the map are looked at for models that are not loaded yet. A round goes over all of them, the nearest to
 * the view first and some in every picture, so that its cost does not grow with the map. No engine types; tested alone.
 */
namespace ModelAhead {

constexpr float REACH = 2.0f;			// Screens round the view whose models are kept loaded. What lies farther off comes when nothing else is to do.
constexpr int SLICE = 32;				// Things looked at in one picture.
constexpr double PAUSE = 0.25;			// Seconds from the start of one round to that of the next.
constexpr double HURRY_PAUSE = 0.10;	// Minimum seconds before a hurry restart, preventing per-frame scan/sort spins.
constexpr float JUMP = 0.25f;			// Screens the view may move before the round begins anew about the new place.

struct Spot
{
	int Index = 0;
	int Id = 0;
	float Away = 0.0f;
	bool Damaged = false;
	bool DamageAhead = false;		// Speculative damage stage / rubble pass for undamaged near buildings, after far standing bodies.
};

// Priority tier:
// 0: near & damaged, 1: near undamaged body, 2: far & damaged, 3: far undamaged body, 4: near undamaged damage-ahead.
inline constexpr int Spot_Tier(Spot const & s)
{
	if (s.DamageAhead) return 4;
	bool const is_near = s.Away <= REACH;
	if (is_near && s.Damaged) return 0;
	if (is_near) return 1;
	if (s.Damaged) return 2;
	return 3;
}

// How many screens a point lies outside the view, 0 inside. x and y count from the view's corner.
inline float Screens_Away(int x, int y, int width, int height)
{
	int const dx = std::max({ -x, x - width, 0 });
	int const dy = std::max({ -y, y - height, 0 });
	return std::max(float(dx) / float(std::max(width, 1)), float(dy) / float(std::max(height, 1)));
}

class Round
{
public:
	// True at the time for a new one. hurry: the last one left something out that has to be asked for again.
	bool Is_Due(double now, int view_x, int view_y, int width, int height, bool hurry) const
	{
		if (!Begun || now < Since || width != Width || height != Height) {
			return true;
		}
		float const across = float(std::max(view_x - X, X - view_x)) / float(std::max(width, 1));
		float const down = float(std::max(view_y - Y, Y - view_y)) / float(std::max(height, 1));
		if (std::max(across, down) > JUMP) {
			return true;
		}
		if (Next < Spots.size()) {
			return false;
		}
		if (StoppedEarly) {
			// Backpressure stopped this round early: never spin-restart immediately on hurry.
			return (now - Since) >= PAUSE;
		}
		return hurry ? ((now - Since) >= HURRY_PAUSE) : ((now - Since) >= PAUSE);
	}

	void Begin(double now, int view_x, int view_y, int width, int height)
	{
		Begun = true;
		StoppedEarly = false;
		Since = now;
		X = view_x;
		Y = view_y;
		Width = width;
		Height = height;
		Next = 0;
		Spots.clear();
	}

	void Add(int index, int id, float away, bool damaged = false, bool damage_ahead = false) { Spots.push_back({ index, id, away, damaged, damage_ahead }); }

	void Arrange(void)
	{
		std::sort(Spots.begin(), Spots.end(), [](Spot const & a, Spot const & b) {
			int const ta = Spot_Tier(a);
			int const tb = Spot_Tier(b);
			if (ta != tb) return ta < tb;
			return a.Away != b.Away ? a.Away < b.Away : a.Index < b.Index;
		});
	}

	// Up to SLICE more; each(spot) looks at one and says whether to go on. False ends the round with backpressure cooldown.
	template<class Each>
	void Go_On(Each && each)
	{
		for (int i = 0; i < SLICE && Next < Spots.size(); ++i) {
			if (!each(Spots[Next++])) {
				StoppedEarly = true;
				Next = Spots.size();
				break;
			}
		}
	}

private:
	std::vector<Spot> Spots;
	std::size_t Next = 0;
	double Since = 0.0;
	int X = 0, Y = 0, Width = 0, Height = 0;
	bool Begun = false;
	bool StoppedEarly = false;
};

}	// namespace ModelAhead
