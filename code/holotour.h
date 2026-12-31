/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The holotable tour's colours and battle log, the pure part (brief 2.8): which side presses a
// contested territory (the lean, decision 4), the log of battles kept in the profile's WDT.INI
// ([Tour] Log=), the per-theatre counts and the force bar. Presentation only: the log is written
// after a match beside the tour's owners and nothing here reaches the simulation.

#pragma once

#include "wdttour.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace HoloTour {

int const SLOTS = WDT_TOUR_SLOTS;
int const SLICE = WDT_TOUR_SLICE;
int const THEATRES = WDT_TOUR_CONTINENTS;
int const LOG_CAP = 12;			// entries kept, newest first
int const LOG_OPENED_MAX = 6;	// territories one entry records as opened
// The longest text Encode_Log writes, slots having at most three digits: what [Tour] Log= must hold.
int const LOG_TEXT_MAX = LOG_CAP * (3 + 2 + LOG_OPENED_MAX * 4) + LOG_CAP - 1;
static_assert(SLOTS <= 1000, "the log writes and reads slots of at most three digits");

// Owner codes as the tour record keeps them (WDTState): 0 contested, 1 GDI, 2 Nod.
int const CONTESTED = 0;
int const GDI = 1;
int const NOD = 2;

struct LogEntryType {
	int Slot = -1;				// the territory fought for, 0 to SLOTS - 1
	int Winner = 0;				// GDI or NOD
	std::vector<int> Opened;	// territories the result put on the front
};

// "slot.winner.opened1.opened2...", entries joined by ",", newest first.
inline std::string Encode_Log(std::vector<LogEntryType> const & log)
{
	std::string out;
	for (size_t i = 0; i < log.size() && i < (size_t)LOG_CAP; i++) {
		if (i) out += ",";
		out += std::to_string(log[i].Slot) + "." + std::to_string(log[i].Winner);
		for (size_t j = 0; j < log[i].Opened.size() && j < (size_t)LOG_OPENED_MAX; j++) {
			out += "." + std::to_string(log[i].Opened[j]);
		}
	}
	return(out);
}

// Entries that do not read (a bad slot or winner) are left out; at most LOG_CAP are kept.
inline std::vector<LogEntryType> Decode_Log(std::string const & text)
{
	std::vector<LogEntryType> log;
	size_t at = 0;
	while (at <= text.size() && log.size() < (size_t)LOG_CAP) {
		size_t const end = std::min(text.find(',', at), text.size());
		std::string const entry = text.substr(at, end - at);
		at = end + 1;
		std::vector<int> numbers;
		bool ok = !entry.empty();
		size_t p = 0;
		while (ok && p <= entry.size()) {
			size_t const dot = std::min(entry.find('.', p), entry.size());
			std::string const piece = entry.substr(p, dot - p);
			p = dot + 1;
			if (piece.empty() || piece.find_first_not_of("0123456789") != std::string::npos || piece.size() > 3) {
				ok = false;
				break;
			}
			numbers.push_back(std::atoi(piece.c_str()));
			if (dot == entry.size()) break;
		}
		if (ok && numbers.size() >= 2 && numbers[0] < SLOTS && (numbers[1] == GDI || numbers[1] == NOD)) {
			LogEntryType e;
			e.Slot = numbers[0];
			e.Winner = numbers[1];
			for (size_t j = 2; j < numbers.size() && e.Opened.size() < (size_t)LOG_OPENED_MAX; j++) {
				if (numbers[j] < SLOTS) e.Opened.push_back(numbers[j]);
			}
			log.push_back(e);
		}
		if (end == text.size()) break;
	}
	return(log);
}

// The newest entry goes first; the oldest beyond the cap goes.
inline std::vector<LogEntryType> Push_Log(std::vector<LogEntryType> log, LogEntryType const & entry)
{
	log.insert(log.begin(), entry);
	if (log.size() > (size_t)LOG_CAP) log.resize(LOG_CAP);
	return(log);
}

// The territories a battle put on the front: contested after it and not before (WDT_Advance_Front
// returns nothing, so the owners are compared). base is added to each index (the theatre's first slot).
inline std::vector<int> Opened(unsigned char const * before, unsigned char const * after, int count, int base)
{
	std::vector<int> out;
	for (int i = 0; i < count; i++) {
		if (after[i] == CONTESTED && before[i] != CONTESTED && out.size() < (size_t)LOG_OPENED_MAX) {
			out.push_back(base + i);
		}
	}
	return(out);
}

// The side pressing a contested territory, GDI or NOD: the side whose win opened it, by the newest
// log entry that did; otherwise the side holding more of its neighbours (adjacent, indices inside
// its theatre); a tie by the preview's rule, odd slots GDI (template.html:256).
inline int Lean(int slot, int const * owners, int adjcount, unsigned char const * adjacent, std::vector<LogEntryType> const & log)
{
	for (LogEntryType const & e : log) {
		if (std::find(e.Opened.begin(), e.Opened.end(), slot) != e.Opened.end()) return(e.Winner);
	}
	int const base = slot / SLICE * SLICE;
	int gdi = 0;
	int nod = 0;
	for (int i = 0; i < adjcount; i++) {
		int const other = base + adjacent[i];
		if (other < 0 || other >= SLOTS) continue;
		if (owners[other] == GDI) gdi++;
		if (owners[other] == NOD) nod++;
	}
	if (gdi != nod) return(gdi > nod ? GDI : NOD);
	return((slot % 2) ? GDI : NOD);
}

// The state texture's owner code (template.html:460): 1 GDI, 2 Nod, 3 contested leaning GDI, 4 leaning Nod.
inline int Code(int owner, int lean)
{
	if (owner == GDI) return(1);
	if (owner == NOD) return(2);
	return(lean == GDI ? 3 : 4);
}

// Keep the pressing side legible on either faction's panel. Held territory keeps its own colours.
inline unsigned Front_Ink(int side)
{
	return(side == GDI ? 0x7DF2A6u : 0xDFA4FFu);
}

inline char const * Front_Label(int side)
{
	return(side == GDI ? "GDI PRESSING" : "NOD PRESSING");
}

// A hover never changes the row under the pointer. Only a committed selection or a battle report
// takes space away from the fronts list.
inline int Front_Rows(bool choosing, bool inspecting, bool preview, size_t reports)
{
	if (choosing || (inspecting && preview)) return(4);
	if (inspecting) return(6);
	if (reports == 0) return(11);
	return(reports == 1 ? 8 : 6);
}

struct CountsType {
	int Gdi = 0;
	int Nod = 0;
	int Front = 0;
};

// Over the whole tour (theatre -1) or one theatre.
inline CountsType Counts(int const * owners, int theatre = -1)
{
	CountsType c;
	for (int x = 0; x < SLOTS; x++) {
		if (theatre >= 0 && x / SLICE != theatre) continue;
		if (owners[x] == GDI) c.Gdi++;
		else if (owners[x] == NOD) c.Nod++;
		else c.Front++;
	}
	return(c);
}

// The force bar's three parts as fractions of the tour's territories (template.html:670).
inline void Force_Bar(CountsType const & c, double & gdi, double & front, double & nod)
{
	gdi = c.Gdi / (double)SLOTS;
	front = c.Front / (double)SLOTS;
	nod = c.Nod / (double)SLOTS;
}

}
