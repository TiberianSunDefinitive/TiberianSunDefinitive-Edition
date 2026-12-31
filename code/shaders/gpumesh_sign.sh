/*
 * The neon signs and lit boards on the wall of a building that stands there as a model (signsheet.h). The picture of a sign is laid on the
 * surface that the viewer sees at its place: what stands before the wall covers it, and the wall around it takes its glow. With
 * gpumesh_common.sh before it.
 *
 * u_meshSign[0]: how many there are, the seconds of the game, how far it is night. Then six rows for each:
 *   0 the corner of its box from the draw point, and the size of that, pixels of the world, the reach of the glow included
 *   1 where this corner lies in the texture's colour cell of the picture shown (xy) and of the next one (zw)
 *   2 the same in their light cells
 *   3 how far a pixel goes in the colour cells (xy) and in the light cells (zw)
 *   4 share of the next picture, how strongly it shines, its unrest as GPU_FX_SIGN_FX has it: mode (below 0 none), strength and marks
 *   5 its seed, texels a pixel (as a power of two)
 * A colour cell holds colour times cover and the cover, a light cell the light beside what shines and how much the art there shines itself.
 */
SAMPLER2D(s_meshSign0, 10);
SAMPLER2D(s_meshSign1, 11);
SAMPLER2D(s_meshSign2, 12);
SAMPLER2D(s_meshSign3, 13);

uniform vec4 u_meshSign[25];

#define MESH_SIGN_HALO 12.0		// signsheetmath.h HALO,
#define MESH_SIGN_EDGE 2.0		// and MARGIN.

float Mesh_Sign_Hash(vec2 p)
{
	precise float h = fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
	return h;
}

// The same unrest as the picture of a sign has (fs_gpusprite.sc Fx_Sign_Source, Fx_Sign_Colour).
float Mesh_Sign_Tear(vec2 local, vec4 p8, float t)
{
	float reduce = step(3.5, p8.y);
	float rem = p8.y - 4.0 * reduce;
	float is_emp = step(1.5, rem);
	float strength = clamp(rem - 2.0 * is_emp, 0.0, 1.0);
	if (p8.x < -0.5 || p8.x > 0.5 || strength <= 0.01) {
		return 0.0;
	}
	float beat = floor(t * ((reduce > 0.5) ? 6.0 : 18.0));
	float band_row = floor(local.y * 0.25);
	if (Mesh_Sign_Hash(vec2(band_row, beat + p8.z * 73.1)) <= 0.88 - 0.16 * strength - 0.14 * is_emp) {
		return 0.0;
	}
	float dir = (Mesh_Sign_Hash(vec2(band_row + 7.0, beat + p8.z * 31.7)) > 0.5) ? 1.0 : -1.0;
	return dir * (1.0 + 2.0 * is_emp) * strength * (reduce > 0.5 ? 0.5 : 1.0);
}

vec3 Mesh_Sign_Colour(vec3 color, vec2 local, vec4 p8, float t)
{
	float mode = p8.x;
	float reduce = step(3.5, p8.y);
	float rem = p8.y - 4.0 * reduce;
	float is_emp = step(1.5, rem);
	float strength = clamp(rem - 2.0 * is_emp, 0.0, 1.0);
	float seed = p8.z;
	float night = u_meshSign[0].z;
	float idle_w = smoothstep(0.05, 0.45, night) * (1.0 - clamp(strength * 1.5, 0.0, 1.0));
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	float ac_rad = mix(314.15927, 376.99112, fract(seed * 13.7));
	float hum_amp = (reduce > 0.5 ? 0.010 : 0.025) * idle_w * smoothstep(0.04, 0.18, lum);
	vec3 res = color;

	if (mode < 0.5) {
		// Mode 0: Broadcast / propaganda / weather screen calm-night refresh micro-life + CRT static snow + EMP dropout
		float idle_hum = 1.0 + hum_amp * sin(t * ac_rad + seed * 31.4 + local.y * 0.12);
		float idle_scan = mix(1.0, 0.96 + 0.04 * step(0.5, fract(local.y * 0.5)), 0.45 * idle_w);
		vec3 base_c = color * (idle_hum * idle_scan);
		if (strength <= 0.005) {
			res = clamp(base_c, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		} else {
			float fps = (reduce > 0.5) ? 8.0 : 22.0;
			float t_step = floor(t * fps);
			vec2 cell_px = floor(local * vec2(0.5, 1.0));
			float snow = Mesh_Sign_Hash(cell_px + vec2(t_step * 17.3, seed * 91.7));
			float snow2 = Mesh_Sign_Hash(cell_px * 0.5 + vec2(t_step * 9.1, seed * 43.3));
			float roll = smoothstep(0.58, 0.98, sin(local.y * 0.16 - t * 9.0 + seed * 23.0));
			float row_h = Mesh_Sign_Hash(vec2(floor(local.y * 0.35), floor(t * (reduce > 0.5 ? 6.0 : 15.0)) + seed * 37.0));
			float tear_bar = step(0.84 - 0.18 * strength - 0.16 * is_emp, row_h);
			float dark_bar = is_emp * step(0.82, Mesh_Sign_Hash(vec2(floor(local.y * 0.22), floor(t * 10.0) + seed * 61.0)));

			float scan = mix(1.0, 0.86 + 0.14 * step(0.5, fract(local.y * 0.5)), clamp(strength * 2.0, 0.0, 1.0));
			vec3 snow_tint = mix(vec3(0.76, 0.96, 1.0), vec3(0.88, 0.95, 1.0), is_emp);
			vec3 static_col = snow_tint * (0.28 + 0.72 * mix(snow, snow2, 0.35));

			float snow_mix = clamp(strength * (0.26 + 0.30 * roll + 0.34 * tear_bar + 0.24 * is_emp), 0.0, 0.88);
			if (reduce > 0.5) {
				snow_mix *= 0.65;
			}
			vec3 out_c = mix(base_c * scan, static_col, snow_mix);
			if (dark_bar > 0.5) {
				out_c = mix(out_c * 0.18, vec3(0.68, 0.92, 1.0) * snow, 0.45);
			}
			float flash_line = step(0.95 - 0.05 * is_emp, row_h) * strength;
			out_c += vec3(0.55, 0.88, 1.0) * (flash_line * (reduce > 0.5 ? 0.22 : 0.48));
			res = clamp(out_c, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		}
	} else {
		// Mode 1: Neon signage calm-night IdleLive (50/60 Hz AC ballast hum +/-2.5% + rare single-tube micro-wink
		// every ~9-14s when !ReduceFlashes) + crisp 16/42 Hz asymmetric gas-discharge storm/EMP sputter.
		float zone = floor(local.y / 26.0) + floor(local.x / 34.0) * 7.0;
		float idle_gain = 1.0 + hum_amp * sin(t * ac_rad + seed * 29.3 + zone * 1.7);
		if (reduce < 0.5 && idle_w > 0.01 && lum > 0.06) {
			vec2 tube_cell = floor(local / vec2(18.0, 14.0));
			float tube_slot = mod(tube_cell.y + tube_cell.x * 7.0, 12.0);
			float wink_period = mix(9.0, 14.0, fract(seed * 7.13));
			float wink_clock = t / wink_period + seed * 5.37;
			float wink_cyc = floor(wink_clock);
			float wink_dt = fract(wink_clock) * wink_period;
			float picked = floor(Mesh_Sign_Hash(vec2(wink_cyc, seed * 97.3)) * 12.0);
			float fires = step(0.32, Mesh_Sign_Hash(vec2(wink_cyc + 19.0, seed * 41.1)));
			if (fires > 0.5 && abs(tube_slot - picked) < 0.5 && wink_dt < 0.115) {
				float wink_dip = (wink_dt < 0.038) ? 0.42 : ((wink_dt < 0.064) ? 1.06 : ((wink_dt < 0.092) ? 0.58 : 1.02));
				idle_gain *= mix(1.0, wink_dip, idle_w);
			}
		}
		if (strength <= 0.005) {
			res = clamp(color * idle_gain, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		} else {
			float f_fast = (reduce > 0.5) ? 7.0 : 42.0;
			float f_mid = (reduce > 0.5) ? 4.0 : 16.0;
			float t_fast = t * f_fast;
			float t_mid = t * f_mid;
			float h_fast = Mesh_Sign_Hash(vec2(floor(t_fast) + seed * 137.0, zone * 3.17 + seed * 53.0));
			float h_slow = Mesh_Sign_Hash(vec2(floor(t_mid) + seed * 71.0, zone * 1.91 + seed * 19.0));
			float sub_fast = fract(t_fast + seed * 3.1 + zone * 0.23);
			float sub_mid = fract(t_mid + seed * 1.7 + zone * 0.41);
			float buzz = mix(0.78 + 0.22 * smoothstep(0.17, 0.27, sub_fast) * (0.84 + 0.16 * smoothstep(0.13, 0.23, sub_mid)), 0.88 + 0.12 * sin(t * 28.0 + seed * 29.0 + zone * 2.1), reduce);
			float strike_edge = 1.0 - 0.45 * sub_fast;

			// Without the branches and steps of fs_gpusprite.sc, on which the compiler for DirectX 11 does not settle in here.
			float emp_gain = (h_slow < 0.48 * strength) ? ((h_fast > 0.78) ? (0.85 * strike_edge + 0.10) : 0.08)
				: ((h_fast < 0.38 * strength) ? 0.12 : mix(1.0, 0.58 * buzz, strength));
			float ion_gain = (h_fast < 0.26 * strength) ? mix(1.0, 0.14, strength)
				: ((h_slow < 0.24 * strength) ? mix(1.0, 0.40 * buzz, strength) : mix(1.0, (0.76 + 0.30 * h_fast) * buzz, strength));
			float spark = step(mix(0.93, 0.91, is_emp), h_fast) * (1.0 - reduce);
			float gain = mix(mix(ion_gain, emp_gain, is_emp), mix(1.02, 1.05, is_emp) + mix(0.32, 0.38, is_emp) * strike_edge, spark);
			vec3 arc_add = mix(vec3(0.18, 0.30, 0.42) * (strength * (0.40 + 0.60 * lum)), vec3(0.24, 0.42, 0.62) * (0.45 + 0.55 * lum), is_emp) * (strike_edge * spark);
			if (reduce > 0.5) {
				gain = mix(0.65, gain, 0.55);
			}
			res = clamp(color * (gain * idle_gain) + arc_add, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		}
	}
	return res;
}

bool Mesh_Sign_Where(vec4 box, vec4 steps, vec4 look, vec4 more, vec4 colour_at, vec4 light_at, vec2 px, float coarser, out vec2 local, out vec4 colour_uv, out vec4 light_uv, out float lod)
{
	local = px - box.xy;
	colour_uv = vec4(0.0, 0.0, 0.0, 0.0);
	light_uv = vec4(0.0, 0.0, 0.0, 0.0);
	lod = max(more.y - log2(max(u_meshParams[0].z, 1.0)), 0.0) + coarser;
	if (local.x <= 0.0 || local.y <= 0.0 || local.x >= box.z || local.y >= box.w) {
		return false;
	}
	// No farther out than the empty edge of the colour cell, beside which another picture lies.
	float inset = MESH_SIGN_HALO - MESH_SIGN_EDGE + min(0.5 * exp2(lod - more.y), MESH_SIGN_EDGE);
	vec2 on_art = vec2(local.x + Mesh_Sign_Tear(local - MESH_SIGN_HALO, vec4(look.zw, more.x, 0.0), u_meshSign[0].y), local.y);
	on_art = clamp(on_art, vec2(inset, inset), max(box.zw - inset, vec2(inset, inset)));
	colour_uv = colour_at + on_art.xyxy * steps.xyxy;
	vec2 on_light = clamp(local, vec2(0.5, 0.5), box.zw - 0.5);
	light_uv = light_at + on_light.xyxy * steps.zwzw;
	return true;
}

#define MESH_SIGN(tex, row) \
	if (Mesh_Sign_Where(u_meshSign[row], u_meshSign[row + 3], u_meshSign[row + 4], u_meshSign[row + 5], u_meshSign[row + 1], u_meshSign[row + 2], px, coarser, local, colour_uv, light_uv, lod)) { \
		vec4 art = mix(texture2DLod(tex, colour_uv.xy, lod), texture2DLod(tex, colour_uv.zw, lod), u_meshSign[row + 4].x); \
		vec4 light = mix(texture2DLod(tex, light_uv.xy, 0.0), texture2DLod(tex, light_uv.zw, 0.0), u_meshSign[row + 4].x); \
		wash += light.rgb * u_meshSign[row + 4].y; \
		if (art.a > 0.004) { \
			face = face * (1.0 - art.a) + art; \
			given = given * (1.0 - art.a) + smoothstep(0.06, 0.14, light.a) * u_meshSign[row + 4].y * art.a; \
		} \
	}

// The art of the signs at px, pixels of the world from the draw point: colour times cover and that, and how much of it is light. wash gains what falls on the wall.
void Mesh_Sign_Art(vec2 px, float coarser, out vec4 face, out float given, inout vec3 wash)
{
	face = vec4(0.0, 0.0, 0.0, 0.0);
	given = 0.0;
	vec2 local;
	vec4 colour_uv;
	vec4 light_uv;
	float lod;
	if (u_meshSign[0].x > 0.5) {
		MESH_SIGN(s_meshSign0, 1)
	}
	if (u_meshSign[0].x > 1.5) {
		MESH_SIGN(s_meshSign1, 7)
	}
	if (u_meshSign[0].x > 2.5) {
		MESH_SIGN(s_meshSign2, 13)
	}
	if (u_meshSign[0].x > 3.5) {
		MESH_SIGN(s_meshSign3, 19)
	}
}

// As it is seen: in the light of its place, and what gives light holds its own colour by night, also where a tube is dim for the moment.
void Mesh_Sign_Seen(inout vec4 face, float given)
{
	float cover = max(face.a, 0.004);
	vec3 paint = min(face.rgb / cover, vec3(1.0, 1.0, 1.0));
	vec3 seen = paint * min(u_meshParams[2].rgb, vec3(1.0, 1.0, 1.0));
	face.rgb = mix(seen, max(seen, min(paint * 1.28, vec3(1.0, 1.0, 1.0))), given / cover) * face.a;
}

// How they look at px: face is their colour times their cover, and that; calm is the same without their unrest. Only the first sign of a
// building has any, so it stands for all.
void Mesh_Signs(vec2 px, out vec4 face, out vec4 calm, out float given, inout vec3 wash)
{
	Mesh_Sign_Art(px, 0.0, face, given, wash);
	Mesh_Sign_Seen(face, given);
	calm = face;
	if (u_meshSign[0].x > 0.5 && u_meshSign[5].z > -0.5) {
		face.rgb = Mesh_Sign_Colour(face.rgb / max(face.a, 0.004), px - u_meshSign[1].xy - MESH_SIGN_HALO, vec4(u_meshSign[5].zw, u_meshSign[6].x, 0.0), u_meshSign[0].y) * face.a;
	}
}

// Calm and without their fine lines.
void Mesh_Signs_Broad(vec2 px, float coarser, out vec4 face, out float given)
{
	vec3 counted = vec3(0.0, 0.0, 0.0);		// The glow is on the wall already.
	Mesh_Sign_Art(px, coarser, face, given, counted);
	Mesh_Sign_Seen(face, given);
}

// Lays them on the surface: its colour, the light of it that no weather dims, and how much it glows.
void Mesh_Sign_Lay(vec4 face, float given, inout vec3 lit, inout vec3 emis_keep, inout float nw)
{
	lit = lit * (1.0 - face.a) + face.rgb;
	emis_keep = emis_keep * (1.0 - face.a) + face.rgb * (given / max(face.a, 0.004));
	nw = nw * (1.0 - face.a) + given;
}
