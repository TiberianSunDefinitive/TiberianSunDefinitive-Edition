/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

/// <summary>
/// Where in a spoken line the voice can be heard. The announcer duck follows these stretches
/// instead of the whole sample, so the silence at the head and tail of a recording, and the time
/// a line waits in the queue, leave the game's level alone. Presentation only.
/// </summary>
namespace SpeechEnvelope {

	struct Tuning {
		float WindowSeconds = 0.01f;	// Loudness is measured over windows this long.
		float RelativeDb = -30.0f;		// A window this far under the line's loudest window is not heard.
		float FloorDb = -50.0f;			// Nor is one quieter than this (full scale is 0 dB).
		float BridgeSeconds = 1.0f;		// A pause inside a line shorter than this still counts as heard (the longest in the game's lines is 0.88 s).
	};

	struct Span {
		float Begin;	// Seconds from the start of the sample.
		float End;
	};

	struct Envelope {
		std::vector<Span> Spans;	// In order, not overlapping.
		float Seconds = 0.0f;		// Length of the sample.
		bool Known = false;			// False when the sample could not be read; treat it as heard throughout.
	};

	/// Builds the envelope of 16 bit PCM. Channels are interleaved.
	Envelope From_Pcm16(int16_t const * samples, size_t frames, int channels, int rate, Tuning const & tuning = Tuning());

	/// Decodes such a sample into interleaved 16 bit PCM and the rate it plays at. Returns false
	/// for any other compression or a malformed sample.
	bool Decode_Aud_Sample(void const * data, size_t size, std::vector<int16_t> & pcm, int & channels, int & rate);

	/// Builds the envelope of a sample the way DSAudio plays it: an AUD header followed by raw PCM
	/// or SOS frames. Size is the bytes available from data. Returns an unknown envelope for any
	/// other compression or a malformed sample.
	Envelope From_Aud_Sample(void const * data, size_t size, Tuning const & tuning = Tuning());

	/// Builds the envelope of a file image: a RIFF WAVE with PCM, or an AUD file.
	Envelope From_File_Image(void const * data, size_t size, Tuning const & tuning = Tuning());

	/// True when the voice is heard at this many seconds into the sample. An unknown envelope is
	/// heard for as long as it plays.
	bool Audible(Envelope const & envelope, float seconds);

	/// Seconds from the start to the first heard moment and from the last heard moment to the end;
	/// both are the whole length when nothing is heard.
	float Head_Silence(Envelope const & envelope);
	float Tail_Silence(Envelope const & envelope);
}
