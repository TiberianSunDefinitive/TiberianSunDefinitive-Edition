// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "mapsettings.h"
#include "liveplay.h"
#include "liveplayfield.h"
#include "liveplayground.h"
#include "liveplayobjects.h"
#include "liveplayview.h"

#include "_keyboar.h"
#include "_map.h"
#include "_rand.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "achievements.h"
#include "addon.h"
#include "aircraft.h"
#include "airctype.h"
#include "beacon.h"
#include "building.h"
#include "builtype.h"
#include "buildorder.h"
#include "ccfile.h"
#include "ccini.h"
#include "cell.h"
#include "classlist.h"
#include "conquer.h"
#include "dbgprint.h"
#include "dropmode.h"
#include "dsurface.h"
#include "enviro.h"
#include "event.h"
#include "flare.h"
#include "formtext.h"
#include "globals.h"
#include "goptions.h"
#include "gpushell.h"
#include "house.h"
#include "houstype.h"
#include "hud.h"
#include "ilocos.h"
#include "infantry.h"
#include "infatype.h"
#include "ion.h"
#include "keyboard.h"
#include "language/language.h"
#include "mapfile.h"
#include "maplive.h"
#include "mapname.h"
#include "mapobjects.h"
#include "mapsession.h"
#include "movie.h"
#include "msgbox.h"
#include "observerzoom.h"
#include "ordermode.h"
#include "overlayhost.h"
#include "overtype.h"
#include "profile.h"
#include "railtraffic.h"
#include "random.h"
#include "renderinterp.h"
#include "roadtraffic.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "shellholo.h"
#include "shelllogic.h"
#include "shellmapsave.h"
#include "shellmapsize.h"
#include "shellscore.h"
#include "shellscreen.h"
#include "sidebar.h"
#include "sidebarorder.h"
#include "spawner.h"
#include "spawnhouse.h"
#include "special.hh"
#include "surface.h"
#include "tactical.h"
#include "terrain.h"
#include "terrtype.h"
#include "tracker.h"
#include "unit.h"
#include "unittype.h"
#include "video.h"
#include "voc.h"
#include "vox.h"

#include "tube.hh"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

namespace LivePlay {

void Shot_Begin();
void Shot_Tick();

namespace {

// What a unit is up to, apart from its mission, its destination and its archive target.
auto Orders(FootClass & unit)
{
	return std::tie(unit.CurrentMission, unit.MissionQueue, unit.Status, unit.TarCom, unit.NearbyObject, unit.PatrolCell,
		unit.SuspendedMission, unit.SuspendedNavCom, unit.SuspendedTarCom, unit.NavQueue, unit.RouteQueue,
		unit.CurrentPath, unit.NextWaypoint, unit.WaypointOffsetCell, unit.WaypointTargetCell,
		unit.EscortGroupFrame, unit.EscortPost, unit.DefencePost, unit.GuardOrigin, unit.GuardChased,
		unit.IsHoldingHill, unit.HillPost, unit.ReverseCell, unit.Cloak,
		unit.BurstIndex, unit.IsBurstResetPending, unit.BurstResetTimer);
}


template<typename... T>
std::tuple<T...> Copied(std::tuple<T &...> const & orders)
{
	return orders;
}


// A unit as it stood before a change, so that Undo can put the same one back.
struct Spot {
	FootClass * Unit;
	Coord At;
	Dir256 Facing;
	DirType Turret;
	bool OnBridge;
	bool HeldProne;
	MissionType Mission;
	AbstractClass * Destination;
	AbstractClass * Archive;
	decltype(Copied(Orders(std::declval<FootClass &>()))) Rest;
};


// One step of live-only Undo (used mid-battle, on file-less random maps, and for unbound skirmish starting armies).
struct Change {
	Tool Did;
	std::vector<Spot> Units;
	std::uint64_t AfterMapRev = 0;
};


// What lay under the pointer when the tool in hand was used.
struct Press {
	Cell Ground;
	ObjectClass * Object;
	Point2D Screen;
};


// A type the palette offers. It is named by its RTTI and heap ID, for a return makes the types anew.
struct Model {
	RTTIType Kind = RTTI_NONE;
	int Id = -1;

	bool Valid() const noexcept { return Kind != RTTI_NONE && Id >= 0; }
	bool operator==(Model const &) const = default;
};


struct LiftedMapObject {
	MapObjects::ObjectRef Ref;
	ObjectClass * Live = nullptr;
	Cell From;
	TechnoTypeClass const * Type = nullptr;
	HouseClass * House = nullptr;
};


struct ListEntry {
	Model Item;
	bool GroupBreak = false;
};


struct SearchResult {
	int Tab = 0;
	int Kind = -1;
	Model Techno;
	Ground::CardInfo GroundCard;
	Objects::CardInfo FeatureCard;
};


struct SearchTextSnap {
	std::string Text;
	size_t Caret = 0;
	size_t Anchor = 0;
};


enum class SearchEditOp { NONE, INSERT, ERASE, OTHER };


struct Studio {
	Transport Control;
	Timeline Time;
	Hit Wish{};							// The button or key of the last pass. Hold_Tick carries it out, between two passes.
	std::optional<Press> Pressed;		// Likewise the last use of the tool in hand.
	std::optional<Point> Going;			// The moment to go back to, once a picture has said so.
	bool Arrived = false;				// It is loading or loaded, and its first picture is not drawn yet.
	Point2D UsedAt;						// Where the tool was used last, and for how long another click there is the second half of a
	ULONGLONG UsedUntil = 0;			// double click.
	Tool Using = Tool::ORDERS;
	Model Held;							// What the place tool sets down.
	bool Holding = false;
	int Tab = VEHICLE_TAB;				// 0 structures, 1 defences, 2 infantry, 3 vehicles & aircraft, 4 ground, 5 features.
	int Owner = -1;
	int Choice = -1;					// The side chosen last. It can be out of the battle for a while, until a return brings it back.
	int Page = 0;
	int Places = 9 * SidebarClass::GRID_COLUMNS;
	std::vector<int> Seats;
	std::vector<Model> Catalog;			// The types of the tab, invalid Model{} for a place left empty.
	std::vector<ListEntry> ListCatalog;	// The same types in list-view order without 3-column padding.
	bool ListView = false;				// Remembered in MAPEDIT.INI [Editor] SidebarList.
	bool SearchFocused = false;
	FormTextClass SearchEdit;
	std::vector<SearchTextSnap> SearchUndo;
	std::vector<SearchTextSnap> SearchRedo;
	SearchEditOp SearchLastOp = SearchEditOp::NONE;
	size_t SearchLastCaret = 0;
	std::vector<SearchResult> SearchResults;
	std::vector<SearchGroupSpec> SearchGroups;
	std::vector<SearchPageLayout> SearchPages;
	float SearchAvailH = SidebarCatalogMetrics::GRID_BOTTOM - 834.0f;
	int SearchPage = 0;
	std::uint64_t SearchRev = 1;
	bool SearchDirty = true;
	std::vector<FootClass *> Lifted;	// Live-only lifted units (unbound skirmish armies / mid-battle / random maps).
	std::vector<LiftedMapObject> LiftedMap;	// Bound map-file objects lifted by Move at Point::START.
	int LiftedStart = -1;				// Start waypoint 0..7 lifted by Move on Features tab.
	bool Once = false;					// The tool was taken up for the objects that were selected, and is done with them.
	std::vector<Change> Changes;
	char Message[112] = "";
	bool Warning = false;				// The message says why something did not work.
	ULONGLONG MessageUntil = 0;
	Hit Clicked{};						// The last button, and for how long another click on it is the second half of a double click.
	ULONGLONG ClickedUntil = 0;
	int Started = 0;					// The frame from which time runs.
	size_t Given = 0;					// How many orders waited when the battle came to the moment it stands on.
	std::optional<std::string> MapBytes;
	std::optional<std::string> LastGoodMapBytes;
	bool RestartDue = false;
	std::string RestartNote;
	int StartSeed = 0;
	Random2Class StartRandom{0};
	int StartLifeforms = -1;
	std::vector<std::string> StartComputerNames;
	MapSession::Request PickReq;
	bool PickPainting = false;
	bool PickPaintAdd = false;
	bool PickStroke = false;			// The drag has changed a cell, and the next ones join it.
	Cell PickLastCell = CELL_NONE;
	bool GroundDragRelease = false;
	bool GroundDragCancel = false;
	bool ObjectDragRelease = false;
	bool ObjectDragCancel = false;
	bool RestartFromProject = false;
	Action AfterRestart = Action::NONE;	// Carried out right after a GroundDirty restart (Play, Step, Mark).
	bool ReloadOnReset = false;
};

Studio State;
bool Requested = false;
bool Returnable = false;
bool RestoreShroud = false;
bool RestoreFog = false;
GameType RestoreSessionType = GAME_NORMAL;
GameOptionsType RestoreOptions{};
DiffType RestoreCampaignDifficulty = DIFF_NORMAL;
DiffType RestoreCampaignCDifficulty = DIFF_NORMAL;
AddonType RestoreAddon = ADDON_BASE_GAME;
bool RestoreFirestorm = false;
EnvironmentClass RestoreEnvironment;
bool RestoreSpecialShroud = false;


ULONGLONG Now_Ms()
{
	return GetTickCount64();
}


template<typename... T>
void Say(char const * format, T... values)
{
	std::snprintf(State.Message, sizeof(State.Message), format, values...);
	State.MessageUntil = Now_Ms() + 5000;
	State.Warning = false;
}


template<typename... T>
void Refuse(char const * format, T... values)
{
	Say(format, values...);
	State.Warning = true;
	Sound_Effect(Rule->ScoldSound);
}


SessionCheck Session_Check(bool observing)
{
	return {Session.Type == GAME_SKIRMISH || Session.Type == GAME_NORMAL, Session.IsWDT, Spawner_Is_Requested() || Spawner_Is_Active(),
		Session.Record != 0, Session.Play != 0, Session.LoadGame != 0, observing};
}


HouseClass * Owner()
{
	if (State.Owner < 0 || State.Owner >= Houses.Count()) return nullptr;
	HouseClass * house = Houses[State.Owner];
	if (!house || !house->Class || house->IsObserver || house->IsDefeated) return nullptr;
	if (Session.Type != GAME_NORMAL) {
		bool const passive = Compare_NoCase(house->Class->Name(), "Neutral") == 0
			|| Compare_NoCase(house->Class->Name(), "Special") == 0;
		if (!passive && (!house->Class->IsMultiplay || house->Class->IsMultiplayPassive)) return nullptr;
	}
	return house;
}


void Find_Seats()
{
	State.Seats.clear();
	std::vector<int> passive_seats;
	for (int i = 0; i < Houses.Count(); ++i) {
		State.Owner = i;
		HouseClass * const h = Owner();
		if (!h) continue;
		if (Session.Type != GAME_NORMAL && Objects::Is_Passive_House(h)) passive_seats.push_back(i);
		else State.Seats.push_back(i);
	}
	for (int seat : passive_seats) State.Seats.push_back(seat);

	State.Owner = -1;
	for (int seat : State.Seats) {
		if (State.Owner < 0 || Houses[seat] == PlayerPtr) State.Owner = seat;
		if (seat == State.Choice) {
			State.Owner = seat;
			break;
		}
	}
}


TechnoTypeClass const * Type(Model const & model)
{
	if (model.Id < 0) return nullptr;
	switch (model.Kind) {
	case RTTI_BUILDINGTYPE: return model.Id < BuildingTypes.Count() ? BuildingTypes[model.Id] : nullptr;
	case RTTI_INFANTRYTYPE: return model.Id < InfantryTypes.Count() ? InfantryTypes[model.Id] : nullptr;
	case RTTI_UNITTYPE: return model.Id < UnitTypes.Count() ? UnitTypes[model.Id] : nullptr;
	case RTTI_AIRCRAFTTYPE: return model.Id < AircraftTypes.Count() ? AircraftTypes[model.Id] : nullptr;
	default: return nullptr;
	}
}


bool Listed_Building(BuildingTypeClass const & b)
{
	bool const is_upgrade = !b.PowersUpBuilding.empty();
	if ((!is_upgrade && b.MaxStrength <= 0) || b.IsInvisible || b.IsLaserFence) return false;
	if (is_upgrade && b.Level < 0) return false;
	if (b.ToOverlay != nullptr || b.ToTile != nullptr) return false;
	if (!b.Name() || !b.Name()[0] || !b.Full_Name() || !b.Full_Name()[0]) return false;
	if (b.IsInvisibleInGame) return b.LightIntensity != 0;
	return b.Get_Image_Data() != nullptr || b.CameoFilename[0] != '\0';
}


bool Is_Civilian_Building(BuildingTypeClass const & b)
{
	if (b.IsTechBuilding || b.IsBridgeRepairHut || (b.IsInvisibleInGame && b.LightIntensity != 0)) return true;
	unsigned const ownable = static_cast<unsigned>(b.Get_Ownable());
	return ownable == 0u;
}


bool Listed_Infantry(InfantryTypeClass const & inf)
{
	if (inf.MaxStrength <= 0 || inf.IsInvisible || inf.IsTrain || inf.IsSpawned) return false;
	if (!inf.Name() || !inf.Name()[0] || !inf.Full_Name() || !inf.Full_Name()[0]) return false;
	if (inf.IsCivilian || inf.Category == CATEGORY_CIVILIAN) return true;
	return inf.IsSelectable && !inf.IsInsignificant;
}


bool Listed_Unit(UnitTypeClass const & u)
{
	if (u.MaxStrength <= 0 || u.IsInvisible || u.IsTrain || u.IsSpawned) return false;
	if (!u.Name() || !u.Name()[0] || !u.Full_Name() || !u.Full_Name()[0]) return false;
	if (Compare_NoCase(u.Name(), "HORV") == 0) return false;
	if (u.Category == CATEGORY_CIVILIAN && u.IsSelectable) return true;
	return u.IsSelectable && !u.IsInsignificant;
}


bool Listed_Aircraft(AircraftTypeClass const & a)
{
	if (a.MaxStrength <= 0 || !a.IsSelectable || a.IsInvisible || a.IsSpawned || a.IsInsignificant) return false;
	if (!a.IsLandable || a.IsMissileSpawn) return false;
	if (!a.Name() || !a.Name()[0] || !a.Full_Name() || !a.Full_Name()[0]) return false;
	return true;
}


bool Listed(TechnoTypeClass const & type)
{
	switch (type.RTTI) {
	case RTTI_BUILDINGTYPE: return Listed_Building(static_cast<BuildingTypeClass const &>(type));
	case RTTI_INFANTRYTYPE: return Listed_Infantry(static_cast<InfantryTypeClass const &>(type));
	case RTTI_UNITTYPE: return Listed_Unit(static_cast<UnitTypeClass const &>(type));
	case RTTI_AIRCRAFTTYPE: return Listed_Aircraft(static_cast<AircraftTypeClass const &>(type));
	default: return false;
	}
}


// Lists the types of a techno tab (0..3) in the order of the build sidebar.
// Tabs 0/1 split Buildings via SidebarClass::Is_Defense_Building. Tab 3 puts Aircraft on its own aligned row.
// Selecting Neutral or Special puts civilian buildings/units/infantry first.
void Build_Techno_Tab(int tab, std::vector<Model> & grid, std::vector<ListEntry> * flat)
{
	grid.clear();
	if (flat) flat->clear();
	if (tab == GROUND_TAB || tab == FEATURES_TAB) return;

	HouseClass const * const house = Owner();
	bool const passive = Objects::Is_Passive_House(house);
	bool const mission = Session.Type == GAME_NORMAL;
	unsigned mission_owners = 0;
	if (mission && !passive) {
		for (int seat : State.Seats) {
			HouseClass const * const h = Houses[seat];
			if (!h) continue;
			if (h->ActLike >= 0 && h->ActLike < 32) mission_owners |= 1u << h->ActLike;
			if (h->Class && h->Class->House >= 0 && h->Class->House < 32) mission_owners |= 1u << h->Class->House;
		}
	}
	unsigned side_mask = (!passive && house && house->ActLike >= 0 && house->ActLike < 32) ? (1u << house->ActLike) : 0u;
	if (!passive && mission && house && house->Class && house->Class->House >= 0 && house->Class->House < 32) {
		side_mask |= 1u << house->Class->House;
	}

	auto append_aligned = [&](std::vector<std::pair<BuildOrder::Key, Model>> & list) {
		if (list.empty()) return;
		std::stable_sort(list.begin(), list.end(), [](auto const & a, auto const & b) {return BuildOrder::Less(a.first, b.first);});
		while (grid.size() % SidebarClass::GRID_COLUMNS) grid.push_back(Model{});
		bool first_in_group = flat && !flat->empty();
		for (auto const & entry : list) {
			grid.push_back(entry.second);
			if (flat) {
				flat->push_back({entry.second, first_in_group});
				first_in_group = false;
			}
		}
	};

	if (tab == STRUCTURES_TAB || tab == DEFENCES_TAB) {
		bool const want_def = (tab == DEFENCES_TAB);
		std::vector<std::pair<BuildOrder::Key, Model>> own, others, civs;
		for (int i = 0; i < BuildingTypes.Count(); ++i) {
			BuildingTypeClass const * const b = BuildingTypes[i];
			if (!b || !Listed_Building(*b)) continue;
			if (SidebarClass::Is_Defense_Building(i) != want_def) continue;
			Model const m{RTTI_BUILDINGTYPE, i};
			if (Is_Civilian_Building(*b)) {
				civs.push_back({Sidebar_Order_Key(b), m});
				continue;
			}
			unsigned const ownable = static_cast<unsigned>(b->Get_Ownable());
			bool const mine = house && !passive && (ownable & side_mask) != 0;
			(mine ? own : others).push_back({Sidebar_Order_Key(b), m});
		}
		if (passive) {
			append_aligned(civs);
			append_aligned(own);
			append_aligned(others);
		} else {
			append_aligned(own);
			append_aligned(others);
			append_aligned(civs);
		}
		return;
	}

	if (tab == INFANTRY_TAB) {
		std::vector<std::pair<BuildOrder::Key, Model>> own, others, civs;
		for (int i = 0; i < InfantryTypes.Count(); ++i) {
			InfantryTypeClass const * const inf = InfantryTypes[i];
			if (!inf || !Listed_Infantry(*inf)) continue;
			Model const m{RTTI_INFANTRYTYPE, i};
			bool const is_civ = inf->IsCivilian || inf->Category == CATEGORY_CIVILIAN || inf->Level < 0;
			if (is_civ) {
				civs.push_back({Sidebar_Order_Key(inf), m});
				continue;
			}
			unsigned const ownable = static_cast<unsigned>(inf->Get_Ownable());
			if (mission && !passive && mission_owners && !(ownable & mission_owners)) continue;
			bool const mine = house && !passive && (ownable & side_mask) != 0;
			(mine ? own : others).push_back({Sidebar_Order_Key(inf), m});
		}
		if (passive) {
			append_aligned(civs);
			append_aligned(own);
			append_aligned(others);
		} else {
			append_aligned(own);
			append_aligned(others);
			append_aligned(civs);
		}
		return;
	}

	// Tab 3 (Vehicles and aircraft): vehicles first, then aircraft starting on its own aligned row.
	std::vector<std::pair<BuildOrder::Key, Model>> own_veh, other_veh, civ_veh;
	for (int i = 0; i < UnitTypes.Count(); ++i) {
		UnitTypeClass const * const u = UnitTypes[i];
		if (!u || !Listed_Unit(*u)) continue;
		Model const m{RTTI_UNITTYPE, i};
		bool const is_civ = u->Category == CATEGORY_CIVILIAN || u->Level < 0;
		if (is_civ) {
			civ_veh.push_back({Sidebar_Order_Key(u), m});
			continue;
		}
		unsigned const ownable = static_cast<unsigned>(u->Get_Ownable());
		if (mission && !passive && mission_owners && !(ownable & mission_owners)) continue;
		bool const mine = house && !passive && (ownable & side_mask) != 0;
		(mine ? own_veh : other_veh).push_back({Sidebar_Order_Key(u), m});
	}
	if (passive) {
		append_aligned(civ_veh);
		append_aligned(own_veh);
		append_aligned(other_veh);
	} else {
		append_aligned(own_veh);
		append_aligned(other_veh);
		append_aligned(civ_veh);
	}

	std::vector<std::pair<BuildOrder::Key, Model>> own_air, other_air;
	for (int i = 0; i < AircraftTypes.Count(); ++i) {
		AircraftTypeClass const * const a = AircraftTypes[i];
		if (!a || !Listed_Aircraft(*a)) continue;
		Model const m{RTTI_AIRCRAFTTYPE, i};
		unsigned const ownable = static_cast<unsigned>(a->Get_Ownable());
		bool const mine = house && !passive && (ownable & side_mask) != 0;
		(mine ? own_air : other_air).push_back({Sidebar_Order_Key(a), m});
	}
	append_aligned(own_air);
	append_aligned(other_air);
}


void Catalog()
{
	Build_Techno_Tab(State.Tab, State.Catalog, &State.ListCatalog);
}


bool Load_List_View_Setting()
{
	INIClass ini;
	if (!Profiles.Load_Live_Play(ini)) return false;
	return ini.Get_Bool("Editor", "SidebarList", false);
}


void Save_List_View_Setting(bool on)
{
	INIClass ini;
	Profiles.Load_Live_Play(ini);
	ini.Put_Bool("Editor", "SidebarList", on);
	Profiles.Save_Live_Play(ini);
}


bool Search_Clipboard(bool write, std::string & utf8)
{
	constexpr size_t LIMIT = 4096;
	if (write) {
		if (utf8.empty() || !OpenClipboard(MainWindow)) return false;
		bool done = false;
		int const wlen = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0);
		if (wlen > 0) {
			HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (size_t(wlen) + 1u) * sizeof(wchar_t));
			if (mem != nullptr) {
				wchar_t * dst = static_cast<wchar_t *>(GlobalLock(mem));
				if (dst != nullptr) {
					MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), dst, wlen);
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
			size_t const max_units = std::min<size_t>(GlobalSize(data) / sizeof(wchar_t), LIMIT);
			size_t const wlen = wcsnlen(src, max_units);
			if (wlen > 0) {
				int const u8len = WideCharToMultiByte(CP_UTF8, 0, src, int(wlen), nullptr, 0, nullptr, nullptr);
				if (u8len > 0) {
					utf8.resize(size_t(u8len));
					WideCharToMultiByte(CP_UTF8, 0, src, int(wlen), &utf8[0], u8len, nullptr, nullptr);
				}
			}
			GlobalUnlock(data);
		}
	}
	CloseClipboard();
	return !utf8.empty();
}


void Repaginate_Search()
{
	State.SearchPages = Paginate_Search_Results(State.SearchGroups, State.SearchAvailH, State.ListView);
	if (State.SearchPages.empty()) State.SearchPages.push_back({});
	State.SearchPage = std::clamp(State.SearchPage, 0, int(State.SearchPages.size()) - 1);
}


void Rebuild_Search()
{
	State.SearchDirty = false;
	State.SearchResults.clear();
	State.SearchGroups.clear();

	std::string const & query = State.SearchEdit.Text();
	if (!Has_Search_Query(query)) {
		State.SearchPages.assign(1, {});
		State.SearchPage = 0;
		return;
	}

	bool const has_file = MapSession::Is_Open();
	std::array<int, EDITOR_TAB_COUNT> const order = Search_Tab_Order(State.Tab);
	std::vector<Model> grid;
	std::vector<ListEntry> flat;
	for (int tab : order) {
		int const first = int(State.SearchResults.size());
		if (tab < GROUND_TAB) {
			Build_Techno_Tab(tab, grid, &flat);
			for (ListEntry const & le : flat) {
				TechnoTypeClass const * const t = Type(le.Item);
				if (!t) continue;
				if (!Form_Filter_Match(t->Full_Name(), t->Name(), query)) continue;
				SearchResult res;
				res.Tab = tab;
				res.Techno = le.Item;
				State.SearchResults.push_back(std::move(res));
			}
		} else if (tab == GROUND_TAB && has_file) {
			std::vector<Ground::CardInfo> cards;
			for (int k = 0; k < Ground::Kind_Count(); ++k) {
				Ground::Cards_For_Kind(k, cards);
				for (Ground::CardInfo const & c : cards) {
					if (c.Kind == Ground::CardKind::MAP_SIZE) continue;
					std::string const id = Ground::Card_Internal_Id(c);
					if (!Form_Filter_Match(c.Name, id, query)) continue;
					SearchResult res;
					res.Tab = GROUND_TAB;
					res.Kind = k;
					res.GroundCard = c;
					State.SearchResults.push_back(std::move(res));
				}
			}
		} else if (tab == FEATURES_TAB && has_file) {
			std::vector<Objects::CardInfo> cards;
			for (int k = 0; k < Objects::Kind_Count(); ++k) {
				Objects::Cards_For_Kind(k, cards);
				for (Objects::CardInfo const & c : cards) {
					std::string const id = Objects::Card_Internal_Id(c);
					if (!Form_Filter_Match(c.Name, id, query)) continue;
					SearchResult res;
					res.Tab = FEATURES_TAB;
					res.Kind = k;
					res.FeatureCard = c;
					State.SearchResults.push_back(std::move(res));
				}
			}
		}
		int const added = int(State.SearchResults.size()) - first;
		if (added > 0) {
			State.SearchGroups.push_back({tab, first, added});
		}
	}
	Repaginate_Search();
}


void Ensure_Search_Built()
{
	if (State.SearchDirty) Rebuild_Search();
}


void On_Search_Text_Changed()
{
	State.SearchPage = 0;
	State.SearchDirty = true;
	Rebuild_Search();
	++State.SearchRev;
	Map.Flag_To_Redraw();
}


void Record_Search_Undo(SearchEditOp op)
{
	if (op == SearchEditOp::OTHER || op != State.SearchLastOp
		|| State.SearchEdit.Caret_Pos() != State.SearchLastCaret || State.SearchUndo.empty()) {
		if (State.SearchUndo.size() >= 64) State.SearchUndo.erase(State.SearchUndo.begin());
		State.SearchUndo.push_back({State.SearchEdit.Text(), State.SearchEdit.Caret_Pos(), State.SearchEdit.Anchor_Pos()});
		State.SearchRedo.clear();
	}
}


void Finish_Search_Undo(SearchEditOp op)
{
	State.SearchLastOp = op;
	State.SearchLastCaret = State.SearchEdit.Caret_Pos();
}


void Apply_Search_Snap(SearchTextSnap const & snap)
{
	State.SearchEdit.Set(snap.Text);
	State.SearchEdit.Set_Caret(snap.Anchor, false);
	State.SearchEdit.Set_Caret(snap.Caret, true);
	State.SearchLastOp = SearchEditOp::NONE;
	State.SearchLastCaret = State.SearchEdit.Caret_Pos();
	On_Search_Text_Changed();
}


void Undo_Search_Text()
{
	if (State.SearchUndo.empty()) return;
	if (State.SearchRedo.size() >= 64) State.SearchRedo.erase(State.SearchRedo.begin());
	State.SearchRedo.push_back({State.SearchEdit.Text(), State.SearchEdit.Caret_Pos(), State.SearchEdit.Anchor_Pos()});
	SearchTextSnap const snap = std::move(State.SearchUndo.back());
	State.SearchUndo.pop_back();
	Apply_Search_Snap(snap);
}


void Redo_Search_Text()
{
	if (State.SearchRedo.empty()) return;
	if (State.SearchUndo.size() >= 64) State.SearchUndo.erase(State.SearchUndo.begin());
	State.SearchUndo.push_back({State.SearchEdit.Text(), State.SearchEdit.Caret_Pos(), State.SearchEdit.Anchor_Pos()});
	SearchTextSnap const snap = std::move(State.SearchRedo.back());
	State.SearchRedo.pop_back();
	Apply_Search_Snap(snap);
}


void Turn_To(int page)
{
	State.Page = std::clamp(page, 0, Palette_Pages() - 1);
}


bool Panel_Visible()
{
	return Active() && ScenarioActive && TacticalMap && SpecialDialog == SDLG_NONE;
}


// Ends what waits for a click on the map: a support power, a building, a beacon or an order mode, and the sidebar's modes.
void End_Click_Modes()
{
	Beacon_Cancel_Placement();
	Drop_LZ_Cancel();
	Flare::Cancel_Placement();
	Order_Mode_Cancel();
	Map.Cancel_Pending_Placement();
	Map.Repair_Mode_Control(0);
	Map.Sell_Mode_Control(0);
	Map.Power_Mode_Control(0);
	Map.Waypoint_Mode_Control(0);
	Map.IsTargettingMode = SUPER_NONE;
}


void Clear_Tool()
{
	if (State.Using == Tool::PICK) {
		State.PickReq = {};
		State.PickPainting = false;
		State.PickLastCell = CELL_NONE;
		Clear_Pick_Overlay();
	}
	if (State.Using == Tool::GROUND) {
		Ground::Clear_Tool();
	}
	if (State.Using == Tool::FEATURE) {
		Objects::Clear_Tool();
	}
	State.GroundDragRelease = false;
	State.GroundDragCancel = false;
	State.ObjectDragRelease = false;
	State.ObjectDragCancel = false;
	State.Using = Tool::ORDERS;
	State.Held = {};
	State.Lifted.clear();
	State.LiftedMap.clear();
	State.LiftedStart = -1;
	State.Once = false;
	State.Message[0] = 0;
}


bool On_Ground_Tab()
{
	return State.Tab == GROUND_TAB;
}


bool On_Features_Tab()
{
	return State.Tab == FEATURES_TAB;
}


bool On_Building_Tab()
{
	return State.Tab == STRUCTURES_TAB || State.Tab == DEFENCES_TAB;
}


bool On_Building_Context()
{
	return On_Building_Tab() || (State.Using == Tool::PLACE && State.Held.Kind == RTTI_BUILDINGTYPE);
}


bool Can_Edit_Ground_Now()
{
	return Can_Edit_Ground(State.Control.State, State.Time, MapSession::Is_Open());
}


bool Scripting_Pending()
{
	return MapSession::Is_Ahead_Of_Battle() && !(State.Time.Stands_On(Point::START) && MapSession::Is_Ground_Dirty());
}


void Freeze()
{
	if (!State.Holding) {
		RenderInterp::Pause_At_Tick();
		State.Holding = true;
		End_Click_Modes();			// The buttons that would end them make room for the editor's.
		int const side = State.Owner;
		Find_Seats();
		if (State.Owner != side) {	// Beaten since. What is in hand was meant for it.
			Clear_Tool();
			Catalog();
			State.SearchDirty = true;
			Turn_To(0);
		}
		Map.Credits.AI(true);		// The readout counts up with the ticks and would stop on its way.
	}
	Scen->ElapsedTimer.Stop();		// In every pass, for closing the options menu starts it again.
}


void Release()
{
	if (State.Holding) {
		RenderInterp::Resume();
		if (ScenarioActive && Scen) {
			Scen->ElapsedTimer.Start();
			IgnoreInput = Scen->IsInputLocked || (TacticalMap && TacticalMap->ZoomFactor != 1.0);
		}
		State.Holding = false;
	}
}


// Forgets the clicks and drags of a battle that is no longer on the map.
void Clear_Input()
{
	Keyboard->Clear();
	Map.Abort_Drag_Select();
	Hud_Wheel_Close();
	Map.Cancel_Pending_Placement();	// A save does not hold the outline of a building in hand.
}


// The units the tools may change: those that stand on their cell and are not in the middle of something. One that leaps
// or is thrown counts as on the ground, and only its locomotor tells.
FootClass * Editable(ObjectClass * object)
{
	if (!object || !object->IsActive || object->IsInLimbo || object->Strength <= 0) return nullptr;
	if (object->RTTI != RTTI_UNIT && object->RTTI != RTTI_INFANTRY) return nullptr;
	auto * unit = static_cast<FootClass *>(object);
	if (unit->TClass->IsTrain || unit->In_Which_Layer() != LAYER_GROUND || unit->CurrentTube >= TUBE_FIRST || unit->IsFalling) return nullptr;
	if (unit->RTTI == RTTI_UNIT) {
		int const uid = unit->Fetch_ID();
		if (RoadTraffic::Is_Managed_Unit(uid) || RailTraffic::Is_Managed_Unit(uid)) return nullptr;
	} else if (unit->RTTI == RTTI_INFANTRY && RoadTraffic::Is_Managed_Infantry(unit->Fetch_ID())) {
		return nullptr;
	}
	if (unit->IsTethered || unit->IsDeploying || unit->IsUnloading) return nullptr;
	if (unit->RTTI == RTTI_UNIT && static_cast<UnitClass *>(unit)->IsDumping) return nullptr;
	IPersistPtr way(unit->Locomotion);
	CLSID id;
	if (!way || FAILED(way->GetClassID(&id))) return nullptr;
	return id == CLSID_LeapLocomotion || id == CLSID_KnockbackLocomotion || id == CLSID_BallisticLocomotion ? nullptr : unit;
}


std::vector<FootClass *> Selection()
{
	std::vector<FootClass *> units;
	for (int i = 0; i < CurrentObject.Count(); ++i) {
		if (FootClass * unit = Editable(CurrentObject[i])) units.push_back(unit);
	}
	return units;
}


void Select(std::vector<FootClass *> const & units)
{
	bool const voice = std::exchange(AllowVoice, false);
	Unselect_All();
	for (FootClass * unit : units) unit->Select();
	AllowVoice = voice;
}


// Puts the tool away if it was taken up for the lifted objects alone. Otherwise it stays in hand for the next one.
void Let_Go()
{
	State.Lifted.clear();
	State.LiftedMap.clear();
	State.LiftedStart = -1;
	if (State.Once) Clear_Tool();
}


bool Is_Lifted(ObjectClass const * object)
{
	return std::find(State.Lifted.begin(), State.Lifted.end(), object) != State.Lifted.end();
}


bool Valid_Cell(Cell const & cell)
{
	return cell != CELL_NONE && Map.In_Radar(cell) && Map.In_Local_Radar(cell);
}


// Is there room in the cell for one more unit of the type? The lifted units will have left the cells they stand in,
// and the first of them will stand in the cells of the plan.
bool Open_Cell(Cell const & cell, TechnoTypeClass const & type, HouseClass const * house, std::vector<Cell> const & plan = {})
{
	if (!Valid_Cell(cell)) return false;
	CellClass const & here = Map[cell];
	// A unit allowed to crush or destroy a wall in motion still needs open ground to spawn.
	if (here.Overlay != OVERLAY_NONE && OverlayTypes[here.Overlay] && OverlayTypes[here.Overlay]->IsWall) return false;
	if (here.IsUnderBridge || here.Is_Overlay_Bridge() || here.Is_Overlay_Low_Bridge() || here.Is_Overlay_Rail_Bridge()) return false;
	if (here.Cell_Building() || here.Cell_Solid_Terrain()) return false;

	// A soldier holds one of three places in a cell and a vehicle all of it. A unit on its way holds where it is going too.
	bool const infantry = type.RTTI == RTTI_INFANTRYTYPE;
	int soldiers = 0;
	for (int place = 2; place <= 4; ++place) soldiers += !here.Is_Spot_Free(place);
	bool vehicle = here.Flag.Occupy.Vehicle;
	for (ObjectClass * object = here.Cell_Occupier(); object; object = object->Next) {
		if (!object->Is_Techno()) continue;
		bool const soldier = object->RTTI == RTTI_INFANTRY;
		if (Is_Lifted(object)) {
			if (soldier) --soldiers;
			else vehicle = false;
		} else if (!infantry || !soldier || !object->Owner_HouseClass()->Is_Ally(house)) {
			return false;
		}
	}
	for (size_t i = 0; i < plan.size(); ++i) {
		if (plan[i] != cell) continue;
		if (State.Lifted[i]->RTTI == RTTI_INFANTRY) ++soldiers;
		else vehicle = true;
	}
	if (vehicle || soldiers >= (infantry ? 3 : 1)) return false;
	return type.Speed == SPEED_WINGED ? here.Is_Clear_To_Move(SPEED_FOOT, true, true)
		: here.Is_Clear_To_Move(type.Speed, true, true, -1, type.MZone);
}


// The cells the lifted units would get with the first of them set down in the given one. The group keeps its shape,
// and a unit whose place is taken gets the nearest open cell. Empty if there is not room for all of them.
std::vector<Cell> Plan(Cell const & to)
{
	if (!Valid_Cell(to)) return {};
	std::vector<Cell> plan;
	Cell const from = State.Lifted.front()->PositionCoord.As_Cell();
	for (FootClass const * unit : State.Lifted) {
		Cell const at = unit->PositionCoord.As_Cell();
		size_t const placed = plan.size();
		int const reach = placed ? 4 : 0;
		for (int ring = 0; ring <= reach && plan.size() == placed; ++ring) {
			for (int y = -ring; y <= ring && plan.size() == placed; ++y) {
				for (int x = -ring; x <= ring; ++x) {
					if (std::max(std::abs(x), std::abs(y)) != ring) continue;
					Cell const cell(to.X + at.X - from.X + x, to.Y + at.Y - from.Y + y);
					if (!Open_Cell(cell, *unit->TClass, unit->House, plan)) continue;
					plan.push_back(cell);
					break;
				}
			}
		}
		if (plan.size() == placed) return {};
	}
	return plan;
}


Spot Note(FootClass & unit)
{
	return {&unit, unit.PositionCoord, unit.PrimaryFacing.Current().As_Dir256(), unit.SecondaryFacing.Current(), unit.IsOnBridge,
		unit.RTTI == RTTI_INFANTRY && static_cast<InfantryClass &>(unit).IsHoldingProne,
		unit.Get_Mission(), unit.NavCom, unit.ArchiveTarget, Copied(Orders(unit))};
}


// Takes a unit off the map without telling its team, its transport or anybody else, for Undo can put it back.
// Settle_Changes tells them.
void Take_Off(FootClass & unit)
{
	TeamClass * const team = std::exchange(unit.Team, nullptr);
	RadioClass * const contact = unit.Contact_With_Whom();
	unit.Radio_Off();
	Returnable = true;
	unit.Limbo();
	Returnable = false;
	unit.Team = team;
	unit.Set_Radio_Contact(contact);
}


// Puts a unit on the map with a new locomotor, for a walker's old one would finish its last step across the whole
// map. A place it already stood in is given back even where the rules would now refuse it.
bool Put_Down(FootClass & unit, Coord const & at, Dir256 facing, bool bridge, bool known)
{
	unit.Locomotion = Create_Locomotor(unit.TClass->Locomotor);
	unit.Locomotion->Link_To_Object(&unit);
	unit.IsOccupyingCell = true;	// A vehicle on the roll had let go of its cell, and only its old locomotor would claim one again.
	unit.IsOnBridge = bridge;
	TeamClass * const team = std::exchange(unit.Team, nullptr);		// The first order is that of a unit of its own.
	if (known) ++ScenarioInit;
	bool const ok = unit.Unlimbo(at, facing);
	if (known) --ScenarioInit;
	unit.Team = team;
	if (ok) {
		RenderInterp::Forget(&unit);
		unit.Update_Radar_Position();
	}
	return ok;
}


// Makes a unit off the map forget its orders and the posts it would go back to. Without a mission it takes up the one
// of a new unit when it is put down.
void Forget_Orders(FootClass & unit)
{
	unit.Set_Mission(MISSION_NONE);
	unit.Status = 0;
	unit.PatrolCell = nullptr;
	unit.NavQueue.Clear();
	unit.RouteQueue.Clear();
	unit.CurrentPath = PATH_NONE;
	unit.NextWaypoint = 0;
	unit.WaypointOffsetCell = unit.WaypointTargetCell = Cell(0, 0);
	unit.EscortGroupFrame = -1;
	unit.EscortPost = unit.DefencePost = unit.GuardOrigin = Cell(0, 0);
	unit.GuardChased = false;
	unit.SuspendedMission = MISSION_NONE;
	unit.SuspendedNavCom = unit.SuspendedTarCom = nullptr;
	unit.ArchiveTarget = nullptr;
	unit.NearbyObject = nullptr;
	unit.NavCom = nullptr;			// Assign_Destination would send away whoever waits to board.
	unit.Assign_Target(nullptr);
}


// An order tied to no place and no target. A unit set down elsewhere goes on with it; any other ends with the move.
bool Is_Standing(MissionType mission)
{
	return mission == MISSION_GUARD || mission == MISSION_GUARD_AREA || mission == MISSION_HUNT || mission == MISSION_AMBUSH
		|| mission == MISSION_SLEEP || mission == MISSION_STICKY || mission == MISSION_HARMLESS || mission == MISSION_HARVEST;
}


// Leaves without a kill or a loss being recorded. Process_Deferred_Deletion has to follow.
void Take_Away(FootClass & unit)
{
	unit.Stun();
	unit.Delete_Me();
}


// Before time moves or a moment is kept: the units taken away are gone for good, those moved have left their team and
// whoever waited for them, and Undo starts afresh.
void Settle_Changes()
{
	for (Change const & change : State.Changes) {
		for (Spot const & spot : change.Units) {
			if (change.Did != Tool::MOVE || spot.Unit->IsInLimbo) continue;
			spot.Unit->Transmit_Message(RADIO_OVER_OUT);
			spot.Unit->Remove_From_Team();
		}
	}
	for (Change const & change : State.Changes) {
		for (Spot const & spot : change.Units) if (spot.Unit->IsInLimbo && spot.Unit->IsActive) Take_Away(*spot.Unit);
	}
	State.Changes.clear();
	Process_Deferred_Deletion();
}


// Where a unit is put back. One on its way stood between two places, and its new locomotor needs to start from one.
Coord Place_Of(Spot const & spot)
{
	CellClass const & cell = Map[spot.At];
	if (spot.Unit->RTTI == RTTI_INFANTRY) {
		Coord const place = cell.Closest_Free_Spot(spot.At, false, spot.OnBridge);
		return place == COORD_NONE ? spot.At : place;
	}
	Coord middle = cell.Cell_Coord();
	if (spot.OnBridge) middle.Z += BRIDGE_LEPTON_HEIGHT;
	return middle;
}


// Puts the units of a change back where they stood, with the orders they had.
void Bring_Back(Change const & change)
{
	std::vector<FootClass *> units;
	for (Spot const & spot : change.Units) Take_Off(*spot.Unit);
	for (Spot const & spot : change.Units) {
		FootClass & unit = *spot.Unit;
		Forget_Orders(unit);
		if (Put_Down(unit, Place_Of(spot), spot.Facing, spot.OnBridge, true)) units.push_back(&unit);
		else Take_Away(unit);		// A flood or an animal's habitat refuses it even so.
	}
	for (Spot const & spot : change.Units) {
		FootClass & unit = *spot.Unit;
		if (unit.IsInLimbo) continue;
		if (unit.RTTI == RTTI_UNIT) unit.SecondaryFacing.Set(spot.Turret);
		else static_cast<InfantryClass &>(unit).IsHoldingProne = spot.HeldProne;
		unit.Set_Mission(spot.Mission);
		if (spot.Destination) unit.Assign_Destination(spot.Destination, false);
		Orders(unit) = spot.Rest;
		unit.ArchiveTarget = spot.Archive;
	}
	if (units.size() < change.Units.size()) Settle_Changes();	// Earlier changes can name the unit that is gone.
	Select(units);
	Say(units.size() == 1 ? "%d unit back in place." : "%d units back in place.", int(units.size()));
}


void Place(Cell const & cell)
{
	TechnoTypeClass const * const type = Type(State.Held);
	HouseClass * const house = Owner();
	if (!type || !house) return;
	if (Can_Edit_Ground_Now()) {
		std::string msg;
		if (Objects::Place_Techno(type, house, cell, msg)) {
			if (!msg.empty()) Say("%s", msg.c_str());
			else State.Message[0] = 0;
		} else if (!msg.empty()) {
			Refuse("%s", msg.c_str());
		}
		return;
	}
	if (type->RTTI != RTTI_UNITTYPE && type->RTTI != RTTI_INFANTRYTYPE) {
		Refuse("%s", Ground_Blocked_Reason(State.Control.State, State.Time, MapSession::Is_Open()));
		return;
	}
	if (!Open_Cell(cell, *type, house)) {
		Refuse("Blocked. Choose open ground.");
		return;
	}

	// Unlimbo gives the unit its first order: guard, area guard for the computer's, harvesting.
	auto * unit = static_cast<FootClass *>(type->Create_One_Of(house));
	if (!unit || !unit->Unlimbo(Map[cell].Cell_Coord(), house == PlayerPtr ? DIR_SE : DIR_NW)) {
		delete unit;
		Refuse("%s cannot stand here.", type->Full_Name());
		return;
	}
	if (!unit->IsActive) return;
	unit->Update_Radar_Position();
	State.Changes.push_back({Tool::PLACE, {Note(*unit)}, MapSession::Revision()});
	State.Message[0] = 0;		// The unit is there to be seen, and the line can go on about the next one.
	DebugString("LivePlay: placed %s house=%d cell=%d,%d id=%d frame=%d\n", type->Name(), State.Owner,
		cell.X, cell.Y, unit->Fetch_ID(), static_cast<int>(Frame));
}


void Set_Down(Cell const & cell)
{
	std::vector<Cell> const plan = Plan(cell);
	if (plan.empty()) {
		Refuse("There is no room here.");
		return;
	}
	Change change{Tool::MOVE, {}, MapSession::Revision()};
	for (FootClass * unit : State.Lifted) change.Units.push_back(Note(*unit));
	std::vector<FootClass *> const units = std::exchange(State.Lifted, {});
	for (FootClass * unit : units) Take_Off(*unit);		// All of them first, so that none is in the way of another.
	for (size_t i = 0; i < units.size(); ++i) {
		FootClass & unit = *units[i];
		Spot const & was = change.Units[i];
		Forget_Orders(unit);
		if (!Put_Down(unit, Map[plan[i]].Cell_Coord(), was.Facing, false, false)) {
			char const * const name = unit.TClass->Full_Name();
			Bring_Back(change);
			Let_Go();
			Refuse("%s cannot stand here.", name);
			return;
		}
		if (Is_Standing(was.Mission)) unit.Set_Mission(was.Mission);
	}
	State.Changes.push_back(std::move(change));
	Select(units);
	std::string const what = units.size() == 1 ? units.front()->TClass->Full_Name() : std::to_string(units.size()) + " units";
	bool const once = State.Once;
	Let_Go();
	Say(once ? "%s moved." : "%s moved. Click the next one, or right-click to stop.", what.c_str());
	DebugString("LivePlay: moved %d units to cell=%d,%d\n", int(units.size()), cell.X, cell.Y);
}


void Remove(std::vector<FootClass *> const & units)
{
	Change change{Tool::REMOVE, {}, MapSession::Revision()};
	for (FootClass * unit : units) change.Units.push_back(Note(*unit));
	for (FootClass * unit : units) Take_Off(*unit);
	State.Changes.push_back(std::move(change));
	if (units.size() == 1) Say("%s removed.", units.front()->TClass->Full_Name());
	else Say("%d units removed.", int(units.size()));
	DebugString("LivePlay: removed %d units\n", int(units.size()));
}


void Take_Tool(Tool tool)
{
	End_Click_Modes();
	State.Using = tool;
}


// Names a house so a skirmish seat keeps its identity across reloads, while mission/passive houses use their country name.
std::string Seat_Identity(HouseClass const & house)
{
	if (!house.Class) return "";
	char const * const name = house.Class->Name();
	if (Session.Type == GAME_NORMAL || house.Class->IsMultiplayPassive) return name;
	return std::to_string(int(house.HeapID)) + ":" + name;
}


HouseClass * Find_House_By_Identity(std::string_view key)
{
	for (int i = 0; i < Houses.Count(); ++i) {
		if (Houses[i] && Compare_NoCase(Seat_Identity(*Houses[i]), key) == 0) return Houses[i];
	}
	return nullptr;
}


HouseClass * Find_House_For_Ini(std::string_view ini_house)
{
	for (int i = 0; i < Houses.Count(); ++i) {
		if (Houses[i] && Compare_NoCase(Objects::Map_House_Name(Houses[i]), ini_house) == 0) return Houses[i];
	}
	for (int i = 0; i < Houses.Count(); ++i) {
		if (Houses[i] && Houses[i]->Class && Compare_NoCase(Houses[i]->Class->Name(), ini_house) == 0) return Houses[i];
	}
	return Owner();
}


TechnoTypeClass const * Find_Techno_Type(RTTIType kind, std::string_view name)
{
	std::string const copy(name);
	switch (kind) {
	case RTTI_BUILDINGTYPE: {
		StructType const id = BuildingTypeClass::From_Name(copy.c_str());
		return id != STRUCT_NONE && int(id) < BuildingTypes.Count() ? BuildingTypes[id] : nullptr;
	}
	case RTTI_INFANTRYTYPE: {
		InfantryType const id = InfantryTypeClass::From_Name(copy.c_str());
		return id != INFANTRY_NONE && int(id) < InfantryTypes.Count() ? InfantryTypes[id] : nullptr;
	}
	case RTTI_UNITTYPE: {
		UnitType const id = UnitTypeClass::From_Name(copy.c_str());
		return id != UNIT_NONE && int(id) < UnitTypes.Count() ? UnitTypes[id] : nullptr;
	}
	case RTTI_AIRCRAFTTYPE: {
		AircraftType const id = AircraftTypeClass::From_Name(copy.c_str());
		return id != AIRCRAFT_NONE && int(id) < AircraftTypes.Count() ? AircraftTypes[id] : nullptr;
	}
	default: return nullptr;
	}
}


MapObjects::ObjectRef Find_Bound_Ref(ObjectClass * obj)
{
	if (!obj || !obj->IsActive || obj->IsInLimbo || !MapSession::Is_Open()) return {};
	Cell const cell = obj->PositionCoord.As_Cell();
	if (obj->RTTI == RTTI_TERRAIN) {
		auto const ref = MapObjects::Find_Terrain_At(MapSession::Project().Text(), {cell.X, cell.Y});
		return ref ? *ref : MapObjects::ObjectRef{};
	}
	if (obj->Is_Techno() && obj->Class_Of() && obj->Class_Of()->IsSelectable) {
		std::vector<ObjectClass *> saved;
		saved.reserve(size_t(CurrentObject.Count()));
		for (int i = 0; i < CurrentObject.Count(); ++i) saved.push_back(CurrentObject[i]);
		bool const voice = std::exchange(AllowVoice, false);
		Unselect_All();
		obj->Select();
		std::vector<MapObjects::ObjectRef> const refs = MapObjects::Live_Selected();
		Unselect_All();
		for (ObjectClass * prev : saved) {
			if (prev && prev->IsActive && !prev->IsInLimbo) prev->Select();
		}
		AllowVoice = voice;
		if (!refs.empty()) return refs.front();
	}
	if (obj->RTTI == RTTI_BUILDING) {
		auto const * const b = static_cast<BuildingClass const *>(obj);
		if (b->Class) {
			for (MapObjects::Structure const & s : MapObjects::Read_Structures(MapSession::Project().Text())) {
				if (s.At.X == cell.X && s.At.Y == cell.Y && Compare_NoCase(s.Type, b->Class->Name()) == 0) {
					return {MapObjects::Section::STRUCTURES, s.Key};
				}
			}
		}
	}
	return {};
}


ObjectClass * Find_Live_For_Ref(MapObjects::ObjectRef const & ref, MapLand::Place at, std::string_view type_name)
{
	Cell const target(at.X, at.Y);
	auto matches = [&](ObjectClass * o) -> bool {
		if (!o || !o->IsActive || o->IsInLimbo) return false;
		if (o->PositionCoord.As_Cell() != target) return false;
		switch (ref.Kind) {
		case MapObjects::Section::STRUCTURES:
			return o->RTTI == RTTI_BUILDING && static_cast<BuildingClass *>(o)->Class
				&& Compare_NoCase(static_cast<BuildingClass *>(o)->Class->Name(), type_name) == 0;
		case MapObjects::Section::UNITS:
			return o->RTTI == RTTI_UNIT && static_cast<UnitClass *>(o)->Class
				&& Compare_NoCase(static_cast<UnitClass *>(o)->Class->Name(), type_name) == 0;
		case MapObjects::Section::INFANTRY:
			return o->RTTI == RTTI_INFANTRY && static_cast<InfantryClass *>(o)->Class
				&& Compare_NoCase(static_cast<InfantryClass *>(o)->Class->Name(), type_name) == 0;
		case MapObjects::Section::AIRCRAFT:
			return o->RTTI == RTTI_AIRCRAFT && static_cast<AircraftClass *>(o)->Class
				&& Compare_NoCase(static_cast<AircraftClass *>(o)->Class->Name(), type_name) == 0;
		case MapObjects::Section::TERRAIN:
			return o->RTTI == RTTI_TERRAIN && static_cast<TerrainClass *>(o)->Class
				&& Compare_NoCase(static_cast<TerrainClass *>(o)->Class->Name(), type_name) == 0;
		default: return false;
		}
	};
	for (int i = 0; i < CurrentObject.Count(); ++i) {
		if (matches(CurrentObject[i])) return CurrentObject[i];
	}
	switch (ref.Kind) {
	case MapObjects::Section::STRUCTURES:
		for (int i = 0; i < Buildings.Count(); ++i) if (matches(Buildings[i])) return Buildings[i];
		break;
	case MapObjects::Section::UNITS:
		for (int i = 0; i < Units.Count(); ++i) if (matches(Units[i])) return Units[i];
		break;
	case MapObjects::Section::INFANTRY:
		for (int i = 0; i < Infantry.Count(); ++i) if (matches(Infantry[i])) return Infantry[i];
		break;
	case MapObjects::Section::AIRCRAFT:
		for (int i = 0; i < Aircraft.Count(); ++i) if (matches(Aircraft[i])) return Aircraft[i];
		break;
	case MapObjects::Section::TERRAIN:
		for (int i = 0; i < Terrains.Count(); ++i) if (matches(Terrains[i])) return Terrains[i];
		break;
	default: break;
	}
	return nullptr;
}


std::vector<LiftedMapObject> Make_Lifted_Map(std::vector<MapObjects::ObjectRef> const & refs)
{
	std::vector<LiftedMapObject> out;
	if (!MapSession::Is_Open()) return out;
	MapText::Document const & doc = MapSession::Project().Text();
	for (MapObjects::ObjectRef const & ref : refs) {
		LiftedMapObject item;
		item.Ref = ref;
		if (ref.Kind == MapObjects::Section::STRUCTURES) {
			auto const s = MapObjects::Get_Structure(doc, ref.Key);
			if (!s) continue;
			item.From = Cell(s->At.X, s->At.Y);
			item.Type = Find_Techno_Type(RTTI_BUILDINGTYPE, s->Type);
			item.House = Find_House_For_Ini(s->House);
			item.Live = Find_Live_For_Ref(ref, s->At, s->Type);
		} else if (ref.Kind == MapObjects::Section::UNITS) {
			auto const u = MapObjects::Get_Unit(doc, ref.Key);
			if (!u) continue;
			item.From = Cell(u->At.X, u->At.Y);
			item.Type = Find_Techno_Type(RTTI_UNITTYPE, u->Type);
			item.House = Find_House_For_Ini(u->House);
			item.Live = Find_Live_For_Ref(ref, u->At, u->Type);
		} else if (ref.Kind == MapObjects::Section::INFANTRY) {
			auto const inf = MapObjects::Get_Infantry(doc, ref.Key);
			if (!inf) continue;
			item.From = Cell(inf->At.X, inf->At.Y);
			item.Type = Find_Techno_Type(RTTI_INFANTRYTYPE, inf->Type);
			item.House = Find_House_For_Ini(inf->House);
			item.Live = Find_Live_For_Ref(ref, inf->At, inf->Type);
		} else if (ref.Kind == MapObjects::Section::AIRCRAFT) {
			auto const a = MapObjects::Get_Aircraft(doc, ref.Key);
			if (!a) continue;
			item.From = Cell(a->At.X, a->At.Y);
			item.Type = Find_Techno_Type(RTTI_AIRCRAFTTYPE, a->Type);
			item.House = Find_House_For_Ini(a->House);
			item.Live = Find_Live_For_Ref(ref, a->At, a->Type);
		} else if (ref.Kind == MapObjects::Section::TERRAIN) {
			auto const t = MapObjects::Get_Terrain(doc, ref.Key);
			if (!t) continue;
			item.From = Cell(t->At.X, t->At.Y);
			item.Live = Find_Live_For_Ref(ref, t->At, t->Type);
		} else {
			continue;
		}
		out.push_back(std::move(item));
	}
	return out;
}


struct PlannedMapMove {
	std::vector<Cell> Cells;
	std::vector<int> Spots;
	std::vector<MapLand::Place> Footprint;
};


PlannedMapMove Plan_Map_Move(Cell const & to)
{
	PlannedMapMove res;
	if (State.LiftedMap.empty() || !Valid_Cell(to)) return res;

	std::vector<ObjectClass const *> ignore;
	ignore.reserve(State.LiftedMap.size());
	for (LiftedMapObject const & item : State.LiftedMap) {
		if (item.Live != nullptr) ignore.push_back(item.Live);
	}

	std::vector<MapLand::Place> solid_used;
	std::vector<std::pair<MapLand::Place, int>> inf_spots;
	auto has_solid = [&](MapLand::Place p) {
		return std::find(solid_used.begin(), solid_used.end(), p) != solid_used.end();
	};
	auto has_inf_at = [&](MapLand::Place p) {
		for (auto const & [ip, sp] : inf_spots) if (ip == p) return true;
		return false;
	};
	auto pick_spot = [&](Cell const & c) -> int {
		CellClass const & cc = Map[c];
		MapLand::Place const p{c.X, c.Y};
		for (int sp : {2, 3, 4}) {
			bool taken = false;
			for (auto const & [ip, used_sp] : inf_spots) {
				if (ip == p && used_sp == sp) {
					taken = true;
					break;
				}
			}
			if (taken) continue;
			if (cc.Is_Spot_Free(sp)) return sp;
			// If spot is held only by an ignored lifted infantry, it will be free once moved.
			bool only_ignored = true;
			for (ObjectClass * o = cc.Cell_Occupier(); o; o = o->Next) {
				if (o->RTTI == RTTI_INFANTRY && CellClass::Spot_Index(o->PositionCoord) == sp
					&& std::find(ignore.begin(), ignore.end(), o) == ignore.end()) {
					only_ignored = false;
					break;
				}
			}
			if (only_ignored) return sp;
		}
		return -1;
	};

	Cell const from = State.LiftedMap.front().From;
	for (size_t i = 0; i < State.LiftedMap.size(); ++i) {
		LiftedMapObject const & item = State.LiftedMap[i];
		int const reach = (i == 0 || item.Ref.Kind == MapObjects::Section::STRUCTURES
			|| item.Ref.Kind == MapObjects::Section::TERRAIN) ? 0 : 4;
		bool placed = false;
		for (int ring = 0; ring <= reach && !placed; ++ring) {
			for (int dy = -ring; dy <= ring && !placed; ++dy) {
				for (int dx = -ring; dx <= ring && !placed; ++dx) {
					if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
					Cell const cand(to.X + item.From.X - from.X + dx, to.Y + item.From.Y - from.Y + dy);
					if (!Valid_Cell(cand)) continue;

					if (item.Ref.Kind == MapObjects::Section::TERRAIN) {
						MapLand::Place const p{cand.X, cand.Y};
						CellClass const & cc = Map[cand];
						if (has_solid(p) || has_inf_at(p) || cc.Cell_Building() != nullptr) continue;
						ObjectClass const * terr = cc.Cell_Terrain();
						if (terr != nullptr && std::find(ignore.begin(), ignore.end(), terr) == ignore.end()) continue;
						res.Cells.push_back(cand);
						res.Spots.push_back(-1);
						solid_used.push_back(p);
						res.Footprint.push_back(p);
						placed = true;
						continue;
					}

					if (!item.Type || !item.House) continue;
					Objects::PlaceCheck const chk = Objects::Check_Techno_Place(item.Type, item.House, cand, false, ignore);
					if (!chk.Valid || !chk.HostKey.empty()) continue;

					if (item.Ref.Kind == MapObjects::Section::INFANTRY) {
						MapLand::Place const p{cand.X, cand.Y};
						if (has_solid(p)) continue;
						int const sp = pick_spot(cand);
						if (sp < 0) continue;
						res.Cells.push_back(cand);
						res.Spots.push_back(sp);
						inf_spots.push_back({p, sp});
						res.Footprint.push_back(p);
						placed = true;
					} else {
						bool clash = false;
						for (MapLand::Place const & fc : chk.Cells) {
							if (has_solid(fc) || has_inf_at(fc)) {
								clash = true;
								break;
							}
						}
						if (clash) continue;
						res.Cells.push_back(cand);
						res.Spots.push_back(-1);
						for (MapLand::Place const & fc : chk.Cells) {
							solid_used.push_back(fc);
							res.Footprint.push_back(fc);
						}
						placed = true;
					}
				}
			}
		}
		if (!placed) {
			res.Cells.clear();
			res.Spots.clear();
			return res;
		}
	}
	return res;
}


void Set_Down_Map(Cell const & cell)
{
	if (State.LiftedStart >= 0) {
		if (!Valid_Cell(cell)) {
			Refuse("Stay inside the map.");
			return;
		}
		int const idx = State.LiftedStart;
		(void)Objects::Commit_Object_Change("Move start " + std::to_string(idx + 1), [&](MapText::Document & doc) {
			MapObjects::Set_Start(doc, idx, {cell.X, cell.Y});
		});
		bool const once = State.Once;
		Let_Go();
		Say(once ? "Start %d moved." : "Start %d moved. Click the next one, or right-click to stop.", idx + 1);
		return;
	}

	PlannedMapMove const plan = Plan_Map_Move(cell);
	if (plan.Cells.size() != State.LiftedMap.size()) {
		Refuse("There is no room here.");
		return;
	}
	std::vector<LiftedMapObject> const items = State.LiftedMap;
	std::vector<MapObjects::ObjectRef> new_refs;
	new_refs.reserve(items.size());
	std::string const label = items.size() == 1 && items.front().Type
		? ("Move " + std::string(items.front().Type->Full_Name()))
		: (items.size() == 1 ? "Move object" : "Move " + std::to_string(items.size()) + " objects");

	bool const ok = Objects::Commit_Object_Change(label, [&](MapText::Document & doc) {
		for (size_t i = 0; i < items.size(); ++i) {
			MapObjects::ObjectRef moved = items[i].Ref;
			MapObjects::Move_Object(doc, items[i].Ref, {plan.Cells[i].X, plan.Cells[i].Y}, plan.Spots[i], false, &moved);
			new_refs.push_back(moved);
		}
	}, &new_refs);
	if (!ok) {
		Refuse("Could not move here.");
		return;
	}
	std::string const what = items.size() == 1
		? (items.front().Type ? std::string(items.front().Type->Full_Name()) : std::string("Object"))
		: (std::to_string(items.size()) + " objects");
	bool const once = State.Once;
	Let_Go();
	Say(once ? "%s moved." : "%s moved. Click the next one, or right-click to stop.", what.c_str());
}


void Remove_Map(std::vector<MapObjects::ObjectRef> const & refs)
{
	if (refs.empty()) return;
	std::string const label = refs.size() == 1 ? "Remove object" : ("Remove " + std::to_string(refs.size()) + " objects");
	bool const ok = Objects::Commit_Object_Change(label, [&](MapText::Document & doc) {
		for (MapObjects::ObjectRef const & ref : refs) {
			MapObjects::Remove_Object(doc, ref);
		}
	});
	if (ok) {
		if (refs.size() == 1) Say("Object removed.");
		else Say("%d objects removed.", int(refs.size()));
	}
}


// Takes up an object's type and owner as the next thing to place, and shows both in the sidebar.
void Copy_Object(ObjectClass const & obj)
{
	TechnoTypeClass const * type = nullptr;
	HouseClass const * house = obj.Owner_HouseClass();
	int target_tab = VEHICLE_TAB;
	switch (obj.RTTI) {
	case RTTI_BUILDING: {
		auto const & b = static_cast<BuildingClass const &>(obj);
		type = b.Class;
		target_tab = (b.Class && SidebarClass::Is_Defense_Building(b.Class->Fetch_Heap_ID())) ? DEFENCES_TAB : STRUCTURES_TAB;
		break;
	}
	case RTTI_INFANTRY:
		type = static_cast<InfantryClass const &>(obj).Class;
		target_tab = INFANTRY_TAB;
		break;
	case RTTI_UNIT:
		type = static_cast<UnitClass const &>(obj).Class;
		target_tab = VEHICLE_TAB;
		break;
	case RTTI_AIRCRAFT:
		type = static_cast<AircraftClass const &>(obj).Class;
		target_tab = VEHICLE_TAB;
		break;
	default:
		Refuse("This object cannot be copied.");
		return;
	}
	if (!type || !Listed(*type)) {
		Refuse("%s cannot be copied.", type ? type->Full_Name() : "This object");
		return;
	}
	for (int seat : State.Seats) if (Houses[seat] == house) State.Owner = State.Choice = seat;
	State.Tab = target_tab;
	State.Held = {type->RTTI, type->Fetch_Heap_ID()};
	Catalog();
	auto const it = std::find(State.Catalog.begin(), State.Catalog.end(), State.Held);
	Turn_To(it != State.Catalog.end() ? int(it - State.Catalog.begin()) / State.Places : 0);
	Take_Tool(Tool::PLACE);
}


void Advance(bool single);
bool Keep(Point point);


void Undo()
{
	if (!State.Changes.empty() && (!Can_Edit_Ground_Now() || State.Changes.back().AfterMapRev == MapSession::Revision())) {
		Let_Go();
		Change const change = std::move(State.Changes.back());
		State.Changes.pop_back();
		if (change.Did == Tool::PLACE) {
			for (Spot const & spot : change.Units) Take_Away(*spot.Unit);
			Process_Deferred_Deletion();
			Say("The unit is off the map again.");
		} else {
			Bring_Back(change);
		}
		DebugString("LivePlay: undid %d with %d units, %d steps left\n", int(change.Did), int(change.Units.size()), int(State.Changes.size()));
		return;
	}
	if (!Can_Edit_Ground_Now()) return;
	std::string const undone = MapSession::Project().Undo_Name();
	if (undone.empty()) return;
	Let_Go();
	std::optional<MapLand::Land> prev_land;
	if (MapLand::Land const * const cur = Ground::Current_Land()) prev_land = *cur;
	if (!MapSession::Undo()) return;

	bool ground_changed = false;
	bool size_changed = false;
	if (prev_land) Ground::Sync_Land_After_Change(*prev_land, ground_changed, size_changed);
	if (size_changed) {
		Clear_Tool();
		State.RestartFromProject = true;
		State.AfterRestart = Action::NONE;
		Set_Map_Text(MapSession::Project().Text().Bytes());
		Say("Undid %s.", undone.c_str());
		return;
	}
	MapObjects::LiveSyncReport const rep = MapObjects::Sync_Live(MapSession::Project().Text());
	if (!ground_changed) MapSession::Note_Live_Sync(rep.NeedsReload);
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	Say("Undid %s.", undone.c_str());
}


void Redo()
{
	if (!Can_Edit_Ground_Now()) return;
	std::string const redone = MapSession::Project().Redo_Name();
	if (redone.empty()) return;
	Let_Go();
	std::optional<MapLand::Land> prev_land;
	if (MapLand::Land const * const cur = Ground::Current_Land()) prev_land = *cur;
	if (!MapSession::Redo()) return;

	bool ground_changed = false;
	bool size_changed = false;
	if (prev_land) Ground::Sync_Land_After_Change(*prev_land, ground_changed, size_changed);
	if (size_changed) {
		Clear_Tool();
		State.RestartFromProject = true;
		State.AfterRestart = Action::NONE;
		Set_Map_Text(MapSession::Project().Text().Bytes());
		Say("Redid %s.", redone.c_str());
		return;
	}
	MapObjects::LiveSyncReport const rep = MapObjects::Sync_Live(MapSession::Project().Text());
	if (!ground_changed) MapSession::Note_Live_Sync(rep.NeedsReload);
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	Say("Redid %s.", redone.c_str());
}


bool Keep(Point point)
{
	Map.Abort_Drag_Select();		// A waypoint in the middle of a drag is not where it belongs.
	Settle_Changes();
	bool const ok = Save_Bookmark(point);
	Scen->ElapsedTimer.Stop();
	if (ok) State.Time.Keep(point, static_cast<int>(Frame));
	else Refuse("This moment could not be kept.");
	State.Given = OutList.size();
	DebugString("LivePlay: kept %s frame=%d ok=%d\n", point == Point::START ? "start" : "mark", static_cast<int>(Frame), int(ok));
	return ok;
}


// What was changed on the starting setup belongs to it, so it is kept again before the battle goes elsewhere.
bool Leave_Moment()
{
	return !State.Time.Stands_On(Point::START) || Keep(Point::START);
}


// A tick would do it, but none runs: units on the minimap, and the weather and the light of the moment.
void Show_The_World()
{
	for (int i = 0; i < Technos.Count(); ++i) Technos[i]->Update_Radar_Position(true);
	IonStormClass::Weather_Show();
}


// Going back takes a second or two, so the picture before it says what is under way.
void Set_Out(Point point)
{
	State.Going = point;
	Say(point == Point::START ? "Going back to the starting setup..." : "Going back to the mark...");
}


void Go_Back(Point point)
{
	if (!State.Time.Can_Return(point) || !Leave_Moment()) return;
	Release_Search_Focus();
	Clear_Tool();
	Settle_Changes();
	Map.Abort_Drag_Select();
	float vx, vy, width, height;
	Camera_Zoom_Shown(vx, vy, width, height);
	Point2D const camera(TacticalMap->TacPixelX + int(std::lround(vx - TacticalRect.X + width / 2)),
		TacticalMap->TacPixelY + int(std::lround(vy - TacticalRect.Y + height / 2)));
	float const zoom = Camera_Zoom_Target();
	Release();
	State.Arrived = true;
	if (!Load_Bookmark(point)) {
		State.Arrived = false;
		DebugString("LivePlay: bookmark load failed\n");
		if (!PlayerPtr || !ScenarioActive) {
			GameActive = false;
			return;
		}
		Freeze();
		Refuse("The battle could not go back.");
		return;
	}
	PlayerWins = PlayerLoses = PlayerRestarts = PlayerAborts = false;
	State.Control.State = Mode::EDIT;
	State.Time.Stand(point);
	State.Given = OutList.size();
	Camera_Zoom_Restore(camera, zoom);
	IgnoreInput = true;		// Whatever is clicked before the first picture was meant for the old one, and would be an order here.
	Show_The_World();
	Clear_Input();
	Freeze();
	if (point == Point::START && MapSession::Is_Open()) {
		MapObjects::Bind_Live(MapSession::Project().Text());
	}
	Catalog();
	if (Has_Search_Query(State.SearchEdit.Text())) {
		State.SearchDirty = true;
		Rebuild_Search();
		++State.SearchRev;
	}
	Turn_To(State.Page);
	Say(point == Point::START ? "Back at the starting setup." : "Back at the mark.");
	if (State.Clicked.Id == (point == Point::START ? Action::RESET : Action::RETURN)) {
		State.ClickedUntil = Now_Ms() + GetDoubleClickTime();	// The other half of a double click has waited for the load.
	}
	DebugString("LivePlay: restored frame=%d units=%d infantry=%d\n", static_cast<int>(Frame), Units.Count(), Infantry.Count());
}


std::optional<std::string> Read_Raw_File(char const * filename)
{
	if (!filename || !filename[0]) return std::nullopt;
	CCFileClass file(filename);
	if (!file.Is_Available() || !file.Open(FileClass::READ)) return std::nullopt;
	std::string bytes;
	char buffer[16384];
	for (;;) {
		int const got = file.Read(buffer, int(sizeof(buffer)));
		if (got <= 0) break;
		bytes.append(buffer, size_t(got));
	}
	file.Close();
	return bytes;
}


void Prepare_Reload()
{
	ScenarioActive = false;
	TacticalActive = false;
	OutList.clear();
	DoList.clear();
	PlayerWins = PlayerLoses = PlayerRestarts = PlayerAborts = false;
	MapTriggerID = 0;
	LogicTriggerID = 0;
	Session.ObiWan = false;
	Session.AIOnly = false;
	Session.ProcessTicks = 0;
	Session.ProcessFrames = 0;
	for (int i = 0; i < MAX_MULTI_NAMES; ++i) Session.Score[i].Kills[Session.CurGame] = -1;
	Map.PendingObjectPtr = nullptr;
	Map.PendingObject = nullptr;
	Map.PendingHouse = HOUSE_NONE;
	Map.Set_Cursor_Shape(nullptr);
	Seed = State.StartSeed;
	Scen->RandomNumber = State.StartRandom;
	NonCriticalRandomNumber = State.StartSeed;
	Scenario_Set_Lifeforms_Override(State.StartLifeforms);
	for (int i = 0; i < Session.Computers.Count() && i < int(State.StartComputerNames.size()); ++i) {
		if (!Session.Computers[i]) continue;
		std::snprintf(Session.Computers[i]->Name, sizeof(Session.Computers[i]->Name), "%s", State.StartComputerNames[size_t(i)].c_str());
	}
}


void Leave_After_Failure()
{
	Clear_Scenario();
	ScenarioActive = false;
	TacticalActive = false;
	GameActive = false;
	Map.PendingObjectPtr = nullptr;
	Map.PendingObject = nullptr;
	Map.PendingHouse = HOUSE_NONE;
	if (HiddenSurface) HiddenSurface->Fill(0);
	State.Arrived = false;
	WWMessageBox().Process("The map could not be loaded. Returning to the map editor.", TXT_OK);
}


// Restarts the battle from State.MapBytes. Returns false when refused before anything was torn down.
bool Restart_From_Text()
{
	ULONGLONG const restart_t0 = Now_Ms();
	State.RestartDue = false;
	bool const from_project = std::exchange(State.RestartFromProject, false);
	Action const after_restart = std::exchange(State.AfterRestart, Action::NONE);
	std::string const prev_scen = Scen ? Scen->ScenarioName : "";
	std::string const scen_name = (MapSession::Is_Open() && !MapSession::File_Name().empty()) ? MapSession::File_Name() : prev_scen;
	CCINIClass next_ini;
	bool const parsed = State.MapBytes && State.MapBytes->size() <= size_t(INT_MAX)
		&& Parse_Scenario_Text(State.MapBytes->data(), int(State.MapBytes->size()), scen_name.c_str(), next_ini);
	if (!parsed) {
		State.MapBytes = State.LastGoodMapBytes;
		State.RestartNote = "The map text could not be read.";
		MapSession::On_Battle_Restarted(from_project, false);
		Refuse("%s", State.RestartNote.c_str());
		DebugString("LivePlay: refused map text before teardown\n");
		return false;
	}

	float vx, vy, width, height;
	Camera_Zoom_Shown(vx, vy, width, height);
	Point2D const camera(TacticalMap->TacPixelX + int(std::lround(vx - TacticalRect.X + width / 2)),
		TacticalMap->TacPixelY + int(std::lround(vy - TacticalRect.Y + height / 2)));
	float const zoom = Camera_Zoom_Target();
	std::string chosen_house;
	if (HouseClass const * const owner = Owner()) chosen_house = Seat_Identity(*owner);
	else if (State.Choice >= 0 && State.Choice < Houses.Count() && Houses[State.Choice]) chosen_house = Seat_Identity(*Houses[State.Choice]);
	int const prev_tab = State.Tab;
	int const prev_page = State.Page;
	Tool const prev_tool = (State.Using == Tool::PICK || State.Using == Tool::GROUND || State.Using == Tool::FEATURE) ? Tool::ORDERS : State.Using;
	bool const prev_once = State.Once;
	RTTIType const held_kind = State.Held.Kind;
	std::string const held_type = Type(State.Held) ? Type(State.Held)->Name() : "";

	State.Arrived = true;
	Release_Search_Focus();
	Release();
	Clear_Tool();
	Settle_Changes();
	End_Click_Modes();
	Map.Abort_Drag_Select();

	Discard_Bookmarks();
	Stop_Ingame_Movie();
	Hud_Transmission_Reset();
	Stop_Speaking();

	// The computers' commanders are drawn by the map's contents, and the player should not meet others after every change.
	std::vector<std::pair<std::string, std::string>> commanders;
	for (int i = 0; i < Houses.Count(); ++i) {
		if (Houses[i] && Houses[i]->Class && Houses[i] != PlayerPtr) commanders.push_back({Seat_Identity(*Houses[i]), (char const *)Houses[i]->IniName});
	}

	MapObjects::Clear_Live_Bindings();
	Prepare_Reload();
	ScenarioState state = Reload_Scenario_INI(next_ini, scen_name.c_str());
	bool fell_back = false;
	if (state != ScenarioState::Ok) {
		DebugString("LivePlay: map reload failed (%d), falling back to previous map\n", int(state));
		CCINIClass prev_ini;
		if (State.LastGoodMapBytes && State.LastGoodMapBytes->size() <= size_t(INT_MAX)
			&& Parse_Scenario_Text(State.LastGoodMapBytes->data(), int(State.LastGoodMapBytes->size()), prev_scen.c_str(), prev_ini)) {
			Prepare_Reload();
			state = Reload_Scenario_INI(prev_ini, prev_scen.c_str());
			fell_back = state == ScenarioState::Ok;
		}
		if (state != ScenarioState::Ok || !PlayerPtr) {
			DebugString("LivePlay: fallback reload failed (%d), leaving battle\n", int(state));
			Leave_After_Failure();
			return true;
		}
	}

	Map.Init_IO();
	Map.Activate(1);
	Map.Reposition_Sidebar();
	GpuShell_Clear_Hud_Super();
	GpuShell_Clear_Hud_Cameos();
	GpuShell_Clear_Ingame_Modal();
	Scen->IsFreeRadar = true;
	if (PlayerPtr) PlayerPtr->Recalc_Radar_Availability();
	if (Scen->Special.IsShroud || Special.IsShroud) {
		Scen->Special.IsShroud = Special.IsShroud = false;
		Map.Reveal_The_Map(false);
	}
	ScenarioActive = true;
	TacticalActive = true;
	Shell_Score_Match_Loaded();
	Achievements_Match_Loaded();

	if (Session.Type != GAME_NORMAL) {
		for (auto const & [key, name] : commanders) {
			if (HouseClass * const house = Find_House_By_Identity(key)) house->IniName = name.c_str();
		}
	}

	PlayerWins = PlayerLoses = PlayerRestarts = PlayerAborts = false;
	State.Control.State = Mode::EDIT;
	State.Control.PauseRequested = false;
	State.Time = Timeline{};
	State.Given = OutList.size();
	State.Started = 0;
	State.Going.reset();
	State.Wish = {};
	State.Pressed.reset();
	State.GroundDragRelease = false;
	State.GroundDragCancel = false;
	State.ObjectDragRelease = false;
	State.ObjectDragCancel = false;
	Camera_Zoom_Restore(camera, zoom);
	IgnoreInput = true;
	Show_The_World();
	Clear_Input();
	Freeze();

	if (!chosen_house.empty()) {
		int matched = -1;
		for (int seat : State.Seats) {
			if (Compare_NoCase(Seat_Identity(*Houses[seat]), chosen_house) == 0) {
				matched = seat;
				break;
			}
		}
		if (matched >= 0) State.Owner = State.Choice = matched;
		else State.Choice = -1;
	}
	State.Tab = prev_tab;
	Ground::On_Restarted();
	Objects::On_Restarted();
	Catalog();
	if (Has_Search_Query(State.SearchEdit.Text())) {
		State.SearchDirty = true;
		Rebuild_Search();
		++State.SearchRev;
	}
	Turn_To(prev_page);

	if (prev_tool == Tool::PLACE && !held_type.empty() && Owner() && !On_Ground_Tab() && !On_Features_Tab()) {
		TechnoTypeClass const * const type = Find_Techno_Type(held_kind, held_type);
		if (type && Listed(*type)) {
			State.Using = Tool::PLACE;
			State.Held = {type->RTTI, type->Fetch_Heap_ID()};
		}
	} else if (!On_Ground_Tab() && !On_Features_Tab() && (prev_tool == Tool::COPY || prev_tool == Tool::REMOVE || (prev_tool == Tool::MOVE && !prev_once))) {
		State.Using = prev_tool;
	}
	Map.Flag_To_Redraw(GS_REDRAW_ALL);

	if (fell_back) {
		State.MapBytes = State.LastGoodMapBytes;
		State.RestartNote = "The map could not be loaded; the earlier map is back.";
		MapSession::On_Battle_Restarted(from_project, false);
		Refuse("%s", State.RestartNote.c_str());
	} else {
		State.LastGoodMapBytes = State.MapBytes;
		State.ReloadOnReset = false;
		MapSession::On_Battle_Restarted(from_project, true);
		MapLive::Check_Remembered_Ground();
		State.RestartNote.clear();
		Say("Battle restarted from the edited map.");

		if (after_restart == Action::PLAY || after_restart == Action::STEP) {
			State.Arrived = false;
			Keyboard->Clear();
			Advance(after_restart == Action::STEP);
		} else if (after_restart == Action::BOOKMARK) {
			if (Keep(Point::MARK)) Say("Marked frame %d.", static_cast<int>(Frame));
		}
	}
	DebugString("LivePlay: restarted from text in %d ms fell_back=%d units=%d infantry=%d buildings=%d\n",
		int(Now_Ms() - restart_t0), int(fell_back), Units.Count(), Infantry.Count(), Buildings.Count());
	return true;
}


void Look_At_Cell(Cell const & cell)
{
	if (!TacticalMap || !Map.In_Radar(cell)) return;
	Rect const & view = Tactical_Screen_Rect();
	Point2D const middle(view.X + view.Width / 2, view.Y + view.Height / 2);
	Point2D const goal = TacticalMap->Coord_To_Pixel_Absolute(Map[cell].Cell_Coord());
	Camera_Zoom_Restore(goal, Camera_Zoom_Target());
	Point2D const shown = Observer_Zoom_Screen_To_View(middle) - TacticalRect.Top_Left()
		+ Point2D(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
	Camera_Zoom_Restore(goal + goal - shown, Camera_Zoom_Target());
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
}


MapFile::Kind Current_Map_Kind()
{
	return Session.Type == GAME_NORMAL ? MapFile::Kind::MISSION : MapFile::Kind::BATTLE;
}


std::string Current_Map_Title_Raw()
{
	if (MapSession::Is_Open()) {
		if (auto const name = MapSession::Project().Text().Get("Basic", "Name"); name.has_value() && !name->empty()) {
			return *name;
		}
	}
	if (Scen && Scen->Description[0] != '\0') return Scen->Description;
	std::string const & path = MapSession::File_Name();
	size_t const slash = path.find_last_of("\\/");
	std::string stem = slash == std::string::npos ? path : path.substr(slash + 1);
	if (stem.size() > 4 && (Compare_NoCase(stem.substr(stem.size() - 4), ".map") == 0
		|| Compare_NoCase(stem.substr(stem.size() - 4), ".mpr") == 0)) {
		stem.resize(stem.size() - 4);
	}
	return stem;
}


bool Can_Save_Directly(std::string & title_utf8)
{
	if (!MapSession::Is_Own_File()) return false;
	title_utf8 = Shown_Name(Current_Map_Title_Raw());
	std::string const file_name = MapFile::File_Name(title_utf8);
	if (file_name.empty()) return false;
	std::string_view const folder = Current_Map_Kind() == MapFile::Kind::MISSION
		? MapName::MISSION_FOLDER : MapName::BATTLE_FOLDER;
	return Same_Path_NoCase(std::string(folder) + file_name, MapSession::File_Name());
}


bool Save_Directly()
{
	std::string title;
	if (!Can_Save_Directly(title)) return false;
	std::string const & bytes = MapSession::Project().Text().Bytes();
	std::string out_scenario;
	MapFile::Result const res = MapFile::Save(Current_Map_Kind(), title, bytes, true, out_scenario);
	if (res != MapFile::Result::OK) {
		Refuse("%s", MapFile::Text(res));
		return false;
	}
	auto const prepared = MapName::Prepare_Text(bytes, title);
	MapSession::Note_Saved(out_scenario, prepared.has_value() ? *prepared : bytes, true);
	Say("%s", Save_Notice());
	return true;
}


void Complete_Pick(MapSession::Answer const & answer)
{
	MapSession::Finish_Pick(answer);
	Clear_Tool();
	SpecialDialog = SDLG_SCRIPTING;
}


int Live_Object_Match(ObjectClass const * obj, std::vector<MapLogic::MapObject> const & objs)
{
	if (!obj || !obj->IsActive || obj->IsInLimbo) return -1;
	std::string_view section;
	char const * type_name = nullptr;
	char const * house_name = "";
	Cell cell = obj->PositionCoord.As_Cell();
	int const spot = obj->RTTI == RTTI_INFANTRY ? CellClass::Spot_Index(obj->PositionCoord) : -1;

	if (obj->RTTI == RTTI_UNIT) {
		auto const * const unit = static_cast<UnitClass const *>(obj);
		if (!unit->Class) return -1;
		section = "Units";
		type_name = unit->Class->Name();
		if (unit->House && unit->House->Class) house_name = unit->House->Class->Name();
	} else if (obj->RTTI == RTTI_INFANTRY) {
		auto const * const inf = static_cast<InfantryClass const *>(obj);
		if (!inf->Class) return -1;
		section = "Infantry";
		type_name = inf->Class->Name();
		if (inf->House && inf->House->Class) house_name = inf->House->Class->Name();
	} else if (obj->RTTI == RTTI_AIRCRAFT) {
		auto const * const air = static_cast<AircraftClass const *>(obj);
		if (!air->Class) return -1;
		section = "Aircraft";
		type_name = air->Class->Name();
		if (air->House && air->House->Class) house_name = air->House->Class->Name();
	} else if (obj->RTTI == RTTI_BUILDING) {
		auto const * const bldg = static_cast<BuildingClass const *>(obj);
		if (!bldg->Class) return -1;
		section = "Structures";
		type_name = bldg->Class->Name();
		if (bldg->House && bldg->House->Class) house_name = bldg->House->Class->Name();
	} else {
		return -1;
	}

	std::vector<ObjectKey> keys;
	keys.reserve(objs.size());
	for (MapLogic::MapObject const & mo : objs) {
		keys.push_back({mo.Section, mo.Type, mo.House, mo.At.X, mo.At.Y, mo.Spot});
	}
	int idx = Match_Object_Index(keys, section, type_name, cell.X, cell.Y, house_name, spot);
	if (idx >= 0) return idx;

	// Fallback for base-unit or scenario-placed building type substitutions done during Read_INI.
	if (obj->RTTI == RTTI_UNIT) {
		auto const * const unit = static_cast<UnitClass const *>(obj);
		if (Rule && unit->House) {
			for (int i = 0; i < int(objs.size()); ++i) {
				MapLogic::MapObject const & mo = objs[size_t(i)];
				if (mo.At.X != cell.X || mo.At.Y != cell.Y || Compare_NoCase(mo.Section, "Units") != 0) continue;
				UnitType const uid = UnitTypeClass::From_Name(mo.Type.c_str());
				if (uid != UNIT_NONE && int(uid) < UnitTypes.Count()
					&& Rule->Base_Unit_Substitute(UnitTypes[uid], unit->House->ActLike) == unit->Class) {
					return i;
				}
			}
		}
	} else if (obj->RTTI == RTTI_BUILDING) {
		auto const * const bldg = static_cast<BuildingClass const *>(obj);
		for (int i = 0; i < int(objs.size()); ++i) {
			MapLogic::MapObject const & mo = objs[size_t(i)];
			if (mo.At.X != cell.X || mo.At.Y != cell.Y || Compare_NoCase(mo.Section, "Structures") != 0) continue;
			StructType const sid = BuildingTypeClass::Scenario_Placed_Type(BuildingTypeClass::From_Name(mo.Type.c_str()));
			if (sid != STRUCT_NONE && int(sid) < BuildingTypes.Count() && BuildingTypes[sid] == bldg->Class) {
				return i;
			}
		}
	}
	return -1;
}


bool Cell_Has_Tag(Cell const & cell, std::string_view tag)
{
	for (MapLogic::CellTag const & ct : MapSession::Map().Cell_Tags()) {
		if (ct.At.X == cell.X && ct.At.Y == cell.Y) return !tag.empty() && Compare_NoCase(ct.Tag, tag) == 0;
	}
	return false;
}


// Tags the cell, or takes this trigger's own tag off it. A drag over more cells is one step to undo.
void Paint_Cell_Tag(Cell const & cell, bool add)
{
	if (!Valid_Cell(cell) || !MapSession::Is_Open() || Cell_Has_Tag(cell, State.PickReq.Tag) == add) return;
	bool const changed = MapSession::Change(add ? "Tag cell" : "Remove cell tag", [&](MapLogic::Map & m) {
		m.Put_Cell_Tag({cell.X, cell.Y}, add ? State.PickReq.Tag : "");
	}, State.PickStroke);
	if (changed) State.PickStroke = true;
	State.Message[0] = 0;
}


void Use_Pick(Press const & press)
{
	if (!MapSession::Is_Open()) {
		Clear_Tool();
		return;
	}
	MapSession::Request const & req = State.PickReq;
	switch (req.What) {
	case MapSession::Pick::WAYPOINT: {
		if (req.Waypoint < 0) {
			int wp = -1;
			MapLogic::Place at;
			if (Hit_Waypoint_Plate(press.Screen, wp, at)) {
				Complete_Pick({MapSession::Pick::WAYPOINT, wp, at, ""});
				return;
			}
			for (MapLogic::Waypoint const & existing : MapSession::Map().Waypoints()) {
				if (existing.At.X == press.Ground.X && existing.At.Y == press.Ground.Y) {
					Complete_Pick({MapSession::Pick::WAYPOINT, existing.Number, existing.At, ""});
					return;
				}
			}
			if (!Valid_Cell(press.Ground)) {
				Refuse("Choose a place on the map.");
				return;
			}
			wp = MapSession::Map().Free_Waypoint();
			if (wp < 0) {
				Refuse("No free waypoint number.");
				return;
			}
			at = {press.Ground.X, press.Ground.Y};
			bool const made = MapSession::Change("Add waypoint", [&](MapLogic::Map & m) { m.Put_Waypoint(wp, at); });
			Complete_Pick({MapSession::Pick::WAYPOINT, wp, at, "", made});
			return;
		}
		if (!Valid_Cell(press.Ground)) {
			Refuse("Choose a place on the map.");
			return;
		}
		MapLogic::Place const at{press.Ground.X, press.Ground.Y};
		MapSession::Change("Move waypoint", [&](MapLogic::Map & m) { m.Put_Waypoint(req.Waypoint, at); });
		Complete_Pick({MapSession::Pick::WAYPOINT, req.Waypoint, at, ""});
		return;
	}
	case MapSession::Pick::CELL:
		if (!Valid_Cell(press.Ground)) {
			Refuse("Choose a place on the map.");
			return;
		}
		Complete_Pick({MapSession::Pick::CELL, -1, {press.Ground.X, press.Ground.Y}, ""});
		return;
	case MapSession::Pick::CELL_TAGS: {
		if (!Valid_Cell(press.Ground)) {
			Refuse("Choose a place on the map.");
			return;
		}
		State.PickPaintAdd = !Cell_Has_Tag(press.Ground, req.Tag);
		State.PickPainting = Keyboard->Down(KN_LMOUSE);
		State.PickLastCell = press.Ground;
		State.PickStroke = false;
		Paint_Cell_Tag(press.Ground, State.PickPaintAdd);
		return;
	}
	case MapSession::Pick::OBJECT_TAGS: {
		if (!State.Time.Stands_On(Point::START)) {
			Refuse("Reset first.");
			return;
		}
		ObjectClass const * target = press.Object;
		if (!target && Valid_Cell(press.Ground)) {
			target = Map[press.Ground].Cell_Occupier();
			if (!target) target = Map[press.Ground].Cell_Building();
		}
		if (!target) {
			Refuse("There is no unit or building here.");
			return;
		}
		auto const objs = MapSession::Map().Objects();
		int const idx = Live_Object_Match(target, objs);
		if (idx < 0) {
			Refuse("This object is not in the map file.");
			return;
		}
		MapLogic::MapObject const & mo = objs[size_t(idx)];
		bool const remove = Compare_NoCase(mo.Tag, req.Tag) == 0;
		MapSession::Change(remove ? "Remove object tag" : "Tag object", [&](MapLogic::Map & m) {
			m.Put_Object_Tag(mo.Section, mo.Key, remove ? "" : req.Tag);
		});
		State.Message[0] = 0;
		return;
	}
	case MapSession::Pick::BUILDING: {
		BuildingClass const * bldg = (press.Object && press.Object->RTTI == RTTI_BUILDING)
			? static_cast<BuildingClass const *>(press.Object)
			: (Valid_Cell(press.Ground) ? Map[press.Ground].Cell_Building() : nullptr);
		if (!bldg || !bldg->Class) {
			Refuse("Click a building.");
			return;
		}
		Cell const at = bldg->PositionCoord.As_Cell();
		Complete_Pick({MapSession::Pick::BUILDING, -1, {at.X, at.Y}, bldg->Class->Name()});
		return;
	}
	default:
		Clear_Tool();
		return;
	}
}


// Clears editor-only enemy/neutral or mixed selections before time runs so orders never target non-player objects.
void Clean_Selection_For_Play()
{
	if (CurrentObject.Count() == 0) return;
	for (int i = 0; i < CurrentObject.Count(); ++i) {
		ObjectClass const * const obj = CurrentObject[i];
		if (!obj || !obj->IsActive || obj->IsInLimbo || !obj->Class_Of() || !obj->Class_Of()->IsSelectable
			|| !obj->Owner_HouseClass() || !obj->Owner_HouseClass()->Is_Player_Control()) {
			Unselect_All();
			return;
		}
	}
}


void Advance(bool single)
{
	Release_Search_Focus();
	if (State.Time.Stands_On(Point::START) && MapSession::Is_Ground_Dirty()) {
		Clear_Tool();
		State.RestartFromProject = true;
		State.AfterRestart = single ? Action::STEP : Action::PLAY;
		Set_Map_Text(MapSession::Project().Text().Bytes());
		return;
	}
	if (State.Time.Stands_On(Point::START) && MapSession::Is_Ahead_Of_Battle()) {
		Clear_Tool();
		State.RestartFromProject = true;
		State.AfterRestart = single ? Action::STEP : Action::PLAY;
		Set_Map_Text(MapSession::Project().Text().Bytes());
		return;
	}
	Clean_Selection_For_Play();
	if (!Leave_Moment()) return;
	Settle_Changes();
	if (single) Let_Go();	// The units can be gone after the tick.
	else Clear_Tool();
	State.Message[0] = 0;
	State.Time.Leave();
	State.Started = Frame;
	State.Control.Advance(single);
	Release();
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
}


// Marks the moment without stopping for it.
void Mark_On_The_Way()
{
	RenderInterp::Pause_At_Tick();
	if (Keep(Point::MARK)) Say("Marked frame %d.", static_cast<int>(Frame));
	State.Time.Leave();
	RenderInterp::Resume();
	Scen->ElapsedTimer.Start();
}


ObjectClass * First_Selected_Techno()
{
	for (int i = 0; i < CurrentObject.Count(); ++i) {
		ObjectClass * const o = CurrentObject[i];
		if (o && o->IsActive && !o->IsInLimbo && o->Is_Techno()) return o;
	}
	return nullptr;
}


// Move, copy and remove act on the selected objects. With none selected they wait for a click on one, and a second press of
// the button puts the tool away.
void Pick_Tool(Tool tool)
{
	if (State.Using == tool) {
		Clear_Tool();
		return;
	}
	bool const map_mode = Can_Edit_Ground_Now();
	std::vector<MapObjects::ObjectRef> const bound = map_mode ? MapObjects::Live_Selected() : std::vector<MapObjects::ObjectRef>{};
	std::vector<FootClass *> const units = Selection();
	ObjectClass * const first_techno = First_Selected_Techno();
	Clear_Tool();

	if (On_Features_Tab()) {
		Take_Tool(tool);
		return;
	}

	if (tool == Tool::COPY) {
		if (first_techno) {
			Copy_Object(*first_techno);
		} else {
			Take_Tool(tool);
			if (CurrentObject.Count()) Refuse("This object cannot be copied.");
		}
		return;
	}

	if (map_mode && !bound.empty()) {
		if (tool == Tool::MOVE) {
			std::vector<LiftedMapObject> lifted = Make_Lifted_Map(bound);
			if (!lifted.empty()) {
				Take_Tool(tool);
				State.LiftedMap = std::move(lifted);
				State.Once = true;
				return;
			}
		} else {
			Remove_Map(bound);
			// Also remove any unbound skirmish starting units that were selected alongside bound objects.
			std::vector<FootClass *> const rest = Selection();
			if (!rest.empty()) Remove(rest);
			return;
		}
	}

	if (units.empty()) {
		Take_Tool(tool);
		if (CurrentObject.Count()) Refuse("Only units free on the ground can be changed.");
	} else if (tool == Tool::MOVE) {
		Take_Tool(tool);
		State.Lifted = units;
		State.Once = true;
	} else {
		Remove(units);
	}
}


void Apply_Ground_Outcome(Ground::Outcome res, std::string const & msg)
{
	if (Ground::Tool_Active()) {
		Take_Tool(Tool::GROUND);
	} else if (State.Using == Tool::GROUND) {
		State.Using = Tool::ORDERS;
	}
	switch (res) {
	case Ground::Outcome::REFUSED:
		if (!msg.empty()) Refuse("%s", msg.c_str());
		break;
	case Ground::Outcome::OK:
		if (!msg.empty()) Say("%s", msg.c_str());
		else State.Message[0] = 0;
		break;
	case Ground::Outcome::OPEN_MAP_SIZE:
		Clear_Tool();
		SpecialDialog = SDLG_MAP_SIZE;
		break;
	case Ground::Outcome::RESTART_NEEDED:
		Clear_Tool();
		State.RestartFromProject = true;
		State.AfterRestart = Action::NONE;
		Set_Map_Text(MapSession::Project().Text().Bytes());
		if (!msg.empty()) Say("%s", msg.c_str());
		break;
	case Ground::Outcome::NONE:
	default:
		break;
	}
}


ObjectClass * Object_Under_Click(Press const & press)
{
	if (press.Object && press.Object->IsActive && !press.Object->IsInLimbo) return press.Object;
	if (!Valid_Cell(press.Ground)) return nullptr;
	CellClass const & cell = Map[press.Ground];
	if (ObjectClass * b = cell.Cell_Building()) return b;
	if (ObjectClass * o = cell.Cell_Occupier()) return o;
	if (ObjectClass * t = cell.Cell_Terrain()) return t;
	return nullptr;
}


void Use_Tool(Press const & press)
{
	if (State.Using == Tool::PICK) {
		Use_Pick(press);
		return;
	}
	if (State.Using == Tool::GROUND) {
		if (!Can_Edit_Ground_Now()) {
			Refuse("%s", Ground_Blocked_Reason(State.Control.State, State.Time, MapSession::Is_Open()));
			return;
		}
		std::string msg;
		Ground::Outcome const res = Ground::Supports_Drag()
			? Ground::Begin_Drag(press.Ground, msg)
			: Ground::Click_Map(press.Ground, msg);
		Apply_Ground_Outcome(res, msg);
		return;
	}
	if (State.Using == Tool::FEATURE) {
		if (!Can_Edit_Ground_Now()) {
			Refuse("%s", Ground_Blocked_Reason(State.Control.State, State.Time, MapSession::Is_Open()));
			return;
		}
		std::string msg;
		bool const ok = Objects::Supports_Drag()
			? Objects::Begin_Drag(press.Ground, msg)
			: Objects::Click_Map(press.Ground, msg);
		if (ok) {
			if (!msg.empty()) Say("%s", msg.c_str());
			else State.Message[0] = 0;
		} else if (!msg.empty()) {
			Refuse("%s", msg.c_str());
		}
		return;
	}
	if (State.Using == Tool::PLACE) {
		Place(press.Ground);
		return;
	}
	if (State.LiftedStart >= 0 || !State.LiftedMap.empty()) {
		Set_Down_Map(press.Ground);
		return;
	}
	if (!State.Lifted.empty()) {
		Set_Down(press.Ground);
		return;
	}

	// Copy / Remove / Move waiting for a map click.
	if (State.Using == Tool::COPY) {
		if (On_Features_Tab() && Can_Edit_Ground_Now()) {
			std::string msg;
			if (Objects::Copy_At(press.Ground, msg)) {
				Take_Tool(Tool::FEATURE);
				if (!msg.empty()) Say("%s", msg.c_str());
				else State.Message[0] = 0;
			} else if (!msg.empty()) {
				Refuse("%s", msg.c_str());
			}
			return;
		}
		ObjectClass * const target = Object_Under_Click(press);
		if (target && target->Is_Techno()) {
			State.Message[0] = 0;
			Copy_Object(*target);
			return;
		}
		if (Can_Edit_Ground_Now()) {
			std::string msg;
			if (Objects::Copy_At(press.Ground, msg)) {
				State.Tab = FEATURES_TAB;
				Take_Tool(Tool::FEATURE);
				if (!msg.empty()) Say("%s", msg.c_str());
				else State.Message[0] = 0;
				return;
			}
		}
		Refuse("There is nothing to copy here.");
		return;
	}

	if (State.Using == Tool::REMOVE) {
		if (On_Features_Tab() && Can_Edit_Ground_Now()) {
			std::string msg;
			if (Objects::Remove_At(press.Ground, press.Object, msg)) {
				if (!msg.empty()) Say("%s", msg.c_str());
			} else if (!msg.empty()) {
				Refuse("%s", msg.c_str());
			}
			return;
		}
		ObjectClass * const target = Object_Under_Click(press);
		if (Can_Edit_Ground_Now() && target) {
			if (MapObjects::ObjectRef const ref = Find_Bound_Ref(target); ref.Valid()) {
				State.Message[0] = 0;
				Remove_Map({ref});
				return;
			}
		}
		FootClass * const unit = Editable(target);
		if (!unit) {
			Refuse(target ? "Only units free on the ground can be changed." : "There is nothing to remove here.");
			return;
		}
		State.Message[0] = 0;
		Remove({unit});
		return;
	}

	// Tool::MOVE picking an object (or start position on Features tab).
	if (Can_Edit_Ground_Now()) {
		if (On_Features_Tab() && Valid_Cell(press.Ground)) {
			int const start = MapObjects::Find_Start_At(MapSession::Project().Text(), {press.Ground.X, press.Ground.Y});
			if (start >= 0) {
				State.LiftedStart = start;
				State.Message[0] = 0;
				return;
			}
			if (auto const tref = MapObjects::Find_Terrain_At(MapSession::Project().Text(), {press.Ground.X, press.Ground.Y})) {
				State.LiftedMap = Make_Lifted_Map({*tref});
				State.Message[0] = 0;
				return;
			}
			Refuse("Click a tree or start position to move.");
			return;
		}
		ObjectClass * const target = Object_Under_Click(press);
		if (target) {
			if (MapObjects::ObjectRef const ref = Find_Bound_Ref(target); ref.Valid()) {
				State.LiftedMap = Make_Lifted_Map({ref});
				if (!State.LiftedMap.empty()) {
					MapObjects::Select_Live({ref});
					State.Message[0] = 0;
					return;
				}
			}
		}
	}

	FootClass * const unit = Editable(press.Object);
	if (!unit) {
		Refuse(press.Object ? "Only units free on the ground can be changed." : "There is no unit here.");
		return;
	}
	State.Message[0] = 0;
	State.Lifted = {unit};
	Select(State.Lifted);
}


void Activate(Hit hit)
{
	if (!Can(hit.Id)) return;
	switch (hit.Id) {
	case Action::PLAY: Advance(false); break;
	case Action::STEP: Advance(true); break;
	case Action::RESET:
		if (MapSession::Is_Ahead_Of_Battle() || MapSession::Is_Ground_Dirty() || State.ReloadOnReset) {
			Clear_Tool();
			State.RestartFromProject = true;
			State.AfterRestart = Action::NONE;
			Set_Map_Text(MapSession::Project().Text().Bytes());
			Say("Starting from the edited map...");
		} else {
			Set_Out(Point::START);
		}
		break;
	case Action::RETURN: Set_Out(Point::MARK); break;
	case Action::BOOKMARK:
		if (State.Time.Stands_On(Point::START) && MapSession::Is_Ground_Dirty()) {
			Clear_Tool();
			State.RestartFromProject = true;
			State.AfterRestart = Action::BOOKMARK;
			Set_Map_Text(MapSession::Project().Text().Bytes());
			break;
		}
		if (Keep(Point::MARK)) Say("Marked frame %d.", static_cast<int>(Frame));
		break;
	case Action::SCRIPTING:
		Release_Search_Focus();
		if (State.Using == Tool::PICK) {
			Drop_Tool();
		} else {
			Clear_Tool();
			SpecialDialog = SDLG_SCRIPTING;
		}
		break;
	case Action::SETTINGS:
		Release_Search_Focus();
		Clear_Tool();
		MapSettings::Request_Settings_Dialog();
		break;
	case Action::SAVE:
		Release_Search_Focus();
		Clear_Tool();
		if (!Save_Directly()) SpecialDialog = SDLG_MAP_SAVE;
		break;
	case Action::SAVE_AS:
		Release_Search_Focus();
		Clear_Tool();
		SpecialDialog = SDLG_MAP_SAVE;
		break;
	case Action::MOVE:
		if (!On_Ground_Tab()) Pick_Tool(Tool::MOVE);
		break;
	case Action::COPY:
		if (On_Ground_Tab()) {
			std::string msg;
			Ground::Outcome const res = Ground::Start_Copy(msg);
			Apply_Ground_Outcome(res, msg);
		} else {
			Pick_Tool(Tool::COPY);
		}
		break;
	case Action::REMOVE:
		if (On_Ground_Tab()) {
			std::string msg;
			Ground::Outcome const res = Ground::Start_Remove(msg);
			Apply_Ground_Outcome(res, msg);
		} else if (On_Features_Tab()) {
			if (State.Using == Tool::FEATURE && Objects::Is_Remove_Active()) {
				Clear_Tool();
			} else {
				Clear_Tool();
				std::string msg;
				if (Objects::Start_Remove(msg)) {
					Take_Tool(Tool::FEATURE);
					if (!msg.empty()) Say("%s", msg.c_str());
				} else if (!msg.empty()) {
					Refuse("%s", msg.c_str());
				}
			}
		} else {
			Pick_Tool(Tool::REMOVE);
		}
		break;
	case Action::UNDO:
		Undo();
		break;
	case Action::REDO:
		Redo();
		break;

	// What is in hand stays in hand across object tabs 0..3; crossing to or from Ground or Features puts the old tool away.
	// Clicking any tab ends an active search and opens that tab.
	case Action::TAB: {
		if (hit.Slot < 0 || hit.Slot >= EDITOR_TAB_COUNT) break;
		Clear_Search(false);
		bool const was_special = On_Ground_Tab() || On_Features_Tab();
		bool const now_special = (hit.Slot == GROUND_TAB || hit.Slot == FEATURES_TAB);
		if (was_special || now_special) {
			if (State.Tab != hit.Slot) Clear_Tool();
		} else if ((State.Using == Tool::GROUND && hit.Slot != GROUND_TAB)
			|| (State.Using == Tool::FEATURE && hit.Slot != FEATURES_TAB)) {
			Clear_Tool();
		}
		State.Tab = hit.Slot;
		if (!now_special) {
			Catalog();
			Turn_To(0);
		}
		break;
	}
	case Action::SIDE:
		if (On_Ground_Tab()) {
			Ground::Select_Kind(hit.Slot);
			break;
		}
		if (On_Features_Tab()) {
			Objects::Select_Kind(hit.Slot);
			break;
		}
		if (std::find(State.Seats.begin(), State.Seats.end(), hit.Slot) == State.Seats.end()) break;
		State.Owner = State.Choice = hit.Slot;
		Catalog();
		Turn_To(0);
		if (Has_Search_Query(State.SearchEdit.Text())) {
			State.SearchDirty = true;
			Rebuild_Search();
			++State.SearchRev;
		}
		break;
	case Action::PAGE:
		if (Search_Active()) {
			Ensure_Search_Built();
			State.SearchPage = std::clamp(State.SearchPage + hit.Slot, 0, std::max(0, int(State.SearchPages.size()) - 1));
			++State.SearchRev;
			break;
		}
		if (On_Ground_Tab()) Ground::Turn_Page(hit.Slot);
		else if (On_Features_Tab()) Objects::Turn_Page(hit.Slot);
		else Turn_To(State.Page + hit.Slot);
		break;
	case Action::VIEW_TOGGLE:
		Set_Palette_List_View(!State.ListView);
		break;
	case Action::CARD: {
		if (Search_Active()) {
			Ensure_Search_Built();
			std::vector<SearchItemSlot> const & items = Search_Page_Items();
			if (hit.Slot < 0 || hit.Slot >= int(items.size())) break;
			int const idx = items[size_t(hit.Slot)].ItemIndex;
			if (idx < 0 || idx >= int(State.SearchResults.size())) break;
			SearchResult const & res = State.SearchResults[size_t(idx)];
			if (res.Tab == GROUND_TAB) {
				if (!Can_Edit_Ground_Now()) {
					Refuse("%s", Ground_Blocked_Reason(State.Control.State, State.Time, MapSession::Is_Open()));
					break;
				}
				std::string msg;
				Ground::Outcome const out = Ground::Pick_Card(res.Kind, res.GroundCard, msg);
				Apply_Ground_Outcome(out, msg);
				break;
			}
			if (res.Tab == FEATURES_TAB) {
				if (!Can_Edit_Ground_Now()) {
					Refuse("%s", Ground_Blocked_Reason(State.Control.State, State.Time, MapSession::Is_Open()));
					break;
				}
				Clear_Tool();
				std::string msg;
				bool const ok = Objects::Pick_Card(res.Kind, res.FeatureCard, msg);
				if (ok && Objects::Tool_Active()) {
					Take_Tool(Tool::FEATURE);
					if (!msg.empty()) Say("%s", msg.c_str());
					else State.Message[0] = 0;
				} else if (!msg.empty()) {
					Refuse("%s", msg.c_str());
				}
				break;
			}
			if (!Owner() || !Type(res.Techno)) break;
			Clear_Tool();
			Take_Tool(Tool::PLACE);
			State.Held = res.Techno;
			break;
		}
		if (On_Ground_Tab()) {
			std::string msg;
			Ground::Outcome const res = Ground::Click_Card(hit.Slot, msg);
			Apply_Ground_Outcome(res, msg);
			break;
		}
		if (On_Features_Tab()) {
			std::string msg;
			bool const ok = Objects::Click_Card(hit.Slot, msg);
			if (ok && Objects::Tool_Active()) {
				Take_Tool(Tool::FEATURE);
				if (!msg.empty()) Say("%s", msg.c_str());
				else State.Message[0] = 0;
			} else if (!msg.empty()) {
				Refuse("%s", msg.c_str());
			}
			break;
		}
		size_t const index = size_t(State.Page) * size_t(State.Places) + size_t(hit.Slot);
		Model model;
		if (State.ListView) {
			if (index >= State.ListCatalog.size() || !State.ListCatalog[index].Item.Valid()) break;
			model = State.ListCatalog[index].Item;
		} else {
			if (index >= State.Catalog.size() || !State.Catalog[index].Valid()) break;
			model = State.Catalog[index];
		}
		Clear_Tool();
		Take_Tool(Tool::PLACE);
		State.Held = model;
		break;
	}
	default: break;
	}
}


// What the player can do next, for as long as there is nothing newer to say.
std::string Advice()
{
	if (State.Using == Tool::PICK) {
		return !State.PickReq.Hint.empty() ? State.PickReq.Hint : "Click on the map. Right-click or Escape to finish.";
	}
	if (Scripting_Pending()) {
		return "Reset to try the changes.";
	}
	if (State.Control.State == Mode::FINISHED) {
		return State.Time.Can_Return(Point::MARK) ? "The battle is over. Reset it, or go back to the mark." : "The battle is over. Reset it to go on.";
	}
	if (State.Using == Tool::GROUND) {
		bool warn = false;
		return Ground::Advice(warn);
	}
	if (State.Using == Tool::FEATURE) {
		bool warn = false;
		return Objects::Advice(warn, nullptr, Owner());
	}
	switch (State.Using) {
	case Tool::PLACE: {
		TechnoTypeClass const * const type = Type(State.Held);
		HouseClass const * const house = Owner();
		if (!type || !house) break;
		if (Can_Edit_Ground_Now()) {
			bool warn = false;
			return Objects::Advice(warn, type, house);
		}
		std::string const side = house == PlayerPtr ? "you"
			: (Objects::Is_Passive_House(house) || Session.Type == GAME_NORMAL ? house->Class->Name() : (char const *)house->IniName);
		return std::string(type->Full_Name()) + " for " + side + ": click open ground. Right-click to stop.";
	}
	case Tool::MOVE:
		return (State.Lifted.empty() && State.LiftedMap.empty() && State.LiftedStart < 0)
			? "Click what to move. Right-click to stop."
			: "Click where to set down. Right-click to cancel.";
	case Tool::COPY: return "Click what to copy. Right-click to stop.";
	case Tool::REMOVE: return "Click what to remove. Right-click to stop.";
	default: break;
	}
	if (On_Ground_Tab()) {
		if (!Can_Edit_Ground_Now()) return Ground_Blocked_Reason(State.Control.State, State.Time, MapSession::Is_Open());
		return "Pick a ground tool in the sidebar, then click the map.";
	}
	if (On_Features_Tab()) {
		if (!Can_Edit_Ground_Now()) return Ground_Blocked_Reason(State.Control.State, State.Time, MapSession::Is_Open());
		return "Pick a feature in the sidebar, then click the map.";
	}
	if (State.Time.Changed && !State.Changes.empty()) return "The mark does not hold these changes. Press Mark again to keep them.";
	if (!OutList.empty()) return "Your orders are carried out once time runs.";
	if (Can_Edit_Ground_Now() && !MapObjects::Live_Selected().empty()) {
		ObjectClass const * const first = First_Selected_Techno();
		return (first && first->Owner_HouseClass() == PlayerPtr)
			? "Give orders, change properties below, or use the sidebar tools."
			: "Change properties below, or use the sidebar tools.";
	}
	if (std::vector<FootClass *> const units = Selection(); !units.empty()) {
		return units.front()->House == PlayerPtr ? "Give orders, or use the tools in the sidebar."
			: "The tools in the sidebar move, copy or remove it.";
	}
	return On_Building_Tab()
		? "Pick a building in the sidebar, then click the map to place it."
		: "Pick a unit in the sidebar, then click the map to place it.";
}


bool Is_Message_Fresh()
{
	return State.Message[0] && Now_Ms() < State.MessageUntil;
}


// The line below the bar: the last thing said for a while, then what to do next. Nothing while the battle runs.
std::string Line()
{
	if (Is_Message_Fresh()) return State.Message;
	if (State.Using == Tool::PICK) return Advice();
	if (Scripting_Pending()) return "Reset to try the changes.";
	return Palette_Shown() ? Advice() : "";
}


void Mark_Cell(Surface & surface, Cell const & cell, bool open)
{
	if (!Valid_Cell(cell)) return;
	Point2D center;
	if (!TacticalMap->Coord_To_Pixel(Map[cell].Cell_Coord(), center)) return;
	center = Observer_Zoom_View_To_Screen(center + TacticalRect.Top_Left());
	Rect const & clip = Tactical_Screen_Rect();
	int const dx = int(std::lround(ISO_TILE_PIXEL_W * Camera_Zoom() * 0.5f));
	int const dy = int(std::lround(ISO_TILE_PIXEL_H * Camera_Zoom() * 0.5f));
	int const color = open ? DSurface::Build_Hicolor_Pixel(153, 255, 181) : DSurface::Build_Hicolor_Pixel(255, 105, 83);
	Video_Ui_Scope_Rect(center.X - dx - 2, center.Y - dy - 2, 2 * dx + 5, 2 * dy + 5);
	auto stroke = [&](Point2D const & a, Point2D const & b) {
		Point2D const shift(0, 2);
		surface.Draw_Line(clip, a + shift, b + shift, 0);
		surface.Draw_Line(clip, a + Point2D(0, 1), b + Point2D(0, 1), color);
		surface.Draw_Line(clip, a, b, color);
	};
	for (int sx : {-1, 1}) {
		for (int sy : {-1, 1}) stroke(center + Point2D(dx * sx, 0), center + Point2D(0, dy * sy));
		if (!open) stroke(center - Point2D(5, sx * 5), center + Point2D(5, sx * 5));
	}
}


bool On_Battlefield(Point2D const & point)
{
	return Tactical_Screen_Rect().Is_Point_Within(point) && !Hud_Panel_At(point);
}


// Shows where the next click would set something down.
void Mark_Ground(Surface & surface, Point2D const & pointer)
{
	if (!Using_Tool() || !On_Battlefield(pointer)) return;
	Cell const cell = TacticalMap->Pixel_To_Cell(Observer_Zoom_Screen_To_View(pointer));
	if (State.Using == Tool::PLACE) {
		if (!Can_Edit_Ground_Now() && Type(State.Held) && Owner()) {
			Mark_Cell(surface, cell, Open_Cell(cell, *Type(State.Held), Owner()));
		}
	} else if (State.LiftedStart >= 0) {
		bool const ok = Valid_Cell(cell);
		Mark_Cell(surface, cell, ok);
		if (ok) Draw_Field_Plate(surface, cell, State.LiftedStart + 1, true, true);
	} else if (!State.LiftedMap.empty()) {
		PlannedMapMove const plan = Plan_Map_Move(cell);
		if (plan.Cells.size() != State.LiftedMap.size()) {
			Mark_Cell(surface, cell, false);
		} else {
			for (MapLand::Place const & p : plan.Footprint) {
				Draw_Field_Diamond(surface, Cell(p.X, p.Y), 0.44f, 0.92f, 0.58f, 0.22f, 0.88f, 1.0f);
			}
		}
	} else if (!State.Lifted.empty()) {
		std::vector<Cell> const plan = Plan(cell);
		if (plan.empty()) Mark_Cell(surface, cell, false);
		for (Cell const & at : plan) Mark_Cell(surface, at, true);
	}
}

}


bool Available(bool observing)
{
	return Session_Check(observing).Allowed();
}


void Request()
{
	State = Studio{};
	RestoreSessionType = Session.Type;
	RestoreOptions = Session.Options;
	RestoreShroud = Session.Options.Shroud;
	RestoreFog = Session.Options.FogOfWar;
	RestoreCampaignDifficulty = Session.CampaignDifficulty;
	RestoreCampaignCDifficulty = Session.CampaignCDifficulty;
	RestoreAddon = Get_Required_Addon();
	RestoreFirestorm = Addon_Enabled(ADDON_FIRESTORM);
	RestoreEnvironment = Environment;
	RestoreSpecialShroud = Special.IsShroud;
	Session.Options.Shroud = false;
	Session.Options.FogOfWar = false;
	Requested = true;
	if (Holo_Shot_Live_Play()) Shot_Begin();
}


bool Pending()
{
	return Requested;
}


void Note_Scenario_Start(char const * filename)
{
	if (!Requested) return;
	State.StartSeed = Seed;
	State.StartRandom = Scen->RandomNumber;
	State.StartLifeforms = Scenario_Get_Lifeforms_Override();
	State.StartComputerNames.clear();
	for (int i = 0; i < Session.Computers.Count(); ++i) {
		State.StartComputerNames.emplace_back(Session.Computers[i] ? Session.Computers[i]->Name : "");
	}
	State.MapBytes = Read_Raw_File(filename);
	State.LastGoodMapBytes = State.MapBytes;
}


std::string const * Map_Text()
{
	return State.MapBytes ? &*State.MapBytes : nullptr;
}


void Set_Map_Text(std::string bytes)
{
	if (!Active()) return;
	State.MapBytes = std::move(bytes);
	State.RestartDue = true;
}


bool Is_Restart_Due()
{
	return State.RestartDue;
}


std::string Restart_Note()
{
	return State.RestartNote;
}


void Begin()
{
	if (!Requested) return;
	if (PlayerPtr && ScenarioActive && TacticalMap) State.Control.Start(true, Session_Check(PlayerPtr->IsObserver));
	if (!Active()) {
		End();
		return;
	}
	Requested = false;
	Achievements_Match_Loaded();
	Clear_Input();
	Freeze();

	// The whole battlefield lies open, and so does the minimap.
	if (Scen->Special.IsShroud || Special.IsShroud) {
		Scen->Special.IsShroud = Special.IsShroud = false;
		Map.Reveal_The_Map(false);
	}
	Scen->IsFreeRadar = true;
	PlayerPtr->Recalc_Radar_Availability();
	Show_The_World();
	MapSession::Begin();
	Ground::Reset_Session();
	Objects::Reset_Session();
	State.SearchEdit.Configure_Text(80, "");
	State.SearchEdit.Clear();
	State.SearchFocused = false;
	State.SearchDirty = true;
	State.ListView = Load_List_View_Setting();
	Catalog();
	DebugString("LivePlay: ready at frame=%d seats=%d vehicles=%d list=%d\n", static_cast<int>(Frame),
		int(State.Seats.size()), int(State.Catalog.size()), int(State.ListView));
}


void End()
{
	bool const was_pending = Pending();
	bool const was_active = Active();
	if (was_pending || was_active) {
		Session.Type = RestoreSessionType;
		Session.Options = RestoreOptions;
		Session.Options.Shroud = RestoreShroud;
		Session.Options.FogOfWar = RestoreFog;
		Session.CampaignDifficulty = RestoreCampaignDifficulty;
		Session.CampaignCDifficulty = RestoreCampaignCDifficulty;
		Environment = RestoreEnvironment;
		Special.IsShroud = RestoreSpecialShroud;
		if (Scen) Scen->Special.IsShroud = RestoreSpecialShroud;
		Disable_Addon(ADDON_ANY);
		Set_Required_Addon(RestoreAddon);
		if (RestoreAddon != ADDON_BASE_GAME && Addon_Installed(RestoreAddon)) Enable_Addon(RestoreAddon);
		if (RestoreFirestorm && Addon_Installed(ADDON_FIRESTORM)) Enable_Addon(ADDON_FIRESTORM);
	}
	Requested = false;
	if (!was_active) {
		if (was_pending) State = Studio{};
		return;
	}
	Release();
	Ground::Reset_Session();
	Objects::Reset_Session();
	MapSession::End();
	Clear_Pick_Overlay();
	Discard_Bookmarks();
	Release_Bar();
	State = Studio{};
	DebugString("LivePlay: ended\n");
}


bool Active()
{
	return State.Control.Active();
}


bool Editing()
{
	return State.Control.Editing();
}


bool Is_Returnable()
{
	return Returnable;
}


bool Keeps_In_Mind(AbstractClass const & other)
{
	return other.As_TechnoClass() || other.RTTI == RTTI_TEAM || other.RTTI == RTTI_BULLET || other.RTTI == RTTI_HOUSE;
}


bool Using_Tool()
{
	if (State.Using == Tool::PICK) return Editing();
	return (State.Control.State == Mode::EDIT || State.Control.State == Mode::STEP) && State.Using != Tool::ORDERS;
}


void Drop_Tool()
{
	if (State.Using == Tool::PICK) {
		MapSession::Finish_Pick({});
		Clear_Tool();
		SpecialDialog = SDLG_SCRIPTING;
		return;
	}
	Clear_Tool();
}


TechnoTypeClass const * Held_Unit_Type()
{
	return (Using_Tool() && State.Using == Tool::PLACE) ? Type(State.Held) : nullptr;
}


std::vector<BarOption> Editor_Bar_Options()
{
	if (!Palette_Shown()) return {};
	if (Using_Tool()) {
		if (State.Using == Tool::GROUND) return Ground::Tool_Options();
		if (State.Using == Tool::FEATURE) return Objects::Feature_Options();
		if (State.Using == Tool::PLACE && Can_Edit_Ground_Now()) {
			return Objects::Place_Options(Held_Unit_Type(), On_Building_Context());
		}
		return {};
	}
	if (Can_Edit_Ground_Now()) {
		return Objects::Selection_Options(State.Seats);
	}
	return {};
}


bool Run_Editor_Bar_Option(BarAction action, int value)
{
	if (!Palette_Shown() || Ground::Is_Dragging() || Objects::Is_Dragging()) return false;
	if (Using_Tool() && State.Using == Tool::GROUND) return Ground::Apply_Option(action, value);
	std::string msg;
	bool const ok = Objects::Apply_Option(action, value, State.Seats,
		Using_Tool() && State.Using == Tool::PLACE, msg);
	if (ok && !msg.empty()) Say("%s", msg.c_str());
	return ok;
}


bool Can(Action id)
{
	if (State.Using == Tool::PICK && id != Action::SCRIPTING) return false;		// The page waits for its answer.
	bool const map_ok = Can_Edit_Ground_Now();
	bool const searching = Search_Active();
	if (On_Ground_Tab()) {
		switch (id) {
		case Action::MOVE: return false;
		case Action::COPY:
		case Action::REMOVE: return map_ok;
		case Action::CARD: return searching ? (State.Control.State == Mode::EDIT || State.Control.State == Mode::STEP) : map_ok;
		default: break;
		}
	} else if (On_Features_Tab()) {
		switch (id) {
		case Action::MOVE:
		case Action::COPY:
		case Action::REMOVE: return map_ok;
		case Action::CARD: return searching ? (State.Control.State == Mode::EDIT || State.Control.State == Mode::STEP) : map_ok;
		default: break;
		}
	}
	bool const can_undo = !State.Changes.empty() || (map_ok && !MapSession::Project().Undo_Name().empty());
	bool const can_redo = map_ok && !MapSession::Project().Redo_Name().empty();
	bool const ahead = MapSession::Is_Ahead_Of_Battle() || MapSession::Is_Ground_Dirty() || State.ReloadOnReset;
	return Allowed(id, State.Control.State, State.Time, can_undo, MapSession::Is_Open(), ahead, can_redo);
}


void Want(Hit hit)
{
	if (hit != State.Clicked) State.Clicked = {};	// Something else in between, so the next click on that button is a new one.
	if (!Can(hit.Id)) {
		bool const file_action = hit.Id == Action::SCRIPTING || hit.Id == Action::SETTINGS
			|| hit.Id == Action::SAVE || hit.Id == Action::SAVE_AS;
		bool const advise = State.Using == Tool::PICK
			|| (State.Control.State == Mode::FINISHED && !file_action && !On_Ground_Tab() && !On_Features_Tab());
		Refuse("%s", (advise ? Advice() : Explain(hit.Id).Body).c_str());
		return;
	}
	if (hit.Id == Action::TAB) {
		if (hit.Slot < 0 || hit.Slot >= EDITOR_TAB_COUNT) return;
		if ((hit.Slot == GROUND_TAB || hit.Slot == FEATURES_TAB) && !MapSession::Is_Open()) {
			Refuse("A random map has no file.");
			return;
		}
	}
	if (State.Control.Running() && hit.Id != Action::BOOKMARK) {
		State.Control.Request_Pause();
		if (hit.Id == Action::PLAY) return;
	}
	State.Wish = hit;
}


void Click_Button(Hit hit)
{
	ULONGLONG const now = Now_Ms();
	if (hit == State.Clicked && now < State.ClickedUntil && !Repeats(hit.Id)) return;
	State.Clicked = hit;
	State.ClickedUntil = now + GetDoubleClickTime();
	if (Can(hit.Id)) Shell_Play_Sound(SHELL_SFX_SELECT);
	Want(hit);
}


Help Explain(Action id)
{
	Timeline const & time = State.Time;
	bool const over = State.Control.State == Mode::FINISHED;
	bool const ahead = MapSession::Is_Ahead_Of_Battle();
	bool const has_file = MapSession::Is_Open();
	switch (id) {
	case Action::PLAY:
		if (State.Control.Running()) return {"Pause", "SPACE", "Holds time, to change things, to give orders or to look around."};
		return {"Play", "SPACE", over ? "The battle is over."
			: ahead && !time.Stands_On(Point::START) ? "Lets the earlier battle run on. Reset to try your changes."
			: time.Stands_On(Point::START) ? "Keeps this setup and starts the battle. Reset brings the setup back." : "Lets time run on from here."};
	case Action::STEP:
		return {"One frame", ".", over ? "The battle is over." : "Lets a single frame run, then holds time again."};
	case Action::RESET:
		return {"Reset", "CTRL+R", (ahead || MapSession::Is_Ground_Dirty() || State.ReloadOnReset) ? "Starts the battle again with your map changes."
			: time.Can_Return(Point::START) ? "Back to the starting setup, with everything you placed there."
			: time.Frame(Point::START) < 0 ? "Nothing to go back to yet. Play keeps the starting setup for you." : "This is the starting setup."};
	case Action::RETURN:
		return {"Back to the mark", "CTRL+B", time.Can_Return(Point::MARK) ? "Back to frame " + std::to_string(time.Frame(Point::MARK)) + " as you marked it."
			+ (ahead ? " Reset to try your changes." : (time.Changed ? " What you changed since is lost. Press Mark first to keep it." : ""))
			: time.Frame(Point::MARK) < 0 ? "Nothing is marked yet." : "The battle stands on the mark."};
	case Action::BOOKMARK:
		return {"Mark", "CTRL+M", over ? "The battle is over." : "Remembers this moment as it is now, to come back to it. A new mark takes the place of the last. The starting setup stays."};
	case Action::SCRIPTING:
		return {"Scripting", "F6", !has_file ? "A random map has no file."
			: State.Control.Running() ? "Pause time to edit triggers, teams and scripts."
			: "Edit triggers, teams, scripts, AI triggers, variables, houses and waypoints."};
	case Action::SETTINGS:
		return {"Settings", "F7", !has_file ? "A random map has no file."
			: State.Control.Running() ? "Pause time to edit map settings."
			: "Edit map title, author, lighting, special flags and mission options."};
	case Action::SAVE:
		return {"Save", "CTRL+S", !has_file ? "A random map has no file."
			: State.Control.Running() ? "Pause time to save the map."
			: MapSession::Is_Own_File() ? "Writes your changes to this map file." : "Saves a copy of this map under a new name."};
	case Action::SAVE_AS:
		return {"Save as", "CTRL+SHIFT+S", !has_file ? "A random map has no file."
			: State.Control.Running() ? "Pause time to save the map under a new name."
			: "Saves a copy of this map under a new name."};
	case Action::MOVE:
		if (On_Ground_Tab()) return {"Move", "", "Switch to an object or features tab to move things."};
		if (On_Features_Tab()) {
			bool const ok = Can_Edit_Ground_Now();
			return {"Move", "", ok ? "Moves a tree or start position to another cell."
				: Ground_Blocked_Reason(State.Control.State, time, has_file)};
		}
		return {"Move", "", over ? "The battle is over." : "Moves the selected objects, or the one you click next."};
	case Action::COPY:
		if (On_Ground_Tab()) {
			bool const ok = Can_Edit_Ground_Now();
			return {"Copy area", "CTRL+C", ok ? "Click two corners to copy ground, overlays and map objects, then click to paste."
				: Ground_Blocked_Reason(State.Control.State, time, has_file)};
		}
		if (On_Features_Tab()) {
			bool const ok = Can_Edit_Ground_Now();
			return {"Copy", "CTRL+C", ok ? "Picks up the tree, wall, overlay, smudge or start position you click next."
				: Ground_Blocked_Reason(State.Control.State, time, has_file)};
		}
		return {"Copy", "CTRL+C", over ? "The battle is over." : "Places more of the selected object, or of the one you click next, for the same side."};
	case Action::REMOVE:
		if (On_Ground_Tab()) {
			bool const ok = Can_Edit_Ground_Now();
			return {"Remove", "DEL", ok ? "Clears the cliff, shore, road, bridge or tunnel you click next."
				: Ground_Blocked_Reason(State.Control.State, time, has_file)};
		}
		if (On_Features_Tab()) {
			bool const ok = Can_Edit_Ground_Now();
			return {"Remove", "DEL", ok ? "Clears the tree, wall, Tiberium, overlay, smudge or start position you click next."
				: Ground_Blocked_Reason(State.Control.State, time, has_file)};
		}
		return {"Remove", "DEL", over ? "The battle is over." : "Takes the selected objects off the map, or those you click next."};
	case Action::UNDO: {
		if (over) return {"Undo", "CTRL+Z", "The battle is over."};
		if (!State.Changes.empty() && (!Can_Edit_Ground_Now() || State.Changes.back().AfterMapRev == MapSession::Revision())) {
			return {"Undo", "CTRL+Z", "Takes back the last unit change in this pause."};
		}
		if (Can_Edit_Ground_Now()) {
			std::string const what = MapSession::Project().Undo_Name();
			return {"Undo", "CTRL+Z", !what.empty() ? ("Takes back: " + what + ". Ctrl+Y brings it back.")
				: (!OutList.empty() ? "Undo does not take back orders. A unit follows the last one it is given."
					: "There is nothing to take back.")};
		}
		if (On_Ground_Tab() || On_Features_Tab()) {
			return {"Undo", "CTRL+Z", Ground_Blocked_Reason(State.Control.State, time, has_file)};
		}
		return {"Undo", "CTRL+Z", !OutList.empty() ? "Undo does not take back orders. A unit follows the last one it is given."
			: "There is nothing to take back. Play and Mark make changes final."};
	}
	case Action::REDO: {
		if (Can_Edit_Ground_Now()) {
			std::string const what = MapSession::Project().Redo_Name();
			return {"Redo", "CTRL+Y", !what.empty() ? ("Brings back: " + what + ".") : "There is nothing to redo."};
		}
		return {"Redo", "CTRL+Y", (On_Ground_Tab() || On_Features_Tab())
			? Ground_Blocked_Reason(State.Control.State, time, has_file)
			: "There is nothing to redo."};
	}
	case Action::CARD:
		if ((On_Ground_Tab() || On_Features_Tab()) && !Can_Edit_Ground_Now()) {
			return {On_Ground_Tab() ? "Ground" : "Features", "", Ground_Blocked_Reason(State.Control.State, time, has_file)};
		}
		return {"", "", over ? "The battle is over." : ""};
	default: return {"", "", over ? "The battle is over." : ""};
	}
}


bool Palette_Shown()
{
	return Active() && !State.Control.Running();
}


Tool Tool_In_Hand()
{
	return Using_Tool() ? State.Using : Tool::ORDERS;
}


int Palette_Tab()
{
	return State.Tab;
}


std::vector<int> const & Palette_Sides()
{
	return State.Seats;
}


int Palette_Side()
{
	return Owner() ? State.Owner : -1;
}


void Palette_Fit(int places)
{
	State.Places = std::max(1, places);
	Turn_To(State.Page);
	Ground::Fit(places);
	Objects::Fit(places);
}


int Palette_Page()
{
	if (Search_Active()) {
		Ensure_Search_Built();
		return std::clamp(State.SearchPage, 0, std::max(0, int(State.SearchPages.size()) - 1));
	}
	if (On_Ground_Tab()) return Ground::Page();
	if (On_Features_Tab()) return Objects::Page();
	return State.Page;
}


int Palette_Pages()
{
	if (Search_Active()) {
		Ensure_Search_Built();
		return std::max(1, int(State.SearchPages.size()));
	}
	if (On_Ground_Tab()) return Ground::Pages();
	if (On_Features_Tab()) return Objects::Pages();
	size_t const total = State.ListView ? State.ListCatalog.size() : State.Catalog.size();
	return std::max(1, (static_cast<int>(total) + State.Places - 1) / State.Places);
}


TechnoTypeClass const * Palette_Type(int place)
{
	if (Search_Active() || On_Ground_Tab() || On_Features_Tab()) return nullptr;
	size_t const index = size_t(State.Page) * size_t(State.Places) + size_t(place);
	if (State.ListView) {
		return index < State.ListCatalog.size() ? Type(State.ListCatalog[index].Item) : nullptr;
	}
	return index < State.Catalog.size() ? Type(State.Catalog[index]) : nullptr;
}


bool Palette_In_Hand(TechnoTypeClass const * type)
{
	return type && State.Using == Tool::PLACE && Type(State.Held) == type;
}


bool Palette_Is_Building_Context()
{
	return On_Building_Context();
}


bool Can_Edit_Map_Text()
{
	return Can_Edit_Ground_Now();
}


char const * Map_Edit_Blocked_Reason()
{
	return Ground_Blocked_Reason(State.Control.State, State.Time, MapSession::Is_Open());
}


bool Palette_List_View()
{
	return State.ListView;
}


void Set_Palette_List_View(bool on)
{
	if (State.ListView == on) return;
	State.ListView = on;
	Save_List_View_Setting(on);
	if (Search_Active()) {
		Ensure_Search_Built();
		Repaginate_Search();
	}
	Turn_To(State.Page);
	++State.SearchRev;
	Map.Flag_To_Redraw();
}


bool Palette_List_Group_Break(int place)
{
	if (!State.ListView || Search_Active() || On_Ground_Tab() || On_Features_Tab() || place < 0) return false;
	size_t const index = size_t(State.Page) * size_t(State.Places) + size_t(place);
	return index < State.ListCatalog.size() && State.ListCatalog[index].GroupBreak;
}


std::vector<TechnoTypeClass const *> Tab_Techno_Entries(int tab)
{
	std::vector<TechnoTypeClass const *> out;
	if (tab < 0 || tab >= GROUND_TAB) return out;
	std::vector<Model> grid;
	std::vector<ListEntry> flat;
	Build_Techno_Tab(tab, grid, &flat);
	out.reserve(flat.size());
	for (ListEntry const & le : flat) {
		if (TechnoTypeClass const * const t = Type(le.Item)) out.push_back(t);
	}
	return out;
}


bool Search_Focused()
{
	return State.SearchFocused && Palette_Shown() && SpecialDialog == SDLG_NONE && !Shell_Screen_Is_Open();
}


void Focus_Search(bool select_all)
{
	if (!Palette_Shown() || State.Using == Tool::PICK || SpecialDialog != SDLG_NONE) return;
	State.SearchFocused = true;
	if (select_all) State.SearchEdit.Select_All();
	State.SearchLastOp = SearchEditOp::NONE;
	State.SearchLastCaret = State.SearchEdit.Caret_Pos();
	++State.SearchRev;
	Map.Flag_To_Redraw();
}


void Release_Search_Focus()
{
	if (!State.SearchFocused) return;
	State.SearchFocused = false;
	State.SearchLastOp = SearchEditOp::NONE;
	++State.SearchRev;
	Map.Flag_To_Redraw();
}


bool Search_Active()
{
	return Palette_Shown() && Has_Search_Query(State.SearchEdit.Text());
}


std::string const & Search_Text()
{
	return State.SearchEdit.Text();
}


void Clear_Search(bool keep_focus)
{
	bool const had_text = !State.SearchEdit.Text().empty();
	bool const had_focus = State.SearchFocused;
	if (had_text) {
		Record_Search_Undo(SearchEditOp::OTHER);
		State.SearchEdit.Clear();
		Finish_Search_Undo(SearchEditOp::NONE);
		State.SearchResults.clear();
		State.SearchGroups.clear();
		State.SearchPages.assign(1, {});
		State.SearchPage = 0;
		State.SearchDirty = false;
	}
	if (!keep_focus) State.SearchFocused = false;
	if (had_text || had_focus != State.SearchFocused) {
		++State.SearchRev;
		Map.Flag_To_Redraw();
	}
}


void Search_Char(wchar_t ch)
{
	if (!Search_Focused()) return;
	if (ch < 0x20 || ch == 0x7F) return;
	Record_Search_Undo(SearchEditOp::INSERT);
	if (State.SearchEdit.Push_Utf16(static_cast<char16_t>(ch))) {
		Finish_Search_Undo(SearchEditOp::INSERT);
		On_Search_Text_Changed();
	}
}


bool Search_Key(int key)
{
	if (!Search_Focused()) return false;
	if ((key & KN_RLSE_BIT) != 0) return true;
	int const code = key & 0xFF;
	if ((key & KN_BUTTON) != 0 || code == VK_LBUTTON || code == VK_RBUTTON || code == VK_MBUTTON) {
		return false;
	}
	bool const shift = (key & KN_SHIFT_BIT) != 0;
	bool const ctrl = (key & KN_CTRL_BIT) != 0 && (key & KN_ALT_BIT) == 0;

	if (code == VK_ESCAPE) {
		if (!State.SearchEdit.Text().empty()) {
			Clear_Search(true);
		} else {
			Release_Search_Focus();
		}
		return true;
	}
	if (ctrl) {
		if (code == 'F' || code == 'A') {
			State.SearchEdit.Select_All();
			++State.SearchRev;
			Map.Flag_To_Redraw();
			return true;
		}
		if (code == 'C') {
			std::string clip = State.SearchEdit.Copy();
			if (!clip.empty()) Search_Clipboard(true, clip);
			return true;
		}
		if (code == 'X') {
			if (State.SearchEdit.Has_Selection()) {
				Record_Search_Undo(SearchEditOp::OTHER);
				std::string clip = State.SearchEdit.Cut();
				Finish_Search_Undo(SearchEditOp::NONE);
				if (!clip.empty()) Search_Clipboard(true, clip);
				On_Search_Text_Changed();
			}
			return true;
		}
		if (code == 'V') {
			std::string clip;
			if (Search_Clipboard(false, clip)) {
				Record_Search_Undo(SearchEditOp::OTHER);
				if (State.SearchEdit.Paste(clip)) {
					Finish_Search_Undo(SearchEditOp::NONE);
					On_Search_Text_Changed();
				}
			}
			return true;
		}
		if (code == 'Z') {
			if (shift) Redo_Search_Text();
			else Undo_Search_Text();
			return true;
		}
		if (code == 'Y') {
			Redo_Search_Text();
			return true;
		}
	}

	switch (code) {
	case VK_LEFT:
		if (ctrl) State.SearchEdit.Move_Word_Left(shift);
		else State.SearchEdit.Move_Left(shift);
		State.SearchLastOp = SearchEditOp::NONE;
		++State.SearchRev;
		Map.Flag_To_Redraw();
		return true;
	case VK_RIGHT:
		if (ctrl) State.SearchEdit.Move_Word_Right(shift);
		else State.SearchEdit.Move_Right(shift);
		State.SearchLastOp = SearchEditOp::NONE;
		++State.SearchRev;
		Map.Flag_To_Redraw();
		return true;
	case VK_HOME:
		State.SearchEdit.Move_Home(shift);
		State.SearchLastOp = SearchEditOp::NONE;
		++State.SearchRev;
		Map.Flag_To_Redraw();
		return true;
	case VK_END:
		State.SearchEdit.Move_End(shift);
		State.SearchLastOp = SearchEditOp::NONE;
		++State.SearchRev;
		Map.Flag_To_Redraw();
		return true;
	case VK_BACK:
		Record_Search_Undo(SearchEditOp::ERASE);
		if (State.SearchEdit.Backspace(ctrl)) {
			Finish_Search_Undo(SearchEditOp::ERASE);
			On_Search_Text_Changed();
		}
		return true;
	case VK_DELETE:
		Record_Search_Undo(SearchEditOp::ERASE);
		if (State.SearchEdit.Delete(ctrl)) {
			Finish_Search_Undo(SearchEditOp::ERASE);
			On_Search_Text_Changed();
		}
		return true;
	default:
		// Swallow every other key (hotkeys, arrows, Space, F-keys) while typing in search.
		return true;
	}
}


void Search_Click_Caret(size_t byte_pos, bool extend_selection, bool double_click)
{
	if (!Palette_Shown() || State.Using == Tool::PICK || SpecialDialog != SDLG_NONE) return;
	State.SearchFocused = true;
	if (double_click) State.SearchEdit.Select_Word_At(byte_pos);
	else State.SearchEdit.Set_Caret(byte_pos, extend_selection);
	State.SearchLastOp = SearchEditOp::NONE;
	State.SearchLastCaret = State.SearchEdit.Caret_Pos();
	++State.SearchRev;
	Map.Flag_To_Redraw();
}


size_t Search_Caret_Pos()
{
	return State.SearchEdit.Caret_Pos();
}


size_t Search_Selection_Start()
{
	return State.SearchEdit.Selection_Start();
}


size_t Search_Selection_End()
{
	return State.SearchEdit.Selection_End();
}


bool Search_Has_Selection()
{
	return State.SearchEdit.Has_Selection();
}


std::uint64_t Search_Revision()
{
	return State.SearchRev;
}


void Search_Layout_Fit(float avail_h)
{
	float const clamped = std::max(160.0f, avail_h);
	if (std::fabs(clamped - State.SearchAvailH) > 0.5f) {
		State.SearchAvailH = clamped;
		if (Search_Active()) {
			Ensure_Search_Built();
			Repaginate_Search();
		}
	}
}


std::vector<SearchHeadingSlot> const & Search_Page_Headings()
{
	static std::vector<SearchHeadingSlot> const empty;
	if (!Search_Active()) return empty;
	Ensure_Search_Built();
	int const p = std::clamp(State.SearchPage, 0, std::max(0, int(State.SearchPages.size()) - 1));
	return p < int(State.SearchPages.size()) ? State.SearchPages[size_t(p)].Headings : empty;
}


std::vector<SearchItemSlot> const & Search_Page_Items()
{
	static std::vector<SearchItemSlot> const empty;
	if (!Search_Active()) return empty;
	Ensure_Search_Built();
	int const p = std::clamp(State.SearchPage, 0, std::max(0, int(State.SearchPages.size()) - 1));
	return p < int(State.SearchPages.size()) ? State.SearchPages[size_t(p)].Items : empty;
}


int Search_Result_Count()
{
	if (!Search_Active()) return 0;
	Ensure_Search_Built();
	return int(State.SearchResults.size());
}


int Search_Item_Tab(int item_index)
{
	Ensure_Search_Built();
	if (item_index < 0 || item_index >= int(State.SearchResults.size())) return -1;
	return State.SearchResults[size_t(item_index)].Tab;
}


TechnoTypeClass const * Search_Item_Techno(int item_index)
{
	Ensure_Search_Built();
	if (item_index < 0 || item_index >= int(State.SearchResults.size())) return nullptr;
	SearchResult const & r = State.SearchResults[size_t(item_index)];
	return r.Tab < GROUND_TAB ? Type(r.Techno) : nullptr;
}


bool Search_Item_Ground(int item_index, bool can_edit, Ground::CardInfo & out, bool full_name)
{
	Ensure_Search_Built();
	if (item_index < 0 || item_index >= int(State.SearchResults.size())) return false;
	SearchResult const & r = State.SearchResults[size_t(item_index)];
	if (r.Tab != GROUND_TAB) return false;
	out = r.GroundCard;
	if (!full_name) out.Name = Ground::Card_Short_Name(out.Name);
	out.Active = Ground::Card_Is_Active(out);
	out.Enabled = Ground::Card_Is_Enabled(out, can_edit);
	return true;
}


bool Search_Item_Feature(int item_index, bool can_edit, Objects::CardInfo & out)
{
	Ensure_Search_Built();
	if (item_index < 0 || item_index >= int(State.SearchResults.size())) return false;
	SearchResult const & r = State.SearchResults[size_t(item_index)];
	if (r.Tab != FEATURES_TAB) return false;
	out = r.FeatureCard;
	out.Active = Objects::Card_Is_Active(out);
	out.Enabled = can_edit;
	return true;
}


bool Search_Item_Tip(int item_index, char const * blocked_reason, std::string & title, std::string & stats, std::string & body)
{
	Ensure_Search_Built();
	if (item_index < 0 || item_index >= int(State.SearchResults.size())) return false;
	SearchResult const & r = State.SearchResults[size_t(item_index)];
	bool const can_edit = Can_Edit_Ground_Now();
	if (r.Tab == GROUND_TAB) {
		return Ground::Card_Tip_For(r.GroundCard, can_edit, blocked_reason, title, body);
	}
	if (r.Tab == FEATURES_TAB) {
		return Objects::Card_Tip_For(r.FeatureCard, can_edit, blocked_reason, title, body);
	}
	TechnoTypeClass const * const type = Type(r.Techno);
	HouseClass * const house = Owner();
	if (!type || !house) return false;
	title = type->Full_Name();
	stats = std::string(type->Name()) + "  -  " + std::to_string(type->Cost_Of(house)) + " CR";
	return true;
}


Box Panel_Bounds()
{
	return Panel_Visible() ? Bar_Bounds(Palette_Shown() || Is_Message_Fresh() || Scripting_Pending()) : Box{};
}


bool Over_Panel(Point2D const & screen)
{
	return Panel_Bounds().Contains(screen.X, screen.Y);
}


// Called from the game's own input, so a click is only noted here.
bool Take_Click(int key)
{
	int const button = key & 0xff;
	if ((button != KN_LMOUSE && button != KN_RMOUSE) || !Panel_Visible()) return false;
	bool const press = key == KN_LMOUSE;
	bool const rpress = key == KN_RMOUSE;
	if (button == KN_LMOUSE && (key & KN_RLSE_BIT)) {
		State.PickPainting = false;
		State.PickLastCell = CELL_NONE;
		if (State.Using == Tool::GROUND && (Ground::Is_Dragging() || State.Pressed.has_value())) {
			State.GroundDragRelease = true;
			if (Ground::Is_Dragging()) return true;
		}
		if (State.Using == Tool::FEATURE && (Objects::Is_Dragging() || State.Pressed.has_value())) {
			State.ObjectDragRelease = true;
			if (Objects::Is_Dragging()) return true;
		}
	}
	if (rpress && State.Using == Tool::GROUND && Ground::Is_Dragging()) {
		State.GroundDragCancel = true;
		State.GroundDragRelease = false;
		State.Pressed.reset();
		return true;
	}
	if (rpress && State.Using == Tool::FEATURE && Objects::Is_Dragging()) {
		State.ObjectDragCancel = true;
		State.ObjectDragRelease = false;
		State.Pressed.reset();
		return true;
	}
	Point2D const point(Keyboard->MouseQX, Keyboard->MouseQY);
	if (Over_Panel(point)) {
		if (press || rpress) Release_Search_Focus();
		Action const id = press ? Bar_Pick(point) : Action::NONE;
		if (id != Action::NONE) Click_Button({id});
		return true;		// Releases and right clicks too: nothing below the bar is meant.
	}
	if ((press || rpress) && On_Battlefield(point)) {
		Release_Search_Focus();
	}
	if (!press || !On_Battlefield(point)) return false;
	State.Clicked = {};
	if (!Using_Tool()) return false;
	if (!Editing()) return true;	// A step is under way, and what lies here can be gone after it.

	// The second half of a double click would set down again what the first has just lifted. Placing goes by every click,
	// for three soldiers share a cell.
	ULONGLONG const now = Now_Ms();
	if (now < State.UsedUntil && std::abs(point.X - State.UsedAt.X) <= GetSystemMetrics(SM_CXDOUBLECLK)
		&& std::abs(point.Y - State.UsedAt.Y) <= GetSystemMetrics(SM_CYDOUBLECLK)) return true;
	State.UsedAt = point;
	State.UsedUntil = (State.Using == Tool::PLACE || State.Using == Tool::PICK
		|| State.Using == Tool::GROUND || State.Using == Tool::FEATURE) ? 0 : now + GetDoubleClickTime();
	Press at{CELL_NONE, nullptr, point};
	Coord coord;
	bool fog = false;
	bool shadow = false;
	Map.Resolve_Point(Observer_Zoom_Screen_To_View(point) - TacticalRect.Top_Left(), at.Ground, coord, at.Object, fog, shadow);
	State.Pressed = at;
	return true;
}


// The editor's keys. Every other key does what it always does.
bool Take_Key(int key)
{
	if ((key & KN_RLSE_BIT) || !Panel_Visible()) return false;
	if (Search_Focused()) return Search_Key(key);
	State.Clicked = {};
	bool const held = Palette_Shown();
	if (State.Using == Tool::PICK) {
		if (key == KN_ESC || key == KN_F6) {
			Drop_Tool();
			return true;
		}
		if (key == KN_SPACE || key == (KN_SPACE | KN_CTRL_BIT) || key == KN_PERIOD
			|| key == (KN_R | KN_CTRL_BIT) || key == (KN_B | KN_CTRL_BIT) || key == (KN_M | KN_CTRL_BIT)
			|| key == KN_F7 || key == KN_F8 || key == (KN_F | KN_CTRL_BIT)
			|| key == (KN_S | KN_CTRL_BIT) || key == (KN_S | KN_CTRL_BIT | KN_SHIFT_BIT)
			|| key == (KN_C | KN_CTRL_BIT) || key == (KN_Z | KN_CTRL_BIT)
			|| key == (KN_Y | KN_CTRL_BIT) || key == (KN_Z | KN_CTRL_BIT | KN_SHIFT_BIT) || key == KN_DELETE) {
			return true;
		}
		return false;
	}
	switch (key) {
	case KN_F | KN_CTRL_BIT:
		if (held) Focus_Search(true);
		return held;
	case KN_SPACE:
	case KN_SPACE | KN_CTRL_BIT: Want({Action::PLAY}); return true;
	case KN_PERIOD: Want({Action::STEP}); return true;
	case KN_R | KN_CTRL_BIT: Want({Action::RESET}); return true;
	case KN_B | KN_CTRL_BIT: Want({Action::RETURN}); return true;
	case KN_M | KN_CTRL_BIT: Want({Action::BOOKMARK}); return true;
	case KN_F6: Want({Action::SCRIPTING}); return true;
	case KN_F7: Want({Action::SETTINGS}); return true;
	case KN_S | KN_CTRL_BIT: Want({Action::SAVE}); return true;
	case KN_S | KN_CTRL_BIT | KN_SHIFT_BIT: Want({Action::SAVE_AS}); return true;
	case KN_C | KN_CTRL_BIT:
		if (held && !On_Ground_Tab() && !On_Features_Tab() && State.Using == Tool::COPY
			&& First_Selected_Techno() != nullptr) {
			Clear_Tool();	// Only the button puts its tool away.
		}
		if (held) Want({Action::COPY});
		return held;
	case KN_V | KN_CTRL_BIT:
		if (held && On_Ground_Tab() && Can_Edit_Ground_Now() && Ground::Queue_Key(key)) return true;
		return false;
	case KN_Z | KN_CTRL_BIT:
		if (held) Want({Action::UNDO});
		return held;
	case KN_Y | KN_CTRL_BIT:
	case KN_Z | KN_CTRL_BIT | KN_SHIFT_BIT:
		if (held) {
			Want({Action::REDO});
			return true;
		}
		return false;
	case KN_DELETE:
		if (!held) return false;
		if (On_Ground_Tab() || On_Features_Tab()) {
			Want({Action::REMOVE});
			return true;
		}
		if (!CurrentObject.Count()) return false;
		if (Can_Edit_Ground_Now() && !MapObjects::Live_Selected().empty()) {
			if (State.Using == Tool::REMOVE) Clear_Tool();
			Want({Action::REMOVE});
			return true;
		}
		if (Selection().empty()) {		// The button would wait for a click now, but the key is for what is selected.
			Refuse("Only units free on the ground can be changed.");
			return true;
		}
		if (State.Using == Tool::REMOVE) Clear_Tool();
		Want({Action::REMOVE});
		return true;
	case KN_ESC:
		if (!Using_Tool()) return false;	// The options menu, as always.
		Drop_Tool();
		return true;
	default:
		if (held && State.Using == Tool::GROUND && Ground::Queue_Key(key)) return true;
		if (held && Objects::Queue_Key(key, Tool_In_Hand(), Can_Edit_Ground_Now(), On_Building_Context())) return true;
		return false;
	}
}


void Scripting_Closed()
{
	if (!Active()) return;
	Keyboard->Clear();
	Shell_Clear_Chars();
	if (MapSession::Has_Pending_Pick()) {
		MapSession::Request const req = MapSession::Take_Pending_Pick();
		if (req.What == MapSession::Pick::OBJECT_TAGS && !State.Time.Stands_On(Point::START)) {
			MapSession::Finish_Pick({});
			Refuse("Reset first.");
			return;
		}
		Clear_Tool();
		Take_Tool(Tool::PICK);
		State.PickReq = req;
		State.PickPainting = false;
		State.PickLastCell = CELL_NONE;
		State.Message[0] = 0;
		return;
	}
	MapLogic::Place look;
	if (MapSession::Take_Pending_Look_At(look)) {
		Look_At_Cell(Cell(look.X, look.Y));
	}
	if (MapSession::Is_Ahead_Of_Battle() && State.Time.Stands_On(Point::START)) {
		State.RestartFromProject = true;
		Set_Map_Text(MapSession::Project().Text().Bytes());
	}
}


void Save_As_Dialog()
{
	if (!Active() || !MapSession::Is_Open()) return;
	bool const own = MapSession::Is_Own_File();
	std::string const initial = Default_Save_Title(Shown_Name(Current_Map_Title_Raw()), own, MapName::MAX_TITLE_LEN);
	std::string saved_scenario, saved_bytes;
	if (!Shell_Map_Save_Dialog(Current_Map_Kind(), initial, MapSession::Project().Text().Bytes(), saved_scenario, saved_bytes)) {
		return;
	}
	bool const same_file = Same_Path_NoCase(saved_scenario, MapSession::File_Name());
	MapSession::Note_Saved(saved_scenario, saved_bytes, true);
	if (!same_file) State.ReloadOnReset = true;
	Say("%s", Save_Notice());
}


bool Save_From_Dialog()
{
	if (!Active() || !MapSession::Is_Open()) return false;
	std::string title;
	if (Can_Save_Directly(title)) return Save_Directly();
	bool const own = MapSession::Is_Own_File();
	std::string const initial = Default_Save_Title(Shown_Name(Current_Map_Title_Raw()), own, MapName::MAX_TITLE_LEN);
	std::string saved_scenario, saved_bytes;
	if (!Shell_Map_Save_Dialog(Current_Map_Kind(), initial, MapSession::Project().Text().Bytes(), saved_scenario, saved_bytes)) {
		return false;
	}
	bool const same_file = Same_Path_NoCase(saved_scenario, MapSession::File_Name());
	MapSession::Note_Saved(saved_scenario, saved_bytes, true);
	if (!same_file) State.ReloadOnReset = true;
	Say("%s", Save_Notice());
	return true;
}


bool Is_Between_Pictures()
{
	return State.Arrived;
}


// Called before every tick. No tick may run while it returns true.
bool Hold_Tick()
{
	if (State.Control.Running() && State.Wish.Id == Action::BOOKMARK) {
		State.Wish = {};
		Mark_On_The_Way();
	}
	State.Control.Boundary(false);
	if (State.Control.Running() && State.Clicked.Id == Action::PLAY && Frame - State.Started < 3) {
		State.ClickedUntil = Now_Ms() + GetDoubleClickTime();	// The first ticks can be slow, and the other half waits for them.
	}
	if (Holo_Shot_Live_Play()) Shot_Tick();
	if (PlayerAborts) {
		PlayerAborts = false;
		Do_Abort();
		return true;
	}
	if (State.RestartDue && Restart_From_Text()) {
		return Editing() || !GameActive;
	}
	if (!Editing()) {
		Release_Search_Focus();
		return false;
	}
	Freeze();
	if (State.SearchFocused && (!Palette_Shown() || SpecialDialog != SDLG_NONE || Shell_Screen_Is_Open() || !GameInFocus)) {
		Release_Search_Focus();
	}
	if (std::exchange(State.Arrived, false)) Keyboard->Clear();
	IgnoreInput = false;	// A mission can take the controls away. That is for its running time.
	if (Using_Tool() && Map.Click_Mode_Active()) Clear_Tool();	// A support power or a building was picked since.
	std::optional<Point> const going = std::exchange(State.Going, std::nullopt);
	Hit const wish = std::exchange(State.Wish, {});
	std::optional<Press> const press = std::exchange(State.Pressed, std::nullopt);
	bool const cancel_drag = std::exchange(State.GroundDragCancel, false);
	bool const release_drag = std::exchange(State.GroundDragRelease, false);
	bool const cancel_obj_drag = std::exchange(State.ObjectDragCancel, false);
	bool const release_obj_drag = std::exchange(State.ObjectDragRelease, false);
	bool just_started_drag = false;
	bool just_started_obj_drag = false;
	if (going) {
		Ground::Cancel_Drag();
		Objects::Cancel_Drag();
		Go_Back(*going);
	} else if (wish.Id != Action::NONE) {
		Ground::Cancel_Drag();
		Objects::Cancel_Drag();
		Activate(wish);
		if (State.Clicked == wish) State.ClickedUntil = Now_Ms() + GetDoubleClickTime();	// Keeping the setup takes its time.
	} else if (press && Using_Tool()) {
		bool const was_dragging = Ground::Is_Dragging();
		bool const was_obj_dragging = Objects::Is_Dragging();
		Use_Tool(*press);
		just_started_drag = !was_dragging && Ground::Is_Dragging();
		just_started_obj_drag = !was_obj_dragging && Objects::Is_Dragging();
	} else {
		bool handled = false;
		if (On_Ground_Tab() || State.Using == Tool::GROUND) {
			std::string msg;
			Ground::Outcome const key_res = Ground::Process_Key(msg);
			if (key_res != Ground::Outcome::NONE) {
				Apply_Ground_Outcome(key_res, msg);
				handled = true;
			}
		}
		if (!handled) {
			std::string msg;
			if (Objects::Process_Key(Tool_In_Hand(), Can_Edit_Ground_Now(), State.Seats, msg) && !msg.empty()) {
				Say("%s", msg.c_str());
			}
		}
	}
	if (Ground::Is_Dragging()) {
		bool const lost_focus = !GameInFocus || Overlay_Is_Active() || !Panel_Visible() || !Can_Edit_Ground_Now();
		bool const lost_button = !just_started_drag && !release_drag
			&& !Ground::Has_Test_Pointer() && Keyboard->Check() == 0 && !Keyboard->Down(KN_LMOUSE);
		if (cancel_drag || lost_focus || lost_button) {
			Ground::Cancel_Drag();
			State.GroundDragRelease = false;
		} else {
			Point2D const pointer = Ground::Test_Pointer_Or(Point2D(Get_Mouse_X(), Get_Mouse_Y()));
			if (!just_started_drag && On_Battlefield(pointer)) {
				Cell cell = CELL_NONE;
				Coord coord;
				ObjectClass * object = nullptr;
				bool fog = false, shadow = false;
				if (!Map.Resolve_Point(Observer_Zoom_Screen_To_View(pointer) - TacticalRect.Top_Left(), cell, coord, object, fog, shadow)) {
					cell = TacticalMap->Pixel_To_Cell(Observer_Zoom_Screen_To_View(pointer));
				}
				std::string msg;
				Ground::Outcome const move_res = Ground::Drag_Move(cell, msg);
				if (move_res != Ground::Outcome::NONE) Apply_Ground_Outcome(move_res, msg);
			}
			if (release_drag) {
				std::string msg;
				Ground::Outcome const end_res = Ground::End_Drag(msg);
				if (end_res != Ground::Outcome::NONE) Apply_Ground_Outcome(end_res, msg);
			}
		}
	}
	if (Objects::Is_Dragging()) {
		bool const lost_focus = !GameInFocus || Overlay_Is_Active() || !Panel_Visible() || !Can_Edit_Ground_Now();
		bool const lost_button = !just_started_obj_drag && !release_obj_drag
			&& !Ground::Has_Test_Pointer() && Keyboard->Check() == 0 && !Keyboard->Down(KN_LMOUSE);
		if (cancel_obj_drag || lost_focus || lost_button) {
			Objects::Cancel_Drag();
			State.ObjectDragRelease = false;
		} else {
			Point2D const pointer = Ground::Test_Pointer_Or(Point2D(Get_Mouse_X(), Get_Mouse_Y()));
			if (!just_started_obj_drag && On_Battlefield(pointer)) {
				Cell cell = CELL_NONE;
				Coord coord;
				ObjectClass * object = nullptr;
				bool fog = false, shadow = false;
				if (!Map.Resolve_Point(Observer_Zoom_Screen_To_View(pointer) - TacticalRect.Top_Left(), cell, coord, object, fog, shadow)) {
					cell = TacticalMap->Pixel_To_Cell(Observer_Zoom_Screen_To_View(pointer));
				}
				std::string msg;
				if (Objects::Drag_Move(cell, msg) && !msg.empty()) Say("%s", msg.c_str());
			}
			if (release_obj_drag) {
				std::string msg;
				if (Objects::End_Drag(msg)) {
					if (!msg.empty()) Say("%s", msg.c_str());
					else State.Message[0] = 0;
				} else if (!msg.empty()) {
					Refuse("%s", msg.c_str());
				}
			}
		}
	}
	if (State.Using == Tool::PICK && State.PickReq.What == MapSession::Pick::CELL_TAGS && State.PickPainting) {
		if (!Keyboard->Down(KN_LMOUSE)) {
			State.PickPainting = false;
			State.PickLastCell = CELL_NONE;
		} else {
			Point2D const pointer(Get_Mouse_X(), Get_Mouse_Y());
			if (On_Battlefield(pointer)) {
				Cell cell = CELL_NONE;
				Coord coord;
				ObjectClass * object = nullptr;
				bool fog = false, shadow = false;
				if (Map.Resolve_Point(Observer_Zoom_Screen_To_View(pointer) - TacticalRect.Top_Left(), cell, coord, object, fog, shadow)
					&& Valid_Cell(cell) && cell != State.PickLastCell) {
					State.PickLastCell = cell;
					Paint_Cell_Tag(cell, State.PickPaintAdd);
				}
			}
		}
	}
	if (!State.Changes.empty() || OutList.size() != State.Given) State.Time.Change();
	return Editing() || !GameActive;
}


void Check_Outcome()
{
	if (PlayerAborts || (!PlayerWins && !PlayerLoses && !PlayerRestarts)) return;
	State.Control.Boundary(true);
	PlayerWins = PlayerLoses = PlayerRestarts = false;
	Clear_Tool();
}


void Draw(Surface & surface)
{
	if (!Panel_Visible()) return;
	Point2D const pointer = Ground::Test_Pointer_Or(Point2D(Get_Mouse_X(), Get_Mouse_Y()));
	bool const on_field = On_Battlefield(pointer);
	bool const can_edit = Can_Edit_Ground_Now();
	if (State.Using == Tool::PICK) {
		Draw_Pick_Overlay(surface, State.PickReq, pointer, State.Time.Stands_On(Point::START));
	} else if (State.Using == Tool::GROUND) {
		Ground::Update_Hover(pointer, on_field, can_edit);
		Ground::Draw_Preview(surface);
	} else {
		Objects::Update_Hover(pointer, on_field, can_edit, Held_Unit_Type(), Owner());
		Objects::Draw_Preview(surface, pointer, on_field, can_edit, Held_Unit_Type(), Owner(), State.Tab);
		Mark_Ground(surface, pointer);
	}
	bool tool_warn = false;
	if (!Is_Message_Fresh() && !Scripting_Pending()) {
		if (State.Using == Tool::GROUND) {
			(void)Ground::Advice(tool_warn);
		} else if (State.Using == Tool::FEATURE || (State.Using == Tool::PLACE && can_edit)) {
			(void)Objects::Advice(tool_warn, Held_Unit_Type(), Owner());
		}
	}
	View view;
	view.State = State.Control.State == Mode::STEP ? Mode::EDIT : State.Control.State;
	view.Moment = State.Time.Stands_On(Point::START) ? "STARTING SETUP" : State.Time.Stands_On(Point::MARK) ? "AT THE MARK"
		: State.Time.Changed ? "MARK, CHANGED" : "FRAME " + std::to_string(static_cast<int>(Frame));
	view.Line = Line();
	view.Warning = (Is_Message_Fresh() && State.Warning)
		|| (!Is_Message_Fresh() && State.Using != Tool::PICK && Scripting_Pending())
		|| (!Is_Message_Fresh() && tool_warn);
	view.Hover = Bar_Pick(pointer);
	view.Keys = Options.ShowKeyHints;
	for (Bar::Button const & button : Bar::BUTTONS) if (Can(button.Id)) view.Enabled |= 1u << int(button.Id);
	Draw_Bar(surface, view);
}

}
