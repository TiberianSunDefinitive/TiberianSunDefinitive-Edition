/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/***************************************************************************
 **   C O N F I D E N T I A L --- W E S T W O O D    S T U D I O S        **
 ***************************************************************************
 *                                                                         *
 *                 Project Name : Westwood Library                         *
 *                                                                         *
 *                    File Name : SOUND.H                                  *
 *                                                                         *
 *                   Programmer : Joe L. Bostic                            *
 *                                                                         *
 *                   Start Date : September 1, 1993                        *
 *                                                                         *
 *                  Last Update : September 1, 1993   [JLB]                *
 *                                                                         *
 *-------------------------------------------------------------------------*
 * Functions:                                                              *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

//#define	HMI_DRIVER	TRUE
#include "dsound.h"
#include "soscomp.h"

/*
**	Maximum number of sound effects that may run at once.
**	 Note: MUTEX_COUNT = 1 + MAX_SFX must remain <= MAXIMUM_WAIT_OBJECTS (64).
*/
#define	MAX_SFX		32

/*
**	Size of secondary DirectSound ring buffer (128 KB gives ~743 ms at 44.1 kHz 16-bit stereo).
*/
#define	SECONDARY_BUFFER_SIZE		(1024*128)
