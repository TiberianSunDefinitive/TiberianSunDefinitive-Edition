/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

/*
 * The byte layout of the computer houses' memory block (aimemory.h) and the hash its digest is built from, free
 * of engine types so that tests/aiblock runs them alone. All numbers are little-endian 32-bit words.
 *
 *   block:  MAGIC, VERSION, house count, then per house: heap id, record count, then the records
 *   record: tag (four characters), length in bytes, the bytes
 *
 * A reader skips a record whose tag it does not know by its length, so a record added later never changes how
 * the others are read; a record a reader knows but does not find loads as empty.
 */
namespace AIBlock
{
	constexpr uint32_t MAGIC = 0x424D4941u;	// "AIMB"
	constexpr uint32_t VERSION = 1;

	constexpr uint32_t Tag(char a, char b, char c, char d)
	{
		return((uint32_t)(unsigned char)a | ((uint32_t)(unsigned char)b << 8) | ((uint32_t)(unsigned char)c << 16) | ((uint32_t)(unsigned char)d << 24));
	}

	class Writer
	{
		public:
			std::vector<unsigned char> Bytes;

			void Put(uint32_t value)
			{
				for (int shift = 0; shift < 32; shift += 8) {
					Bytes.push_back((unsigned char)(value >> shift));
				}
			}

			void Put_Int(int value) { Put((uint32_t)value); }

			// Starts a record; End_Record fills in its length.
			size_t Begin_Record(uint32_t tag)
			{
				Put(tag);
				size_t const at = Bytes.size();
				Put(0);
				return(at);
			}

			void End_Record(size_t at)
			{
				uint32_t const length = (uint32_t)(Bytes.size() - at - 4);
				for (int shift = 0; shift < 32; shift += 8) {
					Bytes[at + shift / 8] = (unsigned char)(length >> shift);
				}
			}

			// Writes a word in place, for a count known only after the words it counts.
			void Patch(size_t at, uint32_t value)
			{
				for (int shift = 0; shift < 32; shift += 8) {
					Bytes[at + shift / 8] = (unsigned char)(value >> shift);
				}
			}
	};

	class Reader
	{
		public:
			Reader(unsigned char const * data, size_t size) : Data(data), Size(size), At(0), Failed(false) {}

			bool Get(uint32_t & value)
			{
				if (Failed || Size - At < 4) {
					Failed = true;
					value = 0;
					return(false);
				}
				value = (uint32_t)Data[At] | ((uint32_t)Data[At + 1] << 8) | ((uint32_t)Data[At + 2] << 16) | ((uint32_t)Data[At + 3] << 24);
				At += 4;
				return(true);
			}

			bool Get_Int(int & value)
			{
				uint32_t word = 0;
				bool const ok = Get(word);
				value = (int)word;
				return(ok);
			}

			// A reader over the next length bytes, which this reader then steps past.
			bool Sub(size_t length, Reader & sub)
			{
				if (Failed || Size - At < length) {
					Failed = true;
					return(false);
				}
				sub = Reader(Data + At, length);
				At += length;
				return(true);
			}

			bool Failed_(void) const { return(Failed); }
			bool At_End(void) const { return(At == Size); }
			size_t Left(void) const { return(Size - At); }

		private:
			unsigned char const * Data;
			size_t Size;
			size_t At;
			bool Failed;
	};

	/// Walks the records of one house: on_record(tag, reader) for each, in the order written. False if the
	/// bytes end inside a record.
	template<typename F>
	bool For_Each_Record(Reader & in, uint32_t count, F && on_record)
	{
		for (uint32_t index = 0; index < count; index++) {
			uint32_t tag = 0;
			uint32_t length = 0;
			Reader body(nullptr, 0);
			if (!in.Get(tag) || !in.Get(length) || !in.Sub(length, body)) {
				return(false);
			}
			on_record(tag, body);
		}
		return(true);
	}

	/// A record body of (key, value) pairs: count, then the pairs as written.
	inline void Put_Pairs(Writer & out, std::vector<std::pair<int, int>> const & pairs)
	{
		out.Put((uint32_t)pairs.size());
		for (auto const & pair : pairs) {
			out.Put_Int(pair.first);
			out.Put_Int(pair.second);
		}
	}

	/// Reads what Put_Pairs wrote. False, with the pairs read so far, if the body ends early.
	inline bool Get_Pairs(Reader & in, std::vector<std::pair<int, int>> & pairs)
	{
		pairs.clear();
		uint32_t count = 0;
		if (!in.Get(count)) {
			return(false);
		}
		for (uint32_t index = 0; index < count; index++) {
			int key = 0;
			int value = 0;
			if (!in.Get_Int(key) || !in.Get_Int(value)) {
				return(false);
			}
			pairs.emplace_back(key, value);
		}
		return(true);
	}

	/// A record body of keys: count, then the keys.
	inline void Put_Keys(Writer & out, std::vector<int> const & keys)
	{
		out.Put((uint32_t)keys.size());
		for (int key : keys) {
			out.Put_Int(key);
		}
	}

	inline bool Get_Keys(Reader & in, std::vector<int> & keys)
	{
		keys.clear();
		uint32_t count = 0;
		if (!in.Get(count)) {
			return(false);
		}
		for (uint32_t index = 0; index < count; index++) {
			int key = 0;
			if (!in.Get_Int(key)) {
				return(false);
			}
			keys.push_back(key);
		}
		return(true);
	}

	/*
	 * An object's sighting mark is the low 16 bits of a frame (never 0, which means none); the block holds full
	 * frames. now is the frame and stamp the stamp of that frame. Converting a mark to a full frame and back at the
	 * same frame gives the very same mark, so a load puts back what the save held.
	 */
	constexpr int Mark_To_Frame(int now, unsigned short stamp, unsigned short mark)
	{
		return(now - (int)(unsigned short)(stamp - mark));
	}

	constexpr unsigned short Frame_To_Mark(int now, unsigned short stamp, int frame)
	{
		return((unsigned short)(stamp - (unsigned short)(now - frame)));
	}

	/// A 32-bit mix of one memory entry. A house's digest is the XOR of the mixes of its entries, so it can be kept
	/// up to date entry by entry (XOR the old entry out, the new one in) and rebuilt from the state alone.
	constexpr uint32_t Entry_Hash(uint32_t kind, uint32_t key, uint32_t value)
	{
		uint64_t h = 0x9E3779B97F4A7C15ull;
		h ^= kind + 0x632BE59BD9B4E019ull + (h << 6) + (h >> 2);
		h *= 0xBF58476D1CE4E5B9ull;
		h ^= (uint64_t)key + (h >> 29);
		h *= 0x94D049BB133111EBull;
		h ^= (uint64_t)value + (h >> 31);
		h *= 0xBF58476D1CE4E5B9ull;
		h ^= h >> 32;
		return((uint32_t)h);
	}

	/// Folds one word into a running digest, in order.
	constexpr uint32_t Mix(uint32_t digest, uint32_t value)
	{
		uint32_t h = (digest ^ value) * 0x01000193u;
		h ^= h >> 15;
		h *= 0x2C1B3C6Du;
		h ^= h >> 12;
		return(h + 0x9E3779B9u);
	}
}
