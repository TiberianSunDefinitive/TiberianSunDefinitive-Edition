$input v_color0, v_texcoord0

#include <bgfx_shader.sh>

/*
 * Sharp bilinear present (bgfxbackend.cpp Backend_Submit_Present, ScaleMode=PixelArt at a
 * non-integer output scale), camera zoom at a fractional factor (Submit_Tactical_Zoom), 3x/4x->1x
 * world box downsample (u_zoomHd.x < -0.5), and scene-lighting-preserving native HD tactical zoom
 * resolve (u_zoomHd.x > 0.5).
 *
 * u_sharp        x,y source size in texels, z,w output pixels per source texel (clamped to >= 1)
 * u_sharpClamp   x,y min and z,w max texture coordinate of the taps, at texel centres; z <= x
 *                takes the whole texture (the camera zoom keeps its taps inside the shown view)
 * u_zoomHd       x: 0 normal sharp bilinear, -1 3x3/4x4 box downsample, +1 HD zoom resolve;
 *                y: tap offset in HD texels when x < -0.5 (2/3 for 3x3, 1 for 4x4; <= 0.01 -> 1),
 *                   1 for UI coverage in s_tex.a (x > 0.5), negative glide strength (x = 0);
 *                z,w: scale mapping scene UV -> world UV (fw / world_w, fh / world_h)
 * u_zoomHdScale  x,y: bias mapping scene UV -> world UV;
 *                z: 1 when HDR10 world-mask alpha output is needed (else alpha 1);
 *                w: 1 when non-HD sharp bilinear must propagate conservative 2x2 UI alpha coverage
 *                   from s_tex.a (else alpha 1)
 */
SAMPLER2D(s_tex, 0);
SAMPLER2D(s_zoomWorldHd, 1);
SAMPLER2D(s_zoomWorld1x, 2);
uniform vec4 u_sharp;
uniform vec4 u_sharpClamp;
uniform vec4 u_zoomHd;
uniform vec4 u_zoomHdScale;

// The two inner weights of a cubic on each axis share a bilinear tap. Take the negative lobes
// along the axes only, with their weight taken back at the centre so a flat colour stays flat.
// A steep slope keeps fine texture through the last half-texel phases. The correction limit
// bounds ringing along hard silhouettes. Leave interface pixels to the ordinary sharp sample.
vec3 Glide_Colour(vec2 base, vec2 t, vec4 standard)
{
	vec2 wing = 1.5 * t * (1.0 - t);
	vec2 part = (t * t * (3.0 - 2.0 * t) + wing * (1.0 - t)) / (1.0 + wing);
	vec2 mid = (base - 0.5 + part) / u_sharp.xy;
	vec2 lo = (base - 1.5) / u_sharp.xy;
	vec2 hi = (base + 1.5) / u_sharp.xy;
	vec4 c = texture2D(s_tex, clamp(mid, u_sharpClamp.xy, u_sharpClamp.zw));
	vec4 l = texture2D(s_tex, clamp(vec2(lo.x, mid.y), u_sharpClamp.xy, u_sharpClamp.zw));
	vec4 r = texture2D(s_tex, clamp(vec2(hi.x, mid.y), u_sharpClamp.xy, u_sharpClamp.zw));
	vec4 u = texture2D(s_tex, clamp(vec2(mid.x, lo.y), u_sharpClamp.xy, u_sharpClamp.zw));
	vec4 d = texture2D(s_tex, clamp(vec2(mid.x, hi.y), u_sharpClamp.xy, u_sharpClamp.zw));
	if (max(standard.a, c.a) + l.a + r.a + u.a + d.a > 0.0) {
		return standard.rgb;
	}
	vec3 detail = wing.x * (c.rgb - mix(l.rgb, r.rgb, t.x)) + wing.y * (c.rgb - mix(u.rgb, d.rgb, t.y));
	return c.rgb + clamp(detail, -0.05, 0.05);
}


void main()
{
	if (u_zoomHd.x < -0.5) {
		float tap = (u_zoomHd.y > 0.01) ? u_zoomHd.y : 1.0;
		vec2 d = tap / max(u_sharp.xy, vec2(1.0, 1.0));
		vec4 c0 = texture2D(s_tex, v_texcoord0 + vec2(-d.x, -d.y));
		vec4 c1 = texture2D(s_tex, v_texcoord0 + vec2( d.x, -d.y));
		vec4 c2 = texture2D(s_tex, v_texcoord0 + vec2(-d.x,  d.y));
		vec4 c3 = texture2D(s_tex, v_texcoord0 + vec2( d.x,  d.y));
		gl_FragColor = (c0 + c1 + c2 + c3) * 0.25;
		return;
	}

	vec2 size = u_sharp.xy;
	vec2 scale = max(u_sharp.zw, vec2(1.0, 1.0));
	// Measured from texel centres, so base is the border between two texels and f = 0.5 sits on it.
	vec2 pos = v_texcoord0 * size + 0.5;
	vec2 base = floor(pos);
	vec2 f = clamp((pos - base - 0.5) * scale + 0.5, 0.0, 1.0);
	vec2 uv = (base + f - 0.5) / size;
	vec2 lin_uv = v_texcoord0;
	if (u_sharpClamp.z > u_sharpClamp.x) {
		uv = clamp(uv, u_sharpClamp.xy, u_sharpClamp.zw);
		lin_uv = clamp(lin_uv, u_sharpClamp.xy, u_sharpClamp.zw);
	}
	vec4 c = texture2D(s_tex, uv);

	if (u_zoomHd.x > 0.5) {
		vec2 wuv_raw = v_texcoord0 * u_zoomHd.zw + u_zoomHdScale.xy;
		if (wuv_raw.x >= 0.0 && wuv_raw.x <= 1.0 && wuv_raw.y >= 0.0 && wuv_raw.y <= 1.0) {
			vec4 s_bi = texture2D(s_tex, lin_uv);
			vec2 wuv = clamp(lin_uv * u_zoomHd.zw + u_zoomHdScale.xy, vec2(0.0, 0.0), vec2(1.0, 1.0));
			bool near_ui = (u_zoomHd.y > 0.5) && (max(s_bi.a, c.a) > 0.001);
			vec4 high = texture2D(s_zoomWorldHd, wuv);
			vec3 whd = high.rgb;
			vec3 s_lin = c.rgb;
			vec3 w1 = texture2D(s_zoomWorld1x, clamp(uv * u_zoomHd.zw + u_zoomHdScale.xy, vec2(0.0, 0.0), vec2(1.0, 1.0))).rgb;
			if (!near_ui) {
				// Light from those of the four nearest 1x pixels that show this pixel's surface. A plain blend
				// mixes the light of a unit into the ground beside it, which draws a line round every edge.
				vec2 at = lin_uv * size - 0.5;
				vec2 low_at = floor(at);
				vec2 part = at - low_at;
				float total = 0.0;
				s_lin = vec3(0.0, 0.0, 0.0);
				w1 = vec3(0.0, 0.0, 0.0);
				for (int k = 0; k < 4; ++k) {
					vec2 corner = vec2(mod(float(k), 2.0), step(1.5, float(k)));
					vec2 tap_uv = (low_at + corner + 0.5) / size;
					if (u_sharpClamp.z > u_sharpClamp.x) {
						tap_uv = clamp(tap_uv, u_sharpClamp.xy, u_sharpClamp.zw);
					}
					vec4 seen = texture2DLod(s_tex, tap_uv, 0.0);
					vec4 low = texture2DLod(s_zoomWorld1x, clamp(tap_uv * u_zoomHd.zw + u_zoomHdScale.xy, vec2(0.0, 0.0), vec2(1.0, 1.0)), 0.0);
					vec4 off = high - low;
					vec2 near_by = mix(vec2(1.0, 1.0) - part, part, corner);
					float weight = (near_by.x * near_by.y + 0.02) / (dot(off, off) + 0.002);
					weight *= (u_zoomHd.y > 0.5 && seen.a > 0.01) ? 0.0 : 1.0;	// Not from the interface.
					s_lin += seen.rgb * weight;
					w1 += low.rgb * weight;
					total += weight;
				}
				s_lin /= max(total, 1.0e-6);
				w1 /= max(total, 1.0e-6);
			}

			vec3 w1_safe = max(w1, vec3(1.0e-4, 1.0e-4, 1.0e-4));
			vec3 g_dark = mix(vec3(1.0, 1.0, 1.0), s_lin / w1_safe, step(vec3(1.0e-4, 1.0e-4, 1.0e-4), w1));
			vec3 g_bright = min((s_lin + 0.04) / (w1 + 0.04), vec3(2.0, 2.0, 2.0));
			vec3 g = mix(g_dark, g_bright, step(w1, s_lin));
			// What the capped gain leaves over is laid into the headroom. Added flat it washes bright detail out, left out it blackens every edge.
			vec3 lit = min(whd * g, vec3(1.0, 1.0, 1.0));
			vec3 rest = clamp((s_lin - w1 * g) / max(vec3(1.0, 1.0, 1.0) - w1 * g, vec3(1.0e-3, 1.0e-3, 1.0e-3)), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
			vec3 lit_hd = lit + rest * (vec3(1.0, 1.0, 1.0) - lit);

			float ui_cov = (u_zoomHd.y > 0.5) ? clamp(c.a, 0.0, 1.0) : 0.0;
			vec3 out_rgb = mix(lit_hd, c.rgb, ui_cov);
			float out_a = (u_zoomHdScale.z > 0.5) ? ui_cov : 1.0;
			gl_FragColor = vec4(out_rgb, out_a);
			return;
		}
	}

	if (u_zoomHd.y < 0.0) {
		c.rgb = mix(c.rgb, Glide_Colour(base, pos - base, c), -u_zoomHd.y);
	}

	float out_a = (u_zoomHdScale.w < -0.5) ? c.a : 1.0;
	if (u_zoomHdScale.w > 0.5) {
		// Propagate conservative UI alpha coverage across the contributing 2x2 source
		// neighborhood of the sharp-bilinear footprint so mixed world/UI border pixels
		// never receive alpha == 0 and suffer AA/CAS blur or HDR10 highlight boost.
		vec2 uv00 = (base + vec2(-0.5, -0.5)) / size;
		vec2 uv10 = (base + vec2( 0.5, -0.5)) / size;
		vec2 uv01 = (base + vec2(-0.5,  0.5)) / size;
		vec2 uv11 = (base + vec2( 0.5,  0.5)) / size;
		if (u_sharpClamp.z > u_sharpClamp.x) {
			uv00 = clamp(uv00, u_sharpClamp.xy, u_sharpClamp.zw);
			uv10 = clamp(uv10, u_sharpClamp.xy, u_sharpClamp.zw);
			uv01 = clamp(uv01, u_sharpClamp.xy, u_sharpClamp.zw);
			uv11 = clamp(uv11, u_sharpClamp.xy, u_sharpClamp.zw);
		}
		float w00 = step(1.0e-4, (1.0 - f.x) * (1.0 - f.y));
		float w10 = step(1.0e-4, f.x * (1.0 - f.y));
		float w01 = step(1.0e-4, (1.0 - f.x) * f.y);
		float w11 = step(1.0e-4, f.x * f.y);
		float a00 = texture2D(s_tex, uv00).a * w00;
		float a10 = texture2D(s_tex, uv10).a * w10;
		float a01 = texture2D(s_tex, uv01).a * w01;
		float a11 = texture2D(s_tex, uv11).a * w11;
		out_a = max(c.a, max(max(a00, a10), max(a01, a11)));
	}
	gl_FragColor = vec4(c.rgb, out_a);
}
