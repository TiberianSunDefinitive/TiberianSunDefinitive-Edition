#pragma once

#include "gamemode.h"

// Simulation changes of the Definitive rules that have no tuning value, so they follow the active
// ruleset instead of a rules key. Off, each keeps the original game. The active ruleset is saved
// and shared by every player, so the simulation may test it. Computer-player switches live in aifix.h.
namespace RuleGate
{
	// Target scans treat an object as hidden by its visual character, so a building fading in or out
	// of stealth counts; the original hides only a fully cloaked object on a cell the house does not sense.
	inline bool Stealth_By_Visual_Character(void) { return(Rulesets::Is_Definitive()); }

	// A skirmish reveals every moving enemy to the player; the original reveals one only on a cell the
	// player sees. A network match keeps the reveal in every ruleset: the original test reads the local
	// player's view there and could desync.
	inline bool Skirmish_Reveals_On_Move(void) { return(Rulesets::Is_Definitive()); }

	// A structure factory queues up to five structures; the original takes one structure at a time
	// and a new order abandons the one in production (b55-leaks-world).
	inline bool Structure_Queue(void) { return(Rulesets::Is_Definitive()); }

	// Defences have their own structure factory, so a player builds a defence and another structure
	// at once; the original builds every structure in one factory.
	inline bool Separate_Defense_Factory(void) { return(Rulesets::Is_Definitive()); }

	// A cloaked unit outside every field of its own house uncloaks at once, and a field reaching a
	// foreign unit uncloaks it; the original leaves both to Cloaking_AI.
	inline bool Field_Uncloaks_Occupants(void) { return(Rulesets::Is_Definitive()); }

	// The player's Prone order holds infantry down (proneorder.h); the original has no such order and
	// refuses its event.
	inline bool Prone_Order(void) { return(Rulesets::Is_Definitive()); }

	// A kill with no living killer (a super weapon's blast or gas cloud, a firestorm wall, a shot
	// whose firer died in its flight) counts in the stock kill tallies and score for the house that
	// fired it; the original counts it for nobody. Mode scoring credits it on every ruleset
	// (GameModes::Scores_Kills).
	inline bool Credit_Kills_Without_Killer(void) { return(Rulesets::Is_Definitive()); }

	// A unit queue left idle after its factory is lost restarts once the queue is pruned; the original
	// leaves it idle until the player clears it.
	inline bool Restart_Pruned_Queue(void) { return(Rulesets::Is_Definitive()); }

	// A player's vehicle from a unit factory without a drive-out track (the Abandoned War Factory)
	// moves on to the rally point or clear of the exit ring; the original stops it on its exit cell.
	inline bool Generic_Exit_Moves_On(void) { return(Rulesets::Is_Definitive()); }

	// Marking a factory primary clears only factories of the same kind (tech structure or not), so the
	// Abandoned War Factory and a war factory each keep their own primary mark.
	inline bool Primary_Per_Roster(void) { return(Rulesets::Is_Definitive()); }

	// A dropship (LegalTarget=no, so no automatic scan picks it) that no team commands is still
	// picked by an anti-aircraft-only defence while it is in the air; the original's SAM sites
	// ignore it too. A team's dropship, a scripted reinforcement, stays untargetable.
	inline bool SAM_Tracks_Dropships(void) { return(Rulesets::Is_Definitive()); }

	// A support power's dropship is a legal target for every scan and for hand orders, despite its
	// type's LegalTarget=no; the Drop-mode, Horde and campaign dropships keep the rule above.
	inline bool Support_Dropship_Targetable(void) { return(Rulesets::Is_Definitive()); }

	// Support power craft, and an aircraft whose factory has no free pad, enter from the map edge on
	// the owner's start side; the original took the edge nearest the target, or a fixed edge.
	inline bool Start_Side_Arrivals(void) { return(Rulesets::Is_Definitive()); }

	// One helipad, one aircraft (padlimit.h): a house owns at most as many aircraft that dock at a
	// helipad as it has helipads, those in production and queued included; the original builds any
	// number and lands the extra ones on the ground.
	inline bool Pad_Aircraft_Limit(void) { return(Rulesets::Is_Definitive()); }

	// A player's armed vehicle that deploys (Artillery, Tick Tank) keeps a deploy order given on the
	// move when it halts at the cell centre; the original's idle call at the end of the track replaced
	// the deploy with Guard, which only an unarmed deployer such as the MCV was spared.
	inline bool Deploy_Survives_Halt(void) { return(Rulesets::Is_Definitive()); }

	// A train's cars are sent along the locomotive's whole route, a car stays coupled when it cloaks
	// or is otherwise only hidden, and the locomotive does not wreck its own cars when it runs into
	// them; the original steered every car by the route's last step, uncoupled a car on any detach
	// and destroyed whatever stood in the locomotive's next cell.
	inline bool Train_Cars_Follow_Route(void) { return(Rulesets::Is_Definitive()); }

	// A human player's harvester whose house has no room for its load keeps it and waits a few cells clear
	// of every refinery lane, then docks in line order once there is room; the original unloads and the
	// excess is lost.
	inline bool Harvester_Waits_For_Storage(void) { return(Rulesets::Is_Definitive()); }

	// Vehicles sent to a busy service depot wait in a line of their own cells beside it and take the pad in
	// turn; the original crowds them round the nearest free cell.
	inline bool Depot_Waiting_Line(void) { return(Rulesets::Is_Definitive()); }

	// A player's aircraft idle on the ground short of ammunition within ten cells of a friendly
	// structure flies to its own free helipad by itself; the original waits for an order.
	inline bool Idle_Aircraft_Seeks_Pad(void) { return(Rulesets::Is_Definitive()); }

	// A human player's WALL_PLAN event queues walls along a run, a box outline or the base perimeter,
	// laid one section every three frames (fence posts at the stock purchase pace), and holds,
	// resumes or cancels them by type (buildplan.h); the original has no such event and refuses it.
	inline bool Smart_Walls(void) { return(Rulesets::Is_Definitive()); }

	// A new overlay wall section is drawn rising out of the ground with dust and a grind, and the
	// stock placement slam gives way to one slam when the rising stops (wallrise.h, drawing only);
	// the original pops the wall in with a slam.
	inline bool Walls_Rise(void) { return(Rulesets::Is_Definitive()); }

	// No wall, gate or fence post counts as base for the proximity check, and an owned wall cell
	// does not let the next wall be placed (wallreach.h); the original lets walls creep outward.
	inline bool Walls_Not_Base(void) { return(Rulesets::Is_Definitive()); }

	// A human player's structure placed over the house's own or allied mobile units orders them off
	// and is placed once the cells clear (buildplan.h); the original refuses the placement.
	inline bool Place_Over_Units(void) { return(Rulesets::Is_Definitive()); }

	// A human player's pavement (PaveLevels=yes) levels its ground before it is laid, and a drag
	// paints a rectangle at once through PAVE_PLAN (paveplan.h); the original paves flat cells only.
	inline bool Pavement_Levels(void) { return(Rulesets::Is_Definitive()); }

	// A human player's ordinary structure placed on sloped ground levels its foundation first
	// (buildlevelplan.h) for a percentage surcharge on its cost (Rule->BuildingLevelCostPercent);
	// the original refuses structures on sloped cells. Rule->BuildingLevels switches it off.
	inline bool Building_Levels(void) { return(Rulesets::Is_Definitive()); }

	// Overlay walls (concrete, sandbags, fences) may stand on a straight ramp; the original refuses
	// every structure on a sloped cell.
	inline bool Walls_On_Slopes(void) { return(Rulesets::Is_Definitive()); }

	// A rival's spy in an Upgrade Center hijacks its Ion Cannon unannounced: the owner's next Ion
	// Cannon strikes that Upgrade Center (BuildingClass::IsIonHijacked). The original has no hijack.
	inline bool Spy_Ion_Hijack(void) { return(Rulesets::Is_Definitive()); }

	// A human house's finished vehicle, infantry or aircraft that finds no exit is held in its factory
	// and cancelled with a refund after Rule->HeldUnitTimeout seconds (0 waits for ever); the original
	// refunds it at once.
	inline bool Held_Unit_Timeout(void) { return(Rulesets::Is_Definitive()); }

	// Enable Trigger leaves a trigger that is already enabled alone, so a running Elapsed Time or Random
	// Delay countdown keeps running; the original restarts it. Rule->EnableTriggerKeepsTimer switches it off.
	inline bool Enable_Trigger_Keeps_Timer(void) { return(Rulesets::Is_Definitive()); }

	// A person's repair waits for money instead of stopping. Rule->PauseRepairs switches it off.
	inline bool Pause_Repairs(void) { return(Rulesets::Is_Definitive()); }

	// A structure with a charging weapon (Charges=yes) keeps charging and firing while its house is short
	// of power; the original needs full power for it. A Powered=yes structure that draws power is still
	// out of service in a shortage by the operational test. Rule->ChargeThroughLowPower switches it off.
	inline bool Charge_Through_Low_Power(void) { return(Rulesets::Is_Definitive()); }

	// A human house that loses the last structure an item needs loses the item: its cameo leaves the
	// sidebar, a new order is refused and its factories drop it with a refund. The original keeps
	// offering it and finishes it. Computer houses keep building without prerequisites in both.
	// Rule->PrerequisitesRevoke switches it off.
	inline bool Prerequisites_Revoke(void) { return(Rulesets::Is_Definitive()); }

	// A vehicle on tracks or wheels whose route begins behind it turns on the spot only as a last resort: a short
	// way back it backs up, and where it is boxed in it backs out, swings its tail into a free cell beside its way
	// and drives off forwards (backout.h). The original turns every one of them where it stands.
	// Rule->VehiclesBackOut switches it off.
	inline bool Vehicles_Back_Out(void) { return(Rulesets::Is_Definitive()); }

	// A vehicle or mech behind a friend that goes the same way takes on its speed and stays a cell behind it (keepdistance.h);
	// the original runs up to it at full speed and stops in every cell.
	// Rule->VehiclesKeepDistance switches it off.
	inline bool Vehicles_Keep_Distance(void) { return(Rulesets::Is_Definitive()); }

	// The owner may switch a structure that supplies power (TogglePower=yes) offline and on again;
	// the original refuses one that neither drains power nor is Powered=yes.
	// Rule->PowerPlantToggle switches it off.
	inline bool Power_Plant_Toggle(void) { return(Rulesets::Is_Definitive()); }

	// Stop (the IDLE event) puts every ground unit and soldier except a harvester on guard where it
	// stands; the original only does so for a harvester that was harvesting, and a stopped unit keeps its
	// order. Rule->StopGuardsInPlace switches it off.
	inline bool Stop_Guards_In_Place(void) { return(Rulesets::Is_Definitive()); }

	// A human player's armed ground unit answers fire whenever it is free to (Stance::Free_To_Answer): also on
	// a finished move, holding a spot, or busy with a target it cannot reach, and on guard or aggressive it
	// goes after a shooter at any distance. The original answers only on guard, area guard or patrol with no
	// target, and only a shooter within sight.
	inline bool Player_Answers_Fire(void) { return(Rulesets::Is_Definitive()); }

	// A crate drawn into a map's overlay layer stays in skirmish and network games; the original removes
	// it outside campaigns. Rule->MapCratesKept switches it off. The lobby Crates option governs random crates only.
	inline bool Map_Crates_Kept(void) { return(Rulesets::Is_Definitive()); }

	// A soldier that Tiberium hurts pays more to path through Tiberium and steps off a Tiberium cell it
	// idles on; the original lets it stand in the field. Rule->AvoidTiberium switches it off.
	inline bool Tiberium_Avoidance(void) { return(Rulesets::Is_Definitive()); }

	// The Forgotten Mutant, Mutant Soldier and Mutant Sergeant are one unit: a Mutant (MUTANT) that
	// is trained or joins a Forgotten squad becomes one of the three at random. YRPARITY.INI gives
	// them one name and takes the other two off the build list.
	inline bool Mutant_Soldier_Variants(void) { return(Rulesets::Is_Definitive()); }

	// The lobby rule "Multiple build queues" (buildqueue.h): outside the campaign a human house builds
	// in one queue per production building of a kind. Off, and under the other rulesets, a house has
	// one queue per kind as in the original. Defined in house.cpp, as it reads the session options.
	bool Build_Queues(void);

	// A support power gains the levels its type's Upgrade keys set as its owner's match score rises
	// (SuperWeaponTypeClass::Upgrade_Level); the original has no support powers.
	inline bool Support_Power_Upgrades(void) { return(Rulesets::Is_Definitive()); }

	// A radar scan maps every cell in its radius for the owner and allies, shrouded or higher ground
	// included; off, it only clears fog over cells already explored and not above the scan's height.
	inline bool Radar_Scan_Maps_Shroud(void) { return(Rulesets::Is_Definitive()); }

	// A player (not only an observer) may use the camera zoom (observerzoom.h). A local input and
	// display gate, not a simulation change: nothing the simulation reads depends on it.
	inline bool Player_Camera_Zoom(void) { return(Rulesets::Is_Definitive()); }

	// A wall section of the unit's own house or an ally (the cell's Owner) is a hard obstacle: no
	// path crushes or shoots through it and a blocked unit does not attack it; only a force-fire
	// order does. The original lets crushers and wall-breaking weapons path through such walls.
	inline bool Allied_Walls_Inviolate(void) { return(Rulesets::Is_Definitive()); }

	// A structure that is not powered on (stunned by an EM pulse, switched off, or a consumer short of
	// power) holds its Powered= animations and keeps its PoweredLight= ones out until it runs again
	// (BuildingClass::Powered_Anims_Held). The original stops them at the pulse or switch-off, but the
	// house's next power recalculation at full power, or a damage-state swap, starts them again.
	inline bool Disabled_Structure_Anims_Hold(void) { return(Rulesets::Is_Definitive()); }

	// A CliffLeap= vehicle also leaps between cells the ground joins when the leap saves a long drive round
	// to a ramp (MapClass::Cliff_Leap_Shortcut), and loses CliffLeapDamage= percent of its strength on
	// landing (never the last point). The original has no leaps.
	inline bool Cliff_Leap_Rules(void) { return(Rulesets::Is_Definitive()); }

	// A soldier whose type names a MineType= lays land mines by deploying, and refills them in a barracks.
	inline bool Infantry_Mines(void) { return(Rulesets::Is_Definitive()); }

	// A cyborg that has lost its legs gets them back, and its full strength, by walking into a Nod barracks;
	// in the original it crawls for the rest of its life.
	inline bool Cyborg_Refit(void) { return(Rulesets::Is_Definitive()); }

	// An aircraft ordered onto water hovers over it for a while and then flies home instead of landing on
	// it (AircraftClass, hoverhold.h). The original lands it on the water when the order is repeated.
	inline bool Aircraft_Water_Hover(void) { return(Rulesets::Is_Definitive()); }

	// A vehicle chasing a moving target out of range keeps its speed: it does not brake for its approach spot,
	// picks a fresh spot before it reaches the stale one, and a new destination lifts the crawl a stop order set
	// mid track (chasemomentum.h). The original slows, stops and starts again each time.
	inline bool Chase_Momentum(void) { return(Rulesets::Is_Definitive()); }

	// A laser fence post lays its runs once it has finished building, only toward posts that have
	// finished too, and the new sections rise before the run goes live (laserfence.h). The original
	// lays every run the moment a post is placed, toward posts still building too.
	inline bool Laser_Fence_Rise(void) { return(Rulesets::Is_Definitive()); }

	// Outside the campaign the Definitive rules change ion storms (ion.cpp): a dropship flies through
	// one (fly.cpp), an air raid, a seeding run and the radar scan wait until it passes (super.cpp),
	// and its breaking and its end are announced. Defined in ion.cpp, as it reads the session.
	bool Ion_Storm_Rules(void);

	// Ion_Storm_Rules, and not a World Domination Tour battle (whose territory sets its storms): every
	// ion system of the weather cycle is a gameplay ion storm, snow maps included. The original raised
	// storms only from triggers; Classic and CnCNet also raise them on maps with [SpecialFlags]
	// IonStorms=yes, and never on snow maps. Defined in ion.cpp.
	bool Weather_Ion_Storms(void);

	// Elevated north ground inside the flat LocalSize box reveals, accepts mouse clicks, move orders,
	// and buildings right up to the editor box instead of being excluded by height projection;
	// Classic keeps the stock height-shifted check (MapClass::In_Local_Radar(..., true)).
	inline bool Flat_North_Play_Bounds(void) { return(Rulesets::Is_Definitive()); }

	// An upgraded Component Tower wakes from its bare guard wait after MissionControl[MISSION_GUARD].AA_Delay()
	// ticks so attack readiness matches the upgrade drop; the original ruleset keeps the leftover bare-tower
	// guard sleep timer.
	inline bool Tower_Upgrade_Ready_Timer(void) { return(Rulesets::Is_Definitive()); }

	// Blue Tiberium cells (including single-stage Cruentus crystals) chain-react faster, higher-odds,
	// and toss explosive crystal shards; harvesters carrying Blue Tiberium detonate over a wider radius
	// with crystal shard bursts and secondary perimeter blasts without erasing their own spilled cargo.
	inline bool Blue_Tiberium_Explosions(void) { return(Rulesets::Is_Definitive()); }

	// Clicking a structure with multiple Engineers selected assigns only the needed quota, fans surplus
	// Engineers across nearby structures of the same capture or repair kind, and turns redundant incoming
	// Engineers away once a capture or full repair completes (engineerdispatch.h).
	inline bool Smart_Engineer_Dispatch(void) { return(Rulesets::Is_Definitive()); }

	// Selected player transports and garrisoned civilian buildings expose an interactive passenger roster
	// strip above the selection bar that can disembark a specific passenger through EJECT_PASSENGER
	// (passengerroster.h).
	inline bool Selective_Passenger_Eject(void) { return(Rulesets::Is_Definitive()); }

	// Deterministic, interactive urban pedestrian civilians that react to combat, blasts, railguns,
	// sonic waves, building collapses, crushers, and Tiberium without claiming cell occupancy (simcrowd.h).
	inline bool Interactive_Crowds(void) { return(Rulesets::Is_Definitive()); }

	// Deterministic ambient urban road vehicles and emergency responders (Police, Firefighters,
	// Ambulances, and optional Tiberium Sweepers) synced on Definitive urban maps (roadtraffic.h).
	inline bool Urban_Road_Traffic(void) { return(Rulesets::Is_Definitive()); }

	// A Fiend of the Neutral house gets up from its Tiberium now and then and walks to another cell of
	// the patch; the original lies down there and stays.
	inline bool Wild_Fiend_Patrol(void) { return(Rulesets::Is_Definitive()); }

	// A vehicle entering a cell leaves an allied soldier there alone who has a move order of his own to
	// carry out; the original scatters every soldier that is standing still.
	inline bool Ordered_Infantry_Stays(void) { return(Rulesets::Is_Definitive()); }

	// A floater bobs in two waves, varies its puffs in length and strength, rests between them and curves
	// on its way, and creeps at the full IntentionalDriftVelocity (levitate.cpp). The original draws no
	// random numbers for any of that, and loses the part of a creep that is below one lepton a frame.
	inline bool Floater_Free_Drift(void) { return(Rulesets::Is_Definitive()); }

	// A deforming blast lowers all four corners of its cell at once, or those it can. The original drops one
	// random corner, or nothing if that one is refused, and the other three five frames later.
	inline bool Crater_Sinks_Whole(void) { return(Rulesets::Is_Definitive()); }

	// A dying veinhole monster leaves its pit covered in solid veins that all wither, and takes loose veins
	// up to three cells out with it. The original bares the pit's corners and clears two cells.
	inline bool Veinhole_Death_Withers_All(void) { return(Rulesets::Is_Definitive()); }

	// Tiberium placed on a bare cell at a stage that spreads is queued for spreading at once; the original
	// only queues its growth.
	inline bool Placed_Tiberium_Spreads(void) { return(Rulesets::Is_Definitive()); }

	// An HTOL aircraft fighting an airborne target chases ahead of it, fires in range and ahead, breaks off
	// before ramming, comes round again, holds cruise altitude outside landing, and only auto-engages air
	// threats within weapon range (htol.h).
	inline bool HTOL_Air_Combat(void) { return(Rulesets::Is_Definitive()); }

	// An amphibious ground transport unloads out of its bow ramp: it faces the exit cell instead of turning
	// its stern to it, and tries the cell in front first and the neighbours round to the back; the original
	// turns its stern to the exit cell and tries behind first.
	inline bool Amphibious_Front_Unload(void) { return(Rulesets::Is_Definitive()); }

	// A gate that a player places goes up once. The original runs its build-up twice: the first run only ends the wait
	// for the construction mission, which then starts the pictures over.
	inline bool Gate_Builds_Once(void) { return(Rulesets::Is_Definitive()); }
}
