$input v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>

// Dedicated cliff zoom pass (VIEW_ZOOM: Mode 5 cover and Mode 4 colour). Never writes gl_FragDepth.
SAMPLER2D(s_meshAlbedo,     0);
SAMPLER2D(s_meshMask,       1);
SAMPLER2D(s_meshWorldDepth, 2);
SAMPLER2D(s_meshScene,      3);
SAMPLER2D(s_meshGeom,       4);
SAMPLER2D(s_meshDetail,     5);
SAMPLER2D(s_meshDrawn,      6);
SAMPLER2D(s_meshTile,       9);

#include "cliff_surface.sh"

vec4 Scene_At(vec2 tact_px)
{
	return texture2DLod(s_meshScene, u_meshParams[5].zw + (floor(tact_px) + 0.5) * u_meshParams[6].xy, 0.0);
}

float Mark_At(vec2 tact_px)
{
	vec4 g = floor(texture2DLod(s_meshGeom, (floor(tact_px) + 0.5) * u_meshParams[5].xy, 0.0) * 255.0 + 0.5);
	return (abs(g.a - 31.0) < 0.5 && abs(g.g - 129.0) < 0.5) ? (CLIFF_MATERIAL + 2.0 * (g.r - 128.0)) : g.a;
}

bool Drawn_At(vec2 tact_px)
{
	return Cliff_Is_Mesh_Mark(Mark_At(tact_px));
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
			own = Cliff_Is_Mesh_Mark(mark);
			covered = Cliff_Covered(mark);
		} else if (!own) {
			covered = max(covered, Cliff_Covered(mark));
		}
	}
	if (covered > 0.0) {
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
	vec3 factor = clamp(done / drawn, vec3(0.0, 0.0, 0.0), vec3(1.15, 1.15, 1.15));
	vec3 base = min(drawn_here * factor, vec3(0.99, 0.99, 0.99));
	vec3 broad_more = max((done - drawn * factor) / taps, vec3(0.0, 0.0, 0.0));
	vec3 more = broad_more + max(done_here - max(base, drawn_most * factor) - broad_more, vec3(0.0, 0.0, 0.0));
	vec3 sharp = clamp(lit * factor + more, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	vec3 white = (done_here - base) / (vec3(1.0, 1.0, 1.0) - base);
	return mix(sharp, done_here, max(covered, clamp(min(white.r, min(white.g, white.b)), 0.0, 1.0)));
}

vec4 Sample_Part(vec4 v)
{
	float n = max(u_meshParams[8].w, 1.0);
	return floor((floor(v * 255.0 + 0.5) + u_meshParams[8].z) / n + 0.001) / 255.0;
}

void main()
{
	gl_FragData[1] = vec4(0.0, 0.0, 0.0, 0.0);
	float pass_mode = u_meshParams[1].z;
	vec2 tact_px = v_texcoord1.xy + u_meshParams[6].zw / u_meshParams[0].zw;
	if (Cliff_Clipped(tact_px) || Scene_At(tact_px).a > 0.5 / 255.0) {
		discard;
	}
	float own_key = u_meshParams[1].x - v_texcoord1.y - Cliff_Key_Lift(v_texcoord1.z) - u_meshParams[1].w - v_texcoord2.w;
	float world_z_key = texture2DLod(s_meshWorldDepth, (floor(tact_px) + 0.5) * u_meshParams[5].xy, 0.0).r * 65535.0;
	if (world_z_key + 5.0 < own_key && !Drawn_At(tact_px)) {
		discard;
	}

	if (pass_mode > 4.5) {
		// Mode 5: per-sample cover with height-keyed Rock_Cover feathering matching Mode 2's 0.12 heal boundary.
		float rock_alpha = 1.0;
		if (u_meshParams[28].w > 1.5) {
			vec3 W = Cliff_World_Cells(Cliff_World_Pos(v_texcoord1));
			rock_alpha = Cliff_Rock_Cover(v_texcoord0, W, v_texcoord1.z, u_meshParams[28].w < 2.5);
			if (rock_alpha < 0.12) {
				discard;
			}
		}
		gl_FragData[0] = Sample_Part(vec4(0.0, 0.0, 0.0, rock_alpha));
		return;
	}

	// Mode 4: native zoom colour pass sharing the exact Cliff_Surface_Full shading path.
	vec3 wnorm_n = normalize(v_normal);
	vec3 vnorm_n = normalize(v_texcoord2.xyz);
	vec3 wnorm_i;
	vec3 bumped;
	vec4 alb;
	vec4 msk;
	float h0;
	float rock_alpha;
	vec3 W;
	float far_t;
	float shadow_vis;
	float sun_occ;
	vec3 lit = Cliff_Surface_Full(v_texcoord0, wnorm_n, vnorm_n, v_texcoord1, wnorm_i, bumped, alb, msk, h0, rock_alpha, W, far_t, shadow_vis, sun_occ);

	// Sample broad mip unconditionally before any per-pixel discard for strict FXC s_5_0 gradient safety.
	float blur = u_meshParams[9].w + log2(max(u_meshParams[0].z, 1.0)) + 1.0;
	vec4 broad_alb = texture2DBias(s_meshAlbedo, v_texcoord0, blur);
	vec4 broad_msk = texture2DBias(s_meshMask, v_texcoord0, blur);

	if (u_meshParams[28].w > 1.5 && rock_alpha < 0.12) {
		discard;
	}

	vec2 px = v_texcoord1.xy - u_meshParams[0].xy;
	vec3 fine = Cliff_Lit_Core(wnorm_i, wnorm_i, alb, msk, h0, rock_alpha, W, v_texcoord0, v_texcoord1.z, shadow_vis, sun_occ, far_t, px);
	vec3 broad = Cliff_Lit_Core(wnorm_i, wnorm_i, broad_alb, broad_msk, h0, rock_alpha, W, v_texcoord0, v_texcoord1.z, shadow_vis, sun_occ, far_t, px);
	vec3 wide = clamp(lit + broad - fine, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));

	if (u_meshParams[20].x > 0.0) {
		vec4 picture = texture2DLod(s_meshTile, v_texcoord1.xy * u_meshParams[20].x + u_meshParams[20].yz, 0.0);
		if (picture.a > 0.1) {
			lit = mix(lit, picture.rgb / picture.a, u_meshParams[20].w);
		}
	}
	lit = Later_Light(lit, wide, tact_px);
	gl_FragData[0] = Sample_Part(vec4(lit * rock_alpha, 0.0));
}
