/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

struct GpuMeshInstance;
class TerrainTypeClass;

/*
 * Plants, rocks and whatever else a terrain object is, drawn from a cooked mesh. Nothing in the code names one: a type whose model lies
 * below HD\Terrain is a mesh in every state, any other is its picture. PNW\Meshes\TREE01.TSM is the model of a theatre's own art,
 * Meshes\XF1LA.TSM that of art all theatres share. NAME_LO.TSM is the far model, NAME~B.TSM the near one of the picture's second form.
 * The model stands on its cell: its origin is the point of the ground the object is drawn at, whatever offset its picture has.
 */
namespace TreeMesh {

constexpr int ROOM_FOR_OTHERS = 1024;	// So many meshes of a picture stay free for Tiberium, machines, buildings and soldiers.

struct Model
{
	char Key[48] = {};		// What gpumesh.h calls the near model; the far one's has _LO more.
	char Path[64] = {};		// Below HD\Terrain\, without _LO and without the extension.
	bool HasFar = false;
};

// The models of a map's plants and of what those can change into, asked for before the first picture. gpumesh.h loads them.
void Preload_Scenario(void);
// The model of this form of a type's picture in the theatre being played. Looks at the disk once and loads nothing.
bool Find(TerrainTypeClass const & type, int form, Model & model);
void Request(Model const & model);

float Stress(int cx, int cy, bool bank, bool contaminated);
// How it moves is what its picture does by the rules and the theatre (plantmotion.h): Wind bends it aside, Breath makes it wider and taller.
void Wind(TerrainTypeClass const & type, int cx, int cy, float height, float & bend, float & phase);
void Breath(TerrainTypeClass const & type, int cx, int cy, float & wider, float & taller);
// How brightly a plant's crystals and lamps shine now; 1 is as the art has them.
float Glow(TerrainTypeClass const & type, int cx, int cy);
// The colours of the field an infested plant stands by, for the crystals its model's red channel marks. False: it is none, or there is no such colour.
bool Field_Ramp(TerrainTypeClass const & type, int cx, int cy, float (&ramp)[16][3]);
// The instance's Parts can hold one matrix that places the model about the draw point. Its Name is that of the drawn mesh afterwards.
bool Draw(TerrainTypeClass const & type, Model const & model, int cx, int cy, GpuMeshInstance & instance);
// It is being read from the disk: until it is there nothing is drawn in its place.
bool Is_Coming(Model const & model);

} // namespace TreeMesh
