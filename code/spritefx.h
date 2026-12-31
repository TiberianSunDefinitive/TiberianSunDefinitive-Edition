// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

// Sprite-side shader effects of the GPU world view (docs/gpu_foliage_veins.md):
//   1. foliage moved by wind (terrain objects that are vegetation),
//   2. waterfall falling streaks (the tile animations of the waterfall tile sets),
//   3. veins and the veinhole monster (pulse, sheen, growth, wither, breathing).
//
// Render-only. Each effect tags the sprite records of its own subject while the game draws it
// (GpuSprite_Set_Fx, gpusprite.h); fs_gpusprite.sc changes only those records' pixels. GPU world
// view frames only (GpuSprite_Skip_Cpu: the view off, compare and parity frames never tag).
// Nothing here is saved, synced or read by the simulation, no simulation random number is used
// (variation comes from a hash of map positions) and nothing is read back from the GPU.

#pragma once

#include "_rect.h"
#include "plantmotion.h"

class TerrainTypeClass;
class AnimTypeClass;
class AnimClass;
class CCINIClass;
class CellClass;
class VeinholeMonsterClass;
class UnitClass;
class InfantryClass;
class BuildingClass;
class ObjectClass;
class OverlayTypeClass;
class ShapeSet;
class Cell;
class Point2D;

/*
 * 1. Foliage. A vegetation terrain object's sprite is sheared about its foot: the foot of the
 * trunk (the image's bottom rows) stays on its cell, the canopy moves. Gusts travel across the map
 * in the weather director's wind direction; each tree has its own phase from its map position;
 * storms (ion storm, blizzard, dust, rain) strengthen it. The depth footprint the tree writes is
 * kept (see the doc): colour sways, a pixel that held the tree's depth keeps writing it. The
 * tree's own shadow stays still, but for HD art in a theatre with art of its own (SpriteFx_Shadow_Pull).
 */
struct GpuFoliageLook
{
	static constexpr float SHIFT_PX = 1.10f;			// Canopy shift at REF_H pixels above the foot, at a full gust in the wind direction.
	static constexpr float REF_H = 40.0f;				// Reference height above the foot, pixels.
	static constexpr float FOOT_PX = 6.0f;				// The lowest rows (the trunk's foot) never move.
	static constexpr float BEND_EXP = 1.5f;				// Shift grows with this power of the height above the foot.
	static constexpr float MAX_SHIFT = 4.0f;			// Hard cap on any row's shift, pixels (also the quad margin).
	static constexpr float GUST_WAVELENGTH = 13.0f;		// Cells between gust crests along the wind.
	static constexpr float GUST_SPEED = 3.2f;			// Cells per second the crests travel downwind.
	static constexpr float STORM_GAIN = 1.4f;			// Extra strength at full storm (x (1 + gain)).
	static constexpr float LEAN = 0.30f;				// Share of the lean that is steady (the rest follows the gust).
	static constexpr float FLUTTER = 0.45f;				// Share of the motion that is a per-tree sway round the lean.
	static constexpr float FLUTTER_SPEED = 1.7f;		// Rad / second of that sway (x (1 + 0.7 storm)).
	static constexpr float VARIATION = 0.15f;			// Per-tree strength spread, +/- (a hash of its cell).
	static constexpr float GAME_FPS = 15.0f;	// The game clock's frames per second.
};

/*
 * 2. Waterfalls. The falling water of a waterfall is the tile's attached animation (WA01X..WD04X,
 * identified from the tile-set data). Its pixels get brighter, faster downward-scrolling streaks;
 * a faint halo of the same around its pixels (the sheet between the animation's flecks), foam
 * brightness at the top lip and the foot. Stronger in rain and while the surfaces are wet.
 */
struct GpuWaterfallLook
{
	static constexpr float FALL_SPEED = 28.0f;			// Streak scroll, pixels per second (downward).
	static constexpr float STREAK_PERIOD = 24.0f;		// Pixels between streak bands.
	static constexpr float SPRAY_FPS = 4.5f;		// Spray frames per second (wall clock). The art's Rate=220 is 900 / 220 = 4 ticks a frame, 3.75 per second before game speed.
	static constexpr float SPRAY_OVERLAP = 0.6f;	// Share of a spray frame's pixels also set in the next frame (WA..WD art: 0.35 to 0.73, mostly 0.6).
	static constexpr float STREAK_GAIN = 0.65f;			// Brightness added to the animation's own pixels by a streak (of the pixel).
	static constexpr float BASE = 0.55f;				// Strength in dry weather.
	static constexpr float RAIN_GAIN = 0.60f;			// Added at full rain / wetness (x max(wet, rain)).
	static constexpr float FOAM_TOP = 0.45f;			// Foam brightness over the top rows of the image.
	static constexpr float FOAM_TOP_ROWS = 0.12f;		// Share of the image height it covers.
	static constexpr float FOAM_FOOT = 0.55f;			// Foam brightness over the bottom rows (where it meets the pool).
	static constexpr float FOAM_FOOT_ROWS = 0.16f;
	static constexpr float HALO_RADIUS = 3.0f;			// Pixels round an animation pixel that still streak (soft).
	static constexpr float HALO_GAIN = 0.22f;			// Additive streak brightness there, at most.
	static constexpr float SPECK = 0.30f;				// Share of per-pixel sparkle in the foam.
	static constexpr float NIGHT_DIM = 0.60f;			// The additive light dims by this much at night.
	/*
	 * A true-colour picture of falling water holds foam and streaks of its own: over it goes this share of the foam, in the picture's own hue,
	 * and of the streaks' gain. It lies this many rows nearer than its depth says, so that it is not cut along the coarse depth of the raised
	 * pictures of the tiles beside it.
	 */
	static constexpr float PICTURE_FOAM = 0.33f;
	static constexpr float PICTURE_STREAK = 0.5f;
	static constexpr int PICTURE_NEARER = 12;
};

/*
 * The crystals of a Tiberium field on true-colour pictures at night (fs_gpusprite.sc Fx_Painted_Crystal): they shine, and are spared most of the
 * light the field lays over the ground round them.
 */
struct GpuCrystalLook
{
	static constexpr float SOIL = 0.45f;		// What the soil round a crystal keeps of its brightness at full night.
	static constexpr float RIM = 0.80f;			// How far a pale rim takes the Tiberium's colour.
	static constexpr float SPARED = 0.95f;		// The share of the light pass and of the haze a crystal is spared.
};

/*
 * 3. Veins and the veinhole monster.
 */
struct GpuVeinLook
{
	// Pulse (the vein overlay): a slow wave travelling outward from the veinhole. Since 4l the crest runs along the branch tree
	// (the flow constants below); these two set its wavelength and speed.
	static constexpr float PULSE_CELLS = 7.0f;			// Cells between wave crests (a cell is about 30 screen pixels along a branch).
	static constexpr float PULSE_SPEED = 1.6f;			// Cells per second the crests travel outward.
	static constexpr float PULSE_DEPTH = 0.07f;			// Throb swing (x colour), about +/- 3.5 percent by day.
	static constexpr float THROB_CELLS = 4.0f;			// Cells over which the throb phase noise varies.
	static constexpr float THROB_SPEED = 0.7f;			// Throb rad / second (a period of about 9 s).
	static constexpr float SHEEN = 0.0f;				// Wet sheen highlight strength.
	static constexpr float SHEEN_SPEED = 0.8f;			// Rad / second it drifts.
	static constexpr float SHEEN_NIGHT = 0.80f;			// Extra pulse and sheen at night (x (1 + night x this)).
	// Growth: a cell that appears fades in; a cell whose picture changes cross-fades from the old picture (a fade ghost).
	// Nothing is scaled: a cell drawn smaller than its diamond opens seams to its neighbours, a grid over the patch.
	static constexpr float GROW_SECONDS = 1.2f;			// Game seconds.
	static constexpr float APPEAR_FADE = 0.0f;			// Opacity a new cell starts at.
	// Wither: the patch of a destroyed veinhole.
	static constexpr float WITHER_RAMP = 30.0f;			// Game seconds from the monster's death to the full dead look.
	static constexpr float WITHER_LEVEL = 0.55f;		// Wither level every cell of a dead patch reaches (0 .. 1).
	static constexpr float WITHER_DARKEN = 0.55f;		// Darkening and browning at wither 1.
	static constexpr float GHOST_SECONDS = 1.6f;		// A removed cell darkens and fades over this long.
	// Agitation: a cell whose vein-attack animation is alive (a unit is being hurt there).
	static constexpr float AGIT_SPEED = 2.5f;			// Pulse speed multiplier.
	static constexpr float AGIT_GAIN = 1.8f;			// Pulse depth multiplier.
	static constexpr float AGIT_STEPS = 7.0f;			// Quantisation of the agitation level carried in the record.
	// Flow along the branches (4l): the crest runs from the hole out along each branch of the patch's tree (veintree.h), phase
	// from the path length along the tree, direction from the parent step, strength from the size of the subtree.
	static constexpr bool FLOW_DEFAULT = false;			// Default of the rules key [AudioVisual] VeinFlow= (crest flow and retraction from the tips).
	static constexpr float FLOW_RAD_PER_PX = 0.0299f;	// Crest phase per screen pixel: 2 pi / (PULSE_CELLS x 30 px). The same number is in fs_gpusprite.sc Fx_Colour.
	static constexpr float FLOW_SPEED = PULSE_SPEED * 6.2831853f / PULSE_CELLS;	// Crest rad / second (about 1.44), about twice the noise throb.
	static constexpr float FLOW_GAIN = 2.5f;			// Crest swing at a trunk (x PULSE_DEPTH x (1 - wither)); a tip gets FLOW_TIP of it.
	static constexpr float FLOW_NOISE_KEEP = 0.5f;		// Share of the 4g noise throb left under a full crest (1: all of it, 0: none).
	static constexpr float FLOW_GLOW = 0.03f;			// Warm glow on the crest (x pixel brightness, x strength), none at a tip's lowest strength.
	static constexpr float FLOW_TIP = 0.40f;			// Crest strength of a tip (subtree of one cell), of 1 at a trunk.
	static constexpr float FLOW_TRUNK_CELLS = 64.0f;	// Subtree size that gets full strength; between, strength follows log2 of the size.
	static constexpr int TREE_REBUILD_FRAMES = 8;		// Fewest rendered frames between two rebuilds of the branch trees.
	static constexpr int TREE_CHECK_FRAMES = 60;		// Rendered frames between checks of the monsters for a change nobody drew.
	// Retraction (4l): when a hole dies, the wither of its patch starts at the tips and walks to the hole. The patch's whole
	// WITHER_RAMP is split: this share is the spread of start times (tip first, depth / deepest = 0 starts last), the rest is
	// each cell's own ramp, so the patch is fully withered at the same moment as before.
	static constexpr float RETRACT_SHARE = 0.50f;
	// The veinhole monster's sprite.
	static constexpr float BREATH_AMOUNT = 0.050f;		// Scale swing (1 +/- this).
	static constexpr float BREATH_PERIOD = 6.5f;		// Seconds per breath.
	static constexpr float EXCITE_SPEED = 1.8f;			// Breath speed multiplier at full excitement.
	static constexpr float EXCITE_AMOUNT = 1.6f;		// Breath amount multiplier at full excitement.
	static constexpr float EXCITE_SECONDS = 1.6f;		// Excitement (hit, gas puff) decays over this long.
};

/*
 * 4. The Tiberium Floater (the jellyfish unit): a translucent bladder with a slow inner glow, a gentle
 * bob, hanging tendrils that sway, and a flash of the bladder when it discharges at a target. The
 * sprite is split at 40 percent of its height: above it the bladder, below it the tendrils.
 */
struct GpuFloaterLook
{
	static constexpr float SWAY_PX = 2.0f;				// Tendril sway at the bottom of the image, pixels.
	static constexpr float BOB_PX = 1.0f;				// Whole-body vertical bob, pixels.
	static constexpr float GLOW = 0.30f;				// Inner glow pulse depth (share of the pixel's brightness added).
	static constexpr float CLEAR = 0.20f;				// Bladder opacity lost, at most (its brightest pixels).
	static constexpr float FLASH = 0.85f;				// Bladder brightening at the peak of a discharge.
	// In fs_gpusprite.sc: speeds (rad per second) sway 1.9, bob 1.3, glow pulse 1.1; the glow is 1.9 x deeper at night.
};

/*
 * 5. The Tiberian Fiend (the Doggie infantry type): its green crystal pixels (green well above red and
 * blue; the mask comes from the art's own colours) catch an occasional glint that sweeps across the body
 * every 5 seconds or so on a per-creature phase, glow faintly at night and flare while it fires. Colour
 * only: no pixel moves and the alpha is untouched. The strengths are constants in Fx_Fiend_Colour of
 * fs_gpusprite.sc (glint 0.55, flare 0.35, night glow 0.10), not uniforms.
 */

// True on GPU world view frames (Modern HD) where sprite records are tagged.
// Sets this frame's shared sprite effect inputs (the render clock the damage look reads) if no record has yet.
void SpriteFx_Ensure_Frame(void);
bool SpriteFx_Active(void);

// Ends a tag made by one of the functions below (only if it returned true).
void SpriteFx_Clear(bool tagged);

// 1. Foliage. How the picture of this terrain object type moves (plantmotion.h). What burns sways (rule in the doc) unless the type's rules or the
// [Motion] section of the theatre's control file say something else, which counts for an HD picture only.
PlantMotion::Motion SpriteFx_Motion(TerrainTypeClass const & type);
// Reads that section, when the tiles of a theatre are loaded.
void SpriteFx_Read_Motion(CCINIClass const & ini, char const * theater);
// How far the painted shadow of the thing in this cell stretches away from its foot now, as a share of its length, to go with the thing; frame is
// the picture's.
float SpriteFx_Shadow_Pull(TerrainTypeClass const & type, int cx, int cy, ShapeSet const & shapes, int frame);
// How much of its light the lamp in this cell gives now: 1, or less for a moment where the rules say Flickers=yes (terrainlight.h Flicker).
float SpriteFx_Lamp_Share(TerrainTypeClass const & type, int cx, int cy);
// Tags the records made next as a swaying plant at map cell (cx, cy). Returns false if nothing was tagged.
bool SpriteFx_Tag_Foliage(TerrainTypeClass const & type, int cx, int cy);

// 2. Waterfalls. Is this animation type an attached tile animation of a waterfall tile set?
bool SpriteFx_Anim_Is_Waterfall(AnimTypeClass const & type);
// opacity (0..1) is the share of the records made next in a two-frame spray cross-fade (1: the frame alone); it is
// raised so the two passes together keep the spray's coverage through the fade.
bool SpriteFx_Tag_Waterfall(AnimTypeClass const & type, int cx, int cy, float opacity = 1.0f);
/// How many rows nearer than its depth says falling water of these pictures is drawn (GpuWaterfallLook::PICTURE_NEARER), 0 for 8-bit ones.
int SpriteFx_Waterfall_Nearer(ShapeSet const & shapes);
// The spray frame pair for [first, last) of a waterfall animation's shapes, from the wall clock: the cycle skips
// the art's non-spray frame, wraps with no jump, and blend (0..1) is how far frame_b has taken over from frame_a.
// False if the range has no usable frame.
bool SpriteFx_Waterfall_Frames(ShapeSet const & shapes, int first, int last, int & frame_a, int & frame_b, float & blend);

// 3. Veins and the veinhole monster.
// Tags the records made next as the vein overlay of this cell. point is where the CellClass::Draw_Overlay
// draws it (tactical window pixels), zadjust and brightness the Draw_Shape arguments of that draw (kept
// so a removed cell can be drawn once more while it shrivels). Returns false if nothing was tagged.
bool SpriteFx_Tag_Vein(CellClass const & cell, int point_x, int point_y, int zadjust, int brightness, int ramp, int vein_data = -1);
bool SpriteFx_Tag_Veinhole(VeinholeMonsterClass const & monster);

// The last pose parameters of a drawn patch, shared with its withdrawing copy.
struct SpriteFxVeinPhase
{
	float Extra = 0.0f;		// Additional game seconds accumulated by agitation.
	float Flow = 0.0f;
	float Agitation = 0.0f;
	float Wither = 0.0f;
};

// A vein cell the simulation has just removed, still on screen: drawn once more, withering, for a moment.
struct SpriteFxVeinGhost
{
	int CellX, CellY;
	int Data;			// The overlay data (frame) it last had.
	int PointX, PointY;	// Tactical window pixels now (scroll compensated).
	int ZAdjust, Brightness, Ramp;
	float Progress;		// 0 .. 1 through its end.
	float Wither;		// The old picture of a changed cell: the patch's wither then; a removed cell: -1 (it withers out).
	int Feed;			// The crossing where the model started.
	float Growth;		// The last visible length, including a partly grown tip.
	SpriteFxVeinPhase Phase;
};
// Most fading vein pictures alive and drawn at once: a far zoom over a big patch changing many cells keeps them all.
constexpr int SPRITEFX_VEIN_GHOSTS_MAX = 2048;
// Fills out with this frame's ghosts (call once a frame after the cells are drawn); returns how many.
int SpriteFx_Vein_Ghosts(SpriteFxVeinGhost * out, int max_count);
bool SpriteFx_Tag_Vein_Ghost(SpriteFxVeinGhost const & ghost);
// The direction index (veintree.h DIR_DX, DIR_DY) from vein cell (cx, cy) toward its parent in the branch tree as last built;
// -1 for a hole's cell, an orphan or a cell the tree has not reached.
int SpriteFx_Vein_To_Parent(int cx, int cy);

// 4. The Tiberium Floater. Tags the records made next (the unit's voxel). Returns false if nothing was tagged.
bool SpriteFx_Tag_Floater(UnitClass const & unit);

// 5. The Tiberian Fiend (an InfantryClass whose type is Doggie). Tags the records made next.
bool SpriteFx_Tag_Fiend(InfantryClass const & dog);

// 8. Visceroids (a UnitClass whose type is a small or large visceroid): the body of liquid Tiberium goo (docs/gpu_combat_effects.md
// section 16). Tags the records made next.
bool SpriteFx_Tag_Visceroid(UnitClass const & unit);

// 7. Explosion fireballs (shaderfx.cpp Tag_Explosion_Anim): the art's own brightness and hue lifted while the fireball burns,
// cooling toward smoke. progress 0..1 through the animation, strength 0..1, seed 0..1. Tags the records made next.
bool SpriteFx_Tag_Explosion(float progress, float strength, float seed);
// Ground fire (shaderfx.cpp Tag_Fire_Anim): hot core, deeper edges, per-frame flicker. phase 0..1 through the loop, strength 0..1, seed 0..0.5, reduced = Reduce flashes.
bool SpriteFx_Tag_Fire(float phase, float strength, float seed, bool reduced);

/*
 * 9. Horde Defence: every unit of the horde's house looks Tiberium contaminated. Its colours are
 * pulled toward Tiberium green (keeping the art's light and dark), small crystal facets catch a
 * glint, and a faint glow pulses on a per-unit phase, a little stronger at night. Colour only: no
 * pixel moves, the alpha and the shadow are untouched. Display only; the classic view stays plain.
 */
struct GpuHordeLook
{
	static constexpr float TINT = 0.42f;		// Share of each pixel's colour taken by the green.
	static constexpr float GLOW = 0.16f;		// Pulse brightness added at its peak (x the pixel's brightness).
	// In fs_gpusprite.sc (Fx_Tiberium_Colour): pulse 2.2 rad per second, facets 3 pixels, glow 1.8 x at night.
};

// 9. Horde Defence: tags the records made next (a horde unit's body). Returns false if nothing was tagged.
bool SpriteFx_Tag_Horde(ObjectClass const & object);

// 10. Radar dishes (R9, l22): does this structure animation cross-fade its frames (the GDI and Nod radar dishes, healthy
// and damaged)? False outside the GPU world view's Modern HD look.
bool SpriteFx_Anim_Blends_Frames(AnimTypeClass const & type);
// Tags the records made next (the dish's next frame, drawn over the current one) to show at opacity 0..1. Returns false
// if nothing was tagged.
bool SpriteFx_Tag_Frame_Blend(float opacity);
// Tags the records made next (the dish's current frame, drawn first) to fade out by share 0..1 wherever next_frame of
// shapes does not cover the pixel; with the frame-blend pass laid over it this is an exact cross-fade of the two frames.
// Returns false if nothing was tagged.
bool SpriteFx_Tag_Frame_Fade(float share, ShapeSet const & shapes, int next_frame);

// 6. The GDI Tech Center dome (GATECH): glass that lets a little ground show through, lit from inside at night.
// Tag the records of the body draw (body is the shape drawn, frame its frame) or of the dome animation (its shape).
// Both return false, tagging nothing, for any other building or art.
bool SpriteFx_Tag_Dome(BuildingClass const & b, ShapeSet const * body, int frame);
bool SpriteFx_Tag_Dome_Anim(BuildingClass const & b, ShapeSet const * anim_shape);

/*
 * 11. Tiberium flora (terrain objects: the Firestorm Fona plants, the Tiberium spawners, the mutated trees of
 * tibflora.cpp). The crystal pixels, found by palette index (docs/gpu_foliage_veins.md section 4i), are drawn at
 * full light as Tiberium is, pulse slowly and glow faintly in their own colour at night; the plant throws the
 * field's haze and light from its crystals (tactical.cpp). Art with a frame loop plays it on the render clock;
 * any other plant sways gently while its art stands still.
 */
struct GpuFloraLook
{
	static constexpr float SWAY = 0.55f;			// Share of the foliage sway (GpuFoliageLook) a Tiberium plant takes.
	static constexpr float MATURE_PX = 220.0f;		// Crystal pixels of a fully grown Tiberium cell (TIB01-12, last stage): one cell's haze and light.
	static constexpr int MIN_PX = 16;				// Fewer crystal pixels than this on frame 0: not flora by its art (Fona rule).
	static constexpr float PALE = 0.7f;				// A pale crystal pixel (trunk spot, crystal tip) counts this much of a green one.
	static constexpr float BLUE_POD = 0.10f;		// Share of a pale-tipped plant's pixels on the palette's blue ramp (the blue pods).
	static constexpr float BARK_SHARE = 0.16f;			// A theatre-palette plant with this share of dark bark (ramp 32 to 47) has a trunk: a tree, not a pod.
	static constexpr float BREATH_POD = 0.030f;			// Pod plants: height swell about the foot, +/- this (x 1 +/- 15 percent per plant).
	static constexpr float BREATH_STALK = 0.020f;		// Spore-pod stalks: the same, smaller.
	static constexpr float BREATH_MAX = 0.0637f;		// The largest amplitude the record carries (a byte of 1 / 4000).
	// Also in fs_gpusprite.sc: breath 1.3 rad per second (Fx_Flora_Source); pod swell depth 0.05 on a pod plant's body, 0.12 on a stalk's pod pixels (Fx_Flora_Colour).
	// In fs_gpusprite.sc (Fx_Flora_Colour): pulse 1.2 rad per second rising up the plant, +/- 9 percent (x 1.8 at
	// night); night glow 0.05 + 0.12 x night of the crystal's own colour.
};

struct SpriteFxFlora
{
	int Mask;				// Palette family of the crystal mask: 1 remap ramp (Tiberium scheme), 2 theatre palette, 3 unit palette.
	int Weight;				// Haze and light weight of its crystals, 0 .. 256 (a fully grown Tiberium cell is 256).
	int Species;			// 0 green, 1 blue (the Tiberium field's light colours).
	int OffsetX, OffsetY;	// The crystals' centre from the cell centre's screen point, pixels.
	int Form;				// 0 tree (sways), 1 pod plant (breathes from its foot), 2 stalk with pods (breathes, pods swell), 3 rigid crystal (an art loop: no sway, no breath).
	int LoopFrames;			// Picture frames of an art loop played on the render clock (0: none).
	float LoopFps;
};
// The type's flora description, or null when it is not Tiberium flora (GPU world view frames only; null otherwise).
SpriteFxFlora const * SpriteFx_Flora(TerrainTypeClass const & type);

// What a plant's HD picture gives of light, from its glow plane (plantglow.h).
struct SpriteFxPlantGlow
{
	int Weight;				// As SpriteFxFlora's; 0: the picture does not glow.
	float Mix[3];			// The shares of the three Tiberium colours in its light,
	float HazeMix[3];		// and in its haze.
	int OffsetX, OffsetY;	// The glow's centre from the cell centre's screen point, pixels.
};
// Does this theatre light its plants by their HD pictures (theatertraits.h IsNightLamps)? Its ground cover glows too, which sets no occupation bits.
bool SpriteFx_Plants_By_Picture(void);
// Null where it does not, and for a plant that is shown without an HD picture. The haze is drawn over the finished picture, so it takes the
// colours of the night here (IonStormClass::Render_Bright_Tint).
SpriteFxPlantGlow const * SpriteFx_Plant_Glow(TerrainTypeClass const & type, float const (&night)[3]);
// Tags the records made next (the plant's sprite, not its shadow). idle: the simulation is not playing the art's
// own animation. Returns false if nothing was tagged.
bool SpriteFx_Tag_Flora(TerrainTypeClass const & type, int cx, int cy, bool idle);
// A silo's stored Tiberium (the crystal pixels of its fill animation, unit palette 168 to 175 and the blue ramp): drawn at
// full light with the field's slow pulse and night glow, as Tiberium on the ground is. Tags the records made next;
// returns false if nothing was tagged.
bool SpriteFx_Tag_Silo_Fill(int cx, int cy);
// A Tiberium overlay (a field cell's crystals, growth 0 .. 1): its remap-ramp crystals paler, toward mint (green) or ice
// (blue), with the lightest facets brighter at night (fs_gpusprite.sc Fx_Field_Crystal); colour only. Tags the records
// made next; returns false if nothing was tagged.
bool SpriteFx_Tag_Tiberium_Field(int cx, int cy, float growth);

// The structure (foot, trunk, crown) of one frame of a plant's shape, read from its opaque pixels and cached
// (florastruct.h). False when the frame is too small or sparse to read.
class ShapeSet;
struct FloraStructure;
bool SpriteFx_Flora_Structure(ShapeSet const * shape, int frame, FloraStructure & out);
// The frame to draw for the simulation's frame: an art loop's frame from the render clock, else frame unchanged.
int SpriteFx_Flora_Frame(TerrainTypeClass const & type, int cx, int cy, int frame);

/*
 * 12. Map crates (random crates, mission-placed crates, unit-dropped crates): appear materialize,
 * pre-despawn warning pulse, timeout disappear dissolve ghost, and capture burst ghost.
 */
void SpriteFx_Crate_Appear(Cell const & cell);
void SpriteFx_Crate_Disappear(CellClass const & cell);
void SpriteFx_Crate_Capture(CellClass const & cell, int overlay_type, int overlay_data);
void SpriteFx_Crate_Clear(void);
struct CrateModelLook
{
	bool IsActive = false;
	float Shown = 1.0f;		// The share of the model that has appeared.
	float Light = 1.0f;
	float Rise = 0.0f;		// Pixels it has gone up.
	float Size = 1.0f;
};
bool SpriteFx_Tag_Crate(CellClass const & cell, CrateModelLook * look = nullptr);
bool SpriteFx_Tag_Crate_Shadow(CellClass const & cell);
void SpriteFx_Draw_Crate_Ghosts(void);
/// Draws the model of a crate of that type which is no longer on the cell (cell.cpp). False when its picture is to be drawn.
bool Draw_Crate_Ghost_Mesh(CellClass const & cell, OverlayTypeClass const & type, CrateModelLook const & look, Point2D const & point, Rect const & clip, int depth);

// 13. City screens & neon signage under Ion events or EMP (signinterference.h): GPU static noise / ballast flicker.
// Tells its figures (p1 to p3 of GPU_FX_SIGN_FX); false when nothing disturbs the sign.
bool SpriteFx_Sign_Interference(AnimClass const & anim, BuildingClass const * owner, float & mode, float & packed, float & seed);
