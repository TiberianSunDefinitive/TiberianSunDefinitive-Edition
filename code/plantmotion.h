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
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

/*
 * How the picture of a terrain object moves: Motion= and MotionAmount= of its rules, or its line in the [Motion] section of the theatre's control
 * file (spritefx.cpp). Picture only. What sways bends in the wind (spritefx.h GpuFoliageLook); the other two ways hang on nothing but the clock and
 * the cell. The same numbers stand in fs_gpusprite.sc Fx_Plant_Alive.
 */
namespace PlantMotion {

	enum Way {
		STILL,
		SWAY,
		BREATHE,		// A fungus, a pod or a bladder: it swells about its foot.
		WRITHE			// A changed fern or a root with arms: waves run up it and shift it aside.
	};

	struct Motion
	{
		Way How = STILL;
		float Amount = 1.0f;
	};

	struct Look
	{
		static constexpr int MOST_PERCENT = 200;		// The highest MotionAmount=.

		static constexpr float BREATH_WIDER = 0.025f;	// A full breath makes the picture so much wider
		static constexpr float BREATH_TALLER = 0.015f;	// and taller.
		static constexpr float BREATH_IN = 0.60f;		// The share of its time a plant breathes in.
		static constexpr float BREATH_LATE = 0.15f;		// The top follows the foot by so much of the period, or it would look like a zoom.
		static constexpr float BREATH_FOOT = 0.20f;		// Up to this share of the height the breath grows from nothing: the foot stays where it is.
		static constexpr float BREATH_SECONDS[2] = { 4.0f, 7.0f };

		static constexpr float WRITHE_SHIFT = 0.03f;	// Of the height, at the top. It grows with the square of the height.
		static constexpr float WRITHE_SECOND = 0.4f;	// The second wave has this share of the first's strength
		static constexpr float WRITHE_FASTER = 2.3f;	// and runs so much faster.
		static constexpr float WRITHE_TURN = 0.6f;		// From the foot to the top the waves run through so much of a turn: arms snake instead of leaning.
		static constexpr float WRITHE_SECONDS[2] = { 3.0f, 5.0f };

		static constexpr float SHADOW = 0.5f;			// A painted shadow moves by this share of what throws it.
	};


	/// The way a text names; how stays as it is when it names none.
	inline bool Parse_Way(std::string_view text, Way & how)
	{
		std::string word;
		for (char const letter : text) {
			if (!std::isspace(static_cast<unsigned char>(letter))) {
				word += static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
			}
		}
		static constexpr std::string_view NAMES[] = { "none", "sway", "breathe", "writhe" };
		for (int way = STILL; way <= WRITHE; way++) {
			if (word == NAMES[way]) {
				how = static_cast<Way>(way);
				return(true);
			}
		}
		return(false);
	}


	inline float Amount_Of(int percent)
	{
		return(static_cast<float>(std::clamp(percent, 0, Look::MOST_PERCENT)) / 100.0f);
	}


	/// A line of the control file: the way and how much in percent, as in "writhe,45". Without a number it is 100.
	inline bool Parse(std::string const & text, Motion & motion)
	{
		std::size_t const comma = text.find(',');
		Motion read;
		if (!Parse_Way(std::string_view(text).substr(0, comma), read.How)) {
			return(false);
		}
		if (comma != std::string::npos) {
			read.Amount = Amount_Of(std::atoi(text.c_str() + comma + 1));
		}
		motion = read;
		return(true);
	}


	inline double Fract(double value)
	{
		return(value - std::floor(value));
	}


	/// A plant's own period, seconds. turn: its place in the period, 0 .. 1, from its cell.
	inline double Period(float const (&seconds)[2], float turn)
	{
		return(seconds[0] + (seconds[1] - seconds[0]) * Fract(turn * 7.31));
	}


	/// How full a breathing plant is at a height, 0 its foot .. 1 its top.
	inline float Breath(float turn, float height, double seconds)
	{
		double const pi = 3.141592653589793;
		double const at = Fract(seconds / Period(Look::BREATH_SECONDS, turn) + turn - Look::BREATH_LATE * height);
		double const full = (at < Look::BREATH_IN) ? 0.5 - 0.5 * std::cos(pi * at / Look::BREATH_IN) : 0.5 + 0.5 * std::cos(pi * (at - Look::BREATH_IN) / (1.0 - Look::BREATH_IN));
		float const near_foot = std::clamp(height / Look::BREATH_FOOT, 0.0f, 1.0f);
		return(static_cast<float>(full) * near_foot * near_foot * (3.0f - 2.0f * near_foot));
	}


	/// How far aside a writhing plant is at a height, in heights of the picture, to the right above 0.
	inline float Writhe(float turn, float height, double seconds)
	{
		double const full_turn = 6.283185307179586;
		double const period = Period(Look::WRITHE_SECONDS, turn);
		double const first = std::sin(full_turn * Fract(seconds / period + turn - Look::WRITHE_TURN * height));
		double const second = std::sin(full_turn * Fract(Look::WRITHE_FASTER * seconds / period + Fract(turn * 3.77) - Look::WRITHE_TURN * height));
		return(Look::WRITHE_SHIFT * height * height * static_cast<float>(first + Look::WRITHE_SECOND * second));
	}


	/// The room a picture of this size needs on every side to move in, pixels.
	inline int Margin(Motion const & motion, int width, int height)
	{
		float most = 0.0f;
		if (motion.How == BREATHE) {
			most = std::max(0.5f * static_cast<float>(width) * Look::BREATH_WIDER, static_cast<float>(height) * Look::BREATH_TALLER);
		} else if (motion.How == WRITHE) {
			most = static_cast<float>(height) * Look::WRITHE_SHIFT * (1.0f + Look::WRITHE_SECOND);
		}
		return(static_cast<int>(std::ceil(most * motion.Amount)) + 2);
	}
}
