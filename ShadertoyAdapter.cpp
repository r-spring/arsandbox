/***********************************************************************
ShadertoyAdapter - GLObject wrapper to render local Shadertoy-style
fragment shaders into an offscreen GL_TEXTURE_2D. See ShadertoyAdapter.h
for details.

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

#include "ShadertoyAdapter.h"

#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <Misc/MessageLogger.h>
#include <Misc/StdError.h>
#include <GL/gl.h>
#include <GL/Extensions/GLARBFragmentShader.h>
#include <GL/Extensions/GLARBTextureFloat.h>
#include <GL/Extensions/GLARBTextureRectangle.h>
#include <GL/Extensions/GLARBVertexShader.h>
#include <GL/Extensions/GLEXTFramebufferObject.h>
#include <GL/GLContextData.h>

#include "TextureTracker.h"
#include "WaterTable2.h"
#include "ShaderHelper.h"
#include "Config.h"

namespace {

bool isIdentifierChar(char c)
	{
	return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_';
	}

bool isSafeShaderStem(const std::string& shaderName)
	{
	if(shaderName.empty()||(shaderName.size()>=2&&shaderName[0]=='.'&&shaderName[1]=='.'))
		return false;
	
	for(std::string::const_iterator sIt=shaderName.begin();sIt!=shaderName.end();++sIt)
		{
		char c=*sIt;
		if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))
			return false;
		}
	
	return true;
	}

std::string readWholeTextFile(const std::string& fileName)
	{
	std::ifstream file(fileName.c_str(),std::ios::in|std::ios::binary);
	if(!file)
		throw Misc::makeStdErr(__PRETTY_FUNCTION__,"Unable to open shader file %s",fileName.c_str());
	
	return std::string(std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>());
	}

bool containsMainDefinition(const std::string& source)
	{
	bool lineComment=false;
	bool blockComment=false;
	bool stringLiteral=false;
	char stringDelimiter='\0';
	
	for(std::string::size_type i=0;i<source.size();++i)
		{
		char c=source[i];
		char next=i+1<source.size()?source[i+1]:'\0';
		
		if(lineComment)
			{
			if(c=='\n')
				lineComment=false;
			continue;
			}
		if(blockComment)
			{
			if(c=='*'&&next=='/')
				{
				blockComment=false;
				++i;
				}
			continue;
			}
		if(stringLiteral)
			{
			if(c=='\\'&&next!='\0')
				++i;
			else if(c==stringDelimiter)
				stringLiteral=false;
			continue;
			}
		
		if(c=='/'&&next=='/')
			{
			lineComment=true;
			++i;
			continue;
			}
		if(c=='/'&&next=='*')
			{
			blockComment=true;
			++i;
			continue;
			}
		if(c=='\''||c=='"')
			{
			stringLiteral=true;
			stringDelimiter=c;
			continue;
			}
		
		if((c=='m')&&(i==0||!isIdentifierChar(source[i-1]))&&source.compare(i,4,"main")==0&&(i+4>=source.size()||!isIdentifierChar(source[i+4])))
			{
			std::string::size_type j=i+4;
			while(j<source.size()&&(source[j]==' '||source[j]=='\t'||source[j]=='\r'||source[j]=='\n'))
				++j;
			if(j<source.size()&&source[j]=='(')
				return true;
			}
		}
	
	return false;
	}

std::string preprocessShadertoySource(const std::string& source)
	{
	if(containsMainDefinition(source))
		throw std::runtime_error("Shadertoy source must define mainImage, not main");
	
	std::string result;
	std::string::size_type lineStart=0;
	while(lineStart<source.size())
		{
		std::string::size_type lineEnd=source.find('\n',lineStart);
		if(lineEnd==std::string::npos)
			lineEnd=source.size();
		
		std::string::size_type tokenStart=lineStart;
		while(tokenStart<lineEnd&&(source[tokenStart]==' '||source[tokenStart]=='\t'))
			++tokenStart;
		
		if(source.compare(tokenStart,10,"precision ")!=0)
			{
			result.append(source,lineStart,lineEnd-lineStart);
			result.push_back('\n');
			}
		
		lineStart=lineEnd+1;
		}
	
	return result;
	}

void drawFullscreenQuad(void)
	{
	glBegin(GL_QUADS);
	glVertex2f(-1.0f,-1.0f);
	glVertex2f( 1.0f,-1.0f);
	glVertex2f( 1.0f, 1.0f);
	glVertex2f(-1.0f, 1.0f);
	glEnd();
	}

void fillDate(GLfloat date[4])
	{
	std::time_t now=std::time(0);
	std::tm localTime;
	localtime_r(&now,&localTime);
	
	date[0]=GLfloat(localTime.tm_year+1900);
	date[1]=GLfloat(localTime.tm_mon+1);
	date[2]=GLfloat(localTime.tm_mday);
	date[3]=GLfloat(localTime.tm_hour*3600+localTime.tm_min*60+localTime.tm_sec);
	}

unsigned int hashNoise(unsigned int x,unsigned int y)
	{
	unsigned int v=x*1664525U+y*1013904223U+0x9e3779b9U;
	v^=v>>16;
	v*=2246822519U;
	v^=v>>13;
	v*=3266489917U;
	v^=v>>16;
	return v;
	}

void initBlackTexture(GLuint& texture)
	{
	GLubyte black[4]={0,0,0,255};
	glGenTextures(1,&texture);
	glBindTexture(GL_TEXTURE_2D,texture);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,black);
	}

void initNoiseTexture(GLuint& texture)
	{
	const unsigned int size=256;
	GLubyte* noise=new GLubyte[size*size*4];
	for(unsigned int y=0;y<size;++y)
		for(unsigned int x=0;x<size;++x)
			{
			unsigned int h=hashNoise(x,y);
			GLubyte* pixel=noise+(y*size+x)*4;
			pixel[0]=GLubyte(h&0xffU);
			pixel[1]=GLubyte((h>>8)&0xffU);
			pixel[2]=GLubyte((h>>16)&0xffU);
			pixel[3]=255;
			}
	
	glGenTextures(1,&texture);
	glBindTexture(GL_TEXTURE_2D,texture);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
	glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,size,size,0,GL_RGBA,GL_UNSIGNED_BYTE,noise);
	glBindTexture(GL_TEXTURE_2D,0);
	
	delete[] noise;
	}

}

/******************************************
Methods of class ShadertoyAdapter::Config:
******************************************/

ShadertoyAdapter::Config::Config(void)
	:width(640),height(480),
	 shaderName("Template"),
	 enabled(false),
	 opacity(0.65f),
	 blendMode(BLEND_SCREEN),
	 mouseMode(MOUSE_FIXED_CENTER),
	 renderEveryN(1),
	 elevMin(-10.0f),elevMax(15.0f),
	 waterMaxDepth(1.0f),
	 waterFlowScale(1.0f)
	{
	channels[0]=CHANNEL_NOISE;
	channels[1]=CHANNEL_BATHYMETRY;
	channels[2]=CHANNEL_NONE;
	channels[3]=CHANNEL_NONE;
	}

/********************************************
Methods of class ShadertoyAdapter::DataItem:
********************************************/

ShadertoyAdapter::DataItem::DataItem(void)
	:currentOutput(0),
	 blackTexture(0),noiseTexture(0),
	 framebufferObject(0),
	 compiledVersion(0),
	 width(0),height(0),
	 shaderValid(false),bridgeShaderValid(false),framebufferComplete(false),rendered(false)
	{
	outputTextures[0]=0;
	outputTextures[1]=0;
	for(int i=0;i<4;++i)
		{
		channelTextures[i]=0;
		boundChannelTextures[i]=0;
		channelWidths[i]=1;
		channelHeights[i]=1;
		}
	}

ShadertoyAdapter::DataItem::~DataItem(void)
	{
	/* Release all allocated OpenGL resources: */
	glDeleteTextures(2,outputTextures);
	glDeleteTextures(1,&blackTexture);
	glDeleteTextures(1,&noiseTexture);
	glDeleteTextures(4,channelTextures);
	glDeleteFramebuffersEXT(1,&framebufferObject);
	}

/********************************
Methods of class ShadertoyAdapter:
********************************/

ShadertoyAdapter::ShadertoyAdapter(const Config& cfg,const WaterTable2* wt)
	:config(cfg),
	 waterTable(wt),
	 sourceVersion(1),
	 frameCounter(0),
	 accumulatedTime(0.0)
	{
	if(config.width==0)
		config.width=640;
	if(config.height==0)
		config.height=480;
	if(config.renderEveryN==0)
		config.renderEveryN=1;
	
	mouse[0]=GLfloat(config.width)*0.5f;
	mouse[1]=GLfloat(config.height)*0.5f;
	mouse[2]=mouse[0];
	mouse[3]=mouse[1];
	
	for(int i=0;i<7;++i)
		warnedUnavailableSources[i]=false;
	}

ShadertoyAdapter::~ShadertoyAdapter(void)
	{
	}

void ShadertoyAdapter::initContext(GLContextData& contextData) const
	{
	/* Initialize required OpenGL extensions: */
	GLARBFragmentShader::initExtension();
	GLARBTextureFloat::initExtension();
	GLARBTextureRectangle::initExtension();
	GLARBVertexShader::initExtension();
	GLEXTFramebufferObject::initExtension();
	Shader::initExtensions();
	
	/* Create a data item and add it to the context: */
	DataItem* dataItem=new DataItem;
	contextData.addDataItem(this,dataItem);
	
	dataItem->width=config.width;
	dataItem->height=config.height;
	
	/* Create shared fallback/source textures: */
	initBlackTexture(dataItem->blackTexture);
	initNoiseTexture(dataItem->noiseTexture);
	
	/* Create the ping-pong output textures, initialized to black for feedback bootstrapping. */
	GLubyte* zeroPixels=new GLubyte[dataItem->width*dataItem->height*4];
	for(unsigned int i=0;i<dataItem->width*dataItem->height*4;++i)
		zeroPixels[i]=0;
	glGenTextures(2,dataItem->outputTextures);
	for(int i=0;i<2;++i)
		{
		glBindTexture(GL_TEXTURE_2D,dataItem->outputTextures[i]);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,dataItem->width,dataItem->height,0,GL_RGBA,GL_UNSIGNED_BYTE,zeroPixels);
		}
	delete[] zeroPixels;
	
	/* Create bridge textures for sandbox-backed iChannels: */
	glGenTextures(4,dataItem->channelTextures);
	for(int i=0;i<4;++i)
		{
		glBindTexture(GL_TEXTURE_2D,dataItem->channelTextures[i]);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,dataItem->width,dataItem->height,0,GL_RGBA,GL_UNSIGNED_BYTE,0);
		}
	glBindTexture(GL_TEXTURE_2D,0);
	
	for(int i=0;i<4;++i)
		dataItem->boundChannelTextures[i]=dataItem->blackTexture;
	
	/* Save the currently bound frame buffer: */
	GLint currentFrameBuffer;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT,&currentFrameBuffer);
	
	/* Create the output frame buffer: */
	glGenFramebuffersEXT(1,&dataItem->framebufferObject);
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,dataItem->framebufferObject);
	glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT,GL_COLOR_ATTACHMENT0_EXT,GL_TEXTURE_2D,dataItem->outputTextures[dataItem->currentOutput],0);
	glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT);
	glReadBuffer(GL_NONE);
	
	/* Check frame buffer completeness: */
	GLenum status=glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT);
	dataItem->framebufferComplete=status==GL_FRAMEBUFFER_COMPLETE_EXT;
	if(!dataItem->framebufferComplete)
		Misc::formattedConsoleError("ShadertoyAdapter: output framebuffer incomplete: 0x%04x\n",unsigned(status));
	
	/* Restore the previously bound frame buffer: */
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,currentFrameBuffer);
	
	/* Create the channel bridge shader: */
	try
		{
		dataItem->channelBridgeShader.addShader(compileVertexShader("ShadertoyFullscreen"));
		dataItem->channelBridgeShader.addShader(compileFragmentShader("ShadertoyChannelBridge"));
		dataItem->channelBridgeShader.link();
		dataItem->channelBridgeShader.setNumUniforms(6);
		dataItem->channelBridgeShader.setUniformLocation("sourceRectSampler");
		dataItem->channelBridgeShader.setUniformLocation("sourceSize");
		dataItem->channelBridgeShader.setUniformLocation("sourceKind");
		dataItem->channelBridgeShader.setUniformLocation("normalizationRange");
		dataItem->channelBridgeShader.setUniformLocation("outputSize");
		dataItem->channelBridgeShader.setUniformLocation("bathymetryRectSampler");
		dataItem->bridgeShaderValid=true;
		}
	catch(const std::exception& err)
		{
		dataItem->channelBridgeShader.clearLinkList();
		dataItem->bridgeShaderValid=false;
		Misc::formattedConsoleError("ShadertoyAdapter: failed to compile channel bridge shader: %s\n",err.what());
		}
	
	/* Compile the initial toy shader if the output frame buffer is usable: */
	if(dataItem->framebufferComplete)
		compileToyShaderForContext(dataItem);
	}

void ShadertoyAdapter::compileToyShaderForContext(DataItem* dataItem) const
	{
	bool hadValidShader=dataItem->shaderValid;
	
	try
		{
		std::string toyPath=CONFIG_SHADERDIR;
		toyPath.append("/Shadertoys/");
		toyPath.append(config.shaderName);
		toyPath.append(".fs");
		
		std::string userSource=preprocessShadertoySource(readWholeTextFile(toyPath));
		
		const char* header=
			"uniform vec3 iResolution;\n"
			"uniform float iTime;\n"
			"uniform float iTimeDelta;\n"
			"uniform float iFrameRate;\n"
			"uniform int iFrame;\n"
			"uniform vec4 iMouse;\n"
			"uniform vec4 iDate;\n"
			"uniform float iSampleRate;\n"
			"uniform float iChannelTime[4];\n"
			"uniform vec3 iChannelResolution[4];\n"
			"uniform sampler2D iChannel0;\n"
			"uniform sampler2D iChannel1;\n"
			"uniform sampler2D iChannel2;\n"
			"uniform sampler2D iChannel3;\n"
			"uniform vec4 sandboxParams0;\n"
			"\n";
		
		const char* wrapper=
			"\n"
			"void main()\n"
			"\t{\n"
			"\tvec4 color=vec4(0.0);\n"
			"\tmainImage(color,gl_FragCoord.xy);\n"
			"\tgl_FragColor=vec4(color.rgb,1.0);\n"
			"\t}\n";
		
		dataItem->toyShader.clearLinkList();
		dataItem->toyShader.addShader(compileVertexShader("ShadertoyFullscreen"));
		dataItem->toyShader.addShader(glCompileFragmentShaderFromStrings(3,header,userSource.c_str(),wrapper));
		dataItem->toyShader.link();
		
		/* Register uniforms in exact upload order. */
		dataItem->toyShader.setNumUniforms(15);
		dataItem->toyShader.setUniformLocation("iResolution");
		dataItem->toyShader.setUniformLocation("iTime");
		dataItem->toyShader.setUniformLocation("iTimeDelta");
		dataItem->toyShader.setUniformLocation("iFrameRate");
		dataItem->toyShader.setUniformLocation("iFrame");
		dataItem->toyShader.setUniformLocation("iMouse");
		dataItem->toyShader.setUniformLocation("iDate");
		dataItem->toyShader.setUniformLocation("iSampleRate");
		dataItem->toyShader.setUniformLocation("iChannelTime");
		dataItem->toyShader.setUniformLocation("iChannelResolution");
		dataItem->toyShader.setUniformLocation("iChannel0");
		dataItem->toyShader.setUniformLocation("iChannel1");
		dataItem->toyShader.setUniformLocation("iChannel2");
		dataItem->toyShader.setUniformLocation("iChannel3");
		dataItem->toyShader.setUniformLocation("sandboxParams0");
		
		dataItem->compiledVersion=sourceVersion;
		dataItem->shaderValid=true;
		lastCompileError.clear();
		}
	catch(const std::exception& err)
		{
		dataItem->toyShader.clearLinkList();
		dataItem->compiledVersion=sourceVersion;
		dataItem->shaderValid=hadValidShader;
		lastCompileError=err.what();
		Misc::formattedConsoleError("ShadertoyAdapter: failed to compile %s: %s\n",config.shaderName.c_str(),err.what());
		}
	}

void ShadertoyAdapter::setEnabled(bool newEnabled)
	{
	config.enabled=newEnabled;
	}

void ShadertoyAdapter::setShaderName(const std::string& newShaderName)
	{
	if(!isSafeShaderStem(newShaderName))
		{
		Misc::formattedConsoleError("ShadertoyAdapter: invalid shader name '%s'\n",newShaderName.c_str());
		return;
		}
	
	config.shaderName=newShaderName;
	++sourceVersion;
	}

void ShadertoyAdapter::reload(void)
	{
	++sourceVersion;
	}

void ShadertoyAdapter::setOpacity(float newOpacity)
	{
	if(newOpacity<0.0f)
		config.opacity=0.0f;
	else if(newOpacity>1.0f)
		config.opacity=1.0f;
	else
		config.opacity=newOpacity;
	}

void ShadertoyAdapter::setBlendMode(BlendMode newBlendMode)
	{
	config.blendMode=newBlendMode;
	}

void ShadertoyAdapter::setElevationRange(float newElevMin,float newElevMax)
	{
	/* Reject degenerate bands; the bridge shader guards its divisor, but a
	   collapsed band would render every toy input flat: */
	if(newElevMax-newElevMin<0.1f)
		return;

	config.elevMin=newElevMin;
	config.elevMax=newElevMax;
	}

void ShadertoyAdapter::setChannelSource(int channel,ChannelSource source)
	{
	if(channel<0||channel>=4)
		return;
	
	config.channels[channel]=source;
	}

void ShadertoyAdapter::setMouseMode(MouseMode newMouseMode)
	{
	config.mouseMode=newMouseMode;
	}

void ShadertoyAdapter::setRenderEveryN(unsigned int newRenderEveryN)
	{
	config.renderEveryN=newRenderEveryN!=0?newRenderEveryN:1;
	}

void ShadertoyAdapter::setMouse(float x,float y,float clickX,float clickY)
	{
	mouse[0]=x;
	mouse[1]=y;
	mouse[2]=clickX;
	mouse[3]=clickY;
	}

void ShadertoyAdapter::noteClick(float x,float y)
	{
	mouse[0]=x;
	mouse[1]=y;
	mouse[2]=x;
	mouse[3]=y;
	}

void ShadertoyAdapter::holdPreviousMouse(void)
	{
	}

void ShadertoyAdapter::updateChannelTextures(GLContextData& contextData,TextureTracker& textureTracker,DataItem* dataItem) const
	{
	/* Start with all channels bound to the black fallback. */
	for(int channel=0;channel<4;++channel)
		{
		dataItem->boundChannelTextures[channel]=dataItem->blackTexture;
		dataItem->channelWidths[channel]=1;
		dataItem->channelHeights[channel]=1;
		}
	
	/* Save relevant OpenGL state and the currently bound frame buffer: */
	glPushAttrib(GL_COLOR_BUFFER_BIT|GL_VIEWPORT_BIT|GL_ENABLE_BIT);
	GLint currentFrameBuffer;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT,&currentFrameBuffer);
	
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,dataItem->framebufferObject);
	glViewport(0,0,dataItem->width,dataItem->height);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_BLEND);
	
	for(int channel=0;channel<4;++channel)
		{
		ChannelSource source=config.channels[channel];
		
		if(source==CHANNEL_NONE)
			continue;
		else if(source==CHANNEL_NOISE)
			{
			dataItem->boundChannelTextures[channel]=dataItem->noiseTexture;
			dataItem->channelWidths[channel]=256;
			dataItem->channelHeights[channel]=256;
			}
		else if(source==CHANNEL_PREVIOUS)
			{
			dataItem->boundChannelTextures[channel]=dataItem->outputTextures[dataItem->currentOutput];
			dataItem->channelWidths[channel]=dataItem->width;
			dataItem->channelHeights[channel]=dataItem->height;
			}
		else if(source==CHANNEL_BATHYMETRY&&waterTable!=0&&dataItem->bridgeShaderValid)
			{
			glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT,GL_COLOR_ATTACHMENT0_EXT,GL_TEXTURE_2D,dataItem->channelTextures[channel],0);
			glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT);
			
			dataItem->channelBridgeShader.use();
			textureTracker.reset();
			
			dataItem->channelBridgeShader.uploadUniform(waterTable->bindBathymetryTexture(contextData,textureTracker,true));
			dataItem->channelBridgeShader.uploadUniform(GLfloat(waterTable->getBathymetrySize(0)),GLfloat(waterTable->getBathymetrySize(1)));
			dataItem->channelBridgeShader.uploadUniform(GLint(0));
			dataItem->channelBridgeShader.uploadUniform(GLfloat(config.elevMin),GLfloat(config.elevMax));
			dataItem->channelBridgeShader.uploadUniform(GLfloat(dataItem->width),GLfloat(dataItem->height));
			dataItem->channelBridgeShader.uploadUniform(waterTable->bindBathymetryTexture(contextData,textureTracker,true));

			drawFullscreenQuad();

			dataItem->boundChannelTextures[channel]=dataItem->channelTextures[channel];
			dataItem->channelWidths[channel]=dataItem->width;
			dataItem->channelHeights[channel]=dataItem->height;
			}
		else if(source==CHANNEL_WATER&&waterTable!=0&&dataItem->bridgeShaderValid)
			{
			glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT,GL_COLOR_ATTACHMENT0_EXT,GL_TEXTURE_2D,dataItem->channelTextures[channel],0);
			glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT);

			dataItem->channelBridgeShader.use();
			textureTracker.reset();

			dataItem->channelBridgeShader.uploadUniform(waterTable->bindQuantityTexture(contextData,textureTracker,true));
			dataItem->channelBridgeShader.uploadUniform(GLfloat(waterTable->getSize()[0]),GLfloat(waterTable->getSize()[1]));
			dataItem->channelBridgeShader.uploadUniform(GLint(1));
			dataItem->channelBridgeShader.uploadUniform(GLfloat(config.waterFlowScale),GLfloat(config.waterMaxDepth));
			dataItem->channelBridgeShader.uploadUniform(GLfloat(dataItem->width),GLfloat(dataItem->height));
			dataItem->channelBridgeShader.uploadUniform(waterTable->bindBathymetryTexture(contextData,textureTracker,true));
			
			drawFullscreenQuad();
			
			dataItem->boundChannelTextures[channel]=dataItem->channelTextures[channel];
			dataItem->channelWidths[channel]=dataItem->width;
			dataItem->channelHeights[channel]=dataItem->height;
			}
		else
			{
			int sourceIndex=int(source);
			if(sourceIndex>=0&&sourceIndex<7&&!warnedUnavailableSources[sourceIndex])
				{
				warnedUnavailableSources[sourceIndex]=true;
				Misc::formattedConsoleWarning("ShadertoyAdapter: channel source %d unavailable; binding black\n",sourceIndex);
				}
			}
		}
	
	Shader::unuse();
	
	/* Restore adapter output attachment and previous OpenGL state: */
	glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT,GL_COLOR_ATTACHMENT0_EXT,GL_TEXTURE_2D,dataItem->outputTextures[dataItem->currentOutput],0);
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,currentFrameBuffer);
	glPopAttrib();
	}

void ShadertoyAdapter::renderFrame(GLContextData& contextData,TextureTracker& textureTracker,double appTime,float frameTime) const
	{
	(void)appTime;
	
	/* Count every call, including disabled and skipped frames. */
	unsigned int currentFrame=frameCounter++;
	
	if(!config.enabled)
		return;
	
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);
	if(!dataItem->framebufferComplete)
		return;
	
	if(dataItem->compiledVersion!=sourceVersion)
		compileToyShaderForContext(dataItem);
	
	if(!dataItem->shaderValid)
		return;
	
	unsigned int renderEveryN=config.renderEveryN!=0?config.renderEveryN:1;
	if(currentFrame%renderEveryN!=0)
		return;
	
	accumulatedTime+=double(frameTime);
	
	/* Update any sandbox data channels before the toy pass samples them. */
	updateChannelTextures(contextData,textureTracker,dataItem);
	
	/* Save relevant OpenGL state and the currently bound frame buffer: */
	glPushAttrib(GL_COLOR_BUFFER_BIT|GL_VIEWPORT_BIT|GL_ENABLE_BIT);
	GLint currentFrameBuffer;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT,&currentFrameBuffer);
	
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,dataItem->framebufferObject);
	int writeOutput=1-dataItem->currentOutput;
	glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT,GL_COLOR_ATTACHMENT0_EXT,GL_TEXTURE_2D,dataItem->outputTextures[writeOutput],0);
	glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT);
	glViewport(0,0,dataItem->width,dataItem->height);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_BLEND);
	
	glClearColor(0.0f,0.0f,0.0f,1.0f);
	glClear(GL_COLOR_BUFFER_BIT);
	
	dataItem->toyShader.use();
	textureTracker.reset();
	
	GLfloat resolution[3]={GLfloat(dataItem->width),GLfloat(dataItem->height),1.0f};
	GLfloat channelTime[4]=
		{
		GLfloat(accumulatedTime),
		GLfloat(accumulatedTime),
		GLfloat(accumulatedTime),
		GLfloat(accumulatedTime)
		};
	GLfloat channelResolution[12];
	for(int i=0;i<4;++i)
		{
		channelResolution[i*3+0]=GLfloat(dataItem->channelWidths[i]);
		channelResolution[i*3+1]=GLfloat(dataItem->channelHeights[i]);
		channelResolution[i*3+2]=1.0f;
		}
	GLfloat mouseValue[4]={mouse[0],mouse[1],mouse[2],mouse[3]};
	if(config.mouseMode==MOUSE_FIXED_CENTER)
		{
		mouseValue[0]=GLfloat(dataItem->width)*0.5f;
		mouseValue[1]=GLfloat(dataItem->height)*0.5f;
		mouseValue[2]=mouseValue[0];
		mouseValue[3]=mouseValue[1];
		}
	GLfloat date[4];
	fillDate(date);
	GLfloat frameRate=frameTime>0.0001f?1.0f/frameTime:60.0f;
	
	/* Upload uniforms in the exact registration order. */
	dataItem->toyShader.uploadUniform3v(1,resolution);
	dataItem->toyShader.uploadUniform(GLfloat(accumulatedTime));
	dataItem->toyShader.uploadUniform(GLfloat(frameTime));
	dataItem->toyShader.uploadUniform(frameRate);
	dataItem->toyShader.uploadUniform(GLint(currentFrame));
	dataItem->toyShader.uploadUniform4v(1,mouseValue);
	dataItem->toyShader.uploadUniform4v(1,date);
	dataItem->toyShader.uploadUniform(44100.0f);
	dataItem->toyShader.uploadUniform1v(4,channelTime);
	dataItem->toyShader.uploadUniform3v(4,channelResolution);
	for(int channel=0;channel<4;++channel)
		dataItem->toyShader.uploadUniform(textureTracker.bindTexture(GL_TEXTURE_2D,dataItem->boundChannelTextures[channel]));
	GLfloat sandboxParams0[4]={config.opacity,GLfloat(config.blendMode),0.0f,0.0f};
	dataItem->toyShader.uploadUniform4v(1,sandboxParams0);
	
	drawFullscreenQuad();
	dataItem->rendered=true;
	dataItem->currentOutput=writeOutput;
	
	/* Uninstall the shader and restore OpenGL state: */
	Shader::unuse();
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,currentFrameBuffer);
	glPopAttrib();
	}

GLint ShadertoyAdapter::bindOutputTexture(GLContextData& contextData,TextureTracker& textureTracker,bool linearSampling) const
	{
	/* Get the data item: */
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);
	
	GLuint texture=(!config.enabled||!dataItem->rendered)?dataItem->blackTexture:dataItem->outputTextures[dataItem->currentOutput];
	GLint textureUnit=textureTracker.bindTexture(GL_TEXTURE_2D,texture);
	
	GLint filter=linearSampling?GL_LINEAR:GL_NEAREST;
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,filter);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,filter);
	
	return textureUnit;
	}
