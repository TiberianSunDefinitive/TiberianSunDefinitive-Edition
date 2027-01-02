/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rect.h"

#include <cstdint>

class CellClass;

/*
 * Whole fields of Tiberium as instanced models (HD\Tiberium\TIB_<COLOUR>_<NN>{,_LO,_FAR}.TSM), every cell in view at every zoom.
 * Tiberium3D::Draw_Cell hands over a cell a picture; the field then stands among the sprite batches as one item and takes part in
 * the passes of the 3D models (gpumesh.cpp) with its own shaders (vs_tibmodels.sc). Render-only: what a cell shows of its growth is
 * kept here, for the cells in view alone.
 *
 * A colour is drawn this way only when its files hold growth stages (tibmodelsmath.h Count_Stages). Without them, without
 * instancing or without the shaders the cells are drawn as before.
 */
namespace TibModels
{
	int const COLOURS = 3;				// Tiberium3D::Visual_Species.
	int const WORLD_ITEM = 1 << 24;		// The field's number among the frame's 3D models (GpuSpriteWorldItem::Mesh).

	enum AnswerType {
		ANSWER_ABSENT,		// This colour has no models of a field: the old way.
		ANSWER_WAITS,		// They are being loaded.
		ANSWER_TAKEN		// The cell is drawn here.
	};

	enum PassType {
		PASS_SHADOW,		// The painted shadow on the ground, into the world.
		PASS_COLOUR,		// Colour and depth, into the world.
		PASS_MATERIAL,		// The mark for the light pass.
		PASS_ZOOM			// Any of the steps over the magnified battlefield (GpuMesh_Submit_Zoom).
	};

	/// Loads the models of the colours a map has, and waits for them. Forgets what the cells showed.
	void Preload(bool const (&colours)[COLOURS]);
	/// Is this colour drawn as a field, or about to be?
	bool Is_Field(int colour);
	/// Has this picture cells of the colour? Only while its cells are being drawn.
	bool Is_Drawn(int colour);

	/// One cell of this picture. x, y: its middle on the ground, tactical px; z: the depth offset of its draw.
	AnswerType Add(CellClass const & cell, int colour, int x, int y, Rect const & clip, int z);

	void Begin_Picture(void);
	/// After the last cell: those that have just been emptied join, and the instances go to the graphics card. Once a picture.
	void Finish(void);
	bool Has_Draws(void);
	/// How many sprite records were made before the field.
	int Draw_Order(void);
	void Draw_Box(int32_t (&box)[4]);
	/// Around the depth keys of all that is drawn, as GpuMesh_Submit_Zoom counts them.
	void Key_Range(float & low, float & high);

	/// params: u_meshParams as gpumesh.cpp fills them for the pass, for a building that stands at 0, 0; the field sets its own rows.
	/// The caller has bound the pass's textures and u_meshShadow. sampling: the sampler flags of the models' maps.
	void Submit(uint16_t view, PassType pass, float (*params)[4], uint64_t state, uint32_t sampling);

	/// Perspective FPS view pass: submits all gathered Tiberium crystals and 3D veins with perspective projection.
	void Submit_Fps(uint16_t view, float (*params)[4], float const fps_mesh_u[16], uint32_t sampling);

	void Shutdown(void);
}
