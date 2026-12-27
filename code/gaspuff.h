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
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

/*
 * The gas that the mouths of Tiberium growth cough up now and then, as pure functions of the picture's clock and a hash of where a colony of
 * mouths stands (presentation only; gasfx.cpp draws it, tests/gaspuff). A colony has a turn every 15 to 60 seconds and sleeps through some of
 * them; at a turn one to four of its mouths go, the biggest first. A puff leaves along the way of its mouth, hangs, rises with the wind, opens
 * and tears.
 */
namespace GasPuffLook {
	inline constexpr int MOST = 48;					// Puffs drawn at once, the ones nearest to the middle of the view.
	inline constexpr float THICK = 0.35f;			// The most a puff hides of what is behind it,
	inline constexpr float VENT_THICK = 0.45f;		// and one of a ground vent that hurts, which is
	inline constexpr float VENT_SIZE = 2.0f;		// this much larger.
	inline constexpr float WIDEST = 16.0f;			// Radius (pixels at 1x) no puff grows beyond but those that hurt, which stand out by it.
	inline constexpr float SMALLEST = 1.0f;			// Radius of a mouth that lets off a puff of its own.
	inline constexpr float BREATH_THICK = 0.55f;	// A colony of smaller mouths gives one breath, this share as thick.
	inline constexpr float GLOW_SECONDS = 1.5f;		// How long a mouth lights its gas at night,
	inline constexpr float EMBER = 0.36f;			// and what light the gas keeps until it is gone, so that it can be seen in the dark.
	inline constexpr double NAP = 150.0;			// Seconds a sleeping colony sleeps at least,
	inline constexpr float NAPS = 0.22f;			// and the share of these times it does.
	inline constexpr double LONGEST = 9.0;			// Seconds after which nothing of a turn is left.
	inline constexpr float GAS[3] = { 0.588f, 0.667f, 0.275f };		// By day.
	inline constexpr float LIGHT[3][3] = { { 0.376f, 0.941f, 0.329f }, { 0.275f, 0.925f, 0.729f }, { 1.0f, 0.659f, 0.243f } };	// Of a mouth: green, teal, amber.
}

namespace GasPuff {

constexpr uint32_t Mix(uint32_t h)
{
	h ^= h >> 16;
	h *= 0x85EBCA6Bu;
	h ^= h >> 13;
	h *= 0xC2B2AE35u;
	h ^= h >> 16;
	return(h);
}


/// 0 up to 1 from a key and what it is asked for.
constexpr float Unit(uint32_t key, uint32_t salt)
{
	return(float(Mix(key ^ (salt + 1u) * 0x9E3779B1u) >> 8) / 16777216.0f);
}


/// The key of a colony: where its block of ground begins (or the cell of a terrain object) and its number there.
constexpr uint32_t Colony_Key(int cell_x, int cell_y, int colony)
{
	return(Mix(uint32_t(cell_x) * 73856093u ^ uint32_t(cell_y) * 19349663u ^ uint32_t(colony + 1) * 83492791u));
}


enum Condition : unsigned {
	CONDITION_NIGHT = 1,
	CONDITION_TIBERIUM = 2,		// Within five cells.
	CONDITION_ION_STORM = 4,
	CONDITION_HEAVY_RAIN = 8
};


/// How much more often turns come.
constexpr float Haste(unsigned conditions)
{
	return(((conditions & CONDITION_NIGHT) ? 1.6f : 1.0f) * ((conditions & CONDITION_TIBERIUM) ? 1.5f : 1.0f)
		* ((conditions & CONDITION_ION_STORM) ? 2.0f : 1.0f) * ((conditions & CONDITION_HEAVY_RAIN) ? 0.6f : 1.0f));
}


struct Turn
{
	int64_t Number = 0;
	double Start = 0.0;		// Seconds of the picture's clock.
	bool IsAwake = true;
};


/// The turn a colony had last at a time, or one so many turns before it.
inline Turn Turn_Before(uint32_t key, double clock, float haste, int back = 0)
{
	double const stretch = (30.0 + 10.0 * Unit(key, 1u)) / std::max(haste, 0.05f);
	double const phase = Unit(key, 2u) * stretch;
	auto const start = [&](int64_t number) {
		return((double(number) + 0.5 * Unit(Mix(key + uint32_t(number) * 0x9E3779B1u), 3u)) * stretch - phase);
	};
	Turn turn;
	turn.Number = int64_t(std::floor((clock + phase) / stretch));
	if (start(turn.Number) > clock) {
		--turn.Number;
	}
	turn.Number -= back;
	turn.Start = start(turn.Number);
	int64_t const nap = int64_t(std::floor(turn.Start / GasPuffLook::NAP + Unit(key, 4u)));
	turn.IsAwake = Unit(Mix(key + uint32_t(nap) * 0xC2B2AE35u), 5u) >= GasPuffLook::NAPS;
	return(turn);
}


constexpr uint32_t Turn_Key(uint32_t key, int64_t turn)
{
	return(Mix(key ^ uint32_t(turn) * 0x27D4EB2Fu));
}


/// How many of a colony's mouths go at a turn: one to four, mostly one or two.
constexpr int Mouths_Of_Turn(uint32_t turn_key, int mouths)
{
	float const r = Unit(turn_key, 6u);
	int const count = (r < 0.38f) ? 1 : ((r < 0.70f) ? 2 : ((r < 0.88f) ? 3 : 4));
	return(std::min(count, mouths));
}


/// Seconds after the start of the turn at which its first, second .. mouth goes: 0.3 to 1.2 from one to the next.
constexpr float Delay(uint32_t turn_key, int index)
{
	float delay = 0.0f;
	for (int i = 1; i <= index; ++i) {
		delay += 0.3f + 0.9f * Unit(turn_key, 7u + uint32_t(i));
	}
	return(delay);
}


struct Puff			// What a puff has of its own. Pixels at 1x and seconds.
{
	float Life = 4.0f;
	float Swell = 7.5f;		// Its width at the end over that of its mouth.
	float Throw = 6.0f;		// How far the cough carries it along the way of the mouth.
	float Lift = 2.4f;		// Rise a second once it hangs,
	float Drift = 2.8f;		// and drift with a wind of 1.
	float Seed = 0.0f;		// 0..1.
};


inline Puff Puff_Of(uint32_t turn_key, int index, float radius)
{
	uint32_t const key = Mix(turn_key + uint32_t(index) * 0x9E3779B1u);
	Puff p;
	p.Life = 3.0f + 2.0f * Unit(key, 21u);
	p.Swell = std::min(6.0f + 3.0f * Unit(key, 22u), GasPuffLook::WIDEST / radius);
	p.Throw = 1.5f + std::min(radius, 2.2f) * (1.8f + 1.6f * Unit(key, 23u));
	p.Lift = 1.6f + 1.5f * Unit(key, 24u);
	p.Drift = 2.2f + 1.4f * Unit(key, 25u);
	p.Seed = Unit(key, 26u);
	return(p);
}


/// The puff of a ground vent that hurts: large, and it stays where it hurts for as long as it does.
inline Puff Vent_Puff_Of(uint32_t turn_key, float radius)
{
	Puff p = Puff_Of(turn_key, 0, radius);
	p.Life = 4.7f;
	p.Swell = GasPuffLook::VENT_SIZE * 7.5f;
	p.Lift *= 0.6f;
	p.Drift *= 0.5f;
	return(p);
}


struct Pose
{
	float X = 0.0f;			// From the mouth, pixels at 1x, y down the screen.
	float Y = 0.0f;
	float Radius = 0.0f;	// Pixels at 1x.
	float Stretch = 1.0f;	// How much longer it is along its way than across.
	float Thick = 0.0f;		// 0..1 of the most it may hide.
	float Torn = 0.0f;		// 0 whole .. 1 in rags.
	float Body = 0.0f;		// Thick for a puff drawn from rendered frames, which thin out by themselves,
	float Frame = 0.0f;		// and how far it is through them, 0..1.
	float Glow = 0.0f;		// 0..1 of the light its mouth throws on it at night.
	float Motes = 0.0f;		// 0..1 of the light of the motes that ride in it.
};


constexpr float Ease(float from, float to, float x)
{
	float const t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
	return(t * t * (3.0f - 2.0f * t));
}


/// Where and how a puff is so many seconds after it left a mouth that points along `way` in a wind (both on the screen, y down).
inline Pose Pose_Of(Puff const & p, float radius, float age, float way_x, float way_y, float wind_x, float wind_y)
{
	Pose pose;
	if (age < 0.0f || age >= p.Life) {
		return(pose);
	}
	float const u = age / p.Life;
	float const thrown = p.Throw * (1.0f - std::exp(-age / 0.13f));
	float const drift = p.Drift * age * age / (age + 0.9f);
	float const lift = p.Lift * age * age / (age + 0.7f);
	float const sway = 0.9f * u * std::sin(1.4f * age + 6.2831853f * p.Seed);
	pose.X = way_x * thrown + wind_x * drift + sway;
	pose.Y = way_y * thrown + wind_y * drift - lift;
	pose.Radius = radius * (1.0f + (p.Swell - 1.0f) * (1.0f - (1.0f - u) * (1.0f - u)));
	pose.Stretch = 1.0f + 1.3f * std::exp(-age / 0.22f);
	pose.Thick = Ease(0.0f, 0.12f, age) * (1.0f - Ease(0.25f, 1.0f, u));
	pose.Body = Ease(0.0f, 0.12f, age) * (1.0f - Ease(0.80f, 1.0f, u));
	pose.Frame = std::min(1.08f * u, 1.0f);
	pose.Torn = Ease(0.05f, 0.95f, u);
	float const spent = std::min(age / GasPuffLook::GLOW_SECONDS, 1.0f);
	pose.Glow = GasPuffLook::EMBER + (1.0f - GasPuffLook::EMBER) * (1.0f - spent * spent * spent);
	pose.Motes = Ease(0.10f, 0.40f, age) * (1.0f - Ease(0.45f, 0.95f, u));
	return(pose);
}


/// How much of a puff another one lies over, 0..1, when their middles are so far apart.
constexpr float Overlap(float distance, float radius, float other_radius)
{
	float const size = std::min(other_radius / radius, 1.0f);
	return(Ease(0.0f, 1.0f, 1.0f - distance / (radius + other_radius)) * size * size);
}


/// How thick a puff is among others that lie over so much of it, as a share of one that is alone: together they must not hide what each lets through.
constexpr float Share(float others)
{
	return(1.0f / (1.0f + 0.45f * std::max(others, 0.0f)));
}


struct Mouth		// One line of mouths.txt or mouths_things.txt.
{
	int Slot = 0;			// Cell of the tile.
	float X = 0.0f;			// Cells, from the top corner of that cell; for a terrain object from the middle of its cell.
	float Y = 0.0f;
	float Height = 0.0f;	// Levels over that cell.
	float Radius = 0.0f;	// Pixels at 1x.
	float WayX = 0.0f;		// The way it blows on the screen, y down, of length 1.
	float WayY = -1.0f;
	float Open = 1.0f;		// How open it lies to the viewer, 0..1.
	int Colour = 0;			// Of GasPuffLook::LIGHT.
	int Colony = 0;			// Its number within the tile.
};


enum LineType {
	LINE_NOTHING,		// Empty or a comment.
	LINE_MOUTH,
	LINE_BAD
};


/// Takes a line of these files apart. The name comes back in capitals.
inline LineType Read_Line(std::string_view line, std::string & name, Mouth & mouth)
{
	line = line.substr(0, line.find(';'));
	std::string_view words[12];
	int count = 0;
	size_t at = 0;
	while (at < line.size()) {
		size_t const from = line.find_first_not_of(" \t\r\n", at);
		if (from == std::string_view::npos) {
			break;
		}
		at = std::min(line.find_first_of(" \t\r\n", from), line.size());
		if (count >= 12) {
			return(LINE_BAD);
		}
		words[count++] = line.substr(from, at - from);
	}
	if (count == 0) {
		return(LINE_NOTHING);
	}
	if (count != 11 || words[0].size() > 23) {
		return(LINE_BAD);
	}
	float value[11] = {};
	for (int i = 1; i < 11; ++i) {
		char const * const last = words[i].data() + words[i].size();
		auto const read = std::from_chars(words[i].data(), last, value[i]);
		if (read.ec != std::errc() || read.ptr != last || !std::isfinite(value[i])) {
			return(LINE_BAD);
		}
	}
	auto const within = [&value](int i, float low, float high) { return(value[i] >= low && value[i] <= high); };
	if (!within(1, 0.0f, 255.0f) || !within(2, -8.0f, 8.0f) || !within(3, -8.0f, 8.0f) || !within(4, -4.0f, 16.0f) || !within(5, 0.05f, 8.0f)
		|| !within(9, 0.0f, 2.0f) || !within(10, 0.0f, 255.0f)) {
		return(LINE_BAD);
	}
	name.assign(words[0]);
	for (char & c : name) {
		c = (c >= 'a' && c <= 'z') ? char(c - 'a' + 'A') : c;
	}
	mouth = Mouth();
	mouth.Slot = int(value[1]);
	mouth.X = value[2];
	mouth.Y = value[3];
	mouth.Height = value[4];
	mouth.Radius = value[5];
	float const length = std::hypot(value[6], value[7]);
	if (length > 0.01f) {
		mouth.WayX = value[6] / length;
		mouth.WayY = value[7] / length;
	}
	mouth.Open = std::clamp(value[8], 0.0f, 1.0f);
	mouth.Colour = int(value[9]);
	mouth.Colony = int(value[10]);
	return(LINE_MOUTH);
}


struct Source		// A mouth on the map.
{
	int CellX = 0;			// The cell it belongs to,
	int CellY = 0;
	float X = 0.0f;			// and its place in cells of the map.
	float Y = 0.0f;
	float Z = 0.0f;			// Levels,
	float Ground = 0.0f;	// and the level of its cell.
	float Radius = 0.0f;	// Pixels at 1x.
	float WayX = 0.0f;
	float WayY = -1.0f;
	float Open = 1.0f;
	float Thick = 1.0f;		// Share of the thickness of a common puff.
	int Colour = 0;
};


/*
 * Leaves of a colony's mouths those that puff, the biggest first. Mouths below the smallest size only glow; a colony that has no others gives
 * one thin breath from its middle.
 */
inline void Settle(std::vector<Source> & mouths)
{
	if (mouths.empty()) {
		return;
	}
	std::sort(mouths.begin(), mouths.end(), [](Source const & a, Source const & b) {
		return(a.Radius != b.Radius ? a.Radius > b.Radius : (a.X != b.X ? a.X < b.X : a.Y < b.Y));
	});
	if (mouths.front().Radius >= GasPuffLook::SMALLEST) {
		while (mouths.back().Radius < GasPuffLook::SMALLEST) {
			mouths.pop_back();
		}
		return;
	}
	Source all = mouths.front();
	all.X = all.Y = all.Z = all.Ground = all.WayX = all.WayY = all.Open = 0.0f;
	float area = 0.0f;
	float const share = 1.0f / float(mouths.size());
	for (Source const & m : mouths) {
		all.X += m.X * share;
		all.Y += m.Y * share;
		all.Z += m.Z * share;
		all.Ground += m.Ground * share;
		all.WayX += m.WayX;
		all.WayY += m.WayY;
		all.Open += m.Open * share;
		area += m.Radius * m.Radius;
	}
	float const length = std::hypot(all.WayX, all.WayY);
	all.WayX = (length > 0.01f) ? all.WayX / length : 0.0f;
	all.WayY = (length > 0.01f) ? all.WayY / length : -1.0f;
	all.Radius = std::clamp(std::sqrt(area), 0.5f, 1.2f);
	all.Thick = GasPuffLook::BREATH_THICK;
	mouths.assign(1, all);
}

}
