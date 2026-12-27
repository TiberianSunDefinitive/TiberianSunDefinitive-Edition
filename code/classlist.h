/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "ilocos.h"
#include "isun.h"

/*
 * The identifiers of the classes registered at startup. A saved game and the rules name
 * these and no others.
 */
namespace ClassList
{
	void Add(CLSID const & id, bool locomotor);
	void Clear(void);
	bool Contains(CLSID const & id);
	bool Contains_Locomotor(CLSID const & id);
}

HRESULT Load_Object(IStream * stream, REFIID iid, LPVOID * object, CLSID const & expected = CLSID_NULL);
ILocomotionPtr Create_Locomotor(CLSID const & id);
