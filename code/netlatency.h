/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "latencyview.h"

#include <string>
#include <vector>

class HouseClass;
class ShellCanvasClass;

// What the score card shows for one player's latency. Built from counters the connections already keep.
struct NetLatencyRowType {
	bool IsLocal = false;				// The row shows the shared input delay instead of a round trip.
	bool HasValue = false;				// False draws a dash.
	std::string Value;					// "64 MS", or "6 FR  400 MS" for the local row.
	std::string Peak;					// "PK 140", empty when unknown.
	std::string Loss;					// "LOSS 3%" or "RETRY 2", empty when the link is clean.
	LatencyView::Quality Band = LatencyView::Quality::None;
	int LossLevel = 0;					// 0 none, 1 some, 2 heavy.
};

// True in a network match with at least one remote player connection; false in the campaign and in a skirmish.
bool Net_Latency_Active(void);

// Takes a reading of every connection about once a second. Reads counters only.
void Net_Latency_Update(unsigned now_ms);

// Fills the row for a house. Computer players, and players without a connection, get a dash.
void Net_Latency_Row(HouseClass const * house, NetLatencyRowType & row);

// The column heading; it says so when the match is routed through a relay.
std::string Net_Latency_Header(void);

// Adds the explanation lines for the footer of the score card.
void Net_Latency_Footer(std::vector<std::string> & lines);

// Draws a four-bar signal meter 66 x 40 at x, y in the shape of the waiting-for-players screen.
void Net_Latency_Draw_Meter(ShellCanvasClass & canvas, float x, float y, LatencyView::Quality quality, unsigned ink);
