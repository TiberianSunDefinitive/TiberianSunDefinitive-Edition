/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "psocache.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

constexpr uint32_t PSO_MAGIC = 0x4F53504Fu; // 'OPSO'
constexpr uint32_t PSO_FORMAT_VERSION = 1u;

struct PsoBlobHeader
{
	uint32_t Magic;
	uint32_t FormatVer;
	uint64_t Id;
	uint32_t PayloadSize;
	uint32_t Reserved;
	uint64_t PayloadHash;
};
static_assert(sizeof(PsoBlobHeader) == 32, "PsoBlobHeader must remain 32 bytes");

uint64_t Fnv1a_64(void const * data, uint32_t size)
{
	uint8_t const * bytes = static_cast<uint8_t const *>(data);
	uint64_t hash = 14695981039346656037ull;
	for (uint32_t i = 0; i < size; ++i) {
		hash ^= static_cast<uint64_t>(bytes[i]);
		hash *= 1099511628211ull;
	}
	return(hash);
}

std::string Trim_Trailing_Separators(std::string path)
{
	while (!path.empty() && (path.back() == '\\' || path.back() == '/')) {
		if (path.size() == 3 && path[1] == ':') {
			break;
		}
		path.pop_back();
	}
	return(path);
}

bool Directory_Exists(std::string const & path)
{
	DWORD const attrs = GetFileAttributesA(path.c_str());
	return(attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

bool Create_Directory_Recursive(std::string const & path)
{
	if (path.empty()) {
		return(false);
	}
	if (Directory_Exists(path)) {
		return(true);
	}

	std::string current;
	current.reserve(path.size());
	for (size_t i = 0; i < path.size(); ++i) {
		char const ch = path[i];
		current.push_back(ch);
		if (ch == '\\' || ch == '/') {
			if (current.size() <= 3 && current.size() >= 2 && current[1] == ':') {
				continue;
			}
			// Skip UNC share prefix ("\\server\share\").
			if (current.size() >= 2 && current[0] == '\\' && current[1] == '\\') {
				size_t slashes = 0;
				for (char c : current) {
					if (c == '\\') {
						++slashes;
					}
				}
				if (slashes <= 4) {
					continue;
				}
			}
			std::string const trimmed = Trim_Trailing_Separators(current);
			if (!trimmed.empty() && !Directory_Exists(trimmed)) {
				if (!CreateDirectoryA(trimmed.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
					return(false);
				}
			}
		}
	}

	std::string const final_path = Trim_Trailing_Separators(path);
	if (final_path.empty()) {
		return(false);
	}
	if (Directory_Exists(final_path)) {
		return(true);
	}
	return(CreateDirectoryA(final_path.c_str(), nullptr) != FALSE || GetLastError() == ERROR_ALREADY_EXISTS);
}

std::string Format_Blob_Filename(uint64_t id)
{
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%016llx.bin", static_cast<unsigned long long>(id));
	return(std::string(buf));
}

bool Is_Hex_Run(char const * text, size_t count)
{
	for (size_t i = 0; i < count; ++i) {
		char const ch = text[i];
		if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F'))) {
			return(false);
		}
	}
	return(true);
}

// A file this cache writes: "<16 hex>.bin", or "<16 hex>.<n>.tmp" left by an interrupted write.
bool Is_Cache_File_Name(char const * name)
{
	size_t const len = std::strlen(name);
	if (len < 20 || !Is_Hex_Run(name, 16) || name[16] != '.') {
		return(false);
	}
	if (len == 20 && _stricmp(name + 16, ".bin") == 0) {
		return(true);
	}
	return(len > 21 && _stricmp(name + len - 4, ".tmp") == 0);
}

// Deletes the cache files of the scope folders under root other than 'keep' and the 'keep_others'
// most recently written ones, then the folders themselves when nothing else is left in them.
void Prune_Other_Scopes(std::string const & root, std::string const & keep, uint32_t keep_others)
{
	struct Scope
	{
		std::string Name;
		uint64_t Written;
	};
	std::vector<Scope> others;
	WIN32_FIND_DATAA fd = {};
	HANDLE find = FindFirstFileA((root + "\\*").c_str(), &fd);
	if (find == INVALID_HANDLE_VALUE) {
		return;
	}
	do {
		if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
			continue;
		}
		if (std::strcmp(fd.cFileName, ".") == 0 || std::strcmp(fd.cFileName, "..") == 0 || _stricmp(fd.cFileName, keep.c_str()) == 0) {
			continue;
		}
		uint64_t const written = (static_cast<uint64_t>(fd.ftLastWriteTime.dwHighDateTime) << 32) | fd.ftLastWriteTime.dwLowDateTime;
		others.push_back(Scope{fd.cFileName, written});
	} while (FindNextFileA(find, &fd));
	FindClose(find);

	std::sort(others.begin(), others.end(), [](Scope const & a, Scope const & b) {
		return(a.Written != b.Written ? a.Written > b.Written : a.Name < b.Name);
	});
	for (size_t i = keep_others; i < others.size(); ++i) {
		std::string const dir = root + "\\" + others[i].Name;
		HANDLE files = FindFirstFileA((dir + "\\*").c_str(), &fd);
		if (files != INVALID_HANDLE_VALUE) {
			do {
				if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 && Is_Cache_File_Name(fd.cFileName)) {
					DeleteFileA((dir + "\\" + fd.cFileName).c_str());
				}
			} while (FindNextFileA(files, &fd));
			FindClose(files);
		}
		RemoveDirectoryA(dir.c_str());
	}
}

bool Read_Exact(HANDLE file, void * dst, DWORD bytes)
{
	uint8_t * out = static_cast<uint8_t *>(dst);
	DWORD remaining = bytes;
	while (remaining > 0) {
		DWORD read_bytes = 0;
		if (!ReadFile(file, out, remaining, &read_bytes, nullptr) || read_bytes == 0) {
			return(false);
		}
		out += read_bytes;
		remaining -= read_bytes;
	}
	return(true);
}

bool Write_Exact(HANDLE file, void const * src, DWORD bytes)
{
	uint8_t const * in = static_cast<uint8_t const *>(src);
	DWORD remaining = bytes;
	while (remaining > 0) {
		DWORD written = 0;
		if (!WriteFile(file, in, remaining, &written, nullptr) || written == 0) {
			return(false);
		}
		in += written;
		remaining -= written;
	}
	return(true);
}

} // namespace


std::string PsoDiskCache::Sanitize_Scope_Key(std::string const & raw)
{
	std::string clean;
	clean.reserve(raw.size());
	for (unsigned char ch : raw) {
		if ((ch >= 'a' && ch <= 'z')
			|| (ch >= 'A' && ch <= 'Z')
			|| (ch >= '0' && ch <= '9')
			|| ch == '.' || ch == '_' || ch == '-') {
			clean.push_back(static_cast<char>(ch));
		} else {
			clean.push_back('_');
		}
	}
	while (!clean.empty() && clean.back() == '.') {
		clean.pop_back();
	}
	if (clean.empty() || clean == "." || clean == "..") {
		clean = "default";
	}
	return(clean);
}


bool PsoDiskCache::Initialize(
	std::string const & root_dir,
	std::string const & scope_key,
	uint32_t max_entries,
	uint64_t max_bytes)
{
	std::lock_guard<std::mutex> lock(Mutex);
	Initialized = false;
	DirCreated = false;
	CacheDir.clear();
	Entries.clear();
	TotalBytes = 0;
	AccessSeq = 0;
	Hits = 0;
	Misses = 0;
	Writes = 0;

	std::string const trimmed_root = Trim_Trailing_Separators(root_dir);
	if (trimmed_root.empty() || scope_key.empty() || max_entries == 0 || max_bytes <= sizeof(PsoBlobHeader)) {
		return(false);
	}

	MaxEntries = max_entries;
	MaxBytes = max_bytes;
	std::string const scope_dir = Sanitize_Scope_Key(scope_key);
	CacheDir = trimmed_root + "\\" + scope_dir;
	Prune_Other_Scopes(trimmed_root, scope_dir, KEPT_OTHER_SCOPES);

	if (Directory_Exists(CacheDir)) {
		DirCreated = true;
		Scan_Existing_Locked();
	}

	Initialized = true;
	return(true);
}


void PsoDiskCache::Shutdown(void)
{
	std::lock_guard<std::mutex> lock(Mutex);
	Initialized = false;
	DirCreated = false;
	CacheDir.clear();
	Entries.clear();
	TotalBytes = 0;
	AccessSeq = 0;
}


bool PsoDiskCache::Is_Initialized(void) const
{
	std::lock_guard<std::mutex> lock(Mutex);
	return(Initialized);
}


std::string PsoDiskCache::Cache_Directory(void) const
{
	std::lock_guard<std::mutex> lock(Mutex);
	return(CacheDir);
}


uint32_t PsoDiskCache::Entry_Count(void) const
{
	std::lock_guard<std::mutex> lock(Mutex);
	return(static_cast<uint32_t>(Entries.size()));
}


uint64_t PsoDiskCache::Total_Bytes(void) const
{
	std::lock_guard<std::mutex> lock(Mutex);
	return(TotalBytes);
}


uint64_t PsoDiskCache::Hit_Count(void) const
{
	std::lock_guard<std::mutex> lock(Mutex);
	return(Hits);
}


uint64_t PsoDiskCache::Miss_Count(void) const
{
	std::lock_guard<std::mutex> lock(Mutex);
	return(Misses);
}


uint64_t PsoDiskCache::Write_Count(void) const
{
	std::lock_guard<std::mutex> lock(Mutex);
	return(Writes);
}


bool PsoDiskCache::Ensure_Directory_Locked(void)
{
	if (DirCreated) {
		return(true);
	}
	if (!Create_Directory_Recursive(CacheDir)) {
		return(false);
	}
	DirCreated = true;
	return(true);
}


void PsoDiskCache::Remove_Entry_Locked(uint64_t id, bool delete_file)
{
	auto it = Entries.find(id);
	if (it == Entries.end()) {
		return;
	}
	if (TotalBytes >= it->second.PayloadSize) {
		TotalBytes -= it->second.PayloadSize;
	} else {
		TotalBytes = 0;
	}
	if (delete_file && !CacheDir.empty()) {
		std::string const full_path = CacheDir + "\\" + it->second.Filename;
		DeleteFileA(full_path.c_str());
	}
	Entries.erase(it);
}


void PsoDiskCache::Evict_For_Size_Locked(uint64_t incoming_bytes, uint64_t keep_id, bool inserting_new)
{
	while (!Entries.empty()
		&& ((inserting_new && Entries.size() >= MaxEntries)
			|| Entries.size() > MaxEntries
			|| TotalBytes + incoming_bytes > MaxBytes)) {
		uint64_t victim_id = 0;
		uint64_t oldest_seq = UINT64_MAX;
		bool found = false;
		for (auto const & kv : Entries) {
			if (!inserting_new && kv.first == keep_id) {
				continue;
			}
			if (!found || kv.second.LastAccess < oldest_seq) {
				oldest_seq = kv.second.LastAccess;
				victim_id = kv.first;
				found = true;
			}
		}
		if (!found) {
			break;
		}
		Remove_Entry_Locked(victim_id, true);
	}
}


void PsoDiskCache::Scan_Existing_Locked(void)
{
	struct ScannedEntry
	{
		uint64_t Id;
		Entry Info;
		uint64_t FileTimeStamp;
	};
	std::vector<ScannedEntry> found;

	// Remove any orphaned temp files from interrupted writes first.
	{
		std::string const tmp_pattern = CacheDir + "\\*.tmp";
		WIN32_FIND_DATAA tmp_fd = {};
		HANDLE tmp_find = FindFirstFileA(tmp_pattern.c_str(), &tmp_fd);
		if (tmp_find != INVALID_HANDLE_VALUE) {
			do {
				if ((tmp_fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
					std::string const tmp_path = CacheDir + "\\" + tmp_fd.cFileName;
					DeleteFileA(tmp_path.c_str());
				}
			} while (FindNextFileA(tmp_find, &tmp_fd));
			FindClose(tmp_find);
		}
	}

	std::string const pattern = CacheDir + "\\*.bin";
	WIN32_FIND_DATAA fd = {};
	HANDLE find = FindFirstFileA(pattern.c_str(), &fd);
	if (find == INVALID_HANDLE_VALUE) {
		return;
	}

	do {
		if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
			continue;
		}
		std::string const full_path = CacheDir + "\\" + fd.cFileName;
		uint64_t const file_bytes = (static_cast<uint64_t>(fd.nFileSizeHigh) << 32) | static_cast<uint64_t>(fd.nFileSizeLow);
		if (file_bytes <= sizeof(PsoBlobHeader) || file_bytes - sizeof(PsoBlobHeader) > MaxBytes) {
			DeleteFileA(full_path.c_str());
			continue;
		}

		HANDLE file = CreateFileA(full_path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
		if (file == INVALID_HANDLE_VALUE) {
			continue;
		}

		PsoBlobHeader header = {};
		bool const header_ok = Read_Exact(file, &header, sizeof(header));
		CloseHandle(file);

		if (!header_ok
			|| header.Magic != PSO_MAGIC
			|| header.FormatVer != PSO_FORMAT_VERSION
			|| header.PayloadSize == 0
			|| static_cast<uint64_t>(header.PayloadSize) + sizeof(PsoBlobHeader) != file_bytes
			|| Format_Blob_Filename(header.Id) != fd.cFileName) {
			DeleteFileA(full_path.c_str());
			continue;
		}

		uint64_t const ts = (static_cast<uint64_t>(fd.ftLastWriteTime.dwHighDateTime) << 32)
			| static_cast<uint64_t>(fd.ftLastWriteTime.dwLowDateTime);
		ScannedEntry se;
		se.Id = header.Id;
		se.Info.Filename = fd.cFileName;
		se.Info.PayloadSize = header.PayloadSize;
		se.Info.PayloadHash = header.PayloadHash;
		se.FileTimeStamp = ts;
		found.push_back(std::move(se));
	} while (FindNextFileA(find, &fd));

	FindClose(find);

	std::sort(found.begin(), found.end(), [](ScannedEntry const & a, ScannedEntry const & b) {
		return(a.FileTimeStamp < b.FileTimeStamp);
	});

	for (ScannedEntry & se : found) {
		se.Info.LastAccess = ++AccessSeq;
		if (Entries.find(se.Id) == Entries.end()) {
			TotalBytes += se.Info.PayloadSize;
			Entries.emplace(se.Id, std::move(se.Info));
		}
	}

	Evict_For_Size_Locked(0, 0, false);
}


uint32_t PsoDiskCache::Read_Size(uint64_t id)
{
	std::lock_guard<std::mutex> lock(Mutex);
	if (!Initialized) {
		return(0);
	}
	auto it = Entries.find(id);
	if (it == Entries.end()) {
		++Misses;
		return(0);
	}
	it->second.LastAccess = ++AccessSeq;
	return(it->second.PayloadSize);
}


bool PsoDiskCache::Read(uint64_t id, void * data, uint32_t size)
{
	if (data == nullptr || size == 0) {
		return(false);
	}

	std::lock_guard<std::mutex> lock(Mutex);
	if (!Initialized) {
		return(false);
	}
	auto it = Entries.find(id);
	if (it == Entries.end() || it->second.PayloadSize != size) {
		++Misses;
		return(false);
	}

	std::string const full_path = CacheDir + "\\" + it->second.Filename;
	HANDLE file = CreateFileA(full_path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		Remove_Entry_Locked(id, false);
		++Misses;
		return(false);
	}

	LARGE_INTEGER file_size = {};
	PsoBlobHeader header = {};
	bool ok = GetFileSizeEx(file, &file_size)
		&& static_cast<uint64_t>(file_size.QuadPart) == sizeof(PsoBlobHeader) + static_cast<uint64_t>(size)
		&& Read_Exact(file, &header, sizeof(header))
		&& header.Magic == PSO_MAGIC
		&& header.FormatVer == PSO_FORMAT_VERSION
		&& header.Id == id
		&& header.PayloadSize == size
		&& Read_Exact(file, data, size);
	CloseHandle(file);

	if (ok) {
		uint64_t const actual_hash = Fnv1a_64(data, size);
		if (actual_hash != header.PayloadHash) {
			ok = false;
		}
	}

	if (!ok) {
		Remove_Entry_Locked(id, true);
		++Misses;
		return(false);
	}

	it->second.LastAccess = ++AccessSeq;
	++Hits;
	return(true);
}


void PsoDiskCache::Write(uint64_t id, void const * data, uint32_t size)
{
	if (data == nullptr || size == 0) {
		return;
	}

	uint64_t const payload_hash = Fnv1a_64(data, size);

	std::lock_guard<std::mutex> lock(Mutex);
	if (!Initialized || static_cast<uint64_t>(size) > MaxBytes) {
		return;
	}

	auto existing = Entries.find(id);
	if (existing != Entries.end()) {
		if (existing->second.PayloadSize == size && existing->second.PayloadHash == payload_hash) {
			existing->second.LastAccess = ++AccessSeq;
			return;
		}
		if (TotalBytes >= existing->second.PayloadSize) {
			TotalBytes -= existing->second.PayloadSize;
		} else {
			TotalBytes = 0;
		}
		Entries.erase(existing);
	}

	if (!Ensure_Directory_Locked()) {
		return;
	}

	Evict_For_Size_Locked(size, id, true);

	std::string const filename = Format_Blob_Filename(id);
	std::string const final_path = CacheDir + "\\" + filename;
	char tmp_name[48];
	std::snprintf(tmp_name, sizeof(tmp_name), "%016llx.%lu.tmp",
		static_cast<unsigned long long>(id),
		static_cast<unsigned long>(GetCurrentProcessId()));
	std::string const temp_path = CacheDir + "\\" + tmp_name;

	HANDLE file = CreateFileA(temp_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return;
	}

	PsoBlobHeader header = {};
	header.Magic = PSO_MAGIC;
	header.FormatVer = PSO_FORMAT_VERSION;
	header.Id = id;
	header.PayloadSize = size;
	header.Reserved = 0;
	header.PayloadHash = payload_hash;

	bool const write_ok = Write_Exact(file, &header, sizeof(header))
		&& Write_Exact(file, data, size);
	CloseHandle(file);

	if (!write_ok || !MoveFileExA(temp_path.c_str(), final_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
		DeleteFileA(temp_path.c_str());
		return;
	}

	Entry entry;
	entry.Filename = filename;
	entry.PayloadSize = size;
	entry.PayloadHash = payload_hash;
	entry.LastAccess = ++AccessSeq;
	Entries.emplace(id, std::move(entry));
	TotalBytes += size;
	++Writes;
}
