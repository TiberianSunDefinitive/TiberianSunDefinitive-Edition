/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#define INCLUDE_COM
#include "always.h"

#include "suprtype.h"

#include "_map.h"
#include "_mixfile.h"
#include "_weapon.h"
#include "alertlist.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "findmake.h"
#include "globals.h"
#include "mixfile.h"
#include "mouse.h"
#include "rulegate.h"
#include "savestamps.h"
#include "savestream.h"
#include "emprange.h"
#include "scanwave.h"
#include "startdelivery.h"
#include "super.h"
#include "supportcheck.h"
#include "vehdroppod.h"
#include "sun.h"
#include "swizzle.h"
#include "house.h"
#include "houstype.h"
#include "techtype.h"
#include "tiberium.h"
#include "vox.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>
#include <cstdlib>


// Looks up any unit, infantry, aircraft or building type by the rules name an entry holds.
static TechnoTypeClass const * Techno_Type_Named(CCINIClass const & ini, char const * section, char const * entry, TechnoTypeClass const * defvalue)
{
	char name[32];
	if (ini.Get_String(section, entry, "", name, sizeof(name)) <= 0) {
		return(defvalue);
	}
	for (int index = 0; index < TechnoTypes.Count(); index++) {
		if (!strcmpi(name, TechnoTypes[index]->Name())) {
			return(TechnoTypes[index]);
		}
	}
	return(NULL);
}


// Reads up to max comma separated numbers; with percent, multipliers such as 1.25 come back as 125.
static int Read_Number_List(CCINIClass const & ini, char const * section, char const * entry, int * out, int max, bool percent)
{
	char buffer[128];
	if (ini.Get_String(section, entry, "", buffer, sizeof(buffer)) <= 0) {
		return(-1);
	}
	int count = 0;
	for (char * token = strtok(buffer, ", \t"); token != NULL && count < max; token = strtok(NULL, ", \t")) {
		out[count++] = percent ? (int)(atof(token) * 100.0 + 0.5) : atoi(token);
	}
	return(count);
}


// UpgradeScore=, UpgradeStrength=, UpgradeArea=: one entry per level above the first.
static ShapeSet const * Load_Nod_Cameo_Data(TStringID<24> const & stem)
{
	char const * name = (char const *)stem;
	if (name == NULL || name[0] == '\0') {
		return(NULL);
	}
	char fullname[_MAX_FNAME + _MAX_EXT];
	_makepath(fullname, NULL, NULL, name, ".SHP");
	return((ShapeSet const *)MFCD::Retrieve_Or_Loose(fullname));
}


static bool House_Uses_Nod_Cameo(HouseClass const * house)
{
	return(house != NULL && (house->ActLike == HOUSE_BAD || (house->Class != NULL && (house->Class->Side == SIDE_NOD || house->Class->House == HOUSE_BAD))));
}


static void Read_Upgrades(CCINIClass const & ini, char const * section, SuperWeaponTypeClass & type)
{
	int const max = SuperWeaponTypeClass::UPGRADE_MAX;
	int scores[max];
	int const count = Read_Number_List(ini, section, "UpgradeScore", scores, max, false);
	if (count >= 0) {
		type.UpgradeCount = count;
		for (int index = 0; index < max; index++) {
			int const floor = (index > 0) ? type.UpgradeScore[index - 1] : 0;
			type.UpgradeScore[index] = (index < count) ? std::max(scores[index], floor) : 0;
			type.UpgradeStrength[index] = 100;
			type.UpgradeArea[index] = 100;
		}
	}
	int values[max];
	int const strengths = Read_Number_List(ini, section, "UpgradeStrength", values, max, true);
	for (int index = 0; index < strengths; index++) {
		type.UpgradeStrength[index] = std::clamp(values[index], 10, 400);
	}
	int const areas = Read_Number_List(ini, section, "UpgradeArea", values, max, true);
	for (int index = 0; index < areas; index++) {
		type.UpgradeArea[index] = std::clamp(values[index], 10, 300);
	}
}


/// <summary>
/// Converts a super weapon behavior name into its type number.
/// The behavior name says which hard coded effect a super weapon delivers -- the ion
/// cannon, the multi missile, and so on -- rather than which rules section declared it.
/// </summary>
/// <returns>Returns with the super weapon type named. Otherwise, SUPER_NONE is
/// returned.</returns>
SuperWeaponType Special_From_Name(char const * name)
{
	static const char * _names[SUPER_COUNT] = {
		"MultiMissile",
		"EMPulse",
		"Firestorm",
		"IonCannon",
		"HunterSeeker",
		"ChemMissile",
		"DropPod",
		"SupportDrop",
		"AirRaid",
		"RadarScan",
		"SeedTiberium",
		"IllumFlare"
	};

	for (int i = SUPER_FIRST; i < SUPER_COUNT; i++) {
		if (strcmpi(_names[i], name) == 0) {
			return(SuperWeaponType)(i);
		}
	}
	return(SUPER_NONE);
}


/// <summary>
/// Constructs a super weapon type of the rules name specified.
/// The new type is given a heap identifier and added to the super weapon type heap. Only
/// harmless defaults are installed here; Read_INI supplies the real characteristics.
/// </summary>
/// <param name="ininame">The rules section this super weapon is declared by.</param>
SuperWeaponTypeClass::SuperWeaponTypeClass(char const * ininame) :
	BASECLASS(ininame),
	VoxRecharge(VOX_NONE),
	VoxCharging(VOX_NONE),
	VoxImpatient(VOX_NONE),
	VoxSuspend(VOX_NONE),
	MissileLaunchedVoice(VOX_MISSILE_LAUNCH_DETECTED),
	MissileLaunchedVoiceName(),
	HasCameoSortOrder(false),
	CameoSortOrder(0),
	Type(SUPER_NONE),
	Weapon(NULL),
	RechargeTime(4500),
	CameoData(NULL),
	NodCameoData(NULL),
	Action(ACTION_NONE),
	ActionOutOfRange(ACTION_NONE),
	AuxBuilding(NULL),
	SidebarImage(),
	NodSidebarImage(),
	UseChargeDrain(false),
	IsPowered(true),
	IsManualControl(false),
	Cost(0),
	IsSupportPower(false),
	IsInAlertList(true),
	IsShowTimer(true),
	Aircraft(NULL),
	AircraftCount(1),
	Transport(NULL),
	Payload(),
	DropPodPickCount(0),
	DropPodElite(false),
	RevealRadius(0),
	RevealWaveFrames(ScanWave::FRAMES_UNSET),
	RevealWaveMs(ScanWave::DEFAULT_MS),
	RevealWaveLook(ScanWave::LOOK_FIELD),
	IsBuildingTarget(false),
	IsShroudTarget(true),
	LaunchSound(VOC_NONE),
	ArriveSound(VOC_NONE),
	EffectSound(VOC_NONE),
	AreaRadius(-1),
	UpgradeCount(0),
	UpgradeScore(),
	UpgradeStrength(),
	UpgradeArea()
{
	Create_ID();
	HeapID = (SuperWeaponType)SuperWeaponTypes.Count();
	SuperWeaponTypes.Add(this);
	SidebarImage = IniName;
}


/// <summary>
/// Removes this super weapon type from the game.
/// The type is unlinked from the super weapon type heap so that nothing can reach it
/// afterwards.
/// </summary>
SuperWeaponTypeClass::~SuperWeaponTypeClass(void)
{
	SuperWeaponTypes.Delete(this);
}


/// <summary>
/// Fetches the class identifier of this object.
/// The save game system uses this to know which class to construct when the object is
/// read back in.
/// </summary>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE SuperWeaponTypeClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_SuperWeaponTypeClass;
	return(S_OK);
}


/// <summary>
/// Re-attaches the artwork this super weapon type names.
/// The sidebar cameo is fetched from the mix files again once the members have been
/// read, since artwork is never written to a save game.
/// </summary>
void SuperWeaponTypeClass::Post_Load(void)
{
	BASECLASS::Post_Load();

	char fullname[_MAX_FNAME+_MAX_EXT];
	_makepath(fullname, NULL, NULL, SidebarImage, ".SHP");
	CameoData = (ShapeSet *)MFCD::Retrieve_Or_Loose(fullname);
	if (CameoData == NULL) {
		CameoData = (ShapeSet *)MFCD::Retrieve("XXICON.SHP");
	}
	NodCameoData = Load_Nod_Cameo_Data(NodSidebarImage);
}


/// <summary>
/// Lists the members this super weapon type carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void SuperWeaponTypeClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(HeapID);
	stream.Serialize(Weapon);
	stream.Serialize(VoxRecharge);
	stream.Serialize(VoxCharging);
	stream.Serialize(VoxImpatient);
	stream.Serialize(VoxSuspend);
	stream.Serialize(RechargeTime);
	stream.Serialize(Type);
	// CameoData -- artwork, fetched from the mix files again as this loads.
	stream.Serialize(Action);
	stream.Serialize(AuxBuilding);
	stream.Serialize(SidebarImage);
	stream.Serialize(UseChargeDrain);
	stream.Serialize(IsPowered);
	stream.Serialize(IsManualControl);
	if (stream.Version() >= 0x00021B) {
		stream.Serialize(Cost);
		stream.Serialize(IsSupportPower);
		stream.Serialize(Aircraft);
		stream.Serialize(AircraftCount);
		stream.Serialize(Transport);
		stream.Serialize(Payload);
		stream.Serialize(RevealRadius);
		stream.Serialize(IsBuildingTarget);
		stream.Serialize(IsShroudTarget);
	}
	if (stream.Version() >= 0x000225) {
		stream.Serialize(LaunchSound);
		stream.Serialize(ArriveSound);
		stream.Serialize(EffectSound);
		stream.Serialize(AreaRadius);
	}
	if (stream.Version() >= 0x00022C) {
		stream.Serialize(UpgradeCount);
		stream.Serialize(UpgradeScore);
		stream.Serialize(UpgradeStrength);
		stream.Serialize(UpgradeArea);
	}
	if (stream.Version() >= SaveStamps::Wave_2000) {
		stream.Serialize(MissileLaunchedVoice);
	}
	if (stream.Version() >= SaveStamps::Armor_And_Eva_Registries) {
		stream.Serialize(MissileLaunchedVoiceName);
	} else if (stream.Is_Loading()) {
		MissileLaunchedVoiceName.clear();
	}
	if (stream.Version() >= SaveStamps::Scan_Wave) {
		stream.Serialize(RevealWaveFrames);
		stream.Serialize(RevealWaveMs);
		stream.Serialize(RevealWaveLook);
	}
	if (stream.Version() >= SaveStamps::AllyBuild_Sort_And_Silo_Phases) {
		stream.Serialize(HasCameoSortOrder);
		stream.Serialize(CameoSortOrder);
	} else if (stream.Is_Loading()) {
		HasCameoSortOrder = false;
		CameoSortOrder = 0;
	}
}


/// <summary>
/// Fetches the run time type of this object.
/// </summary>
/// <returns>Returns with RTTI_SUPERWEAPONTYPE.</returns>
RTTIType SuperWeaponTypeClass::Fetch_RTTI(void) const
{
	return(RTTI_SUPERWEAPONTYPE);
}


/// <summary>
/// Submits this super weapon type to the game state checksum.
/// This routine is used by the multiplayer sync check to prove that every machine is
/// playing with the same rules.
/// </summary>
void SuperWeaponTypeClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(HeapID);
	crc(Action);
	crc(VoxRecharge);
	crc(VoxCharging);
	crc(VoxImpatient);
	crc(VoxSuspend);
	crc(MissileLaunchedVoice);
	crc(IsPowered);
	crc(RechargeTime);
	crc(Type);
	crc(UseChargeDrain);
	crc(IsManualControl);
	crc(Cost);
	crc(IsSupportPower);
	crc(AircraftCount);
	crc(Payload.Count());
	if (DropPodPickCount > 0 || DropPodElite) {
		crc(DropPodPickCount);
		crc(DropPodElite);
	}
	crc(RevealRadius);
	crc(RevealWaveFrames);
	crc(RevealWaveMs);
	crc(IsBuildingTarget);
	crc(IsShroudTarget);
	crc(AreaRadius);
	crc(UpgradeCount);
	for (int index = 0; index < UpgradeCount; index++) {
		crc(UpgradeScore[index]);
		crc(UpgradeStrength[index]);
		crc(UpgradeArea[index]);
	}
}


/// <summary>
/// Fetches the heap identifier of this super weapon type.
/// </summary>
/// <returns>Returns with the index of this object within the super weapon type heap.</returns>
int SuperWeaponTypeClass::Fetch_Heap_ID(void) const
{
	return(HeapID);
}


/// <summary>
/// Fetches this super weapon's characteristics from the rules.
/// This routine picks up the weapon, the announcement voices, the recharge delay, and
/// the sidebar cameo artwork. A missing cameo falls back on the generic icon so that the
/// sidebar always has something to draw.
/// </summary>
/// <returns>bool; Was the database entry found and read?</returns>
bool SuperWeaponTypeClass::Read_INI(CCINIClass const & ini)
{
	if (BASECLASS::Read_INI(ini)) {

		Weapon = TGet_Class(ini, IniName, "WeaponType", Weapon);

		VoxRecharge = ini.Get_VoxType(IniName, "RechargeVoice", VoxRecharge);
		VoxCharging = ini.Get_VoxType(IniName, "ChargingVoice", VoxCharging);
		VoxImpatient = ini.Get_VoxType(IniName, "ImpatientVoice", VoxImpatient);
		VoxSuspend = ini.Get_VoxType(IniName, "SuspendVoice", VoxSuspend);
		if (ini.Is_Present(IniName, "MissileLaunchedVoice")) {
			std::string const voice = ini.Get_String(IniName, "MissileLaunchedVoice", "");
			std::string_view const trimmed = EvaRegistry::Trim_Ascii(voice);
			if (trimmed.empty() || EvaRegistry::Equals_Ignore_Case(trimmed, "none") || EvaRegistry::Equals_Ignore_Case(trimmed, "<none>")) {
				MissileLaunchedVoiceName = "none";
				MissileLaunchedVoice = VOX_NONE;
			} else {
				MissileLaunchedVoiceName.assign(trimmed);
				MissileLaunchedVoice = Vox_From_Name(MissileLaunchedVoiceName.c_str());
			}
		}

		Action = ini.Get_ActionType(IniName, "Action", Action);
		ActionOutOfRange = ini.Get_ActionType(IniName, "ActionOutOfRange", ActionOutOfRange);
		IsPowered = ini.Get_Bool(IniName, "IsPowered", IsPowered);

		char buffer[40];
		ini.Get_String(IniName, "Type", "", buffer, sizeof(buffer));
		if (strlen(buffer) != 0) {
			SuperWeaponType type = Special_From_Name(buffer);
			if (type != SUPER_NONE) Type = type;
		}

		AuxBuilding = TGet_Class(ini, IniName, "AuxBuilding", AuxBuilding);
		UseChargeDrain = ini.Get_Bool(IniName, "UseChargeDrain", UseChargeDrain);
		IsManualControl = ini.Get_Bool(IniName, "ManualControl", IsManualControl);

		Cost = std::max(0, ini.Get_Int(IniName, "Cost", Cost));
		IsSupportPower = ini.Get_Bool(IniName, "SupportPower", IsSupportPower);
		IsInAlertList = ini.Get_Bool(IniName, "ShowInAlertList", IsInAlertList);
		IsShowTimer = ini.Get_Bool(IniName, "ShowTimer", IsShowTimer);
		Aircraft = Techno_Type_Named(ini, IniName, "Aircraft", Aircraft);
		AircraftCount = std::clamp(ini.Get_Int(IniName, "AircraftCount", AircraftCount), 1, 10);
		Transport = Techno_Type_Named(ini, IniName, "Transport", Transport);
		Payload = ini.Get_TechnoType_List(IniName, "Payload", Payload);
		DropPodPickCount = VehDropPod::Clamp_Pick_Count(ini.Get_Int(IniName, "DropPodPickCount", DropPodPickCount));
		DropPodElite = ini.Get_Bool(IniName, "DropPodElite", DropPodElite);
		RevealRadius = std::clamp(ini.Get_Int(IniName, "RevealRadius", RevealRadius), 0, 10);
		bool const has_wave_seconds = ini.Is_Present(IniName, "RevealWaveSeconds");
		bool const has_wave_frames = ini.Is_Present(IniName, "RevealWaveFrames");
		{
			char seconds[32] = {};
			ini.Get_String(IniName, "RevealWaveSeconds", "", seconds, sizeof(seconds));
			RevealWaveMs = std::clamp(ScanWave::Parse_Ms(seconds, RevealWaveMs), 0, ScanWave::MS_MAX);
		}
		if (has_wave_seconds && !has_wave_frames) {
			RevealWaveFrames = ScanWave::FRAMES_UNSET;
		}
		RevealWaveFrames = ini.Get_Int(IniName, "RevealWaveFrames", RevealWaveFrames);
		RevealWaveFrames = (RevealWaveFrames < 0) ? ScanWave::FRAMES_UNSET : std::min(RevealWaveFrames, ScanWave::FRAMES_MAX);
		{
			char look[16] = {};
			ini.Get_String(IniName, "RevealWaveLook", RevealWaveLook == ScanWave::LOOK_RING ? "Ring" : "Field", look, sizeof(look));
			RevealWaveLook = (_stricmp(look, "Ring") == 0) ? ScanWave::LOOK_RING : ScanWave::LOOK_FIELD;
		}
		IsBuildingTarget = ini.Get_Bool(IniName, "TargetBuildingsOnly", IsBuildingTarget);
		IsShroudTarget = ini.Get_Bool(IniName, "AllowShroudTarget", IsShroudTarget);
		if (ini.Is_Present(IniName, "CameoSortOrder")) {
			HasCameoSortOrder = true;
			CameoSortOrder = ini.Get_Int(IniName, "CameoSortOrder", CameoSortOrder);
		}
		LaunchSound = ini.Get_VocType(IniName, "LaunchSound", LaunchSound);
		ArriveSound = ini.Get_VocType(IniName, "ArriveSound", ArriveSound);
		EffectSound = ini.Get_VocType(IniName, "EffectSound", EffectSound);
		AreaRadius = std::clamp(ini.Get_Int(IniName, "AreaRadius", AreaRadius), -1, 10);
		Read_Upgrades(ini, IniName, *this);

		double recharge = ini.Get_Float(IniName, "RechargeTime");
		if (recharge != 0.0) {
			RechargeTime = recharge * TICKS_PER_MINUTE;
		}

		ini.Get_String(IniName, "SidebarImage", SidebarImage);

		char fullname[_MAX_FNAME+_MAX_EXT];
		_makepath(fullname, NULL, NULL, SidebarImage, ".SHP");
		CameoData = (ShapeSet *)MFCD::Retrieve_Or_Loose(fullname);
		if (CameoData == NULL) {
			CameoData = (ShapeSet *)MFCD::Retrieve("XXICON.SHP");
		}

		ini.Get_String(IniName, "NodSidebarImage", NodSidebarImage);
		NodCameoData = Load_Nod_Cameo_Data(NodSidebarImage);

		return(true);
	}
	return(false);
}


/// <summary>
/// True if the rivals' alert list, its notices and its announcements may mention this weapon.
/// </summary>
bool SuperWeaponTypeClass::Shows_In_Alert_List(void) const
{
	return(Alert_List_Shows(IsSupportPower, IsInAlertList, IsShowTimer));
}


/// <summary>
/// Re-reads ShowInAlertList= for every type after a load, since the flag is not saved.
/// </summary>
bool SuperWeaponTypeClass::Has_Drop_Pod_Payload(void) const
{
	return(Type == SUPER_DROP_PODS && VehDropPod::Has_Custom_Payload(Payload.Count()));
}


void Super_Read_Alert_List_Flags(CCINIClass const & ini)
{
	for (int index = 0; index < SuperWeaponTypes.Count(); index++) {
		SuperWeaponTypeClass * type = SuperWeaponTypes[index];
		type->IsInAlertList = ini.Get_Bool(type->IniName, "ShowInAlertList", true);
	}
}


void Super_Read_Drop_Pod_Rules(CCINIClass const & ini)
{
	for (int index = 0; index < SuperWeaponTypes.Count(); index++) {
		SuperWeaponTypeClass * type = SuperWeaponTypes[index];
		if (ini.Is_Present(type->IniName)) {
			type->DropPodPickCount = VehDropPod::Clamp_Pick_Count(ini.Get_Int(type->IniName, "DropPodPickCount", type->DropPodPickCount));
			type->DropPodElite = ini.Get_Bool(type->IniName, "DropPodElite", type->DropPodElite);
		}
	}
}


void SuperWeaponTypeClass::Read_Local_Presentation(CCINIClass const & ini)
{
	if (ini.Is_Present(IniName)) {
		ActionOutOfRange = ini.Get_ActionType(IniName, "ActionOutOfRange", ActionOutOfRange);
		IsShowTimer = ini.Get_Bool(IniName, "ShowTimer", IsShowTimer);
		ini.Get_String(IniName, "NodSidebarImage", NodSidebarImage);
		NodCameoData = Load_Nod_Cameo_Data(NodSidebarImage);
	}
}


char const * SuperWeaponTypeClass::Sidebar_Image_For_House(HouseClass const * house) const
{
	char const * nod_name = (char const *)NodSidebarImage;
	if (House_Uses_Nod_Cameo(house) && nod_name != NULL && nod_name[0] != '\0') {
		return(nod_name);
	}
	return((char const *)SidebarImage);
}


ShapeSet const * SuperWeaponTypeClass::Cameo_For_House(HouseClass const * house) const
{
	if (House_Uses_Nod_Cameo(house) && NodCameoData != NULL) {
		return(NodCameoData);
	}
	return(CameoData);
}


/// <summary>
/// Converts a rules name into a super weapon type number.
/// </summary>
/// <returns>Returns with the super weapon type that bears the name. Otherwise, SUPER_NONE
/// is returned.</returns>
SuperWeaponType SuperWeaponTypeClass::From_Name(char const * name)
{
	if (name != NULL) {
		for (int classid = SUPER_FIRST; classid < SuperWeaponTypes.Count(); classid++) {
			if (stricmp(SuperWeaponTypes[classid]->IniName, name) == 0) {
				return(SuperWeaponType)classid;
			}
		}
	}
	return(SUPER_NONE);
}


/// <summary>
/// Fetches the super weapon type that performs the action specified.
/// This routine is used to work back from a mouse action to the super weapon that
/// offers it.
/// </summary>
/// <returns>Returns with a pointer to the matching super weapon type. Otherwise, NULL is
/// returned.</returns>
SuperWeaponTypeClass * SuperWeaponTypeClass::From_Action(ActionType action)
{
	for (int classid = SUPER_FIRST; classid < SuperWeaponTypes.Count(); classid++) {
		if (SuperWeaponTypes[classid]->Action == action) {
			return(SuperWeaponTypes[classid]);
		}
	}
	return(NULL);
}


/// <summary>
/// Fetches the super weapon type of the name specified, creating it if need be.
/// This routine is used while the rules are being parsed so that a super weapon may be
/// referred to before its own section has been reached.
/// </summary>
/// <returns>Returns with a pointer to the super weapon type object.</returns>
SuperWeaponTypeClass * SuperWeaponTypeClass::Find_Or_Make(const char *name)
{
	return(TFind_Or_Make<SuperWeaponTypeClass>(name, SuperWeaponTypes));
}


/// <summary>
/// Can this support power be aimed at the cell specified? See Support_Refusal.
/// </summary>
/// <param name="object">The object under the cursor, or NULL to look at the cell alone.</param>
bool SuperWeaponTypeClass::Is_Valid_Target(Cell const & cell, ObjectClass const * object, HouseClass const * house, bool seen) const
{
	return(Support_Refusal(cell, house, seen) == SupportCheck::REFUSE_NONE);
}


/// <summary>
/// Why this support power cannot be aimed at the cell (a SupportCheck::Refusal), or REFUSE_NONE. It holds every
/// check that could stop a call once it is paid for: an air raid needs an enemy structure in its area, a drop a
/// cell where its transport can set down and let its passengers out, a seeding run ground that can take
/// Tiberium. Every machine runs it as the power fires, so without seen it reads synced state only.
/// </summary>
/// <param name="seen">For the cursor only: a structure under the local player's shroud does
/// not count, so that the cursor cannot be used to find one.</param>
int SuperWeaponTypeClass::Support_Refusal(Cell const & cell, HouseClass const * house, bool seen) const
{
	if (!Map.In_Local_Radar(cell)) {
		return(SupportCheck::REFUSE_OUTSIDE);
	}
	if (IsBuildingTarget) {
		int const radius = Area_Radius(house);
		for (int dy = -radius; dy <= radius; dy++) {
			for (int dx = -radius; dx <= radius; dx++) {
				Cell const spot(cell.X + dx, cell.Y + dy);
				if (dx * dx + dy * dy > radius * radius || !Map.In_Local_Radar(spot)) continue;
				if (seen && Map[spot].Is_Shrouded()) continue;
				if (Is_Raid_Target(Map[spot].Cell_Building(), house, dx == 0 && dy == 0)) {
					return(SupportCheck::REFUSE_NONE);
				}
			}
		}
		return(SupportCheck::REFUSE_NO_TARGET);
	}
	if (Type == SUPER_SUPPORT_DROP && Transport != NULL) {
		if (SuperClass::Support_Landing_Cell(this, cell) != CELL_NONE) {
			return(SupportCheck::REFUSE_NONE);
		}
		// A tunnelling transport surfaces where it lands; an aircraft sets down.
		return(Transport->RTTI == RTTI_AIRCRAFTTYPE ? SupportCheck::REFUSE_NO_LANDING : SupportCheck::REFUSE_NO_SURFACE);
	}
	if (Has_Drop_Pod_Payload()) {
		if (SuperClass::Drop_Pod_Landing_Cell(this, cell) != CELL_NONE) {
			return(SupportCheck::REFUSE_NONE);
		}
		return(SupportCheck::REFUSE_NO_LANDING);
	}
	if (Type == SUPER_SEED_TIBERIUM) {
		int const radius = Area_Radius(house);
		for (int dy = -radius; dy <= radius; dy++) {
			for (int dx = -radius; dx <= radius; dx++) {
				Cell const spot(cell.X + dx, cell.Y + dy);
				// Only the play area counts: Tiberium in the hidden border past the map's edge is out of everyone's reach.
				if (std::abs(dx) + std::abs(dy) > radius || !Map.In_Local_Radar(spot)) continue;
				if (Seed_Takes(Map[spot])) {
					return(SupportCheck::REFUSE_NONE);
				}
			}
		}
		return(SupportCheck::REFUSE_NO_GROUND);
	}
	return(SupportCheck::REFUSE_NONE);
}


/// <summary>
/// Why the local player's cursor refuses the cell for this support power: unexplored ground where the power may
/// not be aimed, else Support_Refusal as the player sees the map. Presentation only.
/// </summary>
int SuperWeaponTypeClass::Cursor_Refusal(Cell const & cell) const
{
	if (!IsShroudTarget && Map.In_Radar(cell) && Map[cell].Is_Shrouded()) {
		return(SupportCheck::REFUSE_SHROUD);
	}
	return(Support_Refusal(cell, PlayerPtr, !IsShroudTarget));
}


/// <summary>
/// May an air raid of this house strike the object? An object of a house that takes no part in
/// the match (a civilian or tech structure) counts only when the raid is aimed straight at it.
/// The answer depends on synced state alone, so every machine agrees.
/// </summary>
bool SuperWeaponTypeClass::Is_Raid_Target(TechnoClass const * techno, HouseClass const * house, bool aimed)
{
	if (techno == NULL || house == NULL || techno->IsInLimbo || !techno->IsActive || techno->Strength <= 0) {
		return(false);
	}
	if (house->Is_Ally(techno) || !techno->TClass->IsLegalTarget || techno->TClass->IsInvisible || techno->In_Air()) {
		return(false);
	}
	if (techno->RTTI == RTTI_BUILDING && ((BuildingClass const *)techno)->Class->IsInvisibleInGame) {
		return(false);
	}
	if (techno->Cloak == CLOAKED && !Map[techno->Get_Coord().As_Cell()].Is_Sensed(house->HeapID)) {
		return(false);
	}
	return(aimed || !techno->House->Class->IsMultiplayPassive);
}


/// <summary>
/// Fetches the seeding warhead this power's craft drops, or NULL when the power seeds nothing
/// (not a seeding run, no craft, or a craft whose weapon plants no Tiberium).
/// </summary>
WarheadTypeClass const * SuperWeaponTypeClass::Seed_Warhead(void) const
{
	if (Type != SUPER_SEED_TIBERIUM || Aircraft == NULL) {
		return(NULL);
	}
	WeaponDataStruct const * data = Aircraft->Get_Weapon(0);
	WarheadTypeClass const * warhead = (data != NULL && data->Weapon != NULL) ? data->Weapon->WarheadPtr : NULL;
	if (warhead == NULL || warhead->SeedTiberium < 0 || warhead->SeedTiberium >= Tiberiums.Count()) {
		return(NULL);
	}
	return(warhead);
}


/// <summary>
/// Would this power's seed bomb plant on the cell? It mirrors Explosion_Damage and
/// CellClass::Place_Tiberium: a cell with a structure is skipped; bare ground that can take the
/// warhead's Tiberium germinates; a cell already carrying that Tiberium thickens while it can
/// still grow. Reads synced map state only.
/// </summary>
bool SuperWeaponTypeClass::Seed_Takes(CellClass const & cell) const
{
	if (cell.Cell_Building() != NULL) {
		return(false);
	}
	WarheadTypeClass const * warhead = Seed_Warhead();
	if (warhead == NULL) {
		return(cell.Can_Tiberium_Germinate(NULL));
	}
	TiberiumClass const * tiberium = Tiberiums[warhead->SeedTiberium];
	if (warhead->SeedStage >= tiberium->FrameCount) {
		return(false);
	}
	if (cell.Can_Tiberium_Germinate(tiberium)) {
		return(true);
	}
	return(cell.Can_Tiberium_Grow() && cell.Tiberium_Type_Here() == (TiberiumType)warhead->SeedTiberium);
}


/// <summary>
/// Fetches the radius in cells of the area this power acts on around its aim point. A radar
/// scan's is its RevealRadius and a seeding run's is the diamond its bomb seeds, whatever
/// AreaRadius= says, so that the answer is what the simulation does. For the rest it is
/// AreaRadius= when set, else 3 for an air raid or a drop and 0 for any other super weapon.
/// </summary>
int SuperWeaponTypeClass::Area_Radius(void) const
{
	if (Type == SUPER_RADAR_SCAN) {
		return(RevealRadius);
	}
	if (Type == SUPER_ILLUM_FLARE) {
		return(RevealRadius > 0 ? RevealRadius : 5);
	}
	if (Type == SUPER_SEED_TIBERIUM) {
		WarheadTypeClass const * warhead = Seed_Warhead();
		if (warhead != NULL) {
			return(warhead->SeedRadius);
		}
	}
	if (AreaRadius >= 0) {
		return(AreaRadius);
	}
	switch (Type) {
		case SUPER_AIR_RAID: return(3);
		case SUPER_SUPPORT_DROP: return(3);
		case SUPER_DROP_PODS: return(Has_Drop_Pod_Payload() ? 3 : 0);
		case SUPER_SEED_TIBERIUM: return(2);
		default: return(0);
	}
}


/// <summary>
/// Fetches the level, 0 for the first, this support power has for the house. It follows the
/// house's match score, which every machine keeps alike, so the simulation may act on it.
/// </summary>
int SuperWeaponTypeClass::Upgrade_Level(HouseClass const * house) const
{
	if (house == NULL || !IsSupportPower || UpgradeCount <= 0 || !RuleGate::Support_Power_Upgrades()) {
		return(0);
	}
	int level = 0;
	while (level < UpgradeCount && house->PointTotal >= UpgradeScore[level]) {
		level++;
	}
	return(level);
}


/// <summary>
/// Fetches the percentage this power's strength has at the house's level: what its craft hit
/// for and, for a drop, what its units take and deal.
/// </summary>
int SuperWeaponTypeClass::Strength_Percent(HouseClass const * house) const
{
	int const level = Upgrade_Level(house);
	return(level > 0 ? UpgradeStrength[level - 1] : 100);
}


/// <summary>
/// Fetches the radius of this power's area at the house's level (Area_Radius scaled by the
/// level's UpgradeArea), within what the effect can reach.
/// </summary>
int SuperWeaponTypeClass::Area_Radius(HouseClass const * house) const
{
	int const base = Area_Radius();
	int const level = Upgrade_Level(house);
	if (level == 0) {
		return(base);
	}
	int const radius = (base * UpgradeArea[level - 1] + 50) / 100;
	return(std::clamp(radius, 0, Type == SUPER_SEED_TIBERIUM ? 5 : 10));
}


/// <summary>
/// Fetches the radius a seeding warhead plants at when the source dropped it: the warhead's own
/// radius, scaled by the seeding power's level when the source is that power's craft.
/// </summary>
int SuperWeaponTypeClass::Seed_Radius(TechnoClass const * source, int radius)
{
	if (source == NULL || !source->IsALoaner) {
		return(radius);
	}
	SuperWeaponTypeClass const * power = Support_Power_Of(source->TClass);
	if (power == NULL || power->Type != SUPER_SEED_TIBERIUM || power->Aircraft != source->TClass) {
		return(radius);
	}
	int const level = power->Upgrade_Level(source->House);
	if (level == 0) {
		return(radius);
	}
	return(std::clamp((radius * power->UpgradeArea[level - 1] + 50) / 100, 0, 5));
}


/// <summary>
/// Fetches the support power that sends craft of this type, or NULL if none does.
/// </summary>
SuperWeaponTypeClass const * SuperWeaponTypeClass::Support_Power_Of(TechnoTypeClass const * type)
{
	if (type == NULL) {
		return(NULL);
	}
	for (int index = 0; index < SuperWeaponTypes.Count(); index++) {
		SuperWeaponTypeClass const * super = SuperWeaponTypes[index];
		if (super->IsSupportPower && (super->Aircraft == type || super->Transport == type)) {
			return(super);
		}
	}
	return(NULL);
}


/// <summary>
/// Is the craft type one that support powers send in and take back off the map?
/// </summary>
bool SuperWeaponTypeClass::Is_Support_Aircraft(TechnoTypeClass const * type)
{
	if (type == NULL) {
		return(false);
	}
	for (int index = 0; index < SuperWeaponTypes.Count(); index++) {
		SuperWeaponTypeClass const * super = SuperWeaponTypes[index];
		if (super->IsSupportPower && (super->Aircraft == type || super->Transport == type)) {
			return(true);
		}
	}
	return(StartDelivery::Is_Tunnel_Transport(type));
}


/// <summary>
/// Determines the action to perform when this super weapon is aimed at a target.
/// Most super weapons simply report the action their rules entry names. The EM pulse is
/// the exception, since it must be delivered by a powered pulse cannon -- this routine
/// tells the cursor logic whether the player has one that can reach the target.
/// </summary>
/// <param name="object">The object being targeted, or NULL if the cell itself is the
/// target.</param>
/// <returns>Returns with the action to perform, which the caller turns into a mouse
/// shape.</returns>
bool SuperWeaponTypeClass::Can_Target_EM_Pulse(Cell const & cell, ObjectClass const * object) const
{
	AbstractClass const * target;
	Cell target_cell;

	if (object != NULL) {
		target = object;
		target_cell = object->PositionCell;
	} else {
		target = &Map[cell];
		target_cell = cell;
	}

	BuildingClass * cannon = NULL;
	int mindist = INT_MAX;

	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * building = Buildings[i];
		if (building->Class->IsEMPulseCannon && building->House == PlayerPtr && building->Is_Powered_On()) {
			if (building->Distance(target) < mindist) {
				mindist = building->Distance(target);
				cannon = building;
			}
		}
	}

	if (cannon == NULL) {
		return(false);
	}

	WeaponTypeClass * weap = cannon->Get_Class_Weapon_Data()->Weapon;
	if (weap == NULL) {
		return(false);
	}
	int const range = weap->Range / CELL_LEPTON;
	Cell const dist(target_cell - cannon->PositionCell);
	return(EmpRange::Is_In_Range(dist.X, dist.Y, range));
}


ActionType SuperWeaponTypeClass::What_Action(Cell const & cell, ObjectClass * object)
{
	if (IsSupportPower || Has_Drop_Pod_Payload()) {
		return(Cursor_Refusal(cell) == SupportCheck::REFUSE_NONE ? Action : ACTION_SUPPORT_NO);
	}

	if (Type != SUPER_EM_PULSE) {
		return(Action);
	}

	return(EmpRange::Resolve_Action(Can_Target_EM_Pulse(cell, object), Action, ActionOutOfRange));
}
