/***********************************************************************
ShadertoyFullscreen.vs - Vertex shader for ShadertoyAdapter fullscreen
offscreen render passes.

The adapter renders a fullscreen quad in normalized device coordinates.
This vertex shader keeps the path deliberately boring: no matrices, no
terrain projection, no fixed-function lighting. The toy pass is just an
offscreen image generator.

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).
***********************************************************************/

void main()
	{
	gl_Position = gl_Vertex;
	}
