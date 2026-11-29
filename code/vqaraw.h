/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Raw VQA frame data for colour mode 4 movies: the pointer command stream expanded to one
// codebook entry per block, and the codebook in RGBA8 form. Pure code, no Windows or bgfx, so
// the decoder tests and the GPU path share one definition of what a frame means.

#pragma once

#include <cstddef>
#include <cstdint>

/// Entry value of a block the frame leaves as it was.
constexpr uint16_t VQA_RAW_KEEP = 0xFFFF;

/// The codebook word that colour mode 4 uses as the transparent key of a masked block.
constexpr uint16_t VQA_RAW_KEY_PIXEL = 0x8000;

/// <summary>
/// Expands an RSD pointer command stream into one entry per block, in block order.
/// Blocks the stream skips hold VQA_RAW_KEEP. masked_out, when not null, holds 1 for blocks
/// drawn by a masked command, where a codebook pixel equal to VQA_RAW_KEY_PIXEL is not drawn.
/// A command may not run past the end of its block row, as the decoders cannot follow it.
/// </summary>
/// <param name="ptrs">The expanded pointer data.</param>
/// <param name="size">Bytes in ptrs.</param>
/// <param name="entries">Codebook entries available. Any entry at or past it is refused.</param>
/// <param name="entry_out">blocksperrow * rows words.</param>
/// <param name="masked_out">blocksperrow * rows bytes, or null.</param>
/// <returns>bool; false when the stream reads past size, leaves the frame short, runs past a
/// row or names an entry that does not exist. The outputs are then unspecified.</returns>
bool Vqa_Rsd_Expand(uint8_t const * ptrs, size_t size, int blocksperrow, int rows, uint32_t entries, uint16_t * entry_out, uint8_t * masked_out);

/// <summary>
/// Applies expanded entries to a persistent RGB555 frame exactly as the colour mode 4 delta
/// decoders write their frame. Blocks marked VQA_RAW_KEEP are left alone.
/// </summary>
/// <param name="frame">Pixels, pitch_pixels words per row.</param>
/// <param name="codebook">Codebook words, block_w * block_h per entry.</param>
void Vqa_Raw_Apply_555(uint16_t * frame, ptrdiff_t pitch_pixels, uint16_t const * codebook, int block_w, int block_h, int blocksperrow, int rows, uint16_t const * entries, uint8_t const * masked);

/// <summary>
/// Converts RGB555 codebook words to RGBA8 bytes by bit replication. A word equal to
/// VQA_RAW_KEY_PIXEL gets alpha 0, every other word alpha 255.
/// </summary>
void Vqa_Codebook_To_Rgba8(uint16_t const * codebook, size_t words, uint8_t * rgba_out);

/// <summary>
/// One decoded frame of a colour mode 4 movie as the decoder saw it, valid for the duration of
/// the sink call.
/// </summary>
struct VqaRawFrame {
	int FrameNumber;
	int Width;				// Pixels.
	int Height;
	int BlockWidth;
	int BlockHeight;
	int BlocksPerRow;
	int Rows;
	uint16_t const * Entries;		// BlocksPerRow * Rows, VQA_RAW_KEEP for a block left as it was.
	uint8_t const * Masked;			// Same count, 1 for a masked block.
	uint16_t const * Codebook;		// RGB555 words, before the display conversion.
	uint32_t CodebookWords;
	uint32_t CodebookGeneration;		// Counts the full codebooks the movie has loaded.
};

/// <summary>
/// Receives each frame of a colour mode 4 movie before the decoder draws it.
/// </summary>
class VqaRawSink
{
	public:
		virtual void On_Raw_Frame(VqaRawFrame const & frame) = 0;

	protected:
		~VqaRawSink(void) {}
};
