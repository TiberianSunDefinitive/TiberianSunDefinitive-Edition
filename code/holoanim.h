/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Wall-clock easing for the holotable shell: the preview's exponential approaches and its CSS
// transition curves. Presentation only; frame-rate independent by construction.

#pragma once

#include <algorithm>
#include <cmath>

namespace HoloAnim {

// Moves current towards target by 1 - exp(-rate * dt), the preview's per-frame approach.
inline double Approach(double current, double target, double rate, double dt)
{
	return(current + (target - current) * (1.0 - std::exp(-rate * dt)));
}


// As Approach, for degrees of longitude, the short way round; the result stays in -180..180.
inline double Approach_Angle(double current, double target, double rate, double dt)
{
	double delta = std::fmod(target - current + 540.0, 360.0);
	if (delta < 0.0) delta += 360.0;
	delta -= 180.0;
	double v = current + delta * (1.0 - std::exp(-rate * dt));
	v = std::fmod(v + 540.0, 360.0);
	if (v < 0.0) v += 360.0;
	return(v - 180.0);
}


// CSS cubic-bezier(x1, y1, x2, y2) at progress x in 0..1.
inline double Cubic_Bezier(double x1, double y1, double x2, double y2, double x)
{
	if (x <= 0.0) return(0.0);
	if (x >= 1.0) return(1.0);
	auto bx = [&](double s) {double u = 1.0 - s; return(3.0 * u * u * s * x1 + 3.0 * u * s * s * x2 + s * s * s);};
	auto by = [&](double s) {double u = 1.0 - s; return(3.0 * u * u * s * y1 + 3.0 * u * s * s * y2 + s * s * s);};
	double lo = 0.0, hi = 1.0, s = x;
	for (int i = 0; i < 48; i++) {
		s = 0.5 * (lo + hi);
		if (bx(s) < x) lo = s; else hi = s;
	}
	return(by(0.5 * (lo + hi)));
}


inline double Ease(double x)
{
	return(Cubic_Bezier(0.25, 0.1, 0.25, 1.0, x));
}


inline double Out(double x)
{
	return(Cubic_Bezier(0.2, 0.7, 0.2, 1.0, x));
}


// Progress 0..1 of a transition of the given length that started at start, at time now.
inline double Progress(double now, double start, double duration)
{
	if (duration <= 0.0) return(1.0);
	return(std::clamp((now - start) / duration, 0.0, 1.0));
}


// After the title settles at frame 335, the film fades to full transparency by frame 359.
inline double Intro_Opacity(double seconds)
{
	double const u = Progress(seconds * 60.0, 336.0, 23.0);
	return(1.0 - u * u * u * (10.0 + u * (-15.0 + 6.0 * u)));
}


// Positions on the save reel run from -1 (above) through 0 (focus) to 1 (below).
// Work from the destination so rapid input can immediately select another file.
struct ArchiveTurn {
	static constexpr double Duration = 0.34;
	static constexpr double FilmSeconds = 4.8;
	static constexpr double MapSeconds = 3.2;
	int Direction = 0;
	double Elapsed = Duration;

	void Start(int from, int to, int count, bool animate)
	{
		Direction = 0;
		if (animate && count > 1 && from != to) {
			Direction = (from + 1) % count == to ? 1 : (from + count - 1) % count == to ? -1 : (to > from ? 1 : -1);
		}
		Elapsed = Direction ? 0.0 : Duration;
	}

	void Advance(double dt) {Elapsed += std::max(0.0, dt);}
	bool Moving() const {return(Elapsed < Duration);}
	float Offset() const {return(Moving() ? Direction * (1.0f - (float)Ease(Elapsed / Duration)) : 0.0f);}
	bool Outgoing() const {return(Elapsed < Duration * 0.5);}

	double Picture_Time(bool has_map) const
	{
		double const time = std::max(0.0, Elapsed - Duration);
		return(has_map ? std::fmod(time, FilmSeconds + MapSeconds) : time);
	}

	bool Show_Map(bool animate, bool has_map) const
	{
		return(animate && has_map && Picture_Time(has_map) >= FilmSeconds);
	}

	float Reveal() const {return((float)Out(Progress(Elapsed, Duration * 0.72, 0.24)));}
};


enum class Navigation { None, Forward, Back, NextTab, PreviousTab, NextSection, PreviousSection, OpenDialog, CloseDialog };

inline bool Vertical(Navigation motion)
{
	return motion == Navigation::NextSection || motion == Navigation::PreviousSection;
}


inline int Direction(Navigation motion)
{
	switch (motion) {
		case Navigation::NextTab:
		case Navigation::NextSection: return 1;
		case Navigation::PreviousTab:
		case Navigation::PreviousSection: return -1;
		default: return 0;
	}
}


inline double Duration(Navigation motion)
{
	switch (motion) {
		case Navigation::Forward:
		case Navigation::Back: return 0.44;
		case Navigation::NextTab:
		case Navigation::PreviousTab:
		case Navigation::NextSection:
		case Navigation::PreviousSection: return 0.32;
		default: return 0.25;
	}
}


// Coordinates and texture bounds are fractions of the full frame.
struct Panel {
	float X = 0.0f, Y = 0.0f, W = 1.0f, H = 1.0f;
};


inline Panel Union(Panel a, Panel b)
{
	float const x = std::min(a.X, b.X);
	float const y = std::min(a.Y, b.Y);
	return {x, y, std::max(a.X + a.W, b.X + b.W) - x, std::max(a.Y + a.H, b.Y + b.H) - y};
}


inline Panel Collapse(Panel panel, float previous_bottom)
{
	return {panel.X, std::max(panel.Y, previous_bottom), panel.W, 0.0f};
}


inline Panel Grow(Panel from, Panel to, float t)
{
	return {std::lerp(from.X, to.X, t), std::lerp(from.Y, to.Y, t),
		std::lerp(from.W, to.W, t), std::lerp(from.H, to.H, t)};
}


inline Panel Intersection(Panel a, Panel b)
{
	float const x = std::max(a.X, b.X);
	float const y = std::max(a.Y, b.Y);
	return {x, y, std::max(0.0f, std::min(a.X + a.W, b.X + b.W) - x),
		std::max(0.0f, std::min(a.Y + a.H, b.Y + b.H) - y)};
}


// The frame, spacing and controls between disjoint panels stay in their original pixels.
struct Panels {
	static constexpr int Capacity = 16;
	Panel Items[Capacity];
	int Count = 0;

	void Add(Panel p)
	{
		p = Intersection(p, {});
		if (p.W <= 0 || p.H <= 0 || Count == Capacity) return;
		for (int i = 0; i < Count; i++) {
			Panel const overlap = Intersection(Items[i], p);
			if (overlap.W > 0.00001f && overlap.H > 0.00001f) return;
		}
		Items[Count++] = p;
	}

	Panels Within(Panel region) const
	{
		Panels clipped;
		for (int i = 0; i < Count; i++) clipped.Add(Intersection(region, Items[i]));
		return clipped;
	}

	template<typename F>
	void Outside(Panel box, F const & draw, int first = 0) const
	{
		if (box.W <= 0.00001f || box.H <= 0.00001f) return;
		for (int i = first; i < Count; i++) {
			Panel const cut = Intersection(Items[i], box);
			if (cut.W <= 0.00001f || cut.H <= 0.00001f) continue;
			float const right = cut.X + cut.W;
			float const bottom = cut.Y + cut.H;
			Outside({box.X, box.Y, box.W, cut.Y - box.Y}, draw, i + 1);
			Outside({box.X, bottom, box.W, box.Y + box.H - bottom}, draw, i + 1);
			Outside({box.X, cut.Y, cut.X - box.X, cut.H}, draw, i + 1);
			Outside({right, cut.Y, box.X + box.W - right, cut.H}, draw, i + 1);
			return;
		}
		draw(box);
	}
};


// Opening a settings group waits for the sidebar to make room beside it.
inline Panel Unfold(Panel panel, Panel sidebar, float t)
{
	float const room = std::clamp(panel.X + panel.W - sidebar.X - sidebar.W, 0.0f, panel.W);
	float const w = std::min(room, panel.W * (0.87f + 0.13f * t));
	float const h = panel.H * (0.87f + 0.13f * t);
	return {panel.X + panel.W - w, panel.Y + (panel.H - h) * 0.5f, w, h};
}


// Crop about the centre while a wide button takes on the aspect ratio of the page.
inline Panel Fit(Panel content, Panel box)
{
	float const scale = std::max(box.W / content.W, box.H / content.H);
	float const w = box.W / scale;
	float const h = box.H / scale;
	return {content.X + (content.W - w) * 0.5f, content.Y + (content.H - h) * 0.5f, w, h};
}


// Positive offsets always place the destination on the right or below the current selection.
inline Panel Offset(float size, float distance, bool vertical)
{
	float const margin = 0.5f * (1.0f - size);
	return {margin + (vertical ? 0 : distance), margin + (vertical ? distance : 0), size, size};
}


inline Panel Carousel(float offset, bool vertical = false)
{
	float const size = 1.0f - 0.22f * std::abs(offset);
	return Offset(size, offset * 0.94f, vertical);
}


// Each card travels its own height, so different row heights meet at the moving seam.
inline Panel Slide(Panel space, Panel card, float offset, bool vertical)
{
	if (card.W <= 0 || space.W <= 0) return {0, 0, 0, 0};
	float const height = card.H * space.W / card.W;
	float const dx = vertical ? 0.0f : offset * space.W;
	float const dy = !vertical ? 0.0f : offset > 0 ? space.H - height * (1.0f - offset) : offset * height;
	float const inset = 0.024f * std::abs(offset);
	return {space.X + dx + space.W * inset, space.Y + dy + height * inset,
		space.W * (1 - 2 * inset), height * (1 - 2 * inset)};
}


inline float Travel(float progress)
{
	float const t = std::clamp(progress, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


// Reveal the new menu outwards from the selected row without resampling either set of labels.
inline Panel Menu_Reveal(Panel stage, Panel origin, float travel)
{
	float const centre = std::clamp(origin.Y + origin.H * 0.5f, stage.Y, stage.Y + stage.H);
	return {stage.X, std::lerp(centre, stage.Y, travel), stage.W, stage.H * travel};
}


inline float Panel_Progress(Panel p, float phase, Navigation motion)
{
	float const centre = Vertical(motion) ? p.Y + 0.5f * p.H : p.X + 0.5f * p.W;
	float const delay = 0.22f * (Direction(motion) > 0 ? 1.0f - centre : centre);
	return Travel((phase - delay) / 0.78f);
}


inline bool Shared_Columns(Panels const & a, Panels const & b)
{
	auto belongs = [](Panels const & source, Panels const & dest) {
		for (int i = 0; i < source.Count; i++) {
			Panel const p = source.Items[i];
			bool found = false;
			for (int j = 0; j < dest.Count; j++) {
				Panel const q = dest.Items[j];
				if (p.X == q.X && p.W == q.W) found = true;
				else if (Intersection(p, q).W > 0.00001f) return false;
			}
			if (!found) return false;
		}
		return true;
	};
	return belongs(a, b) && belongs(b, a);
}


// Corresponding rows share a column clock, including when one end has fewer rows.
template<typename F>
inline void Reflow(Panels before, Panels after, float phase, Navigation motion, F const & draw)
{
	auto order = [](Panel a, Panel b) {return a.X == b.X ? a.Y < b.Y : a.X < b.X;};
	std::sort(before.Items, before.Items + before.Count, order);
	std::sort(after.Items, after.Items + after.Count, order);
	int i = 0, j = 0;
	Panel const missing{0, 0, 0, 0};
	while (i < before.Count && j < after.Count) {
		Panel const column = before.Items[i];
		float const local = Vertical(motion) ? Travel(phase) : Panel_Progress(column, phase, motion);
		float old_bottom = 0, new_bottom = 0;
		while (true) {
			Panel const a = i < before.Count && before.Items[i].X == column.X ? before.Items[i++] : missing;
			Panel const b = j < after.Count && after.Items[j].X == column.X ? after.Items[j++] : missing;
			if (!a.W && !b.W) break;
			Panel const from = a.W > 0 ? a : Collapse(b, old_bottom);
			Panel const to = b.W > 0 ? b : Collapse(a, new_bottom);
			old_bottom = from.Y + from.H;
			new_bottom = to.Y + to.H;
			draw(a, b, Grow(from, to, local), local);
		}
	}
}


// Project the source onto each panel so adjacent surfaces can unfold without crossing.
inline Panel Dock(Panel p, Panel origin, float phase)
{
	float const x = origin.X + origin.W * 0.5f;
	float const y = origin.Y + origin.H * 0.5f;
	float const distance = std::abs(p.X + p.W * 0.5f - x) + std::abs(p.Y + p.H * 0.5f - y);
	float const delay = std::min(distance * 0.19f, 0.30f);
	float const inset = (1.0f - Travel((phase - delay) / (1.0f - delay))) * 0.23f;
	return {p.X + std::clamp(x - p.X, 0.0f, p.W) * inset, p.Y + std::clamp(y - p.Y, 0.0f, p.H) * inset,
		p.W * (1.0f - inset), p.H * (1.0f - inset)};
}


// One clock per stack keeps consecutive panels in order while they resize.
inline float Stack_Progress(float phase, Navigation motion, int column)
{
	if (Vertical(motion)) return Travel(phase);
	float const delay = 0.18f * (Direction(motion) > 0 ? 1 - column : column);
	return Travel((phase - delay) / 0.82f);
}


// The preview's "fin" keyframe (opacity 0 -> 1, rise from dy units) with a stagger delay.
inline void Fade_In(double now, double start, double delay, double duration, double rise, double & opacity, double & dy)
{
	double p = Ease(Progress(now, start + delay, duration));
	opacity = p;
	dy = rise * (1.0 - p);
}


// The rec dot: keyframes 1 -> low at 50% -> 1, each half stepped by CSS steps(2), so the
// quarters of the period read 1, the midpoint, low, the midpoint.
inline double Blink(double now, double period, double low)
{
	if (period <= 0.0) return(1.0);
	double phase = std::fmod(now, period) / period;
	if (phase < 0.0) phase += 1.0;
	int quarter = std::min(3, (int)(phase * 4.0));
	double mid = 0.5 * (1.0 + low);
	double const values[4] = {1.0, mid, low, mid};
	return(values[quarter]);
}

} // namespace HoloAnim
