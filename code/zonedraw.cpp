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
#include "spawner.h"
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
	};

	struct Ring
	{
		float X[N];
		float Y[N];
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
		if (!Map.In_Local_Radar(cellptr)) {
			return(false);
		}
		z = (int)cellptr->Get_Height(Point2D(x % CELL_LEPTON_W, y % CELL_LEPTON_H));
		return(true);
	}

	// The circle on the ground, in view pixels. A point outside the playable map is not shown, so the lines stop at the map edge.
	void Build_Ring(View const & view, Circle const & circle, int lift, Ring & ring)
	{
		for (int k = 0; k < N; k++) {
			int const x = std::max(circle.X + (int)std::lround(_Cos[k] * (float)circle.R), 0);
			int const y = std::max(circle.Y + (int)std::lround(_Sin[k] * (float)circle.R), 0);
			int z = 0;
			ring.Vis[k] = Ground_Height(x, y, z);
			Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(Coord(x, y, z + lift));
			ring.X[k] = (float)pixel.X - view.ScrollX;
			ring.Y[k] = (float)pixel.Y - view.ScrollY;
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
		GpuPost_Add_Overlay_Line(x0, y0, x1, y1, half, r, g, b, alpha, layer);
	}

	// A closed ring as lines; a segment is drawn only where both its ends are on the map. every > 1 draws dashes.
	void Stroke(View const & view, Ring const & ring, float half, float r, float g, float b, float alpha, int layer, int dash)
	{
		for (int k = 0; k < N; k++) {
			int const j = (k + 1) % N;
			if (!ring.Vis[k] || !ring.Vis[j]) {
				continue;
			}
			if (dash > 1 && ((k / dash) & 1) != 0) {
				continue;
			}
			Line(view, ring.X[k], ring.Y[k], ring.X[j], ring.Y[j], half, r, g, b, alpha, layer);
		}
	}

	// The wall: a dark edge for contrast on any ground, a soft body, a bright core on the ground, a faint top and posts between.
	void Wall(View const & view, Circle const & circle, float pulse)
	{
		static Ring ground;
		static Ring top;
		Build_Ring(view, circle, 0, ground);
		Build_Ring(view, circle, WALL_LIFT, top);
		Stroke(view, ground, 4.2f, 0.0f, 0.02f, 0.06f, 0.34f, GPU_WEATHER_ALPHA, 1);
		Stroke(view, ground, 3.6f, 0.10f, 0.45f, 0.95f, 0.16f + 0.05f * pulse, GPU_WEATHER_ADD, 1);
		Stroke(view, top, 1.1f, 0.35f, 0.80f, 1.0f, 0.22f, GPU_WEATHER_ALPHA, 1);
		for (int k = 0; k < N; k += 6) {
			if (ground.Vis[k]) {
				Line(view, ground.X[k], ground.Y[k], top.X[k], top.Y[k], 0.8f, 0.35f, 0.80f, 1.0f, 0.14f, GPU_WEATHER_ALPHA);
			}
		}
		Stroke(view, ground, 1.7f, 0.62f, 0.93f, 1.0f, 0.92f, GPU_WEATHER_ALPHA, 1);
	}

	// Tints the playable ground outside the circle, a row of four pixels at a time; the play area is a pixel rectangle.
	void Tint_Outside(View const & view, Circle const & circle, float alpha)
	{
		static Ring ring;
		MapBounds::Box const box = MapBounds::Play_Area(Map.PlayRect.Width, Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height);
		float const bx0 = std::max((float)box.X - view.ScrollX, 0.0f);
		float const bx1 = std::min((float)(box.X + box.Width) - view.ScrollX, view.W);
		float const by0 = std::max((float)box.Y - view.ScrollY, 0.0f);
		float const by1 = std::min((float)(box.Y + box.Height) - view.ScrollY, view.H);
		if (bx1 <= bx0 || by1 <= by0) {
			return;
		}
		bool const empty = circle.R <= 0;
		if (!empty) {
			Build_Ring(view, circle, 0, ring);
		}
		int const first = (int)std::floor(by0 / 4.0f);
		int const last = (int)std::ceil(by1 / 4.0f);
		for (int row = first; row < last; row++) {
			float const y0 = std::max((float)(row * 4), by0);
			float const y1 = std::min((float)(row * 4 + 4), by1);
			if (y1 <= y0) {
				continue;
			}
			float const sample = (float)(row * 4) + 2.0f;
			float lo = 1.0e9f;
			float hi = -1.0e9f;
			if (!empty) {
				for (int k = 0; k < N; k++) {
					int const j = (k + 1) % N;
					float const ay = ring.Y[k];
					float const by = ring.Y[j];
					if ((ay <= sample && by > sample) || (by <= sample && ay > sample)) {
						float const x = ring.X[k] + (sample - ay) * (ring.X[j] - ring.X[k]) / (by - ay);
						lo = std::min(lo, x);
						hi = std::max(hi, x);
					}
				}
			}
			if (hi < lo) {
				GpuPost_Add_Overlay_Rect(bx0, y0, bx1, y1, 0.78f, 0.06f, 0.10f, alpha);
				continue;
			}
			if (lo > bx0) {
				GpuPost_Add_Overlay_Rect(bx0, y0, std::min(lo, bx1), y1, 0.78f, 0.06f, 0.10f, alpha);
			}
			if (hi < bx1) {
				GpuPost_Add_Overlay_Rect(std::max(hi, bx0), y0, bx1, y1, 0.78f, 0.06f, 0.10f, alpha);
			}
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
}


void ZoneDraw_World(void)
{
	if (Debug_Map || PlayerPtr == NULL || TacticalMap == NULL || !GpuSprite_Skip_Cpu) {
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

	float const seconds = (float)(Spawner_Render_Clock_Ms() % 100000u) / 1000.0f;
	float const pulse = 0.5f + 0.5f * std::sin(seconds * 3.0f);

	Tint_Outside(view, status.Cur, 0.17f + 0.03f * pulse);
	if (status.Cur.R > 0) {
		Wall(view, status.Cur, pulse);
	}
	if (status.HasNext && status.Stage != ShrinkZone::STAGE_DONE && status.Next.R > 0 && status.Next != status.Cur) {
		static Ring next;
		Build_Ring(view, status.Next, 0, next);
		Stroke(view, next, 2.4f, 0.0f, 0.0f, 0.0f, 0.22f, GPU_WEATHER_ALPHA, 4);
		Stroke(view, next, 1.0f, 0.95f, 0.97f, 1.0f, 0.72f, GPU_WEATHER_ALPHA, 4);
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
	}
	if (active && changed) {
		_RadarCur = status.Cur;
		_RadarNext = status.Next;
		_RadarFrame = Frame;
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

	auto trace = [&](Circle const & circle, int color, int step) {
		if (circle.R <= 0) {
			return;
		}
		for (int k = 0; k < N; k += step) {
			int const x = circle.X + (int)std::lround(_Cos[k] * (float)circle.R);
			int const y = circle.Y + (int)std::lround(_Sin[k] * (float)circle.R);
			if (x < 0 || y < 0) continue;
			Cell const cell(x / CELL_LEPTON_W, y / CELL_LEPTON_H);
			if (!Map.In_Radar(cell) || !Map.In_Local_Radar(cell, false)) continue;
			Point2D const point = Map.Coord_To_Radar_Pixel(Coord(x, y, 0), false);
			if (!bounds.Is_Point_Within(point)) continue;
			Map.RadarSurface->Put_Pixel(point, color);
			_RadarPixels.push_back(point);
			Map.LastDrawRect = Intersect(Union(Map.LastDrawRect, Rect(point.X, point.Y, 1, 1) + radar_rect.Top_Left()), radar_rect);
		}
	};
	trace(status.Cur, bright, 1);
	if (status.HasNext && status.Next != status.Cur) {
		trace(status.Next, pale, 3);
	}
}
