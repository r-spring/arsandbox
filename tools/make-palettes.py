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
#   Bioluminescence, TwilightZone, plus -- promoted 2026-07-11 --
#   ElectricStorm and EmeraldCircuit):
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
#   2026-07-11 adds five EXTREME-CONTRAST worlds (ObsidianGold,
#   ElectricStorm, CrimsonEclipse, EmeraldCircuit, PrismShock) -- see the
#   EXTREME_CONTRAST_WORLDS section of the stop tables; those five also
#   self-verify a mean |adjacent luma step| >= 0.25 slam invariant.
#   Same-day follow-up (exhibit owner): ElectricStorm and EmeraldCircuit
#   were PROMOTED to abyss worlds (the whale/squid game runs there) --
#   stretched anchors + dark gated water ramp; their slam invariant is
#   asserted over the land-side pairs only (see verify() check (e)).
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
ABYSS_STRETCH_WORLDS = {
    "Abyss", "Bioluminescence", "TwilightZone",
    # Promoted 2026-07-11 (exhibit owner): the two extreme-contrast worlds
    # that also host the whale/squid game. Their water side follows the
    # creature gate like the other abyss worlds; their extreme-contrast
    # slam invariant applies to the land side only.
    "ElectricStorm", "EmeraldCircuit",
}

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
    # ------------------------------------------------------------------
    # EXTREME-CONTRAST worlds added 2026-07-11 (exhibit-owner direction:
    # "extremely high contrast"). Identity: adjacent stops SLAM between
    # dark and very bright AND between complementary/clashing hue
    # families -- hard steps, not gradients -- so on sand every elevation
    # band reads as a distinct stripe. Deepest stop stays the darkest
    # (contrast anchor + water readability), saturation is maxed on the
    # colorful stops, and the land brightness floor (idx 6-10 mean luma
    # >= 0.5) is kept by alternating the dark slam stops with very
    # bright ones. Self-verified (these five only): mean |adjacent-stop
    # luma step| >= EXTREME_MIN_MEAN_STEP (0.25).
    #
    # SAME-DAY SPLIT (exhibit-owner follow-up): ElectricStorm and
    # EmeraldCircuit were PROMOTED to abyss worlds (whale/squid game
    # runs there), so they moved to ABYSS_ANCHORS and their WATER side
    # (idx 0-6) now obeys the creature gate -- dark, rich, saturated
    # deeps, no bright water slams. Their extreme-contrast slam is kept
    # on the LAND side (idx 7-10) and verify() asserts their mean-step
    # floor over the land-side pairs (idx 6-10) only; the other three
    # (ObsidianGold, CrimsonEclipse, PrismShock) stay non-abyss on the
    # standard ANCHORS keys with the full-ramp assertion.
    #
    # NOTE the waterColor hint mechanism (idx 1 / idx 7) is unchanged,
    # so the hinted waterColor on the three non-abyss extreme worlds is
    # a BRIGHT stop -- intentional (molten-gold / bone-white / yellow
    # water suits the themes). The two abyss-promoted worlds get dark
    # idx-1 stops, so their hints come out dark like the other abyss
    # worlds' waterColor.
    # ------------------------------------------------------------------
    # -- Obsidian gold: volcanic glass, black <-> molten gold <-> white --
    #    near-black obsidian -> molten gold -> obsidian-blue sheen ->
    #    white-hot -> deep crimson -> molten orange -> white-gold shore ->
    #    deep crimson SLAM band -> molten gold -> dark teal glass sheen ->
    #    white-hot summit.
    "ObsidianGold": [
        (10, 5, 15),      # near-black obsidian   luma 0.03
        (255, 234, 0),    # molten gold           luma 0.84
        (10, 15, 60),     # obsidian-blue sheen   luma 0.07
        (255, 250, 235),  # white-hot             luma 0.98
        (120, 0, 10),     # deep crimson          luma 0.15
        (255, 94, 0),     # molten orange         luma 0.52
        (255, 240, 180),  # white-gold shoreline  luma 0.93
        (120, 0, 10),     # deep crimson SLAM     luma 0.15
        (255, 234, 0),    # molten gold           luma 0.84
        (0, 70, 60),      # dark teal glass sheen luma 0.19
        (255, 255, 245),  # white-hot summit      luma 1.00
    ],
    # -- Electric storm: lightning strikes over a gated storm sea ---------
    #    (abyss anchors + creature gate since the 2026-07-11 promotion)
    #    Water: dark storm navies/violets with dark electric-cyan
    #    accents, rising within the gate. Land keeps the lightning
    #    slam: storm violet SLAM band -> lightning yellow -> hot
    #    magenta -> blinding white summit.
    "ElectricStorm": [
        (5, 8, 30),       # black-navy            luma 0.04
        (40, 0, 95),      # dark storm violet     luma 0.09
        (10, 25, 120),    # deep navy             luma 0.12
        (0, 75, 95),      # dark electric-cyan    luma 0.22
        (110, 20, 220),   # storm violet          luma 0.27
        (0, 130, 150),    # dark electric cyan    luma 0.37
        (0, 175, 170),    # storm teal-cyan       luma 0.48
        (110, 0, 230),    # storm violet SLAM     luma 0.23
        (255, 255, 0),    # lightning yellow      luma 0.89
        (255, 0, 200),    # hot magenta           luma 0.39
        (255, 255, 255),  # blinding white summit luma 1.00
    ],
    # -- Crimson eclipse: pitch black <-> blood crimson <-> bone white ----
    #    pitch black -> bone white -> blood crimson -> bone white ->
    #    eclipse violet -> chromosphere magenta -> bone-white shore ->
    #    solar-flare orange band (the one) -> corona gold -> blood
    #    crimson -> bone-white summit.
    "CrimsonEclipse": [
        (5, 0, 8),        # pitch black           luma 0.01
        (255, 245, 225),  # bone white            luma 0.96
        (140, 0, 20),     # blood crimson         luma 0.17
        (250, 240, 220),  # bone white            luma 0.94
        (75, 0, 130),     # eclipse violet        luma 0.15
        (255, 0, 190),    # chromosphere magenta  luma 0.38
        (255, 250, 235),  # bone-white shoreline  luma 0.98
        (255, 100, 0),    # solar-flare orange    luma 0.53
        (255, 215, 0),    # corona gold           luma 0.79
        (170, 0, 25),     # blood crimson         luma 0.21
        (255, 252, 240),  # bone-white summit     luma 0.99
    ],
    # -- Emerald circuit: PCB over a gated emerald sea ---------------------
    #    (abyss anchors + creature gate since the 2026-07-11 promotion)
    #    Water: near-black board greens / dark emerald / dark solder
    #    blue / dark teal trace, rising within the gate. Land keeps the
    #    slam: hot-magenta SLAM band -> gold contact -> dark emerald ->
    #    white summit.
    "EmeraldCircuit": [
        (0, 12, 6),       # near-black board      luma 0.03
        (0, 45, 20),      # dark emerald          luma 0.11
        (15, 35, 110),    # dark solder-mask blue luma 0.15
        (0, 90, 35),      # dark emerald          luma 0.22
        (0, 85, 100),     # dark teal trace       luma 0.24
        (0, 150, 55),     # emerald               luma 0.37
        (0, 190, 70),     # neon-emerald glow     luma 0.47
        (255, 0, 220),    # hot-magenta SLAM      luma 0.40
        (255, 200, 0),    # gold contact          luma 0.76
        (0, 90, 35),      # dark emerald          luma 0.22
        (255, 255, 255),  # white summit          luma 1.00
    ],
    # -- Prism shock: stacked complementary pairs -------------------------
    #    violet<->yellow low, cyan<->orange mid, green<->magenta high;
    #    white flash at the shoreline and a white summit for maximum
    #    simultaneous-contrast pop.
    "PrismShock": [
        (25, 0, 60),      # dark violet           luma 0.06
        (255, 255, 0),    # pure yellow           luma 0.89
        (60, 0, 130),     # deep violet           luma 0.13
        (255, 245, 0),    # yellow                luma 0.86
        (0, 80, 95),      # dark cyan             luma 0.23
        (255, 120, 0),    # blazing orange        luma 0.58
        (255, 255, 255),  # white-flash shoreline luma 1.00
        (255, 0, 255),    # magenta shock band    luma 0.41
        (50, 255, 0),     # neon green            luma 0.65
        (140, 0, 120),    # deep magenta          luma 0.22
        (255, 255, 255),  # white summit          luma 1.00
    ],
}

# The five 2026-07-11 extreme-contrast worlds: verify() additionally
# asserts mean |adjacent-stop luma step| >= EXTREME_MIN_MEAN_STEP on them
# -- over the full ramp for the non-abyss three, over the land-side pairs
# (idx 6-10) only for the two abyss-promoted ones (ElectricStorm,
# EmeraldCircuit), whose water side is creature-gate dark by necessity.
EXTREME_CONTRAST_WORLDS = {
    "ObsidianGold", "ElectricStorm", "CrimsonEclipse",
    "EmeraldCircuit", "PrismShock",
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
    "ObsidianGold": "extreme contrast: obsidian black <-> molten gold",
    "ElectricStorm": "abyss + extreme contrast: lightning over storm sea",
    "CrimsonEclipse": "extreme contrast: pitch black <-> blood <-> bone",
    "EmeraldCircuit": "abyss + extreme contrast: PCB over emerald sea",
    "PrismShock": "extreme contrast: stacked complementary shocks",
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
EXTREME_MIN_MEAN_STEP = 0.25  # EXTREME_CONTRAST_WORLDS only: mean
                              # |adjacent-stop Rec.601 luma step| floor
                              # (full ramp, or land side for abyss ones)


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

        # (e) extreme-contrast identity (2026-07-11 worlds only): the
        # mean absolute Rec.601 luma step between adjacent stops must
        # stay >= EXTREME_MIN_MEAN_STEP so the bands keep slamming
        # dark <-> bright instead of drifting back into a gradient.
        # Scope split (same-day abyss promotion): on the abyss-stretched
        # extreme worlds (ElectricStorm, EmeraldCircuit) the creature
        # gate forces a dark water ramp, so the floor is asserted over
        # the LAND-side adjacent pairs only (idx 6-10); the non-abyss
        # extreme worlds keep the full-ramp assertion.
        extreme_note = ""
        if name in EXTREME_CONTRAST_WORLDS:
            if name in ABYSS_STRETCH_WORLDS:
                seg, scope = stops[6:], "land idx6-10"
            else:
                seg, scope = stops, "full ramp"
            steps = [abs(luma601(a) - luma601(b))
                     for a, b in zip(seg, seg[1:])]
            mean_step = sum(steps) / len(steps)
            assert mean_step >= EXTREME_MIN_MEAN_STEP, (
                f"{name}: mean adjacent luma step {mean_step:.3f} ({scope}) "
                f"< {EXTREME_MIN_MEAN_STEP} (extreme-contrast floor)")
            extreme_note = f"; mean luma step {mean_step:.2f} ({scope}, >=0.25)"

        deep_max = max(luma601(s) for e, *s in [
            (e, r, g, b) for e, r, g, b in rows if e < -3.0]) if any(
            e < -3.0 for e, _, _, _ in rows) else 0.0
        print(f"PASS {name}: {n} distinct hue families; keys frozen; "
              f"max luma below -3cm = {deep_max:.3f}; "
              f"land mean luma {land_mean:.2f} (>=0.5); "
              f"summit {luma601(stops[10]):.2f}{extreme_note}")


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
