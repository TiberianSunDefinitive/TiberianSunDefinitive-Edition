/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/THEME.H 1     3/03/97 10:26a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : THEME.H                                                      *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : August 14, 1994                                              *
 *                                                                                             *
 *                  Last Update : August 14, 1994   [JLB]                                      *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "musicdirector.h"
#include "stimer.h"
#include "vector.h"

#include "side.hh"
#include "theme.hh"

#include <vector>

class CCINIClass;

struct ThemeControl {
	ThemeControl(void);
	bool Fill_In(CCINIClass const & ini);

	char Name[256];			// Filename of score.
	char Fullname[64];		// Text number for full score name.
	int Scenario;			// Scenario when it first becomes available.
	float Duration;			// Duration of theme in seconds.
	bool Normal;			// Allowed in normal game play?
	bool Repeat;			// Always repeat this score?
	bool Available;			// Is the score available?
	bool Enabled;			// Included in the player's playlist?
	int Channels;			// 1 = mono, 2 = stereo, 0 = unknown.
	int FailCount;			// Consecutive failures to start this score.
	int Owner;				// What houses are allowed to play this theme (bit field)?
	bool ExactLength;		// Was Duration read from a WAV header? AUD headers set Duration too but leave this false, so only WAV scores crossfade.
};

class ThemeClass
{
	private:
		char const * Theme_File_Name(ThemeType theme);

		int Current;				// Handle to current score.
		ThemeType Score;			// Score number currently being played.
		ThemeType Pending;			// Score to play next.

		/*
		 * This is the volume the music is played at (0 - 255). At zero the theme handler
		 * does not bother starting a score at all.
		 */
		int Volume;

		/*
		 * Repeat one plays the current score again; off stops once the playlist has run
		 * out. A score can also ask to repeat on its own account through its Repeat setting.
		 */
		ThemeRepeatType RepeatMode;
		bool ListEnded;				// Repeat is off and the playlist has run out.
		unsigned long RetryAt;			// GetTickCount() before which an empty allowed list is not retried.
		bool RetryActive;
		bool NoneAllowedLogged;

		/*
		 * If the next score is to be picked at random rather than in order, then this flag
		 * will be true. The score just played is never picked again immediately.
		 */
		bool IsShuffle;

		/*
		 * If scores are to fade into each other, then this flag will be true. A score that
		 * ends is then crossfaded with the next one (the next starts while the last few
		 * seconds of the old one fade out); with it off, scores start and stop with a hard cut.
		 */
		bool IsFade;
		unsigned long PlayStartTick;		// GetTickCount() when the current score started.

		/*
		 * A suspended score (focus lost, a dialog that needs the sound, ...) is paused rather
		 * than abandoned: Score and Pending are kept as they were and the point it had reached
		 * is remembered, so Resume() carries on from that very spot instead of starting over
		 * or picking something else. A "hold" suspension is not resumed by the AI on its own.
		 */
		enum class HoldType : unsigned char {NONE, DIALOG, PLAYER};
		bool Suspended;
		HoldType SuspendHold;
		bool LowPowerHold;
		float SuspendFraction;			// How far through the score it was (0 - 1).
		int SuspendLevel;				// Volume it was fading in from, or -1 when it was at the score volume.
		int SuspendFadeTicks;			// Ticks of that fade still to run.
		bool Suspend_Current(char const * why);
		void Stop_Playback(bool fade);
		bool Crossfade_Due(void) const;

		// A front-end screen's score plays again whenever it ends, shuffle or not.
		bool LoopCurrent;
		bool LoopNext;
		ThemeType Find_Exact(char const * name) const;

		std::vector<ThemeType> ShuffleDeck;
		int ShuffleIndex;
		void Reshuffle_Deck(ThemeType last_played = THEME_NONE);

		MusicDirector::State Director;
		ThemeType IonSavedTheme;
		float IonSavedFraction;
		unsigned long LastDirectorMs;
		unsigned DirectorSeed;

		/*
		 * These are the scores the theme handler knows about, in the order they were read
		 * from the rules. A ThemeType is an index into this list.
		 */
		DynamicVectorClass<ThemeControl *> Themes;

		enum {
			THEME_DELAY=TIMER_SECOND,
			THEME_CROSSFADE=TIMER_SECOND*4,		// Overlap, in ticks, when fading between scores.
			RETRY_MS=1000						// Delay, in milliseconds, before retrying an empty allowed list.
		};

	public:
		ThemeClass(void);

		ThemeType From_Name(char const * name) const;
		ThemeType Playlist_Theme(char const * name) const;
		ThemeType Next_Song(ThemeType index, bool skip = false);
		ThemeType What_Is_Playing(void) const {return(Score);}
		ThemeType Queued_Song(void) const {return(Pending);}
		bool Is_Allowed(ThemeType index) const;
		bool Is_Available(ThemeType theme) const {return(theme >= 0 && (unsigned)theme < (unsigned)Themes.Count() && Themes[theme]->Available);}
		bool Is_Enabled(ThemeType theme) const {return(theme >= 0 && (unsigned)theme < (unsigned)Themes.Count() && Themes[theme]->Enabled);}
		void Set_Enabled(ThemeType theme, bool on);
		bool Is_Regular(ThemeType theme) const {return(theme != THEME_NONE && Themes[theme]->Normal);}
		char const * Base_Name(ThemeType index) const;
		char const * Full_Name(ThemeType index) const;
		int Max_Themes(void) const {return(Themes.Count());}
		void Log_Requests(void);
		int Play_Song(ThemeType index);
		bool Seek_Fraction(float fraction);
		bool Still_Playing(void) const;
		int Track_Length(ThemeType index) const;
		int Track_Channels(ThemeType index) const {return((unsigned)index < (unsigned)Themes.Count() ? Themes[index]->Channels : 0);}
		int Play_Elapsed_Seconds(void) const;
		float Play_Progress(void) const;
		void Scan(void);
		void AI(void);
		void Fade_Out(void) {Queue_Song(THEME_QUIET);}
		void Queue_Song(ThemeType index);
		void Set_Theme_Data(ThemeType theme, int scenario, int owners);
		void Stop(bool fade = false);
		void Suspend(bool hold = false);
		void Resume(bool force = false);
		void Toggle_Player_Pause(void);
		bool Is_Player_Paused(void) const {return(Suspended && SuspendHold == HoldType::PLAYER);}
		void Set_Low_Power_Hold(bool on);
		void Clear_Low_Power_Hold(void);
		bool Is_Low_Power_Hold(void) const {return(LowPowerHold);}
		void Note_Combat_Event(float weight);
		void Suspend_For_Ion_Storm(void);
		void Stop_Ion_Storm(bool keep_resume);
		void Clear_Ion_Storm_Resume(void);
		void Resume_From_Ion_Storm(ThemeType fallback);
		void Reset_Playlist_State(void);
		bool Is_Suspended(void) const {return(Suspended);}
		void Set_Shuffle(bool on);
		void Set_Repeat_Mode(ThemeRepeatType mode)
		{
			bool const was_ended = ListEnded;
			if (RepeatMode == THEME_REPEAT_ONE && mode != THEME_REPEAT_ONE && Score != THEME_NONE && Pending == Score) {
				Pending = THEME_PICK_ANOTHER;
			}
			RepeatMode = mode;
			ListEnded = false;
			RetryActive = false;
			NoneAllowedLogged = false;
			if (was_ended && mode != THEME_REPEAT_OFF && Score != THEME_NONE && Pending == THEME_NONE) {
				Pending = THEME_PICK_ANOTHER;
			}
		}
		ThemeRepeatType Repeat_Mode(void) const {return(RepeatMode);}
		bool List_Ended(void) const {return(ListEnded);}
		bool Is_Shuffle(void) const {return(IsShuffle);}
		bool Can_Force_Mission_Song(ThemeType theme) const;
		bool Request_Mission_Song(ThemeType theme);
		void Begin_Mission_Music(ThemeType start);
		void Play_Screen_Song(ThemeType theme);
		void Set_Fade(bool on) {IsFade = on;}
		bool Is_Fade(void) const {return(IsFade);}

		void Set_Volume(int volume);

		void Init_Themes(CCINIClass const & ini);
		void Free_Themes(void);
};

extern ThemeClass Theme;
