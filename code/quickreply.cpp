/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "quickreply.h"

#include "ini.h"

#include <cstdio>


QuickRepliesType QuickReplies = [] {
	QuickRepliesType replies;
	replies.Reset();
	return(replies);
}();


namespace {

char const SECTION[] = "QuickReplies";

}


void QuickRepliesType::Load(INIClass const & ini)
{
	for (int index = 0; index < QUICK_REPLY_COUNT; index++) {
		char entry[8];
		std::snprintf(entry, sizeof(entry), "%d", index + 1);
		Set_Entry(index, ini.Get_String(SECTION, entry, ""));
	}
}


void QuickRepliesType::Save(INIClass & ini) const
{
	for (int index = 0; index < QUICK_REPLY_COUNT; index++) {
		char entry[8];
		std::snprintf(entry, sizeof(entry), "%d", index + 1);
		ini.Put_String(SECTION, entry, Entry(index).c_str());
	}
}
