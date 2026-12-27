$input v_color0, v_texcoord0

#include <bgfx_shader.sh>

/*
 * Sharp bilinear present (bgfxbackend.cpp Backend_Submit_Present, ScaleMode=PixelArt at a
 * non-integer output scale), camera zoom at a fractional factor (Submit_Tactical_Zoom), 4x->1x
 * world box downsample (u_zoomHd.x < -0.5), and scene-lighting-preserving native HD tactical zoom
 * resolve (u_zoomHd.x > 0.5).
 *
 * u_sharp        x,y source size in texels, z,w output pixels per source texel (clamped to >= 1)
 * u_sharpClamp   x,y min and z,w max texture coordinate of the taps, at texel centres; z <= x
 *                takes the whole texture (the camera zoom keeps its taps inside the shown view)
 * u_zoomHd       x: 0 normal sharp bilinear, -1 4x4 box downsample, +1 HD zoom resolve;
 *                y: 1 when UI alpha coverage is marked in s_tex.a;
 *                z,w: scale mapping scene UV -> world UV (fw / world_w, fh / world_h)
 * u_zoomHdScale  x,y: bias mapping scene UV -> world UV;
 *                z: 1 when HDR10 world-mask alpha output is needed (else alpha 1);
 *                w: unused
 */
SAMPLER2D(s_tex, 0);
SAMPLER2D(s_zoomWorldHd, 1);
SAMPLER2D(s_zoomWorld1x, 2);
uniform vec4 u_sharp;
uniform vec4 u_sharpClamp;
uniform vec4 u_zoomHd;
uniform vec4 u_zoomHdScale;

void main()
{
	if (u_zoomHd.x < -0.5) {
		vec2 d = 1.0 / max(u_sharp.xy, vec2(1.0, 1.0));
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
		vec2 wuv = v_texcoord0 * u_zoomHd.zw + u_zoomHdScale.xy;
		if (wuv.x >= 0.0 && wuv.x <= 1.0 && wuv.y >= 0.0 && wuv.y <= 1.0) {
			vec4 s_bi = texture2D(s_tex, lin_uv);
			bool near_ui = (u_zoomHd.y > 0.5) && (s_bi.a > 0.001);
			vec3 s_lin = near_ui ? c.rgb : s_bi.rgb;
			vec2 wuv_1x = near_ui ? clamp(uv * u_zoomHd.zw + u_zoomHdScale.xy, vec2(0.0, 0.0), vec2(1.0, 1.0)) : wuv;
			vec3 w1 = texture2D(s_zoomWorld1x, wuv_1x).rgb;
			vec3 whd = texture2D(s_zoomWorldHd, wuv).rgb;

			vec3 w1_safe = max(w1, vec3(1.0e-4, 1.0e-4, 1.0e-4));
			vec3 g_dark = mix(vec3(1.0, 1.0, 1.0), s_lin / w1_safe, step(vec3(1.0e-4, 1.0e-4, 1.0e-4), w1));
			vec3 g_bright = min((s_lin + 0.04) / (w1 + 0.04), vec3(2.0, 2.0, 2.0));
			vec3 g = mix(g_dark, g_bright, step(w1, s_lin));
			vec3 lit_hd = clamp(whd * g + (s_lin - w1 * g), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));

			float ui_cov = (u_zoomHd.y > 0.5) ? clamp(c.a, 0.0, 1.0) : 0.0;
			vec3 out_rgb = mix(lit_hd, c.rgb, ui_cov);
			float out_a = (u_zoomHdScale.z > 0.5) ? ui_cov : 1.0;
			gl_FragColor = vec4(out_rgb, out_a);
			return;
		}
	}

	gl_FragColor = vec4(c.rgb, 1.0);
}
