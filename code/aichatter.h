/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Decision 15b: Text-only character AI chatter & taunts.
// Pure-logic bank, anti-spam cooldowns, and non-repeating history buffer.
// Presentation-only: zero voice-over audio, zero Scen->RandomNumber calls,
// zero simulation state changes.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>


namespace AIChatter
{
	inline constexpr int HOUSE_SLOTS = 32;
	inline constexpr int MAX_LINE_CHARS = 85;

	enum SideBit : unsigned
	{
		SIDE_GDI = 1u << 0,
		SIDE_NOD = 1u << 1,
		SIDE_ANY = SIDE_GDI | SIDE_NOD
	};

	enum StyleBit : unsigned
	{
		STYLE_BALANCED    = 1u << 0,
		STYLE_RUSHER      = 1u << 1,
		STYLE_TURTLE      = 1u << 2,
		STYLE_GUERRILLA   = 1u << 3,
		STYLE_STEAMROLLER = 1u << 4,
		STYLE_URBANIST    = 1u << 5,
		STYLE_ANY         = 0x3Fu
	};

	enum Event : int
	{
		EV_OPENING = 0,
		EV_OPENING_MEMORY,
		EV_BASE_FOUND,
		EV_MAJOR_WAVE,
		EV_UNDER_ATTACK,
		EV_SPECIAL_WEAPON,
		EV_REBUILD_YARD,
		EV_DEFEAT,
		EV_VICTORY,
		EV_COUNT
	};

	enum MemoryHint : int
	{
		MEM_GENERAL = 0,
		MEM_AIR,
		MEM_STEALTH,
		MEM_ARTILLERY,
		MEM_RAID,
		MEM_ENGINEER,
		MEM_RUSH
	};

	struct Values
	{
		bool Enabled = true;			// [AI] AIChatterEnabled
		int CooldownFrames = 2700;		// [AI] AIChatterCooldownFrames (~3 game min)
		int GlobalGap = 900;			// [AI] AIChatterGlobalGap (~1 game min)
		int MaxPerHouse = 8;			// [AI] AIChatterMaxPerHouse
	};

	struct Line
	{
		int Id;
		Event Ev;
		unsigned SideMask;
		unsigned StyleMask;
		MemoryHint MemHint;
		char const * Text;
	};

	struct MatchState
	{
		int LastGlobalFrame = -99999;
		int LastHouseFrame[HOUSE_SLOTS];
		int HouseCount[HOUSE_SLOTS];
		bool OpeningSent[HOUSE_SLOTS];
		bool DefeatSent[HOUSE_SLOTS];
		std::vector<int> RecentLineIds;

		MatchState(void)
		{
			Reset();
		}

		void Reset(void)
		{
			LastGlobalFrame = -99999;
			for (int i = 0; i < HOUSE_SLOTS; i++) {
				LastHouseFrame[i] = -99999;
				HouseCount[i] = 0;
				OpeningSent[i] = false;
				DefeatSent[i] = false;
			}
			RecentLineIds.clear();
		}
	};

	inline Line const * Bank(size_t & out_count)
	{
		static Line const kBank[] = {
			// -----------------------------------------------------------------
			// EV_OPENING (GDI)
			// -----------------------------------------------------------------
			{ 101, EV_OPENING, SIDE_GDI, STYLE_BALANCED, MEM_GENERAL,
			  "Orbit-to-ground telemetry is green. Let's keep this clean and by the book." },
			{ 102, EV_OPENING, SIDE_GDI, STYLE_BALANCED, MEM_GENERAL,
			  "Forward command online. Standard containment protocols are in effect." },
			{ 103, EV_OPENING, SIDE_GDI, STYLE_RUSHER, MEM_GENERAL,
			  "Engines hot, harvesters rolling. Don't blink or you'll miss the vanguard." },
			{ 104, EV_OPENING, SIDE_GDI, STYLE_RUSHER, MEM_GENERAL,
			  "EVA, mark the perimeter. We hit them before their power grid settles." },
			{ 105, EV_OPENING, SIDE_GDI, STYLE_TURTLE, MEM_GENERAL,
			  "Digging in on the ridge. Come break yourself against my line if you dare." },
			{ 106, EV_OPENING, SIDE_GDI, STYLE_TURTLE, MEM_GENERAL,
			  "Concrete, components, and overlapping fire. Take your time—I'm not moving." },
			{ 107, EV_OPENING, SIDE_GDI, STYLE_GUERRILLA, MEM_GENERAL,
			  "Watch your Tiberium fields. My recon teams never knock before entering." },
			{ 108, EV_OPENING, SIDE_GDI, STYLE_GUERRILLA, MEM_GENERAL,
			  "Light armour, open flanks, no mercy for unguarded harvesters." },
			{ 109, EV_OPENING, SIDE_GDI, STYLE_STEAMROLLER, MEM_GENERAL,
			  "Heavy armour bays are spooling up. Enjoy the quiet while it lasts." },
			{ 110, EV_OPENING, SIDE_GDI, STYLE_STEAMROLLER, MEM_GENERAL,
			  "When my Titans roll out, terrain stops being an obstacle." },
			{ 111, EV_OPENING, SIDE_GDI, STYLE_URBANIST, MEM_GENERAL,
			  "Sector grid laid out. Every avenue of approach is already under survey." },
			{ 112, EV_OPENING, SIDE_GDI, STYLE_URBANIST, MEM_GENERAL,
			  "Paving the sector and locking the streets. Try not to scuff the concrete." },
			{ 113, EV_OPENING, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "GDI Sixth Fleet comms active. Surrender your Tiberium claims and stand down." },
			{ 114, EV_OPENING, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Satellite pass complete. Let's see what kind of commander you really are." },

			// -----------------------------------------------------------------
			// EV_OPENING (Nod)
			// -----------------------------------------------------------------
			{ 151, EV_OPENING, SIDE_NOD, STYLE_BALANCED, MEM_GENERAL,
			  "In the name of Kane, this Tiberium-rich ground belongs to the Brotherhood." },
			{ 152, EV_OPENING, SIDE_NOD, STYLE_BALANCED, MEM_GENERAL,
			  "Peace through power. Your little outpost will make a fine monument." },
			{ 153, EV_OPENING, SIDE_NOD, STYLE_RUSHER, MEM_GENERAL,
			  "Attack cycles revving, militants armed. Strike fast—leave only ash!" },
			{ 154, EV_OPENING, SIDE_NOD, STYLE_RUSHER, MEM_GENERAL,
			  "Speed is faith! We will be inside your walls before EVA finishes booting." },
			{ 155, EV_OPENING, SIDE_NOD, STYLE_TURTLE, MEM_GENERAL,
			  "Obelisks of Light and subterranean wards. Come, test your armour against faith." },
			{ 156, EV_OPENING, SIDE_NOD, STYLE_TURTLE, MEM_GENERAL,
			  "Our citadel takes root. Bleed against our lasers as long as you wish." },
			{ 157, EV_OPENING, SIDE_NOD, STYLE_GUERRILLA, MEM_GENERAL,
			  "From beneath the earth and behind the shroud, the Black Hand watches." },
			{ 158, EV_OPENING, SIDE_NOD, STYLE_GUERRILLA, MEM_GENERAL,
			  "Guard your harvesters well. Shadows have teeth in this sector." },
			{ 159, EV_OPENING, SIDE_NOD, STYLE_STEAMROLLER, MEM_GENERAL,
			  "Artillery and heavy treads consecrated in Kane's name. Prepare to kneel." },
			{ 160, EV_OPENING, SIDE_NOD, STYLE_STEAMROLLER, MEM_GENERAL,
			  "Let the earth tremble. Nothing survives the iron fist of the Brotherhood." },
			{ 161, EV_OPENING, SIDE_NOD, STYLE_URBANIST, MEM_GENERAL,
			  "Laser-fenced blocks, paved approaches, zero blind spots. Welcome to our city." },
			{ 162, EV_OPENING, SIDE_NOD, STYLE_URBANIST, MEM_GENERAL,
			  "Every street is a killing floor. Step into our grid and see." },
			{ 163, EV_OPENING, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "The green crystal calls to us. Your presence here is a temporary heresy." },
			{ 164, EV_OPENING, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Brotherhood uplink established. Let the faithful witness your fall." },

			// -----------------------------------------------------------------
			// EV_OPENING_MEMORY (Profile-aware lines when PROF has history)
			// -----------------------------------------------------------------
			{ 201, EV_OPENING_MEMORY, SIDE_GDI, STYLE_ANY, MEM_AIR,
			  "I remember your airwings from our last fight. My SAM batteries are already up." },
			{ 202, EV_OPENING_MEMORY, SIDE_NOD, STYLE_ANY, MEM_AIR,
			  "Still relying on aircraft? Our SAM sites remember the sound of your rotors." },
			{ 203, EV_OPENING_MEMORY, SIDE_GDI, STYLE_ANY, MEM_STEALTH,
			  "You like cloaked tricks. I've got mobile sensors and patrols watching the seams." },
			{ 204, EV_OPENING_MEMORY, SIDE_NOD, STYLE_ANY, MEM_STEALTH,
			  "Trying to out-stealth the Brotherhood? We haven't forgotten your last ambush." },
			{ 205, EV_OPENING_MEMORY, SIDE_GDI, STYLE_ANY, MEM_ARTILLERY,
			  "Long-range shelling won't catch me flat-footed this time. My scouts are out." },
			{ 206, EV_OPENING_MEMORY, SIDE_NOD, STYLE_ANY, MEM_ARTILLERY,
			  "I know your fondness for siege guns. Let's see you set them up under fire." },
			{ 207, EV_OPENING_MEMORY, SIDE_GDI, STYLE_ANY, MEM_RAID,
			  "Still hunting harvesters early? My escorts are briefed and waiting for you." },
			{ 208, EV_OPENING_MEMORY, SIDE_NOD, STYLE_ANY, MEM_RAID,
			  "Touch my harvesters again and I will bury your raiders in Tiberium." },
			{ 209, EV_OPENING_MEMORY, SIDE_GDI, STYLE_ANY, MEM_ENGINEER,
			  "Don't bother sending engineers at my ConYard—I've got demolition charges ready." },
			{ 210, EV_OPENING_MEMORY, SIDE_NOD, STYLE_ANY, MEM_ENGINEER,
			  "I remember your engineer stunts. My walls and triggers are set for them." },
			{ 211, EV_OPENING_MEMORY, SIDE_GDI, STYLE_ANY, MEM_RUSH,
			  "You always push early. Let's see how your rush fares against a ready line." },
			{ 212, EV_OPENING_MEMORY, SIDE_NOD, STYLE_ANY, MEM_RUSH,
			  "Impatient as ever. Rush me again and walk straight into our obelisk sights." },
			{ 213, EV_OPENING_MEMORY, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "We've crossed paths before, commander. I've adjusted my playbook for you." },
			{ 214, EV_OPENING_MEMORY, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Your tactics are recorded in our archives. Let's see if you've learned new ones." },

			// -----------------------------------------------------------------
			// EV_BASE_FOUND
			// -----------------------------------------------------------------
			{ 301, EV_BASE_FOUND, SIDE_GDI, STYLE_BALANCED, MEM_GENERAL,
			  "Recon has your Construction Yard on scope. Marking target coordinates now." },
			{ 302, EV_BASE_FOUND, SIDE_GDI, STYLE_RUSHER, MEM_GENERAL,
			  "Found you! Shifting strike teams to your grid—brace for impact." },
			{ 303, EV_BASE_FOUND, SIDE_GDI, STYLE_TURTLE, MEM_GENERAL,
			  "Enemy base located. No hurry—I'll dismantle your perimeter piece by piece." },
			{ 304, EV_BASE_FOUND, SIDE_GDI, STYLE_GUERRILLA, MEM_GENERAL,
			  "Spotted your refineries. My raiders will be paying your ore fields a visit." },
			{ 305, EV_BASE_FOUND, SIDE_GDI, STYLE_STEAMROLLER, MEM_GENERAL,
			  "Target acquired. Setting heavy armour rally point right outside your front gate." },
			{ 306, EV_BASE_FOUND, SIDE_GDI, STYLE_URBANIST, MEM_GENERAL,
			  "Your base layout is sloppy. Wait until you see how we clear a block." },
			{ 307, EV_BASE_FOUND, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Satellite lock confirmed on your main base. Nowhere left to hide." },
			{ 308, EV_BASE_FOUND, SIDE_NOD, STYLE_BALANCED, MEM_GENERAL,
			  "Your little fortress is revealed. Our eyes are upon every structure you own." },
			{ 309, EV_BASE_FOUND, SIDE_NOD, STYLE_RUSHER, MEM_GENERAL,
			  "There you are! Sending the faithful straight into your undefended flank!" },
			{ 310, EV_BASE_FOUND, SIDE_NOD, STYLE_TURTLE, MEM_GENERAL,
			  "We see your base, infidel. Now watch how patient the Brotherhood can be." },
			{ 311, EV_BASE_FOUND, SIDE_NOD, STYLE_GUERRILLA, MEM_GENERAL,
			  "Your refineries look awfully quiet. Let's introduce them to stealth and fire." },
			{ 312, EV_BASE_FOUND, SIDE_NOD, STYLE_STEAMROLLER, MEM_GENERAL,
			  "Coordinates locked. Our artillery will paint your base in flame." },
			{ 313, EV_BASE_FOUND, SIDE_NOD, STYLE_URBANIST, MEM_GENERAL,
			  "Found your compound. Soon it will be paved over in the name of Kane." },
			{ 314, EV_BASE_FOUND, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "The shroud parts! Your base stands naked before the Brotherhood." },

			// -----------------------------------------------------------------
			// EV_MAJOR_WAVE
			// -----------------------------------------------------------------
			{ 401, EV_MAJOR_WAVE, SIDE_GDI, STYLE_BALANCED, MEM_GENERAL,
			  "All units, weapons free! Combined-arms column advancing on your position." },
			{ 402, EV_MAJOR_WAVE, SIDE_GDI, STYLE_RUSHER, MEM_GENERAL,
			  "Full throttle! Hit their line hard and keep the pressure on!" },
			{ 403, EV_MAJOR_WAVE, SIDE_GDI, STYLE_TURTLE, MEM_GENERAL,
			  "Perimeter is secure—now it's my turn to knock on your front door." },
			{ 404, EV_MAJOR_WAVE, SIDE_GDI, STYLE_GUERRILLA, MEM_GENERAL,
			  "Strike teams fanning out. Check your flanks—and your harvesters." },
			{ 405, EV_MAJOR_WAVE, SIDE_GDI, STYLE_STEAMROLLER, MEM_GENERAL,
			  "Armour division moving out. Hope you built enough anti-tank." },
			{ 406, EV_MAJOR_WAVE, SIDE_GDI, STYLE_URBANIST, MEM_GENERAL,
			  "Assault column rolling down the main avenue. Clear every structure." },
			{ 407, EV_MAJOR_WAVE, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Hope your base defences are powered, commander. Here we come." },
			{ 408, EV_MAJOR_WAVE, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Task force away. Let's see how your line holds against coordinated fire." },
			{ 409, EV_MAJOR_WAVE, SIDE_NOD, STYLE_BALANCED, MEM_GENERAL,
			  "The Brotherhood marches! Burn their outposts to the bedrock!" },
			{ 410, EV_MAJOR_WAVE, SIDE_NOD, STYLE_RUSHER, MEM_GENERAL,
			  "For Kane! Overrun them before they can sound the alarm!" },
			{ 411, EV_MAJOR_WAVE, SIDE_NOD, STYLE_TURTLE, MEM_GENERAL,
			  "Our citadel is unassailable. Now our wrath comes to you." },
			{ 412, EV_MAJOR_WAVE, SIDE_NOD, STYLE_GUERRILLA, MEM_GENERAL,
			  "Strike from the shadows! Bleed their economy and vanish!" },
			{ 413, EV_MAJOR_WAVE, SIDE_NOD, STYLE_STEAMROLLER, MEM_GENERAL,
			  "Behold the heavy fist of Nod! Nothing will remain standing!" },
			{ 414, EV_MAJOR_WAVE, SIDE_NOD, STYLE_URBANIST, MEM_GENERAL,
			  "Siege column advancing. Every wall you built will become your tomb." },
			{ 415, EV_MAJOR_WAVE, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Peace through power! Our warbands are at your gates!" },
			{ 416, EV_MAJOR_WAVE, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Kane's will be done! Purge the unbelievers from this sector!" },

			// -----------------------------------------------------------------
			// EV_UNDER_ATTACK
			// -----------------------------------------------------------------
			{ 501, EV_UNDER_ATTACK, SIDE_GDI, STYLE_BALANCED, MEM_GENERAL,
			  "Contact on the perimeter! Diverting reserve units to intercept." },
			{ 502, EV_UNDER_ATTACK, SIDE_GDI, STYLE_RUSHER, MEM_GENERAL,
			  "You've got nerve hitting my base while my column is out. Enjoy the counterattack." },
			{ 503, EV_UNDER_ATTACK, SIDE_GDI, STYLE_TURTLE, MEM_GENERAL,
			  "Is that all? My repair bays and turrets will eat that push alive." },
			{ 504, EV_UNDER_ATTACK, SIDE_GDI, STYLE_GUERRILLA, MEM_GENERAL,
			  "Cute raid. Keep looking at my front gate while I hit your backline." },
			{ 505, EV_UNDER_ATTACK, SIDE_GDI, STYLE_STEAMROLLER, MEM_GENERAL,
			  "Scratch the paint if you want—my factories are already turning out replacements." },
			{ 506, EV_UNDER_ATTACK, SIDE_GDI, STYLE_URBANIST, MEM_GENERAL,
			  "Breach in the outer grid! Closing kill-zones now." },
			{ 507, EV_UNDER_ATTACK, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Base under fire! All defensive batteries, engage at will!" },
			{ 508, EV_UNDER_ATTACK, SIDE_NOD, STYLE_BALANCED, MEM_GENERAL,
			  "You dare strike the Temple's ground? You will pay tenfold in blood!" },
			{ 509, EV_UNDER_ATTACK, SIDE_NOD, STYLE_RUSHER, MEM_GENERAL,
			  "Biting at my heels won't save your own crumbling base!" },
			{ 510, EV_UNDER_ATTACK, SIDE_NOD, STYLE_TURTLE, MEM_GENERAL,
			  "Throw more bodies at my Obelisks! The Brotherhood welcomes your sacrifice." },
			{ 511, EV_UNDER_ATTACK, SIDE_NOD, STYLE_GUERRILLA, MEM_GENERAL,
			  "You found one outpost, infidel. There are blades behind you already." },
			{ 512, EV_UNDER_ATTACK, SIDE_NOD, STYLE_STEAMROLLER, MEM_GENERAL,
			  "A minor scratch on the iron of Nod. Our wrath will be twice as heavy." },
			{ 513, EV_UNDER_ATTACK, SIDE_NOD, STYLE_URBANIST, MEM_GENERAL,
			  "You bleed on our pavement, GDI. Every corner here belongs to us." },
			{ 514, EV_UNDER_ATTACK, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Sound the alarm! Drive the trespassers out in Kane's name!" },

			// -----------------------------------------------------------------
			// EV_SPECIAL_WEAPON
			// -----------------------------------------------------------------
			{ 601, EV_SPECIAL_WEAPON, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Ion Cannon / support uplink firing! Clear the target zone!" },
			{ 602, EV_SPECIAL_WEAPON, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Special ordinance away. Let's see your armour shrug off orbital fire." },
			{ 603, EV_SPECIAL_WEAPON, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "EMP / Firestorm grid cycling hot. Watch your step, commander." },
			{ 604, EV_SPECIAL_WEAPON, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "High-command support authorized. Lighting up your grid coordinates now." },
			{ 605, EV_SPECIAL_WEAPON, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Orbital strike package released. Say goodbye to that formation." },
			{ 606, EV_SPECIAL_WEAPON, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Tactical support online. Keep your head down!" },
			{ 607, EV_SPECIAL_WEAPON, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Targeting uplink confirmed—delivering GDI's finest hardware." },
			{ 608, EV_SPECIAL_WEAPON, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "The sky opens in Kane's name! Witness the wrath of the Brotherhood!" },
			{ 609, EV_SPECIAL_WEAPON, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Cluster warheads and subterranean fury—nowhere on this map is safe!" },
			{ 610, EV_SPECIAL_WEAPON, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Temple uplink armed! Pray to whatever you believe in, commander." },
			{ 611, EV_SPECIAL_WEAPON, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Unleashing Brotherhood special ordinance. Burn in sacred fire!" },
			{ 612, EV_SPECIAL_WEAPON, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "From orbit or beneath the soil, Nod's judgment is inescapable." },
			{ 613, EV_SPECIAL_WEAPON, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Feel the sting of true power! Your defences mean nothing!" },
			{ 614, EV_SPECIAL_WEAPON, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Special strike launched. Watch your precious base turn to glass." },

			// -----------------------------------------------------------------
			// EV_REBUILD_YARD
			// -----------------------------------------------------------------
			{ 701, EV_REBUILD_YARD, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "You took out my Construction Yard, but I'm not out of this fight yet." },
			{ 702, EV_REBUILD_YARD, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Deploying backup MCV. It takes more than that to break GDI command." },
			{ 703, EV_REBUILD_YARD, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "No yard, no retreat—every unit left is coming straight for you!" },
			{ 704, EV_REBUILD_YARD, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Re-establishing forward command. You should have finished the job." },
			{ 705, EV_REBUILD_YARD, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "All remaining assets, weapons hot! We go down swinging if we have to!" },
			{ 706, EV_REBUILD_YARD, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Backup MCV rolling. This sector isn't yours yet." },
			{ 707, EV_REBUILD_YARD, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "You think destroying one yard ends the Brotherhood? We rise again!" },
			{ 708, EV_REBUILD_YARD, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "A new MCV rides forth! You cannot kill an idea!" },
			{ 709, EV_REBUILD_YARD, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "No walls left? Then every remaining warrior marches to glory!" },
			{ 710, EV_REBUILD_YARD, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "From the ashes of our yard, Kane's vengeance burns brighter!" },
			{ 711, EV_REBUILD_YARD, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "All-out assault ordered! If we fall, we drag you into the Tiberium!" },
			{ 712, EV_REBUILD_YARD, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Rebuilding command! Your celebration is premature, infidel." },

			// -----------------------------------------------------------------
			// EV_DEFEAT
			// -----------------------------------------------------------------
			{ 801, EV_DEFEAT, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Command uplink failing... Well fought, commander. Sector is yours." },
			{ 802, EV_DEFEAT, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Base lost. Pulling surviving telemetry—we'll remember this one." },
			{ 803, EV_DEFEAT, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "You outmaneuvered us today. Enjoy the victory while you hold it." },
			{ 804, EV_DEFEAT, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "EVA, log the engagement and shut down the beacon. Good match." },
			{ 805, EV_DEFEAT, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Perimeter collapsed. You earned this sector, commander." },
			{ 806, EV_DEFEAT, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Signing off. Don't expect it to be this easy next time." },
			{ 807, EV_DEFEAT, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "This battle is yours, but Kane's vision cannot be extinguished!" },
			{ 808, EV_DEFEAT, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "The Temple falls... yet the Brotherhood endures in every shadow." },
			{ 809, EV_DEFEAT, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Curse your iron, commander! We will rise from the Tiberium again!" },
			{ 810, EV_DEFEAT, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "A temporary setback. The faithful never truly surrender." },
			{ 811, EV_DEFEAT, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "You have won dust and ash. Remember our name when the crystal spreads." },
			{ 812, EV_DEFEAT, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Uplink severed... Kane will hear of your defiance." },

			// -----------------------------------------------------------------
			// EV_VICTORY
			// -----------------------------------------------------------------
			{ 901, EV_VICTORY, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Sector secured. Stand down, commander—this field belongs to GDI." },
			{ 902, EV_VICTORY, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Enemy command neutralized. Textbook execution, start to finish." },
			{ 903, EV_VICTORY, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Your line broke right where we expected. Better luck next engagement." },
			{ 904, EV_VICTORY, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Containment restored. Returning satellite telemetry to orbital command." },
			{ 905, EV_VICTORY, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "Clean sweep. You put up a fight, but GDI firepower carried the day." },
			{ 906, EV_VICTORY, SIDE_GDI, STYLE_ANY, MEM_GENERAL,
			  "All hostile signatures cleared. Area is safe for Tiberium harvesting." },
			{ 907, EV_VICTORY, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Peace through power! Another unbeliever swept from the promised land!" },
			{ 908, EV_VICTORY, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Kane lives in victory! Your fortress is nothing but smoking rubble!" },
			{ 909, EV_VICTORY, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Kneel before the Brotherhood! Your tactics were dust before our faith." },
			{ 910, EV_VICTORY, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "The crystal claims what you could not hold. Glory to Nod!" },
			{ 911, EV_VICTORY, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Your command is ash. Let the survivors tell of the Brotherhood's might!" },
			{ 912, EV_VICTORY, SIDE_NOD, STYLE_ANY, MEM_GENERAL,
			  "Total triumph! This sector now answers to Kane alone." }
		};
		out_count = sizeof(kBank) / sizeof(kBank[0]);
		return(kBank);
	}

	inline bool Was_Used_Recently(std::vector<int> const & history, int line_id, size_t window)
	{
		size_t const start = (window > 0 && history.size() > window) ? (history.size() - window) : 0;
		for (size_t i = start; i < history.size(); i++) {
			if (history[i] == line_id) {
				return(true);
			}
		}
		return(false);
	}

	inline char const * Pick_Line(
		MatchState & state,
		Values const & values,
		int frame,
		int house_slot,
		unsigned side_bit,
		unsigned style_bit,
		Event ev,
		MemoryHint mem_hint = MEM_GENERAL,
		bool bypass_cooldown = false)
	{
		if (!values.Enabled || house_slot < 0 || house_slot >= HOUSE_SLOTS) {
			return(nullptr);
		}
		if (!bypass_cooldown && state.HouseCount[house_slot] >= values.MaxPerHouse) {
			return(nullptr);
		}
		if (!bypass_cooldown) {
			if (frame - state.LastHouseFrame[house_slot] < values.CooldownFrames) {
				return(nullptr);
			}
			if (frame - state.LastGlobalFrame < values.GlobalGap) {
				return(nullptr);
			}
		}

		size_t count = 0;
		Line const * bank = Bank(count);
		std::vector<Line const *> pool;
		std::vector<Line const *> fallback_pool;

		for (size_t i = 0; i < count; i++) {
			Line const & entry = bank[i];
			if (entry.Ev != ev) {
				continue;
			}
			if ((entry.SideMask & side_bit) == 0 || (entry.StyleMask & style_bit) == 0) {
				continue;
			}
			if (ev == EV_OPENING_MEMORY && entry.MemHint != mem_hint && entry.MemHint != MEM_GENERAL) {
				continue;
			}
			if (!Was_Used_Recently(state.RecentLineIds, entry.Id, 0)) {
				pool.push_back(&entry);
			} else if (!Was_Used_Recently(state.RecentLineIds, entry.Id, 16)) {
				fallback_pool.push_back(&entry);
			}
		}

		// If a specific MemHint had no unused lines, widen to MEM_GENERAL for EV_OPENING_MEMORY.
		if (pool.empty() && ev == EV_OPENING_MEMORY && mem_hint != MEM_GENERAL) {
			for (size_t i = 0; i < count; i++) {
				Line const & entry = bank[i];
				if (entry.Ev == EV_OPENING_MEMORY && (entry.SideMask & side_bit) != 0 && entry.MemHint == MEM_GENERAL) {
					if (!Was_Used_Recently(state.RecentLineIds, entry.Id, 0)) {
						pool.push_back(&entry);
					}
				}
			}
		}

		if (pool.empty()) {
			pool.swap(fallback_pool);
		}
		if (pool.empty()) {
			for (size_t i = 0; i < count; i++) {
				Line const & entry = bank[i];
				if (entry.Ev == ev && (entry.SideMask & side_bit) != 0 && (entry.StyleMask & style_bit) != 0) {
					pool.push_back(&entry);
				}
			}
		}
		if (pool.empty()) {
			return(nullptr);
		}

		uint32_t const seed =
			((uint32_t)frame * 2654435761u)
			^ ((uint32_t)(house_slot + 1) * 2246822519u)
			^ ((uint32_t)(ev + 1) * 3266489917u)
			^ ((uint32_t)(state.RecentLineIds.size() + 1) * 668265263u);
		Line const * chosen = pool[seed % pool.size()];

		state.LastGlobalFrame = frame;
		state.LastHouseFrame[house_slot] = frame;
		state.HouseCount[house_slot]++;
		state.RecentLineIds.push_back(chosen->Id);
		return(chosen->Text);
	}
}
