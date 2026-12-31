/*
 * A Tiberium crystal by night, from the colour c it has by day: lit from within, all but its deepest facets near full brightness, the lighter
 * the paler and the nearer to cyan, so that green turns to mint and blue to ice. The same for models (gpumesh_common.sh) and true-colour
 * pictures (fs_gpusprite.sc). Measured on 8-bit fields (Fx_Field_Crystal there) with the glow of their haze over them.
 */
vec3 Crystal_Shine(vec3 c)
{
	float peak = clamp(max(c.r, max(c.g, c.b)), 0.02, 1.0);
	float low = min(c.r, min(c.g, c.b));
	vec3 hue = mix(c / peak, vec3(1.0, 1.0, 1.0), 0.04 + 1.1 * low * low);
	float most = max(hue.g, hue.b);
	hue.yz += (vec2(most, most) - hue.yz) * (min(0.03 + 1.45 * low, 0.85) * clamp(2.0 * (most - hue.r), 0.0, 1.0));
	return hue * (1.0 - pow(1.0 - peak, 2.5));
}
