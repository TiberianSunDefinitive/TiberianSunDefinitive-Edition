$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "viewgrid.sh"

/*
 * GPU world view bloom chain (gpulight.cpp, docs/gpu_lighting.md section 10) and volumetric
 * god rays Method A (design_critique_round2.md §2).
 *   u_hbMode.x 0: first level down from the flash energy target, over-range part only:
 *                 max(E - u_hbMode.y, 0) per tap (nothing below the threshold can bloom). u_hbMode.z > 1: the
 *                 energy has that many texels to a map pixel across; the 4 x 4 map pixels are read one by one.
 *              1: down one level.
 *              2: up one level (drawn with an additive blend onto the level below).
 *              3: Method A half-res view-ray march (s_hbSrc = depth, s_hbAux = RG16 S/E map).
 *              4: Method A depth-aware bilateral upsample & HDR energy composite
 *                 (s_hbSrc = half-res beam+depth, s_hbAux = full-res depth).
 * u_hbSize: bloom: xy 1/src, zw 1/dst; march: xy world_size, zw 1/world_size;
 *           composite: xy world_origin, zw world_size.
 */
SAMPLER2D(s_hbSrc, 0);
SAMPLER2D(s_hbAux, 1);
uniform vec4 u_hbMode;
uniform vec4 u_hbSize;
uniform vec4 u_grProj;	// x TacPixelX, y TacPixelY, z depth bias, w screen px per lepton of height.
uniform vec4 u_grSun;	// xy unit sun dir (toward sun, cells), zw 1 / (256 * map_w), 1 / (256 * map_h).
uniform vec4 u_grColor;	// rgb beam colour (SunRel * warm tint), a energy strength.

vec3 Tap(vec2 uv, float bright)
{
	vec3 c = texture2DLod(s_hbSrc, uv, 0.0).rgb;
	return mix(c, max(c - vec3(u_hbMode.y, u_hbMode.y, u_hbMode.y), vec3(0.0, 0.0, 0.0)), bright);
}

// "precise": see water_common.sh Wc_Hash. Without it the noise can jump along the edge of a square of its grid.
float Gr_Hash12(vec2 p)
{
	precise vec3 p3 = fract(vec3(p.x, p.y, p.x) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	precise float h = fract((p3.x + p3.y) * p3.z);
	return h;
}

float Gr_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * (3.0 - 2.0 * f);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	float a = Gr_Hash12(i);
	float b = Gr_Hash12(ib);
	float c = Gr_Hash12(ic);
	float d = Gr_Hash12(id);
	return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float Gr_Fbm(vec2 p)
{
	float s = 0.64 * Gr_Noise(p);
	s += 0.36 * Gr_Noise(p * 2.07 + vec2(1.7, 9.2));
	return s;
}

void main()
{
	if (u_hbMode.x > 3.5) {
		// Mode 4: Method A bilateral upsample & HDR energy composite onto RT_SCENE (screen blend).
		vec2 px = Grid_Px(gl_FragCoord.xy) - u_hbSize.xy;
		if (px.x < 0.0 || px.y < 0.0 || px.x >= u_hbSize.z || px.y >= u_hbSize.w) {
			discard;
		}
		vec2 at = px - 0.5;
		vec2 full_uv = (at + 0.5) / u_hbSize.zw;
		float depth = texture2DLod(s_hbAux, full_uv, 0.0).r;
		if (depth >= 0.9999995) {
			discard;
		}
		float full_key = floor(depth * 65535.0 + 0.125);
		vec2 half_pos = at * 0.5;
		vec2 h0 = floor(half_pos);
		vec2 hf = clamp(half_pos - h0, 0.0, 1.0);
		vec2 inv_h = u_hbMode.zw;
		vec2 edge_h = ceil(u_hbSize.zw * 0.5) - 0.5;
		vec2 t00 = texture2DLod(s_hbSrc, (h0 + vec2(0.5, 0.5)) * inv_h, 0.0).rg;
		vec2 t10 = texture2DLod(s_hbSrc, min(h0 + vec2(1.5, 0.5), edge_h) * inv_h, 0.0).rg;
		vec2 t01 = texture2DLod(s_hbSrc, min(h0 + vec2(0.5, 1.5), edge_h) * inv_h, 0.0).rg;
		vec2 t11 = texture2DLod(s_hbSrc, min(h0 + vec2(1.5, 1.5), edge_h) * inv_h, 0.0).rg;
		float w00 = (1.0 - hf.x) * (1.0 - hf.y) * exp(-abs(t00.y * 65535.0 - full_key) * 0.055);
		float w10 = hf.x * (1.0 - hf.y) * exp(-abs(t10.y * 65535.0 - full_key) * 0.055);
		float w01 = (1.0 - hf.x) * hf.y * exp(-abs(t01.y * 65535.0 - full_key) * 0.055);
		float w11 = hf.x * hf.y * exp(-abs(t11.y * 65535.0 - full_key) * 0.055);
		float wsum = w00 + w10 + w01 + w11;
		float beam = (wsum > 1.0e-4) ? (t00.x * w00 + t10.x * w10 + t01.x * w01 + t11.x * w11) / wsum : t00.x;
		if (beam <= 0.001) {
			discard;
		}
		vec3 energy = u_grColor.rgb * (beam * u_grColor.a);
		vec3 out_rgb = vec3(1.0, 1.0, 1.0) - exp(-energy);
		gl_FragColor = vec4(out_rgb, 1.0);
		return;
	}
	if (u_hbMode.x > 2.5) {
		// Mode 3: Method A half-res view-ray march against S (R) and lateral envelope E (G).
		vec2 at = min(floor(gl_FragCoord.xy) * 2.0, u_hbSize.xy - 1.0);
		vec2 full_uv = (at + 0.5) * u_hbSize.zw;
		float depth = texture2DLod(s_hbSrc, full_uv, 0.0).r;
		if (depth >= 0.9999995) {
			gl_FragColor = vec4(0.0, 1.0, 0.0, 1.0);
			return;
		}
		float key = floor(depth * 65535.0 + 0.125);
		float ground_row = 32768.0 + u_grProj.z - key;
		float a = (ground_row + 0.5 + u_grProj.y) * (256.0 / 12.0);
		float b = (at.x + 0.5 + u_grProj.x) * (256.0 / 24.0);
		vec3 wp = vec3((a + b) * 0.5, (a - b) * 0.5, (ground_row - at.y) / u_grProj.w);

		float occ_scale = u_hbMode.w;
		float ray_xy = u_hbMode.z;
		vec2 se0 = texture2DLod(s_hbAux, wp.xy * u_grSun.zw, 0.0).rg * occ_scale;
		vec2 se1 = texture2DLod(s_hbAux, (wp.xy + vec2(312.0 * ray_xy, 312.0 * ray_xy)) * u_grSun.zw, 0.0).rg * occ_scale;
		vec2 se2 = texture2DLod(s_hbAux, (wp.xy + vec2(624.0 * ray_xy, 624.0 * ray_xy)) * u_grSun.zw, 0.0).rg * occ_scale;
		float e_max = max(se0.y, max(se1.y, se2.y));
		float z_top = min(e_max + 32.0, wp.z + 624.0);
		float span = z_top - wp.z;
		if (span <= 8.0) {
			gl_FragColor = vec4(0.0, key / 65535.0, 0.0, 1.0);
			return;
		}

		// World-anchored screen coordinates projected onto the exact 3D sun ray (u_grColor.xy):
		// constant along the view ray so parallel dust streaks stay crisp instead of blurring out.
		vec2 ws = at + u_grProj.xy;
		float jit = fract(52.9829189 * fract(dot(floor(ws * 0.5), vec2(0.06711056, 0.00583715))));
		float step_dz = span / 6.0;
		float acc = 0.0;
		float clk = u_hbMode.y;
		vec2 rdir = u_grColor.xy;
		float r_across = (-ws.x * rdir.y + ws.y * rdir.x) * (1.0 / 34.0);
		float r_along = (ws.x * rdir.x + ws.y * rdir.y) * (1.0 / 34.0);
		float sn1 = Gr_Fbm(vec2(r_across * 1.40 + clk * 0.018, r_along * 0.09 - clk * 0.014));
		float sn2 = Gr_Noise(vec2(r_across * 3.60 - clk * 0.010, r_along * 0.15 - clk * 0.022));
		float streak_k = 0.22 + 1.50 * pow(clamp(sn1, 0.0, 1.0), 1.40) + 0.55 * pow(clamp(sn2, 0.0, 1.0), 1.75);
		for (int i = 0; i < 6; ++i) {
			float dz = (float(i) + jit) * step_dz;
			float zs = wp.z + dz;
			vec2 axy = wp.xy + vec2(dz * ray_xy, dz * ray_xy);
			vec2 se = texture2DLod(s_hbAux, axy * u_grSun.zw, 0.0).rg * occ_scale;
			float s = se.x;
			float e = se.y;
			float edge_c = smoothstep(28.0, 128.0, e - s);
			if (edge_c <= 0.001) {
				continue;
			}
			float lit = smoothstep(s - 32.0, s + 32.0, zs);
			float under_e = 1.0 - smoothstep(e - 32.0, e + 32.0, zs);
			float w = lit * under_e * edge_c;
			if (w <= 0.001) {
				continue;
			}
			float dens = exp(-dz / 520.0) * streak_k;
			acc += w * dens * step_dz;
		}
		float beam = clamp(acc / 195.0, 0.0, 1.0);
		float gnd_lit = smoothstep(se0.x - 32.0, se0.x + 32.0, wp.z);
		beam *= mix(1.0, 0.55, gnd_lit);
		if (u_grColor.z > 0.001) {
			vec2 gpos = ws * vec2(1.0, 2.0) * (1.0 / 980.0) + vec2(clk * 0.011 + u_grColor.w, -clk * 0.007 + u_grColor.w * 0.61);
			float g1 = Gr_Noise(gpos);
			float g2 = Gr_Noise(gpos * 2.1 + vec2(17.3, 9.1));
			float gap_pool = smoothstep(0.46, 0.78, 0.68 * g1 + 0.32 * g2);
			beam *= mix(1.0, gap_pool, u_grColor.z);
		}
		gl_FragColor = vec4(beam, key / 65535.0, 0.0, 1.0);
		return;
	}

	vec2 uv = gl_FragCoord.xy * u_hbSize.zw;
	vec2 o = u_hbSize.xy;
	float bright = 1.0 - step(0.5, u_hbMode.x);
	if (bright > 0.5 && u_hbMode.z > 1.5) {
		vec3 sum = vec3(0.0, 0.0, 0.0);
		LOOP for (int i = 0; i < 16; ++i) {
			vec2 k = vec2(mod(float(i), 4.0), floor(float(i) * 0.25)) - 1.5;
			sum += Tap(uv + k * o * u_hbMode.z, 1.0);
		}
		gl_FragColor = vec4(sum * (1.0 / 16.0), 1.0);
		return;
	}
	vec3 c = Tap(uv + vec2(-o.x, -o.y), bright)
		+ Tap(uv + vec2(o.x, -o.y), bright)
		+ Tap(uv + vec2(-o.x, o.y), bright)
		+ Tap(uv + vec2(o.x, o.y), bright);
	gl_FragColor = vec4(c * 0.25, 1.0);
}
