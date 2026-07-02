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
uniform sampler2DRect crustSampler; // Crust bloom state (.r = bloom density)

void addCrustColor(in vec2 fragCoord,inout vec4 baseColor)
	{
	/* Fetch the bloom density at this fragment; bail out where there is no crust: */
	float bloom=texture2DRect(crustSampler,waterTexCoord).r;
	if(bloom<=0.002)
		return;

	/* Cheap self-contained animated sparkle (does NOT depend on the water shader's
	   simplex noise). A hashed twinkle over a coarse grid, advanced in time, blended
	   with a smooth term and mapped to [0.3,1.0] so the crust always emits something: */
	vec2 cell=floor(waterTexCoord*1.5);
	float hash=fract(sin(dot(cell,vec2(12.9898,78.233))+floor(waterAnimationTime*3.0))*43758.5453);
	float smoothTwinkle=0.5+0.5*sin(waterAnimationTime*2.0+hash*6.2831853);
	float sparkle=mix(0.3,1.0,mix(hash,smoothTwinkle,0.5));

	/* Cyan-green bioluminescent emissive color, added on top of the surface: */
	vec3 crustColor=vec3(0.1,1.0,0.75);
	baseColor.rgb+=crustColor*bloom*sparkle*0.8;

	/* Keep the result displayable: */
	baseColor.rgb=min(baseColor.rgb,vec3(1.0));
	}
