/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "cutscenepath.h"

#include "_mixfile.h"
#include "_rules.h"
#include "ccfile.h"
#include "ccini.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "globals.h"
#include "ini.h"
#include "mixfile.h"
#include "modemaps.h"
#include "profile.h"
#include "shellcutscenes.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "spawner.h"
#include "sun.h"
#include "viewdiag.h"

#include <windows.h>
#include <shobjidl.h>

#include <algorithm>
#include <string>
#include <vector>

extern PKey FastKey;

namespace CutscenePath {

namespace {

// External archive handles live strictly separate from local MoviesMix / MoviesMixLocal
// so runtime hot-reload never unmounts local archives.
std::vector<MFCD *> ExternalMoviesMix;
std::vector<std::string> LocalMovieMixNames;

std::string Exe_Directory(void)
{
	char path[MAX_PATH] = {};
	DWORD len = GetModuleFileNameA(nullptr, path, MAX_PATH);
	while (len > 0 && path[len - 1] != '\\' && path[len - 1] != '/') {
		--len;
	}
	return(Normalize_Path(std::string(path, len)));
}

std::vector<std::string> Local_Search_Roots(void)
{
	std::vector<std::string> roots;
	std::string const exe = Exe_Directory();
	if (!exe.empty()) {
		roots.push_back(exe);
	}
	std::string const data = Normalize_Path(Data_Directory_Name());
	if (!data.empty() && _stricmp(data.c_str(), exe.c_str()) != 0) {
		roots.push_back(data);
	}
	return(roots);
}

bool Is_Local_Mix_Mounted(std::string const & base_name)
{
	for (std::string const & local : LocalMovieMixNames) {
		if (_stricmp(local.c_str(), base_name.c_str()) == 0) {
			return(true);
		}
	}
	return(false);
}

std::string Wide_To_Ansi(wchar_t const * wide)
{
	if (wide == nullptr || wide[0] == L'\0') {
		return {};
	}
	int const needed = WideCharToMultiByte(CP_ACP, 0, wide, -1, nullptr, 0, nullptr, nullptr);
	if (needed <= 1) {
		return {};
	}
	std::string out(static_cast<size_t>(needed), '\0');
	WideCharToMultiByte(CP_ACP, 0, wide, -1, out.data(), needed, nullptr, nullptr);
	out.resize(static_cast<size_t>(needed - 1));
	return(out);
}

} // namespace


void Sync_Deployment_From_GameDirs(void)
{
	Global().deployment_movies_dir = Normalize_Path(Deployment_Movies_Directory());
}


void Load_User_Ini(INIClass const & ini)
{
	MoviesConfig & cfg = Global();
	cfg.external_path.clear();
	cfg.auto_detect = true;
	cfg.pack_url.clear();

	if (ini.Is_Present(INI_SECTION, KEY_EXTERNAL_PATH)) {
		cfg.external_path = Normalize_Path(ini.Get_String(INI_SECTION, KEY_EXTERNAL_PATH));
	}
	if (ini.Is_Present(INI_SECTION, KEY_AUTO_DETECT)) {
		cfg.auto_detect = ini.Get_Bool(INI_SECTION, KEY_AUTO_DETECT, true);
	}
	if (ini.Is_Present(INI_SECTION, KEY_PACK_URL)) {
		cfg.pack_url = Sanitize_Pack_Url(ini.Get_String(INI_SECTION, KEY_PACK_URL));
	}
}


void Save_User_Ini(INIClass & ini)
{
	MoviesConfig const & cfg = Global();
	if (!cfg.external_path.empty()) {
		ini.Put_String(INI_SECTION, KEY_EXTERNAL_PATH, cfg.external_path.c_str());
	} else if (ini.Is_Present(INI_SECTION, KEY_EXTERNAL_PATH)) {
		ini.Clear(INI_SECTION, KEY_EXTERNAL_PATH);
	}
	if (!cfg.auto_detect || ini.Is_Present(INI_SECTION, KEY_AUTO_DETECT)) {
		ini.Put_Bool(INI_SECTION, KEY_AUTO_DETECT, cfg.auto_detect);
	}
	if (!cfg.pack_url.empty()) {
		ini.Put_String(INI_SECTION, KEY_PACK_URL, cfg.pack_url.c_str());
	} else if (ini.Is_Present(INI_SECTION, KEY_PACK_URL)) {
		ini.Clear(INI_SECTION, KEY_PACK_URL);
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


void Record_Local_Movie_Mix(char const * mix_filename)
{
	if (mix_filename == nullptr || mix_filename[0] == '\0') {
		return;
	}
	std::string const base = Base_Name(mix_filename);
	if (!base.empty() && !Is_Local_Mix_Mounted(base)) {
		LocalMovieMixNames.push_back(base);
	}
}


Resolution Current_Resolution(void)
{
	Sync_Deployment_From_GameDirs();
	std::vector<std::string> const locals = Local_Search_Roots();
	std::vector<std::string> const candidates = Global().auto_detect
		? Default_Auto_Detect_Candidates()
		: std::vector<std::string>{};
	return(Resolve(Global(), locals, candidates));
}


std::string Active_External_Dir(void)
{
	Resolution const res = Current_Resolution();
	return(res.external_dir);
}


void Unmount_External_Movies(void)
{
	for (MFCD * mix : ExternalMoviesMix) {
		delete mix;
	}
	ExternalMoviesMix.clear();
}


void Mount_External_Movies(void)
{
	Resolution const res = Current_Resolution();
	if (res.external_dir.empty() || !res.external_assets.has_mix) {
		return;
	}
	for (std::string const & mix_path : res.external_assets.mix_files) {
		std::string const base = Base_Name(mix_path);
		if (Is_Local_Mix_Mounted(base)) {
			continue;
		}
		MFCD * mix = new MFCD(mix_path.c_str(), &FastKey);
		if (mix == nullptr || !mix->Is_Valid()) {
			DebugString("[CutscenePath] Skipping invalid external archive %s\n", mix_path.c_str());
			delete mix;
			continue;
		}
		ExternalMoviesMix.push_back(mix);
		DebugString("[CutscenePath] Mounted external archive %s\n", mix_path.c_str());
	}
}


void Refresh_Intro_Aliases(void)
{
	// Alias lookup matches archive basename via MixFileClass::Finder, so this binds
	// INTR0.VQA / INTR1.VQA to whichever local or external MOVIES01/02.MIX is mounted.
	MixFileClass::Alias("INTR0.VQA", "MOVIES01.MIX", "INTRO.VQA");
	MixFileClass::Alias("INTR1.VQA", "MOVIES02.MIX", "INTRO.VQA");
}


void Reload_External_Movies(void)
{
	Unmount_External_Movies();
	Mount_External_Movies();
	Refresh_Intro_Aliases();
	Shell_Cutscenes_Invalidate_Cache();
	Shell_Menu_Reset_Video_Feeds();

	Resolution const res = Current_Resolution();
	DebugString("[CutscenePath] Cutscenes status: %s (%zu external archives mounted)\n",
		res.status_label.c_str(), ExternalMoviesMix.size());
}


bool Is_Folder_Picker_Allowed(void)
{
	if (ModeMaps::Is_Worker()) {
		return(false);
	}
	if (Spawner_Background()) {
		return(false);
	}
	if (Viewdiag_Active()) {
		return(false);
	}
	if (Spawner_Benchmark_Frames() > 0) {
		return(false);
	}
	char const * const shot = Shell_Shot_Folder();
	if (shot != nullptr && shot[0] != '\0') {
		return(false);
	}
	return(true);
}


std::string Pick_Cutscenes_Folder_Dialog(void * owner_hwnd)
{
	if (!Is_Folder_Picker_Allowed()) {
		return {};
	}

	bool com_initialized = false;
	HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	if (hr == S_OK || hr == S_FALSE) {
		com_initialized = true;
	} else if (hr != RPC_E_CHANGED_MODE) {
		return {};
	}

	std::string selected;
	IFileDialog * dialog = nullptr;
	hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
	if (SUCCEEDED(hr) && dialog != nullptr) {
		DWORD opts = 0;
		if (SUCCEEDED(dialog->GetOptions(&opts))) {
			dialog->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
		}
		dialog->SetTitle(L"Select Cutscenes Folder");
		if (SUCCEEDED(dialog->Show(static_cast<HWND>(owner_hwnd)))) {
			IShellItem * item = nullptr;
			if (SUCCEEDED(dialog->GetResult(&item)) && item != nullptr) {
				PWSTR path = nullptr;
				if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path != nullptr) {
					selected = Normalize_Path(Wide_To_Ansi(path));
					CoTaskMemFree(path);
				}
				item->Release();
			}
		}
		dialog->Release();
	}

	if (com_initialized) {
		CoUninitialize();
	}
	return(selected);
}


bool Set_External_Path_And_Reload(std::string const & path)
{
	std::string const norm = Normalize_Path(path);
	if (norm.empty()) {
		return(false);
	}
	MoviesConfig & cfg = Global();
	cfg.cli_movie_dir.clear();
	cfg.external_path = norm;
	Persist_User_Settings_Now();
	Reload_External_Movies();
	return(true);
}


bool Auto_Detect_And_Link(void)
{
	MoviesConfig & cfg = Global();
	cfg.cli_movie_dir.clear();
	cfg.auto_detect = true;
	std::string const detected = Auto_Detect_Directory(Default_Auto_Detect_Candidates());
	if (detected.empty()) {
		Persist_User_Settings_Now();
		Reload_External_Movies();
		return(false);
	}
	cfg.external_path = detected;
	Persist_User_Settings_Now();
	Reload_External_Movies();
	return(true);
}


void Clear_External_Link(void)
{
	MoviesConfig & cfg = Global();
	cfg.cli_movie_dir.clear();
	cfg.external_path.clear();
	cfg.auto_detect = false;
	Persist_User_Settings_Now();
	Reload_External_Movies();
}

} // namespace CutscenePath
