$input v_worldPos, v_normal, v_texcoord0, v_texcoord1, v_color0

#include <bgfx_shader.sh>

// 3D perspective terrain, cliff skirts, and animated water fragment shader.
SAMPLER2DARRAY(s_fpsSheetCol, 0);
SAMPLER2DARRAY(s_fpsHdTile,   1);
SAMPLER2D(s_fpsTileAtlas,     2);
SAMPLER2D(s_fpsPalLut,        3);
SAMPLER2D(s_fpsWaterField,    4);
SAMPLER2D(s_fpsSunOcc,        5);
SAMPLER2D(s_fpsLatWide,       6);

//   u_fpsTerr[0]  = EyeWorld.xyz, TimeSec
//   u_fpsTerr[1]  = SunDirWorld.xyz, SunStrength
//   u_fpsTerr[2]  = SunRgb.xyz, Night
//   u_fpsTerr[3]  = FogColor.xyz, FogDensity
//   u_fpsTerr[4]  = FogStart, FogEnd, FieldInvSide, WaterFieldOn
//   u_fpsTerr[5]  = WaterShallowRgb.xyz, WaterOn
//   u_fpsTerr[6]  = WaterDeepRgb.xyz, SheetsOn
//   u_fpsTerr[7]  = HdOn, HdLayerCount, SheetDensity, SheetViewDensity
//   u_fpsTerr[8]  = LutInvW, LutInvH, AtlasInvW, AtlasInvH
//   u_fpsTerr[9]  = SunShadowOn, SunTan, SunPageScale, LutMidRow
//   u_fpsTerr[10] = SkyHorizonRgb.xyz, WindX
//   u_fpsTerr[11] = SkyZenithRgb.xyz, WindY
//   u_fpsTerr[12] = ClearLayer, SandLayer, RoughLayer, GreenLayer
//   u_fpsTerr[13] = CliffLayer, CrystalLayer, MoldLayer, LatWideOn
uniform vec4 u_fpsTerr[14];

float Fps_Hash(vec2 p)
{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float Fps_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * (3.0 - 2.0 * f);
	return mix(
		mix(Fps_Hash(i), Fps_Hash(i + vec2(1.0, 0.0)), u.x),
		mix(Fps_Hash(i + vec2(0.0, 1.0)), Fps_Hash(i + vec2(1.0, 1.0)), u.x),
		u.y
	);
}

// Samples a 48x24 HD tile slice from s_fpsHdTile at its exact uploaded mip level,
// clamping sub strictly inside [rim, size - rim] so it never bleeds into place.Map or neighbors.
vec4 Sample_Hd_Tile(vec2 base, vec2 sub)
{
	float density = max(u_fpsTerr[7].z, 1.0);
	float view_d = max(u_fpsTerr[7].w, 1.0);
	vec2 p = base * (density * (1.0 / 2048.0));
	vec2 q = floor(p);
	float page = q.x + q.y * 2.0 * density;
	if (u_fpsTerr[7].x < 0.5 || base.x < 0.0 || base.y < 0.0 || base.y >= 4095.5 || page >= u_fpsTerr[7].y - 0.5) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}
	float rim = 0.5 / view_d;
	vec2 clamped_sub = clamp(sub, vec2(rim, rim), vec2(48.0 - rim, 24.0 - rim));
	vec2 uv = (p - q) + clamped_sub * (density * (1.0 / 2048.0));
	float lod = log2(max(density / view_d, 1.0));
	return texture2DArrayLod(s_fpsHdTile, vec3(uv, page), lod);
}

vec3 Sample_Sheet_Layer(float layer, vec2 uv)
{
	return texture2DArray(s_fpsSheetCol, vec3(uv, max(layer, 0.0))).rgb;
}

vec3 Sample_Open_Ground_Sheet(float own_layer, vec2 uv, vec2 cell_pos)
{
	if (u_fpsTerr[6].w < 0.5) {
		return vec3(0.36, 0.34, 0.28);
	}
	vec3 col = Sample_Sheet_Layer(own_layer, uv);
	if (u_fpsTerr[13].w > 0.5) {
		// Smooth cross-family ground blending from s_latWide (rows 0..2N are fine coverage).
		vec2 wuv = vec2(cell_pos.x * u_fpsTerr[4].z, cell_pos.y * u_fpsTerr[4].z * (2.0 / 3.0));
		vec4 cov = texture2DLod(s_fpsLatWide, wuv, 0.0);
		float w_sand = cov.r;
		float w_rough = cov.g;
		float w_green = cov.b;
		float w_clear = clamp(1.0 - w_sand - w_rough - w_green, 0.0, 1.0);
		vec3 blend_col =
			Sample_Sheet_Layer(u_fpsTerr[12].x, uv) * w_clear +
			Sample_Sheet_Layer(u_fpsTerr[12].y, uv) * w_sand +
			Sample_Sheet_Layer(u_fpsTerr[12].z, uv) * w_rough +
			Sample_Sheet_Layer(u_fpsTerr[12].w, uv) * w_green;
		float sum_w = w_clear + w_sand + w_rough + w_green;
		if (sum_w > 0.1) {
			col = mix(col, blend_col / sum_w, 0.65);
		}
	}
	return col;
}

// Crisp 3-octave animated FPS water shared by open water cells and shoreline water pixels.
vec3 Shade_Fps_Water(vec3 world_pos, vec2 cell_pos, vec3 view_dir, vec3 sun_dir, vec3 sun_col, float night, float time_s, vec3 cell_light)
{
	vec2 wind = vec2(u_fpsTerr[10].w, u_fpsTerr[11].w);
	vec2 perp = vec2(-wind.y, wind.x);
	vec2 p0 = world_pos.xy * 0.14 + wind * (time_s * 0.55);
	vec2 p1 = world_pos.xy * 0.31 - perp * (time_s * 0.85) + vec2(4.7, 9.1);
	vec2 p2 = world_pos.xy * 0.68 + (wind + perp) * (time_s * 0.95) + vec2(13.3, 5.9);

	float h0 = Fps_Noise(p0) * 0.52 + Fps_Noise(p1) * 0.31 + Fps_Noise(p2) * 0.17;
	float hx = Fps_Noise(p0 + vec2(0.14, 0.0)) * 0.52 + Fps_Noise(p1 + vec2(0.31, 0.0)) * 0.31 + Fps_Noise(p2 + vec2(0.68, 0.0)) * 0.17;
	float hy = Fps_Noise(p0 + vec2(0.0, 0.14)) * 0.52 + Fps_Noise(p1 + vec2(0.0, 0.31)) * 0.31 + Fps_Noise(p2 + vec2(0.0, 0.68)) * 0.17;
	vec2 wave_g = vec2(hx - h0, hy - h0) * 2.8;
	vec3 wn = normalize(vec3(-wave_g.x, -wave_g.y, 1.0));

	float shore_d = 0.85;
	if (u_fpsTerr[4].w > 0.5) {
		vec2 wf_uv = vec2(cell_pos.x * u_fpsTerr[4].z * 0.5, cell_pos.y * u_fpsTerr[4].z * (1.0 / 3.0));
		shore_d = texture2DLod(s_fpsWaterField, wf_uv, 0.0).r;
	}
	float depth_t = smoothstep(0.06, 0.55, shore_d);
	vec3 shallow_col = u_fpsTerr[5].xyz * vec3(0.56, 0.78, 0.90) + vec3(0.02, 0.08, 0.11);
	vec3 deep_col = u_fpsTerr[6].xyz * vec3(0.42, 0.64, 0.82) + vec3(0.01, 0.04, 0.08);
	vec3 body_col = mix(shallow_col, deep_col, depth_t) * (0.45 + 0.55 * (1.0 - night * 0.68));
	float wave_diff = 0.84 + 0.30 * clamp(dot(wn, sun_dir), 0.0, 1.0);
	body_col *= wave_diff;

	float ndotv = max(dot(wn, view_dir), 0.03);
	float fresnel = clamp(0.05 + 0.40 * pow(1.0 - ndotv, 4.0), 0.05, 0.45);
	vec3 refl_dir = reflect(-view_dir, wn);
	vec3 sky_refl = mix(u_fpsTerr[10].xyz * 0.76, u_fpsTerr[11].xyz * 1.18, pow(clamp(refl_dir.z * 1.35 + 0.25, 0.0, 1.0), 0.65));
	vec3 water_col = mix(body_col, sky_refl, fresnel);

	// Crisp sun sparkle on tilted wavelets + delicate broken shore foam.
	vec3 half_v = normalize(sun_dir + view_dir);
	float glint = pow(max(dot(wn, half_v), 0.0), 160.0) * (1.0 - night * 0.55) * u_fpsTerr[1].w;
	vec3 spec_add = sun_col * (glint * 1.15);

	float foam_break = Fps_Noise(world_pos.xy * 0.42 + wind * (time_s * 0.4));
	float foam_wave = sin(shore_d * 34.0 - time_s * 2.4 + foam_break * 5.0);
	float foam = (1.0 - smoothstep(0.015, 0.14, shore_d)) * smoothstep(0.30, 0.82, foam_wave) * smoothstep(0.28, 0.72, foam_break) * 0.30;
	water_col = mix(water_col, mix(vec3(0.84, 0.90, 0.94), u_fpsTerr[10].xyz, 0.35), foam);

	return water_col * mix(vec3(0.68, 0.72, 0.76), cell_light, 0.45) + spec_add;
}

// Fast 5-step sun-heightfield shadow check against s_sunOcc.
float Terrain_Sun_Shadow(vec2 cell_pos, float world_z)
{
	if (u_fpsTerr[9].x < 0.5) {
		return 1.0;
	}
	vec3 sun_w = normalize(u_fpsTerr[1].xyz);
	vec2 sun_cell = vec2(sun_w.x - sun_w.y, -sun_w.x - sun_w.y);
	float sl = max(length(sun_cell), 1.0e-4);
	vec2 dir_c = sun_cell / sl;
	float my_lep_z = world_z * (256.0 / 33.94112550) + 52.0;
	float inv_side = u_fpsTerr[4].z;
	float page_scale = u_fpsTerr[9].z;
	float tan_h = max(u_fpsTerr[9].y, 0.25);
	float shadow = 0.0;
	float dist_c = 0.65;
	for (int i = 0; i < 5; ++i) {
		vec2 p = cell_pos + dir_c * dist_c;
		vec2 suv = vec2(p.x * inv_side, p.y * page_scale);
		float h_lep = texture2DLod(s_fpsSunOcc, suv, 0.0).r * (65535.0 / 16.0);
		float ray_z = my_lep_z + (dist_c * 256.0) / tan_h;
		shadow = max(shadow, smoothstep(0.0, 96.0, h_lep - ray_z));
		dist_c *= 1.9;
	}
	return 1.0 - shadow * 0.48;
}

void main()
{
	float packed = v_texcoord1.z;
	float mode = floor(mod(packed + 0.25, 16.0));
	float sheet_layer = floor(packed / 16.0 + 0.01);

	vec3 n = normalize(v_normal);
	vec3 to_eye = u_fpsTerr[0].xyz - v_worldPos;
	float dist = length(to_eye);
	vec3 view_dir = (dist > 1.0e-4) ? (to_eye / dist) : vec3(0.0, 0.0, 1.0);
	vec3 sun_dir = normalize(u_fpsTerr[1].xyz);
	vec3 sun_col = u_fpsTerr[2].xyz;
	float night = u_fpsTerr[2].w;
	float time_s = u_fpsTerr[0].w;
	vec2 cell_pos = v_texcoord1.xy;

	// World-space isometric-sheet UV: matches ground_sheets.sh p = (WorldX, -0.5 * WorldY) / 512.
	vec2 sheet_uv = vec2(v_worldPos.x, -0.5 * v_worldPos.y) * (1.0 / 512.0);
	vec3 base_col = vec3(0.36, 0.34, 0.28);
	bool is_water = abs(mode - 3.0) < 0.5;
	bool is_cliff = abs(mode - 4.0) < 0.5;
	float water_blend = is_water ? 1.0 : 0.0;

	if (is_water) {
		base_col = vec3(0.0, 0.0, 0.0);
	} else if (is_cliff) {
		// Vertical / sloped cliff skirt textured with rock sheet + sedimentary strata + ledge bevel.
		vec2 wall_uv = v_texcoord0.xy;
		float foot_t = clamp(v_texcoord0.z, 0.0, 1.0);
		vec3 rock = (u_fpsTerr[6].w > 0.5) ? Sample_Sheet_Layer(u_fpsTerr[13].x, wall_uv) : vec3(0.38, 0.34, 0.29);
		rock = mix(rock, rock * vec3(1.22, 1.15, 1.05) + vec3(0.11, 0.095, 0.08), 0.38);
		float strata = 0.88 + 0.12 * sin(v_worldPos.z * 0.48 + Fps_Noise(wall_uv * 5.0) * 3.2);
		float cracks = 0.88 + 0.22 * Fps_Noise(wall_uv * 16.0);
		float foot_ao = mix(0.76, 1.0, smoothstep(0.0, 0.35, foot_t));
		float rim_lit = smoothstep(0.84, 1.0, foot_t) * 0.09;
		base_col = rock * strata * cracks * foot_ao + vec3(rim_lit, rim_lit * 0.94, rim_lit * 0.84);
	} else {
		// Inset cell UV slightly inside [0, 1] so diamond lookups never land on transparent pal=0 corners.
		vec2 uv_in = mix(vec2(0.035, 0.035), vec2(0.965, 0.965), clamp(v_texcoord0.xy, vec2(0.0, 0.0), vec2(1.0, 1.0)));
		vec2 local_px = vec2(24.0 + (uv_in.x - uv_in.y) * 24.0, (uv_in.x + uv_in.y) * 12.0);
		vec3 under = Sample_Open_Ground_Sheet(sheet_layer, sheet_uv, cell_pos);

		if (abs(mode - 1.0) < 0.5 && u_fpsTerr[7].x > 0.5 && v_texcoord0.z >= 0.0) {
			// HD sheet-packed tile: straight-alpha Own (rows 0..23) + ground role Map (rows 24..47).
			vec4 hd_own = Sample_Hd_Tile(v_texcoord0.zw, local_px);
			vec4 hd_map = Sample_Hd_Tile(v_texcoord0.zw + vec2(0.0, 24.0), local_px);
			float map_role = floor(hd_map.b * 255.0 + 0.5);
			float w_map = (abs(map_role - 254.0) < 0.5) ? 1.0 : ((abs(map_role - 7.0) < 0.5) ? hd_map.r : 0.0);
			water_blend = clamp(w_map * (1.0 - hd_own.a), 0.0, 1.0);
			if (u_fpsTerr[6].w > 0.5 && hd_map.r > 0.01 && water_blend < 0.99) {
				float sec_layer = -1.0;
				if (abs(map_role - 1.0) < 0.5) sec_layer = u_fpsTerr[12].x;
				else if (abs(map_role - 2.0) < 0.5 || abs(map_role - 14.0) < 0.5) sec_layer = u_fpsTerr[12].y;
				else if (abs(map_role - 3.0) < 0.5) sec_layer = u_fpsTerr[12].z;
				else if (abs(map_role - 4.0) < 0.5) sec_layer = u_fpsTerr[12].w;
				else if (abs(map_role - 5.0) < 0.5) sec_layer = u_fpsTerr[13].y;
				else if (abs(map_role - 6.0) < 0.5) sec_layer = u_fpsTerr[13].z;
				else if (abs(map_role - 10.0) < 0.5) sec_layer = u_fpsTerr[13].x;
				if (sec_layer >= 0.0) {
					under = mix(under, Sample_Sheet_Layer(sec_layer, sheet_uv), hd_map.r);
				}
			}
			base_col = mix(under, hd_own.rgb, hd_own.a);
		} else if (abs(mode - 0.0) < 0.5) {
			base_col = under;
		} else if (v_texcoord0.z >= 0.0) {
			// Classic 8-bit tile fallback (only when HD packs are absent); mask pal=0 corners to ground sheet.
			vec2 at_uv = (v_texcoord0.zw + local_px + 0.5) * u_fpsTerr[8].zw;
			float pal = floor(texture2DLod(s_fpsTileAtlas, at_uv, 0.0).r * 255.0 + 0.5);
			if (pal < 0.5) {
				base_col = under;
			} else {
				float slot = floor(v_texcoord1.w + 0.5);
				float lut_x = mod(slot, 16.0) * 256.0;
				float lut_y = floor(slot / 16.0) * 64.0;
				vec2 lut_uv = (vec2(lut_x + pal, lut_y + u_fpsTerr[9].w) + 0.5) * u_fpsTerr[8].xy;
				base_col = texture2DLod(s_fpsPalLut, lut_uv, 0.0).rgb;
			}
		} else {
			base_col = under;
		}
	}

	// Lighting: dry terrain + cliffs + smooth shoreline water composite.
	vec3 lit;
	if (is_water) {
		lit = Shade_Fps_Water(v_worldPos, cell_pos, view_dir, sun_dir, sun_col, night, time_s, v_color0.rgb);
	} else {
		float sh = is_cliff ? 1.0 : Terrain_Sun_Shadow(cell_pos, v_worldPos.z);
		float ndl = max(dot(n, sun_dir), 0.0);
		float sun_w = u_fpsTerr[1].w;
		vec3 dry_lit;
		if (is_cliff) {
			// Avoid double-darkening cliffs with Westwood's baked 2D cliff-shadow brightness.
			vec3 cliff_cell = max(v_color0.rgb, vec3(0.74, 0.74, 0.74) * (1.0 - 0.65 * night));
			vec3 hemi = mix(vec3(0.56, 0.52, 0.48), mix(vec3(0.84, 0.88, 0.94), vec3(0.30, 0.36, 0.50), night), clamp(n.z * 0.5 + 0.5, 0.0, 1.0));
			float back_fill = max(-dot(n, sun_dir), 0.0) * 0.22 * (1.0 - 0.6 * night);
			vec3 shade = hemi + sun_col * ((ndl * 0.72 + back_fill) * sun_w);
			dry_lit = base_col * cliff_cell * clamp(shade * 0.96, vec3(0.30, 0.30, 0.32), vec3(1.45, 1.45, 1.45));
		} else {
			vec3 hemi = mix(vec3(0.46, 0.44, 0.42), mix(vec3(0.72, 0.76, 0.84), vec3(0.28, 0.34, 0.48), night), clamp(n.z * 0.5 + 0.5, 0.0, 1.0));
			vec3 shade = hemi + sun_col * (ndl * 0.72 * sun_w * sh);
			dry_lit = base_col * v_color0.rgb * clamp(shade * 0.92, vec3(0.18, 0.18, 0.20), vec3(1.45, 1.45, 1.45));
		}
		if (water_blend > 0.01) {
			vec3 water_lit = Shade_Fps_Water(v_worldPos, cell_pos, view_dir, sun_dir, sun_col, night, time_s, v_color0.rgb);
			lit = mix(dry_lit, water_lit, water_blend);
		} else {
			lit = dry_lit;
		}
	}

	// Shroud and Fog-of-War darkening.
	float vis = v_color0.a;
	lit *= mix(0.06, 1.0, vis);

	// Distance + low-elevation atmospheric fog blending smoothly into horizon sky.
	float fog_d = max(dist - u_fpsTerr[4].x, 0.0);
	float fog_f = 1.0 - exp(-fog_d * u_fpsTerr[3].w);
	float far_fade = smoothstep(u_fpsTerr[4].y * 0.78, u_fpsTerr[4].y, dist);
	fog_f = clamp(max(fog_f, far_fade), 0.0, 1.0);
	vec3 final_col = mix(lit, u_fpsTerr[3].xyz, fog_f);

	gl_FragColor = vec4(clamp(final_col, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), 1.0);
}
