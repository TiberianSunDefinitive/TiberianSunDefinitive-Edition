$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * Native-resolution VQA restoration (gpumovie.cpp, drawn with vs_glow). Runs in two passes
 * selected by u_vqaPass.x:
 *   0  Optional RGB555 checkerboard de-dither + persistent-block-ID VPTR seam deblocking
 *      (smooths 4x2 / 4x4 block boundaries where adjacent persistent block IDs differ while
 *      leaving high-contrast text, HUD lines, and intra-block edges intact).
 *   1  3x3 contrast-adaptive sharpening (AMD FidelityFX CAS, MIT, Copyright (c) 2019 Advanced
 *      Micro Devices, Inc.; licence in thirdparty/licenses/fidelityfx-cas.txt) on the restored
 *      frame, so sharpening lifts real detail without amplifying block seams or dithering.
 *
 * u_vqaRestore  x,y block size in pixels (4x4 or 4x2), z deblock strength, w de-dither strength
 * u_vqaSize     x,y movie size in pixels, z edge protect cutoff, w de-dither max channel delta
 * u_vqaPass     x pass (0 restore, 1 CAS), y CAS sharpen strength (0..1), z,w unused
 */
SAMPLER2D(s_vqaFrame, 0);
SAMPLER2D(s_vqaBlockId, 1);
uniform vec4 u_vqaRestore;
uniform vec4 u_vqaSize;
uniform vec4 u_vqaPass;

float max3(vec3 v)
{
	return max(v.x, max(v.y, v.z));
}

float luma(vec3 c)
{
	return dot(c, vec3(0.299, 0.587, 0.114));
}

vec3 fetchPixel(ivec2 p, ivec2 maxP)
{
	ivec2 q = clamp(p, ivec2(0, 0), maxP);
	return texelFetch(s_vqaFrame, q, 0).rgb;
}

vec3 deditherAt(ivec2 p, ivec2 maxP, float strength, float thresh)
{
	vec3 c = fetchPixel(p, maxP);
	if (strength <= 0.001) {
		return c;
	}

	// Range-gated 3x3 tent [1 2 1; 2 4 2; 1 2 1]/16: exact null for 1x1 checkerboard and
	// 2x2 ordered Bayer RGB555 dithering (1 step = 1/31 ~ 0.0323) while leaving real edges
	// and fine text untouched (flat-top past 1 full step, zero weight past thresh).
	float lo = thresh * 0.56;
	float hi = thresh;

	vec3 acc = c * 4.0;
	float wsum = 4.0;

	vec3 q;
	float w;

	q = fetchPixel(p + ivec2(-1, -1), maxP); w = 1.0 * (1.0 - smoothstep(lo, hi, max3(abs(q - c)))); acc += q * w; wsum += w;
	q = fetchPixel(p + ivec2( 0, -1), maxP); w = 2.0 * (1.0 - smoothstep(lo, hi, max3(abs(q - c)))); acc += q * w; wsum += w;
	q = fetchPixel(p + ivec2( 1, -1), maxP); w = 1.0 * (1.0 - smoothstep(lo, hi, max3(abs(q - c)))); acc += q * w; wsum += w;
	q = fetchPixel(p + ivec2(-1,  0), maxP); w = 2.0 * (1.0 - smoothstep(lo, hi, max3(abs(q - c)))); acc += q * w; wsum += w;
	q = fetchPixel(p + ivec2( 1,  0), maxP); w = 2.0 * (1.0 - smoothstep(lo, hi, max3(abs(q - c)))); acc += q * w; wsum += w;
	q = fetchPixel(p + ivec2(-1,  1), maxP); w = 1.0 * (1.0 - smoothstep(lo, hi, max3(abs(q - c)))); acc += q * w; wsum += w;
	q = fetchPixel(p + ivec2( 0,  1), maxP); w = 2.0 * (1.0 - smoothstep(lo, hi, max3(abs(q - c)))); acc += q * w; wsum += w;
	q = fetchPixel(p + ivec2( 1,  1), maxP); w = 1.0 * (1.0 - smoothstep(lo, hi, max3(abs(q - c)))); acc += q * w; wsum += w;

	return mix(c, acc / wsum, strength);
}

bool blockIdDiffers(ivec2 b0, ivec2 b1)
{
	vec4 id0 = texelFetch(s_vqaBlockId, b0, 0);
	vec4 id1 = texelFetch(s_vqaBlockId, b1, 0);
	vec4 d = abs(id0 - id1);
	return max(max(d.x, d.y), max(d.z, d.w)) > 0.001;
}

vec3 applySeamDeblock(vec3 cur, ivec2 p, ivec2 maxP, ivec2 blockCoord, ivec2 maxBlock, ivec2 dir, float deblockStr, float edgeCut, float ddStr, float ddThresh)
{
	ivec2 adjBlock = clamp(blockCoord + dir, ivec2(0, 0), maxBlock);
	if (!blockIdDiffers(blockCoord, adjBlock)) {
		return cur;
	}

	vec3 cAdj = deditherAt(p + dir, maxP, ddStr, ddThresh);
	vec3 cIn = deditherAt(p - dir, maxP, ddStr, ddThresh);
	vec3 cAdjIn = deditherAt(p + dir * 2, maxP, ddStr, ddThresh);

	float seamDelta = max3(abs(cur - cAdj));
	float internalGrad = max(max3(abs(cur - cIn)), max3(abs(cAdj - cAdjIn)));

	float seamRatio = smoothstep(internalGrad * 0.75, internalGrad * 1.5 + 0.015, seamDelta);
	float edgeProtect = 1.0 - smoothstep(edgeCut * 0.35, edgeCut, seamDelta);
	float weight = seamRatio * edgeProtect * deblockStr;
	return mix(cur, mix(cur, cAdj, 0.375), weight);
}

void main()
{
	ivec2 maxP = ivec2(int(u_vqaSize.x) - 1, int(u_vqaSize.y) - 1);
	ivec2 p = clamp(ivec2(floor(gl_FragCoord.xy)), ivec2(0, 0), maxP);

	if (u_vqaPass.x > 0.5) {
		vec3 e = fetchPixel(p, maxP);
		float sharp = clamp(u_vqaPass.y, 0.0, 1.0);
		if (sharp <= 0.001) {
			gl_FragColor = vec4(e, 1.0);
			return;
		}
		vec3 a = fetchPixel(p + ivec2(-1, -1), maxP);
		vec3 b = fetchPixel(p + ivec2( 0, -1), maxP);
		vec3 c = fetchPixel(p + ivec2( 1, -1), maxP);
		vec3 d = fetchPixel(p + ivec2(-1,  0), maxP);
		vec3 f = fetchPixel(p + ivec2( 1,  0), maxP);
		vec3 g = fetchPixel(p + ivec2(-1,  1), maxP);
		vec3 h = fetchPixel(p + ivec2( 0,  1), maxP);
		vec3 i = fetchPixel(p + ivec2( 1,  1), maxP);

		vec3 mnCross = min(min(min(d, e), min(f, b)), h);
		vec3 mxCross = max(max(max(d, e), max(f, b)), h);
		vec3 mn2 = min(mnCross, min(min(a, c), min(g, i)));
		vec3 mx2 = max(mxCross, max(max(a, c), max(g, i)));
		vec3 mn = mnCross + mn2;
		vec3 mx = mxCross + mx2;

		// Contrast coring: avoid amplifying 1-step RGB555 quantization/dither noise (~0.032).
		float localSpan = max3(mx2 - mn2);
		float coring = smoothstep(0.055, 0.14, localSpan);

		// Guard against amplifying 1x1 isolated extrema / checkerboard dots.
		float le = luma(e);
		float vExt = step(1.0e-6, (luma(b) - le) * (luma(h) - le));
		float hExt = step(1.0e-6, (luma(d) - le) * (luma(f) - le));
		float chk = hExt * vExt;
		float dotGuard = (1.0 - 0.85 * chk) * (1.0 - 0.35 * max(hExt, vExt) * (1.0 - chk));

		vec3 amp = clamp(min(mn, vec3_splat(2.0) - mx) / max(mx, vec3_splat(1.0e-5)), 0.0, 1.0);
		amp = sqrt(amp);
		float peak = -1.0 / mix(8.0, 5.0, sharp);
		vec3 w = amp * (peak * coring * dotGuard);
		vec3 rcpWeight = 1.0 / (vec3_splat(1.0) + 4.0 * w);
		vec3 res = clamp((b * w + d * w + f * w + h * w + e) * rcpWeight, 0.0, 1.0);
		gl_FragColor = vec4(res, 1.0);
		return;
	}

	float deblockStr = u_vqaRestore.z;
	float ddStr = u_vqaRestore.w;
	float edgeCut = u_vqaSize.z;
	float ddThresh = u_vqaSize.w;

	vec3 color = deditherAt(p, maxP, ddStr, ddThresh);

	if (deblockStr > 0.001) {
		vec2 blockSizeF = max(u_vqaRestore.xy, vec2(1.0, 1.0));
		ivec2 blockSize = ivec2(int(blockSizeF.x), int(blockSizeF.y));
		ivec2 maxBlock = ivec2(floor(vec2(maxP) / blockSizeF));
		ivec2 blockCoord = ivec2(floor(vec2(p) / blockSizeF));
		ivec2 localPos = p - blockCoord * blockSize;

		if (localPos.x == 0 && p.x > 0) {
			color = applySeamDeblock(color, p, maxP, blockCoord, maxBlock, ivec2(-1, 0), deblockStr, edgeCut, ddStr, ddThresh);
		} else if (localPos.x == blockSize.x - 1 && p.x < maxP.x) {
			color = applySeamDeblock(color, p, maxP, blockCoord, maxBlock, ivec2(1, 0), deblockStr, edgeCut, ddStr, ddThresh);
		}

		if (localPos.y == 0 && p.y > 0) {
			color = applySeamDeblock(color, p, maxP, blockCoord, maxBlock, ivec2(0, -1), deblockStr, edgeCut, ddStr, ddThresh);
		} else if (localPos.y == blockSize.y - 1 && p.y < maxP.y) {
			color = applySeamDeblock(color, p, maxP, blockCoord, maxBlock, ivec2(0, 1), deblockStr, edgeCut, ddStr, ddThresh);
		}
	}

	gl_FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
