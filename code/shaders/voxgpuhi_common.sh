// Smooth vehicles (code/gpuvoxel.cpp GpuVoxel_Job_Hi, docs/gpu_voxels.md section 11): the 1x walk of
// voxgpu_common.sh again, at a whole scale S (u_voxParams.w, 2 to 4) into the hi scratch.
//
// A voxel at the 8.8 position (px, py) of the 1x drawer lands at (px * S) >> 8, (py * S) >> 8 and
// covers 2S x S pixels: the CPU's two-pixel splat grown with the scale, so a model closes as it
// does at 1x. Keys are the 1x keys, so the same voxel wins where the 1x drawer's last write would.
// Instance word 14 is the render's area origin in the hi scratch (x | y << 16), 0xFFFFFFFF none;
// the area is the 1x area (region and one pixel border) times S.

#define VOXGPU_INST_WORDS 16u
#define VOXGPU_HI_NONE 0xFFFFFFFFu

// False when the instance has no hi area. Otherwise the key, word 1, the splat's first pixel in the
// area (may be outside), the area's size and its origin in the hi scratch.
bool Vox_Hi_Splat(uint v, uint ib, uint scale, out uint key, out uint w1, out int ax0, out int ay0, out uint aw, out uint ah, out uint sx, out uint sy)
{
	uint w0 = s_vox[v * 2u];
	w1 = s_vox[v * 2u + 1u];
	key = 0u;
	ax0 = 0;
	ay0 = 0;
	aw = 0u;
	ah = 0u;
	sx = 0u;
	sy = 0u;

	uint p14 = s_inst[ib + 14u];
	if (p14 == VOXGPU_HI_NONE) {
		return false;
	}

	uint t0 = s_inst[ib + 0u];
	uint t1 = s_inst[ib + 1u];
	uint t2 = s_inst[ib + 2u];
	uint t3 = s_inst[ib + 3u];
	uint p4 = s_inst[ib + 4u];
	uint rank = s_inst[ib + 5u];
	uint p6 = s_inst[ib + 6u];
	uint p7 = s_inst[ib + 7u];

	uint xs = p4 & 0xFFu;
	uint ys = (p4 >> 8u) & 0xFFu;
	uint zs = (p4 >> 16u) & 0xFFu;
	uint fl = p4 >> 24u;

	uint vx = w0 & 0xFFu;
	uint vy = (w0 >> 8u) & 0xFFu;
	uint kf = (w0 >> 16u) & 0xFFu;
	uint kr = w0 >> 24u;
	uint fi = (w1 >> 16u) & 0xFFu;
	uint cn = w1 >> 24u;

	uint tx = ((fl & 2u) != 0u) ? (xs - 1u - vx) : vx;
	uint ty = ((fl & 4u) != 0u) ? (ys - 1u - vy) : vy;
	bool rev = (fl & 1u) != 0u;
	uint kz = rev ? kr : kf;
	uint sic = rev ? (cn - 1u - fi) : fi;

	key = ((rank << 20u) | ((ty * xs + tx) * zs + sic)) + 1u;

	uint px = ((t0 & 0xFFFFu) + tx * (t1 & 0xFFFFu) + ty * (t2 & 0xFFFFu) + kz * (t3 & 0xFFFFu)) & 0xFFFFu;
	uint py = ((t0 >> 16u) + tx * (t1 >> 16u) + ty * (t2 >> 16u) + kz * (t3 >> 16u)) & 0xFFFFu;
	int hx = int((px * scale) >> 8u);
	int hy = int((py * scale) >> 8u);

	// Area origin in 1x buffer pixels is (word 6) - 16; the hi area starts at S times that.
	int ox = int(p6 & 0xFFFFu) - 16;
	int oy = int(p6 >> 16u) - 16;
	ax0 = hx - int(scale) * ox;
	ay0 = hy - int(scale) * oy;
	aw = (p7 & 0xFFFFu) * scale;
	ah = (p7 >> 16u) * scale;
	sx = p14 & 0xFFFFu;
	sy = p14 >> 16u;
	return true;
}
