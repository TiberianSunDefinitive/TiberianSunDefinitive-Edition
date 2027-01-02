$input v_color0, v_texcoord0, v_texcoord1, v_texcoord2

#include <bgfx_shader.sh>
#include "viewgrid.sh"

/*
 * GPU world view combat effects (gpucfx.cpp / gpucfx.h, docs/gpu_combat_effects.md). Procedural:
 * reading world depth for the light and world lists. Render-only; every input was captured when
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
 *  2 sonic wave   xy = (across px, along px), p0 length, p1/p2 radii at tail/head, p3 phase, p4 spacing px, age = head progress
 *    coil         p4 = 0, p1 radius, p2 wavelength px, p3 speed px/s
 *  3 curtain      x = -1..1 across, y = 0 (base) .. 1 (top); p0 width px, p1 height px
 *  4 muzzle flash xy = (across px, along px from the muzzle), p0 length, p1 half width, p2 style
 *  5 tracer       xy = (across px, along px from the tail), p0 length, p1 half width
 *  6 puff         xy in radii, p0 radius px, p2 turbulence, p3 warm under-glow 0..1
 *  7 glow dot     xy in radii, p1 core sharpness; p3 / p4 of a flier's as kind 35
 *  8 gas cloud    xy in radii (the quad 0.9 as tall as wide, the cell's centre a third of the width below its middle), p0 half width px,
 *                 p2 density, p1 / p3 / p4 the sun in view axes
 *  9 stain        xy in radii, p2 raggedness
 * 10 plasma bolt  xy = (across px, along px from the head backwards), p0 tail length, p1 head radius
 * 11 heat trail   as 5; soft and wide, rippling; p3 / p4 of a flier's as kind 35
 * 12 spray        xy in radii, p2 droplet count factor
 * 13 mote         xy in radii, twinkling glow; p0 flicker depth, p1 its rate share, p2 = 1 warm core (an ember)
 * 14 ring         xy in radii, p2 band centre (radii), p3 band half width
 * 15 jet          xy = (across px, along px from the nozzle), p0 length, p1 nozzle half width. A flier's has p2 > 0, the radius of the ring it
 *                 leaves by, p3 = the angle from that ring's short axis as it is seen to the jet, p4 = half that axis (below 0: the mouth is
 *                 turned to the viewer), age = what its depth among the fliers is more than its own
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
 * 26 water splash  p2 < 0.5: upright impact plume (x -1..1, y 0 base..1 top, age 0..1); p2 >= 0.5: surface ripple & foam ring (xy in radii, age 0..1);
 *                 p1 = the light on white water there (0 = daylight)
 * 27 lightning     xy = (across px, along px), p0 length, p1 core half width, p2 halo width, p3 jag amplitude, p4 ion share 0..1
 * 28 crate fx      upright x -1..1 across, y 0 (base) .. 1 (top), p0 mode (0 appear, 1 disappear, 2 capture), p1 width factor
 * 30 shock front   upright piece of an explosion's dust wall: x = angle round the blast (rad), y 0 (ground) .. 1 (top), p0 radius px
 * 31 vein tendril  one cord of a braided tendril: xy = (across px, along px), p0 length, p1 / p2 half width at the start / end,
 *                 p3 cord length before this piece (px), p4 strain 0..1, age = braid shade (1 near side .. 0.7 far side),
 *                 time = game seconds for vehicle grips, -1 for infantry
 * 37 gas rag       a puff coughed up by a mouth of Tiberium growth (gasfx.cpp): xy in halves of the quad, p0 half its size px, p3 / p4 the mouth from
 *                 the middle in halves of the quad, texcoord1.w = the mouth's colour (0 green, 1 teal, 2 amber) + its light 0..1. p2 of 8 and up: from
 *                 the frames of s_cfxGas, p2 = 8 + the puff (0..3) + 4 when mirrored, p1 = how far it is through its frames 0..1 + how bright its motes
 *                 are (0..15). Else of noise: p2 how much longer it is along the way it was blown, p1 = that way (0..1 of a turn) + its motes;
 *                 age = how torn it is 0..1
 * 36 torrent       the flood through a broken dam, every value per corner (GpuCfx_Corners): x = -1..1 across the breach, y = seconds since the
 *                 water left the lip (below 0 before it), zw = the breach's half width in cells and the flood's strength 0..1, p2 = seconds of the whole fall; age = how far
 *                 the water's front has come (seconds)
 * 35 contrail      one piece of a trail, every value per corner (GpuCfx_Corners): xy = (across px, along px of the whole trail), zw = half
 *                 width px and strength, age = share of the life gone, texcoord1.w = how torn it is 0..1 (an aircraft flew through); texcoord2.y = 1: a loose puff of it, xy in radii;
 *                 p4 = 64 (gpucfx.h GPU_CFX_FLIER): covered by the fliers too, p3 = what its depth among them is more than its own
 * 38 lamp dust     extremely light atmospheric air shimmer and drifting dust motes beneath visible lamp posts (structfx.cpp): xy in radii (-1..1),
 *                 p0 / p1 = integrated screen wind displacement (px), p2 = mode (0 twin intact, 1 twin damaged, 2 single street lamp), p3 = twinkle scale,
 *                 p4 = quad half-width px, age = quad half-height px
 * 39 bird          oriented silhouette (GpuCfx_Oriented): xy = (across px, along px forward), p0 = half wingspan px, p1 = flap [-1..1] (or < -50 for soft shadow),
 *                 p2 = species (0 jay, 1 raven, 2 gull, 3 eagle, 4 goose), p3 = bank roll [-1..1], p4 = accent strength [0..1] (or flap [-1..1] in shadow mode)
 * 40 emp pulse     the EM pulse's animations of 1999 (shaderfx.cpp Draw_Emp_Picture), age = the frame, counted as PULSEFX1's; p2 selects the part:
 *                 p2 = 0: the flash (PULSEFX1, PULSEFX2), xy in px from its middle, p0 radius px, p1 = 1 for PULSEFX2's colours, p4 reach of its side points px
 *                 p2 = 1: the disc on the ground, xy in ground px from its middle (not flattened), p0 radius px, p1 as above, p3 frames a bolt
 *                 keeps its shape, p4 its radius over that of 1999
 *                 p2 = 2: the ring of the mobile pulse (MEMPFX), xy in ground px, p0 radius px, p4 band width px
 * 41 nuke fx       multi-stage nuclear detonation demo shapes (shaderfx.cpp Draw_Nuke_Detonations, p2 selects submode):
 *                 p2 = 0: 3D boiling Ground Zero fireball hemisphere (xy in -1.04..1.04, p0 radius px, p1 cooling 0..1, p3 flash, p4 double-flash)
 *                 p2 = 1: full-AOE supersonic Mach shock dome & Wilson vapor cloud (xy in -1.04..1.04, p0 radius px, p1 Wilson vapor, p3 flash, p4 boundary surge)
 *                 p2 = 2: molten trinitite crater & radial blast scorch apron (xy in -1..1, p0 radius px, p1 molten glow 0..1, p3/p4 sun dir)
 *                 p2 = 3/4: towering 3D toroidal rising mushroom cloud (x in -1..1, y in 0..1; p0 cap center y, p1 internal fire heat, p3/p4 sun view dir)
 * 42 liqtib fx     C&C 3-inspired Liquid Tiberium ("Ichor-LQ") missile blast demo shapes (shaderfx.cpp Draw_LiqTib_Detonations, p2 selects submode):
 *                 p2 = 0: 3D boiling pressurized Liquid-Ichor & dark crystal-crust dome (xy in -1.04..1.04, p0 radius px, p1 cooling 0..1, p3 flash, p4 surge)
 *                 p2 = 1: full-AOE (11-cell) neon-emerald exothermic shock dome & catalyst ripple (xy in -1.04..1.04, p0 radius px, p1 inner ripple, p3 flash, p4 surge)
 *                 p2 = 2: bubbling Liquid-Ichor crater cauldron & radial crystal-vein fracture apron (xy in -1..1, p0 radius px, p1 ichor glow 0..1, p3/p4 sun dir)
 *                 p2 = 3: 30-deg 3D raymarched Sarajevo emerald sky-pillar & dual-torus toxic aerosol vortex plume (x in -1..1, y in 0..1; p0 hw px, p1 lum, p3 sun_x, p4 aspect)
 * 43 crowd         urban pedestrian figure, ground shadow, fallen casualty, or sprite accessory overlay (gpucrowds.cpp): p2 = mode (0 upright
 *                 figure x -1..1 y 0..1, 1 elliptical ground shadow xy in radii, 2 fallen/squished/melted casualty xy in radii, 3 standalone rain
 *                 umbrella / burn flame overlay above a real pedestrian sprite x -1..1 y 0..1), p0 = height/size px, p1 = stride -1..1,
 *                 p3 = posture or death kind (0 calm/collapse, 1 sprint/fling, 2 cower/burn, 3 burning, 4 zap, 5 melt/squish),
 *                 p4 = umbrella & facing sign (abs > 0.15 carries umbrella, sign gives horizontal lean)
 * 44 burrow ridge moving broken soil ridge (p2 < 7.5) and settling furrow ribbon (p2 >= 7.5) for subterranean units travelling underground
 *                 (shaderfx.cpp Draw_Underground_Trails): p.x across -1..1, p.y along (-1..1 ridge, continuous travel units furrow),
 *                 p0 = lift px, p1 = world travel coordinate (ridge) or relief share (furrow), p2 = mat (0..4) + 8 * is_furrow,
 *                 p3 = sun azimuth rad, p4 = screen forward azimuth rad, age = activity (ridge) or settlement 0..1 (furrow).
 * 45 track         vehicle ground track ribbon segment (partsys.cpp, trackmath.h; GpuCfx_Corners on GPU_CFX_GROUND):
 *                 xy = (signed cross-strip coord -1..1 at contact edges + AA/snow berm pad, cumulative distance along path in leptons),
 *                 p0 = snow drift-fill age 0..1, p1 = end_t 0..1 along segment, seed = strip hash 0..1,
 *                 age = flags + 0.5 (bit 0 tracked, 1 join_start, 2 join_end, 3 snow displacement, 4 paved/bridge),
 *                 time = wetness 0..1 (soil) or signed turn-plow bias -1..1 (snow),
 *                 p2 = sun projection across strip -1..1, p3 = per-corner relief strength 0..1, p4 = night shade luma
 * 46 boot          xy = (outward, forward) in leptons, p0 / p1 = ground light in sole axes, p2 = snow, rgb = daylight tint
 */
SAMPLER2D(s_cfxDepth, 0);
SAMPLER2D(s_cfxGround, 1);
SAMPLER2D(s_cfxGas, 2);		// Four puffs of gas, 48 frames each (gpucfx.h GPU_CFX_GAS_*): r lit from above, g from below, b by the sky, a how much it covers.
SAMPLER2D(s_cfxAir, 3);		// The depth of what flies, alone (gpusprite.h GpuSprite_Set_Air_Cover).
uniform vec4 u_cfxAir;		// xy = where it lies on this target, zw = 1 / its size here, 0 = there is none this frame.
uniform vec4 u_cfxDepth;	// xy = world target top left (frame pixels), zw = 1 / its size.
uniform vec4 u_cfxMode;		// x = 1: test the clip depth against s_cfxDepth (LIGHT list); y = 1: glow cores keep their hue (Light blending not Additive);
							// z = world pixels per target pixel, w = 1 to read depth in the WORLD list.
uniform vec4 u_cfxGround;	// xy = 1 / terrain copy size in world pixels, z = 1 when terrain copy is valid, w = 1 if originBottomLeft.

// "precise": see water_common.sh Wc_Hash. Without it the noise can jump along the edge of a square of its grid.
float Hash12(vec2 p)
{
	precise vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	precise float h = fract((p3.x + p3.y) * p3.z);
	return h;
}

float Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	vec2 u = f * f * (3.0 - 2.0 * f);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	float a = Hash12(i);
	float b = Hash12(ib);
	float c = Hash12(ic);
	float d = Hash12(id);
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
	precise float j = i + 1.0;
	float a = Hash12(vec2(i, s)) * 2.0 - 1.0;
	float b = Hash12(vec2(j, s)) * 2.0 - 1.0;
	return mix(a, b, f);
}

// Bit i of a small integer carried in a float (the callers add 0.5 so interpolation cannot cross an integer).
float Bit(float x, float i)
{
	return mod(floor(x / exp2(i)), 2.0);
}

float Hash13(vec3 p)
{
	precise vec3 p3 = fract(p * 0.1031);
	p3 += dot(p3, p3.zyx + 31.32);
	precise float h = fract((p3.x + p3.y) * p3.z);
	return h;
}

float Noise3(vec3 p)
{
	vec3 i = floor(p);
	vec3 f = fract(p);
	vec3 u = f * f * (3.0 - 2.0 * f);
	precise vec3 i100 = i + vec3(1.0, 0.0, 0.0);
	precise vec3 i010 = i + vec3(0.0, 1.0, 0.0);
	precise vec3 i110 = i + vec3(1.0, 1.0, 0.0);
	precise vec3 i001 = i + vec3(0.0, 0.0, 1.0);
	precise vec3 i101 = i + vec3(1.0, 0.0, 1.0);
	precise vec3 i011 = i + vec3(0.0, 1.0, 1.0);
	precise vec3 i111 = i + vec3(1.0, 1.0, 1.0);
	float n000 = Hash13(i);
	float n100 = Hash13(i100);
	float n010 = Hash13(i010);
	float n110 = Hash13(i110);
	float n001 = Hash13(i001);
	float n101 = Hash13(i101);
	float n011 = Hash13(i011);
	float n111 = Hash13(i111);
	float nx00 = mix(n000, n100, u.x);
	float nx10 = mix(n010, n110, u.x);
	float nx01 = mix(n001, n101, u.x);
	float nx11 = mix(n011, n111, u.x);
	return mix(mix(nx00, nx10, u.y), mix(nx01, nx11, u.y), u.z);
}

// 3D convex cauliflower/cumulus billow noise: rounded protruding 3D domes separated by deep tight creases.
float Billow3(vec3 p)
{
	float b0 = 1.0 - abs(2.0 * Noise3(p) - 1.0);
	float b1 = 1.0 - abs(2.0 * Noise3(p * 2.13 + vec3(3.7, 7.1, 1.9)) - 1.0);
	return 0.64 * b0 + 0.36 * b1;
}

// Round domes with creases between them: w = 1 on the middle of one, 0 where three meet; xyz = from the nearest middle to here.
vec4 Domes(vec3 p)
{
	vec3 cell = floor(p - 0.5);
	float near = 4.0;
	vec3 out_of = vec3_splat(0.0);
	for (int i = 0; i < 8; ++i) {
		float fi = float(i);
		vec3 c = cell + vec3(mod(fi, 2.0), mod(floor(fi * 0.5), 2.0), floor(fi * 0.25));
		vec3 h = fract(c * vec3(0.1031, 0.1030, 0.0973));
		h += dot(h, h.yxz + 33.33);
		h = fract((h.xxy + h.yxx) * h.zyx);
		vec3 to = p - (c + 0.5 + (h - 0.5) * 0.72);
		float d = dot(to, to);
		if (d < near) {
			near = d;
			out_of = to;
		}
	}
	return vec4(out_of, clamp(1.0 - near * 1.35, 0.0, 1.0));
}

/*
 * An explosion's fire on its way to smoke, marched from the front through solid noise. q = where the ray passes, in radii of the blast round its
 * middle as it is seen (x right, y up), px = one target pixel in them; foot = how high the middle stands over the ground, in radii. The camera
 * looks down by 30 degrees. tint keeps the fire's hue under the world's grade; bare = 1: the fire alone, without the smoke. Premultiplied.
 */
vec4 Fire_Ball(vec2 q, float px, float u, float seed, float flash, float foot, vec3 tint, float bare, float stop_z)
{
	float grow = 1.0 - pow(1.0 - u, 3.2);
	float size = 0.20 + 0.47 * grow;
	float reach = size * 1.58;
	vec3 look = vec3(0.0, 0.5, 0.866);		// To the viewer: x right, y up from the ground, z along the ground.
	vec3 sun = vec3(-0.55, 0.76, 0.35);
	vec3 from = vec3(q.x, 0.866 * q.y - (0.12 + 0.36 * u * u + 0.12 * grow), -0.5 * q.y);
	float b = dot(from, look);
	float c = b * b - dot(from, from) + reach * reach;
	if (c <= 0.0) {
		return vec4_splat(0.0);
	}
	c = sqrt(c);
	float z = c - b;
	float last = max(stop_z, max(-b - c, -2.0 * (foot + 0.866 * q.y)));
	vec3 shift = vec3(seed * 37.0, seed * 91.0 - 0.8 * u, seed * 53.0);
	float scale = 1.70 / (0.42 + 0.58 * grow);
	float torn = smoothstep(0.55, 1.0, u);
	float cool = smoothstep(0.05, 0.92, u);
	// Grains finer than a pixel would only flicker.
	float g1 = 1.0 - smoothstep(0.5, 1.0, px * scale * 5.9);
	float g2 = 1.0 - smoothstep(0.5, 1.0, px * scale * 12.7);
	float left = 1.0;
	vec3 sum = vec3_splat(0.0);
	LOOP
	for (int i = 0; i < 24; ++i) {
		if (z < last || left < 0.03) {
			break;
		}
		vec3 w = from + look * z;
		float r = length(w);
		vec3 k = w * scale + shift;
		float bend = Noise3(k * 2.7 + vec3(5.1, 2.3, 7.7)) - 0.5;		// Without it the domes are balls.
		k += vec3(0.55, -0.45, 0.50) * bend;
		vec4 big = Domes(k);
		vec4 mid = Domes(k.zxy * 2.31 + vec3(3.7, 7.1, 1.9) + bend);
		float fine = 0.5 + 0.62 * g1 * (Noise3(k.yzx * 5.9 + vec3(1.3, 4.9, 8.2)) - 0.5) + 0.38 * g2 * (Noise3(k.zxy * 12.7 + vec3(6.1, 0.7, 3.4)) - 0.5);
		float bump = 0.50 * big.w + 0.26 * mid.w + 0.24 * fine;
		float d = r - size * (0.60 + 0.88 * bump) + torn * size * (1.0 - 1.1 * bump);
		float dens = smoothstep(0.0, 0.16 * size, -d) * (1.0 - 0.72 * torn);
		float go = clamp(d * 0.55, 0.028, 0.30);
		if (dens > 0.01) {
			float deep = clamp(-d / (0.70 * size), 0.0, 1.0);
			float heat = 0.92 - 1.62 * cool + 1.55 * deep * (1.0 - 0.45 * cool) + 2.10 * (0.50 - bump) * (0.25 + 0.75 * cool) + 0.60 * (fine - 0.5);
			// The sun on the ball as a whole, on each dome and on the small ones on it; the creases lie in shade.
			vec3 on = big.xyz * 0.55 + mid.yzx * 0.22 + w * (0.62 / size);
			float lit = clamp(0.34 + 0.66 * dot(on / max(length(on), 0.35), sun), 0.0, 1.0);
			lit = (0.20 + 0.85 * lit) * (0.22 + 1.15 * bump);
			vec3 soot = mix(vec3(0.33, 0.275, 0.235), vec3(0.50, 0.465, 0.43), smoothstep(0.40, 1.0, u)) * lit;
			vec3 fire = mix(vec3(0.42, 0.045, 0.01), vec3(0.95, 0.26, 0.03), smoothstep(0.05, 0.40, heat));
			fire = mix(fire, vec3(1.0, 0.63, 0.13), smoothstep(0.38, 0.88, heat));
			fire = mix(fire, vec3(1.0, 0.95, 0.72), smoothstep(0.88, 1.60, heat));
			float glow = smoothstep(0.02, 0.34, heat);
			vec3 here = mix(soot * (1.0 - bare), min(fire * (0.86 + 0.30 * flash), vec3_splat(1.0)) * tint, glow);
			float thick = 1.0 - exp(-dens * min(go, z - last) * mix(9.0, 22.0, cool) / max(size, 0.3));
			sum += here * (left * thick);
			left *= 1.0 - thick;
		}
		z -= go;
	}
	float gone = 1.0 - smoothstep(0.80, 1.0, u);
	return vec4(sum * gone, (1.0 - left) * gone);
}

/*
 * Water thrown up by something that strikes it: every drop on its own ballistic path, so the column opens into a fountain and falls back as
 * curtains by itself. q = where the ray passes, in radii of the foot round the place of the hit as it is seen (x right, y up), px = one target
 * pixel in them. The camera looks down by 30 degrees. rgb = the lit water, premultiplied.
 */
vec4 Water_Burst(vec2 q, float px, float u, float seed, float stop_z)
{
	vec3 look = vec3(0.0, 0.5, 0.866);		// To the viewer: x right, y up from the water, z along it.
	vec3 sun = vec3(-0.55, 0.76, 0.35);
	vec3 from = vec3(q.x, 0.866 * q.y, -0.5 * q.y);
	float t = max(u, 0.03);
	float fall = 9.0 * t;					// The fastest drop leaves with 9 and is back after 1.
	float top = 9.0 * t * (1.06 - t) + 0.10;
	float wide = min(0.34 + 1.75 * t, 1.36);
	vec3 sum = vec3_splat(0.0);
	float left = 1.0;
	float side = wide * wide - q.x * q.x;
	float gone = 1.0 - smoothstep(0.80, 1.0, u);
	if (side > 0.0) {
		side = sqrt(side);
		// Sample the same planes in adjacent rays. Clamping the first
		// sample to the ceiling or the water shifts the entire column
		// across the jet at every step, striping the tips and the foam.
		float step_z = 2.0 * wide / (32.0 * 0.866);
		float first = min((0.5 * q.y + side) / 0.866, 2.0 * (top - from.y));
		float last = max(stop_z, max((0.5 * q.y - side) / 0.866, -2.0 * from.y));
		float z = (0.5 * q.y + wide) / 0.866;
		z -= floor(max(z - first, 0.0) / step_z) * step_z;
		vec2 way = vec2(seed * 41.0, seed * 73.0);
		float grain = (1.0 - smoothstep(0.35, 0.9, px / (0.02 + t * 0.20))) * (1.0 - 0.75 * smoothstep(0.55, 0.80, t));		// Grains finer than a pixel or a step would only flicker.
		float torn = smoothstep(0.12, 1.0, u);
		LOOP
		for (int i = 0; i < 32; ++i) {
			if (z < last || left < 0.03) {
				break;
			}
			float go = max(0.0, min(z, first) - max(z - step_z, last));
			vec3 w = from + look * (min(z, first) - 0.5 * go);
			float up = max(w.y, 0.0) / t + fall;		// How fast it left.
			vec2 dir = w.xz / (t * up);					// Where to, as a slope.
			float slope = length(dir);
			float speed = up / 9.0;
			// Noise finer than a step along the ray would show as dots.
			float cell = t * up / max(step_z, 1.5 * px);
			float f2 = smoothstep(18.0, 44.0, cell);
			float f3 = smoothstep(40.0, 100.0, cell) * grain;
			vec3 k1 = vec3(dir * 12.0 + way, speed * 1.7 + seed * 19.0);
			vec3 k2 = vec3(dir * 29.0 + way.yx, speed * 4.5 - seed * 7.0);
			// Near the mouth many directions meet inside a single step. Average
			// the coarsest octave there too, including its lighting probe.
			float f1 = smoothstep(6.0, 21.0, cell);
			float n1 = mix(0.5, Noise3(k1), f1);
			float n2 = mix(0.5, Noise3(k2), f2);
			float n3 = mix(0.5, Noise3(vec3(dir * 71.0 - way, speed * 13.0)), f3);
			float rough = mix(0.46, 0.26, torn) * n1 + mix(0.34, 0.40, torn) * n2 + mix(0.20, 0.34, torn) * n3;
			// Each direction has its own fastest drop: jets of different height, thin at their tips. The slower water leaves at a flatter angle.
			float reach = 0.38 + 0.46 * n1 + 0.42 * n2 + 0.16 * (n3 - 0.5) - 1.0 * max(slope - 0.08, 0.0) - speed;
			float cone = mix(0.33, 0.21, clamp(speed, 0.0, 1.0)) * (0.45 + 0.68 * n1 + 0.42 * n2) - slope;
			float body = min(reach * 2.2, cone * 7.0);
			float foot = length(w.xz);
			float dens = smoothstep(0.0, 0.60, body + (rough - 0.5) * (0.8 + 2.4 * torn) - 0.55 * torn * torn - 0.05) * (1.0 - smoothstep(0.86, 1.0, foot / wide));
			dens *= mix(1.0, smoothstep(-0.05, 0.42, w.y + 0.30 * (n2 - 0.5)), smoothstep(0.30, 0.70, t));		// Where it falls back in, it frays.
			// The foam round the foot.
			float m1 = Noise3(vec3(w.xz * 5.5 + way, t * 3.0));
			float mound = (0.12 + 0.30 * m1) * (1.0 - smoothstep(0.30, 1.0, foot / (0.26 + 0.66 * sqrt(t)))) * (1.0 - 0.70 * torn);
			float froth = smoothstep(0.0, 0.12, mound - w.y) * (0.30 + 0.60 * m1);
			dens = max(dens, froth);
			// Mist over the water while the curtains come down.
			float mist = (1.0 - smoothstep(0.10, 0.55, w.y)) * (1.0 - smoothstep(0.45, 1.05, foot)) * smoothstep(0.35, 0.75, t) * smoothstep(0.25, 0.70, m1);
			dens = max(dens, 0.16 * mist);
			dens *= smoothstep(-0.025, 0.060, w.y) * smoothstep(0.0, 0.12, top - w.y);
			if (dens > 0.01) {
				float thick = 1.0 - exp(-dens * go * mix(17.0, 8.0, torn));
				// Each jet has a lit and a shaded side, and so has the whole.
				vec2 to = vec2(-0.028, 0.018);
				float b = 0.58 * (n1 - mix(0.5, Noise3(k1 + vec3(to * 12.0, 0.05)), f1)) + 0.42 * (n2 - mix(0.5, Noise3(k2 + vec3(to * 29.0, 0.12)), f2));
				vec3 out_of = vec3(w.x, 0.22 + 0.25 * w.y, w.z);
				float lit = 0.46 + 0.34 * dot(out_of / max(length(out_of), 0.30), sun) + 1.75 * b + 0.70 * (max(rough, max(froth, 0.75 * mist)) - 0.5);
				vec3 here = mix(vec3(0.27, 0.44, 0.56), vec3(0.97, 0.99, 1.0), smoothstep(0.10, 1.02, lit));
				sum += here * (left * thick);
				left *= 1.0 - thick;
			}
			z -= step_z;
		}
	}
	vec4 all = vec4(sum, 1.0 - left);
	// Single drops on their paths.
	for (int k = 0; k < 20; ++k) {
		float fk = float(k);
		float h0 = Hash12(vec2(fk * 3.7 + seed * 57.0, 1.3));
		float h1 = Hash12(vec2(fk * 5.1 + seed * 31.0, 7.9));
		float h2 = Hash12(vec2(fk * 2.3 + seed * 83.0, 4.6));
		float angle = (fk + h0) * 0.3142;
		float leave = 9.0 * (0.62 + 0.46 * h1);
		float flat_ = leave * (0.16 + 0.24 * h2);
		vec2 along = vec2(cos(angle), sin(angle)) * flat_;
		float high = leave * t - 9.0 * t * t;
		vec2 at = vec2(along.x * t, 0.866 * high - 0.5 * along.y * t);
		vec2 run = vec2(along.x, 0.866 * (leave - 18.0 * t) - 0.5 * along.y);
		run /= max(length(run), 0.001);
		vec2 d = q - at;
		d = vec2(dot(d, vec2(run.y, -run.x)), dot(d, run) * 0.48);
		float big = max(0.024 + 0.034 * h2 * h0, px * 0.8);
		float drop = (1.0 - smoothstep(big * 0.45, big, length(d))) * step(0.0, high) * smoothstep(0.10, 0.22, u) * 0.9;
		float edge = min(1.42 - abs(q.x), min(q.y + 0.62, 3.05 - q.y));
		drop *= smoothstep(0.0, 0.22, edge) * smoothstep(stop_z, stop_z + big, 0.5 * high + 0.866 * along.y * t);
		all = vec4(all.rgb * (1.0 - drop) + vec3(0.84, 0.93, 0.99) * drop, all.a * (1.0 - drop) + drop);
	}
	return all * gone;
}

// Lightweight 1-octave 3D shadow density probe for Nuke_Mushroom_Field3D (avoids HLSL ?: evaluating all octaves).
float Nuke_Shadow_Dens3D(vec3 P, float prog, float cap_y, vec3 sd3)
{
	if (P.y < 0.008 || P.y > cap_y + 0.52) {
		return 0.0;
	}
	float r_xz = length(P.xz);
	float R_maj = 0.41 + 0.13 * smoothstep(0.0, 0.72, prog);
	float R_tub = 0.175 + 0.040 * smoothstep(0.0, 0.72, prog);
	float d_torus = length(vec2(r_xz - R_maj, (P.y - cap_y) * 1.18)) - R_tub;
	vec2 dq = vec2(r_xz / max(R_maj * 0.96, 0.12), (P.y - (cap_y + R_tub * 0.60)) / max(R_tub * 1.05, 0.08));
	float d_cap_base = min(d_torus, (length(dq) - 1.0) * R_tub);
	float under_hollow = R_tub * 0.70 - length(vec2((r_xz - R_maj * 0.48) * 0.86, (P.y - (cap_y - R_tub * 0.52)) * 1.25));
	d_cap_base = max(d_cap_base, under_hollow * 0.74);

	float stem_r = 0.118 + 0.024 * prog + 0.18 * exp(-P.y / 0.12) + 0.078 * smoothstep(cap_y - R_tub - 0.18, cap_y + 0.02, P.y);
	float d_stem_base = max(r_xz - stem_r, max(0.015 - P.y, P.y - (cap_y + R_tub * 0.40)));
	float d_dust = length(vec2(r_xz - (0.34 + 0.15 * prog), (P.y - 0.062) * 1.55)) - 0.072 * (1.0 - 0.26 * prog);

	float min_c = min(min(d_cap_base, d_stem_base), d_dust);
	if (min_c > 0.24) {
		return 0.0;
	}
	float expand_k = 1.0 - 0.30 * prog;
	vec3 P_cap = vec3(P.x * expand_k, (P.y - cap_y) * (1.0 - 0.18 * prog) + cap_y - prog * 0.48, P.z * expand_k);
	float b0 = 1.0 - abs(2.0 * Noise3(P_cap * 3.10 + sd3) - 1.0);
	return smoothstep(0.0, 0.130, -(min_c - 0.105 * (b0 - 0.38)));
}

// Evaluates 3D nuclear mushroom cloud density & part weights in ISOTROPIC 3D coordinates
// P = (X_right, Y_up, Z_toward_viewer) where 1.0 unit == plume_hw screen pixels in every axis!
// Returns vec4(density, fire_core, collar_weight, dust_skirt_weight).
vec4 Nuke_Mushroom_Field3D(vec3 P, float prog, float cap_y, float t, vec3 sd3)
{
	if (P.y < 0.008 || P.y > cap_y + 0.52) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}
	float r_xz = length(P.xz);

	// 1. Wide overhanging 3D Toroidal vortex mushroom cap + multi-lobed upper crown + recessed 3D underside throat.
	float R_maj = 0.41 + 0.13 * smoothstep(0.0, 0.72, prog);
	float R_tub = 0.175 + 0.040 * smoothstep(0.0, 0.72, prog);
	vec2 tq = vec2(r_xz - R_maj, (P.y - cap_y) * 1.18);
	float d_torus = length(tq) - R_tub;

	// Upper central 3D crown dome bridging across the top of the torus while keeping the underside ring hollow.
	vec2 dq = vec2(r_xz / max(R_maj * 0.96, 0.12), (P.y - (cap_y + R_tub * 0.60)) / max(R_tub * 1.05, 0.08));
	float d_crown = (length(dq) - 1.0) * R_tub;
	float d_cap_base = min(d_torus, d_crown);
	// Carve concave 3D underside hollow beneath the torus ring (outside the central stem) so 30-deg camera sees up inside it!
	float under_hollow = R_tub * 0.70 - length(vec2((r_xz - R_maj * 0.48) * 0.86, (P.y - (cap_y - R_tub * 0.52)) * 1.25));
	d_cap_base = max(d_cap_base, under_hollow * 0.74);

	// 2. Tall slender 3D Cylindrical helical updraft stem (~4.5x narrower than cap!) plugging UP into the 3D torus throat.
	float stem_top = cap_y + R_tub * 0.40;
	float root_fl = 0.18 * exp(-P.y / 0.12);
	float neck_fl = 0.078 * smoothstep(cap_y - R_tub - 0.18, cap_y + 0.02, P.y);
	float stem_r = 0.118 + 0.024 * prog + root_fl + neck_fl;
	vec2 stem_sway = vec2(sin(P.y * 3.4 - t * 1.2 + sd3.x), cos(P.y * 2.9 - t * 0.9 + sd3.z)) * 0.020 * smoothstep(0.08, 0.42, P.y);
	float r_stem = length(P.xz - stem_sway);
	float d_stem_base = max(r_stem - stem_r, max(0.015 - P.y, P.y - stem_top));

	// 3. True 3D ring-torus Wilson condensation collar around the exposed upper stem (foreshortened into a 2:1 3D ellipse!).
	float collar_vis = smoothstep(0.10, 0.24, prog) * (1.0 - smoothstep(0.64, 0.90, prog));
	float collar_R = 0.29 + 0.058 * prog;
	float collar_Y = cap_y - R_tub - 0.115;
	float d_collar = 1.0;
	if (collar_vis > 0.01 && collar_Y > 0.16) {
		d_collar = length(vec2(r_xz - collar_R, (P.y - collar_Y) * 1.85)) - 0.038 * collar_vis;
	}

	// 4. True 3D ground afterwind dust torus resting flat on the Y = 0 ground plane around the stem foot.
	float dust_R = 0.34 + 0.15 * prog;
	float d_dust = length(vec2(r_xz - dust_R, (P.y - 0.062) * 1.55)) - 0.072 * (1.0 - 0.26 * prog);

	// Generous coarse bound (>= max displacement 0.22) so protruding 3D cauliflower domes are never flat-clipped!
	float min_coarse = min(min(d_cap_base, d_stem_base), min(d_collar, d_dust));
	if (min_coarse > 0.30) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}

	// Pure isotropic 3D Cartesian cauliflower domes (zero rad_dir / polar stretching -> round 3D cumulus puffs everywhere!).
	float expand_k = 1.0 - 0.30 * prog;
	vec3 P_cap = vec3(P.x * expand_k, (P.y - cap_y) * (1.0 - 0.18 * prog) + cap_y - prog * 0.48, P.z * expand_k);
	float b_cap = Billow3(P_cap * 3.10 + sd3);
	float b_cap_mid = Billow3(P_cap * 6.40 - sd3.zxy + vec3(0.0, -prog * 0.35, 0.0));
	float b_cap_floret = 1.0 - abs(2.0 * Noise3(P_cap * 12.8 + sd3.yxz) - 1.0);
	float macro_3d = Noise3(P_cap * 1.75 + sd3.zyx);
	float disp_cap = 0.115 * (b_cap - 0.36) + 0.052 * (macro_3d - 0.45) + 0.048 * (b_cap_mid - 0.42) + 0.025 * (b_cap_floret - 0.45);
	float sdf_cap = d_cap_base - disp_cap;

	// Singularity-free 3D Cartesian helical stem billows (bounded twist by prog, never unbounded match clock t).
	float tw_ang = P.y * 2.6 - prog * 3.2;
	float cs_t = cos(tw_ang);
	float sn_t = sin(tw_ang);
	vec2 xz_stem = P.xz - stem_sway;
	vec3 P_stem = vec3(
		xz_stem.x * cs_t - xz_stem.y * sn_t,
		P.y * 0.95 - prog * 1.35,
		xz_stem.x * sn_t + xz_stem.y * cs_t
	);
	float b_stem = Billow3(P_stem * 5.4 + sd3.yzx);
	float sdf_stem = d_stem_base - 0.054 * (b_stem - 0.38);

	// 3D collar & ground dust ring billow break-up (driven by bounded prog, never unbounded match clock t).
	float sdf_collar = d_collar - 0.026 * (b_cap - 0.45);
	vec3 P_dust = vec3(P.x * 4.2, P.y * 6.0 - prog * 0.9, P.z * 4.2);
	float b_dust = Billow3(P_dust + sd3);
	float sdf_dust = d_dust - 0.050 * (b_dust - 0.40);

	float dens_cap = smoothstep(0.0, 0.135, -sdf_cap);
	float dens_stem = smoothstep(0.0, 0.088, -sdf_stem);
	float dens_col = smoothstep(0.0, 0.048, -sdf_collar) * 0.88 * collar_vis;
	float dens_dst = smoothstep(0.0, 0.080, -sdf_dust) * 0.80 * (1.0 - 0.30 * prog);

	float total_dens = max(max(dens_cap, dens_stem), max(dens_col, dens_dst));
	if (total_dens <= 0.002) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}

	// Internal 3D thermonuclear plasma core (inside the 3D torus tube, underside vortex throat, and stem centerline).
	float torus_core = exp(-dot(tq, tq) / max(R_tub * R_tub * 0.62, 0.005)) * dens_cap;
	float stem_core = exp(-(r_stem * r_stem) / max(stem_r * stem_r * 0.58, 0.003)) * dens_stem * smoothstep(0.02, 0.22, P.y);
	// Deep 3D creases between protruding cauliflower domes expose fierce glowing nuclear fire from inside!
	float crease_fire = clamp(1.08 - b_cap * 1.42, 0.0, 1.0) * dens_cap * 0.82
		+ clamp(1.05 - b_stem * 1.38, 0.0, 1.0) * dens_stem * 0.65;
	float fire_core = max(torus_core, stem_core * 0.92) * (0.58 + 0.78 * clamp(1.12 - b_cap, 0.0, 1.0)) + crease_fire;

	float w_col = clamp(dens_col / max(total_dens, 0.01), 0.0, 1.0) * (1.0 - dens_cap * 0.8);
	float w_dst = clamp(dens_dst / max(total_dens, 0.01), 0.0, 1.0) * (1.0 - max(dens_cap, dens_stem) * 0.75);
	return vec4(total_dens, fire_core, w_col, w_dst);
}

// Signed distance to a 3D starburst cluster of 19 tilted hexagonal emerald Tiberium crystal monoliths
// erupting radially out of Ground Zero (pure O(1) angular sector folding — zero Noise3 calls, zero smoke!).
float LiqTib_Crystal_Cluster_Sdf3D(vec3 P, float crystal_grow, vec3 sd3)
{
	if (P.y < 0.0 || P.y > 0.50 || crystal_grow <= 0.01) {
		return 1.0;
	}
	float r_xz = length(P.xz);
	if (r_xz > 0.64) {
		return r_xz - 0.54;
	}

	// 1. Primary central tilted hexagonal emerald crystal monolith.
	vec3 P0 = vec3(P.x - P.y * 0.11, P.y, P.z - P.y * 0.08);
	float h0 = 0.42 * crystal_grow;
	float hex0 = max(abs(P0.x), abs(P0.z) * 0.8660254 + abs(P0.x) * 0.50);
	float u0 = clamp(P.y / max(h0, 0.01), 0.0, 1.0);
	float w0 = 0.058 * (1.0 - 0.28 * u0) * clamp((h0 - P.y) * 5.2, 0.0, 1.0);
	float d_c0 = max(hex0 - w0, P.y - h0);

	// 2. Inner ring of 7 tilted 3D hexagonal crystal spires jutting outward at 25..42 degrees.
	float ang = atan2(P.z, P.x);
	float sec_w1 = 0.8975979;
	float ang1 = ang + sd3.x * 0.4;
	float sec1 = floor(ang1 / sec_w1 + 0.5);
	float a1 = ang1 - sec1 * sec_w1;
	float h1a = fract(sin(sec1 * 127.1 + sd3.y) * 43758.5453);
	float h1b = fract(sin(sec1 * 269.5 + sd3.z) * 24634.6345);
	float rad1 = r_xz * cos(a1);
	float lat1 = r_xz * sin(a1);
	float rb1 = 0.065 + 0.055 * h1b;
	float tilt1 = 0.44 + 0.28 * h1a;
	float sx1 = sin(tilt1);
	float cx1 = cos(tilt1);
	float sal1 = (rad1 - rb1) * sx1 + P.y * cx1;
	float spr1 = (rad1 - rb1) * cx1 - P.y * sx1;
	float len1 = (0.28 + 0.16 * h1a) * crystal_grow;
	float hex1 = max(abs(lat1), abs(spr1) * 0.8660254 + abs(lat1) * 0.50);
	float w1 = (0.040 + 0.014 * h1b) * (1.0 - 0.26 * clamp(sal1 / max(len1, 0.01), 0.0, 1.0)) * clamp((len1 - sal1) * 5.6, 0.0, 1.0);
	float d_c1 = max(hex1 - w1, max(-sal1, sal1 - len1));

	// 3. Outer ring of 11 steeper jagged emerald crystal spikes jutting out at 46..64 degrees.
	float sec_w2 = 0.5711986;
	float ang2 = ang + 0.33 + sd3.z * 0.3;
	float sec2 = floor(ang2 / sec_w2 + 0.5);
	float a2 = ang2 - sec2 * sec_w2;
	float h2a = fract(sin(sec2 * 173.3 + sd3.x) * 31415.9265);
	float h2b = fract(sin(sec2 * 311.7 + sd3.y) * 19283.7463);
	float rad2 = r_xz * cos(a2);
	float lat2 = r_xz * sin(a2);
	float rb2 = 0.18 + 0.14 * h2b;
	float tilt2 = 0.80 + 0.30 * h2a;
	float sx2 = sin(tilt2);
	float cx2 = cos(tilt2);
	float sal2 = (rad2 - rb2) * sx2 + P.y * cx2;
	float spr2 = (rad2 - rb2) * cx2 - P.y * sx2;
	float len2 = (0.17 + 0.13 * h2a) * crystal_grow;
	float hex2 = max(abs(lat2), abs(spr2) * 0.8660254 + abs(lat2) * 0.50);
	float w2 = (0.030 + 0.012 * h2b) * clamp((len2 - sal2) * 6.2, 0.0, 1.0);
	float d_c2 = max(hex2 - w2, max(-sal2, sal2 - len2));

	return min(d_c0, min(d_c1, d_c2));
}

// Smoke-free 3D C&C 3 Liquid Tiberium ("Ichor-LQ") Eruption Field in isotropic 3D coordinates
// P = (X_right, Y_up, Z_toward_viewer) where 1.0 unit == plume_hw screen pixels:
//   x = solid 3D faceted crystal spire SDF (< 0 inside crystal),
//   y = 3D pressurized liquid-ichor splash crown & fountain ligament emission,
//   z = soaring 3D Sarajevo triple-helix ion-plasma sky-beacon & fluted vertical aurora emission,
//   w = 3 razor-thin 3D foreshortened horizontal supersonic catalyst shock-halos.
vec4 LiqTib_Pillar_Field3D(vec3 P, float prog, float crystal_grow, float splash_env, float pillar_top, vec3 sd3)
{
	if (P.y < 0.004 || P.y > pillar_top + 0.10) {
		return vec4(1.0, 0.0, 0.0, 0.0);
	}
	float r_xz = length(P.xz);

	// 1. 3D Faceted Emerald Crystal Spire Cluster at Ground Zero.
	float d_cryst = LiqTib_Crystal_Cluster_Sdf3D(P, crystal_grow, sd3);

	// 2. 3D Parabolic Pressurized Liquid-Ichor Splash Crown & Fountain Jets (no smoke — pure liquid ligaments & droplets!).
	float liq_emit = 0.0;
	if (splash_env > 0.015 && P.y < 0.62 && r_xz < 0.88) {
		float sp_u = clamp(prog / 0.58, 0.0, 1.0);
		float r_crown = 0.06 + (0.20 + 0.58 * sp_u) * sqrt(max(P.y, 0.0) * 1.85);
		float y_crown = 0.14 + 0.44 * splash_env;
		float d_sheet = max(abs(r_xz - r_crown) - 0.032, P.y - y_crown);
		if (d_sheet < 0.065) {
			float n_liq = 1.0 - abs(2.0 * Noise3(vec3(P.x * 9.5, P.y * 5.2 - prog * 11.0, P.z * 9.5) + sd3) - 1.0);
			float lig = pow(clamp(n_liq, 0.0, 1.0), 2.5);
			liq_emit = lig * smoothstep(0.060, 0.0, d_sheet) * splash_env * 1.65;
		}
	}

	// 3. Towering Sarajevo Triple-Helix Emerald Ion-Plasma Sky-Beacon & Translucent Vertical Aurora Sheath
	// (TAPERS UPWARD to a sharp orbital beacon spire — NEVER widens into a mushroom cap!).
	float beacon_emit = 0.0;
	float taper = 1.0 - 0.55 * smoothstep(0.12, pillar_top, P.y);
	float base_flare = 0.10 * exp(-P.y / 0.13);
	float sheath_r = 0.24 * taper + base_flare;
	if (r_xz < sheath_r + 0.08) {
		float v_fade = smoothstep(pillar_top + 0.06, pillar_top - 0.24, P.y);
		float core_beam = exp(-(r_xz * r_xz) / max(0.0026 * taper * taper + 0.0004, 0.0004)) * 1.55;

		float hel_a = P.y * 6.4 - prog * 10.5 + sd3.x;
		float hel_r = (0.066 + 0.020 * sin(P.y * 3.8 - prog * 5.0)) * taper + base_flare * 0.65;
		float dh1 = length(P.xz - vec2(cos(hel_a), sin(hel_a)) * hel_r);
		float dh2 = length(P.xz - vec2(cos(hel_a + 2.094395), sin(hel_a + 2.094395)) * hel_r);
		float dh3 = length(P.xz - vec2(cos(hel_a + 4.188790), sin(hel_a + 4.188790)) * hel_r);
		float d_hel = min(dh1, min(dh2, dh3));
		float hel_strands = exp(-(d_hel * d_hel) / max(0.0015 * taper + 0.0003, 0.0003)) * 1.35;

		float n_aur = 1.0 - abs(2.0 * Noise3(vec3(P.x * 8.2, P.y * 2.0 - prog * 7.5, P.z * 8.2) + sd3.yzx) - 1.0);
		float aurora = pow(clamp(n_aur, 0.0, 1.0), 2.8) * exp(-r_xz / max(0.105 * taper + base_flare * 0.75, 0.025)) * 0.95;

		beacon_emit = (core_beam + hel_strands + aurora) * v_fade;
	}

	// 4. Three Razor-Thin 3D Foreshortened Horizontal Supersonic Catalyst Energy Shock-Halos (pure plasma, zero puffy smoke!).
	float halo_emit = 0.0;
	if (P.y < 1.02) {
		float R_a = 0.20 + 0.68 * smoothstep(0.0, 0.78, prog);
		vec2 qa = vec2(r_xz - R_a, (P.y - 0.075) * 2.8);
		float ha = exp(-dot(qa, qa) / 0.0018) * (1.0 - 0.42 * prog);

		float R_b = 0.14 + 0.46 * smoothstep(0.04, 0.84, prog);
		vec2 qb = vec2(r_xz - R_b, (P.y - 0.46) * 3.0);
		float hb = exp(-dot(qb, qb) / 0.0014) * smoothstep(0.04, 0.16, prog) * (1.0 - 0.36 * prog);

		float R_c = 0.10 + 0.30 * smoothstep(0.10, 0.90, prog);
		vec2 qc = vec2(r_xz - R_c, (P.y - 0.88) * 3.2);
		float hc = exp(-dot(qc, qc) / 0.0011) * smoothstep(0.10, 0.24, prog) * (1.0 - 0.32 * prog);

		halo_emit = (ha + hb * 0.92 + hc * 0.85) * 1.30;
	}

	return vec4(d_cryst, liq_emit, beacon_emit, halo_emit);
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

// Top-down world pixel coordinate from gl_FragCoord.xy (handles originBottomLeft cleanly).
vec2 Cfx_Frag_Px(vec2 raw_frag)
{
	vec2 fp = raw_frag * u_cfxMode.z;
	if (u_cfxGround.w > 0.5 && u_cfxGround.y > 0.0) {
		fp.y = (1.0 / u_cfxGround.y) - fp.y;
	}
	return fp;
}

// Converts a top-down world pixel coordinate to UV on s_cfxGround.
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
			precise vec2 cc = ci + vec2(float(i), float(j));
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

// Cheap algebraic height profile for a subterranean moving soil ridge (is_furrow < 0.5) or settling furrow ribbon
// (is_furrow >= 0.5), evaluated 3x for smooth relief normals while Voronoi fracture runs once per fragment.
float Burrow_Ridge_Profile(
	vec2 q,
	float org_n,
	float tear_n,
	float age,
	float is_furrow,
	out float outer_fade,
	out float prow_share,
	out float ax_out,
	out float along_env_out)
{
	if (is_furrow > 0.5) {
		float settle = clamp(age, 0.0, 1.0);
		float ax = abs(q.x) + org_n * 0.20 + tear_n * 0.07;
		outer_fade = 1.0 - smoothstep(0.66, 0.95, ax);
		float berm = exp(-pow((ax - 0.38) / 0.24, 2.0)) * outer_fade;
		prow_share = 0.0;
		ax_out = ax;
		along_env_out = 1.0;
		return berm * (0.72 + 0.28 * (1.0 - settle));
	}
	float y_org = q.y + org_n * 0.16 + tear_n * 0.08;
	float prow_u = clamp((y_org - 0.04 + tear_n * 0.12) / 0.88, 0.0, 1.0);
	float w_front = sqrt(max(1.0 - pow(prow_u, 1.50), 0.0));
	float w_rear = mix(0.66, 0.96, smoothstep(-0.96, 0.04, y_org));
	float w_edge = (y_org > 0.04) ? (w_front * 0.96) : w_rear;
	float ax = (abs(q.x) + org_n * 0.15 + tear_n * 0.06) / max(w_edge, 0.06);

	float along_back = smoothstep(-0.98, -0.45, y_org);
	float along_tip = 1.0 - smoothstep(0.72, 0.95, y_org);
	float along_env = along_back * along_tip;
	outer_fade = (1.0 - smoothstep(0.70, 1.00, ax)) * along_env;

	prow_share = smoothstep(-0.28, 0.22, y_org);
	float crown_bump = 1.0 + 0.34 * smoothstep(-0.14, 0.34, y_org) * (1.0 - smoothstep(0.48, 0.88, y_org));
	float mound_x = pow(max(1.0 - ax * ax, 0.0), 1.25);
	float split_berm = exp(-pow((ax - 0.36) / 0.27, 2.0)) * 0.86;
	float cross_h = mix(split_berm, mound_x, prow_share) * crown_bump;
	ax_out = ax;
	along_env_out = along_env;
	return cross_h * outer_fade * (0.78 + 0.22 * clamp(age, 0.0, 1.0));
}

// Distance from point pt to line segment [a, b] (used by kind 39 crowd capsules).
float Crowd_Seg_Dist(vec2 pt, vec2 a, vec2 b)
{
	vec2 ba = b - a;
	float denom = max(dot(ba, ba), 1.0e-5);
	float h = clamp(dot(pt - a, ba) / denom, 0.0, 1.0);
	return length(pt - a - ba * h);
}

// ---- The EM pulse (kind 40): PULSEFX1, PULSEFX2 and MEMPFX of 1999 at the view's own resolution. f is the animation's frame,
// always counted as PULSEFX1's: PULSEFX2 is the same disc, six frames further on and in other colours (cyan = 1). ----

// Colour by brightness: blue, violet, lilac, white; or smoke, slate, violet, cyan, white.
vec3 Emp_Ramp(float l, float cyan)
{
	vec3 c = mix(vec3(0.008, 0.119, 0.683), vec3(0.111, 0.183, 0.921), smoothstep(0.10, 0.28, l));
	c = mix(c, vec3(0.389, 0.294, 1.0), smoothstep(0.30, 0.46, l));
	c = mix(c, vec3(0.683, 0.476, 1.0), smoothstep(0.48, 0.62, l));
	c = mix(c, vec3(0.937, 0.746, 1.0), smoothstep(0.66, 0.82, l));
	vec3 s = mix(vec3(0.063, 0.063, 0.087), vec3(0.206, 0.198, 0.333), smoothstep(0.10, 0.34, l));
	s = mix(s, vec3(0.365, 0.333, 0.778), smoothstep(0.36, 0.52, l));
	s = mix(s, vec3(0.508, 0.381, 1.0), smoothstep(0.52, 0.66, l));
	s = mix(s, vec3(0.444, 0.937, 0.984), smoothstep(0.68, 0.82, l));
	return mix(mix(c, s, cyan), vec3(1.0, 1.0, 1.0), smoothstep(0.86, 0.98, l));
}

// The flash: a ragged ball with a white heart, short points up, down and on the diagonals and a long thin one to each side.
// p = pixels from its middle, side = the reach of the side points in pixels (0 = none yet).
vec4 Emp_Flash(vec2 p, float f, float radius, float side, float cyan, float seed)
{
	float r = length(p);
	vec2 dir = p / max(r, 0.001);
	float st = floor(f);
	float diag = abs(dir.x * dir.x - dir.y * dir.y);
	float has_side = smoothstep(10.0, 60.0, side);
	float points = exp(-abs(dir.x) * radius / 5.0) * 0.08 + exp(-diag * radius / 8.0) * 0.05 + exp(-abs(dir.y) * radius / 11.0) * 0.27 * has_side;
	float ragged = (Fbm(dir * 3.3 + vec2(seed * 11.0 + st * 3.7, seed * 5.0)) - 0.5) * 0.16 + (Noise(dir * 12.0 + vec2(st * 5.1, seed * 9.0)) - 0.5) * 0.07;
	float w = r / max(radius * (1.0 + points + ragged), 1.0);
	float grain = (Noise(p * 0.55 + vec2(st * 7.0, seed * 19.0)) - 0.5) * 0.05;
	float rays = exp(-abs(dir.x * dir.y) * r / 1.6) + exp(-diag * r / 3.2);
	float body = 1.0 - smoothstep(0.985, 1.02, w);
	float light = 1.12 - smoothstep(0.34, 1.02, w + grain) * 0.62 + rays * 0.10 * smoothstep(0.4, 0.7, w);

	float left = max(1.0 - abs(p.x) / max(side, 1.0), 0.0);
	float across = p.y / (0.6 + 4.6 * left * left);
	float lance = exp(-across * across) * smoothstep(0.0, 0.12, left) * has_side;
	light = max(light * step(w, 1.02), lance * (0.60 + 0.44 * left));

	float cover = max(body, smoothstep(0.25, 0.6, lance)) * mix(1.0 - 0.14 * smoothstep(4.0, 8.0, f), 1.0, smoothstep(0.76, 0.96, light));
	float halo = exp(-max(r - radius * 0.8, 0.0) / (radius * 0.30)) * mix(0.45, 0.28, cyan) * (1.0 - smoothstep(1.4, 1.9, r / radius));
	// PULSEFX2's ball has a rim of thin smoke where the other is blue.
	float smoke = cyan * smoothstep(0.68, 0.86, w + grain * 2.0) * (1.0 - lance);
	vec3 body_c = mix(Emp_Ramp(clamp(light, 0.0, 1.0), 0.0), vec3(0.090, 0.085, 0.120), smoke);
	cover *= 1.0 - 0.42 * smoke;
	return vec4(body_c * cover + vec3(0.50, 0.34, 1.0) * halo * (1.0 - cover) * (1.0 - smoke), cover);
}

// The disc: foam with holes in it, bolts from the middle to the rim, two rings of them, and at the end only the blue foam round a
// hole. g = pixels on the ground from its middle (not flattened), grown = its radius over that of 1999, hold = frames a bolt keeps
// its shape.
vec4 Emp_Disc(vec2 g, float f, float radius, float grown, float cyan, float seed, float hold)
{
	float r = length(g);
	float d = r / max(radius, 1.0);
	vec2 dir = (r > 0.001) ? (g / r) : vec2(1.0, 0.0);
	float fs = pow(max(grown, 0.3), 0.72);		// What is in it grows less than the disc.
	float r0 = r / fs;
	vec2 q = g / fs;
	float st = floor(f / max(hold, 1.0));
	float drift = f * 0.16;
	float edge = 1.0 + (Fbm(dir * 2.9 + vec2(seed * 17.0 + drift * 0.8, seed * 5.0)) - 0.5) * 0.16 + (Noise(dir * 13.0 + vec2(f * 0.6, seed * 9.0)) - 0.5) * 0.06;
	float dd = d / edge;

	// Foam.
	vec2 warp = vec2(Fbm(q * 0.050 + vec2(seed * 41.0, drift)), Fbm(q * 0.050 + vec2(seed * 19.0 + 9.0, -drift))) - vec2(0.5, 0.5);
	vec2 w = q + warp * 20.0;
	float fine = Noise(w * 0.19 + vec2(seed * 7.0, drift * 2.0));
	float foam = 0.40 * Noise(w * 0.085 + vec2(seed * 13.0, -drift)) + 0.31 * fine + 0.19 * Noise(q * 0.43 + vec2(drift * 3.0, seed * 29.0))
		+ 0.10 * Noise(q * 0.93 + vec2(seed * 3.0, -drift * 4.0));
	float violet = smoothstep(8.5, 12.0, f) * (1.0 - smoothstep(15.8, 18.8, f));
	float far_side = 0.5 - 0.5 * (dir.x * 0.35 + dir.y * 0.94);
	float level = 0.24 + 0.26 * violet * smoothstep(0.15, 0.75, dd) * (0.45 + 0.9 * far_side) + 0.18 * (1.0 - smoothstep(9.0, 12.0, f)) - 0.10 * smoothstep(17.0, 19.0, f)
		- 0.15 * cyan + (foam - 0.5) * (2.1 - 0.9 * smoothstep(16.0, 19.0, f));
	float over = max(level - mix(0.56, 0.44, cyan), 0.0);
	level = level - over + 0.24 * (1.0 - exp(-over / 0.24));
	float hole = smoothstep(15.0, 19.2, f);
	float holes = 0.36 + hole * 0.40 * (1.0 - smoothstep(0.08 + 0.12 * hole, 0.34 + 0.44 * hole, dd)) + 0.12 * smoothstep(0.82, 1.0, dd);
	float field = (1.0 - smoothstep(0.97, 1.015, dd)) * smoothstep(holes - 0.03, holes + 0.06, foam);

	// Bolts, as thick on the screen in every direction although the disc lies flat.
	float ang = atan2(g.y + 0.001, g.x);
	float thin_r = 0.5 / sqrt(dir.x * dir.x + 0.25 * dir.y * dir.y);
	float thin_t = 0.5 / sqrt(dir.y * dir.y + 0.25 * dir.x * dir.x);
	float hw = (3.3 - 0.7 * smoothstep(12.0, 15.0, f)) * pow(max(grown, 0.3), 0.576);
	float r_in = 0.12 + 0.46 * smoothstep(7.8, 13.2, f) * (1.0 - smoothstep(13.8, 18.4, f));
	float bolt = 0.0;
	float sheath = 0.0;
	for (int i = 0; i < 5; ++i) {
		float n = float(i);
		// Young, five that jump about; later two that stand between the inner ring and the rim.
		float late = step(12.6, f);
		float young = smoothstep(7.6, 8.6, f) * (1.0 - smoothstep(12.4, 13.6, f)) * step(Hash12(vec2(n * 3.9 + st * 5.3, seed * 57.0 + 8.1)), 0.86);
		float old = smoothstep(12.6, 13.6, f) * (1.0 - smoothstep(16.8 + 0.5 * min(n, 1.0), 17.8, f));
		float stands = late * step(n, 1.5);
		float on = mix(young, old, stands);
		if (on > 0.01) {
			float a0 = mix((n + 0.8 * Hash12(vec2(n * 7.3 + seed * 91.0, st * 3.1 + 1.7))) * 1.2566371, n * 2.3 - 1.35 + seed * 6.28 + 0.10 * (f - 13.0), stands);
			float start = mix(0.06, r_in * 0.92, stands);
			float stop = mix(0.99, 0.99 - 0.21 * n, stands);
			float bent = (Bolt_Kink(r0 / 17.0 + n * 13.7, st * 0.7 + n * 5.1 + seed * 31.0) * 12.0 + Bolt_Kink(r0 / 6.5 + n * 3.1, st * 1.3 + n * 2.7 + seed * 11.0) * 4.0) * smoothstep(0.0, 16.0, r0);
			float da = mod(ang - a0 + 3.14159265, 6.2831853) - 3.14159265;
			float off = abs(da * r - bent * fs) * thin_r + step(1.4, abs(da)) * 1000.0;
			float wide = hw * (0.70 + 0.60 * Noise(vec2(r0 * 0.11 + n * 5.0, st * 0.9 + n * 3.0)));
			float span = smoothstep(start - 0.05, start + 0.02, d) * (1.0 - smoothstep(stop - 0.03, stop + 0.02, dd)) * on;
			bolt = max(bolt, exp(-(off * off) / (wide * wide)) * span);
			sheath = max(sheath, exp(-off / (hw * 1.8)) * span);
		}
	}
	float turn = fract(ang / 6.2831853 + seed + 0.02 * f);
	float winds = smoothstep(14.6, 16.6, f);		// The inner ring ends as a spiral into the middle.
	float inner = r_in * (1.0 + winds * (0.9 * turn - 0.55));
	float seam = mix(1.0, smoothstep(0.0, 0.06, turn) * (1.0 - smoothstep(0.94, 1.0, turn)), winds);
	float wob = (Fbm(dir * 1.7 + vec2(seed * 3.0 + f * 0.10, seed * 8.0)) - 0.5) * 0.20 + (Noise(dir * 5.3 + vec2(st * 0.37, seed * 4.0)) - 0.5) * 0.07
		+ (Noise(dir * 13.0 + vec2(st * 0.9, seed * 6.0)) - 0.5) * 0.03;
	float gap_in = Noise(dir * 1.3 + vec2(20.0 + seed * 5.0, f * 0.22)) + 0.30 * smoothstep(13.6, 14.8, f) * (1.0 - smoothstep(15.4, 17.0, f));
	float gap_rim = Noise(dir * 1.9 + vec2(40.0 + seed * 9.0, f * 0.25)) + 0.24 * smoothstep(11.4, 12.2, f) * (1.0 - smoothstep(13.4, 15.2, f));
	float on_in = smoothstep(10.4, 11.6, f) * (1.0 - smoothstep(17.2, 18.0, f)) * smoothstep(0.26, 0.44, gap_in) * seam;
	float on_rim = smoothstep(10.4, 11.8, f) * (1.0 - smoothstep(16.0, 18.8, f)) * smoothstep(0.44, 0.60, gap_rim);
	float ring_w = hw * (0.55 + 0.90 * Noise(dir * 4.1 + vec2(7.0 + seed, st * 0.5)));
	float off_in = abs(d - inner - wob * min(1.0, r_in * 2.2)) * radius * thin_t;
	float off_rim = abs(dd - 0.955 - wob * 0.2) * radius * thin_t;
	bolt = max(bolt, max(exp(-(off_in * off_in) / (ring_w * ring_w)) * on_in, exp(-(off_rim * off_rim) / (ring_w * ring_w)) * on_rim));
	sheath = max(sheath, max(exp(-off_in / (hw * 1.8)) * on_in, exp(-off_rim / (hw * 1.8)) * on_rim));

	// The heart the flash leaves behind, and the ember in the hole.
	float heart = exp(-d * d * 14.4) * (1.0 - smoothstep(8.6, 10.8, f));
	vec2 e = vec2(g.x, g.y * 0.625) / (8.0 * pow(max(grown, 0.3), 0.432));
	float ember = exp(-dot(e, e)) * smoothstep(16.8, 17.8, f) * (1.0 - smoothstep(19.0, 20.2, f));

	bolt = clamp(bolt * (0.72 + 0.60 * fine), 0.0, 1.0);
	level = max(level + sheath * mix(0.46, 0.34, cyan) + heart * 0.9 + ember * 0.6, bolt * 1.05);
	float light = clamp(max(bolt, max(heart, ember * 0.8)), 0.0, 1.0);
	// The foam thins out in the steps of a translucent animation; what gives light keeps its strength.
	float thick = 1.0 - 0.08 * smoothstep(4.0, 5.0, f) - 0.08 * smoothstep(8.5, 9.5, f) - 0.12 * smoothstep(12.5, 13.5, f) - 0.14 * smoothstep(13.5, 19.0, f);
	float gone = 1.0 - smoothstep(19.0, 20.4, f);
	float cover = max(field, smoothstep(0.12, 0.55, light)) * mix(thick, 1.0, light) * gone;
	float glow = (sheath * 0.34 + light * 0.25) * gone;
	vec3 rgb = Emp_Ramp(clamp(level, 0.0, 1.0), cyan) * cover + mix(vec3(0.62, 0.46, 1.0), vec3(0.42, 0.62, 1.0), cyan) * glow * (1.0 - cover);
	return vec4(rgb, cover);
}

// The mobile pulse's ring: a violet band with sand coloured and dark flecks, band pixels wide.
vec4 Emp_Ring(vec2 g, float f, float radius, float band, float seed)
{
	float r = length(g);
	vec2 dir = g / max(r, 0.001);
	float half_band = max(band * 0.5, 1.0);
	float wob = (Fbm(dir * 2.3 + vec2(seed * 7.0, seed * 3.0)) - 0.5) * band * 0.55;
	float u = (r - (radius - half_band) - wob) / half_band;		// -1 at the inner edge, 1 at the outer one.
	float n1 = Noise(vec2(g.x * 0.13 + seed * 31.0 + f * 0.4, g.y * 0.30 - f * 0.3));
	float n2 = Noise(vec2(g.x * 0.34 - f * 0.5, g.y * 0.62 + seed * 17.0));
	float cover = (1.0 - smoothstep(0.72, 1.02, abs(u) + (n2 - 0.5) * 0.35)) * (0.95 - 0.35 * smoothstep(2.0, 8.0, f)) * (1.0 - smoothstep(10.8, 12.0, f));
	vec3 c = mix(vec3(0.62, 0.43, 1.0), vec3(0.78, 0.58, 1.0), smoothstep(0.45, 0.70, 0.6 * n1 + 0.4 * n2));
	c = mix(c, vec3(0.89, 0.79, 0.63), smoothstep(0.66, 0.80, n2) * 0.75);
	c = mix(c, vec3(0.37, 0.10, 0.06), smoothstep(0.62, 0.80, 1.0 - n1) * 0.70);
	float crest = (u - 0.45) / 0.28;
	return vec4((c + vec3(0.25, 0.18, 0.35) * exp(-crest * crest)) * cover, cover);
}

void main()
{
	float kind = v_texcoord1.x;
	// The opaque scene cuts a ray through fire and water, or a chord through
	// a cloud. Positive gap is empty space behind the effect's reference plane.
	float gap = 65535.0;
	bool world = u_cfxMode.w > 0.5;
	bool test_light = u_cfxMode.x > 0.5 && !(kind > 20.5 && kind < 21.5) && (kind < 36.5 || (kind > 43.5 && kind < 44.5));
	if ((world || test_light) && v_texcoord2.x > 0.0) {
		vec2 raw_frag = vec2(gl_FragCoord.x, u_cfxGround.w > 0.5 ? (u_viewRect.w - gl_FragCoord.y) : gl_FragCoord.y);
		vec2 pos = world ? raw_frag * u_cfxMode.z : Grid_Px(raw_frag);
		vec2 uv = (pos - u_cfxDepth.xy) * u_cfxDepth.zw;
		if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
			if (kind > 45.5 && u_cfxGround.z > 0.5) {
				vec2 suv = u_cfxAir.xy + uv * u_cfxGround.xy;
				if (u_cfxGround.w > 0.5) {
					suv.y = 1.0 - suv.y;
				}
				if (texture2DLod(s_cfxGround, suv, 0.0).a > 0.5 / 255.0) {
					discard;
				}
			}
			vec2 duv = (u_cfxGround.w > 0.5) ? vec2(uv.x, 1.0 - uv.y) : uv;
			gap = (texture2DLod(s_cfxDepth, duv, 0.0).r - v_texcoord2.x) * 65535.0;
			bool cloud = world && (abs(kind - 6.0) < 0.5 || abs(kind - 8.0) < 0.5);
			bool burst = abs(kind - 29.0) < 0.5 && (v_texcoord2.y < 1.5 || v_texcoord2.y > 3.5);
			bool water = abs(kind - 26.0) < 0.5 && v_texcoord2.y < 0.5;
			if (gap <= 0.0 && !(cloud || burst || water)) {
				discard;
			}
		} else if (kind > 45.5 && u_cfxGround.z > 0.5) {
			discard;
		}
	}

	// What comes out of a flier is covered by the fliers that are nearer: its own hull first of all.
	if (u_cfxAir.z > 0.0 && v_texcoord2.x > 0.0) {
		bool jet = kind > 14.5 && kind < 15.5 && v_texcoord2.y > 0.0;
		bool other = v_texcoord2.w > 63.5 && v_texcoord2.w < 64.5 && ((kind > 6.5 && kind < 7.5) || (kind > 10.5 && kind < 11.5) || (kind > 34.5 && kind < 35.5));
		if (jet || other) {
			vec2 raw_frag = vec2(gl_FragCoord.x, u_cfxGround.w > 0.5 ? (u_viewRect.w - gl_FragCoord.y) : gl_FragCoord.y);
			vec2 uv = ((world ? raw_frag * u_cfxMode.z : Grid_Px(raw_frag)) - u_cfxAir.xy) * u_cfxAir.zw;
			float own = v_texcoord2.x + (jet ? v_texcoord1.z : v_texcoord2.z) / 65535.0;
			vec2 auv = (u_cfxGround.w > 0.5) ? vec2(uv.x, 1.0 - uv.y) : uv;
			if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0 && !(own < texture2DLod(s_cfxAir, auv, 0.0).r)) {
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
	vec2 grad_u = vec2(dFdx(v_texcoord0.x), dFdy(v_texcoord0.x));
	float texel = abs(grad_u.x);		// Local x across one target pixel (kind 37), taken outside the branches.
	// The narrowest core that no pixel row steps over, whichever way the quad lies: a finer line is drawn this wide and as much fainter.
	float narrowest = 0.45 * dot(grad_u, grad_u);
	float fw_u = abs(grad_u.x) + abs(grad_u.y);
	float fw_v = abs(dFdx(v_texcoord0.y)) + abs(dFdy(v_texcoord0.y));

	if (kind < 1.5) {
		// Beams: hot white core, coloured glow falling off softly, energy flicker along the beam.
		float d = abs(p.x);
		float ends = Ends(p.y, p0, 1.5);
		float rail = step(0.5, kind);
		float wide = max(max(p1 * p1, 0.04), narrowest);
		float core = (p1 > 0.0) ? exp(-(d * d) / wide) * sqrt(max(p1 * p1, 0.04) / wide) : 0.0;	// p1 <= 0: a halo only, no core (laser fence halo).
		float glow = exp(-d / max(p2, 0.5));
		float n = Noise(vec2(p.y * 0.08 - t * 9.0, seed * 37.0));
		float flick = 1.0 + p3 * (n - 0.5) * 2.0 + p3 * 0.5 * sin(p.y * 0.45 - t * 55.0 + seed * 6.283);
		float lum = (core * (1.6 + 0.6 * rail) + glow * (0.55 - 0.2 * rail)) * flick;
		vec3 hot = mix(col, vec3(1.0, 1.0, 1.0), clamp(core * (0.85 + 0.15 * rail), 0.0, 1.0));
		col = hot;
		a = clamp(lum, 0.0, 1.0) * ends;
	} else if (kind < 2.5 && v_texcoord2.w > 0.0) {
		float u = clamp(p.y / max(p0, 1.0), 0.0, 1.0);
		float radius = mix(p1, p2, u);
		float x = p.x / radius;
		float bow = 0.47 * x * x * radius;
		float along = (p.y + bow) / v_texcoord2.w - p3;
		// Each compression has a rounded leading lip and a longer, translucent wake.
		float cycle = fract(along + 0.67) - 0.67;
		float lip = exp(-cycle * cycle * 115.0);
		float wake = exp(-cycle * cycle * (cycle < 0.0 ? 8.0 : 48.0));
		float mist = Noise(vec2(x * 2.4 + seed * 17.0, p.y * 0.08 - t * 4.0));
		float edge = abs(x) + 0.08 * (mist - 0.5);
		float body = 1.0 - smoothstep(0.68, 1.0 + 0.12 * wake, edge);
		float halo = exp(-1.65 * x * x);
		float front = (p.y - p0 + bow) / radius;
		float cap = (1.0 - smoothstep(0.0, 0.44, front)) * smoothstep(-0.65, 0.0, (p.y - bow) / radius);
		float crest = max(lip, exp(-front * front * 9.0));
		float energy = 0.23 + 0.37 * wake + 0.30 * crest + 0.16 * mist;
		float hot = 0.48 * crest + 0.26 * wake + 0.32 * u * age;
		col = mix(col, vec3(0.98, 1.0, 1.0), clamp(hot, 0.0, 1.0) * body);
		a = min(1.0, body * energy + 0.13 * halo) * cap;
	} else if (kind < 2.5) {
		// Firestorm generator coils.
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
		float span = max(1.0, 0.58 * p0 * sqrt(max(0.0, 1.0 - d2)));
		a = clamp(body, 0.0, 1.0) * smoothstep(-span, 0.18 * span, gap);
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
			// The local y axis points down the screen. The anchor is a third
			// of a radius below the centre. Its depth changes by 1/3 per row.
			float span = max(1.0, 0.57735 * p0 * lobe.w * th);
			float room = gap + p0 * (0.3333 + 1.3333 * lobe.z + (s.y - lobe.y) / 3.0);
			o *= smoothstep(-span, span, room);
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
		wisp *= smoothstep(-0.7 * p0 - 1.0, 1.0, gap);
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
		// Droplets share no lattice. Their centres travel with the spray.
		float drops = 0.0;
		LOOP
		for (int i = 0; i < 14; ++i) {
			vec2 id = vec2(float(i), seed * 73.0);
			float angle = 6.2831853 * Hash12(id + 0.72);
			float reach = sqrt(Hash12(id + 3.7)) * 0.87;
			vec2 d = p - vec2(cos(angle), sin(angle)) * reach;
			float r = (0.028 + 0.054 * Hash12(id + 5.2)) / (0.8 + 0.4 * p2);
			float aa = max(texel, 0.004);
			float spot = 1.0 - smoothstep(max(0.0, 0.5 * r - aa), r + 0.5 * aa, length(d));
			drops = max(drops, spot * min(1.0, r / aa));
		}
		a = drops * clamp(1.0 - dot(p, p), 0.0, 1.0);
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
		float m = v_texcoord2.w;
		if (p2 > 0.0 && m >= 0.0) {
			// The near wall of the ring hides all but what comes out below its lower edge, the near half of the mouth's ellipse; the jet starts at the lowest point of it.
			float c = cos(p3);
			float s = sin(p3);
			float ex = (p.x * c - p.y * s) / p2;
			float ey = p.y * c + p.x * s;
			a *= smoothstep(-0.25, 0.5, ey + m - m * sqrt(max(1.0 - ex * ex, 0.0)));
		}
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
		float wshade = clamp(1.0 - age, 0.25, 1.0);
		vec3 trough_col = vec3(0.06, 0.20, 0.30) * wshade;
		vec3 wcol = vec3(0.86, 0.94, 0.99) * wshade;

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
	} else if (kind > 45.5) {
		// The toe curves inwards and the arch leaves a gap ahead of the narrower heel.
		bool heel = p.y < -4.5;
		float waist = 1.0 - smoothstep(-3.0, 4.0, p.y);
		vec2 q = heel ? p - vec2(0.35, -10.0) : p - vec2(0.8 * waist - 0.45, 5.5);
		vec2 half_size = heel ? vec2(4.8, 4.0) : vec2(6.0 - waist, 8.5);
		float radius = heel ? 2.0 : mix(2.0, 4.8, smoothstep(3.0, 9.0, p.y));
		vec2 e = abs(q) - half_size + vec2_splat(radius);
		vec2 wall = max(e, vec2_splat(0.0)) * sign(q);
		float d = length(wall) + min(max(e.x, e.y), 0.0) - radius;
		vec2 n = wall / max(length(wall), 0.01);
		float aa = clamp(0.50 * dot(abs(n), vec2(fw_u, fw_v)), 0.30, 5.0);
		float pressed = 1.0 - smoothstep(-aa, aa, d);
		float lip = (1.0 - smoothstep(0.15, 1.55 + aa, abs(d))) * (1.0 - smoothstep(3.0, 9.0, max(fw_u, fw_v)));
		float facing = clamp(dot(n, vec2(p0, p1)), -1.0, 1.0);
		float shade = max(facing, 0.0) * lip;
		float rim = max(-facing, 0.0) * lip;
		vec3 floor_col = mix(vec3(0.16, 0.135, 0.105), vec3(0.32, 0.40, 0.50), p2);
		vec3 rim_col = mix(vec3(0.72, 0.66, 0.56), vec3(0.96, 0.98, 1.00), p2);
		col *= mix(floor_col * (1.0 - 0.4 * shade), rim_col, rim);
		a = (0.61 + 0.30 * shade) * pressed + 0.45 * (1.0 - pressed) * rim;
	} else if (kind > 44.5) {
		// Vehicle ground tracks (partsys.cpp, trackmath.h): single-pass shaded soil/road rut ribbon,
		// or screen-space drifted snow displacement (s_cfxGround) with smooth rock/road transition fading.
		float is_tracked = Bit(age, 0.0);
		float join_start = Bit(age, 1.0);
		float join_end = Bit(age, 2.0);
		float is_snow = Bit(age, 3.0);
		float is_hard = Bit(age, 4.0);
		float sun_ac = p2;
		float relief = p3 * (1.0 - is_hard);
		float n_luma = max(v_texcoord2.w, 0.12);

		float end_mask = 1.0;
		if (join_start < 0.5) {
			end_mask *= smoothstep(0.0, 0.22, p1);
		}
		if (join_end < 0.5) {
			end_mask *= 1.0 - smoothstep(0.78, 1.0, p1);
		}

		// Fade high-frequency tread/grain detail cleanly when zoomed out so it never shimmers.
		float detail_vis = 1.0 - smoothstep(4.5, 13.0, fw_v);

		if (is_snow > 0.5 && u_cfxGround.z > 0.5) {
			// Soft drifted snow displacement + progressive drift fill-in + smooth snow/rock/road transition fade.
			float track_age = clamp(p0, 0.0, 1.0);
			float fill_k = clamp(1.0 - 0.78 * smoothstep(0.05, 0.98, track_age), 0.12, 1.0);
			float age_fade = 1.0 - smoothstep(0.76, 1.0, track_age);
			float weight = mix(0.78, 1.15, is_tracked);
			float depth_k = weight * fill_k * end_mask;

			// 5-tap neighborhood snow-depth probe on s_cfxGround (daylight-normalized) for silky rock/snow transitions.
			vec2 frag_px = Cfx_Frag_Px(gl_FragCoord.xy);
			vec3 g_c = texture2DLod(s_cfxGround, Cfx_Ground_Uv(frag_px), 0.0).rgb;
			vec3 g_n = texture2DLod(s_cfxGround, Cfx_Ground_Uv(frag_px + vec2(0.0, -4.5)), 0.0).rgb;
			vec3 g_s = texture2DLod(s_cfxGround, Cfx_Ground_Uv(frag_px + vec2(0.0, 4.5)), 0.0).rgb;
			vec3 g_w = texture2DLod(s_cfxGround, Cfx_Ground_Uv(frag_px + vec2(-5.5, 0.0)), 0.0).rgb;
			vec3 g_e = texture2DLod(s_cfxGround, Cfx_Ground_Uv(frag_px + vec2(5.5, 0.0)), 0.0).rgb;
			vec3 lum_w = vec3(0.299, 0.587, 0.114);
			float inv_day = 1.0 / max(n_luma, 0.20);
			float l_loc = dot(g_c, lum_w) * inv_day;
			float l_avg = (l_loc * 2.0 + (dot(g_n, lum_w) + dot(g_s, lum_w) + dot(g_w, lum_w) + dot(g_e, lum_w)) * inv_day) / 6.0;
			float local_snow = smoothstep(0.28, 0.56, l_loc);
			float smooth_snow = smoothstep(0.24, 0.56, l_avg);
			float snow_depth = smooth_snow * mix(0.35, 1.0, local_snow) * clamp(relief, 0.0, 1.0);
			float rock_trans_fade = mix(0.30, 1.0, smoothstep(0.14, 0.46, smooth_snow));

			float sgn_u = (p.x >= 0.0) ? 1.0 : -1.0;
			float side_tag = sgn_u * 3.7 + seed * 19.0;
			float n_big = Fbm(vec2(p.y * 0.032 + seed * 41.0, side_tag + p.x * 0.65));
			float n_med = Noise(vec2(p.y * 0.095 + seed * 13.0, p.x * 1.8 + seed * 29.0));
			float clump = 0.66 * n_big + 0.34 * n_med;

			// Gentle outer-turn snowbank boost + wind-softened pillows that widen and slump as snow drifts in.
			float turn_bias = clamp(t, -1.0, 1.0);
			float outer_turn = 1.0 + clamp(turn_bias * sgn_u, -0.25, 1.0) * 0.42;
			float berm_center = mix(1.38, 1.50, track_age);
			float berm_sigma = mix(0.58, 0.72, track_age);
			float edge_j = (n_big - 0.5) * 0.26 * snow_depth;
			float au = abs(p.x) + edge_j;

			float tr_c = -(1.0 - smoothstep(0.58, 1.04, au)) * 0.92;
			float bm_c = exp(-pow((au - berm_center) / berm_sigma, 2.0)) * 0.72 * (0.62 + 0.68 * clump) * outer_turn;
			float H = (tr_c + bm_c) * depth_k;

			float eps = 0.20;
			float au_p = abs(p.x + eps) + edge_j;
			float au_m = abs(p.x - eps) + edge_j;
			float H_p = (-(1.0 - smoothstep(0.58, 1.04, au_p)) * 0.92 + exp(-pow((au_p - berm_center) / berm_sigma, 2.0)) * 0.72 * (0.62 + 0.68 * clump) * outer_turn) * depth_k;
			float H_m = (-(1.0 - smoothstep(0.58, 1.04, au_m)) * 0.92 + exp(-pow((au_m - berm_center) / berm_sigma, 2.0)) * 0.72 * (0.62 + 0.68 * clump) * outer_turn) * depth_k;
			float dH_du = (H_p - H_m) / (2.0 * eps);

			float floor_m = (1.0 - smoothstep(0.62, 0.96, au)) * depth_k;
			float cleat_h = 0.0;
			float cleat_dv = 0.0;
			if (is_tracked > 0.5) {
				float bar = 0.5 + 0.5 * cos(p.y * 0.44);
				cleat_h = (smoothstep(0.20, 0.82, bar) - 0.48) * 0.22 * floor_m * detail_vis;
				cleat_dv = -sin(p.y * 0.44) * 0.26 * floor_m * detail_vis;
			} else {
				float chev = 0.5 + 0.5 * cos(p.y * 0.50 + au * 2.2);
				cleat_h = (chev - 0.5) * 0.13 * floor_m * detail_vis;
				cleat_dv = -sin(p.y * 0.50 + au * 2.2) * 0.16 * floor_m * detail_vis;
			}
			float H_tot = H + cleat_h;
			float berm_env = exp(-pow((au - berm_center) / (berm_sigma * 1.15), 2.0));
			float dH_dv = cleat_dv + (n_med - 0.5) * 0.34 * berm_env * depth_k * detail_vis;

			// Screen-space terrain displacement: heave snow berms upward (-Y) and slightly outward; sink trench downward (+Y).
			vec2 dir_u = grad_u / max(length(grad_u), 1.0e-5);
			if (u_cfxGround.w > 0.5) {
				dir_u.y = -dir_u.y;
			}
			float eff_lift = H_tot * 2.3 * snow_depth;
			float eff_push = max(H_tot, 0.0) * 1.25 * snow_depth;
			vec2 src_px = frag_px + vec2(-dir_u.x * sgn_u * eff_push, eff_lift - dir_u.y * sgn_u * eff_push);
			vec3 disp_rgb = texture2DLod(s_cfxGround, Cfx_Ground_Uv(src_px), 0.0).rgb;

			// Sunlit snow pillows + saturated cool sky-blue trench & outer drop shadow.
			float u_to_sun = (sun_ac >= 0.0) ? p.x : -p.x;
			float u_lee = -u_to_sun;
			float sun_k = clamp(abs(sun_ac) * 1.15, 0.0, 1.0);
			float slope_sun = (-dH_du * sun_ac) + dH_dv * 0.28;

			float in_trench = (1.0 - smoothstep(0.75, 1.05, au)) * depth_k;
			float trench_cast = smoothstep(-0.35, 0.72, u_to_sun) * in_trench * (0.45 + 0.55 * sun_k);
			float outer_shadow = smoothstep(1.20, 1.64, u_lee) * (1.0 - smoothstep(1.72, 2.42, u_lee)) * sun_k * (0.55 + 0.45 * n_big) * outer_turn * depth_k;
			float lit_slope = smoothstep(0.05, 1.15, slope_sun) * snow_depth * (0.45 + 0.55 * (berm_env + (1.0 - smoothstep(0.55, 1.15, abs(u_to_sun + 0.85)))));
			float sh_slope = smoothstep(0.05, 1.25, -slope_sun);
			float sparkle = smoothstep(0.84, 0.99, Noise(vec2(p.y * 0.65 + seed * 9.0, p.x * 8.5))) * lit_slope * berm_env * 0.18 * detail_vis;

			vec3 sky_sh = vec3(0.42, 0.55, 0.75) * n_luma;
			vec3 rock_sh = vec3(0.09, 0.10, 0.12) * n_luma;
			vec3 sh_tint = mix(rock_sh, sky_sh, snow_depth);

			float sh_amt = clamp(
				in_trench * (0.30 + 0.14 * snow_depth)
				+ trench_cast * (0.14 + 0.34 * snow_depth)
				+ sh_slope * (0.12 + 0.34 * snow_depth)
				+ outer_shadow * 0.28 * snow_depth
				- cleat_h * 0.38,
				0.0, 0.76);

			float bright_amt = clamp(lit_slope * 0.31 + sparkle, 0.0, 0.52);
			vec3 snow_hi = min(disp_rgb * 1.22 + vec3(0.11, 0.13, 0.16) * n_luma, vec3(0.99, 0.99, 1.0));

			vec3 res = disp_rgb * (1.0 - sh_amt * (0.48 + 0.12 * snow_depth)) + sh_tint * (sh_amt * (0.08 + 0.26 * snow_depth));
			res = mix(res, snow_hi, bright_amt);

			// Shrink corridor smoothly back to the tire width when crossing onto bare rock/road so no wide halo bleeds over rock.
			float corridor = smoothstep(2.58, 1.38, au) * end_mask;
			float rock_body = (1.0 - smoothstep(0.92, 1.14, au)) * end_mask;
			float footprint_mask = mix(rock_body, clamp(corridor + outer_shadow * snow_depth, 0.0, 1.0), smoothstep(0.05, 0.38, snow_depth));
			float drift_vis = mix(0.24, 1.0, fill_k) * age_fade;

			col = res;
			a = clamp(footprint_mask * rock_trans_fade * drift_vis, 0.0, 1.0);
		} else {
			float wet = clamp(t, 0.0, 1.0);
			float aa_u = clamp(fw_u * 0.85, 0.03, 0.45);
			float along_n = p.y * 0.035 + seed * 41.0;
			float edge_n = (Noise(vec2(along_n, seed * 17.0 + sign(p.x) * 3.1)) - 0.5) * 0.14 * (1.0 - is_hard);
			float au = abs(p.x) + edge_n;
			float body = 1.0 - smoothstep(1.0 - aa_u * 0.65, 1.0 + aa_u * 0.65, au);

			float tread = 0.0;
			if (is_tracked > 0.5) {
				float bar = 0.5 + 0.5 * cos(p.y * 0.42);
				float cleat = smoothstep(0.18, 0.86, bar);
				float inner = 1.0 - smoothstep(0.68, 0.96, abs(p.x));
				tread = (cleat - 0.48) * 0.50 * inner * detail_vis;
			} else {
				float chev = 0.5 + 0.5 * cos(p.y * 0.48 + abs(p.x) * 2.4);
				float rib = 0.5 + 0.5 * cos(abs(p.x) * 6.2831853);
				tread = ((chev - 0.5) * 0.30 + (rib - 0.5) * 0.16) * detail_vis;
			}
			float grain = (Noise(vec2(p.y * 0.11 + seed * 29.0, p.x * 2.8 + seed * 13.0)) - 0.5) * 0.24 * (1.0 - 0.65 * is_hard) * detail_vis;

			// Pressed-in trough cross-section inside the tire width: sun-side wall in shadow, restrained far rim.
			float u_sun = (sun_ac >= 0.0) ? p.x : -p.x;
			float sun_k = clamp(abs(sun_ac) * 1.15, 0.0, 1.0) * relief;
			float trough_floor = mix(0.80, 1.04, 1.0 - smoothstep(0.25, 0.92, abs(p.x)));
			float shadow_wall = smoothstep(0.42, 0.84, u_sun) * (1.0 - smoothstep(0.88, 1.06, u_sun)) * sun_k;
			float rim_band = smoothstep(-1.08 - aa_u * 0.4, -0.84, u_sun) * (1.0 - smoothstep(-0.78, -0.45, u_sun)) * sun_k;

			float rut_mod = clamp(trough_floor + tread * (1.0 - 0.45 * is_hard) + grain + shadow_wall * 0.36, 0.25, 1.35);
			float dark_a = body * rut_mod * (1.0 + 0.18 * wet * (1.0 - is_hard) * (1.0 - is_snow));
			vec3 shadow_col = mix(vec3(0.05, 0.04, 0.03), vec3(0.14, 0.20, 0.30), is_snow) * n_luma;
			vec3 rut_col = mix(col, shadow_col, clamp(shadow_wall * 0.55, 0.0, 0.65));
			vec3 rim_col = mix(vec3(0.56, 0.48, 0.36), vec3(0.88, 0.92, 0.98), is_snow) * n_luma;
			float rim_a = rim_band * (is_snow > 0.5 ? 0.30 : 0.16);

			float total_a = clamp(dark_a + rim_a, 0.0, 1.0);
			float w_rim = rim_a / max(dark_a + rim_a, 0.001);
			col = mix(rut_col, rim_col, clamp(w_rim, 0.0, 0.85));
			a = total_a * end_mask;
			if (is_snow > 0.5) {
				a *= 0.39 * clamp((1.0 - p0) / 0.65, 0.0, 1.0);		// TrackMath::PLAIN_SNOW_ALPHA and HOLD_SHARE.
			}
		}
	} else if (kind > 43.5) {
		// Subterranean moving broken soil ridge and settling furrow (kind 44, shaderfx.cpp Draw_Underground_Trails).
		float mode = floor(p2 + 0.001);
		float mat = mod(mode, 8.0);
		float is_furrow = step(7.5, mode);
		float lift_px = max(p0, 0.0);
		float travel_u = p1;
		float is_grass = step(0.5, mat) * (1.0 - step(1.5, mat));
		float is_sand = step(1.5, mat) * (1.0 - step(2.5, mat));
		float is_snow = step(2.5, mat) * (1.0 - step(3.5, mat));

		if (abs(p.x) >= 1.04 || (is_furrow < 0.5 && (p.y < -1.04 || p.y > 1.04))) {
			discard;
		}
		vec2 wuv = (is_furrow > 0.5) ? vec2(p.x * 1.35, p.y * 1.35) : vec2(p.x * 1.45, p.y * 1.45 + travel_u);
		float ph1 = 0.5;
		float v_scale = (is_snow > 0.5) ? 1.85 : 2.25;
		float edge1 = Burrow_Voronoi(wuv, v_scale, seed, ph1);

		float org_n = Fbm(wuv * 1.85 + vec2(seed * 17.0, seed * 7.0)) - 0.5;
		float tear_freq = (is_grass > 0.5) ? 5.6 : (is_sand > 0.5 ? 2.8 : 4.2);
		float tear_n = Noise(wuv * tear_freq + vec2(seed * 29.0, seed * 13.0)) - 0.5;
		float rumple_n = Noise(wuv * 4.4 + vec2(seed * 11.0, seed * 37.0));
		float rumple_x = Noise((wuv + vec2(0.16, 0.0)) * 4.4 + vec2(seed * 11.0, seed * 37.0));
		float rumple_y = Noise((wuv + vec2(0.0, 0.16)) * 4.4 + vec2(seed * 11.0, seed * 37.0));
		float rumple = 0.84 + 0.34 * rumple_n;
		float plate_var = mix(0.94, 0.72 + 0.52 * ph1, smoothstep(0.0, 0.16, edge1));
		float plate_h = mix(plate_var, 0.90 + 0.20 * ph1, is_sand);
		float mat_crack = (is_sand > 0.5) ? 0.14 : ((is_snow > 0.5) ? 1.08 : 1.0);

		float outer_fade = 0.0;
		float prow_share = 0.0;
		float ax = 0.0;
		float along_env = 0.0;
		float base_h = Burrow_Ridge_Profile(p, org_n, tear_n, age, is_furrow, outer_fade, prow_share, ax, along_env);

		float eps = 0.045;
		float d0 = 0.0;
		float d1 = 0.0;
		float d2 = 0.0;
		float d3 = 0.0;
		float bx = Burrow_Ridge_Profile(p + vec2(eps, 0.0), org_n, tear_n, age, is_furrow, d0, d1, d2, d3);
		float by = Burrow_Ridge_Profile(p + vec2(0.0, eps), org_n, tear_n, age, is_furrow, d0, d1, d2, d3);

		float settle = clamp(age, 0.0, 1.0);
		float fine_cr = abs(2.0 * Noise(wuv * (v_scale * 2.15) + vec2(seed * 19.0, seed * 43.0)) - 1.0);
		float crack = 0.0;
		float spine = 0.0;
		float outer_ao = 0.0;
		if (is_furrow > 0.5) {
			float w1 = mix(0.11, 0.055, settle);
			float crack_env = 1.0 - smoothstep(0.42, 0.88, ax);
			float c1 = (1.0 - smoothstep(w1 * 0.22, w1, edge1)) * crack_env;
			float c2 = (1.0 - smoothstep(0.04, 0.16, fine_cr)) * crack_env * 0.58;
			float center_split = (1.0 - smoothstep(0.04, 0.19, abs(p.x + org_n * 0.14))) * (1.0 - 0.45 * settle);
			crack = clamp(max(max(c1, c2) * mat_crack, center_split * 0.72), 0.0, 1.0);
			float trough = 1.0 - smoothstep(0.08, 0.34, ax);
			spine = clamp(trough * (0.86 - 0.30 * settle) + base_h * 0.32 * smoothstep(0.42, 0.84, tear_n + 0.5), 0.0, 1.0) * outer_fade;
			outer_ao = smoothstep(0.48, 0.74, ax) * (1.0 - smoothstep(0.76, 0.98, ax)) * (0.55 + 0.45 * ph1) * (1.0 - 0.75 * settle);
		} else {
			float y_org = p.y + org_n * 0.14;
			float crack_env = (1.0 - smoothstep(0.48, 0.96, ax)) * along_env;
			float w1 = mix(0.09, 0.135, prow_share) * (1.0 - 0.35 * smoothstep(0.20, 0.90, ax));
			float c1 = (1.0 - smoothstep(w1 * 0.22, w1, edge1)) * crack_env;
			float c2 = (1.0 - smoothstep(0.04, 0.18, fine_cr)) * crack_env * 0.62;
			float spine_cleft = (1.0 - smoothstep(0.04, 0.22, abs(p.x + org_n * 0.12))) * smoothstep(-0.85, 0.55, y_org) * (1.0 - smoothstep(0.55, 0.86, y_org));
			crack = clamp(max(max(c1, c2) * mat_crack, spine_cleft * 0.82), 0.0, 1.0);
			float rear_trough = (1.0 - prow_share) * (1.0 - smoothstep(0.08, 0.34, ax));
			spine = clamp(spine_cleft * 0.85 + rear_trough * 0.75 + base_h * 0.36 * smoothstep(0.38, 0.82, tear_n + 0.5), 0.0, 1.0) * outer_fade;
			outer_ao = smoothstep(0.54, 0.80, ax) * (1.0 - smoothstep(0.82, 1.04, ax)) * along_env * (0.58 + 0.42 * ph1) * (1.0 - 0.68 * smoothstep(0.30, 0.82, y_org));
		}

		float H = max(0.0, base_h * plate_h * rumple * (1.0 - 0.35 * crack));
		vec2 slope_loc = clamp(
			vec2(base_h - bx, base_h - by) / eps * (plate_h * rumple)
			+ vec2(rumple_n - rumple_x, rumple_n - rumple_y) * (2.6 * base_h),
			vec2(-2.2, -2.2), vec2(2.2, 2.2));

		float fwd_ang = v_texcoord2.w;
		vec2 sfwd = vec2(cos(fwd_ang), sin(fwd_ang));
		vec2 sright = vec2(-sfwd.y, sfwd.x);
		vec2 slope_g = sright * slope_loc.x + sfwd * slope_loc.y;

		float grain = Fbm(wuv * 4.5 + vec2(seed * 29.0, seed * 13.0));
		float speck = Noise(wuv * 11.0 + vec2(seed * 41.0, seed * 7.0));
		float clod_n = Noise(wuv * 8.5 + vec2(seed * 53.0, seed * 19.0));

		float lift = H * lift_px;
		float lat_sign = (p.x >= 0.0) ? 1.0 : -1.0;
		vec2 peel = sright * vec2(1.0, 0.5) * (lat_sign * H * lift_px * mix(0.32, 0.20, is_sand));
		vec2 frag_px = Cfx_Frag_Px(gl_FragCoord.xy);
		vec3 surf = col;
		if (u_cfxGround.z > 0.5) {
			vec2 src_px = frag_px + vec2(-peel.x, lift - peel.y);
			surf = texture2DLod(s_cfxGround, Cfx_Ground_Uv(src_px), 0.0).rgb;
		}

		vec2 sun2 = vec2(cos(p3), sin(p3));
		float slope_dot = dot(slope_g, sun2) + (speck - 0.5) * 0.20;
		float relief = clamp(1.0 + slope_dot * mix(0.44, 0.30, is_sand) * clamp(lift_px / 7.0, 0.25, 1.25), 0.66, 1.34);
		vec3 crust_c = surf * relief;
		if (is_snow > 0.5) {
			crust_c += vec3(0.06, 0.07, 0.09) * clamp(slope_dot, 0.0, 1.0) * H;
		}

		float sub_lit = clamp(0.74 + 0.26 * grain + 0.22 * dot(sright * lat_sign, sun2), 0.52, 1.18);
		vec3 sub_c = col * sub_lit * (0.86 + 0.26 * speck);

		float spoil_clods = smoothstep(0.58, 0.85, clod_n * 0.68 + grain * 0.44) * smoothstep(0.04, 0.32, H + spine * 0.6);
		float sub_mix = clamp(
			spine * mix(0.78, 0.46, is_snow)
			+ crack * mix(0.74, 0.50, is_snow)
			+ spoil_clods * mix(0.62, 0.38, is_snow),
			0.0, 1.0);
		vec3 body_c = mix(crust_c, sub_c, sub_mix);
		body_c *= 1.0 + spoil_clods * (0.18 * dot(sright * lat_sign, sun2) - 0.10);
		body_c *= 1.0 - mix(0.40, 0.22, is_snow) * crack * (1.0 - 0.5 * is_sand);

		float lee = 0.55 + 0.45 * clamp(-dot(sright * lat_sign, sun2), 0.0, 1.0);
		float ao_k = outer_ao * lee * clamp(lift_px / 7.0, 0.20, 1.0) * mix(0.26, 0.16, is_sand);
		body_c *= 1.0 - ao_k;

		float edge_fade = (1.0 - smoothstep(0.70, 0.98, abs(p.x)));
		if (is_furrow < 0.5) {
			edge_fade *= (1.0 - smoothstep(0.84, 1.0, abs(p.y)));
		}
		float dist_cov = clamp(
			smoothstep(0.03, 0.20, H)
			+ crack * 0.88
			+ spine * 0.82
			+ spoil_clods * 0.72
			+ outer_ao * 0.54,
			0.0, 1.0);
		float ground_a = dist_cov * edge_fade;
		if (ground_a <= 0.005) {
			discard;
		}
		col = body_c;
		a = ground_a;
	} else if (kind > 42.5) {
		// Render-only urban pedestrian crowd figure, ground shadow, and fallen/blasted/squished casualty (gpucrowds.cpp).
		float p4 = v_texcoord2.w;
		float px_h = max(p0, 6.0);
		float aa = clamp(1.15 / px_h, 0.03, 0.14);

		if (p2 >= 2.5) {
			// Mode 3: standalone rain umbrella canopy (0 = HD 3D ray-cast, 1 = classic 8-bit 1x pixel-art)
			// or burning flame overlay (3) layered over real CIV1..3 / TKCIV1..3 sprites.
			if (p3 >= 2.5) {
				// Flickering flame tongues over a burning pedestrian sprite.
				float fl_n = Fbm(vec2(p.x * 4.5 + seed * 19.0, p.y * 4.5 - t * 9.5));
				float fl_env = (1.0 - smoothstep(0.16, 0.56, abs(p.x))) * smoothstep(0.15, 0.50, p.y) * (1.0 - smoothstep(0.75, 1.02, p.y));
				float flame = smoothstep(0.28, 0.78, fl_n + fl_env * 0.55) * fl_env;
				col = mix(vec3(0.96, 0.34, 0.06), vec3(1.0, 0.90, 0.42), clamp(flame * 1.4, 0.0, 1.0));
				a = clamp(flame * 0.92, 0.0, 1.0);
			} else if (p3 >= 0.5) {
				// Classic 8-bit 1x pixel-art umbrella matched to original stock SHP civilians:
				// quantized strictly to the 1x game-pixel grid, 1-px dark ink outline, 4-stop stepped palette + 2x2 dither, zero 3D gloss.
				float qw = max(floor(px_h * 0.90 + 0.5), 12.0);
				float qh = max(floor(px_h + 0.5), 14.0);
				vec2 pix = floor(vec2((p.x * 0.5 + 0.5) * qw, p.y * qh));
				float lean_px = floor(clamp(p4, -1.0, 1.0) * 1.2 + 0.5);
				float cx = floor(qw * 0.5) + lean_px;
				float cy = floor(qh * 0.64);
				vec2 dpx = pix - vec2(cx, cy);
				float adx = abs(dpx.x);
				float dy = dpx.y;

				// 13x7 px Westwood-proportioned dome arch with 3-lobe scalloped lower brim.
				float top_y = (adx <= 6.0) ? floor(4.15 * sqrt(max(0.0, 1.0 - (adx * adx) / 39.5)) + 0.35) : -99.0;
				float in_dome = step(adx, 6.0) * step(0.0, dy) * step(dy, top_y);
				float in_brim = step(adx, 5.0) * step(-1.5, dy) * step(dy, -0.5) * step(0.5, abs(adx - 2.0));
				float in_canopy = max(in_dome, in_brim);

				// 1-px dark outline on exposed top and outer-side silhouette pixels.
				float n_up = step(adx, 6.0) * step(0.0, dy + 1.0) * step(dy + 1.0, top_y);
				float adx_out = adx + 1.0;
				float n_side_top = (adx_out <= 6.0) ? floor(4.15 * sqrt(max(0.0, 1.0 - (adx_out * adx_out) / 39.5)) + 0.35) : -99.0;
				float n_side = max(
					step(adx_out, 6.0) * step(0.0, dy) * step(dy, n_side_top),
					step(adx_out, 5.0) * step(-1.5, dy) * step(dy, -0.5) * step(0.5, abs(adx_out - 2.0))
				);
				float is_edge = in_canopy * (1.0 - n_up * n_side);

				// 1-px top ferrule nib at (0, +5); lower pole sits behind the character's head/body so never drawn across the face.
				float is_tip = step(adx, 0.25) * step(4.5, dy) * step(dy, 5.5);

				// Muted 8-bit Tiberian Sun palette (opaque indexed ramps, no smooth translucent 3D Fresnel).
				float uh = fract(seed * 13.73);
				vec3 base_col = (uh < 0.22) ? vec3(0.58, 0.61, 0.65)
					: ((uh < 0.44) ? vec3(0.18, 0.26, 0.44)
					: ((uh < 0.62) ? vec3(0.24, 0.25, 0.29)
					: ((uh < 0.78) ? vec3(0.58, 0.19, 0.19)
					: ((uh < 0.90) ? vec3(0.24, 0.37, 0.25) : vec3(0.64, 0.50, 0.22)))));

				// 4-stop stepped Westwood top-left shading + subtle 2x2 pixel checkerboard dither + 1-px rib lines.
				float dither = (step(0.5, fract((pix.x + pix.y) * 0.5)) - 0.5) * 0.14;
				float lit = clamp(0.52 - dpx.x * 0.085 + dy * 0.11 + dither, 0.0, 1.0);
				float band = floor(lit * 3.999) / 3.0;
				float shade = 0.42 + 0.66 * band;
				float is_rib = step(abs(adx - 2.0), 0.25) * step(-0.5, dy) * step(dy, 2.5) * in_dome * (1.0 - is_edge);
				vec3 fill_rgb = base_col * shade * (1.0 - 0.24 * is_rib);
				vec3 outline_rgb = base_col * 0.22 + vec3(0.04, 0.04, 0.05);
				vec3 canopy_rgb = mix(fill_rgb, outline_rgb, max(is_edge * 0.85, in_brim * 0.72));

				vec3 out_c = vec3(0.0, 0.0, 0.0);
				float out_a = 0.0;
				if (in_canopy > 0.5) {
					out_c = canopy_rgb;
					out_a = 1.0;
				}
				if (is_tip > 0.5) {
					out_c = vec3(0.32, 0.34, 0.38);
					out_a = 1.0;
				}
				col = out_c * v_color0.rgb;
				a = out_a;
			} else {
				// True 3D ray-cast isometric 8-ribbed umbrella (4x HD mode: top dome, scalloped brim, shadowed underside, ferrule tip, handle, drop shadow).
				float lean_x = clamp(p4, -1.0, 1.0) * 0.22 + (fract(seed * 7.13) - 0.5) * 0.14;
				float lean_z = clamp(p1, -1.0, 1.0) * 0.16 + (fract(seed * 11.41) - 0.5) * 0.10;
				// Isometric ~38-deg overhead view: pole axis W points up and tilted toward camera (+Z) + motion lean.
				vec3 W = normalize(vec3(lean_x, 0.76, 0.65 + lean_z));
				vec3 V = normalize(cross(vec3(1.0, 0.0, 0.0), W));
				vec3 U = cross(V, W);

				// Isotropic coordinates q in canopy-radius units centered at the 3D rim plane (half_w = 0.45*h, R = 0.34*h).
				vec2 q = vec2(p.x * 1.3235 - lean_x * 0.16, (p.y - 0.72) * 2.9412);
				float aa_q = clamp(1.30 / max(px_h * 0.34, 3.0), 0.035, 0.16);

				// Orthographic ray from camera along -Z into local umbrella frame (u, v, w).
				vec3 O_w = vec3(q.x, q.y, 2.2);
				vec3 o = vec3(dot(O_w, U), dot(O_w, V), dot(O_w, W));
				vec3 d = vec3(-U.z, -V.z, -W.z);

				// Shallow 3D paraboloid dome: w = H_dome * (1 - (u^2 + v^2)).
				float H_dome = 0.50;
				float qa = H_dome * (d.x * d.x + d.y * d.y);
				float qb = d.z + 2.0 * H_dome * (o.x * d.x + o.y * d.y);
				float qc = o.z - H_dome + H_dome * (o.x * o.x + o.y * o.y);
				float disc = qb * qb - 4.0 * qa * qc;

				float rot_off = seed * 6.2831853;
				float outer_mask = 0.0;
				float inner_mask = 0.0;
				vec3 hit_o = vec3(0.0, 0.0, 0.0);
				vec3 hit_i = vec3(0.0, 0.0, 0.0);
				float r_o = 2.0;
				float rim_o = 1.0;
				float ang_o = 0.0;

				if (disc > 0.0 && qa > 1.0e-4) {
					float sq = sqrt(disc);
					float s_near = (-qb - sq) / (2.0 * qa);
					float s_far = (-qb + sq) / (2.0 * qa);

					hit_o = o + s_near * d;
					r_o = length(hit_o.xy);
					ang_o = atan2(hit_o.y, hit_o.x) + rot_off;
					float scallop_o = 1.0 - 0.058 * (1.0 - abs(cos(ang_o * 4.0)));
					float sil_aa = smoothstep(0.0, max(aa_q * 1.4, 0.06), sq);
					outer_mask = (1.0 - smoothstep(scallop_o - aa_q, scallop_o + aa_q, r_o)) * sil_aa;
					rim_o = scallop_o;

					hit_i = o + s_far * d;
					float r_i = length(hit_i.xy);
					float ang_i = atan2(hit_i.y, hit_i.x) + rot_off;
					float scallop_i = 1.0 - 0.058 * (1.0 - abs(cos(ang_i * 4.0)));
					inner_mask = (1.0 - smoothstep(scallop_i - aa_q, scallop_i + aa_q, r_i)) * (1.0 - outer_mask);
				}

				// Palette: clear Tokyo vinyl + navy, charcoal, crimson, pine, ochre cloth.
				float uh = fract(seed * 13.73);
				float u_is_clear = step(uh, 0.34);
				vec3 base_col = (uh < 0.34) ? vec3(0.84, 0.89, 0.94)
					: ((uh < 0.58) ? vec3(0.18, 0.25, 0.42)
					: ((uh < 0.74) ? vec3(0.24, 0.25, 0.29)
					: ((uh < 0.86) ? vec3(0.58, 0.17, 0.19)
					: ((uh < 0.94) ? vec3(0.20, 0.35, 0.25) : vec3(0.68, 0.50, 0.18)))));

				// 8 radial gores & ribs with billowed per-panel 3D normal shading.
				float gore_u = fract(ang_o * (8.0 / 6.2831853));
				float rib_dist = min(gore_u, 1.0 - gore_u) * max(r_o, 0.10);
				float rib_line = (1.0 - smoothstep(0.022, 0.068, rib_dist)) * smoothstep(0.06, 0.20, r_o);
				float gore_slope = (gore_u - 0.5) * 2.0;

				vec2 tang = vec2(-hit_o.y, hit_o.x) / max(r_o, 0.05);
				vec3 N_loc = normalize(vec3(2.0 * H_dome * hit_o.x, 2.0 * H_dome * hit_o.y, 1.0)
					+ vec3(tang * gore_slope * 0.24 * smoothstep(0.08, 0.45, r_o), 0.0));
				vec3 N_view = normalize(N_loc.x * U + N_loc.y * V + N_loc.z * W);

				// Upper-left wet overcast sky key + specular sheen + Fresnel rim.
				vec3 L_dir = normalize(vec3(-0.54, 0.60, 0.59));
				float ndotl = clamp(dot(N_view, L_dir), 0.0, 1.0);
				float hemi = 0.5 + 0.5 * N_view.y;
				vec3 H_vec = normalize(L_dir + vec3(0.0, 0.0, 1.0));
				float spec = pow(max(dot(N_view, H_vec), 0.0), mix(16.0, 34.0, u_is_clear));
				float fres = pow(1.0 - clamp(N_view.z, 0.0, 1.0), 2.2);
				float rim_piping = smoothstep(rim_o * 0.80, rim_o, r_o);
				float apex_cap = 1.0 - smoothstep(0.06, 0.14, r_o);

				// Lit outer cloth vs. translucent frosted vinyl.
				float shade = 0.36 + 0.46 * ndotl + 0.24 * hemi;
				vec3 cloth_rgb = base_col * shade * (1.0 - 0.26 * rib_line) * (1.0 - 0.18 * rim_piping)
					+ vec3(0.28, 0.31, 0.36) * spec * 0.55 + vec3(0.18, 0.20, 0.24) * fres * 0.35;
				vec3 vinyl_rgb = mix(base_col * (0.64 + 0.34 * ndotl + 0.16 * hemi), vec3(0.95, 0.98, 1.0), fres * 0.55 + rim_piping * 0.45)
					+ vec3(0.45, 0.48, 0.54) * spec * 0.85;
				vinyl_rgb = mix(vinyl_rgb, vec3(0.28, 0.31, 0.35), rib_line * 0.58);
				vec3 outer_rgb = mix(cloth_rgb, vinyl_rgb, u_is_clear);
				// Small dark metal cap/hub at top apex.
				outer_rgb = mix(outer_rgb, vec3(0.18, 0.20, 0.23) * (0.7 + 0.5 * ndotl), apex_cap * 0.85);
				float outer_a = mix(0.96, clamp(0.46 + 0.36 * fres + 0.26 * rib_line + 0.24 * rim_piping + 0.28 * spec, 0.0, 0.90), u_is_clear);

				// Dark shadowed inner underside cavity (depth cue!).
				float ang_i2 = atan2(hit_i.y, hit_i.x) + rot_off;
				float rib_i = 1.0 - smoothstep(0.025, 0.075, min(fract(ang_i2 * (8.0 / 6.2831853)), 1.0 - fract(ang_i2 * (8.0 / 6.2831853))) * max(length(hit_i.xy), 0.12));
				vec3 inner_rgb = mix(base_col * 0.22, vec3(0.32, 0.36, 0.42), u_is_clear * 0.65) * (1.0 - 0.30 * rib_i);
				float inner_a = mix(0.94, 0.56, u_is_clear);

				// Upper spindle stub strictly inside the shadowed underside cavity (never protruding down across the character's face) + top metallic ferrule nib.
				vec2 pole_xy = vec2(W.x, W.y);
				float d_shaft = Crowd_Seg_Dist(q, pole_xy * -0.18, pole_xy * 0.08) - 0.052;
				float m_shaft = (1.0 - smoothstep(-aa_q, aa_q, d_shaft)) * (1.0 - outer_mask) * inner_mask;
				float d_tip = Crowd_Seg_Dist(q, pole_xy * (H_dome - 0.02), pole_xy * (H_dome + 0.15)) - 0.048;
				float m_tip = (1.0 - smoothstep(-aa_q, aa_q, d_tip)) * (1.0 - outer_mask);

				// Soft ambient contact shadow cast over the character's head/shoulders directly beneath the rim.
				vec2 sh_q = vec2(q.x * 1.12, (q.y + 0.34) * 1.95);
				float m_drop = (1.0 - smoothstep(0.35, 1.05, length(sh_q))) * (1.0 - outer_mask) * (1.0 - inner_mask) * (1.0 - m_shaft);
				float drop_a = m_drop * mix(0.32, 0.14, u_is_clear);

				// Composite back-to-front: drop shadow -> inner cavity -> shaft -> outer dome -> tip ferrule.
				vec3 out_c = vec3(0.05, 0.06, 0.08);
				float out_a = drop_a;

				float ia = inner_mask * inner_a;
				out_c = mix(out_c, inner_rgb, ia / max(out_a + ia * (1.0 - out_a), 0.001));
				out_a = out_a + ia * (1.0 - out_a);

				float sa = m_shaft * 0.88;
				out_c = mix(out_c, vec3(0.16, 0.17, 0.20), sa / max(out_a + sa * (1.0 - out_a), 0.001));
				out_a = out_a + sa * (1.0 - out_a);

				float oa = outer_mask * outer_a;
				out_c = mix(out_c, outer_rgb, oa / max(out_a + oa * (1.0 - out_a), 0.001));
				out_a = out_a + oa * (1.0 - out_a);

				float ta = m_tip * 0.92;
				out_c = mix(out_c, vec3(0.38, 0.42, 0.48), ta / max(out_a + ta * (1.0 - out_a), 0.001));
				out_a = out_a + ta * (1.0 - out_a);

				col = out_c * v_color0.rgb;
				a = clamp(out_a, 0.0, 1.0);
			}
		} else if (p2 > 0.5 && p2 < 1.5) {
			// Mode 1: soft elliptical ground contact shadow.
			float widen = (abs(p4) > 0.15) ? 1.18 : 1.0;
			vec2 sq = vec2(p.x / widen, p.y);
			float r2 = dot(sq, sq);
			a = (1.0 - smoothstep(0.18, 1.0, r2));
			col = vec3(0.04, 0.05, 0.07);
		} else if (p2 >= 1.5) {
			// Mode 2: fallen, flung, charred, melted, or squished casualty on the ground (xy in radii).
			float fade_out = 1.0 - smoothstep(0.72, 1.0, age);
			if (p3 > 4.5) {
				// Squished stain under a heavy crusher tread.
				float n = Noise(p * 3.8 + vec2(seed * 29.0, seed * 13.0));
				float r = length(vec2(p.x * 0.95, p.y * 1.18)) + (n - 0.5) * 0.24;
				float stain = 1.0 - smoothstep(0.32, 0.84, r);
				float core = 1.0 - smoothstep(0.10, 0.42, r);
				col = mix(vec3(0.18, 0.05, 0.05), vec3(0.32, 0.07, 0.06), core);
				a = stain * 0.78 * fade_out;
			} else if (p3 > 3.5) {
				// Tiberium / chemical melt puddle.
				float n = Noise(p * 4.2 + vec2(seed * 19.0, seed * 37.0));
				float r = length(p) + (n - 0.5) * 0.28;
				float pool = 1.0 - smoothstep(0.28, 0.86, r);
				float glow = 0.5 + 0.5 * sin(t * 2.5 + seed * 17.0);
				col = mix(vec3(0.14, 0.34, 0.12), vec3(0.36, 0.72, 0.22), pool * (0.45 + 0.35 * glow));
				a = pool * 0.74 * fade_out;
			} else {
				// Prone collapsed, flung, or charred body silhouette oriented along local +Y.
				float charred = step(1.5, p3) * (1.0 - step(2.5, p3));
				float d_leg1 = Crowd_Seg_Dist(p, vec2(-0.11, -0.62), vec2(-0.07, -0.10)) - 0.095;
				float d_leg2 = Crowd_Seg_Dist(p, vec2(0.13, -0.58), vec2(0.07, -0.10)) - 0.095;
				float d_legs = min(d_leg1, d_leg2);
				float d_torso = Crowd_Seg_Dist(p, vec2(0.0, -0.12), vec2(0.02, 0.34)) - 0.19;
				float d_arm1 = Crowd_Seg_Dist(p, vec2(-0.16, 0.22), vec2(-0.38, 0.06)) - 0.07;
				float d_arm2 = Crowd_Seg_Dist(p, vec2(0.16, 0.20), vec2(0.34, 0.38)) - 0.07;
				float d_body = min(d_torso, min(d_arm1, d_arm2));
				float d_head = length(p - vec2(0.03, 0.54)) - 0.13;

				float m_legs = 1.0 - smoothstep(-aa, aa, d_legs);
				float m_body = 1.0 - smoothstep(-aa, aa, d_body);
				float m_head = 1.0 - smoothstep(-aa, aa, d_head);
				float m_all = max(m_legs, max(m_body, m_head));

				vec3 leg_col = mix(col * 0.42, vec3(0.09, 0.09, 0.10), 0.55);
				vec3 head_col = vec3(0.66, 0.54, 0.45);
				vec3 body_col = col * (0.85 + 0.25 * clamp(p.x + 0.5, 0.0, 1.0));
				vec3 fig_col = leg_col;
				fig_col = mix(fig_col, body_col, m_body);
				fig_col = mix(fig_col, head_col, m_head);

				if (charred > 0.5) {
					float ember = smoothstep(0.45, 0.92, Noise(p * 7.0 + vec2(seed * 13.0, t * 2.2))) * (1.0 - smoothstep(0.0, 0.45, age));
					fig_col = mix(vec3(0.11, 0.10, 0.10), vec3(0.95, 0.38, 0.08), ember * 0.75);
				}

				// Faint impact/blood halo beneath collapsed or flung body.
				float r_halo = length(vec2(p.x * 1.1, p.y * 0.95));
				float halo = (1.0 - smoothstep(0.25, 0.85, r_halo)) * (charred > 0.5 ? 0.35 : 0.28);
				vec3 halo_col = (charred > 0.5) ? vec3(0.08, 0.07, 0.07) : vec3(0.24, 0.06, 0.06);
				col = mix(halo_col, fig_col, clamp(m_all, 0.0, 1.0));
				a = clamp(max(m_all * 0.95, halo), 0.0, 1.0) * fade_out;
			}
		} else {
			// Mode 0: upright walking, sprinting, cowering, burning, electrocuted, or melting pedestrian (x -1..1, y 0..1).
			float facing = (p4 >= 0.0) ? 1.0 : -1.0;
			float has_umb = step(0.15, abs(p4));
			float is_sprint = step(0.5, p3) * (1.0 - step(1.5, p3));
			float is_cower = step(1.5, p3) * (1.0 - step(2.5, p3));
			float is_burn = step(2.5, p3) * (1.0 - step(3.5, p3));
			float is_zap = step(3.5, p3) * (1.0 - step(4.5, p3));
			float is_melt = step(4.5, p3);

			// Slight forward lean when sprinting or cowering; melt slumps vertically with age.
			float lean_amt = (is_sprint * 0.16 + is_cower * 0.12 + is_burn * 0.10) * facing;
			float y_scale = mix(1.0, 0.74, is_cower);
			if (is_melt > 0.5) {
				y_scale = mix(1.0, 0.25, clamp(age, 0.0, 1.0));
			}
			vec2 q = vec2(p.x - lean_amt * max(p.y - 0.15, 0.0), p.y / max(y_scale, 0.20));
			float stride = p1 * (1.0 - is_cower * 0.85) * (1.0 - is_zap * 0.90);

			// Legs (dark slacks / trousers).
			vec2 hip_l = vec2(-0.08, 0.36);
			vec2 hip_r = vec2(0.08, 0.36);
			vec2 foot_l = vec2(-0.08 - stride * 0.20, 0.04 + max(0.0, stride) * 0.06);
			vec2 foot_r = vec2(0.08 + stride * 0.20, 0.04 + max(0.0, -stride) * 0.06);
			float d_legs = min(Crowd_Seg_Dist(q, hip_l, foot_l), Crowd_Seg_Dist(q, hip_r, foot_r)) - 0.095;

			// Torso / jacket capsule.
			float d_torso = Crowd_Seg_Dist(q, vec2(0.0, 0.36), vec2(0.0, 0.64)) - 0.21;

			// Arms: swing opposite stride, raised near head when cowering or burning.
			float arm_raise = clamp(is_cower + is_burn, 0.0, 1.0);
			float burn_wave = is_burn * sin(t * 20.0 + seed * 31.0) * 0.14;
			vec2 hand_l = mix(vec2(-0.24 + stride * 0.12, 0.34), vec2(-0.20, 0.74 + burn_wave), arm_raise);
			vec2 hand_r = mix(vec2(0.24 - stride * 0.12, 0.34), vec2(0.20, 0.74 - burn_wave), arm_raise);
			float d_arms = min(Crowd_Seg_Dist(q, vec2(-0.18, 0.60), hand_l), Crowd_Seg_Dist(q, vec2(0.18, 0.60), hand_r)) - 0.072;

			// Head and dark hair cap.
			vec2 head_c = vec2(0.02 * facing, 0.75);
			float d_head = length(q - head_c) - 0.125;

			float m_legs = 1.0 - smoothstep(-aa, aa, d_legs);
			float m_arms = 1.0 - smoothstep(-aa, aa, d_arms);
			float m_torso = 1.0 - smoothstep(-aa, aa, d_torso);
			float m_head = 1.0 - smoothstep(-aa, aa, d_head);

			// Directional isometric shading across the coat (upper-left sun highlight, subtle shadow hem).
			float sun_sh = clamp(0.84 - q.x * 0.45 + (q.y - 0.45) * 0.32, 0.58, 1.18);
			vec3 leg_col = mix(col * 0.38, vec3(0.09, 0.10, 0.13), 0.58) * sun_sh;
			vec3 coat_col = col * sun_sh;
			// Small light collar/shirt V near neck for urban commuter readability.
			float collar = smoothstep(0.55, 0.64, q.y) * (1.0 - smoothstep(0.02, 0.12, abs(q.x)));
			coat_col = mix(coat_col, vec3(0.86, 0.87, 0.89), collar * 0.48);

			vec3 skin_col = vec3(0.76, 0.63, 0.53) * sun_sh;
			float hair_mask = smoothstep(head_c.y - 0.01, head_c.y + 0.05, q.y);
			vec3 hair_col = mix(vec3(0.10, 0.09, 0.09), vec3(0.20, 0.15, 0.12), fract(seed * 7.13));
			vec3 head_col = mix(skin_col, hair_col, hair_mask * 0.90);

			vec3 fig_col = leg_col;
			float fig_a = m_legs;
			fig_col = mix(fig_col, coat_col * 0.92, m_arms);
			fig_a = max(fig_a, m_arms);
			fig_col = mix(fig_col, coat_col, m_torso);
			fig_a = max(fig_a, m_torso);
			fig_col = mix(fig_col, head_col, m_head);
			fig_a = max(fig_a, m_head);

			// Rain umbrella canopy drawn cleanly over head and shoulders when raining (not while burning/zapped/melting).
			float show_umb = has_umb * (1.0 - is_burn) * (1.0 - is_zap) * (1.0 - is_melt);
			if (show_umb > 0.5) {
				vec2 uq = vec2(p.x - facing * 0.06, p.y - 0.83);
				float dome_w = 0.62;
				float dome_h = 0.15;
				float ux = uq.x / dome_w;
				float top_y = dome_h * sqrt(max(1.0 - ux * ux, 0.0));
				float bot_y = -0.025 + 0.025 * ux * ux;
				float inside_x = 1.0 - smoothstep(dome_w - aa, dome_w + aa, abs(uq.x));
				float inside_y = smoothstep(bot_y - aa, bot_y + aa, uq.y) * (1.0 - smoothstep(top_y - aa, top_y + aa, uq.y));
				float m_umb = inside_x * inside_y;

				// Deterministic umbrella hue from seed (clear Tokyo vinyl, navy, charcoal, crimson, forest).
				float uh = fract(seed * 13.73);
				vec3 ucol = (uh < 0.36) ? vec3(0.76, 0.80, 0.85)
					: ((uh < 0.60) ? vec3(0.18, 0.23, 0.34)
					: ((uh < 0.78) ? vec3(0.24, 0.25, 0.28)
					: ((uh < 0.90) ? vec3(0.52, 0.20, 0.20) : vec3(0.23, 0.32, 0.25))));
				float u_is_clear = step(uh, 0.36);
				float u_spec = smoothstep(0.03, 0.13, uq.y) * (1.0 - smoothstep(0.0, 0.42, abs(uq.x + 0.14)));
				ucol = ucol * (0.80 + 0.30 * clamp(uq.y / dome_h, 0.0, 1.0)) + vec3(0.22, 0.24, 0.26) * u_spec;
				float u_opacity = mix(0.95, 0.72, u_is_clear);
				fig_col = mix(fig_col, ucol, m_umb * u_opacity);
				fig_a = max(fig_a, m_umb * u_opacity);
			}

			// Special death overlays (burn flames, electric zap flash, Tiberium melt tint).
			if (is_burn > 0.5) {
				float fl_n = Fbm(vec2(q.x * 5.0 + seed * 19.0, q.y * 5.0 - t * 9.0));
				float fl_env = (1.0 - smoothstep(0.18, 0.52, abs(q.x))) * smoothstep(0.28, 0.65, q.y) * (1.0 - smoothstep(0.78, 1.02, q.y));
				float flame = smoothstep(0.32, 0.78, fl_n + fl_env * 0.55) * fl_env;
				vec3 fcol = mix(vec3(0.95, 0.32, 0.06), vec3(1.0, 0.88, 0.38), clamp(flame * 1.4, 0.0, 1.0));
				fig_col = mix(fig_col * 0.45, fcol, clamp(flame * 1.15, 0.0, 1.0));
				fig_a = max(fig_a, flame * 0.92);
			} else if (is_zap > 0.5) {
				float flash = 0.5 + 0.5 * sin(t * 42.0 + seed * 19.0);
				float skel = smoothstep(0.25, 0.85, flash);
				fig_col = mix(vec3(0.16, 0.36, 0.62), vec3(0.82, 0.96, 1.0), skel);
				fig_a *= 0.85 + 0.15 * skel;
			} else if (is_melt > 0.5) {
				fig_col = mix(fig_col, vec3(0.32, 0.72, 0.22), clamp(0.45 + 0.50 * age, 0.0, 1.0));
			}

			col = fig_col;
			a = clamp(fig_a, 0.0, 1.0);
		}
	} else if (kind > 41.5) {
		// C&C 3-inspired Liquid Tiberium ("Ichor-LQ") missile blast demo shapes (shaderfx.cpp Draw_LiqTib_Detonations, GPU_CFX_LIQTIB = 41).
		float p4 = v_texcoord2.w;
		vec2 sd = vec2(seed * 59.0, seed * 131.0);

		if (p2 < 0.5) {
			// Submode 0: 3D boiling pressurized Liquid-Ichor & dark obsidian-crystal crust dome (LIGHT list, premultiplied ALPHA).
			float r = length(p);
			if (r >= 1.04) {
				discard;
			}
			float fade = 1.0;
			if (u_cfxMode.x > 0.5 && v_texcoord2.x > 0.0) {
				vec2 uv = (Grid_Px(gl_FragCoord.xy) - u_cfxDepth.xy) * u_cfxDepth.zw;
				if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
					fade = smoothstep(-6.5, 6.5, (texture2DLod(s_cfxDepth, uv, 0.0).r - v_texcoord2.x) * 65535.0);
				}
			}
			if (fade <= 0.002) {
				discard;
			}

			float cool = clamp(p1, 0.0, 1.0);
			float flash_k = clamp(p3, 0.35, 1.2);
			float surge = clamp(p4, 0.0, 1.0);
			float rc = min(r, 1.0);
			float zn = sqrt(max(1.0 - rc * rc, 0.0));
			vec2 sp = p / (0.38 + 0.62 * zn);
			float ang = atan2(p.y, p.x);

			float lobe_n = Fbm(vec2(ang * 5.5 + sd.x, t * 1.6 + sd.y)) - 0.5;
			float lobe_hi = Noise(vec2(ang * 15.0 - sd.y, t * 3.0 + sd.x)) - 0.5;
			float rw = r + (lobe_n * 0.110 + lobe_hi * 0.045) * (0.42 + 0.58 * cool);
			float outer_cut = 1.0 - smoothstep(0.75, 1.02, rw);
			if (outer_cut <= 0.002) {
				discard;
			}

			float detail = clamp(p0 / 92.0, 0.9, 2.2);
			vec2 bq = sp * (2.40 * detail) + sd - vec2(0.0, t * 1.35);
			vec2 warp = vec2(
				Fbm(bq * 0.95 + vec2(t * 0.85, -t * 1.05)) - 0.5,
				Fbm(bq * 0.95 + vec2(-t * 0.95, t * 0.80) + vec2(4.7, 8.1)) - 0.5
			) * 0.90;
			float boil = Fbm(bq * 1.40 + warp);
			// Sharp crystalline facet seams & translucent refractive Liquid-Ichor bubble (LIGHT, SCREEN — zero dark soot plates!).
			float cr_a = 1.0 - abs(2.0 * Noise(bq * 2.35 + warp * 1.50) - 1.0);
			float cr_b = 1.0 - abs(2.0 * Noise(bq.yx * 3.90 - warp * 1.65 + vec2(t * 1.1, -t * 1.4)) - 1.0);
			float fissures = pow(clamp(cr_a, 0.0, 1.0), 4.0) * 0.95 + pow(clamp(cr_a * cr_b, 0.0, 1.0), 3.0) * 1.10;
			float fresnel_b = pow(clamp(1.0 - zn, 0.0, 1.0), 1.85);

			float lum_b = (fissures * 0.95 + fresnel_b * 0.52 + boil * 0.24 + surge * flash_k * 0.45) * (1.0 - 0.32 * cool) * outer_cut * v_color0.a * fade;
			if (lum_b <= 0.003) {
				discard;
			}

			vec3 c_viridian = vec3(0.02, 0.56, 0.20);
			vec3 c_emerald = vec3(0.10, 0.98, 0.32);
			vec3 c_lime = vec3(0.58, 1.00, 0.44);
			vec3 c_mint_white = vec3(0.92, 1.00, 0.94);

			vec3 ic_col = mix(c_viridian, c_emerald, smoothstep(0.12, 0.46, lum_b));
			ic_col = mix(ic_col, c_lime, smoothstep(0.44, 0.80, lum_b));
			ic_col = mix(ic_col, c_mint_white, smoothstep(0.78, 1.18, lum_b) * mix(0.62, 1.0, flash_k));

			vec3 out_rgb = min(ic_col * lum_b, vec3(1.0, 1.0, 1.0));
			float out_a = clamp(lum_b, 0.0, 0.95);
			gl_FragColor = vec4(out_rgb, max(out_a, max(max(out_rgb.r, out_rgb.g), out_rgb.b) * 0.65));
			return;
		} else if (p2 < 1.5) {
			// Submode 1: Full-AOE (11-cell) C&C 3 neon-emerald exothermic shock dome & crystalline catalyst fracture wave (LIGHT, SCREEN).
			float r = length(p);
			if (r >= 1.04) {
				discard;
			}
			float fade = 1.0;
			if (u_cfxMode.x > 0.5 && v_texcoord2.x > 0.0) {
				vec2 uv = (Grid_Px(gl_FragCoord.xy) - u_cfxDepth.xy) * u_cfxDepth.zw;
				if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
					fade = smoothstep(-6.0, 6.0, (texture2DLod(s_cfxDepth, uv, 0.0).r - v_texcoord2.x) * 65535.0);
				}
			}
			if (fade <= 0.002) {
				discard;
			}

			float u = clamp(age, 0.0, 1.0);
			float cat_r = p1;
			float flash_k = clamp(p3, 0.35, 1.2);
			float lock_k = clamp(p4, 0.0, 1.0);
			float ang = atan2(p.y, p.x);

			float rc = min(r, 1.0);
			float zn = sqrt(max(1.0 - rc * rc, 0.0));
			vec2 sp = p / (0.40 + 0.60 * zn);

			float rim_jit = (Noise(vec2(ang * 11.0 + sd.x, t * 3.8 + sd.y)) - 0.5) * 0.024
				+ (Noise(vec2(ang * 25.0 - sd.y, t * 5.6 + sd.x)) - 0.5) * 0.013;
			float rw = r + rim_jit;
			float outer_cut = 1.0 - smoothstep(0.992, 1.032, rw);
			if (outer_cut <= 0.002) {
				discard;
			}

			// 1. Razor-sharp C&C 3 emerald exothermic shock crest right at r = 0.984..1.000 (100% of the 11-cell AOE!).
			float shock_crest = exp(-pow((rw - 0.983) / (0.023 - 0.005 * lock_k), 2.0));
			float shock_sheath = exp(-pow((rw - 0.935) / 0.082, 2.0));
			float fresnel = pow(clamp(1.0 - zn, 0.0, 1.0), 2.05) * smoothstep(0.30, 0.94, rw);

			// 2. Angular crystalline resonance fracture filaments racing across the 3D emerald dome!
			float detail = clamp(p0 / 130.0, 0.9, 2.5);
			vec2 cq = sp * (2.15 * detail) + sd;
			float cr1 = 1.0 - abs(2.0 * Noise(cq * 2.3 + vec2(t * 1.4, -t * 1.8)) - 1.0);
			float cr2 = 1.0 - abs(2.0 * Noise(cq.yx * 3.8 + vec2(-t * 2.1, t * 1.5)) - 1.0);
			float crystal_veins = (pow(clamp(cr1, 0.0, 1.0), 6.2) * 0.72 + pow(clamp(cr1 * cr2, 0.0, 1.0), 4.0) * 0.95)
				* (0.38 + 0.62 * fresnel) * (1.0 - 0.28 * u);

			// 3. Secondary concentric inner catalyst chain-reaction ripple (p1).
			float cat_wave = (cat_r > 0.03 && cat_r < 1.02)
				? exp(-pow((rw - cat_r) / 0.046, 2.0)) * (0.42 + 0.78 * pow(clamp(cr1, 0.0, 1.0), 2.4))
				: 0.0;

			float bm1 = clamp((p2 - 1.0) * 2.2222, 0.0, 1.0);
			vec3 c_deep_jade = mix(vec3(0.02, 0.56, 0.22), vec3(0.03, 0.30, 0.90), bm1);
			vec3 c_neon_emerald = mix(vec3(0.10, 0.98, 0.32), vec3(0.12, 0.78, 1.00), bm1);
			vec3 c_lime_cyan = mix(vec3(0.54, 1.00, 0.52), vec3(0.54, 0.95, 1.00), bm1);
			vec3 c_white_mint = mix(vec3(0.90, 1.00, 0.94), vec3(0.92, 0.99, 1.00), bm1);

			float tot_i = (shock_crest * (0.98 + 0.36 * lock_k) + shock_sheath * 0.36 + fresnel * 0.26 + crystal_veins + cat_wave * 0.75)
				* outer_cut * v_color0.a * fade;
			if (tot_i <= 0.003) {
				discard;
			}

			vec3 sc = mix(c_deep_jade, c_neon_emerald, clamp(shock_sheath * 0.8 + fresnel * 0.6 + cat_wave * 0.7, 0.0, 1.0));
			sc = mix(sc, c_lime_cyan, clamp(crystal_veins * 0.85 + shock_crest * 0.65 + cat_wave * 0.45, 0.0, 1.0));
			sc = mix(sc, c_white_mint, clamp((shock_crest * 0.82 + crystal_veins * 0.55) * flash_k, 0.0, 1.0));

			vec3 out_rgb = min(sc * tot_i, vec3(1.0, 1.0, 1.0));
			float out_a = clamp(tot_i, 0.0, 0.96);
			gl_FragColor = vec4(out_rgb, max(out_a, max(max(out_rgb.r, out_rgb.g), out_rgb.b) * 0.65));
			return;
		} else if (p2 < 2.5) {
			// Submode 2: Bubbling Liquid-Ichor Ground Zero cauldron & radial emerald crystal-vein fracture apron (GROUND, ALPHA).
			float r = length(p);
			if (r >= 1.0) {
				discard;
			}
			float ang = atan2(p.y, p.x);
			float ichor_k = clamp(p1, 0.0, 1.0);
			vec2 sun_d = normalize(vec2(p3, p4) + vec2(0.0001, 0.0001));

			float rays = Fbm(vec2(ang * 10.0 + sd.x, r * 4.0 - 0.5));
			float fine_rays = Noise(vec2(ang * 26.0 - sd.y, r * 7.0));
			float apron_edge = 0.74 + 0.21 * rays + 0.06 * fine_rays;
			float apron = 1.0 - smoothstep(apron_edge - 0.25, apron_edge, r);
			if (apron <= 0.003) {
				discard;
			}

			float bowl = 1.0 - smoothstep(0.0, 0.34, r);
			float rim_ring = exp(-pow((r - 0.30 + (rays - 0.5) * 0.04) / 0.052, 2.0));
			vec2 rdir = p / max(r, 0.001);
			float sun_dot = dot(rdir, sun_d);
			float relief = clamp(0.5 - 0.36 * sun_dot * smoothstep(0.04, 0.28, r) * bowl + 0.32 * sun_dot * rim_ring, 0.16, 1.15);

			// Bubbling Liquid-Ichor cauldron at Ground Zero + radial crystalline emerald veins (vitreous jade glass, zero grey nuclear ash!).
			vec2 cq = p * 10.5 + sd;
			float f1 = 1.0 - abs(2.0 * Noise(cq + vec2(rays * 0.85, -t * 0.25)) - 1.0);
			float f2 = 1.0 - abs(2.0 * Noise(cq.yx * 2.35 + vec2(3.9, t * 0.30)) - 1.0);
			float veins = pow(clamp(f1, 0.0, 1.0), 5.2) * 0.95 + pow(clamp(f1 * f2, 0.0, 1.0), 3.4) * 1.15;
			float bubble_rip = 0.65 + 0.35 * sin(r * 42.0 - t * 4.2 + f1 * 3.5);
			float ichor_pool = exp(-r * r / 0.032) * (0.52 + 0.48 * f1 * bubble_rip);
			float lum = ichor_k * (ichor_pool * 1.05 + veins * smoothstep(0.76, 0.06, r));

			float bm2 = clamp((p2 - 2.0) * 2.2222, 0.0, 1.0);
			vec3 c_vitreous_jade = mix(vec3(0.015, 0.11, 0.048), vec3(0.018, 0.075, 0.18), bm2) * (0.70 + 0.40 * relief);
			vec3 c_ichor_deep = mix(vec3(0.03, 0.58, 0.20), vec3(0.04, 0.34, 0.92), bm2);
			vec3 c_ichor_neon = mix(vec3(0.14, 1.00, 0.34), vec3(0.14, 0.80, 1.00), bm2);
			vec3 c_ichor_white = mix(vec3(0.84, 1.00, 0.88), vec3(0.88, 0.98, 1.00), bm2);
			vec3 glow_c = mix(c_ichor_deep, c_ichor_neon, smoothstep(0.12, 0.54, lum));
			glow_c = mix(glow_c, c_ichor_white, smoothstep(0.54, 0.98, lum));

			float glass_a = clamp(apron * (0.42 * bowl + 0.36 * veins * smoothstep(0.78, 0.08, r)) * v_color0.a, 0.0, 0.58);
			float glow_a = clamp(lum * 1.24 * v_color0.a, 0.0, 0.96);
			if (glass_a <= 0.003 && glow_a <= 0.003) {
				discard;
			}
			float out_a = max(glass_a, glow_a * 0.72);
			gl_FragColor = vec4(min(c_vitreous_jade * glass_a + glow_c * glow_a, vec3(1.0, 1.0, 1.0)), out_a);
			return;
		} else {
			// Submode 3: Smoke-Free 30-degree 3D Volumetric Raymarched C&C 3 Liquid-Tiberium Crystal Spire Cluster,
			// Pressurized Liquid-Ichor Splash Crown, Sarajevo Triple-Helix Ion-Plasma Sky-Beacon & Horizontal Energy Shock-Halos!
			float sx = p.x;
			float sy_quad = p.y;
			float r_bound = 0.95;
			if (abs(sx) >= r_bound || sy_quad <= 0.005 || sy_quad >= 0.995) {
				discard;
			}

			float is_tac = step(3.5, p2);
			float bm3 = clamp((p2 - (3.0 + is_tac)) * 2.2222, 0.0, 1.0);
			float prog = clamp(age, 0.0, 1.0);
			float plume_hw_px = max(p0, 24.0);
			float aspect_y = clamp(p4, 0.9, 4.5);
			float lum_k = clamp(p1, 0.0, 1.0);
			vec3 sd3 = vec3(seed * 41.0, seed * 83.0, seed * 137.0);

			// Tactical Harvester/Silo ruptures (p2 >= 3.5) produce a compact transient 3D crystal & liquid-vat blowout flare
			// that shatters/dissolves cleanly over ~2.5s rather than leaving a giant superweapon spire.
			float tac_cryst = sin(clamp(prog / 0.92, 0.0, 1.0) * 3.14159265) * 0.72;
			float crystal_grow = mix(smoothstep(0.0, 0.16, prog), tac_cryst, is_tac);
			float demo_splash = sin(clamp(prog / 0.65, 0.0, 1.0) * 3.14159265) * (1.0 - smoothstep(0.45, 0.68, prog));
			float tac_splash = sin(clamp(prog / 0.86, 0.0, 1.0) * 3.14159265);
			float splash_env = mix(demo_splash, tac_splash, is_tac);
			float demo_top = mix(0.72, 1.66, 1.0 - pow(max(1.0 - clamp(prog / 0.30, 0.0, 1.0), 0.0), 2.4));
			float tac_top = mix(0.46, 0.98, 1.0 - pow(max(1.0 - clamp(prog / 0.32, 0.0, 1.0), 0.0), 2.1)) * (1.0 - 0.32 * smoothstep(0.55, 1.0, prog));
			float pillar_top = mix(demo_top, tac_top, is_tac);
			float y_max_3d = pillar_top + 0.10;

			vec3 sun_3d = normalize(vec3(p3, 0.56, 0.42));

			float sy_iso = (sy_quad - 0.17) * aspect_y;
			float z_span = sqrt(max(r_bound * r_bound - sx * sx, 0.0));
			float z_top_hit = 2.0 * (y_max_3d * 0.8660254 - sy_iso);
			float z_bot_hit = 2.0 * (0.004 * 0.8660254 - sy_iso);
			float z_near = min(z_span, z_top_hit);
			float z_far = max(-z_span, z_bot_hit);
			if (z_near <= z_far + 0.01) {
				discard;
			}

			// Above the upper energy shock-halo (Y > 1.02), only the narrow tapering Sarajevo sky-beacon exists (|sx| < 0.34).
			float y_lo = min((sy_iso + 0.5 * z_near) * 1.1547005, (sy_iso + 0.5 * z_far) * 1.1547005);
			if (abs(sx) > 0.36 && y_lo > 1.00) {
				discard;
			}

			float step_len = (2.0 * z_span) / 34.0;
			float ign = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
			float trans = 1.0;
			vec3 accum_rgb = vec3(0.0, 0.0, 0.0);
			float z_weighted = 0.0;
			float w_sum = 0.0;

			vec3 e_jade = mix(vec3(0.02, 0.56, 0.20), vec3(0.03, 0.30, 0.90), bm3);
			vec3 e_neon = mix(vec3(0.08, 1.00, 0.30), vec3(0.12, 0.78, 1.00), bm3);
			vec3 e_cyan_lime = mix(vec3(0.46, 1.00, 0.54), vec3(0.54, 0.95, 1.00), bm3);
			vec3 e_mint_white = mix(vec3(0.92, 1.00, 0.95), vec3(0.92, 0.99, 1.00), bm3);
			vec3 cryst_glass = mix(vec3(0.02, 0.24, 0.08), vec3(0.02, 0.14, 0.38), bm3);

			LOOP
			for (int st = 0; st < 34; ++st) {
				float z = z_span - (float(st) + 0.32 + 0.36 * ign) * step_len;
				if (z > z_near || z < z_far) {
					continue;
				}
				float y3 = (sy_iso + 0.50 * z) * 1.1547005;
				vec3 P = vec3(sx, y3, z);
				vec4 fld = LiqTib_Pillar_Field3D(P, prog, crystal_grow, splash_env, pillar_top, sd3);

				// A. Solid/refractive 3D Faceted Emerald Crystal Monoliths at Ground Zero (only crystals have physical occlusion!).
				float d_cr = fld.x;
				if (d_cr < 0.014) {
					float eps = 0.008;
					vec3 n_cr = normalize(vec3(
						LiqTib_Crystal_Cluster_Sdf3D(P + vec3(eps, 0.0, 0.0), crystal_grow, sd3) - d_cr,
						LiqTib_Crystal_Cluster_Sdf3D(P + vec3(0.0, eps, 0.0), crystal_grow, sd3) - d_cr,
						LiqTib_Crystal_Cluster_Sdf3D(P + vec3(0.0, 0.0, eps), crystal_grow, sd3) - d_cr
					) + vec3(0.0, 0.0001, 0.0));
					float ndl = clamp(dot(n_cr, sun_3d), 0.0, 1.0);
					vec3 h_vec = normalize(sun_3d + vec3(0.0, 0.50, 0.8660254));
					float spec = pow(clamp(dot(n_cr, h_vec), 0.0, 1.0), 14.0);
					float rim = pow(clamp(1.0 - abs(dot(n_cr, vec3(0.0, 0.50, 0.8660254))), 0.0, 1.0), 2.2);

					// Deep refractive crystal facet + subsurface glow + crisp ridge highlight!
					vec3 cryst_c = cryst_glass * v_color0.rgb * (0.45 + 0.85 * ndl)
						+ e_neon * (0.34 + 0.52 * lum_k + 0.45 * rim)
						+ e_mint_white * (spec * 1.15 + rim * 0.30);

					float cr_cov = smoothstep(0.014, -0.018, d_cr);
					float cr_a = 1.0 - exp(-cr_cov * step_len * 42.0);
					float cr_w = trans * cr_a;
					accum_rgb += cr_w * cryst_c;
					z_weighted += cr_w * z;
					w_sum += cr_w;
					trans *= (1.0 - cr_a * 0.88);
				}

				// B. Pure Translucent / Emissive Liquid-Ichor Splash Crown, Sarajevo Ion-Plasma Sky-Beacon & Shock-Halos (ZERO smoke!).
				float liq_e = fld.y;
				float bcn_e = fld.z;
				float hlo_e = fld.w;
				float tot_e = (liq_e * 1.15 + bcn_e + hlo_e) * (0.45 + 0.75 * lum_k);
				if (tot_e > 0.012) {
					vec3 pc = mix(e_jade, e_neon, smoothstep(0.05, 0.45, tot_e));
					pc = mix(pc, e_cyan_lime, smoothstep(0.42, 0.95, tot_e + liq_e * 0.35));
					pc = mix(pc, e_mint_white, smoothstep(0.90, 1.65, tot_e + hlo_e * 0.30));

					float emit_gain = tot_e * step_len * 3.10;
					accum_rgb += trans * pc * emit_gain;
					// Tiny translucent plasma veil (capped low so it NEVER looks like opaque smoke, only glowing energy!).
					float veil_a = min(0.018, emit_gain * 0.045);
					z_weighted += trans * emit_gain * z;
					w_sum += trans * emit_gain;
					trans *= (1.0 - veil_a);
				}

				if (trans < 0.04) {
					break;
				}
			}

			vec3 scaled_rgb = min(accum_rgb * v_color0.a, vec3(1.0, 1.0, 1.0));
			float phys_a = clamp((1.0 - trans) * v_color0.a, 0.0, 0.90);
			float peak_c = max(scaled_rgb.r, max(scaled_rgb.g, scaled_rgb.b));
			if (phys_a <= 0.003 && peak_c <= 0.004) {
				discard;
			}

			float z_hit = (w_sum > 0.001) ? (z_weighted / w_sum) : 0.0;
			float fade = 1.0;
			if (u_cfxMode.x > 0.5 && v_texcoord2.x > 0.0) {
				vec2 uv = (Grid_Px(gl_FragCoord.xy) - u_cfxDepth.xy) * u_cfxDepth.zw;
				if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
					float z_shift = (z_hit * plume_hw_px * 0.55) / 65535.0;
					float ray_clip_z = clamp(v_texcoord2.x - z_shift, 0.0, 1.0);
					fade = smoothstep(-9.0, 9.0, (texture2DLod(s_cfxDepth, uv, 0.0).r - ray_clip_z) * 65535.0);
				}
			}
			if (fade <= 0.003) {
				discard;
			}

			gl_FragColor = vec4(scaled_rgb * fade, phys_a * fade);
			return;
		}
	} else if (kind > 40.5) {
		// Multi-stage procedural nuclear detonation shapes (shaderfx.cpp Draw_Nuke_Detonations, GPU_CFX_NUKE = 40).
		float p4 = v_texcoord2.w;
		vec2 sd = vec2(seed * 53.0, seed * 127.0);

		if (p2 < 0.5) {
			// Submode 0: 3D boiling incandescent Ground Zero nuclear fireball hemisphere (LIGHT list, premultiplied ALPHA).
			float r = length(p);
			if (r >= 1.04) {
				discard;
			}
			float fade = 1.0;
			if (u_cfxMode.x > 0.5 && v_texcoord2.x > 0.0) {
				vec2 uv = (Grid_Px(gl_FragCoord.xy) - u_cfxDepth.xy) * u_cfxDepth.zw;
				if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
					fade = smoothstep(-6.5, 6.5, (texture2DLod(s_cfxDepth, uv, 0.0).r - v_texcoord2.x) * 65535.0);
				}
			}
			if (fade <= 0.002) {
				discard;
			}

			float cool = clamp(p1, 0.0, 1.0);
			float flash_k = clamp(p3, 0.35, 1.2);
			float dflash = clamp(p4, 0.0, 1.0);
			float rc = min(r, 1.0);
			float zn = sqrt(max(1.0 - rc * rc, 0.0));
			vec2 sp = p / (0.38 + 0.62 * zn);
			float ang = atan2(p.y, p.x);

			// Boiling Rayleigh-Taylor convective lobes perturbing the 3D hemisphere limb (soft billowing edge, never a hard oval).
			float lobe_n = Fbm(vec2(ang * 5.0 + sd.x, t * 1.5 + sd.y)) - 0.5;
			float lobe_hi = Noise(vec2(ang * 14.0 - sd.y, t * 2.8 + sd.x)) - 0.5;
			float rw = r + (lobe_n * 0.115 + lobe_hi * 0.042) * (0.45 + 0.55 * cool);
			float outer_cut = 1.0 - smoothstep(0.76, 1.02, rw);
			if (outer_cut <= 0.002) {
				discard;
			}

			float detail = clamp(p0 / 95.0, 0.9, 2.2);
			vec2 bq = sp * (2.25 * detail) + sd - vec2(0.0, t * 1.15);
			vec2 warp = vec2(
				Fbm(bq * 0.90 + vec2(t * 0.75, -t * 0.95)) - 0.5,
				Fbm(bq * 0.90 + vec2(-t * 0.85, t * 0.70) + vec2(4.1, 7.3)) - 0.5
			) * 0.95;
			float boil = Fbm(bq * 1.35 + warp);
			float cell_a = abs(2.0 * Noise(bq * 2.15 + warp * 1.45) - 1.0);
			float cell_b = abs(2.0 * Noise(bq.yx * 3.60 - warp * 1.60 + vec2(t * 0.9, -t * 1.3)) - 1.0);
			// Rounded bright convective cells separated by cooling dark slag/soot seams.
			float cell_dome = smoothstep(0.06, 0.68, cell_a) * (0.65 + 0.35 * smoothstep(0.05, 0.62, cell_b));
			float slag_seam = (1.0 - cell_dome) * smoothstep(0.14, 0.82, cool);

			float temp = (0.46 + 0.44 * zn + 0.34 * boil + 0.32 * cell_dome + 0.38 * dflash * flash_k)
				* (1.0 - 0.42 * cool) - 0.52 * slag_seam;

			vec3 c_slag = vec3(0.09, 0.06, 0.055);
			vec3 c_crimson = vec3(0.86, 0.16, 0.03);
			vec3 c_orange = vec3(1.00, 0.54, 0.10);
			vec3 c_gold = vec3(1.00, 0.86, 0.42);
			vec3 c_white = vec3(1.00, 0.99, 0.93);

			vec3 fb_col = mix(c_slag, c_crimson, smoothstep(0.08, 0.34, temp));
			fb_col = mix(fb_col, c_orange, smoothstep(0.32, 0.64, temp));
			fb_col = mix(fb_col, c_gold, smoothstep(0.62, 0.92, temp));
			fb_col = mix(fb_col, c_white, smoothstep(0.88, 1.24, temp) * mix(0.62, 1.0, flash_k));

			// Hot ionized plasma limb glow along the expanding fireball surface.
			float limb_fire = pow(clamp(1.0 - zn, 0.0, 1.0), 2.1) * (1.0 - 0.65 * cool) * 0.42;
			fb_col = min(fb_col + vec3(1.0, 0.62, 0.18) * limb_fire, vec3(1.0, 1.0, 1.0));

			float alpha = clamp(outer_cut * v_color0.a * fade * (0.96 - 0.18 * cool * (1.0 - zn)), 0.0, 0.97);
			if (alpha <= 0.003) {
				discard;
			}
			float emissive = 1.0 + 0.25 * clamp(temp - 0.75, 0.0, 0.6) * flash_k;
			vec3 out_rgb = min(fb_col * alpha * emissive, vec3(1.0, 1.0, 1.0));
			gl_FragColor = vec4(out_rgb, alpha);
			return;
		} else if (p2 < 1.5) {
			// Submode 1: Full-AOE (11-cell) supersonic Mach thermal shock dome & transonic Wilson vapor cloud (LIGHT list, SCREEN).
			float r = length(p);
			if (r >= 1.04) {
				discard;
			}
			float fade = 1.0;
			if (u_cfxMode.x > 0.5 && v_texcoord2.x > 0.0) {
				vec2 uv = (Grid_Px(gl_FragCoord.xy) - u_cfxDepth.xy) * u_cfxDepth.zw;
				if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
					fade = smoothstep(-6.0, 6.0, (texture2DLod(s_cfxDepth, uv, 0.0).r - v_texcoord2.x) * 65535.0);
				}
			}
			if (fade <= 0.002) {
				discard;
			}

			float u = clamp(age, 0.0, 1.0);
			float wilson_k = clamp(p1, 0.0, 1.0);
			float flash_k = clamp(p3, 0.35, 1.2);
			float lock_k = clamp(p4, 0.0, 1.0);
			float ang = atan2(p.y, p.x);

			float rc = min(r, 1.0);
			float zn = sqrt(max(1.0 - rc * rc, 0.0));
			vec2 sp = p / (0.40 + 0.60 * zn);

			float rim_turb = (Noise(vec2(ang * 10.0 + sd.x, t * 3.4 + sd.y)) - 0.5) * 0.024
				+ (Noise(vec2(ang * 23.0 - sd.y, t * 5.2 + sd.x)) - 0.5) * 0.012;
			float rw = r + rim_turb;
			float outer_cut = 1.0 - smoothstep(0.992, 1.032, rw);
			if (outer_cut <= 0.002) {
				discard;
			}

			// 1. Supersonic Mach compressed air-plasma shock crest right at r = 0.985..1.000 (exact 11-cell perimeter).
			float mach_crest = exp(-pow((rw - 0.982) / (0.024 - 0.005 * lock_k), 2.0));
			float mach_sheath = exp(-pow((rw - 0.935) / 0.082, 2.0));
			float mach_rays = 0.62 + 0.58 * Fbm(vec2(ang * 9.5 + sd.x, rw * 6.0 - t * 3.8));
			float fresnel = pow(clamp(1.0 - zn, 0.0, 1.0), 1.95) * smoothstep(0.32, 0.92, rw);

			// Secondary reflected thermal Mach wave sweeping behind the primary shock front.
			float refl_r = clamp(u * 1.32 - 0.14, 0.0, 1.02);
			float refl_wave = (refl_r > 0.05 && refl_r < 0.98)
				? exp(-pow((rw - refl_r) / 0.052, 2.0)) * 0.42 * mach_rays
				: 0.0;

			// 2. Fleeting white transonic Wilson condensation vapor cloud forming behind the hemispherical pressure drop.
			float vap_tex = Fbm(sp * 3.1 + sd - vec2(0.0, t * 0.9));
			float vap_shell = wilson_k
				* (0.26 + 0.74 * pow(clamp(1.0 - zn, 0.0, 1.0), 1.35))
				* smoothstep(0.34, 0.72, rw)
				* (1.0 - smoothstep(0.86, 0.965, rw))
				* smoothstep(0.24, 0.82, vap_tex);

			vec3 c_shock_hot = vec3(1.00, 0.95, 0.78);
			vec3 c_shock_mid = vec3(1.00, 0.52, 0.12);
			vec3 c_shock_deep = vec3(0.92, 0.24, 0.04);
			vec3 c_vapor = vec3(0.94, 0.96, 1.00);

			float shock_i = (mach_crest * (0.92 + 0.34 * lock_k) + mach_sheath * 0.38 + fresnel * 0.24 + refl_wave)
				* mach_rays * (1.0 - 0.22 * u);
			vec3 shock_c = mix(c_shock_deep, c_shock_mid, clamp(mach_sheath * 0.85 + fresnel * 0.55 + refl_wave, 0.0, 1.0));
			shock_c = mix(shock_c, c_shock_hot, clamp(mach_crest * (0.78 + 0.22 * lock_k) * flash_k, 0.0, 1.0));

			float vap_i = vap_shell * 0.78;
			float tot_i = (shock_i + vap_i) * outer_cut * v_color0.a * fade;
			if (tot_i <= 0.003) {
				discard;
			}
			vec3 out_rgb = min((shock_c * shock_i + c_vapor * vap_i) * outer_cut * v_color0.a * fade, vec3(1.0, 1.0, 1.0));
			float out_a = clamp(tot_i, 0.0, 0.95);
			gl_FragColor = vec4(out_rgb, max(out_a, max(max(out_rgb.r, out_rgb.g), out_rgb.b) * 0.65));
			return;
		} else if (p2 < 2.5) {
			// Submode 2: Ground Zero molten trinitite crater & radial blast scorch apron (GROUND list, ALPHA).
			float r = length(p);
			if (r >= 1.0) {
				discard;
			}
			float ang = atan2(p.y, p.x);
			float molten_k = clamp(p1, 0.0, 1.0);
			vec2 sun_d = normalize(vec2(p3, p4) + vec2(0.0001, 0.0001));

			// Radial blast ejecta rays & ragged ash apron so there is never a hard geometric circle edge.
			float rays = Fbm(vec2(ang * 9.0 + sd.x, r * 3.8 - 0.5));
			float fine_rays = Noise(vec2(ang * 24.0 - sd.y, r * 6.5));
			float apron_edge = 0.74 + 0.22 * rays + 0.06 * fine_rays;
			float apron = 1.0 - smoothstep(apron_edge - 0.26, apron_edge, r);
			if (apron <= 0.003) {
				discard;
			}

			// Inner Ground Zero crater bowl (r < 0.34) with raised ejecta lip shaded by sun direction.
			float bowl = 1.0 - smoothstep(0.0, 0.34, r);
			float rim_ring = exp(-pow((r - 0.31 + (rays - 0.5) * 0.04) / 0.055, 2.0));
			vec2 rdir = p / max(r, 0.001);
			float sun_dot = dot(rdir, sun_d);
			// Inner wall facing away from sun is lit (-sun_dot); raised outer lip facing toward sun is lit (+sun_dot).
			float relief = clamp(0.5 - 0.38 * sun_dot * smoothstep(0.04, 0.28, r) * bowl + 0.32 * sun_dot * rim_ring, 0.15, 1.15);

			// Molten magma / glowing trinitite fracture network cooling at Ground Zero.
			vec2 cq = p * 9.5 + sd;
			float f1 = 1.0 - abs(2.0 * Noise(cq + vec2(rays * 0.8, -rays * 0.6)) - 1.0);
			float f2 = 1.0 - abs(2.0 * Noise(cq.yx * 2.15 + vec2(3.7, 1.9)) - 1.0);
			float cracks = pow(clamp(f1, 0.0, 1.0), 4.5) * 0.85 + pow(clamp(f1 * f2, 0.0, 1.0), 3.2) * 0.95;
			float magma_pool = exp(-r * r / 0.022) * (0.45 + 0.55 * f1);
			float heat = molten_k * (magma_pool * 0.92 + cracks * smoothstep(0.42, 0.08, r));

			vec3 c_soot = vec3(0.042, 0.038, 0.036);
			vec3 c_ash = vec3(0.16, 0.14, 0.13) * relief;
			vec3 scorch_c = mix(c_soot, c_ash, clamp(rim_ring * 0.65 + (1.0 - bowl) * rays * 0.48, 0.0, 1.0));

			vec3 c_magma_red = vec3(0.88, 0.16, 0.02);
			vec3 c_magma_gold = vec3(1.00, 0.68, 0.18);
			vec3 c_magma_white = vec3(1.00, 0.95, 0.72);
			vec3 glow_c = mix(c_magma_red, c_magma_gold, smoothstep(0.18, 0.62, heat));
			glow_c = mix(glow_c, c_magma_white, smoothstep(0.58, 0.98, heat));

			float scorch_a = clamp(apron * (0.46 + 0.48 * (1.0 - r * 0.75)) * v_color0.a, 0.0, 0.92);
			float glow_a = clamp(heat * 1.15 * v_color0.a, 0.0, 0.95);
			float out_a = max(scorch_a, glow_a * 0.75);
			vec3 out_rgb = min(scorch_c * scorch_a + glow_c * glow_a, vec3(1.0, 1.0, 1.0));
			gl_FragColor = vec4(out_rgb, out_a);
			return;
		} else {
			// Submode 3: True 30-degree isometric 3D volumetric raymarched Mushroom Cloud (LIGHT list, premultiplied ALPHA).
			// Uses isotropic pixel-true 3D coordinates (1.0 unit == plume_hw px in X, Y, and Z) so the overhanging 3D
			// toroidal cap, hollow underside cavity, tall cylindrical stem, and 2:1 elliptical Wilson collar have exact 3D proportions.
			float sx = p.x;
			float sy_quad = p.y;
			float r_bound = 0.95;
			if (abs(sx) >= r_bound || sy_quad <= 0.005 || sy_quad >= 0.995) {
				discard;
			}

			float prog = clamp(age, 0.0, 1.0);
			float plume_hw_px = max(p0, 40.0);
			float aspect_y = clamp(p4, 1.0, 4.0);
			// Buoyant rapid ascent so the tall 3D cylindrical stem & 2:1 3D collar ring stand clearly exposed beneath the cap!
			float rise_curve = 1.0 - pow(max(1.0 - clamp(prog / 0.52, 0.0, 1.0), 0.0), 2.1);
			float cap_y = mix(0.32, 0.94, rise_curve);
			float y_max_3d = cap_y + 0.50;
			float fire_k = clamp(p1, 0.0, 1.0);
			vec3 sd3 = vec3(seed * 37.0, seed * 73.0, seed * 119.0);

			// 3D sun vector in (X_right, Y_up, Z_toward_viewer).
			vec3 sun_3d = normalize(vec3(p3, 0.52, 0.38));

			// Ground Zero (0, 0, 0) sits at sy_quad = 0.18; convert vertical screen offset into isotropic plume_hw units!
			float sy_iso = (sy_quad - 0.18) * aspect_y;
			float z_span = sqrt(max(r_bound * r_bound - sx * sx, 0.0));
			float z_top_hit = 2.0 * (y_max_3d * 0.8660254 - sy_iso);
			float z_bot_hit = 2.0 * (0.008 * 0.8660254 - sy_iso);
			float z_near = min(z_span, z_top_hit);
			float z_far = max(-z_span, z_bot_hit);
			if (z_near <= z_far + 0.01) {
				discard;
			}

			// Fast skip outside the narrow central stem corridor (between ground dust torus and overhanging 3D cap).
			float y_at_near = (sy_iso + 0.5 * z_near) * 1.1547005;
			float y_at_far = (sy_iso + 0.5 * z_far) * 1.1547005;
			float y_hi = max(y_at_near, y_at_far);
			float y_lo = min(y_at_near, y_at_far);
			if (abs(sx) > 0.56 && y_lo > 0.18 && y_hi < cap_y - 0.34) {
				discard;
			}

			// Step z across the sx-only cylinder slab [+z_span .. -z_span] (independent of sy_iso!) so steps never lock to horizontal Y-pancakes!
			float step_len = (2.0 * z_span) / 30.0;
			float ign = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
			float trans = 1.0;
			vec3 accum_rgb = vec3(0.0, 0.0, 0.0);
			float z_weighted = 0.0;
			float w_sum = 0.0;

			vec3 c_shadow = vec3(0.045, 0.042, 0.054);
			vec3 c_mid = vec3(0.22, 0.20, 0.195) * v_color0.rgb;
			vec3 c_sunlit = vec3(0.76, 0.70, 0.62) * v_color0.rgb;
			vec3 c_dust = vec3(0.50, 0.43, 0.34) * v_color0.rgb;
			vec3 c_collar = vec3(0.90, 0.91, 0.94) * v_color0.rgb;

			vec3 f_red = vec3(0.90, 0.14, 0.02);
			vec3 f_orange = vec3(1.00, 0.50, 0.08);
			vec3 f_gold = vec3(1.00, 0.86, 0.38);
			vec3 f_white = vec3(1.00, 0.98, 0.90);

			LOOP
			for (int st = 0; st < 30; ++st) {
				float z = z_span - (float(st) + 0.15 + 0.70 * ign) * step_len;
				if (z > z_near || z < z_far) {
					continue;
				}
				float y3 = (sy_iso + 0.50 * z) * 1.1547005;
				vec3 P = vec3(sx, y3, z);
				vec4 fld = Nuke_Mushroom_Field3D(P, prog, cap_y, t, sd3);
				float dens = fld.x;
				if (dens > 0.008) {
					float occ_sun = Nuke_Shadow_Dens3D(P + sun_3d * 0.15, prog, cap_y, sd3);
					float occ_up = Nuke_Shadow_Dens3D(P + vec3(0.0, 0.16, 0.0), prog, cap_y, sd3);
					float sun_lit = exp(-occ_sun * 4.2);
					float sky_lit = exp(-occ_up * 2.8);
					float light_lvl = clamp(sun_lit * 0.78 + sky_lit * 0.24, 0.0, 1.0);

					vec3 albedo = mix(c_shadow, c_mid, smoothstep(0.04, 0.44, light_lvl));
					albedo = mix(albedo, c_sunlit, smoothstep(0.44, 0.94, sun_lit) * (0.50 + 0.50 * sky_lit));
					// Warm molten-crater uplighting glowing onto the recessed 3D overhanging underside of the torus & stem neck!
					float under_bounce = (1.0 - sky_lit) * smoothstep(0.04, cap_y + 0.05, P.y) * (0.35 + 0.65 * fire_k);
					albedo += vec3(0.96, 0.36, 0.07) * under_bounce * 0.36;

					albedo = mix(albedo, c_dust * (0.32 + 0.74 * light_lvl), fld.w);
					albedo = mix(albedo, c_collar * (0.45 + 0.65 * light_lvl), fld.z);

					float f_val = fire_k * fld.y * 1.45;
					vec3 fire_c = mix(f_red, f_orange, smoothstep(0.05, 0.34, f_val));
					fire_c = mix(fire_c, f_gold, smoothstep(0.32, 0.68, f_val));
					fire_c = mix(fire_c, f_white, smoothstep(0.66, 1.10, f_val));
					vec3 emit = fire_c * clamp(f_val * 1.50, 0.0, 1.40);

					float step_a = 1.0 - exp(-dens * step_len * 18.5);
					float contrib = trans * step_a;
					accum_rgb += contrib * (albedo * (1.0 - clamp(f_val * 0.45, 0.0, 0.62)) + emit);
					z_weighted += contrib * z;
					w_sum += contrib;
					trans *= (1.0 - step_a);
					if (trans < 0.020) {
						break;
					}
				}
			}

			float cloud_a = clamp((1.0 - trans) * v_color0.a, 0.0, 0.97);
			if (cloud_a <= 0.004) {
				discard;
			}

			float z_hit = (w_sum > 0.001) ? (z_weighted / w_sum) : 0.0;
			float fade = 1.0;
			if (u_cfxMode.x > 0.5 && v_texcoord2.x > 0.0) {
				vec2 uv = (Grid_Px(gl_FragCoord.xy) - u_cfxDepth.xy) * u_cfxDepth.zw;
				if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
					float z_shift = (z_hit * plume_hw_px * 0.55) / 65535.0;
					float ray_clip_z = clamp(v_texcoord2.x - z_shift, 0.0, 1.0);
					fade = smoothstep(-9.0, 9.0, (texture2DLod(s_cfxDepth, uv, 0.0).r - ray_clip_z) * 65535.0);
				}
			}
			if (fade <= 0.003) {
				discard;
			}

			float out_a = cloud_a * fade;
			vec3 out_rgb = min(accum_rgb * v_color0.a * fade, vec3(1.0, 1.0, 1.0));
			gl_FragColor = vec4(out_rgb, out_a);
			return;
		}
	} else if (kind > 39.5) {
		// The EM pulse (shaderfx.cpp Draw_Emp_Picture).
		vec4 pulse;
		if (p2 < 0.5) {
			pulse = Emp_Flash(p, age, max(p0, 1.0), v_texcoord2.w, p1, seed);
		} else if (p2 < 1.5) {
			pulse = Emp_Disc(p, age, p0, v_texcoord2.w, p1, seed, p3);
		} else {
			pulse = Emp_Ring(p, age, p0, v_texcoord2.w, seed);
		}
		pulse *= v_color0.a;
		if (max(pulse.a, max(max(pulse.r, pulse.g), pulse.b)) <= 0.003) {
			discard;
		}
		gl_FragColor = pulse;
		return;
	} else if (kind > 38.5) {
		// Ambient and reactive bird silhouettes (gpubirds.cpp, birdmath.h).
		float span = max(p0, 2.0);
		vec2 q = p / span;
		bool is_shadow = (p1 < -50.0);
		float p4 = v_texcoord2.w;
		float flap = clamp(is_shadow ? p4 : p1, -1.0, 1.0);
		float bank = clamp(p3, -1.0, 1.0);
		float sp = p2;

		float side = (q.x >= 0.0) ? 1.0 : -1.0;
		float bank_s = clamp(1.0 - side * bank * 0.28, 0.55, 1.25);
		float flap_s = 1.0 - 0.16 * abs(flap);
		float wing_scale = max(bank_s * flap_s, 0.35);
		float wx = abs(q.x) / wing_scale;
		float tw = clamp(wx, 0.0, 1.0);

		float body_rx = 0.15;
		float body_ry = 0.30;
		float body_cy = 0.02;
		float head_r = 0.095;
		float head_cy = 0.32;
		float tail_y0 = -0.18;
		float tail_y1 = -0.52;
		float tail_w0 = 0.08;
		float tail_w1 = 0.14;
		float tail_wedge = 0.0;
		float wy_mid = 0.05;
		float hc = 0.18;
		float wing_max_x = 1.0;
		float neck_d = 9.0;

		if (sp < 0.5) {
			// Steller's Jay: compact body, narrow rounded swept wings, long slender tail.
			body_rx = 0.14;
			body_ry = 0.30;
			body_cy = 0.02;
			head_r = 0.10;
			head_cy = 0.31;
			tail_y0 = -0.18;
			tail_y1 = -0.68;
			tail_w0 = 0.07;
			tail_w1 = 0.11;
			wing_max_x = 0.96;
			wy_mid = 0.06 - 0.12 * tw - 0.08 * tw * tw + flap * 0.08 * tw;
			hc = mix(0.18, 0.06, tw * tw) * (1.0 - 0.25 * smoothstep(0.82, 1.0, tw));
		} else if (sp < 1.5) {
			// Raven / Crow: broad rounded wings, wedge tail.
			body_rx = 0.16;
			body_ry = 0.32;
			body_cy = 0.02;
			head_r = 0.10;
			head_cy = 0.33;
			tail_y0 = -0.16;
			tail_y1 = -0.58;
			tail_w0 = 0.09;
			tail_w1 = 0.18;
			tail_wedge = 1.0;
			wy_mid = 0.08 - 0.06 * tw - 0.14 * tw * tw + flap * 0.09 * tw;
			hc = (0.24 - 0.04 * tw - 0.10 * tw * tw) * (1.0 - 0.30 * smoothstep(0.80, 1.0, tw));
		} else if (sp < 2.5) {
			// Coastal Gull: angled "M" elbow wing, slender body.
			body_rx = 0.11;
			body_ry = 0.30;
			body_cy = 0.0;
			head_r = 0.075;
			head_cy = 0.31;
			tail_y0 = -0.18;
			tail_y1 = -0.46;
			tail_w0 = 0.06;
			tail_w1 = 0.13;
			float inner_y = mix(0.04, 0.18, clamp(tw / 0.42, 0.0, 1.0));
			float outer_y = mix(0.18, -0.22, clamp((tw - 0.42) / 0.58, 0.0, 1.0));
			wy_mid = mix(inner_y, outer_y, step(0.42, tw)) + flap * 0.10 * tw;
			float elbow = exp(-pow((tw - 0.42) / 0.18, 2.0));
			hc = mix(0.15, 0.045, tw) * (1.0 + 0.15 * elbow);
		} else if (sp < 3.5) {
			// Bald Eagle / Osprey: broad deep-chord plank wings, broad fanned tail.
			body_rx = 0.14;
			body_ry = 0.30;
			body_cy = 0.02;
			head_r = 0.085;
			head_cy = 0.34;
			tail_y0 = -0.18;
			tail_y1 = -0.50;
			tail_w0 = 0.10;
			tail_w1 = 0.21;
			wy_mid = 0.05 - 0.03 * tw + flap * 0.05 * tw;
			hc = 0.25 * (1.0 - 0.18 * smoothstep(0.84, 1.0, tw));
		} else {
			// Migrating Goose: elongated neck, pointed swept-back V wings.
			body_rx = 0.14;
			body_ry = 0.28;
			body_cy = -0.02;
			head_r = 0.068;
			head_cy = 0.56;
			tail_y0 = -0.16;
			tail_y1 = -0.40;
			tail_w0 = 0.09;
			tail_w1 = 0.11;
			wy_mid = 0.04 - 0.26 * tw - 0.06 * tw * tw + flap * 0.11 * tw;
			hc = mix(0.20, 0.035, tw);
			float ny_c = clamp(q.y, 0.20, 0.56);
			neck_d = length(vec2(q.x, q.y - ny_c)) - 0.052;
		}

		body_rx = max(body_rx, 0.75 / span);
		hc = max(hc, 0.65 / span);

		vec2 bp = vec2(q.x / body_rx, (q.y - body_cy) / body_ry);
		float d_body = (length(bp) - 1.0) * min(body_rx, body_ry);
		float d_head = length(vec2(q.x, q.y - head_cy)) - head_r;
		d_body = min(min(d_body, d_head), neck_d);

		float ty = clamp((tail_y0 - q.y) / max(tail_y0 - tail_y1, 0.01), 0.0, 1.0);
		float tail_hw = mix(tail_w0, tail_w1, ty);
		if (tail_wedge > 0.5) {
			float tip_t = smoothstep(0.60, 1.0, ty);
			tail_hw = mix(tail_hw, 0.03, tip_t);
		}
		float dy_tail = max(q.y - tail_y0, tail_y1 - q.y);
		float dx_tail = abs(q.x) - tail_hw;
		float d_tail = length(max(vec2(dx_tail, dy_tail), vec2(0.0, 0.0))) + min(max(dx_tail, dy_tail), 0.0);

		vec2 wd = vec2(wx - wing_max_x, abs(q.y - wy_mid) - hc);
		float d_wing = (length(max(wd, vec2(0.0, 0.0))) + min(max(wd.x, wd.y), 0.0)) * wing_scale;

		float d = min(min(d_body, d_tail), d_wing);
		a = is_shadow
			? (1.0 - smoothstep(-0.50 / span, 2.20 / span, d))
			: (1.0 - smoothstep(-0.30 / span, 0.70 / span, d));

		if (!is_shadow) {
			float accent = clamp(p4, 0.0, 1.0);
			if (sp < 0.5) {
				float wing_trail = smoothstep(-0.08, 0.10, wy_mid - q.y) * smoothstep(0.18, 0.55, tw);
				float tail_mask = smoothstep(-0.18, -0.40, q.y);
				col = mix(col, vec3(0.24, 0.34, 0.48), accent * clamp(wing_trail + tail_mask, 0.0, 1.0));
			} else if (sp > 1.5 && sp < 2.5) {
				float tip_mask = smoothstep(0.58, 0.80, tw);
				col = mix(col, col * 0.34, accent * tip_mask);
			} else if (sp > 2.5 && sp < 3.5) {
				float pale_mask = clamp(smoothstep(0.26, 0.38, q.y) + smoothstep(-0.30, -0.45, q.y), 0.0, 1.0);
				col = mix(col, vec3(0.52, 0.51, 0.49), accent * 0.45 * pale_mask);
			}
		}
	} else if (kind > 37.5) {
		// Lamp post atmospheric dust motes and whisper-soft downward air shimmer (structfx.cpp).
		// Soft depth fade keeps foreground buildings, cliffs and vehicles cleanly in front without harsh cutouts.
		float fade = 1.0;
		if (u_cfxMode.x > 0.5 && v_texcoord2.x > 0.0) {
			vec2 uv = (Grid_Px(gl_FragCoord.xy) - u_cfxDepth.xy) * u_cfxDepth.zw;
			if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
				fade = smoothstep(-4.0, 4.0, (texture2DLod(s_cfxDepth, uv, 0.0).r - v_texcoord2.x) * 65535.0);
			}
		}
		float uy_q = clamp(p.y * 0.5 + 0.5, 0.0, 1.0);
		float qedge = (1.0 - smoothstep(0.76, 1.0, abs(p.x)))
			* smoothstep(0.0, 0.14, uy_q)
			* (1.0 - smoothstep(0.72, 1.0, uy_q));
		if (fade * qedge <= 0.002) {
			discard;
		}

		float rx = max(v_texcoord2.w, 8.0);
		float ry = max(age, 8.0);
		float twinkle_k = clamp(p3, 0.0, 1.0);
		bool single_head = p2 > 1.5;
		bool damaged_twin = (!single_head && p2 > 0.5);

		// Layer 1: Feather-soft hooded downward Tyndall air shimmer directly beneath the lens panel(s).
		float hood_mask = smoothstep(-0.88, -0.46, p.y);
		vec2 drift = vec2(p0, p1) / vec2(rx, ry);
		vec2 drift_n = drift * vec2(2.6, 2.2);
		float n_shimmer = Noise(p * vec2(2.6, 2.2) - drift_n + vec2(seed * 37.0, seed * 71.0));
		float breath = mix(1.0, 0.84 + 0.32 * n_shimmer, 0.45 + 0.55 * twinkle_k);
		float veil = 0.0;
		if (single_head) {
			vec2 d = (p - vec2(0.0, -0.24)) * vec2(1.42, 1.05);
			veil = exp(-dot(d, d) * 3.1);
		} else {
			vec2 dL = (p - vec2(-0.23, -0.28)) * vec2(1.95, 1.18);
			vec2 dR = (p - vec2(0.23, -0.28)) * vec2(1.95, 1.18);
			float wL = damaged_twin ? 0.30 : 1.0;
			veil = wL * exp(-dot(dL, dL) * 3.2) + exp(-dot(dR, dR) * 3.2);
		}
		float veil_a = min(veil, 1.15) * hood_mask * qedge * breath * 0.072;

		// Layer 2: Sparse pinpoint drifting dust motes catching light inside the downward cone.
		float min_px = max(texel * rx * 0.85, 0.58);
		float motes = 0.0;
		for (int i = 0; i < 11; ++i) {
			float fi = float(i);
			float h1 = Hash12(vec2(fi * 7.3 + 1.1, seed * 313.0 + 2.7));
			float h2 = Hash12(vec2(fi * 4.1 + 5.3, seed * 197.0 + 9.1));
			float h3 = Hash12(vec2(fi * 9.7 + 2.9, seed * 431.0 + 4.3));
			float h4 = Hash12(vec2(fi * 3.1 + 8.7, seed * 263.0 + 6.5));

			float ph = h4 * 6.2831853;
			vec2 travel = drift * (0.65 + 0.60 * h3);
			float ux = fract(h1 + travel.x * 0.5) * 2.0 - 1.0;
			float uy = fract(h2 + travel.y / 1.44);
			float cone_w = single_head ? mix(0.34, 0.80, uy) : mix(0.42, 0.86, uy);
			vec2 mp = vec2(ux, -0.66 + uy * 1.44);

			vec2 dpx = (p - mp) * vec2(rx, ry);
			float rad = max(0.60 + 0.52 * h3, min_px);
			float r2 = dot(dpx, dpx) / (rad * rad);
			if (r2 < 14.0) {
				float ex = max(0.0, 1.0 - ux * ux / (cone_w * cone_w));
				float top_f = smoothstep(0.0, 0.12, uy);
				float bot_f = 1.0 - smoothstep(0.36, 1.0, uy);
				float env = ex * ex * top_f * bot_f * bot_f;
				if (damaged_twin) {
					env *= mix(0.35, 1.0, smoothstep(-0.35, 0.25, ux));
				}
				float tw = mix(1.0, 0.52 + 0.48 * sin(t * (1.1 + 1.3 * h1) + ph * 2.7), twinkle_k);
				float dot_v = exp(-r2 * 1.45) * 0.84 + exp(-r2 * 0.26) * 0.16;
				motes += dot_v * env * tw;
			}
		}
		float mote_a = min(motes, 1.35) * qedge * 0.62;

		float k_out = fade * v_color0.a;
		float out_a = clamp((veil_a + mote_a) * k_out, 0.0, 0.95);
		if (out_a <= 0.002) {
			discard;
		}
		vec3 mote_col = mix(col, vec3(1.0, 0.99, 0.95), 0.44);
		vec3 out_rgb = (col * veil_a + mote_col * mote_a) * k_out;
		gl_FragColor = vec4(out_rgb, out_a);
		return;
	} else if (kind > 36.5) {
		// A rag of gas: whole and narrow when it is coughed up, then it opens, tears and thins out. Things in front cover it softly, the wall
		// behind its mouth does not cut it.
		float fade = 1.0;
		if (u_cfxMode.x > 0.5 && v_texcoord2.x > 0.0) {
			vec2 uv = (Grid_Px(gl_FragCoord.xy) - u_cfxDepth.xy) * u_cfxDepth.zw;
			if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
				float soft = 1.5 + 0.16 * p0;
				fade = smoothstep(-soft, soft, (texture2DLod(s_cfxDepth, uv, 0.0).r - v_texcoord2.x) * 65535.0);
			}
		}
		float edge = 1.0 - smoothstep(0.72, 1.0, length(p));
		if (fade * edge <= 0.002) {
			discard;
		}
		float far = length(p - vec2(p3, v_texcoord2.w)) * p0;		// Pixels from the mouth.
		float dens;		// How much covers what is behind it,
		float lit;		// its light from above and all sides,
		float below;	// and how much of the mouth's light it catches at night.
		if (p2 > 7.5) {
			float which = floor(p2) - 8.0;
			float mirror = (which > 3.5) ? -1.0 : 1.0;
			which -= (which > 3.5) ? 4.0 : 0.0;
			float frame = clamp((fract(p1) - 0.002) / 0.996, 0.0, 1.0) * 46.999;
			float f0 = floor(frame);
			float f1 = f0 + 1.0;
			vec2 at = (vec2(p.x * mirror, p.y) * 0.5 + 0.5) * 126.0 + 1.0 + vec2(which - 2.0 * floor(which * 0.5), floor(which * 0.5)) * vec2(1024.0, 768.0);
			float lod = clamp(log2(max(texel * 64.0, 1.0)), 0.0, 3.0);
			vec4 g = mix(
				texture2DLod(s_cfxGas, (at + vec2(f0 - 8.0 * floor(f0 * 0.125), floor(f0 * 0.125)) * 128.0) / vec2(2048.0, 1536.0), lod),
				texture2DLod(s_cfxGas, (at + vec2(f1 - 8.0 * floor(f1 * 0.125), floor(f1 * 0.125)) * 128.0) / vec2(2048.0, 1536.0), lod),
				frame - f0);
			dens = g.a * edge;
			lit = pow(max(g.r * 0.80 + g.b * 0.55, 0.0001), 0.4545);
			below = 0.95 * pow(max(g.g, 0.0001), 0.4545) * exp(-far / 14.0) + 0.45 * exp(-far / 7.0);
		} else {
			// The noise is fixed to the rag and swells with it, so no pattern slides over it.
			float ang = fract(p1) * 6.2831853;
			vec2 way = vec2(cos(ang), sin(ang));
			vec2 q = vec2(dot(p, way), dot(p, vec2(-way.y, way.x)) * p2);
			vec2 o = vec2(seed * 57.0, seed * 131.0);
			vec2 warp = vec2(Fbm(q * 1.6 + o + vec2(age * 0.8, 0.0)), Fbm(q * 1.6 + o.yx - vec2(0.0, age * 0.7))) - 0.5;
			vec2 w = q + warp * (0.30 + 0.80 * age);
			float n = mix(Fbm(w * 2.1 + o), Fbm(w * 5.6 - o.yx + warp * 1.4), 0.36 * smoothstep(3.0, 10.0, p0));
			float x = (1.0 - length(w) * 1.12) * 1.30 + (n - 0.5) * (0.9 + 1.7 * age) - 0.20 * age;
			dens = smoothstep(0.04, 0.80, x) * edge;
			lit = 0.92 - 0.20 * p.y + (n - 0.5) * 0.9 - 0.10 * dens;
			below = exp(-far / 8.0) * (0.50 + 0.80 * n);
		}
		a = dens * v_color0.a * fade;
		float code = floor(t);
		vec3 light = (code < 0.5) ? vec3(0.376, 0.941, 0.329) : ((code < 1.5) ? vec3(0.275, 0.925, 0.729) : vec3(1.0, 0.659, 0.243));
		float glow = clamp((t - code - 0.005) / 0.985, 0.0, 1.0);
		vec3 rgb = col * (max(lit, 0.0) * a) + light * (glow * dens * below * fade);

		// Two or three motes ride in it.
		float bright = floor(p1) / 15.0;
		if (bright > 0.01) {
			float grain = max(0.34, 0.60 * texel * p0);
			float life = (p2 > 7.5) ? fract(p1) : age;
			float motes = 0.0;
			for (int i = 0; i < 3; ++i) {
				float h = Hash12(vec2(float(i) * 7.1 + 1.7, seed * 443.0 + 3.1));
				float h2 = Hash12(vec2(float(i) * 3.3 + 5.9, seed * 271.0 + 1.3));
				float turn = h * 6.2831853 + life * (1.2 + h2);
				vec2 d = (p - vec2(cos(turn), sin(turn) * 0.8) * (0.10 + 0.34 * h2)) * p0 / grain;
				float r2 = dot(d, d);
				motes += (exp(-0.5 * r2) + 0.10 * exp(-0.07 * r2)) * ((i < 2 || seed > 0.45) ? 1.0 : 0.0) * (0.50 + 0.35 * sin(life * 17.0 + h * 40.0));
			}
			rgb += mix(light, vec3(1.0, 1.0, 0.95), 0.25) * (motes * bright * fade);
		}
		if (a <= 0.002 && dot(rgb, vec3(0.333, 0.333, 0.333)) <= 0.002) {
			discard;
		}
		float dn = (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;
		gl_FragColor = vec4(max(rgb + vec3_splat(dn), vec3_splat(0.0)), clamp(a + dn, 0.0, 1.0));
		return;
	} else if (kind > 35.5) {
		// The flood through a broken dam: a sheet that leaves the lip smooth and dark, tears into white ropes as it falls and is
		// ragged at the breach's sides and at its front. The noise is fixed to the falling water, so it speeds up as that does.
		float x = p.x * p0;
		float s = p.y - t;
		float drop = clamp(p.y / 0.6, 0.0, 1.0);
		vec2 o = vec2(seed * 37.0, seed * 91.0);
		float sway = Fbm(vec2(x * 0.8, s * 1.6) + o) - 0.5;
		float rope = Fbm(vec2(x * 4.2 + sway * 2.4, s * 2.3) + o);
		float fine = Fbm(vec2(x * 13.0 + sway * 5.0, s * 6.5) + o.yx);
		float side = abs(p.x) + sway * 0.34 + (fine - 0.5) * 0.20;
		float edge = 1.0 - smoothstep(0.80, 0.98, side);
		float front = 1.0 - smoothstep(-0.10, 0.03, p.y - age + (rope - 0.5) * 0.20);
		float white = smoothstep(0.30, 0.72, rope * 0.62 + fine * 0.38 + 0.30 * drop - 0.08);
		// As the lake runs down the sheet breaks into separate falls.
		float cover = smoothstep(0.92 - 1.15 * p1, 1.10 - 0.75 * p1, rope * 0.75 + fine * 0.25 + 0.25);
		float fold = 0.72 + 0.56 * fine;
		col *= mix(vec3(0.20, 0.34, 0.40), vec3(0.94, 0.98, 1.0), white) * fold;
		float foot = 1.0 - smoothstep(-0.05, 0.04, p.y - p2 + (rope - 0.5) * 0.16);
		a = edge * front * foot * cover * mix(0.86, 0.98, white) * smoothstep(-0.26, -0.12, p.y);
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
		// Each capsule is a piece of one cord. Use the distance from the root so the sheen crosses the joints.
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
		if (t >= 0.0) {
			// A warm glint runs from the ground to the hull, strongest on the ridges facing the light.
			float wave = cos(along * 0.18 - t * 5.0 + seed * 6.2831853);
			float surge = smoothstep(0.35, 1.0, wave);
			float ridge = 1.0 - smoothstep(0.04, 0.46, abs(nx + 0.28 - wind * 0.42));
			vec3 copper = vec3(0.98, 0.52, 0.23);
			tissue = mix(flesh * vec3(1.14, 0.78, 0.64), copper, pale * (0.62 + 0.22 * surge));
			tissue += ridge * (0.36 + 0.38 * surge) * mix(copper, tendon, 0.32 + 0.45 * strain);
			tissue += copper * nz * (0.065 + 0.15 * surge);
		}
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
		// p2 < 0.5: an explosion's fire on its way to smoke (Fire_Ball), p1 how high it stands over the ground in radii, the colour its fire's tint
		// p2 = 4: that fire alone, for the LIGHT list
		// p2 < 1.5: concussive billowing smoke / dirt burst (ARTYHE, XGRY*, S_TUMU*, S_BANG*, DIRTEXPL)
		// p2 < 2.5: toxic-lime chemical splash spray crown (CHEMSPLT)
		// p2 >= 2.5: ionized Blue Tiberium crystalline plasma fireball cooling to crystal vapor
		float u = clamp(age, 0.0, 1.0);
		float sd = seed * 37.0;
		if (p2 < 0.5 || p2 > 3.5) {
			float bare = (p2 > 3.5) ? 1.0 : 0.0;
			// One ray unit comes 1/sqrt(3) rows closer. Both lists use
			// the same plane through the impact and the same end of the ray.
			float stop_z = -1.73205 * gap / max(p0, 1.0);
			vec4 ball = Fire_Ball(vec2(p.x * 1.18, 0.14 - p.y * 1.08), texel * 1.18, u, seed, p3, p1, col, bare, stop_z);
			a = max(ball.a, bare);
			col = ball.rgb / max(a, 0.001);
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
					float span = max(1.0, 0.58 * p0 * expand * lr * sqrt(th));
					float lobe_a = smoothstep(0.0, 0.40, th) * smoothstep(-span, 0.2 * span, gap + p0 * expand * lc.y);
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
		float thin = max(core_hw * core_hw * 0.30, 0.04);
		float wide = max(thin, narrowest);
		float core = exp(-(d * d) / wide) * sqrt(thin / wide) * (1.0 - 0.78 * after);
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
		// Water thrown up (p2 < 0.5: upright quad, p4 foot radius, x -1..1 times p0, y 0..1 from p1 to p3, in radii of its foot) or the ring it leaves on the water.
		float water_light = (p1 > 0.0) ? p1 : 1.0;
		if (p2 < 0.5) {
			vec4 water = Water_Burst(vec2(p.x * p0, mix(p1, p3, p.y)), texel * p0, clamp(age, 0.0, 1.0), seed, -1.73205 * gap / max(v_texcoord2.w, 1.0));
			a = water.a;
			col *= water.rgb / max(a, 0.001);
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
			vec3 trough_col = vec3(0.08, 0.24, 0.34) * water_light;
			vec3 foam_col = mix(col, vec3(0.92, 0.97, 1.0) * water_light, clamp(foam * 0.85, 0.0, 1.0));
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

		// Liquid chemical / Tiberium slurry palette: toxic emerald-lime by default, or electric sapphire-cyan for Blue Tiberium!
		float conc = clamp(core * 0.92 + body * 0.42 * stream_n + drop * 0.65, 0.0, 1.0);
		float blue_s = step(col.g + 0.05, col.b);
		vec3 cg = mix(vec3(0.03, 0.24, 0.06), vec3(0.12, 0.78, 0.18), smoothstep(0.05, 0.42, conc));
		cg = mix(cg, vec3(0.54, 1.0, 0.28), smoothstep(0.42, 0.76, conc));
		cg = mix(cg, vec3(0.84, 1.0, 0.58), smoothstep(0.76, 1.0, conc));
		vec3 cb = mix(vec3(0.03, 0.16, 0.38), vec3(0.10, 0.68, 1.00), smoothstep(0.05, 0.42, conc));
		cb = mix(cb, vec3(0.48, 0.93, 1.00), smoothstep(0.42, 0.76, conc));
		cb = mix(cb, vec3(0.88, 0.99, 1.00), smoothstep(0.76, 1.0, conc));
		vec3 c = mix(cg * col, cb, blue_s);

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
		// The plume study carries a separate phase in p2 and local release strength in p4.
		bool fluid = p1 >= 4.0;
		float layer = fluid ? floor(p1 * 0.5) - 2.0 : step(1.5, p1);
		float darkness = clamp(p1 - layer * 2.0 - (fluid ? 4.0 : 0.0), 0.0, 1.0);
		float wang = (seed - 0.5) * 6.2831853;
		vec2 wind = vec2(cos(wang), sin(wang));
		vec2 sun2 = vec2(cos(p3), sin(p3));

		// 5-tap soft depth fade against s_cfxDepth so units, legs, and foreground silhouettes blend softly.
		float depth_fade = 1.0;
		if (u_cfxMode.x > 0.5 && v_texcoord2.x > 0.0) {
			vec2 uv_d = (Grid_Px(gl_FragCoord.xy) - u_cfxDepth.xy) * u_cfxDepth.zw;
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

		if (fluid) {
			float pulse = v_texcoord2.w;
			float airborne = step(0.5, layer);
			float jet = step(1.5, layer);
			float phase = p2;
			float speed = 0.80 + 0.24 * sin(phase * 3.0);
			float clock_s = t * speed;
			float drift = clock_s * 0.71 + phase;
			vec2 side = vec2(wind.y, -wind.x);
			vec2 axis = vec2(cos(phase), sin(phase) * 0.54 - 0.64);
			vec2 u = p - wind * (0.08 + pulse * 0.12) * (0.4 - p.y);
			u -= jet * axis * 0.27;
			// Shear the upper edge while the foot stays on its damage cell.
			float height = smoothstep(-0.85, 0.7, -p.y);
			u -= side * (0.08 * sin(drift + p.y * 3.1) * height);
			vec2 flow = wind * mix(0.32, 0.19, airborne) - vec2(0.0, 0.38 * airborne);
			vec2 q = u * mix(vec2(2.05, 1.65), vec2(1.8, 2.3), airborne) + vec2(phase * 3.7, phase * 2.1);
			vec2 v = q - flow * clock_s;
			vec2 warp = vec2(Fbm(v * 0.89 + vec2(3.1, clock_s * 0.14)), Fbm(v * 0.81 + vec2(5.3 - clock_s * 0.12, 2.4))) - 0.5;
			vec2 curl = vec2(warp.y, -warp.x);
			vec2 spun = v + 1.45 * curl + 0.48 * warp;
			float body = Fbm(spun);
			float lace = Fbm(2.5 * spun - 1.65 * curl + side * clock_s * 0.27);
			float lit = Fbm(spun + vec2(sun2.x, -sun2.y) * 0.24);
			vec2 l = u + 0.34 * curl;
			float a = drift + 0.48 * sin(phase + clock_s * 0.97);
			vec2 c0 = vec2(0.22 * sin(a), 0.12 + 0.14 * cos(1.1 * a));
			vec2 c1 = vec2(-0.31 + 0.15 * cos(1.37 * a), -0.15 + 0.24 * sin(1.19 * a));
			vec2 c2 = vec2(0.29 + 0.17 * cos(0.83 * a), -0.11 - 0.22 * sin(1.57 * a));
			float mound = min(length(l - c0) * 0.93, min(length(l - c1) * 1.24, length(l - c2) * 1.32));
			float dist = mix(length(l * vec2(0.87, 1.02)), mound, airborne);
			float local = dist + (0.5 - body) * 0.83 + (0.5 - lace) * 0.36 + age * 0.25;
			float edge = 1.0 - smoothstep(0.06, 0.84, local);
			float tear = smoothstep(0.16 + age * 0.48, 0.76 + age * 0.18, 0.68 * body + 0.32 * lace + 0.28 * edge);
			float dense = edge * tear;
			// Two staggered wisps peel off, advect and vanish at the top of the volume.
			float fringe = 0.0;
			for (int j = 0; j < 2; ++j) {
				float f = fract(0.32 * clock_s + 0.127 * phase + float(j) * 0.5);
				vec2 centre = wind * (0.12 + 0.39 * f) + vec2(0.23 * sin(drift + f * 4.0 + float(j) * 2.0), -0.76 * f);
				float strand = length((l - centre) * vec2(1.24, 0.76)) + 0.34 * (0.5 - lace);
				fringe += (1.0 - smoothstep(0.02, 0.33, strand)) * f * (1.0 - f) * 1.9;
			}
			fringe *= airborne * (1.0 - jet) * (1.0 - age);
			float shade = clamp(0.43 + (body - lit) * 1.92 - 0.33 * p.y + 0.28 * lace, 0.0, 1.0);
			float rim = smoothstep(0.04, 0.54, dense) * (1.0 - smoothstep(0.36, 0.95, dense)) * shade;
			vec3 deep = col * vec3(0.20, 0.32, 0.28);
			vec3 light = col * vec3(1.23, 1.04, 0.76) + vec3(0.09, 0.075, 0.015);
			vec3 gas = mix(deep, light, clamp((0.23 + 0.66 * shade) * (1.0 - 0.78 * dense) + 0.34 * rim, 0.0, 1.0));
			gas += vec3(0.16, 0.30, 0.08) * darkness * (rim + 0.28 * dense);
			gas = mix(gas, light * 1.16, clamp(jet * 0.82 + 0.48 * fringe, 0.0, 1.0));
			out_a = min(0.81, (dense + 0.65 * fringe) * v_color0.a * (1.02 + 0.37 * jet)) * frame * depth_fade;
			out_rgb = gas * out_a;
		} else if (layer < 0.5) {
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
		// p2 = -1: platform flare; p2 = 0: upright ground/burning fire; 0.5..1.5: fireball; p2 >= 1.5: continuous velocity-aligned stream.
		float sd = seed * 37.0;
		float fl = (p2 > 1.5) ? clamp((p2 - 2.0) * 2.0, 0.0, 1.0) : clamp(v_texcoord2.w, 0.0, 1.0);
		float heat = clamp(p3, 0.0, 1.0);
		float f = 0.0;
		float temp = 0.0;
		float ember = 0.0;
		if (p2 < -0.5) {
			// Platform flare. The axis leans with the wind on its way
			// from the nozzle. The hotter gas is inside the torn mantle.
			float y = p.y;
			float x = (p.x * p0 - v_texcoord2.w * y) / 8.0;
			vec2 q = vec2(x * 1.65 + sd, y * 3.7 - t * 3.5);
			float roll = Fbm(q + vec2(0.0, Fbm(q * 1.8) - 0.5));
			float tear = Noise(q * 2.8 + roll);
			float axis = x - (roll - 0.5) * y * 0.78;
			float width = 0.115 + 0.76 * smoothstep(0.0, 0.54, y);
			float body = 1.0 - smoothstep(0.28, 1.04, abs(axis) / width);
			float rim = y + 0.23 * abs(axis) + (0.5 - roll) * 0.55 + 0.20 * (0.5 - tear);
			f = body * smoothstep(0.0, 0.055, y) * (1.0 - smoothstep(0.69, 1.0, rim)) * (1.0 - smoothstep(0.88, 1.0, y));
			temp = clamp(f * (0.56 + 0.36 * roll - 0.18 * y + 0.12 * tear), 0.0, 1.0);
		} else if (p2 < 0.5) {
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
			float width = (0.76 * pow(max(1.0 - y, 0.0), 0.55) + 0.04) * (0.28 + 0.72 * smoothstep(0.0, 0.21, y));
			float lat = 1.0 - smoothstep(width * 0.34, width, abs(x) + (n2 - 0.5) * 0.34);
			float reach = 0.48 + 0.48 * n1;
			float vert = 1.0 - smoothstep(reach * 0.42, reach, y + (0.5 - n2) * 0.25 * (0.5 + 0.5 * fl));
			float base = smoothstep(0.0, 0.14, y - 0.12 * x * x);
			f = clamp(lat * vert * base * (0.75 + 0.60 * n1), 0.0, 1.0);
			float core = (1.0 - smoothstep(0.0, 0.44, y)) * (1.0 - smoothstep(0.0, width * 0.72, abs(x)));
			temp = clamp(f * (0.52 + 0.30 * heat) + core * f * 0.38 + 0.14 * n2 * f, 0.0, 1.0);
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
		// p2 = -1: a broken plate (sun in local axes, p4 roll). Otherwise earth thrown up by a digging unit (shaderfx.cpp Burrow_*). p2 = 0: a flung clod, xy in radii; p2 = 1: a heap
		// of loose soil standing on its base, x across -1 .. 1 and y 0 (base) .. 1 (top). Lit by the world sun;
		// v_color0.rgb = soil colour, a = strength.
		// p0, p1, p3 = the sun or moon in view axes (x right, y up the screen, z toward the viewer), p4 = its day or night level.
		vec3 ldir = normalize(vec3(p0, p1, p3 + 0.0001));
		float slevel = v_texcoord2.w;
		vec2 sp = p * 3.1 + vec2(seed * 29.0, seed * 13.0);
		float grain = Fbm(sp);
		float speck = Noise(sp * 2.7 + vec2(5.3, 1.9));
		if (p2 < -0.5) {
			// Broken plate turning about its long axis. The signed distances
			// to the sheared ends and both flanks pick the bevel normal.
			float c = cos(v_texcoord2.w);
			float sn = sin(v_texcoord2.w);
			float side = 0.23 + 0.48 * abs(c);
			float shear = seed - 0.5;
			vec2 q = vec2(p.x + p.y * shear * 0.38, p.y / side + p.x * shear * 0.25);
			vec2 edge = abs(q) - vec2(0.76 - 0.24 * max(q.y, 0.0), 0.81 - 0.23 * q.x);
			float d = max(edge.x, edge.y * side) + (speck - 0.5) * 0.055;
			float aa = max(0.02, 0.65 * length(vec2(dFdx(d), dFdy(d))));
			vec3 face = vec3(0.0, sn * clamp(5.0 * c, -1.0, 1.0), max(0.15, abs(c)));
			vec3 bevel = edge.x > edge.y * side ? vec3(sign(q.x), 0.0, 0.25) : vec3(0.0, sign(q.y), 0.25);
			vec3 n = normalize(mix(face, bevel, smoothstep(-0.24, -0.055, d)));
			float lit = 0.48 + 0.69 * max(dot(n, ldir), 0.0) + 0.10 * n.y;
			col *= lit * (0.69 + 0.36 * grain + 0.23 * speck);
			a = 1.0 - smoothstep(-aa, aa, d);
		} else if (p2 > 1.5) {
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

		float wshade = clamp(1.0 - age, 0.25, 1.0);
		a = min(mix(landa * v_texcoord2.w, watera, water) * level, 0.9);
		col = mix(lcol, vec3(0.88, 0.95, 1.0) * wshade, water);
	}

	a *= v_color0.a;
	if (a <= 0.003) {
		discard;
	}
	gl_FragColor = vec4(col * a, a);
}
