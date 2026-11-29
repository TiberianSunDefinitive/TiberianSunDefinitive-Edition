/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "syncprint.h"

#include <cstring>


void SyncFingerprint::Clear(void)
{
	std::memset(this, 0, sizeof(*this));
}


void SyncFingerprint::Add_Heap(char const * name, int count, unsigned int crc)
{
	if (HeapCount >= MAX_HEAPS) {
		return;
	}
	Heap & heap = Heaps[HeapCount++];
	std::strncpy(heap.Name, name, NAME_LENGTH - 1);
	heap.Name[NAME_LENGTH - 1] = '\0';
	heap.Count = count;
	heap.CRC = crc;
}


void SyncFingerprint::Add_House(int credits, int power, int drain, int kills, int losses)
{
	if (HouseCount >= MAX_HOUSES) {
		return;
	}
	House & house = Houses[HouseCount++];
	house.Credits = credits;
	house.Power = power;
	house.Drain = drain;
	house.Kills = kills;
	house.Losses = losses;
}


void SyncFingerprintRing::Record(SyncFingerprint const & print)
{
	// A frame the queue visits twice keeps one entry.
	if (Total > 0 && Prints[(Total - 1) % CAPACITY].Frame == print.Frame) {
		Prints[(Total - 1) % CAPACITY] = print;
		return;
	}
	Prints[Total % CAPACITY] = print;
	Total++;
}


SyncFingerprint const * SyncFingerprintRing::Get(int age) const
{
	if (age < 0 || age >= Count()) {
		return(nullptr);
	}
	return(&Prints[(Total - 1 - age) % CAPACITY]);
}


void SyncFingerprintRing::Write(std::FILE * fp) const
{
	std::fprintf(fp, "\n----- Fingerprint ring (newest first, every 32 frames) -----\n");
	for (int age = 0; age < Count(); age++) {
		SyncFingerprint const & print = *Get(age);
		std::fprintf(fp, "FP frame=%d clock=%lld rng=%d,%d heaps=%d houses=%d ore=%lld strength=%lld,%lld,%lld,%lld\n", print.Frame, print.ClockMs,
			print.RandomIndex1, print.RandomIndex2, print.HeapCount, print.HouseCount, print.TiberiumValue,
			print.Strength[0], print.Strength[1], print.Strength[2], print.Strength[3]);
		for (int heap = 0; heap < print.HeapCount; heap++) {
			std::fprintf(fp, "FPH frame=%d heap=%s count=%d crc=%08x\n", print.Frame, print.Heaps[heap].Name,
				print.Heaps[heap].Count, print.Heaps[heap].CRC);
		}
		for (int house = 0; house < print.HouseCount; house++) {
			SyncFingerprint::House const & row = print.Houses[house];
			std::fprintf(fp, "FPO frame=%d house=%d credits=%d power=%d drain=%d kills=%d losses=%d\n", print.Frame, house,
				row.Credits, row.Power, row.Drain, row.Kills, row.Losses);
		}
	}
}


SyncFingerprintRing & Sync_Fingerprints(void)
{
	static SyncFingerprintRing ring;
	return(ring);
}
