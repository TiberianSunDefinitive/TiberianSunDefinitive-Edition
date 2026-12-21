/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure combat-reactive music director logic. Presentation only; never touches simulation
// state or synchronized random numbers.

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace MusicDirector {

	enum Mood {
		MOOD_CALM = 0,
		MOOD_TENSE = 1,
		MOOD_COMBAT = 2
	};

	struct Candidate {
		int Id = -1;
		Mood TrackMood = MOOD_TENSE;
	};

	struct State {
		float Intensity = 0.0f;
		Mood CurrentMood = MOOD_CALM;
		float HighCombatSec = 0.0f;
		float LastSurgeSec = 100.0f;
	};

	inline void Reset(State & s)
	{
		s = State();
	}

	inline bool Str_Eq_CI(char const * a, char const * b)
	{
		if (a == nullptr || b == nullptr) return false;
		while (*a != '\0' && *b != '\0') {
			if (std::toupper(static_cast<unsigned char>(*a)) != std::toupper(static_cast<unsigned char>(*b))) {
				return false;
			}
			++a;
			++b;
		}
		return *a == *b;
	}

	inline bool Str_Contains_CI(char const * hay, char const * needle)
	{
		if (hay == nullptr || needle == nullptr || *needle == '\0') return false;
		std::size_t const nlen = std::strlen(needle);
		for (char const * p = hay; *p != '\0'; ++p) {
			std::size_t i = 0;
			while (i < nlen && p[i] != '\0'
				&& std::toupper(static_cast<unsigned char>(p[i])) == std::toupper(static_cast<unsigned char>(needle[i]))) {
				++i;
			}
			if (i == nlen) return true;
		}
		return false;
	}

	inline Mood Mood_Of_Track(char const * base_name, char const * extra_tag = nullptr)
	{
		static char const * const calm[] = {
			"DUSKHOUR", "GLOOM", "LONETROP", "WHATLURK", "SCOUT", "FLURRY", "MUTANTS",
			"INDAMB", "RAR_FLOATING", "RAR_BOG", "RAR_GLOOM", "RAR_WASTELAND",
			"RAINNITE", "TDR_RAIN_NIGHT", "TDB_RAIN_NIGHT", "TDB_DUSK_HOUR",
			"RAR_GROUNDWIRE", "RAR_THE_SEARCH", "RAR_TRACTION", "RAR_UNDER_THOUGHTS",
			"TDR_DRONE", "TDR_HEARTBREAK", "TDR_CREEPING_UPON"
		};
		static char const * const combat[] = {
			"VALVES1B", "PHAROTEK", "NODCRUSH", "TIMEBOMB", "MADRAP", "KMACHINE",
			"DMACHINE", "SLAVESYS", "COMMANDO", "DOGFIGHT", "MOVEIT", "STOMP",
			"ACTONINS", "PACKIRON", "LINEFIRE", "MECHMAN", "GOTAPRES", "STOPTHEM",
			"RAR_HELL_MARCH", "RAR_HELL_MARCH_RETAL", "RAB_HELL_MARCH", "RAB_HELL_MARCH_DEMO",
			"RAB_HM_2_3_MEDLEY", "RAB_GRINDER_1_2_MEDLEY", "RAR_CRUSH", "RAR_CRUSH_RETAL",
			"RAB_CRUSH", "RAR_BIG_FOOT", "RAB_BIG_FOOT", "RAR_WORKMEN", "RAR_WORKMEN_RETAL",
			"RAB_WORKMEN", "RAR_RELOAD_FIRE", "RAR_ROLL_OUT", "RAR_SMASH", "RAR_TERMINATE",
			"RAR_TWIN_CANNON", "RAR_TWIN_CANNON_RETAL", "RAB_BLOW_IT_UP", "RAB_BRAIN_FREEZE",
			"TDR_ACT_ON_INSTINCT", "TDR_ACT_ON_INSTINCT_OST", "TDB_ACT_ON_INSTINCT",
			"TDR_FIGHT_WIN", "TDR_AIRSTRIKE", "TDR_DEMOLITION", "TDR_IRON_FIST",
			"TDR_NO_MERCY", "TDR_NO_MERCY_OST", "TDB_NO_MERCY", "TDR_TAKE_EM_OUT",
			"TDR_WARFARE_STOP", "TDB_WARFARE_STOP", "TDB_MAD_RAP", "TDB_TARGET_MECH_MAN",
			"TDR_TARGET_MECH_MAN", "TDR_CANYON_CHASE", "TDR_MARCH_TO_DOOM", "TDR_TO_BE_FEARED"
		};
		for (char const * name : calm) {
			if (Str_Eq_CI(base_name, name)) return MOOD_CALM;
		}
		for (char const * name : combat) {
			if (Str_Eq_CI(base_name, name)) return MOOD_COMBAT;
		}
		if (extra_tag != nullptr) {
			if (Str_Contains_CI(extra_tag, "FKTS") || Str_Contains_CI(extra_tag, "METAL")) return MOOD_COMBAT;
			if (Str_Contains_CI(extra_tag, "AMBIENT")) return MOOD_CALM;
		}
		if (Str_Contains_CI(base_name, "FKTS")) return MOOD_COMBAT;
		return MOOD_TENSE;
	}

	inline void Note_Event(State & s, float weight)
	{
		float const w = std::max(weight, 0.0f);
		// Diminishing contribution so a single huge volley doesn't instantly peg from 0 to 1.
		float const headroom = 1.0f - s.Intensity;
		s.Intensity = std::clamp(s.Intensity + w * (0.35f + 0.65f * headroom), 0.0f, 1.0f);
	}

	inline void Step(State & s, float dt)
	{
		float const step_dt = std::clamp(dt, 0.0f, 2.0f);
		if (step_dt <= 0.0f) return;

		// Smooth decay (~22 s time constant).
		s.Intensity *= std::exp(-step_dt / 22.0f);
		if (s.Intensity < 0.001f) s.Intensity = 0.0f;

		// Hysteresis keeps mood steady instead of oscillating at thresholds.
		switch (s.CurrentMood) {
			case MOOD_CALM:
				if (s.Intensity >= 0.64f) s.CurrentMood = MOOD_COMBAT;
				else if (s.Intensity >= 0.28f) s.CurrentMood = MOOD_TENSE;
				break;
			case MOOD_TENSE:
				if (s.Intensity >= 0.62f) s.CurrentMood = MOOD_COMBAT;
				else if (s.Intensity < 0.20f) s.CurrentMood = MOOD_CALM;
				break;
			case MOOD_COMBAT:
				if (s.Intensity < 0.20f) s.CurrentMood = MOOD_CALM;
				else if (s.Intensity < 0.48f) s.CurrentMood = MOOD_TENSE;
				break;
		}

		if (s.Intensity >= 0.72f) {
			s.HighCombatSec += step_dt;
		} else {
			s.HighCombatSec = std::max(0.0f, s.HighCombatSec - step_dt * 1.5f);
		}
		s.LastSurgeSec += step_dt;
	}

	inline bool Should_Surge_Crossfade(State const & s, Mood playing_mood, float playing_elapsed_sec)
	{
		return playing_mood == MOOD_CALM
			&& playing_elapsed_sec >= 45.0f
			&& s.HighCombatSec >= 6.0f
			&& s.LastSurgeSec >= 45.0f;
	}

	inline void Mark_Surge(State & s)
	{
		s.LastSurgeSec = 0.0f;
		s.HighCombatSec = 0.0f;
	}

	inline float Mood_Weight(Mood candidate, Mood wanted)
	{
		int const d = std::abs(static_cast<int>(candidate) - static_cast<int>(wanted));
		if (d == 0) return 4.0f;
		if (d == 1) return 1.5f;
		return 0.25f;
	}

	inline int Pick_Next(std::vector<Candidate> const & candidates, Mood wanted, unsigned seed)
	{
		if (candidates.empty()) return -1;
		float total = 0.0f;
		for (Candidate const & c : candidates) {
			total += Mood_Weight(c.TrackMood, wanted);
		}
		if (!(total > 0.0f)) return candidates[0].Id;

		unsigned h = seed;
		h ^= h >> 16;
		h *= 0x85EBCA6Bu;
		h ^= h >> 13;
		h *= 0xC2B2AE35u;
		h ^= h >> 16;
		float const r = static_cast<float>(h & 0xFFFFFFu) / static_cast<float>(0x1000000u) * total;
		float acc = 0.0f;
		for (Candidate const & c : candidates) {
			acc += Mood_Weight(c.TrackMood, wanted);
			if (r < acc) return c.Id;
		}
		return candidates.back().Id;
	}

} // namespace MusicDirector
