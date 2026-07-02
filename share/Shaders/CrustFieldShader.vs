/***********************************************************************
CrustFieldShader.vs - Trivial pass-through vertex shader for the crust
bloom ("sparkling crustaceans") simulation update pass. The update draws a
full-screen quad directly in normalized device coordinates; combined with
a viewport matching the crust grid, gl_FragCoord in the fragment shader
gives sim-grid pixel coordinates suitable for texture2DRect sampling.

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors
Distributed under the GNU General Public License v2 or later, as part of
the Augmented Reality Sandbox (SARndbox).
***********************************************************************/

void main()
	{
	gl_Position=gl_Vertex;
	}
