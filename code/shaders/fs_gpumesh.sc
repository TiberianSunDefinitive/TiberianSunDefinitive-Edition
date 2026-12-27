$input v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"
#include "gpumesh_shadow.sh"

// The meshes in the 1x world: depth, colour, material G-buffer and the shadow on the ground.
SAMPLER2D(s_meshAlbedo, 0);
SAMPLER2D(s_meshMask,   1);
SAMPLER2D(s_meshDetail, 5);	// Only with u_meshParams[11].x.
SAMPLER2D(s_meshDrawn,  6);	// Material pass: the 1x battlefield with all its objects. Only with u_meshParams[10].x. Mode 10: the pictures' texture.
SAMPLER2D(s_meshNight,  7);	// Building night window emission map. Only with u_meshParams[23].x.

// Shadow pass only: per part of the model, the shadow outline's main axis (cos, sin), then the middles and the half widths of its
// extent along that axis and the ones 45, 90 and 135 degrees from it (screen px from the draw point).
uniform vec4 u_meshNodes[72];

// Octahedral 15x15 view-normal encoding matching voxtc.h VoxelTc::Normal_Code (1..225).
float Encode_View_Normal(vec3 n)
{
	float s = abs(n.x) + abs(n.y) + abs(n.z);
	if (s < 1.0e-5) {
		return 0.0;
	}
	vec2 o = n.xy / s;
	if (n.z < 0.0) {
		o = (vec2(1.0, 1.0) - abs(o.yx)) * vec2(o.x >= 0.0 ? 1.0 : -1.0, o.y >= 0.0 ? 1.0 : -1.0);
	}
	float ix = clamp(floor((o.x * 0.5 + 0.5) * 14.0 + 0.5), 0.0, 14.0);
	float iy = clamp(floor((o.y * 0.5 + 0.5) * 14.0 + 0.5), 0.0, 14.0);
	return 1.0 + iy * 15.0 + ix;
}

// The picture of the machine at a place, its colour times its cover. fs_gpumesh_zoom.sc reads it the same way.
vec4 Card_Tile(vec2 p)
{
	return texture2DLod(s_meshDrawn, p * u_meshParams[20].x + u_meshParams[20].yz, 0.0);
}

vec4 Card_One(vec2 p)
{
	float o = u_meshParams[19].w;
	vec4 c = 0.25 * (Card_Tile(p + vec2(-o, -o)) + Card_Tile(p + vec2(o, -o)) + Card_Tile(p + vec2(-o, o)) + Card_Tile(p + vec2(o, o)));
	float share = u_meshParams[19].x;
	if (share > 0.995) {
		return (c.a < 0.5) ? vec4(0.0, 0.0, 0.0, 0.0) : vec4(c.rgb / c.a, 1.0);
	}
	return c * share;
}

// Signed distance from the union of the parts' outlines: one even layer however many parts overlap.
float Shadow_Distance(vec2 p)
{
	float best = 1.0e4;
	for (int i = 0; i < 24; ++i) {
		if (float(i) < u_meshParams[10].z) {
			vec2 axis = u_meshNodes[i * 3].xy;
			float u = dot(p, axis);
			float v = dot(p, vec2(-axis.y, axis.x));
			vec4 along = vec4(u, (u + v) * 0.70710678, v, (v - u) * 0.70710678);
			vec4 d = abs(along - u_meshNodes[i * 3 + 1]) - u_meshNodes[i * 3 + 2];
			best = min(best, max(max(d.x, d.y), max(d.z, d.w)));
		}
	}
	return best;
}

// The mesh's colour in the 1x world from pre-sampled mask/detail inputs.
vec3 World_Colour_Lit(vec2 uv, vec3 wnorm, vec3 bumped, vec4 alb, vec4 msk, float metal, float weight, vec4 place, vec3 part)
{
	msk.g *= (u_meshParams[16].x > 0.0) ? 0.0 : 1.0;	// A wreck's lamps are out.
	float shadow_vis = Mesh_Shadow_Vis(place.xy, place.z, wnorm);
	vec3 lit;
	if (u_meshParams[11].x > 0.5) {
		lit = Mesh_Lit_Detail(bumped, alb, msk, metal, weight, place.z, shadow_vis);
	} else {
		lit = Mesh_Lit(wnorm, alb, msk, place.z, shadow_vis);
	}
	float nw = 0.0;
	vec3 emis_keep = (u_meshParams[16].x <= 0.0) ? (alb.rgb * (msk.g * 1.15 * u_meshParams[23].z)) : vec3(0.0, 0.0, 0.0);
	if (u_meshParams[23].x > 0.5 && u_meshParams[23].y > 0.0 && u_meshParams[16].x <= 0.0) {
		vec3 ng = texture2DBias(s_meshNight, uv, u_meshParams[9].w).rgb;
		nw = smoothstep(0.15, 0.60, max(ng.r, max(ng.g, ng.b))) * u_meshParams[23].y;
		vec3 night_lit = ng * nw;
		lit = max(lit, night_lit);
		emis_keep = max(emis_keep, night_lit);
	}
	vec2 px = place.xy - u_meshParams[0].xy;
	vec3 color = Mesh_Burnt(lit, msk.r, part);
	if (u_meshParams[16].x <= 0.0) {
		color = max(Mesh_Weather(color, bumped, msk, metal, nw, px, part), emis_keep);
	}
	return Mesh_Overlay(color, px, place.z);
}

// The mesh's colour in the 1x world.
vec3 World_Colour(vec2 uv, vec3 wnorm, vec3 vnorm, vec4 place, vec3 part)
{
	vec4 alb = texture2DBias(s_meshAlbedo, uv, u_meshParams[9].w);
	vec4 msk = texture2DBias(s_meshMask, uv, u_meshParams[9].w);
	vec3 bumped = wnorm;
	float metal = 0.0;
	float weight = 0.0;
	if (u_meshParams[11].x > 0.5) {
		vec4 detail = texture2DBias(s_meshDetail, uv, u_meshParams[9].w);
		weight = Mesh_Detail_Weight(uv);
		bumped = Mesh_Detail_Normal(wnorm, vnorm, vec3(place.x, -place.y, place.w), uv, detail.rg, weight);
		metal = detail.b;
	}
	return World_Colour_Lit(uv, wnorm, bumped, alb, msk, metal, weight, place, part);
}

void main()
{
	gl_FragData[1] = vec4(0.0, 0.0, 0.0, 0.0);
	vec2 tact_px = v_texcoord1.xy;
	if (Mesh_Clipped(tact_px)) {
		discard;
	}
	float pass_mode = u_meshParams[1].z;
	if (pass_mode < 5.5 && (Mesh_Sunk(v_texcoord1.z) || Mesh_Buried(tact_px - u_meshParams[0].xy, v_texcoord1.z))) {
		discard;
	}

	// Exact match to gpu_voxels.md section 10: ground row key less 4/3 of screen height lift.
	float lift_units = 1.15470054 * v_texcoord1.z;
	float own_key = u_meshParams[1].x - tact_px.y - lift_units - u_meshParams[1].w;
	if (pass_mode < 5.5) {
		own_key -= Mesh_Stacked(tact_px.y - u_meshParams[0].y, v_texcoord1.w) + Mesh_Stacked_Clear(tact_px.y - u_meshParams[0].y);
	}
	float colour_key = (u_meshParams[8].z > 0.5) ? own_key : min(u_meshParams[1].y, own_key);

	if (pass_mode > 9.5) {
		// Mode 10: a cloaked or digging machine's picture, laid into the world by its rows.
		vec4 c = Card_One(tact_px);
		if (c.a < 0.5 / 255.0) {
			discard;
		}
		gl_FragDepth = clamp((Card_Key(tact_px.y - 0.5) + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = c;
		gl_FragData[1] = vec4(0.0, 0.0, 0.0, c.a);
	} else if (pass_mode > 5.5) {
		// Mode 6: the shadow, a quad on the ground, tested as a unit's painted shadow is (two units nearer than its row).
		vec3 n = u_meshParams[15].xyz;
		float over = 0.0;
		if (n.z > 0.0) {
			// On a slope: the height over the draw point of the ground in this pixel. Keyed as whichever of the ground and a thing that high is nearer.
			vec2 p = tact_px - u_meshParams[0].xy;
			over = -(0.70710678 * p.x * (n.x + n.y) + 1.41421356 * p.y * (n.x - n.y)) / max(n.z + 1.22474487 * (n.x - n.y), 0.2);
			own_key -= max(0.86602540 * over, 1.15470054 * over);
		}
		float cover = 0.0;
		if (u_meshParams[23].w > 0.5 && u_meshShadow[3].x > 0.5) {
			cover = Mesh_Ground_Shadow(tact_px, over);
			if (cover <= 0.004) {
				discard;
			}
		} else {
			cover = clamp(0.5 - Shadow_Distance(tact_px - u_meshParams[0].xy) / max(u_meshParams[10].y, 0.01), 0.0, 1.0);
			if (cover <= 0.0) {
				discard;
			}
		}
		gl_FragDepth = clamp((own_key + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = vec4(0.0, 0.0, 0.0, u_meshParams[10].x * cover);
	} else if (pass_mode > 0.5 && pass_mode < 1.5) {
		// Mode 1: World depth-only prepass (exact VoxDepth DepthPass semantics).
		gl_FragDepth = clamp((own_key + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = vec4(0.0, 0.0, 0.0, 0.0);
	} else if (pass_mode > 2.5) {
		// Mode 3: the picture itself. No colour is quite black, for the scene pass takes the silhouette from it.
		gl_FragDepth = gl_FragCoord.z;
		gl_FragData[0] = vec4(max(World_Colour(v_texcoord0, normalize(v_normal), normalize(v_texcoord2.xyz), v_texcoord1, v_texcoord3), vec3(1.0, 1.0, 1.0) / 255.0), 1.0);
	} else if (pass_mode > 1.5) {
		// Mode 2: Material G-buffer pass (VIEW_MATERIAL, fs_gpusprite.sc vehicle encoding).
		vec3 wnorm_i = normalize(v_normal);
		vec3 vnorm_i = normalize(v_texcoord2.xyz);
		float vcode = Encode_View_Normal(vnorm_i);
		float enc = clamp(floor(lift_units * 64.0 + 32768.0 + 0.5), 0.0, 65535.0);
		float hi = floor(enc / 256.0);
		float lo = enc - hi * 256.0;
		vec4 msk = vec4(0.0, 0.0, 0.5, 1.0);
		vec3 bumped_w = wnorm_i;
		float metal = 0.0;
		float weight = 0.0;
		if (u_meshParams[10].x > 0.5 || u_meshParams[23].w > 0.5) {
			msk = texture2DBias(s_meshMask, v_texcoord0, u_meshParams[9].w);
			if (u_meshParams[11].x > 0.5) {
				vec4 detail = texture2DBias(s_meshDetail, v_texcoord0, u_meshParams[9].w);
				weight = Mesh_Detail_Weight(v_texcoord0);
				bumped_w = Mesh_Detail_Normal(wnorm_i, vnorm_i, vec3(v_texcoord1.x, -v_texcoord1.y, v_texcoord1.w), v_texcoord0, detail.rg, weight);
				metal = detail.b;
			}
		}
		float over = 0.0;
		if (u_meshParams[10].x > 0.5) {
			// Anything drawn over the mesh since, in what the picture holds instead of the mesh's own colour.
			vec4 alb = texture2DBias(s_meshAlbedo, v_texcoord0, u_meshParams[9].w);
			vec3 own = World_Colour_Lit(v_texcoord0, wnorm_i, bumped_w, alb, msk, metal, weight, v_texcoord1, v_texcoord3);
			vec3 off = abs(texture2DLod(s_meshDrawn, tact_px * u_meshParams[5].xy, 0.0).rgb - own);
			over = floor(15.0 * smoothstep(0.012, 0.10, max(off.r, max(off.g, off.b))) + 0.5);
		}
		gl_FragDepth = clamp((colour_key + 0.25) / 65535.0, 0.0, 1.0);
		if (u_meshParams[23].w > 0.5) {
			vec3 vn = World_To_View_Normal(bumped_w);
			vn.z = max(vn.z, 0.02);
			vn = normalize(vn);
			float nx = clamp(floor(vn.x * 127.0 + 128.0 + 0.5), 0.0, 255.0);
			float ny = clamp(floor(vn.y * 127.0 + 128.0 + 0.5), 0.0, 255.0);
			float ao_v = clamp(msk.a * Mesh_Contact_AO(bumped_w, v_texcoord1.z), 0.0, 1.0);
			float rough = clamp(msk.b, 0.08, 0.95);
			float spec_v = clamp((1.0 - rough) * mix(0.60, 1.0, metal), 0.0, 1.0);
			if (u_meshParams[24].x > 0.005) {
				float up_wet = smoothstep(0.35, 0.85, bumped_w.z) * mix(0.25, 1.0, smoothstep(0.35, 0.95, msk.a));
				spec_v = max(spec_v, 0.45 * u_meshParams[24].x * up_wet);
			}
			float ao_q = clamp(floor(ao_v * 15.0 + 0.5), 0.0, 15.0);
			float spec_q = clamp(floor(spec_v * 15.0 + 0.5), 0.0, 15.0);
			float gb_b = ao_q * 16.0 + spec_q;
			gl_FragData[0] = vec4(nx / 255.0, ny / 255.0, gb_b / 255.0, (MESH_MATERIAL + 2.0 * over) / 255.0);
		} else {
			gl_FragData[0] = vec4(vcode / 255.0, hi / 255.0, lo / 255.0, (MESH_MATERIAL + 2.0 * over) / 255.0);
		}
	} else {
		gl_FragDepth = clamp((colour_key + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = vec4(World_Colour(v_texcoord0, normalize(v_normal), normalize(v_texcoord2.xyz), v_texcoord1, v_texcoord3), u_meshParams[2].w);
		gl_FragData[1] = vec4(0.0, 0.0, 0.0, 1.0);
	}
}
