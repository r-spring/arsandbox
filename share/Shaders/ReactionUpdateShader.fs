/***********************************************************************
ReactionUpdateShader.fs - One Gray-Scott reaction-diffusion substep.
Chemical U (substrate) feeds in everywhere; chemical V (activator) eats
U and diffuses more slowly; U + 2V -> 3V. The feed rate F and kill rate
k are piecewise-linearly interpolated across the terrain ELEVATION so
different height bands of the sandbox grow different pattern regimes.

State texture: R = U, G = V. Laplacian uses the classic 3x3 kernel
(0.2 cardinal, 0.05 diagonal, -1 center); diffusion rates Du=1, Dv=0.5;
dt = timeScale (1 = the standard stable step).

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).
***********************************************************************/

#extension GL_ARB_texture_rectangle : enable

uniform sampler2DRect reactionSampler; // Previous reaction state (R=U, G=V)
uniform sampler2DRect bathymetrySampler; // Terrain elevation (vertex-centered)
uniform float elevMin; // Bottom of the terrain elevation range
uniform float elevRangeInv; // 1 / (elevation range)
uniform vec3 feedRates; // F at low / mid / high elevation
uniform vec3 killRates; // k at low / mid / high elevation
uniform float timeScale; // Time step multiplier

void main()
	{
	vec2 p=gl_FragCoord.xy;

	/* Current chemicals and the 3x3 Laplacian: */
	vec2 uv=texture2DRect(reactionSampler,p).rg;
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

	/* One Gray-Scott step. Du/Dv below the classic 1.0/0.5 shrink the feature
	   size (wavelength ~ sqrt(Du)); the 2:1 ratio preserves the morphology: */
	const float Du=0.50;
	const float Dv=0.25;
	float u=uv.r;
	float v=uv.g;
	float uvv=u*v*v;
	float du=lap.r*Du-uvv+F*(1.0-u);
	float dv=lap.g*Dv+uvv-(F+k)*v;
	u=clamp(u+du*timeScale,0.0,1.0);
	v=clamp(v+dv*timeScale,0.0,1.0);

	gl_FragColor=vec4(u,v,0.0,0.0);
	}
