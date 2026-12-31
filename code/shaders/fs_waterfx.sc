$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "water_common.sh"
#include "viewgrid.sh"

/*
 * Water effects over the shown world (gputerrain.cpp GpuTerrain_Submit_Water_Fx,
 * docs/gpu_water_stealth.md sections 3.6 to 3.8), drawn with vs_glow on the scene target in the
 * presenter's world view, before the weather grade, the soft shroud and the interface layer.
 * Output is premultiplied for the blend (ONE, SRC_ALPHA): dst' = rgb + dst x a, so one pass can
 * darken (a < 1) and add light (rgb) at once.
 *
 * v_texcoord1.x selects the kind:
 *   0  puddles: one quad over the world. Each pixel's ground position comes from the world depth
 *      (as the light pass: depth = 0x8000 - ground row + bias); only pixels at ground height
 *      (occluder map) without an object mark take anything. The crater field (water field alpha)
 *      gives the puddle (Wc_Puddle) and, around it and under scorch marks, a darker wet soil.
 *   1  mist: one quad over the world; three slabs of banks drifting slowly over and near water
 *      (water field blue), at most u_wfMist.y opaque. The occluder map and the world depth give each
 *      pixel's height above its cell, so mist stays under bridge decks and off what stands on them.
 *   2  waterfall mist: one quad per puff of spray at a fall's foot (gputerrain.cpp Water_Mist_Puffs, fallmist.h);
 *      v_texcoord0 = offset in radii, v_texcoord1 y its noise seed, z the ground row of its ground point, w the
 *      pool's height over that row (px), v_color0.rg its radii (px), v_color0.a its opacity. Shaped as a mist bank's wisp
 *      (fs_weather.sc kind 8).
 *   3  reflections: one quad over the water, wet pavement, puddles and ice in view. A pixel of such a
 *      surface shows what stands upright behind it, mirrored about the surface: the depth key gives
 *      every depth-writing pixel its ground row, so a point h rows over ground row r is mirrored at
 *      row r + h. The column above the pixel is searched for the point whose mirror image falls on
 *      it. What writes no depth (infantry, sprite units, aircraft) comes from s_wfMirror, where the
 *      sprite pass drew it upside down about its ground row (gpusprite.cpp). A bridge that is a model stands in there too, and
 *      the search passes it by.
 *   4  bench only ([Benchmark] ReflectDebug): the reflection source mask over the whole view.
 *   5  rocks painted in water tiles: the blocks round them; each rock mirrored about the line where it meets the water.
 *   6  bench only ([Benchmark] ReflectDebug=2): each pixel's lift, coded for reading back from a shot.
 * The mirror rule (kind 3): a point h rows above the water shows h rows above the row where it meets the water, and its image
 * h rows below that row. The depth key gives each point's ground row, so the image of a point at view row q, lifted H rows, on
 * a surface W rows up, falls on row q + 2 (H - W). Where the key does not give the true height, the pass corrects it: a sprite
 * from its foot's ground (Sprite_Foot), a bridge deck from its slab (DECK_SIDE: the side face is upright, the mirror shows the
 * underside), water painted behind a face (a cave's mouth: the face's key, as if it were rock) as the opening it is (Refl_Opening).
 * Everything is scaled by the light buffer (s_wfLight: shroud and fog darkness), so nothing
 * shows under shroud, and sheens by the lit brightness of the picture under them.
 */
SAMPLER2D(s_wfDepth, 0);
SAMPLER2D(s_wfColor, 1);
SAMPLER2D(s_wfLight, 2);
SAMPLER2D(s_wfField, 3);
SAMPLER2D(s_wfOcc, 4);
uniform vec4 u_wfView;		// xy the world target's top left in frame pixels, zw its size.
uniform vec4 u_wfProj;		// x TacPixelX, y TacPixelY, z depth bias, w screen pixels per lepton of height.
uniform vec4 u_wfTime;		// x clock (game frames), y wind x, z wind y (ground), w falling rain 0..1.
uniform vec4 u_wfPuddle;	// x wetness (0: off), y threshold, z edge, w centre darkening.
uniform vec4 u_wfPuddle2;	// x sky sheen, y scorch / wet soil darkening, z ring slope, w the share of its reach where a reflection starts to fade.
uniform vec4 u_wfRing;		// x ring cell, y ring radius, z ring rate, w ring density.
uniform vec4 u_wfMist;		// x level x opacity (0: off), y cap, z bank wave number, w drift speed.
uniform vec4 u_wfMist2;		// x night 0..1, y waterfall mist strength (wetness boost), z its outline irregularity, w its churn per game frame.
uniform vec4 u_wfOcc;		// x 1 / (256 x the field's side), y pixels below the view's top over which a reflection fades in, z leptons per unit, w occluder on.
// Reflections (gputerrain.h GpuWaterLook REFLECT_*).
SAMPLER2D(s_wfMirror, 5);	// The mirror copies, premultiplied, one or more pixels per map pixel.
#ifndef WATERFX_BASIC
SAMPLER2D(s_wfMirrorDepth, 9);	// The depth of the bridges among them (Bridge_Copy).
#endif
SAMPLER2D(s_wfGround, 6);	// The ground field's first square: B the ice share, A cracked ice (snow theatre).
// Displaced water as the terrain pass reads it (fs_gputerrain.sc u_waterDisp).
SAMPLER2D(s_wfDisp, 8);
uniform vec4 u_wfDisp;
SAMPLER2D(s_wfGeom, 7);		// The G-buffer: A the material id x 32, B the terrain's depth key low byte (fs_gputerrain.sc).
uniform vec4 u_wfRefl;		// x share on water (0: none), y longest reflection (px), z wave wobble (px per unit of slope), w tolerance (px; negative: nothing from the picture).
uniform vec4 u_wfRefl2;		// x share in a puddle (times wetness; 0: none), y on wet pavement (times wetness), z on ice, w longest reflection on these (px).
uniform vec4 u_wfRefl3;		// x pavement patch wave number, y share kept between the patches, z share kept on cracked ice, w ice blur radius at the foot (px).
uniform vec4 u_wfRefl4;		// x mirror copies drawn (2: bridges too), y ice field bound (snow theatre), z a lit vehicle's mark (world alpha), w share lost to the sea state.
uniform vec4 u_wfRefl5;		// x churn where a reflection starts to fade, y where none is left, z churn the break-up noise adds or takes, w its wave number (per ground px).
uniform vec4 u_wfRefl6;		// x rows below a terrain face's top over which its image fades out (0: none), y shown viewport top in target px, zw unused.
uniform vec4 u_wfWave[4];	// [0] wave A, [1] wave B (water_common.sh), [2] rain, rain roughness, ring slope, ring density, [3] ring cell, radius, rate, extra wave time.

/*
 * A high bridge deck's side face, from the top of its near railing to the foot of its side wall, in leptons (28 rows at the world
 * target's scale, measured on the stock high bridge art). The deck sprite's depth key is level over all of it, top and side alike.
 */
#define DECK_SIDE 243.0
// A level sprite stands this far (leptons) clear of the water at least before it is taken for a deck with a side face and an underside.
#define DECK_CLEAR 280.0
// World alpha (x 255) the terrain pass writes on ice painted on a snow theatre water tile (fs_gputerrain.sc; water is 2, pavement 5).
#define ICE_MARK 4.0

float Occ_Height(vec2 p)
{
	return texture2DLod(s_wfOcc, p * u_wfOcc.xx, 0.0).r * u_wfOcc.z;
}

#ifndef WATERFX_MIST

/*
 * Reflections read the picture through its depth key. Refl_Raw: x the rows the picture at view pixel
 * q stands over the ground plane as its key gives them (the key's ground row less its own row), y
 * the key, z 1 where something is drawn. Refl_Kind: 0 a unit with no depth of its own (a marked
 * pixel that is no lit vehicle) or a bridge that is a model, 1 terrain (the G-buffer says the depth is still the terrain's: a
 * cliff face's key holds its true ground row), 2 a sprite, 3 a bridge head's extra image (terrain whose
 * level parts are the deck's end, so they mirror as a deck does), 4 a rock painted in a water tile, 5 water painted behind a
 * face (G-buffer A's low bits, fs_gputerrain.sc). Refl_Mode, from the kind and the lift
 * gained two rows up: 0 upright terrain (a row per row), 1 an upright sprite (structures, walls,
 * trees, vehicles: the key stands a third of a row nearer per row of height, so 4/3 per row and the
 * height is three quarters of what the key gives over its foot's, Sprite_Foot), 2 a
 * level sprite standing clear of the surface (a bridge deck), 3 level terrain (a plateau's top is seen from below in a mirror,
 * which the picture does not hold: only a bridge head's road over the end of a deck is taken, as the deck), -1 anything else.
 */
vec3 Refl_Raw(vec2 q)
{
	float d = texture2DLod(s_wfDepth, (q + 0.5) / u_wfView.zw, 0.0).r;
	float key = floor(d * 65535.0 + 0.125);
	return vec3(32768.0 + u_wfProj.z - key - q.y, key, (d < 0.9999995) ? 1.0 : 0.0);
}

// A bridge that is a model (gpumesh_common.sh): its image is one of the mirror copies, so it is nothing to the search.
bool Is_Bridge_Mark(float mark)
{
	return mark > 161.5 && mark < 190.5 && fract(mark * 0.5) < 0.25;
}

// The kind the depth key and the G-buffer give view pixel q, whatever is drawn over it without depth (Refl_Kind less its kind 0).
float Refl_Kind_Geom(vec2 q, float key)
{
	vec2 quv = (q + 0.5) / u_wfView.zw;
	vec4 gm = floor(texture2DLod(s_wfGeom, quv, 0.0) * 255.0 + 0.5);
	float mid = floor(gm.a / 32.0);
	float kind = Is_Bridge_Mark(gm.a) ? 0.0 : 2.0;
	if (mid > 0.5 && mid < 1.5 && abs(mod(key, 256.0) - gm.b) < 0.5) {
		float bits = gm.a - 32.0;
		float cliff_probe = step(15.5, bits);
		bits -= 16.0 * cliff_probe;
		float cliff_face = step(7.5, bits);
		bits -= 8.0 * cliff_face;
#ifdef WATERFX_BASIC
		kind = (cliff_probe > 0.5) ? 7.0 : ((cliff_face > 0.5) ? 6.0 : 1.0);
#else
		if (bits > 3.5) {
			kind = 5.0;	// Water painted behind a face (fs_gputerrain.sc shore_hole).
		} else if (cliff_probe > 0.5) {
			kind = 7.0;	// Upper lip of a flat-Z rock cliff diamond (guides search onto kind 6, not mirrored).
		} else if (cliff_face > 0.5) {
			kind = 6.0;	// Flat-Z rocky cliff face inside a diamond.
		} else {
			kind = (bits > 2.5) ? 1.0 : 1.0 + 2.0 * min(bits, 1.5);	// 3: still water, level as the ground round it.
		}
#endif
	}
	return kind;
}

float Refl_Kind(vec2 q, float key)
{
	float a = texture2DLod(s_wfColor, (q + 0.5) / u_wfView.zw, 0.0).a;
	if (a > 5.5 / 255.0 && abs(a - u_wfRefl4.z) >= 0.6 / 255.0) {
		return 0.0;
	}
	return Refl_Kind_Geom(q, key);
}

#ifndef WATERFX_ROCK
// Water behind a face and flat-Z rock cliff diamonds share terrain's family (kind 1) during reflection search.
float Refl_Family(float kind)
{
	return (kind > 4.5) ? 1.0 : kind;
}
#endif

#if !defined(WATERFX_BASIC) && !defined(WATERFX_ROCK)
// Water painted behind a face (Refl_Kind 5): the face's key, but water at the level of what lies below it. Its colour carries no
// mark, so the G-buffer and the depth key alone tell it.
bool Refl_Hole_Key(vec2 q, float key)
{
	vec4 gm = floor(texture2DLod(s_wfGeom, (q + 0.5) / u_wfView.zw, 0.0) * 255.0 + 0.5);
	float bits = gm.a - 32.0;
	return gm.a > 35.5 && gm.a < 63.5 && mod(floor(bits / 4.0), 2.0) > 0.5 && abs(mod(key, 256.0) - gm.b) < 0.5;
}

bool Refl_Hole(vec2 q)
{
	return Refl_Hole_Key(q, Refl_Raw(q).y);
}

/*
 * Water painted behind a face (a cave's mouth) at view pixel q: the face's key puts it in the face, at the face's height, where
 * the opening is: what a mirror shows of an opening is the inside seen through it, so the pixel shown is the first one above the
 * painted water in the column (the cave's dark inside, or the rock the water lies under).
 */
vec2 Refl_Opening(vec2 q)
{
	vec2 p = q;
	LOOP
	for (int m = 1; m <= 32; ++m) {
		if (p.y < 3.0 || !Refl_Hole(p)) {
			break;
		}
		p.y -= 1.0;
	}
	return p;
}

/*
 * The height (rows over the ground plane) of water painted behind a face at view pixel q, as a point of the face it shows through:
 * the art's z data gives that water a level key of its own, a few rows over the water, so the opening would be mirrored as a
 * low flat patch, never at all; the face meets the water where the first pixel below the painted water is, its rows over the
 * plane are that pixel's, and the face rises a row per row above it.
 */
float Hole_Lift(vec2 q)
{
	vec2 p = q;
	LOOP
	for (int m = 1; m <= 32; ++m) {
		p.y += 1.0;
		if (p.y >= u_wfView.w - 1.0 || !Refl_Hole(p)) {
			break;
		}
	}
	return Refl_Raw(p).x + (p.y - q.y);
}

// The lift of an upright terrain pixel for the mirror (r: its Refl_Raw): its key's, or the face's where it is water painted behind the face.
float Terrain_Lift(vec2 q, vec3 r)
{
	// An if, not ?: (HLSL evaluates both sides of ?:, and Hole_Lift is a loop).
	float lift = r.x;
	BRANCH
	if (Refl_Hole_Key(q, r.y)) {
		lift = Hole_Lift(q);
	}
	return lift;
}
#endif

#ifndef WATERFX_ROCK
/*
 * A sprite's key stands a third of a row nearer per row of height, so its true height over its foot is three quarters of the lift
 * it gains over the foot's; the foot's ground is read from the occluder map's ground (B) under the foot's ground row, found in two
 * steps from the water's level. Rows.
 */
float Occ_Ground(vec2 q, float ground_row_offset, float base)
{
	float b = (q.x + 0.5 + u_wfProj.x) * (256.0 / 24.0);
	float a = (q.y + ground_row_offset + 0.5 + u_wfProj.y) * (256.0 / 12.0);
	vec2 xy = vec2((a + b) * 0.5, (a - b) * 0.5);
	return max(texture2DLod(s_wfOcc, xy * u_wfOcc.xx, 0.0).b * u_wfOcc.z * u_wfProj.w, base);
}

// A level sprite (kind 2) mirrors as a deck only when standing clear above low or water ground, not flat on solid terrain.
bool Sprite_Deck_Valid(vec2 q, float raw, float base)
{
	if (u_wfOcc.w < 0.5) {
		return true;
	}
	float occ_g = Occ_Ground(q, raw, base);
	if (raw - occ_g <= DECK_CLEAR * u_wfProj.w) {
		return false;
	}
	return !(occ_g > base + 2.5 && Occ_Ground(q, raw + 12.0, base) > base + 2.5);
}

float Sprite_Foot(vec2 q, float raw, float base)
{
	float foot = base;
	for (int i = 0; i < 2; ++i) {
		foot = Occ_Ground(q, raw - max(raw - foot, 0.0) * 0.25, base);
	}
	// What the sprite stands on may be no ground: a bridge deck. The level picture just below its foot row gives that.
	vec2 under = vec2(q.x, q.y + floor(max(raw - foot, 0.0) * 0.75 + 0.5) + 2.0);
	vec3 r0 = Refl_Raw(under);
	vec3 r1 = Refl_Raw(under + vec2(0.0, 2.0));
	if (r0.z > 0.5 && r1.z > 0.5 && abs(r0.x - r1.x) < 0.7 && r0.x > foot + 2.5 && r0.x < raw) {
		foot = r0.x;
	}
	return min(foot, raw);
}

float Refl_Mode(float kind, float gain)
{
	if (kind < 0.5) {
		return -1.0;
	}
	if (kind > 5.5) {
		return (abs(gain) <= 0.7 || abs(gain - 2.0) <= 1.0) ? 0.0 : -1.0;
	}
#ifdef WATERFX_BASIC
	if (kind < 1.5) {
		return (abs(gain - 2.0) <= 1.0) ? 0.0 : -1.0;
	}
#else
	if (kind < 1.5) {
		// Level terrain (3) is mirrored only where it is the road of a bridge head over a deck's end (Refl_Bridge_End).
		return (abs(gain - 2.0) <= 1.0) ? 0.0 : ((abs(gain) <= 0.7) ? 3.0 : -1.0);
	}
	if (kind > 4.5) {
		return 0.0;	// Water painted behind a face stands in the face (Hole_Lift, Refl_Opening).
	}
	if (kind > 3.5) {
		return -1.0;	// A rock painted in a water tile: mirrored from where it meets the water (kind 5), not by this search.
	}
#ifndef WATERFX_BASIC
	if (kind > 2.5)
#endif
	{
		// A bridge head: its abutment upright as terrain, its deck end level and clear of the water like the deck beside it.
		return (abs(gain - 2.0) <= 1.0) ? 0.0 : ((abs(gain) <= 0.7) ? 2.0 : -1.0);
	}
#endif
	if (gain >= 1.7 && gain <= 3.7) {
		return 1.0;
	}
	return (abs(gain) <= 0.7) ? 2.0 : -1.0;
}

// The rows over the ground plane a mode takes from the raw lift: an upright sprite from its foot (foot: Sprite_Foot, found once at
// the first point of the sprite in the column and kept for the points tried after it, which lie on the same sprite), a deck from
// its underside (DECK_SIDE below its key's level) when it stands clear of the water, a mirror plane base rows over the plane.
float Refl_Lift(float mode, float raw, float base, float foot)
{
	float lift = raw;
	if (mode > 0.5 && mode < 1.5) {
		float f = min(foot, raw);
		lift = f + (raw - f) * 0.75;
#ifndef WATERFX_BASIC
	} else if (mode > 1.5 && raw - base > DECK_CLEAR * u_wfProj.w) {
		lift = raw - 0.5 * DECK_SIDE * u_wfProj.w;
#endif
	}
	return lift;
}
#endif

#if !defined(WATERFX_BASIC) && !defined(WATERFX_ROCK)

// 1 where view pixel p shows something level at lift raw (a deck's top or side face, a bridge head's road at its height), else 0.
float Deck_At(vec2 p, float raw)
{
	if (p.x < 0.0 || p.y < 2.0 || p.x >= u_wfView.z || p.y >= u_wfView.w) {
		return 0.0;
	}
	vec3 r = Refl_Raw(p);
	return (r.z > 0.5 && abs(r.x - raw) < 1.5) ? 1.0 : 0.0;
}

// Does view pixel p show a bridge that is a model?
bool Refl_Bridge(vec2 p)
{
	return Is_Bridge_Mark(floor(texture2DLod(s_wfGeom, (p + 0.5) / u_wfView.zw, 0.0).a * 255.0 + 0.5));
}

// 1 where view pixel p shows a bridge the search does not take, a steel truss (gpulight.h SPAN_MARK) or a model, that hides what stands at
// lift raw on or behind it from the water below it.
float Refl_Truss(vec2 p, float raw, float base)
{
	float a = texture2DLod(s_wfColor, (p + 0.5) / u_wfView.zw, 0.0).a;
	vec3 r = Refl_Raw(p);
	float reach = (abs(a * 255.0 - 6.0) < 0.5) ? 24.0 : (Refl_Bridge(p) ? 1.5 : -1.0e6);
	return (r.z > 0.5 && r.x > base + DECK_CLEAR * u_wfProj.w && r.x <= raw + reach) ? 1.0 : 0.0;
}

// The ground row of the bridge at muv of the mirror copies, far below zero where there is none (fs_gpumesh.sc mode 11: in quarters of a row).
float Bridge_Row(vec2 muv)
{
	float d = texture2DLod(s_wfMirrorDepth, muv, 0.0).r * 262140.0;
	return (d < 262139.0) ? 32766.0 - 0.25 * (floor(d) + 0.5) : -1.0e6;
}

/*
 * The mirror copy at muv where it is a bridge's: alpha 254, and sixteenths of a quarter row in the depth say at which level its ground
 * lies. It fades like what the search finds, and it is no image for a surface at another height, nor for the bridge itself. ysum: the
 * search's; row: the ground row of the point it shows.
 */
vec4 Bridge_Copy(vec4 copy, vec2 muv, float base, float ysum, float x, float y, float reach, bool on_model, out float row)
{
	float d = texture2DLod(s_wfMirrorDepth, muv, 0.0).r * 262140.0;
	row = Bridge_Row(muv);
	if (row > -1.0e5 && texture2DLod(s_wfMirror, muv, 0.0).a < 0.998) {
		float from = 2.0 * row - ysum;
		bool here = !on_model && abs(base - 12.0 * floor(fract(d) * 16.0)) < 4.0;
		copy *= here ? (255.0 / 254.0) * (1.0 - smoothstep(u_wfPuddle2.w * reach, reach, y - from))
			* smoothstep(u_wfRefl6.y + 2.0, u_wfRefl6.y + u_wfOcc.y, from)
			* smoothstep(0.1, 0.9, texture2DLod(s_wfLight, (vec2(x, from) + 0.5) / u_wfView.zw, 0.0).r) : 0.0;
	} else {
		row = 1.0e6;
	}
	return copy;
}

// 1 where view pixel q shows a unit lit per object (Refl_Kind 0, no depth of its own) or a vehicle lit per pixel (its own depth).
float Refl_Unit(vec2 q)
{
	return (texture2DLod(s_wfColor, (q + 0.5) / u_wfView.zw, 0.0).a > 5.5 / 255.0) ? 1.0 : 0.0;
}

// Deck_At, also taking a vehicle lit per pixel that stands at or above the deck's level as the deck it stands on (span probes).
float Deck_At_Span(vec2 p, float raw)
{
	float d = Deck_At(p, raw);
	if (d < 0.5 && p.x >= 0.0 && p.y >= 2.0 && p.x < u_wfView.z && p.y < u_wfView.w) {
		float a = texture2DLod(s_wfColor, (p + 0.5) / u_wfView.zw, 0.0).a;
		vec3 r = Refl_Raw(p);
		d = (a > 5.5 / 255.0 && abs(a - u_wfRefl4.z) < 0.6 / 255.0 && r.z > 0.5 && r.x >= raw - 1.5) ? 1.0 : 0.0;
	}
	return d;
}

/*
 * A unit on a deck, or passing in front of it, covers the deck's pixel at view pixel q, where the mirror of a deck at lift raw maps:
 * the deck still lies under it, and the mirror shows the deck's side face and underside there, not a hole in the unit's shape. A
 * unit lit per object writes no depth, so q's key is what lies behind it; a vehicle lit per pixel writes its own, so the column is
 * followed down past it to the first pixel that is no unit's. Returns that pixel's row where it is level at the deck's lift (the
 * deck, a bridge head's deck end or its road), else -1.
 */
float Refl_Deck_Under(vec2 q, float raw)
{
	vec2 p = q;
	LOOP
	for (int m = 0; m < 80; ++m) {
		float a = texture2DLod(s_wfColor, (p + 0.5) / u_wfView.zw, 0.0).a;
		if (a <= 5.5 / 255.0 || abs(a - u_wfRefl4.z) >= 0.6 / 255.0 || p.y + 3.0 >= u_wfView.w - 2.0) {
			break;
		}
		p.y += 3.0;
	}
	float pa = texture2DLod(s_wfColor, (p + 0.5) / u_wfView.zw, 0.0).a;
	float pk = Refl_Kind_Geom(p, Refl_Raw(p).y);
	bool own_depth = pa > 5.5 / 255.0 && abs(pa - u_wfRefl4.z) < 0.6 / 255.0;
	bool truss = abs(pa * 255.0 - 6.0) < 0.5;		// A steel truss has no slab to show (Refl_Truss).
	return (Deck_At(p, raw) > 0.5 && pk > 0.5 && pk < 3.5 && !own_depth && !truss) ? p.y : -1.0;
}

/*
 * The colour of a deck's side face at view pixel p (lift raw). Where a unit is drawn over that pixel, the same row of the face a
 * little way along the span is taken: the face's rows run half a row per pixel the way the span goes (Refl_Soffit's probes).
 */
vec3 Deck_Side_Colour(vec2 p, float raw)
{
	vec2 tx = 1.0 / u_wfView.zw;
	vec3 c = texture2DLod(s_wfColor, (p + 0.5) * tx, 0.0).rgb;
	BRANCH
	if (Refl_Unit(p) > 0.5) {
		float ly = Deck_At_Span(p + vec2(-72.0, 36.0), raw) + Deck_At_Span(p - vec2(-72.0, 36.0), raw);
		float lx = Deck_At_Span(p + vec2(72.0, 36.0), raw) + Deck_At_Span(p - vec2(72.0, 36.0), raw);
		float slope = (ly > lx) ? -0.5 : 0.5;
		bool known = abs(ly - lx) > 0.5;
		LOOP
		for (int i = 1; i <= 24; ++i) {
			// Out along the span both ways; where the span's way is not known, along both diagonals in turn.
			float s = (known || mod(float(i), 2.0) > 0.5) ? slope : -slope;
			float d = known ? 4.0 * float(i) : 4.0 * floor(float(i + 1) * 0.5);
			vec2 a = floor(p + vec2(d, s * d) + 0.5);
			vec2 b = floor(p - vec2(d, s * d) + 0.5);
			if (Refl_Unit(a) < 0.5 && Deck_At(a, raw) > 0.5) {
				c = texture2DLod(s_wfColor, (a + 0.5) * tx, 0.0).rgb;
				break;
			}
			if (Refl_Unit(b) < 0.5 && Deck_At(b, raw) > 0.5) {
				c = texture2DLod(s_wfColor, (b + 0.5) * tx, 0.0).rgb;
				break;
			}
		}
	}
	return c;
}

/*
 * A bridge deck found at view pixel q (its key's level, lift raw): the mirror shows the slab from below. The search took the deck's
 * level DECK_SIDE / 2 lower, so q is the top's pixel over the underside's point mirrored here. The deck's lowest row in this column
 * is found below q; within DECK_SIDE rows of it lies the side face, which a mirror shows upside down (its foot first, its railing
 * last). Returns x the rows from q to the deck's lowest row (the side face below DECK_SIDE of them), y the side face's row to show,
 * z the deck's lowest row.
 */
vec3 Refl_Deck(vec2 q, float raw)
{
	float side = DECK_SIDE * u_wfProj.w;
	float bot = q.y;
	// Down in steps of 8 rows, then 4, 2 and 1: the deck ends where nothing level at its height is drawn.
	LOOP
	for (int j = 1; j <= 32; ++j) {
		vec3 r = Refl_Raw(vec2(q.x, bot + 8.0));
		if (bot + 8.0 >= u_wfView.w || r.z < 0.5 || r.x < raw - 1.5) {
			break;
		}
		bot += 8.0;
	}
	float s = 4.0;
	LOOP
	for (int m = 1; m <= 3; ++m) {
		vec3 r = Refl_Raw(vec2(q.x, bot + s));
		if (bot + s < u_wfView.w && r.z > 0.5 && r.x >= raw - 1.5) {
			bot += s;
		}
		s *= 0.5;
	}
	float k = bot - q.y;
	return vec3(k, max(floor(q.y + 2.0 * k - side + 0.5), q.y), bot);
}

/*
 * A bridge deck standing clear of the ground carries the wet pavement mark in the rain (gpusprite.cpp), as the road on it would: its
 * top at view pixel q (lift raw) is wet pavement at its own height. Its side face, the lowest DECK_SIDE rows of the deck in the
 * column, is upright and mirrors nothing.
 */
bool Wet_Deck_Top(vec2 q, float key, float raw)
{
	bool top = false;
	BRANCH
	if (abs(Refl_Kind_Geom(q, key) - 2.0) < 0.5) {
		top = Refl_Deck(q, raw).x >= DECK_SIDE * u_wfProj.w;
	}
	return top;
}

/*
 * Wet pavement on terrain at view pixel q (lift raw) that stands over lower ground, a bridge head's road over the abutment, or on a
 * bridge that is a model: level in its own depth (the lift two rows up the same), so it is pavement at its own height, as the road beside it is.
 */
bool Wet_Level_Road(vec2 q, float key, float raw)
{
	float kind = Refl_Kind_Geom(q, key);
	return (kind < 1.5 || abs(kind - 3.0) < 0.5) && abs(Refl_Raw(q + vec2(0.0, -2.0)).x - raw) <= 0.7;
}

/*
 * Level terrain at view pixel q (lift raw) is the road of a bridge head where a deck (a level sprite or a bridge head's level part)
 * begins within a cell's depth below it in the column, at its level: the deck's end stands on the abutment the deck hides, so the
 * mirror takes the road as the deck it continues (its underside joins the abutment's image).
 */
bool Refl_Bridge_End(vec2 q, float raw)
{
	bool found = false;
	LOOP
	for (int m = 1; m <= 6; ++m) {
		vec2 p = vec2(q.x, q.y + 4.0 * float(m));
		vec3 r = Refl_Raw(p);
		if (p.y >= u_wfView.w || r.z < 0.5 || abs(r.x - raw) > 2.2) {
			break;
		}
		float pk = Refl_Kind(p, r.y);
		if (pk > 1.5 && pk < 3.5 && p.y + 2.0 < u_wfView.w) {
			vec3 rp = Refl_Raw(p + vec2(0.0, 2.0));
			if (rp.z > 0.5 && abs(rp.x - r.x) <= 0.7) {
				found = true;
				break;
			}
		}
	}
	return found;
}

/*
 * The underside of a deck (Refl_Deck) at the point under view pixel q (lift raw), whose side wall ends at row bot of this column:
 * plain poured concrete in the deck's own colour (the foot of its side wall nearby, lit by the hour and the lamps as the picture is),
 * in the shade under the slab; girders run along the span, two to a cell, their soffits a little lighter and the slab between them
 * softly shaded; weathering: slow blotches and stains drawn out along the span. The span runs the way the level deck goes on: three
 * cells along each axis from q are probed (where neither or both say so, as at a short piece, the concrete is plain). World
 * coordinates, so the pattern keeps its place and scale at every zoom and has no seam at the cell lines.
 */
vec3 Refl_Soffit(vec2 q, float raw, float bot)
{
	vec2 tx = 1.0 / u_wfView.zw;
	float a = (q.y + raw + 0.5 + u_wfProj.y) * (256.0 / 12.0);
	float b = (q.x + 0.5 + u_wfProj.x) * (256.0 / 24.0);
	vec2 w = vec2((a + b) * 0.5, (a - b) * 0.5);		// The point's ground position, leptons (X, Y).
	// Three cells along Y is (-72, +36) on the view, along X (+72, +36).
	float ly = Deck_At_Span(q + vec2(-72.0, 36.0), raw) + Deck_At_Span(q - vec2(-72.0, 36.0), raw);
	float lx = Deck_At_Span(q + vec2(72.0, 36.0), raw) + Deck_At_Span(q - vec2(72.0, 36.0), raw);
	float known = (abs(ly - lx) > 0.5) ? 1.0 : 0.0;
	/*
	 * The concrete's colour: the foot of the side wall along two cells of it (the wall's foot rising half a row per pixel the way the
	 * span runs), only pixels of the deck or a bridge head at the deck's height (not a road or a cliff top beside it). The taps sit on
	 * a 16-pixel grid with tent weights at the ends, so the mean changes smoothly from one column to the next: no panel joint or
	 * shadowed column of the wall art draws a stripe into the underside.
	 */
	float slope = known * ((ly > lx) ? -0.5 : 0.5);
	float gx = floor(q.x * (1.0 / 16.0)) * 16.0;
	float gf = (q.x - gx) * (1.0 / 16.0);
	vec3 sum = vec3(0.0, 0.0, 0.0);
	float wn = 0.0;
	for (int i = 0; i < 6; ++i) {
		float px = gx + 16.0 * float(i - 2);
		float wt = (i == 0) ? 1.0 - gf : ((i == 5) ? gf : 1.0);
		vec2 p = vec2(px, floor(bot + slope * (px - q.x) - 4.0 + 0.5));
		vec3 r = Refl_Raw(p);
		if (wt > 0.0 && p.x >= 0.0 && p.x < u_wfView.z && p.y > 2.0 && r.z > 0.5 && abs(r.x - raw) < 1.5
			&& abs(Refl_Kind(p, r.y) - 2.5) < 0.6 && Refl_Unit(p) < 0.5) {
			sum += texture2DLod(s_wfColor, (p + 0.5) * tx, 0.0).rgb * wt;
			wn += wt;
		}
	}
	vec3 wall = vec3(0.0, 0.0, 0.0);
	if (wn > 0.25) {
		wall = sum * (1.0 / wn);
	} else {
		// No wall near this column (a bridge head's road over the deck's end): concrete as light as the road beside it lets it be.
		float rl = dot(texture2DLod(s_wfColor, (q + 0.5) * tx, 0.0).rgb, vec3(0.299, 0.587, 0.114));
		wall = vec3(0.62, 0.61, 0.58) * clamp(rl * 1.8, 0.0, 1.0);
	}
	float grey = dot(wall, vec3(0.299, 0.587, 0.114));
	wall = mix(vec3(grey, grey, grey), wall, 0.7);
	float across = (ly > lx) ? w.x : w.y;
	float along = (ly > lx) ? w.y : w.x;
	float d = abs(fract(across * (1.0 / 128.0)) - 0.5) * 128.0;	// Leptons from the nearest girder's middle.
	float girder = 1.0 - smoothstep(12.0, 20.0, d);
	float lip = smoothstep(14.0, 18.0, d) * (1.0 - smoothstep(19.0, 25.0, d));
	float bay = smoothstep(20.0, 60.0, d);
	float shape = 1.0 + known * (0.16 * girder - 0.10 * lip - 0.14 * bay);
	float blotch = Wc_Noise(w * (1.0 / 170.0) + vec2(3.7, 8.1));
	float stain = Wc_Noise(vec2(across * (1.0 / 36.0), along * (1.0 / 420.0)) + vec2(11.3, 2.9));
	float weather = 0.93 + 0.12 * blotch - 0.09 * smoothstep(0.55, 0.85, stain);
	// In the slab's shade, lit from below by the water: darker than the sunlit wall, still clearly concrete.
	return wall * (0.72 * shape * weather);
}
#endif
#endif

#if !defined(WATERFX_BASIC) && !defined(WATERFX_ROCK)
// Height of the surface a pixel shows above its ground cell, in leptons (a little slack for the art's depth).
float Mist_Height(float d, float row_y, float ground)
{
	float ground_row = 32768.0 + u_wfProj.z - floor(d * 65535.0 + 0.125);
	return (d >= 0.9999995) ? 0.0 : max((ground_row - row_y) / u_wfProj.w - ground - 8.0, 0.0);
}

// How much of each mist slab (0..45, 30..110, 80..190 leptons) lies above a surface at height h.
vec3 Mist_Slabs(float h)
{
	vec3 top = vec3(45.0, 110.0, 190.0);
	vec3 bot = vec3(0.0, 30.0, 80.0);
	vec3 s = clamp((top - max(vec3(h, h, h), bot)) / (top - bot), 0.0, 1.0);
	return s * s * (3.0 - 2.0 * s);
}
#endif

// Displaced water at a map position (leptons): slope over the ground, height, foam.
vec4 Wf_Disp(vec2 lep)
{
	vec4 v = vec4(0.0, 0.0, 0.0, 0.0);
	if (u_wfDisp.x > 0.0) {
		v = texture2DLod(s_wfDisp, lep * (u_wfDisp.y / 256.0), 0.0) * vec4(u_wfDisp.xxx, u_wfDisp.w);
		v.xy *= 1.0 / (1.0 + 0.6 * length(v.xy));
	}
	return v;
}

void main()
{
#ifndef WATERFX_ROCK
	float kind = floor(v_texcoord1.x + 0.5);
	// Kind 7 (bench only, [Benchmark] ReflectDebug=3): the reflections (kind 3) showing what each pixel took.
#if !defined(WATERFX_MIST) && !defined(WATERFX_BASIC)
	bool rdbg = kind > 6.5;
	if (rdbg) {
		kind = 3.0;
	}
#endif
#endif
	vec2 frag = Grid_Px(gl_FragCoord.xy) - u_wfView.xy;
	if (frag.x < 0.0 || frag.y < 0.0 || frag.x >= u_wfView.z || frag.y >= u_wfView.w) {
		discard;
	}
	vec2 at = frag - 0.5;		// Counted from pixel centres: whole at one pixel per map pixel.
	vec2 cell = Grid_Cell(at);	// Its map pixel; the depth key counts whole rows.
	vec2 uv = (at + 0.5) / u_wfView.zw;
	float depth = texture2DLod(s_wfDepth, uv, 0.0).r;
	if (depth >= 0.9999995) {
		discard;	// Nothing drawn here (outside the map).
	}
	float vis = smoothstep(0.1, 0.9, texture2DLod(s_wfLight, uv, 0.0).r);
	if (vis <= 0.0) {
		discard;	// Shroud (or full fog darkness): nothing shows here.
	}
	float key = floor(depth * 65535.0 + 0.125);
	float key_row = 32768.0 + u_wfProj.z - key;
	float ground_row = key_row + (at.y - cell.y);
	float a = (ground_row + 0.5 + u_wfProj.y) * (256.0 / 12.0);	// X + Y
	float b = (at.x + 0.5 + u_wfProj.x) * (256.0 / 24.0);		// X - Y
	vec3 wp = vec3((a + b) * 0.5, (a - b) * 0.5, (ground_row - at.y) / u_wfProj.w);
	vec2 px = at + u_wfProj.xy;
	vec2 g = vec2(px.x, px.y * 2.0);
	float t = u_wfTime.x;
	vec4 under = texture2DLod(s_wfColor, uv, 0.0);
#ifdef WATERFX_ROCK
	// A rock painted in a water tile (Refl_Kind 4) is flat art: its height is taken from the line where it meets the water. A
	// water pixel d rows below that line, in the same column, mirrors the rock's pixel d rows above it.
	bool surface = under.a > 0.5 / 255.0 && under.a < 3.5 / 255.0 && u_wfOcc.w > 0.5 && u_wfRefl.x > 0.0 && u_wfRefl.w >= 0.0;
	BRANCH
	if (surface) {
		// Never over a rock's own pixels (a rock may be any colour; the terrain shader keeps its water mark off them).
		surface = wp.z - Occ_Height(wp.xy) < 24.0 && abs(Refl_Kind(at, key) - 4.0) > 0.5;
	}
	if (!surface) {
		discard;
	}
	float share = u_wfRefl.x * (1.0 - u_wfRefl4.w) * vis;
	vec2 slope = (Wf_Disp(wp.xy).xy + Wc_Surface(g, t, u_wfTime.yz, u_wfWave[0], u_wfWave[1], u_wfWave[2], vec4(u_wfWave[3].xyz, 0.0),
		vec4(u_wfWave[3].w, 0.0, 0.0, 0.0), vec4(0.0, 0.0, 0.0, 0.0))) * u_wfRefl.z;
	vec2 wslope = slope / max(u_wfRefl.z, 1.0);
	share *= clamp(0.92 - length(wslope) * 0.45 + 0.50 * wslope.y, 0.52, 1.15);
	vec2 fine = Grid_Snap(at + slope, Grid_Density());
	vec2 mp = Grid_Cell(fine);
	float wline = -1.0;
	LOOP
	for (int i = 1; i <= 24; ++i) {
		vec2 q = vec2(mp.x, mp.y - float(i));
		if (q.y < 1.0 || q.x < 0.0 || q.x >= u_wfView.z) {
			break;
		}
		// A rock's pixel ends the water first, even one that carries a water mark.
		if (abs(Refl_Kind(q, Refl_Raw(q).y) - 4.0) < 0.5) {
			wline = q.y + 1.0;
			break;
		}
		float qa = texture2DLod(s_wfColor, (q + 0.5) / u_wfView.zw, 0.0).a;
		if (qa > 0.5 / 255.0 && qa < 3.5 / 255.0) {
			continue;	// Still water.
		}
		break;
	}
	vec2 src = vec2(mp.x, 2.0 * wline - mp.y - 1.0);
	if (wline < 0.0 || src.y < 1.0 || abs(Refl_Kind(src, Refl_Raw(src).y) - 4.0) > 0.5) {
		discard;
	}
	vec2 suv = (src + 0.5 + vec2(fine.x - mp.x, mp.y - fine.y)) / u_wfView.zw;
	float k = share * smoothstep(0.1, 0.9, texture2DLod(s_wfLight, suv, 0.0).r);
	if (k < 0.004) {
		discard;
	}
	vec3 seen = texture2DLod(s_wfColor, suv, 0.0).rgb;
	vec3 water_tint = clamp(vec3(0.45, 0.45, 0.45) + 0.85 * under.rgb, vec3(0.35, 0.35, 0.35), vec3(1.12, 1.12, 1.12));
	seen = mix(seen, seen * water_tint, 0.34);
	float seen_lum = dot(seen, vec3(0.299, 0.587, 0.114));
	seen = mix(seen, mix(seen, under.rgb * 1.15 + seen * 0.45, 0.35), smoothstep(0.45, 1.0, seen_lum) * 0.42);
	gl_FragColor = vec4(seen * k, 1.0 - k);
#else
	float lum = dot(under.rgb, vec3(0.299, 0.587, 0.114));

#ifndef WATERFX_MIST
	if (kind < 0.5) {
		// Puddles: only open ground (no object mark; water and wet pavement marks are ground).
		if (under.a > 5.5 / 255.0 || u_wfOcc.w < 0.5 || wp.z - Occ_Height(wp.xy) >= 24.0) {
			discard;
		}
		float fa = texture2DLod(s_wfField, WATER_FIELD_UV(wp.xy * (1.0 / 256.0)), 0.0).a;
		if (fa < 0.12) {
			discard;
		}
		float wet = u_wfPuddle.x;
		float pud = Wc_Puddle(fa, g, u_wfPuddle.y, u_wfPuddle.z);
		float soil = smoothstep(0.12, 0.36, fa) * (1.0 - pud);
		float dark = (u_wfPuddle.w * pud * (0.6 + 0.4 * smoothstep(u_wfPuddle.y, u_wfPuddle.y + 0.3, fa)) + u_wfPuddle2.y * soil) * wet * vis;
		// Sky sheen on the puddle, broken by drop rings while rain falls.
		vec2 rg = (u_wfTime.w > 0.01) ? Wc_Rings(g, t, u_wfRing.x, u_wfRing.y, u_wfRing.z, u_wfRing.w * u_wfTime.w) : vec2(0.0, 0.0);
		float ring = clamp(length(rg) * u_wfPuddle2.z * 2.5, 0.0, 1.0);
		float sheen = u_wfPuddle2.x * pud * wet * vis * min(lum * 3.0, 1.25) * (0.75 + 0.25 * sin(g.x * 0.05 + g.y * 0.03 + t * 0.02) + ring);
		vec3 add = vec3(0.78, 0.86, 1.0) * sheen;
		float keep = 1.0 - clamp(dark, 0.0, 0.6);
		if (keep > 0.999 && sheen < 0.001) {
			discard;
		}
		gl_FragColor = vec4(add, keep);
	} else
#endif
#ifndef WATERFX_BASIC
	if (kind < 1.5) {
		// Mist: three slabs of drifting banks lying over the water. A pixel is veiled only by the
		// part of each slab above the surface it shows, so decks, units on them and tall objects
		// stand clear of it, and the mist is thicker toward open water.
		vec4 fld = texture2DLod(s_wfField, WATER_FIELD_UV(wp.xy * (1.0 / 256.0)), 0.0);
		float lvl = u_wfMist.x * smoothstep(0.0, 1.0, fld.b) * vis * (0.45 + 0.55 * smoothstep(0.05, 0.75, fld.r));
		if (lvl < 0.002) {
			discard;
		}
		float ground = (u_wfOcc.w > 0.5) ? Occ_Height(wp.xy) : wp.z;
		// The land's own pixel stands over the ground of its cell: a mountain's rock (rockrise.h) rises out of the mist.
		vec4 gm = floor(texture2DLod(s_wfGeom, uv, 0.0) * 255.0 + 0.5);
		if (u_wfOcc.w > 0.5 && u_wfRefl.w >= 0.0 && gm.a > 31.5 && gm.a < 63.5 && abs(mod(key, 256.0) - gm.b) < 0.5) {
			ground = texture2DLod(s_wfOcc, wp.xy * u_wfOcc.xx, 0.0).b * u_wfOcc.z;
		}
		vec2 texel = 1.0 / u_wfView.zw;
		vec2 o1 = vec2(5.0, 3.0);
		vec2 o2 = vec2(-5.0, -3.0);
		vec2 uv1 = uv + o1 * texel;
		vec2 uv2 = uv + o2 * texel;
		vec4 c1 = texture2DLod(s_wfColor, uv1, 0.0);
		vec4 c2 = texture2DLod(s_wfColor, uv2, 0.0);
		float h0 = Mist_Height(depth, cell.y, ground);
		float h1 = Mist_Height(texture2DLod(s_wfDepth, uv1, 0.0).r, cell.y + o1.y, ground);
		float h2 = Mist_Height(texture2DLod(s_wfDepth, uv2, 0.0).r, cell.y + o2.y, ground);
		// The blur only softens the mist toward a raised edge; never more than the pixel's own height
		// allows, so a deck or a unit beside lower water takes none.
		vec3 s0 = Mist_Slabs(h0);
		vec3 slab = min(s0, (2.0 * s0 + Mist_Slabs(h1) + Mist_Slabs(h2)) * 0.25);
		float mark = (2.0 * step(5.5 / 255.0, under.a) + step(5.5 / 255.0, c1.a) + step(5.5 / 255.0, c2.a)) * 0.25;
		slab *= lvl * (1.0 - 0.55 * mark);
		if (max(slab.x, max(slab.y, slab.z)) < 0.002) {
			discard;
		}

		// Each slab is noise anchored at its own height, drifting its own way; the next bank is
		// warped by the one below, so the pattern changes shape instead of sliding.
		float spd = t * u_wfMist.w;
		vec2 wind = u_wfTime.yz;
		vec2 wind1 = vec2(wind.x * 0.616 - wind.y * 0.788, wind.x * 0.788 + wind.y * 0.616);
		vec2 wind2 = vec2(wind.x * 0.342 + wind.y * 0.940, -wind.x * 0.940 + wind.y * 0.342);
		float zp = u_wfProj.w;
		float n0 = Wc_Noise(vec2(g.x, g.y + 2.0 * 22.0 * zp) * u_wfMist.z - wind * spd);
		float n1 = Wc_Noise(vec2(g.x, g.y + 2.0 * 70.0 * zp) * (u_wfMist.z * 1.55) - wind1 * (spd * 0.65)
			+ vec2(n0, 1.0 - n0) * 1.3 + vec2(13.1, 7.7));
		float n2 = Wc_Noise(vec2(g.x, g.y + 2.0 * 135.0 * zp) * (u_wfMist.z * 2.4) - wind2 * (spd * 1.35)
			+ vec2(1.0 - n1, n1) * 1.6 + vec2(31.7, 3.3));
		vec3 dens = slab * vec3(0.55, 0.40, 0.28) * vec3(smoothstep(0.36, 0.84, n0), smoothstep(0.38, 0.86, n1), smoothstep(0.40, 0.88, n2));
		float total = min(1.0 - (1.0 - dens.x) * (1.0 - dens.y) * (1.0 - dens.z), u_wfMist.y);
		if (total < 0.002) {
			discard;
		}

		// Lit by the scene: the picture's own light (lamps, flashes) tints and brightens it; at
		// night the base tint is dark.
		vec3 scene = (under.rgb + c1.rgb + c2.rgb) * (1.0 / 3.0);
		float lit = clamp(dot(scene, vec3(0.299, 0.587, 0.114)) * 3.0, 0.0, 1.0);
		vec3 tint = mix(vec3(0.80, 0.84, 0.88), vec3(0.20, 0.24, 0.30), u_wfMist2.x);
		vec3 col = tint * (0.5 + 0.5 * lit) + scene * 0.45;
		gl_FragColor = vec4(col * total, 1.0 - total);
	} else
#endif
#ifndef WATERFX_MIST
#ifndef WATERFX_BASIC
	if (kind > 5.5) {
		// Bench only ([Benchmark] ReflectDebug=2): each pixel's lift (Refl_Raw x, the rows its key stands over the ground plane)
		// plus 128, three bits a channel in steps of 36, so a shot can be read back through the grade. Black: nothing drawn.
		vec3 r = Refl_Raw(at);
		float v = (r.z > 0.5) ? clamp(floor(r.x + 0.5) + 128.0, 1.0, 511.0) : 0.0;
		gl_FragColor = vec4(vec3(mod(v, 8.0), mod(floor(v / 8.0), 8.0), floor(v / 64.0)) * (36.0 / 255.0), 0.0);
	} else if (kind > 4.5) {
		// A rock painted in a water tile (Refl_Kind 4) is flat art: its height is taken from the line where it meets the water. A
		// water pixel d rows below that line, in the same column, mirrors the rock's pixel d rows above it.
		bool surface = under.a > 0.5 / 255.0 && under.a < 3.5 / 255.0 && u_wfOcc.w > 0.5 && u_wfRefl.x > 0.0 && u_wfRefl.w >= 0.0;
		BRANCH
		if (surface) {
			// Never over a rock's own pixels (a rock may be any colour; the terrain shader keeps its water mark off them).
			surface = wp.z - Occ_Height(wp.xy) < 24.0 && abs(Refl_Kind(at, key) - 4.0) > 0.5;
		}
		if (!surface) {
			discard;
		}
		float share = u_wfRefl.x * (1.0 - u_wfRefl4.w) * vis;
		vec2 slope = (Wf_Disp(wp.xy).xy + Wc_Surface(g, t, u_wfTime.yz, u_wfWave[0], u_wfWave[1], u_wfWave[2], vec4(u_wfWave[3].xyz, 0.0),
			vec4(u_wfWave[3].w, 0.0, 0.0, 0.0), vec4(0.0, 0.0, 0.0, 0.0))) * u_wfRefl.z;
		vec2 fine = Grid_Snap(at + slope, Grid_Density());
		vec2 mp = Grid_Cell(fine);
		float wline = -1.0;
		LOOP
		for (int i = 1; i <= 24; ++i) {
			vec2 q = vec2(mp.x, mp.y - float(i));
			if (q.y < 1.0 || q.x < 0.0 || q.x >= u_wfView.z) {
				break;
			}
			// A rock's pixel ends the water first, even one that carries a water mark.
			if (abs(Refl_Kind(q, Refl_Raw(q).y) - 4.0) < 0.5) {
				wline = q.y + 1.0;
				break;
			}
			float qa = texture2DLod(s_wfColor, (q + 0.5) / u_wfView.zw, 0.0).a;
			if (qa > 0.5 / 255.0 && qa < 3.5 / 255.0) {
				continue;	// Still water.
			}
			break;
		}
		vec2 src = vec2(mp.x, 2.0 * wline - mp.y - 1.0);
		if (wline < 0.0 || src.y < 1.0 || abs(Refl_Kind(src, Refl_Raw(src).y) - 4.0) > 0.5) {
			discard;
		}
		vec2 suv = (src + 0.5 + vec2(fine.x - mp.x, mp.y - fine.y)) / u_wfView.zw;
		float k = share * smoothstep(0.1, 0.9, texture2DLod(s_wfLight, suv, 0.0).r);
		if (k < 0.004) {
			discard;
		}
		gl_FragColor = vec4(texture2DLod(s_wfColor, suv, 0.0).rgb * k, 1.0 - k);
	} else if (kind > 3.5) {
		// Bench only ([Benchmark] ReflectDebug): the source mask. Grey: terrain a mirror takes upright, blue-grey: an upright
		// sprite, yellow: a level deck, orange: a rock in a water tile, magenta: a unit without depth, dark blue: a mirroring surface,
		// cyan: water painted behind a face (a mirroring surface at the level below it), black: level ground.
		// Not taken although not level: red terrain, green a sprite (brighter the more it gains over two rows).
		vec3 r = Refl_Raw(at);
		vec3 c = vec3(0.0, 0.0, 0.0);
		if (abs(under.a * 255.0 - ICE_MARK) < 0.5 && u_wfOcc.w > 0.5 && wp.z - Occ_Height(wp.xy) < 24.0) {
			c = vec3(0.25, 0.45, 0.75) * (0.3 + lum);	// Light blue: ice painted on a water tile, mirroring as ice.
		} else if (under.a > 0.5 / 255.0 && under.a < 5.5 / 255.0 && u_wfOcc.w > 0.5
			&& (wp.z - Occ_Height(wp.xy) < 24.0 || (under.a > 4.5 / 255.0 && (Wet_Deck_Top(at, key, r.x) || Wet_Level_Road(at, key, r.x))))) {
			c = vec3(0.0, 0.05, 0.25) + vec3(0.1, 0.1, 0.2) * lum;
		} else if (r.z > 0.5) {
			float rk = Refl_Kind(at, r.y);
			float gain = Refl_Raw(at + vec2(0.0, -2.0)).x - r.x;
			float mode = Refl_Mode(rk, gain);
			if (rk > 1.5 && rk < 2.5 && mode > 1.5 && mode < 2.5 && !Sprite_Deck_Valid(at, r.x, 0.0)) {
				mode = -1.0;
			}
			float gl = 0.25 + 1.5 * lum;
			if (rk < 0.5) {
				c = vec3(0.5, 0.0, 0.5);
			} else if (rk > 4.5) {
				c = vec3(0.0, 0.8, 0.9) * (0.4 + lum);
			} else if (rk > 3.5) {
				c = vec3(1.0, 0.5, 0.0) * gl;
			} else if (mode > 2.5) {
				c = vec3(0.0, 0.0, 0.0);	// Level ground (a bridge head's road over a deck's end is taken with the deck, not shown here).
			} else if (mode > 1.5) {
				c = vec3(1.0, 0.9, 0.2) * gl;
			} else if (mode > 0.5) {
				c = vec3(0.45, 0.6, 1.0) * gl;
			} else if (mode > -0.5) {
				c = vec3(gl, gl, gl);
			} else if (abs(gain) > 0.7) {
				float s = 0.3 + 0.7 * clamp(abs(gain) / 8.0, 0.0, 1.0);
				c = ((rk < 1.5 || rk > 2.5) ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0)) * s;
			}
		}
		gl_FragColor = vec4(min(c, vec3(1.0, 1.0, 1.0)), 0.0);
	} else
#endif
#ifndef WATERFX_BASIC
	if (kind > 2.5)
#endif
	{
		// Reflections: only a surface at ground height without an object mark. Every costly step sits in a branch of its
		// own, because a discard does not end the shader: the search must not run for pixels that mirror nothing.
		float share = 0.0;
		float reach = u_wfRefl2.w;
		float scatter = 0.0;
		vec2 slope = vec2(0.0, 0.0);
		bool is_water = false;
		bool is_pave = false;
		bool surface = under.a <= 5.5 / 255.0 && u_wfOcc.w > 0.5;
		bool deck_top = false;		// A wet high deck's top (Wet_Deck_Top): wet pavement above the ground.
		bool on_model = false;		// A bridge that is a model: only its wet road mirrors.
		BRANCH
		if (surface) {
			surface = wp.z - Occ_Height(wp.xy) < 24.0;
#ifndef WATERFX_BASIC
			on_model = Refl_Bridge(at);
			BRANCH
			if (on_model) {
				deck_top = !surface;
				surface = under.a > 4.5 / 255.0 && Wet_Level_Road(at, key, key_row - at.y);
			} else if (!surface && under.a > 4.5 / 255.0) {
				deck_top = Wet_Deck_Top(at, key, key_row - at.y);
				surface = deck_top || Wet_Level_Road(at, key, key_row - at.y);
			}
#endif
		}
		BRANCH
		if (surface) {
			if (under.a > 0.5 / 255.0 && under.a < 3.5 / 255.0) {
				// Water: moved by the waves the terrain pass draws (the calm surface and the rain's rings). A sprite drawn over a
				// shore's water (a low bridge's deck) keeps the water mark: the shore's G-buffer key then is not the depth's.
				vec4 gw = floor(texture2DLod(s_wfGeom, uv, 0.0) * 255.0 + 0.5);
				bool covered = floor(gw.a / 32.0) > 0.5 && floor(gw.a / 32.0) < 1.5 && abs(mod(key, 256.0) - gw.b) > 0.5;
				bool still = abs(gw.a - 35.0) < 0.5;	// A bog, a pool, a puddle (fs_gputerrain.sc): out of the wind, only rain stirs it.
				is_water = !covered;
				share = covered ? 0.0 : u_wfRefl.x * (still ? 1.0 : 1.0 - u_wfRefl4.w) * vis;
				// The shore line: the terrain pass writes the water's coverage round a shore pixel into its mark (3: most of it, 1: the
				// line itself; fs_gputerrain.sc Shore_Cover), so the mirror fades out over a few pixels instead of on the art's steps.
				share *= (under.a < 1.5 / 255.0) ? 0.45 : ((under.a > 2.5 / 255.0) ? 0.75 : 1.0);
				reach = u_wfRefl.y;
				BRANCH
				if (share >= 0.004) {
					share *= 1.0 - 0.75 * min(Wf_Disp(wp.xy).w, 1.0);
					BRANCH
					if (still) {
						BRANCH
						if (u_wfTime.w > 0.01) {
							slope = Wc_Still_Rings(g, t, u_wfRing.z, u_wfRing.w * u_wfTime.w) * (u_wfPuddle2.z * u_wfRefl.z);
						}
					} else {
						slope = (Wf_Disp(wp.xy).xy + Wc_Surface(g, t, u_wfTime.yz, u_wfWave[0], u_wfWave[1], u_wfWave[2], vec4(u_wfWave[3].xyz, 0.0),
							vec4(u_wfWave[3].w, 0.0, 0.0, 0.0), vec4(0.0, 0.0, 0.0, 0.0))) * u_wfRefl.z;
					}
					vec2 wslope = slope / max(u_wfRefl.z, 1.0);
					share *= clamp(0.92 - length(wslope) * 0.45 + 0.50 * wslope.y, 0.52, 1.15);
				}
			} else if (under.a > 4.5 / 255.0) {
				// Wet pavement: strongest in the terrain pass's puddle patches (fs_gputerrain.sc, same pattern),
				// rippled by live falling raindrops when u_wfRefl6.z > 0.
				is_pave = true;
				vec2 pq = px * u_wfRefl3.x;
				float patch = 0.5 + 0.25 * (sin(pq.x + 1.7 * sin(pq.y * 0.7)) + sin(pq.y * 1.3 - 1.3 * sin(pq.x * 0.9)));
				float pmask = smoothstep(0.45, 0.75, patch);
				share = u_wfRefl2.y * mix(u_wfRefl3.y, 1.0, pmask) * vis;
				BRANCH
				if (u_wfRefl6.z > 0.001 && u_wfTime.w > 0.01 && share >= 0.004) {
					slope = Wc_Still_Rings(g, t, u_wfRing.z, u_wfRing.w * u_wfTime.w) * (u_wfRefl6.z * u_wfRefl.z * mix(0.45, 1.0, pmask));
				}
			} else {
				// Open ground: a puddle (the same shape as kind 0 draws) or ice.
				BRANCH
				if (u_wfRefl2.x > 0.0) {
					float fa = texture2DLod(s_wfField, WATER_FIELD_UV(wp.xy * (1.0 / 256.0)), 0.0).a;
					BRANCH
					if (fa >= 0.12) {
						share = u_wfRefl2.x * Wc_Puddle(fa, g, u_wfPuddle.y, u_wfPuddle.z) * vis;
						BRANCH
						if (u_wfTime.w > 0.01 && share >= 0.004) {
							slope = Wc_Rings(g, t, u_wfRing.x, u_wfRing.y, u_wfRing.z, u_wfRing.w * u_wfTime.w) * (u_wfPuddle2.z * u_wfRefl.z);
						}
					}
				}
				BRANCH
				if (u_wfRefl4.y > 0.5) {
					vec4 gf = texture2DLod(s_wfGround, wp.xy * (u_field.wy * (1.0 / 256.0)), 0.0);
					/*
					 * One sheet of ice: an ice cell takes the full share out to its edge (the field's bilinear ice share is a half
					 * there), and ice painted on a water tile (the terrain pass's ice mark, fs_gputerrain.sc) takes the same, so
					 * the ice cells and the floes on the water between them read alike instead of diamond by diamond.
					 */
					float sheet = max(smoothstep(0.2, 0.5, gf.b), (abs(under.a * 255.0 - ICE_MARK) < 0.5) ? 1.0 : 0.0);
					float ice = u_wfRefl2.z * sheet * mix(1.0, u_wfRefl3.z, gf.a) * vis;
					if (ice > share) {
						// Frosted ice: faint, blurred, and still (no waves, no rain rings).
						share = ice;
						scatter = u_wfRefl3.w;
						slope = vec2(0.0, 0.0);
					}
				}
			}
		}
		BRANCH
		if (share >= 0.004) {
			/*
			 * Churned water below a waterfall, and the spray over it, mirror nothing clearly: the share fades out with the
			 * fall's churn (water field g, 1 at the foot down to 0 a few cells out, read between cell centres), so the falls'
			 * bright copy is gone from the plunge pool and only calm water further out still mirrors them. The fade's contour
			 * is bent by slow drifting noise, so it follows no cell.
			 */
			float churn = texture2DLod(s_wfField, WATER_FIELD_UV(wp.xy * (1.0 / 256.0)), 0.0).g;
			BRANCH
			if (churn > 0.002) {
				float cb = (Wc_Noise(g * u_wfRefl5.w + vec2(2.3 + t * 0.0021, 6.1 - t * 0.0013)) - 0.5) * u_wfRefl5.z;
				share *= 1.0 - smoothstep(u_wfRefl5.x, u_wfRefl5.y, churn + cb * smoothstep(0.0, 0.25, churn));
			}
		}
		vec3 col = vec3(0.0, 0.0, 0.0);
		float k = 0.0;
		float dbg = 0.0;	// For the bench view (ReflectDebug=3): 0 nothing taken, 1 a hit, 2 a deck's side face, 3 its underside, 4 a road.
		BRANCH
		if (share >= 0.004) {
			// Where the mirror stands for this pixel: moved by the surface's slope.
			// The search goes by whole map pixels; what it finds is read at the target pixel's own place in them.
			vec2 fine = Grid_Snap(at + slope, Grid_Density());
			vec2 mp = Grid_Cell(fine);
			float base = ground_row - at.y;		// The surface's own rows over the ground plane.
			float ysum = mp.y + 2.0 * base;
			vec3 seen = vec3(0.0, 0.0, 0.0);
			float hit = 0.0;
			vec3 face = vec3(0.0, 0.0, -1.0e6);	// A terrain face's point the image shows (xy) and its lift (z; far below zero: none).
			float o = 1.0;
			bool level_tried = false;		// A bridge head's road is looked for once (Refl_Bridge_End).
			bool hit_found = false;
			vec2 hit_q1 = vec2(0.0, 0.0);
			vec3 hit_r1 = vec3(0.0, 0.0, 0.0);
			float hit_rk1 = -1.0;
			float hit_mode = -1.0;
			float hit_sfoot = 0.0;
			LOOP
			for (int i = 0; i < 18; ++i) {
				if ((!is_water && i >= 12) || o > reach || u_wfRefl.w < 0.0) {
					break;
				}
				vec2 q = vec2(mp.x, mp.y - o);
				if (q.y < 2.0 || q.x < 0.0 || q.x >= u_wfView.z) {
					break;
				}
				vec3 r = Refl_Raw(q);
				float rk = -1.0;
				BRANCH
				if (r.z > 0.5 && r.x - base > 1.5) {
					rk = Refl_Kind(q, r.y);
#ifndef WATERFX_BASIC
					if (rk > 4.5) {
						r.x = Hole_Lift(q);
					}
					// No unit on a wet high deck is mirrored in it: sprite units have no mirror copy there (tactical.cpp), so vehicles take none either.
					if (deck_top && Refl_Unit(q) > 0.5) {
						rk = -1.0;
					}
#endif
				}
				BRANCH
				if (rk > -0.5 && r.x - base > 2.5) {
					float gain = Refl_Raw(q + vec2(0.0, -2.0)).x - r.x;
#ifdef WATERFX_BASIC
					float mode = Refl_Mode(rk, gain);
#else
					float mode = (rk > 4.5 && rk < 5.5) ? 0.0 : Refl_Mode(rk, gain);
#endif
					if (rk > 1.5 && rk < 2.5 && mode > 1.5 && mode < 2.5 && !Sprite_Deck_Valid(q, r.x, base)) {
						mode = -1.0;
					}
					// f: rows the mirror image of this point lies above the pixel (0: on it). Going up the picture it rises
					// a row per row on an upright surface and falls a row per row on a level or flat-Z cliff one.
					float sfoot = base;
					BRANCH
					if (mode > 0.5 && mode < 1.5) {
						sfoot = Sprite_Foot(q, r.x, base);
					}
					float f = q.y + 2.0 * Refl_Lift(mode, r.x, base, sfoot) - ysum;
					float turn = (mode > 1.5 || (rk > 5.5 && abs(gain) <= 0.7)) ? -1.0 : 1.0;
#ifndef WATERFX_BASIC
					BRANCH
					if (mode > 2.5 && (level_tried || r.x - base <= DECK_CLEAR * u_wfProj.w)) {
						mode = -1.0;
					}
#endif
					if (mode > -0.5 && abs(f) <= reach && (mode > 1.5 || rk > 5.5 || f < 0.0)) {
						vec2 q1 = vec2(q.x, floor(q.y + turn * f + 0.5));
						vec3 r1 = (q1.y >= 2.0) ? Refl_Raw(q1) : vec3(0.0, 0.0, 0.0);
#ifndef WATERFX_BASIC
						BRANCH
						if (mode < 0.5 && r1.z > 0.5) {
							r1.x = Terrain_Lift(q1, r1);
						}
#endif
						float cover_y = -1.0;		// A unit drawn over the deck's pixel at q1: the row of the deck found under it.
#ifndef WATERFX_BASIC
						BRANCH
						if (mode > 1.5 && r1.z > 0.5 && Refl_Unit(q1) > 0.5) {
							cover_y = Refl_Deck_Under(q1, r.x);
							if (cover_y > -0.5) {
								r1 = vec3(r.x, r.y, 1.0);
							}
						}
#endif
						float f1 = q1.y + 2.0 * Refl_Lift(mode, r1.x, base, sfoot) - ysum;
						BRANCH
						if (r1.z > 0.5 && abs(f1) > u_wfRefl.w && q1.y + turn * f1 >= 2.0 && cover_y < -0.5) {
							q1.y = floor(q1.y + turn * f1 + 0.5);
							r1 = Refl_Raw(q1);
#ifndef WATERFX_BASIC
							BRANCH
							if (mode < 0.5 && r1.z > 0.5) {
								r1.x = Terrain_Lift(q1, r1);
							}
#endif
							f1 = q1.y + 2.0 * Refl_Lift(mode, r1.x, base, sfoot) - ysum;
						}
						BRANCH
						if (r1.z > 0.5 && abs(f1) <= u_wfRefl.w && r1.x - base > 2.5) {
							// The same kind of surface there: two rows up or down it gains what its mode gains.
							float rk1 = -1.0;
							float up = -1.0;
							float down = -1.0;
							BRANCH
							if (cover_y > -0.5) {
								// Under a unit: the deck found below it, level as the deck the candidate was.
								vec2 qc = vec2(q1.x, cover_y);
								rk1 = Refl_Kind_Geom(qc, Refl_Raw(qc).y);
								up = Refl_Mode(rk1, 0.0);
								down = up;
							} else {
								rk1 = Refl_Kind(q1, r1.y);
								up = Refl_Mode(rk1, Refl_Raw(q1 + vec2(0.0, -2.0)).x - r1.x);
								down = Refl_Mode(rk1, r1.x - Refl_Raw(q1 + vec2(0.0, 2.0)).x);
							}
#ifdef WATERFX_BASIC
							bool take = rk1 < 6.5 && abs(Refl_Family(rk1) - Refl_Family(rk)) < 0.5
								&& (abs(up - mode) < 0.5 || abs(down - mode) < 0.5);
							float take_mode = mode;
#else
							// Allow a bridge span (kind 2), bridge head (kind 3) and bridge road (kind 1) to join across level modes.
							bool bridge_join = mode > 1.5 && rk1 > 0.5 && rk1 < 3.5 && (up > 1.5 || down > 1.5);
							bool same_kind = abs(Refl_Family(rk1) - Refl_Family(rk)) < 0.5
								&& ((rk1 > 4.5 && rk1 < 5.5) || (rk > 4.5 && rk < 5.5) || abs(up - mode) < 0.5 || abs(down - mode) < 0.5);
							bool take = rk1 < 6.5 && (same_kind || bridge_join);
							float take_mode = (!same_kind && bridge_join) ? ((up > 1.5) ? up : down) : mode;
							BRANCH
							if (take && take_mode > 2.5) {
								if (mode > 2.5) {
									level_tried = true;
								}
								take = r1.x - base > DECK_CLEAR * u_wfProj.w && Refl_Bridge_End((cover_y > -0.5) ? vec2(q1.x, cover_y) : q1, r1.x);
							}
#endif
							if (take) {
								hit_found = true;
								hit_q1 = q1;
								hit_r1 = r1;
								hit_rk1 = rk1;
								hit_mode = take_mode;
								hit_sfoot = sfoot;
#ifndef WATERFX_BASIC
								// An upright sprite/voxel standing on an elevated bridge deck is occluded from the water surface below by the deck soffit.
								BRANCH
								if (take_mode > 0.5 && take_mode < 1.5) {
									vec2 under = vec2(q1.x, q1.y + floor(max(r1.x - sfoot, 0.0) * 0.75 + 0.5) + 2.0);
									vec3 r0 = Refl_Raw(under);
									float rk0 = (r0.z > 0.5 && r0.x > base + DECK_CLEAR * u_wfProj.w) ? Refl_Kind(under, r0.y) : -1.0;
									if (!(rk0 > 1.5 && rk0 < 3.5 && Deck_At(under, r0.x) > 0.5 && sfoot >= r0.x - 2.0 && Sprite_Deck_Valid(under, r0.x, base))) {
										rk0 = -1.0;
										LOOP
										for (int dy = 1; dy <= 8; ++dy) {
											vec2 pu = vec2(q1.x, q1.y + float(dy) * 4.0);
											if (pu.y >= u_wfView.w - 2.0) {
												break;
											}
											vec3 pr = Refl_Raw(pu);
											if (pr.z > 0.5 && pr.x <= r1.x + 1.5 && pr.x > base + DECK_CLEAR * u_wfProj.w) {
												float pk = Refl_Kind(pu, pr.y);
												if (pk > 1.5 && pk < 3.5 && abs(Refl_Raw(pu + vec2(0.0, 2.0)).x - pr.x) < 0.7 && Sprite_Deck_Valid(pu, pr.x, base)) {
													under = pu;
													r0 = pr;
													rk0 = pk;
													break;
												}
											}
										}
									}
									if (rk0 > 1.5 && rk0 < 3.5 && Deck_At(under, r0.x) > 0.5 && r1.x >= r0.x - 2.0 && Sprite_Deck_Valid(under, r0.x, base)) {
										hit_q1 = under;
										hit_r1 = r0;
										hit_rk1 = rk0;
										hit_mode = 2.0;
									}
								}
								// A flat part of a lit vehicle can also be classified as a level sprite.
								// The same on a steel truss, which the search does not take: its image is a picture of its own (the mirror copies).
								BRANCH
								if (hit_mode > 0.5 && (hit_mode < 1.5 || Refl_Unit(q1) > 0.5)) {
									LOOP
									for (int dt = 1; dt <= 8; ++dt) {
										vec2 pt = vec2(q1.x, q1.y + float(dt) * 4.0);
										if (pt.y >= u_wfView.w - 2.0) {
											break;
										}
										if (Refl_Truss(pt, r1.x, base) > 0.5) {
											hit_found = false;
											break;
										}
									}
								}
#endif
								break;
							}
						}
					}
				}
				o = floor(o * (is_water ? 1.30 : 1.45)) + 1.0;
			}
			BRANCH
			if (hit_found) {
				vec2 hq = hit_q1;
				float deckt = -1.0;		// -1 no deck; 0 its side face .. 1 its underside.
#ifndef WATERFX_BASIC
				vec3 deck = vec3(0.0, 0.0, 0.0);
				BRANCH
				if (hit_rk1 > 4.5 && hit_rk1 < 5.5) {
					hq = Refl_Opening(hit_q1);
				} else if (hit_mode > 1.5 && hit_r1.x - base > DECK_CLEAR * u_wfProj.w) {
					deck = Refl_Deck(hit_q1, hit_r1.x);
					// The side face's foot and the underside's edge meet softly over a few rows, not on a hard line.
					float side = DECK_SIDE * u_wfProj.w;
					deckt = smoothstep(side - 3.0, side + 3.0, deck.x);
					hq = (deckt < 0.5) ? vec2(hit_q1.x, deck.y) : hit_q1;
				}
#endif
				// An upright point's image runs up as it goes down, a level one's along with it.
				vec2 huv = (hq + 0.5 + vec2(fine.x - mp.x, (hit_mode > 1.5) ? fine.y - mp.y : mp.y - fine.y)) / u_wfView.zw;
				// A level sprite that is no deck shows its top, darker; a deck its side face or its underside (Refl_Deck).
				seen = texture2DLod(s_wfColor, huv, 0.0).rgb * ((hit_mode > 1.5) ? 0.6 : 1.0);
				dbg = 1.0;
#ifndef WATERFX_BASIC
				BRANCH
				if (deckt > -0.5) {
					vec3 sidec = Deck_Side_Colour(vec2(hit_q1.x, deck.y), hit_r1.x);
					if (hit_mode > 2.5) {
						vec2 sp = vec2(hit_q1.x, deck.y);
						if (Refl_Kind_Geom(sp, Refl_Raw(sp).y) < 1.5) {
							sidec *= 0.6;
						}
					}
					vec3 under = sidec;
					BRANCH
					if (deckt > 0.001) {
						under = Refl_Soffit(hit_q1, hit_r1.x, deck.z);
					}
					seen = mix(sidec, under, deckt);
					dbg = (hit_mode > 2.5) ? 4.0 : ((deckt > 0.5) ? 3.0 : 2.0);
				}
#endif
				BRANCH
				if (scatter > 0.0 && deckt < 0.001) {
					// Ice: the image is blurred, the more the higher the point stands over the ice (a deck's underside is plain).
					float rb = scatter * (1.0 + 2.0 * clamp((mp.y - hit_q1.y) / reach, 0.0, 1.0));
					vec2 tx = 1.0 / u_wfView.zw;
					seen = (seen * 2.0
						+ texture2DLod(s_wfColor, huv + vec2(rb, 0.0) * tx, 0.0).rgb
						+ texture2DLod(s_wfColor, huv - vec2(rb, 0.0) * tx, 0.0).rgb
						+ texture2DLod(s_wfColor, huv + vec2(0.5 * rb, 0.6 * rb) * tx, 0.0).rgb
						+ texture2DLod(s_wfColor, huv + vec2(-0.5 * rb, 0.6 * rb) * tx, 0.0).rgb
						+ texture2DLod(s_wfColor, huv + vec2(0.5 * rb, -0.6 * rb) * tx, 0.0).rgb
						+ texture2DLod(s_wfColor, huv + vec2(-0.5 * rb, -0.6 * rb) * tx, 0.0).rgb) * (1.0 / 8.0);
				}
				// Faded smoothly toward the far end of the reach and below the top of the shown view; nothing from under shroud.
				hit = (1.0 - smoothstep(u_wfPuddle2.w * reach, reach, mp.y - hit_q1.y)) * smoothstep(u_wfRefl6.y + 2.0, u_wfRefl6.y + u_wfOcc.y, hq.y)
					* smoothstep(0.1, 0.9, texture2DLod(s_wfLight, huv, 0.0).r);
				face = vec3(hit_q1, (hit_mode < 0.5 && hit_rk1 < 5.5) ? hit_r1.x : -1.0e6);
			}
			BRANCH
			if (hit > 0.0 && u_wfRefl6.x > 0.0) {
				BRANCH
				if (face.z > -1.0e5) {
					/*
					 * The far end of a terrain face's image: its top edge (a cliff's, a fall's) runs along the cells, so the image
					 * fades out over the last rows below it instead of ending in a straight cut, however bright the face is (the
					 * falls, or a lamp, a glow or a blast lighting it). Up a face the lift rises a row per row; above its top it stops
					 * (a plateau keeps its lift), so the lift gained 4 and 12 rows up says how many rows of face are left.
					 */
					vec3 u4 = (face.y >= 6.0) ? Refl_Raw(face.xy - vec2(0.0, 4.0)) : vec3(0.0, 0.0, 0.0);
					vec3 u12 = (face.y >= 14.0) ? Refl_Raw(face.xy - vec2(0.0, 12.0)) : vec3(0.0, 0.0, 0.0);
					float e4 = (u4.z > 0.5) ? clamp(u4.x - face.z, 0.0, 4.0) : 0.0;
					float e12 = (u12.z > 0.5) ? clamp(u12.x - face.z, 0.0, 12.0) : 0.0;
					// On a sloping wall the short probe alternates between three and four rows of lift.
					// Crossfade to the long probe while the face continues, keeping the plateau edge soft.
					float rows = mix(e4, max(e4, e12), smoothstep(1.0, 3.0, e4));
					hit *= smoothstep(0.0, u_wfRefl6.x, rows);
				} else if (hit_mode > 0.5 && hit_mode < 1.5 && hit_sfoot > base + 2.5 && u_wfOcc.w > 0.5) {
					// A sprite set back on a high cliff plateau fades near the plateau edge instead of floating detached below the cliff fade.
					vec2 foot_q = vec2(hit_q1.x, hit_q1.y + 0.75 * (hit_r1.x - hit_sfoot));
					BRANCH
					if (Occ_Ground(foot_q, hit_sfoot, base) > base + 2.5) {
						vec3 f4 = (foot_q.y + 4.0 < u_wfView.w) ? Refl_Raw(foot_q + vec2(0.0, 4.0)) : vec3(0.0, 0.0, 0.0);
						vec3 f12 = (foot_q.y + 12.0 < u_wfView.w) ? Refl_Raw(foot_q + vec2(0.0, 12.0)) : vec3(0.0, 0.0, 0.0);
						if (f4.z > 0.5 && f4.x <= hit_sfoot + 1.5) {
							float d4 = clamp(hit_sfoot - f4.x, 0.0, 4.0);
							float d12 = (f12.z > 0.5) ? clamp(hit_sfoot - f12.x, 0.0, 12.0) : 0.0;
							hit *= smoothstep(0.0, u_wfRefl6.x, max(d4, d12));
						}
					}
				}
			}
			vec4 copy = vec4(0.0, 0.0, 0.0, 0.0);
			bool in_front = false;		// What the search found stands nearer than the bridge whose copy this is.
			BRANCH
			// The mirror copies are drawn for the ground and the water; on a high deck the copies of what stands below it would show.
			if (u_wfRefl4.x > 0.5 && !deck_top) {
				vec2 muv = (fine + 0.5) / u_wfView.zw;
#ifndef WATERFX_BASIC
				BRANCH
				if (u_wfRefl4.x > 1.5) {
					// Where a pier meets the water the waves do not lift its image off it.
					vec2 still = (at + 0.5) / u_wfView.zw;
					float foot = Bridge_Row(still);
					if (ground_row - foot < 5.0 && foot > Bridge_Row(muv) + 1.0) {
						muv = still;
					}
				}
#endif
				copy = texture2DLod(s_wfMirror, muv, 0.0);
				BRANCH
				if (scatter > 0.0 && copy.a > 0.003) {
					vec2 mt = scatter / u_wfView.zw;
					copy = (copy * 2.0 + texture2DLod(s_wfMirror, muv + vec2(mt.x, 0.0), 0.0) + texture2DLod(s_wfMirror, muv - vec2(mt.x, 0.0), 0.0)
						+ texture2DLod(s_wfMirror, muv + vec2(0.0, mt.y), 0.0) + texture2DLod(s_wfMirror, muv - vec2(0.0, mt.y), 0.0)) * (1.0 / 6.0);
				}
#ifndef WATERFX_BASIC
				BRANCH
				if (u_wfRefl4.x > 1.5 && copy.a > 0.003) {
					float row = 0.0;
					copy = Bridge_Copy(copy, muv, base, ysum, mp.x, mp.y, reach, on_model, row);
					in_front = hit_found && 0.5 * (ysum + hit_q1.y) > row + 1.0;
				}
#endif
			}
			vec4 found = vec4(seen * hit, hit);
			vec4 image = in_front ? found + copy * (1.0 - hit) : copy + found * (1.0 - copy.a);
			col = image.rgb * share;
			k = image.a * share;
			if (is_water && k > 0.004) {
				vec3 refl_rgb = col / k;
				float rmax = max(refl_rgb.r, max(refl_rgb.g, refl_rgb.b));
				float rmin = min(refl_rgb.r, min(refl_rgb.g, refl_rgb.b));
				float rsat = rmax - rmin;
				float neon_k = clamp(u_wfRefl6.w * smoothstep(0.14, 0.36, rsat) * smoothstep(0.20, 0.55, rmax), 0.0, 1.0);
				vec3 water_tint = clamp(vec3(0.45, 0.45, 0.45) + 0.85 * under.rgb, vec3(0.35, 0.35, 0.35), vec3(1.12, 1.12, 1.12));
				refl_rgb = mix(refl_rgb, refl_rgb * water_tint, 0.34 * (1.0 - 0.75 * neon_k));
				float refl_lum = dot(refl_rgb, vec3(0.299, 0.587, 0.114));
				refl_rgb = mix(refl_rgb, mix(refl_rgb, under.rgb * 1.15 + refl_rgb * 0.45, 0.35), smoothstep(0.45, 1.0, refl_lum) * 0.42 * (1.0 - neon_k));
				// Sun- and moon-lit glints add over reflected banks rather than being extinguished by dark wall reflections.
				float under_lum = dot(under.rgb, vec3(0.299, 0.587, 0.114));
				k *= mix(1.0, 0.45, smoothstep(0.24, 0.62, under_lum) * (1.0 - neon_k));
				col = min(refl_rgb * (k * (1.0 + 0.65 * neon_k)), vec3(1.0, 1.0, 1.0));
				k = min(k * (1.0 + 0.35 * neon_k), 0.88);
			} else if (is_pave && u_wfRefl6.w > 0.001 && k > 0.004) {
				vec3 refl_rgb = col / k;
				float rmax = max(refl_rgb.r, max(refl_rgb.g, refl_rgb.b));
				float rmin = min(refl_rgb.r, min(refl_rgb.g, refl_rgb.b));
				float rsat = rmax - rmin;
				float neon_k = clamp(u_wfRefl6.w * smoothstep(0.14, 0.36, rsat) * smoothstep(0.20, 0.55, rmax), 0.0, 1.0);
				float bright_k = clamp(u_wfRefl6.w * smoothstep(0.55, 0.90, rmax) * 0.45, 0.0, 0.45);
				float punch = max(neon_k, bright_k);
				col = min(refl_rgb * (k * (1.0 + 1.10 * punch)), vec3(1.0, 1.0, 1.0));
				k = min(k * (1.0 + 0.45 * punch), 0.85);
			}
		}
#ifndef WATERFX_BASIC
		if (rdbg) {
			if (share < 0.004) {
				discard;
			}
			// Bench only ([Benchmark] ReflectDebug=3): what each mirroring pixel took. Black nothing, grey a hit, blue a deck's side
			// face, green its underside, magenta a bridge head's road taken as the deck; brighter the more of it shows.
			vec3 dc = (dbg < 0.5) ? vec3(0.0, 0.0, 0.0) : ((dbg < 1.5) ? vec3(0.5, 0.5, 0.5) : ((dbg < 2.5) ? vec3(0.1, 0.3, 1.0)
				: ((dbg < 3.5) ? vec3(0.1, 1.0, 0.2) : vec3(1.0, 0.1, 1.0))));
			gl_FragColor = vec4(dc * (0.25 + 0.75 * clamp(k / max(share, 0.004), 0.0, 1.0)), 0.0);
			return;
		}
#endif
		if (k < 0.004) {
			discard;
		}
		gl_FragColor = vec4(col, 1.0 - k);
	}
#ifndef WATERFX_BASIC
	else
#endif
#endif
#ifndef WATERFX_BASIC
	{
		/*
		 * Waterfall mist: a puff of spray, the ragged wisp a mist bank is drawn with (fs_weather.sc kind 8: a noise-bent
		 * outline, nothing past 0.92 of its reach), lumpier inside, its noise churning slowly on the game clock. A puff stands
		 * like a sprite at its ground row over the pool: the falls behind it are veiled, and whatever stands nearer than
		 * both that row and the pool under the pixel (a cliff in front, a unit) thins it out. That test is taken at the pixel
		 * and at four points a third of the puff away and averaged, so a terrace edge in front softens the puff over a third
		 * of its size instead of cutting it along the edge.
		 */
		vec2 p = v_texcoord0;
		vec2 rad = v_color0.xy;		// The puff's radii, px.
		float irr = u_wfMist2.z;
		vec2 q = p * 1.6 + vec2(v_texcoord1.y * 17.13, v_texcoord1.y * 5.71) + vec2(t * u_wfMist2.w, -t * u_wfMist2.w * 0.6);
		float n = 0.6 * Wc_Noise(q) + 0.4 * Wc_Noise(q * 2.3 + vec2(7.1, 7.1));
		float r = length(p) * (1.0 - irr * (2.0 * n - 1.0) * 0.7);
		float a = (1.0 - smoothstep(0.0, 1.0, r)) * smoothstep(0.15, 0.75, n) * 1.6;
		a = min(a, 1.0) * (1.0 - smoothstep(0.55, 0.98, length(p)));
		float dens = a * v_color0.a * u_wfMist2.y * vis;
		if (dens < 0.002) {
			discard;
		}
		vec2 texel = 1.0 / u_wfView.zw;
		vec2 off = vec2(rad.x, rad.x * 0.5) * 0.33;
		float clear = 2.0 * (1.0 - smoothstep(8.0, 40.0, ground_row - max(v_texcoord1.z, at.y + v_texcoord1.w)));
		for (int i = 0; i < 4; i++) {
			vec2 o = off * vec2((i == 0 || i == 2) ? 1.0 : -1.0, (i < 2) ? 1.0 : -1.0);
			float dk = texture2DLod(s_wfDepth, uv + o * texel, 0.0).r;
			float gr = 32768.0 + u_wfProj.z - floor(dk * 65535.0 + 0.125);
			float nr = (dk >= 0.9999995) ? -1.0e4 : gr - max(v_texcoord1.z, at.y + o.y + v_texcoord1.w);
			clear += 1.0 - smoothstep(8.0, 40.0, nr);
		}
		dens *= clear * (1.0 / 6.0);
		if (dens < 0.002) {
			discard;
		}
		/*
		 * Lit by the hour and by what lights the picture around the puff (lamps, flashes), as the mist over water is. The
		 * light is taken over the whole puff (its centre and eight points half its size away), the same for every pixel of
		 * it, so a shadow's edge or a terrace's edge under the puff is not printed into the mist.
		 */
		vec2 centre = at + 0.5 - p * rad;
		vec3 scene = texture2DLod(s_wfColor, centre * texel, 0.0).rgb;
		for (int j = 0; j < 8; j++) {
			float ang = float(j) * 0.7853982;
			vec2 o = vec2(cos(ang), sin(ang)) * rad * 0.5;
			scene += texture2DLod(s_wfColor, (centre + o) * texel, 0.0).rgb;
		}
		scene *= 1.0 / 9.0;
		float lit = clamp(dot(scene, vec3(0.299, 0.587, 0.114)) * 3.0, 0.0, 1.0);
		// v_color0.b: 1 spray, 0 the steam over liquid Tiberium.
		vec3 tint = mix(mix(vec3(0.74, 0.86, 0.42), vec3(0.24, 0.36, 0.10), u_wfMist2.x), mix(vec3(0.80, 0.84, 0.88), vec3(0.20, 0.24, 0.30), u_wfMist2.x), v_color0.b);
		vec3 col = min(tint * (0.45 + 0.4 * lit) + scene * 0.3, vec3(1.0, 1.0, 1.0));
		dens = min(dens, 0.85);
		gl_FragColor = vec4(col * dens, 1.0 - dens);
	}
#endif
#endif
}
