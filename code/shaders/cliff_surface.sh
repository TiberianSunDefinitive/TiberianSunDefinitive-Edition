/*
 * Shared lightweight cliff surface shading for fs_cliff.sc, fs_cliff_tile.sc, and fs_cliff_zoom.sc.
 * Paired with vs_gpumesh.sc (varying_gpumesh.def.sc). Strips unused building/vehicle/lamp/sign/cloak
 * code so D3D11 (FXC s_5_0), D3D12 (DXIL s_6_0), and Vulkan (SPIR-V) compile cleanly at -O3 --Werror.
 *
 * Expects samplers s_meshAlbedo (0), s_meshMask (1), s_meshDetail (5) declared before including.
 * u_meshParams[17].xyz carries CliffAnchor (map cell X, cell Y, elevation level); .w = 1 on cliffs.
 * u_meshParams[28].w carries RockEdge mode:
 *   0 = non-rock / architectural (Tokyo concrete, retaining walls)
 *   2 = dry natural front cliff (wide plateau brow wrap + flared talus/scree apron wrap)
 *   3 = coastal natural cliff (wide plateau brow wrap, pinned solid waterline, Mode 11 mirror)
 *   4 = sculpted natural rear plateau rim (wide brow wrap only, skips lower-foot cut)
 * u_cliffGround carries live theater clear-ground mean RGB albedo (.rgb) and mode (.a: 1 dry, 2 snow).
 * u_cliffGeo[0] carries (CliffGeoKind 0..8, strata_freq, strata_dip, strata_amp).
 * u_cliffGeo[1] carries (rough_floor, spec_gain, flute_amp, damp_scale).
 */
uniform vec4 u_meshParams[29];
uniform vec4 u_meshShadow[4];
uniform vec4 u_cliffSun[4];
uniform vec4 u_cliffSunPage;
uniform vec4 u_cliffGround;
uniform vec4 u_cliffGeo[2];

SAMPLER2D(s_cliffSunOcc, 10);

#include "gpumesh_shadow.sh"

#define CLIFF_MATERIAL     161.0
#define CLIFF_MIRROR_ALPHA (254.0 / 255.0)
#define CLIFF_MEAN_SHADE   0.84
#define CLIFF_SHEEN_COLOUR 0.7

bool Cliff_Is_Mesh_Mark(float mark)
{
	return mark > 160.5 && mark < 191.5;
}

float Cliff_Covered(float mark)
{
	return Cliff_Is_Mesh_Mark(mark) ? floor((mark - CLIFF_MATERIAL) * 0.5 + 0.01) / 15.0 : 0.0;
}

float Cliff_Key_Lift(float z)
{
	bool upright = u_meshParams[12].w > 0.5 && u_meshParams[12].z == 0.0;
	float over = (u_meshParams[12].y > 0.0) ? max(z - u_meshParams[12].y, 0.0) : 0.0;
	float level = 0.95 * clamp(z, 0.0, max(u_meshParams[12].w - 1.0, 0.0));
	return upright ? 0.86602540 * (z - level) + 0.28867513 * over : 1.15470054 * z;
}

bool Cliff_Clipped(vec2 tact_px)
{
	vec4 r = u_meshParams[7];
	return tact_px.x < r.x || tact_px.y < r.y || tact_px.x >= r.z || tact_px.y >= r.w;
}

// Reconstruct world-axis mesh offset from DrawX/DrawY + v_texcoord1 (identical in world, zoom, tile, and Mode 11 mirror,
// and works for both identity 8x8 chunks and 90-degree rotated WALL_4_WRAP tunnel side panels).
vec3 Cliff_World_Pos(vec4 place)
{
	float rx = place.x - u_meshParams[0].x;
	float ry = 1.15470054 * (0.5 * place.z - place.w);
	return vec3(0.70710678 * (rx - ry), 0.70710678 * (rx + ry), place.z);
}

// Continuous map-space coordinates: (map cell X, map cell Y, elevation levels).
vec3 Cliff_World_Cells(vec3 wpos)
{
	return u_meshParams[17].xyz + vec3(wpos.x / 33.941125, -wpos.y / 33.941125, wpos.z / 13.856406);
}

float Cliff_Hash(vec2 p)
{
	precise vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	precise float h = fract((p3.x + p3.y) * p3.z);
	return h;
}

// Value noise 0..1 with analytic derivatives: x = value, yz = d/dp (exact lattice corner precision).
vec3 Cliff_Noised(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * (3.0 - 2.0 * f);
	vec2 du = 6.0 * f * (1.0 - f);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	float a = Cliff_Hash(i);
	float b = Cliff_Hash(ib);
	float c = Cliff_Hash(ic);
	float d = Cliff_Hash(id);
	float k1 = b - a;
	float k2 = c - a;
	float k4 = a - b - c + d;
	return vec3(a + k1 * u.x + k2 * u.y + k4 * u.x * u.y,
		du * vec2(k1 + k4 * u.y, k2 + k4 * u.x));
}

// "precise" on integer lattice corners prevents seam jumps across cell boundaries (water_common.sh Wc_Hash).
float Cliff_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * (3.0 - 2.0 * f);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	return mix(mix(Cliff_Hash(i), Cliff_Hash(ib), u.x), mix(Cliff_Hash(ic), Cliff_Hash(id), u.x), u.y);
}

vec3 Cliff_World_To_View_Normal(vec3 wnorm)
{
	float nrx = 0.70710678 * (wnorm.x + wnorm.y);
	float nry = 0.70710678 * (-wnorm.x + wnorm.y);
	return normalize(vec3(
		nrx,
		0.5 * nry + 0.86602540 * wnorm.z,
		-0.86602540 * nry + 0.5 * wnorm.z
	));
}

float Cliff_Side(vec3 p1, vec3 p2, vec3 vnorm)
{
	vec3 face = cross(p1, p2);
	return (dot(face, vnorm) * face.z < -0.25 * length(face) * abs(face.z)) ? -1.0 : 1.0;
}

float Cliff_Contact_AO(vec3 wnorm, float height)
{
	float wall = 1.0 - smoothstep(0.55, 0.85, abs(wnorm.z));
	float low = 1.0 - smoothstep(0.0, 3.5, max(height, 0.0));
	return 1.0 - 0.16 * wall * low;
}

float Cliff_Key(vec3 n)
{
	float ndl = clamp((dot(n, u_meshParams[3].xyz) + 0.25) / 1.25, 0.0, 1.0);
	return 0.40 + 0.11 * (1.0 + n.z) + 0.78 * ndl;
}

float Cliff_Key_Lit(vec3 n, float shadow_vis)
{
	float ndl = clamp((dot(n, u_meshParams[3].xyz) + 0.25) / 1.25, 0.0, 1.0);
	return 0.40 + 0.11 * (1.0 + n.z) + 0.78 * ndl * shadow_vis;
}

vec3 Cliff_Contrast(float shade)
{
	vec3 tint = u_meshParams[9].rgb - vec3(1.0, 1.0, 1.0);
	return max(vec3(1.0, 1.0, 1.0) + ((shade - 1.0) + (shade - CLIFF_MEAN_SHADE) * tint) * u_meshParams[3].w, vec3(0.2, 0.2, 0.2));
}

vec3 Cliff_Sheen(vec3 base)
{
	return mix(vec3(1.0, 1.0, 1.0), base / max(dot(base, vec3(0.299, 0.587, 0.114)), 0.02), CLIFF_SHEEN_COLOUR);
}

vec3 Cliff_Own_Light(vec3 lit, vec3 own)
{
	float share = smoothstep(0.5, 1.0, max(own.r, max(own.g, own.b)) / max(max(lit.r, max(lit.g, lit.b)), 0.004));
	vec3 kept = lit * u_meshParams[28].xyz;
	return mix(lit, kept / max(max(kept.r, max(kept.g, kept.b)), 1.0), share);
}

// Height-keyed terrain blend for wide natural plateau brows (front walls + sculpted rear rims)
// and flared dry basal talus/scree aprons (dry front walls only; skipped on coastal 3.0 & rear rims 4.0).
// Domain-warped 3-octave map-space meander breaks straight diagonal lines while keeping the alpha
// feather tight enough (~1.5 tact px) for seamless 4x zoom MESH_PASS_HEAL parity.
// Uses mip-0 s_meshDetail.a height when present (gracefully falling back when h0 >= 0.992 on legacy TSMs).
float Cliff_Rock_Cover(vec2 uv, vec3 W, float local_z, bool is_dry_front)
{
	float band = uv.y;
	if (band >= 0.155 && (!is_dry_front || (local_z >= 7.5 && band <= 0.85))) {
		return 1.0;
	}
	vec2 wp = W.xy + 0.55 * vec2(
		Cliff_Noise(W.xy * 0.65 + vec2(4.1, 13.7)) - 0.5,
		Cliff_Noise(W.xy * 0.65 + vec2(19.3, 2.8)) - 0.5);
	float n_broad = Cliff_Noise(wp * 0.78 + vec2(7.3, 21.1)) - 0.5;
	float n_mid   = Cliff_Noise(wp * 2.25 + vec2(31.7, 9.4)) - 0.5;
	float n_fine  = Cliff_Noise(W.xy * 7.5 + vec2(11.9, 27.3)) - 0.5;
	float meander = 0.56 * n_broad + 0.34 * n_mid + 0.10 * n_fine;
	float h0 = (u_meshParams[11].x > 0.5) ? texture2DLod(s_meshDetail, uv, 0.0).a : 1.0;
	float h_delta = (h0 < 0.992) ? (h0 - 0.5) : 0.0;

	float soil = 1.0;
	if (band < 0.155) {
		bool is_rim = u_meshParams[28].w > 3.5;
		if (is_rim) {
			// Sculpted rear plateau rims: widen scalloped dissolution slightly in low-height saddles (h < 0.45)
			// while keeping soil_edge + half_w <= 0.153 < 0.155 (strictly solid over BACKFILL_NONE drop cells!).
			float h_rock = (h0 < 0.992) ? h0 : 0.5;
			float saddle = smoothstep(0.45, 0.12, h_rock);
			float rim_m = 0.65 * n_broad + 0.35 * n_mid;
			float soil_edge = clamp(0.088 - rim_m * 0.210 - h_delta * 0.055 + 0.032 * saddle, 0.022, 0.134);
			soil = smoothstep(soil_edge - 0.019, soil_edge + 0.019, band);
		} else {
			float soil_edge = clamp(0.076 - meander * 0.185 - h_delta * 0.065, 0.022, 0.128);
			soil = smoothstep(soil_edge - 0.018, soil_edge + 0.018, band);
		}
	}

	float toe = 1.0;
	if (is_dry_front) {
		bool is_snow_geo = (u_cliffGeo[0].x > 3.5 && u_cliffGeo[0].x < 4.5);
		float toe_m = is_snow_geo ? (0.78 * n_broad + 0.22 * n_mid) : meander;
		float toe_h = is_snow_geo ? (h_delta * 0.55) : (h_delta * 2.6);
		float toe_edge = clamp((is_snow_geo ? 2.60 : 2.35) - toe_m * (is_snow_geo ? 2.4 : 4.2) - toe_h, is_snow_geo ? 0.80 : 0.45, 5.0);
		float toe_z = smoothstep(toe_edge - 1.15, toe_edge + 1.15, local_z);
		float toe_uv = 1.0;
		if (band > 0.85) {
			float apron_edge = is_snow_geo
				? clamp(0.940 + toe_m * 0.038 + h_delta * 0.010, 0.905, 0.972)
				: clamp(0.945 + meander * 0.062 + h_delta * 0.035, 0.895, 0.978);
			float apron_hw = is_snow_geo ? 0.018 : 0.016;
			toe_uv = 1.0 - smoothstep(apron_edge - apron_hw, apron_edge + apron_hw, band);
		}
		toe = min(toe_z, toe_uv);
	}
	return soil * toe;
}

// Read terrain sun-shadow fine heightfield (s_cliffSunOcc) for opposing-hill / canyon shadows.
vec2 Cliff_Sun_Here(vec2 cells)
{
	vec2 uv = vec2(cells.x * u_cliffSun[3].x, cells.y * u_cliffSunPage.x);
	return texture2DLod(s_cliffSunOcc, uv, 0.0).rg * (65535.0 / 16.0);
}

float Cliff_Sun_Fine(vec2 cells)
{
	vec2 uv = vec2(cells.x * u_cliffSun[3].x, cells.y * u_cliffSunPage.x);
	return texture2DLod(s_cliffSunOcc, uv, 0.0).r * (65535.0 / 16.0);
}

float Cliff_Sun_Occ(vec3 W, vec3 wnorm)
{
	if (u_cliffSun[0].x < 0.5) {
		return 0.0;
	}
	vec2 map_n = vec2(wnorm.x, -wnorm.y);
	float ml = length(map_n);
	vec2 push_dir = (ml > 0.01) ? (map_n / ml) : vec2(0.0, 0.0);
	vec2 pf = W.xy + vec2(0.5, 0.5) + push_dir * u_cliffSun[3].y;
	float zb = W.z * 104.0 + u_cliffSun[2].z;
	vec2 here = Cliff_Sun_Here(pf);
	float limit = 1.0e9;
	if (u_cliffSun[3].z > 0.0) {
		float room = here.y - zb;
		if (room <= 0.0) {
			return 0.0;
		}
		limit = (max((room - u_cliffSun[3].z) / u_cliffSun[3].w, 3.0) + 1.5) * 256.0;
	}
	float r0 = here.x - zb;
	float open = (r0 > 0.0) ? 0.0 : 1.0;
	float open_at = max(0.5 * (r0 + u_cliffSun[2].z) - u_cliffSun[2].z, 0.0);
	float best = 0.0;
	float d = u_cliffSun[2].x;
	for (int i = 0; i < 12; ++i) {
		if (d > limit) {
			break;
		}
		float r = Cliff_Sun_Fine(pf + u_cliffSun[0].yz * (d * (1.0 / 256.0))) - zb;
		if (open < 0.5 && r <= open_at) {
			open = 1.0;
		}
		float w_open = (open > 0.5) ? 1.0 : smoothstep(8.0, 64.0, r - r0);
		if (r > 0.0) {
			best = max(best, (w_open * r) / d);
		}
		float step_inc = (i < 4) ? 0.5 * u_cliffSun[2].y : u_cliffSun[2].y;
		d = (i < 8) ? (d + step_inc) : (d * u_cliffSun[0].w);
	}
	if (best <= 0.0) {
		return 0.0;
	}
	float k = u_cliffSun[2].w;
	float occ = smoothstep(1.0 - k, 1.0 + k, best * u_cliffSun[1].x);
	// Soften grazing/back-turned self-plateau casts since 3D Lambertian already shades back faces.
	float face_w = mix(0.35, 1.0, smoothstep(-0.35, 0.25, dot(push_dir, u_cliffSun[0].yz)));
	return occ * face_w * u_cliffSun[1].z;
}

// 5-tap directional horizon contact micro-shadow march along sun direction in s_meshDetail.a.
// Tuned to carve sculptural medium ledges/overhangs (not black micro-pore static) and skips legacy A=255 TSMs.
float Cliff_Micro_Shadow(vec2 uv, float h0, vec3 wnorm, vec3 tu, vec3 tv, float det, float texels, bool is_dry_front)
{
	if (h0 >= 0.992 || uv.y < 0.14 || (is_dry_front && uv.y > 0.94)) {
		return 1.0;
	}
	float sun_ndl = dot(wnorm, u_meshParams[3].xyz);
	if (sun_ndl <= 0.02 || abs(det) < 1.0e-12) {
		return 1.0;
	}
	vec3 sun_v = Cliff_World_To_View_Normal(u_meshParams[3].xyz);
	float det_s = (det < 0.0) ? -1.0 : 1.0;
	vec2 raw_dir = vec2(dot(tu, sun_v), dot(tv, sun_v)) * det_s;
	float dir_len = length(raw_dir);
	if (dir_len < 1.0e-6) {
		return 1.0;
	}
	vec2 sdir = raw_dir / dir_len;
	float shadow_mip = max(log2(max(texels, 1.0)) + 0.85, 0.45);
	float max_slope = 0.0;
	float step_d = 0.0038;
	for (int i = 0; i < 5; ++i) {
		vec2 tap_uv = clamp(uv + sdir * step_d, vec2(0.002, 0.002), vec2(0.998, 0.998));
		float ht = texture2DLod(s_meshDetail, tap_uv, shadow_mip).a;
		float slope = (ht - h0 - 0.024) / (step_d * 18.0);
		max_slope = max(max_slope, slope);
		step_d *= 1.85;
	}
	float occ = smoothstep(0.22, 1.05, max_slope / max(sun_ndl, 0.25));
	float apron_fade = is_dry_front ? (1.0 - smoothstep(0.84, 0.94, uv.y)) : 1.0;
	float fade = smoothstep(0.02, 0.24, sun_ndl) * smoothstep(0.14, 0.22, uv.y) * apron_fade;
	return 1.0 - 0.30 * occ * fade;
}

// Live surface weathering on 3D cliffs (wetness, rain shimmer, dust, map-continuous snow dusting, subtle ion rim).
vec3 Cliff_Weather(vec3 color, vec3 wnorm, vec4 msk, vec2 px, vec3 W)
{
	vec4 wx = u_meshParams[24];
	float ion_edge = u_meshParams[26].w;
	if (wx.x + wx.z + wx.w + ion_edge <= 0.001) {
		return color;
	}
	float up = smoothstep(0.35, 0.85, wnorm.z) * mix(0.25, 1.0, smoothstep(0.35, 0.95, msk.a));
	float no_snow = smoothstep(0.08, 0.30, msk.g * u_meshParams[23].z);
	float cell_lit = dot(u_meshParams[2].rgb, vec3(0.299, 0.587, 0.114));
	float amb = min(u_meshParams[25].x, cell_lit);
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	float lit_level = amb * (0.55 + 0.45 * clamp(2.0 * lum / max(amb, 0.05), 0.0, 1.0));

	if (wx.x > 0.001) {
		float wet = wx.x;
		float sheen_mod = mix(0.65, 1.35, 1.0 - clamp(msk.b, 0.08, 0.95)) * mix(0.35, 1.0, msk.a);
		color = max(mix(vec3(lum, lum, lum), color, 1.0 + 0.12 * wet), vec3(0.0, 0.0, 0.0)) * (1.0 - 0.07 * wet);
		float flick = 1.0 + 0.50 * wx.y * sin(px.x * 1.7 + px.y * 2.3 + u_meshParams[25].y * 0.9);
		color += vec3(0.80, 0.88, 1.0) * (0.10 * wet * up * sheen_mod * lit_level * flick);
	}
	if (wx.w > 0.001) {
		float dust = wx.w * 0.30 * mix(0.45, 1.0, up) * (1.0 - 0.65 * no_snow);
		color = mix(color, vec3(0.66, 0.55, 0.40) * u_meshParams[26].rgb * lit_level, dust);
	}
	if (wx.z > 0.001) {
		float grain = Cliff_Noise(W.xy * 18.0 + W.z * vec2(4.2, 7.1));
		float snow = wx.z * 0.55 * up * (1.0 - no_snow) * (1.0 - 0.25 * grain);
		color = mix(color, vec3(0.76, 0.80, 0.86) * u_meshParams[26].rgb * lit_level, snow);
	}
	if (ion_edge > 0.001) {
		vec3 to_viewer = vec3(0.6123724, -0.6123724, 0.5);
		float rim = pow(1.0 - clamp(dot(wnorm, to_viewer), 0.0, 1.0), 2.2);
		float jit = mod(floor(u_meshParams[27].w * 24.0), 512.0) + u_meshParams[25].w * 97.0;
		float flicker = smoothstep(0.68, 0.96, Cliff_Hash(floor(px / 3.0) + vec2(jit * 1.7, u_meshParams[25].w * 31.0)));
		float sheen_w = 0.35 + 0.65 * (1.0 - clamp(msk.b, 0.08, 0.95));
		color += u_meshParams[27].rgb * (ion_edge * sheen_w * rim * flicker);
	}
	return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

// Core cliff lighting equation shared by fine and broad (zoom Later_Light) evaluations.
// geom_n is the smooth geometric vertex normal (used for snow/frost/moss upward-ledge masks and slope masks
// so high-frequency normal-map texels never pop into noisy B&W stipple in shadows).
vec3 Cliff_Lit_Core(vec3 wnorm, vec3 geom_n, vec4 alb, vec4 msk, float h0, float rock_alpha, vec3 W, vec2 uv, float height, float shadow_vis, float sun_occ, float far_t, vec2 px)
{
	vec3 to_viewer = vec3(0.6123724, -0.6123724, 0.5);
	float rough = clamp(msk.b, 0.08, 0.95);
	vec3 base = alb.rgb;
	vec3 shade_n = wnorm;
	bool natural = u_meshParams[28].w > 1.5;
	bool is_dry_front = (u_meshParams[28].w > 1.5 && u_meshParams[28].w < 2.5);
	bool is_rim = u_meshParams[28].w > 3.5;
	float rim_blend = 0.0;
	float rim_saddle = 0.0;
	float brow_feather = 0.0;
	float apron_blend = 0.0;
	float apron_feather = 0.0;

	vec3 raw_ground = (u_cliffGround.a > 0.5) ? u_cliffGround.rgb : vec3(0.48, 0.39, 0.24);
	float geo_kind = u_cliffGeo[0].x;
	bool geo_sand    = (geo_kind > 0.5 && geo_kind < 1.5);
	bool geo_painted = (geo_kind > 1.5 && geo_kind < 2.5);
	bool geo_vit     = (geo_kind > 2.5 && geo_kind < 3.5);
	bool geo_snow    = (geo_kind > 3.5 && geo_kind < 4.5);
	bool geo_taiga   = (geo_kind > 4.5 && geo_kind < 5.5);
	bool geo_pnw     = (geo_kind > 5.5 && geo_kind < 6.5);
	bool geo_kanto   = (geo_kind > 6.5 && geo_kind < 7.5);
	bool geo_okutama = (geo_kind > 7.5);
	float is_snow_th = geo_snow ? 1.0 : step(1.5, u_cliffGround.a);

	// Map-space sculptural rock planes + geological strata/fluting + biome-accurate shelf & brow wrap
	// (natural rock only; preserves architectural Tokyo concrete when u_meshParams[28].w <= 1.5).
	if (natural) {
		float edge_fade = 1.0 - smoothstep(0.12, 0.92, rock_alpha);
		rim_blend = 1.0 - smoothstep(0.05, is_rim ? 0.34 : 0.22, uv.y);
		brow_feather = edge_fade * step(uv.y, 0.5);
		if (is_dry_front) {
			if (geo_snow) {
				apron_blend = max(smoothstep(0.76, 0.975, uv.y), 1.0 - smoothstep(0.0, 11.5, max(height, 0.0)));
			} else {
				apron_blend = max(smoothstep(0.84, 0.985, uv.y), 1.0 - smoothstep(0.0, 8.5, max(height, 0.0)));
			}
			apron_feather = edge_fade * step(0.5, uv.y);
		}
		float em_mask = 1.0 - smoothstep(0.12, 0.45, msk.g);
		if (u_meshParams[24].x <= 0.005) {
			rough = max(rough, u_cliffGeo[1].x * em_mask);
		}
		float m1 = Cliff_Noise(W.xy * 0.15 + vec2(3.7, 11.3)) - 0.5;
		float m2 = Cliff_Noise(W.xy * 0.38 + vec2(27.1, 5.9)) - 0.5;
		float macro = 0.65 * m1 + 0.35 * m2;
		float hue_n = Cliff_Noise(W.xy * 0.21 + vec2(41.3, 19.7)) - 0.5;
		float base_lum = dot(base, vec3(0.299, 0.587, 0.114));
		// Keep bright snow caps clean while giving rock faces rich multi-cell value and subtle warm/cool mineral drift.
		float not_snow = 1.0 - smoothstep(0.62, 0.86, base_lum);
		float luma_gain = 1.0 + 0.26 * macro * mix(0.45, 1.0, not_snow);
		vec3 mineral_tint = vec3(1.0 + 0.08 * hue_n * not_snow, 1.0 + 0.02 * hue_n * not_snow, 1.0 - 0.09 * hue_n * not_snow);
		base *= luma_gain * mineral_tint;

		// Continuous geological strata across adjacent pieces, corners, and 8x8 chunks (smooth geometric slope mask).
		float face_w = (1.0 - smoothstep(0.55, 0.88, geom_n.z)) * smoothstep(0.08, 0.20, uv.y);
		float dip = 0.55 * (Cliff_Noise(W.xy * 0.12 + vec2(8.4, 21.6)) - 0.5) + 0.22 * m2;
		float kanto_tilt = geo_kanto ? (0.25 * (W.x * 0.72 + W.y * 0.69)) : 0.0;
		float okutama_fold = geo_okutama ? (0.65 * sin(W.x * 0.85 - W.y * 0.70 + m1 * 2.4)) : 0.0;
		float painted_dip = 0.14 * m1 + 0.06 * m2;
		float bed_coord = geo_painted ? (W.z + painted_dip) : (W.z + kanto_tilt + okutama_fold + dip * u_cliffGeo[0].z);
		float strata_z = bed_coord * u_cliffGeo[0].y;
		float band = sin(strata_z * 3.14159265) * 0.68 + sin(strata_z * 6.3 + 1.3) * 0.32;
		float strata_amp = geo_painted ? 0.065 : u_cliffGeo[0].w;
		float band_cap = geo_sand ? mix(1.0, 0.55, smoothstep(0.50, 0.80, base_lum)) : 1.0;
		base *= (1.0 + strata_amp * band * face_w * mix(0.4, 1.0, not_snow) * band_cap * em_mask);
		if (geo_sand) {
			// Harmonize sandstone strata highlights with warm red-ochre/buff earth (never pale yellow-white).
			vec3 g_hue = raw_ground / max(dot(raw_ground, vec3(0.299, 0.587, 0.114)), 0.15);
			vec3 sand_hi = mix(vec3(1.05, 0.96, 0.88), clamp(g_hue, vec3(0.76, 0.68, 0.62), vec3(1.22, 1.00, 0.86)), 0.55);
			base *= mix(vec3(1.0, 1.0, 1.0), sand_hi, max(band, 0.0) * face_w * not_snow * 0.65 * em_mask);
		} else {
			base *= mix(vec3(1.0, 1.0, 1.0), vec3(1.03, 1.005, 0.96), max(band, 0.0) * face_w * not_snow * em_mask);
		}
		rough = clamp(rough - 0.04 * band * face_w * em_mask, 0.16, 0.95);

		if (geo_painted) {
			// True continuous world-space W.z horizontal Painted-Hills strata harmonized with native Badlands BAND:
			// Warm terracotta, ochre, warm volcanic ash-cream/pearl-grey, warm dusty rose-mauve, and buff marl.
			float pz = W.z + painted_dip;
			float ph = fract(pz * 0.50 + 0.14);
			vec3 c_terra = vec3(0.65, 0.32, 0.20);
			vec3 c_ochre = vec3(0.72, 0.47, 0.28);
			vec3 c_ash   = vec3(0.72, 0.69, 0.65);
			vec3 c_rose  = vec3(0.56, 0.35, 0.33);
			vec3 c_buff  = vec3(0.74, 0.60, 0.44);
			vec3 band_col = c_terra;
			band_col = mix(band_col, c_ochre, smoothstep(0.08, 0.20, ph) * (1.0 - smoothstep(0.24, 0.34, ph)));
			band_col = mix(band_col, c_ash,   smoothstep(0.28, 0.36, ph) * (1.0 - smoothstep(0.42, 0.50, ph)));
			band_col = mix(band_col, c_rose,  smoothstep(0.52, 0.62, ph) * (1.0 - smoothstep(0.70, 0.80, ph)));
			band_col = mix(band_col, c_buff,  smoothstep(0.76, 0.83, ph) * (1.0 - smoothstep(0.87, 0.94, ph)));
			float rel_lum = clamp(0.45 + 1.10 * dot(base, vec3(0.299, 0.587, 0.114)), 0.48, 1.32);
			float micro_lam = 1.0 + 0.055 * sin(pz * 22.0 + 0.5 * m2);
			vec3 strata_rgb = clamp(band_col * rel_lum * micro_lam, vec3(0.03, 0.03, 0.03), vec3(1.0, 1.0, 1.0));
			float paint_w = face_w * (1.0 - smoothstep(0.0, 0.65, rim_blend)) * (1.0 - 0.75 * apron_blend) * em_mask;
			base = mix(base, strata_rgb, 0.84 * paint_w);
		} else if (geo_kanto) {
			// Miura/Kazusa warm buff-grey tuffaceous siltstone + crisp thin pale-cream volcanic tephra key-beds.
			base *= mix(vec3(1.0, 1.0, 1.0), vec3(1.04, 1.01, 0.94), 0.38 * face_w * (1.0 - rim_blend) * em_mask);
			float ash_ph = fract((W.z + kanto_tilt + dip * 0.45) * 0.62 + 0.37);
			float tephra = smoothstep(0.055, 0.0, abs(ash_ph - 0.5)) * face_w * (1.0 - rim_blend) * em_mask;
			vec3 tephra_col = vec3(0.68, 0.64, 0.54) * clamp(0.75 + 0.45 * base_lum, 0.65, 1.15);
			base = mix(base, tephra_col, 0.38 * tephra);
			rough = mix(rough, max(rough, 0.86), 0.70 * tephra);
		} else if (geo_okutama) {
			// Okutama/Chichibu cool dark greenish-slate folded chert & andesite undertone.
			base *= mix(vec3(1.0, 1.0, 1.0), vec3(0.93, 0.99, 0.97), 0.35 * face_w * (1.0 - rim_blend) * em_mask);
		}

		// Vertical moisture/runoff darkening in concave crevices & lower wall (zero on arid sandstone/badlands).
		if (u_cliffGeo[1].w > 0.005) {
			float cavity = 1.0 - msk.a;
			float low_wall = is_dry_front ? (1.0 - smoothstep(0.4, 3.0, W.z - u_meshParams[17].z)) : 0.0;
			float streak_n = Cliff_Noise(W.xy * 1.35 + vec2(W.z * 0.08, 17.2));
			float damp = smoothstep(0.44, 0.84, streak_n) * clamp(cavity * 1.25 + low_wall * 0.35, 0.0, 1.0)
				* face_w * not_snow * (1.0 - apron_blend) * em_mask;
			float damp_k = clamp(0.65 * u_cliffGeo[1].w * damp, 0.0, 0.85);
			base *= mix(vec3(1.0, 1.0, 1.0), vec3(0.84, 0.87, 0.89), damp_k);
			rough = clamp(rough - 0.06 * u_cliffGeo[1].w * damp, 0.14, 0.95);
		}

		// Broad & medium sculptural geological planes (0.65 & 1.6 cycles/cell) — breaks 4x tiling
		// cleanly without choppy high-frequency salt-and-pepper static.
		vec2 pA = vec2(W.x * 0.86602540 - W.y * 0.5, W.z * 1.10 + W.y * 0.35);
		vec2 pB = vec2(W.x * 0.5 + W.y * 0.86602540, W.z * 1.10 - W.x * 0.35);
		vec3 f1 = Cliff_Noised(pA * 0.65 + vec2(5.2, 17.8));
		vec3 f2 = Cliff_Noised(pB * 1.60 + vec2(23.4, 8.1));
		float fine_n = Cliff_Noise(pA * 4.5 + vec2(14.7, 39.2)) - 0.5;
		float r1 = 1.0 - abs(f1.x * 2.0 - 1.0);
		float r2 = 1.0 - abs(f2.x * 2.0 - 1.0);
		float crack = smoothstep(0.76, 0.97, 0.58 * r1 + 0.42 * r2) * face_w * (1.0 - rim_blend) * (1.0 - apron_blend) * em_mask;
		float med_var = (f1.x - 0.5) * 0.14 + (f2.x - 0.5) * 0.08 + fine_n * mix(0.035, 0.015, far_t);
		base *= (1.0 + med_var * mix(0.35, 1.0, not_snow)) * (1.0 - 0.12 * crack * mix(0.35, 1.0, not_snow));
		rough = clamp(rough + 0.07 * (f2.x - 0.5) + 0.06 * crack, 0.14, 0.95);

		vec3 g1 = vec3(0.86602540 * f1.y, -0.5 * f1.y + 0.35 * f1.z, 1.10 * f1.z);
		vec3 g2 = vec3(0.5 * f2.y - 0.35 * f2.z, 0.86602540 * f2.y, 1.10 * f2.z);
		vec3 gW = 0.62 * g1 + 0.38 * g2;
		float bump_amp = mix(0.085, 0.035, far_t) * (1.0 - 0.85 * rim_blend) * (1.0 - 0.75 * apron_blend) * mix(0.45, 1.0, not_snow);
		vec3 g_tan = gW - shade_n * dot(gW, shade_n);
		shade_n = normalize(shade_n + g_tan * bump_amp);

		// Vertical rainwater fluting / erosion rills on sandstone & painted badlands (land18/land19 look).
		if (u_cliffGeo[1].z > 0.005) {
			float rill_h1 = Cliff_Noise(vec2(W.x * 5.5 - W.y * 5.5, W.x * 1.8 + W.y * 1.8 + W.z * 0.18));
			float rill_h2 = Cliff_Noise(vec2(W.x * 11.0 + W.y * 11.0, W.z * 0.22 + 7.4));
			float rill_r = 0.65 * (1.0 - abs(rill_h1 * 2.0 - 1.0)) + 0.35 * (1.0 - abs(rill_h2 * 2.0 - 1.0));
			float rill_gully = smoothstep(0.40, 0.92, rill_r);
			float flute_w = u_cliffGeo[1].z * face_w * (1.0 - rim_blend) * (1.0 - 0.70 * apron_blend) * mix(1.0, 0.45, far_t) * em_mask;
			base *= (1.0 - flute_w * (rill_gully - 0.30));
			vec2 fl_d = vec2(rill_h1 - 0.5, rill_h2 - 0.5);
			vec3 fl_n = vec3(fl_d.x - fl_d.y, fl_d.x + fl_d.y, 0.0);
			shade_n = normalize(shade_n + (fl_n - shade_n * dot(fl_n, shade_n)) * (0.45 * flute_w));
		}

		// Calibrated terrain-matched earth albedo: renders to raw_ground * u_meshParams[2].rgb
		// on a flat sunlit plateau (n = +Z, ao = 1), matching mud/grass/sand/snow at any hour.
		vec3 flat_k = Cliff_Contrast(Cliff_Key(vec3(0.0, 0.0, 1.0)) / Cliff_Key(to_viewer));
		vec3 inv_flat = vec3(1.0, 1.0, 1.0) / max(flat_k, vec3(0.35, 0.35, 0.35));
		vec3 ground_alb = raw_ground * inv_flat;
		float earth_tex = (f2.x - 0.5) * 0.15 + (Cliff_Noise(W.xy * 7.2 + vec2(3.1, 19.4)) - 0.5) * 0.09;
		vec3 soil_alb = clamp(ground_alb * (1.0 + earth_tex), vec3(0.02, 0.02, 0.02), vec3(1.0, 1.0, 1.0));
		float h_rock = (h0 < 0.992) ? h0 : 0.5;

		// 1. Biome-accurate upward-facing ledge / shelf fill driven strictly by smooth geometric normal geom_n.z
		//    and low-frequency map-space drift noise (NEVER high-frequency bumped.z normal texels!).
		float snow_prot = mix(1.0, not_snow, is_snow_th);
		float drift_n = Cliff_Noise(W.xy * 1.10 + vec2(W.z * 0.35, 29.3));
		float shelf_n2 = Cliff_Noise(W.xy * 2.15 + vec2(11.7, W.z * 0.50));
		float up_geo = smoothstep(0.42, 0.80, geom_n.z);
		float up_s = up_geo * smoothstep(0.16, 0.28, uv.y);
		float h_pocket = mix(1.0, 0.45, smoothstep(0.45, 0.85, h_rock));

		if (geo_snow) {
			// Crisp bright wind-packed alpine snowdrifts on smooth geometric ledges ONLY (zero B&W shadow stippling!).
			float drift = up_geo * smoothstep(0.14, 0.28, uv.y) * smoothstep(0.24, 0.74, drift_n) * em_mask;
			vec3 snow_alb = clamp(vec3(0.84, 0.88, 0.93) * inv_flat * (1.0 + 0.04 * (shelf_n2 - 0.5)), vec3(0.1, 0.1, 0.1), vec3(1.0, 1.0, 1.0));
			base = mix(base, snow_alb, 0.76 * drift);
			vec3 snow_n = normalize(mix(geom_n, vec3(0.0, 0.0, 1.0), 0.35));
			shade_n = normalize(mix(shade_n, snow_n, 0.68 * drift));
			rough = mix(rough, max(rough, 0.90), 0.78 * drift);
		} else if (geo_taiga) {
			// Boreal shield: pale sage-grey arctic lichen patches + crisp frost dusting on geometric shelves.
			float lichen = smoothstep(0.24, 0.70, geom_n.z) * smoothstep(0.14, 0.26, uv.y) * smoothstep(0.42, 0.80, shelf_n2) * em_mask;
			vec3 lichen_alb = clamp(vec3(0.50, 0.55, 0.45) * inv_flat * (1.0 + 0.10 * earth_tex), vec3(0.05, 0.05, 0.05), vec3(1.0, 1.0, 1.0));
			base = mix(base, lichen_alb, 0.36 * lichen);
			float frost = up_s * smoothstep(0.32, 0.78, drift_n) * em_mask;
			vec3 frost_alb = clamp(vec3(0.78, 0.83, 0.88) * inv_flat, vec3(0.1, 0.1, 0.1), vec3(1.0, 1.0, 1.0));
			base = mix(base, frost_alb, 0.40 * frost);
			rough = mix(rough, max(rough, 0.88), max(0.55 * lichen, 0.70 * frost));
		} else if (geo_pnw) {
			// Cascade/Coast-Range thick emerald-olive moss & fern carpet pooling on upward shelves & overhanging brows.
			float moss_s = smoothstep(0.34, 0.78, geom_n.z) * smoothstep(0.14, 0.26, uv.y) * smoothstep(0.20, 0.70, drift_n) * h_pocket * em_mask;
			vec3 moss_alb = clamp(mix(vec3(0.22, 0.33, 0.12), vec3(0.31, 0.40, 0.15), shelf_n2) * inv_flat * (1.0 + 0.14 * earth_tex), vec3(0.02, 0.02, 0.02), vec3(1.0, 1.0, 1.0));
			base = mix(base, moss_alb, 0.62 * moss_s);
			rough = mix(rough, max(rough, 0.90), 0.75 * moss_s);
		} else if (geo_kanto) {
			// Tokyo BLUFF/GROW: reddish-brown Kanto loam + humid dark-green Japanese moss clinging to ledges.
			float ledge_w = smoothstep(0.36, 0.80, geom_n.z) * smoothstep(0.15, 0.26, uv.y) * smoothstep(0.24, 0.74, drift_n) * h_pocket * em_mask;
			vec3 kanto_loam = vec3(0.34, 0.24, 0.15);
			vec3 kanto_moss = vec3(0.21, 0.32, 0.13);
			vec3 kanto_fill = clamp(mix(kanto_loam, kanto_moss, smoothstep(0.35, 0.72, shelf_n2)) * inv_flat * (1.0 + 0.14 * earth_tex), vec3(0.02, 0.02, 0.02), vec3(1.0, 1.0, 1.0));
			base = mix(base, kanto_fill, 0.50 * ledge_w);
			rough = mix(rough, max(rough, 0.90), 0.72 * ledge_w);
		} else if (geo_okutama) {
			// Tokyo WOODS: heavy humid Japanese cedar-moss & dark forest loam draping chert ledges.
			float oku_w = smoothstep(0.32, 0.76, geom_n.z) * smoothstep(0.14, 0.26, uv.y) * smoothstep(0.18, 0.68, drift_n) * h_pocket * em_mask;
			vec3 oku_moss = mix(vec3(0.19, 0.30, 0.12), vec3(0.26, 0.20, 0.13), smoothstep(0.55, 0.88, shelf_n2));
			vec3 oku_fill = clamp(oku_moss * inv_flat * (1.0 + 0.14 * earth_tex), vec3(0.02, 0.02, 0.02), vec3(1.0, 1.0, 1.0));
			base = mix(base, oku_fill, 0.64 * oku_w);
			rough = mix(rough, max(rough, 0.91), 0.78 * oku_w);
		} else {
			// GRANITE (exact TEM baseline 0.36), SANDSTONE / PAINTED_BAD (arid sand dust 0.42), VITRIFIED (sparse ash 0.22).
			float shelf_amp = (geo_sand || geo_painted) ? 0.42 : (geo_vit ? 0.22 : 0.36);
			float shelf_dust = up_s * smoothstep(0.28, 0.76, drift_n) * h_pocket * snow_prot * (1.0 - 0.65 * is_snow_th) * em_mask;
			base = mix(base, soil_alb, shelf_amp * shelf_dust);
			rough = mix(rough, max(rough, (geo_sand || geo_painted) ? 0.92 : 0.88), 0.65 * shelf_dust);
		}

		// 2. Plateau brow wrap (front crests + sculpted rear rims):
		//    - Thin alpha-feathered edge (rock_alpha < 0.92, ~4-6px) dissolves cleanly into plateau earth (88-92%).
		//    - Front cliffs keep real brow rock ridges with height-keyed crevice dust <= 45% (zero flat clay tape!).
		//    - Sculpted rear rims (u_meshParams[28].w > 3.5) dissolve recessed/shallow saddles cleanly across the
		//      brow-to-lip fold without dark grey crease lines while proud rock outcrops stand cleanly out of ground.
		//    - Faint rock-fissure glow NEVER blocks plateau brow wrapping (only intense crystal spikes on uv.y > 0.22).
		if (rim_blend > 0.001 || brow_feather > 0.001) {
			if (is_rim) {
				float lobe_n = Cliff_Noise(W.xy * 0.68 + vec2(17.3, 5.9));
				float low_h = smoothstep(0.50, 0.18, h_rock);
				float top_w = smoothstep(0.18, 0.72, geom_n.z);
				rim_saddle = rim_blend * top_w * clamp(low_h * 0.85 + smoothstep(0.62, 0.22, lobe_n) * 0.65, 0.0, 1.0);
			}
			float norm_w = clamp(max(max(0.42 * rim_blend, 0.90 * rim_saddle), 0.88 * brow_feather), 0.0, 0.92);
			vec3 relaxed = mix(shade_n, vec3(0.0, 0.0, 1.0), norm_w);
			shade_n = (dot(relaxed, relaxed) > 1.0e-4) ? normalize(relaxed) : vec3(0.0, 0.0, 1.0);
			rough = mix(rough, max(rough, 0.90), max(max(0.55 * rim_blend, 0.92 * rim_saddle), brow_feather));
			float rock_rib = smoothstep(0.35, 0.78, h_rock);
			float crevice_dust = (geo_snow ? 0.62 : 0.45) * rim_blend * (1.0 - 0.72 * rock_rib);
			float sand_brow_harm = geo_sand ? (0.28 * rim_blend * smoothstep(0.48, 0.78, base_lum)) : 0.0;
			float brow_soil = clamp(max(max(max(crevice_dust, sand_brow_harm), 0.92 * rim_saddle), 0.90 * brow_feather), 0.0, 0.92);
			vec3 brow_col = soil_alb;
			if (geo_pnw || geo_okutama) {
				vec3 edge_moss = clamp(vec3(0.22, 0.33, 0.12) * inv_flat * (1.0 + 0.12 * earth_tex), vec3(0.02, 0.02, 0.02), vec3(1.0, 1.0, 1.0));
				brow_col = mix(mix(soil_alb, edge_moss, 0.38 * smoothstep(0.30, 0.75, drift_n)), soil_alb, max(brow_feather, 0.78 * rim_saddle));
			}
			float brow_keep = (geo_snow || geo_taiga) ? 1.0 : mix(0.35, 1.0, snow_prot);
			float brow_em = 1.0 - smoothstep(0.45, 0.65, msk.g) * step(0.22, uv.y);
			base = mix(base, brow_col, brow_soil * brow_keep * brow_em);
		}

		// 3. Flared basal talus/scree apron (dry front walls only): height-keyed colluvium wash climbs
		//    the flared slope; on ALPINE_SNOW, wind-packed basal snowbanks blend smoothly without serrated dark teeth.
		if (is_dry_front && (apron_blend > 0.001 || apron_feather > 0.001)) {
			float apron_outer = max(smoothstep(geo_snow ? 0.80 : 0.90, geo_snow ? 0.96 : 0.99, uv.y), apron_feather);
			float toe_rel_w = (geo_snow ? 0.85 : 0.55) * apron_outer;
			vec3 toe_rel = mix(shade_n, vec3(0.0, 0.0, 1.0), toe_rel_w);
			shade_n = (dot(toe_rel, toe_rel) > 1.0e-4) ? normalize(toe_rel) : vec3(0.0, 0.0, 1.0);
			rough = mix(rough, max(rough, 0.90), max((geo_snow ? 0.80 : 0.60) * apron_blend, apron_feather));
			float toe_soil;
			vec3 toe_earth;
			if (geo_snow) {
				float snow_bank = smoothstep(0.05, 0.88, apron_blend) * mix(0.68, 1.0, smoothstep(0.10, 0.60, geom_n.z)) * (0.86 + 0.14 * drift_n);
				toe_soil = clamp(max(0.92 * snow_bank, 0.95 * apron_feather), 0.0, 0.96);
				toe_earth = soil_alb * mix(1.0, 0.92, smoothstep(0.76, 0.96, uv.y) * (1.0 - 0.50 * sun_occ));
			} else {
				float slope_catch = mix(0.55, 1.0, smoothstep(0.15, 0.68, geom_n.z));
				float rock_rib = smoothstep(0.32, 0.78, h_rock);
				float scree_dust = 0.58 * apron_blend * slope_catch * (1.0 - 0.62 * rock_rib);
				toe_soil = clamp(max(scree_dust, 0.88 * apron_feather), 0.0, 0.90);
				toe_earth = soil_alb * mix(1.0, 0.70, smoothstep(0.76, 0.98, uv.y) * (1.0 - 0.50 * sun_occ) * (1.0 - 0.45 * is_snow_th));
			}
			float toe_keep = (geo_snow || geo_taiga) ? 1.0 : mix(0.35, 1.0, snow_prot);
			base = mix(base, toe_earth, toe_soil * toe_keep * em_mask);
		}
		base = clamp(base, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}

	if (u_meshParams[24].x > 0.005) {
		float up_wet = smoothstep(0.35, 0.85, shade_n.z) * mix(0.25, 1.0, smoothstep(0.35, 0.95, msk.a));
		rough = mix(rough, min(rough, 0.22), clamp(u_meshParams[24].x * up_wet * 0.75, 0.0, 1.0));
	}

	// Balanced sculptural AO on rock faces; skip lower-foot Contact_AO on high-plateau rear rims (z=0 is the hilltop!)
	// and lift harsh crevice AO across plateau brow, rear-rim saddles & snowbanks.
	float contact_ao = is_rim ? 1.0 : Cliff_Contact_AO(shade_n, height);
	float ao = mix(is_rim ? 0.62 : 0.50, 1.0, msk.a) * contact_ao;
	if (natural && (rim_blend > 0.001 || brow_feather > 0.001)) {
		float rim_ao_hi = max(mix(0.84, 0.95, brow_feather), 0.95 * rim_saddle);
		ao = mix(ao, max(ao, rim_ao_hi), max(max(rim_blend, rim_saddle), brow_feather));
	}
	if (is_dry_front && (apron_blend > 0.001 || apron_feather > 0.001)) {
		float apron_ao_hi = geo_snow ? 0.94 : 0.80;
		float apron_ao_w = max(smoothstep(geo_snow ? 0.78 : 0.86, geo_snow ? 0.95 : 0.98, uv.y), apron_feather);
		ao = mix(ao, max(ao, apron_ao_hi), apron_ao_w);
	}

	float eff_vis = is_rim ? mix(shadow_vis, max(shadow_vis, 0.88), 0.75 * rim_saddle) : shadow_vis;
	float shade = Cliff_Key_Lit(shade_n, eff_vis) / Cliff_Key(to_viewer);
	vec3 k = Cliff_Contrast(shade);
	float shadow_side = 1.0 - clamp(dot(shade_n, u_meshParams[3].xyz), 0.0, 1.0) * eff_vis;
	// Subtle warm ground-bounce in lower hemisphere (cool snow-reflected ice fill on alpine snow/taiga).
	vec3 g_bounce = mix(vec3(1.02, 0.99, 0.95), raw_ground / max(dot(raw_ground, vec3(0.299, 0.587, 0.114)), 0.15), 0.28 * (1.0 - is_snow_th));
	g_bounce = mix(g_bounce, vec3(0.96, 1.00, 1.07), is_snow_th);
	vec3 hemi = mix(g_bounce, vec3(0.96, 0.99, 1.05), clamp(shade_n.z * 0.5 + 0.5, 0.0, 1.0));
	k *= mix(vec3(1.0, 1.0, 1.0), hemi, 0.58 * shadow_side);

	// Preserve cool sky-blue tint in snow-theater terrain sun shadows.
	if (sun_occ > 0.005 && (u_cliffSunPage.z > 0.5 || geo_snow)) {
		k *= mix(vec3(1.0, 1.0, 1.0), vec3(0.94, 0.99, 1.12), sun_occ);
	}

	float ndh = max(dot(shade_n, normalize(u_meshParams[3].xyz + to_viewer)), 0.0);
	vec3 sun = u_meshParams[9].rgb * u_meshParams[3].w * mix(1.0, eff_vis, 0.90);
	float cryst_em = 1.0 - smoothstep(0.12, 0.45, msk.g);
	float spec_gain = (natural && u_meshParams[24].x <= 0.005) ? mix(0.32, u_cliffGeo[1].y, cryst_em) : 0.28;
	vec3 paint = base * k + sun * Cliff_Sheen(base) * (pow(ndh, mix(36.0, 5.0, rough)) * (1.0 - rough) * spec_gain);

	vec3 lit = paint * ao * u_meshParams[2].rgb;
	vec3 emis_keep = base * (msk.g * 1.15 * u_meshParams[23].z * (1.0 - brow_feather));
	lit = clamp(max(lit, emis_keep), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	lit = Cliff_Own_Light(max(Cliff_Weather(lit, shade_n, msk, px, W), emis_keep), emis_keep);
	return clamp(lit, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

// Single authoritative cliff surface evaluator shared across Mode 0, Mode 2 own-colour, Mode 11 mirror, tile, and zoom.
// All derivatives and texture2DBias reads happen unconditionally at the top for strict D3D11 FXC compliance.
vec3 Cliff_Surface_Full(vec2 uv, vec3 wnorm_raw, vec3 vnorm_raw, vec4 place,
	out vec3 out_wnorm, out vec3 out_bumped, out vec4 out_alb, out vec4 out_msk, out float out_h0, out float out_rock_alpha, out vec3 out_W,
	out float out_far_t, out float out_shadow_vis, out float out_sun_occ)
{
	vec3 vpos = vec3(place.x, -place.y, place.w);
	vec3 p1 = dFdx(vpos);
	vec3 p2 = dFdy(vpos);
	vec2 t1 = dFdx(uv);
	vec2 t2 = dFdy(uv);

	vec2 tex_size = max(u_meshParams[11].yz, vec2(1.0, 1.0));
	vec2 across = t1 * tex_size;
	vec2 down = t2 * tex_size;
	float texels = sqrt(max(dot(across, across), dot(down, down)));
	float far_t = smoothstep(8.0, 28.0, texels);
	// Gentle positive detail mip bias calms pixel-scale fuzz at 4x so sculpted planes lead.
	float detail_bias = u_meshParams[9].w + mix(0.50, 0.90, far_t);

	vec4 alb = texture2DBias(s_meshAlbedo, uv, u_meshParams[9].w);
	vec4 msk = texture2DBias(s_meshMask, uv, u_meshParams[9].w);
	vec4 detail = texture2DBias(s_meshDetail, uv, detail_bias);

	float side = Cliff_Side(p1, p2, vnorm_raw);
	vec3 wnorm = wnorm_raw * side;
	vec3 vnorm = vnorm_raw * side;

	vec3 c1 = cross(p2, vnorm);
	vec3 c2 = cross(vnorm, p1);
	vec3 tu = c1 * t1.x + c2 * t2.x;
	vec3 tv = c1 * t1.y + c2 * t2.y;
	float det = dot(cross(p1, p2), vnorm);
	float len2 = max(dot(tu, tu), dot(tv, tv));

	vec3 bumped = wnorm;
	float h0 = 1.0;
	if (u_meshParams[11].x > 0.5) {
		h0 = detail.a;
		float weight = mix(0.65, 0.78, far_t);
		vec2 xy = (detail.rg * 255.0 - 128.0) / 127.0 * weight;
		if (len2 >= 1.0e-20) {
			float det_s = (det < 0.0) ? -1.0 : 1.0;
			vec3 d = (tu * xy.x + tv * xy.y) * (det_s / sqrt(len2));
			float ry = 0.5 * d.y - 0.86602540 * d.z;
			vec3 wd = vec3(0.70710678 * (d.x - ry), 0.70710678 * (d.x + ry), 0.86602540 * d.y + 0.5 * d.z);
			bumped = normalize(wnorm * sqrt(max(1.0 - dot(xy, xy), 0.04)) + wd);
		}
	}

	vec3 wpos = Cliff_World_Pos(place);
	vec3 W = Cliff_World_Cells(wpos);

	bool is_dry_front = (u_meshParams[28].w > 1.5 && u_meshParams[28].w < 2.5);
	float rock_alpha = (u_meshParams[28].w > 1.5) ? Cliff_Rock_Cover(uv, W, place.z, is_dry_front) : 1.0;
	float shadow_vis = Mesh_Shadow_Vis(place.xy, place.z, wnorm);
	float sun_occ = Cliff_Sun_Occ(W, wnorm);
	shadow_vis *= (1.0 - 0.72 * sun_occ);
	if (u_meshParams[11].x > 0.5) {
		shadow_vis *= Cliff_Micro_Shadow(uv, h0, wnorm, tu, tv, det, texels, is_dry_front);
	}

	out_wnorm = wnorm;
	out_bumped = bumped;
	out_alb = alb;
	out_msk = msk;
	out_h0 = h0;
	out_rock_alpha = rock_alpha;
	out_W = W;
	out_far_t = far_t;
	out_shadow_vis = shadow_vis;
	out_sun_occ = sun_occ;

	return Cliff_Lit_Core(bumped, wnorm, alb, msk, h0, rock_alpha, W, uv, place.z, shadow_vis, sun_occ, far_t, place.xy - u_meshParams[0].xy);
}
