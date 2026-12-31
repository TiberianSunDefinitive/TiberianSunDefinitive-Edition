/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>

struct GpuGlow {
	int X;
	int Y;
	int Radius;
	int Red;
	int Green;
	int Blue;
};

struct GpuHazeSource {
	int AbsX;
	int AbsY;
	int Species;
	int Weight;
	int16_t LiftPx = 0;
};

struct GpuHazeParams {
	bool Active;
	int GridW;
	int GridH;
	int BaseX;
	int BaseY;
	int OriginX;
	int OriginY;
	int Peak;
	float Seconds;		// Game seconds (RenderInterp::Game_Seconds), for the haze drift and slow breathing.
	float Reach;		// How far a cell's glow reaches, as a share of tibglow.h RX and RY.
	float Night;		// Night level 0 (day) .. 1 (full night), for day/night mist balance.
	float WindX;		// Match-constant wind drift axis in screen space (unit: +right, +down).
	float WindY;
	float DepthBias = 0.0f;
};

struct GpuPostRect {
	int X0;
	int Y0;
	int X1;
	int Y1;
};

/*
 * GPU weather layer (ion.cpp builds it, video.cpp places it beside the sidebar). Render-only.
 * Vertices are composite-surface pixels with the fs_weather shape parameters (see
 * shaders/fs_weather.sc): four per quad, in quad order. Layer ALPHA is premultiplied
 * alpha-blended (rain, snow, splashes, sand), layer ADD is additive (spores, glints).
 * Grade is a per-channel multiply of the world drawn before the glows and lights (day-night
 * residual, ion storm, wet ground; 1 = none). The flash brightens dst * (1 + gain) per channel:
 * FlashFar everywhere, rising to FlashNear around (FlashX, FlashY) when FlashRadius > 0.
 */
struct GpuWeatherVertex {
	float X, Y;
	float U, V;
	float K0, K1, K2, K3;
	float R, G, B, A;
};

enum {
	GPU_WEATHER_ALPHA = 0,
	GPU_WEATHER_ADD = 1,
	GPU_WEATHER_LAYERS = 2
};

struct GpuWeatherFrame {
	int ClipX;
	int ClipY;
	int ClipW;
	int ClipH;
	GpuWeatherVertex const * Verts[GPU_WEATHER_LAYERS];
	int QuadCount[GPU_WEATHER_LAYERS];
	float Grade[3];
	float FlashFar;
	float FlashNear;
	float FlashColor[3];
	float FlashX;
	float FlashY;
	float FlashRadius;
};

bool GpuPost_Init(void);
void GpuPost_Shutdown(void);
bool GpuPost_Is_Available(void);
void GpuPost_Set_Enabled(bool enabled);
bool GpuPost_Is_Enabled(void);

void GpuPost_Set_Data(
	int clip_x,
	int clip_y,
	int clip_w,
	int clip_h,
	GpuGlow const * glows,
	int glow_count,
	GpuHazeParams const & haze_params,
	GpuHazeSource const * haze_sources,
	int haze_count);

void GpuPost_Hold(bool hold);
void GpuPost_Set_Brightness(float brightness);
bool GpuPost_Get_Clip_Rect(int * x, int * y, int * w, int * h);

bool GpuPost_Weather_Available(void);
// The soft shroud overlay's program (vs_shroud / fs_shroud, drawn by bgfxbackend.cpp).
bool GpuPost_Get_Shroud_Program(uint16_t * program_idx);
// The camera zoom's world filter program (vs_shroud / fs_wscale, drawn by bgfxbackend.cpp Submit_World_Filter);
// family (worldfilter.h Family) above 0 picks an experimental scaler's program (fs_ws_xbr, fs_ws_xbrz, fs_ws_hqx).
bool GpuPost_Get_World_Scale_Program(uint16_t * program_idx, int family = 0);
// The HQ2x (factor 2) or HQ4x (factor 4) look-up table of fs_ws_hqx.
bool GpuPost_Get_World_Scale_Hqx_Lut(int factor, uint16_t * texture_idx);
// A world filter runs: GpuPost_Submit_Overlay's translucent layer and CPU overlay write their coverage into the scene's alpha.
void GpuPost_Set_Overlay_Coverage(bool on);
// The sharp bilinear present program (vs_shroud / fs_present_sharp, drawn by bgfxbackend.cpp).
bool GpuPost_Get_Present_Sharp_Program(uint16_t * program_idx);
// The line round selected units (vs_shroud / fs_unitoutline, drawn by bgfxbackend.cpp Submit_Unit_Outline).
bool GpuPost_Get_Unit_Outline_Program(uint16_t * program_idx);
// The HDR10 encode program (vs_shroud / fs_present_hdr10, drawn by bgfxbackend.cpp).
bool GpuPost_Get_Present_Hdr10_Program(uint16_t * program_idx);
// Video clip packed NV12 downscale program (vs_shroud / fs_clip_nv12, drawn by bgfxbackend.cpp).
bool GpuPost_Get_Clip_Nv12_Program(uint16_t * program_idx);
// HDR10 output: the CPU overlay drawn by GpuPost_Submit_Overlay writes its coverage into the scene's alpha.
void GpuPost_Set_Interface_Alpha(bool on);
// HDR10 with highlights raised (bgfxbackend.cpp): GpuPost_Submit_Weather holds the lightning flashes back (the storm
// flash and the sky flash quads, which ion.cpp marks with GPU_WEATHER_SKY_FLASH_MARK in the fourth shape parameter
// of a flat quad) and GpuPost_Submit_Flash draws them after the backend has copied the scene, so the HDR10 encode
// knows each pixel's level before the flash. brightness: the world's dimming the flash would have gone under.
constexpr float GPU_WEATHER_SKY_FLASH_MARK = 1.0f;
void GpuPost_Set_Flash_Deferred(bool on);
bool GpuPost_Flash_Pending(void);
void GpuPost_Submit_Flash(uint16_t view_id, float brightness);
void GpuPost_Set_Weather(int offset_x, GpuWeatherFrame const & frame);
bool GpuPost_Get_Weather_Rect(int * x, int * y, int * w, int * h);

// Only called by bgfx renderer translation units. The view must already target the scene
// (frame pixels, top-left origin). Grade: once per present, before the glows. Weather: once
// per present, after the clouds and before the shroud; it also counts the data's freshness down.
void GpuPost_Submit_Grade(uint16_t view_id, GpuPostRect const * pieces, int piece_count);
// What the grade multiplies the world's picture with now, never near 0: something that glows divides its colour by it and keeps its own.
void GpuPost_World_Grade(float (&grade)[3]);
void GpuPost_Submit_Weather(uint16_t view_id, GpuPostRect const * pieces, int piece_count);

/*
 * Weather occlusion in the GPU world view. A weather vertex whose shape kind carries a depth
 * code (kind + GPU_WEATHER_DEPTH_STEP * (z + 1), z in the world pass's z-buffer units, 0 = no
 * test) is drawn only where z < the world depth target, the sprite pass's rule (+0.25, so a tie
 * fails). Set once per present before GpuPost_Submit_Weather by the backend: the world depth
 * texture and where the world target lies in the frame (frame pixels); an invalid index turns
 * the test off (normal play: no world depth, every particle drawn as before).
 */
static constexpr float GPU_WEATHER_DEPTH_STEP = 16.0f;
void GpuPost_Set_Weather_Depth(uint16_t depth_tex_idx, int origin_x, int origin_y, int width, int height);

/*
 * GPU world view, CPU overlay layer (Stage 5 slice 2, dx12_gpu_plan.md section 12). While the
 * view replaces the CPU picture of the tactical view, the CPU composite there holds only the
 * overlay set drawn over a key colour (gpusprite.h GPU_WORLD_OVERLAY_KEY). Writers that would
 * have blended into the picture hand their lines and translucent fills here instead, and the
 * ground glows go into the world target before the sprites. Coordinates are tactical-view
 * pixels (0,0 = the tactical rectangle's top left). Begin clears the lists once per rendered
 * frame; every present draws the current lists. Render-only.
 * Available: the keyed program and the weather and glow programs exist and no shell backdrop
 * dims the battlefield.
 */
bool GpuPost_Overlay_Available(void);
void GpuPost_Begin_Overlay_Frame(void);
// layer is GPU_WEATHER_ALPHA (rgb straight, a opacity) or GPU_WEATHER_ADD (rgb added times a).
// z0, z1 > 0 test each pixel of the line against _RtWorldDepth (world-pass depth units).
void GpuPost_Add_Overlay_Line(float x0, float y0, float x1, float y1, float half_width, float r, float g, float b, float a, int layer, float z0 = 0.0f, float z1 = 0.0f);
void GpuPost_Add_Overlay_Rect(float x0, float y0, float x1, float y1, float r, float g, float b, float a);
void GpuPost_Add_Overlay_Quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, float r, float g, float b, float a);
// A five-pointed star, tip up (fs_weather kind 10), edges faded over one pixel; pad > 0 draws its border.
void GpuPost_Add_Overlay_Star(float cx, float cy, float r_out, float r_in, float pad, float r, float g, float b, float a);
// Pre-shroud tactical-view tint (e.g. Sole Survivor outside-zone fill): drawn in Submit_World_Interface
// before Submit_Shroud_Overlay and clipped to the playable map edge, so soft shroud feathers its border
// and hides unexplored ground without spilling past the map.
void GpuPost_Add_Zone_Rect(float x0, float y0, float x1, float y1, float r, float g, float b, float a);
void GpuPost_Set_Ground_Glows(GpuGlow const * glows, int count);

// Only called by bgfx renderer translation units. Ground glows: into the bound view (the
// sprite view of the world target, tactical pixels). Zone tint: pre-shroud rectangles shifted by
// origin and cut by pieces (frame pixels). Overlay: the primitives moved by origin,
// then the frame texture over rect without its key pixels, cut by the pieces (frame pixels).
// dimmed: a shell backdrop dims the battlefield. The backdrop keeps the key exact
// (ShellScreenClass::Capture_Backdrop), so the match stays exact and black interface fills stay solid.
void GpuPost_Submit_Ground_Glows(uint16_t view_id, int width, int height);
void GpuPost_Submit_Zone_Tint(uint16_t view_id, int origin_x, int origin_y, GpuPostRect const * pieces, int piece_count, float brightness = 1.0f);
void GpuPost_Submit_Overlay(uint16_t view_id, int origin_x, int origin_y, uint16_t frame_tex_idx, int frame_w, int frame_h, int rect_x, int rect_y, int rect_w, int rect_h, unsigned int key565, bool dimmed, GpuPostRect const * pieces, int piece_count);

/*
 * GPU world view effects (dx12_gpu_plan.md section 12, "GPU effects"). The effect writers that
 * blend into the 565 composite on the CPU (CombatFX, ground marks and puffs, the hover ground
 * effect, the depth glow lines) hand the same shapes here on the frames the GPU draws the world
 * (GpuSprite_Skip_Cpu), in tactical-view pixels, at 8 bits per channel. Render-only; collected
 * per rendered frame (cleared by GpuPost_Begin_Overlay_Frame), in call order.
 * Lists:
 *   GROUND: into the world target before the sprites (as the CPU draws them before the objects).
 *   WORLD:  into the world target after the sprites; taken by the weather grade like the world.
 *   LIGHT:  onto the scene after the weather and the glows, under the interface sprite layer; no
 *           grade, cloud, dust or flash reaches it (tracers and exhaust glows).
 * Blends: ALPHA dst + (c - dst) a; SCREEN dst + c a (1 - dst); ADD dst + c a; GAIN dst (1 + c a).
 * z: the CPU depth value the shape is tested at (z-buffer units, test "z < buffer" as the CPU
 * does), converted by GpuPost_Fx_Depth_From_Cpu; GPU_FX_NO_DEPTH draws without a test. Only the
 * GROUND and WORLD lists are tested by the hardware (against the world target's depth); the
 * LIGHT list is tested in its shader against the same depth (the depth-shaded lines).
 */
enum GpuPostFxList {
	GPU_FX_GROUND = 0,
	GPU_FX_WORLD = 1,
	GPU_FX_LIGHT = 2,
	GPU_FX_LISTS = 3
};
enum GpuPostFxBlend {
	GPU_FX_ALPHA = 0,
	GPU_FX_SCREEN = 1,
	GPU_FX_ADD = 2,
	GPU_FX_GAIN = 3
};
static constexpr float GPU_FX_NO_DEPTH = -1.0e9f;

// True on frames whose CPU effect pixels are skipped and should be recorded here instead.
bool GpuPost_Fx_Recording(void);
// Changes once per rendered frame (GpuPost_Begin_Overlay_Frame): lets a writer that may be
// called twice in a frame record once.
unsigned GpuPost_Fx_Serial(void);
// A CPU depth value (DepthBuffer scroll and bounds of this frame) moved into the terrain pass's
// depth domain, as gpusprite.cpp Compute_Depth moves sprite depths.
float GpuPost_Fx_Depth_From_Cpu(int cpu_z);
// Soft ellipse: alpha (1 - d^2)^power. Centre and radii in pixels (pixel centres at +0.5).
void GpuPost_Fx_Ellipse(int list, int blend, float cx, float cy, float rx, float ry, float power, float r, float g, float b, float a, float z = GPU_FX_NO_DEPTH);
// Ring band: (1 - |m - mid| / half)^2 with m = d^2 (on_radius false) or d.
void GpuPost_Fx_Ring(int list, int blend, float cx, float cy, float rx, float ry, float mid, float half, bool on_radius, float r, float g, float b, float a, float z = GPU_FX_NO_DEPTH);
// One pixel ellipse outline through the radii.
void GpuPost_Fx_Outline(int list, int blend, float cx, float cy, float rx, float ry, float r, float g, float b, float a, float z = GPU_FX_NO_DEPTH);
// Anti-aliased line from (x0, y0) to (x1, y1), endpoints included; opacity a0 at the start and a1
// at the end (linear between), depth z0 to z1.
void GpuPost_Fx_Line(int list, int blend, float x0, float y0, float x1, float y1, float half_width, float r, float g, float b, float a0, float a1, float z0 = GPU_FX_NO_DEPTH, float z1 = GPU_FX_NO_DEPTH);
// A light tower's beam (fs_worldfx.sc kind 6): the triangle apex, left, right in view pixels, soft edged,
// brightest at the apex and gone toward the base, with haze drifting on clock (seconds). za, zl, zr are
// the depths of the corners, interpolated across it. a is the opacity at the apex.
void GpuPost_Fx_Cone(int list, int blend, float ax, float ay, float lx, float ly, float rx, float ry, float r, float g, float b, float a, float clock, float za, float zl, float zr);
// A soft cone (kind 7): a vehicle's headlight glow on the ground. As GpuPost_Fx_Cone, but lamp is where the lamp sits
// along it (0 apex .. 1 end): the light rises there, fades out to the sides with no edge and is gone by the end.
void GpuPost_Fx_Soft_Cone(int list, int blend, float ax, float ay, float lx, float ly, float rx, float ry, float r, float g, float b, float a, float lamp, float za, float zl, float zr);
// One whole pixel (x, y) in view pixels, flat colour. In the LIGHT list a depth is tested in the
// shader against the world depth target (the other lists use the hardware test).
void GpuPost_Fx_Pixel(int list, int blend, int x, int y, float r, float g, float b, float a, float z = GPU_FX_NO_DEPTH);
// A run of whole pixels [x0, x1) on row y in view pixels, flat colour (per-pixel CPU blends
// handed over a run of equal colour and opacity at a time: the rotor discs, aircraft.cpp).
void GpuPost_Fx_Span(int list, int blend, int x0, int x1, int y, float r, float g, float b, float a, float z = GPU_FX_NO_DEPTH);
// Arbitrary 4-corner flat-colour quad in view pixels (corners in quad order: triangles 0-1-2, 0-2-3).
void GpuPost_Fx_Quad(GpuPostFxList list, GpuPostFxBlend blend, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, float r, float g, float b, float a, float z = GPU_FX_NO_DEPTH);
// Mitered ground track ribbon quad (fs_worldfx.sc kind 8): four corners with per-corner depth,
// cross-strip u (-1..1 + AA pad), along-strip v (0..1), packed join/snow flags, and per-corner sun across.
void GpuPost_Fx_Ribbon(int list, int blend, float const (&x)[4], float const (&y)[4], float const (&u)[4], float const (&v)[4], float flags, float const (&sun_ac)[4], float const (&z)[4], float r, float g, float b, float a);

/*
 * Effects drawn through the CPU's own 8-bit maps, handed over once as an R8 atlas (rows packed,
 * width x height bytes) by the effect that owns them. Gain: dst * (1 + s / 256) wherever the map
 * byte s is not zero (spot lights), quad (x, y, w, h) in view pixels over atlas texels (u0, v0)...
 * Displace (ion blast, GROUND list only): the pixel is replaced by the world target's terrain at
 * the map's spiral offset, depth tested at z_top (the quad's first row) .. z_bottom (one row
 * past its last), as the CPU's draw_z.
 */
enum {
	GPU_FX_MAP_SPOT = 0,
	GPU_FX_MAP_BLAST = 1,
	GPU_FX_MAPS = 2
};
bool GpuPost_Fx_Has_Map(int map);
void GpuPost_Fx_Set_Map(int map, int width, int height, unsigned char const * pixels);
void GpuPost_Fx_Map_Gain(int list, int map, float x, float y, float w, float h, float u0, float v0);
void GpuPost_Fx_Map_Displace(int map, float x, float y, float w, float h, float u0, float v0, float z_top, float z_bottom);

// After the sprites. Combat effects can read the finished depth before the material pass.
void GpuPost_Submit_World_Fx(uint16_t effects_view);
void GpuPost_Submit_Light_Fx(uint16_t view_id, int origin_x, int origin_y, GpuPostRect const * pieces, int piece_count, float brightness = 1.0f);

/*
 * Effects that read the picture after the sprites (scene list; GPU world view only, recorded on
 * the same frames as the lists above, in tactical-view pixels). They are drawn on the scene right
 * after the world target and before the grade (so graded like the world), from a copy of the
 * world target taken there, and depth tested per pixel against the world depth target as the CPU
 * tested its depth buffer: z in the world pass's domain (GpuPost_Fx_Depth_From_Cpu of the CPU's
 * value), drawn where (z + 0.25) / 65535 < buffer; GPU_FX_NO_DEPTH = no test.
 *   Gain span: one row x0..x1, dst * (1 + rgb) (the laser wave's red gain).
 *   Sonic span: one row of WaveClass::Set_Sonic_Pixel; ax = TacticalRect.X - point.X,
 *     ay = TacticalRect.Y - point.Y, the wave's WaveEC and its direction's column/row step.
 *   Camouflage: StealthEngineClass::Render_Optical_Camouflage over (x, y, w, h) (view pixels);
 *     the unit bounds (bx, by, bw, bh) in composite pixels, as the CPU computes in them.
 * Wave tables: RadiusTable (300 x 300) and SineTable (500), uploaded once.
 */
bool GpuPost_Fx_Scene_Recording(void);
bool GpuPost_Fx_Has_Wave_Tables(void);
void GpuPost_Fx_Set_Wave_Tables(unsigned short const * radius_300x300, short const * sine_500);
void GpuPost_Fx_Scene_Gain_Span(float x0, float x1, float y, float r, float g, float b, float z);
void GpuPost_Fx_Scene_Sonic_Span(float x0, float x1, float y, float ax, float ay, int wave_ec, int col_step, int row_step, float z);
/*
 * Heat shimmer (kind 5, docs/gpu_combat_effects.md): the picture inside the ellipse (view pixels)
 * wavers by at most strength_px (capped at 3), rising at rise radians per second on the given
 * clock (seconds of game time). z as the other scene effects (GPU_FX_NO_DEPTH: no test). air_z: that of a flier's own shimmer,
 * which the fliers' depth covers as well (gpucfx.h GPU_CFX_FLIER).
 */
void GpuPost_Fx_Scene_Heat(float cx, float cy, float rx, float ry, float strength_px, float rise, float clock, float seed, float z, bool ground_slope = false, float air_z = GPU_FX_NO_DEPTH);
bool GpuPost_Fx_Scene_Wants_Air(void);
/*
 * Shock ring (kind 6): a ring on the ground, centre (cx, cy), horizontal radius rx (vertical rx / 2: the
 * 2:1 ground), bends the picture behind it by at most strength_px (capped at 6) across a band of
 * half_width x rx either side of centre x rx. z is the depth at the ring's centre row (the ground's
 * own depth: the quad's depth follows the ground rows over its height); GPU_FX_NO_DEPTH: no test.
 */
void GpuPost_Fx_Scene_Ring(float cx, float cy, float rx, float centre, float half_width, float strength_px, float seed, float z);
/*
 * Standing bend (kind 8): one piece of an upright front, corners (x, y) in view pixels in the order bottom start,
 * bottom end, top end, top start. The picture inside is pushed along (dx, dy) (unit, view axes, per corner so
 * neighbouring pieces join) by at most strength_px (capped at 6), most at a third of the height and nothing at
 * the base or the top. key: the depth key at each corner (0x8000 - row + offset); GPU_FX_NO_DEPTH: no test.
 */
void GpuPost_Fx_Scene_Bend_Quad(float const (&x)[4], float const (&y)[4], float const (&dx)[4], float const (&dy)[4], float strength_px, float seed, float const (&key)[4]);
/*
 * Stealth silhouette refraction (docs/gpu_water_stealth.md section 2). Every look value of it is
 * here; the shader (fs_worldfx_scene.sc kind 3) gets them as uniforms. Strength is cloak.cpp's
 * DistortionStrength (0.035 .. 0.10 in play), so 0.05 bends about 3 pixels.
 */
struct GpuCloakLook
{
	static constexpr float RIPPLE_PX = 60.0f;			// Ripple displacement, pixels per unit strength.
	static constexpr float BEND_PX = 70.0f;				// Bend at the silhouette edge, pixels per unit strength.
	static constexpr float RIPPLE_FREQ = 0.21f;			// Ripple wave number, radians per pixel.
	static constexpr float RIPPLE_SPEED = 2.4f;			// Ripple radians per unit of shimmer phase.
	static constexpr float HIGHLIGHT = 0.20f;			// Edge highlight added at full edge (pale cyan).
	static constexpr float HIGHLIGHT_PER_STRENGTH = 9.0f;	// Edge factor per unit strength (capped at 1).
	static constexpr float BLEND_PER_STRENGTH = 11.0f;	// Share of the bent picture per unit strength.
	static constexpr float BLEND_MAX = 0.9f;
	static constexpr float SWEEP_BAND_PX = 14.0f;		// (De)cloak sweep band half height.
	static constexpr float SWEEP_GLOW = 0.30f;			// Sweep band brightness.
	/*
	 * Buildings (docs/gpu_water_stealth.md section 2.1): one silhouette per building (body,
	 * bib, door, turret, its animations and overlays together). Strength and edge at a full
	 * cloak; both follow the building's own fade (TranslucencyLevel 0..15, smoothed between
	 * game frames). The share of the bent picture is capped lower than for units so a cloaked
	 * structure stays readable.
	 */
	static constexpr float BUILDING_STRENGTH = 0.050f;	// Matches friendly cloaked vehicles (cloak.cpp: 0.050 -> ~3 px ripple, 3.5 px edge bend).
	static constexpr float BUILDING_EDGE = 0.57f;		// Matches friendly cloaked vehicles (Alpha 0.45 + 2 * ChromaticAberration 0.06 = 0.57).
	static constexpr float BUILDING_BLEND_MAX = 0.90f;	// Matches BLEND_MAX so cloaked structures refract identically to cloaked vehicles.
};
static constexpr int GPU_CLOAK_HALO = 3;				// Pixels round the image the bend may reach.
// A building's silhouette is the union of at most this many of its images.
static constexpr int GPU_CLOAK_GROUP_MEMBERS = 16;
// One image of a building's silhouette (gpusprite.cpp bake): image top left in view pixels, its
// place in the 8-bit atlas, and the part of it that was drawn (view pixels, end exclusive).
struct GpuCloakMember
{
	int OX, OY;
	int AX, AY;
	int X0, Y0, X1, Y1;
};
// A whole building's silhouette refraction (scene pass, kind 4): members as above, params as
// GpuPost_Fx_Scene_Cloak (edge 0..1). One submit per building.
void GpuPost_Fx_Scene_Cloak_Group(GpuCloakMember const * members, int count, float phase, float strength, float edge, float sweep);
// One tagged silhouette (gpusprite.cpp bake): quad x0..y1 and image top left ox, oy in view
// pixels; the image at (ax, ay), w x h in the 8-bit sprite atlas (index 0 = empty). Drawn in the
// scene pass with the other scene effects.
void GpuPost_Fx_Scene_Cloak(int x0, int y0, int x1, int y1, int ox, int oy, int ax, int ay, int w, int h, float phase, float strength, float edge, float sweep);
/*
 * The same for 3D vehicles drawn as pictures (gpumesh.cpp Submit_Tiles), which exist only once this present has made them: At and
 * W x H in units of a 1x pixel, in that texture; pixel_share is the share of its side one such unit takes. Replaces the last call's.
 */
struct GpuMeshCloak
{
	GpuCloakMember At;
	int W, H;
	float Params[4];
};
void GpuPost_Set_Mesh_Cloaks(GpuMeshCloak const * cloaks, int count, uint16_t tex_idx, float pixel_share);
void GpuPost_Fx_Scene_Camouflage(float x, float y, float w, float h, float bx, float by, float bw, float bh, float phase, float distortion, float aberration, float sweep);
/*
 * Atmosphere (kind 7, modernization/docs/gpu_lighting.md section 20): one pass over the whole world
 * view, drawn before every other scene effect and applied by every scene effect to what it reads,
 * so effects drawn over it keep it. The colour ramp pushes the darkest tones toward the hour's sky
 * colour and the brightest toward its sun colour (both relative to noon's), weather takes some
 * colour away, fog lays a drifting veil, and an ion storm's interference shifts rows, splits colour
 * and adds static. All zero leaves the picture as it is; nothing is drawn then.
 */
struct GpuAtmosphere
{
	float SkyRel[3] = {1.0f, 1.0f, 1.0f};	// Shadow-side colour, luma 1.
	float ShadowMix = 0.0f;					// Share of it in the darkest tones.
	float SunRel[3] = {1.0f, 1.0f, 1.0f};	// Highlight colour, luma 1.
	float HighMix = 0.0f;					// Share of it in the brightest tones.
	float Desaturate = 0.0f;
	float Fog = 0.0f;						// Veil 0 .. 0.3.
	float Interference = 0.0f;				// 0 none .. 1 a full burst.
	float Clock = 0.0f;						// Seconds.
	float FogRgb[3] = {0.74f, 0.76f, 0.78f};
	float Static = 0.0f;					// Static noise share at a full burst.
	float JitterPx = 0.0f;					// Row shift at a full burst.
	float ChromaPx = 0.0f;					// Colour split at a full burst.
	float Seed = 0.0f;						// Burst seed (the shifted rows change with it).
	float MapX = 0.0f;						// The view's top left on the map, map pixels: fog banks and the aurora are fixed to the ground.
	float MapY = 0.0f;
	float IonStorm = 0.0f;					// Ion storm 0 .. 1, eased (0 none).
	float IonExposure = 1.0f;				// Its exposure gain on the picture (ionaurora.h Exposure_Gain).
	float IonGrade = 0.0f;					// Share of the storm's colour on the scene (0 none) ...
	float IonGradeGreen[3] = {1.0f, 1.0f, 1.0f};	// ... which lies between this, where the storm is greenest ...
	float IonGradeAmber[3] = {1.0f, 1.0f, 1.0f};	// ... and this, where it is most amber: a multiply per channel at full share, each at luma 1 (ionaurora.h Grade).
	float IonGradeLean = 0.5f;				// How far toward the amber end the colour is at the least.
	float IonSplit = 0.0f;					// Share of a theatre's own storm (stormlight.h SplitLook), which parts the picture into lit and shaded tones instead ...
	float IonSplitLight[3] = {1.0f, 1.0f, 1.0f};	// ... with this light, at luma 1, ...
	float IonSplitShade[3] = {1.0f, 1.0f, 1.0f};	// ... this shadow ...
	float IonSplitFrom = 0.10f;				// ... and these brightnesses at which the light begins and is full.
	float IonSplitTo = 0.34f;
	float IonNight = 0.0f;					// How much of the night the storm-free hour is, 0 day .. 1: dimmer ground counts as bright then.
	float IonLightSoften = 0.5f;			// Share of the aurora's colour held back on bright ground.
	float IonNeutral = 0.0f;				// Share of its own colour bright ground gives up to its grey under the aurora at night (ionaurora.h Neutral), times the storm.
	float IonGlow = 0.0f;					// Flash light in the sky 0 .. 1.
	float IonGlowX = 0.0f;					// Its centre in world target pixels.
	float IonGlowY = 0.0f;
	float IonGlowRgb[3] = {0.62f, 0.56f, 1.0f};	// Its colour (ion.h StormPaletteType Flash).
	float IonAuroraGain = 0.0f;				// Aurora light at this storm strength (0 none).
	float IonAuroraClock = 0.0f;			// Its clock, seconds.
	float IonSurge = 0.0f;					// Aurora surge after a strike 0 .. 1 ...
	float IonSurgeX = 0.0f;					// ... around where the bolt landed, world target pixels.
	float IonSurgeY = 0.0f;
	float IonShimmer = 0.0f;				// 1: its fine rays move; 0: they hold still (Reduce flashes).
	float IonDrift[3] = {0.35f, 0.5f, 1.0f};	// Curtain heading (rad), the sky's warmth, activity (ionaurora.h Drift).
	float FogHeightMix = 0.0f;				// 0 = flat fog, 0..1 = thicker in valleys, thinner on ridges.
	float DepthBias = 0.0f;					// World depth calibration bias (matches fs_hdrbloom.sc).
	float ZPixPerLepton = 0.0f;				// Screen pixels per lepton of height.
	float FogHeightSpan = 600.0f;			// Height span (leptons) over which valley fog thins out.
	float MoonLift[3] = {0.0f, 0.0f, 0.0f};	// Moonlight added for each part of brightness the picture has (atmosphere.h MoonLiftLook).
	float RichFog = 0.0f;					// 0 = legacy sRGB fog/grade, 0..1 = linear Beer-Lambert two-tone fog & color-space grading.
	float Vibrance = 0.0f;					// Selective chroma vibrance (-0.25 .. +0.35), protecting Tiberium and faction hues.
	float OliveShift = 0.0f;				// Blue->Yellow midtone olive souring during mire gas / olive charge (0..1).
	float FogHeightLo = 1.30f;				// Valley fog height multiplier.
	float FogHeightHi = 0.45f;				// Ridge fog height floor.
	float FogSunRgb[3] = {0.92f, 0.90f, 0.84f};	// Backlit/sunlit upper fog scatter colour.
	float LutStrength = 0.0f;				// 0 = off, 0..1 = 3D colour-grading LUT blend (colorlut.h).
	float NeonProtect = 0.0f;				// 0..1 = extra fog punch-through & chroma protection for bright neon/emissives.
	float WetContrast = 0.0f;				// 0..1 = subtle wet-asphalt dark-mid contrast depth during rain/wet nights.
};
void GpuPost_Fx_Scene_Atmosphere(GpuAtmosphere const & atmosphere);
// Updates the 256x16 RGBA8 LUT strip (colorlut.h) when cache_key changes. RGB holds the dry
// grade and alpha the dry fraction, so only ground receives wet-asphalt darkening.
void GpuPost_Fx_Scene_Color_Lut(uint8_t const * rgba256x16, int cache_key);
// The Mutated environment's moving light for this frame, in the layout of fs_worldfx_scene.sc u_fxMutant (mutatedlook.h).
// Call after GpuPost_Fx_Scene_Atmosphere; a first value of 0 draws nothing.
constexpr int GPU_MUTANT_VEC4 = 12;
void GpuPost_Fx_Scene_Mutated(float const (&params)[GPU_MUTANT_VEC4 * 4]);
// The ground light of the Temperate and Desert environments (atmosdemo.h Ground_Params), in the layout of
// fs_worldfx_scene.sc u_fxGround, drawn by the normal scene program. Call after GpuPost_Fx_Scene_Atmosphere; zero relief
// and patch shares draw nothing.
constexpr int GPU_GROUND_VEC4 = 4;
void GpuPost_Fx_Scene_Ground(float const (&params)[GPU_GROUND_VEC4 * 4]);
// The playable map's box in frame pixels: the ion storm's aurora light ends there. Off: everywhere.
void GpuPost_Fx_Scene_Map_Clip(bool on, int x0, int y0, int x1, int y1);

// Only called by bgfx renderer translation units: the quarter-res mutant field prepass view,
// the scene target view, the world target's top left in frame pixels, the world depth texture,
// the world pieces. Scene FX reads the current world alpha and material target directly,
// independently of the later haze pass.
void GpuPost_Set_Scene_Source(uint16_t tex_idx, int width = 0, int height = 0);
void GpuPost_Submit_Scene_Fx(uint16_t mutant_view_id, uint16_t view_id, int origin_x, int origin_y, uint16_t depth_tex_idx, GpuPostRect const * pieces, int piece_count);

/*
 * Interface protection on the normal display path (weather_audit.md section 9; the mask is built
 * by video.cpp's interface scopes). The CPU composite holds the interface baked into the
 * battlefield; after every weather operation (grade, clouds, dust, rain, flash) and the glows,
 * this puts the frame texture's own pixel back wherever the R8 mask texture is set, inside the
 * rectangles (frame pixels), cut by the pieces. Only called by bgfx renderer translation units.
 */
bool GpuPost_Ui_Restore_Available(void);
void GpuPost_Submit_Ui_Restore(uint16_t view_id, uint16_t frame_tex_idx, uint16_t mask_tex_idx, int frame_w, int frame_h, GpuPostRect const * rects, int rect_count, GpuPostRect const * pieces, int piece_count);

// The world's G-buffer, world depth target, and the frame's part it covers, for the next GpuPost_Submit; an invalid handle for none.
void GpuPost_Set_Haze_World(uint16_t geom_tex_idx, int x, int y, int w, int h, uint16_t depth_tex_idx = 0xFFFFu, float depth_bias = 0.0f);

// Only called by bgfx renderer translation units.
void GpuPost_Submit(
	uint16_t haze_view_id,
	uint16_t post_view_id,
	uint16_t scene_fb_idx,
	int frame_w,
	int frame_h,
	GpuPostRect const * pieces,
	int piece_count);

// 3D Anti-Aliasing & FidelityFX CAS world pass (aa3d.h, shaders/fs_aa_fxaa.sc,
// shaders/fs_aa_smaa_edge.sc, shaders/fs_aa_smaa_blend.sc).
// Runs on the finished 3D world target strictly before 2D HUD composition, honoring
// the target's alpha mask (alpha >= 0.5/255.0 => UI pixel untouched).
bool GpuPost_AA3D_Available(int aa_mode, int sharpen_3d);
void GpuPost_AA3D_Release_Targets(void);
bool GpuPost_Submit_AA3D(
	uint16_t copy_view_id,
	uint16_t edge_view_id,
	uint16_t resolve_view_id,
	uint16_t copy_prog_idx,
	uint16_t target_fb_idx,
	uint16_t target_tex_idx,
	int target_w,
	int target_h,
	int aa_mode,
	int sharpen_3d,
	GpuPostRect const * pieces,
	int piece_count);
