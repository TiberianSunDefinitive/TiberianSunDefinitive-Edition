// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "formtext.h"
#include "shellscreen.h"
#include "shellscroll.h"

#include <functional>
#include <string>
#include <vector>

struct ShellChoiceType
{
	int Value = 0;
	std::string Label, Sub;				// Sub: a second, quieter text at the right.
	bool Disabled = false;
	unsigned Swatch = 0xFFFFFFFFu;
	std::string Tip;					// Optional help text: searched alongside Label/Sub and shown as a hover tip.
};

struct ShellListState
{
	int Current = -1;
	int Scroll = 0;
	std::string Filter;

	private:
		friend class ShellFormScreenClass;
		ShellRowScrollClass Bar;
		int Visible = 1;
		int Total = 0;
};


// Base class for form pages with text/number/filter fields, searchable pickers, checkboxes,
// buttons and virtualised lists. Pages declare controls in Render() between Form_Begin and Form_End.
class ShellFormScreenClass : public ShellScreenClass
{
	protected:
		// Between these two in Render(). End draws what lies on top: the open picker.
		void Form_Begin(ShellCanvasClass & canvas);
		void Form_End(ShellCanvasClass & canvas);

		// Fields. 'value' is what the page's data say now; while the player types, the field shows the typed text instead.
		void Text_Field(int id, int arg, float x, float y, float w, float h, std::string const & value, int max_bytes, char const * forbidden = ",;", bool enabled = true);
		void Number_Field(int id, int arg, float x, float y, float w, float h, int value, int min, int max, bool enabled = true);
		void Pick_Field(int id, int arg, float x, float y, float w, float h, std::string const & shown, bool missing = false, bool enabled = true);	// 'missing': the thing named does not exist.
		void Check_Field(int id, int arg, float x, float y, float w, float h, char const * label, bool on, bool enabled = true);
		void Form_Button(int id, int arg, float x, float y, float w, float h, char const * label, bool enabled = true);
		void Filter_Field(int id, float x, float y, float w, float h, ShellListState & list, char const * empty_text);	// Filters while typing.

		// A list of any length; only the rows in sight are painted. 'rows' are the entries in sight of the filter, as indexes into the page's data.
		void List(int id, float x, float y, float w, float h, float row_h, ShellListState & list, std::vector<int> const & rows,
			std::function<void(ShellCanvasClass & canvas, int index, float x, float y, float w, float h, bool current)> const & paint);

		// Results.
		virtual void Text_Entered(int id, int arg, std::string const & text) {}	// Enter, Tab, or the focus going elsewhere; only when it changed.
		virtual void Number_Entered(int id, int arg, int value) {}
		virtual void Choices(int id, int arg, std::vector<ShellChoiceType> & choices, int & current) {}	// Asked when a picker opens.
		virtual void Picked(int id, int arg, int value) {}
		virtual void Checked(int id, int arg, bool on) {}
		virtual void Pressed(int id, int arg) {}
		virtual void Row_Chosen(int id, int index, bool twice) {}				// 'twice': double click or Enter.
		virtual int Form_Key(int code, int key) {return -1;}					// What no control wanted; like Key().
		virtual int Form_Click(int id, int arg, int direction) {return -1;}	// Hits the page made itself.

		void Focus(int id, int arg = 0);
		bool Has_Focus(int id, int arg = 0) const;
		bool Leave_Field();														// Accepts what is being typed; a page calls it before closing or switching.
		void Open_Picker(int id, int arg = 0);									// Opens this picker after the next Render lays out its anchor.
		void Reset_Controls();													// Drops cached control snapshots after data changes (e.g. switching items).
		bool Focus_First_Text(int min_id);										// Focuses the first enabled text field with Id >= min_id, all selected.
		void Form_Close(int result = 0);										// Ends the page cleanly from a void result callback.

		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Char(wchar_t ch) override;
		virtual bool Prepare_Click(int button, int & result) override;
		virtual void Sync_After_Input(void) override;
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Release(int id, int arg) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual bool Tick(DWORD now) override;
		virtual int Poll(void) override;
		virtual bool Text_Active(void) const override;

	private:
		enum ControlKind {
			CTRL_TEXT,
			CTRL_NUMBER,
			CTRL_PICK,
			CTRL_CHECK,
			CTRL_BUTTON,
			CTRL_FILTER,
			CTRL_LIST
		};

		struct ControlEntry {
			ControlKind Kind = CTRL_BUTTON;
			int Id = -1;
			int Arg = 0;
			float X = 0.0f;
			float Y = 0.0f;
			float W = 0.0f;
			float H = 0.0f;
			bool Enabled = true;
			bool CheckedOn = false;
			int MaxBytes = 128;
			int MinInt = 0;
			int MaxInt = 0;
			int ValueInt = 0;
			std::string ValueText;
			std::string Forbidden;
			ShellListState * ListPtr = nullptr;
			int ListIndex = -1;
		};

		struct ListEntry {
			int Id = -1;
			ShellListState * State = nullptr;
			std::vector<int> Rows;
		};

		struct PickerLayout {
			float X = 0.0f, Y = 0.0f, W = 0.0f, H = 0.0f;
			float FilterX = 0.0f, FilterY = 0.0f, FilterW = 0.0f, FilterH = 0.0f;
			float RowsY = 0.0f, RowH = 48.0f, RowW = 0.0f;
			int Visible = 1;
			int MaxScroll = 0;
			bool HasBar = false;
		};

		struct PickerState {
			bool Open = false;
			int TriggerId = -1;
			int TriggerArg = 0;
			int SelectedValue = 0;
			float AnchorX = 0.0f, AnchorY = 0.0f, AnchorW = 0.0f, AnchorH = 0.0f;
			float DesiredW = 420.0f;
			std::vector<ShellChoiceType> Choices;
			std::vector<int> Filtered;
			int Cursor = -1;
			int Scroll = 0;
			FormTextClass Filter;
			float FilterScrollX = 0.0f;
			ShellRowScrollClass Bar;
		};

		ControlEntry const * Find_Control(int id, int arg) const;
		int Find_Control_Index(int id, int arg) const;
		ListEntry * Find_List(int id);
		void Start_Edit(ControlEntry const & ctrl, bool select_all);
		void Sync_Filter();
		void Reset_Blink();
		void Restore_Clip(ShellCanvasClass & canvas) const;
		void Draw_Active_Edit(ShellCanvasClass & canvas, FormTextClass const & edit, float & scroll_x,
			float x, float y, float w, float h, char const * placeholder, bool hover);
		size_t Hit_Caret(FormTextClass const & edit, float scroll_x, float field_x, float field_h, float click_x);
		bool Handle_Edit_Key(FormTextClass & edit, int code, int key, bool & text_changed);
		void Step_Focus(bool reverse);
		bool Is_Double_Click(int id, int arg);

		void Begin_Picker(int id, int arg, float ax, float ay, float aw, float ah);
		void Close_Picker();
		void Rebuild_Picker_Filter();
		PickerLayout Compute_Picker_Layout() const;
		void Draw_Picker(ShellCanvasClass & canvas);
		void Move_Picker_Cursor(int delta, bool page);
		void Keep_Picker_Cursor_Visible();

		ShellCanvasClass * FrameCanvas = nullptr;
		ShellCanvasClass MeasureCanvas;
		float LastScale = 1.0f;
		std::vector<ControlEntry> Controls;
		std::vector<ListEntry> Lists;

		int FocusId = -1;
		int FocusArg = 0;
		int TabAnchorId = -1;
		int TabAnchorArg = 0;
		int TabAnchorIndex = -1;
		unsigned FocusGen = 0;
		int PendingResult = -1;
		bool ControlsStale = true;

		bool Editing = false;
		ControlKind EditKind = CTRL_TEXT;
		int EditId = -1;
		int EditArg = 0;
		FormTextClass Edit;
		std::string EditOrigin;
		int EditOriginInt = 0;
		float EditScrollX = 0.0f;
		ShellListState * EditFilterList = nullptr;

		bool CaretVisible = true;
		DWORD CaretBlinkAt = 0;

		DWORD LastClickAt = 0;
		int LastClickId = -1;
		int LastClickArg = 0;
		float LastClickX = 0.0f;
		float LastClickY = 0.0f;

		PickerState Picker;
		bool PendingPickerOpen = false;
		int PendingPickerId = -1;
		int PendingPickerArg = 0;
};
