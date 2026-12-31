$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

SAMPLER2D(s_slTex, 0);

// Physical size, target orientation, brightness. Positions are normalised to the frame.
uniform vec4 u_slInfo;
uniform vec4 u_sgBounds[2];

void main()
{
	vec4 panel = u_sgBounds[0];
	vec4 source = u_sgBounds[1];
	float pitch = v_texcoord1.y;
	float lift = abs(pitch);
	vec2 q = (v_texcoord0 - panel.xy) / panel.zw - 0.5;
	// A slight turn of the existing rectangular surface, always inside its layout slot.
	vec2 axis = mix(q, q.yx, v_color0.r);
	q /= 1.0 - 0.032 * (lift + pitch * axis.x * 2.0);
	vec2 inset = (0.5 - abs(q)) * panel.zw * u_slInfo.xy;
	float edge = min(inset.x, inset.y);
	float coverage = clamp(edge + 0.5, 0.0, 1.0);

	// Keep adjacent controls out of the bilinear footprint. Only the last two pixels refract.
	vec2 pixel = 1.0 / u_slInfo.xy;
	vec2 lip = 1.0 - smoothstep(vec2_splat(0.0), vec2_splat(2.0), inset);
	vec2 uv = source.xy + source.zw * (q + 0.5) - sign(q) * lip * pixel * lift;
	vec2 pad = min(0.5 * pixel, 0.5 * source.zw);
	uv = clamp(uv, source.xy + pad, source.xy + source.zw - pad);
	if (u_slInfo.z < 0.0) uv.y = 1.0 - uv.y;
	vec4 image = texture2DLod(s_slTex, uv, 0.0);
	float alpha = mix(1.0, image.a, v_texcoord1.x);
	vec3 colour = image.rgb * u_slInfo.w;

	// Broad, low-contrast light on the surface as it turns. No new frame or colour wash.
	float incidence = axis.x + 0.32 * axis.y - 0.62 * pitch;
	float reflection = 0.047 * exp2(-19.0 * incidence * incidence);
	colour += (vec3_splat(alpha) - colour) * (reflection + 0.065 * max(lip.x, lip.y)) * lift;
	gl_FragColor = vec4(colour, alpha) * (coverage * v_color0.a);
}
