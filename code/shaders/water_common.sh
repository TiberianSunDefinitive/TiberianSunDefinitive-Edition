/*
 * Shared water surface functions (docs/gpu_water_stealth.md section 3), included by
 * fs_gputerrain.sc (the water itself), fs_worldlight.sc (lights reflected on it) and
 * fs_waterfx.sc (puddles, mist), so every pass sees the same moving surface.
 *
 * Coordinates: "ground px" g = (screen x, 2 x screen y) in absolute world pixels, so patterns are
 * round on the ground; x right, y toward the viewer. Time t in game frames (smoothed; still when
 * paused). Nothing here is random: noise is a fixed hash of the position, so there is no tiling
 * repeat and no simulation random number.
 */

#include "field_common.sh"

/*
 * The water fields lie in one 2N x 3N texture (gputerrain.cpp Water_Upload_Field): at the top left the field (shore distance,
 * waterfall churn, mist, puddles), beside it the flow (current, body class, body shape), a texel a cell; below them the surf's
 * field (water_surf.sh), two texels a cell.
 */
#define WATER_FIELD_UV(cells) ((cells) * vec2(u_field.w, u_field.y * (1.0 / 3.0)))
#define WATER_FLOW_UV(cells) ((cells) * vec2(u_field.w, u_field.y * (1.0 / 3.0)) + vec2(0.5, 0.0))
#define SURF_FIELD_UV(cells) ((cells) * vec2(u_field.y, u_field.y * (2.0 / 3.0)) + vec2(0.0, 1.0 / 3.0))

/*
 * A grid point is hashed from each of the four squares round it, and all four must get the same value. Without "precise" a
 * driver may work out (i + 1) x 0.1031 as i x 0.1031 + 0.1031: the last bits differ, the hash turns them into another number,
 * and the noise jumps along the edge of a square. It happens at 1 point in 400 near the world's origin and 1 in 50 far from it.
 */
float Wc_Hash(vec2 p)
{
	precise vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	precise float h = fract((p3.x + p3.y) * p3.z);
	return h;
}

// Value noise 0..1 with its derivatives: x value, yz d/dp.
vec3 Wc_Noised(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
	vec2 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	float a = Wc_Hash(i);
	float b = Wc_Hash(ib);
	float c = Wc_Hash(ic);
	float d = Wc_Hash(id);
	float k1 = b - a;
	float k2 = c - a;
	float k4 = a - b - c + d;
	return vec3(a + k1 * u.x + k2 * u.y + k4 * u.x * u.y,
		du * vec2(k1 + k4 * u.y, k2 + k4 * u.x));
}

float Wc_Noise(vec2 p)
{
	return Wc_Noised(p).x;
}

/*
 * One wave layer: two octaves of noise in axes turned to heading dir (unit, ground), wave number
 * k along it and k x stretch across it, drifting downwind by speed x t (the second octave a little
 * faster and sideways, so the pattern evolves rather than slides). Returns the height gradient in
 * ground px (per ground px) times the layer height.
 */
vec2 Wc_Layer(vec2 g, vec2 dir, float k, float stretch, float speed, float height, float t, vec2 seed)
{
	vec2 across = vec2(-dir.y, dir.x);
	float ka = k;
	float kc = k * stretch;
	vec2 q = vec2(dot(g, dir) * ka, dot(g, across) * kc) - vec2(t * speed, 0.0) + seed;
	vec3 n1 = Wc_Noised(q);
	vec3 n2 = Wc_Noised(q * 2.03 + vec2(t * speed * 0.7, t * speed * 0.45) + vec2(17.3, 5.1));
	vec2 dq = n1.yz + 0.5 * 2.03 * n2.yz;
	// Back to ground axes: q = M g, grad_g = M^T grad_q.
	vec2 grad = dir * (dq.x * ka) + across * (dq.y * kc);
	return grad * height;
}

/*
 * Drop rings of falling rain on a grid of cell ground px: at most one drop per grid cell at a time,
 * born at a hashed place and moment, its ring growing to radius and fading. Returns a height
 * gradient (ground px) to add to the waves. density 0..1 = share of cells holding a drop.
 */
vec2 Wc_Rings(vec2 g, float t, float cell, float radius, float rate, float density)
{
	vec2 grad = vec2(0.0, 0.0);
	vec2 base = floor(g / cell - 0.5);
	for (int j = 0; j < 2; ++j) {
		for (int i = 0; i < 2; ++i) {
			precise vec2 c = base + vec2(float(i), float(j));
			float h0 = Wc_Hash(c + vec2(3.7, 1.9));
			float life = t * rate + h0;
			float n = floor(life);
			float ph = life - n;
			float on = step(Wc_Hash(c + vec2(n * 0.137, n * 0.071)), density);
			vec2 at = (c + 0.2 + 0.6 * vec2(Wc_Hash(c + vec2(n, 7.0)), Wc_Hash(c + vec2(11.0, n)))) * cell;
			vec2 d = g - at;
			float r = length(d);
			float x = (r - ph * radius) / 1.6;
			float env = on * (1.0 - ph) * (1.0 - ph);
			// Height = env x exp(-x^2); its radial slope pushes the normal out of the ring.
			float slope = -2.0 * x * exp(-x * x) * env / 1.6;
			grad += (r > 0.001) ? (d / r) * slope : vec2(0.0, 0.0);
		}
	}
	return grad;
}

/*
 * The rings of rain on still water, a small pool out of the wind: closer together, smaller and finer than Wc_Rings', each
 * with a second ring inside it. rate and density: Wc_Rings'.
 */
vec2 Wc_Still_Rings(vec2 g, float t, float rate, float density)
{
	const float cell = 17.0;
	vec2 grad = vec2(0.0, 0.0);
	vec2 base = floor(g / cell - 0.5);
	for (int j = 0; j < 2; ++j) {
		for (int i = 0; i < 2; ++i) {
			vec2 c = base + vec2(float(i), float(j));
			float life = t * rate + Wc_Hash(c + vec2(3.7, 1.9));
			float n = floor(life);
			float ph = life - n;
			vec2 d = g - (c + 0.2 + 0.6 * vec2(Wc_Hash(c + vec2(n, 7.0)), Wc_Hash(c + vec2(11.0, n)))) * cell;
			float r = length(d);
			float x = r - 8.0 * ph;
			float y = x + 2.4;
			float slope = -2.0 * (x * exp(-x * x) + 0.6 * y * exp(-y * y)) * (1.0 - ph) * (1.0 - ph);
			slope *= step(Wc_Hash(c + vec2(n * 0.137, n * 0.071)), min(density * 1.6, 1.0));
			grad += (r > 0.001) ? (d / r) * slope : vec2(0.0, 0.0);
		}
	}
	return grad;
}

/*
 * The water surface's height gradient at ground px g (both wave layers, steeper in rain, plus
 * the drop rings). wind: unit ground direction. p0: (A scale, A stretch, A speed, A height),
 * p1: (B scale, B angle, B speed, B height), p2: (rain 0..1, rain roughness, ring slope, ring density),
 * p3: (ring cell, ring radius, ring rate, unused).
 * Sea state (seastate.h): s0 = (extra wave time, sea state here 0..1, chop wave number, chop height),
 * s1 = (chop stretch, chop speed, gust patchiness, unused). At sea state 0 the extra time is 0 and the
 * chop layers are skipped, so the surface is exactly the calm one.
 */
vec2 Wc_Surface(vec2 g, float t, vec2 wind, vec4 p0, vec4 p1, vec4 p2, vec4 p3, vec4 s0, vec4 s1)
{
	float tw = t + s0.x;
	float ca = cos(p1.y);
	float sa = sin(p1.y);
	vec2 dir_b = vec2(wind.x * ca - wind.y * sa, wind.x * sa + wind.y * ca);
	vec2 gw = g;
	if (s0.y > 0.002) {
		// Domain-warp storm wave coordinates so crests bend organically rather than forming straight wind lanes.
		vec2 wq = g * 0.0075 + vec2(tw * 0.0018, -tw * 0.0013);
		vec2 wb = vec2(Wc_Noise(wq + vec2(2.3, 8.7)), Wc_Noise(wq + vec2(11.1, 4.5)));
		gw += (wb - 0.5) * (12.0 * s0.y);
	}
	vec2 grad = Wc_Layer(gw, wind, p0.x, p0.y, p0.z, p0.w, tw, vec2(0.0, 0.0))
		+ Wc_Layer(gw, dir_b, p1.x, 1.0, p1.z, p1.w, tw, vec2(41.7, 13.3));
	if (s0.y > 0.002) {
		// Short steep crests running with the wind and a second set across it, in 2-octave gust patches.
		vec2 dir_c = vec2(wind.x * 0.6216 + wind.y * 0.7833, -wind.x * 0.7833 + wind.y * 0.6216);
		float g0 = Wc_Noise(g * 0.0045 + vec2(tw * 0.0016, -tw * 0.0011) + vec2(9.1, 3.7));
		float g1 = Wc_Noise(g * 0.011 - vec2(tw * 0.0022, tw * 0.0014) + vec2(3.7, 14.2));
		float patch = 1.0 - s1.z + 2.0 * s1.z * (0.65 * g0 + 0.35 * g1);
		float amp = s0.y * patch;
		grad += amp * (Wc_Layer(gw, wind, s0.z, s1.x, s1.y, s0.w, tw, vec2(77.1, 29.9))
			+ Wc_Layer(gw, dir_c, s0.z * 0.71, 1.0, s1.y * 0.8, s0.w * 0.6, tw, vec2(5.5, 91.2)));
	}
	grad *= 1.0 + p2.y * p2.x;
	if (p2.x > 0.01) {
		grad += p2.z * Wc_Rings(g, t, p3.x, p3.y, p3.z, p2.w * p2.x);
	}
	return grad;
}

/*
 * A rain puddle in a crater: the crater field a (water field alpha, bilinear over cells: 1 under
 * a crater, 0.39 under a scorch mark) against a threshold that rises as the ground dries, with a
 * rim made irregular by fixed noise (no cell grid, and the puddle is not a disc). 0..1.
 */
float Wc_Puddle(float a, vec2 g, float thr, float edge)
{
	float rim = (Wc_Noise(g * 0.045) - 0.5) * 0.24 + (Wc_Noise(g * 0.13 + vec2(5.3, 1.7)) - 0.5) * 0.08;
	return smoothstep(thr - edge, thr + edge, a + rim);
}

// Unit surface normal (ground axes x right, y toward the viewer, z up) from a height gradient.
vec3 Wc_Normal(vec2 grad)
{
	return normalize(vec3(-grad.x, -grad.y, 1.0));
}

// The view direction (surface to eye) of the isometric camera, ground axes.
vec3 Wc_View()
{
	return vec3(0.0, 0.7071, 0.7071);
}

/*
 * Fine shingled capillary wavelets for sunlit and moonlit micro-diffusion on calm rivers, canals and lakes.
 * Two crossed anisotropic layers stretched across the view/wind axis so crests read as horizontal-diagonal
 * scales at 1x and stay crisp at 2x/4x without aliasing.
 */
vec2 Wc_Capillary(vec2 g, float t, vec2 wind, float amp)
{
	vec2 d1 = normalize(mix(wind, vec2(0.14, 0.99), 0.68));
	vec2 d2 = vec2(d1.x * 0.82 - d1.y * 0.57, d1.x * 0.57 + d1.y * 0.82);
	vec2 a1 = vec2(-d1.y, d1.x);
	vec2 a2 = vec2(-d2.y, d2.x);
	const float k1a = 0.155;
	const float k1c = 0.042;
	vec2 q1 = vec2(dot(g, d1) * k1a, dot(g, a1) * k1c) - vec2(t * 0.022, 0.0) + vec2(63.1, 19.7);
	vec3 n1 = Wc_Noised(q1);
	vec3 n1b = Wc_Noised(q1 * 1.97 + vec2(t * 0.016, t * 0.010) + vec2(11.3, 4.7));
	vec2 dq1 = n1.yz + 0.42 * 1.97 * n1b.yz;
	vec2 g1 = (d1 * (dq1.x * k1a) + a1 * (dq1.y * k1c)) * 0.58;

	const float k2a = 0.225;
	const float k2c = 0.078;
	vec2 q2 = vec2(dot(g, d2) * k2a, dot(g, a2) * k2c) - vec2(t * 0.028, 0.0) + vec2(27.4, 83.2);
	vec3 n2 = Wc_Noised(q2);
	vec2 g2 = (d2 * (n2.y * k2a) + a2 * (n2.z * k2c)) * 0.30;
	return (g1 + g2) * amp;
}

// Virtual telephoto camera ray (surface to eye) over normalized shown viewport vp in [-1, 1]^2 (waterglint.h DIFF_*).
vec3 Wc_Iso_View(vec2 vp, float fov_y, float aspect)
{
	vec3 v0 = vec3(0.382, 0.806, 0.452);
	vec3 r_cam = vec3(0.9036, -0.4283, 0.0);
	vec3 u_cam = vec3(-0.1935, -0.4084, 0.8921);
	float fov_x = fov_y * min(clamp(aspect, 0.75, 2.2) * 0.68, 1.18);
	return normalize(v0 - vp.x * fov_x * r_cam + vp.y * fov_y * u_cam);
}

// Normalized Trowbridge-Reitz GGX microfacet lobe (1 at ndh = 1, long physical diffusion tail).
float Wc_Ggx(float ndh, float alpha)
{
	float a2 = alpha * alpha;
	float d = ndh * ndh * (a2 - 1.0) + 1.0;
	float r = a2 / max(d, 1.0e-5);
	return r * r;
}
