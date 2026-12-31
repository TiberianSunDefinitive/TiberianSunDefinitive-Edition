$input v_color0, v_texcoord0

#include <bgfx_shader.sh>

/*
 * The line round selected units (gpusprite.h GpuSprite_Set_Select_Outline, bgfxbackend.cpp Submit_Unit_Outline).
 * The mask holds every selected unit as one flat shape: rgb its line colour, a its place in the drawing order (0 none).
 * A pixel takes the line of the nearest shape drawn after its own, so the line lies just outside a unit, never on it,
 * and of two that overlap the one in front keeps its whole line.
 *
 * u_unitOutline[0]  x,y mask size in texels, z width of the line, w width of the dark edge outside it (texels)
 * u_unitOutline[1]  x one screen pixel in texels, y strength of the dark edge, z strength of the line, w 1: keep off the interface
 * u_unitOutline[2]  mask texels a tactical pixel; above 1 what is a single texel thin gets no line (an aerial, which hardly shows and would break into bits)
 * u_unitOutline[3]  xy scale and zw offset from the mask's coordinate to s_uiCover's, the scene whose alpha is the interface's cover
 */
SAMPLER2D(s_tex, 0);
SAMPLER2D(s_uiCover, 1);
uniform vec4 u_unitOutline[4];

float Place_At(vec2 at)
{
	return texture2DLod(s_tex, at / u_unitOutline[0].xy, 0.0).a;
}

void main()
{
	vec2 size = u_unitOutline[0].xy;
	vec2 p = v_texcoord0 * size;
	vec2 base = floor(p);
	float own = texture2DLod(s_tex, (base + 0.5) / size, 0.0).a + 0.5 / 255.0;
	float best = 100.0;
	vec3 colour = vec3(0.0, 0.0, 0.0);
	for (int y = -6; y <= 6; ++y) {
		for (int x = -6; x <= 6; ++x) {
			vec2 at = base + vec2(float(x), float(y)) + 0.5;
			vec4 t = texture2DLod(s_tex, at / size, 0.0);
			if (t.a > own) {
				float d = length(max(abs(at - p) - 0.5, vec2(0.0, 0.0)));
				if (d < best && (u_unitOutline[2].x < 1.5
					|| (max(Place_At(at + vec2(1.0, 0.0)), Place_At(at - vec2(1.0, 0.0))) > own
						&& max(Place_At(at + vec2(0.0, 1.0)), Place_At(at - vec2(0.0, 1.0))) > own))) {
					best = d;
					colour = t.rgb;
				}
			}
		}
	}
	float soft = 0.5 * u_unitOutline[1].x;
	float w = u_unitOutline[0].z;
	float edge = w + u_unitOutline[0].w;
	float cover = u_unitOutline[1].z * (1.0 - smoothstep(w - soft, w + soft, best));
	float dark = u_unitOutline[1].y * (1.0 - smoothstep(edge - soft, edge + soft, best));
	if (u_unitOutline[1].w > 0.5) {
		// A magnified view has the bars in it already: the line goes under them.
		float clear = 1.0 - clamp(texture2DLod(s_uiCover, v_texcoord0 * u_unitOutline[3].xy + u_unitOutline[3].zw, 0.0).a, 0.0, 1.0);
		cover *= clear;
		dark *= clear;
	}
	float a = max(cover, dark);
	if (a < 0.5 / 255.0) {
		discard;
	}
	gl_FragColor = vec4(colour * cover, a);
}
