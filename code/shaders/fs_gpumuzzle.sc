$input v_color0, v_texcoord0, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>
#include "viewgrid.sh"
#include "gpumuzzle_flame.sh"

/*
 * A muzzle flame (gpumuzzle.cpp), screen blended.
 *  v_texcoord0  place along and across the barrel, the tongue's length as seen, the ball's radius (1x pixels)
 *  v_texcoord1  tactical pixel xy, the flame's depth key there, seed
 *  v_texcoord2  age, facing, 1x pixels per pixel of the target, brightness
 *  v_texcoord3  clip rectangle (tactical pixels)
 * u_muzzleParams
 *  [0]  1 / tactical size, 1 when s_muzzleDepth is bound, 1 in the camera zoom
 *  [1]  camera zoom: tactical view's top left / scene size, 1 / scene size
 *  [2]  camera zoom: 1 when s_muzzleGeom holds the meshes' marks
 */
uniform vec4 u_muzzleParams[3];
SAMPLER2D(s_muzzleDepth, 0);
SAMPLER2D(s_muzzleScene, 1);
SAMPLER2D(s_muzzleGeom,  2);

// gpumesh_common.sh.
bool Is_Mesh_Mark(float mark)
{
	return mark > 160.5 && mark < 191.5;
}

void main()
{
	vec2 tact = v_texcoord1.xy;
	vec4 clip = v_texcoord3;
	if (tact.x < clip.x || tact.y < clip.y || tact.x >= clip.z || tact.y >= clip.w) {
		discard;
	}
	float grid = Grid_Density();
	vec2 cell = (floor(tact * grid) + 0.5) / grid * u_muzzleParams[0].xy;
	float seen = 1.0;
	bool own = false;
	if (u_muzzleParams[0].w > 0.5) {
		// The interface over the world marked itself in the scene's alpha.
		if (texture2DLod(s_muzzleScene, u_muzzleParams[1].xy + (floor(tact) + 0.5) * u_muzzleParams[1].zw, 0.0).a > 0.5 / 255.0) {
			discard;
		}
		// Where a mesh stands, the view's own depth has sorted it, finer than the 1x keys.
		own = u_muzzleParams[2].x > 0.5 && Is_Mesh_Mark(floor(texture2DLod(s_muzzleGeom, cell, 0.0).a * 255.0 + 0.5));
	}
	if (u_muzzleParams[0].z > 0.5 && !own) {
		// Hidden by what stands nearer; a ball of fire has depth, so it goes over about two rows and not at a line.
		float key = texture2DLod(s_muzzleDepth, cell, 0.0).r * 65535.0;
		seen = clamp((key - v_texcoord1.z) * 0.5 + 1.0, 0.0, 1.0);
		if (seen <= 0.0) {
			discard;
		}
	}
	vec2 flame = Muzzle_Flame(v_texcoord0.xy, v_texcoord0.z, v_texcoord0.w, v_texcoord2.y, v_texcoord2.x, v_texcoord1.w, v_texcoord2.z / grid);
	vec3 light = clamp(Muzzle_Light(flame, v_color0.rgb) * v_texcoord2.w * seen, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	gl_FragColor = vec4(light, 0.0);
}
