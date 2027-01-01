/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include "theme.hh"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

/// <summary>
/// The choices behind the music: which scores keep their original numbers, whether a mission's
/// own song may start, and which score a front-end screen plays. Nothing here touches the audio
/// or the game state, so the rules are checked by a test of their own.
/// </summary>
namespace ThemePlan {

	/// A score the original game defined. Maps name scores by their number in the theme list (the
	/// Play Music trigger action holds one), so these keep their original places in the list
	/// whatever a THEME.INI or THEME01.INI on disk numbers its own entries.
	struct OriginalScore {
		char const * Name;
		char const * Fullname;
		float Length;			// Minutes, as the original THEME.INI states.
		bool Normal;			// Played in the playlist during a battle?
		bool Repeat;			// Always plays again when it ends?
	};

	/// The original scores in their original order: Tiberian Sun's own, then Firestorm's.
	inline OriginalScore const * Original_Scores(std::size_t & count)
	{
		static OriginalScore const scores[] = {
			{"INTRO",		"Intro",						3.27f,	false,	true},
			{"VALVES1B",	"Valves",						3.27f,	true,	false},
			{"DUSKHOUR",	"Dusk Hour",					4.11f,	true,	false},
			{"FLURRY",		"Flurry",						4.11f,	true,	false},
			{"MUTANTS",		"Mutants",						4.11f,	true,	false},
			{"APPROACH",	"Approach",						4.42f,	true,	false},
			{"GLOOM",		"Gloom",						3.37f,	true,	false},
			{"INFRARED",	"Infrared",						4.26f,	true,	false},
			{"MADRAP",		"Mad Rap",						4.29f,	true,	false},
			{"REDSKY",		"Red Sky",						2.22f,	true,	false},
			{"STORM",		"Ion Storm",					4.14f,	true,	false},
			{"TIMEBOMB",	"Time Bomb",					2.04f,	true,	false},
			{"WHATLURK",	"What Lurks",					5.13f,	true,	false},
			{"DEFENSE",		"Defense",						4.03f,	true,	false},
			{"HEROISM",		"Heroism",						4.06f,	true,	false},
			{"LONETROP",	"Lone Troop",					4.39f,	true,	false},
			{"NODCRUSH",	"Nod Crush",					3.45f,	true,	false},
			{"PHAROTEK",	"Pharotek",						4.38f,	true,	false},
			{"SCOUT",		"Scout",						4.14f,	true,	false},
			{"SCORE",		"Score Screen",					0.0f,	false,	true},
			{"MAPS",		"Map Selection",				0.0f,	false,	true},
			{"IONSTORM",	"Ion Storm Ambient",			0.0f,	false,	true},
			{"FSMAP",		"FS Map Selection",				0.0f,	false,	true},
			{"ELUSIVE",		"Elusive",						4.27f,	true,	false},
			{"HACKER",		"Hacker",						4.02f,	true,	false},
			{"INFILTRA",	"Infiltration",					4.20f,	true,	false},
			{"LINKUP",		"Link Up",						3.17f,	true,	false},
			{"KMACHINE",	"Killing Machine",				3.27f,	true,	false},
			{"RAINNITE",	"Rain in the night (Part 2)",	3.59f,	true,	false},
			{"SLAVESYS",	"Slave to the system",			2.36f,	true,	false},
			{"FSMENU",		"FS Menu",						0.0f,	false,	true},
			{"DMACHINE",	"Deploy Machines",				3.42f,	true,	false},
		};
		count = sizeof(scores) / sizeof(scores[0]);
		return(scores);
	}

	inline bool Same_Name(char const * a, char const * b)
	{
		if (a == NULL || b == NULL) return(false);
		for (; *a != '\0' && *b != '\0'; a++, b++) {
			char x = *a;
			char y = *b;
			if (x >= 'a' && x <= 'z') x = (char)(x - 'a' + 'A');
			if (y >= 'a' && y <= 'z') y = (char)(y - 'a' + 'A');
			if (x != y) return(false);
		}
		return(*a == *b);
	}

	/// The theme list a game should build: the original scores first, in their places, then every
	/// other name the files list, in the order the files give them. A name a file lists twice, in
	/// any letter case, is kept once. Matching is on the whole name, never on part of a full name:
	/// the test of a name against another score's title is what once dropped a score whose name was
	/// part of "Timebomb (Intro)".
	inline std::vector<std::string> Build_Theme_Order(std::vector<std::string> const & listed)
	{
		std::vector<std::string> order;
		std::size_t count = 0;
		OriginalScore const * scores = Original_Scores(count);
		for (std::size_t index = 0; index < count; index++) {
			order.push_back(scores[index].Name);
		}
		for (std::string const & name : listed) {
			if (name.empty()) continue;
			bool known = false;
			for (std::string const & have : order) {
				if (Same_Name(have.c_str(), name.c_str())) {
					known = true;
					break;
				}
			}
			if (!known) order.push_back(name);
		}
		return(order);
	}

	/// What a request to play a mission's own song comes to.
	enum MissionSongChoice {
		MISSION_SONG_LEGACY,	// Not a single-player mission: leave the old behaviour alone.
		MISSION_SONG_SKIP,		// Nothing is forced; the playlist carries on as it would.
		MISSION_SONG_KEEP,		// It is already playing: let it play and do not start it again.
		MISSION_SONG_START		// Play it now.
	};

	struct MissionSongState {
		bool SinglePlayer = false;		// A campaign or other single-player game, not skirmish or multiplayer.
		bool Audible = false;			// A sound device is present, scores are installed and the music volume is above zero.
		bool Known = false;				// The mission named a score the game has.
		bool Available = false;			// The score's file exists.
		bool InPlaylist = false;		// The player has not taken the score out of the playlist.
		bool Playing = false;			// It is the score playing now (or the one paused for a focus loss).
	};

	inline MissionSongChoice Choose_Mission_Song(MissionSongState const & state)
	{
		if (state.Known && !state.InPlaylist) return(MISSION_SONG_SKIP);
		if (!state.SinglePlayer) return(MISSION_SONG_LEGACY);
		if (!state.Known || !state.Audible || !state.Available || !state.InPlaylist) return(MISSION_SONG_SKIP);
		if (state.Playing) return(MISSION_SONG_KEEP);
		return(MISSION_SONG_START);
	}

	/// The screens that play a score of their own.
	enum Screen {
		SCREEN_MAIN_MENU,
		SCREEN_CAMPAIGN_MAP,		// The campaign mission selection.
		SCREEN_TOUR_SIDE,			// The World Domination Tour while the side is still to be chosen.
		SCREEN_TOUR_MAP				// The World Domination Tour territory map.
	};

	/// The name of the score a screen plays, as the original game plays it: the mission selection
	/// plays FSMAP for a Firestorm campaign and MAPS for Tiberian Sun's own (mapsel.cpp); the tour's
	/// side menu names FSMAP in WDT.MIX's WDTCHOICE.INI and its territory map names MAPS in code
	/// (wdtsel.cpp). The main menu is chosen elsewhere.
	inline char const * Screen_Score(Screen screen, bool firestorm_campaign)
	{
		switch (screen) {
			case SCREEN_CAMPAIGN_MAP:
				return(firestorm_campaign ? "FSMAP" : "MAPS");
			case SCREEN_TOUR_SIDE:
				return("FSMAP");
			case SCREEN_TOUR_MAP:
				return("MAPS");
			default:
				break;
		}
		return(NULL);
	}

	/// The playing time, in minutes, of an .AUD score from the 12 header bytes at the start of
	/// its file (rate, packed size, unpacked size, flags, compression; little-endian). Zero when
	/// the header cannot be read as one. The resume after a loss of focus seeks by this length.
	inline float Aud_Header_Minutes(unsigned char const * header, std::size_t size)
	{
		if (header == NULL || size < 12) return(0.0f);
		unsigned const rate = header[0] | (header[1] << 8);
		unsigned long const unpacked = (unsigned long)header[6] | ((unsigned long)header[7] << 8)
			| ((unsigned long)header[8] << 16) | ((unsigned long)header[9] << 24);
		unsigned const channels = (header[10] & 1) ? 2 : 1;
		unsigned const bytes = (header[10] & 2) ? 2 : 1;
		if (rate < 1000 || rate > 192000 || unpacked == 0 || unpacked > 0x7FFFFFFFul) return(0.0f);
		return(((float)unpacked / (float)(rate * channels * bytes)) / 60.0f);
	}

	/// How a score put aside part way (focus lost, low power) comes back.
	struct SuspendedFade {
		bool Drop;			// It does not come back: the next score or silence follows instead.
		int Level;			// Volume (0-255) it starts at.
		int FadeTicks;		// Ticks (1/60 s) from Level up to the score volume; 0 when it starts at that volume.
	};

	/// A score that was fading out was on its way to the next score or to silence, so it is
	/// dropped. One that was fading in comes back at the level it had reached and finishes the
	/// fade over the time that was left. Anything else comes back at the score volume.
	inline SuspendedFade Suspend_Fade(bool fading_out, bool fading_in, int level, int ticks_left, int volume)
	{
		if (fading_out) return(SuspendedFade{true, 0, 0});
		if (fading_in && ticks_left > 0 && level < volume) return(SuspendedFade{false, level < 0 ? 0 : level, ticks_left});
		return(SuspendedFade{false, volume, 0});
	}

	/// Reports whether a track should play again when it finishes. Non-playlist scores
	/// (such as IONSTORM, FSMAP and FSMENU) keep repeating even while shuffle is enabled.
	inline bool Should_Repeat_Track(bool repeat_one, bool loop_current, bool is_shuffle, bool track_repeat, bool track_normal)
	{
		return(repeat_one || loop_current || (track_repeat && (!is_shuffle || !track_normal)));
	}

	/// Reports whether Main_Loop should auto-queue music from an idle state.
	/// THEME_QUIET (-3) and THEME_PICK_ANOTHER (-2) must not be clobbered.
	inline bool Should_Auto_Queue_Music(ThemeType playing, ThemeType queued, bool list_ended)
	{
		return(playing == THEME_NONE && queued == THEME_NONE && !list_ended);
	}

	/// What Ion_Storm_End should do with the music when a storm finishes.
	enum IonStormEndMusic {
		ION_END_LEAVE_ALONE,		// Another track or THEME_QUIET took over; leave it alone.
		ION_END_STOP_AND_RESUME,	// IONSTORM is actively playing with nothing else replacing it.
		ION_END_CANCEL_QUEUED		// IONSTORM was only queued while idle; cancel it before it starts.
	};

	inline IonStormEndMusic Classify_Ion_Storm_End_Music(ThemeType storm, ThemeType playing, ThemeType queued)
	{
		if (storm == THEME_NONE) {
			return(ION_END_LEAVE_ALONE);
		}
		if (playing == storm && (queued == THEME_NONE || queued == THEME_PICK_ANOTHER || queued == storm)) {
			return(ION_END_STOP_AND_RESUME);
		}
		if (playing == THEME_NONE && queued == storm) {
			return(ION_END_CANCEL_QUEUED);
		}
		return(ION_END_LEAVE_ALONE);
	}

	/// Wrap-safe elapsed check for GetTickCount()-style 32-bit millisecond retry deadlines.
	inline bool Retry_Elapsed(unsigned long now_ms, unsigned long retry_at_ms)
	{
		return(static_cast<std::int32_t>(static_cast<std::uint32_t>(now_ms) - static_cast<std::uint32_t>(retry_at_ms)) >= 0);
	}
}
