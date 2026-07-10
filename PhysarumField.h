/***********************************************************************
PhysarumField - GLObject wrapper around a Physarum::Sim. Owns the CPU
simulation and uploads its finished trail buffer to a single (non-ping-pong)
GL_RGBA32F texture each frame for SurfaceRenderer to composite. Unlike
ReactionField, the simulation itself never touches the GPU - only the
finished result does, avoiding both the per-agent-scatter-write problem
and any GPU->CPU readback for the simulation loop itself.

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

#ifndef PHYSARUMFIELD_INCLUDED
#define PHYSARUMFIELD_INCLUDED

#include <vector>
#include <GL/gl.h>
#include <GL/GLObject.h>
#include <GL/GLContextData.h>

#include "Types.h"
#include "PhysarumSim.h"

/* Forward declarations: */
class TextureTracker;
class WaterTable2;

class PhysarumField:public GLObject
	{
	/* Embedded classes: */
	private:
	struct DataItem:public GLObject::DataItem
		{
		/* Elements: */
		public:
		GLuint texture; // Single RGBA32F texture (R=density, G=age); not ping-ponged - the CPU owns simulation state

		/* Constructors and destructors: */
		DataItem(void);
		virtual ~DataItem(void);
		};

	/* Elements: */
	Size size; // Width and height of the trail grid in cells (matches the water table's cell-centered grid)
	const WaterTable2* waterTable; // Reserved for constructor-signature parity with ReactionField/CrustField; not read directly (elevation/water reach this class via step()'s parameters)
	Physarum::Sim sim; // The pure-logic CPU simulation
	mutable std::vector<GLfloat> uploadBuffer; // width*height*4 scratch buffer, packed R=density,G=age,B=0,A=0, reused every upload to avoid per-frame allocation; mutable because updateTexture() is const (matches Sandbox.h's mutable-scratch-member idiom)
	bool enabled; // Flag whether the simulation runs and is displayed

	/* Constructors and destructors: */
	public:
	PhysarumField(const Size& sSize,const WaterTable2* sWaterTable,const Physarum::Config& simConfig);
	virtual ~PhysarumField(void);

	/* Methods from class GLObject: */
	virtual void initContext(GLContextData& contextData) const;

	/* New methods: */
	const Size& getSize(void) const // Returns the trail grid size
		{
		return size;
		}
	void setEnabled(bool newEnabled); // Enables or disables the simulation/overlay
	bool isEnabled(void) const // Returns whether the simulation is enabled
		{
		return enabled;
		}
	void setNodes(const std::vector<Physarum::Node>& nodes); // Sets the currently active food/attractant nodes
	void setLookParams(unsigned int numAgents,double sensorAngle,double sensorDist,double turnRatePerSecond,double speedPerSecond,double depositPerSecond,double decayPerSecond,double diffusePerSecond);
	void clear(void); // Clears the trail/age state and re-scatters agents (forwards to Sim::clear)
	void step(double dt,const float* elevation,int elevW,int elevH,const float* waterDepth,int waterW,int waterH,bool terrainChanged,const float* crustBloom=0,double crustSuppress=0.0,const float* reactionSnapshot=0,int reactionW=0,int reactionH=0,double reactionSenseWeight=0.0); // Advances the CPU simulation; no-op if disabled. Call once per frame from Sandbox::frame()
	void updateTexture(GLContextData& contextData) const; // Uploads the CPU simulation's current buffers into this context's texture. Call once per frame from Sandbox::display(), after step()
	GLint bindStateTexture(GLContextData& contextData,TextureTracker& textureTracker,bool linearSampling) const; // Binds the current state texture to the next available texture unit; returns the used unit's index
	};

#endif
