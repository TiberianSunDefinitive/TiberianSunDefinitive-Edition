$input v_color0, v_texcoord0

#include <bgfx_shader.sh>

/*
 * FXAA 3.11 Quality + fused AMD FidelityFX CAS (MIT) for the 3D world pass.
 * Runs strictly before 2D HUD/interface composition, and also honors the world/UI
 * alpha mask (s_tex.a >= 0.5/255.0 => UI/interface pixel, untouched and never bled).
 * When u_aaParams0.w < 0.5, FXAA is bypassed so Sharpen3D > 0 still runs cleanly
 * with AntiAliasMode == Off.
 *
 * u_aaParams0  x,y = 1/width, 1/height; z = CAS sharpen strength (0..1); w = 1 FXAA on, 0 CAS-only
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

float aaLuma(vec3 rgb)
{
	return dot(rgb, vec3(0.299, 0.587, 0.114));
}

float aaLumaSafe(vec2 uv, vec3 fallbackRgb)
{
	return aaLuma(aaColor(uv, fallbackRgb));
}

vec3 applyCas(vec2 uv, vec3 centerRgb, vec2 rcp, float strength)
{
	vec3 a = aaColor(uv + vec2(-rcp.x, -rcp.y), centerRgb);
	vec3 b = aaColor(uv + vec2( 0.0,   -rcp.y), centerRgb);
	vec3 c = aaColor(uv + vec2( rcp.x, -rcp.y), centerRgb);
	vec3 d = aaColor(uv + vec2(-rcp.x,  0.0  ), centerRgb);
	vec3 f = aaColor(uv + vec2( rcp.x,  0.0  ), centerRgb);
	vec3 g = aaColor(uv + vec2(-rcp.x,  rcp.y), centerRgb);
	vec3 h = aaColor(uv + vec2( 0.0,    rcp.y), centerRgb);
	vec3 i = aaColor(uv + vec2( rcp.x,  rcp.y), centerRgb);

	vec3 mn = min(min(min(d, centerRgb), min(f, b)), h);
	vec3 mn2 = min(mn, min(min(a, c), min(g, i)));
	mn += mn2;

	vec3 mx = max(max(max(d, centerRgb), max(f, b)), h);
	vec3 mx2 = max(mx, max(max(a, c), max(g, i)));
	mx += mx2;

	vec3 amp = clamp(min(mn, vec3_splat(2.0) - mx) / max(mx, vec3_splat(1.0e-5)), vec3_splat(0.0), vec3_splat(1.0));
	amp = sqrt(amp);

	float peak = -1.0 / mix(8.0, 5.0, clamp(strength, 0.0, 1.0));
	vec3 w = amp * peak;
	vec3 rcpW = vec3_splat(1.0) / (vec3_splat(1.0) + 4.0 * w);
	return clamp((b * w + d * w + f * w + h * w + centerRgb) * rcpW, vec3_splat(0.0), vec3_splat(1.0));
}

vec3 runFxaa(vec2 uv, vec3 rgbM, vec2 rcp)
{
	vec3 rgbN = aaColor(uv + vec2( 0.0,   -rcp.y), rgbM);
	vec3 rgbS = aaColor(uv + vec2( 0.0,    rcp.y), rgbM);
	vec3 rgbW = aaColor(uv + vec2(-rcp.x,  0.0  ), rgbM);
	vec3 rgbE = aaColor(uv + vec2( rcp.x,  0.0  ), rgbM);

	float lumaM = aaLuma(rgbM);
	float lumaN = aaLuma(rgbN);
	float lumaS = aaLuma(rgbS);
	float lumaW = aaLuma(rgbW);
	float lumaE = aaLuma(rgbE);

	float lumaMin = min(lumaM, min(min(lumaN, lumaS), min(lumaW, lumaE)));
	float lumaMax = max(lumaM, max(max(lumaN, lumaS), max(lumaW, lumaE)));
	float lumaRange = lumaMax - lumaMin;

	if (lumaRange < max(0.0312, lumaMax * 0.125)) {
		return rgbM;
	}

	float lumaNW = aaLumaSafe(uv + vec2(-rcp.x, -rcp.y), rgbM);
	float lumaNE = aaLumaSafe(uv + vec2( rcp.x, -rcp.y), rgbM);
	float lumaSW = aaLumaSafe(uv + vec2(-rcp.x,  rcp.y), rgbM);
	float lumaSE = aaLumaSafe(uv + vec2( rcp.x,  rcp.y), rgbM);

	float lumaNS = lumaN + lumaS;
	float lumaWE = lumaW + lumaE;
	float subpixRcpRange = 1.0 / lumaRange;
	float subpixNSWE = lumaNS + lumaWE;
	float edgeHorz1 = (-2.0 * lumaM) + lumaNS;
	float edgeVert1 = (-2.0 * lumaM) + lumaWE;

	float lumaNESE = lumaNE + lumaSE;
	float lumaNWNE = lumaNW + lumaNE;
	float edgeHorz2 = (-2.0 * lumaE) + lumaNESE;
	float edgeVert2 = (-2.0 * lumaN) + lumaNWNE;

	float lumaNWSW = lumaNW + lumaSW;
	float lumaSWSE = lumaSW + lumaSE;
	float edgeHorz4 = abs(edgeHorz1) * 2.0 + abs(edgeHorz2);
	float edgeVert4 = abs(edgeVert1) * 2.0 + abs(edgeVert2);
	float edgeHorz3 = (-2.0 * lumaW) + lumaNWSW;
	float edgeVert3 = (-2.0 * lumaS) + lumaSWSE;
	float edgeHorz = abs(edgeHorz3) + edgeHorz4;
	float edgeVert = abs(edgeVert3) + edgeVert4;

	float subpixNWSWNESE = lumaNWSW + lumaNESE;
	bool isHorz = (edgeHorz >= edgeVert);

	float luma1 = isHorz ? lumaN : lumaW;
	float luma2 = isHorz ? lumaS : lumaE;
	float grad1 = abs(luma1 - lumaM);
	float grad2 = abs(luma2 - lumaM);
	bool pairN = (grad1 >= grad2);
	float gradScaled = 0.25 * max(grad1, grad2);

	float stepLen = isHorz ? rcp.y : rcp.x;
	float lumaLocalAvg = 0.5 * ((pairN ? luma1 : luma2) + lumaM);
	if (pairN) {
		stepLen = -stepLen;
	}

	// Guard against stepping into an adjacent UI/HUD pixel.
	vec2 perpStep = isHorz ? vec2(0.0, stepLen) : vec2(stepLen, 0.0);
	if (aaFetch(uv + perpStep).a >= 0.5 / 255.0) {
		return rgbM;
	}

	float subpixA = subpixNSWE * 2.0 + subpixNWSWNESE;
	float subpixB = clamp(abs(subpixA * (1.0 / 12.0) - lumaM) * subpixRcpRange, 0.0, 1.0);
	float subpixC = (-2.0 * subpixB + 3.0) * subpixB * subpixB;
	float subpixFactor = subpixC * subpixC * 0.75;

	vec2 posB = uv + perpStep * 0.5;
	vec2 offNP = isHorz ? vec2(rcp.x, 0.0) : vec2(0.0, rcp.y);

	vec2 posN = posB - offNP;
	vec2 posP = posB + offNP;
	float lumaEndN = aaLumaSafe(posN, rgbM) - lumaLocalAvg;
	float lumaEndP = aaLumaSafe(posP, rgbM) - lumaLocalAvg;
	bool doneN = (abs(lumaEndN) >= gradScaled);
	bool doneP = (abs(lumaEndP) >= gradScaled);

	for (int iter = 0; iter < 10; ++iter) {
		if (doneN && doneP) {
			break;
		}
		float mult = (iter < 1) ? 1.0 : ((iter < 2) ? 1.5 : ((iter < 6) ? 2.0 : ((iter < 8) ? 4.0 : 8.0)));
		if (!doneN) {
			posN -= offNP * mult;
			lumaEndN = aaLumaSafe(posN, rgbM) - lumaLocalAvg;
			doneN = (abs(lumaEndN) >= gradScaled);
		}
		if (!doneP) {
			posP += offNP * mult;
			lumaEndP = aaLumaSafe(posP, rgbM) - lumaLocalAvg;
			doneP = (abs(lumaEndP) >= gradScaled);
		}
	}

	float dstN = isHorz ? (uv.x - posN.x) : (uv.y - posN.y);
	float dstP = isHorz ? (posP.x - uv.x) : (posP.y - uv.y);
	bool dirN = (dstN < dstP);
	float dstMin = min(dstN, dstP);
	float spanLen = max(dstN + dstP, 1.0e-5);
	bool goodSpan = ((dirN ? lumaEndN : lumaEndP) < 0.0) != ((lumaM - lumaLocalAvg) < 0.0);
	float pixelOffset = goodSpan ? (0.5 - dstMin / spanLen) : 0.0;
	float finalOffset = max(pixelOffset, subpixFactor);

	vec2 finalUv = uv + perpStep * finalOffset;
	vec4 blended = aaFetch(finalUv);
	if (blended.a >= 0.5 / 255.0) {
		return rgbM;
	}
	return blended.rgb;
}

void main()
{
	vec4 cM = aaFetch(v_texcoord0);
	if (cM.a >= 0.5 / 255.0) {
		gl_FragColor = vec4(cM.rgb, 1.0);
		return;
	}

	vec2 rcp = u_aaParams0.xy;
	vec3 res = (u_aaParams0.w > 0.5) ? runFxaa(v_texcoord0, cM.rgb, rcp) : cM.rgb;

	if (u_aaParams0.z > 0.001) {
		res = applyCas(v_texcoord0, res, rcp, u_aaParams0.z);
	}

	gl_FragColor = vec4(res, 1.0);
}
