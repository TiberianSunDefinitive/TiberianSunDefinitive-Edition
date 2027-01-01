$input v_color0, v_texcoord0

#include <bgfx_shader.sh>
#include "viewgrid.sh"

/*
 * Soft shroud and fog (shroudfx.cpp, bgfxbackend.cpp Submit_Shroud_Overlay). See
 * docs/shroud_edge_smoothing.md for the model and every value.
 *
 * The mask no longer holds a finished darkness. Per texel (BGRA8, 4 texels per map cell) it holds
 *   r  haze noise, 0.20 .. 1 (map anchored, never changes)
 *   g  fog coverage:    the fogged cells' eased levels, blurred by a smooth compact kernel
 *   b  shroud coverage: the unexplored cells' eased levels, blurred the same way
 * "Coverage" is 0 away from hidden cells, 0.5 on a straight cell edge, 1 deep inside. Here it is
 * reconstructed with a cubic B-spline (four bilinear taps; C2, so no texel grid or cell facets),
 * turned into a darkness per pixel with a smoothstep from c_lo to c_hi (an ease with no visible
 * start or end), and combined with the map border fade, which is computed per pixel from the
 * same ground-level position instead of being baked into the texels.
 *
 * Blend is dst = src.rgb + dst * src.a (ONE, SRC_ALPHA): a = transmission, rgb = haze.
 *
 * u_shMask   x mask texels per side, y map cells per side, z drift phase, w drift amplitude
 * u_shEdge   map border box in ground-level world pixels: left, right, top, bottom
 * u_shBorder x,y border fade width in pixels, z 1 when the border fade is on, w fog dimming
 * u_shRamp   x coverage where the ramp starts (c_lo), y where it is fully dark (c_hi), z dither
 * u_shApron  x 1 when the soft edge is drawn (0: the old border fade), y and z the real mask's texels and cells
 *            per side, w relief fade width in pixels (zero on the noise tile past the mask)
 * u_shInner  where the soft edge's shroud starts, ground-level world pixels: left, right, top, bottom
 * u_shOuter  where it is complete
 * u_shOpen   1 on the sides the land goes on beyond (left, right, top, bottom; edgescenery.h): from u_shInner to
 *            u_shOuter haze closes over it there and no shroud
 * u_shHaze   rgb the colour of that haze, a little lighter and darker with the noise of the cloud
 *
 * Soft edge (GPU world view, mapbounds.h Soft_Edge): the map outside the playable area lies under complete
 * shroud, the same darkness and cloud as unexplored ground. u_shOuter is the line through the centres of the
 * outermost playable cells, so no ground outside the playable area shows in the valleys of the cell sawtooth;
 * the shroud closes from u_shInner (the Options border width further in) to it along straight lines, so no cell
 * shape shows in it. u_shEdge is the line through the centres of the outermost playable cells: past it the
 * explored and fogged state is the mask read on that line, so it carries straight outward under the edge.
 * The mask's alpha stores local relief relative to the four adjacent cells (128 on flat ground).
 */
SAMPLER2D(s_tex, 0);
SAMPLER2D(s_mask, 1);
SAMPLER2D(s_wide, 2);	// The wide tail's coverage, r shroud, g fog (read only when u_shRamp.w is 1).
uniform vec4 u_shMask;
uniform vec4 u_shEdge;
uniform vec4 u_shBorder;
uniform vec4 u_shRamp;
uniform vec4 u_shApron;
uniform vec4 u_shInner;
uniform vec4 u_shOuter;
uniform vec4 u_shOpen;
uniform vec4 u_shHaze;

vec4 Sample_Bspline(vec2 uv, float size)
{
	vec2 coord = uv * size - 0.5;
	vec2 base = floor(coord);
	vec2 f = coord - base;
	vec2 f2 = f * f;
	vec2 f3 = f2 * f;
	vec2 w0 = (1.0 - 3.0 * f + 3.0 * f2 - f3) / 6.0;
	vec2 w1 = (4.0 - 6.0 * f2 + 3.0 * f3) / 6.0;
	vec2 w2 = (1.0 + 3.0 * f + 3.0 * f2 - 3.0 * f3) / 6.0;
	vec2 w3 = f3 / 6.0;
	vec2 g0 = w0 + w1;
	vec2 g1 = w2 + w3;
	vec2 p0 = (base - 1.0 + w1 / g0 + 0.5) / size;
	vec2 p1 = (base + 1.0 + w3 / g1 + 0.5) / size;
	vec4 a = g0.x * texture2D(s_tex, vec2(p0.x, p0.y)) + g1.x * texture2D(s_tex, vec2(p1.x, p0.y));
	vec4 b = g0.x * texture2D(s_tex, vec2(p0.x, p1.y)) + g1.x * texture2D(s_tex, vec2(p1.x, p1.y));
	return g0.y * a + g1.y * b;
}

// The same reconstruction from the real mask (stage 1), with no derivatives so it may sit in a branch.
vec4 Sample_Mask_Bspline(vec2 uv, float size)
{
	vec2 coord = uv * size - 0.5;
	vec2 base = floor(coord);
	vec2 f = coord - base;
	vec2 f2 = f * f;
	vec2 f3 = f2 * f;
	vec2 w0 = (1.0 - 3.0 * f + 3.0 * f2 - f3) / 6.0;
	vec2 w1 = (4.0 - 6.0 * f2 + 3.0 * f3) / 6.0;
	vec2 w2 = (1.0 + 3.0 * f + 3.0 * f2 - 3.0 * f3) / 6.0;
	vec2 w3 = f3 / 6.0;
	vec2 g0 = w0 + w1;
	vec2 g1 = w2 + w3;
	vec2 p0 = (base - 1.0 + w1 / g0 + 0.5) / size;
	vec2 p1 = (base + 1.0 + w3 / g1 + 0.5) / size;
	vec4 a = g0.x * texture2DLod(s_mask, vec2(p0.x, p0.y), 0.0) + g1.x * texture2DLod(s_mask, vec2(p1.x, p0.y), 0.0);
	vec4 b = g0.x * texture2DLod(s_mask, vec2(p0.x, p1.y), 0.0) + g1.x * texture2DLod(s_mask, vec2(p1.x, p1.y), 0.0);
	return g0.y * a + g1.y * b;
}

// The same reconstruction from the wide tail's texture (stage 2, same texel grid as the mask).
vec4 Sample_Wide_Bspline(vec2 uv, float size)
{
	vec2 coord = uv * size - 0.5;
	vec2 base = floor(coord);
	vec2 f = coord - base;
	vec2 f2 = f * f;
	vec2 f3 = f2 * f;
	vec2 w0 = (1.0 - 3.0 * f + 3.0 * f2 - f3) / 6.0;
	vec2 w1 = (4.0 - 6.0 * f2 + 3.0 * f3) / 6.0;
	vec2 w2 = (1.0 + 3.0 * f + 3.0 * f2 - 3.0 * f3) / 6.0;
	vec2 w3 = f3 / 6.0;
	vec2 g0 = w0 + w1;
	vec2 g1 = w2 + w3;
	vec2 p0 = (base - 1.0 + w1 / g0 + 0.5) / size;
	vec2 p1 = (base + 1.0 + w3 / g1 + 0.5) / size;
	vec4 a = g0.x * texture2DLod(s_wide, vec2(p0.x, p0.y), 0.0) + g1.x * texture2DLod(s_wide, vec2(p1.x, p0.y), 0.0);
	vec4 b = g0.x * texture2DLod(s_wide, vec2(p0.x, p1.y), 0.0) + g1.x * texture2DLod(s_wide, vec2(p1.x, p1.y), 0.0);
	return g0.y * a + g1.y * b;
}

void main()
{
	vec2 cell = v_texcoord0 * u_shMask.y;

	// Ground-level world position, and the distance in pixels to each side of the border box
	// (negative outside it). A cell is 48 x 24 pixels.
	vec2 w = vec2(24.0 * (cell.x - cell.y), 12.0 * (cell.x + cell.y));
	float dx = min(w.x - u_shEdge.x, u_shEdge.y - w.x);
	float dy = min(w.y - u_shEdge.z, u_shEdge.w - w.y);

	float apron = u_shApron.x;
	vec2 projected = v_texcoord0;
	if (u_shApron.w > 0.5) {
		// Read cell centres so the correction spans a full cell regardless of mask supersampling.
		vec2 grid = projected * u_shMask.y - 0.5;
		vec2 base = (floor(grid) + 0.5) / u_shMask.y;
		vec2 d = vec2_splat(1.0 / u_shMask.y);
		vec2 f = fract(grid);
		float top = mix(texture2DLod(s_mask, base, 0.0).a, texture2DLod(s_mask, base + vec2(d.x, 0.0), 0.0).a, f.x);
		float bottom = mix(texture2DLod(s_mask, base + vec2(0.0, d.y), 0.0).a, texture2DLod(s_mask, base + d, 0.0).a, f.x);
		float lift = (mix(top, bottom, f.y) * 255.0 - 128.0) / 248.0;
		if (apron > 0.0) {
			float inside = min(dx, 2.0 * dy) - u_shBorder.x;
			lift *= smoothstep(0.0, u_shApron.w, inside);
		}
		projected += vec2_splat(lift / u_shMask.y);
	}
	vec4 m = Sample_Bspline(projected, u_shMask.x);
	float shroud_cov = m.b;
	float fog_cov = m.g;
	// The wide tail's coverage (Soft edge width past 1.2), read where the mask is.
	bool wide = u_shRamp.w > 0.5;
	float wide_s = 0.0;
	float wide_f = 0.0;
	if (wide) {
		vec4 mw = Sample_Wide_Bspline(projected, u_shApron.y);
		wide_s = mw.r;
		wide_f = mw.g;
	}
	if (apron > 0.0) {
		// Nearer the box than the border width, and past it: the coverage on the line through the
		// centres of the outermost playable cells, which is the box.
		if (dx < u_shBorder.x || dy < 0.5 * u_shBorder.x) {
			vec2 wc = clamp(w, u_shEdge.xz, u_shEdge.yw);
			vec2 cc = vec2(wc.y / 24.0 + wc.x / 48.0, wc.y / 24.0 - wc.x / 48.0);
			vec4 mc = Sample_Mask_Bspline(cc / u_shApron.z, u_shApron.y);
			shroud_cov = mc.b;
			fog_cov = mc.g;
			if (wide) {
				vec4 mwc = Sample_Wide_Bspline(cc / u_shApron.z, u_shApron.y);
				wide_s = mwc.r;
				wide_f = mwc.g;
			}
		}
	}

	// A very slow, small drift of the coverage: moves a soft edge by at most about 0.05 cell, and
	// is smaller than c_lo so it cannot light or darken ground away from an edge.
	float drift = sin(cell.x * 2.3 + u_shMask.z) * sin(cell.y * 1.9 - u_shMask.z * 0.8 + 1.5 * sin(cell.x * 0.7));
	float shift = u_shMask.w * drift;

	float s = smoothstep(u_shRamp.x, u_shRamp.y, shroud_cov + shift);
	float f = smoothstep(u_shRamp.x, u_shRamp.y, fog_cov + shift);
	if (wide) {
		// The 1.2 edge stretched wider (MapBounds::Shroud_Tail_Darkness does the same; keep the two alike).
		// The tail's coverage is capped at 0.5, the value on a straight cell boundary, so the tail darkens
		// explored ground no more than the 1.2 edge darkens that boundary. Never lighter than the one-cell edge.
		float ts = smoothstep(u_shRamp.x, u_shRamp.y, min(wide_s + shift, 0.5));
		float tf = smoothstep(u_shRamp.x, u_shRamp.y, min(wide_f + shift, 0.5));
		s = max(s, ts);
		f = max(f, tf);
	}

	float border = 0.0;
	float hazy = 0.0;
	if (apron > 0.0) {
		// The soft edge: shroud from the inner box to the outer one, round at the corners. On an open side haze in its
		// place (MapBounds::Soft_Edge_Cover and Scenery_Haze do the same).
		vec2 lo = (u_shInner.xz - w) / max(u_shInner.xz - u_shOuter.xz, vec2_splat(1.0));
		vec2 hi = (w - u_shInner.yw) / max(u_shOuter.yw - u_shInner.yw, vec2_splat(1.0));
		vec4 past = max(vec4(lo.x, hi.x, lo.y, hi.y), vec4_splat(0.0));
		vec4 shut = past * (vec4_splat(1.0) - u_shOpen);
		vec4 open = past * u_shOpen;
		border = smoothstep(0.0, 1.0, min(length(vec2(max(shut.x, shut.y), max(shut.z, shut.w))), 1.0));
		hazy = smoothstep(0.0, 1.0, min(length(vec2(max(open.x, open.y), max(open.z, open.w))), 1.0));
	} else if (u_shBorder.z > 0.5) {
		// Without the soft edge: the straight cut at the edge box, fading in over the border width.
		vec2 out_cells = vec2(max(-dx, 0.0) / 48.0, max(-dy, 0.0) / 24.0);
		float sd = (dx < 0.0 || dy < 0.0) ? -length(out_cells) : min(dx / 48.0, dy / 24.0);
		border = 1.0 - smoothstep(0.0, u_shBorder.x / 48.0, sd);
	}

	float trans_border = 1.0 - border;
	float dark = 1.0 - (1.0 - s) * trans_border;
	float alpha = (1.0 - s) * (1.0 - u_shBorder.w * f) * trans_border;
	// The haze takes its share of the land that shows; shroud and fog lie over both.
	float veil = alpha * hazy;
	alpha -= veil;

	// Dither where the transmission changes: the target is 8 bits, so a slow ramp over dark ground
	// would otherwise show contour lines. The noise is added to the result before it is rounded,
	// 0 .. 1 level, with half a level taken back out of the haze to keep the mean. (The
	// derivative is taken before the discard below so every pixel of a quad has one.)
	float g = saturate(fwidth(alpha) * Grid_Density() * 80.0) * u_shRamp.z;
	float haze_amt = max(dark, veil);
	if (alpha >= 0.99999 && haze_amt <= 0.0) {
		discard;
	}
	// The cloud is a slow gradient of dark values, which bands in 8 bits without dither, and so does the haze.
	// Scale dither smoothly over the first 1/255 of opacity so sub-LSB edges never pop to a full 1-LSB step.
	g = max(g, saturate(haze_amt * 255.0) * u_shRamp.z);
	vec3 haze = v_color0.rgb * (dark * m.r) + u_shHaze.rgb * (veil * (0.76 + 0.4 * m.r));
	float n = frac(52.9829189 * frac(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
	haze = max(haze - vec3_splat(0.5 / 255.0 * g), vec3_splat(0.0)) + vec3_splat(n * g / 255.0);

	gl_FragColor = vec4(haze, alpha);
}
