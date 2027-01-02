/*
 * The mouths of the stock tunnels as models (HD\Bridges\TUN_*, made to the pictures of 1999): road, rail and the two of dirt, which all
 * have the same shell. The four ways a mouth can open are one set and stand in only when every model of it is loaded; until then, and
 * without them, the tiles and the roof animations are drawn. The further tunnels (tunnelset.h) keep their pictures.
 * Nothing here reaches the simulation, a save or a checksum.
 */

#ifndef TUNNEL3D_H
#define TUNNEL3D_H

#include "cell.h"

#include <functional>

struct GpuWorldLight;

namespace Tunnel3D {

	/// Forgets the mouths of the map before. At the end of a map's load.
	void Read_Map(void);

	/// Queues the tunnel mouth model set if the loaded map has any stock tunnel mouths.
	void Preload_Scenario(void);

	/// Once a picture, before the ground is walked: finds the mouths and settles whether they are drawn from models.
	void Update(void);

	bool Has_Separate_Sides(void);

	/// Is this cell part of a mouth that a model stands for? Its raised picture and its roof are then left out. Only reads, for the
	/// workers that walk the ground.
	bool Covers(CellClass const & cell);

	/// Does a model stand for the mouth whose stock roof animation (TUNTOP0<number>, 1..4) is attached at this cell? The animation is
	/// drawn from a cell up to two cells before the mouth, not from one of the mouth's own.
	bool Roof_Covered(Cell const & at, int number);

	/// The row of a mouth next to the hill, including the return beside it: the hill's ground is drawn over it, at this height and
	/// with the tile of the cell from. False for any other cell. Only reads.
	bool Lid(CellClass const & cell, int & height, Cell & from);

	/// The mouths in the view. shows tells whether the ground of a cell is drawn.
	void Draw(Rect const & cliprect, std::function<bool(Cell const &)> const & shows);

	/// Emits client-only night lights and fixture flares for visible lit tunnel mouths.
	/// Render-only; call beside Suspension::Collect_Night_Lights() before Draw_Objects().
	void Collect_Night_Lights(float night, float zpx, void (*add_light)(GpuWorldLight const &, void const *));
}

#endif
