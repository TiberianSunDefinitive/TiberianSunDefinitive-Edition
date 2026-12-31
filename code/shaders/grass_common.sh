/*
 * Grass clumps and wind (gputerrain.h GpuGroundLook CLUMP_*, gpugrass.h GpuGrassLook, docs/gpu_ground_shading.md section 16).
 * Shared by the terrain pass (fs_gputerrain.sc) and the grass blade layer (vs_grassblade.sc): both read the same clump at
 * the same ground point, so a blade and the ground it stands on lean, light and colour alike. A ground point is the
 * absolute screen pixel with y doubled (the 2:1 ground), as the terrain's other ground effects use.
 */

// "precise": see water_common.sh Wc_Hash. Without it a clump can jump along the edge of a square of its grid.
vec2 Grass_Hash2(vec2 p)
{
	precise vec3 p3 = fract(vec3(p.x, p.y, p.x) * vec3(0.1031, 0.1030, 0.0973));
	p3 += dot(p3, p3.yzx + 33.33);
	precise vec2 h = fract((p3.xx + p3.yz) * p3.zy);
	return h;
}

float Grass_Hash1(vec2 p)
{
	precise vec3 p3 = fract(vec3(p.x, p.y, p.x) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	precise float h = fract((p3.x + p3.y) * p3.z);
	return h;
}

// The clump at ground point g, clumps about `size` ground px apart: xy the offset from the clump's centre in clump units
// (0 at the centre, about 0.5 at its rim), z the gap to the nearest other clump (0 on the border between two), w the
// clump's id, 0 .. 1.
vec4 Grass_Clump(vec2 g, float size)
{
	vec2 p = g / size;
	vec2 i = floor(p);
	vec2 f = p - i;
	float d1 = 8.0;
	float d2 = 8.0;
	vec2 o1 = vec2(0.0, 0.0);
	vec2 id1 = i;
	for (int y = -1; y <= 1; ++y) {
		for (int x = -1; x <= 1; ++x) {
			vec2 c = vec2(float(x), float(y));
			precise vec2 id = i + c;
			vec2 d = f - (c + 0.15 + 0.7 * Grass_Hash2(id));
			float dd = dot(d, d);
			if (dd < d1) {
				d2 = d1;
				d1 = dd;
				o1 = d;
				id1 = id;
			} else if (dd < d2) {
				d2 = dd;
			}
		}
	}
	return vec4(o1, sqrt(d2) - sqrt(d1), Grass_Hash1(id1 + vec2(17.0, 59.0)));
}

// The wind band at phase ph (radians), -1 .. 1: the terrain's travelling bands of lighter and darker grass.
float Grass_Band(float ph)
{
	return (sin(ph) + 0.5 * sin(2.0 * ph + 1.7)) * (1.0 / 1.5);
}

// The lean of a clump's blades in ground axes (x right, y toward the viewer), about 0 .. 1: outward from the clump's centre,
// a slant of the clump's own and the wind's push (wind: unit direction, push: its share now).
vec2 Grass_Lean(vec4 clump, vec2 wind, float push, float outward, float own)
{
	vec2 slant = Grass_Hash2(vec2(clump.w * 97.0, 3.1)) - 0.5;
	return clump.xy * outward + slant * own + wind * push;
}

// How dry a clump is, 0 .. 1: a share of the clumps turn yellow-olive, more of them near Tiberium (tib 0 .. 1).
float Grass_Dry(vec4 clump, float share, float tib)
{
	float h = Grass_Hash1(vec2(clump.w * 31.0, 7.7));
	return clamp(smoothstep(1.0 - share, 1.0, h) + tib, 0.0, 1.0);
}
