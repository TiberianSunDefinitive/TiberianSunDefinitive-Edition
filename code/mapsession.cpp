// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "mapsession.h"

#include "bgfxbackend.h"
#include "dbgprint.h"
#include "globals.h"
#include "liveplay.h"
#include "mapfile.h"
#include "maplists.h"
#include "mapobjects.h"
#include "observerzoom.h"
#include "scenario.h"
#include "shellholo.h"
#include "shelllogic.h"
#include "shellscreen.h"
#include "special.hh"
#include "video.h"

#include <cctype>
#include <string>
#include <unordered_set>
#include <utility>

namespace MapSession {
namespace {

struct SessionState {
	bool Open = false;
	bool GroundDirty = false;
	int Serial = 0;
	std::uint64_t Revision = 0;
	MapLogic::Base Base;
	MapListsClass Lists;
	MapLogic::Project Project;
	std::string BattleBytes;
	std::string FileName;

	bool HasPendingPick = false;
	Request PendingPick;
	bool HasPendingAnswer = false;
	Answer PendingAnswer;
	bool HasPendingLookAt = false;
	MapLogic::Place PendingLookAt;
};

SessionState S;


bool Same_NoCase(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		unsigned char const ca = static_cast<unsigned char>(a[i]);
		unsigned char const cb = static_cast<unsigned char>(b[i]);
		if (std::tolower(ca) != std::tolower(cb)) return false;
	}
	return true;
}


bool Is_Live_Synced_Section(std::string_view sec) noexcept
{
	return Same_NoCase(sec, "Units")
		|| Same_NoCase(sec, "Infantry")
		|| Same_NoCase(sec, "Aircraft")
		|| Same_NoCase(sec, "Structures")
		|| Same_NoCase(sec, "Terrain")
		|| Same_NoCase(sec, "Smudge");
}


bool Is_Start_Waypoint_Key(std::string_view key) noexcept
{
	return key.size() == 1 && key[0] >= '0' && key[0] <= '7';
}


bool Non_Start_Waypoints_Equal(MapText::Document const & a, MapText::Document const & b, std::string_view sec)
{
	auto collect = [&](MapText::Document const & doc) {
		std::vector<MapText::Entry> out;
		for (MapText::Entry const & e : doc.Entries(sec)) {
			if (!Is_Start_Waypoint_Key(e.Key)) out.push_back(e);
		}
		return out;
	};
	return collect(a) == collect(b);
}


bool Only_Live_Synced_Sections_Differ(std::string const & battle_bytes, MapText::Document const & now)
{
	if (battle_bytes == now.Bytes()) return true;
	MapText::Document const before(battle_bytes);
	std::unordered_set<std::string> seen;
	auto check_section = [&](std::string const & sec) -> bool {
		if (!seen.insert(sec).second) return true;
		if (Is_Live_Synced_Section(sec)) return true;
		if (Same_NoCase(sec, "Waypoints")) {
			return Non_Start_Waypoints_Equal(before, now, sec);
		}
		return before.Entries(sec) == now.Entries(sec);
	};
	for (std::string const & sec : before.Sections()) {
		if (!check_section(sec)) return false;
	}
	for (std::string const & sec : now.Sections()) {
		if (!check_section(sec)) return false;
	}
	return true;
}


void Refresh_Lists()
{
	++S.Revision;
	if (!S.Open) return;
	MapLogic::Map const map = Map();
	S.Lists.Read(&map);
}

}


void Begin()
{
	++S.Serial;
	S.Open = false;
	S.GroundDirty = false;
	S.Base = {};
	S.Lists = {};
	S.Project = MapLogic::Project{};
	S.BattleBytes.clear();
	S.FileName.clear();
	S.HasPendingPick = false;
	S.PendingPick = {};
	S.HasPendingAnswer = false;
	S.PendingAnswer = {};
	S.HasPendingLookAt = false;
	S.PendingLookAt = {};

	std::string const * const text = LivePlay::Map_Text();
	if (!text) {
		MapObjects::Clear_Live_Bindings();
		return;
	}

	S.Open = true;
	S.FileName = (Scen && Scen->ScenarioName[0] != '\0') ? Scen->ScenarioName : "";
	S.Base = Map_Base();
	S.Project = MapLogic::Project(*text);
	S.BattleBytes = S.Project.Text().Bytes();
	Refresh_Lists();
	MapObjects::Bind_Live(S.Project.Text());
}


void End()
{
	MapObjects::Clear_Live_Bindings();
	S.Open = false;
	S.GroundDirty = false;
	S.Base = {};
	S.Lists = {};
	S.Project = MapLogic::Project{};
	S.BattleBytes.clear();
	S.FileName.clear();
	S.HasPendingPick = false;
	S.PendingPick = {};
	S.HasPendingAnswer = false;
	S.PendingAnswer = {};
	S.HasPendingLookAt = false;
	S.PendingLookAt = {};
	++S.Revision;
}


int Serial()
{
	return S.Serial;
}


bool Is_Open()
{
	return S.Open;
}


MapLogic::Project & Project()
{
	return S.Project;
}


MapLogic::Map Map()
{
	return MapLogic::Map(const_cast<MapText::Document &>(S.Project.Text()), S.Base);
}


MapValue::Lists const & Lists()
{
	return S.Lists;
}


bool Change(std::string_view what, std::function<void(MapLogic::Map &)> const & change, bool join)
{
	if (!S.Open) return false;
	bool const changed = S.Project.Change(what, [&](MapText::Document & doc) {
		MapLogic::Map map(doc, S.Base);
		change(map);
	}, join);
	if (changed) Refresh_Lists();
	return changed;
}


bool Change_Text(std::string_view what, std::function<void(MapText::Document &)> const & change)
{
	if (!S.Open) return false;
	bool const changed = S.Project.Change(what, change);
	if (changed) Refresh_Lists();
	return changed;
}


bool Undo()
{
	if (!S.Open || !S.Project.Undo()) return false;
	Refresh_Lists();
	return true;
}


bool Redo()
{
	if (!S.Open || !S.Project.Redo()) return false;
	Refresh_Lists();
	return true;
}


void Pick_On_Map(Request const & request)
{
	S.PendingPick = request;
	S.HasPendingPick = request.What != Pick::NONE;
	S.HasPendingAnswer = false;
	S.PendingAnswer = {};
}


bool Take_Answer(Answer & answer)
{
	if (!S.HasPendingAnswer) return false;
	answer = std::exchange(S.PendingAnswer, {});
	S.HasPendingAnswer = false;
	return true;
}


void Look_At(MapLogic::Place at)
{
	S.PendingLookAt = at;
	S.HasPendingLookAt = true;
}


std::string const & File_Name()
{
	return S.FileName;
}


bool Is_Own_File()
{
	return S.Open && !S.FileName.empty() && MapFile::Is_Own(S.FileName.c_str());
}


bool Is_Unsaved()
{
	return S.Open && S.Project.Is_Unsaved();
}


bool Is_Ahead_Of_Battle()
{
	return S.Open && S.Project.Is_Ahead_Of_Battle();
}


bool Is_Ground_Dirty()
{
	return S.Open && S.GroundDirty;
}


void Mark_Ground_Dirty()
{
	if (S.Open) S.GroundDirty = true;
}


void Note_Live_Sync(bool needs_reload)
{
	if (!S.Open) return;
	if (needs_reload) {
		S.GroundDirty = true;
		return;
	}
	if (S.GroundDirty) return;
	if (Only_Live_Synced_Sections_Differ(S.BattleBytes, S.Project.Text())) {
		S.Project.Mark_Battle();
		S.BattleBytes = S.Project.Text().Bytes();
	}
}


bool Sync_Live()
{
	if (!S.Open) return false;
	MapObjects::LiveSyncReport const report = MapObjects::Sync_Live(S.Project.Text());
	return !report.NeedsReload && !S.GroundDirty && !S.Project.Is_Ahead_Of_Battle();
}


std::uint64_t Revision()
{
	return S.Revision;
}


void On_Battle_Restarted(bool from_project, bool succeeded)
{
	if (!S.Open) return;
	S.Base = Map_Base();
	if (succeeded) {
		S.GroundDirty = false;
		if (from_project) {
			S.Project.Mark_Battle();
			S.BattleBytes = S.Project.Text().Bytes();
			MapObjects::Bind_Live(S.Project.Text());
		} else if (std::string const * const text = LivePlay::Map_Text(); text != nullptr) {
			if (*text == S.Project.Text().Bytes()) {
				S.Project.Mark_Battle();
				S.BattleBytes = *text;
				MapObjects::Bind_Live(S.Project.Text());
			} else if (!S.Project.Is_Unsaved() && S.Project.Undo_Name().empty() && S.Project.Redo_Name().empty()) {
				S.Project = MapLogic::Project(*text);
				S.BattleBytes = *text;
				MapObjects::Bind_Live(S.Project.Text());
			} else {
				S.BattleBytes = *text;
				MapObjects::Bind_Live(MapText::Document(*text));
			}
		}
	}
	Refresh_Lists();
}


void Note_Saved(std::string const & scenario_name, std::string const & prepared_bytes, bool keep_battle_sync)
{
	if (!S.Open) return;
	S.FileName = scenario_name;
	bool const was_ahead = S.Project.Is_Ahead_Of_Battle();
	if (S.Project.Text().Bytes() != prepared_bytes) {
		if (!was_ahead && S.Project.Undo_Name().empty() && S.Project.Redo_Name().empty()) {
			S.Project = MapLogic::Project(prepared_bytes);
		} else {
			MapText::Document const prep(prepared_bytes);
			auto const title = prep.Get("Basic", "Name");
			S.Project.Change("Save map", [&](MapText::Document & doc) {
				if (title.has_value()) doc.Set("Basic", "Name", *title);
				doc.Set("Basic", "Official", "no");
				doc.Remove_Section("Digest");
			});
		}
	}
	S.Project.Mark_Saved();
	if (!was_ahead && keep_battle_sync) {
		S.Project.Mark_Battle();
		S.BattleBytes = S.Project.Text().Bytes();
	}
	Refresh_Lists();
}


bool Has_Pending_Pick()
{
	return S.HasPendingPick;
}


Request Take_Pending_Pick()
{
	S.HasPendingPick = false;
	return std::exchange(S.PendingPick, {});
}


void Finish_Pick(Answer const & answer)
{
	S.PendingAnswer = answer;
	S.HasPendingAnswer = true;
}


bool Take_Pending_Look_At(MapLogic::Place & at)
{
	if (!S.HasPendingLookAt) return false;
	at = S.PendingLookAt;
	S.HasPendingLookAt = false;
	return true;
}

}


namespace LivePlay {

// Test only (hidden runs): opens the scripting page over the held battle without running its blocking modal loop,
// lets the caller drive controls (Shot_Click, Shot_Key, Shot_Text) and take PNG stills, then closes it cleanly.
bool Shot_Scripting(std::function<void(LogicPageClass &, std::function<bool(char const *)> const &)> const & drive)
{
	if (!Active() || !MapSession::Is_Open() || !Shell_Dialogs_Available()) return false;
	bool const saved_focus = GameInFocus;
	SpecialDialogType const saved_dialog = SpecialDialog;
	GameInFocus = true;
	SpecialDialog = SDLG_SCRIPTING;

	Video_Hold_Cloud_Overlay(true);
	Pause_Scenario();
	if (Camera_Zoom() > 1.0f) {
		Video_Present_Playfield();
	}
	Video_Set_Zoom_Popup(true);

	LogicPageClass page;
	page.Deliver_Map_Answer();
	page.Begin();
	for (int step = 0; step < 22; ++step) {
		page.Step();
		Sleep(17);
	}

	auto const shoot = [&page](char const * name) -> bool {
		if (!name || !name[0] || Holo_Shot_Folder() == nullptr) return false;
		for (int step = 0; step < 4; ++step) {
			page.Step();
			Sleep(17);
		}
		std::string const path = std::string(Holo_Shot_Folder()) + "\\" + name + ".png";
		bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
		for (int step = 0; step < 8; ++step) {
			page.Step();
			Sleep(17);
		}
		bool const written = Backend_Wait_Screenshots(5000);
		DebugString("LivePlay shot: %s %s\n", name, asked && written ? "saved" : "FAILED");
		return asked && written;
	};

	if (drive) drive(page, shoot);

	page.End();
	Video_Set_Zoom_Popup(false);
	Resume_Scenario();
	Video_Hold_Cloud_Overlay(false);
	SpecialDialog = saved_dialog;
	GameInFocus = saved_focus;
	Scripting_Closed();
	return true;
}

}
