// Smooth vehicles, pass 2 (code/gpuvoxel.cpp): as cs_voxtexel, at the scale S; the voxel that won a
// hi scratch pixel writes its texel there in the voxel page's encoding. No lift: the 1x image keeps
// the depth.
#include "bgfx_compute.sh"

BUFFER_RO(s_vox, uint, 0);
BUFFER_RO(s_inst, uint, 1);
BUFFER_RO(s_key, uint, 2);
BUFFER_RO(s_tables, uint, 3);
BUFFER_RO(s_vpl, uint, 4);
BUFFER_RW(s_texel, uint, 5);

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
			for (uint dy = 0u; dy < scale; dy++) {
				int ay = ay0 + int(dy);
				if (ay >= 0 && uint(ay) < ah) {
					for (uint dx = 0u; dx < scale * 2u; dx++) {
						int ax = ax0 + int(dx);
						if (ax >= 0 && uint(ax) < aw) {
							uint s = (sy + uint(ay)) * sw + sx + uint(ax);
							if (s_key[s] == key) {
								s_texel[s] = texel;
							}
						}
					}
				}
			}
		}
	}
}
