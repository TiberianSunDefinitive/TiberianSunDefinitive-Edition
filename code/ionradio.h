/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Ion storm radio interference on the voice and music buses (docs: modernization/docs/weather_audit.md,
// "Ion storm radio and jukebox"). The DSP stage touches nothing in the engine, so a test can link it alone.
// It is presentation only: its noise comes from the state's own generator, never the game's.

#pragma once

#include <cstdint>

enum IonRadioBusType {
	ION_RADIO_VOICE,		// Unit responses and chatter: the full effect.
	ION_RADIO_EVA,			// EVA or CABAL: the same, kept easier to follow.
	ION_RADIO_MUSIC			// The jukebox: thinning, warble, static and short gaps, no crushing.
};

// One running interference chain: one per sample voice or per mixed bus. Reset it when a new line starts.
struct IonRadioState
{
	uint32_t Rng = 0x2545F491u;
	float Low[2] = {};			// High-pass memory (the low part that is taken away).
	float LpA[2] = {};			// Two low-pass poles.
	float LpB[2] = {};
	float Hold[2] = {};			// Sample-and-hold value while garbled.
	int HoldLeft = 0;
	float Env = 0.0f;			// Signal envelope: noise only rides on a signal.
	float Gate = 1.0f;			// Smoothed dropout gain.
	float Phase = 0.0f;			// Warble phase, 0..1.
	float Line = 1.0f;			// This line's reception quality, 0.6 (good) .. 1.3 (poor).
	int LineLeft = 0;			// Frames until a mixed bus picks a new quality; 0 keeps one quality (one line).
	int BurstLeft = 0;			// Frames left of a static burst ...
	float BurstAmp = 0.0f;		// ... and its level.
	int DropLeft = 0;			// Frames left of a dropout.
	int GarbleLeft = 0;			// Frames left of a garble.

	void Reset(uint32_t seed);
};

// Processes interleaved samples in place. intensity is the storm, 0..1; crackle is a lightning crackle
// envelope, 0..1. With both at zero the samples are left exactly as they were. Channels above two are
// left untouched.
void Ion_Radio_Process(IonRadioState & state, IonRadioBusType bus, float * pcm, int frames, int channels, int rate, float intensity, float crackle);
void Ion_Radio_Process(IonRadioState & state, IonRadioBusType bus, short * pcm, int frames, int channels, int rate, float intensity, float crackle);

// The game's storm for the radio, eased in and out on the wall clock, and the crackle of a recent
// lightning strike. Zero when the option is off or no game is running. Safe on any audio thread
// (ionradiogame.cpp).
void Ion_Radio_Game_Level(float & intensity, float & crackle);

// What a crackle from Ion_Radio_Game_Level has fallen to after this many milliseconds.
float Ion_Radio_Crackle_After(float crackle, float intensity, int ms);

// A seed for a new line from the presentation clock and a caller's salt.
uint32_t Ion_Radio_Seed(uint32_t salt);
