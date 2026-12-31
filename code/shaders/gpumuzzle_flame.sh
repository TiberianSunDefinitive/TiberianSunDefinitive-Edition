/*
 * The muzzle flame's picture, in plain GLSL: gpumuzzle.cpp's shader and the web viewer of tools/vehicle_3d use this text.
 *
 * Muzzle_Flame(at, len, radius, facing, age, seed, soft)
 *  at      place in the picture, 1x pixels: x along the barrel away from the muzzle, y across it
 *  len     the tongue's length as seen (shorter the more the barrel points at or away from the viewer), 1x pixels
 *  radius  of the ball of fire at the muzzle, 1x pixels
 *  facing  0 a barrel seen from the side .. 1 a barrel along the line of sight
 *  age     0 the shot .. 1 gone
 *  seed    0 .. 1, another one for every shot
 *  soft    1x pixels one pixel of the target covers: nothing is drawn finer
 * Returns heat (about 0 .. 2) in x and the glow around the flame (0 .. 1) in y.
 * "precise" in its noise: see water_common.sh Wc_Hash.
 */
float Muzzle_Hash(vec2 p)
{
	precise vec3 q = fract(vec3(p.x, p.y, p.x) * 0.1031);
	q += dot(q, q.yzx + 33.33);
	precise float h = fract((q.x + q.y) * q.z);
	return h;
}

float Muzzle_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	f = f * f * (3.0 - 2.0 * f);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	return mix(mix(Muzzle_Hash(i), Muzzle_Hash(ib), f.x),
		mix(Muzzle_Hash(ic), Muzzle_Hash(id), f.x), f.y);
}

vec2 Muzzle_Flame(vec2 at, float len, float radius, float facing, float age, float seed, float soft)
{
	float s1 = Muzzle_Hash(vec2(seed * 91.7 + 1.3, 7.1));
	float s2 = Muzzle_Hash(vec2(seed * 57.3 + 4.9, 2.7));
	float s3 = Muzzle_Hash(vec2(seed * 23.9 + 8.2, 5.3));
	float life = 1.0 - age;
	float r = radius * (0.88 + 0.24 * s1) * (1.0 - 0.35 * age);
	vec2 p = at / max(r, 0.01);
	float edge = soft / max(r, 0.01);

	// The ball at the muzzle.
	vec2 b = p - vec2(0.70 * (1.0 - facing), 0.0);
	float d = length(b);
	float ball = 1.60 * exp(-1.65 * d * d) * (1.0 - 0.45 * age);

	// The tongue: as wide as the ball, narrowing to a point; the gas streams outward and frays its edge.
	float reach = max(len * (0.80 + 0.40 * s2) / max(r, 0.01), 0.01);
	float u = p.x / reach;
	float stream = Muzzle_Noise(vec2(p.x * 1.15 - age * 5.0 + seed * 37.0, p.y * 0.9 + s3 * 19.0));
	float sway = (s3 - 0.5) * 0.30 * u * u + (stream - 0.5) * 0.46 * u;
	float wide = 1.22 * pow(max(1.0 - u, 0.0), 1.05) * (0.72 + 0.56 * stream) + 0.5 * edge;
	float across = abs(p.y - sway * reach * 0.35) / max(wide, 0.02);
	float tongue = exp(-2.2 * across * across) * smoothstep(-0.25, 0.45, p.x) * (1.0 - smoothstep(0.45, 1.0, u));
	tongue *= (1.65 - 0.85 * u) * (1.0 - smoothstep(0.35, 1.1, u + age * 0.9) * 0.7) * smoothstep(0.0, 1.2, reach);

	// Short side jets between the barrels: a star when the gun looks at the viewer, a hint of it from the side.
	vec2 z1 = b / max(d, 1.0e-4);						// The direction as a complex number: its powers are the angle's multiples.
	vec2 z2 = vec2(z1.x * z1.x - z1.y * z1.y, 2.0 * z1.x * z1.y);
	vec2 z4 = vec2(z2.x * z2.x - z2.y * z2.y, 2.0 * z2.x * z2.y);
	vec2 z5 = vec2(z4.x * z1.x - z4.y * z1.y, z4.x * z1.y + z4.y * z1.x);
	float turn1 = s1 * 6.28318;
	float turn2 = s2 * 6.28318;
	float star = pow(max(0.5 + 0.5 * (z5.x * cos(turn1) - z5.y * sin(turn1)), 0.0), 5.0) * (0.55 + 0.45 * (z2.x * cos(turn2) - z2.y * sin(turn2)));
	float jets = max(star, 0.0) * exp(-1.15 * d) * (0.35 + 0.75 * facing) * (1.0 - age);

	float heat = (max(ball, tongue) + 0.30 * min(ball, tongue) + jets) * pow(max(life, 0.0), 0.75);
	float halo = exp(-0.42 * dot(b, b)) * life;
	return vec2(max(heat - 0.03, 0.0), halo);
}

// Its light: white where it is hottest, through yellow and the shot's own colour to a dark red edge.
vec3 Muzzle_Light(vec2 flame, vec3 tint)
{
	float h = flame.x;
	vec3 fire = tint * vec3(1.0, 0.62, 0.30) * smoothstep(0.0, 0.42, h);
	fire = mix(fire, tint * vec3(1.0, 0.94, 0.72), smoothstep(0.28, 0.72, h));
	fire = mix(fire, vec3(1.0, 1.0, 0.97), smoothstep(0.62, 1.05, h));
	return fire + tint * vec3(1.0, 0.55, 0.20) * (0.28 * flame.y);
}
