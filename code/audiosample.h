/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

/// <summary>
/// The sound an audio option plays when it is changed, so that the new setting is heard. One
/// sample sounds at a time, on streams of its own: game sounds, the announcer's queue, the music
/// and the simulation are left alone.
/// </summary>

// Every Options row that is heard.
enum AudioSample {
	AUDIOSAMPLE_NONE = -1,
	AUDIOSAMPLE_MIX_PRESET,
	AUDIOSAMPLE_EFFECTS,
	AUDIOSAMPLE_ANNOUNCER,
	AUDIOSAMPLE_DUCK,
	AUDIOSAMPLE_CHATTER_LEVEL,
	AUDIOSAMPLE_WEAPONS,
	AUDIOSAMPLE_EXPLOSIONS,
	AUDIOSAMPLE_OTHER_EFFECTS,
	AUDIOSAMPLE_INCOME,
	AUDIOSAMPLE_AMBIENT_LEVEL,
	AUDIOSAMPLE_VEHICLES,
	AUDIOSAMPLE_INFANTRY,
	AUDIOSAMPLE_AIRCRAFT,
	AUDIOSAMPLE_WEATHER,
	AUDIOSAMPLE_BASE,
	AUDIOSAMPLE_ENVIRONMENT,
	AUDIOSAMPLE_NEW_ANNOUNCER,
	AUDIOSAMPLE_UNIT_VOICES,
	AUDIOSAMPLE_IDLE_CHATTER,
	AUDIOSAMPLE_FOLEY,
	AUDIOSAMPLE_REVERB,
	AUDIOSAMPLE_CONCUSSION,
	AUDIOSAMPLE_CROSSFEED,
	AUDIOSAMPLE_RADIO_FILTER,
	AUDIOSAMPLE_SPATIAL_VOICES,
	AUDIOSAMPLE_BUILDING_SELECT,
	AUDIOSAMPLE_COUNT
};


namespace AudioSampleLogic {

	enum Sound {
		SOUND_SHOT_AND_BLAST,
		SOUND_SHOT,
		SOUND_BLAST,
		SOUND_PLACEMENT,
		SOUND_CREDIT_TICKS,
		SOUND_ANNOUNCER_LINE,
		SOUND_NEW_LINE,
		SOUND_REACTION_LINE,
		SOUND_ORDER_LINE,
		SOUND_IDLE_LINE,
		SOUND_BUILDING,
		SOUND_COLLAPSE,
		SOUND_WIND,
		SOUND_ENGINE,
		SOUND_STEPS,
		SOUND_ROTOR,
		SOUND_THUNDER,
		SOUND_POWER_PLANT,
		SOUND_RIVER
	};

	// The part of the mix the sample is heard on.
	enum Route {
		ROUTE_WORLD,
		ROUTE_VOICE,
		ROUTE_ANNOUNCER,
		ROUTE_AMBIENT
	};

	struct Row {
		AudioSample Which;
		Sound Source;
		Route Bus;
		bool OnlyWhenOn;	// A switch that adds something is silent when it is switched off.
		bool Slider;
	};

	inline constexpr Row TABLE[AUDIOSAMPLE_COUNT] = {
		{AUDIOSAMPLE_MIX_PRESET, SOUND_SHOT_AND_BLAST, ROUTE_WORLD, false, false},
		{AUDIOSAMPLE_EFFECTS, SOUND_BLAST, ROUTE_WORLD, false, true},
		{AUDIOSAMPLE_ANNOUNCER, SOUND_ANNOUNCER_LINE, ROUTE_ANNOUNCER, false, true},
		{AUDIOSAMPLE_DUCK, SOUND_ANNOUNCER_LINE, ROUTE_ANNOUNCER, false, true},
		{AUDIOSAMPLE_CHATTER_LEVEL, SOUND_REACTION_LINE, ROUTE_VOICE, false, true},
		{AUDIOSAMPLE_WEAPONS, SOUND_SHOT, ROUTE_WORLD, false, true},
		{AUDIOSAMPLE_EXPLOSIONS, SOUND_BLAST, ROUTE_WORLD, false, true},
		{AUDIOSAMPLE_OTHER_EFFECTS, SOUND_PLACEMENT, ROUTE_WORLD, false, true},
		{AUDIOSAMPLE_INCOME, SOUND_CREDIT_TICKS, ROUTE_WORLD, false, true},
		{AUDIOSAMPLE_AMBIENT_LEVEL, SOUND_WIND, ROUTE_AMBIENT, false, true},
		{AUDIOSAMPLE_VEHICLES, SOUND_ENGINE, ROUTE_AMBIENT, false, true},
		{AUDIOSAMPLE_INFANTRY, SOUND_STEPS, ROUTE_AMBIENT, false, true},
		{AUDIOSAMPLE_AIRCRAFT, SOUND_ROTOR, ROUTE_AMBIENT, false, true},
		{AUDIOSAMPLE_WEATHER, SOUND_THUNDER, ROUTE_AMBIENT, false, true},
		{AUDIOSAMPLE_BASE, SOUND_POWER_PLANT, ROUTE_AMBIENT, false, true},
		{AUDIOSAMPLE_ENVIRONMENT, SOUND_RIVER, ROUTE_AMBIENT, false, true},
		{AUDIOSAMPLE_NEW_ANNOUNCER, SOUND_NEW_LINE, ROUTE_ANNOUNCER, true, false},
		{AUDIOSAMPLE_UNIT_VOICES, SOUND_ORDER_LINE, ROUTE_VOICE, true, false},
		{AUDIOSAMPLE_IDLE_CHATTER, SOUND_IDLE_LINE, ROUTE_VOICE, true, false},
		{AUDIOSAMPLE_FOLEY, SOUND_COLLAPSE, ROUTE_WORLD, true, false},
		{AUDIOSAMPLE_REVERB, SOUND_SHOT, ROUTE_WORLD, false, false},
		{AUDIOSAMPLE_CONCUSSION, SOUND_BLAST, ROUTE_WORLD, false, false},
		{AUDIOSAMPLE_CROSSFEED, SOUND_SHOT, ROUTE_WORLD, false, false},
		{AUDIOSAMPLE_RADIO_FILTER, SOUND_ORDER_LINE, ROUTE_VOICE, false, false},
		{AUDIOSAMPLE_SPATIAL_VOICES, SOUND_ORDER_LINE, ROUTE_VOICE, false, false},
		{AUDIOSAMPLE_BUILDING_SELECT, SOUND_BUILDING, ROUTE_VOICE, true, false},
	};

	inline Row const * Find(int which)
	{
		return((which >= 0 && which < AUDIOSAMPLE_COUNT) ? &TABLE[which] : nullptr);
	}

	// Is anything heard when the row now stands this way?
	inline bool Plays(int which, bool on)
	{
		Row const * row = Find(which);
		return(row != nullptr && (on || !row->OnlyWhenOn));
	}

	inline constexpr float MAX_SECONDS = 2.0f;		// No sample is longer.
	inline constexpr float LOOP_SECONDS = 1.5f;		// A cut from a looping sound.
	inline constexpr float WINDOW_SECONDS = 0.02f;
	inline constexpr float FALL_SECONDS = 0.2f;
	inline constexpr float SLIDER_MOST = 18.0f;
	inline constexpr unsigned WHEEL_REST_MS = 200;

	inline bool Wheel_Rested(unsigned long now, unsigned long turned)
	{
		return(now - turned >= WHEEL_REST_MS);
	}

	// The loudness of each window of a sample, 1 for the loudest.
	inline std::vector<float> Loudness(float const * samples, size_t frames, int channels, int rate)
	{
		std::vector<float> shape;
		if (samples == nullptr || channels < 1 || rate <= 0) return(shape);
		size_t const window = std::max<size_t>(1, (size_t)(WINDOW_SECONDS * rate));
		float loudest = 0.0f;
		for (size_t first = 0; first < frames; first += window) {
			size_t const last = std::min(frames, first + window);
			double sum = 0.0;
			for (size_t i = first * channels; i < last * channels; i++) sum += (double)samples[i] * samples[i];
			shape.push_back((float)std::sqrt(sum / ((last - first) * channels)));
			loudest = std::max(loudest, shape.back());
		}
		if (loudest > 0.0f) {
			for (float & level : shape) level /= loudest;
		}
		return(shape);
	}

	inline float Loudness_At(std::vector<float> const & shape, float seconds)
	{
		if (seconds < 0.0f) return(0.0f);
		size_t const at = (size_t)(seconds / WINDOW_SECONDS);
		return(at < shape.size() ? shape[at] : 0.0f);
	}

	// Rises at once and falls from full to nothing in FALL_SECONDS.
	inline float Follow(float level, float target, float seconds)
	{
		if (target >= level) return(target);
		return(std::max(target, level - seconds / FALL_SECONDS));
	}

	// How thick the filled part of a slider is drawn.
	inline float Thickness(float normal, float level)
	{
		return(normal + (SLIDER_MOST - normal) * std::clamp(level, 0.0f, 1.0f));
	}
}


/// Plays the row's sample at the settings as they now stand, in place of any other. "on" is the
/// state of a switch and "nod" the side whose announcer speaks. Returns false if nothing is heard.
bool Audio_Sample_Play(AudioSample which, bool on = true, bool nod = false);

/// Called every pass of the screen that plays samples. True while there is something to redraw.
bool Audio_Sample_Update(void);

void Audio_Sample_Stop(void);

/// How loud the row's sample is at this moment, 0 to 1, for its slider.
float Audio_Sample_Level(AudioSample which);
