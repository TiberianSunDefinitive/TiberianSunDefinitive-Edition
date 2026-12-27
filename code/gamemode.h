/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "always.h"
#include "coord.h"

class AbstractClass;
class AircraftTypeClass;
class BuildingTypeClass;
class FootClass;
class CCINIClass;
class SaveStreamClass;
class Surface;
class HouseClass;
class MultiMission;
class ObjectTypeClass;
class SpecialClass;
class TechnoClass;
class TechnoTypeClass;
struct GameOptionsType;

/// <summary>
/// The balance a skirmish or multiplayer match is played on. Every new match plays Definitive;
/// Classic and CnCNet are reached only by loading a save made on them.
/// </summary>
enum RulesetType {
	RULESET_DEFINITIVE,		// The modernized rules: the loose rule files plus YRPARITY.INI.
	RULESET_CLASSIC,	// The rule files inside the game's own archives, nothing added.
	RULESET_CNCNET,		// Classic with the CnCNet balance overlay (CNCNET.INI) on top.

	RULESET_COUNT
};

// How a mode treats the teams picked in the lobby.
enum ModeTeamsType {
	MODETEAMS_FREE,		// Teams are optional and alliances follow the lobby rule.
	MODETEAMS_FIXED,	// Every player is on a team, and teams hold for the whole match.
	MODETEAMS_NONE		// No teams and no alliances.
};

// The lobby rules a mode can force on or off.
enum ModeRuleType {
	MODERULE_BASES,
	MODERULE_CRATES,
	MODERULE_FOG,
	MODERULE_SHROUD,
	MODERULE_BRIDGES,
	MODERULE_REDEPLOY,
	MODERULE_SHORT,
	MODERULE_ENGINEER,
	MODERULE_TRUCE,
	MODERULE_ALLIES,
	MODERULE_WEATHER,
	MODERULE_SUPPORTPOWERS,
	MODERULE_BUILDQUEUES,
	MODERULE_FRIENDLYFIRE,
	MODERULE_SHAREDCREDITS,
	MODERULE_AMBIENTTRAINS,
	MODERULE_URBANCIVILIANS,

	MODERULE_COUNT
};

// How a mode's players start.
enum ModeStartType {
	MODESTART_NORMAL,		// Each player at a start position.
	MODESTART_CLUSTER		// Everyone together near the middle; each start position becomes a site to claim.
};

struct GameModeType
{
	char ID[32];			// Section name in MODES.INI; what travels between machines.
	char Name[48];
	char Summary[128];
	int MinPlayers;
	int MaxPlayers;
	int MapMaxPlayers;		// Largest map (by start positions) the mode is played on; 0 for any.
	int Teams;				// ModeTeamsType
	signed char Forced[MODERULE_COUNT];	// -1 leaves the rule to the lobby, otherwise 0 or 1.
	bool AlliesAssist;		// A computer comes to resent whoever attacks its ally.
	bool VeteranStart;		// Starting units are veterans.
	bool RankBonuses;		// The rules' rank bonuses apply (RulesClass::RankBonuses); no plays ranks as marks only.
	char RulesOverlay[64];	// Rule files applied on top of the ruleset, comma separated, in order; empty for none.
	int TruceMinutes;		// No player may attack another for this many real minutes after the start; 0 for no truce.
	bool DualFaction;		// Each player starts with both sides' base units and builds from both tech trees.
	bool Forgotten;			// Forgotten units need no Mutant Hovel, and every player starts with a few.
	bool DerrickEconomy;	// No refineries, harvesters or Tiberium: income comes from captured Tiberium Spikes.
	int DerricksPerPlayer;	// Spikes placed around each start position (Megawealth); more go in the middle.
	int SpikesPerPlayer;	// Megawealth: at most this many Tiberium Spikes per player on the map; 0 for no cap.
	int SpikeIncome;		// Megawealth: the most credits one income structure pays per game minute; 0 for no cap.
	int Start;				// ModeStartType
	int HoldMinutes;		// King of the Hill: total real minutes a team must hold the hill alone to win; 0 for no hill.
	int HillRadius;			// King of the Hill: the hill's radius in cells.
	bool SoleSurvivor;		// One unit per player from the roster, no bases; crates are the only upgrades.
	int RespawnSeconds;		// Sole Survivor: a destroyed player returns after this long; 0 for one life.
	int KillLimit;			// First player to this many kills wins; 0 for no limit.
	char ForceSide[16];		// House type every player and computer plays (e.g. "GDI"); empty for the lobby's choice.
	bool DropshipMode;		// Orbital Drop: no bases; each player has a dropship bay and is reinforced by dropship waves.
	int WaveSeconds;		// Orbital Drop: real seconds between a player's dropship waves.
	int DropZones;			// Orbital Drop: neutral drop zones placed at the start (0-3).
	bool DiscArena;			// Disc Arena: disc throwers only, delivered by dropship; most kills when time runs out wins.
	int TimeLimit;			// The lobby's default match time limit in minutes; 0 for none.
	bool Horde;				// Horde Defence: allied players hold their bases against levels of infantry (horde.h).
	bool MusicalChairs;		// Retired: no INI key sets it. The code stays only because saves carry its state (musicalchairs.h).
	bool TacitusFragments;	// Tacitus Fragments: fragments carried home raise the tech level; all of them decoded wins (tacitus.h).
};

// What the HUD shows of an opening truce (e.g. Siege). Display only.
struct TruceStatusType
{
	int SecondsLeft;
	int TotalSeconds;
	bool Active;
	int OverSeconds;
};

// What the HUD shows of a match time limit. Display only.
struct TimedStatusType
{
	int SecondsLeft;		// Until time is up; 0 after.
	int LimitMinutes;
	bool SuddenDeath;		// Time is up with the top score shared.
	bool Decided;
	int Winner;				// HeapID of the first house of the winning team, or -1.
};

// What the HUD shows of a Disc Arena match. Display only.
struct ArenaStatusType
{
	int SecondsLeft;		// Game seconds until time is up; 0 after.
	bool SuddenDeath;		// Time is up with the top score shared.
	bool Decided;
	int Winner;				// HeapID of the first house of the winning team, or -1.
	int NextDropSeconds;	// Until the house's next drop; -1 for none (out, watching or decided).
	int Alive;				// The house's living disc throwers, those in the air included.
	int Cap;
};

// One row of the Disc Arena score table: a team, or a house playing alone. Display only.
struct ArenaRowType
{
	int House;				// HeapID of the team's first house.
	int Members;			// Houses on the team.
	int Score;
	bool Out;				// No house of the team is still playing.
};

// What a player sees of its own Orbital Drop wave clock. Display only.
struct DropStatusType
{
	int NextWave;			// Number of the wave being readied (1 for the first).
	int SecondsLeft;		// Until it is due; 0 once it is due.
	int Cost;				// Credits the next wave costs in full, landing fee included.
	int Bays;				// Intact dropship bays the house owns.
	int ZonesHeld;			// Drop zones its team holds.
	bool Forward;			// A forward landing zone is set and still legal.
	bool Waiting;			// Due, but held back: too few credits, or no bay and no zone held.
	bool NoBay;				// Every bay is lost: only light waves, onto a held zone.
	int Ships;				// Dropships the next wave flies (1 or 2).
	int Capacity;			// Tons one dropship carries.
	int Tier;				// Cargo tier of the next wave (1 to 3): what the bay may load.
	bool Hold;				// The player holds the wave at the bay when it is due.
	bool Auto;				// An empty bay sends the wave's standard manifest when it is due.
	bool Loaded;			// The bay holds bought cargo, sent instead of the standard manifest.
	bool Locked;			// The last seconds before launch: the manifest cannot change.
	bool Prematch;			// The match waits for every player to launch the first wave.
	bool Ready;				// This player has launched the first wave.
	int PrematchSecondsLeft;	// Until the first wave goes anyway; -1 when there is no countdown.
};

// What the dropship bay screens show of one ship's bought cargo. Display only.
struct DropBayShipType
{
	int Count;
	TechnoTypeClass const * Types[8];
	int Tons;
	int Cost;				// Credits paid for it; all refunded when it is unloaded unflown.
};

// One unit the bay can load. Display only.
struct DropCargoInfoType
{
	TechnoTypeClass const * Type;
	int Tons;
	int Tier;				// The first wave tier that may carry it.
	int MaxAlive;			// 0 for no limit.
};

// Orbital Drop bay orders, carried by EventClass::DROP_MANIFEST (GameModes::Drop_Event_Value).
enum DropOpType {
	DROP_OP_ADD,			// Buy a unit into a ship.
	DROP_OP_REMOVE,			// Unload a slot of a ship, refunding it.
	DROP_OP_CLEAR,			// Unload a ship, or both (ship 3), refunding all.
	DROP_OP_PRESET,			// Unload a ship and buy a preset into it.
	DROP_OP_REPEAT,			// Unload a ship and buy what it flew last.
	DROP_OP_HOLD,			// Switch holding the wave at the bay.
	DROP_OP_AUTO,			// Switch sending the standard manifest from an empty bay.
	DROP_OP_READY,			// Launch the first wave.

	DROP_OP_COUNT
};

// Why the bay refuses to load a unit; DROP_REFUSE_NONE when it would take it.
enum DropRefuseType {
	DROP_REFUSE_NONE,
	DROP_REFUSE_INACTIVE,	// No dropship match, or the house is out or watching.
	DROP_REFUSE_UNKNOWN,	// Not a unit the bay carries.
	DROP_REFUSE_TIER,		// Needs a later wave.
	DROP_REFUSE_TECH,		// Above the match's tech level.
	DROP_REFUSE_SEATS,		// All eight seats taken.
	DROP_REFUSE_WEIGHT,		// Too heavy for what is left of the ship.
	DROP_REFUSE_LIMIT,		// As many as the house may have at once.
	DROP_REFUSE_MONEY,		// Too few credits.
	DROP_REFUSE_LOCKED		// The wave is about to launch.
};

namespace GameModes
{
	/// Reads MODES.INI. The first mode is always the standard game, whatever the file holds.
	void Load(void);

	int Count(void);
	GameModeType const & At(int index);

	/// Index of the mode with this ID or display name, or -1.
	int Find(char const * id);

	/// The mode of the match being set up or played. The campaign plays the standard game.
	GameModeType const & Active(void);

	/// Does the mode fix this rule? If so, value receives what it is fixed to.
	bool Is_Forced(int mode, int rule, bool & value);

	/// Overwrites the rules the session's mode fixes.
	void Apply_Forced(GameOptionsType & options);

	/// Tells a house's computer allies that it was attacked.
	void Share_Anger(HouseClass * victim, int level, HouseClass const * attacker);

	/// Does this house build from the given side's tech tree? Always its own side; in a
	/// dual faction mode also a side it has a construction yard of.
	bool Acts_Like(HouseClass const * house, int side);

	/// Is the type ruled out by the mode's economy (refineries and harvesters in Megawealth) or
	/// build limits (Horde::Is_Barred)?
	bool Is_Barred(ObjectTypeClass const * type);

	/// Megawealth: is the match played without Tiberium? Then no Tiberium can germinate, spread or
	/// be seeded anywhere. Synchronised state only, so simulation code may ask.
	bool Is_Tiberium_Free(void);

	/// Megawealth: the credits an income structure of the type pays at this pay frame, given what its
	/// rules pay (amount every delay frames), held to the mode's SpikeIncome per game minute. Other
	/// modes and types get amount. Synchronised state only.
	int Income_Cash(BuildingTypeClass const * type, int amount, int delay);

	/// Loads the active mode's rule overlay files into one database, in order. False when the mode
	/// has none or none of them could be read.
	bool Rules_Overlay(CCINIClass & ini);

	/// The same for the mode at a MODES.INI index, for lobbies before a match exists.
	bool Rules_Overlay(int mode, CCINIClass & ini);

	/// Is the opening truce of the active mode still in force? Counted in real minutes of play.
	bool Truce_Active(void);

	/// Display query for the HUD's opening-truce timer; changes no match state.
	bool Truce_Status(TruceStatusType & status);

	/// Does the truce stop these two players fighting? True while it lasts for two players'
	/// houses that are not allied; never for neutral houses. No targeting, firing, damage,
	/// capture or infiltration across it.
	bool Truce_Between(HouseClass const * a, HouseClass const * b);

	/// The same, for a house and a target (true only when the target is another player's techno).
	bool Truce_Between(HouseClass const * a, AbstractClass const * target);

	/// King of the Hill: draws the hill on the tactical view in the build grid's style, coloured
	/// by what is happening on it. Render only; once a frame, beside BuildGrid_Draw.
	void Draw_Hill(Surface & composite);

	/// Orbital Drop: draws the drop zones and the local player's forward landing zone the same
	/// way. Render only; Draw_Hill calls it in a dropship mode.
	void Draw_Drop_Zones(Surface & composite);

	/// Runs the active mode's rules for one game frame.
	void AI(void);

	/// The middle of the hill in King of the Hill: the middle of the start positions in use.
	Cell Hill_Cell(void);

	/// King of the Hill: is the cell on the hill while the hill is still undecided? False in
	/// every other mode. Synchronised state only, so simulation code may ask.
	bool Is_On_Open_Hill(Cell const & cell);

	// King of the Hill display queries for the HUD and the score screen; none changes the match.
	bool Is_Hill_Active(void);						// A skirmish or network match with a hold time.
	int Hill_Target_Ms(void);						// The hold time that wins, in milliseconds.
	int Hill_Hold_Ms(HouseClass const * house);		// What the house's team has held so far.
	int Hill_Holder(void);							// HeapID of the house that last held the hill alone, or -1.
	bool Hill_Contested(void);						// Two teams on the hill at the last look.
	bool Hill_Occupied(void);						// Anyone on the hill at the last look.
	bool Hill_Decided(void);						// A team has won by holding the hill.
	bool Hill_Won_By_Hold(void);					// As Hill_Decided, but not when a Sole Survivor kill limit ended it.

	/// Clears what a mode keeps during a match (hill hold times). Call when a match starts.
	void Reset(void);

	/// The modes' clock: milliseconds of play in the match, the same on every machine of a
	/// network game. Synchronised state, so simulation code may read it.
	long long Clock_Ms(void);

	/// Sole Survivor: puts the house's side's unit from the roster near the cell (the Ghost
	/// Stalker for GDI, the Cyborg Commando for Nod). Uses the synchronised random numbers when
	/// a side lists more than one. NULL if none could be placed.
	TechnoClass * Spawn_Survivor(HouseClass * house, Cell const & where);

	/// The same out of the transport that was called for it (StartDelivery::Carry_Back).
	TechnoClass * Land_Survivor(HouseClass * house);

	/// Does the mode keep a house in the match while it has nothing left (it will respawn)?
	bool Keeps_Alive(void);

	/// The same for one house; also true for a Disc Arena house still in the match, which waits
	/// for its next drop.
	bool Keeps_Alive(HouseClass const * house);

	/// Disc Arena: a skirmish or network match of the mode.
	bool Is_Arena_Active(void);

	/// Disc Arena: starts the clock and every house's drops. Call once a match's houses are
	/// placed, after Reset.
	void Start_Arena_Match(void);

	/// Disc Arena: scores a kill of the mode's soldier for the house that owned the killer.
	/// Simulation; called from TechnoClass::Record_The_Kill.
	void Arena_Note_Kill(TechnoClass const * victim, TechnoClass const * source);

	/// Disc Arena: names the house (HeapID, -1 for none) that kills with no living killer score
	/// for, and returns the one named before. A projectile sets it to its thrower's house while it
	/// detonates and puts the old value back after. Simulation.
	int Arena_Credit(int house);

	/// The house (NULL for none) named by Arena_Credit: the one a kill with no living killer is
	/// credited to. Super weapon blasts and gas clouds name their firing house the same way.
	HouseClass * Kill_Credit_House(void);

	/// The HeapID form of Kill_Credit_House, -1 for none.
	int Kill_Credit(void);

	/// Does the match's own scoring count kills (Sole Survivor, or a time limit is set)? Kills with
	/// no living killer then count for the credited house on every ruleset.
	bool Scores_Kills(void);

	/// Disc Arena: the house is flagged to die (it left, surrendered or lost), so the mode no
	/// longer keeps it in the match. Simulation; called from HouseClass::Flag_To_Die.
	void Arena_Note_Out(HouseClass const * house);

	/// Disc Arena: a value of the mode's match state for the game's sync check.
	unsigned Arena_CRC(void);

	/// Shared mode clock, King of the Hill, Sole Survivor respawn, and loaded drop/arena config checksum.
	unsigned Core_CRC(void);

	// Disc Arena display queries for the HUD; none changes the match.
	bool Arena_Status(HouseClass const * house, ArenaStatusType & status);
	int Arena_Table(ArenaRowType * rows, int max);	// Teams leader first; returns the count.
	char const * Arena_Title(void);					// [DiscArena] Title= of the overlay; "Disc Arena" by default.

	/// Can a match of the mode at this MODES.INI index take a time limit? Not Disc Arena, which
	/// has its own clock.
	bool Takes_Time_Limit(int mode);

	/// The time limit in minutes a match of the mode plays with, given the lobby setting
	/// (GameOptionsType::TimeLimit: minutes, or -1 for the mode's own TimeLimit=); 0 for none.
	int Time_Limit(int mode, int setting);

	/// Time limit: starts the clock when the session sets one (never in the campaign or a World
	/// Domination battle). Call once a match's houses are placed, after Reset.
	void Start_Timed_Match(void);

	/// Time limit: a skirmish or network match that has one.
	bool Is_Timed_Active(void);

	/// Time limit: a value of its match state for the game's sync check.
	unsigned Timed_CRC(void);

	// Time limit display queries for the HUD; none changes the match.
	bool Timed_Status(TimedStatusType & status);
	int Timed_Table(ArenaRowType * rows, int max);	// Teams leader first; returns the count.
	bool Sudden_Death_Reached(void);				// Time limit or Disc Arena reached Sudden Death during the match.

	/// Saves and loads what a mode keeps during a match.
	void Serialize(SaveStreamClass & stream);

	/// The house type the active mode puts every seat on, or -1 when the lobby's choice stands.
	int Forced_House_Type(void);

	/// The house type the mode at this MODES.INI index puts every seat on, or -1. For lobbies,
	/// which show it before a match exists.
	int Forced_House_Type(int mode);

	/// Loads the active mode's rule overlay into the art database too, for a mode whose overlay
	/// defines new art (Orbital Drop's bay). Call before the overlay's rules are added.
	bool Art_Overlay(CCINIClass & art);

	/// Orbital Drop: a skirmish or network match of a dropship mode.
	bool Is_Drop_Active(void);

	/// Orbital Drop: puts the house's dropship bay on legal ground near its start position.
	/// False when the rules have no bay type or no ground could be found.
	bool Place_Drop_Bay(HouseClass * house, Cell const & start);

	/// Orbital Drop: places the neutral Tiberium Spikes, per_player near each house's bay on
	/// ground its soldiers walk to from the bay apron, the same number and about the same path
	/// distance for every house, and contested ones between them. Call once every house has its
	/// bay. Reads only the map, the houses in order and the rules; logs what it placed.
	void Place_Drop_Spikes(int per_player);

	/// Is this map filename tagged for Sole Survivor by its SS_ prefix?
	bool Is_Sole_Survivor_Map_Name(char const * filename);

	/// Generalized mode map filter: checks Horde map lists as well as dedicated / waypoint-free
	/// Sole Survivor maps (shown in Sole Survivor, filtered out of standard MCV modes).
	bool Offers_Map(int mode, MultiMission const * scenario);
	bool Offers_Map(int mode, char const * filename);

	/// Orbital Drop: places the neutral drop zones, caps every house's starting credits and starts
	/// every house's wave clock. Call once a match's houses are placed, after Reset.
	void Start_Drop_Match(void);

	/// The most credits a house of the mode at this MODES.INI index starts with ([OrbitalDrop] or
	/// [HordeDefence] StartCreditsCap= in the mode's rule overlay), or 0 for no cap. For lobbies,
	/// before a match.
	int Start_Credits_Cap(int mode);

	/// Orbital Drop: the DROP_SET_LZ event. A cell off the map, or on or next to one of the
	/// house's bays, returns its waves to the bay apron; an illegal cell is ignored.
	void Drop_Set_LZ(HouseClass * house, Cell const & cell);

	/// Flies one loaned aircraft of the type from beyond the nearest map edge to the landing cell,
	/// carrying the passengers (created and not placed), which leave in the given order. On success
	/// the ship owns them; on failure the caller still does. Any mode may call it.
	bool Launch_Loaned_Dropship(HouseClass * house, AircraftTypeClass const * type, FootClass * const * passengers, int count, Cell const & landing);

	/// Looks after the loaned ships of the type: a landed one unloads, one hovering with cargo
	/// lands again nearby, and an empty one flies off the map and is removed. Synchronised state only.
	void Loaned_Dropships_AI(AircraftTypeClass const * type);

	/// Orbital Drop: could the house's waves land here? Synchronised state only (no shroud).
	bool Drop_LZ_Is_Legal(HouseClass const * house, Cell const & cell);

	/// Orbital Drop: is the cell on or right next to one of the house's intact bays?
	bool Is_Near_Own_Bay(HouseClass const * house, Cell const & cell);

	/// Orbital Drop: is this the dropship bay's type in a match of the mode?
	bool Is_Drop_Bay_Type(BuildingTypeClass const * type);

	/// Orbital Drop: frames a lent tunnelling transport leaves between two units, a dropship's pace; 0 in other modes.
	int Drop_Unload_Frames(void);

	// Orbital Drop display queries for the HUD and the tactical view; none changes the match.
	bool Drop_Status(HouseClass const * house, DropStatusType & status);
	Cell Drop_Forward_LZ(HouseClass const * house);	// The forward landing zone, or CELL_NONE.
	int Drop_Zone_Count(void);
	Cell Drop_Zone(int zone);
	int Drop_Zone_Holder(int zone);					// HeapID of the first house of the holding team, or -1.
	bool Drop_Zone_Contested(int zone);
	int Drop_Zone_Radius(void);

	/// Orbital Drop: a value of the mode's match state for the game's sync check.
	unsigned Drop_CRC(void);

	/// Orbital Drop: the DROP_MANIFEST event's value for an order (DropOpType). Ship is 0 or 1,
	/// or 3 for both where the order allows; arg is the slot or the preset.
	int Drop_Event_Value(int op, int ship, int arg, TechnoTypeClass const * type);

	/// Orbital Drop: carries out a DROP_MANIFEST event for the house. Every order is checked
	/// against the match state on every machine alike; a refused one changes nothing.
	void Drop_Manifest_Event(HouseClass * house, int value);

	/// Orbital Drop: would the house's bay load this unit into the ship now? Synchronised state
	/// only, so the event and the bay screens give the same answer.
	int Drop_Can_Load(HouseClass const * house, int ship, TechnoTypeClass const * type);

	// Orbital Drop bay screen queries; none changes the match.
	int Drop_Catalog_Count(HouseClass const * house);
	bool Drop_Catalog_Entry(HouseClass const * house, int index, DropCargoInfoType & entry);
	bool Drop_Bay_Ship(HouseClass const * house, int ship, DropBayShipType & cargo);
	bool Drop_Last_Ship(HouseClass const * house, int ship, DropBayShipType & cargo);	// What the ship flew last; Cost at today's prices.
	int Drop_Preset_Count(HouseClass const * house);					// Preset 0 is the next wave's standard manifest.
	char const * Drop_Preset_Name(HouseClass const * house, int preset);
}

namespace Rulesets
{
	char const * ID(int ruleset);
	char const * Name(int ruleset);
	char const * Summary(int ruleset);
	int Find(char const * id);

	/// Records the rules the game started with as Definitive. Call once, after they are loaded.
	void Capture_Base(void);

	/// Can a match be played on this ruleset with the files that are installed?
	bool Available(int ruleset);

	/// Can a new match be set up on this ruleset? Only Definitive is: Classic and CnCNet are kept
	/// only so that a save made on them still loads on the rules it was played on.
	bool Offered(int ruleset);

	/// The ruleset of the match being set up or played.
	int Active(void);
	bool Is_Definitive(void);

	/// Points RuleINI at the active ruleset. Call before the rules are initialised for a match.
	void Activate(void);

	/// The rules every machine starts with, for telling two installs apart.
	CCINIClass const * Base_Rules(void);

	/// The Firestorm rules that go with the active ruleset.
	CCINIClass const & Firestorm_Rules(void);

	/// The computer's team and trigger definitions that go with the active ruleset.
	CCINIClass & AI_Rules(void);
	CCINIClass & Firestorm_AI_Rules(void);

	/// One value over everything that decides what the match computes: the ruleset, the rules,
	/// art and AI files in force, the Firestorm files, the mode definitions, the rules files the mode
	/// adds and the build.
	/// Machines that start a match with different values must not play together. The map digest is
	/// that of the scenario INI as loaded, or zero where the match starts from a saved game.
	unsigned int Match_Hash(unsigned int map_digest);

	/// The part of Match_Hash that does not depend on the room: the ruleset, the base rules, art, AI
	/// and mode files, and the build. A Discord invitation carries it so a mismatch shows before joining.
	unsigned int Lobby_Hash(void);
}
