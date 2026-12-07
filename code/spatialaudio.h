/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include "coord.h"

/// <summary>
/// Spatial audio for sounds that live in the game world: looping engine, movement and base
/// sounds, and positional one-shots. It runs on miniaudio beside the older DirectSound path
/// (which still carries the music, speech and the stock one-shot effects).
///
/// An emitter is a sound that has a world position. The caller starts it with a profile name,
/// then either keeps moving it with Move, or hands over a source callback that is polled
/// every update. The audio system works out loudness and panning from where the emitter sits
/// relative to the tactical view, virtualizes the quietest emitters when the voice budget is
/// exceeded, and fades emitters in and out so nothing clicks.
///
/// Nothing here reads or writes simulation state, and it uses its own random numbers, so
/// it cannot disturb multiplayer sync.
/// </summary>
class SpatialAudio
{
	public:
		/// Gives the position and intensity of an emitter's owner. Returns false when the owner
		/// is gone, which stops the emitter. Intensity is 0..1 (for a vehicle, its speed as a
		/// fraction of top speed) and drives the profile's pitch and volume curves.
		typedef bool (*SourceFn)(void * user, Coord & coord, float & intensity);

		enum {
			INVALID_EMITTER = -1,
			MAX_EMITTERS = 256,			// Live emitters, audible or not.
			MAX_REAL_VOICES = 48,		// Emitters that actually decode and mix at once.
			MAX_PROFILES = 256,
			VOICE_CACHE_BYTES = 8 * 1024 * 1024	// Decoded voice lines kept between plays.
		};

		/// With no_device the engine mixes nothing and opens no device: a test run that only records requests.
		bool Init(bool no_device = false);
		void Log_Requests(void);
		void Shutdown(void);
		bool Available(void) const { return(Ready); }

		/// Reads the profile definitions from SPATIAL.INI. Safe to call again to reload.
		int Load_Profiles(void);

		/// Starts a looping or one-shot emitter from a named profile.
		/// Returns a handle, or INVALID_EMITTER if there is no such profile or no room.
		int Start(char const * profile, Coord const & coord, SourceFn source = NULL, void * user = NULL);

		/// Starts a one-shot sound from a profile at a world position.
		int Play_Once(char const * profile, Coord const & coord, float intensity = 1.0f);

		/// Moves an emitter and sets its intensity (0..1). A source callback overrides this.
		void Move(int handle, Coord const & coord, float intensity);

		/// Sets an emitter's own level and pitch multipliers, on top of what its profile gives.
		/// The ambient layer uses the level for its master volume, group size and ducking, and
		/// the pitch to make one sample serve units of different sizes.
		void Set_Mix(int handle, float gain, float pitch = 1.0f);

		/// How far the weather is dulling the world's sounds, 0 (clear) to 1 (thick of a storm).
		void Set_Muffle(float amount);

		/// The announcer duck (announceduck.h): level multipliers for the ambient bus, the effects
		/// bus and the voice bus, 1 for none.
		void Set_Duck(float ambient, float effects, float voice);

		/// The overall level of everything played here (0..1), under the effects volume.
		void Set_Master(float level);

		/// Plays one of the game's own positional sound effects (its .AUD data in memory) from
		/// where it is in the game window. Returns false if it must be played the old way. An ambient
		/// sound plays on the ambient bus, under the ambience level, instead of the effects bus.
		bool Play_World(char const * name, void const * aud, Coord const & coord, float volume, int priority, char const * context = NULL, bool ambient = false);

		/// Plays a voice line (a WAV file under the game folder) on the voice bus, flat when at is
		/// NULL or placed like the world sounds when it is not. The decoded line is kept in a cache
		/// of VOICE_CACHE_BYTES that lets go of the least recently used lines not playing. Returns
		/// INVALID_EMITTER, with no message, if the file is missing or cannot be decoded. A radio
		/// line is heard through the ion storm interference (ionradio.h); others stay clean.
		int Play_Voice(char const * file, Coord const * at, float gain, bool radio = true);

		/// Plays a non-positional WAV UI or alert sound (from EXPAND98/game folder or mixfiles)
		/// flat on the effects bus, obeying sound-effects volume rather than voice volume.
		/// Returns INVALID_EMITTER if audio is unavailable or the file cannot be loaded.
		int Play_Ui_Wav(char const * file, float gain = 1.0f);

		/// The level of the voice bus (0..1); nothing else scales it.
		void Set_Voice_Level(float level);

		/// How a sound at a place is heard from the listener: level (0..1) and pan (-1..1).
		/// Returns false if the place is out of earshot.
		bool Place(Coord const & coord, float & gain, float & pan) const;

		/// Is there a profile of this name?
		bool Has_Profile(char const * profile) const;

		/// Fades an emitter out and releases it.
		void Stop(int handle);
		void Stop_All(void);

		/// Is this handle still a live emitter?
		bool Is_Active(int handle) const;

		/// Called as often as the game's maintenance callback runs; does its own rate limiting.
		void Update(void);

		/// Pauses the mixing while the game is out of focus.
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
