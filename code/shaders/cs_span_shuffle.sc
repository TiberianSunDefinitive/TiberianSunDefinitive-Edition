// SPAN live VQA upscaler, final 4x DepthToSpace (CRD PixelShuffle) into RGBA8 storage texture.
// Each thread reads 48 FP16 channels (16 R, 16 G, 16 B) for one source pixel and stores its
// 4x4 high-resolution block into s_outTex (4*W x 4*H).
#include "bgfx_compute.sh"

BUFFER_RO(s_in, uint, 0);
IMAGE2D_WO(s_outTex, rgba8, 1);

// u_spanParams: x = src_width, y = src_height, z, w = unused
uniform vec4 u_spanParams;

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

	uint base = (uint(gy) * uint(width) + uint(gx)) * 24u;
	int ox = gx * 4;
	int oy = gy * 4;

	for (uint dy = 0u; dy < 4u; dy++) {
		uint rowPair = dy * 2u;
		vec2 r01 = spanUnpack2(s_in[base + rowPair]);
		vec2 g01 = spanUnpack2(s_in[base + 8u + rowPair]);
		vec2 b01 = spanUnpack2(s_in[base + 16u + rowPair]);

		vec2 r23 = spanUnpack2(s_in[base + rowPair + 1u]);
		vec2 g23 = spanUnpack2(s_in[base + 8u + rowPair + 1u]);
		vec2 b23 = spanUnpack2(s_in[base + 16u + rowPair + 1u]);

		int py = oy + int(dy);
		imageStore(s_outTex, ivec2(ox + 0, py), vec4(clamp(vec3(r01.x, g01.x, b01.x), vec3_splat(0.0), vec3_splat(1.0)), 1.0));
		imageStore(s_outTex, ivec2(ox + 1, py), vec4(clamp(vec3(r01.y, g01.y, b01.y), vec3_splat(0.0), vec3_splat(1.0)), 1.0));
		imageStore(s_outTex, ivec2(ox + 2, py), vec4(clamp(vec3(r23.x, g23.x, b23.x), vec3_splat(0.0), vec3_splat(1.0)), 1.0));
		imageStore(s_outTex, ivec2(ox + 3, py), vec4(clamp(vec3(r23.y, g23.y, b23.y), vec3_splat(0.0), vec3_splat(1.0)), 1.0));
	}
}
