/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"
#include "point.h"
#include "rect.h"

#include <cstdint>
#include <memory>

class AircraftClass;
class AnimClass;
class BuildingClass;
class BuildingTypeClass;
class Coord;
class HouseClass;
class InfantryClass;
class ObjectClass;
class ShapeSet;
class TechnoClass;

namespace GpuMeshWreck {
struct Times;
}

namespace HandStairs {
struct Shift;
}

/*
 * Presentation-only real-time GPU 3D building renderer (gpumesh.h, HD\Buildings\buildings.ini).
 * Supports health stages (100/75/50/25), winter variants, night window emission, 3D garrison
 * soldier overlays, 3D rubble meshes, 3D upgrade plugs, and articulated node animations.
 * Never alters simulation state, CRC, saves, or Classic F11 rendering.
 */
namespace Building3D
{
	// A repair hut stands this much farther back than its cell, in depth steps, so that a bridge deck it stands behind covers it.
	inline constexpr int HUT_ZADJUST = 4;
	// The hut's picture takes the shared building z-shape, which brings it 39 to 84 steps before its own ground. This puts it back far enough
	// for a deck in front of it, and leaves it before its own ground and before a truss behind it.
	inline constexpr int HUT_PICTURE_ZADJUST = 30;

	bool Enabled(void);
	bool Is_Winter(void);
	// How the file names of the bridge or tunnel models end that stand for a picture: nothing for Temperate's, "_W" in winter, else the
	// theater whose own picture it is. A set without files of that ending stays pictures.
	char const * Bridge_Ending(char const * picture);
	// How bright the lamps on those models are, 0 .. 1.
	float Bridge_Lamps(void);
	bool Single_Node_Model(char const * key);
	// Use the same fortified frame for the pane scan and the body draw.
	bool Garrison_Pane_Art(BuildingClass const & building, ShapeSet const * & shape, int & frame);
	// True if this building is eligible for 3D rendering and has a manifest entry loaded.
	bool Stands_In(BuildingClass const & building);
	// How much of it stands while it is built or sold, at the moment this picture shows, 0 .. 1.
	float Built_Share(BuildingClass const & building);
	// Manifest registration offset in tactical pixels from Render_Coord(); returns false if no 3D entry exists.
	bool Origin_Offset(BuildingClass const & building, float & out_ox, float & out_oy);
	// The line the model just drawn leaves free over it between two columns: the least y + x / 2 of its outline there, tactical pixels
	// from Render_Coord(). A structure's health bar falls half a pixel to every pixel leftwards. False without a model under it.
	bool Bar_Line(BuildingClass const & building, float left, float right, float & line);
	bool Has_Custom_Lights(BuildingClass const & building);
	bool Factory_Producing_State(BuildingClass const & building, float & out_progress, bool & out_primary);
	void Silo_Levels(BuildingClass const & owner, float & fill, float & blue);
	void Silo_Empty(BuildingClass const & owner);
	// True if Draw_It should skip 2D body/rubble drawing and hand over to Draw_Extras -> Draw.
	bool Takes_Over(BuildingClass const & building);
	// Adds the building (plus optional garrison overlay and upgrade plugs) to the frame.
	bool Draw(BuildingClass const & building, Point2D const & xy, Rect const & clip);
	// Renders a remembered building under Fog of War without a live BuildingClass instance.
	bool Draw_Fogged(BuildingTypeClass const & type, HouseClass const * house, Coord const & position, int frame, Point2D const & xy, Rect const & clip);
	// Records a 2D building body drawn via GpuSprite so fires/explosions on it also get front cover.
	void Note_2D_Cover(BuildingClass const & building, int body_key, int zox, int zoy,
		Rect const & frame_rect, Point2D const & draw_point, int shape_w, int shape_h, ShapeSet const * zshape);
	void Note_2D_Box_Cover(BuildingClass const & building, float min_key);
	// Records an active collapsing structure so attacks and blasts on it also clear its sinking panels.
	void Note_Collapse_Cover(int cell_x, int cell_y, int w, int h, int base_z, float min_key);
	// Depth pull (z-buffer units) so an explosion, fire, or flame stream on a building clears its near face.
	int Cover(Coord const & place, ObjectClass const * host = nullptr, float reach_x = 36.0f);
	// Adds 3D-node-anchored dynamic lights (GPU_LIGHT_WORLD) and effects (GPU_FX_WORLD + heat shimmer).
	void Add_Lights(void);
	void Draw_Effects(void);
	// Suppresses 2D building animations whose mechanisms are modeled in 3D.
	bool Is_Radar_Dish(AnimClass const & anim);
	void Note_Turret_Sprite(AnimClass const & anim);
	bool Hides_Building_Anim(AnimClass const & anim, BuildingClass const & owner);
	// Whether it is a neon sign or a lit board that the wall of the building's model shows itself, so that its picture is not drawn over it.
	bool Shows_Sign(AnimClass const & anim, BuildingClass const & owner);
	bool Hides_Bib(BuildingClass const & building);
	bool Hides_Door(BuildingClass const & building);
	bool Hides_Voxel_Turret(BuildingClass const & building);
	// Whether the model that stands there is a Hand of Nod with stairs that go down into the ground (handstairs.h).
	bool Has_Stairs(BuildingClass const & building);
	// Whether the model that stands there, and is in view, has a part of this name.
	bool Has_Part(BuildingClass const & building, char const * name);
	// Records an infantryman leaving a 3D GDI barracks through its front doorway (presentation only).
	void Note_Barracks_Exit(BuildingClass const & barracks, TechnoClass const & soldier);
	// Rising emergence shift for a soldier leaving a 3D GDI barracks; false when drawn at his own place.
	bool Barracks_Exit_Leaves(InfantryClass const & soldier, HandStairs::Shift & shift, float & appears);
	// The tech flag as a model: flown by the building's own body, or a pole of its own with its foot at `foot`. False where the picture of
	// the flag is to be drawn. on_body: it stands on the building and not on the ground.
	bool Draw_Tech_Flag(BuildingClass const & building, Point2D const & foot, Rect const & clip, int scheme, bool on_body);
	// A destroyed building as it was last drawn, with its upgrades, for the time it falls (collapsefx.cpp, meshwreck.h). Null for one that
	// was a picture. mode: CollapseMath::Mode. Not saved.
	struct WreckModel;
	std::shared_ptr<WreckModel const> Take_Wreck(BuildingClass const & building, int mode, GpuMeshWreck::Times const & times, uint32_t seed);
	// Adds it to the frame, so many seconds after its death; at: its Render_Coord. False while no 3D buildings are drawn.
	// near_key: the depth key of its nearest part as long as it stood.
	bool Draw_Wreck(WreckModel const & wreck, Coord const & at, float seconds, float & near_key);
	bool Aircraft_Elevator_Drop(AircraftClass const & air, float & out_drop_mesh);
	// The model of a helipad under an aircraft that stands on it, lands or takes off: the way from its landing place to the middle of the
	// pad and the height of the deck, mesh units, and how much of it holds for the aircraft now (0 to 1). at: where it is drawn.
	bool Pad_Under(AircraftClass const & air, Coord const & at, float & out_x, float & out_y, float & out_deck, float & out_share);
	void Preload_Scenario(void);
	void Preload(void);
	void Clear(void);
}

// The colour scheme a tech structure flies: gold while no player holds it, then its owner's; -1 if it flies no tech flag. In building.cpp.
int Tech_Flag_Scheme(BuildingClass const & building);
