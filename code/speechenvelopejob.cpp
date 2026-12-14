/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "always.h"

#include "speechenvelopejob.h"

#include <utility>


unsigned SpeechEnvelopeJobs::Submit(ChannelType channel, std::vector<unsigned char> && bytes)
{
	std::lock_guard<std::mutex> guard(Lock);
	Slot & slot = Slots[channel];
	slot.Ticket = NextTicket++;
	if (NextTicket == 0) NextTicket = 1;
	slot.Queued = true;
	slot.Ready = false;
	slot.Bytes = std::move(bytes);
	slot.Result = SpeechEnvelope::Envelope();
	return(slot.Ticket);
}


bool SpeechEnvelopeJobs::Take(ChannelType channel, unsigned ticket, SpeechEnvelope::Envelope & out)
{
	std::lock_guard<std::mutex> guard(Lock);
	Slot & slot = Slots[channel];
	if (ticket == 0 || slot.Ticket != ticket || !slot.Ready) return(false);
	out = std::move(slot.Result);
	slot = Slot();
	return(true);
}


void SpeechEnvelopeJobs::Cancel(ChannelType channel)
{
	std::lock_guard<std::mutex> guard(Lock);
	Slots[channel] = Slot();
}


int SpeechEnvelopeJobs::Run(void)
{
	int built = 0;
	for (int channel = 0; channel < CHANNEL_COUNT; channel++) {
		unsigned ticket = 0;
		std::vector<unsigned char> bytes;
		{
			std::lock_guard<std::mutex> guard(Lock);
			Slot & slot = Slots[channel];
			if (!slot.Queued) continue;
			slot.Queued = false;
			ticket = slot.Ticket;
			bytes = std::move(slot.Bytes);
			slot.Bytes = std::vector<unsigned char>();
		}

		// The decode runs without the lock, so the game thread never waits for it.
		SpeechEnvelope::Envelope envelope = (channel == CHANNEL_LINE)
			? SpeechEnvelope::From_Aud_Sample(bytes.data(), bytes.size())
			: SpeechEnvelope::From_File_Image(bytes.data(), bytes.size());
		built++;

		std::lock_guard<std::mutex> guard(Lock);
		Slot & slot = Slots[channel];
		if (slot.Ticket == ticket && !slot.Queued) {
			slot.Result = std::move(envelope);
			slot.Ready = true;
		}
	}
	return(built);
}


bool SpeechEnvelopeJobs::Waiting(void)
{
	std::lock_guard<std::mutex> guard(Lock);
	for (Slot const & slot : Slots) {
		if (slot.Queued) return(true);
	}
	return(false);
}


// Never destroyed: the keeper thread is detached and may still be in Run while the process exits.
SpeechEnvelopeJobs & Speech_Envelope_Jobs(void)
{
	static SpeechEnvelopeJobs * const jobs = new SpeechEnvelopeJobs;
	return(*jobs);
}


void Speech_Envelope_Jobs_Service(void)
{
	Speech_Envelope_Jobs().Run();
}
