/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for Phase 3A GPU sprite batch consolidation and submit state tracking.

#include "gpusprite.h"
#include "gpuspritebatch.h"
#include "projshadowmath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int _Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		++_Failures;
	}
}

bool Overlaps(GpuSpriteWorldItem const & a, GpuSpriteWorldItem const & b)
{
	return a.X0 < b.X1 && b.X0 < a.X1 && a.Y0 < b.Y1 && b.Y0 < a.Y1;
}

bool Verify_Batch_Invariants(
	std::vector<GpuSpriteWorldItem> const & items,
	std::vector<uint32_t> const & indices,
	std::vector<GpuSpriteBatchDesc> const & batches)
{
	size_t const n = items.size();
	std::vector<int> exec_pos(n, -1);
	int step = 0;
	for (size_t bi = 0; bi < batches.size(); ++bi) {
		GpuSpriteBatchDesc const & b = batches[bi];
		if (b.IndexCount == 0 || (b.IndexCount % 6u) != 0u) {
			return false;
		}
		if (b.StartIndex + b.IndexCount > indices.size()) {
			return false;
		}
		if (b.DepthPass) {
			// DepthPass must immediately precede its matching VoxDepth colour batch.
			if (!b.VoxDepth || bi + 1 >= batches.size()) {
				return false;
			}
			GpuSpriteBatchDesc const & next = batches[bi + 1];
			if (!next.VoxDepth || next.DepthPass || next.StartIndex != b.StartIndex || next.IndexCount != b.IndexCount) {
				return false;
			}
			continue;
		}
		for (uint32_t k = 0; k < b.IndexCount; k += 6u) {
			uint32_t const base = indices[size_t(b.StartIndex + k)];
			uint32_t const item_idx = base / 4u;
			if (item_idx >= n || items[item_idx].BaseVertex != base) {
				return false;
			}
			if (exec_pos[item_idx] != -1) {
				return false;
			}
			exec_pos[item_idx] = step++;
		}
	}
	if (step != int(n)) {
		return false;
	}
	for (size_t i = 0; i < n; ++i) {
		for (size_t j = i + 1; j < n; ++j) {
			if (Overlaps(items[i], items[j]) && exec_pos[i] >= exec_pos[j]) {
				return false;
			}
		}
	}
	return true;
}

void Test_Bridge_Deck_Shadows(void)
{
	// Two bridge decks (DepthMode 2) with shadows (DepthMode 1) overlapping each deck,
	// plus an under-bridge unit (DepthMode 1) before the second bridge deck.
	std::vector<GpuSpriteWorldItem> items;
	items.push_back({ 0u, 100, 100, 200, 200, 2, false, false, false, false, false }); // 0: Bridge 1
	items.push_back({ 4u, 120, 120, 180, 180, 1, false, false, false, false, false }); // 1: Shadow on Bridge 1
	items.push_back({ 8u, 300, 100, 400, 200, 1, true,  false, false, false, false }); // 2: Unit under Bridge 2
	items.push_back({ 12u, 280, 100, 420, 200, 2, false, false, false, false, false }); // 3: Bridge 2
	items.push_back({ 16u, 320, 120, 380, 180, 1, false, false, false, false, false }); // 4: Shadow on Bridge 2

	std::vector<uint32_t> indices;
	std::vector<GpuSpriteBatchDesc> batches;
	GpuSpriteConsolidateScratch scratch;
	GpuSprite_Consolidate_World_Batches(items, 1920, 1080, indices, batches, scratch);

	Check(Verify_Batch_Invariants(items, indices, batches),
		"Bridge decks, shadows, and under-bridge unit preserve overlap order");
	// Wave 0: Bridge 1 + Unit under Bridge 2 (disjoint!) -> Wave 1: Shadow 1 + Bridge 2 -> Wave 2: Shadow 2
	Check(batches.size() <= 5u,
		"Disjoint bridge/unit/shadow waves consolidate cleanly");
}

void Test_Translucent_And_Equal_Depth_Ties(void)
{
	// Overlapping equal-depth opaque sprites (Mark=0 then Mark=1 then Mark=0),
	// separated by a DepthMode=0 translucent/smudge barrier, plus disjoint opaque sprites.
	std::vector<GpuSpriteWorldItem> items;
	items.push_back({ 0u,  50, 50, 120, 120, 2, false, false, false, false, false }); // 0: Building body
	items.push_back({ 4u,  60, 60, 110, 110, 2, true,  false, false, false, false }); // 1: Turret (same cell)
	items.push_back({ 8u,  70, 70, 100, 100, 0, false, false, false, false, true });  // 2: Smudge/decal barrier
	items.push_back({ 12u, 65, 65, 105, 105, 2, false, false, false, false, false }); // 3: Overlay over smudge
	// Disjoint cluster at x=400..500:
	items.push_back({ 16u, 400, 50, 460, 110, 2, false, false, false, false, false }); // 4
	items.push_back({ 20u, 500, 50, 560, 110, 2, false, false, false, false, false }); // 5
	items.push_back({ 24u, 600, 50, 660, 110, 2, true,  false, false, false, false }); // 6
	items.push_back({ 28u, 700, 50, 760, 110, 0, false, false, false, false, true });  // 7

	std::vector<uint32_t> indices;
	std::vector<GpuSpriteBatchDesc> batches;
	GpuSpriteConsolidateScratch scratch;
	GpuSprite_Consolidate_World_Batches(items, 1920, 1080, indices, batches, scratch);

	Check(Verify_Batch_Invariants(items, indices, batches),
		"Equal-depth ties and DepthMode=0 barriers preserve exact relative order");
	bool any_decal = false;
	for (GpuSpriteBatchDesc const & b : batches) {
		if (b.HasDecal && b.DepthMode == 0 && !b.Mark) {
			any_decal = true;
		}
	}
	Check(any_decal,
		"Consolidated DepthMode=0 batch retains HasDecal for material decal sub-pass");
}

void Test_Density_Mixed_Consolidation(void)
{
	// Simulate 3,000 mixed units across a 3840x2160 4K screen:
	// alternating shadows, VoxDepth+VoxLit tanks, infantry, and trees/structures.
	std::vector<GpuSpriteWorldItem> items;
	items.reserve(3000);
	uint32_t next_vert = 0;
	int const cols = 60;
	int const rows = 25;
	for (int r = 0; r < rows; ++r) {
		for (int c = 0; c < cols; ++c) {
			int const x = 20 + c * 62;
			int const y = 20 + r * 82;
			if (((r + c) % 3) == 0) {
				// Tree / structure (DepthMode 2, unmarked)
				items.push_back({ next_vert, x, y, x + 50, y + 70, 2, false, false, false, false, false });
				next_vert += 4;
			} else if (((r + c) % 3) == 1) {
				// Infantry (DepthMode 1, marked)
				items.push_back({ next_vert, x, y, x + 36, y + 48, 1, true, false, false, false, false });
				next_vert += 4;
			} else {
				// Voxel tank: shadow (DepthMode 1, unmarked) + VoxDepth+VoxLit body (DepthMode 2, NoBlend)
				items.push_back({ next_vert, x + 4, y + 20, x + 52, y + 66, 1, false, false, false, false, false });
				next_vert += 4;
				items.push_back({ next_vert, x, y, x + 48, y + 52, 2, true, true, true, true, false });
				next_vert += 4;
			}
		}
	}
	// Add an overlapping second layer of 500 tanks/infantry right over the first layer.
	for (int i = 0; i < 500; ++i) {
		int const x = 40 + (i % 50) * 74;
		int const y = 35 + (i / 50) * 180;
		items.push_back({ next_vert, x + 4, y + 18, x + 50, y + 62, 1, false, false, false, false, false });
		next_vert += 4;
		items.push_back({ next_vert, x, y, x + 48, y + 50, 2, true, true, true, true, false });
		next_vert += 4;
	}

	std::vector<uint32_t> indices;
	std::vector<GpuSpriteBatchDesc> batches;
	GpuSpriteConsolidateScratch scratch;
	GpuSprite_Consolidate_World_Batches(items, 3840, 2160, indices, batches, scratch);

	Check(Verify_Batch_Invariants(items, indices, batches),
		"4K density mixed scene preserves all overlapping dependencies and VoxDepth pairs");
	Check(items.size() == 3000u && batches.size() <= 20u,
		"3,000 mixed sprites collapse to <= 20 draw batches (vs 2,000+ unbatched)");
}

void Test_Submit_State_Tracker(void)
{
	GpuSpriteSubmitTracker tracker;
	// Draw 0: first world batch (full bind).
	GpuSpriteSubmitDelta d0 = GpuSprite_Step_Submit_State(tracker, false, false, false, true, GPU_SPRITE_MAT_COLOUR);
	Check(d0.BindAll && d0.BindWx && d0.BindSun && d0.BindWorldDepth && d0.BindMatTex && d0.BindMatUniform && d0.BindVoxHi,
		"First draw binds full uniform and texture state");

	// Draw 1..10: identical world state -> zero uniform/texture updates.
	for (int i = 0; i < 10; ++i) {
		GpuSpriteSubmitDelta d = GpuSprite_Step_Submit_State(tracker, false, false, false, true, GPU_SPRITE_MAT_COLOUR);
		Check(!d.BindAll && !d.BindWx && !d.BindSun && !d.BindWorldDepth && !d.BindMatTex && !d.BindMatUniform && !d.BindVoxHi,
			"Subsequent world draw with same state emits zero uniform/texture calls");
	}

	// Draw 11: VoxDepth DepthPass -> ONLY BindVoxHi changes.
	GpuSpriteSubmitDelta d_dp = GpuSprite_Step_Submit_State(tracker, false, false, true, true, GPU_SPRITE_MAT_COLOUR);
	Check(!d_dp.BindAll && !d_dp.BindWx && !d_dp.BindSun && !d_dp.BindWorldDepth && !d_dp.BindMatTex && !d_dp.BindMatUniform && d_dp.BindVoxHi,
		"DepthPass toggle updates only u_spriteVoxHi");

	// Draw 12: VoxDepth colour -> ONLY BindVoxHi changes back.
	GpuSpriteSubmitDelta d_vc = GpuSprite_Step_Submit_State(tracker, false, false, false, true, GPU_SPRITE_MAT_COLOUR);
	Check(!d_vc.BindAll && !d_vc.BindMatUniform && d_vc.BindVoxHi,
		"VoxDepth colour pass restores u_spriteVoxHi without re-emitting u_spriteMat");

	// Draw 13: Material view decal -> ONLY BindMatUniform changes (BindMatTex stays true!).
	GpuSpriteSubmitDelta d_md = GpuSprite_Step_Submit_State(tracker, false, false, false, true, GPU_SPRITE_MAT_DECAL);
	Check(!d_md.BindAll && !d_md.BindWx && !d_md.BindSun && !d_md.BindMatTex && d_md.BindMatUniform && !d_md.BindVoxHi,
		"Material decal pass updates only u_spriteMat");

	// Draw 14: Material view main -> ONLY BindMatUniform changes.
	GpuSpriteSubmitDelta d_mo = GpuSprite_Step_Submit_State(tracker, false, false, false, true, GPU_SPRITE_MAT_ON);
	Check(!d_mo.BindAll && !d_mo.BindWx && !d_mo.BindMatTex && d_mo.BindMatUniform,
		"Material main pass updates only u_spriteMat");

	// Draw 15: Mirror view -> updates BindMatUniform (GPU_SPRITE_MAT_OFF).
	GpuSpriteSubmitDelta d_mr = GpuSprite_Step_Submit_State(tracker, false, false, false, true, GPU_SPRITE_MAT_OFF);
	Check(!d_mr.BindAll && !d_mr.BindWx && !d_mr.BindMatTex && d_mr.BindMatUniform,
		"Mirror pass updates only u_spriteMat to off");

	// Draw 16: UI overlay -> updates Wx, Sun, WorldDepth, MatTex (MatUniform stays off!).
	GpuSpriteSubmitDelta d_uo = GpuSprite_Step_Submit_State(tracker, true, true, false, false, GPU_SPRITE_MAT_OFF);
	Check(!d_uo.BindAll && d_uo.BindWx && d_uo.BindSun && d_uo.BindWorldDepth && d_uo.BindMatTex && !d_uo.BindMatUniform && !d_uo.BindVoxHi,
		"UI overlay updates Wx, Sun, WorldDepth, and MatTex only");

	// Draw 17: Regular UI -> updates ONLY WorldDepth back to atlas.
	GpuSpriteSubmitDelta d_ur = GpuSprite_Step_Submit_State(tracker, true, false, false, false, GPU_SPRITE_MAT_OFF);
	Check(!d_ur.BindAll && !d_ur.BindWx && !d_ur.BindSun && d_ur.BindWorldDepth && !d_ur.BindMatTex && !d_ur.BindMatUniform,
		"Regular UI updates only s_worldDepth back to atlas");
}

void Test_Edge_Bounds_And_Degenerate_Quads(void)
{
	std::vector<GpuSpriteWorldItem> items;
	// Negative / off-left overhanging sprite overlapping a later sprite across x = 0.
	items.push_back({ 0, -20, -10, 30, 40, 2, false, false, false, false, false });
	items.push_back({ 4, -5, 0, 20, 20, 1, false, false, false, false, false });
	// Exact 64px tile boundary: [0, 64) and [64, 128) do NOT overlap; [63, 65) overlaps both!
	items.push_back({ 8, 0, 100, 64, 160, 2, false, false, false, false, false });
	items.push_back({ 12, 64, 100, 128, 160, 1, false, false, false, false, false });
	items.push_back({ 16, 63, 100, 65, 160, 0, false, false, false, false, false });
	// Overhanging beyond right/bottom viewport edge (view_w = 256, view_h = 256).
	items.push_back({ 20, 240, 240, 310, 290, 2, true, true, true, true, false });
	items.push_back({ 24, 260, 250, 320, 300, 1, false, false, false, false, false });
	// Degenerate zero-width and inverted quads must be skipped cleanly without emitting indices.
	items.push_back({ 28, 10, 10, 10, 30, 2, false, false, false, false, false });
	items.push_back({ 32, 40, 20, 30, 50, 1, false, false, false, false, false });

	std::vector<uint32_t> indices;
	std::vector<GpuSpriteBatchDesc> batches;
	GpuSpriteConsolidateScratch scratch;
	GpuSprite_Consolidate_World_Batches(items, 256, 256, indices, batches, scratch);

	Check(indices.size() == 7u * 6u,
		"Degenerate/inverted quads are omitted (7 valid quads = 42 indices)");
	// Filter valid items (indices 0..6 matching BaseVertex / 4) for overlap verification.
	std::vector<GpuSpriteWorldItem> valid_items(items.begin(), items.begin() + 7);
	Check(Verify_Batch_Invariants(valid_items, indices, batches),
		"Negative, overhanging, and exact 64px tile-boundary items preserve every overlap dependency");
}

void Test_Projected_Infantry_Shadow_Math(void)
{
	auto approx = [](float a, float b, float eps = 1.0e-5f) {
		return std::fabs(a - b) <= eps;
	};

	// Standing E1-like sprite (10x22, lowest opaque row = 21 => FootY = 21.5).
	ProjShadowMath::Params const p_noon = ProjShadowMath::Make_Params(21, 1.0f);
	ProjShadowMath::Params const p_dusk = ProjShadowMath::Make_Params(21, 1.3f);

	// 1. Feet pixel (h = 0, by = FootY) stays anchored at (bx, FootY) with dx = 0, dy = 0.
	float qx = 0.0f, qy = 0.0f;
	ProjShadowMath::Forward(p_noon, 4.5f, p_noon.FootY, qx, qy);
	Check(approx(qx, 4.5f) && approx(qy, p_noon.FootY),
		"Projected shadow feet pixel (h = 0) stays anchored at (bx, FootY)");

	ProjShadowMath::Forward(p_dusk, 4.5f, p_dusk.FootY, qx, qy);
	Check(approx(qx, 4.5f) && approx(qy, p_dusk.FootY),
		"Stretched dusk shadow feet pixel (h = 0) stays anchored at (bx, FootY)");

	// 2. Head pixel (h > 0) projects strictly along (+0.9597, -0.2809) with exact ratio dy/dx.
	float const expected_ratio = ProjShadowMath::DIR_Y / ProjShadowMath::DIR_X;
	ProjShadowMath::Forward(p_noon, 4.5f, 0.5f, qx, qy);
	float const dx_noon = qx - 4.5f;
	float const dy_noon = qy - p_noon.FootY;
	Check(dx_noon > 0.0f && dy_noon < 0.0f && approx(dy_noon / dx_noon, expected_ratio),
		"Head pixel projects right-and-up with exact PAINTED_SHADOW_DIR ratio");

	ProjShadowMath::Forward(p_dusk, 4.5f, 0.5f, qx, qy);
	float const dx_dusk = qx - 4.5f;
	float const dy_dusk = qy - p_dusk.FootY;
	Check(dx_dusk > dx_noon * 1.29f && dy_dusk < dy_noon * 1.29f && approx(dy_dusk / dx_dusk, expected_ratio),
		"Dusk stretch scales projection length by 1.3x while keeping exact angle");

	// 3. Round-trip inverse map recovers (bx, by) accurately across standing & stretched poses.
	bool roundtrip_ok = true;
	for (float stretch : { 1.0f, 1.15f, 1.3f }) {
		ProjShadowMath::Params const p = ProjShadowMath::Make_Params(21, stretch);
		for (int iy = 0; iy < 22; ++iy) {
			for (int ix = 0; ix < 10; ++ix) {
				float const bx = float(ix) + 0.5f;
				float const by = float(iy) + 0.5f;
				float sx = 0.0f, sy = 0.0f, rbx = 0.0f, rby = 0.0f;
				ProjShadowMath::Forward(p, bx, by, sx, sy);
				if (!ProjShadowMath::Inverse(p, sx, sy, rbx, rby) || !approx(rbx, bx, 1.0e-4f) || !approx(rby, by, 1.0e-4f)) {
					roundtrip_ok = false;
				}
			}
		}
	}
	Check(roundtrip_ok,
		"Round-trip Forward -> Inverse recovers original (bx, by) coordinates");

	// 4. Prone/short sprite (e.g. 19x12, lowest_row = 11) produces proportionally shorter shadow.
	ProjShadowMath::Params const p_prone = ProjShadowMath::Make_Params(11, 1.0f);
	float qx_prone = 0.0f, qy_prone = 0.0f;
	ProjShadowMath::Forward(p_prone, 5.5f, 0.5f, qx_prone, qy_prone);
	float const len_stand = std::hypot(dx_noon, dy_noon);
	float const len_prone = std::hypot(qx_prone - 5.5f, qy_prone - p_prone.FootY);
	Check(len_prone > 0.0f && approx(len_prone / len_stand, 11.0f / 21.0f),
		"Prone sprite produces proportionally short shadow matching actual height");

	// 5. Projected quad bounding box strictly encloses all projected corners + penumbra margin.
	float const margin = ProjShadowMath::QUAD_MARGIN_PX;
	ProjShadowMath::Bounds const bounds = ProjShadowMath::Projected_Bounds(p_dusk, 15, 26, margin);
	bool encloses_all = true;
	float const corner_x[4] = { 0.0f, 15.0f, 0.0f, 15.0f };
	float const corner_y[4] = { 0.0f, 0.0f, p_dusk.FootY, p_dusk.FootY };
	for (int i = 0; i < 4; ++i) {
		float cx = 0.0f, cy = 0.0f;
		ProjShadowMath::Forward(p_dusk, corner_x[i], corner_y[i], cx, cy);
		if (cx - margin < float(bounds.X0) || cx + margin > float(bounds.X1)
			|| cy - margin < float(bounds.Y0) || cy + margin > float(bounds.Y1)) {
			encloses_all = false;
		}
	}
	Check(encloses_all && bounds.X1 > bounds.X0 && bounds.Y1 > bounds.Y0,
		"Projected quad bounding box strictly encloses all corners plus penumbra margin");

	// 6. Degenerate, 1px sprite, stretch clamp, and Inverse(Sy >= 0) edge cases.
	ProjShadowMath::Params const p_1px = ProjShadowMath::Make_Params(0, 1.0f);
	float q1x = 0.0f, q1y = 0.0f;
	ProjShadowMath::Forward(p_1px, 0.5f, 0.5f, q1x, q1y);
	Check(approx(q1x, 0.5f) && approx(q1y, 0.5f),
		"1px tall sprite (LowestRow = 0) stays anchored cleanly with no NaN");
	ProjShadowMath::Bounds const b_empty = ProjShadowMath::Projected_Bounds(p_dusk, 0, 10, margin);
	ProjShadowMath::Bounds const b_empty2 = ProjShadowMath::Projected_Bounds(p_dusk, 10, 0, margin);
	Check(b_empty.X1 <= b_empty.X0 && b_empty2.Y1 <= b_empty2.Y0,
		"Empty body dimensions return empty projected bounds");
	ProjShadowMath::Params const p_lo = ProjShadowMath::Make_Params(10, 0.1f);
	ProjShadowMath::Params const p_hi = ProjShadowMath::Make_Params(10, 5.0f);
	Check(approx(p_lo.Sx, ProjShadowMath::MIN_STRETCH * ProjShadowMath::DIR_X)
		&& approx(p_hi.Sx, ProjShadowMath::MAX_STRETCH * ProjShadowMath::DIR_X),
		"Stretch is clamped to [MIN_STRETCH, MAX_STRETCH]");
	ProjShadowMath::Params bad_p = p_noon;
	bad_p.Sy = 0.0f;
	float rbx_bad = 0.0f, rby_bad = 0.0f;
	Check(!ProjShadowMath::Inverse(bad_p, 5.0f, 5.0f, rbx_bad, rby_bad),
		"Inverse rejects degenerate Sy >= 0 safely");
}

void Test_Deck_Alpha_Batches(void)
{
	// Bridge decks write the world alpha themselves (dry: no water mark on the deck; wet: the pavement mark), so they batch
	// apart from other depth-writing sprites, and what stands on a deck still draws after it.
	std::vector<GpuSpriteWorldItem> items;
	items.push_back({ 0u, 100, 100, 200, 160, 2, false, false, false, false, false, false, true });	// 0: deck
	items.push_back({ 4u, 300, 100, 400, 160, 2, false, false, false, false, false, false, false });	// 1: building, disjoint
	items.push_back({ 8u, 140, 90, 170, 140, 1, true, false, false, false, false, false, false });	// 2: unit on the deck
	items.push_back({ 12u, 200, 100, 300, 160, 2, false, false, false, false, false, false, true });	// 3: next deck piece
	items.push_back({ 16u, 500, 100, 560, 160, 2, false, false, false, false, false, false, false });	// 4: wall, disjoint

	std::vector<uint32_t> indices;
	std::vector<GpuSpriteBatchDesc> batches;
	GpuSpriteConsolidateScratch scratch;
	GpuSprite_Consolidate_World_Batches(items, 1920, 1080, indices, batches, scratch);

	Check(Verify_Batch_Invariants(items, indices, batches), "Deck batches keep the overlap order (unit after its deck)");
	bool split = true;
	int deck_batches = 0;
	for (GpuSpriteBatchDesc const & b : batches) {
		deck_batches += b.Deck ? 1 : 0;
		for (uint32_t k = 0; k < b.IndexCount; k += 6u) {
			GpuSpriteWorldItem const & it = items[indices[size_t(b.StartIndex + k)] / 4u];
			if (it.Deck != b.Deck || (b.Deck && (b.DepthMode != 2 || b.Mark || b.VoxDepth))) {
				split = false;
			}
		}
	}
	Check(split, "Deck items batch only with decks, as depth-writing unmarked batches");
	Check(deck_batches == 1, "Disjoint deck pieces of one wave share one batch");
	GpuSpriteWorldItem marked = items[0];
	marked.Mark = true;
	Check(GpuSprite_World_Bucket(marked) == 6 && GpuSprite_World_Bucket(items[0]) == 10 && GpuSprite_World_Bucket(items[1]) == 5,
		"A deck is its own bucket; marked or plain sprites keep theirs");

	// The material view: the deck batch writes the raised-ground texel (with or without the baked page), the rest as before.
	int deck_mode = -1;
	int plain_mode = -1;
	int unit_mode = 0;
	for (GpuSpriteBatchDesc const & b : batches) {
		if (b.Deck) {
			deck_mode = GpuSprite_Mat_Main_Mode(b, true);
			Check(GpuSprite_Mat_Main_Mode(b, false) == GPU_SPRITE_MAT_DECK, "A deck writes its ground texel without the baked page");
		} else if (b.Mark) {
			unit_mode = GpuSprite_Mat_Main_Mode(b, true);
		} else {
			plain_mode = GpuSprite_Mat_Main_Mode(b, true);
			Check(GpuSprite_Mat_Main_Mode(b, false) == -1, "Without the baked page a plain sprite batch writes nothing");
		}
	}
	Check(deck_mode == GPU_SPRITE_MAT_DECK && plain_mode == GPU_SPRITE_MAT_ON && unit_mode == -1,
		"Material view: decks write the deck texel, plain sprites their baked texel, units nothing");
	GpuSpriteBatchDesc odd;
	odd.Deck = true;
	odd.DepthMode = 2;
	odd.IndexCount = 6;
	odd.Mark = true;
	Check(GpuSprite_Mat_Main_Mode(odd, true) == -1, "A marked deck batch writes nothing");
	odd.Mark = false;
	odd.DepthPass = true;
	Check(GpuSprite_Mat_Main_Mode(odd, true) == -1, "A depth draw writes nothing");
	odd.DepthPass = false;
	odd.IndexCount = 0;
	Check(GpuSprite_Mat_Main_Mode(odd, true) == -1, "An empty batch writes nothing");

	GpuSpriteSubmitTracker tracker;
	GpuSprite_Step_Submit_State(tracker, false, false, false, true, GPU_SPRITE_MAT_ON);
	GpuSpriteSubmitDelta const d_deck = GpuSprite_Step_Submit_State(tracker, false, false, false, true, GPU_SPRITE_MAT_DECK);
	GpuSpriteSubmitDelta const d_back = GpuSprite_Step_Submit_State(tracker, false, false, false, true, GPU_SPRITE_MAT_ON);
	Check(d_deck.BindMatUniform && !d_deck.BindAll && !d_deck.BindMatTex && d_back.BindMatUniform,
		"Deck and main material draws switch u_spriteMat only");
}

} // namespace

void Test_Building_Anim_Batches(void)
{
	// A radar body (depth write), its dish (a building animation, depth test only) and a plain depth-test sprite beside them.
	std::vector<GpuSpriteWorldItem> items;
	items.push_back({ 0u, 100, 100, 250, 250, 2, false, false, false, false, false, false }); // 0: radar body
	items.push_back({ 4u, 120, 40, 230, 160, 1, false, false, false, false, false, true });   // 1: its dish
	items.push_back({ 8u, 140, 60, 200, 120, 1, false, false, false, false, false, false });  // 2: a test-only sprite over the dish
	items.push_back({ 12u, 600, 40, 700, 160, 1, false, false, false, false, false, true });  // 3: another dish, apart
	std::vector<uint32_t> indices;
	std::vector<GpuSpriteBatchDesc> batches;
	GpuSpriteConsolidateScratch scratch;
	GpuSprite_Consolidate_World_Batches(items, 1920, 1080, indices, batches, scratch);
	Check(Verify_Batch_Invariants(items, indices, batches), "building animations keep the draw order of overlapping sprites");
	uint32_t anim_quads = 0;
	bool mixed = false;
	for (GpuSpriteBatchDesc const & b : batches) {
		if (b.BldAnim) {
			anim_quads += b.IndexCount / 6u;
			mixed = mixed || b.DepthMode != 1 || b.Mark;
		}
	}
	Check(anim_quads == 2u && !mixed, "only the building animations, depth test only, are in BldAnim batches");
	GpuSpriteWorldItem dish = items[1];
	GpuSpriteWorldItem plain = items[2];
	Check(GpuSprite_World_Bucket(dish) == 3 && GpuSprite_World_Bucket(plain) == 2, "a building animation has its own bucket after plain depth-test sprites");
}

void Test_Mesh_Batches(void)
{
	// A house, a 3D vehicle in front of it, a beam and smoke over the vehicle, and another vehicle and sprite apart.
	std::vector<GpuSpriteWorldItem> items;
	items.push_back({ 0u, 100, 100, 250, 250, 2, false, false, false, false, false, false }); // 0: the house
	GpuSpriteWorldItem machine;
	machine.X0 = 200;
	machine.Y0 = 200;
	machine.X1 = 300;
	machine.Y1 = 300;
	machine.DepthMode = 2;
	machine.Mesh = 4;
	items.push_back(machine);                                                                 // 1: the vehicle
	items.push_back({ 4u, 220, 220, 280, 280, 0, false, false, false, false, false, false }); // 2: a beam over it
	items.push_back({ 8u, 230, 230, 290, 290, 1, false, false, false, false, false, false }); // 3: smoke over both
	machine.X0 = 800;
	machine.X1 = 900;
	machine.Mesh = 0;														// The first mesh of a frame is one too.
	items.push_back(machine);                                                                 // 4: another vehicle, apart
	items.push_back({ 12u, 600, 100, 700, 200, 2, false, false, false, false, false, false }); // 5: another house, apart
	std::vector<uint32_t> indices;
	std::vector<GpuSpriteBatchDesc> batches;
	GpuSpriteConsolidateScratch scratch;
	GpuSprite_Consolidate_World_Batches(items, 1920, 1080, indices, batches, scratch);

	// What each batch draws, in order: an item's number.
	std::vector<int> drawn;
	bool plain = true;
	for (GpuSpriteBatchDesc const & b : batches) {
		if (b.Mesh >= 0) {
			plain = plain && b.IndexCount == 0 && !b.DepthPass && !b.VoxDepth && !b.HasDecal && !b.BldAnim;
			plain = plain && GpuSprite_Mat_Main_Mode(b, true) == -1;
			drawn.push_back(b.Mesh == 4 ? 1 : 4);
			continue;
		}
		for (uint32_t k = 0; k < b.IndexCount; k += 6u) {
			uint32_t const base = indices[size_t(b.StartIndex + k)];
			for (size_t i = 0; i < items.size(); ++i) {
				if (items[i].Mesh < 0 && items[i].BaseVertex == base) {
					drawn.push_back(int(i));
				}
			}
		}
	}
	auto const place = [&drawn](int item) {
		return std::find(drawn.begin(), drawn.end(), item) - drawn.begin();
	};
	Check(drawn.size() == items.size() && indices.size() == 4u * 6u, "every quad and every 3D vehicle is drawn once");
	Check(place(0) < place(1) && place(1) < place(2) && place(2) < place(3), "a 3D vehicle keeps its place between what it hides and what lies over it");
	Check(plain, "a 3D vehicle has a batch of its own without quads, which writes nothing into the material view");
}

static void Test_Living_Quad()
{
	struct Vertex {
		int Corner;
		int Sprite;
		float Pad;
	};
	std::vector<Vertex> vertices = {{9, 1, 0}, {0, 7, 0}, {1, 7, 0}, {2, 7, 0}, {3, 7, 0}, {1, 6, 0}};
	std::vector<uint32_t> translucent = {0, 1, 2, 0, 2, 3};
	GpuSprite_Split_Living_Quad(vertices, 1, translucent);
	Check(translucent == std::vector<uint32_t>{0, 1, 2, 0, 2, 3, 6, 7, 8, 6, 8, 9}, "The translucent quad follows existing effects, outside the depth-writing batch");
	bool same = vertices.size() == 10 && vertices[0].Pad == 0 && vertices[5].Pad == 0;
	for (int i = 0; i < 4 && same; ++i) {
		Vertex const & body = vertices[1 + i];
		Vertex const & soft = vertices[6 + i];
		same = body.Pad == -3.0f && soft.Pad == -4.0f && body.Corner == i && soft.Corner == i && body.Sprite == 7 && soft.Sprite == 7;
	}
	Check(same, "The two coverage passes share corners and animation data without tagging neighbors");
}


static void Test_Hidden_Outline_Logic(void)
{
	using namespace HiddenOutlineLogic;

	// Surface classification: covered, tunnel, burrowing, entitlement & visibility gates.
	SurfaceInput base;
	base.OptionOn = true;
	base.HasHouse = true;
	base.Uncloaked = true;
	base.VisualNormal = true;
	base.NotInvisible = true;

	{
		SurfaceInput s = base;
		Check(Classify_Surface(s) == SurfaceRevealKind::NONE,
			"Open ground non-burrowing unit produces no reveal");
		s.CoverNear = true;
		Check(Classify_Surface(s) == SurfaceRevealKind::COVERED && !Reveals_Buried(Classify_Surface(s)),
			"Covered surface unit classifies as COVERED without buried reveal");
		s.Shrouded = true;
		Check(Classify_Surface(s) == SurfaceRevealKind::NONE && !Can_Fade_Out_Surface(s),
			"Shrouded surface unit ends reveal immediately without fade-out");
	}
	{
		SurfaceInput s = base;
		s.InTube = true;
		s.TubeVisible = true;
		s.Shrouded = true; // Friendly tunnel unit under shrouded hill remains known.
		Check(Classify_Surface(s) == SurfaceRevealKind::TUNNEL && !Reveals_Buried(Classify_Surface(s)),
			"Friendly/allied tunnel unit classifies as TUNNEL even under shrouded hill");
		s.TubeVisible = false;
		Check(Classify_Surface(s) == SurfaceRevealKind::NONE && !Can_Fade_Out_Surface(s),
			"Enemy tunnel unit produces no reveal and no fade-out");
	}
	{
		SurfaceInput s = base;
		s.IsBurrowing = true;
		s.BurrowEntitled = true;
		Check(Classify_Surface(s) == SurfaceRevealKind::BURROWING && Reveals_Buried(Classify_Surface(s)),
			"Entitled burrowing unit in open ground classifies as BURROWING with buried reveal");
		s.BurrowEntitled = false;
		Check(Classify_Surface(s) == SurfaceRevealKind::NONE,
			"Unsensed enemy burrowing unit in open ground reveals nothing");
		s.CoverNear = true;
		Check(Classify_Surface(s) == SurfaceRevealKind::COVERED && !Reveals_Buried(Classify_Surface(s)),
			"Unsensed enemy burrowing unit behind cover reveals above-ground cover only");
		s.Uncloaked = false;
		Check(Classify_Surface(s) == SurfaceRevealKind::NONE && !Can_Fade_Out_Surface(s),
			"Cloaked unit produces no surface reveal and no fade-out");
	}

	// Underground reveal gating (friendly vs sensed enemy vs shallow/fogged/option off).
	{
		UndergroundInput u;
		u.OptionOn = true;
		u.HasHouse = true;
		u.Friendly = true;
		Check(Should_Reveal_Underground(u),
			"Friendly underground unit reveals when option is on");
		u.Fogged = true;
		Check(!Should_Reveal_Underground(u),
			"Fogged underground unit never reveals");
		u.Fogged = false;
		u.Friendly = false;
		u.Sensed = true;
		u.HeightAGL = -20;
		Check(!Should_Reveal_Underground(u),
			"Enemy underground unit requires HeightAGL < -20 when sensed");
		u.HeightAGL = -21;
		Check(Should_Reveal_Underground(u),
			"Sensed enemy underground unit with HeightAGL < -20 reveals");
		u.Sensed = false;
		Check(!Should_Reveal_Underground(u),
			"Unsensed enemy underground unit never reveals");
		u.Sensed = true;
		u.OptionOn = false;
		Check(!Should_Reveal_Underground(u),
			"Underground reveal respects ShowHiddenObjects=no");
	}

	// 3D mesh reveal acceptance: regular mesh, digging CardDug, cloaked Card, building, SensorOutline, dissolving.
	Check(Takes_Mesh_Reveal(false, false, false, false, 0.0f, true),
		"Regular 3D unit mesh takes reveal when outline is open");
	Check(Takes_Mesh_Reveal(false, true, true, false, 0.0f, true),
		"Digging 3D unit (Card && CardDug) takes 3D mesh reveal instead of voxel fallback");
	Check(!Takes_Mesh_Reveal(false, true, false, false, 0.0f, true),
		"Cloaked 3D unit (Card && !CardDug) does not take mesh reveal");
	Check(!Takes_Mesh_Reveal(true, false, false, false, 0.0f, true),
		"Building mesh never takes covered-unit reveal");
	Check(!Takes_Mesh_Reveal(false, false, false, true, 0.0f, true),
		"SensorOutline mesh does not also take covered-unit reveal");
	Check(!Takes_Mesh_Reveal(false, false, false, false, 0.1f, true),
		"Dissolving wreck does not take covered-unit reveal");

	// SensorOutline deduplication against UndergroundReveal.
	Check(Should_Skip_Sensor_Outline_Duplicate(true, 0.5f, true, 4.0f, -4.0f),
		"SensorOutline is skipped when UndergroundReveal of same model exists within 8 px");
	Check(!Should_Skip_Sensor_Outline_Duplicate(true, 0.5f, true, 9.0f, 0.0f),
		"SensorOutline farther than 8 px is not treated as duplicate");
	Check(!Should_Skip_Sensor_Outline_Duplicate(true, 0.0f, true, 0.0f, 0.0f),
		"Zero-alpha UndergroundReveal does not suppress SensorOutline");
	Check(!Should_Skip_Sensor_Outline_Duplicate(true, 0.5f, false, 0.0f, 0.0f),
		"Different model name does not suppress SensorOutline");

	// Underground travel heading (TS Y+ south -> mesh Y+ north).
	{
		float yaw = 0.0f;
		Check(Underground_Heading(100.0f, 0.0f, 1.23f, yaw) && std::fabs(yaw - 0.0f) < 1e-5f,
			"Underground heading East (+X) maps to 0 rad");
		Check(Underground_Heading(0.0f, -100.0f, 1.23f, yaw) && std::fabs(yaw - 1.5707963f) < 1e-4f,
			"Underground heading North (-Y) maps to +pi/2 rad");
		Check(!Underground_Heading(3.0f, 4.0f, 1.23f, yaw) && std::fabs(yaw - 1.23f) < 1e-5f,
			"Short underground delta falls back to PrimaryFacing yaw");
	}

	// Tunnel 3D gate, outline key bias, fallback record skipping, and selection shape gating.
	Check(Allows_Tunnel_3D(false, false) && Allows_Tunnel_3D(true, true) && !Allows_Tunnel_3D(true, false),
		"Tunnel 3D model path opens strictly when hidden outline is open");
	Check(Outline_Key_Bias(false) == GPU_OUTLINE_ONLY_NEARER && Outline_Key_Bias(true) == GPU_OUTLINE_ONLY_TUNNEL,
		"Outline key bias uses nearer bias on surface and positive tunnel bias in tubes");
	Check(Should_Skip_Fallback_Record(true, true, true)
		&& !Should_Skip_Fallback_Record(false, true, true)
		&& !Should_Skip_Fallback_Record(true, false, true)
		&& !Should_Skip_Fallback_Record(true, true, false),
		"Sprite fallback record is skipped only when 3D mesh reveal baked for an OutlineOnly record");
	Check(Should_Emit_Select_Shape(true, false, false, false)
		&& !Should_Emit_Select_Shape(true, false, true, false)
		&& !Should_Emit_Select_Shape(true, true, false, false)
		&& !Should_Emit_Select_Shape(true, false, false, true),
		"Select shape skips GhostOnly/OutlineOnly, UI, and darken shadow records");
}


int main(void)
{
	Test_Hidden_Outline_Logic();
	Test_Living_Quad();
	Test_Mesh_Batches();
	Test_Bridge_Deck_Shadows();
	Test_Translucent_And_Equal_Depth_Ties();
	Test_Building_Anim_Batches();
	Test_Density_Mixed_Consolidation();
	Test_Edge_Bounds_And_Degenerate_Quads();
	Test_Submit_State_Tracker();
	Test_Projected_Infantry_Shadow_Math();
	Test_Deck_Alpha_Batches();
	std::printf("\nGpuSpriteBatchTest: %s (%d failures)\n", _Failures == 0 ? "PASS" : "FAIL", _Failures);
	return _Failures == 0 ? 0 : 1;
}
