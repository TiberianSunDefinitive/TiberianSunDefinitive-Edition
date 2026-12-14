$input v_color0, v_texcoord0

#include <bgfx_shader.sh>
#include "ws_common.sh"

/*
 * Experimental scaler of the camera zoom (worldfilter.h): HQ2x and HQ4x, the libretro slang-shaders
 * edge-smoothing/hqx pass1 (the pattern of the 3x3 around the texel) fused into pass2 (the blend
 * weights from the look-up table) for the texel under the pixel. The table (thirdparty/hqx/hq2x.png
 * or hq4x.png, gpupost.cpp) is on stage 1. Each screen pixel takes the HQx sub-pixel under its
 * centre, so the HQx image is shown unresampled only at a whole zoom that is a multiple of the
 * factor (HQ2x at 2x and 4x, HQ4x at 4x); between, sub-pixels repeat unevenly. The interface rule
 * and the uniforms are those of ws_common.sh; u_wsParam.x is the factor (2 or 4).
 *
 * Copyright (C) 2003 Maxim Stepin ( maxst@hiend3d.com )
 *
 * Copyright (C) 2010 Cameron Zemek ( grom@zeminvaders.net )
 *
 * Copyright (C) 2014 Jules Blok ( jules@aerix.nl )
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the
 * GNU Lesser General Public License as published by the Free Software Foundation; either version
 * 2.1 of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
 * without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See
 * the GNU Lesser General Public License for more details (thirdparty/licenses/hqx.txt).
 */
SAMPLER2D(s_lut, 1);

vec3 toYuv(vec3 c)
{
	return vec3(dot(c, vec3(0.299, 0.587, 0.114)), dot(c, vec3(-0.169, -0.331, 0.5)), dot(c, vec3(0.5, -0.419, -0.081)));
}

float hqDiff(vec3 a, vec3 b)
{
	vec3 d = abs(a - b);
	return (d.x > 48.0 / 255.0 || d.y > 7.0 / 255.0 || d.z > 6.0 / 255.0) ? 1.0 : 0.0;
}

void main()
{
	if (wsCovered(gl_FragCoord.xy) > 0.0) {
		discard;
	}
	vec2 p = wsPos(gl_FragCoord.xy);
	vec2 o = floor(p);
	vec3 E = wsFetch(o).rgb;
	vec2 fp = p - o;
	float scale = u_wsParam.x > 3.0 ? 4.0 : 2.0;

	vec3 w1 = toYuv(wsTap(o + vec2(-1.0, -1.0), E));
	vec3 w2 = toYuv(wsTap(o + vec2( 0.0, -1.0), E));
	vec3 w3 = toYuv(wsTap(o + vec2( 1.0, -1.0), E));
	vec3 w4 = toYuv(wsTap(o + vec2(-1.0,  0.0), E));
	vec3 w5 = toYuv(E);
	vec3 w6 = toYuv(wsTap(o + vec2( 1.0,  0.0), E));
	vec3 w7 = toYuv(wsTap(o + vec2(-1.0,  1.0), E));
	vec3 w8 = toYuv(wsTap(o + vec2( 0.0,  1.0), E));
	vec3 w9 = toYuv(wsTap(o + vec2( 1.0,  1.0), E));

	float ix = hqDiff(w5, w1) + 2.0 * hqDiff(w5, w2) + 4.0 * hqDiff(w5, w3) + 8.0 * hqDiff(w5, w4)
		+ 16.0 * hqDiff(w5, w6) + 32.0 * hqDiff(w5, w7) + 64.0 * hqDiff(w5, w8) + 128.0 * hqDiff(w5, w9);
	float iy = hqDiff(w4, w2) + 2.0 * hqDiff(w2, w6) + 4.0 * hqDiff(w8, w4) + 8.0 * hqDiff(w6, w8);

	vec2 quad = sign(fp - 0.5);
	vec3 p1 = E;
	vec3 p2 = wsTap(o + quad, E);
	vec3 p3 = wsTap(o + vec2(quad.x, 0.0), E);
	vec3 p4 = wsTap(o + vec2(0.0, quad.y), E);

	vec2 sub = min(floor(fp * scale), vec2_splat(scale - 1.0));
	vec2 index = vec2(ix, iy * scale * scale + sub.x + sub.y * scale);
	vec4 weights = texture2DLod(s_lut, (index + 0.5) / vec2(256.0, 16.0 * scale * scale), 0.0);
	weights /= max(dot(weights, vec4(1.0, 1.0, 1.0, 1.0)), 1.0e-5);
	vec3 res = weights.x * p1 + weights.y * p2 + weights.z * p3 + weights.w * p4;

	gl_FragColor = wsOut(res);
}
