$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "vfxdemo.sh"

#ifndef CHEM_FLUID_PASS
#define hit v_texcoord1
#define seed v_color0.x
#define kind v_color0.y
float cloud(vec3 v, vec3 shape, float age, float phase){
	vec3 w=v/shape;
	vec3 u=w*1.7+vec3(phase,age*.19,-age*.44);
	u.z+=.33*dot(w.xy,w.xy);
	u.xy*=1.+.15*sin(2.8*w.z+age*1.6);
	float f=densityNoise(u*1.18)+.34*densityNoise(u.yzx*3.52);
	float cap=1.-length(w);
	float neck=.65-length(vec3(w.xy*1.37,(w.z+.82)*.68));
	return max(cap,neck)+f*.64;
}
void main(){
	float age=hit.z, rise, rad, wind;vec3 shape;
	bool soot=kind==1, debris=kind==2, charged=kind==3;
	float grow=1.-exp(-age*6.5);
	rad=(16.+47.*grow+10.*sqrt(age))*(debris?1.22:1.);
	rise=(soot?68.:debris?28.:42.)*grow+(soot?24.:11.)*age;
	wind=age*11.+27.*clamp((115.-Wall_Gap(hit.xy))/218.,0.,age);
	shape=vec3(rad,rad*.90,rad*(soot?1.08:debris?.62:.83));
	vec2 r=(v_texcoord0-hit.xy)/hit.w;
	float tau=1.;vec3 rgb=vec3_splat(0.000);
	float endAge=soot||debris?12.:7.;
	float fade=1.-smoothstep(soot||debris?2.2:1.1,endAge,age);
	float heat=soot?exp(-age*.88):debris?.04:exp(-age*3.6);
	// Clip the integration interval against the wind-sheared bounding ellipsoid.
	vec3 origin=vec3(r.x-wind*.65,r.y,-rise)/shape;
	vec3 direction=vec3(-wind*.35/(rise+1.),1.25,1.)/shape;
	float inv=1./dot(direction,direction);
	float midZ=-dot(origin,direction)*inv;
	vec3 closest=origin+direction*midZ;
	float reach=sqrt(max(0.,(2.22-dot(closest,closest))*inv));
	float start=max(0.,midZ+reach);
	float stepZ=(start-max(0.,midZ-reach))/24.;
	float jitter=.2+.6*Grain(floor(v_texcoord0));
	for(int i=0;i<24;i++){
		if(stepZ<=0.)break;
		float z=start-(float(i)+jitter)*stepZ;
		if(z<0. || tau<.016) break;
		vec3 v=vec3(r.x-wind*(.65+.35*z/(rise+1.)),r.y+z*1.25,z-rise);
		float dst=length(v/shape);
		if(dst>1.49)continue;
		float den=cloud(v,shape,age,seed);
		if(den<.01)continue;
		float opacity=1.-exp(-den*stepZ*.21*fade*fade*fade);
		vec3 sun=vec3(-.68,-.32,.74);
		float nearD=cloud(v+sun*rad*.22,shape,age,seed);
		float light=sat(.42+(den-nearD)*1.05+(.14-max(0.,nearD))*.67+v.z/rad*.18);
		vec3 albedo=soot?mix(vec3(.037,.029,.027),vec3(.34,.325,.31),light*light):ramp(light);
		if(debris)albedo=mix(albedo,vec3_splat(dot(albedo,vec3_splat(0.333))),.34);
		float pocket=n(v/rad*2.35+vec3(seed,3.,-age*.94));
		float fire=heat*max(0.,(1.02-dst*.84)+pocket*1.6+den*.46);
		vec3 flame=vec3(3.9*fire*fire,2.65*fire*fire*fire,.84*fire*fire*fire*fire);
		if(charged){
			albedo=skyCloud*(.09+.78*light);
			flame=skyBolt*(fire+.79*exp(-age*1.65))*(1.+pocket);
		}
		vec3 col=albedo+flame*(.28+.72*flashScale);
		rgb+=tau*opacity*col;
		tau*=1.-opacity;
	}
	float d=length(r-vec2(0.,-rise*.86));
	float hot=flash(age)*(debris?.21:1.);
	rgb+=(charged?skyGlow:vec3(1.,.74,.34))*hot*(bell(d/112.)*.27+bell(d/38.)*1.7);
	gl_FragColor=coveredUnit(vec4(rgb,1.-tau)*(1.-smoothstep(.14,1.,age/endAge)),v_texcoord0);
}
#else

void main()
{
#if CHEM_FLUID_PASS == 1
	// Pass 1: Velocity advection (RK2), Boussinesq buoyancy, baroclinic torque,
	// logarithmic wind, orographic cliff lift, vorticity confinement, source impulses.
	float slot = u_chemAtlas.w;
	vec3 p = Chem_PixelToVox(v_texcoord0, slot);
	if (u_chemShift.w > 0.5 || Chem_Load3D(s_chemTex3, slot, p).r > 0.5)
	{
		gl_FragColor = vec4_splat(0.0);
		return;
	}
	float dt = u_chemStep.x;
	vec3 p_cur = p + vec3_splat(0.5);
	vec3 p_src = p_cur + u_chemShift.xyz;

	vec4 v0 = Chem_InBounds(p_src) ? Chem_Sample3D(s_chemTex0, slot, p_src) : vec4_splat(0.0);
	vec3 p_mid_cur = Chem_BacktraceSafe(s_chemTex3, slot, p_cur, v0.xyz * (0.5 * dt));
	vec3 p_mid_src = p_mid_cur + u_chemShift.xyz;
	vec3 v_mid = Chem_InBounds(p_mid_src) ? Chem_Sample3D(s_chemTex0, slot, p_mid_src).xyz : vec3_splat(0.0);
	vec3 p_back_cur = Chem_BacktraceSafe(s_chemTex3, slot, p_cur, v_mid * dt);
	vec3 p_back_src = p_back_cur + u_chemShift.xyz;
	vec4 vel_t = Chem_InBounds(p_back_src) ? Chem_Sample3D(s_chemTex0, slot, p_back_src) : vec4_splat(0.0);

	vec3 v = vel_t.xyz;
	float T = vel_t.w;

	vec2 den_c = Chem_InBounds(p_src) ? Chem_Sample3D(s_chemTex1, slot, p_src).xy : vec2_splat(0.0);
	float c_dense = max(den_c.x, 0.0);
	float c_vapor = max(den_c.y, 0.0);

	// Height above ground estimate (0.5..5.0 voxels).
	float agl = 5.0;
	for (int k = 1; k <= 4; ++k)
	{
		if (Chem_SolidAt(s_chemTex3, slot, p - vec3(0.0, 0.0, float(k))))
		{
			agl = float(k) - 0.5;
			break;
		}
	}

	// Two-sign Boussinesq buoyancy.
	v.z += (22.0 * T - 19.0 * c_dense + 2.4 * c_vapor) * dt;

	// Baroclinic spreading and lip roll from horizontal density gradient.
	vec3 p_xp = p_src + vec3(1.0, 0.0, 0.0);
	vec3 p_xm = p_src - vec3(1.0, 0.0, 0.0);
	vec3 p_yp = p_src + vec3(0.0, 1.0, 0.0);
	vec3 p_ym = p_src - vec3(0.0, 1.0, 0.0);
	vec3 p_zp = p_src + vec3(0.0, 0.0, 1.0);
	vec3 p_zm = p_src - vec3(0.0, 0.0, 1.0);
	float d_xp = Chem_InBounds(p_xp) ? Chem_Sample3D(s_chemTex1, slot, p_xp).x : 0.0;
	float d_xm = Chem_InBounds(p_xm) ? Chem_Sample3D(s_chemTex1, slot, p_xm).x : 0.0;
	float d_yp = Chem_InBounds(p_yp) ? Chem_Sample3D(s_chemTex1, slot, p_yp).x : 0.0;
	float d_ym = Chem_InBounds(p_ym) ? Chem_Sample3D(s_chemTex1, slot, p_ym).x : 0.0;
	vec2 dc_xy = 0.5 * vec2(d_xp - d_xm, d_yp - d_ym);
	float ground_prox = 1.0 - smoothstep(0.0, 5.0, agl);
	v.xy -= dc_xy * (dt * (5.2 + 7.2 * ground_prox));
	float grad_len = length(dc_xy);
	v.z += dt * 2.4 * grad_len * (1.0 - clamp(c_dense, 0.0, 1.0)) * (0.4 + 0.6 * ground_prox);
	if (v.z < -0.5 && grad_len > 0.05)
	{
		v.xy -= dc_xy * (dt * 3.8);
	}

	// Logarithmic wind profile.
	float wind_scale = 0.30 + 0.70 * smoothstep(0.0, 5.0, agl);
	vec2 wind_target = u_chemWind.xy * wind_scale;
	v.xy += (wind_target - v.xy) * clamp(dt * (0.45 + 0.45 * c_vapor), 0.0, 1.0);

	// Orographic cliff updraft when wind pushes against a steep solid face.
	vec2 wind_dir = (u_chemWind.z > 0.01) ? (u_chemWind.xy / max(length(u_chemWind.xy), 0.001)) : vec2_splat(0.0);
	float cliff_hit = 0.0;
	if (u_chemWind.z > 0.01)
	{
		vec4 s_nb;
		vec3 n_nb;
		float dp;
		if (p.x < 63.0)
		{
			s_nb = Chem_Load3D(s_chemTex3, slot, p + vec3(1.0, 0.0, 0.0));
			n_nb = s_nb.gba * 2.0 - vec3_splat(1.0);
			dp = dot(wind_dir, -n_nb.xy);
			if (s_nb.r > 0.5 && dp > 0.25 && abs(n_nb.z) < 0.55) cliff_hit = max(cliff_hit, dp);
		}
		if (p.x > 0.0)
		{
			s_nb = Chem_Load3D(s_chemTex3, slot, p - vec3(1.0, 0.0, 0.0));
			n_nb = s_nb.gba * 2.0 - vec3_splat(1.0);
			dp = dot(wind_dir, -n_nb.xy);
			if (s_nb.r > 0.5 && dp > 0.25 && abs(n_nb.z) < 0.55) cliff_hit = max(cliff_hit, dp);
		}
		if (p.y < 63.0)
		{
			s_nb = Chem_Load3D(s_chemTex3, slot, p + vec3(0.0, 1.0, 0.0));
			n_nb = s_nb.gba * 2.0 - vec3_splat(1.0);
			dp = dot(wind_dir, -n_nb.xy);
			if (s_nb.r > 0.5 && dp > 0.25 && abs(n_nb.z) < 0.55) cliff_hit = max(cliff_hit, dp);
		}
		if (p.y > 0.0)
		{
			s_nb = Chem_Load3D(s_chemTex3, slot, p - vec3(0.0, 1.0, 0.0));
			n_nb = s_nb.gba * 2.0 - vec3_splat(1.0);
			dp = dot(wind_dir, -n_nb.xy);
			if (s_nb.r > 0.5 && dp > 0.25 && abs(n_nb.z) < 0.55) cliff_hit = max(cliff_hit, dp);
		}
		v.z += dt * (4.5 + 3.5 * u_chemWind.w) * cliff_hit * clamp(c_dense * 0.7 + c_vapor, 0.0, 1.0);
	}

	// Fedkiw vorticity confinement tapered near solid walls.
	float solid_cnt = 0.0;
	if (Chem_SolidAt(s_chemTex3, slot, p + vec3(1.0, 0.0, 0.0))) solid_cnt += 1.0;
	if (Chem_SolidAt(s_chemTex3, slot, p - vec3(1.0, 0.0, 0.0))) solid_cnt += 1.0;
	if (Chem_SolidAt(s_chemTex3, slot, p + vec3(0.0, 1.0, 0.0))) solid_cnt += 1.0;
	if (Chem_SolidAt(s_chemTex3, slot, p - vec3(0.0, 1.0, 0.0))) solid_cnt += 1.0;
	if (Chem_SolidAt(s_chemTex3, slot, p + vec3(0.0, 0.0, 1.0))) solid_cnt += 1.0;
	if (Chem_SolidAt(s_chemTex3, slot, p - vec3(0.0, 0.0, 1.0))) solid_cnt += 1.0;
	float solid_near = clamp(solid_cnt * 0.35, 0.0, 0.85);
	if (solid_near < 0.999)
	{
		float w_xp = Chem_InBounds(p_xp) ? length(Chem_Sample3D(s_chemTex2, slot, p_xp).rgb) : 0.0;
		float w_xm = Chem_InBounds(p_xm) ? length(Chem_Sample3D(s_chemTex2, slot, p_xm).rgb) : 0.0;
		float w_yp = Chem_InBounds(p_yp) ? length(Chem_Sample3D(s_chemTex2, slot, p_yp).rgb) : 0.0;
		float w_ym = Chem_InBounds(p_ym) ? length(Chem_Sample3D(s_chemTex2, slot, p_ym).rgb) : 0.0;
		float w_zp = Chem_InBounds(p_zp) ? length(Chem_Sample3D(s_chemTex2, slot, p_zp).rgb) : 0.0;
		float w_zm = Chem_InBounds(p_zm) ? length(Chem_Sample3D(s_chemTex2, slot, p_zm).rgb) : 0.0;
		vec3 eta = 0.5 * vec3(w_xp - w_xm, w_yp - w_ym, w_zp - w_zm);
		float eta_len = length(eta);
		if (eta_len > 0.0001)
		{
			vec3 wc = Chem_InBounds(p_src) ? Chem_Sample3D(s_chemTex2, slot, p_src).rgb : vec3_splat(0.0);
			vec3 n_vort = eta / eta_len;
			v += cross(n_vort, wc) * (2.65 * dt * (1.0 - solid_near));
		}
	}

	// Source injection impulses, velocity coupling, and updrafts.
	int srcCount = int(u_chemShade.w + 0.5);
	for (int i = 0; i < 16; ++i)
	{
		if (i >= srcCount) break;
		vec4 sp = u_chemSrcPos[i];
		vec4 sv = u_chemSrcVel[i];
		vec4 sm = u_chemSrcMeta[i];
		vec3 d = p_cur - sp.xyz;
		float r = length(d);
		float active_w = clamp(sm.y, 0.0, 1.0) * max(sp.w, 0.0);

		if (sm.x < 1.25 && sv.w > 0.01 && r < 4.5)
		{
			float fall = 1.0 - smoothstep(0.0, 4.5, r);
			float pulse = exp(-sm.x * 2.1);
			vec3 rad_dir = (r > 0.05) ? (d / r) : vec3(0.0, 0.0, 1.0);
			rad_dir.z = max(rad_dir.z, 0.22 + 0.18 * sin(sm.w * 6.28318 + sm.x * 5.0));
			rad_dir = normalize(rad_dir);
			v += rad_dir * (10.5 * sv.w * pulse * fall * dt);
			T = max(T, exp(-sm.x * 1.1) * sv.w * fall);
		}
		if (r < 2.6)
		{
			float wv = (1.0 - smoothstep(0.0, 2.6, r)) * clamp(active_w, 0.0, 1.5);
			v += (sv.xyz - v) * clamp(wv * dt * 2.2, 0.0, 1.0);
		}
		if (r < 2.8 && abs(sm.z) > 0.001)
		{
			float wu = (1.0 - smoothstep(0.0, 2.8, r)) * clamp(active_w, 0.0, 1.5);
			v.z += sm.z * 12.0 * dt * wu;
		}
	}

	// Cooling, mild drag, and CFL velocity clamp.
	T *= exp(-dt * 1.45);
	v *= exp(-dt * 0.42);
	float vlen = length(v);
	float vmax = 2.2 / max(dt, 0.001);
	if (vlen > vmax) v *= vmax / vlen;
	gl_FragColor = vec4(v, clamp(T, 0.0, 2.0));

#elif CHEM_FLUID_PASS == 2
	// Pass 2: 3D curl (RGB) and solid-aware divergence (A).
	float slot = u_chemAtlas.w;
	vec3 p = Chem_PixelToVox(v_texcoord0, slot);
	if (Chem_Load3D(s_chemTex3, slot, p).r > 0.5)
	{
		gl_FragColor = vec4_splat(0.0);
		return;
	}
	bool sx_p = Chem_SolidAt(s_chemTex3, slot, p + vec3(1.0, 0.0, 0.0));
	bool sx_m = Chem_SolidAt(s_chemTex3, slot, p - vec3(1.0, 0.0, 0.0));
	bool sy_p = Chem_SolidAt(s_chemTex3, slot, p + vec3(0.0, 1.0, 0.0));
	bool sy_m = Chem_SolidAt(s_chemTex3, slot, p - vec3(0.0, 1.0, 0.0));
	bool sz_p = Chem_SolidAt(s_chemTex3, slot, p + vec3(0.0, 0.0, 1.0));
	bool sz_m = Chem_SolidAt(s_chemTex3, slot, p - vec3(0.0, 0.0, 1.0));

	vec3 vxp = sx_p ? vec3_splat(0.0) : Chem_Load3D(s_chemTex0, slot, p + vec3(1.0, 0.0, 0.0)).xyz;
	vec3 vxm = sx_m ? vec3_splat(0.0) : Chem_Load3D(s_chemTex0, slot, p - vec3(1.0, 0.0, 0.0)).xyz;
	vec3 vyp = sy_p ? vec3_splat(0.0) : Chem_Load3D(s_chemTex0, slot, p + vec3(0.0, 1.0, 0.0)).xyz;
	vec3 vym = sy_m ? vec3_splat(0.0) : Chem_Load3D(s_chemTex0, slot, p - vec3(0.0, 1.0, 0.0)).xyz;
	vec3 vzp = sz_p ? vec3_splat(0.0) : Chem_Load3D(s_chemTex0, slot, p + vec3(0.0, 0.0, 1.0)).xyz;
	vec3 vzm = sz_m ? vec3_splat(0.0) : Chem_Load3D(s_chemTex0, slot, p - vec3(0.0, 0.0, 1.0)).xyz;

	float div = 0.5 * ((vxp.x - vxm.x) + (vyp.y - vym.y) + (vzp.z - vzm.z));
	vec3 curl = 0.5 * vec3(
		(vyp.z - vym.z) - (vzp.y - vzm.y),
		(vzp.x - vzm.x) - (vxp.z - vxm.z),
		(vxp.y - vxm.y) - (vyp.x - vym.x)
	);
	gl_FragColor = vec4(curl, div);

#elif CHEM_FLUID_PASS == 3
	// Pass 3: Jacobi pressure solve with Neumann solids and open top/side sky.
	float slot = u_chemAtlas.w;
	vec3 p = Chem_PixelToVox(v_texcoord0, slot);
	if (p.z >= 23.0 || Chem_Load3D(s_chemTex3, slot, p).r > 0.5)
	{
		gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0);
		return;
	}
	float pc = Chem_Load3D(s_chemTex0, slot, p).r;
	float div = Chem_Load3D(s_chemTex1, slot, p).a;
	float warm = u_chemStep.w;

	float pxp = (p.x >= 63.0) ? 0.0 : (Chem_SolidAt(s_chemTex3, slot, p + vec3(1.0, 0.0, 0.0)) ? pc : Chem_Load3D(s_chemTex0, slot, p + vec3(1.0, 0.0, 0.0)).r);
	float pxm = (p.x <= 0.0)  ? 0.0 : (Chem_SolidAt(s_chemTex3, slot, p - vec3(1.0, 0.0, 0.0)) ? pc : Chem_Load3D(s_chemTex0, slot, p - vec3(1.0, 0.0, 0.0)).r);
	float pyp = (p.y >= 63.0) ? 0.0 : (Chem_SolidAt(s_chemTex3, slot, p + vec3(0.0, 1.0, 0.0)) ? pc : Chem_Load3D(s_chemTex0, slot, p + vec3(0.0, 1.0, 0.0)).r);
	float pym = (p.y <= 0.0)  ? 0.0 : (Chem_SolidAt(s_chemTex3, slot, p - vec3(0.0, 1.0, 0.0)) ? pc : Chem_Load3D(s_chemTex0, slot, p - vec3(0.0, 1.0, 0.0)).r);
	float pzp = (p.z >= 22.0) ? 0.0 : (Chem_SolidAt(s_chemTex3, slot, p + vec3(0.0, 0.0, 1.0)) ? pc : Chem_Load3D(s_chemTex0, slot, p + vec3(0.0, 0.0, 1.0)).r);
	float pzm = Chem_SolidAt(s_chemTex3, slot, p - vec3(0.0, 0.0, 1.0)) ? pc : Chem_Load3D(s_chemTex0, slot, p - vec3(0.0, 0.0, 1.0)).r;

	float next_p = (pxp + pxm + pyp + pym + pzp + pzm - div) * (1.0 / 6.0) * warm;
	gl_FragColor = vec4(next_p, 0.0, 0.0, 1.0);

#elif CHEM_FLUID_PASS == 4
	// Pass 4: Projection step subtracting pressure gradient and clamping wall flow.
	float slot = u_chemAtlas.w;
	vec3 p = Chem_PixelToVox(v_texcoord0, slot);
	if (Chem_Load3D(s_chemTex3, slot, p).r > 0.5)
	{
		gl_FragColor = vec4_splat(0.0);
		return;
	}
	vec4 vc = Chem_Load3D(s_chemTex0, slot, p);
	float pc = Chem_Load3D(s_chemTex1, slot, p).r;

	bool sx_p = Chem_SolidAt(s_chemTex3, slot, p + vec3(1.0, 0.0, 0.0));
	bool sx_m = Chem_SolidAt(s_chemTex3, slot, p - vec3(1.0, 0.0, 0.0));
	bool sy_p = Chem_SolidAt(s_chemTex3, slot, p + vec3(0.0, 1.0, 0.0));
	bool sy_m = Chem_SolidAt(s_chemTex3, slot, p - vec3(0.0, 1.0, 0.0));
	bool sz_p = Chem_SolidAt(s_chemTex3, slot, p + vec3(0.0, 0.0, 1.0));
	bool sz_m = Chem_SolidAt(s_chemTex3, slot, p - vec3(0.0, 0.0, 1.0));

	float pxp = (p.x >= 63.0) ? 0.0 : (sx_p ? pc : Chem_Load3D(s_chemTex1, slot, p + vec3(1.0, 0.0, 0.0)).r);
	float pxm = (p.x <= 0.0)  ? 0.0 : (sx_m ? pc : Chem_Load3D(s_chemTex1, slot, p - vec3(1.0, 0.0, 0.0)).r);
	float pyp = (p.y >= 63.0) ? 0.0 : (sy_p ? pc : Chem_Load3D(s_chemTex1, slot, p + vec3(0.0, 1.0, 0.0)).r);
	float pym = (p.y <= 0.0)  ? 0.0 : (sy_m ? pc : Chem_Load3D(s_chemTex1, slot, p - vec3(0.0, 1.0, 0.0)).r);
	float pzp = (p.z >= 22.0) ? 0.0 : (sz_p ? pc : Chem_Load3D(s_chemTex1, slot, p + vec3(0.0, 0.0, 1.0)).r);
	float pzm = sz_m ? pc : Chem_Load3D(s_chemTex1, slot, p - vec3(0.0, 0.0, 1.0)).r;

	vec3 v = vc.xyz - 0.5 * vec3(pxp - pxm, pyp - pym, pzp - pzm);
	if (sx_p && v.x > 0.0) v.x = 0.0;
	if (sx_m && v.x < 0.0) v.x = 0.0;
	if (sy_p && v.y > 0.0) v.y = 0.0;
	if (sy_m && v.y < 0.0) v.y = 0.0;
	if (sz_p && v.z > 0.0) v.z = 0.0;
	if (sz_m && v.z < 0.0) v.z = 0.0;
	gl_FragColor = vec4(v, vc.w);

#elif CHEM_FLUID_PASS == 5
	// Pass 5: MacCormack density advection, monotonic 8-corner limiter,
	// shear evaporation, source injection, and two-regime dissipation.
	float slot = u_chemAtlas.w;
	vec3 p = Chem_PixelToVox(v_texcoord0, slot);
	if (u_chemShift.w > 0.5 || Chem_Load3D(s_chemTex3, slot, p).r > 0.5)
	{
		gl_FragColor = vec4_splat(0.0);
		return;
	}
	float dt = u_chemStep.x;
	vec3 p_cur = p + vec3_splat(0.5);
	vec3 p_src = p_cur + u_chemShift.xyz;
	vec3 vel = Chem_Load3D(s_chemTex2, slot, p).xyz;

	if (u_chemStep.w < 0.5)
	{
		vec3 p_back_cur = Chem_BacktraceSafe(s_chemTex3, slot, p_cur, vel * dt);
		vec3 p_back_src = p_back_cur + u_chemShift.xyz;
		vec2 fwd = Chem_InBounds(p_back_src) ? Chem_Sample3D(s_chemTex0, slot, p_back_src).xy : vec2_splat(0.0);
		gl_FragColor = vec4(max(fwd, vec2_splat(0.0)), 0.0, 0.0);
		return;
	}

	vec2 orig = Chem_InBounds(p_src) ? Chem_Sample3D(s_chemTex0, slot, p_src).xy : vec2_splat(0.0);
	vec2 fwd = Chem_Load3D(s_chemTex1, slot, p).xy;
	vec3 p_rev_cur = Chem_BacktraceSafe(s_chemTex3, slot, p_cur, -vel * dt);
	vec2 rev = Chem_InBounds(p_rev_cur) ? Chem_Sample3D(s_chemTex1, slot, p_rev_cur).xy : vec2_splat(0.0);
	vec2 corr = fwd + 0.5 * (orig - rev);

	vec3 p_back_cur = Chem_BacktraceSafe(s_chemTex3, slot, p_cur, vel * dt);
	vec3 p_back_src = p_back_cur + u_chemShift.xyz;
	vec2 adv = vec2_splat(0.0);
	if (Chem_InBounds(p_back_src))
	{
		vec3 b0 = floor(p_back_src - vec3_splat(0.5));
		vec2 lo = vec2_splat(999.0);
		vec2 hi = vec2_splat(-999.0);
		for (int iz = 0; iz < 2; ++iz)
		{
			for (int iy = 0; iy < 2; ++iy)
			{
				for (int ix = 0; ix < 2; ++ix)
				{
					vec3 cc = b0 + vec3(float(ix), float(iy), float(iz));
					vec2 cv = (cc.x >= 0.0 && cc.x <= 63.0 &&
					           cc.y >= 0.0 && cc.y <= 63.0 &&
					           cc.z >= 0.0 && cc.z <= 23.0)
					          ? Chem_Load3D(s_chemTex0, slot, cc).xy
					          : vec2_splat(0.0);
					lo = min(lo, cv);
					hi = max(hi, cv);
				}
			}
		}
		adv = clamp(corr, lo, hi);
	}
	adv = max(adv, vec2_splat(0.0));

	float c_d = adv.x;
	float c_v = adv.y;
	float speed = length(vel);
	if (speed > 1.2 && c_d > 0.05)
	{
		float evap = c_d * clamp((speed - 1.2) * 0.06 * dt, 0.0, 0.15);
		c_d -= evap;
		c_v += evap;
	}

	float min_dist = 999.0;
	int srcCount = int(u_chemShade.w + 0.5);
	for (int i = 0; i < 16; ++i)
	{
		if (i >= srcCount) break;
		vec4 sp = u_chemSrcPos[i];
		vec4 sv = u_chemSrcVel[i];
		vec4 sm = u_chemSrcMeta[i];
		vec3 d = p_cur - sp.xyz;
		float r = length(d);
		min_dist = min(min_dist, r);
		float active_w = clamp(sm.y, 0.0, 1.0) * max(sp.w, 0.0);
		if (active_w > 0.001 && r < 5.5)
		{
			float g_d = exp(-dot(d, d) / (1.62 * 1.62));
			vec3 dv = p_cur - (sp.xyz + vec3(0.0, 0.0, 0.72));
			float g_v = exp(-dot(dv, dv) / (2.25 * 2.25));
			float burst = (sv.w > 0.01) ? (1.0 + 1.35 * exp(-sm.x * 4.0)) : 1.0;
			c_d += g_d * active_w * burst * dt * 1.95;
			c_v += g_v * active_w * burst * dt * 0.95;
		}
	}

	float decay_d = mix(0.28, 0.68, smoothstep(2.0, 5.2, min_dist));
	float decay_v = 0.72;
	c_d *= exp(-decay_d * dt);
	c_v *= exp(-decay_v * dt);

	gl_FragColor = vec4(clamp(c_d, 0.0, 1.85), clamp(c_v, 0.0, 1.5), orig.x, orig.y);

#elif CHEM_FLUID_PASS == 6
	// Pass 6: Pre-integrated directional sun transmittance march.
	float slot = u_chemAtlas.w;
	vec3 p = Chem_PixelToVox(v_texcoord0, slot);
	vec2 d_here = Chem_Load3D(s_chemTex0, slot, p).xy;
	vec3 sun_dir = normalize(u_chemSun.xyz + vec3(0.0, 0.0, 0.00001));
	vec3 lp = p + vec3_splat(0.5) + sun_dir * 0.75;
	float od = 0.0;
	for (int i = 0; i < 12; ++i)
	{
		if (lp.x < 0.0 || lp.x >= 64.0 || lp.y < 0.0 || lp.y >= 64.0 || lp.z >= 24.0)
			break;
		if (lp.z < 0.0)
		{
			od += 1.9 * 1.25 * 0.34;
		}
		else
		{
			vec2 ld = Chem_Sample3D(s_chemTex0, slot, lp).xy;
			float ls = Chem_Load3D(s_chemTex3, slot, floor(lp)).r;
			od += (ld.x * 1.65 + ld.y * 0.55 + ls * 1.9) * 1.25 * 0.34;
		}
		lp += sun_dir * 1.25;
	}
	gl_FragColor = vec4(exp(-od), clamp(d_here.x * 0.85, 0.0, 1.0), 0.0, 1.0);

#elif CHEM_FLUID_PASS == 7
	// Pass 7: Isometric front-to-back raymarch with depth occlusion, sub-voxel
	// cauliflower detail from s_vfxField, pre-integrated light, and F2 unit relief.
	float wx = v_texcoord0.x;
	float wy = v_texcoord0.y;
	float px_abs = wx + u_chemCam.w;
	float py_abs = wy + u_chemCam2.x;
	float z_px_per_lep = 12.0 / 104.0;

	float wz_top_lep = (u_chemCam.z + 24.0 * 0.5) * 104.0;
	float py_top_z0 = py_abs + wz_top_lep * z_px_per_lep;
	float vx_top = ((px_abs / 48.0 + py_top_z0 / 24.0) * 256.0) / 128.0 - u_chemCam.x * 2.0;
	float vy_top = ((-px_abs / 48.0 + py_top_z0 / 24.0) * 256.0) / 128.0 - u_chemCam.y * 2.0;
	vec3 p_top = vec3(vx_top, vy_top, 24.0);

	float wz_bot_lep = u_chemCam.z * 104.0;
	float py_bot_z0 = py_abs + wz_bot_lep * z_px_per_lep;
	float vx_bot = ((px_abs / 48.0 + py_bot_z0 / 24.0) * 256.0) / 128.0 - u_chemCam.x * 2.0;
	float vy_bot = ((-px_abs / 48.0 + py_bot_z0 / 24.0) * 256.0) / 128.0 - u_chemCam.y * 2.0;
	vec3 p_bot = vec3(vx_bot, vy_bot, 0.0);

	vec3 dir = p_bot - p_top;
	float s0 = 0.0;
	float s1 = 1.0;
	if (abs(dir.x) > 0.00001)
	{
		float tx0 = (0.0 - p_top.x) / dir.x;
		float tx1 = (64.0 - p_top.x) / dir.x;
		s0 = max(s0, min(tx0, tx1));
		s1 = min(s1, max(tx0, tx1));
	}
	if (abs(dir.y) > 0.00001)
	{
		float ty0 = (0.0 - p_top.y) / dir.y;
		float ty1 = (64.0 - p_top.y) / dir.y;
		s0 = max(s0, min(ty0, ty1));
		s1 = min(s1, max(ty0, ty1));
	}
	if (s0 >= s1) discard;

	vec2 depth_uv = vec2(v_texcoord1.x, (u_chemCam2.w > 0.5) ? (1.0 - v_texcoord1.y) : v_texcoord1.y);
	float scene_key = texture2DLod(s_vfxDepth, depth_uv, 0.0).r * 65535.0;
	float slot = v_texcoord1.z;
	float interpFrac = v_texcoord1.w;

	float jitter = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
	float ds = (s1 - s0) / 40.0;
	float step_len = ds * length(dir);
	vec3 adv_n = vec3(u_chemWind.xy * (u_chemStep.z * 0.28), -u_chemStep.z * 0.65);
	float night = clamp(u_chemSun.w, 0.0, 1.0);
	vec3 col_core = u_chemColor.rgb * vec3(0.11, 0.25, 0.16);
	vec3 col_mid  = u_chemColor.rgb * vec3(0.46, 0.68, 0.34);
	vec3 col_rim  = u_chemColor.rgb * vec3(0.98, 0.96, 0.50) + vec3(0.04, 0.045, 0.01);
	vec3 vap_tint = u_chemColor.rgb * vec3(0.80, 0.98, 0.44) * u_chemShade.rgb;

	float tau = 1.0;
	vec3 rgb = vec3_splat(0.0);
	for (int i = 0; i < 40; ++i)
	{
		float s = s0 + (float(i) + jitter) * ds;
		vec3 p_vox = p_top + dir * s;
		float wz_lep = (u_chemCam.z + p_vox.z * 0.5) * 104.0;
		float step_key = 32768.0 - (wy + wz_lep * z_px_per_lep);
		if (step_key > scene_key + 6.0) break;
		float occ = smoothstep(-8.0, 4.0, scene_key - step_key);

		vec4 d4 = Chem_Sample3D(s_chemTex2, slot, p_vox);
		float c_d = mix(d4.z, d4.x, interpFrac);
		float c_v = mix(d4.w, d4.y, interpFrac);
		float c_sum = c_d + c_v;
		if (c_sum < 0.022) continue;
		float env = smoothstep(0.022, 0.11, c_sum);

		vec3 wp = vec3(u_chemCam.x * 2.0 + p_vox.x, u_chemCam.y * 2.0 + p_vox.y, u_chemCam.z * 2.0 + p_vox.z);
		vec3 qp = wp - adv_n;
		vec3 warp = vec3(
			densityNoise(qp * 0.44),
			densityNoise(qp.zxy * 0.44 + vec3(2.3, 5.1, 1.7)),
			densityNoise(qp.yzx * 0.44 + vec3(6.4, 1.2, 4.9))
		) * 1.45;
		vec3 qw = qp + warp;
		float detail = densityNoise(qw * 0.68);
		float detail_hi = densityNoise(qw.yzx * 1.95 + vec3(3.1, 7.4, 1.9));
		float bill = billow(qw * 0.64);
		float core_hold = smoothstep(0.32, 0.80, c_d);
		float d_mod = mix(max(0.0, 0.52 + 0.95 * detail + 0.35 * detail_hi + 0.28 * bill), 0.85 + 0.42 * detail + 0.18 * bill, core_hold);
		float v_mod = max(0.0, 0.42 + 0.80 * detail_hi + 0.35 * detail);
		float raw_d = max(0.0, c_d * d_mod + c_v * v_mod) * env;
		if (raw_d < 0.008) continue;

		float light_tr = Chem_Sample3D(s_chemTex4, slot, p_vox).r;
		float temp = Chem_Sample3D(s_chemTex5, slot, p_vox).w;
		float shade_t = clamp(light_tr * 0.96 + 0.24 * detail + 0.15 * bill - 0.10 * core_hold, 0.0, 1.0);
		vec3 col = (shade_t < 0.5)
			? mix(col_core, col_mid, shade_t * 2.0)
			: mix(col_mid, col_rim, (shade_t - 0.5) * 2.0);
		col *= u_chemShade.rgb;
		float vap_share = (c_v / max(c_sum, 0.001)) * (1.0 - core_hold);
		col = mix(col, vap_tint, vap_share * 0.45);
		float night_ridge = smoothstep(-0.10, 0.75, 0.65 * detail + 0.55 * detail_hi + 0.35 * bill);
		float night_rim = smoothstep(0.08, 0.78, light_tr * 0.75 + 0.45 * night_ridge);
		float night_glow = night * night * (0.14 + 0.86 * night_ridge) * (0.28 + 0.72 * night_rim);
		col += vec3(0.05, 0.28, 0.08) * night_glow * (0.45 + 0.55 * clamp(c_d * 0.75 + c_v, 0.0, 1.2));
		col += vec3(0.10, 0.22, 0.03) * (night * night * 0.45) * pow(night_ridge, 2.0) * (1.0 - 0.5 * core_hold);
		if (temp > 0.05)
		{
			float hot = clamp((temp - 0.05) * 0.65, 0.0, 0.85);
			col += vec3(0.45, 0.62, 0.14) * hot * (0.50 + 0.50 * clamp(detail_hi + 0.5, 0.0, 1.0));
		}

		float op = (1.0 - exp(-raw_d * step_len * 1.18)) * occ;
		rgb += tau * op * col;
		tau *= (1.0 - op);
		if (tau < 0.025) break;
	}

	float alpha = 1.0 - tau;
	if (alpha <= 0.003) discard;
	float dither = (Grain(floor(gl_FragCoord.xy)) - 0.5) / 255.0;
	vec3 out_rgb = max(rgb + vec3_splat(dither * alpha), vec3_splat(0.0));
	gl_FragColor = coveredUnit(vec4(out_rgb, alpha), u_vfxCover.xy + v_texcoord0 * 1.5);

#else
#error Unsupported CHEM_FLUID_PASS value
#endif
}

#endif

