/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class BuildingClass;
class Cell;
class HouseClass;
class TechnoClass;

/// <summary>
/// Walls that block the sight of ground units, and the sensor array that voids the block
/// (Definitive rules: [General] WallsBlockSight, SensorArrayReveal, SensorArrayAccuracy). The
/// tests read only the overlay walls, the cells' sensor bits and the houses' alliances, so they
/// agree on every machine.
/// </summary>
namespace WallSight
{
	/// Is this looker's sight stopped by walls: a vehicle or soldier on the ground whose type lacks
	/// SeesOverWalls=yes, while WallsBlockSight is on?
	bool Applies(TechnoClass const * looker);

	/// Is there a wall section within the square of this radius around the cell? A sight pass with
	/// no wall in reach skips the per-cell line tests.
	bool Any_Wall_Near(Cell const & center, int radius);

	/// Does a wall section stand between the two cells (both ends excluded), with the target cell
	/// outside every sensor array of the house and its allies? Two wall sections touching only at
	/// their corners close the diagonal between them. Sections the house or an ally owns (the
	/// cell's Owner) do not block.
	bool Blocked(Cell const & from, Cell const & to, HouseClass const * house);

	/// Is the cell inside the range of a powered sensor array of the house or one of its allies?
	bool Sensor_Covers(Cell const & cell, HouseClass const * house);

	/// Scales an aim error for a shot fired by this object: cut by SensorArrayAccuracy percent
	/// inside a friendly sensor array's range, unchanged elsewhere.
	int Sensor_Aim(TechnoClass const * firer, int error);

	/// Reveals the ground within a powered sensor array's range to the local player when that
	/// player owns it (or shares its sight through an alliance), under SensorArrayReveal.
	void Reveal_Sensor_Range(BuildingClass const * array);

	/// Does the Bresenham line between the two cells cross a non-allied wall section?
	bool Line_Crosses_Enemy_Wall(Cell const & from, Cell const & to, HouseClass const * house);

	/// Synchronizes a single cell's wall presence in the 16x16 wall-chunk counter.
	void Sync_Cell(Cell const & cell);

	/// Marks the 16x16 wall-chunk counter dirty for clean rebuild on next sight query.
	void Reset(void);
}
