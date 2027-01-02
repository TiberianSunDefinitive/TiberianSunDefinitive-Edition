/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include <windows.h>

#include "signsheet.h"
#include "signsheetbc7.h"
#include "signsheetmath.h"

#include "bgfxhooks.h"
#include "bgpolicy.h"
#include "cputopo.h"
#include "dbgprint.h"
#include "frameprof.h"
#include "gamedirs.h"
#include "memstats.h"
#include "scenario.h"
#include "shapeset.h"
#include "tc32/tc_registry.hpp"
#include "tc_engine_glue.h"
#include "zstdfile.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace
{
	using WallClock = std::chrono::steady_clock;
	using WorkerThread = std::thread;

	// Hard ceiling across all resident sign sheets; out-of-view retention is tier-scaled by SignSheetMath::Kept_Bytes.
	size_t const ROOM_BYTES = size_t(512) * 1024u * 1024u;
	size_t const SLICE_BYTES = size_t(2) * 1024u * 1024u;			// Upload budget per picture for look-ahead sheets.
	size_t const SLICE_BYTES_IN_VIEW = size_t(4) * 1024u * 1024u;	// Upload budget per picture when an in-view sheet is waiting (~0.3 ms).
	double const BC7_MIN_PSNR = 42.0;								// A sheet whose colour or light cells fall under this stays RGBA8.
	double const LOOKAHEAD_RECENT_SEC = 2.5;						// Wall-clock window keeping look-ahead sheets behind non-ahead sheets on eviction.
	int const BCS_ZSTD_LEVEL = 3;									// Fast decode + compact disk storage for .BCS records.

	double Now_Sec(void)
	{
		return(std::chrono::duration<double>(WallClock::now().time_since_epoch()).count());
	}

	size_t Play_Worker_Limit(void)
	{
		return(size_t(std::max(1, CpuTopo::Current().SignSheetPlayWorkers)));
	}

	size_t Load_Worker_Limit(void)
	{
		return(size_t(std::max(1, CpuTopo::Current().SignSheetLoadWorkers)));
	}

	bool Supports_Bc7(void)
	{
		bgfx::Caps const * const caps = bgfx::getCaps();
		return(caps != nullptr
			&& (caps->formats[bgfx::TextureFormat::BC7] & BGFX_CAPS_FORMAT_TEXTURE_2D) != 0u
			&& bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::BC7, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP));
	}

	int64_t Effective_Gpu_Max(void)
	{
		bgfx::Stats const * const stats = bgfx::getStats();
		return(MemStats::Effective_Card_Budget_Signed((stats != nullptr) ? stats->gpuMemoryMax : 0));
	}

	size_t Kept_Bytes_Now(void)
	{
		return(SignSheetMath::Kept_Bytes(Effective_Gpu_Max()));
	}

	double Idle_Evict_Sec_Now(void)
	{
		return(SignSheetMath::Idle_Evict_Seconds(Effective_Gpu_Max()));
	}

	// Whether one more sign may be made: counts existing sheets, those already being built, and the incoming sheet.
	bool Has_Room(size_t held, size_t pending, size_t next)
	{
		bgfx::Stats const * const stats = bgfx::getStats();
		int64_t const gpu_max = MemStats::Effective_Card_Budget_Signed((stats != nullptr) ? stats->gpuMemoryMax : 0);
		int64_t const gpu_used = (stats != nullptr) ? stats->gpuMemoryUsed : -1;
		return(SignSheetMath::Has_Room(held, pending, next, ROOM_BYTES, gpu_max, gpu_used));
	}

	// Estimates GPU bytes for a loop from already-parsed TC32 frame headers (zero disk I/O). 0 if the loop is empty or invalid.
	size_t Estimate_Bytes(tc32::Tc32File const & file, int first, int last, bool use_bc7, bool steady)
	{
		int x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20);
		for (int f = first; f < last; ++f) {
			tc32::Tc32Frame const & fr = file.frames[size_t(f)];
			if ((fr.flags & tc32::FF_PRESENT) == 0 || (fr.flags & tc32::FF_SHADOW) != 0 || fr.w == 0 || fr.h == 0) {
				continue;
			}
			x0 = std::min(x0, int(fr.x));
			y0 = std::min(y0, int(fr.y));
			x1 = std::max(x1, int(fr.x) + int(fr.w));
			y1 = std::max(y1, int(fr.y) + int(fr.h));
		}
		int const cells = steady ? 1 : (last - first);
		SignSheetMath::Layout const est = SignSheetMath::Plan_Bounds(x0, y0, x1, y1, cells, file.scale);
		if (!est.Valid()) {
			return(0u);
		}
		return(use_bc7 ? SignSheetMath::Bc7_Chain_Bytes(est.Width, est.Height) : SignSheetMath::Rgba8_Chain_Bytes(est.Width, est.Height));
	}

	// Tracks transient worker RAM (pre-Paint TC32 decode & Paint buffers) in MemStats::MODEL_CACHE.
	struct ScopedModelCacheRam
	{
		size_t Bytes = 0u;

		void Set(size_t next_bytes)
		{
			if (next_bytes > Bytes) {
				MemStats::Ram[MemStats::MODEL_CACHE].fetch_add(int64_t(next_bytes - Bytes), std::memory_order_relaxed);
			} else if (next_bytes < Bytes) {
				MemStats::Ram[MemStats::MODEL_CACHE].fetch_sub(int64_t(Bytes - next_bytes), std::memory_order_relaxed);
			}
			Bytes = next_bytes;
		}

		~ScopedModelCacheRam(void)
		{
			Set(0u);
		}
	};

	// =========================================================================
	// .BCS Persistent SignSheet Disk Cache (Cache/SignSheets/, 512 MB LRU cap,
	// atomic temp-file rename following psocache.cpp Windows discipline).
	// =========================================================================
	class BcsDiskStore
	{
	public:
		bool Try_Read_Full(SignSheetMath::BcsKey const & key, SignSheetMath::Layout & out_lay,
			std::vector<uint8_t> & out_texels, bool & out_compressed, double & out_col_psnr, double & out_light_psnr)
		{
			uint64_t const id = SignSheetMath::Bcs_Key_Hash(key);
			std::string full_path;
			{
				std::lock_guard<std::mutex> lock(Mutex);
				Ensure_Init_Locked();
				if (CacheDir.empty() || !DirExists) {
					return(false);
				}
				if (!Planner.Touch(id)) {
					return(false);
				}
				Planner.Set_Pinned(id, true);
				full_path = Path_For_Id(id);
			}

			std::vector<uint8_t> raw;
			bool const read_ok = Read_Whole_File(full_path, raw);
			bool decoded_ok = false;
			if (read_ok) {
				decoded_ok = SignSheetMath::Bcs_Decode_Full(raw.data(), raw.size(), key,
					[](uint8_t const * src, size_t src_sz, uint8_t * dst, size_t dst_sz) {
						return(ZstdFile::Decompress_Exact(src, src_sz, dst, dst_sz));
					},
					out_lay, out_texels, out_compressed, out_col_psnr, out_light_psnr);
			}

			bool delete_corrupt = false;
			{
				std::lock_guard<std::mutex> lock(Mutex);
				Planner.Set_Pinned(id, false);
				if (decoded_ok) {
					++Hits;
				} else {
					Planner.Remove(id);
					delete_corrupt = read_ok;
					++Misses;
				}
			}
			if (delete_corrupt) {
				DeleteFileA(full_path.c_str());
			}
			return(decoded_ok);
		}

		void Write(SignSheetMath::BcsKey const & key, SignSheetMath::Layout const & lay,
			std::vector<uint8_t> const & texels, bool compressed, double col_psnr, double light_psnr)
		{
			std::vector<uint8_t> record;
			if (!SignSheetMath::Bcs_Build_Record(key, lay, texels, compressed, col_psnr, light_psnr,
				[](uint8_t const * src, size_t src_sz, std::vector<uint8_t> & out) {
					return(ZstdFile::Compress(src, src_sz, out, BCS_ZSTD_LEVEL));
				}, record)) {
				return;
			}
			if (record.empty() || record.size() > SignSheetMath::BCS_DISK_CAP_BYTES) {
				return;
			}

			uint64_t const id = SignSheetMath::Bcs_Key_Hash(key);
			std::string dir;
			bool need_dir = false;
			uint64_t tmp_seq = 0u;
			{
				std::lock_guard<std::mutex> lock(Mutex);
				Ensure_Init_Locked();
				if (CacheDir.empty()) {
					return;
				}
				dir = CacheDir;
				need_dir = !DirExists;
				tmp_seq = ++TempSeq;
				Planner.Set_Pinned(id, true);
			}

			bool const dir_ok = !need_dir || Create_Directory_Recursive(dir);
			bool move_ok = false;
			if (dir_ok) {
				std::string const final_path = dir + "\\" + Format_Filename(id);
				char tmp_name[64];
				std::snprintf(tmp_name, sizeof(tmp_name), "%016llx.%lu.%llu.tmp",
					static_cast<unsigned long long>(id),
					static_cast<unsigned long>(GetCurrentProcessId()),
					static_cast<unsigned long long>(tmp_seq));
				std::string const temp_path = dir + "\\" + tmp_name;

				HANDLE file = CreateFileA(temp_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
				if (file != INVALID_HANDLE_VALUE) {
					bool const write_ok = Write_Exact(file, record.data(), DWORD(record.size()));
					CloseHandle(file);
					if (write_ok && MoveFileExA(temp_path.c_str(), final_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
						move_ok = true;
					} else {
						DeleteFileA(temp_path.c_str());
					}
				}
			}

			std::vector<std::string> to_delete;
			{
				std::lock_guard<std::mutex> lock(Mutex);
				if (dir_ok) {
					DirExists = true;
				}
				Planner.Set_Pinned(id, false);
				if (move_ok) {
					std::vector<uint64_t> const victims = Planner.Put(id, uint64_t(record.size()));
					to_delete.reserve(victims.size());
					for (uint64_t vid : victims) {
						to_delete.push_back(Path_For_Id(vid));
					}
					++Writes;
				}
			}
			for (std::string const & victim_path : to_delete) {
				DeleteFileA(victim_path.c_str());
			}
		}

		void Shutdown(void)
		{
			std::lock_guard<std::mutex> lock(Mutex);
			if (Hits > 0u || Writes > 0u) {
				DebugString("[SIGNSHEET] .BCS cache: hits=%llu misses=%llu writes=%llu entries=%zu disk=%.1fMB\n",
					static_cast<unsigned long long>(Hits),
					static_cast<unsigned long long>(Misses),
					static_cast<unsigned long long>(Writes),
					Planner.Count(),
					double(Planner.Total_Bytes()) / (1024.0 * 1024.0));
			}
			Initialized = false;
			DirExists = false;
			CacheDir.clear();
			Planner.Clear();
			Hits = Misses = Writes = 0u;
		}

	private:
		static std::string Trim_Trailing_Separators(std::string path)
		{
			while (!path.empty() && (path.back() == '\\' || path.back() == '/')) {
				if (path.size() == 3u && path[1] == ':') {
					break;
				}
				path.pop_back();
			}
			return(path);
		}

		static bool Directory_Exists(std::string const & path)
		{
			DWORD const attrs = GetFileAttributesA(path.c_str());
			return(attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0);
		}

		static bool Create_Directory_Recursive(std::string const & path)
		{
			if (path.empty()) {
				return(false);
			}
			if (Directory_Exists(path)) {
				return(true);
			}
			std::string cur;
			cur.reserve(path.size());
			for (size_t i = 0u; i < path.size(); ++i) {
				char const ch = path[i];
				cur.push_back(ch);
				if (ch == '\\' || ch == '/') {
					if (cur.size() <= 3u && cur.size() >= 2u && cur[1] == ':') {
						continue;
					}
					std::string const trimmed = Trim_Trailing_Separators(cur);
					if (!trimmed.empty() && !Directory_Exists(trimmed)) {
						if (!CreateDirectoryA(trimmed.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
							return(false);
						}
					}
				}
			}
			std::string const final_path = Trim_Trailing_Separators(path);
			return(Directory_Exists(final_path) || CreateDirectoryA(final_path.c_str(), nullptr) != FALSE || GetLastError() == ERROR_ALREADY_EXISTS);
		}

		static std::string Format_Filename(uint64_t id)
		{
			char buf[32];
			std::snprintf(buf, sizeof(buf), "%016llx.bcs", static_cast<unsigned long long>(id));
			return(std::string(buf));
		}

		static bool Parse_Hex_Id(char const * name, uint64_t & out_id)
		{
			if (name == nullptr || std::strlen(name) != 20u || _stricmp(name + 16, ".bcs") != 0) {
				return(false);
			}
			uint64_t v = 0u;
			for (int i = 0; i < 16; ++i) {
				char const ch = name[i];
				uint64_t d = 0u;
				if (ch >= '0' && ch <= '9') d = uint64_t(ch - '0');
				else if (ch >= 'a' && ch <= 'f') d = uint64_t(ch - 'a' + 10);
				else if (ch >= 'A' && ch <= 'F') d = uint64_t(ch - 'A' + 10);
				else return(false);
				v = (v << 4) | d;
			}
			out_id = v;
			return(true);
		}

		static bool Read_Whole_File(std::string const & path, std::vector<uint8_t> & out)
		{
			HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
				nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
			if (file == INVALID_HANDLE_VALUE) {
				return(false);
			}
			LARGE_INTEGER sz = {};
			if (!GetFileSizeEx(file, &sz) || sz.QuadPart < int64_t(sizeof(SignSheetMath::BcsHeader))
				|| uint64_t(sz.QuadPart) > (uint64_t(128) << 20)) {
				CloseHandle(file);
				return(false);
			}
			out.resize(size_t(sz.QuadPart));
			size_t pos = 0u;
			while (pos < out.size()) {
				DWORD const chunk = DWORD(std::min<size_t>(out.size() - pos, 0x1000000u));
				DWORD got = 0u;
				if (!ReadFile(file, out.data() + pos, chunk, &got, nullptr) || got == 0u) {
					CloseHandle(file);
					out.clear();
					return(false);
				}
				pos += size_t(got);
			}
			CloseHandle(file);
			return(true);
		}

		static bool Write_Exact(HANDLE file, void const * src, DWORD bytes)
		{
			uint8_t const * in = static_cast<uint8_t const *>(src);
			DWORD remaining = bytes;
			while (remaining > 0u) {
				DWORD written = 0u;
				if (!WriteFile(file, in, remaining, &written, nullptr) || written == 0u) {
					return(false);
				}
				in += written;
				remaining -= written;
			}
			return(true);
		}

		std::string Path_For_Id(uint64_t id) const
		{
			return(CacheDir + "\\" + Format_Filename(id));
		}

		void Ensure_Init_Locked(void)
		{
			if (Initialized) {
				return;
			}
			Initialized = true;
			std::string root = User_Directory_Name();
			if (!root.empty()) {
				root = Trim_Trailing_Separators(root) + "\\Cache\\SignSheets";
			} else {
				char local_app_data[MAX_PATH] = {};
				DWORD const len = GetEnvironmentVariableA("LOCALAPPDATA", local_app_data, sizeof(local_app_data));
				if (len == 0u || len >= sizeof(local_app_data)) {
					return;
				}
				root = Trim_Trailing_Separators(std::string(local_app_data)) + "\\OpenTS\\Cache\\SignSheets";
			}
			CacheDir = root;
			if (!Directory_Exists(CacheDir)) {
				DirExists = false;
				return;
			}
			DirExists = true;

			// Remove orphaned temp files from interrupted writes.
			{
				WIN32_FIND_DATAA fd = {};
				HANDLE find = FindFirstFileA((CacheDir + "\\*.tmp").c_str(), &fd);
				if (find != INVALID_HANDLE_VALUE) {
					do {
						if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
							DeleteFileA((CacheDir + "\\" + fd.cFileName).c_str());
						}
					} while (FindNextFileA(find, &fd));
					FindClose(find);
				}
			}

			// Scan existing .bcs entries in last-write order so LRU preserves newest entries.
			struct Scanned
			{
				uint64_t Id = 0u;
				uint64_t Bytes = 0u;
				uint64_t Timestamp = 0u;
			};
			std::vector<Scanned> found;
			{
				WIN32_FIND_DATAA fd = {};
				HANDLE find = FindFirstFileA((CacheDir + "\\*.bcs").c_str(), &fd);
				if (find != INVALID_HANDLE_VALUE) {
					do {
						if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
							continue;
						}
						uint64_t const bytes = (uint64_t(fd.nFileSizeHigh) << 32) | uint64_t(fd.nFileSizeLow);
						uint64_t id = 0u;
						if (!Parse_Hex_Id(fd.cFileName, id) || bytes < sizeof(SignSheetMath::BcsHeader)
							|| bytes > SignSheetMath::BCS_DISK_CAP_BYTES) {
							DeleteFileA((CacheDir + "\\" + fd.cFileName).c_str());
							continue;
						}
						uint64_t const ts = (uint64_t(fd.ftLastWriteTime.dwHighDateTime) << 32)
							| uint64_t(fd.ftLastWriteTime.dwLowDateTime);
						found.push_back(Scanned{ id, bytes, ts });
					} while (FindNextFileA(find, &fd));
					FindClose(find);
				}
			}
			std::sort(found.begin(), found.end(), [](Scanned const & a, Scanned const & b) {
				return(a.Timestamp < b.Timestamp);
			});
			for (Scanned const & s : found) {
				std::vector<uint64_t> const victims = Planner.Put(s.Id, s.Bytes);
				for (uint64_t vid : victims) {
					DeleteFileA(Path_For_Id(vid).c_str());
				}
			}
		}

		std::mutex Mutex;
		bool Initialized = false;
		bool DirExists = false;
		std::string CacheDir;
		SignSheetMath::BcsLruPlanner Planner{ SignSheetMath::BCS_DISK_CAP_BYTES };
		uint64_t TempSeq = 0u;
		uint64_t Hits = 0u;
		uint64_t Misses = 0u;
		uint64_t Writes = 0u;
	};

	BcsDiskStore _BcsCache;

	struct Made
	{
		SignSheetMath::Layout Lay;
		std::vector<uint8_t> Texels;
		size_t TrackedRam = 0u;
		bool Compressed = false;
		bool FromDiskCache = false;
		double ColPsnr = 0.0, LightPsnr = 0.0;

		~Made(void)
		{
			if (TrackedRam > 0u) {
				MemStats::Ram[MemStats::SIGNS].fetch_sub(int64_t(TrackedRam), std::memory_order_relaxed);
			}
		}
	};

	struct Sheet
	{
		SignSheetMath::Layout Lay;
		bgfx::TextureHandle Texture = BGFX_INVALID_HANDLE;
		std::vector<uint8_t> Texels;	// While the card does not have all mips yet.
		SignSheetMath::Slice Sent;
		size_t Bytes = 0u;
		size_t TailBytes = 0u;
		size_t RamBytes = 0u;
		size_t PendingBytes = 0u;
		unsigned Asked = 0u;			// The last picture that drew or wanted it in view.
		unsigned LookAheadPicture = 0u;	// The last picture that saw it in the look-ahead zone.
		unsigned Started = 0u;			// The picture that dispatched it to a worker.
		double LastAskedSec = 0.0;		// Wall-clock second last drawn/wanted in view (for 6/10/20/60 s eviction).
		double LastLookAheadSec = 0.0;	// Wall-clock second last seen in look-ahead zone.
		uint16_t TailMip = 0u;
		uint16_t NextUploadMip = 0u;
		float CurMinLod = 0.0f;
		float TargetMinLod = 0.0f;
		bool IsTiled = false;			// Backed by D3D12 reserved/tiled resource with 128px resident tail + ResourceMinLODClamp.
		bool HighDemoted = false;		// High mips reclaimed back to 64 KB pool while 128px tail stays resident & lit.
		bool Compressed = false;
		bool Refused = false;			// The file cannot be used.
		bool Reasked = false;			// Rebuilt after an earlier eviction.
		bool Queued = false;			// Waiting in _PendingQueue.
		bool InFlight = false;			// Dispatched to the worker pool.
		bool LoadInView = false;		// Part of the match-start first view waited on by the load screen.
		bool DropWhenDone = false;		// From a previous theatre: discard when the worker finishes.
		bool FromDiskCache = false;
		double ColPsnr = 0.0, LightPsnr = 0.0;
	};

	struct PendingEntry
	{
		std::string Key;
		std::string Path;
		int First = 0;
		int Last = 0;
		uint32_t PayloadCrc = 0u;
		bool UseBc7 = false;
		bool Steady = false;
		SignSheetMath::RequestRank Rank;
	};

	struct WorkJob
	{
		std::string Key;
		std::string Path;
		int First = 0;
		int Last = 0;
		uint32_t PayloadCrc = 0u;
		bool UseBc7 = false;
		bool Steady = false;
	};

	struct DoneJob
	{
		std::string Key;
		std::unique_ptr<Made> Result;
		std::string Fault;
	};

	struct WorkerPool
	{
		std::mutex Mutex;
		std::condition_variable WorkCv;
		std::condition_variable DoneCv;
		std::deque<WorkJob> Work;
		std::vector<DoneJob> Done;
		std::vector<WorkerThread> Threads;
		size_t ActiveLimit = 2u;
		bool Stop = false;
	};

	// By the path of the file and the loop: the shape's memory may be given back and hold another one later.
	std::unordered_map<std::string, Sheet> _Sheets;
	std::unordered_set<std::string> _SeenBefore;
	std::vector<PendingEntry> _PendingQueue;
	WorkerPool _Pool;
	size_t _Bytes = 0u;
	size_t _InFlightCount = 0u;
	size_t _InFlightBytes = 0u;
	uint64_t _NextSeq = 1u;
	unsigned _Picture = 0u;
	unsigned _MatchStartPicture = 0u;
	unsigned _LastNoRoom = 0u;
	double _LastPicSec = 0.0;
	bool _HadNoRoom = false;
	bool _LoadMode = false;

	// Releases the vector's heap buffer for real (unlike `= {}`, which invokes initializer_list assignment and retains capacity).
	void Free_Texels(Sheet & sheet)
	{
		std::vector<uint8_t>().swap(sheet.Texels);
		if (sheet.RamBytes > 0u) {
			MemStats::Ram[MemStats::SIGNS].fetch_sub(int64_t(sheet.RamBytes), std::memory_order_relaxed);
			sheet.RamBytes = 0u;
		}
	}

	// On a worker thread, from the .BCS cache first and from the .TC32 file on miss.
	std::unique_ptr<Made> Make(std::string const & path, int first, int last, uint32_t payload_crc, bool use_bc7, bool steady)
	{
		std::unique_ptr<Made> made = std::make_unique<Made>();
		SignSheetMath::BcsKey const bcs_key{
			SignSheetMath::Normalize_Tc32_Name(path),
			int32_t(first),
			int32_t(last),
			payload_crc,
			use_bc7,
			steady,
			SignSheetMath::TBCS_VERSION
		};

		// Fast path: warm .BCS cache hit skips TC32 parse, Paint(), and BC7 encoding completely.
		if (payload_crc != 0u
			&& _BcsCache.Try_Read_Full(bcs_key, made->Lay, made->Texels, made->Compressed, made->ColPsnr, made->LightPsnr)) {
			made->FromDiskCache = true;
			made->TrackedRam = made->Texels.capacity();
			if (made->TrackedRam > 0u) {
				MemStats::Ram[MemStats::SIGNS].fetch_add(int64_t(made->TrackedRam), std::memory_order_relaxed);
			}
			return(made);
		}

		// Cold path: parse TC32, Paint(), optional BC7 encode, and persist to .BCS cache.
		// Track pre-Paint and Paint working buffers in MemStats::MODEL_CACHE so worker RAM is visible in BENCH mem.
		ScopedModelCacheRam work_ram;
		std::vector<uint8_t> bytes;
		tc32::Tc32File file;
		std::string fault;
		if (!tc32::ReadFile(path, bytes)) {
			return(made);
		}
		uint32_t actual_crc = payload_crc;
		if (actual_crc == 0u && bytes.size() >= 64u) {
			std::memcpy(&actual_crc, bytes.data() + 60u, sizeof(actual_crc));
		}
		work_ram.Set(bytes.capacity());
		if (!file.Parse(bytes.data(), bytes.size(), fault) || last > int(file.frames.size())) {
			return(made);
		}
		std::vector<uint8_t>().swap(bytes);

		std::vector<SignSheetMath::Picture> loop(size_t(last - first));
		size_t loop_bytes = 0u;
		for (int f = first; f < last; f++) {
			tc32::Tc32Frame & from = file.frames[size_t(f)];
			size_t const texels = size_t(from.w) * size_t(from.h);
			if ((from.flags & tc32::FF_PRESENT) == 0 || (from.flags & tc32::FF_SHADOW) != 0 || texels == 0u || from.rgba.size() < texels * 4u) {
				continue;
			}
			SignSheetMath::Picture & to = loop[size_t(f - first)];
			to.X = from.x;
			to.Y = from.y;
			to.W = from.w;
			to.H = from.h;
			to.Rgba = std::move(from.rgba);
			loop_bytes += to.Rgba.capacity();
			if (from.emissive.size() >= texels) {
				to.Emissive = std::move(from.emissive);
				loop_bytes += to.Emissive.capacity();
			}
		}
		int const file_scale = file.scale;
		std::vector<tc32::Tc32Frame>().swap(file.frames);
		work_ram.Set(loop_bytes);

		std::vector<uint8_t> rgba;
		if (steady && loop.size() > 1u) {
			int const frame_count = int(loop.size());
			SignSheetMath::Picture steady_pic = SignSheetMath::Collapse_Steady(loop);
			std::vector<SignSheetMath::Picture>().swap(loop);
			loop_bytes = steady_pic.Rgba.capacity() + steady_pic.Emissive.capacity();
			work_ram.Set(loop_bytes);
			made->Lay = SignSheetMath::Plan_Steady(steady_pic, frame_count, file_scale);
			if (!made->Lay.Valid()) {
				return(made);
			}
			std::vector<SignSheetMath::Picture> one(1u);
			one[0] = std::move(steady_pic);
			rgba = SignSheetMath::Paint(made->Lay, one, file_scale);
			work_ram.Set(rgba.capacity());
		} else {
			made->Lay = SignSheetMath::Plan(loop, file_scale);
			if (!made->Lay.Valid()) {
				return(made);
			}
			rgba = SignSheetMath::Paint(made->Lay, loop, file_scale);
			std::vector<SignSheetMath::Picture>().swap(loop);
			work_ram.Set(rgba.capacity());
		}

		if (use_bc7) {
			int const w0 = made->Lay.Width, h0 = made->Lay.Height, lt = made->Lay.LightTop;
			std::vector<uint8_t> bc7(SignSheetMath::Bc7_Chain_Bytes(w0, h0));
			work_ram.Set(rgba.capacity() + bc7.capacity());
			uint64_t col_sq = 0u, light_sq = 0u;
			// Both w0 and lt are multiples of 8, so mip 0 splits cleanly on block rows into colour and light regions.
			SignSheetBc7::Encode_Mip(rgba.data(), w0, lt, bc7.data(), &col_sq);
			made->ColPsnr = SignSheetBc7::Psnr(col_sq, size_t(w0) * size_t(lt));
			if (made->ColPsnr >= BC7_MIN_PSNR) {
				size_t const col_bc7 = SignSheetBc7::Mip_Bytes(w0, lt);
				SignSheetBc7::Encode_Mip(rgba.data() + size_t(w0) * size_t(lt) * 4u, w0, h0 - lt, bc7.data() + col_bc7, &light_sq, nullptr, true);
				made->LightPsnr = SignSheetBc7::Psnr(light_sq, size_t(w0) * size_t(h0 - lt));
			}
			if (made->ColPsnr >= BC7_MIN_PSNR && made->LightPsnr >= BC7_MIN_PSNR) {
				size_t src_off = size_t(w0) * size_t(h0) * 4u;
				size_t dst_off = SignSheetBc7::Mip_Bytes(w0, h0);
				for (int w = std::max(1, w0 / 2), h = std::max(1, h0 / 2); w0 > 1 || h0 > 1;) {
					SignSheetBc7::Encode_Mip(rgba.data() + src_off, w, h, bc7.data() + dst_off, nullptr, nullptr, true);
					src_off += size_t(w) * size_t(h) * 4u;
					dst_off += SignSheetBc7::Mip_Bytes(w, h);
					if (w == 1 && h == 1) {
						break;
					}
					w = std::max(1, w / 2);
					h = std::max(1, h / 2);
				}
				std::vector<uint8_t>().swap(rgba);
				made->Compressed = true;
				made->Texels = std::move(bc7);
			} else {
				std::vector<uint8_t>().swap(bc7);
				made->Texels = std::move(rgba);
			}
		} else {
			made->Texels = std::move(rgba);
		}
		work_ram.Set(0u);

		// Persist to .BCS disk cache (atomic temp-file rename + 512 MB LRU cap) for instant warm starts.
		if (actual_crc != 0u && made->Lay.Valid() && !made->Texels.empty()) {
			SignSheetMath::BcsKey write_key = bcs_key;
			write_key.PayloadCrc = actual_crc;
			_BcsCache.Write(write_key, made->Lay, made->Texels, made->Compressed, made->ColPsnr, made->LightPsnr);
		}

		made->TrackedRam = made->Texels.capacity();
		if (made->TrackedRam > 0u) {
			MemStats::Ram[MemStats::SIGNS].fetch_add(int64_t(made->TrackedRam), std::memory_order_relaxed);
		}
		return(made);
	}

	void Worker_Main(size_t worker_id)
	{
		BgThread::Configure_Worker(L"SignSheet", true);
		std::unique_lock<std::mutex> lock(_Pool.Mutex);
		for (;;) {
			_Pool.WorkCv.wait(lock, [worker_id] {
				return(_Pool.Stop || (worker_id < _Pool.ActiveLimit && !_Pool.Work.empty()));
			});
			if (_Pool.Stop) {
				return;
			}
			WorkJob job = std::move(_Pool.Work.front());
			_Pool.Work.pop_front();
			lock.unlock();

			DoneJob done;
			done.Key = std::move(job.Key);
			try {
				BgQuota::Permit const permit(BgQuota::Class::HeavyCpu);
				done.Result = Make(job.Path, job.First, job.Last, job.PayloadCrc, job.UseBc7, job.Steady);
			} catch (std::exception const & fault) {
				done.Fault = fault.what();
			} catch (...) {
				done.Fault = "unknown error";
			}

			lock.lock();
			_Pool.Done.push_back(std::move(done));
			_Pool.DoneCv.notify_all();
		}
	}

	void Set_Active_Workers(size_t limit)
	{
		tc32::Crc32(nullptr, 0);	// Initialize the CRC table before workers parse .TC32 files concurrently.
		std::lock_guard<std::mutex> lock(_Pool.Mutex);
		_Pool.Stop = false;
		_Pool.ActiveLimit = std::max<size_t>(limit, 1u);
		while (_Pool.Threads.size() < _Pool.ActiveLimit) {
			size_t const id = _Pool.Threads.size();
			_Pool.Threads.emplace_back(Worker_Main, id);
		}
		_Pool.WorkCv.notify_all();
	}

	void Give_Back(Sheet & sheet)
	{
		if (bgfx::isValid(sheet.Texture)) {
			bgfx::destroy(sheet.Texture);
			sheet.Texture = BGFX_INVALID_HANDLE;
		}
		if (sheet.Bytes > 0u) {
			_Bytes -= std::min(_Bytes, sheet.Bytes);
			MemStats::Card[MemStats::SIGNS].fetch_sub(int64_t(sheet.Bytes), std::memory_order_relaxed);
			sheet.Bytes = 0u;
		}
		sheet.TailBytes = 0u;
		sheet.PendingBytes = 0u;
		sheet.IsTiled = false;
		sheet.HighDemoted = false;
		sheet.CurMinLod = 0.0f;
		sheet.TargetMinLod = 0.0f;
		sheet.LoadInView = false;
		Free_Texels(sheet);
	}

	// Uploads remaining high mips [NextUploadMip .. 0] of a D3D12 tiled sign sheet coarse-to-fine within `budget`.
	size_t Send_Tiled(std::string const & name, Sheet & sheet, size_t budget)
	{
		if (!sheet.IsTiled || !bgfx::isValid(sheet.Texture) || sheet.Texels.empty() || sheet.TailMip == 0u) {
			Free_Texels(sheet);
			return(0u);
		}
		size_t sent_total = 0u;
		while (budget > 0u || sent_total == 0u) {
			int const mip = int(sheet.NextUploadMip);
			int const mw = std::max(1, sheet.Lay.Width >> mip);
			int const mh = std::max(1, sheet.Lay.Height >> mip);
			size_t const off = SignSheetMath::Mip_Offset_Bytes(sheet.Lay.Width, sheet.Lay.Height, mip, sheet.Compressed);
			size_t const bytes = SignSheetMath::Mip_Bytes(sheet.Lay.Width, sheet.Lay.Height, mip, sheet.Compressed);
			if (off + bytes > sheet.Texels.size()) {
				Free_Texels(sheet);
				return(sent_total);
			}
			uint32_t const row_pitch = sheet.Compressed ? uint32_t(((mw + 3) / 4) * 16) : uint32_t(mw * 4);
			if (!g_bgfxHooks.Upload_Tiled_Mip(sheet.Texture, uint8_t(mip), sheet.Texels.data() + off, uint32_t(bytes),
				uint16_t(mw), uint16_t(mh), row_pitch)) {
				// Fallback if tiled queue refused: keep tail clamped safely.
				Free_Texels(sheet);
				return(sent_total);
			}
			sheet.Bytes += bytes;
			_Bytes += bytes;
			MemStats::Card[MemStats::SIGNS].fetch_add(int64_t(bytes), std::memory_order_relaxed);
			sheet.TargetMinLod = float(mip);
			sent_total += bytes;
			budget -= std::min(budget, bytes);
			if (mip == 0) {
				Free_Texels(sheet);
				DebugString("[SIGNSHEET] ready %s %dx%d BC7-tiled cells=%d/%d bytes=%zuKB tail=%zuKB psnr=%.1f/%.1f pics=%u%s%s\n",
					name.c_str(), sheet.Lay.Width, sheet.Lay.Height,
					sheet.Lay.Unique, sheet.Lay.Count, sheet.Bytes / 1024u, sheet.TailBytes / 1024u,
					sheet.ColPsnr, sheet.LightPsnr, _Picture - sheet.Started,
					sheet.FromDiskCache ? " bcs" : "", sheet.Reasked ? " reasked" : "");
				return(sent_total);
			}
			--sheet.NextUploadMip;
			if (budget == 0u) {
				break;
			}
		}
		return(sent_total);
	}

	// Sends rows (or 4x4 block rows for BC7) of a sheet up to `budget` bytes (always at least one row/block-row). Returns bytes sent.
	size_t Send(std::string const & name, Sheet & sheet, size_t budget)
	{
		if (sheet.IsTiled) {
			return(Send_Tiled(name, sheet, budget));
		}
		size_t sent_total = 0u;
		for (size_t left = budget; left > 0u;) {
			sheet.Sent = SignSheetMath::Next_Slice(sheet.Lay.Width, sheet.Lay.Height, sheet.Sent, left, sheet.Compressed);
			if (sheet.Sent.Rows == 0 || sheet.Sent.At + sheet.Sent.Bytes > sheet.Texels.size()) {
				Free_Texels(sheet);
				return(sent_total);
			}
			bgfx::updateTexture2D(sheet.Texture, 0, uint8_t(sheet.Sent.Mip), 0, uint16_t(sheet.Sent.Y), uint16_t(sheet.Sent.Width), uint16_t(sheet.Sent.Rows),
				bgfx::copy(sheet.Texels.data() + sheet.Sent.At, uint32_t(sheet.Sent.Bytes)));
			sent_total += sheet.Sent.Bytes;
			left -= std::min(left, sheet.Sent.Bytes);
			if (sheet.Sent.At + sheet.Sent.Bytes >= sheet.Texels.size()) {
				Free_Texels(sheet);
				DebugString("[SIGNSHEET] ready %s %dx%d %s cells=%d/%d bytes=%zuKB psnr=%.1f/%.1f pics=%u%s%s\n",
					name.c_str(), sheet.Lay.Width, sheet.Lay.Height, sheet.Compressed ? "BC7" : "RGBA8",
					sheet.Lay.Unique, sheet.Lay.Count, sheet.Bytes / 1024u, sheet.ColPsnr, sheet.LightPsnr,
					_Picture - sheet.Started, sheet.FromDiskCache ? " bcs" : "", sheet.Reasked ? " reasked" : "");
				return(sent_total);
			}
		}
		return(sent_total);
	}

	bool Take_In(std::string const & name, Sheet & sheet, std::unique_ptr<Made> made, std::string const & fault)
	{
		if (!fault.empty()) {
			DebugString("[SIGNSHEET] %s: %s\n", name.c_str(), fault.c_str());
		}
		if (made == nullptr || !made->Lay.Valid()) {
			if (!sheet.IsTiled || !bgfx::isValid(sheet.Texture)) {
				sheet.Refused = true;
			}
			sheet.LoadInView = false;
			return(false);
		}
		SignSheetMath::Layout const & lay = made->Lay;
		if (uint32_t(std::max(lay.Width, lay.Height)) > bgfx::getCaps()->limits.maxTextureSize) {
			if (!sheet.IsTiled || !bgfx::isValid(sheet.Texture)) {
				sheet.Refused = true;
			}
			sheet.LoadInView = false;
			return(false);
		}

		// Re-promoting a demoted tiled sheet reuses its existing bgfx::TextureHandle with 0 new texture creates.
		if (sheet.IsTiled && sheet.HighDemoted && bgfx::isValid(sheet.Texture)
			&& sheet.Lay.Width == lay.Width && sheet.Lay.Height == lay.Height && sheet.Compressed == made->Compressed) {
			sheet.Texels = std::move(made->Texels);
			sheet.RamBytes = made->TrackedRam;
			made->TrackedRam = 0u;
			sheet.FromDiskCache = made->FromDiskCache;
			sheet.HighDemoted = false;
			sheet.NextUploadMip = (sheet.TailMip > 0u) ? uint16_t(sheet.TailMip - 1u) : 0u;
			return(true);
		}

		size_t const tex_bytes = made->Texels.size();
		sheet.Lay = std::move(made->Lay);
		sheet.Compressed = made->Compressed;
		sheet.FromDiskCache = made->FromDiskCache;
		sheet.ColPsnr = made->ColPsnr;
		sheet.LightPsnr = made->LightPsnr;
		sheet.Texels = std::move(made->Texels);
		sheet.RamBytes = made->TrackedRam;
		made->TrackedRam = 0u;
		sheet.Sent = {};
		sheet.IsTiled = false;
		sheet.HighDemoted = false;
		sheet.TailMip = 0u;
		sheet.TailBytes = 0u;
		sheet.CurMinLod = 0.0f;
		sheet.TargetMinLod = 0.0f;

		sheet.Texture = bgfx::createTexture2D(uint16_t(sheet.Lay.Width), uint16_t(sheet.Lay.Height), true, 1,
			sheet.Compressed ? bgfx::TextureFormat::BC7 : bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		if (!bgfx::isValid(sheet.Texture)) {
			Free_Texels(sheet);
			sheet.Refused = true;
			sheet.LoadInView = false;
			return(true);
		}

		// D3D12 Tiled path: map & upload the <=128px BC7 tail immediately so the 3D sign lights on frame 1,
		// then stream higher mips smoothly via hardware ResourceMinLODClamp.
		int const tail_mip = SignSheetMath::Tail_Start_Mip(sheet.Lay.Width, sheet.Lay.Height, SignSheetMath::TAIL_MAX_DIM);
		if (sheet.Compressed && tail_mip > 0 && std::max(sheet.Lay.Width, sheet.Lay.Height) >= 512
			&& g_bgfxHooks.Tiled_Streaming_Available()
			&& g_bgfxHooks.Register_Tiled_Texture(sheet.Texture, uint8_t(tail_mip), float(tail_mip))) {
			int const mip_count = SignSheetMath::Mip_Count(sheet.Lay.Width, sheet.Lay.Height);
			std::vector<BgfxHooks::TiledMipUpload> tail_uploads;
			tail_uploads.reserve(size_t(std::max(1, mip_count - tail_mip)));
			size_t tail_bytes = 0u;
			bool tail_valid = true;
			for (int m = tail_mip; m < mip_count; ++m) {
				int const mw = std::max(1, sheet.Lay.Width >> m);
				int const mh = std::max(1, sheet.Lay.Height >> m);
				size_t const off = SignSheetMath::Mip_Offset_Bytes(sheet.Lay.Width, sheet.Lay.Height, m, true);
				size_t const mbytes = SignSheetMath::Mip_Bytes(sheet.Lay.Width, sheet.Lay.Height, m, true);
				if (off + mbytes > sheet.Texels.size()) {
					tail_valid = false;
					break;
				}
				BgfxHooks::TiledMipUpload u{};
				u.Mip = uint8_t(m);
				u.Width = uint16_t(mw);
				u.Height = uint16_t(mh);
				u.RowPitch = uint32_t(((mw + 3) / 4) * 16);
				u.Data = sheet.Texels.data() + off;
				u.SizeBytes = uint32_t(mbytes);
				tail_uploads.push_back(u);
				tail_bytes += mbytes;
			}
			if (tail_valid && !tail_uploads.empty()
				&& g_bgfxHooks.Map_And_Upload_Tiled_Mips(sheet.Texture, tail_uploads.data(), uint32_t(tail_uploads.size()))) {
				sheet.IsTiled = true;
				sheet.TailMip = uint16_t(tail_mip);
				sheet.NextUploadMip = uint16_t(tail_mip - 1);
				sheet.CurMinLod = float(tail_mip);
				sheet.TargetMinLod = float(tail_mip);
				sheet.TailBytes = tail_bytes;
				sheet.Bytes = tail_bytes;
				_Bytes += sheet.Bytes;
				MemStats::Card[MemStats::SIGNS].fetch_add(int64_t(sheet.Bytes), std::memory_order_relaxed);
				return(true);
			}
		}

		sheet.Bytes = tex_bytes;
		_Bytes += sheet.Bytes;
		MemStats::Card[MemStats::SIGNS].fetch_add(int64_t(sheet.Bytes), std::memory_order_relaxed);
		return(true);
	}

	void Take_Completed(bool upload_all)
	{
		std::vector<DoneJob> done;
		{
			std::lock_guard<std::mutex> lock(_Pool.Mutex);
			done.swap(_Pool.Done);
		}
		for (DoneJob & job : done) {
			auto const it = _Sheets.find(job.Key);
			if (it == _Sheets.end()) {
				continue;
			}
			Sheet & sheet = it->second;
			if (sheet.InFlight) {
				if (_InFlightCount > 0u) {
					--_InFlightCount;
				}
				_InFlightBytes -= std::min(_InFlightBytes, sheet.PendingBytes);
				sheet.InFlight = false;
				sheet.PendingBytes = 0u;
			}
			if (sheet.DropWhenDone) {
				sheet.DropWhenDone = false;
				if (bgfx::isValid(sheet.Texture)
					&& SignSheetMath::Should_Release_On_Theater_Change(sheet.Bytes, false, sheet.Asked, _MatchStartPicture)) {
					Give_Back(sheet);
				}
				if (!bgfx::isValid(sheet.Texture) && !sheet.Queued) {
					_Sheets.erase(it);
				}
				continue;
			}
			if (Take_In(it->first, sheet, std::move(job.Result), job.Fault) && upload_all && !sheet.Texels.empty()) {
				Send(it->first, sheet, SIZE_MAX);
				if (sheet.IsTiled && sheet.Texels.empty()) {
					// Match-start synchronous wait finishes with crisp mip 0 immediately.
					sheet.CurMinLod = 0.0f;
					sheet.TargetMinLod = 0.0f;
					g_bgfxHooks.Set_Texture_Min_Lod_Clamp(sheet.Texture, 0.0f);
				}
			}
		}
	}

	void Dispatch_Workers(void)
	{
		size_t const play_limit = Play_Worker_Limit();
		size_t const burst_limit = Load_Worker_Limit();
		if (_InFlightCount >= burst_limit || _PendingQueue.empty()) {
			return;
		}
		size_t const kept_bytes = Kept_Bytes_Now();
		while (_InFlightCount < burst_limit && !_PendingQueue.empty()) {
			// Pick highest-priority pending request (queue is bounded by distinct signs on the map).
			size_t best = 0u;
			for (size_t i = 1u; i < _PendingQueue.size(); ++i) {
				if (SignSheetMath::Higher_Priority(_PendingQueue[i].Rank, _PendingQueue[best].Rank)) {
					best = i;
				}
			}
			bool const is_in_view = (_PendingQueue[best].Rank.Tier == SignSheetMath::Priority::InView);
			// In-view signs waiting on screen may use all load-mode workers (still below normal priority); look-ahead stays within play_limit.
			size_t const limit = (_LoadMode || is_in_view) ? burst_limit : play_limit;
			if (_InFlightCount >= limit) {
				break;
			}
			PendingEntry entry = std::move(_PendingQueue[best]);
			_PendingQueue[best] = std::move(_PendingQueue.back());
			_PendingQueue.pop_back();

			auto const it = _Sheets.find(entry.Key);
			if (it == _Sheets.end()) {
				continue;
			}
			Sheet & sheet = it->second;
			sheet.Queued = false;
			if (sheet.Refused || sheet.InFlight || (bgfx::isValid(sheet.Texture) && !sheet.HighDemoted)) {
				continue;
			}
			if (!is_in_view && !SignSheetMath::Ahead_Fits_Kept(_Bytes, _InFlightBytes, entry.Rank.Estimate, kept_bytes)) {
				continue;
			}
			if (!Has_Room(_Bytes, _InFlightBytes, entry.Rank.Estimate)) {
				if (is_in_view) {
					_HadNoRoom = true;
					_LastNoRoom = _Picture;
					sheet.LoadInView = false;
				}
				continue;
			}
			Set_Active_Workers(limit);
			sheet.InFlight = true;
			sheet.DropWhenDone = false;
			sheet.PendingBytes = entry.Rank.Estimate;
			sheet.Started = _Picture;
			sheet.Reasked = (_SeenBefore.count(entry.Key) != 0u);
			_SeenBefore.insert(entry.Key);
			++_InFlightCount;
			_InFlightBytes += entry.Rank.Estimate;

			WorkJob job{ entry.Key, std::move(entry.Path), entry.First, entry.Last, entry.PayloadCrc, entry.UseBc7, entry.Steady };
			{
				std::lock_guard<std::mutex> lock(_Pool.Mutex);
				_Pool.Work.push_back(std::move(job));
			}
			_Pool.WorkCv.notify_all();	// One alone could be a worker that only loads: it would sleep on and nobody take the job.
		}
	}

	void Enqueue_Request(std::string const & key, tc32::TcSprite const & art, int first, int last, SignSheetMath::Priority tier, float away, bool load_in_view, bool steady)
	{
		double const now_sec = Now_Sec();
		Sheet & sheet = _Sheets[key];
		if (tier == SignSheetMath::Priority::InView) {
			sheet.Asked = _Picture;
			sheet.LastAskedSec = now_sec;
		} else {
			sheet.LookAheadPicture = _Picture;
			sheet.LastLookAheadSec = now_sec;
			if (!bgfx::isValid(sheet.Texture) && !sheet.InFlight && !sheet.Queued) {
				sheet.Asked = _Picture;
				sheet.LastAskedSec = now_sec;
			}
		}
		if (load_in_view) {
			sheet.LoadInView = true;
		}
		if (sheet.Refused || sheet.InFlight || (bgfx::isValid(sheet.Texture) && !sheet.HighDemoted)) {
			return;
		}
		bool const use_bc7 = Supports_Bc7();
		size_t const estimate = Estimate_Bytes(art.file, first, last, use_bc7, steady);
		if (estimate == 0u) {
			if (!sheet.IsTiled || !bgfx::isValid(sheet.Texture)) {
				sheet.Refused = true;
			}
			sheet.LoadInView = false;
			return;
		}
		SignSheetMath::RequestRank const rank{ tier, _Picture, away, estimate, _NextSeq++ };
		if (sheet.Queued) {
			for (PendingEntry & existing : _PendingQueue) {
				if (existing.Key == key) {
					if (SignSheetMath::Higher_Priority(rank, existing.Rank)) {
						existing.Rank = rank;
					}
					break;
				}
			}
		} else {
			sheet.Queued = true;
			_PendingQueue.push_back({ key, art.file.path, first, last, art.file.payload_crc, use_bc7, steady, rank });
		}
		Dispatch_Workers();
	}

	size_t Count_Load_In_View_Pending(void)
	{
		size_t count = 0u;
		for (auto const & kv : _Sheets) {
			Sheet const & s = kv.second;
			if (s.LoadInView && !s.Refused && (!bgfx::isValid(s.Texture) || !s.Texels.empty())) {
				if (s.Queued || s.InFlight || !s.Texels.empty()) {
					++count;
				}
			}
		}
		return(count);
	}
}


static bool Find_With_Art(tc32::TcSprite const * art, int canvas_w, int canvas_h, int first, int last, int frame, int next, float mix, GpuMeshSign & sign, bool steady)
{
	if (art == NULL || art->file.path.empty() || !SignSheetMath::Loop_Range_Valid(first, last) || frame < first || frame >= last || last > int(art->file.frames.size())) {
		return(false);
	}
	bool const auto_steady = SignSheetMath::Is_Tokyo_Neon_File(art->file.path);
	bool const use_steady = steady || auto_steady;
	std::string key = art->file.path + '|' + std::to_string(first) + '|' + std::to_string(last);
	if (use_steady && !auto_steady) {
		key += "|S";
	}
	Sheet & sheet = _Sheets[key];
	sheet.Asked = _Picture;
	sheet.LastAskedSec = Now_Sec();
	if (sheet.Refused) {
		return(false);
	}
	if (!bgfx::isValid(sheet.Texture)) {
		Enqueue_Request(key, *art, first, last, SignSheetMath::Priority::InView, 0.0f, false, use_steady);
		FrameProf::Add(FrameProf::S_V_Sign_Standin, 1.0);
		return(false);
	}
	if (sheet.IsTiled) {
		if (sheet.HighDemoted && !sheet.InFlight && !sheet.Queued) {
			Enqueue_Request(key, *art, first, last, SignSheetMath::Priority::InView, 0.0f, false, use_steady);
		}
		if (sheet.HighDemoted || !sheet.Texels.empty() || sheet.CurMinLod > 0.05f) {
			FrameProf::Add(FrameProf::S_V_Sign_Standin, 1.0);
		}
	} else if (!sheet.Texels.empty()) {
		FrameProf::Add(FrameProf::S_V_Sign_Standin, 1.0);
		return(false);
	}

	SignSheetMath::Layout const & lay = sheet.Lay;
	float const across = 1.0f / float(lay.Width), down = 1.0f / float(lay.Height);
	sign.Texture = sheet.Texture.idx;
	sign.Box[0] = float(lay.X - SignSheetMath::HALO - canvas_w / 2);
	sign.Box[1] = float(lay.Y - SignSheetMath::HALO - canvas_h / 2);
	sign.Box[2] = float(lay.W + 2 * SignSheetMath::HALO);
	sign.Box[3] = float(lay.H + 2 * SignSheetMath::HALO);
	int const max_cell = std::max(0, lay.Count - 1);
	int const c0 = std::clamp(frame - first, 0, max_cell);
	int const c1 = (next >= first && next < last) ? std::clamp(next - first, 0, max_cell) : c0;
	int const cells[2] = { c0, c1 };
	for (int i = 0; i < 2; i++) {
		lay.Colour_At(cells[i], sign.Colour[2 * i], sign.Colour[2 * i + 1]);
		lay.Light_At(cells[i], sign.Light[2 * i], sign.Light[2 * i + 1]);
		sign.Colour[2 * i] *= across;
		sign.Colour[2 * i + 1] *= down;
		sign.Light[2 * i] *= across;
		sign.Light[2 * i + 1] *= down;
	}
	sign.Step[0] = float(lay.Scale) * across;
	sign.Step[1] = float(lay.Scale) * down;
	sign.Step[2] = float(lay.LightScale) * across;
	sign.Step[3] = float(lay.LightScale) * down;
	sign.Mix = (lay.Cell_Of(cells[1]) != lay.Cell_Of(cells[0])) ? mix : 0.0f;
	sign.Scale = float(lay.Scale);
	return(true);
}

static bool Takes_With_Art(tc32::TcSprite const * art, int first, int last)
{
	if (art == NULL || art->file.path.empty() || !SignSheetMath::Loop_Range_Valid(first, last) || last > int(art->file.frames.size())) {
		return(false);
	}
	std::string const key = art->file.path + '|' + std::to_string(first) + '|' + std::to_string(last);
	auto const it = _Sheets.find(key);
	if (it != _Sheets.end() && it->second.Refused) {
		return(false);
	}
	return(true);
}

static void Preload_With_Art(tc32::TcSprite const * art, int first, int last, float away, bool in_view)
{
	if (art == NULL || art->file.path.empty() || !SignSheetMath::Loop_Range_Valid(first, last) || last > int(art->file.frames.size())) {
		return;
	}
	std::string const key = art->file.path + '|' + std::to_string(first) + '|' + std::to_string(last);
	bool const steady = SignSheetMath::Is_Tokyo_Neon_File(art->file.path);
	Enqueue_Request(key, *art, first, last, in_view ? SignSheetMath::Priority::InView : SignSheetMath::Priority::Ahead, away, in_view, steady);
}

static void Request_Ahead_With_Art(tc32::TcSprite const * art, int first, int last, float away)
{
	if (art == NULL || art->file.path.empty() || !SignSheetMath::Loop_Range_Valid(first, last) || last > int(art->file.frames.size())) {
		return;
	}
	std::string const key = art->file.path + '|' + std::to_string(first) + '|' + std::to_string(last);
	auto const it = _Sheets.find(key);
	if (it != _Sheets.end()) {
		it->second.LookAheadPicture = _Picture;
		it->second.LastLookAheadSec = Now_Sec();
		if (it->second.Refused || it->second.InFlight || (bgfx::isValid(it->second.Texture) && !it->second.HighDemoted)) {
			return;
		}
	}
	if (_Bytes + _InFlightBytes >= Kept_Bytes_Now()) {
		return;
	}
	bool const steady = SignSheetMath::Is_Tokyo_Neon_File(art->file.path);
	Enqueue_Request(key, *art, first, last, SignSheetMath::Priority::Ahead, away, false, steady);
}

static tc32::TcSprite const * Lookup_Standalone(char const * art_filename)
{
	if (art_filename == nullptr || art_filename[0] == '\0' || !Tc32_Is_Shown()) {
		return(nullptr);
	}
	int const theater = (Scen != nullptr) ? static_cast<int>(Scen->Theater) : -1;
	return(tc32::TcRegistry::Instance().FindByName(art_filename, true, theater, tc32::TcRegistry::DrawForm()));
}

bool SignSheet::Find(ShapeSet const * shape, int first, int last, int frame, int next, float mix, GpuMeshSign & sign, bool steady)
{
	if (shape == NULL || !SignSheetMath::Loop_Range_Valid(first, last) || frame < first || frame >= last) {
		return(false);
	}
	tc32::TcSprite const * const art = Tc32_Draw_Sprite(shape, frame);
	return(Find_With_Art(art, shape->Get_Width(), shape->Get_Height(), first, last, frame, next, mix, sign, steady));
}

bool SignSheet::Find_By_File(char const * art_filename, int first, int last, int frame, int next, float mix, GpuMeshSign & sign, bool steady)
{
	tc32::TcSprite const * const art = Lookup_Standalone(art_filename);
	if (art == nullptr) {
		return(false);
	}
	return(Find_With_Art(art, int(art->file.canvas_w), int(art->file.canvas_h), first, last, frame, next, mix, sign, steady));
}


bool SignSheet::Takes(ShapeSet const * shape, int first, int last)
{
	if (shape == NULL || !SignSheetMath::Loop_Range_Valid(first, last)) {
		return(false);
	}
	if (SignSheetMath::Room_Hold_Active(_HadNoRoom, _Picture, _LastNoRoom)) {
		return(false);
	}
	return(Takes_With_Art(Tc32_Draw_Sprite(shape, -1), first, last));
}

bool SignSheet::Takes_By_File(char const * art_filename, int first, int last)
{
	if (!SignSheetMath::Loop_Range_Valid(first, last) || SignSheetMath::Room_Hold_Active(_HadNoRoom, _Picture, _LastNoRoom)) {
		return(false);
	}
	return(Takes_With_Art(Lookup_Standalone(art_filename), first, last));
}


bool SignSheet::Room_Held(void)
{
	return(SignSheetMath::Room_Hold_Active(_HadNoRoom, _Picture, _LastNoRoom));
}


void SignSheet::Begin_Match_Preload(void)
{
	++_Picture;
	_MatchStartPicture = _Picture;
	for (PendingEntry const & entry : _PendingQueue) {
		auto const it = _Sheets.find(entry.Key);
		if (it != _Sheets.end()) {
			it->second.Queued = false;
			it->second.LoadInView = false;
		}
	}
	_PendingQueue.clear();
}


void SignSheet::Release_Older_Than_Match(void)
{
	Take_Completed(false);
	size_t freed_count = 0u;
	size_t const before = _Bytes;
	for (auto it = _Sheets.begin(); it != _Sheets.end(); ) {
		Sheet & sheet = it->second;
		if (sheet.InFlight) {
			sheet.DropWhenDone = true;
			++it;
		} else if (SignSheetMath::Should_Release_On_Theater_Change(sheet.Bytes, sheet.InFlight, sheet.Asked, _MatchStartPicture)) {
			Give_Back(sheet);
			it = _Sheets.erase(it);
			++freed_count;
		} else {
			++it;
		}
	}
	_SeenBefore.clear();
	_HadNoRoom = false;
	if (freed_count > 0u) {
		DebugString("[SIGNSHEET] theater change freed %zu sheets (%.1f MB freed, %.1f MB left)\n",
			freed_count, double(before - _Bytes) / (1024.0 * 1024.0), double(_Bytes) / (1024.0 * 1024.0));
	}
}


void SignSheet::Begin_Match_Load(void)
{
	_LoadMode = true;
	Set_Active_Workers(Load_Worker_Limit());
}


void SignSheet::Preload(ShapeSet const * shape, int first, int last, float away, bool in_view)
{
	if (shape == NULL || !SignSheetMath::Loop_Range_Valid(first, last)) {
		return;
	}
	if (!in_view && Room_Held()) {
		return;
	}
	Preload_With_Art(Tc32_Draw_Sprite(shape, -1), first, last, away, in_view);
}

void SignSheet::Preload_By_File(char const * art_filename, int first, int last, float away, bool in_view)
{
	if (!SignSheetMath::Loop_Range_Valid(first, last) || (!in_view && Room_Held())) {
		return;
	}
	Preload_With_Art(Lookup_Standalone(art_filename), first, last, away, in_view);
}


void SignSheet::Wait_Match_Start(int budget_ms)
{
	auto const start = WallClock::now();
	auto const deadline = start + std::chrono::milliseconds(std::max(budget_ms, 0));

	Take_Completed(true);
	Dispatch_Workers();
	size_t total_in_view = 0u;
	for (auto const & kv : _Sheets) {
		if (kv.second.LoadInView && !kv.second.Refused) {
			++total_in_view;
		}
	}
	while (Count_Load_In_View_Pending() > 0u) {
		Take_Completed(true);
		Dispatch_Workers();
		if (Count_Load_In_View_Pending() == 0u) {
			break;
		}
		auto const now = WallClock::now();
		if (now >= deadline) {
			break;
		}
		auto const wake = std::min(deadline, now + std::chrono::milliseconds(5));
		std::unique_lock<std::mutex> lock(_Pool.Mutex);
		_Pool.DoneCv.wait_until(lock, wake, [] { return(!_Pool.Done.empty()); });
	}
	Take_Completed(true);
	for (auto & kv : _Sheets) {
		if (!kv.second.Texels.empty()) {
			Send(kv.first, kv.second, SIZE_MAX);
			if (kv.second.IsTiled && kv.second.Texels.empty()) {
				kv.second.CurMinLod = 0.0f;
				kv.second.TargetMinLod = 0.0f;
				g_bgfxHooks.Set_Texture_Min_Lod_Clamp(kv.second.Texture, 0.0f);
			}
		}
	}
	size_t ready_in_view = 0u;
	for (auto & kv : _Sheets) {
		if (kv.second.LoadInView) {
			if (bgfx::isValid(kv.second.Texture) && (kv.second.IsTiled || kv.second.Texels.empty())) {
				++ready_in_view;
			}
			kv.second.LoadInView = false;
		}
	}
	int const ms = int(std::chrono::duration_cast<std::chrono::milliseconds>(WallClock::now() - start).count());
	DebugString("[SIGNSHEET] match load: %zu/%zu in-view ready, %zu ahead queued, %zu in-flight, %d ms, %.1f MB held\n",
		ready_in_view, total_in_view, _PendingQueue.size(), _InFlightCount, ms, double(_Bytes) / (1024.0 * 1024.0));
}


void SignSheet::Request_Ahead(ShapeSet const * shape, int first, int last, float away)
{
	if (shape == NULL || !SignSheetMath::Loop_Range_Valid(first, last) || Room_Held()) {
		return;
	}
	Request_Ahead_With_Art(Tc32_Draw_Sprite(shape, -1), first, last, away);
}

void SignSheet::Request_Ahead_By_File(char const * art_filename, int first, int last, float away)
{
	if (!SignSheetMath::Loop_Range_Valid(first, last) || Room_Held()) {
		return;
	}
	Request_Ahead_With_Art(Lookup_Standalone(art_filename), first, last, away);
}


bool SignSheet::Ahead_Full(void)
{
	return(Room_Held() || _Bytes + _InFlightBytes >= Kept_Bytes_Now());
}


void SignSheet::Begin_Picture(void)
{
	++_Picture;
	double const now_sec = Now_Sec();
	double const dt_sec = (_LastPicSec > 0.0 && now_sec >= _LastPicSec) ? std::min(now_sec - _LastPicSec, 0.25) : 0.0;
	_LastPicSec = now_sec;

	if (_LoadMode) {
		// Before the first picture draws: finish uploading every sheet completed during load_screen_end/Warm_Up, then switch to play workers.
		Take_Completed(true);
		for (auto & kv : _Sheets) {
			if (!kv.second.Texels.empty()) {
				Send(kv.first, kv.second, SIZE_MAX);
				if (kv.second.IsTiled && kv.second.Texels.empty()) {
					kv.second.CurMinLod = 0.0f;
					kv.second.TargetMinLod = 0.0f;
					g_bgfxHooks.Set_Texture_Min_Lod_Clamp(kv.second.Texture, 0.0f);
				}
			}
		}
		_LoadMode = false;
		Set_Active_Workers(Play_Worker_Limit());
		Dispatch_Workers();
		return;
	}

	Take_Completed(false);

	// Upload ready slices, in-view sheets first, using the per-picture budget across as many sheets as fit.
	struct UploadItem
	{
		std::string const * Name;
		Sheet * Target;
		bool InView;
		unsigned Asked;
	};
	std::vector<UploadItem> uploads;
	bool any_in_view = false;
	for (auto & kept : _Sheets) {
		if (!kept.second.Texels.empty()) {
			bool const iv = (_Picture - kept.second.Asked <= 2u);
			any_in_view = any_in_view || iv;
			uploads.push_back({ &kept.first, &kept.second, iv, kept.second.Asked });
		}
	}
	if (!uploads.empty()) {
		std::sort(uploads.begin(), uploads.end(), [](UploadItem const & a, UploadItem const & b) {
			if (a.InView != b.InView) return(a.InView);
			return(a.Asked > b.Asked);
		});
		size_t budget = any_in_view ? SLICE_BYTES_IN_VIEW : SLICE_BYTES;
		for (UploadItem const & item : uploads) {
			if (budget == 0u) {
				break;
			}
			size_t const sent = Send(*item.Name, *item.Target, budget);
			budget -= std::min(budget, sent);
		}
	}

	// Smoothly ramp hardware ResourceMinLODClamp on tiled sheets whose higher mips have landed.
	if (dt_sec > 0.0) {
		for (auto & kv : _Sheets) {
			Sheet & sheet = kv.second;
			if (sheet.IsTiled && bgfx::isValid(sheet.Texture) && sheet.CurMinLod > sheet.TargetMinLod) {
				sheet.CurMinLod = BgfxHooks::Advance_Min_Lod_Clamp(sheet.CurMinLod, sheet.TargetMinLod, float(dt_sec),
					BgfxHooks::DEFAULT_LOD_RAMP_SEC, float(std::max<uint16_t>(1u, sheet.TailMip)));
				g_bgfxHooks.Set_Texture_Min_Lod_Clamp(sheet.Texture, sheet.CurMinLod);
			}
		}
	}

	// Demote stale queued in-view entries that were not drawn in recent pictures so newly visible signs jump ahead.
	for (PendingEntry & entry : _PendingQueue) {
		if (entry.Rank.Tier == SignSheetMath::Priority::InView && _Picture - entry.Rank.Asked > 4u) {
			entry.Rank.Tier = SignSheetMath::Priority::Stale;
		}
	}
	Dispatch_Workers();

	// Wall-clock idle eviction (6 / 10 / 20 / 60 s by GPU tier) under tier-scaled Kept_Bytes (128 / 192 / 256 / 384 MB).
	size_t const kept_bytes = Kept_Bytes_Now();
	double const idle_sec = Idle_Evict_Sec_Now();

	// Pass 1 (D3D12 tiled sheets): demote high mips back to the 64 KB tile pool first, keeping the 128px tail & handle alive.
	while (_Bytes > kept_bytes) {
		auto oldest = _Sheets.end();
		bool oldest_in_ahead = true;
		for (auto it = _Sheets.begin(); it != _Sheets.end(); ++it) {
			Sheet const & s = it->second;
			if (!s.IsTiled || s.HighDemoted || !bgfx::isValid(s.Texture) || s.Bytes <= s.TailBytes) {
				continue;
			}
			double const idle = now_sec - s.LastAskedSec;
			if (idle <= idle_sec) {
				continue;
			}
			bool const in_ahead = (now_sec - s.LastLookAheadSec <= LOOKAHEAD_RECENT_SEC);
			if (oldest == _Sheets.end()
				|| (!in_ahead && oldest_in_ahead)
				|| (in_ahead == oldest_in_ahead && s.LastAskedSec < oldest->second.LastAskedSec)) {
				oldest = it;
				oldest_in_ahead = in_ahead;
			}
		}
		if (oldest == _Sheets.end()) {
			break;
		}
		Sheet & s = oldest->second;
		size_t const reclaimed = (s.Bytes > s.TailBytes) ? (s.Bytes - s.TailBytes) : 0u;
		s.CurMinLod = float(s.TailMip);
		s.TargetMinLod = float(s.TailMip);
		g_bgfxHooks.Set_Texture_Min_Lod_Clamp(s.Texture, s.CurMinLod);
		g_bgfxHooks.Demote_Tiled_Mips(s.Texture, uint8_t(s.TailMip));
		Free_Texels(s);
		s.HighDemoted = true;
		if (reclaimed > 0u) {
			s.Bytes -= reclaimed;
			_Bytes -= std::min(_Bytes, reclaimed);
			MemStats::Card[MemStats::SIGNS].fetch_sub(int64_t(reclaimed), std::memory_order_relaxed);
		}
		DebugString("[SIGNSHEET] demote %s reclaimed=%zuKB tail=%zuKB idle=%.1fs held=%zuKB\n",
			oldest->first.c_str(), reclaimed / 1024u, s.TailBytes / 1024u, now_sec - s.LastAskedSec, _Bytes / 1024u);
	}

	// Pass 2 (non-tiled or still over budget): destroy oldest wall-clock-idle sheets cleanly.
	while (_Bytes > kept_bytes) {
		auto oldest = _Sheets.end();
		bool oldest_in_ahead = true;
		for (auto it = _Sheets.begin(); it != _Sheets.end(); ++it) {
			Sheet const & s = it->second;
			if (s.Bytes > 0u && (now_sec - s.LastAskedSec) > idle_sec) {
				bool const in_ahead = (now_sec - s.LastLookAheadSec <= LOOKAHEAD_RECENT_SEC);
				if (oldest == _Sheets.end()
					|| (!in_ahead && oldest_in_ahead)
					|| (in_ahead == oldest_in_ahead && s.LastAskedSec < oldest->second.LastAskedSec)) {
					oldest = it;
					oldest_in_ahead = in_ahead;
				}
			}
		}
		if (oldest == _Sheets.end()) {
			break;
		}
		DebugString("[SIGNSHEET] evict %s bytes=%zuKB idle=%.1fs held=%zuKB\n",
			oldest->first.c_str(), oldest->second.Bytes / 1024u, now_sec - oldest->second.LastAskedSec, _Bytes / 1024u);
		Give_Back(oldest->second);
		_Sheets.erase(oldest);
	}
}


void SignSheet::Shutdown(void)
{
	std::vector<WorkerThread> threads;
	{
		std::lock_guard<std::mutex> lock(_Pool.Mutex);
		_Pool.Stop = true;
		_Pool.Work.clear();
		threads.swap(_Pool.Threads);
	}
	_Pool.WorkCv.notify_all();
	for (WorkerThread & worker : threads) {
		if (worker.joinable()) {
			worker.join();
		}
	}
	{
		std::lock_guard<std::mutex> lock(_Pool.Mutex);
		_Pool.Done.clear();
		_Pool.Stop = false;
	}
	_PendingQueue.clear();
	for (auto & kept : _Sheets) {
		Give_Back(kept.second);
	}
	_Sheets.clear();
	_SeenBefore.clear();
	_Bytes = 0u;
	_InFlightCount = 0u;
	_InFlightBytes = 0u;
	_LastNoRoom = 0u;
	_LastPicSec = 0.0;
	_HadNoRoom = false;
	_LoadMode = false;
	_BcsCache.Shutdown();
}
