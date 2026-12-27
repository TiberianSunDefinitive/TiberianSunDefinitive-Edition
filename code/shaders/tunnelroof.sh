/*
 * Tunnel roofs (tunnelroofgpu.h, tunnelroof.h; included by fs_gpusprite.sc). True colour only. A roof record has
 * parameter texel 4 w = 2 + slot + 16 level + 512 (ground class + 1) (TunnelRoof::Pack_Code) and is drawn through the
 * terrain's one colour table, an HD roof (TC32) through that table's level scales, as the terrain lights its HD tiles.
 * Each pixel is placed on the plane of the plateau the roof lies on (the terrain's extra-image placement) and takes, as
 * the terrain gives the plateau at that map point:
 *   - the cell light (fs_gputerrain.sc Cell_Light): the ground band at the plateau's level (where no cell within two
 *     levels of it is under the pixel, the nearest such cells within three cells light it); the slab and the block at
 *     the level of the cell they lie over, as their side walls are lit; blended by the band weight;
 *   - the sun shadow of the ground, from the roof's grid in u_spriteRoofSun (the CPU's SunShadow::Ground_Cover);
 *   - on its ground band (the art's rubble and ground, split from the slab and the block by the roof's lines in its
 *     own frame pixels, TunnelRoof::Band_Lines), the ground terms with the plateau cells' ground field and ambient
 *     darkening: plain tint, Tiberium soil, wear, cliff foot, the cliff lip faded out across the drop, macro drift,
 *     ambient darkening. The relief, the detail layer and the scatter decals are left out (texture, no mean change).
 * s_roofLight, s_roofHeight: the terrain's s_cellLight, s_cellHeight; s_roofAo its s_aoField; the ground field
 * (s_tibField) rides on s_worldDepth, which no world record reads otherwise.
 * u_spriteRoof:
 *   [0] on, 1 / field size, the base table's row with a level scale of one, mode (0, 1 band weight, 2 every pixel ground, 3 grid check)
 *   [1] tactical scroll less the map's corner (x, y px), pixels a level, snow theatre
 *   [2] plain tint: scale, brightness swing, warm swing, drift (u_ground[9])
 *   [3] ground clock, blended ground on, its tint octave swing, ground field on
 *   [4] Tiberium soil desaturate, darken, ground shading on, ground variation on
 *   [5] soil colour rgb, macro drift range
 *   [6] wear, wear saturate, cliff foot darken, foot saturate (u_gvar[4])
 *   [7] foot reach, ground variation's snow flag, cell light on, -
 *   [8] ground variation offset x, y, ambient darkening on, its most
 *   [9] ambient darkening full at, -, LatDebug, EdgeDebug
 *  [10] tactical scroll x, y (px)
 *  [12] dew 0..1, dew darken, dew saturate, dust 0..1 (fs_gputerrain.sc u_groundFilm[0]; zero in the snow theatre)
 *  [13] the dust's colour at luma 1 times its lift, the dust's share (u_groundFilm[1])
 * u_spriteRoofClass[class].x: the class's plain share (u_gclassA w).
 * u_spriteRoofLine[3 slot + 0 .. 2]: band line 1, line 2 and gate, each a, b, c, w (TunnelRoof::Band_Lines).
 * u_spriteRoofSun[5 slot + 0 .. 3]: the GRID x GRID deficits, row by row; [5 slot + 4]: grid origin x, y (cells), steps per cell x, y.
 */
SAMPLER2D(s_roofLight, 13);
SAMPLER2D(s_roofHeight, 14);
SAMPLER2D(s_roofAo, 15);
uniform vec4 u_spriteRoof[14];
uniform vec4 u_spriteRoofSun[80];
uniform vec4 u_spriteRoofClass[16];
uniform vec4 u_spriteRoofLine[48];

#include "water_common.sh"

vec4 Roof_Ground_Field(vec2 cells, float square)
{
	return texture2DLod(s_worldDepth, vec2(clamp(cells.x, 0.5, u_field.z) + u_field.x * square, cells.y) * u_field.wy, 0.0);
}

// s_roofHeight is the terrain's height and fine depth atlas: the cell heights in its top-left N x N texels
// (fs_gputerrain.sc CELL_H_UV).
float Roof_Height(vec2 c)
{
	return floor(texture2DLod(s_roofHeight, (c + 0.5) * u_spriteRoof[0].y * vec2(0.25, 0.2), 0.0).r * 255.0 + 0.5);
}

/*
 * The cell light at map point place for ground at `level` (fs_gputerrain.sc Cell_Light's taps and height weight), the
 * share of the four cells round it at that level (near), and with the same weights the cells' ambient darkening (ao)
 * and ground field (gf). Where no cell within two levels is round it (the roof over the tunnel's own cells), the
 * nearest such cells within three cells, by distance.
 */
vec4 Roof_Cell_Light(vec2 place, float level, out float near, out bool blended, out float ao, out vec4 gf)
{
	vec2 q = place - 0.5;
	vec2 i0 = floor(q);
	vec2 f = q - i0;
	vec4 sum = vec4(0.0, 0.0, 0.0, 0.0);
	float asum = 0.0;
	vec4 gsum = vec4(0.0, 0.0, 0.0, 0.0);
	float wsum = 0.0;
	vec4 first = vec4(-1.0, -1.0, -1.0, -1.0);
	blended = false;
	for (int k = 0; k < 4; k++) {
		vec2 o = vec2(mod(float(k), 2.0), floor(float(k) / 2.0));
		vec2 c = i0 + o;
		float bw = mix(1.0 - f.x, f.x, o.x) * mix(1.0 - f.y, f.y, o.y);
		vec4 l = texture2DLod(s_roofLight, (c + 0.5) * u_spriteRoof[0].y, 0.0);
		float h = Roof_Height(c);
		float w = bw * clamp(2.0 - abs(h - level), 0.0, 1.0) * step(h, 254.5);
		sum += l * w;
		asum += texture2DLod(s_roofAo, (c + 0.5) * u_field.y, 0.0).r * w;
		gsum += Roof_Ground_Field(c + 0.5, 0.0) * w;
		wsum += w;
		if (w > 0.0) {
			blended = blended || (first.a >= 0.0 && any(notEqual(first, l)));
			first = (first.a >= 0.0) ? first : l;
		}
	}
	near = clamp(wsum, 0.0, 1.0);
	if (wsum > 0.0001) {
		ao = asum / wsum;
		gf = gsum / wsum;
		return sum / wsum;
	}
	vec2 own = floor(place);
	sum = vec4(0.0, 0.0, 0.0, 0.0);
	asum = 0.0;
	gsum = vec4(0.0, 0.0, 0.0, 0.0);
	wsum = 0.0;
	for (int dy = -3; dy <= 3; dy++) {
		for (int dx = -3; dx <= 3; dx++) {
			vec2 c = own + vec2(float(dx), float(dy));
			float h = Roof_Height(c);
			vec2 d = c + 0.5 - place;
			float w = clamp(2.0 - abs(h - level), 0.0, 1.0) * step(h, 254.5) / (0.25 + dot(d, d) * dot(d, d));
			sum += texture2DLod(s_roofLight, (c + 0.5) * u_spriteRoof[0].y, 0.0) * w;
			asum += texture2DLod(s_roofAo, (c + 0.5) * u_field.y, 0.0).r * w;
			gsum += Roof_Ground_Field(c + 0.5, 0.0) * w;
			wsum += w;
		}
	}
	blended = true;
	if (wsum > 0.0) {
		ao = asum / wsum;
		gf = gsum / wsum;
		return sum / wsum;
	}
	ao = texture2DLod(s_roofAo, place * u_field.y, 0.0).r;
	gf = Roof_Ground_Field(place, 0.0);
	return texture2DLod(s_roofLight, (own + 0.5) * u_spriteRoof[0].y, 0.0);
}

// The band weight at frame pixel centre lp (TunnelRoof::Band_Weight).
float Roof_Band(float slot, vec2 lp)
{
	int b = int(slot) * 3;
	vec4 l1 = u_spriteRoofLine[b];
	vec4 l2 = u_spriteRoofLine[b + 1];
	vec4 lg = u_spriteRoofLine[b + 2];
	float s1 = smoothstep(-l1.w, l1.w, dot(l1.xy, lp) + l1.z);
	float s2 = smoothstep(-l2.w, l2.w, dot(l2.xy, lp) + l2.z);
	float sg = smoothstep(-lg.w, lg.w, dot(lg.xy, lp) + lg.z);
	return max(s1, s2) * sg;
}

// The sun's deficit from the roof's grid (slot), bilinear between its samples.
float Roof_Sun(float slot, vec2 place, out float outside)
{
	int b = int(slot) * 5;
	vec4 box = u_spriteRoofSun[b + 4];
	vec2 g = (place - box.xy) * box.zw;
	outside = (g.x < -0.01 || g.y < -0.01 || g.x > 3.01 || g.y > 3.01) ? 1.0 : 0.0;
	g = clamp(g, vec2(0.0, 0.0), vec2(2.999, 2.999));
	vec2 gi = floor(g);
	vec2 gf = g - gi;
	vec4 r0 = u_spriteRoofSun[b + int(gi.y)];
	vec4 r1 = u_spriteRoofSun[b + int(gi.y) + 1];
	float a0 = (gi.x < 0.5) ? r0.x : ((gi.x < 1.5) ? r0.y : r0.z);
	float a1 = (gi.x < 0.5) ? r0.y : ((gi.x < 1.5) ? r0.z : r0.w);
	float c0 = (gi.x < 0.5) ? r1.x : ((gi.x < 1.5) ? r1.y : r1.z);
	float c1 = (gi.x < 0.5) ? r1.y : ((gi.x < 1.5) ? r1.z : r1.w);
	return mix(mix(a0, a1, gf.x), mix(c0, c1, gf.x), gf.y);
}

/*
 * The roof pixel's colour: palette index pal through the colour table slot lut_z (the terrain's), or with tex.a = 1 the
 * HD texel tex.rgb through the TC32 light slot lut_z; band table band_tab, the light target's value light, at tactical
 * pixel tp (centre) and pixel lp (centre) of the 8-bit frame. code is the record's roof code.
 */
vec3 Roof_Colour(float code, float pal, vec4 tex, float lut_z, float band_tab, float light, vec2 tp, vec2 lp)
{
	float v = floor(code + 0.5) - 2.0;
	float cls = floor(v / 512.0) - 1.0;
	float level = mod(floor(v / 16.0), 32.0);
	float slot = mod(v, 16.0);
	vec2 md = tp + u_spriteRoof[1].xy;
	md.y += u_spriteRoof[1].z * level;
	vec2 place = vec2(md.y * (1.0 / 24.0) + md.x * (1.0 / 48.0), md.y * (1.0 / 24.0) - md.x * (1.0 / 48.0));

	// 1. Light: the cell light's shade row and tint, as fs_gputerrain.sc lights a ground diamond.
	// The band takes the plateau's light; the slab and the block take the light of the cells they lie over, as their
	// side walls (terrain) do.
	float near = 0.0;
	bool blended = false;
	float ao_p = 0.0;
	vec4 gf_p = vec4(0.0, 1.0, 1.0, 0.0);
	vec4 cl = Roof_Cell_Light(place, level, near, blended, ao_p, gf_p);
	float band = Roof_Band(slot, lp);
	float h_own = Roof_Height(floor(place));
	if (band < 0.999 && h_own < 254.5 && abs(h_own - level) > 0.5) {
		float near_o = 0.0;
		bool blended_o = false;
		float ao_o = 0.0;
		vec4 gf_o = vec4(0.0, 0.0, 0.0, 0.0);
		vec4 cl_o = Roof_Cell_Light(place, h_own, near_o, blended_o, ao_o, gf_o);
		blended = blended || blended_o || band > 0.0;
		cl = mix(cl_o, cl, band);
	}
	float a = clamp(light * 127.0, 0.0, 255.0);
	float a0 = floor(a);
	float a1 = min(a0 + 1.0, 255.0);
	float sv = (band_tab * 256.0 + floor(cl.a) + 0.5) * u_spriteLut.z;
	float band_f = mix(texture2DLod(s_bandRemap, vec2((a0 + 0.5) / 256.0, sv), 0.0).r,
		texture2DLod(s_bandRemap, vec2((a1 + 0.5) / 256.0, sv), 0.0).r, a - a0);
	float cl_sf = cl.a - floor(cl.a);
	if (cl_sf > 0.0) {
		float sv1 = sv + u_spriteLut.z;
		float band_g = mix(texture2DLod(s_bandRemap, vec2((a0 + 0.5) / 256.0, sv1), 0.0).r,
			texture2DLod(s_bandRemap, vec2((a1 + 0.5) / 256.0, sv1), 0.0).r, a - a0);
		band_f = mix(band_f, band_g, cl_sf);
	}
	float mid = u_spriteRoof[0].z;
	float lit_k = 1.0;
	vec3 tint_k = vec3(1.0, 1.0, 1.0);
	if (mid > 0.5 && (band_f > mid || max(cl.r, max(cl.g, cl.b)) > 1.0)) {
		lit_k = max(band_f / mid, 1.0);
		band_f = min(band_f, mid);
		vec3 held = min(cl.rgb, vec3(1.0, 1.0, 1.0));
		tint_k = cl.rgb / max(held, vec3(1.0e-3, 1.0e-3, 1.0e-3));
		cl.rgb = held;
	}
	float row0 = floor(band_f);
	vec3 rgb;
	if (tex.a > 0.5) {
		// The scales are not capped as the table's colours are, so nothing is lost where the light would take the texel past full.
		float sc_v = (lut_z + 1.5) * u_spriteTc.y;
		vec3 s0 = texture2DLod(s_tcLight, vec2((row0 + 0.5) / 256.0, sc_v), 0.0).rgb;
		vec3 s1 = texture2DLod(s_tcLight, vec2((min(row0 + 1.0, 255.0) + 0.5) / 256.0, sc_v), 0.0).rgb;
		rgb = tex.rgb * mix(s0, s1, band_f - row0) * cl.rgb;
	} else {
		vec2 uv0 = Lut_Uv(lut_z, row0, pal);
		vec3 c0 = texture2DLod(s_spriteLut, uv0, 0.0).rgb;
		vec3 c1 = texture2DLod(s_spriteLut, vec2(uv0.x, uv0.y + u_spriteLut.x), 0.0).rgb;
		rgb = mix(c0, c1, band_f - row0);
		vec3 sat = step(vec3(254.5 / 255.0, 254.5 / 255.0, 254.5 / 255.0), max(c0, c1)) * step(cl.rgb, vec3(0.9999, 0.9999, 0.9999));
		rgb *= cl.rgb;
		if (sat.x + sat.y + sat.z > 0.0 && mid > 0.5) {
			vec3 cm = texture2DLod(s_spriteLut, Lut_Uv(lut_z, mid, pal), 0.0).rgb;
			rgb = mix(rgb, cm * (band_f / mid) * cl.rgb, sat);
		}
	}
	if (lit_k > 1.0 || max(tint_k.r, max(tint_k.g, tint_k.b)) > 1.0) {
		vec3 lit = rgb * lit_k * tint_k;
		vec3 head = max(vec3(1.0, 1.0, 1.0) - rgb, vec3(1.0e-3, 1.0e-3, 1.0e-3));
		vec3 x = max(lit - rgb, vec3(0.0, 0.0, 0.0)) / head;
		vec3 y = mix(x, 0.3 + 0.3 * (vec3(1.0, 1.0, 1.0) - exp(-(x - 0.3) / 0.3)), step(vec3(0.3, 0.3, 0.3), x));
		rgb = rgb + head * y;
	}
	rgb = min(rgb, vec3(1.0, 1.0, 1.0));
	if (blended) {
		vec2 dq = floor(tp) + u_spriteRoof[10].xy;
		float dn = fract(52.9829189 * fract(dot(dq, vec2(0.06711056, 0.00583715))));
		rgb = max(rgb + (dn - 0.5) / 255.0, vec3(0.0, 0.0, 0.0));
	}

	float mode = u_spriteRoof[0].w;
	float bw = (mode > 1.5 && mode < 2.5) ? 1.0 : band;
	vec3 lw3 = vec3(0.299, 0.587, 0.114);
	vec3 g = rgb;
	bool field_on = u_spriteRoof[3].w > 0.5;
	vec4 gfield = field_on ? gf_p : vec4(0.0, 1.0, 1.0, 0.0);
	int ci = int(cls + 0.5);

	// 2. Ground shading (fs_gputerrain.sc section 4): the plain tint and the Tiberium soil.
	if (bw > 0.0 && u_spriteRoof[4].z > 0.5 && cls > -0.5 && abs(u_spriteRoof[9].z - 4.0) > 0.5 && abs(u_spriteRoof[9].z - 6.0) > 0.5) {
		float plain = u_spriteRoofClass[ci].x * (field_on ? smoothstep(0.5, 1.0, gfield.g) : 1.0);
		if (plain > 0.0) {
			vec2 gg = vec2(floor(tp.x) + u_spriteRoof[10].x, (floor(tp.y) + u_spriteRoof[10].y) * 2.0);
			float gt = u_spriteRoof[3].x;
			float tibf = field_on ? smoothstep(0.0, 1.0, gfield.r) : 0.0;
			float tw = plain * (1.0 - smoothstep(0.45, 0.85, tibf));
			vec2 tq = gg * u_spriteRoof[2].x + vec2(gt * u_spriteRoof[2].w, gt * u_spriteRoof[2].w * 0.6);
			float tn = 0.65 * Wc_Noise(tq) + 0.35 * Wc_Noise(tq * 2.3 + vec2(8.1, 2.7));
			float tn2 = Wc_Noise(tq * 0.7 + vec2(31.0, 17.0));
			float tn3 = Wc_Noise(tq * 0.29 + vec2(53.0, 7.0));
			float tb = ((tn - 0.5) + (tn3 - 0.5) * 0.6) * 2.0 * u_spriteRoof[2].y * tw;
			if (u_spriteRoof[3].y > 0.5) {
				tb += clamp((0.6 * Wc_Noise(tq * 4.3 + vec2(11.3, 4.7)) + 0.4 * Wc_Noise(tq * 9.7 + vec2(1.9, 23.1)) - 0.5) * 5.0, -1.0, 1.0) * u_spriteRoof[3].z * tw;
			}
			float tc = (tn2 - 0.5) * 2.0 * u_spriteRoof[2].z * tw;
			g *= (1.0 + tb) * vec3(1.0 + tc, 1.0, 1.0 - tc);
			// Dew and dust of the atmosphere options, as on the plateau's open ground (the band is flat and has no grass).
			if (u_spriteRoof[1].w < 0.5) {
				if (u_spriteRoof[12].x > 0.0) {
					float dw = u_spriteRoof[12].x * plain;
					float dwl = dot(g, lw3);
					g = max(mix(vec3(dwl, dwl, dwl), g, 1.0 + u_spriteRoof[12].z * dw), vec3(0.0, 0.0, 0.0)) * (1.0 - u_spriteRoof[12].y * dw);
				}
				if (u_spriteRoof[12].w > 0.0) {
					float fl = dot(g, lw3);
					g = mix(g, u_spriteRoof[13].rgb * fl, u_spriteRoof[12].w * u_spriteRoof[13].w * plain);
				}
			}
			if (tibf > 0.0) {
				float sk = tibf * plain;
				float sl = dot(g, lw3);
				g = mix(g, vec3(sl, sl, sl) * u_spriteRoof[5].xyz, u_spriteRoof[4].x * sk) * (1.0 - u_spriteRoof[4].y * sk);
			}
		}
		// 6. Ground variation's context tint: wear, a cliff's foot and lip (plain ground only; HD art holds its own, as on the terrain's HD tiles).
		if (tex.a < 0.5 && u_spriteRoof[4].w > 0.5 && u_spriteRoofClass[ci].x > 0.0 && abs(u_spriteRoof[9].z - 7.0) > 0.5) {
			vec2 cvp = place + u_spriteRoof[8].xy;
			float irreg = 0.35 + 1.3 * Wc_Noise(cvp * 1.9 + vec2(14.1, 6.3));
			if (field_on && u_spriteRoof[6].x > 0.0) {
				float wear = clamp((1.0 - gfield.g) * 2.0, 0.0, 1.0) * clamp(irreg, 0.0, 1.0);
				float wl = dot(g, lw3);
				g = mix(g, vec3(wl, wl, wl), u_spriteRoof[6].y * wear) * (1.0 - u_spriteRoof[6].x * wear);
			}
			bool foot_on = u_spriteRoof[6].z > 0.0 && u_spriteRoof[7].y < 0.5;
			bool lip_on = u_spriteRoof[1].w < 0.5;
			if (u_spriteRoof[7].z > 0.5 && (foot_on || lip_on)) {
				vec2 fq = place - 0.5;
				vec2 fi = floor(fq);
				vec2 ff = fq - fi;
				vec4 hn = vec4(Roof_Height(fi), Roof_Height(fi + vec2(1.0, 0.0)), Roof_Height(fi + vec2(0.0, 1.0)), Roof_Height(fi + vec2(1.0, 1.0)));
				vec4 bil = vec4((1.0 - ff.x) * (1.0 - ff.y), ff.x * (1.0 - ff.y), (1.0 - ff.x) * ff.y, ff.x * ff.y);
				if (foot_on) {
					vec4 up = step(level + 1.5, hn) * step(hn, vec4(254.5, 254.5, 254.5, 254.5));
					float foot = smoothstep(0.0, u_spriteRoof[7].x, dot(up, bil)) * clamp(irreg, 0.6, 1.0);
					float fl = dot(g, lw3);
					g = max(mix(vec3(fl, fl, fl), g, 1.0 + u_spriteRoof[6].w * foot), vec3(0.0, 0.0, 0.0)) * (1.0 - u_spriteRoof[6].z * foot);
				}
				if (lip_on) {
					vec4 drop = step(hn + 1.5, vec4(level, level, level, level));
					// The roof continues the plateau over the drop: the lip fades out across it as the plateau's own lip fades in.
					float lip = smoothstep(0.04, 0.46, min(dot(drop, bil), near)) * (0.45 + 0.55 * irreg);
					float l0 = dot(g, lw3);
					g = mix(g, vec3(l0, l0, l0), 0.10 * lip) * (1.0 - 0.085 * lip);
				}
			}
		}
		g = clamp(g, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	// The macro drift of the ground variation (every ground tile).
	if (bw > 0.0 && u_spriteRoof[4].w > 0.5 && u_spriteRoof[5].w > 0.0 && u_spriteRoof[4].z > 0.5 && field_on
		&& abs(u_spriteRoof[9].z - 4.0) > 0.5 && abs(u_spriteRoof[9].z - 7.0) > 0.5) {
		vec3 mva = (Roof_Ground_Field(place, 1.0).rgb * 255.0 - 128.0) * (u_spriteRoof[5].w * (1.0 / 127.0));
		g *= 1.0 + mva.x;
		float mvl = dot(g, lw3);
		g = max(mix(vec3(mvl, mvl, mvl), g, 1.0 + mva.y), vec3(0.0, 0.0, 0.0));
		vec3 mhk = vec3(0.57735, 0.57735, 0.57735);
		g = g * cos(mva.z) + cross(mhk, g) * sin(mva.z) + mhk * (dot(mhk, g) * (1.0 - cos(mva.z)));
		g = clamp(g, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	rgb = mix(rgb, g, bw);

	// 3. The sun shadow of the ground at the plateau's height, then the ambient darkening on the band.
	float outside = 0.0;
	float sun = Roof_Sun(slot, place, outside);
	if (sun > 0.0) {
		vec3 share = mix(vec3(1.0, 1.0, 1.0), vec3(1.06, 1.0, 0.84), u_spriteRoof[1].w);
		rgb *= clamp(vec3(1.0, 1.0, 1.0) - share * sun, 0.35, 1.0);
	}
	if (bw > 0.0 && u_spriteRoof[8].z > 0.5 && abs(u_spriteRoof[9].w - 5.0) > 0.5) {
		float ao_dark = u_spriteRoof[8].w * smoothstep(0.0, u_spriteRoof[9].x, ao_p);
		float snow_ao = mix(1.0, mix(0.65, 0.0, clamp(sun, 0.0, 1.0)), u_spriteRoof[1].w);
		rgb *= 1.0 - ao_dark * snow_ao * bw;
	}
	if (mode > 0.5 && mode < 1.5) {
		rgb = vec3(band, 0.15, 1.0 - band);
	} else if (mode > 2.5 && outside > 0.5) {
		rgb = vec3(1.0, 0.0, 1.0);
	}
	return rgb;
}
