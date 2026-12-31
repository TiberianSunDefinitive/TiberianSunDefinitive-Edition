/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Selling one upgrade off its host (upgradesell.h): the order, the sale, the pick under the mouse and the hover mark.

#include "always.h"

#include "upgradesell.h"
#include "upgradesellorder.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "event.h"
#include "globals.h"
#include "house.h"
#include "observerzoom.h"
#include "renderinterp.h"
#include "rulegate.h"
#include "rules.h"
#include "shapeset.h"
#include "structfx.h"
#include "super.h"
#include "tactical.h"
#include "voc.h"
#include "vox.h"

#include <cstring>


namespace {

	// Bench only: [Benchmark] UpgradeSellHover<n>=x:y:TYPE:frame marks that upgrade as if the mouse were on it.
	struct BenchHover {
		int X, Y;
		char Type[24];		// The upgrade type's name, looked up when used (the types are not read yet when the bench keys are).
		int Frame;
	};
	BenchHover _BenchHovers[4];
	int _BenchHoverCount = 0;

	// Bench only: a mouse point in tactical pixels that stands in for the real mouse during a bench click.
	bool _BenchMouse = false;
	int _BenchMouseX = 0;
	int _BenchMouseY = 0;


	void Slot_Types(BuildingClass const & host, int types[UpgradeSell::SLOTS])
	{
		for (int i = 0; i < UpgradeSell::SLOTS; i++) {
			types[i] = host.Upgrades[i] != NULL ? (int)host.Upgrades[i]->HeapID : -1;
		}
	}


	bool Is_Tower(BuildingClass const & host)
	{
		return(Rule != NULL && host.Class == Rule->WallTower);
	}


	// The animation that draws the upgrade in a slot: the tower's weapon is its turret animation.
	AnimClass const * Slot_Anim(BuildingClass const & host, int slot)
	{
		if (slot < 0 || slot >= host.UpgradeLevel || slot >= UpgradeSell::SLOTS || host.Upgrades[slot] == NULL) return(NULL);
		if (Is_Tower(host)) {
			return(slot == host.UpgradeLevel - 1 ? host.Anims[BANIM_TURRET] : NULL);
		}
		return(host.Anims[slot]);
	}


	// The rectangle the animation's current frame covers, in the tactical pixels of the cell pick.
	bool Anim_Box(AnimClass const & anim, UpgradeSell::Box & box)
	{
		box = UpgradeSell::Box{};
		if (anim.Class == NULL) return(false);
		ShapeSet const * shape = static_cast<ShapeSet const *>(anim.Get_Image_Data());
		if (shape == NULL) return(false);
		int const frame = anim.Class->Start + anim.Fetch_Stage();
		if (frame < 0 || frame >= shape->Get_Count()) return(false);
		Point2D point;
		if (!TacticalMap->Coord_To_Pixel(anim.Render_Coord(), point)) return(false);
		Rect const rect = shape->Get_Rect(frame);
		box.X = point.X - shape->Get_Width() / 2 + rect.X;
		box.Y = point.Y + anim.Class->YDrawOffset - shape->Get_Height() / 2 + rect.Y;
		box.W = rect.Width;
		box.H = rect.Height;
		box.Sort = point.Y + anim.YSortAdjust;
		box.Valid = true;
		return(true);
	}


	// A host the local player may sell an upgrade off: the rule on, the type sellable, its own, standing and finished.
	bool Pickable_Host(BuildingClass const & host)
	{
		return(host.IsActive && !host.IsInLimbo && host.Strength > 0 && host.House == PlayerPtr && host.Class != NULL
			&& host.Class->IsUpgradeSellable && host.UpgradeLevel > 0 && host.BState != BSTATE_CONSTRUCTION
			&& host.Get_Mission() != MISSION_DECONSTRUCTION && host.Get_Mission() != MISSION_CONSTRUCTION);
	}


	// The power-off hold of a plug's animation, as a newly placed one gets it (BuildingClass::Unlimbo).
	void Hold_If_Unpowered(BuildingClass & host, int slot)
	{
		BuildingTypeClass const * upgrade = host.Upgrades[slot];
		if (upgrade == NULL || host.Anims[slot] == NULL || !host.Class->AnimData[slot].Powered) return;
		if ((RuleGate::Disabled_Structure_Anims_Hold() && !host.Is_Upgrade_Powered_On(upgrade))
			|| (upgrade->IsPowered && upgrade->Drain > 0 && upgrade->IsCanTogglePower && host.House != NULL && host.House->Power_Fraction() < 1.0)) {
			host.Anims[slot]->Disable();
		}
	}


	// Bench only: the middle of the drawn picture of the upgrade of that type on the structure at cell x,y.
	bool Bench_Point(int cx, int cy, int type, int & x, int & y)
	{
		Cell const cell(cx, cy);
		BuildingClass const * host = Map.In_Radar(cell) ? Map[cell].Cell_Building() : NULL;
		if (host == NULL) return(false);
		int types[UpgradeSell::SLOTS];
		Slot_Types(*host, types);
		AnimClass const * anim = Slot_Anim(*host, UpgradeSell::Find_Slot(types, host->UpgradeLevel, type));
		UpgradeSell::Box box;
		if (anim == NULL || !Anim_Box(*anim, box)) return(false);
		x = box.X + box.W / 2;
		y = box.Y + box.H / 2;
		return(true);
	}

}


namespace UpgradeSell {

	void Trace(BuildingClass const & host, char const * what)
	{
		HouseClass * house = host.House;
		// The superweapons the house holds (bit per type: present) and its Threat Rating Node state.
		unsigned present = 0;
		if (house != NULL) {
			for (int s = 0; s < house->SuperWeapon.Count() && s < 32; s++) {
				if (house->SuperWeapon[s] != NULL && house->SuperWeapon[s]->Is_Present()) present |= 1u << s;
			}
		}
		DebugString("[UPGRADESELL] frame=%d %s supers=0x%x node=%s\n", (int)Frame, what, present,
			house == NULL ? "-" : (house->IsThreatNodeLost ? "lost" : (house->IsThreatNodeBuilt ? "built" : "none")));
		DebugString("[UPGRADESELL] frame=%d %s host=%s id=%d level=%d up0=%s up1=%s up2=%s credits=%d drain=%d\n", (int)Frame, what,
			host.Class != NULL ? host.Class->IniName.c_str() : "-", host.Fetch_ID(), host.UpgradeLevel,
			host.Upgrades[0] != NULL ? host.Upgrades[0]->IniName.c_str() : "-",
			host.Upgrades[1] != NULL ? host.Upgrades[1]->IniName.c_str() : "-",
			host.Upgrades[2] != NULL ? host.Upgrades[2]->IniName.c_str() : "-",
			house != NULL ? house->Available_Money() : 0, house != NULL ? house->Drain : 0);
	}


	int Sell(BuildingClass & host, BuildingTypeClass const & type)
	{
		int types[SLOTS];
		Slot_Types(host, types);
		int const level = std::min((int)host.UpgradeLevel, SLOTS);
		int const slot = Find_Slot(types, level, (int)type.HeapID);
		if (slot < 0) return(-1);

		Trace(host, "before");
		int const refund = Refund(type.Cost_Of(host.House), Rule->UpgradeSellRefund, type.Soylent);
		host.House->Refund_Money(refund);

		if (Is_Tower(host) || slot == level - 1) {
			// The newest plug, or the tower's weapon: the stock removal (the node and superweapon checks included).
			host.Remove_Upgrade();
			if (Is_Tower(host)) {
				// A bare tower is a normal state (it is built bare). Unlike the stock upgrade sale, let it take the order.
				host.Assign_Target(NULL);
				host.Assign_Mission(MISSION_GUARD);
				host.IsReadyToCommence = true;
			}
		} else {
			// An older plug: the plugs above it move down one socket and are shown coming down into it.
			bool const super = type.SuperWeapon != SUPER_NONE || type.SuperWeapon2 != SUPER_NONE || type.SuperWeapon3 != SUPER_NONE;
			if (type.IsThreatNode && host.House->Is_Threat_Node_Host(&host)) {
				host.House->Threat_Node_Lost(false);
			}
			for (int i = slot; i < level; i++) {
				host.End_Anim((BAnimType)i);
			}
			Stack const after = Remove_At(types, level, slot);
			for (int i = slot; i < level; i++) {
				host.Upgrades[i] = (i < after.Level) ? host.Upgrades[i + 1] : NULL;
			}
			host.UpgradeLevel = after.Level;
			for (int i = after.Restart_From; i < after.Level; i++) {
				host.Begin_Anim((BAnimType)i, host.IsDamagedAnims);
				Hold_If_Unpowered(host, i);
				StructFX::Upgrade_Installed(host, i);
			}
			// Only now, with the sold plug gone from every slot, can the house see whether the superweapon is still granted.
			if (super) {
				host.House->Update_Present_Super_Weapons();
			}
		}

		host.House->RecalcPower = true;
		host.House->RecalcRadar = true;
		Adjust_House_Power(host.House);
		host.House->IsRecalcNeeded = true;
		host.IsToDisplay = true;
		if (host.IsOwnedByPlayer) {
			Speak(VOX_STRUCTURE_SOLD);
		}
		if (host.House->Is_Player_Control()) {
			Sound_Effect(Rule->SellSound, host.Center_Coord());
		}
		DebugString("[UPGRADESELL] frame=%d sold %s slot=%d refund=%d\n", (int)Frame, type.IniName.c_str(), slot, refund);
		Trace(host, "after");
		return(refund);
	}


	void Execute(HouseClass * house, TechnoClass * subject, int upgrade)
	{
		BuildingClass * host = (subject != NULL && subject->RTTI == RTTI_BUILDING) ? (BuildingClass *)subject : NULL;
		BuildingTypeClass const * type = (upgrade >= 0 && upgrade < BuildingTypes.Count()) ? BuildingTypes[upgrade] : NULL;

		Order order = {};
		order.RuleOn = Rule->UpgradeSell;
		order.HostLive = host != NULL && host->IsActive && !host->IsInLimbo && host->Strength > 0 && host->Class != NULL;
		order.SendersHost = order.HostLive && house != NULL && host->House == house;
		order.Human = house != NULL && house->Is_Human_Player();
		order.Sellable = order.HostLive && host->Class->IsUpgradeSellable;
		order.Busy = order.HostLive && (host->BState == BSTATE_CONSTRUCTION || host->Get_Mission() == MISSION_CONSTRUCTION
			|| host->Get_Mission() == MISSION_DECONSTRUCTION || host->MissionQueue == MISSION_DECONSTRUCTION);
		order.Slot = -1;
		if (order.HostLive && type != NULL) {
			int types[SLOTS];
			Slot_Types(*host, types);
			order.Slot = Find_Slot(types, host->UpgradeLevel, (int)type->HeapID);
		}

		Verdict const verdict = Check(order);
		if (verdict != OK) {
			DebugString("[UPGRADESELL] frame=%d refused (%s) host=%d type=%s\n", (int)Frame, Verdict_Name(verdict),
				host != NULL ? host->Fetch_ID() : -1, type != NULL ? type->IniName.c_str() : "-");
			return;
		}
		Sell(*host, *type);
	}


	bool Send_Order(BuildingClass * host, BuildingTypeClass const * type)
	{
		if (host == NULL || type == NULL || PlayerPtr == NULL || host->House != PlayerPtr) return(false);
		EventClass event(PlayerPtr->HeapID, EventClass::UPGRADE_SELL, TargetClass(host));
		event.Data.UpgradeSell.Upgrade = (short)type->HeapID;
		OutList.push_back(event);
		DebugString("[UPGRADESELL] frame=%d order host=%d type=%s\n", (int)Frame, host->Fetch_ID(), type->IniName.c_str());
		return(true);
	}


	BuildingClass * Under_Point(int x, int y, int & slot)
	{
		slot = -1;
		if (Rule == NULL || !Rule->UpgradeSell || PlayerPtr == NULL || TacticalMap == NULL) return(NULL);
		BuildingClass * best = NULL;
		Box best_box = {};
		for (int b = 0; b < Buildings.Count(); b++) {
			BuildingClass * host = Buildings[b];
			if (host == NULL || !Pickable_Host(*host)) continue;
			Box boxes[SLOTS] = {};
			for (int i = 0; i < SLOTS; i++) {
				AnimClass const * anim = Slot_Anim(*host, i);
				if (anim != NULL) Anim_Box(*anim, boxes[i]);
			}
			int const hit = Pick(boxes, SLOTS, x, y);
			if (hit >= 0 && (best == NULL || boxes[hit].Sort >= best_box.Sort)) {
				best = host;
				best_box = boxes[hit];
				slot = hit;
			}
		}
		return(best);
	}


	BuildingClass * Under_Mouse(int & slot)
	{
		slot = -1;
		if (Rule == NULL || !Rule->UpgradeSell) return(NULL);
		if (_BenchMouse) {
			return(Under_Point(_BenchMouseX, _BenchMouseY, slot));
		}
		Point2D view;
		if (!Camera_Zoom_Mouse(view)) return(NULL);
		return(Under_Point(view.X, view.Y, slot));
	}


	bool Click_Order(void)
	{
		int slot = -1;
		BuildingClass * host = Under_Mouse(slot);
		if (host == NULL || slot < 0) return(false);
		return(Send_Order(host, host->Upgrades[slot]));
	}


	float Hover_Mark(AnimClass const & anim, BuildingClass const & host)
	{
		if (Rule == NULL || !Rule->UpgradeSell || host.Class == NULL || !host.Class->IsUpgradeSellable || host.House != PlayerPtr
			|| host.UpgradeLevel <= 0) {
			return(0.0f);
		}
		int slot = -1;
		for (int i = 0; i < SLOTS; i++) {
			if (Slot_Anim(host, i) == &anim) {
				slot = i;
				break;
			}
		}
		if (slot < 0) return(0.0f);

		bool marked = false;
		// Bench: the mouse held on the middle of that upgrade's picture in sell mode, so the mark comes from the same pick.
		for (int h = 0; h < _BenchHoverCount && !marked; h++) {
			BenchHover const & hover = _BenchHovers[h];
			int x = 0, y = 0;
			StructType const type = (Frame >= hover.Frame) ? BuildingTypeClass::From_Name(hover.Type) : STRUCT_NONE;
			if (type == STRUCT_NONE || !Bench_Point(hover.X, hover.Y, (int)type, x, y)) continue;
			int under = -1;
			marked = Under_Point(x, y, under) == &host && under == slot;
		}
		if (!marked && Map.IsSellMode) {
			int under = -1;
			marked = Under_Mouse(under) == &host && under == slot;
		}
		// At least a little from the first frame on, so the mark never blinks off in the trough of the pulse.
		return(marked ? 0.25f + 0.75f * (Pulse((float)RenderInterp::Wall_Seconds(), 1.2f, 1.0f) - 1.0f) : 0.0f);
	}


	bool Mark(AnimClass const & anim, BuildingClass const & host, int & lift_px, float & opacity)
	{
		float const mark = Hover_Mark(anim, host);
		if (mark <= 0.0f) return(false);
		lift_px += (int)(MARK_LIFT_PX * mark + 0.5f);
		opacity = std::min(opacity, 1.0f - MARK_DIM * mark);
		return(true);
	}


	char const * Bench_Click(int x, int y, char const * type)
	{
		StructType const id = (type != NULL) ? BuildingTypeClass::From_Name(type) : STRUCT_NONE;
		Cell const cell(x, y);
		BuildingClass * host = Map.In_Radar(cell) ? Map[cell].Cell_Building() : NULL;
		if (host == NULL || id == STRUCT_NONE || PlayerPtr == NULL || host->House != PlayerPtr) return("no host");
		int px = 0, py = 0;
		bool const placed = Bench_Point(x, y, (int)id, px, py);
		if (placed) {
			DebugString("[UPGRADESELL] frame=%d bench click %s at pixel %d,%d\n", (int)Frame, type, px, py);
		}
		// As the sell click (DisplayClass::Mouse_Left_Release): the upgrade under the point, else the stock sale of the host.
		_BenchMouse = placed;
		_BenchMouseX = px;
		_BenchMouseY = py;
		bool const upgrade = placed && Click_Order();
		_BenchMouse = false;
		if (upgrade) return("upgrade order sent");
		OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::SELL, TargetClass(host)));
		return("stock sell sent");
	}


	void Bench_Hover(int x, int y, char const * type, int frame)
	{
		if (type == NULL || _BenchHoverCount >= (int)(sizeof(_BenchHovers) / sizeof(_BenchHovers[0]))) return;
		BenchHover & hover = _BenchHovers[_BenchHoverCount++];
		hover.X = x;
		hover.Y = y;
		std::strncpy(hover.Type, type, sizeof(hover.Type) - 1);
		hover.Type[sizeof(hover.Type) - 1] = '\0';
		hover.Frame = frame;
	}


	void Clear(void)
	{
		_BenchHoverCount = 0;
	}

}
