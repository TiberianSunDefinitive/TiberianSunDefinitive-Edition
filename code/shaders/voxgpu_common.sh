// GPU voxels (code/gpuvoxel.cpp, docs/gpu_voxels.md): the CPU voxel drawer's walk, per voxel.
//
// The CPU drawer (voxlib.cpp Draw_Voxel_*_Normals_Lighting) steps an 8.8 fixed-point position
// that wraps at 16 bits: origin T0, plus T1 per walked column, T2 per walked row, T3 per voxel
// along the column; each voxel writes the two buffer pixels (x >> 8) | (y & 0xFF00) and the one
// after it, later voxels over earlier ones. Here every voxel finds the same two pixels with the
// same integer sums, and its place in the walk (section rank, then column, then position in the
// column) as a key: the largest key on a pixel is the voxel the CPU wrote there last.
//
// Section data s_vox, two words per voxel:
//   word 0: x | y << 8 | z offset of the forward walk << 16 | z offset of the backward walk << 24
//   word 1: colour | normal << 8 | index within its column << 16 | voxels in its column << 24
// Instance data s_inst, VOXGPU_INST_WORDS words per drawn section:
//   0..3 T0..T3 (I | J << 16)
//   4    x size | y size << 8 | z size << 16 | flags << 24 (1 backward parse, 2 x reversed, 4 y reversed)
//   5    section rank within its render (draw order)
//   6    area origin in buffer pixels + 16 (x | y << 16): the region less a one pixel border
//   7    area size (w | h << 16): the region plus the border
//   8    area origin in the scratch (x | y << 16)
//   9    first word of this section's shade table in s_tables
//   10..13 the lift (voxdrsys.h VoxelGpuSection) at the walk origin and per x, y, z step (float bits)

#define VOXGPU_INST_WORDS 16u

void Vox_Splat(uint v, uint ib, uint scratch_w, out uint key, out uint s0, out uint s1, out uint w1, out float lift)
{
	uint w0 = s_vox[v * 2u];
	w1 = s_vox[v * 2u + 1u];

	uint t0 = s_inst[ib + 0u];
	uint t1 = s_inst[ib + 1u];
	uint t2 = s_inst[ib + 2u];
	uint t3 = s_inst[ib + 3u];
	uint p4 = s_inst[ib + 4u];
	uint rank = s_inst[ib + 5u];
	uint p6 = s_inst[ib + 6u];
	uint p7 = s_inst[ib + 7u];
	uint p8 = s_inst[ib + 8u];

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
	lift = uintBitsToFloat(s_inst[ib + 10u]) + float(tx) * uintBitsToFloat(s_inst[ib + 11u])
		+ float(ty) * uintBitsToFloat(s_inst[ib + 12u]) + float(kz) * uintBitsToFloat(s_inst[ib + 13u]);

	uint px = ((t0 & 0xFFFFu) + tx * (t1 & 0xFFFFu) + ty * (t2 & 0xFFFFu) + kz * (t3 & 0xFFFFu)) & 0xFFFFu;
	uint py = ((t0 >> 16u) + tx * (t1 >> 16u) + ty * (t2 >> 16u) + kz * (t3 >> 16u)) & 0xFFFFu;
	uint idx = (px >> 8u) | (py & 0xFF00u);

	uint ox = p6 & 0xFFFFu;
	uint oy = p6 >> 16u;
	uint aw = p7 & 0xFFFFu;
	uint ah = p7 >> 16u;
	uint sx = p8 & 0xFFFFu;
	uint sy = p8 >> 16u;

	s0 = 0xFFFFFFFFu;
	s1 = 0xFFFFFFFFu;

	// The first pixel, then the one after it in buffer order (the next row's first pixel at the
	// right edge, nothing past the buffer's end), each only inside this render's area.
	uint ax = (idx & 0xFFu) + 16u - ox;
	uint ay = (idx >> 8u) + 16u - oy;
	if (ax < aw && ay < ah) {
		s0 = (sy + ay) * scratch_w + sx + ax;
	}
	uint idx2 = idx + 1u;
	if (idx2 < 65536u) {
		uint bx = (idx2 & 0xFFu) + 16u - ox;
		uint by = (idx2 >> 8u) + 16u - oy;
		if (bx < aw && by < ah) {
			s1 = (sy + by) * scratch_w + sx + bx;
		}
	}
}
