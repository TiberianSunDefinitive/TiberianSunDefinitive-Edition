$input v_color0, v_texcoord0

#include <bgfx_shader.sh>

/*
 * Empties the full-detail mask (zoomdetail.cpp), the second colour target of the sprite view, before the sprites are
 * drawn. The blend state leaves the first target, the world's colour, as it is.
 */
void main()
{
	gl_FragData[0] = vec4(0.0, 0.0, 0.0, 0.0);
	gl_FragData[1] = vec4(0.0, 0.0, 0.0, 0.0);
}
