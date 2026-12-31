$input v_color0, v_texcoord0

#include <bgfx_shader.sh>

/*
 * The world filter of the camera zoom (bgfxbackend.cpp Submit_World_Filter, worldfilter.h): drawn
 * in VIEW_ZOOM over the battlefield right after the standard magnification, from the same 1x
 * scene, so it replaces today's pixel only where it writes. vs_shroud is the vertex shader; the
 * sampler is point.
 *
 * The interface drawn over the world at 1x (health bars, brackets, text, order lines) wrote its
 * coverage into the scene's alpha this present, and the world is alpha 0. A screen pixel whose
 * standard footprint or filter footprint reads an interface texel is discarded, so it keeps the
 * standard pixel drawn before (bit for bit today's); a sharpening tap that lands on the interface
 * takes the centre texel's colour. No interface colour reaches a world pixel.
 *
 * Modes (u_wsParam.x):
 *   0  today's magnification (point at a whole zoom, sharp bilinear between); drawn only to carry
 *      the sharpening
 *   1  Pixel AA: each texel weighted by the share of the screen pixel it covers, blended in linear
 *      light; u_wsGeom1.zw moves the origin so the scroll phase stays still (worldfilter.h)
 *   2  Catmull-Rom (B = 0, C = 0.5), 4x4 taps
 *   3  Lanczos2, 4x4 taps, weights normalised
 * Modes 2 and 3 take the same origin shift as Pixel AA. Their outer taps that land on the interface
 * take the centre texel's colour; the inner 2x2 is in the discard test.
 * Vehicles only (u_wsVeh.z > 0): the pass writes only where the texel under the pixel belongs to a
 * GPU voxel in the world G-buffer (s_geom alpha = class 160, gpumaterial.h) and keeps the standard
 * pixel everywhere else.
 * Sharpening (u_wsParam.z, 0..1, 0 off): contrast-adaptive sharpening of each source texel before
 * it is magnified, the "better diagonals" 3x3 form of AMD FidelityFX CAS (MIT, Copyright (c) 2019
 * Advanced Micro Devices, Inc.; the licence text is in thirdparty/licenses/fidelityfx-cas.txt).
 * The texels are sharpened, then magnified, so at a whole zoom each texel stays one flat block.
 *
 * u_wsGeom0  x,y the shown part's top left in scene texels, z,w screen pixels per texel
 * u_wsGeom1  x,y the battlefield's top left in screen pixels, z,w the filter's origin shift in texels
 * u_wsClamp  x,y first and z,w last texel the taps may read (the shown part of the view)
 * u_wsParam  x mode, y 1 at a whole zoom on a whole origin, z sharpening, w 1 paints written pixels magenta
 * u_wsSize   x,y scene size in texels
 * u_wsVeh    x,y the world G-buffer's origin in scene texels, z,w its size (z <= 0: not vehicles only)
 */
SAMPLER2D(s_tex, 0);
SAMPLER2D(s_geom, 2);
uniform vec4 u_wsVeh;
uniform vec4 u_wsGeom0;
uniform vec4 u_wsGeom1;
uniform vec4 u_wsClamp;
uniform vec4 u_wsParam;
uniform vec4 u_wsSize;

vec4 wsFetch(vec2 t)
{
	vec2 c = clamp(t, u_wsClamp.xy, u_wsClamp.zw);
	return texture2DLod(s_tex, (c + 0.5) / u_wsSize.xy, 0.0);
}

float wsUi(vec2 t)
{
	return step(0.5 / 255.0, wsFetch(t).a);
}

// A sharpening tap: an interface texel gives the centre's colour.
vec3 wsTap(vec2 t, vec3 centre)
{
	vec4 s = wsFetch(t);
	return mix(s.rgb, centre, step(0.5 / 255.0, s.a));
}

// The source texel at t, sharpened when u_wsParam.z > 0.
vec3 wsTexel(vec2 t)
{
	vec3 e = wsFetch(t).rgb;
	if (u_wsParam.z <= 0.0) {
		return e;
	}
	vec3 a = wsTap(t + vec2(-1.0, -1.0), e);
	vec3 b = wsTap(t + vec2( 0.0, -1.0), e);
	vec3 c = wsTap(t + vec2( 1.0, -1.0), e);
	vec3 d = wsTap(t + vec2(-1.0,  0.0), e);
	vec3 f = wsTap(t + vec2( 1.0,  0.0), e);
	vec3 g = wsTap(t + vec2(-1.0,  1.0), e);
	vec3 h = wsTap(t + vec2( 0.0,  1.0), e);
	vec3 i = wsTap(t + vec2( 1.0,  1.0), e);
	// Soft minimum and maximum: the cross plus the whole 3x3.
	vec3 mn = min(min(min(d, e), min(f, b)), h);
	vec3 mn2 = min(mn, min(min(a, c), min(g, i)));
	mn += mn2;
	vec3 mx = max(max(max(d, e), max(f, b)), h);
	vec3 mx2 = max(mx, max(max(a, c), max(g, i)));
	mx += mx2;
	// Less sharpening where the neighbourhood is already near black or white.
	vec3 amp = clamp(min(mn, 2.0 - mx) / max(mx, vec3_splat(1.0e-5)), 0.0, 1.0);
	amp = sqrt(amp);
	float peak = -1.0 / mix(8.0, 5.0, clamp(u_wsParam.z, 0.0, 1.0));
	vec3 w = amp * peak;
	vec3 rcpWeight = 1.0 / (1.0 + 4.0 * w);
	return clamp((b * w + d * w + f * w + h * w + e) * rcpWeight, 0.0, 1.0);
}

// A kernel tap: the (sharpened) texel, or the centre's colour where the tap lands on the interface.
vec3 wsKernelTap(vec2 t, vec3 centre)
{
	if (wsFetch(t).a >= 0.5 / 255.0) {
		return centre;
	}
	return wsTexel(t);
}

// One row of the 4x4 kernel: texels x0 - 1 .. x0 + 2 at row y, weighted by wx.
vec3 wsKernelRow(float x0, float y, vec4 wx, vec3 centre)
{
	return wx.x * wsKernelTap(vec2(x0 - 1.0, y), centre) + wx.y * wsKernelTap(vec2(x0, y), centre)
		+ wx.z * wsKernelTap(vec2(x0 + 1.0, y), centre) + wx.w * wsKernelTap(vec2(x0 + 2.0, y), centre);
}

float wsLanczos2(float x)
{
	x = abs(x);
	if (x < 1.0e-4) {
		return 1.0;
	}
	if (x >= 2.0) {
		return 0.0;
	}
	float px = 3.14159265 * x;
	return 2.0 * sin(px) * sin(px * 0.5) / (px * px);
}

vec3 wsLinear(vec3 c)
{
	return pow(max(c, vec3_splat(0.0)), vec3_splat(2.2));
}

void main()
{
	vec2 zoom = max(u_wsGeom0.zw, vec2(1.0, 1.0));
	// The texel position of the pixel's centre as the standard magnification maps it.
	vec2 pstd = u_wsGeom0.xy + (gl_FragCoord.xy - u_wsGeom1.xy) / zoom;
	bool exact = u_wsParam.y > 0.5;

	// The standard footprint: the containing texel at a whole zoom, the bilinear pair between.
	vec2 s0 = exact ? floor(pstd) : floor(pstd - 0.5);
	vec2 s1 = exact ? s0 : s0 + 1.0;

	// The filter's footprint: texels b - 1 and b on each axis, weight wr on b.
	vec2 p = pstd + u_wsGeom1.zw;
	vec2 b;
	vec2 wr;
	bool kernel = u_wsParam.x > 1.5;
	if (kernel) {
		// The kernel's inner 2x2 is texels b - 1 and b.
		b = floor(p - 0.5) + 1.0;
		wr = vec2_splat(0.5);
	} else if (u_wsParam.x > 0.5) {
		vec2 half_px = 0.5 / zoom;
		b = floor(p + half_px);
		wr = clamp((p + half_px - b) * zoom, 0.0, 1.0);
		wr = mix(wr, vec2_splat(0.0), step(wr, vec2_splat(1.0e-4)));
		wr = mix(wr, vec2_splat(1.0), step(vec2_splat(1.0 - 1.0e-4), wr));
	} else if (exact) {
		b = floor(p);
		wr = vec2_splat(1.0);
	} else {
		b = floor(p + 0.5);
		wr = clamp((p - b) * zoom + 0.5, 0.0, 1.0);
	}

	float ui = wsUi(s0) + wsUi(vec2(s1.x, s0.y)) + wsUi(vec2(s0.x, s1.y)) + wsUi(s1)
		+ wsUi(b - 1.0) + wsUi(vec2(b.x, b.y - 1.0)) + wsUi(vec2(b.x - 1.0, b.y)) + wsUi(b);
	if (ui > 0.0) {
		discard;
	}
	if (u_wsVeh.z > 0.0) {
		// Voxel 160 and MESH_MATERIAL 161..191 share the geometry pass.
		vec2 g = floor(p) - u_wsVeh.xy;
		float cls = 0.0;
		if (g.x >= 0.0 && g.y >= 0.0 && g.x < u_wsVeh.z && g.y < u_wsVeh.w) {
			cls = texture2DLod(s_geom, (g + 0.5) / u_wsVeh.zw, 0.0).a * 255.0;
		}
		if (cls < 159.5 || cls > 191.5) {
			discard;
		}
	}

	vec3 res;
	bool flat_x = wr.x == 0.0 || wr.x == 1.0;
	bool flat_y = wr.y == 0.0 || wr.y == 1.0;
	if (kernel) {
		vec2 q = p - 0.5;
		vec2 i = floor(q);
		vec2 t = q - i;
		vec2 w0;
		vec2 w1;
		vec2 w2;
		vec2 w3;
		if (u_wsParam.x < 2.5) {
			w0 = t * (-0.5 + t * (1.0 - 0.5 * t));
			w1 = 1.0 + t * t * (-2.5 + 1.5 * t);
			w2 = t * (0.5 + t * (2.0 - 1.5 * t));
			w3 = t * t * (-0.5 + 0.5 * t);
		} else {
			w0 = vec2(wsLanczos2(t.x + 1.0), wsLanczos2(t.y + 1.0));
			w1 = vec2(wsLanczos2(t.x), wsLanczos2(t.y));
			w2 = vec2(wsLanczos2(1.0 - t.x), wsLanczos2(1.0 - t.y));
			w3 = vec2(wsLanczos2(2.0 - t.x), wsLanczos2(2.0 - t.y));
			vec2 sum = w0 + w1 + w2 + w3;
			w0 /= sum;
			w1 /= sum;
			w2 /= sum;
			w3 /= sum;
		}
		vec3 e = wsTexel(floor(p));
		vec4 wx = vec4(w0.x, w1.x, w2.x, w3.x);
		vec3 r0 = wsKernelRow(i.x, i.y - 1.0, wx, e);
		vec3 r1 = wsKernelRow(i.x, i.y, wx, e);
		vec3 r2 = wsKernelRow(i.x, i.y + 1.0, wx, e);
		vec3 r3 = wsKernelRow(i.x, i.y + 2.0, wx, e);
		res = clamp(w0.y * r0 + w1.y * r1 + w2.y * r2 + w3.y * r3, 0.0, 1.0);
	} else if (flat_x && flat_y) {
		// The pixel lies inside one texel: that texel, exactly.
		res = wsTexel(b - 1.0 + step(0.5, wr));
	} else {
		vec3 c00 = wsTexel(b - 1.0);
		vec3 c10 = wsTexel(vec2(b.x, b.y - 1.0));
		vec3 c01 = wsTexel(vec2(b.x - 1.0, b.y));
		vec3 c11 = wsTexel(b);
		if (u_wsParam.x > 0.5) {
			vec3 l = mix(mix(wsLinear(c00), wsLinear(c10), wr.x), mix(wsLinear(c01), wsLinear(c11), wr.x), wr.y);
			res = pow(max(l, vec3_splat(0.0)), vec3_splat(1.0 / 2.2));
		} else {
			res = mix(mix(c00, c10, wr.x), mix(c01, c11, wr.x), wr.y);
		}
	}

	if (u_wsParam.w > 0.5) {
		res = vec3(1.0, 0.0, 1.0);
	}
	gl_FragColor = vec4(res, 1.0);
}
