/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "vqaraw.h"

#include <cstring>

namespace {

uint32_t Run_Length(uint32_t value)
{
	// The decoders read the count from the top five bits of the 13 bit value, doubled.
	return(((value >> 7) & 0x3Eu) + 2u);
}

}	// namespace


bool Vqa_Rsd_Expand(uint8_t const * ptrs, size_t size, int blocksperrow, int rows, uint32_t entries, uint16_t * entry_out, uint8_t * masked_out)
{
	if (ptrs == nullptr || entry_out == nullptr || blocksperrow <= 0 || rows <= 0) {
		return(false);
	}

	size_t const total = (size_t)blocksperrow * (size_t)rows;
	size_t const per_row = (size_t)blocksperrow;

	for (size_t i = 0; i < total; i++) {
		entry_out[i] = VQA_RAW_KEEP;
	}
	if (masked_out != nullptr) {
		std::memset(masked_out, 0, total);
	}

	size_t pos = 0;
	size_t block = 0;

	while (block < total) {
		if (size - pos < 2) {
			return(false);
		}

		uint32_t const word = (uint32_t)ptrs[pos] | ((uint32_t)ptrs[pos + 1] << 8);
		pos += 2;

		uint32_t const command = word & 0xE000u;
		uint32_t const value = word & 0x1FFFu;
		size_t const room = per_row - (block % per_row);

		size_t count = 0;
		bool masked = false;
		uint32_t entry = 0;
		uint8_t const * list = nullptr;

		switch (command) {
			case 0x0000u:
				count = value & 0xFFu;
				if (count > room) {
					return(false);
				}
				block += count;
				continue;

			case 0x2000u:
				count = Run_Length(value);
				entry = value & 0xFFu;
				break;

			case 0x4000u:
				count = (size_t)Run_Length(value) + 1;
				if (size - pos < count - 1) {
					return(false);
				}
				entry = value & 0xFFu;
				list = ptrs + pos;
				pos += count - 1;
				break;

			case 0x6000u:
				count = 1;
				entry = value;
				break;

			case 0x8000u:
				count = 1;
				entry = value;
				masked = true;
				break;

			case 0xA000u:
			case 0xC000u:
				if (size - pos < 1) {
					return(false);
				}
				count = ptrs[pos++];
				entry = value;
				masked = (command == 0xC000u);
				break;

			default:
				// 0xE000 draws nothing and moves nothing, as in the decoders.
				continue;
		}

		if (count > room) {
			return(false);
		}

		for (size_t i = 0; i < count; i++) {
			uint32_t const use = (list != nullptr && i > 0) ? list[i - 1] : entry;
			if (use >= entries) {
				return(false);
			}
			entry_out[block + i] = (uint16_t)use;
			if (masked_out != nullptr) {
				masked_out[block + i] = masked ? 1 : 0;
			}
		}
		block += count;
	}

	return(true);
}


void Vqa_Raw_Apply_555(uint16_t * frame, ptrdiff_t pitch_pixels, uint16_t const * codebook, int block_w, int block_h, int blocksperrow, int rows, uint16_t const * entries, uint8_t const * masked)
{
	for (int by = 0; by < rows; by++) {
		for (int bx = 0; bx < blocksperrow; bx++) {
			size_t const index = (size_t)by * (size_t)blocksperrow + (size_t)bx;
			uint16_t const entry = entries[index];
			if (entry == VQA_RAW_KEEP) {
				continue;
			}

			bool const key = (masked != nullptr) && masked[index] != 0;
			uint16_t const * source = codebook + (size_t)entry * (size_t)block_w * (size_t)block_h;
			uint16_t * dest = frame + (ptrdiff_t)by * block_h * pitch_pixels + (ptrdiff_t)bx * block_w;

			for (int y = 0; y < block_h; y++) {
				for (int x = 0; x < block_w; x++) {
					uint16_t const pixel = source[y * block_w + x];
					if (key && pixel == VQA_RAW_KEY_PIXEL) {
						continue;
					}
					dest[x] = pixel;
				}
				dest += pitch_pixels;
			}
		}
	}
}


void Vqa_Codebook_To_Rgba8(uint16_t const * codebook, size_t words, uint8_t * rgba_out)
{
	for (size_t i = 0; i < words; i++) {
		uint32_t const word = codebook[i];
		uint32_t const r = (word >> 10) & 0x1Fu;
		uint32_t const g = (word >> 5) & 0x1Fu;
		uint32_t const b = word & 0x1Fu;

		rgba_out[i * 4 + 0] = (uint8_t)((r << 3) | (r >> 2));
		rgba_out[i * 4 + 1] = (uint8_t)((g << 3) | (g >> 2));
		rgba_out[i * 4 + 2] = (uint8_t)((b << 3) | (b >> 2));
		rgba_out[i * 4 + 3] = (word == VQA_RAW_KEY_PIXEL) ? 0 : 255;
	}
}
