/***********************************************************************
ReactionUpdateShader.fs - One Gray-Scott reaction-diffusion substep.
Chemical U (substrate) feeds in everywhere; chemical V (activator) eats
U and diffuses more slowly; U + 2V -> 3V. The feed rate F and kill rate
k are piecewise-linearly interpolated across the terrain ELEVATION so
different height bands of the sandbox grow different pattern regimes.

State texture: R = U, G = V, B = recent-water recovery memory. Laplacian uses
the classic 3x3 kernel (0.2 cardinal, 0.05 diagonal, -1 center); diffusion
rates Du=0.25, Dv=0.125 for patterns about 30% smaller than the earlier
Du=0.5/Dv=0.25 preset; dt = timeScale (1 = the standard stable step).

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).
***********************************************************************/

#extension GL_ARB_texture_rectangle : enable

uniform sampler2DRect reactionSampler; // Previous reaction state (R=U, G=V)
uniform sampler2DRect bathymetrySampler; // Terrain elevation (vertex-centered)
uniform sampler2DRect quantitySampler; // Cell-centered water state; .r = water surface elevation
uniform vec4 squidTarget; // xy = squid target in grid cells, z = worm width, w = growth strength
uniform vec4 squidWorm; // xy = land anchor in grid cells, zw = moving worm tip
uniform vec3 wormElevations; // x = land source threshold, y = 10% kill, z = 100% kill
uniform float elevMin; // Bottom of the terrain elevation range
uniform float elevRangeInv; // 1 / (elevation range)
uniform vec3 feedRates; // F at low / mid / high elevation
uniform vec3 killRates; // k at low / mid / high elevation
uniform float timeScale; // Time step multiplier
uniform sampler2DRect physarumSampler; // Optional Physarum state (R=trail density)
uniform vec2 physarumScale; // Physarum grid size / reaction grid size
uniform float trailFeed; // Signed feed-rate contribution from trail density
uniform float trailGraze; // Activator grazing rate from trail density

float rdHash(vec2 p)
	{
	return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453123);
	}

float rdNoise(vec2 p)
	{
	vec2 i=floor(p);
	vec2 f=fract(p);
	f=f*f*(3.0-2.0*f);
	float a=rdHash(i);
	float b=rdHash(i+vec2(1.0,0.0));
	float c=rdHash(i+vec2(0.0,1.0));
	float d=rdHash(i+vec2(1.0,1.0));
	return mix(mix(a,b,f.x),mix(c,d,f.x),f.y);
	}

vec2 rdCurveDistance(vec2 p,vec2 a,vec2 c,vec2 b)
	{
	vec2 prev=a;
	float best=1.0e20;
	float bestT=0.0;
	for(int i=1;i<=8;++i)
		{
		float t=float(i)/8.0;
		float mt=1.0-t;
		vec2 q=mt*mt*a+2.0*mt*t*c+t*t*b;
		vec2 ba=q-prev;
		float ba2=max(dot(ba,ba),1.0e-4);
		vec2 pa=p-prev;
		float h=clamp(dot(pa,ba)/ba2,0.0,1.0);
		float d=length(pa-ba*h);
		if(d<best)
			{
			best=d;
			bestT=(float(i-1)+h)/8.0;
			}
		prev=q;
		}
	return vec2(best,bestT);
	}

void main()
	{
	vec2 p=gl_FragCoord.xy;

	/* Current chemicals, dry-recovery memory, and the 3x3 Laplacian: */
	vec4 prev=texture2DRect(reactionSampler,p);
	vec2 uv=prev.rg;
	float wetRecovery=prev.b;
	vec2 lap=texture2DRect(reactionSampler,vec2(p.x-1.0,p.y)).rg*0.2
	        +texture2DRect(reactionSampler,vec2(p.x+1.0,p.y)).rg*0.2
	        +texture2DRect(reactionSampler,vec2(p.x,p.y-1.0)).rg*0.2
	        +texture2DRect(reactionSampler,vec2(p.x,p.y+1.0)).rg*0.2
	        +texture2DRect(reactionSampler,vec2(p.x-1.0,p.y-1.0)).rg*0.05
	        +texture2DRect(reactionSampler,vec2(p.x+1.0,p.y-1.0)).rg*0.05
	        +texture2DRect(reactionSampler,vec2(p.x-1.0,p.y+1.0)).rg*0.05
	        +texture2DRect(reactionSampler,vec2(p.x+1.0,p.y+1.0)).rg*0.05
	        -uv;

	/* Terrain elevation at the cell center (vertex-centered grid, 4-tap): */
	float b=(texture2DRect(bathymetrySampler,vec2(p.x-1.0,p.y-1.0)).r
	        +texture2DRect(bathymetrySampler,vec2(p.x,p.y-1.0)).r
	        +texture2DRect(bathymetrySampler,vec2(p.x-1.0,p.y)).r
	        +texture2DRect(bathymetrySampler,p).r)*0.25;
	float t=clamp((b-elevMin)*elevRangeInv,0.0,1.0);
	float waterDepth=max(texture2DRect(quantitySampler,p).r-b,0.0);
	float wet=smoothstep(1.0e-5,5.0e-4,waterDepth);

	/* Height-coupled Gray-Scott parameters (low -> mid -> high anchors): */
	float F,k;
	if(t<0.5)
		{
		float s=t*2.0;
		F=mix(feedRates.x,feedRates.y,s);
		k=mix(killRates.x,killRates.y,s);
		}
	else
		{
		float s=(t-0.5)*2.0;
		F=mix(feedRates.y,feedRates.z,s);
		k=mix(killRates.y,killRates.z,s);
		}

	/* Terrain morphology bands. The thresholds are derived from the uploaded
	   +1/+3/-9cm elevations, so the bands stay in real sandbox centimeters:
	   just above land = spots/lace, mid slopes = brain/fingerprint folds,
	   upper slopes = coral branching, crests = broken coral. The variation is
	   stable spatial texture, not frame-random chaos. */
	float cmScale=max((wormElevations.y-wormElevations.z)/12.0,1.0e-6);
	float relLandCm=(b-wormElevations.x)/cmScale;
	float landActive=smoothstep(0.0,1.0,relLandCm);
	float shoreBand=smoothstep(-0.5,1.0,relLandCm)*(1.0-smoothstep(3.0,5.0,relLandCm));
	float brainBand=smoothstep(2.0,4.0,relLandCm)*(1.0-smoothstep(7.5,9.5,relLandCm));
	float coralBand=smoothstep(6.5,8.5,relLandCm)*(1.0-smoothstep(11.5,13.0,relLandCm));
	float crestBand=smoothstep(10.5,12.5,relLandCm);
	vec2 morph=vec2(F,k);
	morph=mix(morph,vec2(0.0370,0.0610),0.70*shoreBand);
	morph=mix(morph,vec2(0.0300,0.0565),0.92*brainBand);
	morph=mix(morph,vec2(0.0540,0.0620),0.92*coralBand);
	morph=mix(morph,vec2(0.0460,0.0660),0.72*crestBand);
	float coarse=rdNoise(p*0.035+vec2(19.0,7.0))*2.0-1.0;
	float fine=rdNoise(p*0.115+vec2(83.0,41.0))*2.0-1.0;
	float variationGate=landActive*(0.35+0.65*max(brainBand,coralBand));
	morph.x+=variationGate*(0.0035*coarse+0.0015*fine);
	morph.y+=variationGate*(-0.0020*coarse+0.0010*fine);
	F=clamp(mix(F,morph.x,0.92*landActive),0.0,0.140);
	k=clamp(mix(k,morph.y,0.92*landActive),0.0,0.130);

	/* Progressive deep kill: 10% extra suppression at +3cm, ramping to full
	   suppression at -9cm. Above +3cm the terrain morphology bands remain in
	   charge. The exact elevations are uploaded in world units by Sandbox.cpp. */
	float killSpan=max(wormElevations.y-wormElevations.z,1.0e-6);
	float deepDepth=clamp((wormElevations.y-b)/killSpan,0.0,1.0);
	float deepKill=step(b,wormElevations.y)*mix(0.10,1.0,smoothstep(0.0,1.0,deepDepth));
	float deepSurvival=1.0-deepKill;
	F=mix(F,0.0025,deepKill);
	k=mix(k,0.1250,deepKill);

	/* Land-anchored squid worm: a squid only boosts growth inside a narrow
	   curved source-to-tip corridor. The curve makes the tendril feel organic
	   without turning it back into a circular cluster. */
	vec2 anchor=squidWorm.xy;
	vec2 tip=squidWorm.zw;
	vec2 seg=tip-anchor;
	float segLen=length(seg);
	float wormWidth=max(squidTarget.z,1.0);
	vec2 perp=vec2(-seg.y,seg.x)/max(segLen,1.0e-4);
	float curveSign=mix(-1.0,1.0,step(0.5,rdNoise(anchor*0.047+squidTarget.xy*0.031)));
	float curveVar=0.45+0.55*rdNoise(anchor*0.091+tip*0.037+vec2(11.0,23.0));
	vec2 control=(anchor+tip)*0.5+perp*curveSign*min(segLen*0.28,wormWidth*9.0)*curveVar;
	vec2 curveInfo=rdCurveDistance(p,anchor,control,tip);
	float lineDist=curveInfo.x;
	float h=curveInfo.y;
	float corridor=1.0-smoothstep(wormWidth*0.30,wormWidth,lineDist);
	float head=1.0-smoothstep(wormWidth*0.25,wormWidth*1.25,distance(p,tip));
	float landSource=smoothstep(wormElevations.x-0.50,wormElevations.x+0.50,b)
	                 *(1.0-smoothstep(wormWidth*0.40,wormWidth*1.80,distance(p,anchor)));
	float pathTaper=smoothstep(0.0,0.12,h);
	float wormActive=step(1.0e-3,segLen)*squidTarget.w*(1.0-wet);
	float squidNear=1.0-smoothstep(wormWidth*1.2,wormWidth*6.0,distance(p,squidTarget.xy));
	float growthBoost=1.0+0.55*h+0.85*squidNear;
	float squidGrowth=clamp(wormActive*max(max(0.72*corridor*pathTaper,head),landSource)*growthBoost,0.0,1.65);
	F=clamp(F+0.0400*squidGrowth,0.0,0.140);
	k=clamp(k-0.0800*squidGrowth,0.0,0.130);

	/* Optional Physarum feedback. Zero weights intentionally bypass the
	   sample/modification path so the default shader math is unchanged. */
	float trail=0.0;
	if(trailFeed!=0.0||trailGraze!=0.0)
		{
		trail=max(texture2DRect(physarumSampler,p*physarumScale).r,0.0);
		F+=trailFeed*trail;
		}

	/* One Gray-Scott step. Du/Dv are about half of the previous 0.50/0.25
	   values, making wavelength ~sqrt(0.5) or about 30% smaller while keeping
	   the 2:1 ratio that preserves morphology: */
	const float Du=0.25;
	const float Dv=0.125;
	float u=uv.r;
	float v=uv.g;
	float uvv=u*v*v;
	float du=lap.r*Du-uvv+F*(1.0-u);
	float dv=lap.g*Dv+uvv-(F+k)*v;
	u=clamp(u+du*timeScale,0.0,1.0);
	v=clamp(v+dv*timeScale,0.0,1.0);
	float activeFade=clamp(deepSurvival+1.15*squidGrowth,0.0,1.0);
	u=mix(1.0,u,activeFade);
	v*=activeFade;

	float wormSeed=max(0.16*squidGrowth*head,0.045*squidGrowth*corridor*pathTaper);
	v=max(v,wormSeed);
	u=min(u,1.0-v*0.5);

	/* Dry recovery: water is still a 100% kill while present, but cells that
	   were recently wet get sparse activator pulses after drying so patterns can
	   re-establish instead of leaving a permanent blank scar. The deep-kill
	   survival keeps the -9cm and lower basin dead unless the squid corridor is
	   actively boosting it. */
	float dryRecovery=wetRecovery*(1.0-wet)*activeFade;
	float recoveryNoise=rdNoise(p*0.21+vec2(73.0,t*29.0));
	float recoverySeed=0.20*dryRecovery*smoothstep(0.82,0.98,recoveryNoise);
	v=max(v,recoverySeed);
	u=min(u,1.0-v*0.5);

	v=max(v-trailGraze*trail*v,0.0);
	u=mix(u,1.0,wet);
	v*=1.0-wet;
	float nextWetRecovery=max(wet,wetRecovery*0.9985);

	gl_FragColor=vec4(u,v,nextWetRecovery,0.0);
	}
