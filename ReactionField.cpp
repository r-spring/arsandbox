/***********************************************************************
ReactionField - Gray-Scott reaction-diffusion simulation running on the
sandbox terrain. See ReactionField.h for details.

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

#include "ReactionField.h"

#include <cstdlib>

#include <GL/gl.h>
#include <GL/Extensions/GLARBDrawBuffers.h>
#include <GL/Extensions/GLARBFragmentShader.h>
#include <GL/Extensions/GLARBTextureFloat.h>
#include <GL/Extensions/GLARBTextureRectangle.h>
#include <GL/Extensions/GLARBVertexShader.h>
#include <GL/Extensions/GLEXTFramebufferObject.h>
#include <GL/GLContextData.h>

#include "TextureTracker.h"
#include "WaterTable2.h"
#include "ShaderHelper.h"

/******************************************
Methods of class ReactionField::DataItem:
******************************************/

ReactionField::DataItem::DataItem(void)
	:current(0),
	 framebufferObject(0),
	 resetVersion(0),
	 appliedSeedCounter(0)
	{
	stateTextures[0]=0;
	stateTextures[1]=0;
	}

ReactionField::DataItem::~DataItem(void)
	{
	/* Release all allocated OpenGL resources: */
	glDeleteTextures(2,stateTextures);
	glDeleteFramebuffersEXT(1,&framebufferObject);
	}

/*******************************
Methods of class ReactionField:
*******************************/

ReactionField::ReactionField(const Size& sSize,const WaterTable2* sWaterTable)
	:size(sSize),
	 waterTable(sWaterTable),
	 timeScale(1.0f),
	 numStepsPerFrame(10),
	 enabled(true),
	 resetVersion(1), // Starts ahead of DataItem's 0 so the state is cleared on the first step
	 seedCounter(0)
	{
	/* Default to a unit elevation range until the caller sets the real one: */
	elevationRange[0]=0.0f;
	elevationRange[1]=1.0f;

	/* Default height-coupled Gray-Scott regimes. Kill rate is U-SHAPED across
	   elevation — HIGH near water / low ground AND at the highest peaks, LOW in
	   the mid band — so the extremes dissolve into sparse spots while the middle
	   grows a dense connected labyrinth. Feed rises with elevation to separate
	   the three pattern families further:
	   low (near water) = tight isolated spots / mitosis,
	   mid              = coral labyrinth (dense connected maze),
	   high (peaks)     = open holes / broken coral: */
	feedRates[0]=0.0380f;
	feedRates[1]=0.0540f;
	feedRates[2]=0.0620f;
	killRates[0]=0.0660f;
	killRates[1]=0.0590f;
	killRates[2]=0.0655f;
	}

ReactionField::~ReactionField(void)
	{
	}

void ReactionField::initContext(GLContextData& contextData) const
	{
	/* Initialize required OpenGL extensions: */
	GLARBDrawBuffers::initExtension();
	GLARBFragmentShader::initExtension();
	GLARBTextureFloat::initExtension();
	GLARBTextureRectangle::initExtension();
	GLARBVertexShader::initExtension();
	GLEXTFramebufferObject::initExtension();
	Shader::initExtensions();

	/* Create a data item and add it to the context: */
	DataItem* dataItem=new DataItem;
	contextData.addDataItem(this,dataItem);

	/* Create an initial buffer: pure substrate (U=1), no activator (V=0): */
	unsigned int numCells=size[0]*size[1];
	GLfloat* buffer=new GLfloat[numCells*4];
	for(unsigned int i=0;i<numCells;++i)
		{
		buffer[i*4+0]=1.0f; // U
		buffer[i*4+1]=0.0f; // V
		buffer[i*4+2]=0.0f;
		buffer[i*4+3]=0.0f;
		}

	/* Create the two ping-pong state textures: */
	glGenTextures(2,dataItem->stateTextures);
	for(int i=0;i<2;++i)
		{
		glBindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->stateTextures[i]);
		glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
		glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
		glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_RECTANGLE_ARB,0,GL_RGBA32F,size[0],size[1],0,GL_RGBA,GL_FLOAT,buffer);
		}
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,0);
	delete[] buffer;

	/* Save the currently bound frame buffer: */
	GLint currentFrameBuffer;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT,&currentFrameBuffer);

	/* Create the integration frame buffer with both state textures attached: */
	glGenFramebuffersEXT(1,&dataItem->framebufferObject);
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,dataItem->framebufferObject);
	for(int i=0;i<2;++i)
		glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT,GL_COLOR_ATTACHMENT0_EXT+i,GL_TEXTURE_RECTANGLE_ARB,dataItem->stateTextures[i],0);
	glDrawBuffer(GL_NONE);
	glReadBuffer(GL_NONE);

	/* Restore the previously bound frame buffer: */
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,currentFrameBuffer);

	/* Create the Gray-Scott update shader: */
	dataItem->updateShader.addShader(compileVertexShader("ReactionFieldShader"));
	dataItem->updateShader.addShader(compileFragmentShader("ReactionUpdateShader"));
	dataItem->updateShader.link();
	dataItem->updateShader.setNumUniforms(7);
	dataItem->updateShader.setUniformLocation("reactionSampler");
	dataItem->updateShader.setUniformLocation("bathymetrySampler");
	dataItem->updateShader.setUniformLocation("elevMin");
	dataItem->updateShader.setUniformLocation("elevRangeInv");
	dataItem->updateShader.setUniformLocation("feedRates");
	dataItem->updateShader.setUniformLocation("killRates");
	dataItem->updateShader.setUniformLocation("timeScale");
	}

void ReactionField::setElevationRange(GLfloat newMin,GLfloat newMax)
	{
	elevationRange[0]=newMin;
	elevationRange[1]=newMax;
	}

void ReactionField::setRegimes(const GLfloat newFeedRates[3],const GLfloat newKillRates[3])
	{
	for(int i=0;i<3;++i)
		{
		feedRates[i]=newFeedRates[i];
		killRates[i]=newKillRates[i];
		}
	}

void ReactionField::setTimeScale(GLfloat newTimeScale)
	{
	timeScale=newTimeScale;
	}

void ReactionField::setNumStepsPerFrame(unsigned int newNumStepsPerFrame)
	{
	numStepsPerFrame=newNumStepsPerFrame;
	}

void ReactionField::setEnabled(bool newEnabled)
	{
	enabled=newEnabled;
	}

void ReactionField::seed(GLfloat x,GLfloat y,GLfloat radius)
	{
	/* Push the seed into the ring buffer (each context stamps the seeds it
	   has not yet applied; the ring keeps this bounded and race-free): */
	Seed& s=seedRing[seedCounter%seedRingSize];
	s.x=x;
	s.y=y;
	s.radius=radius;
	s.isWipe=false;
	++seedCounter;
	}

void ReactionField::wipe(GLfloat x,GLfloat y,GLfloat radius)
	{
	/* A wipe reuses the seed ring but clears its region to pure substrate
	   (U=1, V=0) instead of dropping activator — see the stamp loop in runSteps. */
	Seed& s=seedRing[seedCounter%seedRingSize];
	s.x=x;
	s.y=y;
	s.radius=radius;
	s.isWipe=true;
	++seedCounter;
	}

void ReactionField::seedRandom(GLfloat radius)
	{
	/* Drop a seed at a random interior grid spot, keeping a 10% margin off each
	   border so the activator has room to grow (same distribution the rdSeed
	   pipe verb and the random-seed key used inline before this was shared): */
	GLfloat sx=GLfloat(size[0])*(0.1f+0.8f*GLfloat(rand())/GLfloat(RAND_MAX));
	GLfloat sy=GLfloat(size[1])*(0.1f+0.8f*GLfloat(rand())/GLfloat(RAND_MAX));
	seed(sx,sy,radius);
	}

void ReactionField::reset(void)
	{
	/* Request a clear of the reaction state on the next step in every context: */
	++resetVersion;
	}

void ReactionField::runSteps(GLContextData& contextData,TextureTracker& textureTracker) const
	{
	/* Do nothing if the reaction simulation is disabled: */
	if(!enabled)
		return;

	/* Get the data item: */
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);

	/* Save relevant OpenGL state (draw buffer, clear color, scissor, viewport): */
	glPushAttrib(GL_COLOR_BUFFER_BIT|GL_SCISSOR_BIT|GL_VIEWPORT_BIT);
	GLint currentFrameBuffer;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT,&currentFrameBuffer);

	/* Bind the integration frame buffer and set the viewport to the reaction grid: */
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,dataItem->framebufferObject);
	glViewport(0,0,size[0],size[1]);

	/* If a reset was requested, clear both state slots to pure substrate: */
	if(dataItem->resetVersion!=resetVersion)
		{
		glClearColor(1.0f,0.0f,0.0f,0.0f);
		for(int i=0;i<2;++i)
			{
			glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT+i);
			glClear(GL_COLOR_BUFFER_BIT);
			}
		dataItem->current=0;
		dataItem->resetVersion=resetVersion;
		}

	/* Stamp any seeds this context has not applied yet (a scissored clear on
	   both slots drops a square of activator into the substrate). Seeds older
	   than the ring buffer are lost, which is harmless: */
	if(dataItem->appliedSeedCounter<seedCounter)
		{
		unsigned int first=seedCounter-dataItem->appliedSeedCounter>seedRingSize?seedCounter-seedRingSize:dataItem->appliedSeedCounter;
		glEnable(GL_SCISSOR_TEST);
		for(unsigned int si=first;si<seedCounter;++si)
			{
			const Seed& s=seedRing[si%seedRingSize];
			/* Seed drops activator (U=0.5,V=0.25); wipe clears to pure substrate
			   (U=1,V=0) so the pattern is erased and then regrows. */
			if(s.isWipe)
				glClearColor(1.0f,0.0f,0.0f,0.0f);
			else
				glClearColor(0.5f,0.25f,0.0f,0.0f);
			GLint sx=GLint(s.x-s.radius);
			GLint sy=GLint(s.y-s.radius);
			GLsizei sw=GLsizei(s.radius*2.0f);
			if(sw<2)
				sw=2;
			glScissor(sx,sy,sw,sw);
			for(int i=0;i<2;++i)
				{
				glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT+i);
				glClear(GL_COLOR_BUFFER_BIT);
				}
			}
		glDisable(GL_SCISSOR_TEST);
		dataItem->appliedSeedCounter=seedCounter;
		}

	/* Run the requested number of reaction substeps: */
	for(unsigned int step=0;step<numStepsPerFrame;++step)
		{
		/* Render into the non-current slot: */
		glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT+(1-dataItem->current));

		/* Install the update shader and prepare to upload uniforms in registration order: */
		dataItem->updateShader.use();
		textureTracker.reset();

		/* Uniform 0: current reaction state (previous step): */
		dataItem->updateShader.uploadUniform(textureTracker.bindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->stateTextures[dataItem->current]));

		/* Uniform 1: read-only terrain from the water table: */
		dataItem->updateShader.uploadUniform(waterTable->bindBathymetryTexture(contextData,textureTracker,false));

		/* Uniforms 2..6: elevation mapping and Gray-Scott parameters: */
		GLfloat range=elevationRange[1]-elevationRange[0];
		if(range<1.0e-6f)
			range=1.0e-6f;
		dataItem->updateShader.uploadUniform(elevationRange[0]);
		dataItem->updateShader.uploadUniform(1.0f/range);
		dataItem->updateShader.uploadUniform3v(1,feedRates);
		dataItem->updateShader.uploadUniform3v(1,killRates);
		dataItem->updateShader.uploadUniform(timeScale);

		/* Draw a full-screen quad in normalized device coordinates: */
		glBegin(GL_QUADS);
		glVertex2f(-1.0f,-1.0f);
		glVertex2f( 1.0f,-1.0f);
		glVertex2f( 1.0f, 1.0f);
		glVertex2f(-1.0f, 1.0f);
		glEnd();

		/* Swap the current slot: */
		dataItem->current=1-dataItem->current;
		}

	/* Uninstall the shader and restore OpenGL state: */
	Shader::unuse();
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,currentFrameBuffer);
	glPopAttrib();
	}

GLint ReactionField::bindStateTexture(GLContextData& contextData,TextureTracker& textureTracker,bool linearSampling) const
	{
	/* Get the data item: */
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);

	/* Bind the current state texture to the next available texture unit: */
	GLint textureUnit=textureTracker.bindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->stateTextures[dataItem->current]);

	/* Set the requested sampling mode: */
	GLint filter=linearSampling?GL_LINEAR:GL_NEAREST;
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MIN_FILTER,filter);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MAG_FILTER,filter);

	return textureUnit;
	}
