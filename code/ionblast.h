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

template<class T> class DynamicVectorClass;
namespace LivePlay {class DetailSnapshot;}

class IonBlastClass
{
		friend class LivePlay::DetailSnapshot;

	public:
		IonBlastClass(Coord coord, int house = -1);
		~IonBlastClass(void);

		void AI(void);
		void Draw_It(void);

		static void One_Time(void);
		static void Update_All(void);
		static void Clear_All(void);
		static void Draw_All(void);

		// Read-only view of blast 'index' for the GPU effects layer: its landing point and age in frames.
		static bool Fetch_Render_State(int index, Coord & position, int & lifetime);

	private:
		/*
		 * This is the location the blast landed at. It is the center that the shockwave
		 * expands from as well as the point the damage and the explosion animations are
		 * applied at.
		 */
		Coord Position;

		/*
		 * This is the age of the blast in game frames. It doubles as the index of the
		 * precalculated shockwave surface for this frame, and when it reaches the last
		 * of them the wave has run its course and the blast deletes itself.
		 */
		int Lifetime;

		// HeapID of the house that fired the cannon, credited with its kills; -1 for none. Blasts
		// are not saved, so neither is this.
		int House;

	public:
		/*
		 * This is the list of every ion blast currently in progress. A blast adds itself
		 * as it is created and removes itself as it dies, so the game logic and the
		 * renderer have only to walk this list to look after them all.
		 */
		static DynamicVectorClass<IonBlastClass *> IonBlasts;
};
