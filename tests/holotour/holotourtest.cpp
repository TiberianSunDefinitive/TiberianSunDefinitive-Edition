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
	CHECK(Decode_Log("x.1,5.3,360.1,1000.1,,3.").empty());
	CHECK(Decode_Log("x.1,5.1").size() == 1);
	CHECK(Decode_Log("4.2.360.5")[0].Opened.size() == 1);

	// Three-digit slots, up to the last of the 12 theatres.
	CHECK(SLOTS == 360 && THEATRES == 12);
	std::vector<LogEntryType> world = Decode_Log("359.2.358.330.331,95.1.96,270.1");
	CHECK(world.size() == 3);
	CHECK(world[0].Slot == 359 && world[0].Winner == NOD && world[0].Opened.size() == 3 && world[0].Opened[1] == 330);
	CHECK(world[1].Slot == 95 && world[1].Opened.size() == 1 && world[1].Opened[0] == 96);
	CHECK(world[2].Slot == 270 && world[2].Winner == GDI);
	CHECK(Encode_Log(world) == "359.2.358.330.331,95.1.96,270.1");

	// The longest log fits LOG_TEXT_MAX exactly.
	std::vector<LogEntryType> longest;
	for (int i = 0; i < LOG_CAP; i++) {
		LogEntryType e;
		e.Slot = 300 + i;
		e.Winner = NOD;
		for (int j = 0; j < LOG_OPENED_MAX; j++) e.Opened.push_back(330 + j);
		longest.push_back(e);
	}
	CHECK((int)Encode_Log(longest).size() == LOG_TEXT_MAX);
	CHECK(Decode_Log(Encode_Log(longest)).size() == (size_t)LOG_CAP);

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

	// A territory of the last theatre leans by its own theatre's neighbours (base 330).
	owners[331] = NOD;
	owners[332] = NOD;
	owners[333] = GDI;
	unsigned char adjacent_oc[3] = {1, 2, 3};
	owners[345] = CONTESTED;
	CHECK(Lean(345, owners, 3, adjacent_oc, none) == NOD);

	// Codes for the state texture.
	CHECK(Code(GDI, NOD) == 1 && Code(NOD, GDI) == 2 && Code(CONTESTED, GDI) == 3 && Code(CONTESTED, NOD) == 4);

	// Hover and front list use the pressing faction, even in the other faction's theme.
	unsigned const gdi_ink = Front_Ink(GDI);
	unsigned const nod_ink = Front_Ink(NOD);
	CHECK(((gdi_ink >> 8) & 255) > (gdi_ink >> 16) && ((gdi_ink >> 8) & 255) > (gdi_ink & 255));
	CHECK((nod_ink & 255) > (nod_ink >> 16) && (nod_ink >> 16) > ((nod_ink >> 8) & 255));
	CHECK(std::string(Front_Label(Lean(40, owners, 3, adjacent, Push_Log(none, opener)))) == "GDI PRESSING");
	CHECK(std::string(Front_Label(Lean(345, owners, 3, adjacent_oc, none))) == "NOD PRESSING");

	// List space follows the inspector and actual reports, never hover.
	CHECK(Front_Rows(false, false, false, 0) == 11);
	CHECK(Front_Rows(false, false, false, 1) == 8);
	CHECK(Front_Rows(false, false, false, LOG_CAP) == 6);
	CHECK(Front_Rows(false, true, false, 0) == 6);
	CHECK(Front_Rows(false, true, true, 0) == 4);
	CHECK(Front_Rows(true, false, false, 0) == 4);

	// Counts and the force bar for the opening of every theatre: GDI 13, NOD 13, FRONT 4 in each.
	int opening[SLOTS] = {};
	for (int x = 0; x < SLOTS; x++) {
		int const local = x % SLICE;
		opening[x] = local < 13 ? GDI : (local < 17 ? CONTESTED : NOD);
	}
	CountsType const all = Counts(opening);
	CHECK(all.Gdi == 13 * THEATRES && all.Nod == 13 * THEATRES && all.Front == 4 * THEATRES);
	CountsType const eu = Counts(opening, 1);
	CHECK(eu.Gdi == 13 && eu.Nod == 13 && eu.Front == 4);
	CountsType const oc = Counts(opening, 11);
	CHECK(oc.Gdi == 13 && oc.Nod == 13 && oc.Front == 4);
	double g = 0, f = 0, n = 0;
	Force_Bar(all, g, f, n);
	CHECK(g > 0.4333 && g < 0.4334 && f > 0.1333 && f < 0.1334 && n == g);

	if (Failures == 0) std::printf("holotour: all checks passed\n");
	return(Failures == 0 ? 0 : 1);
}
