/***********************************************************************
SurfaceAddReaction.fs - Shader fragment to composite the Gray-Scott
reaction-diffusion pattern onto the sandbox surface color. The activator
concentration V is read as "living tissue" growing out of the terrain.
Instead of one flat tint, the tissue colour comes from an Inigo-Quilez
cosine palette driven by the local density and the growth-front gradient,
so the pattern shows a living spectrum; it is still tinted INTO the lit
terrain colour (so it looks grown-in, not painted-over), and an emissive
edge/rim GLOW brightens the advancing growth front where the pattern
gradient is steep.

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
   An IQ cosine palette  col(t) = base + amp*cos(2pi*(freq*t + phase))  gives the
   tissue a spectrum of colour as a function of density; the terrain colormap
   underneath still shows through the grown-in tint. */
const vec3  palBase    =vec3(0.50,0.45,0.60); // Palette midpoint (overall cast)
const vec3  palAmp     =vec3(0.45,0.42,0.45); // Palette swing (colour richness)
const vec3  palFreq    =vec3(1.00,0.95,0.85); // Cycles per unit t, per channel (hue spread)
const vec3  palPhase   =vec3(0.15,0.35,0.62); // Per-channel phase (where the hues land)
const float hueByEdge  =0.60;                 // Extra hue shift on the advancing front
const float rimHue     =0.35;                 // Hue offset of the emissive rim vs the body
const float glowStrength=1.7;                 // Brightness of the emissive rim/edge glow
const float fillStrength =0.85;               // How strongly tissue colours the terrain (0..1)
const float vividness    =0.45;               // 0 = fully grown-in tint, 1 = vivid overlay

vec3 rdPalette(float t)
	{
	return palBase+palAmp*cos(6.28318530718*(palFreq*t+palPhase));
	}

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

	/* Fill mask: how "grown-in" this cell is, with a denser CORE band: */
	float fill=smoothstep(0.12,0.30,v);        // Any established tissue
	float core=smoothstep(0.30,0.55,v);        // Dense center of a blob
	float dens=clamp(v*1.8,0.0,1.0);           // Normalised tissue density

	/* Tissue colour from the palette: hue advances with density and shifts on
	   the growth front, so a filled blob reads as a graded, iridescent body: */
	float t=0.10+0.75*dens+hueByEdge*edge;
	vec3 body  =rdPalette(t);
	vec3 rimCol=rdPalette(t+rimHue);

	/* Grow the tissue OUT of the terrain: mostly a grown-in tint (so terrain
	   relief still shows through), partly a vivid overlay so the colours read: */
	vec3 tinted=mix(baseColor.rgb*body*1.7,body,vividness);
	baseColor.rgb=mix(baseColor.rgb,tinted,fill*fillStrength);
	/* Sink the dense core toward its own darker hue for relief: */
	baseColor.rgb=mix(baseColor.rgb,body*0.25,core*0.35*fillStrength);

	/* Emissive rim/edge glow on the advancing front. Scaled by how much tissue
	   is present (fill) so bare terrain never glows, and clamped so a very steep
	   edge can't blow out to pure white: */
	float rim=clamp(edge*glowStrength,0.0,1.0)*(0.35+0.65*fill);
	baseColor.rgb+=rimCol*rim;
	}
