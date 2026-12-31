// SPAN live VQA upscaler, layer 0 (conv_1: 3 -> 48, 3x3 zero-padded).
// Normalizes the native-resolution input texture with (rgb - mean) * scale, runs the 3x3
// convolution with 10x10 shared-memory tiling, and writes 48 FP16 channels (24 packed uints)
// per pixel into the feature buffer.
#include "bgfx_compute.sh"

SAMPLER2D(s_inTex, 0);
BUFFER_RO(s_weights, uint, 1);
BUFFER_WO(s_out, uint, 2);

// u_spanParams: x = width, y = height, z = scale (255.0), w = unused
// u_spanMean:   x, y, z = RGB normalization mean, w = unused
uniform vec4 u_spanParams;
uniform vec4 u_spanMean;

SHARED vec4 s_inTile[100];

uint spanPack2(vec2 v)
{
#if BGFX_SHADER_LANGUAGE_GLSL
	return packHalf2x16(v);
#else
	return (f32tof16(v.y) << 16u) | f32tof16(v.x);
#endif
}

vec2 spanUnpack2(uint u)
{
#if BGFX_SHADER_LANGUAGE_GLSL
	return unpackHalf2x16(u);
#else
	return vec2(f16tof32(u & 0xffffu), f16tof32(u >> 16u));
#endif
}

NUM_THREADS(8, 8, 1)
void main()
{
	int width = int(u_spanParams.x + 0.5);
	int height = int(u_spanParams.y + 0.5);
	float scale = u_spanParams.z;
	vec3 meanRgb = u_spanMean.xyz;

	uint lx = gl_LocalInvocationID.x;
	uint ly = gl_LocalInvocationID.y;
	uint tid = ly * 8u + lx;
	int baseX = int(gl_WorkGroupID.x * 8u) - 1;
	int baseY = int(gl_WorkGroupID.y * 8u) - 1;

	for (uint idx = tid; idx < 100u; idx += 64u) {
		uint ty = (idx * 205u) >> 11u;
		uint tx = idx - ty * 10u;
		int sx = baseX + int(tx);
		int sy = baseY + int(ty);
		vec4 v = vec4(0.0, 0.0, 0.0, 0.0);
		if (sx >= 0 && sx < width && sy >= 0 && sy < height) {
			vec3 rgb = texelFetch(s_inTex, ivec2(sx, sy), 0).rgb;
			v = vec4((rgb - meanRgb) * scale, 0.0);
		}
		s_inTile[idx] = v;
	}
	barrier();

	int gx = int(gl_GlobalInvocationID.x);
	int gy = int(gl_GlobalInvocationID.y);
	if (gx >= width || gy >= height) {
		return;
	}

	uint outBase = (uint(gy) * uint(width) + uint(gx)) * 24u;
	uint row0 = ly * 10u + lx;
	uint row1 = row0 + 10u;
	uint row2 = row1 + 10u;

	vec4 p0 = s_inTile[row0];
	vec4 p1 = s_inTile[row0 + 1u];
	vec4 p2 = s_inTile[row0 + 2u];
	vec4 p3 = s_inTile[row1];
	vec4 p4 = s_inTile[row1 + 1u];
	vec4 p5 = s_inTile[row1 + 2u];
	vec4 p6 = s_inTile[row2];
	vec4 p7 = s_inTile[row2 + 1u];
	vec4 p8 = s_inTile[row2 + 2u];

	for (uint pair = 0u; pair < 24u; pair++) {
		vec2 bias2 = spanUnpack2(s_weights[pair]);
		float acc0 = bias2.x;
		float acc1 = bias2.y;

		uint w0 = 24u + (pair * 2u) * 18u;
		acc0 += dot(p0, vec4(spanUnpack2(s_weights[w0 +  0u]), spanUnpack2(s_weights[w0 +  1u])));
		acc0 += dot(p1, vec4(spanUnpack2(s_weights[w0 +  2u]), spanUnpack2(s_weights[w0 +  3u])));
		acc0 += dot(p2, vec4(spanUnpack2(s_weights[w0 +  4u]), spanUnpack2(s_weights[w0 +  5u])));
		acc0 += dot(p3, vec4(spanUnpack2(s_weights[w0 +  6u]), spanUnpack2(s_weights[w0 +  7u])));
		acc0 += dot(p4, vec4(spanUnpack2(s_weights[w0 +  8u]), spanUnpack2(s_weights[w0 +  9u])));
		acc0 += dot(p5, vec4(spanUnpack2(s_weights[w0 + 10u]), spanUnpack2(s_weights[w0 + 11u])));
		acc0 += dot(p6, vec4(spanUnpack2(s_weights[w0 + 12u]), spanUnpack2(s_weights[w0 + 13u])));
		acc0 += dot(p7, vec4(spanUnpack2(s_weights[w0 + 14u]), spanUnpack2(s_weights[w0 + 15u])));
		acc0 += dot(p8, vec4(spanUnpack2(s_weights[w0 + 16u]), spanUnpack2(s_weights[w0 + 17u])));

		uint w1 = w0 + 18u;
		acc1 += dot(p0, vec4(spanUnpack2(s_weights[w1 +  0u]), spanUnpack2(s_weights[w1 +  1u])));
		acc1 += dot(p1, vec4(spanUnpack2(s_weights[w1 +  2u]), spanUnpack2(s_weights[w1 +  3u])));
		acc1 += dot(p2, vec4(spanUnpack2(s_weights[w1 +  4u]), spanUnpack2(s_weights[w1 +  5u])));
		acc1 += dot(p3, vec4(spanUnpack2(s_weights[w1 +  6u]), spanUnpack2(s_weights[w1 +  7u])));
		acc1 += dot(p4, vec4(spanUnpack2(s_weights[w1 +  8u]), spanUnpack2(s_weights[w1 +  9u])));
		acc1 += dot(p5, vec4(spanUnpack2(s_weights[w1 + 10u]), spanUnpack2(s_weights[w1 + 11u])));
		acc1 += dot(p6, vec4(spanUnpack2(s_weights[w1 + 12u]), spanUnpack2(s_weights[w1 + 13u])));
		acc1 += dot(p7, vec4(spanUnpack2(s_weights[w1 + 14u]), spanUnpack2(s_weights[w1 + 15u])));
		acc1 += dot(p8, vec4(spanUnpack2(s_weights[w1 + 16u]), spanUnpack2(s_weights[w1 + 17u])));

		s_out[outBase + pair] = spanPack2(vec2(acc0, acc1));
	}
}
