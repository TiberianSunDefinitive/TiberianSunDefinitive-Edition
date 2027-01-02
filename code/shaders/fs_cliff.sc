$input v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>

// Dedicated lightweight cliff shader for 1x/world passes: Mode 0 (colour), Mode 1 (depth), Mode 2 (G-buffer), Mode 11 (water mirror).
SAMPLER2D(s_meshAlbedo, 0);
SAMPLER2D(s_meshMask,   1);
SAMPLER2D(s_meshDetail, 5);
SAMPLER2D(s_meshDrawn,  6);	// Mode 2 reads the 1x battlefield colour for smoke/effect overlay detection.
SAMPLER2D(s_meshNight,  7);	// With u_meshParams[20].x > 0 in Modes 0 and 2: the pre-rendered cliff tile from fs_cliff_tile.sc.

#include "cliff_surface.sh"

vec4 Own_Picture(vec2 tact_px)
{
	return texture2DLod(s_meshNight, tact_px * u_meshParams[20].x + u_meshParams[20].yz, 0.0);
}

vec3 Smooth_Colour(vec4 picture, vec2 tact_px, vec3 fallback)
{
	vec4 c = picture;
	if (c.a < 0.1) {
		vec2 at = tact_px * u_meshParams[20].x + u_meshParams[20].yz;
		c = vec4(0.0, 0.0, 0.0, 0.0);
		for (int k = 0; k < 9; ++k) {
			float oy = floor(float(k) / 3.0 + 0.001);
			c += texture2DLod(s_meshNight, at + vec2(float(k) - oy * 3.0 - 1.0, oy - 1.0) * u_meshParams[20].w, 0.0);
		}
	}
	return (c.a < 0.1) ? fallback : (c.rgb / max(c.a, 0.1));
}

float Water_Depth(float key)
{
	return clamp((floor(key * 4.0) + (u_meshParams[2].w + 0.5) / 16.0) / 262140.0, 0.0, 1.0);
}

void main()
{
	gl_FragData[1] = vec4(0.0, 0.0, 0.0, 0.0);
	vec2 tact_px = v_texcoord1.xy;
	bool in_water = abs(u_meshParams[1].z - 11.0) < 0.5;
	if (in_water ? (v_texcoord1.z < 0.0) : Cliff_Clipped(tact_px)) {
		discard;
	}
	float pass_mode = in_water ? 0.0 : u_meshParams[1].z;

	float own_key = u_meshParams[1].x - (in_water ? tact_px.y - 0.5 : floor(tact_px.y)) - Cliff_Key_Lift(v_texcoord1.z) - u_meshParams[1].w - v_texcoord2.w;
	float colour_key = (u_meshParams[8].z > 0.5) ? own_key : min(u_meshParams[1].y, own_key);

	if (pass_mode > 0.5 && pass_mode < 1.5) {
		// Mode 1: World depth-only prepass. Keeps full depth under feathered soil skirts.
		gl_FragDepth = clamp((own_key + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = vec4(0.0, 0.0, 0.0, u_meshParams[2].w);
		return;
	}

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

	if (pass_mode > 1.5) {
		// Mode 2: Material G-buffer pass (VIEW_MATERIAL, MAT_STRUCTURE).
		// Mask feathered transparent skirt edges so hilltop/toe terrain keeps its ground normal
		// and zoom Mode 4/5 healing matches seamlessly at rock_alpha == 0.12.
		if (u_meshParams[28].w > 1.5 && rock_alpha < 0.12) {
			discard;
		}
		float over = 0.0;
		if (u_meshParams[10].x > 0.5) {
			vec3 own = (u_meshParams[20].x > 0.0) ? Smooth_Colour(Own_Picture(tact_px), tact_px, lit) : lit;
			vec3 off = abs(texture2DLod(s_meshDrawn, tact_px * u_meshParams[5].xy, 0.0).rgb - own);
			float cover_w = smoothstep(0.60, 0.92, rock_alpha);
			over = floor(15.0 * smoothstep(0.012, 0.10, max(off.r, max(off.g, off.b))) * cover_w + 0.5);
		}
		gl_FragDepth = clamp((colour_key + 0.25) / 65535.0, 0.0, 1.0);
		vec3 gb_n = bumped;
		float gb_ao_min = 0.0;
		bool is_rim = u_meshParams[28].w > 3.5;
		if (u_meshParams[28].w > 1.5) {
			bool is_snow_geo = (u_cliffGeo[0].x > 3.5 && u_cliffGeo[0].x < 4.5);
			float edge_f = 1.0 - smoothstep(0.12, 0.92, rock_alpha);
			float rim_b = 1.0 - smoothstep(0.05, is_rim ? 0.34 : 0.22, v_texcoord0.y);
			float brow_f = edge_f * step(v_texcoord0.y, 0.5);
			float rim_s = 0.0;
			if (is_rim) {
				float h_rock = (h0 < 0.992) ? h0 : 0.5;
				float lobe_n = Cliff_Noise(W.xy * 0.68 + vec2(17.3, 5.9));
				float low_h = smoothstep(0.50, 0.18, h_rock);
				float top_w = smoothstep(0.18, 0.72, wnorm_i.z);
				rim_s = rim_b * top_w * clamp(low_h * 0.85 + smoothstep(0.62, 0.22, lobe_n) * 0.65, 0.0, 1.0);
			}
			float apron_b = 0.0;
			if (u_meshParams[28].w < 2.5) {
				apron_b = max(smoothstep(is_snow_geo ? 0.80 : 0.90, is_snow_geo ? 0.96 : 0.99, v_texcoord0.y), edge_f * step(0.5, v_texcoord0.y));
			}
			float apron_nw = is_snow_geo ? 0.85 : 0.55;
			float apron_ao = is_snow_geo ? 0.94 : 0.80;
			float flat_w = max(max(max(0.42 * rim_b, 0.90 * rim_s), 0.88 * brow_f), apron_nw * apron_b);
			vec3 gb_rel = mix(gb_n, vec3(0.0, 0.0, 1.0), flat_w);
			gb_n = (dot(gb_rel, gb_rel) > 1.0e-4) ? normalize(gb_rel) : vec3(0.0, 0.0, 1.0);
			gb_ao_min = max(max(max(0.84 * rim_b, 0.95 * rim_s), 0.95 * brow_f), apron_ao * apron_b);
		}
		vec3 vn = Cliff_World_To_View_Normal(gb_n);
		vn.z = max(vn.z, 0.02);
		vn = normalize(vn);
		float nx = clamp(floor(vn.x * 127.0 + 128.0 + 0.5), 0.0, 255.0);
		float ny = clamp(floor(vn.y * 127.0 + 128.0 + 0.5), 0.0, 255.0);
		float gb_contact = is_rim ? 1.0 : Cliff_Contact_AO(gb_n, v_texcoord1.z);
		float ao_v = clamp(max(msk.a * gb_contact, gb_ao_min), 0.0, 1.0);
		float rough = clamp(msk.b, 0.08, 0.95);
		if (u_meshParams[28].w > 1.5 && u_meshParams[24].x <= 0.005) {
			float em_m = 1.0 - smoothstep(0.12, 0.45, msk.g);
			rough = max(rough, u_cliffGeo[1].x * em_m);
		}
		float spec_v = clamp((1.0 - rough) * 0.60, 0.0, 1.0);
		if (u_meshParams[24].x > 0.005) {
			float up_wet = smoothstep(0.35, 0.85, gb_n.z) * mix(0.25, 1.0, smoothstep(0.35, 0.95, msk.a));
			spec_v = max(spec_v, 0.45 * u_meshParams[24].x * up_wet);
		}
		float ao_q = clamp(floor(ao_v * 15.0 + 0.5), 0.0, 15.0);
		float spec_q = clamp(floor(spec_v * 15.0 + 0.5), 0.0, 15.0);
		float gb_b = ao_q * 16.0 + spec_q;
		float mark = CLIFF_MATERIAL + ((u_meshParams[19].w > 0.5) ? 2.0 * min(over, 14.0) + 1.0 : 2.0 * over);
		gl_FragData[0] = vec4(nx / 255.0, ny / 255.0, gb_b / 255.0, mark / 255.0);
		return;
	}

	// Mode 0 (world colour) or Mode 11 (coastal water reflection).
	if (in_water) {
		if (u_meshParams[28].w > 1.5 && rock_alpha < 0.15) {
			discard;
		}
		// Keep macro-shaded rock colour in water reflections (never concrete grey on overhangs).
		vec3 mirror_col = lit * mix(1.0, 0.78, smoothstep(-0.25, -0.75, wnorm_i.z));
		gl_FragDepth = Water_Depth(own_key);
		gl_FragData[0] = vec4(mirror_col, CLIFF_MIRROR_ALPHA);
		return;
	}

	gl_FragDepth = clamp((colour_key + 0.25) / 65535.0, 0.0, 1.0);
	vec3 colour = (u_meshParams[20].x > 0.0) ? Smooth_Colour(Own_Picture(tact_px), tact_px, lit) : lit;
	float alpha = (u_meshParams[28].w > 1.5) ? rock_alpha : u_meshParams[2].w;
	gl_FragData[0] = vec4(colour, alpha);
	gl_FragData[1] = vec4(0.0, 0.0, 0.0, 1.0);
}
