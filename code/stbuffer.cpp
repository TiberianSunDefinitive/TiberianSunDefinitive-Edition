/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "stbuffer.h"

#include "rle.h"
#include "surface.h"
#include "voxdrsys.h"

#include <cstring>


/// <summary>
/// Creates a static buffer of the capacity requested.
/// This routine will allocate the whole block up front. Space is only ever handed out from
/// the front of it, since individual entries are never released -- Reset is what reclaims
/// the buffer for reuse.
/// </summary>
/// <param name="size">The capacity of the buffer, in bytes.</param>
StaticBufferClass::StaticBufferClass(int size)
{
	Size = size;
	Buffer = new unsigned char[size];
	Cursor = Buffer;
}


/// <summary>
/// Frees the memory held by the static buffer.
/// Every entry handed out by Add points into this one block, so none of them outlive the
/// buffer they were cached in.
/// </summary>
StaticBufferClass::~StaticBufferClass(void)
{
	if (Buffer != NULL) {
		delete [] Buffer;
	}
}

/*
 * A 256-pixel voxel row can expand when RLE encodes isolated transparent pixels:
 * each such pixel takes two bytes, plus the row's length prefix. Reserve twice
 * the voxel-buffer width so every cached voxel row fits.
 */
static char CompressionBuffer[2 * VOXEL_BITMAP_WIDTH];

/// <summary>
/// Adds a compressed copy of a surface region to the buffer.
/// This routine is used by the voxel drawing cache to stash a freshly rendered voxel so
/// that later frames can blit the image back instead of rendering it again. The image is
/// run length compressed as it is copied out of the surface.
/// </summary>
/// <param name="surface">The surface to capture the image from.</param>
/// <param name="region">The area of the surface to capture, along with the draw offset to
/// remember with it.</param>
/// <returns>Returns with a pointer to the entry describing the cached image. Otherwise,
/// NULL is returned if the buffer has no room left.</returns>
StaticBufferClass::Entry * StaticBufferClass::Add(Surface & surface, SurfaceRegion const & region)
{
	Entry * header = (Entry *)Reserve(sizeof(Entry));
	if (header == NULL) {
		return(NULL);
	}

	header->X = region.Point.X;
	header->Y = region.Point.Y;
	header->Width = region.Bounds.Width;
	header->Height = region.Bounds.Height;
	header->Data = Cursor;

	unsigned char * data = (unsigned char *)surface.Lock(region.Bounds.TopLeft);

	RLEEngine rle;
	int line = 0;
	while (line < region.Bounds.Height) {
		int comp_size = rle.Line_Compress(data, CompressionBuffer, region.Bounds.Width);
		unsigned char * buffer = Reserve(comp_size);
		if (buffer == NULL) {
			surface.Unlock();
			return(NULL);
		}

		memcpy(buffer, CompressionBuffer, comp_size);
		line++;
		data += surface.Stride();
	}

	surface.Unlock();
	VoxelStats::CacheFills++;
	return(header);
}


/// <summary>
/// Adds a compressed copy of a clipped surface rectangle to the buffer.
/// This routine serves the same purpose as the region flavor above, except that the caller
/// states the draw offset to remember with the image rather than taking it from a surface
/// region.
/// </summary>
/// <param name="surface">The surface to capture the image from.</param>
/// <param name="cliprect">The area of the surface to capture.</param>
/// <param name="x">The horizontal draw offset to remember with the cached image.</param>
/// <param name="y">The vertical draw offset to remember with the cached image.</param>
/// <returns>Returns with a pointer to the entry describing the cached image. Otherwise,
/// NULL is returned if the buffer has no room left.</returns>
StaticBufferClass::Entry * StaticBufferClass::Add(Surface & surface, Rect const & cliprect, short x, short y)
{
	Entry * header = (Entry *)Reserve(sizeof(Entry));
	if (header == NULL) {
		return(NULL);
	}

	header->X = x;
	header->Y = y;
	header->Width = cliprect.Width;
	header->Height = cliprect.Height;
	header->Data = Cursor;

	unsigned char * data = (unsigned char *)surface.Lock(cliprect.TopLeft);

	RLEEngine rle;
	int line = 0;
	while (line < cliprect.Height) {
		int comp_size = rle.Line_Compress(data, CompressionBuffer, cliprect.Width);
		unsigned char * buffer = Reserve(comp_size);
		if (buffer == NULL) {
			surface.Unlock();
			return(NULL);
		}

		memcpy(buffer, CompressionBuffer, comp_size);
		line++;
		data += surface.Stride();
	}

	surface.Unlock();
	return(header);
}


/*
 * True-colour voxel image cache (stbuffer.h). 24 MiB of compressed images at most: a typical TS
 * vehicle image is about 1,500 drawn pixels, 4.5 KB here (colour, shade and view-space normal
 * per pixel; 2026-11-15 the budget went from 16 to 24 MiB with the normal byte, so about the
 * same number of images fit). It is allocated entry by entry and only while the GPU world view
 * draws true-colour frames.
 */
VoxelTcCacheClass VoxelTcCache(24u << 20);

static size_t const VOXTC_ENTRY_OVERHEAD = 64;	/// Map node, list node and vector header, roughly.


/// <summary>
/// Finds the image kept under key and makes it the most recently used.
/// </summary>
/// <returns>Returns with the image, or NULL if none is kept under that key.</returns>
VoxelTcCacheClass::Entry const * VoxelTcCacheClass::Find(uint64_t key)
{
	auto it = Map.find(key);
	if (it == Map.end()) {
		Misses++;
		return(NULL);
	}
	Ages.splice(Ages.begin(), Ages, it->second.Age);
	Hits++;
	return(&it->second.Image);
}


/// <summary>
/// Keeps a compressed copy of a width x height true-colour image (0 = transparent) under key,
/// dropping the least recently used images if the budget calls for it. An image already kept
/// under the key is replaced.
/// </summary>
/// <returns>Returns with the kept image, or NULL if it is larger than the whole budget.</returns>
VoxelTcCacheClass::Entry const * VoxelTcCacheClass::Add(uint64_t key, short x, short y, int width, int height, uint16_t const * pixels, uint8_t const * normals)
{
	if (pixels == NULL || width <= 0 || height <= 0 || width > 0xFFFF || height > 0xFFFF) {
		return(NULL);
	}

	std::vector<unsigned char> data;
	data.reserve(size_t(width) * size_t(height) + size_t(height) * 4);
	for (int row = 0; row < height; row++) {
		uint16_t const * line = pixels + size_t(row) * size_t(width);
		int col = 0;
		while (col < width) {
			int skip = 0;
			while (col < width && line[col] == 0 && skip < 255) {
				skip++;
				col++;
			}
			int run = 0;
			int const start = col;
			while (col < width && line[col] != 0 && run < 255) {
				run++;
				col++;
			}
			data.push_back((unsigned char)skip);
			data.push_back((unsigned char)run);
			for (int i = 0; i < run; i++) {
				data.push_back((unsigned char)(line[start + i] & 0xFF));
				data.push_back((unsigned char)(line[start + i] >> 8));
				data.push_back((normals != NULL) ? normals[size_t(row) * size_t(width) + size_t(start + i)] : (unsigned char)0);
			}
		}
	}
	data.shrink_to_fit();

	size_t const bytes = data.size() + VOXTC_ENTRY_OVERHEAD;
	if (bytes > Budget) {
		return(NULL);
	}

	auto old = Map.find(key);
	if (old != Map.end()) {
		UsedBytes -= old->second.Image.Data.size() + VOXTC_ENTRY_OVERHEAD;
		Ages.erase(old->second.Age);
		Map.erase(old);
	}
	while (UsedBytes + bytes > Budget && !Ages.empty()) {
		auto victim = Map.find(Ages.back());
		if (victim != Map.end()) {
			UsedBytes -= victim->second.Image.Data.size() + VOXTC_ENTRY_OVERHEAD;
			Map.erase(victim);
		}
		Ages.pop_back();
		Evictions++;
	}

	Ages.push_front(key);
	Node & node = Map[key];
	node.Image.X = x;
	node.Image.Y = y;
	node.Image.Width = (unsigned short)width;
	node.Image.Height = (unsigned short)height;
	node.Image.Data.swap(data);
	node.Age = Ages.begin();
	UsedBytes += bytes;
	Adds++;
	return(&node.Image);
}


/// <summary>
/// Expands a kept image into Width x Height 16-bit pixels.
/// </summary>
void VoxelTcCacheClass::Decode(Entry const & entry, uint16_t * out, uint8_t * normals)
{
	int const width = entry.Width;
	int const height = entry.Height;
	std::memset(out, 0, size_t(width) * size_t(height) * sizeof(uint16_t));
	if (normals != NULL) {
		std::memset(normals, 0, size_t(width) * size_t(height));
	}
	unsigned char const * p = entry.Data.data();
	unsigned char const * const end = p + entry.Data.size();
	for (int row = 0; row < height && p < end; row++) {
		uint16_t * line = out + size_t(row) * size_t(width);
		int col = 0;
		while (col < width && p + 2 <= end) {
			int const skip = p[0];
			int const run = p[1];
			p += 2;
			col += skip;
			if (col + run > width || p + size_t(run) * 3 > end) {
				return;
			}
			for (int i = 0; i < run; i++) {
				line[col + i] = uint16_t(p[0] | (p[1] << 8));
				if (normals != NULL) {
					normals[size_t(row) * size_t(width) + size_t(col + i)] = p[2];
				}
				p += 3;
			}
			col += run;
		}
	}
}


/// <summary>
/// Drops every kept image and hands the memory back.
/// </summary>
void VoxelTcCacheClass::Clear(void)
{
	std::unordered_map<uint64_t, Node>().swap(Map);
	std::list<uint64_t>().swap(Ages);
	UsedBytes = 0;
}
