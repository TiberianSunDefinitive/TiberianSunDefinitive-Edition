/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#define INCLUDE_COM
#include "always.h"

#include "motorcycle.h"

#include "ilocos.h"


namespace
{
	// A motorcycle whips its tail round on a wider front-wheel powerslide radius than a car's front axle pivot.
	constexpr int BIKE_PIVOT_RADIUS = 44;
}


HRESULT STDMETHODCALLTYPE MotorcycleLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) {
		return(E_POINTER);
	}

	*retval = CLSID_MotorcycleLocomotion;
	return(S_OK);
}


bool MotorcycleLocomotionClass::Can_Back_And_Fill(void) const
{
	return(false);
}


int MotorcycleLocomotionClass::Pivot_Radius(void) const
{
	return(BIKE_PIVOT_RADIUS);
}
