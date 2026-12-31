// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "mapcheck.h"
#include "maplogic.h"
#include "mapcatalog.h"
#include "mapsession.h"
#include "shellform.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class LogicPageClass;

struct LogicArea {float X = 0, Y = 0, W = 0, H = 0;};

// Converts raw bytes from a map file for display: keeps valid UTF-8, decodes anything else as Windows-1252.
// Use only for display; never write the converted spelling back unless the player edited the field.
std::string Shown_Name(std::string const & bytes);

// One tab of the scripting page. The page draws the list at the left and the foot; the tab draws the item in force, right of the list.
// Controls of a tab count from 100 (below 100 belongs to the frame; 10000 and above are reserved for Value_Field / Lines / Used_By).
// By convention, control 100 is the tab's Name Text_Field (New focuses it, or the first enabled Text_Field >= 100). 'id' is always the item in force.
class LogicTabClass
{
	public:
		virtual ~LogicTabClass(void) {}

		virtual MapLogic::Kind Kind(void) const = 0;
		virtual void Paint(LogicPageClass & page, ShellCanvasClass & canvas, std::string const & id, LogicArea const & area) = 0;

		// The line of an event, action or script a jump leads to, and the line currently chosen for a control.
		virtual void Show_Line(LogicPageClass & page, std::string const & id, MapLogic::Reference::By part, int where) {}
		virtual bool Current_Line(int control, MapLogic::Reference::By & part, int & where) const {return false;}

		// As in ShellFormScreenClass.
		virtual void Text_Entered(LogicPageClass & page, std::string const & id, int control, int arg, std::string const & text) {}
		virtual void Number_Entered(LogicPageClass & page, std::string const & id, int control, int arg, int value) {}
		virtual void Choices(LogicPageClass & page, std::string const & id, int control, int arg, std::vector<ShellChoiceType> & choices, int & current) {}
		virtual void Picked(LogicPageClass & page, std::string const & id, int control, int arg, int value) {}
		virtual void Checked(LogicPageClass & page, std::string const & id, int control, int arg, bool on) {}
		virtual void Pressed(LogicPageClass & page, std::string const & id, int control, int arg) {}
		virtual void Row_Chosen(LogicPageClass & page, std::string const & id, int control, int index, bool twice) {}

		// From LogicPageClass::Value_Field: what goes into the slot or the key. False if the field refused it.
		virtual bool Value_Entered(LogicPageClass & page, std::string const & id, int control, int arg, std::string const & raw) {return false;}
		// From Pick_On_Map, with the control and argument that asked.
		virtual void Map_Answered(LogicPageClass & page, std::string const & id, int control, int arg, MapSession::Answer const & answer) {}
		// Unhandled keys when no text field is active (e.g. Ctrl+C / Ctrl+V in a tab's Lines list). Return true if consumed.
		virtual bool Key(LogicPageClass & page, std::string const & id, int code, int key) {return false;}
};

class LogicPageClass : public ShellFormScreenClass
{
	public:
		static float constexpr FIELD = 60.0f;			// Height of a field.
		static float constexpr LABELLED = 92.0f;		// Height of a field with its label above it.
		static float constexpr LINE = 56.0f;			// Height of a row in the lists.
		static float constexpr GAP = 24.0f;

		LogicPageClass(void);

		using ShellFormScreenClass::Text_Field;
		using ShellFormScreenClass::Number_Field;
		using ShellFormScreenClass::Pick_Field;
		using ShellFormScreenClass::Check_Field;
		using ShellFormScreenClass::Form_Button;
		using ShellFormScreenClass::List;
		using ShellFormScreenClass::Focus;
		using ShellFormScreenClass::Has_Focus;
		using ShellFormScreenClass::Leave_Field;
		using ShellFormScreenClass::Open_Picker;
		using ShellFormScreenClass::Form_Close;
		using ShellScreenClass::Panel;
		using ShellScreenClass::Tip;
		using ShellScreenClass::Fit;
		using ShellScreenClass::Fit_Field;

		MapLogic::Map Map(void) const {return(MapSession::Map());}
		MapValue::Lists const & Lists(void) const {return(MapSession::Lists());}
		std::vector<MapCheck::Finding> const & Findings(void) const {return(CheckFindings);}

		// Changes the map; 'what' in the player's words: "Change house". Everything is drawn afresh; return at once after calling.
		bool Change(char const * what, std::function<void(MapLogic::Map &)> const & change, bool join = false);
		bool Change_Text(char const * what, std::function<void(MapText::Document &)> const & change);

		// Another item, on whichever tab it is; the way back is kept. Return at once after calling.
		void Go_To(MapLogic::Kind kind, std::string const & id, MapLogic::Reference::By part = MapLogic::Reference::By::TAG, int where = -1);

		void Label(ShellCanvasClass & canvas, float x, float y, float w, char const * text);		// Above a field; the field begins 32 lower.

		// A field with its label for one value, whatever kind it is: typed text or number, yes or no, or a picker. Beside it the way to the thing named and,
		// for places, the way to the map. Catalogue help is registered as a hover tip. The results come as Value_Entered. Height: LABELLED.
		void Value_Field(ShellCanvasClass & canvas, int control, int arg, float x, float y, float w, MapCatalog::Param const & param, MapLogic::Step const & step);
		void Value_Field(ShellCanvasClass & canvas, int control, int arg, float x, float y, float w, MapCatalog::Field const & field, std::string const & raw);

		// "Used by 3": opens the list of those who name the item, and leads there. Height: FIELD.
		void Used_By(ShellCanvasClass & canvas, float x, float y, float w, MapLogic::Kind kind, std::string const & id);

		// Closes the page for a map pick; when reopened, delivers Map_Answered to the tab/item/control/arg that asked. Return at once after calling.
		void Pick_On_Map(int control, int arg, MapSession::Request const & request);

		// A list of lines with its head: title, number, and Add, Up, Down, Copy and Delete at the right. The buttons come as Pressed(control, one of these);
		// rows come as Row_Chosen(control, index, twice).
		enum LineButton {LINE_ADD, LINE_UP, LINE_DOWN, LINE_COPY, LINE_DELETE};
		void Lines(ShellCanvasClass & canvas, int control, float x, float y, float w, float h, char const * title, ShellListState & list, int count, int most,
			std::function<std::string(int)> const & text, std::function<bool(int)> const & faulty = {});

		void Deliver_Map_Answer(void);

		int Shot_Line_Button(int control, LineButton kind) const;		// Test only: the button above a list of lines, for Shot_Click.
		int Shot_Value_Button(int control, int arg, int part) const;	// Test only: 0 main, 1 second, 2 jump, 3 map, 4 show.
		int Shot_Current_Line(int control) const;						// Test only: chosen row in the tab's list, or -1.
		int Shot_Active_Tab(void) const;								// Test only: active tab index (0..7).
		std::string Shot_Current_Id(void) const;						// Test only: currently selected item ID.

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual bool Modal_Backdrop_Rect(int & x, int & y, int & w, int & h) const override;
		virtual void Text_Entered(int id, int arg, std::string const & text) override;
		virtual void Number_Entered(int id, int arg, int value) override;
		virtual void Choices(int id, int arg, std::vector<ShellChoiceType> & choices, int & current) override;
		virtual void Picked(int id, int arg, int value) override;
		virtual void Checked(int id, int arg, bool on) override;
		virtual void Pressed(int id, int arg) override;
		virtual void Row_Chosen(int id, int index, bool twice) override;
		virtual int Form_Key(int code, int key) override;
		virtual int Form_Click(int id, int arg, int direction) override;

	private:
		struct ValueBinding {
			int MainId = -1;
			int SecondId = -1;					// Packed fields (building+property, anim+loops).
			int JumpId = -1;					// "->" jump to referenced logic item.
			int MapId = -1;						// "Map" pick on battlefield.
			int ShowId = -1;					// "Show" look at waypoint/cell on battlefield.
			int TabControl = -1;
			int TabArg = 0;
			bool IsParam = false;
			MapCatalog::Param Param{};
			MapCatalog::Field Field{};
			MapLogic::Step Step;
			std::string Raw;
			MapLogic::Kind JumpKind = MapLogic::Kind::TRIGGER;
			std::string JumpTarget;
			MapLogic::Place ShowPlace;
			bool CanJump = false;
			bool CanShow = false;
			bool Newable = false;
			MapLogic::Kind NewKind = MapLogic::Kind::TRIGGER;
			bool NewAsNumber = false;
			int PackedLow = 0;
			int PackedHigh = 0;
		};

		struct LineButtonBinding {
			int ButtonId = -1;
			int TabControl = -1;
			LineButton Kind = LINE_ADD;
		};

		struct UsedByBinding {
			int PickerId = -1;
			MapLogic::Kind Kind = MapLogic::Kind::TRIGGER;
			std::string Id;
		};

		void Value_Field_Impl(ShellCanvasClass & canvas, ValueBinding & bind, float x, float y, float w,
			char const * label, char const * help, MapCatalog::Value kind, std::string const & raw);
		ValueBinding const * Find_Value(int internal_id) const;
		LineButtonBinding const * Find_Line_Button(int internal_id) const;
		UsedByBinding const * Find_Used_By(int internal_id) const;

		bool Apply_With_New(bool made, std::function<bool()> const & apply);
		bool Fresh_Value(ValueBinding const & vb, std::string & raw_out, MapLogic::Step * step_out = nullptr) const;
		void Refresh_Findings(void);
		void Changed(void);
		void Refresh_Rows(MapLogic::Map const & map);
		void Select_Row_Id(std::string const & id, bool clear_filter_if_hidden);
		void Switch_Tab(int tab_index);
		void Go_Back(void);
		void Do_New(void);
		void Do_Copy(void);
		void Do_Delete(void);
		void Do_Move(int delta);
		void Do_Undo(void);
		void Do_Redo(void);
		void Look_At_And_Close(MapLogic::Place at);
		std::string Current_Id(void) const;
		bool Has_Serious_Finding(MapLogic::Kind kind, std::string const & id) const;

		std::unique_ptr<LogicTabClass> Tabs[8];
		std::vector<MapLogic::Row> CachedRows;
		std::vector<int> VisibleRows;
		std::vector<MapCheck::Finding> CheckFindings;
		unsigned DataGen = 0;

		// Cached references for Used_By so hover/typing does not rescan References every frame.
		unsigned RefCacheGen = ~0u;
		MapLogic::Kind RefCacheKind = MapLogic::Kind::TRIGGER;
		std::string RefCacheId;
		std::vector<MapLogic::Reference> RefCache;

		// Per-frame dynamic control mappings (rebuilt each Render, IDs >= 10000).
		int NextInternalId = 10000;
		std::vector<ValueBinding> ValueBindings;
		std::vector<LineButtonBinding> LineButtons;
		std::vector<UsedByBinding> UsedByBindings;

		// Snapshot of choices for the currently open Value_Field or Used_By picker.
		std::vector<MapValue::Choice> OpenValueChoices;
		std::vector<MapLogic::Reference> OpenUsedByRefs;
		bool PendingFocusName = false;
		bool JoinNextChange = false;
};

std::unique_ptr<LogicTabClass> Trigger_Tab(void);			// shelllogictrigger.cpp
std::unique_ptr<LogicTabClass> Team_Tab(void);				// shelllogicteam.cpp
std::unique_ptr<LogicTabClass> TaskForce_Tab(void);
std::unique_ptr<LogicTabClass> Script_Tab(void);
std::unique_ptr<LogicTabClass> AITrigger_Tab(void);		// shelllogicmore.cpp
std::unique_ptr<LogicTabClass> Variable_Tab(void);
std::unique_ptr<LogicTabClass> House_Tab(void);
std::unique_ptr<LogicTabClass> Waypoint_Tab(void);

// Opens the scripting page over the held battle and returns when it is closed.
void Shell_Scripting_Page(void);
