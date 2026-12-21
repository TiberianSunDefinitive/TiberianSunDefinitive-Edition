$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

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
 *               -v .. +v so width / v is the position across (-1 .. 1); y = the drifting haze's clock
 *               in seconds, z = the beam's length in pixels. Soft edges, brightest at the lamp and
 *               gone toward the pool, which takes over there.
 *  7  soft cone: a vehicle's headlight glow on the ground (tactical.cpp): as 6, but y = where the lamp
 *               sits along it (the apex lies behind the lamp, so the light has width where it starts).
 *               No edge and no dust: it fades out to the sides, rises softly at the lamp and is gone
 *               by the cone's end, the headlight pool taking over.
 *
 * LIGHT list (drawn on the scene target, which has no depth attachment): when u_fxLight.z > 0
 * a shape with a depth (v_texcoord1.w > 0, the clip depth (z + 0.25) / 65535 vs_worldfx gets)
 * is tested in the shader against the world depth target, the hardware test's rule (a tie
 * fails). u_fxLight: xy = the world target's top left in frame pixels, zw = 1 / its size.
 */
SAMPLER2D(s_fxLightDepth, 0);
uniform vec4 u_fxLight;

float Cone_Hash(vec2 p)
{
	return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

float Cone_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	f = f * f * (3.0 - 2.0 * f);
	float a = Cone_Hash(i);
	float b = Cone_Hash(i + vec2(1.0, 0.0));
	float c = Cone_Hash(i + vec2(0.0, 1.0));
	float d = Cone_Hash(i + vec2(1.0, 1.0));
	return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float Cone_Alpha(vec2 p, float clock, float len)
{
	float s = clamp(p.y, 0.0, 1.0);
	float side = p.x / max(s, 0.02);
	float across = abs(side);
	float edge = 1.0 - smoothstep(0.30, 1.0, across);
	float core = 1.0 - smoothstep(0.0, 0.85, across);
	float lamp = smoothstep(0.0, 0.06, s);
	float fall = mix(1.0, 0.22, s);
	float pool = 1.0 - smoothstep(0.62, 1.0, s);
	// Dust drifts down the beam and sways across it; the coarse layer is slow, the fine one quicker.
	float along = s * len * 0.025;
	vec2 q0 = vec2(side * 1.7 + clock * 0.05, along - clock * 0.22);
	vec2 q1 = vec2(side * 4.1 - clock * 0.09, along * 2.3 - clock * 0.41);
	float haze = 0.62 + 0.38 * Cone_Noise(q0) * (0.6 + 0.4 * Cone_Noise(q1));
	float mote = smoothstep(0.93, 1.0, Cone_Hash(floor(q1 * 3.0))) * 0.5;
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
	float haze = 0.74 + 0.26 * Cone_Noise(vec2(p.x * 2.8 + frag_xy.x * 0.008, along + frag_xy.y * 0.008));
	float mote = smoothstep(0.90, 1.0, Cone_Hash(floor(vec2(frag_xy.x * 0.35, frag_xy.y * 0.35)))) * 0.24;
	return spread * rise * fall * (haze + mote * (1.0 - smoothstep(0.0, 0.65, across)));
}

void main()
{
	if (u_fxLight.z > 0.0 && v_texcoord1.w > 0.0) {
		vec2 uv = (floor(gl_FragCoord.xy) - u_fxLight.xy + 0.5) * u_fxLight.zw;
		if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
			if (!(v_texcoord1.w < texture2DLod(s_fxLightDepth, uv, 0.0).r)) {
				discard;
			}
		}
	}
	float kind = v_texcoord1.x;
	vec2 p = v_texcoord0;
	float a = 1.0;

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
		float across = clamp(v_texcoord1.y + 0.5 - abs(p.x), 0.0, 1.0);
		float ends = clamp(p.y + 1.0, 0.0, 1.0) * clamp(len + 1.0 - p.y, 0.0, 1.0);
		a = across * ends;
	} else if (kind > 6.5) {
		a = Soft_Cone_Alpha(p, v_texcoord1.y, v_texcoord1.z, gl_FragCoord.xy);
	} else if (kind > 5.5) {
		a = Cone_Alpha(p, v_texcoord1.y, v_texcoord1.z);
	} else {
		vec2 r = max(v_texcoord1.yz, vec2(0.5, 0.5));
		vec2 q = p / r;
		float f = dot(q, q) - 1.0;
		float g = 2.0 * length(p / (r * r));
		a = clamp(1.0 - abs(f / max(g, 0.0001)), 0.0, 1.0);
	}

	a *= v_color0.a;
	if (a <= 0.002) {
		discard;
	}
	gl_FragColor = vec4(v_color0.rgb * a, a);
}
