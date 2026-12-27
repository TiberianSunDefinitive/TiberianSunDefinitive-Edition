/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

template<class T> class DynamicVectorClass;

class AlphaLightingRemapClass;

class AlphaLightingRemapInitClass
{
public:
	AlphaLightingRemapInitClass(void);
	~AlphaLightingRemapInitClass(void);
	AlphaLightingRemapClass *Init(int count, int red_tint = 1000, int green_tint = 1000, int blue_tint = 1000);
	void Deinit(AlphaLightingRemapClass *ptr);
};

class AlphaLightingRemapClass
{
public:
	AlphaLightingRemapClass(int count, int red_tint = 1000, int green_tint = 1000, int blue_tint = 1000);
	~AlphaLightingRemapClass(void);

	unsigned short *Get_Table(int level)
	{
		int shade = level > 0 ? (level < 2000 ? level : 2000) : 0;		// Every level from 2000 up has the last row.
		shade = (261 * shade) >> 11;
		if (shade > 254) {
			shade = 254;
		}
		return(Buffer[shade]);
	}

	enum {
		BUFFER_SIZE = 256 * 256,
	};

	/*
	 * This is the remap lookup that the alpha blitters draw through. A row is picked by the
	 * lighting level in force and indexed by the alpha buffer value; the result is the shading
	 * band, already shifted into place to be combined with the pixel's color index.
	 */
	unsigned short Buffer[256][256];

	/*
	 * This is the number of shading bands the table was built for, and it doubles as the key
	 * the table is shared by -- a blitter asking for a band count already built is handed this
	 * table rather than a copy of its own.
	 */
	int Count;

	/*
	 * Color tint components this remap was generated with.
	 */
	int RedTint;
	int GreenTint;
	int BlueTint;

	/*
	 * This is the number of blitters currently drawing through this table. The table is large,
	 * so it is only thrown away once the last of them has let go.
	 */
	int RefCount;

	/*
	 * This is the list of every remap table built so far. It is searched whenever a blitter
	 * asks for one, so that tables covering the same band count are shared rather than copied.
	 */
	static DynamicVectorClass<AlphaLightingRemapClass *> AlphaLightingRemaps;
};

/*
 * Functions for blending colored lighting tints into the alpha lighting buffer.
 */
void Blend_Tint_Into_Alpha_Buffer(unsigned short * alpha_buffer, int pitch, int width, int height, int red_tint, int green_tint, int blue_tint, float intensity = 1.0f);
void Blend_Amber_Lighting_Buffer(unsigned short * alpha_buffer, int pitch, int width, int height, float pulse_intensity = 1.0f);
