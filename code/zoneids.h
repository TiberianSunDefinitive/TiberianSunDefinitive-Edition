/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Zone and subzone ids are 32-bit values. Saves older than SaveStamps::Wide_Zones carry them as
 * 16-bit values, and this converts what such a save holds.
 */

namespace ZoneIds {

/// What every movement zone layer holds for zone 0, which stands for ground outside the playfield.
inline constexpr int Void = -1;

/// What a caller has always been told for a cell in that void, and what the old 16-bit layers held.
inline constexpr int Void_Answer = 0xFFFF;

/// The movement zone number a caller sees for what a layer holds.
inline constexpr int Answer(int stored)
{
	return(stored == Void ? Void_Answer : stored);
}

/// One cell's record as an older save holds it: four bytes, the zone id 16 bits wide.
struct NarrowCellRecord {
	unsigned char Passability;
	unsigned char Height;
	unsigned short ZoneID;
};

/// An entry of an older save's movement zone layer, widened. Entry 0 held 0xFFFF for the void.
inline constexpr int Widen_Layer_Entry(unsigned short narrow, int index)
{
	return(index == 0 && narrow == 0xFFFF ? Void : static_cast<int>(narrow));
}

/// Converts the cell records of an older save into the current records.
template<typename Cell>
void Widen_Cell_Records(NarrowCellRecord const * source, Cell * destination, int count)
{
	for (int index = 0; index < count; index++) {
		destination[index].Passability = source[index].Passability;
		destination[index].Height = source[index].Height;
		destination[index].Padding = 0;
		destination[index].ZoneID = static_cast<int>(source[index].ZoneID);
	}
}

/// Converts a movement zone layer of an older save into the current layer.
inline void Widen_Layer(unsigned short const * source, int * destination, int count)
{
	for (int index = 0; index < count; index++) {
		destination[index] = Widen_Layer_Entry(source[index], index);
	}
}

/// Does every zone record of a save hold numbers its tables have, with the rim outside the map?
template<typename Cell>
bool Records_Fit(Cell const * records, int side, int zones, int outside)
{
	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			Cell const & record = records[x + y * side];
			if (record.ZoneID < 0 || record.ZoneID >= zones || record.Passability > outside) {
				return(false);
			}
			if ((x == 0 || y == 0 || x == side - 1 || y == side - 1) && record.Passability != outside) {
				return(false);
			}
		}
	}
	return(true);
}

}
