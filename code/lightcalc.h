/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

void Adjust_Tile_RGB(int & intensity, int & light, int & r, int & g, int & b);
void Clamp_Tile_RGB(int & red, int & green, int & blue);

/*
 * Modernized color temperature and dynamic weather illumination helpers.
 */
void Color_Temperature_To_RGB(float kelvin, float & r, float & g, float & b);
void Calculate_Weather_Illumination(int weather_type, float base_ambient, float & out_ambient, float & out_r, float & out_g, float & out_b, unsigned long frame, float lightning_flash);
