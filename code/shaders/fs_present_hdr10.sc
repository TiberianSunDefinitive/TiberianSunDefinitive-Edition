$input v_color0, v_texcoord0

#include <bgfx_shader.sh>

/*
 * HDR10 encode (bgfxbackend.cpp, Submit_Hdr10_Encode): the finished SDR frame, one texel per pixel, into
 * the R10G10B10A2 back buffer that bgfx gives the ST 2084 / BT.2020 colour space. sRGB is decoded, white is
 * placed at paper white, the primaries go from BT.709 to BT.2020 and the result is PQ coded. The frame's
 * alpha is the interface coverage (1 interface, 0 world); only the world part of a pixel whose brightest
 * linear channel passes the knee is raised towards the peak. code/hdrencode.h holds the same maths.
 *
 * On a present with a lightning flash, s_pre is the scene just before the flash was drawn and u_hdrMap takes
 * a window pixel to it: the pixel is lifted by the lesser of the ratio it had before the flash and the ratio
 * it has now (hdrencode.h Expand_Flashed), so what the flash itself brightens stays at paper white as in SDR,
 * and a pixel something darkened after the copy (the soft shroud) is never lifted by its brighter past.
 *
 * u_hdr      x paper white / 10000 nits, y peak / paper white (1: nothing is raised), z knee
 * u_hdrFlash x 1 on a present with a pre-flash copy; y 1 shows the copy instead ([Debug] HdrFlashShowCopy)
 * u_hdrMap   pre-flash copy uv = gl_FragCoord.xy * xz + yw
 */
SAMPLER2D(s_tex, 0);
SAMPLER2D(s_pre, 1);
uniform vec4 u_hdr;
uniform vec4 u_hdrFlash;
uniform vec4 u_hdrMap;

vec3 hdr_linear(vec3 s)
{
	return mix(pow((s + 0.055) / 1.055, vec3_splat(2.4)), s / 12.92, step(s, vec3_splat(0.04045)));
}

void main()
{
	vec4 c = texture2D(s_tex, v_texcoord0);
	vec3 s = clamp(c.rgb, 0.0, 1.0);
	vec3 lin = hdr_linear(s);

	float m = max(lin.r, max(lin.g, lin.b));
	float world = clamp(1.0 - c.a, 0.0, 1.0);
	float level;
	if (u_hdrFlash.x > 0.5) {
		vec2 uv = gl_FragCoord.xy * u_hdrMap.xz + u_hdrMap.yw;
		vec3 before = hdr_linear(clamp(texture2DLod(s_pre, uv, 0.0).rgb, 0.0, 1.0));
		float mb = min(max(before.r, max(before.g, before.b)), m);
		float tb = clamp((mb - u_hdr.z) / (1.0 - u_hdr.z), 0.0, 1.0);
		// m * (Expand(mb) / mb), written as m plus a lift that is exactly 0 where world == 0 (the interface), so
		// interface pixels take the same level as on a present without a flash (a ratio mb / mb is not exactly 1
		// on every GPU).
		level = max(m, min(m + m * world * (u_hdr.y - 1.0) * tb * tb / max(mb, 0.000001), max(u_hdr.y, 1.0)));
		if (u_hdrFlash.y > 0.5) {
			lin = before;
			m = max(before.r, max(before.g, before.b));
			level = m;
		}
	} else {
		float t = clamp((m - u_hdr.z) / (1.0 - u_hdr.z), 0.0, 1.0);
		level = m + world * (u_hdr.y - 1.0) * t * t;
	}
	lin = lin * (level / max(m, 0.000001));

	vec3 wide = vec3(
		dot(vec3(0.6274040, 0.3292820, 0.0433136), lin),
		dot(vec3(0.0690970, 0.9195400, 0.0113612), lin),
		dot(vec3(0.0163916, 0.0880132, 0.8955950), lin));

	vec3 y = clamp(wide * u_hdr.x, 0.0, 1.0);
	vec3 ym = pow(y, vec3_splat(0.1593017578125));
	vec3 pq = pow((0.8359375 + 18.8515625 * ym) / (1.0 + 18.6875 * ym), vec3_splat(78.84375));
	gl_FragColor = vec4(pq, 1.0);
}
