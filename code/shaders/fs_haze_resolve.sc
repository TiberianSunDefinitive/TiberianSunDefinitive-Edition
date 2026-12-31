$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "viewgrid.sh"

SAMPLER2D(s_haze, 0);
uniform vec4 u_hazeParams0;	// origin x, y (frame pixels), grid w, h
uniform vec4 u_hazeParams1;	// 1 / texture w, 1 / texture h, peak (0..255), origin bottom left
uniform vec4 u_hazeParams2;	// pixels a sample, the sum under a grown field, grid base x, y (world samples)
uniform vec4 u_hazeParams3;	// breathing phase, breathing depth, whitening on bright crests, level curve
uniform vec4 u_hazeParams4;	// isometric cell steps per sample (x, y), night (0..1), game seconds
uniform vec4 u_hazeParams5;	// integrated screen wind (x, y), curl warp (samples), unused
uniform vec4 u_hazeParams6;	// the air over a field: its lean downwind (x, y; samples a pixel of height), height of the mist and of the plumes (pixels)
SAMPLER2D(s_hazeGeom, 1);	// The world's G-buffer (gpumaterial.h).
SAMPLER2D(s_hazeDepth, 2);	// The world's depth target (_RtWorldDepth) for 2.5D skyscraper occlusion.
uniform vec4 u_hazeWorld;	// where it lies in the frame: x, y, 1 / w, 1 / h; without one 1 / w is 0
uniform vec4 u_hazeDepth;	// x: world depth bias, y: depth bound (1), z: geom bound (1), w: what the floor of a dense field keeps of the low layers

// The field's grid at a place in samples: rgb the density of each species, a the ground's lift times the density.
vec4 Haze_Sample4(vec2 rel)
{
	vec2 uv = (clamp(rel, vec2(0.0, 0.0), u_hazeParams0.zw - vec2(1.001, 1.001)) + 0.5) * u_hazeParams1.xy;
	if (u_hazeParams1.w > 0.5) {
		uv.y = 1.0 - uv.y;
	}
	return texture2DLod(s_haze, uv, 0.0);
}

// The world's depth key at a pixel of the world, the picture's edge standing in past it.
float Haze_Key(vec2 at)
{
	vec2 p = Grid_Inside(at, floor(1.0 / u_hazeWorld.zw + 0.5));
	vec2 uv = (p + 0.5) * u_hazeWorld.zw;
	uv.y = (u_hazeParams1.w > 0.5) ? 1.0 - uv.y : uv.y;
	return texture2DLod(s_hazeDepth, uv, 0.0).r * 65535.0 + floor(p.y + 0.5) - floor(at.y + 0.5);
}
#define GROUND_KEY(at) Haze_Key(at)
#include "ground_rise.sh"

float Haze_Sample_Lift(vec4 s, float tot)
{
	return (tot > 1.0e-4) ? clamp((s.a / max(tot, 1.0e-4)) * 256.0, 0.0, 255.0) : 0.0;
}

// "precise": see water_common.sh Wc_Hash. Without it the haze can jump along the edge of a square of its noise.
float Haze_Hash(vec2 p)
{
	precise vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	precise float h = fract((p3.x + p3.y) * p3.z);
	return h;
}

float Haze_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	return mix(mix(Haze_Hash(i), Haze_Hash(ib), u.x), mix(Haze_Hash(ic), Haze_Hash(id), u.x), u.y);
}

vec2 Haze_Rot(vec2 p)
{
	// Fixed 37-degree turn prevents axial grid alignment across noise octaves.
	return vec2(0.7986355 * p.x - 0.6018150 * p.y, 0.6018150 * p.x + 0.7986355 * p.y);
}

// Three octaves of the noise, 0.43, 0.34 and 0.23 of the whole: the broad two at each step of the march, the fine one once a pixel.
float Haze_Broad(vec2 p)
{
	p = Haze_Rot(p);
	float a = Haze_Noise(p);
	p = Haze_Rot(p * 2.03 + vec2(11.3, 5.7));
	return 0.43 * a + 0.34 * Haze_Noise(p);
}

float Haze_Fine(vec2 p)
{
	p = Haze_Rot(Haze_Rot(p) * 2.03 + vec2(11.3, 5.7));
	return 0.23 * Haze_Noise(Haze_Rot(p * 2.07 + vec2(23.1, 17.9)));
}

float Haze_Level(float x)
{
	float k = u_hazeParams3.w;
	return (1.0 - exp(-k * x)) / (1.0 - exp(-k));
}

// How much of the haze height px above a field at lift is seen by a pixel whose surface stands at `surface` (x), and is left over
// ground that lies lower than the field (y). The line of sight is open above the surface: a wall, a cliff or a tank hides what
// is behind and below it and stands clear above the haze.
float Haze_Open(float lift, float height, float surface, float is_solid, float is_ground)
{
	float seen = smoothstep(-10.0, 0.0, lift + height - surface);
	float kept = 1.0 - smoothstep(12.0 + 0.4 * height, 22.0 + 0.7 * height, lift - surface);
	return mix(1.0, seen * mix(1.0, kept, is_ground), is_solid);
}

#define MIST_STEPS 3
#define PLUME_STEPS 4

// The Tiberium field haze (tibglow.h): a glow close to the ground, and the air over the field in steps of height, seen along the
// line of sight: rolling low mist below, rising plumes above it that thin out. A pixel sees at each height the air over another
// place of the ground, further down the screen the higher it is, and further upwind, as the plumes lean with the wind.
void main()
{
	float grid = Grid_Density();
	vec2 p = Grid_Snap(v_texcoord0.xy - 0.5, grid);
	vec2 rel = (p - u_hazeParams0.xy) / u_hazeParams2.x;
	if (rel.x < 0.0 || rel.y < 0.0 || rel.x >= (u_hazeParams0.z - 1.0) || rel.y >= (u_hazeParams0.w - 1.0)) {
		discard;
	}

	// Nothing at the foot and at the head of the line of sight: no field here (a cell's bell is far wider than the slab is high).
	float up = 1.0 / u_hazeParams2.x;		// Samples a pixel of height.
	vec2 step_up = vec2(0.0, up) - u_hazeParams6.xy;
	vec4 s_raw = Haze_Sample4(rel);
	vec3 g_raw = s_raw.rgb;
	float tot_raw = g_raw.x + g_raw.y + g_raw.z;
	vec4 s_top = Haze_Sample4(rel + step_up * u_hazeParams6.w);
	if (max(tot_raw, s_top.x + s_top.y + s_top.z) <= 0.25) {
		discard;
	}

	float crystal = 0.0;
	bool field_px = false;		// A pod, soil or crystal of a field.
	bool ground = false;
	bool has_occluder = false;
	float pixel_height_px = 0.0;
	if (u_hazeWorld.z > 0.0) {
		vec2 world_at = p - u_hazeWorld.xy;
		vec2 guv = (v_texcoord0.xy - u_hazeWorld.xy) * u_hazeWorld.zw;
		if (guv.x > 0.0 && guv.y > 0.0 && guv.x < 1.0 && guv.y < 1.0) {
			vec2 guv_s = vec2(guv.x, (u_hazeParams1.w > 0.5) ? 1.0 - guv.y : guv.y);
			float mark = 0.0;
			float mat_id = 0.0;
			if (u_hazeDepth.z > 0.5) {
				vec4 gb = texture2DLod(s_hazeGeom, guv_s, 0.0);
				mark = floor(gb.a * 255.0 + 0.5);
				field_px = abs(mark - 31.0) < 0.5;
				crystal = field_px ? gb.b : 0.0;
				mat_id = floor(mark / 32.0);
			}
			if (u_hazeDepth.y > 0.5 && u_hazeDepth.z > 0.5) {
				float wy0 = floor(world_at.y + 0.5);		// The map row, as the depth key counts it.
				float depth_key = texture2DLod(s_hazeDepth, guv_s, 0.0).r * 65535.0;
				bool is_bld_body = (abs(mat_id - 2.0) < 0.5) || (abs(mat_id - 5.0) < 0.5);
				bool is_object = (abs(mat_id - 4.0) < 0.5);
				bool is_bld_anim = (abs(mat_id - 6.0) < 0.5);
				ground = abs(mat_id - 1.0) < 0.5 || abs(mat_id - 7.0) < 0.5;
				has_occluder = is_bld_body || is_object || is_bld_anim || ground;

				// Rooftop billboards (gpumaterial.h MAT_BLD_ANIM = 6) use SHAPE_ZREAD without ZWRITE:
				// inherit the roof ZWRITE depth key from 12 px and 24 px downward taps only when the
				// tapped texel is an actual building body/roof, normalized back to wy0 by the clamped row offset.
				if (is_bld_anim) {
					float rim = 0.5 - 0.5 / grid;
					float max_wy = max(floor(1.0 / u_hazeWorld.w + 0.5) - 1.0, 0.0) + rim;
					float wy1 = clamp(world_at.y + 12.0, -rim, max_wy);
					float wy2 = clamp(world_at.y + 24.0, -rim, max_wy);
					float v1 = (wy1 + 0.5) * u_hazeWorld.w;
					float v2 = (wy2 + 0.5) * u_hazeWorld.w;
					vec2 uv1 = vec2(guv_s.x, (u_hazeParams1.w > 0.5) ? 1.0 - v1 : v1);
					vec2 uv2 = vec2(guv_s.x, (u_hazeParams1.w > 0.5) ? 1.0 - v2 : v2);

					float m1 = floor(texture2DLod(s_hazeGeom, uv1, 0.0).a * 255.0 + 0.5);
					float id1 = floor(m1 / 32.0);
					bool bld1 = (abs(id1 - 2.0) < 0.5) || (abs(id1 - 5.0) < 0.5 && m1 > 160.5);
					if (bld1) {
						float k1 = texture2DLod(s_hazeDepth, uv1, 0.0).r * 65535.0 + (floor(wy1 + 0.5) - wy0);
						depth_key = min(depth_key, k1);
					}

					float m2 = floor(texture2DLod(s_hazeGeom, uv2, 0.0).a * 255.0 + 0.5);
					float id2 = floor(m2 / 32.0);
					bool bld2 = (abs(id2 - 2.0) < 0.5) || (abs(id2 - 5.0) < 0.5 && m2 > 160.5);
					if (bld2) {
						float k2 = texture2DLod(s_hazeDepth, uv2, 0.0).r * 65535.0 + (floor(wy2 + 0.5) - wy0);
						depth_key = min(depth_key, k2);
					}
				}
				if (has_occluder && depth_key < 65534.0) {
					float zero = 32768.0 + u_hazeDepth.x;
					pixel_height_px = ground ? Ground_Rise(world_at, zero) : zero - wy0 - depth_key;
				} else {
					has_occluder = false;
				}
			}
		}
	}

	// Isometric ground coordinates in cells (anchored to the map so scrolling never slides the vapor).
	vec2 w = rel + u_hazeParams2.zw;
	vec2 iso_ground = w * u_hazeParams4.xy;
	// The plumes' pattern is less foreshortened than the ground's: they stand up.
	vec2 iso_scale = vec2(u_hazeParams4.x, u_hazeParams4.y * 0.62);
	float night = u_hazeParams4.z;
	float secs = u_hazeParams4.w;

	vec2 flow_bank = u_hazeParams5.xy * vec2(1.0, 2.0);
	vec2 flow_air = u_hazeParams5.xy * vec2(1.2, 1.488) - vec2(0.0, secs * 0.13);

	// Slow swirling curl field bends the density contour and rolls both atmospheric layers.
	vec2 wp = Haze_Rot(iso_ground * 0.45 - flow_bank * 0.08);
	vec2 warp = vec2(
		Haze_Noise(wp) - 0.5,
		Haze_Noise(Haze_Rot(wp) + vec2(17.3, 9.1)) - 0.5
	);

	float lift_raw = Haze_Sample_Lift(s_raw, tot_raw);
	float x_raw = tot_raw / u_hazeParams2.y;
	float lvl_raw = Haze_Level(x_raw);

	float is_solid = has_occluder ? 1.0 : 0.0;
	float is_ground = ground ? 1.0 : 0.0;
	// Each pixel starts at a slightly other height, so that the steps do not show; more than this shows as grain.
	float shift = 0.35 + 0.3 * fract(52.9829189 * fract(dot(gl_FragCoord.xy + vec2(17.0, 43.0), vec2(0.06711056, 0.00583715))));
	vec2 warp_off = warp * vec2(u_hazeParams5.z, u_hazeParams5.z * 0.5);

	// The mist: broad rolling banks, breaking into soft clouds at the rim, thickest on the ground.
	vec2 bank_off = warp * 1.45 - flow_bank * 0.105;
	float bank_fine = Haze_Fine((iso_ground + step_up * (0.35 * u_hazeParams6.z) * u_hazeParams4.xy) * (1.0 / 1.85) + bank_off);
	float bank_n = 0.0;
	float billow = 0.0;
	vec3 g_bank = vec3_splat(0.0);
	float bank_part = 0.0;
	float weights = 0.0;
	LOOP for (int i = 0; i < MIST_STEPS; ++i) {
		float t = (float(i) + shift) * (1.0 / float(MIST_STEPS));
		float height = t * u_hazeParams6.z;
		vec2 off = step_up * height;
		float weight = 1.0 - t * t * (3.0 - 2.0 * t);
		weights += weight;
		vec4 s = Haze_Sample4(rel + off + warp_off);
		float tot = s.x + s.y + s.z;
		float lvl = Haze_Level(tot / u_hazeParams2.y);
		float n = Haze_Broad((iso_ground + off * u_hazeParams4.xy) * (1.0 / 1.85) + bank_off) + bank_fine;
		bank_n += weight * n;
		float soft = smoothstep(0.18, 0.84, n);
		soft = mix(soft * soft, soft, smoothstep(0.06, 0.48, lvl));
		billow += weight * soft;
		float part = weight * pow(max(lvl, 0.0), 0.88) * soft * Haze_Open(Haze_Sample_Lift(s, tot), height, pixel_height_px, is_solid, is_ground);
		g_bank += s.rgb * part;
		bank_part += part;
	}
	bank_n /= weights;
	billow /= weights;
	g_bank /= weights;
	bank_part /= weights;

	// The plumes: finer, curling upward and shearing past the mist, thinning out toward the top.
	vec2 air_off = warp * 1.75 - flow_air * 0.165 + vec2(bank_n - 0.5, 0.5 - bank_n) * 0.70;
	float air_fine = Haze_Fine((w + step_up * (0.35 * u_hazeParams6.w)) * iso_scale * (1.0 / 1.25) + air_off);
	warp_off = warp * vec2(u_hazeParams5.z * 1.15, u_hazeParams5.z * 0.60);
	float plume = 0.0;
	vec3 g_air = vec3_splat(0.0);
	float air_part = 0.0;
	weights = 0.0;
	LOOP for (int j = 0; j < PLUME_STEPS; ++j) {
		float t = (float(j) + shift) * (1.0 / float(PLUME_STEPS));
		float height = t * u_hazeParams6.w;
		vec2 off = step_up * height;
		float weight = smoothstep(-0.15, 0.30, t) * (1.0 - t) * (1.0 - t * t);
		weights += weight;
		vec4 s = Haze_Sample4(rel + off + warp_off);
		float tot = s.x + s.y + s.z;
		float open = weight * Haze_Open(Haze_Sample_Lift(s, tot), height, pixel_height_px, is_solid, is_ground);
		if (tot > 0.25 && open > 0.001) {
			float x = tot / u_hazeParams2.y;
			float puff = smoothstep(0.24, 0.86, Haze_Broad((w + off) * iso_scale * (1.0 / 1.25) + air_off) + air_fine);
			puff = puff * puff * (3.0 - 2.0 * puff);
			plume += weight * puff;
			float part = open * puff * pow(max(Haze_Level(x), 0.0), 0.85) * (0.85 + 0.45 * smoothstep(0.05, 0.38, x) * (1.0 - 0.35 * smoothstep(0.75, 1.45, x)));
			g_air += s.rgb * part;
			air_part += part;
		}
	}
	plume /= weights;
	g_air /= weights;
	air_part /= weights;

	// Slow regional breathing across large fields (1 / BREATH_CELLS = 1 / 7).
	float ph = u_hazeParams3.x;
	float bn = Haze_Noise(Haze_Rot(iso_ground) * (1.0 / 7.0) + vec2(ph, -0.7 * ph));
	float breath = 1.0 + u_hazeParams3.y * (2.0 * bn - 1.0);

	// The glow hugs the ground and is told by the place itself, not by the march.
	float occ_base = 1.0;
	if (has_occluder) {
		occ_base = 1.0 - smoothstep(4.0, 14.0, pixel_height_px - lift_raw);
		if (ground) {
			occ_base *= 1.0 - smoothstep(14.0, 26.0, lift_raw - pixel_height_px);
		}
	}
	float core_lvl = pow(max(lvl_raw, 0.0), 1.85);
	float floor_keep = (ground || field_px) ? mix(1.0, u_hazeDepth.w, smoothstep(0.35, 0.9, lvl_raw)) : 1.0;
	float base_part = core_lvl * mix(0.05, 0.24, night) * occ_base * floor_keep;
	float bank_share = mix(0.85, 0.68, night) * floor_keep;
	float air_share = mix(1.15, 0.52, night) * mix(1.0, floor_keep, 0.5);
	bank_part *= bank_share;
	air_part *= air_share;

	// Species colours: Riparius mint green, Vinifera / Cruentus cyan blue, red.
	vec3 g_col = g_raw * base_part + g_bank * bank_share + g_air * air_share;
	float g_sum = g_col.x + g_col.y + g_col.z;
	if (g_sum <= 0.0001) {
		discard;
	}
	vec3 c = (g_col.x * vec3(0.32, 1.0, 0.52) + g_col.y * vec3(0.22, 0.66, 1.0) + g_col.z * vec3(1.0, 0.30, 0.22)) / g_sum;
	// Deeper chroma in thick low mist folds; purer luminous tone in rising plumes with minimal white-out.
	vec3 c_rich = pow(max(c, vec3(0.0, 0.0, 0.0)), vec3(1.16, 1.16, 1.16));
	float upper_share = clamp(air_part / max(base_part + bank_part + air_part, 0.001), 0.0, 1.0);
	vec3 c_mist = mix(c_rich, c, clamp(0.35 * billow + 0.65 * upper_share, 0.0, 1.0));
	float crest = clamp(plume * 0.65 + smoothstep(0.65, 1.45, x_raw) * 0.45, 0.0, 1.0);
	c_mist = mix(c_mist, vec3(1.0, 1.0, 1.0), u_hazeParams3.z * crest);

	float scale = breath * u_hazeParams1.z / 255.0;
	// Ground core spares HD crystals (0.95); low mist hugs bases (0.80); airborne plumes drift lightly across them (0.45).
	float total_lvl = base_part * (1.0 - 0.95 * crystal)
		+ bank_part * (1.0 - 0.80 * crystal)
		+ air_part * (1.0 - 0.45 * crystal);
	vec3 a_col = c_mist * (total_lvl * scale);
	if (dot(a_col, vec3(1.0, 1.0, 1.0)) <= 0.0005) {
		discard;
	}
	// Dither 8-bit _SceneTarget output so soft low-density vapor tails have no contour banding.
	float dn = (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;
	a_col = clamp(a_col + vec3(dn, dn, dn), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	gl_FragColor = vec4(a_col, 1.0);
}
