/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "moveprev.h"

#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_tactica.h"
#include "aircraft.h"
#include "armor.hh"
#include "beacon.h"
#include "category.hh"
#include "cell.h"
#include "conquer.h"
#include "dbgprint.h"
#include "dropmode.h"
#include "foot.h"
#include "gametime.h"
#include "globals.h"
#include "goptions.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "groupmove.h"
#include "house.h"
#include "ilocos.h"
#include "index.h"
#include "infantry.h"
#include "infatype.h"
#include "ini.h"
#include "inline.h"
#include "ion.h"
#include "ordermode.h"
#include "renderinterp.h"
#include "rules.h"
#include "tactical.h"
#include "unit.h"
#include "unittype.h"
#include "weapon.h"

#include <algorithm>
#include <utility>

namespace
{

enum PreviewState
{
	PREVIEW_IDLE,		// No press, or a press that is not a group move.
	PREVIEW_ARMED,		// A group move press, held for less than HOLD_MS.
	PREVIEW_SHOWN		// Shown: the pointer moves the preview.
};

PreviewState _State = PREVIEW_IDLE;
unsigned _PressTime = 0;
MovePreview::Plan _Plan;
bool _HasPlan = false;			// _Plan holds a move under the pointer now (none over an object or off the map).
unsigned _PlanTime = 0;

// One flat colour for every ghost (owner's choice: "monochromatic in one color").
constexpr float GHOST_RGB[3] = { 0.55f, 1.0f, 0.62f };

// Several units sent to one cell (infantry) are drawn on these spots of it, leptons from its centre.
constexpr int GHOST_SPOTS[5][2] = { { 0, 0 }, { -72, -72 }, { 72, -72 }, { -72, 72 }, { 72, 72 } };

// Bench ([Benchmark] PreviewFrame ...).
int _BenchFrame = 0;
int _BenchX = 0;
int _BenchY = 0;
int _BenchHold = 60;
int _BenchCount = 12;
bool _BenchRelease = false;
bool _BenchActive = false;


bool Is_Flying_Jumpjet(FootClass const * unit)
{
	return unit != NULL
		&& unit->RTTI == RTTI_INFANTRY
		&& static_cast<InfantryClass const *>(unit)->Class->IsJumpJet
		&& !IonStormClass::Is_Ion_Storm_Active();
}


MZoneType Effective_MZone(FootClass const * unit)
{
	MZoneType const mzone = unit->TClass->MZone;
	if (mzone == MZONE_FLYER && IonStormClass::Is_Ion_Storm_Active()) {
		return MZONE_INFANTRY;
	}
	return mzone;
}


struct MapWorld
{
	std::vector<FootClass *> const & Units;

	static Cell To_Cell(GroupMove::CellXY c) { return Cell(c.X, c.Y); }

	bool In_Radar(GroupMove::CellXY c) const { return Map.In_Local_Radar(To_Cell(c), true); }
	bool Under_Bridge(GroupMove::CellXY c) const { return Map[To_Cell(c)].IsUnderBridge && !Map[To_Cell(c)].Is_Overlay_Elevated_Rail(); }
	int Height(GroupMove::CellXY c) const { return Map[To_Cell(c)].Height; }
	bool Ignores_Height(int mover) const { return Is_Flying_Jumpjet(Units[size_t(mover)]); }
	int Zone(int mover, GroupMove::CellXY c, bool under_bridge) const
	{
		return Map.Get_Cell_Zone(To_Cell(c), Effective_MZone(Units[size_t(mover)]), under_bridge);
	}
	bool Same_Zone(int mover, GroupMove::CellXY clicked, bool clicked_bridge, GroupMove::CellXY target, bool target_bridge) const
	{
		FootClass const * unit = Units[size_t(mover)];
		Cell const c_click = To_Cell(clicked);
		Cell const c_tar = To_Cell(target);
		MZoneType const mzone = Effective_MZone(unit);
		if (Map.Get_Cell_Zone(c_click, mzone, clicked_bridge) == Map.Get_Cell_Zone(c_tar, mzone, target_bridge)) {
			return true;
		}
		if (!unit->Can_Cliff_Leap()) {
			return false;
		}
		Cell const pos = unit->PositionCell;
		bool const pos_bridge = unit->Is_Moving_Onto_Bridge();
		bool const unit_reaches = Map.Is_Same_Cell_Zone(pos, c_tar, mzone, pos_bridge, target_bridge, false)
			|| unit->Cliff_Leap_Reaches(pos, c_tar, pos_bridge, target_bridge);
		if (!unit_reaches) {
			return false;
		}
		return unit->Cliff_Leap_Reaches(c_click, c_tar, clicked_bridge, target_bridge)
			|| unit->Cliff_Leap_Reaches(c_tar, c_click, target_bridge, clicked_bridge);
	}
	bool Can_Stop(int mover, GroupMove::CellXY c, int height) const
	{
		FootClass * const unit = Units[size_t(mover)];
		int const check_height = Is_Flying_Jumpjet(unit) ? -1 : height;
		MoveType const move = unit->Can_Enter_Cell(&Map[To_Cell(c)], FACING_NONE, check_height);
		return move < MOVE_FRIENDLY_DESTROYABLE || move == MOVE_TEMP;
	}
};


GroupMove::CellXY To_XY(Cell const & cell)
{
	return GroupMove::CellXY{ cell.X, cell.Y };
}


// The selected units Active_Click spreads: on foot and not in a tunnel tube, in selection order.
void Collect_Movers(DynamicVectorClass<ObjectClass *> & movers)
{
	movers.Clear();
	for (int index = 0; index < CurrentObject.Count(); index++) {
		ObjectClass * object = CurrentObject[index];
		if (object != NULL && object->Is_Foot() && ((FootClass *)object)->CurrentTube < 0) {
			movers.Add(object);
		}
	}
}


int Own_Movers(DynamicVectorClass<ObjectClass *> const & movers)
{
	int count = 0;
	for (int index = 0; index < movers.Count(); index++) {
		HouseClass const * house = movers[index]->Owner_HouseClass();
		if (house != NULL && house->Is_Player_Control()) {
			count++;
		}
	}
	return count;
}


// A placement or targeting mode is up (Click_Mode_Active without the order modes, which keep the left button an order).
bool Placement_Up(void)
{
	return Map.PendingObjectPtr != NULL || Map.PendingObject != NULL || Map.IsRepairMode || Map.IsSellMode || Map.IsPowerMode
		|| Map.IsTargettingMode != SUPER_NONE || Map.IsWaypointMode || Beacon_Is_Placing() || Drop_LZ_Is_Placing();
}


// The release would give the group a move to open ground (Active_Click's spread), as Mouse_Left_Release sees it.
bool Is_Group_Move(Cell const & cell, ObjectClass * & object)
{
	if (object != NULL && object->Visual_Character() == VISUAL_HIDDEN) {
		object = NULL;
	}
	if (object != NULL) {
		return false;
	}
	ActionType const action = Map.What_Action(cell, object, false);
	return action == ACTION_MOVE || action == ACTION_PATROL_WAYPOINT;
}


// Works the plan out for the cell under the pointer, again when the cell changed or REPLAN_MS passed.
void Update(Cell const & pointer_cell, ObjectClass * object)
{
	if (pointer_cell == CELL_NONE || !Is_Group_Move(pointer_cell, object)) {
		_HasPlan = false;
		return;
	}
	Cell const cell = Map.Clip_To_Map(pointer_cell);
	unsigned const now = Get_Game_Time();
	if (_HasPlan && cell == _Plan.Clicked && now - _PlanTime < MovePreview::REPLAN_MS && _Plan.Formation == Rule->GroupMoveFormation) {
		return;
	}
	DynamicVectorClass<ObjectClass *> movers;
	Collect_Movers(movers);
	MovePreview::Build_Plan(movers, cell, _Plan);
	_HasPlan = Own_Movers(movers) >= 2 && !_Plan.Orders.empty();
	_PlanTime = now;
}


void Log_Plan(char const * what)
{
	DebugString("[MOVEPREVIEW] %s clicked=%d,%d formation=%d orders=%d\n", what, (int)_Plan.Clicked.X, (int)_Plan.Clicked.Y,
		_Plan.Formation ? 1 : 0, (int)_Plan.Orders.size());
	for (MovePreview::Order const & order : _Plan.Orders) {
		Cell const from = order.Unit->PositionCell;
		DebugString("[MOVEPREVIEW]   %s from=%d,%d target=%d,%d shown=%d,%d%s%s%s\n", order.Unit->Class_Of()->IniName.c_str(),
			(int)from.X, (int)from.Y, (int)order.Target.X, (int)order.Target.Y, (int)order.Shown.X, (int)order.Shown.Y,
			order.Anchor ? " anchor" : "", order.Follower ? " follower" : "", order.Fallback ? " fallback" : "");
	}
}

}	// namespace


void MovePreview::Build_Plan(DynamicVectorClass<ObjectClass *> const & movers, Cell const & clicked, Plan & plan)
{
	plan.Clicked = clicked;
	plan.Formation = Rule->GroupMoveFormation;
	plan.Orders.clear();
	if (movers.Count() == 0) {
		return;
	}

	/*
	 * The anchor and the order of the units are Active_Click's: the unit nearest the group's
	 * centre, then the rest by distance from it.
	 */
	Coord const center = Vector_Center(movers);
	ObjectClass * anchor = Vector_Closest_Object(movers, center);
	std::vector<std::pair<int, ObjectClass *>> distance_sorted;
	distance_sorted.reserve(size_t(movers.Count()));
	for (int index = 0; index < movers.Count(); index++) {
		distance_sorted.emplace_back(Distance(movers[index]->Center_Coord(), anchor->PositionCoord), movers[index]);
	}
	std::stable_sort(distance_sorted.begin(), distance_sorted.end(), [](auto const & a, auto const & b) {
		return(a.first < b.first);
	});

	std::vector<FootClass *> units;
	std::vector<GroupMove::Mover> sorted;
	units.reserve(size_t(movers.Count()));
	sorted.reserve(size_t(movers.Count()));
	for (size_t index = 0; index < distance_sorted.size(); index++) {
		FootClass * unit = (FootClass *)distance_sorted[index].second;
		Coord const & dest = unit->Destination_Coord();
		GroupMove::Mover mover;
		mover.Position = To_XY(unit->PositionCell);
		mover.Heading = GroupMove::CellXY{ Lepton_To_Cell(dest.X), Lepton_To_Cell(dest.Y) };
		GroupMove::UnitFacts facts{};
		TechnoTypeClass const * tclass = unit->TClass;
		if (tclass != NULL) {
			facts.IsLRFSCategory = (tclass->Category == CATEGORY_ARTY);
			facts.IsHeavyArmor = (tclass->Armor >= ARMOR_STEEL);
			facts.IsAFV = (tclass->Category == CATEGORY_AFV || tclass->Category == CATEGORY_IFV);
			facts.IsUtilityRole = (tclass->Category == CATEGORY_CIVILIAN || tclass->Category == CATEGORY_SUPPORT);

			WeaponTypeClass const * w0 = tclass->Get_Weapon(0)->Weapon;
			WeaponTypeClass const * w1 = tclass->Get_Weapon(1)->Weapon;
			WeaponTypeClass const * w2 = tclass->Get_Weapon(2)->Weapon;
			facts.HasCombatWeapon = (w0 != NULL && w0->Attack > 0) || (w1 != NULL && w1->Attack > 0) || (w2 != NULL && w2->Attack > 0);
			if (w0 != NULL && w0->Attack > 0) {
				facts.PrimaryRange = int(w0->Range);
				facts.PrimaryMinRange = int(w0->MinimumRange);
			}

			if (unit->RTTI == RTTI_UNIT) {
				UnitTypeClass const * utype = static_cast<UnitTypeClass const *>(tclass);
				facts.IsWalker = (utype->Locomotor == CLSID_MechLocomotion || utype->Locomotor == CLSID_WalkLocomotion);
				if (utype->IsToHarvest || utype->IsToVeinHarvest || utype->IsMobileEMP || utype->IsNonVehicle) {
					facts.IsUtilityRole = true;
				}
			} else if (unit->RTTI == RTTI_INFANTRY) {
				InfantryTypeClass const * itype = static_cast<InfantryTypeClass const *>(tclass);
				facts.IsCyborg = itype->IsCyborg;
				if (itype->IsCivilian || itype->IsEngineer || itype->IsAgent || itype->IsThief || itype->IsVehicleThief) {
					facts.IsUtilityRole = true;
				}
			}
		}
		mover.Rank = GroupMove::Classify_Rank(facts);
		units.push_back(unit);
		sorted.push_back(mover);
	}
	MapWorld const world{ units };
	std::vector<GroupMove::Assignment> const orders = GroupMove::Plan(world, sorted, To_XY(clicked), To_XY(anchor->PositionCell), plan.Formation, BRIDGE_CELL_HEIGHT);
	plan.Orders.reserve(orders.size());
	for (GroupMove::Assignment const & a : orders) {
		Order order;
		order.Unit = units[size_t(a.Mover)];
		order.Object = order.Unit;
		order.Target = Cell(a.Target.X, a.Target.Y);
		order.Anchor = a.Anchor;
		order.Follower = a.Follower;
		order.Fallback = a.Fallback;
		order.Shown = order.Unit->Move_Order(order.Target, false);
		plan.Orders.push_back(order);
	}
}


bool MovePreview::Take_Shown_Plan(DynamicVectorClass<ObjectClass *> const & movers, Cell const & clicked, Plan & plan)
{
	if (_State != PREVIEW_SHOWN || !_HasPlan || _Plan.Clicked != clicked || _Plan.Formation != Rule->GroupMoveFormation
		|| (int)_Plan.Orders.size() != movers.Count()) {
		return false;
	}
	for (int index = 0; index < movers.Count(); index++) {
		bool found = false;
		for (Order const & order : _Plan.Orders) {
			found = found || order.Object == movers[index];
		}
		if (!found) {
			return false;
		}
	}

	// A shown cell that has become blocked since sends the group through the search again.
	bool const clicked_bridge = Map[clicked].IsUnderBridge && !Map[clicked].Is_Overlay_Elevated_Rail();
	int const height = Map[clicked].Height + (clicked_bridge ? Map[clicked].Bridge_Height_Levels() : 0);
	for (Order const & order : _Plan.Orders) {
		if (order.Anchor || order.Follower || order.Fallback) {
			continue;
		}
		int const check_height = Is_Flying_Jumpjet(order.Unit) ? -1 : height;
		MoveType const move = order.Unit->Can_Enter_Cell(&Map[order.Target], FACING_NONE, check_height);
		if (!Map.In_Local_Radar(order.Target, true) || !(move < MOVE_FRIENDLY_DESTROYABLE || move == MOVE_TEMP)) {
			DebugString("[MOVEPREVIEW] release: shown cell %d,%d is blocked now, worked out again\n", (int)order.Target.X, (int)order.Target.Y);
			return false;
		}
	}
	plan = _Plan;
	return true;
}


void MovePreview::Press(Point2D const &, Cell const & cell, ObjectClass * object, bool left_button)
{
	_State = PREVIEW_IDLE;
	_HasPlan = false;
	_Plan.Orders.clear();
	if (!Options.MovePreview || Debug_Map || PlayerPtr == NULL || _BenchActive) {
		return;
	}
	bool const modern = Options.ClickScheme == OptionsClass::CLICK_SCHEME_MODERN;
	bool const order_button = left_button
		? ((!modern || Order_Mode() != ORDER_MODE_NONE) && !Placement_Up())
		: (modern && !Map.Click_Mode_Active());
	if (!order_button || !Is_Group_Move(cell, object)) {
		return;
	}
	DynamicVectorClass<ObjectClass *> movers;
	Collect_Movers(movers);
	if (Own_Movers(movers) < 2) {
		return;
	}
	_State = PREVIEW_ARMED;
	_PressTime = Get_Game_Time();
}


bool MovePreview::Pending(void)
{
	return _State != PREVIEW_IDLE;
}


bool MovePreview::Showing(void)
{
	return _State == PREVIEW_SHOWN;
}


void MovePreview::Held(Cell const & cell, ObjectClass * object, bool dragging)
{
	if (_State == PREVIEW_ARMED) {
		if (dragging) {
			_State = PREVIEW_IDLE;
			return;
		}
		if (Get_Game_Time() - _PressTime < HOLD_MS) {
			return;
		}
		_State = PREVIEW_SHOWN;
	}
	if (_State == PREVIEW_SHOWN) {
		Update(cell, object);
	}
}


bool MovePreview::Other_Button(void)
{
	if (_State == PREVIEW_IDLE) {
		return false;
	}
	Release();
	return true;
}


void MovePreview::Release(void)
{
	_State = PREVIEW_IDLE;
	_HasPlan = false;
	_Plan.Orders.clear();
	_BenchActive = false;
}


bool MovePreview::Keyboard(KeyNumType & input)
{
	if (_State == PREVIEW_IDLE || (input & KN_RLSE_BIT) != 0) {
		return false;
	}
	int const plain = input & ~(WWKEY_SHIFT_BIT | WWKEY_ALT_BIT | WWKEY_CTRL_BIT | WWKEY_VK_BIT);
	if (plain != KN_ESC) {
		return false;
	}
	// The press ends here; its release gives no order.
	Release();
	Map.Abort_Drag_Select();
	return true;
}


void MovePreview::Detach(AbstractClass const * target)
{
	auto const gone = [target](Order const & order) { return (AbstractClass const *)order.Object == target; };
	_Plan.Orders.erase(std::remove_if(_Plan.Orders.begin(), _Plan.Orders.end(), gone), _Plan.Orders.end());
}


void MovePreview::Draw_Ghosts(void)
{
	if (_State != PREVIEW_SHOWN || !_HasPlan || !GpuSprite_Skip_Cpu || TacticalMap == NULL) {
		return;
	}
	size_t const selectables = Tactical::SelectableObjects.size();
	GpuSprite_Set_Ghost(1.0f, GHOST_RGB[0], GHOST_RGB[1], GHOST_RGB[2]);
	GpuMesh_Set_Ghost(true, 1.0f, GHOST_RGB[0], GHOST_RGB[1], GHOST_RGB[2]);
	for (size_t index = 0; index < _Plan.Orders.size(); index++) {
		Order const & order = _Plan.Orders[index];
		FootClass * unit = order.Unit;
		Cell const at = order.Shown;
		if (unit == NULL || unit->IsInLimbo || unit->House == NULL || !unit->House->Is_Player_Control() || at == CELL_NONE) {
			continue;
		}
		// A shrouded cell gets no ghost: it would tell what lies there (plan-move-preview.md 2.2).
		Coord ground = at.As_Coord();
		bool const at_bridge = Map[at].IsUnderBridge && !Map[at].Is_Overlay_Elevated_Rail();
		ground.Z = Map.Get_Height_GL(ground) + (at_bridge ? Map[at].Bridge_Height_Leptons(ground) : 0);
		if (!Map.In_Local_Radar(at, true) || Map.Is_Shrouded_Apparent(ground)) {
			continue;
		}
		int spot = 0;
		for (size_t before = 0; before < index; before++) {
			spot += (_Plan.Orders[before].Shown == at) ? 1 : 0;
		}
		ground.X += GHOST_SPOTS[spot % 5][0];
		ground.Y += GHOST_SPOTS[spot % 5][1];
		if (unit->In_Which_Layer() != LAYER_GROUND) {
			ground.Z += std::max(0, (int)unit->HeightAGL);
		}
		Coord const drawn = unit->Render_Coord();
		RenderInterp::DrawOffset = TacticalMap->Coord_To_Pixel_Absolute(ground) - TacticalMap->Coord_To_Pixel_Absolute(drawn);
		RenderInterp::DrawZAdjust = -(TacticalMap->Z_Lepton_To_Pixel(ground.Z) - TacticalMap->Z_Lepton_To_Pixel(drawn.Z));
		Rect clip = TacticalRect;
		unit->Render(clip, true, false);
	}
	RenderInterp::DrawOffset = Point2D(0, 0);
	RenderInterp::DrawZAdjust = 0;
	GpuSprite_Set_Ghost(0.0f, 0.0f, 0.0f, 0.0f);
	GpuMesh_Set_Ghost(false, 0.0f, 0.0f, 0.0f, 0.0f);
	// A ghost is not the unit: clicking where it is drawn selects nothing.
	Tactical::SelectableObjects.resize(selectables);
}


void MovePreview::Bench_Configure(INIClass const & ini)
{
	_BenchFrame = std::max(0, ini.Get_Int("Benchmark", "PreviewFrame", 0));
	_BenchX = ini.Get_Int("Benchmark", "PreviewX", 0);
	_BenchY = ini.Get_Int("Benchmark", "PreviewY", 0);
	_BenchHold = std::max(0, ini.Get_Int("Benchmark", "PreviewHold", 60));
	_BenchCount = std::clamp(ini.Get_Int("Benchmark", "PreviewCount", 12), 1, 200);
	_BenchRelease = ini.Get_Bool("Benchmark", "PreviewRelease", false);
}


/*
 * Bench only: at PreviewFrame the local house's first PreviewCount units that can move (no
 * harvesters; aircraft last) are selected; with PreviewHold above 0 a preview to cell PreviewX,PreviewY is held
 * for that many frames, as a held order button would hold it, and with PreviewRelease the order
 * is then given through Active_Click. PreviewHold=0 selects only (the control run for the
 * simulation checksum).
 */
void MovePreview::Bench_Tick(void)
{
	if (_BenchFrame <= 0 || PlayerPtr == NULL || TacticalMap == NULL) {
		return;
	}
	if (Frame == _BenchFrame) {
		bool const voice = AllowVoice;
		AllowVoice = false;
		Unselect_All();
		int picked = 0;
		for (int index = 0; index < Units.Count() && picked < _BenchCount; index++) {
			UnitClass * unit = Units[index];
			if (unit != NULL && !unit->IsInLimbo && unit->IsDown && unit->House == PlayerPtr && !unit->Class->IsToHarvest && unit->Can_Player_Move() && unit->Select()) {
				picked++;
			}
		}
		for (int index = 0; index < Infantry.Count() && picked < _BenchCount; index++) {
			InfantryClass * infantry = Infantry[index];
			if (infantry != NULL && !infantry->IsInLimbo && infantry->IsDown && infantry->House == PlayerPtr && infantry->Can_Player_Move() && infantry->Select()) {
				picked++;
			}
		}
		for (int index = 0; index < Aircraft.Count() && picked < _BenchCount; index++) {
			AircraftClass * craft = Aircraft[index];
			if (craft != NULL && !craft->IsInLimbo && craft->IsDown && craft->House == PlayerPtr && craft->Can_Player_Move() && craft->Select()) {
				picked++;
			}
		}
		AllowVoice = voice;

		// The nearest cell to the one asked for that the selection can be ordered to (a scripted cell may be a cliff).
		Cell const asked(_BenchX, _BenchY);
		bool found = false;
		for (int ring = 0; ring <= 12 && !found; ring++) {
			for (int dy = -ring; dy <= ring && !found; dy++) {
				for (int dx = -ring; dx <= ring && !found; dx++) {
					ObjectClass * none = NULL;
					Cell const c(asked.X + dx, asked.Y + dy);
					if ((std::abs(dx) == ring || std::abs(dy) == ring) && Map.In_Local_Radar(c, true) && Is_Group_Move(c, none)) {
						_BenchX = c.X;
						_BenchY = c.Y;
						found = true;
					}
				}
			}
		}
		Cell const first = (CurrentObject.Count() > 0) ? CurrentObject[0]->Get_Cell() : Cell(0, 0);
		DebugString("[MOVEPREVIEW] bench selected %d (first at %d,%d), hold %d frames at %d,%d (asked %d,%d)\n", picked, (int)first.X, (int)first.Y,
			_BenchHold, _BenchX, _BenchY, (int)asked.X, (int)asked.Y);
		if (_BenchHold > 0) {
			_BenchActive = true;
			_State = PREVIEW_SHOWN;
			_HasPlan = false;
		}
	}
	if (!_BenchActive) {
		return;
	}
	Cell const cell(_BenchX, _BenchY);
	if (Frame < _BenchFrame + _BenchHold) {
		bool const first = !_HasPlan;
		Update(cell, NULL);
		if (first && _HasPlan) {
			Log_Plan("bench shown");
		}
		return;
	}
	if (_BenchRelease && _HasPlan) {
		Log_Plan("bench release");
		Map.Active_Click(NULL, cell, ACTION_MOVE);
	}
	_BenchActive = false;
	Release();
}
