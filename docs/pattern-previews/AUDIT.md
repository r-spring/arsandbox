# Kernel physics audit — pattern previews

Two independent adversarial reviewers (sonnet) read `sim.py` and checked each of the 12
kernels for **(a) faithfulness** — does it recognizably implement the named algorithm? — and
**(b) real coupling** — does terrain elevation actually enter the update rule, so the pattern
genuinely reacts to height rather than being decorative? Verdict: **12/12 have real, non-cosmetic
height coupling; 11/12 faithful to their named algorithm.** One major and one minor finding were
**fixed**; the rest are disclosed caveats appropriate to illustrative previews.

## Fixed after the audit

- **#3 Noise — curl term was not a curl (major).** `np.gradient(pot)` is the raw (irrotational)
  gradient — potential flow, the opposite of curl noise. Fixed to the rotated gradient
  `(∂φ/∂y, −∂φ/∂x)`, which is genuinely divergence-free. fBm + slope domain-warp were already correct.
- **#5 Sandpile — mass was not conserved (minor→fixed).** The topple removed `T` grains (4 or 5) but
  distributed only 4, a silent elevation-tied sink; and the toroidal grid had no boundary drain, so
  total mass grew without bound (mean grain height → 23 by frame 46) and the display saturated. Now:
  Abelian topple removes exactly 4 and distributes 4, with an **open-boundary sink + mild bulk
  dissipation** balancing a sparse drive — a standard driven-dissipative SOC setup that holds a stable
  near-critical state (mean ≈ 1.5, flat across frames).

## Disclosed caveats (kept as-is — acceptable for illustrative previews)

- **#1 Erosion** — pit cells (no lower neighbour) become self-loops bounded only by the 1e6 clamp, and
  the 90-pass Jacobi accumulation can under-converge for flow paths longer than ~90 cells. Cosmetically
  fine at this grid; a production version would need pit-filling + more passes.
- **#2 FHN** — coupling is single-parameter (only the offset `a` follows elevation; diffusion/`b`/`ε`
  fixed). Real, but narrower than "regime follows height" fully implies.
- **#4 Excitable** — firing is stochastic (`p` per excited neighbour) rather than the classical
  deterministic Greenberg–Hastings rule. Defensible variant; elevation genuinely gates `p` and the
  deep-water barrier.
- **#6 CyclicDLA** — uniform stochastic perimeter accretion with age-decay; it has no diffusing walkers
  or harmonic-measure screening, so read literally it is closer to **Eden growth** than true DLA. Label
  hedges "DLA-style / grid aggregation". Elevation sets local stick probability — real coupling.
- **#8 DBM** — the per-substep `phi += 0.06*(e−0.5)` bias turns the homogeneous Laplace solve into a
  quasi-Poisson one. This is the intended elevation anisotropy; it departs from canonical zero-source DBM.
- **#12 Space colonization** — elevation enters only through attractor density at reset and again at the
  dig frame (snapshot coupling), not continuously; between those instants branch mechanics are
  height-blind. Faithful space-colonization otherwise.

Kernels **#7 Venation (Gray-Scott worm regime), #9 Ulam–Warburton, #10 Physarum, #11 SmoothLife**
were rated fully faithful with real coupling and no caveats.

*Reminder: these are CPU previews to judge look + height response, not the production GPU shaders. The
research report (`../../research-fractal-height-systems-2026-07-05.md`) carries the fragment-shader
feasibility verdicts and citations.*
