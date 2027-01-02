/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aidefend.h"

#include "_map.h"
#include "_rules.h"
#include "_warhead.h"
#include "aiattackctl.h"
#include "aibase.h"
#include "aidefence.h"
#include "aifix.h"
#include "ailearnctl.h"	// learn-2431
#include "ailog.h"
#include "aimemory.h"
#include "aipersonality.h"
#include "aivision.h"
#include "basedefence.h"
#include "building.h"
#include "builtype.h"
#include "bullettype.h"
#include "cell.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "map.h"
#include "rules.h"
#include "session.h"
#include "team.h"
#include "teamtype.h"
#include "techno.h"
#include "techtype.h"
#include "tertiary.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

/*
 * Simulation code. Whole numbers only, no random numbers; Units and Infantry are walked in array order (once per
 * call), a group in the order it was sent, UnitTypes and Buildings in index order.
 */
namespace
{
	using namespace BaseDefence;

	// The objects of one raid (Record.Raids, same order); not saved (rebuilt on load), dropped by Forget.
	struct RaidObjects
	{
		UnitClass * Harvester = NULL;
		TechnoClass * Shooter = NULL;
		std::vector<FootClass *> Escort;	// the objects of Raid::Escort, same order
	};

	struct HouseState
	{
		Incident Record;
		std::vector<FootClass *> Feet;	// the objects of Record.Group, same order; not saved (rebuilt on load)
		std::vector<RaidObjects> RaidFeet;
	};

	HouseState States[AIVision::HOUSE_SLOTS];

	HouseState * State_Of(HouseClass const * house)
	{
		if (house == NULL) {
			return(NULL);
		}
		int const slot = (int)house->HeapID;
		return(slot >= 0 && slot < AIVision::HOUSE_SLOTS ? &States[slot] : NULL);
	}

	Values Values_Now(void)
	{
		Values values;
		values.Window = std::max(1, Rule->AIOverhaul.DefenceWindow);
		values.Cap = std::clamp(Rule->AIOverhaul.DefenceCap, 0, 100);
		values.Answer = std::max(0, Rule->AIOverhaul.DefenceAnswer);
		values.LostShare = std::clamp(Rule->AIOverhaul.DefenceLostShare, 1, 100);
		values.Leash = std::max(1, Rule->AIOverhaul.DefenceLeash);
		values.Delay = std::max(1, (int)(TICKS_PER_MINUTE * Rule->BaseDefenseDelay));
		values.Quiet = std::max(1, Rule->AIOverhaul.HarvestQuiet);
		values.Clear = std::max(0, Rule->AIOverhaul.HarvestClear);
		values.Escort = std::clamp(Rule->AIOverhaul.HarvestEscort, 0, MAX_ESCORTS);
		return(values);
	}

	char const * Stage_Name(int stage)
	{
		switch (stage) {
			case STAGE_ANSWER: return("answer");
			case STAGE_ALLIN: return("allin");
			case STAGE_HOLD: return("hold");
			default: return("none");
		}
	}

	// Has the house's own vision marked the object in the last few frames? A house whose sight is not limited
	// sees everything.
	bool Seen_Now(TechnoClass const * object, HouseClass const * house)
	{
		if (!AIVision::Governs(house)) {
			return(true);
		}
		int const frame = AIVision::Mark_Frame(object, (int)house->HeapID);
		return(frame >= 0 && Frame - frame <= SEEN_FRAMES);
	}

	// Whether the latest shooter of a house was seen before its shot marked it (AIVision::Note_Attacker marks a shooter
	// on every hit). Set by AIDefend::Note_Shot and read in the same hit: never saved, never read in a later frame.
	struct ShotSeen
	{
		int Frame = -1;
		int Shooter = 0;
		int Slot = -1;
		bool Seen = true;
	};
	constexpr int RECENT_SHOT_SLOTS = 16;
	ShotSeen RecentShots[RECENT_SHOT_SLOTS];
	int RecentShotHead = 0;

	// Was the shooter in the house's sight before this hit? For a hit on a unit the mark of the hit has already been
	// set (TechnoClass::Take_Damage), so the matching pre-hit entry is read newest-first.
	bool Seen_Before_Hit(TechnoClass const * shooter, HouseClass const * house)
	{
		for (int offset = 0; offset < RECENT_SHOT_SLOTS; offset++) {
			int const idx = (RecentShotHead - 1 - offset + RECENT_SHOT_SLOTS) % RECENT_SHOT_SLOTS;
			ShotSeen const & entry = RecentShots[idx];
			if (entry.Frame == (int)Frame && entry.Shooter == shooter->ID && entry.Slot == (int)house->HeapID) {
				return(entry.Seen);
			}
		}
		return(Seen_Now(shooter, house));
	}

	// A warhead's armour modifiers as whole percents, by its index in Warheads: turned once (rounded) when first
	// asked for in a scenario, so the decisions read whole numbers only.
	std::vector<std::vector<int>> VersesPercent;

	int Verses_Percent(WarheadTypeClass const * warhead, int armor)
	{
		int const armor_count = (Rule != NULL) ? Rule->ArmorTypes.Count() : ARMOR_COUNT;
		if (warhead == NULL || armor < 0 || armor >= armor_count) {
			return(0);
		}
		if ((int)VersesPercent.size() != Warheads.Count()) {
			VersesPercent.assign(Warheads.Count(), std::vector<int>());
		}
		int const index = Warheads.ID(const_cast<WarheadTypeClass *>(warhead));
		if (index < 0 || index >= (int)VersesPercent.size()) {
			return(0);
		}
		std::vector<int> & row = VersesPercent[index];
		if ((int)row.size() != armor_count) {
			row.resize(static_cast<size_t>(armor_count));
			for (int at = 0; at < armor_count; at++) {
				row[static_cast<size_t>(at)] = (int)std::lround(warhead->Armor_Modifier(static_cast<ArmorType>(at)) * 100.0);
			}
		}
		return(row[static_cast<size_t>(armor)]);
	}

	bool Is_Foot_Kind(TechnoClass const * object)
	{
		return(object != NULL && (object->RTTI == RTTI_UNIT || object->RTTI == RTTI_INFANTRY));
	}

	bool Other_Job(FootClass const * foot)
	{
		if (foot->RTTI == RTTI_UNIT) {
			UnitTypeClass const * type = static_cast<UnitClass const *>(foot)->Class;
			return(type->IsToHarvest || type->IsToVeinHarvest || type->IsDeployToFire);
		}
		InfantryTypeClass const * type = static_cast<InfantryClass const *>(foot)->Class;
		return(type->IsEngineer || type->IsAgent || type->IsThief || type->IsCapture);
	}

	DraftFacts Facts_Of(FootClass const * foot)
	{
		DraftFacts facts;
		facts.Recruitable = foot->IsTeamRecruitable && foot->IsAutocreateRecruitable;
		facts.InTeam = foot->Team != NULL;
		facts.TeamDefence = foot->Team != NULL && foot->Team->Class->IsBaseDefense;
		facts.Hunting = foot->Mission == MISSION_HUNT;
		facts.OtherJob = Other_Job(foot);
		facts.Armed = foot->Is_Weapon_Equipped();
		facts.HoldingHill = foot->IsHoldingHill;
		return(facts);
	}

	bool Can_Hurt(FootClass const * foot, TechnoClass const * enemy)
	{
		if (foot->May_Never_Hit_Target(enemy)) {
			return(false);
		}
		int const slots[3] = { 0, 1, TertiaryWeapon::Slot };
		for (int slot : slots) {
			if (slot == TertiaryWeapon::Slot && (foot->RTTI != RTTI_UNIT || foot->TClass->IsTertiaryIndependent)) {
				continue;
			}
			if (!foot->Weapon_May_Hit_Layer(enemy, slot)) {
				continue;
			}
			WeaponTypeClass const * weapon = foot->Get_Class_Weapon_Data(slot)->Weapon;
			if (weapon != NULL && weapon->WarheadPtr != NULL
				&& Hurts_Enough(Verses_Percent(weapon->WarheadPtr, (int)enemy->TClass->Armor), Rule->AIOverhaul.DefenceHurt)) {
				return(true);
			}
		}
		return(false);
	}

	void Send(FootClass * foot, AbstractClass * anchor, TechnoClass const * enemy)
	{
		foot->Assign_Mission(MISSION_GUARD_AREA);
		foot->ArchiveTarget = anchor;
		foot->Assign_Target((AbstractClass *)enemy);
	}

	void Recall(FootClass * foot, Member const & member)
	{
		CellClass * post = &Map[Cell(member.PostX, member.PostY)];
		foot->Assign_Target(NULL);
		foot->Assign_Mission(MISSION_GUARD_AREA);
		foot->ArchiveTarget = post;
		foot->Assign_Destination(post);
	}

	struct Candidate
	{
		FootClass * Foot;
		int Distance;
		int Id;
		int Risk;
		bool Hurts;
	};

	void Recall_To(FootClass * foot, int x, int y)
	{
		CellClass * post = &Map[Cell(x, y)];
		foot->Assign_Target(NULL);
		foot->Assign_Mission(MISSION_GUARD_AREA);
		foot->ArchiveTarget = post;
		foot->Assign_Destination(post);
	}

	bool Is_Harvester_Type(UnitClass const * unit)
	{
		return(unit->Class->IsToHarvest || unit->Class->IsToVeinHarvest);
	}

	// Ends a raid: escorts still guarding the harvester walk back to their posts.
	void Close_Raid(HouseClass * house, HouseState & state, int index, char const * why)
	{
		Raid const & raid = state.Record.Raids[index];
		RaidObjects const & objects = state.RaidFeet[index];
		int recalled = 0;
		for (int at = 0; at < (int)raid.Escort.size(); at++) {
			FootClass * foot = objects.Escort[at];
			if (foot == NULL || !foot->IsActive || foot->House != house || foot->Mission != MISSION_GUARD_AREA) {
				continue;
			}
			if (foot->ArchiveTarget != NULL && foot->ArchiveTarget != (AbstractClass *)objects.Harvester) {
				continue;
			}
			Recall_To(foot, raid.Escort[at].PostX, raid.Escort[at].PostY);
			recalled++;
		}
		AI_Log(house, "HARV_CLOSE harv=%d why=%s frames=%d escorts=%d recalled=%d", raid.Harvester, why, Frame - raid.Opened,
			(int)raid.Escort.size(), recalled);
		state.Record.Raids.erase(state.Record.Raids.begin() + index);
		state.RaidFeet.erase(state.RaidFeet.begin() + index);
	}

	bool Is_Escort(HouseState const & state, FootClass const * foot)
	{
		for (RaidObjects const & objects : state.RaidFeet) {
			for (FootClass const * escort : objects.Escort) {
				if (escort == foot) {
					return(true);
				}
			}
		}
		return(false);
	}

	bool AI_Building_Is_Armed(BuildingClass const * b)
	{
		return(b != NULL && AIBase::Building_Is_Armed(b->Is_Weapon_Equipped(), b->Is_Garrison_Firing()));
	}

	bool Is_Passive_Ignored(HouseClass const * other)
	{
		return(other != NULL && other->Class != NULL
			&& AIBase::Passive_Owner_Ignored(other->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL));
	}

	bool Techno_Bridge_For_Zone(TechnoClass const * techno, Cell const & cell)
	{
		if (techno == NULL || !Map.In_Radar(cell) || !Map[cell].IsUnderBridge) {
			return(false);
		}
		if (Map[cell].Is_Overlay_Elevated_Rail()) {
			return(techno->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(techno)->Class->IsTrain && techno->IsOnBridge);
		}
		return(techno->IsOnBridge);
	}

	bool Foot_Bridge_For_Zone(FootClass const * foot, Cell const & cell, bool moving_onto)
	{
		if (foot == NULL || !Map.In_Radar(cell) || !Map[cell].IsUnderBridge) {
			return(false);
		}
		bool const raw = moving_onto ? foot->Is_Moving_Onto_Bridge() : foot->IsOnBridge;
		if (!raw) {
			return(false);
		}
		if (Map[cell].Is_Overlay_Elevated_Rail()) {
			return(foot->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(foot)->Class->IsTrain);
		}
		return(true);
	}

	// Sends a harvester to a free cell beside its refinery (or the base centre), unless it is docking, already
	// there or on its way.
	void Flee(HouseClass * house, Incident & record, Raid & raid, UnitClass * harvester)
	{
		MissionType const mission = harvester->Get_Mission();
		if (harvester->IsTethered || harvester->In_Radio_Contact() || mission == MISSION_ENTER || mission == MISSION_UNLOAD) {
			return;
		}
		Cell const here = harvester->Center_Coord().As_Cell();
		if (raid.HomeX >= 0) {
			if (Cell_Distance(here.X - raid.HomeX, here.Y - raid.HomeY) <= 2) {
				return;
			}
			// Already on its way (the move order may still be queued behind the harvest mission).
			if (mission == MISSION_MOVE || harvester->MissionQueue == MISSION_MOVE) {
				return;
			}
		}
		BuildingClass * refinery = NULL;
		for (int index = 0; index < harvester->Class->Dock.Count() && refinery == NULL; index++) {
			refinery = harvester->Find_Docking_Bay(harvester->Class->Dock[index], false);
		}
		Cell const base = refinery != NULL ? refinery->Center_Coord().As_Cell() : house->Center.As_Cell();
		Cell const harv_from = harvester->Destination_Coord().As_Cell();
		bool const harv_bridge = Foot_Bridge_For_Zone(harvester, harv_from, true);
		// The first free cell on rings around it, in a fixed order, that the harvester can reach from where it is
		// (not MapClass::Nearby_Location, whose pick depends on what the screen shows).
		Cell home = base;
		bool found = false;
		for (int ring = 1; ring <= 6 && !found; ring++) {
			for (int dy = -ring; dy <= ring && !found; dy++) {
				for (int dx = -ring; dx <= ring && !found; dx++) {
					if (std::max(std::abs(dx), std::abs(dy)) != ring) {
						continue;
					}
					Cell const cell(base.X + dx, base.Y + dy);
					if (!Map.In_Radar(cell) || Map[cell].Cell_Building() != NULL ||
							Map[cell].Land_Type() == LAND_RAILROAD || Map[cell].Land_Type() == LAND_TUNNEL ||
							Map[cell].IsUnderBridge ||
							!Map[cell].Is_Clear_To_Move(harvester->Class->Speed, false, false) ||
							!Map.Is_Same_Cell_Zone(harv_from, cell, harvester->Class->MZone, harv_bridge, false, false)) {
						continue;
					}
					home = cell;
					found = true;
				}
			}
		}
		raid.HomeX = home.X;
		raid.HomeY = home.Y;
		harvester->Assign_Target(NULL);
		harvester->Assign_Mission(MISSION_MOVE);
		harvester->Assign_Destination(&Map[home]);
		record.Harv.Flights++;
		AI_Log(house, "HARV_FLEE harv=%d from=%d,%d home=%d,%d cells=%d", raid.Harvester, here.X, here.Y, home.X, home.Y,
			Cell_Distance(here.X - home.X, here.Y - home.Y));
	}

	// The escort of a raid: one pass over the units and infantry, the nearest free ones that can hurt the shooter. A
	// shooter the house did not see before it fired is not known: any armed unit goes, to guard the harvester with no
	// target (it fights what it finds there), as the base defence does with fire from out of sight.
	void Call_Escort(HouseClass * house, HouseState & state, int index, TechnoClass * shooter, int want, bool seen)
	{
		Raid & raid = state.Record.Raids[index];
		RaidObjects & objects = state.RaidFeet[index];
		UnitClass * harvester = objects.Harvester;
		raid.EscortCalled = true;
		int const reach = AIDefence::RESCUE_REACH_CELLS * CELL_LEPTON;
		Cell const harv_cell = harvester->Center_Coord().As_Cell();
		bool const harv_bridge = Techno_Bridge_For_Zone(harvester, harv_cell);
		std::vector<Candidate> candidates;
		auto consider = [&](FootClass * foot) {
			if (foot == NULL || foot->House != house || !foot->IsActive || foot->IsInLimbo || foot->Strength <= 0) {
				return;
			}
			if (!Draftable(Facts_Of(foot)) || (seen && !Can_Hurt(foot, shooter)) || Is_Escort(state, foot)) {
				return;
			}
			int const member = Find_Member(state.Record, foot->ID);
			if (member >= 0 && state.Record.Group[member].State != MEMBER_HOME) {
				return;
			}
			int const distance = foot->Distance((AbstractClass const *)harvester);
			if (distance > reach) {
				return;
			}
			Cell const foot_from = foot->Destination_Coord().As_Cell();
			bool const foot_bridge = Foot_Bridge_For_Zone(foot, foot_from, true);
			if (!Map.Is_Same_Cell_Zone(foot_from, harv_cell, foot->TClass->MZone, foot_bridge, harv_bridge, false)) {
				return;
			}
			candidates.push_back({ foot, distance, foot->ID, foot->Risk(), true });
		};
		for (int at = 0; at < Units.Count(); at++) {
			consider(Units[at]);
		}
		for (int at = 0; at < Infantry.Count(); at++) {
			consider(Infantry[at]);
		}
		std::sort(candidates.begin(), candidates.end(), [](Candidate const & a, Candidate const & b) {
			return(a.Distance != b.Distance ? a.Distance < b.Distance : a.Id < b.Id);
		});
		int sent = 0;
		for (Candidate const & candidate : candidates) {
			if (sent >= want || (int)raid.Escort.size() >= MAX_ESCORTS) {
				break;
			}
			Cell const post = candidate.Foot->PositionCoord.As_Cell();
			Guard guard;
			guard.Id = candidate.Id;
			guard.PostX = post.X;
			guard.PostY = post.Y;
			raid.Escort.push_back(guard);
			objects.Escort.push_back(candidate.Foot);
			Send(candidate.Foot, harvester, seen ? shooter : NULL);
			state.Record.Harv.Escorts++;
			sent++;
		}
		AI_Log(house, "HARV_ESCORT harv=%d want=%d able=%d sent=%d seen=%d by=%s", raid.Harvester, want, (int)candidates.size(), sent,
			seen ? 1 : 0, shooter->TClass->Name());
	}

	void Drop_Member(HouseState & state, int index)
	{
		state.Record.Group.erase(state.Record.Group.begin() + index);
		state.Feet.erase(state.Feet.begin() + index);
	}

	bool Add(HouseState & state, FootClass * foot, int risk, int answer)
	{
		Cell const here = foot->PositionCoord.As_Cell();
		int const at = Find_Member(state.Record, foot->ID);
		if (!Add_Member(state.Record, foot->ID, here.X, here.Y, risk, answer)) {
			return(false);
		}
		if (at < 0) {
			state.Feet.push_back(foot);
		}
		return(true);
	}

	void Close_Incident(HouseClass * house, HouseState & state, char const * why)
	{
		Incident & record = state.Record;
		int hill = 0;	// members out that a King of the Hill hill force took (kept apart: should stay 0)
		for (int index = 0; index < (int)record.Group.size(); index++) {
			FootClass * foot = state.Feet[index];
			if (foot != NULL && foot->IsActive && foot->House == house && record.Group[index].State != MEMBER_HOME) {
				hill += foot->IsHoldingHill ? 1 : 0;
				Recall(foot, record.Group[index]);
			}
		}
		AI_Log(house, "DEFENCE_CLOSE incident=%d why=%s frames=%d stage=%s calls=%d sent=%d lost=%d beyond=%d attackers=%d hill=%d",
			record.Number, why, record.LastHit - record.Opened, Stage_Name(record.Stage), record.Here.Calls, record.Here.Sent,
			record.Here.Lost, record.Here.Beyond, (int)record.Attackers.size(), hill);
		Close(record);
		state.Feet.clear();
	}

	// One own armed structure nearest the object hit, for the units to hold at; NULL if the house has none.
	BuildingClass * Nearest_Defence(HouseClass const * house, TechnoClass const * hit)
	{
		BuildingClass * best = NULL;
		int best_distance = 0;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * defence = Buildings[index];
			if (defence == NULL || defence->House != house || !defence->IsActive || defence->IsInLimbo || defence->Strength <= 0) {
				continue;
			}
			if (defence->Class->IsInsignificant || !AI_Building_Is_Armed(defence)) {
				continue;
			}
			int const distance = defence->Distance((AbstractClass const *)hit);
			if (best == NULL || distance < best_distance) {
				best = defence;
				best_distance = distance;
			}
		}
		return(best);
	}

	// What one pass over the units and infantry finds for a call.
	struct Survey
	{
		std::vector<Candidate> Candidates;	// the free army, nearest the object hit first (ties by ID)
		int Force = 0;						// risk of the attack the house sees near its base
		int Free = 0;						// risk of the free army
		int ArmorRisk[ARMOR_COUNT] = {};	// the seen attack's risk by armour
	};

	// One pass over the units and infantry: the attack the house can see near its base, and its free army. With fire
	// from out of sight the shooter is not known: it is not counted, and every armed unit may answer.
	void Take_Survey(Survey & survey, HouseClass const * house, Incident const & record, TechnoClass const * hit, Cell const & hit_cell,
		TechnoClass const * enemy, bool dark, Values const & values)
	{
		survey = Survey{};
		int const reach = values.Leash * CELL_LEPTON;
		Coord const center = house->Center;
		bool const hit_bridge = Techno_Bridge_For_Zone(hit, hit_cell);
		bool enemy_counted = false;
		auto consider = [&](FootClass * foot) {
			if (foot == NULL || !foot->IsActive || foot->IsInLimbo || foot->Strength <= 0 || foot->House == NULL) {
				return;
			}
			if (foot->House == house) {
				int const member = Find_Member(record, foot->ID);
				if (member >= 0 && record.Group[member].State != MEMBER_HOME) {
					return;
				}
				if (!Draftable(Facts_Of(foot)) || ::Distance(foot->Center_Coord(), center) > reach) {
					return;
				}
				Cell const foot_from = foot->Destination_Coord().As_Cell();
				bool const foot_bridge = Foot_Bridge_For_Zone(foot, foot_from, true);
				if (!Map.Is_Same_Cell_Zone(foot_from, hit_cell, foot->TClass->MZone, foot_bridge, hit_bridge, false)) {
					return;
				}
				int const risk = foot->Risk();
				if (risk <= 0) {
					return;
				}
				survey.Free += risk;
				survey.Candidates.push_back({ foot, foot->Distance((AbstractClass const *)hit), foot->ID, risk, dark || Can_Hurt(foot, enemy) });
				return;
			}
			if (house->Is_Ally(foot->House) || Is_Passive_Ignored(foot->House) || !foot->Is_Weapon_Equipped()) {
				return;
			}
			if (::Distance(foot->Center_Coord(), center) > reach || !Seen_Now(foot, house)) {
				return;
			}
			survey.Force += foot->Risk();
			survey.ArmorRisk[Rule != NULL ? Rule->ArmorTypes.Resolve_Fallback_Builtin(foot->TClass->Armor) : std::clamp<int>(foot->TClass->Armor, 0, ARMOR_COUNT - 1)] += foot->Risk();
			enemy_counted = enemy_counted || foot == enemy;
		};
		for (int index = 0; index < Units.Count(); index++) {
			consider(Units[index]);
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			consider(Infantry[index]);
		}
		if (!dark && !enemy_counted) {
			survey.Force += enemy->Risk();
			survey.ArmorRisk[Rule != NULL ? Rule->ArmorTypes.Resolve_Fallback_Builtin(enemy->TClass->Armor) : std::clamp<int>(enemy->TClass->Armor, 0, ARMOR_COUNT - 1)] += enemy->Risk();
		}
		std::sort(survey.Candidates.begin(), survey.Candidates.end(), [](Candidate const & a, Candidate const & b) {
			return(a.Distance != b.Distance ? a.Distance < b.Distance : a.Id < b.Id);
		});
	}

	// The plan of a call from a survey; able_risk: the risk of the candidates that can hurt the attacker.
	Plan Plan_Of(Incident const & record, Survey const & survey, int out, bool dark, Values const & values, int & able_risk)
	{
		able_risk = 0;
		int nearest = 0;
		for (Candidate const & candidate : survey.Candidates) {
			if (candidate.Hurts) {
				nearest = nearest == 0 ? candidate.Risk : nearest;
				able_risk += candidate.Risk;
			}
		}
		return(Decide(record, survey.Force, survey.Free, out, Dark_Want(dark, nearest), values));
	}

	// hit: the building or unit hit; anchor: what the group guards (the building, or the cell of a unit hit).
	void Call(HouseClass * house, HouseState & state, TechnoClass * hit, AbstractClass * hit_anchor, TechnoClass const * enemy, bool dark, bool lifted_now, Values const & values)
	{
		Incident & record = state.Record;
		Cell const hit_cell = hit->Center_Coord().As_Cell();

		AbstractClass * anchor = dark ? (AbstractClass *)&Map[Cell(record.DarkX, record.DarkY)] : hit_anchor;
		TechnoClass const * target = dark ? NULL : enemy;

		// Members out with nothing to fight take the new hit.
		for (int index = 0; index < (int)record.Group.size(); index++) {
			FootClass * foot = state.Feet[index];
			if (foot != NULL && foot->IsActive && record.Group[index].State == MEMBER_OUT && foot->TarCom == NULL) {
				Send(foot, anchor, target);
			}
		}

		int const out = Out_Risk(record);
		Survey survey;
		Take_Survey(survey, house, record, hit, hit_cell, enemy, dark, values);
		int able_risk = 0;
		Plan plan = Plan_Of(record, survey, out, dark, values, able_risk);

		// Teams still forming give up their members only on the first call of an incident, and only when the free
		// army falls short of what it wants; teams on their way to an attack and base-defence teams are kept (exempt).
		bool suspended = false;
		if (plan.Stage != STAGE_HOLD && Suspend_Due(record.Here.Calls, plan.Want, able_risk)) {
			TeamClass::Suspend_Teams(Rule->SuspendPriority, house, true);
			suspended = true;
			Take_Survey(survey, house, record, hit, hit_cell, enemy, dark, values);
			plan = Plan_Of(record, survey, out, dark, values, able_risk);
		}
		Count_Call(record, Frame, values);

		std::vector<Candidate> const & candidates = survey.Candidates;
		int const free = survey.Free;
		int sent = 0;
		int sent_risk = 0;
		char const * hold_why = "lost";
		if (plan.Stage != STAGE_HOLD) {
			std::vector<Candidate> able;
			std::vector<int> risks;
			for (Candidate const & candidate : candidates) {
				if (candidate.Hurts) {
					able.push_back(candidate);
					risks.push_back(candidate.Risk);
				}
			}
			int const count = Pick_Count(risks.data(), (int)risks.size(), plan.Want, plan.Room, out == 0);
			if (count > 0) {
				Begin_Answer(record, plan.Stage, Frame, values);
				for (int index = 0; index < count; index++) {
					if (!Add(state, able[index].Foot, able[index].Risk, record.Answers)) {
						break;
					}
					Send(able[index].Foot, anchor, target);
					Count_Sent(record, able[index].Risk);
					sent++;
					sent_risk += able[index].Risk;
				}
			}
			if (Hold_After_Pick(sent, plan.Lost, dark, (int)able.size())) {
				// Nobody free can answer a lost answer, or nothing free can hurt the attacker's armour: hold.
				hold_why = plan.Lost ? "lost" : (candidates.empty() ? "none_free" : "none_hurts");
				plan.Stage = STAGE_HOLD;
			}
		}

		char cap[16];
		if (record.CapLifted) {
			strcpy(cap, "lifted");
		} else {
			snprintf(cap, sizeof(cap), "%d", Cap(free + out, false, values));
		}
		AI_Log(house, "DEFENCE_CALL incident=%d stage=%s force=%d free=%d out=%d cap=%s room=%d want=%d sent=%d risk=%d lost=%d dark=%d lifted=%d suspended=%d hit=%s by=%s",
			record.Number, Stage_Name(plan.Stage), survey.Force, free, out, cap, plan.Room == INT_MAX ? -1 : plan.Room, plan.Want, sent, sent_risk, plan.Lost ? 1 : 0,
			dark ? 1 : 0, lifted_now ? 1 : 0, suspended ? 1 : 0, hit->TClass->Name(), enemy->TClass->Name());

		if (plan.Stage != STAGE_HOLD) {
			return;
		}

		// Hold at the static defences: the group and the free army guard the armed structure nearest the hit;
		// the house builds what hurts the main armour of the attack it saw (Counter_Unit; nothing if it saw none).
		record.Stage = STAGE_HOLD;
		int const armor = Counter_Armor(survey.ArmorRisk, ARMOR_COUNT);
		record.CounterArmor = armor;
		BuildingClass * defence = Nearest_Defence(house, hit);
		AbstractClass * hold = defence != NULL ? (AbstractClass *)&Map[defence->Center_Coord().As_Cell()] : NULL;
		int holders = 0;
		for (int index = 0; index < (int)record.Group.size(); index++) {
			FootClass * foot = state.Feet[index];
			if (foot == NULL || !foot->IsActive || record.Group[index].State == MEMBER_HOME) {
				continue;
			}
			if (hold != NULL) {
				Send(foot, hold, NULL);
			} else {
				Recall(foot, record.Group[index]);
			}
		}
		if (hold != NULL) {
			for (Candidate const & candidate : candidates) {
				if (!Add(state, candidate.Foot, candidate.Risk, 0)) {
					break;
				}
				Send(candidate.Foot, hold, NULL);
				holders++;
			}
		}
		AI_Log(house, "DEFENCE_HOLD incident=%d lost=%d free=%d at=%s holders=%d armor=%s why=%s hurt_line=%d",
			record.Number, record.LostRisk, free, defence != NULL ? defence->Class->Name() : "posts", holders, armor >= 0 ? Armor_Name_From_Type(static_cast<ArmorType>(armor)) : "none",
			hold_why, Rule->AIOverhaul.DefenceHurt);
	}

	// The DFNC record of the memory block.
	void Write_Record(HouseClass const * house, AIBlock::Writer & out)
	{
		HouseState const * state = State_Of(house);
		Write(state != NULL ? state->Record : Incident{}, out);
	}

	void Read_Record(HouseClass * house, AIBlock::Reader & in)
	{
		HouseState * state = State_Of(house);
		if (state == NULL) {
			return;
		}
		Read(state->Record, in);
		state->Feet.clear();
		state->RaidFeet.clear();
		// Objects that are gone stay as empty pointers, as they are in the running game (Forget); the tick ends the raid.
		for (Raid const & raid : state->Record.Raids) {
			RaidObjects objects;
			TechnoClass * harvester = AIMemory::Techno_By_ID(raid.Harvester);
			if (harvester != NULL && harvester->RTTI == RTTI_UNIT && harvester->House == house) {
				objects.Harvester = static_cast<UnitClass *>(harvester);
			}
			objects.Shooter = AIMemory::Techno_By_ID(raid.Shooter);
			for (Guard const & guard : raid.Escort) {
				TechnoClass * escort = AIMemory::Techno_By_ID(guard.Id);
				objects.Escort.push_back(Is_Foot_Kind(escort) && escort->House == house ? static_cast<FootClass *>(escort) : NULL);
			}
			state->RaidFeet.push_back(objects);
		}
		// A member whose object changed house stays with an empty pointer until the house tick drops it, as it does
		// in the running game, so the digest of a loaded game equals the unbroken one.
		for (Member const & member : state->Record.Group) {
			TechnoClass * techno = AIMemory::Techno_By_ID(member.Id);
			state->Feet.push_back(Is_Foot_Kind(techno) && techno->House == house ? static_cast<FootClass *>(techno) : NULL);
		}
	}

	void Clear_Record(HouseClass * house)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			*state = HouseState{};
		}
	}

	uint32_t Digest_Record(HouseClass const * house)
	{
		HouseState const * state = State_Of(house);
		return(state != NULL ? Digest(state->Record) : 0);
	}

	bool const Registered = AIMemory::Register({ AIBlock::Tag('D', 'F', 'N', 'C'), Write_Record, Read_Record, Clear_Record, Digest_Record });
}


namespace
{
	// A hit on the house's base, on a building or on a unit within the leash: opens or continues the incident and
	// calls when one is due. dark: the shooter was not in the house's sight before it fired.
	void Hit(HouseClass * house, HouseState & state, TechnoClass * hit, TechnoClass const * enemy, bool dark)
	{
		Values values = Values_Now();	// styles-2432: was Values const
		// styles-2432: the style's defence share and the level's answer rhythm (stage 7); 100 changes nothing.
		values.Cap = AIPersonality::Defence_Cap(house, values.Cap);
		values.Delay = AIPersonality::Call_Delay(house, values.Delay);
		Incident & record = state.Record;

		if (Expired(record, Frame, values)) {
			Close_Incident(house, state, "window");
		}

		BuildingClass * building = hit->RTTI == RTTI_BUILDING ? static_cast<BuildingClass *>(hit) : NULL;
		Cell const at = hit->Center_Coord().As_Cell();
		if (!record.Open) {
			Open(record, Frame, hit->ID);
			AI_Log(house, "DEFENCE_OPEN incident=%d at=%d,%d hit=%s by=%s dark=%d", record.Number, at.X, at.Y,
				hit->TClass->Name(), enemy->TClass->Name(), dark ? 1 : 0);
			AILearnControl::Base_Attack(house);	// learn-2431: when its base is attacked
		}
		record.LastHit = Frame;
		record.Anchor = hit->ID;
		// learn-2431: the side each new attacker came from (the call below is stage 2's own).
		if (Note_Attacker(record, enemy->ID)) {
			AILearnControl::Base_Attacker(house, enemy);
		}

		bool lifted_now = false;
		if (!record.CapLifted && building != NULL && (building->Class->IsConstructionYard || building->Class->Is_Factory())) {
			record.CapLifted = true;
			lifted_now = true;
		}

		if (dark) {
			Cell const center = house->Center.As_Cell();
			Cell const shooter = enemy->Center_Coord().As_Cell();
			int x = shooter.X;
			int y = shooter.Y;
			Clamp_To_Leash(center.X, center.Y, x, y, values.Leash);
			bool const moved = Cell_Distance(x - record.DarkX, y - record.DarkY) > 2 || record.DarkFrame < 0;
			record.DarkX = x;
			record.DarkY = y;
			record.DarkFrame = Frame;
			if (moved) {
				AI_Log(house, "DEFENCE_DARK incident=%d from=%d,%d place=%d,%d by=%s", record.Number, shooter.X, shooter.Y, x, y, enemy->TClass->Name());
				// Members out with nothing to fight go to the place the fire came from.
				AbstractClass * place = &Map[Cell(x, y)];
				for (int index = 0; index < (int)record.Group.size(); index++) {
					FootClass * foot = state.Feet[index];
					if (foot != NULL && foot->IsActive && record.Group[index].State == MEMBER_OUT && foot->TarCom == NULL) {
						Send(foot, place, NULL);
					}
				}
			}
		}

		// styles-2432 begin: the level's slow reaction (stage 7): an incident's first answer waits; a later hit calls it.
		if (AIStyles::First_Call_Waits(record.Opened, Frame, AIPersonality::First_Call(house), record.Here.Calls)) {
			if (AI_Log_Changed(house, 13, record.Number)) {
				AIPersonality::Note(house, AIPersonality::NOTE_FIRST_CALL_WAIT);
				AI_Log(house, "STYLEREACT incident=%d wait=%d until=%d", record.Number, AIPersonality::First_Call(house),
					record.Opened + AIPersonality::First_Call(house));
			}
			return;
		}
		// styles-2432 end
		if (Call_Due(record, Frame, values, lifted_now)) {
			// A building is guarded where it stands; a unit moves, so its cell is.
			AbstractClass * anchor = building != NULL ? (AbstractClass *)building : (AbstractClass *)&Map[at];
			Call(house, state, hit, anchor, enemy, dark, lifted_now, values);
		}
	}
}


bool AIDefend::Base_Attacked(BuildingClass * building, TechnoClass const * enemy)
{
	HouseClass * house = building->House;
	HouseState * state = State_Of(house);
	if (state == NULL || enemy == NULL || !Registered) {
		return(false);
	}
	if (Is_Passive_Ignored(enemy->House)) {
		return(true);
	}
	// Read before this hit marks the shooter (TechnoClass::Take_Damage runs after BuildingClass's call here).
	Hit(house, *state, building, enemy, !Seen_Before_Hit(enemy, house));
	return(true);
}


bool AIDefend::Unit_Attacked(FootClass * victim, TechnoClass const * enemy)
{
	HouseClass * house = victim->House;
	HouseState * state = State_Of(house);
	if (state == NULL || enemy == NULL || !Registered) {
		return(false);
	}
	if (Is_Passive_Ignored(enemy->House)) {
		return(true);
	}
	Values const values = Values_Now();
	bool const ground = enemy->RTTI == RTTI_UNIT || enemy->RTTI == RTTI_INFANTRY;
	int const cells = ::Distance(victim->Center_Coord(), house->Center) / CELL_LEPTON;
	bool const within = ::Distance(victim->Center_Coord(), house->Center) <= values.Leash * CELL_LEPTON;
	bool const open = state->Record.Open && !Expired(state->Record, Frame, values);
	switch (Unit_Hit_Answer(ground, within, open)) {
		case UNIT_HIT_INCIDENT:
			// The mark of this hit is already set (TechnoClass::Take_Damage): the reading taken before it is used.
			Hit(house, *state, victim, enemy, !Seen_Before_Hit(enemy, house));
			return(true);
		case UNIT_HIT_NONE:
			AI_Log(house, "DEFENCE_AWAY incident=%d unit=%s id=%d cells=%d by=%s", state->Record.Number, victim->TClass->Name(), victim->ID,
				cells, enemy->TClass->Name());
			return(true);
		default:
			return(false);
	}
}


bool AIDefend::Shooter_Seen(TechnoClass const * shooter, HouseClass const * house)
{
	return(shooter != NULL && house != NULL && Seen_Before_Hit(shooter, house));
}


void AIDefend::Note_Shot(TechnoClass const * source, HouseClass const * victim)
{
	if (source == NULL || victim == NULL || !AIFix::New_Defence(victim)) {
		return;
	}
	ShotSeen & entry = RecentShots[RecentShotHead];
	entry.Frame = (int)Frame;
	entry.Shooter = source->ID;
	entry.Slot = (int)victim->HeapID;
	entry.Seen = Seen_Now(source, victim);
	RecentShotHead = (RecentShotHead + 1) % RECENT_SHOT_SLOTS;
}


void AIDefend::House_AI(HouseClass * house)
{
	if ((Frame + (int)house->HeapID) % TICK_FRAMES != 0) {
		return;
	}
	HouseState * state = State_Of(house);
	if (state == NULL || !AIFix::New_Defence(house)) {
		return;
	}
	Values const values = Values_Now();
	Incident & record = state->Record;

	// The attack lock: also for a save whose count reached the minimum before the record existed.
	if (!record.LockOff) {
		Defence_Team_Made(house);
	}

	// Raids on harvesters, in the order opened.
	for (int index = 0; index < (int)record.Raids.size(); ) {
		Raid & raid = record.Raids[index];
		RaidObjects & objects = state->RaidFeet[index];
		UnitClass * harvester = objects.Harvester;
		if (harvester == NULL || !harvester->IsActive || harvester->House != house || harvester->Strength <= 0) {
			Close_Raid(house, *state, index, "lost");
			continue;
		}
		if (raid.State == RAID_FLEE) {
			TechnoClass const * shooter = objects.Shooter;
			ShooterFacts facts;
			facts.Gone = shooter == NULL || !shooter->IsActive || shooter->Strength <= 0 || house->Is_Ally(shooter);
			if (!facts.Gone) {
				Cell const at = shooter->Center_Coord().As_Cell();
				facts.Cells = Cell_Distance(at.X - raid.ShotX, at.Y - raid.ShotY);
				facts.SeenFrame = AIVision::Governs(house) ? AIVision::Mark_Frame(shooter, (int)house->HeapID) : Frame;
			}
			if (Raid_Calm(raid, Frame, facts, values)) {
				raid.State = RAID_BACK;
				record.Harv.Backs++;
				MissionType const mission = harvester->Get_Mission();
				if (mission != MISSION_HARVEST && mission != MISSION_ENTER && mission != MISSION_UNLOAD) {
					harvester->Assign_Destination(NULL);
					harvester->Assign_Mission(MISSION_HARVEST);
				}
				AI_Log(house, "HARV_BACK harv=%d why=%s held=%d quiet=%d", raid.Harvester,
					facts.Gone ? "gone" : (facts.Cells > values.Clear ? "left" : "unseen"), Frame - raid.Opened, Frame - raid.LastHit);
			}
		} else if (Raid_Over(raid, Frame, values)) {
			Close_Raid(house, *state, index, "quiet");
			continue;
		}
		index++;
	}

	if (!record.Open && record.Group.empty()) {
		return;
	}
	int const reach = values.Leash * CELL_LEPTON;

	for (int index = 0; index < (int)record.Group.size(); ) {
		FootClass * foot = state->Feet[index];
		Member & member = record.Group[index];
		if (foot == NULL || foot->House != house) {
			Drop_Member(*state, index);
			continue;
		}
		if (foot->Strength <= 0) {
			int const cells = ::Distance(foot->PositionCoord, house->Center) / CELL_LEPTON;
			AI_Log(house, "DEFENCE_LOSS incident=%d unit=%s id=%d cells=%d beyond=%d", record.Number, foot->TClass->Name(), foot->ID,
				cells, cells > values.Leash ? 1 : 0);
			Member_Lost(record, index, ::Distance(foot->PositionCoord, house->Center) > reach);
			state->Feet.erase(state->Feet.begin() + index);
			continue;
		}
		if (!foot->IsActive) {
			Drop_Member(*state, index);
			continue;
		}
		if (member.State != MEMBER_HOME && !foot->IsInLimbo) {
			bool const beyond = ::Distance(foot->Center_Coord(), house->Center) > reach;
			if (beyond && (member.State == MEMBER_OUT || foot->TarCom != NULL)) {
				if (member.State == MEMBER_OUT) {
					AI_Log(house, "DEFENCE_LEASH incident=%d unit=%s id=%d cells=%d", record.Number, foot->TClass->Name(), foot->ID,
						::Distance(foot->Center_Coord(), house->Center) / CELL_LEPTON);
				}
				Recall(foot, member);
				member.State = MEMBER_RETURNING;
			} else if (member.State == MEMBER_RETURNING) {
				Cell const here = foot->PositionCoord.As_Cell();
				if (Cell_Distance(here.X - member.PostX, here.Y - member.PostY) <= 1) {
					member.State = MEMBER_HOME;
				}
			}
		}
		index++;
	}

	if (Expired(record, Frame, values)) {
		Close_Incident(house, *state, "window");
	}
}


int AIDefend::Counter_Unit(HouseClass * house)
{
	HouseState const * state = State_Of(house);
	if (state == NULL || !state->Record.Open || state->Record.Stage != STAGE_HOLD || state->Record.CounterArmor < 0 ||
			state->Record.CounterArmor >= ARMOR_COUNT || !AIFix::New_Defence(house)) {
		return(-1);
	}
	int const armor = state->Record.CounterArmor;
	int const money = house->Available_Money();
	int best = -1;
	int best_score = 0;
	for (int index = 0; index < UnitTypes.Count(); index++) {
		UnitTypeClass const * type = UnitTypes[index];
		if (type == NULL || type->IsToHarvest || type->IsToVeinHarvest || type->DeploysInto != NULL || !house->AI_Can_Produce(type) || type->Cost_Of(house) > money) {
			continue;
		}
		WeaponTypeClass const * weapon = type->Get_Weapon(0)->Weapon;
		if (weapon == NULL || weapon->WarheadPtr == NULL || weapon->Bullet == NULL || !weapon->Bullet->IsAntiGround) {
			continue;
		}
		int const score = Counter_Score(Verses_Percent(weapon->WarheadPtr, armor), weapon->Attack);
		if (score > best_score) {
			best = index;
			best_score = score;
		}
	}
	if (best >= 0) {
		AI_Log(house, "DEFENCE_COUNTER incident=%d type=%s armor=%s score=%d", state->Record.Number, UnitTypes[best]->Name(),
			Armor_Name_From_Type(static_cast<ArmorType>(armor)), best_score);
	}
	return(best);
}


void AIDefend::Forget(TechnoClass const * object)
{
	// Called from TechnoClass's destructor: no virtual call may be made on the object here (RTTI, PositionCoord).
	if (object == NULL) {
		return;
	}
	for (int slot = 0; slot < AIVision::HOUSE_SLOTS; slot++) {
		HouseState & state = States[slot];
		for (int index = 0; index < (int)state.Feet.size(); index++) {
			if (state.Feet[index] != object) {
				continue;
			}
			HouseClass const * house = slot < Houses.Count() ? Houses[slot] : NULL;
			if (object->Strength <= 0 && house != NULL) {
				int const reach = Rule->AIOverhaul.DefenceLeash * CELL_LEPTON;
				bool const beyond = ::Distance(object->Position, house->Center) > reach;
				AI_Log(house, "DEFENCE_LOSS incident=%d unit=%s id=%d cells=%d beyond=%d", state.Record.Number,
					"deleted", object->ID, ::Distance(object->Position, house->Center) / CELL_LEPTON,
					beyond ? 1 : 0);
				Member_Lost(state.Record, index, beyond);
				state.Feet.erase(state.Feet.begin() + index);
			} else {
				Drop_Member(state, index);
			}
			break;
		}
		for (int index = 0; index < (int)state.RaidFeet.size(); index++) {
			RaidObjects & objects = state.RaidFeet[index];
			if (objects.Harvester == object) {
				objects.Harvester = NULL;
			}
			if (objects.Shooter == object) {
				objects.Shooter = NULL;
			}
			for (int at = 0; at < (int)objects.Escort.size(); at++) {
				if (objects.Escort[at] == object) {
					objects.Escort[at] = NULL;
				}
			}
		}
	}
}


void AIDefend::Reset(void)
{
	for (HouseState & state : States) {
		state = HouseState{};
	}
	VersesPercent.clear();	// the rules of the next scenario may differ
	for (ShotSeen & entry : RecentShots) {
		entry = ShotSeen{};
	}
	RecentShotHead = 0;
}


void AIDefend::Log_Summary(HouseClass const * house)
{
	HouseState const * state = State_Of(house);
	if (state == NULL || house->Is_Human_Player() || (!AIFix::New_Defence(house) && state->Record.Total.Incidents == 0)) {
		return;
	}
	Counts const & total = state->Record.Total;
	HarvCounts const & harv = state->Record.Harv;
	AI_Log(house, "DEFENCE_SUMMARY incidents=%d calls=%d sent=%d lost=%d lost_beyond_leash=%d raids=%d flights=%d escorts=%d backs=%d lock_off=%d",
		total.Incidents, total.Calls, total.Sent, total.Lost, total.Beyond, harv.Raids, harv.Flights, harv.Escorts, harv.Backs,
		state->Record.LockOffFrame);
}


bool AIDefend::Harvester_Answers(TechnoClass const * victim)
{
	if (victim == NULL || victim->RTTI != RTTI_UNIT) {
		return(false);
	}
	UnitClass const * unit = static_cast<UnitClass const *>(victim);
	return(Is_Harvester_Type(unit) && unit->Team == NULL && !unit->IsTethered && AIFix::New_Defence(unit->House) &&
		State_Of(unit->House) != NULL && Registered);
}


bool AIDefend::Harvester_Hit(UnitClass * harvester, TechnoClass * source, bool flee)
{
	HouseClass * house = harvester->House;
	HouseState * state = State_Of(house);
	if (state == NULL || source == NULL || !Registered || !Is_Harvester_Type(harvester)) {
		return(false);
	}
	if (Is_Passive_Ignored(source->House)) {
		return(true);
	}
	Values const values = Values_Now();
	Incident & record = state->Record;
	Cell const here = harvester->Center_Coord().As_Cell();
	Cell const shot = source->Center_Coord().As_Cell();
	int index = Find_Raid(record, harvester->ID);
	if (index < 0) {
		index = Open_Raid(record, harvester->ID, source->ID, here.X, here.Y, shot.X, shot.Y, Frame);
		if (index < 0) {
			return(false);
		}
		RaidObjects objects;
		objects.Harvester = harvester;
		objects.Shooter = source;
		state->RaidFeet.push_back(objects);
		AI_Log(house, "HARV_RAID harv=%d at=%d,%d by=%s id=%d raids=%d", harvester->ID, here.X, here.Y, source->TClass->Name(),
			source->ID, (int)record.Raids.size());
	} else {
		Raid & raid = record.Raids[index];
		if (raid.State == RAID_BACK) {
			raid.State = RAID_FLEE;
			AI_Log(house, "HARV_AGAIN harv=%d at=%d,%d by=%s id=%d", harvester->ID, here.X, here.Y, source->TClass->Name(), source->ID);
		}
		raid.Shooter = source->ID;
		state->RaidFeet[index].Shooter = source;
		raid.PlaceX = here.X;
		raid.PlaceY = here.Y;
		raid.ShotX = shot.X;
		raid.ShotY = shot.Y;
		raid.LastHit = Frame;
	}
	if (flee) {
		Flee(house, record, record.Raids[index], harvester);
	}
	// An escort for anything on the ground (a deployed artillery piece is a building); aircraft keep the air answer.
	int const want = Escort_Want(record.Raids[index], source->RTTI != RTTI_AIRCRAFT, values);
	if (want > 0) {
		Call_Escort(house, *state, index, source, want, Seen_Before_Hit(source, house));
	}
	return(true);
}


bool AIDefend::Harvester_Held(UnitClass * harvester)
{
	HouseState * state = State_Of(harvester->House);
	if (state == NULL || state->Record.Raids.empty()) {
		return(false);
	}
	for (int index = 0; index < (int)state->RaidFeet.size(); index++) {
		if (state->RaidFeet[index].Harvester != harvester) {
			continue;
		}
		Raid & raid = state->Record.Raids[index];
		if (raid.State != RAID_FLEE || harvester->IsTethered || harvester->In_Radio_Contact() || !AIFix::New_Defence(harvester->House)) {
			return(false);
		}
		Cell const here = harvester->Center_Coord().As_Cell();
		if (raid.HomeX < 0 || Cell_Distance(here.X - raid.HomeX, here.Y - raid.HomeY) > 2) {
			Flee(harvester->House, state->Record, raid, harvester);
		} else if (harvester->NavCom != NULL) {
			harvester->Assign_Destination(NULL);
		}
		return(true);
	}
	return(false);
}


void AIDefend::Defence_Team_Made(HouseClass * house)
{
	HouseState * state = State_Of(house);
	if (state == NULL || state->Record.LockOff || !Registered || !AIFix::New_Defence(house)) {
		return;
	}
	int const minimum = Rule->MinimumAIDefensiveTeams[house->Difficulty];
	if (Note_Defence_Teams(state->Record, house->BaseDefenseTeamCount, minimum, Frame)) {
		AI_Log(house, "DEFENCE_LOCK_OFF teams=%d min=%d", house->BaseDefenseTeamCount, minimum);
	}
}


bool AIDefend::Attacks_Locked(HouseClass const * house)
{
	HouseState const * state = State_Of(house);
	// The first-wave deadline of stage 3 outranks the lock (aiattackctl.h).
	bool const lock_off = (state != NULL && state->Record.LockOff && AIFix::New_Defence(house)) || AIAttackControl::Lock_Off(house);
	return(BaseDefence::Attacks_Locked(Rule->UseMinDefenseRule, house->BaseDefenseTeamCount,
		Rule->MinimumAIDefensiveTeams[house->Difficulty], lock_off, lock_off));
}


bool AIDefend::Incident_Open(HouseClass const * house)
{
	HouseState const * state = State_Of(house);
	return(state != NULL && state->Record.Open && !Expired(state->Record, Frame, Values_Now()));
}


bool AIDefend::Is_Defending(FootClass const * foot)
{
	HouseState const * state = State_Of(foot->House);
	if (state == NULL || (state->Record.Group.empty() && state->Record.Raids.empty())) {
		return(false);
	}
	for (int index = 0; index < (int)state->Feet.size(); index++) {
		if (state->Feet[index] == foot) {
			return(state->Record.Group[index].State != MEMBER_HOME);
		}
	}
	return(Is_Escort(*state, foot));
}
