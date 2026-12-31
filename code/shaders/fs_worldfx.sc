$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "viewgrid.sh"

/*
 * GPU world view effects (gpupost.cpp GpuPost_Fx_*, drawn with vs_worldfx): the shapes the CPU
 * effect writers draw into the 565 composite (combatfx.cpp, partsys.cpp ground marks and puffs,
 * hoverfx.cpp, the depth glow lines), at 8 bits per channel. One quad per primitive;
 * v_texcoord1.x selects the shape, v_texcoord1.yz are its parameters, v_texcoord0 holds the
 * quad-local coordinates and v_color0 the colour (rgb) and opacity (a). The output is
 * premultiplied (rgb * coverage * opacity, coverage * opacity), so one shader serves the
 * alpha (ONE, INV_SRC_ALPHA), screen (ONE, INV_SRC_COLOR), additive (ONE, ONE) and gain
 * (DST_COLOR, ONE: dst * (1 + rgb)) blends.
 *
 *  0  ellipse:  texcoord0 = offset in radii, y = falloff power: (1 - d^2)^power inside.
 *  1  ring d2:  texcoord0 = offset in radii, y = band centre, z = band half width, both on the
 *               squared radius: (1 - |d^2 - y| / z)^2 inside the ellipse.
 *  2  ring d:   as 1 on the radius itself.
 *  3  flat:     the whole quad.
 *  4  line:     texcoord0 = (pixels from the centre line, pixels along from the start),
 *               y = half width, z = length; across coverage half width + 0.5 - distance, ends
 *               full from the start to the end point and fading over one pixel past them.
 *  5  outline:  texcoord0 = offset in pixels, y = rx, z = ry: a one pixel ellipse outline.
 *  6  cone:     a light tower's beam from its lamp to the pool on the ground (blight.cpp). A triangle
 *               whose texcoord0 = (width, position along the beam 0 lamp .. 1 pool), the width running
 *               -v .. +v so width / v is the position across (-1 .. 1); yz = negative lamp position and wind displacement. Soft edges, brightest at the lamp and
 *               gone toward the pool, which takes over there.
 *  7  soft cone: a vehicle's headlight glow on the ground (tactical.cpp): as 6, but y = where the lamp
 *               sits along it (the apex lies behind the lamp, so the light has width where it starts).
 *               No edge and no dust: it fades out to the sides, rises softly at the lamp and is gone
 *               by the cone's end, the headlight pool taking over.
 *  8  ribbon:   a mitered ground track strip (partsys.cpp, Standard quality): texcoord0 = (signed
 *               cross-strip coord -1..1 + AA pad, end_t 0..1), y = flags + 0.5 (bit 0 join_start,
 *               bit 1 join_end, bit 2 snow), z = sun projection across strip (-1..1, 0 = flat).
 *
 * LIGHT list (drawn on the scene target, which has no depth attachment): when u_fxLight.z > 0
 * a shape with a depth (v_texcoord1.w > 0, the clip depth (z + 0.25) / 65535 vs_worldfx gets)
 * is tested in the shader against the world depth target, the hardware test's rule (a tie
 * fails). u_fxLight: xy = the world target's top left in frame pixels, zw = 1 / its size.
 */
SAMPLER2D(s_fxLightDepth, 0);
uniform vec4 u_fxLight;

// "precise": see water_common.sh Wc_Hash. Without it the noise can jump along the edge of a square of its grid.
float Cone_Hash(vec2 p)
{
	precise vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	precise float h = fract((p3.x + p3.y) * p3.z);
	return h;
}

float Cone_Noise(vec2 p, float period)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	f = f * f * (3.0 - 2.0 * f);
	precise vec2 j = i + 1.0;
	if (period > 0.0) {
		i -= floor(i / period) * period;
		j -= floor(j / period) * period;
	}
	float a = Cone_Hash(i);
	float b = Cone_Hash(vec2(j.x, i.y));
	float c = Cone_Hash(vec2(i.x, j.y));
	float d = Cone_Hash(j);
	return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float Cone_Alpha(vec2 p, vec2 offset, vec2 frag_xy)
{
	float s = clamp(p.y, 0.0, 1.0);
	float side = p.x / max(s, 0.02);
	float across = abs(side);
	float edge = 1.0 - smoothstep(0.30, 1.0, across);
	float core = 1.0 - smoothstep(0.0, 0.85, across);
	float lamp = smoothstep(0.0, 0.06, s);
	float fall = mix(1.0, 0.22, s);
	float pool = 1.0 - smoothstep(0.62, 1.0, s);
	vec2 dust = frag_xy - u_fxLight.xy + offset;
	// Reduce to the CPU's 4000 px tile before scaling to keep both sides of a wrap identical.
	dust -= floor(dust / 4000.0) * 4000.0;
	vec2 q0 = dust * 0.026;
	vec2 q1 = dust * 0.061 + vec2(5.2, 11.7);
	float haze = 0.62 + 0.38 * Cone_Noise(q0, 104.0) * (0.6 + 0.4 * Cone_Noise(q1, 244.0));
	vec2 cell = floor(q1 * 3.0);
	cell -= floor(cell / 732.0) * 732.0;
	float mote = smoothstep(0.93, 1.0, Cone_Hash(cell)) * 0.5;
	return edge * (0.55 + 0.45 * core) * lamp * fall * pool * (haze + mote * core);
}

float Soft_Cone_Alpha(vec2 p, float lamp, float len, vec2 frag_xy)
{
	float s = clamp(p.y, 0.0, 1.0);
	float across = abs(p.x / max(s, 0.02));
	float spread = exp(-2.4 * across * across) * (1.0 - smoothstep(0.55, 1.0, across));
	float rise = smoothstep(lamp * 0.65, lamp + 0.09, s);
	float t = clamp((s - lamp) / max(1.0 - lamp, 0.05), 0.0, 1.0);
	float fall = (1.0 - t) * (1.0 - t);
	float along = s * len * 0.032;
	float haze = 0.74 + 0.26 * Cone_Noise(vec2(p.x * 2.8 + frag_xy.x * 0.008, along + frag_xy.y * 0.008), 0.0);
	float mote = smoothstep(0.90, 1.0, Cone_Hash(floor(vec2(frag_xy.x * 0.35, frag_xy.y * 0.35)))) * 0.24;
	return spread * rise * fall * (haze + mote * (1.0 - smoothstep(0.0, 0.65, across)));
}

void main()
{
	if (u_fxLight.z > 0.0 && v_texcoord1.w > 0.0) {
		vec2 uv = (Grid_Px(gl_FragCoord.xy) - u_fxLight.xy) * u_fxLight.zw;
		if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
			if (!(v_texcoord1.w < texture2DLod(s_fxLightDepth, uv, 0.0).r)) {
				discard;
			}
		}
	}
	float kind = v_texcoord1.x;
	vec2 p = v_texcoord0;
	vec3 rgb = v_color0.rgb;
	float a = 1.0;
	float fw_u = abs(dFdx(v_texcoord0.x)) + abs(dFdy(v_texcoord0.x));

	if (kind < 0.5) {
		float d2 = dot(p, p);
		a = (d2 < 1.0) ? pow(max(1.0 - d2, 0.0), v_texcoord1.y) : 0.0;
	} else if (kind < 2.5) {
		float d2 = dot(p, p);
		float m = (kind < 1.5) ? d2 : sqrt(d2);
		float w = 1.0 - abs(m - v_texcoord1.y) / max(v_texcoord1.z, 0.001);
		a = (d2 < 1.0 && w > 0.0) ? w * w : 0.0;
	} else if (kind < 3.5) {
		a = 1.0;
	} else if (kind < 4.5) {
		float len = v_texcoord1.z;
		float across = clamp((v_texcoord1.y - abs(p.x)) * Grid_Edge(v_texcoord1.y) + 0.5, 0.0, 1.0);
		float ends = clamp(p.y + 1.0, 0.0, 1.0) * clamp(len + 1.0 - p.y, 0.0, 1.0);
		a = across * ends;
	} else if (kind > 7.5) {
		float flags = v_texcoord1.y;
		float join_start = mod(floor(flags), 2.0);
		float join_end = mod(floor(flags * 0.5), 2.0);
		float is_snow = mod(floor(flags * 0.25), 2.0);
		float sun_ac = v_texcoord1.z;
		float aa = clamp(fw_u * 0.85, 0.03, 0.45);
		float body = 1.0 - smoothstep(1.0 - aa * 0.65, 1.0 + aa * 0.65, abs(p.x));
		float ends = 1.0;
		if (join_start < 0.5) {
			ends *= smoothstep(0.0, 0.14, p.y);
		}
		if (join_end < 0.5) {
			ends *= 1.0 - smoothstep(0.86, 1.0, p.y);
		}
		float u_sun = (sun_ac >= 0.0) ? p.x : -p.x;
		float sun_k = clamp(abs(sun_ac), 0.0, 1.0);
		float sh_wall = smoothstep(0.48, 0.88, u_sun) * (1.0 - smoothstep(0.90, 1.06, u_sun)) * sun_k;
		float rim = smoothstep(-1.06 - aa * 0.4, -0.86, u_sun) * (1.0 - smoothstep(-0.78, -0.50, u_sun)) * sun_k;
		float dark_a = body * (0.92 + sh_wall * 0.22);
		float rim_a = rim * (is_snow > 0.5 ? 0.22 : 0.11);
		vec3 rim_col = (is_snow > 0.5) ? vec3(0.84, 0.89, 0.96) : vec3(0.52, 0.45, 0.34);
		float total_a = clamp(dark_a + rim_a, 0.0, 1.0);
		rgb = mix(rgb * (1.0 - sh_wall * 0.28), rim_col, clamp(rim_a / max(dark_a + rim_a, 0.001), 0.0, 0.75));
		a = total_a * ends;
	} else if (kind > 6.5) {
		a = Soft_Cone_Alpha(p, v_texcoord1.y, v_texcoord1.z, Grid_Px(gl_FragCoord.xy));
	} else if (kind > 5.5) {
		a = Cone_Alpha(p, v_texcoord1.yz, Grid_Px(gl_FragCoord.xy));
	} else {
		vec2 r = max(v_texcoord1.yz, vec2(0.5, 0.5));
		vec2 q = p / r;
		float f = dot(q, q) - 1.0;
		float g = 2.0 * length(p / (r * r));
		a = clamp((0.5 - abs(f / max(g, 0.0001))) * Grid_Density() + 0.5, 0.0, 1.0);
	}

	a *= v_color0.a;
	if (a <= 0.002) {
		discard;
	}
	gl_FragColor = vec4(rgb * a, a);
}
