// SPAN live VQA upscaler, generic 48 -> 48 3x3 zero-padded convolution (20 of 22 layers).
// Dispatched with Z = 3 so each workgroup computes 16 output channels using a 10x10x16
// (6.4 KB) shared-memory tile streamed across 3 input channel blocks.
// Activation modes (u_spanParams.w):
//   0  Linear (conv_2, upsampler.0)
//   1  Swish / SiLU: x * sigmoid(x) (SPAB c1, c2)
//   2  Fused SPAB gate: (c3 + skip) * (sigmoid(c3) - 0.5) (SPAB c3)
#include "bgfx_compute.sh"

BUFFER_RO(s_in, uint, 0);
BUFFER_RO(s_weights, uint, 1);
BUFFER_RO(s_skip, uint, 2);
BUFFER_WO(s_out, uint, 3);

// u_spanParams: x = width, y = height, z = unused, w = act_mode (0, 1, 2)
uniform vec4 u_spanParams;

SHARED vec4 s_tile[400];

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

vec4 swish4(vec4 x)
{
	return x / (vec4_splat(1.0) + exp(-clamp(x, vec4_splat(-40.0), vec4_splat(40.0))));
}

vec4 spab4(vec4 c3, vec4 skip)
{
	vec4 sig = vec4_splat(1.0) / (vec4_splat(1.0) + exp(-clamp(c3, vec4_splat(-40.0), vec4_splat(40.0))));
	return (c3 + skip) * (sig - vec4_splat(0.5));
}

vec4 loadWeight4(uint pos)
{
	return vec4(spanUnpack2(s_weights[pos]), spanUnpack2(s_weights[pos + 1u]));
}

NUM_THREADS(8, 8, 1)
void main()
{
	int width = int(u_spanParams.x + 0.5);
	int height = int(u_spanParams.y + 0.5);
	int actMode = int(u_spanParams.w + 0.5);

	uint lx = gl_LocalInvocationID.x;
	uint ly = gl_LocalInvocationID.y;
	uint tid = ly * 8u + lx;
	uint oz = gl_WorkGroupID.z;
	int baseX = int(gl_WorkGroupID.x * 8u) - 1;
	int baseY = int(gl_WorkGroupID.y * 8u) - 1;

	uint bBase = oz * 8u;
	vec4 o0 = vec4(spanUnpack2(s_weights[bBase + 0u]), spanUnpack2(s_weights[bBase + 1u]));
	vec4 o1 = vec4(spanUnpack2(s_weights[bBase + 2u]), spanUnpack2(s_weights[bBase + 3u]));
	vec4 o2 = vec4(spanUnpack2(s_weights[bBase + 4u]), spanUnpack2(s_weights[bBase + 5u]));
	vec4 o3 = vec4(spanUnpack2(s_weights[bBase + 6u]), spanUnpack2(s_weights[bBase + 7u]));

	// Layout: [oz=0..2][ic_blk=0..2][k=0..8][iq=0..3][oc_sub=0..15][2 uints]
	uint wPos = 24u + oz * 3456u;

	for (uint icBlk = 0u; icBlk < 3u; icBlk++) {
		uint icWordOff = icBlk * 8u;
		for (uint idx = tid; idx < 400u; idx += 64u) {
			uint pix = idx >> 2u;
			uint iq = idx & 3u;
			uint ty = (pix * 205u) >> 11u;
			uint tx = pix - ty * 10u;
			int sx = baseX + int(tx);
			int sy = baseY + int(ty);
			vec4 v = vec4(0.0, 0.0, 0.0, 0.0);
			if (sx >= 0 && sx < width && sy >= 0 && sy < height) {
				uint off = (uint(sy) * uint(width) + uint(sx)) * 24u + icWordOff + iq * 2u;
				v = vec4(spanUnpack2(s_in[off]), spanUnpack2(s_in[off + 1u]));
			}
			s_tile[idx] = v;
		}
		barrier();

		for (uint ky = 0u; ky < 3u; ky++) {
			uint rowPix = (ly + ky) * 10u + lx;
			for (uint kx = 0u; kx < 3u; kx++) {
				uint tileBase = (rowPix + kx) * 4u;
				for (uint iq = 0u; iq < 4u; iq++) {
					vec4 v = s_tile[tileBase + iq];

					o0.x += dot(v, loadWeight4(wPos +  0u));
					o0.y += dot(v, loadWeight4(wPos +  2u));
					o0.z += dot(v, loadWeight4(wPos +  4u));
					o0.w += dot(v, loadWeight4(wPos +  6u));

					o1.x += dot(v, loadWeight4(wPos +  8u));
					o1.y += dot(v, loadWeight4(wPos + 10u));
					o1.z += dot(v, loadWeight4(wPos + 12u));
					o1.w += dot(v, loadWeight4(wPos + 14u));

					o2.x += dot(v, loadWeight4(wPos + 16u));
					o2.y += dot(v, loadWeight4(wPos + 18u));
					o2.z += dot(v, loadWeight4(wPos + 20u));
					o2.w += dot(v, loadWeight4(wPos + 22u));

					o3.x += dot(v, loadWeight4(wPos + 24u));
					o3.y += dot(v, loadWeight4(wPos + 26u));
					o3.z += dot(v, loadWeight4(wPos + 28u));
					o3.w += dot(v, loadWeight4(wPos + 30u));

					wPos += 32u;
				}
			}
		}
		barrier();
	}

	int gx = int(gl_GlobalInvocationID.x);
	int gy = int(gl_GlobalInvocationID.y);
	if (gx >= width || gy >= height) {
		return;
	}

	uint outOff = (uint(gy) * uint(width) + uint(gx)) * 24u + oz * 8u;

	if (actMode == 1) {
		o0 = swish4(o0);
		o1 = swish4(o1);
		o2 = swish4(o2);
		o3 = swish4(o3);
	} else if (actMode == 2) {
		vec4 sk0 = vec4(spanUnpack2(s_skip[outOff + 0u]), spanUnpack2(s_skip[outOff + 1u]));
		vec4 sk1 = vec4(spanUnpack2(s_skip[outOff + 2u]), spanUnpack2(s_skip[outOff + 3u]));
		vec4 sk2 = vec4(spanUnpack2(s_skip[outOff + 4u]), spanUnpack2(s_skip[outOff + 5u]));
		vec4 sk3 = vec4(spanUnpack2(s_skip[outOff + 6u]), spanUnpack2(s_skip[outOff + 7u]));
		o0 = spab4(o0, sk0);
		o1 = spab4(o1, sk1);
		o2 = spab4(o2, sk2);
		o3 = spab4(o3, sk3);
	}

	s_out[outOff + 0u] = spanPack2(o0.xy);
	s_out[outOff + 1u] = spanPack2(o0.zw);
	s_out[outOff + 2u] = spanPack2(o1.xy);
	s_out[outOff + 3u] = spanPack2(o1.zw);
	s_out[outOff + 4u] = spanPack2(o2.xy);
	s_out[outOff + 5u] = spanPack2(o2.zw);
	s_out[outOff + 6u] = spanPack2(o3.xy);
	s_out[outOff + 7u] = spanPack2(o3.zw);
}
