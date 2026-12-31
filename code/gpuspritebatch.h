// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

// Internal batch consolidation and submit-state delta helpers for the GPU sprite pass
// (gpusprite.cpp). Kept separate from gpusprite.h so gameplay translation units do not
// pull <vector>/<algorithm> or batch-scheduling internals.

#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

// The two quads share the frame pair and lighting, with complementary coverage in fs_gpusprite.sc.
template<class Vertex>
inline void GpuSprite_Split_Living_Quad(std::vector<Vertex> & vertices, uint32_t base, std::vector<uint32_t> & translucent)
{
	uint32_t const copy = uint32_t(vertices.size());
	for (uint32_t corner = 0; corner < 4; ++corner) {
		Vertex soft = vertices[base + corner];
		vertices[base + corner].Pad = -3.0f;
		soft.Pad = -4.0f;
		vertices.push_back(soft);
	}
	translucent.insert(translucent.end(), {copy, copy + 1, copy + 2, copy, copy + 2, copy + 3});
}

struct GpuSpriteWorldItem
{
	uint32_t BaseVertex = 0;
	int32_t X0 = 0;
	int32_t Y0 = 0;
	int32_t X1 = 0;
	int32_t Y1 = 0;
	uint8_t DepthMode = 0;	// 0 none, 1 test, 2 test and write.
	bool Mark = false;		// Writes alpha: lit per object or per-pixel voxel.
	bool VoxDepth = false;	// GPU voxel per-pixel depth.
	bool VoxLit = false;	// GPU voxel lit per pixel by light pass (carried in p7.a = 2).
	bool NoBlend = false;	// Opaque GPU voxel (alpha 1 or VOX_MARK): no blend needed.
	bool HasDecal = false;	// Smudge with baked maps (material decal sub-pass).
	bool BldAnim = false;	// A building's animation with structure maps, depth test only (material animation sub-pass).
	uint8_t Deck = 0;		// A bridge deck: writes the world alpha itself (1: dry 0, wet pavement mark; 2, a steel truss: SPAN_MARK), not the water's mark under it.
	int32_t Mesh = -1;		// Not a quad but this 3D vehicle of the frame (gpumesh.h), at its own place in the draw order.
};

struct GpuSpriteBatchDesc
{
	int DepthMode = 0;
	bool Mark = false;		// Writes alpha: records lit per object (light pass).
	bool VoxLit = false;	// GPU voxel vehicles lit per pixel by the light pass.
	bool VoxDepth = false;	// GPU voxel per-pixel depth: its colour draw tests the stepped key.
	bool DepthPass = false;	// The depth draw of a VoxDepth batch: the same quads.
	bool NoBlend = false;	// Opaque GPU voxel batch drawn without blend (writes RGB and A directly).
	bool Overlay = false;	// Show hidden objects: reads the world depth (interface layer).
	bool HasDecal = false;	// Holds a smudge with baked maps: the material view draws it again.
	bool BldAnim = false;	// Building animations only (bucket 3): the material view draws them again, tested LESS.
	uint8_t Deck = 0;		// Bridge decks (GpuSpriteWorldItem::Deck): the world alpha is written from the blend factor (gpusprite.cpp).
	int32_t Mesh = -1;		// A 3D vehicle (GpuSpriteWorldItem::Mesh): no indices, and nothing joins it.
	uint32_t StartIndex = 0;
	uint32_t IndexCount = 0;
};

struct GpuSpriteConsolidateScratch
{
	std::vector<int32_t> ItemWave;
	std::vector<int32_t> TileHead;
	std::vector<int32_t> TileMaxKey;
	std::vector<int32_t> NodeItem;
	std::vector<int32_t> NodeNext;
	std::vector<int32_t> SeenStamp;
	std::vector<uint32_t> BucketCounts;
	std::vector<uint32_t> BucketOffsets;
	std::vector<uint8_t> BucketHasDecal;
	std::vector<uint8_t> BucketVoxLit;
	std::vector<uint32_t> OrderedItems;

	void Release(void)
	{
		std::vector<int32_t>().swap(ItemWave);
		std::vector<int32_t>().swap(TileHead);
		std::vector<int32_t>().swap(TileMaxKey);
		std::vector<int32_t>().swap(NodeItem);
		std::vector<int32_t>().swap(NodeNext);
		std::vector<int32_t>().swap(SeenStamp);
		std::vector<uint32_t>().swap(BucketCounts);
		std::vector<uint32_t>().swap(BucketOffsets);
		std::vector<uint8_t>().swap(BucketHasDecal);
		std::vector<uint8_t>().swap(BucketVoxLit);
		std::vector<uint32_t>().swap(OrderedItems);
	}
};

inline constexpr int GPU_SPRITE_MESH_BUCKET = 12;

inline int GpuSprite_World_Bucket(GpuSpriteWorldItem const & item)
{
	if (item.Mesh >= 0) {
		return GPU_SPRITE_MESH_BUCKET;
	}
	if (item.DepthMode == 0) {
		return item.Mark ? 1 : 0;
	}
	if (item.DepthMode == 1) {
		return item.Mark ? 4 : (item.BldAnim ? 3 : 2);
	}
	if (!item.VoxDepth) {
		return item.Mark ? 6 : (item.Deck ? 9 + item.Deck : 5);
	}
	if (item.NoBlend) {
		return 7;
	}
	return item.Mark ? 8 : 9;
}

/// <summary>
/// Groups non-overlapping (or compatibly ordered) world sprites into wave-ordered batches
/// while preserving the relative draw order of every pair of overlapping sprites.
/// </summary>
inline void GpuSprite_Consolidate_World_Batches(
	std::vector<GpuSpriteWorldItem> const & items,
	int view_w,
	int view_h,
	std::vector<uint32_t> & out_indices,
	std::vector<GpuSpriteBatchDesc> & out_batches,
	GpuSpriteConsolidateScratch & scratch)
{
	if (items.empty()) {
		return;
	}
	static constexpr int kBucketCount = 13;
	static constexpr int kTileShift = 6;
	int const n = int(items.size());
	int const w = std::max(view_w, 1);
	int const h = std::max(view_h, 1);
	int const gw = std::max(1, (w + ((1 << kTileShift) - 1)) >> kTileShift);
	int const gh = std::max(1, (h + ((1 << kTileShift) - 1)) >> kTileShift);
	int const num_tiles = gw * gh;

	scratch.ItemWave.assign(size_t(n), -1);
	scratch.TileHead.assign(size_t(num_tiles), -1);
	scratch.TileMaxKey.assign(size_t(num_tiles), -1);
	scratch.SeenStamp.assign(size_t(n), 0);
	scratch.NodeItem.clear();
	scratch.NodeNext.clear();
	if (scratch.NodeItem.capacity() < size_t(n) * 4u) {
		scratch.NodeItem.reserve(size_t(n) * 4u);
		scratch.NodeNext.reserve(size_t(n) * 4u);
	}

	int32_t max_wave = 0;
	uint32_t active_count = 0;
	for (int i = 0; i < n; ++i) {
		GpuSpriteWorldItem const & cur = items[size_t(i)];
		if (cur.X1 <= cur.X0 || cur.Y1 <= cur.Y0) {
			continue;
		}
		int const bi = GpuSprite_World_Bucket(cur);
		int const cx0 = std::clamp(cur.X0, 0, w - 1);
		int const cy0 = std::clamp(cur.Y0, 0, h - 1);
		int const cx1 = std::clamp(cur.X1 - 1, 0, w - 1);
		int const cy1 = std::clamp(cur.Y1 - 1, 0, h - 1);
		int const tx0 = cx0 >> kTileShift;
		int const ty0 = cy0 >> kTileShift;
		int const tx1 = cx1 >> kTileShift;
		int const ty1 = cy1 >> kTileShift;

		int32_t wave = 0;
		int32_t const stamp = i + 1;
		for (int ty = ty0; ty <= ty1; ++ty) {
			for (int tx = tx0; tx <= tx1; ++tx) {
				int const t = ty * gw + tx;
				int32_t const tmax = scratch.TileMaxKey[size_t(t)];
				if (tmax < 0) {
					continue;
				}
				int32_t const max_req = (tmax >> 4) + (((tmax & 15) > bi) ? 1 : 0);
				if (max_req <= wave) {
					continue;
				}
				for (int32_t node = scratch.TileHead[size_t(t)]; node >= 0; node = scratch.NodeNext[size_t(node)]) {
					int32_t const p = scratch.NodeItem[size_t(node)];
					int32_t const pw = scratch.ItemWave[size_t(p)];
					int const pb = GpuSprite_World_Bucket(items[size_t(p)]);
					int32_t const req = pw + ((pb > bi) ? 1 : 0);
					if (req <= wave) {
						continue;
					}
					if (scratch.SeenStamp[size_t(p)] == stamp) {
						continue;
					}
					scratch.SeenStamp[size_t(p)] = stamp;
					GpuSpriteWorldItem const & prev = items[size_t(p)];
					if (prev.X0 < cur.X1 && cur.X0 < prev.X1 && prev.Y0 < cur.Y1 && cur.Y0 < prev.Y1) {
						wave = req;
					}
				}
			}
		}

		scratch.ItemWave[size_t(i)] = wave;
		active_count++;
		if (wave > max_wave) {
			max_wave = wave;
		}
		int32_t const key = (wave << 4) | bi;
		for (int ty = ty0; ty <= ty1; ++ty) {
			for (int tx = tx0; tx <= tx1; ++tx) {
				int const t = ty * gw + tx;
				int32_t const node = int32_t(scratch.NodeItem.size());
				scratch.NodeItem.push_back(i);
				scratch.NodeNext.push_back(scratch.TileHead[size_t(t)]);
				scratch.TileHead[size_t(t)] = node;
				if (key > scratch.TileMaxKey[size_t(t)]) {
					scratch.TileMaxKey[size_t(t)] = key;
				}
			}
		}
	}

	if (active_count == 0) {
		return;
	}

	size_t const num_slots = size_t(max_wave + 1) * size_t(kBucketCount);
	scratch.BucketCounts.assign(num_slots, 0);
	scratch.BucketHasDecal.assign(num_slots, 0);
	scratch.BucketVoxLit.assign(num_slots, 0);
	for (int i = 0; i < n; ++i) {
		int32_t const iw = scratch.ItemWave[size_t(i)];
		if (iw < 0) {
			continue;
		}
		GpuSpriteWorldItem const & item = items[size_t(i)];
		size_t const slot = size_t(iw) * size_t(kBucketCount) + size_t(GpuSprite_World_Bucket(item));
		scratch.BucketCounts[slot]++;
		if (item.HasDecal) {
			scratch.BucketHasDecal[slot] = 1;
		}
		if (item.VoxLit) {
			scratch.BucketVoxLit[slot] = 1;
		}
	}

	scratch.BucketOffsets.resize(num_slots);
	uint32_t running = 0;
	for (size_t s = 0; s < num_slots; ++s) {
		scratch.BucketOffsets[s] = running;
		running += scratch.BucketCounts[s];
	}
	scratch.OrderedItems.resize(size_t(active_count));
	for (int i = 0; i < n; ++i) {
		int32_t const iw = scratch.ItemWave[size_t(i)];
		if (iw < 0) {
			continue;
		}
		size_t const slot = size_t(iw) * size_t(kBucketCount) + size_t(GpuSprite_World_Bucket(items[size_t(i)]));
		scratch.OrderedItems[scratch.BucketOffsets[slot]++] = uint32_t(i);
	}

	uint32_t index_cursor = uint32_t(out_indices.size());
	out_indices.reserve(out_indices.size() + size_t(active_count) * 6u);
	size_t ordered_cursor = 0;
	for (size_t s = 0; s < num_slots; ++s) {
		uint32_t const count = scratch.BucketCounts[s];
		if (count == 0) {
			continue;
		}
		uint32_t const start_index = index_cursor;
		if (int(s % size_t(kBucketCount)) == GPU_SPRITE_MESH_BUCKET) {
			for (uint32_t k = 0; k < count; ++k) {
				GpuSpriteBatchDesc mesh_batch;
				mesh_batch.DepthMode = 2;
				mesh_batch.Mesh = items[scratch.OrderedItems[ordered_cursor++]].Mesh;
				mesh_batch.StartIndex = start_index;
				out_batches.push_back(mesh_batch);
			}
			continue;
		}
		for (uint32_t k = 0; k < count; ++k) {
			uint32_t const base = items[scratch.OrderedItems[ordered_cursor++]].BaseVertex;
			out_indices.push_back(base + 0);
			out_indices.push_back(base + 1);
			out_indices.push_back(base + 2);
			out_indices.push_back(base + 0);
			out_indices.push_back(base + 2);
			out_indices.push_back(base + 3);
		}
		uint32_t const idx_count = count * 6u;
		index_cursor += idx_count;

		int const bi = int(s % size_t(kBucketCount));
		int const depth_mode = (bi <= 1) ? 0 : ((bi <= 4) ? 1 : 2);
		bool const mark = (bi == 1 || bi == 4 || bi == 6 || bi == 7 || bi == 8);
		bool const vox_depth = (bi >= 7 && bi <= 9);
		bool const no_blend = (bi == 7);
		bool const bld_anim = (bi == 3);
		uint8_t const deck = (bi >= 10) ? uint8_t(bi - 9) : uint8_t(0);
		bool const has_decal = scratch.BucketHasDecal[s] != 0;
		bool const vox_lit = scratch.BucketVoxLit[s] != 0;

		if (vox_depth) {
			GpuSpriteBatchDesc depth_batch;
			depth_batch.DepthMode = 2;
			depth_batch.Mark = mark;
			depth_batch.VoxLit = vox_lit;
			depth_batch.VoxDepth = true;
			depth_batch.DepthPass = true;
			depth_batch.NoBlend = no_blend;
			depth_batch.StartIndex = start_index;
			depth_batch.IndexCount = idx_count;
			out_batches.push_back(depth_batch);

			GpuSpriteBatchDesc color_batch;
			color_batch.DepthMode = 2;
			color_batch.Mark = mark;
			color_batch.VoxLit = vox_lit;
			color_batch.VoxDepth = true;
			color_batch.DepthPass = false;
			color_batch.NoBlend = no_blend;
			color_batch.HasDecal = has_decal;
			color_batch.StartIndex = start_index;
			color_batch.IndexCount = idx_count;
			out_batches.push_back(color_batch);
		} else if (!out_batches.empty()
			&& !out_batches.back().VoxDepth
			&& !out_batches.back().Overlay
			&& out_batches.back().Mesh < 0
			&& out_batches.back().DepthMode == depth_mode
			&& out_batches.back().Mark == mark
			&& out_batches.back().NoBlend == no_blend
			&& out_batches.back().BldAnim == bld_anim
			&& out_batches.back().Deck == deck
			&& out_batches.back().StartIndex + out_batches.back().IndexCount == start_index) {
			out_batches.back().IndexCount += idx_count;
			out_batches.back().HasDecal = out_batches.back().HasDecal || has_decal;
			out_batches.back().VoxLit = out_batches.back().VoxLit || vox_lit;
		} else {
			GpuSpriteBatchDesc batch;
			batch.DepthMode = depth_mode;
			batch.Mark = mark;
			batch.VoxLit = vox_lit;
			batch.NoBlend = no_blend;
			batch.HasDecal = has_decal;
			batch.BldAnim = bld_anim;
			batch.Deck = deck;
			batch.StartIndex = start_index;
			batch.IndexCount = idx_count;
			out_batches.push_back(batch);
		}
	}
}

enum GpuSpriteMatMode
{
	GPU_SPRITE_MAT_COLOUR = 0,	// Colour pass in view_objects (w = VOX_MARK/255 if mat_view, else 0).
	GPU_SPRITE_MAT_OFF = 1,		// Colour pass with per-pixel voxel mark disabled (mirror, UI).
	GPU_SPRITE_MAT_DECAL = 2,	// Material view decal sub-pass ({1, 1, 0, 0}).
	GPU_SPRITE_MAT_ON = 3,		// Material view main pass ({1, 0, 0, 0}).
	GPU_SPRITE_MAT_ANIM = 4,	// Material view building animation sub-pass ({1, 2, 0, 0}).
	GPU_SPRITE_MAT_DECK = 5,	// Material view main pass, bridge decks: the raised-ground texel ({1, 3, 0, 0}).
	GPU_SPRITE_MAT_CLEAR = 6	// Material view: plants without depth take away the mark of the crystals behind them ({1, 4, 0, 0}).
};

// The material view main pass: the mode a world batch is drawn with there, or -1 when it writes nothing. Bridge decks
// write the raised-ground texel whether or not the baked page is loaded, as the terrain writes its own.
inline int GpuSprite_Mat_Main_Mode(GpuSpriteBatchDesc const & batch, bool mat_page_valid)
{
	if (batch.IndexCount == 0 || batch.Overlay || batch.DepthPass || batch.DepthMode == 0) {
		return -1;
	}
	if ((batch.Mark || batch.VoxDepth) && !batch.VoxLit) {
		return -1;
	}
	if (batch.Deck && !batch.Mark && !batch.VoxDepth) {
		return GPU_SPRITE_MAT_DECK;
	}
	if (!batch.VoxLit && !mat_page_valid) {
		return -1;
	}
	return GPU_SPRITE_MAT_ON;
}

struct GpuSpriteSubmitTracker
{
	bool Bound = false;
	bool InUi = false;
	bool Overlay = false;
	bool DepthPass = false;
	bool MatTexPage = false;
	int MatMode = -1;
};

struct GpuSpriteSubmitDelta
{
	bool BindAll = false;
	bool BindWx = false;
	bool BindSun = false;
	bool BindWorldDepth = false;
	bool BindMatTex = false;
	bool BindMatUniform = false;
	bool BindVoxHi = false;
};

inline GpuSpriteSubmitDelta GpuSprite_Step_Submit_State(
	GpuSpriteSubmitTracker & state,
	bool in_ui,
	bool overlay,
	bool depth_pass,
	bool mat_tex_page,
	int mat_mode)
{
	GpuSpriteSubmitDelta d;
	if (!state.Bound) {
		d.BindAll = true;
		d.BindWx = true;
		d.BindSun = true;
		d.BindWorldDepth = true;
		d.BindMatTex = true;
		d.BindMatUniform = true;
		d.BindVoxHi = true;
		state.Bound = true;
		state.InUi = in_ui;
		state.Overlay = overlay;
		state.DepthPass = depth_pass;
		state.MatTexPage = mat_tex_page;
		state.MatMode = mat_mode;
		return d;
	}
	if (state.InUi != in_ui) {
		d.BindWx = true;
		d.BindSun = true;
		state.InUi = in_ui;
	}
	if (state.Overlay != overlay) {
		d.BindWorldDepth = true;
		state.Overlay = overlay;
	}
	if (state.MatTexPage != mat_tex_page) {
		d.BindMatTex = true;
		state.MatTexPage = mat_tex_page;
	}
	if (state.MatMode != mat_mode) {
		d.BindMatUniform = true;
		state.MatMode = mat_mode;
	}
	if (state.DepthPass != depth_pass) {
		d.BindVoxHi = true;
		state.DepthPass = depth_pass;
	}
	return d;
}
