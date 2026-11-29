// GPU voxels, pass 2 (code/gpuvoxel.cpp): the voxel that won a scratch pixel in pass 1 writes
// its texel there, in the voxel page's encoding (gpusprite.cpp Voxel_Tc_Place): colour index,
// shade scale (3.13, high and low byte), view-space normal code. A voxel whose shaded VPL entry
// is 0 leaves the pixel transparent, as the CPU's 8-bit 0 does; a voxel of colour 0 keeps its
// VPL index at unit shade, as the true-colour twin does. Its lift (float bits) goes to s_lift.
#include "bgfx_compute.sh"

BUFFER_RO(s_vox, uint, 0);
BUFFER_RO(s_inst, uint, 1);
BUFFER_RO(s_key, uint, 2);
BUFFER_RO(s_tables, uint, 3);
BUFFER_RO(s_vpl, uint, 4);
BUFFER_RW(s_texel, uint, 5);
BUFFER_RW(s_lift, uint, 6);

// x first instance, y voxels in the section, z scratch width (all whole numbers).
uniform vec4 u_voxParams;

#include "voxgpu_common.sh"

void Vox_Write(uint s, uint key, uint texel, uint lift)
{
	if (s != 0xFFFFFFFFu) {
		if (s_key[s] == key) {
			s_texel[s] = texel;
			s_lift[s] = lift;
		}
	}
}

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

		uint colour = w1 & 0xFFu;
		uint normal = (w1 >> 8u) & 0xFFu;
		uint t = s_tables[s_inst[ib + 9u] + normal];
		uint row = t & 0xFFu;
		uint p8 = s_vpl[row * 256u + colour] & 0xFFu;
		uint texel = 0u;
		if (p8 != 0u) {
			if (colour == 0u) {
				texel = p8 | (32u << 8u);
			} else {
				texel = colour | (t & 0xFFFFFF00u);
			}
		}
		uint lift_bits = floatBitsToUint(lift);
		Vox_Write(s0, key, texel, lift_bits);
		Vox_Write(s1, key, texel, lift_bits);
	}
}
