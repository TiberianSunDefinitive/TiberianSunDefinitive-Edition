$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord3, a_color0
$output v_color0, v_texcoord0, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>

// A muzzle flame's quad (gpumuzzle.cpp): xy already in the view's pixels, z the depth the camera zoom's meshes are sorted by.
void main()
{
	vec4 at = mul(u_modelViewProj, vec4(a_position.xy, 0.0, 1.0));
	gl_Position = vec4(at.xy, a_position.z * at.w, at.w);
	v_color0 = a_color0;
	v_texcoord0 = a_texcoord0;
	v_texcoord1 = a_texcoord1;
	v_texcoord2 = a_texcoord2;
	v_texcoord3 = a_texcoord3;
}
