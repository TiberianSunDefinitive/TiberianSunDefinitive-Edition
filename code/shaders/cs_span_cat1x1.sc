// SPAN live VQA upscaler, fused 1x1 concatenation convolution (conv_cat: 192 -> 48).
// Reads [f0, f_end, b1_out, b6_c1] directly without an intermediate copy. Dispatched with
// Z = 12 so each thread computes 4 output channels (2 packed FP16 uints).
#include "bgfx_compute.sh"

BUFFER_RO(s_f0, uint, 0);
BUFFER_RO(s_fend, uint, 1);
BUFFER_RO(s_b1, uint, 2);
BUFFER_RO(s_b6c1, uint, 3);
BUFFER_RO(s_weights, uint, 4);
BUFFER_WO(s_out, uint, 5);

// u_spanParams: x = width, y = height, z, w = unused
uniform vec4 u_spanParams;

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
	int gx = int(gl_GlobalInvocationID.x);
	int gy = int(gl_GlobalInvocationID.y);
	if (gx >= width || gy >= height) {
		return;
	}

	uint oq = gl_WorkGroupID.z; // 0..11 (4 output channels)
	uint pixBase = (uint(gy) * uint(width) + uint(gx)) * 24u;

	vec4 acc = vec4(
		spanUnpack2(s_weights[oq * 2u]),
		spanUnpack2(s_weights[oq * 2u + 1u])
	);

	// Layout: [oc=0..47][src=0..3][24 uints] => 96 uints per output channel.
	uint wBase0 = 24u + (oq * 4u + 0u) * 96u;
	uint wBase1 = wBase0 + 96u;
	uint wBase2 = wBase1 + 96u;
	uint wBase3 = wBase2 + 96u;

	for (uint p = 0u; p < 24u; p++) {
		vec2 v0 = spanUnpack2(s_f0[pixBase + p]);
		acc.x += dot(v0, spanUnpack2(s_weights[wBase0 + p]));
		acc.y += dot(v0, spanUnpack2(s_weights[wBase1 + p]));
		acc.z += dot(v0, spanUnpack2(s_weights[wBase2 + p]));
		acc.w += dot(v0, spanUnpack2(s_weights[wBase3 + p]));

		vec2 v1 = spanUnpack2(s_fend[pixBase + p]);
		uint p1 = p + 24u;
		acc.x += dot(v1, spanUnpack2(s_weights[wBase0 + p1]));
		acc.y += dot(v1, spanUnpack2(s_weights[wBase1 + p1]));
		acc.z += dot(v1, spanUnpack2(s_weights[wBase2 + p1]));
		acc.w += dot(v1, spanUnpack2(s_weights[wBase3 + p1]));

		vec2 v2 = spanUnpack2(s_b1[pixBase + p]);
		uint p2 = p + 48u;
		acc.x += dot(v2, spanUnpack2(s_weights[wBase0 + p2]));
		acc.y += dot(v2, spanUnpack2(s_weights[wBase1 + p2]));
		acc.z += dot(v2, spanUnpack2(s_weights[wBase2 + p2]));
		acc.w += dot(v2, spanUnpack2(s_weights[wBase3 + p2]));

		vec2 v3 = spanUnpack2(s_b6c1[pixBase + p]);
		uint p3 = p + 72u;
		acc.x += dot(v3, spanUnpack2(s_weights[wBase0 + p3]));
		acc.y += dot(v3, spanUnpack2(s_weights[wBase1 + p3]));
		acc.z += dot(v3, spanUnpack2(s_weights[wBase2 + p3]));
		acc.w += dot(v3, spanUnpack2(s_weights[wBase3 + p3]));
	}

	uint outOff = pixBase + oq * 2u;
	s_out[outOff] = spanPack2(acc.xy);
	s_out[outOff + 1u] = spanPack2(acc.zw);
}
