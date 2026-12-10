/***********************************************************************
ReactionField - Gray-Scott reaction-diffusion simulation running on the
sandbox terrain. Two chemicals U and V react and diffuse on a GPU grid;
the feed (F) and kill (k) rates are coupled to the terrain ELEVATION, so
the pattern regime changes with height: different bands of the sandbox
grow different textures (spots, coral, worms/stripes). Seeded on demand
(a key press drops a seed at a random spot; the control pipe can seed at
exact coordinates). Rendered as a color overlay on the surface.

Structurally a lightweight sibling of WaterTable2: a GLObject holding a
ping-ponged RGBA32F cell-centered grid advanced by a fragment-shader
update pass each frame, reading the water table's bathymetry read-only.

State packing (one texel per cell): R = U (substrate, rests at 1),
G = V (activator, rests at 0), B = recent-water recovery memory, A = unused.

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

#ifndef REACTIONFIELD_INCLUDED
#define REACTIONFIELD_INCLUDED

#include <vector>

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

class ReactionField:public GLObject
	{
	/* Embedded classes: */
	private:
	struct Seed // A pending seed stamp
		{
		/* Elements: */
		public:
		GLfloat x,y; // Seed center in grid cells
		GLfloat radius; // Seed half-size in grid cells
		bool isWipe; // false = drop activator (seed); true = clear to pure substrate (wipe)
		};

	struct DataItem:public GLObject::DataItem // Per-OpenGL-context state
		{
		/* Elements: */
		public:
		GLuint stateTextures[2]; // Ping-pong RGBA32F cell-centered state textures (R=U,G=V,B=wet recovery)
		GLuint blackTexture; // 1x1 black fallback for the optional Physarum trail sampler
		int current; // Index of the current (most recent) state texture
		GLuint framebufferObject; // Frame buffer with both state textures attached as color attachments 0 and 1
		Shader updateShader; // Gray-Scott update shader
		unsigned int resetVersion; // Version of the reset request most recently applied in this context
		unsigned int appliedSeedCounter; // Total number of seeds this context has already stamped

		/* Constructors and destructors: */
		DataItem(void);
		virtual ~DataItem(void);
		};

	/* Elements: */
	Size size; // Width and height of the reaction grid in cells (matches the water table's cell-centered grid)
	const WaterTable2* waterTable; // Water table providing the read-only bathymetry texture
	const PhysarumField* physarumField; // Optional Physarum trail texture feeding back into reaction rates
	GLfloat elevationRange[2]; // Minimum and maximum terrain elevation (world units)
	GLfloat feedRates[3]; // Gray-Scott feed rate F at low/mid/high elevation
	GLfloat killRates[3]; // Gray-Scott kill rate k at low/mid/high elevation
	GLfloat squidTarget[4]; // xy = squid target in grid cells, z = worm width, w = growth strength
	GLfloat squidWorm[4]; // xy = land anchor in grid cells, zw = moving worm tip
	GLfloat wormElevations[3]; // land source / kill-ramp start / kill-ramp full elevations
	GLfloat trailFeed; // Signed feed-rate contribution from Physarum trail density
	GLfloat trailGraze; // Activator suppression rate from Physarum trail density
	GLfloat timeScale; // Time step multiplier per substep (1 = standard)
	unsigned int numStepsPerFrame; // Number of reaction substeps to run per rendered frame
	bool enabled; // Flag whether the reaction simulation runs and is displayed
	unsigned int resetVersion; // Incremented by reset() to request a clear of the reaction state
	unsigned int snapshotEvery; // Read back reaction state every N runSteps() calls for CPU Physarum sensing
	mutable unsigned int snapshotCounter; // Counts runSteps() calls since construction/reset of the readback cadence
	mutable std::vector<GLfloat> snapshotReadback; // Full-resolution RGBA readback scratch buffer
	mutable std::vector<GLfloat> reactionSnapshot; // Downsampled V-only CPU snapshot
	mutable int snapW,snapH; // Dimensions of reactionSnapshot
	static const unsigned int seedRingSize=16; // Size of the pending-seed ring buffer
	Seed seedRing[seedRingSize]; // Ring buffer of recent seed requests
	unsigned int seedCounter; // Total number of seeds ever requested (ring index = counter%ring size)

	/* Constructors and destructors: */
	public:
	ReactionField(const Size& sSize,const WaterTable2* sWaterTable); // Creates a reaction field of the given cell-centered size, reading the terrain from the given water table
	virtual ~ReactionField(void);

	/* Methods from class GLObject: */
	virtual void initContext(GLContextData& contextData) const;

	/* New methods: */
	const Size& getSize(void) const // Returns the reaction grid size
		{
		return size;
		}
	void setElevationRange(GLfloat newMin,GLfloat newMax); // Sets the terrain elevation range the F/k regimes are mapped across
	void setRegimes(const GLfloat newFeedRates[3],const GLfloat newKillRates[3]); // Sets the F/k anchor values at low/mid/high elevation
	void setBandParams(int band,GLfloat feed,GLfloat kill); // Sets one terrain band's F/k values
	void invertRegimes(void); // Swaps and clamps feed/kill values for all terrain bands
	void setPhysarumField(const PhysarumField* newPhysarumField); // Sets the optional Physarum trail source for GPU reaction coupling
	void setTrailFeed(GLfloat newTrailFeed); // Sets signed Physarum trail -> Gray-Scott feed coupling
	void setTrailGraze(GLfloat newTrailGraze); // Sets Physarum trail -> activator grazing coupling
	void setSquidTarget(GLfloat x,GLfloat y,GLfloat radius,GLfloat strength); // Sets a degenerate abyss target; strength 0 disables worm growth
	void setSquidWorm(GLfloat squidX,GLfloat squidY,GLfloat anchorX,GLfloat anchorY,GLfloat tipX,GLfloat tipY,GLfloat width,GLfloat strength); // Sets the land-anchored abyss worm target
	void setSquidWormElevations(GLfloat landElevation,GLfloat killStartElevation,GLfloat killFullElevation); // Sets the land threshold and progressive deep-kill ramp
	void setTimeScale(GLfloat newTimeScale); // Sets the per-substep time step multiplier
	void setNumStepsPerFrame(unsigned int newNumStepsPerFrame); // Sets the number of substeps run per frame
	void setSnapshotEvery(unsigned int newSnapshotEvery); // Sets the reaction-state CPU readback cadence in runSteps() calls
	void setEnabled(bool newEnabled); // Enables or disables the reaction simulation/overlay
	bool isEnabled(void) const // Returns whether the reaction simulation is enabled
		{
		return enabled;
		}
	bool getReactionSnapshot(const GLfloat*& data,int& w,int& h) const; // Returns the latest downsampled V snapshot for CPU sensing, or false until ready
	void seed(GLfloat x,GLfloat y,GLfloat radius); // Requests a seed stamp at the given grid position
	void wipe(GLfloat x,GLfloat y,GLfloat radius); // Requests a wipe (clear to pure substrate) at the given grid position; the pattern reforms via growth/auto-seed
	void seedRandom(GLfloat radius=4.0f); // Requests a seed stamp at a random grid spot (with a border margin); shared by the rdSeed pipe verb, the random-seed key, and the auto-seeder
	void seedRandom(int count,GLfloat radius); // Requests multiple random seed stamps, clamped to the pending-seed ring
	void reset(void); // Requests that the reaction state be cleared on the next step
	void runSteps(GLContextData& contextData,TextureTracker& textureTracker,bool wantSnapshot) const; // Advances the reaction simulation; no-op if disabled. wantSnapshot: refresh the CPU snapshot (a GPU stall) on its cadence
	GLint bindStateTexture(GLContextData& contextData,TextureTracker& textureTracker,bool linearSampling) const; // Binds the current state texture to the next available texture unit; returns the used unit's index
	};

#endif
