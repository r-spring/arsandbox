/***********************************************************************
ShadertoyAdapter - GLObject wrapper to render local Shadertoy-style
fragment shaders into an offscreen GL_TEXTURE_2D for later compositing on
the sandbox surface.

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

#ifndef SHADERTOYADAPTER_INCLUDED
#define SHADERTOYADAPTER_INCLUDED

#include <string>
#include <GL/gl.h>
#include <GL/Extensions/GLARBShaderObjects.h>
#include <GL/GLObject.h>
#include <GL/GLContextData.h>

#include "Shader.h"

/* Forward declarations: */
class TextureTracker;
class WaterTable2;

class ShadertoyAdapter:public GLObject
	{
	/* Embedded classes: */
	public:
	enum BlendMode
		{
		BLEND_ADD=0,
		BLEND_SCREEN,
		BLEND_MIX,
		BLEND_MULTIPLY,
		BLEND_PORTAL,
		BLEND_SOFTLIGHT,
		BLEND_WARP
		};
	
	enum MouseMode
		{
		MOUSE_FIXED_CENTER=0,
		MOUSE_CURSOR,
		MOUSE_HAND_CENTROID,
		MOUSE_LAST_FISTBUMP
		};
	
	enum ChannelSource
		{
		CHANNEL_NONE=0,
		CHANNEL_NOISE,
		CHANNEL_BATHYMETRY,
		CHANNEL_WATER,
		CHANNEL_REACTION,
		CHANNEL_PHYSARUM,
		CHANNEL_PREVIOUS
		};
	
	struct Config
		{
		/* Elements: */
		public:
		unsigned int width,height; // Offscreen render target size
		std::string shaderName; // File stem in CONFIG_SHADERDIR/Shadertoys
		bool enabled; // Flag whether the toy pass renders
		float opacity; // Surface-composite opacity, also exposed to toy shaders
		BlendMode blendMode; // Surface-composite blend mode
		MouseMode mouseMode; // How iMouse is populated
		ChannelSource channels[4]; // Sources for iChannel0..3
		unsigned int renderEveryN; // Frame skip interval
		float elevMin,elevMax; // Elevation normalization range in world units
		float waterMaxDepth; // Water depth normalization scale in world units
		float waterFlowScale; // Water partial-discharge normalization scale
		
		/* Constructors and destructors: */
		Config(void);
		};
	
	private:
	struct DataItem:public GLObject::DataItem // Per-OpenGL-context state
		{
		/* Elements: */
		public:
		GLuint outputTextures[2]; // Ping-pong GL_TEXTURE_2D color outputs
		int currentOutput; // Index of most recently completed output texture
		GLuint blackTexture; // Shared per-context 1x1 black GL_TEXTURE_2D
		GLuint noiseTexture; // Shared per-context 256x256 RGBA8 noise GL_TEXTURE_2D
		GLuint channelTextures[4]; // Bridge output textures for sandbox channels
		GLuint boundChannelTextures[4]; // Textures currently bound to iChannel0..3
		unsigned int channelWidths[4],channelHeights[4]; // Bound channel dimensions
		GLuint framebufferObject; // Frame buffer targeting an output texture or a channel texture
		Shader toyShader; // Generated Shadertoy wrapper shader
		Shader channelBridgeShader; // Rectangle/source -> normalized 2D bridge
		unsigned int compiledVersion; // Source version most recently attempted in this context
		unsigned int width,height; // Actual texture dimensions in this context
		bool shaderValid; // Flag whether toyShader contains a usable program
		bool bridgeShaderValid; // Flag whether channelBridgeShader contains a usable program
		bool framebufferComplete; // Flag whether output FBO setup succeeded
		bool rendered; // Flag whether the current output texture contains a rendered toy frame
		
		/* Constructors and destructors: */
		DataItem(void);
		virtual ~DataItem(void);
		};
	
	/* Elements: */
	Config config; // Adapter configuration
	const WaterTable2* waterTable; // Water table providing bathymetry bridge input
	unsigned int sourceVersion; // Incremented when toy source should be reloaded
	mutable unsigned int frameCounter; // Total renderFrame calls
	mutable double accumulatedTime; // Toy clock advanced only on rendered frames
	GLfloat mouse[4]; // Current Shadertoy iMouse value
	mutable std::string lastCompileError; // Last toy compile/load error
	mutable bool warnedUnavailableSources[7]; // One-shot channel source warnings
	
	/* Private methods: */
	void compileToyShaderForContext(DataItem* dataItem) const;
	void updateChannelTextures(GLContextData& contextData,TextureTracker& textureTracker,DataItem* dataItem) const;
	
	/* Constructors and destructors: */
	public:
	ShadertoyAdapter(const Config& cfg,const WaterTable2* wt);
	virtual ~ShadertoyAdapter(void);
	
	/* Methods from class GLObject: */
	virtual void initContext(GLContextData& contextData) const;
	
	/* New methods: */
	void setEnabled(bool newEnabled);
	bool isEnabled(void) const
		{
		return config.enabled;
		}
	void setShaderName(const std::string& newShaderName);
	void reload(void);
	void setOpacity(float newOpacity);
	float getOpacity(void) const
		{
		return config.opacity;
		}
	void setBlendMode(BlendMode newBlendMode);
	BlendMode getBlendMode(void) const
		{
		return config.blendMode;
		}
	void setElevationRange(float newElevMin,float newElevMax);
	void setChannelSource(int channel,ChannelSource source);
	void setMouseMode(MouseMode newMouseMode);
	void setRenderEveryN(unsigned int newRenderEveryN);
	void setMouse(float x,float y,float clickX,float clickY);
	void noteClick(float x,float y);
	void holdPreviousMouse(void);
	void renderFrame(GLContextData& contextData,TextureTracker& textureTracker,double appTime,float frameTime) const;
	GLint bindOutputTexture(GLContextData& contextData,TextureTracker& textureTracker,bool linearSampling) const;
	const Config& getConfig(void) const
		{
		return config;
		}
	const std::string& getLastCompileError(void) const
		{
		return lastCompileError;
		}
	};

#endif
