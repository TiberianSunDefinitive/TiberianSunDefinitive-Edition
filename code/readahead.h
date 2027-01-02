/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <list>
#include <memory>
#include <mutex>
#include <new>
#include <thread>
#include <utility>
#include <vector>

/*
 * Reads pictures of a pack ahead on worker threads, so the game waits for neither the disk nor the unpacking when a view first shows them.
 * Plain ones are read once through and thrown away: the system's file cache has them then.
 * Legacy Start() unpacks packed records up to `limit` and keeps them until Stop() (Find hands out raw pointers).
 * Tiered Start_Tiered() keeps compressed bytes in memory up to `packed_limit` and a bounded LRU of unpacked copies up to `unpacked_limit`,
 * dropping unpacked RAM once uploaded to card pages (Drop_Unpacked) and re-unpacking on worker threads from packed RAM on demand (Request / Mark_Evicted).
 * Header only, with no engine includes, so tests can use it.
 */
class ReadAhead
{
public:
	static constexpr int STREAMS = 3;

	enum class CopyResult
	{
		Miss = 0,
		HitUnpacked = 1,
		HitPacked = 2
	};

	struct FileSlice
	{
		std::filesystem::path Path;
		uint64_t BaseOffset = 0;
	};

	struct Part			// The pictures of one record, one behind the other.
	{
		uint64_t At = 0;
		uint32_t Size[STREAMS] = {};
		uint32_t Raw[STREAMS] = {};		// Their sizes unpacked; 0 for a plain record.
		int Id = 0;						// The record's number for Find / Copy.
		uint16_t File = 0;				// Index into the slices passed to Start.
		uint16_t W4x = 0;				// Non-zero when stream 0 is PNG-Sub-filtered RGBA8 mip 0 (HDP v4 mip0_only or HDP v5 mip0_and_2).
		uint16_t H4x = 0;
		bool UnpackNow = false;			// Tiered mode: unpack immediately when read from disk (near initial view).
	};

	// Unpacks `from` into exactly `size` bytes at `to`; any other result than `size` refuses the stream.
	typedef int (*UnpackFunction)(char * to, int size, char const * from, int from_size);

	// Optional worker policy hooks registered by engine code (keeps ReadAhead standalone for unit tests).
	struct WorkerHooks
	{
		void (*OnStart)(void) = nullptr;
		void (*RunWork)(void (*fn)(void *), void * ctx) = nullptr;
	};

	void Set_Worker_Hooks(WorkerHooks hooks)
	{
		Hooks = hooks;
	}

	static int Default_Workers(bool packed)
	{
		if (!packed) {
			return 1;
		}
		unsigned const hw = std::thread::hardware_concurrency();
		if (hw == 0) {
			return 2;
		}
		return static_cast<int>(std::clamp(hw, 1u, 4u));
	}

	ReadAhead(void) = default;
	ReadAhead(ReadAhead const &) = delete;
	ReadAhead & operator=(ReadAhead const &) = delete;
	~ReadAhead(void) { Stop(); }

	/// Legacy mode: parts are read in order, up to `limit` bytes (unpacked). Unpacked pointers stay valid until Stop().
	void Start(std::vector<FileSlice> slices, std::vector<Part> parts, uint64_t limit, int ids = 0, UnpackFunction unpack = nullptr, int workers = 1)
	{
		Stop();
		Tiered = false;
		Stopping.store(false, std::memory_order_relaxed);
		Bytes.store(0u, std::memory_order_relaxed);
		PackedBytes.store(0u, std::memory_order_relaxed);
		UnpackedBytes.store(0u, std::memory_order_relaxed);
		ReservedBytes = 0u;
		WorkerUnpackedBytes = 0u;
		NextPart.store(0u, std::memory_order_relaxed);
		Kept = std::vector<Record>(size_t(std::max(ids, 0)));
		int const count = std::max(1, std::min(workers, std::max<int>(1, int(parts.size()))));
		auto shared_slices = std::make_shared<std::vector<FileSlice>>(std::move(slices));
		auto shared_parts = std::make_shared<std::vector<Part>>(std::move(parts));
		Workers.reserve(size_t(count));
		for (int w = 0; w < count; ++w) {
			Workers.emplace_back([this, shared_slices, shared_parts, limit, unpack]() {
				Run_Legacy(*shared_slices, *shared_parts, limit, unpack);
			});
		}
	}

	void Start(std::vector<std::filesystem::path> paths, std::vector<Part> parts, uint64_t limit, int ids = 0, UnpackFunction unpack = nullptr, int workers = 1)
	{
		std::vector<FileSlice> slices;
		slices.reserve(paths.size());
		for (std::filesystem::path & p : paths) {
			slices.push_back(FileSlice{ std::move(p), 0u });
		}
		Start(std::move(slices), std::move(parts), limit, ids, unpack, workers);
	}

	void Start(std::filesystem::path const & path, std::vector<Part> parts, uint64_t limit, int ids = 0, UnpackFunction unpack = nullptr, int workers = 1)
	{
		Start(std::vector<std::filesystem::path>{ path }, std::move(parts), limit, ids, unpack, workers);
	}

	/// Two-tier mode: keeps compressed bytes up to `packed_limit` and a bounded hot LRU of unpacked pictures up to `unpacked_limit`.
	/// Workers stay alive until Stop() to re-unpack requested or evicted records from packed RAM off the main thread.
	/// When `pre_unpack_idle` is true, idle workers also pre-unpack non-resident packed records into spare Tier 2 budget (no eviction).
	void Start_Tiered(std::vector<FileSlice> slices, std::vector<Part> parts, uint64_t packed_limit, uint64_t unpacked_limit, int ids, UnpackFunction unpack, int workers = 1, bool pre_unpack_idle = false)
	{
		Stop();
		Tiered = true;
		PreUnpackIdle = pre_unpack_idle;
		PackedLimit = packed_limit;
		UnpackedLimit = unpacked_limit;
		UnpackFn = unpack;
		Stopping.store(false, std::memory_order_relaxed);
		Bytes.store(0u, std::memory_order_relaxed);
		PackedBytes.store(0u, std::memory_order_relaxed);
		UnpackedBytes.store(0u, std::memory_order_relaxed);
		ReservedBytes = 0u;
		WorkerUnpackedBytes = 0u;
		NextPart.store(0u, std::memory_order_relaxed);
		BackgroundCursor = 0u;
		PreUnpackCursor = 0u;
		BgActive = 0;
		PreUnpackInFlight = 0u;
		BackgroundCapped = false;
		PreUnpackBlocked = false;
		Slices = std::move(slices);
		Parts = std::move(parts);
		Kept = std::vector<Record>(size_t(std::max(ids, 0)));
		for (size_t i = 0; i < Parts.size(); ++i) {
			int const id = Parts[i].Id;
			if (id >= 0 && size_t(id) < Kept.size() && Kept[size_t(id)].PartIndex < 0) {
				Record & rec = Kept[size_t(id)];
				rec.PartIndex = int(i);
				rec.W4x = Parts[i].W4x;
				rec.H4x = Parts[i].H4x;
				uint64_t off = 0u;
				bool valid = true;
				for (int s = 0; s < STREAMS; ++s) {
					if (off > uint64_t(UINT32_MAX) - uint64_t(Parts[i].Raw[s])) {
						valid = false;
						break;
					}
					rec.PackedSize[s] = Parts[i].Size[s];
					rec.RawSize[s] = Parts[i].Raw[s];
					rec.Begin[s] = uint32_t(off);
					off += uint64_t(Parts[i].Raw[s]);
				}
				rec.RawTotal = valid ? uint32_t(off) : 0u;
			}
		}
		int const count = std::max(1, std::min(workers, std::max<int>(1, int(Parts.size()))));
		Workers.reserve(size_t(count));
		for (int w = 0; w < count; ++w) {
			Workers.emplace_back([this]() { Run_Tiered(); });
		}
	}

	void Stop(void)
	{
		{
			std::lock_guard<std::mutex> lock(Mutex);
			Stopping.store(true, std::memory_order_release);
		}
		WakeCv.notify_all();
		for (auto & worker : Workers) {
			if (worker.joinable()) {
				worker.join();
			}
		}
		Workers.clear();
		UrgentQueue.clear();
		LruList.clear();
		Kept.clear();
		Slices.clear();
		Parts.clear();
		PackedBytes.store(0u, std::memory_order_relaxed);
		UnpackedBytes.store(0u, std::memory_order_relaxed);
		ReservedBytes = 0u;
		WorkerUnpackedBytes = 0u;
		Tiered = false;
	}

	uint64_t Bytes_Read(void) const { return Bytes.load(std::memory_order_acquire); }
	uint64_t Bytes_Packed(void) const { return PackedBytes.load(std::memory_order_acquire); }
	uint64_t Bytes_Unpacked(void) const { return UnpackedBytes.load(std::memory_order_acquire); }
	uint64_t Bytes_Held(void) const { return Tiered ? (Bytes_Packed() + Bytes_Unpacked()) : (Kept.empty() ? 0u : Bytes_Read()); }
	uint64_t Unpacked_Limit(void) const { return UnpackedLimit; }
	uint64_t Record_Raw_Bytes(int id) const { return (id >= 0 && size_t(id) < Kept.size()) ? Kept[size_t(id)].RawTotal : 0u; }
	uint64_t Bytes_Worker_Unpacked(void) const
	{
		std::lock_guard<std::mutex> lock(Mutex);
		return WorkerUnpackedBytes;
	}
	bool Is_Tiered(void) const { return Tiered; }

	bool Is_Unpacked(int id) const
	{
		return id >= 0 && size_t(id) < Kept.size() && (Kept[size_t(id)].State.load(std::memory_order_acquire) & STATE_UNPACKED) != 0u;
	}

	bool Is_Packed(int id) const
	{
		return id >= 0 && size_t(id) < Kept.size() && (Kept[size_t(id)].State.load(std::memory_order_acquire) & STATE_PACKED) != 0u;
	}

	/// Legacy raw-pointer accessor (safe only in non-tiered Start() mode where unpacked buffers live until Stop()).
	uint8_t const * Find(int id, int stream) const
	{
		if (Tiered || id < 0 || size_t(id) >= Kept.size() || stream < 0 || stream >= STREAMS
			|| (Kept[size_t(id)].State.load(std::memory_order_acquire) & STATE_UNPACKED) == 0u) {
			return nullptr;
		}
		Record const & record = Kept[size_t(id)];
		return reinterpret_cast<uint8_t const *>(record.Unpacked.get()) + record.Begin[stream];
	}

	/// Copies one stream into `out`. In tiered mode hits unpacked RAM first (zero inflate), then packed RAM (single-stream inflate, zero disk), else Miss.
	CopyResult Copy(int id, int stream, uint8_t * out, uint32_t out_bytes, UnpackFunction unpack = nullptr)
	{
		if (stream < 0 || stream >= STREAMS || out == nullptr) {
			return CopyResult::Miss;
		}
		uint8_t * outs[STREAMS] = {};
		uint32_t bytes[STREAMS] = {};
		outs[stream] = out;
		bytes[stream] = out_bytes;
		return Copy_Streams(id, outs, bytes, unpack);
	}

	/// Single-pass copy of any subset of streams (0=4x, 1=2x, 2=1x).
	/// On HDP v4 mip0_only packed hits, decodes stream 0 AT MOST ONCE and derives 2x/1x in place (fixing 3x redundant 4x decode).
	/// On HDP v5 mip0_and_2 packed hits, 1x-only requests inflate ONLY the tiny 1x raw stream directly with zero 4x decode.
	CopyResult Copy_Streams(int id, uint8_t * const out_streams[STREAMS], uint32_t const out_bytes[STREAMS], UnpackFunction unpack = nullptr)
	{
		if (id < 0 || size_t(id) >= Kept.size() || out_streams == nullptr || out_bytes == nullptr) {
			return CopyResult::Miss;
		}
		bool any_wanted = false;
		for (int s = 0; s < STREAMS; ++s) {
			any_wanted = any_wanted || (out_streams[s] != nullptr);
		}
		if (!any_wanted) {
			return CopyResult::Miss;
		}
		if (!Tiered) {
			for (int s = 0; s < STREAMS; ++s) {
				if (out_streams[s] == nullptr) {
					continue;
				}
				uint8_t const * const ptr = Find(id, s);
				if (ptr == nullptr) {
					return CopyResult::Miss;
				}
				std::memcpy(out_streams[s], ptr, out_bytes[s]);
			}
			return CopyResult::HitUnpacked;
		}
		uint8_t const st = Kept[size_t(id)].State.load(std::memory_order_acquire);
		if ((st & (STATE_UNPACKED | STATE_PACKED)) == 0u) {
			return CopyResult::Miss;
		}

		std::shared_ptr<char[]> unpacked_hold;
		uint32_t unpacked_begin[STREAMS] = {};
		char const * packed_ptr = nullptr;
		uint32_t packed_size[STREAMS] = {};
		uint32_t raw_size[STREAMS] = {};
		uint16_t w4x = 0u;
		uint16_t h4x = 0u;
		{
			std::lock_guard<std::mutex> lock(Mutex);
			Record & rec = Kept[size_t(id)];
			bool sizes_match = true;
			for (int s = 0; s < STREAMS; ++s) {
				if (out_streams[s] != nullptr && rec.RawSize[s] != out_bytes[s]) {
					sizes_match = false;
					break;
				}
			}
			if (!sizes_match) {
				return CopyResult::Miss;
			}
			if (rec.Unpacked != nullptr) {
				unpacked_hold = rec.Unpacked;
				for (int s = 0; s < STREAMS; ++s) {
					unpacked_begin[s] = rec.Begin[s];
				}
				if (rec.InLru) {
					LruList.splice(LruList.begin(), LruList, rec.LruPos);
				}
			} else if (rec.Packed != nullptr) {
				packed_ptr = rec.Packed.get();
				for (int s = 0; s < STREAMS; ++s) {
					packed_size[s] = rec.PackedSize[s];
					raw_size[s] = rec.RawSize[s];
				}
				w4x = rec.W4x;
				h4x = rec.H4x;
			}
		}
		if (unpacked_hold != nullptr) {
			for (int s = 0; s < STREAMS; ++s) {
				if (out_streams[s] != nullptr) {
					std::memcpy(out_streams[s], unpacked_hold.get() + unpacked_begin[s], out_bytes[s]);
				}
			}
			return CopyResult::HitUnpacked;
		}
		UnpackFunction const fn = (unpack != nullptr) ? unpack : UnpackFn;
		if (packed_ptr == nullptr || fn == nullptr) {
			return CopyResult::Miss;
		}
		bool const mip0_only = Is_Mip0_Only(packed_size, raw_size, w4x, h4x);
		bool const mip0_and_2 = Is_Mip0_And_2(packed_size, raw_size, w4x, h4x);
		bool const want0 = (out_streams[0] != nullptr);
		bool const want1 = (out_streams[1] != nullptr);
		bool const want2 = (out_streams[2] != nullptr);

		if (mip0_and_2 && !want0 && !want1 && want2) {
			// HDP v5 fast 1x pan-in: direct inflate of tiny raw 1x stream (zero 4x decode).
			if (fn(reinterpret_cast<char *>(out_streams[2]), int(raw_size[2]), packed_ptr + packed_size[0], int(packed_size[2])) == int(raw_size[2])) {
				return CopyResult::HitPacked;
			}
			return CopyResult::Miss;
		}
		if (mip0_only || mip0_and_2) {
			std::vector<uint8_t> tmp0;
			uint8_t * s0 = out_streams[0];
			if (s0 == nullptr) {
				tmp0.resize(raw_size[0]);
				s0 = tmp0.data();
			}
			if (fn(reinterpret_cast<char *>(s0), int(raw_size[0]), packed_ptr, int(packed_size[0])) != int(raw_size[0])) {
				return CopyResult::Miss;
			}
			Unfilter_Png_Sub_Rgba8(s0, int(w4x), int(h4x));
			if (want1 || (want2 && mip0_only)) {
				std::vector<uint8_t> tmp1;
				uint8_t * s1 = out_streams[1];
				if (s1 == nullptr) {
					tmp1.resize(raw_size[1]);
					s1 = tmp1.data();
				}
				Box_Downsample_2x_Rgba8(s0, int(w4x), int(h4x), s1);
				if (want2 && mip0_only) {
					Box_Downsample_2x_Rgba8(s1, std::max(1, int(w4x) / 2), std::max(1, int(h4x) / 2), out_streams[2]);
				}
			}
			if (want2 && mip0_and_2) {
				if (fn(reinterpret_cast<char *>(out_streams[2]), int(raw_size[2]), packed_ptr + packed_size[0], int(packed_size[2])) != int(raw_size[2])) {
					return CopyResult::Miss;
				}
			}
			return CopyResult::HitPacked;
		}
		uint32_t off = 0u;
		for (int s = 0; s < STREAMS; ++s) {
			if (out_streams[s] != nullptr) {
				if (packed_size[s] == 0u || fn(reinterpret_cast<char *>(out_streams[s]), int(out_bytes[s]), packed_ptr + off, int(packed_size[s])) != int(out_bytes[s])) {
					return CopyResult::Miss;
				}
			}
			off += packed_size[s];
		}
		return CopyResult::HitPacked;
	}

	/// Frees a record's unpacked RAM copy once uploaded to GPU pages at full density, keeping its packed bytes in Tier 1.
	void Drop_Unpacked(int id, bool mark_on_card = true)
	{
		if (!Tiered || id < 0 || size_t(id) >= Kept.size()) {
			return;
		}
		uint8_t const st = Kept[size_t(id)].State.load(std::memory_order_acquire);
		if (!mark_on_card && (st & STATE_UNPACKED) == 0u) {
			return;
		}
		if (mark_on_card && (st & (STATE_UNPACKED | STATE_ON_CARD)) == STATE_ON_CARD) {
			return;
		}
		bool wake = false;
		{
			std::lock_guard<std::mutex> lock(Mutex);
			Record & rec = Kept[size_t(id)];
			if (mark_on_card) {
				rec.State.fetch_or(STATE_ON_CARD, std::memory_order_release);
			}
			bool const freed = (rec.Unpacked != nullptr);
			Release_Unpacked_Locked(rec);
			if (freed) {
				PreUnpackBlocked = false;
			}
			wake = freed && PreUnpackIdle && PreUnpackCursor < Parts.size();
		}
		if (wake) {
			WakeCv.notify_one();
		}
	}

	/// Marks a record as no longer resident on card pages (e.g. after page eviction), optionally queueing it for worker re-unpack from RAM.
	void Mark_Evicted(int id, bool re_request = false)
	{
		if (!Tiered || id < 0 || size_t(id) >= Kept.size()) {
			return;
		}
		bool notify = false;
		{
			std::lock_guard<std::mutex> lock(Mutex);
			Record & rec = Kept[size_t(id)];
			rec.State.fetch_and(uint8_t(~STATE_ON_CARD), std::memory_order_release);
			if (re_request) {
				notify = Enqueue_Locked(id, false);
			}
		}
		if (notify) {
			WakeCv.notify_one();
		}
	}

	/// Clears the on-card mark across all records (e.g. after emptying all pages on density reset).
	void Clear_On_Card(void)
	{
		if (!Tiered) {
			return;
		}
		std::lock_guard<std::mutex> lock(Mutex);
		for (Record & rec : Kept) {
			rec.State.fetch_and(uint8_t(~STATE_ON_CARD), std::memory_order_release);
		}
	}

	/// Queues `id` for asynchronous worker unpacking (from packed RAM if cached, else disk). Non-blocking; returns true if newly queued.
	bool Request(int id, bool front = false)
	{
		if (!Tiered || id < 0 || size_t(id) >= Kept.size()) {
			return false;
		}
		if ((Kept[size_t(id)].State.load(std::memory_order_acquire) & STATE_UNPACKED) != 0u) {
			return false;
		}
		bool notify = false;
		{
			std::lock_guard<std::mutex> lock(Mutex);
			Record & rec = Kept[size_t(id)];
			rec.State.fetch_and(uint8_t(~STATE_ON_CARD), std::memory_order_release);
			notify = Enqueue_Locked(id, front);
		}
		if (notify) {
			WakeCv.notify_one();
		}
		return notify;
	}

private:
	static constexpr uint8_t STATE_PACKED = 1u;
	static constexpr uint8_t STATE_UNPACKED = 2u;
	static constexpr uint8_t STATE_ON_CARD = 4u;
	static constexpr uint8_t STATE_CLAIMED = 8u;
	static constexpr size_t URGENT_QUEUE_MAX = 2048u;

	struct Record
	{
		std::unique_ptr<char[]> Packed;
		std::shared_ptr<char[]> Unpacked;
		uint32_t PackedSize[STREAMS] = {};
		uint32_t RawSize[STREAMS] = {};
		uint32_t Begin[STREAMS] = {};
		uint64_t RawTotal = 0u;
		int PartIndex = -1;
		uint16_t W4x = 0;
		uint16_t H4x = 0;
		std::list<int>::iterator LruPos;
		bool InLru = false;
		bool Queued = false;
		bool Working = false;
		bool Failed = false;
		std::atomic<uint8_t> State{ 0u };
	};

	bool Enqueue_Locked(int id, bool front)
	{
		Record & rec = Kept[size_t(id)];
		if (rec.PartIndex < 0 || rec.Queued || rec.Working || rec.Failed || rec.Unpacked != nullptr || UnpackedLimit == 0u || rec.RawTotal == 0u || rec.RawTotal > UnpackedLimit) {
			return false;
		}
		if (UrgentQueue.size() >= URGENT_QUEUE_MAX) {
			int const drop = front ? UrgentQueue.back() : UrgentQueue.front();
			if (front) {
				UrgentQueue.pop_back();
			} else {
				UrgentQueue.pop_front();
			}
			if (drop >= 0 && size_t(drop) < Kept.size()) {
				Kept[size_t(drop)].Queued = false;
			}
		}
		rec.Queued = true;
		if (front) {
			UrgentQueue.push_front(id);
		} else {
			UrgentQueue.push_back(id);
		}
		return true;
	}

	void Release_Unpacked_Locked(Record & rec)
	{
		if (rec.Unpacked != nullptr) {
			rec.State.fetch_and(uint8_t(~STATE_UNPACKED), std::memory_order_release);
			if (rec.InLru) {
				LruList.erase(rec.LruPos);
				rec.InLru = false;
			}
			UnpackedBytes.fetch_sub(rec.RawTotal, std::memory_order_release);
			rec.Unpacked.reset();
		}
	}

	void Install_Unpacked_Locked(int id, std::shared_ptr<char[]> buf)
	{
		Record & rec = Kept[size_t(id)];
		if (rec.Unpacked != nullptr || rec.RawTotal == 0u || rec.RawTotal > UnpackedLimit || (rec.State.load(std::memory_order_relaxed) & STATE_ON_CARD) != 0u) {
			return;
		}
		while (UnpackedBytes.load(std::memory_order_relaxed) + rec.RawTotal > UnpackedLimit && !LruList.empty()) {
			int const victim_id = LruList.back();
			LruList.pop_back();
			Record & victim = Kept[size_t(victim_id)];
			victim.InLru = false;
			if (victim.Unpacked != nullptr) {
				victim.State.fetch_and(uint8_t(~STATE_UNPACKED), std::memory_order_release);
				UnpackedBytes.fetch_sub(victim.RawTotal, std::memory_order_release);
				victim.Unpacked.reset();
			}
		}
		if (UnpackedBytes.load(std::memory_order_relaxed) + rec.RawTotal > UnpackedLimit) {
			return;
		}
		rec.Unpacked = std::move(buf);
		LruList.push_front(id);
		rec.LruPos = LruList.begin();
		rec.InLru = true;
		UnpackedBytes.fetch_add(rec.RawTotal, std::memory_order_release);
		rec.State.fetch_or(STATE_UNPACKED, std::memory_order_release);
	}

	static bool Read(std::ifstream & file, uint64_t at, char * to, uint64_t size)
	{
		return bool(file.seekg(std::streamoff(at), std::ios::beg)) && bool(file.read(to, std::streamsize(size)));
	}

	static bool Open_Slice(std::vector<FileSlice> const & slices, uint16_t file_idx, std::vector<std::ifstream> & files, std::vector<uint8_t> & tried)
	{
		if (file_idx >= files.size() || slices[file_idx].Path.empty()) {
			return false;
		}
		if (!tried[file_idx]) {
			tried[file_idx] = 1u;
			files[file_idx].open(slices[file_idx].Path, std::ios::binary);
		}
		return files[file_idx].is_open();
	}

	static void Unfilter_Png_Sub_Rgba8(uint8_t * buf, int w_px, int h_px)
	{
		if (buf == nullptr || w_px <= 1 || h_px <= 0) {
			return;
		}
		size_t const stride = size_t(w_px) * 4u;
		for (int y = 0; y < h_px; ++y) {
			uint8_t * const row = buf + size_t(y) * stride;
			for (size_t x = 4u; x < stride; ++x) {
				row[x] = uint8_t(row[x] + row[x - 4u]);
			}
		}
	}

	static void Box_Downsample_2x_Rgba8(uint8_t const * src, int src_w, int src_h, uint8_t * dst)
	{
		if (src == nullptr || dst == nullptr || src_w <= 0 || src_h <= 0) {
			return;
		}
		int const dw = std::max(1, src_w / 2);
		int const dh = std::max(1, src_h / 2);
		for (int y = 0; y < dh; ++y) {
			int const y0 = std::min(y * 2, src_h - 1);
			int const y1 = std::min(y * 2 + 1, src_h - 1);
			for (int x = 0; x < dw; ++x) {
				int const x0 = std::min(x * 2, src_w - 1);
				int const x1 = std::min(x * 2 + 1, src_w - 1);
				uint8_t const * const p00 = src + (size_t(y0) * size_t(src_w) + size_t(x0)) * 4u;
				uint8_t const * const p10 = src + (size_t(y0) * size_t(src_w) + size_t(x1)) * 4u;
				uint8_t const * const p01 = src + (size_t(y1) * size_t(src_w) + size_t(x0)) * 4u;
				uint8_t const * const p11 = src + (size_t(y1) * size_t(src_w) + size_t(x1)) * 4u;
				uint32_t const a00 = p00[3];
				uint32_t const a10 = p10[3];
				uint32_t const a01 = p01[3];
				uint32_t const a11 = p11[3];
				uint32_t const a_sum = a00 + a10 + a01 + a11;
				uint8_t * const d = dst + (size_t(y) * size_t(dw) + size_t(x)) * 4u;
				d[3] = uint8_t((a_sum + 2u) >> 2);
				if (a_sum == 0u) {
					d[0] = d[1] = d[2] = 0u;
				} else {
					uint32_t const half = a_sum >> 1;
					for (int c = 0; c < 3; ++c) {
						uint32_t const num = uint32_t(p00[c]) * a00 + uint32_t(p10[c]) * a10
							+ uint32_t(p01[c]) * a01 + uint32_t(p11[c]) * a11 + half;
						d[c] = uint8_t(num / a_sum);
					}
				}
			}
		}
	}

	static bool Is_Mip0_Only(uint32_t const packed_size[STREAMS], uint32_t const raw_size[STREAMS], uint16_t w4x, uint16_t h4x)
	{
		if (w4x == 0u || h4x == 0u || packed_size[0] == 0u || packed_size[1] != 0u || packed_size[2] != 0u) {
			return false;
		}
		uint64_t const w2 = uint64_t(std::max(1, int(w4x) / 2));
		uint64_t const h2 = uint64_t(std::max(1, int(h4x) / 2));
		uint64_t const w1 = uint64_t(std::max(1, int(w2) / 2));
		uint64_t const h1 = uint64_t(std::max(1, int(h2) / 2));
		uint64_t const exp0 = uint64_t(w4x) * uint64_t(h4x) * 4ull;
		uint64_t const exp1 = w2 * h2 * 4ull;
		uint64_t const exp2 = w1 * h1 * 4ull;
		return exp0 <= uint64_t(INT_MAX)
			&& packed_size[0] <= uint32_t(INT_MAX)
			&& uint64_t(raw_size[0]) == exp0
			&& uint64_t(raw_size[1]) == exp1
			&& uint64_t(raw_size[2]) == exp2;
	}

	static bool Is_Mip0_And_2(uint32_t const packed_size[STREAMS], uint32_t const raw_size[STREAMS], uint16_t w4x, uint16_t h4x)
	{
		if (w4x == 0u || h4x == 0u || packed_size[0] == 0u || packed_size[1] != 0u || packed_size[2] == 0u) {
			return false;
		}
		uint64_t const w2 = uint64_t(std::max(1, int(w4x) / 2));
		uint64_t const h2 = uint64_t(std::max(1, int(h4x) / 2));
		uint64_t const w1 = uint64_t(std::max(1, int(w2) / 2));
		uint64_t const h1 = uint64_t(std::max(1, int(h2) / 2));
		uint64_t const exp0 = uint64_t(w4x) * uint64_t(h4x) * 4ull;
		uint64_t const exp1 = w2 * h2 * 4ull;
		uint64_t const exp2 = w1 * h1 * 4ull;
		return exp0 <= uint64_t(INT_MAX)
			&& packed_size[0] <= uint32_t(INT_MAX)
			&& packed_size[2] <= uint32_t(INT_MAX)
			&& uint64_t(raw_size[0]) == exp0
			&& uint64_t(raw_size[1]) == exp1
			&& uint64_t(raw_size[2]) == exp2;
	}

	static std::shared_ptr<char[]> Unpack_All(char const * packed, uint32_t const packed_size[STREAMS], uint32_t const raw_size[STREAMS], uint64_t raw_total, uint16_t w4x, uint16_t h4x, UnpackFunction unpack)
	{
		if (unpack == nullptr || raw_total == 0u) {
			return nullptr;
		}
		uint64_t const need_total = uint64_t(raw_size[0]) + uint64_t(raw_size[1]) + uint64_t(raw_size[2]);
		if (need_total == 0u || need_total > raw_total) {
			return nullptr;
		}
		std::shared_ptr<char[]> out(new (std::nothrow) char[size_t(raw_total)]);
		if (out == nullptr) {
			return nullptr;
		}
		bool const mip0_only = Is_Mip0_Only(packed_size, raw_size, w4x, h4x);
		bool const mip0_and_2 = Is_Mip0_And_2(packed_size, raw_size, w4x, h4x);
		if (mip0_only || mip0_and_2) {
			if (unpack(out.get(), int(raw_size[0]), packed, int(packed_size[0])) != int(raw_size[0])) {
				return nullptr;
			}
			auto * const s0 = reinterpret_cast<uint8_t *>(out.get());
			auto * const s1 = s0 + raw_size[0];
			auto * const s2 = s1 + raw_size[1];
			Unfilter_Png_Sub_Rgba8(s0, int(w4x), int(h4x));
			Box_Downsample_2x_Rgba8(s0, int(w4x), int(h4x), s1);
			if (mip0_and_2) {
				if (unpack(reinterpret_cast<char *>(s2), int(raw_size[2]), packed + packed_size[0], int(packed_size[2])) != int(raw_size[2])) {
					return nullptr;
				}
			} else {
				Box_Downsample_2x_Rgba8(s1, std::max(1, int(w4x) / 2), std::max(1, int(h4x) / 2), s2);
			}
			return out;
		}
		char const * from = packed;
		uint64_t to = 0u;
		for (int i = 0; i < STREAMS; ++i) {
			if (raw_size[i] > 0u) {
				if (raw_size[i] > uint32_t(INT_MAX) || packed_size[i] > uint32_t(INT_MAX)) {
					return nullptr;
				}
				if (unpack(out.get() + to, int(raw_size[i]), from, int(packed_size[i])) != int(raw_size[i])) {
					return nullptr;
				}
			}
			from += packed_size[i];
			to += uint64_t(raw_size[i]);
		}
		return out;
	}

	bool Reserve_Legacy(uint64_t amount, uint64_t limit)
	{
		std::lock_guard<std::mutex> lock(Mutex);
		if (amount > limit || ReservedBytes > limit - amount) {
			Stopping.store(true, std::memory_order_relaxed);
			return false;
		}
		ReservedBytes += amount;
		return true;
	}

	template <typename Fn>
	void Invoke_Work(Fn && fn) const
	{
		if (Hooks.RunWork != nullptr) {
			auto * const ptr = &fn;
			Hooks.RunWork([](void * ctx) { (*static_cast<decltype(ptr)>(ctx))(); }, ptr);
		} else {
			fn();
		}
	}

	void Run_Legacy(std::vector<FileSlice> const & slices, std::vector<Part> const & parts, uint64_t limit, UnpackFunction unpack)
	{
		if (Hooks.OnStart != nullptr) {
			Hooks.OnStart();
		}
		static constexpr uint64_t CHUNK = 512u * 1024u;
		std::vector<std::ifstream> files(slices.size());
		std::vector<uint8_t> tried(slices.size(), 0u);
		std::vector<char> chunk(static_cast<size_t>(CHUNK));
		for (;;) {
			if (Stopping.load(std::memory_order_relaxed)) {
				return;
			}
			size_t const idx = NextPart.fetch_add(1, std::memory_order_relaxed);
			if (idx >= parts.size()) {
				return;
			}
			Part const & part = parts[idx];
			if (!Open_Slice(slices, part.File, files, tried)) {
				continue;
			}
			std::ifstream & file = files[part.File];
			uint64_t const base = slices[part.File].BaseOffset;
			uint64_t const size = uint64_t(part.Size[0]) + part.Size[1] + part.Size[2];
			uint64_t const raw = uint64_t(part.Raw[0]) + part.Raw[1] + part.Raw[2];
			if (raw != 0u) {
				if (unpack == nullptr || part.Id < 0 || size_t(part.Id) >= Kept.size()) {
					return;
				}
				if ((Kept[size_t(part.Id)].State.fetch_or(STATE_CLAIMED, std::memory_order_relaxed) & STATE_CLAIMED) != 0u) {
					continue;
				}
				bool kept = false;
				Invoke_Work([&]() {
					kept = !Stopping.load(std::memory_order_relaxed) && Reserve_Legacy(raw, limit)
						&& Keep_Legacy(file, base, part, size, raw, unpack, chunk);
				});
				if (!kept) {
					return;
				}
				Bytes.fetch_add(raw, std::memory_order_release);
				continue;
			}
			for (uint64_t done = 0; done < size; done += CHUNK) {
				uint64_t const now = std::min(CHUNK, size - done);
				bool read_ok = false;
				Invoke_Work([&]() {
					read_ok = !Stopping.load(std::memory_order_relaxed) && Reserve_Legacy(now, limit)
						&& Read(file, base + part.At + done, chunk.data(), now);
				});
				if (!read_ok) {
					return;
				}
				Bytes.fetch_add(now, std::memory_order_release);
				std::this_thread::sleep_for(std::chrono::milliseconds(1));		// Leaves the disk to the game in between.
			}
		}
	}

	bool Keep_Legacy(std::ifstream & file, uint64_t base, Part const & part, uint64_t size, uint64_t raw, UnpackFunction unpack, std::vector<char> & chunk)
	{
		chunk.resize(std::max(chunk.size(), size_t(size)));
		Record & record = Kept[size_t(part.Id)];
		std::shared_ptr<char[]> pictures(new (std::nothrow) char[size_t(raw)]);
		if (pictures == nullptr || !Read(file, base + part.At, chunk.data(), size)) {
			return false;
		}
		bool good = true;
		bool const mip0_only = Is_Mip0_Only(part.Size, part.Raw, part.W4x, part.H4x);
		bool const mip0_and_2 = Is_Mip0_And_2(part.Size, part.Raw, part.W4x, part.H4x);
		if (mip0_only || mip0_and_2) {
			record.Begin[0] = 0u;
			record.Begin[1] = part.Raw[0];
			record.Begin[2] = part.Raw[0] + part.Raw[1];
			good = unpack(pictures.get(), int(part.Raw[0]), chunk.data(), int(part.Size[0])) == int(part.Raw[0]);
			if (good) {
				auto * const s0 = reinterpret_cast<uint8_t *>(pictures.get());
				auto * const s1 = s0 + part.Raw[0];
				auto * const s2 = s1 + part.Raw[1];
				Unfilter_Png_Sub_Rgba8(s0, int(part.W4x), int(part.H4x));
				Box_Downsample_2x_Rgba8(s0, int(part.W4x), int(part.H4x), s1);
				if (mip0_and_2) {
					good = unpack(reinterpret_cast<char *>(s2), int(part.Raw[2]), chunk.data() + part.Size[0], int(part.Size[2])) == int(part.Raw[2]);
				} else {
					Box_Downsample_2x_Rgba8(s1, std::max(1, int(part.W4x) / 2), std::max(1, int(part.H4x) / 2), s2);
				}
			}
		} else {
			char const * from = chunk.data();
			uint32_t to = 0u;
			for (int i = 0; i < STREAMS; ++i) {
				record.Begin[i] = to;
				good = good && unpack(pictures.get() + to, int(part.Raw[i]), from, int(part.Size[i])) == int(part.Raw[i]);
				from += part.Size[i];
				to += part.Raw[i];
			}
		}
		if (good) {
			record.Unpacked = std::move(pictures);
			record.State.fetch_or(STATE_UNPACKED, std::memory_order_release);
		}
		return true;
	}

	bool Can_PreUnpack_Locked(void) const
	{
		return PreUnpackIdle && !PreUnpackBlocked && BgActive == 0
			&& (BackgroundCapped || BackgroundCursor >= Parts.size())
			&& PreUnpackCursor < Parts.size()
			&& UnpackedBytes.load(std::memory_order_relaxed) + PreUnpackInFlight < UnpackedLimit;
	}

	void Run_Tiered(void)
	{
		if (Hooks.OnStart != nullptr) {
			Hooks.OnStart();
		}
		static constexpr uint64_t CHUNK = 512u * 1024u;
		std::vector<std::ifstream> files(Slices.size());
		std::vector<uint8_t> tried(Slices.size(), 0u);
		std::vector<char> chunk;

		for (;;) {
			int urgent_id = -1;
			bool urgent_no_evict = false;
			size_t bg_idx = Parts.size();
			bool has_packed = false;
			char const * packed_ptr = nullptr;
			uint32_t packed_size[STREAMS] = {};
			uint32_t raw_size[STREAMS] = {};
			uint64_t raw_total = 0u;
			uint16_t w4x = 0u;
			uint16_t h4x = 0u;
			int part_idx = -1;
			bool unpack_now = false;
			uint64_t reserved_packed = 0u;

			{
				std::unique_lock<std::mutex> lock(Mutex);
				WakeCv.wait(lock, [this]() {
					return Stopping.load(std::memory_order_acquire) || !UrgentQueue.empty()
						|| (!BackgroundCapped && BackgroundCursor < Parts.size())
						|| Can_PreUnpack_Locked();
				});
				if (Stopping.load(std::memory_order_acquire)) {
					return;
				}
				// Priority 1: explicit urgent unpack requests (from RAM packed cache when available).
				while (!UrgentQueue.empty()) {
					int const id = UrgentQueue.front();
					UrgentQueue.pop_front();
					if (id < 0 || size_t(id) >= Kept.size()) {
						continue;
					}
					Record & rec = Kept[size_t(id)];
					rec.Queued = false;
					if (rec.Working || rec.Failed || rec.Unpacked != nullptr || rec.PartIndex < 0
						|| (rec.State.load(std::memory_order_relaxed) & STATE_ON_CARD) != 0u) {
						continue;
					}
					rec.Working = true;
					urgent_id = id;
					part_idx = rec.PartIndex;
					has_packed = (rec.Packed != nullptr);
					packed_ptr = rec.Packed.get();
					std::copy(std::begin(rec.PackedSize), std::end(rec.PackedSize), packed_size);
					std::copy(std::begin(rec.RawSize), std::end(rec.RawSize), raw_size);
					raw_total = rec.RawTotal;
					w4x = rec.W4x;
					h4x = rec.H4x;
					break;
				}
				// Priority 2: sequential background fill of compressed bytes (and initial-view unpacks).
				if (urgent_id < 0 && !BackgroundCapped) {
					while (BackgroundCursor < Parts.size()) {
						size_t const idx = BackgroundCursor++;
						Part const & part = Parts[idx];
						uint64_t const size = uint64_t(part.Size[0]) + part.Size[1] + part.Size[2];
						uint64_t const raw = uint64_t(part.Raw[0]) + part.Raw[1] + part.Raw[2];
						if (raw == 0u) {
							if (size > PackedLimit || ReservedBytes > PackedLimit - size) {
								BackgroundCapped = true;
								break;
							}
							ReservedBytes += size;
							++BgActive;
							bg_idx = idx;
							break;
						}
						if (part.Id < 0 || size_t(part.Id) >= Kept.size()) {
							continue;
						}
						Record & rec = Kept[size_t(part.Id)];
						if (rec.PartIndex != int(idx) || rec.Packed != nullptr || rec.Working || rec.Failed) {
							continue;
						}
						if (size > PackedLimit || ReservedBytes > PackedLimit - size) {
							BackgroundCapped = true;
							break;
						}
						ReservedBytes += size;
						reserved_packed = size;
						rec.Working = true;
						++BgActive;
						bg_idx = idx;
						part_idx = int(idx);
						unpack_now = part.UnpackNow && rec.Unpacked == nullptr
							&& (rec.State.load(std::memory_order_relaxed) & STATE_ON_CARD) == 0u
							&& UnpackedBytes.load(std::memory_order_relaxed) + rec.RawTotal <= UnpackedLimit;
						std::copy(std::begin(rec.PackedSize), std::end(rec.PackedSize), packed_size);
						std::copy(std::begin(rec.RawSize), std::end(rec.RawSize), raw_size);
						raw_total = rec.RawTotal;
						w4x = rec.W4x;
						h4x = rec.H4x;
						break;
					}
				}
				// Priority 3: idle RAM->RAM pre-unpack into spare Tier 2 headroom (never evicts existing hot items).
				if (urgent_id < 0 && bg_idx >= Parts.size() && Can_PreUnpack_Locked()) {
					while (PreUnpackCursor < Parts.size()) {
						size_t const idx = PreUnpackCursor;
						Part const & part = Parts[idx];
						if (part.Id < 0 || size_t(part.Id) >= Kept.size()) {
							++PreUnpackCursor;
							continue;
						}
						Record & rec = Kept[size_t(part.Id)];
						if (rec.PartIndex != int(idx) || rec.Packed == nullptr || rec.Unpacked != nullptr || rec.Working || rec.Failed
							|| (rec.State.load(std::memory_order_relaxed) & STATE_ON_CARD) != 0u || rec.RawTotal == 0u) {
							++PreUnpackCursor;
							continue;
						}
						if (UnpackedBytes.load(std::memory_order_relaxed) + PreUnpackInFlight + rec.RawTotal > UnpackedLimit) {
							PreUnpackBlocked = true;
							break;
						}
						++PreUnpackCursor;
						PreUnpackInFlight += rec.RawTotal;
						rec.Working = true;
						urgent_id = part.Id;
						urgent_no_evict = true;
						part_idx = int(idx);
						has_packed = true;
						packed_ptr = rec.Packed.get();
						std::copy(std::begin(rec.PackedSize), std::end(rec.PackedSize), packed_size);
						std::copy(std::begin(rec.RawSize), std::end(rec.RawSize), raw_size);
						raw_total = rec.RawTotal;
						w4x = rec.W4x;
						h4x = rec.H4x;
						break;
					}
				}
			}

			if (urgent_id >= 0) {
				std::unique_ptr<char[]> new_packed;
				uint64_t new_packed_size = 0u;
				std::shared_ptr<char[]> unpacked;
				Invoke_Work([&]() {
					bool read_ok = has_packed;
					if (!has_packed && part_idx >= 0 && size_t(part_idx) < Parts.size()) {
						Part const & part = Parts[size_t(part_idx)];
						uint64_t const size = uint64_t(part.Size[0]) + part.Size[1] + part.Size[2];
						if (size > 0u && Open_Slice(Slices, part.File, files, tried)) {
							new_packed.reset(new (std::nothrow) char[size_t(size)]);
							if (new_packed != nullptr && Read(files[part.File], Slices[part.File].BaseOffset + part.At, new_packed.get(), size)) {
								packed_ptr = new_packed.get();
								new_packed_size = size;
								read_ok = true;
							}
						}
					}
					unpacked = read_ok ? Unpack_All(packed_ptr, packed_size, raw_size, raw_total, w4x, h4x, UnpackFn) : nullptr;
				});
				std::lock_guard<std::mutex> lock(Mutex);
				Record & rec = Kept[size_t(urgent_id)];
				rec.Working = false;
				if (urgent_no_evict) {
					PreUnpackInFlight -= raw_total;
				}
				if (new_packed != nullptr && new_packed_size > 0u && rec.Packed == nullptr
					&& new_packed_size <= PackedLimit && ReservedBytes <= PackedLimit - new_packed_size) {
					ReservedBytes += new_packed_size;
					rec.Packed = std::move(new_packed);
					PackedBytes.fetch_add(new_packed_size, std::memory_order_release);
					Bytes.fetch_add(new_packed_size, std::memory_order_release);
					rec.State.fetch_or(STATE_PACKED, std::memory_order_release);
				}
				if (unpacked != nullptr) {
					WorkerUnpackedBytes += raw_total;
					if (!urgent_no_evict || UnpackedBytes.load(std::memory_order_relaxed) + rec.RawTotal <= UnpackedLimit) {
						Install_Unpacked_Locked(urgent_id, std::move(unpacked));
					}
				} else {
					rec.Failed = true;
				}
				continue;
			}

			if (bg_idx < Parts.size()) {
				Part const & part = Parts[bg_idx];
				uint64_t const size = uint64_t(part.Size[0]) + part.Size[1] + part.Size[2];
				uint64_t const raw = uint64_t(part.Raw[0]) + part.Raw[1] + part.Raw[2];
				if (raw == 0u) {
					if (Open_Slice(Slices, part.File, files, tried)) {
						chunk.resize(std::max(chunk.size(), size_t(std::min(CHUNK, size))));
						for (uint64_t done = 0u; done < size && !Stopping.load(std::memory_order_relaxed); done += CHUNK) {
							uint64_t const now = std::min(CHUNK, size - done);
							bool ok = false;
							Invoke_Work([&]() {
								ok = Read(files[part.File], Slices[part.File].BaseOffset + part.At + done, chunk.data(), now);
							});
							if (!ok) {
								break;
							}
							Bytes.fetch_add(now, std::memory_order_release);
							std::this_thread::sleep_for(std::chrono::milliseconds(1));
						}
					}
					bool notify_pre = false;
					{
						std::lock_guard<std::mutex> lock(Mutex);
						--BgActive;
						notify_pre = Can_PreUnpack_Locked();
					}
					if (notify_pre) {
						WakeCv.notify_all();
					}
					continue;
				}
				std::unique_ptr<char[]> packed_buf;
				bool read_ok = false;
				std::shared_ptr<char[]> unpacked;
				Invoke_Work([&]() {
					if (size > 0u && Open_Slice(Slices, part.File, files, tried)) {
						packed_buf.reset(new (std::nothrow) char[size_t(size)]);
						if (packed_buf != nullptr && Read(files[part.File], Slices[part.File].BaseOffset + part.At, packed_buf.get(), size)) {
							read_ok = true;
						}
					}
					if (read_ok && unpack_now) {
						unpacked = Unpack_All(packed_buf.get(), packed_size, raw_size, raw_total, w4x, h4x, UnpackFn);
					}
				});
				bool notify_pre = false;
				{
					std::lock_guard<std::mutex> lock(Mutex);
					--BgActive;
					Record & rec = Kept[size_t(part.Id)];
					rec.Working = false;
					if (read_ok) {
						rec.Packed = std::move(packed_buf);
						PackedBytes.fetch_add(size, std::memory_order_release);
						Bytes.fetch_add(size, std::memory_order_release);
						rec.State.fetch_or(STATE_PACKED, std::memory_order_release);
						if (unpacked != nullptr) {
							WorkerUnpackedBytes += raw_total;
							Install_Unpacked_Locked(part.Id, std::move(unpacked));
						}
					} else {
						ReservedBytes -= reserved_packed;
						rec.Failed = true;
					}
					notify_pre = Can_PreUnpack_Locked();
				}
				if (notify_pre) {
					WakeCv.notify_all();
				}
			}
		}
	}

	WorkerHooks Hooks;
	bool Tiered = false;
	bool PreUnpackIdle = false;
	uint64_t PackedLimit = 0u;
	uint64_t UnpackedLimit = 0u;
	UnpackFunction UnpackFn = nullptr;
	std::vector<FileSlice> Slices;
	std::vector<Part> Parts;
	std::vector<Record> Kept;
	std::vector<std::thread> Workers;
	mutable std::mutex Mutex;
	std::condition_variable WakeCv;
	std::deque<int> UrgentQueue;
	std::list<int> LruList;
	size_t BackgroundCursor = 0u;
	size_t PreUnpackCursor = 0u;
	int BgActive = 0;
	uint64_t PreUnpackInFlight = 0u;
	bool BackgroundCapped = false;
	bool PreUnpackBlocked = false;
	uint64_t ReservedBytes = 0u;
	uint64_t WorkerUnpackedBytes = 0u;
	std::atomic<bool> Stopping{ false };
	std::atomic<uint64_t> Bytes{ 0u };
	std::atomic<uint64_t> PackedBytes{ 0u };
	std::atomic<uint64_t> UnpackedBytes{ 0u };
	std::atomic<size_t> NextPart{ 0u };
};
