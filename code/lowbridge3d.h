/*
 * The low bridges as models (HD\Bridges\): the stock road of three lanes and the two timber ones of two lanes and one.
 * A family stands in only when every one of its models is loaded; until then, and without them, the pictures are drawn.
 * Nothing here reaches the simulation, a save or a checksum.
 */

#ifndef LOWBRIDGE3D_H
#define LOWBRIDGE3D_H

#include "cell.h"

class LightConvertClass;

namespace LowBridge3D {

	/// Forgets the bridges of the map before. At the end of a map's load.
	void Read_Map(void);

	/// Queues the low bridge model families actually present on the loaded map before GpuMesh_Preload_Flush().
	void Preload_Scenario(void);

	/// Once a picture: settles which families are drawn from models.
	void Update(void);

	/// Is the low bridge on this cell drawn as a model?
	bool Is_Drawn(CellClass const & cell);

	/// What the row of cells this one belongs to covers on the screen; empty for a cell that draws none of it.
	Rect Render_Rect(CellClass const & cell);

	/// The bridge on a cell. One cell of each row draws the whole width; true for the others too, for nothing else is to be drawn there.
	bool Draw(CellClass const & cell, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness);

	/// The piece that stood on a cell before it broke away, gone 0 .. 1 on its way under water.
	void Draw_Sinking(CellClass const & cell, OverlayType before, float gone, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness);

	/// How high whatever is on the bridge is drawn over the ground, by the model's own road or by the pictures' (LowBridge::Visual_Lift_Leptons).
	int Lift_Leptons(CellClass const & cell, int sub_x, int sub_y);
}

#endif
