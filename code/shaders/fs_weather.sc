$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "viewgrid.sh"

/*
 * Weather primitives on the 32-bit scene target (gpupost.cpp, drawn with vs_glow). One quad per
 * primitive. v_texcoord1.x selects the shape, v_texcoord1.yzw are its parameters and
 * v_texcoord0 holds the quad-local coordinates. v_color0 is the colour (rgb) and opacity (a).
 * The output is premultiplied, so one shader serves the alpha-blended (ONE, INV_SRC_ALPHA),
 * additive (ONE, ONE) and multiplicative (DST_COLOR, ONE or ZERO) passes.
 *
 *  0  streak:  texcoord0 = (pixels from the centre line, 0 at the head .. 1 at the tail),
 *              y = half width (px), z = length (px), w = opacity left at the tail.
 *  1  disc:    texcoord0 = offset in radii, y = solid core (fraction of the radius).
 *  2  ring:    texcoord0 = offset in radii, y = ring thickness (radii).
 *  3  flat:    the whole quad.
 *  4  flash:   texcoord0 = offset from the strike in radii (iso ellipse), y = gain far away,
 *              z = gain at the strike; rgb is the per-channel gain colour, alpha unused.
 *  5  depth line: as 0 without tail fade; texcoord1.w carries interpolated normalized world depth
 *              (z + 0.25) / 65535 (> 0 tests against s_wxDepth so rear brackets occlude per pixel).
 *  6  point:   texcoord0 = offset in radii. A gaussian point of light (spores, motes, glints).
 *  7  soft streak: as 0, with a soft cross-section, a round head and a tapering tail (weather particles).
 *  8  wisp:    texcoord0 = offset in radii, y = solid core, z = noise seed, w = irregularity 0 .. 0.6.
 *              A soft blob with a ragged, noise-bent outline and a patchy density (dust, mist).
 *  9  bank:    as 8, for a mist or gas bank lying on the ground. Its code is the depth of the ground
 *              under the quad's centre; the ground is followed down the quad one unit per row, and the
 *              bank thins out softly where the world stands nearer than that ground (cliffs, raised
 *              ground, buildings, units) instead of being cut where the test fails.
 * 10 star:    texcoord0 = offset from the centre in pixels, y = outer radius, z = inner radius (px),
 *              w = border width (0 = the star itself). A five-pointed star, tip up, whose edge fades over
 *              one pixel by its exact distance (the HD Elite mark, unitind.cpp UnitInd_Rank).
 *
 * Every shape of kinds 6 to 9 falls off smoothly to zero inside its quad, so no edge of a quad shows.
 *
 * GPU world view occlusion (gpupost.h GpuPost_Set_Weather_Depth): v_texcoord1.x is
 * kind + 16 * code; code = z + 1 (world pass z-buffer units) tests the pixel against the world
 * depth target as the sprite pass does ((z + 0.25) / 65535 < buffer, so a tie fails), code 0 does
 * not. u_wxDepth: xy = the world target's top left in frame pixels, zw = 1 / its size (0 = off).
 */
SAMPLER2D(s_wxDepth, 0);
uniform vec4 u_wxDepth;

// "precise": see water_common.sh Wc_Hash. Without it the noise can jump along the edge of a square of its grid.
float wx_hash(vec2 p)
{
	precise vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	precise float h = fract((p3.x + p3.y) * p3.z);
	return h;
}

float wx_noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	return mix(mix(wx_hash(i), wx_hash(ib), u.x),
	           mix(wx_hash(ic), wx_hash(id), u.x), u.y);
}

vec2 wx_rot(vec2 v, float a)
{
	float c = cos(a);
	float s = sin(a);
	return vec2(c * v.x - s * v.y, s * v.x + c * v.y);
}

// Signed distance in pixels (< 0 inside) from p to a five-pointed star with one tip straight up the frame, outer
// radius ro and inner radius ri (the shape of unitindlogic.h Star_Vertices; p is the offset from its centre, y down).
// The star repeats every 72 degrees and mirrors about each tip's axis, so the angle of p from the upward axis folds
// into 0 .. 36 degrees. There the outline is the one edge from the tip (0, ro) to the inner corner ri * (sin 36,
// cos 36), and the distance to that edge is the distance to the star. unitindlogic.h Star_Signed_Distance is the
// same function in C++, tested against all ten edges.
float wx_star_sd(vec2 p, float ro, float ri)
{
	float r = length(p);
	float ang = (r > 0.0001) ? atan2(p.x, -p.y) : 0.0;
	float f = abs(ang - 1.25663706144 * floor(ang / 1.25663706144 + 0.5));
	vec2 q = vec2(sin(f), cos(f)) * r;
	vec2 e = vec2(0.587785252292 * ri, 0.809016994375 * ri - ro);
	vec2 w = q - vec2(0.0, ro);
	float h = clamp(dot(w, e) / dot(e, e), 0.0, 1.0);
	float d = length(w - e * h);
	// The centre lies on the negative side of the edge's line; inside the folded wedge that side is the star.
	return (e.x * w.y - e.y * w.x < 0.0) ? -d : d;
}

void main()
{
	float code = floor((v_texcoord1.x + 0.5) / 16.0);
	float kind = v_texcoord1.x - code * 16.0;
	vec2 p = v_texcoord0;
#ifdef WEATHER_BANK
	// Frame rows down from the quad's centre to this pixel (kind 9): p.y grows down the frame by construction, and
	// only the derivative's size is used, as its sign differs between backends (bgfx negates dFdy on HLSL).
	// A derivative, so taken before any branch.
	float rows = p.y / max(abs(dFdy(p.y)), 0.000001) / Grid_Density();
#endif
	if (kind > 7.5 && kind < 9.5) {
		float radius = 0.92 / (1.0 - 0.7 * v_texcoord1.w);
		if (dot(p, p) >= radius * radius) {
			discard;
		}
	}
	float depth_fade = 1.0;
	bool depth_line = kind > 4.5 && kind < 5.5 && v_texcoord1.w > 0.0;
	if ((code > 0.5 || depth_line) && u_wxDepth.z > 0.0) {
		vec2 uv = (Grid_Px(gl_FragCoord.xy) - u_wxDepth.xy) * u_wxDepth.zw;
		if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
			float test_z = depth_line ? v_texcoord1.w : ((code - 1.0 + 0.25) / 65535.0);
#ifdef WEATHER_BANK
			if (kind > 8.5) {
				// The depth key falls by one per row down the frame, as the ground under the bank does; soften spatially
				// across three taps so foreground silhouettes never slice a point-sampled stair-step through mist.
				vec2 texel = u_wxDepth.zw;
				float ground = code - 1.0 - rows;
				float f0 = smoothstep(-32.0, -2.0, texture2DLod(s_wxDepth, uv, 0.0).r * 65535.0 - ground);
				vec2 off = vec2(6.0, 4.0);
				float f1 = smoothstep(-32.0, -2.0, texture2DLod(s_wxDepth, uv + vec2(-off.x, -off.y) * texel, 0.0).r * 65535.0 - (ground + off.y));
				float f4 = smoothstep(-32.0, -2.0, texture2DLod(s_wxDepth, uv + vec2( off.x,  off.y) * texel, 0.0).r * 65535.0 - (ground - off.y));
				depth_fade = 0.5 * f0 + 0.25 * (f1 + f4);
			} else {
				float buffer_z = texture2DLod(s_wxDepth, uv, 0.0).r;
				if (!(test_z < buffer_z)) {
					discard;
				}
			}
#else
			float buffer_z = texture2DLod(s_wxDepth, uv, 0.0).r;
			if (!(test_z < buffer_z)) {
				discard;
			}
#endif
		}
	}
	float a = 1.0;
	vec3 rgb = v_color0.rgb;
	float o = v_color0.a;

	float flash = 0.0;
	if (kind < 0.5 || (kind > 4.5 && kind < 5.5)) {
		float hw = v_texcoord1.y;
		float len = max(v_texcoord1.z, 1.0);
		float edge = Grid_Edge(hw);
		float across = clamp((hw - abs(p.x)) * edge + 0.5, 0.0, 1.0);
		float along = clamp(p.y, 0.0, 1.0);
		float head = clamp(p.y * len * edge + 0.5, 0.0, 1.0);
		float tail = clamp((1.0 - p.y) * len * 0.5 * edge, 0.0, 1.0);
		float tail_fade = (kind < 0.5) ? mix(1.0, v_texcoord1.w, along) : 1.0;
		a = across * head * tail * tail_fade;
	} else if (kind < 1.5) {
		float r = length(p);
		a = 1.0 - smoothstep(v_texcoord1.y, 1.0, r);
	} else if (kind < 2.5) {
		float r = length(p);
		float d = (r - 1.0) / max(v_texcoord1.y, 0.01);
		a = exp(-d * d);
	} else if (kind < 3.5) {
		a = 1.0;
	} else if (kind < 4.5) {
		float near = exp(-2.2 * dot(p, p));
		rgb = rgb * mix(v_texcoord1.y, v_texcoord1.z, near);
		o = 0.0;
		a = 1.0;
		flash = 1.0;
	} else if (kind < 6.5) {
		float r = length(p);
		a = exp(-4.5 * r * r) * (1.0 - smoothstep(0.7, 1.0, r));
	} else if (kind < 7.5) {
		float hw = v_texcoord1.y;
		float len = max(v_texcoord1.z, 1.0);
		float y = p.y * len;
		float across = smoothstep(0.0, 1.0, clamp((hw + 0.5 - abs(p.x)) / (0.6 * hw + 0.75), 0.0, 1.0));
		float cap = clamp(1.0 - max(-y, 0.0) / (hw + 1.0), 0.0, 1.0);
		float head = cap * cap * (3.0 - 2.0 * cap);
		float tail = smoothstep(0.0, 1.0, clamp((len - y) / min(len * 0.5, 3.0 + 2.0 * hw), 0.0, 1.0));
		float along = clamp(p.y, 0.0, 1.0);
		a = across * head * tail * mix(1.0, v_texcoord1.w, along);
	} else if (kind > 9.5) {
		// Kind 10 star: y = outer radius, z = inner radius (px), w = border width (0 draws the star itself). The
		// border is the star grown by 1.15 w joined with a band of half width w along the star's outline.
		float sd = wx_star_sd(p, v_texcoord1.y, v_texcoord1.z);
		float pad = v_texcoord1.w;
		if (pad > 0.0) {
			sd = min(wx_star_sd(p, v_texcoord1.y + 1.15 * pad, v_texcoord1.z + 1.15 * pad), sd - pad);
		}
		a = clamp(0.5 - sd * Grid_Density(), 0.0, 1.0);
	} else {
		float n;
#ifdef WEATHER_BANK
		if (kind > 8.5) {
			// Evaluate in isotropic screen space (bank quads have 0.42 height/width ratio) with two rotated C2 octaves.
			vec2 iso = vec2(p.x, p.y * 0.42);
			float ang = v_texcoord1.z;
			vec2 q1 = wx_rot(iso * 2.4, ang) + vec2(v_texcoord1.z * 17.13, v_texcoord1.z * 5.71);
			vec2 q2 = wx_rot(iso * 5.1, ang + 1.0472) + vec2(v_texcoord1.z * 29.31 + 7.1, v_texcoord1.z * 9.43 + 13.7);
			n = 0.65 * wx_noise(q1) + 0.35 * wx_noise(q2);
		} else
#endif
		{
			vec2 q = p * 1.6 + vec2(v_texcoord1.z * 17.13, v_texcoord1.z * 5.71);
			n = 0.6 * wx_noise(q) + 0.4 * wx_noise(q * 2.3 + 7.1);
		}
		float r = length(p) * (1.0 - v_texcoord1.w * (2.0 * n - 1.0) * 0.7);
		a = 1.0 - smoothstep(v_texcoord1.y, 1.0, r);
		a *= mix(1.0, 0.45 + 0.9 * n, v_texcoord1.w);
		// Gone well inside the quad whatever the noise does: the quad reaches past 1 / (1 - 0.7 w) radii.
		float reach = 1.0 / (1.0 - 0.7 * v_texcoord1.w);
		a = min(a, 1.0) * (1.0 - smoothstep(0.80, 0.92, length(p) / reach)) * depth_fade;
	}

	if (a <= 0.002) {
		discard;
	}

	float oc = clamp(o, 0.0, 1.0);
	vec3 out_rgb = rgb * (a * max(oc, flash));
	float out_a = oc * a;
#ifdef WEATHER_BANK
	if (kind > 8.5 && kind < 9.5) {
		// Dither 8-bit _SceneTarget output so soft low-alpha fog over dark water has no contour banding.
		float dn = (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;
		out_rgb = max(out_rgb + vec3_splat(dn), vec3_splat(0.0));
		if (out_a > 0.0) {
			out_a = clamp(out_a + dn, 0.0, 1.0);
		}
	}
#endif
	gl_FragColor = vec4(out_rgb, out_a);
}
