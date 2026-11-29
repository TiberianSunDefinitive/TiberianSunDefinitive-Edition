// GPU voxels, pass 3 (code/gpuvoxel.cpp): one image per job (a vehicle's body, or its body,
// turret and barrel composed), written into the reserved quadrant of the true-colour voxel page.
// Per render, a transparent pixel whose four neighbours are drawn takes the pixel above it
// (voxdrsys.cpp Fill_Voxel_Pinholes, same bounds; no hole can depend on another hole's fill,
// so doing all at once equals the CPU's in-place loop); then the renders are laid over each other
// in the order the CPU composed them, transparent pixels leaving what is below.
// The lift of the voxel that gives each pixel its texel goes to the depth page at the same place
// (less the quadrant's origin) as 16-bit fixed point, lift x 64 + 32768, high byte in r, low in g.
#include "bgfx_compute.sh"

BUFFER_RO(s_texel, uint, 0);
BUFFER_RO(s_comp, uint, 1);
BUFFER_RO(s_job, uint, 2);
IMAGE2D_WO(s_page, rgba8, 3);
BUFFER_RO(s_lift, uint, 4);
IMAGE2D_WO(s_depth, rgba8, 5);

// x, y the quadrant's top left on the page, z scratch width (whole numbers).
uniform vec4 u_voxParams;

uint Vox_Texel(uint sx, uint sy, uint ax, uint ay, uint scratch_w)
{
	return s_texel[(sy + ay) * scratch_w + sx + ax];
}

uint Vox_Lift(uint sx, uint sy, uint ax, uint ay, uint scratch_w)
{
	return s_lift[(sy + ay) * scratch_w + sx + ax];
}

NUM_THREADS(8, 8, 1)
void main()
{
	uint job = gl_GlobalInvocationID.z;
	uint jb = job * 4u;
	uint place = s_job[jb + 0u];
	uint size = s_job[jb + 1u];
	uint comps = s_job[jb + 2u];
	uint jx = gl_GlobalInvocationID.x;
	uint jy = gl_GlobalInvocationID.y;
	if (jx < (size & 0xFFFFu) && jy < (size >> 16u)) {
		uint scratch_w = uint(u_voxParams.z + 0.5);
		uint first = comps & 0xFFFFu;
		uint count = comps >> 16u;
		uint result = 0u;
		uint result_lift = 0u;
		for (uint k = 0u; k < count; k++) {
			uint cb = (first + k) * 8u;
			uint origin = s_comp[cb + 0u];
			uint rsize = s_comp[cb + 1u];
			uint sorg = s_comp[cb + 2u];
			uint at = s_comp[cb + 3u];
			int rx = int(origin & 0xFFFFu) - 16;
			int ry = int(origin >> 16u) - 16;
			int rw = int(rsize & 0xFFFFu);
			int rh = int(rsize >> 16u);
			int lx = int(jx) - (int(at & 0xFFFFu) - 32768);
			int ly = int(jy) - (int(at >> 16u) - 32768);
			if (lx >= 0 && ly >= 0 && lx < rw && ly < rh) {
				uint sx = sorg & 0xFFFFu;
				uint sy = sorg >> 16u;
				uint ax = uint(lx + 1);
				uint ay = uint(ly + 1);
				uint v = Vox_Texel(sx, sy, ax, ay, scratch_w);
				uint vl = Vox_Lift(sx, sy, ax, ay, scratch_w);
				if (v == 0u) {
					int bx = rx + lx;
					int by = ry + ly;
					int x0 = max(rx, 1);
					int y0 = max(ry, 1);
					int x1 = min(rx + rw, 255);
					int y1 = min(ry + rh, 255);
					if (bx >= x0 && bx < x1 && by >= y0 && by < y1) {
						uint above = Vox_Texel(sx, sy, ax, ay - 1u, scratch_w);
						uint below = Vox_Texel(sx, sy, ax, ay + 1u, scratch_w);
						uint left = Vox_Texel(sx, sy, ax - 1u, ay, scratch_w);
						uint right = Vox_Texel(sx, sy, ax + 1u, ay, scratch_w);
						if (above != 0u && below != 0u && left != 0u && right != 0u) {
							v = above;
							vl = Vox_Lift(sx, sy, ax, ay - 1u, scratch_w);
						}
					}
				}
				if (v != 0u) {
					result = v;
					result_lift = vl;
				}
			}
		}
		vec4 texel = vec4(float(result & 0xFFu), float((result >> 8u) & 0xFFu), float((result >> 16u) & 0xFFu), float(result >> 24u)) * (1.0 / 255.0);
		int px = int((place & 0xFFFFu) + jx);
		int py = int((place >> 16u) + jy);
		imageStore(s_page, ivec2(px, py), texel);
		float q = clamp(floor(uintBitsToFloat(result_lift) * 64.0 + 0.5) + 32768.0, 0.0, 65535.0);
		float qh = floor(q / 256.0);
		vec4 dtexel = vec4(qh, q - qh * 256.0, 0.0, 0.0) * (1.0 / 255.0);
		imageStore(s_depth, ivec2(px - int(u_voxParams.x + 0.5), py - int(u_voxParams.y + 0.5)), dtexel);
	}
}
