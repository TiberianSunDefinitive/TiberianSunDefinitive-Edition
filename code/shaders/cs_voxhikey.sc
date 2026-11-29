// Smooth vehicles, pass 1 (code/gpuvoxel.cpp): as cs_voxkey, at the scale S into the hi scratch; each
// voxel puts its walk key on its 2S x S pixels, the largest key wins.
#include "bgfx_compute.sh"

BUFFER_RO(s_vox, uint, 0);
BUFFER_RO(s_inst, uint, 1);
BUFFER_RW(s_key, uint, 2);

// x first instance, y voxels in the section, z hi scratch width, w scale (all whole numbers).
uniform vec4 u_voxParams;

#include "voxgpuhi_common.sh"

NUM_THREADS(64, 1, 1)
void main()
{
	uint v = gl_GlobalInvocationID.x;
	uint count = uint(u_voxParams.y + 0.5);
	if (v < count) {
		uint ib = (uint(u_voxParams.x + 0.5) + gl_GlobalInvocationID.y) * VOXGPU_INST_WORDS;
		uint scale = uint(u_voxParams.w + 0.5);
		uint sw = uint(u_voxParams.z + 0.5);
		uint key;
		uint w1;
		int ax0;
		int ay0;
		uint aw;
		uint ah;
		uint sx;
		uint sy;
		if (Vox_Hi_Splat(v, ib, scale, key, w1, ax0, ay0, aw, ah, sx, sy)) {
			for (uint dy = 0u; dy < scale; dy++) {
				int ay = ay0 + int(dy);
				if (ay >= 0 && uint(ay) < ah) {
					for (uint dx = 0u; dx < scale * 2u; dx++) {
						int ax = ax0 + int(dx);
						if (ax >= 0 && uint(ax) < aw) {
							atomicMax(s_key[(sy + uint(ay)) * sw + sx + uint(ax)], key);
						}
					}
				}
			}
		}
	}
}
