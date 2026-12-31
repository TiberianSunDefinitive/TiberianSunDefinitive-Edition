/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "treemesh.h"

#include "_map.h"
#include "_theater.h"
#include "cell.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "globals.h"
#include "gpumesh.h"
#include "lightcon.h"
#include "scenario.h"
#include "terrain.h"
#include "terrtype.h"
#include "theatertraits.h"
#include "tibflora.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <unordered_set>
#include <vector>

namespace TreeMesh {

namespace {

constexpr int FORMS = 8;			// The picture itself and ~B to ~H (tc32/tc_registry.hpp MAX_FORMS).

struct Slot
{
	std::string Art;				// What was looked for; a map's own rules can give the number to another type.
	bool Has = false;
	Model Files;
};

std::vector<Slot> _Slots;			// FORMS to a terrain type.
TheaterType _SlotTheater = THEATER_NONE;


std::string Upper(std::string text)
{
	for (char & c : text) {
		c = char(std::toupper(static_cast<unsigned char>(c)));
	}
	return text;
}


// The folder of a theatre's models below HD\Terrain, or the one all theatres share.
std::string Folder(TheaterType theater)
{
	return ((theater == THEATER_NONE) ? std::string() : std::string(Theaters[theater].Suffix) + "\\") + "MESHES\\";
}


// The models there are, as "PNW\MESHES\TREE01". gpumesh.cpp reads them from these places, and only as loose files.
std::unordered_set<std::string> const & Files(void)
{
	static std::unordered_set<std::string> const files = [] {
		std::unordered_set<std::string> found;
		std::vector<std::string> roots = { "HD\\Terrain\\", "Data\\HD\\Terrain\\" };
		std::string const data = Data_Directory_Name();
		if (!data.empty()) {
			roots.push_back(data + "\\HD\\Terrain\\");
			roots.push_back(data + "\\Data\\HD\\Terrain\\");
		}
		for (std::string const & root : roots) {
			for (int theater = THEATER_NONE; theater < THEATER_COUNT; theater++) {
				std::string const folder = Folder(TheaterType(theater));
				std::error_code fault;
				for (std::filesystem::directory_iterator it(std::filesystem::path(root + folder), fault), end; !fault && it != end; it.increment(fault)) {
					std::string name;
					for (wchar_t const c : it->path().filename().wstring()) {
						name.push_back(char(c));
					}
					name = Upper(name);
					if (name.size() > 4 && name.ends_with(".TSM")) {
						found.insert(folder + name.substr(0, name.size() - 4));
					}
				}
			}
		}
		DebugString("[TREEMESH] %d plant models\n", int(found.size()));
		return found;
	}();
	return files;
}


// The model of this form in one folder, or that of the first form.
bool Take(std::string const & art, int form, TheaterType theater, Model & model)
{
	for (int const shown : { form, 0 }) {
		std::string const name = (shown > 0) ? art + "~" + char('A' + shown) : art;
		std::string const path = Folder(theater) + name;
		std::string key = std::string("TREE_") + ((theater == THEATER_NONE) ? "ALL" : Theaters[theater].Suffix) + "_" + name;
		for (char & c : key) {
			if (!std::isalnum(static_cast<unsigned char>(c))) {
				c = '_';		// gpumesh.cpp cuts a key at any other character.
			}
		}
		if (Files().contains(path) && key.size() < sizeof(model.Key) && path.size() < sizeof(model.Path)) {
			std::snprintf(model.Key, sizeof(model.Key), "%s", key.c_str());
			std::snprintf(model.Path, sizeof(model.Path), "%s", path.c_str());
			model.HasFar = Files().contains(path + "_LO");
			return true;
		}
	}
	return false;
}

} // namespace


bool Find(TerrainTypeClass const & type, int form, Model & model)
{
	int const id = int(type.HeapID);
	if (Scen == NULL || Scen->Theater < THEATER_FIRST || Scen->Theater >= THEATER_COUNT || id < 0 || Files().empty()) {
		return false;
	}
	if (_SlotTheater != Scen->Theater) {
		_SlotTheater = Scen->Theater;
		_Slots.clear();
	}
	form = std::clamp(form, 0, FORMS - 1);
	size_t const at = size_t(id) * FORMS + size_t(form);
	if (at >= _Slots.size()) {
		_Slots.resize((size_t(id) + 1) * FORMS);
	}
	Slot & slot = _Slots[at];
	char const * const art = type.IsTheater ? type.Name() : type.Graphic_Name();	// The name its picture is loaded by.
	if (slot.Art != art) {
		slot.Art = art;
		std::string const name = Upper(art);
		TheaterType const base = Theater_Traits(_SlotTheater).Base;
		slot.Has = Take(name, form, _SlotTheater, slot.Files) || Take(name, form, THEATER_NONE, slot.Files);
		if (!slot.Has && type.IsTheater && base != THEATER_NONE && std::strcmp(Theater_Art_Suffix(art, _SlotTheater), Theaters[base].Suffix) == 0) {
			slot.Has = Take(name, form, base, slot.Files);		// It borrows the picture too.
		}
	}
	if (slot.Has) {
		model = slot.Files;
	}
	return slot.Has;
}


void Preload_Scenario(void)
{
	if (!GpuMesh_Available() || Files().empty()) {
		return;
	}
	std::unordered_set<TerrainTypeClass const *> seen;
	std::unordered_set<std::string> asked;
	for (int i = 0; i < Terrains.Count(); i++) {
		TerrainClass const * const terrain = Terrains[i];
		TerrainTypeClass const * type = (terrain != NULL && terrain->IsActive) ? terrain->Class : NULL;
		// A plant that sickens becomes the next type of its chain, in the middle of the game.
		for (; type != NULL && seen.insert(type).second; type = TiberiumFlora::Next(type)) {
			for (int form = 0; form < FORMS; form++) {
				Model model;
				if (!Find(*type, form, model)) {
					break;
				}
				if (asked.insert(model.Key).second) {
					Request(model);
				}
			}
		}
	}
	DebugString("[TREEMESH] %d models asked for\n", int(asked.size()));
}


bool Field_Ramp(TerrainTypeClass const & type, int cx, int cy, float (&ramp)[16][3])
{
	// The Badlands' plants use the channel for their leaves.
	if (Scen->Theater == THEATER_BADLANDS || TiberiumFlora::Stage(&type) == 0) {
		return false;
	}
	LightConvertClass const * const field = dynamic_cast<LightConvertClass const *>(TiberiumFlora::Drawer(Map[Cell(cx, cy)]));
	if (field == NULL) {
		return false;
	}
	auto const & colours = field->TcLighting.ramp;
	if ((colours[15][0] | colours[15][1] | colours[15][2]) == 0) {
		return false;
	}
	for (int i = 0; i < 16; i++) {
		for (int c = 0; c < 3; c++) {
			ramp[i][c] = float(colours[i][c]) / 255.0f;
		}
	}
	return true;
}

} // namespace TreeMesh
