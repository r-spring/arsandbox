/***********************************************************************
SurfaceAddReaction.fs - Shader fragment to composite the Gray-Scott
reaction-diffusion pattern onto the sandbox surface color. The activator
concentration V is read as "living tissue" growing out of the terrain:
the pattern DARKENS and TINTS the already-lit terrain color where it has
filled in (so it looks grown-in, not painted-over), and an emissive
edge/rim GLOW brightens the advancing growth front, where the pattern
gradient is steep. This reads clearly on top of any elevation colormap.

No time uniform is in scope in this fragment without breaking the frozen
surface-shader uniform lockstep, so there is no time pulse here — the
motion comes entirely from the reaction sim itself.

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).
***********************************************************************/

#extension GL_ARB_texture_rectangle : enable

/* Re-declaration of the water texture-coordinate varying shared with the
   water rendering code (same value, cell-centered sim-grid space): */
varying vec2 waterTexCoord;

uniform sampler2DRect reactionSampler; // Reaction state (R=U, G=V)

/* ---- Tunable palette (hot-reloads on the next app start; NO new uniforms) ----
   All three colors are multiplied against / added to the lit terrain color, so
   the pattern stays tied to whatever colormap is underneath it. */
const vec3  tissueTint   =vec3(0.30,0.10,0.42); // Deep plum the filled tissue tints the terrain toward
const vec3  coreShadow   =vec3(0.05,0.02,0.09); // Near-black core the densest tissue sinks toward (depth/relief)
const vec3  rimGlow      =vec3(0.55,0.35,0.95); // Emissive lavender the growth-front edge glows with
const float glowStrength =1.6;                  // Overall brightness of the emissive rim/edge glow
const float fillStrength  =0.80;                // How strongly filled tissue tints/darkens the terrain (0..1)

void addReactionColor(in vec2 fragCoord,inout vec4 baseColor)
	{
	/* Activator concentration V at this fragment, plus its 4 cardinal
	   neighbors (one sim-cell away in cell-centered rect space) so we can
	   measure the local gradient — the growth FRONT, where the pattern is
	   still advancing, has the steepest gradient and gets the brightest glow: */
	float v =texture2DRect(reactionSampler,waterTexCoord).g;
	float vN=texture2DRect(reactionSampler,waterTexCoord+vec2( 0.0, 1.0)).g;
	float vS=texture2DRect(reactionSampler,waterTexCoord+vec2( 0.0,-1.0)).g;
	float vE=texture2DRect(reactionSampler,waterTexCoord+vec2( 1.0, 0.0)).g;
	float vW=texture2DRect(reactionSampler,waterTexCoord+vec2(-1.0, 0.0)).g;

	/* Central-difference gradient magnitude of V (the edge strength): */
	float gx=vE-vW;
	float gy=vN-vS;
	float edge=sqrt(gx*gx+gy*gy);

	/* Fill mask: how "grown-in" this cell is. Two soft bands so the interior
	   reads as tissue with a denser, darker CORE toward the center of a blob: */
	float fill=smoothstep(0.12,0.30,v);        // Any established tissue
	float core=smoothstep(0.30,0.55,v);        // Dense center of a blob

	/* Grow the tissue OUT OF the terrain: tint the lit terrain color toward the
	   plum tissue tint, then sink the dense core toward near-black for relief.
	   This darkens/tints baseColor instead of overwriting it with a flat plum,
	   so the colormap underneath still shows through the growth: */
	baseColor.rgb=mix(baseColor.rgb,baseColor.rgb*tissueTint*2.0,fill*fillStrength);
	baseColor.rgb=mix(baseColor.rgb,coreShadow,core*0.55*fillStrength);

	/* Emissive rim/edge glow on the advancing front. Scaled by how much tissue
	   is actually present (fill) so bare terrain never glows, and clamped so a
	   very steep edge can't blow out to pure white: */
	float rim=clamp(edge*glowStrength,0.0,1.0)*(0.35+0.65*fill);
	baseColor.rgb+=rimGlow*rim;
	}
