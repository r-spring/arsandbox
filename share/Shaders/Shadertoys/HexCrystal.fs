/***********************************************************************
HexCrystal.fs - AR-Sandbox toy shader (2026-07-09)

Analytic hexagonal lattice tinted per-cell by the real terrain: cells
shimmer by altitude band, and the lattice edges ignite where the sand
is steep, so ridgelines and dig walls read as glowing crystal seams.

Technique: analytic hex-grid SDF (after Inigo Quilez's hexagon distance
article; original implementation for AR-Sandbox).
Channels: iChannel0 = noise (unused), iChannel1 = elevation (.r, 0..1).
Mostly-dark output by design for the luminance-keyed composite.
***********************************************************************/

float hash21(vec2 p)
	{
	p=fract(p*vec2(234.34,435.345));
	p+=dot(p,p+34.23);
	return fract(p.x*p.y);
	}

float hexDist(vec2 p)
	{
	p=abs(p);
	return max(dot(p,vec2(0.8660254,0.5)),p.y);
	}

/* Returns: xy = offset within the cell, zw = the cell's center point. */
vec4 hexCell(vec2 p)
	{
	vec2 s=vec2(1.7320508,1.0);
	vec2 a=mod(p,s)-s*0.5;
	vec2 b=mod(p-s*0.5,s)-s*0.5;
	vec2 gv=(dot(a,a)<dot(b,b))?a:b;
	return vec4(gv,p-gv);
	}

vec3 palette(float t)
	{
	return 0.5+0.5*cos(6.2831853*(t+vec3(0.15,0.45,0.75)));
	}

void mainImage(out vec4 fragColor,in vec2 fragCoord)
	{
	vec2 p=(2.0*fragCoord.xy-iResolution.xy)/iResolution.y;

	float scale=7.0;
	vec4 h=hexCell(p*scale);
	float d=hexDist(h.xy);

	/* Recover the screen UV of this cell's CENTER so the whole cell
	   samples one elevation value (crisp per-cell tinting). */
	vec2 cuv=(h.zw/scale*iResolution.y+iResolution.xy)*0.5/iResolution.xy;
	cuv=clamp(cuv,vec2(0.0),vec2(1.0));
	float e=texture2D(iChannel1,cuv).r;

	/* Cell-scale slope: neighbor taps around the cell center. */
	vec2 px=vec2(12.0)/iResolution.xy;
	float ex=texture2D(iChannel1,cuv+vec2(px.x,0.0)).r-texture2D(iChannel1,cuv-vec2(px.x,0.0)).r;
	float ey=texture2D(iChannel1,cuv+vec2(0.0,px.y)).r-texture2D(iChannel1,cuv-vec2(0.0,px.y)).r;
	float slope=clamp(length(vec2(ex,ey))*90.0,0.0,1.0);

	/* Altitude shimmer: banded elevation phase, gently pulsing. */
	float phase=e*36.0+hash21(h.zw)*0.35;
	float shimmer=0.35+0.65*pow(0.5+0.5*sin(6.2831853*phase+iTime*1.2),3.0);

	float edgeGlow=smoothstep(0.34,0.5,d);
	vec3 cellCol=palette(e*4.0+iTime*0.015)*shimmer*0.35;
	vec3 edgeCol=mix(vec3(0.05,0.25,0.5),vec3(0.4,1.0,1.0),slope);

	vec3 col=cellCol+edgeCol*edgeGlow*(0.15+1.6*slope);

	fragColor=vec4(col,1.0);
	}
