// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "liveplayview.h"

#include "compositedirty.h"
#include "hud.h"
#include "observerzoom.h"
#include "point.h"
#include "rect.h"
#include "shelldraw.h"
#include "surface.h"
#include "video.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace LivePlay {
namespace {

constexpr float EDGE = 10;			// Between the bar and the top of the battlefield, where the pointer still scrolls.

// The bar as it was last painted.
struct Picture {
	ShellCanvasClass Canvas;
	View Shown;
	unsigned long long Look = 0;
	int Width = 0;
	int Height = 0;
};

std::unique_ptr<Picture> Kept;


float Scale()
{
	return std::max(Hud_Scale(), 0.5f);		// Below 1080 lines the letters would be too small to read.
}


struct Face {
	Action Id;
	char const * Label;
	char const * Key;
};

constexpr Face FACES[] = {
	{Action::RESET, "RESET", "CTRL+R"}, {Action::RETURN, "TO MARK", "CTRL+B"}, {Action::PLAY, "PLAY", "SPACE"},
	{Action::STEP, "+1", "."}, {Action::BOOKMARK, "MARK", "CTRL+M"},
	{Action::SCRIPTING, "SCRIPTING", "F6"}, {Action::SETTINGS, "SETTINGS", "F7"},
	{Action::SAVE, "SAVE", "CTRL+S"}, {Action::SAVE_AS, "SAVE AS", "CTRL+SHIFT+S"}
};


// Play and Pause carry their sign beside the word.
void Draw_Sign(ShellCanvasClass & canvas, float x, float y, float size, bool running, unsigned ink)
{
	if (running) {
		canvas.Fill(x, y, size * 0.32f, size, ink);
		canvas.Fill(x + size * 0.58f, y, size * 0.32f, size, ink);
	} else {
		float const triangle[] = {x, y, x + size * 0.9f, y + size * 0.5f, x, y + size};
		canvas.Polygon_Any(triangle, 3, ink);
	}
}


void Paint(ShellCanvasClass & canvas, View const & view)
{
	bool const running = view.State == Mode::RUN;
	Hud_Bar_Ground(canvas, Bar::WIDTH, Bar::HEIGHT);

	Box const & state = Bar::STATE;
	Hud_Bar_Well(canvas, state.X, state.Y, state.W, state.H);
	unsigned const ink = running ? 0x71F473 : view.State == Mode::FINISHED ? 0xFF8A70 : 0xFFD185;
	canvas.Fill(state.X, state.Y, 5, state.H, ink);
	canvas.Text(state.X + 18, state.Y + 6, running ? "LIVE PLAY" : view.State == Mode::FINISHED ? "BATTLE OVER" : "EDITING",
		SHELL_FONT_HUD_LABEL, 28, ink, SHELL_ALIGN_LEFT, 0.05f);
	canvas.Text(state.X + 18, state.Y + 37, view.Moment.c_str(), SHELL_FONT_HUD_LABEL, 19, 0xCAD3D2, SHELL_ALIGN_LEFT, 0.04f);

	canvas.Fill(Bar::DIVIDER_X, 14, 2, Bar::HEIGHT - 28, 0x3A4346);

	int cap = 0;
	for (Face const & face : FACES) {
		Box const b = Bar::Of(face.Id);
		bool const play = face.Id == Action::PLAY;
		bool const enabled = (view.Enabled >> int(face.Id)) & 1;
		unsigned const letters = Hud_Bar_Key(canvas, cap++, b.X, b.Y, b.W, b.H, play && enabled, enabled, enabled && view.Hover == face.Id);
		char const * const label = play && running ? "PAUSE" : face.Label;
		float size = 27;
		float const sign = play ? 21.0f : 0.0f;
		while (size > 20 && canvas.Measure(label, SHELL_FONT_HUD_LABEL, size, 0.04f) + (play ? sign + 9 : 0) > b.W - 14) size -= 1;
		float const width = canvas.Measure(label, SHELL_FONT_HUD_LABEL, size, 0.04f) + (play ? sign + 9 : 0);
		float const x = b.X + (b.W - width) * 0.5f;
		float const y = b.Y + (view.Keys ? 5.0f : 15.0f);
		if (play) Draw_Sign(canvas, x, y + 6, sign, running, letters);
		canvas.Text(x + (play ? sign + 9 : 0), y, label, SHELL_FONT_HUD_LABEL, size, letters, SHELL_ALIGN_LEFT, 0.04f);
		if (view.Keys) {
			float ksize = 18;
			while (ksize > 14 && canvas.Measure(face.Key, SHELL_FONT_HUD_NUM, ksize) > b.W - 10) ksize -= 1;
			canvas.Text(b.X + b.W * 0.5f, b.Y + 37, face.Key, SHELL_FONT_HUD_NUM, ksize, enabled ? 0xB9C2C0 : 0x6E7673, SHELL_ALIGN_CENTER);
		}
	}

	if (view.Line.empty()) return;
	unsigned const words = view.Warning ? 0xFFD185 : 0xF3F5ED;
	canvas.Fill(0, Bar::HEIGHT, Bar::WIDTH, Bar::LINE, 0x0B1012);
	canvas.Frame(0, Bar::HEIGHT, Bar::WIDTH, Bar::LINE, 1.5f, 0x3A4346);
	float size = 26;
	while (size > 16 && canvas.Measure(view.Line.c_str(), SHELL_FONT_HUD_BODY, size) > Bar::WIDTH - 32) size -= 1;
	canvas.Text(Bar::WIDTH * 0.5f, Bar::HEIGHT + (Bar::LINE - size * 1.3f) * 0.5f, view.Line.c_str(), SHELL_FONT_HUD_BODY, size,
		words, SHELL_ALIGN_CENTER);
}

}


Box Bar_Bounds(bool line)
{
	Rect const & field = Tactical_Screen_Rect();
	float const scale = Scale();
	int const width = int(std::ceil(Bar::WIDTH * scale));
	return {field.X + (field.Width - width) / 2, field.Y + int(EDGE * scale), width,
		int(std::ceil((Bar::HEIGHT + (line ? Bar::LINE : 0)) * scale))};
}


Box Bar_Bounds(Action id)
{
	Box const bar = Bar_Bounds(false);
	Box const button = Bar::Of(id);
	float const scale = Scale();
	return {bar.X + int(button.X * scale), bar.Y + int(button.Y * scale), int(button.W * scale), int(button.H * scale)};
}


Action Bar_Pick(Point2D const & at)
{
	Box const bar = Bar_Bounds(false);
	if (!bar.Contains(at.X, at.Y)) return Action::NONE;
	return Bar::Pick(int((at.X - bar.X) / Scale()), int((at.Y - bar.Y) / Scale()));
}


void Draw_Bar(Surface & surface, View const & view)
{
	Box const b = Bar_Bounds(!view.Line.empty());
	if (!Kept) Kept = std::make_unique<Picture>();
	Picture & picture = *Kept;
	if (picture.Width != b.W || picture.Height != b.H || picture.Look != Hud_Look() || picture.Shown != view) {
		if (!picture.Canvas.Resize(b.W, b.H)) return;
		picture.Canvas.Set_Transform(Scale(), 0, 0);
		picture.Canvas.Clear(0x0A0B0A);
		Paint(picture.Canvas, view);
		picture.Canvas.Sync();
		picture.Shown = view;
		picture.Look = Hud_Look();
		picture.Width = b.W;
		picture.Height = b.H;
	}
	Video_Ui_Scope_Rect(b.X, b.Y, b.W, b.H);
	CompositeDirtyKnownLockScope known;
	picture.Canvas.Copy_To_Surface(surface, b.X, b.Y);
	CompositeDirty_Mark_Surface(&surface, Rect(b.X, b.Y, b.W, b.H));
}


void Release_Bar()
{
	Kept.reset();
}

}
