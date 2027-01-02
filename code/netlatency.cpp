/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "netlatency.h"

#include "globals.h"
#include "house.h"
#include "ipxmgr.h"
#include "session.h"
#include "shelldraw.h"

#include <mmsystem.h>

namespace {

constexpr int MAX_LINKS = 32;
constexpr unsigned SAMPLE_MS = 1000;

LatencyView::Link _Links[MAX_LINKS];
bool _Linked[MAX_LINKS];
unsigned _LastSample = 0;
int _LastFrame = -1;

bool Is_Network_Match(void)
{
	if (Session.Play || (Session.Type != GAME_IPX && Session.Type != GAME_INTERNET)) {
		return(false);
	}
	return(Ipx.Num_Connections() > 0);
}

int House_Slot(HouseClass const * house)
{
	for (int index = 0; index < Houses.Count() && index < MAX_LINKS; index++) {
		if (Houses[index] == house) {
			return(index);
		}
	}
	return(-1);
}

void Reset_Links(void)
{
	for (int slot = 0; slot < MAX_LINKS; slot++) {
		_Links[slot].Reset();
		_Linked[slot] = false;
	}
	_LastSample = 0;
}

LatencyView::Route Current_Route(void)
{
	switch (Ipx.Transport_Mode()) {
		case IPXManagerClass::TRANSPORT_TUNNEL: return(LatencyView::Route::Relay);
		case IPXManagerClass::TRANSPORT_LAN: return(LatencyView::Route::Lan);
		case IPXManagerClass::TRANSPORT_DIRECT:
		case IPXManagerClass::TRANSPORT_DIRECT_PEERS: return(LatencyView::Route::Direct);
		default: return(LatencyView::Route::Unknown);
	}
}

}	// namespace


bool Net_Latency_Active(void)
{
	return(Is_Network_Match());
}


void Net_Latency_Update(unsigned now_ms)
{
	if (!Is_Network_Match() || (int)Frame < _LastFrame) {
		Reset_Links();
		_LastFrame = Is_Network_Match() ? (int)Frame : -1;
		if (!Is_Network_Match()) {
			return;
		}
	}
	_LastFrame = (int)Frame;
	if (_LastSample != 0 && now_ms - _LastSample < SAMPLE_MS) {
		return;
	}
	_LastSample = now_ms != 0 ? now_ms : 1;

	bool seen[MAX_LINKS] = {};
	for (int index = 0; index < Ipx.Num_Connections(); index++) {
		int const id = Ipx.Connection_ID(index);
		IPXManagerClass::LinkCountersType counters;
		if (id < 0 || id >= MAX_LINKS || !Ipx.Link_Counters(index, counters)) {
			continue;
		}
		LatencyView::Reading reading;
		reading.HasSample = counters.Samples > 0;
		reading.Ms = LatencyView::Ticks_To_Ms(counters.AvgTicks);
		reading.Resends = counters.Resends;
		reading.PercentLost = counters.PercentLost;
		_Links[id].Push(reading);
		seen[id] = true;
	}
	for (int slot = 0; slot < MAX_LINKS; slot++) {
		if (!seen[slot]) {
			_Links[slot].Reset();
		}
		_Linked[slot] = seen[slot];
	}
}


void Net_Latency_Row(HouseClass const * house, NetLatencyRowType & row)
{
	row = NetLatencyRowType();
	if (house == NULL) {
		return;
	}
	if (house == PlayerPtr) {
		row.IsLocal = true;
		row.Value = LatencyView::Format_Input_Delay((int)Session.MaxAhead, Session.DesiredFrameRate);
		row.HasValue = Session.MaxAhead > 0;
		return;
	}
	int const slot = house->IsHuman ? House_Slot(house) : -1;
	if (slot < 0 || !_Linked[slot] || !_Links[slot].Has_Value()) {
		return;
	}
	LatencyView::Link const & link = _Links[slot];
	row.HasValue = true;
	row.Value = LatencyView::Format_Ms(link.Average_Ms());
	row.Peak = LatencyView::Format_Peak(link.Peak_Ms());
	row.Loss = LatencyView::Format_Loss(link.Percent_Lost(), link.Recent_Resends());
	row.LossLevel = link.Loss();
	row.Band = link.Band_Of();
}


std::string Net_Latency_Header(void)
{
	return(Current_Route() == LatencyView::Route::Relay ? "PING  (VIA RELAY)" : "PING");
}


void Net_Latency_Footer(std::vector<std::string> & lines)
{
	if (!Is_Network_Match()) {
		return;
	}
	lines.push_back("PING IS THE SMOOTHED ROUND TRIP TO EACH PLAYER; PK IS THE WORST OF THE LAST 30 S. GOOD UNDER 80 MS, FAIR UNDER 160.");
	std::string input = "INPUT DELAY, SHARED BY ALL PLAYERS: " + LatencyView::Format_Input_Delay((int)Session.MaxAhead, Session.DesiredFrameRate);
	lines.push_back(input);
	char const * route = LatencyView::Route_Note(Current_Route());
	if (route[0] != '\0') {
		lines.push_back(std::string("ROUTE: ") + route);
	}
}


void Net_Latency_Draw_Meter(ShellCanvasClass & canvas, float x, float y, LatencyView::Quality quality, unsigned ink)
{
	int const bars = LatencyView::Bars_For(quality);
	for (int bar = 0; bar < 4; bar++) {
		float const h = 12.0f + bar * 9.0f;
		canvas.Fill(x + bar * 18.0f, y + 40.0f - h, 12.0f, h, bar < bars ? ink : SHELL_RULE);
	}
}


void Net_Latency_Snapshot(NetLatencySnapshot & out)
{
	out = NetLatencySnapshot();
	if (!Is_Network_Match()) {
		return;
	}
	Net_Latency_Update(timeGetTime());
	out.Active = true;
	out.Route = Current_Route();
	out.MaxAhead = static_cast<int>(Session.MaxAhead);
	out.FrameSendRate = static_cast<int>(Session.FrameSendRate);
	out.DesiredFrameRate = Session.DesiredFrameRate;

	int const count = Ipx.Num_Connections();
	out.Peers.reserve(static_cast<std::size_t>(std::max(0, count)));
	for (int index = 0; index < count; ++index) {
		int const id = Ipx.Connection_ID(index);
		if (id < 0 || id >= MAX_LINKS) {
			continue;
		}
		NetLatencyPeerSnapshot peer;
		peer.ConnectionId = id;
		char const * cname = Ipx.Connection_Name(id);
		peer.Name = cname != nullptr ? cname : "";
		IPXManagerClass::LinkCountersType counters = {};
		bool const have_counters = Ipx.Link_Counters(index, counters);
		if (have_counters && counters.Samples > 0) {
			peer.HasSample = true;
			peer.LiveMs = LatencyView::Ticks_To_Ms(counters.AvgTicks);
			peer.LossPct = counters.PercentLost;
		}
		if (_Linked[id] && _Links[id].Has_Value()) {
			peer.HasSample = true;
			peer.AvgMs = _Links[id].Average_Ms();
			peer.PeakMs = _Links[id].Peak_Ms();
			peer.LossPct = std::max(peer.LossPct, _Links[id].Percent_Lost());
			peer.RecentResends = _Links[id].Recent_Resends();
			peer.Band = _Links[id].Band_Of();
		} else if (peer.HasSample) {
			peer.AvgMs = peer.LiveMs;
			peer.PeakMs = peer.LiveMs;
			peer.Band = LatencyView::Quality_For(peer.LiveMs);
		}
		out.Peers.push_back(std::move(peer));
	}
}
