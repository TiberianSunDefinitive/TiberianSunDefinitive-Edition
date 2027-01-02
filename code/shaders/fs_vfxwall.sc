$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "vfxdemo.sh"

#ifndef VFX_RAIN_PASS

// Two scales of the baked field per step, with one short directional probe.
float bank(vec3 u){
	return densityNoise(u)+.36*densityNoise(u.zxy*3.83);
}
// Suspended rolls and torn rain curtains, separate from ground-driven dust.
// The four colours come from the engine's blended storm palette.
vec4 ionShelf(vec2 p){
	float level=smoothstep(0.,.78,u_vfxStrike.w);
	float energy=flashScale>.5?level:0.;
	vec2 advect=vec2(p.x-wall,p.y);
	float broad=n(vec3(advect*.0038,t*.15));
	float scallop=fb(vec3(advect.x*.003,advect.y*.011,t*.27));
	float gap=advect.x+.34*(p.y-315.)+64.*sin(p.y*.007+t*.68)+118.*broad+51.*scallop;
	float bankMask=smoothstep(-1190.,-470.,gap)*(1.-smoothstep(15.,290.,gap));
	vec2 offset=p-u_vfxStrike.xy;
	float age=u_vfxStrike.z;
	float strike=energy*max(exp(-age*4.3),u_vfxSky[1].w*.45);
	float halo=bell(length((offset+vec2(0.,133.))*vec2(.71,1.))/283.);
	// High, dark anvil stretches behind the forward lip. Leave holes over the fight.
	vec2 wind=advect+vec2(96.,-68.)*t;
	float cover=smoothstep(-1750.,-510.,gap)*(1.-smoothstep(170.,510.,gap));
	float rain=fb(vec3((wind.x-wind.y*.41)*.054,wind.y*.004,t*1.25));
	float trail=cover*sat(.22+.18*broad+.12*rain);
	vec3 col=skyCloud*.31*trail;
	float alpha=trail;
	if(bankMask>0.){
		float tau=1.;
		vec3 volume=vec3_splat(0.);
		float hollows=0.;
		float jitter=Grain(floor(p))*.6;
		for(int i=0;i<12;i++){
			float z=(float(i)+jitter)/12.;
			float height=1.-z;
			vec3 u=vec3(advect.x*.009+height*.43,(p.y+height*236.)*.011,t*.34+height*2.36);
			u.xy+=vec2(.42*broad,.39*scallop);
			u.x+=.53*sin(height*5.+t*1.48)+t*.31;
			u.y-=t*.49;
			float surface=bank(u);
			float roll=sin(z*5.2+scallop*.87);
			float density=.33+surface+.19*roll-.0023*(gap+height*194.)-.19*abs(gap+150.)/300.;
			if(density<=0.)continue;
			float edge=bank(u+vec3(-.12,-.04,.10));
			float light=sat(.38+.86*(surface-edge)+.25*height-.24*density);
			float thin=sat(.77-density+.3*surface);
			vec3 shade=skyCloud*(.095+light*light*1.24);
			float charge=thin*(.17+.53*sat(1.+gap/450.))+.08;
			shade+=skyGlow*charge*(.11+.53*halo*strike);
			float a=1.-exp(-density*.99);
			hollows+=tau*a*thin;
			volume+=tau*a*shade;
			tau*=1.-a;
			if(tau<.04)break;
		}
		float edgeMask=bankMask*(.75+.14*sat(scallop));
		col=col*(1.-edgeMask*(1.-tau))+volume*edgeMask;
		alpha+=(1.-alpha)*(1.-tau)*edgeMask;
		// A discharge propagates along fissures inside the shelf. The game draws the ground bolt.
		vec3 veinUVW=vec3(advect*.008+vec2(t*.28,-t*.15),t*.25);
		float twist=fb(veinUVW);
		float split=fb(veinUVW.yzx*1.78+vec3(1.5,0.,twist));
		float vein=abs(twist+.17*split);
		float pulse=sat(.48+.31*sin(t*3.1+advect.y*.016)+.25*scallop);
		float lead=bell((gap-20.)/146.);
		float flare=bell((length(offset*vec2(.81,1.))-age*760.)/104.)*exp(-age*2.8);
		float drive=energy*(.43*pulse*lead+.91*flare)+strike*halo*1.54;
		float stem=bell(vein/.023)+.32*bell(vein/.095);
		float branch=bell(split/.035)*bell(vein/.28);
		float emission=(stem+.49*branch)*(.12+drive)*(.22+1.7*hollows);
		col+=edgeMask*skyBolt*(emission*.83+drive*.24+lead*.14)*sat(u_vfxSky[0].w*15.);
	}
	col+=skyGlow*halo*strike*(.13+.51*alpha);
	// Keep the game bolt readable through the brightest part of the cloud.
	float window=exp(-age*3.)*bell((offset.x+.11*offset.y)/69.)*(1.-smoothstep(-30.,55.,offset.y));
	return vec4(col,alpha)*level*(1.-.69*window);
}

void main(){
	vec2 p=v_texcoord0;
	if(biome==4.){
		gl_FragColor=coveredUnit(ionShelf(p),p);
		return;
	}
	float gap=Wall_Gap(p);
	if(gap>345. || gap< -1230.)discard;
	float jitter=Grain(floor(p));
	vec3 rgb=vec3_splat(0.);
	float tau=1.;
	float deck=smoothstep(-715.,-275.,gap);
	if(gap<225. && deck>0.){
		vec2 warp=vec2(n(vec3((p-vec2(wall,0.))*.009,t*.26)),n(vec3(p*.015,t*.37)))*.21;
		for(int i=0;i<15;i++){
			float z=244.-(float(i)+.25+.5*jitter)*16.2;
			if(tau<.025)break;
			float h=z;
			vec3 u=vec3((p.x-wall)*.013,(p.y+z*1.25)*.014-t*.12,h*.015-t*.32);
			u.xy+=warp;
			u.x+=.31*sin(h*.029+t*.6);
			float brow=44.+85.*bell((h-76.)/61.)-gap-.675*z;
			float dist=min(brow,147.-h);
			if(dist< -88.)continue;
			float den=dist+bank(u)*88.;
			if(den<0.)continue;
			float sun=bank(u+vec3(-.109,-.053,.12));
			float l=sat(.41+.28*h/165.+(den-dist)*.0075-.65*sun-.004*den);
			vec3 col=ramp(l)*(.68+.32*smoothstep(0.,65.,h));
			float a=1.-exp(-den*.047);
			rgb+=tau*a*col;
			tau*=1.-a;
		}
	}
	float body=(1.-smoothstep(-300.,-35.,gap))*smoothstep(-1200.,-770.,gap);
	vec3 veil=mix(mid,high,.28+.22*fb(vec3((p-vec2(t*83.,t*16.))*.006,t*.12)));
	float mist=body*.82;
	rgb=mix(veil*mist,rgb,deck);
	float alpha=mix(mist,1.-tau,deck);
	if(biome>=2 && biome<4 && gap<180.){
		vec2 drift=p-vec2(103.,biome==2?54.:19.)*t;
		float flake=smoothstep(.52,.78,n(vec3(drift*.47,2.)));
		float w=flake*(1.-smoothstep(0.,180.,gap))*smoothstep(-1200.,-720.,gap);
		rgb=mix(rgb,biome==2?vec3_splat(1.000):vec3(.21,.20,.18),w*.66);
		alpha+=(1.-alpha)*w*.66;
	}
	float skirt=(1.-smoothstep(24.,325.,gap))*smoothstep(-145.,-12.,gap);
	vec2 st=p-vec2(t*273.,t*43.);
	float stream=skirt*sat(.09+fb(vec3(st.x*.007,(st.y-.16*st.x)*.08,t*.4))*.25);
	rgb+=high*stream*(1.-alpha);
	alpha+=stream*(1.-alpha);
	for(int i=0;i<8;i++){
		if(i>=count)break;
		vec4 h=hits[i];float dis=length(p-h.xy+vec2(0,46));
		rgb+=vec3(1.,.54,.17)*alpha*bell(dis/(117.*h.w))*(flash(h.z)*.79+.19*exp(-h.z*2.));
	}
	gl_FragColor=coveredUnit(vec4(rgb,alpha),p);
}
#elif VFX_RAIN_PASS == 1
void main()
{
	float precip = sat(u_rainParams.x);
	if (precip <= 0.005) discard;

	vec2 uv = clamp(v_texcoord0 * u_rainView.zw, vec2_splat(0.0), vec2_splat(1.0));
	vec2 depthUv = vec2(uv.x, (u_rainGrid.y > 0.5) ? (1.0 - uv.y) : uv.y);

	float rawZ = texture2DLod(s_vfxDepth, depthUv, 0.0).r;
	float key = floor(rawZ * 65535.0 + 0.125);
	float surfaceRow = v_texcoord0.y;
	float groundRow = (key < 65534.0) ? (32768.0 + u_rainCam.w - key) : surfaceRow;
	float zPix = max(u_rainCam.z, 0.001);
	float surfaceZ = (key < 65534.0) ? max(0.0, (groundRow - surfaceRow) / zPix) : 0.0;
	float aIso = (groundRow + u_rainCam.y) * (256.0 / 12.0);
	float bIso = (v_texcoord0.x + u_rainCam.x) * (256.0 / 24.0);
	vec2 worldLep = vec2((aIso + bIso) * 0.5, (aIso - bIso) * 0.5);

	vec3 gust = Rain_GustField(worldLep);
	float spdMul = gust.x;
	float veerRad = gust.y;
	float curtainK = gust.z;

	float cs = cos(veerRad);
	float sn = sin(veerRad);
	float ve = u_rainWind.x * cs - u_rainWind.y * sn;
	float vn = u_rainWind.x * sn + u_rainWind.y * cs;
	float wLen = max(length(vec2(ve, vn)), 0.0001);
	vec2 windDir = vec2(ve, -vn) / wLen;

	float windSpd = max(u_rainParams.y, 0.0);
	float stormK = sat(u_rainParams.z);
	float timeS = u_rainParams.w;

	vec2 windScr = vec2((windDir.x - windDir.y) * 24.0, (windDir.x + windDir.y) * 12.0);
	float windNorm = sat(windSpd);
	float slantScale = (18.0 + 32.0 * stormK) * (0.45 + 1.15 * windNorm) * spdMul;
	float sdx = windScr.x * slantScale * 0.04;
	float sdy = max(12.0, 34.0 + windScr.y * slantScale * 0.015);
	float sLen = max(length(vec2(sdx, sdy)), 0.001);
	vec2 rainDir = vec2(sdx, sdy) / sLen;
	vec2 rainPerp = vec2(-rainDir.y, rainDir.x);

	// Three parallax depth-layered wind-slanted rain curtains anchored to world coordinates.
	// Spatially constant advection rate plus bounded gust warp avoids time*spdMul phase ripping.
	float gustWarp = u_rainWind.z * 0.00018 + 0.16 * (spdMul - 1.0);
	vec2 p0 = v_texcoord0 + u_rainCam.xy * 0.72;
	vec2 p1 = v_texcoord0 + u_rainCam.xy;
	vec2 p2 = v_texcoord0 + u_rainCam.xy * 1.32;

	vec2 texA = texture3DLod(s_vfxField, vec3(
		dot(p0, rainPerp) * 0.0024,
		dot(p0, rainDir) * 0.00038 - timeS * (0.28 + 0.14 * stormK) - gustWarp,
		timeS * 0.045 + u_rainSeed.x * 0.1), 0.0).rg;
	vec2 texB = texture3DLod(s_vfxField, vec3(
		dot(p1, rainPerp) * 0.0062 + 0.37,
		dot(p1, rainDir) * 0.00072 - timeS * (0.52 + 0.28 * stormK) - gustWarp * 1.4,
		timeS * 0.08 + u_rainSeed.y * 0.1), 0.0).rg;
	vec2 texC = texture3DLod(s_vfxField, vec3(
		dot(p2, rainPerp) * 0.0145 + 0.71,
		dot(p2, rainDir) * 0.00145 - timeS * (0.85 + 0.42 * stormK) - gustWarp * 1.9,
		timeS * 0.12 + u_rainSeed.z * 0.1), 0.0).rg;

	float bandA = smoothstep(0.36, 0.90, 0.50 + dot(texA - vec2(0.50, 0.47), vec2(1.20, 0.85)));
	float bandB = smoothstep(0.32, 0.88, 0.48 + dot(texB - vec2(0.50, 0.47), vec2(1.30, 0.95)));
	float bandC = smoothstep(0.38, 0.90, 0.46 + dot(texC - vec2(0.50, 0.47), vec2(1.35, 1.05)));

	float nightDark = sat(u_rainGrid.w);
	float macroEnv = smoothstep(0.18, 0.94, curtainK * (0.50 + 0.50 * bandA));
	float sheetDensity = (bandA * 0.042 + bandB * 0.088 * macroEnv + bandC * 0.072 * curtainK) * (0.72 + 0.42 * stormK);
	sheetDensity *= mix(1.0, 0.46, nightDark);

	// Leeward rain shadow and windward cliff/parapet spindrift from the occluder height map.
	float occShadow = 1.0;
	float spindrift = 0.0;
	if (u_rainOcc.w > 0.5)
	{
		float occHere = texture2DLod(s_rainOcc, worldLep * u_rainOcc.xy, 0.0).r * u_rainOcc.z;
		vec2 up1 = worldLep - windDir * 220.0;
		vec2 up2 = worldLep - windDir * 520.0;
		float occUp1 = texture2DLod(s_rainOcc, up1 * u_rainOcc.xy, 0.0).r * u_rainOcc.z;
		float occUp2 = texture2DLod(s_rainOcc, up2 * u_rainOcc.xy, 0.0).r * u_rainOcc.z;
		float sh1 = 1.0 - smoothstep(-16.0, 96.0, occUp1 - (surfaceZ + 96.0));
		float sh2 = 1.0 - smoothstep(-8.0, 128.0, occUp2 - (surfaceZ + 96.0));
		float rawShadow = min(mix(0.24, 1.0, sh1), mix(0.32, 1.0, sh2));
		float shadowWeight = sat(0.30 + 0.70 * max(windNorm, stormK));
		occShadow = mix(1.0, rawShadow, shadowWeight);

		float lip = smoothstep(80.0, 210.0, occHere - occUp1);
		float edgeNoise = smoothstep(0.36, 0.82, texture3DLod(s_vfxField, vec3(
			dot(p1, rainPerp) * 0.018,
			dot(p1, rainDir) * 0.008 - timeS * 1.15 - gustWarp * 1.8,
			timeS * 0.25 + u_rainSeed.x * 0.1), 0.0).r);
		spindrift = lip * edgeNoise * sat(0.35 + 0.65 * stormK) * curtainK;
	}

	// Surface classification from _RtWorldColor alpha: wet pavement (5), water (2), unit mark (>180).
	float surfA = texture2DLod(s_vfxSurface, depthUv, 0.0).a * 255.0;
	float isWetPave = 1.0 - smoothstep(0.0, 0.6, abs(surfA - 5.0));
	float isWater = 1.0 - smoothstep(0.0, 0.6, abs(surfA - 2.0));
	float isUnit = smoothstep(180.0, 196.0, surfA);
	float sprayTex = smoothstep(0.32, 0.86, texture3DLod(s_vfxField, vec3(
		dot(p1, rainPerp) * 0.0085,
		dot(p1, rainDir) * 0.003 - timeS * 0.65 - gustWarp * 1.3,
		timeS * 0.18 + 0.4), 0.0).r);
	float groundSpray = (isWetPave * 0.50 + isWater * 0.78) * smoothstep(0.55, 1.35, curtainK) * sat(0.25 + 0.75 * stormK) * sprayTex;

	// Subtle radial vapor burst rings around active explosions (u_rainImp.w is 0..1450).
	float impVapor = 0.0;
	for (int i = 0; i < 8; ++i)
	{
		vec4 imp = u_rainImp[i];
		if (imp.w <= 1.0) continue;
		float dist = length(worldLep - imp.xy);
		float band = max(imp.z * 0.28, 120.0);
		float dr = (dist - imp.z) / band;
		impVapor += bell(dr) * sat(imp.w / 900.0);
	}
	impVapor = min(impVapor, 0.55);

	float eddyMist = (1.0 - occShadow) * 0.10 * sheetDensity * smoothstep(0.20, 1.0, curtainK);
	float fineAlpha = (spindrift * 0.12 + groundSpray * 0.07 + impVapor * 0.08) * precip;
	float alpha = (sheetDensity * occShadow + eddyMist) * precip + fineAlpha;
	float unitMul = mix(1.0, sat(u_rainFlashCol.w), isUnit);
	alpha *= unitMul;
	float alphaCap = min(max(u_rainColor.w, 0.0), 0.22);
	alpha = clamp(alpha, 0.0, alphaCap);
	if (alpha <= 0.002) discard;

	vec3 localLight = texture2DLod(s_rainLight, uv, 0.0).rgb;
	float flashGlow = 0.0;
	if (u_rainFlash.z > 0.005)
	{
		float fDist = length((v_texcoord0 - u_rainFlash.xy) * vec2(1.0, 1.35));
		float fRad = max(u_rainFlash.w, 180.0);
		flashGlow = u_rainFlash.z * (0.28 + 0.72 * exp(-sq(fDist / fRad)));
	}

	float fineShare = sat((fineAlpha * unitMul) / max(alpha, 0.001));
	vec3 baseCol = u_rainColor.rgb * (0.88 + 0.22 * (1.0 - nightDark));
	vec3 col = mix(baseCol, baseCol * (1.10 + 0.25 * (1.0 - nightDark)), fineShare);
	col += localLight * (1.35 + 0.55 * fineShare);
	col += u_rainFlashCol.rgb * flashGlow * (1.20 + 0.45 * fineShare);
	col = min(col, vec3_splat(1.6));

	float dither = (Grain(floor(gl_FragCoord.xy)) - 0.5) / 255.0;
	float dMask = (alpha > 0.004) ? 1.0 : 0.0;
	vec3 outRgb = max(col * alpha + vec3_splat(dither * dMask), vec3_splat(0.0));
	float outA = clamp(alpha + dither * 0.5 * dMask, 0.0, 1.0);
	gl_FragColor = vec4(outRgb, outA);
}
#endif
