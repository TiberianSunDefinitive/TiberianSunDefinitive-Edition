/*
 * Fragment-only directional shadow map sampling helpers for fs_gpumesh.sc and fs_gpumesh_zoom.sc.
 * Kept out of gpumesh_common.sh so vs_gpumesh.sc and vs_gpumesh_shadow.sc do not declare a sampler.
 */
SAMPLER2D(s_meshShadow, 8);

float Mesh_Shadow_Pcf(vec3 wp_iso, float bias)
{
	if (u_meshShadow[3].x < 0.5) {
		return 1.0;
	}
	vec4 hp = vec4(wp_iso, 1.0);
	float su = dot(u_meshShadow[0], hp);
	float sv = dot(u_meshShadow[1], hp);
	float sd = dot(u_meshShadow[2], hp);
	if (su < 0.0 || su > 1.0 || sv < 0.0 || sv > 1.0 || sd < 0.0 || sd > 1.0) {
		return 1.0;
	}
	if (u_meshShadow[3].x > 1.5) {
		sv = 1.0 - sv;
	}
	float inv = u_meshShadow[3].y;
	float z_ref = sd - bias;
	float lit = 0.0;
	for (int y = -1; y <= 1; ++y) {
		for (int x = -1; x <= 1; ++x) {
			float d = texture2DLod(s_meshShadow, vec2(su + float(x) * inv, sv + float(y) * inv), 0.0).r;
			lit += (z_ref <= d) ? 1.0 : 0.0;
		}
	}
	return lit / 9.0;
}

float Mesh_Shadow_Vis(vec2 tact_px, float wz_local, vec3 wnorm)
{
	if (u_meshShadow[3].x < 0.5) {
		return 1.0;
	}
	// A face that looks straight at the viewer is painted rock with its light already in it (the TUN_ models). The bound is
	// that of the numbers' own rounding: on a round hull it would be less than a pixel.
	if (dot(wnorm, vec3(0.61237244, -0.61237244, 0.5)) > 0.999999) {
		return 1.0;
	}
	vec3 wnorm_iso = vec3(
		0.70710678 * (wnorm.x + wnorm.y),
		0.70710678 * (wnorm.x - wnorm.y),
		wnorm.z
	);
	vec3 sun_iso = normalize(-u_meshShadow[2].xyz);
	float ndl = dot(wnorm_iso, sun_iso);
	float gate = smoothstep(-0.05, 0.15, ndl);
	if (gate <= 0.0) {
		return 0.0;
	}
	float base_h = u_meshParams[11].w;
	vec3 wp_iso = vec3(
		tact_px.x,
		2.0 * (tact_px.y + 0.86602540 * (wz_local + base_h)),
		wz_local + base_h
	);
	float texel_world = u_meshShadow[3].z;
	vec3 wp_off = wp_iso + wnorm_iso * (1.6 * texel_world);
	float bias = u_meshShadow[3].w * (1.0 + 1.5 * (1.0 - clamp(ndl, 0.0, 1.0)));
	return Mesh_Shadow_Pcf(wp_off, bias) * gate;
}

float Mesh_Ground_Shadow(vec2 tact_px, float slope_over)
{
	if (u_meshShadow[3].x < 0.5) {
		return 0.0;
	}
	float base_h = u_meshParams[11].w;
	float z = slope_over + base_h;
	vec3 wp_iso = vec3(
		tact_px.x,
		2.0 * (tact_px.y + 0.86602540 * z),
		z
	);
	float bias = u_meshShadow[3].w * 2.5;
	return 1.0 - Mesh_Shadow_Pcf(wp_iso, bias);
}
