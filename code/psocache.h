/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <array>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>


// Thread-safe, bounded on-disk cache for compiled graphics/compute pipeline state blobs.
// Blobs are stored per-key under <root_dir>\<scope_key>\<id>.bin with a verified header
// and payload checksum; corrupt or truncated files are discarded and ignored cleanly.
class PsoDiskCache
{
public:
	static constexpr uint32_t DEFAULT_MAX_ENTRIES = 512u;
	static constexpr uint64_t DEFAULT_MAX_BYTES = 64ull * 1024ull * 1024ull;

	// Other scope folders under the root that Initialize keeps (the most recently written), so a
	// switch of renderer or GPU keeps its cache; older builds' folders are deleted.
	static constexpr uint32_t KEPT_OTHER_SCOPES = 1u;

	bool Initialize(
		std::string const & root_dir,
		std::string const & scope_key,
		uint32_t max_entries = DEFAULT_MAX_ENTRIES,
		uint64_t max_bytes = DEFAULT_MAX_BYTES);
	void Shutdown(void);

	bool Is_Initialized(void) const;
	uint32_t Read_Size(uint64_t id);
	bool Read(uint64_t id, void * data, uint32_t size);
	void Write(uint64_t id, void const * data, uint32_t size);

	std::string Cache_Directory(void) const;
	uint32_t Entry_Count(void) const;
	uint64_t Total_Bytes(void) const;
	uint64_t Hit_Count(void) const;
	uint64_t Miss_Count(void) const;
	uint64_t Write_Count(void) const;

	static std::string Sanitize_Scope_Key(std::string const & raw);

private:
	static constexpr size_t STRIPE_COUNT = 64u;

	struct Entry
	{
		std::string Filename;
		uint32_t PayloadSize = 0;
		uint64_t PayloadHash = 0;
		uint64_t LastAccess = 0;
		uint64_t Generation = 0;
		uint32_t ActiveIo = 0;
	};

	struct EvictedFile
	{
		uint64_t Id = 0;
		std::string Path;
	};

	static size_t Stripe_Index(uint64_t id);

	void Scan_Existing_Locked(std::vector<EvictedFile> & to_delete);
	void Evict_For_Size_Locked(uint64_t incoming_bytes, uint64_t keep_id, bool inserting_new, std::vector<EvictedFile> & to_delete);
	void Remove_Entry_Locked(uint64_t id, std::vector<EvictedFile> * to_delete);

	// Lock order invariant: acquire at most one StripeLocks[i] before Mutex, never the reverse.
	mutable std::array<std::mutex, STRIPE_COUNT> StripeLocks;
	mutable std::mutex Mutex;
	std::condition_variable DrainCv;
	bool Initialized = false;
	bool DirCreated = false;
	std::string CacheDir;
	uint32_t MaxEntries = DEFAULT_MAX_ENTRIES;
	uint64_t MaxBytes = DEFAULT_MAX_BYTES;
	uint64_t TotalBytes = 0;
	uint64_t AccessSeq = 0;
	uint64_t Epoch = 0;
	uint64_t EntryGen = 0;
	uint64_t TempSeq = 0;
	uint32_t ActiveOps = 0;
	uint64_t Hits = 0;
	uint64_t Misses = 0;
	uint64_t Writes = 0;
	std::unordered_map<uint64_t, Entry> Entries;
};
