#extension GL_ARB_texture_rectangle : enable

/* SurfaceAddPhysarum.fs - Composites the Physarum living-network overlay.
   State texture: R=trail density, G=network age (0=young/growing tip,
   1=settled/mature backbone). Mirrors SurfaceAddReaction.fs's structure:
   privately re-declares waterTexCoord (same texel space as the reaction and
   crust overlays, since PhysarumField's texture is sized to match the water
   grid) rather than taking it as an argument. */

varying vec2 waterTexCoord; // Texture coordinate for water level texture

uniform sampler2DRect physarumSampler; // Physarum state (R=density, G=age)

vec3 physarumPalette(float age)
	{
	vec3 young=vec3(0.60,0.95,0.15);  // Bright chartreuse-yellow-green: actively growing tips
	vec3 mature=vec3(0.27,0.05,0.45); // Deep violet-indigo: settled backbone
	return mix(young,mature,clamp(age,0.0,1.0));
	}

void addPhysarumColor(in vec2 fragCoord,inout vec4 baseColor)
	{
	vec4 state=texture2DRect(physarumSampler,waterTexCoord);
	float density=state.r;
	float age=state.g;
	vec3 col=physarumPalette(age);
	baseColor.rgb=mix(baseColor.rgb,col,clamp(density,0.0,1.0));
	}
