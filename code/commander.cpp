/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "commander.h"

#include "commanderbinding.h"
#include "commanderrecord.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

namespace Commander {

namespace {

namespace fs = std::filesystem;

enum class Step {
	LOGIN,
	FORGET,
	READ,
	READ_SAVES,
	REVIEW,
	RECHECK,
	WRITE,
	DELETE_SAVE,
	UPLOAD_SAVE,
	DOWNLOAD_SAVE,
	RECHECK_SAVES,
	WRITE_SAVES,
	MEDALS,
	TOTALS
};

enum class Job {SEND, MERGE, RESTORE};

constexpr std::string_view HEX = "0123456789abcdef";
constexpr std::uint32_t MAX_SAVE_FILE_BYTES = 32u * 1024u * 1024u;
constexpr std::uint64_t MAX_CLOUD_SAVES_BYTES = 375ULL * 1024ULL * 1024ULL;	// Epic allows 400 MB and 1,000 files.
constexpr std::size_t MAX_CLOUD_SAVES_FILES = 950;
constexpr std::uint64_t MTIME_SLOP_TICKS = 20'000'000ULL;	// 2 seconds in 100-ns FILETIME units.
constexpr int CHECKPOINT_INTERVAL = 5;	// Starting a match cuts a backup short.
constexpr std::uint64_t ASK_TIMEOUT = 675'000;	// The helper gives up on the browser after 600 seconds.
constexpr std::uint64_t AUTO_LOOK_INTERVAL = 5'000;
constexpr std::uint64_t AUTO_RETRY_DELAY = 600'000;
constexpr std::uint64_t NOTE_TIME = 8'000;
constexpr std::size_t MAX_TITLE_BYTES = 160;
constexpr char SAVES_MANIFEST[] = "OpenTSSavesV1.dat";

char const * const BAD_RESPONSE = "Unexpected reply from the Epic profile helper.";
char const * const CHANGED = "The profile changed meanwhile. Try again.";


std::string Error_Text(std::string_view error)
{
	if (error.starts_with("ERROR SIGNIN ")) return("Epic sign-in did not finish (" + std::string(error.substr(13)) + ").");
	if (error.starts_with("ERROR LINK ")) return("Epic could not link this account (" + std::string(error.substr(11)) + ").");
	if (error == "ERROR KEY") return("This account's backup was made with a different encryption key.");
	if (error == "ERROR CONFIG") return("Epic credentials or encryption key are missing.");
	if (error == "ERROR SDK") return("Could not load the Epic SDK.");
	if (error == "ERROR LOGIN") return("Could not sign in to Epic.");
	if (error == "ERROR STORAGE") return("Could not access Epic Cloud Storage.");
	if (error == "ERROR UNLOCK") return("Could not update Epic portal achievements.");
	if (error == "ERROR STATS") return("Could not update Epic portal stats.");
	if (error == "ERROR LOST") return("The connection to Epic was lost.");
	return(BAD_RESPONSE);
}


bool Ends_With_CI(std::string_view text, std::string_view suffix)
{
	if (text.size() < suffix.size()) return(false);
	auto const tail = text.substr(text.size() - suffix.size());
	for (std::size_t i = 0; i < suffix.size(); ++i) {
		if (std::toupper(static_cast<unsigned char>(tail[i])) != std::toupper(static_cast<unsigned char>(suffix[i]))) {
			return(false);
		}
	}
	return(true);
}


std::string Upper_Ascii(std::string_view text)
{
	std::string out;
	out.reserve(text.size());
	for (char ch : text) out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
	return(out);
}


// The game redraws a missing map preview when its save is loaded, so none are backed up.
bool Is_Preview(std::string_view name)
{
	return(Ends_With_CI(name, ".PRV"));
}


bool Valid_Save_Filename(std::string_view name)
{
	if (name.size() < 5 || name.size() > 56) return(false);
	if (name.find("..") != name.npos) return(false);
	for (char ch : name) {
		bool const ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
			|| (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '-';
		if (!ok) return(false);
	}
	return(Ends_With_CI(name, ".SAV") || Ends_With_CI(name, ".SED") || Is_Preview(name));
}


bool Is_Sav_File(std::string_view name)
{
	return(Ends_With_CI(name, ".SAV"));
}


bool Valid_Hex(std::string_view text, std::size_t length)
{
	return(text.size() == length && text.find_first_not_of(HEX) == text.npos);
}


std::string To_Hex(std::string_view text)
{
	std::string out;
	out.reserve(text.size() * 2);
	for (unsigned char ch : text) {
		out.push_back(HEX[ch >> 4]);
		out.push_back(HEX[ch & 15]);
	}
	return(out);
}


// Decodes a title; false when it is not one this game writes.
bool Parse_Title(std::string_view hex, std::string & out)
{
	out.clear();
	if (hex == "-") return(true);
	if (hex.empty() || hex.size() % 2 || hex.size() > MAX_TITLE_BYTES * 2 || !Valid_Hex(hex, hex.size())) return(false);
	for (std::size_t i = 0; i < hex.size(); i += 2) {
		auto const ch = static_cast<unsigned char>(HEX.find(hex[i]) * 16 + HEX.find(hex[i + 1]));
		out.push_back(static_cast<char>(ch < 32 ? ' ' : ch));
	}
	return(true);
}


std::string Hex_Path(fs::path const & path)
{
	std::error_code ec;
	fs::path const resolved = path.is_absolute() ? path : fs::absolute(path, ec);
	std::wstring const wide = ec ? path.wstring() : resolved.wstring();
	if (wide.empty()) return(std::string());
	int const needed = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
	if (needed <= 0) return(std::string());
	std::string utf8(static_cast<std::size_t>(needed), '\0');
	if (WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), needed, nullptr, nullptr) != needed) {
		return(std::string());
	}
	return(To_Hex(utf8));
}


bool Hash_File_Sha256(fs::path const & path, std::string & hex_out)
{
	hex_out.clear();
	HANDLE const file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
		nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
	if (file == INVALID_HANDLE_VALUE) return(false);

	BCRYPT_ALG_HANDLE alg = nullptr;
	BCRYPT_HASH_HANDLE hash = nullptr;
	bool ok = false;
	if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0) {
		DWORD obj_size = 0;
		DWORD result_len = 0;
		if (BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&obj_size), sizeof(obj_size), &result_len, 0) >= 0
			&& obj_size > 0) {
			std::vector<UCHAR> obj(obj_size);
			if (BCryptCreateHash(alg, &hash, obj.data(), obj_size, nullptr, 0, 0) >= 0) {
				std::array<UCHAR, 65536> buffer;
				ok = true;
				for (;;) {
					DWORD got = 0;
					if (!ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &got, nullptr)) {
						ok = false;
						break;
					}
					if (!got) break;
					if (BCryptHashData(hash, buffer.data(), got, 0) < 0) {
						ok = false;
						break;
					}
				}
				std::array<UCHAR, 32> digest{};
				if (ok && BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) >= 0) {
					hex_out.reserve(64);
					for (UCHAR byte : digest) {
						hex_out.push_back(HEX[byte >> 4]);
						hex_out.push_back(HEX[byte & 15]);
					}
				} else {
					ok = false;
				}
				BCryptDestroyHash(hash);
			}
		}
		BCryptCloseAlgorithmProvider(alg, 0);
	}
	CloseHandle(file);
	return(ok);
}


bool Set_File_Mtime(fs::path const & path, std::uint64_t mtime)
{
	if (!mtime) return(true);
	HANDLE const file = CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
		nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) return(false);
	FILETIME ft{};
	ft.dwLowDateTime = static_cast<DWORD>(mtime & 0xFFFFFFFFULL);
	ft.dwHighDateTime = static_cast<DWORD>(mtime >> 32);
	bool const ok = SetFileTime(file, nullptr, nullptr, &ft) != 0;
	CloseHandle(file);
	return(ok);
}


struct SaveEntry
{
	std::string Name;
	std::string Key;
	std::uint32_t Size = 0;
	std::uint64_t Mtime = 0;
	std::string Sha256;
	std::uint32_t Stored = 0;	// Bytes used in the cloud, or 0 for a copy sent before saves were packed.
	std::string Title;

	std::uint32_t Cloud_Bytes(void) const {return(Stored ? Stored : Size);}
	bool operator==(SaveEntry const &) const = default;
};


bool Newer_First(SaveEntry const & a, SaveEntry const & b)
{
	if (a.Mtime != b.Mtime) return(a.Mtime > b.Mtime);
	return(a.Key < b.Key);
}


SaveSummary Summarize_Saves(std::map<std::string, SaveEntry> const & saves, bool cloud)
{
	SaveSummary out;
	for (auto const & [key, entry] : saves) {
		if (Is_Sav_File(entry.Name)) ++out.Count;
		++out.TotalFiles;
		out.Bytes += cloud ? entry.Cloud_Bytes() : entry.Size;
	}
	return(out);
}


void Scan_Saves_Dir(std::string const & dir, std::map<std::string, SaveEntry> & out)
{
	out.clear();
	if (dir.empty()) return;
	fs::path const root(dir);
	std::wstring const pattern = (root / L"*").wstring();
	WIN32_FIND_DATAW find{};
	HANDLE const handle = FindFirstFileW(pattern.c_str(), &find);
	if (handle == INVALID_HANDLE_VALUE) return;
	do {
		if (find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
		std::string name;
		bool ascii = true;
		for (wchar_t const * p = find.cFileName; *p; ++p) {
			if (*p < 0x20 || *p > 0x7E) {
				ascii = false;
				break;
			}
			name.push_back(static_cast<char>(*p));
		}
		if (!ascii || !Valid_Save_Filename(name) || Is_Preview(name)) continue;
		std::uint64_t const size64 = (static_cast<std::uint64_t>(find.nFileSizeHigh) << 32) | find.nFileSizeLow;
		if (!size64 || size64 > MAX_SAVE_FILE_BYTES) continue;

		SaveEntry entry;
		entry.Name = name;
		entry.Key = Upper_Ascii(name);
		entry.Size = static_cast<std::uint32_t>(size64);
		entry.Mtime = (static_cast<std::uint64_t>(find.ftLastWriteTime.dwHighDateTime) << 32) | find.ftLastWriteTime.dwLowDateTime;
		out[entry.Key] = std::move(entry);
	} while (FindNextFileW(handle, &find));
	FindClose(handle);
}


bool Write_Manifest_File(fs::path const & path, std::map<std::string, SaveEntry> const & saves, std::string_view token)
{
	if (!Valid_Hex(token, 32) || token.find_first_not_of('0') == token.npos) return(false);
	std::ofstream out(path, std::ios::binary | std::ios::trunc);
	if (!out) return(false);
	out << "OpenTSSaves3 " << token << '\n';
	for (auto const & [key, entry] : saves) {
		if (!Valid_Save_Filename(entry.Name) || !entry.Size || entry.Size > MAX_SAVE_FILE_BYTES || !Valid_Hex(entry.Sha256, 64)) {
			return(false);
		}
		out << "F " << entry.Name << ' ' << entry.Size << ' ' << entry.Mtime << ' ' << entry.Sha256 << ' ' << entry.Stored
			<< ' ' << (entry.Title.empty() ? "-" : To_Hex(entry.Title)) << '\n';
	}
	out.flush();
	return(static_cast<bool>(out));
}


bool Parse_Manifest_File(fs::path const & path, std::string_view token, std::map<std::string, SaveEntry> & out)
{
	out.clear();
	if (!Valid_Hex(token, 32) || token.find_first_not_of('0') == token.npos) return(false);
	std::ifstream in(path, std::ios::binary);
	if (!in) return(false);
	std::string line;
	if (!std::getline(in, line)) return(false);
	if (!line.empty() && line.back() == '\r') line.pop_back();
	bool const titled = line == "OpenTSSaves3 " + std::string(token);
	bool const packed = titled || line == "OpenTSSaves2 " + std::string(token);
	if (!packed && line != "OpenTSSaves1 " + std::string(token)) return(false);

	while (std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (line.empty()) continue;
		std::istringstream parts(line);
		std::string tag, name, size_s, mtime_s, sha, extra;
		std::string stored_s = "0";
		std::string title_s = "-";
		std::string title;
		if (!(parts >> tag >> name >> size_s >> mtime_s >> sha) || (packed && !(parts >> stored_s))
			|| (titled && !(parts >> title_s)) || (parts >> extra)) return(false);
		if (tag != "F" || !Valid_Save_Filename(name) || !Valid_Hex(sha, 64) || !Parse_Title(title_s, title)) return(false);
		std::uint32_t size = 0;
		std::uint64_t mtime = 0;
		std::uint32_t stored = 0;
		auto const r1 = std::from_chars(size_s.data(), size_s.data() + size_s.size(), size);
		auto const r2 = std::from_chars(mtime_s.data(), mtime_s.data() + mtime_s.size(), mtime);
		if (r1.ec != std::errc{} || r1.ptr != size_s.data() + size_s.size() || !size || size > MAX_SAVE_FILE_BYTES) return(false);
		if (r2.ec != std::errc{} || r2.ptr != mtime_s.data() + mtime_s.size()) return(false);
		auto const r3 = std::from_chars(stored_s.data(), stored_s.data() + stored_s.size(), stored);
		if (r3.ec != std::errc{} || r3.ptr != stored_s.data() + stored_s.size() || stored > size) return(false);
		SaveEntry entry{name, Upper_Ascii(name), size, mtime, sha, stored, title};
		if (!out.emplace(entry.Key, std::move(entry)).second) return(false);
	}
	return(true);
}


// A free name for a cloud save whose own name is taken by another save.
std::string Apart_Name(std::string const & name, std::map<std::string, SaveEntry> const & local, std::map<std::string, SaveEntry> const & remote)
{
	for (int i = 1;; ++i) {
		std::string const out = (i == 1 ? "CLOUD_" : "CLOUD" + std::to_string(i) + "_") + name.substr(name.size() > 40 ? name.size() - 40 : 0);
		if (!local.contains(Upper_Ascii(out)) && !remote.contains(Upper_Ascii(out))) return(out);
	}
}


fs::path Make_Manifest_Path(std::string const & directory)
{
	static std::atomic<unsigned> serial{0};
	unsigned const id = ++serial;
	fs::path const base = directory.empty() ? fs::temp_directory_path() : fs::path(directory);
	return(base / ("OnlineSavesManifest-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(id) + ".tmp"));
}

}


struct Session::Impl
{
	explicit Impl(Services services) : Game(std::move(services))
	{
		ManifestPath = Make_Manifest_Path(Game.Directory);
		Scan_Saves_Dir(Game.SavesDirectory, LocalSaves);
		if (!Game.Active() || !Game.Capture(Here) || !Here.Valid()) {
			Fail("Could not read this profile's local progress.");
		}
	}

	~Impl(void)
	{
		Cleanup_Temp();
	}

	void Cleanup_Temp(void);
	void Read(bool sign_in);
	void Start(Job job);
	void Tick(void);
	void Reply(std::string const & line);
	void Enter_Review(void);
	void Prepare(void);
	void Build_Save_Plan(void);
	fs::path Known_Path(void) const {return(fs::path(Game.Directory) / Game.Name / "CloudSaves.txt");}
	void Load_Known(void);
	void Save_Known(void);
	void List_Restorable(void);
	void Read_Title(SaveEntry & item) const;
	bool Make_Room(SaveEntry const & item);
	void Send_Manifest(void);
	void Write_Manifest(void);
	void Merge_Listed(std::map<std::string, SaveEntry> const & now);
	void Advance(void);
	void Finish(void);
	void Send(Step next, std::string const & command, std::string message);
	void Fail(std::string message);
	bool Unchanged(void) const;

	Services Game;
	Phase State = Phase::IDLE;
	std::string Status;
	std::unique_ptr<Binding> Guard;
	std::unique_ptr<P2P::ProfilePipeInterface> Pipe;
	Step Waiting = Step::LOGIN;
	std::uint64_t Deadline = 0;
	Record Here;
	Record There;
	Record Combined;
	std::string Preview;
	bool Existing = false;
	bool CloudSaved = false;
	bool PortalPartial = false;
	Job Task = Job::SEND;
	std::set<std::string> Chosen;
	std::vector<CloudSave> Missing;
	bool KeepAll = false;
	bool SignIn = false;
	bool Account = false;
	std::string Rejected;	// Why the signed-in account cannot be used.
	std::map<std::string, std::string> Known;	// By key: the hash of the last cloud copy this PC also had.
	std::map<std::string, SaveEntry> Apart;	// By cloud key: the file on this PC that shares its name.
	int KeptApart = 0;
	bool HasRemoteSaves = false;
	bool ManifestDirty = false;
	fs::path ManifestPath;
	std::map<std::string, SaveEntry> LocalSaves;
	std::map<std::string, SaveEntry> RemoteSaves;
	std::map<std::string, SaveEntry> MergedSaves;
	std::map<std::string, SaveEntry> Listed;	// The cloud's index as last read or written here.
	std::vector<SaveEntry> UploadQueue;
	std::vector<SaveEntry> DownloadQueue;
	std::vector<SaveEntry> Evicted;
	std::set<std::string> Matched;	// Cloud copies known to hold the same bytes as the file on this PC.
	fs::path Fetched;
	std::size_t UploadIndex = 0;
	std::size_t DownloadIndex = 0;
	int UploadedFiles = 0;
	int UploadedSavs = 0;
	int RestoredFiles = 0;
	int RestoredSavs = 0;
	int SkippedQuota = 0;
	int Unverified = 0;
	std::vector<std::string> Unlocks;
	std::size_t Next = 0;
	bool SendTotals = false;
};


void Session::Impl::Cleanup_Temp(void)
{
	if (!ManifestPath.empty()) {
		std::error_code ec;
		fs::remove(ManifestPath, ec);
	}
	if (!Fetched.empty()) {
		std::error_code ec;
		fs::remove(Fetched, ec);
		Fetched.clear();
	}
}


void Session::Impl::Fail(std::string message)
{
	State = Phase::FAILED;
	Status = std::move(message);
	Pipe.reset();
	Guard.reset();
	Cleanup_Temp();
}


bool Session::Impl::Unchanged(void) const
{
	Record current;
	return(Game.Active() && Game.Capture(current) && current == Here);
}


void Session::Impl::Read(bool sign_in)
{
	if (State != Phase::IDLE) return;
	if (!Unchanged()) return(Fail(CHANGED));
	Guard = std::make_unique<Binding>();
	if (!Guard->Open(Game.Directory, Game.Name)) return(Fail("Another copy of the game is using Epic Cloud. Try again."));
	SignIn = sign_in;
	Pipe = Game.Open(sign_in);
	if (!Pipe) return(Fail("Epic profile helper is missing."));
	State = Phase::READING;
	Status = "Connecting to Epic...";
	Deadline = Game.Now() + 75000;
}


void Session::Impl::Send(Step next, std::string const & command, std::string message)
{
	if (!Game.Active()) return(Fail(CHANGED));
	if (!Pipe->Send(command)) return(Fail("Could not contact the Epic profile helper."));
	Waiting = next;
	Deadline = Game.Now() + 75000;
	Status = std::move(message);
}


void Session::Impl::Start(Job job)
{
	if (State != Phase::REVIEW) return;
	if (Game.Now() >= Deadline || !Unchanged()) return(Fail(CHANGED));
	Task = job;
	State = Phase::SAVING;
	Send(Step::RECHECK, "READ", "Checking for cloud updates...");
}


void Session::Impl::Enter_Review(void)
{
	State = Phase::REVIEW;
	Waiting = Step::REVIEW;
	List_Restorable();
	Status = "Connected to Epic Cloud.";
	Deadline = Game.Now() + 180000;
}


void Session::Impl::List_Restorable(void)
{
	Missing.clear();
	for (auto const & [key, remote] : RemoteSaves) {
		if (Is_Preview(remote.Name)) continue;
		auto const it = LocalSaves.find(key);
		if (it != LocalSaves.end()) {
			auto const & local = it->second;
			if (local.Mtime + MTIME_SLOP_TICKS >= remote.Mtime) continue;
			std::string sha;
			if (local.Size == remote.Size && Hash_File_Sha256(fs::path(Game.SavesDirectory) / local.Name, sha) && sha == remote.Sha256) continue;
		}
		Missing.push_back({remote.Name, remote.Title, remote.Mtime, remote.Size, it != LocalSaves.end()});
	}
	std::sort(Missing.begin(), Missing.end(), [](CloudSave const & a, CloudSave const & b) {
		return(a.Time != b.Time ? a.Time > b.Time : a.Name < b.Name);
	});
}


void Session::Impl::Read_Title(SaveEntry & item) const
{
	if (Game.Title) item.Title = Game.Title(item.Name).substr(0, MAX_TITLE_BYTES);
}


void Session::Impl::Reply(std::string const & line)
{
	if (line.starts_with("ERROR ")) {
		if (CloudSaved && (Waiting == Step::MEDALS || Waiting == Step::TOTALS)
			&& (line == "ERROR UNLOCK" || line == "ERROR STATS")) {
			PortalPartial = true;
			return(Finish());
		}
		return(Fail(Error_Text(line)));
	}
	switch (Waiting) {
		case Step::LOGIN:
		{
			if (line == "SIGNIN" && SignIn) {
				Status = "Finish signing in to Epic in your web browser, then return here.";
				Deadline = Game.Now() + ASK_TIMEOUT;
				return;
			}
			if (!line.starts_with("READY ")) return(Fail(BAD_RESPONSE));
			auto identity = std::string_view(line).substr(6);
			Account = identity.ends_with(" EPIC");
			if (Account) identity.remove_suffix(5);
			if (SignIn && !Account) return(Fail(BAD_RESPONSE));
			bool const own = Guard->Check(identity, SignIn);
			if (Game.Account) Game.Account(Account && own);
			if (!own) {
				Rejected = (SignIn ? "This profile is linked to another Epic account. Sign in with that one."
					: Account ? "This PC's Epic link belongs to another profile or Epic account."
					: "Sign in to Epic again in Player Profiles.");
				// Only the sign-in just made for this profile: the lobby and the friends use the remembered one too.
				if (!SignIn) return(Fail(Rejected));
				// Remembering it would keep this profile from its own backup.
				return(Send(Step::FORGET, "FORGET", "Signing out of this Epic account..."));
			}
			return(Send(Step::READ, "READ", "Checking Epic Cloud..."));
		}

		case Step::FORGET:
			return(Fail(Rejected));

		case Step::READ:
			if (line.starts_with("PROFILE ")) {
				auto const token = Record_Token(std::string_view(line).substr(8));
				// The player signed in to the account that owns this record, so it may join this profile.
				if (SignIn && token != Guard->Token()) Guard->Adopt(token);
				if (Guard->Token().empty()) return(Fail("Cloud save does not match a local profile on this PC."));
				auto copy = Decode(std::string_view(line).substr(8), Guard->Token());
				if (!copy) {
					if (Game.Account && token != Guard->Token()) Game.Account(false);
					return(Fail("Cloud save is unreadable or belongs to another profile. Sign in to Epic again in Player Profiles."));
				}
				There = std::move(*copy);
				Existing = true;
			} else if (line != "EMPTY") {
				return(Fail(BAD_RESPONSE));
			}
			Preview = line;
			if (!Game.SavesDirectory.empty() && !Guard->Token().empty()) {
				std::string const hex = Hex_Path(ManifestPath);
				if (hex.empty()) return(Fail("Could not prepare cloud backup path."));
				return(Send(Step::READ_SAVES, "DOWNLOAD " + std::string(SAVES_MANIFEST) + " " + hex, "Checking cloud saves..."));
			}
			return(Enter_Review());

		case Step::READ_SAVES:
			if (line == "MISSING") {
				RemoteSaves.clear();
				HasRemoteSaves = false;
				Cleanup_Temp();
				return(Enter_Review());
			}
			if (line != "DOWNLOADED") return(Fail(BAD_RESPONSE));
			if (!Parse_Manifest_File(ManifestPath, Guard->Token(), RemoteSaves)) {
				Cleanup_Temp();
				return(Fail("Cloud save backup index is invalid or belongs to another profile."));
			}
			Cleanup_Temp();
			Listed = RemoteSaves;
			HasRemoteSaves = true;
			return(Enter_Review());

		case Step::RECHECK:
			if (line != Preview || !Unchanged()) return(Fail(CHANGED));
			return(Prepare());

		case Step::WRITE:
			if (line != "SAVED") return(Fail(BAD_RESPONSE));
			CloudSaved = true;
			There = Combined;
			Existing = true;
			return(Advance());

		case Step::DELETE_SAVE:
			if (line == "KEPT") {
				KeepAll = true;
				for (auto const & item : Evicted) MergedSaves[item.Key] = item;
				Evicted.clear();
				ManifestDirty = true;
			} else if (line == "DELETED") {
				Evicted.pop_back();
			} else {
				return(Fail(BAD_RESPONSE));
			}
			RemoteSaves = MergedSaves;
			return(Advance());

		case Step::UPLOAD_SAVE:
		{
			auto & item = UploadQueue[UploadIndex];
			std::string_view const stored = line.starts_with("UPLOADED ") ? std::string_view(line).substr(9) : std::string_view();
			auto const parsed = std::from_chars(stored.data(), stored.data() + stored.size(), item.Stored);
			if (parsed.ec != std::errc{} || parsed.ptr != stored.data() + stored.size() || !item.Stored || item.Stored > item.Size) {
				return(Fail(BAD_RESPONSE));
			}
			++UploadIndex;
			MergedSaves[item.Key] = item;
			Matched.insert(item.Key);
			RemoteSaves = MergedSaves;
			HasRemoteSaves = true;
			ManifestDirty = true;
			++UploadedFiles;
			if (Is_Sav_File(item.Name)) ++UploadedSavs;
			if (UploadIndex < UploadQueue.size() && UploadedFiles % CHECKPOINT_INTERVAL == 0) {
				return(Send_Manifest());
			}
			return(Advance());
		}

		case Step::DOWNLOAD_SAVE:
		{
			auto const & item = DownloadQueue[DownloadIndex++];
			auto const twin = Apart.find(item.Key);
			if (line == "MISSING") {
				MergedSaves.erase(item.Key);
				RemoteSaves = MergedSaves;
				ManifestDirty = true;
				if (twin != Apart.end()) UploadQueue.push_back(twin->second);
				return(Advance());
			}
			if (line != "DOWNLOADED") return(Fail(BAD_RESPONSE));
			std::string actual;
			if (twin != Apart.end()) {
				// The index can be behind its file. The copy is kept as it is, since the cloud's is about to be replaced.
				auto copy = item;
				std::error_code ec;
				auto const size = fs::file_size(Fetched, ec);
				if (ec || !size || size > MAX_SAVE_FILE_BYTES || !Hash_File_Sha256(Fetched, copy.Sha256)) {
					return(Fail("Could not write a restored save."));
				}
				Set_File_Mtime(Fetched, item.Mtime);
				copy.Size = static_cast<std::uint32_t>(size);
				copy.Name = Apart_Name(item.Name, LocalSaves, RemoteSaves);
				copy.Key = Upper_Ascii(copy.Name);
				if (!MoveFileExW(Fetched.c_str(), (fs::path(Game.SavesDirectory) / copy.Name).c_str(), MOVEFILE_WRITE_THROUGH)) {
					return(Fail("Could not write a restored save."));
				}
				Fetched.clear();
				LocalSaves[copy.Key] = copy;
				UploadQueue.push_back(copy);
				UploadQueue.push_back(twin->second);
				++KeptApart;
				return(Advance());
			}
			// An interrupted backup can leave one entry behind its file. That must not block the others.
			if (!Hash_File_Sha256(Fetched, actual) || actual != item.Sha256) {
				++Unverified;
				Cleanup_Temp();
				return(Advance());
			}
			Set_File_Mtime(Fetched, item.Mtime);
			if (!MoveFileExW(Fetched.c_str(), (fs::path(Game.SavesDirectory) / item.Name).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
				return(Fail("Could not write a restored save."));
			}
			Fetched.clear();
			LocalSaves[item.Key] = item;
			Matched.insert(item.Key);
			++RestoredFiles;
			if (Is_Sav_File(item.Name)) ++RestoredSavs;
			return(Advance());
		}

		case Step::RECHECK_SAVES:
			if (line == "DOWNLOADED") {
				std::map<std::string, SaveEntry> now;
				bool const valid = Parse_Manifest_File(ManifestPath, Guard->Token(), now);
				Cleanup_Temp();
				if (!valid) return(Fail("Cloud save backup index is invalid or belongs to another profile."));
				Merge_Listed(now);
			} else if (line != "MISSING") {
				return(Fail(BAD_RESPONSE));
			}
			return(Write_Manifest());

		case Step::WRITE_SAVES:
			if (!line.starts_with("UPLOADED ")) return(Fail(BAD_RESPONSE));
			Cleanup_Temp();
			RemoteSaves = MergedSaves;
			Listed = MergedSaves;
			HasRemoteSaves = true;
			Save_Known();
			return(Advance());

		case Step::MEDALS:
			if (line != "UNLOCKED") return(Fail(BAD_RESPONSE));
			return(Advance());

		case Step::TOTALS:
			if (line != "STORED") return(Fail(BAD_RESPONSE));
			return(Advance());

		case Step::REVIEW:
			return(Fail(BAD_RESPONSE));
	}
}


void Session::Impl::Load_Known(void)
{
	Known.clear();
	std::ifstream in(Known_Path());
	std::string key, sha;
	while (in >> key >> sha) {
		if (Valid_Save_Filename(key) && Valid_Hex(sha, 64)) Known[key] = sha;
	}
}


// Written only once the cloud's index lists these copies, or the next backup would not recognise its own.
void Session::Impl::Save_Known(void)
{
	auto now = Known;
	for (auto const & key : Matched) {
		auto const it = MergedSaves.find(key);
		if (it != MergedSaves.end()) now[key] = it->second.Sha256;
	}
	if (now == Known) return;
	fs::path const path = Known_Path();
	fs::path temp = path;
	temp += ".tmp";
	{
		std::ofstream out(temp, std::ios::trunc);
		for (auto const & [key, sha] : now) out << key << ' ' << sha << '\n';
		if (!out.flush()) return;
	}
	if (MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) Known = std::move(now);
}


void Session::Impl::Build_Save_Plan(void)
{
	Load_Known();
	UploadQueue.clear();
	DownloadQueue.clear();
	UploadIndex = 0;
	DownloadIndex = 0;
	UploadedFiles = 0;
	UploadedSavs = 0;
	RestoredFiles = 0;
	RestoredSavs = 0;
	SkippedQuota = 0;
	ManifestDirty = false;

	Scan_Saves_Dir(Game.SavesDirectory, LocalSaves);
	MergedSaves = RemoteSaves;

	if (Task == Job::RESTORE) {
		for (auto const & [key, remote] : RemoteSaves) {
			if (Chosen.contains(key) && !Is_Preview(remote.Name)) DownloadQueue.push_back(remote);
		}
		return;
	}

	for (auto & [key, local] : LocalSaves) {
		auto const it = RemoteSaves.find(key);
		if (it == RemoteSaves.end()) {
			UploadQueue.push_back(local);
			continue;
		}
		auto const & remote = it->second;
		bool same = local.Size == remote.Size && local.Mtime == remote.Mtime;
		if (!same && local.Size == remote.Size) {
			if (!Hash_File_Sha256(fs::path(Game.SavesDirectory) / local.Name, local.Sha256)) continue;
			same = local.Sha256 == remote.Sha256;
		}
		if (same) {
			Matched.insert(key);
			if (!remote.Stored) {
				UploadQueue.push_back(local);
			} else if (remote.Title.empty()) {
				auto & entry = MergedSaves[key];
				Read_Title(entry);
				if (!entry.Title.empty()) ManifestDirty = true;
			}
		} else if (local.Mtime + MTIME_SLOP_TICKS < remote.Mtime) {
			continue;
		} else if (Known[key] == remote.Sha256) {
			UploadQueue.push_back(local);
		} else {
			// Autosaves have the same names on every PC, so another PC's copy is not replaced before it is safe here.
			auto const kept = std::ranges::find_if(LocalSaves, [&](auto & other) {
				auto & file = other.second;
				return(other.first != key && file.Size == remote.Size
					&& Hash_File_Sha256(fs::path(Game.SavesDirectory) / file.Name, file.Sha256) && file.Sha256 == remote.Sha256);
			});
			if (kept != LocalSaves.end()) {
				UploadQueue.push_back(local);
			} else {
				Apart[key] = local;
				DownloadQueue.push_back(remote);
			}
		}
	}
	std::sort(UploadQueue.begin(), UploadQueue.end(), Newer_First);

	for (auto it = MergedSaves.begin(); it != MergedSaves.end();) {
		if (Is_Preview(it->second.Name)) {
			Evicted.push_back(it->second);
			it = MergedSaves.erase(it);
			ManifestDirty = true;
		} else {
			++it;
		}
	}
}


// Frees cloud space by giving up older copies, but only of files this PC holds unchanged.
bool Session::Impl::Make_Room(SaveEntry const & item)
{
	std::uint64_t bytes = item.Size;
	std::size_t files = 1;
	std::vector<SaveEntry> spare;
	for (auto const & [key, entry] : MergedSaves) {
		if (key == item.Key) continue;
		bytes += entry.Cloud_Bytes();
		++files;
		if (Matched.contains(key) && Newer_First(item, entry)) spare.push_back(entry);
	}
	auto const full = [&]() {return(bytes > MAX_CLOUD_SAVES_BYTES || files > MAX_CLOUD_SAVES_FILES);};
	if (!full()) return(true);
	if (KeepAll) return(false);

	std::sort(spare.begin(), spare.end(), Newer_First);
	while (full() && !spare.empty()) {
		bytes -= spare.back().Cloud_Bytes();
		--files;
		Evicted.push_back(std::move(spare.back()));
		spare.pop_back();
	}
	if (full()) {
		Evicted.clear();
		return(false);
	}
	for (auto const & entry : Evicted) MergedSaves.erase(entry.Key);
	if (!Evicted.empty()) ManifestDirty = true;
	return(true);
}


// Takes over what another PC changed in the index since this one last saw it, except where both did.
void Session::Impl::Merge_Listed(std::map<std::string, SaveEntry> const & now)
{
	auto const find = [](std::map<std::string, SaveEntry> const & saves, std::string const & key) {
		auto const it = saves.find(key);
		return(it == saves.end() ? nullptr : &it->second);
	};
	auto const same = [](SaveEntry const * a, SaveEntry const * b) {return(a && b ? *a == *b : a == b);};
	auto keys = now;
	keys.insert(Listed.begin(), Listed.end());
	for (auto const & [key, entry] : keys) {
		auto const * const before = find(Listed, key);
		auto const * const theirs = find(now, key);
		if (same(before, theirs) || !same(before, find(MergedSaves, key))) continue;
		Matched.erase(key);
		if (theirs) MergedSaves[key] = *theirs;
		else MergedSaves.erase(key);
	}
}


void Session::Impl::Send_Manifest(void)
{
	std::string const hex = Hex_Path(ManifestPath);
	if (hex.empty()) return(Fail("Could not encode backup index path."));
	Send(Step::RECHECK_SAVES, "DOWNLOAD " + std::string(SAVES_MANIFEST) + " " + hex, "Saving cloud backup index...");
}


void Session::Impl::Write_Manifest(void)
{
	ManifestDirty = false;
	if (!Write_Manifest_File(ManifestPath, MergedSaves, Guard->Token())) {
		return(Fail("Could not write cloud backup index."));
	}
	std::string const hex = Hex_Path(ManifestPath);
	if (hex.empty()) return(Fail("Could not encode backup index path."));
	Send(Step::WRITE_SAVES, "UPLOAD " + std::string(SAVES_MANIFEST) + " " + hex, "Saving cloud backup index...");
}


void Session::Impl::Prepare(void)
{
	if (!Guard->Reserve()) return(Fail("Could not bind this profile locally."));
	Combined = There;
	Combined.Merge(Here);
	for (auto const & id : Here.Medals) {
		if (!There.Medals.contains(id)) Unlocks.push_back(id);
	}
	SendTotals = Combined.Totals != There.Totals;
	if (!Game.SavesDirectory.empty()) Build_Save_Plan();
	// Save the combined cloud file first so missing portal achievement/stat definitions never block cloud sync.
	if (!Existing || Combined != There) {
		auto const data = Encode(Combined, Guard->Token());
		if (data.empty()) return(Fail("Could not prepare cloud save data."));
		return(Send(Step::WRITE, "WRITE " + data, "Uploading profile progress..."));
	}
	CloudSaved = true;
	Advance();
}


void Session::Impl::Advance(void)
{
	if (DownloadIndex < DownloadQueue.size()) {
		auto const & item = DownloadQueue[DownloadIndex];
		std::error_code ec;
		fs::create_directories(fs::path(Game.SavesDirectory), ec);
		Fetched = fs::path(Game.SavesDirectory) / (item.Name + ".cloud");
		std::string const hex = Hex_Path(Fetched);
		if (hex.empty()) return(Fail("Could not encode restore save path."));
		return(Send(Step::DOWNLOAD_SAVE, "DOWNLOAD S_" + item.Key + " " + hex,
			"Restoring save " + std::to_string(DownloadIndex + 1) + " of " + std::to_string(DownloadQueue.size()) + "..."));
	}
	while (!Evicted.empty() || UploadIndex < UploadQueue.size()) {
		// The index must stop listing a copy before that copy goes.
		if (!Evicted.empty()) {
			if (ManifestDirty) return(Send_Manifest());
			return(Send(Step::DELETE_SAVE, "DELETE S_" + Evicted.back().Key, "Making room in the cloud..."));
		}
		auto & item = UploadQueue[UploadIndex];
		if (!Make_Room(item)) {
			++SkippedQuota;
			++UploadIndex;
			continue;
		}
		if (!Evicted.empty()) continue;
		fs::path const path = fs::path(Game.SavesDirectory) / item.Name;
		if (!Hash_File_Sha256(path, item.Sha256)) {
			++UploadIndex;
			continue;
		}
		std::string const hex = Hex_Path(path);
		if (hex.empty()) return(Fail("Could not encode local save path."));
		Read_Title(item);
		return(Send(Step::UPLOAD_SAVE, "UPLOAD S_" + item.Key + " " + hex,
			"Backing up save " + std::to_string(UploadIndex + 1) + " of " + std::to_string(UploadQueue.size()) + "..."));
	}
	if (ManifestDirty) return(Send_Manifest());
	if (Next < Unlocks.size()) {
		std::string batch = "UNLOCK";
		for (int i = 0; i < 16 && Next < Unlocks.size(); ++i) batch += " " + Unlocks[Next++];
		return(Send(Step::MEDALS, batch, "Syncing Epic achievements..."));
	}
	if (SendTotals) {
		SendTotals = false;
		std::string stats = "STATS";
		for (int value : Combined.Totals) stats += " " + std::to_string(value);
		return(Send(Step::TOTALS, stats, "Syncing Epic stats..."));
	}
	Finish();
}


void Session::Impl::Finish(void)
{
	There = Combined;
	Existing = true;
	if (!Unchanged()) return(Fail(CHANGED));
	if (Task != Job::SEND && (Here.Medals != There.Medals || Here.Ranks != There.Ranks)) {
		if (!Game.Restore(There)) return(Fail("Cloud save updated, but local progress could not be restored. Try again."));
		Record updated;
		if (!Game.Capture(updated) || !updated.Valid()) return(Fail("Could not verify restored local progress."));
		Here = std::move(updated);
		auto expected = Here;
		expected.Merge(There);
		if (Here.Ranks != expected.Ranks || Here.Medals != expected.Medals) {
			return(Fail("Cloud save updated, but some missions or achievements are unavailable here."));
		}
	}
	if (!Game.SavesDirectory.empty()) {
		Save_Known();
		Scan_Saves_Dir(Game.SavesDirectory, LocalSaves);
	}
	List_Restorable();
	State = Phase::DONE;
	auto const amount = [](int saves, int files) {
		int const n = saves > 0 ? saves : files;
		return(std::to_string(n) + (saves > 0 ? " save" : " map") + (n == 1 ? "" : "s"));
	};
	std::string summary;
	if (Task == Job::RESTORE) {
		summary = RestoredFiles > 0 ? "Restored " + amount(RestoredSavs, RestoredFiles) + "." : "Nothing was restored.";
	} else {
		summary = UploadedFiles > 0 ? "Backed up " + amount(UploadedSavs, UploadedFiles) + "." : "Everything is backed up.";
	}
	if (KeptApart > 0) summary += " " + amount(KeptApart, KeptApart) + " from Epic Cloud kept under a new name.";
	if (SkippedQuota > 0) summary += " The cloud is full, so " + std::to_string(SkippedQuota) + " older files stay on this PC only.";
	if (Unverified > 0) summary += " " + std::to_string(Unverified) + (Unverified == 1 ? " file" : " files") + " could not be verified and stayed in the cloud.";
	if (PortalPartial && Task == Job::MERGE) summary += " Epic did not accept the portal achievements or stats.";
	if (SkippedQuota > 0 && !UploadedFiles) summary.replace(0, summary.find('.') + 1, "Nothing new was backed up.");
	Status = std::move(summary);
	Pipe.reset();
	Guard.reset();
	Cleanup_Temp();
}


void Session::Impl::Tick(void)
{
	if (!Pipe) return;
	if (!Game.Active()) return(Fail(CHANGED));
	Pipe->Tick();
	std::string line;
	if (Pipe->Receive(line)) {
		std::string extra;
		// The sign-in may be over before the game, waiting behind the browser, reads this notice.
		if (line != "SIGNIN" && Pipe->Receive(extra)) return(Fail(BAD_RESPONSE));
		Reply(line);
	} else if (Game.Now() >= Deadline) {
		return(Fail("Epic took too long to answer."));
	}
	if (Pipe && Pipe->Failed()) Fail("The connection to Epic was lost.");
}


Session::Session(Services services) : Data(std::make_unique<Impl>(std::move(services)))
{
}


Session::~Session(void) = default;

void Session::Read(bool sign_in) {Data->Read(sign_in);}
void Session::Back_Up(bool merge) {Data->Start(merge ? Job::MERGE : Job::SEND);}

void Session::Restore(std::vector<std::string> const & names)
{
	Data->Chosen.clear();
	for (auto const & name : names) Data->Chosen.insert(Upper_Ascii(name));
	Data->Start(Job::RESTORE);
}

void Session::Tick(void) {Data->Tick();}
Phase Session::State(void) const {return(Data->State);}
char const * Session::Message(void) const {return(Data->Status.c_str());}
Summary Session::Local(void) const {return(Data->Here.Describe());}
Summary Session::Remote(void) const {return(Data->There.Describe());}
bool Session::Has_Remote(void) const {return(Data->Existing);}
SaveSummary Session::Local_Saves(void) const {return(Summarize_Saves(Data->LocalSaves, false));}
SaveSummary Session::Remote_Saves(void) const {return(Summarize_Saves(Data->RemoteSaves, true));}
bool Session::Has_Remote_Saves(void) const {return(Data->HasRemoteSaves);}
std::vector<CloudSave> Session::Restorable(void) const {return(Data->Missing);}
int Session::Left_Out(void) const {return(Data->SkippedQuota);}


void AutoBackup::Service(void)
{
	if (Held) return;
	auto const now = Game.Now();
	if (!Game.Outside()) {
		if (Run) Stop();
		return;
	}
	if (Run) {
		Run->Tick();
		if (Run->State() == Phase::REVIEW) {
			Run->Back_Up(Asked);
		} else if (Run->State() == Phase::DONE) {
			Broken.clear();
			Finished = Run->Message();
			ShownUntil = now + NOTE_TIME;
			Asked = false;
			Game.Saved(*Run);
			Run.reset();
		} else if (Run->State() == Phase::FAILED) {
			Broken = Run->Message();
			// Nothing repeats a backup the player asked for, so its failure does not stay up.
			KeepError = Game.Enabled();
			ShownUntil = now + NOTE_TIME * 2;
			Asked = false;
			Game.Failed(Run->Message());
			Run.reset();
			Due = true;
			RetryAt = now + AUTO_RETRY_DELAY;
		}
		return;
	}

	if (now < NextLook) return;
	NextLook = now + AUTO_LOOK_INTERVAL;
	if (!Game.Ready()) {
		Broken.clear();
		Asked = false;
		return;
	}
	if (!Asked && !Game.Enabled()) return;
	auto changes = Game.Changes();
	if (!Asked && changes == Seen && (!Due || now < RetryAt)) return;
	Seen = std::move(changes);
	Due = false;
	RetryAt = 0;
	Finished.clear();
	Run = Game.Open();
	Run->Read();
}


void AutoBackup::Stop(void)
{
	Due = true;
	Run.reset();
}


void AutoBackup::Forget(void)
{
	Stop();
	Seen.clear();
	Broken.clear();
	Finished.clear();
	Asked = false;
	NextLook = 0;
	RetryAt = 0;
}


void AutoBackup::Hold(bool hold)
{
	Held = hold;
	if (hold) Stop();
}


void AutoBackup::Ask(void)
{
	if (Run) return;
	Asked = true;
	NextLook = 0;
}


bool AutoBackup::Flush(void)
{
	if (!Run) {
		NextLook = 0;
		Service();
	}
	return(Run != nullptr);
}


BackupNote AutoBackup::Note(void) const
{
	using enum BackupNote::Kind;
	bool const recent = Game.Now() < ShownUntil;
	if (Held) return {};
	if (Run) return {RUNNING, Run->Message()};
	if (Asked) return {RUNNING, "Starting..."};
	if (!Broken.empty() && (KeepError || recent)) return {FAILED, Broken};
	if (!Finished.empty() && recent) return {DONE, Finished};
	return {};
}

}
