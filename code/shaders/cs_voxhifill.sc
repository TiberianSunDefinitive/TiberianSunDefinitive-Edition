// Smooth vehicles, pass 3 (code/gpuvoxel.cpp): as cs_voxfill, at the scale S, onto the hi page. The
// pinhole fill grows with the scale: a transparent pixel with a drawn pixel within S pixels above,
// below, left and right takes the nearest one above (at S = 1 this is the 1x rule). Renders are
// laid over each other in the 1x order.
#include "bgfx_compute.sh"

BUFFER_RO(s_texel, uint, 0);
BUFFER_RO(s_comp, uint, 1);
BUFFER_RO(s_job, uint, 2);
IMAGE2D_WO(s_page, rgba8, 3);

// z hi scratch width, w scale (whole numbers).
uniform vec4 u_voxParams;

uint Vox_Hi_Texel(uint sx, uint sy, uint ax, uint ay, uint scratch_w)
{
	return s_texel[(sy + ay) * scratch_w + sx + ax];
}

NUM_THREADS(8, 8, 1)
void main()
{
	uint job = gl_GlobalInvocationID.z;
	uint jb = job * 4u;
	uint place = s_job[jb + 0u];
	uint size = s_job[jb + 1u];
	uint comps = s_job[jb + 2u];
	uint scale = uint(u_voxParams.w + 0.5);
	int sc = int(scale);
	uint jx = gl_GlobalInvocationID.x;
	uint jy = gl_GlobalInvocationID.y;
	if (jx < (size & 0xFFFFu) * scale && jy < (size >> 16u) * scale) {
		uint scratch_w = uint(u_voxParams.z + 0.5);
		uint first = comps & 0xFFFFu;
		uint count = comps >> 16u;
		uint result = 0u;
		for (uint k = 0u; k < count; k++) {
			uint cb = (first + k) * 8u;
			uint origin = s_comp[cb + 0u];
			uint rsize = s_comp[cb + 1u];
			uint at = s_comp[cb + 3u];
			uint horg = s_comp[cb + 4u];
			if (horg == 0xFFFFFFFFu) {
				continue;
			}
			int rx = int(origin & 0xFFFFu) - 16;
			int ry = int(origin >> 16u) - 16;
			int rw = int(rsize & 0xFFFFu);
			int rh = int(rsize >> 16u);
			int lx = int(jx) - sc * (int(at & 0xFFFFu) - 32768);
			int ly = int(jy) - sc * (int(at >> 16u) - 32768);
			if (lx >= 0 && ly >= 0 && lx < rw * sc && ly < rh * sc) {
				uint sx = horg & 0xFFFFu;
				uint sy = horg >> 16u;
				uint ax = uint(lx + sc);
				uint ay = uint(ly + sc);
				uint v = Vox_Hi_Texel(sx, sy, ax, ay, scratch_w);
				if (v == 0u) {
					int bx = sc * rx + lx;
					int by = sc * ry + ly;
					int x0 = sc * max(rx, 1);
					int y0 = sc * max(ry, 1);
					int x1 = sc * min(rx + rw, 255);
					int y1 = sc * min(ry + rh, 255);
					if (bx >= x0 && bx < x1 && by >= y0 && by < y1) {
						uint above = 0u;
						uint below = 0u;
						uint left = 0u;
						uint right = 0u;
						for (uint d = 1u; d <= scale; d++) {
							if (above == 0u) above = Vox_Hi_Texel(sx, sy, ax, ay - d, scratch_w);
							if (below == 0u) below = Vox_Hi_Texel(sx, sy, ax, ay + d, scratch_w);
							if (left == 0u) left = Vox_Hi_Texel(sx, sy, ax - d, ay, scratch_w);
							if (right == 0u) right = Vox_Hi_Texel(sx, sy, ax + d, ay, scratch_w);
						}
						if (above != 0u && below != 0u && left != 0u && right != 0u) {
							v = above;
						}
					}
				}
				if (v != 0u) {
					result = v;
				}
			}
		}
		vec4 texel = vec4(float(result & 0xFFu), float((result >> 8u) & 0xFFu), float((result >> 16u) & 0xFFu), float(result >> 24u)) * (1.0 / 255.0);
		imageStore(s_page, ivec2(int((place & 0xFFFFu) + jx), int((place >> 16u) + jy)), texel);
	}
}
