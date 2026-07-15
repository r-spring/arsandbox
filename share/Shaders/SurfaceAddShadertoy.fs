/***********************************************************************
SurfaceAddShadertoy.fs - Shader fragment to composite the current
ShadertoyAdapter output texture onto the sandbox surface color.

The toy texture is normalized sampler2D. waterTexCoord is in water-grid
texel coordinates, so divide by shadertoyWaterGridSize to get UV.

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).
***********************************************************************/

#extension GL_ARB_texture_rectangle : enable

varying vec2 waterTexCoord;

uniform sampler2D shadertoySampler;
uniform vec2 shadertoyWaterGridSize;  // Usually water grid size in cells
uniform float shadertoyOpacity;       // 0..1
uniform int shadertoyBlendMode;       // Matches ShadertoyAdapter::BlendMode
uniform vec4 shadertoyMaskParams;     // Optional terrain/depth masking

vec3 screenBlend(vec3 base,vec3 layer)
	{
	return 1.0-(1.0-base)*(1.0-layer);
	}

void addShadertoyColor(in vec2 fragCoord,inout vec4 baseColor)
	{
	/* Convert cell-centered water texture coordinates into normalized UVs.
	   Clamp here so the toy does not wrap at sandbox edges unless desired. */
	vec2 uv=clamp(waterTexCoord/shadertoyWaterGridSize,vec2(0.0),vec2(1.0));

	vec3 toy=texture2D(shadertoySampler,uv).rgb;

	/* Optional: make black mostly transparent for emissive Shadertoys.
	   This keeps dark background areas from muddying the terrain. */
	float luminance=dot(toy,vec3(0.2126,0.7152,0.0722));
	float alpha=shadertoyOpacity*smoothstep(0.02,0.20,luminance);

	/* Keep shadertoyMaskParams active for the frozen integration contract.
	   Default low/high values of 0/1 leave alpha unchanged. */
	float maskRange=clamp(shadertoyMaskParams.y-shadertoyMaskParams.x,0.0,1.0);
	alpha*=maskRange;

	if(shadertoyBlendMode==0)
		{
		/* Additive: best for glowing fractals, shock energy, portals. */
		baseColor.rgb+=toy*alpha;
		}
	else if(shadertoyBlendMode==1)
		{
		/* Screen: lightens terrain without blowing it out as quickly. */
		baseColor.rgb=mix(baseColor.rgb,screenBlend(baseColor.rgb,toy),alpha);
		}
	else if(shadertoyBlendMode==2)
		{
		/* Mix: direct color replacement. Useful for full-surface toy mode. */
		baseColor.rgb=mix(baseColor.rgb,toy,alpha);
		}
	else if(shadertoyBlendMode==3)
		{
		/* Multiply: rare, but nice for contour-like shadow patterns. */
		baseColor.rgb=mix(baseColor.rgb,baseColor.rgb*toy,alpha);
		}
	else if(shadertoyBlendMode==5)
		{
		/* Soft light: the toy relights and tints the terrain instead of
		   replacing it, so the colormap below stays readable. Tone-map
		   first so overbright toy cores cannot clip the surface to white
		   (pegtop soft-light: tm=0.5 leaves the surface untouched). */
		vec3 tm=toy/(1.0+luminance);
		vec3 soft=(vec3(1.0)-2.0*tm)*baseColor.rgb*baseColor.rgb+2.0*tm*baseColor.rgb;
		baseColor.rgb=mix(baseColor.rgb,soft,alpha);
		}
	else
		{
		/* Portal/default fallback. Treat bright toy areas as windows. */
		float portal=smoothstep(0.25,0.65,luminance);
		baseColor.rgb=mix(baseColor.rgb,toy,alpha*portal);
		}
	}
