/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "accessoptions.h"
#include "clockface.h"

#include "ini.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>


AccessOptionsType AccessOptions;


namespace {

char const SECTION[] = "Accessibility";

bool Same(std::string const & text, char const * word)
{
	return(_stricmp(text.c_str(), word) == 0);
}

}


/// <summary>
/// Reads the settings from [Accessibility]. A key that is missing keeps its code default; the two
/// HUD settings that older builds read from [Options] fall back to those keys.
/// </summary>
void AccessOptionsType::Load(INIClass const & ini)
{
	std::string text = ini.Get_String(SECTION, "ReduceFlashes", "Full");
	ReduceFlashes = Same(text, "Reduced") ? ACCESS_FLASHES_REDUCED : ACCESS_FLASHES_FULL;
	ScreenShake = ini.Get_Bool(SECTION, "ScreenShake", false);
	text = ini.Get_String(SECTION, "MenuStatic", "Full");
	MenuStaticReduced = Same(text, "Reduced");

	text = ini.Get_String(SECTION, "HealthBars", "Default");
	HealthBars = Same(text, "All") ? ACCESS_BARS_ALL : (Same(text, "Damaged") ? ACCESS_BARS_DAMAGED : ACCESS_BARS_DEFAULT);

	// HUD colours (queue/w2/hudrefresh-2530-r2.md H4): Side by default, House for the house-colour accent. Older builds
	// wrote HudColour=House whether or not it was chosen, so that key cannot tell a choice and is not read.
	text = ini.Get_String(SECTION, "HudColours", "Side");
	HudHouseColour = Same(text, "House");

	bool const legacy_keys = ini.Get_Bool("Options", "HudGridKeys", true);
	HudGridKeys = ini.Get_Bool(SECTION, "HudGridKeys", legacy_keys);
	text = ini.Get_String(SECTION, "HudClock", "Match");
	HudClock = Same(text, "GameClock") ? ClockFace::MODE_TIME_OF_DAY : ClockFace::MODE_MATCH;
	HouseLogos = ini.Get_Bool(SECTION, "HouseLogos", true);
	int const popup_percent = ini.Get_Int(SECTION, "HudPopupBackground", 75);
	HudPopupBackground = std::clamp(popup_percent, 0, 100);

	CutsceneCaptions = ini.Get_Bool(SECTION, "CutsceneCaptions", true);
	AnnouncerCaptions = ini.Get_Bool(SECTION, "AnnouncerCaptions", false);
	text = ini.Get_String(SECTION, "CaptionSize", "Medium");
	CaptionSize = ACCESS_CAPTION_MEDIUM;
	if (Same(text, "Small")) {
		CaptionSize = ACCESS_CAPTION_SMALL;
	} else if (Same(text, "Large")) {
		CaptionSize = ACCESS_CAPTION_LARGE;
	} else if (Same(text, "XLarge")) {
		CaptionSize = ACCESS_CAPTION_XLARGE;
	}
	int const percent = ini.Get_Int(SECTION, "CaptionBackground", 50);
	CaptionBackground = std::clamp((percent + 12) / 25 * 25, 0, 100);
	text = ini.Get_String(SECTION, "CaptionSpeakers", "NamesColour");
	CaptionSpeakers = Same(text, "Off") ? ACCESS_SPEAKERS_OFF : (Same(text, "Names") ? ACCESS_SPEAKERS_NAMES : ACCESS_SPEAKERS_NAMES_COLOUR);

	// The language names a folder, so only letters, digits and a hyphen are taken.
	text = ini.Get_String(SECTION, "CaptionLanguage", "en");
	std::string language;
	for (char letter : text) {
		if (std::isalnum((unsigned char)letter) || letter == '-') {
			language += letter;
		}
	}
	if (language.empty() || language.size() >= sizeof(CaptionLanguage)) {
		language = "en";
	}
	std::strcpy(CaptionLanguage, language.c_str());

	ChatSpeech = ini.Get_Bool(SECTION, "ChatSpeech", false);
	text = ini.Get_String(SECTION, "ChatSpeechFrom", "Everyone");
	ChatSpeechFrom = Same(text, "Private") ? ACCESS_CHAT_FROM_PRIVATE : (Same(text, "Allies") ? ACCESS_CHAT_FROM_ALLIES : ACCESS_CHAT_FROM_EVERYONE);
	text = ini.Get_String(SECTION, "ChatEngine", "Automatic");
	ChatEngine = Same(text, "Piper") ? ACCESS_CHAT_ENGINE_PIPER : (Same(text, "Windows") ? ACCESS_CHAT_ENGINE_WINDOWS : ACCESS_CHAT_ENGINE_AUTOMATIC);
	text = ini.Get_String(SECTION, "ChatVoice", "");
	std::snprintf(ChatVoice, sizeof(ChatVoice), "%s", text.c_str());
	text = ini.Get_String(SECTION, "ChatVoiceLanguages", "Game");
	ChatVoiceAllLanguages = Same(text, "All");
	ChatSpeechPitch = std::clamp(ini.Get_Int(SECTION, "ChatSpeechPitch", 0), -10, 10);
	ChatSpeechRate = std::clamp(ini.Get_Int(SECTION, "ChatSpeechRate", 0), -10, 10);
	ChatSpeechVolume = std::clamp(ini.Get_Int(SECTION, "ChatSpeechVolume", 80), 0, 100);
	ChatSpeechOwn = ini.Get_Bool(SECTION, "ChatSpeechOwn", false);
	ChatSpeechNames = ini.Get_Bool(SECTION, "ChatSpeechNames", true);
}


void AccessOptionsType::Save(INIClass & ini) const
{
	ini.Put_String(SECTION, "ReduceFlashes", ReduceFlashes == ACCESS_FLASHES_REDUCED ? "Reduced" : "Full");
	ini.Put_Bool(SECTION, "ScreenShake", ScreenShake);
	ini.Put_String(SECTION, "MenuStatic", MenuStaticReduced ? "Reduced" : "Full");
	char const * bars = "Default";
	if (HealthBars == ACCESS_BARS_ALL) {
		bars = "All";
	} else if (HealthBars == ACCESS_BARS_DAMAGED) {
		bars = "Damaged";
	}
	ini.Put_String(SECTION, "HealthBars", bars);
	ini.Put_String(SECTION, "HudColours", HudHouseColour ? "House" : "Side");
	ini.Put_Bool(SECTION, "HudGridKeys", HudGridKeys);
	ini.Put_String(SECTION, "HudClock", ClockFace::Clamp(HudClock) == ClockFace::MODE_TIME_OF_DAY ? "GameClock" : "Match");
	ini.Put_Bool(SECTION, "HouseLogos", HouseLogos);
	ini.Put_Int(SECTION, "HudPopupBackground", HudPopupBackground);

	static char const * const sizes[] = {"Small", "Medium", "Large", "XLarge"};
	ini.Put_Bool(SECTION, "CutsceneCaptions", CutsceneCaptions);
	ini.Put_Bool(SECTION, "AnnouncerCaptions", AnnouncerCaptions);
	ini.Put_String(SECTION, "CaptionSize", sizes[std::clamp(CaptionSize, 0, 3)]);
	ini.Put_Int(SECTION, "CaptionBackground", CaptionBackground);
	ini.Put_String(SECTION, "CaptionSpeakers", CaptionSpeakers == ACCESS_SPEAKERS_OFF ? "Off" : (CaptionSpeakers == ACCESS_SPEAKERS_NAMES ? "Names" : "NamesColour"));
	ini.Put_String(SECTION, "CaptionLanguage", CaptionLanguage);

	static char const * const from[] = {"Everyone", "Allies", "Private"};
	ini.Put_Bool(SECTION, "ChatSpeech", ChatSpeech);
	ini.Put_String(SECTION, "ChatSpeechFrom", from[std::clamp(ChatSpeechFrom, 0, 2)]);
	static char const * const engines[] = {"Automatic", "Piper", "Windows"};
	ini.Put_String(SECTION, "ChatEngine", engines[std::clamp(ChatEngine, 0, 2)]);
	ini.Put_String(SECTION, "ChatVoice", ChatVoice);
	ini.Put_String(SECTION, "ChatVoiceLanguages", ChatVoiceAllLanguages ? "All" : "Game");
	ini.Put_Int(SECTION, "ChatSpeechPitch", ChatSpeechPitch);
	ini.Put_Int(SECTION, "ChatSpeechRate", ChatSpeechRate);
	ini.Put_Int(SECTION, "ChatSpeechVolume", ChatSpeechVolume);
	ini.Put_Bool(SECTION, "ChatSpeechOwn", ChatSpeechOwn);
	ini.Put_Bool(SECTION, "ChatSpeechNames", ChatSpeechNames);
}
