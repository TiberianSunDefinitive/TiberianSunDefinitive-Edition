/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the fingerprint ring that the out-of-sync report writes.

#include "syncprint.h"

#include <cstdio>
#include <cstring>
#include <string>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Fill(SyncFingerprint & print, int frame)
{
	print.Clear();
	print.Frame = frame;
	print.ClockMs = frame * 16LL;
	print.RandomIndex1 = 3;
	print.RandomIndex2 = 9;
	print.TiberiumValue = 777;
	print.Strength[2] = 55;
	print.Add_Heap("Units", 4, 0xABCDu);
	print.Add_House(100, 20, 10, 2, 1);
}

}	// namespace


int main(void)
{
	static SyncFingerprintRing ring;
	static SyncFingerprint print;

	Check(ring.Count() == 0 && ring.Get(0) == nullptr, "an empty ring has no newest entry");

	Fill(print, 0);
	ring.Record(print);
	Fill(print, 32);
	ring.Record(print);
	Check(ring.Count() == 2 && ring.Get(0)->Frame == 32 && ring.Get(1)->Frame == 0, "entries come back newest first");

	Fill(print, 32);
	print.Heaps[0].CRC = 0x1111u;
	ring.Record(print);
	Check(ring.Count() == 2 && ring.Get(0)->Heaps[0].CRC == 0x1111u, "a frame recorded twice keeps one entry");

	for (int frame = 64; frame < 64 + 32 * 100; frame += 32) {
		Fill(print, frame);
		ring.Record(print);
	}
	Check(ring.Count() == SyncFingerprintRing::CAPACITY, "the ring holds at most its capacity");
	Check(ring.Get(0)->Frame == 64 + 32 * 99, "the newest entry survives wrapping");
	Check(ring.Get(SyncFingerprintRing::CAPACITY - 1)->Frame == 64 + 32 * (99 - 63), "the oldest kept entry is capacity steps back");
	Check(ring.Get(SyncFingerprintRing::CAPACITY) == nullptr && ring.Get(-1) == nullptr, "ages outside the ring give nothing");

	ring.Reset();
	Check(ring.Count() == 0, "a reset empties the ring");

	Fill(print, 96);
	for (int index = 0; index < 100; index++) {
		print.Add_Heap("Overflow", 1, 1);
		print.Add_House(1, 1, 1, 1, 1);
	}
	Check(print.HeapCount == SyncFingerprint::MAX_HEAPS && print.HouseCount == SyncFingerprint::MAX_HOUSES,
		"extra heaps and houses are dropped, not overrun");

	Fill(print, 96);
	ring.Record(print);
	std::FILE * file = std::tmpfile();
	if (file != nullptr) {
		ring.Write(file);
		std::rewind(file);
		std::string text;
		char buffer[256];
		while (std::fgets(buffer, sizeof(buffer), file) != nullptr) {
			text += buffer;
		}
		std::fclose(file);
		Check(text.find("FP frame=96 clock=1536 rng=3,9 heaps=1 houses=1 ore=777 strength=0,0,55,0") != std::string::npos, "the report line names frame, clock and cursors");
		Check(text.find("FPH frame=96 heap=Units count=4 crc=0000abcd") != std::string::npos, "a heap line carries its checksum");
		Check(text.find("FPO frame=96 house=0 credits=100 power=20 drain=10 kills=2 losses=1") != std::string::npos, "a house line carries its figures");
	} else {
		Check(false, "a temporary file could be opened");
	}

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
