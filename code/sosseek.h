/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "soscomp.h"

#include <cstdint>

namespace SosSeek {

struct FrameHeader {
	uint16_t FrameSize;
	uint16_t DataSize;
	int32_t Magic;
};

struct Result {
	int SkippedPacked;		// Bytes of frames, headers included, the reader moved past.
	int SkippedUnpacked;	// Unpacked bytes those frames hold.
};


/// <summary>
/// Sets a stream's shape and clears its state, as DSAudio::Play_Sample_Handle does for an SOS stream.
/// </summary>
inline void Start(SosCompressInfo & info, bool stereo, bool sixteen)
{
	info.ChannelCount = stereo ? 2 : 1;
	info.BitSize = sixteen ? 16 : 8;
	if (info.BitSize == 16 && info.ChannelCount == 1) {
		sosCODECInitStream(&info);
	} else {
		General_sosCODECInitStream(&info);
	}
}


/// <summary>
/// Moves a reader that stands on the first frame of an SOS stream past whole frames holding at most
/// target unpacked bytes, decoding each so that info ends with the state the stream has at the frame
/// the reader stops on. Starting the stream there with that state plays what a straight play would.
/// </summary>
/// <param name="reader">Has int Read(void *, int) returning the bytes read, and void Skip(int) moving
/// by a signed byte count. It is left on the first frame not skipped.</param>
/// <param name="info">State at the reader's frame on entry (see Start); state at its stop on return.</param>
/// <param name="target">Unpacked bytes to skip at most.</param>
/// <param name="magic">The frame header's magic number.</param>
template <typename Reader>
Result Walk(Reader & reader, SosCompressInfo & info, int target, int32_t magic)
{
	Result result{0, 0};
	unsigned char packed[SOS_LARGEST_FRAME];

	while (result.SkippedUnpacked < target) {
		FrameHeader header;
		int const got = reader.Read(&header, (int)sizeof(header));
		if (got != (int)sizeof(header)) {
			if (got > 0) {
				reader.Skip(-got);
			}
			break;
		}

		if (header.Magic != magic || header.FrameSize == 0 || result.SkippedUnpacked + header.DataSize > target) {
			reader.Skip(-(int)sizeof(header));
			break;
		}

		if (header.FrameSize == header.DataSize) {
			reader.Skip(header.FrameSize);
		} else {
			if (header.FrameSize > sizeof(packed)) {
				reader.Skip(-(int)sizeof(header));
				break;
			}

			int const body = reader.Read(packed, header.FrameSize);
			if (body != header.FrameSize || !sosCODECDecodeFrame(&info, packed, header.FrameSize, header.DataSize, nullptr)) {
				reader.Skip(-(int)sizeof(header) - (body > 0 ? body : 0));
				break;
			}
		}

		result.SkippedPacked += (int)sizeof(header) + header.FrameSize;
		result.SkippedUnpacked += header.DataSize;
	}

	return(result);
}

}	// namespace SosSeek
