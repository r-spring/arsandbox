/***********************************************************************
SurfaceAddAbyss - Shader fragment to composite sperm-whale and kraken
creature silhouettes (as bioluminescent oriented SDF glows) onto the
AR-Sandbox surface colour, for the "Into the Deep" festival feature.

Copyright (c) 2026 AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).

COORDINATE SPACE NOTE
---------------------
fragWaterTexCoord (and creaturePos.xy) are in WATER-GRID TEXEL SPACE —
the same cell-centred ~640×480 space that waterTexCoord carries through
the surface shader pipeline, used as-is for texture2DRect lookups in
SurfaceAddCrust.fs and SurfaceAddWaterColor.fs.  One "unit" == one sim-
grid cell (~4–6 mm on the sandbox table at typical 640×480 over ~2.5 m).
creatureParam.y (scale) is therefore in water-grid cells per body unit,
typically 12–20 (a 15-cell whale is ~7–10 cm projected length).
***********************************************************************/

#extension GL_ARB_texture_rectangle : enable

/* Re-declare shared varyings/uniforms (legal in GLSL 1.20 when
   declarations are identical across compilation units in the same
   linked program — same pattern as SurfaceAddCrust.fs): */
varying vec2 waterTexCoord;           /* Cell-centred water-grid texel coord */
uniform float waterAnimationTime;     /* Seconds; shared with water/crust shaders */

/* Creature uniforms (integration code is written against these exact names): */
uniform int  creatureCount;           /* 0..6 live creatures this frame */
uniform vec4 creaturePos[6];          /* .xy = position in water-grid texel space,
                                         .z  = heading (radians, 0 = +X axis),
                                         .w  = animPhase (radians, advanced each frame) */
uniform vec4 creatureParam[6];        /* .x = species: 0.0 = sperm whale, 1.0 = kraken,
                                         .y = scale (water-grid cells per body unit),
                                         .z = glow 0..1 (rim-intensity multiplier),
                                         .w = fightFlash 0..1 (pulsing white on fight) */

/*--------------------------------------------------------------------
  2-D rotation helper — rotate vector p by -angle (body-to-local).
  Equivalent to multiplying by the transpose of the 2×2 rotation
  matrix for +angle.
--------------------------------------------------------------------*/
vec2 rotateInv(in vec2 p, in float angle)
	{
	float c = cos(angle);
	float s = sin(angle);
	return vec2( c*p.x + s*p.y,
	            -s*p.x + c*p.y);
	}

/*--------------------------------------------------------------------
  sdCapsule — signed distance to a 2-D line-segment capsule.
    p  : query point (local frame, centred on the midpoint)
    ax : half-extent along the long axis
    r  : radius (perpendicular half-width)
  Returns negative inside, 0 on the boundary, positive outside.
--------------------------------------------------------------------*/
float sdCapsule(in vec2 p, in float ax, in float r)
	{
	float px = clamp(p.x, -ax, ax);
	vec2  d  = p - vec2(px, 0.0);
	return length(d) - r;
	}

/*--------------------------------------------------------------------
  sdEllipse — approximate signed distance to an axis-aligned ellipse
  centred at the origin (Quilez approximation, good for rx/ry < ~4).
    p  : query point
    rx : half-width  (x)
    ry : half-height (y)
--------------------------------------------------------------------*/
float sdEllipse(in vec2 p, in float rx, in float ry)
	{
	vec2  ab = vec2(rx, ry);
	vec2  q  = abs(p);
	/* Scale so the ellipse becomes a unit circle, then correct. */
	vec2  r  = ab * ab;          /* rx^2, ry^2 */
	vec2  t  = vec2(0.70710678); /* initial estimate: 45-degree point */
	/* Three Newton iterations (enough for aspect ratios up to ~5). */
	vec2 e, f;
	e = ab * vec2(t.x * t.x * t.x, t.y * t.y * t.y);
	f = ab * vec2(3.0*t.x*t.x, 3.0*t.y*t.y);
	t = clamp(t - (e - q) / f, vec2(0.0), vec2(1.0));
	e = ab * vec2(t.x * t.x * t.x, t.y * t.y * t.y);
	f = ab * vec2(3.0*t.x*t.x, 3.0*t.y*t.y);
	t = clamp(t - (e - q) / f, vec2(0.0), vec2(1.0));
	e = ab * vec2(t.x * t.x * t.x, t.y * t.y * t.y);
	/* Distance from query point to nearest point on ellipse boundary. */
	return length(q - e) * sign(q.x/rx*q.x/rx + q.y/ry*q.y/ry - 1.0);
	}

/*====================================================================
  SPERM WHALE SDF
  ---------------------------------------------------------------
  Local frame: +X points from tail toward head (heading direction).
  Body layout (body units, scale = cells/unit):
    bodyHalf  = 0.50  half-length of the main capsule
    bodyR     = 0.13  capsule radius (blunt head ~40 % of length)
    tailBase  = -0.42 where the tail starts narrowing off the capsule
    flukeSpan = 0.22  half-span of the crescent fluke
    flukeR    = 0.055 radius of the crescent tubes

  Tail sway: the fragment's lateral (Y) position is displaced by
    sin(animPhase + lx * 2.4) * 0.14 * sway(lx)
  where sway ramps from 0 at the head end to 1 at the tail,
  and lx is the un-swayed longitudinal coordinate.
====================================================================*/
float sdWhale(in vec2 lp, in float animPhase)
	{
	/* Longitudinal sway displacement (applied to Y before SDF eval): */
	float lx       = lp.x;
	float swayAmt  = clamp((-lx - 0.1) * 1.8, 0.0, 1.0); /* ramps 0→1 toward tail */
	float sway     = sin(animPhase + lx * 2.4) * 0.14 * swayAmt;
	vec2  p        = vec2(lp.x, lp.y - sway);

	/* Main body capsule (blunt head, tapers toward tail end implicitly via radius): */
	float body = sdCapsule(p - vec2(0.02, 0.0), 0.48, 0.13);

	/* Crescent fluke: two small capsules meeting at the tail, angled ±25°. */
	float c25 = 0.906; /* cos(25°) */
	float s25 = 0.423; /* sin(25°) */
	/* Upper fluke arm */
	vec2  fukeDir = vec2(-c25, s25);
	vec2  fukeOri = vec2(-0.44, 0.0);
	/* Project onto the arm axis: */
	float ft1 = dot(p - fukeOri, fukeDir);
	ft1 = clamp(ft1, 0.0, 0.22);
	float fuke1 = length(p - fukeOri - fukeDir * ft1) - 0.055;
	/* Lower fluke arm */
	vec2  flkDir = vec2(-c25, -s25);
	float ft2 = dot(p - fukeOri, flkDir);
	ft2 = clamp(ft2, 0.0, 0.22);
	float fuke2 = length(p - fukeOri - flkDir * ft2) - 0.055;

	return min(body, min(fuke1, fuke2));
	}

/*====================================================================
  KRAKEN SDF
  ---------------------------------------------------------------
  Local frame: +X points in the heading direction; mantle "points"
  in +X (elongated toward the head).

  Mantle: teardrop — an ellipse with a slight elongation.
    mantleRx = 0.28 (head-to-tail half-extent, +X hemisphere)
    mantleRy = 0.17 (lateral half-width)

  Tentacles: eight arms as a continuous polar field (no per-arm loop).
  For a query point (r, θ) in polar coords about the mantle base, the
  arm field is:
    armField(r, θ) = r - (baseR + cos(8*θ + animPhase) * 0.5 * r)
                       * max(0, 1 - r/armLen)
  which creates 8 petal-shaped protrusions that taper to zero at r=armLen.
  We fold this into the overall SDF as min(mantle, armSDF).
====================================================================*/
float sdKraken(in vec2 lp, in float animPhase)
	{
	/* Mantle (teardrop ellipse, elongated along +X): */
	vec2  mp = lp - vec2(0.1, 0.0); /* shift mantle slightly toward head */
	float mantle = sdEllipse(mp, 0.28, 0.17);

	/* Tentacle polar field — origin at the mantle base (-X end): */
	vec2  tp  = lp - vec2(-0.18, 0.0);
	float r   = length(tp);
	/* Avoid atan(0,0) — replace with a smooth zero contribution near origin: */
	float armLen  = 0.62;
	float theta   = atan(tp.y, tp.x);
	/* Eight-armed radial oscillation: */
	float armR    = (0.08 + cos(8.0 * theta + animPhase) * 0.04);
	/* Taper: arms shrink to zero at r == armLen: */
	float taper   = max(0.0, 1.0 - r / armLen);
	float armEdge = armR * taper;
	/* Signed distance from the arm field: negative = inside an arm. */
	float armSdf  = r - armEdge - 0.03; /* 0.03 = arm tube radius */
	/* Gate arm contribution: only outside the mantle, within armLen: */
	float inRange = step(r, armLen + 0.05);
	armSdf = mix(1.0, armSdf, inRange);

	return min(mantle, armSdf);
	}

/*====================================================================
  addAbyssColor — main entry point called by the surface shader.

  fragWaterTexCoord : water-grid texel coord of this fragment
                      (same as the varying waterTexCoord, passed in
                      so the caller controls which value is used).
  baseColor         : existing surface+water colour; modified in-place.
====================================================================*/
void addAbyssColor(in vec2 fragWaterTexCoord, inout vec4 baseColor)
	{
	/* Darkness gate: compute perceived brightness of the current surface.
	   Creatures are only visible on dark deep water/abyss — they fade out
	   smoothly over bright shallow colours (sand, lit water). */
	/* TUNE: water rendering (reflection + wake) lifts even deep zones to
	   ~0.5 luma, so the gate window sits well above the bare-colormap
	   values it was first designed for: */
	float luma = dot(baseColor.rgb, vec3(0.299, 0.587, 0.114));
	float darknessGate = 1.0 - smoothstep(0.5, 0.8, luma);

	/* Early-out: nothing to draw if we are over a bright surface AND
	   there are no creatures (avoids all uniform reads on shallow sand). */
	if(darknessGate < 0.002)
		return;

	/* Accumulate creature glow contributions into separate dark/rim buckets
	   so multiple overlapping creatures blend correctly. */
	float totalDark = 0.0;
	vec3  totalRim  = vec3(0.0);

	/* --- Main creature loop (fixed upper bound 6 = array size) --- */
	int count = creatureCount; /* copy uniform to local before use */
	for(int i = 0; i < 6; i++)
		{
		if(i >= count)
			break;

		/* Read creature state into locals (never assign to a uniform). */
		vec4  cPos   = creaturePos[i];
		vec4  cParam = creatureParam[i];

		float posX      = cPos.x;
		float posY      = cPos.y;
		float heading   = cPos.z;
		float animPhase = cPos.w;

		float species    = cParam.x;  /* 0.0 = whale, 1.0 = kraken */
		float scale      = cParam.y;  /* water-grid cells per body unit */
		float glowParam  = cParam.z;  /* rim intensity multiplier 0..1 */
		float fightFlash = cParam.w;  /* fight-pulse intensity 0..1 */

		/* Cheap squared-distance early-out (skip SDF if too far away).
		   Threshold: (1.6 * scale)^2 in texel-space. */
		vec2  delta     = fragWaterTexCoord - vec2(posX, posY);
		float distSq    = dot(delta, delta);
		float threshold = 1.6 * scale;
		if(distSq > threshold * threshold)
			continue;

		/* Transform fragment into the creature's local frame:
		     1. Translate: subtract creature position.
		     2. Rotate: negate heading (passive/inverse rotation).
		     3. Scale: divide by scale so 1 unit = 1 body unit. */
		vec2 lp = rotateInv(delta, heading) / scale;

		/* Evaluate the appropriate SDF in body-unit space. */
		float sdf;
		if(species < 0.5)
			{
			/* ---- SPERM WHALE ---- */
			sdf = sdWhale(lp, animPhase);
			}
		else
			{
			/* ---- KRAKEN ---- */
			sdf = sdKraken(lp, animPhase);
			}

		/* Convert SDF back to texel space for smooth pixel-width transitions.
		   scale converts body-units → texels; use it for the smoothstep widths. */
		float sdfTexels = sdf * scale;

		/* Darkness contribution: interior fills toward deep blue-black. */
		float interior = 1.0 - smoothstep(-1.0, 1.0, sdfTexels);
		totalDark = max(totalDark, interior);

		/* Rim glow: a narrow band around sdf == 0 (±rimWidth texels wide). */
		float rimWidth  = 2.5;
		float rimBand   = smoothstep(rimWidth, 0.0, abs(sdfTexels));

		/* Choose rim colour by species. */
		vec3 rimColor;
		if(species < 0.5)
			{
			/* Whale: cool pale bioluminescent blue. */
			rimColor = vec3(0.55, 0.75, 1.0);
			}
		else
			{
			/* Kraken: shifting cyan-magenta mix, animated by phase. */
			float t = 0.5 + 0.5 * sin(animPhase * 0.7);
			rimColor = mix(vec3(0.1, 0.9, 0.7), vec3(0.9, 0.2, 0.8), t);
			}

		/* Scale rim by glow param. */
		rimColor *= glowParam;

		/* Fight-flash: add pulsing white on top. */
		rimColor += vec3(1.0) * fightFlash * (0.5 + 0.5 * sin(waterAnimationTime * 20.0));

		totalRim += rimColor * rimBand;
		}

	/* --- Composite accumulated result onto baseColor --- */

	/* Apply darkness gate to both contributions. */
	totalDark *= darknessGate;
	totalRim  *= darknessGate;

	/* Interior: blend baseColor toward deep blue-black. */
	vec3 abyssBlack = vec3(0.02, 0.04, 0.10);
	baseColor.rgb = mix(baseColor.rgb, abyssBlack, clamp(totalDark, 0.0, 1.0));

	/* Rim: additive emissive glow on top. */
	baseColor.rgb = min(baseColor.rgb + totalRim, vec3(1.0));
	}
