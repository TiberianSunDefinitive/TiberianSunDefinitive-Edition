$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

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
 *  6  point:   texcoord0 = offset in radii. A gaussian point of light (spores, motes, glints).
 *  7  soft streak: as 0, with a soft cross-section, a round head and a tapering tail (weather particles).
 *  8  wisp:    texcoord0 = offset in radii, y = solid core, z = noise seed, w = irregularity 0 .. 0.6.
 *              A soft blob with a ragged, noise-bent outline and a patchy density (dust, mist).
 *  9  bank:    as 8, for a mist or gas bank lying on the ground. Its code is the depth of the ground
 *              under the quad's centre; the ground is followed down the quad one unit per row, and the
 *              bank thins out softly where the world stands nearer than that ground (cliffs, raised
 *              ground, buildings, units) instead of being cut where the test fails.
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

float wx_hash(vec2 p)
{
	p = fract(p * vec2(123.34, 456.21));
	p += dot(p, p + 45.32);
	return fract(p.x * p.y);
}

float wx_noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(wx_hash(i), wx_hash(i + vec2(1.0, 0.0)), f.x),
	           mix(wx_hash(i + vec2(0.0, 1.0)), wx_hash(i + vec2(1.0, 1.0)), f.x), f.y);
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
	float rows = p.y / max(abs(dFdy(p.y)), 0.000001);
#endif
	float depth_fade = 1.0;
	if (code > 0.5 && u_wxDepth.z > 0.0) {
		vec2 at = floor(gl_FragCoord.xy) - u_wxDepth.xy;
		vec2 uv = (at + 0.5) * u_wxDepth.zw;
		if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0) {
			float buffer_z = texture2DLod(s_wxDepth, uv, 0.0).r;
#ifdef WEATHER_BANK
			if (kind > 8.5) {
				// The depth key falls by one per row down the frame, as the ground under the bank does.
				float ground = code - 1.0 - rows;
				depth_fade = smoothstep(-28.0, -4.0, buffer_z * 65535.0 - ground);
			} else
#endif
			if (!((code - 1.0 + 0.25) / 65535.0 < buffer_z)) {
				discard;
			}
		}
	}
	float a = 1.0;
	vec3 rgb = v_color0.rgb;
	float o = v_color0.a;

	float flash = 0.0;
	if (kind < 0.5) {
		float hw = v_texcoord1.y;
		float len = max(v_texcoord1.z, 1.0);
		float across = clamp(hw + 0.5 - abs(p.x), 0.0, 1.0);
		float along = clamp(p.y, 0.0, 1.0);
		float head = clamp(p.y * len + 0.5, 0.0, 1.0);
		float tail = clamp((1.0 - p.y) * len * 0.5, 0.0, 1.0);
		a = across * head * tail * mix(1.0, v_texcoord1.w, along);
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
	} else {
		vec2 q = p * 1.6 + vec2(v_texcoord1.z * 17.13, v_texcoord1.z * 5.71);
		float n = 0.6 * wx_noise(q) + 0.4 * wx_noise(q * 2.3 + 7.1);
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

	gl_FragColor = vec4(rgb * (a * max(o, flash)), o * a);
}
