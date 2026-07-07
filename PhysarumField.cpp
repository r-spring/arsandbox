/* PhysarumField.cpp - see PhysarumField.h. */
#include "PhysarumField.h"

#include <cstddef>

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

void PhysarumField::clear(void)
	{
	sim.clear();
	}

void PhysarumField::step(double dt,const float* elevation,int elevW,int elevH,const float* waterDepth,int waterW,int waterH)
	{
	if(!enabled)
		return;
	sim.step(dt,elevation,elevW,elevH,waterDepth,waterW,waterH);
	}

void PhysarumField::updateTexture(GLContextData& contextData) const
	{
	/* Get the data item: */
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);

	/* Pack the CPU simulation's density/age buffers into the scratch upload buffer: */
	const float* density=sim.getDensity();
	const float* age=sim.getAge();
	std::size_t numCells=std::size_t(size[0])*std::size_t(size[1]);
	for(std::size_t i=0;i<numCells;++i)
		{
		uploadBuffer[i*4+0]=density[i];
		uploadBuffer[i*4+1]=age[i];
		uploadBuffer[i*4+2]=0.0f;
		uploadBuffer[i*4+3]=0.0f;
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
