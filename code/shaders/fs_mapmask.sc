$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * The map edge mask (gpupost.cpp GpuPost_Submit_Map_Mask, drawn with vs_glow). The map ends on a straight line
 * (mapbounds.h Edge_Box): everything the world view drew past it, whatever pass drew it (ground, shadows, overlays,
 * ion storm arcs, weather, light), is painted black here, after the soft shroud and before the interface layers.
 * The units, infantry and aircraft keep their own pixels: the sprite pass marks the world target's alpha with the
 * coverage of every object lit per object (gpusprite.h GpuSprite_Set_Object_Light), so a unit on the outermost
 * cells is never cut in half. v_texcoord0 is the world target's texture coordinate, sampled point.
 */
SAMPLER2D(s_maskWorld, 0);

void main()
{
	if (texture2D(s_maskWorld, v_texcoord0).a > 0.002) {
		discard;
	}
	gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0);
}
