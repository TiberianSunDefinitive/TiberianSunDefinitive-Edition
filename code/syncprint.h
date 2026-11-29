/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdio>

/*
 * A richer fingerprint of the simulation than the per-frame GameCRC, taken every 32 frames: one
 * checksum per object heap, a few figures per house, the random generator cursors and the mode
 * clock. The last 64 are kept and written into the out-of-sync report, where tools/syncdiff
 * compares two reports to name the first frame, heap and house that differ. It is not compared
 * between machines while the game runs.
 */

struct SyncFingerprint {
	static constexpr int MAX_HEAPS = 64;
	static constexpr int MAX_HOUSES = 32;
	static constexpr int NAME_LENGTH = 32;

	struct Heap {
		char Name[NAME_LENGTH];
		int Count;
		unsigned int CRC;
	};

	struct House {
		int Credits;
		int Power;
		int Drain;
		int Kills;
		int Losses;
	};

	int Frame;
	long long ClockMs;
	int RandomIndex1;
	int RandomIndex2;
	long long TiberiumValue;		// Credit value of all ore on the map.
	long long Strength[4];			// Summed health of units, infantry, buildings and aircraft.
	int HeapCount;
	int HouseCount;
	Heap Heaps[MAX_HEAPS];
	House Houses[MAX_HOUSES];

	void Clear(void);
	void Add_Heap(char const * name, int count, unsigned int crc);
	void Add_House(int credits, int power, int drain, int kills, int losses);
};


class SyncFingerprintRing {
public:
	static constexpr int CAPACITY = 64;

	void Reset(void) { Total = 0; }

	/// Stores a fingerprint, replacing the oldest once the ring is full.
	void Record(SyncFingerprint const & print);

	int Count(void) const { return(Total < CAPACITY ? Total : CAPACITY); }

	/// The fingerprint taken age steps ago, 0 being the newest; null when there is none.
	SyncFingerprint const * Get(int age) const;

	/// Writes the ring, newest first, in the line format tools/syncdiff reads.
	void Write(std::FILE * fp) const;

private:
	SyncFingerprint Prints[CAPACITY];
	int Total = 0;
};

/// The ring the running game records into.
SyncFingerprintRing & Sync_Fingerprints(void);
