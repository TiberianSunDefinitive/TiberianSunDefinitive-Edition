/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "win.h"

#include <stdint.h>
#include <vector>

// Is the object of the kind a pointer slot names? The flag says which of the two saved roots it has.
typedef bool (*SwizzleKindTest)(void * object, bool locomotor);


class SwizzlePointerClass
{
	public:
		SwizzlePointerClass(uintptr_t id = 0, void * pointer = NULL, bool locomotor = false) : ID(id), Pointer(pointer), IsLocomotor(locomotor) {}

	public:
		/*
		 * This is the swizzle ID the object announced itself under -- the address it
		 * occupied when the game was saved.
		 */
		uintptr_t ID;

		/*
		 * This is where the object was loaded to.
		 */
		void * Pointer;

		// Is it a locomotor, rather than an object of the game?
		bool IsLocomotor;
};


class SwizzleRequestClass
{
	public:
		SwizzleRequestClass(uintptr_t id = 0, void * pointer = NULL, char const * ownertype = NULL, uintptr_t ownerid = 0, char const * slottype = NULL, char const * file = NULL, unsigned int line = 0, SwizzleKindTest fits = NULL) :
			ID(id), Pointer(pointer), OwnerType(ownertype), OwnerID(ownerid), SlotType(slottype), File(file), Line(line), Fits(fits) {}

	public:
		/*
		 * This is the swizzle ID this request asks after, and the pointer that needs
		 * filling in once the object that ID names has announced where it landed.
		 */
		uintptr_t ID;
		void * Pointer;

		/*
		 * These describe where the request came from, for the report when nothing ever
		 * answers it: the record being read at the time, that record's own swizzle ID,
		 * the type of the pointer slot, and the line that serialized it. The strings are
		 * the static ones type identification and the source location hand out, so
		 * carrying them costs nothing.
		 */
		char const * OwnerType;
		uintptr_t OwnerID;
		char const * SlotType;
		char const * File;
		unsigned int Line;

		// The test for the kind the slot names, or NULL when any object will do.
		SwizzleKindTest Fits;
};


class SwizzleManagerClass
{
	public:
		SwizzleManagerClass(void);

		void Assign_ID(void const * pointer, uintptr_t id);
		uintptr_t ID_Of(void const * pointer) const;

		void Swizzle(void ** pointer, char const * ownertype = NULL, uintptr_t ownerid = 0, char const * slottype = NULL, char const * file = NULL, unsigned int line = 0, SwizzleKindTest fits = NULL);
		void Here_I_Am(uintptr_t id, void * pointer, bool locomotor = false);

		bool Resolve(void);
		void Discard(void);

	private:
		/*
		 * These are the pointers read back from the save file that still hold a swizzle ID
		 * instead of a real address. They stay in the order the file presented them, so a
		 * report of unanswered requests follows the shape of the save game.
		 */
		std::vector<SwizzleRequestClass> RequestTable;

		/*
		 * These are the addresses the loaded objects have announced themselves at. The
		 * table is sorted when the requests are resolved against it.
		 */
		std::vector<SwizzlePointerClass> PointerTable;

		/*
		 * These are the objects that have no record of their own in a save, and the fixed
		 * identity pointers to each are written under. They are few, and they are kept from
		 * one save or load to the next.
		 */
		std::vector<SwizzlePointerClass> FixedTable;
};


extern SwizzleManagerClass Swizzler;

template<class T>
inline void Swizzle_Here_I_Am(uintptr_t id, T * ptr)
{
	Swizzler.Here_I_Am(id, (void *)ptr);
}
