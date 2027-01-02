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
#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "anim.h"
#include "animtype.h"
#include "artfile.h"
#include "bridge3d.h"
#include "building.h"
#include "building3d.h"
#include "builtype.h"
#include "cell.h"
#include "data.h"
#include "dbgprint.h"
#include "globals.h"
#include "gpumaterial.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "hdpicturelogic.h"
#include "lowbridge3d.h"
#include "modelahead.h"
#include "narrowbridge3d.h"
#include "observerzoom.h"
#include "overtype.h"
#include "rules.h"
#include "scenario.h"
#include "shapeset.h"
#include "signpicture.h"
#include "signsheet.h"
#include "smudtype.h"
#include "streamsched.h"
#include "suspension3d.h"
#include "tiberium3d.h"
#include "tactical.h"
#include "tc32/tc_read_policy.hpp"
#include "tc32/tc_registry.hpp"
#include "tc_engine_glue.h"
#include "terrain.h"
#include "terrtype.h"
#include "treemesh.h"
#include "turretsinklogic.h"
#include "unit.h"
#include "unittype.h"
#include "vehicle3d.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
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
	constexpr float SIGN_IN_VIEW_MARGIN = 0.15f;	// Tall buildings slightly below/beside the view still show their signs in view.
	constexpr int SIGN_MATCH_WAIT_MS = 3000;		// Cap on extra load-screen wait for in-view signs.

	std::vector<KeptPicture> _Pictures;
	ShapeSet const * _Rows[ROW_COUNT] = {};
	int _Theater = -1;						// The theater the rows were looked up for; -1 none yet.
	ModelAhead::Round _SignAheadRound;
	bool _SignAheadReset = true;
	bool _SignPreloadStarted = false;

	struct SignSpot
	{
		ShapeSet const * Shape = nullptr;
		std::string Standalone;
		int First = 0;
		int Last = 0;
		float Away = 0.0f;
		bool InView = false;
		int Index = 0;
	};

	bool Is_Building_Sign_Panel(AnimClass const & anim, BuildingClass const * owner)
	{
		if (owner == nullptr || anim.Class == nullptr || anim.IsInLimbo || anim.Is_Invisible() || !SignPicture::Is_Panel(*anim.Class)) {
			return(false);
		}
		for (int const slot : { BANIM_ACTIVE_ONE, BANIM_ACTIVE_TWO, BANIM_ACTIVE_THREE, BANIM_ACTIVE_FOUR }) {
			if (owner->Anims[slot] == &anim) {
				return(true);
			}
		}
		return(false);
	}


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
	tc32::TcRegistry::Instance().SetNoSourceCache(shape, true);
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


void HdPictures::Read_Ahead(void)
{
	if (!Is_On()) {
		return;
	}
	GpuSprite_Take_Theater();

	bool const has_models = GpuMesh_Available();
	bool const is_editor = Debug_Map;
	std::vector<ObjectTypeClass const *> types;
	auto const add = [&types](ObjectTypeClass const * type) {
		if (type != nullptr && type->ImageData != nullptr && std::find(types.begin(), types.end(), type) == types.end()) {
			types.push_back(type);
		}
	};

	// Decide per placed terrain type whether its body picture is needed or a 3D model stands in for it.
	// If any placed instance of a type needs the full body (burning, crumbling, signal, editor, no GPU meshes),
	// promote the type to Full; otherwise mark 3D-tree plants shadow-only and skip healthy monoliths.
	std::unordered_map<int, tc32::ReadMode> terrain_modes;
	for (int index = 0; index < Terrains.Count(); index++) {
		TerrainClass const * const terrain = Terrains[index];
		if (terrain == nullptr || terrain->Class == nullptr) {
			continue;
		}
		TerrainTypeClass const & tt = *terrain->Class;
		bool const is_signal = tt.Has_Traffic_Signal();
		TreeMesh::Model model;
		bool const has_tree = has_models && !is_signal && TreeMesh::Find(tt, 0, model);
		if (tt.ImageData == nullptr && !has_tree) {
			continue;
		}
		bool const is_mono = Tiberium3D::Is_Large_Crystal(tt);
		tc32::TerrainReadFacts const tf{
			has_models, has_tree, is_mono, is_signal,
			!has_tree && terrain->Is_On_Fire(), terrain->Is_Crumbling(), is_mono && terrain->Strength < 2,
			is_editor, false, false
		};
		tc32::ReadMode const mode = tc32::TerrainReadMode(tf);
		int const hid = int(tt.HeapID);
		auto it = terrain_modes.find(hid);
		if (it == terrain_modes.end()) {
			terrain_modes.emplace(hid, mode);
		} else if (mode == tc32::ReadMode::Full
			|| (mode == tc32::ReadMode::ShadowOnly && it->second == tc32::ReadMode::Skip)) {
			it->second = mode;
		}
	}
	int shadow_only_terrains = 0;
	int skipped_terrains = 0;
	for (auto const & kv : terrain_modes) {
		if (kv.first < 0 || kv.first >= TerrainTypes.Count()) continue;
		TerrainTypeClass const * const tt = TerrainTypes[kv.first];
		if (tt == nullptr || tt->ImageData == nullptr) continue;
		if (kv.second == tc32::ReadMode::Full) {
			tc32::TcRegistry::Instance().SetShadowOnly(tt->ImageData, false);
			add(tt);
		} else if (kv.second == tc32::ReadMode::ShadowOnly) {
			// 3D trees cast mesh shadows directly (TreeMesh); retain ShadowOnly .TC32 only when GPU meshes are unavailable.
			if (!has_models || is_editor) {
				tc32::TcRegistry::Instance().SetShadowOnly(tt->ImageData, true);
				Tc32_Draw_Sprite(static_cast<ShapeSet const *>(tt->ImageData), -1);
				++shadow_only_terrains;
			} else {
				++skipped_terrains;
			}
		} else {
			++skipped_terrains;
		}
	}

	bool const bridges_3d = has_models && Building3D::Enabled();
	Map.For_Each_Cell([&](CellClass const & cell) {
		if (cell.Overlay != OVERLAY_NONE) {
			OverlayTypeClass const * const ot = OverlayTypes[cell.Overlay];
			if (ot == nullptr) return;
			bool const is_bridge = Overlay_Is_High_Deck(cell.Overlay) || Overlay_Is_Any_Low_Bridge(cell.Overlay)
				|| Overlay_Is_Narrow_High_Bridge(cell.Overlay) || Overlay_Is_Truss(cell.Overlay);
			tc32::OverlayReadFacts const of{ has_models, is_bridge && bridges_3d, ot->IsTiberium, is_editor };
			if (tc32::OverlayReadMode(of) == tc32::ReadMode::Full) {
				add(ot);
			}
		}
		if (cell.Smudge != SMUDGE_NONE) {
			add(SmudgeTypes[cell.Smudge]);
		}
	});
	// Building animations are deferred to Read_Structures (after Building3D/Vehicle3D preload) when 3D buildings are active,
	// except sign panels whose TC32 headers are queued early (out of SourceCache) so SignSheet preload starts without disk wait.
	std::vector<ObjectTypeClass const *> sign_panels;
	for (int index = 0; index < Anims.Count(); index++) {
		AnimClass const * const anim = Anims[index];
		if (anim == nullptr || anim->Class == nullptr) continue;
		if (anim->IsBuildingAnim && bridges_3d && !is_editor) {
			BuildingClass const * const owner = anim->Building_Owner();
			if (Is_Building_Sign_Panel(*anim, owner) && anim->Class->ImageData != nullptr
				&& std::find(sign_panels.begin(), sign_panels.end(), anim->Class) == sign_panels.end()) {
				sign_panels.push_back(anim->Class);
			}
			continue;
		}
		tc32::AnimReadFacts const af{ has_models, anim->IsBuildingAnim, false, Tiberium3D::Is_Large_Crystal(anim->Class), is_editor };
		if (tc32::AnimReadMode(af) == tc32::ReadMode::Full) {
			add(anim->Class);
		}
	}
	size_t const placed_count = types.size();

	/*
	 * The traces of battle, its blasts, fires and smoke. The animations of structures that are not here stay on the disk, as there are
	 * gigabytes of them; structures and units themselves have models.
	 */
	auto const upper = [](char const * name) {
		std::string text(name);
		std::transform(text.begin(), text.end(), text.begin(), [](unsigned char letter) { return(static_cast<char>(std::toupper(letter))); });
		return(text);
	};
	std::unordered_set<std::string> of_structures;
	for (int index = 0; index < BuildingTypes.Count(); index++) {
		for (BuildingTypeClass::AnimDataType const & slot : BuildingTypes[index]->AnimData) {
			of_structures.insert(upper(slot.Anim));
			of_structures.insert(upper(slot.AnimDamaged));
		}
	}
	for (int index = 0; index < AnimTypes.Count(); index++) {
		if (!of_structures.contains(upper(AnimTypes[index]->IniName))) {
			tc32::AnimReadFacts const af{ has_models, false, false, Tiberium3D::Is_Large_Crystal(AnimTypes[index]), is_editor };
			if (tc32::AnimReadMode(af) == tc32::ReadMode::Full) {
				add(AnimTypes[index]);
			}
		}
	}
	for (int index = 0; index < SmudgeTypes.Count(); index++) {
		add(SmudgeTypes[index]);
	}
	// Queue sign panel headers ahead of unplaced effects so early SignSheet preload finds them parsed.
	for (ObjectTypeClass const * const panel : sign_panels) {
		tc32::TcRegistry::Instance().SetNoSourceCache(panel->ImageData, true);
		Tc32_Draw_Sprite(static_cast<ShapeSet const *>(panel->ImageData), -1);
	}
	for (size_t index = 0; index < types.size(); ++index) {
		ObjectTypeClass const * const type = types[index];
		// Types not placed on the map stay out of SourceCache on first load so unused effects do not evict drawn art.
		// Within one theatre their headers stay loaded, so if a later match places one it keeps reading uncached frames from disk via offsets.
		tc32::TcRegistry::Instance().SetNoSourceCache(type->ImageData, index >= placed_count);
		Tc32_Draw_Sprite(static_cast<ShapeSet const *>(type->ImageData), -1);
	}
	DebugString("[HDPICTURES] the art of %d types is read ahead (%d 3D plants shadow-only, %d skipped, %d sign panels)\n",
		(int)types.size(), shadow_only_terrains, skipped_terrains, (int)sign_panels.size());
}


extern void Tc32_Wait_Pending(void const * shp_memory, int max_ms);

static bool Building_Has_Sign_Manifest(BuildingClass const & b)
{
	if (!Building3D::Enabled() || b.Class == NULL || b.IsRubble || b.Class->IsInvisibleInGame
		|| b.Visual_Character() == VISUAL_HIDDEN || b.Class->IsWall || b.Class->IsLaserFence
		|| b.Class->IsGate || b.Class->IsFirestormWall) {
		return(false);
	}
	float ox = 0.0f;
	float oy = 0.0f;
	return(Building3D::Origin_Offset(b, ox, oy));
}

static void Start_Sign_Preload_Pass(bool from_manifest)
{
	if (!Is_On() || !GpuMesh_Available() || Debug_Map || TacticalMap == nullptr || TacticalRect.Width <= 0 || TacticalRect.Height <= 0) {
		return;
	}
	std::vector<SignSpot> spots;
	for (int index = 0; index < Buildings.Count(); ++index) {
		BuildingClass const * const b = Buildings[index];
		if (b == nullptr || !b->IsActive || b->IsInLimbo || !b->IsDown) {
			continue;
		}
		bool const stands = from_manifest ? Building_Has_Sign_Manifest(*b) : Building3D::Stands_In(*b);
		if (!stands) {
			continue;
		}
		Point2D at(0, 0);
		TacticalMap->Coord_To_Pixel(b->PositionCoord, at);
		float const away = ModelAhead::Screens_Away(at.X, at.Y, TacticalRect.Width, TacticalRect.Height);
		if (away > ModelAhead::REACH) {
			continue;
		}
		bool const in_view = (away <= SIGN_IN_VIEW_MARGIN);
		for (int const slot : { BANIM_ACTIVE_ONE, BANIM_ACTIVE_TWO, BANIM_ACTIVE_THREE, BANIM_ACTIVE_FOUR }) {
			AnimClass const * const anim = b->Anims[slot];
			if (anim == nullptr || !Is_Building_Sign_Panel(*anim, b)) {
				continue;
			}
			SignInterference::Playback play{};
			HdPictures::Shown const shown = SignPicture::Shown_Now(*anim, b, play);
			if (shown.Shape != nullptr) {
				spots.push_back({ shown.Shape, std::string(), shown.First, shown.Last, away, in_view, index });
			} else if (anim->Class != nullptr && anim->Class->Graphic_Name()[0] != '\0') {
				spots.push_back({ nullptr, anim->Class->Graphic_Name(), shown.First, shown.Last, away, in_view, index });
			}
		}
	}
	if (spots.empty()) {
		return;
	}
	std::sort(spots.begin(), spots.end(), [](SignSpot const & a, SignSpot const & b) {
		if (a.InView != b.InView) return(a.InView);
		if (a.Away != b.Away) return(a.Away < b.Away);
		return(a.Index < b.Index);
	});
	// Queue and wait only on these sign panels via condition variable (no 1ms sleep spin-wait).
	for (SignSpot const & s : spots) {
		if (s.Shape != nullptr) {
			Tc32_Draw_Sprite(s.Shape, -1);
		}
	}
	for (SignSpot const & s : spots) {
		if (s.Shape != nullptr) {
			Tc32_Wait_Pending(s.Shape, 500);
		}
	}
	tc32::TcRegistry::Instance().PollAsyncIfDone();
	SignSheet::Begin_Match_Load();
	for (SignSpot const & s : spots) {
		if (s.Shape != nullptr) {
			SignSheet::Preload(s.Shape, s.First, s.Last, s.Away, s.InView);
		} else if (!s.Standalone.empty()) {
			SignSheet::Preload_By_File(s.Standalone.c_str(), s.First, s.Last, s.Away, s.InView);
		}
	}
	_SignPreloadStarted = true;
}

void HdPictures_Start_Sign_Preload(void)
{
	_SignPreloadStarted = false;
	Start_Sign_Preload_Pass(true);
}

void HdPictures::Read_Structures(void)
{
	if (!Is_On()) {
		return;
	}
	bool const has_models = GpuMesh_Available();
	bool const is_editor = Debug_Map;
	std::unordered_set<BuildingTypeClass const *> types;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const & building = *Buildings[index];
		if (building.Class->ImageData != nullptr && !types.contains(building.Class)
			&& (is_editor || (!Building3D::Stands_In(building) && !Vehicle3D::Stands_In(building)))) {
			types.insert(building.Class);
			Tc32_Draw_Sprite(static_cast<ShapeSet const *>(building.Class->ImageData), -1);
		}
	}
	// Building animations that are NOT replaced by a 3D model (checked after 3D models are preloaded).
	std::vector<AnimTypeClass const *> bldg_anims;
	for (int index = 0; index < Anims.Count(); index++) {
		AnimClass const * const anim = Anims[index];
		if (anim == nullptr || !anim->IsBuildingAnim || anim->Class == nullptr || anim->Class->ImageData == nullptr) {
			continue;
		}
		BuildingClass const * const owner = anim->Building_Owner();
		bool const hidden = owner != nullptr
			&& (Building3D::Hides_Building_Anim(*anim, *owner) || Vehicle3D::Hides_Building_Anim(*anim, *owner));
		tc32::AnimReadFacts const af{ has_models, true, hidden, Tiberium3D::Is_Large_Crystal(anim->Class), is_editor };
		if (tc32::AnimReadMode(af) == tc32::ReadMode::Full
			&& std::find(bldg_anims.begin(), bldg_anims.end(), anim->Class) == bldg_anims.end()) {
			bldg_anims.push_back(anim->Class);
			Tc32_Draw_Sprite(static_cast<ShapeSet const *>(anim->Class->ImageData), -1);
		}
	}
	std::unordered_set<BuildingTypeClass const *> rising;
	auto const rise = [&rising](BuildingTypeClass const * type) {
		if (type != nullptr && rising.insert(type).second) {
			Read_Buildup(*type);
		}
	};
	// The build-up of a Construction Yard is wanted in the middle of a step, when the first vehicle unfolds.
	for (int index = 0; index < Rule->BuildConst.Count(); index++) {
		rise(Rule->BuildConst[index]);
	}
	for (int index = 0; index < Units.Count(); index++) {
		rise(Units[index]->Class->DeploysInto);
	}
	// In a loaded game: what was in production.
	for (int index = 0; index < Buildings.Count(); index++) {
		if (Buildings[index]->IsInLimbo) {
			rise(Buildings[index]->Class);
		}
	}
	DebugString("[HDPICTURES] the art of %d types of structures and %d building anims is read ahead\n",
		(int)types.size(), (int)bldg_anims.size());

	// Wait for in-view sign sheets (already started before GpuMesh_Preload_Flush when possible).
	if (has_models && !is_editor && TacticalMap != nullptr && TacticalRect.Width > 0 && TacticalRect.Height > 0) {
		if (!_SignPreloadStarted) {
			Start_Sign_Preload_Pass(false);
		}
		if (_SignPreloadStarted) {
			_SignPreloadStarted = false;
			SignSheet::Wait_Match_Start(SIGN_MATCH_WAIT_MS);
		}
	} else {
		_SignPreloadStarted = false;
	}
}


void HdPictures::Read_Buildup(BuildingTypeClass const & type)
{
	if (!Is_On() || Scen == nullptr || !type.IsDemandLoadBuildup || type.BuildupFilename.empty()) {
		return;
	}
	char name[MAX_PATH];
	_makepath(name, NULL, NULL, type.BuildupFilename, ".SHP");
	type.Theater_Naming_Convention(name, Scen->Theater);
	Tc32_Read_Ahead(name);
}


void HdPictures::Prepare_Plant_Body(TerrainClass const & terrain)
{
	if (!Is_On() || terrain.Class == nullptr) {
		return;
	}
	ShapeSet const * const shape = static_cast<ShapeSet const *>(terrain.Get_Image_Data());
	if (shape == nullptr) {
		return;
	}
	Tc32FormScope const form(terrain.Shown_Form());
	tc32::TcSprite const * const sp = Tc32_Draw_Sprite(shape, 0);
	if (sp == nullptr) {
		return;
	}
	int const count = int(sp->file.frames.size());
	int const body_end = (count >= 2) ? (count / 2) : count;
	int const want_end = std::min(body_end, terrain.Is_Crumbling() ? body_end : 2);
	for (int idx = 0; idx < want_end; ++idx) {
		if ((sp->file.frames[size_t(idx)].flags & tc32::FF_PRESENT) == 0) continue;
		sp->Ask(idx, 1, true);
		int const s2 = sp->ScaleFor(2);
		if (s2 > 1) sp->Ask(idx, s2, true);
		int const s4 = sp->ScaleFor(4);
		if (s4 > s2) sp->Ask(idx, s4, true);
	}
}


void HdPictures::For_Each_Near(Rect const & part, std::function<void(ShapeSet const *, int, Point2D const &)> const & each)
{
	auto const add = [&](Coord const & coord, ObjectTypeClass const * type, int frame) {
		Point2D at;
		if (type != nullptr && type->ImageData != nullptr) {
			TacticalMap->Coord_To_Pixel(coord, at);
			if (part.Is_Point_Within(at)) {
				each(static_cast<ShapeSet const *>(type->Get_Image_Data()), frame, at);
				return(true);
			}
		}
		return(false);
	};
	bool const has_models = GpuMesh_Available();
	bool const is_editor = Debug_Map;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const & building = *Buildings[index];
		if (building.IsDown && !building.IsInLimbo) {
			Point2D at;
			TacticalMap->Coord_To_Pixel(building.Center_Coord(), at);
			if (part.Is_Point_Within(at) && (is_editor || (!Building3D::Stands_In(building) && !Vehicle3D::Stands_In(building)))) {
				add(building.Center_Coord(), building.Class, tc32::FRAME_ALL);
			}
		}
	}
	for (int index = 0; index < Anims.Count(); index++) {
		AnimClass const * const anim = Anims[index];
		if (anim == nullptr || anim->Class == nullptr) continue;
		BuildingClass const * const owner = anim->IsBuildingAnim ? anim->Building_Owner() : nullptr;
		bool const hidden = owner != nullptr
			&& (Building3D::Hides_Building_Anim(*anim, *owner) || Vehicle3D::Hides_Building_Anim(*anim, *owner));
		tc32::AnimReadFacts const af{ has_models, anim->IsBuildingAnim, hidden, Tiberium3D::Is_Large_Crystal(anim->Class), is_editor };
		if (tc32::AnimReadMode(af) != tc32::ReadMode::Skip) {
			bool in_sign_slot = false;
			if (anim->IsBuildingAnim && owner != nullptr) {
				for (int const s : { BANIM_ACTIVE_ONE, BANIM_ACTIVE_TWO, BANIM_ACTIVE_THREE, BANIM_ACTIVE_FOUR }) {
					if (owner->Anims[s] == anim) {
						in_sign_slot = true;
						break;
					}
				}
			}
			bool const is_panel = in_sign_slot && SignPicture::Is_Panel(*anim->Class);
			bool const stands_in = is_panel && Building3D::Stands_In(*owner);
			bool sheet_takes = false;
			if (has_models && !is_editor && stands_in) {
				SignInterference::Playback play{};
				HdPictures::Shown const shown = SignPicture::Shown_Now(*anim, owner, play);
				// While the card has no room for sheets their frames are not placed ahead: only the drawing gives them the sign's glow.
				sheet_takes = SignSheet::Takes(shown.Shape, shown.First, shown.Last) || SignSheet::Room_Held();
			}
			int const frame = tc32::SignPanelListFrame(has_models, is_editor, anim->IsBuildingAnim, is_panel, stands_in, sheet_takes);
			add(anim->Center_Coord(), anim->Class, frame);
		}
	}
	bool const mesh_room_low = has_models && GpuMesh_Remaining_Room() <= TreeMesh::ROOM_FOR_OTHERS;
	bool const is_ghost = GpuSprite_Ghost_Open();
	for (int index = 0; index < Terrains.Count(); index++) {
		TerrainClass const * const terrain = Terrains[index];
		if (terrain == nullptr || terrain->Class == nullptr) continue;
		TerrainTypeClass const & tt = *terrain->Class;
		bool const is_signal = tt.Has_Traffic_Signal();
		TreeMesh::Model model;
		bool const has_tree = has_models && !is_signal && TreeMesh::Find(tt, terrain->Shown_Form(), model);
		bool const is_mono = Tiberium3D::Is_Large_Crystal(tt);
		tc32::TerrainReadFacts const tf{
			has_models, has_tree, is_mono, is_signal,
			terrain->Is_On_Fire(), terrain->Is_Crumbling(), is_mono && terrain->Strength < 2,
			is_editor, is_ghost, mesh_room_low
		};
		tc32::ReadMode const mode = tc32::TerrainReadMode(tf);
		if (mode == tc32::ReadMode::Skip) continue;
		add(terrain->Center_Coord(), terrain->Class,
			(mode == tc32::ReadMode::ShadowOnly) ? tc32::FRAME_SHADOWS_ONLY : tc32::FRAME_ALL);
	}
	Map.For_Each_Cell([&](CellClass const & cell) {
		if (cell.Overlay != OVERLAY_NONE) {
			OverlayTypeClass const * const type = OverlayTypes[cell.Overlay];
			bool const bridge_3d = has_models && (Suspension3D::Is_Deck(cell.CellID)
				|| Bridge3D::Is_Deck(cell) || NarrowBridge3D::Is_Deck(cell)
				|| NarrowBridge3D::Is_Span(cell) || LowBridge3D::Is_Drawn(cell));
			bool const tib_3d = has_models && type->IsTiberium
				&& Tiberium3D::Has_Field(cell.Tiberium_Type_Here());
			if (tc32::OverlayReadMode({ has_models, bridge_3d, tib_3d, is_editor }) != tc32::ReadMode::Skip) {
				ShapeSet const * const shape = static_cast<ShapeSet const *>(type->ImageData);
				if (add(cell.Center_Coord(), type, cell.OverlayData) && shape != nullptr) {
					add(cell.Center_Coord(), type, cell.OverlayData + shape->Get_Count() / 2);		// Its shadow.
				}
			}
		}
		if (cell.Smudge != SMUDGE_NONE) {
			add(cell.Center_Coord(), SmudgeTypes[cell.Smudge], cell.SmudgeData);
		}
	});
}


void HdPictures::Look_Ahead_Signs(double clock_sec)
{
	if (!Is_On() || Debug_Map || !GpuMesh_Available() || TacticalMap == nullptr || TacticalRect.Width <= 0 || TacticalRect.Height <= 0) {
		return;
	}
	if (SignSheet::Ahead_Full()) {
		return;
	}
	Point2D origin(0, 0);
	TacticalMap->Coord_To_Pixel(Coord(0, 0, 0), origin);
	StreamSched::CameraSnapshot const & cam = StreamSched::Global().Camera();
	Rect const & screen = Tactical_Screen_Rect();
	StreamSched::ViewRect const unzoomed = cam.Unzoomed1xView.Valid()
		? cam.Unzoomed1xView
		: StreamSched::Compute_Unzoomed_1x_Rect(-origin.X, -origin.Y, TacticalRect.Width, TacticalRect.Height, screen.Width, screen.Height);
	if (_SignAheadReset || _SignAheadRound.Is_Due(clock_sec, unzoomed.X, unzoomed.Y, unzoomed.Width, unzoomed.Height, false)) {
		_SignAheadReset = false;
		_SignAheadRound.Begin(clock_sec, unzoomed.X, unzoomed.Y, unzoomed.Width, unzoomed.Height);
		StreamSched::CameraSnapshot eval_cam = cam;
		if (!eval_cam.Unzoomed1xView.Valid()) {
			eval_cam.Unzoomed1xView = unzoomed;
			eval_cam.DrawnView = unzoomed;
		}
		for (int index = 0; index < Buildings.Count(); ++index) {
			BuildingClass const * const b = Buildings[index];
			if (b == nullptr || !b->IsActive || b->IsInLimbo || !b->IsDown) {
				continue;
			}
			bool has_panel = false;
			for (int const slot : { BANIM_ACTIVE_ONE, BANIM_ACTIVE_TWO, BANIM_ACTIVE_THREE, BANIM_ACTIVE_FOUR }) {
				if (b->Anims[slot] != nullptr && Is_Building_Sign_Panel(*b->Anims[slot], b)) {
					has_panel = true;
					break;
				}
			}
			if (!has_panel) {
				continue;
			}
			Point2D at(0, 0);
			TacticalMap->Coord_To_Pixel(b->PositionCoord, at);
			int const world_x = at.X - origin.X;
			int const world_y = at.Y - origin.Y;
			float const away = StreamSched::Velocity_Biased_Screens_Away(world_x, world_y, eval_cam);
			if (away <= ModelAhead::REACH) {
				_SignAheadRound.Add(index, b->Fetch_ID(), away, false, false);
			}
		}
		_SignAheadRound.Arrange();
	}
	_SignAheadRound.Go_On([](ModelAhead::Spot const & spot) {
		if (SignSheet::Ahead_Full()) {
			return(false);
		}
		BuildingClass const * const b = (spot.Index >= 0 && spot.Index < Buildings.Count()) ? Buildings[spot.Index] : nullptr;
		if (b == nullptr || b->Fetch_ID() != spot.Id || !b->IsActive || b->IsInLimbo || !b->IsDown || !Building3D::Stands_In(*b)) {
			return(true);
		}
		for (int const slot : { BANIM_ACTIVE_ONE, BANIM_ACTIVE_TWO, BANIM_ACTIVE_THREE, BANIM_ACTIVE_FOUR }) {
			AnimClass const * const anim = b->Anims[slot];
			if (anim == nullptr || !Is_Building_Sign_Panel(*anim, b)) {
				continue;
			}
			SignInterference::Playback play{};
			HdPictures::Shown const shown = SignPicture::Shown_Now(*anim, b, play);
			if (shown.Shape != nullptr) {
				SignSheet::Request_Ahead(shown.Shape, shown.First, shown.Last, spot.Away);
			}
		}
		return(true);
	});
}


bool HdPictures::Shown_View_Center(int & cx, int & cy, int & view_w, int & view_h)
{
	if (TacticalMap == nullptr || TacticalRect.Width <= 0 || TacticalRect.Height <= 0) {
		return(false);
	}
	float sx = 0.0f, sy = 0.0f, sw = 0.0f, sh = 0.0f;
	Camera_Zoom_Shown(sx, sy, sw, sh);
	if (sw <= 0.0f || sh <= 0.0f) {
		sx = float(TacticalRect.X);
		sy = float(TacticalRect.Y);
		sw = float(TacticalRect.Width);
		sh = float(TacticalRect.Height);
	}
	Point2D origin(0, 0);
	TacticalMap->Coord_To_Pixel(Coord(0, 0, 0), origin);
	cx = int(std::lround((sx - float(TacticalRect.X) + 0.5f * sw) - float(origin.X)));
	cy = int(std::lround((sy - float(TacticalRect.Y) + 0.5f * sh) - float(origin.Y)));
	view_w = std::max(1, int(std::lround(sw)));
	view_h = std::max(1, int(std::lround(sh)));
	return(true);
}


void HdPictures::Clear(void)
{
	_Theater = -1;
	_SignAheadReset = true;
	_SignPreloadStarted = false;
}
