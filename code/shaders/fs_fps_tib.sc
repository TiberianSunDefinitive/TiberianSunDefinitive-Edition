$input v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3, v_texcoord4, v_texcoord5

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"
#include "tibmodels_look.sh"
#include "veins3d.sh"

// Perspective FPS Tiberium crystal & 3D vein fragment shader (hardware Z + distance fog).
SAMPLER2D(s_meshAlbedo, 0);
SAMPLER2D(s_meshMask,   1);
SAMPLER2D(s_meshDetail, 5);

uniform vec4 u_fpsMesh[4];	// [0] EyeWorld.xyz, 0; [1] FogColor.xyz, FogDensity; [2] FogStart, FogEnd, Night, 0; [3] TacPixelX, TacPixelY, 0, 0

void main()
{
	float up = v_texcoord2.w;
	if (up < -0.3) {
		discard;
	}
	bool vein = u_meshParams[14].w > 0.5;
	float cover = 1.0;
	if (vein) {
		cover = Vein_Cover(v_texcoord4);
		cover *= 1.5 - 0.5 * cover;
		if (cover < 0.08) {
			discard;
		}
	}

	vec2 uv = v_texcoord0.xy;
	vec4 alb = texture2DBias(s_meshAlbedo, uv, u_meshParams[9].w);
	vec4 msk = texture2DBias(s_meshMask, uv, u_meshParams[9].w);
	float metal = 0.0;
	float weight = -1.0;
	if (u_meshParams[11].x > 0.5) {
		vec4 detail = texture2DBias(s_meshDetail, uv, u_meshParams[9].w);
		metal = detail.b;
		weight = 0.5;
	}
	vec3 wnorm = normalize(v_normal);
	vec3 colour = Field_Colour(wnorm, alb, msk, metal, weight, up, 1.0, v_texcoord0.w, v_texcoord3, v_texcoord5);

	float dist = length(u_fpsMesh[0].xyz - v_texcoord1.xyz);
	float fog_d = max(dist - u_fpsMesh[2].x, 0.0);
	float fog_f = 1.0 - exp(-fog_d * u_fpsMesh[1].w);
	float far_fade = smoothstep(u_fpsMesh[2].y * 0.78, u_fpsMesh[2].y, dist);
	fog_f = clamp(max(fog_f, far_fade), 0.0, 1.0);
	colour = mix(colour, u_fpsMesh[1].xyz, fog_f);

	gl_FragColor = vein ? vec4(colour * cover, cover) : vec4(clamp(colour, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), 1.0);
}
