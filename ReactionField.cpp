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

#include <cstddef>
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
#include "PhysarumField.h"
#include "ShaderHelper.h"

namespace {

GLfloat clampFeed(GLfloat feed)
	{
	if(feed<0.0f)
		return 0.0f;
	else if(feed>0.14f)
		return 0.14f;
	else
		return feed;
	}

GLfloat clampKill(GLfloat kill)
	{
	if(kill<0.0f)
		return 0.0f;
	else if(kill>0.13f)
		return 0.13f;
	else
		return kill;
	}

}

/******************************************
Methods of class ReactionField::DataItem:
******************************************/

ReactionField::DataItem::DataItem(void)
	:blackTexture(0),
	 current(0),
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
	glDeleteTextures(1,&blackTexture);
	glDeleteFramebuffersEXT(1,&framebufferObject);
	}

/*******************************
Methods of class ReactionField:
*******************************/

ReactionField::ReactionField(const Size& sSize,const WaterTable2* sWaterTable)
		:size(sSize),
		 waterTable(sWaterTable),
		 physarumField(0),
		 trailFeed(0.0f),
		 trailGraze(0.0f),
		 timeScale(1.0f),
		 numStepsPerFrame(14),
	 enabled(true),
	 resetVersion(1), // Starts ahead of DataItem's 0 so the state is cleared on the first step
	 snapshotEvery(8),
	 snapshotCounter(0),
	 snapW(0),snapH(0),
	 seedCounter(0)
	{
		/* Default to a unit elevation range until the caller sets the real one: */
		elevationRange[0]=0.0f;
		elevationRange[1]=1.0f;
		squidTarget[0]=0.0f;
		squidTarget[1]=0.0f;
		squidTarget[2]=1.0f;
		squidTarget[3]=0.0f;
		squidWorm[0]=0.0f;
		squidWorm[1]=0.0f;
		squidWorm[2]=0.0f;
		squidWorm[3]=0.0f;
		wormElevations[0]=1.0f;
		wormElevations[1]=3.0f;
		wormElevations[2]=-9.0f;

	/* Default height-coupled Gray-Scott regimes. The low anchor is a real
	   floor kill zone for the -10cm base plane; the mid/high anchors stay in
	   active but non-filling ranges so seeded patterns keep breaking up instead
	   of settling into a solid sheet. */
	feedRates[0]=0.0120f;
	feedRates[1]=0.0440f;
	feedRates[2]=0.0620f;
	killRates[0]=0.0880f;
	killRates[1]=0.0640f;
	killRates[2]=0.0670f;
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

		/* Create an initial buffer: pure substrate (U=1), no activator (V=0),
		   no recent-water recovery marker: */
	unsigned int numCells=size[0]*size[1];
	GLfloat* buffer=new GLfloat[numCells*4];
	for(unsigned int i=0;i<numCells;++i)
		{
		buffer[i*4+0]=1.0f; // U
		buffer[i*4+1]=0.0f; // V
			buffer[i*4+2]=0.0f; // Recent-water recovery memory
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

	/* Create the optional Physarum sampler fallback. The update shader always
	   has a valid rectangle texture bound, even when coupling is disabled. */
	GLfloat black[4]={0.0f,0.0f,0.0f,0.0f};
	glGenTextures(1,&dataItem->blackTexture);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->blackTexture);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_RECTANGLE_ARB,0,GL_RGBA32F,1,1,0,GL_RGBA,GL_FLOAT,black);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,0);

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
	dataItem->updateShader.setNumUniforms(15);
	dataItem->updateShader.setUniformLocation("reactionSampler");
	dataItem->updateShader.setUniformLocation("bathymetrySampler");
	dataItem->updateShader.setUniformLocation("quantitySampler");
	dataItem->updateShader.setUniformLocation("squidTarget");
	dataItem->updateShader.setUniformLocation("squidWorm");
	dataItem->updateShader.setUniformLocation("wormElevations");
	dataItem->updateShader.setUniformLocation("elevMin");
	dataItem->updateShader.setUniformLocation("elevRangeInv");
	dataItem->updateShader.setUniformLocation("feedRates");
	dataItem->updateShader.setUniformLocation("killRates");
	dataItem->updateShader.setUniformLocation("timeScale");
	dataItem->updateShader.setUniformLocation("physarumSampler");
	dataItem->updateShader.setUniformLocation("physarumScale");
	dataItem->updateShader.setUniformLocation("trailFeed");
	dataItem->updateShader.setUniformLocation("trailGraze");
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

void ReactionField::setBandParams(int band,GLfloat feed,GLfloat kill)
	{
	if(band<0)
		band=0;
	else if(band>2)
		band=2;
	feedRates[band]=clampFeed(feed);
	killRates[band]=clampKill(kill);
	}

void ReactionField::invertRegimes(void)
	{
	for(int i=0;i<3;++i)
		{
		GLfloat oldFeed=feedRates[i];
		feedRates[i]=clampFeed(killRates[i]);
		killRates[i]=clampKill(oldFeed);
		}
	}

void ReactionField::setPhysarumField(const PhysarumField* newPhysarumField)
	{
	physarumField=newPhysarumField;
	}

void ReactionField::setTrailFeed(GLfloat newTrailFeed)
	{
	trailFeed=newTrailFeed;
	}

void ReactionField::setTrailGraze(GLfloat newTrailGraze)
	{
	trailGraze=newTrailGraze;
	}

void ReactionField::setSquidTarget(GLfloat x,GLfloat y,GLfloat radius,GLfloat strength)
	{
	squidTarget[0]=x;
	squidTarget[1]=y;
	squidTarget[2]=radius>1.0f?radius:1.0f;
	squidWorm[0]=x;
	squidWorm[1]=y;
	squidWorm[2]=x;
	squidWorm[3]=y;
	if(strength<0.0f)
		strength=0.0f;
	else if(strength>1.0f)
		strength=1.0f;
	squidTarget[3]=strength;
	}

void ReactionField::setSquidWorm(GLfloat squidX,GLfloat squidY,GLfloat anchorX,GLfloat anchorY,GLfloat tipX,GLfloat tipY,GLfloat width,GLfloat strength)
	{
	squidTarget[0]=squidX;
	squidTarget[1]=squidY;
	squidTarget[2]=width>1.0f?width:1.0f;
	if(strength<0.0f)
		strength=0.0f;
	else if(strength>1.0f)
		strength=1.0f;
	squidTarget[3]=strength;
	squidWorm[0]=anchorX;
	squidWorm[1]=anchorY;
	squidWorm[2]=tipX;
	squidWorm[3]=tipY;
	}

void ReactionField::setSquidWormElevations(GLfloat landElevation,GLfloat killStartElevation,GLfloat killFullElevation)
	{
	wormElevations[0]=landElevation;
	wormElevations[1]=killStartElevation;
	wormElevations[2]=killFullElevation;
	}

void ReactionField::setTimeScale(GLfloat newTimeScale)
	{
	timeScale=newTimeScale;
	}

void ReactionField::setNumStepsPerFrame(unsigned int newNumStepsPerFrame)
	{
	numStepsPerFrame=newNumStepsPerFrame;
	}

void ReactionField::setSnapshotEvery(unsigned int newSnapshotEvery)
	{
	if(newSnapshotEvery<1)
		newSnapshotEvery=1;
	snapshotEvery=newSnapshotEvery;
	}

void ReactionField::setEnabled(bool newEnabled)
	{
	enabled=newEnabled;
	}

bool ReactionField::getReactionSnapshot(const GLfloat*& data,int& w,int& h) const
	{
	if(reactionSnapshot.empty()||snapW<=0||snapH<=0)
		{
		data=0;
		w=0;
		h=0;
		return false;
		}

	data=&reactionSnapshot[0];
	w=snapW;
	h=snapH;
	return true;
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

void ReactionField::seedRandom(int count,GLfloat radius)
	{
	if(count<0)
		count=0;
	else if(count>int(seedRingSize))
		count=int(seedRingSize);
	if(radius<1.0f)
		radius=1.0f;
	else if(radius>GLfloat(size[0]<size[1]?size[0]:size[1])*0.5f)
		radius=GLfloat(size[0]<size[1]?size[0]:size[1])*0.5f;
	for(int i=0;i<count;++i)
		seedRandom(radius);
	}

void ReactionField::reset(void)
	{
	/* Request a clear of the reaction state on the next step in every context: */
	++resetVersion;
	}

void ReactionField::runSteps(GLContextData& contextData,TextureTracker& textureTracker,bool wantSnapshot) const
	{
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
				/* Seed drops activator (U=0.5,V=0.25); explicit wipes clear to
				   pure substrate without dry-recovery memory. Water-driven wipes
				   set recovery memory in the update shader. */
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

	/* Do not advance the reaction simulation if it is disabled: */
	if(!enabled)
		{
		glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,currentFrameBuffer);
		glPopAttrib();
		return;
		}

	/* Install the update shader and upload its uniforms once; they are the same
	   for every substep (only the state texture on unit 0 changes, see below): */
	dataItem->updateShader.use();
	textureTracker.reset();

	/* Uniform 0: current reaction state (previous step), always texture unit 0: */
	dataItem->updateShader.uploadUniform(textureTracker.bindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->stateTextures[dataItem->current]));

	/* Uniform 1: read-only terrain from the water table: */
	dataItem->updateShader.uploadUniform(waterTable->bindBathymetryTexture(contextData,textureTracker,false));

	/* Uniform 2: live water surface height; wet cells wipe the activator: */
	dataItem->updateShader.uploadUniform(waterTable->bindQuantityTexture(contextData,textureTracker,false));

	/* Uniform 3: abyss squid attractor for deep-water worm growth: */
	dataItem->updateShader.uploadUniform4v(1,squidTarget);

	/* Uniforms 4..5: land-anchored worm path and its elevation thresholds: */
	dataItem->updateShader.uploadUniform4v(1,squidWorm);
	dataItem->updateShader.uploadUniform3v(1,wormElevations);

	/* Uniforms 6..10: elevation mapping and Gray-Scott parameters: */
	GLfloat range=elevationRange[1]-elevationRange[0];
	if(range<1.0e-6f)
		range=1.0e-6f;
	dataItem->updateShader.uploadUniform(elevationRange[0]);
	dataItem->updateShader.uploadUniform(1.0f/range);
	dataItem->updateShader.uploadUniform3v(1,feedRates);
	dataItem->updateShader.uploadUniform3v(1,killRates);
	dataItem->updateShader.uploadUniform(timeScale);

	/* Uniforms 11..14: optional Physarum trail coupling. Keep the sampler
	   bound even when inactive so the shader never sees an unbound texture. */
	bool usePhysarum=physarumField!=0&&physarumField->isEnabled();
	GLfloat physarumScale[2]={0.0f,0.0f};
	GLfloat activeTrailFeed=0.0f;
	GLfloat activeTrailGraze=0.0f;
	if(usePhysarum)
		{
		const Size& physarumSize=physarumField->getSize();
		physarumScale[0]=GLfloat(physarumSize[0])/GLfloat(size[0]);
		physarumScale[1]=GLfloat(physarumSize[1])/GLfloat(size[1]);
		dataItem->updateShader.uploadUniform(physarumField->bindStateTexture(contextData,textureTracker,false));
		activeTrailFeed=trailFeed;
		activeTrailGraze=trailGraze;
		}
	else
		dataItem->updateShader.uploadUniform(textureTracker.bindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->blackTexture));
	dataItem->updateShader.uploadUniform2v(1,physarumScale);
	dataItem->updateShader.uploadUniform(activeTrailFeed);
	dataItem->updateShader.uploadUniform(activeTrailGraze);

	/* Run the requested number of reaction substeps: */
	for(unsigned int step=0;step<numStepsPerFrame;++step)
		{
		/* Render into the non-current slot, reading the current one: */
		glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT+(1-dataItem->current));
		textureTracker.reset(); // rebinds unit 0 only; the other units keep their textures
		textureTracker.bindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->stateTextures[dataItem->current]);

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

	/* Refresh the CPU-facing V-channel snapshot on a bounded cadence. The
	   transfer is full-resolution RGBA32F, then reduced 4x per axis here. */
	if(wantSnapshot&&++snapshotCounter%snapshotEvery==0)
		{
		std::size_t fullCount=std::size_t(size[0])*std::size_t(size[1])*4;
		if(snapshotReadback.size()!=fullCount)
			snapshotReadback.resize(fullCount);
		glBindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->stateTextures[dataItem->current]);
		glGetTexImage(GL_TEXTURE_RECTANGLE_ARB,0,GL_RGBA,GL_FLOAT,&snapshotReadback[0]);
		glBindTexture(GL_TEXTURE_RECTANGLE_ARB,0);

		snapW=(int(size[0])+3)/4;
		snapH=(int(size[1])+3)/4;
		reactionSnapshot.resize(std::size_t(snapW)*std::size_t(snapH));
		for(int sy=0;sy<snapH;++sy)
			for(int sx=0;sx<snapW;++sx)
				{
				GLfloat sum=0.0f;
				int count=0;
				for(int dy=0;dy<4;++dy)
					{
					int y=sy*4+dy;
					if(y>=int(size[1]))
						continue;
					for(int dx=0;dx<4;++dx)
						{
						int x=sx*4+dx;
						if(x>=int(size[0]))
							continue;
						sum+=snapshotReadback[(std::size_t(y)*std::size_t(size[0])+std::size_t(x))*4+1];
						++count;
						}
					}
				reactionSnapshot[std::size_t(sy)*std::size_t(snapW)+std::size_t(sx)]=count>0?sum/GLfloat(count):0.0f;
				}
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
