/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>
#include <string_view>
#include <vector>

class INIClass;

// External cutscene path resolution and runtime mount coordination.
// Settings live outside OptionsClass so RECORD.BIN keeps its exact layout.

namespace CutscenePath {

inline constexpr char const * INI_SECTION = "Movies";
inline constexpr char const * KEY_EXTERNAL_PATH = "ExternalPath";
inline constexpr char const * KEY_AUTO_DETECT = "AutoDetect";
inline constexpr char const * KEY_PACK_URL = "PackURL";

enum class MovieStatus {
	NotInstalled,
	Local,
	External
};

enum class PathSource {
	None,
	Cli,
	UserIni,
	DeploymentIni,
	AutoDetect
};

struct MoviesConfig {
	std::string external_path;
	bool auto_detect = true;
	std::string pack_url;
	std::string cli_movie_dir;
	std::string cli_pack_url;
	std::string deployment_movies_dir;

	void Reset(void);
};

struct DetectionResult {
	bool has_mix = false;
	bool has_rerender = false;
	bool has_upscale = false;
	std::vector<std::string> mix_files;

	bool Any(void) const { return(has_mix || has_rerender || has_upscale); }
};

struct Resolution {
	MovieStatus status = MovieStatus::NotInstalled;
	PathSource source = PathSource::None;
	std::string external_dir;
	std::string status_label;
	DetectionResult local_assets;
	DetectionResult external_assets;
};

MoviesConfig & Global(void);

// Pure helpers (unit-tested standalone without engine globals).
std::string Normalize_Path(std::string_view raw);
std::string Sanitize_Pack_Url(std::string_view raw);
bool Is_Allowed_Pack_Url(std::string_view url);
std::string Effective_Pack_Url(MoviesConfig const & cfg);
std::string Default_Pack_Install_Dir(void);
std::string Format_Status_Label(MovieStatus status, std::string_view external_dir);
std::string Shorten_Path_For_Display(std::string_view path, std::size_t max_chars);
std::string Base_Name(std::string_view path);
bool Try_Parse_Cli_Arg(MoviesConfig & cfg, int & index, int argc, char const * const * argv);

DetectionResult Inspect_Directory(std::string const & dir);
std::vector<std::string> Default_Auto_Detect_Candidates(std::string const & local_app_data = {});
std::string Auto_Detect_Directory(std::vector<std::string> const & candidates);

Resolution Resolve(
	MoviesConfig const & cfg,
	std::vector<std::string> const & local_roots,
	std::vector<std::string> const & auto_detect_candidates);

std::vector<std::string> External_Mp4_Candidates(std::string const & ext_dir, std::string const & stem);
std::vector<std::string> External_Upscale_Dirs(std::string const & ext_dir);

// Engine bridges (defined in cutscenepath_engine.cpp).
void Sync_Deployment_From_GameDirs(void);
void Load_User_Ini(INIClass const & ini);
void Save_User_Ini(INIClass & ini);
void Persist_User_Settings_Now(void);

Resolution Current_Resolution(void);
std::string Active_External_Dir(void);

// Runtime archive mounting (external MFCD* handles stay separate from local MoviesMix).
void Mount_External_Movies(void);
void Unmount_External_Movies(void);
void Refresh_Intro_Aliases(void);
void Reload_External_Movies(void);
void Record_Local_Movie_Mix(char const * mix_filename);

// UI helpers for in-game management.
bool Is_Folder_Picker_Allowed(void);
std::string Pick_Cutscenes_Folder_Dialog(void * owner_hwnd);
bool Set_External_Path_And_Reload(std::string const & path);
bool Auto_Detect_And_Link(void);
void Clear_External_Link(void);

} // namespace CutscenePath
