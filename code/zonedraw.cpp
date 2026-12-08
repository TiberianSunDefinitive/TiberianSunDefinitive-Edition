/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "zonedraw.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "cell.h"
#include "coord.h"
#include "dsurface.h"
#include "globals.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "house.h"
#include "mapbounds.h"
#include "rgb.h"
#include "spawner.h"
#include "surface.h"
#include "tactical.h"
#include "zonemode.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
	using ShrinkZone::Circle;

	constexpr int N = 192;
	constexpr float TWO_PI = 6.28318530718f;
	constexpr int WALL_LIFT = 150;						// Leptons: the top of the wall above the ground.

	struct View
	{
		float W;
		float H;
		float ScrollX;
		float ScrollY;
		bool Gpu;
		Surface * Cpu;
	};

	struct Ring
	{
		float X[N];
		float Y[N];
		int WX[N];
		int WY[N];
		bool Vis[N];
	};

	float _Cos[N];
	float _Sin[N];
	bool _Ready = false;

	void Ready(void)
	{
		if (_Ready) {
			return;
		}
		for (int k = 0; k < N; k++) {
			float const angle = TWO_PI * (float)k / (float)N;
			_Cos[k] = std::cos(angle);
			_Sin[k] = std::sin(angle);
		}
		_Ready = true;
	}

	bool Ground_Height(int x, int y, int & z)
	{
		if (x < 0 || y < 0) {
			return(false);
		}
		Cell const cell((short)(x / CELL_LEPTON_W), (short)(y / CELL_LEPTON_H));
		if (!Map.In_Radar(cell)) {
			return(false);
		}
		CellClass * cellptr = &Map[cell];
		if (!Map.In_Playable_Radar(cellptr)) {
			return(false);
		}
		z = (int)cellptr->Get_Height(Point2D(x % CELL_LEPTON_W, y % CELL_LEPTON_H));
		return(true);
	}

	bool Radar_Ground_Height(int x, int y, int & z)
	{
		if (x < 0 || y < 0) {
			return(false);
		}
		Cell const cell((short)(x / CELL_LEPTON_W), (short)(y / CELL_LEPTON_H));
		if (!Map.In_Radar(cell)) {
			return(false);
		}
		z = (int)Map[cell].Get_Height(Point2D(x % CELL_LEPTON_W, y % CELL_LEPTON_H));
		return(true);
	}

	void Project_Point(View const & view, int wx, int wy, int z, float & sx, float & sy)
	{
		double const x = (double)wx;
		double const y = (double)wy;
		double const px = (x - y) * ((double)(ISO_TILE_PIXEL_W / 2) / (double)CELL_LEPTON_W);
		double const py = (x + y) * ((double)(ISO_TILE_PIXEL_H / 2) / (double)CELL_LEPTON_H) - (double)TacticalMap->Z_Lepton_To_Pixel(z);
		sx = (float)px - view.ScrollX;
		sy = (float)py - view.ScrollY;
	}

	// The circle on the ground, in view pixels. Every vertex is projected from its true unclamped
	// leptons so the ring always forms a smooth, closed screen-space polygon (even when arcs extend
	// off-map); off-array arcs interpolate height smoothly between their map-edge crossings.
	void Build_Ring(View const & view, Circle const & circle, int lift, Ring & ring)
	{
		int zs[N] = {};
		bool has_z[N] = {};
		int first_known = -1;
		for (int k = 0; k < N; k++) {
			int x = 0;
			int y = 0;
			ShrinkZone::Ring_Sample(circle, _Cos[k], _Sin[k], x, y);
			ring.WX[k] = x;
			ring.WY[k] = y;
			int z = 0;
			ring.Vis[k] = Ground_Height(x, y, z);
			if (ring.Vis[k] || Radar_Ground_Height(x, y, z)) {
				zs[k] = z;
				has_z[k] = true;
				if (first_known < 0) {
					first_known = k;
				}
			}
		}

		if (first_known >= 0) {
			int step = 0;
			while (step < N) {
				int const cur = (first_known + step) % N;
				if (has_z[cur]) {
					step++;
					continue;
				}
				int const prev = (cur + N - 1) % N;
				int run = 0;
				while (step + run < N && !has_z[(first_known + step + run) % N]) {
					run++;
				}
				int const next = (first_known + step + run) % N;
				int const za = zs[prev];
				int const zb = zs[next];
				for (int i = 0; i < run; i++) {
					int const idx = (cur + i) % N;
					zs[idx] = za + (zb - za) * (i + 1) / (run + 1);
				}
				step += run;
			}
		}

		for (int k = 0; k < N; k++) {
			Project_Point(view, ring.WX[k], ring.WY[k], zs[k] + lift, ring.X[k], ring.Y[k]);
		}
	}

	void Line(View const & view, float x0, float y0, float x1, float y1, float half, float r, float g, float b, float alpha, int layer)
	{
		if (alpha <= 0.002f) {
			return;
		}
		if ((x0 < -8.0f && x1 < -8.0f) || (y0 < -8.0f && y1 < -8.0f) || (x0 > view.W + 8.0f && x1 > view.W + 8.0f) || (y0 > view.H + 8.0f && y1 > view.H + 8.0f)) {
			return;
		}
		if (view.Gpu) {
			GpuPost_Add_Overlay_Line(x0, y0, x1, y1, half, r, g, b, alpha, layer);
		} else if (view.Cpu != nullptr) {
			int const col = DSurface::Build_Hicolor_Pixel(
				(unsigned char)std::clamp((int)std::lround(r * 255.0f), 0, 255),
				(unsigned char)std::clamp((int)std::lround(g * 255.0f), 0, 255),
				(unsigned char)std::clamp((int)std::lround(b * 255.0f), 0, 255));
			Point2D const p0((int)std::lround(x0), (int)std::lround(y0));
			Point2D const p1((int)std::lround(x1), (int)std::lround(y1));
			view.Cpu->Draw_Line(TacticalRect, p0, p1, col);
		}
	}

	// Finds the playable-edge point between an on-map sample (ax, ay) and an off-map sample (bx, by).
	bool Clip_Ring_Edge(View const & view, int ax, int ay, int bx, int by, int lift, float & ox, float & oy)
	{
		int lx = ax, ly = ay;
		int rx = bx, ry = by;
		int lz = 0;
		if (!Ground_Height(lx, ly, lz)) {
			return(false);
		}
		for (int step = 0; step < 5; step++) {
			int const mx = lx + (rx - lx) / 2;
			int const my = ly + (ry - ly) / 2;
			int mz = 0;
			if (Ground_Height(mx, my, mz)) {
				lx = mx;
				ly = my;
				lz = mz;
			} else {
				rx = mx;
				ry = my;
			}
		}
		Project_Point(view, lx, ly, lz + lift, ox, oy);
		return(true);
	}

	// A closed ring as lines clipped cleanly to the playable map edge. dash > 1 draws dashes.
	void Stroke(View const & view, Ring const & ring, int lift, float half, float r, float g, float b, float alpha, int layer, int dash)
	{
		for (int k = 0; k < N; k++) {
			int const j = (k + 1) % N;
			if (!ring.Vis[k] && !ring.Vis[j]) {
				continue;
			}
			if (dash > 1 && ((k / dash) & 1) != 0) {
				continue;
			}
			if (ring.Vis[k] && ring.Vis[j]) {
				Line(view, ring.X[k], ring.Y[k], ring.X[j], ring.Y[j], half, r, g, b, alpha, layer);
			} else if (ring.Vis[k]) {
				float ex = 0.0f, ey = 0.0f;
				if (Clip_Ring_Edge(view, ring.WX[k], ring.WY[k], ring.WX[j], ring.WY[j], lift, ex, ey)) {
					Line(view, ring.X[k], ring.Y[k], ex, ey, half, r, g, b, alpha, layer);
				}
			} else {
				float ex = 0.0f, ey = 0.0f;
				if (Clip_Ring_Edge(view, ring.WX[j], ring.WY[j], ring.WX[k], ring.WY[k], lift, ex, ey)) {
					Line(view, ex, ey, ring.X[j], ring.Y[j], half, r, g, b, alpha, layer);
				}
			}
		}
	}

	// The wall: a dark edge for contrast on any ground, a soft body, a bright core on the ground, a faint top and posts between.
	void Wall(View const & view, Circle const & circle, Ring const & ground, float pulse)
	{
		if (!view.Gpu) {
			// Lightweight Classic 1999 polyline: crisp ground boundary without GPU glow layers.
			Stroke(view, ground, 0, 1.0f, 0.43f, 0.90f, 1.0f, 1.0f, GPU_WEATHER_ALPHA, 1);
			return;
		}
		static Ring top;
		Build_Ring(view, circle, WALL_LIFT, top);
		Stroke(view, ground, 0, 4.2f, 0.0f, 0.02f, 0.06f, 0.34f, GPU_WEATHER_ALPHA, 1);
		Stroke(view, ground, 0, 3.6f, 0.10f, 0.45f, 0.95f, 0.16f + 0.05f * pulse, GPU_WEATHER_ADD, 1);
		Stroke(view, top, WALL_LIFT, 1.1f, 0.35f, 0.80f, 1.0f, 0.22f, GPU_WEATHER_ALPHA, 1);
		for (int k = 0; k < N; k += 6) {
			if (ground.Vis[k] && top.Vis[k]) {
				Line(view, ground.X[k], ground.Y[k], top.X[k], top.Y[k], 0.8f, 0.35f, 0.80f, 1.0f, 0.14f, GPU_WEATHER_ALPHA);
			}
		}
		Stroke(view, ground, 0, 1.7f, 0.62f, 0.93f, 1.0f, 0.92f, GPU_WEATHER_ALPHA, 1);
	}

	// Smooth screen-space exterior fill over the playable map edge (Edge_Box_Screen_Rect): shares the
	// exact ground-projected polygon with Wall() and submits before Submit_Shroud_Overlay on GPU so
	// elevated north plateaus, cliffs, fog, unexplored shroud and soft map borders stay artifact-free.
	void Tint_Outside(View const & view, Circle const & circle, Ring const * ground, float alpha)
	{
		Rect const clip = TacticalMap->Edge_Box_Screen_Rect();
		if (!clip.Is_Valid()) {
			return;
		}
		float const bx0 = (float)std::max(clip.X - TacticalRect.X, 0);
		float const by0 = (float)std::max(clip.Y - TacticalRect.Y, 0);
		float const bx1 = (float)std::min(clip.X + clip.Width - TacticalRect.X, TacticalRect.Width);
		float const by1 = (float)std::min(clip.Y + clip.Height - TacticalRect.Y, TacticalRect.Height);
		if (bx1 <= bx0 || by1 <= by0) {
			return;
		}

		bool const has_ring = circle.R > 0 && ground != nullptr;
		float const * px = has_ring ? ground->X : nullptr;
		float const * py = has_ring ? ground->Y : nullptr;
		int const count = has_ring ? N : 0;

		if (view.Gpu) {
			ShrinkZone::Exterior_Spans(px, py, count, bx0, by0, bx1, by1, 1,
				[&](float x0, float y0, float x1, float y1) {
					GpuPost_Add_Zone_Rect(x0, y0, x1, y1, 0.78f, 0.06f, 0.10f, alpha);
				});
		} else if (view.Cpu != nullptr) {
			RGBClass const cpu_red(200, 18, 26);
			unsigned int const cpu_opacity = (unsigned int)std::clamp((int)std::lround(alpha * 100.0f), 10, 35);
			ShrinkZone::Exterior_Spans(px, py, count, bx0, by0, bx1, by1, 2,
				[&](float x0, float y0, float x1, float y1) {
					int const rx0 = std::max(TacticalRect.X, TacticalRect.X + (int)std::lround(x0));
					int const ry0 = std::max(TacticalRect.Y, TacticalRect.Y + (int)std::lround(y0));
					int const rx1 = std::min(TacticalRect.X + TacticalRect.Width, TacticalRect.X + (int)std::lround(x1));
					int const ry1 = std::min(TacticalRect.Y + TacticalRect.Height, TacticalRect.Y + (int)std::lround(y1));
					if (rx1 > rx0 && ry1 > ry0) {
						view.Cpu->Fill_Rect_Trans(Rect(rx0, ry0, rx1 - rx0, ry1 - ry0), cpu_red, cpu_opacity);
					}
				});
		}
	}

	void Arrow(View const & view, Circle const & circle, float pulse)
	{
		int z = 0;
		Ground_Height(circle.X, circle.Y, z);
		Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(Coord(circle.X, circle.Y, z));
		float const cx = view.W * 0.5f;
		float const cy = view.H * 0.5f;
		float dx = (float)pixel.X - view.ScrollX - cx;
		float dy = (float)pixel.Y - view.ScrollY - cy;
		float const length = std::sqrt(dx * dx + dy * dy);
		if (length < 60.0f) {
			return;
		}
		dx /= length;
		dy /= length;
		float const reach = std::min(length, std::min(view.W, view.H) * 0.36f);
		float const tx = cx + dx * reach;
		float const ty = cy + dy * reach;
		float const size = 22.0f;
		float const alpha = 0.55f + 0.35f * pulse;
		float const nx = -dy;
		float const ny = dx;
		Line(view, tx - dx * size * 2.0f, ty - dy * size * 2.0f, tx, ty, 2.2f, 1.0f, 0.35f, 0.30f, alpha, GPU_WEATHER_ALPHA);
		Line(view, tx, ty, tx - dx * size + nx * size * 0.7f, ty - dy * size + ny * size * 0.7f, 2.2f, 1.0f, 0.35f, 0.30f, alpha, GPU_WEATHER_ALPHA);
		Line(view, tx, ty, tx - dx * size - nx * size * 0.7f, ty - dy * size - ny * size * 0.7f, 2.2f, 1.0f, 0.35f, 0.30f, alpha, GPU_WEATHER_ALPHA);
	}

	// Radar: the pixels drawn at the last draw, handed back before the next.
	std::vector<Point2D> _RadarPixels;
	Circle _RadarCur;
	Circle _RadarNext;
	int _RadarFrame = -1000;
	bool _RadarNeedsRecord = true;
}


void ZoneDraw_World(Surface * surface)
{
	if (Debug_Map || PlayerPtr == NULL || TacticalMap == NULL) {
		return;
	}
	bool const use_gpu = GpuSprite_Skip_Cpu;
	if (!use_gpu && surface == nullptr) {
		return;
	}
	ZoneMode::StatusType status;
	if (!ZoneMode::Status(status)) {
		return;
	}
	Ready();

	View view;
	view.W = (float)TacticalRect.Width;
	view.H = (float)TacticalRect.Height;
	view.ScrollX = (float)TacticalMap->TacPixelX - 0.5f;
	view.ScrollY = (float)TacticalMap->TacPixelY - 0.5f;
	view.Gpu = use_gpu;
	view.Cpu = surface;

	float const seconds = (float)(Spawner_Render_Clock_Ms() % 100000u) / 1000.0f;
	float const pulse = 0.5f + 0.5f * std::sin(seconds * 3.0f);

	static Ring cur_ground;
	if (status.Cur.R > 0) {
		Build_Ring(view, status.Cur, 0, cur_ground);
		Tint_Outside(view, status.Cur, &cur_ground, 0.17f + 0.03f * pulse);
		Wall(view, status.Cur, cur_ground, pulse);
	} else {
		Tint_Outside(view, status.Cur, nullptr, 0.17f + 0.03f * pulse);
	}
	if (status.HasNext && status.Stage != ShrinkZone::STAGE_DONE && status.Next.R > 0 && status.Next != status.Cur) {
		static Ring next;
		Build_Ring(view, status.Next, 0, next);
		if (view.Gpu) {
			Stroke(view, next, 0, 2.4f, 0.0f, 0.0f, 0.0f, 0.22f, GPU_WEATHER_ALPHA, 4);
		}
		Stroke(view, next, 0, 1.0f, 0.95f, 0.97f, 1.0f, 0.72f, GPU_WEATHER_ALPHA, 4);
	}
	bool const watching = PlayerPtr->IsObserver || PlayerPtr->IsDefeated;
	if (!watching && status.OwnShortest > 0 && !status.Decided) {
		Arrow(view, status.Next.R > 0 ? status.Next : status.Cur, pulse);
	}
}


void ZoneDraw_Radar_Process(void)
{
	bool const mark = !_RadarPixels.empty();
	ZoneMode::StatusType status;
	bool const active = ZoneMode::Status(status) && Map.Is_Radar_Tactical();
	bool const changed = !active || status.Cur != _RadarCur || status.Next != _RadarNext || Frame - _RadarFrame >= 8 || Frame < _RadarFrame;
	if (mark && changed) {
		for (size_t index = 0; index < _RadarPixels.size(); index++) {
			Map.Radar_Pixel(_RadarPixels[index]);
		}
		_RadarPixels.clear();
		_RadarNeedsRecord = true;
	}
	if (active && changed) {
		_RadarCur = status.Cur;
		_RadarNext = status.Next;
		_RadarFrame = Frame;
		_RadarNeedsRecord = true;
	}
}


void ZoneDraw_Radar_Draw(Rect const & radar_rect)
{
	ZoneMode::StatusType status;
	if (PlayerPtr == NULL || Map.RadarSurface == NULL || !Map.Is_Radar_Tactical() || !ZoneMode::Status(status)) {
		return;
	}
	Ready();
	Rect const bounds = Map.RadarSurface->Get_Rect();
	int const bright = DSurface::Build_Hicolor_Pixel(110, 230, 255);
	int const pale = DSurface::Build_Hicolor_Pixel(235, 245, 255);
	int const danger_tint = DSurface::Build_Hicolor_Pixel(176, 32, 38);

	auto put = [&](int px, int py, int color) {
		Point2D const point(px, py);
		if (!bounds.Is_Point_Within(point)) {
			return;
		}
		Map.RadarSurface->Put_Pixel(point, color);
		if (_RadarNeedsRecord) {
			_RadarPixels.push_back(point);
		}
		Map.LastDrawRect = Intersect(Union(Map.LastDrawRect, Rect(point.X, point.Y, 1, 1) + radar_rect.Top_Left()), radar_rect);
	};

	// Subtly tint outside-zone playable radar cells with an idempotent stipple (restored on zone movement).
	for (int ry = bounds.Y; ry < bounds.Y + bounds.Height; ry++) {
		for (int rx = bounds.X; rx < bounds.X + bounds.Width; rx++) {
			if (((rx & 1) != 0) || ((((rx >> 1) + ry) & 1) != 0)) {
				continue;
			}
			Cell const cell = Map.Radar_Pixel_To_Cell(Point2D(rx, ry));
			if (!Map.In_Radar(cell) || !Map.In_Playable_Radar(cell)) {
				continue;
			}
			if (ShrinkZone::Cell_Outside(status.Cur, cell.X, cell.Y)) {
				put(rx, ry, danger_tint);
			}
		}
	}

	auto trace = [&](Circle const & circle, int color, int dash) {
		if (circle.R <= 0) {
			return;
		}
		Point2D pts[N];
		bool valid[N] = {};
		for (int k = 0; k < N; k++) {
			int x = 0;
			int y = 0;
			ShrinkZone::Ring_Sample(circle, _Cos[k], _Sin[k], x, y);
			if (x < 0 || y < 0) continue;
			Cell const cell((short)(x / CELL_LEPTON_W), (short)(y / CELL_LEPTON_H));
			if (!Map.In_Radar(cell) || !Map.In_Playable_Radar(cell)) continue;
			Point2D const point = Map.Coord_To_Radar_Pixel(Coord(x, y, 0), false);
			if (!bounds.Is_Point_Within(point)) continue;
			pts[k] = point;
			valid[k] = true;
		}
		for (int k = 0; k < N; k++) {
			int const j = (k + 1) % N;
			if (dash > 1 && ((k / dash) & 1) != 0) {
				continue;
			}
			if (valid[k] && valid[j]) {
				int const dist = std::abs(pts[j].X - pts[k].X) + std::abs(pts[j].Y - pts[k].Y);
				if (dist <= 24) {
					ShrinkZone::Radar_Segment(pts[k].X, pts[k].Y, pts[j].X, pts[j].Y,
						bounds.X, bounds.Y, bounds.X + bounds.Width, bounds.Y + bounds.Height,
						[&](int px, int py) { put(px, py, color); });
				} else {
					put(pts[k].X, pts[k].Y, color);
				}
			} else if (valid[k]) {
				put(pts[k].X, pts[k].Y, color);
			}
		}
	};
	trace(status.Cur, bright, 1);
	if (status.HasNext && status.Next != status.Cur) {
		trace(status.Next, pale, 3);
	}
	_RadarNeedsRecord = false;
}
