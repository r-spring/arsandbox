/***********************************************************************
SurfaceAddCrust - Shader fragment to add an additive, emissive
bioluminescent "sparkling crustaceans" (CrustField) glow to the base
color of a surface, sampled from the crust bloom state texture.

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).
***********************************************************************/

#extension GL_ARB_texture_rectangle : enable

/* Reuse the program-wide water-shader varying/uniform (declared and uploaded
   by SurfaceAddWaterColor in the same linked program; re-declaring them here
   identically is legal): */
varying vec2 waterTexCoord;        // Cell-centered water/crust texture coordinate
uniform float waterAnimationTime;  // Water/crust animation time in seconds

/* The one crust-specific uniform: */
uniform sampler2DRect crustSampler; // Crust bloom state (.r=bloom, .g=stability timer, .b=terrain EMA)

void addCrustColor(in vec2 fragCoord,inout vec4 baseColor)
	{
	/* Fetch the full bloom state at this fragment; bail out where there is no crust: */
	vec3 crustState=texture2DRect(crustSampler,waterTexCoord).rgb;
	float bloom=crustState.r;
	if(bloom<=0.002)
		return;

	/* ----------------------------------------------------------------
	   UPGRADE 1: GROWTH-FRONT GLOW
	   Sample bloom at 4 cardinal neighbors (±2 texels).  Where the
	   bloom changes rapidly across them the colony is at its advancing
	   edge — add a brighter rim glow there.  Total: 4 extra taps.
	   ---------------------------------------------------------------- */
	float bN=texture2DRect(crustSampler,waterTexCoord+vec2( 0.0, 2.0)).r;
	float bS=texture2DRect(crustSampler,waterTexCoord+vec2( 0.0,-2.0)).r;
	float bE=texture2DRect(crustSampler,waterTexCoord+vec2( 2.0, 0.0)).r;
	float bW=texture2DRect(crustSampler,waterTexCoord+vec2(-2.0, 0.0)).r;

	/* Finite-difference gradient magnitude (texel-space, divided by 4 to
	   keep in [0,1] when neighbors span the full 0..1 range): */
	vec2 grad=vec2((bE-bW)*0.5,(bN-bS)*0.5);
	float gradMag=length(grad);

	/* Edge glow: strong where gradient is large AND bloom is non-trivial.
	   smoothstep maps gradient 0.05..0.30 to 0..1 so faint slopes are
	   ignored and only sharp colony fronts light up. */
	float frontGlow=smoothstep(0.05,0.30,gradMag)*bloom;

	/* ----------------------------------------------------------------
	   UPGRADE 2: SPARKLE VARIETY
	   Three hash layers at different spatial scales and twinkle rates.
	   Layer A — coarse (matches old behavior, slower rate).
	   Layer B — medium (intermediate, mid rate).
	   Layer C — fine   (tight grain, fast flicker).
	   All purely analytical — no extra texture taps.
	   ---------------------------------------------------------------- */

	/* Layer A — coarse grid 1.5 cells, rate 3 Hz */
	vec2 cellA=floor(waterTexCoord*1.5);
	float hashA=fract(sin(dot(cellA,vec2(12.9898,78.233))+floor(waterAnimationTime*3.0))*43758.5453);
	float twinkleA=0.5+0.5*sin(waterAnimationTime*2.0+hashA*6.2831853);
	float sparkleA=mix(0.3,1.0,mix(hashA,twinkleA,0.5));

	/* Layer B — medium grid 3.5 cells, rate 5 Hz */
	vec2 cellB=floor(waterTexCoord*3.5);
	float hashB=fract(sin(dot(cellB,vec2(37.719,17.353))+floor(waterAnimationTime*5.0))*31415.9265);
	float twinkleB=0.5+0.5*sin(waterAnimationTime*3.7+hashB*6.2831853);
	float sparkleB=mix(0.2,1.0,mix(hashB,twinkleB,0.6));

	/* Layer C — fine grid 7.0 cells, rate 11 Hz */
	vec2 cellC=floor(waterTexCoord*7.0);
	float hashC=fract(sin(dot(cellC,vec2(54.3137,91.7271))+floor(waterAnimationTime*11.0))*27182.8183);
	float twinkleC=0.5+0.5*sin(waterAnimationTime*7.1+hashC*6.2831853);
	float sparkleC=mix(0.4,1.0,mix(hashC,twinkleC,0.4));

	/* Blend the three layers: coarse dominates, fine adds high-frequency
	   shimmer.  Weights sum to 1 so overall brightness is preserved. */
	float sparkle=sparkleA*0.50+sparkleB*0.30+sparkleC*0.20;

	/* ----------------------------------------------------------------
	   UPGRADE 3: COLOR LIFE
	   a) Per-cell hue variation: hash over a coarse tile mixes between
	      the base cyan-green and a warmer teal/aqua neighbor.
	   b) Timer tint: the G channel of crustSampler is the stability
	      timer (0=just grown, 1=mature).  Fresh colonies are slightly
	      brighter/whiter; mature ones settle to the base hue.
	   No extra texture taps (G channel comes from the center sample).
	   ---------------------------------------------------------------- */

	/* Base hue palette: cyan-green (A) and warmer teal/aqua (B). */
	vec3 colorA=vec3(0.1,1.0,0.75);
	vec3 colorB=vec3(0.05,0.85,0.95);

	/* Per-coarse-cell hue mix hash (static — no time term so hue is stable): */
	vec2 cellH=floor(waterTexCoord*2.0);
	float hashH=fract(sin(dot(cellH,vec2(23.1407,61.8033)))*13591.4093);
	vec3 crustColor=mix(colorA,colorB,hashH);

	/* Timer tint: stability timer 0..1 read from .g channel.
	   Very fresh crust (timer < 0.15) blends toward white for a brief
	   'bloom-in' flash; mature crust (timer > 0.6) is fully base-hued. */
	float timer=crustState.g;
	float freshness=1.0-smoothstep(0.0,0.15,timer);
	crustColor=mix(crustColor,vec3(1.0,1.0,1.0),freshness*0.45);

	/* ----------------------------------------------------------------
	   COMPOSITE
	   Base emissive layer (same overall brightness as before).
	   Growth-front rim adds a brighter crown at colony edges.
	   ---------------------------------------------------------------- */

	/* Additive base emission — bloom * layered sparkle, weight 0.8 as before: */
	baseColor.rgb+=crustColor*bloom*sparkle*0.8;

	/* Growth-front glow: extra bright rim at the advancing edge.
	   Slightly cooler/whiter than interior so the frontier 'burns' visibly. */
	vec3 frontColor=mix(crustColor,vec3(0.4,1.0,1.0),0.5);
	baseColor.rgb+=frontColor*frontGlow*sparkle*0.9;

	/* Keep the result displayable: */
	baseColor.rgb=min(baseColor.rgb,vec3(1.0));
	}
