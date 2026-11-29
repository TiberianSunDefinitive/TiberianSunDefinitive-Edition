// Smooth vehicles, pass 4 (code/gpuvoxel.cpp): empties the hi scratch areas this frame used (keys and
// texels), so the next frame starts from zero. Component word 4 is the area's hi origin (0xFFFFFFFF none),
// its size the 1x area's (word 1, plus the border) times the scale.
#include "bgfx_compute.sh"

BUFFER_RO(s_comp, uint, 0);
BUFFER_RW(s_key, uint, 1);
BUFFER_RW(s_texel, uint, 2);

// z hi scratch width, w scale (whole numbers).
uniform vec4 u_voxParams;

NUM_THREADS(8, 8, 1)
void main()
{
	uint cb = gl_GlobalInvocationID.z * 8u;
	uint rsize = s_comp[cb + 1u];
	uint horg = s_comp[cb + 4u];
	uint scale = uint(u_voxParams.w + 0.5);
	uint aw = ((rsize & 0xFFFFu) + 2u) * scale;
	uint ah = ((rsize >> 16u) + 2u) * scale;
	uint ax = gl_GlobalInvocationID.x;
	uint ay = gl_GlobalInvocationID.y;
	if (horg != 0xFFFFFFFFu && ax < aw && ay < ah) {
		uint s = ((horg >> 16u) + ay) * uint(u_voxParams.z + 0.5) + (horg & 0xFFFFu) + ax;
		s_key[s] = 0u;
		s_texel[s] = 0u;
	}
}
