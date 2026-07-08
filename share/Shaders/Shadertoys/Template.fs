/***********************************************************************
Template.fs - ShadertoyAdapter shader template.

This file is intentionally pure Shadertoy-style code: it defines mainImage
and assumes the adapter provides iResolution, iTime, iMouse, and channels.

Do not add a main() function here. The adapter wraps this file.

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).
***********************************************************************/

vec3 palette(float t)
	{
	/* Small cosine palette, useful for testing time and UVs. */
	return 0.5 + 0.5 * cos(6.2831853 * (vec3(0.0,0.33,0.67) + t));
	}

void mainImage(out vec4 fragColor, in vec2 fragCoord)
	{
	vec2 uv = fragCoord.xy / iResolution.xy;

	/* Center around zero and correct aspect ratio, matching common Shadertoy
	   conventions. */
	vec2 p = (2.0 * fragCoord.xy - iResolution.xy) / iResolution.y;

	/* iMouse.xy is in pixels. When no pointer is active, v1 can set it to the
	   center of the render target. */
	vec2 mouseUv = iMouse.xy / max(iResolution.xy, vec2(1.0));

	/* iChannel1 is configured as bathymetry by default in the suggested cfg.
	   Since the adapter bridge texture is sampler2D, use normalized UVs. */
	float terrain = texture2D(iChannel1, uv).r;

	float rings = sin(18.0 * length(p - (mouseUv * 2.0 - 1.0)) - iTime * 4.0);
	float field = 0.5 + 0.5 * rings;

	vec3 col = palette(field * 0.35 + terrain * 0.65 + iTime * 0.03);

	/* Darken low-intensity regions so screen/additive composite leaves terrain
	   readable. */
	col *= smoothstep(0.15, 1.0, field);

	fragColor = vec4(col, 1.0);
	}
