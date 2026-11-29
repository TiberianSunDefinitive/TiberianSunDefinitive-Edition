// GPU voxels, pass 4 (code/gpuvoxel.cpp): empties the scratch areas this frame used (keys, texels
// and lifts), after the images were made, so the next frame starts from zero.
#include "bgfx_compute.sh"

BUFFER_RO(s_comp, uint, 0);
BUFFER_RW(s_key, uint, 1);
BUFFER_RW(s_texel, uint, 2);
BUFFER_RW(s_lift, uint, 3);

// z scratch width (whole number).
uniform vec4 u_voxParams;

NUM_THREADS(8, 8, 1)
void main()
{
	uint cb = gl_GlobalInvocationID.z * 8u;
	uint rsize = s_comp[cb + 1u];
	uint sorg = s_comp[cb + 2u];
	uint aw = (rsize & 0xFFFFu) + 2u;
	uint ah = (rsize >> 16u) + 2u;
	uint ax = gl_GlobalInvocationID.x;
	uint ay = gl_GlobalInvocationID.y;
	if (ax < aw && ay < ah) {
		uint s = ((sorg >> 16u) + ay) * uint(u_voxParams.z + 0.5) + (sorg & 0xFFFFu) + ax;
		s_key[s] = 0u;
		s_texel[s] = 0u;
		s_lift[s] = 0u;
	}
}
