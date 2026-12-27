/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "swizzle.h"

#include "dbgprint.h"

#include <algorithm>


SwizzleManagerClass Swizzler;


/// <summary>
/// Reduces a source path to the file name alone.
/// The source location a request carries is the path the compiler was given, which is
/// long enough to bury the rest of the report.
/// </summary>
/// <param name="path">The path to trim, which may be NULL.</param>
/// <returns>Returns with the file name, or a placeholder if there is no path.</returns>
static char const * Base_Name(char const * path)
{
	if (path == NULL) {
		return("<unknown>");
	}

	char const * name = path;
	for (char const * ptr = path; *ptr != '\0'; ptr++) {
		if (*ptr == '\\' || *ptr == '/') {
			name = ptr + 1;
		}
	}
	return(name);
}


/// <summary>
/// Constructor for the pointer swizzle manager.
/// The request and pointer tables are given generous room up front, since a save game
/// hands the swizzler thousands of pointers in a single pass.
/// </summary>
SwizzleManagerClass::SwizzleManagerClass(void)
{
	RequestTable.reserve(1000);
	PointerTable.reserve(1000);
}


/// <summary>
/// Saves every pointer to an object that has no record of its own under a fixed identity.
/// </summary>
/// <param name="pointer">The object that pointers in the save may name.</param>
/// <param name="id">The identity to save those pointers under. It must be a value no address
/// can take, and the load must announce it through Here_I_Am.</param>
/// <remarks>The assignment is kept until it is made again with another identity.</remarks>
void SwizzleManagerClass::Assign_ID(void const * pointer, uintptr_t id)
{
	for (SwizzlePointerClass & fixed : FixedTable) {
		if (fixed.Pointer == pointer) {
			fixed.ID = id;
			return;
		}
	}
	FixedTable.emplace_back(id, (void *)pointer);
}


/// <summary>
/// Fetches the identity a pointer is saved under.
/// That is the address the object occupies, unless the object was assigned a fixed identity.
/// </summary>
/// <param name="pointer">The pointer being written, which may be null.</param>
/// <returns>Returns with the identity to write in the pointer's place, or zero for a null
/// pointer.</returns>
uintptr_t SwizzleManagerClass::ID_Of(void const * pointer) const
{
	for (SwizzlePointerClass const & fixed : FixedTable) {
		if (fixed.Pointer == pointer) {
			return(fixed.ID);
		}
	}
	return((uintptr_t)pointer);
}


/// <summary>
/// Registers a saved pointer to be resolved later.
/// The load code calls this routine for every pointer it reads back, since the value on
/// disk is a swizzle ID rather than an address. The request is remembered and the pointer
/// is cleared until the tables are resolved and the real address is known.
/// </summary>
/// <param name="pointer">Pointer to the pointer that needs resolving.</param>
/// <param name="ownertype">The type of the record being read, for the failure report.</param>
/// <param name="ownerid">The swizzle ID of the record being read.</param>
/// <param name="slottype">The type the pointer slot names.</param>
void SwizzleManagerClass::Swizzle(void ** pointer, char const * ownertype, uintptr_t ownerid, char const * slottype, char const * file, unsigned int line, SwizzleKindTest fits)
{
	if (pointer == NULL) {
		return;
	}

	uintptr_t id = (uintptr_t)(*pointer);
	if (id == 0) {
		return;
	}

	RequestTable.emplace_back(id, pointer, ownertype, ownerid, slottype, file, line, fits);

	*pointer = NULL;
}


/// <summary>
/// Announces the real address of a swizzle ID.
/// Objects call this routine as they are loaded, to say where they ended up. The requests
/// gathered by Swizzle are matched against these announcements when the tables are
/// resolved.
/// </summary>
/// <param name="id">The swizzle ID the object was saved under.</param>
/// <param name="pointer">The address the object now resides at.</param>
void SwizzleManagerClass::Here_I_Am(uintptr_t id, void * pointer, bool locomotor)
{
	PointerTable.emplace_back(id, pointer, locomotor);
}


/// <summary>
/// Writes the announced address into every pointer registered by Swizzle, then empties both
/// tables.
/// </summary>
/// <remarks>A request whose ID nobody announced is logged and its pointer stays null. The
/// requests that did match are still written, so on failure the caller has a partly built
/// game, as after a failed record.</remarks>
/// <returns>bool; Was every request matched?</returns>
bool SwizzleManagerClass::Resolve(void)
{
	if (RequestTable.empty()) {
		Discard();
		return(true);
	}

	std::sort(PointerTable.begin(), PointerTable.end(),
		[](SwizzlePointerClass const & left, SwizzlePointerClass const & right) { return(left.ID < right.ID); });

	/*
	 * An ID announced twice means two objects claim one identity, or one record was read
	 * twice. The requests for it are about to be answered with whichever arrival sorted
	 * first, so say so.
	 */
	for (unsigned int index = 1; index < PointerTable.size(); index++) {
		if (PointerTable[index].ID == PointerTable[index - 1].ID) {
			DebugString("SWIZZLE: ID %08IX was announced twice, at %p and at %p.\n",
				PointerTable[index].ID, PointerTable[index - 1].Pointer, PointerTable[index].Pointer);
		}
	}

	int orphans = 0;

	for (SwizzleRequestClass const & request : RequestTable) {

		auto entry = std::lower_bound(PointerTable.begin(), PointerTable.end(), request.ID,
			[](SwizzlePointerClass const & left, uintptr_t id) { return(left.ID < id); });

		if (entry != PointerTable.end() && entry->ID == request.ID
			&& (request.Fits == NULL || request.Fits(entry->Pointer, entry->IsLocomotor))) {
			*(uintptr_t *)request.Pointer = (uintptr_t)entry->Pointer;
			continue;
		}

		DebugString("SWIZZLE: Nothing of the kind announced ID %08IX, wanted by a %s slot in %s record %08IX, serialized at %s(%u).\n",
			request.ID,
			request.SlotType != NULL ? request.SlotType : "<unknown>",
			request.OwnerType != NULL ? request.OwnerType : "<unknown>",
			request.OwnerID,
			Base_Name(request.File),
			request.Line);

		orphans++;
	}

	if (orphans > 0) {
		DebugString("SWIZZLE: %d pointer(s) could not be remapped.\n", orphans);
	}

	Discard();
	return(orphans == 0);
}


/// <summary>
/// Throws away every pending request and announcement.
/// The load code calls this routine before it starts reading, so that whatever a load that
/// gave up partway through left behind cannot be resolved into the game that follows it.
/// </summary>
void SwizzleManagerClass::Discard(void)
{
	RequestTable.clear();
	PointerTable.clear();
}
