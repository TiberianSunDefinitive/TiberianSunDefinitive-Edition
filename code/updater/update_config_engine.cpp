/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "updater/update_config.h"

#include "_rules.h"
#include "ccfile.h"
#include "ccini.h"
#include "gamedirs.h"
#include "globals.h"
#include "ini.h"
#include "modemaps.h"
#include "profile.h"
#include "sun.h"

namespace UpdateConfig {

namespace {

bool Read_Ini_Key_Present(INIClass const & ini, char const * key, char const * & section_out)
{
	if (ini.Is_Present(INI_SECTION, key)) {
		section_out = INI_SECTION;
		return(true);
	}
	if (ini.Is_Present(INI_FALLBACK_SECTION, key)) {
		section_out = INI_FALLBACK_SECTION;
		return(true);
	}
	section_out = nullptr;
	return(false);
}

} // namespace


void Sync_Deployment_From_GameDirs(void)
{
	State & st = Global();
	st.deployment_feed_url = Sanitize_Feed_Url(Deployment_Updater_Feed_Url().c_str());
	st.deployment_channel = Sanitize_Channel(Deployment_Updater_Channel().c_str());
	st.deployment_dismissed_version = Sanitize_Release_Id(Deployment_Updater_Dismissed_Version().c_str());
	st.has_deployment_auto_check = Deployment_Updater_Has_Auto_Check();
	st.deployment_auto_check = Deployment_Updater_Auto_Check();
}


void Load_User_Ini(INIClass const & ini)
{
	State & st = Global();
	st.user_feed_url.clear();
	st.user_channel.clear();
	st.user_dismissed_version.clear();
	st.has_user_auto_check = false;
	st.user_auto_check = true;

	char const * section = nullptr;
	if (Read_Ini_Key_Present(ini, KEY_FEED_URL, section)) {
		st.Apply_User_Key(KEY_FEED_URL, ini.Get_String(section, KEY_FEED_URL).c_str());
	}
	if (Read_Ini_Key_Present(ini, KEY_AUTO_CHECK, section)) {
		st.has_user_auto_check = true;
		st.user_auto_check = ini.Get_Bool(section, KEY_AUTO_CHECK, true);
	}
	if (Read_Ini_Key_Present(ini, KEY_DISMISSED_VERSION, section)) {
		st.Apply_User_Key(KEY_DISMISSED_VERSION, ini.Get_String(section, KEY_DISMISSED_VERSION).c_str());
	}
	if (Read_Ini_Key_Present(ini, KEY_CHANNEL, section)) {
		st.Apply_User_Key(KEY_CHANNEL, ini.Get_String(section, KEY_CHANNEL).c_str());
	}
}


void Save_User_Ini(INIClass & ini)
{
	State const & st = Global();
	if (!st.user_feed_url.empty()) {
		ini.Put_String(INI_SECTION, KEY_FEED_URL, st.user_feed_url.c_str());
	}
	if (st.has_user_auto_check || !st.Effective_Auto_Check()) {
		ini.Put_Bool(INI_SECTION, KEY_AUTO_CHECK,
			st.has_user_auto_check ? st.user_auto_check : st.Effective_Auto_Check());
	}
	if (!st.user_dismissed_version.empty()) {
		ini.Put_String(INI_SECTION, KEY_DISMISSED_VERSION, st.user_dismissed_version.c_str());
	}
	if (!st.user_channel.empty()) {
		ini.Put_String(INI_SECTION, KEY_CHANNEL, st.user_channel.c_str());
	}
}


void Persist_User_Settings_Now(void)
{
	if (ModeMaps::Is_Worker()) {
		return;
	}
	Save_User_Ini(ConfigINI);
	Profiles.Store_Options(ConfigINI);
	CCFileClass file(CONFIG_FILE_NAME);
	ConfigINI.Save_Host_Preserving_Directives(file, false);
}

} // namespace UpdateConfig
