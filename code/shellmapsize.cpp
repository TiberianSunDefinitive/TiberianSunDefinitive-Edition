// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "shellmapsize.h"

#include "liveplay.h"
#include "mapsession.h"
#include "shelldialogs.h"
#include "shellform.h"

#include <algorithm>
#include <string>
#include <vector>

namespace {

class ShellMapSizeClass : public ShellFormScreenClass
{
public:
	ShellMapSizeClass()
	{
		Use_Backdrop(150);
		Use_MenuStudio_Skin();
		if (MapSession::Is_Open()) {
			Loaded = Land.Read(MapSession::Project().Text(), LoadError);
			if (Loaded) {
				Draft = MapSize::Draft::From_Land(Land);
				Refresh();
				Focus(ID_LEFT);
			}
		} else {
			LoadError = "A random map has no file.";
		}
	}

protected:
	enum {
		ID_LEFT = 1,
		ID_RIGHT = 2,
		ID_TOP = 3,
		ID_BOTTOM = 4,
		ID_LOCAL_X = 5,
		ID_LOCAL_Y = 6,
		ID_LOCAL_W = 7,
		ID_LOCAL_H = 8,
		ID_FIT_LOCAL = 9,
		ID_APPLY = 10,
		ID_CANCEL = 11
	};

	static constexpr float WIDTH = 2040.0f;
	static constexpr float HEIGHT = 1140.0f;
	static constexpr float PAD = 72.0f;
	static constexpr float LX = PAD;
	static constexpr float LW = 1120.0f;
	static constexpr float RX = 1240.0f;
	static constexpr float RW = WIDTH - PAD - RX;
	static constexpr float FIELD_H = 62.0f;

	virtual float Box_Width() const override { return WIDTH; }
	virtual float Box_Height() const override { return HEIGHT; }
	virtual int Abandoned() override { return 0; }

	virtual void Render(ShellCanvasClass & canvas) override
	{
		Form_Begin(canvas);
		Panel(canvas, 0.0f, 0.0f, WIDTH, HEIGHT);
		Panel_Head(canvas, 0.0f, 0.0f, WIDTH, "MAP", "MAP SIZE", SHELL_AMBER);

		if (!Loaded) {
			Fit_Field(canvas, LX, 130.0f, WIDTH - 2.0f * PAD, LoadError.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_AMBER);
			Form_Button(ID_CANCEL, 0, WIDTH - PAD - 360.0f, HEIGHT - 48.0f - 104.0f, 360.0f, 104.0f, "CLOSE");
			Form_End(canvas);
			return;
		}

		Render_Sides(canvas);
		Render_Size_Bar(canvas);
		Render_Visible_Area(canvas);
		Render_Plan(canvas);
		Render_Outside_Notice(canvas);
		Render_Footer(canvas);
		Form_End(canvas);
	}

	virtual void Number_Entered(int id, int, int value) override
	{
		switch (id) {
		case ID_LEFT:    Draft.Left = value; MapSize::Sync_Default_Local(Draft); break;
		case ID_RIGHT:   Draft.Right = value; MapSize::Sync_Default_Local(Draft); break;
		case ID_TOP:     Draft.Top = value; MapSize::Sync_Default_Local(Draft); break;
		case ID_BOTTOM:  Draft.Bottom = value; MapSize::Sync_Default_Local(Draft); break;
		case ID_LOCAL_X: Draft.Local.X = value; Draft.LocalEdited = true; break;
		case ID_LOCAL_Y: Draft.Local.Y = value; Draft.LocalEdited = true; break;
		case ID_LOCAL_W: Draft.Local.Width = value; Draft.LocalEdited = true; break;
		case ID_LOCAL_H: Draft.Local.Height = value; Draft.LocalEdited = true; break;
		default: return;
		}
		ApplyError.clear();
		Refresh();
	}

	virtual void Pressed(int id, int) override
	{
		if (id == ID_FIT_LOCAL) {
			MapSize::Fit_Local_To_Map(Draft);
			ApplyError.clear();
			Refresh();
		} else if (id == ID_APPLY) {
			Try_Apply();
		} else if (id == ID_CANCEL) {
			Form_Close(0);
		}
	}

	virtual int Form_Key(int code, int) override
	{
		if (code == VK_ESCAPE) return 0;
		return -1;
	}

private:
	void Refresh()
	{
		Val = MapSize::Validate(Draft);
		if (Val.Ok && MapSession::Is_Open()) {
			Outside = MapSize::Count_Outside(Land, MapSession::Project().Text(), Draft);
		} else {
			Outside = {};
		}
		Dirty = true;
	}

	void Mark_Bad(ShellCanvasClass & canvas, float x, float y, float h, bool bad)
	{
		if (bad) canvas.Fill(x, y, 4.0f, h, SHELL_AMBER);
	}

	void Render_Sides(ShellCanvasClass & canvas)
	{
		Fit_Field(canvas, LX, 104.0f, LW, "ADD OR CUT SIDES (NEGATIVE CUTS)", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);

		float const col_w = 540.0f;
		float const col2_x = LX + col_w + 40.0f;
		bool const bad_w = !Val.WidthError.empty() || !Val.SumError.empty();
		bool const bad_h = !Val.HeightError.empty() || !Val.SumError.empty();

		Fit_Field(canvas, LX, 148.0f, col_w, "Left columns", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Number_Field(ID_LEFT, 0, LX, 182.0f, col_w, FIELD_H, Draft.Left, -MapSize::MAX_SIZE_SUM, MapSize::MAX_SIZE_SUM);
		Mark_Bad(canvas, LX, 182.0f, FIELD_H, bad_w);

		Fit_Field(canvas, col2_x, 148.0f, col_w, "Right columns", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Number_Field(ID_RIGHT, 0, col2_x, 182.0f, col_w, FIELD_H, Draft.Right, -MapSize::MAX_SIZE_SUM, MapSize::MAX_SIZE_SUM);
		Mark_Bad(canvas, col2_x, 182.0f, FIELD_H, bad_w);

		if (!Val.WidthError.empty()) {
			Fit_Field(canvas, LX, 252.0f, LW, Val.WidthError.c_str(), SHELL_FONT_BODY, 24.0f, SHELL_AMBER);
		}

		Fit_Field(canvas, LX, 294.0f, col_w, "Top rows", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Number_Field(ID_TOP, 0, LX, 328.0f, col_w, FIELD_H, Draft.Top, -MapSize::MAX_SIZE_SUM, MapSize::MAX_SIZE_SUM);
		Mark_Bad(canvas, LX, 328.0f, FIELD_H, bad_h);

		Fit_Field(canvas, col2_x, 294.0f, col_w, "Bottom rows", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Number_Field(ID_BOTTOM, 0, col2_x, 328.0f, col_w, FIELD_H, Draft.Bottom, -MapSize::MAX_SIZE_SUM, MapSize::MAX_SIZE_SUM);
		Mark_Bad(canvas, col2_x, 328.0f, FIELD_H, bad_h);

		if (!Val.HeightError.empty()) {
			Fit_Field(canvas, LX, 398.0f, LW, Val.HeightError.c_str(), SHELL_FONT_BODY, 24.0f, SHELL_AMBER);
		}
	}

	void Render_Size_Bar(ShellCanvasClass & canvas)
	{
		int const nw = Draft.New_Width();
		int const nh = Draft.New_Height();
		int const sum = nw + nh;
		bool const bad_size = !Val.WidthError.empty() || !Val.HeightError.empty() || !Val.SumError.empty();

		Shell_Open_Ground(canvas, LX, 444.0f, LW, 76.0f);
		std::string const line = "Now " + std::to_string(Draft.OldWidth) + " " SHELL_TIMES " " + std::to_string(Draft.OldHeight)
			+ "    New " + std::to_string(nw) + " " SHELL_TIMES " " + std::to_string(nh);
		Fit_Field(canvas, LX + 24.0f, 466.0f, LW - 280.0f, line.c_str(), SHELL_FONT_BODY, 28.0f, bad_size ? SHELL_AMBER : SHELL_WHITE);

		std::string const sum_text = std::to_string(sum) + " / " + std::to_string(MapSize::MAX_SIZE_SUM);
		canvas.Text(LX + LW - 24.0f, 468.0f, sum_text.c_str(), SHELL_FONT_MONO, 24.0f,
			sum > MapSize::MAX_SIZE_SUM ? SHELL_AMBER : SHELL_MUTED, SHELL_ALIGN_RIGHT);

		if (!Val.SumError.empty()) {
			Fit_Field(canvas, LX, 528.0f, LW, Val.SumError.c_str(), SHELL_FONT_BODY, 24.0f, SHELL_AMBER);
		}
	}

	void Render_Visible_Area(ShellCanvasClass & canvas)
	{
		Fit_Field(canvas, LX, 576.0f, LW - 260.0f, "VISIBLE AREA", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Tip(LX, 570.0f, 360.0f, 36.0f, "The playable part of the map the camera and radar show.");

		float const fw = 256.0f;
		float const gap = 32.0f;
		float const x0 = LX;
		float const x1 = x0 + fw + gap;
		float const x2 = x1 + fw + gap;
		float const x3 = x2 + fw + gap;

		Fit_Field(canvas, x0, 620.0f, fw, "Left edge", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Number_Field(ID_LOCAL_X, 0, x0, 654.0f, fw, FIELD_H, Draft.Local.X, 0, MapSize::MAX_SIZE_SUM);
		Mark_Bad(canvas, x0, 654.0f, FIELD_H, !Val.LocalXError.empty());

		Fit_Field(canvas, x1, 620.0f, fw, "Top edge", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Number_Field(ID_LOCAL_Y, 0, x1, 654.0f, fw, FIELD_H, Draft.Local.Y, 0, MapSize::MAX_SIZE_SUM);
		Mark_Bad(canvas, x1, 654.0f, FIELD_H, !Val.LocalYError.empty());

		Fit_Field(canvas, x2, 620.0f, fw, "Width", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Number_Field(ID_LOCAL_W, 0, x2, 654.0f, fw, FIELD_H, Draft.Local.Width, 0, MapSize::MAX_SIZE_SUM);
		Mark_Bad(canvas, x2, 654.0f, FIELD_H, !Val.LocalWError.empty());

		Fit_Field(canvas, x3, 620.0f, fw, "Height", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Number_Field(ID_LOCAL_H, 0, x3, 654.0f, fw, FIELD_H, Draft.Local.Height, 0, MapSize::MAX_SIZE_SUM);
		Mark_Bad(canvas, x3, 654.0f, FIELD_H, !Val.LocalHError.empty());

		// Placed after the four fields so Tab walks Left -> Top -> Width -> Height cleanly.
		bool const can_fit = Draft.New_Width() >= MapSize::MIN_WIDTH && Draft.New_Height() >= MapSize::MIN_HEIGHT;
		Form_Button(ID_FIT_LOCAL, 0, LX + LW - 240.0f, 562.0f, 240.0f, 46.0f, "FIT TO MAP", can_fit);

		std::string err1, err2;
		auto append = [](std::string & dst, std::string const & msg) {
			if (msg.empty()) return;
			if (!dst.empty()) dst += " ";
			dst += msg;
		};
		append(err1, Val.LocalXError);
		append(err1, Val.LocalWError);
		append(err2, Val.LocalYError);
		append(err2, Val.LocalHError);
		if (!err1.empty()) {
			Fit_Field(canvas, LX, 724.0f, LW, err1.c_str(), SHELL_FONT_BODY, 24.0f, SHELL_AMBER);
		}
		if (!err2.empty()) {
			Fit_Field(canvas, LX, err1.empty() ? 724.0f : 756.0f, LW, err2.c_str(), SHELL_FONT_BODY, 24.0f, SHELL_AMBER);
		}
	}

	void Render_Plan(ShellCanvasClass & canvas)
	{
		Fit_Field(canvas, RX, 104.0f, RW, "OLD MAP IN NEW MAP", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);

		float const py = 148.0f;
		float const ph = 568.0f;
		Shell_Open_Ground(canvas, RX, py, RW, ph);

		MapSize::PlanLayout const plan = MapSize::Compute_Plan(Draft, RX + 32.0f, py + 32.0f, RW - 64.0f, ph - 64.0f);
		if (!plan.Valid) {
			canvas.Text(RX + RW * 0.5f, py + ph * 0.5f - 14.0f, "Size out of range", SHELL_FONT_BODY, 26.0f, SHELL_AMBER, SHELL_ALIGN_CENTER);
		} else {
			if (plan.HasCut && plan.Old.Valid()) {
				canvas.Fill(plan.Old.X, plan.Old.Y, plan.Old.W, plan.Old.H, SHELL_RED, 60);
			}
			if (plan.New.Valid()) {
				canvas.Fill(plan.New.X, plan.New.Y, plan.New.W, plan.New.H,
					plan.HasAdded ? SHELL_GREEN : SHELL_PANEL2, plan.HasAdded ? 55 : 190);
			}
			if (plan.Overlap.Valid()) {
				canvas.Fill(plan.Overlap.X, plan.Overlap.Y, plan.Overlap.W, plan.Overlap.H, SHELL_PANEL2, 235);
				canvas.Fill(plan.Overlap.X, plan.Overlap.Y, plan.Overlap.W, plan.Overlap.H, SHELL_SOFT, 32);
			}
			if (plan.Visible.Valid()) {
				canvas.Fill(plan.Visible.X, plan.Visible.Y, plan.Visible.W, plan.Visible.H, SHELL_AMBER, 28);
				canvas.Frame(plan.Visible.X, plan.Visible.Y, plan.Visible.W, plan.Visible.H, 2.5f, SHELL_AMBER, 230);
			}
			if (plan.Old.Valid() && Draft.Sides_Changed()) {
				float const x0 = plan.Old.X;
				float const y0 = plan.Old.Y;
				float const x1 = x0 + plan.Old.W;
				float const y1 = y0 + plan.Old.H;
				canvas.Line(x0, y0, x1, y0, 2.0f, SHELL_SOFT, 190, true);
				canvas.Line(x0, y1, x1, y1, 2.0f, SHELL_SOFT, 190, true);
				canvas.Line(x0, y0, x0, y1, 2.0f, SHELL_SOFT, 190, true);
				canvas.Line(x1, y0, x1, y1, 2.0f, SHELL_SOFT, 190, true);
			}
			if (plan.New.Valid()) {
				canvas.Frame(plan.New.X, plan.New.Y, plan.New.W, plan.New.H, 3.0f, SHELL_WHITE, 235);
			}
		}

		// Legend below the plan.
		float lx = RX;
		float const ly = 736.0f;
		auto swatch = [&](unsigned rgb, int alpha, bool outline, char const * label) {
			if (outline) {
				canvas.Fill(lx, ly + 4.0f, 20.0f, 20.0f, rgb, 35);
				canvas.Frame(lx, ly + 4.0f, 20.0f, 20.0f, 2.5f, rgb, 230);
			} else {
				canvas.Fill(lx, ly + 4.0f, 20.0f, 20.0f, rgb, alpha);
			}
			float const tw = canvas.Text(lx + 28.0f, ly, label, SHELL_FONT_BODY, 22.0f, SHELL_MUTED);
			lx += 28.0f + tw + 30.0f;
		};
		swatch(SHELL_SOFT, 90, false, "Kept");
		swatch(SHELL_GREEN, 140, false, "Added");
		swatch(SHELL_RED, 150, false, "Cut");
		swatch(SHELL_AMBER, 230, true, "Visible");
	}

	void Render_Outside_Notice(ShellCanvasClass & canvas)
	{
		float const box_w = WIDTH - 2.0f * PAD;
		if (!ApplyError.empty()) {
			Fit_Field(canvas, LX, 836.0f, box_w, ApplyError.c_str(), SHELL_FONT_BODY, 26.0f, SHELL_AMBER);
			return;
		}
		if (!Val.Ok || !Outside.Any()) return;

		Shell_Open_Ground(canvas, LX, 816.0f, box_w, 132.0f);
		canvas.Fill(LX, 816.0f, 6.0f, 132.0f, SHELL_AMBER);
		Fit_Field(canvas, LX + 26.0f, 830.0f, box_w - 48.0f, "Falls outside the new map:", SHELL_FONT_BODY_BOLD, 24.0f, SHELL_AMBER);

		std::string const summary = MapSize::Format_Outside_Summary(Outside);
		std::vector<std::string> const lines = Shell_Wrap(canvas, summary.c_str(), SHELL_FONT_BODY, 25.0f, box_w - 48.0f);
		for (size_t i = 0; i < lines.size() && i < 2u; ++i) {
			Fit_Field(canvas, LX + 26.0f, 868.0f + float(i) * 34.0f, box_w - 48.0f, lines[i].c_str(), SHELL_FONT_BODY, 25.0f, SHELL_WHITE);
		}
	}

	void Render_Footer(ShellCanvasClass & canvas)
	{
		bool const can_apply = Val.Ok && Draft.Has_Changes();
		if (can_apply) {
			Fit_Field(canvas, LX, HEIGHT - 48.0f - 66.0f, WIDTH - 2.0f * PAD - 780.0f,
				"Starts the battle afresh from the edited map.", SHELL_FONT_BODY, 24.0f, SHELL_MUTED);
		}
		Form_Button(ID_APPLY, 0, WIDTH - PAD - 360.0f * 2.0f - 24.0f, HEIGHT - 48.0f - 104.0f, 360.0f, 104.0f, "CHANGE SIZE", can_apply);
		Form_Button(ID_CANCEL, 0, WIDTH - PAD - 360.0f, HEIGHT - 48.0f - 104.0f, 360.0f, 104.0f, "CANCEL");
	}

	void Try_Apply()
	{
		Leave_Field();
		Refresh();
		if (!Loaded || !Val.Ok || !Draft.Has_Changes() || !MapSession::Is_Open()) return;

		bool applied = false;
		std::string err;
		bool const changed = MapSession::Change_Text("Change map size", [&](MapText::Document & doc) {
			applied = MapSize::Apply(doc, Draft, err);
		});
		if (!applied) {
			ApplyError = err.empty() ? "Could not change map size." : err;
			Dirty = true;
			return;
		}
		if (changed) {
			LivePlay::Set_Map_Text(MapSession::Project().Text().Bytes());
		}
		Form_Close(1);
	}

	MapLand::Land Land;
	MapSize::Draft Draft;
	MapSize::Validation Val;
	MapSize::OutsideCounts Outside;
	std::string LoadError;
	std::string ApplyError;
	bool Loaded = false;
};

}


void Shell_Map_Size_Page()
{
	if (!Shell_Dialogs_Available() || !MapSession::Is_Open()) return;
	ShellMapSizeClass page;
	page.Run();
}
