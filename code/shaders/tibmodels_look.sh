/*
 * Shared by the two fragment shaders of a Tiberium field (fs_tibmodels.sc, fs_tibmodels_zoom.sc). The light is that of the models
 * (gpumesh_common.sh Mesh_Lit); by night the crystals shine (Crystal_By_Night there).
 *
 * The rows of u_meshParams that mean something else here, or something of the whole field:
 *  [0]  xy unused: every cell has its own draw point (vs_tibmodels.sc)
 *  [1]  x the depth key of row 0 without an offset (0x8000); yw unused
 *  [2]  a: how far it is night
 *  [10] x: the shadow's darkness; in the material and zoom pass 1 with s_meshDrawn
 *  [11] w: 0, the elevation comes with the cell
 *  [13], [14] with [14].w set the soil carries veins: [13] the scroll, seconds and throb speed, [14].xyz crest speed, swing and wither
 *  [15] shadow: how far a unit of height throws it over level ground (mesh axes). Zoom pass: vs_tibmodels.sc
 *  [23] z: how much of their glow the crystals give at this hour, in this weather
 */
#define FIELD_MARK 31.0			// G-buffer alpha of what shines by itself in a field (fs_gpusprite.sc). fs_worldlight.sc and fs_haze_resolve.sc read B with it.
#define FIELD_SIGN 129.0		// In G: a model drew it, not a picture, which has 128. R is then 128 + how far something lies over it, 0 .. 15.

// The base's elevation on the map, mesh units (gpumesh.cpp Base_Elevation_Units).
float Field_Elevation(float z_adjust)
{
	return (-z_adjust - 1.0) * 1.15470054;
}

/*
 * The colour of a place. n: the normal, with the detail map's slopes when weight is not below 0. up: height over the ground under it.
 * own_glow: the cell's share of the glow. part: a place that goes with the cell, for the weather. ground: the light on the ground there, which is all
 * a vein has; the crystals shine by themselves and do not take it.
 */
vec3 Field_Colour(vec3 n, vec4 alb, vec4 msk, float metal, float weight, float up, float shadow_vis, float own_glow, vec3 part, vec3 ground)
{
	float glow = msk.g;
	msk.r = 0.0;
	msk.g = 0.0;
	vec3 lit;
	if (weight >= 0.0) {
		lit = Mesh_Lit_Detail(n, alb, msk, metal, weight, max(up, 0.0), shadow_vis);
	} else {
		lit = Mesh_Lit(n, alb, msk, max(up, 0.0), shadow_vis);
	}
	bool vein = u_meshParams[14].w > 0.5;
	vec3 tint = vec3_splat(1.0);
	if (vein) {
		float grain = Mesh_Noise(part.xy * 1.7) - 0.5;
		tint = (part.z + 0.18 * grain) * (vec3_splat(1.0) - own_glow * u_meshParams[14].z * vec3(0.8, 1.0, 1.15));
		part.z = up;
		lit *= ground;
	} else {
		lit *= 1.0 - (1.0 - CRYSTAL_SOIL) * u_meshParams[2].w * (1.0 - Crystal_Share(glow));
	}
	// Never brighter than the paint itself: a field that shines is still mineral.
	vec3 own = alb.rgb * min(vein ? glow * 1.45 : glow * 1.15 * u_meshParams[23].z * own_glow, 1.0) * (vein ? ground : vec3_splat(1.0));
	msk.g = glow;
	vec3 shown = max(Mesh_Weather(max(lit, own), n, msk, metal, 0.0, part.xy, part), own);
	return vein ? shown * tint : Crystal_By_Night(shown, u_meshParams[2].w * Crystal_Share(glow) * min(u_meshParams[23].z * own_glow, 1.0));
}
