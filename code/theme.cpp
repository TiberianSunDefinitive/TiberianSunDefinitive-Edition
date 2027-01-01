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

/* $Header: /CounterStrike/THEME.CPP 3     3/11/97 4:03p Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : THEME.CPP                                                    *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : August 14, 1994                                              *
 *                                                                                             *
 *                  Last Update : August 12, 1996 [JLB]                                        *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   ThemeClass::AI -- Process the theme engine and restart songs.                             *
 *   ThemeClass::Base_Name -- Fetches the base filename for the theme specified.               *
 *   ThemeClass::From_Name -- Determines theme number from specified name.                     *
 *   ThemeClass::Full_Name -- Retrieves the full score name.                                   *
 *   ThemeClass::Is_Allowed -- Checks to see if the specified theme is legal.                  *
 *   ThemeClass::Next_Song -- Calculates the next song number to play.                         *
 *   ThemeClass::Play_Song -- Starts the specified song play NOW.                              *
 *   ThemeClass::Queue_Song -- Queues the song to the play queue.                              *
 *   ThemeClass::Scan -- Scans all scores for availability.                                    *
 *   ThemeClass::Set_Theme_Data -- Set the theme data for scenario and owner.                  *
 *   ThemeClass::Still_Playing -- Determines if music is still playing.                        *
 *   ThemeClass::Stop -- Stops the current theme from playing.                                 *
 *   ThemeClass::ThemeClass -- Default constructor for the theme manager class.                *
 *   ThemeClass::Theme_File_Name -- Constructs a filename for the specified theme.             *
 *   ThemeClass::Track_Length -- Calculates the length of the song (in seconds).               *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"
#include "themescan.h"

#include "theme.h"

#include "ccfile.h"
#include "ccini.h"
#include "ccrand.h"
#include "dbgprint.h"
#include "dsaudio.h"
#include "globals.h"
#include "houstype.h"
#include "incdec.h"
#include "ion.h"
#include "goptions.h"
#include "session.h"
#include "themeplan.h"
#include "vector.h"

#include "audiolog.h"
#include "miniaudio.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstring>
#include <random>
#include <vector>

/// <summary>
/// Private random source for picking scores. It is deliberately not the simulation generator
/// (NonCriticalRandomNumber is reseeded from the shared game seed, so it repeats from game to
/// game and drawing from it here would perturb a stream other code relies on). Seeded from the
/// performance counter and the tick count so every game starts differently.
/// </summary>
static unsigned long Theme_Now_Ms(void)
{
	return(GetTickCount());
}


static int Theme_Random(int low, int high)
{
	static std::mt19937 engine;
	static bool seeded = false;
	if (!seeded) {
		LARGE_INTEGER qpc;
		QueryPerformanceCounter(&qpc);
		std::seed_seq seq{ (unsigned)qpc.LowPart, (unsigned)qpc.HighPart, (unsigned)Theme_Now_Ms(), (unsigned)GetCurrentProcessId() };
		engine.seed(seq);
		seeded = true;
	}
	return(std::uniform_int_distribution<int>(low, high)(engine));
}


/// <summary>
/// Constructs a nameless and unavailable theme control.
/// The control is a blank slate until Fill_In supplies the real settings from the rules
/// database, so it belongs to no side and will not be considered for play.
/// </summary>
ThemeControl::ThemeControl(void) :
	Scenario(0),
	Duration(0),
	Normal(true),
	Repeat(false),
	Available(false),
	Enabled(true),
	Channels(0),
	FailCount(0),
	Owner(-1),
	ExactLength(false)
{
	Name[0] = '\0';
	Fullname[0] = '\0';

}


/// <summary>
/// Fetches this score's settings from the INI database.
/// This routine is used by Init_Themes to flesh out a theme control from the section
/// that bears its name. Any setting the section leaves out keeps the value it had.
/// </summary>
/// <param name="ini">The INI database to fetch the settings from.</param>
/// <returns>bool; Was a section for this score found?</returns>
bool ThemeControl::Fill_In(CCINIClass const & ini)
{
	if (ini.Is_Present(Name)) {
		ini.Get_String(Name, "Name", Fullname, Fullname, sizeof(Fullname));
		Scenario = ini.Get_Int(Name, "Scenario", Scenario);
		Duration = ini.Get_Float(Name, "Length", Duration);
		Normal = ini.Get_Bool(Name, "Normal", Normal);
		Repeat = ini.Get_Bool(Name, "Repeat", Repeat);
		/*
		**	A side must be named. A bare number (such as "0") or "none" means any side may play the
		**	score; passing it to Get_Side would register a bogus side called "0" and restrict the
		**	score to that nonexistent side, which makes every score unplayable in game.
		*/
		char sidename[64];
		if (ini.Get_String(Name, "Side", "", sidename, sizeof(sidename))) {
			bool numeric = sidename[0] != '\0';
			for (char const * p = sidename; *p; p++) {
				if (*p < '0' || *p > '9') numeric = false;
			}
			if (numeric || sidename[0] == '\0' || !strcmpi(sidename, "none")) {
				Owner = -1;
			} else {
				Owner = ini.Get_Side(Name, "Side", (SideType)Owner);
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Builds the theme list from the INI database.
/// This routine is used when the rules are read. A theme that is already known is
/// updated rather than duplicated, so a later rules file may amend the scores that an
/// earlier one declared as well as add scores of its own.
/// </summary>
/// <param name="ini">The INI database to fetch the theme list from.</param>
void ThemeClass::Init_Themes(CCINIClass const & ini)
{
	ThemeControl *ctrl;

	// The original scores keep their original numbers, which maps use, whatever the files number them.
	std::size_t original_count = 0;
	ThemePlan::OriginalScore const * originals = ThemePlan::Original_Scores(original_count);
	for (std::size_t index = 0; index < original_count; index++) {
		if (Find_Exact(originals[index].Name) == THEME_NONE) {
			ctrl = new ThemeControl;
			strcpy(ctrl->Name, originals[index].Name);
			strcpy(ctrl->Fullname, originals[index].Fullname);
			ctrl->Scenario = 1;
			ctrl->Duration = originals[index].Length;
			ctrl->Normal = originals[index].Normal;
			ctrl->Repeat = originals[index].Repeat;
			Themes.Add(ctrl);
		}
	}

	int count = ini.Entry_Count("Themes");
	for (int i = 0; i < count; i++) {
		char name[32];
		if (ini.Get_String("Themes", ini.Get_Entry("Themes", i), "", name, sizeof(name))) {

			ThemeType theme = Find_Exact(name);
			if (theme == THEME_NONE) {
				ctrl = new ThemeControl;
				strcpy(ctrl->Name, name);
				Themes.Add(ctrl);
			} else {
				ctrl = Themes[theme];
			}

			ctrl->Fill_In(ini);
		}
	}

	// Every score follows the player's playlist, also an original one the files do not list.
	for (int theme = THEME_FIRST; theme < Themes.Count(); theme++) {
		Themes[theme]->Enabled = Options.Is_Theme_Enabled(Themes[theme]->Name);
	}
	ListEnded = false;
	RetryActive = false;
	NoneAllowedLogged = false;
}


/// <summary>
/// Finds a score by its whole name, ignoring letter case.
/// Unlike From_Name it never matches part of another score's title.
/// </summary>
ThemeType ThemeClass::Find_Exact(char const * name) const
{
	for (int theme = THEME_FIRST; theme < Themes.Count(); theme++) {
		if (ThemePlan::Same_Name(Themes[theme]->Name, name)) {
			return((ThemeType)theme);
		}
	}
	return(THEME_NONE);
}


/// <summary>
/// Frees the list of theme controls.
/// This routine is used before the rules are read afresh, and on the way out of the
/// game, so that the controls created by Init_Themes do not accumulate.
/// </summary>
void ThemeClass::Free_Themes(void)
{
	while (Themes.Count() > 0) {
		delete Themes[0];
		Themes.Delete_Index(0);
	}
	ShuffleDeck.clear();
	ShuffleIndex = 0;
	ListEnded = false;
	RetryActive = false;
	NoneAllowedLogged = false;
}


/***********************************************************************************************
 * ThemeClass::Scan -- Scans all scores for availability.                                      *
 *                                                                                             *
 *    This routine should be called whenever a score mixfile is registered. It will scan       *
 *    to see if any score is unavailable. If this is the case, then the score will be so       *
 *    flagged in order not to appear on the play list. This condition is likely to occur       *
 *    when expansion mission disks contain a different score mix than the release version.     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/04/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static ma_result Ma_Probe_Read(ma_decoder * decoder, void * buffer_out, size_t bytes_to_read, size_t * bytes_read)
{
	if (bytes_read != nullptr) *bytes_read = 0;
	if (decoder == nullptr || decoder->pUserData == nullptr) return(MA_INVALID_ARGS);
	if (bytes_to_read == 0) return(MA_SUCCESS);
	CCFileClass * file = static_cast<CCFileClass *>(decoder->pUserData);
	int const chunk = (bytes_to_read > static_cast<size_t>(INT_MAX)) ? INT_MAX : static_cast<int>(bytes_to_read);
	int const got = file->Read(buffer_out, chunk);
	if (got < 0) return(MA_ERROR);
	if (bytes_read != nullptr) *bytes_read = static_cast<size_t>(got);
	return(got == 0 ? MA_AT_END : MA_SUCCESS);
}


static ma_result Ma_Probe_Seek(ma_decoder * decoder, ma_int64 byte_offset, ma_seek_origin origin)
{
	if (decoder == nullptr || decoder->pUserData == nullptr) return(MA_INVALID_ARGS);
	CCFileClass * file = static_cast<CCFileClass *>(decoder->pUserData);
	int const size = file->Size();
	if (size < 0) return(MA_ERROR);
	int64_t base = 0;
	if (origin == ma_seek_origin_start) {
		base = 0;
	} else if (origin == ma_seek_origin_current) {
		int const cur = file->Seek(0, SEEK_CUR);
		if (cur < 0) return(MA_ERROR);
		base = static_cast<int64_t>(cur);
	} else if (origin == ma_seek_origin_end) {
		base = static_cast<int64_t>(size);
	} else {
		return(MA_INVALID_ARGS);
	}
	if (byte_offset < -base || byte_offset > static_cast<int64_t>(size) - base) return(MA_BAD_SEEK);
	int const target = static_cast<int>(base + byte_offset);
	int const actual = file->Seek(target, SEEK_SET);
	if (actual != target) return(MA_BAD_SEEK);
	return(MA_SUCCESS);
}


// Push-mode stb_vorbis cannot report stream length via ma_decoder; read the final OggS page granule position.
static ma_uint64 Probe_Ogg_Total_Frames(CCFileClass & file)
{
	int const file_size = file.Size();
	if (file_size < 27) return(0);

	unsigned char bos[27];
	file.Seek(0, SEEK_SET);
	if (file.Read(bos, sizeof(bos)) != sizeof(bos) || std::memcmp(bos, "OggS", 4) != 0 || bos[4] != 0) {
		return(0);
	}

	uint32_t serial = 0;
	std::memcpy(&serial, bos + 14, 4);

	int const tail_len = std::min(file_size, 131072);
	int const tail_start = file_size - tail_len;
	std::vector<unsigned char> tail(static_cast<size_t>(tail_len));
	file.Seek(tail_start, SEEK_SET);
	int const got = file.Read(tail.data(), tail_len);
	if (got < 27) return(0);

	ma_uint64 fallback_granule = 0;
	for (int i = got - 27; i >= 0; --i) {
		if (tail[static_cast<size_t>(i)] != 'O' ||
			tail[static_cast<size_t>(i + 1)] != 'g' ||
			tail[static_cast<size_t>(i + 2)] != 'g' ||
			tail[static_cast<size_t>(i + 3)] != 'S') {
			continue;
		}
		if (tail[static_cast<size_t>(i + 4)] != 0 || (tail[static_cast<size_t>(i + 5)] & ~0x07u) != 0) {
			continue;
		}
		uint32_t page_serial = 0;
		std::memcpy(&page_serial, tail.data() + i + 14, 4);
		if (page_serial != serial) continue;

		int const seg_count = tail[static_cast<size_t>(i + 26)];
		if (i + 27 + seg_count > got) continue;
		int body_len = 0;
		for (int s = 0; s < seg_count; ++s) {
			body_len += tail[static_cast<size_t>(i + 27 + s)];
		}
		if (i + 27 + seg_count + body_len > got) continue;

		int64_t granule = 0;
		std::memcpy(&granule, tail.data() + i + 6, 8);
		if (granule > 0) {
			bool const is_eos = (tail[static_cast<size_t>(i + 5)] & 0x04u) != 0;
			if (is_eos) return(static_cast<ma_uint64>(granule));
			if (fallback_granule == 0) fallback_granule = static_cast<ma_uint64>(granule);
		}
	}
	return(fallback_granule);
}


/// <summary>
/// Reads the playing time of an .OGG, .FLAC, .WAV, or .AUD score from its header, in minutes.
/// Only header and framing metadata are read; the sample payload is never decoded.
/// </summary>
/// <returns>float; The length in minutes, or zero if the file is not a readable score.
/// wav_out is true when the duration is exact (OGG, FLAC, or WAV).</returns>
static float Probe_Audio_Header(char const * fname, int & channels_out, bool & wav_out)
{
	channels_out = 0;
	wav_out = false;
	if (fname == NULL) return(0.0f);
	char const * ext = strrchr(fname, '.');

	CCFileClass file(fname);
	if (!file.Is_Available() || !file.Open()) return(0.0f);

	float minutes = 0.0f;
	if (ext != NULL && stricmp(ext, ".AUD") == 0) {
		unsigned char aud[12];
		if (file.Read(aud, 12) == 12) {
			channels_out = (aud[10] & 1) ? 2 : 1;
			minutes = ThemePlan::Aud_Header_Minutes(aud, sizeof(aud));
		}
		file.Close();
		return(minutes);
	}

	if (ext != NULL && stricmp(ext, ".WAV") == 0) {
		int const fsize = file.Size();
		unsigned char riff[12];
		if (fsize >= 12 && file.Read(riff, 12) == 12 && memcmp(riff, "RIFF", 4) == 0 && memcmp(riff + 8, "WAVE", 4) == 0) {
			unsigned short fmt_tag = 0;
			unsigned int byte_rate = 0;
			int64_t pos = 12;
			unsigned char chunk[8];
			while (pos + 8 <= static_cast<int64_t>(fsize) && file.Read(chunk, 8) == 8) {
				uint32_t size = 0;
				std::memcpy(&size, chunk + 4, 4);
				int64_t const payload_pos = pos + 8;
				int64_t const rem64 = static_cast<int64_t>(fsize) - payload_pos;
				if (memcmp(chunk, "fmt ", 4) == 0 && size >= 16 && static_cast<int64_t>(size) <= rem64) {
					unsigned char fmt[16];
					if (file.Read(fmt, 16) != 16) break;
					unsigned short ch16 = 0;
					std::memcpy(&fmt_tag, fmt + 0, 2);
					std::memcpy(&ch16, fmt + 2, 2);
					std::memcpy(&byte_rate, fmt + 8, 4);
					channels_out = static_cast<int>(ch16);
					int64_t const next_pos = payload_pos + static_cast<int64_t>(size) + static_cast<int64_t>(size & 1u);
					if (next_pos <= pos || next_pos > static_cast<int64_t>(fsize)) break;
					if (file.Seek(static_cast<int>(next_pos), SEEK_SET) != static_cast<int>(next_pos)) break;
					pos = next_pos;
				} else if (memcmp(chunk, "data", 4) == 0) {
					if (fmt_tag == 1 && (channels_out == 1 || channels_out == 2) && byte_rate != 0) {
						int remaining = static_cast<int>(rem64);
						if (remaining < 0) remaining = 0;
						if (size == 0 || size > (unsigned int)remaining) size = (unsigned int)remaining;
						minutes = ((float)size / (float)byte_rate) / 60.0f;
						wav_out = minutes > 0.0f;
					}
					break;
				} else {
					int64_t const next_pos = payload_pos + static_cast<int64_t>(size) + static_cast<int64_t>(size & 1u);
					if (next_pos <= pos || next_pos > static_cast<int64_t>(fsize)) break;
					if (file.Seek(static_cast<int>(next_pos), SEEK_SET) != static_cast<int>(next_pos)) break;
					pos = next_pos;
				}
			}
		}
		if (wav_out) {
			file.Close();
			return(minutes);
		}
		channels_out = 0;
		file.Seek(0, SEEK_SET);
	}

	ma_decoder_config cfg = ma_decoder_config_init(ma_format_s16, 0, 0);
	ma_decoder dec;
	if (ma_decoder_init(Ma_Probe_Read, Ma_Probe_Seek, &file, &cfg, &dec) == MA_SUCCESS) {
		channels_out = static_cast<int>(dec.outputChannels);
		ma_uint32 const rate = dec.outputSampleRate;
		ma_uint64 frames = 0;
		ma_decoder_get_length_in_pcm_frames(&dec, &frames);
		ma_decoder_uninit(&dec);
		if (frames == 0) {
			frames = Probe_Ogg_Total_Frames(file);
		}
		if (frames > 0 && rate > 0) {
			minutes = static_cast<float>(static_cast<double>(frames) / static_cast<double>(rate) / 60.0);
			wav_out = (minutes > 0.0f);
		}
	}
	file.Close();
	return(minutes);
}


void ThemeClass::Scan(void)
{
	// The list is made from the files alone, so that it is there when a missing device comes back.
	if (ScoresPresent && !Debug_Quiet) {
		for (ThemeType theme = THEME_FIRST; theme < Themes.Count(); theme++) {
			char const * fname = Theme_File_Name(theme);
			bool present = (fname != NULL && fname[0] != '\0' && CCFileClass(fname).Is_Available());
			Themes[theme]->Available = present;
			Themes[theme]->FailCount = 0;
			Themes[theme]->Channels = 0;
			if (present) {
				/*
				**	The real length of a WAV score is known from its header, so it need not
				**	rely on the (hand written) Length= value in the INI.
				*/
				int channels = 0;
				bool wav = false;
				float minutes = Probe_Audio_Header(fname, channels, wav);
				Themes[theme]->Channels = channels;
				Themes[theme]->ExactLength = false;
				if (minutes > 0.0f) {
					// An AUD's length places the resume after a loss of focus; the crossfade still waits for a WAV's.
					Themes[theme]->Duration = minutes;
					Themes[theme]->ExactLength = wav;
				}
			} else {
				DebugString("Theme::Scan(%d) - %s has no score file, hidden\n", theme, Themes[theme]->Name);
			}
		}
		if (Score >= THEME_FIRST && (Score >= Themes.Count() || Themes[Score] == NULL || !Themes[Score]->Available)) {
			Score = THEME_NONE;
		}
		if (Pending >= THEME_FIRST && (Pending >= Themes.Count() || Themes[Pending] == NULL || !Themes[Pending]->Available)) {
			Pending = THEME_PICK_ANOTHER;
		}
		if (IsShuffle) {
			Reshuffle_Deck(Score);
		} else {
			ShuffleDeck.clear();
			ShuffleIndex = 0;
		}
		ListEnded = false;
		RetryActive = false;
		NoneAllowedLogged = false;
	}
}


/***********************************************************************************************
 * ThemeClass::Base_Name -- Fetches the base filename for the theme specified.                 *
 *                                                                                             *
 *    This routine is used to retrieve a pointer to the base filename for the theme            *
 *    specified.                                                                               *
 *                                                                                             *
 * INPUT:   theme -- The theme number to convert into a base filename.                         *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the base filename for the theme specified. If the        *
 *          theme number is invalid, then a pointer to "No Theme" is returned instead.         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
char const * ThemeClass::Base_Name(ThemeType theme) const
{
	if ((unsigned)theme < (unsigned)Themes.Count()) {
		return(Themes[theme]->Name);
	}
	return("No theme");
}


/***********************************************************************************************
 * ThemeClass::ThemeClass -- Default constructor for the theme manager class.                  *
 *                                                                                             *
 *    This is the default constructor for the theme class object.                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/16/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ThemeClass::ThemeClass(void) :
	Current(-1),
	Score(THEME_NONE),
	Pending(THEME_NONE),
	Volume(255),
	RepeatMode(THEME_REPEAT_ALL),
	ListEnded(false),
	RetryAt(0),
	RetryActive(false),
	NoneAllowedLogged(false),
	IsShuffle(false),
	IsFade(true),
	PlayStartTick(0),
	Suspended(false),
	SuspendHold(HoldType::NONE),
	LowPowerHold(false),
	SuspendFraction(0.0f),
	SuspendLevel(-1),
	SuspendFadeTicks(0),
	LoopCurrent(false),
	LoopNext(false),
	ShuffleIndex(0),
	Director(),
	IonSavedTheme(THEME_NONE),
	IonSavedFraction(0.0f),
	LastDirectorMs(0),
	DirectorSeed(0x6D2B79F5u)
{
}


/***********************************************************************************************
 * ThemeClass::Full_Name -- Retrieves the full score name.                                     *
 *                                                                                             *
 *    This routine will fetch and return with a pointer to the full name of the theme          *
 *    specified.                                                                               *
 *                                                                                             *
 * INPUT:   theme -- The theme to fetch the full name for.                                     *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the full name for this score. This pointer may point to  *
 *          EMS memory.                                                                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/16/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
char const * ThemeClass::Full_Name(ThemeType theme) const
{
	if ((unsigned)theme < (unsigned)Themes.Count()) {
		return(Themes[theme]->Fullname);
	}
	return(NULL);
}


/***********************************************************************************************
 * ThemeClass::AI -- Process the theme engine and restart songs.                               *
 *                                                                                             *
 *    This is a maintenance function that will restart an appropriate theme if the current one *
 *    has finished. This routine should be called frequently.                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/08/1994 JLB : Created.                                                                 *
 *   01/23/1995 JLB : Picks new song just as it is about to play it.                           *
 *=============================================================================================*/
void ThemeClass::AI(void)
{
	if (Audio_Available() && !Debug_Quiet) {
		/*
		**	The AI only runs while the game has the focus, so a score that was suspended by a
		**	passing loss of focus carries on here from where it was. A held score waits for
		**	whoever held it.
		*/
		if (Suspended && SuspendHold == HoldType::NONE && !LowPowerHold) {
			Resume();
		}
		if (!Suspended && !LowPowerHold && ScoresPresent && Volume > 0) {
			if (Options.IsDynamicMusic && ScenarioActive && GameActive && !Debug_Map && !IonStormClass::Is_Ion_Storm_Active()) {
				unsigned long const now = Theme_Now_Ms();
				float const dt = (LastDirectorMs == 0UL) ? 0.0f : std::clamp((float)(now - LastDirectorMs) / 1000.0f, 0.0f, 1.0f);
				LastDirectorMs = now;
				MusicDirector::Step(Director, dt);
				if (Score >= THEME_FIRST && Score < Themes.Count() && Still_Playing() && !LoopCurrent && RepeatMode != THEME_REPEAT_ONE) {
					MusicDirector::Mood const playing_mood = MusicDirector::Mood_Of_Track(Themes[Score]->Name, Themes[Score]->Fullname);
					if (MusicDirector::Should_Surge_Crossfade(Director, playing_mood, (float)Play_Elapsed_Seconds())) {
						std::vector<MusicDirector::Candidate> cands;
						for (int t = THEME_FIRST; t < Themes.Count(); t++) {
							if (t != Score && Themes[t] != NULL && Is_Allowed((ThemeType)t)) {
								cands.push_back(MusicDirector::Candidate{t, MusicDirector::Mood_Of_Track(Themes[t]->Name, Themes[t]->Fullname)});
							}
						}
						int const next = MusicDirector::Pick_Next(cands, MusicDirector::MOOD_COMBAT, ++DirectorSeed);
						if (next >= THEME_FIRST) {
							MusicDirector::Mark_Surge(Director);
							Queue_Song((ThemeType)next);
						}
					}
				}
			}
		}
		if (!Suspended && !LowPowerHold && ScoresPresent && Volume > 0 && (!Still_Playing() || Crossfade_Due())) {
			if (!Still_Playing() && Score != THEME_NONE && (Pending == THEME_NONE || Pending == THEME_QUIET)) {
				Current = -1;
				Score = THEME_NONE;
			}
			if (Pending != THEME_NONE && Pending != THEME_QUIET && !ScenarioInit
				&& (!RetryActive || ThemePlan::Retry_Elapsed(Theme_Now_Ms(), RetryAt))) {
				RetryActive = false;
				if (Pending > THEME_NONE && !Is_Enabled(Pending)) {
					Pending = THEME_PICK_ANOTHER;
				}
				/*
				**	If the pending song needs to be picked, then pick it now.
				*/
				bool start_pending = true;
				if (Pending == THEME_PICK_ANOTHER) {
					Pending = Next_Song(Score);
					if (Pending == THEME_NONE) {
						start_pending = false;
						if (ListEnded) {
							DebugString("Theme::AI(Next song = %d)\n", Pending);
							if (!Still_Playing()) {
								Current = -1;
								Score = THEME_NONE;
							}
						} else {
							if (!Still_Playing()) {
								Current = -1;
								Score = THEME_NONE;
							}
							Pending = THEME_PICK_ANOTHER;
							if (!NoneAllowedLogged) {
								DebugString("Theme::AI(No song is allowed)\n");
								NoneAllowedLogged = true;
							}
							RetryAt = Theme_Now_Ms() + RETRY_MS;
							RetryActive = true;
						}
					} else {
						NoneAllowedLogged = false;
						DebugString("Theme::AI(Next song = %d)\n", Pending);
					}
				}

				if (start_pending) {
					/*
					**	Start the song playing and then flag it so that a new song will
					**	be picked when this one ends.
					*/
					ThemeType attempt = Pending;
					Play_Song(attempt);

					/*
					**	A score that could not be started (missing or unreadable file) is skipped:
					**	try the following ones, a few at most, rather than going silent.
					*/
					for (int tries = 0; tries < 4 && !Still_Playing() && attempt > THEME_NONE; tries++) {
						attempt = Next_Song(attempt);
						if (attempt <= THEME_NONE || !Themes[attempt]->Available) break;
						Play_Song(attempt);
					}
					if (!Still_Playing()) {
						if (ListEnded) {
							Pending = THEME_NONE;
						} else {
							Pending = THEME_PICK_ANOTHER;
							RetryAt = Theme_Now_Ms() + RETRY_MS;
							RetryActive = true;
						}
					} else if (Pending != Score) {
						Pending = THEME_PICK_ANOTHER;
					}
				}
			}
		}
		Audio.Sound_Callback();
	}
}


void ThemeClass::Reshuffle_Deck(ThemeType last_played)
{
	ShuffleDeck.clear();
	ShuffleIndex = 0;

	for (int t = THEME_FIRST; t < Themes.Count(); t++) {
		if (Themes[t] && Is_Allowed((ThemeType)t)) {
			ShuffleDeck.push_back((ThemeType)t);
		}
	}

	if (ShuffleDeck.empty()) {
		return;
	}

	// Fisher-Yates shuffle using private non-simulation random engine
	for (int i = (int)ShuffleDeck.size() - 1; i > 0; i--) {
		int j = Theme_Random(0, i);
		std::swap(ShuffleDeck[i], ShuffleDeck[j]);
	}

	// Ensure the first song of the new shuffled deck is not the song that was just playing
	if (ShuffleDeck.size() > 1 && ShuffleDeck[0] == last_played) {
		std::swap(ShuffleDeck[0], ShuffleDeck.back());
	}
}


/// <summary>
/// Is it time to start the next score so that it overlaps the end of the current one?
/// Only when fading is on, a next score is waiting, and the playing score's length is known
/// exactly (read from its WAV header); a score whose length is only a hand written guess
/// simply ends and the next one fades in after it, as before.
/// </summary>
bool ThemeClass::Crossfade_Due(void) const
{
	if (!IsFade || Current == -1 || ScenarioInit) return(false);
	if (Pending == THEME_NONE || Pending == THEME_QUIET) return(false);
	if ((unsigned)Score >= (unsigned)Themes.Count()) return(false);
	if (!Themes[Score]->ExactLength || !Still_Playing()) return(false);
	if (Audio.Is_Handle_Fading_Out(Current)) return(false);

	unsigned long length_ms = (unsigned long)(Themes[Score]->Duration * 60000.0f);
	unsigned long overlap_ms = (unsigned long)(THEME_CROSSFADE * 1000 / TIMER_SECOND);
	unsigned long elapsed_ms = Theme_Now_Ms() - PlayStartTick;
	return(elapsed_ms + overlap_ms >= length_ms);
}


void ThemeClass::Set_Shuffle(bool on)
{
	bool const was_ended = ListEnded;
	ListEnded = false;
	RetryActive = false;
	NoneAllowedLogged = false;
	if (was_ended && Score != THEME_NONE && Pending == THEME_NONE) {
		Pending = THEME_PICK_ANOTHER;
	}
	IsShuffle = on;
	if (on) {
		Reshuffle_Deck(Score);
	} else {
		ShuffleDeck.clear();
		ShuffleIndex = 0;
	}
}


void ThemeClass::Set_Enabled(ThemeType theme, bool on)
{
	if ((unsigned)theme < (unsigned)Themes.Count() && Themes[theme]->Enabled != on) {
		Themes[theme]->Enabled = on;
		if (on) {
			bool const was_ended = ListEnded;
			ListEnded = false;
			if (was_ended && Score != THEME_NONE && Pending == THEME_NONE) {
				Pending = THEME_PICK_ANOTHER;
			}
		}
		RetryActive = false;
		NoneAllowedLogged = false;
		if (IsShuffle) {
			Reshuffle_Deck(Score);
		}
	}
}


/***********************************************************************************************
 * ThemeClass::Next_Song -- Calculates the next song number to play.                           *
 *                                                                                             *
 *    use this routine to figure out what song number to play. It examines the option settings *
 *    for repeat and shuffle so that it can return the correct value.                          *
 *                                                                                             *
 * INPUT:   theme -- The origin (last) index. The new value is related to this for all but     *
 *                   the shuffling method of play.                                             *
 *                                                                                             *
 * OUTPUT:  Returns with the song number for the next song to play.                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/16/1995 JLB : Created.                                                                 *
 *   01/19/1995 JLB : Will not play the same song twice when in shuffle mode.                  *
 *=============================================================================================*/
ThemeType ThemeClass::Next_Song(ThemeType theme, bool skip)
{
	int i;

	// A score the game does not hold would repeat forever, and nothing else would be picked.
	// Shuffle overrides a score's own Repeat setting but not repeat one. A skip (the player's
	// Next) ignores both repeat one and the end of the playlist.
	bool stop_at_end = !skip && RepeatMode == THEME_REPEAT_OFF;
	bool again = !skip && (unsigned)theme < (unsigned)Themes.Count()
		&& ThemePlan::Should_Repeat_Track(
			RepeatMode == THEME_REPEAT_ONE,
			LoopCurrent && theme == Score,
			IsShuffle,
			Themes[theme]->Repeat,
			Themes[theme]->Normal);
	if ((unsigned)theme >= (unsigned)Themes.Count() || !Themes[theme]->Available || !Themes[theme]->Enabled || !again) {
		if (Options.IsDynamicMusic && ScenarioActive && GameActive && !Debug_Map && !stop_at_end) {
			std::vector<MusicDirector::Candidate> cands;
			for (int t = THEME_FIRST; t < Themes.Count(); t++) {
				if (t != theme && Themes[t] != NULL && Is_Allowed((ThemeType)t)) {
					cands.push_back(MusicDirector::Candidate{t, MusicDirector::Mood_Of_Track(Themes[t]->Name, Themes[t]->Fullname)});
				}
			}
			int const pick = MusicDirector::Pick_Next(cands, Director.CurrentMood, ++DirectorSeed);
			if (pick >= THEME_FIRST) {
				return((ThemeType)pick);
			}
		}
		if (IsShuffle == true) {

			if (stop_at_end && !ShuffleDeck.empty() && ShuffleIndex >= (int)ShuffleDeck.size()) {
				ShuffleDeck.clear();
				ShuffleIndex = 0;
				ListEnded = true;
				return(THEME_NONE);
			}
			if (ShuffleDeck.empty() || ShuffleIndex >= (int)ShuffleDeck.size()) {
				Reshuffle_Deck(theme);
			}

			if (ShuffleDeck.empty()) {
				return(THEME_NONE);
			}

			// Skip scores that were disabled or dropped from the play list since the deck was shuffled.
			while (ShuffleIndex < (int)ShuffleDeck.size() &&
				!Is_Allowed(ShuffleDeck[ShuffleIndex])) {
				ShuffleIndex++;
			}
			if (ShuffleIndex >= (int)ShuffleDeck.size()) {
				if (stop_at_end) {
					ShuffleDeck.clear();
					ShuffleIndex = 0;
					ListEnded = true;
					return(THEME_NONE);
				}
				Reshuffle_Deck(theme);
				while (ShuffleIndex < (int)ShuffleDeck.size() &&
					!Is_Allowed(ShuffleDeck[ShuffleIndex])) {
					ShuffleIndex++;
				}
				if (ShuffleIndex >= (int)ShuffleDeck.size()) {
					return(THEME_NONE);
				}
			}
			return(ShuffleDeck[ShuffleIndex++]);

		} else {
			i = Themes.Count();
			i++;
			/*
			**	Sequential score playing.
			*/
			do {
				theme = ThemeType(theme + 1);//theme++;
				if (theme >= Themes.Count()) {
					if (stop_at_end) {
						ListEnded = true;
						return(THEME_NONE);
					}
					theme = THEME_FIRST;
				}
				i--;
				if (i == 0) {
					return(THEME_NONE);
				}
			} while (!Is_Allowed(theme));
		}
	}
	return(theme);
}


/***********************************************************************************************
 * ThemeClass::Queue_Song -- Queues the song to the play queue.                                *
 *                                                                                             *
 *    This routine will cause the current song to fade and the specified song to start. This   *
 *    is the normal and friendly method of changing the current song.                          *
 *                                                                                             *
 * INPUT:   theme -- The song to start playing. If -1 is passed in, then just the current song.*
 *                   is faded.                                                                 *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/16/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void ThemeClass::Queue_Song(ThemeType theme)
{
	/*
	**	If there is no score file present, then abort.
	*/
	if (!ScoresPresent) return;

	/*
	**	If there is no sound driver or sounds have been specifically
	**	turned off, then abort.
	*/
	if (!Audio_Available() || Debug_Quiet) return;

	/*
	**	If the current score volumne is set to silent, then there is no need to play the
	**	specified theme.
	*/
	if (Volume == 0) return;

	// A value that is neither a score nor one of the quiet/none/pick codes changes nothing.
	if (theme < THEME_QUIET || theme >= Themes.Count()) return;

	// A score the player took out of the playlist gives way to the next one that is in it.
	if (theme >= THEME_FIRST && !Is_Enabled(theme)) theme = THEME_PICK_ANOTHER;

	/*
	**	Set the pending theme and fade the current song out so the queued track starts.
	*/
	/*
	**	A newly queued score replaces a suspended one (a queue of "quiet" or "none" ends it).
	*/
	if (Suspended) {
		Suspended = false;
		SuspendHold = HoldType::NONE;
		if (theme == THEME_QUIET || theme == THEME_NONE) Score = THEME_NONE;
	}

	Pending = theme;
	RetryActive = false;
	if (theme != THEME_QUIET && theme != THEME_NONE) {
		ListEnded = false;
		NoneAllowedLogged = false;
	}
	DebugString("Theme::QueueSong(%d)\n", theme);
	if (Still_Playing() == true) {
		if (!IsFade) {
			/*
			**	Fading is off, so the current score is cut and the queued one starts right away.
			*/
			Audio.Stop_Sample(Current);
		} else if (theme >= 0 && (unsigned)theme < (unsigned)Themes.Count()) {
			/*
			**	A definite score is queued: start it now so that it crossfades with the old one.
			*/
			Play_Song(theme);
		} else {
			Audio.Fade_Sample(Current, THEME_DELAY);
		}
	}
}


/***********************************************************************************************
 * ThemeClass::Play_Song -- Starts the specified song play NOW.                                *
 *                                                                                             *
 *    This routine is used to start the specified theme playing right now. If there is already *
 *    a theme playing, it is cut short so that this one may start.                             *
 *                                                                                             *
 * INPUT:   theme -- The theme number to start playing.                                        *
 *                                                                                             *
 * OUTPUT:  Returns with the sample play handle.                                               *
 *                                                                                             *
 * WARNINGS:   This cuts off any current song in a abrupt manner. Only use this routine when   *
 *             necessary.                                                                      *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/16/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int ThemeClass::Play_Song(ThemeType theme)
{
	/*
	**	Asking for a score by name replaces whatever was suspended.
	*/
	Suspended = false;
	SuspendHold = HoldType::NONE;
	RetryActive = false;
	ThemeType const storm = From_Name("IONSTORM");
	if (storm == THEME_NONE || theme != storm) {
		Clear_Ion_Storm_Resume();
	}

	if (ScoresPresent && Audio_Available() && !Debug_Quiet) {
		if (Current != -1 && Still_Playing()) {
			if (IsFade) {
				Audio.Fade_Sample(Current, THEME_CROSSFADE);
			} else {
				Audio.Stop_Sample(Current);
			}
			Current = -1;
		} else {
			Stop_Playback(false);
		}
		if (theme != THEME_NONE && theme != THEME_QUIET) {
			if (theme > THEME_NONE && Volume > 0) {
				Audio.StreamLowImpact = true;
				Current = Audio.File_Stream_Sample_Fade_In(Theme_File_Name(theme), Volume, IsFade ? (int)THEME_CROSSFADE : 0, true);
				Audio.StreamLowImpact = false;

				/*
				 * Stopping a score that never started does nothing, so recording one that
				 * failed to start as the current score would silence the game for good.
				 */
				if (Current == -1) {
					DebugString("Theme::PlaySong(%d) - Unavailable\n", theme);
					/*
					**	A score whose file has vanished, or that fails twice in a row, is dropped
					**	from the play list so that it can neither be picked again nor listed.
					*/
					if ((unsigned)theme < (unsigned)Themes.Count()) {
						char const * fname = Theme_File_Name(theme);
						if (++Themes[theme]->FailCount >= 2 || fname == NULL || !CCFileClass(fname).Is_Available()) {
							Themes[theme]->Available = false;
						}
					}
					Score = THEME_NONE;
					Pending = THEME_NONE;
					return(Current);
				}

				Score = theme;
				PlayStartTick = Theme_Now_Ms();
				if ((unsigned)theme < (unsigned)Themes.Count()) Themes[theme]->FailCount = 0;
				ListEnded = false;
				NoneAllowedLogged = false;
				LoopCurrent = LoopNext;
				LoopNext = false;
				bool repeat_this = ThemePlan::Should_Repeat_Track(
					RepeatMode == THEME_REPEAT_ONE,
					LoopCurrent,
					IsShuffle,
					Themes[theme]->Repeat,
					Themes[theme]->Normal);
				DebugString("Theme::PlaySong(%d) - %s\n", Score, repeat_this ? "Repeating" : "Playing");
				if (repeat_this) {
					Pending = theme;
				} else {
					Pending = THEME_PICK_ANOTHER;
				}

				// The score just dealt from the deck leaves it as it is, so that a deck played out is
				// seen as such by Next_Song when repeat is off.
				bool dealt = ShuffleIndex > 0 && ShuffleIndex <= (int)ShuffleDeck.size() && ShuffleDeck[ShuffleIndex - 1] == theme;
				if (IsShuffle && !dealt) {
					if (ShuffleDeck.empty() || ShuffleIndex >= (int)ShuffleDeck.size()) {
						Reshuffle_Deck(theme);
					}
					if (!ShuffleDeck.empty() && ShuffleIndex >= 0 && ShuffleIndex < (int)ShuffleDeck.size()) {
						int found_idx = -1;
						for (int k = ShuffleIndex; k < (int)ShuffleDeck.size(); k++) {
							if (ShuffleDeck[k] == theme) {
								found_idx = k;
								break;
							}
						}
						if (found_idx == -1) {
							for (int k = 0; k < ShuffleIndex; k++) {
								if (ShuffleDeck[k] == theme) {
									found_idx = k;
									break;
								}
							}
						}
						if (found_idx != -1 && ShuffleIndex < (int)ShuffleDeck.size()) {
							std::swap(ShuffleDeck[ShuffleIndex], ShuffleDeck[found_idx]);
							ShuffleIndex++;
						}
					}
				}
			} else {
				Pending = theme;
			}
		} else {
			// Asked for silence, as a menu with all its scores out of the playlist does: the score
			// that was lined up to follow the stopped one must not start.
			Score = THEME_NONE;
			Pending = THEME_NONE;
		}
	}
	return(Current);
}


/***********************************************************************************************
 * ThemeClass::Theme_File_Name -- Constructs a filename for the specified theme.               *
 *                                                                                             *
 *    This routine will construct (into a static buffer) a filename that matches the theme     *
 *    number specified. This constructed filename is returned as a pointer. The filename will  *
 *    remain valid until the next call to this routine.                                        *
 *                                                                                             *
 * INPUT:   theme -- The theme number to convert to a filename.                                *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the constructed filename for the specified theme number. *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/16/1995 JLB : Created.                                                                 *
 *   05/09/1995 JLB : Theme variation support.                                                 *
 *=============================================================================================*/
char const * ThemeClass::Theme_File_Name(ThemeType theme)
{
	static char name[_MAX_FNAME+_MAX_EXT];

	if ((unsigned)theme < (unsigned)Themes.Count()) {
		static char const * const candidates[][2] = {
			{ "Music\\", ".OGG" },
			{ "",        ".OGG" },
			{ "Music\\", ".FLAC" },
			{ "",        ".FLAC" },
			{ "Music\\", ".WAV" },
			{ "",        ".WAV" },
			{ "Music\\", ".AUD" },
		};
		for (auto const & cand : candidates) {
			snprintf(name, sizeof(name), "%s%s%s", cand[0], Themes[theme]->Name, cand[1]);
			if (CCFileClass(name).Is_Available()) {
				return((char const *)(&name[0]));
			}
		}
		_makepath(name, NULL, NULL, Themes[theme]->Name, ".AUD");
		return((char const *)(&name[0]));
	}

	return("");
}


/***********************************************************************************************
 * ThemeClass::Track_Length -- Calculates the length of the song (in seconds).                 *
 *                                                                                             *
 *    Use this routine to calculate the length of the song. The length is determined by        *
 *    reading the header of the song and dividing the sample rate into the sample length.      *
 *                                                                                             *
 * INPUT:   theme -- The song number to examine to find its length.                            *
 *                                                                                             *
 * OUTPUT:  Returns with the length of the specified theme. This length is in the form of      *
 *          seconds.                                                                           *
 *                                                                                             *
 * WARNINGS:   This routine goes to disk to fetch this information. Don't call frivolously.    *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/16/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int ThemeClass::Track_Length(ThemeType theme) const
{
	if ((unsigned)theme < (unsigned)Themes.Count()) {
		return((int)(Themes[theme]->Duration * 60.0f + 0.5f));
	}
	return(0);
}


int ThemeClass::Play_Elapsed_Seconds(void) const
{
	if (Is_Player_Paused()) return((int)(SuspendFraction * Track_Length(Score)));
	if (Current == -1 || !Still_Playing() || (unsigned)Score >= (unsigned)Themes.Count()) return(0);
	int total = Track_Length(Score);
	int elapsed = (int)((Theme_Now_Ms() - PlayStartTick) / 1000UL);
	if (total > 0 && elapsed > total) elapsed = total;
	return(elapsed);
}


float ThemeClass::Play_Progress(void) const
{
	if (Is_Player_Paused()) return(SuspendFraction);
	if (Current == -1 || !Still_Playing() || (unsigned)Score >= (unsigned)Themes.Count()) return(0.0f);
	float length_ms = Themes[Score]->Duration * 60000.0f;
	if (length_ms <= 0.0f) return(0.0f);
	float p = (float)(Theme_Now_Ms() - PlayStartTick) / length_ms;
	return(p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p));
}


bool ThemeClass::Seek_Fraction(float fraction)
{
	if (!ScoresPresent || !Audio_Available() || Debug_Quiet) return(false);
	if (Score == THEME_NONE || Score == THEME_QUIET || !Is_Available(Score) || Volume <= 0) return(false);
	fraction = fraction < 0.0f ? 0.0f : (fraction > 0.995f ? 0.995f : fraction);
	if (Suspended) {
		if (!Is_Player_Paused()) return(false);
		SuspendFraction = fraction;
		return(true);
	}

	if (Current != -1) {
		Audio.Stop_Sample(Current);
		Current = -1;
	}

	Audio.StreamLowImpact = true;
	Current = Audio.File_Stream_Sample_Vol(Theme_File_Name(Score), Volume, true, fraction);
	Audio.StreamLowImpact = false;

	if (Current == -1) {
		Score = THEME_NONE;
		Pending = THEME_NONE;
		return(false);
	}

	float length_ms = Themes[Score]->Duration * 60000.0f;
	DWORD offset_ms = (length_ms > 0.0f) ? (DWORD)(fraction * length_ms) : 0;
	PlayStartTick = Theme_Now_Ms() - offset_ms;
	return(true);
}


/***********************************************************************************************
 * ThemeClass::Stop -- Stops the current theme from playing.                                   *
 *                                                                                             *
 *    Use this routine to stop the current theme. After this routine is called, no more music  *
 *    will play until the Start() function is called.                                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/08/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void ThemeClass::Stop_Playback(bool fade)
{
	/*
	**	An explicit stop ends a suspended score for good; it must not come back on resume.
	*/
	LowPowerHold = false;
	MusicDirector::Reset(Director);
	LastDirectorMs = 0;
	if (Suspended) {
		Suspended = false;
		SuspendHold = HoldType::NONE;
	}
	// Also without a device: a handle kept here would bring the stopped score back with it.
	if (Current != -1) {

		if (fade && IsFade && Still_Playing() == true) {
			DebugString("Theme::Stop(%d) - Fading\n", Score);
			Audio.Fade_Sample(Current, THEME_DELAY);
		} else {
			DebugString("Theme::Stop(%d)\n", Score);
			Audio.Stop_Sample(Current);
		}
		Current = -1;
	}
	Score = THEME_NONE;
	Pending = THEME_NONE;
}


void ThemeClass::Stop(bool fade)
{
	ListEnded = false;
	RetryActive = false;
	NoneAllowedLogged = false;
	Clear_Ion_Storm_Resume();
	Stop_Playback(fade);
}


/// <summary>
/// Suspends the score that is currently playing.
/// Unlike Stop(), this routine remembers the score and how far into it the music had got,
/// and leaves the score and the next-score choice exactly as they were. Resume() then picks
/// the same score up from the same spot; the music is never restarted or swapped.
/// Suspending a score that is already suspended changes nothing, so a focus loss that is
/// reported twice cannot lose the score.
/// </summary>
/// <param name="hold">If true the AI will not resume the score by itself; only an explicit
/// Resume(true) does. Dialogs that need the music silent use this.</param>
void ThemeClass::Suspend(bool hold)
{
	if (Suspended) {
		if (hold && SuspendHold == HoldType::NONE) SuspendHold = HoldType::DIALOG;
		return;
	}
	if (ScoresPresent && Audio_Available() && !Debug_Quiet && Current != -1 && Still_Playing()) {
		if (Suspend_Current("")) SuspendHold = hold ? HoldType::DIALOG : HoldType::NONE;
	}
}


void ThemeClass::Toggle_Player_Pause(void)
{
	if (LowPowerHold || Volume <= 0 || !Audio_Available() || Debug_Quiet) return;
	if (Is_Player_Paused()) {
		SuspendHold = HoldType::NONE;
		Resume();
	} else if (!Suspended) {
		Suspend();
		if (Suspended) SuspendHold = HoldType::PLAYER;
	}
}


/// <summary>
/// Stops the playing score and remembers where it was and how loud, for Resume. A score that was
/// fading out is let go instead (the score or the silence that was replacing it follows when the
/// music comes back) and false is returned.
/// </summary>
bool ThemeClass::Suspend_Current(char const * why)
{
	int level = 0;
	int ticks = 0;
	bool const fading_in = Audio.Fade_In_Remaining(Current, level, ticks);
	ThemePlan::SuspendedFade const fade = ThemePlan::Suspend_Fade(Audio.Is_Handle_Fading_Out(Current), fading_in, level, ticks, Volume);
	float const progress = Play_Progress();
	Audio.Stop_Sample(Current);
	Current = -1;
	if (fade.Drop) {
		DebugString("Theme::Suspend(%s%d) while fading out: not resumed\n", why, Score);
		return(false);
	}
	SuspendFraction = progress;
	SuspendLevel = (fade.FadeTicks > 0) ? fade.Level : -1;
	SuspendFadeTicks = fade.FadeTicks;
	DebugString("Theme::Suspend(%s%d) at %d%%%s\n", why, Score, (int)(SuspendFraction * 100.0f), fade.FadeTicks > 0 ? ", fading in" : "");
	Suspended = true;
	return(true);
}


/// <summary>
/// Carries on with a suspended score from the point it had reached.
/// Does nothing if no score is suspended, or if the suspension is a hold and the caller
/// did not force the resume. Should the score fail to restart, the game falls back to the
/// usual logic for picking music when none is playing.
/// </summary>
/// <param name="force">Resume even a dialog hold? Only the player can release a manual pause.</param>
void ThemeClass::Resume(bool force)
{
	if (!Suspended || Is_Player_Paused() || (SuspendHold == HoldType::DIALOG && !force)) return;
	if (LowPowerHold) {
		if (force) SuspendHold = HoldType::NONE;
		return;
	}
	Suspended = false;
	SuspendHold = HoldType::NONE;

	if (!ScoresPresent || !Audio_Available() || Debug_Quiet || Volume <= 0) return;
	if ((unsigned)Score >= (unsigned)Themes.Count()) return;

	Audio.Start_Primary_Sound_Buffer(false);

	float fraction = SuspendFraction < 0.0f ? 0.0f : (SuspendFraction > 0.995f ? 0.995f : SuspendFraction);
	int const level = (SuspendLevel >= 0 && SuspendFadeTicks > 0) ? std::min(SuspendLevel, Volume) : Volume;
	Audio.StreamLowImpact = true;
	Current = Audio.File_Stream_Sample_Vol(Theme_File_Name(Score), level, true, fraction);
	if (Current == -1 && fraction > 0.0f) {
		fraction = 0.0f;
		Current = Audio.File_Stream_Sample_Vol(Theme_File_Name(Score), level, true);
	}
	Audio.StreamLowImpact = false;
	if (Current != -1 && level < Volume) {
		Audio.Fade_In_Sample(Current, Volume, SuspendFadeTicks);
	}
	SuspendLevel = -1;
	SuspendFadeTicks = 0;

	if (Current == -1) {
		DebugString("Theme::Resume(%d) - Unavailable\n", Score);
		Score = THEME_NONE;
		return;
	}

	DebugString("Theme::Resume(%d) at %d%%\n", Score, (int)(fraction * 100.0f));
	float length_ms = Themes[Score]->Duration * 60000.0f;
	PlayStartTick = Theme_Now_Ms() - (unsigned long)(length_ms > 0.0f ? fraction * length_ms : 0.0f);
}


/***********************************************************************************************
 * ThemeClass::Still_Playing -- Determines if music is still playing.                          *
 *                                                                                             *
 *    Use this routine to determine if music is still playing.                                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Is the music still audible?                                                  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/20/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool ThemeClass::Still_Playing(void) const
{
	if (ScoresPresent && Audio_Available() && Volume > 0 && Current != -1 && !Debug_Quiet) {
		return(Audio.Sample_Status(Current));
	}
	return(false);
}


/***********************************************************************************************
 * ThemeClass::Is_Allowed -- Checks to see if the specified theme is legal.                    *
 *                                                                                             *
 *    Use this routine to determine if a theme is allowed to be played. A theme is not allowed *
 *    if the scenario is too early for that score, or the score only is allowed in special     *
 *    cases.                                                                                   *
 *                                                                                             *
 * INPUT:   index -- The score the check to see if it is allowed to play.                      *
 *                                                                                             *
 * OUTPUT:  Is the specified score allowed to play in the normal score playlist?               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/09/1995 JLB : Created.                                                                 *
 *   07/04/1996 JLB : Handles alternate playlist checking.                                     *
 *=============================================================================================*/
bool ThemeClass::Is_Allowed(ThemeType index) const
{
	if (index == THEME_QUIET || index == THEME_PICK_ANOTHER) return(true);

	if ((unsigned)index >= (unsigned)Themes.Count()) return(false);

	/*
	**	If the theme is not present, then it certainly isn't allowed.
	*/
	if (!Themes[index]->Available) return(false);

	/*
	**	If the player excluded this theme from their playlist, skip it.
	*/
	if (!Themes[index]->Enabled) return(false);

	/*
	**	Only normal themes (playable during battle) are considered allowed.
	*/
	if (!Themes[index]->Normal) return(false);

	/*
	**	If the theme is not allowed to be played by the player's house, then don't allow
	**	it. If the player's house hasn't yet been determined, then presume this test
	**	passes.
	*/
	if (PlayerPtr != NULL && Themes[index]->Owner != -1 && PlayerPtr->Class->Side != Themes[index]->Owner) return(false);

	/*
	**	If the scenario doesn't allow this theme yet, then return the failure flag. The
	**	scenario check only makes sense for solo play.
	*/
	if (Session.Type == GAME_NORMAL && Scen->Scenario < Themes[index]->Scenario) return(false);

	/*
	**	Since all tests passed, return with the "is allowed" flag.
	*/
	return(true);
}


/***********************************************************************************************
 * ThemeClass::From_Name -- Determines theme number from specified name.                       *
 *                                                                                             *
 *    Use this routine to convert a name (either the base filename of the theme, or a partial  *
 *    substring of the full name) into the matching ThemeType value. Typical use of this is    *
 *    when parsing the INI file for theme control values.                                      *
 *                                                                                             *
 * INPUT:   name  -- Pointer to base filename of theme or a partial substring of the full      *
 *                   theme name.                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the matching theme number. If no match could be found, then           *
 *          THEME_NONE is returned.                                                            *
 *                                                                                             *
 * WARNINGS:   If a filename is specified the comparison is case insensitive. When scanning    *
 *             the full theme name, the comparison is case sensitive.                          *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ThemeType ThemeClass::From_Name(char const * name) const
{
	if (name && strlen(name) > 0) {
		/*
		**	First search for an exact name match with the filename
		**	of the theme. This is guaranteed to be unique.
		*/
		ThemeType theme;
		for (theme = THEME_FIRST; theme < Themes.Count(); theme = ThemeType(theme + 1)) {
			if (stricmp(Themes[theme]->Name, name) == 0) {
				return(theme);
			}
		}

		/*
		**	If the filename scan failed to find a match, then scan for
		**	a substring within the full name of the score. This might
		**	yield a match, but is not guaranteed to be unique.
		*/
		for (theme = THEME_FIRST; theme < Themes.Count(); theme = ThemeType(theme + 1)) {
			char const * fullname = Themes[theme]->Fullname;
			size_t const length = strlen(name);
			for (; *fullname != '\0'; fullname++) {
				if (strnicmp(fullname, name, length) == 0) {
					return(theme);
				}
			}
		}
	}

	return(THEME_NONE);
}


/// <summary>
/// Fetches a score the game starts on its own, such as a menu's or the score screen's.
/// The playlist page lists these too, so one the player switched off there does not play.
/// </summary>
/// <returns>Returns with the score, or THEME_NONE if the game does not have it, its file is
/// missing or the player took it out of the playlist.</returns>
ThemeType ThemeClass::Playlist_Theme(char const * name) const
{
	ThemeType const theme = From_Name(name);
	return(Is_Available(theme) && Is_Enabled(theme) ? theme : THEME_NONE);
}


/// <summary>
/// Sets the volume that the music is played at.
/// This routine is used by the options screen. Any score that happens to be playing has
/// its volume adjusted right away rather than waiting for the next track to start.
/// </summary>
/// <param name="volume">The volume to play the music at. Anything louder than maximum
/// volume is quietly clipped.</param>
void ThemeClass::Set_Volume(int volume)
{
	Volume = std::min(volume, 255);

	if (Current != -1) {
		Audio.Set_Handle_Volume(Current, Volume);
	}
}


static ThemePlan::MissionSongState Mission_Song_State(ThemeClass const & theme_class, ThemeType theme, bool playing)
{
	ThemePlan::MissionSongState state;
	state.SinglePlayer = Session.Type == GAME_NORMAL;
	state.Audible = ScoresPresent && Audio_Available() && !Debug_Quiet;
	state.Known = theme >= THEME_FIRST && theme < theme_class.Max_Themes();
	state.Available = theme_class.Is_Available(theme);
	state.InPlaylist = theme_class.Is_Enabled(theme);
	state.Playing = playing;
	return(state);
}


/// <summary>
/// Says whether a single-player mission may start the score, as its own song.
/// A score the player removed from the playlist, music turned off, or a missing score file all
/// answer false, so nothing is forced on the player.
/// </summary>
bool ThemeClass::Can_Force_Mission_Song(ThemeType theme) const
{
	ThemePlan::MissionSongState state = Mission_Song_State(*this, theme, false);
	return(state.Audible && Volume > 0 && ThemePlan::Choose_Mission_Song(state) == ThemePlan::MISSION_SONG_START);
}


/// <summary>
/// Plays the score a trigger or team script asks for.
/// Outside single-player games this is Queue_Song. In a single-player mission the score starts
/// at once unless it is already playing (then it is left alone) or the player's settings rule it
/// out (then nothing changes); the playlist continues after it either way.
/// </summary>
/// <returns>bool; Is the score playing or queued as a result?</returns>
bool ThemeClass::Request_Mission_Song(ThemeType theme)
{
	// The quiet, none and pick codes are not scores; they act as they always did.
	if (theme < THEME_FIRST) {
		Queue_Song(theme);
		return(true);
	}
	bool playing = (Score == theme && (Suspended || Still_Playing()));
	ThemePlan::MissionSongState state = Mission_Song_State(*this, theme, playing);
	state.Audible = state.Audible && Volume > 0;
	switch (ThemePlan::Choose_Mission_Song(state)) {
		case ThemePlan::MISSION_SONG_LEGACY:
			Queue_Song(theme);
			return(true);

		case ThemePlan::MISSION_SONG_START:
			Queue_Song(theme);
			return(true);

		case ThemePlan::MISSION_SONG_KEEP:
			return(true);

		default:
			break;
	}
	return(false);
}


/// <summary>
/// Starts a single-player mission's music: its own song first when it names one the player's
/// settings allow, then the playlist. A song already playing, such as the one the briefing
/// opened with, is neither restarted nor faded.
/// </summary>
void ThemeClass::Begin_Mission_Music(ThemeType start)
{
	MusicDirector::Reset(Director);
	LastDirectorMs = 0;
	Clear_Ion_Storm_Resume();
	RetryActive = false;
	NoneAllowedLogged = false;
	if (start != THEME_NONE && Request_Mission_Song(start)) {
		return;
	}
	if (!Suspended && (Pending == THEME_NONE || Pending == THEME_QUIET)) {
		Pending = THEME_PICK_ANOTHER;
		ListEnded = false;
	}
}


/// <summary>
/// Plays a front-end screen's score and plays it again each time it ends. Asking again while it
/// plays does nothing. A score the game does not have, or that the player took out of the
/// playlist, leaves the current music alone.
/// </summary>
void ThemeClass::Play_Screen_Song(ThemeType theme)
{
	LowPowerHold = false;
	if (!Is_Enabled(theme)) {
		return;
	}
	if (Score == theme && LoopCurrent && (Suspended || Still_Playing())) {
		return;
	}
	LoopNext = true;
	Play_Song(theme);
	LoopNext = false;
}


void ThemeClass::Set_Low_Power_Hold(bool on)
{
	if (on) {
		LowPowerHold = true;
		if (!Suspended && ScoresPresent && Audio_Available() && !Debug_Quiet && Current != -1 && Still_Playing()) {
			Suspend_Current("low power, ");
		}
	} else {
		Clear_Low_Power_Hold();
	}
}


void ThemeClass::Clear_Low_Power_Hold(void)
{
	LowPowerHold = false;
	if (Suspended && SuspendHold == HoldType::NONE) {
		Resume(false);
	}
}


void ThemeClass::Note_Combat_Event(float weight)
{
	if (Options.IsDynamicMusic && ScenarioActive && GameActive && !Debug_Map) {
		MusicDirector::Note_Event(Director, weight);
	}
}


void ThemeClass::Clear_Ion_Storm_Resume(void)
{
	IonSavedTheme = THEME_NONE;
	IonSavedFraction = 0.0f;
}


void ThemeClass::Reset_Playlist_State(void)
{
	bool const was_ended = ListEnded;
	ListEnded = false;
	RetryActive = false;
	NoneAllowedLogged = false;
	Clear_Ion_Storm_Resume();
	if (Score == THEME_NONE && Pending == THEME_PICK_ANOTHER) {
		Pending = THEME_NONE;
	} else if (was_ended && Score != THEME_NONE && Pending == THEME_NONE) {
		Pending = THEME_PICK_ANOTHER;
	}
}


void ThemeClass::Stop_Ion_Storm(bool keep_resume)
{
	ListEnded = false;
	RetryActive = false;
	NoneAllowedLogged = false;
	if (!keep_resume) {
		Clear_Ion_Storm_Resume();
	}
	Stop_Playback(false);
}


void ThemeClass::Suspend_For_Ion_Storm(void)
{
	Clear_Ion_Storm_Resume();
	// With the storm's own score out of the playlist the music carries on through the storm.
	if (Playlist_Theme("IONSTORM") == THEME_NONE) {
		return;
	}
	if (Current != -1 && Still_Playing() && Score >= THEME_FIRST && Score < Themes.Count()) {
		ThemeType const saved = Score;
		float const frac = Play_Progress();
		Stop_Playback(true);
		IonSavedTheme = saved;
		IonSavedFraction = frac;
	}
}


void ThemeClass::Resume_From_Ion_Storm(ThemeType fallback)
{
	ThemeType const saved = IonSavedTheme;
	float const frac = std::clamp(IonSavedFraction, 0.0f, 0.99f);
	Clear_Ion_Storm_Resume();
	if (saved >= THEME_FIRST && saved < Themes.Count() && Is_Available(saved) && Is_Enabled(saved)
			&& ScoresPresent && Audio_Available() && !Debug_Quiet && Volume > 0) {
		Stop_Playback(false);
		Audio.StreamLowImpact = true;
		float started_frac = frac;
		Current = Audio.File_Stream_Sample_Vol(Theme_File_Name(saved), IsFade ? 1 : Volume, true, started_frac);
		if (Current == -1 && started_frac > 0.0f) {
			started_frac = 0.0f;
			Current = Audio.File_Stream_Sample_Vol(Theme_File_Name(saved), IsFade ? 1 : Volume, true);
		}
		Audio.StreamLowImpact = false;
		if (Current != -1) {
			if (IsFade) {
				Audio.Fade_In_Sample(Current, Volume, THEME_CROSSFADE);
			}
			Score = saved;
			ListEnded = false;
			RetryActive = false;
			NoneAllowedLogged = false;
			LoopCurrent = false;
			bool const repeat_this = ThemePlan::Should_Repeat_Track(
				RepeatMode == THEME_REPEAT_ONE,
				LoopCurrent,
				IsShuffle,
				Themes[saved]->Repeat,
				Themes[saved]->Normal);
			Pending = repeat_this ? saved : THEME_PICK_ANOTHER;
			float const length_ms = Themes[saved]->Duration * 60000.0f;
			PlayStartTick = Theme_Now_Ms() - (unsigned long)(length_ms > 0.0f ? started_frac * length_ms : 0.0f);
			return;
		}
	}
	if (fallback != THEME_NONE && fallback != THEME_QUIET) {
		Queue_Song(fallback);
	}
}


/// <summary>Records the file each theme would play from (audiolog.h).</summary>
void ThemeClass::Log_Requests(void)
{
	for (int index = 0; index < Themes.Count(); index++) {
		Audio_Log_Request("music", Theme_File_Name((ThemeType)index));
	}
}
