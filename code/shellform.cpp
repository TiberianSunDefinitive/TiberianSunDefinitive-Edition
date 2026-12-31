// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "shellform.h"

#include "keyboard.h"
#include "win.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>

namespace {

int const FORM_HIT_LIST_BG = -301;
int const FORM_HIT_LIST_SCROLL = -302;
int const FORM_HIT_PICKER_DISMISS = -303;
int const FORM_HIT_PICKER_PANEL = -304;
int const FORM_HIT_PICKER_FILTER = -305;
int const FORM_HIT_PICKER_ROW = -306;
int const FORM_HIT_PICKER_SCROLL = -307;

float const FIELD_PAD_L = 18.0f;
float const FIELD_PAD_R = 18.0f;
float const PICKER_MARGIN = 24.0f;
float const PICKER_PAD = 8.0f;
float const PICKER_FILTER_H = 52.0f;
float const PICKER_GAP = 6.0f;
float const PICKER_ROW_H = 52.0f;
int const PICKER_MAX_ROWS = 12;
size_t const CLIPBOARD_CHAR_LIMIT = 16384;


float Field_Font_Size(float h)
{
	return std::clamp(h * 0.50f, 22.0f, 32.0f);
}


float Field_Text_Y(float y, float h, float size)
{
	return y + h * 0.5f - size * 0.56f;
}


// Unicode clipboard read/write through one helper; fails quietly on any system or empty-data error.
bool Form_Clipboard(bool write, std::string & utf8)
{
	if (write) {
		if (utf8.empty() || !OpenClipboard(MainWindow)) return false;
		bool done = false;
		int const wlen = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), nullptr, 0);
		if (wlen > 0) {
			HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, ((size_t)wlen + 1u) * sizeof(wchar_t));
			if (mem != nullptr) {
				wchar_t * dst = static_cast<wchar_t *>(GlobalLock(mem));
				if (dst != nullptr) {
					MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), dst, wlen);
					dst[wlen] = L'\0';
					GlobalUnlock(mem);
					done = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
				}
				if (!done) GlobalFree(mem);
			}
		}
		CloseClipboard();
		return done;
	}

	utf8.clear();
	if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard(MainWindow)) return false;
	HANDLE const data = GetClipboardData(CF_UNICODETEXT);
	if (data != nullptr) {
		wchar_t const * src = static_cast<wchar_t const *>(GlobalLock(data));
		if (src != nullptr) {
			size_t const max_units = std::min<size_t>(GlobalSize(data) / sizeof(wchar_t), CLIPBOARD_CHAR_LIMIT);
			size_t const wlen = wcsnlen(src, max_units);
			if (wlen > 0) {
				int const u8len = WideCharToMultiByte(CP_UTF8, 0, src, (int)wlen, nullptr, 0, nullptr, nullptr);
				if (u8len > 0) {
					utf8.resize((size_t)u8len);
					WideCharToMultiByte(CP_UTF8, 0, src, (int)wlen, &utf8[0], u8len, nullptr, nullptr);
				}
			}
			GlobalUnlock(data);
		}
	}
	CloseClipboard();
	return !utf8.empty();
}


bool Is_Text_Input_Key(int code)
{
	if (code == VK_SPACE || code == VK_PROCESSKEY) return true;
	if (code >= '0' && code <= '9') return true;
	if (code >= 'A' && code <= 'Z') return true;
	if (code >= VK_NUMPAD0 && code <= VK_DIVIDE) return true;
	if (code >= VK_OEM_1 && code <= VK_OEM_8) return true;
	if (code == VK_OEM_102) return true;
	return false;
}

} // namespace


void ShellFormScreenClass::Form_Begin(ShellCanvasClass & canvas)
{
	FrameCanvas = &canvas;
	float ox = 0.0f, oy = 0.0f;
	canvas.Get_Transform(LastScale, ox, oy);
	if (LastScale <= 0.0f) LastScale = 1.0f;
	Controls.clear();
	Lists.clear();
	ControlsStale = false;
}


void ShellFormScreenClass::Form_End(ShellCanvasClass & canvas)
{
	// Drop editing or an open picker if a page redraw removed or disabled its control.
	if (Editing) {
		ControlEntry const * ctrl = Find_Control(EditId, EditArg);
		if (ctrl == nullptr || !ctrl->Enabled || ctrl->Kind != EditKind) {
			Editing = false;
			EditId = -1;
			EditArg = 0;
			EditFilterList = nullptr;
			EditScrollX = 0.0f;
		}
	}
	if (PendingPickerOpen) {
		PendingPickerOpen = false;
		ControlEntry const * anchor = Find_Control(PendingPickerId, PendingPickerArg);
		if (anchor != nullptr && anchor->Enabled && anchor->Kind == CTRL_PICK) {
			FocusId = anchor->Id;
			FocusArg = anchor->Arg;
			TabAnchorId = anchor->Id;
			TabAnchorArg = anchor->Arg;
			TabAnchorIndex = Find_Control_Index(anchor->Id, anchor->Arg);
			++FocusGen;
			Begin_Picker(anchor->Id, anchor->Arg, anchor->X, anchor->Y, anchor->W, anchor->H);
		}
	}
	if (TabAnchorId >= 0) {
		int const idx = Find_Control_Index(TabAnchorId, TabAnchorArg);
		if (idx >= 0) TabAnchorIndex = idx;
	}
	if (Picker.Open) {
		ControlEntry const * anchor = Find_Control(Picker.TriggerId, Picker.TriggerArg);
		if (anchor == nullptr || !anchor->Enabled || anchor->Kind != CTRL_PICK) {
			Close_Picker();
		} else {
			Picker.AnchorX = anchor->X;
			Picker.AnchorY = anchor->Y;
			Picker.AnchorW = anchor->W;
			Picker.AnchorH = anchor->H;
			Draw_Picker(canvas);
		}
	}
	FrameCanvas = nullptr;
}


void ShellFormScreenClass::Restore_Clip(ShellCanvasClass & canvas) const
{
	if (Box_Width() > 0.0f && Box_Height() > 0.0f) {
		canvas.Set_Clip(0.0f, 0.0f, Box_Width(), Box_Height());
	} else {
		canvas.Clear_Clip();
	}
}


void ShellFormScreenClass::Reset_Blink()
{
	CaretVisible = true;
	CaretBlinkAt = GetTickCount();
}


void ShellFormScreenClass::Draw_Active_Edit(ShellCanvasClass & canvas, FormTextClass const & edit, float & scroll_x,
	float x, float y, float w, float h, char const * placeholder, bool hover)
{
	Shell_Entry_Ground(canvas, x, y, w, h, true, hover);
	float const size = Field_Font_Size(h);
	float const tx = x + FIELD_PAD_L;
	float const ty = Field_Text_Y(y, h, size);
	float const room = std::max(16.0f, w - FIELD_PAD_L - FIELD_PAD_R);
	std::string const & text = edit.Text();

	float const full_w = text.empty() ? 0.0f : canvas.Measure(text.c_str(), SHELL_FONT_BODY, size);
	float const caret_x = edit.Caret_Pos() == 0
		? 0.0f
		: canvas.Measure(text.substr(0, edit.Caret_Pos()).c_str(), SHELL_FONT_BODY, size);

	if (full_w <= room) {
		scroll_x = 0.0f;
	} else {
		if (caret_x - scroll_x < 0.0f) scroll_x = std::max(0.0f, caret_x - 24.0f);
		if (caret_x - scroll_x > room - 4.0f) scroll_x = caret_x - (room - 4.0f);
		scroll_x = std::clamp(scroll_x, 0.0f, std::max(0.0f, full_w - room + 6.0f));
	}

	canvas.Set_Clip(tx - 2.0f, y + 4.0f, room + 4.0f, std::max(4.0f, h - 8.0f));
	if (edit.Has_Selection()) {
		size_t const a = edit.Selection_Start();
		size_t const b = edit.Selection_End();
		float const sx0 = a == 0 ? 0.0f : canvas.Measure(text.substr(0, a).c_str(), SHELL_FONT_BODY, size);
		float const sx1 = canvas.Measure(text.substr(0, b).c_str(), SHELL_FONT_BODY, size);
		canvas.Fill(tx + sx0 - scroll_x, y + 8.0f, std::max(2.0f, sx1 - sx0), std::max(4.0f, h - 16.0f), Shell_Highlight(canvas), 85);
	}
	if (!text.empty()) {
		canvas.Text(tx - scroll_x, ty, text.c_str(), SHELL_FONT_BODY, size, SHELL_WHITE);
	} else if (placeholder != nullptr && placeholder[0] != '\0') {
		canvas.Text(tx, ty, placeholder, SHELL_FONT_BODY, size, SHELL_MUTED);
	}
	if (CaretVisible) {
		canvas.Fill(tx + caret_x - scroll_x, y + 10.0f, 3.0f, std::max(4.0f, h - 20.0f), Shell_Highlight(canvas));
	}
	Restore_Clip(canvas);
}


void ShellFormScreenClass::Text_Field(int id, int arg, float x, float y, float w, float h,
	std::string const & value, int max_bytes, char const * forbidden, bool enabled)
{
	if (FrameCanvas == nullptr) return;
	ShellCanvasClass & canvas = *FrameCanvas;

	ControlEntry entry;
	entry.Kind = CTRL_TEXT;
	entry.Id = id;
	entry.Arg = arg;
	entry.X = x;
	entry.Y = y;
	entry.W = w;
	entry.H = h;
	entry.Enabled = enabled;
	entry.MaxBytes = max_bytes;
	entry.ValueText = value;
	entry.Forbidden = forbidden != nullptr ? forbidden : "";
	Controls.push_back(entry);

	// Focus() called before the first Render() activates editing on the frame the field appears.
	if (enabled && Has_Focus(id, arg) && !Editing && !Picker.Open) {
		Start_Edit(Controls.back(), true);
	}

	bool const active = enabled && Editing && EditKind == CTRL_TEXT && EditId == id && EditArg == arg;
	bool const hover = enabled && !Picker.Open && Is_Hover(id, arg);
	if (active) {
		Draw_Active_Edit(canvas, Edit, EditScrollX, x, y, w, h, nullptr, hover);
	} else {
		if (!enabled) {
			canvas.Fill(x, y, w, h, SHELL_RULE, SHELL_QUIET_REST / 2);
		} else {
			Shell_Entry_Ground(canvas, x, y, w, h, false, hover);
			if (Has_Focus(id, arg)) Shell_Key_Bar(canvas, x, y, h);
		}
		float const size = Field_Font_Size(h);
		float const room = std::max(16.0f, w - FIELD_PAD_L - FIELD_PAD_R);
		Fit_Field(canvas, x + FIELD_PAD_L, Field_Text_Y(y, h, size), room, value.c_str(), SHELL_FONT_BODY, size, enabled ? SHELL_WHITE : SHELL_RULE2);
	}

	if (enabled) {
		Hit(x, y, w, h, id, arg, SHELL_HIT_PLAIN);
	}
}


void ShellFormScreenClass::Number_Field(int id, int arg, float x, float y, float w, float h,
	int value, int min, int max, bool enabled)
{
	if (FrameCanvas == nullptr) return;
	ShellCanvasClass & canvas = *FrameCanvas;

	ControlEntry entry;
	entry.Kind = CTRL_NUMBER;
	entry.Id = id;
	entry.Arg = arg;
	entry.X = x;
	entry.Y = y;
	entry.W = w;
	entry.H = h;
	entry.Enabled = enabled;
	entry.MinInt = min;
	entry.MaxInt = max;
	entry.ValueInt = value;
	Controls.push_back(entry);

	if (enabled && Has_Focus(id, arg) && !Editing && !Picker.Open) {
		Start_Edit(Controls.back(), true);
	}

	bool const active = enabled && Editing && EditKind == CTRL_NUMBER && EditId == id && EditArg == arg;
	bool const hover = enabled && !Picker.Open && Is_Hover(id, arg);
	if (active) {
		Draw_Active_Edit(canvas, Edit, EditScrollX, x, y, w, h, nullptr, hover);
	} else {
		if (!enabled) {
			canvas.Fill(x, y, w, h, SHELL_RULE, SHELL_QUIET_REST / 2);
		} else {
			Shell_Entry_Ground(canvas, x, y, w, h, false, hover);
			if (Has_Focus(id, arg)) Shell_Key_Bar(canvas, x, y, h);
		}
		std::string const shown = std::to_string(value);
		float const size = Field_Font_Size(h);
		float const room = std::max(16.0f, w - FIELD_PAD_L - FIELD_PAD_R);
		Fit_Field(canvas, x + FIELD_PAD_L, Field_Text_Y(y, h, size), room, shown.c_str(), SHELL_FONT_BODY, size, enabled ? SHELL_WHITE : SHELL_RULE2);
	}

	if (enabled) {
		Hit(x, y, w, h, id, arg, SHELL_HIT_PLAIN);
	}
}


void ShellFormScreenClass::Pick_Field(int id, int arg, float x, float y, float w, float h,
	std::string const & shown, bool missing, bool enabled)
{
	if (FrameCanvas == nullptr) return;
	ShellCanvasClass & canvas = *FrameCanvas;

	ControlEntry entry;
	entry.Kind = CTRL_PICK;
	entry.Id = id;
	entry.Arg = arg;
	entry.X = x;
	entry.Y = y;
	entry.W = w;
	entry.H = h;
	entry.Enabled = enabled;
	Controls.push_back(entry);

	bool const open = Picker.Open && Picker.TriggerId == id && Picker.TriggerArg == arg;
	bool const focused = enabled && Has_Focus(id, arg);
	bool const hover = enabled && !Picker.Open && Is_Hover(id, arg);

	if (!enabled) {
		canvas.Fill(x, y, w, h, SHELL_RULE, SHELL_QUIET_REST / 2);
	} else {
		Shell_Quiet_Ground(canvas, x, y, w, h, open || focused || hover);
		if (open || focused) Shell_Key_Bar(canvas, x, y, h);
	}

	float const chevron_w = 42.0f;
	float const size = Field_Font_Size(h);
	unsigned const ink = !enabled ? SHELL_RULE2 : (missing ? SHELL_AMBER : SHELL_WHITE);
	Fit_Field(canvas, x + FIELD_PAD_L, Field_Text_Y(y, h, size), std::max(16.0f, w - FIELD_PAD_L - chevron_w), shown.c_str(), SHELL_FONT_BODY, size, ink);

	unsigned const chev_ink = !enabled ? SHELL_RULE2 : (missing ? SHELL_AMBER : (open || focused || hover ? SHELL_WHITE : SHELL_MUTED));
	float const cx = x + w - chevron_w * 0.5f;
	float const cy = y + h * 0.5f;
	float const s = std::clamp(h * 0.13f, 5.0f, 8.0f);
	if (open) {
		float pts[] = {cx - s, cy + s * 0.45f, cx, cy - s * 0.45f, cx + s, cy + s * 0.45f};
		canvas.Polyline(pts, 3, 2.5f, chev_ink);
	} else {
		float pts[] = {cx - s, cy - s * 0.45f, cx, cy + s * 0.45f, cx + s, cy - s * 0.45f};
		canvas.Polyline(pts, 3, 2.5f, chev_ink);
	}

	if (enabled) {
		Hit(x, y, w, h, id, arg, SHELL_HIT_PLAIN);
	}
}


void ShellFormScreenClass::Check_Field(int id, int arg, float x, float y, float w, float h,
	char const * label, bool on, bool enabled)
{
	if (FrameCanvas == nullptr) return;
	ShellCanvasClass & canvas = *FrameCanvas;

	ControlEntry entry;
	entry.Kind = CTRL_CHECK;
	entry.Id = id;
	entry.Arg = arg;
	entry.X = x;
	entry.Y = y;
	entry.W = w;
	entry.H = h;
	entry.Enabled = enabled;
	entry.CheckedOn = on;
	Controls.push_back(entry);

	bool const focused = enabled && Has_Focus(id, arg);
	bool const hover = enabled && !Picker.Open && Is_Hover(id, arg);
	if (focused) {
		Shell_Quiet_Ground(canvas, x, y, w, h, true);
		Shell_Key_Bar(canvas, x, y, h);
	} else if (hover) {
		Shell_Quiet_Ground(canvas, x, y, w, h, false);
	}

	float const box = std::clamp(h - 16.0f, 24.0f, 40.0f);
	float const bx = x + 14.0f;
	float const by = y + (h - box) * 0.5f;
	if (!enabled) {
		canvas.Fill(bx, by, box, box, SHELL_RULE, SHELL_QUIET_REST / 2);
	} else {
		canvas.Fill(bx, by, box, box, on ? SHELL_WHITE : (hover || focused ? SHELL_MUTED : SHELL_RULE2));
	}
	if (on) {
		float tick[] = {
			bx + box * 0.20f, by + box * 0.52f,
			bx + box * 0.43f, by + box * 0.75f,
			bx + box * 0.82f, by + box * 0.25f
		};
		canvas.Polyline(tick, 3, std::max(3.0f, box * 0.11f), enabled ? SHELL_BLACK : SHELL_MUTED);
	}
	if (label != nullptr && label[0] != '\0') {
		float const size = std::clamp(h * 0.48f, 22.0f, 28.0f);
		float const lx = bx + box + 16.0f;
		unsigned const ink = !enabled ? SHELL_RULE2 : (hover || focused ? SHELL_WHITE : SHELL_SOFT);
		Fit_Field(canvas, lx, Field_Text_Y(y, h, size), std::max(16.0f, x + w - 10.0f - lx), label, SHELL_FONT_BODY, size, ink);
	}

	if (enabled) {
		Hit(x, y, w, h, id, arg, SHELL_HIT_CHECK | (on ? SHELL_HIT_STATE_ON : 0));
	}
}


void ShellFormScreenClass::Form_Button(int id, int arg, float x, float y, float w, float h,
	char const * label, bool enabled)
{
	if (FrameCanvas == nullptr) return;
	ShellCanvasClass & canvas = *FrameCanvas;

	ControlEntry entry;
	entry.Kind = CTRL_BUTTON;
	entry.Id = id;
	entry.Arg = arg;
	entry.X = x;
	entry.Y = y;
	entry.W = w;
	entry.H = h;
	entry.Enabled = enabled;
	Controls.push_back(entry);

	bool const focused = enabled && Has_Focus(id, arg);
	bool const hover = enabled && !Picker.Open && Is_Hover(id, arg);

	if (!enabled) {
		canvas.Fill(x, y, w, h, SHELL_RULE, SHELL_QUIET_REST / 2);
	} else {
		Shell_Quiet_Ground(canvas, x, y, w, h, focused || hover);
		if (focused) Shell_Key_Bar(canvas, x, y, h);
	}

	if (label != nullptr && label[0] != '\0') {
		float size = std::clamp(h * 0.44f, 20.0f, 30.0f);
		float const room = std::max(16.0f, w - 28.0f);
		float const wide = canvas.Measure(label, SHELL_FONT_DISPLAY, size, 0.08f);
		if (wide > room && wide > 0.0f) {
			size = std::max(16.0f, size * room / wide);
		}
		unsigned const ink = !enabled ? SHELL_RULE2 : (focused || hover ? SHELL_WHITE : SHELL_SOFT);
		std::string const shown = Fit(canvas, label, SHELL_FONT_DISPLAY, size, room, 0.08f);
		canvas.Text(x + w * 0.5f, Field_Text_Y(y, h, size), shown.c_str(), SHELL_FONT_DISPLAY, size, ink, SHELL_ALIGN_CENTER, 0.08f);
	}

	if (enabled) {
		Hit(x, y, w, h, id, arg, SHELL_HIT_BUTTON);
	}
}


void ShellFormScreenClass::Filter_Field(int id, float x, float y, float w, float h,
	ShellListState & list, char const * empty_text)
{
	if (FrameCanvas == nullptr) return;
	ShellCanvasClass & canvas = *FrameCanvas;

	ControlEntry entry;
	entry.Kind = CTRL_FILTER;
	entry.Id = id;
	entry.Arg = 0;
	entry.X = x;
	entry.Y = y;
	entry.W = w;
	entry.H = h;
	entry.Enabled = true;
	entry.MaxBytes = 128;
	entry.ValueText = list.Filter;
	entry.ListPtr = &list;
	Controls.push_back(entry);

	if (Has_Focus(id, 0) && !Editing && !Picker.Open) {
		Start_Edit(Controls.back(), true);
	}

	bool const active = Editing && EditKind == CTRL_FILTER && EditId == id && EditArg == 0;
	bool const hover = !Picker.Open && Is_Hover(id, 0);
	if (active) {
		EditFilterList = &list;
		Draw_Active_Edit(canvas, Edit, EditScrollX, x, y, w, h, empty_text, hover);
	} else {
		Shell_Entry_Ground(canvas, x, y, w, h, false, hover);
		if (Has_Focus(id, 0)) Shell_Key_Bar(canvas, x, y, h);
		float const size = Field_Font_Size(h);
		float const room = std::max(16.0f, w - FIELD_PAD_L - FIELD_PAD_R);
		bool const empty = list.Filter.empty();
		char const * shown = empty ? (empty_text != nullptr ? empty_text : "") : list.Filter.c_str();
		Fit_Field(canvas, x + FIELD_PAD_L, Field_Text_Y(y, h, size), room, shown, SHELL_FONT_BODY, size, empty ? SHELL_MUTED : SHELL_WHITE);
	}

	Hit(x, y, w, h, id, 0, SHELL_HIT_PLAIN);
}


void ShellFormScreenClass::List(int id, float x, float y, float w, float h, float row_h,
	ShellListState & list, std::vector<int> const & rows,
	std::function<void(ShellCanvasClass & canvas, int index, float x, float y, float w, float h, bool current)> const & paint)
{
	if (FrameCanvas == nullptr) return;
	ShellCanvasClass & canvas = *FrameCanvas;

	int const list_idx = (int)Lists.size();
	Lists.push_back({id, &list, rows});

	ControlEntry entry;
	entry.Kind = CTRL_LIST;
	entry.Id = id;
	entry.Arg = 0;
	entry.X = x;
	entry.Y = y;
	entry.W = w;
	entry.H = h;
	entry.Enabled = true;
	entry.ListPtr = &list;
	entry.ListIndex = list_idx;
	Controls.push_back(entry);

	int const count = (int)rows.size();
	float const rh = std::max(16.0f, row_h);
	int const visible = std::max(1, (int)std::floor(h / rh));
	int const max_scroll = std::max(0, count - visible);
	list.Visible = visible;
	list.Total = count;
	list.Scroll = std::clamp(list.Scroll, 0, max_scroll);

	bool const has_bar = (count > visible);
	float const content_w = has_bar ? std::max(16.0f, w - ShellRowScrollClass::WIDTH) : w;
	bool const list_focused = Has_Focus(id, 0);

	Hit(x, y, content_w, h, FORM_HIT_LIST_BG, list_idx, SHELL_HIT_PLAIN);

	bool drew_current = false;
	for (int r = 0; r < visible && list.Scroll + r < count; ++r) {
		int const source_index = rows[(size_t)(list.Scroll + r)];
		float const ry = y + r * rh;
		bool const last = (r + 1 >= visible) || (list.Scroll + r + 1 >= count);
		bool const current = (source_index == list.Current);
		bool const hover = !Picker.Open && Is_Hover(id, source_index);

		// Flat cell ground + separator; active row gets solid tint + left bar without gradient glow.
		Shell_Open_Cell(canvas, x, ry, content_w, rh, 0.0f, r == 0, last, false, !current && hover);
		if (current) {
			float const fill_h = last ? rh : std::max(2.0f, rh - 2.0f);
			Shell_Quiet_Ground(canvas, x, ry, content_w, fill_h, true);
			Shell_Key_Bar(canvas, x, ry, fill_h);
			drew_current = true;
		}
		if (paint) {
			paint(canvas, source_index, x, ry, content_w, rh, current);
		}
		Hit(x, ry, content_w, rh, id, source_index, SHELL_HIT_PLAIN);
	}

	if (list_focused && !drew_current) {
		Shell_Key_Bar(canvas, x, y, std::min(h, rh));
	}

	if (list.Bar.Draw(canvas, x + w, y, h, count, visible, list.Scroll, !Picker.Open && Is_Hover(FORM_HIT_LIST_SCROLL, list_idx))) {
		Hit(x + w - ShellRowScrollClass::WIDTH, y, ShellRowScrollClass::WIDTH, h, FORM_HIT_LIST_SCROLL, list_idx, SHELL_HIT_DRAG);
	}
}


ShellFormScreenClass::ControlEntry const * ShellFormScreenClass::Find_Control(int id, int arg) const
{
	for (ControlEntry const & ctrl : Controls) {
		if (ctrl.Id == id && ctrl.Arg == arg) return &ctrl;
	}
	return nullptr;
}


int ShellFormScreenClass::Find_Control_Index(int id, int arg) const
{
	for (int i = 0; i < (int)Controls.size(); ++i) {
		if (Controls[(size_t)i].Id == id && Controls[(size_t)i].Arg == arg) return i;
	}
	return -1;
}


ShellFormScreenClass::ListEntry * ShellFormScreenClass::Find_List(int id)
{
	for (ListEntry & entry : Lists) {
		if (entry.Id == id) return &entry;
	}
	return nullptr;
}


void ShellFormScreenClass::Start_Edit(ControlEntry const & ctrl, bool select_all)
{
	Editing = true;
	EditKind = ctrl.Kind;
	EditId = ctrl.Id;
	EditArg = ctrl.Arg;
	EditScrollX = 0.0f;
	EditFilterList = ctrl.Kind == CTRL_FILTER ? ctrl.ListPtr : nullptr;
	if (ctrl.Kind == CTRL_NUMBER) {
		Edit.Configure_Number(ctrl.MinInt, ctrl.MaxInt);
		Edit.Set_Int(ctrl.ValueInt);
		EditOriginInt = ctrl.ValueInt;
		EditOrigin = Edit.Text();
	} else {
		Edit.Configure_Text(ctrl.MaxBytes, ctrl.Kind == CTRL_FILTER ? std::string_view() : std::string_view(ctrl.Forbidden));
		Edit.Set(ctrl.ValueText);
		EditOrigin = ctrl.ValueText;
	}
	if (select_all) Edit.Select_All();
	Reset_Blink();
	Dirty = true;
}


void ShellFormScreenClass::Sync_Filter()
{
	if (Editing && EditKind == CTRL_FILTER && EditFilterList != nullptr) {
		if (EditFilterList->Filter != Edit.Text()) {
			EditFilterList->Filter = Edit.Text();
			EditFilterList->Scroll = 0;
			ControlsStale = true;
		}
	}
}


void ShellFormScreenClass::Focus(int id, int arg)
{
	if (FocusId == id && FocusArg == arg) {
		if (Editing && EditId == id && EditArg == arg) {
			Edit.Select_All();
			Reset_Blink();
			Dirty = true;
			return;
		}
		if (!Editing && !Picker.Open) {
			if (ControlEntry const * ctrl = Find_Control(id, arg)) {
				if (ctrl->Enabled && (ctrl->Kind == CTRL_TEXT || ctrl->Kind == CTRL_NUMBER || ctrl->Kind == CTRL_FILTER)) {
					Start_Edit(*ctrl, true);
				}
			} else if (id >= 0) {
				ControlsStale = true;
			}
		}
		return;
	}
	if (Editing && (EditId != id || EditArg != arg)) {
		Leave_Field();
	}
	if (Picker.Open) {
		Close_Picker();
	}
	FocusId = id;
	FocusArg = arg;
	TabAnchorId = id;
	TabAnchorArg = arg;
	int const idx = Find_Control_Index(id, arg);
	if (idx >= 0) TabAnchorIndex = idx;
	++FocusGen;
	Dirty = true;
	if (ControlEntry const * ctrl = Find_Control(id, arg)) {
		if (ctrl->Enabled && (ctrl->Kind == CTRL_TEXT || ctrl->Kind == CTRL_NUMBER || ctrl->Kind == CTRL_FILTER)) {
			Start_Edit(*ctrl, true);
		}
	} else if (id >= 0) {
		ControlsStale = true;
	}
}


bool ShellFormScreenClass::Has_Focus(int id, int arg) const
{
	return FocusId == id && FocusArg == arg;
}


bool ShellFormScreenClass::Leave_Field()
{
	if (!Editing) return false;

	int const id = EditId;
	int const arg = EditArg;
	ControlKind const kind = EditKind;
	bool changed = false;
	std::string accepted_text;
	int accepted_int = 0;

	if (Edit.Modified()) {
		if (kind == CTRL_TEXT) {
			accepted_text = Edit.Text();
			changed = (accepted_text != EditOrigin);
		} else if (kind == CTRL_NUMBER) {
			if (Edit.Text() != EditOrigin) {
				accepted_int = Edit.Accept_Int();
				changed = (accepted_int != EditOriginInt);
			}
		}
	}

	Editing = false;
	EditId = -1;
	EditArg = 0;
	EditScrollX = 0.0f;
	EditFilterList = nullptr;
	if (FocusId == id && FocusArg == arg) {
		FocusId = -1;
		FocusArg = 0;
	}
	Dirty = true;

	if (changed) {
		if (kind == CTRL_TEXT) Text_Entered(id, arg, accepted_text);
		else if (kind == CTRL_NUMBER) Number_Entered(id, arg, accepted_int);
	}
	return changed;
}


void ShellFormScreenClass::Open_Picker(int id, int arg)
{
	PendingPickerOpen = true;
	PendingPickerId = id;
	PendingPickerArg = arg;
	Dirty = true;
}


void ShellFormScreenClass::Reset_Controls()
{
	Editing = false;
	EditId = -1;
	EditArg = 0;
	EditScrollX = 0.0f;
	EditFilterList = nullptr;
	Controls.clear();
	Lists.clear();
	ControlsStale = true;
	Dirty = true;
}


bool ShellFormScreenClass::Focus_First_Text(int min_id)
{
	for (ControlEntry const & ctrl : Controls) {
		if (ctrl.Enabled && ctrl.Kind == CTRL_TEXT && ctrl.Id >= min_id) {
			Focus(ctrl.Id, ctrl.Arg);
			return true;
		}
	}
	return false;
}


void ShellFormScreenClass::Form_Close(int result)
{
	PendingResult = result;
	Dirty = true;
}


size_t ShellFormScreenClass::Hit_Caret(FormTextClass const & edit, float scroll_x, float field_x, float field_h, float click_x)
{
	std::string const & text = edit.Text();
	if (text.empty()) return 0;
	if (MeasureCanvas.Get_Width() <= 0) {
		if (!MeasureCanvas.Resize(8, 8)) return text.size();
	}

	float const size = Field_Font_Size(field_h);
	float const target = click_x - (field_x + FIELD_PAD_L) + scroll_x;
	if (target <= 0.0f) return 0;

	std::vector<size_t> stops;
	stops.push_back(0);
	for (size_t pos = 0; pos < text.size(); ) {
		pos = FormTextClass::Next_Char(text, pos);
		stops.push_back(pos);
	}

	int lo = 0;
	int hi = (int)stops.size() - 1;
	while (lo < hi) {
		int const mid = (lo + hi) / 2;
		float const w = stops[(size_t)mid] == 0
			? 0.0f
			: MeasureCanvas.Measure(text.substr(0, stops[(size_t)mid]).c_str(), SHELL_FONT_BODY, size);
		if (w < target) lo = mid + 1;
		else hi = mid;
	}
	if (lo == 0) return 0;
	size_t const prev_pos = stops[(size_t)(lo - 1)];
	size_t const curr_pos = stops[(size_t)lo];
	float const w0 = prev_pos == 0 ? 0.0f : MeasureCanvas.Measure(text.substr(0, prev_pos).c_str(), SHELL_FONT_BODY, size);
	float const w1 = MeasureCanvas.Measure(text.substr(0, curr_pos).c_str(), SHELL_FONT_BODY, size);
	return (target - w0) < (w1 - target) ? prev_pos : curr_pos;
}


bool ShellFormScreenClass::Is_Double_Click(int id, int arg)
{
	DWORD const now = GetTickCount();
	float const max_dx = GetSystemMetrics(SM_CXDOUBLECLK) * 0.5f;
	float const max_dy = GetSystemMetrics(SM_CYDOUBLECLK) * 0.5f;
	bool const dbl = LastClickAt != 0
		&& LastClickId == id
		&& LastClickArg == arg
		&& (now - LastClickAt) <= GetDoubleClickTime()
		&& fabsf(MouseX - LastClickX) * LastScale <= max_dx
		&& fabsf(MouseY - LastClickY) * LastScale <= max_dy;
	if (dbl) {
		LastClickAt = 0;
	} else {
		LastClickAt = now;
		LastClickId = id;
		LastClickArg = arg;
		LastClickX = MouseX;
		LastClickY = MouseY;
	}
	return dbl;
}


void ShellFormScreenClass::Step_Focus(bool reverse)
{
	int const count = (int)Controls.size();
	if (count <= 0) {
		FocusId = -1;
		FocusArg = 0;
		return;
	}

	std::vector<FormControlSlot> slots;
	slots.reserve((size_t)count);
	for (ControlEntry const & ctrl : Controls) {
		slots.push_back({ctrl.Id, ctrl.Arg, ctrl.Enabled});
	}
	int const next = Form_Next_Focus(slots.data(), count, TabAnchorId, TabAnchorArg, TabAnchorIndex, reverse);
	if (next >= 0 && next < count) {
		TabAnchorIndex = next;
		Focus(Controls[(size_t)next].Id, Controls[(size_t)next].Arg);
	} else {
		FocusId = -1;
		FocusArg = 0;
		Dirty = true;
	}
}


bool ShellFormScreenClass::Handle_Edit_Key(FormTextClass & edit, int code, int key, bool & text_changed)
{
	text_changed = false;
	bool const shift = (key & WWKEY_SHIFT_BIT) != 0;
	// AltGr sets both Ctrl and Alt on Windows; only pure Ctrl counts as a shortcut.
	bool const ctrl = (key & WWKEY_CTRL_BIT) != 0 && (key & WWKEY_ALT_BIT) == 0;

	if (ctrl) {
		if (code == 'A') {
			edit.Select_All();
			return true;
		}
		if (code == 'C') {
			std::string clip = edit.Copy();
			if (!clip.empty()) Form_Clipboard(true, clip);
			return true;
		}
		if (code == 'X') {
			std::string clip = edit.Cut();
			if (!clip.empty()) {
				Form_Clipboard(true, clip);
				text_changed = true;
			}
			return true;
		}
		if (code == 'V') {
			std::string clip;
			if (Form_Clipboard(false, clip)) {
				text_changed = edit.Paste(clip);
			}
			return true;
		}
	}

	switch (code) {
		case VK_LEFT:
			if (ctrl) edit.Move_Word_Left(shift);
			else edit.Move_Left(shift);
			return true;
		case VK_RIGHT:
			if (ctrl) edit.Move_Word_Right(shift);
			else edit.Move_Right(shift);
			return true;
		case VK_HOME:
			edit.Move_Home(shift);
			return true;
		case VK_END:
			edit.Move_End(shift);
			return true;
		case VK_BACK:
			text_changed = edit.Backspace(ctrl);
			return true;
		case VK_DELETE:
			text_changed = edit.Delete(ctrl);
			return true;
		default:
			return false;
	}
}


void ShellFormScreenClass::Begin_Picker(int id, int arg, float ax, float ay, float aw, float ah)
{
	std::vector<ShellChoiceType> choices;
	int current = 0;
	Choices(id, arg, choices, current);
	if (PendingResult != -1 || choices.empty()) return;

	Picker.Open = true;
	Picker.TriggerId = id;
	Picker.TriggerArg = arg;
	Picker.SelectedValue = current;
	Picker.AnchorX = ax;
	Picker.AnchorY = ay;
	Picker.AnchorW = aw;
	Picker.AnchorH = ah;
	Picker.DesiredW = std::max(aw, 420.0f);
	float const width_extra = ShellRowScrollClass::WIDTH + PICKER_PAD * 2.0f;
	float const max_row_w = 1120.0f - width_extra;
	if (Picker.DesiredW < max_row_w && (MeasureCanvas.Get_Width() > 0 || MeasureCanvas.Resize(8, 8))) {
		std::vector<FormWidthHint> hints;
		hints.reserve(choices.size());
		for (ShellChoiceType const & c : choices) {
			hints.push_back({c.Label, c.Sub, c.Swatch != 0xFFFFFFFFu});
		}
		std::vector<int> const sample = Form_Sample_Widest(hints.data(), hints.size());
		float widest = Picker.DesiredW;
		for (int const idx : sample) {
			ShellChoiceType const & c = choices[(size_t)idx];
			float row_w = 56.0f + (c.Swatch != 0xFFFFFFFFu ? 42.0f : 0.0f);
			if (!c.Label.empty()) row_w += MeasureCanvas.Measure(c.Label.c_str(), SHELL_FONT_BODY, 28.0f);
			if (!c.Sub.empty()) row_w += 24.0f + MeasureCanvas.Measure(c.Sub.c_str(), SHELL_FONT_MONO, 24.0f);
			if (row_w > widest) widest = row_w;
			if (widest >= max_row_w) {
				widest = max_row_w;
				break;
			}
		}
		Picker.DesiredW = std::clamp(widest + width_extra, 420.0f, 1120.0f);
	} else {
		Picker.DesiredW = std::clamp(Picker.DesiredW + width_extra, 420.0f, 1120.0f);
	}
	Picker.Choices = std::move(choices);
	Picker.Filter.Configure_Text(128, "");
	Picker.Filter.Clear();
	Picker.FilterScrollX = 0.0f;
	Picker.Scroll = 0;
	Picker.Cursor = -1;
	Picker.Bar.Release();
	Rebuild_Picker_Filter();
	PickerLayout const lp = Compute_Picker_Layout();
	if (Picker.Cursor >= 0) {
		Picker.Scroll = std::clamp(Picker.Cursor - lp.Visible / 2, 0, lp.MaxScroll);
	}
	Reset_Blink();
	Dirty = true;
}


void ShellFormScreenClass::Close_Picker()
{
	PendingPickerOpen = false;
	if (!Picker.Open) return;
	Picker.Open = false;
	Picker.TriggerId = -1;
	Picker.TriggerArg = 0;
	Picker.Choices.clear();
	Picker.Filtered.clear();
	Picker.Cursor = -1;
	Picker.Scroll = 0;
	Picker.Filter.Clear();
	Picker.FilterScrollX = 0.0f;
	Picker.Bar.Release();
	Dirty = true;
}


void ShellFormScreenClass::Rebuild_Picker_Filter()
{
	int const prev_choice = (Picker.Cursor >= 0 && Picker.Cursor < (int)Picker.Filtered.size())
		? Picker.Filtered[(size_t)Picker.Cursor]
		: -1;
	std::string const & query = Picker.Filter.Text();

	Picker.Filtered.clear();
	Picker.Filtered.reserve(Picker.Choices.size());
	int keep_pos = -1;
	int selected_pos = -1;
	int first_enabled = -1;
	for (int i = 0; i < (int)Picker.Choices.size(); ++i) {
		ShellChoiceType const & c = Picker.Choices[(size_t)i];
		if (c.Tip.empty()) {
			if (!Form_Filter_Match(c.Label, c.Sub, query)) continue;
		} else {
			std::string extra = c.Sub;
			if (!extra.empty()) extra.push_back(' ');
			extra.append(c.Tip);
			if (!Form_Filter_Match(c.Label, extra, query)) continue;
		}
		int const pos = (int)Picker.Filtered.size();
		Picker.Filtered.push_back(i);
		if (i == prev_choice && !c.Disabled) keep_pos = pos;
		if (c.Value == Picker.SelectedValue && selected_pos < 0) selected_pos = pos;
		if (!c.Disabled && first_enabled < 0) first_enabled = pos;
	}

	if (keep_pos >= 0) Picker.Cursor = keep_pos;
	else if (selected_pos >= 0) Picker.Cursor = selected_pos;
	else if (first_enabled >= 0) Picker.Cursor = first_enabled;
	else Picker.Cursor = Picker.Filtered.empty() ? -1 : 0;

	Keep_Picker_Cursor_Visible();
}


ShellFormScreenClass::PickerLayout ShellFormScreenClass::Compute_Picker_Layout() const
{
	PickerLayout out;
	float const vw = (Box_Width() > 0.0f && Box_Height() > 0.0f) ? Box_Width() : (float)SHELL_DESIGN_WIDTH;
	float const vh = (Box_Width() > 0.0f && Box_Height() > 0.0f) ? Box_Height() : (float)SHELL_DESIGN_HEIGHT;
	float const gap = 4.0f;
	float const chrome = PICKER_PAD * 2.0f + PICKER_FILTER_H + PICKER_GAP;

	out.W = std::min(std::max(Picker.AnchorW, Picker.DesiredW), std::max(160.0f, vw - PICKER_MARGIN * 2.0f));
	out.X = std::clamp(Picker.AnchorX, PICKER_MARGIN, std::max(PICKER_MARGIN, vw - PICKER_MARGIN - out.W));
	out.RowH = PICKER_ROW_H;

	int const count = std::max(1, (int)Picker.Filtered.size());
	int const wanted = std::min(count, PICKER_MAX_ROWS);
	float const wanted_h = chrome + wanted * out.RowH;
	float const below = std::max(0.0f, (vh - PICKER_MARGIN) - (Picker.AnchorY + Picker.AnchorH + gap));
	float const above = std::max(0.0f, (Picker.AnchorY - gap) - PICKER_MARGIN);
	bool const upward = (wanted_h > below) && (above > below);
	float const avail = upward ? above : below;

	int const fit = std::max(1, (int)std::floor((avail - chrome) / out.RowH));
	out.Visible = std::min(wanted, fit);
	out.H = std::min(chrome + out.Visible * out.RowH, std::max(chrome + out.RowH, vh - PICKER_MARGIN * 2.0f));
	if (upward) {
		out.Y = std::clamp(Picker.AnchorY - gap - out.H, PICKER_MARGIN, std::max(PICKER_MARGIN, vh - PICKER_MARGIN - out.H));
	} else {
		out.Y = std::clamp(Picker.AnchorY + Picker.AnchorH + gap, PICKER_MARGIN, std::max(PICKER_MARGIN, vh - PICKER_MARGIN - out.H));
	}

	out.FilterX = out.X + PICKER_PAD;
	out.FilterY = out.Y + PICKER_PAD;
	out.FilterW = out.W - PICKER_PAD * 2.0f;
	out.FilterH = PICKER_FILTER_H;
	out.RowsY = out.FilterY + out.FilterH + PICKER_GAP;
	out.MaxScroll = std::max(0, (int)Picker.Filtered.size() - out.Visible);
	out.HasBar = (out.MaxScroll > 0);
	out.RowW = out.W - PICKER_PAD * 2.0f - (out.HasBar ? ShellRowScrollClass::WIDTH : 0.0f);
	return out;
}


void ShellFormScreenClass::Keep_Picker_Cursor_Visible()
{
	PickerLayout const lp = Compute_Picker_Layout();
	int const count = (int)Picker.Filtered.size();
	Picker.Scroll = std::clamp(Picker.Scroll, 0, lp.MaxScroll);
	if (Picker.Cursor >= 0 && Picker.Cursor < count) {
		if (Picker.Cursor < Picker.Scroll) Picker.Scroll = Picker.Cursor;
		else if (Picker.Cursor >= Picker.Scroll + lp.Visible) Picker.Scroll = Picker.Cursor - lp.Visible + 1;
	}
	Picker.Scroll = std::clamp(Picker.Scroll, 0, lp.MaxScroll);
}


void ShellFormScreenClass::Move_Picker_Cursor(int delta, bool page)
{
	int const count = (int)Picker.Filtered.size();
	if (count <= 0) return;
	PickerLayout const lp = Compute_Picker_Layout();
	int const step = page ? (delta < 0 ? -std::max(1, lp.Visible - 1) : std::max(1, lp.Visible - 1)) : delta;

	int pos = Picker.Cursor;
	if (pos < 0) {
		pos = step > 0 ? 0 : count - 1;
	} else {
		pos = std::clamp(pos + step, 0, count - 1);
	}
	int const dir = step < 0 ? -1 : 1;
	while (pos >= 0 && pos < count && Picker.Choices[(size_t)Picker.Filtered[(size_t)pos]].Disabled) {
		pos += dir;
	}
	if (pos < 0 || pos >= count) {
		pos = std::clamp(pos - dir, 0, count - 1);
		while (pos >= 0 && pos < count && Picker.Choices[(size_t)Picker.Filtered[(size_t)pos]].Disabled) {
			pos -= dir;
		}
	}
	if (pos >= 0 && pos < count) {
		Picker.Cursor = pos;
		Keep_Picker_Cursor_Visible();
		Dirty = true;
	}
}


void ShellFormScreenClass::Draw_Picker(ShellCanvasClass & canvas)
{
	Clear_Tips();
	PickerLayout const lp = Compute_Picker_Layout();
	Picker.Scroll = std::clamp(Picker.Scroll, 0, lp.MaxScroll);

	// Full-frame dismiss layer blocks everything beneath the popup.
	Hit(-4000.0f, -4000.0f, 12000.0f, 10000.0f, FORM_HIT_PICKER_DISMISS, 0, SHELL_HIT_BACK);
	Shell_Popup_Ground(canvas, lp.X, lp.Y, lp.W, lp.H);
	Hit(lp.X, lp.Y, lp.W, lp.H, FORM_HIT_PICKER_PANEL, 0, SHELL_HIT_PLAIN);

	bool const filter_hover = Is_Hover(FORM_HIT_PICKER_FILTER, 0);
	Draw_Active_Edit(canvas, Picker.Filter, Picker.FilterScrollX, lp.FilterX, lp.FilterY, lp.FilterW, lp.FilterH, "Type to filter...", filter_hover);
	Hit(lp.FilterX, lp.FilterY, lp.FilterW, lp.FilterH, FORM_HIT_PICKER_FILTER, 0, SHELL_HIT_PLAIN);

	float const rx = lp.X + PICKER_PAD;
	if (Picker.Filtered.empty()) {
		canvas.Text(rx + 14.0f, Field_Text_Y(lp.RowsY, lp.RowH, 24.0f), "No matches", SHELL_FONT_BODY, 24.0f, SHELL_MUTED);
		return;
	}

	for (int row = 0; row < lp.Visible; ++row) {
		int const fidx = Picker.Scroll + row;
		if (fidx < 0 || fidx >= (int)Picker.Filtered.size()) break;
		ShellChoiceType const & choice = Picker.Choices[(size_t)Picker.Filtered[(size_t)fidx]];
		float const ry = lp.RowsY + row * lp.RowH;
		bool const cursor = (fidx == Picker.Cursor);
		bool const selected = (choice.Value == Picker.SelectedValue);
		bool const hover = !choice.Disabled && Is_Hover(FORM_HIT_PICKER_ROW, fidx);

		if (cursor || selected) {
			Shell_Quiet_Ground(canvas, rx, ry, lp.RowW, lp.RowH - 2.0f, true);
			Shell_Key_Bar(canvas, rx, ry, lp.RowH - 2.0f);
		} else if (hover) {
			Shell_Quiet_Ground(canvas, rx, ry, lp.RowW, lp.RowH - 2.0f, false);
		}

		float tx = rx + 16.0f;
		if (choice.Swatch != 0xFFFFFFFFu) {
			float const sw = std::min(28.0f, lp.RowH - 16.0f);
			canvas.Fill(tx, ry + (lp.RowH - 2.0f - sw) * 0.5f, sw, sw, choice.Swatch, choice.Disabled ? 80 : 255);
			tx += sw + 14.0f;
		}

		float right_edge = rx + lp.RowW - 14.0f;
		if (!choice.Sub.empty()) {
			float const max_sub = lp.RowW * 0.42f;
			std::string const sub = Fit(canvas, choice.Sub.c_str(), SHELL_FONT_MONO, 24.0f, max_sub);
			float const sub_w = canvas.Text(right_edge, Field_Text_Y(ry, lp.RowH - 2.0f, 24.0f), sub.c_str(), SHELL_FONT_MONO, 24.0f,
				choice.Disabled ? SHELL_RULE2 : SHELL_MUTED, SHELL_ALIGN_RIGHT);
			right_edge -= sub_w + 18.0f;
		}

		unsigned const ink = choice.Disabled ? SHELL_MUTED : (cursor || selected || hover ? SHELL_WHITE : SHELL_SOFT);
		std::string const label = Fit(canvas, choice.Label.c_str(), SHELL_FONT_BODY, 28.0f, std::max(24.0f, right_edge - tx));
		canvas.Text(tx, Field_Text_Y(ry, lp.RowH - 2.0f, 28.0f), label.c_str(), SHELL_FONT_BODY, 28.0f, ink);

		if (!choice.Tip.empty()) {
			Tip(rx, ry, lp.RowW, lp.RowH, choice.Tip.c_str());
		}
		if (!choice.Disabled) {
			Hit(rx, ry, lp.RowW, lp.RowH, FORM_HIT_PICKER_ROW, fidx, SHELL_HIT_PLAIN);
		}
	}

	if (lp.HasBar) {
		float const bar_right = lp.X + lp.W - PICKER_PAD;
		float const bar_h = lp.Visible * lp.RowH;
		if (Picker.Bar.Draw(canvas, bar_right, lp.RowsY, bar_h, (int)Picker.Filtered.size(), lp.Visible, Picker.Scroll, Is_Hover(FORM_HIT_PICKER_SCROLL, 0))) {
			Hit(bar_right - ShellRowScrollClass::WIDTH, lp.RowsY, ShellRowScrollClass::WIDTH, bar_h, FORM_HIT_PICKER_SCROLL, 0, SHELL_HIT_DRAG);
		}
	}
}


bool ShellFormScreenClass::Prepare_Click(int button, int & result)
{
	if (button != VK_LBUTTON || Picker.Open || !Editing) return true;
	ShellHitType const * hit = Hit_At(MouseX, MouseY);
	if (hit != nullptr && hit->Id == EditId && hit->Arg == EditArg) {
		return true;
	}
	bool const was_empty = (hit == nullptr);
	bool const changed = Leave_Field();
	if (PendingResult != -1) {
		result = PendingResult;
		return false;
	}
	if (changed || ControlsStale) {
		Sync_Layout();
	}
	if (was_empty) {
		FocusId = -1;
		FocusArg = 0;
		Dirty = true;
		return false;
	}
	return true;
}


void ShellFormScreenClass::Sync_After_Input(void)
{
	if (PendingResult != -1) return;
	if (ControlsStale || PendingPickerOpen) {
		Sync_Layout();
	}
}


int ShellFormScreenClass::Click(int id, int arg, int direction)
{
	if (Picker.Open) {
		if (id == FORM_HIT_PICKER_PANEL) return -1;
		if (id == FORM_HIT_PICKER_FILTER) {
			if (direction > 0) {
				PickerLayout const lp = Compute_Picker_Layout();
				size_t const pos = Hit_Caret(Picker.Filter, Picker.FilterScrollX, lp.FilterX, lp.FilterH, MouseX);
				bool const shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
				if (Is_Double_Click(id, arg)) Picker.Filter.Select_Word_At(pos);
				else Picker.Filter.Set_Caret(pos, shift);
				Reset_Blink();
				Dirty = true;
			}
			return -1;
		}
		if (id == FORM_HIT_PICKER_ROW) {
			if (direction > 0 && arg >= 0 && arg < (int)Picker.Filtered.size()) {
				ShellChoiceType const choice = Picker.Choices[(size_t)Picker.Filtered[(size_t)arg]];
				if (!choice.Disabled) {
					int const tid = Picker.TriggerId;
					int const targ = Picker.TriggerArg;
					Close_Picker();
					Shell_Play_Sound(SHELL_SFX_SELECT);
					Picked(tid, targ, choice.Value);
					return PendingResult;
				}
			}
			return -1;
		}
		Close_Picker();
		Shell_Play_Sound(SHELL_SFX_BACK);
		return -1;
	}

	if (id == FORM_HIT_LIST_BG) {
		if (direction > 0 && arg >= 0 && arg < (int)Lists.size()) {
			int const list_id = Lists[(size_t)arg].Id;
			Leave_Field();
			if (PendingResult != -1) return PendingResult;
			Focus(list_id, 0);
		}
		return PendingResult;
	}

	if (ControlEntry const * found = Find_Control(id, arg)) {
		ControlEntry const ctrl = *found;
		if (!ctrl.Enabled) return -1;

		if (ctrl.Kind == CTRL_TEXT || ctrl.Kind == CTRL_NUMBER || ctrl.Kind == CTRL_FILTER) {
			if (direction <= 0) return -1;
			bool const already = Editing && EditKind == ctrl.Kind && EditId == ctrl.Id && EditArg == ctrl.Arg;
			bool const dbl = Is_Double_Click(id, arg);
			if (!already) {
				Leave_Field();
				if (PendingResult != -1) return PendingResult;
				FocusId = ctrl.Id;
				FocusArg = ctrl.Arg;
				TabAnchorId = ctrl.Id;
				TabAnchorArg = ctrl.Arg;
				TabAnchorIndex = Find_Control_Index(ctrl.Id, ctrl.Arg);
				++FocusGen;
				Start_Edit(ctrl, false);
			}
			size_t const pos = Hit_Caret(Edit, EditScrollX, ctrl.X, ctrl.H, MouseX);
			bool const shift = already && (GetKeyState(VK_SHIFT) & 0x8000) != 0;
			if (dbl) Edit.Select_Word_At(pos);
			else Edit.Set_Caret(pos, shift);
			Reset_Blink();
			Dirty = true;
			return PendingResult;
		}

		if (ctrl.Kind == CTRL_PICK) {
			if (direction <= 0) return -1;
			Leave_Field();
			if (PendingResult != -1) return PendingResult;
			Focus(ctrl.Id, ctrl.Arg);
			Begin_Picker(ctrl.Id, ctrl.Arg, ctrl.X, ctrl.Y, ctrl.W, ctrl.H);
			return PendingResult;
		}

		if (ctrl.Kind == CTRL_CHECK) {
			if (direction <= 0) return -1;
			Leave_Field();
			if (PendingResult != -1) return PendingResult;
			Focus(ctrl.Id, ctrl.Arg);
			Checked(ctrl.Id, ctrl.Arg, !ctrl.CheckedOn);
			return PendingResult;
		}

		if (ctrl.Kind == CTRL_BUTTON) {
			if (direction <= 0) return -1;
			Leave_Field();
			if (PendingResult != -1) return PendingResult;
			Focus(ctrl.Id, ctrl.Arg);
			Pressed(ctrl.Id, ctrl.Arg);
			return PendingResult;
		}
	}

	if (ListEntry * le = Find_List(id)) {
		if (direction > 0) {
			bool const dbl = Is_Double_Click(id, arg);
			ShellListState * state = le->State;
			int const list_id = le->Id;
			int pos = -1;
			for (int i = 0; i < (int)le->Rows.size(); ++i) {
				if (le->Rows[(size_t)i] == arg) {
					pos = i;
					break;
				}
			}
			Leave_Field();
			if (PendingResult != -1) return PendingResult;
			Focus(list_id, 0);
			if (state != nullptr && pos >= 0) {
				state->Current = arg;
				if (pos < state->Scroll) state->Scroll = pos;
				else if (pos >= state->Scroll + state->Visible) state->Scroll = pos - state->Visible + 1;
				state->Scroll = std::clamp(state->Scroll, 0, std::max(0, state->Total - state->Visible));
				Dirty = true;
				Row_Chosen(list_id, arg, dbl);
			}
			return PendingResult;
		}
		int const res = Form_Click(id, arg, direction);
		return res != -1 ? res : PendingResult;
	}

	if (direction > 0) {
		Leave_Field();
		if (PendingResult != -1) return PendingResult;
	}
	if (id == -1) {
		FocusId = -1;
		FocusArg = 0;
		Dirty = true;
		return PendingResult;
	}
	int const res = Form_Click(id, arg, direction);
	return res != -1 ? res : PendingResult;
}


int ShellFormScreenClass::Key(int code, int key)
{
	if (Picker.Open) {
		if (code == VK_ESCAPE) {
			Close_Picker();
			return -1;
		}
		if (code == VK_TAB) {
			Close_Picker();
			if (ControlsStale || Controls.empty()) Sync_Layout();
			Step_Focus((key & WWKEY_SHIFT_BIT) != 0);
			return PendingResult;
		}
		if (code == VK_RETURN) {
			if (Picker.Cursor >= 0 && Picker.Cursor < (int)Picker.Filtered.size()) {
				ShellChoiceType const choice = Picker.Choices[(size_t)Picker.Filtered[(size_t)Picker.Cursor]];
				if (!choice.Disabled) {
					int const tid = Picker.TriggerId;
					int const targ = Picker.TriggerArg;
					Close_Picker();
					Shell_Play_Sound(SHELL_SFX_SELECT);
					Picked(tid, targ, choice.Value);
					return PendingResult;
				}
			}
			return -1;
		}
		if (code == VK_UP) {Move_Picker_Cursor(-1, false); return -1;}
		if (code == VK_DOWN) {Move_Picker_Cursor(1, false); return -1;}
		if (code == VK_PRIOR) {Move_Picker_Cursor(-1, true); return -1;}
		if (code == VK_NEXT) {Move_Picker_Cursor(1, true); return -1;}

		bool changed = false;
		if (Handle_Edit_Key(Picker.Filter, code, key, changed)) {
			if (changed) Rebuild_Picker_Filter();
			Reset_Blink();
			Dirty = true;
		}
		return -1;
	}

	if (Editing) {
		if (code == VK_ESCAPE) {
			if (EditKind == CTRL_FILTER && EditFilterList != nullptr) {
				if (EditFilterList->Filter != EditOrigin) {
					EditFilterList->Filter = EditOrigin;
					EditFilterList->Scroll = 0;
					ControlsStale = true;
				}
			}
			Editing = false;
			EditId = -1;
			EditArg = 0;
			EditScrollX = 0.0f;
			EditFilterList = nullptr;
			FocusId = -1;
			FocusArg = 0;
			Dirty = true;
			return -1;
		}
		if (code == VK_RETURN) {
			Leave_Field();
			return PendingResult;
		}
		if (code == VK_TAB && (key & WWKEY_CTRL_BIT) == 0) {
			bool const reverse = (key & WWKEY_SHIFT_BIT) != 0;
			int const cur_idx = Find_Control_Index(EditId, EditArg);
			if (cur_idx >= 0) TabAnchorIndex = cur_idx;
			TabAnchorId = EditId;
			TabAnchorArg = EditArg;
			unsigned const gen = FocusGen;
			bool const left_changed = Leave_Field();
			if (PendingResult != -1) return PendingResult;
			if (FocusGen == gen) {
				if (left_changed || ControlsStale || Controls.empty()) {
					Sync_Layout();
				}
				Step_Focus(reverse);
			}
			return PendingResult;
		}

		bool changed = false;
		if (Handle_Edit_Key(Edit, code, key, changed)) {
			if (changed) Sync_Filter();
			Reset_Blink();
			Dirty = true;
			return -1;
		}

		// Printable keys (and AltGr) arrive via Char(); swallow their keydown so they never fire page hotkeys.
		bool const pure_ctrl = (key & WWKEY_CTRL_BIT) != 0 && (key & WWKEY_ALT_BIT) == 0;
		bool const pure_alt = (key & WWKEY_ALT_BIT) != 0 && (key & WWKEY_CTRL_BIT) == 0;
		if ((!pure_ctrl && !pure_alt && Is_Text_Input_Key(code)) || code == VK_UP || code == VK_DOWN) {
			return -1;
		}
		int const res = Form_Key(code, key);
		return res != -1 ? res : PendingResult;
	}

	if (code == VK_TAB && (key & WWKEY_CTRL_BIT) == 0) {
		if (ControlsStale || Controls.empty()) Sync_Layout();
		Step_Focus((key & WWKEY_SHIFT_BIT) != 0);
		return PendingResult;
	}

	if (ControlEntry const * found = Find_Control(FocusId, FocusArg)) {
		ControlEntry const ctrl = *found;
		if (ctrl.Enabled) {
			if (ctrl.Kind == CTRL_BUTTON && (code == VK_SPACE || code == VK_RETURN)) {
				Shell_Play_Sound(SHELL_SFX_SELECT);
				Pressed(ctrl.Id, ctrl.Arg);
				return PendingResult;
			}
			if (ctrl.Kind == CTRL_CHECK && code == VK_SPACE) {
				Shell_Play_Sound(SHELL_SFX_TOGGLE, !ctrl.CheckedOn ? 1050 : 940);
				Checked(ctrl.Id, ctrl.Arg, !ctrl.CheckedOn);
				return PendingResult;
			}
			if (ctrl.Kind == CTRL_PICK && (code == VK_RETURN || code == VK_SPACE)) {
				Begin_Picker(ctrl.Id, ctrl.Arg, ctrl.X, ctrl.Y, ctrl.W, ctrl.H);
				if (Picker.Open) Shell_Play_Sound(SHELL_SFX_TOGGLE, 1050);
				return PendingResult;
			}
			if (ctrl.Kind == CTRL_LIST && ctrl.ListIndex >= 0 && ctrl.ListIndex < (int)Lists.size()) {
				ListEntry const & le = Lists[(size_t)ctrl.ListIndex];
				ShellListState * state = le.State;
				int const count = (int)le.Rows.size();
				if (state != nullptr && count > 0) {
					int pos = -1;
					for (int i = 0; i < count; ++i) {
						if (le.Rows[(size_t)i] == state->Current) {
							pos = i;
							break;
						}
					}
					if (code == VK_RETURN && pos >= 0) {
						int const idx = le.Rows[(size_t)pos];
						Row_Chosen(ctrl.Id, idx, true);
						return PendingResult;
					}
					int next = pos;
					int const page = std::max(1, state->Visible - 1);
					if (code == VK_DOWN) next = pos < 0 ? 0 : std::min(count - 1, pos + 1);
					else if (code == VK_UP) next = pos < 0 ? count - 1 : std::max(0, pos - 1);
					else if (code == VK_NEXT) next = pos < 0 ? 0 : std::min(count - 1, pos + page);
					else if (code == VK_PRIOR) next = pos < 0 ? 0 : std::max(0, pos - page);
					else if (code == VK_HOME) next = 0;
					else if (code == VK_END) next = count - 1;
					if (next != pos && next >= 0 && next < count) {
						int const idx = le.Rows[(size_t)next];
						state->Current = idx;
						if (next < state->Scroll) state->Scroll = next;
						else if (next >= state->Scroll + state->Visible) state->Scroll = next - state->Visible + 1;
						state->Scroll = std::clamp(state->Scroll, 0, std::max(0, count - state->Visible));
						Dirty = true;
						Row_Chosen(ctrl.Id, idx, false);
						return PendingResult;
					}
					if (code == VK_UP || code == VK_DOWN || code == VK_PRIOR || code == VK_NEXT || code == VK_HOME || code == VK_END) {
						return -1;
					}
				}
			}
		}
	}

	int const res = Form_Key(code, key);
	return res != -1 ? res : PendingResult;
}


void ShellFormScreenClass::Char(wchar_t ch)
{
	if (Picker.Open) {
		if (Picker.Filter.Push_Utf16(static_cast<char16_t>(ch))) {
			Rebuild_Picker_Filter();
			Reset_Blink();
			Dirty = true;
		}
		return;
	}
	if (Editing) {
		if (Edit.Push_Utf16(static_cast<char16_t>(ch))) {
			Sync_Filter();
			Reset_Blink();
			Dirty = true;
		}
	}
}


void ShellFormScreenClass::Drag(int id, int arg, float fraction)
{
	if (id == FORM_HIT_PICKER_SCROLL && Picker.Open) {
		PickerLayout const lp = Compute_Picker_Layout();
		Picker.Scroll = std::clamp(Picker.Bar.Drag(fraction), 0, lp.MaxScroll);
		Dirty = true;
		return;
	}
	if (id == FORM_HIT_LIST_SCROLL && arg >= 0 && arg < (int)Lists.size()) {
		ShellListState * state = Lists[(size_t)arg].State;
		if (state != nullptr) {
			state->Scroll = std::clamp(state->Bar.Drag(fraction), 0, std::max(0, state->Total - state->Visible));
			Dirty = true;
		}
	}
}


void ShellFormScreenClass::Release(int id, int arg)
{
	if (id == FORM_HIT_PICKER_SCROLL) {
		Picker.Bar.Release();
		return;
	}
	if (id == FORM_HIT_LIST_SCROLL && arg >= 0 && arg < (int)Lists.size()) {
		if (Lists[(size_t)arg].State != nullptr) {
			Lists[(size_t)arg].State->Bar.Release();
		}
	}
}


void ShellFormScreenClass::Wheel(int id, int arg, int steps)
{
	if (steps == 0) return;

	if (Picker.Open) {
		if (id == FORM_HIT_PICKER_PANEL || id == FORM_HIT_PICKER_ROW
			|| id == FORM_HIT_PICKER_SCROLL || id == FORM_HIT_PICKER_FILTER) {
			PickerLayout const lp = Compute_Picker_Layout();
			if (lp.MaxScroll > 0) {
				Picker.Scroll = std::clamp(Picker.Scroll - steps * 3, 0, lp.MaxScroll);
				Dirty = true;
			}
		}
		return;
	}

	ShellListState * state = nullptr;
	if (id == FORM_HIT_LIST_BG || id == FORM_HIT_LIST_SCROLL) {
		if (arg >= 0 && arg < (int)Lists.size()) state = Lists[(size_t)arg].State;
	} else if (ListEntry * le = Find_List(id)) {
		state = le->State;
	}
	if (state != nullptr) {
		int const max_scroll = std::max(0, state->Total - state->Visible);
		state->Scroll = std::clamp(state->Scroll - steps * 3, 0, max_scroll);
		Dirty = true;
	}
}


bool ShellFormScreenClass::Tick(DWORD now)
{
	if (!Text_Active()) return false;
	if (now - CaretBlinkAt >= 500) {
		CaretBlinkAt = now;
		CaretVisible = !CaretVisible;
		return true;
	}
	return false;
}


int ShellFormScreenClass::Poll(void)
{
	return PendingResult;
}


bool ShellFormScreenClass::Text_Active(void) const
{
	return Picker.Open || Editing;
}
