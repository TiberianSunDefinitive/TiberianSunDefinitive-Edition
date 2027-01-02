/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 hotkey editor. It edits the same command table the keyboard dialog does and saves
// it to the same file.

#include "always.h"

#include "shellsetup.h"

#include "_command.h"
#include "_surface.h"
#include "ccfile.h"
#include "ccini.h"
#include "cdfile.h"
#include "command.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "gamemode.h"
#include "globals.h"
#include "goptions.h"
#include "horde.h"
#include "hotkeyhelp.h"
#include "house.h"
#include "init.h"
#include "keyboard.h"
#include "keycaps.h"
#include "language/language.h"
#include "modkeys.h"
#include "msgbox.h"
#include "ownrdraw.h"
#include "scenario.h"
#include "screencaplogic.h"
#include "session.h"
#include "shellscreen.h"
#include "shellscroll.h"
#include "surface.h"
#include "video.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>


namespace {

// The list of sections has the cells of the one in Settings.
float const CATEGORY_WIDTH = 600.0f;
float const CATEGORY_H = 120.0f;
float const CATEGORY_GAP = 12.0f;
HoloRectType const COMMAND_AREA = {
	SHELL_MARGIN + CATEGORY_WIDTH + 40.0f, SHELL_BODY_Y,
	SHELL_CONTENT_W - CATEGORY_WIDTH - 40.0f, SHELL_FOOT_Y - 40.0f - SHELL_BODY_Y
};

// The editor's keyboard, and below it the open section's commands and the one picked.
float const KEYBOARD_H = 826.0f;
float const KEY_UNIT = 124.0f;
float const KEY_GAP = 8.0f;
float const KEY_X = COMMAND_AREA.X + 38.0f;
float const KEY_Y = COMMAND_AREA.Y + 36.0f;
float const LIST_Y = COMMAND_AREA.Y + KEYBOARD_H + 42.0f;
float const LIST_W = 1640.0f;
float const LIST_H = SHELL_FOOT_Y - 40.0f - LIST_Y;
int const LIST_ROWS = 9;
float const LIST_PITCH = 72.0f;
float const DETAIL_X = COMMAND_AREA.X + LIST_W + 40.0f;
float const DETAIL_W = SHELL_MARGIN + SHELL_CONTENT_W - DETAIL_X;

enum KeyHitType {
	KH_CATEGORY,
	KH_COMMAND,
	KH_SCROLL,
	KH_SET,
	KH_CLEAR,
	KH_CANCEL,
	KH_RESET,
	KH_SAVE,
	KH_KEY,
};

int const MODIFIER_BITS = WWKEY_SHIFT_BIT | WWKEY_CTRL_BIT | WWKEY_ALT_BIT;
static_assert(KeyCaps::SHIFT_BIT == WWKEY_SHIFT_BIT && KeyCaps::CTRL_BIT == WWKEY_CTRL_BIT && KeyCaps::ALT_BIT == WWKEY_ALT_BIT);

struct ModifierRowType {
	char const * Name;
	char const * Description;
	KeyNumType * Key1;
	KeyNumType * Key2;
};

ModifierRowType const _Modifiers[] = {
	{"Force Move", "Hold while clicking to force selected units to move instead of attacking or entering.", &Options.KeyForceMove1, &Options.KeyForceMove2},
	{"Force Attack", "Hold while clicking to force selected units to attack terrain, friendly units or neutral objects.", &Options.KeyForceAttack1, &Options.KeyForceAttack2},
	{"Add to Selection", "Hold while clicking or boxing to add units to or toggle units in the selection.", &Options.KeySelect1, &Options.KeySelect2},
	{"Queue Move", "Hold while issuing move orders to queue a path of waypoints.", &Options.KeyQueueMove1, &Options.KeyQueueMove2},
};

int const MODIFIER_ROW_COUNT = (int)(sizeof(_Modifiers) / sizeof(_Modifiers[0]));
char const * const MODIFIER_CATEGORY = "Modifiers";

struct KeyEntryType {
	CommandClass const * Command;
	int ModifierIndex;
	std::string Name;
	std::string Description;
};


class HotkeyScreenClass : public ShellScreenClass
{
	public:
		HotkeyScreenClass(void);

		// Test only: picks the named command in its category and draws the screen into a BMP.
		void Shoot(char const * command, char const * path);
		void Shot_Categories(void);
		// Test only: picks a command and tries a reserved key by clicking caps, with a still of each.
		void Shot_Keyboard(char const * folder, char const * scheme);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual HoloRectType Navigation_Region(void) const override {return COMMAND_AREA;}
		virtual bool Modal_Backdrop_Rect(int & x, int & y, int & w, int & h) const override
		{
			if (!GameActive || Video_Shell_Presenting()) return(ShellScreenClass::Modal_Backdrop_Rect(x, y, w, h));
			return(Design_Rect_To_Backdrop(SHELL_MARGIN - 24.0f, 16.0f, SHELL_CONTENT_W + 48.0f, SHELL_DESIGN_HEIGHT - 32.0f, x, y, w, h));
		}
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual bool Owns_Global_Key(int key) const override
		{
			return(ScreenCapLogic::Shell_Owns_Global_Key(Text_Active(), Capturing, key, VK_F1, VK_F24));
		}
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Release(int, int) override {ScrollBar.Release();}
		virtual void Wheel(int id, int arg, int steps) override;
		virtual bool Tick(DWORD now) override;
		virtual int Abandoned(void) override {Init_Hotkeys(); Restore_Modifiers(); return(0);}
		virtual void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Chip_Theme(dt, Holo_Page_Theme(), true, 1.0f);
			holo.Add_Page();
			PageMarquees.Pass();
		}

	private:
		void Fill_Commands(void);
		void Select_Category(int category, int step = 0);
		int Key_Of(KeyEntryType const & entry) const;
		void Unbind(KeyEntryType const & entry);
		void Assign(KeyEntryType const & entry, int key);
		void Restore_Modifiers(void);
		void Keep_Visible(void);
		std::string Key_Name(int key) const;
		KeyEntryType const * Current(void) const;
		void Rebuild_Caps(void);
		int Layer(void) const;
		int Half_Rows(void) const;
		bool Refuse(KeyEntryType const & entry, int key);
		void Click_Cap(int index);
		void Pick_Key(int vk);
		void Draw_Keyboard(ShellCanvasClass & canvas);
		void Draw_List(ShellCanvasClass & canvas);
		void Draw_Detail(ShellCanvasClass & canvas);

		std::vector<std::string> Categories;
		int Category;
		std::vector<KeyEntryType> Entries;
		KeyNumType SavedModifiers[MODIFIER_ROW_COUNT];
		int Selected;
		int Scroll;
		ShellRowScrollClass ScrollBar;
		bool Capturing;
		std::string Status;
		bool Changed;
		std::vector<KeyCaps::CapType> Caps;
		HKL Layout;
		// The modifiers held down, and the layer picked by clicking; -1 follows the picked command.
		int Held;
		int Picked;
};


HotkeyScreenClass::HotkeyScreenClass(void) :
	Categories(),
	Category(0),
	Entries(),
	SavedModifiers(),
	Selected(0),
	Scroll(0),
	Capturing(false),
	Status(),
	Changed(false),
	Caps(),
	Layout(nullptr),
	Held(0),
	Picked(-1)
{
	if (Video_Shell_Presenting()) {
		// Opened from the Options page on the holotable, it is a page on the holotable too (queue/w2/holopages-2520.md,
		// part 2). GameActive is set from the first scenario's preparation on, so it cannot tell the front end from a
		// game; the holotable presents only on the front end.
		Use_Holotable();
	} else if (GameActive) {
		Use_Backdrop(165);
		Use_MenuStudio_Skin();
	}
	for (int i = 0; i < MODIFIER_ROW_COUNT; i++) {
		SavedModifiers[i] = *_Modifiers[i].Key1;
	}
	for (int index = 0; index < AllCommands.Count(); index++) {
		char const * name = AllCommands[index]->Get_Category();
		if (name == nullptr) continue;
		bool known = false;
		for (std::string const & category : Categories) {
			if (stricmp(category.c_str(), name) == 0) known = true;
		}
		if (!known) Categories.push_back(name);
	}
	Categories.push_back(MODIFIER_CATEGORY);
	Fill_Commands();
	Rebuild_Caps();
}


void HotkeyScreenClass::Select_Category(int category, int step)
{
	if (category == Category || category < 0 || category >= (int)Categories.size()) return;
	Transition_Section(0, step != 0 ? step : category - Category);
	Category = category;
	Fill_Commands();
	Status.clear();
}


void HotkeyScreenClass::Fill_Commands(void)
{
	Entries.clear();
	if (Category < 0 || Category >= (int)Categories.size()) {
		return;
	}
	if (stricmp(Categories[Category].c_str(), MODIFIER_CATEGORY) == 0) {
		for (int i = 0; i < MODIFIER_ROW_COUNT; i++) {
			Entries.push_back({nullptr, i, _Modifiers[i].Name, _Modifiers[i].Description});
		}
	} else {
		for (int index = 0; index < AllCommands.Count(); index++) {
			CommandClass const * command = AllCommands[index];
			char const * unique = command->Get_Unique_Name();
			if (unique != nullptr && stricmp(unique, "ToggleFpsView") == 0 && !Dev_Fps_View_Enabled()) {
				continue;
			}
			char const * name = command->Get_Category();
			if (name != nullptr && stricmp(name, Categories[Category].c_str()) == 0) {
				char const * raw_name = command->Get_Display_Name();
				std::string display_name = (raw_name != nullptr) ? raw_name : "";
				char const * raw_desc = command->Get_Description();
				std::string desc = (raw_desc != nullptr) ? raw_desc : "";
				Entries.push_back({command, -1, std::move(display_name), std::move(desc)});
			}
		}
	}
	Selected = 0;
	Scroll = 0;
	Capturing = false;
	Picked = -1;
}


void HotkeyScreenClass::Shot_Categories(void)
{
	int const first = Category;
	Shot_Key(VK_RIGHT);
	Holo_Shot_Passes(24);
	bool const changed = Category != first && HoloShellClass::Get().Navigation_Layout().Parts.Count >= 2;
	Shot_Key(VK_LEFT);
	Holo_Shot_Passes(24);
	DebugString("HoloInput: hotkeys category and assignment round trip: %s\n", changed && Category == first ? "ok" : "FAILED");
}


void HotkeyScreenClass::Shot_Keyboard(char const * folder, char const * scheme)
{
	int const alt = KeyCaps::Index_Of(Caps, VK_MENU);
	int const a = KeyCaps::Index_Of(Caps, 'A');
	int const del = KeyCaps::Index_Of(Caps, VK_DELETE);
	bool const focus = GameInFocus;
	GameInFocus = true;
	bool const stills = HiddenSurface->Get_Height() <= 1080;
	char name[96];

	Shot_Click(KH_KEY, alt);
	Shot_Click(KH_KEY, a);
	Holo_Shot_Passes(24, true);
	bool const picked = Current() != nullptr && Current()->Command != nullptr && strcmp(Current()->Command->Get_Unique_Name(), "AttackMove") == 0;
	std::snprintf(name, sizeof(name), "p2_hotkeys_%s_alt", scheme);
	if (stills) Holo_Shot_Still(folder, name);

	// Plain Delete belongs to another command, so the capture refuses it and waits on.
	bool refused = false;
	if (picked) {
		int const before = Key_Of(*Current());
		Shot_Click(KH_SET, 0);
		Shot_Click(KH_KEY, alt);
		Shot_Click(KH_KEY, del);
		Holo_Shot_Passes(24, true);
		refused = Capturing && !Status.empty() && Key_Of(*Current()) == before;
		std::snprintf(name, sizeof(name), "p2_hotkeys_%s_reserved", scheme);
		if (stills) Holo_Shot_Still(folder, name);
		if (Capturing) Shot_Key(VK_ESCAPE);
	}
	GameInFocus = focus;
	DebugString("HoloInput: hotkeys keyboard click: %s, reserved key: %s\n", picked ? "ok" : "FAILED", refused ? "ok" : "FAILED");
	Select_Category(0);
	Status.clear();
}


void HotkeyScreenClass::Shoot(char const * command, char const * path)
{
	for (int category = 0; category < (int)Categories.size(); category++) {
		Category = category;
		Fill_Commands();
		for (int index = 0; index < (int)Entries.size(); index++) {
			if (Entries[index].Command != nullptr && strcmp(Entries[index].Command->Get_Unique_Name(), command) == 0) {
				Selected = index;
				Scroll = 0;
				Picked = -1;
				Keep_Visible();
				Snapshot(path, 1920, 1080);
				return;
			}
		}
	}
}


KeyEntryType const * HotkeyScreenClass::Current(void) const
{
	if (Selected < 0 || Selected >= (int)Entries.size()) return(nullptr);
	return(&Entries[Selected]);
}


int HotkeyScreenClass::Key_Of(KeyEntryType const & entry) const
{
	if (entry.ModifierIndex >= 0) {
		return((int)*_Modifiers[entry.ModifierIndex].Key1);
	}
	for (int index = 0; index < HotkeyCommands.Count(); index++) {
		if (HotkeyCommands.Fetch_By_Position(index) == entry.Command) {
			return(HotkeyCommands.Fetch_ID_By_Position(index));
		}
	}
	return(0);
}


void HotkeyScreenClass::Unbind(KeyEntryType const & entry)
{
	if (entry.ModifierIndex >= 0) {
		*_Modifiers[entry.ModifierIndex].Key1 = KN_NONE;
		*_Modifiers[entry.ModifierIndex].Key2 = KN_NONE;
		return;
	}
	for (int key = Key_Of(entry); key != 0; key = Key_Of(entry)) {
		HotkeyCommands.Remove_Index(key);
	}
}


void HotkeyScreenClass::Restore_Modifiers(void)
{
	for (int i = 0; i < MODIFIER_ROW_COUNT; i++) {
		*_Modifiers[i].Key1 = SavedModifiers[i];
		*_Modifiers[i].Key2 = SavedModifiers[i];
	}
}


/// <summary>
/// Gives the command or held modifier the key, taking the key off whatever command held it before.
/// </summary>
void HotkeyScreenClass::Assign(KeyEntryType const & entry, int key)
{
	Status.clear();
	if (entry.ModifierIndex >= 0) {
		*_Modifiers[entry.ModifierIndex].Key1 = (KeyNumType)key;
		*_Modifiers[entry.ModifierIndex].Key2 = (KeyNumType)key;
		Changed = true;
		Rebuild_Caps();
		return;
	}
	if (HotkeyCommands.Is_Present(key)) {
		CommandClass const * previous = HotkeyCommands[key];
		if (previous != nullptr && previous != entry.Command) {
			Status = "TOOK " + Shell_Upper(Key_Name(key).c_str()) + " FROM " + Shell_Upper(previous->Get_Display_Name());
		}
	}
	Unbind(entry);
	HotkeyCommands.Remove_Index(key);
	HotkeyCommands.Add_Index(key, entry.Command);
	Changed = true;
	// The key beside the left Shift is drawn once something is bound to it.
	Rebuild_Caps();
}


std::string HotkeyScreenClass::Key_Name(int key) const
{
	if (key == 0) {
		return(std::string());
	}
	char buffer[128];
	buffer[0] = '\0';
	Build_Hotkey_String((KeyNumType)key, buffer);
	return(Shell_From_Ansi(buffer));
}


void HotkeyScreenClass::Rebuild_Caps(void)
{
	Layout = GetKeyboardLayout(0);
	wchar_t name[KL_NAMELENGTH] = {};
	bool const us = GetKeyboardLayoutNameW(name) && std::wcscmp(name + 4, L"0409") == 0;
	bool bound = false;
	for (int index = 0; index < HotkeyCommands.Count(); index++) {
		if ((HotkeyCommands.Fetch_ID_By_Position(index) & 0xFF) == VK_OEM_102) bound = true;
	}
	for (ModifierRowType const & row : _Modifiers) {
		if ((*row.Key1 & 0xFF) == VK_OEM_102) bound = true;
	}
	Caps = KeyCaps::Build([](UINT code, UINT type) {return(MapVirtualKeyW(code, type));}, !us || bound);
}


// The modifiers whose keys the keyboard shows.
int HotkeyScreenClass::Layer(void) const
{
	if (Held != 0) return(Held);
	if (Picked >= 0) return(Picked);
	KeyEntryType const * entry = Current();
	if (entry == nullptr || entry->ModifierIndex >= 0) return(0);
	return(Key_Of(*entry) & MODIFIER_BITS);
}


// The rows of each of the list's two columns.
int HotkeyScreenClass::Half_Rows(void) const
{
	return(std::max(LIST_ROWS, ((int)Entries.size() + 1) / 2));
}


void HotkeyScreenClass::Keep_Visible(void)
{
	int const half = Half_Rows();
	int const line = std::max(0, Selected) % half;
	if (line < Scroll) Scroll = line;
	if (line >= Scroll + LIST_ROWS) Scroll = line - LIST_ROWS + 1;
	Scroll = std::clamp(Scroll, 0, half - LIST_ROWS);
}


bool HotkeyScreenClass::Tick(DWORD now)
{
	bool changed = false;
	if (GetKeyboardLayout(0) != Layout) {
		Rebuild_Caps();
		changed = true;
	}
	int held = 0;
	if (GameInFocus) {
		if ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0) held |= WWKEY_SHIFT_BIT;
		if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) held |= WWKEY_CTRL_BIT;
		if ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0) held |= WWKEY_ALT_BIT;
	}
	if (held != Held) {
		Held = held;
		changed = true;
	}
	// The capture prompt pulses while it waits for a key.
	return(Capturing || changed);
}


/// <summary>
/// Says why a key the hotkeys load takes back cannot be given to the entry, if it cannot.
/// </summary>
bool HotkeyScreenClass::Refuse(KeyEntryType const & entry, int key)
{
	char const * const owner = KeyCaps::Reserved_Owner(key);
	if (owner == nullptr) return(false);
	// A held modifier keeps Delete; Escape cancels the capture from the keyboard, so no click binds it either.
	if (entry.ModifierIndex >= 0 && key != VK_ESCAPE) return(false);
	if (entry.Command != nullptr && strcmp(entry.Command->Get_Unique_Name(), owner) == 0) return(false);
	Status = Shell_Upper(Key_Name(key).c_str()) + " IS RESERVED";
	return(true);
}


void HotkeyScreenClass::Pick_Key(int vk)
{
	if (vk == 0) return;
	int const layer = Layer();
	auto pick_modifier = [&]() -> bool {
		for (int row = 0; row < MODIFIER_ROW_COUNT; row++) {
			if (KeyCaps::Fold_Modifier(*_Modifiers[row].Key1 & 0xFF) != vk) continue;
			Select_Category((int)Categories.size() - 1);
			Selected = row;
			Picked = -1;
			Status.clear();
			Keep_Visible();
			return(true);
		}
		return(false);
	};
	// In the Modifiers section a lit key is a modifier's, whatever command also has it.
	if (Category == (int)Categories.size() - 1 && pick_modifier()) return;

	if (HotkeyCommands.Is_Present((KeyNumType)(vk | layer))) {
		CommandClass const * command = HotkeyCommands[(KeyNumType)(vk | layer)];
		char const * const section = command != nullptr ? command->Get_Category() : nullptr;
		if (section != nullptr) {
			for (int category = 0; category < (int)Categories.size(); category++) {
				if (stricmp(Categories[category].c_str(), section) != 0) continue;
				Select_Category(category);
				for (int index = 0; index < (int)Entries.size(); index++) {
					if (Entries[index].Command == command) {
						Selected = index;
						Picked = layer;
						Status.clear();
						Keep_Visible();
						return;
					}
				}
			}
		}
	}
	if (layer == 0) pick_modifier();
}


void HotkeyScreenClass::Click_Cap(int index)
{
	if (index < 0 || index >= (int)Caps.size()) return;
	int const vk = Caps[index].Vk;
	int const altvk = Caps[index].AltVk;
	int const bit = KeyCaps::Modifier_Bit(vk);
	KeyEntryType const * entry = Current();

	if (Capturing && entry != nullptr) {
		if (entry->ModifierIndex < 0 && bit != 0) {
			Picked = Layer() ^ bit;
			return;
		}
		if (!KeyCaps::Assignable(vk)) return;
		int const key = entry->ModifierIndex >= 0 ? vk : (vk | Layer());
		if (Refuse(*entry, key)) return;
		Capturing = false;
		Assign(*entry, key);
		Picked = -1;
		return;
	}

	bool const modifiers = !Categories.empty() && Category == (int)Categories.size() - 1;
	if (bit != 0) {
		if (modifiers) {
			for (int row = 0; row < MODIFIER_ROW_COUNT; row++) {
				if (KeyCaps::Fold_Modifier(*_Modifiers[row].Key1 & 0xFF) == vk) {
					Selected = row;
					Status.clear();
					Keep_Visible();
					break;
				}
			}
		} else {
			Picked = Layer() ^ bit;
		}
		return;
	}

	// The key itself, or what it sends with Num Lock off.
	int const layer = Layer();
	if (altvk != 0 && !HotkeyCommands.Is_Present((KeyNumType)(vk | layer)) && KeyCaps::Index_Of(Caps, altvk) < 0) {
		Pick_Key(altvk);
	} else {
		Pick_Key(vk);
	}
}


void HotkeyScreenClass::Draw_Keyboard(ShellCanvasClass & canvas)
{
	Panel(canvas, COMMAND_AREA.X, COMMAND_AREA.Y, COMMAND_AREA.W, KEYBOARD_H);

	int const layer = Layer();
	bool const modifiers = !Categories.empty() && Category == (int)Categories.size() - 1;
	std::string const section = Category >= 0 && Category < (int)Categories.size() ? Categories[Category] : std::string();
	KeyEntryType const * const entry = Current();

	for (int index = 0; index < (int)Caps.size(); index++) {
		KeyCaps::CapType const & cap = Caps[index];
		float const x = KEY_X + cap.X * KEY_UNIT;
		float const y = KEY_Y + cap.Y * KEY_UNIT;
		float const w = cap.W * KEY_UNIT - KEY_GAP;
		float const h = cap.H * KEY_UNIT - KEY_GAP;
		int const bit = KeyCaps::Modifier_Bit(cap.Vk);

		bool used = false;
		bool lit = false;
		bool chosen = false;
		std::string tip;
		for (int binding = 0; binding < HotkeyCommands.Count(); binding++) {
			int const key = HotkeyCommands.Fetch_ID_By_Position(binding);
			if ((key & MODIFIER_BITS) != layer || (key & ~(MODIFIER_BITS | 0xFF)) != 0) continue;
			if (!KeyCaps::Shows(Caps, index, KeyCaps::Fold_Modifier(key & 0xFF))) continue;
			CommandClass const * const command = HotkeyCommands.Fetch_By_Position(binding);
			if (command == nullptr) continue;
			used = true;
			if (tip.empty() && command->Get_Display_Name() != nullptr) tip = command->Get_Display_Name();
			char const * const category = command->Get_Category();
			if (category != nullptr && stricmp(category, section.c_str()) == 0) lit = true;
			if (entry != nullptr && entry->Command == command) chosen = true;
		}
		if (modifiers || layer == 0) {
			std::string held_by;
			for (int row = 0; row < MODIFIER_ROW_COUNT; row++) {
				if (!KeyCaps::Shows(Caps, index, KeyCaps::Fold_Modifier(*_Modifiers[row].Key1 & 0xFF))) continue;
				used = true;
				if (!held_by.empty()) held_by += ", ";
				held_by += _Modifiers[row].Name;
				if (modifiers) lit = true;
				if (entry != nullptr && entry->ModifierIndex == row) chosen = true;
			}
			if (!held_by.empty() && (modifiers || tip.empty())) tip = held_by;
		}
		if (Capturing) chosen = false;

		bool const held = (layer & bit) != 0;
		bool const hover = Is_Hover(KH_KEY, index);
		unsigned ink = SHELL_SOFT;
		int alpha = 255;
		if (chosen || held) {
			ink = Shell_Focus(canvas, x, y, w, h, ShellFocusPaletteType(), true).Ink;
			canvas.Fill(x, y, w, h, Shell_Highlight(canvas), ShellSkin::FOCUS_TINT_ALPHA);
			canvas.Frame(x, y, w, h, 4.0f, Shell_Highlight(canvas));
		} else if (lit) {
			ink = Shell_Focus(canvas, x, y, w, h, ShellFocusPaletteType(), true).Ink;
		} else if (used || bit != 0) {
			Shell_Quiet_Ground(canvas, x, y, w, h, true);
		} else {
			canvas.Fill(x, y, w, h, SHELL_RULE, 60);
			ink = SHELL_RULE2;
			alpha = 180;
		}
		if (hover && !chosen && !held) canvas.Frame(x, y, w, h, 2.0f, SHELL_SOFT);

		float const cx = x + w / 2.0f;
		float const cy = y + h / 2.0f;
		if (cap.Vk == VK_UP || cap.Vk == VK_DOWN || cap.Vk == VK_LEFT || cap.Vk == VK_RIGHT) {
			float const dx = cap.Vk == VK_LEFT ? -1.0f : (cap.Vk == VK_RIGHT ? 1.0f : 0.0f);
			float const dy = cap.Vk == VK_UP ? -1.0f : (cap.Vk == VK_DOWN ? 1.0f : 0.0f);
			float const arrow[6] = {
				cx + dx * 12.0f, cy + dy * 12.0f,
				cx - dx * 8.0f + dy * 14.0f, cy - dy * 8.0f + dx * 14.0f,
				cx - dx * 8.0f - dy * 14.0f, cy - dy * 8.0f - dx * 14.0f,
			};
			canvas.Polygon(arrow, 3, ink, alpha);
		} else if (!cap.Legend.empty()) {
			int letters = 0;
			for (char const c : cap.Legend) {
				if (((unsigned char)c & 0xC0) != 0x80) letters++;
			}
			float const size = letters == 1 ? 40.0f : 30.0f;
			canvas.Text(cx, cy - size * 0.6f, cap.Legend.c_str(), SHELL_FONT_BODY_BOLD, size, ink, SHELL_ALIGN_CENTER, 0.0f, alpha);
		}
		Hit(x, y, w, h, KH_KEY, index);
		Tip(x, y, w, h, tip.c_str());
	}
}


void HotkeyScreenClass::Draw_List(ShellCanvasClass & canvas)
{
	float const listx = COMMAND_AREA.X;
	float const rowsy = LIST_Y + 20.0f;
	float const rowsh = LIST_ROWS * LIST_PITCH;
	Panel(canvas, listx, LIST_Y, LIST_W, LIST_H);

	int const count = (int)Entries.size();
	int const half = Half_Rows();
	Scroll = std::clamp(Scroll, 0, half - LIST_ROWS);
	// The scrollbar takes its room from both columns.
	float const colw = half > LIST_ROWS ? 792.0f : 804.0f;
	float const colpitch = colw + 16.0f;
	Hit(listx, rowsy, LIST_W, rowsh, KH_COMMAND, -1);
	for (int column = 0; column < 2; column++) {
		for (int row = 0; row < LIST_ROWS && Scroll + row < half; row++) {
			int const line = Scroll + row;
			int const index = column * half + line;
			if (index >= count) break;
			KeyEntryType const & entry = Entries[index];
			float const rx = listx + 8.0f + column * colpitch;
			float const ry = rowsy + row * LIST_PITCH;
			bool const selected = index == Selected;
			ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
			if (selected) {
				// The chosen command's block is the focus mark (item 9).
				mark = Shell_Focus(canvas, rx, ry, colw, LIST_PITCH - 6.0f);
			} else if (Is_Hover(KH_COMMAND, index)) {
				canvas.Fill(rx, ry, colw, LIST_PITCH - 6.0f, SHELL_PANEL2);
			}
			if (row + 1 < LIST_ROWS && line + 1 < half && index + 1 < count) Shell_Row_Rule(canvas, rx + 24.0f, ry + LIST_PITCH - 4.0f, colw - 48.0f);
			std::string const key = Key_Name(Key_Of(entry));
			char const * const shown = key.empty() ? SHELL_EN_DASH : key.c_str();
			float const keyw = canvas.Measure(shown, SHELL_FONT_MONO, 24.0f);
			Fit_Line(canvas, rx + 24.0f, ry + 16.0f, colw - 72.0f - keyw, entry.Name.c_str(), SHELL_FONT_BODY, 30.0f, selected ? mark.Ink : SHELL_WHITE);
			unsigned const keyink = key.empty() ? (selected ? mark.InkSoft : SHELL_RULE2) : (selected ? mark.Accent : SHELL_SOFT);
			canvas.Text(rx + colw - 24.0f, ry + 20.0f, shown, SHELL_FONT_MONO, 24.0f, keyink, SHELL_ALIGN_RIGHT);
			Hit(rx, ry, colw, LIST_PITCH - 6.0f, KH_COMMAND, index);
		}
	}
	if (ScrollBar.Draw(canvas, listx + LIST_W, rowsy, rowsh - 6.0f, half, LIST_ROWS, Scroll, Is_Hover_Id(KH_SCROLL))) {
		Hit(listx + LIST_W - ScrollBar.WIDTH, rowsy, ScrollBar.WIDTH, rowsh - 6.0f, KH_SCROLL, 0, SHELL_HIT_DRAG);
	}
}


void HotkeyScreenClass::Draw_Detail(ShellCanvasClass & canvas)
{
	Panel(canvas, DETAIL_X, LIST_Y, DETAIL_W, LIST_H);
	KeyEntryType const * entry = Current();
	if (entry == nullptr) return;

	float const x = DETAIL_X + 40.0f;
	float const width = DETAIL_W - 80.0f;
	float const by = LIST_Y + LIST_H - 160.0f;
	float y = LIST_Y + 44.0f;
	std::vector<std::string> const title = Shell_Wrap(canvas, entry->Name.c_str(), SHELL_FONT_DISPLAY, 36.0f, width);
	for (std::string const & line : title) {
		canvas.Text(x, y, line.c_str(), SHELL_FONT_DISPLAY, 36.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.04f);
		y += 52.0f;
	}
	y += 22.0f;

	// A key the drawn keyboard lacks is named here.
	int const key = Key_Of(*entry);
	bool const elsewhere = key != 0 && !KeyCaps::On_Keyboard(Caps, KeyCaps::Fold_Modifier(key & 0xFF));
	float const limit = elsewhere ? by - 150.0f : (Status.empty() ? by - 20.0f : by - 100.0f);
	std::vector<std::string> const lines = Shell_Wrap(canvas, entry->Description.c_str(), SHELL_FONT_BODY, 28.0f, width);
	int const room = std::max(1, (int)((limit - y) / 42.0f));
	float const top = y;
	for (int index = 0; index < (int)lines.size() && index < room; index++) {
		std::string line = lines[index];
		if (index + 1 == room && room < (int)lines.size()) {
			// The whole text stays within reach as a tip.
			line = Fit(canvas, (line + SHELL_ELLIPSIS).c_str(), SHELL_FONT_BODY, 28.0f, width);
			Tip(x, top, width, room * 42.0f, entry->Description.c_str());
		}
		canvas.Text(x, y, line.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
		y += 42.0f;
	}
	if (elsewhere) {
		canvas.Text(x, by - 144.0f, Key_Name(key).c_str(), SHELL_FONT_MONO, 24.0f, Shell_Highlight(canvas));
	}
	if (!Status.empty()) {
		// Wrapped short of the panel, since the tracking it is drawn with is not measured.
		std::vector<std::string> const notes = Shell_Wrap(canvas, Status.c_str(), SHELL_FONT_MONO, 22.0f, width * 0.85f);
		float ny = by - 90.0f;
		for (std::string const & line : notes) {
			canvas.Text(x, ny, line.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_AMBER, SHELL_ALIGN_LEFT, 0.1f);
			ny += 34.0f;
		}
	}

	float const bw = (width - 24.0f) / 2.0f;
	if (Capturing) {
		int const pulse = 170 + (int)(85.0f * (0.5f + 0.5f * std::sin(GetTickCount() / 160.0f)));
		canvas.Fill(x, by, bw, 96.0f, Shell_Highlight(canvas), pulse);
		canvas.Text(x + bw / 2.0f, by + 48.0f - 32.0f * 0.8f, "PRESS A KEY", SHELL_FONT_DISPLAY, 32.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);
	} else {
		Button(canvas, x, by, bw, 96.0f, "SET KEY", KH_SET, 0, true);
	}
	Button(canvas, x + bw + 24.0f, by, bw, 96.0f, "CLEAR", KH_CLEAR, 0, false, key != 0);
}


void HotkeyScreenClass::Render(ShellCanvasClass & canvas)
{
	if (GameActive && !Video_Shell_Presenting()) {
		Shell_Match_Frame(canvas);
	}
	std::vector<ShellTileType> tiles = {
		{"STATUS", Changed ? "UNSAVED" : "SAVED", Changed ? SHELL_AMBER : SHELL_GREEN, SHELL_BLACK},
	};
	Header(canvas, "HOTKEYS", "", tiles);

	// Categories.
	float navx = SHELL_MARGIN;
	float navw = CATEGORY_WIDTH;
	float ny = SHELL_BODY_Y;
	for (int index = 0; index < (int)Categories.size() && ny + CATEGORY_H <= SHELL_FOOT_Y - 40.0f; index++) {
		bool on = index == Category;
		bool hover = Is_Hover(KH_CATEGORY, index);
		// The open category is the focus mark (item 9); the list is one column.
		bool const end = index + 1 == (int)Categories.size() || ny + 2.0f * CATEGORY_H + CATEGORY_GAP > SHELL_FOOT_Y - 40.0f;
		unsigned const ink = Shell_Open_Cell(canvas, navx, ny, navw, CATEGORY_H, CATEGORY_GAP, index == 0, end, on, hover).Ink;
		Fit_Line(canvas, navx + 32.0f, ny + 38.0f, navw - 64.0f, Shell_Upper(Categories[index].c_str()).c_str(), SHELL_FONT_DISPLAY, 34.0f, ink, SHELL_ALIGN_LEFT, 0.08f);
		Hit(navx, ny, navw, CATEGORY_H, KH_CATEGORY, index);
		ny += CATEGORY_H + CATEGORY_GAP;
	}

	Draw_Keyboard(canvas);
	Draw_List(canvas);
	Draw_Detail(canvas);

	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "CANCEL", KH_CANCEL, 0, false);
	Button(canvas, SHELL_MARGIN + 464.0f, SHELL_FOOT_Y, 520.0f, SHELL_FOOT_H, "RESET ALL", KH_RESET, 0, false);
	Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - 560.0f, SHELL_FOOT_Y, 560.0f, SHELL_FOOT_H, "SAVE", KH_SAVE, 0, true);
}


void HotkeyScreenClass::Drag(int id, int arg, float fraction)
{
	if (id == KH_SCROLL) {
		Scroll = ScrollBar.Drag(fraction);
	}
}


void HotkeyScreenClass::Wheel(int id, int arg, int steps)
{
	if (id == KH_COMMAND || id == KH_SCROLL) {
		Scroll = std::clamp(Scroll - steps * 3, 0, Half_Rows() - LIST_ROWS);
	} else if (id == KH_CATEGORY) {
		Select_Category(Category - steps);
	}
}


int HotkeyScreenClass::Click(int id, int arg, int direction)
{
	if (Capturing && id != KH_SET && id != KH_KEY) {
		Capturing = false;
	}

	switch (id) {
		case KH_CATEGORY:
			Select_Category(arg);
			break;

		case KH_COMMAND:
			if (arg >= 0) {
				Selected = arg;
				Picked = -1;
				Status.clear();
			}
			break;

		case KH_KEY:
			Click_Cap(arg);
			break;

		case KH_SET:
			if (Current() != nullptr) {
				Capturing = true;
				Status.clear();
			}
			break;

		case KH_CLEAR:
			if (Current() != nullptr) {
				Unbind(*Current());
				Changed = true;
				Status.clear();
			}
			break;

		case KH_CANCEL:
			Init_Hotkeys();
			Restore_Modifiers();
			return(0);

		case KH_RESET:
			if (WWMessageBox()._Process(TXT_RESET_HOTKEYS, 1, TXT_YES, TXT_NO, TXT_NONE, false) == 0) {
				// Only the player's own file goes; the defaults a deployment ships remain.
				CCFileClass file("KEYBOARD.INI");
				file.Delete();
				Options.Reset_Modifier_Keys();
				Init_Hotkeys();
				for (int i = 0; i < MODIFIER_ROW_COUNT; i++) {
					SavedModifiers[i] = *_Modifiers[i].Key1;
				}
				Options.Save_Settings();
				Rebuild_Caps();
				Picked = -1;
				Changed = false;
				Status = "KEYS RESET TO THE DEFAULTS";
			}
			break;

		case KH_SAVE: {
			CCINIClass ini;
			ini.Clear();
			for (int index = 0; index < AllCommands.Count(); index++) {
				CommandClass const * command = AllCommands[index];
				int bound = 0;
				for (int h = 0; h < HotkeyCommands.Count(); h++) {
					if (HotkeyCommands.Fetch_By_Position(h) == command) {
						bound = HotkeyCommands.Fetch_ID_By_Position(h);
						break;
					}
				}
				ini.Put_Int("Hotkey", command->Get_Unique_Name(), bound);
			}
			ini.Put_Int("Hotkey", ModKeys::KEY_FORCE_MOVE, static_cast<int>(Options.KeyForceMove1));
			ini.Put_Int("Hotkey", ModKeys::KEY_FORCE_ATTACK, static_cast<int>(Options.KeyForceAttack1));
			ini.Put_Int("Hotkey", ModKeys::KEY_SELECT, static_cast<int>(Options.KeySelect1));
			ini.Put_Int("Hotkey", ModKeys::KEY_QUEUE_MOVE, static_cast<int>(Options.KeyQueueMove1));
			CCINIClass::Save_Host_Edits_To_File("KEYBOARD.INI", ini);
			Options.Save_Settings();
			return(1);
		}
	}
	return(-1);
}


int HotkeyScreenClass::Key(int code, int key)
{
	if (Capturing) {
		if (code == VK_LWIN || code == VK_RWIN) {
			return(-1);
		}
		bool const is_mod = (code == VK_SHIFT || code == VK_CONTROL || code == VK_MENU || code == VK_LSHIFT || code == VK_RSHIFT ||
			code == VK_LCONTROL || code == VK_RCONTROL || code == VK_LMENU || code == VK_RMENU);
		KeyEntryType const * entry = Current();
		if (entry != nullptr && entry->ModifierIndex >= 0) {
			if (code == VK_ESCAPE && (key & MODIFIER_BITS) == 0) {
				Capturing = false;
				return(-1);
			}
			int norm = code;
			if (norm == VK_LSHIFT || norm == VK_RSHIFT) norm = VK_SHIFT;
			if (norm == VK_LCONTROL || norm == VK_RCONTROL) norm = VK_CONTROL;
			if (norm == VK_LMENU || norm == VK_RMENU) norm = VK_MENU;
			if (Refuse(*entry, norm)) {
				return(-1);
			}
			Capturing = false;
			Assign(*entry, norm);
			Picked = -1;
			return(-1);
		}
		// The modifiers alone are not a command key; the capture waits for what they go with.
		if (is_mod) {
			return(-1);
		}
		if (code == VK_ESCAPE && (key & MODIFIER_BITS) == 0) {
			Capturing = false;
			return(-1);
		}
		if (entry != nullptr && Refuse(*entry, code | (key & MODIFIER_BITS))) {
			return(-1);
		}
		Capturing = false;
		if (entry != nullptr) {
			Assign(*entry, code | (key & MODIFIER_BITS));
			Picked = -1;
		}
		return(-1);
	}

	switch (code) {
		case VK_ESCAPE:
			Init_Hotkeys();
			Restore_Modifiers();
			return(0);
		case VK_RETURN:
			if (Current() != nullptr) Capturing = true;
			break;
		case VK_DELETE:
		case VK_BACK:
			if (Current() != nullptr) {
				Unbind(*Current());
				Changed = true;
			}
			break;
		case VK_UP:
			Selected = std::max(0, Selected - 1);
			Picked = -1;
			Keep_Visible();
			break;
		case VK_DOWN:
			Selected = std::min((int)Entries.size() - 1, Selected + 1);
			Picked = -1;
			Keep_Visible();
			break;
		case VK_LEFT:
		case VK_RIGHT:
			if (!Categories.empty()) {
				int count = (int)Categories.size();
				int const step = code == VK_LEFT ? -1 : 1;
				Select_Category((Category + count + step) % count, step);
			}
			break;
	}
	return(-1);
}


enum HelpHitType {
	HH_CATEGORY,
	HH_ROW,
	HH_SCROLL,
	HH_CLOSE,
};

std::string Format_Key_Label(int key)
{
	if (key == 0) {
		return(std::string());
	}
	char buffer[128];
	buffer[0] = '\0';
	Build_Hotkey_String((KeyNumType)key, buffer);
	return(std::string(buffer));
}

struct CommandBindings {
	int PrimaryKeyCode = 0;
	std::string Label;
};

CommandBindings Collect_Bindings_For(CommandClass const * command)
{
	CommandBindings result;
	for (int index = 0; index < HotkeyCommands.Count(); index++) {
		if (HotkeyCommands.Fetch_By_Position(index) == command) {
			int const code = HotkeyCommands.Fetch_ID_By_Position(index);
			if (result.PrimaryKeyCode == 0) {
				result.PrimaryKeyCode = code;
			}
			std::string const formatted = Format_Key_Label(code);
			if (!formatted.empty()) {
				if (!result.Label.empty()) {
					result.Label += ", ";
				}
				result.Label += formatted;
			}
		}
	}
	return(result);
}

HotkeyHelp::SessionContext Build_Help_Context(void)
{
	HotkeyHelp::SessionContext ctx;
	ctx.InScenario = ScenarioActive;
	ctx.IsCampaign = (Session.Type == GAME_NORMAL);
	ctx.IsSkirmish = (Session.Type == GAME_SKIRMISH);
	ctx.IsMultiplayer = (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH);
	ctx.IsReplay = Session.Play != 0;
	ctx.IsObserver = (PlayerPtr != NULL && PlayerPtr->IsObserver);
	ctx.AlliesAllowed = Session.Options.AlliesAllowed;
	ctx.AllianceFixed = (Scen != NULL && Scen->Special.IsAllianceFixed);
	ctx.IsHordeMode = Horde::Is_Active();
	ctx.IsDropMode = (GameModes::Active().DropZones > 0);
#ifdef _DEBUG
	ctx.IsDebugBuild = true;
#endif
	ctx.DeveloperAllowed = !ctx.IsMultiplayer && (ctx.IsDebugBuild || Debug_Flag);
	ctx.FpsViewAllowed = Dev_Fps_View_Enabled();
	return(ctx);
}

class HotkeyHelpScreenClass : public ShellScreenClass
{
	public:
		HotkeyHelpScreenClass(void);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual HoloRectType Navigation_Region(void) const override {return COMMAND_AREA;}
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Release(int, int) override {ScrollBar.Release();}
		virtual void Wheel(int id, int arg, int steps) override;

	private:
		void Filter_Category(void);
		void Select_Category(int category, int step = 0);
		void Keep_Visible(void);
		HotkeyHelp::HelpRow const * Current(void) const;

		std::vector<HotkeyHelp::HelpRow> AllRows;
		std::vector<HotkeyHelp::HelpRow const *> VisibleRows;
		std::vector<std::string> Categories;
		int Category;
		int Selected;
		int Scroll;
		int Rows;
		ShellRowScrollClass ScrollBar;
};

HotkeyHelpScreenClass::HotkeyHelpScreenClass(void) :
	AllRows(),
	VisibleRows(),
	Categories(),
	Category(0),
	Selected(0),
	Scroll(0),
	Rows(18)
{
	if (Video_Shell_Presenting()) {
		Use_Holotable();
	} else if (GameActive) {
		Use_Backdrop(215);
		Use_MenuStudio_Skin();
	}

	std::vector<HotkeyHelp::CommandInput> inputs;
	inputs.reserve((size_t)AllCommands.Count() + (size_t)MODIFIER_ROW_COUNT);
	for (int index = 0; index < AllCommands.Count(); index++) {
		CommandClass const * command = AllCommands[index];
		CommandBindings const bindings = Collect_Bindings_For(command);
		char const * raw_unique = command->Get_Unique_Name();
		char const * raw_name = command->Get_Display_Name();
		char const * raw_cat = command->Get_Category();
		char const * raw_desc = command->Get_Description();
		inputs.push_back({
			raw_unique != nullptr ? raw_unique : "",
			raw_name != nullptr ? raw_name : "",
			raw_cat != nullptr ? raw_cat : "",
			raw_desc != nullptr ? raw_desc : "",
			bindings.Label,
			bindings.PrimaryKeyCode,
			false
		});
	}
	for (int i = 0; i < MODIFIER_ROW_COUNT; i++) {
		int const key_code = (int)*_Modifiers[i].Key1;
		inputs.push_back({
			_Modifiers[i].Name,
			_Modifiers[i].Name,
			MODIFIER_CATEGORY,
			_Modifiers[i].Description,
			Format_Key_Label(key_code),
			key_code,
			true
		});
	}

	AllRows = HotkeyHelp::Build_Rows(inputs, Build_Help_Context());
	Categories.push_back("ALL");
	for (HotkeyHelp::HelpRow const & row : AllRows) {
		bool known = false;
		for (std::string const & existing : Categories) {
			if (stricmp(existing.c_str(), row.Category.c_str()) == 0) {
				known = true;
				break;
			}
		}
		if (!known) {
			Categories.push_back(row.Category);
		}
	}
	Filter_Category();
}

void HotkeyHelpScreenClass::Select_Category(int category, int step)
{
	if (category == Category || category < 0 || category >= (int)Categories.size()) return;
	Transition_Section(0, step != 0 ? step : category - Category);
	Category = category;
	Filter_Category();
}


void HotkeyHelpScreenClass::Filter_Category(void)
{
	VisibleRows.clear();
	if (Category <= 0 || Category >= (int)Categories.size()) {
		for (HotkeyHelp::HelpRow const & row : AllRows) {
			VisibleRows.push_back(&row);
		}
	} else {
		std::string const & wanted = Categories[Category];
		for (HotkeyHelp::HelpRow const & row : AllRows) {
			if (stricmp(row.Category.c_str(), wanted.c_str()) == 0) {
				VisibleRows.push_back(&row);
			}
		}
	}
	Selected = 0;
	Scroll = 0;
}

void HotkeyHelpScreenClass::Keep_Visible(void)
{
	if (Selected < Scroll) Scroll = Selected;
	if (Selected >= Scroll + Rows) Scroll = Selected - Rows + 1;
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)VisibleRows.size() - Rows));
}

HotkeyHelp::HelpRow const * HotkeyHelpScreenClass::Current(void) const
{
	if (Selected < 0 || Selected >= (int)VisibleRows.size()) return(nullptr);
	return(VisibleRows[Selected]);
}

void HotkeyHelpScreenClass::Render(ShellCanvasClass & canvas)
{
	Header(canvas, "HOTKEY HELP", "", {});

	float navx = SHELL_MARGIN;
	float navw = CATEGORY_WIDTH;
	float ny = SHELL_BODY_Y;
	for (int index = 0; index < (int)Categories.size() && ny + CATEGORY_H <= SHELL_FOOT_Y - 40.0f; index++) {
		bool const on = index == Category;
		bool const hover = Is_Hover(HH_CATEGORY, index);
		bool const end = index + 1 == (int)Categories.size() || ny + 2.0f * CATEGORY_H + CATEGORY_GAP > SHELL_FOOT_Y - 40.0f;
		unsigned const ink = Shell_Open_Cell(canvas, navx, ny, navw, CATEGORY_H, CATEGORY_GAP, index == 0, end, on, hover).Ink;
		Fit_Line(canvas, navx + 32.0f, ny + 38.0f, navw - 64.0f, Shell_Upper(Categories[index].c_str()).c_str(), SHELL_FONT_DISPLAY, 34.0f, ink, SHELL_ALIGN_LEFT, 0.08f);
		Hit(navx, ny, navw, CATEGORY_H, HH_CATEGORY, index);
		ny += CATEGORY_H + CATEGORY_GAP;
	}

	float listx = COMMAND_AREA.X;
	float listw = COMMAND_AREA.W;
	float listy = COMMAND_AREA.Y;
	float desc_h = 220.0f;
	float listh = COMMAND_AREA.H - desc_h - 24.0f;
	float rowh = 68.0f;
	Panel(canvas, listx, listy, listw, listh);
	canvas.Text(listx + 32.0f, listy + 22.0f, "COMMAND", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(listx + listw - 64.0f, listy + 22.0f, "KEY", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	float rowsy = listy + 76.0f;
	Rows = std::max(1, (int)((listh - 86.0f) / rowh));
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)VisibleRows.size() - Rows));
	Hit(listx, rowsy, listw, Rows * rowh, HH_ROW, -1);

	for (int row_i = 0; row_i < Rows && Scroll + row_i < (int)VisibleRows.size(); row_i++) {
		int const index = Scroll + row_i;
		HotkeyHelp::HelpRow const & entry = *VisibleRows[index];
		float const ry = rowsy + row_i * rowh;
		bool const selected = index == Selected;
		bool const hover = Is_Hover(HH_ROW, index);
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (selected) {
			mark = Shell_Focus(canvas, listx + 8.0f, ry, listw - 48.0f, rowh - 6.0f);
		} else if (hover) {
			canvas.Fill(listx + 8.0f, ry, listw - 48.0f, rowh - 6.0f, SHELL_PANEL2);
		}
		if (row_i + 1 < Rows && index + 1 < (int)VisibleRows.size()) {
			Shell_Row_Rule(canvas, listx + 32.0f, ry + rowh - 4.0f, listw - 96.0f);
		}

		unsigned const name_ink = selected ? mark.Ink : (entry.Available ? SHELL_WHITE : SHELL_MUTED);
		Fit_Line(canvas, listx + 32.0f, ry + 16.0f, listw - 720.0f, entry.DisplayName.c_str(), SHELL_FONT_BODY, 28.0f, name_ink);

		// The middle column speaks only of a command that is unavailable or in conflict.
		if (!entry.Available) {
			Fit_Line(canvas, listx + listw - 660.0f, ry + 18.0f, 340.0f, "UNAVAILABLE", SHELL_FONT_MONO, 20.0f, selected ? mark.InkSoft : SHELL_AMBER);
		} else if (entry.Conflict) {
			Fit_Line(canvas, listx + listw - 660.0f, ry + 18.0f, 340.0f, "CONFLICT", SHELL_FONT_MONO, 20.0f, selected ? mark.Ink : SHELL_AMBER);
		}

		if (!entry.Unbound) {
			unsigned const key_ink = selected ? mark.Accent : (entry.Conflict ? SHELL_AMBER : (entry.Available ? SHELL_SOFT : SHELL_MUTED));
			canvas.Text(listx + listw - 64.0f, ry + 18.0f, entry.KeyLabel.c_str(), SHELL_FONT_MONO, 24.0f, key_ink, SHELL_ALIGN_RIGHT);
		} else {
			canvas.Text(listx + listw - 64.0f, ry + 18.0f, SHELL_EN_DASH, SHELL_FONT_MONO, 24.0f, selected ? mark.InkSoft : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		}
		Hit(listx + 8.0f, ry, listw - 48.0f, rowh - 6.0f, HH_ROW, index);
	}

	if (ScrollBar.Draw(canvas, listx + listw, rowsy, Rows * rowh, (int)VisibleRows.size(), Rows, Scroll, Is_Hover_Id(HH_SCROLL))) {
		Hit(listx + listw - ScrollBar.WIDTH, rowsy, ScrollBar.WIDTH, Rows * rowh, HH_SCROLL, 0, SHELL_HIT_DRAG);
	}

	float const descy = listy + listh + 24.0f;
	Panel(canvas, listx, descy, listw, desc_h);
	float const body_y = Panel_Head(canvas, listx, descy, listw, "INFO", "DESCRIPTION", SHELL_BLUE) + 24.0f;
	HotkeyHelp::HelpRow const * current = Current();
	if (current != nullptr) {
		std::string summary = current->Description;
		if (!current->Available && !current->UnavailableReason.empty()) {
			summary += " (" + current->UnavailableReason + ")";
		} else if (current->Conflict) {
			summary += " (Conflicting key binding)";
		}
		std::vector<std::string> lines = Shell_Wrap(canvas, summary.c_str(), SHELL_FONT_BODY, 26.0f, listw - 64.0f);
		float ly = body_y;
		for (size_t i = 0; i < lines.size() && i < 3; i++) {
			canvas.Text(listx + 32.0f, ly, lines[i].c_str(), SHELL_FONT_BODY, 26.0f, current->Available ? SHELL_SOFT : SHELL_AMBER);
			ly += 38.0f;
		}
	}

	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "CLOSE", HH_CLOSE, 0, false);
}

void HotkeyHelpScreenClass::Drag(int id, int arg, float fraction)
{
	(void)arg;
	if (id == HH_SCROLL) {
		Scroll = ScrollBar.Drag(fraction);
	}
}

void HotkeyHelpScreenClass::Wheel(int id, int arg, int steps)
{
	(void)arg;
	if (id == HH_ROW || id == HH_SCROLL) {
		Scroll = std::clamp(Scroll - steps * 3, 0, std::max(0, (int)VisibleRows.size() - Rows));
	} else if (id == HH_CATEGORY) {
		Select_Category(Category - steps);
	}
}

int HotkeyHelpScreenClass::Click(int id, int arg, int direction)
{
	(void)direction;
	if (id == HH_CATEGORY && arg != Category) {
		Select_Category(arg);
	} else if (id == HH_ROW && arg >= 0) {
		Selected = arg;
	} else if (id == HH_CLOSE) {
		return(0);
	}
	return(-1);
}

int HotkeyHelpScreenClass::Key(int code, int key)
{
	(void)key;
	switch (code) {
		case VK_ESCAPE:
			return(0);
		case VK_UP:
			Selected = std::max(0, Selected - 1);
			Keep_Visible();
			break;
		case VK_DOWN:
			Selected = std::min(std::max(0, (int)VisibleRows.size() - 1), Selected + 1);
			Keep_Visible();
			break;
		case VK_PRIOR:
			Selected = std::max(0, Selected - Rows);
			Keep_Visible();
			break;
		case VK_NEXT:
			Selected = std::min(std::max(0, (int)VisibleRows.size() - 1), Selected + Rows);
			Keep_Visible();
			break;
		case VK_HOME:
			Selected = 0;
			Keep_Visible();
			break;
		case VK_END:
			Selected = std::max(0, (int)VisibleRows.size() - 1);
			Keep_Visible();
			break;
		case VK_LEFT:
		case VK_RIGHT:
			if (!Categories.empty()) {
				int const count = (int)Categories.size();
				int const step = code == VK_LEFT ? -1 : 1;
				Select_Category((Category + count + step) % count, step);
			}
			break;
	}
	return(-1);
}

}


/// <summary>
/// Runs the read-only hotkey help sheet.
/// </summary>
bool Shell_Hotkey_Help(void)
{
	if (!Shell_Dialogs_Available()) {
		return(false);
	}
	HotkeyHelpScreenClass screen;
	screen.Run();
	return(true);
}


/// <summary>
/// Runs the v2 hotkey editor in place of the keyboard dialog.
/// </summary>
/// <returns>bool; Did the editor run? If not, the dialog should be used.</returns>
bool Shell_Hotkey_Editor(void)
{
	if (!Shell_Dialogs_Available()) {
		return(false);
	}
	HotkeyScreenClass screen;
	screen.Run();
	return(true);
}


void Shell_Hotkeys_Shoot(char const * folder)
{
	if (folder == nullptr || folder[0] == '\0') {
		return;
	}
	HotkeyScreenClass screen;
	char path[MAX_PATH];
	std::snprintf(path, sizeof(path), "%s/hotkeys_quicksave.bmp", folder);
	screen.Shoot("QuickSave", path);
	std::snprintf(path, sizeof(path), "%s/hotkeys_quickload.bmp", folder);
	screen.Shoot("QuickLoad", path);
	// The other rows that hold function keys.
	static char const * const fkeyrows[] = {"Taunt1", "View1", "SetView1", "Superweapon1"};
	for (char const * row : fkeyrows) {
		std::snprintf(path, sizeof(path), "%s/hotkeys_%s.bmp", folder, row);
		screen.Shoot(row, path);
	}
}


void Shell_Hotkeys_Holo_Shoot(char const * folder, char const * scheme)
{
	HotkeyScreenClass screen;
	char const * names[2] = {folder, scheme};
	screen.Holo_Shot_Page(folder, "hotkeys", scheme, [](ShellScreenClass & shown, void * context) {
		char const * const * const given = static_cast<char const * const *>(context);
		static_cast<HotkeyScreenClass &>(shown).Shot_Categories();
		static_cast<HotkeyScreenClass &>(shown).Shot_Keyboard(given[0], given[1]);
		shown.Shot_Key(VK_DOWN);
		shown.Shot_Hover(KH_COMMAND, 3);
	}, names, "row");
	// The same page drawn flat (the holotable off), as it always was.
	{
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/p2_hotkeys_%s_flat_1920x1080.bmp", folder, scheme);
		screen.Snapshot(path, 1920, 1080);
	}
}
