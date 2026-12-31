// Tree parameters are lateral tip travel, phase, inverse height and branch flexibility.
vec3 Tree_Wind(vec3 p, vec4 wind)
{
	float height = clamp(p.z * wind.z, 0.0, 1.0);
	float trunk = smoothstep(0.12, 0.96, height);
	float side = (p.x + p.y) * 0.70710678;
	float depth = (p.x - p.y) * 0.70710678;
	float outward = min(length(p.xy) * wind.z * 2.3, 1.0);
	float tips = smoothstep(0.28, 0.77, height) * (0.25 + 0.75 * outward) * wind.w;
	float branch = sin(2.0 * wind.y - 0.084 * side + 0.047 * depth - 2.6 * height);
	float leaf = sin(4.0 * wind.y + 0.28 * depth + 0.25 * side + 0.37 * p.z);
	float crosswind = wind.x * trunk * trunk + tips * (0.36 * branch + 0.094 * leaf);
	float downwind = tips * (0.23 * branch - 0.062 * leaf);
	p.xy += 0.70710678 * vec2(crosswind + downwind, crosswind - downwind);
	p.z += tips * (0.18 * branch + 0.068 * leaf);
	return p;
}
