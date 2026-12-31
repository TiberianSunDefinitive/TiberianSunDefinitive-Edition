$input v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "day_lift.sh"
#include "crystal_night.sh"

// One paletted image (SHP frame, voxel block, cached voxel), drawn the way the CPU blitter
// chosen for it draws (gpusprite.cpp, Decode_Blitter), or one TC32 true-colour frame drawn
// the way TcBlitter draws it (tc32/tc_blit.hpp, tc_light.hpp).
//   v_texcoord0: xy = position within the image (pixel centres), z = sprite index
//   v_texcoord1: xy = light target uv of this pixel
// Per sprite parameters live in s_spriteData, u_spriteData.x texels per sprite:
//   0: atlas x, atlas y, first colour table row (TC32: first TC32 light row), index 0 drawn (TC32: full-detail number, 0 none, 2048 more for an overlay, or below 0 less its texels a pixel: 1, 2 or 4 in the HD world target; GPU voxel: below 0, the smooth vehicles place)
//   1: lit, blend (0 opaque, 1 25, 2 50, 3 75, 4 darken), alpha test (1 zero, 2 nonzero), fixed light column or -1 (TC32: -2 for a theatre's own art, -3 for a shadow that darkens by the alpha its art gave it)
//   2: shade row, band table, has z-shape (1), GPU voxel per-pixel depth (2) or drawn over a building's body (-1), TC32 frame (1) or true-colour voxel image (2)
//   3: depth of the first stepped row, fraction, step denominator, step numerator
//   4: wrap increment, first stepped row (image relative), TC32 unlit level, -
//   5: z-shape atlas x, atlas y, width, height; per-pixel depth: depth page x, y, the key of the
//      top row's ground row, 1 / depth page size
//   6: z-shape origin x, y (Draw_Shape's zpoint), -, -
//   drawn over a building's body (p2.z = -1): 5 and 6.xy are the body's z-shape and origin, 6.w the body's key less 1,
//   11 = the body frame's atlas x, y, its image origin in this image's pixels (x + 1024 + 2048 (y + 1024)), w + 4096 h
//   13 of a TC32 picture: its baked maps on the material page (Map_Uv): their place x + 4096 y, their size w + 4096 h (0 none), where the
//   picture's crop begins in them; for its painted shadow: px it is drawn longer (Shadow_Tc_Long), 1 + the caster's height above the ground
//   where its rim is made soft (Shadow_Soft_Cover), below 0 the share of that rim's width for one whose art has a narrow one
//   15 of an opaque non-shadow TC32 picture: 1x GpuDepth R8 atlas rect (AtlasX, AtlasY, W + 4096 H [0 none], (dx + 2048) + 4096 (dy + 2048))
// Colour mode (u_spriteParams.w): 0 parity, the CPU's 565 colours, integer bands and floored
// blends, which the compare measures; 1 true colour, 8 bits per channel tables, the band as a
// float interpolated between level rows, exact blends, TC32 frames from their RGBA art.
SAMPLER2D(s_spriteAtlas, 0);
SAMPLER2D(s_lightRt,     1);
SAMPLER2D(s_bandRemap,   2);
SAMPLER2D(s_spriteLut,   3);
SAMPLER2D(s_spriteData,  4);
SAMPLER2D(s_tcAtlas,     5);
SAMPLER2D(s_tcAux,       6);
SAMPLER2D(s_tcLight,     7);
// True-colour voxel images (true colour only): r = the voxel's own colour index, g/b = its
// shade as 3.13 fixed point (high, low byte), a = the voxel's view-space normal code (0 none;
// coverage is r); p0.xy is the image's place.
SAMPLER2D(s_voxTc,       8);
// Show hidden objects (gpusprite.h GpuHiddenLook, docs/gpu_hidden_objects.md): the world depth,
// bound only for the overlay batch in the interface layer (any texture otherwise, never read).
SAMPLER2D(s_worldDepth,  9);

// x, y = 1 / tactical size, z = 1 when the target origin is bottom left, w = colour mode.
uniform vec4 u_spriteParams;
// x = 1 / colour table height, y = unlit row within a slot, z = 1 / band texture height, w = 1 / atlas size.
uniform vec4 u_spriteLut;
// x = texels per sprite, y = data width, z = 1 / data width, w = 1 / data height.
uniform vec4 u_spriteData;
// x = 1 / TC32 page size, y = 1 / TC32 light table height, z = 1 / true-colour voxel page size.
uniform vec4 u_spriteTc;
// Direction-aware light on voxel images (gpulight.h GpuLightLook DIR_*): x wrap, y gain kept on
// faces turned away, z gain on faces square to the light, w strength. The voxel page's alpha
// holds each pixel's view-space normal (voxtc.h NormalViewCode: octahedral 15 x 15, 1 .. 225;
// 0 none); the object light's direction is in p6.zw (x, y) and p4.w (share, signed by z). In a record without
// that light p4.w above 1.5 is a tunnel roof's code and below -1.5 the size of a block of cells (groundblock.h).
uniform vec4 u_spriteDir;

/*
 * Colour table position of palette index `pal`, level row `row` in the slot coded by `z` (lutslots.h
 * Lut_Slot_Code): the slot's first row plus 16384 for each slot column, the table being 16 columns
 * of 256 texels wide (LUT_COLUMNS). Column 0 reads the same texels the single-column table did.
 */
vec2 Lut_Uv(float z, float row, float pal)
{
	float col = floor((z + 0.5) / 16384.0);
	return vec2((col * 256.0 + pal + 0.5) * (1.0 / 4096.0), (z - col * 16384.0 + row + 0.5) * u_spriteLut.x);
}
/*
 * Weather on surfaces: temporary weathering of vehicles and structures (gputerrain.h
 * GpuSurfaceLook, docs/gpu_weather_surfaces.md section 3). True colour only. A weathered sprite
 * has parameter texel 8 = on, its first row relative to the object's top, 1 / the object's height.
 *   [0] wetness, snow dusting, dust film, falling rain (0..1)
 *   [1] clock (game frames), world up in the voxel view's screen frame (y, z), light level (0 off)
 *   [2] wet darken, wet saturate, wet sheen, rain shimmer
 *   [3] snow cover, normal-up start, normal-up full, snow grain
 *   [4] dust cover, dust on sides, house colour keep, screen-row share
 *   [5] screen-row start, screen-row full, painted shadow darkness (true colour), its added length per image width
 *   [6] snow colour, painted shadow direction x   [7] dust colour, its direction y
 *   [8] ion storm charge on (0 off), arc brightness, clock (game seconds), metal share without a texel
 *   [9] ion storm charge colour, unused
 *   [10] the theatre's day, for the true-colour art it brings of its own (day_lift.sh)
 *   [11] ion edge flicker brightness, unused; the ninth texel's x holds the object's crackle (ioncharge.h Code) and its w
 *        the image size (w + 4096 h)
 * The painted shadow terms apply to every darkening record, weathered or not (gpusprite.h
 * GpuSprite_Set_Painted_Shadow); a lengthened one has its image size in the ninth texel's w.
 */
uniform vec4 u_spriteWx[12];
/*
 * Show hidden objects (gpusprite.h GpuHiddenLook). v_texcoord0.w = 0 for every ordinary sprite;
 * otherwise 1 + house colour (5:6:5) + fade (6 bits) << 16 + kind << 22, drawn premultiplied in
 * the interface layer:
 *   kind 0, a covered unit: the record's quad expanded 1 px for a dark outer contrast halo; only its
 *     pixels the world depth puts in front of it (more than the margin) are drawn, shaded as F2 3D
 *     clay relief from voxel/baked normals and AO with a crisp 1 px silhouette rim. Image size in
 *     the ninth parameter texel's w (w + 4096 h).
 *   kind 1, an underground unit's ground mark: v_texcoord0.xy = offset from its centre in pixels,
 *     z = rx x 64 + clock (game frames mod 64); a dashed, pulsing ellipse (half height rx / 2),
 *     soft ripple rings moving outward inside it and a faint fill.
 *   kind 2, a move preview ghost (moveprev.h): the record's own quad and parameters; every pixel
 *     of its shape, whatever the world depth, as a flat fill of the colour (not scaled) with the
 *     shape's edge twice as strong. Image size as for kind 0.
 *   [0] fill, outline, outer dark halo, house colour scale
 *   [1] depth margin, depth ramp (z units), ground ring, ripple
 *   [2] ground fill, dashes, ring half thickness px, ghost fill
 */
uniform vec4 u_spriteHidden[3];
/*
 * Sprite effects (spritefx.h, docs/gpu_foliage_veins.md). A tagged sprite has p2.w = image kind
 * + 4 x effect kind and, in its ninth parameter texel, three parameters and the image size (w +
 * 4096 h). Effect kinds and their parameters:
 *   1 foliage    (position along the wind in cells, phase rad + 128 x way 0 sways, 1 breathes, 2 writhes (Fx_Plant_Alive), strength)
 *   2 waterfall  (seed, -, -)
 *   3 vein       (crest phase rad + 8 x (screen direction 0..15 away from the hole, 16 none, + 17 x crest strength 0..15, 0 none),
 *                scale x 256 + opacity (each 0..255), wither x 8 + agitation step + 2048 x ramp); the noise throb phase is read per pixel from map noise
 *   4 veinhole   (breath phase rad, excitement 0..1, -)
 *   5 floater    (phase rad, discharge 1..0, -)
 *   6 fiend      (phase rad, attack flare 1..0, -); colour only, the image never moves
 *   7 dome       (ellipse centre x + 4096 y, ellipse radii x + 4096 y (both x16, 0 = the whole image), interior light 0..1); GDI Tech Center glass
 *   8 explosion  (progress 0..1, strength 0..1, seed 0..1); fireball colour only, applied to translucent frames too (shaderfx.cpp)
 *   9 goo        (phase rad, size 0 small / 1 large visceroid, 1 = Reduce flashes); colour and rim alpha only (Fx_Goo_Colour)
 *  10 tiberium   (phase rad, tint 0..1, glow 0..1); a Horde Defence unit, colour only (Fx_Tiberium_Colour)
 *  11 frame blend (-, opacity 0..1, -); a radar dish's next frame over the current one, alpha only
 *  12 frame fade  (next frame's atlas place x + 4096 y, share x 255 + 256 its w + 65536 its h, its offset (dx + 2048) + 4096 (dy + 2048));
 *     the dish's current frame under the blend, alpha only
 *  13 flora       (position along the wind in cells, phase rad + 8 x crystal mask 1..3 + 128 x way, sway x 200 + 256 x glow x 255); Tiberium
 *     plants: the foliage shear at their own strength, crystal pixels at full light with a slow pulse (Fx_Flora_Colour)
 * u_spriteFx[14]:
 *   [0] clock (game frames), wind x, wind y (screen axes, unit), storm 0..1
 *   [1] wetness, rain, night, floater: tendril sway px
 *   [2] foliage: shift px at the reference height, reference height, bend exponent, max shift
 *   [3] foliage: gust wavelength (cells), gust speed (cells/s), storm gain, flutter share
 *   [4] waterfall: fall speed (px/s), streak period (px), streak gain, base strength
 *   [5] waterfall: rain gain, top foam, top foam rows, foot foam
 *   [6] waterfall: foot foam rows; tactical scroll x, y (map pixels); waterfall: speck
 *   [7] waterfall: night dim; foliage: foot px, steady lean share, flutter phase (rad, integrated on the CPU so a storm change never jumps it)
 *   [8] vein: pulse speed (rad/s), pulse depth, sheen, sheen speed
 *   [9] vein: night gain, wither darken, floater: bob px, agitation speed multiplier
 *  [10] vein: agitation depth multiplier, agitation steps, floater: glow depth, floater: bladder opacity lost
 *  [11] veinhole: breath amount, floater: discharge flash, excitement speed, excitement amount (the breath phase arrives integrated)
 *  [12] vein flow: crest speed (rad/s), crest gain, share of the noise throb kept under a full crest, crest glow
 *  [13] on true-colour pictures: the share of a waterfall's foam and of its streaks; field crystals at night: what the soil keeps, how far pale rims take the Tiberium's colour
 */
uniform vec4 u_spriteFx[14];

// "precise": see water_common.sh Wc_Hash. Without it the noise can jump along the edge of a square of its grid.
float Fx_Hash(vec2 p)
{
	precise float h = fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
	return h;
}

// Smooth value noise, 0..1, one lattice step per unit of p.
float Fx_Value_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	f = f * f * (3.0 - 2.0 * f);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	float a = Fx_Hash(i);
	float b = Fx_Hash(ib);
	float c = Fx_Hash(ic);
	float d = Fx_Hash(id);
	return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// How far the pixel at local moves, as a multiple of the shear's top strength, for a plant whose structure (foot, trunk, crown,
// from its own art: florastruct.h Flora_Pack, st = parameter texel 6 zw, z = base + 256 crown + 65536 top, w = axis + 256
// crown reach + 65536 trunk half; z 0 = unknown) is known. Mirrors Flora_Sway_Profile (the numbers are FloraSwayLook):
// the foot and the lower 40 percent of the trunk stay rigid, the trunk head takes 10 percent, the crown grows from there to
// the full strength at its top, and across the crown the outer branches move 1.3 x and the middle 0.7 x.
float Fx_Flora_Bend(vec2 st, vec2 local, vec2 isz, out vec3 branch)
{
	float top = floor(st.x / 65536.0);
	float rest = st.x - top * 65536.0;
	float crown = floor(rest / 256.0);
	float base = rest - crown * 256.0;
	float wh = floor(st.y / 65536.0);
	float wr = st.y - wh * 65536.0;
	float reach = floor(wr / 256.0);
	float axis = wr - reach * 256.0;
	float rel = isz.y - (local.y + 0.5) - 0.5 - base;
	float trunk = max(crown - base, 0.0);
	float total = max(top - base, 1.0);
	branch = vec3(0.0, 0.0, 0.0);
	float amp = pow(abs(max(top - u_spriteFx[7].y, 0.0) / u_spriteFx[2].y), u_spriteFx[2].z);
	if (rel <= 0.0) {
		return 0.0;
	}
	float prof;
	float ct = 0.0;
	if (rel < trunk) {
		float t = clamp((rel / trunk - 0.40) / 0.60, 0.0, 1.0);
		prof = 0.10 * t * t;
	} else {
		ct = clamp((rel - trunk) / max(total - trunk, 1.0), 0.0, 1.0);
		float grow = (ct * ct * (3.0 - 2.0 * ct)) * 0.5 + ct * 0.5;
		prof = 0.10 + 0.90 * pow(max(grow, 0.0001), 1.35);
	}
	float side = clamp((local.x - axis) / max(reach, 1.0), -1.0, 1.0);
	float outer = abs(side);
	// Bare stems carry bit 23, making wh at least 128. Even the widest crown (255) then fails the overhang test.
	if (total >= 28.0 && trunk >= 9.0 && reach >= max(10.0, 2.5 * wh)) {
		float tips = smoothstep(0.10, 0.90, outer) + 0.55 * ct;
		branch = vec3(side, ct, min(amp, 1.75) * smoothstep(0.0, 0.35, ct) * min(tips, 1.0));
	}
	float across = mix(1.0, mix(0.70, 1.30, outer), smoothstep(0.0, 0.3, ct));
	return amp * prof * across;
}

// XY is the movement in screen pixels. Z requests subtexel sampling on moving HD branches.
vec3 Fx_Foliage_Shift(vec2 local, vec2 isz, float x, float phase, float strength, vec2 st, float t, bool hd_tree)
{
	float wl = u_spriteFx[3].x;
	float g1 = 0.5 + 0.5 * sin(6.2831853 * (x - t * u_spriteFx[3].y) / wl);
	float g2 = 0.5 + 0.5 * sin(6.2831853 * (x - t * u_spriteFx[3].y * 1.35) / (wl * 0.38) + 1.7);
	float g = mix(g1, g2, 0.3);
	g = g * g * (3.0 - 2.0 * g);
	float gain = 1.0 + u_spriteFx[3].z * u_spriteFx[0].w;
	float lean = u_spriteFx[0].y * (u_spriteFx[7].z + (1.0 - u_spriteFx[7].z) * g);
	float flutter = sin(phase + u_spriteFx[7].w) * u_spriteFx[3].w * (0.4 + 0.6 * g);
	float h = isz.y - (local.y + 0.5);
	float bend = pow(abs(max(h - u_spriteFx[7].y, 0.0) / u_spriteFx[2].y), u_spriteFx[2].z);
	vec3 branch = vec3(0.0, 0.0, 0.0);
	if (st.x > 0.5) {
		bend = Fx_Flora_Bend(st, local, isz, branch);
	}
	vec2 shift = vec2((lean + flutter) * gain * u_spriteFx[2].x * strength * bend, 0.0);
	bool flex = hd_tree && branch.z > 0.0;
	if (flex) {
		// Wind crosses the crown before the flexible ends catch up. Integer harmonics keep the wrapped clock continuous.
		float side = branch.x;
		float rise = branch.y;
		float along = side * u_spriteFx[0].y - rise * u_spriteFx[0].z;
		float clock = u_spriteFx[7].w;
		float lag = 1.35 * along + 0.85 * abs(side) + 0.65 * rise;
		float rock = sin(2.0 * clock + phase - lag);
		float leaves = sin(4.0 * clock + phase * 2.0 - 6.0 * along + 3.0 * side + 7.0 * rise);
		float pull = strength * branch.z * (0.42 + 0.58 * g) * (1.0 + 0.45 * u_spriteFx[0].w);
		shift.x += pull * (0.32 * rock + 0.10 * leaves);
		shift.y = pull * (0.26 * u_spriteFx[0].z + 0.22 * side * (rock + lean) + 0.09 * leaves);
	}
	return vec3(clamp(shift, vec2(-u_spriteFx[2].w, -u_spriteFx[2].w), u_spriteFx[2].ww), flex ? 1.0 : 0.0);
}

vec2 Snap_Sub(vec2 p_center, float sub_scale)
{
	return floor(p_center * sub_scale) / sub_scale;
}

/*
 * A plant that moves by itself (code/plantmotion.h, whose numbers stand here again): the place p of the picture is read from. way 1: it swells about its
 * foot, slowly in and quicker out, the top later than the foot. way 2: two waves run up it and shift it aside, by the square of the height. turn is
 * the plant's own place in its period, 0..1, st its foot, axis and top (GpuFloraPack).
 */
vec2 Fx_Plant_Alive(vec2 p, vec2 isz, vec2 st, float way, float amount, float turn, float t)
{
	float base = 0.0;
	float axis = isz.x * 0.5;
	float tall = max(isz.y, 1.0);
	if (st.x > 0.5) {
		float top = floor(st.x / 65536.0);
		float rest = st.x - top * 65536.0;
		base = rest - 256.0 * floor(rest / 256.0);
		tall = max(top - base, 1.0);
		float side = st.y - 65536.0 * floor(st.y / 65536.0);
		axis = side - 256.0 * floor(side / 256.0) + 0.5;
	}
	float foot = isz.y - base;
	float up = clamp((foot - p.y) / tall, 0.0, 1.0);
	vec2 from = p;
	if (way < 1.5) {
		float at = fract(t / mix(4.0, 7.0, fract(turn * 7.31)) + turn - 0.15 * up);
		float full = (at < 0.6) ? 0.5 - 0.5 * cos(3.1415927 * at / 0.6) : 0.5 + 0.5 * cos(3.1415927 * (at - 0.6) / 0.4);
		full *= amount * smoothstep(0.0, 0.2, up);
		from = vec2(axis + (p.x - axis) / (1.0 + 0.025 * full), foot - (foot - p.y) / (1.0 + 0.015 * full));
	} else {
		float period = mix(3.0, 5.0, fract(turn * 7.31));
		float first = sin(6.2831853 * fract(t / period + turn - 0.6 * up));
		float second = sin(6.2831853 * fract(2.3 * t / period + fract(turn * 3.77) - 0.6 * up));
		from.x -= amount * 0.03 * tall * up * up * (first + 0.4 * second);
	}
	return from;
}

vec2 Fx_Foliage_Source(vec2 p, vec3 shift, float scale, out vec2 offset)
{
	offset = vec2(0.0, 0.0);
	if (shift.z < 0.5) {
		return Snap_Sub(p - shift.xy, scale);
	}
	vec2 sample_at = floor(p * scale) - shift.xy * scale;
	vec2 nearest = floor(sample_at + 0.5);
	offset = sample_at - nearest;
	return nearest / scale;
}

// Filter only moving branches. Weight the colour by coverage so clear texels between leaves cannot bleed into them.
vec4 Fx_Leaf_Colour(vec4 here, vec2 uv, vec2 at, vec2 size, vec2 offset)
{
	vec2 next_at = clamp(at + sign(offset), vec2(0.0, 0.0), size - 1.0);
	vec2 next_uv = uv + (next_at - at) * u_spriteTc.x;
	vec4 x = texture2DLod(s_tcAtlas, vec2(next_uv.x, uv.y), 0.0);
	vec4 y = texture2DLod(s_tcAtlas, vec2(uv.x, next_uv.y), 0.0);
	vec4 xy = texture2DLod(s_tcAtlas, next_uv, 0.0);
	vec2 f = abs(offset);
	vec4 weights = vec4(here.a, x.a, y.a, xy.a) * vec4(1.0 - f.x, f.x, 1.0 - f.x, f.x) * vec4(1.0 - f.y, 1.0 - f.y, f.y, f.y);
	float alpha = weights.x + weights.y + weights.z + weights.w;
	vec3 rgb = here.rgb * weights.x + x.rgb * weights.y + y.rgb * weights.z + xy.rgb * weights.w;
	return vec4(rgb / max(alpha, 0.0001), alpha);
}

// Tiberium flora: the foliage shear about the foot at the plant's own strength (p8.z's low byte / 200; none while the
// art animates). The phase carries the crystal mask in steps of 8, which only offsets the flutter.
vec2 Fx_Flora_Source(vec2 local_in, vec2 isz, vec4 p8, vec2 st, float t, float sub_scale, out vec2 offset)
{
	offset = vec2(0.0, 0.0);
	vec2 p = local_in + 0.5;
	// Breath (pod plants and spore-pod stalks, p8.z / 65536 = amplitude x 4000): the picture swells and settles about its planted
	// foot, taller by the amplitude at the top and a little narrower, so the foot never moves. The phase is the plant's own.
	float breath = floor(p8.z / 65536.0) / 4000.0;
	if (breath > 0.0) {
		float fbase = 0.0;
		float axis = isz.x * 0.5;
		if (st.x > 0.5) {
			float ftop = floor(st.x / 65536.0);
			float frest = st.x - ftop * 65536.0;
			fbase = frest - 256.0 * floor(frest / 256.0);
			float wh = floor(st.y / 65536.0);
			float wr = st.y - wh * 65536.0;
			axis = wr - 256.0 * floor(wr / 256.0) + 0.5;
		}
		float u = floor(p8.y / 8.0);
		float ph = p8.y - 8.0 * u;
		float sy = 1.0 + breath * sin(t * 1.3 + ph);
		float sx = 1.0 - 0.5 * (sy - 1.0);
		float foot = isz.y - fbase;
		p = vec2(axis + (p.x - axis) / sx, foot - (foot - p.y) / sy);
		if (sub_scale < 1.5) {
			p = floor(p) + 0.5;
		}
	}
	vec2 snapped = Snap_Sub(p, sub_scale);
	float strength = (p8.z - 256.0 * floor(p8.z / 256.0)) / 200.0;
	if (strength <= 0.0) {
		return snapped;
	}
	bool tree = sub_scale > 1.5 && p8.y >= 8.0 && p8.y < 16.0;
	vec3 shift = Fx_Foliage_Shift(p - 0.5, isz, p8.x, p8.y, strength, st, t, tree);
	return Fx_Foliage_Source(p, shift, sub_scale, offset);
}

// Map crates (kind 14): mode in p8.x (0 idle gleam, 1 appear materialize, 2 warn pulse, 3 disappear dissolve ghost, 4 capture burst).
vec2 Fx_Crate_Source(vec2 local, vec2 isz, vec4 p8, float t, float sub_scale, out float alpha_mul)
{
	alpha_mul = 1.0;
	vec2 src = Snap_Sub(local + 0.5, sub_scale);
	float mode = p8.x;
	if (mode < 0.5) {
		return src;
	}
	if (mode < 1.5) {
		float prog = clamp(p8.y, 0.0, 1.0);
		float ny = clamp(1.0 - (local.y + 0.5) / max(isz.y, 1.0), 0.0, 1.0);
		float n = Fx_Value_Noise(local * 0.44 + vec2(p8.z * 29.0, p8.z * 11.0));
		float front = prog * 1.28 - 0.14;
		float reveal = 1.0 - smoothstep(front - 0.20, front + 0.06, ny + (n - 0.5) * 0.26);
		alpha_mul = clamp(max(reveal, smoothstep(0.92, 1.0, prog)) * smoothstep(0.0, 0.14, prog), 0.0, 1.0);
		return src;
	}
	if (mode < 2.5) {
		float warn = clamp(p8.y, 0.0, 1.0);
		float p_slow = 0.5 - 0.5 * cos(t * 7.8 + p8.z * 6.2831853);
		float p_fast = 0.5 - 0.5 * cos(t * 17.5 + p8.z * 6.2831853);
		float pulse = mix(p_slow, p_fast, smoothstep(0.30, 0.95, warn));
		alpha_mul = clamp(1.0 - warn * (0.18 + 0.45 * pulse), 0.25, 1.0);
		return src;
	}
	if (mode < 3.5) {
		float prog = clamp(p8.y, 0.0, 1.0);
		float lift = prog * prog * 6.5;
		src = vec2(src.x, floor((local.y + lift + 0.5) * sub_scale) / sub_scale);
		float ny = clamp(1.0 - (src.y + 0.5) / max(isz.y, 1.0), 0.0, 1.0);
		float n = Fx_Value_Noise(src * 0.46 + vec2(p8.z * 37.0, t * 1.8));
		float thresh = prog * 1.24 - 0.10;
		float dissolve = smoothstep(thresh - 0.12, thresh + 0.12, (1.0 - ny) * 0.42 + n * 0.58);
		alpha_mul = clamp(dissolve * (1.0 - smoothstep(0.45, 1.0, prog)), 0.0, 1.0);
		return src;
	}
	float prog = clamp(p8.y, 0.0, 1.0);
	float sc = 1.0 + 0.22 * prog;
	vec2 c = isz * 0.5;
	src = Snap_Sub(c + (local + 0.5 - c) / sc + 0.001, sub_scale);
	alpha_mul = clamp(1.0 - smoothstep(0.05, 1.0, prog), 0.0, 1.0);
	return src;
}

vec3 Fx_Crate_Colour(vec3 color, vec2 local, vec2 isz, vec4 p8, float t)
{
	float mode = p8.x;
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	if (mode < 0.5) {
		float cycle = fract(t * 0.22 + p8.z * 1.7);
		float diag = (local.x / max(isz.x, 1.0) + local.y / max(isz.y, 1.0)) * 0.5;
		float sw = exp(-pow((diag - (cycle * 3.8 - 0.4)) / 0.14, 2.0));
		color += vec3(1.0, 0.90, 0.58) * (sw * 0.24 * (0.35 + 0.65 * lum));
		return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	if (mode < 1.5) {
		float prog = clamp(p8.y, 0.0, 1.0);
		float ny = clamp(1.0 - (local.y + 0.5) / max(isz.y, 1.0), 0.0, 1.0);
		float front = prog * 1.28 - 0.14;
		float band = exp(-pow((ny - front) / 0.12, 2.0));
		float after_glow = (1.0 - smoothstep(0.45, 1.0, prog)) * 0.32;
		vec3 tint = mix(vec3(0.32, 0.92, 1.0), vec3(1.0, 0.88, 0.42), 0.45);
		color += tint * (band * 0.85 * (1.0 - smoothstep(0.82, 1.0, prog)) + after_glow * (0.4 + 0.6 * lum));
		return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	if (mode < 2.5) {
		float warn = clamp(p8.y, 0.0, 1.0);
		float p_slow = 0.5 - 0.5 * cos(t * 7.8 + p8.z * 6.2831853);
		float p_fast = 0.5 - 0.5 * cos(t * 17.5 + p8.z * 6.2831853);
		float pulse = mix(p_slow, p_fast, smoothstep(0.30, 0.95, warn));
		vec3 warmed = color * vec3(1.22, 0.92, 0.54) + vec3(1.0, 0.58, 0.14) * (0.26 + 0.34 * lum);
		color = mix(color, warmed, warn * (0.25 + 0.65 * pulse));
		return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	if (mode < 3.5) {
		float prog = clamp(p8.y, 0.0, 1.0);
		float ny = clamp(1.0 - (local.y + 0.5) / max(isz.y, 1.0), 0.0, 1.0);
		float n = Fx_Value_Noise(local * 0.46 + vec2(p8.z * 37.0, t * 1.8));
		float thresh = prog * 1.24 - 0.10;
		float edge = exp(-pow(((1.0 - ny) * 0.42 + n * 0.58 - thresh) / 0.11, 2.0));
		color = mix(color, vec3(1.0, 0.78, 0.28), clamp(0.25 + 0.55 * prog + edge * 0.45, 0.0, 1.0));
		color += vec3(1.0, 0.86, 0.42) * (edge * 0.52);
		return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	float prog = clamp(p8.y, 0.0, 1.0);
	color = mix(color, vec3(1.0, 0.96, 0.70), 0.50 + 0.45 * (1.0 - prog));
	return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

// City screens & neon signage under Ion events or EMP (kind 15):
//   p8.x = mode (0 = screen CRT static/glitch, 1 = neon ballast flicker)
//   p8.y = strength (0..1) + 2 if EMP + 4 if ReduceFlashes
//   p8.z = per-building deterministic seed (0..1)
vec2 Fx_Sign_Source(vec2 local, vec2 isz, vec4 p8, float t, float sub_scale)
{
	vec2 src = Snap_Sub(local + 0.5, sub_scale);
	if (p8.x < 0.5) {
		float reduce = step(3.5, p8.y);
		float rem = p8.y - 4.0 * reduce;
		float is_emp = step(1.5, rem);
		float strength = clamp(rem - 2.0 * is_emp, 0.0, 1.0);
		if (strength > 0.01) {
			float rate = (reduce > 0.5) ? 6.0 : 18.0;
			float band_row = floor(local.y * 0.25);
			float h = Fx_Hash(vec2(band_row, floor(t * rate) + p8.z * 73.1));
			float thresh = 0.88 - 0.16 * strength - 0.14 * is_emp;
			if (h > thresh) {
				float dir = (Fx_Hash(vec2(band_row + 7.0, floor(t * rate) + p8.z * 31.7)) > 0.5) ? 1.0 : -1.0;
				float mag = (1.0 + 2.0 * is_emp) * strength * (reduce > 0.5 ? 0.5 : 1.0);
				float sx = clamp(local.x + 0.5 + dir * mag, 0.5, max(isz.x - 0.5, 0.5));
				src = vec2(floor(sx * sub_scale) / sub_scale, src.y);
			}
		}
	}
	return src;
}

vec3 Fx_Sign_Colour(vec3 color, vec2 local, vec2 isz, vec4 p8, float t)
{
	float mode = p8.x;
	float reduce = step(3.5, p8.y);
	float rem = p8.y - 4.0 * reduce;
	float is_emp = step(1.5, rem);
	float strength = clamp(rem - 2.0 * is_emp, 0.0, 1.0);
	float seed = p8.z;
	float night = u_spriteFx[1].z;
	float idle_w = smoothstep(0.05, 0.45, night) * (1.0 - clamp(strength * 1.5, 0.0, 1.0));
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	float ac_rad = mix(314.15927, 376.99112, fract(seed * 13.7));
	float hum_amp = (reduce > 0.5 ? 0.010 : 0.025) * idle_w * smoothstep(0.04, 0.18, lum);
	vec3 res = color;

	if (mode < 0.5) {
		// Mode 0: Broadcast / propaganda / weather screen calm-night refresh micro-life + CRT static snow + EMP dropout
		float idle_hum = 1.0 + hum_amp * sin(t * ac_rad + seed * 31.4 + local.y * 0.12);
		float idle_scan = mix(1.0, 0.96 + 0.04 * step(0.5, fract(local.y * 0.5)), 0.45 * idle_w);
		vec3 base_c = color * (idle_hum * idle_scan);
		if (strength <= 0.005) {
			res = clamp(base_c, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		} else {
			float fps = (reduce > 0.5) ? 8.0 : 22.0;
			float t_step = floor(t * fps);
			vec2 cell_px = floor(local * vec2(0.5, 1.0));
			float snow = Fx_Hash(cell_px + vec2(t_step * 17.3, seed * 91.7));
			float snow2 = Fx_Hash(cell_px * 0.5 + vec2(t_step * 9.1, seed * 43.3));
			float roll = smoothstep(0.58, 0.98, sin(local.y * 0.16 - t * 9.0 + seed * 23.0));
			float row_h = Fx_Hash(vec2(floor(local.y * 0.35), floor(t * (reduce > 0.5 ? 6.0 : 15.0)) + seed * 37.0));
			float tear_bar = step(0.84 - 0.18 * strength - 0.16 * is_emp, row_h);
			float dark_bar = is_emp * step(0.82, Fx_Hash(vec2(floor(local.y * 0.22), floor(t * 10.0) + seed * 61.0)));

			float scan = mix(1.0, 0.86 + 0.14 * step(0.5, fract(local.y * 0.5)), clamp(strength * 2.0, 0.0, 1.0));
			vec3 snow_tint = mix(vec3(0.76, 0.96, 1.0), vec3(0.88, 0.95, 1.0), is_emp);
			vec3 static_col = snow_tint * (0.28 + 0.72 * mix(snow, snow2, 0.35));

			float snow_mix = clamp(strength * (0.26 + 0.30 * roll + 0.34 * tear_bar + 0.24 * is_emp), 0.0, 0.88);
			if (reduce > 0.5) {
				snow_mix *= 0.65;
			}
			vec3 out_c = mix(base_c * scan, static_col, snow_mix);
			if (dark_bar > 0.5) {
				out_c = mix(out_c * 0.18, vec3(0.68, 0.92, 1.0) * snow, 0.45);
			}
			float flash_line = step(0.95 - 0.05 * is_emp, row_h) * strength;
			out_c += vec3(0.55, 0.88, 1.0) * (flash_line * (reduce > 0.5 ? 0.22 : 0.48));
			res = clamp(out_c, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		}
	} else {
		// Mode 1: Neon signage calm-night IdleLive (50/60 Hz AC ballast hum +/-2.5% + rare single-tube micro-wink
		// every ~9-14s when !ReduceFlashes) + crisp 16/42 Hz asymmetric gas-discharge storm/EMP sputter.
		float zone = floor(local.y / 26.0) + floor(local.x / 34.0) * 7.0;
		float idle_gain = 1.0 + hum_amp * sin(t * ac_rad + seed * 29.3 + zone * 1.7);
		if (reduce < 0.5 && idle_w > 0.01 && lum > 0.06) {
			vec2 tube_cell = floor(local / vec2(18.0, 14.0));
			float tube_slot = mod(tube_cell.y + tube_cell.x * 7.0, 12.0);
			float wink_period = mix(9.0, 14.0, fract(seed * 7.13));
			float wink_clock = t / wink_period + seed * 5.37;
			float wink_cyc = floor(wink_clock);
			float wink_dt = fract(wink_clock) * wink_period;
			float picked = floor(Fx_Hash(vec2(wink_cyc, seed * 97.3)) * 12.0);
			float fires = step(0.32, Fx_Hash(vec2(wink_cyc + 19.0, seed * 41.1)));
			if (fires > 0.5 && abs(tube_slot - picked) < 0.5 && wink_dt < 0.115) {
				float wink_dip = (wink_dt < 0.038) ? 0.42 : ((wink_dt < 0.064) ? 1.06 : ((wink_dt < 0.092) ? 0.58 : 1.02));
				idle_gain *= mix(1.0, wink_dip, idle_w);
			}
		}
		if (strength <= 0.005) {
			res = clamp(color * idle_gain, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		} else {
			float f_fast = (reduce > 0.5) ? 7.0 : 42.0;
			float f_mid = (reduce > 0.5) ? 4.0 : 16.0;
			float t_fast = t * f_fast;
			float t_mid = t * f_mid;
			float h_fast = Fx_Hash(vec2(floor(t_fast) + seed * 137.0, zone * 3.17 + seed * 53.0));
			float h_slow = Fx_Hash(vec2(floor(t_mid) + seed * 71.0, zone * 1.91 + seed * 19.0));
			float sub_fast = fract(t_fast + seed * 3.1 + zone * 0.23);
			float sub_mid = fract(t_mid + seed * 1.7 + zone * 0.41);
			float buzz = (reduce > 0.5)
				? (0.88 + 0.12 * sin(t * 28.0 + seed * 29.0 + zone * 2.1))
				: (0.78 + 0.22 * step(0.22, sub_fast) * (0.84 + 0.16 * step(0.18, sub_mid)));
			float strike_edge = 1.0 - 0.45 * sub_fast;

			float gain = 1.0;
			vec3 arc_add = vec3(0.0, 0.0, 0.0);
			if (is_emp > 0.5) {
				if (h_slow < 0.48 * strength) {
					gain = (h_fast > 0.78) ? (0.85 * strike_edge + 0.10) : 0.08;
				} else if (h_fast < 0.38 * strength) {
					gain = 0.12;
				} else {
					gain = mix(1.0, 0.58 * buzz, strength);
				}
				if (h_fast > 0.91 && reduce < 0.5) {
					gain = 1.05 + 0.38 * strike_edge;
					arc_add = vec3(0.24, 0.42, 0.62) * strike_edge * (0.45 + 0.55 * lum);
				}
			} else {
				if (h_fast < 0.26 * strength) {
					gain = mix(1.0, 0.14, strength);
				} else if (h_slow < 0.24 * strength) {
					gain = mix(1.0, 0.40 * buzz, strength);
				} else {
					gain = mix(1.0, (0.76 + 0.30 * h_fast) * buzz, strength);
				}
				if (h_fast > 0.93 && reduce < 0.5) {
					gain = 1.02 + 0.32 * strike_edge;
					arc_add = vec3(0.18, 0.30, 0.42) * strength * strike_edge * (0.40 + 0.60 * lum);
				}
			}
			if (reduce > 0.5) {
				gain = mix(0.65, gain, 0.55);
			}
			res = clamp(color * (gain * idle_gain) + arc_add, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		}
	}
	return res;
}

// Where the image is read for the pixel at local (a shear, a swell or a creep move the image, never the quad's depth).
vec2 Fx_Source(float kind, vec2 local, vec2 isz, vec4 p8, vec2 st, vec2 mp, float sub_scale, out float alpha_mul, out vec2 offset)
{
	offset = vec2(0.0, 0.0);
	alpha_mul = 1.0;
	vec2 src = Snap_Sub(local + 0.5, sub_scale);
	float t = u_spriteFx[0].x / 15.0;
	float way = (kind < 1.5 || (kind > 12.5 && kind < 13.5)) ? floor(p8.y / 128.0) : 0.0;
	if (way > 0.5) {
		float amount = (kind < 1.5) ? p8.z : (p8.z - 256.0 * floor(p8.z / 256.0)) / 200.0;
		src = Snap_Sub(Fx_Plant_Alive(local + 0.5, isz, st, way, amount, (p8.y - 8.0 * floor(p8.y / 8.0)) / 6.2831853, t), sub_scale);
	} else if (kind > 14.5) {
		src = Fx_Sign_Source(local, isz, p8, t, sub_scale);
	} else if (kind > 13.5) {
		src = Fx_Crate_Source(local, isz, p8, t, sub_scale, alpha_mul);
	} else if (kind > 12.5) {
		src = Fx_Flora_Source(local, isz, p8, st, t, sub_scale, offset);
	} else if (kind > 11.5) {
		// Frame fade: the current frame of a turning radar dish, whole where the next frame covers the pixel (the
		// lay-over pass blends there), 1 - share where it does not; together an exact cross-fade of hard-edged art.
		float py = floor(p8.x / 4096.0);
		vec2 place = vec2(p8.x - py * 4096.0, py);
		float nh = floor(p8.y / 65536.0);
		float nrest = p8.y - nh * 65536.0;
		float nw = floor(nrest / 256.0);
		float share = (nrest - nw * 256.0) / 255.0;
		float oy = floor(p8.z / 4096.0);
		vec2 nl = floor(local + 0.5) + vec2(p8.z - oy * 4096.0, oy) - 2048.0;
		float cover = 0.0;
		if (nl.x >= 0.0 && nl.y >= 0.0 && nl.x < nw && nl.y < nh) {
			cover = step(0.5 / 255.0, texture2DLod(s_spriteAtlas, (place + nl + 0.5) * u_spriteLut.w, 0.0).r);
		}
		alpha_mul = (cover > 0.5) ? 1.0 : 1.0 - share;
	} else if (kind > 10.5) {
		// Frame blend: the next frame of a turning radar dish laid over the current one at its share.
		alpha_mul = p8.y;
	} else if (kind > 5.5) {
	} else if (kind < 1.5) {
		vec3 shift = Fx_Foliage_Shift(local, isz, p8.x, p8.y, p8.z, st, t, sub_scale > 1.5);
		src = Fx_Foliage_Source(local + 0.5, shift, sub_scale, offset);
	} else if (kind > 4.5) {
		// Floater: the tendrils (below 40 percent of the height) sway, growing toward their tips; the whole body bobs.
		float yf = (local.y + 0.5) / max(isz.y, 1.0);
		float tend = smoothstep(0.40, 1.0, yf);
		float sway = sin(t * 1.9 + p8.x + yf * 3.0) * u_spriteFx[1].w * tend * tend;
		float bob = sin(t * 1.3 + p8.x * 0.7) * u_spriteFx[9].z;
		src = Snap_Sub(local + 0.5 - vec2(sway, bob), sub_scale);
	} else if (kind > 3.5) {
		// Veinhole: a slow swell about the image centre; the phase is integrated on the CPU.
		float amount = u_spriteFx[11].x * (1.0 + u_spriteFx[11].w * p8.y);
		vec2 c = isz * 0.5;
		vec2 rel = local + 0.5 - c;
		// Only the monster's own pixels swell; the ground footprint round it stays put.
		vec2 nq = rel / max(c, vec2(1.0, 1.0));
		float w = 1.0 - smoothstep(0.35, 0.75, length(nq));
		float s = 1.0 + amount * sin(p8.x) * w;
		src = Snap_Sub(c + rel / s + 0.001, sub_scale);
		/*
		 * Feather the outer rim organically in ground-plane coordinates instead of the tight 0.14 diamond
		 * clip, so the painted 3x3 dirt apron melts into real terrain and the connected vein frames on
		 * OVERLAY_VEINHOLE_DUMMY cells shine through underneath, with tendril lanes bridging out into them.
		 */
		vec2 vrd = abs(nq);
		float diamond_fade = smoothstep(0.0, 0.14, 1.0 - (vrd.x + vrd.y));
		vec2 rd = nq - vec2(0.0, 0.05);
		float rad = length(rd);
		float ang = (rad > 0.001) ? atan2(rd.y, rd.x) : 0.0;
		float tend_rip = (Fx_Value_Noise(vec2(cos(ang) * 2.8 + sin(ang) * 1.4, rad * 4.5) + vec2(4.2, 1.7)) - 0.5) * 0.14;
		float rim_alpha = 1.0 - smoothstep(0.50, 0.78 + tend_rip, rad);
		float lanes = 11.0;
		float wob = (Fx_Value_Noise(vec2(rad * 6.0, ang * 2.0 + 4.0)) - 0.5) * 0.9;
		float lane = abs(fract(ang * lanes / 6.2831853 + wob) - 0.5);
		float tendril_reach = (1.0 - smoothstep(0.10, 0.28, lane)) * (1.0 - smoothstep(0.50, 0.84, rad)) * clamp(p8.z * 2.0, 0.0, 1.0);
		alpha_mul = clamp(max(rim_alpha, tendril_reach * 0.75) * diamond_fade, 0.0, 1.0);
	} else if (kind > 2.5) {
		// Vein: creeps in (scale from below), fades, shrinks when withering; both come ready from the CPU.
		float sq = floor(p8.y / 256.0);
		float s = max(sq / 255.0, 0.05);
		alpha_mul = (p8.y - sq * 256.0) / 255.0;
		// A new cell of the branch tree opens from the side its parent is on: the fade becomes a wipe along the branch.
		float pk = floor(p8.x / 8.0);
		float fk = floor(pk / 17.0);
		float wdir = pk - fk * 17.0;
		if (wdir < 15.5 && alpha_mul < 0.999) {
			float wa = wdir * 0.3926991;
			float along = clamp(0.5 + dot(local + 0.5 - isz * 0.5, vec2(cos(wa), sin(wa))) / 56.0, 0.0, 1.0);
			alpha_mul = clamp((alpha_mul * 1.5 - along) / 0.5, 0.0, 1.0);
		}
		vec2 c = isz * 0.5;
		/*
		 * The strands work slowly to and fro, twice as far where a unit is being hurt and not at all once withered. The waves are about a cell long
		 * and run on over the map, so a strand bends and keeps its thickness, and they fall to nothing at the cell's border (st: the crop's corner
		 * from the middle of its frame, whose lower half holds the cell), so strands meet those of the next cell and no seam opens there.
		 */
		float p2_rem = p8.z - floor(p8.z / 2048.0) * 2048.0;
		float wq = floor(p2_rem / 8.0);
		vec2 rim = abs(local + 0.5 + st - vec2(0.0, 12.0)) / vec2(24.0, 12.0);
		float reach = smoothstep(0.0, 0.45, 1.0 - rim.x - rim.y) * (1.0 - wq / 255.0) * (1.0 + step(0.5, p2_rem - wq * 8.0));
		vec2 mcell = vec2(mp.x / 48.0 + mp.y / 24.0, mp.y / 24.0 - mp.x / 48.0);
		float ph = Fx_Value_Noise(mcell * 0.25) * 6.2831853;
		vec2 off = vec2(1.3 * sin(mp.y * 0.17 + t * 1.9 + ph), 0.9 * cos(mp.x * 0.15 + t * 1.6 + ph * 0.7)) * reach;
		src = Snap_Sub(c + (local + 0.5 - c) / s + off + 0.001, sub_scale);
	} else {
		// Waterfall: the spray is two frames cross-faded; each carries its share in p8.y.
		alpha_mul = p8.y;
	}
	return src;
}

// A painted shadow drawn longer along its own direction: the first shadow texel found walking back
// from this pixel toward the foot, up to the added length (none: outside the image).
vec2 Shadow_Source(vec2 local, vec2 isz, vec2 place)
{
	vec2 dir = vec2(u_spriteWx[6].w, u_spriteWx[7].w);
	float reach = min(isz.x * u_spriteWx[5].w, 24.0);
	vec2 found = vec2(-1.0, -1.0);
	for (int i = 0; i < 9; ++i) {
		vec2 s = floor(local - dir * (reach * float(i) / 8.0) + 0.5);
		vec2 sc = clamp(s, vec2(0.0, 0.0), isz - 1.0);
		float idx = texture2DLod(s_spriteAtlas, (place + sc + 0.5) * u_spriteLut.w, 0.0).r;
		bool inside = s.x == sc.x && s.y == sc.y;
		if (found.x < 0.0 && inside && idx > 0.5 / 255.0) {
			found = s;
		}
	}
	return found;
}

// How much the painted shadow takes at image pixel q (0 outside the image): all of it on each texel of an 8-bit image (tc 0), what its art says in
// a TC32 one, tc its texels a pixel, below 0 where the red holds that.
float Shadow_Texel(vec2 q, vec2 isz, vec2 place, float tc)
{
	float n = max(abs(tc), 1.0);
	vec2 s = floor(q * n + 0.5);
	vec2 sc = clamp(s, vec2(0.0, 0.0), isz * n - 1.0);
	float inside = (s.x == sc.x && s.y == sc.y) ? 1.0 : 0.0;
	float cover = 0.0;
	if (tc != 0.0) {
		vec4 t = texture2DLod(s_tcAtlas, (place + sc + 0.5) * u_spriteTc.x, 0.0);
		cover = (tc < 0.0) ? t.r : t.a;
	} else {
		cover = step(0.5 / 255.0, texture2DLod(s_spriteAtlas, (place + sc + 0.5) * u_spriteLut.w, 0.0).r);
	}
	return inside * cover;
}

// 1 where the painted shadow, drawn reach px longer along dir (as Shadow_Source draws it), covers image pixel q.
float Shadow_Hit(vec2 q, vec2 isz, vec2 place, vec2 dir, float reach, float tc)
{
	float hit = Shadow_Texel(q, isz, place, tc);
	if (reach > 0.0) {
		for (int i = 1; i < 9; ++i) {
			hit = max(hit, Shadow_Texel(q - dir * (reach * float(i) / 8.0), isz, place, tc));
		}
	}
	return hit;
}

// The same for a TC32 picture that brings its own soft rim, which it keeps: the darkest texel on the way back, looked for at every pixel of it, or
// the thin parts of a finely drawn shadow would show side by side.
float Shadow_Tc_Long(vec2 q, vec2 isz, vec2 place, float reach, float tc)
{
	vec2 dir = vec2(u_spriteWx[6].w, u_spriteWx[7].w);
	float steps = max(ceil(reach), 1.0);
	float hit = Shadow_Texel(q, isz, place, tc);
	for (int i = 1; i < 25; ++i) {
		if (float(i) > steps) {
			break;
		}
		hit = max(hit, Shadow_Texel(q - dir * (reach * float(i) / steps), isz, place, tc));
	}
	return hit;
}

// How far the shadow runs from image pixel q back toward its caster, px: the far end of an unbroken row of shadow
// texels along -dir, sampled every 4 px. The row may begin up to lead px behind q (the lengthened part, and a pixel just
// past the far end). 0: no shadow on the line.
float Shadow_Run(vec2 q, vec2 isz, vec2 place, vec2 dir, float lead, float tc)
{
	float run = 0.0;
	float state = 0.0;
	for (int i = 0; i < 14; ++i) {
		float t = 4.0 * float(i);
		float hit = Shadow_Texel(q - dir * t, isz, place, tc);
		if (hit > 0.5 && state < 1.5) {
			state = 1.0;
			run = t + 2.0;
		} else if (hit < 0.5 && (state > 0.5 || t > lead)) {
			state = 2.0;
		}
	}
	return run;
}

/*
 * A painted shadow of the world as a cast shadow (gpusprite.h GpuSprite_Set_Cast_Shadows): the share of image pixel q the
 * shadow covers, 0 .. 1. The edge is as wide as the shadow has run from its caster, the rule of the unit shadows from
 * lights (gpulight.h CAST_SOFT_PX 1.25 px and CAST_SOFT_GROW 0.008 px a lepton, 0.067 px a pixel along the painted
 * direction), plus 0.008 px a lepton its caster is above the ground (lift: an aircraft, a jumpjet): half a pixel where
 * the shadow leaves a caster on the ground and at most 4.5 px (sunshadow.h Penumbra_Px). A pixel beside the shadow takes
 * the run of the line 4 px to either side of its own.
 */
float Shadow_Soft_Cover(vec2 q, vec2 isz, vec2 place, float lift, float reach, float tc, float wide)
{
	vec2 dir = vec2(u_spriteWx[6].w, u_spriteWx[7].w);
	vec2 side = vec2(-dir.y, dir.x);
	float lead = reach + 4.0;
	float run = max(Shadow_Run(q, isz, place, dir, lead, tc), max(Shadow_Run(q + side * 4.0, isz, place, dir, lead, tc), Shadow_Run(q - side * 4.0, isz, place, dir, lead, tc)));
	float sum = 0.0;
	if (run > 0.0) {
		float r = clamp(min(run * 0.25, 1.25) + 0.067 * run + 0.008 * lift, 0.5, 4.5) * wide;
		sum = 2.0 * Shadow_Hit(q, isz, place, dir, reach, tc);
		for (int i = 0; i < 8; ++i) {
			float a = 0.7853982 * float(i);
			float rr = r * ((mod(float(i), 2.0) < 0.5) ? 1.0 : 0.55);
			sum += Shadow_Hit(q + vec2(cos(a), sin(a)) * rr, isz, place, dir, reach, tc);
		}
	}
	return sum * 0.1;
}

// 1 where the 8-bit body atlas frame at place (size bsz) has a non-zero texel at integer coords ip,
// strictly bounds-checked to [0, bsz) so adjacent atlas sprites never bleed into the shadow.
float Shadow_Body_Texel(vec2 ip, vec2 bsz, vec2 place)
{
	vec2 sc = clamp(ip, vec2(0.0, 0.0), bsz - 1.0);
	float inside = (ip.x >= -0.5 && ip.y >= -0.5 && ip.x <= bsz.x - 0.5 && ip.y <= bsz.y - 0.5) ? 1.0 : 0.0;
	return inside * step(0.5 / 255.0, texture2DLod(s_spriteAtlas, (place + sc + 0.5) * u_spriteLut.w, 0.0).r);
}

// Bilinear silhouette coverage over the 8-bit indexed body atlas at continuous body coordinates b.
float Shadow_Body_Bilinear(vec2 b, vec2 bsz, vec2 place)
{
	vec2 p = b - 0.5;
	vec2 i0 = floor(p);
	vec2 f = p - i0;
	float c00 = Shadow_Body_Texel(i0, bsz, place);
	float c10 = Shadow_Body_Texel(i0 + vec2(1.0, 0.0), bsz, place);
	float c01 = Shadow_Body_Texel(i0 + vec2(0.0, 1.0), bsz, place);
	float c11 = Shadow_Body_Texel(i0 + vec2(1.0, 1.0), bsz, place);
	return mix(mix(c00, c10, f.x), mix(c01, c11, f.x), f.y);
}

// Inverse-maps shadow-space point q back to body-space (bx, by) and samples bilinear coverage.
float Shadow_Proj_Sample(vec2 q, vec2 bsz, vec2 place, float foot_y, vec2 sxy)
{
	float h = (q.y - foot_y) / sxy.y;
	vec2 b = vec2(q.x - h * sxy.x, foot_y - h);
	return step(-0.5, h) * Shadow_Body_Bilinear(b, bsz, place);
}

// Projected ground infantry shadow coverage (0..1) at pixel center q = local + 0.5:
// crisp and anchored at the boots (h = 0), with progressive penumbra toward the head/tip.
float Shadow_Proj_Cover(vec2 q, vec2 bsz, vec2 place, float foot_y, vec2 sxy)
{
	if (sxy.y >= -1.0e-5) {
		return 0.0;
	}
	float h = max(0.0, (q.y - foot_y) / sxy.y);
	float stretch = abs(sxy.y) / 0.2809;
	float run = h * stretch;
	float r_pen = clamp(min(run * 0.25, 1.25) + 0.067 * run, 0.0, 2.8);
	float ry_lim = max(0.0, foot_y - q.y);
	float r = min(r_pen, 0.75 * ry_lim);
	float rx = max(0.35, r);
	float ry = min(max(0.35, r), ry_lim);

	float sum = 2.0 * Shadow_Proj_Sample(q, bsz, place, foot_y, sxy);
	for (int i = 0; i < 8; ++i) {
		float a = 0.7853982 * float(i);
		float scale = (mod(float(i), 2.0) < 0.5) ? 1.0 : 0.55;
		vec2 off = vec2(cos(a) * rx, sin(a) * ry) * scale;
		sum += Shadow_Proj_Sample(q + off, bsz, place, foot_y, sxy);
	}
	return sum * 0.1;
}

float Fall_Streak_Column(float col, float y, float t, float seed)
{
	float h = Fx_Hash(vec2(col, seed));
	float h2 = Fx_Hash(vec2(col + 17.0, seed + 3.0));
	float v = (y - t * u_spriteFx[4].x * mix(0.75, 1.3, h)) / u_spriteFx[4].y + h2 * 7.0;
	float f = fract(v);
	float s = smoothstep(0.0, 0.25, f) * (1.0 - smoothstep(0.25, 0.9, f));
	return s * (0.5 + 0.5 * Fx_Hash(vec2(floor(v), col)));
}

// The streaks run in columns two map pixels wide. On HD art (sub: its texels a map pixel) each blends into the next, else their
// edges would lie on it as upright bands.
float Fall_Streak(vec2 p, float t, float seed, float sub)
{
	float col = floor(p.x * 0.5);
	float s = Fall_Streak_Column(col, p.y, t, seed);
	if (sub > 1.5) {
		s = mix(s, Fall_Streak_Column(col + 1.0, p.y, t, seed), smoothstep(0.0, 1.0, p.x * 0.5 - col));
	}
	return s;
}

// The effect's colour change on the pixel's own colour (the lights and weather already applied).
// Fiend: the green crystal pixels (green clearly above red and blue) catch an occasional glint that
// sweeps across the body, glow faintly at night and flare while it attacks. Colour only: no pixel moves.
vec3 Fx_Fiend_Colour(vec3 color, vec2 local, vec2 isz, vec4 p8)
{
	float t = u_spriteFx[0].x / 15.0;
	float night = u_spriteFx[1].z;
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	float gm = smoothstep(0.04, 0.16, color.g - max(color.r, color.b));
	float diag = 0.5 * (local.x / max(isz.x, 1.0) + local.y / max(isz.y, 1.0));
	float cyc = fract(t / 5.0 + p8.x * 0.15915494);
	float pos = clamp(cyc / 0.16, 0.0, 1.0);
	float gx = (diag - (pos * 1.5 - 0.25)) / 0.13;
	float band = exp(-gx * gx) * sin(pos * 3.1415927) * step(cyc, 0.16);
	float spark = smoothstep(0.30, 0.65, lum);
	float flare = p8.y * (0.5 + 0.5 * sin(t * 40.0 + local.x * 0.9 + local.y * 0.7));
	vec3 c = color + vec3(0.75, 1.0, 0.82) * (gm * (0.55 * band * (0.4 + spark) + 0.35 * flare * (0.3 + spark)));
	c += vec3(0.25, 0.95, 0.40) * (gm * night * (0.10 + 0.04 * sin(t * 0.8 + p8.x)) * (0.3 + lum));
	return clamp(c, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

// Tiberium flora's crystal pixels by palette index (spritefx.cpp Flora_Index_Weight is the same rule): 1 a crystal, 0.7 a
// pale crystal (a trunk spot, a crystal tip), 0 none. sel: 1 remap ramp (drawn through a Tiberium colour scheme, as the
// Tiberium overlays), 2 theatre palette (Fona), 3 unit palette (the spawners).
float Fx_Flora_Mask(float sel, float idx)
{
	if (sel < 1.5) {
		if (idx > 15.5 && idx < 31.5) {
			return 1.0;
		}
		return (idx > 31.5 && idx < 36.5) ? 0.7 : 0.0;
	}
	if (sel < 2.5) {
		if (idx > 207.5 && idx < 219.5) {
			return 1.0;
		}
		return ((idx > 95.5 && idx < 103.5) || (idx > 143.5 && idx < 151.5) || (idx > 159.5 && idx < 167.5)) ? 0.7 : 0.0;
	}
	return ((idx > 167.5 && idx < 175.5) || (idx > 191.5 && idx < 199.5)) ? 1.0 : 0.0;
}

// Tiberium flora: a crystal pixel is drawn at full light (neutral), as the Tiberium overlay is (Draw_Overlay draws it at
// NORMAL_LIGHT, so the cell's night never dims it), with a slow pulse rising up the plant (+/- 9 percent, 1.8 x at night), a
// shimmer of brief brightenings in 2 x 2 pixel blocks (up to 20 percent, mostly at night) and at night a faint glow in the
// crystal's own colour. Scaled by the glow level (p8.z's high part). Colour only.
vec3 Fx_Flora_Colour(vec3 color, vec3 neutral, float idx, vec2 local, vec2 isz, vec4 p8, vec2 fst)
{
	p8.y -= 128.0 * floor(p8.y / 128.0);		// Without the way it moves.
	float u = floor(p8.y / 8.0);
	float pod = floor(u / 4.0);
	float sel = u - 4.0 * pod;
	float glowlv = floor(p8.z / 256.0) - 256.0 * floor(p8.z / 65536.0);
	float t = u_spriteFx[0].x / 15.0;
	float night = u_spriteFx[1].z;
	if (pod > 0.5) {
		// Pods swell with the breath (Fx_Flora_Source): the whole body of a pod plant, the pod pixels (the flesh ramp) of a stalk.
		float pm = (pod < 1.5) ? 1.0 : ((idx > 95.5 && idx < 111.5) ? 1.0 : 0.0);
		float depth = (pod < 1.5) ? 0.05 : 0.12;
		float swell = sin(t * 1.3 + (p8.y - 8.0 * u));
		color = clamp(color * (1.0 + depth * pm * swell * (glowlv / 255.0)), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	// At night the whole plant glows in its own colours: its body keeps its unlit colour, as the crystals do, and takes a dim
	// glow on the plant's slow breath, so bark, pods and fronds read in the dark; the crystals below glow brighter.
	float bk = night * glowlv / 255.0;
	if (bk > 0.0) {
		float bpeak = max(max(neutral.r, neutral.g), max(neutral.b, 0.05));
		float bwave = 0.5 + 0.5 * sin(t * 1.3 + (p8.y - 8.0 * u));
		vec3 body = max(color, neutral) + (neutral / bpeak) * (0.07 * (0.6 + 0.4 * bwave) * (0.3 + 0.7 * bpeak));
		color = mix(color, clamp(body, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), bk);
	}
	float m = Fx_Flora_Mask(sel, idx) * glowlv / 255.0;
	if (m <= 0.0) {
		return color;
	}
	float up = 1.0 - (local.y + 0.5) / max(isz.y, 1.0);
	if (fst.x > 0.5) {
		// Rises from the planted foot to the top of the plant, not from the image bottom.
		float ftop = floor(fst.x / 65536.0);
		float fbase = fst.x - ftop * 65536.0 - 256.0 * floor((fst.x - ftop * 65536.0) / 256.0);
		up = clamp((isz.y - (local.y + 0.5) - fbase) / max(ftop - fbase, 1.0), 0.0, 1.0);
	}
	float wave = 0.5 + 0.5 * sin(t * 1.2 + (p8.y - 8.0 * u) - up * 2.4);
	// Shimmer: each 2 x 2 block of crystal or pod pixels brightens briefly on its own slow beat, more at night.
	float sh = Fx_Hash(floor(local / 2.0) + vec2(p8.y * 1.7, 3.1));
	float tw = 0.5 + 0.5 * sin(t * (1.4 + 1.6 * sh) + sh * 6.2831853);
	tw = tw * tw * tw;
	vec3 lit = max(color, neutral) * (1.0 + 0.18 * (1.0 + 0.8 * night) * (wave - 0.5) + 0.20 * (0.35 + 0.65 * night) * tw);
	float peak = max(max(neutral.r, neutral.g), max(neutral.b, 0.05));
	lit += (neutral / peak) * ((0.05 + 0.12 * night) * (0.4 + 0.6 * wave) * (0.3 + 0.7 * peak));
	return mix(color, clamp(lit, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), m);
}

// A Tiberium field cell's crystals (the flora effect's field form, spritefx.h SpriteFx_Tag_Tiberium_Field; p8.x growth 0..1):
// the remap ramp's crystal pixels turn paler, toward their own peak grey, more on the lit facets than the dark ones so each
// crystal keeps its shape, and lean toward cyan (green to mint, blue to ice); at night the lightest facets go near white.
// Scaled by the glow level (p8.z's high part). Colour only.
vec3 Fx_Field_Crystal(vec3 color, float idx, vec4 p8)
{
	float m = Fx_Flora_Mask(1.0, idx) * (floor(p8.z / 256.0) - 256.0 * floor(p8.z / 65536.0)) / 255.0;
	if (m <= 0.0) {
		return color;
	}
	float night = u_spriteFx[1].z;
	float peak = max(max(color.r, color.g), max(color.b, 0.05));
	float pale = (0.20 + 0.16 * night) * peak * peak;
	vec3 c = mix(color, vec3(peak, peak, peak), pale);
	float gdom = clamp((color.g - max(color.r, color.b)) / peak, 0.0, 1.0);
	float bdom = clamp((color.b - max(color.r, color.g)) / peak, 0.0, 1.0);
	c.b = mix(c.b, c.g, 0.14 * gdom);
	c.g = mix(c.g, c.b, 0.12 * bdom);
	// The darker facets a little deeper, so each crystal keeps its edge against the glow.
	c *= 1.0 - 0.18 * (1.0 - peak);
	float tip = smoothstep(0.80, 0.98, peak);
	c = mix(c, vec3(1.0, 1.0, 1.0), 0.60 * night * tip * (0.55 + 0.45 * clamp(p8.x, 0.0, 1.0)));
	return mix(color, clamp(c, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), m);
}

// How much of a pixel of a field's picture is crystal: its glow, which thins toward the rims, the glass, which is never brown as the soil is, and white tips.
float Fx_Crystal_Share(vec3 art, float glow)
{
	float glass = max(smoothstep(0.0, 0.06, max(art.g, art.b) - art.r), smoothstep(0.55, 0.75, min(art.r, min(art.g, art.b))));
	return max(smoothstep(0.02, 0.10, glow), glass);
}

// The same crystals on true-colour art (spritefx.h GpuCrystalLook). By day they stay as painted. At night they shine (crystal_night.sh), their pale
// rims in the colour hue of the Tiberium, and the soil round them goes down. art: the colour before the light, crystal: how much of the pixel is crystal.
vec3 Fx_Painted_Crystal(vec3 color, vec3 art, float crystal, vec4 p8, vec3 hue)
{
	float night = u_spriteFx[1].z * (floor(p8.z / 256.0) - 256.0 * floor(p8.z / 65536.0)) / 255.0;
	float l = dot(art, vec3(0.299, 0.587, 0.114));
	hue /= max(dot(hue, vec3(0.299, 0.587, 0.114)), 0.05);
	float grey = 1.0 - (max(art.r, max(art.g, art.b)) - min(art.r, min(art.g, art.b))) / max(max(art.r, max(art.g, art.b)), 0.02);
	vec3 c = mix(art, min(hue * l, vec3(1.0, 1.0, 1.0)), u_spriteFx[13].w * smoothstep(0.35, 0.75, grey) * smoothstep(0.40, 0.65, l) * crystal);
	return mix(color, mix(min(color, art + 0.02) * u_spriteFx[13].z, Crystal_Shine(c), crystal), night);
}

// Horde Defence: the unit's colours pulled toward Tiberium green, its light and dark kept; 3-pixel
// facets catch a glint and a faint glow pulses on the unit's phase (stronger at night). Colour only.
vec3 Fx_Tiberium_Colour(vec3 color, vec2 local, vec4 p8)
{
	float t = u_spriteFx[0].x / 15.0;
	float night = u_spriteFx[1].z;
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	vec3 tib = vec3(0.30, 1.0, 0.42) * (0.20 + 1.05 * lum);
	vec3 c = mix(color, tib, p8.y);
	float facet = Fx_Hash(floor(local / 3.0) + vec2(p8.x * 3.1, 0.0));
	float pulse = 0.5 + 0.5 * sin(t * 2.2 + p8.x);
	float glint = smoothstep(0.80, 0.97, facet) * (0.5 + 0.5 * sin(t * 1.3 + facet * 6.2831853));
	c += vec3(0.25, 0.95, 0.40) * (p8.z * (1.0 + 0.8 * night) * (0.35 + 0.65 * pulse) * (0.3 + lum) + 0.18 * glint * lum);
	return clamp(c, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

/*
 * The veinhole's painted pit (VEINHOLE.TEM, a three-cell diamond of painted ground drawn over the real ground) is darker
 * than the veins round it: a band down its west slope and along its far rim, on top of the deep throat round the
 * monster. q: the frame from -1 to 1 across and down. The art's low-frequency darkening is three soft blobs (fitted to
 * frame 0 blurred over 5 pixels against the ground round it, rms 0.035 of the brightness): the throat (kept, half of it
 * away from the monster), the west slope and the far rim (lifted away), so the slopes meet the surrounding veins and
 * the pit still reads as a pit. Bright vein strands take half the lift so they do not burn out.
 */
vec3 Veinhole_Lift(vec3 color, vec2 q)
{
	vec2 d1 = (q - vec2(0.013, 0.250)) / vec2(0.364, 0.527);
	vec2 d2 = (q - vec2(-0.563, 1.500)) / vec2(0.278, 1.513);
	vec2 d3 = (q - vec2(0.822, -0.572)) / vec2(2.000, 0.409);
	float g1 = 0.461 * exp(-dot(d1, d1));
	float g2 = 0.656 * exp(-dot(d2, d2));
	float g3 = 0.103 * exp(-dot(d3, d3));
	float painted = min(g1 + g2 + g3, 0.8);
	float keep = 0.5 + 0.5 * (1.0 - smoothstep(0.4, 1.2, length(d1)));
	float gain = min((1.0 - g1 * keep) / (1.0 - painted), 1.6);
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	gain = mix(gain, 1.0 + 0.5 * (gain - 1.0), smoothstep(0.5, 0.9, lum));
	return color * gain;
}

// Distance to the nearest edge of a jittered cell pattern (second nearest less nearest feature point), in cells.
float Vein_Crack(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	float d1 = 8.0;
	float d2 = 8.0;
	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			vec2 o = vec2(float(x), float(y));
			precise vec2 c = i + o;
			vec2 h = vec2(Fx_Hash(c), Fx_Hash(c + vec2(17.3, 5.1)));
			vec2 r = o + 0.1 + 0.8 * h - f;
			float d = dot(r, r);
			if (d < d1) {
				d2 = d1;
				d1 = d;
			} else if (d < d2) {
				d2 = d;
			}
		}
	}
	return sqrt(d2) - sqrt(d1);
}

/*
 * The veinhole's pit ring (the eight cells round the monster hold no vein overlay: the painted pit covers them) bridged with
 * veins, so the vein field runs into the monster instead of stopping at a bare dirt ring. Tendrils run out from the
 * tentacles' tips (about 0.4 of the diamond from the throat) and break up into the cracked vein mesh by the pit's rim,
 * where the overlay veins of the cells round it begin. Vein colours of the overlay art at the ground's light. q: the frame from -1 to 1 across
 * and down (ground axes: the frame is 2:1 like the ground, so a unit of q is half_w ground pixels either way); px: the
 * pixel's offset from the frame centre in pixels.
 */
vec3 Veinhole_Veins(vec3 color, vec2 q, vec2 px, float half_w, float breath, float vein_share)
{
	if (vein_share <= 0.0) {
		return color;
	}
	vec2 qq = q - vec2(0.013, 0.250);
	float rr = length(qq);
	float diamond = abs(q.x) + abs(q.y);
	float reach = smoothstep(0.36, 0.55, rr) * (1.0 - smoothstep(0.85, 1.02, diamond)) * clamp(vein_share * 4.0, 0.0, 1.0);
	if (reach <= 0.0) {
		return color;
	}
	// Ground pixels (the 2:1 frame unsquashed): the mesh cells are about 7 pixels across, as the overlay's.
	vec2 gp = vec2(px.x, px.y * 2.0);
	float crack = Vein_Crack(gp / 7.0 + vec2(3.7, 1.3));
	float mesh = 1.0 - smoothstep(0.05, 0.16, crack);
	// Tendrils: eleven lanes round the throat that wander, thinning outward.
	float a = atan2(qq.y, qq.x);
	float lanes = 11.0;
	float wob = (Fx_Value_Noise(vec2(rr * 6.0, a * 2.0 + 4.0)) - 0.5) * 0.9;
	float lane = abs(fract(a * lanes / 6.2831853 + wob) - 0.5) * 6.2831853 / lanes * rr * half_w;
	float width = mix(2.4, 0.9, smoothstep(0.4, 0.9, rr));
	float tendril = (1.0 - smoothstep(width * 0.5, width, lane)) * (1.0 - smoothstep(0.62, 0.86, rr));
	float mesh_k = smoothstep(0.50, 0.80, rr);
	float v = clamp(max(tendril, mesh * mesh_k), 0.0, 1.0) * reach;
	float core = clamp(max(tendril * (1.0 - smoothstep(width * 0.2, width * 0.55, lane)), (1.0 - smoothstep(0.02, 0.07, crack)) * mesh_k), 0.0, 1.0) * reach;
	// From the painted ground's own brightness, which already carries the hour and the cell's light: vein colours as
	// fixed values stayed daylight bright at night.
	float lum = max(dot(color, vec3(0.299, 0.587, 0.114)), 0.02);
	vec3 body = lum * vec3(1.95, 0.95, 0.26);
	vec3 hot = lum * vec3(2.45, 1.85, 0.75);
	vec3 bed = color * vec3(0.80, 0.68, 0.56);
	vec3 col = mix(color, bed, 0.35 * reach);
	col = mix(col, body, 0.85 * v);
	col = mix(col, hot, 0.7 * core * (0.85 + 0.3 * breath));
	return col;
}

// mp: the pixel's map position in tactical pixels (screen position plus the scroll). sub: texels a map pixel in HD art, else 1.
// painted: 1 for a true-colour picture, which holds a vein hole's veins and a fall's foam and streaks of its own.
vec3 Fx_Colour(float kind, vec3 color, vec2 local, vec2 isz, vec4 p8, vec2 mp, float sub, float painted)
{
	float t = u_spriteFx[0].x / 15.0;
	float night = u_spriteFx[1].z;
	if (kind > 4.5) {
		// Floater: a slow glow pulse inside the bladder (deeper at night), and a white-green flash while it discharges.
		float yf = (local.y + 0.5) / max(isz.y, 1.0);
		float bl = 1.0 - smoothstep(0.30, 0.62, yf);
		float lum = dot(color, vec3(0.299, 0.587, 0.114));
		float pulse = 0.5 + 0.5 * sin(t * 1.1 + p8.x);
		float glow = u_spriteFx[10].z * (1.0 + 0.9 * night) * (0.35 + 0.65 * pulse * pulse) * bl;
		color += vec3(0.30, 1.0, 0.45) * (glow * (0.25 + lum));
		color += vec3(0.75, 1.0, 0.90) * (u_spriteFx[11].y * p8.y * bl * (0.4 + 0.6 * lum));
		return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	if (kind > 3.5) {
		// Veinhole: the monster's own pixels (not the ground footprint round it) glow with its breath, deeper while excited.
		vec2 c = isz * 0.5;
		vec2 q = (local + 0.5 - c) / max(c, vec2(1.0, 1.0));
		float w = 1.0 - smoothstep(0.35, 0.75, length(q));
		float breath = 0.5 + 0.5 * sin(p8.x);
		float k = w * (0.7 + 0.8 * p8.y);
		color *= 1.0 + 0.06 * k * (breath - 0.5);
		if (painted < 0.5) {
			color = Veinhole_Lift(color, q);
			color = Veinhole_Veins(color, q, local + 0.5 - c, c.x, breath, p8.z);
		}
		return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	if (kind < 1.5) {
		return color;
	}
	if (kind > 2.5) {
		float p2_rem = p8.z - floor(p8.z / 2048.0) * 2048.0;
		float wq = floor(p2_rem / 8.0);
		float wither = wq / 255.0;
		float agit = (p2_rem - wq * 8.0) / u_spriteFx[10].y;
		float spd = u_spriteFx[8].x * (1.0 + agit * (u_spriteFx[9].w - 1.0));
		float night_k = 1.0 + night * u_spriteFx[9].x;
		// p8.x: crest phase + 8 x (direction 0..16 + 17 x crest strength 0..15), see spritefx.cpp Pack_Vein.
		float pk = floor(p8.x / 8.0);
		float cph0 = p8.x - pk * 8.0;
		float fk = floor(pk / 17.0);
		float dirk = pk - fk * 17.0;
		float flow = fk / 15.0;
		// Throb phase from noise over the map at this pixel (THROB_CELLS 4 cells per lattice step, spritefx.h), so it runs
		// on across cell borders; a phase per sprite made each cell's diamond throb as a block.
		vec2 mcell = vec2(mp.x / 48.0 + mp.y / 24.0, mp.y / 24.0 - mp.x / 48.0);
		float base = Fx_Value_Noise(mcell * 0.25) * 6.2831853;
		float ph = base;
		// A slow throb of the strand's own brightness (phase from map noise), a faint warm glow in its darkest pixels,
		// and a short flare where a unit is being hurt; the art's colours stay in charge.
		float wave = 0.5 + 0.5 * sin(ph - t * spd);
		// The swing of the throb: the noise throb alone, or, in a cell of the branch tree, a crest running out along the branch
		// (phase from the path length from the hole, across the sprite 0.0299 rad per px = 7 cells of 30 px per wavelength)
		// with the noise kept under it at a lower depth.
		float swing = wave - 0.5;
		float crest = 0.0;
		if (fk > 0.5) {
			float cph = cph0;
			if (dirk < 15.5) {
				float a = dirk * 0.3926991;
				cph += dot(local - isz * 0.5, vec2(cos(a), sin(a))) * 0.0299;
			}
			float wc = 0.5 + 0.5 * sin(cph - t * u_spriteFx[12].x * (1.0 + agit * (u_spriteFx[9].w - 1.0)));
			swing = (1.0 - flow * (1.0 - u_spriteFx[12].z)) * swing + flow * u_spriteFx[12].y * (wc - 0.5);
			crest = wc * wc * wc * flow;
		}
		float depth = u_spriteFx[8].y * (1.0 + agit * (u_spriteFx[10].x - 1.0)) * night_k * (1.0 - wither);
		float lum = dot(color, vec3(0.299, 0.587, 0.114));
		float dark = 1.0 - smoothstep(0.06, 0.34, lum);
		color *= 1.0 + depth * swing;
		color += vec3(1.0, 0.62, 0.22) * (crest * u_spriteFx[12].w * (0.3 + lum) * night_k * (1.0 - wither));
		color += vec3(0.30, 0.12, 0.04) * (dark * (0.012 + 0.016 * wave) * night_k * (1.0 - wither));
		color += vec3(1.0, 0.62, 0.22) * (agit * 0.05 * (0.3 + lum) * (0.6 + 0.4 * sin(t * 7.0 + ph)));
		// Subtle organic copper-flesh specular pulse synchronized to the vein's living throb (replaces artificial cold cyan sweep).
		float flesh_pulse = clamp(0.35 * wave * wave + 0.65 * crest, 0.0, 1.0);
		float sheen_spec = pow(smoothstep(0.18, 0.78, lum), 1.6) * flesh_pulse;
		color += vec3(0.88, 0.52, 0.34) * (sheen_spec * u_spriteFx[8].z * 0.55 * night_k * (1.0 - wither));
		float k = wither * u_spriteFx[9].y;
		color *= max(vec3(1.0, 1.0, 1.0) - k * vec3(0.8, 1.0, 1.15), vec3(0.0, 0.0, 0.0));
		return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	// Waterfall: faster, brighter streaks on the animation's own pixels, foam at the top lip and the foot.
	float inten = u_spriteFx[4].w + u_spriteFx[5].x * max(u_spriteFx[1].x, u_spriteFx[1].y);
	float st = Fall_Streak(local, t, p8.x, sub);
	float yf = (local.y + 0.5) / max(isz.y, 1.0);
	float top = 1.0 - smoothstep(0.0, u_spriteFx[5].z, yf);
	float foot = smoothstep(1.0 - u_spriteFx[6].x, 1.0, yf);
	// Sparkle: per-pixel noise cross-faded between two steps, so it shimmers and never flips.
	float sf = t * 1.2;
	float sph = fract(sf);
	// Steps taken mod 400 (a 333 s loop that divides the clock's 60000 s wrap) so the hash keeps its precision on a long session.
	float sn = floor(sf) - floor(sf / 400.0) * 400.0;
	float sn1 = (sn > 398.5) ? 0.0 : sn + 1.0;
	float spk = mix(Fx_Hash(local + sn), Fx_Hash(local + sn1), sph * sph * (3.0 - 2.0 * sph));
	float sp = 1.0 - u_spriteFx[6].w + u_spriteFx[6].w * spk;
	float dim = 1.0 - u_spriteFx[7].x * night;
	color *= max(1.0 + u_spriteFx[4].z * mix(1.0, u_spriteFx[13].y, painted) * inten * (st * 1.4 - 0.35), 0.0);
	vec3 foam = mix(vec3(0.80, 0.90, 1.0), color * (u_spriteFx[13].x / max(max(color.r, color.g), max(color.b, 0.25))), painted);
	color += foam * ((top * u_spriteFx[5].y + foot * u_spriteFx[5].w) * sp * inten * dim);
	return min(color, vec3(1.0, 1.0, 1.0));
}

// GDI Tech Center dome: how much of this pixel is glass. The glass is painted in the house colour ramp
// (palette 16 to 31); on the building body only the ellipse fitted to the dome (spritefx.cpp) counts, on the
// dome animation the whole image does. The look constants: 30 percent of the glass clear, warm interior light.
float Fx_Dome_Glass(float pal_idx, vec2 local, vec4 p8)
{
	if (pal_idx < 15.5 || pal_idx > 31.5) {
		return 0.0;
	}
	float ryq = floor(p8.y / 4096.0);
	float rxq = p8.y - ryq * 4096.0;
	if (rxq < 0.5) {
		return 1.0;
	}
	float cyq = floor(p8.x / 4096.0);
	float cxq = p8.x - cyq * 4096.0;
	vec2 d = (local + 0.5 - vec2(cxq, cyq) / 16.0) / (vec2(rxq, ryq) / 16.0);
	return 1.0 - smoothstep(0.78, 0.92, dot(d, d));
}

vec3 Fx_Dome_Colour(vec3 color, float glass, vec2 local, vec4 p8)
{
	float t = u_spriteFx[0].x / 15.0;
	float glow = glass * u_spriteFx[1].z * p8.z * (0.85 + 0.15 * sin(t * 0.7 + local.x * 0.06 + local.y * 0.04));
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	// The interior lamp: brightest at the middle of the glass, fading toward the rim (the whole image on the animation).
	float core = 1.0;
	float ryq = floor(p8.y / 4096.0);
	float rxq = p8.y - ryq * 4096.0;
	if (rxq >= 0.5) {
		float cyq = floor(p8.x / 4096.0);
		float cxq = p8.x - cyq * 4096.0;
		vec2 d = (local + 0.5 - vec2(cxq, cyq) / 16.0) / (vec2(rxq, ryq) / 16.0);
		core = 1.0 - 0.65 * clamp(dot(d, d), 0.0, 1.0);
	}
	color += vec3(1.0, 0.78, 0.46) * (glow * core * (0.45 + 0.55 * min(lum * 2.5, 1.0)));
	return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

// Explosion fireball (kind 8; progress p8.x through the animation, strength p8.y, seed p8.z). Colour only, from the
// art's own pixels: orange and yellow pixels are flame (red well above blue), grey and brown ones are smoke. While the
// ball burns the flame is lifted by its own brightness and the brightest pixels go toward white-yellow; later the dim
// flame edges cool toward smoke. The constants are the look: lift 0.55, core 0.5, cooling 0.55.
vec3 Fx_Fire_Colour(vec3 color, vec2 local, vec4 p8)
{
	{
		// Ground fire (progress above 1: 2 + loop phase; seed above 0.5 = Reduce flashes). The flicker is hashed on the loop
		// phase, so it changes with each frame of the animation; flame pixels are lifted, bright ones go to a pale core,
		// dim ones to a deeper orange-red.
		float phase = p8.x - 2.0;
		float red = step(0.5, p8.z);
		float seed = p8.z - 0.5 * red;
		float lumf = dot(color, vec3(0.299, 0.587, 0.114));
		float flamef = smoothstep(0.03, 0.22, color.r - color.b);
		float nf = Fx_Hash(local * 0.43 + vec2(phase * 29.0 + seed * 17.0, phase * 11.0 + seed * 5.0));
		float flickf = 1.0 + (1.0 - 0.5 * red) * 0.45 * (nf - 0.5);
		vec3 litf = color * (1.0 + 0.9 * p8.y * flamef * (0.5 + 0.5 * lumf) * flickf);
		float coref = smoothstep(0.40, 0.85, lumf);
		litf = mix(litf, vec3(1.0, 0.95, 0.72) * flickf, coref * flamef * 0.6 * p8.y);
		float edgef = 1.0 - smoothstep(0.25, 0.60, lumf);
		litf = mix(litf, litf * vec3(1.25, 0.78, 0.40), edgef * flamef * 0.55 * p8.y);
		return clamp(litf, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
}

vec3 Fx_Fireball_Colour(vec3 color, vec2 local, vec4 p8)
{
	float prog = clamp(p8.x, 0.0, 1.0);
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	float flame = smoothstep(0.03, 0.22, color.r - color.b);
	float hot = 1.0 - smoothstep(0.30, 0.95, prog);
	float core = smoothstep(0.45, 0.90, lum) * hot;
	float flick = 0.92 + 0.16 * Fx_Hash(local * 0.37 + vec2(p8.z * 17.0, p8.z * 5.0));
	vec3 lit = color * (1.0 + 0.55 * p8.y * flame * hot * (0.4 + 0.6 * lum) * flick);
	lit = mix(lit, vec3(1.0, 0.94, 0.74), core * 0.5 * p8.y);
	float cool = smoothstep(0.30, 1.0, prog);
	float edge = 1.0 - smoothstep(0.35, 0.75, lum);
	vec3 smoke = vec3(lum, lum, lum) * vec3(0.92, 0.80, 0.70);
	lit = mix(lit, smoke, cool * edge * flame * 0.55 * p8.y);
	return clamp(lit, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

// The floater's bladder is a little see-through where it is brightest.
float Fx_Floater_Alpha(vec2 local, vec2 isz, vec3 color)
{
	float yf = (local.y + 0.5) / max(isz.y, 1.0);
	float bl = 1.0 - smoothstep(0.30, 0.62, yf);
	return 1.0 - u_spriteFx[10].w * bl * smoothstep(0.35, 0.9, dot(color, vec3(0.299, 0.587, 0.114)));
}

float Hidden_Cover(vec2 l, vec2 isz, vec2 place, float is_tc, float is_vtc)
{
	if (l.x < 0.0 || l.y < 0.0 || l.x >= isz.x || l.y >= isz.y) {
		return 0.0;
	}
	if (is_tc > 0.5) {
		vec2 tsub = (is_tc > 1.5) ? floor(l * is_tc) : l;
		return step(0.5 / 255.0, texture2DLod(s_tcAtlas, (place + tsub + 0.5) * u_spriteTc.x, 0.0).a);
	}
	if (is_vtc > 0.5) {
		return step(0.5 / 255.0, texture2DLod(s_voxTc, (place + l + 0.5) * u_spriteTc.z, 0.0).r);
	}
	return step(0.5 / 255.0, texture2DLod(s_spriteAtlas, (place + l + 0.5) * u_spriteLut.w, 0.0).r);
}

vec4 Hidden_Colour(float code, out float kind, out float fade)
{
	float packed = code - 1.0;
	kind = floor(packed / 4194304.0);
	float rest = packed - kind * 4194304.0;
	float f6 = floor(rest / 65536.0);
	float c = rest - f6 * 65536.0;
	float r5 = floor(c / 2048.0);
	c = c - r5 * 2048.0;
	float g6 = floor(c / 32.0);
	float b5 = c - g6 * 32.0;
	fade = f6 / 63.0;
	return vec4(r5 / 31.0, g6 / 63.0, b5 / 31.0, 1.0);
}

vec3 Decode_Normal(float code)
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

vec4 Sprite_Data(float first, float k)
{
	float t = first + k;
	float row = floor((t + 0.5) * u_spriteData.z);
	float col = t - row * u_spriteData.y;
	return texture2DLod(s_spriteData, vec2((col + 0.5) * u_spriteData.z, (row + 0.5) * u_spriteData.w), 0.0);
}

// Where the baked maps of image pixel sloc lie on the material page: under the pixel itself for an 8-bit image, where the fourteenth texel says for
// a TC32 picture. Below 0 where there are none.
vec2 Map_Uv(float first, vec2 place, vec2 sloc, float is_tc)
{
	if (is_tc < 0.5) {
		return (place + sloc + 0.5) * u_spriteLut.w;
	}
	vec4 p13 = Sprite_Data(first, 13.0);
	float mh = floor((p13.y + 0.5) / 4096.0);
	vec2 q = floor(sloc) + p13.zw;
	if (q.x < 0.0 || q.y < 0.0 || q.x >= p13.y - mh * 4096.0 || q.y >= mh) {
		return vec2(-1.0, -1.0);
	}
	float my = floor((p13.x + 0.5) / 4096.0);
	return (vec2(p13.x - my * 4096.0, my) + q + 0.5) * u_spriteLut.w;
}

float Alpha_At(vec2 uv)
{
	float light_val = texture2DLod(s_lightRt, uv, 0.0).r;
	return clamp(floor(light_val * 127.0 + 0.5), 0.0, 255.0);
}

/*
 * Material pass (docs/gpu_material_maps.md section 4): u_spriteMat.x = 1 draws the records'
 * baked material texel (s_spriteMat, an RGBA8 page at the same places as the 8-bit atlas) into
 * the G-buffer instead of their colour; 0 everywhere else (the object view and the interface).
 * u_spriteMat.z = 1: a batch of GPU voxel vehicles lit per pixel by the light pass (gpusprite.cpp
 * Emit_Record, docs/gpu_lighting.md section 18). In the material pass they write material 5, tested
 * LEQUAL as their colour draw was: r = the voxel's normal code, g/b = its lift as the depth page
 * holds it. In the colour pass they leave the per-object gain off and write alpha u_spriteMat.w
 * (GpuLightLook::VOX_MARK).
 */
SAMPLER2D(s_spriteMat, 10);
uniform vec4 u_spriteMat;
/*
 * Infantry and SHP units with baked maps (docs/gpu_material_maps.md section 12): the per-object light's gain
 * is shaped by each pixel's baked normal and AO against the light's main direction, as the light pass does
 * for structures. u_spriteUnit[0] infantry, [1] SHP units: normal strength, AO strength, least and most
 * share of the gain; [2] x the wrap of N.L, y 1 when the page is bound (light frames in true colour).
 * u_spriteMat.y = 1 in the material pass: the decal sub-pass, which writes only smudge texels.
 * Building glow (docs/gpu_material_maps.md section 13): a structure record with parameter texel 6 z > 0 (its
 * building's level) holds its baked emissive pixels at the unlit art colour. u_spriteUnit[2].z the glow
 * strength (0 off), [2].w the scene darkness 0 .. 1 (night, storm); [3] x, y the cell darkness (share of
 * the unlit brightness lost) where the hold starts and is full, z the lift of a glowing pixel.
 * Lit window panes of TC32 pictures (gpumaterial.h GpuWindowLook), whose art shows the glass dark: [4] rgb the light in them, w the share of it a
 * pane of the faintest glow has; [5] x the share the darkest art keeps of it (the bars of a window), y the art's brightness that takes it whole,
 * z, w the art's brightness from which on and up to which a glowing texel is a lamp and no pane.
 */
uniform vec4 u_spriteUnit[6];

/*
 * Sun shading (gpumaterial.h SUN_*, docs/gpu_material_maps.md section 14): in light frames in true colour, an
 * opaque pixel with a baked texel (structure, object, infantry, SHP unit, smudge) is relit by the sun as a
 * ratio around 1: the soft-wrapped N.L of its baked normal against that of a texel facing the viewer, so the
 * sprite's average stays the art's and only its relief turns toward or away from the sun; plus soft contact
 * shading from the AO away from the silhouette rim. Voxel images keep their own key light (the same direction)
 * at u_spriteSun[1].w of its contrast. Zero strength (option off, interface, parity) changes nothing.
 *   [0] xyz the sun in the view frame (x right, y up the screen, z toward the viewer), w strength (0 off)
 *   [1] xyz the sun in ground axes (x right, y toward the viewer, z up), w the voxel key light's contrast kept
 *   [2] rgb the sun's colour (luma 1) on the ratio's change, w the wrap of N.L
 *   [3] x share of the baked tilt used, y bias, z the AO the ratio is 1 at, w the darkening kept on the rim
 *   [4] x, y least and most ratio, z, w the tilt (n.z) over which the AO term fades in
 *   [5] normal strength: structure, object, infantry, SHP unit   [6] AO strength, same order
 *   [7] x, y smudge normal and AO strength, z, w the tilt (n.z) over which the rim darkening returns
 *   [8] x a voxel's shade facing the viewer, y 1 when voxel images take the sun's contrast and colour, z night rim
 *       strength on structure outlines (0 by day), w its power on 1 - n.z
 */
uniform vec4 u_spriteSun[9];

float Sun_Wrap(float x)
{
	return clamp((x + u_spriteSun[2].w) / (1.0 + u_spriteSun[2].w), 0.0, 1.0);
}

// The baked texel mt of a TC32 picture's pixel sloc again, read between the pixels of the maps where the picture is drawn scale times finer than they
// are, so that a lamp's light runs over it smoothly. What a neighbour of another material, or none, would add is left out.
vec4 Map_Smooth(vec4 mt, float first, vec2 sloc, float scale)
{
	vec4 p13 = Sprite_Data(first, 13.0);
	float mh = floor((p13.y + 0.5) / 4096.0);
	vec2 size = vec2(p13.y - mh * 4096.0, mh);
	float my = floor((p13.x + 0.5) / 4096.0);
	vec2 place = vec2(p13.x - my * 4096.0, my);
	vec2 c = sloc + p13.zw + 0.5 / scale - 0.5;
	vec2 c0 = floor(c);
	vec2 f = c - c0;
	float id = floor(floor(mt.a * 255.0 + 0.5) / 32.0);
	vec4 sum = vec4(0.0, 0.0, 0.0, 0.0);
	float w = 0.0;
	for (int i = 0; i < 4; ++i) {
		float oy = floor(float(i) * 0.5 + 0.01);
		float ox = float(i) - 2.0 * oy;
		vec2 q = c0 + vec2(ox, oy);
		if (q.x >= 0.0 && q.y >= 0.0 && q.x < size.x && q.y < size.y) {
			vec4 b = floor(texture2DLod(s_spriteMat, (place + q + 0.5) * u_spriteLut.w, 0.0) * 255.0 + 0.5);
			float k = mix(1.0 - f.x, f.x, ox) * mix(1.0 - f.y, f.y, oy) * step(abs(floor(b.a / 32.0) - id), 0.5);
			float ao = floor(b.b / 16.0);
			sum += k * vec4(b.rg, ao, b.b - 16.0 * ao);
			w += k;
		}
	}
	if (w < 0.01) {
		return mt;
	}
	sum /= w;
	return vec4(sum.rg / 255.0, (floor(sum.z + 0.5) * 16.0 + floor(sum.w + 0.5)) / 255.0, mt.a);
}

// The sun's ratio on a pixel's colour from its baked texel (1 for no texel or a material without maps).
float Sun_Ratio(vec4 mt)
{
	vec4 b = floor(mt * 255.0 + 0.5);
	float id = floor(b.a / 32.0);
	float k = 0.0;
	float ka = 0.0;
	if (id > 1.5 && id < 2.5) {
		k = u_spriteSun[5].x;
		ka = u_spriteSun[6].x;
	} else if (id > 2.5 && id < 3.5) {
		k = u_spriteSun[5].z;
		ka = u_spriteSun[6].z;
	} else if (id > 3.5 && id < 4.5) {
		k = u_spriteSun[5].y;
		ka = u_spriteSun[6].y;
	} else if (id > 5.5 && id < 6.5) {
		k = u_spriteSun[5].w;
		ka = u_spriteSun[6].w;
	} else if (id > 6.5) {
		k = u_spriteSun[7].x;
		ka = u_spriteSun[7].y;
	} else {
		return 1.0;
	}
	vec2 nxy = (b.rg - 128.0) / 127.0;
	float nz = sqrt(clamp(1.0 - dot(nxy, nxy), 0.0, 1.0));
	float d = 0.0;
	if (id > 6.5) {
		// A smudge lies on the ground: its normal is in ground axes and flat faces straight up.
		d = Sun_Wrap(dot(vec3(nxy, nz), u_spriteSun[1].xyz)) - Sun_Wrap(u_spriteSun[1].z);
	} else {
		// Baked in screen space (x right, y up, z toward the viewer), the voxel view's own frame.
		vec2 t = nxy * u_spriteSun[3].x;
		vec3 n = vec3(t, sqrt(clamp(1.0 - dot(t, t), 0.0, 1.0)));
		d = Sun_Wrap(dot(n, u_spriteSun[0].xyz)) - Sun_Wrap(u_spriteSun[0].z) - u_spriteSun[3].y;
		if (d < 0.0) {
			// The baked dome tilts every outline texel: the rim turned away is darkened less, so no dark halo.
			d *= mix(u_spriteSun[3].w, 1.0, clamp((nz - u_spriteSun[7].z) / (u_spriteSun[7].w - u_spriteSun[7].z), 0.0, 1.0));
		}
	}
	float s = u_spriteSun[0].w;
	float r = clamp(1.0 + s * k * d, u_spriteSun[4].x, u_spriteSun[4].y);
	float ao = floor(b.b / 16.0) / 15.0;
	float ao_in = clamp((nz - u_spriteSun[4].z) / (u_spriteSun[4].w - u_spriteSun[4].z), 0.0, 1.0);
	return r * (1.0 + s * ka * (ao - u_spriteSun[3].z) * ao_in);
}

/*
 * GPU voxels, per-pixel depth (gpuvoxel.h GpuVoxel_Depth_Page, docs/gpu_voxels.md section 10): per
 * image pixel the lift of the voxel drawn there (how much nearer than its screen row's ground row
 * it stands), 16-bit fixed point (x 64 + 32768) in r (high) and g (low).
 *
 * Shared slot 11 (BGFX_CONFIG_MAX_TEXTURE_SAMPLERS = 16; slots 0..15 are all occupied with
 * tunnelroof.sh holding 13..15): VoxDepth, _AirView, and hidden-object overlay batches bind the
 * GPU voxel depth page; all other batches bind the 8192x8192 R8 GpuDepth atlas (or 1x1 zero dummy
 * fallback), read only by opaque non-voxel TC32 sprites for surface relief micro-normals.
 */
SAMPLER2D(s_voxDepth, 11);
#define s_spriteDepth s_voxDepth

// Point-sample 1x GpuDepth R8 atlas inside [0, dsz); returns 0 when outside crop or uncovered.
float Sprite_Depth_R(vec2 atlas_xy, vec2 dsz, vec2 q)
{
	if (q.x < 0.0 || q.y < 0.0 || q.x >= dsz.x || q.y >= dsz.y) {
		return 0.0;
	}
	return floor(texture2DLod(s_spriteDepth, (atlas_xy + q + 0.5) * (1.0 / 8192.0), 0.0).r * 255.0 + 0.5);
}

// Reconstruct a subtle, clamped view-space relief micro-normal (+x right, +y up, +z viewer)
// from 1x DEPM R8 row offsets (R = 128 + z_offset_rows, 0 = uncovered; DEPTH_PACK_SPEC.md).
// Rejects out-of-crop/uncovered neighbors and >3-row depth jumps so silhouette edges never spike.
bool Sprite_Depth_Normal(float first, vec2 sloc, out vec3 out_nrm)
{
	out_nrm = vec3(0.0, 0.0, 1.0);
	vec4 p15 = Sprite_Data(first, 15.0);
	if (p15.z < 0.5) {
		return false;
	}
	float dh = floor((p15.z + 0.5) / 4096.0);
	vec2 dsz = vec2(p15.z - dh * 4096.0, dh);
	float doy = floor((p15.w + 0.5) / 4096.0);
	vec2 doff = vec2(p15.w - doy * 4096.0, doy) - 2048.0;
	vec2 dq = floor(sloc) + doff;
	float rC = Sprite_Depth_R(p15.xy, dsz, dq);
	if (rC < 0.5) {
		return false;
	}
	float rL = Sprite_Depth_R(p15.xy, dsz, dq + vec2(-1.0,  0.0));
	float rR = Sprite_Depth_R(p15.xy, dsz, dq + vec2( 1.0,  0.0));
	float rU = Sprite_Depth_R(p15.xy, dsz, dq + vec2( 0.0, -1.0));
	float rD = Sprite_Depth_R(p15.xy, dsz, dq + vec2( 0.0,  1.0));

	bool okL = rL > 0.5 && abs(rL - rC) <= 3.5;
	bool okR = rR > 0.5 && abs(rR - rC) <= 3.5;
	bool okU = rU > 0.5 && abs(rU - rC) <= 3.5;
	bool okD = rD > 0.5 && abs(rD - rC) <= 3.5;

	float dzdx = 0.0;
	if (okL && okR) {
		dzdx = (rR - rL) * 0.5;
	} else if (okR) {
		dzdx = rR - rC;
	} else if (okL) {
		dzdx = rC - rL;
	}

	float dzdy = -0.25;
	if (okU && okD) {
		dzdy = (rD - rU) * 0.5;
	} else if (okD) {
		dzdy = rD - rC;
	} else if (okU) {
		dzdy = rC - rU;
	}

	// Exact 30-deg ortho conversion: n_x = (4/sqrt(3)) * dz/dx, n_y = -(4/sqrt(3)) * (dz/dy + 0.25), n_z = 1.
	// Soften xy tilt (0.45x) and clamp so 8-bit 1x row quantization yields smooth micro-relief without stepping.
	dzdx = clamp(dzdx, -1.5, 1.5);
	dzdy = clamp(dzdy, -1.5, 1.5);
	vec2 tilt = clamp(vec2(2.309401 * dzdx, -2.309401 * (dzdy + 0.25)) * 0.45, vec2(-0.70, -0.70), vec2(0.70, 0.70));
	out_nrm = normalize(vec3(tilt, 1.0));
	return true;
}

/*
 * Smooth vehicles (gpuvoxel.h GpuVoxel_Job_Hi, docs/gpu_voxels.md section 11): a GPU voxel record with
 * p0.w < 0 also has its image drawn u_spriteVoxHi.x times larger on s_voxHi (the voxel page's encoding),
 * at -(p0.w + 1) = x + 4096 y. Its colour is the mean of the drawn texels in the pixel's block, each
 * shaded as the 1x texel is; coverage, depth, normal and everything after the voxel shade stay the 1x
 * image's. u_spriteVoxHi: x scale (only 2 is read: the block is 2 x 2), y = 1 / page width, z = 1 / page height,
 * w = 1 in the depth draw of a per-pixel depth batch (gpusprite.cpp GpuSprite_Submit; docs/gpu_voxels.md section 10).
 */
SAMPLER2D(s_voxHi, 12);
uniform vec4 u_spriteVoxHi;

// The signed z-shape byte under image pixel local of a record whose z-shape lies at p5 (atlas place, size), origin p6.xy.
float ZShape_Byte(vec4 p5, vec4 p6, vec2 local)
{
	float lin = (p6.y + local.y) * p5.z + p6.x + local.x;
	float zs = 0.0;
	if (lin >= 0.0 && lin < p5.z * p5.w) {
		float zrow = floor((lin + 0.5) / p5.z);
		float zcol = lin - zrow * p5.z;
		float zbyte = floor(texture2DLod(s_spriteAtlas, (p5.xy + vec2(zcol, zrow) + 0.5) * u_spriteLut.w, 0.0).r * 255.0 + 0.5);
		zs = (zbyte > 127.5) ? (zbyte - 256.0) : zbyte;
	}
	return zs;
}

vec4 Vein_Ramp_Corners(float ramp)
{
	if (ramp < 4.5) {
		if (ramp < 1.5) return vec4(0.0, 1.0, 1.0, 0.0);
		if (ramp < 2.5) return vec4(0.0, 0.0, 1.0, 1.0);
		if (ramp < 3.5) return vec4(1.0, 0.0, 0.0, 1.0);
		return vec4(1.0, 1.0, 0.0, 0.0);
	}
	if (ramp < 8.5) {
		if (ramp < 5.5) return vec4(0.0, 0.0, 1.0, 0.0);
		if (ramp < 6.5) return vec4(0.0, 0.0, 0.0, 1.0);
		if (ramp < 7.5) return vec4(1.0, 0.0, 0.0, 0.0);
		return vec4(0.0, 1.0, 0.0, 0.0);
	}
	if (ramp < 12.5) {
		if (ramp < 9.5) return vec4(0.0, 1.0, 1.0, 1.0);
		if (ramp < 10.5) return vec4(1.0, 0.0, 1.0, 1.0);
		if (ramp < 11.5) return vec4(1.0, 1.0, 0.0, 1.0);
		return vec4(1.0, 1.0, 1.0, 0.0);
	}
	if (ramp < 16.5) {
		if (ramp < 13.5) return vec4(0.0, 1.0, 2.0, 1.0);
		if (ramp < 14.5) return vec4(1.0, 0.0, 1.0, 2.0);
		if (ramp < 15.5) return vec4(2.0, 1.0, 0.0, 1.0);
		return vec4(1.0, 2.0, 1.0, 0.0);
	}
	if (ramp < 17.5 || (ramp > 18.5 && ramp < 19.5)) {
		return vec4(0.0, 1.0, 0.0, 1.0);
	}
	return vec4(1.0, 0.0, 1.0, 0.0);
}

// The ramp field of a vein record: the ramp (0 none) plus 32 when its image is laid onto the slope (spritefx.cpp Pack_Vein, veinramp.h).
float Vein_Ramp_Field(float first)
{
	return floor((Sprite_Data(first, 8.0).z + 0.5) / 2048.0);
}

// How many levels the slope raises the ground seen at this image pixel of a vein on a sloped cell (ramps without SlopeZShapes).
// rf is the record's ramp field (Vein_Ramp_Field), read once by the caller.
// Exact closed-form quadratic matching fs_gputerrain.sc Lat_Ramp_Place + Lat_Ramp_Height.
float Vein_Ramp_H(float rf, float first, vec2 local)
{
	float ramp = rf - 32.0 * step(31.5, rf);
	if (ramp < 0.5) {
		return 0.0;
	}
	vec4 lc = Vein_Ramp_Corners(ramp);
	vec4 p6 = Sprite_Data(first, 6.0);
	float dx = local.x + 0.5 + p6.x;
	float tpy = local.y + 0.5 + p6.y - 1.0;
	float d = clamp(dx / 24.0, -1.0, 1.0);
	float ad = abs(d);
	float bx = lc.y - lc.x;
	float by = lc.w - lc.x;
	float k = lc.x - lc.y + lc.z - lc.w;
	float a = -3.0 * k;
	float b = 12.0 - 6.0 * (bx + by);
	float c = -(12.0 * lc.x + 6.0 * (bx - by) * d - 3.0 * k * d * d + tpy);
	float denom = b + sqrt(max(b * b - 4.0 * a * c, 0.0));
	float s = (denom > 1.0e-5) ? (-2.0 * c / denom) : ((c < 0.0) ? (2.0 - ad) : ad);
	float sm = clamp(s, ad, 2.0 - ad);
	vec2 uv = clamp(0.5 * vec2(sm + d, sm - d), vec2(0.0, 0.0), vec2(1.0, 1.0));
	return mix(mix(lc.x, lc.y, uv.x), mix(lc.w, lc.z, uv.x), uv.y);
}

// Per-pixel terrain-conforming slope depth bias for sloped ground veins (ramps without SlopeZShapes).
float Vein_Slope_Lift(float first, vec2 local)
{
	float rf = Vein_Ramp_Field(first);
	if (rf < 0.5) {
		return 0.0;
	}
	return 12.0 * Vein_Ramp_H(rf, first, local) + 1.0;
}

// A record's depth at one image pixel (z-buffer units): the CPU's per-row stepping, a constant
// less the signed z-shape byte, or a GPU voxel's own (its row's ground row less its lift). One
// function for the colour and the material pass and the hidden-object overlay, so all compute
// the very same value (the material pass tests against it). flat_key.x on: a ground apron
// pixel, at a bib's key (flat_key.y at image row 0, one less per row).
float Sprite_Depth(float first, vec2 local, vec4 p2, vec4 p3, vec4 p4, vec2 flat_key)
{
	if (flat_key.x > 0.5) {
		return flat_key.y - local.y;
	}
	float r = local.y - p4.y;
	float z = p3.x + p4.x * floor((p3.y + r * p3.z + 0.5) / p3.w);
	if (p2.z > 1.5) {
		vec4 p5v = Sprite_Data(first, 5.0);
		vec4 d = texture2DLod(s_voxDepth, (p5v.xy + local + 0.5) * p5v.w, 0.0);
		float lift = (floor(d.r * 255.0 + 0.5) * 256.0 + floor(d.g * 255.0 + 0.5) - 32768.0) / 64.0;
		float zv = floor(p5v.z - local.y - lift + 0.5);
		/*
		 * The depth draw of a per-pixel batch (u_spriteVoxHi.w) writes the voxel's own key. Its colour, material and
		 * overlay draws take the stepped key where that is nearer: every other record stands nearer than its true
		 * surface, so the true key would lose to a structure, wall or sandbag the vehicle stands in front of.
		 */
		z = (u_spriteVoxHi.w > 0.5) ? zv : min(z, zv);
	} else if (p2.z > 0.5) {
		z = p3.x - ZShape_Byte(Sprite_Data(first, 5.0), Sprite_Data(first, 6.0), local);
	} else if (p2.z < -0.5) {
		// A run drawn over a building's body (gpusprite.h GpuSprite_Set_Body_Front): never behind it where its image covers.
		vec4 p6f = Sprite_Data(first, 6.0);
		vec4 p11f = Sprite_Data(first, 11.0);
		float oy = floor((p11f.z + 0.5) / 2048.0);
		vec2 bl = local - vec2(p11f.z - oy * 2048.0 - 1024.0, oy - 1024.0);
		float bh = floor((p11f.w + 0.5) / 4096.0);
		if (bl.x >= 0.0 && bl.y >= 0.0 && bl.x < p11f.w - bh * 4096.0 && bl.y < bh
			&& texture2DLod(s_spriteAtlas, (p11f.xy + bl + 0.5) * u_spriteLut.w, 0.0).r > 0.5 / 255.0) {
			z = min(z, p6f.w - ZShape_Byte(Sprite_Data(first, 5.0), p6f, bl));
		}
	} else {
		float fxk_d = floor(p2.w * 0.25 + 0.001);
		if (fxk_d > 2.5 && fxk_d < 3.5) {
			z -= Vein_Slope_Lift(first, local);
		}
	}
	return z;
}

float Hidden_Depth(float first, vec2 l, vec4 p2, vec4 p3, vec4 p4)
{
	float hz = p3.x + p4.x * floor((p3.y + (l.y - p4.y) * p3.z + 0.5) / p3.w);
	if (p2.z > 1.5) {
		hz = Sprite_Depth(first, l, p2, p3, p4, vec2(0.0, 0.0));	// A GPU voxel's per-pixel depth, as the world pass wrote it.
	} else if (p2.z > 0.5) {
		vec4 hp5 = Sprite_Data(first, 5.0);
		vec4 hp6 = Sprite_Data(first, 6.0);
		float hlin = (hp6.y + l.y) * hp5.z + hp6.x + l.x;
		float hzs = 0.0;
		if (hlin >= 0.0 && hlin < hp5.z * hp5.w) {
			float hzrow = floor((hlin + 0.5) / hp5.z);
			float hzcol = hlin - hzrow * hp5.z;
			float hzbyte = floor(texture2DLod(s_spriteAtlas, (hp5.xy + vec2(hzcol, hzrow) + 0.5) * u_spriteLut.w, 0.0).r * 255.0 + 0.5);
			hzs = (hzbyte > 127.5) ? (hzbyte - 256.0) : hzbyte;
		}
		hz = p3.x - hzs;
	}
	return hz;
}

/*
 * Visceroid (effect kind 9; phase p8.x rad, size p8.y 0 small / 1 large): the body is liquid Tiberium goo. Colour and
 * alpha only, the image never moves. A wet sheen: the sun's specular on the pixel's normal (the SHP unit's baked normal
 * when its page is bound, else a dome fitted to the image), a glisten band that slides slowly over the body, a faint
 * Fresnel sky sheen and a slow thick ripple in the brightness; a faint Tiberium-green glow that pulses and grows at
 * night; bubbles that swell and pop now and then; and the rim a little translucent. The sun is u_spriteSun[0].xyz
 * (the engine's voxel light in the view frame) while sun shading is on, else a fixed up-left light.
 */
vec3 Fx_Goo_Colour(vec3 color, vec2 local, vec2 isz, vec4 p8, vec2 tex_uv, float shp, inout float alpha)
{
	float t = u_spriteFx[0].x / 15.0;
	float night = u_spriteFx[1].z;
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	float big = p8.y;
	vec2 c = isz * 0.5;
	vec2 dd = (local + 0.5 - c) / max(c, vec2(1.0, 1.0));
	vec2 nxy = vec2(dd.x, -dd.y) * 0.75;
	if (shp > 0.5 && u_spriteUnit[2].y > 0.5) {
		vec4 mu = texture2DLod(s_spriteMat, tex_uv, 0.0);
		float uid = floor(floor(mu.a * 255.0 + 0.5) / 32.0);
		if (uid > 5.5 && uid < 6.5) {
			nxy = (floor(mu.rg * 255.0 + 0.5) - 128.0) / 127.0 * 0.6;
		}
	}
	vec3 n = vec3(nxy, sqrt(max(1.0 - dot(nxy, nxy), 0.0)));
	vec3 ldir = (u_spriteSun[0].w > 0.0) ? normalize(u_spriteSun[0].xyz) : normalize(vec3(-0.45, 0.55, 0.70));
	float nh = max(dot(n, normalize(ldir + vec3(0.0, 0.0, 1.0))), 0.0);

	float slow = 1.0 / (1.0 + 0.5 * big);
	float band = pow(0.5 + 0.5 * sin(dot(local, vec2(0.17, 0.29)) * slow - t * 0.55 + p8.x), 5.0);
	float spec = pow(nh, 40.0) * (0.55 + 0.9 * band) * (0.25 + 0.75 * smoothstep(0.1, 0.6, lum));
	float fres = pow(1.0 - n.z, 2.0);
	float rip = 0.5 + 0.5 * sin(dot(local, vec2(0.23, 0.14)) * slow - t * 0.9 + p8.x * 2.0)
		+ 0.5 * (0.5 + 0.5 * sin(dot(local, vec2(-0.09, 0.21)) * slow + t * 0.6 + p8.x));
	vec3 c3 = color * (1.0 + 0.10 * (rip * 0.5 - 0.5));
	c3 += vec3(1.0, 0.98, 0.88) * (spec * 0.42) + vec3(0.55, 0.78, 0.90) * (fres * 0.06 * (0.4 + lum));

	float pulse = 0.5 + 0.5 * sin(t * 0.8 + p8.x);
	float gm = 0.35 + 0.65 * smoothstep(0.02, 0.18, color.g - max(color.r, color.b));
	c3 += vec3(0.22, 0.95, 0.35) * (gm * (0.05 + 0.04 * pulse) * (1.0 + 1.6 * night) * (0.3 + lum));

	// Bubbles: 9 px cells; a cell shows a bubble in some of its cycles (4 to 9 s), which swells, pops as a bright ring that spreads and fades.
	vec2 bc = (local + vec2(p8.x * 9.0, p8.x * 5.0)) / 9.0;
	vec2 cid = floor(bc);
	vec2 fc = fract(bc);
	float period = 4.0 + 5.0 * Fx_Hash(cid + vec2(9.1, 2.3));
	float cyc = t / period + Fx_Hash(cid + vec2(3.7, 8.2)) * 7.0;
	float cn = floor(cyc);
	float f = cyc - cn;
	float show = step(0.72, Fx_Hash(cid + vec2(cn * 1.7, 5.0)));
	vec2 off = vec2(Fx_Hash(cid + vec2(cn, 11.0)), Fx_Hash(cid + vec2(cn, 17.0))) * 0.2 + 0.4;
	float rmax = (0.9 + 1.2 * Fx_Hash(cid + vec2(cn, 23.0))) / 9.0;
	float popping = smoothstep(0.80, 0.84, f);
	float rb = rmax * mix(0.15 + 0.85 * smoothstep(0.0, 0.8, f), 1.25, popping);
	vec2 dv = fc - off;
	float db = length(dv);
	float alive = smoothstep(0.0, 0.08, f) * (1.0 - smoothstep(0.86, 1.0, f));
	float flash = popping * (1.0 - smoothstep(0.84, 0.95, f));
	float ring = exp(-pow((db - rb) / 0.06, 2.0));
	float fillb = 1.0 - smoothstep(rb - 0.04, rb, db);
	vec2 sd = rb * 0.5 * normalize(vec2(ldir.x, -ldir.y) + vec2(0.001, 0.001));
	float spot = exp(-dot(dv - sd, dv - sd) / (rb * rb * 0.08 + 0.0004));
	float bub = show * alive * (ring * (0.45 + 1.1 * flash * (1.0 - 0.6 * p8.z)) + fillb * 0.14 + spot * 0.9 * (1.0 - popping));
	c3 += vec3(0.85, 1.0, 0.78) * (bub * 0.35 * (0.4 + lum));

	alpha *= 1.0 - 0.20 * (1.0 - smoothstep(0.35, 0.75, n.z));
	return clamp(c3, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

// "precise": see water_common.sh Wc_Hash. Without it the noise can jump along the edge of a square of its grid.
float Dmg_Hash(vec2 p)
{
	precise vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	precise float h = fract((p3.x + p3.y) * p3.z);
	return h;
}

float Dmg_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	vec2 u = f * f * (3.0 - 2.0 * f);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	return mix(mix(Dmg_Hash(i), Dmg_Hash(ib), u.x), mix(Dmg_Hash(ic), Dmg_Hash(id), u.x), u.y);
}

/*
 * Structure damage look (modes 2 to 6 of Damage_Colour: concrete, wood, rock, bridge deck, steel; damagelook.h).
 * cv 0 .. 1.4 is the stage's damage; metal 0 .. 1 is the pixel's baked spec (shiny metal against matte stone and
 * wood); cue encodes sag (1..1.49), broken embers (2..4.935), and persistent blast scorch; t is the render clock
 * in seconds. The pattern lives in world-anchored g so adjacent bridge cells flow continuously across spans.
 */
vec3 Damage_Structure(vec3 color, float keep, vec2 g, vec2 q, float cv, float mode, float metal, float cue, vec4 span, float t)
{
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	float wood = step(2.5, mode) * (1.0 - step(3.5, mode));
	float rock = step(3.5, mode) * (1.0 - step(4.5, mode));
	float deck = step(4.5, mode) * (1.0 - step(5.5, mode));
	float steel = step(5.5, mode);
	float is_sag = step(0.99, cue) * (1.0 - step(1.5, cue));
	float is_leg_broken = step(1.99, cue) * (1.0 - step(2.5, cue));
	float is_sc_broken = step(2.99, cue) * (1.0 - step(5.0, cue));
	float is_broken = max(is_leg_broken, is_sc_broken);
	float scorch = 0.0;
	float efade = 0.0;
	if (is_sc_broken > 0.5) {
		float enc = cue - 3.0;
		float sq = clamp(floor(enc * 8.0 + 0.01), 1.0, 15.0);
		scorch = sq / 15.0;
		efade = clamp(1.0 - (enc - sq * 0.125) / 0.060, 0.0, 1.0);
	} else if (is_sag > 0.5) {
		scorch = clamp((cue - 1.0) / 0.49, 0.0, 1.0);
	} else if (is_leg_broken > 0.5) {
		efade = clamp(1.0 - (cue - 2.0) / 0.49, 0.0, 1.0);
	} else {
		scorch = clamp(cue / 0.49, 0.0, 1.0);
	}
	// Smooth along-span bridge damage/scorch interpolation across cell boundaries (eliminates diamond tile seams).
	if (span.y < -0.5) {
		float ax_id = floor(-span.y + 0.5);
		vec2 ak = vec2(1.0 / 48.0, 1.0 / 24.0);
		if (ax_id > 3.5) {
			ak = vec2(0.0, 1.0 / 24.0);
		} else if (ax_id > 2.5) {
			ak = vec2(1.0 / 48.0, 0.0);
		} else if (ax_id > 1.5) {
			ak = vec2(-1.0 / 48.0, 1.0 / 24.0);
		}
		float s_pos = dot(q, ak) - span.x;
		float cv_pack = floor(span.z + 0.5);
		float cv_hi = floor(cv_pack / 1024.0);
		float prev_cv = ((cv_pack - cv_hi * 1024.0) / 1023.0) * 1.4;
		float next_cv = (cv_hi / 1023.0) * 1.4;
		float sc_pack = floor(span.w + 0.5);
		float sc_hi = floor(sc_pack / 1024.0);
		float prev_sc = (sc_pack - sc_hi * 1024.0) / 1023.0;
		float next_sc = sc_hi / 1023.0;
		if (s_pos >= 0.0) {
			float f = clamp(s_pos, 0.0, 1.0);
			cv = mix(cv, next_cv, f);
			scorch = mix(scorch, next_sc, f);
		} else {
			float f = clamp(-s_pos, 0.0, 1.0);
			cv = mix(cv, prev_cv, f);
			scorch = mix(scorch, prev_sc, f);
		}
		if (cv <= 0.001 && scorch <= 0.001) {
			keep = 0.0;
		}
	}
	vec2 g_iso = vec2(0.5 * g.x + g.y, g.y - 0.5 * g.x);
	float is_bridge_span = step(0.5, deck) + step(0.5, step(span.y, -0.5));
	float n1 = 0.68 * Dmg_Noise(g / 20.0) + 0.32 * Dmg_Noise(g / 9.0 + vec2(4.1, 7.7));
	float grime = smoothstep(1.0 - 0.48 * cv, 1.18 - 0.48 * cv, n1);
	float dark = (deck > 0.5) ? 0.28 : ((is_bridge_span > 0.5) ? (0.28 + 0.06 * wood) : (0.18 + 0.04 * wood));
	color *= 1.0 - dark * (0.25 * min(cv, 1.0) + 0.75 * grime) * keep;
	vec2 gs = g + vec2(Dmg_Noise(g / 15.0 + vec2(3.1, 8.7)) - 0.5, Dmg_Noise(g / 13.5 + vec2(14.2, 2.9)) - 0.5) * 5.0;
	float soot_pat = 0.62 * Dmg_Noise(gs / 24.0 + vec2(12.3, 6.7)) + 0.28 * Dmg_Noise(gs / 9.5 + vec2(31.7, 9.1)) + 0.10 * Dmg_Noise(g / 4.8 + vec2(5.4, 19.3));
	float soot = smoothstep(0.68 - 0.42 * scorch, 1.08 - 0.42 * scorch, soot_pat) * smoothstep(0.02, 0.24, scorch);
	float crack = 0.0;
	float chip = 0.0;
	if (deck > 0.5) {
		vec2 gw = g + (Dmg_Noise(g / 11.0 + vec2(6.0, 2.0)) - 0.5) * 4.5;
		float region = smoothstep(1.0 - 0.62 * max(cv, scorch * 0.55), 1.1 - 0.62 * max(cv, scorch * 0.55), Dmg_Noise(g / 18.0 + vec2(13.0, 5.0)));
		float ridge1 = 1.0 - abs(2.0 * Dmg_Noise(gw / 8.0 + vec2(51.0, 17.0)) - 1.0);
		float ridge2 = 1.0 - abs(2.0 * Dmg_Noise(gw / 3.4 + vec2(5.0, 29.0)) - 1.0);
		float web_r = 1.0 - abs(2.0 * Dmg_Noise(g_iso / 4.8 + vec2(19.0, 41.0)) - 1.0);
		crack = smoothstep(0.90, 0.97, ridge1) * region + smoothstep(0.93, 0.985, max(ridge2, web_r)) * region * smoothstep(0.25, 0.55, max(cv, scorch * 0.5));
		color *= 1.0 - 0.72 * min(crack, 1.0) * keep;
		float spall_n = Dmg_Noise(g / 3.8 + vec2(31.0, 2.0)) * (0.58 + 0.42 * Dmg_Noise(g / 10.5 + vec2(2.0, 71.0)));
		chip = smoothstep(0.96 - 0.30 * max(cv - 0.18, 0.0), 1.02 - 0.30 * max(cv - 0.18, 0.0), spall_n) * step(0.18, cv);
		vec3 aggr = vec3(0.27, 0.26, 0.25) * (0.65 + 0.75 * lum) + 0.03;
		color = mix(color, aggr, chip * 0.70 * keep);
		vec2 rb_f = abs(fract(g_iso / 5.5) - 0.5);
		float bar_x = 1.0 - smoothstep(0.06, 0.16, rb_f.x);
		float bar_y = 1.0 - smoothstep(0.06, 0.16, rb_f.y);
		float rust_n = Dmg_Noise(g / 2.5 + vec2(17.0, 43.0));
		vec3 rebar_c = mix(vec3(0.28, 0.14, 0.09), vec3(0.14, 0.14, 0.16), step(0.45, rust_n)) * (0.55 + 0.85 * lum);
		color = mix(color, rebar_c, chip * max(bar_x, bar_y) * smoothstep(0.32, 0.72, cv) * 0.88 * keep);
		color = mix(color, vec3(0.14, 0.13, 0.125) * (0.48 + 0.62 * lum), soot * 0.46 * keep);
	} else if (steel > 0.5) {
		// Clean architectural steel wear: localized charcoal blast scorch, restrained hairline fractures,
		// subtle cool scraped-metal edge sheen, and faint internal embers at critical health without
		// obscuring the building's silhouette or house color.
		float region = smoothstep(1.0 - 0.44 * max(cv, scorch * 0.65), 1.15 - 0.44 * max(cv, scorch * 0.65), Dmg_Noise(g / 24.0 + vec2(13.0, 5.0)));
		float scorch_n = 0.65 * Dmg_Noise(gs / 15.0 + vec2(7.3, 1.9)) + 0.35 * Dmg_Noise(gs / 7.5 + vec2(21.1, 9.4));
		float char_patch = smoothstep(0.92 - 0.34 * max(cv, scorch * 0.85), 1.08 - 0.34 * max(cv, scorch * 0.85), scorch_n) * region;
		float ridge = 1.0 - abs(2.0 * Dmg_Noise(g / 11.0 + vec2(51.0, 17.0)) - 1.0);
		crack = smoothstep(0.94, 0.99, ridge) * region * smoothstep(0.28, 0.78, cv);
		color *= 1.0 - (0.38 * crack + 0.30 * char_patch) * keep;
		vec3 char_tint = vec3(0.16, 0.155, 0.165) * (0.55 + 0.75 * lum);
		color = mix(color, char_tint, max(char_patch * 0.34, soot * 0.42) * keep);
		float scuff_n = Dmg_Noise(g / 7.0 + vec2(29.0, 11.0)) * (0.60 + 0.40 * Dmg_Noise(g / 16.0 + vec2(3.0, 19.0)));
		float scuff = smoothstep(0.90 - 0.16 * max(cv - 0.35, 0.0), 1.02 - 0.16 * max(cv - 0.35, 0.0), scuff_n) * step(0.35, cv);
		vec3 bare_steel = vec3(lum, lum, lum) * vec3(0.76, 0.80, 0.86) + 0.03;
		color = mix(color, bare_steel, scuff * (0.24 + 0.18 * metal) * keep);
		float hot_seam = crack * smoothstep(0.68, 1.05, cv) * (0.65 + 0.35 * sin(t * 2.6 + g.x * 0.08 + g.y * 0.06));
		color += vec3(0.92, 0.34, 0.08) * (hot_seam * 0.32 * keep);
		chip = scuff;
	} else if (wood > 0.5) {
		// Restrained timber weathering & localized scorch so wooden structures stay crisp and legible.
		vec2 w_warp = vec2(
			Dmg_Noise(g / 14.0 + vec2(4.0, 9.0)) - 0.5,
			Dmg_Noise(g / 12.0 + vec2(17.0, 3.0)) - 0.5
		) * 4.0;
		vec2 g_w = g_iso + w_warp;
		float wdir = smoothstep(0.35, 0.65, Dmg_Noise(g_w / 26.0 + vec2(4.0, 9.0)));
		// The planks run one way or the other, and where that changes the two patterns blend. Never the two places: they are world
		// positions far apart, so a place between them would cross the whole noise from one pixel to the next and speckle the deck.
		vec2 g_along = g_w * vec2(0.45, 1.0);
		vec2 g_cross = vec2(g_w.y, g_w.x) * vec2(0.45, 1.0);
		float region = smoothstep(1.0 - 0.46 * max(cv, scorch * 0.5), 1.14 - 0.46 * max(cv, scorch * 0.5), Dmg_Noise(g / 20.0 + vec2(13.0, 5.0)));
		float split_along = 1.0 - abs(2.0 * Dmg_Noise(g_along / 5.2 + vec2(51.0, 17.0)) - 1.0);
		float split_cross = 1.0 - abs(2.0 * Dmg_Noise(g_cross / 5.2 + vec2(51.0, 17.0)) - 1.0);
		float split_r = mix(split_along, split_cross, wdir);
		crack = smoothstep(0.93, 0.985, split_r) * region * smoothstep(0.20, 0.65, cv);
		color *= 1.0 - 0.42 * min(crack, 1.0) * keep;
		float spl_n = mix(Dmg_Noise(g_along / 5.0 + vec2(31.0, 2.0)), Dmg_Noise(g_cross / 5.0 + vec2(31.0, 2.0)), wdir) * (0.65 + 0.35 * Dmg_Noise(g / 12.0 + vec2(11.0, 19.0)));
		chip = smoothstep(0.90 - 0.18 * max(cv - 0.25, 0.0), 1.00 - 0.18 * max(cv - 0.25, 0.0), spl_n) * step(0.25, cv);
		vec3 raw_splinter = vec3(lum, lum, lum) * vec3(1.10, 0.90, 0.68);
		color = mix(color, raw_splinter, chip * 0.26 * (1.0 - 0.7 * scorch) * keep);
		float char_n = mix(Dmg_Noise(g_along / 7.0 + vec2(9.0, 3.0)), Dmg_Noise(g_cross / 7.0 + vec2(9.0, 3.0)), wdir);
		float char_edge = smoothstep(0.84 - 0.36 * max(cv * 0.55, scorch), 1.06 - 0.36 * max(cv * 0.55, scorch), char_n + 0.30 * soot_pat);
		vec3 char_col = mix(vec3(0.22, 0.14, 0.09), vec3(0.09, 0.075, 0.065), smoothstep(0.25, 0.80, max(scorch, char_edge))) * (0.50 + 0.70 * lum);
		color = mix(color, char_col, max(char_edge * 0.34, soot * 0.48) * keep);
	} else {
		float region = smoothstep(1.0 - 0.48 * cv, 1.14 - 0.48 * cv, Dmg_Noise(g / 22.0 + vec2(13.0, 5.0)));
		float ridge = 1.0 - abs(2.0 * Dmg_Noise(g / 9.5 + vec2(51.0, 17.0)) - 1.0);
		float ridge2 = 1.0 - abs(2.0 * Dmg_Noise(g / 4.8 + vec2(5.0, 29.0)) - 1.0);
		crack = smoothstep(0.94, 0.985, ridge) * region + smoothstep(0.96, 0.992, ridge2) * region * step(0.55, cv);
		color *= 1.0 - (0.44 - 0.10 * rock) * min(crack, 1.0) * keep;
		float chip_n = Dmg_Noise(g / 5.5 + vec2(31.0, 2.0)) * (0.6 + 0.4 * Dmg_Noise(g / 13.0 + vec2(2.0, 71.0)));
		chip = smoothstep(1.0 - 0.16 * (cv - 0.30), 1.06 - 0.16 * (cv - 0.30), chip_n) * step(0.30, cv);
		vec3 bare = vec3(lum, lum, lum) * mix(vec3(0.82, 0.79, 0.74), vec3(0.72, 0.76, 0.82), metal) + 0.03;
		color = mix(color, bare, chip * (0.28 + 0.18 * metal) * keep);
	}
	if (is_sag > 0.5) {
		float dip = 0.5 + 0.5 * sin(t * 2.4 + g.x * 0.02 + g.y * 0.01);
		float sag = 0.5 + 0.5 * sin(g.x * 0.015 - g.y * 0.03);
		color *= 1.0 - 0.07 - 0.05 * dip * sag;
	}
	if (is_broken > 0.5 && efade > 0.001) {
		vec2 ec = floor(g / 2.0);
		float ember = step(0.93, Dmg_Hash(ec)) * (0.5 + 0.5 * sin(t * 3.0 + Dmg_Hash(ec + vec2(3.0, 9.0)) * 6.2832));
		color += vec3(1.0, 0.42, 0.10) * (ember * 0.45 * (0.4 + crack + chip) * efade);
	}
	return color;
}

/*
 * A burning tree (mode 7; shaderfx.cpp Tree_Burn_Look, treeburn.h). q: view pixels from the point the fire was lit;
 * p10.x the burn front's distance from it, p10.y the fire's level (0 once out), p10.z the tree's reach; p9.x - 1 the
 * glow left in the char after the fire. The sprite pass draws warm preheat light ahead of the front, crackling
 * combustion fissures along it, and multi-scale charcoal/ash/embers behind it; the expanded non-depth pass advects
 * exterior and rim flames off the actively burning foliage silhouette.
 */
void Burn_Tree_Front(vec2 q, float seed, vec4 p10, out float behind, out float alive, out float reach)
{
	reach = max(p10.z, 1.0);
	vec2 g = q + vec2(seed * 173.0, seed * 91.0);
	float dy = (q.y < 0.0) ? q.y * 0.55 : q.y;
	float d = length(vec2(q.x, dy)) + (Dmg_Noise(g / 6.0) - 0.5) * min(10.0, 0.35 * reach);
	behind = p10.x - d;
	float u = clamp(d / reach, 0.0, 1.0);
	alive = clamp((p10.y - (1.0 - u) * 0.85) / 0.15, 0.0, 1.0);
}

float Burn_Tree_Cover(vec2 sp, vec2 place, vec2 isz, float is_tc, float is_vtc, float fxk, vec4 p8, vec2 st, float t)
{
	if (fxk > 0.5 && fxk < 1.5 && sp.y >= 0.0 && sp.y < isz.y) {
		float way = floor(p8.y / 128.0);
		if (way > 0.5) {
			sp = Fx_Plant_Alive(sp + 0.5, isz, st, way, p8.z, (p8.y - 128.0 * way) / 6.2831853, t) - 0.5;
		} else {
			sp -= Fx_Foliage_Shift(sp, isz, p8.x, p8.y, p8.z, st, t, is_tc > 1.5).xy;
		}
	}
	return Hidden_Cover(is_tc > 1.5 ? sp : floor(sp), isz, place, is_tc, is_vtc);
}

vec4 Burn_Tree_Flames(vec2 sp_local, vec2 fdpx, vec2 place, vec2 isz, float is_tc, float is_vtc, float fxk, vec4 p8, vec2 st, vec4 p9, vec4 p10, float t)
{
	float fire_lv = clamp(p10.y, 0.0, 1.0);
	if (fire_lv <= 0.01) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}
	float seed = p9.y - floor(p9.y);
	float wind_x = clamp(u_spriteFx[0].y, -1.0, 1.0);
	vec2 q_here = fdpx - p9.zw;
	vec2 p_flow = q_here + vec2(seed * 137.0, seed * 73.0);
	float rise_h = clamp(0.55 * isz.y, 14.0, 28.0);
	float neck_x = clamp((isz.x * 0.5 - sp_local.x) * 0.16, -3.0, 3.0);

	float cov_here = Burn_Tree_Cover(sp_local, place, isz, is_tc, is_vtc, fxk, p8, st, t);
	float cov_rim = cov_here * (1.0 - Burn_Tree_Cover(sp_local + vec2(wind_x * 1.5, -3.0), place, isz, is_tc, is_vtc, fxk, p8, st, t));

	float sum_f = 0.0;
	float peak_f = 0.0;
	for (int i = 0; i < 7; ++i) {
		float u = float(i) / 6.0;
		float h_u = mix(u, u * u, 0.45);
		float wob = (Dmg_Noise(p_flow * 0.11 + vec2(0.0, t * 2.2 + h_u * 1.5)) - 0.5) * (5.5 * h_u + 1.0);
		vec2 off = vec2(-wind_x * 9.5 * pow(abs(h_u), 1.25) + neck_x * h_u + wob, h_u * rise_h);
		// Two places a leaf apart, so that no flame is the picture of a single leaf.
		float c = 0.5 * (Burn_Tree_Cover(sp_local + off - vec2(1.4, 0.0), place, isz, is_tc, is_vtc, fxk, p8, st, t)
			+ Burn_Tree_Cover(sp_local + off + vec2(1.4, 1.0), place, isz, is_tc, is_vtc, fxk, p8, st, t));
		if (c > 0.25) {
			float sb, sa, sreach;
			Burn_Tree_Front(q_here + off, seed, p10, sb, sa, sreach);
			float fband = smoothstep(-2.0, 2.2, sb) * (0.45 + 0.55 * exp(-max(sb - 2.5, 0.0) / max(8.0, 0.40 * sreach)));
			float sf = c * fband * sa * (1.0 - 0.78 * h_u);
			sum_f += sf;
			peak_f = max(peak_f, sf);
		}
	}
	float fuel = mix(peak_f, (sum_f / 7.0) * 1.40, 0.40);
	if (fuel <= 0.01) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}

	vec2 uv_warp = vec2(
		Dmg_Noise(p_flow * 0.11 + vec2(3.1, t * 2.8)) - 0.5,
		Dmg_Noise(p_flow * 0.09 + vec2(9.7, t * 3.5)) - 0.5
	) * vec2(4.8, 6.2);
	vec2 fp = p_flow + uv_warp + vec2(-wind_x * (max(-sp_local.y, 0.0) * 0.30), t * 30.0);
	vec2 fr = vec2(fp.x * 0.91 - fp.y * 0.41, fp.x * 0.41 + fp.y * 0.91);
	float n1 = Dmg_Noise(vec2(fp.x * 0.19, fp.y * 0.085));
	// Plain noise: folded into ridges it drew a net of thin lines over the crown.
	float n2 = Dmg_Noise(vec2(fr.x * 0.24, fr.y * 0.09) + vec2(17.3, t * 1.9));
	float n3 = Dmg_Noise(vec2(fp.x * 0.52, fp.y * 0.22) + vec2(5.2, t * 4.4));
	float lick = clamp((0.50 * n1 + 0.38 * n2 + 0.12 * n3 - 0.5) * 1.35 + 0.54, 0.0, 1.0);

	float shape = fuel * (0.28 + 1.24 * lick) + 0.14 * (lick - 0.42) * smoothstep(0.06, 0.26, fuel);
	float flame = smoothstep(0.32, 0.74, shape);
	float filament = smoothstep(0.35, 0.90, lick);
	float interior_att = (cov_here > 0.5) ? mix(0.08 + 0.44 * filament, 0.24 + 0.64 * filament, cov_rim) : 1.0;
	float alpha = clamp(flame * fire_lv * interior_att * 0.92, 0.0, 0.92);
	if (alpha < 1.0 / 255.0) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}

	float heat = clamp(flame * (0.38 + 0.65 * fuel) * (0.55 + 0.45 * n2), 0.0, 1.0);
	vec3 deep_red = vec3(0.55, 0.06, 0.01);
	vec3 mid_orange = vec3(0.98, 0.28, 0.025);
	vec3 bright_amber = vec3(1.0, 0.54, 0.07);
	vec3 hot_gold = vec3(1.0, 0.86, 0.24);
	vec3 flame_col = mix(deep_red, mid_orange, smoothstep(0.05, 0.38, heat));
	flame_col = mix(flame_col, bright_amber, smoothstep(0.38, 0.74, heat));
	flame_col = mix(flame_col, hot_gold, smoothstep(0.76, 0.98, heat));
	return vec4(flame_col * alpha, alpha);
}

vec3 Burn_Tree(vec3 color, vec2 q, float seed, vec4 p9, vec4 p10, float t)
{
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	vec2 g = q + vec2(seed * 173.0, seed * 91.0);
	float behind, alive, reach;
	Burn_Tree_Front(q, seed, p10, behind, alive, reach);
	float fire_lv = clamp(p10.y, 0.0, 1.0);

	// Warm flickering bounce light illuminating unburnt foliage right ahead of the advancing front.
	float ahead = smoothstep(-8.5, -0.5, behind) * (1.0 - smoothstep(-0.5, 2.2, behind));
	float flick = 0.70 + 0.30 * sin(t * 8.5 + seed * 19.0 + Dmg_Noise(g * 0.22 - vec2(0.0, t * 2.5)) * 6.2832);
	float preheat = ahead * fire_lv * flick;
	color += color * vec3(1.15, 0.28, 0.03) * (preheat * (0.40 + 0.80 * lum) * 0.78);
	color += vec3(0.32, 0.06, 0.005) * (preheat * (0.20 + 0.45 * lum));

	// Deep charcoal behind the front keeps trunk/foliage relief dark so incandescent flames pop.
	float burnt = smoothstep(-1.5, 2.2, behind) * (0.60 + 0.40 * smoothstep(0.0, max(5.5, 0.24 * reach), behind));
	float cn = Dmg_Noise(g / 3.0 + vec2(7.0, 3.0));
	float bark = Dmg_Noise(g / 1.8 + vec2(19.0, 11.0));
	vec3 coal = vec3(0.065, 0.052, 0.044) * (0.45 + 0.95 * lum) * (0.85 + 0.30 * bark);
	vec3 ash = vec3(0.28, 0.26, 0.24) * (0.50 + 0.70 * lum);
	color = mix(color, mix(coal, ash, smoothstep(0.70, 0.93, cn) * 0.52), burnt * 0.91);

	// Crackling combustion fissures along the front and multi-scale embers in hot char.
	float crack1 = 1.0 - abs(2.0 * Dmg_Noise(g / 3.4 + vec2(4.3, 8.7)) - 1.0);
	float crack2 = 1.0 - abs(2.0 * Dmg_Noise(g / 1.8 + vec2(11.1, 2.3)) - 1.0);
	float crack = mix(crack1, crack2, 0.45);
	float level = smoothstep(0.0, max(6.0, 0.25 * reach), behind + 1.0) * alive;
	float front_ring = smoothstep(-1.8, 0.8, behind) * (1.0 - smoothstep(1.0, max(6.0, 0.26 * reach), behind));
	float fissure = smoothstep(0.58, 0.92, crack) * front_ring * fire_lv * alive * (0.70 + 0.30 * flick);
	vec3 front_col = mix(vec3(0.95, 0.20, 0.02), vec3(1.0, 0.60, 0.12), smoothstep(0.74, 0.97, crack) * flick);
	color += front_col * (fissure * 0.30);	// Glowing seams in the bark, not a net over the leaves.

	float glow = burnt * max(max(p9.x - 1.0, 0.0), max((1.0 - alive) * step(0.001, p10.y), 0.75 * level));
	float vein_breath = 0.55 + 0.45 * sin(t * 1.4 + Dmg_Noise(g / 5.0) * 6.2832);
	float ember_vein = smoothstep(0.82, 0.96, crack) * vein_breath * 0.42;
	vec2 drift = vec2(g.x * 0.56, g.y * 0.23 + t * 2.4);
	drift.x += (Dmg_Noise(drift * 0.54 + vec2(2.4, t * 0.65)) - 0.5) * 1.8;
	float h = Dmg_Noise(drift) * 0.72 + Dmg_Noise(drift * 2.17 + vec2(8.1, t)) * 0.28;
	float tongue = smoothstep(0.46, 0.83, h) * front_ring * fire_lv * alive;
	float ember = smoothstep(0.64, 0.89, h) * (0.6 + 0.4 * flick);
	vec3 ec_col = mix(vec3(0.90, 0.16, 0.02), vec3(1.0, 0.72, 0.18), smoothstep(0.62, 0.91, h));
	color += ec_col * tongue;
	color += ec_col * ((ember * 0.78 + ember_vein) * glow);
	return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

/*
 * Damage look (gpusprite.h GpuSprite_Set_Damage, damagefx.cpp). p9: damage 0 .. 2, mode + seed, anchor
 * (view pixels); p10: facing + 10 (0 none), last hit offset from the anchor, hit radius + fade. The
 * pattern lives in the object's own frame (a vehicle's turns with its hull through the 2:1 ground
 * projection), so it stays put while the object lives and grows as health falls. Every term only
 * darkens or greys the art's own colour, and house colour keeps half of it, so the object stays
 * recognisable at any health.
 */
vec3 Damage_Colour(vec3 color, float house, vec2 view_px, vec4 p9, vec4 p10, vec4 p11, float metal, float t)
{
	float mode = floor(p9.y);
	float seed = p9.y - mode;
	vec2 q = view_px - p9.zw;
	vec2 so = vec2(seed * 173.0, seed * 91.0);
	float keep = 1.0 - 0.5 * house;
	float cv = clamp(p9.x, 0.0, 1.4);
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	if (mode > 0.5 && mode < 1.5) {
		// Infantry: a few dark red flecks once badly hurt (modes 2 to 6 are structure materials, below).
		float w = clamp((cv - 0.45) / 0.55, 0.0, 1.5);
		float fleck = step(1.0 - 0.09 * w, Dmg_Hash(floor(q / 2.0) + so));
		return mix(color, color * vec3(0.50, 0.10, 0.08) + vec3(0.12, 0.0, 0.0) * lum, fleck * 0.8);
	}
	vec2 g = q;
	if (p10.x > 5.0) {
		vec2 gr = vec2(0.5 * q.x + q.y, q.y - 0.5 * q.x);
		float c = cos(10.0 - p10.x);
		float s = sin(10.0 - p10.x);
		g = vec2(c * gr.x - s * gr.y, s * gr.x + c * gr.y);
	}
	g += so;
	if (mode > 1.5) {
		if (cv > 0.0 || p11.y < -0.5) {
			color = Damage_Structure(color, keep, g, q, cv, mode, metal, (p10.x < 5.0) ? p10.x : 0.0, p11, t);
		}
	} else if (cv > 0.0) {
		// Soot: broad, soft darkening.
		float n1 = 0.65 * Dmg_Noise(g / 14.0) + 0.35 * Dmg_Noise(g / 6.0 + vec2(4.1, 7.7));
		float soot = smoothstep(1.0 - 0.52 * cv, 1.15 - 0.52 * cv, n1);
		color *= 1.0 - 0.40 * soot * keep;
		// Scorch: darker blotches with a warm-black tone.
		float n2 = 0.7 * Dmg_Noise(g / 6.0 + vec2(7.3, 1.9)) + 0.3 * Dmg_Noise(g / 2.5 + vec2(3.3, 9.1));
		float scorch = smoothstep(1.0 - 0.30 * cv, 1.05 - 0.30 * cv, n2);
		color *= mix(vec3(1.0, 1.0, 1.0), vec3(0.22, 0.18, 0.15), scorch * 0.9 * keep);
		// Cracks: thin dark seams in a few regions.
		float region = smoothstep(1.0 - 0.45 * cv, 1.1 - 0.45 * cv, Dmg_Noise(g / 20.0 + vec2(13.0, 5.0)));
		float ridge = 1.0 - abs(2.0 * Dmg_Noise(g / 8.0 + vec2(51.0, 17.0)) - 1.0);
		color *= 1.0 - 0.65 * smoothstep(0.90, 0.97, ridge) * region * keep;
		// Exposed metal: small grey, cool patches where the paint is gone.
		float mt = smoothstep(1.0 - 0.14 * (cv - 0.35), 1.03 - 0.14 * (cv - 0.35), Dmg_Noise(g / 3.5 + vec2(31.0, 2.0))) * step(0.35, cv);
		color = mix(color, vec3(lum, lum, lum) * vec3(0.66, 0.70, 0.76), mt * 0.85 * keep);
	}
	// The last hit: a scorch at the spot struck, glowing briefly, fading.
	float hr = floor(p10.w);
	float fade = p10.w - hr;
	if (fade > 0.0 && hr > 0.5) {
		vec2 hp = (q - p10.yz) * vec2(1.0, 1.4);
		float dist = length(hp) / hr + (Dmg_Noise(g / 2.0) - 0.5) * 0.5;
		float blot = 1.0 - smoothstep(0.45, 1.0, dist);
		color *= 1.0 - 0.55 * blot * fade;
		float hot = smoothstep(0.75, 0.99, fade) * (1.0 - smoothstep(0.0, 0.55, dist));
		color += vec3(0.9, 0.32, 0.06) * (hot * 0.5);
	}
	return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

#include "tunnelroof.sh"

vec3 Sprite_Soft_Clip(vec3 c)
{
	float peak = max(c.r, max(c.g, c.b));
	if (peak <= 0.93) return c;
	float over = (peak - 0.93) / 0.07;
	float mapped = 0.93 + 0.07 * (1.0 - exp(-over));
	return c * (mapped / peak);
}

/*
 * The light of a thing's changed growth over its picture (growthlight.h; gpusprite.cpp Emit_Growth_Light). It goes with the picture where that
 * sways or breathes. Its pool lies on the ground before the foot, so there the depth runs forward with the ground.
 */
vec4 Growth_Light_Over(float first, vec2 local, vec2 light_uv, out float depth)
{
	vec4 p2 = Sprite_Data(first, 2.0);
	vec4 p5 = Sprite_Data(first, 5.0);
	vec4 p6 = Sprite_Data(first, 6.0);
	float fxk = floor(p2.w * 0.25 + 0.001);
	vec2 at = local;
	depth = 1.0;
	if (fxk > 0.5 && (fxk < 1.5 || (fxk > 12.5 && fxk < 13.5))) {
		vec4 fx8 = Sprite_Data(first, 8.0);
		float fih = floor(floor(fx8.w + 0.5) / 4096.0);
		float keep;
		vec2 offset;
		at = Fx_Source(fxk, local - 0.5, vec2(floor(fx8.w + 0.5) - fih * 4096.0, fih), fx8, p6.zw, vec2(0.0, 0.0), 64.0, keep, offset);
	}
	float foot = floor(p6.x / 8.0);
	float held = p6.x - foot * 8.0;
	foot -= 1024.0;
	float share = p6.y;
	if (Sprite_Data(first, 4.0).w > 1.5) {		// A tunnel roof (growthlight.h Roof_Word).
		held = floor(p6.w / 4.0);
		share = p6.w - 4.0 * held;
		foot = 4096.0;
	}
	float bh = floor(p5.z / 4096.0);
	vec2 box = vec2(p5.z - bh * 4096.0, bh);
	float oy = floor(p5.w / 4096.0);
	vec2 t = at * held - (vec2(p5.w - oy * 4096.0, oy) - 2048.0) - 0.5;
	if (t.x <= -1.0 || t.y <= -1.0 || t.x >= box.x || t.y >= box.y) {
		discard;
	}
	vec2 i = floor(t);
	vec2 f = t - i;
	vec2 a = p5.xy + clamp(i, vec2(0.0, 0.0), box - 1.0) + 0.5;
	vec2 b = p5.xy + clamp(i + 1.0, vec2(0.0, 0.0), box - 1.0) + 0.5;
	vec4 m = mix(mix(texture2DLod(s_tcAtlas, a * u_spriteTc.x, 0.0), texture2DLod(s_tcAtlas, vec2(b.x, a.y) * u_spriteTc.x, 0.0), f.x),
		mix(texture2DLod(s_tcAtlas, vec2(a.x, b.y) * u_spriteTc.x, 0.0), texture2DLod(s_tcAtlas, b * u_spriteTc.x, 0.0), f.x), f.y);
	// share is the pulse times the share that shows: near enough, as both stay about 1 at night.
	vec3 light = (1.0 - exp(-4.0 * m.rgb * m.rgb * (m.a * m.a))) * (share * min(texture2DLod(s_lightRt, light_uv, 0.0).r, 1.0));
	float most = max(light.r, max(light.g, light.b));
	if (most < 0.0004) {
		discard;
	}
	// What the light, added in linear, does to a dark tone of a night picture in display values; brighter tones take it as a screen, so nothing burns out.
	vec3 shown = pow(clamp(light + 0.0063, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), vec3(0.4545455, 0.4545455, 0.4545455)) - 0.1;
	shown = max(shown, vec3(0.0, 0.0, 0.0));
	float cover = max(shown.r, max(shown.g, shown.b)) * 0.8;
	vec2 px = floor(local);
	float z = Sprite_Depth(first, px, p2, Sprite_Data(first, 3.0), Sprite_Data(first, 4.0), vec2(0.0, 0.0)) - max(local.y - foot, 0.0) * 1.3333333 - 1.0;
	depth = clamp((floor(z + 0.5) + 0.25) / 65535.0, 0.0, 1.0);
	return vec4(shown, cover);
}

void main()
{
	gl_FragData[1] = vec4(0.0, 0.0, 0.0, 0.0);	// The full-detail mask (fs_zoomdetail.sc); goes nowhere unless the frame has one.
	if (v_texcoord0.w < -1.5 && v_texcoord0.w > -2.5) {
		if (u_spriteMat.x > 0.5 || u_spriteParams.w < 0.5) {
			discard;
		}
		float light_z;
		gl_FragData[0] = Growth_Light_Over(floor(v_texcoord0.z + 0.5) * u_spriteData.x, v_texcoord0.xy, v_texcoord1.xy, light_z);
		gl_FragDepth = light_z;
		return;
	}
	// Burning tree exterior and crown flames (gpusprite.cpp Emit_Burn_Flame).
	if (v_texcoord0.w < -0.5 && v_texcoord0.w > -1.5) {
		if (u_spriteMat.x > 0.5 || u_spriteParams.w < 0.5) {
			discard;
		}
		float f_first = floor(v_texcoord0.z + 0.5) * u_spriteData.x;
		vec4 fp0 = Sprite_Data(f_first, 0.0);
		vec4 fp2 = Sprite_Data(f_first, 2.0);
		vec4 fp3 = Sprite_Data(f_first, 3.0);
		vec4 fp4 = Sprite_Data(f_first, 4.0);
		vec4 fp8 = Sprite_Data(f_first, 8.0);
		vec4 fp9 = Sprite_Data(f_first, 9.0);
		vec4 fp10 = Sprite_Data(f_first, 10.0);
		if (floor(fp9.y) < 6.5 || fp10.y <= 0.01) {
			discard;
		}
		float f_fxk = floor(fp2.w * 0.25 + 0.001);
		float f_img = fp2.w - 4.0 * f_fxk;
		float f_vtc = step(1.5, f_img);
		float f_tc = (f_img - 2.0 * f_vtc > 0.5) ? max(-fp0.w, 1.0) : 0.0;
		float fsz = floor(fp8.w + 0.5);
		float fih = floor(fsz / 4096.0);
		vec2 f_isz = vec2(fsz - fih * 4096.0, fih);
		if (f_isz.x < 1.0 || f_isz.y < 1.0) {
			discard;
		}
		vec2 f_st = (f_fxk > 0.5 && f_fxk < 1.5) ? Sprite_Data(f_first, 6.0).zw : vec2(0.0, 0.0);
		vec2 fdpx = vec2(v_texcoord1.x, (u_spriteParams.z > 0.5) ? 1.0 - v_texcoord1.y : v_texcoord1.y) / max(u_spriteParams.xy, vec2(1.0e-6, 1.0e-6));
		vec4 flame = Burn_Tree_Flames(v_texcoord0.xy, fdpx, fp0.xy, f_isz, f_tc, f_vtc, f_fxk, fp8, f_st, fp9, fp10, u_spriteFx[0].x / 15.0);
		if (flame.a < 1.0 / 255.0) {
			discard;
		}
		vec2 z_loc = vec2(clamp(floor(v_texcoord0.x), 0.0, max(f_isz.x - 1.0, 0.0)), clamp(floor(v_texcoord0.y), 0.0, max(f_isz.y - 1.0, 0.0)));
		float z_flame = Sprite_Depth(f_first, z_loc, fp2, fp3, fp4, vec2(0.0, 0.0)) - max(0.0, -v_texcoord0.y) / 3.0 - 2.0;
		gl_FragDepth = clamp((floor(z_flame + 0.5) + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = flame;
		gl_FragData[1] = vec4(0.0, 0.0, 0.0, flame.a);
		return;
	}

	// Show hidden objects: an underground unit's ground mark reads no sprite parameters.
	float hidden_code = floor(v_texcoord0.w + 0.5);
	if (u_spriteMat.x > 0.5 && hidden_code > 0.5) {
		discard;	// Material pass: overlays carry no material.
	}
	float hidden_kind = 0.0;
	float hidden_fade = 0.0;
	vec3 hidden_rgb = vec3(0.0, 0.0, 0.0);
	if (hidden_code > 0.5) {
		hidden_rgb = Hidden_Colour(hidden_code, hidden_kind, hidden_fade).rgb;
		if (hidden_kind < 1.5) {
			hidden_rgb = hidden_rgb * u_spriteHidden[0].w;
		}
		if (hidden_kind > 0.5 && hidden_kind < 1.5) {
			float zc = v_texcoord0.z;
			float rxi = floor(zc / 64.0);
			float t = zc - rxi * 64.0;
			float rx = max(rxi, 2.0);
			vec2 n = vec2(v_texcoord0.x / rx, v_texcoord0.y / (rx * 0.5));
			float e = length(n);
			float th = u_spriteHidden[2].z / rx;
			float ring = 1.0 - smoothstep(th * 0.5, th * 1.5, abs(e - 1.0));
			// Every period divides 64 game frames, so the clock's wrap is never seen.
			float dash = step(0.42, fract(atan2(n.y, n.x) * (u_spriteHidden[2].y / 6.2831853) + t / 16.0));
			float pulse = 0.75 + 0.25 * sin(t * (6.2831853 / 16.0));
			float wave = 0.5 + 0.5 * cos(6.2831853 * (e * 2.0 - t / 8.0));
			wave = wave * wave * wave * wave;
			float inside = (1.0 - smoothstep(0.55, 1.0, e)) * smoothstep(0.05, 0.3, e);
			float fill = 1.0 - smoothstep(0.7, 1.0, e);
			float ga = hidden_fade * (ring * dash * pulse * u_spriteHidden[1].z + wave * inside * u_spriteHidden[1].w + fill * u_spriteHidden[2].x);
			if (ga < 0.5 / 255.0) {
				discard;
			}
			ga = min(ga, 1.0);
			gl_FragDepth = 1.0;
			gl_FragData[0] = vec4(hidden_rgb * ga, ga);
			return;
		}
	}

	float first = floor(v_texcoord0.z + 0.5) * u_spriteData.x;
	vec4 p0 = Sprite_Data(first, 0.0);
	vec4 p1 = Sprite_Data(first, 1.0);
	vec4 p2 = Sprite_Data(first, 2.0);
	vec4 p3 = Sprite_Data(first, 3.0);
	vec4 p4 = Sprite_Data(first, 4.0);

	float true_colour = u_spriteParams.w;
	float fxk = floor(p2.w * 0.25 + 0.001);	// Sprite effect kind (0 none, see "Sprite effects").
	float p2img = p2.w - 4.0 * fxk;
	float is_vtc = step(1.5, p2img);		// 2: true-colour voxel image.
	float is_tc = p2img - 2.0 * is_vtc;	// >= 1: TC32 frame, its texels a pixel (1, 2 or 4; p0.w below 0 holds it).
	if (is_tc > 0.5) {
		is_tc = max(-p0.w, 1.0);
	}

	/*
	 * Show hidden objects, a covered unit: drawn only where the world depth is in front of this
	 * pixel of the unit by more than the margin, i.e. where the world pass's test (z < buffer)
	 * failed. The depth is this record's own, as the world pass computed it below.
	 */
	if (hidden_code > 0.5) {
		vec4 p8h = Sprite_Data(first, 8.0);
		float hsz = floor(p8h.w + 0.5);
		float hih = floor(hsz / 4096.0);
		vec2 isz = vec2(hsz - hih * 4096.0, hih);
		vec2 hl = is_tc > 1.5 ? v_texcoord0.xy : floor(v_texcoord0.xy);
		if (hidden_kind > 2.5) {
			// A selected unit's flat shape for the line round it (gpusprite.h GpuSprite_Set_Select_Outline): 4:4:4 colour and its place in the order.
			float place = floor((hidden_code - 1.0 - 12582912.0) / 4096.0);
			float c444 = hidden_code - 1.0 - 12582912.0 - place * 4096.0;
			float solid = 0.0;
			if (is_tc > 0.5) {
				vec2 fine = floor(v_texcoord0.xy * is_tc);
				if (hl.x >= 0.0 && hl.y >= 0.0 && hl.x < isz.x && hl.y < isz.y) {
					solid = step(0.5, texture2DLod(s_tcAtlas, (p0.xy + fine + 0.5) * u_spriteTc.x, 0.0).a);
				}
			} else {
				solid = Hidden_Cover(hl, isz, p0.xy, is_tc, is_vtc);
			}
			if (solid < 0.5) {
				discard;
			}
			float cr = floor(c444 / 256.0);
			float cg = floor((c444 - cr * 256.0) / 16.0);
			float cb = c444 - cr * 256.0 - cg * 16.0;
			gl_FragDepth = 1.0 - place / 256.0;
			gl_FragData[0] = vec4(vec3(cr, cg, cb) / 15.0, place / 255.0);
			return;
		}
		if (hidden_kind > 1.5) {
			if (Hidden_Cover(hl, isz, p0.xy, is_tc, is_vtc) < 0.5) {
				discard;
			}
			float gring = 4.0 - (Hidden_Cover(hl + vec2(1.0, 0.0), isz, p0.xy, is_tc, is_vtc) + Hidden_Cover(hl - vec2(1.0, 0.0), isz, p0.xy, is_tc, is_vtc)
				+ Hidden_Cover(hl + vec2(0.0, 1.0), isz, p0.xy, is_tc, is_vtc) + Hidden_Cover(hl - vec2(0.0, 1.0), isz, p0.xy, is_tc, is_vtc));
			float gfill = u_spriteHidden[2].w;
			float ga = min(hidden_fade * mix(gfill, min(gfill * 2.0, 1.0), step(0.5, gring)), 1.0);
			if (ga < 0.5 / 255.0) {
				discard;
			}
			gl_FragDepth = 1.0;
			gl_FragData[0] = vec4(hidden_rgb * ga, ga);
			return;
		}
		if (p3.w < 0.5) {
			discard;
		}
		float cov = Hidden_Cover(hl, isz, p0.xy, is_tc, is_vtc);
		float cL = Hidden_Cover(hl + vec2(-1.0, 0.0), isz, p0.xy, is_tc, is_vtc);
		float cR = Hidden_Cover(hl + vec2( 1.0, 0.0), isz, p0.xy, is_tc, is_vtc);
		float cU = Hidden_Cover(hl + vec2( 0.0,-1.0), isz, p0.xy, is_tc, is_vtc);
		float cD = Hidden_Cover(hl + vec2( 0.0, 1.0), isz, p0.xy, is_tc, is_vtc);
		float cUL = Hidden_Cover(hl + vec2(-1.0,-1.0), isz, p0.xy, is_tc, is_vtc);
		float cUR = Hidden_Cover(hl + vec2( 1.0,-1.0), isz, p0.xy, is_tc, is_vtc);
		float cDL = Hidden_Cover(hl + vec2(-1.0, 1.0), isz, p0.xy, is_tc, is_vtc);
		float cDR = Hidden_Cover(hl + vec2( 1.0, 1.0), isz, p0.xy, is_tc, is_vtc);
		float nbr_sum = cL + cR + cU + cD + cUL + cUR + cDL + cDR;
		if (cov < 0.5) {
			if (nbr_sum < 0.5) {
				discard;
			}
			// Sample depth from a solid neighbour so voxel per-pixel depth never reads an empty margin texel.
			vec2 nhl = hl;
			if (cL > 0.5) nhl = hl + vec2(-1.0, 0.0);
			else if (cR > 0.5) nhl = hl + vec2( 1.0, 0.0);
			else if (cU > 0.5) nhl = hl + vec2( 0.0,-1.0);
			else if (cD > 0.5) nhl = hl + vec2( 0.0, 1.0);
			else if (cUL > 0.5) nhl = hl + vec2(-1.0,-1.0);
			else if (cUR > 0.5) nhl = hl + vec2( 1.0,-1.0);
			else if (cDL > 0.5) nhl = hl + vec2(-1.0, 1.0);
			else nhl = hl + vec2( 1.0, 1.0);
			float hz_halo = Hidden_Depth(first, floor(nhl), p2, p3, p4);
			float buf_halo = texture2DLod(s_worldDepth, v_texcoord1.xy, 0.0).r * 65535.0;
			float cov_halo = smoothstep(u_spriteHidden[1].x, u_spriteHidden[1].x + u_spriteHidden[1].y, hz_halo + 0.25 - buf_halo);
			float ha_halo = min(hidden_fade * cov_halo * u_spriteHidden[0].z, 1.0);
			if (ha_halo < 0.5 / 255.0) {
				discard;
			}
			gl_FragDepth = 1.0;
			gl_FragData[0] = vec4(0.0, 0.0, 0.0, ha_halo);
			return;
		}
		float hz = Hidden_Depth(first, floor(hl), p2, p3, p4);
		float buffer_z = texture2DLod(s_worldDepth, v_texcoord1.xy, 0.0).r * 65535.0;
		float covered = smoothstep(u_spriteHidden[1].x, u_spriteHidden[1].x + u_spriteHidden[1].y, hz + 0.25 - buffer_z);
		if (covered <= 0.0) {
			discard;
		}
		// F2 3D clay relief: decode view-space normal (+x right, +y up, +z viewer) and AO from voxels, baked maps, or fallback luminance.
		bool have_nrm = false;
		vec3 nrm = vec3(0.0, 0.0, 1.0);
		float ao = 0.85;
		if (is_vtc > 0.5) {
			vec4 vt = texture2DLod(s_voxTc, (p0.xy + hl + 0.5) * u_spriteTc.z, 0.0);
			float vcode = floor(vt.a * 255.0 + 0.5);
			if (vcode > 0.5 && vcode < 225.5) {
				nrm = Decode_Normal(vcode);
				float vsh = (floor(vt.g * 255.0 + 0.5) * 256.0 + floor(vt.b * 255.0 + 0.5)) / 8192.0;
				ao = clamp(vsh * 0.85, 0.45, 1.0);
				have_nrm = true;
			}
		} else if (is_tc < 0.5 && u_spriteUnit[2].y > 0.5) {
			vec4 mt = texture2DLod(s_spriteMat, (p0.xy + hl + 0.5) * u_spriteLut.w, 0.0);
			vec4 mb = floor(mt * 255.0 + 0.5);
			if (floor(mb.a / 32.0) > 0.5) {
				vec2 nxy = (mb.rg - 128.0) / 127.0;
				nrm = vec3(nxy.x, nxy.y, sqrt(clamp(1.0 - dot(nxy, nxy), 0.0, 1.0)));
				ao = floor(mb.b / 16.0) / 15.0;
				have_nrm = true;
			}
		}
		if (!have_nrm) {
			float lum = 0.65;
			if (is_tc > 0.5) {
				vec2 htc = (is_tc > 1.5) ? floor(hl * is_tc) : hl;
				vec3 tc_c = texture2DLod(s_tcAtlas, (p0.xy + htc + 0.5) * u_spriteTc.x, 0.0).rgb;
				lum = dot(tc_c, vec3(0.299, 0.587, 0.114));
			} else {
				float p_idx = floor(texture2DLod(s_spriteAtlas, (p0.xy + hl + 0.5) * u_spriteLut.w, 0.0).r * 255.0 + 0.5);
				vec3 pal_c = texture2DLod(s_spriteLut, Lut_Uv(p0.z, u_spriteLut.y, p_idx), 0.0).rgb;
				lum = dot(pal_c, vec3(0.299, 0.587, 0.114));
			}
			nrm = normalize(vec3(cL - cR, cD - cU, 1.8));
			ao = clamp(0.45 + 0.55 * lum, 0.35, 1.0);
		}
		vec3 key_dir = normalize(vec3(-0.42, 0.58, 0.70));
		float ndl = clamp(0.42 + 0.68 * dot(nrm, key_dir), 0.24, 1.18);
		float fres = pow(clamp(1.0 - max(nrm.z, 0.0), 0.0, 1.0), 2.0);
		float shade = ndl * (0.62 + 0.38 * ao);
		vec3 hcol = hidden_rgb * u_spriteHidden[0].w * mix(1.0, 0.72, u_spriteFx[1].z);
		vec3 clay = clamp(hcol * shade + (hcol * 0.35 + vec3(0.18, 0.18, 0.16)) * fres, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		float edge1 = step(0.5, 8.0 - nbr_sum);
		clay = mix(clay, clamp(hcol * 1.16 + vec3(0.08, 0.08, 0.06), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), edge1 * 0.45);
		float ha = min(hidden_fade * covered * mix(u_spriteHidden[0].x, u_spriteHidden[0].y, edge1), 1.0);
		if (ha < 0.5 / 255.0) {
			discard;
		}
		gl_FragDepth = 1.0;
		gl_FragData[0] = vec4(clay * ha, ha);
		return;
	}

	vec2 local = floor(v_texcoord0.xy);
	float tc_sub_scale = (is_tc > 1.5) ? is_tc : 1.0;
	/*
	 * Sprite effects: a tagged sprite reads its image at sloc (sheared, swollen or creeping), while the
	 * depth below stays the quad's own (local). A pixel the image does not cover at sloc is
	 * transparent; a shifted one whose own pixel held the image still writes its depth, with no colour
	 * (the depth footprint of a swaying tree keeps standing for the hidden-object overlay).
	 */
	vec2 sloc = (tc_sub_scale > 1.5) ? Snap_Sub(v_texcoord0.xy, tc_sub_scale) : local;
	/*
	 * A vein laid onto a slope (veinramp.h): this pixel shows the ground the slope raised into it, so the image is read where
	 * that ground lies on the flat cell, LEVEL_PIXEL_H_1 rows lower per level. The depth stays the pixel's own (local).
	 */
	vec2 vloc = (tc_sub_scale > 1.5) ? (v_texcoord0.xy - 0.5) : local;
	vec4 fx8 = vec4(0.0, 0.0, 0.0, 0.0);
	vec2 fx_isz = vec2(0.0, 0.0);
	float fx_alpha = 1.0;
	vec2 leaf_offset = vec2(0.0, 0.0);
	// Material view only accepts opaque sprites (p1.y <= 0.5); discard shadows/blended quads before any shadow sampling.
	if (u_spriteMat.x > 0.5 && p1.y > 0.5) {
		discard;
	}
	// Its sub-pass that takes the crystals' mark away is for plants alone.
	if (u_spriteMat.y > 3.5 && (fxk < 12.5 || fxk > 13.5)) {
		discard;
	}
	// A painted shadow drawn longer (gpusprite.h GpuSprite_Set_Painted_Shadow) reads its image size the same way.
	float sh_long = (fxk < 0.5 && p1.y > 3.5 && true_colour > 0.5 && p2img < 0.5 && u_spriteMat.x < 0.5 && u_spriteWx[5].w > 0.0) ? 1.0 : 0.0;
	// A soft painted shadow (the thirteenth texel's z: 1 + the caster's height above the ground): its cover with the soft edge, the lengthening included.
	float sh_cover = 1.0;
	float sh_flag = Sprite_Data(first, 12.0).z;
	bool sh_soft = fxk < 0.5 && p1.y > 3.5 && true_colour > 0.5 && p2img < 0.5 && u_spriteMat.x < 0.5 && u_spriteVoxHi.w < 0.5 && sh_flag > 0.5;
	bool sh_proj = fxk < 0.5 && p1.y > 3.5 && true_colour > 0.5 && p2img < 0.5 && u_spriteMat.x < 0.5 && u_spriteVoxHi.w < 0.5 && sh_flag < -0.5;
	if (sh_proj) {
		vec4 p8sh = Sprite_Data(first, 8.0);
		float ssz = floor(p8sh.w + 0.5);
		float sih = floor(ssz / 4096.0);
		sh_cover = Shadow_Proj_Cover(local + 0.5, vec2(ssz - sih * 4096.0, sih), p0.xy, p8sh.x, p8sh.yz);
		if (sh_cover < 1.0 / 255.0) {
			discard;
		}
		sh_long = 0.0;
	} else if (sh_soft) {
		float ssz = floor(Sprite_Data(first, 8.0).w + 0.5);
		float sih = floor(ssz / 4096.0);
		vec2 sisz = vec2(ssz - sih * 4096.0, sih);
		sh_cover = Shadow_Soft_Cover(local, sisz, p0.xy, sh_flag - 1.0, min(sisz.x * u_spriteWx[5].w, 24.0), 0.0, 1.0);
		if (sh_cover < 1.0 / 255.0) {
			discard;
		}
		sh_long = 0.0;
	}
	vec2 fx_tp = vec2(v_texcoord1.x, (u_spriteParams.z > 0.5) ? 1.0 - v_texcoord1.y : v_texcoord1.y) / max(u_spriteParams.xy, vec2(1.0e-6, 1.0e-6));
	vec2 fx_mp = fx_tp + u_spriteFx[6].yz;
	if (fxk > 0.5 || sh_long > 0.5) {
		fx8 = Sprite_Data(first, 8.0);
		float fsz = floor(fx8.w + 0.5);
		float fih = floor(fsz / 4096.0);
		fx_isz = vec2(fsz - fih * 4096.0, fih);
		if (fxk > 13.5 && fxk < 14.5 && p1.y > 3.5) {
			sloc = (tc_sub_scale > 1.5) ? Snap_Sub(v_texcoord0.xy, tc_sub_scale) : local;
			fx_alpha = clamp(fx8.y, 0.0, 1.0);
		} else if (fxk > 0.5) {
			// The vein's ramp field is the fx8.z already read here (Vein_Ramp_Field); flat veins skip the slope solve.
			if (fxk > 2.5 && fxk < 3.5 && p2.z < 0.5) {
				float vrf = floor((fx8.z + 0.5) / 2048.0);
				if (vrf > 32.5) {
					vloc.y = (tc_sub_scale > 1.5)
						? (vloc.y + 12.0 * Vein_Ramp_H(vrf, first, vloc))
						: (local.y + floor(12.0 * Vein_Ramp_H(vrf, first, local) + 0.5));
				}
			}
			vec2 fx_st = vec2(0.0, 0.0);
			if (fxk < 1.5 || (fxk > 12.5 && fxk < 13.5)) {
				fx_st = Sprite_Data(first, 6.0).zw;
			} else if (fxk > 2.5 && fxk < 3.5) {
				fx_st = Sprite_Data(first, 6.0).xy;
			}
			sloc = Fx_Source(fxk, vloc, fx_isz, fx8, fx_st, fx_mp, tc_sub_scale, fx_alpha, leaf_offset);
			// A faded-out pixel of the dish's old frame or a dissolved/unrevealed crate pixel leaves no depth behind it.
			if (((fxk > 11.5 && fxk < 12.5) || (fxk > 13.5 && fxk < 14.5)) && fx_alpha <= 0.004) {
				discard;
			}
		} else if (fsz > 0.5) {
			sloc = Shadow_Source(local, fx_isz, p0.xy);
		} else {
			sh_long = 0.0;
		}
	}
	// The painted shadow of a TC32 picture as the hour asks for it (the fourteenth texel); 0, 0 as its art shows it.
	vec2 tc_sh = (is_tc > 0.5 && p1.y > 3.5 && true_colour > 0.5) ? Sprite_Data(first, 13.0).xy : vec2(0.0, 0.0);
	bool tc_cast = tc_sh.x > 0.0 || tc_sh.y > 0.5;
	float tc_wide = (tc_sh.y > 0.5) ? 1.0 : -tc_sh.y;
	bool fx_clear = false;
	if ((fxk > 0.5 || sh_long > 0.5) && !tc_cast && (sloc.x < 0.0 || sloc.y < 0.0 || sloc.x >= fx_isz.x || sloc.y >= fx_isz.y)) {
		fx_clear = true;
	}
	float pal_idx = 0.0;
	float vshade = 1.0;
	float vnormal = 0.0;
	vec4 tc_rgba = vec4(0.0, 0.0, 0.0, 0.0);
	vec2 tc_aux = vec2(0.0, 0.0);
	if (fx_clear) {
		// Nothing of the image here (only the depth case below may still draw).
	} else if (tc_cast) {
		float csz = floor(Sprite_Data(first, 8.0).w + 0.5);
		float cih = floor(csz / 4096.0);
		vec2 cisz = vec2(csz - cih * 4096.0, cih);
		float ctc = (p1.w < -2.5) ? -is_tc : is_tc;
		tc_rgba.a = (tc_wide > 0.0) ? Shadow_Soft_Cover(sloc, cisz, p0.xy, max(tc_sh.y - 1.0, 0.0), tc_sh.x, ctc, tc_wide)
			: Shadow_Tc_Long(sloc, cisz, p0.xy, tc_sh.x, ctc);
		if (p1.z < -0.0001) {
			// A shadow that turns into the next one (GpuSprite_Set_Frame_Mix) covers as much as the two of them by their shares.
			vec2 mix_at = Sprite_Data(first, 5.0).xy;
			float mix_a = (tc_wide > 0.0) ? Shadow_Soft_Cover(sloc, cisz, mix_at, max(tc_sh.y - 1.0, 0.0), tc_sh.x, ctc, tc_wide)
				: Shadow_Tc_Long(sloc, cisz, mix_at, tc_sh.x, ctc);
			tc_rgba.a = mix(tc_rgba.a, mix_a, -p1.z);
		}
		if (tc_rgba.a < 0.5 / 255.0) {
			fx_clear = true;
		}
	} else if (is_tc > 0.5) {
		// TC32: a == 0 is transparent (and writes no depth), as in TcBlitter.
		vec2 tc_sub = (is_tc > 1.5) ? floor(sloc * is_tc + 0.5) : sloc;
		vec2 tc_uv = (p0.xy + tc_sub + 0.5) * u_spriteTc.x;
		tc_rgba = texture2DLod(s_tcAtlas, tc_uv, 0.0);
		tc_aux = texture2DLod(s_tcAux, tc_uv, 0.0).rg;
		if (abs(leaf_offset.x) + abs(leaf_offset.y) > 0.0001) {
			tc_rgba = Fx_Leaf_Colour(tc_rgba, tc_uv, tc_sub, fx_isz * is_tc, leaf_offset);
		}
		if (p1.z < -0.0001) {
			// It turns into the next frame (GpuSprite_Set_Frame_Mix): what both cover stays whole, the colours count by their cover.
			vec2 mix_uv = (Sprite_Data(first, 5.0).xy + tc_sub + 0.5) * u_spriteTc.x;
			vec4 mix_rgba = texture2DLod(s_tcAtlas, mix_uv, 0.0);
			vec2 mix_aux = texture2DLod(s_tcAux, mix_uv, 0.0).rg;
			float mix_a = mix(tc_rgba.a, mix_rgba.a, -p1.z);
			float mix_part = (mix_a > 0.0) ? clamp(-p1.z * mix_rgba.a / mix_a, 0.0, 1.0) : 0.0;
			tc_rgba = vec4(mix(tc_rgba.rgb, mix_rgba.rgb, mix_part), mix_a);
			tc_aux = mix(tc_aux, mix_aux, mix_part);
		}
		// Split after the cross-fade so each texel appears once, in the solid (-3) or translucent (-4) pass.
		if (v_texcoord0.w < -2.5 && ((v_texcoord0.w < -3.5) != (tc_rgba.a <= 0.975))) {
			discard;
		}
		if (tc_rgba.a < 0.5 / 255.0) {
			fx_clear = true;
		}
		if (p1.w < -2.5) {
			tc_rgba.a = tc_rgba.r;		// GpuSprite_Set_Alpha_Shadow: a shadow's texel keeps the alpha of its art in the red.
		}
	} else if (is_vtc > 0.5) {
		// The voxel's own colour index and its continuous shade (voxtc.h); 0 is transparent
		// exactly where the 8-bit image is.
		vec4 vt = texture2DLod(s_voxTc, (p0.xy + sloc + 0.5) * u_spriteTc.z, 0.0);
		pal_idx = floor(vt.r * 255.0 + 0.5);
		if (pal_idx < 0.5) {
			fx_clear = true;
		}
		vshade = (floor(vt.g * 255.0 + 0.5) * 256.0 + floor(vt.b * 255.0 + 0.5)) / 8192.0;
		vnormal = floor(vt.a * 255.0 + 0.5);
	} else if (sh_soft || sh_proj) {
		pal_idx = 1.0;		// The cover above stands for the image test: the soft edge reaches pixels the image leaves clear.
	} else {
		pal_idx = floor(texture2DLod(s_spriteAtlas, (p0.xy + sloc + 0.5) * u_spriteLut.w, 0.0).r * 255.0 + 0.5);
		if (pal_idx < 0.5 && p0.w < 0.5) {
			fx_clear = true;
		}
	}
	if (fxk > 2.5 && fxk < 3.5 && is_tc > 0.5 && fx_clear) {
		vec2 v_snap = Snap_Sub(vloc + 0.5, tc_sub_scale);
		if (v_snap.x >= 0.0 && v_snap.y >= 0.0 && v_snap.x < fx_isz.x && v_snap.y < fx_isz.y) {
			vec2 v_tc_sub = (is_tc > 1.5) ? floor(v_snap * is_tc + 0.5) : v_snap;
			vec2 v_tc_uv = (p0.xy + v_tc_sub + 0.5) * u_spriteTc.x;
			vec4 v_rgba = texture2DLod(s_tcAtlas, v_tc_uv, 0.0);
			if (v_rgba.a >= 0.5 / 255.0) {
				sloc = v_snap;
				tc_rgba = v_rgba;
				tc_aux = texture2DLod(s_tcAux, v_tc_uv, 0.0).rg;
				fx_clear = false;
			}
		}
	} else if (fxk > 2.5 && fxk < 3.5 && is_tc < 0.5 && is_vtc < 0.5 && (fx_clear || pal_idx < 0.5)
		&& vloc.x >= 0.0 && vloc.y >= 0.0 && vloc.x < fx_isz.x && vloc.y < fx_isz.y) {
		float orig_pal = floor(texture2DLod(s_spriteAtlas, (p0.xy + vloc + 0.5) * u_spriteLut.w, 0.0).r * 255.0 + 0.5);
		if (orig_pal >= 0.5) {
			sloc = vloc;
			pal_idx = orig_pal;
			fx_clear = false;
		}
	}
	if (fx_clear) {
		if (fxk < 0.5) {
			discard;
		}
		bool shifted = fxk < 1.5 || (fxk > 3.5 && fxk < 5.5) || (fxk > 12.5 && fxk < 13.5);
		if (shifted && p1.y < 0.5 && p2.z < 0.5 && is_tc < 0.5 && Hidden_Cover(local, fx_isz, p0.xy, is_tc, is_vtc) > 0.5) {
			// A swaying tree's footprint: the pixel held the tree before it swayed, so it still stands in the depth (no colour).
			// True-colour art leaves none: its cover is known here in pixels of the old size only, and what is drawn later behind the tree would be cut in steps.
			float rz = local.y - p4.y;
			float zz = p3.x + p4.x * floor((p3.y + rz * p3.z + 0.5) / p3.w);
			gl_FragDepth = clamp((zz + 0.25) / 65535.0, 0.0, 1.0);
			gl_FragData[0] = vec4(0.0, 0.0, 0.0, 0.0);
			return;
		}
		discard;
	}

	// Ground apron (gpusprite.h GpuSprite_Set_Apron): painted ground in a structure's body frame, at a bib's depth.
	vec2 apron_key = vec2(0.0, 0.0);
	if (p2.z > 0.5 && p2.z < 1.5 && is_tc < 0.5 && is_vtc < 0.5 && fxk < 0.5 && p1.y < 0.5 && (pal_idx < 15.5 || pal_idx > 31.5)) {
		vec4 p11 = Sprite_Data(first, 11.0);
		if (p11.y > 0.5) {
			float arows = p11.y - 1.0;
			float arow1 = floor((arows + 0.5) / 4096.0);
			float arow0 = arows - arow1 * 4096.0;
			if (local.y >= arow0 && local.y <= arow1 && local.x < p11.x + p11.w * (local.y - arow0)) {
				apron_key = vec2(1.0, p11.z);
			}
		}
	}
	// A thing painted with soil around it (gpusprite.h GpuSprite_Set_Block, groundblock.h): the soil lies on the ground. What is
	// solid of a wreck stands upright on the front edge of its block of cells; a tree, a block of no cells, keeps its own depth.
	if (p4.w < -1.5 && p1.y < 0.5 && is_vtc < 0.5) {
		vec4 p11g = Sprite_Data(first, 11.0);
		float gcells = -2.0 - p4.w;
		bool gsolid = is_tc < 0.5 || tc_rgba.a > 0.975;
		if (gcells > 0.5) {
			float gcells_y = floor((gcells + 0.5) / 16.0);
			float gside = clamp(local.x + 0.5 - p11g.x, -24.0 * (gcells - 16.0 * gcells_y), 24.0 * gcells_y);
			float grise = gsolid ? max(p11g.w - 0.5 * abs(gside) - local.y, 0.0) : 0.0;
			apron_key = vec2(1.0, p11g.z - floor(grise * 4.0 / 3.0));
		} else if (!gsolid && local.y >= p11g.w) {
			apron_key = vec2(1.0, p11g.z);
		}
	}

	// The alpha buffer under this pixel, or under the row's first pixel for the one blitter
	// that never advances its alpha pointer.
	vec2 light_uv = v_texcoord1.xy;
	if (p1.w > -0.5) {
		light_uv.x = (p1.w + 0.5) * u_spriteParams.x;
	}

	if (p1.z > 0.5) {
		float alpha_test = Alpha_At(light_uv);
		if (p1.z < 1.5) {
			if (alpha_test > 0.5) {
				discard;
			}
		} else if (alpha_test < 0.5) {
			discard;
		}
	}

	// The depth draw of a per-pixel depth batch (u_spriteVoxHi.w): its coverage and depth only, no colour is written.
	if (u_spriteVoxHi.w > 0.5) {
		if (p2.z > 2.5) {
			if (is_tc > 0.5 && tc_rgba.a < 0.5) {
				discard;	// The soft rim of a picture covers nothing.
			}
			gl_FragDepth = clamp((Sprite_Data(first, 5.0).x + local.y / 3.0 + 0.25) / 65535.0, 0.0, 1.0);
			gl_FragData[0] = vec4(0.0, 0.0, 0.0, 0.0);
			return;
		}
		gl_FragDepth = clamp((Sprite_Depth(first, local, p2, p3, p4, apron_key) + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = vec4(0.0, 0.0, 0.0, 0.0);
		return;
	}

	/*
	 * Material pass (gpusprite.cpp, docs/gpu_material_maps.md section 4): the same records again,
	 * into the G-buffer, depth test EQUAL against the finished world depth, so only the surface
	 * that is visible takes its material. Only opaque, untagged images of structures and
	 * objects with a baked texel write it (the material page holds it at the atlas place; a TC32
	 * picture's solid pixels take it from there too, with the glow of its own plane);
	 * everything else is discarded and leaves the G-buffer as the terrain left it. Infantry and
	 * SHP units write nothing here: their maps shape the per-object light in the colour pass.
	 * Swaying trees write the texel read at the displaced position (sloc), where their colour came
	 * from. Decal sub-pass (u_spriteMat.y): only smudge texels, untested, normal and id with the AO in A.
	 */
	if (u_spriteMat.x > 0.5) {
		if (u_spriteMat.y > 3.5) {
			// A plant with no depth of its own, such as a Tiberium tree: it takes away the mark of the crystals behind it.
			if (is_tc < 0.5 || tc_rgba.a < 0.9 || floor(fx8.y / 32.0) > 2.5) {
				discard;
			}
			gl_FragDepth = clamp((Sprite_Depth(first, local, p2, p3, p4, apron_key) + 0.25) / 65535.0, 0.0, 1.0);
			gl_FragData[0] = vec4(0.0, 0.0, 0.0, 0.0);
			return;
		}
		if (u_spriteMat.y > 2.5) {
			/*
			 * Bridge decks (u_spriteMat.y 3): raised ground with a flat normal. A's low bits 3 (the terrain never writes them) and
			 * B its key's low byte + 128 tell the light pass (fs_worldlight.sc) it is the deck; the reflections (fs_waterfx.sc)
			 * see a key that is not the terrain's and keep taking it for a level sprite.
			 */
			float deck_z = Sprite_Depth(first, local, p2, p3, p4, apron_key);
			gl_FragDepth = clamp((deck_z + 0.25) / 65535.0, 0.0, 1.0);
			gl_FragData[0] = vec4(128.0 / 255.0, 128.0 / 255.0, mod(floor(deck_z + 0.5) + 128.0, 256.0) / 255.0, 35.0 / 255.0);
			return;
		}
		if (u_spriteMat.y < 0.5 && (u_spriteMat.z > 0.5 || Sprite_Data(first, 7.0).a > 1.5)) {
			if (is_vtc < 0.5 || p2.z < 1.5) {
				discard;
			}
			vec4 p5m = Sprite_Data(first, 5.0);
			vec4 dm = texture2DLod(s_voxDepth, (p5m.xy + local + 0.5) * p5m.w, 0.0);
			gl_FragDepth = clamp((Sprite_Depth(first, local, p2, p3, p4, vec2(0.0, 0.0)) + 0.25) / 65535.0, 0.0, 1.0);
			gl_FragData[0] = vec4(vnormal / 255.0, dm.r, dm.g, 160.0 / 255.0);
			return;
		}
		if (is_tc > 0.5 && fxk > 12.5 && fxk < 13.5 && u_spriteMat.y < 0.5 && tc_rgba.a >= 0.5 && abs(floor(fx8.y / 32.0) - 3.0) < 0.5) {
			// A crystal of a field shines by itself: at night B tells the light pass and the field's haze how much to leave it alone (GpuCrystalLook).
			gl_FragDepth = clamp((Sprite_Depth(first, local, p2, p3, p4, apron_key) + 0.25) / 65535.0, 0.0, 1.0);
			gl_FragData[0] = vec4(128.0 / 255.0, 128.0 / 255.0, u_spriteFx[1].z * Fx_Crystal_Share(tc_rgba.rgb, tc_aux.g), 31.0 / 255.0);
			return;
		}
		if (is_tc > 0.5 && u_spriteMat.y < 0.5 && p1.y < 0.5 && tc_rgba.a >= 0.5 && Sprite_Data(first, 14.0).w > 255.5) {
			// A plant that shines in the middle of a field (GpuSprite_Set_Glow): its glowing pixels are left alone like the crystals there.
			gl_FragDepth = clamp((Sprite_Depth(first, local, p2, p3, p4, apron_key) + 0.25) / 65535.0, 0.0, 1.0);
			gl_FragData[0] = vec4(128.0 / 255.0, 128.0 / 255.0, u_spriteFx[1].z * smoothstep(0.02, 0.20, tc_aux.g), 31.0 / 255.0);
			return;
		}
		bool frame_blend = fxk > 10.5 && fxk < 12.5;
		vec2 map_uv = Map_Uv(first, p0.xy, sloc, is_tc);
		if ((is_tc > 0.5 && tc_rgba.a < 0.5) || is_vtc > 0.5 || p1.y > 0.5 || (fxk > 1.5 && fxk < 6.5) || (fxk > 7.5 && fxk < 10.5) || map_uv.x < 0.0) {
			discard;
		}
		vec4 mt = texture2DLod(s_spriteMat, map_uv, 0.0);
		float mid = floor(floor(mt.a * 255.0 + 0.5) / 32.0);
		if (is_tc > 0.5 && mid > 0.5) {
			if (is_tc > 1.5) {
				mt = Map_Smooth(mt, first, sloc, is_tc);
			}
			if (mid < 6.5) {
				mt.a = (mid * 32.0 + floor(tc_aux.g * 31.0 + 0.5)) / 255.0;
			}
		}
		if (u_spriteMat.y > 1.5) {
			// Building animation sub-pass (tested LESS, where the animation is seen): its structure texel under the code
			// GpuMaterialLook::MAT_BLD_ANIM (6), emissive bits kept, so the light pass places it on its building.
			if (mid < 1.5 || mid > 2.5) {
				discard;
			}
			gl_FragDepth = clamp((Sprite_Depth(first, local, p2, p3, p4, apron_key) + 0.25) / 65535.0, 0.0, 1.0);
			gl_FragData[0] = vec4(mt.rgb, (floor(mt.a * 255.0 + 0.5) + 128.0) / 255.0);
			return;
		}
		if (u_spriteMat.y > 0.5) {
			if (frame_blend || mid < 6.5) {
				discard;
			}
			// A smudge has no depth of its own; B (masked off) keeps the terrain's key, so the AO goes in A's low bits.
			gl_FragDepth = 1.0;
			gl_FragData[0] = vec4(mt.rg, 0.0, (224.0 + floor(floor(mt.b * 255.0 + 0.5) / 16.0)) / 255.0);
			return;
		} else if (!((mid > 1.5 && mid < 2.5) || (!frame_blend && mid > 3.5 && mid < 4.5))) {
			discard;
		}
		gl_FragDepth = clamp((Sprite_Depth(first, local, p2, p3, p4, apron_key) + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = mt;
		return;
	}

	// The level row. Parity: the CPU's integer band. True colour: the band before rounding,
	// with the alpha buffer value itself taken between its two neighbouring columns.
	float lit_row = u_spriteLut.y;
	float band_f = p4.z;
	if (p1.x > 0.5) {
		float vrow = (p2.y * 256.0 + p2.x + 0.5) * u_spriteLut.z;
		if (true_colour > 0.5) {
			float lv = texture2DLod(s_lightRt, light_uv, 0.0).r;
			float a = clamp(lv * 127.0, 0.0, 255.0);
			float a0 = floor(a);
			float a1 = min(a0 + 1.0, 255.0);
			float b0 = texture2DLod(s_bandRemap, vec2((a0 + 0.5) / 256.0, vrow), 0.0).r;
			float b1 = texture2DLod(s_bandRemap, vec2((a1 + 0.5) / 256.0, vrow), 0.0).r;
			band_f = mix(b0, b1, a - a0);
		} else {
			float alpha_byte = Alpha_At(light_uv);
			band_f = floor(texture2DLod(s_bandRemap, vec2((alpha_byte + 0.5) / 256.0, vrow), 0.0).r * 255.0 + 0.5);
		}
		lit_row = band_f;
	}

	float p6_em = (true_colour > 0.5 && p1.y < 0.5 && (fxk < 0.5 || (fxk > 10.5 && fxk < 12.5)) && is_vtc < 0.5) ? Sprite_Data(first, 6.0).z : 0.0;
	if (is_tc > 0.5 && p4.w != 0.0 && abs(p4.w) < 1.5) {
		p6_em = 0.0;	// The direction of the light at a unit.
	}
	float dark_lamps = (p6_em < -0.5) ? 1.0 : 0.0;
	// The glow of a TC32 picture: 8 more for pure neon (FF_NEON), 4 more for lit window panes (FF_PANES), 2 more for a lamp frame; whole without a level.
	float tc_neon = (is_tc > 0.5) ? step(7.5, p6_em) : 0.0;
	float tc_em_rem = p6_em - 8.0 * tc_neon;
	float tc_panes = (is_tc > 0.5) ? step(3.5, tc_em_rem) : 0.0;
	float tc_lamp = (is_tc > 0.5) ? step(1.5, tc_em_rem - 4.0 * tc_panes) : 0.0;
	float tc_level = (is_tc > 0.5 && p6_em > 0.0) ? tc_em_rem - 4.0 * tc_panes - 2.0 * tc_lamp : 1.0;
	float tc_lost = 0.0;		// What the cell's darkness takes from the art.
	// An animal's own light (gpusprite.h GpuSprite_Set_Glow): the lift and the code (0 none).
	vec4 glow_code = vec4(0.0, 0.0, 0.0, 0.0);
	float glow_keep = 1.0;	// Share of the sun's ratio and a cliff's shadow the pixel takes.
	if (is_tc > 0.5 && p1.y < 0.5) {
		glow_code = Sprite_Data(first, 14.0);
		glow_code.w -= 256.0 * step(256.0, glow_code.w);	// The material pass alone asks for that.
		// Texel 6 holds the light's direction there when the unit is lit (gpusprite.cpp, Emit_Tc_Record).
		if (glow_code.w > 0.5 || Sprite_Data(first, 7.0).a > 0.5) {
			dark_lamps = 0.0;
		}
	}

	vec3 color;
	vec4 roof_tex = vec4(0.0, 0.0, 0.0, 0.0);		// A true-colour texel before its light, a = 1; an 8-bit pixel leaves it 0.
	float wx_cell_lit = clamp(band_f / max(u_spriteLut.y, 1.0), 0.0, 1.15);
	if (is_tc > 0.5) {
		// TcShade: accent mixes the house ramp (looked up by integer luma) into the art colour,
		// emissive moves each channel's scale toward the intensity scale, then colour x scale,
		// capped at full. The level scales are interpolated like the paletted rows.
		float r0 = floor(band_f);
		float r1 = min(r0 + 1.0, 255.0);
		float scale_v = (p0.z + 1.5) * u_spriteTc.y;
		vec4 s0 = texture2DLod(s_tcLight, vec2((r0 + 0.5) / 256.0, scale_v), 0.0);
		vec4 s1 = texture2DLod(s_tcLight, vec2((r1 + 0.5) / 256.0, scale_v), 0.0);
		vec4 s = mix(s0, s1, band_f - r0);
		wx_cell_lit = clamp(dot(s.rgb, vec3(0.299, 0.587, 0.114)), 0.0, 1.15);
		vec3 base = (p1.w < -1.5) ? Day_Lift(tc_rgba.rgb, u_spriteWx[10]) : tc_rgba.rgb;
		if (tc_aux.r > 0.0) {
			vec3 c8 = floor(tc_rgba.rgb * 255.0 + 0.5);
			float luma = floor((299.0 * c8.r + 587.0 * c8.g + 114.0 * c8.b) / 1000.0);
			vec3 ramp = texture2DLod(s_tcLight, vec2((luma + 0.5) / 256.0, (p0.z + 0.5) * u_spriteTc.y), 0.0).rgb;
			base = mix(base, ramp, tc_aux.r);
		}
		vec3 sc = mix(s.rgb, vec3(s.a, s.a, s.a), tc_aux.g);
		vec3 lift = vec3(0.0, 0.0, 0.0);
		if (glow_code.w > 0.5) {
			float code = floor((glow_code.w - 1.0) * 0.25);
			float em = tc_aux.g * (glow_code.w - 1.0 - 4.0 * code);
			sc = max(mix(s.rgb, vec3(s.a, s.a, s.a), min(em, 1.0)), vec3(em, em, em));
			lift = glow_code.rgb * em;
			glow_keep = 1.0 - min(em, 1.0) * code / 63.0;
		} else if (dark_lamps > 0.5) {
			sc = s.rgb * mix(vec3(1.0, 1.0, 1.0), vec3(0.45, 0.45, 0.45), tc_aux.g);
		} else if (u_spriteTc.w > 0.5) {
			// Light pass frames: the emissive mask holds the art's own brightness, however dark the cell.
			sc = max(sc, vec3(1.0, 1.0, 1.0) * (tc_aux.g * tc_level));
		}
		tc_lost = 1.0 - clamp((s.r + s.g + s.b) / 3.0, 0.0, 1.0);
		color = min(base * sc + lift, vec3(1.0, 1.0, 1.0));
		roof_tex = vec4(base, 1.0);
	} else {
		float row0 = floor(lit_row);
		vec2 lut_uv = Lut_Uv(p0.z, row0, pal_idx);
		color = texture2DLod(s_spriteLut, lut_uv, 0.0).rgb;
		float frac_row = lit_row - row0;
		if (true_colour > 0.5 && frac_row > 0.0) {
			vec2 lut_uv1 = vec2(lut_uv.x, lut_uv.y + u_spriteLut.x);
			color = mix(color, texture2DLod(s_spriteLut, lut_uv1, 0.0).rgb, frac_row);
		}
		if (dark_lamps > 0.5 && pal_idx > 239.5 && pal_idx < 254.5) {
			color *= clamp(lit_row / max(u_spriteLut.y, 1.0), 0.15, 1.0) * 0.45;
		}
				// The voxel's light, which the VPL row would have folded into the index: the drawer's
		// colour (house remap, tint, level) scaled smoothly, capped at full as the VPL caps it.
		if (is_vtc > 0.5) {
			vec3 vsh = vec3(vshade, vshade, vshade);
			if (true_colour > 0.5 && u_spriteSun[8].y > 0.5 && vnormal > 0.5 && vnormal < 225.5) {
				// Sun shading: the voxel's key light (the sun's direction) at the sun's contrast and colour.
				vsh = u_spriteSun[8].x + (vshade - u_spriteSun[8].x) * u_spriteSun[1].w * u_spriteSun[2].rgb;
			}
			color = min(color * vsh, vec3(1.0, 1.0, 1.0));
			if (u_spriteWx[9].w > 0.01) {
				color = Sprite_Soft_Clip(color);
			}
			if (true_colour > 0.5 && p0.w < -0.5 && u_spriteVoxHi.x > 1.5 && u_spriteVoxHi.x < 2.5) {
				float hm = -p0.w - 1.0;
				float hrow = floor((hm + 0.5) / 4096.0);
				// The texel the 1x read took (a sprite effect may leave sloc between pixels), then its 2 x 2 block.
				vec2 hbase = vec2(hm - hrow * 4096.0, hrow) + floor(sloc + 0.5) * u_spriteVoxHi.x;
				vec3 hsum = vec3(0.0, 0.0, 0.0);
				float hcount = 0.0;
				for (int hy = 0; hy < 2; hy++) {
					for (int hx = 0; hx < 2; hx++) {
						{
							vec4 ht = texture2DLod(s_voxHi, (hbase + vec2(float(hx), float(hy)) + 0.5) * u_spriteVoxHi.yz, 0.0);
							float hidx = floor(ht.r * 255.0 + 0.5);
							if (hidx > 0.5) {
								float hshade = (floor(ht.g * 255.0 + 0.5) * 256.0 + floor(ht.b * 255.0 + 0.5)) / 8192.0;
								float hnormal = floor(ht.a * 255.0 + 0.5);
								vec2 huv = vec2(Lut_Uv(p0.z, row0, hidx).x, lut_uv.y);
								vec3 hc = texture2DLod(s_spriteLut, huv, 0.0).rgb;
								if (frac_row > 0.0) {
									hc = mix(hc, texture2DLod(s_spriteLut, vec2(huv.x, huv.y + u_spriteLut.x), 0.0).rgb, frac_row);
								}
								vec3 hsh = vec3(hshade, hshade, hshade);
								if (u_spriteSun[8].y > 0.5 && hnormal > 0.5 && hnormal < 225.5) {
									hsh = u_spriteSun[8].x + (hshade - u_spriteSun[8].x) * u_spriteSun[1].w * u_spriteSun[2].rgb;
								}
								hsum += min(hc * hsh, vec3(1.0, 1.0, 1.0));
								hcount += 1.0;
							}
						}
					}
				}
				// A block with nothing drawn (the 1x image's pinhole fill took a texel the larger image has not) keeps the 1x colour.
				if (hcount > 0.5) {
					color = hsum / hcount;
				}
			}
		}
	}

	// A tunnel roof is lit, shaded and grounded per pixel as the plateau it lies on (tunnelroof.sh). An HD one's crop begins
	// elsewhere than the 8-bit frame, whose pixels the roof's lines are in: p6.xy leads from one to the other.
	if (p4.w > 1.5 && true_colour > 0.5 && u_spriteRoof[0].x > 0.5 && p1.x > 0.5 && is_vtc < 0.5) {
		color = Roof_Colour(p4.w, pal_idx, roof_tex, p0.z, p2.y, texture2DLod(s_lightRt, light_uv, 0.0).r, floor(fx_tp) + 0.5,
			local + 0.5 + roof_tex.a * Sprite_Data(first, 6.0).xy);
	}

	/*
	 * Weather on surfaces: opaque images of uncloaked vehicles, structures, bibs, walls, bridges
	 * and structural building anims (fxk == 0, 7 dome, 11/12 frame-blend radar). Normal/AO/emissive
	 * maps from s_spriteMat refine flat roofs, bevels, and vertical frost relative to u_spriteWx[1].z;
	 * horizontal bibs/bridge decks force flat_pad; structure heat melts snow and dries strong fire.
	 */
	bool wx_fx_ok = fxk < 0.5 || (fxk > 6.5 && fxk < 7.5) || (fxk > 10.5 && fxk < 12.5);
	bool tc_zshape = is_tc > 0.5 && p2.z > 0.5;		// A TC32 structure's body: its paint has the light of day in it, so its maps serve the material pass alone.
	if (true_colour > 0.5 && u_spriteWx[1].w > 0.0 && p1.y < 0.5 && wx_fx_ok) {
		vec4 p8 = Sprite_Data(first, 8.0);
		vec4 p12w = Sprite_Data(first, 12.0);
		float wx_code = floor(p12w.w + 0.5);
		bool wx_on = wx_code > 0.5 || (fxk < 0.5 && p8.x > 0.5);
		if (wx_on) {
			float house = (pal_idx > 15.5 && pal_idx < 31.5) ? 1.0 : 0.0;
			if (is_tc > 0.5) {
				house = max(tc_aux.r, tc_aux.g);
			}
			float ion_tag = (fxk < 0.5 && p8.x > 0.5) ? floor(p8.x + 0.5) : 1.0;
			float films = (wx_code > 0.5 || ion_tag < 262144.0) ? 1.0 : 0.0;
			float wx_no_snow = (wx_code > 0.5) ? step(1023.5, wx_code) : 0.0;
			float wx_base = wx_code - 1024.0 * wx_no_snow;
			float wx_hq = clamp(floor(wx_base * 0.25), 0.0, 255.0);
			float wx_heat = (wx_code > 0.5) ? (wx_hq / 255.0) : 0.0;
			float wx_flat = (wx_code > 0.5) ? step(2.5, wx_base - 4.0 * wx_hq) : 0.0;
			float film = 1.0 - house * u_spriteWx[4].z;

			float row = 0.5;
			if (p12w.z > 0.5) {
				float wz = floor(p12w.z + 0.5);
				float wh = max(floor(wz / 4096.0), 1.0);
				float wdy = (wz - wh * 4096.0) - 2048.0;
				row = clamp(1.0 - (local.y + wdy) / wh, 0.0, 1.0);
			} else if (fxk < 0.5) {
				row = clamp(1.0 - (local.y + p8.y) * p8.z, 0.0, 1.0);
			}
			float up = smoothstep(u_spriteWx[5].x, u_spriteWx[5].y, row) * u_spriteWx[4].w;

			float mat_ao = 1.0;
			float mat_spec = 0.5;
			float mat_emis = 0.0;
			bool has_mat = false;
			if (is_vtc < 0.5 && !tc_zshape && u_spriteUnit[2].y > 0.5) {
				vec2 muv_w = Map_Uv(first, p0.xy, sloc, is_tc);
				vec4 mtw = (muv_w.x > 0.0) ? texture2DLod(s_spriteMat, muv_w, 0.0) : vec4(0.0, 0.0, 0.0, 0.0);
				vec4 mbw = floor(mtw * 255.0 + 0.5);
				float mid = floor(mbw.a / 32.0);
				if ((mid > 1.5 && mid < 2.5) || (mid > 3.5 && mid < 4.5) || (mid > 5.5 && mid < 6.5)) {
					has_mat = true;
					mat_ao = floor(mbw.b / 16.0) / 15.0;
					mat_spec = (mbw.b - 16.0 * floor(mbw.b / 16.0)) / 15.0;
					mat_emis = (mbw.a - mid * 32.0) / 31.0;
					vec2 mnxy = (mbw.rg - 128.0) / 127.0;
					float mnz = sqrt(clamp(1.0 - dot(mnxy, mnxy), 0.0, 1.0));
					float wn_up = mnxy.y * u_spriteWx[1].y + mnz * u_spriteWx[1].z;
					float ao_shelter = smoothstep(0.35, 0.95, mat_ao);
					if (wx_flat > 0.5) {
						float pad_slope = smoothstep(u_spriteWx[1].z - 0.25, u_spriteWx[1].z + 0.25, wn_up);
						up = mix(0.82, 1.0, pad_slope) * mix(0.45, 1.0, ao_shelter);
					} else {
						float roof_up = smoothstep(0.35, 0.85, row) * smoothstep(u_spriteWx[1].z - 0.16, u_spriteWx[1].z + 0.08, wn_up);
						float bevel_up = smoothstep(u_spriteWx[1].z + 0.04, u_spriteWx[1].z + 0.32, wn_up) * smoothstep(0.08, 0.35, row);
						float wall_frost = 0.07 * smoothstep(u_spriteWx[1].z - 0.22, u_spriteWx[1].z + 0.10, wn_up);
						up = max(max(roof_up, bevel_up), wall_frost) * mix(0.25, 1.0, ao_shelter);
					}
				}
			}
			if (wx_flat > 0.5 && !has_mat) {
				up = 0.92;
			}
			if (is_vtc > 0.5 && vnormal > 0.5 && vnormal < 225.5) {
				vec3 wn = Decode_Normal(vnormal);
				up = smoothstep(u_spriteWx[3].y, u_spriteWx[3].z, wn.y * u_spriteWx[1].y + wn.z * u_spriteWx[1].z);
			}
			float amb = min(u_spriteWx[1].w, wx_cell_lit);
			float lum = dot(color, vec3(0.299, 0.587, 0.114));
			float lit_level = amb * (0.55 + 0.45 * clamp(2.0 * lum / max(amb, 0.05), 0.0, 1.0));

			float snow_heat = clamp(1.0 - wx_heat * 1.5, 0.0, 1.0);
			float wet_dry = 1.0 - smoothstep(0.45, 0.90, wx_heat);
			float sheen_mod = has_mat ? (mix(0.65, 1.35, mat_spec) * mix(0.35, 1.0, mat_ao)) : 1.0;

			float pal_emis = (is_tc < 0.5 && is_vtc < 0.5 && pal_idx > 239.5 && pal_idx < 254.5) ? 1.0 : 0.0;
			float m_emis = (has_mat && mat_emis > 0.08) ? smoothstep(0.08, 0.30, mat_emis) : 0.0;
			float tc_emis = (is_tc > 0.5 && tc_aux.g > 0.08) ? smoothstep(0.08, 0.30, tc_aux.g) : 0.0;
			float dome_glass = (fxk > 6.5 && fxk < 7.5) ? Fx_Dome_Glass(pal_idx, local, p8) : 0.0;
			float no_snow = clamp(max(max(pal_emis, m_emis), max(max(tc_emis, dome_glass), wx_no_snow)), 0.0, 1.0);

			// Wet: bridge decks (wx_flat && wx_no_snow) match terrain paved roads' world-locked wet puddle sheen;
			// other weathered surfaces get a subtle darkening, richer chroma, and upward cool sky sheen.
			if (wx_flat > 0.5 && wx_no_snow > 0.5) {
				float pw = u_spriteWx[0].x * wet_dry;
				vec2 pfrag = floor(fx_tp);
				vec2 ppx = pfrag + u_spriteFx[6].yz;
				color = max(mix(vec3(lum, lum, lum), color, 1.0 + 0.18 * pw), vec3(0.0, 0.0, 0.0)) * (1.0 - 0.10 * pw);
				vec2 pq = ppx * 0.045;
				float puddle = 0.5 + 0.25 * (sin(pq.x + 1.7 * sin(pq.y * 0.7)) + sin(pq.y * 1.3 - 1.3 * sin(pq.x * 0.9)));
				float pfilm = pw * mix(0.35, 1.0, smoothstep(0.45, 0.75, puddle));
				color = min(color + vec3(0.80, 0.88, 1.0) * (lum * pfilm * (0.16 + 0.03 * u_spriteWx[0].w)), vec3(1.0, 1.0, 1.0));
			} else {
				float wet = u_spriteWx[0].x * film * films * wet_dry;
				color = max(mix(vec3(lum, lum, lum), color, 1.0 + u_spriteWx[2].y * wet), vec3(0.0, 0.0, 0.0)) * (1.0 - u_spriteWx[2].x * wet);
				float flick = 1.0 + u_spriteWx[2].w * u_spriteWx[0].w * sin(local.x * 1.7 + local.y * 2.3 + u_spriteWx[1].x * 0.9);
				color += vec3(0.80, 0.88, 1.0) * (u_spriteWx[2].z * wet * up * sheen_mod * lit_level * flick);
			}

			// Dust: a tan film, thicker on what faces up.
			float dust = u_spriteWx[0].z * u_spriteWx[4].x * film * films * mix(u_spriteWx[4].y, 1.0, up) * (1.0 - 0.65 * no_snow);
			color = mix(color, u_spriteWx[7].rgb * lit_level, dust);

			// Snow: a dusting on what faces up, a little uneven, melted by structure heat and kept off lights/dome glass.
			float grain = fract(sin(dot(local, vec2(12.9898, 78.233))) * 43758.5453);
			float snow = u_spriteWx[0].y * u_spriteWx[3].x * film * films * up * snow_heat * (1.0 - no_snow) * (1.0 - u_spriteWx[3].w * grain);
			color = mix(color, u_spriteWx[6].rgb * lit_level, snow);

			/*
			 * Ion storm charge: nothing at all most of the time. While the object's crackle runs (ioncharge.h: its strength
			 * and seed ride in this texel's x as 1 + 2 level + 512 seed) a short hair-thin jagged spark, white with a faint
			 * pale blue glow, shows at a point the seed picks (two on a large image), never longer than 24 pixels or than
			 * half the image's smaller side (ioncharge.h Arc_Half_Length), and a few scattered pieces of the image's edge
			 * light up. Arcs and pieces are re-drawn 24 times a second; all of it is
			 * strongest on metal. Metal from the baked spec of structures and objects, the whole hull
			 * of a voxel vehicle, a fixed share elsewhere. House colour keeps most of itself through film.
			 */
			float ion_code = (fxk < 0.5 && p8.x > 0.5) ? (ion_tag - (1.0 - films) * 262144.0) : 0.0;
			if (fxk < 0.5 && u_spriteWx[8].x > 0.0 && ion_code > 1.5) {
				float ion_v = floor((ion_code - 1.0) / 2.0);
				float ion_seed = floor(ion_v / 256.0);
				float ion_level = (ion_v - ion_seed * 256.0) / 255.0;
				ion_seed = ion_seed / 255.0;
				float metal = u_spriteWx[8].w;
				if (is_vtc > 0.5) {
					metal = 0.55 + 0.35 * up;
				} else if (is_tc < 0.5 && u_spriteUnit[2].y > 0.5) {
					vec4 mr = floor(texture2DLod(s_spriteMat, (p0.xy + sloc + 0.5) * u_spriteLut.w, 0.0) * 255.0 + 0.5);
					float mid = floor(mr.a / 32.0);
					if (mid > 1.5 && mid < 4.5) {
						metal = 0.15 + 0.85 * (mr.b - 16.0 * floor(mr.b / 16.0)) / 15.0;
					}
				}
				metal = (0.35 + 0.65 * metal) * film;
				float jit = mod(floor(u_spriteWx[8].z * 24.0), 512.0) + ion_seed * 97.0;
				vec2 isz = vec2(48.0, 48.0);
				float isz_code = floor(p8.w + 0.5);
				if (isz_code > 0.5) {
					float isz_h = floor(isz_code / 4096.0);
					isz = vec2(isz_code - isz_h * 4096.0, isz_h);
				}
				// The arcs: jagged lines through points of the image, their bends re-drawn each step, each with a narrow glow.
				float reach = clamp(0.25 * min(isz.x, isz.y), 3.0, 12.0);
				float bend = clamp(0.30 * reach, 1.0, 3.0);
				float arcs = (max(isz.x, isz.y) > 72.0) ? 2.0 : 1.0;
				float arc = 0.0;
				float arc_glow = 0.0;
				for (int ai = 0; ai < 2; ai++) {
					float fa = float(ai);
					float arc_on = step(fa + 0.5, arcs);
					vec2 arc_c = isz * (vec2(0.25, 0.25) + 0.5 * vec2(fract(ion_seed * 7.31 + 0.13 + fa * 0.37), fract(ion_seed * 3.17 + 0.71 + fa * 0.59)));
					float arc_a = 6.2832 * fract(ion_seed * 5.77 + fa * 0.31) + (fract(sin((jit + fa * 17.0) * 12.9898) * 43758.5453) - 0.5) * 0.8;
					vec2 arc_d = vec2(cos(arc_a), sin(arc_a));
					vec2 arc_r = local - arc_c;
					float along = dot(arc_r, arc_d);
					float knot = floor(along / 3.0);
					precise float knot1 = knot + 1.0;
					precise float z0 = fract(sin((knot + jit * 7.0 + fa * 53.0) * 91.3458) * 47453.5453) - 0.5;
					precise float z1 = fract(sin((knot1 + jit * 7.0 + fa * 53.0) * 91.3458) * 47453.5453) - 0.5;
					float zig = mix(z0, z1, along / 3.0 - knot) * bend * (1.0 - smoothstep(0.5 * reach, reach, abs(along)));
					float across = abs(dot(arc_r, vec2(-arc_d.y, arc_d.x)) - zig);
					float ends = 1.0 - smoothstep(0.7 * reach, reach, abs(along));
					arc = max(arc, (1.0 - smoothstep(0.30, 0.85, across)) * ends * arc_on);
					arc_glow = max(arc_glow, (1.0 - smoothstep(0.5, 2.0, across)) * ends * arc_on);
				}
				// The edge: the pixel where the image ends, lit in a few scattered three pixel pieces.
				float edge = 0.0;
				if (isz_code > 0.5) {
					vec2 edge_at = is_tc > 1.5 ? local + 0.5 : local;
					float cov1 = Hidden_Cover(edge_at + vec2(1.0, 0.0), isz, p0.xy, is_tc, is_vtc) + Hidden_Cover(edge_at - vec2(1.0, 0.0), isz, p0.xy, is_tc, is_vtc)
						+ Hidden_Cover(edge_at + vec2(0.0, 1.0), isz, p0.xy, is_tc, is_vtc) + Hidden_Cover(edge_at - vec2(0.0, 1.0), isz, p0.xy, is_tc, is_vtc);
					float cov2 = Hidden_Cover(edge_at + vec2(2.0, 0.0), isz, p0.xy, is_tc, is_vtc) + Hidden_Cover(edge_at - vec2(2.0, 0.0), isz, p0.xy, is_tc, is_vtc)
						+ Hidden_Cover(edge_at + vec2(0.0, 2.0), isz, p0.xy, is_tc, is_vtc) + Hidden_Cover(edge_at - vec2(0.0, 2.0), isz, p0.xy, is_tc, is_vtc);
					float rim = max(step(0.5, 4.0 - cov1), 0.3 * step(0.5, 4.0 - cov2));
					float piece = fract(sin(dot(floor(local / 3.0) + vec2(jit, jit * 0.37), vec2(12.9898, 78.233))) * 43758.5453);
					edge = rim * step(0.93, piece);
				}
				// White with a faint pale blue glow: the storm's green-to-amber cast is drawn over it later, and it must still read as a spark.
				vec3 ion_rgb = mix(vec3(0.80, 0.90, 1.0), u_spriteWx[9].rgb, 0.08);
				vec3 ion_core = mix(ion_rgb, vec3(1.0, 1.0, 1.0), 0.90);
				color += (ion_level * metal) * (u_spriteWx[8].y * (ion_core * arc + ion_rgb * (0.12 * arc_glow)) + u_spriteWx[11].x * ion_rgb * edge);
			}

			color = clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		}
	}

	// Bridge build-in (damagefx.cpp Build_Waiting): a restored segment waiting for its turn has the thirteenth texel's y set;
	// its deck and shadow are not drawn until it appears whole.
	if (true_colour > 0.5) {
		vec4 p12b = Sprite_Data(first, 12.0);
		if (p12b.y > 0.5) {
			discard;
		}
	}

	// Damage look: opaque images of objects tagged by damagefx.cpp (all zero on any other record).
	if (true_colour > 0.5 && p1.y < 0.5) {
		vec4 p9 = Sprite_Data(first, 9.0);
		vec4 p10 = Sprite_Data(first, 10.0);
		vec4 p11d = Sprite_Data(first, 11.0);
		if (p9.x > 0.0 || p10.w > 0.0 || p11d.y < -0.5) {
			float dh = (pal_idx > 15.5 && pal_idx < 31.5) ? 1.0 : 0.0;
			if (is_tc > 0.5) {
				dh = tc_aux.r;
			}
			vec2 dpx = vec2(v_texcoord1.x, (u_spriteParams.z > 0.5) ? 1.0 - v_texcoord1.y : v_texcoord1.y) / max(u_spriteParams.xy, vec2(1.0e-6, 1.0e-6));
			float dmetal = 0.4;
			if (floor(p9.y) > 1.5 && u_spriteUnit[2].y > 0.5 && is_vtc < 0.5) {
				vec2 duv = Map_Uv(first, p0.xy, sloc, is_tc);
				if (tc_zshape) {
					dmetal = 0.0;
				} else if (duv.x > 0.0) {
					dmetal = floor(texture2DLod(s_spriteMat, duv, 0.0).b * 255.0 + 0.5);
					dmetal = (dmetal - 16.0 * floor(dmetal / 16.0)) / 15.0;
				}
			}
			if (floor(p9.y) > 6.5) {
				float bseed = p9.y - floor(p9.y);
				color = Burn_Tree(color, dpx - p9.zw, bseed, p9, p10, u_spriteFx[0].x / 15.0);
			} else {
				color = Damage_Colour(color, dh, dpx, p9, p10, p11d, dmetal, u_spriteFx[0].x / 15.0);
			}
		}
	}

	// Blue-Zone Tiberium fallout patina (quarantine.h, GpuSprite_Set_Tiberium_Fallout):
	// Opaque structures standing within FALLOUT_REACH cells of live Tiberium receive grounded
	// lower-story volcanic-ash dust, damp mineral-leach ground skirt, vertical rain-runoff
	// streaks, and restrained base-crevice mineral efflorescence (species-aware Riparius vs Vinifera).
	// Texel 14 carries (intensity, blue_share, packed_rows, -1.0f sentinel); clean blocks skip cleanly.
	if (true_colour > 0.5 && p1.y < 0.5 && is_vtc < 0.5 && wx_fx_ok) {
		vec4 p14f = Sprite_Data(first, 14.0);
		if (p14f.w < -0.5 && p14f.x > 0.005) {
			float f = clamp(p14f.x, 0.0, 1.0);
			float blue_s = clamp(p14f.y, 0.0, 1.0);
			float fz = floor(p14f.z + 0.5);
			float fh = max(floor(fz / 4096.0), 1.0);
			float fdy = (fz - fh * 4096.0) - 2048.0;
			// row: 0.0 at ground foundation, 1.0 at roof top.
			float row = clamp(1.0 - (local.y + fdy) / fh, 0.0, 1.0);

			float f_house = (pal_idx > 15.5 && pal_idx < 31.5) ? 1.0 : 0.0;
			float f_emis = (is_tc < 0.5 && pal_idx > 239.5 && pal_idx < 254.5) ? 1.0 : 0.0;
			if (is_tc > 0.5) {
				f_house = tc_aux.r;
				f_emis = smoothstep(0.08, 0.35, tc_aux.g);
			}
			float f_ao = 1.0;
			if (u_spriteUnit[2].y > 0.5) {
				vec2 fuv = Map_Uv(first, p0.xy, sloc, is_tc);
				if (fuv.x > 0.0) {
					vec4 fmt = floor(texture2DLod(s_spriteMat, fuv, 0.0) * 255.0 + 0.5);
					float fid = floor(fmt.a / 32.0);
					if (fid > 1.5 && fid < 2.5) {
						f_ao = floor(fmt.b / 16.0) / 15.0;
					}
				}
			}
			float keep = (1.0 - 0.35 * f_house) * (1.0 - 0.85 * f_emis);
			float lum = dot(color, vec3(0.299, 0.587, 0.114));
			float lit_k = clamp(wx_cell_lit, 0.12, 1.05);

			// World-locked multi-scale particulate & leaching fields so patina never swims on scroll.
			float blot = 0.62 * Dmg_Noise(fx_mp / 26.0 + vec2(3.1, 7.4)) + 0.38 * Dmg_Noise(fx_mp / 10.5 + vec2(19.2, 4.7));
			float streak = Dmg_Noise(vec2(fx_mp.x * 0.26, fx_mp.y * 0.045) + vec2(11.3, 2.7));
			float crevice = 1.0 - f_ao;

			// 1) Desaturated volcanic-ash particulate veil across lower & mid facade.
			float lower_fade = 1.0 - smoothstep(0.18, 0.88, row);
			float ash_desat = f * keep * (0.20 + 0.32 * lower_fade) * (0.72 + 0.45 * blot);
			color = mix(color, vec3(lum, lum, lum), clamp(ash_desat, 0.0, 0.62));
			vec3 ash_tone = mix(vec3(0.35, 0.36, 0.33), vec3(0.32, 0.35, 0.39), blue_s) * (0.52 + 0.72 * lum) * lit_k;
			float ash_dust = f * keep * (0.14 + 0.28 * lower_fade + 0.14 * crevice) * smoothstep(0.22, 0.82, blot);
			color = mix(color, ash_tone, clamp(ash_dust, 0.0, 0.48));

			// 2) Vertical acid-rain / mineral runoff darkening under ledges & sills.
			float run_m = smoothstep(0.50, 0.84, streak) * (0.35 + 0.65 * lower_fade) * f * keep;
			color *= 1.0 - 0.24 * run_m;

			// 3) Dark damp mineral-leach ground skirt rooting the foundation into contaminated ground.
			float skirt = (1.0 - smoothstep(0.02, 0.34 + 0.16 * blot, row)) * f * keep;
			vec3 leach_dark = mix(vec3(0.14, 0.155, 0.14), vec3(0.12, 0.145, 0.175), blue_s) * (0.45 + 0.75 * lum) * lit_k;
			color *= 1.0 - 0.34 * skirt;
			color = mix(color, leach_dark, clamp(skirt * 0.44, 0.0, 0.44));

			// 4) Restrained hairline base mineral efflorescence / seepage crust strictly in lowest 24% & crevices.
			float ridge = 1.0 - abs(2.0 * Dmg_Noise(fx_mp / 6.5 + vec2(41.7, 13.3)) - 1.0);
			float rime_band = (1.0 - smoothstep(0.00, 0.24 + 0.08 * blot, row)) * smoothstep(0.62, 0.90, ridge + 0.25 * crevice);
			float rime = rime_band * smoothstep(0.30, 0.90, f) * keep;
			vec3 mineral = mix(vec3(0.26, 0.38, 0.28), vec3(0.22, 0.33, 0.44), blue_s) * (0.55 + 0.65 * lum) * lit_k;
			color = mix(color, mineral, clamp(rime * 0.42, 0.0, 0.36));
			color = clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		}
	}

	/*
	 * Building glow: an opaque structure pixel with a baked emissive value keeps the art colour the cell's
	 * darkness would take from it, by emissive x strength x the building's level x the darkness (the scene's,
	 * or this cell's own where it is darker than the unlit art), and shines a little brighter than the art.
	 * Daylight, an unlit building and a pixel without emissive change nothing.
	 */
	float sun_share = glow_keep;		// Share of the sun's ratio a pixel takes: a glowing window or lamp is its own light.
	if (true_colour > 0.5 && u_spriteUnit[2].z > 0.0 && u_spriteUnit[2].y > 0.5 && is_tc < 0.5 && is_vtc < 0.5 && p1.y < 0.5 && (fxk < 0.5 || (fxk > 10.5 && fxk < 12.5))) {
		vec4 me = texture2DLod(s_spriteMat, (p0.xy + sloc + 0.5) * u_spriteLut.w, 0.0);
		float me_a = floor(me.a * 255.0 + 0.5);
		float me_id = floor(me_a / 32.0);
		float em = (me_a - me_id * 32.0) / 31.0;
		bool is_struct = me_id > 1.5 && me_id < 2.5;
		bool is_object = me_id > 3.5 && me_id < 4.5;
		float em_level = is_struct ? p6_em : (is_object ? 1.0 : 0.0);
		float em_lamp = is_struct ? step(1.5, em_level) : 0.0;		// A building animation's lamp frame (gpusprite.cpp adds 2).
		em_level -= 2.0 * em_lamp;
		if (em > 0.0 && em_level > 0.0 && (is_struct || is_object)) {
			vec3 neutral = texture2DLod(s_spriteLut, Lut_Uv(p0.z, u_spriteLut.y, pal_idx), 0.0).rgb;
			float lost = 1.0 - clamp((color.r + color.g + color.b) / max(neutral.r + neutral.g + neutral.b, 0.01), 0.0, 1.0);
			float dark = max(max(u_spriteUnit[2].w, em_lamp * u_spriteUnit[3].w), smoothstep(u_spriteUnit[3].x, u_spriteUnit[3].y, lost));
			float glow = clamp(em * u_spriteUnit[2].z * em_level * dark, 0.0, 1.0);
			color = mix(color, max(color, neutral), glow);
			color = min(color * (1.0 + u_spriteUnit[3].z * (1.0 + 2.0 * em_lamp) * glow), vec3(1.0, 1.0, 1.0));
			sun_share = 1.0 - glow;
		}
	} else if (is_tc > 0.5 && p6_em > 0.0 && tc_aux.g > 0.0 && u_spriteUnit[2].z > 0.0) {
		/*
		 * The glow of a TC32 structure, which holds its art's colour already (above): the same slight lift in the dark. In a picture whose glow marks
		 * lit window panes the art shows the glass dark, so a pane takes the light behind it instead: warm, weaker on the bars of the window, and
		 * rising with the glow from nothing, so that no faint edge jumps to a third of it. Art that is light itself is a lamp and keeps its colour.
		 */
		float dark = max(u_spriteUnit[2].w, smoothstep(u_spriteUnit[3].x, u_spriteUnit[3].y, tc_lost));
		float glow = clamp(tc_aux.g * u_spriteUnit[2].z * tc_level * dark, 0.0, 1.0);
		color = min(color * (1.0 + u_spriteUnit[3].z * (1.0 + 2.0 * tc_lamp) * glow), vec3(1.0, 1.0, 1.0));
		sun_share = 1.0 - glow;
		if (tc_panes > 0.5 || tc_neon > 0.5) {
			float chroma = max(tc_rgba.r, max(tc_rgba.g, tc_rgba.b)) - min(tc_rgba.r, min(tc_rgba.g, tc_rgba.b));
			float neon_mask = max(tc_neon, smoothstep(0.14, 0.24, chroma));
			if (tc_panes > 0.5) {
				float lum = dot(tc_rgba.rgb, vec3(0.299, 0.587, 0.114));
				vec3 pane = u_spriteUnit[4].rgb * (mix(u_spriteUnit[4].w, 1.0, tc_aux.g) * mix(u_spriteUnit[5].x, 1.0, clamp(lum / u_spriteUnit[5].y, 0.0, 1.0)));
				float share = smoothstep(0.0, 0.25, tc_aux.g) * clamp(tc_level * dark, 0.0, 1.0)
					* (1.0 - clamp((lum - u_spriteUnit[5].z) / (u_spriteUnit[5].w - u_spriteUnit[5].z), 0.0, 1.0))
					* (1.0 - neon_mask);
				color = mix(color, pane, share);
				sun_share = min(sun_share, 1.0 - share);
			}
			if (neon_mask > 0.0) {
				vec3 neon_col = min(tc_rgba.rgb * (1.0 + 0.28 * glow), vec3(1.0, 1.0, 1.0));
				float n_share = neon_mask * glow;
				color = mix(color, max(color, neon_col), n_share);
				sun_share = min(sun_share, 1.0 - n_share);
			}
		}
	}

	// Sun shading (u_spriteSun), after the glow (which measures the cell's darkness on the unshaded colour) and before
	// the per-object light: opaque 8-bit and TC32 images with a baked texel or 1x GpuDepth relief micro-normal.
	// The fiend's effect (kind 6) only recolours, so the texel at sloc is still its own.
	bool sun_fx_ok = fxk < 1.5 || (fxk > 5.5 && fxk < 7.5) || (fxk > 8.5 && fxk < 12.5) || fxk > 12.5;
	vec3 dnrm = vec3(0.0, 0.0, 1.0);
	bool has_dnrm = false;
	if (true_colour > 0.5 && is_tc > 0.5 && is_vtc < 0.5 && p1.y < 0.5 && sun_fx_ok
		&& (u_spriteSun[0].w > 0.0 || Sprite_Data(first, 7.0).a > 0.5)) {
		has_dnrm = Sprite_Depth_Normal(first, sloc, dnrm);
	}
	bool depth_sun_done = false;
	if (true_colour > 0.5 && u_spriteUnit[2].y > 0.5 && is_vtc < 0.5 && p1.y < 0.5 && sun_fx_ok) {
		vec2 suv = Map_Uv(first, p0.xy, sloc, is_tc);
		if (suv.x > 0.0 || tc_zshape) {
			vec4 smt = tc_zshape ? vec4(0.0, 0.0, 0.0, 0.0) : texture2DLod(s_spriteMat, suv, 0.0);
			float sid = floor(floor(smt.a * 255.0 + 0.5) / 32.0);
			bool is_struct = sid > 1.5 && sid < 2.5;
			bool is_infantry = sid > 2.5 && sid < 3.5;
			if (u_spriteSun[0].w > 0.0 && (fxk < 10.5 || fxk > 12.5 || is_struct)) {
				vec4 smt_sun = smt;
				if (has_dnrm && sid > 1.5 && sid < 6.5) {
					// Convex blend (82% baked normal map, 18% depth micro-normal) so baked maps never double-bump.
					vec2 bxy = (floor(smt.rg * 255.0 + 0.5) - 128.0) / 127.0;
					vec2 mxy = clamp(mix(bxy, dnrm.xy, 0.18), vec2(-1.0, -1.0), vec2(1.0, 1.0));
					smt_sun.rg = (mxy * 127.0 + 128.0) / 255.0;
					depth_sun_done = true;
				}
				float sr = Sun_Ratio(smt_sun);
				color = min(color * (vec3(1.0, 1.0, 1.0) + (sr - 1.0) * sun_share * u_spriteSun[2].rgb), vec3(1.0, 1.0, 1.0));
				if (u_spriteWx[9].w > 0.01 && sun_share > 0.5) {
					color = Sprite_Soft_Clip(color);
				}
				// Night rim: moonlight on a structure's outline (the baked dome tilts it away from the viewer), more along its top.
				if (u_spriteSun[8].z > 0.0 && is_struct && dark_lamps < 0.5) {
					vec2 rxy = smt.rg * (255.0 / 127.0) - 128.0 / 127.0;
					float rnz = sqrt(clamp(1.0 - dot(rxy, rxy), 0.0, 1.0));
					float rim = pow(clamp(1.0 - rnz, 0.0, 1.0), u_spriteSun[8].w) * (0.6 + 0.4 * clamp(rxy.y, 0.0, 1.0));
					color = min(color + u_spriteSun[2].rgb * (u_spriteSun[8].z * rim * sun_share), vec3(1.0, 1.0, 1.0));
				}
			}
			// Infantry silhouette separation (MAT_INFANTRY = 3): upper-hemisphere grazing sky/sun rim lift
			// strictly scaled by local cell illumination (zero artificial glow in shroud, cloak, or dark night)
			// plus +14% faction-color chroma/clarity preservation on tc_aux.r pixels.
			if (is_infantry) {
				vec4 inf_mt = (is_tc > 1.5) ? Map_Smooth(smt, first, sloc, is_tc) : smt;
				vec2 ixy = inf_mt.rg * (255.0 / 127.0) - 128.0 / 127.0;
				float inz = sqrt(clamp(1.0 - dot(ixy, ixy), 0.0, 1.0));
				float inf_fres = pow(clamp(1.0 - inz, 0.0, 1.0), 1.8);
				float inf_upper = smoothstep(-0.20, 0.55, ixy.y);
				float inf_lit = wx_cell_lit * smoothstep(0.14, 0.45, wx_cell_lit);
				vec3 sun_rgb = (u_spriteSun[0].w > 0.0) ? u_spriteSun[2].rgb : vec3(1.0, 1.0, 1.0);
				float sun_side = (u_spriteSun[0].w > 0.0) ? smoothstep(-0.35, 0.75, dot(vec3(ixy, inz), u_spriteSun[0].xyz)) : 0.5;
				vec3 rim_rgb = mix(vec3(0.84, 0.91, 1.0) * 0.80, sun_rgb * 1.10, sun_side);
				float inf_rim = inf_fres * inf_upper * inf_lit * sun_share * (0.075 + 0.045 * clamp(u_spriteSun[0].w, 0.0, 1.0));
				color = min(color + rim_rgb * inf_rim, vec3(1.0, 1.0, 1.0));
				if (is_tc > 0.5 && tc_aux.r > 0.01) {
					float inf_l = dot(color, vec3(0.299, 0.587, 0.114));
					float h_w = tc_aux.r * smoothstep(0.08, 0.30, wx_cell_lit);
					vec3 vivid = mix(vec3(inf_l, inf_l, inf_l), color, 1.0 + 0.14 * h_w);
					vivid *= 1.0 + 0.06 * h_w * (1.0 - smoothstep(0.55, 0.92, inf_l));
					color = clamp(vivid, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
				}
			}
		}
	}
	if (has_dnrm && !depth_sun_done && u_spriteSun[0].w > 0.0 && (fxk < 10.5 || fxk > 12.5)) {
		float dd = Sun_Wrap(dot(dnrm, u_spriteSun[0].xyz)) - Sun_Wrap(u_spriteSun[0].z) - u_spriteSun[3].y;
		float dk = tc_zshape ? 0.22 : 0.38;
		float dr = clamp(1.0 + u_spriteSun[0].w * dk * dd, tc_zshape ? 0.94 : 0.90, tc_zshape ? 1.06 : 1.10);
		color = min(color * (vec3(1.0, 1.0, 1.0) + (dr - 1.0) * sun_share * u_spriteSun[2].rgb), vec3(1.0, 1.0, 1.0));
		if (u_spriteWx[9].w > 0.01 && sun_share > 0.5) {
			color = Sprite_Soft_Clip(color);
		}
	}

	// The per-object light of the light pass (gpusprite.h GpuSprite_Set_Object_Light): the lights at
	// this unit, as a gain on its colour (true colour only; zero gain everywhere else). Off for
	// vehicles lit per pixel (p7.a > 1.5 when material view runs): the light pass lights them.
	bool vox_lit_spr = u_spriteMat.z > 0.5;
	if (true_colour > 0.5) {
		vec4 p7 = Sprite_Data(first, 7.0);
		vox_lit_spr = vox_lit_spr || (p7.a > 1.5 && u_spriteMat.w > 0.0);
		if (!vox_lit_spr) {
		vec3 gain = p7.rgb;
		/*
		 * Direction-aware (voxel images with a normal, lit per object with a main direction):
		 * faces toward the light take more of the added light, faces away less (soft wrap, never
		 * none). Only the added light is shaped; with zero gain the colour is untouched.
		 */
		float dshare = abs(p4.w);
		if (is_vtc > 0.5 && p7.a > 0.5 && vnormal > 0.5 && vnormal < 225.5 && dshare > 0.0) {
			vec4 p6d = Sprite_Data(first, 6.0);
			vec2 lxy = p6d.zw;
			float lz = sqrt(max(1.0 - dot(lxy, lxy), 0.0)) * (p4.w < 0.0 ? -1.0 : 1.0);
			vec3 n = Decode_Normal(vnormal);
			float f = clamp((dot(n, vec3(lxy, lz)) + u_spriteDir.x) / (1.0 + u_spriteDir.x), 0.0, 1.0);
			float k = mix(u_spriteDir.y, u_spriteDir.z, f);
			gain *= mix(1.0, k, clamp(dshare * u_spriteDir.w, 0.0, 1.0));
		}
		/*
		 * Infantry and SHP units with baked maps (u_spriteUnit) or 1x GpuDepth micro-normals:
		 * the same direction, with the pixel's baked normal (gently blended with depth relief when
		 * both exist, or depth relief alone when unmapped): a soft-wrapped N.L against the flat
		 * response, then the AO. A flat texel with full AO changes nothing, and so does a gain of
		 * zero or light from no main direction.
		 */
		else if ((u_spriteUnit[2].y > 0.5 || has_dnrm) && is_vtc < 0.5 && p7.a > 0.5 && dshare > 0.0 && dshare < 1.5) {
			vec4 mu = vec4(0.0, 0.0, 0.0, 0.0);
			if (u_spriteUnit[2].y > 0.5) {
				vec2 muv = Map_Uv(first, p0.xy, sloc, is_tc);
				if (muv.x > 0.0) {
					mu = texture2DLod(s_spriteMat, muv, 0.0);
				}
			}
			float uid = floor(floor(mu.a * 255.0 + 0.5) / 32.0);
			bool has_unit_mat = (uid > 2.5 && uid < 3.5) || (uid > 5.5 && uid < 6.5);
			if (has_unit_mat || has_dnrm) {
				vec4 p6u = Sprite_Data(first, 6.0);
				float ulz = sqrt(max(1.0 - dot(p6u.zw, p6u.zw), 0.0)) * (p4.w < 0.0 ? -1.0 : 1.0);
				vec3 ul = vec3(p6u.zw, ulz);
				if (has_unit_mat) {
					vec4 us = (uid < 4.5) ? u_spriteUnit[0] : u_spriteUnit[1];
					vec2 unxy = (floor(mu.rg * 255.0 + 0.5) - 128.0) / 127.0;
					vec3 un = vec3(unxy, sqrt(max(1.0 - dot(unxy, unxy), 0.0)));
					if (has_dnrm) {
						un = normalize(mix(un, dnrm, 0.20));
					}
					float uw = u_spriteUnit[2].x;
					float uf = clamp(1.0 + us.x * dshare * (clamp((dot(un, ul) + uw) / (1.0 + uw), 0.0, 1.0) - clamp((ul.z + uw) / (1.0 + uw), 0.0, 1.0)), us.z, us.w);
					float uao = floor(floor(mu.b * 255.0 + 0.5) / 16.0) / 15.0;
					gain *= uf * (1.0 - us.y * dshare * (1.0 - uao));
				} else {
					vec4 us = (u_spriteUnit[2].y > 0.5) ? u_spriteUnit[0] : vec4(0.30, 0.0, 0.72, 1.32);
					float uw = (u_spriteUnit[2].y > 0.5) ? u_spriteUnit[2].x : 0.5;
					float uf = clamp(1.0 + us.x * dshare * (clamp((dot(dnrm, ul) + uw) / (1.0 + uw), 0.0, 1.0) - clamp((ul.z + uw) / (1.0 + uw), 0.0, 1.0)), us.z, us.w);
					gain *= uf;
				}
			}
		}
		color = min(color * (vec3(1.0, 1.0, 1.0) + gain), vec3(1.0, 1.0, 1.0));
		}
	}

	// Cliff shadow on the object (gpusprite.h GpuSprite_Set_Sun_Shade): the thirteenth texel's x, opaque draws only.
	if (true_colour > 0.5 && p1.y < 0.5) {
		vec3 sh_rgb = mix(vec3(1.0, 1.0, 1.0), vec3(1.06, 1.0, 0.84), u_spriteWx[9].w);
		color *= clamp(vec3(1.0, 1.0, 1.0) - sh_rgb * (Sprite_Data(first, 12.0).x * glow_keep), 0.35, 1.0);
	}

	// Sprite effects: the pixel's own colour changed (waterfall streaks and foam, vein pulse, sheen and wither).
	if (fxk > 1.5 && (p1.y < 0.5 || fxk > 7.5)) {
		if (fxk > 14.5) {
			if (p1.y < 0.5) {
				color = Fx_Sign_Colour(color, local, fx_isz, fx8, u_spriteFx[0].x / 15.0);
			}
		} else if (fxk > 13.5) {
			if (p1.y < 0.5) {
				color = Fx_Crate_Colour(color, local, fx_isz, fx8, u_spriteFx[0].x / 15.0);
			}
		} else if (fxk > 12.5) {
			// Tiberium flora: not on a translucent or darkened draw.
			if (p1.y < 0.5 && is_vtc < 0.5) {
				if (abs(floor(fx8.y / 32.0) - 3.0) < 0.5) {
					color = (is_tc > 0.5) ? Fx_Painted_Crystal(color, roof_tex.rgb, Fx_Crystal_Share(tc_rgba.rgb, tc_aux.g), fx8, texture2DLod(s_tcLight, vec2(170.5 / 256.0, (p0.z + 0.5) * u_spriteTc.y), 0.0).rgb) : Fx_Field_Crystal(color, pal_idx, fx8);
				} else if (is_tc < 0.5) {
					vec3 neutral = texture2DLod(s_spriteLut, Lut_Uv(p0.z, u_spriteLut.y, pal_idx), 0.0).rgb;
					color = Fx_Flora_Colour(color, neutral, pal_idx, local, fx_isz, fx8, Sprite_Data(first, 6.0).zw);
				}
			}
		} else if (fxk > 10.5) {
			// Frame blend: alpha only.
		} else if (fxk > 9.5) {
			// Not on a translucent, darkened or shadow draw of the unit.
			if (p1.y < 0.5) {
				color = Fx_Tiberium_Colour(color, local, fx8);
			}
		} else if (fxk > 8.5) {
			// Not on the visceroid's shadow (p1.y 4), which would otherwise thin at its rim.
			if (p1.y < 3.5) {
				color = Fx_Goo_Colour(color, local, fx_isz, fx8, (p0.xy + sloc + 0.5) * u_spriteLut.w, (is_tc < 0.5 && is_vtc < 0.5) ? 1.0 : 0.0, fx_alpha);
			}
		} else if (fxk > 7.5) {
			color = (fx8.x > 1.5) ? Fx_Fire_Colour(color, local, fx8) : Fx_Fireball_Colour(color, local, fx8);
		} else if (fxk > 6.5) {
			float glass = Fx_Dome_Glass(pal_idx, local, fx8);
			color = Fx_Dome_Colour(color, glass, local, fx8);
			fx_alpha *= 1.0 - 0.30 * glass * (1.0 - 0.5 * u_spriteFx[1].z * fx8.z);
		} else if (fxk > 5.5) {
			color = Fx_Fiend_Colour(color, local, fx_isz, fx8);
		} else {
			color = Fx_Colour(fxk, color, (fxk > 1.5 && fxk < 2.5) ? sloc : local, fx_isz, fx8, fx_mp, tc_sub_scale, (is_tc > 0.5) ? 1.0 : 0.0);	// Falls: at the texel.
		}
		if (fxk > 4.5 && fxk < 5.5) {
			fx_alpha *= Fx_Floater_Alpha(local, fx_isz, color);
		}
	}

	/*
	 * Waterline, water-plane voxel clipping, and hull exit wetness sheen (gpusprite.h
	 * GpuSprite_Set_Waterline, docs/gpu_water_stealth.md section 3.19, amphibfx.h):
	 * texel 13: x = waterline height over base (tactical px), y = clip code (> 0.5 discards
	 * voxels below y - 10.0 px under the water plane), z = hull exit wetness sheen 0..1,
	 * w = foam line depth (px). A voxel's height over the base is 3/4 of its lift.
	 */
	if (p2.z > 1.5 && p1.y < 0.5) {
		vec4 p13 = Sprite_Data(first, 13.0);
		if (p13.x > 0.0 || p13.y > 0.5 || p13.z > 0.005) {
			vec4 p5w = Sprite_Data(first, 5.0);
			vec4 dw = texture2DLod(s_voxDepth, (p5w.xy + local + 0.5) * p5w.w, 0.0);
			float hw = 0.75 * (floor(dw.r * 255.0 + 0.5) * 256.0 + floor(dw.g * 255.0 + 0.5) - 32768.0) / 64.0;
			if (p13.y > 0.5 && hw < (p13.y - 10.0)) {
				discard;
			}
			if (p13.z > 0.005) {
				float wet = clamp(p13.z, 0.0, 1.0);
				float lw_w = dot(color, vec3(0.299, 0.587, 0.114));
				float low_k = mix(1.0, 0.55, clamp(hw / 14.0, 0.0, 1.0));
				float ew = wet * low_k;
				color = mix(vec3(lw_w, lw_w, lw_w), color, 1.0 + 0.16 * ew) * (1.0 - 0.17 * ew);
				float spec_k = 0.35 + 0.65 * clamp(hw / 10.0, 0.0, 1.0);
				color += vec3(0.11, 0.15, 0.19) * ew * spec_k * (0.45 + 0.55 * lw_w);
				color = clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
			}
			if (p13.x > 0.0) {
				float sub = p13.x - hw;
				if (sub > 0.0) {
					float lw = dot(color, vec3(0.299, 0.587, 0.114));
					float cov = mix(0.45, 0.80, clamp(sub / max(p13.x, 1.0), 0.0, 1.0));
					color = mix(color, lw * vec3(0.30, 0.45, 0.58), cov);
					float foam = 1.0 - clamp(sub / max(p13.w, 0.01), 0.0, 1.0);
					color = mix(color, vec3(lw, lw, lw) * 1.5 + 0.03, 0.55 * foam);
				}
			}
		}
	}

	// Depth: the CPU's per-row stepping, or a constant less the signed z-shape byte.
	float z = Sprite_Depth(first, local, p2, p3, p4, apron_key);
	/*
	 * A soft shadow of TC32 art: its fainter texels lie a part of a step farther back, so where shadows overlap the darker one shows.
	 * Else the rim of each, which is hardly seen, would keep the next shadow off the ground and leave its light outline all over a wood.
	 */
	if (is_tc > 0.5 && p1.y > 3.5) {
		z += 0.2 * (step(tc_rgba.a, 0.6) + step(tc_rgba.a, 0.3) + step(tc_rgba.a, 0.1));
	}
	// A quarter step above the integer, so a tie with the terrain's own float sum still fails z < buffer.
	gl_FragDepth = clamp((z + 0.25) / 65535.0, 0.0, 1.0);

	vec4 result = vec4(color, 1.0);
	if (true_colour > 0.5) {
		// Exact blends: the blend adds dst * (1 - alpha). TC32 coverage weights the opaque draw and the darkening one, where it is the
		// strength of the shadow (255 all over where the art has hard ones, tc32.hpp SoftShadows); translucent TC32
		// pixels are whole wherever alpha is not zero.
		if (p1.y > 3.5) {
			float sh_dark = (u_spriteWx[5].z > 0.0) ? u_spriteWx[5].z : 0.5;
			// An object that stands in a cliff's shadow (the thirteenth texel's x, sunshadow.h SPRITE_SHARE x the darkness x the cover) throws none of its own there, so no ground is darkened twice.
			float sh_own = 1.0 - clamp(Sprite_Data(first, 12.0).x / (0.8 * sh_dark), 0.0, 1.0);
			float sh_a = sh_dark * sh_cover * sh_own * ((is_tc > 0.5) ? tc_rgba.a : 1.0);
			float sn = u_spriteWx[9].w;
			result = vec4(0.0, 0.025 * sh_a * sn, 0.11 * sh_a * sn, sh_a);
		} else if (p1.y > 2.5) {
			result = vec4(color * 0.25, 0.25);
		} else if (p1.y > 1.5) {
			result = vec4(color * 0.5, 0.5);
		} else if (p1.y > 0.5) {
			result = vec4(color * 0.75, 0.75);
		} else if (is_tc > 0.5) {
			result = vec4(color * tc_rgba.a, tc_rgba.a);
		}
	} else {
		// The 565 channels of the source, then the source term of each blitter, floored per
		// channel as the masked arithmetic floors it. The blend adds dst * (1 - alpha).
		vec3 q = floor(color * vec3(255.0 / 8.0, 255.0 / 4.0, 255.0 / 8.0) + 0.001);
		vec3 unit = vec3(8.0, 4.0, 8.0) / 255.0;
		if (p1.y > 3.5) {
			result = vec4(0.0, 0.0, 0.0, 128.0 / 255.0);
		} else if (p1.y > 2.5) {
			result = vec4(floor(q / 4.0) * unit, 64.0 / 255.0);
		} else if (p1.y > 1.5) {
			result = vec4(floor(q / 2.0) * unit, 128.0 / 255.0);
		} else if (p1.y > 0.5) {
			result = vec4(3.0 * floor(q / 4.0) * unit, 192.0 / 255.0);
		}
	}
	if (fxk > 0.5) {
		result *= fx_alpha;		// Sprite effects: a vein that is still fading in or out (1 for every other kind).
	}
	if (vox_lit_spr) {
		result.a = u_spriteMat.w;	// Drawn unblended: the light pass's mark of a vehicle pixel lit per pixel.
	}
	gl_FragData[0] = result;
	/*
	 * The mask takes the colour's own blend: r is the share of the picture that is still the last sprite with
	 * full-detail art here, g that sprite's number times r, b the share of an overlay (zoomdetail.h). Every other
	 * sprite writes black with its alpha, so what is drawn over the art lowers r by what it covers.
	 */
	float detail = (is_tc > 0.5 && p1.y < 0.5) ? p0.w : 0.0;
	float overlay = (detail > 2047.5) ? 1.0 : 0.0;
	gl_FragData[1] = (detail > 0.5) ? vec4(1.0, (detail - 2048.0 * overlay) / 1024.0, overlay, 1.0) * result.a : vec4(0.0, 0.0, 0.0, result.a);
}
