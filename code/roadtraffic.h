/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"
#include "keepstate.h"
#include "roadtrafficmath.h"
#include "tokyovehlight.h"

#include <cstdint>

class SaveStreamClass;
class Surface;
class TechnoClass;

/// <summary>
/// Wave A/B deterministic urban road traffic and emergency responder director.
///
/// Spawns bounded, real Neutral-owned UnitClass vehicles (automatically utilizing the
/// 16-vehicle Tokyo Blue-Zone fleet on Tokyo maps, or stock civilian vehicles otherwise)
/// along discovered urban roads and civic stations (Koban police boxes, Fire stations,
/// Hospitals, parking decks, and edge road portals). Civilian vehicles obey traffic signals,
/// divert around active police cordons, yield to military units, flee blasts, evacuate
/// before/during ion storms, and release cleanly if commandeered by a player. Emergency
/// responders (Police, Firefighters, Ambulances, and optional Tokyo Tiberium Sweepers)
/// react to SimCrowd incidents and burning civilian buildings with lights, spatial audio
/// events, fire suppression, medical triage/hospital evacuation, crowd cordoning, and
/// citywide civic alert state progression.
/// </summary>
namespace RoadTraffic {

	/// Presentation-only spatial audio cues emitted to Ambience (never affects simulation).
	enum class EventKind : uint8_t {
		PoliceSiren = 0,
		FireSiren = 1,
		AmbulanceSiren = 2,
		Horn = 3,
		WaterSpray = 4,
		TriageChime = 5,
		CivicLockdown = 6
	};

	/// Simulation lifecycle (called from scenario.cpp, logic.cpp, saveload.cpp, queue.cpp).
	void Reset(void);
	void Init(void);
	void Tick(void);
	void Serialize(SaveStreamClass & stream);
	void Post_Load(void);					// Once every object is back: the grid of the roads.
	std::function<void()> Keep(void);		// Everything as it is now (keepstate.h).
	unsigned CRC(void);

	/// Synced combat, incident, and placement hooks (called from combat.cpp, simcrowd.cpp, unit.cpp, building/builtype).
	void On_Explosion(Coord const & coord, int strength);
	void Report_Incident(SimCrowdMath::IncidentKind kind, Coord const & where, int instigator_house, TechnoClass * attacker = nullptr);
	void Flush_For_Placement(Cell const & anchor, int width, int height);

	/// Presentation-only audio event sink (wired from ambience.cpp).
	void Set_Event_Sink(void (*sink)(EventKind, Coord const &));

	/// Read-only queries.
	bool Is_Active(void);
	int Ambient_Count(void);
	int Responder_Count(void);
	bool Has_Active_Responders(void);
	bool Has_Active_Lighting(void);
	bool Is_Managed_Unit(int unit_id);
	bool Is_Managed_Ambient_Unit(int unit_id);
	bool Is_Moving_Ambient(int unit_id);
	bool Is_Managed_Infantry(int infantry_id);
	bool Allow_Turnaround(int unit_id);
	bool Is_Drivable_Road_Cell(Cell const & cell);
	bool Is_Drivable_Road_Cell(Cell const & cell, bool on_bridge);
	char const * Hover_Name(int object_id, bool infantry);
	RoadTrafficMath::CivicAlertLevel Civic_Alert_Level(void);
	uint32_t Patients_Delivered(void);
	uint32_t Riot_Dispatches(void);
	int Riot_Active_Count(void);
	uint32_t Stations_Destroyed(void);
	bool Last_Riot_Coord(Coord & out);
	bool Last_Station_Loss_Coord(Coord & out);
	bool Last_Evacuation_Coord(Coord & out);

	/// Render-only responder lighting, additive status lights (brake/hazard), on-scene visual effects, and tactical hover labels.
	bool Evaluate_Responder_Light(
		int unit_id,
		double game_s,
		uint32_t unit_hash,
		float night_level,
		float emp_mul,
		bool calm,
		TokyoVehLight::Result & out);
	bool Evaluate_Status_Light(
		int unit_id,
		double game_s,
		uint32_t unit_hash,
		float night_level,
		float emp_mul,
		bool calm,
		bool has_specialty_lights,
		TokyoVehLight::Result & out);
	void Render_FX(void);
	void Draw_Hover_Hint(Surface & composite);

} // namespace RoadTraffic
