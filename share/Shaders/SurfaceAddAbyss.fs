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
float sdWhale(in vec2 lp, in float animPhase, in float swayGain, in float rollW, in float mouthOpen)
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

	float d = min(body, min(fuke1, fuke2));

	/* JAW: carve an opening wedge out of the lower head when the mouth opens.
	   Pivot at the mouth corner; the upper-jaw line stays fixed and the lower
	   jaw swings down by up to ~34 deg, exposing the gape (teeth glints are
	   added separately by the caller along these same two jaw lines). */
	if(mouthOpen > 0.02)
		{
		vec2  q  = p - vec2(0.24, -0.01);
		float th = mouthOpen * 0.6;
		float cs = cos(th);
		float sn = sin(th);
		/* inside-wedge (negative): in front of the pivot, below the fixed upper
		   jaw line, above the swung lower jaw line: */
		float cut = max(max(-q.x, q.y), -(cs * q.y + sn * q.x));
		d = max(d, -cut);
		}

	return d;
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
    // ---- MANTLE: torpedo, rounded back cap, pointed nose at +X ----
    // taper-radius segment from x=-0.12 to x=+0.46, r = 0.118*(1-t^3)
    float pax = lp.x + 0.12;
    float t = clamp(pax / 0.58, 0.0, 1.0);
    float mr = 0.118 * (1.0 - t * t * t);
    float dman = length(vec2(pax - t * 0.58, lp.y)) - mr;

    // ---- FIN PAIR: shallow rhombus centred (0.26, 0), half-diagonals (0.22, 0.16) ----
    vec2 fp = vec2(abs(lp.x - 0.26), abs(lp.y));
    vec2 fb = vec2(0.22, 0.16);
    float fh = clamp(((fb.x - 2.0 * fp.x) * fb.x - (fb.y - 2.0 * fp.y) * fb.y) / dot(fb, fb), -1.0, 1.0);
    float dfin = length(fp - 0.5 * fb * vec2(1.0 - fh, 1.0 + fh))
               * sign(fp.x * fb.y + fp.y * fb.x - fb.x * fb.y);

    // smooth-union fins onto mantle so the leading edge blends in (k = 0.06)
    float hh = clamp(0.5 + 0.5 * (dfin - dman) / 0.06, 0.0, 1.0);
    float d = mix(dfin, dman, hh) - 0.06 * hh * (1.0 - hh);

    // ---- HEAD: capsule behind the mantle collar (slight collar step is intentional) ----
    float hx = clamp(lp.x, -0.36, -0.24);
    float dhead = length(vec2(lp.x - hx, lp.y)) - 0.09;
    float hh2 = clamp(0.5 + 0.5 * (dhead - d) / 0.03, 0.0, 1.0);
    d = mix(dhead, d, hh2) - 0.03 * hh2 * (1.0 - hh2);

    // ---- ARM CROWN: 6 visible tapered strands fanning from the head, mid-arm writhe ----
    for (int i = 0; i < 6; i++) {
        float fi = float(i);
        float lane = (fi - 2.5) * 0.055;
        float alen = 0.34 + 0.10 * cos(fi * 1.7);
        float xc = clamp(lp.x, -0.42 - alen, -0.42);
        float u = (-0.42 - xc) / alen;
        float ex = max(lp.x + 0.42, 0.0) + max(-0.42 - alen - lp.x, 0.0);
        float yc = lane * (0.3 + 1.25 * u)
                 + 0.03 * sin(7.5 * u - 2.0 * animPhase + fi * 1.9) * u * (1.4 - u);
        float w = mix(0.036, 0.012, u);
        d = min(d, length(vec2(ex, lp.y - yc)) - w);
    }

    // ---- 2 LONG FEEDING TENTACLES with elongated clubs at the tips ----
    for (int j = 0; j < 2; j++) {
        float s = float(j) * 2.0 - 1.0;
        float xc = clamp(lp.x, -1.52, -0.42);
        float u = (-0.42 - xc) / 1.10;
        float ex = max(lp.x + 0.42, 0.0) + max(-1.52 - lp.x, 0.0);
        float yc = s * 0.055 * (1.0 + 1.4 * u)
                 + 0.05 * sin(5.0 * u - 2.0 * animPhase + s * 0.8) * u;
        float w = mix(0.020, 0.011, u);
        float dten = length(vec2(ex, lp.y - yc)) - w;
        float tipy = s * 0.055 * 2.4 + 0.05 * sin(5.0 - 2.0 * animPhase + s * 0.8);
        float dclub = length(vec2((lp.x + 1.49) * 0.42, lp.y - tipy)) - 0.038;
        d = min(d, min(dten, dclub));
    }

    return d;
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

		float species    = cParam.x;  /* < 0.5 = whale, 1.0 = kraken */
		/* Whale jaw opening rides the species channel: whale is encoded as
		   0..0.45 with mouthOpen = value/0.45 (kraken stays 1.0, unused): */
		float mouthOpen  = clamp(species, 0.0, 0.45) * 2.2222;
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
		float trailX   = lp.x + 0.5;                 /* centre lobe ~0.5 behind origin */
		float trailLen = 0.55;                       /* longitudinal sigma-scale (short puff, not a long streak) */
		float trailWid = 0.14;                       /* lateral sigma-scale */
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
			sdf = sdWhale(lp, animPhase, swayGain, rollW, mouthOpen);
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
		float interior = 1.0 - smoothstep(-0.5, 0.5, sdfTexels); /* tight = crisp silhouette */
		totalDark = max(totalDark, interior);

		/* Rim glow: a narrow band around sdf == 0 (±rimWidth texels wide). */
		float rimWidth  = 1.5; /* was 2.5 — narrower band = sharper outline */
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

			/* SHARP TEETH: two serrated bright zigzag lines along the jaw edges,
			   fading in with the gape — visible during yawns and attack runs.
			   Same pivot/angle as the sdWhale jaw carve so they track the jaw. */
			if(mouthOpen > 0.12)
				{
				vec2  jq = lp - vec2(0.24, -0.01);
				float th = mouthOpen * 0.6;
				/* Triangular tooth profile along a jaw-aligned coordinate u:
				   teeth hang below the upper jaw and stand above the lower jaw. */
				float u     = clamp(jq.x, 0.02, 0.24);
				float saw   = abs(fract(u * 14.0) - 0.5) * 2.0;   /* 1 at tips, 0 at gaps */
				float toothH= 0.028 * saw;                        /* pointy profile */
				/* upper jaw (fixed, along +X): teeth point down from y = 0 */
				float dUp = abs(jq.y + toothH) ;
				float rowU = smoothstep(0.014, 0.0, dUp) * step(0.02, jq.x) * step(jq.x, 0.26);
				/* lower jaw (swung by -th): rotate into jaw frame, teeth point up */
				vec2  jr = vec2(cos(th) * jq.x - sin(th) * jq.y,
				                sin(th) * jq.x + cos(th) * jq.y);
				float u2    = clamp(jr.x, 0.02, 0.24);
				float saw2  = abs(fract(u2 * 14.0) - 0.5) * 2.0;
				float dLo = abs(jr.y - 0.028 * saw2);
				float rowL = smoothstep(0.014, 0.0, dLo) * step(0.02, jr.x) * step(jr.x, 0.26);
				/* Bright white teeth, gated by the gape (added straight to the
				   output accumulator so glow scaling can't dim them): */
				float teeth = (rowU + rowL) * smoothstep(0.12, 0.5, mouthOpen);
				totalRim += vec3(1.0, 1.0, 1.0) * teeth * 1.5;
				}
			}
		else
			{
			/* KRAKEN EYE SPOTS: a symmetric pair of glowing points on the
			   mantle flanks (±Y), steady low glow that brightens on fight. */
			vec2  eL   = lp - vec2(-0.30,  0.055);
			vec2  eR   = lp - vec2(-0.30, -0.055);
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
