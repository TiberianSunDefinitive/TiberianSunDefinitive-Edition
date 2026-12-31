$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "water_common.sh"
#include "viewgrid.sh"

#ifdef WORLDLIGHT_SOFT_ONLY
#ifndef WORLDLIGHT_NO_FACE
#define WORLDLIGHT_NO_FACE 1
#endif
#endif

/*
 * GPU world view light pass (gpulight.cpp, docs/gpu_lighting.md). One quad per 64 x 64 pixel
 * tile, drawn on the scene target over the world target with the screen blend (ONE,
 * INV_SRC_COLOR): dst + src (1 - dst). v_texcoord1.x = the tile's first index entry, .y = how
 * many lights it holds.
 *
 * Each pixel's world position comes from the world depth target: the depth key is
 * 0x8000 - ground row + bias (the terrain and every upright sprite that writes depth hold the
 * ground row they stand on), so the ground row gives the ground position (iso inverse) and the
 * rows the pixel sits above it give its height. Units and infantry write no depth, except GPU
 * voxel vehicles (ground row less a third of the height; docs/gpu_voxels.md section 10): their
 * pixels are marked in the world target's alpha by the sprite pass, and the mark wins, except
 * on vehicles lit per pixel (u_wlVox below), whose position is rebuilt from their own lift.
 *
 * Lights (four RGBA32F texels each in s_wlData; kind + 8 x flags in t0.w):
 *   POINT  t0 xyz centre (leptons), t1 rgb peak and reach, t2.x vertical factor,
 *          t3 xyz the old screen glow (view pixels: centre, half width) for marked pixels;
 *          flag 64 (a lamp panel's pool): t3.xy the way the panel faces (ground unit vector).
 *   DISC   t2.x evenly lit share of the reach, then a smooth rim (light tower pool);
 *          the lamp at t3.xy, height t2.y, the cone's apex t3.z (the disc is the cross-section at
 *          t0.z of the cone from the apex); shadows (flag 4) on the tower map (s_wlOcc G), clear
 *          radius t2.z: to the apex for the ground, roofs and bounce, to the lamp for faces.
 *   POOL   t0 pool centre, t2 lamp xyz and the cut along the beam, t3 beam direction and slope,
 *          t3.w where the beam's lower edge meets the ground (no light nearer the lamp).
 *   FLARE  t0 view pixel of the lamp and the ground row of its structure's front corner,
 *          t1.w radius in pixels; flag 2 adds the horizontal streak.
 * Lights combine as repeated screen blends do: 1 - product of (1 - a).
 * u_wlMode.x: 0 the WORLD list (marked pixels are left to the per-object light),
 *             1 the FLASH list (marked pixels take the old screen ellipse).
 * u_wlMode.y: 0 screen output (blended on the scene), 1 energy output for the simulated HDR
 *             (gpulight.cpp): E = sum of -ln(1 - min(a, u_wlMode.z)), written to a float target.
 * u_wlMode.w: bench only (gpulight.h GpuLight_Set_Debug): 1 shows how each pixel near a tower pool is placed
 *             (red: on a low wall's box, green: the height taken above its foot, blue: 0.5 ground, 1 on a box).
 *
 * Shadows (flag 4, POINT and POOL): the ray from the pixel's world position to the light's
 * source is sampled against the occluder height map s_wlOcc (per map cell: ground height, or a
 * visible structure's top; bilinear; G: the tower beams' copy). Where the map stands above the
 * ray the light is shaded, softly (smoothstep over a band that widens with distance from the
 * pixel). No occluder within the light's clear radius counts (its own structure). Values:
 * gpulight.h GpuLightLook.
 */
SAMPLER2D(s_wlData, 0);
SAMPLER2D(s_wlDepth, 1);
SAMPLER2D(s_wlColor, 2);
SAMPLER2D(s_wlOcc, 3);
uniform vec4 u_wlView;	// xy: the world target's top left in frame pixels, zw: its size.
uniform vec4 u_wlProj;	// x TacPixelX, y TacPixelY, z depth bias, w screen pixels per lepton of height.
uniform vec4 u_wlData;	// x 1 / data width, y 1 / data height, z data width, w first index texel.
uniform vec4 u_wlMode;
uniform vec4 u_wlOcc;	// x 1 / (256 x map width), y 1 / (256 x map height), z leptons per unit, w shadows on.
uniform vec4 u_wlShad;	// x start, y step, z bias, w soft band (leptons).
uniform vec4 u_wlShad2;	// x soft band growth per lepton, y least traced weight, z shadow depth, w most steps.
// Water reflections (gputerrain.h GpuWaterLook, docs/gpu_water_stealth.md section 3.5): x
// unused, y strength per unit of a light's weight, z unused, w on. Water pixels are
// the ones the terrain pass marked with a tiny world alpha (WATER_MARK) whose height is the
// ground's there (occluder map), so a bridge, a structure or a unit over water never glints.
// Each light is reflected on the same moving wave surface the terrain pass draws (water_common.sh):
// u_wlWave[0] clock, wind x, wind y, falling rain; [1] wave A; [2] wave B; [3] rain roughness,
// ring slope, ring density, specular power; [4] ring cell, ring radius, ring rate, light lift.
uniform vec4 u_wlWater;
uniform vec4 u_wlWave[5];
// Sea state (fs_gputerrain.sc u_sea): [0] extra wave time, sea state, chop wave number, chop height;
// [1] chop stretch, chop speed, gust patchiness, body class low; [2] body class high, river share,
// body texture present (0: every pixel open water), wave A and B height gain; [3] wave A and B height
// share on the smallest water (the body class 0 .. 1 is the blue channel of the flow beside s_wlField, as in the terrain pass).
uniform vec4 u_wlSea[4];
// Displaced water as the terrain pass reads it (fs_gputerrain.sc u_waterDisp).
SAMPLER2D(s_wlDisp, 8);
uniform vec4 u_wlDisp;
// Rain puddles in craters (docs/gpu_weather_surfaces.md section 9): x reflection per unit of a
// light's weight (times the wetness; 0 off), y puddle threshold, z edge, w unused. The puddle
// shape is the crater field (s_wlField alpha) as fs_waterfx.sc draws it.
uniform vec4 u_wlPuddle;
SAMPLER2D(s_wlField, 5);
// Wet pavement (gputerrain.h GpuSurfaceLook PAVE_LIGHT*, docs/gpu_weather_surfaces.md section 2):
// x reflection per unit of a light's weight (already times the wetness; 0 off), y its even
// share, z puddle patch wave number (as the terrain pass), w patch gain (stronger in falling rain).
// Wet pavement pixels carry their own small world alpha (PAVE_MARK) and pass the same height test
// as water.
uniform vec4 u_wlPave;
/*
 * Unit shadows from lights (gpulight.h GpuLightCaster, GpuLightLook CAST_*; WORLD list only).
 * v_texcoord1.zw: the tile's first caster entry and count. Entries hold (light, caster) pairs,
 * sorted by light, so they are walked alongside the light loop (lights come in index order).
 * A caster (four texels from u_wlCast.x + 4 x caster):
 *   c0 xyz the unit's drawn centre (leptons), w its light;  c1 xyz the light's shadow source,
 *   w strength;  c2 OUTLINE: the image's place and size in the 8-bit sprite atlas (s_wlAtlas),
 *   ELLIPSE: half width and height (leptons);  c3 xy the image's top left (view pixels),
 *   z the longest shadow (leptons), w the shape (0 outline, 1 ellipse).
 * The outline stands upright through the unit's centre, across the light's ground direction;
 * the ray from the pixel to the source crosses it at (u across, h up), which picks the image
 * pixel at the unit's screen point + (u x 24/256 x sqrt 2, -h x pixels per lepton of height).
 * Only that light's weight at the pixel is reduced: nothing goes below the unlit picture.
 * u_wlCast: x first caster texel, y first entry texel, z on, w 1 / atlas size.
 * u_wlCast2: x outline blur (image px), y its growth per lepton from the unit, z ellipse edge
 * share, w the share of the light a full shadow removes.
 */
SAMPLER2D(s_wlAtlas, 4);
uniform vec4 u_wlCast;
uniform vec4 u_wlCast2;
/*
 * Side and height on buildings (gpulight.h GpuLightLook BLD_*; no face map, no roof or wall
 * classification). v_color0.xy: the tile's first building entry and count. A building (seven
 * texels from u_wlBld.x + 7 x building):
 *   b0 x the footprint's centre across the screen (lat, leptons), y its half width there,
 *      z the view row of its front corner at its base, w rows from there to its art top;
 *   b1 lat range and depth range (dep = (X + Y) / sqrt 2) a pixel must lie in to belong to it;
 *   b2 x base height, yzw its screen box left, right, top;  b3 x depth centre, y art height,
 *      z screen box bottom, w half the footprint's X extent (its Y extent follows from b0.y);
 *   b4 x the depth key its body wrote less the z-shape byte (0: not known; -1: never identified), yz the view pixel of the
 *      z-shape's first byte, w its body box's height;  b5 the body box (x0, y0, x1, y1, leptons): the
 *      foundation less its flat pad cells;  b6 x the first texel of its roof heights per view column (four a texel,
 *      above the base; -1 none), y the view ray X - Y of the first column, z their count.
 * A pixel whose depth key is the one a building's body wrote there (key = b4.x - z-shape byte at
 * (at.y - b4.z) x width + at.x - b4.y, the sprite pass's own lookup) belongs to that building, unless
 * its key reads as flat ground on that building's base; of two such buildings, the one whose body box
 * its view ray meets. A building whose body handed in no key (b4.x 0: drawn without the z-shape) owns, when no key
 * matches, a structure pixel inside its screen box, not flat, whose view ray meets its body box.
 * Any other pixel takes the building whose ranges hold it with the nearest front; the shading uses only
 * its screen column and row against that building's own numbers, so every sprite of the building
 * (body, overlays, damage frames) sees one continuous field: no seams. It fades out over
 * u_wlBld.z pixels at the box and on pixels at ground level (elevation over the base,
 * u_wlBld2.w .. u_wlBld.w), and is never applied to unit pixels (marked).
 * u_wlBld:  x first record texel, y first entry texel, z edge fade (0: off), w full elevation.
 * u_wlBld2: x side strength, y side distance (half widths), z height strength, w elevation start.
 */
uniform vec4 u_wlBld;
uniform vec4 u_wlBld2;
// The shared building z-shape's bytes (gpulight.h GpuLight_Set_Building_Body); u_wlZShape: x width, y height, z on.
SAMPLER2D(s_wlZShape, 7);
uniform vec4 u_wlZShape;
/*
 * Material (gpumaterial.h GpuMaterialLook, docs/gpu_material_maps.md 3 and 4): s_wlGeom is the
 * partial G-buffer (R, G normal x, y as 128 + 127 n; B ground: depth key low byte, sprites: AO
 * high nibble | spec low nibble; A material id x 32 + emissive; id 7, a smudge decal: R, G are a
 * ground-axes normal, B still the terrain's key, A's low bits the AO, read as ground with its own strengths). Only the added light of each
 * light is shaped (its weight w); with no light nothing changes, and a flat normal (ground facing
 * up, a sprite facing the viewer) with full AO and no spec gives a factor of exactly 1.
 *   u_wlMat[0] x on, wrap, floor, peak            [1] ground strength, ground floor, ground peak, spec power
 *   u_wlMat[2] x spec most, y extra spec gain (0), z smudge AO strength, w smudge normal strength
 *   u_wlMat[4].w, u_wlMat[5].w   how far lamp posts light what stands up (Panel_Side): at most, leptons, and times their pool's reach; 0: they
 *               give structures and objects a softened share of the pool
 *   u_wlMat[3 + m - 2] per sprite material m = 2 structure, 3 infantry, 4 object:
 *               normal strength (x gain), AO strength, spec strength, unused; structures: w the share of a
 *               lamp flare's weight an emissive pixel loses (building glow, docs/gpu_material_maps.md 13)
 */
SAMPLER2D(s_wlGeom, 6);
uniform vec4 u_wlMat[6];
/*
 * Vehicles lit per pixel (gpulight.h GpuLightLook VOX_*, docs/gpu_lighting.md section 18): a pixel
 * whose world alpha is the VOX_MARK and whose G-buffer holds material 5 (r the voxel's normal code,
 * g/b its lift, written by the sprites' material pass) is lit by the WORLD list from its own
 * position and normal instead of per object; the FLASH list treats it as any unit pixel.
 *   u_wlVox[0] x on, gain (VOX_GAIN), object gain (VOX_OBJ_GAIN), depth units nearer (GPU_VOXEL_DEPTH_NEAR)
 *   u_wlVox[1] direction wrap, floor, peak, 1 when every non-lamp point light blends like the tower pools (Light blending Overlay or Light map)
 *   u_wlVox[2] the voxel view's up axis (cos, sin of its elevation), the mark (0 .. 255), unused
 */
uniform vec4 u_wlVox[3];
/*
 * Tower pools and lamp panel pools multiply the colour under them (gpulight.h GpuLightLook POOL_*): x the share of a
 * pool's light that is a multiple of the pixel's own colour (the rest is the screen add), y that
 * multiple per unit of the light, z the ground luminance below which the multiple grows (dark ground
 * still shows a pool), w its largest growth.
 */
uniform vec4 u_wlPool;
/*
 * A tower's beam on what stands in it (gpulight.h GpuLightLook TOWER_*): x the share a surface
 * squarely facing the lamp takes, y the share of a surface whose facing is unknown, z the most a
 * surface nearer the lamp than the pool gains (inverse square), w the largest gap (X + Y, leptons)
 * between a footprint box hit and the point the depth key gives that still places a pixel on the
 * box (0: the beam lights only the ground and the foot of things, as before).
 * u_wlTower2 (TOWER_SPILL*): x the share of the lit ground in front of a face it takes at its foot (bounce),
 * y that share's factor at the body box's top, z how far in front the ground is read (leptons), w the tower
 * beams' occluder map (s_wlOcc G: structures on their body cells only, as high as their art) is there.
 */
uniform vec4 u_wlTower;
uniform vec4 u_wlTower2;
/*
 * Lamp light (gpulight.h GpuLightLook LAMP_*): a POINT light with GPU_LIGHT_LAMP stands just in front of a lamp
 * on structure art and lights the ground, units and trees, not building bodies. A building's body takes its key
 * light (also GPU_LIGHT_LAMP_KEY; t3.xy hold the footprint centre, lat and dep, as the building records do) in
 * screen space, the frame the maps are baked in: the falloff over the screen distance to the light and the
 * baked normal, averaged over a 5 x 5 texel box, against the direction to a light standing off the surface,
 * plus an even fill over the body.
 *   u_wlLamp[0] x standoff (share of the reach), y share on a surface turned away, z on one facing it, w extra on emissive pixels
 *   u_wlLamp[1] x AO share, y wrap of N.L, z screen pixels per lepton of ground radius, w fill share
 *   u_wlLamp[2] x night headroom of the ground and terrain objects, y of structures and units (drawn with the
 *               night floor), z the most of the headroom lamp light may fill (LAMP_LIFT_MAX), w texels between
 *               the normal taps
 *   u_wlLamp[3] xyz per channel, daylight tint over the tint drawn now (multiplies the headroom), w unused
 * On the WORLD list lamp lights are summed apart, softly capped (cap x (1 - exp(-S / cap))) and multiply the
 * pixel's colour toward its daylight colour, never past it, instead of the screen add.
 */
uniform vec4 u_wlLamp[4];
/*
 * x, y: a structure-material pixel this many leptons or less above its building's base is flat ground (a bib), from
 * this many on body (gpulight.h BLD_FLAT_LO, BLD_FLAT_HI); z: the share of a lamp panel's pool (POINT with
 * GPU_LIGHT_PANEL) thrown behind the panel (PANEL_BACK); w: view rows each side of a body box roof's front edge over
 * which the roof and face rules of a tower beam are blended (ROOF_EDGE_ROWS).
 */
uniform vec4 u_wlLook;
/*
 * Low walls (gpulight.h GpuLightLook LOW_WALL_*): the occluder map's A holds, per cell, the height of a wall overlay or
 * wall-like structure standing on it (0 none). x: 1 when it is there, y the tallest such wall (leptons), z, w how far
 * behind and in front of its cell (X + Y, leptons) such a pixel's depth key may place the foot of its art.
 */
uniform vec4 u_wlLow;

/*
 * What the screen blend must add for a tower pool's light a (colour x weight) on the pixel colour c.
 * ref is the luminance of the ground around the pixel, not of the pixel itself: a gain from the
 * pixel's own luminance lifts a dark crevice as much as bright rock and flattens the relief again.
 */
vec3 Pool_Add(vec3 a, vec3 c, float ref)
{
	float lum = max(ref, 0.05);
	float g = u_wlPool.y * clamp(u_wlPool.z / lum, 1.0, u_wlPool.w);
	vec3 head = max(vec3(1.0, 1.0, 1.0) - c, vec3(1.0e-3, 1.0e-3, 1.0e-3));
	// Smooth headroom compression: linear below half headroom, smoothly approaching 1.0 above it without a fixed 0.8 flat-top.
	vec3 x = max(c * g * a, vec3(0.0, 0.0, 0.0)) / head;
	vec3 y = mix(x, 0.5 + 0.5 * (vec3(1.0, 1.0, 1.0) - exp(-2.0 * max(x - 0.5, vec3(0.0, 0.0, 0.0)))), step(vec3(0.5, 0.5, 0.5), x));
	vec3 m = clamp(y, 0.0, 1.0);
	return mix(a, m, u_wlPool.x);
}

/*
 * Multiplicative ground tint for GALITE street-lamp pools (GPU_LIGHT_PANEL):
 * tints the underlying terrain/surface colour directly (cancelling screen-blend (1 - own) headroom
 * via scalar luma so dark crevices stay dark, soil/snow grain stays crisp, and grey roofs never skew
 * green, with zero 12px neighbor halo).
 */
vec3 Panel_Tint(vec3 a, vec3 c, float mat_id, float em)
{
	float own = dot(c, vec3(0.299, 0.587, 0.114));
	float head = max(1.0 - own, 0.18);
	float em_damp = (mat_id > 1.5 && mat_id < 2.5) ? (1.0 - 0.55 * em) : 1.0;
	float g = 2.45 * u_wlPool.y * mix(1.0, 0.88, step(1.5, mat_id)) * em_damp;
	vec3 mult_term = (max(c, vec3(0.0, 0.0, 0.0)) * g * a) / head;
	vec3 veil_term = 0.035 * a;
	float mult_share = clamp(u_wlPool.x / 0.75, 0.0, 1.0);
	vec3 x = mix(a, mult_term + veil_term, mult_share);
	return x / (vec3(1.0, 1.0, 1.0) + 0.72 * x);
}

#ifndef WORLDLIGHT_SOFT_ONLY
/*
 * Diffused street-lamp downlight (GPU_LIGHT_PANEL): wide feathered 9x9-cell bell with subtle
 * forward overhang bias when dir is set (GALITE arms) or centered beneath src (INGALITE).
 */
float Panel_Weight(vec3 p, vec3 src, vec2 dir, float reach, float kz, float ground_inc)
{
	vec3 d = p - src;
	vec3 ds = vec3(d.x, d.y, d.z * kz);
	float q = dot(ds, ds) / (reach * reach);
	if (q >= 1.0) {
		return 0.0;
	}
	float dist = length(d);
	vec3 uL = (dist > 1.0) ? d / dist : vec3(0.0, 0.0, -1.0);
	float dir_len = length(dir);
	float lobe = 1.0;
	if (dir_len > 0.5) {
		vec2 u = dir / dir_len;
		// Smooth horizontal bias (zero singularity directly under the panel head, zero angular cliff).
		float fwd = dot(d.xy, u) / sqrt(dot(d.xy, d.xy) + 128.0 * 128.0);
		lobe = mix(u_wlLook.z, 1.0, 0.5 + 0.5 * fwd);
	}
	float omq = 1.0 - q;
	float fall = omq * omq * (1.0 - 0.25 * q);
	float inc = mix(1.0, 0.72 + 0.28 * clamp(-uL.z, 0.0, 1.0), clamp(ground_inc, 0.0, 1.0));
	return fall * inc * lobe;
}

/*
 * The light of a lamp post on what stands up beside it (gpumaterial.h LAMP_SIDE_*): a surface at p with the normal n (right, toward the viewer, up)
 * takes it from the side it turns to the lamp, further out than the pool on the ground reaches, and little of it above the lamp's hood.
 */
float Panel_Side(vec3 p, vec3 n, vec3 src, vec2 dir, float reach, float kz)
{
	bool arm = dot(dir, dir) > 0.25;
	vec3 d = src - p;
	vec3 l = normalize(vec3((d.x - d.y) * 0.70710678, (d.x + d.y) * 0.70710678, d.z + 0.5));
	float facing = clamp((dot(n, l) + 0.3) / 1.3, 0.0, 1.0);
	float hood = arm ? 1.0 - 0.85 * smoothstep(0.0, 0.5, -l.z) : 1.0;
	float far = arm ? max(reach, min(reach * u_wlMat[5].w, u_wlMat[4].w)) : reach;
	return Panel_Weight(p, src, dir, far, kz, 0.0) * hood * mix(0.15, 1.35, facing);
}

float Pool_Lobe(float dist_p, float lw, bool tight)
{
	float lat = clamp(dist_p / max(lw, 1.0), 0.0, 1.0);
	float spill = 1.0 - lat * lat;
	spill = spill * spill;
	float core_lat = clamp(lat / (tight ? 0.62 : 0.72), 0.0, 1.0);
	float core = 1.0 - core_lat * core_lat;
	core = core * core;
	return tight ? (0.45 * spill + 0.55 * core) : (0.58 * spill + 0.42 * core);
}

float Pool_Lateral(float perp_s, float w0, float half_sep, float spread, float along, bool tight)
{
	float fwd = max(along, 0.0);
	float out_w = 0.0;
	if (half_sep > 2.0) {
		float lw = max(w0 * 0.62, 16.0) + spread * fwd;
		float wl = Pool_Lobe(abs(perp_s - half_sep), lw, tight);
		float wr = Pool_Lobe(abs(perp_s + half_sep), lw, tight);
		out_w = min(1.0, (wl + wr) * 0.70);
	} else {
		float half_w = w0 + spread * fwd;
		out_w = Pool_Lobe(abs(perp_s), half_w, tight);
	}
	return out_w;
}

/*
 * The light tower pool's shape for the other glows (headlights, fires, Tiberium): evenly lit to SPOT_INNER of the reach,
 * then a smooth rim, at SPOT_PEAK of the full weight so the light's total stays about what its old fall-off gave.
 * d is the distance over the reach.
 */
float Spot_Profile(float d)
{
	float r = 1.0 - clamp((d - 0.3) / 0.7, 0.0, 1.0);
	return 0.8 * r * r * (3.0 - 2.0 * r);
}

/*
 * An alpha image drawn as light (GPU_LIGHT_DIFFUSE, alphalight.h Diffuse_Profile): the image's own cone, 1 at the centre
 * and cone at the rim, faded out by a smoothstep centred on the rim. r is the distance over the reach, rim and edge (the
 * fade's half-width) shares of the reach.
 */
float Diffuse_Profile(float r, float rim, float edge, float cone)
{
	float c = 1.0 - (1.0 - cone) * r / max(rim, 1.0e-3);
	return max(c, 0.0) * (1.0 - smoothstep(rim - edge, rim + edge, r));
}

/*
 * The terrain's shoulder above daylight (fs_gputerrain.sc Lit_Shoulder, knee 0.3, most 0.6 of the headroom): the alpha
 * image's lift went through it wherever it lit a cell past daylight, so a bright colour (noon ground, snow) takes less
 * of it than a dark one. The diffuse light's multiply goes through the same shoulder.
 */
vec3 Diffuse_Shoulder(vec3 base, vec3 lit)
{
	vec3 head = max(vec3(1.0, 1.0, 1.0) - base, vec3(1.0e-3, 1.0e-3, 1.0e-3));
	vec3 x = max(lit - base, vec3(0.0, 0.0, 0.0)) / head;
	vec3 y = mix(x, 0.3 + 0.3 * (vec3(1.0, 1.0, 1.0) - exp(-(x - 0.3) / 0.3)), step(vec3(0.3, 0.3, 0.3), x));
	return base + head * y;
}
#endif

/*
 * The broad glow's shape (GPU_LIGHT_SOFT): a smooth bell with no flat top, so neighbouring patches blend into one pool.
 * d is the distance over the reach.
 */
float Soft_Profile(float d)
{
	float r = 1.0 - clamp(d, 0.0, 1.0);
	return r * r * (3.0 - 2.0 * r);
}

float Mat_Wrap(float x)
{
	return clamp((x + u_wlMat[0].y) / (1.0 + u_wlMat[0].y), 0.0, 1.0);
}

// Share of one light's added weight at a pixel with material data; l: unit direction to the
// light in ground axes (x screen right, y toward the viewer, z up).
float Mat_Factor(vec3 l, float id, vec3 n, float ao, float spec, vec4 s)
{
	if (id < 1.5) {
		return clamp(1.0 + u_wlMat[1].x * (Mat_Wrap(dot(n, l)) - Mat_Wrap(l.z)), u_wlMat[1].y, u_wlMat[1].z);
	}
	vec3 v = vec3(0.0, u_wlVox[2].x, u_wlVox[2].y);	// Toward the viewer through the isometric view (30 degrees), as the sun shading turns the maps.
	float ndl = dot(n, l);
	float f = clamp(1.0 + s.x * (Mat_Wrap(ndl) - Mat_Wrap(dot(v, l))), u_wlMat[0].z, u_wlMat[0].w);
	f *= 1.0 - s.y * (1.0 - ao);
	vec3 h = normalize(l + v);
	float sp = s.z * spec * (1.0 + u_wlMat[2].y) * pow(clamp(dot(n, h), 0.0, 1.0), u_wlMat[1].w) * step(0.0, ndl);
	return f + min(sp, u_wlMat[2].x);
}

#ifndef WORLDLIGHT_SOFT_ONLY
/*
 * The baked normal a lamp light on a building's body is shaded by: averaged over 3 x 3 taps u_wlLamp[2].w texels apart
 * (structure and building animation texels only), so the light reads as falling on a surface, not on each pixel; the
 * pixel's own normal when no tap has one, and facing the viewer off structure material.
 */
vec3 Lamp_Normal(vec2 uv, float id, vec3 tn)
{
	if (id < 1.5 || id > 2.5) {
		return vec3(0.0, 0.0, 1.0);
	}
	vec3 ns = vec3(0.0, 0.0, 0.0);
	vec2 tp = u_wlLamp[2].w / u_wlView.zw;
	for (int k = 0; k < 9; ++k) {
		vec2 o = vec2(mod(float(k), 3.0) - 1.0, floor(float(k) / 3.0) - 1.0);
		vec4 g = floor(texture2DLod(s_wlGeom, uv + o * tp, 0.0) * 255.0 + 0.5);
		float gm = floor(g.a / 32.0);
		if ((gm > 1.5 && gm < 2.5) || (gm > 4.5 && gm < 5.5) || (gm > 5.5 && gm < 6.5)) {
			vec2 gxy = (g.rg - 128.0) / 127.0;
			ns += vec3(gxy, sqrt(clamp(1.0 - dot(gxy, gxy), 0.0, 1.0)));
		}
	}
	return (dot(ns, ns) > 1.0e-4) ? normalize(ns) : tn;
}

/*
 * Share of a tower beam's light a non-ground surface takes; l: unit direction to the lamp in ground
 * axes. The facing comes from the footprint box's face (nbox, when the pixel was placed on one),
 * else from the baked normal, else it is unknown (a flat share). Baked maps turn their screen-space
 * normal into ground axes through the isometric basis (u_wlVox[2]: the view's up axis) and shape
 * the light by it, AO and shine.
 */
float Tower_Face(vec3 l, vec3 nbox, bool has_box, float id, vec3 tn, float ao, float spec, vec4 s)
{
	bool maps = id > 1.5 && id < 4.5;
	if (!has_box && !maps) {
		return u_wlTower.y;
	}
	vec3 v = vec3(0.0, u_wlVox[2].x, u_wlVox[2].y);
	vec3 n = vec3(tn.x, tn.z * u_wlVox[2].x - tn.y * u_wlVox[2].y, tn.y * u_wlVox[2].x + tn.z * u_wlVox[2].y);
	float face = has_box ? dot(nbox, l) : dot(n, l);
	if (face <= 0.0) {
		return 0.0;
	}
	float f = u_wlTower.x * face;
	if (!maps) {
		return f;
	}
	if (has_box) {
		f *= clamp(1.0 + s.x * (Mat_Wrap(dot(n, l)) - Mat_Wrap(dot(v, l))), u_wlMat[0].z, u_wlMat[0].w);
	}
	f *= 1.0 - s.y * (1.0 - ao);
	vec3 h = normalize(l + v);
	float sp = s.z * spec * (1.0 + u_wlMat[2].y) * pow(clamp(dot(n, h), 0.0, 1.0), u_wlMat[1].w);
	return f + min(sp, u_wlMat[2].x);
}
#endif

float Occ_At(vec2 p)
{
	return texture2DLod(s_wlOcc, p * u_wlOcc.xy, 0.0).r * u_wlOcc.z;
}

#ifndef WORLDLIGHT_SOFT_ONLY
/*
 * Ground-only heights from s_wlOcc.b: Ground_Height interpolates bilinearly across cell centers
 * so continuous 1-level slopes do not step at diamond boundaries; Cell_Height reads the texel center.
 */
float Ground_Height(vec2 p)
{
	return texture2DLod(s_wlOcc, p * u_wlOcc.xy, 0.0).b * u_wlOcc.z;
}

float Cell_Height(vec2 p)
{
	return texture2DLod(s_wlOcc, (floor(p / 256.0) + 0.5) * 256.0 * u_wlOcc.xy, 0.0).b * u_wlOcc.z;
}

// Leptons a terrain pixel may lie below ground height before it counts as a steep cliff face (ramps, smudges).
#define FACE_DEPTH 36.0

// 1 lit .. 0 shaded: the ray from the pixel (wp) to the source (src) against the occluders (tower: the tower
// beams' map, s_wlOcc G, when there is one; soft_mul widens penumbra for diffused hood lamps).
float Shadow_Map_Soft(vec3 wp, vec3 src, float clear, bool tower, float soft_mul)
{
	vec2 d = src.xy - wp.xy;
	float len = max(length(d), 1.0);
	float start = u_wlShad.x;
	float stop = len - clear;
	if (stop <= start) {
		return 1.0;
	}
	float span = stop - start;
	float ds = max(u_wlShad.y, span / u_wlShad2.w);
	float nsteps = span / ds;
	vec2 dir = d / len;
	float lit = 1.0;
	for (int k = 0; k < 12; ++k) {
		float fk = float(k);
		if (fk >= nsteps) {
			break;
		}
		float step_w = clamp(nsteps - fk, 0.0, 1.0);
		float s = min(start + (fk + 0.5) * ds, stop);
		float zr = mix(wp.z, src.z, s / len);
		vec3 o = texture2DLod(s_wlOcc, (wp.xy + dir * s) * u_wlOcc.xy, 0.0).rgb;
		float occ_h = ((tower && u_wlTower2.w > 0.5) ? o.y : o.x) * u_wlOcc.z;
		float gnd_h = o.z * u_wlOcc.z;
		float bld_h = max(occ_h - gnd_h, 0.0);
		float h = occ_h - zr;
		// Bare-ground slope tolerance near ray endpoints prevents 1-level ramp cell quantization from self-shadowing while keeping structure and cliff shadows crisp.
		float bare_gnd = 1.0 - smoothstep(16.0, 48.0, bld_h);
		float slope_bias = bare_gnd * (40.0 * (1.0 - smoothstep(start, start + 192.0, s)) + 24.0 * smoothstep(max(stop - 128.0, start), stop, s));
		float bias = u_wlShad.z + slope_bias;
		float soft = (u_wlShad.w + u_wlShad2.x * s) * soft_mul;
		lit = min(lit, 1.0 - step_w * smoothstep(bias, bias + soft, h));
	}
	return 1.0 - u_wlShad2.z * (1.0 - lit);
}

float Shadow_Map(vec3 wp, vec3 src, float clear, bool tower)
{
	return Shadow_Map_Soft(wp, src, clear, tower, 1.0);
}

float Shadow(vec3 wp, vec3 src, float clear)
{
	return Shadow_Map(wp, src, clear, false);
}

// The shared building z-shape's signed byte at a linear index (0 outside it), as fs_gpusprite.sc Sprite_Depth reads it.
float ZShape_At(float lin)
{
	if (lin < 0.0 || lin >= u_wlZShape.x * u_wlZShape.y) {
		return 0.0;
	}
	float zrow = floor((lin + 0.5) / u_wlZShape.x);
	float zcol = lin - zrow * u_wlZShape.x;
	float v = floor(texture2DLod(s_wlZShape, vec2((zcol + 0.5) / u_wlZShape.x, (zrow + 0.5) / u_wlZShape.y), 0.0).r * 255.0 + 0.5);
	return (v > 127.5) ? (v - 256.0) : v;
}

/*
 * One building record's side and height values at a pixel: x the effect's weight, y the place across
 * the footprint (-1 .. 1), z up the building (0 .. 1), w the pixel's body share. owned: the record's
 * body drew the pixel.
 */
vec4 Bld_Values(vec4 r0, vec4 r2, vec4 r3, vec3 wp, vec2 at, float plat, float mark, float mat_id, float flat, bool owned)
{
	float elev = smoothstep(u_wlBld2.w, u_wlBld.w, wp.z - r2.x);
	float edge = min(min(at.x - r2.y, r2.z - at.x), min(at.y - r2.w, r3.z - at.y));
	float bbox = smoothstep(0.0, u_wlBld.z, edge) * (1.0 - mark);
	float body = owned ? bbox : bbox * ((mat_id > 1.5 && mat_id < 2.5) ? 1.0 - flat : ((mat_id < 0.5) ? elev : 0.0));
	return vec4(elev * bbox, clamp((plat - r0.x) / max(r0.y, 1.0), -1.0, 1.0), clamp((r0.z - at.y) / max(r0.w, 1.0), 0.0, 1.0), body);
}

// Where a pixel's view ray (X - Y = b, X + Y = sz0 + z x sper) enters a box: xyz the point, w the face (0 roof, 1 +X, 2 +Y; -1 missed).
vec4 Ray_Box(float b, float sz0, float sper, vec4 box, float z0, float z1)
{
	float sx_face = 2.0 * box.z - b;
	float sy_face = 2.0 * box.w + b;
	float s_roof = sz0 + z1 * sper;
	float lo = max(max(2.0 * box.x - b, 2.0 * box.y + b), sz0 + z0 * sper);
	float hi = min(min(sx_face, sy_face), s_roof);
	if (hi < lo) {
		return vec4(0.0, 0.0, 0.0, -1.0);
	}
	float face = (s_roof <= min(sx_face, sy_face)) ? 0.0 : ((sx_face < sy_face) ? 1.0 : 2.0);
	return vec4((hi + b) * 0.5, (hi - b) * 0.5, (hi - sz0) / sper, face);
}
#endif

vec4 Data_At(float t)
{
	float row = floor((t + 0.5) * u_wlData.x);
	float col = t - row * u_wlData.z;
	return texture2DLod(s_wlData, vec2((col + 0.5) * u_wlData.x, (row + 0.5) * u_wlData.y), 0.0);
}

float Index_At(float k)
{
	float texel = floor((k + 0.5) / 4.0);
	vec4 q = Data_At(u_wlData.w + texel);
	float c = k - texel * 4.0;
	float v = q.w;
	if (c < 0.5) {
		v = q.x;
	} else if (c < 1.5) {
		v = q.y;
	} else if (c < 2.5) {
		v = q.z;
	}
	return v;
}

#ifndef WORLDLIGHT_SOFT_ONLY
float Key_At(vec2 at)
{
	float d = texture2DLod(s_wlDepth, (at + 0.5) / u_wlView.zw, 0.0).r;
	return floor(d * 65535.0 + 0.125);
}

// One building tile entry.
float Bld_Entry(float k)
{
	float texel = floor((k + 0.5) / 4.0);
	vec4 q = Data_At(u_wlBld.y + texel);
	float c = k - texel * 4.0;
	float v = q.w;
	if (c < 0.5) {
		v = q.x;
	} else if (c < 1.5) {
		v = q.y;
	} else if (c < 2.5) {
		v = q.z;
	}
	return floor(v + 0.5);
}

// One height of a building's roof profile (record texel 6: four a texel from first).
float Roof_At(float first, float c)
{
	float texel = floor((c + 0.5) / 4.0);
	vec4 q = Data_At(first + texel);
	float k = c - texel * 4.0;
	float v = q.w;
	if (k < 0.5) {
		v = q.x;
	} else if (k < 1.5) {
		v = q.y;
	} else if (k < 2.5) {
		v = q.z;
	}
	return v;
}

// One caster tile entry: (light, caster) stored 2 entries per RGBA32F texel.
vec2 Cast_Entry(float k)
{
	float texel = floor((k + 0.5) * 0.5);
	vec4 q = Data_At(u_wlCast.y + texel);
	vec2 pair = (k - texel * 2.0 < 0.5) ? q.xy : q.zw;
	return floor(pair + 0.5);
}

// The image's coverage at one of its pixels (8-bit atlas: index 0 is transparent).
float Atlas_Cover(vec2 p, vec4 c2)
{
	if (p.x < 0.0 || p.y < 0.0 || p.x >= c2.z || p.y >= c2.w) {
		return 0.0;
	}
	float v = texture2DLod(s_wlAtlas, (c2.xy + floor(p) + 0.5) * u_wlCast.w, 0.0).r;
	return step(0.5 / 255.0, v);
}

// 0 .. 1: how much of its light one unit keeps off the pixel at wp.
float Caster_Occ(vec3 wp, float ci)
{
	float base = u_wlCast.x + ci * 4.0;
	vec4 c0 = Data_At(base);
	vec4 c1 = Data_At(base + 1.0);
	vec2 to_light = c1.xy - c0.xy;
	float nl = length(to_light);
	if (nl < 1.0) {
		return 0.0;
	}
	vec2 n = to_light / nl;
	float dp = dot(wp.xy - c0.xy, n);
	if (dp > -4.0) {
		return 0.0;		// Not behind the unit as the light sees it.
	}
	vec4 c3 = Data_At(base + 3.0);
	float gd = length(wp.xy - c0.xy);
	float fade = c1.w * (1.0 - smoothstep(c3.z * 0.6, c3.z, gd));
	if (fade <= 0.0) {
		return 0.0;
	}
	vec4 c2 = Data_At(base + 2.0);
	// Where the ray from the pixel to the source crosses the unit's upright plane.
	float t = -dp / (nl - dp);
	vec3 q = mix(wp, c1.xyz, t);
	vec2 e = vec2(n.y, -n.x);
	if (e.x - e.y < 0.0) {
		e = -e;		// Across the light, pointing to the screen's right.
	}
	float u = dot(q.xy - c0.xy, e);
	float h = q.z - c0.z;
	float occ = 0.0;
	if (c3.w < 0.5) {
		vec2 gs = vec2((c0.x - c0.y) * (24.0 / 256.0) - u_wlProj.x,
			(c0.x + c0.y) * (12.0 / 256.0) - u_wlProj.y - c0.z * u_wlProj.w);
		vec2 p = vec2(gs.x + u * (24.0 / 256.0) * 1.41421356, gs.y - h * u_wlProj.w) - c3.xy;
		float r = u_wlCast2.x + u_wlCast2.y * gd;
		occ = Atlas_Cover(p, c2);
		occ += Atlas_Cover(p + vec2(r, r), c2);
		occ += Atlas_Cover(p + vec2(-r, r), c2);
		occ += Atlas_Cover(p + vec2(r, -r), c2);
		occ += Atlas_Cover(p + vec2(-r, -r), c2);
		occ *= 0.2;
	} else {
		float half_h = max(c2.y * 0.5, 1.0);
		float a = u / max(c2.x, 1.0);
		float b = (h - half_h) / half_h;
		float rr = sqrt(a * a + b * b);
		// Capped: grown by distance against a few pixels of radius, the edge spread a slim figure into a fan.
		float soft = min(u_wlCast2.z + u_wlCast2.y * gd / max(c2.x * (24.0 / 256.0) * 1.41421356, 1.0), 0.5);
		occ = 1.0 - smoothstep(1.0 - soft, 1.0 + soft, rr);
	}
	return occ * fade;
}
#endif

// The voxel view's normal for its code (voxtc.h NormalViewCode, as fs_gpusprite.sc Decode_Normal).
vec3 Vox_Normal(float code)
{
	float c = code - 1.0;
	float iu = floor((c + 0.5) / 15.0);
	float iv = c - iu * 15.0;
	vec2 e = vec2(iu, iv) * (2.0 / 14.0) - 1.0;
	vec3 n = vec3(e.x, e.y, 1.0 - abs(e.x) - abs(e.y));
	if (n.z < 0.0) {
		vec2 s = vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
		n.xy = (vec2(1.0, 1.0) - abs(n.yx)) * s;
	}
	return normalize(n);
}

/*
 * What a vehicle pixel lit per pixel keeps of this tile's lights (product of 1 - a). Each light's
 * weight is the per-object light's (tactical.cpp Gpu_Light_Weight) taken at the pixel's own
 * position p; its direction from p is set against the voxel normal (code 1 .. 225; none: no
 * direction term). Shadowed lights are traced from p. Flares and spill lights
 * (GPU_LIGHT_NOT_UNITS) are left out, as the per-object light leaves them out.
 */
// lamps: 0 every light but lamp lights, 1 lamp lights only.
vec3 Vox_Keep(vec3 p, float code, float first, float count, float shadows, float a_max, float lamps)
{
	vec3 keep = vec3(1.0, 1.0, 1.0);
	bool has_n = code > 0.5 && code < 225.5;
	vec3 n = has_n ? Vox_Normal(code) : vec3(0.0, 0.0, 1.0);
	for (int i = 0; i < 4096; ++i) {
		if (float(i) >= count) {
			break;
		}
		float base = floor(Index_At(first + float(i)) + 0.5) * 4.0;
		vec4 t0 = Data_At(base);
		float flags = floor((t0.w + 0.5) / 8.0);
		float kind = t0.w - flags * 8.0;
		if (kind > 2.5 || fract(floor(flags * 0.125) * 0.5) > 0.25) {
			continue;
		}
#ifndef WORLDLIGHT_SOFT_ONLY
		float is_lamp = (fract(floor(flags / 16.0) * 0.5) > 0.25) ? 1.0 : 0.0;
		if (abs(is_lamp - lamps) > 0.5 || (kind < 0.5 && fract(floor(flags / 512.0) * 0.5) > 0.25)) {
			continue;	// An alpha image's light (GPU_LIGHT_DIFFUSE) is not screen-combined: Vox_Diffuse.
		}
#endif
		vec4 t1 = Data_At(base + 1.0);
		vec4 t2 = Data_At(base + 2.0);
		vec4 t3 = Data_At(base + 3.0);
		float reach = max(t1.w, 1.0);
#ifndef WORLDLIGHT_SOFT_ONLY
		bool traced = shadows > 0.5 && fract(floor(flags * 0.25) * 0.5) > 0.25;
#endif
		float w = 0.0;
		vec3 ls = t0.xyz;
#ifndef WORLDLIGHT_SOFT_ONLY
		if (kind < 0.5) {
#endif
#ifndef WORLDLIGHT_SOFT_ONLY
			if (fract(floor(flags / 64.0) * 0.5) > 0.25) {
				w = Panel_Weight(p, t0.xyz, t3.xy, reach, t2.x, 0.0);
			} else {
#endif
				vec3 d = p - t0.xyz;
				d.z *= t2.x;
				float q = dot(d, d) / (reach * reach);
				w = (q < 1.0) ? (1.0 - q) * (1.0 - q) : 0.0;
#ifndef WORLDLIGHT_SOFT_ONLY
			}
			if (traced && w > u_wlShad2.y && t3.w < 0.999) {
				w *= mix(Shadow(p, vec3(t0.xy, t2.y), t2.z), 1.0, t3.w);
			}
		} else if (kind < 1.5) {
			// DISC: the lamp's cone at the pixel's own point, with the per-object light's foot share (taken 40 leptons up) on every pixel: a cut by the pixel's own height lit only the tracks.
			vec2 g = p.xy - t0.xy;
			bool inside = true;
			ls = vec3(t0.xy, t0.z + 430.0);
			if (t2.y > t0.z + 32.0) {
				inside = p.z <= t2.y - 16.0 && p.z >= t0.z - 2.0 * (t2.y - t0.z);
				float apex = max(t3.z, t2.y);
				g = t3.xy + (p.xy - t3.xy) * ((apex - t0.z) / max(apex - p.z, 1.0)) - t0.xy;
				ls = vec3(t3.xy, t2.y);
			}
			float dd = length(g) / reach;
			if (inside && dd < 1.0) {
				float inner = clamp(t2.x, 0.0, 0.99);
				float r = (dd <= inner) ? 1.0 : 1.0 - (dd - inner) / (1.0 - inner);
				w = r * r * (3.0 - 2.0 * r) * (1.0 - smoothstep(16.0, 56.0, 40.0));
				if (traced && w > u_wlShad2.y) {
					// As the ground it stands on: traced to the apex the cone is projected from, on the tower map.
					w *= Shadow_Map(p, vec3(t3.xy, max(t3.z, t2.y)), t2.z, true);
				}
			}
		} else {
			// POOL: unified tapered headlight beam (optional dual-lobe) evaluated at p.
			ls = t2.xyz;
			vec2 rel = p.xy - t2.xy;
			float along = dot(rel, t3.xy);
			float perp_s = rel.x * t3.y - rel.y * t3.x;
			float w0 = max(floor(t0.x), 8.0);
			float half_sep = fract(t0.x) * 256.0;
			float spread = max(t0.y, 0.05);
			bool tight = fract(floor(flags / 2048.0) * 0.5) > 0.25;
			float max_w = ((half_sep > 2.0) ? (half_sep + max(w0 * 0.62, 16.0)) : w0) + spread * max(along, 0.0);
			if (along > t3.w - 48.0 && along < reach && abs(perp_s) < max_w) {
				float onset = smoothstep(t3.w - 36.0, t3.w + 56.0, along);
				float start0 = max(t3.w, 0.0);
				float u = clamp((along - start0) / max(reach - start0, 1.0), 0.0, 1.0);
				float len_fall = (1.0 - u) * (1.0 - u) * (1.0 + 0.45 * u);
				float lat_w = Pool_Lateral(perp_s, w0, half_sep, spread, along, tight);
				w = onset * len_fall * lat_w;
				w *= 1.0 - smoothstep(t2.w, t2.w + 64.0, along);
				float beam_z = t2.z - t3.z * max(along, 0.0);
				w *= 1.0 - clamp((p.z - beam_z - 90.0) / 140.0, 0.0, 1.0);
				if (traced && w > u_wlShad2.y) {
					w *= Shadow(p, t2.xyz, 0.0);
				}
			}
		}
#endif
		if (w <= 0.0) {
			continue;
		}
		float k = 1.0;
		if (has_n) {
			// The direction to the light in the voxel view's frame (x right, y up the screen, z toward the viewer).
			vec3 dl = ls - p;
			vec3 lg = vec3((dl.x - dl.y) * 0.70710678, (dl.x + dl.y) * 0.70710678, dl.z);
			vec3 lv = vec3(lg.x, lg.z * u_wlVox[2].x - lg.y * u_wlVox[2].y, lg.y * u_wlVox[2].x + lg.z * u_wlVox[2].y);
			float ll = length(lv);
			if (ll > 1.0) {
				float f = clamp((dot(n, lv / ll) + u_wlVox[1].x) / (1.0 + u_wlVox[1].x), 0.0, 1.0);
				k = mix(u_wlVox[1].y, u_wlVox[1].z, f);
			}
		}
		keep *= vec3(1.0, 1.0, 1.0) - clamp(t1.rgb * (w * k * u_wlVox[0].y), 0.0, a_max);
	}
	return keep;
}

#ifndef WORLDLIGHT_SOFT_ONLY
/*
 * The alpha images' light (GPU_LIGHT_DIFFUSE) on a vehicle pixel lit per pixel: the product of 1 + gain x colour x w, the
 * factor the per-object light applies after its other lights (tactical.cpp Gpu_Light_Object, diffuse_mul). w is the
 * image's profile at the point of the light's plane under the pixel's screen point (tactical.cpp Gpu_Light_Weight), as
 * the image lit it: no direction, cast by nothing, blocked by nothing.
 */
vec3 Vox_Diffuse(vec3 p, float first, float count)
{
	vec3 mult = vec3(1.0, 1.0, 1.0);
	for (int i = 0; i < 4096; ++i) {
		if (float(i) >= count) {
			break;
		}
		float base = floor(Index_At(first + float(i)) + 0.5) * 4.0;
		vec4 t0 = Data_At(base);
		float flags = floor((t0.w + 0.5) / 8.0);
		float kind = t0.w - flags * 8.0;
		if (kind > 0.5 || fract(floor(flags / 512.0) * 0.5) < 0.25) {
			continue;
		}
		vec4 t1 = Data_At(base + 1.0);
		vec4 t3 = Data_At(base + 3.0);
		vec2 g = p.xy - vec2_splat(0.5 * (p.z - t0.z) * u_wlProj.w * (256.0 / 12.0)) - t0.xy;
		float r = length(g) / max(t1.w, 1.0);
		if (r < 1.0) {
			mult *= vec3(1.0, 1.0, 1.0) + u_wlVox[0].z * t1.rgb * Diffuse_Profile(r, t3.x, t3.y, t3.z);
		}
	}
	return mult;
}

vec3 Vox_Unit_Flares(vec2 at, float first, float count)
{
	vec3 keep = vec3(1.0, 1.0, 1.0);
	for (int i = 0; i < 4096; ++i) {
		if (float(i) >= count) {
			break;
		}
		float base = floor(Index_At(first + float(i)) + 0.5) * 4.0;
		vec4 t0 = Data_At(base);
		float flags = floor((t0.w + 0.5) / 8.0);
		float kind = t0.w - flags * 8.0;
		if (kind < 2.5 || fract(floor(flags / 4096.0) * 0.5) < 0.25) {
			continue;
		}
		vec4 t1 = Data_At(base + 1.0);
		float reach = max(t1.w, 1.0);
		vec2 s = at - t0.xy;
		float dd = length(s) / reach;
		float t = max(1.0 - dd, 0.0);
		float w = t * t * t;
		float w_streak = 0.0;
		if (fract(floor(flags / 2.0) * 0.5) > 0.25 && abs(s.y) < 0.5) {
			float ts = max(1.0 - abs(s.x) / (reach * 3.0), 0.0);
			w_streak = ts * ts * (110.0 / 256.0);
		}
		keep *= vec3(1.0, 1.0, 1.0) - clamp(t1.rgb * (w + w_streak), 0.0, 1.0);
	}
	return vec3(1.0, 1.0, 1.0) - keep;
}
#endif

void main()
{
	vec2 px_at = Grid_Px(gl_FragCoord.xy) - u_wlView.xy;
	if (px_at.x < 0.0 || px_at.y < 0.0 || px_at.x >= u_wlView.z || px_at.y >= u_wlView.w) {
		discard;
	}
	vec2 at = px_at - 0.5;			// Map pixels from pixel centres, between them where the scene is finer than the map.
	vec2 cell = Grid_Cell(at);		// The map pixel: what the depth keys and the sprites' boxes count in.
	bool fine = Grid_Density() > 1.5;
	vec2 uv = (at + 0.5) / u_wlView.zw;
	float depth = texture2DLod(s_wlDepth, uv, 0.0).r;
	if (depth >= 0.9999995) {
		discard;	// Nothing drawn here (outside the map).
	}
	float raw_mark = clamp(texture2DLod(s_wlColor, uv, 0.0).a, 0.0, 1.0);
	// A water mark (a few 255ths) is not a unit's coverage.
	float water_mark = (raw_mark > 0.5 / 255.0 && raw_mark < 3.5 / 255.0) ? 1.0 : 0.0;
	// Nor is a wet pavement mark (5/255; gputerrain.h GpuSurfaceLook PAVE_MARK), nor the ice mark on a snow water tile's ice (4/255,
	// fs_gputerrain.sc snow_open): that is ground lit as the ice cells beside it, with no water glints.
	float pave_mark = (raw_mark > 4.5 / 255.0 && raw_mark < 5.5 / 255.0) ? 1.0 : 0.0;
	float ice_mark = (raw_mark > 3.5 / 255.0 && raw_mark < 4.5 / 255.0) ? 1.0 : 0.0;
	// Nor the mark of a steel truss bridge (6/255, gpulight.h SPAN_MARK).
	float span_mark = (raw_mark > 5.5 / 255.0 && raw_mark < 6.5 / 255.0) ? 1.0 : 0.0;
	float mark = (water_mark > 0.5 || pave_mark > 0.5 || ice_mark > 0.5 || span_mark > 0.5) ? 0.0 : raw_mark;
	float flash = step(0.5, u_wlMode.x);
	bool spot_style = flash < 0.5 && u_wlVox[1].w > 0.5;		// Light blending Spotlight or Light map: head- and fire lights take the tower pool's shape and blend.
	float open_share = 1.0 - mark;
	if (flash < 0.5 && open_share <= 0.0) {
#ifndef WORLDLIGHT_SOFT_ONLY
		vec3 ufl = Vox_Unit_Flares(at, floor(v_texcoord1.x + 0.5), floor(v_texcoord1.y + 0.5));
		if (max(ufl.r, max(ufl.g, ufl.b)) > 0.0) {
			float e_on = step(0.5, u_wlMode.y);
			vec3 u_out = mix(ufl, -log(max(vec3(1.0, 1.0, 1.0) - ufl, vec3(1.0e-30, 1.0e-30, 1.0e-30))), e_on);
			gl_FragColor = vec4(u_out, 1.0);
			return;
		}
#endif
		discard;
	}

	float key = floor(depth * 65535.0 + 0.125);
	float ground_row = 32768.0 + u_wlProj.z - key;
	float a = (ground_row + 0.5 + u_wlProj.y) * (256.0 / 12.0);	// X + Y
	float b = (at.x + 0.5 + u_wlProj.x) * (256.0 / 24.0);		// X - Y
	vec3 wp = vec3((a + b) * 0.5, (a - b) * 0.5, (ground_row - at.y) / u_wlProj.w);

	/*
	 * A vehicle pixel lit per pixel (u_wlVox): its depth key stands lift / 4 + the near units
	 * nearer than its point's ground row (docs/gpu_voxels.md section 10), and it stands 3/4 of the
	 * lift in rows above its vehicle's origin. Its unlit colour C becomes min(C (1 + gain x (1 -
	 * keep)), 1), output as the screen term that turns C into that. WORLD list only (always
	 * screen output): the term is a share of C's headroom, not a light's own share, so as energy
	 * a weak flash on a bright pixel would read as beyond white.
	 */
	if (u_wlVox[0].x > 0.5 && abs(raw_mark * 255.0 - u_wlVox[2].z) < 0.5) {
		vec4 vg = floor(texture2DLod(s_wlGeom, uv, 0.0) * 255.0 + 0.5);
		float vid = floor(vg.a / 32.0);
		bool vehicle = vid > 4.5 && vid < 5.5;
		if (vehicle && flash < 0.5) {
			float lift = (vg.g * 256.0 + vg.b - 32768.0) / 64.0;
			float vrow = (fine ? 32768.25 + u_wlProj.z - depth * 65535.0 + at.y - cell.y : ground_row) - lift * 0.25 - u_wlVox[0].w;
			float va = (vrow + 0.5 + u_wlProj.y) * (256.0 / 12.0);
			vec3 vp = vec3((va + b) * 0.5, (va - b) * 0.5, (vrow - at.y) / u_wlProj.w);
			vec3 vkeep = Vox_Keep(vp, vg.r, floor(v_texcoord1.x + 0.5), floor(v_texcoord1.y + 0.5), u_wlOcc.w, 1.0, 0.0);
			vec3 vlamp = vec3(1.0, 1.0, 1.0) - Vox_Keep(vp, vg.r, floor(v_texcoord1.x + 0.5), floor(v_texcoord1.y + 0.5), u_wlOcc.w, 1.0, 1.0);
			vec3 unlit = texture2DLod(s_wlColor, uv, 0.0).rgb;
			vec3 vgain = u_wlVox[0].z * (vec3(1.0, 1.0, 1.0) - vkeep) + max(u_wlLamp[2].y * u_wlLamp[3].xyz - vec3(1.0, 1.0, 1.0), vec3(0.0, 0.0, 0.0)) * min(vlamp, vec3(u_wlLamp[2].z, u_wlLamp[2].z, u_wlLamp[2].z));
			vec3 vmul = vec3(1.0, 1.0, 1.0);	// The alpha images' light: a factor after the others, as on SHP units.
#ifndef WORLDLIGHT_SOFT_ONLY
			vmul = Vox_Diffuse(vp, floor(v_texcoord1.x + 0.5), floor(v_texcoord1.y + 0.5));
#endif
			vec3 target = min(unlit * (vec3(1.0, 1.0, 1.0) + vgain) * vmul, vec3(1.0, 1.0, 1.0));
			vec3 vout = clamp((target - unlit) / max(vec3(1.0, 1.0, 1.0) - unlit, vec3(1.0e-4, 1.0e-4, 1.0e-4)), 0.0, 1.0);
#ifndef WORLDLIGHT_SOFT_ONLY
			vec3 ufl = Vox_Unit_Flares(at, floor(v_texcoord1.x + 0.5), floor(v_texcoord1.y + 0.5));
			vout = vec3(1.0, 1.0, 1.0) - (vec3(1.0, 1.0, 1.0) - vout) * (vec3(1.0, 1.0, 1.0) - ufl);
#endif
			if (max(vout.r, max(vout.g, vout.b)) <= 0.0) {
				discard;
			}
			gl_FragColor = vec4(vout, 1.0);
			return;
		}
		/*
		 * FLASH list: a unit pixel like any other (the screen ellipse below). Otherwise the
		 * vehicle's depth lost to a nearer depth-writing sprite, which marks nothing: lit as the
		 * world.
		 */
		mark = vehicle ? 1.0 : 0.0;
		open_share = 1.0 - mark;
	}

	// Material data at this pixel (G-buffer). Unit pixels (marked) keep their per-object light.
	float mat_id = 0.0;
	vec3 mat_n = vec3(0.0, 0.0, 1.0);
	float mat_ao = 1.0;
	float mat_spec = 0.0;
	float mat_decal = 0.0;
	float mat_em = 0.0;
	vec4 mat_s = vec4(0.0, 0.0, 0.0, 0.0);
	vec3 mat_tan = vec3(0.0, 0.0, 1.0);	// A sprite's baked normal as baked (x right, y up, z toward the viewer).
	bool anim_px = false;		// A building animation's texel over a depth key that is not its own (GpuMaterialLook::MAT_BLD_ANIM).
	bool deck_px = false;		// A bridge deck's raised-ground texel where the depth is still the deck's (fs_gpusprite.sc).
	float self_lit = 0.0;		// How far a crystal of a Tiberium field at night keeps to its own light (fs_gpusprite.sc).
	bool mesh_px = false;		// A 3D building's texel: its key runs on between whole numbers.
	bool still_px = false;		// Still water, a bog, a pool or a puddle (fs_gputerrain.sc): no waves, only the rain's rings.
	if (u_wlMat[0].x > 0.5 && mark <= 0.0) {
		vec4 gb = floor(texture2DLod(s_wlGeom, uv, 0.0) * 255.0 + 0.5);
		float mid = floor(gb.a / 32.0);
		if (abs(gb.a - 31.0) < 0.5) {
			self_lit = gb.b / 255.0;
		}
		if (mid > 5.5 && mid < 6.5) {
			anim_px = true;
			mid = 2.0;
			gb.a -= 128.0;
		}
		vec2 nxy = (gb.rg - 128.0) / 127.0;
		float nz = sqrt(clamp(1.0 - dot(nxy, nxy), 0.0, 1.0));
		if (mid > 0.5 && mid < 1.5) {
			// Ground: only where the world depth still holds the terrain's own key (no sprite
			// wrote depth over it since).
			if (abs(mod(key, 256.0) - gb.b) < 0.5) {
				mat_id = 1.0;
				mat_n = vec3(nxy, nz);
				still_px = abs(gb.a - 35.0) < 0.5;
			} else if (abs(gb.a - 35.0) < 0.5 && abs(mod(key + 128.0, 256.0) - gb.b) < 0.5) {
				// A bridge deck: ground, level, where its own key is still the depth.
				mat_id = 1.0;
				deck_px = true;
			}
		} else if (mid > 1.5 && mid < 4.5) {
			// Sprites (baked maps): screen tangent space on an upright sprite facing the viewer.
			mat_id = mid;
			mat_ao = floor(gb.b / 16.0) / 15.0;
			mat_spec = (gb.b - 16.0 * floor(gb.b / 16.0)) / 15.0;
			mat_n = nxy.x * vec3(1.0, 0.0, 0.0) + nxy.y * vec3(0.0, -u_wlVox[2].y, u_wlVox[2].x) + nz * vec3(0.0, u_wlVox[2].x, u_wlVox[2].y);
			mat_tan = vec3(nxy, nz);
			mat_s = (mid < 2.5) ? u_wlMat[3] : ((mid < 3.5) ? u_wlMat[4] : u_wlMat[5]);
			mat_em = (mid < 2.5) ? (gb.a - 64.0) / 31.0 : 0.0;
		} else if (mid > 4.5 && mid < 5.5) {
			// Real-time 3D building mesh (gpumesh.cpp): alpha is MESH_MATERIAL + 2 * over (161..191), world_color.a is 0.
			mat_id = 2.0;
			mesh_px = true;
			mat_ao = floor(gb.b / 16.0) / 15.0;
			mat_spec = (gb.b - 16.0 * floor(gb.b / 16.0)) / 15.0;
			mat_n = nxy.x * vec3(1.0, 0.0, 0.0) + nxy.y * vec3(0.0, -u_wlVox[2].y, u_wlVox[2].x) + nz * vec3(0.0, u_wlVox[2].x, u_wlVox[2].y);
			mat_tan = vec3(nxy, nz);
			mat_s = u_wlMat[3];
			mat_em = 0.0;
		} else if (mid > 6.5 && abs(mod(key, 256.0) - gb.b) < 0.5) {
			// A smudge (crater, scorch) on the ground, where nothing has written depth over the terrain since.
			mat_id = 1.0;
			mat_n = vec3(nxy, nz);
			mat_ao = min(gb.a - 224.0, 15.0) / 15.0;
			mat_decal = 1.0;
		}
	}
	if (fine && (mat_id < 1.5 || mesh_px)) {
		/*
		 * A key holds its whole map row. The ground and a 3D model run on inside it: without the part of the row a light's
		 * fall-off would go down them in steps of a map row. An upright sprite has one key over all its rows and needs none.
		 */
		ground_row = (mesh_px ? 32768.25 + u_wlProj.z - depth * 65535.0 : ground_row) + at.y - cell.y;
		a = (ground_row + 0.5 + u_wlProj.y) * (256.0 / 12.0);
		wp = vec3((a + b) * 0.5, (a - b) * 0.5, (ground_row - at.y) / u_wlProj.w);
	}

	float first = floor(v_texcoord1.x + 0.5);
	float count = floor(v_texcoord1.y + 0.5);
	float shadows = u_wlOcc.w;
	float energy = step(0.5, u_wlMode.y);
	float a_max = (energy > 0.5) ? u_wlMode.z : 1.0;
	vec3 keep = vec3(1.0, 1.0, 1.0);
	vec3 lamp_sum = vec3(0.0, 0.0, 0.0);

	// Water: each light is reflected on the moving wave surface (per light below, from its
	// direction), so reflections break up and shimmer with the waves.
	float glint = 0.0;
	float glint_sharp = u_wlWave[3].w * (still_px ? 6.0 : 1.0);	// A lamp lies in still water as a small spot, or it would whiten the whole pool.
	bool wave_on = false;
	vec3 wnrm = vec3(0.0, 0.0, 1.0);
	if (still_px && u_wlWater.w > 0.5 && water_mark > 0.5 && wp.z - Occ_At(wp.xy) < 24.0) {
		vec2 sg = at + u_wlProj.xy;
		wnrm = Wc_Normal(Wc_Still_Rings(vec2(sg.x, sg.y * 2.0), u_wlWave[0].x, u_wlWave[4].z, u_wlWave[3].z * u_wlWave[0].w) * u_wlWave[3].y);
		wave_on = true;
	} else if (u_wlWater.w > 0.5 && water_mark > 0.5 && wp.z - Occ_At(wp.xy) < 24.0) {
		vec2 gp = at + u_wlProj.xy;
		float wsl = u_wlSea[0].y;
		float wcl = 1.0;
		if (u_wlSea[2].z > 0.0) {
			wcl = texture2DLod(s_wlField, WATER_FLOW_UV(wp.xy * (1.0 / 256.0)), 0.0).b;
		}
		if (wsl > 0.002) {
			float fu = clamp((wcl - u_wlSea[1].w) / max(u_wlSea[2].x - u_wlSea[1].w, 0.0001), 0.0, 1.0);
			wsl *= u_wlSea[2].y + (1.0 - u_wlSea[2].y) * fu * fu * (3.0 - 2.0 * fu);
		}
		float wcs = smoothstep(0.0, 0.9, wcl);
		vec4 wave_a = u_wlWave[1];
		vec4 wave_b = u_wlWave[2];
		wave_a.w *= (1.0 + u_wlSea[2].w * wsl) * mix(u_wlSea[3].x, 1.0, wcs);
		wave_b.w *= (1.0 + u_wlSea[2].w * wsl) * mix(u_wlSea[3].y, 1.0, wcs);

		vec2 wgrad = Wc_Surface(vec2(gp.x, gp.y * 2.0), u_wlWave[0].x, u_wlWave[0].yz, wave_a, wave_b,
			vec4(u_wlWave[0].w, u_wlWave[3].x, u_wlWave[3].y, u_wlWave[3].z), vec4(u_wlWave[4].xyz, 0.0),
			vec4(u_wlSea[0].x, wsl, u_wlSea[0].z, u_wlSea[0].w), u_wlSea[1]);
		if (u_wlDisp.x > 0.0) {
			vec2 dg = texture2DLod(s_wlDisp, wp.xy * (u_wlDisp.y / 256.0), 0.0).xy * u_wlDisp.x;
			wgrad += dg * (1.0 / (1.0 + 0.6 * length(dg)));
		}
		wnrm = Wc_Normal(wgrad);
		wave_on = true;
	}
	// Rain puddles in craters: lights reflect in them as an even sheen over the puddle's shape.
	if (u_wlPuddle.x > 0.0 && mark <= 0.0 && !anim_px && wp.z - Occ_At(wp.xy) < 24.0) {
		vec2 pp = at + u_wlProj.xy;
		float pa = texture2DLod(s_wlField, WATER_FIELD_UV(wp.xy * (1.0 / 256.0)), 0.0).a;
		float pud = Wc_Puddle(pa, vec2(pp.x, pp.y * 2.0), u_wlPuddle.y, u_wlPuddle.z);
		glint = max(glint, u_wlPuddle.x * pud);
	}
	/*
	 * Wet pavement: each light leaves a dull even sheen, brighter in the terrain pass's puddle
	 * patches (same pattern, fixed to the map). A clocked fine pattern here would show inside every
	 * light as dots sliding over the ground.
	 */
	/*
	 * The mark is not pavement alone: buildings, lamp posts, trees and walls write no world alpha and keep the road's mark where
	 * they stand on it. So the sheen keeps the ground height test, and above the ground takes only level art: a bridge deck
	 * (gpusprite.cpp) or a bridge head's road over the abutment, whose lift two rows up is the same (as fs_waterfx.sc
	 * Wet_Level_Road); upright art steps in its depth there.
	 */
	bool pave_level = false;
	BRANCH
	if (u_wlPave.x > 0.0 && pave_mark > 0.5) {
		pave_level = wp.z - Occ_At(wp.xy) < 24.0;
		BRANCH
		if (!pave_level && at.y >= 2.0) {
			float up_key = floor(texture2DLod(s_wlDepth, (at + vec2(0.5, -1.5)) / u_wlView.zw, 0.0).r * 65535.0 + 0.125);
			pave_level = abs(key + 2.0 - up_key) <= 0.7;	// Lift two rows up less lift here (fs_waterfx.sc Refl_Raw).
		}
	}
	if (pave_level) {
		vec2 pq = (at + u_wlProj.xy) * u_wlPave.z;
		float pud_patch = 0.5 + 0.25 * (sin(pq.x + 1.7 * sin(pq.y * 0.7)) + sin(pq.y * 1.3 - 1.3 * sin(pq.x * 0.9)));
		float pg = smoothstep(0.45, 0.75, pud_patch) * u_wlPave.w;
		glint = max(glint, u_wlPave.x * (u_wlPave.y + (1.0 - u_wlPave.y) * pg));
	}

#ifdef WORLDLIGHT_SOFT_ONLY
	vec3 pool_c = vec3(0.0, 0.0, 0.0);
	float pool_ref = -1.0;
	for (int i = 0; i < 4096; ++i) {
		if (float(i) >= count) {
			break;
		}
		float li = floor(Index_At(first + float(i)) + 0.5);
		float base = li * 4.0;
		vec4 t0 = Data_At(base);
		vec4 t1 = Data_At(base + 1.0);
		float flags = floor((t0.w + 0.5) / 8.0);
		if (fract(floor(flags / 128.0) * 0.5) <= 0.25) {
			continue;
		}
		float reach = max(t1.w, 1.0);
		float srow = at.y + t0.z * u_wlProj.w;
		float sa = (srow + 0.5 + u_wlProj.y) * (256.0 / 12.0);
		vec2 soft_g = vec2((sa + b) * 0.5, (sa - b) * 0.5) - t0.xy;
		float w = Soft_Profile(sqrt(dot(soft_g, soft_g)) / reach);
		if (fract(flags * 0.5) > 0.25) {
			w *= smoothstep(30.0, 90.0, wp.z - t0.z);
		}
		if (mat_id > 0.5 && w > 0.0) {
			vec3 dl = vec3(-soft_g, 0.5 * reach);
			vec3 lg = vec3((dl.x - dl.y) * 0.70710678, (dl.x + dl.y) * 0.70710678, dl.z);
			float ll = length(lg);
			lg = (ll > 1.0) ? lg / ll : vec3(0.0, 0.0, 1.0);
			float mf;
			if (mat_decal > 0.5) {
				float fd = clamp(1.0 + u_wlMat[2].w * (Mat_Wrap(dot(mat_n, lg)) - Mat_Wrap(lg.z)), u_wlMat[1].y, u_wlMat[1].z);
				mf = fd * (1.0 - u_wlMat[2].z * (1.0 - mat_ao));
			} else {
				mf = Mat_Factor(lg, mat_id, mat_n, mat_ao, mat_spec, mat_s);
			}
			w *= mix(1.0, mf, 0.25);
		}
		vec3 add = t1.rgb * w;
		if (flash < 0.5 && w > 0.0 && u_wlPool.x > 0.0) {
			if (pool_ref < 0.0) {
				vec3 lw = vec3(0.299, 0.587, 0.114);
				vec2 px = 1.0 / u_wlView.zw;
				pool_c = texture2DLod(s_wlColor, uv, 0.0).rgb;
				float around = dot(texture2DLod(s_wlColor, uv + vec2(12.0, 0.0) * px, 0.0).rgb, lw)
					+ dot(texture2DLod(s_wlColor, uv - vec2(12.0, 0.0) * px, 0.0).rgb, lw)
					+ dot(texture2DLod(s_wlColor, uv + vec2(0.0, 6.0) * px, 0.0).rgb, lw)
					+ dot(texture2DLod(s_wlColor, uv - vec2(0.0, 6.0) * px, 0.0).rgb, lw);
				float own = dot(pool_c, lw);
				pool_ref = max((own + around) * 0.2, 0.5 * own);
			}
			add = Pool_Add(add, pool_c, pool_ref);
		}
		keep *= vec3(1.0, 1.0, 1.0) - clamp(add, 0.0, 1.0);
		float wglint = glint;
		if (wave_on && w > 0.0) {
			vec3 dl = t0.xyz + vec3(0.0, 0.0, u_wlWave[4].w) - wp;
			vec3 lg = normalize(vec3((dl.x - dl.y) * 0.70710678, (dl.x + dl.y) * 0.70710678, dl.z));
			vec3 hv = normalize(lg + Wc_View());
			wglint += u_wlWater.y * pow(clamp(dot(wnrm, hv), 0.0, 1.0), glint_sharp);
		}
		if (wglint > 0.0) {
			if (pave_level && u_wlPuddle.w > 0.001 && w > 0.0) {
				vec2 ld = wp.xy - t0.xy;
				float fwd = (ld.x + ld.y) * 0.70710678;
				float lat = abs(ld.x - ld.y) * 0.70710678;
				float ldl = max(length(ld), 1.0);
				float dir_k = pow(clamp(fwd / ldl, 0.0, 1.0), 2.0);
				float narrow = exp(-lat * lat / max(ldl * ldl * 0.22 + 9216.0, 1.0));
				wglint *= 1.0 + u_wlPuddle.w * 1.45 * dir_k * narrow * (0.50 + 0.50 * clamp(u_wlPave.w, 0.0, 1.5));
			}
			keep *= vec3(1.0, 1.0, 1.0) - clamp(t1.rgb * (w * wglint), 0.0, 1.0);
		}
	}
	vec3 outc = (vec3(1.0, 1.0, 1.0) - keep) * open_share * mix(1.0 - 0.95 * self_lit, 1.0, flash);		// As at the end of the other list.
	if (max(outc.r, max(outc.g, outc.b)) <= 0.0) {
		discard;
	}
	gl_FragColor = vec4(outc, 1.0);
#else
	vec3 dmul = vec3(1.0, 1.0, 1.0);	// The diffuse lights' multiply (GPU_LIGHT_DIFFUSE), applied after every other light.
	float dshade = 0.0;					// The cell shade at those lights (daylight 1), the largest.
	// Side and height on buildings: the building this pixel belongs to, if any.
	float bweight = 0.0;
	float bpos = 0.0;		// Across the footprint, -1 .. 1 (screen column).
	float bhn = 0.0;		// Up the building, 0 base .. 1 art top (screen row).
	vec4 b0 = vec4(0.0, 1.0, 0.0, 1.0);
	vec4 b2 = vec4(0.0, 0.0, 0.0, 0.0);
	vec4 b3 = vec4(0.0, 1.0, 0.0, 0.0);
	float bbody = 0.0;		// The share of the pixel that is that building's body: box fade, and its structure material (else elevation), so every sprite of the building counts whole.
	// A structure pixel lying on the building's base (a bib, the pad under a door: drawn flat, their depth one row from the ground) is ground, not body.
	float bflat = 0.0;
	/*
	 * The building whose body drew this pixel (its depth key; animations on the body hold the body's key), or -1.
	 * Lamp panel pools, and the side and height factors of lamp lights, keep the record the plain decode picks (_l
	 * values), as before v22.
	 */
	float bown = -1.0;
	vec4 owner_hit = vec4(0.0, 0.0, 0.0, -1.0);
	vec4 bown4 = vec4(0.0, 0.0, 0.0, 0.0);
	vec4 bown5 = vec4(0.0, 0.0, 0.0, 0.0);
	vec4 bvals_l = vec4(0.0, 0.0, 0.0, 0.0);
	vec4 b0_l = b0;
	vec4 b2_l = b2;
	vec4 b3_l = b3;
	float bflat_l = 0.0;
	float bbox_l = 0.0;
	float bcount = floor(v_color0.y + 0.5);
	if (u_wlBld.z > 0.0 && bcount > 0.5) {
		float plat = (wp.x - wp.y) * 0.70710678;
		float pdep = (wp.x + wp.y) * 0.70710678;
		float bsel = -1.0;
		float best = 1.0e9;
		bool ident = mark <= 0.0 && (mat_id < 0.5 || (mat_id > 1.5 && mat_id < 2.5));
		bool zkeys = u_wlZShape.z > 0.5;
		bool bown_hit = false;		// The owner's body box lies on this pixel's view ray.
		bool bown_key = false;		// The owner was found by its depth key, not by its body box alone.
		float osz0 = (at.y + 0.5 + u_wlProj.y) * (256.0 / 12.0);
		float osper = u_wlProj.w * (256.0 / 12.0);
		for (int k = 0; k < 1024; ++k) {
			if (float(k) >= bcount) {
				break;
			}
			float bi = Bld_Entry(floor(v_color0.x + 0.5) + float(k));
			float rb = u_wlBld.x + bi * 7.0;
			vec4 r1 = Data_At(rb + 1.0);
			if (plat >= r1.x && plat <= r1.y && pdep >= r1.z && pdep <= r1.w && r1.w - pdep < best) {
				best = r1.w - pdep;
				bsel = bi;
			}
			if (ident && !(bown_hit && bown_key)) {
				vec4 r4 = Data_At(rb + 4.0);
				bool by_key = zkeys && r4.x > 0.5 && abs(key - (r4.x - ZShape_At((cell.y - r4.z) * u_wlZShape.x + cell.x - r4.y))) < 0.5;
				bool by_box = !by_key && !bown_key && abs(r4.x) < 0.5;
				if (by_key || by_box) {
					vec4 r2 = Data_At(rb + 2.0);
					vec4 r3 = Data_At(rb + 3.0);
					/*
					 * Inside its screen box, and not a key that reads as flat ground on its base: a bib, the yard's
					 * apron or bare ground meets a body's keys by chance on thin lines and keeps the flat test.
					 */
					if (cell.x >= r2.y && cell.x <= r2.z && cell.y >= r2.w && cell.y <= r3.z && smoothstep(u_wlLook.x, u_wlLook.y, wp.z - r2.x) > 0.5) {
						vec4 r5 = Data_At(rb + 5.0);
						// Two bodies can write the same key at a pixel: the one whose body box its view ray meets wins.
						vec4 box_hit = Ray_Box(b, osz0, osper, r5, r2.x, r2.x + r4.w);
						bool hit = box_hit.w > -0.5;
						if (by_key ? (hit || !bown_key) : (hit && bown < -0.5)) {
							bown = bi;
							bown4 = r4;
							bown5 = r5;
							owner_hit = box_hit;
							bown_hit = hit;
							bown_key = by_key;
						}
					}
				}
			}
		}
		/*
		 * A building animation's pixel that no body key claims (the radar dish above the top deck writes no depth, so its key
		 * is the ground's behind the building): it belongs to the building whose screen box holds it and whose footprint
		 * stands nearest in front of the point that key gives. It is placed on that footprint's centre plane, at its column
		 * and row, as an upright sprite stands on its anchor, so lights weigh it by its true distance.
		 */
		if (anim_px && bown < -0.5) {
			float abest = 1.0e9;
			float asel = -1.0;
			for (int k = 0; k < 1024; ++k) {
				if (float(k) >= bcount) {
					break;
				}
				float bi = Bld_Entry(floor(v_color0.x + 0.5) + float(k));
				float rb = u_wlBld.x + bi * 7.0;
				vec4 r4 = Data_At(rb + 4.0);
				if (r4.x < -0.5) {
					continue;		// A light post's record (no owner): never an animation's building.
				}
				vec4 r1 = Data_At(rb + 1.0);
				vec4 r2 = Data_At(rb + 2.0);
				vec4 r3 = Data_At(rb + 3.0);
				float gap = r1.z + 64.0 - pdep;
				if (cell.x >= r2.y && cell.x <= r2.z && cell.y >= r2.w && cell.y <= r3.z && gap > 0.0 && gap < abest) {
					abest = gap;
					asel = bi;
				}
			}
			if (asel > -0.5) {
				float ab = u_wlBld.x + asel * 7.0;
				float a_c = Data_At(ab + 3.0).x / 0.70710678;
				float arow = a_c * (12.0 / 256.0) - 0.5 - u_wlProj.y;
				wp = vec3((a_c + b) * 0.5, (a_c - b) * 0.5, (arow - at.y) / u_wlProj.w);
				plat = (wp.x - wp.y) * 0.70710678;
				pdep = (wp.x + wp.y) * 0.70710678;
				bown = asel;
				bown4 = Data_At(ab + 4.0);
				bown5 = Data_At(ab + 5.0);
				bown_hit = true;
				bown_key = true;
				bsel = asel;
			}
		}
		if (bsel > -0.5) {
			float bb = u_wlBld.x + bsel * 7.0;
			b0_l = Data_At(bb);
			b2_l = Data_At(bb + 2.0);
			b3_l = Data_At(bb + 3.0);
			if (mat_id > 1.5 && mat_id < 2.5) {
				bflat_l = 1.0 - smoothstep(u_wlLook.x, u_wlLook.y, wp.z - b2_l.x);
			}
			float edge_l = min(min(at.x - b2_l.y, b2_l.z - at.x), min(at.y - b2_l.w, b3_l.z - at.y));
			bbox_l = smoothstep(0.0, u_wlBld.z, edge_l) * (1.0 - mark);
			bvals_l = Bld_Values(b0_l, b2_l, b3_l, wp, at, plat, mark, mat_id, bflat_l, false);
		}
		vec4 bvals = bvals_l;
		b0 = b0_l;
		b2 = b2_l;
		b3 = b3_l;
		bflat = bflat_l;
		if (bown > -0.5) {
			if (abs(bown - bsel) > 0.5) {
				float bb = u_wlBld.x + bown * 7.0;
				b0 = Data_At(bb);
				b2 = Data_At(bb + 2.0);
				b3 = Data_At(bb + 3.0);
			}
			bflat = 0.0;
			bvals = Bld_Values(b0, b2, b3, wp, at, plat, mark, mat_id, 0.0, true);
		}
		bweight = bvals.x;
		bpos = bvals.y;
		bhn = bvals.z;
		bbody = bvals.w;
	}

	// Unit shadows: this tile's casters, walked in light order alongside the light loop.
	float cfirst = floor(v_texcoord1.z + 0.5);
	float ccount = (u_wlCast.z > 0.5 && flash < 0.5) ? floor(v_texcoord1.w + 0.5) : 0.0;
	float cpos = 0.0;
	float clight = 1.0e9;
	float ccast = 0.0;
	if (ccount > 0.5) {
		vec2 ce = Cast_Entry(cfirst);
		clight = ce.x;
		ccast = ce.y;
	}
	/*
	 * A cliff face's depth key holds the row of the cell above it, so its decoded point lies about a cell behind the face
	 * and below that cell's ground: point lights then found the face a cell too far (a blast at its foot lit the ground
	 * to the cell edge and none of the face) and traced their shadows out through the cliff. No ground pixel lies below
	 * its own cell's ground height (Cell_Height reads the ground-only map: a structure's raised footprint does not count,
	 * so the bare ground of a light post's or a tower's cell is not walked), so such a pixel is walked along its view ray
	 * toward the viewer until it is out of that cell's ground: the point on the face (terrain pixels only; buildings keep
	 * theirs).
	 */
	vec3 face_p = wp;
#ifndef WORLDLIGHT_NO_FACE
	if (v_color0.b > 0.5 && count > 0.5 && shadows > 0.5 && mark <= 0.0 && mat_id < 1.5 && bbody <= 0.0 && bown < -0.5) {
		float hg0 = Ground_Height(wp.xy);
		float fgap = hg0 - wp.z;
		if (fgap > FACE_DEPTH) {
			vec3 ray_step = vec3(256.0 / 12.0, 256.0 / 12.0, 2.0 / u_wlProj.w);	// Two view rows toward the viewer.
			vec3 q_prev = wp;
			float d_prev = fgap;
			for (int k = 0; k < 24; ++k) {
				vec3 q = q_prev + ray_step;
				float d_curr = Ground_Height(q.xy) - q.z;
				if (d_curr <= FACE_DEPTH) {
					float frac = clamp((d_prev - FACE_DEPTH) / max(d_prev - d_curr, 1.0), 0.0, 1.0);
					vec3 hit_p = mix(q_prev, q, frac);
					face_p = mix(wp, hit_p, smoothstep(FACE_DEPTH, FACE_DEPTH + 32.0, fgap));
					break;
				}
				q_prev = q;
				d_prev = d_curr;
			}
		}
	}
#endif
	// Continuous slope surface point along the view ray on 1-level slopes: removes tile/ramp depth-key quantization before lighting and shadows.
	vec3 smooth_p = face_p;
	if (mark <= 0.0 && shadows > 0.5 && (mat_id > 0.5 ? (mat_id < 1.5 || bflat > 0.5) : (bbody <= 0.0))) {
		float hg_face = Ground_Height(face_p.xy);
		if (abs(hg_face - face_p.z) < 96.0) {
			vec2 cc = (floor(face_p.xy / 256.0 - 0.5) + 0.5) * 256.0;
			float h00 = Cell_Height(cc);
			float h10 = Cell_Height(cc + vec2(256.0, 0.0));
			float h01 = Cell_Height(cc + vec2(0.0, 256.0));
			float h11 = Cell_Height(cc + vec2(256.0, 256.0));
			float step_max = max(max(abs(h10 - h00), abs(h01 - h00)), max(abs(h11 - h10), abs(h11 - h01)));
			if (step_max <= 130.0) {
				float ray_k = u_wlProj.w * (256.0 / 12.0);
				vec2 xy1 = face_p.xy - vec2_splat(0.5 * (face_p.z - hg_face) * ray_k);
				float z2 = Ground_Height(xy1);
				vec2 xy2 = face_p.xy - vec2_splat(0.5 * (face_p.z - z2) * ray_k);
				float sw = 1.0 - smoothstep(48.0, 96.0, abs(face_p.z - z2));
				if (mat_id > 1.5) {
					sw *= bflat;
				}
				smooth_p = mix(face_p, vec3(xy2, z2), sw);
			}
		}
	}
	// A deck well above its cell's ground (about two levels, eased) takes no light from below its top: a lamp under the span leaves it dark.
	float deck_up = deck_px ? smoothstep(156.0, 260.0, wp.z - Ground_Height(wp.xy)) : 0.0;
	vec3 pool_c = vec3(0.0, 0.0, 0.0);
	float pool_ref = -1.0;		// Read at the first tower pool that reaches this pixel.
	// A non-ground pixel's own point for tower beams, rebuilt at the first beam that needs it.
	float body_state = 0.0;
	vec3 body_p = wp;
	vec3 body_n = vec3(0.0, 0.0, 1.0);
	bool body_box = false;
	float body_face = -1.0;		// Owned pixels (bown): the box face it lies on, 0 roof, 1 +X, 2 +Y.
	float body_top = 0.0;		// Owned pixels: the roof's height above the base in its column.
	float body_edge = 0.0;		// Owned pixels: view rows above the roof's front edge (> 0 roof, < 0 face).
	float body_nface = 1.0;		// Owned pixels: the front face nearer the roof's edge, 1 +X, 2 +Y.
	float body_up = 0.0;		// Its height above the ground under it (step 1), when not on a box.
	bool low_box = false;		// Placed on the box of a low wall standing on its cell (u_wlLow).
	float low_base = 0.0;		// That wall's ground height.
	vec3 dbg = vec3(0.0, 0.0, 0.0);
	bool dbg_on = false;
	bool lamp_n_done = false;
	vec3 lamp_n = vec3(0.0, 0.0, 1.0);	// The baked normal averaged over a 5 x 5 texel box, for key lights.
	// Where the surface of a structure's or an object's pixel stands and its normal (right, toward the viewer, up), found at the first lamp post.
	bool side_done = false;
	vec3 side_p = wp;
	vec3 side_n = vec3(0.0, 0.0, 1.0);
	for (int i = 0; i < 4096; ++i) {
		if (float(i) >= count) {
			break;
		}
		float li = floor(Index_At(first + float(i)) + 0.5);
		float base = li * 4.0;
		vec4 t0 = Data_At(base);
		vec4 t1 = Data_At(base + 1.0);
		vec4 t2 = Data_At(base + 2.0);
		vec4 t3 = Data_At(base + 3.0);
		float flags = floor((t0.w + 0.5) / 8.0);
		float kind = t0.w - flags * 8.0;
		float reach = max(t1.w, 1.0);
		float w = 0.0;
		float w_streak = 0.0;
		bool disc_body = false;		// A tower beam on a non-ground pixel, already shaped by Tower_Face.
		float own_k = 0.0;			// A key light on its own building's body: share taken from w_own.
		float w_own = 0.0;
		bool lamp_light = fract(floor(flags / 16.0) * 0.5) > 0.25;
		bool lamp_key = lamp_light && fract(floor(flags / 32.0) * 0.5) > 0.25;
		bool panel = fract(floor(flags / 64.0) * 0.5) > 0.25;
		bool soft = flash < 0.5 && fract(floor(flags / 128.0) * 0.5) > 0.25;
		vec2 soft_g = vec2(0.0, 0.0);	// A soft light's smooth ground point, from its centre.
		bool own_falloff = fract(floor(flags / 256.0) * 0.5) > 0.25;
		bool diffuse = kind < 0.5 && fract(floor(flags / 512.0) * 0.5) > 0.25;
		bool blast = flash > 0.5 && kind < 0.5 && !panel && !diffuse;
		bool own_body = kind < 0.5 && fract(floor(flags / 1024.0) * 0.5) > 0.25;
		bool by_side = panel && u_wlMat[5].w > 0.5 && (abs(mat_id - 2.0) < 0.5 || abs(mat_id - 4.0) < 0.5);

		float flat_l = panel ? bflat_l : bflat;
		if (own_body) {
			/*
			 * A structure's light on its own body (GPU_LIGHT_OWN_BODY, ownbodylight.h): that building's body pixels only,
			 * falling off in screen space from the pixel the light projects to, shaped by the averaged baked normal against
			 * the light standing off the surface and by the AO, as the body key light below.
			 */
			if (bbody > 0.0 && abs(b0.x - t3.x) < 2.0 && abs(b3.x - t3.y) < 2.0) {
				if (!lamp_n_done) {
					lamp_n_done = true;
					lamp_n = Lamp_Normal(uv, mat_id, mat_tan);
				}
				vec2 lpx = vec2((t0.x - t0.y) * (24.0 / 256.0) - u_wlProj.x,
					(t0.x + t0.y) * (12.0 / 256.0) - u_wlProj.y - t0.z * u_wlProj.w);
				vec2 s = at + 0.5 - lpx;
				float rpx = max(reach * u_wlLamp[1].z, 4.0);
				float qo = min(dot(s, s) / (rpx * rpx), 1.0);
				vec3 lt = normalize(vec3(-s.x, s.y, max(u_wlLamp[0].x * rpx, 1.0)));
				float fw = clamp((dot(lamp_n, lt) + u_wlLamp[1].y) / (1.0 + u_wlLamp[1].y), 0.0, 1.0);
				w = (1.0 - qo) * (1.0 - qo) * mix(u_wlLamp[0].y, u_wlLamp[0].z, fw);
				w *= (1.0 - u_wlLamp[1].x * (1.0 - mat_ao)) * bbody;
			}
		} else if (kind < 0.5) {
			bool cast_blast = blast && shadows > 0.5 && fract(floor(flags * 0.25) * 0.5) > 0.25;
			vec3 eval_p = (cast_blast && owner_hit.w > -0.5) ? owner_hit.xyz : smooth_p;
			if (!soft && !blast) {
				float plane_z = panel ? (shadows > 0.5 ? Ground_Height(t0.xy - t3.xy * 40.0) : t0.z - 140.0) : t0.z;
				float flat_w = (mark > 0.0) ? 0.0 : ((mat_id > 0.5) ? ((mat_id < 1.5) ? 1.0 : flat_l) : (1.0 - bbody));
				float dz = smooth_p.z - plane_z;
				// A diffuse light keeps its flat pixels on its plane at any height: the alpha image's footprint on the screen.
				float slope_w = flat_w * (diffuse ? 1.0 : (1.0 - smoothstep(130.0, 234.0, abs(dz))));
				if (slope_w > 0.0) {
					vec2 view_xy = smooth_p.xy - vec2_splat(0.5 * dz * u_wlProj.w * (256.0 / 12.0));
					vec3 view_p = vec3(view_xy, panel ? smooth_p.z : plane_z);
					eval_p = mix(smooth_p, view_p, slope_w);
				}
			}
			if (soft) {
				/*
				 * A pixel on a Tiberium sprite has the sprite's one depth key, so wp above steps once per cell along X + Y and a
				 * pool read from it shows the cells. The pixel's own screen row on the light's level gives a smooth ground point.
				 */
				float srow = at.y + t0.z * u_wlProj.w;
				float sa = (srow + 0.5 + u_wlProj.y) * (256.0 / 12.0);
				soft_g = vec2((sa + b) * 0.5, (sa - b) * 0.5) - t0.xy;
				w = Soft_Profile(sqrt(dot(soft_g, soft_g)) / reach);
			} else if (panel) {
				float ground_inc = (mat_id < 1.5) ? 1.0 : flat_l;
				w = Panel_Weight(eval_p, t0.xyz, t3.xy, reach, t2.x, ground_inc);
				if (by_side) {
					if (!side_done) {
						side_done = true;
						// The maps are gentle: a thing's normal leans out so many times as far. A house has its walls, and its map is that of the 1999 picture.
						vec3 tn = normalize(vec3(mat_tan.xy * ((mat_id < 3.0) ? 1.0 : 2.5), max(mat_tan.z, 0.1)));
						side_n = tn.x * vec3(1.0, 0.0, 0.0) + tn.y * vec3(0.0, -u_wlVox[2].y, u_wlVox[2].x) + tn.z * vec3(0.0, u_wlVox[2].x, u_wlVox[2].y);
						vec4 hit = vec4(0.0, 0.0, 0.0, -1.0);
						if (bown > -0.5) {
							// On its building's body box, whose roof stands at the height of the pixel's column, as for a tower's beam below.
							vec4 b6 = Data_At(u_wlBld.x + bown * 7.0 + 6.0);
							float top = bown4.w;
							if (b6.x > -0.5 && b6.z > 0.5) {
								float pc = clamp((b - b6.y) * (24.0 / 256.0), 0.0, b6.z - 1.0);
								float p0 = floor(pc);
								top = mix(Roof_At(b6.x, p0), Roof_At(b6.x, min(p0 + 1.0, b6.z - 1.0)), pc - p0);
							}
							hit = Ray_Box(b, (at.y + 0.5 + u_wlProj.y) * (256.0 / 12.0), u_wlProj.w * (256.0 / 12.0), bown5, b2.x, b2.x + top);
						}
						if (hit.w > -0.5) {
							// From the left wall to the right one the normal turns over the middle of the front, so a round house has no edge there.
							float turn = clamp((b - bown5.z + bown5.w) * 4.0 / max(bown5.z - bown5.x + bown5.w - bown5.y, 1.0), -1.0, 1.0);
							vec3 wall = (hit.w < 0.5) ? vec3(0.0, 0.0, 1.0) : normalize(vec3(turn, 1.0, 0.0));
							side_p = hit.xyz;
							side_n = normalize(wall + side_n - vec3(0.0, u_wlVox[2].x, u_wlVox[2].y));
						} else {
							// Its key lies up to a cell row nearer than the picture's foot, and a third of a row nearer with every row up.
							float hg = (shadows > 0.5) ? clamp(Ground_Height(wp.xy), 0.0, max(wp.z, 0.0)) : 0.0;
							float rows = max(ground_row - at.y - hg * u_wlProj.w, 0.0);
							float nearer = min(rows, 12.0);
							float ia = (ground_row - nearer - 0.25 * (rows - nearer) + 0.5 + u_wlProj.y) * (256.0 / 12.0);
							side_p = vec3((ia + b) * 0.5, (ia - b) * 0.5, hg + 0.75 * (rows - nearer) / u_wlProj.w);
						}
					}
					w = mix(Panel_Side(side_p, side_n, t0.xyz, t3.xy, reach, t2.x) * (1.0 - mat_s.y * (1.0 - mat_ao)), w, flat_l);
				}
			} else if (diffuse) {
				vec3 d = eval_p - t0.xyz;
				d.z *= t2.x;
				float dz_gate = 1.0 - smoothstep(72.0, 180.0, abs(wp.z - t0.z));
				w = Diffuse_Profile(length(d) / reach, t3.x, t3.y, t3.z) * dz_gate;
			} else {
				// POINT: (1 - d^2)^2 over a sphere, height distance scaled.
				vec3 d = eval_p - t0.xyz;
				d.z *= t2.x;
				float q = dot(d, d) / (reach * reach);
				w = (q < 1.0) ? (1.0 - q) * (1.0 - q) : 0.0;
				if (blast && w > 0.0) {
					w /= 1.0 + 3.0 * q;
					if (mark <= 0.0 && mat_id < 1.5) {
						vec3 dl = vec3(t0.xy, max(t2.y, t0.z + 48.0)) - eval_p;
						vec3 lg = vec3((dl.x - dl.y) * 0.70710678, (dl.x + dl.y) * 0.70710678, dl.z) / max(length(dl), 1.0);
						w *= 0.16 + 0.84 * Mat_Wrap(mat_id > 0.5 ? dot(mat_n, lg) : lg.z);
					}
				}
				if (spot_style && !lamp_light && !own_falloff && q < 1.0) {
					w = Spot_Profile(sqrt(q));
				}
			}
			if (fract(flags * 0.5) > 0.25) {
				w *= smoothstep(30.0, 90.0, wp.z - t0.z);	// Objects only (not the ground).
			}
			if (deck_up > 0.0 && !soft) {
				w *= 1.0 - deck_up * smoothstep(56.0, 160.0, wp.z - max(t0.z, t2.y));
			}
			if (blast && mark > 0.0 && t3.z > 0.0) {
				// Marked pixels (units) hold no depth of their own: the old glow's screen ellipse.
				float rx = t3.z;
				float ry = max(1.0, floor(rx * 0.5));
				vec2 s = at - t3.xy;
				float qs = (s.x * s.x) / (rx * rx) + (s.y * s.y) / (ry * ry);
				float ws = (qs < 1.0) ? (1.0 - qs) * (1.0 - qs) : 0.0;
				w = mix(w, ws / (1.0 + 3.0 * qs), mark);
			}
			if (shadows > 0.5 && w > u_wlShad2.y && fract(floor(flags * 0.25) * 0.5) > 0.25 && t3.w < 0.999) {
				float shad = panel ? mix(0.18, 1.0, Shadow_Map_Soft(by_side ? side_p : smooth_p, vec3(t0.xy, t2.y), t2.z, false, 1.85))
					: (cast_blast ? Shadow_Map_Soft(eval_p, vec3(t0.xy, t2.y), t2.z, false, 1.45) : Shadow(smooth_p, vec3(t0.xy, t2.y), t2.z));
				float self_skip = (panel && mat_id > 1.5 && mat_id < 2.5) ? max(max(bvals_l.w, bbody), bflat_l * bbox_l) : 0.0;
				w *= mix(shad, 1.0, max(t3.w, self_skip));	// t3.w: share left out (none by day).
			}
			if (t2.w > 0.5) {
				/*
				 * A structure's own light (t2.w: its footprint radius, leptons). The CPU draws this
				 * light as a glow under the sprites, so the structure itself is lit only by its
				 * cell tint; here its body above the ground keeps a fifth of the light at most, so
				 * it is lit modestly and never washed out (2026-11-15). For lightpost panels, exclude
				 * only the post's own pole/head sprite centered behind the overhanging arms.
				 */
				vec2 own_xy = panel ? (t0.xy - t3.xy * 40.0) : t0.xy;
				float inside = 1.0 - smoothstep(t2.w * 0.85, t2.w * 1.15, length(wp.xy - own_xy));
				float base_z = panel ? (shadows > 0.5 ? Ground_Height(own_xy) : t0.z - 140.0) : t0.z;
				float up = smoothstep(20.0, 60.0, wp.z - base_z);
				if (panel) {
					up *= (mat_id > 0.5 && mat_id < 1.5) ? 0.0 : (1.0 - bflat_l);
				}
				w *= 1.0 - (panel ? 0.95 : 0.8) * inside * up;
			}
			if (lamp_key && bbody > 0.0 && abs(b0.x - t3.x) < 2.0 && abs(b3.x - t3.y) < 2.0) {
				// Key light on its own building: screen distance and the averaged baked normal against the light standing off the surface, plus the even fill.
				if (!lamp_n_done) {
					lamp_n_done = true;
					lamp_n = Lamp_Normal(uv, mat_id, mat_tan);
				}
				vec2 lpx = vec2((t0.x - t0.y) * (24.0 / 256.0) - u_wlProj.x,
					(t0.x + t0.y) * (12.0 / 256.0) - u_wlProj.y - t0.z * u_wlProj.w);
				vec2 s = at + 0.5 - lpx;
				float rpx = max(reach * u_wlLamp[1].z, 4.0);
				float qo = min(dot(s, s) / (rpx * rpx), 1.0);
				vec3 lt = normalize(vec3(-s.x, s.y, max(u_wlLamp[0].x * rpx, 1.0)));
				float fw = clamp((dot(lamp_n, lt) + u_wlLamp[1].y) / (1.0 + u_wlLamp[1].y), 0.0, 1.0);
				w_own = (1.0 - qo) * (1.0 - qo) * mix(u_wlLamp[0].y, u_wlLamp[0].z, fw);
				w_own = u_wlLamp[1].w + (1.0 - u_wlLamp[1].w) * w_own;
				w_own *= 1.0 - u_wlLamp[1].x * (1.0 - mat_ao);
				w_own += u_wlLamp[0].w * mat_em * (1.0 - qo);
				own_k = bbody;
			}
		} else if (kind < 2.5) {
			bool mat_on = u_wlMat[0].x > 0.5;
			bool terrain = mat_id > 0.5 && mat_id < 1.5;
			bool marked_ground = (water_mark > 0.5 && mat_id < 0.5) || (pave_mark > 0.5 && !mat_on);
			if (marked_ground && shadows > 0.5 && wp.z - Occ_At(wp.xy) > 24.0) {
				marked_ground = false;
			}
			bool ground_pix = terrain || marked_ground || bflat > 0.5;
			bool lamp_above = (kind < 1.5) && (t2.y > t0.z + 32.0);
			bool need_body = (kind < 1.5) ? lamp_above : true;
			if (need_body && u_wlTower.w > 0.0 && mat_on && !ground_pix && body_state < 0.5) {
				body_state = 1.0;
				// Along this pixel's view ray X - Y = b; s = X + Y grows toward the viewer with the height.
				float sz0 = (at.y + 0.5 + u_wlProj.y) * (256.0 / 12.0);
				float sper = u_wlProj.w * (256.0 / 12.0);
				if (bown > -0.5) {
					// The roof stands at its column's height (b6, linear between columns), not at the type's tallest art.
					vec4 b6 = Data_At(u_wlBld.x + bown * 7.0 + 6.0);
					body_top = bown4.w;
					if (b6.x > -0.5 && b6.z > 0.5) {
						float pc = clamp((b - b6.y) * (24.0 / 256.0), 0.0, b6.z - 1.0);
						float p0 = floor(pc);
						body_top = mix(Roof_At(b6.x, p0), Roof_At(b6.x, min(p0 + 1.0, b6.z - 1.0)), pc - p0);
					}
					vec4 ubox = bown5;
					vec4 hit = Ray_Box(b, sz0, sper, ubox, b2.x, b2.x + body_top);
					float s_back = max(2.0 * ubox.x - b, 2.0 * ubox.y + b);
					bool on_back = false;
					if (hit.w < -0.5 && s_back <= min(2.0 * ubox.z - b, 2.0 * ubox.w + b) && s_back > sz0 + (b2.x + body_top) * sper) {
						// Above its column's roof (a chimney, an antenna): on the box's back edge, where the roof puts a column's top pixel.
						hit = vec4((s_back + b) * 0.5, (s_back - b) * 0.5, (s_back - sz0) / sper, 0.0);
						on_back = true;
					}
					if (hit.w < -0.5) {
						// Art beyond its body box (over a pad): the whole foundation, else the ray's point on its base.
						float fhx = b3.w;
						float fhy = b0.y * 1.41421356 - fhx;
						float fcx = (b0.x + b3.x) * 0.70710678;
						float fcy = (b3.x - b0.x) * 0.70710678;
						ubox = vec4(fcx - fhx, fcy - fhy, fcx + fhx, fcy + fhy);
						body_top = bown4.w;
						hit = Ray_Box(b, sz0, sper, ubox, b2.x, b2.x + body_top);
					}
					if (hit.w > -0.5) {
						body_box = true;
						body_p = hit.xyz;
						body_face = hit.w;
						body_n = (hit.w < 0.5) ? vec3(0.0, 0.0, 1.0) : ((hit.w < 1.5) ? vec3(0.70710678, 0.70710678, 0.0) : vec3(-0.70710678, 0.70710678, 0.0));
						float sx_face = 2.0 * ubox.z - b;
						float sy_face = 2.0 * ubox.w + b;
						body_nface = (sx_face < sy_face) ? 1.0 : 2.0;
						body_edge = on_back ? 1.0e4 : (min(sx_face, sy_face) - sz0 - (b2.x + body_top) * sper) * (12.0 / 256.0);
					} else {
						float sb = sz0 + b2.x * sper;
						body_p = vec3((sb + b) * 0.5, (sb - b) * 0.5, b2.x);
					}
				} else {
					float hg = (shadows > 0.5) ? clamp(Occ_At(wp.xy), 0.0, max(wp.z, 0.0)) : 0.0;
					float up_rows = max(ground_row - at.y - hg * u_wlProj.w, 0.0);
					float ia = (ground_row - 0.25 * up_rows + 0.5 + u_wlProj.y) * (256.0 / 12.0);
					body_up = 0.75 * up_rows / u_wlProj.w;
					body_p = vec3((ia + b) * 0.5, (ia - b) * 0.5, hg + body_up);
					if (u_wlBld.z > 0.0 && bcount > 0.5 && (mat_id < 0.5 || (mat_id > 1.5 && mat_id < 2.5))) {
						float best_s = -1.0e9;
						float best_err = 1.0e9;
						for (int k = 0; k < 1024; ++k) {
							if (float(k) >= bcount) {
								break;
							}
							float bb = u_wlBld.x + Bld_Entry(floor(v_color0.x + 0.5) + float(k)) * 7.0;
							vec4 q0 = Data_At(bb);
							vec4 q2 = Data_At(bb + 2.0);
							vec4 q3 = Data_At(bb + 3.0);
							float hx = q3.w;
							float hy = q0.y * 1.41421356 - hx;
							if (hx <= 0.0 || hy <= 0.0) {
								continue;
							}
							float cx = (q0.x + q3.x) * 0.70710678;
							float cy = (q3.x - q0.x) * 0.70710678;
							float sx_face = 2.0 * (cx + hx) - b;
							float sy_face = 2.0 * (cy + hy) + b;
							float s_roof = sz0 + (q2.x + q3.y) * sper;
							float lo = max(max(2.0 * (cx - hx) - b, 2.0 * (cy - hy) + b), sz0 + q2.x * sper);
							float hi = min(min(sx_face, sy_face), s_roof);
							float ia_k = (ground_row - 0.25 * max(ground_row - at.y - q2.x * u_wlProj.w, 0.0) + 0.5 + u_wlProj.y) * (256.0 / 12.0);
							if (hi >= lo && abs(hi - ia_k) < min(best_err, u_wlTower.w)) {
								best_err = abs(hi - ia_k);
								best_s = hi;
								body_n = (s_roof <= min(sx_face, sy_face)) ? vec3(0.0, 0.0, 1.0)
									: ((sx_face < sy_face) ? vec3(0.70710678, 0.70710678, 0.0) : vec3(-0.70710678, 0.70710678, 0.0));
							}
						}
						if (best_s > -1.0e8) {
							body_box = true;
							body_p = vec3((best_s + b) * 0.5, (best_s - b) * 0.5, (best_s - sz0) / sper);
						}
					}
					if (!body_box && u_wlLow.x > 0.5 && shadows > 0.5) {
						for (int j = 0; j < 5; ++j) {
							float ss = sz0 + (hg + u_wlLow.y * (1.0 - 0.25 * float(j))) * sper;
							vec2 pc = (floor(vec2(ss + b, ss - b) * (0.5 / 256.0)) + 0.5) * 256.0;
							vec4 oc = texture2DLod(s_wlOcc, pc * u_wlOcc.xy, 0.0);
							float lh = oc.a * u_wlOcc.z;
							float s_back = pc.x + pc.y - 256.0;
							float z0 = oc.b * u_wlOcc.z;
							vec4 lbox = vec4(pc - vec2_splat(128.0), pc + vec2_splat(128.0));
							vec4 hit = Ray_Box(b, sz0, sper, lbox, z0, z0 + lh);
							if (lh > 0.5 && hit.w > -0.5 && ia >= s_back - u_wlLow.z && ia <= s_back + 512.0 + u_wlLow.w) {
								float sx_face = 2.0 * lbox.z - b;
								float sy_face = 2.0 * lbox.w + b;
								body_edge = (min(sx_face, sy_face) - sz0 - (z0 + lh) * sper) * (12.0 / 256.0);
								body_box = true;
								low_box = true;
								low_base = z0;
								body_top = lh;
								body_p = hit.xyz;
								body_face = hit.w;
								body_n = (hit.w < 0.5) ? vec3(0.0, 0.0, 1.0) : ((hit.w < 1.5) ? vec3(0.70710678, 0.70710678, 0.0) : vec3(-0.70710678, 0.70710678, 0.0));
								body_nface = (sx_face < sy_face) ? 1.0 : 2.0;
								break;
							}
						}
					}
				}
			}
			if (kind < 1.5) {
				bool past_lamp = lamp_above && (wp.z > t2.y - 16.0 || wp.z < t0.z - 2.0 * (t2.y - t0.z));
				if (u_wlTower.w > 0.0 && lamp_above && mat_on && !ground_pix) {
					if (bown > -0.5) {
						float ohx = b3.w;
						float ohy = b0.y * 1.41421356 - ohx;
						disc_body = abs(t3.x - (b0.x + b3.x) * 0.70710678) > ohx || abs(t3.y - (b3.x - b0.x) * 0.70710678) > ohy;
					} else {
						disc_body = length(body_p.xy - t3.xy) >= t2.z;
					}
				}
				bool traced = shadows > 0.5 && fract(floor(flags * 0.25) * 0.5) > 0.25;
				float apex = max(t3.z, t2.y);
				if (u_wlMode.w > 0.5 && length(wp.xy - t0.xy) < 3.0 * reach) {
					dbg_on = true;
					dbg = vec3(low_box ? 1.0 : 0.0, (body_state > 0.5) ? clamp(max(body_up, body_p.z - low_base) / 256.0, 0.02, 1.0) : 0.0, ground_pix ? 0.5 : (body_box ? 1.0 : 0.0));
				}
				if (disc_body && body_p.z < t2.y - 16.0 && body_p.z > t0.z - 2.0 * (t2.y - t0.z)) {
					float roof_share = 0.0;
					bool boxed = (bown > -0.5 || low_box) && body_box;
					float box_base = low_box ? low_base : b2.x;
					if (boxed) {
						roof_share = (u_wlLook.w > 0.0) ? smoothstep(-u_wlLook.w, u_wlLook.w, body_edge) : step(body_face, 0.5);
					}
					float w_roof = 0.0;
					if (roof_share > 0.0) {
						float kr = (apex - t0.z) / (apex - body_p.z);
						float dr = length(t3.xy + (body_p.xy - t3.xy) * kr - t0.xy) / reach;
						if (dr < 1.0) {
							float inner_r = clamp(t2.x, 0.0, 0.99);
							float rr = (dr <= inner_r) ? 1.0 : 1.0 - (dr - inner_r) / (1.0 - inner_r);
							vec3 dl = vec3(t3.xy, apex) - body_p;
							vec3 lg = normalize(vec3((dl.x - dl.y) * 0.70710678, (dl.x + dl.y) * 0.70710678, dl.z));
							float roof_f = (mat_id > 0.5) ? Mat_Factor(lg, mat_id, mat_n, mat_ao, mat_spec, mat_s) : 1.0;
							w_roof = rr * rr * (3.0 - 2.0 * rr) * min(kr * kr, u_wlTower.z) * roof_f;
							if (traced && w_roof > u_wlShad2.y) {
								w_roof *= Shadow_Map(body_p, vec3(t3.xy, apex), t2.z, true);
							}
						}
					}
					float w_face = 0.0;
					if (roof_share < 1.0) {
						bool on_roof = boxed && body_face < 0.5;
						float fface = on_roof ? body_nface : body_face;
						vec3 fn = on_roof ? ((fface < 1.5) ? vec3(0.70710678, 0.70710678, 0.0) : vec3(-0.70710678, 0.70710678, 0.0)) : body_n;
						float apex_b = (body_box && !low_box) ? t2.y : apex;
						float kc = (apex_b - t0.z) / (apex_b - body_p.z);
						vec2 gb = t3.xy + (body_p.xy - t3.xy) * kc - t0.xy;
						float db = length(gb) / reach;
						if (db < 1.0) {
							float inner_b = clamp(t2.x, 0.0, 0.99);
							float rb = (db <= inner_b) ? 1.0 : 1.0 - (db - inner_b) / (1.0 - inner_b);
							vec3 dl = vec3(t3.xy, t2.y) - body_p;
							vec3 lg = normalize(vec3((dl.x - dl.y) * 0.70710678, (dl.x + dl.y) * 0.70710678, dl.z));
							float face = Tower_Face(lg, fn, body_box, mat_id, mat_tan, mat_ao, mat_spec, mat_s);
							if (!body_box) {
								float flat_f = (mat_id > 0.5) ? Mat_Factor(lg, mat_id, mat_n, mat_ao, mat_spec, mat_s) : 1.0;
								face = mix(face, flat_f, 1.0 - smoothstep(16.0, 56.0, body_up));
							}
							w_face = rb * rb * (3.0 - 2.0 * rb) * min(kc * kc, u_wlTower.z) * face;
							if (traced && w_face > u_wlShad2.y) {
								w_face *= Shadow_Map(body_p, vec3(t3.xy, t2.y), t2.z, true);
							}
						}
						if (boxed) {
							vec3 fp = vec3(body_p.xy + ((fface < 1.5) ? vec2(1.0, 0.0) : vec2(0.0, 1.0)) * u_wlTower2.z, box_base);
							float kf = (apex - t0.z) / (apex - fp.z);
							float df = length(t3.xy + (fp.xy - t3.xy) * kf - t0.xy) / reach;
							if (df < 1.0 && fp.z < t2.y - 16.0 && fp.z > t0.z - 2.0 * (t2.y - t0.z)) {
								float inner_f = clamp(t2.x, 0.0, 0.99);
								float rf = (df <= inner_f) ? 1.0 : 1.0 - (df - inner_f) / (1.0 - inner_f);
								float ws = rf * rf * (3.0 - 2.0 * rf) * u_wlTower2.x * mix(1.0, u_wlTower2.y, clamp((body_p.z - box_base) / max(body_top, 1.0), 0.0, 1.0));
								ws *= 1.0 - mat_s.y * (1.0 - mat_ao);
								if (traced && ws > u_wlShad2.y) {
									ws *= Shadow_Map(fp, vec3(t3.xy, apex), t2.z, true);
								}
								w_face = max(w_face, ws);
							}
						}
					}
					w = mix(w_face, w_roof, roof_share);
				}
				bool cone = lamp_above && !past_lamp && (ground_pix || !mat_on);
				vec3 gp = (bown > -0.5 && body_state > 0.5) ? body_p : wp;
				vec2 g = gp.xy - t0.xy;
				if (cone) {
					g = t3.xy + (wp.xy - t3.xy) * ((apex - t0.z) / (apex - wp.z)) - t0.xy;
					float dz = wp.z - t0.z;
					vec2 g_view = wp.xy - vec2_splat(0.5 * dz * u_wlProj.w * (256.0 / 12.0)) - t0.xy;
					g = mix(g_view, g, smoothstep(130.0, 234.0, abs(dz)));
				}
				float dd = sqrt(dot(g, g)) / reach;
				if (dd < 1.0 && !past_lamp && !disc_body) {
					float inner = clamp(t2.x, 0.0, 0.99);
					float r = (dd <= inner) ? 1.0 : 1.0 - (dd - inner) / (1.0 - inner);
					w = r * r * (3.0 - 2.0 * r);
					if (!(cone && traced)) {
						w *= 1.0 - clamp((t0.z - gp.z - 60.0) / 120.0, 0.0, 1.0);
					}
					float above_pool = 1.0 - smoothstep(16.0, 56.0, gp.z - t0.z);
					w *= (cone && ground_pix) ? mix(1.0, above_pool, deck_up) : above_pool;
					if (traced && w > u_wlShad2.y) {
						w *= Shadow_Map(gp, vec3(t3.xy, cone ? apex : t2.y), t2.z, true);
					}
				}
			} else {
				// POOL: unified terrain-projected tapered headlight beam (optional dual-lobe + vertical wall splash).
				// t0 = (w0 + half_sep/256, spread, ref_z, kind/flags), t1 = (r, g, b, reach),
				// t2 = (lamp.x, lamp.y, lamp.z, cut), t3 = (dir.x, dir.y, slope, start).
				bool pool_wall = (bown > -0.5 || low_box) && body_box && body_face > 0.5 && !ground_pix;
				vec3 pp = pool_wall ? body_p : smooth_p;
				vec2 rel = pp.xy - t2.xy;
				float along = dot(rel, t3.xy);
				float perp_s = rel.x * t3.y - rel.y * t3.x;
				float w0 = max(floor(t0.x), 8.0);
				float half_sep = fract(t0.x) * 256.0;
				float spread = max(t0.y, 0.05);
				bool tight = fract(floor(flags / 2048.0) * 0.5) > 0.25;
				float max_w = ((half_sep > 2.0) ? (half_sep + max(w0 * 0.62, 16.0)) : w0) + spread * max(along, 0.0);
				if (along > t3.w - 48.0 && along < reach && abs(perp_s) < max_w) {
					float onset = smoothstep(t3.w - 36.0, t3.w + 56.0, along);
					float start0 = max(t3.w, 0.0);
					float u = clamp((along - start0) / max(reach - start0, 1.0), 0.0, 1.0);
					float len_fall = (1.0 - u) * (1.0 - u) * (1.0 + 0.45 * u);
					float lat_w = Pool_Lateral(perp_s, w0, half_sep, spread, along, tight);
					w = onset * len_fall * lat_w;
					w *= 1.0 - smoothstep(t2.w, t2.w + 64.0, along);
					float beam_z = t2.z - t3.z * max(along, 0.0);
					if (pool_wall) {
						vec3 dl = t2.xyz - body_p;
						vec3 lg = normalize(vec3((dl.x - dl.y) * 0.70710678, (dl.x + dl.y) * 0.70710678, dl.z));
						float face_cos = dot(body_n, lg);
						if (face_cos <= 0.0) {
							w = 0.0;
						} else {
							w *= (0.12 + 0.88 * face_cos);
							w *= 1.0 - clamp((body_p.z - beam_z - 105.0) / 140.0, 0.0, 1.0);
							w *= 1.0 - clamp((t0.z - body_p.z - 64.0) / 96.0, 0.0, 1.0);
							if (mat_id > 1.5 && mat_id < 4.5) {
								w *= Mat_Factor(lg, mat_id, mat_n, mat_ao, mat_spec, mat_s);
							}
							if (shadows > 0.5 && w > u_wlShad2.y && fract(floor(flags * 0.25) * 0.5) > 0.25) {
								w *= Shadow(body_p + vec3((body_face < 1.5) ? vec2(24.0, 0.0) : vec2(0.0, 24.0), 0.0), t2.xyz, 0.0);
							}
						}
						disc_body = true;
					} else {
						w *= 1.0 - clamp((smooth_p.z - beam_z - 90.0) / 140.0, 0.0, 1.0);
						w *= 1.0 - clamp((t0.z - smooth_p.z - 48.0) / max(reach * 0.45, 1.0), 0.0, 1.0);
						if (shadows > 0.5 && w > u_wlShad2.y && fract(floor(flags * 0.25) * 0.5) > 0.25) {
							w *= Shadow(face_p, t2.xyz, 0.0);
						}
					}
				}
			}
		} else {
			// FLARE: a lamp on its structure, hidden where something nearer than the structure's
			// front stands over it (a structure in front writes a smaller depth key).
			vec2 c = t0.xy;
			vec2 s = at - c;
			float zref = 32768.0 + u_wlProj.z - t0.z;
			float visible = (Key_At(clamp(c, vec2(0.0, 0.0), u_wlView.zw - 1.0)) < zref - 10.0) ? 0.0 : 1.0;
			float dd = length(s) / reach;
			float t = max(1.0 - dd, 0.0);
			// A window or lamp the sprite pass already holds lit loses part of its flare: lit once, not twice.
			float lamp_keep = 1.0 - u_wlMat[3].w * mat_em;
			w = t * t * t * visible * lamp_keep;
			if (flags > 1.5 && abs(s.y) < 0.5) {
				float ts = max(1.0 - abs(s.x) / (reach * 3.0), 0.0);
				w_streak = ts * ts * (110.0 / 256.0) * visible * lamp_keep;
			}
		}

		/*
		 * Side and height on buildings: POINT (head- and taillight dots, structure lights,
		 * flashes) and POOL lights only; not tower discs (ground and foot only), lamps (flares)
		 * or objects-only lights. Only this light's added share is scaled.
		 */
		// Lamp lights and panel pools keep accurate plain-decode owner building factors so roofs do not step along box boundaries.
		bool sel_l = (lamp_light && !lamp_key) || panel;
		vec4 sb = sel_l ? bvals_l : vec4(bweight, bpos, bhn, bbody);
		if (sb.x > 0.0 && w > 0.0 && !own_body && !by_side && (kind < 0.5 || (kind > 1.5 && kind < 2.5)) && fract(flags * 0.5) < 0.25) {
			vec4 c0 = sel_l ? b0_l : b0;
			vec4 c2 = sel_l ? b2_l : b2;
			vec4 c3 = sel_l ? b3_l : b3;
			vec3 ls = (kind < 0.5) ? (diffuse ? vec3(t0.xy, t2.y) : t0.xyz) : t2.xyz;
			vec2 tb = vec2(c0.x - (ls.x - ls.y) * 0.70710678, c3.x - (ls.x + ls.y) * 0.70710678);
			float dh = length(tb);
			float g = smoothstep(0.5 * c0.y, u_wlBld2.y * c0.y, dh) * dh / max(length(vec3(tb, ls.z - c2.x)), 1.0);
			float s = sb.y * tb.x / max(dh, 1.0);		// > 0: the side away from the light.
			float side = 1.0 - u_wlBld2.x * g * s * (1.5 - 0.5 * s * s);
			float q = 1.0 - smoothstep(0.25, 1.0, (ls.z - c2.x) / max(c3.y, 1.0));
			float hgt = 1.0 + u_wlBld2.z * q * (0.5 - sb.z);
			w *= mix(1.0, side * hgt, sb.x);
		}

		/*
		 * Material (G-buffer): the pixel's normal, AO and spec shape this light's added share,
		 * for lights with a source point (POINT, DISC from its lamp, POOL from its lamp; not
		 * flares, which are screen-space lamp glows). On top of the building side and height.
		 */
		if (mat_id > 0.5 && w > 0.0 && kind < 2.5 && !disc_body && !own_body && !(blast && mat_id < 1.5)) {
			vec3 ls = diffuse ? vec3(t0.xy, t2.y) : t0.xyz;
			if (kind > 1.5) {
				ls = t2.xyz;
			} else if (kind > 0.5) {
				ls = (t2.y > 0.0) ? vec3(t3.xy, t2.y) : vec3(t0.xy, t0.z + 430.0);
			}
			// A soft point light's direction comes from its smooth ground point; tapered headlight beams use lamp - smooth_p.
			vec3 dl = (kind < 0.5 && soft) ? vec3(-soft_g, 0.5 * reach) : ls - ((kind < 0.5 || kind > 1.5) ? smooth_p : face_p);
			vec3 lg = vec3((dl.x - dl.y) * 0.70710678, (dl.x + dl.y) * 0.70710678, dl.z);
			float ll = length(lg);
			lg = (ll > 1.0) ? lg / ll : vec3(0.0, 0.0, 1.0);
			float mf;
			if (mat_decal > 0.5) {
				float fd = clamp(1.0 + u_wlMat[2].w * (Mat_Wrap(dot(mat_n, lg)) - Mat_Wrap(lg.z)), u_wlMat[1].y, u_wlMat[1].z);
				mf = fd * (1.0 - u_wlMat[2].z * (1.0 - mat_ao));
			} else {
				mf = Mat_Factor(lg, mat_id, mat_n, mat_ao, mat_spec, mat_s);
			}
			// A diffuse light: the post pools' softened share on the ground (relief, AO), a larger softened share on sprites.
			float dmf = (mat_id < 1.5) ? mix(1.0, min(mf, 1.25), 0.28) : mix(1.0, clamp(mf, 0.4, 1.6), 0.6);
			w *= panel ? (by_side ? 1.0 : mix(1.0, min(mf, 1.25), 0.28)) : (diffuse ? dmf : ((kind < 0.5 && soft) ? mix(1.0, mf, 0.25) : mf));
		}

		if (lamp_key) {
			w = w_own * own_k;
		} else if (lamp_light && !own_body) {
			// A body its key light covers (its owner known by key) takes no lamp light either; panel pools light neighboring structures smoothly without binary body cutouts.
			w *= 1.0 - max(bvals_l.w, bbody);
		}

		/*
		 * Unit shadows from this light (entries before it belong to lights this tile does not
		 * hold: skipped). Overlapping unit shadows of one light do not stack (max).
		 */
		if (ccount > 0.5 && clight < li + 0.5) {
			float uocc = 0.0;
			for (int k = 0; k < 2048; ++k) {
				if (cpos >= ccount || clight > li + 0.5) {
					break;
				}
				if (clight > li - 0.5 && w > u_wlShad2.y) {
					uocc = max(uocc, Caster_Occ(((kind < 0.5 && !soft) || kind > 1.5) ? smooth_p : wp, ccast));
				}
				cpos += 1.0;
				clight = 1.0e9;
				if (cpos < ccount) {
					vec2 ce = Cast_Entry(cfirst + cpos);
					clight = ce.x;
					ccast = ce.y;
				}
			}
			w *= 1.0 - u_wlCast2.w * uocc;
		}

		if (panel && !by_side && (mark > 0.0 || mat_id > 2.5)) {
			w *= 0.40;
		}
		vec3 add = t1.rgb * w;
		if (diffuse) {
			/*
			 * An alpha image's light multiplies the colour the other lights make, as the alpha buffer multiplied the light
			 * level they added to (1 + 2 x colour x weight; the colour is half the image's lift, so the per-object light's
			 * gain of 2 matches). It adds nothing here; the product is applied after the loop.
			 */
			if (w > 0.0 && flash < 0.5) {
				dmul *= vec3(1.0, 1.0, 1.0) + 2.0 * add;
				dshade = max(dshade, t3.w);
			}
			add = vec3(0.0, 0.0, 0.0);
		} else if (panel && w > 0.0 && flash < 0.5 && u_wlPool.x > 0.0) {
			vec3 pc = texture2DLod(s_wlColor, uv, 0.0).rgb;
			add = Panel_Tint(add, pc, mat_id, mat_em);
		} else if (((kind > 0.5 && kind < 1.5) || (kind < 0.5 && !lamp_light) || (kind > 1.5 && kind < 2.5)) && w > 0.0 && flash < 0.5 && u_wlPool.x > 0.0) {
			if (pool_ref < 0.0) {
				// The ground's level around the pixel: its own colour and four taps about a quarter cell away.
				vec3 lw = vec3(0.299, 0.587, 0.114);
				vec2 px = 1.0 / u_wlView.zw;
				pool_c = texture2DLod(s_wlColor, uv, 0.0).rgb;
				float around = dot(texture2DLod(s_wlColor, uv + vec2(12.0, 0.0) * px, 0.0).rgb, lw)
					+ dot(texture2DLod(s_wlColor, uv - vec2(12.0, 0.0) * px, 0.0).rgb, lw)
					+ dot(texture2DLod(s_wlColor, uv + vec2(0.0, 6.0) * px, 0.0).rgb, lw)
					+ dot(texture2DLod(s_wlColor, uv - vec2(0.0, 6.0) * px, 0.0).rgb, lw);
				float own = dot(pool_c, lw);
				// Half the pixel's own level at least, so a bright pixel beside black (shroud) is not overdriven.
				pool_ref = max((own + around) * 0.2, 0.5 * own);
			}
			add = Pool_Add(add, pool_c, pool_ref);
		}
		if (kind < 0.5 && flash < 0.5 && lamp_light) {
			lamp_sum += max(add, vec3(0.0, 0.0, 0.0));
		} else {
			keep *= vec3(1.0, 1.0, 1.0) - clamp(add, 0.0, a_max);
		}
		keep *= vec3(1.0, 1.0, 1.0) - clamp(t1.rgb * w_streak, 0.0, a_max);
		float wglint = glint;
		if (wave_on && kind < 2.5 && w > 0.0) {
			// Its reflection on the waves: specular on the wave normal toward this light (raised
			// LIGHT_LIFT above its pool), seen from the isometric camera.
			vec3 dl = ((kind > 1.5) ? t2.xyz : t0.xyz) + vec3(0.0, 0.0, u_wlWave[4].w) - ((kind > 1.5) ? smooth_p : wp);
			vec3 lg = normalize(vec3((dl.x - dl.y) * 0.70710678, (dl.x + dl.y) * 0.70710678, dl.z));
			vec3 hv = normalize(lg + Wc_View());
			wglint += u_wlWater.y * pow(clamp(dot(wnrm, hv), 0.0, 1.0), glint_sharp);
		}
		if (wglint > 0.0 && kind < 2.5) {
			if (pave_level && w > 0.0) {
				if (kind > 1.5) {
					vec2 ld = smooth_p.xy - t2.xy;
					float ldl = max(length(ld), 1.0);
					float glare = pow(clamp((ld.x + ld.y) / ldl * 0.70710678, 0.0, 1.0), 2.5);
					wglint *= 1.0 + 1.40 * glare * (0.45 + 0.55 * clamp(u_wlPave.w, 0.0, 1.5));
				} else if (kind < 0.5 && u_wlPuddle.w > 0.001) {
					// Point lights (streetlamps and neon spill lights) stretch a wet-asphalt specular glare toward the camera.
					vec2 ld = smooth_p.xy - t0.xy;
					float fwd = (ld.x + ld.y) * 0.70710678;
					float lat = abs(ld.x - ld.y) * 0.70710678;
					float ldl = max(length(ld), 1.0);
					float dir_k = pow(clamp(fwd / ldl, 0.0, 1.0), 2.0);
					float narrow = exp(-lat * lat / max(ldl * ldl * 0.22 + 9216.0, 1.0));
					wglint *= 1.0 + u_wlPuddle.w * 1.45 * dir_k * narrow * (0.50 + 0.50 * clamp(u_wlPave.w, 0.0, 1.5));
				}
			}
			vec3 ref_add = clamp(t1.rgb * (w * wglint), 0.0, a_max);	// Its reflections on water, wet pavement and puddles.
			keep *= vec3(1.0, 1.0, 1.0) - ref_add;
		}
	}

	/*
	 * Lamp light: the colour drawn now C times 1 + (H - 1) x cap x (1 - exp(-S / cap)), H its night headroom (an
	 * emissive pixel, already held toward its art colour, has less), as the screen term that turns C into that.
	 */
	if (lamp_sum.r > 0.0 || lamp_sum.g > 0.0 || lamp_sum.b > 0.0) {
		bool lamp_world = (mat_id > 0.5 && mat_id < 1.5) || (mat_id > 3.5 && mat_id < 4.5) || bflat_l > 0.5;
		vec3 hr = (lamp_world ? u_wlLamp[2].x : u_wlLamp[2].y) * u_wlLamp[3].xyz;
		hr = vec3(1.0, 1.0, 1.0) / max(vec3(1.0, 1.0, 1.0) / max(hr, vec3(1.0, 1.0, 1.0)), vec3(mat_em, mat_em, mat_em));
		vec3 lc = texture2DLod(s_wlColor, uv, 0.0).rgb;
		float lcap = max(u_wlLamp[2].z, 1.0e-3);
		vec3 ls = lcap * (vec3(1.0, 1.0, 1.0) - exp(-lamp_sum / lcap));
		vec3 lt = min(lc * (vec3(1.0, 1.0, 1.0) + (hr - vec3(1.0, 1.0, 1.0)) * ls), vec3(1.0, 1.0, 1.0));
		vec3 lm = clamp((lt - lc) / max(vec3(1.0, 1.0, 1.0) - lc, vec3(1.0e-3, 1.0e-3, 1.0e-3)), 0.0, a_max);
		keep *= vec3(1.0, 1.0, 1.0) - lm;
	}

	/*
	 * The alpha images' light (GPU_LIGHT_DIFFUSE) multiplies the colour every other light has made, as the alpha buffer
	 * multiplied the light level under them: the lit colour C + (1 - C)(1 - keep) times the product, held below white
	 * without a change of hue, added as one more screen term. On the ground, where the image lifted its cell past daylight
	 * (shade x lift over 1) the terrain eased that lift into the headroom (Lit_Shoulder over the colour at daylight); so
	 * does this. Sprites took the image through the band remap alone, so they keep the plain multiply.
	 */
	if (dmul.r > 1.0 || dmul.g > 1.0 || dmul.b > 1.0) {
		vec3 dc = texture2DLod(s_wlColor, uv, 0.0).rgb;
		vec3 dl = dc + (vec3(1.0, 1.0, 1.0) - dc) * (vec3(1.0, 1.0, 1.0) - keep);
		vec3 dt = dl * dmul;
		float dtm = max(dt.r, max(dt.g, dt.b));
		dt *= (dtm > 1.0) ? 1.0 / dtm : 1.0;
		if (mat_id < 1.5 && dshade * max(dmul.r, max(dmul.g, dmul.b)) > 1.0) {
			vec3 dday = min(dl / clamp(dshade, 0.05, 1.0), vec3(1.0, 1.0, 1.0));
			dt = Diffuse_Shoulder(dday, dl * dmul);
		}
		keep *= vec3(1.0, 1.0, 1.0) - clamp((dt - dl) / max(vec3(1.0, 1.0, 1.0) - dl, vec3(1.0e-3, 1.0e-3, 1.0e-3)), 0.0, a_max);
	}

	// Screen output: what the blend adds. Energy output (simulated HDR): the energy the screen
	// product stands for, unbounded, for a float target; the resolve then shows
	// S + (1 - S)(1 - exp(-E)), which is this same screen blend while E stays in range.
	if (u_wlMode.w > 0.5) {
		// Bench only (gpulight.h GpuLight_Set_Debug): red on a low wall's box, green the height taken above the foot, blue 0.5 ground, 1 a box.
		if (!dbg_on) {
			discard;
		}
		gl_FragColor = vec4(dbg, 1.0);
		return;
	}
	vec3 lit = vec3(1.0, 1.0, 1.0) - keep;
	lit *= mix(open_share * (1.0 - 0.95 * self_lit), 1.0, flash);		// 0.95: GpuCrystalLook::SPARED.
	vec3 e = -log(max(keep, vec3(1.0e-30, 1.0e-30, 1.0e-30)));
	vec3 outc = mix(lit, e, energy);
	if (max(outc.r, max(outc.g, outc.b)) <= 0.0) {
		discard;
	}
	gl_FragColor = vec4(outc, 1.0);
#endif
}
