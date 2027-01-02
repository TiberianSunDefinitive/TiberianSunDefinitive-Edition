/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "updater/update_config.h"
#include "updater/update_service.h"

#include <cstdio>
#include <string>

namespace {

int Failures = 0;

void Check(bool cond, char const * desc)
{
	std::printf("%-64s %s\n", desc, cond ? "ok" : "FAILED");
	if (!cond) {
		++Failures;
	}
}

void Test_Defaults_And_Precedence(void)
{
	UpdateConfig::State st;
	Check(st.Effective_Feed_Url() == UpdateConfig::DEFAULT_FEED_URL, "default feed url matches compiled constant");
	Check(st.Effective_Auto_Check() == true, "auto-check defaults to enabled");
	Check(st.Effective_Channel().empty(), "channel defaults to empty (auto)");
	Check(st.Effective_Dismissed_Version().empty(), "dismissed version defaults to empty");

	// OPENTS.INI deployment defaults override compiled defaults.
	st.Apply_Deployment_Key("UpdateFeedURL", "https://example.org/deploy/update.json");
	st.Apply_Deployment_Key("AutoCheckUpdates", "no");
	st.Apply_Deployment_Key("UpdateChannel", "Public-Overlay");
	st.Apply_Deployment_Key("DismissedUpdateVersion", "26.12.21a");
	Check(st.Effective_Feed_Url() == "https://example.org/deploy/update.json", "OPENTS.INI feed url overrides default");
	Check(st.Effective_Auto_Check() == false, "OPENTS.INI AutoCheckUpdates=no overrides default");
	Check(st.Effective_Channel() == "public-overlay", "OPENTS.INI channel normalized lowercase");
	Check(st.Effective_Dismissed_Version() == "26.12.21a", "OPENTS.INI dismissed version applies");

	// SUN.INI user settings override OPENTS.INI deployment defaults.
	st.Apply_User_Key("UpdateFeedURL", "https://example.org/user/update.json");
	st.Apply_User_Key("AutoCheckUpdates", "yes");
	st.Apply_User_Key("UpdateChannel", "full-offline");
	st.Apply_User_Key("DismissedUpdateVersion", "26.12.21b");
	Check(st.Effective_Feed_Url() == "https://example.org/user/update.json", "SUN.INI feed url overrides OPENTS.INI");
	Check(st.Effective_Auto_Check() == true, "SUN.INI AutoCheckUpdates=yes overrides OPENTS.INI");
	Check(st.Effective_Channel() == "full-offline", "SUN.INI channel overrides OPENTS.INI");
	Check(st.Effective_Dismissed_Version() == "26.12.21b", "SUN.INI dismissed version overrides OPENTS.INI");

	// CLI flags override both INI files.
	char const * argv[] = {
		"Game.exe",
		"-UPDATEURL=http://127.0.0.1:18080/update.json",
		"--update-pubkey=test-key:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
		"--update-channel=public",
		"--update-target=F:\\Scratch\\Install",
		"--no-update-check",
		"-WIN"
	};
	int const argc = static_cast<int>(sizeof(argv) / sizeof(argv[0]));
	int parsed = 0;
	for (int i = 1; i < argc; ++i) {
		if (st.Try_Parse_Cli_Arg(i, argc, argv)) {
			++parsed;
		}
	}
	Check(parsed == 5, "all five updater CLI flags parsed");
	Check(st.Effective_Feed_Url() == "http://127.0.0.1:18080/update.json", "CLI feed url overrides SUN.INI");
	Check(st.Effective_Auto_Check() == false, "--no-update-check disables startup check");
	Check(st.Effective_Channel() == "public", "CLI channel overrides SUN.INI");
	Check(st.Effective_Target_Dir() == "F:\\Scratch\\Install", "CLI target dir parsed");
	Check(st.Effective_Test_Pubkey_Hex() == "test-key:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
		"CLI pubkey spec parsed");
}

void Test_Space_Separated_Cli_And_Relaunch_Args(void)
{
	UpdateConfig::State st;
	char const * argv[] = {
		"Game.exe",
		"-WIN",
		"-USERDIR=F:\\My Tests\\User Dir",
		"--update-url",
		"http://127.0.0.1:9999/update.json",
		"--update-pubkey",
		"abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789",
		"-SPAWN"
	};
	int const argc = static_cast<int>(sizeof(argv) / sizeof(argv[0]));
	st.Capture_Relaunch_Args(argc, argv);

	int parsed = 0;
	for (int i = 1; i < argc; ++i) {
		if (st.Try_Parse_Cli_Arg(i, argc, argv)) {
			++parsed;
		}
	}
	Check(parsed == 2, "space-separated --update-url and --update-pubkey parsed");
	Check(st.Effective_Feed_Url() == "http://127.0.0.1:9999/update.json", "space-separated feed url preserved");
	Check(st.Effective_Test_Pubkey_Hex() == "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789",
		"space-separated pubkey preserved");

	// -SPAWN must NOT be forwarded into relaunch args; -WIN, -USERDIR, and updater overrides MUST be preserved.
	Check(st.relaunch_args.size() == 6, "relaunch args preserve safe flags and drop -SPAWN");
	std::string const joined = st.Build_Relaunch_Args_String();
	Check(joined.find("-WIN") != std::string::npos, "relaunch args contain -WIN");
	Check(joined.find("\"-USERDIR=F:\\My Tests\\User Dir\"") != std::string::npos, "relaunch args quote spaces cleanly");
	Check(joined.find("-SPAWN") == std::string::npos, "relaunch args exclude -SPAWN");
}

void Test_Sanitization_And_Formatting(void)
{
	Check(UpdateConfig::Sanitize_Channel("auto").empty(), "auto channel resolves to empty");
	Check(UpdateConfig::Sanitize_Channel("invalid-chan").empty(), "unknown channel rejected");
	Check(UpdateConfig::Sanitize_Release_Id(" 26.12.21b\r\n ") == "26.12.21b", "release id strips whitespace/control");
	Check(UpdateConfig::Sanitize_Release_Id("../../evil").empty(), "release id rejects dot-dot traversal");
	Check(UpdateConfig::Sanitize_Release_Id("26.12.22/tag") == "26.12.22tag", "release id strips path separators");

	Check(UpdateConfig::Format_Byte_Size(0) == "0 B", "format 0 bytes");
	Check(UpdateConfig::Format_Byte_Size(1536) == "1.5 KB", "format kilobytes");
	Check(UpdateConfig::Format_Byte_Size(96259277ull) == "91.8 MB", "format megabytes");
	Check(UpdateConfig::Format_Byte_Size(2684354560ull) == "2.50 GB", "format gigabytes");
	Check(UpdateConfig::Format_Download_Summary(96259277ull, 40) == "91.8 MB (40 files)", "format plural download summary");
	Check(UpdateConfig::Format_Download_Summary(1024ull, 1) == "1.0 KB (1 file)", "format singular download summary");

	UpdateSnapshot snap;
	snap.phase = UpdatePhase::Idle;
	Check(!snap.Is_Busy(), "Idle snapshot is not busy");
	snap.phase = UpdatePhase::Downloading;
	Check(snap.Is_Busy(), "Downloading snapshot is busy");
	snap.phase = UpdatePhase::ReadyToRestart;
	Check(!snap.Is_Busy(), "ReadyToRestart snapshot is not busy");
}

} // namespace

int main(void)
{
	Test_Defaults_And_Precedence();
	Test_Space_Separated_Cli_And_Relaunch_Args();
	Test_Sanitization_And_Formatting();

	std::printf("\n%s\n", Failures == 0 ? "All updaterclient checks passed." : "UpdaterClientTest FAILED.");
	return(Failures == 0 ? 0 : 1);
}
