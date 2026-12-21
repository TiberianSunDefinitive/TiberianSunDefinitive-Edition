$input v_color0, v_texcoord0, v_texcoord1, v_texcoord2

#include <bgfx_shader.sh>

/*
 * GPU world view combat effects (gpucfx.cpp / gpucfx.h, docs/gpu_combat_effects.md). Procedural:
 * no texture but the world depth (LIGHT list only). Render-only; every input was captured when
 * the frame was recorded (positions, ages, the smoothed game clock), so a paused game holds still.
 *
 *   v_texcoord0: xy = quad-local coordinates (see each kind), zw = p0, p1
 *   v_texcoord1: x = kind, y = seed 0..1 (render-side hash of a stable id), z = age 0..1 of the
 *                effect's life, w = clock in seconds (game frames, smoothed)
 *   v_texcoord2: x = clip depth (vs_cfx), yzw = p2, p3, p4
 *   v_color0:    rgb = colour, a = strength
 * Output premultiplied (rgb * a, a): gpucfx.cpp picks alpha (ONE, INV_SRC_ALPHA) or screen
 * (ONE, INV_SRC_COLOR) per effect.
 *
 * Kinds (gpucfx.h GPU_CFX_*):
 *  0 laser beam   xy = (across px, along px), p0 length, p1 core half width (0 or less: no core), p2 glow width, p3 flicker
 *  1 rail core    as 0; sharper core, hotter, colour fringe
 *  2 sonic band   as 0; p2 = wavelength px, p3 = speed px/s
 *  3 curtain      x = -1..1 across, y = 0 (base) .. 1 (top); p0 width px, p1 height px
 *  4 muzzle flash xy = (across px, along px from the muzzle), p0 length, p1 half width, p2 style
 *  5 tracer       xy = (across px, along px from the tail), p0 length, p1 half width
 *  6 puff         xy in radii, p0 radius px, p2 turbulence, p3 warm under-glow 0..1
 *  7 glow dot     xy in radii, p1 core sharpness
 *  8 gas cloud    xy in radii (the quad 0.9 as tall as wide, the cell's centre a third of the width below its middle), p0 half width px,
 *                 p2 density, p1 / p3 / p4 the sun in view axes
 *  9 stain        xy in radii, p2 raggedness
 * 10 plasma bolt  xy = (across px, along px from the head backwards), p0 tail length, p1 head radius
 * 11 heat trail   as 5; soft and wide, rippling
 * 12 spray        xy in radii, p2 droplet count factor
 * 13 mote         xy in radii, twinkling glow; p0 flicker depth, p1 its rate share, p2 = 1 warm core (an ember)
 * 14 ring         xy in radii, p2 band centre (radii), p3 band half width
 * 15 jet          xy = (across px, along px from the nozzle), p0 length, p1 nozzle half width
 * 16 air cushion  xy in radii (see the branch for p0 .. p4)
 * 17 hover trail  xy = (across px, along px from the stern), p0 length px, p1 width scale, p2 / p3 bits
 * 19 soil         xy in radii (clod, p2 = 0; ground cracks, p2 = 2, age = how far they have run) or across / up a heap of earth (p2 = 1), p0 / p1 / p3 sun in view axes, p4 its level
 * 20 flame        p2 = 0: x -1..1 across, y 0 (base) .. 1 (top), p0 half width px, p1 height px; p2 = 1: a ball of flame, xy in
 *                 radii, p0 radius px, age = cooling 0..1; p3 heat 0..1, p4 flicker 0..1 (Reduce flashes halves it)
 * 18 goo         xy in radii (ground axes), p0 radius px, p1 wetness, p2 / p3 / p4 direction to the sun (ground axes), age 1 = Reduce flashes (softer bubble pops)
 * 22 deck decay    a bridge head tile's damage: xy in radii inside a diamond, p0 damage 0 .. 1.4, p1 scorch 0 .. 1, p2 ember glow 0 .. 1
 * 21 gas cloud    Modern HD look: as 8, but p2 / p4 = the field point at the quad middle (world pixels, carried with the cloud), p1 / p3 the unit sun's view
 *                 x / y, seed = screen wind angle (0..1 = -pi..pi), age = erosion 0..1
 * 24 crystal shard xy = (across px, along px from tip backwards), p0 length px, p1 half width px
 * 25 star glint    xy in radii, p0 sharpness, p1 rotation rad, age = flare pulse 0..1
 * 26 water splash  p2 < 0.5: upright impact plume (x -1..1, y 0 base..1 top, age 0..1); p2 >= 0.5: surface ripple & foam ring (xy in radii, age 0..1)
 * 27 lightning     xy = (across px, along px), p0 length, p1 core half width, p2 halo width, p3 jag amplitude, p4 ion share 0..1
 * 28 crate fx      upright x -1..1 across, y 0 (base) .. 1 (top), p0 mode (0 appear, 1 disappear, 2 capture), p1 width factor
 * 30 shock front   upright piece of an explosion's dust wall: x = angle round the blast (rad), y 0 (ground) .. 1 (top), p0 radius px
 * 31 vein tendril  one cord of a braided tendril: xy = (across px, along px), p0 length, p1 / p2 half width at the start / end,
 *                 p3 cord length before this piece (px), p4 strain 0..1, age = braid shade (1 near side .. 0.7 far side)
 * 35 contrail      one piece of a trail, every value per corner (GpuCfx_Corners): xy = (across px, along px of the whole trail), zw = half
 *                 width px and strength, age = share of the life gone, texcoord1.w = how torn it is 0..1 (an aircraft flew through); texcoord2.y = 1: a loose puff of it, xy in radii
 */
SAMPLER2D(s_cfxDepth, 0);
SAMPLER2D(s_cfxGround, 1);
uniform vec4 u_cfxDepth;	// xy = world target top left (frame pixels), zw = 1 / its size.
uniform vec4 u_cfxMode;		// x = 1: test the clip depth against s_cfxDepth (LIGHT list); y = 1: glow cores keep their hue (Light blending not Additive).
uniform vec4 u_cfxGround;	// xy = 1 / terrain copy size, z = 1 when terrain copy is valid, w = 1 if originBottomLeft.

float Hash12(vec2 p)
{
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}

float Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	vec2 u = f * f * (3.0 - 2.0 * f);
	float a = Hash12(i);
	float b = Hash12(i + vec2(1.0, 0.0));
	float c = Hash12(i + vec2(0.0, 1.0));
	float d = Hash12(i + vec2(1.0, 1.0));
	return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float Fbm(vec2 p)
{
	float s = 0.5 * Noise(p);
	s += 0.25 * Noise(p * 2.03 + vec2(1.7, 9.2));
	s += 0.125 * Noise(p * 4.01 + vec2(8.3, 2.8));
	return s / 0.875;
}

// Piecewise-linear jagged wave between 1D lattice hashes: sharp angular kinks for lightning arcs.
float Bolt_Kink(float x, float s)
{
	float i = floor(x);
	float f = x - i;
	float a = Hash12(vec2(i, s)) * 2.0 - 1.0;
	float b = Hash12(vec2(i + 1.0, s)) * 2.0 - 1.0;
	return mix(a, b, f);
}

// Bit i of a small integer carried in a float (the callers add 0.5 so interpolation cannot cross an integer).
float Bit(float x, float i)
{
	return mod(floor(x / exp2(i)), 2.0);
}

// Height of a goo blob at p (radii, ground axes): a dome thinning to the rim with a slow thick ripple drifting on it.
float Goo_Height(vec2 p, float sd, float t)
{
	float r = length(p) + (Noise(p * 2.4 + vec2(sd * 19.0, sd * 3.0)) - 0.5) * 0.35;
	float dome = clamp(1.0 - r * r, 0.0, 1.0);
	vec2 q = p * 2.6 + vec2(sd * 23.0, sd * 7.0);
	float w1 = Noise(q + vec2(t * 0.16, -t * 0.09));
	float w2 = Noise(q * 1.9 - vec2(t * 0.10, t * 0.13));
	return dome * 0.9 + (w1 * 0.6 + w2 * 0.4 - 0.5) * 0.5 * smoothstep(0.0, 0.4, dome);
}

// One billow of a gas cloud (kind 8): its centre and radius in units of the quad's half width, the ground centre
// at (0, 1/3). Seven lobes stand on the cell's diamond at different heights and breathe and wander slowly; the
// last one sits on top. xyz = centre and depth toward the viewer (ground row), w = radius.
vec4 Gas_Lobe(float i, float seed, float t)
{
	float h = Hash12(vec2(i * 3.7 + 1.3, seed * 17.0));
	float h2 = Hash12(vec2(i * 5.1 + 2.9, seed * 29.0));
	float ang = i * 0.8976 + seed * 6.283 + 0.35 * sin(t * (0.05 + 0.012 * i) + i * 1.7);
	float ring = (i > 5.5) ? 0.0 : 0.62 + 0.18 * h2;
	vec2 foot = vec2(cos(ang) * 0.46, sin(ang) * 0.23) * ring;
	float lift = (i > 5.5) ? 0.42 : 0.14 + 0.24 * h;
	float r = ((i > 5.5) ? 0.36 : 0.27 + 0.10 * h2) * (1.0 + 0.05 * sin(t * 0.31 + i * 2.3 + seed * 9.0));
	return vec4(foot.x, 0.3333 + foot.y - lift, foot.y, r);
}

// Thickness through one billow at s (0 outside, 1 through its middle), its edge torn by noise that rolls with
// the billow; n returns the surface normal (x right, y up the screen, z toward the viewer).
float Gas_Thickness(vec2 s, vec4 lobe, float i, float seed, float t, out vec3 n)
{
	vec2 d = (s - lobe.xy) / lobe.w;
	n = vec3(0.0, 0.0, 1.0);
	if (dot(d, d) > 1.25) {
		return 0.0;
	}
	float ra = t * (0.06 + 0.02 * i) * ((mod(i, 2.0) < 0.5) ? 1.0 : -1.0);
	vec2 rd = vec2(d.x * cos(ra) - d.y * sin(ra), d.x * sin(ra) + d.y * cos(ra));
	float e = Fbm(rd * 1.9 + vec2(i * 7.3 + seed * 13.0, i * 2.1 - seed * 5.0));
	float d2 = dot(d, d) * (0.80 + 0.55 * e);
	float th = sqrt(max(1.0 - d2, 0.0));
	n = normalize(vec3(d.x, -d.y, max(th, 0.05)));
	return th;
}

// Ends of a linear shape: full from 0 to len, fading over 'soft' pixels past each end.
float Ends(float along, float len, float soft)
{
	return clamp((along + soft) / soft, 0.0, 1.0) * clamp((len + soft - along) / soft, 0.0, 1.0);
}

// Top-down world-target pixel coordinate from gl_FragCoord.xy (handles originBottomLeft cleanly).
vec2 Cfx_Frag_Px(vec2 raw_frag)
{
	vec2 fp = raw_frag;
	if (u_cfxGround.w > 0.5 && u_cfxGround.y > 0.0) {
		fp.y = (1.0 / u_cfxGround.y) - fp.y;
	}
	return fp;
}

// Converts a top-down world-target pixel coordinate to UV on s_cfxGround.
vec2 Cfx_Ground_Uv(vec2 px)
{
	vec2 uv = px * u_cfxGround.xy;
	if (u_cfxGround.w > 0.5) {
		uv.y = 1.0 - uv.y;
	}
	return clamp(uv, vec2(0.001, 0.001), vec2(0.999, 0.999));
}

// 2D domain-warped Worley/Voronoi fracture field (zero polar atan2 wrap seams).
// Returns distance to nearest crack edge (d2 - d1); outputs per-plate hash (0..1).
float Burrow_Voronoi(vec2 p, float scale, float seed, out float plate_h)
{
	vec2 sd = vec2(seed * 23.7, seed * 11.3);
	vec2 warp = vec2(
		Fbm(p * (scale * 0.85) + sd + vec2(3.1, 7.4)) - 0.5,
		Fbm(p * (scale * 0.85) + sd + vec2(14.9, 2.6)) - 0.5
	) * 0.65;
	vec2 gp = p * scale + warp + sd * 0.35;
	vec2 ci = floor(gp);
	float d1 = 9.0;
	float d2 = 9.0;
	vec2 best_c = ci;
	for (int j = -1; j <= 1; ++j) {
		for (int i = -1; i <= 1; ++i) {
			vec2 cc = ci + vec2(float(i), float(j));
			vec2 fp = cc + vec2(0.15, 0.15) + 0.70 * vec2(Hash12(cc + vec2(1.7, 9.2)), Hash12(cc + vec2(8.3, 2.8)));
			float dd = length(gp - fp);
			if (dd < d1) {
				d2 = d1;
				d1 = dd;
				best_c = cc;
			} else if (dd < d2) {
				d2 = dd;
			}
		}
	}
	plate_h = Hash12(best_c + vec2(seed * 31.0, 5.7));
	return d2 - d1;
}

// Displaced burrow crust heightfield at ground-ellipse point q (kind 32).
// Uses 2D domain-warped Worley/Voronoi cellular fracture (seamless in all directions, organic silhouette).
float Burrow_Height(
	vec2 q,
	float seed,
	float age,
	float hole_open,
	float mat,
	float plow_ang,
	float t,
	out float crack_out,
	out float rim_edge,
	out float pit_mask,
	out float outer_ao)
{
	float r = length(q);
	float is_grass = step(0.5, mat) * (1.0 - step(1.5, mat));
	float is_sand = step(1.5, mat) * (1.0 - step(2.5, mat));
	float is_snow = step(2.5, mat) * (1.0 - step(3.5, mat));

	// Directional plow asymmetry when diving (p4 > -9): thicker berm ahead of the nose.
	float asym = 1.0;
	if (plow_ang > -9.0) {
		vec2 fwd = vec2(cos(plow_ang), sin(plow_ang));
		float ddot = dot(q / max(r, 0.001), fwd);
		asym = 1.0 + 0.30 * ddot;
	}

	// Primary and secondary 2D Voronoi fracture networks (no polar coordinates, no -X wrap seam).
	float ph1 = 0.5;
	float ph2 = 0.5;
	float v_scale = (is_snow > 0.5) ? 2.55 : 2.95;
	float edge1 = Burrow_Voronoi(q, v_scale, seed, ph1);
	float edge2 = Burrow_Voronoi(q + vec2(0.17, -0.11), v_scale * 1.85, fract(seed * 3.7 + 0.29), ph2);

	float breach = smoothstep(0.22, 0.52, age);
	float org_n = Fbm(q * 2.6 + vec2(seed * 19.0, seed * 7.0)) - 0.5;
	float tear_freq = (is_grass > 0.5) ? 7.2 : (is_sand > 0.5 ? 3.2 : 4.8);
	float tear_n = Fbm(q * tear_freq + vec2(seed * 31.0, seed * 13.0)) - 0.5;

	// Organic warped radius breaks up any circular/oval "dome" silhouette into natural terrain buckling.
	float r_org = r + org_n * 0.26 + tear_n * 0.08;

	// Jagged polygonal inner breach lip (0 during pre-breach heave, organic torn opening once breached).
	float r_in = (0.27 + 0.13 * hole_open + 0.06 * (ph1 - 0.5) + tear_n * mix(0.11, 0.16, is_grass)) * breach;
	float r_out = clamp((0.76 + 0.14 * (ph1 - 0.5) + 0.08 * org_n) * mix(1.0, asym, 0.45), 0.54, 0.94);
	if (is_sand > 0.5) {
		r_out = min(0.96, r_out * 1.08);
	}

	// Pre-breach organic ground swell: gently feathers out with zero hard circular lip, shuddering slightly.
	float swell_u = clamp(r_org / 0.86, 0.0, 1.0);
	float tremor = 1.0 + 0.06 * sin(t * 42.0 + seed * 23.0 + ph1 * 6.283);
	float dome = pow(max(1.0 - swell_u * swell_u, 0.0), 1.85) * (0.86 + 0.22 * ph1) * tremor;

	// Breached upturned crust collar: Voronoi slabs tilt sharply near r_in and hinge smoothly down at r_out.
	float u_pet = clamp((r_org - r_in) / max(r_out - r_in, 0.10), 0.0, 1.0);
	float lip_rise = smoothstep(r_in - 0.035, r_in + 0.085, r_org);
	float crust_prof = lip_rise * pow(max(1.0 - u_pet, 0.0), 1.55);
	float sand_prof = lip_rise * pow(max(sin(u_pet * 3.14159265), 0.0), 1.15) * (1.0 - 0.35 * u_pet);
	// Softly blend plate height modulation across Voronoi edges so finite-difference slopes stay smooth & artifact-free.
	float plate_var = mix(0.95, 0.78 + 0.40 * ph1, smoothstep(0.0, 0.16, edge1));
	float plate_h = mix(plate_var, 0.92 + 0.16 * ph1, is_sand) * asym;
	float rumple = 0.88 + 0.24 * Fbm(q * 5.8 + vec2(seed * 11.0, seed * 37.0));
	float petal = mix(crust_prof, sand_prof, is_sand) * plate_h * rumple;

	float H = mix(dome, petal, breach);

	// Geological Voronoi fracture network: hairline stress cracks over the crest during heave, widening on breakout.
	float stress = clamp(age / 0.34, 0.0, 1.0);
	float crack_env = (1.0 - smoothstep(mix(0.32, 0.68, breach) * (0.55 + 0.45 * stress), mix(0.68, 0.94, breach), r_org));
	float w1 = mix(0.055, 0.115, breach) * (1.0 - 0.45 * smoothstep(0.15, 0.85, r_org));
	float w2 = mix(0.030, 0.065, breach) * (1.0 - 0.55 * smoothstep(0.15, 0.75, r_org));
	float c1 = (1.0 - smoothstep(w1 * 0.22, w1, edge1)) * crack_env;
	float c2 = (1.0 - smoothstep(w2 * 0.20, w2, edge2)) * crack_env * smoothstep(0.18, 0.55, age) * 0.72;
	float mat_crack = (is_sand > 0.5) ? 0.10 : ((is_snow > 0.5) ? 1.10 : 1.0);
	crack_out = clamp(max(c1, c2) * mat_crack * (0.35 + 0.65 * stress), 0.0, 1.0);

	// Carve a controlled groove into H along fractures so finite-difference shading catches sunlit crack bevels.
	H = max(0.0, H * (1.0 - 0.38 * crack_out));

	// Sheared vertical thickness along the torn inner lip (exposes subsoil edge).
	rim_edge = smoothstep(r_in - 0.03, r_in + 0.025, r_org) * (1.0 - smoothstep(r_in + 0.04, r_in + 0.13, r_org)) * breach * (1.0 - 0.45 * is_sand);
	pit_mask = (1.0 - smoothstep(r_in - 0.035, r_in + 0.035, r_org)) * breach;
	// Subtle broken contact shadow only on breached collars (none on pre-breach heave so no dark oval outline appears).
	outer_ao = smoothstep(r_out * 0.58, r_out * 0.86, r_org) * (1.0 - smoothstep(r_out * 0.88, min(r_out * 1.12, 0.99), r_org)) * breach * (0.6 + 0.4 * ph2);
	return H;
}

void main()
{
	float kind = v_texcoord1.x;
	if (u_cfxMode.x > 0.5 && v_texcoord2.x > 0.0 && !(kind > 20.5 && kind < 21.5)) {
		vec2 uv = (floor(gl_FragCoord.xy) - u_cfxDepth.xy + 0.5) * u_cfxDepth.zw;
		if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
			float buf_z = texture2DLod(s_cfxDepth, uv, 0.0).r;
			if (!(v_texcoord2.x < buf_z)) {
				discard;
			}
		}
	}

	float seed = v_texcoord1.y;
	float age = v_texcoord1.z;
	float t = v_texcoord1.w;
	vec2 p = v_texcoord0.xy;
	float p0 = v_texcoord0.z;
	float p1 = v_texcoord0.w;
	float p2 = v_texcoord2.y;
	float p3 = v_texcoord2.z;
	vec3 col = v_color0.rgb;
	float a = 0.0;

	if (kind < 1.5) {
		// Beams: hot white core, coloured glow falling off softly, energy flicker along the beam.
		float d = abs(p.x);
		float ends = Ends(p.y, p0, 1.5);
		float rail = step(0.5, kind);
		float core = (p1 > 0.0) ? exp(-(d * d) / max(p1 * p1, 0.04)) : 0.0;	// p1 <= 0: a halo only, no core (laser fence halo).
		float glow = exp(-d / max(p2, 0.5));
		float n = Noise(vec2(p.y * 0.08 - t * 9.0, seed * 37.0));
		float flick = 1.0 + p3 * (n - 0.5) * 2.0 + p3 * 0.5 * sin(p.y * 0.45 - t * 55.0 + seed * 6.283);
		float lum = (core * (1.6 + 0.6 * rail) + glow * (0.55 - 0.2 * rail)) * flick;
		vec3 hot = mix(col, vec3(1.0, 1.0, 1.0), clamp(core * (0.85 + 0.15 * rail), 0.0, 1.0));
		col = hot;
		a = clamp(lum, 0.0, 1.0) * ends;
	} else if (kind < 2.5) {
		// Sonic band: pressure fronts travelling along the wave, soft across.
		float d = abs(p.x) / max(p1, 0.5);
		float across = exp(-d * d * 2.2);
		float bands = 0.55 + 0.45 * sin(6.2831 * (p.y - t * p3) / max(p2, 1.0));
		float ends = Ends(p.y, p0, 6.0);
		a = across * (0.35 + 0.65 * bands * bands) * ends;
		col = mix(col, vec3(0.85, 1.0, 1.0), across * bands * 0.35);
	} else if (kind < 3.5) {
		// Firestorm curtain: shimmering vertical streaks rising, brightest at the base.
		float x = p.x * p0 * 0.25;
		float rise = Fbm(vec2(x * 0.9 + seed * 13.0, p.y * 3.0 - t * 1.6));
		float streak = Fbm(vec2(x * 2.3, p.y * 0.8 - t * 0.7 + seed * 5.0));
		float edge = 0.5 + 0.5 * cos(3.14159265 * clamp(abs(p.x), 0.0, 1.0));	// A Hann window: cells 24 px apart sum to a steady curtain, not a stack.
		float height = (1.0 - smoothstep(0.35 + 0.4 * rise, 1.0, p.y)) * smoothstep(0.0, 0.04, p.y);
		float lum = height * edge * (0.45 + 0.75 * streak * streak + 0.35 * rise);
		col = mix(col, vec3(0.62, 0.82, 1.0), clamp((1.0 - p.y) * streak, 0.0, 1.0) * 0.4);
		col += vec3(0.35, 0.2, 0.9) * streak * 0.15;
		a = clamp(lum, 0.0, 1.0);
	} else if (kind < 4.5) {
		// Muzzle flash: core plus a forward cone of short tongues; energy style rounder.
		float along = p.y;
		float u = along / max(p0, 1.0);
		float coreR = max(p1 * 0.9, 0.8);
		float core = exp(-dot(p, p) / (coreR * coreR));
		float width = p1 * (0.35 + 0.65 * clamp(u, 0.0, 1.0)) + 0.4;
		float tongue = 0.6 + 0.4 * sin(p.x / max(p1, 0.5) * 3.0 + seed * 19.0);
		float cone = (along > 0.0) ? exp(-(p.x * p.x) / (width * width)) * clamp(1.0 - u, 0.0, 1.0) * tongue : 0.0;
		float side = exp(-(along * along) / (coreR * coreR * 0.5)) * exp(-abs(p.x) / max(p1 * 1.4, 0.5)) * step(p2, 1.5) * 0.45;
		float lum = core * 1.4 + cone + side;
		col = mix(col, vec3(1.0, 1.0, 0.95), clamp(core, 0.0, 1.0));
		a = clamp(lum, 0.0, 1.0);
	} else if (kind < 5.5) {
		// Tracer: thin bright streak, hot head, tail fading.
		float u = clamp(p.y / max(p0, 1.0), 0.0, 1.0);
		float across = clamp(p1 + 0.5 - abs(p.x), 0.0, 1.0);
		float halo = exp(-abs(p.x) / max(p1 * 1.6, 0.6)) * 0.35;
		float ends = Ends(p.y, p0, 1.0);
		a = (across * (0.25 + 0.75 * u * u) + halo * u) * ends;
		col = mix(col, vec3(1.0, 1.0, 0.92), u * u * across);
	} else if (kind < 6.5) {
		// Smoke puff: soft body broken up by drifting noise; a warm under-glow for fire smoke.
		float d2 = dot(p, p);
		float n = Fbm(p * 1.7 + vec2(seed * 31.0, seed * 17.0 - t * 0.35));
		float body = clamp(1.0 - d2 / (0.55 + 0.6 * n), 0.0, 1.0);
		body = body * body * (1.0 - p2 + p2 * n * 1.5);
		float shade = 1.0 - 0.28 * clamp(p.y + 0.3, 0.0, 1.0);	// Undersides darker (lit from above).
		vec3 warm = vec3(1.0, 0.45, 0.12) * p3 * clamp(p.y + 0.2, 0.0, 1.0) * body;
		col = col * shade + warm;
		a = clamp(body, 0.0, 1.0);
	} else if (kind < 7.5) {
		// Glow dot: soft additive point with a hot core.
		float d2 = dot(p, p);
		float g = clamp(1.0 - d2, 0.0, 1.0);
		float core = pow(g, max(p1, 1.0) * 3.0);
		col = mix(col, vec3(1.0, 1.0, 0.95), core * mix(0.7, 0.25, u_cfxMode.y));
		a = g * g * 0.7 + core * mix(0.6, 0.3, u_cfxMode.y);
	} else if (kind < 8.5) {
		// Gas cloud: seven billows standing on the cell, overlapping in depth (the nearer one wins where they
		// cross), each lit as a soft sphere from the sun (p1, p3, p4 in view axes) and shadowed where other billows
		// lie between it and the sun, its edge torn by noise that rolls with it. Wisps drift outward from the
		// edge and thin out. s is in units of the quad's half width (the quad is 0.9 as tall as it is wide).
		vec2 s = vec2(p.x, p.y * 0.9);
		vec3 sun = normalize(vec3(p1, p3, max(v_texcoord2.w, 0.15)));
		vec2 toward = vec2(sun.x, -sun.y) * 0.20;
		float dens = 0.0;
		float wsum = 0.0;
		vec3 csum = vec3(0.0, 0.0, 0.0);
		vec4 lobes[7];
		for (int k = 0; k < 7; k++) {
			lobes[k] = Gas_Lobe(float(k), seed, t);
		}
		for (int i = 0; i < 7; i++) {
			float fi = float(i);
			vec4 lobe = lobes[i];
			vec3 nrm;
			float th = Gas_Thickness(s, lobe, fi, seed, t, nrm);
			if (th <= 0.0) {
				continue;
			}
			// Other billows on the sun side of this point darken it.
			float occ = 0.0;
			for (int j = 0; j < 7; j++) {
				if (j != i) {
					vec4 other = lobes[j];
					vec2 od = (s + toward - other.xy) / other.w;
					occ += clamp(1.0 - dot(od, od), 0.0, 1.0);
				}
			}
			float diff = clamp(dot(nrm, sun), 0.0, 1.0);
			float rim = pow(1.0 - th, 3.0) * clamp(dot(nrm.xy, sun.xy), 0.0, 1.0);
			float under = clamp((s.y - lobe.y) / lobe.w, 0.0, 1.0);
			float light = (0.55 + 0.55 * diff) * (1.0 - 0.40 * clamp(occ, 0.0, 1.0)) * (1.0 - 0.18 * under) + 0.30 * rim;
			float o = smoothstep(0.0, 0.45, th) * (0.55 + 0.45 * th);
			float near = exp(2.5 * lobe.z + 1.2 * lobe.w);
			dens += o;
			wsum += o * near;
			csum += o * near * light * col;
		}
		vec3 body = (wsum > 0.0) ? csum / wsum : col;
		// Wisps: streaky noise carried away from the cloud's centre, fading as it goes.
		vec2 centre = vec2(0.0, 0.05);
		vec2 out_dir = s - centre;
		float rad = length(out_dir * vec2(1.0, 1.5));
		vec2 wq = s * 2.6 - normalize(out_dir + vec2(0.0001, 0.0)) * t * 0.11 + vec2(seed * 31.0, seed * 11.0);
		float wn = Fbm(wq + vec2(Fbm(wq * 0.7 + vec2(t * 0.03, 0.0)), 0.0) * 1.4);
		float wisp = smoothstep(0.52, 0.80, wn) * smoothstep(0.35, 0.65, rad) * (1.0 - smoothstep(0.70, 1.0, rad)) * 0.45;
		float lw = 0.80 + 0.25 * clamp(dot(normalize(out_dir + vec2(0.0001, 0.0)), vec2(sun.x, -sun.y)), -1.0, 1.0);
		float total = dens + wisp;
		col = (total > 0.0) ? (body * dens + col * lw * wisp) / total : col;
		// The quad's border is never reached by a visible pixel.
		float frame = (1.0 - smoothstep(0.88, 1.0, abs(p.x))) * (1.0 - smoothstep(0.88, 1.0, abs(p.y)));
		a = (1.0 - exp(-1.5 * total)) * p2 * frame;
	} else if (kind < 9.5) {
		// Ground stain: dark blot with a ragged edge.
		float d = length(p);
		float n = Fbm(p * 2.5 + vec2(seed * 41.0, seed * 3.0));
		float edge = 1.0 - smoothstep(0.55 - 0.35 * p2 * n, 0.95 - 0.2 * p2 * n, d);
		a = edge * (0.7 + 0.3 * n);
	} else if (kind < 10.5) {
		// Plasma bolt: pulsing round head, soft tapering tail behind it.
		float r = max(p1, 0.8);
		float pulse = 0.82 + 0.18 * sin(t * 28.0 + seed * 6.283);
		float head = exp(-dot(p, p) / (r * r * pulse));
		float u = clamp(p.y / max(p0, 1.0), 0.0, 1.0);
		float tail = (p.y > 0.0) ? exp(-(p.x * p.x) / (r * r * (1.0 - 0.7 * u) * 0.6)) * (1.0 - u) * 0.75 : 0.0;
		col = mix(col, vec3(0.95, 1.0, 1.0), clamp(head * 0.8, 0.0, 1.0));
		a = clamp(head * 1.3 + tail, 0.0, 1.0);
	} else if (kind < 11.5) {
		// Heat trail: soft wide streak, strongest at the engine (p.y = len), rippling.
		float u = clamp(p.y / max(p0, 1.0), 0.0, 1.0);
		float w = max(p1, 0.5) * (1.6 - 0.6 * u);
		float rip = 0.75 + 0.25 * sin(p.y * 0.7 - t * 30.0 + seed * 6.283);
		float across = exp(-(p.x * p.x) / (w * w));
		a = across * u * u * rip * Ends(p.y, p0, 1.0);
	} else if (kind < 12.5) {
		// Spray: a few droplets scattered in the disc, thinning toward the rim.
		vec2 cell = floor(p * (3.0 + 3.0 * p2) + vec2(seed * 11.0, seed * 5.0));
		vec2 f = fract(p * (3.0 + 3.0 * p2) + vec2(seed * 11.0, seed * 5.0)) - 0.5;
		float h = Hash12(cell);
		vec2 off = vec2(Hash12(cell + 3.1), Hash12(cell + 7.7)) - 0.5;
		float drop = 1.0 - smoothstep(0.12, 0.26, length(f - off * 0.5));
		float keep = step(0.45 + 0.4 * dot(p, p), h);
		a = drop * keep * clamp(1.0 - dot(p, p), 0.0, 1.0);
	} else if (kind < 13.5) {
		// Mote: small glow twinkling slowly.
		float d2 = dot(p, p);
		float g = clamp(1.0 - d2, 0.0, 1.0);
		// p0 = flicker depth, p1 = its rate share; 0 keeps the flame embers' 0.4 depth and full rate.
		float depth = p0 > 0.0 ? p0 : 0.4;
		float rate = p1 > 0.0 ? p1 : 1.0;
		float tw = 1.0 - depth + depth * sin(t * rate * (1.3 + seed * 1.7) + seed * 40.0);
		a = (g * g * 0.6 + pow(g, 6.0) * 0.6) * tw;
		// p2 = 1: an ember, whose core stays its own warm colour instead of going white.
		vec3 core = (p2 > 0.5) ? min(col * 1.3 + vec3(0.06, 0.02, 0.0), vec3(1.0, 1.0, 1.0)) : vec3(0.9, 1.0, 0.9);
		col = mix(col, core, pow(g, 6.0) * 0.5);
	} else if (kind < 14.5) {
		// Ring band (shock ring).
		float d = length(p);
		float w = 1.0 - abs(d - p2) / max(p3, 0.01);
		a = (d < 1.0 && w > 0.0) ? w * w : 0.0;
	} else if (kind < 15.5) {
		// Jet: hot thrust glow leaving a nozzle along +y (along px from the nozzle), widening and
		// cooling with distance, flickering with the burn; a white-hot spot at the nozzle.
		float u = clamp(p.y / max(p0, 1.0), 0.0, 1.0);
		float w = max(p1, 0.5) * (1.0 + 0.9 * u);
		float flick = 0.82 + 0.18 * sin(t * 47.0 + p.y * 0.55 + seed * 6.283) * (0.5 + 0.5 * Noise(vec2(t * 13.0, seed * 17.0)));
		float plume = exp(-(p.x * p.x) / (w * w)) * pow(1.0 - u, 1.5) * step(-0.5, p.y) * flick;
		float core = exp(-dot(p, p) / max(p1 * p1 * 0.8, 0.3));
		col = mix(col, vec3(1.0, 0.97, 0.88), clamp(core + (1.0 - u) * plume * 0.4, 0.0, 1.0));
		a = clamp(plume + core * 1.2, 0.0, 1.0) * Ends(p.y, p0, 1.5);
	} else if (kind < 16.5) {
		// Air blast under a hover craft (shaderfx.cpp Hover_Cushion). It leaves the hull's outline (an
		// ellipse along the craft's facing; the 0.38 / 0.25 radii copy ShaderFxLook::Cushion HULL_*),
		// blown down and out from under the skirt: on land uneven dust clumps, thicker toward the rear
		// when moving; on water the surface pressed down, wavelets and foam pushed out and spray at the
		// skirt. The plume that trails behind is kind 17. Per screen sector (8, from the +x axis toward
		// +y in the unsquashed ground frame, where p is) the C++ side tells where the ground is water
		// (p2 bits 0..7, bit 8 = the hull centre) and where it is at the hull's own height level
		// (p3 bits 0..7: elsewhere nothing is drawn; p3 / 256 = the hull facing in 128ths of a turn).
		// p0 = speed share 0..1, p1 = land strength 0..1, p4 = mode x 10 + the direction the air is
		// thrown (aft, 0..1 of a turn); mode 0 dust, 1 snow powder, 2 pavement.
		// v_color0.rgb = dust colour, a = overall strength (the craft's lift).
		float d = length(p);
		if (d >= 1.0) {
			discard;
		}
		float ang = atan2(p.y, p.x);
		float sec = fract(ang / 6.2831853 + 1.0) * 8.0;
		float i0 = floor(sec);
		float fs = sec - i0;
		float i1 = mod(i0 + 1.0, 8.0);
		float wm0 = mod(floor(p2 / exp2(i0)), 2.0);
		float wm1 = mod(floor(p2 / exp2(i1)), 2.0);
		float lv0 = mod(floor(p3 / exp2(i0)), 2.0);
		float lv1 = mod(floor(p3 / exp2(i1)), 2.0);
		float wcentre = mod(floor(p2 / 256.0), 2.0);
		float wsect = mix(wm0, wm1, smoothstep(0.0, 1.0, fs));
		float water = mix(wcentre, wsect, smoothstep(0.25, 0.7, d));
		float level = mix(1.0, mix(lv0, lv1, smoothstep(0.0, 1.0, fs)), smoothstep(0.3, 0.6, d));
		float mode = floor(v_texcoord2.w / 10.0 + 0.001);
		float aft_turn = v_texcoord2.w - mode * 10.0;
		vec2 aft = vec2(cos(aft_turn * 6.2831853), sin(aft_turn * 6.2831853));
		// The hull outline: elliptical, along the facing. rim = distance outside it in radii (first
		// order), ah = the angle round it, n = the outward normal in this frame.
		float hull_turn = floor(p3 / 256.0) / 128.0;
		vec2 fwd = vec2(cos(hull_turn * 6.2831853), sin(hull_turn * 6.2831853));
		vec2 lat = vec2(-fwd.y, fwd.x);
		vec2 hq = vec2(dot(p, fwd) / 0.38, dot(p, lat) / 0.25);
		float e = length(hq);
		vec2 hg = vec2(hq.x / 0.38, hq.y / 0.25);
		float hgl = max(length(hg), 0.001);
		float rim = max(e - 1.0, 0.0) * e / hgl;
		float ah = atan2(hq.y, hq.x);
		vec2 n = (fwd * hg.x + lat * hg.y) / hgl;
		float behind = max(dot(n, aft), 0.0);
		float side = abs(n.x * aft.y - n.y * aft.x);
		float dirw = mix(1.0, 0.3 + 1.25 * behind + 0.4 * side, p0);
		float edge = 1.0 - smoothstep(0.72, 1.0, d);

		// Land: clumps of dust thrown out from the rim in bursts (two noise fields drifting apart in
		// time), reaching further aft the faster the craft goes.
		float ph = seed * 31.0;
		float freq = (mode > 0.5 && mode < 1.5) ? 1.7 : 1.0;
		float clump = Fbm(vec2(ah * 2.2 * freq + ph, rim * 7.0 * freq - t * 1.9));
		float burst = Noise(vec2(ah * 1.1 + ph * 0.7, t * 1.15 + seed * 9.0));
		float reach = 0.16 + 0.14 * burst + 0.30 * p0 * behind;
		float radial = smoothstep(0.78, 1.0, e) * (1.0 - smoothstep(0.35 * reach, reach, rim));
		float grain = 0.7 + 0.6 * Noise(vec2(ah * 8.0 + ph, rim * 30.0 - t * 3.5));
		float dust = smoothstep(0.36, 0.85, clump * 0.75 + burst * 0.5) * radial * dirw * grain * edge;
		dust *= p1 * ((mode > 1.5) ? 0.18 : 1.0);
		vec3 dcol = col * (0.82 + 0.3 * clump);

		// Water: soft pressed-water trough depression under the skirt, broken turbulent outward spray foam,
		// and fine aerated mist; the wake plume behind is kind 17.
		float swell_n = Fbm(vec2(ah * 3.2 + ph, rim * 6.5 - t * 1.4));
		float spray_n = Noise(vec2(ah * 10.5 + ph * 1.3, rim * 18.0 - t * 3.8));
		float reach_w = 0.24 + 0.18 * swell_n + 0.22 * p0 * behind;
		float radial_w = smoothstep(0.0, 0.05, rim) * (1.0 - smoothstep(0.28 * reach_w, reach_w, rim));
		float foam_patch = smoothstep(0.42, 0.86, swell_n * 0.68 + spray_n * 0.45) * radial_w;
		float skirt_mist = smoothstep(0.48, 0.90, spray_n * 0.65 + swell_n * 0.45) * exp(-pow((rim - 0.06) / 0.08, 2.0)) * 0.78;
		float wfoam = clamp((foam_patch + skirt_mist) * dirw, 0.0, 1.0) * edge;
		float trough = (1.0 - smoothstep(0.0, 0.34, rim)) * (0.26 + 0.14 * (1.0 - swell_n)) * edge;
		vec3 trough_col = vec3(0.06, 0.20, 0.30);
		vec3 wcol = vec3(0.86, 0.94, 0.99);

		float s = v_color0.a * level;
		float la = dust * (1.0 - water) * s;
		float wa = wfoam * water * s;
		float da = trough * water * s;
		float sum_a = la + wa + da;
		float alpha = clamp(sum_a, 0.0, 0.85);
		if (alpha <= 0.003) {
			discard;
		}
		float scale_a = (sum_a > 0.001) ? (alpha / sum_a) : 1.0;
		vec3 rgb = (dcol * la + wcol * wa + trough_col * da) * scale_a;
		gl_FragColor = vec4(rgb, alpha);
		return;
	} else if (kind > 34.5) {
		// Aircraft contrail (shaderfx.cpp Draw_Contrails): a dense, finely streaked line when fresh that billows, frays and breaks
		// into drifting wisps. The noise is fixed to the trail and turns over slowly with age, so nothing crawls along it.
		float wear = smoothstep(0.02, 0.70, age);
		float torn = clamp(wear + 0.65 * t, 0.0, 1.0);
		vec2 q = vec2(p.y, p.x) + vec2(seed * 913.0, seed * 377.0);
		float roll = age * 2.2;
		if (p2 > 0.5) {
			vec2 o = vec2(seed * 913.0, seed * 377.0);
			float r2 = dot(p, p);
			float n1 = Fbm(p * 1.5 + o + vec2(roll, -roll * 0.6));
			float n2 = Fbm(p * 4.3 + o + n1 * 1.5);
			float core = exp(-3.0 * r2) * (1.0 - smoothstep(0.70, 1.0, r2));
			a = core * smoothstep(0.28, 0.68, n1 * 0.5 + n2 * 0.5 + core * 0.22 - 0.06) * 1.3 * p1 * v_color0.a;
			if (a <= 0.003) {
				discard;
			}
			col *= 0.78 + 0.40 * n2 - 0.08 * p.y;
			gl_FragColor = vec4(col * a, a);
			return;
		}
		float big = Fbm(q * 0.040 + vec2(roll, -roll * 0.7));
		float fine = Fbm(q * 0.125 + vec2(-roll * 1.3, roll) + big * 1.6);
		float x = p.x / max(p0, 0.5) + (big - 0.5) * 1.7 * torn;
		float body = exp(-2.6 * x * x);
		float streak = 0.80 + 0.40 * Noise(vec2(p.y * 0.035 + seed * 71.0, p.x * 1.3));
		float billow = big * 0.50 + fine * 0.50;
		float cover = smoothstep(0.30, 0.66, billow + 0.34 * body - 0.10 * torn);
		float edge = 1.0 - smoothstep(1.35, 1.60, abs(p.x) / max(p0, 0.5));
		a = body * mix(streak, cover * 1.25, torn) * edge * p1;
		// Lit from above: the folds of older vapour show a little shade.
		col *= mix(1.0, 0.74 + 0.46 * fine, torn);
	} else if (kind > 33.5) {
		// Amphibious curling bow-wave spray sheet (p2 < 0.5) and bank-masked shoreline foam/V-crest wash (p2 >= 0.5)
		// (amphibfx.cpp, GPU_CFX_BOW_WAVE = 34).
		float u = clamp(age, 0.0, 1.0);
		if (p2 < 0.5) {
			// Mode 0: curling water-spray sheet (local x in -1..1 across face, y in 0 base .. 1 crest).
			// p0 = scale, p1 = cascade mode (0 outward curl, 1 downward climbing sheet), p3 = curl bias (-1..1).
			float k = max(p0, 0.5);
			float casc = step(0.5, p1);
			float rise = 1.0 - pow(max(1.0 - min(u / 0.28, 1.0), 0.0), 2.2);
			float settle = 1.0 - smoothstep(0.42, 1.0, u) * 0.56;
			float crest_h = mix(rise * settle, 0.86 - 0.52 * u, casc);
			float yn = p.y / max(crest_h, 0.08);

			// Curved curling spine: sweeps outward toward p3 as height increases.
			float spine_x = p3 * (0.16 + 0.52 * yn * yn) * (0.50 + 0.50 * u);
			float dx = p.x - spine_x;
			float sheet_w = mix(0.46, 0.24, clamp(yn, 0.0, 1.0)) * (0.82 + 0.38 * u);
			float foot = smoothstep(0.0, 0.14, p.y);
			float top_cut = 1.0 - smoothstep(0.76, 1.04, yn);
			float edge_x = 1.0 - smoothstep(0.76, 1.0, abs(p.x));

			float flow_n = Fbm(vec2(dx * 5.2 + seed * 19.0, yn * 4.5 - u * 5.5 + seed * 7.0));
			float fine_n = Noise(vec2(p.x * 11.0 + seed * 31.0, p.y * 9.0 - u * 7.5));

			// Translucent liquid ribbon body + frothy curling crest lip.
			float body_mask = exp(-(dx * dx) / max(sheet_w * sheet_w, 0.02)) * foot * top_cut * edge_x;
			float body = body_mask * (0.48 + 0.62 * flow_n);
			float lip_y = mix(0.78, 0.42, casc);
			float lip_band = exp(-pow((yn - lip_y) / 0.20, 2.0)) * exp(-(dx * dx) / max(sheet_w * sheet_w * 1.45, 0.03));
			float lip = lip_band * (0.50 + 0.72 * fine_n) * edge_x;

			// Breaking spray droplets detaching above and outward from the curling lip.
			vec2 dcell = floor(p * vec2(7.5 * k, 6.5 * k) + vec2(seed * 17.0 - p3 * u * 2.5, -u * 4.5));
			vec2 dfrac = fract(p * vec2(7.5 * k, 6.5 * k) + vec2(seed * 17.0 - p3 * u * 2.5, -u * 4.5)) - 0.5;
			float dh = Hash12(dcell);
			vec2 doff = vec2(Hash12(dcell + 3.1), Hash12(dcell + 7.9)) - 0.5;
			float drop = (1.0 - smoothstep(0.11, 0.27, length(dfrac - doff * 0.45))) * step(0.56 + 0.26 * u, dh);
			float drop_env = smoothstep(0.15, 0.45, p.y) * (1.0 - smoothstep(0.84, 1.06, yn + 0.08)) * edge_x;

			float env = smoothstep(0.0, 0.08, u) * (1.0 - smoothstep(0.54, 1.0, u));
			float foam_k = clamp(lip * 1.15 + drop * drop_env * 0.95 + body * 0.35 * fine_n, 0.0, 1.0);
			vec3 water_col = col * vec3(0.58, 0.78, 0.88);
			vec3 foam_col = mix(col, vec3(0.93, 0.98, 1.0), 0.78);
			col = mix(water_col, foam_col, foam_k);
			a = clamp((body * 0.65 + lip * 0.88 + drop * drop_env * 0.82) * env, 0.0, 0.86);
		} else {
			// Mode 1: bank-masked oriented shoreline foam collar & V-crest wash (local x along axis, y across beam).
			// p0 = V-crest strength (0..1), p3 = 9-bit water mask (bits 0..7 perimeter sectors + bit 8 center).
			float d = length(p);
			if (d >= 1.0) {
				discard;
			}
			float ang = atan2(p.y, p.x);
			float sec = fract(ang / 6.2831853 + 1.0) * 8.0;
			float i0 = floor(sec);
			float fs = sec - i0;
			float i1 = mod(i0 + 1.0, 8.0);
			float wm0 = mod(floor(p3 / exp2(i0)), 2.0);
			float wm1 = mod(floor(p3 / exp2(i1)), 2.0);
			float wcentre = mod(floor(p3 / 256.0), 2.0);
			float wsect = mix(wm0, wm1, smoothstep(0.0, 1.0, fs));
			float water_mask = mix(wcentre, wsect, smoothstep(0.16, 0.62, d));
			if (water_mask <= 0.01) {
				discard;
			}

			// Crescent bow-wave crest curving forward along +p.x plus twin trailing V-arms.
			float front_x = 0.08 + 0.56 * sqrt(max(u, 0.001)) - 0.44 * p.y * p.y;
			float wob = (Fbm(p * 4.2 + vec2(seed * 23.0, -t * 0.9)) - 0.5) * 0.14;
			float crest = exp(-pow((p.x + wob - front_x) / 0.18, 2.0)) * (1.0 - smoothstep(0.65, 1.0, abs(p.y)));
			float v_y = 0.24 + 0.46 * clamp(-p.x + 0.45, 0.0, 1.2);
			float v_arm = exp(-pow((abs(p.y) + wob * 0.6 - v_y) / 0.16, 2.0)) * smoothstep(0.35, -0.15, p.x) * p0;

			float foam_n = Fbm(p * 6.8 + vec2(seed * 37.0, t * 1.3));
			float spray_n = Noise(p * 13.0 + vec2(seed * 19.0, -t * 2.6));
			float froth = smoothstep(0.34, 0.80, foam_n * 0.70 + spray_n * 0.42);
			float trough = smoothstep(front_x - 0.36, front_x - 0.06, p.x) * (1.0 - smoothstep(front_x - 0.02, front_x + 0.12, p.x)) * (1.0 - u) * 0.26;
			float rim = 1.0 - smoothstep(0.74, 1.0, d);
			float env = smoothstep(0.0, 0.08, u) * (1.0 - smoothstep(0.46, 1.0, u));

			float fa = clamp((crest * (0.48 + 0.68 * froth) + v_arm * (0.35 + 0.65 * froth)) * rim * env * water_mask, 0.0, 0.78);
			float ta = clamp(trough * rim * env * water_mask, 0.0, 0.30);
			float sum_a = fa + ta;
			if (sum_a <= 0.003) {
				discard;
			}
			vec3 trough_col = vec3(0.07, 0.22, 0.32);
			vec3 foam_col = mix(col, vec3(0.92, 0.97, 1.0), clamp(froth * 0.85, 0.0, 1.0));
			col = (foam_col * fa + trough_col * ta) / sum_a;
			a = clamp(sum_a, 0.0, 0.78);
		}
	} else if (kind > 32.5) {
		// Angular two-toned tumbling crust shard (kind 33, shaderfx.cpp Burrow_Site):
		// p in -1..1, p0/p1 launch pixel on s_cfxGround, p2 style (0 slab, 1 grit), p3 sun azimuth rad, p4 total spin rad, age flight 0..1.
		float u = clamp(age, 0.0, 1.0);
		float rot = seed * 6.2831853 + u * v_texcoord2.w;
		float cs = cos(rot);
		float sn = sin(rot);
		vec2 rp = vec2(p.x * cs - p.y * sn, p.x * sn + p.y * cs);
		float flip = cos(u * v_texcoord2.w * 1.25 + seed * 11.3);
		float foreshorten = (p2 > 0.5) ? 0.85 : (0.48 + 0.52 * abs(flip));
		vec2 q = vec2(rp.x, rp.y / foreshorten);

		// 5-sided irregular convex shard polygon (angular rock/sod/snow chunk, never a soft round ball).
		float d = -10.0;
		for (int i = 0; i < 5; ++i) {
			float fi = float(i);
			float a_edge = (fi + 0.38 * (Hash12(vec2(fi + 1.1, seed * 37.0)) - 0.5)) * 1.2566371;
			float r_edge = (p2 > 0.5 ? 0.58 : 0.68) + 0.24 * Hash12(vec2(fi + 9.3, seed * 53.0));
			d = max(d, dot(q, vec2(cos(a_edge), sin(a_edge))) - r_edge);
		}
		float body = 1.0 - smoothstep(-0.10, 0.05, d);
		if (body <= 0.004) {
			discard;
		}
		float grain = Fbm(q * 3.8 + vec2(seed * 23.0, seed * 11.0));
		vec3 sub_col = col * (0.76 + 0.36 * grain);
		vec3 surf_col = sub_col;
		if (u_cfxGround.z > 0.5) {
			surf_col = texture2DLod(s_cfxGround, Cfx_Ground_Uv(vec2(p0, p1)), 0.0).rgb * (0.86 + 0.24 * grain);
		}
		// Tumble favors the torn surface crust (~70%) and flashes the subsoil underside (~30%) as the slab flips.
		float top_face = smoothstep(-0.42, 0.14, flip);
		float bevel = smoothstep(-0.24, -0.02, d);
		vec3 base_c = mix(sub_col, surf_col, top_face * (1.0 - 0.30 * bevel));
		vec2 sun2 = vec2(cos(p3), sin(p3));
		float facet_lit = clamp(0.88 + 0.30 * dot(normalize(p + vec2(0.001, 0.001)), sun2) + 0.14 * top_face, 0.64, 1.32);
		col = base_c * facet_lit;
		a = body;
	} else if (kind > 31.5) {
		// Displaced real-terrain burrow collar (kind 32, shaderfx.cpp Burrow_Site):
		// p in ground-ellipse radii (top extended past -1 to accommodate upward heave), p0 rim lift px, p1 hole openness 0..1,
		// p2 = mat (0 dirt/rough, 1 grass, 2 sand, 3 snow, 4 tib/swamp) + 8 * front_pass, p3 sun azimuth rad, p4 plow rad (<-9 radial).
		float mode = floor(p2 + 0.001);
		float mat = mod(mode, 8.0);
		float front_pass = step(7.5, mode);
		float lift_px = max(p0, 0.0);
		float hole_open = clamp(p1, 0.0, 1.0);
		float breach = smoothstep(0.22, 0.52, age);
		float is_sand = step(1.5, mat) * (1.0 - step(2.5, mat));
		float is_snow = step(2.5, mat) * (1.0 - step(3.5, mat));
		float is_tib = step(3.5, mat);

		// Map screen-shifted point back onto the ground ellipse so upturned crust rises cleanly into the padded top area.
		float r_raw = length(p);
		if (r_raw >= 1.18) {
			discard;
		}
		float crack = 0.0;
		float rim_edge = 0.0;
		float pit_mask = 0.0;
		float outer_ao = 0.0;
		float H = Burrow_Height(p, seed, age, hole_open, mat, v_texcoord2.w, t, crack, rim_edge, pit_mask, outer_ao);

		// Finite-difference slope for crisp directional relief lighting on the buckled surface.
		float eps = 0.035;
		float dc = 0.0;
		float dr = 0.0;
		float dp = 0.0;
		float da = 0.0;
		float Hx = Burrow_Height(p + vec2(eps, 0.0), seed, age, hole_open, mat, v_texcoord2.w, t, dc, dr, dp, da);
		float Hy = Burrow_Height(p + vec2(0.0, eps), seed, age, hole_open, mat, v_texcoord2.w, t, dc, dr, dp, da);
		vec2 slope = clamp(vec2(H - Hx, H - Hy) / eps, vec2(-2.2, -2.2), vec2(2.2, 2.2));

		float r_fade = 1.0 - smoothstep(0.82, 1.0, r_raw);
		float grain = Fbm(p * 7.5 + vec2(seed * 29.0, seed * 13.0));
		float speck = Noise(p * 18.0 + vec2(seed * 41.0, seed * 7.0));

		// Sample the actual pre-sprite rendered terrain, displaced upward by H * lift_px and peeled outward from the hole.
		vec2 rad_dir = (r_raw > 0.001) ? (p / r_raw) : vec2(0.0, 0.0);
		float lift = H * lift_px;
		vec2 peel = rad_dir * vec2(1.0, 0.5) * (breach * H * lift_px * mix(0.42, 0.28, is_sand));
		vec2 frag_px = Cfx_Frag_Px(gl_FragCoord.xy);
		vec3 surf = col;
		if (u_cfxGround.z > 0.5) {
			vec2 src_px = frag_px + vec2(-peel.x, lift - peel.y);
			surf = texture2DLod(s_cfxGround, Cfx_Ground_Uv(src_px), 0.0).rgb;
		}

		// Directional relief shading on the buckled terrain crust from the frame's sun azimuth.
		vec2 sun2 = vec2(cos(p3), sin(p3));
		float slope_dot = dot(slope, sun2) + (speck - 0.5) * 0.20;
		float relief = clamp(1.0 + slope_dot * mix(0.42, 0.30, is_sand) * clamp(lift_px / 9.0, 0.25, 1.20), 0.58, 1.32);
		vec3 crust_c = surf * relief;
		if (is_snow > 0.5) {
			// Crisp bright edge catch on tilted snow slabs facing the light.
			crust_c += vec3(0.06, 0.07, 0.09) * clamp(slope_dot, 0.0, 1.0) * H;
		}

		// Exposed subsoil in torn inner rim, fracture seams, and a messy displaced-volume spoil apron radiating outward.
		float sub_lit = clamp(0.72 + 0.28 * grain + 0.24 * dot(rad_dir, sun2), 0.48, 1.18);
		vec3 sub_c = col * sub_lit * (0.86 + 0.26 * speck);
		// Radial smeared spoil & scattered broken rubble clumps resting around the rim (shows where displaced volume went).
		float smear_n = Fbm(p * 4.4 + vec2(seed * 17.0, seed * 31.0));
		float clod_n = Noise(p * 13.5 + vec2(seed * 53.0, seed * 19.0));
		float spoil_ring = smoothstep(0.20, 0.42, r_raw) * (1.0 - smoothstep(0.68, 0.96, r_raw + (smear_n - 0.5) * 0.26));
		float spoil_smear = smoothstep(0.36, 0.78, smear_n * 0.85 + grain * 0.35) * spoil_ring * breach;
		float spoil_clods = smoothstep(0.62, 0.86, clod_n * 0.70 + smear_n * 0.45) * spoil_ring * breach;
		float churn = smoothstep(0.46, 0.82, grain * 0.72 + speck * 0.38) * H * breach * mix(0.62, 0.38, is_sand);
		float sub_mix = clamp(
			rim_edge * 0.92
			+ crack * mix(0.76, 0.62, is_snow)
			+ churn
			+ spoil_smear * mix(0.46, 0.28, is_snow)
			+ spoil_clods * mix(0.72, 0.52, is_snow),
			0.0, 1.0);
		vec3 body_c = mix(crust_c, sub_c, sub_mix);
		// Subtle sunlit top-highlight & base-shadow on individual spoil clumps so the apron reads as bumpy loose rubble.
		body_c *= 1.0 + spoil_clods * (0.22 * dot(rad_dir, sun2) - 0.14);

		// Fracture seam shadow & subtle Tiberium fissure glow on mutated/Tiberium ground.
		body_c *= 1.0 - mix(0.44, 0.30, is_snow) * crack * (1.0 - 0.5 * is_sand);
		if (is_tib > 0.5) {
			body_c += vec3(0.05, 0.20, 0.04) * (crack * 0.85 + rim_edge * 0.55) * (0.7 + 0.3 * sin(t * 2.4 + seed * 12.0));
		}

		// Outer hinge contact shadow on breached collars, weighted to the lee/shadowed side away from the sun.
		float lee = 0.55 + 0.45 * clamp(-dot(rad_dir, sun2), 0.0, 1.0);
		float ao_k = outer_ao * lee * clamp(lift_px / 9.0, 0.20, 1.0) * mix(0.28, 0.16, is_sand);
		body_c *= 1.0 - ao_k;

		// Central breach cavity: dark shadowed pit while open, filling in with slumped churned subsoil after the unit leaves.
		vec3 pit_open_c = col * (mix(0.18, 0.30, is_snow) + 0.14 * grain);
		vec3 pit_fill_c = col * (mix(0.52, 0.64, is_snow) + 0.24 * grain) * (0.86 + 0.22 * speck);
		vec3 pit_c = mix(pit_fill_c, pit_open_c, hole_open);
		body_c = mix(body_c, pit_c, pit_mask);

		if (front_pass > 0.5) {
			// Hull-hugging upturned south/front spoil & crust collar drawn in GPU_CFX_WORLD over the vehicle's lower armor.
			// Deliberately overlaps slightly inward across the pit rim with jagged clumpy teeth to hide the hard horizontal cut.
			float front_y = smoothstep(-0.08, 0.14, p.y);
			float jag = (Fbm(p * 8.5 + vec2(seed * 37.0, seed * 19.0)) - 0.5) * 0.22;
			float inner_hug = smoothstep(0.16 + jag, 0.34 + jag, r_raw);
			float outer_fall = 1.0 - smoothstep(0.56, 0.88, r_raw + jag * 0.7);
			float lip_crest = clamp(smoothstep(0.06, 0.32, H) + inner_hug * outer_fall * (0.55 + 0.45 * smear_n), 0.0, 1.0);
			// Mix pushed-up crumbled spoil & torn surface crust right at the hull seam.
			float seam_spoil = inner_hug * (1.0 - smoothstep(0.32, 0.56, r_raw)) * (0.55 + 0.45 * clod_n);
			vec3 lip_c = mix(body_c, mix(crust_c, sub_c, mix(0.55, 0.32, is_snow)), seam_spoil);
			float front_a = front_y * inner_hug * outer_fall * lip_crest * breach * r_fade;
			if (front_a <= 0.005) {
				discard;
			}
			col = lip_c;
			a = front_a;
		} else {
			// Full ground-layer displaced collar, cracks, displaced spoil apron, outer AO, and breach cavity.
			float dist_cov = clamp(
				smoothstep(0.03, 0.19, H)
				+ crack * 0.92
				+ pit_mask
				+ outer_ao * 0.55
				+ rim_edge * 0.88
				+ spoil_smear * 0.72
				+ spoil_clods * 0.85,
				0.0, 1.0);
			float ground_a = dist_cov * r_fade;
			if (ground_a <= 0.005) {
				discard;
			}
			col = body_c;
			a = ground_a;
		}
	} else if (kind > 30.5) {
		// Vein tendril cord (kind 31): one piece of one sinew cord of a braided tendril (shaderfx.cpp Draw_Tendril), a capsule
		// from along 0 to p0. Dark red-brown muscle with pale tendon fibres winding along it; matte, no highlight. A taut cord
		// pales toward the tendon colour and its fine striations spread. Age carries the braid shade (1 on the near side of the
		// tendril's path). The tendon colour is ShaderFxLook::VeinTendril::TENDON_R/G/B.
		float len = max(p0, 0.001);
		float s = clamp(p.y / len, 0.0, 1.0);
		float w = max(mix(p1, p2, s), 0.3);
		float d = length(vec2(p.x, p.y - clamp(p.y, 0.0, len))) / w;
		float edge = 1.0 - smoothstep(1.0 - 0.8 / w, 1.0 + 0.4 / w, d);
		float nx = clamp(p.x / w, -1.0, 1.0);
		float nz = sqrt(max(1.0 - nx * nx, 0.0));
		float strain = clamp(v_texcoord2.w, 0.0, 1.0);
		float along = p3 + p.y;
		vec3 tendon = vec3(0.80, 0.71, 0.58);
		float wind = 0.55 * sin(along * 0.45 + seed * 6.2831853);
		float fibre = 1.0 - smoothstep(0.10, 0.34, abs(nx - wind));
		float fibre2 = 1.0 - smoothstep(0.06, 0.22, abs(nx + 0.7 * wind - 0.15));
		float stria = 0.5 + 0.5 * cos((along / (1.8 * (1.0 + 0.6 * strain)) + seed * 11.0) * 6.2831853);
		float mottle = Noise(vec2(along * 0.30 + seed * 13.0, nx * 1.5));
		vec3 flesh = col * (0.85 + 0.30 * mottle) * (1.0 - 0.12 * stria);
		float pale = clamp(fibre * (0.50 + 0.35 * strain) + fibre2 * 0.25, 0.0, 1.0);
		vec3 tissue = mix(flesh, tendon * (0.82 + 0.18 * mottle), pale);
		tissue = mix(tissue, tendon * 0.85, strain * 0.35);
		float shade = (0.40 + 0.52 * nz + 0.08 * nx) * clamp(age, 0.0, 1.0);
		col = tissue * shade;
		a = edge;
	} else if (kind > 29.5) {
		// Explosion pressure front (shaderfx.cpp Draw_Fire_Ring / Draw_Ion_Front, GPU_CFX_SHOCK_FRONT = 30):
		// p2 < 0.5: ground-scoured turbulent dust & debris Mach billows across a 3D rolling shell (y 0 trailing skirt .. 1 leading Mach edge)
		// p2 < 1.5: fleeting transonic Wilson condensation / ionized Mach vapor wisps along peak overpressure surges
		// p2 >= 1.5: orbital Ion Cannon standing plasma front (Draw_Ion_Front)
		float y = clamp(p.y, 0.0, 1.0);
		if (p2 >= 1.5) {
			vec2 q = vec2(cos(p.x), sin(p.x)) * max(p0 * 0.07, 1.5) + vec2(seed * 17.0, seed * 5.0);
			float n = Fbm(q + vec2(0.0, y * 1.4 - t * 0.9));
			float n2 = Noise(q * 2.6 + vec2(y * 3.5 - t * 2.1, 3.7));
			float top = 0.46 + 0.54 * n;
			float body = (1.0 - smoothstep(top * 0.42, top, y)) * smoothstep(0.0, 0.14 + 0.08 * n2, y);
			float dens = body * mix(1.0, 0.38, y) * (0.42 + 0.38 * n2 + 0.38 * n);
			col = col * (0.84 + 0.30 * y);
			a = clamp(dens, 0.0, 1.0) * (1.0 - 0.38 * age);
		} else if (p2 < 0.5) {
			float seg_u = clamp((p.x - v_texcoord2.w) * 7.6394373, 0.0, 1.0);
			float lobe = clamp(mix(p1, p3, seg_u), 0.0, 1.2);
			if (lobe <= 0.015) {
				discard;
			}
			vec2 dir2 = vec2(cos(p.x), sin(p.x));
			vec2 q = dir2 * clamp(p0 * 0.055, 1.6, 8.5) + vec2(seed * 23.0, seed * 11.0);
			float warp = Fbm(q * 0.85 + vec2(t * 0.45, -t * 0.55)) - 0.5;
			float billow = Fbm(q * 1.35 + vec2(warp * 1.5, y * 2.2 - age * 1.8 - t * 0.85));
			float fine = Noise(q * 3.6 + vec2(y * 4.4 - t * 2.1, warp * 2.4 + 4.1));
			float crest = clamp(0.52 + 0.28 * billow + 0.12 * warp, 0.36, 0.88);
			float trail = smoothstep(0.02 + 0.18 * (1.0 - billow), crest, y);
			float lead = 1.0 - smoothstep(crest, min(1.0, crest + 0.17 + 0.12 * fine), y);
			float cut = 0.33 + 0.38 * age - 0.30 * lobe;
			float clump = smoothstep(cut, cut + 0.34, billow * 0.70 + fine * 0.36) * smoothstep(0.02, 0.34, lobe);
			float lit = 0.68 + 0.46 * smoothstep(0.18, crest + 0.10, y) + 0.18 * (fine - 0.5);
			col = col * lit;
			a = clamp(trail * lead * clump * (1.04 - 0.54 * age), 0.0, 0.90);
		} else {
			float seg_u = clamp((p.x - v_texcoord2.w) * 7.6394373, 0.0, 1.0);
			float lobe = clamp(mix(p1, p3, seg_u), 0.0, 1.2);
			if (lobe <= 0.22) {
				discard;
			}
			vec2 dir2 = vec2(cos(p.x), sin(p.x));
			vec2 q = dir2 * clamp(p0 * 0.065, 2.0, 9.5) + vec2(seed * 31.0, seed * 13.0);
			float turb = Fbm(q * 1.45 + vec2(y * 2.6 - t * 1.9, -age * 2.2));
			float caust = Noise(q * 4.2 + vec2(-t * 3.1, y * 5.0));
			float crest = clamp(0.58 + 0.24 * turb, 0.40, 0.88);
			float sheet = exp(-pow((y - crest) / (0.13 + 0.10 * turb), 2.0)) * smoothstep(0.0, 0.22, y) * (1.0 - smoothstep(0.86, 1.0, y));
			float cut = 0.42 + 0.36 * age - 0.26 * lobe;
			float wisp = smoothstep(cut, cut + 0.32, turb * 0.68 + caust * 0.38) * smoothstep(0.22, 0.62, lobe);
			col = mix(col, vec3(0.92, 0.98, 1.0), 0.32 * clamp(caust, 0.0, 1.0));
			a = clamp(sheet * wisp * (1.0 - age) * (1.0 - 0.35 * age), 0.0, 0.78);
		}
	} else if (kind > 28.5) {
		// Procedural blast & chem splash (shaderfx.cpp, GPU_CFX_BLAST = 29):
		// p2 < 0.5: volumetric multi-billow blackbody fireball transitioning to rolling dark smoke
		// p2 < 1.5: concussive billowing smoke / dirt burst (ARTYHE, XGRY*, S_TUMU*, S_BANG*, DIRTEXPL)
		// p2 < 2.5: toxic-lime chemical splash spray crown (CHEMSPLT)
		// p2 >= 2.5: ionized Blue Tiberium crystalline plasma fireball cooling to crystal vapor
		float u = clamp(age, 0.0, 1.0);
		float sd = seed * 37.0;
		if (p2 < 0.5) {
			// Multi-billow volumetric blackbody fireball -> cooling rolling dark soot smoke.
			float expand = 0.34 + 0.66 * (1.0 - pow(1.0 - u, 2.0));
			float rise = 0.24 * u;
			vec2 bp = (p + vec2(0.0, rise)) / max(expand, 0.18);
			float d = length(bp);
			float edge_clip = 1.0 - smoothstep(0.76, 1.0, length(p));
			float dens = 0.0;
			float hot_sum = 0.0;
			float wsum = 0.0;
			for (int i = 0; i < 6; ++i) {
				float fi = float(i);
				float ang = fi * 1.0472 + sd * 0.7 + Hash12(vec2(fi, seed * 19.0)) * 0.9;
				float off_r = (i == 0) ? 0.0 : (0.20 + 0.22 * Hash12(vec2(fi + 3.1, seed * 29.0))) * (0.65 + 0.45 * u);
				float lift_i = (0.04 + 0.16 * Hash12(vec2(fi + 7.3, seed * 41.0))) * u;
				vec2 lc = vec2(cos(ang) * off_r, sin(ang) * off_r * 0.75 - lift_i);
				float lr = (i == 0) ? 0.56 : (0.34 + 0.16 * Hash12(vec2(fi + 11.7, seed * 53.0)));
				vec2 ld = (bp - lc) / lr;
				float r2 = dot(ld, ld);
				if (r2 < 1.45) {
					vec2 nq = ld * 1.6 + vec2(fi * 4.3 + sd, -t * 1.6 + u * 2.1);
					vec2 warp = vec2(Fbm(nq * 1.2), Fbm(nq * 1.2 + vec2(3.7, 1.9))) - 0.5;
					float turb = Fbm(nq + warp * 0.9);
					float th = clamp(1.0 - r2 * (0.72 + 0.52 * turb), 0.0, 1.0);
					float lobe_a = smoothstep(0.0, 0.36, th);
					float shade = 0.78 + 0.28 * clamp(-ld.y, -0.5, 1.0) + 0.22 * (turb - 0.5);
					float heat_l = clamp(th * (1.35 - 1.55 * u) + 0.35 * (turb - 0.35) * (1.0 - u), 0.0, 1.0);
					dens += lobe_a;
					hot_sum += lobe_a * heat_l;
					wsum += lobe_a * shade;
				}
			}
			float billow = (1.0 - exp(-1.55 * dens)) * edge_clip;
			float heat = (dens > 0.001) ? clamp(hot_sum / dens, 0.0, 1.0) : 0.0;
			float lit = (dens > 0.001) ? clamp(wsum / dens, 0.45, 1.25) : 0.8;
			float smoke_fade = 1.0 - smoothstep(0.58, 1.0, u);
			float fine = Noise(bp * 4.5 + vec2(sd, -t * 2.4)) - 0.5;
			float temp = clamp(heat * (1.15 + 0.25 * fine) * (1.0 - 0.45 * smoothstep(0.35, 0.85, u)), 0.0, 1.0);

			vec3 soot = vec3(0.11, 0.10, 0.10) * lit;
			vec3 fire = mix(vec3(0.45, 0.05, 0.01), vec3(0.98, 0.28, 0.03), smoothstep(0.08, 0.38, temp));
			fire = mix(fire, vec3(1.0, 0.72, 0.18), smoothstep(0.38, 0.68, temp));
			fire = mix(fire, vec3(1.0, 0.96, 0.76), smoothstep(0.68, 0.95, temp));
			float fire_share = smoothstep(0.08, 0.42, temp) * (1.0 - smoothstep(0.48, 0.88, u));
			col = mix(soot, fire * (0.95 + 0.45 * p3 * fire_share), fire_share);
			a = clamp(billow * mix(smoke_fade, 1.0, fire_share) * (1.0 - smoothstep(0.86, 1.0, d * 0.75)), 0.0, 0.96);
		} else if (p2 < 1.5) {
			// Concussive billowing smoke / dirt burst (ARTYHE, XGRY*, S_TUMU*, S_BANG*, DIRTEXPL).
			float expand = 0.28 + 0.72 * (1.0 - pow(1.0 - u, 2.2));
			float rise = 0.22 * u;
			vec2 bp = (p + vec2(0.0, rise)) / max(expand, 0.16);
			float edge_clip = 1.0 - smoothstep(0.76, 1.0, length(p));
			float dens = 0.0;
			float lsum = 0.0;
			float warm_sum = 0.0;
			for (int i = 0; i < 6; ++i) {
				float fi = float(i);
				float ang = fi * 1.0472 + sd * 0.5 + Hash12(vec2(fi + 1.3, seed * 23.0)) * 0.85;
				float off_r = (i == 0) ? 0.0 : (0.24 + 0.24 * Hash12(vec2(fi + 5.7, seed * 31.0))) * (0.60 + 0.45 * u);
				float lift_i = (0.05 + 0.15 * Hash12(vec2(fi + 9.1, seed * 47.0))) * u;
				vec2 lc = vec2(cos(ang) * off_r, sin(ang) * off_r * 0.72 - lift_i);
				float lr = (i == 0) ? 0.52 : (0.34 + 0.14 * Hash12(vec2(fi + 13.3, seed * 61.0)));
				vec2 ld = (bp - lc) / lr;
				float r2 = dot(ld, ld);
				if (r2 < 1.45) {
					vec2 nq = ld * 1.8 + vec2(fi * 3.7 + sd, -t * 1.2 + u * 1.6);
					float turb = Fbm(nq + (Fbm(nq * 1.3) - 0.5) * 0.75);
					float th = clamp(1.0 - r2 * (0.74 + 0.54 * turb), 0.0, 1.0);
					float lobe_a = smoothstep(0.0, 0.40, th);
					float shade = 0.74 + 0.30 * clamp(-ld.y + 0.2, -0.5, 1.0) + 0.20 * (turb - 0.5);
					float under = clamp(1.0 - r2, 0.0, 1.0) * clamp(ld.y + 0.5, 0.0, 1.0);
					dens += lobe_a;
					lsum += lobe_a * shade;
					warm_sum += lobe_a * under;
				}
			}
			float billow = (1.0 - exp(-1.45 * dens)) * edge_clip;
			float lit = (dens > 0.001) ? clamp(lsum / dens, 0.45, 1.25) : 0.85;
			float warm_k = (dens > 0.001) ? (warm_sum / dens) : 0.0;
			float flash = (1.0 - smoothstep(0.04, 0.30, u)) * p3 * warm_k;
			float env = smoothstep(0.0, 0.06, u) * (1.0 - smoothstep(0.48, 1.0, u));
			col = col * lit + vec3(1.0, 0.56, 0.16) * flash;
			a = clamp(billow * env, 0.0, 0.90);
		} else if (p2 < 2.5) {
			// Toxic-lime chemical splash spray & droplet crown (CHEMSPLT): upright x -1..1, y 0..1.
			float k = max(p0, 0.6);
			float crest_h = (1.0 - pow(max(1.0 - min(u / 0.32, 1.0), 0.0), 2.0)) * (1.0 - smoothstep(0.40, 1.0, u) * 0.65);
			float y_norm = p.y / max(crest_h, 0.08);
			float col_w = mix(0.24, 0.44, min(u * 2.2, 1.0)) * (1.0 - 0.45 * clamp(y_norm, 0.0, 1.0));
			float plume = exp(-(p.x * p.x) / max(col_w * col_w, 0.01)) * step(0.0, p.y) * (1.0 - smoothstep(0.70, 1.05, y_norm));
			float streak = Noise(vec2(abs(p.x) * 9.5 + sd, y_norm * 4.5 - u * 7.5));
			float spire = plume * (0.45 + 0.75 * streak);

			float spread = 0.24 + 0.56 * u;
			float jet_y = 0.74 * crest_h * (1.0 - pow(max((abs(p.x) - spread * 0.32) / max(spread, 0.1), 0.0), 1.6));
			float fan = exp(-pow(p.y - max(jet_y, 0.0), 2.0) / 0.020) * (1.0 - smoothstep(spread * 0.45, spread + 0.25, abs(p.x)));
			fan *= (0.40 + 0.80 * Noise(vec2(p.x * 11.0 + sd, p.y * 8.0 - u * 8.0)));

			vec2 dcell = floor(p * vec2(7.0 * k, 6.0 * k) + vec2(seed * 17.0, -u * 5.0));
			vec2 dfrac = fract(p * vec2(7.0 * k, 6.0 * k) + vec2(seed * 17.0, -u * 5.0)) - 0.5;
			float dh = Hash12(dcell);
			vec2 doff = vec2(Hash12(dcell + 2.3), Hash12(dcell + 6.7)) - 0.5;
			float drop = (1.0 - smoothstep(0.10, 0.28, length(dfrac - doff * 0.45))) * step(0.50 + 0.28 * u, dh);
			float drop_env = (1.0 - smoothstep(0.75, 1.0, abs(p.x))) * smoothstep(0.05, 0.35, p.y) * (1.0 - smoothstep(0.85, 1.05, y_norm + 0.12));

			float fade = smoothstep(0.0, 0.06, u) * (1.0 - smoothstep(0.58, 1.0, u));
			float toxic_k = clamp(spire * 0.6 + fan * 0.85 + drop * 0.9, 0.0, 1.0);
			col = mix(col, vec3(0.68, 1.0, 0.34), toxic_k);
			a = clamp((spire + fan * 0.85 + drop * drop_env * 0.95) * fade, 0.0, 0.94);
		} else {
			// Volumetric Blue Tiberium crystalline plasma fireball -> cooling ionized blue crystal vapor.
			float expand = 0.30 + 0.70 * (1.0 - pow(1.0 - u, 2.1));
			float rise = 0.22 * u;
			vec2 bp = (p + vec2(0.0, rise)) / max(expand, 0.18);
			float d = length(bp);
			float edge_clip = 1.0 - smoothstep(0.76, 1.0, length(p));
			float dens = 0.0;
			float hot_sum = 0.0;
			float wsum = 0.0;
			float facet_sum = 0.0;
			for (int i = 0; i < 6; ++i) {
				float fi = float(i);
				float ang = fi * 1.0472 + sd * 0.7 + Hash12(vec2(fi, seed * 19.0)) * 0.9;
				float off_r = (i == 0) ? 0.0 : (0.21 + 0.23 * Hash12(vec2(fi + 3.1, seed * 29.0))) * (0.62 + 0.48 * u);
				float lift_i = (0.04 + 0.16 * Hash12(vec2(fi + 7.3, seed * 41.0))) * u;
				vec2 lc = vec2(cos(ang) * off_r, sin(ang) * off_r * 0.74 - lift_i);
				float lr = (i == 0) ? 0.56 : (0.34 + 0.16 * Hash12(vec2(fi + 11.7, seed * 53.0)));
				vec2 ld = (bp - lc) / lr;
				float r2 = dot(ld, ld);
				if (r2 < 1.48) {
					vec2 nq = ld * 1.7 + vec2(fi * 4.3 + sd, -t * 1.9 + u * 2.2);
					vec2 warp = vec2(Fbm(nq * 1.25), Fbm(nq * 1.25 + vec2(3.7, 1.9))) - 0.5;
					float turb = Fbm(nq + warp * 0.85);
					float ridge = 1.0 - abs(2.0 * Noise(nq * 2.3 + warp * 1.1) - 1.0);
					float th = clamp(1.0 - r2 * (0.70 + 0.50 * turb), 0.0, 1.0);
					float lobe_a = smoothstep(0.0, 0.34, th);
					float shade = 0.78 + 0.28 * clamp(-ld.y, -0.5, 1.0) + 0.22 * (turb - 0.5);
					float heat_l = clamp(th * (1.42 - 1.48 * u) + 0.38 * (turb - 0.32) * (1.0 - u), 0.0, 1.0);
					dens += lobe_a;
					hot_sum += lobe_a * heat_l;
					wsum += lobe_a * shade;
					facet_sum += lobe_a * pow(clamp(ridge, 0.0, 1.0), 2.2);
				}
			}
			float billow = (1.0 - exp(-1.60 * dens)) * edge_clip;
			float heat = (dens > 0.001) ? clamp(hot_sum / dens, 0.0, 1.0) : 0.0;
			float lit = (dens > 0.001) ? clamp(wsum / dens, 0.45, 1.25) : 0.8;
			float caustic = (dens > 0.001) ? clamp(facet_sum / dens, 0.0, 1.0) : 0.0;
			float smoke_fade = 1.0 - smoothstep(0.56, 1.0, u);
			float fine = Noise(bp * 4.8 + vec2(sd, -t * 2.8)) - 0.5;
			float temp = clamp(heat * (1.18 + 0.26 * fine) * (1.0 - 0.42 * smoothstep(0.36, 0.88, u)) + caustic * 0.22 * (1.0 - u), 0.0, 1.0);

			vec3 vapor = vec3(0.09, 0.13, 0.20) * lit + vec3(0.05, 0.16, 0.30) * caustic * (1.0 - u);
			vec3 plasma = mix(vec3(0.06, 0.20, 0.72), vec3(0.12, 0.66, 1.0), smoothstep(0.06, 0.38, temp));
			plasma = mix(plasma, vec3(0.46, 0.90, 1.0), smoothstep(0.38, 0.70, temp));
			plasma = mix(plasma, vec3(0.94, 0.99, 1.0), smoothstep(0.70, 0.96, temp));
			float plasma_share = smoothstep(0.06, 0.40, temp) * (1.0 - smoothstep(0.50, 0.90, u));
			col = mix(vapor, plasma * (0.96 + 0.48 * p3 * plasma_share), plasma_share);
			a = clamp(billow * mix(smoke_fade, 1.0, plasma_share) * (1.0 - smoothstep(0.86, 1.0, d * 0.75)), 0.0, 0.96);
		}
	} else if (kind > 27.5) {
		// Crate VFX beam/column (shaderfx.cpp Draw_Crate_Effects, GPU_CFX_CRATE_FX = 28):
		// p.x in -1..1 across, p.y in 0 (base) .. 1 (top), p0 = mode (0 appear, 1 disappear, 2 capture), p1 = width factor.
		float u = clamp(age, 0.0, 1.0);
		float footing = smoothstep(0.0, 0.14, p.y);
		float clip_x = 1.0 - smoothstep(0.85, 1.0, abs(p.x));
		if (p0 < 0.5) {
			float bw = max(p1 * (1.0 - 0.35 * u), 0.12);
			float roof = 1.0 - smoothstep(0.55, 1.0, p.y);
			float scan_y = clamp(u * 0.92, 0.0, 0.90);
			float col_mask = exp(-(p.x * p.x) / (bw * bw * 0.45)) * footing * roof;
			float scan = exp(-pow((p.y - scan_y) / 0.10, 2.0)) * exp(-(p.x * p.x) / (bw * bw * 1.1)) * footing;
			float shim = 0.72 + 0.28 * Noise(vec2(p.x * 6.0 + seed * 17.0, p.y * 8.0 - t * 6.0));
			col = mix(col, vec3(1.0, 0.94, 0.72), clamp(scan * 0.8 + col_mask * 0.25, 0.0, 1.0));
			a = clamp((col_mask * 0.65 * shim + scan * 1.05) * clip_x, 0.0, 1.0);
		} else if (p0 < 1.5) {
			float bw = max(p1 * (0.75 + 0.35 * u), 0.15);
			float sway = (Noise(vec2(p.y * 4.0 - t * 2.4, seed * 19.0)) - 0.5) * 0.22 * (0.3 + p.y);
			float ribbon = exp(-pow((p.x - sway) / bw, 2.0));
			float mist = Fbm(vec2((p.x - sway) * 3.8 + seed * 13.0, p.y * 4.5 - t * 3.2 - u * 2.5));
			float env = footing * (1.0 - smoothstep(0.40 + 0.35 * u, 1.0, p.y));
			col = mix(col, vec3(1.0, 0.90, 0.56), clamp(mist * 0.45, 0.0, 1.0));
			a = clamp(ribbon * (0.35 + 0.75 * smoothstep(0.28, 0.82, mist)) * env * clip_x, 0.0, 1.0);
		} else {
			float bw = max(p1 * (0.95 - 0.45 * u), 0.12);
			float core = exp(-(p.x * p.x) / (bw * bw * 0.22));
			float halo = exp(-(p.x * p.x) / (bw * bw * 1.15));
			float streak = 0.62 + 0.38 * Noise(vec2(p.x * 10.0 + seed * 31.0, p.y * 5.0 - t * 11.0));
			float env = smoothstep(0.0, 0.08, p.y) * (1.0 - smoothstep(0.32, 1.0, p.y + 0.18 * u));
			col = mix(col, vec3(1.0, 0.98, 0.85), clamp(core * 0.72, 0.0, 1.0));
			a = clamp((core * 1.05 + halo * 0.55) * streak * env * clip_x, 0.0, 1.0);
		}
	} else if (kind > 26.5) {
		// Lightning bolt segment (shaderfx.cpp Draw_Bolt_Segment): capsule distance eliminates
		// quad end-seams completely; length-normalized halo gives an even translucent aura, and
		// ion strikes render fully electric emerald green at highest intensity.
		float len = max(p0, 1.0);
		float u = clamp(p.y / len, 0.0, 1.0);
		float env = sin(u * 3.14159265);
		float len_k = clamp(len / 20.0, 0.46, 1.0);
		float micro_k = smoothstep(3.5, 12.0, len);
		float jt = floor(t * 24.0) * 0.17;
		float j1 = Bolt_Kink(u * 2.4 + seed * 19.0, seed * 7.0 + 1.1);
		float j2 = Bolt_Kink(u * 6.2 + seed * 43.0, seed * 23.0 + jt * 0.5 + 3.7);
		float j3 = Bolt_Kink(u * 13.5 + seed * 89.0, seed * 51.0 + jt + 9.3);
		float jag = (0.62 * j1 + (0.27 * j2 + 0.11 * j3) * micro_k) * p3 * len_k * env;
		vec2 cp = vec2(p.x - jag, p.y - clamp(p.y, 0.0, len));
		float d = length(cp);

		float ion = clamp(v_texcoord2.w, 0.0, 1.0);
		float after = smoothstep(0.36, 0.96, age);
		float outer_r = p2 * 2.85 + p1 * 1.5;
		float quad_fade = 1.0 - smoothstep(outer_r * 0.52, outer_r * 0.96, d);
		if (quad_fade <= 0.002) {
			discard;
		}

		float core_hw = max(p1 * (0.72 + 0.28 * (1.0 - after)), 0.18);
		float core = exp(-(d * d) / max(core_hw * core_hw * 0.30, 0.04)) * (1.0 - 0.78 * after);
		float sheath = exp(-d / max(p1 * 1.12, 0.35)) * (1.0 - 0.30 * after);
		float halo = exp(-d / max(p2, 1.0));
		float wide_halo = exp(-(d * d) / max(p2 * p2 * 1.85, 6.0));
		float halo_norm = clamp(len / (len + p2 * 1.25), 0.16, 1.0) * 1.45;
		float axial = 0.88 + 0.12 * Noise(vec2(p.y * 0.14 - t * 18.0, seed * 31.0));

		vec3 ion_green = vec3(0.08, 0.96, 0.24);
		vec3 ion_sheath = vec3(0.18, 1.0, 0.34);
		vec3 ion_core = vec3(0.46, 1.0, 0.52);
		vec3 amb_halo = vec3(0.36, 0.62, 1.0);
		vec3 amb_core = vec3(0.88, 0.96, 1.0);
		vec3 halo_col = mix(amb_halo, ion_green, ion);
		vec3 sheath_col = mix(col, ion_sheath, ion);
		vec3 core_col = mix(amb_core, ion_core, ion);

		float core_i = core * (0.98 + 0.42 * ion) * axial;
		float sheath_i = sheath * (0.38 + 0.34 * ion) * axial;
		float halo_i = (halo * (0.08 + 0.13 * ion) + wide_halo * (0.02 + 0.07 * ion)) * halo_norm * (0.90 + 0.10 * axial);

		vec3 rgb = (core_col * core_i + sheath_col * sheath_i + halo_col * halo_i) * v_color0.a * quad_fade;
		float peak = max(max(rgb.r, rgb.g), rgb.b);
		if (peak > 1.0) {
			rgb = mix(rgb / peak, vec3(1.0, 1.0, 1.0), 0.16 * clamp(peak - 1.0, 0.0, 1.0) * (1.0 - 0.72 * ion));
		}
		float lum = clamp(max(max(rgb.r, rgb.g), rgb.b), 0.0, 1.0);
		if (lum <= 0.003) {
			discard;
		}
		gl_FragColor = vec4(rgb, lum);
		return;
	} else if (kind > 25.5) {
		// Procedural water splash plume (p2 < 0.5, upright quad x -1..1, y 0..1) or surface ripple/wake ring (p2 >= 0.5).
		if (p2 < 0.5) {
			float u = clamp(age, 0.0, 1.0);
			float k = max(p0, 0.5);
			// Vertical splash profile rises quickly and drops back down under gravity.
			float crest_h = (1.0 - pow(max(1.0 - min(u / 0.34, 1.0), 0.0), 2.0)) * (1.0 - smoothstep(0.42, 1.0, u) * 0.65);
			float y_norm = p.y / max(crest_h, 0.08);
			float base_w = mix(0.28, 0.42, min(u * 2.2, 1.0));
			float col_w = base_w * (1.0 - 0.48 * clamp(y_norm, 0.0, 1.0));
			float plume_mask = exp(-(p.x * p.x) / max(col_w * col_w, 0.01)) * step(0.0, p.y) * (1.0 - smoothstep(0.72, 1.05, y_norm));
			float streak = Noise(vec2(abs(p.x) * 9.0 + seed * 19.0, y_norm * 4.5 - u * 7.0));
			float spire = plume_mask * (0.45 + 0.75 * streak);

			// Ballistic outward crown jets.
			float spread = 0.22 + 0.52 * u;
			float jet_y = 0.72 * crest_h * (1.0 - pow(max((abs(p.x) - spread * 0.35) / max(spread, 0.1), 0.0), 1.6));
			float jet_dist = abs(p.y - max(jet_y, 0.0));
			float fan = exp(-(jet_dist * jet_dist) / 0.018) * (1.0 - smoothstep(spread * 0.45, spread + 0.25, abs(p.x)));
			float jet_noise = Noise(vec2(p.x * 11.0 + seed * 23.0, p.y * 8.0 - u * 8.5));
			fan *= (0.35 + 0.85 * jet_noise);

			// Droplets breaking off the crown and falling outward.
			vec2 dcell = floor(p * vec2(7.0 * k, 6.0 * k) + vec2(seed * 13.0, -u * 5.0));
			vec2 dfrac = fract(p * vec2(7.0 * k, 6.0 * k) + vec2(seed * 13.0, -u * 5.0)) - 0.5;
			float dh = Hash12(dcell);
			vec2 doff = vec2(Hash12(dcell + 2.3), Hash12(dcell + 6.7)) - 0.5;
			float drop = (1.0 - smoothstep(0.10, 0.28, length(dfrac - doff * 0.45))) * step(0.55 + 0.28 * u, dh);
			float drop_env = (1.0 - smoothstep(0.75, 1.0, abs(p.x))) * smoothstep(0.05, 0.35, p.y) * (1.0 - smoothstep(0.85, 1.05, y_norm + 0.12));

			float fade = smoothstep(0.0, 0.06, u) * (1.0 - smoothstep(0.62, 1.0, u));
			float white_k = clamp(spire * 0.65 + fan * 0.9 + drop * 0.8, 0.0, 1.0);
			col = mix(col, vec3(0.95, 0.99, 1.0), white_k);
			a = clamp((spire + fan * 0.85 + drop * drop_env * 0.95) * fade, 0.0, 0.95);
		} else {
			// Soft pressed-water trough depression + broken turbulent outward spray foam (no crisp concentric white rings).
			float u = clamp(age, 0.0, 1.0);
			float d = length(p);
			float front = 0.12 + 0.72 * sqrt(max(u, 0.001));
			float bw = max(p3 * 1.45, 0.08);
			float wob = (Fbm(p * 3.8 + vec2(seed * 29.0, -t * 0.75)) - 0.5) * 0.12;
			float swell = exp(-pow((d + wob - front) / bw, 2.0));
			float foam_n = Fbm(p * 6.5 + vec2(seed * 43.0, t * 1.1));
			float spray_n = Noise(p * 12.0 + vec2(seed * 17.0, -t * 2.4));
			float foam = smoothstep(0.38, 0.82, foam_n * 0.72 + spray_n * 0.38) * swell;
			float trough = smoothstep(0.0, 0.14, d) * (1.0 - smoothstep(max(front - 0.18, 0.05), front + 0.04, d)) * 0.28 * (1.0 - u);
			float rim_clip = (1.0 - smoothstep(0.80, 1.0, d)) * smoothstep(0.0, 0.06, d);
			float env = smoothstep(0.0, 0.07, u) * (1.0 - smoothstep(0.45, 1.0, u));
			vec3 trough_col = vec3(0.08, 0.24, 0.34);
			vec3 foam_col = mix(col, vec3(0.92, 0.97, 1.0), clamp(foam * 0.85, 0.0, 1.0));
			float fa = (foam * 0.72 + swell * foam_n * 0.32) * rim_clip * env;
			float ta = trough * rim_clip * env;
			float sum_a = fa + ta;
			a = clamp(sum_a, 0.0, 0.78);
			col = (sum_a > 0.001) ? (foam_col * fa + trough_col * ta) / sum_a : foam_col;
		}
	} else if (kind > 24.5) {
		// HDR anisotropic 4-point star crystal glint (kind 25, TWINKLE1..3 / Tiberium crystal sparks).
		float cs = cos(p1);
		float sn = sin(p1);
		vec2 q = vec2(p.x * cs - p.y * sn, p.x * sn + p.y * cs);
		float d = length(q);
		float sharp = max(p0, 3.0);
		float arm_x = exp(-abs(q.y) * sharp) * exp(-abs(q.x) * 2.2);
		float arm_y = exp(-abs(q.x) * sharp) * exp(-abs(q.y) * 2.2);
		vec2 d45 = vec2(q.x + q.y, q.x - q.y) * 0.7071;
		float sec_a = exp(-abs(d45.y) * sharp * 1.4) * exp(-abs(d45.x) * 3.8) * 0.45;
		float sec_b = exp(-abs(d45.x) * sharp * 1.4) * exp(-abs(d45.y) * 3.8) * 0.45;
		float core = exp(-(d * d) * 18.0);
		float halo = exp(-(d * d) * 4.5) * 0.45;
		float pulse = 0.75 + 0.25 * sin(t * 7.5 + seed * 40.0);
		float lum = (arm_x + arm_y + sec_a + sec_b + core * 1.3 + halo) * pulse * (1.0 - smoothstep(0.75, 1.0, d));
		col = mix(col, vec3(0.96, 1.0, 0.98), clamp(core * 0.85 + (arm_x + arm_y) * 0.35, 0.0, 1.0));
		a = clamp(lum * clamp(0.45 + 0.55 * age, 0.0, 1.0), 0.0, 1.0);
	} else if (kind > 23.5) {
		// Refractive faceted glowing Tiberium crystal shard (kind 24, DogShard / CRYSTAL4).
		float len = max(p0, 2.0);
		float hw = max(p1, 0.8);
		float tip = hw * 1.4;
		float u = clamp(p.y / len, 0.0, 1.0);
		float w = (p.y < 0.0) ? hw * clamp(1.0 + p.y / max(tip, 0.5), 0.0, 1.0) : hw * (1.0 - 0.78 * u);
		float rx = abs(p.x) / max(w, 0.25);
		float facet = 1.0 - smoothstep(0.70, 1.08, rx);
		float edge_rim = exp(-pow((rx - 0.65) / 0.24, 2.0)) * step(rx, 1.05);
		float spine = exp(-rx * rx * 5.0);
		float caustic = 0.65 + 0.35 * sin(p.y * 0.85 - t * 24.0 + rx * 4.0 + seed * 12.0);
		float ends = smoothstep(-tip - 0.5, -tip * 0.25, p.y) * (1.0 - smoothstep(len * 0.72, len, p.y));
		float tail_streak = (p.y > 0.0) ? exp(-abs(p.x) / max(hw * 0.65, 0.4)) * (1.0 - u) * 0.55 : 0.0;
		vec3 spine_col = (col.b > col.g) ? vec3(0.86, 0.98, 1.0) : vec3(0.88, 1.0, 0.84);
		col = mix(col, spine_col, clamp(spine * 0.85 + edge_rim * 0.45, 0.0, 1.0));
		a = clamp((facet * (0.65 + 0.35 * caustic) + edge_rim * 0.55 + spine * 0.7) * ends + tail_streak, 0.0, 1.0);
	} else if (kind > 22.5) {
		// Pressurized chemical liquid stream (shaderfx.cpp Chem_Stream_Particle, GPU_CFX_CHEM_SPRAY):
		// a focused bright toxic-lime liquid jet breaking into droplets and acidic spray mist.
		// p0 = segment length px, p1 = half width at start, p3 = half width at end, age = u0, p4 = u1.
		float len = max(p0, 1.0);
		float u_seg = clamp(p.y / len, 0.0, 1.0);
		float u = clamp(mix(age, v_texcoord2.w, u_seg), 0.0, 1.0);
		float hw = max(mix(max(p1, 1.0), max(p3, 1.0), u_seg), 1.5);
		float fade = max(3.0, min(8.0, hw * 0.45));
		float ends = smoothstep(-fade, fade * 0.65, p.y) * (1.0 - smoothstep(p0 - fade * 0.65, p0 + fade, p.y));
		float sd = seed * 31.0;

		float adv_t = t * 9.5;
		float bend = (Noise(vec2(u * 6.5 - adv_t * 0.45, sd * 0.7)) - 0.5) * hw * (0.12 + 0.45 * u);
		float lat = (p.x - bend) / hw;
		float r = abs(lat);

		vec2 wq = vec2(u * 11.0 - adv_t + sd, lat * 2.4 + sd * 0.37);
		vec2 warp = vec2(Fbm(wq * 1.3 + vec2(2.1, -t * 2.2)), Noise(wq * 1.9 + vec2(-t * 1.4, 5.3))) - 0.5;
		float stream_n = Fbm(wq + warp * 0.65);
		float fine_n = Noise(wq * 3.1 + warp * 1.1);

		// Tight core near nozzle; turbulent breaking liquid stream further out.
		float rim = mix(0.88, 0.62, u) + (stream_n - 0.5) * (0.28 + 0.44 * u) + (fine_n - 0.5) * 0.18;
		float body = (1.0 - smoothstep(rim * 0.48, rim, r)) * (1.0 - smoothstep(0.88, 1.0, r));
		float core = exp(-(lat * lat) / mix(0.14, 0.36, u)) * (0.85 + 0.30 * stream_n) * (1.0 - 0.45 * u * u);

		// Flying pressurized droplets & spray flecks breaking away from the liquid jet.
		vec2 dcell = floor(vec2(u * 26.0 - adv_t * 1.35 + sd, lat * 5.0));
		vec2 df = fract(vec2(u * 26.0 - adv_t * 1.35 + sd, lat * 5.0)) - 0.5;
		vec2 doff = (vec2(Hash12(dcell + 1.3), Hash12(dcell + 7.9)) - 0.5) * 0.45;
		float dkeep = step(mix(0.76, 0.48, u), Hash12(dcell + 13.7));
		float drop = (1.0 - smoothstep(0.14, 0.32, length(df - doff))) * dkeep * (1.0 - smoothstep(0.75, 1.02, r));

		float sheath = clamp(body * (0.72 + 0.35 * stream_n) + core * 0.55 + drop * 0.70, 0.0, 1.0);
		float tip_fade = 1.0 - 0.55 * pow(u, 2.2);
		float dens = clamp(sheath * tip_fade * ends, 0.0, 1.0);

		// Liquid chemical palette: deep toxic viridian -> vivid Tiberium emerald -> caustic lime highlight -> bright pressurized sheen.
		float conc = clamp(core * 0.92 + body * 0.42 * stream_n + drop * 0.65, 0.0, 1.0);
		vec3 c = mix(vec3(0.03, 0.24, 0.06), vec3(0.12, 0.78, 0.18), smoothstep(0.05, 0.42, conc));
		c = mix(c, vec3(0.54, 1.0, 0.28), smoothstep(0.42, 0.76, conc));
		c = mix(c, vec3(0.84, 1.0, 0.58), smoothstep(0.76, 1.0, conc));
		c *= col;

		float s = v_color0.a;
		float alpha = clamp(dens * 0.88 * s, 0.0, 1.0);
		vec3 rgb = c * dens * (0.78 + 0.42 * conc) * s;
		if (alpha <= 0.003 && dot(rgb, vec3(0.33, 0.33, 0.33)) <= 0.003) {
			discard;
		}
		gl_FragColor = vec4(rgb, alpha);
		return;
	} else if (kind > 21.5) {
		// Damage decal on a bridge head / pier tile (damagefx.cpp Draw_Heads): p3 >= 0.5 routes train bridges to steel/rust truss decay.
		float dm = 1.0 - smoothstep(0.80, 1.0, abs(p.x) + abs(p.y));
		vec2 g = p * vec2(24.0, 12.0) + vec2(seed * 173.0, seed * 91.0);
		vec2 g_iso = vec2(0.5 * g.x + g.y, g.y - 0.5 * g.x);
		float cv = p0;
		float is_train = step(0.5, p3);
		float region = smoothstep(1.0 - 0.62 * max(cv, p1 * 0.5), 1.1 - 0.62 * max(cv, p1 * 0.5), Noise(g / 12.0 + vec2(13.0, 5.0)));
		float ridge = 1.0 - abs(2.0 * Noise(g / 6.0 + vec2(51.0, 17.0)) - 1.0);
		float ridge2 = 1.0 - abs(2.0 * Noise(g / 3.0 + vec2(5.0, 29.0)) - 1.0);
		float crack = (smoothstep(0.91, 0.98, ridge) + smoothstep(0.94, 0.99, ridge2) * step(0.45, cv)) * region;
		float sc = smoothstep(0.42, 0.84, Fbm(g / 5.0 + vec2(7.0, 3.0))) * p1;
		vec3 rgb = vec3(0.0, 0.0, 0.0);
		float al = 0.0;
		float la = sc * 0.58;
		rgb = rgb * (1.0 - la) + vec3(0.05, 0.045, 0.04) * la;
		al = al + la * (1.0 - al);
		float chip = 0.0;
		if (is_train < 0.5) {
			chip = smoothstep(0.80 - 0.18 * cv, 0.86 - 0.18 * cv, Noise(g / 2.5 + vec2(31.0, 2.0))) * step(0.25, cv);
			la = chip * 0.35;
			rgb = rgb * (1.0 - la) + vec3(0.62, 0.58, 0.52) * la;
			al = al + la * (1.0 - al);
			vec2 rb_f = abs(fract(g_iso / 4.5) - 0.5);
			float rebar = 1.0 - smoothstep(0.06, 0.15, min(rb_f.x, rb_f.y));
			la = chip * rebar * smoothstep(0.35, 0.80, cv) * 0.45;
			rgb = rgb * (1.0 - la) + vec3(0.22, 0.14, 0.10) * la;
			al = al + la * (1.0 - al);
		} else {
			vec2 gw = g_iso + vec2(Noise(g_iso / 10.0) - 0.5, Noise(g_iso / 9.0 + vec2(5.0, 2.0)) - 0.5) * 3.0;
			vec2 gw_f = abs(fract(gw / 6.5) - 0.5);
			float truss = 1.0 - smoothstep(0.07, 0.22, min(gw_f.x, gw_f.y));
			vec2 rv_f = fract(g_iso / 6.0) - 0.5;
			float rivet = 1.0 - smoothstep(0.12, 0.28, length(rv_f));
			chip = smoothstep(0.82 - 0.36 * max(cv, p1 * 0.6), 0.94 - 0.36 * max(cv, p1 * 0.6), Noise(g / 2.2 + vec2(31.0, 2.0))) * max(step(0.15, cv), smoothstep(0.20, 0.70, p1));
			vec3 rust_c = mix(vec3(0.45, 0.21, 0.10), vec3(0.14, 0.12, 0.11), smoothstep(0.35, 0.85, p1));
			la = max(chip * 0.52, truss * smoothstep(0.15, 0.65, cv) * 0.42);
			rgb = rgb * (1.0 - la) + rust_c * la;
			al = al + la * (1.0 - al);
			la = (chip * 0.28 + rivet * 0.22) * smoothstep(0.25, 0.80, cv);
			rgb = rgb * (1.0 - la) + vec3(0.40, 0.42, 0.46) * la;
			al = al + la * (1.0 - al);
		}
		la = min(crack, 1.0) * 0.55 * min(max(cv, 0.25 * p1), 1.0);
		rgb = rgb * (1.0 - la) + vec3(0.03, 0.03, 0.03) * la;
		al = al + la * (1.0 - al);
		vec2 ec = floor(g / 2.0);
		float ember = step(0.90, Hash12(ec)) * (0.5 + 0.5 * sin(t * 3.0 + Hash12(ec + vec2(3.0, 9.0)) * 6.2832)) * p2 * (0.4 + crack + chip);
		la = min(ember, 1.0) * 0.8;
		rgb = rgb * (1.0 - la) + vec3(1.0, 0.45, 0.12) * la;
		al = al + la * (1.0 - al);
		float alpha = clamp(al * dm * v_color0.a, 0.0, 1.0);
		if (alpha <= 0.003) {
			discard;
		}
		gl_FragColor = vec4(rgb / max(al, 0.001) * alpha, alpha);
		return;
	} else if (kind > 20.5) {
		// Gas cloud, Modern HD look (G2 + G1 + G3 + G4):
		//   p1 < 1.5  -> Layer 0: ground-hugging miasma skirt + night-adaptive emerald seam glow (darkness = p1)
		//   p1 >= 1.5 -> Layer 1: dark light-absorbing Viridian core + backlit chartreuse wisps + caustic filaments (darkness = p1 - 2)
		float layer = step(1.5, p1);
		float darkness = clamp(p1 - layer * 2.0, 0.0, 1.0);
		float wang = (seed - 0.5) * 6.2831853;
		vec2 wind = vec2(cos(wang), sin(wang));
		vec2 sun2 = vec2(cos(p3), sin(p3));

		// 5-tap soft depth fade against s_cfxDepth so units, legs, and foreground silhouettes blend softly.
		float depth_fade = 1.0;
		if (u_cfxMode.x > 0.5 && v_texcoord2.x > 0.0) {
			vec2 at_d = floor(gl_FragCoord.xy) - u_cfxDepth.xy;
			vec2 uv_d = (at_d + 0.5) * u_cfxDepth.zw;
			if (uv_d.x >= 0.0 && uv_d.y >= 0.0 && uv_d.x < 1.0 && uv_d.y < 1.0) {
				vec2 texel = u_cfxDepth.zw;
				vec2 off = vec2(5.0, 3.5);
				float gas_z = v_texcoord2.x * 65535.0;
				float dy_z = (layer > 0.5) ? -1.167 : 3.5;
				float lo = (layer > 0.5) ? -24.0 : -28.0;
				float hi = (layer > 0.5) ? 4.0 : 2.0;
				float f0 = smoothstep(lo, hi, texture2DLod(s_cfxDepth, uv_d, 0.0).r * 65535.0 - gas_z);
				float f1 = smoothstep(lo, hi, texture2DLod(s_cfxDepth, clamp(uv_d + vec2(-off.x, -off.y) * texel, vec2(0.0, 0.0), vec2(1.0, 1.0)), 0.0).r * 65535.0 - (gas_z + dy_z));
				float f2 = smoothstep(lo, hi, texture2DLod(s_cfxDepth, clamp(uv_d + vec2( off.x, -off.y) * texel, vec2(0.0, 0.0), vec2(1.0, 1.0)), 0.0).r * 65535.0 - (gas_z + dy_z));
				float f3 = smoothstep(lo, hi, texture2DLod(s_cfxDepth, clamp(uv_d + vec2(-off.x,  off.y) * texel, vec2(0.0, 0.0), vec2(1.0, 1.0)), 0.0).r * 65535.0 - (gas_z - dy_z));
				float f4 = smoothstep(lo, hi, texture2DLod(s_cfxDepth, clamp(uv_d + vec2( off.x,  off.y) * texel, vec2(0.0, 0.0), vec2(1.0, 1.0)), 0.0).r * 65535.0 - (gas_z - dy_z));
				depth_fade = 0.40 * f0 + 0.15 * (f1 + f2 + f3 + f4);
				if (depth_fade <= 0.002) {
					discard;
				}
			}
		}

		float frame = (1.0 - smoothstep(0.80, 1.0, abs(p.x))) * (1.0 - smoothstep(0.80, 1.0, abs(p.y)));
		vec3 out_rgb = vec3(0.0, 0.0, 0.0);
		float out_a = 0.0;

		if (layer < 0.5) {
			// Layer 0: stratified ground-hugging miasma stretched in the 2:1 ground plane.
			vec2 wp = vec2(p2, v_texcoord2.w) + vec2(p.x * p0, p.y * p0 * 0.55);
			vec2 q = wp * vec2(0.036, 0.068) - wind * (0.055 * t);
			vec2 warp = vec2(
				Fbm(q * 0.85 + vec2(4.1, 2.3 + t * 0.036)) - 0.5,
				Fbm(q * 0.85 + vec2(9.4 - t * 0.028, 6.8)) - 0.5);
			float streak = Fbm(q * 1.15 + warp * 1.95 - vec2(0.0, 0.45 * p.y) - wind * (0.028 * t));
			float wisp = Fbm(q * 2.45 - warp.yx * 1.20 + vec2(0.0, t * 0.055));
			float r_org = length(vec2(p.x * 0.92, p.y * (p.y < 0.0 ? 1.18 : 0.88))) + (streak - 0.5) * 0.82 + (wisp - 0.5) * 0.28 + age * 0.38;
			float mask = 1.0 - smoothstep(0.24, 0.96, r_org);
			float break_up = smoothstep(0.14 + age * 0.30, 0.62, streak * 0.68 + wisp * 0.44);
			float ground_w = 0.48 + 0.52 * smoothstep(-0.80, 0.35, p.y);
			float dens = clamp(mask * break_up * ground_w * 1.25, 0.0, 1.0) * frame;
			float core = smoothstep(0.22, 0.78, dens);
			vec3 miasma_thin = clamp(col * vec3(1.06, 1.04, 0.86) + vec3(0.02, 0.025, 0.008), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
			vec3 miasma_rich = col * vec3(0.46, 0.58, 0.40) * (0.82 + 0.32 * wisp);
			vec3 miasma_c = mix(miasma_thin, miasma_rich, core);
			out_a = clamp(dens * v_color0.a, 0.0, 0.72) * depth_fade;
			out_rgb = miasma_c * out_a;

			// G3: restrained emerald ground-seam reaction glow ramping in at dusk/night.
			float seam_glow = darkness * exp(-pow((p.y - 0.12) / 0.38, 2.0)) * smoothstep(0.24, 0.74, streak * 0.70 + wisp * 0.30) * mask * frame * depth_fade;
			out_rgb += vec3(0.05, 0.28, 0.075) * seam_glow * v_color0.a;
		} else {
			// Layer 1: asymmetric billowing Viridian core, directional sunlit chartreuse wisps, and curled caustic filaments.
			vec2 wp = vec2(p2, v_texcoord2.w) + vec2(p.x * p0, p.y * p0 * 0.86);
			vec2 q = wp * vec2(0.048, 0.054) - vec2(wind.x * 0.35, wind.y * 0.35 - 0.72) * (0.055 * t);
			vec2 warp = vec2(
				Fbm(q * 0.85 + vec2(5.1, 1.9 + t * 0.035)) - 0.5,
				Fbm(q * 0.85 + vec2(1.2 - t * 0.028, 8.3)) - 0.5);
			float turb = Fbm(q * 1.15 + warp * 1.95);
			float detail = Fbm(q * 2.55 - warp.yx * 1.35 + vec2(0.0, -t * 0.06));
			float n_sun = Fbm((q + vec2(sun2.x, -sun2.y) * 0.28) * 1.15 + warp * 1.95);
			float ang = seed * 6.2831853;
			vec2 d1 = p - vec2(cos(ang) * 0.20, sin(ang) * 0.12 - 0.06);
			vec2 d2 = p - vec2(cos(ang + 2.2) * 0.24, sin(ang + 2.2) * 0.14 + 0.08);
			vec2 d3 = p - vec2(cos(ang + 4.3) * 0.18, sin(ang + 4.3) * 0.18 - 0.10);
			float r_lobes = min(length(d1 * vec2(1.05, 1.15)), min(length(d2 * vec2(1.12, 1.05)), length(d3 * vec2(1.18, 1.10))));
			float r_org = r_lobes + (turb - 0.5) * 0.92 + (detail - 0.5) * 0.34 + age * 0.38;
			float raw_env = 1.0 - smoothstep(0.14, 0.84, r_org);
			float dens = clamp(raw_env * smoothstep(0.16 + age * 0.24, 0.72, raw_env * 0.72 + turb * 0.48 + detail * 0.26), 0.0, 1.0) * frame;
			float billow = clamp(dens * (0.65 + 0.70 * turb) - detail * 0.18, 0.0, 1.0);
			float thick = smoothstep(0.24, 0.74, billow);
			float dir_sun = clamp(dot(normalize(p + vec2(0.001, 0.001)), vec2(sun2.x, -sun2.y)) * 0.5 + 0.5, 0.0, 1.0);
			float sun_catch = clamp(0.32 + (turb - n_sun) * 1.65 + (dir_sun - 0.5) * 0.45 - p.y * 0.25, 0.12, 1.0);
			float wisp = smoothstep(0.04, 0.34, dens) * (1.0 - thick * 0.85) * smoothstep(0.25, 0.85, sun_catch);
			vec3 core_dark = col * vec3(0.15, 0.28, 0.20) * (0.78 + 0.44 * detail);
			vec3 edge_shade = col * vec3(0.42, 0.58, 0.36);
			vec3 rim_sun = clamp(col * vec3(1.06, 1.18, 0.68) + vec3(0.06, 0.10, 0.015), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
			vec3 outer_c = mix(edge_shade, rim_sun, smoothstep(0.28, 0.85, sun_catch));
			vec3 core_c = mix(outer_c, core_dark, thick) * (0.76 + 0.32 * sun_catch) + rim_sun * (wisp * 0.26);
			float core_a = clamp(dens * v_color0.a, 0.0, 0.84) * depth_fade;

			// Delicate rising caustic filaments curling upward above the dense core.
			float ridge = 1.0 - abs(Fbm(q * 1.75 + warp * 2.15 + vec2(0.0, -t * 0.085)) * 2.0 - 1.0);
			float fil_env = (1.0 - smoothstep(0.22, 0.96, length(p))) * smoothstep(0.60, -0.45, p.y) * frame;
			float fil = pow(clamp(ridge, 0.0, 1.0), 2.8) * fil_env * (1.0 - 0.60 * age);
			float fil_a = clamp(fil * 0.48 * v_color0.a, 0.0, 0.44) * depth_fade;
			vec3 fil_c = mix(col, vec3(0.58, 0.92, 0.32), 0.50);

			out_rgb = core_c * core_a + fil_c * fil_a * (1.0 - core_a);
			out_a = core_a + fil_a * (1.0 - core_a);
		}

		if (out_a <= 0.002 && dot(out_rgb, vec3(0.333, 0.333, 0.333)) <= 0.002) {
			discard;
		}
		// Dither 8-bit output so faint drifting gas over dark terrain or water shows no contour banding.
		float dn = (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;
		out_rgb = max(out_rgb + vec3_splat(dn), vec3_splat(0.0));
		if (out_a > 0.0) {
			out_a = clamp(out_a + dn, 0.0, 1.0);
		}
		gl_FragColor = vec4(out_rgb, out_a);
		return;
	} else if (kind > 19.5) {
		// Flame (shaderfx.cpp Flame_*), in place of a fire sprite or stream: domain-warped turbulent blackbody fire,
		// dark soot-crimson fringes, orange body, golden crown, and white-hot core.
		// p2 < 0.5: upright ground/burning fire; 0.5..1.5: fireball; p2 >= 1.5: continuous velocity-aligned stream.
		float sd = seed * 37.0;
		float fl = (p2 > 1.5) ? clamp((p2 - 2.0) * 2.0, 0.0, 1.0) : clamp(v_texcoord2.w, 0.0, 1.0);
		float heat = clamp(p3, 0.0, 1.0);
		float f = 0.0;
		float temp = 0.0;
		float ember = 0.0;
		if (p2 < 0.5) {
			float hw = max(p0, 1.0);
			float hh = max(p1, 1.0);
			vec2 px = vec2(p.x * hw, p.y * hh);
			vec2 flow = vec2(0.0, -t * (2.2 + 0.9 * fl));
			vec2 q = vec2(px.x * 0.11, px.y * 0.08) + flow + vec2(sd, sd * 0.37);
			vec2 warp = vec2(Fbm(q * 1.35 + vec2(4.2, -t * 1.1)), Fbm(q * 1.45 + vec2(-2.7, -t * 1.7))) - 0.5;
			vec2 wq = q + warp * (0.75 + 0.35 * fl);
			float n1 = Fbm(wq);
			float ridge = 1.0 - abs(Noise(wq * 2.4 + vec2(t * 0.5, -t * 2.1)) * 2.0 - 1.0);
			float n2 = mix(Noise(wq * 2.2), ridge, 0.45);
			float y = p.y;
			float sway = (Noise(vec2(t * 1.35 + sd, y * 1.5)) - 0.5) * 0.42 * pow(max(y, 0.0), 1.2) * (0.4 + 0.6 * fl);
			float x = p.x - sway;
			float width = 0.76 * pow(max(1.0 - y, 0.0), 0.55) + 0.04;
			float lat = 1.0 - smoothstep(width * 0.34, width, abs(x) + (n2 - 0.5) * 0.34);
			float reach = 0.48 + 0.48 * n1;
			float vert = 1.0 - smoothstep(reach * 0.42, reach, y + (0.5 - n2) * 0.25 * (0.5 + 0.5 * fl));
			float base = smoothstep(0.0, 0.07, y + 0.02);
			f = clamp(lat * vert * base * (0.75 + 0.60 * n1), 0.0, 1.0);
			float core = (1.0 - smoothstep(0.0, 0.52, y)) * (1.0 - smoothstep(0.0, width * 0.72, abs(x)));
			temp = clamp(f * (0.52 + 0.30 * heat) + core * f * 0.85 + 0.14 * n2 * f, 0.0, 1.0);
			// Embers rising past the curling tips.
			float colx = floor(px.x * 0.25);
			float eh = Hash12(vec2(colx, sd));
			float erate = 0.30 + 0.45 * Hash12(vec2(colx, sd + 3.1));
			float cyc = t * erate + eh * 7.0;
			float life = fract(cyc);
			vec2 epos = vec2((colx + 0.5) * 4.0 + sin(t * 2.1 + eh * 20.0) * 1.5, (0.30 + life * 0.85) * hh);
			vec2 ed = px - epos;
			ember = exp(-dot(ed, ed) / 0.8) * step(0.68, Hash12(vec2(colx, floor(cyc) + sd))) * (1.0 - life) * smoothstep(0.0, 0.1, life);
			ember *= (1.0 - smoothstep(0.75, 1.0, abs(p.x))) * (1.0 - smoothstep(0.9, 1.0, y)) * (0.35 + 0.65 * heat);
		} else if (p2 < 1.5) {
			// Isolated fireball fallback: domain-warped roiling fire.
			vec2 q = p * 1.85 + vec2(sd, sd * 0.5) + vec2(0.0, t * 2.0);
			vec2 warp = vec2(Fbm(q * 1.4), Fbm(q * 1.4 + vec2(3.1, t * 1.4))) - 0.5;
			vec2 wq = q + warp * 0.65;
			float n1 = Fbm(wq);
			float n2 = Noise(wq * 2.4 + vec2(-t * 0.5, t * 2.2));
			float r = length(p * vec2(1.0, 0.9) + vec2(0.0, 0.12));
			float rim = 0.62 + 0.38 * (n1 - 0.5) + max(-p.y, 0.0) * 0.35 * n2;
			f = (1.0 - smoothstep(rim * 0.48, rim, r)) * (1.0 - smoothstep(0.85, 1.0, length(p)));
			temp = clamp(f * (1.0 - r) * 1.85 * (1.0 - 0.62 * age) + 0.18 * n2 * f, 0.0, 1.0);
			f *= 1.0 - 0.45 * age * age;
		} else {
			// Continuous flamethrower jet stream: p0 = seg length px, p1 = hw0, p3 = hw1, age = u0, p4 = u1.
			float len = max(p0, 1.0);
			float u_seg = clamp(p.y / len, 0.0, 1.0);
			float u = clamp(mix(age, v_texcoord2.w, u_seg), 0.0, 1.0);
			float hw = max(mix(max(p1, 1.0), max(p3, 1.0), u_seg), 1.5);
			float fade = max(3.5, min(10.0, hw * 0.45));
			float ends = smoothstep(-fade, fade * 0.65, p.y) * (1.0 - smoothstep(p0 - fade * 0.65, p0 + fade, p.y));

			float jet_t = t * (5.2 + 2.2 * fl);
			float wander = (Noise(vec2(u * 8.0 - jet_t * 0.5, sd * 0.6)) - 0.5) * hw * (0.12 + 0.48 * u);
			float lat = (p.x - wander) / hw;
			float r = abs(lat);

			vec2 q = vec2(u * 12.0 - jet_t + sd, lat * 2.2 + sd * 0.41);
			vec2 warp = vec2(Fbm(q * 1.3 + vec2(1.7, -t * 2.0)), Fbm(q * 1.5 + vec2(-3.3, t * 1.7))) - 0.5;
			vec2 wq = q + warp * (0.55 + 0.45 * u);
			float n1 = Fbm(wq);
			float ridge = 1.0 - abs(Noise(wq * 2.5 + vec2(-t * 1.1, t * 2.3)) * 2.0 - 1.0);
			float n2 = mix(Noise(wq * 2.2), ridge, 0.5);

			float rim = mix(0.86, 0.68, u) + (n1 - 0.5) * (0.28 + 0.46 * u) + (n2 - 0.5) * 0.20;
			float body = (1.0 - smoothstep(rim * 0.42, rim, r)) * (1.0 - smoothstep(0.86, 1.0, r));
			float nozzle_hot = 1.0 - smoothstep(0.0, 0.30, u);
			float core = exp(-(lat * lat) / mix(0.18, 0.34, u)) * (1.0 - 0.55 * pow(u, 1.4));
			f = clamp(body * (0.76 + 0.48 * n1) * (1.0 - 0.38 * pow(u, 2.2)) * ends, 0.0, 1.0);
			temp = clamp((core * (0.78 + 0.38 * nozzle_hot) + body * 0.46 * n1 + 0.16 * n2) * (1.0 - 0.46 * pow(u, 1.3)), 0.0, 1.0);

			// Trailing embers breaking off the turbulent outer boundary of the fire jet.
			vec2 ec = floor(vec2(u * 22.0 - jet_t * 1.1 + sd, lat * 4.5));
			vec2 ef = fract(vec2(u * 22.0 - jet_t * 1.1 + sd, lat * 4.5)) - 0.5;
			vec2 eo = (vec2(Hash12(ec + 2.3), Hash12(ec + 8.1)) - 0.5) * 0.42;
			ember = exp(-dot(ef - eo, ef - eo) / 0.10) * step(0.82, Hash12(ec + 14.3)) * (1.0 - smoothstep(0.80, 1.0, r)) * smoothstep(0.20, 0.50, u) * (1.0 - u) * ends;
		}
		vec3 fc = mix(vec3(0.32, 0.02, 0.005), vec3(0.95, 0.20, 0.02), smoothstep(0.05, 0.34, temp));
		fc = mix(fc, vec3(1.0, 0.60, 0.10), smoothstep(0.34, 0.62, temp));
		fc = mix(fc, vec3(1.0, 0.90, 0.46), smoothstep(0.62, 0.84, temp));
		fc = mix(fc, vec3(1.0, 0.98, 0.88), smoothstep(0.84, 1.0, temp));
		fc *= col;
		float s = v_color0.a;
		vec3 rgb = (fc * f * (0.76 + 0.42 * temp) + vec3(1.0, 0.68, 0.24) * ember) * s;
		float alpha = clamp((f * 0.82 + ember * 0.28) * s, 0.0, 1.0);
		if (alpha <= 0.003 && dot(rgb, vec3(0.33, 0.33, 0.33)) <= 0.003) {
			discard;
		}
		gl_FragColor = vec4(rgb, alpha);
		return;
	} else if (kind > 18.5) {
		// Earth thrown up by a digging unit (shaderfx.cpp Burrow_*). p2 = 0: a flung clod, xy in radii; p2 = 1: a heap
		// of loose soil standing on its base, x across -1 .. 1 and y 0 (base) .. 1 (top). Lit by the world sun;
		// v_color0.rgb = soil colour, a = strength.
		// p0, p1, p3 = the sun or moon in view axes (x right, y up the screen, z toward the viewer), p4 = its day or night level.
		vec3 ldir = normalize(vec3(p0, p1, p3));
		float slevel = v_texcoord2.w;
		vec2 sp = p * 3.1 + vec2(seed * 29.0, seed * 13.0);
		float grain = Fbm(sp);
		float speck = Noise(sp * 2.7 + vec2(5.3, 1.9));
		if (p2 > 1.5) {
			// Cracks split from the centre outward as the ground is pushed up: about seven jagged dark lines that branch, run
			// out to 'age' of the radius and widen near the hole; p is in radii of the ground ellipse.
			float r = length(p);
			float ang = atan2(p.y, p.x) / 6.2831853 + 0.5;
			float wob = (Noise(vec2(r * 7.0, seed * 13.0)) - 0.5) * 0.10 + (Noise(vec2(r * 19.0, seed * 5.0)) - 0.5) * 0.035;
			float rays = 7.0;
			float f = fract((ang + wob) * rays + seed * 3.7) - 0.5;
			float rid = floor((ang + wob) * rays + seed * 3.7);
			float reach = age * (0.65 + 0.35 * Hash12(vec2(rid, seed * 7.0)));
			float wdt = mix(0.07, 0.016, smoothstep(0.0, 0.9, r));
			float arc = 6.2831853 / rays;
			float ray = (1.0 - smoothstep(wdt * 0.35, wdt, abs(f) * arc * max(r, 0.08))) * (1.0 - smoothstep(reach - 0.08, reach, r));
			// A branch splits off each ray part way along.
			float bf = fract((ang + wob * 1.7 + 0.035 * (r - 0.4)) * rays + seed * 3.7 + 0.18) - 0.5;
			float branch = (1.0 - smoothstep(wdt * 0.2, wdt * 0.6, abs(bf) * arc * r)) * smoothstep(0.35, 0.45, r) * (1.0 - smoothstep(reach * 0.85 - 0.06, reach * 0.85, r));
			float crack = max(ray, branch * 0.8) * (1.0 - smoothstep(0.85, 1.0, r));
			col = col * (0.55 + 0.25 * grain);
			a = crack * (0.75 + 0.25 * speck);
		} else if (p2 < 0.5) {
			float r = length(p);
			float rim = 0.78 + 0.4 * (Noise(p * 2.3 + vec2(seed * 17.0, seed * 5.0)) - 0.5);
			float body = 1.0 - smoothstep(rim - 0.16, rim, r);
			float nz = sqrt(max(1.0 - (r * r) / (rim * rim), 0.0));
			vec3 nrm = normalize(vec3(p.x / rim, -p.y / rim, nz + 0.001));
			float lit = clamp(dot(nrm, ldir), 0.0, 1.0) * slevel;
			col = col * (0.5 + 0.7 * lit) * (0.82 + 0.3 * grain);
			a = body;
		} else {
			float x = p.x;
			float prof = pow(max(1.0 - x * x, 0.0), 0.8) * (0.86 + 0.28 * Noise(vec2(x * 4.0 + seed * 21.0, seed * 3.0)));
			float top = clamp(p.y / max(prof, 0.02), 0.0, 1.0);
			float inside = 1.0 - smoothstep(prof - 0.08, prof, p.y);
			float footing = smoothstep(0.0, 0.05, p.y);
			vec3 hn = normalize(vec3(x * 0.8, top * 0.6, 0.6));
			float lit = clamp(0.15 + dot(hn, ldir), 0.0, 1.0) * slevel;
			float clump = smoothstep(0.58, 0.82, speck);
			col = col * (0.5 + 0.62 * lit) * (0.8 + 0.34 * grain) * (1.0 - 0.18 * clump);
			a = inside * footing * (0.9 + 0.1 * grain);
		}
	} else if (kind > 17.5) {
		// Liquid Tiberium goo on the ground (shaderfx.cpp Goo_Draw): a blob with a thick slow ripple, a thin
		// translucent lighter rim, a faint pulsing inner glow, a wet specular sheen from the sun that slides
		// over it, and bubbles that swell and pop now and then. p in radii in ground axes (x right, y toward
		// the viewer); p0 = radius px, p1 = wetness 0 (dried) .. 1 (fresh), p2 / p3 / p4 = the direction to the
		// sun in ground axes (z up). v_color0.rgb = body colour, a = strength. Premultiplied output with the
		// sheen and the bubbles added on top of the body.
		float wet = clamp(p1, 0.0, 1.0);
		float sd = seed * 41.0;
		float rim = length(p) + (Noise(p * 2.4 + vec2(sd * 19.0, sd * 3.0)) - 0.5) * 0.35;
		// The noisy rim can reach past the quad: fade it out before the quad's edge so no straight cut shows.
		float mask = (1.0 - smoothstep(0.62, 0.94, rim)) * (1.0 - smoothstep(0.84, 1.0, length(p)));
		if (mask <= 0.002) {
			discard;
		}
		float thick = smoothstep(0.08, 0.62, 1.0 - rim);
		vec3 ldir = normalize(vec3(p2, p3, v_texcoord2.w));
		float e = 0.07;
		float h0 = Goo_Height(p, sd, t);
		float hx = Goo_Height(p + vec2(e, 0.0), sd, t);
		float hy = Goo_Height(p + vec2(0.0, e), sd, t);
		vec3 n = normalize(vec3(-(hx - h0) / e * 0.55, -(hy - h0) / e * 0.55, 1.0));
		vec3 view = vec3(0.0, 0.866, 0.5);
		vec3 hv = normalize(ldir + view);
		float nh = max(dot(n, hv), 0.0);
		float band = pow(0.5 + 0.5 * sin(dot(p, vec2(2.3, 1.4)) * 2.0 - t * 0.55 + seed * 6.283), 5.0);
		float spec = pow(nh, mix(24.0, 90.0, wet)) * (0.45 + 0.55 * band);
		float fres = pow(1.0 - clamp(dot(n, view), 0.0, 1.0), 3.0);
		vec3 sheen = vec3(1.0, 0.98, 0.88) * spec * 0.60 + vec3(0.60, 0.80, 0.92) * (pow(nh, 6.0) * 0.10 + fres * 0.20);
		sheen *= wet * (0.35 + 0.65 * thick);

		vec3 body = mix(vec3(0.34, 0.64, 0.14), col, 0.15 + 0.85 * thick);
		float pulse = 0.5 + 0.5 * sin(t * 0.7 + seed * 6.283 + rim * 2.5);
		body += vec3(0.10, 0.34, 0.05) * thick * (0.35 + 0.65 * pulse) * (0.5 + 0.5 * wet);

		// Bubbles: cells of the ground in pixels; each cell shows a bubble in some of its cycles (position, size and
		// period from hashes of the cell and the cycle), which swells, then pops as a bright ring that spreads and fades.
		float cellsz = clamp(p0 * 0.45, 5.5, 13.0);
		vec2 bc = (p * p0 + vec2(sd, sd * 0.7)) / cellsz;
		vec2 cid = floor(bc);
		vec2 fc = fract(bc);
		float period = 3.5 + 4.5 * Hash12(cid + vec2(9.1, 2.3));
		float cyc = t / period + Hash12(cid + vec2(3.7, 8.2)) * 7.0;
		float cn = floor(cyc);
		float f = cyc - cn;
		float show = step(0.62, Hash12(cid + vec2(cn * 1.7, 5.0)));
		// Centre within 0.45 .. 0.55 and the popped ring (1.25 rmax plus its width) stay inside the cell, so no ring is cut square.
		vec2 off = vec2(Hash12(cid + vec2(cn, 11.0)), Hash12(cid + vec2(cn, 17.0))) * 0.1 + 0.45;
		float rmax = (0.7 + 0.9 * Hash12(cid + vec2(cn, 23.0))) / 6.5;
		float popping = smoothstep(0.80, 0.84, f);
		float rb = rmax * mix(0.15 + 0.85 * smoothstep(0.0, 0.8, f), 1.25, popping);
		vec2 dv = fc - off;
		float db = length(dv);
		float alive = smoothstep(0.0, 0.08, f) * (1.0 - smoothstep(0.86, 1.0, f));
		float flash = popping * (1.0 - smoothstep(0.84, 0.95, f));
		float ring = exp(-pow((db - rb) / 0.07, 2.0));
		float fill = 1.0 - smoothstep(rb - 0.03, rb, db);
		float spot = exp(-dot(dv - rb * 0.5 * normalize(ldir.xy + vec2(0.001, 0.001)), dv - rb * 0.5 * normalize(ldir.xy + vec2(0.001, 0.001))) / (rb * rb * 0.06 + 0.0005));
		float bub = show * alive * (ring * (0.45 + 1.1 * flash * (1.0 - 0.6 * age)) + fill * 0.16 + spot * 0.85 * (1.0 - popping));
		bub *= smoothstep(0.35, 0.7, thick) * smoothstep(0.1, 0.5, wet);
		sheen += vec3(0.85, 1.0, 0.78) * bub * 0.55;

		float strength = v_color0.a;
		float al = mask * mix(0.28, 1.0, thick) * strength;
		vec3 rgb = body * al + sheen * mask * strength;
		if (al + dot(sheen, vec3(0.33, 0.33, 0.33)) * mask * strength <= 0.003) {
			discard;
		}
		gl_FragColor = vec4(rgb, al);
		return;
	} else {
		// Plume thrown behind a hover craft (shaderfx.cpp Hover_Cushion), starting at the stern and
		// widening and thinning with distance: dust clouds (snow powder, spray over water) that drift
		// aft and diffuse sideways. Four segments along it say where the ground is water (p2 bits) and
		// where it is at the hull's level (p3 bits 0..3, elsewhere nothing; p3 / 16 = mode, 1 = powder).
		// p0 = length px, p1 = screen width scale of the ground frame, p4 = land strength relative to
		// water; the W0 / W1 half widths copy ShaderFxLook::Cushion TRAIL_HALF_W*. v_color0.rgb = dust
		// colour, a = water strength.
		float len = max(p0, 1.0);
		float u = clamp(p.y / len, 0.0, 1.0);
		float ws = max(p1, 0.2);
		float w0 = 7.0 * ws;
		float w = mix(7.0, 22.0, pow(u, 0.7)) * ws;
		float ph = seed * 31.0;
		float mode = floor(p3 / 16.0);
		float fseg = clamp(u * 4.0 - 0.5, 0.0, 3.0);
		float s0 = floor(fseg);
		float s1 = min(s0 + 1.0, 3.0);
		float sf = smoothstep(0.0, 1.0, fseg - s0);
		float water = mix(Bit(p2, s0), Bit(p2, s1), sf);
		float level = mix(Bit(p3, s0), Bit(p3, s1), sf);
		float freq = (mode > 0.5 && mode < 1.5) ? 1.6 : 1.0;
		float start = smoothstep(-2.0, 3.0, p.y);

		float wander = (Fbm(vec2(p.y * 0.05 - t * 1.4 + ph, 3.1)) - 0.5) * 1.4 * w * u;
		float x = p.x - wander;
		float across = exp(-(x * x) / (w * w * 0.7));
		float dens = pow(1.0 - u, 1.4) * start;
		float n = Fbm(vec2(p.y * 0.06 * freq - t * 2.6 + ph, x / w * 1.7 + ph * 0.3));
		float grain = Noise(vec2(p.y * 0.30 - t * 6.0, x * 0.30 + ph));
		float puff = smoothstep(0.30, 0.78, n * 0.85 + grain * 0.28 + 0.2 * (1.0 - u));
		float landa = across * dens * puff;
		vec3 lcol = col * (0.80 + 0.35 * n);

		// Water: soft turbulent trailing wake plume with frothy spray and trough churn (no hard geometric lines).
		float churn = Fbm(vec2(p.y * 0.14 - t * 3.2 + ph, x / max(w, 1.0) * 2.2 + ph * 0.4));
		float strip = exp(-(x * x) / (w0 * w0 * 0.65)) * (1.0 - u) * (0.45 + 0.55 * churn);
		float armd = abs(x) - (w0 * 0.9 + 0.30 * max(p.y, 0.0));
		float arm = exp(-(armd * armd) / (24.0 * ws * ws)) * pow(1.0 - u, 1.35) * start
			* smoothstep(0.28, 0.82, churn);
		float fleck = smoothstep(0.62, 0.94, Noise(vec2(p.y * 0.55 - t * 6.5 + ph, x * 0.55))) * across * (1.0 - u) * 0.65;
		float watera = clamp(strip * 0.75 * start + arm * 0.65 + fleck * start + landa * 0.50, 0.0, 0.88);

		a = min(mix(landa * v_texcoord2.w, watera, water) * level, 0.9);
		col = mix(lcol, vec3(0.88, 0.95, 1.0), water);
	}

	a *= v_color0.a;
	if (a <= 0.003) {
		discard;
	}
	gl_FragColor = vec4(col * a, a);
}
