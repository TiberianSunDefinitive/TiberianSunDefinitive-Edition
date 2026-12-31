// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "mapfile.h"
#include "mapname.h"

#include "addon.h"
#include "campaign.h"
#include "ccfile.h"
#include "ccmapini.h"
#include "cdfile.h"
#include "gamedirs.h"
#include "globals.h"
#include "ini.h"
#include "lobbyrules.h"
#include "mixfile.h"
#include "session.h"
#include "stockmissions.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace MapFile {

namespace {

unsigned TempSequence = 0;


bool Path_Exists(std::string const & path)
{
	return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}


bool Is_Directory(std::string const & path)
{
	DWORD const attrs = GetFileAttributesA(path.c_str());
	return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}


bool Ensure_Directory_Tree(std::string const & folder)
{
	if (folder.empty()) return false;
	std::size_t pos = 0;
	if (folder.size() >= 2 && folder[1] == ':') {
		pos = (folder.size() >= 3 && (folder[2] == '\\' || folder[2] == '/')) ? 3 : 2;
	} else if (folder[0] == '\\' || folder[0] == '/') {
		pos = 1;
	}
	while (pos <= folder.size()) {
		std::size_t const next = folder.find_first_of("\\/", pos);
		std::string const partial = (next == std::string::npos) ? folder : folder.substr(0, next);
		if (!partial.empty() && !Is_Directory(partial)) {
			if (!CreateDirectoryA(partial.c_str(), NULL) && !Is_Directory(partial)) return false;
		}
		if (next == std::string::npos) break;
		pos = next + 1;
	}
	return Is_Directory(folder);
}


std::string Full_Directory_Key(std::string const & dir)
{
	char full[MAX_PATH] = {};
	DWORD const len = GetFullPathNameA(dir.empty() ? "." : dir.c_str(), MAX_PATH, full, NULL);
	std::string out = (len > 0 && len < MAX_PATH) ? std::string(full, len) : dir;
	while (out.size() > 3 && (out.back() == '\\' || out.back() == '/')) out.pop_back();
	return out;
}


bool Same_Directory(std::string const & a, std::string const & b)
{
	return _stricmp(Full_Directory_Key(a).c_str(), Full_Directory_Key(b).c_str()) == 0;
}


bool In_Any_Archive(std::string_view name)
{
	if (name.empty()) return false;
	// MixFileClass::Offset uppercases its argument in place via strupr (mixfile.cpp:750).
	std::string copy(name);
	return MixFileClass::Offset(copy.data());
}


void Collect_Packet_Maps(char const * packet, std::vector<std::string> & names)
{
	CCFileClass file(packet);
	if (!file.Is_Available()) return;

	INIClass ini;
	ini.Load(file);
	int const count = ini.Entry_Count("MultiMaps");
	for (int i = 0; i < count; ++i) {
		char buf[128] = {};
		if (ini.Get_String("MultiMaps", ini.Get_Entry("MultiMaps", i), "", buf, sizeof(buf)) > 0) {
			names.emplace_back(buf);
		}
	}
}


std::vector<std::string> Collect_Stock_Names()
{
	std::vector<std::string> names;
	for (auto const & group : StockMissions::Maps) {
		for (char const * mission : group) names.emplace_back(mission);
	}
	for (int i = 0; i < Campaigns.Count(); ++i) {
		if (Campaigns[i] != nullptr && Campaigns[i]->ScenarioName[0] != '\0') {
			names.emplace_back(Campaigns[i]->ScenarioName);
		}
	}
	for (int i = 0; i < Session.Scenarios.Count(); ++i) {
		if (Session.Scenarios[i] != nullptr && Session.Scenarios[i]->Get_Official()) {
			names.emplace_back(Session.Scenarios[i]->Get_Filename());
		}
	}

	Collect_Packet_Maps("MISSIONS.PKT", names);
	for (int addon = int(ADDON_BASE_GAME) + 1; addon < int(ADDON_COUNT); ++addon) {
		char pkt[32];
		std::snprintf(pkt, sizeof(pkt), "MULTI%02d.PKT", addon);
		Collect_Packet_Maps(pkt, names);
	}
	for (std::string const & pkt : Search_Files("*.PKT")) {
		if (_stricmp(pkt.c_str(), "MISSIONS.PKT") != 0) Collect_Packet_Maps(pkt.c_str(), names);
	}
	return names;
}


bool Exists_In_Stock_Folders(std::string_view file_name, std::string const & stem)
{
	for (int i = 0; ; ++i) {
		char const * search = CDFileClass::Search_Path(i);
		if (search == nullptr) break;
		std::string base(search);
		if (!base.empty() && base.back() != '\\' && base.back() != '/' && base.back() != ':') base.push_back('\\');
		if (Path_Exists(base + stem + ".MAP") || Path_Exists(base + stem + ".MPR")) return true;
	}

	std::string const data_dir = Data_Directory_Name();
	if (!data_dir.empty()) {
		if (Path_Exists(data_dir + stem + ".MAP") || Path_Exists(data_dir + stem + ".MPR")
			|| Path_Exists(data_dir + "Maps\\" + stem + ".MAP") || Path_Exists(data_dir + "Maps\\" + stem + ".MPR")) {
			return true;
		}
		if (!Same_Directory(data_dir, User_Directory_Name())) {
			if (Path_Exists(data_dir + std::string(MapName::BATTLE_FOLDER) + std::string(file_name))
				|| Path_Exists(data_dir + std::string(MapName::MISSION_FOLDER) + std::string(file_name))) {
				return true;
			}
		}
	}
	return false;
}


bool Is_Stock_Map(std::string_view file_name, std::vector<std::string> const & stock_names)
{
	if (file_name.empty()) return false;
	if (LobbyRules::Is_Working_File_Name(file_name) || _stricmp(std::string(file_name).c_str(), "spawnmap.ini") == 0) {
		return true;
	}
	if (MapName::Is_Stock_Name(file_name, stock_names)) return true;

	std::string stem(file_name);
	if (stem.size() > 4 && (_stricmp(stem.c_str() + stem.size() - 4, ".map") == 0
		|| _stricmp(stem.c_str() + stem.size() - 4, ".mpr") == 0)) {
		stem.resize(stem.size() - 4);
	}

	if (In_Any_Archive(file_name)
		|| In_Any_Archive(stem + ".MAP")
		|| In_Any_Archive(stem + ".MPR")
		|| In_Any_Archive(std::string(MapName::BATTLE_FOLDER) + std::string(file_name))
		|| In_Any_Archive(std::string(MapName::MISSION_FOLDER) + std::string(file_name))) {
		return true;
	}
	return Exists_In_Stock_Folders(file_name, stem);
}


bool Write_Temp_File(std::string const & path, std::string const & bytes)
{
	HANDLE const handle = CreateFileA(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
	if (handle == INVALID_HANDLE_VALUE) return false;

	std::size_t written_total = 0;
	bool ok = true;
	while (written_total < bytes.size()) {
		DWORD const chunk = static_cast<DWORD>(std::min<std::size_t>(bytes.size() - written_total, 1u << 20));
		DWORD written = 0;
		if (!WriteFile(handle, bytes.data() + written_total, chunk, &written, NULL) || written == 0) {
			ok = false;
			break;
		}
		written_total += written;
	}

	LARGE_INTEGER disk_size{};
	if (ok && (written_total != bytes.size() || !GetFileSizeEx(handle, &disk_size)
		|| static_cast<std::uint64_t>(disk_size.QuadPart) != bytes.size())) {
		ok = false;
	}
	if (ok && !FlushFileBuffers(handle)) ok = false;
	if (!CloseHandle(handle)) ok = false;
	if (!ok) DeleteFileA(path.c_str());
	return ok;
}


bool Verify_File_Bytes(std::string const & path, std::string const & expected)
{
	HANDLE const handle = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (handle == INVALID_HANDLE_VALUE) return false;

	LARGE_INTEGER disk_size{};
	if (!GetFileSizeEx(handle, &disk_size) || disk_size.QuadPart < 0
		|| static_cast<std::uint64_t>(disk_size.QuadPart) != expected.size()) {
		CloseHandle(handle);
		return false;
	}

	std::string actual(expected.size(), '\0');
	std::size_t read_total = 0;
	bool ok = true;
	while (read_total < actual.size()) {
		DWORD const chunk = static_cast<DWORD>(std::min<std::size_t>(actual.size() - read_total, 1u << 20));
		DWORD got = 0;
		if (!ReadFile(handle, actual.data() + read_total, chunk, &got, NULL) || got == 0) {
			ok = false;
			break;
		}
		read_total += got;
	}
	CloseHandle(handle);
	return ok && read_total == expected.size() && actual == expected;
}


std::string Make_Temp_Path(std::string const & dest)
{
	DWORD const pid = GetCurrentProcessId();
	for (int attempt = 0; attempt < 32; ++attempt) {
		unsigned const seq = TempSequence++;
		char suffix[32];
		std::snprintf(suffix, sizeof(suffix), ".%lu.%u.tmp", static_cast<unsigned long>(pid), seq);
		std::string candidate = dest + suffix;
		if (candidate.size() < MAX_PATH && !Path_Exists(candidate)) return candidate;
	}
	return {};
}

}


std::string File_Name(std::string_view title)
{
	return MapName::File_Name(title);
}


bool Is_Own(char const * scenario_name)
{
	if (scenario_name == nullptr || scenario_name[0] == '\0') return false;
	auto const bare = MapName::Own_File_Name(scenario_name);
	if (!bare.has_value()) return false;
	return !Is_Stock_Map(*bare, Collect_Stock_Names());
}


Result Save(Kind kind, std::string_view title, std::string const & bytes, bool replace, std::string & scenario_name)
{
	scenario_name.clear();

	auto const encoded = MapName::Encode_Title(title);
	std::string const file_name = MapName::File_Name(title);
	if (!encoded.has_value() || file_name.empty()) return Result::BAD_NAME;

	if (Is_Stock_Map(file_name, Collect_Stock_Names())) return Result::STOCK_NAME;

	auto const prepared = MapName::Prepare_Text(bytes, title);
	if (!prepared.has_value()) return Result::NOT_A_MAP;

	std::string_view const rel_folder = (kind == Kind::MISSION) ? MapName::MISSION_FOLDER : MapName::BATTLE_FOLDER;
	std::string const rel_scenario = std::string(rel_folder) + file_name;
	if (rel_scenario.size() >= _MAX_PATH) return Result::BAD_NAME;

	std::string const rel_dir(rel_folder.substr(0, rel_folder.size() - 1));
	std::string const dir = User_File_Write_Name(rel_dir.c_str());
	std::string const dest = dir + "\\" + file_name;
	std::string const bak = dest + ".bak";
	if (dest.size() >= MAX_PATH || bak.size() >= MAX_PATH) return Result::NO_FOLDER;

	DWORD const attrs = GetFileAttributesA(dest.c_str());
	bool const existed = (attrs != INVALID_FILE_ATTRIBUTES);
	if (existed) {
		if ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) return Result::WRITE_FAILED;
		if (!replace) return Result::EXISTS;
	}

	if (!Ensure_Directory_Tree(dir)) return Result::NO_FOLDER;

	std::string const tmp = Make_Temp_Path(dest);
	if (tmp.empty() || !Write_Temp_File(tmp, *prepared)) return Result::WRITE_FAILED;

	if (!Verify_File_Bytes(tmp, *prepared)) {
		DeleteFileA(tmp.c_str());
		return Result::WRITE_FAILED;
	}

	DWORD const current_attrs = GetFileAttributesA(dest.c_str());
	bool const replacing = (current_attrs != INVALID_FILE_ATTRIBUTES);
	if (replacing) {
		if ((current_attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
			DeleteFileA(tmp.c_str());
			return Result::WRITE_FAILED;
		}
		if (!replace) {
			DeleteFileA(tmp.c_str());
			return Result::EXISTS;
		}
		if (!CopyFileA(dest.c_str(), bak.c_str(), FALSE)) {
			DeleteFileA(tmp.c_str());
			return Result::WRITE_FAILED;
		}
	}

	DWORD const move_flags = MOVEFILE_WRITE_THROUGH | (replacing ? MOVEFILE_REPLACE_EXISTING : 0u);
	if (!MoveFileExA(tmp.c_str(), dest.c_str(), move_flags)) {
		DWORD const err = GetLastError();
		DeleteFileA(tmp.c_str());
		if (!replace && (err == ERROR_ALREADY_EXISTS || err == ERROR_FILE_EXISTS)) return Result::EXISTS;
		return Result::WRITE_FAILED;
	}

	if (!Verify_File_Bytes(dest, *prepared)) {
		if (replacing) CopyFileA(bak.c_str(), dest.c_str(), FALSE);
		else DeleteFileA(dest.c_str());
		return Result::WRITE_FAILED;
	}

	scenario_name = rel_scenario;
	return Result::OK;
}


char const * Text(Result result)
{
	switch (result) {
	case Result::OK: return "Map saved.";
	case Result::BAD_NAME: return "That map name cannot be used.";
	case Result::STOCK_NAME: return "That name belongs to a map that comes with the game.";
	case Result::EXISTS: return "A map with that name already exists.";
	case Result::NO_FOLDER: return "Could not create the custom maps folder.";
	case Result::WRITE_FAILED: return "Could not write the map file.";
	case Result::NOT_A_MAP: return "The data is not a valid map.";
	}
	return "Could not save the map.";
}


std::vector<std::string> Own_Missions()
{
	std::vector<std::string> const stock_names = Collect_Stock_Names();
	std::vector<std::string> result;
	for (std::string const & name : Search_Files("Maps\\Custom\\Missions\\*.MAP")) {
		// Reject 8.3 wildcard matches (such as .map2) and unsafe or stock names.
		std::string scenario = std::string(MapName::MISSION_FOLDER) + name;
		auto const bare = MapName::Own_File_Name(scenario);
		if (!bare.has_value() || Is_Stock_Map(*bare, stock_names)) continue;
		if (bare->size() <= 4 || _stricmp(std::string(*bare).c_str() + bare->size() - 4, ".map") != 0) continue;

		CCFileClass file(scenario.c_str());
		INIClass ini;
		if (!Load_Map_INI_Header(file, ini, false) || !ini.Is_Present("Map")) continue;
		result.push_back(std::move(scenario));
	}
	return result;
}

}
