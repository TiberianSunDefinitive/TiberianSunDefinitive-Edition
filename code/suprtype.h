/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#pragma once

#include "abstype.h"
#include "typelist.h"

#include "action.hh"
#include "overlay.hh"
#include "super.hh"
#include "voc.hh"
#include "vox.hh"

class BuildingTypeClass;
class CellClass;
class HouseClass;
class SuperWeaponTypeClass;
class ShapeSet;
class TechnoClass;
class TechnoTypeClass;
class WarheadTypeClass;
class WeaponTypeClass;

class SuperWeaponTypeClass : public AbstractTypeClass
{
		typedef AbstractTypeClass BASECLASS;

	public:
		SuperWeaponTypeClass(char const * ininame = NULL);
		virtual ~SuperWeaponTypeClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;

		virtual void Serialize(SaveStreamClass & stream) override;
		virtual void Post_Load(void) override;

		virtual RTTIType Fetch_RTTI(void) const override;
		virtual void Compute_CRC(CRCEngine & crc) const override;
		virtual int Fetch_Heap_ID(void) const override;

		virtual bool Read_INI(CCINIClass const & ini) override;

		virtual ActionType What_Action(Cell const & cell, ObjectClass * object);
		bool Can_Target_EM_Pulse(Cell const & cell, ObjectClass const * object) const;
		void Read_Local_Presentation(CCINIClass const & ini);
		char const * Sidebar_Image_For_House(HouseClass const * house) const;
		ShapeSet const * Cameo_For_House(HouseClass const * house) const;
		bool Is_Valid_Target(Cell const & cell, ObjectClass const * object, HouseClass const * house, bool seen = false) const;
		int Support_Refusal(Cell const & cell, HouseClass const * house, bool seen = false) const;
		int Cursor_Refusal(Cell const & cell) const;
		int Area_Radius(void) const;
		WarheadTypeClass const * Seed_Warhead(void) const;
		bool Seed_Takes(CellClass const & cell) const;
		static bool Is_Raid_Target(TechnoClass const * techno, HouseClass const * house, bool aimed);
		static bool Is_Support_Aircraft(TechnoTypeClass const * type);
		static SuperWeaponTypeClass const * Support_Power_Of(TechnoTypeClass const * type);

		static SuperWeaponTypeClass * Find_Or_Make(const char * name);
		static SuperWeaponTypeClass * From_Action(ActionType action);
		static SuperWeaponType From_Name(char const * name);

	public:
		/*
		 * This is the index of this super weapon type within the super weapon type heap. It
		 * is assigned as the type is created, and is how the weapon is referred to elsewhere.
		 */
		SuperWeaponType HeapID;

		/*
		 * Pointer to the weapon this super weapon delivers. The missile launched by a silo
		 * takes its bullet, warhead, speed and range from it.
		 */
		WeaponTypeClass const * Weapon;

		/*
		 * These are the voice announcements this super weapon makes -- when it has finished
		 * charging, when it starts charging, when the player clicks its cameo before it is
		 * ready, and when it is clicked while its charging is suspended.
		 */
		VoxType VoxRecharge;
		VoxType VoxCharging;
		VoxType VoxImpatient;
		VoxType VoxSuspend;
		VoxType MissileLaunchedVoice;
		std::string MissileLaunchedVoiceName;
		bool HasCameoSortOrder;
		int CameoSortOrder;

		/*
		 * This is how long the super weapon takes to charge, expressed in game frames (the
		 * rules express it in minutes). A charge drain weapon measures its active time
		 * against this as well.
		 */
		int RechargeTime;

		/*
		 * This is which hard coded behavior the super weapon delivers -- the ion cannon, the
		 * multi missile, the firestorm defense, and so on. Several rules entries may share
		 * one behavior, so this is not the same thing as the heap identifier.
		 */
		SuperWeaponType Type;

		/*
		 * Pointer to the sidebar cameo artwork, fetched from the mix files by the name in
		 * SidebarImage. A missing shape falls back on the generic icon.
		 */
		ShapeSet const * CameoData;

		// Presentation-only Nod sidebar cameo shape (not saved or CRC'd; restored from rules).
		ShapeSet const * NodCameoData;

		/*
		 * This is the mouse action the player performs to aim this super weapon. It decides
		 * the cursor shown over the map and is how the click finds its way back here.
		 */
		ActionType Action;

		// Presentation-only out-of-range cursor action (not saved or CRC'd).
		ActionType ActionOutOfRange;

		/*
		 * Pointer to a building type that must also be standing before this super weapon is
		 * granted. If NULL, then the building that offers the weapon is enough by itself.
		 */
		BuildingTypeClass const * AuxBuilding;

		/*
		 * This is the base file name of the sidebar cameo artwork, defaulting to the name of
		 * the rules section. The cameo is looked up under it whenever the type is read in.
		 */
		TStringID<24> SidebarImage;

		// Presentation-only Nod sidebar cameo stem (not saved or CRC'd; restored from rules).
		TStringID<24> NodSidebarImage;

		/*
		 * If this super weapon stays switched on once fired and drains its charge back down
		 * again rather than discharging in an instant, then this flag will be true. The
		 * firestorm defense works this way, which is why it has a charge drain state.
		 */
		bool UseChargeDrain;

		/*
		 * If this super weapon needs power in order to charge, then this flag will be true.
		 * An owner short of power suspends the charging rather than losing the weapon.
		 */
		bool IsPowered;

		/*
		 * If this super weapon is charged by hand rather than by the passage of time, then
		 * this flag will be true. Its timer is left stopped when the weapon is granted and
		 * after every firing, so something else must decide when it becomes ready.
		 */
		bool IsManualControl;

		/*
		 * Support powers. Cost is charged each time the weapon fires and blocks firing while the
		 * owner cannot pay. IsSupportPower puts the weapon under the Support Powers match rule
		 * rather than the superweapons rule.
		 */
		int Cost;
		bool IsSupportPower;

		/*
		 * ShowInAlertList=no keeps the weapon out of the rivals' alert list, its ready notices and the
		 * enemy charging and launch announcements. Display only: not saved, not in the match checksum;
		 * a load reads it from the rules again (Super_Read_Alert_List_Flags).
		 */
		bool IsInAlertList;
		// Presentation-only ShowTimer= flag (not saved or CRC'd; restored from rules).
		bool IsShowTimer;
		bool Shows_In_Alert_List(void) const;

		/*
		 * The craft a support power sends: AircraftCount of Aircraft for a raid or a seeding run,
		 * or one Transport (an aircraft or a tunnelling vehicle) carrying Payload for a drop.
		 */
		TechnoTypeClass const * Aircraft;
		int AircraftCount;
		TechnoTypeClass const * Transport;
		TypeList<TechnoTypeClass *> Payload;
		int DropPodPickCount;
		bool DropPodElite;
		bool Has_Drop_Pod_Payload(void) const;

		/*
		 * Cells revealed around the target by a radar scan.
		 */
		int RevealRadius;

		/*
		 * The radar scan's reveal wave (scanwave.h): the time its front takes to reach RevealRadius, in milliseconds
		 * (RevealWaveSeconds=, 0 to 3 s, default 1 s, 0 opens the whole disc at once), turned into game frames at the
		 * game speed when the scan lands; a fixed number of game frames that overrides it (RevealWaveFrames=, 0 to
		 * 300, ScanWave::FRAMES_UNSET when not set); and how the front is drawn (RevealWaveLook=, Ring or Field;
		 * display only).
		 */
		int RevealWaveFrames;
		int RevealWaveMs;
		int RevealWaveLook;

		/*
		 * Aiming limits: an enemy structure must stand within the power's area, and the target
		 * cell may lie under shroud.
		 */
		bool IsBuildingTarget;
		bool IsShroudTarget;

		/*
		 * Support power sounds: LaunchSound plays to the owner when the power fires, ArriveSound
		 * at the target as the units are sent, EffectSound at the target when a radar scan lands
		 * (heard by the owner only).
		 */
		VocType LaunchSound;
		VocType ArriveSound;
		VocType EffectSound;

		/*
		 * Radius in cells of the area a support power acts on around its aim point (AreaRadius=);
		 * -1 takes the default of its kind, see Area_Radius.
		 */
		int AreaRadius;

		/*
		 * Support power levels earned by the owner's match score (HouseClass::PointTotal), on the
		 * Definitive rules only. Level n + 1 is reached at UpgradeScore[n] points and multiplies the
		 * power's strength and area by UpgradeStrength[n] and UpgradeArea[n] percent. UpgradeCount
		 * 0 (the default) means one level and no upgrades.
		 */
		static int const UPGRADE_MAX = 4;
		int UpgradeCount;
		int UpgradeScore[UPGRADE_MAX];
		int UpgradeStrength[UPGRADE_MAX];
		int UpgradeArea[UPGRADE_MAX];

		int Upgrade_Level(HouseClass const * house) const;
		int Strength_Percent(HouseClass const * house) const;
		int Area_Radius(HouseClass const * house) const;
		static int Seed_Radius(TechnoClass const * source, int radius);
};

SuperWeaponType Special_From_Name(char const * name);
void Super_Read_Alert_List_Flags(CCINIClass const & ini);
void Super_Read_Drop_Pod_Rules(CCINIClass const & ini);
