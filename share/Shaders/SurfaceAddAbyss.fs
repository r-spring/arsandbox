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

SPRITE PATH
-----------
With abyssUseSprites==1 each creature is drawn from a bitmap flipbook in
abyssAtlas instead of its SDF silhouette.  The CPU supplies per-creature
current/next-frame UV rects (half-texel inset pre-applied) + a crossfade
blend + a dissolve weight; atlas is POT RGBA, GL_LINEAR, no mipmaps, and
is premultiplied-over onto baseColor in loop (painter) order.
***********************************************************************/

#extension GL_ARB_texture_rectangle : enable

/* Re-declare shared varyings/uniforms (legal in GLSL 1.20 when
   declarations are identical across compilation units in the same
   linked program — same pattern as SurfaceAddCrust.fs): */
varying vec2 waterTexCoord;           /* Cell-centred water-grid texel coord */
uniform float waterAnimationTime;     /* Seconds; shared with water/crust shaders */

/* Creature uniforms (integration code is written against these exact names): */
uniform int  creatureCount;           /* 0..8 live creatures this frame */
uniform vec4 creaturePos[8];          /* .xy = position in water-grid texel space,
                                         .z  = heading (radians, 0 = +X axis),
                                         .w  = animPhase (radians, advanced each frame) */
uniform vec4 creatureParam[8];        /* .x = species: 0.0 = sperm whale, 1.0 = kraken,
                                         .y = scale (water-grid cells per body unit),
                                         .z = glow 0..1 (rim-intensity multiplier),
                                         .w = fightFlash 0..1 (pulsing white on fight) */
uniform vec4 creatureExtra[8];        /* .x = fightPhase 0..1,
                                         .y = ingest 0..1 (squid swallow),
                                         .z = grapple 0..1 (squid tentacle reach),
                                         .w = RD worm pressure 0..1 */
uniform int  fishCount;               /* 0..24 prey boids */
uniform vec4 fishPos[24];             /* .xy = water-grid position, .z = heading, .w = animPhase */
uniform vec4 fishParam[24];           /* .x = scale, .y = glow, zw = spare */

/* Sprite path (bitmap flipbook) — parallels the creature slots above.
   abyssUseSprites toggles the SDF silhouettes for these bitmaps.  Rects
   are current/next-frame atlas UVs (u0,v0,u1,v1) with the half-texel
   inset already applied CPU-side; blend crossfades A->B; dissolve 1=solid,
   0=gone.  Indices track the creature loop (7 sprite-capable slots): */
uniform sampler2D abyssAtlas;         /* POT RGBA atlas, GL_LINEAR, no mipmaps */
uniform int   abyssUseSprites;        /* 0 = legacy SDF path, 1 = sprite path */
uniform vec4  abyssSprRectA[7];       /* current-frame UV rect (u0,v0,u1,v1) */
uniform vec4  abyssSprRectB[7];       /* next-frame UV rect */
uniform float abyssSprBlend[7];       /* A->B crossfade weight 0..1 */
uniform float abyssSprDissolve[7];    /* 1 = fully visible, 0 = gone */

/* Ambient-fish sprite path — one atlas rect per prey fish (no crossfade for
   these short 3-frame cycles; the CPU steps the flipbook frame).  Sampled in
   the fish loop below when abyssUseSprites==1, in place of the SDF fish. */
uniform vec4  abyssFishRect[24];      /* current-frame UV rect (u0,v0,u1,v1) per fish */
uniform int   abyssTurtleSlot;        /* fish slot carrying the beach turtle (-1 = none);
                                         exempt from the darkness gate so it stays
                                         visible while hauled out on bright sand */

/* Gull shadows — 3 birds circling above the water, composited last as pure
   darkening (no colour contribution).  Sprite path only; no SDF fallback. */
uniform vec4  abyssGullPos[3];        /* .xy = water-grid pos, .z = heading, .w = scale (water-grid cells) */
uniform vec4  abyssGullRect[3];       /* gull sprite atlas rect (u0,v0,u1,v1) */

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
	f = max(f, vec2(1e-6));
	t = clamp(t - (e - q) / f, vec2(0.0), vec2(1.0));
	e = ab * vec2(t.x * t.x * t.x, t.y * t.y * t.y);
	f = ab * vec2(3.0*t.x*t.x, 3.0*t.y*t.y);
	f = max(f, vec2(1e-6));
	t = clamp(t - (e - q) / f, vec2(0.0), vec2(1.0));
	e = ab * vec2(t.x * t.x * t.x, t.y * t.y * t.y);
	/* Distance from query point to nearest point on ellipse boundary. */
	return length(q - e) * sign(q.x/rx*q.x/rx + q.y/ry*q.y/ry - 1.0);
	}

/*--------------------------------------------------------------------
  sdSegment — unsigned distance from p to the segment [a,b] (2-D).
  Used for squid grapple tendrils.
--------------------------------------------------------------------*/
float sdSegment(in vec2 p, in vec2 a, in vec2 b)
	{
	vec2  pa = p - a;
	vec2  ba = b - a;
	float h  = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0);
	return length(pa - ba * h);
	}

float hash21(in vec2 p)
	{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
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
    // ---- frame constants: snout at +x, fluke at -x
    float xT = -0.44;               // peduncle end / fluke root
    float xH = 0.55;                // snout tip
    float kw = 2.7;                 // one low-frequency wave along the body

    // ---- travelling wave, head -> tail; amplitude ramps 0 at head to max at fluke
    float xc = clamp(lp.x, xT - 0.12, xH);
    float s = min((xH - xc) / (xH - xT), 1.05);
    float amp = swayGain * 0.75 * (0.04 + 0.96 * pow(s, 1.7));
    float wav = amp * sin(kw * xc + animPhase);
    vec2 p = vec2(lp.x, lp.y - wav);

    float bodyScale = 1.0 + 0.6 * (rollW - 1.0);

    // ---- body: slab between asymmetric dorsal/ventral half-depth profiles
    float u = (xc - xT) / (xH - xT);
    float capv = sqrt(clamp((1.0 - u) * 7.0, 0.0, 1.0));
    float bump = smoothstep(0.50, 0.70, u) * (1.0 - smoothstep(0.74, 0.97, u));
    float hT = (0.020 + 0.075 * smoothstep(0.02, 0.35, u) + 0.006 * bump
                - 0.024 * smoothstep(0.78, 1.0, u)) * capv * bodyScale;
    float hB = (0.026 + 0.106 * smoothstep(0.02, 0.48, u)
                - 0.026 * smoothstep(0.80, 1.02, u)) * capv * bodyScale;
    float d = max(p.y - hT, -p.y - hB);
    d = max(d, lp.x - xH);
    d = max(d, (xT - 0.04) - lp.x);

    // ---- dorsal fin: small swept-back falcate fin, ~75% of the way to the tail
    float xd = -0.31;
    float tb = clamp(((xd - xT) / (xH - xT) - 0.02) / 0.33, 0.0, 1.0);
    float yb = (0.020 + 0.075 * tb * tb * (3.0 - 2.0 * tb)) * bodyScale;
    vec2 dpa = vec2(p.x - (xd + 0.02), p.y - (yb - 0.02));
    vec2 dba = vec2(-0.095, 0.08);
    float dh = clamp(dot(dpa, dba) / dot(dba, dba), 0.0, 1.0);
    float ddor = length(dpa - dba * dh) - (0.026 - 0.022 * pow(dh, 0.85));
    float h1 = clamp(0.5 + 0.5 * (ddor - d) / 0.015, 0.0, 1.0);
    d = mix(ddor, d, h1) - 0.015 * h1 * (1.0 - h1);

    // ---- fluke: two broad mirrored lobes with a concave trailing-edge carve,
    //      pitching (lead/lag) about the peduncle root
    float pitch = 2.0 * swayGain * cos(kw * xT + animPhase - 0.9);
    float cp = cos(pitch);
    float sp = sin(pitch);
    vec2 q = vec2(p.x - (xT + 0.02), p.y);
    vec2 qr = vec2(cp * q.x + sp * q.y, -sp * q.x + cp * q.y);
    float rollF = 1.0 + 0.5 * (rollW - 1.0);
    vec2 fpa = vec2(qr.x - 0.03, abs(qr.y));
    vec2 fba = vec2(-0.175, 0.205 * rollF);
    float fh = clamp(dot(fpa, fba) / dot(fba, fba), 0.0, 1.0);
    float dflk = length(fpa - fba * fh) - (0.075 - 0.063 * pow(fh, 0.8));
    dflk = max(dflk, 0.15 - length(vec2(qr.x + 0.34, qr.y)));
    float h2 = clamp(0.5 + 0.5 * (dflk - d) / 0.055, 0.0, 1.0);
    d = mix(dflk, d, h2) - 0.055 * h2 * (1.0 - h2);

    // ---- pectoral flipper: long slender paddle, trailing out of phase
    float phi = -0.15 - 0.85 * swayGain * sin(animPhase - 1.5);
    float cf = cos(phi);
    float sf = sin(phi);
    vec2 fp = vec2(p.x - 0.19, p.y + 0.085 * bodyScale);
    vec2 fr = vec2(cf * fp.x + sf * fp.y, -sf * fp.x + cf * fp.y);
    vec2 wba = vec2(-0.185 * rollW, -0.075 * rollW);
    float wh = clamp(dot(fr, wba) / dot(wba, wba), 0.0, 1.0);
    float dfin = length(fr - wba * wh) - (0.034 - 0.025 * pow(wh, 0.8));
    float h3 = clamp(0.5 + 0.5 * (dfin - d) / 0.018, 0.0, 1.0);
    d = mix(dfin, d, h3) - 0.018 * h3 * (1.0 - h3);

    // ---- mouth: gape wedge, pivot (0.26,-0.04), axis +0.09 rad off +x,
    //      symmetric half-angle 0.34*mouthOpen (tiny slit when closed)
    vec2 m = vec2(p.x - 0.26, p.y + 0.04);
    float ca = cos(0.09);
    float sa = sin(0.09);
    vec2 mr = vec2(ca * m.x + sa * m.y, -sa * m.x + ca * m.y);
    float wj = mouthOpen * 0.34 + 0.004;
    float cw = cos(wj);
    float sw = sin(wj);
    float dwed = max(mr.y * cw - mr.x * sw, -mr.y * cw - mr.x * sw);
    dwed = max(dwed, mr.x - (0.26 + 0.32 * mouthOpen));
    d = max(d, -dwed);

    // ---- jaws riding the gape lines: slim rostrum blade above, bulky mandible below
    float au = 0.09 + wj;
    vec2 jua = vec2(m.x, m.y - 0.010);
    vec2 jub = vec2(0.26 * cos(au), 0.26 * sin(au));
    float ju = clamp(dot(jua, jub) / dot(jub, jub), 0.0, 1.0);
    float dju = length(jua - jub * ju) - (0.024 - 0.016 * ju);
    float al = 0.09 - wj;
    vec2 jla = vec2(m.x, m.y + 0.010);
    vec2 jlb = vec2(0.26 * cos(al), 0.26 * sin(al));
    float jl = clamp(dot(jla, jlb) / dot(jlb, jlb), 0.0, 1.0);
    float djl = length(jla - jlb * jl) - (0.034 - 0.024 * jl);
    d = min(d, min(dju, djl));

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
float sdKraken(in vec2 lp, in float animPhase, in float swimDrive)
	{
	float swimTime = waterAnimationTime * (4.5 + 3.5 * swimDrive) + animPhase * 3.0;
	float rear = 1.0 - smoothstep(-0.06, 0.45, lp.x);
	float bodyWave = (0.010 + 0.030 * swimDrive) * sin(5.5 * lp.x - swimTime) * rear;
	vec2 p = vec2(lp.x, lp.y - bodyWave);

    // ---- MANTLE: torpedo, rounded back cap, pointed nose at +X ----
    // taper-radius segment from x=-0.12 to x=+0.46, r = 0.118*(1-t^3)
    float pax = p.x + 0.12;
    float t = clamp(pax / 0.58, 0.0, 1.0);
    float mr = 0.118 * (1.0 - t * t * t);
    float dman = length(vec2(pax - t * 0.58, p.y)) - mr;

    // ---- FIN PAIR: shallow rhombus centred (0.26, 0), half-diagonals (0.22, 0.16) ----
    vec2 fp = vec2(abs(p.x - 0.26), abs(p.y));
    vec2 fb = vec2(0.22, 0.16);
    float fh = clamp(((fb.x - 2.0 * fp.x) * fb.x - (fb.y - 2.0 * fp.y) * fb.y) / dot(fb, fb), -1.0, 1.0);
    float dfin = length(fp - 0.5 * fb * vec2(1.0 - fh, 1.0 + fh))
               * sign(fp.x * fb.y + fp.y * fb.x - fb.x * fb.y);

    // smooth-union fins onto mantle so the leading edge blends in (k = 0.06)
    float hh = clamp(0.5 + 0.5 * (dfin - dman) / 0.06, 0.0, 1.0);
    float d = mix(dfin, dman, hh) - 0.06 * hh * (1.0 - hh);

    // ---- HEAD: capsule behind the mantle collar (slight collar step is intentional) ----
    float hx = clamp(p.x, -0.36, -0.24);
    float dhead = length(vec2(p.x - hx, p.y)) - 0.09;
    float hh2 = clamp(0.5 + 0.5 * (dhead - d) / 0.03, 0.0, 1.0);
    d = mix(dhead, d, hh2) - 0.03 * hh2 * (1.0 - hh2);

    // ---- ARM CROWN: 6 visible tapered strands fanning from the head, mid-arm writhe ----
    for (int i = 0; i < 6; i++) {
        float fi = float(i);
        float lane = (fi - 2.5) * 0.055;
        float alen = 0.34 + 0.10 * cos(fi * 1.7);
        float xc = clamp(p.x, -0.42 - alen, -0.42);
        float u = (-0.42 - xc) / alen;
        float ex = max(p.x + 0.42, 0.0) + max(-0.42 - alen - p.x, 0.0);
        float yc = lane * (0.3 + 1.25 * u)
                 + (0.030 + 0.045 * swimDrive) * sin(9.0 * u - swimTime + fi * 1.9) * u * (1.4 - u)
                 + 0.018 * swimDrive * sin(17.0 * u - swimTime * 1.35 + fi * 2.6) * u;
        float w = mix(0.036, 0.012, u);
        d = min(d, length(vec2(ex, p.y - yc)) - w);
    }

    // ---- 2 LONG FEEDING TENTACLES with elongated clubs at the tips ----
    for (int j = 0; j < 2; j++) {
        float s = float(j) * 2.0 - 1.0;
        float xc = clamp(p.x, -1.52, -0.42);
        float u = (-0.42 - xc) / 1.10;
        float ex = max(p.x + 0.42, 0.0) + max(-1.52 - p.x, 0.0);
        float yc = s * 0.055 * (1.0 + 1.4 * u)
                 + (0.050 + 0.070 * swimDrive) * sin(6.0 * u - swimTime + s * 0.8) * u
                 + 0.025 * swimDrive * sin(13.0 * u - swimTime * 1.55 + s * 2.1) * u * (1.0 - 0.35 * u);
        float w = mix(0.020, 0.011, u);
        float dten = length(vec2(ex, p.y - yc)) - w;
        float tipy = s * 0.055 * 2.4
                   + (0.050 + 0.070 * swimDrive) * sin(6.0 - swimTime + s * 0.8)
                   + 0.018 * swimDrive * sin(13.0 - swimTime * 1.55 + s * 2.1);
        float dclub = length(vec2((p.x + 1.49) * 0.42, p.y - tipy)) - (0.038 + 0.006 * swimDrive);
        d = min(d, min(dten, dclub));
    }

    return d;
	}

float sdFish(in vec2 lp, in float animPhase)
	{
	float tailWave=0.035*sin(animPhase+lp.x*9.0);
	vec2 p=vec2(lp.x,lp.y-tailWave*smoothstep(0.08,-0.18,lp.x));
	float body=sdEllipse(p-vec2(0.05,0.0),0.18,0.055);
	vec2 t=p-vec2(-0.13,0.0);
	float tail=max(abs(t.y)-0.075*(1.0-clamp(abs(t.x)/0.13,0.0,1.0)),abs(t.x)-0.13);
	float eye=length(p-vec2(0.17,0.018))-0.012;
	return min(min(body,tail),eye);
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
	   there are no creatures (avoids all uniform reads on shallow sand).
	   Exception: the hauled-out turtle stays visible on bright sand, so
	   sample just that one slot before bailing. */
	if(darknessGate < 0.002)
		{
		if(abyssUseSprites == 1 && abyssTurtleSlot >= 0 && abyssTurtleSlot < fishCount)
			{
			vec4 tp = fishPos[abyssTurtleSlot];
			vec4 tq = fishParam[abyssTurtleSlot];
			float tscale = tq.x;
			vec2 tdelta = fragWaterTexCoord - tp.xy;
			if(dot(tdelta,tdelta) <= tscale * tscale * 1.8225)
				{
				vec2 tlp = rotateInv(tdelta,tp.z) / tscale;
				vec2 tUV = vec2(0.5 + 0.5 * tlp.x, 0.5 - 0.5 * tlp.y);
				if(tUV.x >= 0.0 && tUV.x <= 1.0 && tUV.y >= 0.0 && tUV.y <= 1.0)
					{
					vec4 tfr  = abyssFishRect[abyssTurtleSlot];
					vec4 tspr = texture2D(abyssAtlas, mix(tfr.xy, tfr.zw, tUV));
					tspr.rgb *= tspr.a;
					tspr     *= 0.85; /* slight settle so it beds into the sand */
					baseColor.rgb = tspr.rgb + (1.0 - tspr.a) * baseColor.rgb;
					}
				}
			}
		return;
		}

	/* Accumulate creature glow contributions into separate dark/rim buckets
	   so multiple overlapping creatures blend correctly. */
	float totalDark = 0.0;
	vec3  totalRim  = vec3(0.0);

	/* --- Prey fish boids: tiny glowing silhouettes separate from creature slots. */
	int fcount = fishCount;
	for(int fi = 0; fi < 24; fi++)
		{
		if(fi >= fcount)
			break;
		vec4 fp = fishPos[fi];
		vec4 fq = fishParam[fi];
		vec2 delta = fragWaterTexCoord - fp.xy;
		float scale = fq.x;
		float threshold = scale * 1.35;
		if(dot(delta,delta) > threshold * threshold)
			continue;
		vec2 lp = rotateInv(delta,fp.z) / scale;

		/* --- SPRITE PATH for ambient fish ---
		   Single-frame atlas sample: the fish-local [-1,1] body box maps to
		   [0,1] frame UV (+X = heading, +Y flipped for the top-left sheet),
		   premultiplied-over composited with the same darknessGate the SDF
		   fish contributions receive (applied at the end for that path). */
		if(abyssUseSprites == 1)
			{
			vec2 fUV = vec2(0.5 + 0.5 * lp.x, 0.5 - 0.5 * lp.y);
			if(fUV.x >= 0.0 && fUV.x <= 1.0 &&
			   fUV.y >= 0.0 && fUV.y <= 1.0)
				{
				vec4 fr  = abyssFishRect[fi];
				vec2 uv  = mix(fr.xy, fr.zw, fUV);
				vec4 spr = texture2D(abyssAtlas, uv);
				spr.rgb *= spr.a;          /* premultiply */
				/* Turtle is exempt from the depth gate (visible on shore): */
				float fishGate = (fi == abyssTurtleSlot) ? max(darknessGate, 0.85) : darknessGate;
				spr     *= fishGate;
				baseColor.rgb = spr.rgb + (1.0 - spr.a) * baseColor.rgb;
				}
			continue;                      /* skip the SDF silhouette below */
			}

		float sdf = sdFish(lp,fp.w) * scale;
		float body = 1.0 - smoothstep(-0.15,0.25,sdf);
		float rim = smoothstep(0.85,0.0,abs(sdf));
		vec3 fishGlow = mix(vec3(0.15,0.95,0.80),vec3(0.75,1.0,0.95),0.45+0.35*sin(fp.w*0.7));
		totalDark = max(totalDark,body*0.28);
		totalRim += fishGlow * rim * fq.y * 0.75;
		vec2 wakeP=lp+vec2(0.23,0.0);
		float wake=exp(-dot(wakeP*vec2(2.2,7.0),wakeP*vec2(2.2,7.0))) * smoothstep(0.2,-0.12,lp.x);
		totalRim += fishGlow * wake * fq.y * 0.28;
		}

	/* --- Main creature loop (fixed upper bound 8 = array size) --- */
	int count = creatureCount; /* copy uniform to local before use */
	for(int i = 0; i < 8; i++)
		{
		if(i >= count)
			break;

		/* Read creature state into locals (never assign to a uniform). */
		vec4  cPos   = creaturePos[i];
		vec4  cParam = creatureParam[i];
		vec4  cExtra = creatureExtra[i];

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
		float fightPhase = cExtra.x;  /* fight beat clock: clash/bite/grapple/swallow */
		float ingest     = cExtra.y;  /* squid swallowed into whale mouth */
		float grapple    = cExtra.z;  /* squid tentacles grabbing whale */
		float wormPressure = cExtra.w;/* RD worm pressure; squid swims harder when close */

		/* Cheap squared-distance early-out (skip SDF if too far away).
		   Widened from 1.6 to 3.0 body-lengths so the bioluminescent wake
		   trail (which streams out behind the creature) is not clipped. */
		vec2  delta     = fragWaterTexCoord - vec2(posX, posY);
		float distSq    = dot(delta, delta);
		float threshold = (3.0 + 1.4 * grapple + 0.7 * wormPressure) * scale;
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
		float trailX   = lp.x + 0.45;                /* centre lobe just behind the body */
		float trailLen = 0.40;                       /* longitudinal sigma (tight puff) */
		float trailWid = 0.09;                       /* lateral sigma (crisp, not smeared) */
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

		/* ---- SPRITE PATH ----
		   Bitmap flipbook drawn in place of the SDF silhouette below.
		   Reuse lp (creature-local, heading+scale applied): the [-1,1]
		   body box maps to [0,1] frame UV; +X(heading)->+u, +Y flipped
		   (sheets authored top-left, GL/BaseImage bottom-left origin). */
		if(abyssUseSprites == 1)
			{
			int  si      = (i < 7) ? i : 6;   /* sprite arrays sized 7 */
			vec2 localUV = vec2(0.5 + 0.5 * lp.x, 0.5 - 0.5 * lp.y);
			/* Only inside the unit box (the wider distance early-out above
			   admits the wake margin, so bound the fetch here). */
			if(localUV.x >= 0.0 && localUV.x <= 1.0 &&
			   localUV.y >= 0.0 && localUV.y <= 1.0)
				{
				vec4 rA  = abyssSprRectA[si];
				vec4 rB  = abyssSprRectB[si];
				vec2 uvA = mix(rA.xy, rA.zw, localUV);
				vec2 uvB = mix(rB.xy, rB.zw, localUV);
				vec4 spr = mix(texture2D(abyssAtlas, uvA),
				               texture2D(abyssAtlas, uvB),
				               abyssSprBlend[si]);
				/* Premultiply, then erode the alpha edge raggedly by the
				   dissolve weight (smoothstep so edges fray, not clip). */
				spr.rgb *= spr.a;
				float dv = abyssSprDissolve[si];
				spr *= smoothstep(1.0 - dv - 0.08, 1.0 - dv + 0.08, spr.a);
				/* Same darknessGate the SDF path applies to totalDark/
				   totalRim — fade the whole premultiplied sample so the
				   creature vanishes over shallow water (no dark hole). */
				spr *= darknessGate;
				/* Premultiplied over, in loop (painter) order — not mix(). */
				baseColor.rgb = spr.rgb + (1.0 - spr.a) * baseColor.rgb;
				}
			continue;                          /* skip the SDF silhouette below */
			}

		/* Evaluate the appropriate SDF in body-unit space. Squid ingest uses
		   a true SDF coordinate shrink, then a front-biased dissolve below so
		   the prey disappears head-first into the whale's mouth. */
		float sdf;
		vec2  sdfLp = lp;
		float sdfScale = 1.0;
		float swallowVisible = 1.0;
		float swallowEdge = 0.0;
		float weakness = smoothstep(0.0, 1.0, ingest);
		float weakMotion = 1.0 - 0.82 * weakness;
		if(species > 0.5 && ingest > 0.001)
			{
			/* Three-chew swallow. +X points into the whale mouth, so each
			   one-second bite clips away another head-first third of the squid
			   instead of drawing the whole body over the whale. */
			float biteClock = min(2.999, ingest * 3.0);
			float biteIndex = floor(biteClock);
			float biteFrac = fract(biteClock);
			float biteChew = smoothstep(0.48, 0.80, biteFrac);
			float eaten = (biteIndex + biteChew) / 3.0;
			eaten = mix(eaten, 1.0, smoothstep(0.985, 1.0, ingest));

			float axis = clamp((lp.x + 1.52) / 1.98, 0.0, 1.0); /* 0=tail, 1=head */
			float cut = 1.0 - eaten;
			float n = hash21(floor(lp * 20.0 + vec2(waterAnimationTime * 0.35, waterAnimationTime * 0.18)));
			float raggedCut = cut + (n - 0.5) * 0.045;
			swallowVisible = 1.0 - smoothstep(raggedCut - 0.035, raggedCut + 0.035, axis);
			swallowVisible *= 1.0 - smoothstep(0.985, 1.0, eaten);
			swallowEdge = (1.0 - smoothstep(0.0, 0.045, abs(axis - raggedCut))) *
			              (1.0 - eaten) * (0.45 + 0.55 * biteChew);
			}
		if(species < 0.5)
			{
			/* ---- SPERM WHALE ---- */
			sdf = sdWhale(lp, animPhase, swayGain, rollW, mouthOpen);
			}
		else
			{
			/* ---- KRAKEN ---- */
			float swimDrive=clamp(0.30+0.55*glowParam+0.55*grapple+0.80*wormPressure+0.35*fightFlash,0.0,1.0);
			sdf = sdKraken(sdfLp, animPhase, swimDrive) * sdfScale;
			}

		/* Convert SDF back to texel space for smooth pixel-width transitions.
		   scale converts body-units → texels; use it for the smoothstep widths. */
		float sdfTexels = sdf * scale;

		/* Darkness contribution: interior fills toward deep blue-black. */
		float interior = 1.0 - smoothstep(-0.35, 0.35, sdfTexels); /* sub-pixel edge = hard silhouette */
		interior *= swallowVisible;
		totalDark = max(totalDark, interior);

		/* Rim glow: a narrow band around sdf == 0 (±rimWidth texels wide).
		   Squared profile concentrates the energy into a crisp bright core
		   instead of a soft halo; slight gain keeps overall presence. */
		float rimWidth  = 0.9;
		float rimBand   = smoothstep(rimWidth, 0.0, abs(sdfTexels));
		rimBand = rimBand * rimBand * 1.4;
		rimBand *= swallowVisible;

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
			/* Blowhole rides the Rorqual Glide dorsal profile, fwd of mid: */
			vec2  bh    = lp - vec2(0.32, 0.062 * rollW);
			float bhd   = dot(bh, bh);                 /* squared dist to blowhole */
			float puff  = smoothstep(0.85, 1.0, sin(animPhase * 1.3) * 0.5 + 0.5);
			float glint = exp(-bhd * 500.0);           /* tight point */
			accent += glint * (0.35 + 0.9 * puff);

			/* EYE GLINT: small steady point behind the jaw corner (Rorqual
			   Glide eyePosition) for a lifelike face. */
			vec2  ey    = lp - vec2(0.225, 0.005);
			accent += exp(-dot(ey, ey) * 900.0) * 0.35;

			/* SHARP TEETH: two serrated bright zigzag lines along the gape,
			   fading in with the jaw — visible during yawns and attack runs.
			   Rorqual Glide jaw contract: gape lines pass through pivot
			   (0.26,-0.04) at angles 0.09 +/- (0.34*mouthOpen + 0.004) rad. */
			if(mouthOpen > 0.12)
				{
				vec2  jq = lp - vec2(0.26, -0.04);
				float wj = mouthOpen * 0.34 + 0.004;
				/* upper gape line at angle 0.09+wj: rotate jq into its frame */
				float au = 0.09 + wj;
				vec2  jru = vec2( cos(au) * jq.x + sin(au) * jq.y,
				                 -sin(au) * jq.x + cos(au) * jq.y);
				float saw  = abs(fract(clamp(jru.x, 0.02, 0.24) * 14.0) - 0.5) * 2.0;
				float rowU = smoothstep(0.010, 0.0, abs(jru.y + 0.024 * saw))
				           * step(0.02, jru.x) * step(jru.x, 0.24);
				/* lower gape line at angle 0.09-wj: teeth point up into the gape */
				float al = 0.09 - wj;
				vec2  jrl = vec2( cos(al) * jq.x + sin(al) * jq.y,
				                 -sin(al) * jq.x + cos(al) * jq.y);
				float saw2 = abs(fract(clamp(jrl.x, 0.02, 0.24) * 14.0) - 0.5) * 2.0;
				float rowL = smoothstep(0.010, 0.0, abs(jrl.y - 0.024 * saw2))
				           * step(0.02, jrl.x) * step(jrl.x, 0.24);
				/* Bright white teeth, gated by the gape (added straight to the
				   output accumulator so glow scaling can't dim them): */
				float biteTelegraph = smoothstep(0.14, 0.22, fightPhase) *
				                      (1.0 - smoothstep(0.32, 0.48, fightPhase));
				float biteSnapArg = (fightPhase - 0.28) / 0.030;
				float biteSnap = exp(-biteSnapArg * biteSnapArg);
				float teeth = (rowU + rowL) * smoothstep(0.12, 0.5, mouthOpen);
				totalRim += vec3(1.0, 1.0, 1.0) * teeth * (1.5 + 1.2 * biteTelegraph + 1.8 * biteSnap);
				}

			/* SWALLOW THROAT GLOW: once the squid is being eaten, mark the
			   mouth/gullet with a small luminous dark oval so the disappearance
			   has a clear destination on the whale. */
			float swallowBeat = smoothstep(0.50, 0.58, fightPhase) *
			                    (1.0 - smoothstep(0.98, 1.0, fightPhase));
			if(swallowBeat > 0.001)
				{
				vec2 tq = (lp - vec2(0.23, -0.04)) * vec2(1.8, 4.0);
				float throat = exp(-dot(tq, tq) * 7.0);
				totalDark = max(totalDark, throat * swallowBeat * 0.22);
				totalRim += vec3(0.70, 1.0, 0.90) * throat * swallowBeat * 0.75;
				}
			}
		else
			{
			/* KRAKEN EYE SPOTS: a symmetric pair of glowing points on the
			   mantle flanks (±Y), steady low glow that brightens on fight. */
			vec2  eL   = lp - vec2(-0.30,  0.055);
			vec2  eR   = lp - vec2(-0.30, -0.055);
			float eye  = exp(-dot(eL, eL) * 700.0) + exp(-dot(eR, eR) * 700.0);
			accent += eye * (0.5 + 0.8 * fightFlash);
			accent *= swallowVisible;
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

		/* Dedicated forward grapple tendrils for the squid. The stock squid
		   arms fan from its rear; these extra capsules lash toward +X, where
		   the CPU points the squid during the grapple beat. */
		if(species > 0.5 && grapple > 0.001)
			{
			for(int g = 0; g < 3; g++)
				{
				float fg = float(g);
				float lane = (fg - 1.0) * 0.10;
				float reach = 0.22 + 1.15 * grapple;
				float u = clamp((lp.x + 0.22) / reach, 0.0, 1.0);
				vec2 gp = lp;
				gp.y -= lane * (1.0 - 0.45 * u)
				      + 0.055 * weakMotion * sin(8.0 * u - waterAnimationTime * 10.0 * weakMotion + fg * 2.1) * u * grapple;
				float td = sdSegment(gp, vec2(-0.22, lane), vec2(-0.22 + reach, lane * 0.22)) * scale;
				float tendril = smoothstep(1.25, 0.0, td) * grapple * (0.45 + 0.55 * fightFlash);
				totalRim += mix(rimColor, vec3(1.0), 0.35) * tendril * 1.35;
				}
			}

		if(species > 0.5 && ingest > 0.001)
			{
			vec3 edgeColor = mix(rimColor, vec3(0.75, 1.0, 0.85), 0.65);
			totalRim += edgeColor * swallowEdge * glowParam * 2.2;
			totalDark = max(totalDark, (1.0 - swallowVisible) * ingest * 0.18);
			}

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

	/* --- GULL SHADOWS ---
	   3 birds circling above the water, composited LAST (after the whole
	   creature/fish composite) so their shadows fall over everything.  Pure
	   darkening — no colour contribution.  Sprite path only; gulls have no
	   SDF fallback, so they simply do not exist when sprites are off.  This
	   sits after the darknessGate early-out above, so gull shadows appear
	   only over the darker water/abyss where the rest of the overlay shows. */
	if(abyssUseSprites == 1)
		{
		for(int gi = 0; gi < 3; gi++)
			{
			vec4  gPos   = abyssGullPos[gi];
			float gScale = gPos.w;
			vec2  gDelta = fragWaterTexCoord - gPos.xy;
			/* Same rotate-by-heading math as creatures (+X = heading). */
			vec2  glp    = rotateInv(gDelta, gPos.z) / gScale;
			vec2  gUV    = vec2(0.5 + 0.5 * glp.x, 0.5 - 0.5 * glp.y);
			if(gUV.x >= 0.0 && gUV.x <= 1.0 &&
			   gUV.y >= 0.0 && gUV.y <= 1.0)
				{
				vec4 gr = abyssGullRect[gi];
				vec2 uv = mix(gr.xy, gr.zw, gUV);
				vec4 g  = texture2D(abyssAtlas, uv);
				baseColor.rgb *= (1.0 - 0.55 * g.a);
				}
			}
		}
	}
