/***********************************************************************
SurfaceAddPhysarum.fs - Shader fragment to composite the Physarum
living-network overlay onto the sandbox surface color. State texture:
R=trail density, G=network age (0=young/growing tip, 1=settled/mature
backbone). The trail is shaded as a raised 3D tube: a surface normal is
derived from the density gradient and lit directionally, so the network reads
as rounded, glossy veins with depth. Two-tone by shape: the rounded crown of
every tube reads bright chartreuse and the steep flanks fall to deep violet
(normal.z drives the split, so BOTH colours are visible on every vein no
matter how dense it is); thin, nearly-flat new growth reads all-chartreuse as
a young exploring front. A white specular adds a wet sheen on the crown.

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).
***********************************************************************/

#extension GL_ARB_texture_rectangle : enable

varying vec2 waterTexCoord; // Texture coordinate for water level texture

uniform sampler2DRect physarumSampler; // Physarum state (R=density, G=age)

vec3 physarumPalette(float maturity)
	{
	vec3 young=vec3(0.65,1.00,0.16);  // Bright chartreuse: actively growing tips
	vec3 mature=vec3(0.32,0.03,0.55); // Deep violet-indigo: settled backbone
	return mix(young,mature,clamp(maturity,0.0,1.0));
	}

/* Raised, rounded "height" profile of the trail from its density. */
float trailHeight(vec2 tc)
	{
	return smoothstep(0.0,0.6,texture2DRect(physarumSampler,tc).r);
	}

void addPhysarumColor(in vec2 fragCoord,inout vec4 baseColor)
	{
	vec4 state=texture2DRect(physarumSampler,waterTexCoord);
	float density=state.r;
	float age=state.g;

	/* Surface normal of the raised trail from the height gradient (4-tap): */
	float hL=trailHeight(waterTexCoord+vec2(-1.0,0.0));
	float hR=trailHeight(waterTexCoord+vec2( 1.0,0.0));
	float hD=trailHeight(waterTexCoord+vec2(0.0,-1.0));
	float hU=trailHeight(waterTexCoord+vec2(0.0, 1.0));
	float bump=2.5; // Apparent tube height
	vec3 normal=normalize(vec3((hL-hR)*bump,(hD-hU)*bump,1.0));

	/* Directional key light from the upper-left, plus ambient fill: */
	vec3 lightDir=normalize(vec3(-0.5,-0.6,0.75));
	float diff=max(dot(normal,lightDir),0.0);
	float shade=0.40+0.60*diff;

	/* Specular sheen for a glossy, wet-looking crown: */
	vec3 halfV=normalize(lightDir+vec3(0.0,0.0,1.0));
	float spec=pow(max(dot(normal,halfV),0.0),28.0);

	/* Two-tone volumetric tube: the rounded crown of each vein faces up
	   (normal.z ~1) and reads bright chartreuse; the steep flanks fall away to
	   deep violet. normal.z spans crown->flank on every tube regardless of its
	   density, so both high-contrast colours are ALWAYS visible -- and thin new
	   growth, being nearly flat, reads all-chartreuse (a young exploring front).
	   'age' darkens the flank violet a touch as the vein matures. */
	float crown=smoothstep(0.55,0.94,normal.z);
	float shadeAge=1.0-0.20*age;
	vec3 base=physarumPalette(1.0-crown)*shadeAge;
	vec3 col=base*shade + vec3(1.0)*spec*0.30;

	/* Opacity from the raised profile so the tube has a defined edge: */
	float alpha=smoothstep(0.04,0.30,density);
	baseColor.rgb=mix(baseColor.rgb,clamp(col,0.0,1.0),alpha);
	}
