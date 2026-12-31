/*
 * What a model's surface shows in the world, for the world passes (fs_gpumesh.sc) and for the models' own pictures (fs_gpumesh_tile.sc).
 * With gpumesh_common.sh, gpumesh_shadow.sh and the samplers s_meshAlbedo, s_meshMask, s_meshDetail and s_meshNight before it.
 */
#include "gpumesh_sign.sh"

// The mesh's colour in the 1x world from pre-sampled mask/detail inputs.
vec3 World_Colour_Lit(vec2 uv, vec3 wnorm, vec3 bumped, vec4 alb, vec4 msk, float metal, float weight, vec4 place, vec4 part)
{
	Mesh_Shine(part.w, alb, msk);
	vec4 lens;
	vec4 glass;
	vec3 glow;
	vec3 wash;
	Mesh_Lamps(place, wnorm, msk.r, lens, glass, glow, wash);
	vec4 face;
	vec4 calm;
	float given;
	Mesh_Signs(place.xy - u_meshParams[0].xy, face, calm, given, wash);
	glow = Mesh_Lamp_Paint(lens, glass, glow, alb, msk);
	float shadow_vis = Mesh_Shadow_Vis(place.xy, place.z, wnorm);
	vec3 lit;
	if (u_meshParams[11].x > 0.5) {
		lit = Mesh_Lit_Detail(bumped, alb, msk, metal, weight, place.z, shadow_vis);
	} else {
		lit = Mesh_Lit(wnorm, alb, msk, place.z, shadow_vis);
	}
	lit = max(min(lit + Mesh_Paint(alb, msk) * wash, vec3(1.0, 1.0, 1.0)), glow);
	float nw = 0.0;
	vec3 emis_keep = (u_meshParams[16].x <= 0.0) ? max(Mesh_Paint(alb, msk) * (msk.g * 1.15 * u_meshParams[23].z), glow) : vec3(0.0, 0.0, 0.0);
	if (u_meshParams[23].x > 0.5 && u_meshParams[23].y > 0.0 && u_meshParams[16].x <= 0.0) {
		vec3 ng = texture2DBias(s_meshNight, uv, u_meshParams[9].w).rgb * (1.0 - max(lens.a, glass.a));
		nw = smoothstep(0.15, 0.60, max(ng.r, max(ng.g, ng.b))) * u_meshParams[23].y;
		vec3 night_lit = ng * nw;
		lit = max(lit, night_lit);
		emis_keep = max(emis_keep, night_lit);
	}
	Mesh_Sign_Lay(face, given, lit, emis_keep, nw);
	vec2 px = place.xy - u_meshParams[0].xy;
	vec3 color = Mesh_Burnt(lit, msk.r, part.xyz);
	if (u_meshParams[16].x <= 0.0) {
		color = Mesh_Shown(max(Mesh_Weather(color, bumped, msk, metal, nw, px, part.xyz), emis_keep), emis_keep, msk.g);
	}
	return Mesh_Overlay(color, px, place.z);
}

// The mesh's colour in the 1x world.
vec3 World_Colour(vec2 uv, vec3 wnorm, vec3 vnorm, vec4 place, vec4 part)
{
	vec4 alb = texture2DBias(s_meshAlbedo, uv, u_meshParams[9].w);
	vec4 msk = Mesh_Open(texture2DBias(s_meshMask, uv, u_meshParams[9].w));
	float side = Mesh_Side(vec3(place.x, -place.y, place.w), vnorm);
	wnorm *= side;
	vnorm *= side;
	vec3 bumped = wnorm;
	float metal = 0.0;
	float weight = 0.0;
	if (u_meshParams[11].x > 0.5) {
		vec4 detail = texture2DBias(s_meshDetail, uv, u_meshParams[9].w);
		weight = Mesh_Detail_Weight(uv);
		bumped = Mesh_Detail_Normal(wnorm, vnorm, vec3(place.x, -place.y, place.w), uv, detail.rg, weight);
		metal = detail.b;
	}
	if (Mesh_Inside(side)) {
		alb.rgb = MESH_INSIDE_PAINT;
		msk = MESH_INSIDE_MASK;
		metal = 0.0;
	}
	return World_Colour_Lit(uv, wnorm, bumped, alb, msk, metal, weight, place, part);
}
