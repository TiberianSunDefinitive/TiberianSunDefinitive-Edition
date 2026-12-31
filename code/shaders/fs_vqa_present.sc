$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * Full-screen movie presentation and overlay composite (gpumovie.cpp, drawn with vs_glow).
 *
 * Modes (u_vqaPresent.z):
 *  -1  Direct premultiplied RGBA8 overlay pass-through (captions and skip-vote box).
 *   0  Sharp bilinear (crisp pixel edges at integer and non-integer display scales).
 *   1  4x4 Catmull-Rom with inner-2x2 anti-ringing clamp (smooth upscale without halos).
 *
 * u_vqaPresent  x,y source size in texels, z mode (-1, 0, 1), w unused
 * u_vqaScan     x,y output pixels per source texel, z optional scanline strength (0..0.35), w unused
 */
SAMPLER2D(s_vqaColor, 0);
uniform vec4 u_vqaPresent;
uniform vec4 u_vqaScan;

vec3 sampleTexel(vec2 t, vec2 size)
{
	vec2 c = clamp(t, vec2(0.0, 0.0), size - vec2(1.0, 1.0));
	return texture2DLod(s_vqaColor, (c + vec2(0.5, 0.5)) / size, 0.0).rgb;
}

vec3 catmullRow(float x0, float y, vec4 wx, vec2 size)
{
	return wx.x * sampleTexel(vec2(x0 - 1.0, y), size)
		+ wx.y * sampleTexel(vec2(x0, y), size)
		+ wx.z * sampleTexel(vec2(x0 + 1.0, y), size)
		+ wx.w * sampleTexel(vec2(x0 + 2.0, y), size);
}

void main()
{
	if (u_vqaPresent.z < -0.5) {
		gl_FragColor = texture2D(s_vqaColor, v_texcoord0);
		return;
	}

	vec2 size = max(u_vqaPresent.xy, vec2(1.0, 1.0));
	vec3 res;

	if (u_vqaPresent.z < 0.5) {
		vec2 scale = max(u_vqaScan.xy, vec2(1.0, 1.0));
		vec2 pos = v_texcoord0 * size + vec2(0.5, 0.5);
		vec2 base = floor(pos);
		vec2 f = clamp((pos - base - vec2(0.5, 0.5)) * scale + vec2(0.5, 0.5), 0.0, 1.0);
		vec2 halfTexel = vec2(0.5, 0.5) / size;
		vec2 uv = clamp((base + f - vec2(0.5, 0.5)) / size, halfTexel, vec2(1.0, 1.0) - halfTexel);
		res = texture2DLod(s_vqaColor, uv, 0.0).rgb;
	} else {
		vec2 p = v_texcoord0 * size - vec2(0.5, 0.5);
		vec2 i = floor(p);
		vec2 t = p - i;

		vec2 w0 = t * (-0.5 + t * (1.0 - 0.5 * t));
		vec2 w1 = 1.0 + t * t * (-2.5 + 1.5 * t);
		vec2 w2 = t * (0.5 + t * (2.0 - 1.5 * t));
		vec2 w3 = t * t * (-0.5 + 0.5 * t);

		vec4 wx = vec4(w0.x, w1.x, w2.x, w3.x);
		vec3 r0 = catmullRow(i.x, i.y - 1.0, wx, size);
		vec3 r1 = catmullRow(i.x, i.y, wx, size);
		vec3 r2 = catmullRow(i.x, i.y + 1.0, wx, size);
		vec3 r3 = catmullRow(i.x, i.y + 2.0, wx, size);
		res = w0.y * r0 + w1.y * r1 + w2.y * r2 + w3.y * r3;

		// Clamp Catmull-Rom overshoot to the inner 2x2 texel range to eliminate ringing halos.
		vec3 c00 = sampleTexel(i, size);
		vec3 c10 = sampleTexel(i + vec2(1.0, 0.0), size);
		vec3 c01 = sampleTexel(i + vec2(0.0, 1.0), size);
		vec3 c11 = sampleTexel(i + vec2(1.0, 1.0), size);
		vec3 lo = min(min(c00, c10), min(c01, c11));
		vec3 hi = max(max(c00, c10), max(c01, c11));
		res = clamp(res, lo, hi);
	}

	if (u_vqaScan.z > 0.001) {
		float wave = 0.5 - 0.5 * cos(v_texcoord0.y * size.y * 6.2831853);
		float mask = 1.0 - clamp(u_vqaScan.z, 0.0, 0.35) * wave;
		res *= mask;
	}

	gl_FragColor = vec4(clamp(res, 0.0, 1.0), 1.0);
}
