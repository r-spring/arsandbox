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
uniform vec2 normalizationRange;  // min/max used for scalar normalization
uniform vec2 outputSize;          // Destination texture size in pixels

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
		   R = water depth normalized
		   G/B = flow or momentum normalized around 0.5
		   A = 1 */
		float depth=normalizeScalar(raw.r);
		gl_FragColor=vec4(depth,raw.g*0.5+0.5,raw.b*0.5+0.5,1.0);
		}
	else
		{
		/* Unknown source: pass through a visible debug magenta. */
		gl_FragColor=vec4(1.0,0.0,1.0,1.0);
		}
	}
