// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "shellmapsave.h"

#include "liveplayrules.h"
#include "mapfile.h"
#include "mapname.h"
#include "mapsession.h"
#include "shelldialogs.h"
#include "shellform.h"

#include <string>

namespace {

class ShellMapSaveClass : public ShellFormScreenClass
{
public:
	ShellMapSaveClass(MapFile::Kind kind, std::string const & initial_title, std::string const & source_bytes) :
		Kind(kind),
		Name(initial_title),
		SourceBytes(source_bytes)
	{
		Use_Backdrop(150);
		Use_MenuStudio_Skin();
		Focus(ID_NAME);
	}

	bool Was_Saved() const {return Saved;}
	std::string const & Scenario_Name() const {return SavedScenario;}
	std::string const & Prepared_Bytes() const {return SavedBytes;}

protected:
	enum {
		ID_NAME = 1,
		ID_SAVE = 2,
		ID_CANCEL = 3
	};

	static constexpr float WIDTH = 1480.0f;
	static constexpr float HEIGHT = 500.0f;

	virtual float Box_Width() const override {return WIDTH;}
	virtual float Box_Height() const override {return HEIGHT;}
	virtual int Abandoned() override {return 0;}

	virtual void Render(ShellCanvasClass & canvas) override
	{
		Form_Begin(canvas);
		Panel(canvas, 0.0f, 0.0f, WIDTH, HEIGHT);
		Panel_Head(canvas, 0.0f, 0.0f, WIDTH, "MAP", "SAVE MAP AS", SHELL_AMBER);

		Fit_Field(canvas, 80.0f, 110.0f, WIDTH - 160.0f, "Map name", SHELL_FONT_MONO, 24.0f, SHELL_MUTED);
		Text_Field(ID_NAME, 0, 80.0f, 148.0f, WIDTH - 160.0f, 64.0f, Name, int(MapName::MAX_TITLE_LEN), ";");

		if (!Error.empty()) {
			Fit_Field(canvas, 80.0f, 240.0f, WIDTH - 160.0f, Error.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_AMBER);
		}

		Form_Button(ID_SAVE, 0, WIDTH - 80.0f - 360.0f * 2.0f - 24.0f, HEIGHT - 48.0f - 104.0f, 360.0f, 104.0f, "SAVE");
		Form_Button(ID_CANCEL, 0, WIDTH - 80.0f - 360.0f, HEIGHT - 48.0f - 104.0f, 360.0f, 104.0f, "CANCEL");
		Form_End(canvas);
	}

	virtual void Text_Entered(int id, int, std::string const & text) override
	{
		if (id == ID_NAME) {
			Name = text;
			Error.clear();
		}
	}

	virtual void Pressed(int id, int) override
	{
		if (id == ID_SAVE) {
			Try_Save();
		} else if (id == ID_CANCEL) {
			Form_Close(0);
		}
	}

	virtual int Key(int code, int key) override
	{
		if (code == VK_ESCAPE) {
			return 0;
		}
		if (code == VK_RETURN) {
			if (Has_Focus(ID_CANCEL)) {
				return 0;
			}
			Leave_Field();
			Try_Save();
			return Poll();
		}
		return ShellFormScreenClass::Key(code, key);
	}

private:
	void Try_Save()
	{
		Error.clear();
		auto const encoded = MapName::Encode_Title(Name);
		std::string const file_name = MapFile::File_Name(Name);
		if (!encoded.has_value() || file_name.empty()) {
			Error = MapFile::Text(MapFile::Result::BAD_NAME);
			Focus(ID_NAME);
			Dirty = true;
			return;
		}

		std::string_view const folder = (Kind == MapFile::Kind::MISSION) ? MapName::MISSION_FOLDER : MapName::BATTLE_FOLDER;
		std::string const target_rel = std::string(folder) + file_name;
		bool const same_open_own = MapSession::Is_Own_File() && LivePlay::Same_Path_NoCase(target_rel, MapSession::File_Name());

		std::string out_scenario;
		MapFile::Result res = MapFile::Save(Kind, Name, SourceBytes, same_open_own, out_scenario);
		if (res == MapFile::Result::EXISTS && !same_open_own) {
			std::string const question = "Replace " + *encoded + "?";
			if (Shell_Message_Box(question.c_str(), "Replace", "Cancel", nullptr, 1) != 0) {
				Focus(ID_NAME);
				Dirty = true;
				return;
			}
			res = MapFile::Save(Kind, Name, SourceBytes, true, out_scenario);
		}

		if (res != MapFile::Result::OK) {
			Error = MapFile::Text(res);
			Focus(ID_NAME);
			Dirty = true;
			return;
		}

		auto const prepared = MapName::Prepare_Text(SourceBytes, Name);
		SavedScenario = std::move(out_scenario);
		SavedBytes = prepared.has_value() ? *prepared : SourceBytes;
		Saved = true;
		Form_Close(1);
	}

	MapFile::Kind Kind;
	std::string Name;
	std::string SourceBytes;
	std::string Error;
	std::string SavedScenario;
	std::string SavedBytes;
	bool Saved = false;
};

}


bool Shell_Map_Save_Dialog(MapFile::Kind kind, std::string const & initial_title, std::string const & source_bytes,
	std::string & saved_scenario_name, std::string & saved_bytes)
{
	if (!Shell_Dialogs_Available()) return false;
	ShellMapSaveClass box(kind, initial_title, source_bytes);
	if (box.Run() != 1 || !box.Was_Saved()) return false;
	saved_scenario_name = box.Scenario_Name();
	saved_bytes = box.Prepared_Bytes();
	return true;
}
