/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>
#include <string>
#include <vector>

class INIClass;

// Updater settings and CLI overrides. Kept outside OptionsClass so RECORD.BIN
// preserves its exact binary layout.

namespace UpdateConfig {

inline constexpr char const * DEFAULT_FEED_URL =
	"https://github.com/tsde-releases/TiberianSun-Definitive/releases/latest/download/update.json";

inline constexpr char const * INI_SECTION = "Updater";
inline constexpr char const * INI_FALLBACK_SECTION = "Update";

inline constexpr char const * KEY_FEED_URL = "UpdateFeedURL";
inline constexpr char const * KEY_AUTO_CHECK = "AutoCheckUpdates";
inline constexpr char const * KEY_DISMISSED_VERSION = "DismissedUpdateVersion";
inline constexpr char const * KEY_CHANNEL = "UpdateChannel";

struct State {
	// Deployment defaults from OPENTS.INI (read-only).
	std::string deployment_feed_url;
	std::string deployment_channel;
	std::string deployment_dismissed_version;
	bool has_deployment_auto_check = false;
	bool deployment_auto_check = true;

	// Per-user settings from/to SUN.INI.
	std::string user_feed_url;
	std::string user_channel;
	std::string user_dismissed_version;
	bool has_user_auto_check = false;
	bool user_auto_check = true;

	// Session-only CLI overrides (never saved to SUN.INI).
	std::string cli_feed_url;
	std::string cli_pubkey_hex;
	std::string cli_channel;
	std::string cli_target_dir;
	bool cli_no_update_check = false;

	// Safe launch arguments forwarded to TSDE-Updater.exe --relaunch-args.
	std::vector<std::string> relaunch_args;

	void Reset(void);

	// Precedence: CLI > SUN.INI > OPENTS.INI > compiled default.
	std::string Effective_Feed_Url(void) const;
	bool Effective_Auto_Check(void) const;
	std::string Effective_Channel(void) const;
	std::string Effective_Dismissed_Version(void) const;
	std::string Effective_Test_Pubkey_Hex(void) const;
	std::string Effective_Target_Dir(void) const;
	bool Is_Auto_Check_Suppressed_By_Cli(void) const { return(cli_no_update_check); }
	std::string Build_Relaunch_Args_String(void) const;

	// Pure parsing / sanitization helpers (tested standalone without engine globals).
	bool Try_Parse_Cli_Arg(int & index, int argc, char const * const * argv);
	void Capture_Relaunch_Args(int argc, char const * const * argv);
	void Apply_Deployment_Key(char const * key, char const * value);
	void Apply_User_Key(char const * key, char const * value);
};

State & Global(void);

// Engine INI bridges (defined in update_config_engine.cpp).
void Sync_Deployment_From_GameDirs(void);
void Load_User_Ini(INIClass const & ini);
void Save_User_Ini(INIClass & ini);
void Persist_User_Settings_Now(void);

// Pure string/formatting utilities.
std::string Trim_Ascii(char const * text);
std::string Sanitize_Feed_Url(char const * raw);
std::string Sanitize_Channel(char const * raw);
std::string Sanitize_Release_Id(char const * raw);
std::string Sanitize_Pubkey_Spec(char const * raw);
std::string Quote_Windows_Arg(std::string const & arg);
std::string Format_Byte_Size(uint64_t bytes);
std::string Format_Download_Summary(uint64_t download_bytes, uint64_t file_count);

} // namespace UpdateConfig
