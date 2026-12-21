/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "always.h"

#include "announceduckgame.h"

#include "announceduck.h"
#include "audioengine.h"
#include "ccfile.h"
#include "dsaudio.h"
#include "globals.h"
#include "goptions.h"
#include "spatialaudio.h"
#include "speechenvelope.h"
#include "speechenvelopejob.h"
#include "vox.h"

#include <algorithm>
#include <cstring>
#include <utility>
#include <vector>

namespace {

struct Voice {
	int Handle = -1;
	unsigned long StartMs = 0;
	unsigned Ticket = 0;					// The envelope is being built off the game thread (speechenvelopejob.h).
	SpeechEnvelope::Envelope Envelope;		// Unknown until then: the voice counts as heard while it plays.
};

AnnounceDuck::State _State;
unsigned long _LastMs = 0;
unsigned long _BriefingMs = 0;
unsigned long _LastHeardMs = 0;		// When a voice was last heard; 0 is never.
bool _Briefing = false;
bool _BriefingMore = false;
Voice _Line;
Voice _Brief;

// Presentation time only; the duck never touches the simulation.
unsigned long Now(void)
{
	return(GetTickCount());
}


void Apply(float amount, AnnounceDuck::Tuning const & tuning)
{
	float const level = AnnounceDuck::Gain(amount, tuning.DepthDb);
	float const voice = AnnounceDuck::Gain(amount, tuning.VoiceDepthDb);
	Audio.Set_Announcer_Duck(level, level, voice);
	Spatial.Set_Duck(level, level, voice);
	AudioEngine::Set_Mid_Scoop(amount * AudioEngine::Get_Mid_Scoop_Db());
}


// A copy of an AUD sample in memory, as long as its header says, as DSAudio plays it. The speech
// buffer is reused by the next line, so the worker gets its own bytes.
std::vector<unsigned char> Copy_Of_Sample(void const * sample)
{
	if (sample == nullptr) return(std::vector<unsigned char>());
	AUDHeaderType header;
	std::memcpy(&header, sample, sizeof(header));
	unsigned char const * bytes = static_cast<unsigned char const *>(sample);
	return(std::vector<unsigned char>(bytes, bytes + sizeof(header) + (size_t)std::max(header.Size, 0)));
}


// Takes the envelope of a voice when the worker has built it.
void Collect(Voice & voice, SpeechEnvelopeJobs::ChannelType channel)
{
	if (voice.Ticket != 0 && Speech_Envelope_Jobs().Take(channel, voice.Ticket, voice.Envelope)) voice.Ticket = 0;
}


bool Heard(Voice const & voice, unsigned long now)
{
	return(SpeechEnvelope::Audible(voice.Envelope, (float)(now - voice.StartMs) / 1000.0f));
}


bool Line_Playing(void)
{
	return(SpeechBuffer[0] != nullptr && Audio.Is_Sample_Playing(SpeechBuffer[0]));
}


// The line playing now has been heard and has not ended yet.
bool Line_After_Voice(unsigned long now)
{
	if (!Line_Playing()) return(false);
	if (_Line.Handle < 0 || Audio.Get_Playing_Sample_Handle(SpeechBuffer[0]) != _Line.Handle) return(true);
	return((float)(now - _Line.StartMs) / 1000.0f >= SpeechEnvelope::Head_Silence(_Line.Envelope));
}


// The EVA or CABAL line playing now is heard. A line the duck was not told about counts as heard
// for as long as it plays.
bool Line_Heard(unsigned long now)
{
	if (!Line_Playing()) return(false);
	if (_Line.Handle < 0 || Audio.Get_Playing_Sample_Handle(SpeechBuffer[0]) != _Line.Handle) return(true);
	return(Heard(_Line, now));
}


bool Briefing_Heard(unsigned long now)
{
	if (!_Briefing || now - _BriefingMs >= 400) return(false);
	if (_Brief.Handle < 0 || !Audio.Sample_Status(_Brief.Handle)) return(true);
	return(Heard(_Brief, now));
}


// The line playing now starts with silence that ends within the bridge of the last voice heard.
bool Line_Bridged(unsigned long now)
{
	if (_LastHeardMs == 0 || !Line_Playing() || _Line.Handle < 0) return(false);
	if (Audio.Get_Playing_Sample_Handle(SpeechBuffer[0]) != _Line.Handle) return(false);
	float const until = SpeechEnvelope::Head_Silence(_Line.Envelope) - (float)(now - _Line.StartMs) / 1000.0f;
	return(AnnounceDuck::Bridges((float)(now - _LastHeardMs) / 1000.0f, until, SpeechEnvelope::Tuning().BridgeSeconds));
}

}


void Announce_Duck_Update(void)
{
	unsigned long const now = Now();
	float dt = (_LastMs == 0) ? 0.03f : (float)(now - _LastMs) / 1000.0f;
	if (_LastMs != 0 && dt < 0.015f) return;
	_LastMs = now;
	Collect(_Line, SpeechEnvelopeJobs::CHANNEL_LINE);
	Collect(_Brief, SpeechEnvelopeJobs::CHANNEL_BRIEFING);

	AnnounceDuck::Tuning const tuning = AnnounceDuck::At_Strength(Options.AnnouncerDuckAmount);
	bool const enabled = Options.IsAnnouncerDuck && Audio_Available();
	bool const queued = enabled && Is_Speech_Queued();
	bool const heard = enabled && (Line_Heard(now) || Briefing_Heard(now));
	bool const down = enabled && (heard || AnnounceDuck::Holds(false, Line_After_Voice(now), queued, Line_Bridged(now)));
	if (heard) _LastHeardMs = now;
	bool const more = queued || (enabled && _BriefingMore && now - _BriefingMs < 400);
	if (!down && _State.Amount <= 0.0f && _State.Hold <= 0.0f) return;
	Apply(AnnounceDuck::Step(_State, down, dt, tuning, more), tuning);
}


void Announce_Duck_Line(void const * sample, int handle)
{
	_Line = Voice();
	if (sample == nullptr || handle < 0) {
		Speech_Envelope_Jobs().Cancel(SpeechEnvelopeJobs::CHANNEL_LINE);
		return;
	}
	_Line.Handle = handle;
	_Line.StartMs = Now();
	_Line.Ticket = Speech_Envelope_Jobs().Submit(SpeechEnvelopeJobs::CHANNEL_LINE, Copy_Of_Sample(sample));
}


void Announce_Duck_Briefing(bool playing, bool more)
{
	_Briefing = playing;
	_BriefingMore = more;
	if (playing || more) _BriefingMs = Now();
	if (!playing && _Brief.Handle >= 0) {
		_Brief = Voice();
		Speech_Envelope_Jobs().Cancel(SpeechEnvelopeJobs::CHANNEL_BRIEFING);
	}
	Announce_Duck_Update();
}


namespace {

// A briefing voice from a file image; an empty image is a voice whose envelope cannot be known.
void Briefing_Voice(int handle, std::vector<unsigned char> && image)
{
	_Brief = Voice();
	Speech_Envelope_Jobs().Cancel(SpeechEnvelopeJobs::CHANNEL_BRIEFING);
	if (handle < 0) return;
	_Brief.Handle = handle;
	_Brief.StartMs = Now();
	if (!image.empty()) _Brief.Ticket = Speech_Envelope_Jobs().Submit(SpeechEnvelopeJobs::CHANNEL_BRIEFING, std::move(image));
}

}


void Announce_Duck_Briefing_Voice(int handle, void const * image, size_t size)
{
	std::vector<unsigned char> bytes;
	if (handle >= 0 && image != nullptr) {
		if (size == 0) {
			// An AUD sample as long as its header says: give the worker the file image of it.
			bytes = Copy_Of_Sample(image);
		} else {
			unsigned char const * from = static_cast<unsigned char const *>(image);
			bytes.assign(from, from + size);
		}
	}
	Briefing_Voice(handle, std::move(bytes));
}


void Announce_Duck_Briefing_File(int handle, char const * filename)
{
	std::vector<unsigned char> image;
	if (handle >= 0 && filename != nullptr) {
		CCFileClass file(filename);
		int const size = file.Is_Available() ? file.Size() : 0;
		if (size > 0 && size <= 16 * 1024 * 1024) {
			image.resize((size_t)size);
			if (file.Read(image.data(), size) != size) image.clear();
		}
	}
	Briefing_Voice(handle, std::move(image));
}


bool Announce_Duck_Line_Voice_Over(void)
{
	Collect(_Line, SpeechEnvelopeJobs::CHANNEL_LINE);
	if (!Line_Playing() || _Line.Handle < 0 || !_Line.Envelope.Known) return(false);
	if (Audio.Get_Playing_Sample_Handle(SpeechBuffer[0]) != _Line.Handle) return(false);
	float const played = (float)(Now() - _Line.StartMs) / 1000.0f;
	return(played >= _Line.Envelope.Seconds - SpeechEnvelope::Tail_Silence(_Line.Envelope));
}


int Announce_Duck_Movie_Percent(void)
{
	return(AnnounceDuck::Movie_Dip_Percent(Options.IsAnnouncerDuck, Options.AnnouncerDuckAmount));
}


void Announce_Duck_Reset(void)
{
	AnnounceDuck::Reset(_State);
	_Briefing = false;
	_BriefingMore = false;
	_Line = Voice();
	_Brief = Voice();
	Speech_Envelope_Jobs().Cancel(SpeechEnvelopeJobs::CHANNEL_LINE);
	Speech_Envelope_Jobs().Cancel(SpeechEnvelopeJobs::CHANNEL_BRIEFING);
	_LastMs = 0;
	_LastHeardMs = 0;
	Apply(0.0f, AnnounceDuck::Tuning());
}


float Announce_Duck_Amount(void)
{
	return(_State.Amount);
}
