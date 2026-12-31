$input v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3, v_texcoord4, v_texcoord5

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"
#include "gpumesh_shadow.sh"
#include "tibmodels_look.sh"

/*
 * A Tiberium field over the magnified battlefield, in the steps of fs_gpumesh_zoom.sc: mode 5 each sample's cover, mode 4 its share of
 * the colour. The quads of the other steps are drawn there, for the field as well. Later_Light and what it needs are the same as there.
 */
SAMPLER2D(s_meshAlbedo,     0);
SAMPLER2D(s_meshMask,       1);
SAMPLER2D(s_meshWorldDepth, 2);
SAMPLER2D(s_meshScene,      3);
SAMPLER2D(s_meshGeom,       4);
SAMPLER2D(s_meshDetail,     5);	// Only with u_meshParams[11].x.
SAMPLER2D(s_meshDrawn,      6);	// Only with u_meshParams[10].x.

vec4 Scene_At(vec2 tact_px)
{
	return texture2DLod(s_meshScene, u_meshParams[5].zw + (floor(tact_px) + 0.5) * u_meshParams[6].xy, 0.0);
}

float Mark_At(vec2 tact_px)
{
	vec4 g = floor(texture2DLod(s_meshGeom, (floor(tact_px) + 0.5) * u_meshParams[5].xy, 0.0) * 255.0 + 0.5);
	return (abs(g.a - 31.0) < 0.5 && abs(g.g - 129.0) < 0.5) ? (MESH_MATERIAL + 2.0 * (g.r - 128.0)) : g.a;	// A Tiberium field's (fs_tibmodels.sc).
}

bool Drawn_At(vec2 tact_px)
{
	return Is_Mesh_Mark(Mark_At(tact_px));
}

vec3 Later_Light(vec3 lit, vec3 broad, vec2 tact_px)
{
	if (u_meshParams[10].x < 0.5) {
		return lit;
	}
	vec3 done = vec3(0.02, 0.02, 0.02);
	vec3 drawn = done;
	vec3 done_here = done;
	vec3 drawn_here = done;
	vec3 drawn_most = vec3(0.0, 0.0, 0.0);
	float taps = 0.02;
	float covered = 0.0;
	bool own = false;
	for (int k = 0; k < 5; ++k) {
		vec2 e = (k == 0) ? vec2(0.0, 0.0) : ((k == 1) ? vec2(1.0, 0.0) : ((k == 2) ? vec2(-1.0, 0.0) : ((k == 3) ? vec2(0.0, 1.0) : vec2(0.0, -1.0))));
		vec2 q = tact_px + e;
		vec4 sc = Scene_At(q);
		vec3 dr = texture2DLod(s_meshDrawn, (floor(q) + 0.5) * u_meshParams[5].xy, 0.0).rgb;
		if (sc.a < 0.5 / 255.0) {
			done += sc.rgb;
			drawn += dr;
			drawn_most = max(drawn_most, dr);
			taps += 1.0;
		}
		float mark = Mark_At(q);
		if (k == 0) {
			done_here = sc.rgb;
			drawn_here = dr;
			own = Is_Mesh_Mark(mark);
			covered = Mesh_Covered(mark);
		} else if (!own) {
			covered = max(covered, Mesh_Covered(mark));	// The outline: the 1x pixel may hold the ground.
		}
	}
	if (covered > 0.0) {
		// What the mesh shows on average around this place in the 1x picture, weighted without a step from pixel to pixel, against what it would show.
		vec4 sum = vec4(0.0, 0.0, 0.0, 0.0);
		for (int j = 0; j < 9; ++j) {
			float oy = floor(float(j) / 3.0 + 0.001);
			vec2 at = floor(tact_px) + vec2(float(j) - oy * 3.0 - 1.0, oy - 1.0) + 0.5;
			if (Drawn_At(at)) {
				vec2 d = abs(at - tact_px);
				vec2 near = 0.75 - d * d;
				vec2 far = 0.5 * (1.5 - min(d, vec2(1.5, 1.5))) * (1.5 - min(d, vec2(1.5, 1.5)));
				sum += vec4(texture2DLod(s_meshDrawn, at * u_meshParams[5].xy, 0.0).rgb, 1.0) * ((d.x < 0.5) ? near.x : far.x) * ((d.y < 0.5) ? near.y : far.y);
			}
		}
		if (sum.a > 0.02) {
			vec3 seen = sum.rgb / sum.a;
			vec3 veil = max((seen - broad) / max(vec3(1.0, 1.0, 1.0) - broad, vec3(0.25, 0.25, 0.25)), (broad - seen) / max(broad, vec3(0.25, 0.25, 0.25)));
			float dense = clamp(max(veil.r, max(veil.g, veil.b)), 0.0, 1.0);
			lit = mix(lit, clamp(lit * (1.0 - dense) + seen - broad * (1.0 - dense), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), covered);
			covered *= smoothstep(0.5, 0.8, dense);
		}
	}
	// Light brighter than this is a glow over the mesh: as a factor it would bring out a single colour of a dark or coloured part.
	vec3 factor = clamp(done / drawn, vec3(0.0, 0.0, 0.0), vec3(1.15, 1.15, 1.15));
	vec3 base = min(drawn_here * factor, vec3(0.99, 0.99, 0.99));
	/*
	 * Added are the light the whole neighbourhood has more, and what is brighter than any pixel of it could be (a spark). Heat haze has
	 * only moved the 1x picture's pixels about; taken pixel by pixel they would lie on the sharp one as dark and light squares.
	 */
	vec3 broad_more = max((done - drawn * factor) / taps, vec3(0.0, 0.0, 0.0));
	vec3 more = broad_more + max(done_here - max(base, drawn_most * factor) - broad_more, vec3(0.0, 0.0, 0.0));
	vec3 sharp = clamp(lit * factor + more, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	// Near white a glow has nothing left to add to the bright colours, only to the others: there it covers the mesh.
	vec3 white = (done_here - base) / (vec3(1.0, 1.0, 1.0) - base);
	return mix(sharp, done_here, max(covered, clamp(min(white.r, min(white.g, white.b)), 0.0, 1.0)));
}

// 1 / count of v without a loss in 8 bits: over the samples j = 0 .. count - 1 the parts add up to v.
vec4 Sample_Part(vec4 v)
{
	float n = max(u_meshParams[8].w, 1.0);
	return floor((floor(v * 255.0 + 0.5) + u_meshParams[8].z) / n + 0.001) / 255.0;
}

void main()
{
	gl_FragData[1] = vec4(0.0, 0.0, 0.0, 0.0);
	float up = v_texcoord2.w;
	// The screen pixel's own middle decides about the interface and the world in front, the same for every sample.
	vec2 tact_px = v_texcoord1.xy + u_meshParams[6].zw / u_meshParams[0].zw;
	if (Mesh_Lod_Dither_Clip(gl_FragCoord.xy, u_meshParams[16].w) || Mesh_Clipped(tact_px) || up < -0.3 || Scene_At(tact_px).a > 0.5 / 255.0) {
		discard;
	}
	float z_adjust = floor(v_texcoord0.z + 0.5);
	float own_key = u_meshParams[1].x + z_adjust - v_texcoord1.y - 1.15470054 * v_texcoord1.z;
	float world_z_key = texture2DLod(s_meshWorldDepth, (floor(tact_px) + 0.5) * u_meshParams[5].xy, 0.0).r * 65535.0;
	// Where a model is in front, this view's own depth decides (fs_gpumesh_zoom.sc).
	if (world_z_key + 5.0 < own_key && !Drawn_At(tact_px)) {
		discard;
	}
	if (u_meshParams[1].z > 4.5) {
		gl_FragData[0] = Sample_Part(vec4(0.0, 0.0, 0.0, 1.0));
	} else {
		vec2 uv = v_texcoord0.xy;
		vec4 alb = texture2DBias(s_meshAlbedo, uv, u_meshParams[9].w);
		vec4 msk = texture2DBias(s_meshMask, uv, u_meshParams[9].w);
		vec3 vpos = vec3(v_texcoord1.x, -v_texcoord1.y, v_texcoord1.w);
		vec3 vnorm = normalize(v_texcoord2.xyz);
		float side = Mesh_Side(vpos, vnorm);
		vec3 wnorm = normalize(v_normal) * side;
		vec3 bumped = wnorm;
		float metal = 0.0;
		float weight = -1.0;
		if (u_meshParams[11].x > 0.5) {
			vec4 detail = texture2DBias(s_meshDetail, uv, u_meshParams[9].w);
			weight = Mesh_Detail_Weight(uv);
			bumped = Mesh_Detail_Normal(wnorm, vnorm * side, vpos, uv, detail.rg, weight);
			metal = detail.b;
		}
		float shadow_vis = Mesh_Shadow_Vis(v_texcoord1.xy, v_texcoord1.z + Field_Elevation(z_adjust), wnorm);
		vec3 lit = Field_Colour(bumped, alb, msk, metal, weight, up, shadow_vis, v_texcoord0.w, v_texcoord3, v_texcoord5);
		// The same surface without its fine texture, over about two pixels of the 1x picture.
		float blur = u_meshParams[9].w + log2(u_meshParams[0].z) + 1.0;
		vec3 fine = Field_Colour(wnorm, alb, msk, metal, -1.0, up, shadow_vis, v_texcoord0.w, v_texcoord3, v_texcoord5);
		vec3 broad = Field_Colour(wnorm, texture2DBias(s_meshAlbedo, uv, blur), texture2DBias(s_meshMask, uv, blur), metal, -1.0, up, shadow_vis, v_texcoord0.w, v_texcoord3, v_texcoord5);
		lit = Later_Light(lit, clamp(lit + broad - fine, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), tact_px);
		gl_FragData[0] = Sample_Part(vec4(lit, 0.0));
	}
}
