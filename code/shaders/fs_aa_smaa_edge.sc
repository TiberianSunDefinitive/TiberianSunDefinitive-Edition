$input v_color0, v_texcoord0

#include <bgfx_shader.sh>

/*
 * SMAA 1x Pass 1: Color edge detection with local contrast adaptation and UI alpha masking.
 *
 * Output channels:
 *   R (edges.x) = vertical edge on LEFT border of pixel (between L and M)
 *   G (edges.y) = horizontal edge on TOP border of pixel (between T and M)
 *
 * u_aaParams0  x,y = 1/width, 1/height; z = edge threshold (e.g. 0.08); w = unused
 * u_aaParams1  x,y = min UV clamp; z,w = max UV clamp
 */
SAMPLER2D(s_tex, 0);
uniform vec4 u_aaParams0;
uniform vec4 u_aaParams1;

vec4 aaFetch(vec2 uv)
{
	vec2 cuv = clamp(uv, u_aaParams1.xy, u_aaParams1.zw);
	return texture2DLod(s_tex, cuv, 0.0);
}

vec3 aaColor(vec2 uv, vec3 fallbackRgb)
{
	vec4 s = aaFetch(uv);
	return mix(s.rgb, fallbackRgb, step(0.5 / 255.0, s.a));
}

float maxChannelDelta(vec3 a, vec3 b)
{
	vec3 d = abs(a - b);
	return max(max(d.r, d.g), d.b);
}

void main()
{
	vec4 cM = aaFetch(v_texcoord0);
	if (cM.a >= 0.5 / 255.0) {
		gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0);
		return;
	}

	vec2 rcp = u_aaParams0.xy;
	float threshold = max(u_aaParams0.z, 0.01);

	vec3 cL = aaColor(v_texcoord0 + vec2(-rcp.x, 0.0), cM.rgb);
	vec3 cT = aaColor(v_texcoord0 + vec2( 0.0,  -rcp.y), cM.rgb);

	float deltaL = maxChannelDelta(cM.rgb, cL);
	float deltaT = maxChannelDelta(cM.rgb, cT);

	vec2 edges = step(vec2_splat(threshold), vec2(deltaL, deltaT));
	if (edges.x + edges.y < 0.5) {
		gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0);
		return;
	}

	vec3 cR  = aaColor(v_texcoord0 + vec2( rcp.x,  0.0), cM.rgb);
	vec3 cB  = aaColor(v_texcoord0 + vec2( 0.0,    rcp.y), cM.rgb);
	vec3 cLL = aaColor(v_texcoord0 + vec2(-2.0 * rcp.x, 0.0), cM.rgb);
	vec3 cTT = aaColor(v_texcoord0 + vec2( 0.0, -2.0 * rcp.y), cM.rgb);

	float deltaR  = maxChannelDelta(cM.rgb, cR);
	float deltaB  = maxChannelDelta(cM.rgb, cB);
	float deltaLL = maxChannelDelta(cL, cLL);
	float deltaTT = maxChannelDelta(cT, cTT);

	float maxDelta = max(max(deltaL, deltaT), max(deltaR, deltaB));
	float finalDelta = max(maxDelta, max(deltaLL, deltaTT));

	edges *= step(vec2_splat(finalDelta * 0.5), vec2(deltaL, deltaT));
	gl_FragColor = vec4(edges.x, edges.y, 0.0, 1.0);
}
