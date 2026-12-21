/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "wheel.h"


/*
 * Motorcycle locomotion (CLSID_MotorcycleLocomotion): WheeledLocomotionClass car mode for a
 * two-wheeler. A motorcycle never backs up, so it takes no reverse hooks, three-point turns or
 * automatic reverses, and a player reverse order does not apply to it. It turns round by pivoting
 * about its front wheel in the stock turn time. Its hull leans into turns as it is drawn.
 * Shares the exact serialized state layout of DriveLocomotionClass.
 */
class MotorcycleLocomotionClass : public WheeledLocomotionClass
{
		typedef WheeledLocomotionClass BASECLASS;

	public:
		MotorcycleLocomotionClass(void) = default;
		virtual ~MotorcycleLocomotionClass(void) override = default;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;

	protected:
		virtual bool Can_Back_And_Fill(void) const override;
		virtual int Pivot_Radius(void) const override;
};
