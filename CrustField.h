/***********************************************************************
CrustField - Class to simulate "sparkling crustaceans" (CrustField): a
bioluminescent crust that blooms on the sand terrain wherever the surface
sits within a configured elevation band and stays undisturbed long enough,
and that dies back wherever the terrain is being reshaped. Rendered as an
additive emissive sparkle overlay on the surface.

Structurally a lightweight sibling of GrowthTable/WaterTable2: a GLObject
that holds per-context GPU state (a ping-ponged RGBA32F cell-centered
grid) and advances it with a fragment-shader update pass each frame,
reading the water table's bathymetry and water fields read-only.

State packing (one texel per cell):
  R = bloom density [0,1], G = stability timer [0,1] (normalized),
  B = bathymetry EMA (cm, for disturbance detection), A = unused (0).

Copyright (c) 2026 Oliver Kreylos / AR-Sandbox contributors

This file is part of the Augmented Reality Sandbox (SARndbox).

The Augmented Reality Sandbox is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the
License, or (at your option) any later version.

The Augmented Reality Sandbox is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.
***********************************************************************/

#ifndef CRUSTFIELD_INCLUDED
#define CRUSTFIELD_INCLUDED

#include <GL/gl.h>
#include <GL/Extensions/GLARBShaderObjects.h>
#include <GL/GLObject.h>
#include <GL/GLContextData.h>

#include "Types.h"
#include "Shader.h"

/* Forward declarations: */
class TextureTracker;
class WaterTable2;
class PhysarumField;

class CrustField:public GLObject
	{
	/* Embedded classes: */
	private:
	struct DataItem:public GLObject::DataItem // Per-OpenGL-context state
		{
		/* Elements: */
		public:
		GLuint stateTextures[2]; // Ping-pong RGBA32F cell-centered state textures (R=bloom,G=timer,B=ema,A=0)
		int current; // Index of the current (most recent) state texture
		GLuint framebufferObject; // Frame buffer with both state textures attached as color attachments 0 and 1
		Shader updateShader; // Crust bloom update shader
		unsigned int resetVersion; // Version of the reset request most recently applied in this context

		/* Constructors and destructors: */
		DataItem(void);
		virtual ~DataItem(void);
		};

	/* Elements: */
	Size size; // Width and height of the crust grid in cells (matches the water table's cell-centered grid)
	const WaterTable2* waterTable; // Water table providing read-only bathymetry and water quantity textures
	GLfloat elevationRange[2]; // Minimum and maximum terrain elevation (world units)
	GLfloat bandCenter; // Elevation (world units) at the center of the bloom band
	GLfloat bandHalfWidth; // Half-width of the bloom band (world units)
	GLfloat bloomTime; // Seconds of undisturbed terrain required for a full bloom
	GLfloat disturbThreshold; // Terrain change (world units) above which the bloom is knocked back
	GLfloat emaAlpha; // Exponential moving-average blend factor for the terrain-disturbance baseline
	const PhysarumField* physarumField; // Slime field sampled for slime->crust suppression (may be 0)
	GLfloat slimeSuppress; // Slime->crust suppression strength
	unsigned int numStepsPerFrame; // Number of bloom substeps to run per rendered frame
	bool enabled; // Flag whether the crust simulation runs and is displayed
	unsigned int resetVersion; // Incremented by reset() to request a clear of the crust state

	/* Constructors and destructors: */
	public:
	CrustField(const Size& sSize,const WaterTable2* sWaterTable); // Creates a crust field of the given cell-centered size, reading fields from the given water table
	virtual ~CrustField(void);

	/* Methods from class GLObject: */
	virtual void initContext(GLContextData& contextData) const;

	/* New methods: */
	const Size& getSize(void) const // Returns the crust grid size
		{
		return size;
		}
	void setElevationRange(GLfloat newMin,GLfloat newMax); // Sets the terrain elevation range; centers the bloom band at the range midpoint
	void setBand(GLfloat newCenter,GLfloat newHalfWidth); // Sets the bloom band center and half-width (world units)
	void setBloomTime(float newBloomTime); // Sets the seconds of undisturbed terrain needed for a full bloom
	void setDisturbThreshold(GLfloat newDisturbThreshold); // Sets the terrain change that knocks back the bloom
	void setEmaAlpha(float newEmaAlpha); // Sets the terrain-baseline EMA blend factor
	void setPhysarumField(const PhysarumField* p){physarumField=p;}
	void setSlimeSuppress(GLfloat v){slimeSuppress=v;}
	void setNumStepsPerFrame(unsigned int newNumStepsPerFrame); // Sets the number of substeps run per frame
	void setEnabled(bool newEnabled); // Enables or disables the crust simulation/overlay
	bool isEnabled(void) const // Returns whether the crust simulation is enabled
		{
		return enabled;
		}
	void reset(void); // Requests that the crust state be cleared on the next step
	void runSteps(GLContextData& contextData,TextureTracker& textureTracker,GLfloat frameTime) const; // Advances the crust simulation using the given real frame time in seconds; no-op if disabled
	GLint bindStateTexture(GLContextData& contextData,TextureTracker& textureTracker,bool linearSampling) const; // Binds the current crust state texture to the next available texture unit; returns the used unit's index
	};

#endif
