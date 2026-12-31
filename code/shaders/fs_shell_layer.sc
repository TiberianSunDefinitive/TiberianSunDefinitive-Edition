$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * One quad of the holotable shell's 2D layers (gpushell.cpp, drawn with vs_glow), blended
 * ONE, INV_SRC_ALPHA. v_texcoord1.x picks the mode:
 *   0: a premultiplied texture, scaled by v_color0.a;
 *   1: a premultiplied colour (v_color0);
 *   2: the viewport scanlines (.scan): per 4 css units, 0-2 clear, 2-3 a ramp to black .2,
 *      3-4 black .2, at layer opacity .5 x v_color0.a; v_texcoord0.y runs 0..1 over
 *      v_texcoord1.y css units;
 *   3: an opaque texture (a video feed), scaled by v_color0.a;
 *   4: the same from an NV12 frame: s_slTex the luma (R8), s_slUv the Cb Cr pairs (RG8, half size),
 *      converted here (u_slInfo.z: 1 BT.709, 0 BT.601; u_slInfo.w: 1 full range, 0 limited);
 *   5: single-pass crossfade between premultiplied s_slTex (0) and s_slUv (1) by v_color0.a;
 *   6: archival silver-monochrome B&W card (s_slTex RGB) with optional scanlines (u_slInfo.z > 0.5, pitch u_slInfo.w);
 *   7: smooth elliptical radial gradient with sub-LSB IGN dither (u_slInfo = {aCenter, aMid, midStop, aEdge}).
 * Modes 3 and 4 draw a frame at the size it was decoded into a window that can be many times smaller
 * (decision 18): where a screen pixel covers more than about one texel, the texels under it are
 * averaged (a grid of bilinear taps across the pixel's footprint), so the picture does not alias.
 * u_slInfo.xy is the texture's size in texels. v_texcoord1.y sets the feed brightness.
 */
SAMPLER2D(s_slTex, 0);
SAMPLER2D(s_slUv, 1);

uniform vec4 u_slInfo;

// One bilinear tap of a feed: rgb for mode 3, y Cb Cr (0..1 as stored) for mode 4. (One return per function:
// fxc takes an early return for a path that leaves the result unset.)
vec3 feedTap(vec2 uv, bool yuv)
{
	vec3 rgb = texture2DLod(s_slTex, uv, 0.0).rgb;
	vec2 cbcr = texture2DLod(s_slUv, uv, 0.0).rg;
	return yuv ? vec3(rgb.x, cbcr) : rgb;
}

// The feed averaged over this pixel's footprint (fw: fwidth of the texture coordinates): up to 8 x 8 taps,
// each about two texels apart; one tap where a pixel covers no more than about a texel.
vec3 feedSample(vec2 uv, vec2 fw, bool yuv)
{
	vec2 texels = fw * u_slInfo.xy;
	float most = max(texels.x, texels.y);
	float n = most <= 1.25 ? 1.0 : min(8.0, ceil(most * 0.5));
	vec2 stepUv = fw / n;
	vec3 sum = vec3_splat(0.0);
	for (int j = 0; j < 8; j++) {
		if (float(j) >= n) break;
		for (int i = 0; i < 8; i++) {
			if (float(i) >= n) break;
			sum += feedTap(uv + (vec2(float(i), float(j)) + 0.5 - 0.5 * n) * stepUv, yuv);
		}
	}
	return sum / (n * n);
}

vec3 yuvToRgb(vec3 c)
{
	float full = u_slInfo.w;
	float y = mix((c.x * 255.0 - 16.0) / 219.0, c.x, full);
	vec2 uv = mix((c.yz * 255.0 - 128.0) / 224.0, c.yz - 128.0 / 255.0, full);
	vec3 r709 = vec3(y + 1.5748 * uv.y, y - 0.187324 * uv.x - 0.468124 * uv.y, y + 1.8556 * uv.x);
	vec3 r601 = vec3(y + 1.402 * uv.y, y - 0.344136 * uv.x - 0.714136 * uv.y, y + 1.772 * uv.x);
	return clamp(mix(r601, r709, u_slInfo.z), 0.0, 1.0);
}

void main()
{
	float mode = v_texcoord1.x;
	// Taken here, outside any branch: how far the texture coordinates move from one pixel to the next.
	vec2 fw = fwidth(v_texcoord0);
	vec4 c = texture2D(s_slTex, v_texcoord0);
	float y = v_texcoord0.y * v_texcoord1.y;
	float m = y - 4.0 * floor(y / 4.0);
	float scan = m < 2.0 ? 0.0 : (m < 3.0 ? (m - 2.0) * 0.2 : 0.2);
	vec4 o = c * v_color0.a;
	if (mode > 0.5) o = v_color0;
	if (mode > 1.5) o = vec4(0.0, 0.0, 0.0, scan * 0.5 * v_color0.a);
	if (mode > 2.5 && mode < 4.5) {
		bool yuv = mode > 3.5;
		vec3 f = feedSample(v_texcoord0, fw, yuv);
		if (yuv) f = yuvToRgb(f);
		f *= v_texcoord1.y;
		o = vec4(f, 1.0) * v_color0.a;
	}
	if (mode > 4.5 && mode < 5.5) {
		o = mix(c, texture2D(s_slUv, v_texcoord0), v_color0.a);
	}
	if (mode > 5.5 && mode < 6.5) {
		vec3 f = feedSample(v_texcoord0, fw, false);
		float l = dot(f, vec3(0.299, 0.587, 0.114));
		float v = clamp(pow(max(l, 0.0), 0.90) * 0.965 + 0.02, 0.0, 1.0);
		vec3 mono = vec3(v, v, v * 0.969);
		if (u_slInfo.z > 0.5) {
			float pitch = max(u_slInfo.w, 2.0);
			if (fract(gl_FragCoord.y / pitch) >= 0.625) mono *= 0.80;
		}
		o = vec4(mono, 1.0) * v_color0.a;
	}
	if (mode > 6.5) {
		vec2 rp = v_texcoord0 * 2.0 - 1.0;
		float r = length(rp);
		float ms = clamp(u_slInfo.z, 0.001, 0.999);
		float aIn = mix(u_slInfo.x, u_slInfo.y, clamp(r / ms, 0.0, 1.0));
		float aOut = mix(u_slInfo.y, u_slInfo.w, clamp((r - ms) / (1.0 - ms), 0.0, 1.0));
		float ra = r >= 1.0 ? 0.0 : (r <= ms ? aIn : aOut);
		float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5;
		float fa = ra <= 0.0 ? 0.0 : clamp(ra * v_color0.a + ign * (0.9 / 255.0), 0.0, 1.0);
		o = vec4(v_color0.rgb * fa, fa);
	}
	gl_FragColor = o;
}
