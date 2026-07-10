/***********************************************************************
PhysarumField - see PhysarumField.h.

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

#include "PhysarumField.h"

#include <cstddef>
#include <cmath>

#include <GL/GLContextData.h>
#include <GL/Extensions/GLARBTextureFloat.h>
#include <GL/Extensions/GLARBTextureRectangle.h>
#include "TextureTracker.h"

/****************************************
Methods of class PhysarumField::DataItem:
****************************************/

PhysarumField::DataItem::DataItem(void)
	{
	texture=0;
	}

PhysarumField::DataItem::~DataItem(void)
	{
	glDeleteTextures(1,&texture);
	}

/*******************************
Methods of class PhysarumField:
*******************************/

PhysarumField::PhysarumField(const Size& sSize,const WaterTable2* sWaterTable,const Physarum::Config& simConfig)
	:size(sSize),waterTable(sWaterTable),
	 sim(simConfig),
	 uploadBuffer(std::size_t(sSize[0])*std::size_t(sSize[1])*4,0.0f),
	 enabled(true)
	{
	}

PhysarumField::~PhysarumField(void)
	{
	}

void PhysarumField::initContext(GLContextData& contextData) const
	{
	/* Initialize required OpenGL extensions: */
	GLARBTextureFloat::initExtension();
	GLARBTextureRectangle::initExtension();

	/* Create a data item and add it to the context: */
	DataItem* dataItem=new DataItem;
	contextData.addDataItem(this,dataItem);

	/* Create the single trail-state texture, initialized to zero: */
	std::vector<GLfloat> initial(std::size_t(size[0])*std::size_t(size[1])*4,0.0f);
	glGenTextures(1,&dataItem->texture);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->texture);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_RECTANGLE_ARB,0,GL_RGBA32F,size[0],size[1],0,GL_RGBA,GL_FLOAT,&initial[0]);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,0);
	}

void PhysarumField::setEnabled(bool newEnabled)
	{
	enabled=newEnabled;
	}

void PhysarumField::setNodes(const std::vector<Physarum::Node>& nodes)
	{
	sim.setNodes(nodes);
	}

void PhysarumField::setLookParams(unsigned int numAgents,double sensorAngle,double sensorDist,double turnRatePerSecond,double speedPerSecond,double depositPerSecond,double decayPerSecond,double diffusePerSecond)
	{
	sim.setLookParams(numAgents,sensorAngle,sensorDist,turnRatePerSecond,speedPerSecond,depositPerSecond,decayPerSecond,diffusePerSecond);
	}

void PhysarumField::clear(void)
	{
	sim.clear();
	}

void PhysarumField::step(double dt,const float* elevation,int elevW,int elevH,const float* waterDepth,int waterW,int waterH,bool terrainChanged,const float* crustBloom,double crustSuppress,const float* reactionSnapshot,int reactionW,int reactionH,double reactionSenseWeight)
	{
	if(!enabled)
		return;
	sim.step(dt,elevation,elevW,elevH,waterDepth,waterW,waterH,terrainChanged,crustBloom,crustSuppress,reactionSnapshot,reactionW,reactionH,reactionSenseWeight);
	}

void PhysarumField::updateTexture(GLContextData& contextData) const
	{
	/* Get the data item: */
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);

	/* Pack the CPU simulation's density/age buffers into the scratch upload buffer: */
	const float* density=sim.getDensity();
	const float* age=sim.getAge();
	std::size_t numCells=std::size_t(size[0])*std::size_t(size[1]);

	/* Idle breathing: a slow, subtle brightness sway once nothing has
	   changed for a few seconds. Grace period + ramp keep it from kicking in
	   the instant a node stops changing. */
	double idle=sim.getIdleSeconds();
	double idleGrace=4.0,idleRamp=6.0,idleAmplitude=0.15,idleFrequency=0.5;
	double idleness=(idle-idleGrace)/idleRamp;
	if(idleness<0.0) idleness=0.0;
	if(idleness>1.0) idleness=1.0;
	float breathe=float(1.0+idleness*idleAmplitude*std::sin(idle*idleFrequency));

	for(std::size_t i=0;i<numCells;++i)
		{
		uploadBuffer[i*4+0]=density[i]*breathe;
		uploadBuffer[i*4+1]=age[i];
		uploadBuffer[i*4+2]=0.0f;
		uploadBuffer[i*4+3]=0.0f;
		}

	/* Shoreline bloom: a brief radial brightness pulse around each active
	   bloom's position, strongest at its center and fading over its lifetime. */
	const std::vector<Physarum::BloomEvent>& blooms=sim.getActiveBlooms();
	int w=int(size[0]),h=int(size[1]);
	for(std::size_t b=0;b<blooms.size();++b)
		{
		int cx=int(blooms[b].pos.x+0.5),cy=int(blooms[b].pos.y+0.5);
		int radius=6;
		for(int dy=-radius;dy<=radius;++dy)
			for(int dx=-radius;dx<=radius;++dx)
				{
				int x=cx+dx,y=cy+dy;
				if(x<0||x>=w||y<0||y>=h)
					continue;
				double dist=std::sqrt(double(dx*dx+dy*dy));
				double falloff=dist<double(radius)?(1.0-dist/double(radius)):0.0;
				std::size_t idx=std::size_t(y)*std::size_t(w)+std::size_t(x);
				uploadBuffer[idx*4+0]=uploadBuffer[idx*4+0]+float(falloff*0.6);
				}
		}

	/* Upload the scratch buffer into this context's texture: */
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->texture);
	glTexSubImage2D(GL_TEXTURE_RECTANGLE_ARB,0,0,0,size[0],size[1],GL_RGBA,GL_FLOAT,&uploadBuffer[0]);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,0);
	}

GLint PhysarumField::bindStateTexture(GLContextData& contextData,TextureTracker& textureTracker,bool linearSampling) const
	{
	/* Get the data item: */
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);

	/* Bind the state texture to the next available texture unit: */
	GLint textureUnit=textureTracker.bindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->texture);

	/* Set the requested sampling mode: */
	GLint filter=linearSampling?GL_LINEAR:GL_NEAREST;
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MIN_FILTER,filter);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MAG_FILTER,filter);

	return textureUnit;
	}
