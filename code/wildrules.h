/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "habitat.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <vector>


// The rules of the animals' behavior and of the director that places them (wildlife.h). Free of game types.
namespace WildRules {

enum BehaviorType : std::uint8_t {
	BEHAVIOR_NONE,
	BEHAVIOR_SHOCK,			// Drifts at the prey and shocks everything in the connected water round it.
	BEHAVIOR_STING,			// Minds its own business; stings what passes right under it.
	BEHAVIOR_AMBUSH,		// Lies hidden until prey is close, attacks, hides again when it is quiet.
	BEHAVIOR_DRIFT,			// Comes in with an ion storm and is carried by the wind.
	BEHAVIOR_ROD,			// Rooted; draws the lightning of an ion storm and discharges it.
	BEHAVIOR_PACK,			// Hunts by ear round a den.
	BEHAVIOR_COUNT
};


/// What a type's rules section says about its behavior.
struct Traits
{
	BehaviorType Behavior = BEHAVIOR_NONE;
	bool IsWaterHunter = false;		// Notices only vehicles on water.
	int Sense = 0;					// Cells within which it notices prey.
	int Quiet = 0;					// Seconds without prey before it hides, or before a pack loses it.
	int Slow = 0;					// Percent of its speed a stung unit loses.
	int SlowTime = 0;				// Seconds that lasts.
	int Heal = 0;					// Strength per second close to falling water.
	int Flee = 0;					// Percent of its strength at which it runs home.
	int GrowsInto = -1;				// Vehicle type it turns into after an ion storm.
	int GrowAge = 0;				// Minutes old it must be.
	int GrowMax = 0;				// Most of that type its house may have.
	int GasPuffs = 0;				// Puffs of Tiberium gas it bursts into.
	int SeedChance = 0;				// Percent chance that one cell of Tiberium is left.
	int RodRange = 0;				// Cells within which it draws lightning.
	int RodStrikes = 0;				// Strikes until it discharges.
	int Height = 0;					// Leptons above the ground or water a floating type keeps; 0 is the rules' HoverHeight.
	int Max = 0;					// Most the director places; 0 leaves the type to map makers.
	int CellsPer = 0;				// Cells of habitat for each animal.
	int PackLow = 1;
	int PackHigh = 1;
};


constexpr int MAX_ANIMALS = 24;			// Animals of the director on one map, those of a storm included.
constexpr int NORMAL_STRENGTH = 30;		// The random map setting that stands for the normal number of animals.
constexpr int MIST_CELLS = 3;			// Distance from a waterfall at which WildHeal= works.
constexpr int MIN_DISTANCE = 10;		// Cells from anything a player owns.
constexpr int START_DISTANCE = 12;		// Cells from a start position.
constexpr int DEN_DISTANCE = 48;			// Cells between packs of one kind; halved until the map has room.


struct Step
{
	int X = 0;
	int Y = 0;
};


/// The map step of a facing, 0 north to 7 northwest.
inline constexpr Step Facing_Step(int facing)
{
	constexpr int x[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
	constexpr int y[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
	return{ x[facing & 7], y[facing & 7] };
}


inline BehaviorType Parse_Behavior(std::string_view text)
{
	static constexpr std::string_view names[BEHAVIOR_COUNT] = { "None", "Shock", "Sting", "Ambush", "Drift", "Rod", "Pack" };
	for (int index = 0; index < BEHAVIOR_COUNT; index++) {
		if (Habitat::Same_Word(text, names[index])) {
			return(BehaviorType(index));
		}
	}
	return(BEHAVIOR_NONE);
}


/// <summary>
/// The number of animals of one species a map holds: one for each `cells_per` cells of its habitat, at the strength the
/// match asks for, never more than `max`.
/// </summary>
/// <returns>0 where the habitat is too small for one, so that a puddle stays empty.</returns>
inline int Species_Number(int cells, int cells_per, int max, int strength)
{
	if (cells <= 0 || cells_per <= 0 || max <= 0 || strength <= 0) {
		return(0);
	}
	long long const number = (long long)cells * strength / ((long long)cells_per * NORMAL_STRENGTH);
	return(int(std::min(number, (long long)max)));
}


/// Whether a place this many cells away is less than `distance` cells off.
inline constexpr bool Is_Near(int dx, int dy, int distance)
{
	return(dx * dx + dy * dy < distance * distance);
}


/// Takes animals from the largest species, one at a time, until all of them together are no more than `total`.
inline void Trim(std::vector<int> & numbers, int total)
{
	int sum = 0;
	for (int const number : numbers) sum += number;
	while (sum > std::max(total, 0)) {
		auto const largest = std::max_element(numbers.begin(), numbers.end());
		(*largest)--;
		sum--;
	}
}


/// <summary>
/// The size of the next pack when `left` animals of a species are still to be placed. A rest too small for a pack joins
/// the one before it when that stays within `high`.
/// </summary>
/// <param name="roll">A random number from low to high.</param>
/// <returns>0 when fewer than a pack are left.</returns>
inline constexpr int Pack_Size(int left, int low, int high, int roll)
{
	if (left < low) {
		return(0);
	}
	int const size = std::min(left, roll);
	return(left - size < low && left <= high ? left : size);
}


/// <summary>
/// How far a shock runs through water from the middle of a square of cells, in steps of one cell in any direction.
/// </summary>
/// <param name="is_water">(2 * radius + 1) squared cells, row by row.</param>
/// <returns>As many distances; -1 for a cell the shock does not reach.</returns>
inline std::vector<int> Conduct(std::vector<bool> const & is_water, int radius)
{
	int const width = 2 * radius + 1;
	std::vector<int> steps(is_water.size(), -1);
	if (radius < 0 || is_water.size() != std::size_t(width) * std::size_t(width)) {
		return(steps);
	}
	std::size_t const middle = std::size_t(radius) * width + radius;
	if (!is_water[middle]) {
		return(steps);
	}
	std::vector<std::size_t> open{ middle };
	steps[middle] = 0;
	for (std::size_t next = 0; next < open.size(); next++) {
		int const x = int(open[next] % width);
		int const y = int(open[next] / width);
		if (steps[open[next]] >= radius) continue;
		for (int dy = -1; dy <= 1; dy++) {
			for (int dx = -1; dx <= 1; dx++) {
				if (x + dx < 0 || y + dy < 0 || x + dx >= width || y + dy >= width) continue;
				std::size_t const cell = std::size_t(y + dy) * width + (x + dx);
				if (steps[cell] < 0 && is_water[cell]) {
					steps[cell] = steps[open[next]] + 1;
					open.push_back(cell);
				}
			}
		}
	}
	return(steps);
}


/// <summary>
/// The cells of a square that can be walked to from one of them without leaving it.
/// </summary>
/// <param name="can_step">can_step(x, y, facing): may the walker step onto this cell of the square in this direction?</param>
/// <returns>width * width cells, row by row; none when the start lies outside.</returns>
template<typename Function>
std::vector<bool> Walk(int width, int from_x, int from_y, Function const & can_step)
{
	std::vector<bool> reached(std::size_t(std::max(width, 0)) * std::size_t(std::max(width, 0)));
	if (from_x < 0 || from_y < 0 || from_x >= width || from_y >= width) {
		return(reached);
	}
	std::vector<int> open{ from_y * width + from_x };
	reached[open.front()] = true;
	for (std::size_t next = 0; next < open.size(); next++) {
		int const here = open[next];
		for (int facing = 0; facing < 8; facing++) {
			Step const step = Facing_Step(facing);
			int const x = here % width + step.X;
			int const y = here / width + step.Y;
			if (x < 0 || y < 0 || x >= width || y >= width || reached[std::size_t(y) * width + x] || !can_step(x, y, facing)) continue;
			reached[std::size_t(y) * width + x] = true;
			open.push_back(y * width + x);
		}
	}
	return(reached);
}


/// The shock loses half of itself with every cell.
inline int Shock_Damage(int damage, int steps)
{
	if (damage <= 0 || steps < 0) {
		return(0);
	}
	return(std::max(1, damage >> std::min(steps, 30)));
}


/// How many animals of one species come in with a storm: a pack, short of those of its kind and of all storm animals that
/// are still on the map.
inline constexpr int Storm_Number(int roll, int max, int alive, int all_alive, int total)
{
	return(std::max(0, std::min({ roll, max - alive, total - all_alive })));
}


/// Has an animal lived through the whole storm that ends now, and is it old enough to grow up? Frames throughout.
inline bool Is_Grown(int born, int storm_start, int now, int age)
{
	return(storm_start >= 0 && born <= storm_start && now - born >= age);
}


/// Speed that is left of `speed` after a loss in percent; a moving unit never stops altogether.
inline int Slowed(int speed, int percent)
{
	if (speed <= 0 || percent <= 0) {
		return(speed);
	}
	return(std::max(1, speed * (100 - std::min(percent, 100)) / 100));
}


/// <summary>
/// One frame of drifting with the wind, in leptons.
/// </summary>
/// <param name="facing">The facing the wind blows toward.</param>
/// <param name="wind">0 calm to 1024 storm.</param>
inline constexpr Step Drift_Step(int facing, int wind)
{
	int const leptons = 9 + std::clamp(wind, 0, 1024) * 9 / 1024;
	Step const step = Facing_Step(facing);
	bool const diagonal = step.X != 0 && step.Y != 0;
	int const length = diagonal ? std::max(1, leptons * 181 / 256) : leptons;
	return{ step.X * length, step.Y * length };
}


/// Follows the height the ground asks for by at most `rate` in a frame, so a cliff lifts a drifting animal smoothly.
inline constexpr int Follow_Height(int height, int wanted, int rate)
{
	return(height + std::clamp(wanted - height, -rate, rate));
}

}
