/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "ionradio.h"

#include "globals.h"
#include "goptions.h"
#include "ion.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>

#include <mmsystem.h>

static float const ION_RADIO_RISE_SECONDS = 5.0f;		// No storm to a full one ...
static float const ION_RADIO_FALL_SECONDS = 8.0f;		// ... and back.
static unsigned int const ION_RADIO_CRACKLE_MS = 450;	// Crackle after a lightning flash.
static std::atomic<float> _CrackleShare{1.0f};			// The storm's share of an ion storm's crackle (Crackle_Peak).


// A regular storm's crackle peaks at its share of an ion storm's at the same strength.
static float Crackle_Peak(float intensity, float share)
{
	return share * std::min(1.0f, 0.4f + std::max(intensity, 0.0f) / share);
}


void Ion_Radio_Game_Level(float & intensity, float & crackle)
{
	static std::mutex lock;
	static float ease = 0.0f;
	static unsigned int last = 0;
	static int seen_flash = 0;
	static bool seen_any = false;
	static unsigned int flash_at = 0;
	static bool flashed = false;
	static float held_share = 1.0f;
	std::lock_guard<std::mutex> guard(lock);

	unsigned int const now = static_cast<unsigned int>(timeGetTime());
	float const dt = (last != 0) ? std::clamp(static_cast<float>(static_cast<int>(now - last)) / 1000.0f, 0.0f, 30.0f) : 0.0f;
	last = now;

	bool const on = Options.IsIonStormRadio && GameActive && ScenarioActive && Scen != NULL && !ScenarioInit;
	float target = 0.0f;
	float share = 1.0f;
	if (on) {
		// The sim storm counts on its own because snow maps keep the weather's ion level at zero.
		target = std::clamp(static_cast<float>(IonStormClass::Weather_Ion_Level()) / 1024.0f, 0.0f, 1.0f);
		if (IonStormClass::Is_Ion_Storm_Active()) {
			target = 1.0f;
		}
		int const regular = IonStormClass::Weather_Storm_Level();
		if (!(target > 0.0f) && regular > 0) {
			share = IonStormClass::STORM_INTERFERENCE;
			target = share * std::clamp(static_cast<float>(regular) / 1024.0f, 0.0f, 1.0f);
		}
	}
	// The fade after a storm keeps that storm's share.
	if (!on || target > 0.0f) {
		held_share = share;
	}
	share = held_share;
	_CrackleShare.store(share);
	if (!on) {
		ease = 0.0f;
	} else if (target > ease) {
		ease = std::min(target, ease + dt / ION_RADIO_RISE_SECONDS);
	} else {
		ease = std::max(target, ease - dt / ION_RADIO_FALL_SECONDS);
	}

	int const serial = IonStormClass::Weather_Flash_Serial();
	if (seen_any && serial != seen_flash && ease > 0.05f) {
		flash_at = now;
		flashed = true;
	}
	seen_flash = serial;
	seen_any = true;

	crackle = 0.0f;
	if (flashed && on) {
		unsigned int const age = now - flash_at;
		if (age < ION_RADIO_CRACKLE_MS) {
			float const u = 1.0f - static_cast<float>(age) / static_cast<float>(ION_RADIO_CRACKLE_MS);
			crackle = u * u * Crackle_Peak(ease, share);
		} else {
			flashed = false;
		}
	}
	intensity = ease;
}


float Ion_Radio_Crackle_After(float crackle, float intensity, int ms)
{
	float const peak = Crackle_Peak(intensity, _CrackleShare.load());
	if (!(crackle > 0.0f) || ms <= 0) {
		return std::max(crackle, 0.0f);
	}
	float const u = std::sqrt(std::min(crackle / peak, 1.0f)) - static_cast<float>(ms) / static_cast<float>(ION_RADIO_CRACKLE_MS);
	return u > 0.0f ? u * u * peak : 0.0f;
}


uint32_t Ion_Radio_Seed(uint32_t salt)
{
	static std::atomic<uint32_t> counter{0};
	uint32_t h = static_cast<uint32_t>(timeGetTime()) ^ (salt * 0x9E3779B9u) ^ (counter.fetch_add(1) * 0x85EBCA6Bu);
	h ^= h >> 16;
	h *= 0x7FEB352Du;
	h ^= h >> 15;
	return h != 0 ? h : 1u;
}
