/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * miniaudio (public domain / MIT-0, by David Reid) is compiled here, in its own C
 * translation unit, so that its implementation never sees the engine's headers or their
 * allocation macros. The feature selection (WAV decoding including ADPCM, WASAPI output,
 * no encoding or generators) comes from the MA_* definitions in code/CMakeLists.txt.
 ******************************************************************************/

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
