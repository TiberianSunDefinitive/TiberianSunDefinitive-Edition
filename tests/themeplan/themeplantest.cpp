/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

// Original score numbering, the mission-song decision and the front-end screen scores.

#include "themeplan.h"

#include <cstdio>

namespace {

using namespace ThemePlan;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

int Index_Of(std::vector<std::string> const & list, char const * name)
{
	for (std::size_t i = 0; i < list.size(); i++) {
		if (Same_Name(list[i].c_str(), name)) return((int)i);
	}
	return(-1);
}

void Test_Order(void)
{
	// A THEME01.INI that numbers its own list, leaves out the Firestorm scores and lists TIMEBOMB.
	std::vector<std::string> listed = {"INTRO", "VALVES1B", "TIMEBOMB", "SCORE", "MAPS", "COMMANDO", "GOTAPRES", "timebomb"};
	std::vector<std::string> order = Build_Theme_Order(listed);
	Check(Index_Of(order, "TIMEBOMB") == 11, "TIMEBOMB keeps number 11");
	Check(Index_Of(order, "WHATLURK") == 12, "WHATLURK keeps number 12");
	Check(Index_Of(order, "SCORE") == 19 && Index_Of(order, "MAPS") == 20, "SCORE and MAPS keep 19 and 20");
	Check(Index_Of(order, "IONSTORM") == 21, "IONSTORM is 21");
	Check(Index_Of(order, "SLAVESYS") == 29, "SLAVESYS is 29, the number maps use");
	Check(Index_Of(order, "DMACHINE") == 31, "the last Firestorm score is 31");
	Check(Index_Of(order, "COMMANDO") == 32 && Index_Of(order, "GOTAPRES") == 33, "new names follow the originals in file order");
	Check(order.size() == 34, "a name listed twice is kept once");
	Check(Index_Of(order, "TIME") == -1, "a part of a name matches nothing");
}

void Test_Choice(void)
{
	MissionSongState s;
	Check(Choose_Mission_Song(s) == MISSION_SONG_LEGACY, "skirmish and multiplayer keep the old behaviour");
	s.Known = true;
	Check(Choose_Mission_Song(s) == MISSION_SONG_SKIP, "a song out of the playlist starts in no kind of match");
	s.InPlaylist = true;
	Check(Choose_Mission_Song(s) == MISSION_SONG_LEGACY, "a song in the playlist plays in skirmish and multiplayer");
	s.SinglePlayer = true;
	s.Known = s.Available = s.InPlaylist = s.Audible = true;
	Check(Choose_Mission_Song(s) == MISSION_SONG_START, "a mission's song starts");
	s.Playing = true;
	Check(Choose_Mission_Song(s) == MISSION_SONG_KEEP, "a song already playing is not started again");
	s.Playing = false;
	s.InPlaylist = false;
	Check(Choose_Mission_Song(s) == MISSION_SONG_SKIP, "a score the player removed from the playlist is not forced");
	s.InPlaylist = true;
	s.Audible = false;
	Check(Choose_Mission_Song(s) == MISSION_SONG_SKIP, "music off forces nothing");
	s.Audible = true;
	s.Available = false;
	Check(Choose_Mission_Song(s) == MISSION_SONG_SKIP, "a missing score file forces nothing");
	s.Available = true;
	s.Known = false;
	Check(Choose_Mission_Song(s) == MISSION_SONG_SKIP, "a mission with no song forces nothing");
}

void Test_Screens(void)
{
	Check(std::strcmp(Screen_Score(SCREEN_CAMPAIGN_MAP, false), "MAPS") == 0, "Tiberian Sun's mission selection plays MAPS");
	Check(std::strcmp(Screen_Score(SCREEN_CAMPAIGN_MAP, true), "FSMAP") == 0, "a Firestorm mission selection plays FSMAP");
	Check(std::strcmp(Screen_Score(SCREEN_TOUR_SIDE, true), "FSMAP") == 0, "the tour's side choice plays FSMAP");
	Check(std::strcmp(Screen_Score(SCREEN_TOUR_MAP, true), "MAPS") == 0, "the tour's territory map plays MAPS");
	Check(Screen_Score(SCREEN_MAIN_MENU, false) == NULL, "the main menu is chosen elsewhere");
}


void Put_Aud_Header(unsigned char * h, unsigned rate, unsigned long packed, unsigned long unpacked, unsigned char flags)
{
	h[0] = (unsigned char)(rate & 0xFF);
	h[1] = (unsigned char)(rate >> 8);
	for (int i = 0; i < 4; i++) {
		h[2 + i] = (unsigned char)(packed >> (8 * i));
		h[6 + i] = (unsigned char)(unpacked >> (8 * i));
	}
	h[10] = flags;
	h[11] = 99;
}

void Test_Aud_Length(void)
{
	unsigned char h[12];
	// IONSTORM, SCORE, MAPS and the other AUD scores with no Length= resumed from the start after a
	// loss of focus, since their progress read as zero.
	Put_Aud_Header(h, 22050, 22050 * 2 * 30, 22050 * 2 * 120, 2);
	float minutes = Aud_Header_Minutes(h, sizeof(h));
	Check(minutes > 1.999f && minutes < 2.001f, "a 16-bit mono AUD of 120 s reads as 2 minutes");
	Put_Aud_Header(h, 22050, 22050 * 4 * 15, 22050 * 4 * 60, 3);
	minutes = Aud_Header_Minutes(h, sizeof(h));
	Check(minutes > 0.999f && minutes < 1.001f, "a 16-bit stereo AUD of 60 s reads as 1 minute");
	Put_Aud_Header(h, 0, 100, 100, 2);
	Check(Aud_Header_Minutes(h, sizeof(h)) == 0.0f, "a header with no rate gives no length");
	Check(Aud_Header_Minutes(h, 8) == 0.0f, "a short read gives no length");
}

void Test_Suspend_Fade(void)
{
	// A score fading out when the focus went came back at full level and played to its end.
	SuspendedFade fade = Suspend_Fade(true, false, 0, 0, 200);
	Check(fade.Drop, "a score fading out is not resumed");
	// One fading in came back at full level at once.
	fade = Suspend_Fade(false, true, 60, 150, 200);
	Check(!fade.Drop && fade.Level == 60 && fade.FadeTicks == 150, "a score fading in resumes at the level it reached and finishes the fade");
	fade = Suspend_Fade(false, false, 0, 0, 200);
	Check(!fade.Drop && fade.Level == 200 && fade.FadeTicks == 0, "a score at its level resumes at that level");
	fade = Suspend_Fade(false, true, 200, 10, 200);
	Check(!fade.Drop && fade.Level == 200 && fade.FadeTicks == 0, "a fade that already reached the level resumes at the level");
}

void Test_Repeat_Track(void)
{
	// Non-playlist Repeat=yes tracks (IONSTORM, FSMAP, FSMENU) keep looping under shuffle.
	Check(Should_Repeat_Track(false, false, true, true, false), "non-normal Repeat=yes track loops under shuffle");
	Check(Should_Repeat_Track(false, false, false, true, false), "non-normal Repeat=yes track loops without shuffle");
	Check(!Should_Repeat_Track(false, false, true, true, true), "normal Repeat=yes track does not loop under shuffle");
	Check(Should_Repeat_Track(false, false, false, true, true), "normal Repeat=yes track loops without shuffle");
	Check(!Should_Repeat_Track(false, false, false, false, false), "Repeat=no track does not loop");
	Check(Should_Repeat_Track(true, false, true, false, true), "repeat-one loops any track under shuffle");
	Check(Should_Repeat_Track(false, true, true, false, true), "loop-current loops any track under shuffle");
}

}

int main(void)
{
	Test_Order();
	Test_Choice();
	Test_Screens();
	Test_Aud_Length();
	Test_Suspend_Fade();
	Test_Repeat_Track();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
