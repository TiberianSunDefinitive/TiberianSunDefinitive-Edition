/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "holotour.h"

#include <cstdio>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)

int main()
{
	using namespace HoloTour;

	// Encode and decode, newest first.
	std::vector<LogEntryType> log;
	LogEntryType a;
	a.Slot = 11;
	a.Winner = GDI;
	a.Opened = {12, 18};
	log = Push_Log(log, a);
	LogEntryType b;
	b.Slot = 47;
	b.Winner = NOD;
	log = Push_Log(log, b);
	CHECK(Encode_Log(log) == "47.2,11.1.12.18");
	std::vector<LogEntryType> back = Decode_Log("47.2,11.1.12.18");
	CHECK(back.size() == 2);
	CHECK(back[0].Slot == 47 && back[0].Winner == NOD && back[0].Opened.empty());
	CHECK(back[1].Slot == 11 && back[1].Winner == GDI && back[1].Opened.size() == 2 && back[1].Opened[1] == 18);

	// Bad entries are left out; empty text is an empty log.
	CHECK(Decode_Log("").empty());
	CHECK(Decode_Log("x.1,5.3,95.1,,3.").empty());
	CHECK(Decode_Log("x.1,5.1").size() == 1);
	CHECK(Decode_Log("4.2.200.5")[0].Opened.size() == 1);

	// The cap: 12 entries, the oldest goes.
	for (int i = 0; i < 20; i++) {
		LogEntryType e;
		e.Slot = i;
		e.Winner = GDI;
		log = Push_Log(log, e);
	}
	CHECK(log.size() == (size_t)LOG_CAP);
	CHECK(log[0].Slot == 19 && log[11].Slot == 8);
	CHECK(Decode_Log(Encode_Log(log)).size() == (size_t)LOG_CAP);

	// Opened: contested after and not before, with the theatre's base added.
	unsigned char before[5] = {1, 2, 0, 2, 2};
	unsigned char after[5] = {1, 0, 0, 0, 2};
	std::vector<int> opened = Opened(before, after, 5, 30);
	CHECK(opened.size() == 2 && opened[0] == 31 && opened[1] == 33);

	// Lean: by the log first, then by neighbours, then odd slots GDI.
	int owners[SLOTS] = {};
	for (int x = 0; x < SLOTS; x++) owners[x] = x < 39 ? GDI : (x < 51 ? CONTESTED : NOD);
	unsigned char adjacent[3] = {5, 6, 7};		// slots 35, 36, 37 in theatre 1 (EU starts at 30)
	std::vector<LogEntryType> none;
	CHECK(Lean(40, owners, 3, adjacent, none) == GDI);
	owners[35] = NOD;
	owners[36] = NOD;
	CHECK(Lean(40, owners, 3, adjacent, none) == NOD);
	owners[36] = CONTESTED;
	CHECK(Lean(40, owners, 3, adjacent, none) == NOD);		// 35 Nod, 36 front, 37 GDI: tie, 40 even: Nod
	CHECK(Lean(41, owners, 3, adjacent, none) == GDI);		// odd: GDI
	LogEntryType opener;
	opener.Slot = 39;
	opener.Winner = GDI;
	opener.Opened = {40};
	CHECK(Lean(40, owners, 3, adjacent, Push_Log(none, opener)) == GDI);

	// Codes for the state texture.
	CHECK(Code(GDI, NOD) == 1 && Code(NOD, GDI) == 2 && Code(CONTESTED, GDI) == 3 && Code(CONTESTED, NOD) == 4);

	// Counts and the force bar for the shipped opening: GDI 39, NOD 39, FRONT 12.
	int opening[SLOTS] = {};
	for (int x = 0; x < SLOTS; x++) {
		int const local = x % SLICE;
		opening[x] = local < 13 ? GDI : (local < 17 ? CONTESTED : NOD);
	}
	CountsType const all = Counts(opening);
	CHECK(all.Gdi == 39 && all.Nod == 39 && all.Front == 12);
	CountsType const eu = Counts(opening, 1);
	CHECK(eu.Gdi == 13 && eu.Nod == 13 && eu.Front == 4);
	double g = 0, f = 0, n = 0;
	Force_Bar(all, g, f, n);
	CHECK(g > 0.4333 && g < 0.4334 && f > 0.1333 && f < 0.1334 && n == g);

	if (Failures == 0) std::printf("holotour: all checks passed\n");
	return(Failures == 0 ? 0 : 1);
}
