$input v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>

// Dedicated cliff tile SSAA pass (GpuMesh_Submit_Tiles). Never writes gl_FragDepth.
// Shares Cliff_Surface_Full (cliff_surface.sh, terrain-matched earth wrap & sculptural lighting) with fs_cliff.sc and fs_cliff_zoom.sc.
SAMPLER2D(s_meshAlbedo, 0);
SAMPLER2D(s_meshMask,   1);
SAMPLER2D(s_meshDetail, 5);

#include "cliff_surface.sh"

void main()
{
	if (Cliff_Clipped(v_texcoord1.xy)) {
		discard;
	}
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
	vec3 colour = Cliff_Surface_Full(v_texcoord0, normalize(v_normal), normalize(v_texcoord2.xyz), v_texcoord1,
		wnorm_i, bumped, alb, msk, h0, rock_alpha, W, far_t, shadow_vis, sun_occ);
	// No colour is quite black, matching fs_gpumesh_tile.sc silhouette contract.
	gl_FragData[0] = vec4(max(colour, vec3(1.0, 1.0, 1.0) / 255.0), 1.0);
	gl_FragData[1] = vec4(Cliff_Key_Lift(v_texcoord1.z) + v_texcoord2.w, 0.0, 0.0, 0.0);
}
