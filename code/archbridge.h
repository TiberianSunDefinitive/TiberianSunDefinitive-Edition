/*
 * The arches below the elevated road bridges (archlayout.h): which bridges have them, and their drawing. Nothing here reaches
 * the simulation, a save or a checksum.
 */

#ifndef ARCHBRIDGE_H
#define ARCHBRIDGE_H

#include "archlayout.h"
#include "cell.h"

namespace ArchBridge {

	/// Finds the bridges that get arches and reads their pictures. At the end of a map's load.
	void Read_Map(void);

	/// Does an arch hang below this deck cell, or did one before the deck fell?
	bool Is_Arch(Cell const & cell);

	/// Draws the slice below a standing deck cell, or what is left of it below a fallen one.
	void Draw(CellClass & cell, Point2D const & xpoint, Rect const & cliprect);

	/// The screen rectangle around a cell that its slice may draw into, from the middle of its ground.
	Rect Render_Rect(Point2D const & middle);
}

#endif
