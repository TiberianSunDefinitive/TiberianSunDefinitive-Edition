/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include "speechenvelope.h"

#include <cstddef>
#include <mutex>
#include <vector>

/// <summary>
/// Builds speech envelopes (speechenvelope.h) away from the game thread. Decoding a long line or
/// a briefing voice costs milliseconds, which the game thread must not spend at the start of a
/// line. The game thread hands over a copy of the bytes; a worker builds the envelope; the game
/// thread takes it when it is ready and treats the line as heard while it plays until then.
/// Each channel holds one job: a newer job on a channel replaces an older one that has not been
/// taken, so a result never reaches a line it does not belong to. Presentation only.
/// </summary>
class SpeechEnvelopeJobs {
	public:
		enum ChannelType {
			CHANNEL_LINE,		// The EVA or CABAL line playing now: an AUD sample as DSAudio plays it.
			CHANNEL_BRIEFING,	// A briefing voice: a file image (WAV or AUD).
			CHANNEL_COUNT
		};

		/// Game thread: hands over the bytes and returns the job's ticket (never 0).
		unsigned Submit(ChannelType channel, std::vector<unsigned char> && bytes);

		/// Game thread: takes the envelope of this ticket when the worker has built it. False while
		/// it is not ready, and for a ticket that a newer job on the channel replaced.
		bool Take(ChannelType channel, unsigned ticket, SpeechEnvelope::Envelope & out);

		/// Game thread: forgets the channel's job and any result not taken.
		void Cancel(ChannelType channel);

		/// Worker: builds every envelope waiting. Returns how many it built.
		int Run(void);

		/// True when a job waits for the worker.
		bool Waiting(void);

	private:
		struct Slot {
			unsigned Ticket = 0;					// The newest job; 0 when none.
			bool Queued = false;					// Its bytes wait for the worker.
			bool Ready = false;						// Its envelope is built.
			std::vector<unsigned char> Bytes;
			SpeechEnvelope::Envelope Result;
		};

		std::mutex Lock;
		Slot Slots[CHANNEL_COUNT];
		unsigned NextTicket = 1;
};

/// The game's jobs; the DSAudio keeper thread runs them (Speech_Envelope_Jobs_Service).
SpeechEnvelopeJobs & Speech_Envelope_Jobs(void);

/// Called by the DSAudio keeper thread on each of its turns.
void Speech_Envelope_Jobs_Service(void);
