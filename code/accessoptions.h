/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <type_traits>

class INIClass;

enum AccessFlashesType {
	ACCESS_FLASHES_FULL,		// Lightning flashes as they have always been drawn.
	ACCESS_FLASHES_REDUCED		// Half the brightness, a slower rise and a longer fade.
};

enum AccessHealthBarsType {
	ACCESS_BARS_DEFAULT,		// Selected or hovered objects, wounded infantry, and the Interface page's damaged-unit bars.
	ACCESS_BARS_DAMAGED,		// Also every wounded own or allied unit, aircraft and building, whatever the Interface page says.
	ACCESS_BARS_ALL				// Every object that is visible to this player, enemies and full health included.
};

enum AccessCaptionSizeType {
	ACCESS_CAPTION_SMALL,		// Each size is a share of the screen height, so it holds at every resolution.
	ACCESS_CAPTION_MEDIUM,
	ACCESS_CAPTION_LARGE,
	ACCESS_CAPTION_XLARGE
};

enum AccessCaptionSpeakersType {
	ACCESS_SPEAKERS_NAMES_COLOUR,
	ACCESS_SPEAKERS_NAMES,
	ACCESS_SPEAKERS_OFF
};

enum AccessChatFromType {
	ACCESS_CHAT_FROM_EVERYONE,
	ACCESS_CHAT_FROM_ALLIES,		// Allied, observer and private lines.
	ACCESS_CHAT_FROM_PRIVATE
};

enum AccessChatEngineType {
	ACCESS_CHAT_ENGINE_AUTOMATIC,	// Piper when it is present and working, otherwise a Windows voice in the game's language.
	ACCESS_CHAT_ENGINE_PIPER,
	ACCESS_CHAT_ENGINE_WINDOWS
};

/*
 * The player's accessibility settings (docs: modernization/docs/accessibility.md), read from and
 * written to SUN.INI [Accessibility]. They are local presentation and input only: nothing the
 * simulation reads, nothing in a save or a recording, nothing sent on the network. They stay
 * plain data and outside OptionsClass, which init.cpp writes raw into RECORD.BIN.
 *
 * Adding a setting: add the field with its default here, read it in Load, write it in Save, then
 * add the page row in shellsetup.cpp (the comment above Draw_Access_Group lists the steps). A text
 * setting is a fixed char array, never a std::string.
 */
struct AccessOptionsType
{
	// Motion and flashes.
	int ReduceFlashes = ACCESS_FLASHES_FULL;
	bool ScreenShake = false;
	bool MenuStaticReduced = false;		// With [Options] MenuNoise on, the cut is a dim and fade, not static.

	// Vision and HUD.
	int HealthBars = ACCESS_BARS_DEFAULT;
	bool HudHouseColour = false;		// HUD colours: the accent is the house colour; off (the default), the HUD follows the side's scheme.
	bool HudGridKeys = true;			// The build grid shows its keys.
	int HudClock = 0;					// Kept for older builds: the HUD head now shows the match timer and the game clock together.
	bool HouseLogos = true;				// The GDI and Nod emblems in matches take the player's house colour.
	int HudPopupBackground = 75;		// Plate opacity behind HUD popups (chat, superweapon watch): 0, 25, 50, 75 or 100.

	// Captions. The look is shared by the cutscene and the announcer captions (captions.cpp).
	bool CutsceneCaptions = true;
	bool AnnouncerCaptions = false;		// EVA and CABAL lines and the scripted mission lines, as a strip of text over the battlefield.
	int CaptionSize = ACCESS_CAPTION_MEDIUM;
	int CaptionBackground = 50;			// The plate behind the text, as a percentage: 0, 25, 50, 75 or 100.
	int CaptionSpeakers = ACCESS_SPEAKERS_NAMES_COLOUR;
	char CaptionLanguage[8] = "en";		// The Captions\<language> folder; a missing file falls back to "en".

	// Chat speech (chatspeech.cpp). Rate is SAPI's -10 to 10 scale; volume is a percentage.
	bool ChatSpeech = false;
	int ChatSpeechFrom = ACCESS_CHAT_FROM_EVERYONE;
	int ChatEngine = ACCESS_CHAT_ENGINE_AUTOMATIC;
	char ChatVoice[96] = "";			// A voice's stored name ("Piper ljspeech", "Microsoft David"); empty is Automatic within the engine.
	bool ChatVoiceAllLanguages = false;	// The Voice row lists only voices in CaptionLanguage unless this is set.
	int ChatSpeechPitch = 0;			// -10 to 10; only the Windows voices can change pitch.
	int ChatSpeechRate = 0;
	int ChatSpeechVolume = 80;
	bool ChatSpeechOwn = false;
	bool ChatSpeechNames = true;

	void Load(INIClass const & ini);
	void Save(INIClass & ini) const;
};

static_assert(std::is_trivially_copyable_v<AccessOptionsType>, "AccessOptionsType must stay plain data");

extern AccessOptionsType AccessOptions;
