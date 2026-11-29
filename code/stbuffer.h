/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rect.h"

#include <cstddef>
#include <cstdint>
#include <list>
#include <unordered_map>
#include <vector>

class Surface;

struct SurfaceRegion {
	/*
	 * This is the offset from the object's draw position at which the drawn image belongs.
	 * An object that came out off the center of the drawing buffer still lands in the right
	 * place on screen because of it.
	 */
	Point2D Point;

	/*
	 * This is the rectangle within the drawing buffer that the image actually occupies. Only
	 * this much of the buffer is captured and cleared afterwards, so nothing is paid for the
	 * part of it the object never touched.
	 */
	Rect Bounds;
};

class StaticBufferClass
{
	public:
		StaticBufferClass(int size);
		~StaticBufferClass(void);

		struct Entry {
			/*
			 * These are the screen offsets remembered with the cached image, taken from the
			 * region it was captured out of. They are added to the object's draw position
			 * when the image is blitted back, so it lands where it was rendered.
			 */
			short X;
			short Y;

			/*
			 * These are the dimensions of the cached image, expressed in pixels. The
			 * compressed data holds exactly this many rows, each of which decompresses to
			 * this many pixels.
			 */
			unsigned short Width;
			unsigned short Height;

			/*
			 * Pointer to the run length compressed rows of the image, which sit in the
			 * buffer immediately behind this header.
			 */
			unsigned char * Data;
		};

		StaticBufferClass::Entry * Add(Surface & surface, SurfaceRegion const & region);
		StaticBufferClass::Entry * Add(Surface & surface, Rect const & cliprect, short x, short y);

		unsigned char * Reserve(int size)
		{
			unsigned char * new_cursor = Cursor + size;
			if (new_cursor <= Buffer + Size) {
				unsigned char * old_cursor = Cursor;
				Cursor = new_cursor;
				return(old_cursor);
			}
			return(NULL);
		}

		void Reset(void) { Cursor = Buffer; ++Generation; }

		/// Bytes handed out since the last Reset, and the arena's capacity (for BENCH).
		int Used(void) const { return(static_cast<int>(Cursor - Buffer)); }
		int Capacity(void) const { return(static_cast<int>(Size)); }

		/// Counts Resets, so an entry address reused after one is told apart (voxtc.h Key).
		unsigned int Get_Generation(void) const { return(Generation); }

	private:
		/*
		 * This is the capacity of the buffer, expressed in bytes and fixed when it was
		 * created. A reservation that would run past it is refused rather than granted by
		 * growing the block.
		 */
		unsigned int Size;

		/*
		 * Pointer to the one block of memory that every cached entry is carved out of. It is
		 * allocated whole when the buffer is created, so no entry outlives it.
		 */
		unsigned char * Buffer;

		/*
		 * This is the point in the block that the next reservation will be carved from.
		 * Space is only ever handed out ahead of it and individual entries are never given
		 * back, so winding it to the start is what reclaims the buffer for reuse.
		 */
		unsigned char * Cursor;

		unsigned int Generation = 0;
};


/*
 * True-colour voxel image cache for the GPU world view (voxtc.h), separate from the 8-bit
 * VoxelStaticBuffer. Keyed like the CPU cache (voxtc.h Key: index table, key, CPU entry,
 * arena generation), so an image is found exactly when its 8-bit twin is. Images are kept
 * compressed (per row: skip byte, run byte, run x 3 bytes: colour, shade code, view-space normal code) within
 * a fixed byte budget; the least recently used images are dropped to make room. It only holds
 * anything while the view draws true-colour frames, and is emptied when the view goes off.
 * Its images are the source for the GPU page (gpusprite.cpp) and for the turret compositor.
 */
class VoxelTcCacheClass
{
	public:
		struct Entry {
			short X;
			short Y;
			unsigned short Width;
			unsigned short Height;
			std::vector<unsigned char> Data;
		};

		explicit VoxelTcCacheClass(size_t budget) : Budget(budget) {}

		Entry const * Find(uint64_t key);
		// normals (optional): one view-space normal code per pixel (voxtc.h NormalViewCode), kept
		// as a third byte of every drawn pixel (0 when not given).
		Entry const * Add(uint64_t key, short x, short y, int width, int height, uint16_t const * pixels, uint8_t const * normals = NULL);
		static void Decode(Entry const & entry, uint16_t * out, uint8_t * normals = NULL);
		void Clear(void);

		size_t Used(void) const { return(UsedBytes); }
		size_t Capacity(void) const { return(Budget); }
		size_t Count(void) const { return(Map.size()); }

		/// Counters for the [GPUSPRITE_VOXTC] log line, which resets them (render-only).
		unsigned int Hits = 0;
		unsigned int Misses = 0;
		unsigned int Adds = 0;
		unsigned int Evictions = 0;

	private:
		struct Node {
			Entry Image;
			std::list<uint64_t>::iterator Age;
		};

		size_t Budget;
		size_t UsedBytes = 0;
		std::list<uint64_t> Ages;							/// Most recently used first.
		std::unordered_map<uint64_t, Node> Map;
};

extern VoxelTcCacheClass VoxelTcCache;
