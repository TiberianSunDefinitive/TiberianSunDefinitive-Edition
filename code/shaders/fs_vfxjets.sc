$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "vfxdemo.sh"

#ifndef VFX_RAIN_PASS
void main()
{
	// Swept paths from the benchmark weapons and the engine's projectile tracker.
	if(v_color0.y>9.){
		float age=v_color0.x;
		float mode=v_color0.y-10.;
		vec2 start=v_texcoord1.xy;
		vec2 ray=v_texcoord1.zw-start;
		vec2 rel=v_texcoord0-start;
		float u=sat(dot(rel,ray)/max(.01,dot(ray,ray)));
		float life=exp(-age*(mode==2.?4.8:16.));
		float d=length(rel-u*ray);
		float dust=0.;
		vec3 radiance=vec3_splat(0.);
		if(mode==4.){
			vec2 q=rel-vec2(age*23.,-age*52.);
			float puff=length(q*vec2(1.,.84))/(5.+age*42.);
			dust=sat(1.-puff+.38*fb(vec3(q*.11,age*2.)))*sat(1.-age*2.);
			radiance+=vec3(1.,.62,.21)*flashScale*life*bell(length(rel)/6.);
			for(int j=0;j<5;j++){
				float id=float(j);
				vec2 v=vec2(sin(id*3.8+start.x)*99.,-65.-id*26.);
				vec2 spark=rel-v*age-vec2(0.,359.*age*age);
				radiance+=vec3(1.,.65,.25)*bell(length(spark)/1.75)*sat(1.-age*3.5);
			}
		}else{
			bool heavy=mode==6. || mode==1.;
			bool rocket=mode==2.;
			float radius=heavy?1.74:1.;
			vec3 tint=rocket?vec3(1.,.39,.08):vec3(1.,.69,.24);
			float tail=mode>=5.?smoothstep(.09,.73,u):.42+.58*u;
			radiance=tint*life*tail*(bell(d/(radius*5.))*.36+bell(d/radius)*2.6);
			if(mode>=5.){
				radiance+=tint*life*flashScale*(bell(length(rel)/(heavy?32.:17.))*1.3+bell(length(rel)/5.)*2.);
			}
			if(rocket){
				float smoke=length(rel-ray*u-vec2(age*9.,-age*13.));
				dust=bell(smoke/(4.+age*19.))*(.59+.37*n(vec3(rel*.16,age)))*sat(1.-age*1.42);
			}
		}
		float tailAge=mode==2.?.74:mode==4.?.48:.22;
		gl_FragColor=vec4(radiance+mix(mid,high,.42)*dust,dust)*(1.-smoothstep(.57,1.,age/tailAge));
		return;
	}
	vec2 p=(v_texcoord0-v_texcoord1.xy)/v_texcoord1.w;
	float a=v_texcoord1.z;
	float grain=Grain(floor(p));
	vec3 rgb=vec3_splat(0.);
	float coverage=0.;
	if(length(p)>425.)discard;
	for(int j=0;j<16;j++){
		float f=float(j)+v_color0.x;
		vec3 rnd=vec3(fract(sin(f*5.9)*987.6),fract(sin(f*2.5)*141.7),fract(sin(f*9.4)*525.9));
		float angle=(float(j)+rnd.x)*.392699;
		vec2 velocity=vec2(cos(angle),sin(angle)*.55)*(90.+179.*rnd.y);
		float rise=80.+rnd.z*159.;
		vec2 endPos=(velocity-vec2(0.,rise))*(1.-exp(-a*9.))+vec2(0.,209.*a*a);
		float along=sat(dot(p,endPos)/max(1.,dot(endPos,endPos)));
		float width=(2.+9.*rnd.x)*(1.-along);
		float dirt=sat(width+grain*6.-length(p-endPos*along))*sat(1.-a*1.7)*(.42+.58*grain);
		vec3 soil=mix(mix(mid,vec3(1.,.87,.56),flashScale),low,along);
		rgb=mix(rgb,soil,dirt);
		coverage+=(1.-coverage)*dirt;
		if((j & 1)==0){
			float speed=rise+145.;
			float age=min(a,speed/198.);
			float sampleTime=clamp(p.x/(velocity.x+.001),0.,age);
			float dt=clamp(age-sampleTime,0.,.62);
			float u=age-dt;
			vec2 pos=velocity*u-vec2(0.,u*(speed-198.*u));
			vec2 tip=velocity*age-vec2(0.,age*(speed-198.*age));
			float ink=sat(1.-(a-u)*1.6)*smoothstep(.02,.19,u);
			float dist=length(p-pos-vec2(15.,-22.)*dt);
			float trail=ink*bell(dist/(1.7+dt*9.))*(.31+.45*grain);
			float chip=sat(3.3-length(tip-p))*sat(2.2-a);
			rgb=mix(rgb,((j & 4)==0?high:low*.39),trail);
			rgb=mix(rgb,vec3(.12,.09,.08),chip);
			coverage=1.-(1.-coverage)*(1.-trail)*(1.-chip);
		}
	}
	rgb+=vec3(1.,.79,.41)*flashScale*1.8*exp(-a*9.)*bell(length(p)/44.);
	gl_FragColor=vec4(rgb,coverage)*(1.-smoothstep(1.35,2.2,a));
}
#elif VFX_RAIN_PASS == 2
void main()
{
	float code = floor((v_texcoord1.x + 0.5) / 16.0);
	float kind = v_texcoord1.x - code * 16.0;
	vec2 p = v_texcoord0;

	vec2 uv = Rain_WorldUV(gl_FragCoord.xy);
	bool inWorld = (uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0);
	vec2 depthUv = vec2(uv.x, (u_rainGrid.y > 0.5) ? (1.0 - uv.y) : uv.y);

	float depthFade = 1.0;
	if (code > 0.5 && inWorld)
	{
		float testZ = (code - 1.0 + 0.25) / 65535.0;
		float bufZ = texture2DLod(s_vfxDepth, depthUv, 0.0).r;
		if (kind >= 2.5 && kind < 3.5)
		{
			depthFade = smoothstep(-28.0, -2.0, (bufZ - testZ) * 65535.0);
			if (depthFade <= 0.002) discard;
		}
		else
		{
			if (!(testZ < bufZ)) discard;
		}
	}

	float a = 0.0;
	if (kind < 0.5)
	{
		// Optical raindrop streak with anti-aliased cross-section, aerodynamic tail, and 1.28x refracted leading bead.
		float hw = max(v_texcoord1.y, 0.15);
		float len = max(v_texcoord1.z, 1.0);
		float tailOp = v_texcoord1.w;
		float y = p.y * len;
		float edgeSoft = max(0.55 * hw + 0.65 * u_rainGrid.x, 0.35);
		float across = smoothstep(0.0, 1.0, sat((hw + 0.45 - abs(p.x)) / edgeSoft));
		float cap = sat(1.0 - max(-y, 0.0) / (hw + 0.9));
		float head = cap * cap * (3.0 - 2.0 * cap);
		float tail = smoothstep(0.0, 1.0, sat((len - y) / min(len * 0.48, 2.5 + 1.8 * hw)));
		float along = sat(p.y);
		float bead = 1.0 + 0.28 * bell((p.y - 0.08) / 0.08) * sat(1.0 - abs(p.x) / max(hw * 1.1, 0.35));
		a = across * head * tail * mix(1.0, tailOp, along) * bead;
	}
	else if (kind < 1.5)
	{
		// Wind-biased splash droplet streak.
		float hw = max(v_texcoord1.y, 0.15);
		float len = max(v_texcoord1.z, 1.0);
		float tailOp = v_texcoord1.w;
		float y = p.y * len;
		float edgeSoft = max(0.50 * hw + 0.55 * u_rainGrid.x, 0.30);
		float across = smoothstep(0.0, 1.0, sat((hw + 0.35 - abs(p.x)) / edgeSoft));
		float head = smoothstep(0.0, 1.0, sat(1.0 - max(-y, 0.0) / (hw + 0.7)));
		float tail = smoothstep(0.0, 1.0, sat((len - y) / min(len * 0.55, 2.0 + 1.5 * hw)));
		float along = sat(p.y);
		a = across * head * tail * mix(1.0, tailOp, along);
	}
	else if (kind < 2.5)
	{
		// Water/puddle concentric elliptical ring.
		float r = length(p);
		float dRing = (r - 1.0) / max(v_texcoord1.y, 0.03);
		a = exp(-dRing * dRing);
	}
	else if (kind < 3.5)
	{
		// Soft mist/spray puff with depth fade.
		float r = length(p);
		a = exp(-3.2 * dot(p, p)) * (1.0 - smoothstep(0.65, 1.0, r)) * depthFade;
	}
	else
	{
		// Wet specular glint (kind 4).
		a = exp(-5.5 * dot(p, p));
	}

	if (a <= 0.002) discard;

	vec2 lightUv = clamp(uv, vec2_splat(0.0), vec2_splat(1.0));
	vec3 localLight = texture2DLod(s_rainLight, lightUv, 0.0).rgb;
	float flashBoost = 0.0;
	if (u_rainFlash.z > 0.005)
	{
		vec2 worldPx = lightUv / max(u_rainView.zw, vec2_splat(0.0001));
		float fDist = length((worldPx - u_rainFlash.xy) * vec2(1.0, 1.35));
		float fRad = max(u_rainFlash.w, 180.0);
		flashBoost = u_rainFlash.z * (0.25 + 0.75 * exp(-sq(fDist / fRad)));
	}

	float outA = clamp(v_color0.a * a, 0.0, 1.0);
	vec3 litRgb = v_color0.rgb * (1.0 + flashBoost * 1.45) + localLight * (kind < 0.5 ? 1.55 : 1.05);
	litRgb = min(litRgb, vec3_splat(1.6));
	gl_FragColor = vec4(litRgb * outA, outA);
}
#endif
