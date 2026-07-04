/***********************************************************************
SurfaceAddReaction.fs - Shader fragment to composite the Gray-Scott
reaction-diffusion pattern onto the sandbox surface color. The activator
concentration V paints an organic two-tone pattern: a bright rim at the
pattern edge and a dark fill inside, which reads clearly on top of any
elevation colormap.

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).
***********************************************************************/

#extension GL_ARB_texture_rectangle : enable

/* Re-declaration of the water texture-coordinate varying shared with the
   water rendering code (same value, cell-centered sim-grid space): */
varying vec2 waterTexCoord;

uniform sampler2DRect reactionSampler; // Reaction state (R=U, G=V)

void addReactionColor(in vec2 fragCoord,inout vec4 baseColor)
	{
	/* Activator concentration at this fragment: */
	float v=texture2DRect(reactionSampler,waterTexCoord).g;

	/* Two-tone organic look: dark plum fill inside the pattern, with a
	   brighter rim right at the pattern boundary (TUNE colors here; the
	   file hot-reloads on the next app start): */
	float fill=smoothstep(0.14,0.30,v);
	float rim=smoothstep(0.05,0.14,v)-fill;
	baseColor.rgb=mix(baseColor.rgb,vec3(0.12,0.05,0.16),fill*0.85);
	baseColor.rgb+=vec3(0.35,0.20,0.45)*rim;
	}
