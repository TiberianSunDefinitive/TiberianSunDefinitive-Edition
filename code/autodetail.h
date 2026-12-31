/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <array>

/*
 * What World supersampling = Auto gives up when the graphics card does not get done in time, and when it takes it back.
 * Presentation only; free of the engine, so that a small program can check it.
 *
 * The steps, each beginning where the one before it ends: 0 all of it; 1 the scene passes (lights, weather, shroud) at
 * one pixel per map pixel, as [Video] SceneDensity=Map draws them; then the battlefield itself at half its pixels and at
 * half of those, down to one per map pixel. The scene comes first, for its passes follow the battlefield's density and
 * would have nothing left to give after it.
 *
 * Each density Auto chose for a camera zoom has a step of its own, so a zoom that is dear does not blur the others.
 */
class AutoDetail
{
	public:
		static constexpr double WINDOW = 1.0;		// Seconds over which the graphics time is taken together.
		static constexpr double REST = 0.25;		// The first pictures after a change are not counted.
		static constexpr double TIGHT = 0.95;		// The share of a picture's time the graphics card may take,
		static constexpr double EASY = 0.5;			// and the one under which more is tried,
		static constexpr double WAIT = 10.0;		// once it has held for so many seconds.
		static constexpr double WAIT_MOST = 160.0;	// Doubled up to this each time that more turns out to be too much again.
		static constexpr double PICTURE_MS = 1000.0 / 60.0;	// A display faster than this costs no detail.

		static constexpr int Steps(int density)
		{
			int steps = (density > 1) ? 1 : 0;
			for (; density > 1; density /= 2) steps++;
			return steps;
		}

		// The battlefield's pixels per map pixel at a step.
		static constexpr int Density_At(int density, int step)
		{
			for (; step > 1 && density > 1; step--) density /= 2;
			return density;
		}

		int Step(void) const { return Slots[Slot].Step; }
		int Density(int density) const { return !IsOn ? density : Density_At(density, Slots[Index(density)].Step); }
		bool Is_Scene_Plain(void) const { return IsOn && Slots[Slot].Step > 0; }

		// The density for the picture being drawn, and whether it is Auto's: one the player fixed is left as it is.
		void Choose(int density, bool is_auto = true)
		{
			IsOn = is_auto;
			if (Index(density) != Slot) {
				Slot = Index(density);
				Restart();
			}
		}

		// Once a picture, before it is drawn. True: this picture is drawn with another step than the last one.
		bool Tick(double seconds, double graphics_ms, double picture_ms, bool may_change)
		{
			State & slot = Slots[Slot];
			slot.Age += seconds;
			Since += seconds;
			if (!IsOn || graphics_ms <= 0.0 || Since < REST) return false;
			double const budget = std::max(picture_ms, PICTURE_MS);
			Sum += graphics_ms;
			Late += (graphics_ms > budget * TIGHT) ? 1 : 0;
			Count++;
			if (Since < REST + WINDOW) return false;

			Easy = (Sum / Count < budget * EASY) ? Easy + (Since - REST) : 0.0;
			// One long picture (a load) is no reason; most of them are.
			bool const less = 2 * Late > Count && slot.Step < Steps(Slot);
			bool const more = slot.Step > 0 && Easy >= slot.Wait;
			Since = REST;
			Sum = 0.0;
			Count = 0;
			Late = 0;
			if (!may_change || (!less && !more)) return false;

			if (less) {
				slot.Wait = (slot.WasRaised && slot.Age < WAIT) ? std::min(slot.Wait * 2.0, WAIT_MOST) : slot.Wait;
				slot.Step++;
			} else {
				slot.Step--;
				// Restoring the scene means a whole screen of world pixels ran below half budget
				// for the recovery window. Let a coarser stop left at reduced world density try
				// one step too. Keep its scene at map density and respect its own retry delay.
				if (slot.Step == 0) {
					for (int i = 2; i < Slot; ++i) {
						State & away = Slots[i];
						if (away.Step > 1 && Easy >= away.Wait) {
							away.Step--;
							away.WasRaised = true;
							away.Age = 0.0;
						}
					}
				}
			}
			slot.WasRaised = more;
			slot.Age = 0.0;
			Restart();
			return true;
		}

	private:
		struct State
		{
			int Step = 0;
			double Wait = WAIT;
			double Age = 0.0;
			bool WasRaised = false;
		};

		static constexpr int MOST = 4;
		static constexpr int Index(int density) { return std::clamp(density, 1, MOST); }

		void Restart(void)
		{
			Since = 0.0;
			Sum = 0.0;
			Count = 0;
			Late = 0;
			Easy = 0.0;
		}

		std::array<State, MOST + 1> Slots{};
		int Slot = 1;
		bool IsOn = false;
		int Count = 0;
		int Late = 0;
		double Since = 0.0;
		double Sum = 0.0;
		double Easy = 0.0;
};

// The one of the battlefield (observerzoom.cpp steps it, gputerrain.cpp and bgfxbackend.cpp ask it).
inline AutoDetail WorldDetail;
