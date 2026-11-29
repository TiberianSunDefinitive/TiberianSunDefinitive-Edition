$input a_position, a_texcoord0, a_texcoord1, a_color0
$output v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * GPU world view effects (gpupost.cpp, GpuPost_Fx_*): the vs_glow vertex plus a depth.
 * a_texcoord1.w is the clip-space depth the effect is tested at (already mapped to the
 * renderer's depth range by gpupost.cpp); draws without a depth test ignore it.
 */
void main()
{
	gl_Position = mul(u_viewProj, vec4(a_position.xy, 0.0, 1.0));
	gl_Position.z = a_texcoord1.w * gl_Position.w;
	v_texcoord0 = a_texcoord0;
	v_texcoord1 = a_texcoord1;
	v_color0    = a_color0;
}
