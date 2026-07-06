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

/*--------------------------------------------------------------------
  sdSegment — unsigned distance from p to the segment [a,b] (2-D).
  Used for the thin white fight-slash glints.
--------------------------------------------------------------------*/
float sdSegment(in vec2 p, in vec2 a, in vec2 b)
	{
	vec2  pa = p - a;
	vec2  ba = b - a;
	float h  = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0);
	return length(pa - ba * h);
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
    sin(animPhase + lx * 2.4) * swayGain * sway(lx)
  where sway ramps from 0 at the head end to 1 at the tail,
  swayGain is coupled to activity (glow) by the caller, and lx is the
  un-swayed longitudinal coordinate.

  rollW : lateral half-width scale (~0.85..1.15) driven by a slow body-
          roll sine in the caller, so the whale appears to bank/breathe.
====================================================================*/
float sdWhale(in vec2 lp, in float animPhase, in float swayGain, in float rollW)
	{
	/* Longitudinal sway displacement (applied to Y before SDF eval): */
	float lx       = lp.x;
	float swayAmt  = clamp((-lx - 0.1) * 1.8, 0.0, 1.0); /* ramps 0→1 toward tail */
	float sway     = sin(animPhase + lx * 2.4) * swayGain * swayAmt;
	vec2  p        = vec2(lp.x, lp.y - sway);

	/* Peduncle taper: narrow the body toward the tail so the fluke sits
	   on a slim wrist rather than the full trunk radius.  A pure radius
	   ramp from 1.0 (mid-body) to ~0.45 (tail) achieved via an extra
	   longitudinal squeeze of the SDF near the tail. */
	float pedT    = smoothstep(-0.10, -0.42, p.x);           /* 0 fwd → 1 tail */
	float bodyR   = (0.13 - 0.075 * pedT) * rollW;           /* trunk → slim wrist */

	/* Main body capsule (blunt head, tapered, banked half-width via rollW): */
	float body = sdCapsule(p - vec2(0.02, 0.0), 0.48, bodyR);

	/* Dorsal hump: a low rounded ellipse riding the back just aft of the
	   head, unioned into the trunk so the dorsal profile is not a plain
	   capsule.  Sits on +Y (dorsal) at a mild forward-of-centre station. */
	vec2  hp    = p - vec2(0.10, 0.085 * rollW);
	float hump  = sdEllipse(hp, 0.20, 0.06) - 0.01;
	body = min(body, hump);

	/* Pectoral-fin hint: a short swept capsule off the lower flank near
	   the head, angled back ~30° — reads as a flipper. */
	vec2  fp    = p - vec2(0.20, -0.11 * rollW);
	vec2  finDir= vec2(-0.87, -0.5);                         /* back-and-down */
	float fpt   = clamp(dot(fp, finDir), 0.0, 0.16);
	float pect  = length(fp - finDir * fpt) - 0.030;
	body = min(body, pect);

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
	/* Mantle (squid torpedo — long and slim along +X): */
	vec2  mp = lp - vec2(0.12, 0.0); /* shift mantle slightly toward head */
	float mantle = sdEllipse(mp, 0.34, 0.115);

	/* Tentacle polar field — origin at the mantle base (-X end): */
	vec2  tp  = lp - vec2(-0.22, 0.0);
	float r   = length(tp);
	/* Avoid atan(0,0) — replace with a smooth zero contribution near origin: */
	float armLen  = 0.98; /* long trailing squid tentacles */
	float theta   = atan(tp.y, tp.x);
	/* Eight-armed radial oscillation, two-frequency writhe: a fast primary
	   flap plus a slower, larger-amplitude undulation so the arms coil and
	   uncoil rather than shimmer at a single rate. */
	float writhe  = cos(8.0 * theta + animPhase) * 0.04
	              + cos(4.0 * theta - animPhase * 0.45) * 0.03;
	float armR    = 0.08 + writhe;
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
		   Widened from 1.6 to 3.0 body-lengths so the bioluminescent wake
		   trail (which streams out behind the creature) is not clipped. */
		vec2  delta     = fragWaterTexCoord - vec2(posX, posY);
		float distSq    = dot(delta, delta);
		float threshold = 3.0 * scale;
		if(distSq > threshold * threshold)
			continue;

		/* Transform fragment into the creature's local frame:
		     1. Translate: subtract creature position.
		     2. Rotate: negate heading (passive/inverse rotation).
		     3. Scale: divide by scale so 1 unit = 1 body unit. */
		vec2 lp = rotateInv(delta, heading) / scale;

		/* --- Base rim colour by species (used for body rim AND wake tint) --- */
		vec3 rimColor;
		if(species < 0.5)
			{
			/* Blue whale: deep saturated blue with a bioluminescent sheen. */
			rimColor = vec3(0.30, 0.55, 1.0);
			}
		else
			{
			/* Kraken: shifting cyan-magenta mix, animated by phase. */
			float kt = 0.5 + 0.5 * sin(animPhase * 0.7);
			rimColor = mix(vec3(0.1, 0.9, 0.7), vec3(0.9, 0.2, 0.8), kt);
			}

		/* ---- BIOLUMINESCENT WAKE TRAIL ----
		   A stretched-gaussian lobe trailing along -X (behind the creature
		   in local space, i.e. opposite heading).  Long in -X, thin in Y,
		   with a soft head so it emerges from the body.  Reads as stirred
		   plankton glow.  Cheap: no loop, closed-form gaussian. */
		float trailX   = lp.x + 0.9;                 /* centre lobe ~0.9 behind origin */
		float trailLen = 1.4;                        /* longitudinal sigma-scale */
		float trailWid = 0.16;                       /* lateral sigma-scale */
		/* Only behind the body (lp.x < ~0.2); fade in from the tail. */
		float behind   = smoothstep(0.25, -0.3, lp.x);
		float tg       = exp(-(trailX * trailX) / (2.0 * trailLen * trailLen)
		                     - (lp.y  * lp.y ) / (2.0 * trailWid * trailWid));
		float trail    = tg * behind * glowParam * 0.6;
		totalRim += rimColor * trail;

		/* --- Per-creature activity/gait modulation ---
		   Sway amplitude scales with glow (activity proxy): a lively,
		   brightly-lit creature beats its tail harder.  Body roll is a slow
		   sine that banks the silhouette by scaling its lateral half-width. */
		float swayGain = 0.09 + 0.10 * glowParam;    /* 0.09..0.19 */
		float rollW    = 1.0 + 0.14 * sin(waterAnimationTime * 0.8 + animPhase);

		/* Evaluate the appropriate SDF in body-unit space. */
		float sdf;
		if(species < 0.5)
			{
			/* ---- SPERM WHALE ---- */
			sdf = sdWhale(lp, animPhase, swayGain, rollW);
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

		/* Working copy of the rim colour for this fragment (glint accents
		   are added on top of the phase/species base). */
		vec3 rim = rimColor;

		/* --- Species emissive accents (bright spot lights on the body) --- */
		float accent = 0.0;
		if(species < 0.5)
			{
			/* WHALE BLOWHOLE GLINT: a small bright point high on the head
			   that puffs periodically (animPhase-timed) — a spout flash.
			   The smoothstep on sin(phase) opens a short bright window
			   near the top of each breathing cycle. */
			vec2  bh    = lp - vec2(0.36, 0.055 * rollW);
			float bhd   = dot(bh, bh);                 /* squared dist to blowhole */
			float puff  = smoothstep(0.85, 1.0, sin(animPhase * 1.3) * 0.5 + 0.5);
			float glint = exp(-bhd * 240.0);           /* tight point */
			accent += glint * (0.35 + 0.9 * puff);
			}
		else
			{
			/* KRAKEN EYE SPOTS: a symmetric pair of glowing points on the
			   mantle flanks (±Y), steady low glow that brightens on fight. */
			vec2  eL   = lp - vec2(0.14,  0.085);
			vec2  eR   = lp - vec2(0.14, -0.085);
			float eye  = exp(-dot(eL, eL) * 320.0) + exp(-dot(eR, eR) * 320.0);
			accent += eye * (0.5 + 0.8 * fightFlash);
			}

		/* Scale rim by glow param. */
		rim *= glowParam;

		/* Fold in the emissive accent (species-tinted, then whitened a touch
		   so the glint/eyes punch through as highlights). */
		rim += mix(rimColor, vec3(1.0), 0.5) * accent;

		/* Fight-flash: add pulsing white on top of the rim. */
		float flashPulse = 0.5 + 0.5 * sin(waterAnimationTime * 20.0);
		rim += vec3(1.0) * fightFlash * flashPulse;

		totalRim += rim * rimBand + rimColor * accent * 0.6;

		/* ---- KRAKEN INK AURA (fightFlash > 0.3) ----
		   Darken the surrounding water in a soft radius during heavy fight
		   pulses — a defensive ink cloud.  Whale is exempt. */
		if(species > 0.5 && fightFlash > 0.3)
			{
			float r2      = distSq / (scale * scale);   /* body-unit sq radius */
			float inkR    = 1.1;
			float ink     = smoothstep(inkR * inkR, 0.0, r2)
			              * (fightFlash - 0.3) * 1.4;
			totalDark = max(totalDark, ink);
			}

		/* ---- FIGHT SLASH ARCS (fightFlash > 0) ----
		   2–3 thin rotated line-SDF glints flickering around the creature,
		   keyed to fightFlash pulses — reads as clashing bites/strikes. */
		if(fightFlash > 0.05)
			{
			for(int s = 0; s < 3; s++)
				{
				float fs    = float(s);
				/* Each slash on its own rotated axis, spun over time. */
				float ang   = waterAnimationTime * 6.0 + fs * 2.09439;  /* +120° */
				vec2  slp   = rotateInv(lp, ang);
				/* Short slash segment offset out to the body edge. */
				vec2  a     = vec2(-0.35, 0.55);
				vec2  b     = vec2( 0.35, 0.55);
				float sd    = sdSegment(slp, a, b) * scale;   /* texel space */
				float sBand = smoothstep(1.8, 0.0, sd);
				/* Per-slash flicker: distinct pulse phases so they wink. */
				float flick = max(0.0, sin(waterAnimationTime * 22.0 + fs * 2.0));
				totalRim += vec3(1.0) * sBand * flick * fightFlash * 0.9;
				}
			}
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
