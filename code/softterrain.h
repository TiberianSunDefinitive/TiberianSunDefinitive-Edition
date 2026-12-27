/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

/*
 * Soft terrain surface reconstruction.
 * Pure header-only C++20 module with zero engine dependencies so unit tests can exercise it directly.
 * Render-only: never modifies simulation state, saves, or random number generators.
 */
namespace SoftTerrain
{
	inline constexpr int SUB = 4;							// 4x4 sub-cell quads (5x5 verts, 32 tris/cell); matches SunShadow::FINE.
	inline constexpr int VERTS_PER_SIDE = SUB + 1;			// 5
	inline constexpr int VERTS_PER_CELL = VERTS_PER_SIDE * VERTS_PER_SIDE; // 25
	inline constexpr int TRIS_PER_CELL = SUB * SUB * 2;		// 32
	inline constexpr int INDICES_PER_CELL = TRIS_PER_CELL * 3; // 96

	inline constexpr float MAX_DELTA_L = 0.30f;				// Max |H_virtual - H_raw| in height levels (+-3.6 px at 1x).
	inline constexpr float CLIFF_STEP_L = 0.95f;			// Corner mismatch between cells that marks a cliff discontinuity.
	inline constexpr float BILATERAL_STEP_L = 1.95f;		// Step threshold across which smoothing and tangents do not bleed.
	inline constexpr float SLUMP_DURATION_S = 0.50f;		// Smooth animated crater slump duration (seconds).
	inline constexpr float GRAD_ENCODE_RANGE = 4.0f;		// RG16 encodes g in [-2.0, +2.0] levels/cell via 0.5 + g / 4.0.
	inline constexpr float LEVEL_PER_CELL = 104.0f / 256.0f; // Height of one level over one cell width (leptons/leptons).
	inline constexpr float MAX_RESIDUAL_RAD = 0.18f;		// Max render-only residual vehicle pitch/roll adjustment (radians).

	// Cell corners match RampCorners::Levels[ramp][0..3]:
	//   0: (cx,   cy  ) top
	//   1: (cx+1, cy  ) right
	//   2: (cx+1, cy+1) bottom
	//   3: (cx,   cy+1) left
	struct CellInput
	{
		float Corner[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		uint8_t Morphable = 0;		// 1 = open morphable ground; 0 = rigid pin (cliff, building, wall, road, bridge, water, etc.).
		uint8_t Ramp = 0;			// Stock RampType (0..20).
		uint8_t SlumpActive = 0;	// 1 = active animated SoilFX slump covers this cell.
		uint8_t Pad = 0;
	};

	struct SlumpEntry
	{
		int CellX = 0;
		int CellY = 0;
		float StartS = 0.0f;
		float DurationS = SLUMP_DURATION_S;
		float OldCorner[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		float NewCorner[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	};

	inline float Ease_Out_Cubic(float t)
	{
		float const u = std::clamp(t, 0.0f, 1.0f);
		float const inv = 1.0f - u;
		return 1.0f - inv * inv * inv;
	}

	inline void Evaluate_Slump(SlumpEntry const & e, float now_s, float out_c[4])
	{
		float age = now_s - e.StartS;
		if (age < -5000.0f) {
			age += 10000.0f; // Match cliffcollapse Clock() fmod(10000.0) wrap.
		}
		float const dur = (e.DurationS > 1.0e-4f) ? e.DurationS : SLUMP_DURATION_S;
		float const w = Ease_Out_Cubic(age / dur);
		for (int k = 0; k < 4; ++k) {
			out_c[k] = e.OldCorner[k] + (e.NewCorner[k] - e.OldCorner[k]) * w;
		}
	}

	inline void Retarget_Slump(SlumpEntry & e, float now_s, float const new_c[4], float duration_s = SLUMP_DURATION_S)
	{
		float cur[4];
		Evaluate_Slump(e, now_s, cur);
		for (int k = 0; k < 4; ++k) {
			e.OldCorner[k] = cur[k];
			e.NewCorner[k] = new_c[k];
		}
		e.StartS = now_s;
		e.DurationS = (duration_s > 1.0e-4f) ? duration_s : SLUMP_DURATION_S;
	}

	inline bool Slump_Expired(SlumpEntry const & e, float now_s, float grace_s = 0.10f)
	{
		float age = now_s - e.StartS;
		if (age < -5000.0f) {
			age += 10000.0f;
		}
		return age > e.DurationS + grace_s;
	}

	struct VertexState
	{
		float HRaw = 0.0f;			// Consensus raw corner height (levels).
		float HSmooth = 0.0f;		// Smoothed height clamped to |HSmooth - HRaw| <= MAX_DELTA_L.
		float Hx = 0.0f;			// Fritsch-Carlson monotonic C1 tangent dH/dx (levels/cell).
		float Hy = 0.0f;			// Fritsch-Carlson monotonic C1 tangent dH/dy (levels/cell).
		uint8_t Pin = 1;			// 1 = pinned (DeltaH == 0).
		uint8_t CliffDisc = 0;		// 1 = incident cells disagree by >= CLIFF_STEP_L.
	};

	inline uint16_t Encode_Grad(float g)
	{
		float const norm = std::clamp(0.5f + g / GRAD_ENCODE_RANGE, 0.0f, 1.0f);
		return static_cast<uint16_t>(std::clamp(std::lround(norm * 65535.0f), 0L, 65535L));
	}

	inline float Decode_Grad(uint16_t code)
	{
		return (static_cast<float>(code) / 65535.0f - 0.5f) * GRAD_ENCODE_RANGE;
	}

	// Converts a map-space residual slope (dhx, dhy in levels/cell) into render-only voxel-body-local
	// Pitch (positive = nose up) and Roll (positive = left side up, matching Matrix3D::Rotate_X).
	// facing_rad matches DirType::As_Radian32(): 0 = East (+mapX), +pi/2 = North (-mapY), -pi/2 = South (+mapY), pi = West (-mapX).
	inline void Compute_Residual_Pitch_Roll(float dhx, float dhy, float facing_rad, float & out_pitch, float & out_roll)
	{
		float const c = std::cos(facing_rad);
		float const s = std::sin(facing_rad);
		// Forward unit vector in (mapX, mapY): (c, -s). Left (+Y_body) unit vector in (mapX, mapY): (-s, -c).
		float const slope_fwd = (dhx * c - dhy * s) * LEVEL_PER_CELL;
		float const slope_left = (-dhx * s - dhy * c) * LEVEL_PER_CELL;
		out_pitch = std::clamp(std::atan(slope_fwd), -MAX_RESIDUAL_RAD, MAX_RESIDUAL_RAD);
		out_roll = std::clamp(std::atan(slope_left), -MAX_RESIDUAL_RAD, MAX_RESIDUAL_RAD);
	}

	class Field
	{
	public:
		int W = 0;
		int H = 0;
		std::vector<CellInput> Cells;
		std::vector<uint8_t> Rigid; // W * H: 1 = drawn as rigid stock quad (not morphable or touches a CliffDisc vertex).
		std::vector<VertexState> Verts; // (W + 1) * (H + 1)

		void Resize(int w, int h)
		{
			W = std::max(0, w);
			H = std::max(0, h);
			Cells.assign(static_cast<size_t>(W) * static_cast<size_t>(H), CellInput{});
			Rigid.assign(static_cast<size_t>(W) * static_cast<size_t>(H), uint8_t(1));
			Verts.assign(static_cast<size_t>(W + 1) * static_cast<size_t>(H + 1), VertexState{});
		}

		void Clear()
		{
			std::fill(Cells.begin(), Cells.end(), CellInput{});
			std::fill(Rigid.begin(), Rigid.end(), uint8_t(1));
			std::fill(Verts.begin(), Verts.end(), VertexState{});
		}

		CellInput & Cell_At(int cx, int cy)
		{
			return Cells[static_cast<size_t>(cy) * static_cast<size_t>(W) + static_cast<size_t>(cx)];
		}

		CellInput const & Cell_At(int cx, int cy) const
		{
			return Cells[static_cast<size_t>(cy) * static_cast<size_t>(W) + static_cast<size_t>(cx)];
		}

		uint8_t & Rigid_At(int cx, int cy)
		{
			return Rigid[static_cast<size_t>(cy) * static_cast<size_t>(W) + static_cast<size_t>(cx)];
		}

		uint8_t Rigid_At(int cx, int cy) const
		{
			return Rigid[static_cast<size_t>(cy) * static_cast<size_t>(W) + static_cast<size_t>(cx)];
		}

		VertexState & Vert_At(int vx, int vy)
		{
			return Verts[static_cast<size_t>(vy) * static_cast<size_t>(W + 1) + static_cast<size_t>(vx)];
		}

		VertexState const & Vert_At(int vx, int vy) const
		{
			return Verts[static_cast<size_t>(vy) * static_cast<size_t>(W + 1) + static_cast<size_t>(vx)];
		}

		// Rebuilds vertex states affecting cells [x0, x1) x [y0, y1). Callers should ensure CellInput
		// is populated within [x0 - 3, x1 + 3) x [y0 - 3, y1 + 3) (clamped to [0, W) x [0, H)).
		void Update_Rect(int x0, int y0, int x1, int y1)
		{
			if (W <= 0 || H <= 0) {
				return;
			}
			int const cx0 = std::clamp(x0, 0, W);
			int const cy0 = std::clamp(y0, 0, H);
			int const cx1 = std::clamp(x1, cx0, W);
			int const cy1 = std::clamp(y1, cy0, H);
			if (cx0 >= cx1 || cy0 >= cy1) {
				return;
			}

			// Pass 1a: consensus corner height and CliffDisc with 3-vertex halo.
			int const vx0_p1a = std::max(0, cx0 - 3);
			int const vy0_p1a = std::max(0, cy0 - 3);
			int const vx1_p1a = std::min(W, cx1 + 3);
			int const vy1_p1a = std::min(H, cy1 + 3);
			for (int vy = vy0_p1a; vy <= vy1_p1a; ++vy) {
				for (int vx = vx0_p1a; vx <= vx1_p1a; ++vx) {
					float h_min = 1.0e9f;
					float h_max = -1.0e9f;
					int count = 0;
					auto visit = [&](int cx, int cy, int corner_idx) {
						if (cx < 0 || cy < 0 || cx >= W || cy >= H) {
							return;
						}
						float const ch = Cell_At(cx, cy).Corner[corner_idx];
						h_min = std::min(h_min, ch);
						h_max = std::max(h_max, ch);
						++count;
					};
					visit(vx - 1, vy - 1, 2);
					visit(vx,     vy - 1, 3);
					visit(vx - 1, vy,     1);
					visit(vx,     vy,     0);
					VertexState & v = Vert_At(vx, vy);
					if (count == 0) {
						v = VertexState{};
						continue;
					}
					v.CliffDisc = (h_max - h_min >= CLIFF_STEP_L) ? 1 : 0;
					v.HRaw = h_min;
				}
			}

			// Pass 1b: mark rigid cells (non-morphable OR touching any CliffDisc vertex) with 3-cell halo.
			int const rc_x0 = std::max(0, cx0 - 3);
			int const rc_y0 = std::max(0, cy0 - 3);
			int const rc_x1 = std::min(W, cx1 + 3);
			int const rc_y1 = std::min(H, cy1 + 3);
			for (int cy = rc_y0; cy < rc_y1; ++cy) {
				for (int cx = rc_x0; cx < rc_x1; ++cx) {
					bool const cliff_touch = Vert_At(cx, cy).CliffDisc != 0
						|| Vert_At(cx + 1, cy).CliffDisc != 0
						|| Vert_At(cx, cy + 1).CliffDisc != 0
						|| Vert_At(cx + 1, cy + 1).CliffDisc != 0;
					Rigid_At(cx, cy) = (Cell_At(cx, cy).Morphable == 0 || cliff_touch) ? 1 : 0;
				}
			}

			// Pass 1c: pin every vertex on the boundary, on a CliffDisc, or incident to any Rigid cell (halo 2).
			// Guarantees every shared edge between a meshed cell and a stock rigid quad has both endpoints pinned.
			int const vx0_p1c = std::max(0, cx0 - 2);
			int const vy0_p1c = std::max(0, cy0 - 2);
			int const vx1_p1c = std::min(W, cx1 + 2);
			int const vy1_p1c = std::min(H, cy1 + 2);
			for (int vy = vy0_p1c; vy <= vy1_p1c; ++vy) {
				for (int vx = vx0_p1c; vx <= vx1_p1c; ++vx) {
					int count = 0;
					bool any_rigid = false;
					auto check_cell = [&](int cx, int cy) {
						if (cx < 0 || cy < 0 || cx >= W || cy >= H) {
							return;
						}
						if (Rigid_At(cx, cy) != 0) {
							any_rigid = true;
						}
						++count;
					};
					check_cell(vx - 1, vy - 1);
					check_cell(vx,     vy - 1);
					check_cell(vx - 1, vy);
					check_cell(vx,     vy);
					VertexState & v = Vert_At(vx, vy);
					v.Pin = (any_rigid || v.CliffDisc != 0 || count < 4) ? 1 : 0;
				}
			}

			// Pass 2: cliff-preserving 3x3 cubic B-spline knot filter ([1,4,1] x [1,4,1] / 36) with 1-vertex halo.
			int const vx0_p2 = std::max(0, cx0 - 1);
			int const vy0_p2 = std::max(0, cy0 - 1);
			int const vx1_p2 = std::min(W, cx1 + 1);
			int const vy1_p2 = std::min(H, cy1 + 1);
			static constexpr float kW[3] = { 1.0f, 4.0f, 1.0f };
			for (int vy = vy0_p2; vy <= vy1_p2; ++vy) {
				for (int vx = vx0_p2; vx <= vx1_p2; ++vx) {
					VertexState & v = Vert_At(vx, vy);
					if (v.Pin != 0) {
						v.HSmooth = v.HRaw;
						continue;
					}
					float const h0 = v.HRaw;
					float sum = 0.0f;
					for (int dy = -1; dy <= 1; ++dy) {
						int const ny = vy + dy;
						float const wy = kW[dy + 1];
						for (int dx = -1; dx <= 1; ++dx) {
							int const nx = vx + dx;
							float const w = wy * kW[dx + 1];
							float nh = h0;
							if (nx >= 0 && ny >= 0 && nx <= W && ny <= H) {
								VertexState const & nb = Vert_At(nx, ny);
								if (nb.CliffDisc == 0 && std::fabs(nb.HRaw - h0) < BILATERAL_STEP_L) {
									nh = nb.HRaw;
								}
							}
							sum += w * nh;
						}
					}
					float const dh = std::clamp(sum * (1.0f / 36.0f) - h0, -MAX_DELTA_L, MAX_DELTA_L);
					v.HSmooth = h0 + dh;
				}
			}

			// Pass 3: Fritsch-Carlson monotonic shared vertex tangents (Hx, Hy) covering [cx0..cx1] x [cy0..cy1].
			for (int vy = cy0; vy <= cy1; ++vy) {
				for (int vx = cx0; vx <= cx1; ++vx) {
					VertexState & v = Vert_At(vx, vy);
					if (v.CliffDisc != 0) {
						v.Hx = 0.0f;
						v.Hy = 0.0f;
						continue;
					}
					float const hc = v.HSmooth;
					// Tangent along map X.
					bool hasL = false;
					bool hasR = false;
					float dL = 0.0f;
					float dR = 0.0f;
					if (vx > 0) {
						VertexState const & vl = Vert_At(vx - 1, vy);
						if (vl.CliffDisc == 0 && std::fabs(hc - vl.HSmooth) < BILATERAL_STEP_L) {
							hasL = true;
							dL = hc - vl.HSmooth;
						}
					}
					if (vx < W) {
						VertexState const & vr = Vert_At(vx + 1, vy);
						if (vr.CliffDisc == 0 && std::fabs(vr.HSmooth - hc) < BILATERAL_STEP_L) {
							hasR = true;
							dR = vr.HSmooth - hc;
						}
					}
					if (hasL && hasR) {
						v.Hx = (dL * dR <= 0.0f) ? 0.0f : (2.0f * dL * dR) / (dL + dR);
					} else if (hasL) {
						v.Hx = 0.5f * dL;
					} else if (hasR) {
						v.Hx = 0.5f * dR;
					} else {
						v.Hx = 0.0f;
					}
					// Tangent along map Y.
					bool hasU = false;
					bool hasD = false;
					float dU = 0.0f;
					float dD = 0.0f;
					if (vy > 0) {
						VertexState const & vu = Vert_At(vx, vy - 1);
						if (vu.CliffDisc == 0 && std::fabs(hc - vu.HSmooth) < BILATERAL_STEP_L) {
							hasU = true;
							dU = hc - vu.HSmooth;
						}
					}
					if (vy < H) {
						VertexState const & vd = Vert_At(vx, vy + 1);
						if (vd.CliffDisc == 0 && std::fabs(vd.HSmooth - hc) < BILATERAL_STEP_L) {
							hasD = true;
							dD = vd.HSmooth - hc;
						}
					}
					if (hasU && hasD) {
						v.Hy = (dU * dD <= 0.0f) ? 0.0f : (2.0f * dU * dD) / (dU + dD);
					} else if (hasU) {
						v.Hy = 0.5f * dU;
					} else if (hasD) {
						v.Hy = 0.5f * dD;
					} else {
						v.Hy = 0.0f;
					}
				}
			}
		}

		// Raw bilinear height and gradient of a cell's stock corners (used for rigid cells and residual tilt).
		void Eval_Raw(int cx, int cy, float u, float v, float & out_h, float & out_hx, float & out_hy) const
		{
			CellInput const & ci = Cell_At(cx, cy);
			float const c00 = ci.Corner[0];
			float const c10 = ci.Corner[1];
			float const c11 = ci.Corner[2];
			float const c01 = ci.Corner[3];
			float const top = c00 + (c10 - c00) * u;
			float const bot = c01 + (c11 - c01) * u;
			out_h = top + (bot - top) * v;
			out_hx = (c10 - c00) * (1.0f - v) + (c11 - c01) * v;
			out_hy = (c01 - c00) * (1.0f - u) + (c11 - c10) * u;
		}

		// Evaluates virtual terrain height H(u,v) and analytic gradient (dH/du, dH/dv) using bicubic
		// Hermite (zero twist) with the watertight pinned-edge rule: any edge whose both endpoints are
		// pinned uses the exact linear chord tangent so adjacent rigid stock quads meet with 0 seam error.
		void Eval_Cell(int cx, int cy, float u, float v, float & out_h, float & out_hx, float & out_hy) const
		{
			if (cx < 0 || cy < 0 || cx >= W || cy >= H) {
				out_h = 0.0f;
				out_hx = 0.0f;
				out_hy = 0.0f;
				return;
			}
			u = std::clamp(u, 0.0f, 1.0f);
			v = std::clamp(v, 0.0f, 1.0f);

			VertexState const & v00 = Vert_At(cx,     cy);
			VertexState const & v10 = Vert_At(cx + 1, cy);
			VertexState const & v01 = Vert_At(cx,     cy + 1);
			VertexState const & v11 = Vert_At(cx + 1, cy + 1);

			if (Rigid_At(cx, cy) != 0) {
				Eval_Raw(cx, cy, u, v, out_h, out_hx, out_hy);
				return;
			}

			float const h00 = v00.HSmooth;
			float const h10 = v10.HSmooth;
			float const h01 = v01.HSmooth;
			float const h11 = v11.HSmooth;

			float hx00 = v00.Hx, hx10 = v10.Hx, hx01 = v01.Hx, hx11 = v11.Hx;
			float hy00 = v00.Hy, hy10 = v10.Hy, hy01 = v01.Hy, hy11 = v11.Hy;

			// Watertight pinned-edge rule: linearize edge-parallel tangents when both endpoints are pinned.
			if (v00.Pin != 0 && v10.Pin != 0) {
				hx00 = hx10 = h10 - h00;
			}
			if (v01.Pin != 0 && v11.Pin != 0) {
				hx01 = hx11 = h11 - h01;
			}
			if (v00.Pin != 0 && v01.Pin != 0) {
				hy00 = hy01 = h01 - h00;
			}
			if (v10.Pin != 0 && v11.Pin != 0) {
				hy10 = hy11 = h11 - h10;
			}

			float const u2 = u * u, u3 = u2 * u;
			float const v2 = v * v, v3 = v2 * v;

			float const hu00 = 2.0f * u3 - 3.0f * u2 + 1.0f;
			float const hu10 = u3 - 2.0f * u2 + u;
			float const hu01 = -2.0f * u3 + 3.0f * u2;
			float const hu11 = u3 - u2;

			float const dhu00 = 6.0f * u2 - 6.0f * u;
			float const dhu10 = 3.0f * u2 - 4.0f * u + 1.0f;
			float const dhu01 = -6.0f * u2 + 6.0f * u;
			float const dhu11 = 3.0f * u2 - 2.0f * u;

			float const hv00 = 2.0f * v3 - 3.0f * v2 + 1.0f;
			float const hv10 = v3 - 2.0f * v2 + v;
			float const hv01 = -2.0f * v3 + 3.0f * v2;
			float const hv11 = v3 - v2;

			float const dhv00 = 6.0f * v2 - 6.0f * v;
			float const dhv10 = 3.0f * v2 - 4.0f * v + 1.0f;
			float const dhv01 = -6.0f * v2 + 6.0f * v;
			float const dhv11 = 3.0f * v2 - 2.0f * v;

			// Row curves along u (values + d/du) and cross-tangent curves along u.
			float const p0 = hu00 * h00 + hu10 * hx00 + hu01 * h10 + hu11 * hx10;
			float const p1 = hu00 * h01 + hu10 * hx01 + hu01 * h11 + hu11 * hx11;
			float const dp0 = dhu00 * h00 + dhu10 * hx00 + dhu01 * h10 + dhu11 * hx10;
			float const dp1 = dhu00 * h01 + dhu10 * hx01 + dhu01 * h11 + dhu11 * hx11;

			// Linear blend of perpendicular Y tangents across u (zero twist hxy = 0).
			float const m0 = hu00 * hy00 + hu01 * hy10;
			float const m1 = hu00 * hy01 + hu01 * hy11;
			float const dm0 = dhu00 * hy00 + dhu01 * hy10;
			float const dm1 = dhu00 * hy01 + dhu01 * hy11;

			float h = hv00 * p0 + hv10 * m0 + hv01 * p1 + hv11 * m1;
			float hx = hv00 * dp0 + hv10 * dm0 + hv01 * dp1 + hv11 * dm1;
			float hy = dhv00 * p0 + dhv10 * m0 + dhv01 * p1 + dhv11 * m1;

			// Safety clamp against raw bilinear height.
			float h_raw, rhx, rhy;
			Eval_Raw(cx, cy, u, v, h_raw, rhx, rhy);
			h = std::clamp(h, h_raw - MAX_DELTA_L, h_raw + MAX_DELTA_L);

			out_h = h;
			out_hx = hx;
			out_hy = hy;
		}

		// Fast heights-only 5x5 grid evaluation matching Eval_Cell at (i/4, j/4) without derivative math.
		void Eval_Cell_Heights_5x5(int cx, int cy, float out_h[VERTS_PER_CELL]) const
		{
			if (cx < 0 || cy < 0 || cx >= W || cy >= H) {
				for (int k = 0; k < VERTS_PER_CELL; ++k) out_h[k] = 0.0f;
				return;
			}
			CellInput const & ci = Cell_At(cx, cy);
			float const c00 = ci.Corner[0];
			float const c10 = ci.Corner[1];
			float const c11 = ci.Corner[2];
			float const c01 = ci.Corner[3];
			if (Rigid_At(cx, cy) != 0) {
				for (int j = 0; j < VERTS_PER_SIDE; ++j) {
					float const v = static_cast<float>(j) * 0.25f;
					float const l = c00 + (c01 - c00) * v;
					float const r = c10 + (c11 - c10) * v;
					for (int i = 0; i < VERTS_PER_SIDE; ++i) {
						float const u = static_cast<float>(i) * 0.25f;
						out_h[j * VERTS_PER_SIDE + i] = l + (r - l) * u;
					}
				}
				return;
			}

			VertexState const & v00 = Vert_At(cx,     cy);
			VertexState const & v10 = Vert_At(cx + 1, cy);
			VertexState const & v01 = Vert_At(cx,     cy + 1);
			VertexState const & v11 = Vert_At(cx + 1, cy + 1);
			float const h00 = v00.HSmooth;
			float const h10 = v10.HSmooth;
			float const h01 = v01.HSmooth;
			float const h11 = v11.HSmooth;

			float hx00 = v00.Hx, hx10 = v10.Hx, hx01 = v01.Hx, hx11 = v11.Hx;
			float hy00 = v00.Hy, hy10 = v10.Hy, hy01 = v01.Hy, hy11 = v11.Hy;
			if (v00.Pin != 0 && v10.Pin != 0) hx00 = hx10 = h10 - h00;
			if (v01.Pin != 0 && v11.Pin != 0) hx01 = hx11 = h11 - h01;
			if (v00.Pin != 0 && v01.Pin != 0) hy00 = hy01 = h01 - h00;
			if (v10.Pin != 0 && v11.Pin != 0) hy10 = hy11 = h11 - h10;

			// Precomputed 1D cubic Hermite basis values at t = 0, 0.25, 0.5, 0.75, 1.0.
			static constexpr float H00[5] = { 1.0f, 0.84375f, 0.5f, 0.15625f, 0.0f };
			static constexpr float H10[5] = { 0.0f, 0.140625f, 0.125f, 0.046875f, 0.0f };
			static constexpr float H01[5] = { 0.0f, 0.15625f, 0.5f, 0.84375f, 1.0f };
			static constexpr float H11[5] = { 0.0f, -0.046875f, -0.125f, -0.140625f, 0.0f };

			float p0[5], p1[5], m0[5], m1[5];
			for (int i = 0; i < 5; ++i) {
				p0[i] = H00[i] * h00 + H10[i] * hx00 + H01[i] * h10 + H11[i] * hx10;
				p1[i] = H00[i] * h01 + H10[i] * hx01 + H01[i] * h11 + H11[i] * hx11;
				m0[i] = H00[i] * hy00 + H01[i] * hy10;
				m1[i] = H00[i] * hy01 + H01[i] * hy11;
			}
			for (int j = 0; j < 5; ++j) {
				float const v = static_cast<float>(j) * 0.25f;
				float const l = c00 + (c01 - c00) * v;
				float const r = c10 + (c11 - c10) * v;
				float const hv00 = H00[j], hv10 = H10[j], hv01 = H01[j], hv11 = H11[j];
				for (int i = 0; i < 5; ++i) {
					float const u = static_cast<float>(i) * 0.25f;
					float const h_raw = l + (r - l) * u;
					float const h = hv00 * p0[i] + hv10 * m0[i] + hv01 * p1[i] + hv11 * m1[i];
					out_h[j * 5 + i] = std::clamp(h, h_raw - MAX_DELTA_L, h_raw + MAX_DELTA_L);
				}
			}
		}

		// Returns true iff the cell should be rendered as a 4x4 sub-cell virtual GPU mesh rather than a stock quad.
		// Flat clear plains far from slopes/craters stay strictly planar 2-triangle stock quads.
		bool Cell_Wants_Mesh(int cx, int cy) const
		{
			if (cx < 0 || cy < 0 || cx >= W || cy >= H) {
				return false;
			}
			if (Rigid_At(cx, cy) != 0) {
				return false;
			}
			CellInput const & ci = Cell_At(cx, cy);
			VertexState const & v00 = Vert_At(cx,     cy);
			VertexState const & v10 = Vert_At(cx + 1, cy);
			VertexState const & v01 = Vert_At(cx,     cy + 1);
			VertexState const & v11 = Vert_At(cx + 1, cy + 1);
			if (ci.Ramp != 0 || ci.SlumpActive != 0) {
				return true;
			}
			auto active_v = [](VertexState const & v) {
				return std::fabs(v.HSmooth - v.HRaw) > 0.002f
					|| std::fabs(v.Hx) > 0.002f
					|| std::fabs(v.Hy) > 0.002f;
			};
			return active_v(v00) || active_v(v10) || active_v(v01) || active_v(v11);
		}

		void Sample_Delta_And_Residual_Grad(float fx, float fy, float & out_dh, float & out_dhx, float & out_dhy) const
		{
			out_dh = 0.0f;
			out_dhx = 0.0f;
			out_dhy = 0.0f;
			if (W <= 0 || H <= 0) {
				return;
			}
			int const cx = static_cast<int>(std::floor(fx));
			int const cy = static_cast<int>(std::floor(fy));
			if (cx < 0 || cy < 0 || cx >= W || cy >= H) {
				return;
			}
			float const u = std::clamp(fx - static_cast<float>(cx), 0.0f, 1.0f);
			float const v = std::clamp(fy - static_cast<float>(cy), 0.0f, 1.0f);
			float hv, hvx, hvy;
			float hr, hrx, hry;
			Eval_Cell(cx, cy, u, v, hv, hvx, hvy);
			Eval_Raw(cx, cy, u, v, hr, hrx, hry);
			out_dh = hv - hr;
			out_dhx = hvx - hrx;
			out_dhy = hvy - hry;
		}
	};

	// Composites a ramp record's 48x24 diamond (576 bytes) and optional ExtraData into a 48 x (24 + box_top)
	// RG8 atlas image (R = palette index, G = 255), filling empty pixels by 4-connected BFS nearest neighbor.
	inline void Build_Ramp_Art_Box(
		uint8_t const * diamond_576,
		uint8_t const * extra_px, int extra_w, int extra_h, int extra_ox, int extra_oy,
		int & out_box_top, int & out_rows, std::vector<uint8_t> & out_rg8)
	{
		int const top_neg = (extra_px != nullptr && extra_w > 0 && extra_h > 0) ? std::min(extra_oy, 0) : 0;
		out_box_top = -top_neg;
		out_rows = 24 + out_box_top;

		size_t const total = size_t(48) * size_t(out_rows);
		std::vector<uint8_t> art(total, 0);

		if (diamond_576 != nullptr) {
			uint8_t const * src = diamond_576;
			for (int y = 0; y < 24; ++y) {
				int half = 0;
				if (y <= 11) {
					half = 2 * (y + 1);
				} else if (y <= 22) {
					half = 2 * (23 - y);
				}
				int const min_x = 24 - half;
				int const max_x = 24 + half;
				int const by = y + out_box_top;
				for (int x = min_x; x < max_x; ++x) {
					uint8_t const px = *src++;
					if (px != 0 && by >= 0 && by < out_rows) {
						art[size_t(by) * 48u + size_t(x)] = px;
					}
				}
			}
		}

		if (extra_px != nullptr && extra_w > 0 && extra_h > 0) {
			for (int ey = 0; ey < extra_h; ++ey) {
				int const by = extra_oy + ey + out_box_top;
				if (by < 0 || by >= out_rows) {
					continue;
				}
				for (int ex = 0; ex < extra_w; ++ex) {
					int const bx = extra_ox + ex;
					if (bx < 0 || bx >= 48) {
						continue;
					}
					uint8_t const px = extra_px[size_t(ey) * size_t(extra_w) + size_t(ex)];
					if (px != 0) {
						art[size_t(by) * 48u + size_t(bx)] = px;
					}
				}
			}
		}

		// Deterministic 4-connected BFS nearest-neighbor fill so zero index-0 pixels remain anywhere in ArtBox.
		static constexpr int kDx[4] = { -1, 1, 0, 0 };
		static constexpr int kDy[4] = { 0, 0, -1, 1 };
		std::vector<int> queue;
		queue.reserve(total);
		for (size_t i = 0; i < total; ++i) {
			if (art[i] != 0) {
				queue.push_back(static_cast<int>(i));
			}
		}
		for (size_t head = 0; head < queue.size(); ++head) {
			int const cur = queue[head];
			int const x = cur % 48;
			int const y = cur / 48;
			uint8_t const val = art[static_cast<size_t>(cur)];
			for (int d = 0; d < 4; ++d) {
				int const nx = x + kDx[d];
				int const ny = y + kDy[d];
				if (nx >= 0 && nx < 48 && ny >= 0 && ny < out_rows) {
					int const ni = ny * 48 + nx;
					if (art[static_cast<size_t>(ni)] == 0) {
						art[static_cast<size_t>(ni)] = val;
						queue.push_back(ni);
					}
				}
			}
		}

		out_rg8.resize(total * 2u);
		for (size_t i = 0; i < total; ++i) {
			out_rg8[i * 2u + 0] = art[i];
			out_rg8[i * 2u + 1] = (art[i] != 0) ? uint8_t(255) : uint8_t(0);
		}
	}
}
