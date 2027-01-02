/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "perfmonoverlay.h"

#include "options.h"
#include "perfmon.h"
#include "perfmonmath.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#pragma comment(lib, "gdiplus.lib")

namespace PerfMonOverlay {

namespace {

using SteadyClock = std::chrono::steady_clock;

// OpenTS FieldHUD palette (0xRRGGBB).
constexpr uint32_t COL_BG      = 0x0A0C0Eu;
constexpr uint32_t COL_WELL    = 0x111519u;
constexpr uint32_t COL_RULE    = 0x2A2E34u;
constexpr uint32_t COL_GRID    = 0x222830u;
constexpr uint32_t COL_WHITE   = 0xECEEF0u;
constexpr uint32_t COL_SOFT    = 0xC4CAD1u;
constexpr uint32_t COL_MUTED   = 0x8F98A3u;
constexpr uint32_t COL_GREEN   = 0x3FBF7Fu;
constexpr uint32_t COL_AMBER   = 0xE8A33Du;
constexpr uint32_t COL_RED     = 0xE0403Au;
constexpr uint32_t COL_BLUE    = 0x5B95F5u;
constexpr uint32_t COL_CYAN    = 0x4FD1C5u;
constexpr uint32_t COL_PURPLE  = 0xB07CFFu;
constexpr uint32_t COL_TEAL    = 0x38B2ACu;

struct Glyph
{
	int Width = 0;
	int Height = 0;
	int OffsetX = 0;
	int OffsetY = 0;
	std::vector<uint8_t> Coverage;
};

struct MonoAtlas
{
	int PixelHeight = 0;
	int CellWidth = 0;
	int LineHeight = 0;
	bool Bold = false;
	std::array<Glyph, 95> Glyphs;	// ASCII 32..126.

	bool Build(int pixel_height, bool bold)
	{
		PixelHeight = std::clamp(pixel_height, 9, 48);
		Bold = bold;

		wchar_t const * families[] = { L"Consolas", L"Lucida Console", L"Courier New" };
		Gdiplus::FontFamily * family = nullptr;
		for (wchar_t const * name : families) {
			Gdiplus::FontFamily test_fam(name);
			if (test_fam.GetLastStatus() == Gdiplus::Ok) {
				family = test_fam.Clone();
				break;
			}
		}
		int const style = bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular;
		Gdiplus::Font font(family != nullptr ? family : Gdiplus::FontFamily::GenericMonospace(),
			static_cast<Gdiplus::REAL>(PixelHeight), style, Gdiplus::UnitPixel);
		delete family;

		Gdiplus::StringFormat fmt(Gdiplus::StringFormat::GenericTypographic());
		fmt.SetFormatFlags(fmt.GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);

		int const canvas_w = PixelHeight * 2 + 8;
		int const canvas_h = PixelHeight * 2 + 8;
		std::vector<uint32_t> argb(static_cast<std::size_t>(canvas_w) * canvas_h, 0);
		Gdiplus::Bitmap bmp(canvas_w, canvas_h, canvas_w * 4, PixelFormat32bppPARGB, reinterpret_cast<BYTE *>(argb.data()));
		Gdiplus::Graphics g(&bmp);
		g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
		g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

		Gdiplus::RectF bounds;
		g.MeasureString(L"M", 1, &font, Gdiplus::PointF(0.0f, 0.0f), &fmt, &bounds);
		CellWidth = std::max(5, static_cast<int>(std::ceil(bounds.Width)));
		LineHeight = std::max(PixelHeight + 2, static_cast<int>(std::ceil(bounds.Height)) + 1);

		Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
		int const pad_x = 2;
		int const pad_y = 2;
		for (int ch = 32; ch <= 126; ++ch) {
			std::fill(argb.begin(), argb.end(), 0u);
			wchar_t wc = static_cast<wchar_t>(ch);
			g.DrawString(&wc, 1, &font, Gdiplus::PointF(static_cast<Gdiplus::REAL>(pad_x), static_cast<Gdiplus::REAL>(pad_y)), &fmt, &white);
			g.Flush(Gdiplus::FlushIntentionSync);

			int min_x = canvas_w;
			int max_x = -1;
			int min_y = canvas_h;
			int max_y = -1;
			for (int y = 0; y < canvas_h; ++y) {
				for (int x = 0; x < canvas_w; ++x) {
					uint8_t const a = static_cast<uint8_t>(argb[static_cast<std::size_t>(y) * canvas_w + x] >> 24);
					if (a > 0) {
						min_x = std::min(min_x, x);
						max_x = std::max(max_x, x);
						min_y = std::min(min_y, y);
						max_y = std::max(max_y, y);
					}
				}
			}

			Glyph & glyph = Glyphs[static_cast<std::size_t>(ch - 32)];
			if (max_x < min_x || max_y < min_y) {
				glyph = Glyph();
				continue;
			}
			glyph.Width = max_x - min_x + 1;
			glyph.Height = max_y - min_y + 1;
			glyph.OffsetX = min_x - pad_x;
			glyph.OffsetY = min_y - pad_y;
			glyph.Coverage.resize(static_cast<std::size_t>(glyph.Width) * glyph.Height);
			for (int y = 0; y < glyph.Height; ++y) {
				for (int x = 0; x < glyph.Width; ++x) {
					glyph.Coverage[static_cast<std::size_t>(y) * glyph.Width + x] =
						static_cast<uint8_t>(argb[static_cast<std::size_t>(min_y + y) * canvas_w + (min_x + x)] >> 24);
				}
			}
		}
		return(true);
	}
};

inline uint32_t Div255(uint32_t v) noexcept
{
	return(((v + 128u) * 257u) >> 16);
}

inline uint32_t Pack_Premul(uint32_t rgb, int alpha) noexcept
{
	uint32_t const sa = static_cast<uint32_t>(std::clamp(alpha, 0, 255));
	uint32_t const sr = Div255(((rgb >> 16) & 0xFFu) * sa);
	uint32_t const sg = Div255(((rgb >> 8) & 0xFFu) * sa);
	uint32_t const sb = Div255((rgb & 0xFFu) * sa);
	return((sa << 24) | (sr << 16) | (sg << 8) | sb);
}

struct Surface2D
{
	int Width = 0;
	int Height = 0;
	std::vector<uint32_t> Pixels;	// Premultiplied BGRA8.

	void Resize(int w, int h)
	{
		w = std::max(0, w);
		h = std::max(0, h);
		if (w != Width || h != Height) {
			Width = w;
			Height = h;
			Pixels.resize(static_cast<std::size_t>(w) * h);
		}
	}

	void Clear_Premul(uint32_t rgb, int alpha) noexcept
	{
		std::fill(Pixels.begin(), Pixels.end(), Pack_Premul(rgb, alpha));
	}

	inline void Blend_Pixel_Rgb(int x, int y, uint32_t r, uint32_t g, uint32_t b, uint32_t sa) noexcept
	{
		if (sa == 0u || x < 0 || y < 0 || x >= Width || y >= Height) {
			return;
		}
		uint32_t & dst = Pixels[static_cast<std::size_t>(y) * Width + x];
		if (sa >= 255u) {
			dst = (255u << 24) | (r << 16) | (g << 8) | b;
			return;
		}
		uint32_t const sr = Div255(r * sa);
		uint32_t const sg = Div255(g * sa);
		uint32_t const sb = Div255(b * sa);
		uint32_t const inv = 255u - sa;
		uint32_t const da = (dst >> 24) & 0xFFu;
		uint32_t const dr = (dst >> 16) & 0xFFu;
		uint32_t const dg = (dst >> 8) & 0xFFu;
		uint32_t const db = dst & 0xFFu;
		uint32_t const out_a = sa + Div255(da * inv);
		uint32_t const out_r = std::min(255u, sr + Div255(dr * inv));
		uint32_t const out_g = std::min(255u, sg + Div255(dg * inv));
		uint32_t const out_b = std::min(255u, sb + Div255(db * inv));
		dst = (out_a << 24) | (out_r << 16) | (out_g << 8) | out_b;
	}

	inline void Blend_Pixel(int x, int y, uint32_t rgb, int alpha) noexcept
	{
		if (alpha <= 0) {
			return;
		}
		Blend_Pixel_Rgb(x, y, (rgb >> 16) & 0xFFu, (rgb >> 8) & 0xFFu, rgb & 0xFFu,
			static_cast<uint32_t>(std::min(alpha, 255)));
	}

	void Fill_Rect(int x, int y, int w, int h, uint32_t rgb, int alpha) noexcept
	{
		if (alpha <= 0 || w <= 0 || h <= 0) {
			return;
		}
		int const x0 = std::max(0, x);
		int const y0 = std::max(0, y);
		int const x1 = std::min(Width, x + w);
		int const y1 = std::min(Height, y + h);
		if (x0 >= x1 || y0 >= y1) {
			return;
		}
		uint32_t const sa = static_cast<uint32_t>(std::min(alpha, 255));
		uint32_t const sr = Div255(((rgb >> 16) & 0xFFu) * sa);
		uint32_t const sg = Div255(((rgb >> 8) & 0xFFu) * sa);
		uint32_t const sb = Div255((rgb & 0xFFu) * sa);
		if (sa >= 255u) {
			uint32_t const packed = (255u << 24) | (sr << 16) | (sg << 8) | sb;
			for (int py = y0; py < y1; ++py) {
				uint32_t * row = Pixels.data() + static_cast<std::size_t>(py) * Width;
				std::fill(row + x0, row + x1, packed);
			}
			return;
		}
		uint32_t const inv = 255u - sa;
		for (int py = y0; py < y1; ++py) {
			uint32_t * row = Pixels.data() + static_cast<std::size_t>(py) * Width;
			for (int px = x0; px < x1; ++px) {
				uint32_t const dst = row[px];
				uint32_t const da = (dst >> 24) & 0xFFu;
				uint32_t const dr = (dst >> 16) & 0xFFu;
				uint32_t const dg = (dst >> 8) & 0xFFu;
				uint32_t const db = dst & 0xFFu;
				uint32_t const out_a = sa + Div255(da * inv);
				uint32_t const out_r = std::min(255u, sr + Div255(dr * inv));
				uint32_t const out_g = std::min(255u, sg + Div255(dg * inv));
				uint32_t const out_b = std::min(255u, sb + Div255(db * inv));
				row[px] = (out_a << 24) | (out_r << 16) | (out_g << 8) | out_b;
			}
		}
	}

	void Draw_Border(int x, int y, int w, int h, int t, uint32_t rgb, int alpha) noexcept
	{
		t = std::max(1, t);
		Fill_Rect(x, y, w, t, rgb, alpha);
		Fill_Rect(x, y + h - t, w, t, rgb, alpha);
		Fill_Rect(x, y + t, t, std::max(0, h - t * 2), rgb, alpha);
		Fill_Rect(x + w - t, y + t, t, std::max(0, h - t * 2), rgb, alpha);
	}

	void Draw_Dashed_HLine(int x0, int x1, int y, int dash, int gap, uint32_t rgb, int alpha) noexcept
	{
		if (y < 0 || y >= Height || x1 <= x0) {
			return;
		}
		int const step = std::max(1, dash + gap);
		for (int x = std::max(0, x0); x < std::min(Width, x1); ++x) {
			if (((x - x0) % step) < dash) {
				Blend_Pixel(x, y, rgb, alpha);
			}
		}
	}

	void Draw_AA_Line(float x0, float y0, float x1, float y1, uint32_t rgb, int alpha) noexcept
	{
		if (alpha <= 0) {
			return;
		}
		auto ipart = [](float v) { return static_cast<int>(std::floor(v)); };
		auto fpart = [](float v) { return v - std::floor(v); };
		auto rfpart = [&](float v) { return 1.0f - fpart(v); };

		bool const steep = std::fabs(y1 - y0) > std::fabs(x1 - x0);
		if (steep) {
			std::swap(x0, y0);
			std::swap(x1, y1);
		}
		if (x0 > x1) {
			std::swap(x0, x1);
			std::swap(y0, y1);
		}
		float const dx = x1 - x0;
		float const dy = y1 - y0;
		float const gradient = (dx > 0.0001f) ? (dy / dx) : 0.0f;

		auto plot = [&](int px, int py, float cov) {
			if (cov <= 0.0f) {
				return;
			}
			int const a = static_cast<int>(std::lround(static_cast<float>(alpha) * std::clamp(cov, 0.0f, 1.0f)));
			if (steep) {
				Blend_Pixel(py, px, rgb, a);
			} else {
				Blend_Pixel(px, py, rgb, a);
			}
		};

		int const xstart = ipart(x0 + 0.5f);
		int const xend = ipart(x1 + 0.5f);
		float intery = y0 + gradient * (static_cast<float>(xstart) - x0);
		for (int x = xstart; x <= xend; ++x) {
			int const yi = ipart(intery);
			plot(x, yi, rfpart(intery));
			plot(x, yi + 1, fpart(intery));
			intery += gradient;
		}
	}

	void Draw_Thick_Line(float x0, float y0, float x1, float y1, float thick, uint32_t rgb, int alpha) noexcept
	{
		Draw_AA_Line(x0, y0, x1, y1, rgb, alpha);
		if (thick >= 1.5f) {
			Draw_AA_Line(x0, y0 + 0.85f, x1, y1 + 0.85f, rgb, alpha * 3 / 4);
		}
	}

	int Draw_Text(MonoAtlas const & atlas, int x, int y, char const * text, uint32_t rgb, int alpha = 255) noexcept
	{
		if (text == nullptr || alpha <= 0) {
			return(x);
		}
		uint32_t const r = (rgb >> 16) & 0xFFu;
		uint32_t const g = (rgb >> 8) & 0xFFu;
		uint32_t const b = rgb & 0xFFu;
		uint32_t const base_a = static_cast<uint32_t>(std::min(alpha, 255));
		int pen = x;
		for (char const * p = text; *p != '\0'; ++p) {
			unsigned char const ch = static_cast<unsigned char>(*p);
			if (ch >= 32 && ch <= 126) {
				Glyph const & gl = atlas.Glyphs[static_cast<std::size_t>(ch - 32)];
				for (int gy = 0; gy < gl.Height; ++gy) {
					int const dy = y + gl.OffsetY + gy;
					if (dy < 0 || dy >= Height) {
						continue;
					}
					uint8_t const * cov_row = gl.Coverage.data() + static_cast<std::size_t>(gy) * gl.Width;
					int const base_dx = pen + gl.OffsetX;
					for (int gx = 0; gx < gl.Width; ++gx) {
						uint8_t const cov = cov_row[gx];
						if (cov == 0) {
							continue;
						}
						uint32_t const sa = (base_a == 255u) ? static_cast<uint32_t>(cov) : Div255(static_cast<uint32_t>(cov) * base_a);
						Blend_Pixel_Rgb(base_dx + gx, dy, r, g, b, sa);
					}
				}
			}
			pen += atlas.CellWidth;
		}
		return(pen);
	}

	void Draw_Text_Right(MonoAtlas const & atlas, int right_x, int y, char const * text, uint32_t rgb, int alpha = 255) noexcept
	{
		if (text == nullptr) {
			return;
		}
		int const len = static_cast<int>(std::strlen(text));
		Draw_Text(atlas, right_x - len * atlas.CellWidth, y, text, rgb, alpha);
	}
};

struct OverlayState
{
	bool GdiStarted = false;
	ULONG_PTR GdiToken = 0;
	MonoAtlas HeaderFont;
	MonoAtlas DataFont;
	Surface2D Canvas;
	PerfMon::DisplaySnapshot Snap;
	SteadyClock::time_point LastRender;
	bool HaveRender = false;
	int LastMode = -1;
	int LastCorner = -1;
	int LastOpacity = -1;
	int LastScale = -1;
	int LastViewW = -1;
	int LastViewH = -1;
	bool LastClipBadge = false;
	int LastX = 0;
	int LastY = 0;
};

OverlayState & State(void)
{
	static OverlayState s;
	return(s);
}


void Ensure_Fonts(OverlayState & st, float scale)
{
	int const header_px = std::clamp(static_cast<int>(std::lround(15.0f * scale)), 11, 42);
	int const data_px = std::clamp(static_cast<int>(std::lround(11.5f * scale)), 9, 32);
	if (st.HeaderFont.PixelHeight == header_px && st.DataFont.PixelHeight == data_px) {
		return;
	}
	if (!st.GdiStarted) {
		Gdiplus::GdiplusStartupInput input;
		if (Gdiplus::GdiplusStartup(&st.GdiToken, &input, nullptr) == Gdiplus::Ok) {
			st.GdiStarted = true;
		}
	}
	if (st.GdiStarted) {
		st.HeaderFont.Build(header_px, true);
		st.DataFont.Build(data_px, false);
	}
}


uint32_t Fps_Color(float fps, float target_fps) noexcept
{
	float const ref = (target_fps > 0.0f) ? target_fps : 60.0f;
	if (fps >= ref * 0.90f) {
		return(COL_GREEN);
	}
	if (fps >= ref * 0.55f) {
		return(COL_AMBER);
	}
	return(COL_RED);
}


uint32_t Bottleneck_Color(PerfMonMath::Bottleneck b) noexcept
{
	switch (b) {
		case PerfMonMath::Bottleneck::Gpu: return(COL_CYAN);
		case PerfMonMath::Bottleneck::CpuMain: return(COL_AMBER);
		case PerfMonMath::Bottleneck::CpuRender: return(COL_PURPLE);
		case PerfMonMath::Bottleneck::NetStall: return(COL_RED);
		case PerfMonMath::Bottleneck::FrameCap: return(COL_BLUE);
		default: return(COL_GREEN);
	}
}


uint32_t Rtt_Color(float ms) noexcept
{
	if (ms < 0.0f) return(COL_MUTED);
	if (ms < 80.0f) return(COL_GREEN);
	if (ms < 160.0f) return(COL_AMBER);
	return(COL_RED);
}


void Format_Ms_Compact(float ms, char * out, std::size_t size) noexcept
{
	if (ms >= 1000.0f) {
		std::snprintf(out, size, "%.1fs", ms / 1000.0f);
	} else {
		std::snprintf(out, size, "%.1f", ms);
	}
}


void Format_Log_Clock(uint64_t elapsed_ms, char * out, std::size_t size) noexcept
{
	uint64_t const sec = elapsed_ms / 1000;
	std::snprintf(out, size, "%02llu:%02llu",
		static_cast<unsigned long long>((sec / 60) % 100),
		static_cast<unsigned long long>(sec % 60));
}


void Draw_Mini_Bar(Surface2D & c, int x, int y, int w, int h, float frac, uint32_t col) noexcept
{
	c.Fill_Rect(x, y, w, h, COL_WELL, 235);
	int const fill = static_cast<int>(std::lround(std::clamp(frac, 0.0f, 1.0f) * static_cast<float>(w)));
	if (fill > 0) {
		c.Fill_Rect(x, y, fill, h, col, 240);
	}
}


void Draw_Frame_Graph(
	Surface2D & c,
	MonoAtlas const & font,
	int gx, int gy, int gw, int gh,
	PerfMon::DisplaySnapshot const & snap,
	float scale)
{
	c.Fill_Rect(gx, gy, gw, gh, COL_WELL, 235);
	c.Draw_Border(gx, gy, gw, gh, 1, COL_RULE, 220);

	std::size_t const total = snap.History.Size();
	std::size_t const show = std::min<std::size_t>(total, 240);
	std::size_t const start = total - show;

	std::vector<float> visible_ms;
	visible_ms.reserve(show * 2);
	for (std::size_t i = start; i < total; ++i) {
		PerfMonMath::PresentSample const & s = snap.History.At_Chronological(i);
		visible_ms.push_back(s.IntervalMs);
		visible_ms.push_back(s.GpuMs);
	}
	float const ceil_ms = PerfMonMath::Compute_Graph_Ceiling(visible_ms);
	auto y_for = [&](float ms) -> float {
		float const t = std::clamp(ms / ceil_ms, 0.0f, 1.0f);
		return(static_cast<float>(gy + gh - 2) - t * static_cast<float>(gh - 6));
	};

	struct RefLine { float Ms; char const * Label; uint32_t Col; };
	RefLine const refs[] = {
		{ 8.333f, "120", COL_BLUE },
		{ 16.667f, "60", COL_GREEN },
		{ 33.333f, "30", COL_AMBER },
	};
	for (RefLine const & rl : refs) {
		if (rl.Ms > ceil_ms * 0.96f) {
			continue;
		}
		int const ry = static_cast<int>(std::lround(y_for(rl.Ms)));
		c.Draw_Dashed_HLine(gx + 1, gx + gw - 1, ry, 4, 4, rl.Col, 95);
		c.Draw_Text(font, gx + 3, ry - font.LineHeight + 1, rl.Label, rl.Col, 170);
	}

	char top_lbl[24];
	std::snprintf(top_lbl, sizeof(top_lbl), "%.0fms", ceil_ms);
	c.Draw_Text_Right(font, gx + gw - 3, gy + 1, top_lbl, COL_MUTED, 190);

	if (show >= 2) {
		float const x_step = static_cast<float>(gw - 2) / static_cast<float>(239);
		float const x_off = static_cast<float>(gx + gw - 1) - static_cast<float>(show - 1) * x_step;
		float const spike_th = PerfMonMath::Effective_Spike_Threshold(
			snap.Stats.P50Ms > 0.0f ? snap.Stats.P50Ms : 16.7f,
			PerfMonOptions.SpikeThresholdMs);

		auto plot_series = [&](auto getter, uint32_t col, int alpha, float thick) {
			float prev_x = 0.0f;
			float prev_y = 0.0f;
			for (std::size_t i = 0; i < show; ++i) {
				PerfMonMath::PresentSample const & s = snap.History.At_Chronological(start + i);
				float const px = x_off + static_cast<float>(i) * x_step;
				float const py = y_for(getter(s));
				if (i > 0) {
					c.Draw_Thick_Line(prev_x, prev_y, px, py, thick, col, alpha);
				}
				prev_x = px;
				prev_y = py;
			}
		};

		plot_series([](PerfMonMath::PresentSample const & s) { return s.RtBusyMs; }, COL_PURPLE, 210, 1.0f);
		plot_series([](PerfMonMath::PresentSample const & s) { return std::max(0.0f, s.CpuBodyMs - s.ApiWaitMs); }, COL_AMBER, 215, 1.0f);
		plot_series([](PerfMonMath::PresentSample const & s) { return s.GpuMs; }, COL_CYAN, 235, 1.1f * scale > 1.5f ? 1.6f : 1.0f);
		plot_series([](PerfMonMath::PresentSample const & s) { return s.IntervalMs; }, COL_WHITE, 245, 1.6f);

		if (spike_th > 0.0f) {
			int const tick_h = std::max(4, static_cast<int>(std::lround(5.0f * scale)));
			for (std::size_t i = 0; i < show; ++i) {
				PerfMonMath::PresentSample const & s = snap.History.At_Chronological(start + i);
				if (s.IntervalMs > spike_th) {
					int const px = static_cast<int>(std::lround(x_off + static_cast<float>(i) * x_step));
					c.Fill_Rect(px, gy + 1, std::max(1, static_cast<int>(std::lround(scale))), tick_h, COL_RED, 235);
				}
			}
		}
	}
}


void Draw_Net_Sparkline(
	Surface2D & c,
	int gx, int gy, int gw, int gh,
	PerfMonMath::RingBuffer<float, PerfMonMath::NET_HISTORY> const & rtt,
	PerfMonMath::RingBuffer<float, PerfMonMath::NET_HISTORY> const & delay)
{
	c.Fill_Rect(gx, gy, gw, gh, COL_WELL, 235);
	c.Draw_Border(gx, gy, gw, gh, 1, COL_RULE, 200);
	std::size_t const n = rtt.Size();
	if (n < 2) {
		return;
	}
	float max_v = 100.0f;
	for (std::size_t i = 0; i < n; ++i) {
		max_v = std::max(max_v, rtt.At_Chronological(i));
		if (i < delay.Size()) {
			max_v = std::max(max_v, delay.At_Chronological(i));
		}
	}
	max_v *= 1.15f;
	float const x_step = static_cast<float>(gw - 2) / static_cast<float>(PerfMonMath::NET_HISTORY - 1);
	float const x_off = static_cast<float>(gx + gw - 1) - static_cast<float>(n - 1) * x_step;
	auto y_for = [&](float v) {
		return(static_cast<float>(gy + gh - 2) - std::clamp(v / max_v, 0.0f, 1.0f) * static_cast<float>(gh - 4));
	};
	for (std::size_t i = 1; i < n; ++i) {
		float const x0 = x_off + static_cast<float>(i - 1) * x_step;
		float const x1 = x_off + static_cast<float>(i) * x_step;
		if (i < delay.Size()) {
			c.Draw_AA_Line(x0, y_for(delay.At_Chronological(i - 1)), x1, y_for(delay.At_Chronological(i)), COL_BLUE, 180);
		}
		c.Draw_AA_Line(x0, y_for(rtt.At_Chronological(i - 1)), x1, y_for(rtt.At_Chronological(i)), COL_GREEN, 235);
	}
}


void Draw_Compact(OverlayState & st, float scale, int bg_alpha)
{
	PerfMon::DisplaySnapshot const & s = st.Snap;
	MonoAtlas const & df = st.DataFont;
	int const pad_x = std::max(6, static_cast<int>(std::lround(10.0f * scale)));
	int const pad_y = std::max(4, static_cast<int>(std::lround(5.0f * scale)));
	int const bar_w = std::max(3, static_cast<int>(std::lround(3.0f * scale)));

	char buf[256];
	float const fps = s.Stats.AvgFps > 0.0f ? s.Stats.AvgFps : (s.Latest.IntervalMs > 0.0f ? 1000.0f / s.Latest.IntervalMs : 0.0f);
	float const cpu_work = std::max(0.0f, s.Latest.CpuBodyMs - s.Latest.ApiWaitMs);
	int len = std::snprintf(buf, sizeof(buf), "%.0f FPS (1%% %.0f) | %.1f ms | CPU %.1f | GPU %.1f | %.0f TPS | %s",
		fps, s.Stats.Low1PctFps, s.Latest.IntervalMs, cpu_work, s.Latest.GpuMs, s.SimTps,
		PerfMonMath::Bottleneck_Tag(s.Latest.BottleneckState));
	if (s.NetActive) {
		len += std::snprintf(buf + len, sizeof(buf) - len, " | MP %.0fms %dfr",
			s.Latest.NetRttMs >= 0.0f ? s.Latest.NetRttMs : 0.0f, s.Latest.NetMaxAhead);
	}
	char log_part[32] = "";
	if (s.Logging) {
		char clk[16];
		Format_Log_Clock(s.LogElapsedMs, clk, sizeof(clk));
		std::snprintf(log_part, sizeof(log_part), " | LOG %s", clk);
		len += std::snprintf(buf + len, sizeof(buf) - len, "%s", log_part);
	}

	int const w = bar_w + pad_x * 2 + static_cast<int>(std::strlen(buf)) * df.CellWidth;
	int const h = pad_y * 2 + df.LineHeight;
	st.Canvas.Resize(w, h);
	st.Canvas.Clear_Premul(COL_BG, bg_alpha);
	st.Canvas.Draw_Border(0, 0, w, h, 1, COL_RULE, 230);
	st.Canvas.Fill_Rect(0, 0, bar_w, h, Bottleneck_Color(s.Latest.BottleneckState), 255);

	uint32_t const col = Fps_Color(fps, static_cast<float>(s.TargetRenderFps));
	int px = bar_w + pad_x;
	char head[48];
	std::snprintf(head, sizeof(head), "%.0f FPS", fps);
	px = st.Canvas.Draw_Text(df, px, pad_y, head, col, 255);
	char const * rest = buf + std::strlen(head);
	if (s.Logging && log_part[0] != '\0') {
		std::size_t const main_len = std::strlen(rest) - std::strlen(log_part);
		std::string main_txt(rest, main_len);
		px = st.Canvas.Draw_Text(df, px, pad_y, main_txt.c_str(), COL_WHITE, 255);
		bool const pulse = ((s.LogElapsedMs / 500) % 2 == 0);
		st.Canvas.Draw_Text(df, px, pad_y, log_part, pulse ? COL_RED : COL_AMBER, 255);
	} else {
		st.Canvas.Draw_Text(df, px, pad_y, rest, COL_WHITE, 255);
	}
}


void Draw_Full_Or_Graphs(OverlayState & st, bool full, float scale, int bg_alpha)
{
	PerfMon::DisplaySnapshot const & s = st.Snap;
	MonoAtlas const & hf = st.HeaderFont;
	MonoAtlas const & df = st.DataFont;

	int const pad = std::max(6, static_cast<int>(std::lround(10.0f * scale)));
	int const gap = std::max(4, static_cast<int>(std::lround(6.0f * scale)));
	int const accent_w = std::max(3, static_cast<int>(std::lround(3.0f * scale)));
	int const col1_w = std::max(310, static_cast<int>(std::lround(430.0f * scale)));
	int const col2_w = full ? std::max(270, static_cast<int>(std::lround(340.0f * scale))) : 0;
	int const total_w = accent_w + col1_w + (full ? gap + col2_w : 0);

	int const graph_h = std::max(68, static_cast<int>(std::lround(98.0f * scale)));
	int const bar_h = std::max(6, static_cast<int>(std::lround(7.0f * scale)));
	int const spark_h = std::max(22, static_cast<int>(std::lround(30.0f * scale)));

	// Measure left column height cleanly.
	int h1 = pad;
	h1 += hf.LineHeight + 2;			// KPI line.
	h1 += df.LineHeight + gap;			// Sub-header line.
	h1 += graph_h + 2;					// Frame time graph.
	h1 += df.LineHeight + gap;			// Legend + jitter/stutters.
	h1 += 1 + gap;						// Divider.
	h1 += df.LineHeight + 2;			// CPU header.
	h1 += (df.LineHeight + 1) * 4 + gap;// 2-column thread group bars (7 groups -> 4 rows).
	h1 += 1 + gap;						// Divider.
	h1 += df.LineHeight * 2 + gap;		// GPU + memory strip.
	h1 += 1 + gap;						// Divider.
	h1 += df.LineHeight + 2;			// Latency / network line.
	h1 += spark_h + pad;				// Sparkline / pacing strip.

	int h2 = 0;
	if (full) {
		h2 = pad;
		h2 += df.LineHeight + 2 + 12 * (df.LineHeight) + gap;	// CPU stages (12).
		h2 += 1 + gap;
		h2 += df.LineHeight + 2 + 8 * (df.LineHeight) + gap;	// GPU views (8).
		h2 += 1 + gap;
		h2 += df.LineHeight + 2 + 6 * (df.LineHeight) + gap;	// Top threads (6).
		h2 += 1 + gap;
		h2 += df.LineHeight + 2 + 4 * (df.LineHeight) + pad;	// MemStats + entities (4).
	}

	int const total_h = std::max(h1, h2);
	st.Canvas.Resize(total_w, total_h);
	Surface2D & c = st.Canvas;
	c.Clear_Premul(COL_BG, bg_alpha);
	c.Draw_Border(0, 0, total_w, total_h, 1, COL_RULE, 235);
	c.Fill_Rect(0, 0, accent_w, total_h, Bottleneck_Color(s.Latest.BottleneckState), 255);

	int const x0 = accent_w + pad;
	int const cw = col1_w - pad * 2;
	int y = pad;

	// Header KPI row.
	float const fps = s.Stats.AvgFps > 0.0f ? s.Stats.AvgFps : (s.Latest.IntervalMs > 0.0f ? 1000.0f / s.Latest.IntervalMs : 0.0f);
	char buf[192];
	std::snprintf(buf, sizeof(buf), "%.0f FPS", fps);
	int px = c.Draw_Text(hf, x0, y, buf, Fps_Color(fps, static_cast<float>(s.TargetRenderFps)), 255);
	std::snprintf(buf, sizeof(buf), "  %.1fms", s.Stats.AvgMs > 0.0f ? s.Stats.AvgMs : s.Latest.IntervalMs);
	px = c.Draw_Text(hf, px, y, buf, COL_WHITE, 245);

	char badge[48];
	std::snprintf(badge, sizeof(badge), "[%s]", PerfMonMath::Bottleneck_Tag(s.Latest.BottleneckState));
	c.Draw_Text_Right(df, x0 + cw, y + (hf.LineHeight - df.LineHeight) / 2, badge, Bottleneck_Color(s.Latest.BottleneckState), 255);
	y += hf.LineHeight + 2;

	// Sub-header: lows, percentiles, TPS, renderer/flags.
	char p99_str[24];
	char max_str[24];
	Format_Ms_Compact(s.Stats.P99Ms, p99_str, sizeof(p99_str));
	Format_Ms_Compact(s.Stats.MaxMs, max_str, sizeof(max_str));
	std::snprintf(buf, sizeof(buf), "1%%:%.0f 0.1%%:%.0f p99:%s max:%s | %.0f TPS",
		s.Stats.Low1PctFps, s.Stats.Low01PctFps, p99_str, max_str, s.SimTps);
	c.Draw_Text(df, x0, y, buf, COL_SOFT, 240);
	std::string mode_tag = s.RendererName.empty() ? "GPU" : s.RendererName;
	if (s.HdrActive) mode_tag += " HDR";
	if (s.VSync) mode_tag += " VS";
	if (s.Logging) {
		char clk[16];
		Format_Log_Clock(s.LogElapsedMs, clk, sizeof(clk));
		char lbuf[32];
		std::snprintf(lbuf, sizeof(lbuf), "LOG %s", clk);
		bool const pulse = ((s.LogElapsedMs / 500) % 2 == 0);
		c.Draw_Text_Right(df, x0 + cw, y, lbuf, pulse ? COL_RED : COL_AMBER, 255);
	} else {
		c.Draw_Text_Right(df, x0 + cw, y, mode_tag.c_str(), COL_MUTED, 220);
	}
	y += df.LineHeight + gap;

	// Frame time graph.
	Draw_Frame_Graph(c, df, x0, y, cw, graph_h, s, scale);
	y += graph_h + 2;

	// Legend + pacing jitter + stutter count.
	float const cpu_work = std::max(0.0f, s.Latest.CpuBodyMs - s.Latest.ApiWaitMs);
	std::snprintf(buf, sizeof(buf), "TOT:%.1f", s.Latest.IntervalMs);
	px = c.Draw_Text(df, x0, y, buf, COL_WHITE, 245);
	std::snprintf(buf, sizeof(buf), " GPU:%.1f", s.Latest.GpuMs);
	px = c.Draw_Text(df, px, y, buf, COL_CYAN, 245);
	std::snprintf(buf, sizeof(buf), " CPU:%.1f", cpu_work);
	px = c.Draw_Text(df, px, y, buf, COL_AMBER, 245);
	std::snprintf(buf, sizeof(buf), " RT:%.1f", s.Latest.RtBusyMs);
	c.Draw_Text(df, px, y, buf, COL_PURPLE, 245);
	std::snprintf(buf, sizeof(buf), "J:%.1f S:%u", s.Stats.JitterMs, s.LifetimeStutters);
	c.Draw_Text_Right(df, x0 + cw, y, buf, s.LifetimeStutters > 0 ? COL_RED : COL_MUTED, 240);
	y += df.LineHeight + gap;

	c.Fill_Rect(x0, y, cw, 1, COL_RULE, 220);
	y += 1 + gap;

	// CPU & Thread groups.
	std::snprintf(buf, sizeof(buf), "CPU PROC %.0f%% (%.1fc)  SYS %.0f%%  %uc  JOBS %d/%d",
		s.ProcCpuSysPct, s.ProcCpuCoresPct / 100.0f, s.SysCpuPct, s.LogicalCores,
		s.RenderJobsActive, s.RenderJobsTotal);
	c.Draw_Text(df, x0, y, buf, COL_WHITE, 245);
	y += df.LineHeight + 2;

	struct GroupBar { PerfMonMath::ThreadGroup G; char const * Label; uint32_t Col; };
	GroupBar const gbars[] = {
		{ PerfMonMath::ThreadGroup::GameMain,    "Main",   COL_AMBER },
		{ PerfMonMath::ThreadGroup::Render,      "Render", COL_PURPLE },
		{ PerfMonMath::ThreadGroup::RenderJobs,  "Jobs",   COL_BLUE },
		{ PerfMonMath::ThreadGroup::ReadAhead,   "ReadAh", COL_TEAL },
		{ PerfMonMath::ThreadGroup::PsoAhead,    "PsoAh",  COL_CYAN },
		{ PerfMonMath::ThreadGroup::Audio,       "Audio",  COL_GREEN },
		{ PerfMonMath::ThreadGroup::Capture,     "Cap",    COL_SOFT },
		{ PerfMonMath::ThreadGroup::DriverOther, "Drv/Ot", COL_MUTED },
	};
	int const half_w = (cw - gap * 2) / 2;
	int const lbl_w = df.CellWidth * 7;
	int const pct_w = df.CellWidth * 5;
	int const bar_w = std::max(24, half_w - lbl_w - pct_w - 4);
	for (int i = 0; i < 8; ++i) {
		int const col = i % 2;
		int const row = i / 2;
		int const bx = x0 + col * (half_w + gap * 2);
		int const by = y + row * (df.LineHeight + 1);
		float const pct = s.GroupCpuPct[static_cast<int>(gbars[i].G)];
		c.Draw_Text(df, bx, by, gbars[i].Label, COL_SOFT, 235);
		Draw_Mini_Bar(c, bx + lbl_w, by + (df.LineHeight - bar_h) / 2, bar_w, bar_h, pct / 100.0f, gbars[i].Col);
		std::snprintf(buf, sizeof(buf), "%3.0f%%", pct);
		c.Draw_Text_Right(df, bx + half_w, by, buf, COL_WHITE, 235);
	}
	y += 4 * (df.LineHeight + 1) + gap;

	c.Fill_Rect(x0, y, cw, 1, COL_RULE, 220);
	y += 1 + gap;

	// GPU & Memory strip.
	std::snprintf(buf, sizeof(buf), "DRW:%u CMP:%u TRI:%.0fK PSO:%d(%.1fms) Q:%u",
		s.Latest.DrawCalls, s.Latest.ComputeCalls, static_cast<float>(s.Latest.Triangles) / 1000.0f,
		s.Latest.PsosMade, s.Latest.PsoMs, s.Latest.MaxGpuLatency);
	c.Draw_Text(df, x0, y, buf, COL_SOFT, 240);
	y += df.LineHeight;
	std::snprintf(buf, sizeof(buf), "VRAM %.2f/%.1fGB  RAM %.2fGB  ENT %d  MON %.2fms",
		s.Latest.VramUsedMb / 1024.0f, s.Latest.VramBudgetMb / 1024.0f,
		s.Latest.RamWsMb / 1024.0f, s.EntitiesTotal, s.MonitorOverheadMs);
	c.Draw_Text(df, x0, y, buf, COL_WHITE, 245);
	y += df.LineHeight + gap;

	c.Fill_Rect(x0, y, cw, 1, COL_RULE, 220);
	y += 1 + gap;

	// Network / Latency strip.
	if (s.NetActive) {
		char const * route = LatencyView::Route_Note(s.Net.Route);
		std::snprintf(buf, sizeof(buf), "NET RTT %.0fms (pk %.0f j %.1f) L:%d%% D:%dfr/%dms ST:%u %s",
			s.Latest.NetRttMs >= 0.0f ? s.Latest.NetRttMs : 0.0f,
			s.Latest.NetRttPeakMs >= 0.0f ? s.Latest.NetRttPeakMs : 0.0f,
			s.Latest.NetJitterMs,
			s.Latest.NetLossPct,
			s.Latest.NetMaxAhead,
			s.Latest.NetInputDelayMs,
			s.NetStallsTotal,
			route[0] != '\0' ? (s.Net.Route == LatencyView::Route::Relay ? "RLY" : (s.Net.Route == LatencyView::Route::Lan ? "LAN" : "DIR")) : "");
		c.Draw_Text(df, x0, y, buf, Rtt_Color(s.Latest.NetRttMs), 245);
		y += df.LineHeight + 2;
		Draw_Net_Sparkline(c, x0, y, cw, spark_h, s.NetRttHistory, s.NetDelayHistory);
	} else {
		std::snprintf(buf, sizeof(buf), "PACING JIT:%.1fms  WAIT R:%.1f S:%.1f  API:%.1f  Z:%.2fx",
			s.Stats.JitterMs, s.Latest.WaitRenderMs, s.Latest.WaitSubmitMs, s.Latest.ApiWaitMs, s.Latest.Zoom);
		c.Draw_Text(df, x0, y, buf, COL_SOFT, 240);
		y += df.LineHeight + 2;
		c.Fill_Rect(x0, y, cw, spark_h, COL_WELL, 235);
		c.Draw_Border(x0, y, cw, spark_h, 1, COL_RULE, 200);
		std::snprintf(buf, sizeof(buf), "SIM %.1f/%.1f TPS  HD:%.0fKB SH:%.0fKB  DROPS:%u",
			s.SimTps, s.TargetSimTps, s.Latest.HdUploadKb, s.Latest.SheetUploadKb, s.NetPacketDrops);
		c.Draw_Text(df, x0 + 6, y + (spark_h - df.LineHeight) / 2, buf, COL_MUTED, 235);
	}

	if (!full) {
		return;
	}

	// Second column: Detailed CPU stages, GPU views, top threads, memory categories.
	int const vx = accent_w + col1_w + gap;
	c.Fill_Rect(vx - 1, pad, 1, total_h - pad * 2, COL_RULE, 210);
	int const x2 = vx + pad;
	int const w2 = col2_w - pad * 2;
	int y2 = pad;
	int const val_w = df.CellWidth * 6;
	int const name_w = df.CellWidth * 13;
	int const mbar_w = std::max(30, w2 - name_w - val_w - 6);

	auto draw_kv_bar = [&](char const * label, float ms, float max_ms, uint32_t col) {
		c.Draw_Text(df, x2, y2, label, COL_SOFT, 235);
		Draw_Mini_Bar(c, x2 + name_w, y2 + (df.LineHeight - bar_h) / 2, mbar_w, bar_h, max_ms > 0.0f ? ms / max_ms : 0.0f, col);
		std::snprintf(buf, sizeof(buf), "%5.2f", ms);
		c.Draw_Text_Right(df, x2 + w2, y2, buf, COL_WHITE, 240);
		y2 += df.LineHeight;
	};

	c.Draw_Text(df, x2, y2, "CPU STAGES (ms)", COL_AMBER, 255);
	y2 += df.LineHeight + 2;
	float const stage_max = std::max(8.0f, s.Latest.CpuBodyMs);
	draw_kv_bar("Sim AI",       s.Latest.SimAiMs,       stage_max, COL_AMBER);
	draw_kv_bar("  AI Houses",  s.Latest.AiHousesMs,    stage_max, COL_AMBER);
	draw_kv_bar("  AI Teams",   s.Latest.AiTeamsMs,     stage_max, COL_AMBER);
	draw_kv_bar("Sim Queue",    s.Latest.SimQueueMs,    stage_max, COL_AMBER);
	draw_kv_bar("Terrain Prep", s.Latest.TerrainPrepMs, stage_max, COL_GREEN);
	draw_kv_bar("Sprite Rec",   s.Latest.SpriteRecMs,   stage_max, COL_GREEN);
	draw_kv_bar("Light Lists",  s.Latest.LightListsMs,  stage_max, COL_CYAN);
	draw_kv_bar("Shroud",       s.Latest.ShroudMs,      stage_max, COL_BLUE);
	draw_kv_bar("Weather",      s.Latest.WeatherMs,     stage_max, COL_BLUE);
	draw_kv_bar("Combat FX",    s.Latest.CombatFxMs,    stage_max, COL_RED);
	draw_kv_bar("HUD / Radar",  s.Latest.HudMs + s.Latest.RadarMs, stage_max, COL_SOFT);
	draw_kv_bar("Present/Wait", std::max(s.Latest.PresentMs, s.Latest.ApiWaitMs), stage_max, COL_PURPLE);
	y2 += gap;
	c.Fill_Rect(x2, y2, w2, 1, COL_RULE, 220);
	y2 += 1 + gap;

	c.Draw_Text(df, x2, y2, "GPU VIEWS (ms)", COL_CYAN, 255);
	y2 += df.LineHeight + 2;
	float const gv_max = std::max(4.0f, s.Latest.GpuMs);
	draw_kv_bar("World/Terr",   s.Latest.GvWorldMs,    gv_max, COL_CYAN);
	draw_kv_bar("Objects/3D",   s.Latest.GvObjectsMs,  gv_max, COL_CYAN);
	draw_kv_bar("Lights",       s.Latest.GvLightMs,    gv_max, COL_AMBER);
	draw_kv_bar("Material",     s.Latest.GvMaterialMs, gv_max, COL_TEAL);
	draw_kv_bar("Waves/Show",   s.Latest.GvWavesMs + s.Latest.GvShowMs, gv_max, COL_BLUE);
	draw_kv_bar("Haze/Post",    s.Latest.GvHazeMs + s.Latest.GvPostMs,  gv_max, COL_PURPLE);
	draw_kv_bar("HDR/Bloom",    s.Latest.GvHdrMs,      gv_max, COL_RED);
	draw_kv_bar("Overlays/UI",  s.Latest.GvOverlaysMs + s.Latest.GvOtherMs, gv_max, COL_SOFT);
	y2 += gap;
	c.Fill_Rect(x2, y2, w2, 1, COL_RULE, 220);
	y2 += 1 + gap;

	c.Draw_Text(df, x2, y2, "TOP THREADS (1c% / pk)", COL_BLUE, 255);
	y2 += df.LineHeight + 2;
	int const shown_threads = std::min<int>(6, static_cast<int>(s.TopThreads.size()));
	for (int i = 0; i < shown_threads; ++i) {
		PerfMon::ThreadSnapshotRow const & tr = s.TopThreads[static_cast<std::size_t>(i)];
		char short_name[24];
		std::snprintf(short_name, sizeof(short_name), "%.18s", tr.Name.c_str());
		c.Draw_Text(df, x2, y2, short_name, COL_SOFT, 235);
		std::snprintf(buf, sizeof(buf), "%4.0f/%4.0f%%", tr.CpuPct, tr.PeakCpuPct);
		c.Draw_Text_Right(df, x2 + w2, y2, buf, COL_WHITE, 235);
		y2 += df.LineHeight;
	}
	y2 += (6 - shown_threads) * df.LineHeight + gap;
	c.Fill_Rect(x2, y2, w2, 1, COL_RULE, 220);
	y2 += 1 + gap;

	c.Draw_Text(df, x2, y2, "MEMORY (MB) & ENTITIES", COL_GREEN, 255);
	y2 += df.LineHeight + 2;
	auto mb = [&](int kind) { return static_cast<long long>(s.MemCardBytes[kind] / (1024 * 1024)); };
	auto rmb = [&](int kind) { return static_cast<long long>(s.MemRamBytes[kind] / (1024 * 1024)); };
	std::snprintf(buf, sizeof(buf), "Tgt:%lld Kept:%lld Mod:%lld Wrk:%lld",
		mb(MemStats::TARGETS), mb(MemStats::TARGETS_KEPT), mb(MemStats::MODELS), mb(MemStats::WRECKS));
	c.Draw_Text(df, x2, y2, buf, COL_SOFT, 235);
	y2 += df.LineHeight;
	std::snprintf(buf, sizeof(buf), "Spr:%lld Gnd:%lld Sht:%lld Sgn:%lld",
		mb(MemStats::SPRITE_PAGE), mb(MemStats::GROUND_PAGES), mb(MemStats::GROUND_SHEETS), mb(MemStats::SIGNS));
	c.Draw_Text(df, x2, y2, buf, COL_SOFT, 235);
	y2 += df.LineHeight;
	std::snprintf(buf, sizeof(buf), "RA:%lld Tr:%lld Priv:%.0f WS:%.0f",
		rmb(MemStats::READ_AHEAD), mb(MemStats::TRANSIENT), s.Latest.RamPrivMb, s.Latest.RamWsMb);
	c.Draw_Text(df, x2, y2, buf, COL_SOFT, 235);
	y2 += df.LineHeight;
	std::snprintf(buf, sizeof(buf), "I:%d U:%d B:%d A:%d P:%d FX:%d",
		s.InfantryCount, s.UnitCount, s.BuildingCount, s.AircraftCount, s.BulletCount, s.AnimCount + s.ParticleCount);
	c.Draw_Text(df, x2, y2, buf, COL_WHITE, 235);
}

}	// namespace


FrameBuffer Update_If_Due(int viewport_w, int viewport_h, bool clip_badge_active)
{
	FrameBuffer out;
	int const mode = PerfMonMath::Clamp_Mode(PerfMonOptions.Mode);
	if (mode == static_cast<int>(PerfMonMath::Mode::Off) || viewport_w < 160 || viewport_h < 120) {
		return(out);
	}

	OverlayState & st = State();
	SteadyClock::time_point const now = SteadyClock::now();
	int const opacity = PerfMonMath::Clamp_Opacity(PerfMonOptions.Opacity);
	int const scale_pct = PerfMonMath::Clamp_Scale(PerfMonOptions.Scale);
	int const corner = PerfMonMath::Clamp_Corner(PerfMonOptions.Corner);
	bool const config_changed = (mode != st.LastMode || corner != st.LastCorner || opacity != st.LastOpacity
		|| scale_pct != st.LastScale || viewport_w != st.LastViewW || viewport_h != st.LastViewH
		|| clip_badge_active != st.LastClipBadge);

	double const cadence_ms = (mode == static_cast<int>(PerfMonMath::Mode::Compact)) ? 100.0 : 50.0;
	bool const due = !st.HaveRender || config_changed
		|| std::chrono::duration<double, std::milli>(now - st.LastRender).count() >= cadence_ms;

	if (due) {
		SteadyClock::time_point const begin = SteadyClock::now();
		float const res_scale = std::clamp(static_cast<float>(viewport_h) / 1080.0f, 0.75f, 2.25f);
		float const scale = res_scale * (static_cast<float>(scale_pct) / 100.0f);
		Ensure_Fonts(st, scale);
		if (st.HeaderFont.PixelHeight <= 0 || st.DataFont.PixelHeight <= 0) {
			return(out);
		}

		PerfMon::Get_Display_Snapshot(st.Snap);
		int const bg_alpha = std::clamp(static_cast<int>(std::lround(static_cast<float>(opacity) * 2.55f)), 128, 255);
		if (mode == static_cast<int>(PerfMonMath::Mode::Compact)) {
			Draw_Compact(st, scale, bg_alpha);
		} else {
			Draw_Full_Or_Graphs(st, mode == static_cast<int>(PerfMonMath::Mode::Full), scale, bg_alpha);
		}

		int const margin = std::max(8, static_cast<int>(std::lround(14.0f * res_scale)));
		int const rec_reserve_y = clip_badge_active ? static_cast<int>(std::lround(56.0f * res_scale)) : 0;
		PerfMonMath::PanelRect const rect = PerfMonMath::Compute_Panel_Rect(
			viewport_w, viewport_h, st.Canvas.Width, st.Canvas.Height,
			static_cast<PerfMonMath::Corner>(corner), margin, 0, rec_reserve_y);

		st.LastX = rect.X;
		st.LastY = rect.Y;
		st.LastRender = now;
		st.HaveRender = true;
		st.LastMode = mode;
		st.LastCorner = corner;
		st.LastOpacity = opacity;
		st.LastScale = scale_pct;
		st.LastViewW = viewport_w;
		st.LastViewH = viewport_h;
		st.LastClipBadge = clip_badge_active;
		out.Dirty = true;

		float const overhead_ms = static_cast<float>(std::chrono::duration<double, std::milli>(SteadyClock::now() - begin).count());
		PerfMon::Set_Overlay_Overhead_Ms(overhead_ms);
	}

	out.Active = (st.Canvas.Width > 0 && st.Canvas.Height > 0 && !st.Canvas.Pixels.empty());
	out.Pixels = st.Canvas.Pixels.data();
	out.Width = st.Canvas.Width;
	out.Height = st.Canvas.Height;
	out.X = st.LastX;
	out.Y = st.LastY;
	return(out);
}


void Release(void)
{
	OverlayState & st = State();
	st.Canvas.Resize(0, 0);
	st.HaveRender = false;
	st.LastMode = -1;
}

}	// namespace PerfMonOverlay
