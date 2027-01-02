/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "buildingcover.h"
#include "creatureclip.h"
#include "meshdeploy.h"
#include "meshpose.h"
#include "infantryanim3d.h"
#include "meshbuildup.h"
#include "meshvehicle.h"
#include "shadowground.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace GpuMeshWreck {
struct Pieces;
}

/*
 * Real-time GPU 3D vehicle mesh renderer (bgfx). Render-only sidecars loaded from
 * HD\Vehicles\<NAME>.TSM (or loose <NAME>.TSM). Never modifies simulation state, CRC,
 * saves, or Classic 1999 rendering.
 */

/*
 * A lamp of a building (gpumesh_common.sh Mesh_Lamps). It shines on the model itself, in place of what is painted lit there, so one that
 * is out is dark glass.
 */
struct GpuMeshLamp
{
	int Node = 0;
	int Kind = 0;						// GpuMeshBuilding::BuildingLamp::KindType.
	float At[3] = {};					// On its node, mesh units.
	float Radius = 1.0f;				// Mesh units, below 100.
	float Colour[3] = { 1.0f, 1.0f, 1.0f };
	float Level = 0.0f;					// 0 .. 1.
	float Turn = 0.0f;					// A ring's share that is closed, a beam's share of its round, how full the tank under a glass is; 0 .. 1.
	float Sag = 0.0f;					// How far a glass dome's rim lies below its top.
	float Reach = 0.0f;					// How far it lights the ground, leptons. Not the renderer's concern.
};

/*
 * A neon sign or a lit board on the wall of a building (signsheet.h, shaders/gpumesh_sign.sh): the art of its loop laid on the surface
 * itself. Places in the texture are shares of its size.
 */
struct GpuMeshSign
{
	uint16_t Texture = 0xFFFF;			// bgfx::TextureHandle.
	float Box[4] = {};					// Its corner from the draw point and its size, tactical pixels, the reach of its glow included.
	float Colour[4] = {};				// Where that corner lies for the picture shown and for the next one, among the colours
	float Light[4] = {};				// and among what they give off.
	float Step[4] = {};					// How far a pixel goes in either.
	float Mix = 0.0f;					// Share of the next picture.
	float Scale = 1.0f;					// Texels a pixel of the colours.
	float Level = 0.0f;					// How strongly it shines, 0 .. 1.
	float Mode = -1.0f;					// Its unrest (SignPicture::Unrest), below 0 none. Only the first sign of a building has any.
	float Packed = 0.0f;
	float Seed = 0.0f;
};

enum CliffGeoKind : uint8_t
{
	CLIFF_GEO_GRANITE = 0,		// Temperate gray granite (exact approved TEM baseline).
	CLIFF_GEO_SANDSTONE = 1,	// Desert & Badlands WALL/TERR/COAST/LATT stratified sandstone.
	CLIFF_GEO_PAINTED_BAD = 2,	// Badlands PALE/BAND painted variegated mudstone.
	CLIFF_GEO_VITRIFIED = 3,	// Mutated & CRYST vitrified rock + Tiberium crystal fissures.
	CLIFF_GEO_ALPINE_SNOW = 4,	// Snow alpine dark basalt/gneiss + wind-packed snowdrifts.
	CLIFF_GEO_TAIGA_SHIELD = 5,	// Taiga shield granite/gneiss + arctic lichen + frost.
	CLIFF_GEO_PNW_MOSS = 6,		// PNW Cascade granodiorite/basalt + heavy emerald moss/fern.
	CLIFF_GEO_TKY_KANTO = 7,	// Tokyo BLUFF/GROW: Miura/Kazusa tilted siltstone + pale tephra key-beds + Kanto loam/moss.
	CLIFF_GEO_TKY_OKUTAMA = 8,	// Tokyo WOODS: Okutama/Chichibu folded dark chert/andesite + heavy humid moss.
	CLIFF_GEO_COUNT = 9
};

struct GpuMeshInstance
{
	char Name[64] = {};					// Model stem or building mesh key, e.g. "MMCH" or "B3D_CA0001_GA100_N".
	char Path[96] = {};					// Building .TSM filename under HD\Buildings\ (when IsBuilding).
	char NightPath[96] = {};			// Optional night emission .PNG filename under HD\Buildings\.
	bool IsBuilding = false;
	/*
	 * A road to drive on (bridge3d.h): a point of it is as near as the ground straight under it, as the pictures of a deck are,
	 * and not nearer the higher it lies. Only with IsBuilding. Paved: rain wets it as it wets a road.
	 */
	bool Upright = false;
	bool Paved = false;
	bool PaintedLight = false;			// By night it keeps the contrast of the day, as the pictures of the ground do: theirs is painted in.
	bool RockEdge = false;			// Natural cliff with a band of upper soil in the first rows of the wall atlas.
	uint8_t CliffGeo = 0;				// CliffGeoKind geological biome shader profile (0 = Temperate granite).
	bool IsCliff = false;				// Uses dedicated fs_cliff*.sc shaders (world-space macro variation, full detail normals, rock Mode 11 mirror).
	bool IsRim = false;				// Sculpted natural rear plateau rim (PART_B/BI/BO): brow wrap only, skips dry lower-foot cut.
	float CliffAnchor[3] = {};			// Map-space anchor (cell X, cell Y, elevation level) for continuous world-space shading across 8x8 chunks.
	bool Scenery = false;				// Its picture (GpuMesh_Submit_Tiles) is laid after all others and may find no place, without making theirs coarser.
	/*
	 * The height of the road, mesh units: what stands on it, a girder or a railing, sorts from there on as a machine on the road does,
	 * by where it really is. 0: all of it is as near as the ground under it. Only with Upright.
	 */
	float UprightTo = 0.0f;
	/*
	 * A road that lies low (lowbridge3d.h): mesh units up to which height counts for nothing, so that a point is as near as the ground
	 * its own pixel would show, as the picture of a low bridge is. What drives there keeps the depth of the ground. Only with Upright.
	 */
	float UprightRise = 0.0f;
	bool GroundLit = false;				// Part of the ground: by night as rich in contrast as the art of the ground, which only gets darker. Bridge has it as well.
	bool Bridge = false;				// Water shows it upside down (GpuMesh_Submit_Mirror) and does not look for it in the picture. Only with Upright.
	/*
	 * Another model goes on where it ends, as every piece of a bridge does: there its rim is whole, or the ground would show between them.
	 * Adjoins: all around. Else only from the box Ends on, its lowest and highest x and y in mesh units from the draw point.
	 */
	bool Adjoins = false;
	float Ends[4] = { -1.0e6f, -1.0e6f, 1.0e6f, 1.0e6f };
	float NightWindow = 0.0f;			// Night window emission strength 0..1.
	float FixtureScale = 1.0f;			// Emissive fixture scale (0 disables ABAN* lamps or unpowered fixtures).
	GpuMeshPose::InfantryPoseInput Infantry;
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
	// For one that stays upright where the ground is not level: the faces of it that its shadow can fall on (hullground.h, Lay_Shadow). Read while the instance is added.
	ShadowGround::Face const * Faces = nullptr;
	int FaceCount = 0;
	/*
	 * How high the ground or the road is that its shadow falls on, tactical pixels over level 0. BY_DEPTH: as its depth says, which for a
	 * machine also holds what puts it before or behind the cliffs and pillars beside it. OnModel: that is the road of a model, which has
	 * the shadow from the map of all of them; its own then lies on bare ground alone.
	 */
	static constexpr float BY_DEPTH = -1.0e6f;
	float GroundLevel = BY_DEPTH;
	bool OnModel = false;
	/*
	 * A wreck: every node's place about the draw point instead of a pose, read while the instance is added, and which nodes are left
	 * out. Burnt is the damage look's strength (0 .. 1.4), Gone the share that has dissolved. Nothing under the plane is drawn, nor of a
	 * machine that digs or sinks: Floor's xyz dot (px from the draw point xy, mesh height) + w below 0. ShadowLift: the draw point's height over
	 * the ground.
	 */
	GpuMeshPose::Mat34 const * Parts = nullptr;
	int PartCount = 0;					// How many Parts holds: a model with more nodes is not drawn. 0: as many as the model has.
	unsigned PartsLeftOut = 0;
	unsigned ShadowPartsLeftOut = 0;	// Nodes that are drawn but throw no shadow on models.
	bool GroundShadowOff = false;		// It throws none on the ground either way: something else has laid it there.
	bool Opening = false;				// What a building has below the ground is seen from above, and what stands in there (GpuMesh_Submit_Openings).
	bool Unfinished = false;			// A building that goes up: its parts stand apart and show their insides,
	float OpenShade = 0.0f;				// and the shade baked for the finished one waits, 1 all of it.
	bool Broken = false;				// A building that falls: Parts are the pieces of GpuMesh_Wreck, and what was its inside is dark.
	char const * Wears = nullptr;		// Another model, already loaded, whose textures it wears. Read while the instance is added.
	CreatureClip::Pose const * Body = nullptr;	// The skin of an animal's model as it stands, about its ROOT; read while the instance is added.
	GpuMeshLamp const * Lamps = nullptr;	// Read while the instance is added.
	int LampCount = 0;
	static constexpr int SIGNS_MAX = 4;
	GpuMeshSign Signs[SIGNS_MAX];		// What shines on a building's wall.
	int SignCount = 0;
	float SignClock = 0.0f;				// The seconds of the game,
	float SignNight = 0.0f;				// and how far it is night, for the unrest of them.
	float const * Lights = nullptr;		// How bright each of a building's own lights is, 0 .. 1, GpuMeshFormat::LIGHTS_MAX of them; null: all are fully lit.
	float PartBelts[2] = {};
	float TreeStress = 0.0f;			// Stable leaf loss and discolouration on a Badlands tree.
	float Round = 0.0f;					// Where a living plant is in its round, 0 .. 1 (vs_gpumesh.sc).
	float Burnt = 0.0f;
	float BurntSeed = 0.0f;
	float Gone = 0.0f;
	float LodDither = 0.0f;			// +t keeps IGN < t, -t keeps IGN >= t, zero draws the whole mesh.
	float Floor[4] = {};
	float ShadowLift = 0.0f;
	GpuMeshPose::Stacked Stack;			// A carrier, or what is under it.
	/*
	 * Not a body in the world but a picture laid into it, as a voxel is (meshvehicle.h, Card_Key): a cloaked machine or one that digs.
	 * Share is how much of it shows, Shimmer the scene pass's bending of the picture by its silhouette (cloak.cpp): phase, strength,
	 * edge, sweep; no strength, none.
	 */
	bool Card = false;
	/*
	 * It digs: only what is over its Floor shows and casts a shadow, and the picture is as near as the ground it stands in. The dirt is drawn
	 * after it and lies over all of it, so the picture leaves no depth behind.
	 */
	bool CardDug = false;
	int CardBottom = 0;				// The last row of its voxel's picture, under DrawY (GpuMeshPose::Picture_Last_Row); 0 takes the model's own.
	float Share = 1.0f;
	float Shimmer[4] = {};
	int SelectPlace = 0;				// Set as it is added (gpusprite.h GpuSprite_Set_Select_Outline): the selected unit's place in the order, 0 none,
	float SelectLine[3] = {};			// and the colour of the line round it.
	bool Flies = false;					// A flier or its load: it also covers the lights and the vapour of fliers (GpuMesh_Submit_Air).
	bool RevealOnly = false;			// Tunnel or underground unit: 3D silhouette reveal only (never drawn as a solid world body).
	bool RevealAlways = false;			// Reveal silhouette shows across the full front-facing mesh without world depth-margin clip.
	bool Ghost = false;					// Move-preview / placement ghost overlay (drawn only in reveal/overlay pass, never in world/shadow/mirror).
	bool UndergroundReveal = false;		// Ground-projected underground 3D silhouette (supersedes duplicate SensorOutline when active).
	float RevealZShift = 0.0f;			// Depth-key shift restored during GpuMesh_Submit_Reveal (digging units whose Card ZAdjust was lifted to the hole).
	bool SensorOutline = false;			// Underground sensed-enemy silhouette outline only (never drawn as a solid world body).
	float SensorColor[4] = {};			// House outline colour rgb (0..1) and detection fade (0..1).
	float SensorPulse = 1.0f;			// Calm ~1 Hz pulse weight (0.62..1.00).
};

// How an instance came to stand in the picture: its nodes about the draw point, and its belts.
struct GpuMeshShown
{
	int NodeCount = 0;
	GpuMeshPose::Mat34 Nodes[GpuMeshPose::RIG_NODES_MAX];
	float Belts[2] = {};
};

/*
 * How a model is asked for while one of these lives. AHEAD: before it is needed; one that is drawn goes before it, only so many wait at a time,
 * and it takes no place from a model that was asked for in the last seconds. SPARE: only when the loader has next to nothing to do and there is room to spare,
 * and it does not count as a use of a model that is loaded.
 */
class GpuMeshAsking
{
public:
	enum KindType { NOW, AHEAD, SPARE, PRELOAD_SPARE };
	explicit GpuMeshAsking(KindType kind);
	~GpuMeshAsking();
	GpuMeshAsking(GpuMeshAsking const &) = delete;
	GpuMeshAsking & operator=(GpuMeshAsking const &) = delete;
	// Something asked for AHEAD since the last call was left out because enough was waiting.
	static bool Take_Left_Out(void);
	static bool Has_Spare(void);
private:
	KindType Before;
};

bool GpuMesh_Available(void);
// Main thread only. Unfinished work continues on subsequent frames.
void GpuMesh_Preload_Flush(int budget_ms = 2500);
// Model files loaded since the start of the game.
unsigned GpuMesh_Files_Loaded(void);
// The first query queues a model. Draw the original art until its upload completes.
bool GpuMesh_Has_Model(char const * name);
// Asked for, and it is known by now whether there is a model: one that is still missing then stays so. Loads nothing itself.
bool GpuMesh_Settled(char const * name);
// Building sidecar mesh helpers (HD\Buildings\<rel_path>, optional night emission PNG).
bool GpuMesh_Has_Building(char const * key, char const * rel_path, char const * night_path = nullptr);
// A piece of a bridge, HD\Bridges\<rel_path>.
bool GpuMesh_Has_Bridge(char const * key, char const * rel_path);

bool GpuMesh_Has_Tunnel_Shell(char const * name);
bool GpuMesh_Add_Tunnel_Roof(GpuMeshInstance const & inst, bool east);

// Keeps the whole original body unless its two rock panels can be exchanged together.
bool GpuMesh_Add_Joined_Tunnel(GpuMeshInstance const & mouth, GpuMeshInstance const & sides);
// A part of the walls (cliff3d.h), HD\Terrain\<rel_path>.
bool GpuMesh_Has_Terrain(char const * key, char const * rel_path);
bool GpuMesh_Settled_Key(char const * key);

/*
 * A body put together in the game out of pieces of models (cliff3d.cpp). It has one node and no maps of its own: whoever draws it names the
 * model whose maps it wears (GpuMeshInstance::Wears). What looks away from the viewer is never drawn, so its pieces have to be shells
 * with their corners counter-clockwise.
 */
struct GpuMeshMade
{
	struct Corner
	{
		float Pos[3];
		float Normal[3];
		float Uv[2];
		float Near;				// Of two faces in one place the one with more is drawn: 0 up to 0.018.
	};
	std::vector<Corner> Corners;
	std::vector<uint32_t> Indices;
};
// make is called once on the loader's thread for every time the body has to be made, and must not touch the game.
bool GpuMesh_Has_Made(char const * key, std::function<void (GpuMeshMade &)> const & make);
// The faces of a part of the walls, without its maps. From any thread. data_dir: Data_Directory_Name, asked for by the main thread.
bool GpuMesh_Read_Terrain(char const * rel_path, std::string const & data_dir, GpuMeshMade & out);
// Asked for and not there yet, for two seconds at most. What it stands for is left out of the picture until then, so nothing is seen flat first.
bool GpuMesh_Is_Coming(char const * key);
bool GpuMesh_Node_List(char const * key, int & count, int (&parents)[GpuMeshPose::RIG_NODES_MAX],
	float (&pivots)[GpuMeshPose::RIG_NODES_MAX][3], char const * (&names)[GpuMeshPose::RIG_NODES_MAX]);
bool GpuMesh_Bounds(char const * key, float (&lo)[3], float (&hi)[3]);
// How a building model goes up, from the .TSB beside it; null without one that fits. The nodes above count the ones it has added.
GpuMeshBuildUp::Track const * GpuMesh_Build_Up(char const * key);
// The pieces a building model breaks into (GpuMeshInstance::Broken); null while it is not loaded, or for one that has none.
GpuMeshWreck::Pieces const * GpuMesh_Wreck(char const * key);
// True when this resident building model can produce a wreck on demand.
bool GpuMesh_Can_Wreck(char const * key);
// Requests on-demand cutting and upload of a building model's wreck on the loader's threads; urgent puts it ahead of other loads.
void GpuMesh_Want_Wreck(char const * key, bool urgent = false);
// True on graphics cards with 16 GB or more of video memory budget.
bool GpuMesh_Has_Large_Budget(void);
// Marks the start of a new match's preload; on a theatre change GpuMesh_Preload_Flush frees models and sign sheets not asked for.
void GpuMesh_Begin_Match_Preload(bool theater_changed);
// Frees never-drawn speculative models left over from a previous match (skips WRECK_QUEUED).
void GpuMesh_Clear_Speculative(void);


// Compact 2D solid-hull surface heightfield for repair-arm contact; null when unavailable or unloaded.
GpuMeshPose::RepairArm::SurfaceGrid const * GpuMesh_Surface(char const * name);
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
// Move-preview / placement ghost overlay state (hook for Vehicle3D, Building3D, Infantry3D, Creature3D).
void GpuMesh_Set_Ghost(bool on, float fade, float r, float g, float b);
bool GpuMesh_Ghost_Active(void);
void GpuMesh_Evict_Idle(void);
// How the light throws the shadow of a point, by the hour: screen pixels per unit of its height, right and up (shadowground.h, Light).
void GpuMesh_Shadow_Fall(float & right, float & up);
unsigned GpuMesh_Picture(void);	// Counts the pictures begun.
// Would this picture take another instance? It does up to a number, and in true colour only.
bool GpuMesh_Has_Tiberium(char const * key, char const * rel_path);
bool GpuMesh_Has_Infantry(char const * name);
bool GpuMesh_Infantry_Resident(char const * name);
InfantryAnim3D::ClipSet const * GpuMesh_Infantry_Clips(char const * name);
// An animal's model, HD\Animals\<name>.TSM with its movements in the .TSC beside it. An instance of it is named "ANI_<name>" and has a Body.
bool GpuMesh_Has_Animal(char const * name);
CreatureClip::Set const * GpuMesh_Animal_Clips(char const * name);	// Null until it is loaded. Loads nothing itself.
int GpuMesh_Remaining_Room(void);
bool GpuMesh_Has_Room(void);
bool GpuMesh_Add_Instance(GpuMeshInstance const & inst, GpuMeshShown * shown = nullptr);
// The pose alone, for a model that is not in the picture. False without the model.
bool GpuMesh_Pose(GpuMeshInstance const & inst, GpuMeshShown & shown);
// How low and how high these nodes reach along the ground's upward normal, mesh units over the plane through the draw point.
void GpuMesh_Extent(char const * name, GpuMeshPose::Mat34 const * nodes, unsigned which, float const up[3], float & low, float & high);
// The least y + x / 2 on the screen that their outline has between two columns, tactical pixels about the draw point; 1e9 without any.
float GpuMesh_Bar_Line(char const * name, GpuMeshPose::Mat34 const * nodes, float left, float right);
// Calls each(node, point) with every node's outermost points, in the node's own axes from its joint.
void GpuMesh_Outline(char const * name, std::function<void (int, float const (&)[3])> const & each);
// How much nearer than an upright picture at the draw point their nearest part is, depth keys.
float GpuMesh_Front(char const * name, GpuMeshPose::Mat34 const * nodes, unsigned which);
// Column-binned nearest front profile across screen-X offsets from DrawX (buildingcover.h).
void GpuMesh_Front_Bands(char const * name, GpuMeshPose::Mat34 const * nodes, unsigned which, BuildingCover::BandProfile & out);
bool GpuMesh_Has_Draws(void);
bool GpuMesh_Has_Reveal(void);
void GpuMesh_Submit_Reveal(uint16_t view, uint16_t depth, int tactw, int tacth, bool interface_alpha);
bool GpuMesh_Has_Sensor_Outlines(void);
void GpuMesh_Submit_Sensor_Outlines(uint16_t view, int tactw, int tacth,
	float src_x, float src_y, float zoom_x, float zoom_y,
	int world_x, int world_y, int dst_x, int dst_y, int dst_w, int dst_h,
	bool write_alpha, float brightness = 1.0f, bool set_scissor = true);

/*
 * The pictures of this present's models, made before the object view. Those of the cloaked and digging machines are laid into the world
 * themselves. Every other model has one too with a level above 0: several samples a pixel, or with level 2 several of the texture's pixels
 * where there is memory for them. The world passes read its colours there, for panel lines narrower than a pixel would be rows of dots in them,
 * and how much of each pixel its outline covers. zoom is the camera's. Submit_Tiles also hands the machines' silhouettes to the scene pass
 * (gpupost.h).
 */
void GpuMesh_Set_Terrain_Depth_View(uint16_t view_terrain_depth);
void GpuMesh_Submit_Terrain_Depth(int tactw, int tacth, int world_ss);

void GpuMesh_Set_Shadow_View(uint16_t view_shadow);
// The place of the picture's top left corner on the map, tactical pixels: the shadow map's grid holds on to the map, so that its edges do not crawl when it scrolls.
void GpuMesh_Set_Map_Corner(int x, int y);
void GpuMesh_Submit_Shadow(int tactw, int tacth);

void GpuMesh_Set_Tile_View(uint16_t view_tiles, float zoom, int level);
void GpuMesh_Submit_Tiles(int tactw, int tacth, int world_ss);
// Before the first picture of a match: makes the textures of those pictures at the sizes a zoom comes to, for the renderer to keep (bgfxbackend.cpp, Stock_Zoom_Targets).
void GpuMesh_Stock_Tiles(void);
// The same for the largest of them, which a crowded view of this many screen pixels comes to when the camera is near.
void GpuMesh_Stock_Largest_Tiles(int width, int height);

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
// Before the first of them: where a building has an Opening the ground's depth gives way to what is drawn in it. The ground keeps its colour.
void GpuMesh_Submit_Openings(uint16_t view_objects, int tactw, int tacth);

// The fliers' depth (VIEW_AIR, gpusprite.h GpuSprite_Get_Air_Depth): the prepass of those that fly, alone.
void GpuMesh_Submit_Air(uint16_t view_air, int tactw, int tacth);
// The selected units' models as flat shapes into their mask (gpusprite.h GpuSprite_Set_Select_Outline).
bool GpuMesh_Has_Select(void);
bool GpuMesh_Select_Box(int index, int32_t box[4]);
void GpuMesh_Submit_Select(uint16_t view_select, int tactw, int tacth);

// The bridges as the water under them shows them (gpusprite.h GpuSprite_Get_Mirror_Texture): upside down about their ground, with a depth of their own.
bool GpuMesh_Has_Mirror(int tactw, int tacth);
void GpuMesh_Submit_Mirror(uint16_t view_mirror, int tactw, int tacth);

// Material G-buffer pass (VIEW_MATERIAL): writes world-space normal + lift for fs_worldlight.sc.
void GpuMesh_Submit_Material(uint16_t view_material, int tactw, int tacth);

// Native-resolution camera zoom pass (VIEW_ZOOM): redraws visible 3D vehicles at full screen
// resolution with hardware Z-buffer and 1x world depth occlusion check. moving: the zoom is on its way, one sample a pixel will do.
void GpuMesh_Submit_Zoom(uint16_t view_zoom, uint16_t zoom_color_tex, uint16_t scene_tex,
	uint16_t world_depth_tex, int scene_w, int scene_h, int tact_w, int tact_h,
	float src_x, float src_y, float zoom_x, float zoom_y,
	int world_x, int world_y, int dst_x, int dst_y, int dst_w, int dst_h, bool moving = false);

// Anisotropic filtering mode (aa3d.h AA3D::AnisoMode): controls sampler flags and mip-bias.
void GpuMesh_Set_Aniso_Mode(int mode);

// Perspective FPS view pass (gpufps.cpp): raises per-frame instance cap and submits all gathered 3D meshes with perspective projection.
void GpuMesh_Set_Fps_Mode(bool on);
void GpuMesh_Submit_Fps(uint16_t view_id, float const fps_mesh_u[16], int tactw, int tacth);

// A line in the debug log: the models' pictures on the graphics card, how many models wear them, and what sharing them saves.
void GpuMesh_Log_Pictures(char const * when);

void GpuMesh_Shutdown(void);
