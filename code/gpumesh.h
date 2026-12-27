/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshdeploy.h"
#include "meshpose.h"
#include "meshvehicle.h"

#include <cstdint>

/*
 * Real-time GPU 3D vehicle mesh renderer (bgfx). Render-only sidecars loaded from
 * HD\Vehicles\<NAME>.TSM (or loose <NAME>.TSM). Never modifies simulation state, CRC,
 * saves, or Classic 1999 rendering.
 */

struct GpuMeshInstance
{
	char Name[64] = {};					// Model stem or building mesh key, e.g. "MMCH" or "B3D_CA0001_GA100_N".
	char Path[96] = {};					// Building .TSM filename under HD\Buildings\ (when IsBuilding).
	char NightPath[96] = {};			// Optional night emission .PNG filename under HD\Buildings\.
	bool IsBuilding = false;
	float NightWindow = 0.0f;			// Night window emission strength 0..1.
	float FixtureScale = 1.0f;			// Emissive fixture scale (0 disables ABAN* lamps at night or unpowered fixtures).
	GpuMeshPose::TitanPoseInput Pose;	// Articulated pose inputs for this frame: a two-legged walker's,
	GpuMeshPose::VehiclePoseInput Vehicle;	// a RIG_VEHICLE model's,
	GpuMeshPose::MammothPoseInput Mammoth;	// a RIG_MAMMOTH one's,
	GpuMeshPose::ReaperPoseInput Reaper;	// or a RIG_REAPER one's. The model's own rig says which is read.
	GpuMeshPose::CoreDefender::PoseInput Defender;	// or a RIG_CORE_DEFENDER one's (meshspecial.h).
	bool Deployed = false;				// A machine that has deployed or is about to (GpuMesh_Deploys): Deploy is laid on top of the pose above.
	GpuMeshPose::DeployPoseInput Deploy;
	float DrawX = 0.0f;					// Tactical screen X (1x game pixels).
	float DrawY = 0.0f;					// Tactical screen Y (1x game pixels).
	int ClipX0 = 0, ClipY0 = 0;			// Clip rectangle in tactical pixels.
	int ClipX1 = 0, ClipY1 = 0;
	int ZAdjust = 0;					// Unit's Get_Z_Adjust().
	float SteppedDepthKey = 0.0f;		// Record's stepped ground key (for VoxDepth colour pass).
	float HouseRamp[16][3] = {};		// The sprite drawer's house colours (palette 31 .. 16), darkest first.
	float Light[3] = { 1.0f, 1.0f, 1.0f };	// What the sprite drawer multiplies its art by here: brightness x tint.
	float ShadowDark = 0.5f;			// Share of the light a painted shadow removes this hour.
	float FlameAge = -1.0f;				// The muzzle flames of a rig that has them (gpumuzzle.h): 0 the shot .. 1 gone, below 0 = none.
	float FlameSeed = 0.0f;				// 0 .. 1, another one for every shot.
	bool CastShadow = true;
	float ShadowDrop = 0.0f;			// How far below the draw point the ground is, tactical px (a unit in the air).
	/*
	 * A machine posed by its hull matrix: its shadow falls on the ground plane through this point (tactical pixels), as if it
	 * stood there, whatever its height; Ground is that plane's upward normal in the mesh's world axes.
	 */
	bool GroundShadow = false;
	float ShadowX = 0.0f;
	float ShadowY = 0.0f;
	int ShadowZAdjust = 0;
	float Ground[3] = { 0.0f, 0.0f, 1.0f };
	/*
	 * A wreck: every node's place about the draw point instead of a pose, read while the instance is added, and which nodes are left
	 * out. Burnt is the damage look's strength (0 .. 1.4), Gone the share that has dissolved. Nothing under the plane is drawn:
	 * Floor's xyz dot (px from the draw point xy, mesh height) + w below 0. ShadowLift: the draw point's height over the ground.
	 */
	GpuMeshPose::Mat34 const * Parts = nullptr;
	unsigned PartsLeftOut = 0;
	float PartBelts[2] = {};
	float Burnt = 0.0f;
	float BurntSeed = 0.0f;
	float Gone = 0.0f;
	float Floor[4] = {};
	float ShadowLift = 0.0f;
	GpuMeshPose::Stacked Stack;			// A carrier, or what is under it.
	/*
	 * Not a body in the world but a picture laid into it, as a voxel is (meshvehicle.h, Card_Key): a cloaked machine or one that digs.
	 * Share is how much of it shows, Shimmer the scene pass's bending of the picture by its silhouette (cloak.cpp): phase, strength,
	 * edge, sweep; no strength, none.
	 */
	bool Card = false;
	bool CardDug = false;			// It digs. The dirt is drawn after it and lies over all of it, so the picture leaves no depth behind.
	int CardBottom = 0;				// The last row of its voxel's picture, under DrawY (GpuMeshPose::Picture_Last_Row); 0 takes the model's own.
	float Share = 1.0f;
	float Shimmer[4] = {};
	bool Flies = false;					// A flier or its load: it also covers the lights and the vapour of fliers (GpuMesh_Submit_Air).
};

// How an instance came to stand in the picture: its nodes about the draw point, and its belts.
struct GpuMeshShown
{
	int NodeCount = 0;
	GpuMeshPose::Mat34 Nodes[GpuMeshPose::RIG_NODES_MAX];
	float Belts[2] = {};
};

bool GpuMesh_Available(void);
/*
 * A model's file is read and prepared on a thread of its own at the first question about it, and its textures are handed over one
 * a frame. Until then, and for good where there is no such file, it counts as missing and the caller draws the 1999 art.
 */
bool GpuMesh_Has_Model(char const * name);
// Asked for, and it is known by now whether there is a model: one that is still missing then stays so. Loads nothing itself.
bool GpuMesh_Settled(char const * name);
// Building sidecar mesh helpers (HD\Buildings\<rel_path>, optional night emission PNG).
bool GpuMesh_Has_Building(char const * key, char const * rel_path, char const * night_path = nullptr);
bool GpuMesh_Settled_Key(char const * key);
bool GpuMesh_Node_List(char const * key, int & count, int (&parents)[GpuMeshPose::RIG_NODES_MAX],
	float (&pivots)[GpuMeshPose::RIG_NODES_MAX][3], char const * (&names)[GpuMeshPose::RIG_NODES_MAX]);
bool GpuMesh_Bounds(char const * key, float (&lo)[3], float (&hi)[3]);
// Which walker the model is, by its nodes; RIG_NONE without a model or for one the pose code does not know.
GpuMeshPose::RigKind GpuMesh_Rig(char const * name);
// What the loader measured of a model posed by its hull: a RIG_VEHICLE model's parts and any rig's joints; null for any other.
GpuMeshPose::VehicleParts const * GpuMesh_Vehicle_Parts(char const * name);
float const (*GpuMesh_Pivots(char const * name))[3];
// How the model deploys; null for one that does not, or without the nodes it takes.
GpuMeshPose::DeployRow const * GpuMesh_Deploys(char const * name);
// The index of a model's node by its name, -1 without one; and the nodes that hang on it, itself included, one bit each.
int GpuMesh_Node(char const * name, char const * node);
unsigned GpuMesh_Nodes_Under(char const * name, int node);
// The longest stride the model's legs can plant in a gait style (Stride_Limit), mesh units; 0 without a model.
float GpuMesh_Stride_Limit(char const * name, int gait_style);

// The unit is drawn as a 3D vehicle that shows its own muzzle flames, so nothing else may draw one for its shots.
bool GpuMesh_Has_Flames(char const * name);

void GpuMesh_Begin_Frame(void);
unsigned GpuMesh_Picture(void);	// Counts the pictures begun.
// Would this picture take another instance? It does up to a number, and in true colour only.
bool GpuMesh_Has_Room(void);
bool GpuMesh_Add_Instance(GpuMeshInstance const & inst, GpuMeshShown * shown = nullptr);
// The pose alone, for a model that is not in the picture. False without the model.
bool GpuMesh_Pose(GpuMeshInstance const & inst, GpuMeshShown & shown);
// How low and how high these nodes reach along the ground's upward normal, mesh units over the plane through the draw point.
void GpuMesh_Extent(char const * name, GpuMeshPose::Mat34 const * nodes, unsigned which, float const up[3], float & low, float & high);
// How much nearer than an upright picture at the draw point their nearest part is, depth keys.
float GpuMesh_Front(char const * name, GpuMeshPose::Mat34 const * nodes, unsigned which);
bool GpuMesh_Has_Draws(void);

/*
 * The pictures of this present's cloaked and digging machines, made before the object view that lays them into the world. zoom is the
 * camera's, for as many pixels as the magnified view shows. Submit_Tiles also hands their silhouettes to the scene pass (gpupost.h).
 */
void GpuMesh_Set_Shadow_View(uint16_t view_shadow);
void GpuMesh_Submit_Shadow(int tactw, int tacth);

void GpuMesh_Set_Tile_View(uint16_t view_tiles, float zoom);
void GpuMesh_Submit_Tiles(int tactw, int tacth, int world_ss);

// World pass (VIEW_OBJECTS): shadow, depth-only prepass, and lit colour pass.
/*
 * The meshes take their place among the frame's sprite records, so that what the game draws over a vehicle later (fire, smoke, an explosion,
 * none of which writes a depth) lies over the mesh too: how many there are, how many records were made before each, and
 * the screen box of each with its shadow (tactical px: left, top, right, bottom). Submit_World draws one of them.
 */
int GpuMesh_Draw_Count(void);
int GpuMesh_Draw_Order(int index);
void GpuMesh_Draw_Box(int index, int32_t box[4]);
void GpuMesh_Submit_World(uint16_t view_objects, int index, int tactw, int tacth);

// The fliers' depth (VIEW_AIR, gpusprite.h GpuSprite_Get_Air_Depth): the prepass of those that fly, alone.
void GpuMesh_Submit_Air(uint16_t view_air, int tactw, int tacth);

// Material G-buffer pass (VIEW_MATERIAL): writes world-space normal + lift for fs_worldlight.sc.
void GpuMesh_Submit_Material(uint16_t view_material, int tactw, int tacth);

// Native-resolution camera zoom pass (VIEW_ZOOM): redraws visible 3D vehicles at full screen
// resolution with hardware Z-buffer and 1x world depth occlusion check.
void GpuMesh_Submit_Zoom(uint16_t view_zoom, uint16_t zoom_color_tex, uint16_t scene_tex,
	uint16_t world_depth_tex, int scene_w, int scene_h, int tact_w, int tact_h,
	float src_x, float src_y, float zoom_x, float zoom_y,
	int world_x, int world_y, int dst_x, int dst_y, int dst_w, int dst_h);

void GpuMesh_Shutdown(void);
