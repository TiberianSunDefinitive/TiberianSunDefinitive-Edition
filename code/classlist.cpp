/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "classlist.h"

#include "dbgprint.h"

#include <vector>

namespace {

struct EntryType {
	CLSID ID;
	bool IsLocomotor;
};

std::vector<EntryType> Entries;

int const NESTED_MAX = 16;


EntryType const * Find(CLSID const & id)
{
	for (EntryType const & entry : Entries) {
		if (entry.ID == id) {
			return(&entry);
		}
	}
	return(NULL);
}

}	// namespace


void ClassList::Add(CLSID const & id, bool locomotor)
{
	Entries.push_back({ id, locomotor });
}


void ClassList::Clear(void)
{
	Entries.clear();
}


bool ClassList::Contains(CLSID const & id)
{
	return(Find(id) != NULL);
}


bool ClassList::Contains_Locomotor(CLSID const & id)
{
	EntryType const * entry = Find(id);
	return(entry != NULL && entry->IsLocomotor);
}


/// <summary>
/// Reads back one object that OleSaveToStream wrote, as OleLoadFromStream does, but only of a
/// class the game registered.
/// </summary>
/// <param name="stream">The stream, placed at the object's class identifier.</param>
/// <param name="iid">The interface to hand back. ILocomotion accepts locomotors only.</param>
/// <param name="object">Receives the object with one reference for the caller, or null when the
/// result is a failure.</param>
/// <param name="expected">The one class accepted, or CLSID_NULL when any registered class will
/// do.</param>
/// <returns>Returns with the result OleLoadFromStream would give. An object that is not accepted
/// is never created.</returns>
HRESULT Load_Object(IStream * stream, REFIID iid, LPVOID * object, CLSID const & expected)
{
	static int _nested = 0;

	*object = NULL;

	CLSID id;
	HRESULT result = ReadClassStm(stream, &id);
	if (FAILED(result)) {
		return(result);
	}

	bool const registered = ClassList::Contains(id);
	bool const right_kind = (expected == CLSID_NULL || id == expected)
		&& (iid != IID_ILocomotion || ClassList::Contains_Locomotor(id));
	if (!registered || !right_kind) {
		wchar_t text[40];
		StringFromGUID2(id, text, ARRAY_SIZE(text));
		DebugString("Saved game: class %ls is not accepted here\n", text);
		return(registered ? E_NOINTERFACE : REGDB_E_CLASSNOTREG);
	}

	IUnknown * unknown = NULL;
	result = CoCreateInstance(id, NULL, CLSCTX_INPROC_SERVER, iid, (LPVOID *)&unknown);
	if (FAILED(result)) {
		return(result);
	}

	IPersistStream * persist = NULL;
	result = unknown->QueryInterface(IID_IPersistStream, (LPVOID *)&persist);
	if (SUCCEEDED(result)) {
		// A carried locomotor is read while its carrier is, so the calls nest.
		_nested++;
		result = (_nested <= NESTED_MAX) ? persist->Load(stream) : E_FAIL;
		_nested--;
		persist->Release();
	}

	if (FAILED(result)) {
		unknown->Release();
		return(result);
	}

	*object = unknown;
	return(result);
}


/// <summary>
/// Creates a locomotor of the class named.
/// </summary>
/// <returns>Returns with the locomotor, which is never null. An identifier that names none of the
/// game's locomotors gives the one a type has before its rules name any.</returns>
ILocomotionPtr Create_Locomotor(CLSID const & id)
{
	return(ILocomotionPtr(ClassList::Contains_Locomotor(id) ? id : CLSID_TeleportLocomotion, NULL, CLSCTX_INPROC_SERVER));
}
