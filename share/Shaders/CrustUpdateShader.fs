/***********************************************************************
CrustUpdateShader - Fragment shader for the "sparkling crustaceans"
(CrustField) overlay. Grows a bioluminescent crust bloom on the sandbox
terrain wherever the surface sits within a configured elevation band and
stays undisturbed long enough, and knocks the bloom back wherever the
terrain is actively being reshaped.

State packing (one texel per cell):
  R = bloom density [0,1], G = stability timer [0,1] (normalized),
  B = bathymetry EMA (world units, for disturbance detection), A = unused.

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).
***********************************************************************/

#extension GL_ARB_texture_rectangle : enable

uniform sampler2DRect crustSampler;      // Previous crust state (R=bloom,G=timer,B=ema,A=0)
uniform sampler2DRect bathymetrySampler; // Vertex-centered terrain elevation grid (size-1)
uniform sampler2DRect quantitySampler;   // Cell-centered water state; .r = water surface elevation w
uniform float frameTime;                 // Real elapsed time this substep, in seconds
uniform float bloomTime;                 // Seconds of undisturbed terrain needed for a full bloom
uniform float disturbThreshold;          // Terrain change (world units) that knocks the bloom back
uniform float emaAlpha;                  // Blend factor for the terrain-disturbance baseline EMA
uniform float bandCenter;                // Elevation (world units) at the center of the bloom band
uniform float bandHalfWidth;             // Half-width of the bloom band (world units)
uniform sampler2DRect physarumSampler;   // Slime trail state (.r = density)
uniform float slimeSuppress;             // Strength of slime->crust suppression (0 = off)

void main()
	{
	vec2 p=gl_FragCoord.xy;

	/* Previous state: */
	vec4 prev=texture2DRect(crustSampler,p);
	float bloom=prev.r;
	float timer=prev.g;
	float ema=prev.b;

	/* Terrain elevation at this cell center = average of the 4 surrounding vertex samples
	   (bathymetry is vertex-centered / size-1, so rectangle CLAMP handles borders): */
	float b=(texture2DRect(bathymetrySampler,vec2(p.x-1.0,p.y-1.0)).r
	        +texture2DRect(bathymetrySampler,vec2(p.x    ,p.y-1.0)).r
	        +texture2DRect(bathymetrySampler,vec2(p.x-1.0,p.y    )).r
	        +texture2DRect(bathymetrySampler,vec2(p.x    ,p.y    )).r)*0.25;

	/* Disturbance is measured against the OLD baseline; then the baseline is advanced: */
	float disturbance=abs(b-ema);
	float newEma=mix(ema,b,emaAlpha);

	/* Guard the band half-width so a degenerate (zero) band cannot divide by zero: */
	float halfWidth=max(bandHalfWidth,1.0e-4);

	/* 1 inside the elevation band, fading to 0 at the band edge: */
	float bandGate=1.0-smoothstep(halfWidth*0.75,halfWidth,abs(b-bandCenter));

	/* Rate at which the stability timer accrues (undisturbed) toward a full bloom: */
	float rate=frameTime/max(bloomTime,0.001);
	float slime=texture2DRect(physarumSampler,p).r;
	float slimeInhibit=clamp(slimeSuppress*slime,0.0,1.0);

	if(disturbance>disturbThreshold)
		{
		/* Terrain is being reshaped here: reset the timer and knock the bloom back: */
		timer=0.0;
		bloom=bloom*0.5;
		}
	else
		{
		/* Undisturbed: accrue the stability timer in real seconds: */
		timer=min(timer+rate,1.0);
		}

	/* Target bloom: only where we are inside the band and the timer has matured: */
	float target=bandGate*smoothstep(0.25,1.0,timer)*(1.0-slimeInhibit);

	/* Relax the bloom toward its target at roughly the bloom-time rate: */
	bloom+=(target-bloom)*min(rate,1.0);
	bloom-=bloom*slimeInhibit*min(rate,1.0);
	timer=min(timer,1.0-slimeInhibit);

	/* Keep bloom and timer in a sane range: */
	bloom=clamp(bloom,0.0,1.0);
	timer=clamp(timer,0.0,1.0);

	gl_FragColor=vec4(bloom,timer,newEma,0.0);
	}
