/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "modemaps.h"

#include "_keyboar.h"
#include "addon.h"
#include "_map.h"
#include "building.h"
#include "builtype.h"
#include "ccfile.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "gamemode.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "init.h"
#include "keyboard.h"
#include "mainopt.h"
#include "mapgen.h"
#include "maptrial.h"
#include "mplayer.h"
#include "overlayhost.h"
#include "overlay.h"
#include "preview.h"
#include "rawfile.h"
#include "scenario.h"
#include "session.h"
#include "shellload.h"
#include "shellscreen.h"
#include "spawner.h"
#include "terrain.h"
#include "terrtype.h"
#include "win.h"
#include "worlddom.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>


namespace {

HANDLE _StopEvent = nullptr;
HANDLE _WorkerProcess = nullptr;
HANDLE _Parent = nullptr;
HANDLE _BatchMutex = nullptr;

std::wstring Stop_Name(DWORD parent, DWORD token)
{
	return L"Local\\OpenTS.PreviewStop." + std::to_wstring(parent) + L"." + std::to_wstring(token);
}


// A worker stopped from outside in the middle of a map leaves that map's trial mark behind, and two marks bar a map
// from previews for good (maptrial.h). The mark is meant for maps that stop the game by themselves, so a fresh one of
// this worker is taken back here. One older than a minute stays: its map may be what the worker got stuck on.
void Forget_Interrupted_Trial(void)
{
	unsigned long long const stuck_after = 60ull * 10000000ull;
	auto const ticks = [](FILETIME const & time) {
		return((static_cast<unsigned long long>(time.dwHighDateTime) << 32) | time.dwLowDateTime);
	};
	FILETIME started, ended, kernel, user;
	DWORD result = 0;
	if (!GetExitCodeProcess(_WorkerProcess, &result) || result != ERROR_CANCELLED
		|| !GetProcessTimes(_WorkerProcess, &started, &ended, &kernel, &user)) return;
	FILETIME now;
	GetSystemTimeAsFileTime(&now);

	WIN32_FIND_DATAW found;
	HANDLE const search = FindFirstFileW(L"Cache\\Previews\\*.try", &found);
	if (search == INVALID_HANDLE_VALUE) return;
	do {
		if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 || found.nFileSizeHigh || !found.nFileSizeLow) continue;
		auto const changed = ticks(found.ftLastWriteTime);
		if (changed < ticks(started) || changed > ticks(ended) || changed + stuck_after <= ticks(now)) continue;
		std::wstring const path = std::wstring(L"Cache\\Previews\\") + found.cFileName;
		HANDLE const file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
		if (file == INVALID_HANDLE_VALUE) continue;
		LARGE_INTEGER pos;
		pos.QuadPart = found.nFileSizeLow - 1;
		if (SetFilePointerEx(file, pos, nullptr, FILE_BEGIN)) SetEndOfFile(file);
		CloseHandle(file);
	} while (FindNextFileW(search, &found));
	FindClose(search);
}


/*
**	The conversions modes can register. A mode converts when one of these applies to it, and the
**	first that applies is the one used, in matches and in the cache alike.
*/
struct ConversionType
{
	char const * Name;
	bool (*Applies)(GameModeType const & mode);
	int (*Convert)(void);		// Changes the map just read; returns what it placed.
	int Version;				// Raise whenever Convert gives a different map from the same input.
};

bool Is_Derrick_Economy(GameModeType const & mode)
{
	return(mode.DerrickEconomy);
}

ConversionType const _Conversions[] = {
	{"Tiberium to Tiberium Spikes", Is_Derrick_Economy, Convert_Tiberium_To_Spikes, 2},
};

// Raise when the layout of the cache files changes.
int const FORMAT_VERSION = 1;

char const * const MAPS = "Maps";
char const * const MODEMAP = "ModeMap";
char const * const STRUCTURES = "Structures";		// BuildingClass::INI_NAME

ConversionType const * Conversion_For(GameModeType const & mode)
{
	for (ConversionType const & conversion : _Conversions) {
		if (conversion.Applies(mode)) return(&conversion);
	}
	return(nullptr);
}

ConversionType const * Conversion_For(int mode)
{
	if (mode <= 0 || mode >= GameModes::Count()) return(nullptr);
	return(Conversion_For(GameModes::At(mode)));
}


typedef unsigned long long HashType;
HashType const HASH_START = 0xCBF29CE484222325ull;

HashType Hash(HashType hash, void const * data, size_t length)
{
	unsigned char const * bytes = (unsigned char const *)data;
	for (size_t index = 0; index < length; index++) {
		hash ^= bytes[index];
		hash *= 0x100000001B3ull;
	}
	return(hash);
}

HashType Hash_Int(HashType hash, long long value)
{
	return(Hash(hash, &value, sizeof(value)));
}

HashType Hash_Text(HashType hash, char const * text)
{
	return(Hash(hash, text, strlen(text) + 1));
}


bool Read_File(char const * filename, std::vector<unsigned char> & bytes)
{
	bytes.clear();
	CCFileClass file(filename);
	if (!file.Is_Available() || !file.Open(FileClass::READ)) return(false);
	int size = file.Size();
	if (size > 0) {
		bytes.resize(size);
		size = file.Read(bytes.data(), size);
		bytes.resize(std::max(size, 0));
	}
	file.Close();
	return(true);
}


// The quick check on a map file: its size, and its time when it is a loose file. Unchanged
// means unchanged contents without reading them.
bool File_Stamp(char const * filename, long & size, HashType & time)
{
	CCFileClass file(filename);
	if (!file.Is_Available() || !file.Open(FileClass::READ)) return(false);
	size = file.Size();
	file.Close();

	// The file object's name is where the map was found, which for one kept with the player's
	// files or on a search path is not the name asked for.
	time = 0;
	WIN32_FILE_ATTRIBUTE_DATA info;
	char const * found = file.File_Name();
	if (found != nullptr && GetFileAttributesExA(found, GetFileExInfoStandard, &info)) {
		time = ((HashType)info.ftLastWriteTime.dwHighDateTime << 32) | info.ftLastWriteTime.dwLowDateTime;
	}
	return(true);
}


std::string Clean_Name(char const * text, bool strip_extension)
{
	char const * base = text;
	for (char const * scan = text; *scan != '\0'; scan++) {
		if (*scan == '\\' || *scan == '/') base = scan + 1;
	}
	std::string name = base;
	if (strip_extension) {
		size_t dot = name.find_last_of('.');
		if (dot != std::string::npos && dot > 0) name.erase(dot);
	}
	for (char & ch : name) {
		ch = (char)toupper((unsigned char)ch);
		if (!isalnum((unsigned char)ch) && ch != '_' && ch != '-') ch = '_';
	}
	if (name.empty()) name = "MAP";
	return(name.substr(0, 64));
}


// A map's key in the index. Two file names can clean to the same text, so the key carries a
// hash of the name as it was.
std::string Index_Key(char const * filename)
{
	HashType hash = HASH_START;
	for (char const * scan = filename; *scan != '\0'; scan++) {
		unsigned char const ch = (unsigned char)toupper((unsigned char)*scan);
		hash = Hash(hash, &ch, 1);
	}
	char tail[12];
	snprintf(tail, sizeof(tail), "_%08x", (unsigned)(hash ^ (hash >> 32)));
	return(Clean_Name(filename, false) + tail);
}


std::string Mode_Folder(int mode)
{
	return(std::string("Cache\\ModeMaps\\") + Clean_Name(GameModes::At(mode).ID, false));
}


/*
**	What a mode's conversion depends on besides the map: the conversion's version, the preview
**	renderer's, the cache layout and the mode's rule overlay files. Any change to one of them
**	changes every key, so every converted map is made again.
*/
HashType Conversion_Stamp(int mode)
{
	static std::map<int, HashType> _stamps;
	auto found = _stamps.find(mode);
	if (found != _stamps.end()) return(found->second);

	ConversionType const * conversion = Conversion_For(mode);
	GameModeType const & type = GameModes::At(mode);
	HashType stamp = HASH_START;
	stamp = Hash_Int(stamp, FORMAT_VERSION);
	stamp = Hash_Int(stamp, MapPreviewClass::Cache_Version());
	stamp = Hash_Int(stamp, conversion != nullptr ? conversion->Version : 0);
	stamp = Hash_Text(stamp, type.ID);

	char list[sizeof(type.RulesOverlay)];
	snprintf(list, sizeof(list), "%s", type.RulesOverlay);
	for (char * name = strtok(list, ", "); name != nullptr; name = strtok(nullptr, ", ")) {
		std::vector<unsigned char> bytes;
		stamp = Hash_Text(stamp, name);
		if (Read_File(name, bytes)) {
			stamp = Hash(stamp, bytes.data(), bytes.size());
		}
	}
	_stamps[mode] = stamp;
	return(stamp);
}


enum StatusType {
	STATUS_DONE,		// The map file and its preview are both current.
	STATUS_PREVIEW,		// Only the preview: the map file did not convert to the same map again.
	STATUS_FAILED		// The map could not be loaded; tried again only once it or the conversion changes.
};

struct EntryType
{
	long Size = 0;
	HashType Time = 0;
	HashType Source = 0;		// Hash of the map file's contents.
	HashType Stamp = 0;			// Conversion_Stamp when it was made.
	HashType Converted = 0;		// State_Digest of the converted map.
	int Status = STATUS_FAILED;
	std::string Base;			// The file name part of the cache files.

	std::string Stem(std::string const & folder) const
	{
		char key[24];
		snprintf(key, sizeof(key), "%016llx", Hash_Int(Source, (long long)Stamp));
		return(folder + "\\" + Base + "_" + key);
	}
};


// Each mode's index of converted maps, keyed by the map's file name in capitals.
struct IndexType
{
	bool Loaded = false;
	FILETIME Modified = {};
	std::map<std::string, EntryType> Entries;
};

std::map<int, IndexType> _Indexes;

IndexType & Index_For(int mode)
{
	IndexType & index = _Indexes[mode];
	if (index.Loaded && ModeMaps::Is_Worker()) return(index);

	std::string path = Mode_Folder(mode) + "\\index.ini";
	WIN32_FILE_ATTRIBUTE_DATA info = {};
	if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &info)) return(index);
	if (index.Loaded && CompareFileTime(&info.ftLastWriteTime, &index.Modified) == 0) return(index);
	RawFileClass file(path.c_str());
	CCINIClass ini;
	if (!ini.Load(file, false)) return(index);
	index.Loaded = true;
	index.Modified = info.ftLastWriteTime;
	index.Entries.clear();

	int const count = ini.Entry_Count(MAPS);
	for (int item = 0; item < count; item++) {
		char const * name = ini.Get_Entry(MAPS, item);
		if (name == nullptr) continue;
		char value[256];
		ini.Get_String(MAPS, name, "", value, sizeof(value));
		EntryType entry;
		char base[80] = "";
		if (sscanf(value, "%ld,%llx,%llx,%llx,%llx,%d,%79s", &entry.Size, &entry.Time, &entry.Source, &entry.Stamp, &entry.Converted, &entry.Status, base) == 7) {
			// The name goes into the paths written and deleted, so an index edited by hand must
			// not be able to point them outside the folder.
			if (Clean_Name(base, false) != base) continue;
			entry.Base = base;
			index.Entries[name] = entry;
		}
	}
	return(index);
}


void Save_Index(int mode)
{
	IndexType & index = _Indexes[mode];
	index.Loaded = true;
	std::string folder = Mode_Folder(mode);
	CreateDirectoryA("Cache", NULL);
	CreateDirectoryA("Cache\\ModeMaps", NULL);
	CreateDirectoryA(folder.c_str(), NULL);

	std::string const path = folder + "\\index.ini";
	if (index.Entries.empty()) {
		DeleteFileA(path.c_str());
		index.Modified = {};
		return;
	}

	CCINIClass ini;
	for (auto const & pair : index.Entries) {
		EntryType const & entry = pair.second;
		char value[256];
		snprintf(value, sizeof(value), "%ld,%016llx,%016llx,%016llx,%016llx,%d,%s", entry.Size, entry.Time, entry.Source, entry.Stamp, entry.Converted, entry.Status, entry.Base.c_str());
		ini.Put_String(MAPS, pair.first.c_str(), value);
	}
	std::string const tmp = path + "." + std::to_string(GetCurrentProcessId()) + ".tmp";
	RawFileClass file(tmp.c_str());
	bool const saved = ini.Save(file, false) > 0;
	file.Close();
	// A picker reading the previous index briefly holds a handle without delete sharing.
	for (int attempt = 0; saved && attempt < 5; ++attempt) {
		if (MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
			WIN32_FILE_ATTRIBUTE_DATA info = {};
			if (GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &info)) {
				index.Modified = info.ftLastWriteTime;
			}
			return;
		}
		DWORD const err = GetLastError();
		if (!ModeMaps::Is_Worker() || (err != ERROR_SHARING_VIOLATION && err != ERROR_ACCESS_DENIED)) break;
		Sleep(10);
	}
	DeleteFileA(tmp.c_str());
}


bool File_Exists(std::string const & path)
{
	return(GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES);
}


void Delete_Files(int mode, EntryType const & entry)
{
	std::string stem = entry.Stem(Mode_Folder(mode));
	DeleteFileA((stem + ".map").c_str());
	DeleteFileA((stem + ".pvw").c_str());
}


/*
**	Keeps the mode's folder from growing: the copies of maps that are no longer listed go, and
**	so does any converted map or preview in the folder that no entry of the index owns.
*/
void Prune(int mode)
{
	IndexType & index = Index_For(mode);
	std::string const folder = Mode_Folder(mode);

	std::set<std::string> listed;
	for (int item = 0; item < Session.Scenarios.Count(); item++) {
		char const * filename = Session.Scenarios[item]->Get_Filename();
		if (filename != nullptr) listed.insert(Index_Key(filename));
	}

	bool changed = false;
	bool const firestorm_hidden = Addon_Installed(ADDON_FIRESTORM) && !Addon_Enabled(ADDON_FIRESTORM);
	std::set<std::string> owned;
	for (auto entry = index.Entries.begin(); entry != index.Entries.end(); ) {
		if (listed.count(entry->first) == 0 && !firestorm_hidden && !CCFileClass(entry->first.c_str()).Is_Available()) {
			Delete_Files(mode, entry->second);
			entry = index.Entries.erase(entry);
			changed = true;
		} else {
			std::string stem = entry->second.Stem(folder);
			for (char & ch : stem) ch = (char)tolower((unsigned char)ch);
			owned.insert(stem);
			++entry;
		}
	}
	if (changed) Save_Index(mode);

	WIN32_FIND_DATAA found;
	HANDLE handle = FindFirstFileA((folder + "\\*").c_str(), &found);
	if (handle == INVALID_HANDLE_VALUE) return;
	do {
		std::string const name = found.cFileName;
		size_t const dot = name.find_last_of('.');
		if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 || dot == std::string::npos || dot < 17) continue;
		if (stricmp(name.c_str() + dot, ".map") != 0 && stricmp(name.c_str() + dot, ".pvw") != 0) continue;

		// Only files named as the batch names them, <MAP>_<16 hex digits>, are its to delete.
		bool ours = name[dot - 17] == '_';
		for (size_t at = dot - 16; ours && at < dot; at++) {
			ours = isxdigit((unsigned char)name[at]) != 0;
		}
		std::string stem = folder + "\\" + name.substr(0, dot);
		for (char & ch : stem) ch = (char)tolower((unsigned char)ch);
		if (ours && owned.count(stem) == 0) {
			DeleteFileA((folder + "\\" + name).c_str());
		}
	} while (FindNextFileA(handle, &found));
	FindClose(handle);
}


/*
**	Is the mode's converted copy of the map current? The file's size and time are compared first;
**	only when they differ are its contents read. When the contents turn out unchanged, the entry
**	takes the new size and time.
*/
bool Is_Current(int mode, char const * filename, bool may_read)
{
	IndexType & index = Index_For(mode);
	auto found = index.Entries.find(Index_Key(filename));
	if (found == index.Entries.end()) return(false);
	EntryType & entry = found->second;
	if (entry.Stamp != Conversion_Stamp(mode)) return(false);

	long size = 0;
	HashType time = 0;
	if (!File_Stamp(filename, size, time)) return(false);
	if (size != entry.Size || time != entry.Time) {
		if (!may_read) return(false);
		std::vector<unsigned char> bytes;
		if (!Read_File(filename, bytes) || Hash(HASH_START, bytes.data(), bytes.size()) != entry.Source) return(false);
		entry.Size = size;
		entry.Time = time;
		Save_Index(mode);
	}

	if (entry.Status == STATUS_FAILED) return(true);
	std::string stem = entry.Stem(Mode_Folder(mode));
	if (!File_Exists(stem + ".pvw")) return(false);
	return(entry.Status != STATUS_DONE || File_Exists(stem + ".map"));
}


/*
**	A digest of what a conversion decides: every cell's overlay, every terrain object, and every
**	building of a passive house (neutral and special), which is where conversions put what they
**	place. Terrain and buildings are sorted, so the order a map file lists them in does not count.
*/
HashType State_Digest(void)
{
	HashType hash = HASH_START;
	Map.Reset_Iterator();
	for (CellClass * cellptr = Map.Iterate(); cellptr != nullptr; cellptr = Map.Iterate()) {
		int const values[4] = {cellptr->CellID.X, cellptr->CellID.Y, (int)cellptr->Overlay, (int)cellptr->OverlayData};
		hash = Hash(hash, values, sizeof(values));
	}

	std::vector<std::pair<int, std::string>> things;
	for (int index = 0; index < Terrains.Count(); index++) {
		TerrainClass const * terrain = Terrains[index];
		if (terrain == nullptr || terrain->IsInLimbo || !terrain->IsActive || terrain->Class == nullptr) continue;
		Cell const cell = terrain->Get_Cell();
		things.emplace_back(cell.X + cell.Y * 1000, (char const *)terrain->Class->IniName);
	}
	std::sort(things.begin(), things.end());
	for (auto const & thing : things) {
		hash = Hash_Int(hash, thing.first);
		hash = Hash_Text(hash, thing.second.c_str());
	}

	things.clear();
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == nullptr || building->IsInLimbo || building->Class == nullptr || building->House == nullptr) continue;
		if (!building->House->Class->IsMultiplayPassive) continue;
		Cell const cell = building->Get_Cell();
		things.emplace_back(cell.X + cell.Y * 1000, std::string((char const *)building->House->Class->IniName) + "," + (char const *)building->Class->IniName);
	}
	std::sort(things.begin(), things.end());
	hash = Hash_Int(hash, (long long)things.size());
	for (auto const & thing : things) {
		hash = Hash_Int(hash, thing.first);
		hash = Hash_Text(hash, thing.second.c_str());
	}
	return(hash);
}


/*
**	The batch. Each map is loaded twice through the match's own loader, in the mode: first the
**	original, whose converted state is written out as a map file with its preview; then that map
**	file, which must convert to the same map again. Only then is the map file kept.
*/
enum PassType {
	PASS_NONE,
	PASS_CAPTURE,
	PASS_VERIFY
};

struct JobType
{
	int Mode = 0;
	std::string Source;			// The map file being converted.
	std::string Stem;			// Where its converted copies go, without the extension.
	bool Captured = false;
	bool Verified = false;
	HashType Converted = 0;
};

PassType _Pass = PASS_NONE;
JobType * _Job = nullptr;
bool _Running = false;


bool Write_Converted_Map(JobType & job, int buildings_before)
{
	if (ModeMaps::Stop_Requested()) return false;
	CCINIClass ini;
	CCFileClass source(job.Source.c_str());
	if (!source.Is_Available() || ini.Load(source, true) == 0) return(false);

	OverlayClass::Write_INI(ini);
	TerrainClass::Write_INI(ini);

	// What the conversion placed is added to the map's own structures, under keys not yet used.
	int next = ini.Entry_Count(STRUCTURES);
	for (int index = buildings_before; index < Buildings.Count(); index++) {
		BuildingClass * building = Buildings[index];
		if (building == nullptr || building->IsInLimbo) continue;
		CCINIClass one;
		building->Write_INI(one);
		char const * key = one.Get_Entry(STRUCTURES, 0);
		if (key == nullptr) continue;
		char value[512];
		one.Get_String(STRUCTURES, key, "", value, sizeof(value));
		char slot[16];
		do {
			snprintf(slot, sizeof(slot), "%d", next++);
		} while (ini.Is_Present(STRUCTURES, slot));
		ini.Put_String(STRUCTURES, slot, value);
	}

	GameModeType const & mode = GameModes::At(job.Mode);
	char name[160];
	ini.Get_String("Basic", "Name", "", name, sizeof(name));
	if (name[0] == '\0') {
		snprintf(name, sizeof(name), "%s", Clean_Name(job.Source.c_str(), true).c_str());
	}
	char titled[240];
	snprintf(titled, sizeof(titled), "%s (%s)", name, mode.Name);
	ini.Put_String("Basic", "Name", titled);

	MapPreviewClass original;
	original.Create_Preview(1, false);
	if (!original.Write_INI(ini)) return false;

	char digest[24];
	snprintf(digest, sizeof(digest), "%016llx", job.Converted);
	ini.Put_String(MODEMAP, "Mode", mode.ID);
	ini.Put_String(MODEMAP, "Source", job.Source.c_str());
	ini.Put_String(MODEMAP, "Converted", digest);

	std::string const path = job.Stem + ".map";
	std::string const tmp = path + "." + std::to_string(GetCurrentProcessId()) + ".tmp";
	RawFileClass file(tmp.c_str());
	bool const saved = ini.Save(file, true) > 0;
	file.Close();
	bool moved = false;
	for (int attempt = 0; saved && attempt < 5 && !ModeMaps::Stop_Requested(); ++attempt) {
		if (MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
			moved = true;
			break;
		}
		DWORD const err = GetLastError();
		if (!ModeMaps::Is_Worker() || (err != ERROR_SHARING_VIOLATION && err != ERROR_ACCESS_DENIED)) break;
		Sleep(10);
	}
	if (!moved) {
		DeleteFileA(tmp.c_str());
		return(false);
	}

	MapPreviewClass full;
	full.Create_Preview();
	return(full.Write_Raw((job.Stem + ".pvw").c_str()));
}


void Loaded_Map_Converted(int buildings_before, ConversionType const * conversion)
{
	if (_Job != nullptr && _Pass == PASS_CAPTURE) {
		_Job->Converted = State_Digest();
		_Job->Captured = Write_Converted_Map(*_Job, buildings_before);
		return;
	}
	if (_Job != nullptr && _Pass == PASS_VERIFY) {
		HashType const digest = State_Digest();
		_Job->Verified = digest == _Job->Converted;
		if (!_Job->Verified) {
			DebugString("Mode maps: %s.map does not convert to the same map again\n", _Job->Stem.c_str());
		}
		return;
	}

	/*
	**	A match: the cached copy of this map, if current, must hold what the match just made of
	**	it. One that does not is thrown away, to be made again.
	*/
	if (conversion == nullptr || Session.Type == GAME_NORMAL || Scen == nullptr) return;
	int const mode = Session.Options.GameMode;
	char const * filename = Scen->ScenarioName;
	if (filename[0] == '\0' || !Is_Current(mode, filename, false)) return;
	IndexType & index = Index_For(mode);
	auto found = index.Entries.find(Index_Key(filename));
	if (found == index.Entries.end() || found->second.Status == STATUS_FAILED) return;
	if (found->second.Converted != State_Digest()) {
		DebugString("Mode maps: the cached %s copy of %s differs from the match's; dropped\n", GameModes::At(mode).ID, filename);
		Delete_Files(mode, found->second);
		index.Entries.erase(found);
		Save_Index(mode);
	}
}

}


void ModeMaps::Start_Worker(void)
{
	if (Is_Worker() || _StopEvent != nullptr || _WorkerProcess != nullptr || Spawner_Is_Requested()) return;
	wchar_t exe[MAX_PATH];
	DWORD const length = GetModuleFileNameW(nullptr, exe, MAX_PATH);
	if (length == 0 || length >= MAX_PATH) return;
	DWORD const parent = GetCurrentProcessId();
	static DWORD _NextToken = 0;
	DWORD const token = ++_NextToken;
	_StopEvent = CreateEventW(nullptr, TRUE, FALSE, Stop_Name(parent, token).c_str());
	if (!_StopEvent) return;

	std::wstring args = L"\"" + std::wstring(exe) + L"\" -BUILD_PREVIEWS " + std::to_wstring(parent) + L" " + std::to_wstring(token);
	auto directory = [&](wchar_t const * option, std::string const & path) -> bool {
		if (path.empty()) return true;
		int const needed = MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, nullptr, 0);
		if (needed <= 1) return false;
		std::wstring wide(static_cast<size_t>(needed), L'\0');
		if (MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, wide.data(), needed) <= 0) return false;
		wide.pop_back();
		args += std::wstring(L" \"") + option + wide + L".\"";
		return true;
	};
	if (!directory(L"-DATADIR=", Data_Directory_Name()) || !directory(L"-USERDIR=", User_Directory_Name())) {
		Stop_Worker();
		return;
	}
	STARTUPINFOW startup = {};
	startup.cb = sizeof(startup);
	startup.dwFlags = STARTF_USESHOWWINDOW;
	startup.wShowWindow = SW_HIDE;
	PROCESS_INFORMATION process = {};
	if (CreateProcessW(exe, args.data(), nullptr, nullptr, FALSE, BELOW_NORMAL_PRIORITY_CLASS | CREATE_NO_WINDOW,
			nullptr, nullptr, &startup, &process)) {
		CloseHandle(process.hThread);
		_WorkerProcess = process.hProcess;
	} else {
		DebugString("Preview worker could not start (%lu)\n", GetLastError());
		Stop_Worker();
	}
}


void ModeMaps::Stop_Worker(void)
{
	if (_StopEvent && !Is_Worker()) {
		SetEvent(_StopEvent);
	}
	if (_WorkerProcess) {
		// A worker inside Init_Game or a map load may not reach its next cancellation point in time.
		if (WaitForSingleObject(_WorkerProcess, 2000) == WAIT_TIMEOUT) {
			if (!TerminateProcess(_WorkerProcess, ERROR_CANCELLED) && GetLastError() != ERROR_ACCESS_DENIED) {
				DebugString("Preview worker termination failed (%lu)\n", GetLastError());
			}
			WaitForSingleObject(_WorkerProcess, INFINITE);
			Forget_Interrupted_Trial();
		}
		CloseHandle(_WorkerProcess);
		_WorkerProcess = nullptr;
	}
	if (_StopEvent) {
		CloseHandle(_StopEvent);
		_StopEvent = nullptr;
	}
	if (_Parent) {
		CloseHandle(_Parent);
		_Parent = nullptr;
	}
	if (_BatchMutex) {
		ReleaseMutex(_BatchMutex);
		CloseHandle(_BatchMutex);
		_BatchMutex = nullptr;
	}
}


bool ModeMaps::Open_Worker(DWORD parent, DWORD token)
{
	Detail::Worker = true;
	SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
	if (parent) {
		_StopEvent = OpenEventW(SYNCHRONIZE, FALSE, Stop_Name(parent, token).c_str());
		_Parent = OpenProcess(SYNCHRONIZE, FALSE, parent);
		if (!_StopEvent || !_Parent) return false;
	}
	// Serialize batches across simultaneous menus, including a worker finishing its last map.
	HANDLE lock = CreateMutexW(nullptr, FALSE, L"Local\\OpenTS.PreviewBatch");
	if (!lock) return false;
	while (!Stop_Requested()) {
		DWORD const result = WaitForSingleObject(lock, 100);
		if (result == WAIT_OBJECT_0 || result == WAIT_ABANDONED) {
			_BatchMutex = lock;
			return true;
		}
		if (result != WAIT_TIMEOUT) break;
	}
	CloseHandle(lock);
	return false;
}


bool ModeMaps::Stop_Requested(void)
{
	return Is_Worker() && ((_StopEvent && WaitForSingleObject(_StopEvent, 0) != WAIT_TIMEOUT)
		|| (_Parent && WaitForSingleObject(_Parent, 0) != WAIT_TIMEOUT));
}


bool ModeMaps::Worker_Running(void)
{
	return(_WorkerProcess != nullptr && WaitForSingleObject(_WorkerProcess, 0) == WAIT_TIMEOUT);
}


bool ModeMaps::Run_Worker(void)
{
	if (Stop_Requested()) return false;
	Prune_Previews();
	GameActive = true;
	Session.Type = GAME_SKIRMISH;
	Session.Read_MultiPlayer_Settings();
	Session.Options.GameMode = 0;
	Prepare_Side_Roster();
	// The expansion's list includes the base game's maps.
	Enable_Addon(ADDON_ANY);
	Set_Required_Addon(Addon_Enabled(ADDON_FIRESTORM) ? ADDON_FIRESTORM : ADDON_BASE_GAME);
	Session.Read_Scenario_Descriptions();
	bool const done = MapPreviewClass::Render_Missing_Previews() && !Stop_Requested() && Build_Missing();
	// Last, because it is the longest: the World Domination Tour's battlefields.
	return WDT_Tour_Render_Missing_Previews(Stop_Requested) && done;
}


bool ModeMaps::Converts(int mode)
{
	return(Conversion_For(mode) != nullptr);
}


int ModeMaps::Convert_Loaded_Map(void)
{
	int const buildings_before = Buildings.Count();
	ConversionType const * conversion = Session.Type != GAME_NORMAL ? Conversion_For(GameModes::Active()) : nullptr;
	int placed = 0;
	if (conversion != nullptr) {
		placed = conversion->Convert();
	}
	Loaded_Map_Converted(buildings_before, conversion);
	return(placed);
}


/// <summary>
/// Converts, for each mode that changes the map, every multiplayer map without a current
/// converted copy. Like the preview batch it loads each map through the game's own loader in a
/// head to head skirmish set up for the purpose, and puts the session back afterwards.
/// </summary>
bool ModeMaps::Build_Missing(void)
{
	if (!Is_Worker()) {
		Start_Worker();
		return false;
	}
	if (_Running || (Session.Type != GAME_SKIRMISH && Session.Type != GAME_NORMAL)) {
		return(true);
	}

	struct WorkType {
		int Mode;
		int Scenario;
	};
	std::vector<WorkType> work;
	for (int mode = 1; mode < GameModes::Count(); mode++) {
		if (Stop_Requested()) return false;
		if (!Converts(mode)) continue;
		if (Session.Scenarios.Count() > 0) Prune(mode);
		for (int index = 0; index < Session.Scenarios.Count(); index++) {
			if (Stop_Requested()) return false;
			char const * filename = Session.Scenarios[index]->Get_Filename();
			if (filename == nullptr || stricmp(filename, RANDOM_MAP_FILE_NAME) == 0 || !CCFileClass(filename).Is_Available()) {
				continue;
			}
			if (!Is_Current(mode, filename, true)) {
				char marker[MAX_PATH] = "";
				MapPreviewClass::Trial_Marker_Path(filename, marker, sizeof(marker));
				if (MapTrial::Is_Blocked(marker)) {
					DebugString("Mode maps: %s skipped, preparing it did not finish before\n", filename);
				} else {
					work.push_back({mode, index});
				}
			}
		}
	}
	if (work.empty()) {
		return(true);
	}

	// Group by theater first so consecutive conversions avoid reloading theater assets.
	std::vector<int> theaters;
	theaters.reserve(work.size());
	for (WorkType const & item : work) {
		if (Stop_Requested()) return false;
		char const * filename = Session.Scenarios[item.Scenario]->Get_Filename();
		theaters.push_back(static_cast<int>(Map_File_Theater(filename)));
	}
	std::vector<size_t> order(work.size());
	for (size_t i = 0; i < order.size(); ++i) order[i] = i;
	std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
		if (theaters[a] != theaters[b]) return theaters[a] < theaters[b];
		return work[a].Mode < work[b].Mode;
	});
	std::vector<WorkType> sorted_work;
	sorted_work.reserve(work.size());
	for (size_t idx : order) sorted_work.push_back(work[idx]);
	work.swap(sorted_work);

	_Running = true;
	DebugString("Mode maps: %d maps to convert\n", (int)work.size());

	GameType const saved_type = Session.Type;
	GameOptionsType const saved_options = Session.Options;
	std::vector<NodeNameType *> saved_players;
	std::vector<NodeNameType *> saved_computers;
	for (int index = 0; index < Session.Players.Count(); index++) saved_players.push_back(Session.Players[index]);
	for (int index = 0; index < Session.Computers.Count(); index++) saved_computers.push_back(Session.Computers[index]);
	Session.Players.Clear();
	Session.Computers.Clear();

	Session.Type = GAME_SKIRMISH;
	Prepare_Side_Roster();

	NodeNameType * human = new NodeNameType;
	strcpy(human->Name, "Player");
	human->Player.House = Session.House;
	human->Player.Color = Session.ColorIdx;
	human->Player.SpawnChoice = -1;
	human->Player.ProcessTime = -1;
	human->Player.IsObserver = false;
	human->Player.AlliesMask = 0;
	Session.Players.Add(human);

	NodeNameType * bot = new NodeNameType;
	strcpy(bot->Name, "Medium Enemy 1");
	bot->Player.Handicap = DIFF_NORMAL;
	bot->Player.House = -1;
	bot->Player.Color = (Session.ColorIdx == 0) ? 1 : 0;
	bot->Player.SpawnChoice = -1;
	bot->Player.ProcessTime = -1;
	bot->Player.IsObserver = false;
	bot->Player.AlliesMask = 0;
	Session.Computers.Add(bot);

	if (Keyboard != nullptr) Keyboard->Clear();

	int const total = (int)work.size();
	int done = 0;
	bool canceled = false;
	for (WorkType const & item : work) {
		if (Stop_Requested()) {
			DebugString("Mode maps: stopped after %d of %d\n", done, total);
			canceled = true;
			break;
		}

		int const mode = item.Mode;
		char const * filename = Session.Scenarios[item.Scenario]->Get_Filename();
		std::string const key = Index_Key(filename);
		std::vector<unsigned char> bytes;
		EntryType entry;
		if (!Read_File(filename, bytes) || !File_Stamp(filename, entry.Size, entry.Time)) {
			done++;
			continue;
		}
		entry.Source = Hash(HASH_START, bytes.data(), bytes.size());
		entry.Stamp = Conversion_Stamp(mode);
		entry.Base = Clean_Name(filename, true);

		std::string const folder = Mode_Folder(mode);
		CreateDirectoryA("Cache", NULL);
		CreateDirectoryA("Cache\\ModeMaps", NULL);
		CreateDirectoryA(folder.c_str(), NULL);

		IndexType & index = Index_For(mode);
		auto old = index.Entries.find(key);
		if (old != index.Entries.end() && old->second.Stem(folder) != entry.Stem(folder)) {
			Delete_Files(mode, old->second);
		}

		JobType job;
		job.Mode = mode;
		job.Source = filename;
		job.Stem = entry.Stem(folder);

		Session.Options = saved_options;
		Session.Options.GameMode = mode;
		Session.Options.AIPlayers = 1;

		_Job = &job;
		_Pass = PASS_CAPTURE;
		DebugString("Mode maps: converting %s for %s\n", filename, GameModes::At(mode).ID);
		// One mark covers both loads, so a map that stops the game on either of them is counted.
		char marker[MAX_PATH] = "";
		MapPreviewClass::Trial_Marker_Path(filename, marker, sizeof(marker));
		CreateDirectoryA("Cache\\Previews", NULL);
		MapTrial::Begin(marker);
		bool const loaded = Read_Scenario(filename);

		if (loaded && job.Captured && !Stop_Requested()) {
			_Pass = PASS_VERIFY;
			std::string const copy = job.Stem + ".map";
			if (!Read_Scenario(copy.c_str())) job.Verified = false;
			if (!job.Verified) DeleteFileA(copy.c_str());
		}
		MapTrial::End(marker);
		_Pass = PASS_NONE;
		_Job = nullptr;

		if (Stop_Requested() && !job.Verified) {
			Delete_Files(mode, entry);
			canceled = true;
			break;
		}
		if (loaded && !job.Captured) {
			// A temporary write failure should not permanently blacklist a valid scenario.
			Delete_Files(mode, entry);
			DebugString("Mode maps: could not publish %s, will retry next time\n", filename);
			done++;
			continue;
		}
		entry.Converted = job.Converted;
		entry.Status = !loaded ? STATUS_FAILED : (job.Verified ? STATUS_DONE : STATUS_PREVIEW);
		if (!loaded) Delete_Files(mode, entry);
		index.Entries[key] = entry;
		Save_Index(mode);
		done++;
	}

	Clear_Vector(&Session.Players);
	Clear_Vector(&Session.Computers);
	for (NodeNameType * node : saved_players) Session.Players.Add(node);
	for (NodeNameType * node : saved_computers) Session.Computers.Add(node);
	Session.Options = saved_options;
	Session.Type = saved_type;
	PlayerPtr = nullptr;

	if (Keyboard != nullptr) Keyboard->Clear();
	_Running = false;
	return(!canceled);
}


bool ModeMaps::Read_Preview(MapPreviewClass & preview, char const * filename, int mode)
{
	if (filename == nullptr || stricmp(filename, RANDOM_MAP_FILE_NAME) == 0 || !Converts(mode) || !Is_Current(mode, filename, false)) {
		return(false);
	}
	IndexType & index = Index_For(mode);
	auto found = index.Entries.find(Index_Key(filename));
	if (found == index.Entries.end() || found->second.Status == STATUS_FAILED) {
		return(false);
	}
	return(preview.Read_Raw((found->second.Stem(Mode_Folder(mode)) + ".pvw").c_str()));
}


bool ModeMaps::Upgrade_Preview(MapPreviewClass & preview, char const * filename, int mode, PreviewSource & source)
{
	if (source == PreviewSource::Converted || !filename || stricmp(filename, RANDOM_MAP_FILE_NAME) == 0) return false;
	if (source == PreviewSource::Cached && !Converts(mode)) return false;
	if (Read_Preview(preview, filename, mode)) {
		source = PreviewSource::Converted;
		return true;
	}
	if (source == PreviewSource::Embedded && preview.Read_Cache(filename)) {
		source = PreviewSource::Cached;
		return true;
	}
	return false;
}
