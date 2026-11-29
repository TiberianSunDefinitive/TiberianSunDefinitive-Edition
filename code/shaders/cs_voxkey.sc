// GPU voxels, pass 1 (code/gpuvoxel.cpp): every voxel of one section, for each drawn instance of
// it, puts its walk key on the two scratch pixels the CPU drawer would write. The largest key
// wins, as the CPU's last write does.
#include "bgfx_compute.sh"

BUFFER_RO(s_vox, uint, 0);
BUFFER_RO(s_inst, uint, 1);
BUFFER_RW(s_key, uint, 2);

// x first instance, y voxels in the section, z scratch width (all whole numbers).
uniform vec4 u_voxParams;

#include "voxgpu_common.sh"

NUM_THREADS(64, 1, 1)
void main()
{
	uint v = gl_GlobalInvocationID.x;
	uint count = uint(u_voxParams.y + 0.5);
	if (v < count) {
		uint ib = (uint(u_voxParams.x + 0.5) + gl_GlobalInvocationID.y) * VOXGPU_INST_WORDS;
		uint key;
		uint s0;
		uint s1;
		uint w1;
		float lift;
		Vox_Splat(v, ib, uint(u_voxParams.z + 0.5), key, s0, s1, w1, lift);
		if (s0 != 0xFFFFFFFFu) {
			atomicMax(s_key[s0], key);
		}
		if (s1 != 0xFFFFFFFFu) {
			atomicMax(s_key[s1], key);
		}
	}
}
