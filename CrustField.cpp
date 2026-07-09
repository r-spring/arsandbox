/***********************************************************************
CrustField - Class to simulate "sparkling crustaceans" (a bioluminescent
crust bloom) on the sandbox terrain. See CrustField.h for details.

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

#include "CrustField.h"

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
#include "PhysarumField.h"
#include "ShaderHelper.h"

/**************************************
Methods of class CrustField::DataItem:
**************************************/

CrustField::DataItem::DataItem(void)
	:current(0),
	 framebufferObject(0),
	 resetVersion(0)
	{
	stateTextures[0]=0;
	stateTextures[1]=0;
	}

CrustField::DataItem::~DataItem(void)
	{
	/* Release all allocated OpenGL resources: */
	glDeleteTextures(2,stateTextures);
	glDeleteFramebuffersEXT(1,&framebufferObject);
	}

/***************************
Methods of class CrustField:
***************************/

CrustField::CrustField(const Size& sSize,const WaterTable2* sWaterTable)
	:size(sSize),
	 waterTable(sWaterTable),
	 bandCenter(0.5f),
	 bandHalfWidth(6.0f),
	 bloomTime(4.0f),
	 disturbThreshold(0.3f),
	 emaAlpha(0.05f),
	 physarumField(0),
	 slimeSuppress(1.5f),
	 numStepsPerFrame(1),
	 enabled(true),
	 resetVersion(1) // Starts ahead of DataItem's 0 so the state is cleared on the first step
	{
	/* Default to a unit elevation range until the caller sets the real one: */
	elevationRange[0]=0.0f;
	elevationRange[1]=1.0f;
	}

CrustField::~CrustField(void)
	{
	}

void CrustField::initContext(GLContextData& contextData) const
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

	/* Create an initial buffer: no bloom, no timer, terrain EMA seeded at the low elevation: */
	unsigned int numCells=size[0]*size[1];
	GLfloat* buffer=new GLfloat[numCells*4];
	for(unsigned int i=0;i<numCells;++i)
		{
		buffer[i*4+0]=0.0f; // bloom
		buffer[i*4+1]=0.0f; // timer
		buffer[i*4+2]=elevationRange[0]; // bathymetry EMA
		buffer[i*4+3]=0.0f; // unused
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

	/* Create the crust bloom update shader: */
	dataItem->updateShader.addShader(compileVertexShader("CrustFieldShader"));
	dataItem->updateShader.addShader(compileFragmentShader("CrustUpdateShader"));
	dataItem->updateShader.link();
	dataItem->updateShader.setNumUniforms(11);
	dataItem->updateShader.setUniformLocation("crustSampler");
	dataItem->updateShader.setUniformLocation("bathymetrySampler");
	dataItem->updateShader.setUniformLocation("quantitySampler");
	dataItem->updateShader.setUniformLocation("frameTime");
	dataItem->updateShader.setUniformLocation("bloomTime");
	dataItem->updateShader.setUniformLocation("disturbThreshold");
	dataItem->updateShader.setUniformLocation("emaAlpha");
	dataItem->updateShader.setUniformLocation("bandCenter");
	dataItem->updateShader.setUniformLocation("bandHalfWidth");
	dataItem->updateShader.setUniformLocation("physarumSampler");
	dataItem->updateShader.setUniformLocation("slimeSuppress");
	}

void CrustField::setElevationRange(GLfloat newMin,GLfloat newMax)
	{
	elevationRange[0]=newMin;
	elevationRange[1]=newMax;

	/* Center the bloom band on the elevation range midpoint by default: */
	bandCenter=(newMin+newMax)*0.5f;
	}

void CrustField::setBand(GLfloat newCenter,GLfloat newHalfWidth)
	{
	bandCenter=newCenter;
	bandHalfWidth=newHalfWidth;
	}

void CrustField::setBloomTime(float newBloomTime)
	{
	bloomTime=GLfloat(newBloomTime);
	}

void CrustField::setDisturbThreshold(GLfloat newDisturbThreshold)
	{
	disturbThreshold=newDisturbThreshold;
	}

void CrustField::setEmaAlpha(float newEmaAlpha)
	{
	emaAlpha=GLfloat(newEmaAlpha);
	}

void CrustField::setNumStepsPerFrame(unsigned int newNumStepsPerFrame)
	{
	numStepsPerFrame=newNumStepsPerFrame;
	}

void CrustField::setEnabled(bool newEnabled)
	{
	enabled=newEnabled;
	}

void CrustField::reset(void)
	{
	/* Request a clear of the crust state on the next step in every context: */
	++resetVersion;
	}

void CrustField::runSteps(GLContextData& contextData,TextureTracker& textureTracker,GLfloat frameTime) const
	{
	/* Do nothing if the crust simulation is disabled: */
	if(!enabled)
		return;

	/* Get the data item: */
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);

	/* Save relevant OpenGL state (draw buffer, clear color, viewport): */
	glPushAttrib(GL_COLOR_BUFFER_BIT|GL_VIEWPORT_BIT);
	GLint currentFrameBuffer;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT,&currentFrameBuffer);

	/* Bind the integration frame buffer and set the viewport to the crust grid: */
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,dataItem->framebufferObject);
	glViewport(0,0,size[0],size[1]);

	/* If a reset was requested, clear both state slots (bloom=0, timer=0, ema=low elevation): */
	if(dataItem->resetVersion!=resetVersion)
		{
		glClearColor(0.0f,0.0f,elevationRange[0],0.0f);
		for(int i=0;i<2;++i)
			{
			glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT+i);
			glClear(GL_COLOR_BUFFER_BIT);
			}
		dataItem->current=0;
		dataItem->resetVersion=resetVersion;
		}

	/* Split the real frame time evenly across the requested substeps: */
	GLfloat subStepTime=frameTime;
	if(numStepsPerFrame>1)
		subStepTime=frameTime/GLfloat(numStepsPerFrame);

	/* Run the requested number of bloom substeps: */
	for(unsigned int step=0;step<numStepsPerFrame;++step)
		{
		/* Render into the non-current slot: */
		glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT+(1-dataItem->current));

		/* Install the update shader and prepare to upload uniforms in registration order: */
		dataItem->updateShader.use();
		textureTracker.reset();

		/* Uniform 0: current crust state (previous step): */
		dataItem->updateShader.uploadUniform(textureTracker.bindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->stateTextures[dataItem->current]));

		/* Uniforms 1,2: read-only terrain and water fields from the water table: */
		dataItem->updateShader.uploadUniform(waterTable->bindBathymetryTexture(contextData,textureTracker,false));
		dataItem->updateShader.uploadUniform(waterTable->bindQuantityTexture(contextData,textureTracker,false));

		/* Uniforms 3..8: crust bloom parameters: */
		dataItem->updateShader.uploadUniform(subStepTime);
		dataItem->updateShader.uploadUniform(bloomTime);
		dataItem->updateShader.uploadUniform(disturbThreshold);
		dataItem->updateShader.uploadUniform(emaAlpha);
		dataItem->updateShader.uploadUniform(bandCenter);
		dataItem->updateShader.uploadUniform(bandHalfWidth);
		if(physarumField!=0)
			{
			dataItem->updateShader.uploadUniform(physarumField->bindStateTexture(contextData,textureTracker,false));
			dataItem->updateShader.uploadUniform(slimeSuppress);
			}
		else
			{
			/* No slime field: bind a harmless texture and disable the coupling */
			dataItem->updateShader.uploadUniform(textureTracker.bindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->stateTextures[dataItem->current]));
			dataItem->updateShader.uploadUniform(GLfloat(0.0f));
			}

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

GLint CrustField::bindStateTexture(GLContextData& contextData,TextureTracker& textureTracker,bool linearSampling) const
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
