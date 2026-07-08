# AR-Sandbox Shadertoy Adapter Shaders

Files in this directory are local Shadertoy-style fragment shaders.

Each file must define:

```glsl
void mainImage(out vec4 fragColor, in vec2 fragCoord)
```

Do not define `main()`. The C++ adapter wraps the file and provides standard
Shadertoy uniforms such as `iResolution`, `iTime`, `iMouse`, and `iChannel0..3`.

Compatibility notes:

- Use desktop GLSL 1.20-friendly syntax.
- Use `texture2D(iChannelN, uv)` for channels.
- Do not include GLSL ES `precision` lines.
- Channels use normalized UVs.
- Keep heavy raymarchers at low adapter resolution.

Attribution:

If a file is adapted from Shadertoy, include title, author, URL, license, and
adaptation notes in the header.
