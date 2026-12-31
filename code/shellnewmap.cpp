// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "shellnewmap.h"

#include "_theater.h"
#include "addon.h"
#include "mapfile.h"
#include "mapname.h"
#include "shelldialogs.h"
#include "shellform.h"
#include "shelllogic.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace {

bool Case_Equal(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); ++i) {
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
			return false;
		}
	}
	return true;
}


std::string Encode_Author(std::string const & utf8)
{
	std::string trimmed = utf8;
	while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.front()))) trimmed.erase(trimmed.begin());
	while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back()))) trimmed.pop_back();
	if (trimmed.empty()) return {};

	bool ascii = true;
	for (unsigned char ch : utf8) {
		if (ch >= 0x80u) {
			ascii = false;
			break;
		}
	}
	if (ascii) return utf8;

	int const wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), (int)utf8.size(), nullptr, 0);
	if (wlen <= 0) return utf8;
	std::wstring wide((size_t)wlen, L'\0');
	MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), (int)utf8.size(), &wide[0], wlen);
	BOOL used_default = FALSE;
	int const alen = WideCharToMultiByte(1252, WC_NO_BEST_FIT_CHARS, wide.data(), wlen, nullptr, 0, nullptr, &used_default);
	if (alen <= 0 || used_default) return utf8;
	std::string out((size_t)alen, '\0');
	WideCharToMultiByte(1252, WC_NO_BEST_FIT_CHARS, wide.data(), wlen, &out[0], alen, nullptr, &used_default);
	return used_default ? utf8 : out;
}


char const * Theater_Display_Name(TheaterType t)
{
	switch (t) {
	case THEATER_TEMPERATE: return "Temperate";
	case THEATER_SNOW:      return "Snow";
	case THEATER_PACIFICNW: return "Pacific Northwest";
	case THEATER_TOKYO:     return "Tokyo";
	case THEATER_BADLANDS:  return "Badlands";
	default:                return "Temperate";
	}
}


struct TheaterOption {
	TheaterType Type = THEATER_TEMPERATE;
	std::string IniName;
	std::string Label;
};


class ShellNewMapClass : public ShellFormScreenClass
{
public:
	ShellNewMapClass(MapSettings::MapKind initial_kind, bool initial_firestorm)
	{
		Use_Backdrop(150);
		Use_MenuStudio_Skin();

		FirestormInstalled = Addon_Installed(ADDON_FIRESTORM);
		Spec.Kind = initial_kind;
		Spec.Width = 96;
		Spec.Height = 96;
		Spec.Players = 4;
		Spec.Firestorm = FirestormInstalled && initial_firestorm;

		for (int i = THEATER_FIRST; i < THEATER_COUNT; ++i) {
			TheaterType const t = static_cast<TheaterType>(i);
			if (Theater_Is_Installed(t)) {
				TheatersList.push_back({t, Theaters[i].Name, Theater_Display_Name(t)});
			}
		}
		if (!TheatersList.empty()) {
			Spec.Theater = TheatersList.front().IniName;
		} else {
			Spec.Theater = "TEMPERATE";
		}

		Focus(ID_NAME);
	}

	bool Was_Created() const { return Created; }
	ShellNewMapResult const & Output() const { return Out; }

protected:
	enum ControlId {
		ID_NAME = 1,
		ID_AUTHOR = 2,
		ID_KIND_BATTLE = 3,
		ID_KIND_MISSION = 4,
		ID_THEATER = 5,
		ID_WIDTH = 6,
		ID_HEIGHT = 7,
		ID_PRESET = 8,
		ID_PLAYERS = 9,
		ID_FIRESTORM = 10,
		ID_CREATE = 11,
		ID_CANCEL = 12,
		ID_REPLACE_YES = 13,
		ID_REPLACE_NO = 14
	};

	static constexpr float WIDTH = 1880.0f;
	static constexpr float HEIGHT = 1062.0f;
	static constexpr float PAD = 72.0f;
	static constexpr float INNER_W = WIDTH - PAD * 2.0f;
	static constexpr float FIELD_H = 62.0f;

	virtual float Box_Width() const override { return WIDTH; }
	virtual float Box_Height() const override { return HEIGHT; }
	virtual int Abandoned() override { return 0; }

	virtual void Render(ShellCanvasClass & canvas) override
	{
		Form_Begin(canvas);
		Panel(canvas, 0.0f, 0.0f, WIDTH, HEIGHT);
		Panel_Head(canvas, 0.0f, 0.0f, WIDTH, "MAP", "NEW MAP", SHELL_AMBER);

		bool const editable = !ConfirmReplace;

		// Row 1: Map name + optional Author.
		float const name_w = 1040.0f;
		float const author_x = PAD + name_w + 40.0f;
		float const author_w = INNER_W - name_w - 40.0f;

		auto const enc_title = MapName::Encode_Title(TitleText);
		size_t const title_bytes = enc_title.has_value() ? enc_title->size() : TitleText.size();
		bool const title_bad = NameTouched && (!enc_title.has_value() || title_bytes > size_t(MapSettings::MAX_NAME_BYTES));

		Fit_Field(canvas, PAD, 102.0f, name_w - 220.0f, "Map name", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		std::string const cnt = std::to_string(title_bytes) + " / " + std::to_string(MapSettings::MAX_NAME_BYTES) + " bytes";
		canvas.Text(PAD + name_w, 102.0f, cnt.c_str(), SHELL_FONT_MONO, 21.0f,
			title_bad ? SHELL_AMBER : SHELL_MUTED, SHELL_ALIGN_RIGHT);
		Text_Field(ID_NAME, 0, PAD, 134.0f, name_w, FIELD_H, TitleText, MapSettings::MAX_NAME_BYTES * 2, ";", editable);
		if (title_bad) canvas.Fill(PAD, 134.0f, 4.0f, FIELD_H, SHELL_AMBER);

		Fit_Field(canvas, author_x, 102.0f, author_w, "Author (optional)", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Text_Field(ID_AUTHOR, 0, author_x, 134.0f, author_w, FIELD_H, AuthorText, MapSettings::MAX_AUTHOR_BYTES, ";", editable);

		// Row 2: Map kind (Battle / Mission) + Theatre picker.
		Fit_Field(canvas, PAD, 226.0f, name_w, "Map kind", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		float const kind_w = (name_w - 24.0f) * 0.5f;
		Form_Button(ID_KIND_BATTLE, 0, PAD, 258.0f, kind_w, FIELD_H, "BATTLE", editable);
		if (Spec.Kind == MapSettings::MapKind::BATTLE) {
			canvas.Fill(PAD, 258.0f, 6.0f, FIELD_H, SHELL_AMBER);
		}
		Tip(PAD, 258.0f, kind_w, FIELD_H, "Skirmish and multiplayer battle map saved in Maps\\Custom.");

		float const msn_x = PAD + kind_w + 24.0f;
		Form_Button(ID_KIND_MISSION, 0, msn_x, 258.0f, kind_w, FIELD_H, "MISSION", editable);
		if (Spec.Kind == MapSettings::MapKind::MISSION) {
			canvas.Fill(msn_x, 258.0f, 6.0f, FIELD_H, SHELL_AMBER);
		}
		Tip(msn_x, 258.0f, kind_w, FIELD_H, "Single-player mission map saved in Maps\\Custom\\Missions.");

		Fit_Field(canvas, author_x, 226.0f, author_w, "Theatre", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Pick_Field(ID_THEATER, 0, author_x, 258.0f, author_w, FIELD_H, Current_Theater_Label(), false, editable);

		// Row 3: Width, Height, and Size presets (64, 96, 128, 160).
		int const size_sum = Spec.Width + Spec.Height;
		bool const bad_w = Spec.Width < MapSettings::MIN_NEW_WIDTH || Spec.Width > MapSettings::MAX_SIZE_SUM - MapSettings::MIN_NEW_HEIGHT;
		bool const bad_h = Spec.Height < MapSettings::MIN_NEW_HEIGHT || Spec.Height > MapSettings::MAX_SIZE_SUM - MapSettings::MIN_NEW_WIDTH;
		bool const bad_sum = size_sum > MapSettings::MAX_SIZE_SUM;

		Fit_Field(canvas, PAD, 352.0f, 600.0f, "MAP SIZE", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		std::string const sum_str = std::to_string(size_sum) + " / " + std::to_string(MapSettings::MAX_SIZE_SUM);
		canvas.Text(WIDTH - PAD, 352.0f, sum_str.c_str(), SHELL_FONT_MONO, 22.0f,
			bad_sum ? SHELL_AMBER : SHELL_MUTED, SHELL_ALIGN_RIGHT);

		float const dim_w = 276.0f;
		Fit_Field(canvas, PAD, 392.0f, dim_w, "Width", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		Number_Field(ID_WIDTH, 0, PAD, 424.0f, dim_w, FIELD_H, Spec.Width, MapSettings::MIN_NEW_WIDTH, MapSettings::MAX_SIZE_SUM, editable);
		if (bad_w || bad_sum) canvas.Fill(PAD, 424.0f, 4.0f, FIELD_H, SHELL_AMBER);

		float const hx = PAD + dim_w + 32.0f;
		Fit_Field(canvas, hx, 392.0f, dim_w, "Height", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		Number_Field(ID_HEIGHT, 0, hx, 424.0f, dim_w, FIELD_H, Spec.Height, MapSettings::MIN_NEW_HEIGHT, MapSettings::MAX_SIZE_SUM, editable);
		if (bad_h || bad_sum) canvas.Fill(hx, 424.0f, 4.0f, FIELD_H, SHELL_AMBER);

		float const px0 = hx + dim_w + 48.0f;
		float const presets_w = WIDTH - PAD - px0;
		Fit_Field(canvas, px0, 392.0f, presets_w, "Presets", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		static int const PRESETS[4] = {64, 96, 128, 160};
		float const pgap = 20.0f;
		float const pw = (presets_w - pgap * 3.0f) / 4.0f;
		for (int i = 0; i < 4; ++i) {
			float const px = px0 + float(i) * (pw + pgap);
			char plab[24];
			std::snprintf(plab, sizeof(plab), "%d " SHELL_TIMES " %d", PRESETS[i], PRESETS[i]);
			Form_Button(ID_PRESET, PRESETS[i], px, 424.0f, pw, FIELD_H, plab, editable);
			if (Spec.Width == PRESETS[i] && Spec.Height == PRESETS[i]) {
				canvas.Fill(px, 424.0f + FIELD_H - 5.0f, pw, 5.0f, SHELL_AMBER);
			}
		}

		// Row 4: Start players (Battle: 2..8) + Firestorm toggle.
		float const left_w = 840.0f;
		float const right_x = PAD + left_w + 48.0f;
		float const right_w = INNER_W - left_w - 48.0f;

		if (Spec.Kind == MapSettings::MapKind::BATTLE) {
			Fit_Field(canvas, PAD, 522.0f, left_w, "Starting positions (2 to 8 players)", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
			float const bgap = 16.0f;
			float const bw = (left_w - bgap * 6.0f) / 7.0f;
			for (int p = 2; p <= 8; ++p) {
				float const bx = PAD + float(p - 2) * (bw + bgap);
				char plab[8];
				std::snprintf(plab, sizeof(plab), "%d", p);
				Form_Button(ID_PLAYERS, p, bx, 554.0f, bw, FIELD_H, plab, editable);
				if (Spec.Players == p) {
					canvas.Fill(bx, 554.0f + FIELD_H - 5.0f, bw, 5.0f, SHELL_AMBER);
				}
			}
		} else {
			Fit_Field(canvas, PAD, 522.0f, left_w, "Mission setup", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
			Shell_Open_Ground(canvas, PAD, 554.0f, left_w, FIELD_H);
			Fit_Field(canvas, PAD + 18.0f, 571.0f, left_w - 36.0f,
				"Starts with GDI, Nod, Neutral, Special houses and a home waypoint.", SHELL_FONT_BODY, 23.0f, SHELL_SOFT);
		}

		Fit_Field(canvas, right_x, 522.0f, right_w, "Expansion", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Check_Field(ID_FIRESTORM, 0, right_x, 554.0f, right_w, FIELD_H,
			"Require Firestorm expansion", Spec.Firestorm, editable && FirestormInstalled);
		if (!FirestormInstalled) {
			Tip(right_x, 554.0f, right_w, FIELD_H, "Firestorm is not installed.");
		}

		// Row 5: Target save path.
		Shell_Open_Ground(canvas, PAD, 658.0f, INNER_W, 72.0f);
		std::string const fname = MapFile::File_Name(TitleText);
		std::string const folder = (Spec.Kind == MapSettings::MapKind::MISSION)
			? std::string(MapName::MISSION_FOLDER)
			: std::string(MapName::BATTLE_FOLDER);
		std::string const path_line = fname.empty()
			? ("Saves in " + folder)
			: ("Saves to " + folder + fname);
		Fit_Field(canvas, PAD + 26.0f, 682.0f, INNER_W - 52.0f, path_line.c_str(), SHELL_FONT_MONO, 24.0f,
			fname.empty() ? SHELL_MUTED : SHELL_WHITE);

		// Status / Validation / Replace prompt area.
		if (ConfirmReplace) {
			Shell_Open_Ground(canvas, PAD, 760.0f, INNER_W, 112.0f);
			canvas.Fill(PAD, 760.0f, 6.0f, 112.0f, SHELL_AMBER);
			std::string const q = "Replace " + ConfirmName + "?";
			Fit_Field(canvas, PAD + 28.0f, 776.0f, INNER_W - 56.0f, q.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, SHELL_AMBER);
			Fit_Field(canvas, PAD + 28.0f, 822.0f, INNER_W - 56.0f,
				"A custom map with this file name already exists.", SHELL_FONT_BODY, 24.0f, SHELL_SOFT);
		} else {
			std::string const msg = Current_Notice();
			if (!msg.empty()) {
				unsigned const ink = Error.empty() && !NameTouched ? SHELL_MUTED : SHELL_AMBER;
				Fit_Field(canvas, PAD, 796.0f, INNER_W, msg.c_str(), SHELL_FONT_BODY, 26.0f, ink);
			}
		}

		// Footer buttons.
		float const btn_y = HEIGHT - 44.0f - 96.0f;
		float const btn_w = 360.0f;
		if (ConfirmReplace) {
			Form_Button(ID_REPLACE_YES, 0, WIDTH - PAD - btn_w * 2.0f - 24.0f, btn_y, btn_w, 96.0f, "REPLACE");
			Form_Button(ID_REPLACE_NO, 0, WIDTH - PAD - btn_w, btn_y, btn_w, 96.0f, "CANCEL");
		} else {
			Form_Button(ID_CREATE, 0, WIDTH - PAD - btn_w * 2.0f - 24.0f, btn_y, btn_w, 96.0f, "CREATE", Can_Create() || Text_Active());
			Form_Button(ID_CANCEL, 0, WIDTH - PAD - btn_w, btn_y, btn_w, 96.0f, "CANCEL");
		}

		Form_End(canvas);
	}

	virtual void Text_Entered(int id, int, std::string const & text) override
	{
		if (id == ID_NAME) {
			TitleText = text;
			NameTouched = true;
			if (auto const enc = MapName::Encode_Title(text)) Spec.Title = *enc;
			else Spec.Title = text;
			Error.clear();
		} else if (id == ID_AUTHOR) {
			AuthorText = text;
			Spec.Author = Encode_Author(text);
			Error.clear();
		}
		Dirty = true;
	}

	virtual void Number_Entered(int id, int, int value) override
	{
		if (id == ID_WIDTH) Spec.Width = value;
		else if (id == ID_HEIGHT) Spec.Height = value;
		Error.clear();
		Dirty = true;
	}

	virtual void Choices(int id, int, std::vector<ShellChoiceType> & choices, int & current) override
	{
		if (id != ID_THEATER) return;
		current = 0;
		for (int i = 0; i < (int)TheatersList.size(); ++i) {
			choices.push_back({i, TheatersList[(size_t)i].Label});
			if (Case_Equal(TheatersList[(size_t)i].IniName, Spec.Theater)) current = i;
		}
	}

	virtual void Picked(int id, int, int value) override
	{
		if (id == ID_THEATER && value >= 0 && value < (int)TheatersList.size()) {
			Spec.Theater = TheatersList[(size_t)value].IniName;
			Error.clear();
			Dirty = true;
		}
	}

	virtual void Checked(int id, int, bool on) override
	{
		if (id == ID_FIRESTORM && FirestormInstalled) {
			Spec.Firestorm = on;
			Error.clear();
			Dirty = true;
		}
	}

	virtual void Pressed(int id, int arg) override
	{
		if (id == ID_KIND_BATTLE) {
			Spec.Kind = MapSettings::MapKind::BATTLE;
			Error.clear();
			Dirty = true;
		} else if (id == ID_KIND_MISSION) {
			Spec.Kind = MapSettings::MapKind::MISSION;
			Error.clear();
			Dirty = true;
		} else if (id == ID_PRESET && arg >= MapSettings::MIN_NEW_HEIGHT) {
			Spec.Width = arg;
			Spec.Height = arg;
			Error.clear();
			Dirty = true;
		} else if (id == ID_PLAYERS && arg >= 2 && arg <= 8) {
			Spec.Players = arg;
			Error.clear();
			Dirty = true;
		} else if (id == ID_CREATE) {
			Try_Create(false);
		} else if (id == ID_CANCEL) {
			Form_Close(0);
		} else if (id == ID_REPLACE_YES) {
			Try_Create(true);
		} else if (id == ID_REPLACE_NO) {
			ConfirmReplace = false;
			ConfirmName.clear();
			Focus(ID_NAME);
			Dirty = true;
		}
	}

	virtual int Form_Key(int code, int) override
	{
		if (code == VK_ESCAPE) {
			if (ConfirmReplace) {
				ConfirmReplace = false;
				ConfirmName.clear();
				Focus(ID_NAME);
				Dirty = true;
				return -1;
			}
			return 0;
		}
		return -1;
	}

private:
	std::string Current_Theater_Label() const
	{
		for (TheaterOption const & opt : TheatersList) {
			if (Case_Equal(opt.IniName, Spec.Theater)) return opt.Label;
		}
		return "Temperate";
	}

	bool Can_Create() const
	{
		if (TitleText.empty()) return false;
		if (!MapName::Encode_Title(TitleText).has_value() || MapFile::File_Name(TitleText).empty()) return false;
		return MapSettings::Validate_New_Map(Spec).empty();
	}

	std::string Current_Notice() const
	{
		if (!Error.empty()) return Error;
		if (!NameTouched && TitleText.empty()) return "Enter a map name to create a blank map.";
		if (!MapName::Encode_Title(TitleText).has_value() || MapFile::File_Name(TitleText).empty()) {
			return MapFile::Text(MapFile::Result::BAD_NAME);
		}
		return MapSettings::Validate_New_Map(Spec);
	}

	void Try_Create(bool replace)
	{
		Leave_Field();
		NameTouched = true;
		Error.clear();

		auto const encoded = MapName::Encode_Title(TitleText);
		std::string const file_name = MapFile::File_Name(TitleText);
		if (!encoded.has_value() || file_name.empty()) {
			ConfirmReplace = false;
			Error = MapFile::Text(MapFile::Result::BAD_NAME);
			Focus(ID_NAME);
			Dirty = true;
			return;
		}
		Spec.Title = *encoded;
		Spec.Author = Encode_Author(AuthorText);

		std::string const val_err = MapSettings::Validate_New_Map(Spec);
		if (!val_err.empty()) {
			ConfirmReplace = false;
			Error = val_err;
			Dirty = true;
			return;
		}

		std::string bytes;
		std::string build_err;
		if (!MapSettings::Build_New_Map(Spec, bytes, build_err)) {
			ConfirmReplace = false;
			Error = build_err.empty() ? "Could not build the map." : build_err;
			Dirty = true;
			return;
		}

		MapFile::Kind const fkind = (Spec.Kind == MapSettings::MapKind::MISSION)
			? MapFile::Kind::MISSION
			: MapFile::Kind::BATTLE;
		std::string scenario_name;
		MapFile::Result const res = MapFile::Save(fkind, Spec.Title, bytes, replace, scenario_name);
		if (res == MapFile::Result::EXISTS && !replace) {
			ConfirmReplace = true;
			ConfirmName = Shown_Name(*encoded);
			Focus(ID_REPLACE_NO);
			Dirty = true;
			return;
		}
		if (res != MapFile::Result::OK) {
			ConfirmReplace = false;
			Error = MapFile::Text(res);
			Focus(ID_NAME);
			Dirty = true;
			return;
		}

		Out.Kind = Spec.Kind;
		Out.ScenarioName = std::move(scenario_name);
		Out.Firestorm = Spec.Firestorm;
		Created = true;
		Form_Close(1);
	}

	MapSettings::NewMapSpec Spec;
	std::string TitleText;
	std::string AuthorText;
	bool NameTouched = false;
	bool FirestormInstalled = false;
	std::vector<TheaterOption> TheatersList;

	bool ConfirmReplace = false;
	std::string ConfirmName;
	std::string Error;

	bool Created = false;
	ShellNewMapResult Out;
};

} // namespace


bool Shell_New_Map_Dialog(MapSettings::MapKind initial_kind, bool initial_firestorm, ShellNewMapResult & result)
{
	if (!Shell_Dialogs_Available()) return false;
	ShellNewMapClass box(initial_kind, initial_firestorm);
	if (box.Run() != 1 || !box.Was_Created()) return false;
	result = box.Output();
	return true;
}
