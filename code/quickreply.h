/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "hudicon.h"

#include <cstring>
#include <string>
#include <type_traits>

class INIClass;

/*
 * The quick replies of the chat arch (hud.cpp): eleven short lines a player sends with one click or drag. The player
 * may change each one's words and icon on the options' quick reply page; they are read from and written to SUN.INI
 * [QuickReplies] as "n=icon,words" (n from 1). Local input only: what is sent is ordinary chat. The table stays plain
 * data and outside OptionsClass, which init.cpp writes raw into RECORD.BIN.
 */
int const QUICK_REPLY_COUNT = 11;
int const QUICK_REPLY_WORDS = 22;			// The most characters of a reply.

struct QuickReplyType
{
	char Words[QUICK_REPLY_WORDS + 2];
	char Icon[12];							// A name of hudicon.h's table.
};

QuickReplyType const QuickReplyDefaults[QUICK_REPLY_COUNT] = {
	{"Yes", "check"}, {"No", "cross"}, {"Thanks", "heart"}, {"Sorry", "sad"}, {"Wait", "clock"},
	{"On my way", "go"}, {"Need help", "help"}, {"Attack now", "aim"}, {"Fall back", "back"}, {"Good luck", "star"}, {"Good game", "cup"}
};


// May this character be typed into a reply? Printable ASCII, without ';', which starts a comment in SUN.INI.
inline bool Quick_Reply_Char(char chr)
{
	return(chr >= ' ' && chr < 127 && chr != ';');
}


// The words as they are kept: what may not be typed is left out, the ends are trimmed and the rest is cut to length.
inline std::string Quick_Reply_Clean(std::string const & words)
{
	std::string out;
	for (char chr : words) {
		if (Quick_Reply_Char(chr) && !(out.empty() && chr == ' ') && (int)out.size() < QUICK_REPLY_WORDS) {
			out += chr;
		}
	}
	while (!out.empty() && out.back() == ' ') {
		out.pop_back();
	}
	return(out);
}


struct QuickRepliesType
{
	QuickReplyType Reply[QUICK_REPLY_COUNT];

	void Reset(void)
	{
		std::memcpy(Reply, QuickReplyDefaults, sizeof(Reply));
	}

	// Empty words put the reply's default words back.
	void Set_Words(int index, std::string const & words)
	{
		std::string const kept = Quick_Reply_Clean(words);
		std::memset(Reply[index].Words, 0, sizeof(Reply[index].Words));
		std::strcpy(Reply[index].Words, kept.empty() ? QuickReplyDefaults[index].Words : kept.c_str());
	}

	// A name that is not in the icon table puts the reply's default icon back.
	void Set_Icon(int index, char const * name)
	{
		int const icon = HudIcon::Find(name);
		std::memset(Reply[index].Icon, 0, sizeof(Reply[index].Icon));
		std::strcpy(Reply[index].Icon, icon >= 0 ? HudIcon::Table[icon].Name : QuickReplyDefaults[index].Icon);
	}

	void Next_Icon(int index, int direction)
	{
		int const step = (direction < 0) ? HudIcon::COUNT - 1 : 1;
		int const at = HudIcon::Find(Reply[index].Icon);
		Set_Icon(index, HudIcon::Table[((at < 0 ? 0 : at) + step) % HudIcon::COUNT].Name);
	}

	// Takes the value of one entry, "icon,words"; an empty one gives the default.
	void Set_Entry(int index, std::string const & value)
	{
		size_t const comma = value.find(',');
		Set_Icon(index, (comma == std::string::npos) ? "" : Quick_Reply_Clean(value.substr(0, comma)).c_str());
		Set_Words(index, (comma == std::string::npos) ? value : value.substr(comma + 1));
	}

	std::string Entry(int index) const
	{
		return(std::string(Reply[index].Icon) + "," + Reply[index].Words);
	}

	bool Is_Default(void) const
	{
		for (int index = 0; index < QUICK_REPLY_COUNT; index++) {
			if (std::strcmp(Reply[index].Words, QuickReplyDefaults[index].Words) != 0 || std::strcmp(Reply[index].Icon, QuickReplyDefaults[index].Icon) != 0) {
				return(false);
			}
		}
		return(true);
	}

	void Load(INIClass const & ini);
	void Save(INIClass & ini) const;
};

static_assert(std::is_trivially_copyable_v<QuickRepliesType>, "QuickRepliesType must stay plain data");

extern QuickRepliesType QuickReplies;
