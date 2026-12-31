/*
 * Tokyo has two kinds of railway. Its commuter and freight trains roll on two rails (the overlay JPRAIL), its monorail in a trough
 * with one guide rail (TRACKS01..12). Maps lay both as TRACKS01..12: a track that leads to an elevated line or its tunnels is the
 * monorail's, every other one is drawn as the two rails. Nothing here reaches the simulation, a save or a checksum.
 */

#ifndef GROUNDRAIL_H
#define GROUNDRAIL_H

class CellClass;
class ShapeSet;

namespace GroundRail {

	/// Finds the tracks of the monorail. At the end of a map's load, and after a change to the map.
	void Read_Map(void);

	/// Gives the picture of a ground track that is drawn as two rails. False: the overlay keeps its own.
	bool Look(CellClass const & cell, ShapeSet const * & shape, int & frame);
}

#endif
