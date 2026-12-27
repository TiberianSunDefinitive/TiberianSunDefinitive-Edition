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
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <new>
#include <thread>
#include <utility>
#include <vector>

/*
 * Reads pictures of a pack ahead on a thread of its own, so the game waits for neither the disk nor the unpacking when a view first shows them.
 * Plain ones are read once through and thrown away: the system's file cache has them then. Packed ones are kept unpacked until Stop, and Find
 * hands them out. Nothing waits for the thread. Header only, with no engine includes, so tests can use it.
 */
class ReadAhead
{
public:
	static constexpr int STREAMS = 3;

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
		int Id = 0;						// The record's number for Find.
		uint16_t File = 0;				// Index into the slices passed to Start.
	};

	// Unpacks `from` into exactly `size` bytes at `to`; any other result than `size` refuses the stream.
	typedef int (*UnpackFunction)(char * to, int size, char const * from, int from_size);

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

	/// Parts are read in the order given, up to `limit` bytes in all (unpacked). ids: Find's numbers run from 0 to ids - 1; unpack: null when no part is packed.
	void Start(std::vector<FileSlice> slices, std::vector<Part> parts, uint64_t limit, int ids = 0, UnpackFunction unpack = nullptr, int workers = 1)
	{
		Stop();
		Stopping = false;
		Bytes = 0;
		ReservedBytes = 0;
		NextPart = 0;
		Kept = std::vector<Record>(size_t(std::max(ids, 0)));
		int const count = std::max(1, std::min(workers, std::max<int>(1, int(parts.size()))));
		auto shared_slices = std::make_shared<std::vector<FileSlice>>(std::move(slices));
		auto shared_parts = std::make_shared<std::vector<Part>>(std::move(parts));
		Workers.reserve(size_t(count));
		for (int w = 0; w < count; ++w) {
			Workers.emplace_back([this, shared_slices, shared_parts, limit, unpack]() {
				Run(*shared_slices, *shared_parts, limit, unpack);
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

	void Stop(void)
	{
		Stopping = true;
		for (std::thread & worker : Workers) {
			if (worker.joinable()) {
				worker.join();
			}
		}
		Workers.clear();
		Kept.clear();
	}

	uint64_t Bytes_Read(void) const { return Bytes.load(std::memory_order_acquire); }

	/// An unpacked picture, valid until Stop; null when the thread has not come to it, or its stream was refused.
	uint8_t const * Find(int id, int stream) const
	{
		if (id < 0 || size_t(id) >= Kept.size() || stream < 0 || stream >= STREAMS || !Kept[size_t(id)].Ready.load(std::memory_order_acquire)) {
			return nullptr;
		}
		Record const & record = Kept[size_t(id)];
		return reinterpret_cast<uint8_t const *>(record.Pictures.get()) + record.Begin[stream];
	}

private:
	struct Record
	{
		std::unique_ptr<char[]> Pictures;
		uint32_t Begin[STREAMS] = {};
		std::atomic<bool> Claimed{ false };
		std::atomic<bool> Ready{ false };		// Set last (release); workers never touch the record again.
	};

	void Run(std::vector<FileSlice> const & slices, std::vector<Part> const & parts, uint64_t limit, UnpackFunction unpack)
	{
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
			if (part.File >= files.size() || slices[part.File].Path.empty()) {
				continue;
			}
			std::ifstream & file = files[part.File];
			if (!tried[part.File]) {
				tried[part.File] = 1u;
				file.open(slices[part.File].Path, std::ios::binary);
			}
			if (!file.is_open()) {
				continue;
			}
			uint64_t const base = slices[part.File].BaseOffset;
			uint64_t const size = uint64_t(part.Size[0]) + part.Size[1] + part.Size[2];
			uint64_t const raw = uint64_t(part.Raw[0]) + part.Raw[1] + part.Raw[2];
			if (raw != 0) {
				if (unpack == nullptr || part.Id < 0 || size_t(part.Id) >= Kept.size()) {
					return;
				}
				if (Kept[size_t(part.Id)].Claimed.exchange(true, std::memory_order_relaxed)) {
					continue;
				}
				if (Stopping.load(std::memory_order_relaxed) || !Reserve(raw, limit) || !Keep(file, base, part, size, raw, unpack, chunk)) {
					return;
				}
				Bytes.fetch_add(raw, std::memory_order_release);
				continue;
			}
			for (uint64_t done = 0; done < size; done += CHUNK) {
				uint64_t const now = std::min(CHUNK, size - done);
				if (Stopping.load(std::memory_order_relaxed) || !Reserve(now, limit) || !Read(file, base + part.At + done, chunk.data(), now)) {
					return;
				}
				Bytes.fetch_add(now, std::memory_order_release);
				std::this_thread::sleep_for(std::chrono::milliseconds(1));		// Leaves the disk to the game in between.
			}
		}
	}

	bool Reserve(uint64_t amount, uint64_t limit)
	{
		uint64_t cur = ReservedBytes.load(std::memory_order_relaxed);
		for (;;) {
			if (amount > limit || cur > limit - amount) {
				Stopping.store(true, std::memory_order_relaxed);
				return false;
			}
			if (ReservedBytes.compare_exchange_weak(cur, cur + amount, std::memory_order_relaxed, std::memory_order_relaxed)) {
				return true;
			}
		}
	}

	static bool Read(std::ifstream & file, uint64_t at, char * to, uint64_t size)
	{
		return bool(file.seekg(std::streamoff(at), std::ios::beg)) && bool(file.read(to, std::streamsize(size)));
	}

	// Unpacks one record already claimed by this worker. False when it cannot be read or held; a refused stream only leaves its record out.
	bool Keep(std::ifstream & file, uint64_t base, Part const & part, uint64_t size, uint64_t raw, UnpackFunction unpack, std::vector<char> & chunk)
	{
		chunk.resize(std::max(chunk.size(), size_t(size)));
		Record & record = Kept[size_t(part.Id)];
		record.Pictures.reset(new (std::nothrow) char[size_t(raw)]);
		if (record.Pictures == nullptr || !Read(file, base + part.At, chunk.data(), size)) {
			record.Pictures.reset();
			return false;
		}
		char const * from = chunk.data();
		uint32_t to = 0;
		bool good = true;
		for (int i = 0; i < STREAMS; ++i) {
			record.Begin[i] = to;
			good = good && unpack(record.Pictures.get() + to, int(part.Raw[i]), from, int(part.Size[i])) == int(part.Raw[i]);
			from += part.Size[i];
			to += part.Raw[i];
		}
		if (good) {
			record.Ready.store(true, std::memory_order_release);
		} else {
			record.Pictures.reset();
		}
		return true;
	}

	std::vector<Record> Kept;
	std::vector<std::thread> Workers;
	std::atomic<bool> Stopping{ false };
	std::atomic<uint64_t> Bytes{ 0 };
	std::atomic<uint64_t> ReservedBytes{ 0 };
	std::atomic<size_t> NextPart{ 0 };
};
