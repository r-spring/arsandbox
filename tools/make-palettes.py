#!/usr/bin/env python3
# ======================================================================
# make-palettes.py  --  "Into the Deep" VIVID elevation-colormap
#                       generator for the AR Sandbox.
#
# DESIGN (2026-07-10 user spec, v2 -- "themed rainbow"):
#   The previous generator built each world from a two-hue OKLab
#   "perceptual spine" (primary + accent, smooth tonal gradient). On the
#   physical projector that read as WASHED OUT, so it was replaced with
#   hand-picked sRGB stops in the spirit of the vanilla SARndbox default
#   colormap (the classic vivid blue->cyan->green->yellow->orange->red
#   terrain rainbow: saturated, punchy, crisp steps between hue families).
#
#   Rules every world follows:
#     * 11 stops on the shared elevation anchors (below), UNCHANGED from
#       the previous generator.
#     * AT LEAST 5 clearly distinct hue families across the stops
#       (verified at generation time: >=5 stops pairwise >=25 deg apart
#       in HSV hue among the saturated stops).
#     * HIGH CONTRAST: strong hue and value steps between adjacent stops
#       so contour bands read sharply on sand. Most stops are vivid
#       (HSV S >= ~0.7); the shoreline may be a readable sand tone and
#       the summit may go near-white for peak contrast.
#     * MAX BRIGHTNESS ON LAND (2026-07-10 exhibit-owner direction,
#       verbatim: "we absolutely dont want shade, we want it as bright
#       as possible" -- this REVOKED a short-lived same-day mid-luma
#       "brightness budget"). Land/shore stops (idx 6-10) run at full
#       value AND saturation: bright gold, hot coral, electric green,
#       brilliant white summits. Self-verify asserts the inverse floor
#       (mean luma of idx 6-10 >= 0.5) so the set can't quietly drift
#       dim again. Exception that still wins: on the abyss worlds the
#       idx-6 stop sits at elev -0.1 (underwater) and keeps the
#       creature gate's luma <= 0.5.
#     * THEME identity is kept per world (Lagoon = tropical reef,
#       KelpForest = greens, Vents = volcanic heat, ...) but expressed as
#       a themed rainbow instead of a two-tone wash. Contrast accent
#       bands (e.g. the mineral-teal band above the Vents shoreline) are
#       deliberate.
#
# CREATURE GATE (functional constraint, verified at generation time):
#   The abyss-game creature overlay (SurfaceAddAbyss.fs) gates rendering
#   on the luma of the base map, so for the ABYSS_STRETCH_WORLDS (Abyss,
#   Bioluminescence, TwilightZone):
#     * every stop below -3 cm keeps Rec.601 luma <= 0.35, and
#     * stops in -3..0 cm keep luma <= 0.50,
#   so creatures stay visible over dug water. Dark != desaturated: the
#   deep stops are rich saturated navy/violet/teal, just DARK. For the
#   non-abyss worlds the deep water is still the darkest stop of the
#   ramp (a contrast anchor), but its exact luma is free.
#
# OUTPUT FORMAT:  SARndbox .cpt = plain lines "<elev> <R> <G> <B>",
#   elevations ASCENDING, RGB in 0..255. The parser (ElevationColorMap.cpp,
#   IO::ValueSource with setPunctuation("\n")) reads four numbers per line
#   and does NOT tolerate '#' comment lines -- readNumber() would throw.
#   Therefore the generated .cpt files carry NO header comment; this
#   generator script IS the documentation. (Verified against the parser.)
#
# WORLD SET: the six "Into the Deep" worlds plus, since the 2026-07-10
#   follow-up, the five formerly hand-authored arcade worlds
#   (ArcticCrystal, VolcanicInferno, AlienToxic, InvertedNeon,
#   NeonRainbow) -- all now generated here with the same vivid >=5-hue
#   treatment, on the standard ANCHORS keys (none are abyss-stretched).
#   NOT generated here: VanillaTopo, HeightColorMap, ClassicRainbow,
#   PastelRainbow, NebulaRealm.
#
# Deterministic: no randomness, no time, no network. Same input -> same
# bytes. Run:  python3 tools/make-palettes.py
# (Writes etc/<World>.cpt, prints the bin/*.sh waterColor hints, then
# self-verifies the hue-count / creature-gate / anchor invariants.)
# ======================================================================

import colorsys
import os

# ----------------------------------------------------------------------
# ELEVATION ANCHORS (cm), ASCENDING -- frozen, shared by every world.
# ----------------------------------------------------------------------
# Land uncompressed 2026-07-10: more sand was added to the production box,
# so the land side is back to the original +25 summit. The WATER side stays
# at -10: sea level is a calibrated plane and the box floor is unchanged, so
# digs still bottom out ~10 cm below shoreline — and the abyss creature
# overlay's darkness gate (SurfaceAddAbyss.fs, luma<0.5) needs reachable
# digs to land in the dark deep-water stops. (History: compressed to
# -8..+12 on 2026-07-09, relaxed to -10..+15, briefly full -30..+25 which
# broke the squid gate.)
#   deep .......... -10, -6.67, -5
#   mid water ..... -2.67, -1.67
#   just below .... -0.33
#   shoreline ..... 0
#   just above .... +2  (the accent "glow" band)
#   land .......... +8, +15
#   peak .......... +25
ANCHORS = [-10.0, -6.67, -5.0, -2.67, -1.67, -0.33, 0.0, 2.0, 8.0, 15.0, 25.0]

# Abyss-game worlds: the underwater gradient is stretched across 2/3 of the
# ramp (elev -10..0) and land is compressed into the top 1/3, so depth
# detail dominates where the creatures swim (user spec 2026-07-10). Water
# keys match the physical dig range; land keys x(25/15) for the added sand.
# Same 11 color stops; only the elevation keys move.
ABYSS_ANCHORS = [-10.0, -8.35, -6.7, -5.05, -3.4, -1.75, -0.1, 4.0, 11.0, 18.0, 25.0]
ABYSS_STRETCH_WORLDS = {"Abyss", "Bioluminescence", "TwilightZone"}

# ----------------------------------------------------------------------
# PER-WORLD STOP TABLES
# ----------------------------------------------------------------------
# 11 hand-picked sRGB stops per world, deep -> peak, one per anchor.
# Stop roles by index:
#   0-2  deep water        (darkest; abyss worlds: luma <= 0.35 here and
#                           through idx 4 on the stretched anchors)
#   3-5  mid / shallow water
#   6    shoreline
#   7    just-above-water accent band (the "glow" / contrast band)
#   8-9  land
#   10   summit (bright, near-white for contrast)
WORLDS = {
    # -- Coral lagoon: tropical reef rainbow ----------------------------
    #    navy abyss -> vivid blue -> azure -> turquoise -> spring green
    #    -> lime shallows -> golden sand -> coral-red band -> palm green
    #    -> hibiscus pink -> white-sand summit.
    "CoralLagoon": [
        (0, 20, 90),      # deep navy
        (0, 70, 210),     # vivid blue
        (0, 150, 255),    # azure
        (0, 230, 210),    # turquoise
        (0, 255, 130),    # spring green
        (150, 255, 60),   # lime shallows
        (255, 225, 110),  # golden sand shoreline
        (255, 60, 30),    # coral-red accent band
        (20, 190, 60),    # palm green
        (255, 50, 160),   # hibiscus pink
        (255, 245, 215),  # white-sand summit
    ],
    # -- Kelp forest: green-dominated, urchin-violet accent -------------
    #    ocean navy -> deep teal -> sea green -> emerald -> bright grass
    #    -> chartreuse shallows -> sandy gold -> urchin violet band ->
    #    amber -> burnt orange -> pale-gold summit.
    "KelpForest": [
        (5, 20, 60),      # dark ocean navy
        (0, 70, 110),     # deep teal
        (0, 135, 105),    # sea green
        (0, 185, 70),     # emerald
        (90, 225, 25),    # bright grass green
        (195, 255, 0),    # chartreuse shallows
        (250, 230, 130),  # sandy gold shoreline
        (170, 60, 255),   # urchin violet accent band
        (255, 170, 0),    # amber
        (230, 70, 20),    # burnt orange
        (255, 250, 210),  # pale-gold summit
    ],
    # -- Twilight zone: dark cold depths -> dusk-sky land ----------------
    #    (abyss anchors + creature gate) black-violet -> indigo ->
    #    ultramarine -> blue -> dark teal-blue -> teal -> sea green,
    #    then the dusk sky: magenta -> sunset orange -> gold -> moon white.
    "TwilightZone": [
        (10, 0, 50),      # black-violet          luma 0.03
        (45, 0, 115),     # indigo                luma 0.10
        (25, 30, 165),    # ultramarine           luma 0.17
        (0, 75, 195),     # blue                  luma 0.26
        (0, 115, 165),    # dark teal-blue        luma 0.34
        (0, 170, 160),    # teal (light shafts)   luma 0.46
        (0, 190, 120),    # sea green             luma 0.49
        (230, 0, 180),    # dusk magenta band
        (255, 120, 0),    # sunset orange
        (255, 205, 0),    # gold
        (255, 248, 230),  # moon-white summit
    ],
    # -- Bioluminescence: THE SHOWPIECE, cyan/magenta glow ---------------
    #    (abyss anchors + creature gate) near-black violet -> deep purple
    #    -> dark magenta -> cerulean -> dark teal -> bright teal ->
    #    biolum green, then hot magenta band -> electric cyan ->
    #    plankton chartreuse -> white-cyan summit.
    "Bioluminescence": [
        (5, 0, 40),       # near-black violet     luma 0.02
        (70, 0, 120),     # deep purple           luma 0.11
        (130, 0, 110),    # dark magenta          luma 0.20
        (0, 70, 150),     # cerulean              luma 0.23
        (0, 110, 110),    # dark teal             luma 0.30
        (0, 160, 140),    # bright teal           luma 0.43
        (0, 190, 90),     # biolum green          luma 0.48
        (255, 0, 200),    # hot magenta band
        (0, 230, 255),    # electric cyan
        (150, 255, 40),   # plankton chartreuse
        (230, 255, 255),  # white-cyan summit
    ],
    # -- Hydrothermal vents: volcanic heat + mineral-teal accent ---------
    #    black basalt -> deep crimson -> red -> magma orange -> bright
    #    orange -> golden yellow -> sulfur sand -> mineral teal band ->
    #    vent-fluid magenta -> sulfur yellow -> white-hot summit.
    "HydrothermalVents": [
        (40, 0, 0),       # black basalt
        (120, 0, 10),     # deep crimson
        (200, 20, 0),     # red
        (255, 60, 0),     # magma orange
        (255, 150, 0),    # bright orange
        (255, 215, 0),    # golden yellow
        (255, 235, 130),  # sulfur sand shoreline
        (0, 220, 180),    # mineral teal accent band
        (255, 0, 140),    # vent-fluid magenta
        (250, 255, 0),    # sulfur yellow
        (255, 255, 235),  # white-hot summit
    ],
    # -- Abyss: cold black-violet depths, ghost-light land ---------------
    #    (abyss anchors + creature gate) black-violet -> dark violet ->
    #    deep blue -> ocean blue -> dark teal -> teal -> sea green, then
    #    ghost violet band -> icy cyan -> anglerfish magenta -> ghost white.
    "Abyss": [
        (8, 0, 35),       # black-violet          luma 0.03
        (35, 0, 90),      # dark violet           luma 0.08
        (10, 25, 140),    # deep blue             luma 0.13
        (0, 80, 160),     # ocean blue            luma 0.26
        (0, 120, 130),    # dark teal             luma 0.33
        (0, 165, 150),    # teal                  luma 0.45
        (0, 185, 110),    # sea green             luma 0.48
        (165, 70, 255),   # ghost violet band
        (60, 225, 255),   # icy cyan
        (255, 60, 220),   # anglerfish magenta
        (235, 240, 255),  # ghost-white summit
    ],
    # ------------------------------------------------------------------
    # Arcade worlds folded in 2026-07-10 (formerly hand-authored .cpt
    # files with stale elevation keys). All non-abyss: free deep luma,
    # deepest stop darkest, standard ANCHORS keys.
    # ------------------------------------------------------------------
    # -- Arctic crystal: glacial ice with a sun-gold flare ---------------
    #    glacial navy -> deep glacial blue -> bright blue -> cyan ->
    #    aquamarine -> white-blue shallows -> pale ice shoreline ->
    #    sun-gold band -> crystal violet -> ice pink -> brilliant white.
    "ArcticCrystal": [
        (5, 15, 70),      # darkest glacial navy
        (0, 60, 180),     # deep glacial blue
        (0, 130, 230),    # bright blue
        (0, 200, 255),    # cyan
        (0, 255, 200),    # aquamarine
        (140, 240, 255),  # white-blue shallows
        (225, 240, 255),  # pale ice shoreline
        (255, 180, 0),    # sun-gold accent band
        (150, 80, 255),   # crystal violet
        (255, 130, 200),  # ice pink
        (255, 255, 255),  # brilliant white summit
    ],
    # -- Volcanic inferno: hotter / more yellow-orange than Vents --------
    #    (Vents is red + mineral teal + magenta; Inferno rides the
    #    black->red->orange->gold heat ramp, cools through an electric-
    #    cyan band and a bright silver-ash land step, then reignites
    #    violet.)
    "VolcanicInferno": [
        (30, 0, 5),       # black basalt
        (110, 0, 0),      # deep crimson
        (200, 0, 0),      # red
        (255, 128, 0),    # orange
        (255, 180, 0),    # amber
        (255, 235, 0),    # gold
        (255, 245, 150),  # molten-gold shoreline
        (0, 190, 255),    # electric cyan accent band
        (210, 210, 215),  # silver-ash step
        (200, 0, 255),    # violet plasma
        (255, 255, 240),  # white-hot summit
    ],
    # -- Alien toxic: bog violets into acid greens ------------------------
    #    dark violet bog -> violet -> dark bog green -> toxic green ->
    #    acid green -> chartreuse -> sickly pale shoreline -> magenta
    #    band -> sickly yellow -> hazard orange -> pale toxic glow.
    "AlienToxic": [
        (20, 0, 40),      # dark violet bog
        (60, 0, 110),     # violet
        (0, 60, 30),      # dark bog green
        (0, 130, 40),     # toxic green
        (60, 200, 0),     # acid green
        (150, 255, 0),    # chartreuse
        (220, 230, 90),   # sickly pale shoreline
        (220, 0, 255),    # magenta/purple accent band
        (255, 230, 0),    # sickly yellow
        (255, 120, 0),    # hazard orange
        (235, 255, 200),  # pale toxic-glow summit
    ],
    # -- Inverted neon: hard neon steps on black --------------------------
    #    near-black -> dark violet -> electric blue -> hot pink -> neon
    #    green -> cyan -> white line at shore -> neon yellow -> magenta
    #    -> neon orange-red -> white. Max contrast between neighbours.
    "InvertedNeon": [
        (10, 0, 20),      # near-black
        (60, 0, 130),     # dark violet
        (0, 50, 220),     # electric blue
        (255, 0, 150),    # hot pink
        (0, 255, 60),     # neon green
        (0, 220, 255),    # cyan
        (230, 230, 230),  # white shoreline line
        (255, 230, 0),    # neon yellow band
        (255, 0, 255),    # magenta
        (255, 60, 0),     # neon orange-red
        (255, 255, 255),  # white summit
    ],
    # -- Neon rainbow: the full spectrum, deep violet to hot magenta ------
    #    spectral order across all 11 stops, full-value vivid throughout;
    #    the summit closes the wheel at hot magenta.
    "NeonRainbow": [
        (35, 0, 70),      # deep violet (dark)
        (90, 0, 220),     # electric violet
        (0, 60, 255),     # electric blue
        (0, 170, 255),    # azure
        (0, 255, 230),    # cyan
        (0, 255, 100),    # spring green
        (120, 255, 0),    # lime shoreline
        (255, 255, 0),    # yellow band
        (255, 140, 0),    # orange
        (255, 20, 0),     # red
        (255, 0, 180),    # hot magenta summit (spectral end)
    ],
}

# One-line theme labels (documentation / console output only).
THEMES = {
    "CoralLagoon": "tropical reef rainbow",
    "KelpForest": "kelp greens + urchin violet",
    "TwilightZone": "cold indigo depths, dusk-sky land",
    "Bioluminescence": "cyan/magenta glow showpiece",
    "HydrothermalVents": "volcanic heat + mineral teal",
    "Abyss": "black-violet cold, ghost-light land",
    "ArcticCrystal": "glacial ice + sun-gold flare",
    "VolcanicInferno": "molten heat ramp + cyan/ash breaks",
    "AlienToxic": "bog violet into acid green",
    "InvertedNeon": "hard neon steps on black",
    "NeonRainbow": "full spectral neon",
}


# ----------------------------------------------------------------------
# Generation
# ----------------------------------------------------------------------

def build_world(name):
    stops = WORLDS[name]
    anchors = ABYSS_ANCHORS if name in ABYSS_STRETCH_WORLDS else ANCHORS
    assert len(stops) == len(anchors) == 11, f"{name}: need 11 stops"
    rows = [(elev, r, g, b) for elev, (r, g, b) in zip(anchors, stops)]
    for i in range(1, len(rows)):
        assert rows[i][0] > rows[i - 1][0], f"{name}: elevations not ascending"
    return rows


def format_cpt(rows):
    lines = []
    for elev, r, g, b in rows:
        # Match the existing files' visual layout: right-aligned elev,
        # then three 3-wide RGB columns. Numbers-only, newline-terminated.
        lines.append(f"{elev:6.1f} {r:5d} {g:4d} {b:4d}")
    return "\n".join(lines) + "\n"


def water_colors(name):
    """Palette-consistent (waterColor, waterReflectionColor) for a world.

    waterColor           = the world's second deep stop (idx 1) -- a dark,
                           saturated body of the world's own water.
    waterReflectionColor = the accent/glow band (idx 7) lifted 35% toward
                           white -- the shimmer that plays on the surface.
    These are the values written into the bin/<world>.sh control scripts
    (waterColor / waterReflectionColor lines). Regenerating and diffing keeps
    the scripts in lockstep with the colormaps.
    """
    stops = WORLDS[name]
    water = tuple(c / 255.0 for c in stops[1])
    refl = tuple((c + (255.0 - c) * 0.35) / 255.0 for c in stops[7])
    return water, refl


# ----------------------------------------------------------------------
# Self-verification (runs on every generation)
# ----------------------------------------------------------------------

# Frozen copies of the spec'd elevation keys -- guards against accidental
# edits to the ANCHORS constants above.
_EXPECT_ANCHORS = [-10.0, -6.67, -5.0, -2.67, -1.67, -0.33, 0.0, 2.0, 8.0, 15.0, 25.0]
_EXPECT_ABYSS = [-10.0, -8.35, -6.7, -5.05, -3.4, -1.75, -0.1, 4.0, 11.0, 18.0, 25.0]

MIN_HUE_FAMILIES = 5      # >= 5 clearly distinct colours per world
HUE_SEP_DEG = 25.0        # "distinct" = HSV hue >= 25 deg apart, pairwise
VIVID_S = 0.4             # stops counted for hue families: saturated ...
VIVID_V = 0.15            # ... and bright enough for hue to read


def luma601(rgb):
    r, g, b = rgb
    return (0.299 * r + 0.587 * g + 0.114 * b) / 255.0


def _hue_sv(rgb):
    h, s, v = colorsys.rgb_to_hsv(rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0)
    return h * 360.0, s, v


def distinct_hue_count(stops, min_sep=HUE_SEP_DEG):
    """Largest subset of vivid stops whose hues are pairwise >= min_sep
    apart on the hue circle (greedy sweep from every start; exact enough
    for 11 stops and deterministic)."""
    hues = []
    for rgb in stops:
        h, s, v = _hue_sv(rgb)
        if s >= VIVID_S and v >= VIVID_V:
            hues.append(h)
    hs = sorted(hues)
    best = 0
    for start in range(len(hs)):
        rot = hs[start:] + [h + 360.0 for h in hs[:start]]
        picked = [rot[0]]
        for h in rot[1:]:
            if h - picked[-1] >= min_sep and (picked[0] + 360.0) - h >= min_sep:
                picked.append(h)
        best = max(best, len(picked))
    return best


def verify(results):
    """Assert the design invariants on the generated rows. `results` is
    {name: rows}. Prints one PASS line per check; raises on violation."""
    for name, rows in results.items():
        stops = [(r, g, b) for _, r, g, b in rows]
        elevs = [e for e, _, _, _ in rows]

        # (c) elevation keys: frozen, ascending.
        expect = _EXPECT_ABYSS if name in ABYSS_STRETCH_WORLDS else _EXPECT_ANCHORS
        assert elevs == expect, f"{name}: elevation keys changed: {elevs}"
        assert all(b > a for a, b in zip(elevs, elevs[1:])), f"{name}: not ascending"

        # (a) >= 5 distinct hue families among the vivid stops.
        n = distinct_hue_count(stops)
        assert n >= MIN_HUE_FAMILIES, (
            f"{name}: only {n} distinct hue families (need {MIN_HUE_FAMILIES})")

        # (d) max-brightness floor ("we absolutely dont want shade, we
        # want it as bright as possible", 2026-07-10): land/shore stops
        # (idx 6-10) must average bright -- mean Rec.601 luma >= 0.5 --
        # so nobody re-dims the land side by accident. Individual stops
        # may be lower (a full-value violet or magenta is intrinsically
        # low-luma); the mean catches systematic dimming.
        land_mean = sum(luma601(stops[i]) for i in (6, 7, 8, 9, 10)) / 5.0
        assert land_mean >= 0.5, (
            f"{name}: land stops idx6-10 mean luma {land_mean:.3f} < 0.5 "
            f"(max-brightness floor)")

        # (b) creature gate for the abyss-stretch worlds.
        if name in ABYSS_STRETCH_WORLDS:
            for (elev, r, g, b) in rows:
                y = luma601((r, g, b))
                if elev < -3.0:
                    assert y <= 0.35, (
                        f"{name} @ {elev}: luma {y:.3f} > 0.35 (creature gate)")
                elif elev < 0.0:
                    assert y <= 0.50, (
                        f"{name} @ {elev}: luma {y:.3f} > 0.50 (creature gate)")
        else:
            # Non-abyss worlds: deep water is the darkest stop of the ramp.
            lumas = [luma601(s) for s in stops]
            assert lumas[0] == min(lumas), (
                f"{name}: deepest stop is not the darkest (lumas {lumas})")

        deep_max = max(luma601(s) for e, *s in [
            (e, r, g, b) for e, r, g, b in rows if e < -3.0]) if any(
            e < -3.0 for e, _, _, _ in rows) else 0.0
        print(f"PASS {name}: {n} distinct hue families; keys frozen; "
              f"max luma below -3cm = {deep_max:.3f}; "
              f"land mean luma {land_mean:.2f} (>=0.5); "
              f"summit {luma601(stops[10]):.2f}")


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    etc = os.path.normpath(os.path.join(here, "..", "etc"))
    results = {}
    for name in WORLDS:
        rows = build_world(name)
        results[name] = rows
        path = os.path.join(etc, name + ".cpt")
        with open(path, "w") as f:
            f.write(format_cpt(rows))
        water, refl = water_colors(name)
        print(f"wrote {path}  ({THEMES[name]}, {len(rows)} stops)")
        print(f"    bin/*.sh:  waterColor {water[0]:.2f} {water[1]:.2f} "
              f"{water[2]:.2f}   waterReflectionColor {refl[0]:.2f} "
              f"{refl[1]:.2f} {refl[2]:.2f}")
    verify(results)


if __name__ == "__main__":
    main()
