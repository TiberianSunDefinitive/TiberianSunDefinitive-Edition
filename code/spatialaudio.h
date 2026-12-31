/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include "audiodsp.h"
#include "coord.h"

#include <string>

/// <summary>
/// Spatial audio for sounds that live in the game world: looping engine, movement and base
/// sounds, positional one-shots, voices, and diegetic UI cues. Attached directly onto the
/// unified AudioEngine miniaudio mixing graph.
///
/// Nothing here reads or writes simulation state, and it uses its own random numbers, so
/// it cannot disturb multiplayer sync.
/// </summary>
class SpatialAudio
{
	public:
		typedef bool (*SourceFn)(void * user, Coord & coord, float & intensity);

		enum {
			INVALID_EMITTER = -1,
			MAX_EMITTERS = 384,			// Live emitters, audible or not (10-bit handle index).
			MAX_REAL_VOICES = 64,		// Emitters that actually decode and mix at once.
			MAX_PROFILES = 512,
			VOICE_CACHE_BYTES = 64 * 1024 * 1024
		};

		bool Init(bool no_device = false);
		void Log_Requests(void);
		void Shutdown(void);
		bool Available(void) const { return(Ready); }

		int Load_Profiles(void);

		int Start(char const * profile, Coord const & coord, SourceFn source = NULL, void * user = NULL);
		int Play_Once(char const * profile, Coord const & coord, float intensity = 1.0f);
		int Play_Once_Delayed(char const * profile, Coord const & coord, int delay_ms, float intensity = 1.0f);

		void Move(int handle, Coord const & coord, float intensity);
		void Set_Mix(int handle, float gain, float pitch = 1.0f);
		void Set_Muffle(float amount);
		void Set_Duck(float ambient, float effects, float voice);
		void Set_Master(float level);

		void Trigger_Concussion(Coord const & at, float strength);
		void Set_Acoustic_Space(AudioDsp::AcousticSpace space, float cave_mix = 0.0f);
		void Apply_Mix_Preset(void);

		bool Play_World(char const * name, void const * aud, Coord const & coord, float volume, int priority, char const * context = NULL, bool ambient = false, bool is_explosion = false);

		int Play_Voice(char const * file, Coord const * at, float gain, bool radio = true, bool comms_filter = false, float flat_pan = 0.0f);

		int Play_Ui_Wav(char const * file, float gain = 1.0f, float pitch = 1.0f, bool loop = false);

		void Set_Voice_Level(float level);

		bool Place(Coord const & coord, float & gain, float & pan) const;
		bool Has_Profile(char const * profile) const;

		// For the options screen's samples: a profile's first sample and level; the sample and
		// level SPATIAL.INI gives a game sound (the file stays empty when its own sample plays);
		// and the largest share of a world sound that reaches the reverb.
		bool Profile_Sample(char const * profile, std::string & file, float & volume) const;
		void World_Sound(char const * name, std::string & file, float & level) const;
		float World_Reverb_Send(void) const;

		void Stop(int handle);
		void Stop_All(void);
		bool Is_Active(int handle) const;

		void Update(void);
		void Suspend(void);

		int Voice_Count(void) const { return(RealVoices); }
		int Emitter_Count(void) const { return(LiveEmitters); }

	private:
		struct Impl;
		Impl * P = NULL;
		bool Ready = false;
		int RealVoices = 0;
		int LiveEmitters = 0;
};

extern SpatialAudio Spatial;
