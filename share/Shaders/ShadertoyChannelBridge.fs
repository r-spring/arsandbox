/***********************************************************************
ShadertoyChannelBridge.fs - Shader fragment to convert one sandbox
rectangle texture into a normalized GL_TEXTURE_2D channel for Shadertoy
code.

sourceKind selects how to pack the output color. Shadertoy shaders expect
sampler2D and normalized UVs, while AR-Sandbox water/bathymetry textures
are usually sampler2DRect and texel UVs.

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).
***********************************************************************/

#extension GL_ARB_texture_rectangle : enable

uniform sampler2DRect sourceRectSampler;
uniform vec2 sourceSize;          // Rectangle texture size in texels
uniform int sourceKind;           // 0=bathymetry, 1=water quantity, etc.
uniform vec2 normalizationRange;  // kind 0: min/max elevation; kind 1: x=flow scale, y=max depth
uniform vec2 outputSize;          // Destination texture size in pixels
uniform sampler2DRect bathymetryRectSampler;

float normalizeScalar(float v)
	{
	float denom=max(normalizationRange.y-normalizationRange.x,0.0001);
	return clamp((v-normalizationRange.x)/denom,0.0,1.0);
	}

void main()
	{
	/* gl_FragCoord is in output texture pixels. Convert to normalized UV,
	   then to source rectangle texel coordinates. */
	vec2 uv=gl_FragCoord.xy/outputSize;
	vec2 src=uv*sourceSize;

	vec4 raw=texture2DRect(sourceRectSampler,src);

	if(sourceKind==0)
		{
		/* Bathymetry/elevation channel.
		   Pack normalized height in RGB so toy authors can preview it easily. */
		float h=normalizeScalar(raw.r);
		gl_FragColor=vec4(h,h,h,1.0);
		}
	else if(sourceKind==1)
		{
		/* Water quantity channel.
		   source.r = water surface height w, source.gb = partial discharges hu,hv.
		   R = water depth normalized by normalizationRange.y
		   G/B = flow normalized by normalizationRange.x and centered around 0.5
		   A = 1 */
		float bathymetry=texture2DRect(bathymetryRectSampler,src-vec2(0.5,0.5)).r;
		float maxDepth=max(normalizationRange.y,0.0001);
		float flowScale=max(abs(normalizationRange.x),0.0001);
		float depth=clamp((raw.r-bathymetry)/maxDepth,0.0,1.0);
		vec2 flow=clamp(raw.gb*0.5/flowScale+vec2(0.5,0.5),vec2(0.0,0.0),vec2(1.0,1.0));
		gl_FragColor=vec4(depth,flow,1.0);
		}
	else
		{
		/* Unknown source: pass through a visible debug magenta. */
		gl_FragColor=vec4(1.0,0.0,1.0,1.0);
		}
	}
