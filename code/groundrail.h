/*
 * Tokyo has two kinds of railway. Its commuter and freight trains roll on two rails (the overlay JPRAIL), its monorail in a trough
 * with one guide rail (TRACKS01..12). Maps lay both as TRACKS01..12: a track connected via edge-masked 3D adjacency to ERAIL* or
 * monorail-only tunnels (RTUNA..C / HRTUNA..C, Sets 215..220) is the monorail's; every other track (including Style D TKTUND/HKTUND
 * JR lines not linked to ERAIL*) is drawn as the two rails.
 *
 * Also provides the shared Build_Map_Graph() helper used by both GroundRail and RailTraffic so both share one exact 3D (Cell, Layer)
 * edge-masked track graph.
 */

#ifndef GROUNDRAIL_H
#define GROUNDRAIL_H

#include "railnetwork.h"

class CellClass;
class ShapeSet;

namespace GroundRail {

	/// Builds the shared 3D (Cell, Layer) edge-masked track graph from the current map.
	void Build_Map_Graph(RailNetwork::Graph3D & out_graph);

	/// Finds the tracks of the monorail. At the end of a map's load, and after a change to the map.
	void Read_Map(void);

	/// Gives the picture of a ground track that is drawn as two rails. False: the overlay keeps its own.
	bool Look(CellClass const & cell, ShapeSet const * & shape, int & frame);
}

#endif
