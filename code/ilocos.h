/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "iloco.h"

/// Names and comments from TLBs

EXTERN_C const IID LIBID_LocomotionLibrary;

EXTERN_C const CLSID CLSID_DriveLocomotion;
EXTERN_C const CLSID CLSID_WheeledLocomotion;
EXTERN_C const CLSID CLSID_MotorcycleLocomotion;
EXTERN_C const CLSID CLSID_HoverLocomotion;
EXTERN_C const CLSID CLSID_TunnelLocomotion;
EXTERN_C const CLSID CLSID_WalkLocomotion;
EXTERN_C const CLSID CLSID_BallisticLocomotion;
EXTERN_C const CLSID CLSID_FlyerLocomotion;
EXTERN_C const CLSID CLSID_TeleportLocomotion;
EXTERN_C const CLSID CLSID_MechLocomotion;
EXTERN_C const CLSID CLSID_JumpjetLocomotion;
EXTERN_C const CLSID CLSID_LevitateLocomotion;
EXTERN_C const CLSID CLSID_LeapLocomotion;
EXTERN_C const CLSID CLSID_KnockbackLocomotion;
EXTERN_C const CLSID CLSID_ShipLocomotion;
EXTERN_C const CLSID CLSID_RocketLocomotion;
EXTERN_C const CLSID CLSID_AirHarvLocomotion;

#ifdef __cplusplus
// The car-mode wheeled locomotors: Wheeled and its Motorcycle subclass.
inline bool Is_Wheeled_Locomotion(CLSID const & clsid)
{
	return(clsid == CLSID_WheeledLocomotion || clsid == CLSID_MotorcycleLocomotion);
}
#endif
