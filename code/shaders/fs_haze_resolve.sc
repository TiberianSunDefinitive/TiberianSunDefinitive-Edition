$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

SAMPLER2D(s_haze, 0);
uniform vec4 u_hazeParams0;	// origin x, y (frame pixels), grid w, h
uniform vec4 u_hazeParams1;	// 1 / texture w, 1 / texture h, peak (0..255), origin bottom left
uniform vec4 u_hazeParams2;	// pixels a sample, the sum under a grown field, grid base x, y (world samples)
uniform vec4 u_hazeParams3;	// breathing phase, breathing depth, whitening on bright crests, level curve
uniform vec4 u_hazeParams4;	// isometric cell steps per sample (x, y), night (0..1), game seconds
uniform vec4 u_hazeParams5;	// wind drift unit vector (x, y), curl warp (samples), airborne haze lift (samples)
SAMPLER2D(s_hazeGeom, 1);	// The world's G-buffer (gpumaterial.h).
uniform vec4 u_hazeWorld;	// where it lies in the frame: x, y, 1 / w, 1 / h; without one 1 / w is 0

vec3 Haze_Texel(vec2 ij)
{
	vec2 uv = (ij + 0.5) * u_hazeParams1.xy;
	if (u_hazeParams1.w > 0.5) {
		uv.y = 1.0 - uv.y;
	}
	return texture2DLod(s_haze, uv, 0.0).rgb;
}

vec3 Haze_Sample(vec2 rel)
{
	vec2 mx = u_hazeParams0.zw - vec2(1.001, 1.001);
	vec2 r = clamp(rel, vec2(0.0, 0.0), mx);
	vec2 ij = floor(r);
	vec2 f = r - ij;
	return mix(mix(Haze_Texel(ij), Haze_Texel(ij + vec2(1.0, 0.0)), f.x),
		mix(Haze_Texel(ij + vec2(0.0, 1.0)), Haze_Texel(ij + vec2(1.0, 1.0)), f.x), f.y);
}

float Haze_Hash(vec2 p)
{
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}

float Haze_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
	return mix(mix(Haze_Hash(i), Haze_Hash(i + vec2(1.0, 0.0)), u.x),
		mix(Haze_Hash(i + vec2(0.0, 1.0)), Haze_Hash(i + vec2(1.0, 1.0)), u.x), u.y);
}

vec2 Haze_Rot(vec2 p)
{
	// Fixed 37-degree turn prevents axial grid alignment across noise octaves.
	return vec2(0.7986355 * p.x - 0.6018150 * p.y, 0.6018150 * p.x + 0.7986355 * p.y);
}

float Haze_Fbm3(vec2 p)
{
	float a = Haze_Noise(p);
	p = Haze_Rot(p * 2.03 + vec2(11.3, 5.7));
	float b = Haze_Noise(p);
	p = Haze_Rot(p * 2.07 + vec2(23.1, 17.9));
	float c = Haze_Noise(p);
	return 0.54 * a + 0.30 * b + 0.16 * c;
}

// The Tiberium field haze (tibglow.h): a compact luminous ground core combined with domain-warped rolling
// low mist and buoyant rising airborne vapor plumes drifting on the map's wind axis, preserving species colour.
void main()
{
	vec2 p = floor(v_texcoord0.xy);
	vec2 rel = (p - u_hazeParams0.xy) / u_hazeParams2.x;
	if (rel.x < 0.0 || rel.y < 0.0 || rel.x >= (u_hazeParams0.z - 1.0) || rel.y >= (u_hazeParams0.w - 1.0)) {
		discard;
	}
	vec3 g_raw = Haze_Sample(rel);
	float tot_raw = g_raw.x + g_raw.y + g_raw.z;
	if (tot_raw <= 0.25) {
		discard;
	}

	// Isometric ground coordinates in cells (anchored to the map so scrolling never slides the vapor).
	vec2 w = rel + u_hazeParams2.zw;
	vec2 iso_ground = w * u_hazeParams4.xy;
	// Airborne haze uses less vertical foreshortening so rising vapor clouds read as volumetric above the ground.
	vec2 iso_air = w * vec2(u_hazeParams4.x, u_hazeParams4.y * 0.62);
	float night = u_hazeParams4.z;
	float secs = u_hazeParams4.w;

	// Match-constant wind drift combined with gentle upward thermal buoyancy.
	vec2 wind = u_hazeParams5.xy;
	vec2 flow_bank = normalize(wind * 0.74 + vec2(0.0, -0.54));
	vec2 flow_air = normalize(wind * 0.42 + vec2(0.0, -0.91));

	// Slow swirling curl field bends the density contour and rolls both atmospheric layers.
	vec2 wp = iso_ground * 0.45 - flow_bank * (secs * 0.08);
	vec2 warp = vec2(
		Haze_Noise(wp) - 0.5,
		Haze_Noise(Haze_Rot(wp) + vec2(17.3, 9.1)) - 0.5
	);

	// Advected density lookups: low mist hugs the curled field perimeter, airborne plumes hover slightly higher (-Y).
	float rim_gate = smoothstep(0.25, 16.0, tot_raw);
	vec2 warp_off = warp * vec2(u_hazeParams5.z, u_hazeParams5.z * 0.5) * rim_gate;
	vec3 g_mist = Haze_Sample(rel + warp_off);
	float tot_mist = g_mist.x + g_mist.y + g_mist.z;

	vec2 air_off = (vec2(0.0, u_hazeParams5.w) + warp * vec2(u_hazeParams5.z * 1.15, u_hazeParams5.z * 0.60)) * rim_gate;
	vec3 g_air = Haze_Sample(rel + air_off);
	float tot_air = g_air.x + g_air.y + g_air.z;

	float k = u_hazeParams3.w;
	float inv_norm = 1.0 / (1.0 - exp(-k));
	float x_raw = tot_raw / u_hazeParams2.y;
	float x_mist = tot_mist / u_hazeParams2.y;
	float x_air = tot_air / u_hazeParams2.y;
	float lvl_raw = (1.0 - exp(-k * x_raw)) * inv_norm;
	float lvl_mist = (1.0 - exp(-k * x_mist)) * inv_norm;
	float lvl_air = (1.0 - exp(-k * x_air)) * inv_norm;

	// Layer 1: broad rolling ground mist banks drifting across the field, breaking into soft clouds at the rim.
	vec2 bank_p = iso_ground * (1.0 / 1.85) - flow_bank * (secs * 0.105) + warp * 1.45;
	float bank_n = Haze_Fbm3(bank_p);
	float billow = smoothstep(0.18, 0.84, bank_n);
	float edge_break = smoothstep(0.06, 0.48, lvl_mist);
	billow = mix(billow * billow, billow, edge_break);
	float mist_env = pow(max(lvl_mist, 0.0), 0.88);

	// Layer 2: buoyant rising airborne haze plumes curling upward and shearing past the lower mist bed.
	vec2 air_p = iso_air * (1.0 / 1.25) - flow_air * (secs * 0.165) + warp * 1.75 + vec2(bank_n - 0.5, -(bank_n - 0.5)) * 0.70;
	float air_n = Haze_Fbm3(air_p);
	float plume = smoothstep(0.24, 0.86, air_n);
	plume = plume * plume * (3.0 - 2.0 * plume);
	float air_env = pow(max(lvl_air, 0.0), 0.85) * (0.85 + 0.45 * smoothstep(0.05, 0.38, x_air) * (1.0 - 0.35 * smoothstep(0.75, 1.45, x_air)));

	// Slow regional breathing across large fields (1 / BREATH_CELLS = 1 / 7).
	float ph = u_hazeParams3.x;
	float bn = Haze_Noise(iso_ground * (1.0 / 7.0) + vec2(ph, -0.7 * ph));
	float breath = 1.0 + u_hazeParams3.y * (2.0 * bn - 1.0);

	// Compact ground-hugging base glow plus rolling ground mist and buoyant airborne vapor plumes (tibglow.h).
	float core_lvl = pow(max(lvl_raw, 0.0), 1.85);
	float base_part = core_lvl * mix(0.05, 0.24, night);
	float bank_part = mist_env * billow * mix(0.85, 0.68, night);
	float air_part = air_env * plume * mix(1.15, 0.52, night);

	// Species colours: Riparius mint green, Vinifera / Cruentus cyan blue, red.
	vec3 g_col = g_raw * base_part + g_mist * bank_part + g_air * air_part;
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
	float crystal = 0.0;
	if (u_hazeWorld.z > 0.0) {
		// Ground core spares HD crystals (0.95); low mist hugs bases (0.80); airborne plumes drift lightly across them (0.45).
		vec2 guv = (v_texcoord0.xy - u_hazeWorld.xy) * u_hazeWorld.zw;
		if (guv.x > 0.0 && guv.y > 0.0 && guv.x < 1.0 && guv.y < 1.0) {
			guv.y = (u_hazeParams1.w > 0.5) ? 1.0 - guv.y : guv.y;
			vec4 gb = texture2DLod(s_hazeGeom, guv, 0.0);
			crystal = gb.b * step(abs(gb.a * 255.0 - 31.0), 0.5);
		}
	}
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
