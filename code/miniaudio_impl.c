/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * miniaudio (public domain / MIT-0, by David Reid) and stb_vorbis (public domain, by Sean
 * Barrett) are compiled here, in their own C translation unit, so that neither implementation
 * ever sees the engine's headers or their allocation macros. The feature selection (WAV
 * including ADPCM, FLAC, OGG Vorbis, WASAPI output, no encoding or generators) comes from the
 * MA_* definitions in code/CMakeLists.txt.
 ******************************************************************************/

#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
