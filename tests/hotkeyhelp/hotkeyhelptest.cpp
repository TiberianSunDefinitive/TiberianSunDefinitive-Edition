/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for read-only hotkey help filtering, bindings, and conflicts (#418).

#include "hotkeyhelp.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

HotkeyHelp::HelpRow const * Find(std::vector<HotkeyHelp::HelpRow> const & rows, std::string const & name)
{
	for (HotkeyHelp::HelpRow const & row : rows) {
		if (row.DisplayName == name) {
			return &row;
		}
	}
	return nullptr;
}

}

int main(void)
{
	using HotkeyHelp::Build_Rows;
	using HotkeyHelp::CommandInput;
	using HotkeyHelp::HelpRow;
	using HotkeyHelp::SessionContext;

	std::vector<CommandInput> const inputs = {
		{"Stop", "Stop", "Control", "Stops units.", "S", 0x53, false},
		{"Guard", "Guard", "Control", "Guards position.", "S", 0x53, false},
		{"HotkeyHelp", "Hotkey Help", "Interface", "Shows help.", "", 0, false},
		{"QuickSave", "Quick Save", "Interface", "Saves game.", "Ctrl+S", 0x253, false},
		{"ToggleAlliance", "Alliance", "Control", "Toggle ally.", "A", 0x41, false},
		{"Taunt1", "Taunt 1", "Chat", "Plays taunt.", "F5", 0x74, false},
		{"HordeSendNow", "Send Wave", "Interface", "Starts wave.", "N", 0x4E, false},
		{"SetDropZone", "Set Drop Zone", "Interface", "Sets LZ.", "Z", 0x5A, false},
		{"DebugDump", "Debug Dump", "Developer", "Dumps state.", "F11", 0x7A, false},
		{"ForceMove", "Force Move", "Modifiers", "Hold to force move.", "Alt", 0x12, true},
		{"AltCmd", "Alt Command", "Control", "Uses Alt code.", "Alt", 0x12, false},
	};

	SessionContext mp;
	mp.InScenario = true;
	mp.IsMultiplayer = true;
	mp.AllianceFixed = true;
	mp.AlliesAllowed = true;
	mp.IsDebugBuild = true;
	mp.DeveloperAllowed = true;

	std::vector<HelpRow> const mp_rows = Build_Rows(inputs, mp);
	Check(Find(mp_rows, "Debug Dump") == nullptr, "developer command hidden in multiplayer even with flags on");
	Check(Find(mp_rows, "Send Wave") == nullptr, "horde command hidden outside horde mode");
	Check(Find(mp_rows, "Set Drop Zone") == nullptr, "drop zone command hidden outside drop mode");

	HelpRow const * stop = Find(mp_rows, "Stop");
	HelpRow const * guard = Find(mp_rows, "Guard");
	Check(stop != nullptr && guard != nullptr && stop->Conflict && guard->Conflict, "conflicting bindings flagged on both commands");

	HelpRow const * help = Find(mp_rows, "Hotkey Help");
	Check(help != nullptr && help->Unbound && help->Available && !help->Conflict, "unbound command marked unbound and available");

	HelpRow const * qs = Find(mp_rows, "Quick Save");
	Check(qs != nullptr && !qs->Available && !qs->UnavailableReason.empty(), "quick save marked unavailable in multiplayer");

	HelpRow const * ally = Find(mp_rows, "Alliance");
	Check(ally != nullptr && !ally->Available && ally->UnavailableReason == "Alliances locked", "alliance marked locked in fixed-team multiplayer");

	HelpRow const * mod = Find(mp_rows, "Force Move");
	HelpRow const * alt_cmd = Find(mp_rows, "Alt Command");
	Check(mod != nullptr && !mod->Conflict && alt_cmd != nullptr && !alt_cmd->Conflict, "modifier row does not trigger false conflict");

	// Rebinding resolves conflict and immediately updates displayed key.
	std::vector<CommandInput> rebound = inputs;
	rebound[1].KeyLabel = "G";
	rebound[1].KeyCode = 0x47;
	SessionContext campaign;
	campaign.InScenario = true;
	campaign.IsCampaign = true;
	campaign.IsHordeMode = true;
	campaign.IsDropMode = true;
	campaign.IsDebugBuild = true;
	campaign.DeveloperAllowed = true;

	std::vector<HelpRow> const sp_rows = Build_Rows(rebound, campaign);
	HelpRow const * sp_stop = Find(sp_rows, "Stop");
	HelpRow const * sp_guard = Find(sp_rows, "Guard");
	Check(sp_stop != nullptr && !sp_stop->Conflict && sp_guard != nullptr && !sp_guard->Conflict && sp_guard->KeyLabel == "G", "rebound key reflected and clears conflict");
	Check(Find(sp_rows, "Taunt 1") != nullptr && !Find(sp_rows, "Taunt 1")->Available, "taunt marked unavailable in campaign");
	Check(Find(sp_rows, "Quick Save") != nullptr && Find(sp_rows, "Quick Save")->Available, "quick save available in campaign");
	Check(Find(sp_rows, "Send Wave") != nullptr && Find(sp_rows, "Set Drop Zone") != nullptr, "mode commands visible when mode is active");
	Check(Find(sp_rows, "Debug Dump") != nullptr, "developer command visible in single-player when allowed");

	// Front end (!InScenario) defaults to GAME_NORMAL and must not report campaign-only locks.
	SessionContext frontend;
	frontend.InScenario = false;
	frontend.IsCampaign = true;
	frontend.AlliesAllowed = false;
	std::vector<HelpRow> const fe_rows = Build_Rows(rebound, frontend);
	Check(Find(fe_rows, "Alliance") != nullptr && Find(fe_rows, "Alliance")->Available, "front end does not mark alliance disabled in campaign");
	Check(Find(fe_rows, "Taunt 1") != nullptr && Find(fe_rows, "Taunt 1")->Available, "front end does not mark taunt disabled in campaign");
	Check(Find(fe_rows, "Quick Save") != nullptr && !Find(fe_rows, "Quick Save")->Available, "front end marks quick save unavailable outside match");

	// Observer in a match marks player-only commands unavailable.
	SessionContext obs;
	obs.InScenario = true;
	obs.IsMultiplayer = true;
	obs.IsObserver = true;
	obs.AlliesAllowed = true;
	std::vector<HelpRow> const obs_rows = Build_Rows(rebound, obs);
	Check(Find(obs_rows, "Alliance") != nullptr && !Find(obs_rows, "Alliance")->Available && Find(obs_rows, "Alliance")->UnavailableReason == "Unavailable while observing", "observer marks alliance unavailable");
	Check(Find(obs_rows, "Quick Save") != nullptr && !Find(obs_rows, "Quick Save")->Available && Find(obs_rows, "Quick Save")->UnavailableReason == "Unavailable while observing", "observer marks quick save unavailable");
	std::vector<CommandInput> with_credits = rebound;
	with_credits.push_back({"GiveCredits", "Give Credits", "Control", "Sends credits.", "Ctrl+G", 0x247, false});
	std::vector<HelpRow> const obs_credits = Build_Rows(with_credits, obs);
	Check(Find(obs_credits, "Give Credits") != nullptr && !Find(obs_credits, "Give Credits")->Available && Find(obs_credits, "Give Credits")->UnavailableReason == "Unavailable while observing", "observer marks give credits unavailable");

	// Developer FPS view hotkey stays hidden unless the Developer FpsView toggle is enabled.
	std::vector<CommandInput> with_fps = rebound;
	with_fps.push_back({"ToggleFpsView", "Toggle FPS View", "Interface", "Toggles FPS view.", "\\", 0xDC, false});
	SessionContext fps_off;
	fps_off.InScenario = true;
	fps_off.IsSkirmish = true;
	fps_off.FpsViewAllowed = false;
	std::vector<HelpRow> const fps_off_rows = Build_Rows(with_fps, fps_off);
	Check(Find(fps_off_rows, "Toggle FPS View") == nullptr, "ToggleFpsView hidden when Developer FpsView toggle is off");
	SessionContext fps_on = fps_off;
	fps_on.FpsViewAllowed = true;
	std::vector<HelpRow> const fps_on_rows = Build_Rows(with_fps, fps_on);
	Check(Find(fps_on_rows, "Toggle FPS View") != nullptr && Find(fps_on_rows, "Toggle FPS View")->Available, "ToggleFpsView available when Developer FpsView toggle is on");

	return Failures == 0 ? 0 : 1;
}
