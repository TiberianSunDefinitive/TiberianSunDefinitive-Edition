/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>


// Packs plain records of one size that differ little from one to the next: each is stored as its difference from the one before,
// with the runs of equal bytes counted. The head names the kind, the record's size and a checksum over the rest.
namespace RecordPack
{
	struct Head
	{
		uint32_t Kind;
		uint32_t Size;
		uint32_t Count;
		uint32_t Sum;
	};

	inline uint32_t Checksum(uint8_t const * data, size_t size)
	{
		uint32_t sum = 2166136261u;
		for (size_t i = 0; i < size; i++) {
			sum = (sum ^ data[i]) * 16777619u;
		}
		return(sum);
	}

	template<class T>
	std::vector<uint8_t> Pack(uint32_t kind, std::vector<T> const & records)
	{
		static_assert(std::is_trivially_copyable_v<T>);
		std::vector<uint8_t> out(sizeof(Head));
		std::vector<uint8_t> last(sizeof(T));
		std::vector<uint8_t> now(sizeof(T));
		for (T const & record : records) {
			std::memcpy(now.data(), &record, sizeof(T));
			// Pairs of (equal bytes, differing bytes), each count at most 255.
			for (size_t at = 0; at < sizeof(T); ) {
				size_t same = 0;
				while (at + same < sizeof(T) && same < 255 && now[at + same] == last[at + same]) {
					same++;
				}
				at += same;
				size_t other = 0;
				while (at + other < sizeof(T) && other < 255 && now[at + other] != last[at + other]) {
					other++;
				}
				out.push_back((uint8_t)same);
				out.push_back((uint8_t)other);
				out.insert(out.end(), now.begin() + at, now.begin() + at + other);
				at += other;
			}
			last.swap(now);
		}
		Head const head = {kind, (uint32_t)sizeof(T), (uint32_t)records.size(), Checksum(out.data() + sizeof(Head), out.size() - sizeof(Head))};
		std::memcpy(out.data(), &head, sizeof(head));
		return(out);
	}

	// Nothing when the data is of another kind or size, cut short or damaged.
	template<class T>
	std::vector<T> Unpack(uint32_t kind, uint8_t const * data, size_t size, uint32_t most)
	{
		static_assert(std::is_trivially_copyable_v<T>);
		Head head;
		if (size < sizeof(head)) {
			return {};
		}
		std::memcpy(&head, data, sizeof(head));
		if (head.Kind != kind || head.Size != sizeof(T) || head.Count > most || head.Sum != Checksum(data + sizeof(head), size - sizeof(head))) {
			return {};
		}
		std::vector<T> records(head.Count);
		std::vector<uint8_t> now(sizeof(T));
		size_t from = sizeof(head);
		for (T & record : records) {
			for (size_t at = 0; at < sizeof(T); ) {
				if (from + 2 > size) {
					return {};
				}
				size_t const same = data[from];
				size_t const other = data[from + 1];
				from += 2;
				if (same + other == 0 || at + same + other > sizeof(T) || from + other > size) {
					return {};
				}
				std::memcpy(now.data() + at + same, data + from, other);
				at += same + other;
				from += other;
			}
			std::memcpy(&record, now.data(), sizeof(T));
		}
		return(records);
	}
}
