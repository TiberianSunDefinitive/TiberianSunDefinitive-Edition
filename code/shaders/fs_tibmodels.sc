$input v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3, v_texcoord4, v_texcoord5

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"
#include "gpumesh_shadow.sh"
#include "tibmodels_look.sh"
#include "veins3d.sh"

// A Tiberium field in the 1x world: its shadow on the ground, its colour with its depth, its mark in the G-buffer. As fs_gpumesh.sc for a tree.
SAMPLER2D(s_meshAlbedo, 0);
SAMPLER2D(s_meshMask,   1);
SAMPLER2D(s_meshDetail, 5);	// Only with u_meshParams[11].x.
SAMPLER2D(s_meshDrawn,  6);	// The battlefield as its objects were drawn. Only in the material pass with u_meshParams[10].x.

void main()
{
	gl_FragData[1] = vec4(0.0, 0.0, 0.0, 0.0);
	vec2 tact_px = v_texcoord1.xy;
	float pass_mode = u_meshParams[1].z;
	float up = v_texcoord2.w;
	bool shadow = pass_mode > 5.5;
	if (Mesh_Clipped(tact_px) || Mesh_Lod_Dither_Clip(gl_FragCoord.xy, u_meshParams[16].w) || up < (shadow ? 0.0 : -0.3)) {
		discard;
	}
	float z_adjust = floor(v_texcoord0.z + 0.5);
	float own_key = u_meshParams[1].x + z_adjust - floor(tact_px.y);
	if (shadow) {
		// The ground's own key on a slope, as mode 6 of fs_gpumesh.sc has it.
		own_key -= max(0.86602540 * v_texcoord1.z, 1.15470054 * v_texcoord1.z);
		// In quarters: two tufts' shadows on the same slope have to tie, or the second darkens it again.
		own_key = floor(own_key * 4.0 + 0.5) * 0.25;
		gl_FragDepth = clamp((own_key + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = vec4(0.0, 0.0, 0.0, u_meshParams[10].x);
	} else {
		own_key -= 1.15470054 * v_texcoord1.z;
		// A strand of a vein lies over the ground by its share of the pixel. Its soft edge stands back behind a whole strand.
		float cover = 1.0;
		if (u_meshParams[14].w > 0.5) {
			cover = Vein_Cover(v_texcoord4);
			cover *= 1.5 - 0.5 * cover;	// A little stronger than its share, or the finest would be lost.
			if (cover < (pass_mode > 1.5 ? 0.5 : 0.02)) {
				discard;
			}
			own_key -= 0.5 * (1.0 - cover);
		}
		gl_FragDepth = clamp((own_key + 0.25) / 65535.0, 0.0, 1.0);

		vec2 uv = v_texcoord0.xy;
		vec4 alb = texture2DBias(s_meshAlbedo, uv, u_meshParams[9].w);
		vec4 msk = texture2DBias(s_meshMask, uv, u_meshParams[9].w);
		vec3 vpos = vec3(tact_px.x, -tact_px.y, v_texcoord1.w);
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
		float shadow_vis = Mesh_Shadow_Vis(tact_px, v_texcoord1.z + Field_Elevation(z_adjust), wnorm);
		vec3 colour = Field_Colour(bumped, alb, msk, metal, weight, up, shadow_vis, v_texcoord0.w, v_texcoord3, v_texcoord5);
		if (pass_mode > 1.5) {
			// The mark the painted crystals leave: by night the lamps and the haze spare what shines by itself, unless something lies over it.
			float over = 0.0;
			if (u_meshParams[10].x > 0.5) {
				vec3 off = abs(texture2DLod(s_meshDrawn, tact_px * u_meshParams[5].xy, 0.0).rgb - colour);
				over = floor(15.0 * step(0.98, cover) * smoothstep(0.012, 0.10, max(off.r, max(off.g, off.b))) + 0.5);
			}
			float spared = max(1.0 - u_meshParams[14].w, 0.0) * u_meshParams[2].w * Crystal_Share(msk.g) * (1.0 - over / 15.0);
			gl_FragData[0] = vec4((128.0 + over) / 255.0, FIELD_SIGN / 255.0, spared, FIELD_MARK / 255.0);
		} else {
			gl_FragData[0] = (u_meshParams[14].w > 0.5) ? vec4(colour * cover, cover) : vec4(colour, 0.0);
			gl_FragData[1] = vec4(0.0, 0.0, 0.0, 1.0);
		}
	}
}
