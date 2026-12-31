// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "point.h"
#include "rect.h"

class CellClass;
class VeinholeMonsterClass;
struct SpriteFxVeinGhost;

namespace Veins3D {

int const PATCHES = 53;		// 48 edge, 3 solid and 2 whole slope patterns. The narrow pieces use the latter on the actual ramp.

struct Motion {
	float Growth = 1.0f;
	float Wither = 0.0f;
	float Flow = 0.0f;		// Phase plus 8 times (direction + 17 times strength), as in the painted effect.
	float Agitation = 0.0f;
	float Extra = 0.0f;
	int Feed = 0;			// N E S W, the edge from which the branch grows or to which it withdraws.
	int Rim = 0;			// 1 .. 9 on the pit's apron, row major.
};

void Preload(bool present);
bool Draw_Hole(VeinholeMonsterClass const & hole, Point2D point, int height);
bool Draw_Cell(CellClass const & cell, Point2D point, Rect const & clip, int z, int brightness, int const (&tint)[3], int ramp, int frame);
bool Draw_Ghost(CellClass const & cell, SpriteFxVeinGhost const & ghost);

struct Knot {
	float X, Y, Up, Radius, Front, Along;
};

struct Braid {
	Knot Cord[4][9];
};

// cell: where the tendril comes out of the ground.
bool Draw_Grip(CellClass const & cell, Braid const & braid, int cords, int segments, float const * seeds, bool foot, float x, float y, float ground, float sec, float alpha);

// The same presentation clocks and branch tree as the pictures, in spritefx.cpp.
bool Read_Motion(CellClass const & cell, int x, int y, int z, int brightness, int ramp, int frame, Motion & motion);
bool Breath(VeinholeMonsterClass const & hole, float & phase, float & excitement);

}

namespace TibModels {

void Preload_Veins(void);
bool Veins_Ready(void);
void Add_Vein(CellClass const & cell, Point2D point, Rect const & clip, int z, int ramp, int frame, Veins3D::Motion const & motion, float const (&light)[3]);

}
