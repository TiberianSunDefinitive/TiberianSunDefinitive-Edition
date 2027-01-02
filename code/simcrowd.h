/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "_rect.h"
#include "coord.h"
#include "keepstate.h"
#include "simcrowdmath.h"

class BuildingClass;
class SaveStreamClass;
class Surface;
class TechnoClass;
class WarheadTypeClass;

/// <summary>
/// Tier 2 synced interactive urban civilian layer.
/// Runs deterministically in the game simulation (zero pathing/occupation gridlock,
/// private RNG stream, save/load & CRC integrated) so players can kill, burn, zap,
/// melt (with Visceroid chance), force-fire, or crush urban pedestrians with synced
/// casualties, collateral tracking, and an emergency incident feed for Wave A.
/// </summary>
namespace SimCrowd {

	/// Presentation-only spatial audio cues emitted to Ambience (never affects simulation).
	enum class EventKind : uint8_t {
		CrowdPanic = 0,
		CrosswalkChime = 1
	};

	/// Simulation lifecycle (called from scenario.cpp, logic.cpp, saveload.cpp, queue.cpp).
	void Reset(void);
	void Init(void);
	void Tick(void);
	void Serialize(SaveStreamClass & stream);
	void Post_Load(void);					// Once every object is back: the walking grid and the shelters' zones.
	std::function<void()> Keep(void);		// Everything as it is now (keepstate.h).
	unsigned CRC(void);

	/// Synced interactivity hooks (called from combat.cpp, techno.cpp, wave.cpp, building.cpp).
	void On_Explosion(Coord const & coord, int strength, TechnoClass * source, WarheadTypeClass const * warhead);
	void On_Beam_Damage(Coord const & start, Coord const & end, int strength, TechnoClass * source, WarheadTypeClass const * warhead, int radius_leptons);
	void On_Sonic_Cell(Coord const & coord, int strength, TechnoClass * source, WarheadTypeClass const * warhead);
	void On_Building_Destroyed(BuildingClass const * building, TechnoClass * source);
	void On_Building_Garrisoned(BuildingClass const * building, TechnoClass * occupier);
	void On_Civilian_Attacked(Coord const & where, TechnoClass * attacker, bool fatal);

	/// Presentation-only spatial audio sink (wired from ambience.cpp).
	void Set_Event_Sink(void (*sink)(EventKind, Coord const &));

	/// Synced emergency responder & vehicle interactions (called by Wave A/B/C RoadTraffic).
	int Extinguish_Near(Coord const & where, int radius_leptons);
	int Stabilize_Near(Coord const & where, int radius_leptons, int heal_hp);
	int Evacuate_Wounded_Near(Coord const & where, int radius_leptons, int max_patients);
	int Herd_Away_From(Coord const & danger, Coord const & cordon, int radius_leptons);
	int Deploy_Responder_Crew(int32_t vehicle_id, SimCrowdMath::SimRole role, Coord const & vehicle_pos, Coord const & scene_pos, int count);
	void Recall_Responder_Crew(int32_t vehicle_id, Coord const & vehicle_pos, bool vehicle_destroyed);
	int Spawn_Commuters_At(Coord const & curb, int count);
	bool Spawn_Fleeing_Driver(Coord const & car_pos, Coord const & threat_pos, char const * vehicle_ini_name = nullptr);

	/// Read-only simulation queries (safe for UI, Wave A/B/C emergency services, and Tier 1 density coordination).
	bool Is_Active(void);
	int Live_Count(void);
	int Active_Crew_Count(void);
	bool Is_Anybody_In_Cell(Cell const & cell);
	int Live_Count_In_View(void);
	int Total_Casualties(void);
	int Recent_Incidents_Within(uint32_t window_frames);
	SimCrowdMath::HouseCollateral House_Stats(int house_index);
	int Recent_Incident_Count(void);
	SimCrowdMath::SimIncident const * Recent_Incident(int index);
	bool Recent_Incident_Attacker(int index, int & out_rtti, int32_t & out_id);
	bool Is_Incident_Escalation_Consumed(int index);
	void Consume_Incident_Escalation(int index);
	void Consume_Latest_Incident_Escalation(int house_idx);
	void Answer_Deaths_Near(Coord const & scene, int radius_leptons);
	int Gather_Live_Ground_Coords(int32_t * out_xy_leptons, int max_count);

	/// Read-only presentation handoff of transit arrivals already consumed in lockstep by SimCrowd::Tick
	/// (never read by simulation, never saved or CRC'd; prevents render-side UrbanDirector::CRC desync).
	bool Pop_Visual_Transit_Arrival(int & out_cell_x, int & out_cell_y, int & out_passengers, uint8_t & out_kind);

	/// Presentation passes (called from tactical.cpp and shaderfx.cpp, strictly render-only).
	void Draw_Sprites(Rect const & cliprect);
	/// Asks for the 3D models of the people that this map's crowd is made of. For the end of a map's loading.
	void Preload_Models(void);
	void Render_Accessories(void);
	void Draw_Hover_Hint(Surface & composite);

} // namespace SimCrowd
