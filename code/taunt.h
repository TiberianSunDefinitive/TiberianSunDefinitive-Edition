/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "keyboard.h"

#include <string>
#include <vector>

class CommandClass;
class HouseClass;


/*
 * Multiplayer voice taunts, after Red Alert 2. A taunt is a real EVA (GDI) or CABAL (Nod)
 * voice line, chosen from a table, that every player in the match hears and sees. They work
 * in skirmish and network games and never in the campaign; an observer cannot taunt.
 *
 * The table is Taunts\TAUNTS.INI, with a [GDI] and a [NOD] section of "n=category,file,text"
 * lines; the recordings are the PCM WAV files beside it (16 bit, 22050 Hz, mono). Any number
 * of taunts per side up to 255 may be listed. The number of a taunt is its place in the list,
 * so every machine in a match must carry the same table and files. A line may end in
 * "|label|icon", what the taunt's slot in the arch shows ("|Defeat|skull", tauntline.h and
 * hudicon.h); neither is part of the fingerprint. Commands "Taunt1" to "Taunt8" send the first eight
 * of the player's side; the taunt wheel (hud.cpp) reaches every one.
 *
 * A taunt travels as one event (EventClass::TAUNT) holding its number and a 16 bit
 * fingerprint of the sender's table, so it reaches every machine on the same frame and a
 * recording replays it. It changes nothing the game logic reads and is not part of the sync
 * checksum. Each machine looks up the sender's side, shows "[EVA] words" or "[CABAL] words"
 * in the sender's colour and plays the file at the sound effects volume. A machine whose
 * table differs shows only "[EVA] voice taunt" and stays silent; a missing file gives the
 * words alone.
 *
 * Mute   SUN.INI [Options] Taunts=no hides and silences other players' taunts.
 *
 * A player may send one taunt every TAUNT_INTERVAL_MS; a machine also drops taunts that
 * arrive from one house faster than TAUNT_MIN_FRAMES apart.
 */
int const TAUNT_COUNT = 8;
unsigned const TAUNT_INTERVAL_MS = 5000;
int const TAUNT_MIN_FRAMES = 30;

/*
 * The command object for one taunt (0 to TAUNT_COUNT - 1), made once for the command list.
 */
CommandClass const * Taunt_Create_Command(int index);

/*
 * Sends a taunt from the local player, if taunts are allowed here and the player's last one
 * is far enough back. This is what the commands run.
 */
void Taunt_Send(int index);

/*
 * How many voice taunts a side has in the table: nod false is GDI (EVA), true is Nod (CABAL).
 * Zero when the table is not installed. Taunt_Text, Taunt_Category and Taunt_Send accept
 * numbers 0 to Taunt_Count(local side) - 1, not only TAUNT_COUNT.
 */
int Taunt_Count(bool nod);

/*
 * For the menus: plays a random voice line of the side's whole set on this machine only, never
 * the one before. Returns true when a line was started. Bound to the EVA and CABAL logos.
 */
bool Taunt_Play_Random_Voice(bool nod);
// Preview the announcer at the selected voice level (0 to 1), independent of the effects slider.
bool Taunt_Play_Random_Voice(bool nod, float volume);

/*
 * For the options screen: the file of a random voice line of the side. False without a table.
 */
bool Taunt_Voice_File(bool nod, std::string & path);

/*
 * The category of taunt number index for the local player's side: gloat, mock, threat, demand.
 */
void Taunt_Category(int index, char * buffer, int size);

/*
 * For the taunt wheel (hud.cpp). Taunt_Available: may the local player taunt now? Taunt_Text:
 * the words of taunt number index for the local player's side; Taunt_Tag: its short label
 * and, after a '|', the name of its icon, empty for none. Taunt_Local_Is_Nod: does the local player use the Nod
 * (CABAL) lines, which are the ones Taunt_Send sends? Taunt_Cooldown_Ms: how long until the
 * next taunt may be sent, 0 if one may. Taunt_Is_Muted / Taunt_Set_Muted: other players'
 * taunts hidden and silenced, as SUN.INI [Options] Taunts=no; setting it also writes the file.
 */
bool Taunt_Available(void);
void Taunt_Text(int index, char * buffer, int size);
void Taunt_Tag(int index, char * buffer, int size);
bool Taunt_Local_Is_Nod(void);

/*
 * Reads a PCM WAV (8 or 16 bit, mono or stereo) or a game AUD from the game folder or a mix
 * into a sample Audio.Play_Sample takes. Returns false when the file is missing or unusable.
 */
bool Taunt_Read_Sound(char const * name, std::vector<unsigned char> & sample);
unsigned Taunt_Cooldown_Ms(void);
bool Taunt_Is_Muted(void);
void Taunt_Set_Muted(bool muted);

/*
 * Offered each key ahead of the message system: a key bound to a taunt command sends the
 * taunt there, so that the function keys the network game also uses to open a line to one
 * player do not swallow it. Returns true when the key was a taunt key in a match that allows
 * taunts.
 */
bool Taunt_Keyboard(KeyNumType input);

/*
 * Carries out a taunt event: shows the line and plays the sound on this machine. Called from
 * EventClass::Execute on every machine once the event's house has been checked.
 */
void Taunt_Execute_Event(HouseClass const * house, int value);

/*
 * Clears per-match send cooldown and per-house receive throttle state.
 */
void Taunt_Clear(void);
