/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "always.h"

#include "announceduckgame.h"

#include "announceduck.h"
#include "dsaudio.h"
#include "globals.h"
#include "goptions.h"
#include "spatialaudio.h"
#include "vox.h"

namespace {

AnnounceDuck::State _State;
unsigned long _LastMs = 0;
unsigned long _BriefingMs = 0;
bool _Briefing = false;

void Apply(float amount)
{
	AnnounceDuck::Tuning const tuning;
	float const level = AnnounceDuck::Gain(amount, tuning.DepthDb);
	float const voice = AnnounceDuck::Gain(amount, tuning.VoiceDepthDb);
	Audio.Set_Announcer_Duck(level, level, voice);
	Spatial.Set_Duck(level, level, voice);
}

}


void Announce_Duck_Update(void)
{
	unsigned long const now = GetTickCount();
	float dt = (_LastMs == 0) ? 0.03f : (float)(now - _LastMs) / 1000.0f;
	if (_LastMs != 0 && dt < 0.015f) return;
	_LastMs = now;

	bool const briefing = _Briefing && (now - _BriefingMs) < 400;
	bool const active = Options.IsAnnouncerDuck && Audio_Available() && (briefing || Is_Speaking());
	if (!active && _State.Amount <= 0.0f && _State.Hold <= 0.0f) return;
	Apply(AnnounceDuck::Step(_State, active, dt));
}


void Announce_Duck_Briefing(bool playing)
{
	_Briefing = playing;
	if (playing) _BriefingMs = GetTickCount();
	Announce_Duck_Update();
}


void Announce_Duck_Reset(void)
{
	AnnounceDuck::Reset(_State);
	_Briefing = false;
	_LastMs = 0;
	Apply(0.0f);
}
