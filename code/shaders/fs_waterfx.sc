$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "water_common.sh"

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
 *   2  waterfall plume: one quad per waterfall foot; v_texcoord0 = pixels from the foot.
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
uniform vec4 u_wfPuddle2;	// x sky sheen, y scorch / wet soil darkening, z ring slope, w unused.
uniform vec4 u_wfRing;		// x ring cell, y ring radius, z ring rate, w ring density.
uniform vec4 u_wfMist;		// x level x opacity (0: off), y cap, z bank wave number, w drift speed.
uniform vec4 u_wfMist2;		// x night 0..1, y plume opacity, z plume radius (ground px), w plume rise (px).
uniform vec4 u_wfOcc;		// x 1 / (256 x 512), y unused, z leptons per unit, w occluder on.

float Occ_Height(vec2 p)
{
	return texture2DLod(s_wfOcc, p * u_wfOcc.xx, 0.0).r * u_wfOcc.z;
}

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

void main()
{
	float kind = floor(v_texcoord1.x + 0.5);
	vec2 at = floor(gl_FragCoord.xy) - u_wfView.xy;
	if (at.x < 0.0 || at.y < 0.0 || at.x >= u_wfView.z || at.y >= u_wfView.w) {
		discard;
	}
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
	float ground_row = 32768.0 + u_wfProj.z - key;
	float a = (ground_row + 0.5 + u_wfProj.y) * (256.0 / 12.0);	// X + Y
	float b = (at.x + 0.5 + u_wfProj.x) * (256.0 / 24.0);		// X - Y
	vec3 wp = vec3((a + b) * 0.5, (a - b) * 0.5, (ground_row - at.y) / u_wfProj.w);
	vec2 px = at + u_wfProj.xy;
	vec2 g = vec2(px.x, px.y * 2.0);
	float t = u_wfTime.x;
	vec4 under = texture2DLod(s_wfColor, uv, 0.0);
	float lum = dot(under.rgb, vec3(0.299, 0.587, 0.114));

	if (kind < 0.5) {
		// Puddles: only open ground (no object mark; water and wet pavement marks are ground).
		if (under.a > 5.5 / 255.0 || u_wfOcc.w < 0.5 || wp.z - Occ_Height(wp.xy) >= 24.0) {
			discard;
		}
		float fa = texture2DLod(s_wfField, wp.xy * (1.0 / (256.0 * 512.0)), 0.0).a;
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
	} else if (kind < 1.5) {
		// Mist: three slabs of drifting banks lying over the water. A pixel is veiled only by the
		// part of each slab above the surface it shows, so decks, units on them and tall objects
		// stand clear of it, and the mist is thicker toward open water.
		vec4 fld = texture2DLod(s_wfField, wp.xy * (1.0 / (256.0 * 512.0)), 0.0);
		float lvl = u_wfMist.x * smoothstep(0.0, 1.0, fld.b) * vis * (0.45 + 0.55 * smoothstep(0.05, 0.75, fld.r));
		if (lvl < 0.002) {
			discard;
		}
		float ground = (u_wfOcc.w > 0.5) ? Occ_Height(wp.xy) : wp.z;
		vec2 texel = 1.0 / u_wfView.zw;
		vec2 o1 = vec2(5.0, 3.0);
		vec2 o2 = vec2(-5.0, -3.0);
		vec2 uv1 = uv + o1 * texel;
		vec2 uv2 = uv + o2 * texel;
		vec4 c1 = texture2DLod(s_wfColor, uv1, 0.0);
		vec4 c2 = texture2DLod(s_wfColor, uv2, 0.0);
		float h0 = Mist_Height(depth, at.y, ground);
		float h1 = Mist_Height(texture2DLod(s_wfDepth, uv1, 0.0).r, at.y + o1.y, ground);
		float h2 = Mist_Height(texture2DLod(s_wfDepth, uv2, 0.0).r, at.y + o2.y, ground);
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
	} else {
		// Waterfall plume: a soft column of spray rising from the foot, churning slowly.
		vec2 p = v_texcoord0;
		float r = u_wfMist2.z;
		vec2 q = vec2(p.x / r, (p.y + u_wfMist2.w * 0.5) / (r * 0.55 + u_wfMist2.w * 0.5));
		float shape = exp(-2.2 * dot(q, q));
		float n = Wc_Noise(g * 0.03 + vec2(0.0, t * 0.035)) * 0.6 + Wc_Noise(g * 0.07 + vec2(t * 0.01, t * 0.06)) * 0.4;
		float dens = min(u_wfMist2.y * shape * smoothstep(0.2, 0.8, n) * vis, u_wfMist.y);
		if (dens < 0.002) {
			discard;
		}
		vec3 col = mix(vec3(0.88, 0.91, 0.94), vec3(0.24, 0.28, 0.34), u_wfMist2.x);
		gl_FragColor = vec4(col * dens, 1.0 - dens);
	}
}
