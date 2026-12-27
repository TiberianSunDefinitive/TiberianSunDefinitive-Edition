/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "hdpictures.h"
#include "animtype.h"
#include "artfile.h"
#include "builtype.h"
#include "data.h"
#include "dbgprint.h"
#include "globals.h"
#include "gpumaterial.h"
#include "gputerrain.h"
#include "hdpicturelogic.h"
#include "scenario.h"
#include "shapeset.h"
#include "tc_engine_glue.h"
#include "turretsinklogic.h"

#include <algorithm>
#include <string>
#include <vector>


namespace
{
	using namespace HdPictureLogic;

	struct KeptPicture
	{
		std::string File;
		ShapeSet const * Shape = nullptr;	// Null when the file was missing or did not fit.
		bool IsHd = false;
	};

	constexpr int OBELISK_ZADJUST = -2;		// The HD Obelisk's foot reaches lower than the 1999 one's.

	std::vector<KeptPicture> _Pictures;
	ShapeSet const * _Rows[ROW_COUNT] = {};
	int _Theater = -1;						// The theater the rows were looked up for; -1 none yet.


	KeptPicture * Find_Picture(std::string const & file)
	{
		for (KeptPicture & kept : _Pictures) {
			if (_stricmp(kept.File.c_str(), file.c_str()) == 0) {
				return(&kept);
			}
		}
		return(nullptr);
	}


	BuildingTypeClass const * Find_Type(char const * name)
	{
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			if (BuildingTypes[index] != nullptr && _stricmp(BuildingTypes[index]->IniName, name) == 0) {
				return(BuildingTypes[index]);
			}
		}
		return(nullptr);
	}


	// Only the GPU world view draws a structure's true-colour twin.
	bool Is_On(void)
	{
		return(Tc32_Is_Shown() && Scen != nullptr && GpuTerrain_World_View_Active());
	}


	// Looks up every row's picture, once per theater. It is used only on a body that has its own twin.
	void Find_Rows(void)
	{
		TheaterType const theater = Scen->Theater;
		if (_Theater == static_cast<int>(theater)) {
			return;
		}
		_Theater = static_cast<int>(theater);
		for (int index = 0; index < ROW_COUNT; index++) {
			Row const & row = ROWS[index];
			_Rows[index] = nullptr;
			BuildingTypeClass const * const type = Find_Type(row.Body);
			if (type == nullptr || !Tc32_Has_Twin(type->Get_Image_Data())) {
				continue;
			}
			_Rows[index] = HdPictures::Kept_For_Theater(*type, row.File, theater, row.Width, row.Height, row.Frames);
			if (_Rows[index] == nullptr && row.Whole) {
				HdPictures::Refuse_Structure(*type, theater);
			}
			DebugString("[HDPICTURES] %s: %s\n", row.File, _Rows[index] != nullptr ? "used" : "missing, drawn with the 1999 picture");
		}
	}
}


ShapeSet const * HdPictures::Kept(std::string const & file, std::function<bool(ShapeSet const *, size_t)> const & fits)
{
	if (KeptPicture const * const kept = Find_Picture(file)) {
		return(kept->Shape);
	}
	KeptPicture picture;
	picture.File = file;
	ArtFileClass source(file.c_str());
	if (source.Is_Available()) {
		int const size = source.Size();
		ShapeSet const * const shape = static_cast<ShapeSet const *>(Load_Alloc_Data(source));
		if (shape != nullptr && fits(shape, static_cast<size_t>(std::max(size, 0)))) {
			GpuMaterial_On_Shp_Retrieved(file.c_str(), shape);
			picture.Shape = shape;
		} else if (shape != nullptr) {
			DebugString("[HDPICTURES] %s does not fit and is not used\n", file.c_str());
			delete [] (char *)shape;	// Never handed out, so freed at once.
		}
	}
	_Pictures.push_back(picture);
	return(picture.Shape);
}


ShapeSet const * HdPictures::Kept_Hd(std::string const & file, int width, int height, int count)
{
	ShapeSet const * const shape = Kept(file, [=](ShapeSet const * read, size_t size) {
		return(TurretSinkLogic::Shape_File_Fits(read, size, width, height, count));
	});
	if (shape == nullptr) {
		return(nullptr);
	}
	Find_Picture(file)->IsHd = true;
	Tc32_On_Shp_Loaded(file.c_str(), shape);
	return(Tc32_Has_Twin(shape) ? shape : nullptr);
}


std::string HdPictures::Theater_File(ObjectTypeClass const & type, std::string const & name, TheaterType theater)
{
	char fullname[MAX_PATH];
	_makepath(fullname, NULL, NULL, name.c_str(), ".SHP");
	type.Theater_Naming_Convention(fullname, theater);
	return(fullname);
}


ShapeSet const * HdPictures::Kept_For_Theater(ObjectTypeClass const & type, std::string const & name, TheaterType theater, int width, int height, int count)
{
	// A theater without a letter of its own leaves the name as it is, which is the snow file's.
	std::string const own = Theater_File(type, name, theater);
	ShapeSet const * shape = nullptr;
	if (theater == THEATER_SNOW || own != Theater_File(type, name, THEATER_SNOW)) {
		shape = Kept_Hd(own, width, height, count);
	}
	if (shape == nullptr && theater != THEATER_SNOW) {
		shape = Kept_Hd(Theater_File(type, name, THEATER_TEMPERATE), width, height, count);
	}
	return(shape);
}


bool HdPictures::Is_Hd_Only(ShapeSet const * shape)
{
	for (KeptPicture const & kept : _Pictures) {
		if (kept.IsHd && kept.Shape == shape) {
			return(shape != nullptr);
		}
	}
	return(false);
}


void HdPictures::Refuse_Structure(BuildingTypeClass const & type, TheaterType theater)
{
	Tc32_Refuse_Twin(Theater_File(type, type.Graphic_Name(), theater).c_str());
	if (!type.BuildupFilename.empty()) {
		Tc32_Refuse_Twin(Theater_File(type, std::string(type.BuildupFilename.c_str()), theater).c_str());
	}
}


bool HdPictures::Replace(AnimTypeClass const & type, int id, bool moving, Shown & shown)
{
	if (!Is_On()) {
		return(false);
	}
	for (int index = 0; index < ROW_COUNT; index++) {
		Row const & row = ROWS[index];
		if (_stricmp(type.IniName, row.Anim) != 0) {
			continue;
		}
		Find_Rows();
		int const frame = Shown_Frame(row, shown.Frame, static_cast<unsigned>(Frame), static_cast<unsigned>(id), moving);
		if (_Rows[index] == nullptr || frame < 0) {
			return(false);
		}
		shown.Shape = _Rows[index];
		shown.Frame = frame;
		if (row.Steps > 1) {
			shown.First = 0;
			shown.Last = row.Frames / 2;
		}
		return(true);
	}
	return(false);
}


int HdPictures::Body_ZAdjust(BuildingTypeClass const & type, ShapeSet const * body)
{
	if (!Is_On()) {
		return(type.NormalZAdjust);
	}
	Find_Rows();		// With the first body drawn, before any picture that belongs with one of them.
	bool const obelisk = _stricmp(type.Graphic_Name(), "NAOBEL") == 0 && Tc32_Has_Twin(body);
	return(type.NormalZAdjust + (obelisk ? OBELISK_ZADJUST : 0));
}


void HdPictures::Clear(void)
{
	_Theater = -1;
}
