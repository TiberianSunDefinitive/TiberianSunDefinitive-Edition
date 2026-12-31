/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


#pragma once


void Spawner_Request(void);
bool Spawner_Is_Requested(void);
bool Spawner_Is_Active(void);
bool Spawner_Is_Tunnelled(void);
bool Spawner_Prepare(bool & gameloaded);
int Spawner_Session_Identity(void);
void Spawner_Announce_Master(void);

// Takes over the link to the other players that the lobby hands to a "-SPAWN" launch, and keeps it
// alive while the match loads. Does nothing for a launch without one.
void Spawner_Take_Link(void);

/*
 * Benchmark harness switches, read from SPAWN.INI [Benchmark]. Both are off unless a launch
 * file asks for them, so a normal game never sees them.
 */
int Spawner_Benchmark_Frames(void);
bool Spawner_Frame_Checksum(void);

/*
 * [Benchmark] AIMode= and AIMode<N>= ("new" or "classic"; N is the seat's Multi number): the force for a computer seat the spawner made, or
 * AISeat::FORCE_NONE. Asked once when the seat's house is made; the house keeps the answer (HouseClass::AISeat).
 */
struct NodeNameType;
int Spawner_AI_Seat(NodeNameType const * seat);

/*
 * [Benchmark] Background=yes: an unattended test run that takes no focus, capture, cursor or hotkey,
 * ignores real input and opens no audio device. Read early (Spawner_Read_Background) so the window
 * and the audio start-up can honour it.
 */
bool Spawner_Background(void);
void Spawner_Read_Background(void);
bool Spawner_Audio_Log(void);
void Spawner_Background_Request_Quit(void);
bool Spawner_Background_Quit(void);
bool Spawner_Background_Wait_Expired(unsigned start_ms);

/*
 * Clock for render-only effects (light fades, lamp pulses, stealth ripple, message expiry, caret).
 * Normally the wall clock, exactly timeGetTime(). In frame-checksum mode it is game time, Frame
 * ticks in milliseconds, so two runs of one match draw the same pixels. Presentation only: nothing
 * the simulation reads may use it.
 */
unsigned Spawner_Render_Clock_Ms(void);

/*
 * Frame-checksum mode only: the easing step for a render-only fade, one game tick the first time a
 * new Frame is drawn and zero on a repeat draw of the same Frame. last_frame is the caller's own
 * memory of the Frame it last stepped for (start it at -1).
 */
float Spawner_Render_Step_Dt(int * last_frame);
