$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * The map edge mask (gpupost.cpp GpuPost_Submit_Map_Mask, drawn with vs_glow). The map ends on a straight line
 * (mapbounds.h Edge_Box): everything the world view drew past it, whatever pass drew it (ground, shadows, overlays,
 * ion storm arcs, weather, light), is painted black here, after the soft shroud and before the interface layers.
 * The units, infantry and aircraft keep their own pixels: the sprite pass marks the world target's alpha with the
 * coverage of every object lit per object (gpusprite.h GpuSprite_Set_Object_Light), so a unit on the outermost
 * cells is never cut in half. v_texcoord0 is the world target's texture coordinate, sampled point.
 *
 * The soft edge: v_color0.z above 0.5 marks the quad laid over the edge box itself. v_texcoord1 is the whole edge box
 * in the same texture coordinates (left, top, right, bottom) and v_color0.xy the fade widths. The world darkens to
 * black over that width towards the nearest side, along the straight line, so no tile shape shows in it.
 */
SAMPLER2D(s_maskWorld, 0);

void main()
{
	if (texture2D(s_maskWorld, v_texcoord0).a > 0.002) {
		discard;
	}
	float cover = 1.0;
	if (v_color0.z > 0.5) {
		float dx = min(abs(v_texcoord0.x - v_texcoord1.x), abs(v_texcoord1.z - v_texcoord0.x)) / max(v_color0.x, 1.0e-6);
		float dy = min(abs(v_texcoord0.y - v_texcoord1.y), abs(v_texcoord1.w - v_texcoord0.y)) / max(v_color0.y, 1.0e-6);
		cover = 1.0 - smoothstep(0.0, 1.0, min(dx, dy));
		if (cover <= 0.0) {
			discard;
		}
	}
	gl_FragColor = vec4(0.0, 0.0, 0.0, cover);
}
