$input a_position, a_texcoord0
$output v_texcoord0

#include <bgfx_shader.sh>

// Fullscreen sky dome pass for FPS perspective view.
void main()
{
	gl_Position = vec4(a_position.xy, 0.9999, 1.0);
	v_texcoord0 = a_texcoord0;
}
