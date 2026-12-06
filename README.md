# AR Sandbox: extended fork

This is a personal fork of the **Augmented Reality Sandbox (SARndbox)** by
**Dr. Oliver Kreylos** (UC Davis). All of the core application (the Kinect
scanning, the elevation model, projector calibration, the topographic
rendering and the shallow-water simulation) is his work. This fork adds
exhibit features on top of SARndbox 5.1.

## Original project and credit

The AR Sandbox was created by Oliver Kreylos at the UC Davis W.M. Keck
Center for Active Visualization in the Earth Sciences (KeckCAVES), with
support from the National Science Foundation. Please use and credit the
original:

- Upstream source: https://github.com/vrui-vr/arsandbox
- Documentation: https://vrui-vr.github.io/arsandbox/
- Project page: https://web.cs.ucdavis.edu/~okreylos/ResDev/SARndbox/
- Vrui VR toolkit (required): https://github.com/vrui-vr/vrui
- Kinect 3D Video Capture Project (required): https://github.com/vrui-vr/kinect
- Oliver Kreylos's blog: https://doc-ok.org/

The original README, with build and installation instructions, is kept
unchanged in [README](README), and the upstream change log in
[HISTORY](HISTORY). If you want a standard AR Sandbox, use the upstream
repository, not this fork.

## What this fork adds

- Curated "worlds": colormap and effect presets, with scripts to switch
  between them and an auto-cycle mode.
- Fist-bump energy wave, hand halos and other interaction effects.
- GPU overlays: height-coupled reaction-diffusion, a Physarum (slime mould)
  network, a crust field, and a Shadertoy-style shader adapter.
- "Into the Deep": a whale and squid creature game that plays over the deep
  parts of the sand.
- Mouse sand sculpting, an arcade-button daemon, and a live tuning console.
- A synthetic Kinect stream (`tools/run-synth.sh`) to run the whole thing
  with no hardware.

The engineering reference for these additions is
[AR-Sandbox-KnowledgeBase.md](AR-Sandbox-KnowledgeBase.md). Some paths in
the docs and config files point at the author's own machine and need
changing for yours.

## Building

Same as upstream: install Vrui 14.1 and Kinect 5.1, then

```
make config
make VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make
```

The repository path must not contain a space; Vrui's make system breaks on
one.

## License

The AR Sandbox is free software under the GNU General Public License,
version 2 or later (see [COPYING](COPYING)). The additions in this fork are
released under the same license.

Third-party 3D models and their licenses are listed in
[assets/sprites-src/SOURCES.md](assets/sprites-src/SOURCES.md) and
[assets/squid/license.txt](assets/squid/license.txt). The sperm whale model
and the sprite frames rendered from it are CC BY-NC-SA 4.0, so they may not
be used commercially.
