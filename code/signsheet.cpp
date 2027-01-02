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

#include "dbgprint.h"
#include "memstats.h"
#include "shapeset.h"
#include "tc32/tc_registry.hpp"
#include "tc_engine_glue.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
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
	// So much is made at all; beyond that a sign stays the picture it was. What is kept out of view: SignSheetMath::Kept_Bytes.
	size_t const ROOM_BYTES = size_t(512) * 1024u * 1024u;
	unsigned const IDLE_PICTURES = 120u;
	size_t const SLICE_BYTES = size_t(2) * 1024u * 1024u;			// Upload budget per picture for look-ahead sheets.
	size_t const SLICE_BYTES_IN_VIEW = size_t(4) * 1024u * 1024u;	// Upload budget per picture when an in-view sheet is waiting (~0.3 ms).
	double const BC7_MIN_PSNR = 42.0;								// A sheet whose colour or light cells fall under this stays RGBA8.

	unsigned Hardware_Threads(void)
	{
		SYSTEM_INFO si{};
		GetSystemInfo(&si);
		return(si.dwNumberOfProcessors > 0u ? unsigned(si.dwNumberOfProcessors) : 4u);
	}

	bool Supports_Bc7(void)
	{
		bgfx::Caps const * const caps = bgfx::getCaps();
		return(caps != nullptr
			&& (caps->formats[bgfx::TextureFormat::BC7] & BGFX_CAPS_FORMAT_TEXTURE_2D) != 0u
			&& bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::BC7, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP));
	}

	size_t Kept_Bytes_Now(void)
	{
		bgfx::Stats const * const stats = bgfx::getStats();
		return(SignSheetMath::Kept_Bytes((stats != nullptr) ? stats->gpuMemoryMax : 0));
	}

	// Whether one more sign may be made: counts existing sheets, those already being built, and the incoming sheet.
	bool Has_Room(size_t held, size_t pending, size_t next)
	{
		bgfx::Stats const * const stats = bgfx::getStats();
		int64_t const gpu_max = (stats != nullptr) ? stats->gpuMemoryMax : 0;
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

	struct Made
	{
		SignSheetMath::Layout Lay;
		std::vector<uint8_t> Texels;
		size_t TrackedRam = 0u;
		bool Compressed = false;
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
		std::vector<uint8_t> Texels;	// While the card does not have all of them; the texture is not drawn from before.
		SignSheetMath::Slice Sent;
		size_t Bytes = 0u;
		size_t RamBytes = 0u;
		size_t PendingBytes = 0u;
		unsigned Asked = 0u;			// The last picture that drew or wanted it in view.
		unsigned LookAheadPicture = 0u;	// The last picture that saw it in the look-ahead zone.
		unsigned Started = 0u;			// The picture that dispatched it to a worker.
		bool Compressed = false;
		bool Refused = false;			// The file cannot be used.
		bool Reasked = false;			// Rebuilt after an earlier eviction.
		bool Queued = false;			// Waiting in _PendingQueue.
		bool InFlight = false;			// Dispatched to the worker pool.
		bool LoadInView = false;		// Part of the match-start first view waited on by the load screen.
		bool DropWhenDone = false;		// From a previous theatre: discard when the worker finishes.
		double ColPsnr = 0.0, LightPsnr = 0.0;
	};

	struct PendingEntry
	{
		std::string Key;
		std::string Path;
		int First = 0;
		int Last = 0;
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
		bool UseBc7 = false;
		bool Steady = false;
	};

	struct DoneJob
	{
		std::string Key;
		std::unique_ptr<Made> Result;
		std::string Fault;
	};

	using WorkerThread = std::thread;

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

	// Compressing is long work: it gives way to the threads that make the picture. The thread gets its own rank back when done.
	struct GiveWay
	{
		int const Before = GetThreadPriority(GetCurrentThread());
		GiveWay(void) { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); }
		~GiveWay(void) { SetThreadPriority(GetCurrentThread(), (Before == THREAD_PRIORITY_ERROR_RETURN) ? THREAD_PRIORITY_NORMAL : Before); }
		GiveWay(GiveWay const &) = delete;
		GiveWay & operator=(GiveWay const &) = delete;
	};

	// On a worker thread, from the file alone.
	std::unique_ptr<Made> Make(std::string const & path, int first, int last, bool use_bc7, bool steady)
	{
		GiveWay const give_way;
		std::unique_ptr<Made> made = std::make_unique<Made>();
		std::vector<uint8_t> bytes;
		tc32::Tc32File file;
		std::string fault;
		if (!tc32::ReadFile(path, bytes) || !file.Parse(bytes.data(), bytes.size(), fault) || last > int(file.frames.size())) {
			return(made);
		}
		std::vector<uint8_t>().swap(bytes);
		std::vector<SignSheetMath::Picture> loop(size_t(last - first));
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
			if (from.emissive.size() >= texels) {
				to.Emissive = std::move(from.emissive);
			}
		}
		int const file_scale = file.scale;
		std::vector<tc32::Tc32Frame>().swap(file.frames);

		std::vector<uint8_t> rgba;
		if (steady && loop.size() > 1u) {
			int const frame_count = int(loop.size());
			SignSheetMath::Picture steady_pic = SignSheetMath::Collapse_Steady(loop);
			std::vector<SignSheetMath::Picture>().swap(loop);
			made->Lay = SignSheetMath::Plan_Steady(steady_pic, frame_count, file_scale);
			if (!made->Lay.Valid()) {
				return(made);
			}
			std::vector<SignSheetMath::Picture> one(1u);
			one[0] = std::move(steady_pic);
			rgba = SignSheetMath::Paint(made->Lay, one, file_scale);
		} else {
			made->Lay = SignSheetMath::Plan(loop, file_scale);
			if (!made->Lay.Valid()) {
				return(made);
			}
			rgba = SignSheetMath::Paint(made->Lay, loop, file_scale);
			std::vector<SignSheetMath::Picture>().swap(loop);
		}

		if (use_bc7) {
			int const w0 = made->Lay.Width, h0 = made->Lay.Height, lt = made->Lay.LightTop;
			std::vector<uint8_t> bc7(SignSheetMath::Bc7_Chain_Bytes(w0, h0));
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
		made->TrackedRam = made->Texels.capacity();
		if (made->TrackedRam > 0u) {
			MemStats::Ram[MemStats::SIGNS].fetch_add(int64_t(made->TrackedRam), std::memory_order_relaxed);
		}
		return(made);
	}

	void Worker_Main(size_t worker_id)
	{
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
				done.Result = Make(job.Path, job.First, job.Last, job.UseBc7, job.Steady);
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
			_Bytes -= sheet.Bytes;
			MemStats::Card[MemStats::SIGNS].fetch_sub(int64_t(sheet.Bytes), std::memory_order_relaxed);
			sheet.Bytes = 0u;
		}
		sheet.PendingBytes = 0u;
		sheet.LoadInView = false;
		Free_Texels(sheet);
	}

	// Sends rows (or 4x4 block rows for BC7) of a sheet up to `budget` bytes (always at least one row/block-row). Returns bytes sent.
	size_t Send(std::string const & name, Sheet & sheet, size_t budget)
	{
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
				DebugString("[SIGNSHEET] ready %s %dx%d %s cells=%d/%d bytes=%zuKB psnr=%.1f/%.1f pics=%u%s\n",
					name.c_str(), sheet.Lay.Width, sheet.Lay.Height, sheet.Compressed ? "BC7" : "RGBA8",
					sheet.Lay.Unique, sheet.Lay.Count, sheet.Bytes / 1024u, sheet.ColPsnr, sheet.LightPsnr,
					_Picture - sheet.Started, sheet.Reasked ? " reasked" : "");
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
			sheet.Refused = true;
			sheet.LoadInView = false;
			return(false);
		}
		SignSheetMath::Layout const & lay = made->Lay;
		if (uint32_t(std::max(lay.Width, lay.Height)) > bgfx::getCaps()->limits.maxTextureSize) {
			sheet.Refused = true;
			sheet.LoadInView = false;
			return(false);
		}
		size_t const tex_bytes = made->Texels.size();
		sheet.Lay = std::move(made->Lay);
		sheet.Compressed = made->Compressed;
		sheet.ColPsnr = made->ColPsnr;
		sheet.LightPsnr = made->LightPsnr;
		sheet.Texels = std::move(made->Texels);
		sheet.RamBytes = made->TrackedRam;
		made->TrackedRam = 0u;
		sheet.Sent = {};
		sheet.Texture = bgfx::createTexture2D(uint16_t(sheet.Lay.Width), uint16_t(sheet.Lay.Height), true, 1,
			sheet.Compressed ? bgfx::TextureFormat::BC7 : bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		if (!bgfx::isValid(sheet.Texture)) {
			Free_Texels(sheet);
			sheet.Refused = true;
			sheet.LoadInView = false;
			return(true);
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
				if (!bgfx::isValid(sheet.Texture) && !sheet.Queued) {
					_Sheets.erase(it);
				}
				continue;
			}
			if (Take_In(it->first, sheet, std::move(job.Result), job.Fault) && upload_all && !sheet.Texels.empty()) {
				Send(it->first, sheet, SIZE_MAX);
			}
		}
	}

	void Dispatch_Workers(void)
	{
		unsigned const hw = Hardware_Threads();
		size_t const play_limit = SignSheetMath::Worker_Count(hw, false);
		size_t const burst_limit = SignSheetMath::Worker_Count(hw, true);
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
			if (sheet.Refused || sheet.InFlight || bgfx::isValid(sheet.Texture)) {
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

			WorkJob job{ entry.Key, std::move(entry.Path), entry.First, entry.Last, entry.UseBc7, entry.Steady };
			{
				std::lock_guard<std::mutex> lock(_Pool.Mutex);
				_Pool.Work.push_back(std::move(job));
			}
			_Pool.WorkCv.notify_all();	// One alone could be a worker that only loads: it would sleep on and nobody take the job.
		}
	}

	void Enqueue_Request(std::string const & key, tc32::TcSprite const & art, int first, int last, SignSheetMath::Priority tier, float away, bool load_in_view, bool steady)
	{
		Sheet & sheet = _Sheets[key];
		if (tier == SignSheetMath::Priority::InView) {
			sheet.Asked = _Picture;
		} else {
			sheet.LookAheadPicture = _Picture;
			if (!bgfx::isValid(sheet.Texture) && !sheet.InFlight && !sheet.Queued) {
				sheet.Asked = _Picture;
			}
		}
		if (load_in_view) {
			sheet.LoadInView = true;
		}
		if (sheet.Refused || bgfx::isValid(sheet.Texture) || sheet.InFlight) {
			return;
		}
		bool const use_bc7 = Supports_Bc7();
		size_t const estimate = Estimate_Bytes(art.file, first, last, use_bc7, steady);
		if (estimate == 0u) {
			sheet.Refused = true;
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
			_PendingQueue.push_back({ key, art.file.path, first, last, use_bc7, steady, rank });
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


bool SignSheet::Find(ShapeSet const * shape, int first, int last, int frame, int next, float mix, GpuMeshSign & sign, bool steady)
{
	if (shape == NULL || !SignSheetMath::Loop_Range_Valid(first, last) || frame < first || frame >= last) {
		return(false);
	}
	tc32::TcSprite const * const art = Tc32_Draw_Sprite(shape, frame);
	if (art == NULL || art->file.path.empty() || last > int(art->file.frames.size())) {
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
	if (sheet.Refused) {
		return(false);
	}
	if (!bgfx::isValid(sheet.Texture)) {
		Enqueue_Request(key, *art, first, last, SignSheetMath::Priority::InView, 0.0f, false, use_steady);
		return(false);
	}
	if (!sheet.Texels.empty()) {
		return(false);
	}

	SignSheetMath::Layout const & lay = sheet.Lay;
	float const across = 1.0f / float(lay.Width), down = 1.0f / float(lay.Height);
	sign.Texture = sheet.Texture.idx;
	sign.Box[0] = float(lay.X - SignSheetMath::HALO - shape->Get_Width() / 2);
	sign.Box[1] = float(lay.Y - SignSheetMath::HALO - shape->Get_Height() / 2);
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


bool SignSheet::Takes(ShapeSet const * shape, int first, int last)
{
	if (shape == NULL || !SignSheetMath::Loop_Range_Valid(first, last)) {
		return(false);
	}
	if (SignSheetMath::Room_Hold_Active(_HadNoRoom, _Picture, _LastNoRoom)) {
		return(false);
	}
	tc32::TcSprite const * const art = Tc32_Draw_Sprite(shape, -1);
	if (art == NULL || art->file.path.empty() || last > int(art->file.frames.size())) {
		return(false);
	}
	std::string const key = art->file.path + '|' + std::to_string(first) + '|' + std::to_string(last);
	auto const it = _Sheets.find(key);
	if (it != _Sheets.end() && it->second.Refused) {
		return(false);
	}
	return(true);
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
	Set_Active_Workers(SignSheetMath::Worker_Count(Hardware_Threads(), true));
}


void SignSheet::Preload(ShapeSet const * shape, int first, int last, float away, bool in_view)
{
	if (shape == NULL || !SignSheetMath::Loop_Range_Valid(first, last)) {
		return;
	}
	if (!in_view && Room_Held()) {
		return;
	}
	tc32::TcSprite const * const art = Tc32_Draw_Sprite(shape, -1);
	if (art == NULL || art->file.path.empty() || last > int(art->file.frames.size())) {
		return;
	}
	std::string const key = art->file.path + '|' + std::to_string(first) + '|' + std::to_string(last);
	bool const steady = SignSheetMath::Is_Tokyo_Neon_File(art->file.path);
	Enqueue_Request(key, *art, first, last, in_view ? SignSheetMath::Priority::InView : SignSheetMath::Priority::Ahead, away, in_view, steady);
}


void SignSheet::Wait_Match_Start(int budget_ms)
{
	using Clock = std::chrono::steady_clock;
	auto const start = Clock::now();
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
		auto const now = Clock::now();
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
		}
	}
	size_t ready_in_view = 0u;
	for (auto & kv : _Sheets) {
		if (kv.second.LoadInView) {
			if (bgfx::isValid(kv.second.Texture) && kv.second.Texels.empty()) {
				++ready_in_view;
			}
			kv.second.LoadInView = false;
		}
	}
	int const ms = int(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
	DebugString("[SIGNSHEET] match load: %zu/%zu in-view ready, %zu ahead queued, %zu in-flight, %d ms, %.1f MB held\n",
		ready_in_view, total_in_view, _PendingQueue.size(), _InFlightCount, ms, double(_Bytes) / (1024.0 * 1024.0));
}


void SignSheet::Request_Ahead(ShapeSet const * shape, int first, int last, float away)
{
	if (shape == NULL || !SignSheetMath::Loop_Range_Valid(first, last) || Room_Held()) {
		return;
	}
	tc32::TcSprite const * const art = Tc32_Draw_Sprite(shape, -1);
	if (art == NULL || art->file.path.empty() || last > int(art->file.frames.size())) {
		return;
	}
	std::string const key = art->file.path + '|' + std::to_string(first) + '|' + std::to_string(last);
	auto const it = _Sheets.find(key);
	if (it != _Sheets.end()) {
		it->second.LookAheadPicture = _Picture;
		if (it->second.Refused || bgfx::isValid(it->second.Texture) || it->second.InFlight) {
			return;
		}
	}
	if (_Bytes + _InFlightBytes >= Kept_Bytes_Now()) {
		return;
	}
	bool const steady = SignSheetMath::Is_Tokyo_Neon_File(art->file.path);
	Enqueue_Request(key, *art, first, last, SignSheetMath::Priority::Ahead, away, false, steady);
}


bool SignSheet::Ahead_Full(void)
{
	return(Room_Held() || _Bytes + _InFlightBytes >= Kept_Bytes_Now());
}


void SignSheet::Begin_Picture(void)
{
	++_Picture;
	if (_LoadMode) {
		// Before the first picture draws: finish uploading every sheet completed during load_screen_end/Warm_Up, then switch to play workers.
		Take_Completed(true);
		for (auto & kv : _Sheets) {
			if (!kv.second.Texels.empty()) {
				Send(kv.first, kv.second, SIZE_MAX);
			}
		}
		_LoadMode = false;
		Set_Active_Workers(SignSheetMath::Worker_Count(Hardware_Threads(), false));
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

	// Demote stale queued in-view entries that were not drawn in recent pictures so newly visible signs jump ahead.
	for (PendingEntry & entry : _PendingQueue) {
		if (entry.Rank.Tier == SignSheetMath::Priority::InView && _Picture - entry.Rank.Asked > 4u) {
			entry.Rank.Tier = SignSheetMath::Priority::Stale;
		}
	}
	Dispatch_Workers();

	size_t const kept_bytes = Kept_Bytes_Now();
	while (_Bytes > kept_bytes) {
		auto oldest = _Sheets.end();
		bool oldest_in_ahead = true;
		for (auto it = _Sheets.begin(); it != _Sheets.end(); ++it) {
			if (it->second.Bytes > 0u && _Picture - it->second.Asked > IDLE_PICTURES) {
				bool const in_ahead = (_Picture - it->second.LookAheadPicture <= 60u);
				if (oldest == _Sheets.end()
					|| (!in_ahead && oldest_in_ahead)
					|| (in_ahead == oldest_in_ahead && (_Picture - it->second.Asked > _Picture - oldest->second.Asked))) {
					oldest = it;
					oldest_in_ahead = in_ahead;
				}
			}
		}
		if (oldest == _Sheets.end()) {
			break;
		}
		DebugString("[SIGNSHEET] evict %s bytes=%zuKB idle=%u held=%zuKB\n",
			oldest->first.c_str(), oldest->second.Bytes / 1024u, _Picture - oldest->second.Asked, _Bytes / 1024u);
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
	_HadNoRoom = false;
	_LoadMode = false;
}
