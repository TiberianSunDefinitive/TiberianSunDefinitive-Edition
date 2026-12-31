$input v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"
#include "gpumesh_shadow.sh"

/*
 * A model's picture of its own (gpumesh.cpp, GpuMesh_Submit_Tiles), several samples a pixel of the world. Never writes gl_FragDepth, so the
 * hardware sorts the parts in every sample. The varyings are read inside the part (varying_gpumesh_tile.def.sc): at its rim the middle of a
 * pixel may lie beside it. The second target holds how near it is.
 */
SAMPLER2D(s_meshAlbedo, 0);
SAMPLER2D(s_meshMask,   1);
SAMPLER2D(s_meshDetail, 5);	// Only with u_meshParams[11].x.
SAMPLER2D(s_meshNight,  7);	// Only with u_meshParams[23].x.

#include "gpumesh_world.sh"

void main()
{
	if (Mesh_Clipped(v_texcoord1.xy) || Mesh_Sunk(v_texcoord1.z) || Mesh_Buried(v_texcoord1.xy - u_meshParams[0].xy, v_texcoord1.z, v_texcoord0)) {
		discard;
	}
	// No colour is quite black, for the scene pass takes the silhouette from it.
	gl_FragData[0] = vec4(max(World_Colour(v_texcoord0, normalize(v_normal), normalize(v_texcoord2.xyz), v_texcoord1, v_texcoord3), vec3(1.0, 1.0, 1.0) / 255.0), 1.0);
	gl_FragData[1] = vec4(Mesh_Key_Lift(v_texcoord1.z) + v_texcoord2.w, 0.0, 0.0, 0.0);
}
