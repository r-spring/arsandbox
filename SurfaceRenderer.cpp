/***********************************************************************
SurfaceRenderer - Class to render a surface defined by a regular grid in
depth image space.
Copyright (c) 2012-2025 Oliver Kreylos

This file is part of the Augmented Reality Sandbox (SARndbox).

The Augmented Reality Sandbox is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the
License, or (at your option) any later version.

The Augmented Reality Sandbox is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License along
with the Augmented Reality Sandbox; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA
***********************************************************************/

#include "SurfaceRenderer.h"

#include <string>
#include <vector>
#include <Misc/PrintInteger.h>
#include <Misc/MessageLogger.h>
#include <GL/gl.h>
#include <GL/GLMiscTemplates.h>
#include <GL/GLVertexArrayParts.h>
#include <GL/Extensions/GLARBFragmentShader.h>
#include <GL/Extensions/GLARBTextureFloat.h>
#include <GL/Extensions/GLARBTextureRectangle.h>
#include <GL/Extensions/GLARBTextureRg.h>
#include <GL/Extensions/GLARBVertexShader.h>
#include <GL/Extensions/GLEXTFramebufferObject.h>
#include <GL/GLLightTracker.h>
#include <GL/GLClipPlaneTracker.h>
#include <GL/GLContextData.h>
#include <GL/GLTransformationWrappers.h>
#include <GL/GLGeometryVertex.h>

#include "TextureTracker.h"
#include "DepthImageRenderer.h"
#include "ElevationColorMap.h"
#include "WaterTable2.h"
#include "CrustField.h"
#include "ReactionField.h"
#include "PhysarumField.h"
#include "ShadertoyAdapter.h"
#include "AbyssSpriteAtlas.h"
#include "ShaderHelper.h"
#include "Config.h"

namespace {

template <class T,GLfloat T::*MemberParam>
struct FloatMember
	{
	};

template <class T>
char hasTerrainMaskLow(FloatMember<T,&T::terrainMaskLow>*);

template <class T>
int hasTerrainMaskLow(...);

template <class T>
char hasTerrainMaskHigh(FloatMember<T,&T::terrainMaskHigh>*);

template <class T>
int hasTerrainMaskHigh(...);

template <bool hasLow,bool hasHigh>
struct ShadertoyTerrainMask
	{
	template <class ConfigParam>
	static GLfloat low(const ConfigParam&)
		{
		return 0.0f;
		}

	template <class ConfigParam>
	static GLfloat high(const ConfigParam&)
		{
		return 1.0f;
		}
	};

template <>
struct ShadertoyTerrainMask<true,true>
	{
	template <class ConfigParam>
	static GLfloat low(const ConfigParam& config)
		{
		return config.terrainMaskLow;
		}

	template <class ConfigParam>
	static GLfloat high(const ConfigParam& config)
		{
		return config.terrainMaskHigh;
		}
	};

}

/******************************************
Methods of class SurfaceRenderer::DataItem:
******************************************/

SurfaceRenderer::DataItem::DataItem(void)
	:contourLineFramebufferObject(0),contourLineDepthBufferObject(0),contourLineColorTextureObject(0),contourLineVersion(0),
	 surfaceSettingsVersion(0),lightTrackerVersion(0),clipPlaneTrackerVersion(0),clipping(false),abyssAtlasTexture(0)
	{
	}

SurfaceRenderer::DataItem::~DataItem(void)
	{
	/* Release all allocated buffers and textures: */
	glDeleteFramebuffersEXT(1,&contourLineFramebufferObject);
	glDeleteRenderbuffersEXT(1,&contourLineDepthBufferObject);
	glDeleteTextures(1,&contourLineColorTextureObject);
	/* abyssAtlasTexture is owned by the AbyssSpriteAtlas (which deletes it), so it is not released here. */
	}

/********************************
Methods of class SurfaceRenderer:
********************************/

void SurfaceRenderer::shaderSourceFileChanged(const IO::FileMonitor::Event& event)
	{
	/* Invalidate the single-pass surface shader: */
	++surfaceSettingsVersion;
	}

void SurfaceRenderer::updateSinglePassSurfaceShader(const GLLightTracker& lt,const GLClipPlaneTracker& cpt,SurfaceRenderer::DataItem* dataItem) const
	{
	/* Access the single-pass surface shader: */
	Shader& shader=dataItem->heightMapShader;
	
	try
		{
		/*******************************************************************
		Assemble and compile the surface rendering vertex shader:
		*******************************************************************/
		
		/* Assemble the function and declaration strings: */
		std::string vertexFunctions="\
			#extension GL_ARB_texture_rectangle : enable\n";
		
		std::string vertexUniforms="\
			uniform sampler2DRect depthSampler; // Sampler for the depth image-space elevation texture\n\
			uniform mat4 depthProjection; // Transformation from depth image space to camera space\n\
			uniform mat4 projectionModelviewDepthProjection; // Transformation from depth image space to clip space\n";
		
		std::string vertexVaryings;
		vertexVaryings+="\tvarying vec3 shockwaveCc; // Camera-space position for energy-wave effect\n";

		/* Assemble the vertex shader's main function: */
		std::string vertexMain="\
			void main()\n\
				{\n\
				/* Get the vertex' depth image-space z coordinate from the texture: */\n\
				vec4 vertexDic=gl_Vertex;\n\
				vertexDic.z=texture2DRect(depthSampler,gl_Vertex.xy).r;\n\
				\n\
				/* Transform the vertex from depth image space to camera space and normalize it: */\n\
				vec4 vertexCc=depthProjection*vertexDic;\n\
				vertexCc/=vertexCc.w;\n\
				\n";
		vertexMain+="\t\t\t\tshockwaveCc=vertexCc.xyz;\n\t\t\t\t\n";

		if(elevationColorMap!=0)
			{
			/* Add declarations for height mapping: */
			vertexUniforms+="\
				uniform vec4 heightColorMapPlaneEq; // Plane equation of the base plane in camera space, scaled for height map textures\n";
			
			vertexVaryings+="\
				varying float heightColorMapTexCoord; // Texture coordinate for the height color map\n";

			/* Add height mapping code to vertex shader's main function: */
			vertexMain+="\
				/* Plug camera-space vertex into the scaled and offset base plane equation: */\n\
				heightColorMapTexCoord=dot(heightColorMapPlaneEq,vertexCc);\n\
				\n";
			}

		if(drawDippingBed)
			{
			/* Add declarations for dipping bed rendering: */
			if(dippingBedFolded)
				{
				vertexUniforms+="\
					uniform float dbc[5]; // Dipping bed coefficients\n";
				}
			else
				{
				vertexUniforms+="\
					uniform vec4 dippingBedPlaneEq; // Plane equation of the dipping bed\n";
				}

			vertexVaryings+="\
				varying float dippingBedDistance; // Vertex distance to dipping bed\n";

			/* Add dipping bed code to vertex shader's main function: */
			if(dippingBedFolded)
				{
				vertexMain+="\
					/* Calculate distance from camera-space vertex to dipping bed equation: */\n\
					dippingBedDistance=vertexCc.z-(((1.0-dbc[3])+cos(dbc[0]*vertexCc.x)*dbc[3])*sin(dbc[1]*vertexCc.y)*dbc[2]+dbc[4]);\n\
					\n";
				}
			else
				{
				vertexMain+="\
					/* Plug camera-space vertex into the dipping bed equation: */\n\
					dippingBedDistance=dot(dippingBedPlaneEq,vertexCc);\n\
					\n";
				}
			}
		
		/* Check if there are any enabled clipping planes: */
		int numClipPlanes=cpt.getNumEnabledClipPlanes();
		
		/* Check if we need the vertex's eye-space position: */
		if(illuminate||numClipPlanes>0)
			{
			vertexUniforms+="\
				uniform mat4 modelview; // Transformation from camera space to eye space\n";
			
			vertexMain+="\
				/* Transform the vertex from depth image space to eye space: */\n\
				vec4 vertexEc=modelview*vertexCc;\n";
			}
		
		if(illuminate)
			{
			/* Add declarations for illumination: */
			vertexUniforms+="\
				uniform mat4 tangentModelviewDepthProjection; // Transformation from depth image space to eye space for tangent planes\n";
			
			vertexVaryings+="\
				varying vec4 diffColor,specColor; // Diffuse and specular colors, interpolated separately for correct highlights\n";
			
			/* Add illumination code to vertex shader's main function: */
			vertexMain+="\
				/* Calculate the vertex' tangent plane equation in depth image space: */\n\
				vec4 tangentDic;\n\
				tangentDic.x=texture2DRect(depthSampler,vec2(vertexDic.x-1.0,vertexDic.y)).r-texture2DRect(depthSampler,vec2(vertexDic.x+1.0,vertexDic.y)).r;\n\
				tangentDic.y=texture2DRect(depthSampler,vec2(vertexDic.x,vertexDic.y-1.0)).r-texture2DRect(depthSampler,vec2(vertexDic.x,vertexDic.y+1.0)).r;\n\
				tangentDic.z=2.0;\n\
				tangentDic.w=-dot(vertexDic.xyz,tangentDic.xyz)/vertexDic.w;\n\
				\n\
				/* Transform the vertex's tangent plane from depth image space to eye space: */\n\
				vec3 normalEc=normalize((tangentModelviewDepthProjection*tangentDic).xyz);\n\
				\n\
				/* Initialize the color accumulators: */\n\
				diffColor=gl_LightModel.ambient*gl_FrontMaterial.ambient;\n\
				specColor=vec4(0.0,0.0,0.0,0.0);\n\
				\n";
			
			/* Call the appropriate light accumulation function for every enabled light source: */
			bool firstLight=true;
			for(int lightIndex=0;lightIndex<lt.getMaxNumLights();++lightIndex)
				if(lt.getLightState(lightIndex).isEnabled())
					{
					/* Create the light accumulation function: */
					vertexFunctions.push_back('\n');
					vertexFunctions+=lt.createAccumulateLightFunction(lightIndex);
					
					if(firstLight)
						{
						vertexMain+="\
							/* Call the light accumulation functions for all enabled light sources: */\n";
						firstLight=false;
						}
					
					/* Call the light accumulation function from vertex shader's main function: */
					vertexMain+="\
						accumulateLight";
					char liBuffer[12];
					vertexMain.append(Misc::print(lightIndex,liBuffer+11));
					vertexMain+="(vertexEc,normalEc,gl_FrontMaterial.ambient,gl_FrontMaterial.diffuse,gl_FrontMaterial.specular,gl_FrontMaterial.shininess,diffColor,specColor);\n";
					}
			if(!firstLight)
				vertexMain+="\
					\n";
			}
		
		if(waterTable!=0)
			{
			/* Add declarations for water handling: */
			vertexUniforms+="\
				uniform mat4 waterTransform; // Transformation from camera space to water level texture coordinate space\n";
			vertexVaryings+="\
				varying vec2 waterTexCoord; // Texture coordinate for water level texture\n";
			
			/* Add water handling code to vertex shader's main function: */
			vertexMain+="\
				/* Transform the vertex from camera space to water level texture coordinate space: */\n\
				waterTexCoord=(waterTransform*vertexCc).xy;\n\
				\n";
			}
		
		if(numClipPlanes>0)
			{
			/* Find the highest index of any enabled clip planes: */
			int maxCPIndex=-1;
			for(int i=0;i<cpt.getMaxNumClipPlanes();++i)
				if(cpt.getClipPlaneState(i).isEnabled()&&maxCPIndex<i)
					maxCPIndex=i;
			
			/* Add declarations for clipping: */
			vertexVaryings+="\
				varying float gl_ClipDistance[";
			char maxCPIndexBuffer[11];
			vertexVaryings+=Misc::print(maxCPIndex+1,maxCPIndexBuffer+10);
			vertexVaryings+="]; // Vertex clip plane distances for all enabled clipping planes\n";
			
			vertexMain+=cpt.createCalcClipDistances("vertexEc");
			}
		
		/* Finish the vertex shader's main function: */
		vertexMain+="\
				/* Transform vertex from depth image space to clip space: */\n\
				gl_Position=projectionModelviewDepthProjection*vertexDic;\n\
				}\n";
		
		/* Compile the vertex shader: */
		shader.addShader(glCompileVertexShaderFromStrings(7,vertexFunctions.c_str(),"\t\t\n",vertexUniforms.c_str(),"\t\t\n",vertexVaryings.c_str(),"\t\t\n",vertexMain.c_str()));
		
		/*******************************************************************
		Assemble and compile the surface rendering fragment shaders:
		*******************************************************************/
		
		/* Assemble the fragment shader's function declarations: */
		std::string fragmentDeclarations;
		
		/* Assemble the fragment shader's uniform and varying variables: */
		std::string fragmentUniforms;
		fragmentUniforms+="\tuniform int shockwaveCount;\n\tuniform vec4 shockwaves[8];\n\tuniform vec4 shockwaveColor[8];\n\tuniform float shockwaveRingWidth;\n\tuniform vec4 shockwaveBasePlane;\n";
		std::string fragmentVaryings;
		fragmentVaryings+="\tvarying vec3 shockwaveCc;\n";
		/* Wave packet profile: asymmetric primary crest (sharp leading edge, long
	   trailing tail), a weaker secondary crest behind it, crest glitter driven
	   by the ring's own expansion, and a faint luminous wake inside the disc.
	   Hand halos (small radius, low amplitude) share the profile and read as
	   soft breathing rings. No new uniforms. */
		fragmentVaryings+="float shockwaveWarp(vec3 pos)\n\t{\n\tfloat d=0.0;\n\tfor(int i=0;i<8;++i)\n\t\t{\n\t\tif(i>=shockwaveCount)\n\t\t\tbreak;\n\t\tvec3 dv=pos-shockwaves[i].xyz;float h=dot(shockwaveBasePlane.xyz,pos)+shockwaveBasePlane.w;float dd=sqrt(max(0.0,dot(dv,dv)-h*h))-shockwaves[i].w;\n\t\tfloat lw=dd>0.0?shockwaveRingWidth*0.6:shockwaveRingWidth*1.6;\n\t\tif(abs(dd)<lw)\n\t\t\td+=sign(dd)*cos(dd/lw*1.5707963)*shockwaveColor[i].a*0.1;\n\t\tfloat d2=dd+shockwaveRingWidth*1.2;\n\t\tif(abs(d2)<shockwaveRingWidth*0.7)\n\t\t\td+=sign(d2)*cos(d2/(shockwaveRingWidth*0.7)*1.5707963)*shockwaveColor[i].a*0.04;\n\t\t}\n\treturn d;\n\t}\n";
		fragmentVaryings+="vec3 shockwaveGlow(vec3 pos)\n\t{\n\tvec3 c=vec3(0.0);\n\tfor(int i=0;i<8;++i)\n\t\t{\n\t\tif(i>=shockwaveCount)\n\t\t\tbreak;\n\t\tvec3 dv=pos-shockwaves[i].xyz;float h=dot(shockwaveBasePlane.xyz,pos)+shockwaveBasePlane.w;float dd=sqrt(max(0.0,dot(dv,dv)-h*h))-shockwaves[i].w;\n\t\tfloat w=shockwaveRingWidth;\n\t\tfloat lw=dd>0.0?w*0.6:w*1.6;\n\t\tfloat f=0.0;\n\t\tif(abs(dd)<lw)\n\t\t\t{\n\t\t\tf=cos(dd/lw*1.5707963);\n\t\t\tf*=f;\n\t\t\t}\n\t\tfloat d2=dd+w*1.2;\n\t\tif(abs(d2)<w*0.7)\n\t\t\t{\n\t\t\tfloat g=cos(d2/(w*0.7)*1.5707963);\n\t\t\tf+=g*g*0.45;\n\t\t\t}\n\t\tfloat sp=fract(sin(dot(pos.xy,vec2(12.9898,78.233))+shockwaves[i].w*9.0)*43758.5453);\n\t\tf*=0.8+0.45*sp;\n\t\tif(dd<0.0&&shockwaves[i].w>0.0)\n\t\t\tf+=0.07*max(0.0,1.0+dd/max(shockwaves[i].w,1.0));\n\t\tc+=shockwaveColor[i].rgb*(f*shockwaveColor[i].a);\n\t\t}\n\treturn min(c,vec3(1.0));\n\t}\n";

		/* Assemble the fragment shader's main function: */
		std::string fragmentMain="\
			void main()\n\
				{\n";
		
		if(elevationColorMap!=0)
			{
			/* Add declarations for height mapping: */
			fragmentUniforms+="\
				uniform sampler1D heightColorMapSampler;\n";
			fragmentVaryings+="\
				varying float heightColorMapTexCoord; // Texture coordinate for the height color map\n";
			
			/* Add height mapping code to the fragment shader's main function: */
			fragmentMain+="\
				/* Get the fragment's color from the height color map: */\n\
				float hcmTC=heightColorMapTexCoord+shockwaveWarp(shockwaveCc);\n\
				vec4 baseColor=texture1D(heightColorMapSampler,hcmTC);\n\
				\n";
			}
		else
			{
			fragmentMain+="\
				/* Set the surface's base color to white: */\n\
				vec4 baseColor=vec4(1.0,1.0,1.0,1.0);\n\
				\n";
			}

		if(drawDippingBed)
			{
			/* Add declarations for dipping bed rendering: */
			fragmentUniforms+="\
				uniform float dippingBedThickness; // Thickness of dipping bed in camera-space units\n";

			fragmentVaryings+="\
				varying float dippingBedDistance; // Vertex distance to dipping bed plane\n";

			/* Add dipping bed code to fragment shader's main function: */
			if(elevationColorMap!=0)
				fragmentMain+="\
					vec4 strataColor=texture1D(heightColorMapSampler,0.85);\n";
			else
				fragmentMain+="\
					vec4 strataColor=vec4(1.0,0.0,0.0,1.0);\n";
			fragmentMain+="\
				/* Check fragment's dipping plane distance against dipping bed thickness: */\n\
				float w=fwidth(dippingBedDistance)*1.0;\n\
				if(dippingBedDistance<0.0)\n\
					baseColor=mix(baseColor,strataColor,smoothstep(-dippingBedThickness*0.5-w,-dippingBedThickness*0.5+w,dippingBedDistance));\n\
				else\n\
					baseColor=mix(strataColor,baseColor,smoothstep(dippingBedThickness*0.5-w,dippingBedThickness*0.5+w,dippingBedDistance));\n\
				\n";
			}
		
		if(drawContourLines)
			{
			/* Declare the contour line function: */
			fragmentDeclarations+="\
				void addContourLines(in vec2,inout vec4);\n";
			
			/* Compile the contour line shader: */
			shader.addShader(compileFragmentShader("SurfaceAddContourLines"));
			
			/* Call contour line function from fragment shader's main function: */
			fragmentMain+="\
				/* Modulate the base color by contour line color: */\n\
				addContourLines(gl_FragCoord.xy,baseColor);\n\
				\n";
			}
		
		if(illuminate)
			{
			/* Declare the illumination function: */
			fragmentDeclarations+="\
				void illuminate(inout vec4);\n";
			
			/* Compile the illumination shader: */
			shader.addShader(compileFragmentShader("SurfaceIlluminate"));
			
			/* Call illumination function from fragment shader's main function: */
			fragmentMain+="\
				/* Apply illumination to the base color: */\n\
				illuminate(baseColor);\n\
				\n";
			}
		
		if(waterTable!=0)
			{
			/* Declare the water handling functions: */
			fragmentDeclarations+="\
				void addWaterColor(in vec2,inout vec4);\n";
			
			/* Compile the water handling shader: */
			shader.addShader(compileFragmentShader("SurfaceAddWaterColor"));
			
			/* Composite the offscreen Shadertoy output before water so water and
			   the gameplay overlays (creatures) draw on top and stay visible;
			   only the main-call order moves — declaration/compile order stays
			   matched to the uniform queries and uploads: */
			if(shadertoyAdapter!=0)
				{
				fragmentDeclarations+="\
					void addShadertoyColor(in vec2 fragCoord,inout vec4 baseColor);\n";
				shader.addShader(compileFragmentShader("SurfaceAddShadertoy"));
				fragmentMain+="\
					/* Composite the offscreen Shadertoy output onto the surface: */\n\
					addShadertoyColor(gl_FragCoord.xy,baseColor);\n\
					\n";
				}

			/* Call water coloring function from fragment shader's main function: */
			fragmentMain+="\
				/* Modulate the base color with water color: */\n\
				addWaterColor(gl_FragCoord.xy,baseColor);\n\
				\n";

			/* Add the crust bloom ("sparkling crustaceans") overlay on top of the water color: */
			if(crustField!=0)
				{
				fragmentDeclarations+="\
					void addCrustColor(in vec2,inout vec4);\n";
				shader.addShader(compileFragmentShader("SurfaceAddCrust"));
				fragmentMain+="\
					/* Add the bioluminescent crust bloom overlay: */\n\
					addCrustColor(gl_FragCoord.xy,baseColor);\n\
					\n";
				}

			/* Add the abyss creature overlay (whale-vs-kraken silhouettes) on top: */
			if(abyssEnabled)
				{
				/* The main fragment unit needs its own declaration of the
				   water texture-coordinate varying to pass it to the overlay
				   (the external shader files re-declare it privately): */
				fragmentVaryings+="\
					varying vec2 waterTexCoord; // Texture coordinate for water level texture\n";
				fragmentDeclarations+="\
					void addAbyssColor(in vec2,inout vec4);\n";
				shader.addShader(compileFragmentShader("SurfaceAddAbyss"));
				fragmentMain+="\
					/* Add the abyss creature overlay: */\n\
					addAbyssColor(waterTexCoord,baseColor);\n\
					\n";
				}

			/* Add the Gray-Scott reaction-diffusion pattern overlay on top of the water color: */
			if(reactionField!=0)
				{
				fragmentDeclarations+="\
					void addReactionColor(in vec2,inout vec4);\n";
				shader.addShader(compileFragmentShader("SurfaceAddReaction"));
				fragmentMain+="\
					/* Add the reaction-diffusion pattern overlay: */\n\
					addReactionColor(gl_FragCoord.xy,baseColor);\n\
					\n";
				}

			/* Add the Physarum living-network overlay on top of the reaction-diffusion pattern: */
			if(physarumField!=0)
				{
				fragmentDeclarations+="\
					void addPhysarumColor(in vec2,inout vec4);\n";
				shader.addShader(compileFragmentShader("SurfaceAddPhysarum"));
				fragmentMain+="\
					/* Add the Physarum living-network overlay: */\n\
					addPhysarumColor(gl_FragCoord.xy,baseColor);\n\
					\n";
				}
			}

		/* Finish the fragment shader's main function: */
		fragmentMain+="\t\t\t\tbaseColor.rgb+=shockwaveGlow(shockwaveCc);\n";
		fragmentMain+="\
			/* Assign the final color to the fragment: */\n\
			gl_FragColor=baseColor;\n\
			}\n";
		
		/* Compile the fragment shader: */
		shader.addShader(glCompileFragmentShaderFromStrings(7,fragmentDeclarations.c_str(),"\t\t\n",fragmentUniforms.c_str(),"\t\t\n",fragmentVaryings.c_str(),"\t\t\n",fragmentMain.c_str()));
		
		/* Link the shader program: */
		shader.link();
		
		/*******************************************************************
		Query the shader program's uniform locations:
		*******************************************************************/
		
		/* Override the shader's number of uniform variables to avoid problems if variables aren't used in a specific external shader: */
		/* Must cover the worst-case lockstep walk below (incl. crustSampler,
		   5 Shadertoy uniforms, abyss creature uniforms, 6 abyss sprite uniforms,
		   the ambient-fish sprite rect, 2 gull-shadow uniforms, reactionSampler,
		   three reaction color uniforms, physarumSampler, two physarum color uniforms). */
		shader.setNumUniforms(56);
		
		/* Query common uniform variables: */
		shader.setUniformLocation("depthSampler");
		shader.setUniformLocation("depthProjection");
		if(elevationColorMap!=0)
			{
			/* Query height color mapping uniform variables: */
			shader.setUniformLocation("heightColorMapPlaneEq");
			shader.setUniformLocation("heightColorMapSampler");
			}
		if(drawContourLines)
			{
			shader.setUniformLocation("pixelCornerElevationSampler");
			shader.setUniformLocation("contourLineFactor");
			}
		if(drawDippingBed)
			{
			if(dippingBedFolded)
				shader.setUniformLocation("dbc");
			else
				shader.setUniformLocation("dippingBedPlaneEq");
			shader.setUniformLocation("dippingBedThickness");
			}
		if(illuminate||numClipPlanes>0)
			{
			/* Query illumination and/or clipping uniform variables: */
			shader.setUniformLocation("modelview");
			}
		if(illuminate)
			{
			/* Query illumination uniform variables: */
			shader.setUniformLocation("tangentModelviewDepthProjection");
			}
		if(waterTable!=0)
			{
			/* Query water handling uniform variables: */
			shader.setUniformLocation("waterTransform");
			shader.setUniformLocation("bathymetrySampler");
			shader.setUniformLocation("snowSampler");
			shader.setUniformLocation("quantitySampler");
			shader.setUniformLocation("waterCellSize");
			shader.setUniformLocation("waterOpacity");
			shader.setUniformLocation("waterAnimationTime");
			shader.setUniformLocation("waterColor");
			shader.setUniformLocation("waterReflectionColor");

			/* Query the Shadertoy overlay uniforms (registered inside the water block, after water uniforms and before gameplay overlays; order matches renderSinglePass): */
			if(shadertoyAdapter!=0)
				{
				shader.setUniformLocation("shadertoySampler");
				shader.setUniformLocation("shadertoyWaterGridSize");
				shader.setUniformLocation("shadertoyOpacity");
				shader.setUniformLocation("shadertoyBlendMode");
				shader.setUniformLocation("shadertoyMaskParams");
				}

			/* Query the crust bloom overlay uniform (registered inside the water block, after the water uniforms): */
			if(crustField!=0)
				shader.setUniformLocation("crustSampler");

			/* Query the abyss creature overlay uniforms (after crustSampler, before the shockwave block — order matches the uploads in renderSinglePass): */
			if(abyssEnabled)
				{
				shader.setUniformLocation("creatureCount");
				shader.setUniformLocation("creaturePos");
				shader.setUniformLocation("creatureParam");
				shader.setUniformLocation("creatureExtra");
				shader.setUniformLocation("fishCount");
				shader.setUniformLocation("fishPos");
				shader.setUniformLocation("fishParam");

				/* Sprite (bitmap flipbook) path uniforms (registered right after the fish uniforms — order matches the uploads in renderSinglePass): */
				shader.setUniformLocation("abyssAtlas");
				shader.setUniformLocation("abyssUseSprites");
				shader.setUniformLocation("abyssSprRectA");
				shader.setUniformLocation("abyssSprRectB");
				shader.setUniformLocation("abyssSprBlend");
				shader.setUniformLocation("abyssSprDissolve");

				/* Ambient-fish sprite rect + gull-shadow uniforms (registered
				   right after the creature sprite uniforms — order matches the
				   uploads in renderSinglePass): */
				shader.setUniformLocation("abyssFishRect");
				shader.setUniformLocation("abyssGullPos");
				shader.setUniformLocation("abyssGullRect");
				shader.setUniformLocation("abyssTurtleSlot");
				}

			/* Query the reaction-diffusion overlay uniform (registered inside the water block, after the abyss creature uniforms — order matches the uploads in renderSinglePass): */
			if(reactionField!=0)
				{
				shader.setUniformLocation("reactionSampler");
				shader.setUniformLocation("reactionBodyColor");
				shader.setUniformLocation("reactionRimColor");
				shader.setUniformLocation("reactionAccentColor");
				}

			/* Query the Physarum living-network overlay uniform (registered inside the water block, after the reaction-diffusion overlay — order matches the uploads in renderSinglePass): */
			if(physarumField!=0)
				{
				shader.setUniformLocation("physarumSampler");
				shader.setUniformLocation("physarumYoungColor");
				shader.setUniformLocation("physarumMatureColor");
				}
			}
		shader.setUniformLocation("shockwaveCount");
		shader.setUniformLocation("shockwaves");
		shader.setUniformLocation("shockwaveColor");
		shader.setUniformLocation("shockwaveRingWidth");
		shader.setUniformLocation("shockwaveBasePlane");
		shader.setUniformLocation("projectionModelviewDepthProjection");
		}
	catch(...)
		{
		/* Clean up and re-throw the exception: */
		shader.clearLinkList();
		throw;
		}
	}

void SurfaceRenderer::renderPixelCornerElevations(const SurfaceRenderer::Rect& viewport,const PTransform& projectionModelview,GLContextData& contextData,TextureTracker& textureTracker,SurfaceRenderer::DataItem* dataItem) const
	{
	/* Save the currently-bound frame buffer and clear color: */
	GLint currentFrameBuffer;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT,&currentFrameBuffer);
	GLfloat currentClearColor[4];
	glGetFloatv(GL_COLOR_CLEAR_VALUE,currentClearColor);
	
	/* Check if the contour line rendering frame buffer needs to be created: */
	if(dataItem->contourLineFramebufferObject==0)
		{
		/* Initialize the frame buffer: */
		dataItem->contourLineFramebufferSize=Size(0,0);
		glGenFramebuffersEXT(1,&dataItem->contourLineFramebufferObject);
		glGenRenderbuffersEXT(1,&dataItem->contourLineDepthBufferObject);
		glGenTextures(1,&dataItem->contourLineColorTextureObject);
		}
	
	/* Bind the contour line rendering frame buffer object: */
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,dataItem->contourLineFramebufferObject);
	
	/* Check if the contour line frame buffer needs to be resized: */
	if(dataItem->contourLineFramebufferSize[0]!=viewport.size[0]+1U||dataItem->contourLineFramebufferSize[1]!=viewport.size[1]+1U)
		{
		/* Remember if the render buffers must still be attached to the frame buffer: */
		bool mustAttachBuffers=dataItem->contourLineFramebufferSize==Size(0,0);
		
		/* Update the frame buffer size: */
		for(int i=0;i<2;++i)
			dataItem->contourLineFramebufferSize[i]=viewport.size[i]+1U;
		
		/* Resize the topographic contour line rendering depth buffer: */
		glBindRenderbufferEXT(GL_RENDERBUFFER_EXT,dataItem->contourLineDepthBufferObject);
		glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT,GL_DEPTH_COMPONENT,dataItem->contourLineFramebufferSize);
		glBindRenderbufferEXT(GL_RENDERBUFFER_EXT,0);
		
		/* Resize the topographic contour line rendering color texture: */
		glBindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->contourLineColorTextureObject);
		glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
		glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
		glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_WRAP_S,GL_CLAMP);
		glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_WRAP_T,GL_CLAMP);
		glTexImage2D(GL_TEXTURE_RECTANGLE_ARB,0,GL_R32F,dataItem->contourLineFramebufferSize,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,0);
		glBindTexture(GL_TEXTURE_RECTANGLE_ARB,0);
		
		if(mustAttachBuffers)
			{
			glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT,GL_DEPTH_ATTACHMENT_EXT,GL_RENDERBUFFER_EXT,dataItem->contourLineDepthBufferObject);
			glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT,GL_COLOR_ATTACHMENT0_EXT,GL_TEXTURE_RECTANGLE_ARB,dataItem->contourLineColorTextureObject,0);
			glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT);
			glReadBuffer(GL_NONE);
			}
		}
	
	/* Extend the viewport to render the corners of all pixels: */
	glViewport(dataItem->contourLineFramebufferSize);
	glClearColor(0.0f,0.0f,0.0f,1.0f);
	glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
	
	/* Shift the projection matrix by half a pixel to render the corners of the final pixels: */
	PTransform shiftedProjectionModelview=projectionModelview;
	PTransform::Matrix& spmm=shiftedProjectionModelview.getMatrix();
	Scalar xs=Scalar(viewport.size[0])/Scalar(viewport.size[0]+1);
	Scalar ys=Scalar(viewport.size[1])/Scalar(viewport.size[1]+1);
	for(int j=0;j<4;++j)
		{
		spmm(0,j)*=xs;
		spmm(1,j)*=ys;
		}
	
	/* Render the surface elevation into the half-pixel offset frame buffer: */
	depthImageRenderer->renderElevation(shiftedProjectionModelview,contextData,textureTracker);
	
	/* Restore the original viewport: */
	glViewport(viewport);
	
	/* Restore the original clear color and frame buffer binding: */
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,currentFrameBuffer);
	glClearColor(currentClearColor[0],currentClearColor[1],currentClearColor[2],currentClearColor[3]);
	}

SurfaceRenderer::SurfaceRenderer(const DepthImageRenderer* sDepthImageRenderer)
	:depthImageRenderer(sDepthImageRenderer),
	 depthImageSize(depthImageRenderer->getDepthImageSize()),
	 drawContourLines(true),contourLineFactor(1.0f),
	 elevationColorMap(0),
	 drawDippingBed(false),dippingBedFolded(false),
	 dippingBedPlane(Plane::Vector(0,0,1),0.0f),dippingBedThickness(1),
	 illuminate(false),
	 waterTable(0),crustField(0),reactionField(0),physarumField(0),shadertoyAdapter(0),waterOpacity(2.0f),
	 surfaceSettingsVersion(1),
	 animationTime(0.0),
	 numShockwaves(0),shockwaveRingWidth(3.0f),
	 abyssEnabled(false),numCreatures(0),numFish(0),
	 abyssSpriteAtlas(0),abyssUseSprites(true),abyssSpriteWarned(false),numSprites(0),numGulls(0),abyssTurtleSlot(-1)
	{
	for(int i=0;i<8;++i)
		for(int j=0;j<4;++j)
			{
			shockwaves[i][j]=0.0f;
			shockwaveColors[i][j]=0.0f;
			}
	for(int i=0;i<4;++i)
		shockwaveBasePlane[i]=0.0f;
	for(int i=0;i<8;++i)
		for(int j=0;j<4;++j)
			{
			creaturePositions[i][j]=0.0f;
			creatureParams[i][j]=0.0f;
			creatureExtras[i][j]=0.0f;
			}
	for(int i=0;i<24;++i)
		for(int j=0;j<4;++j)
			{
			fishPositions[i][j]=0.0f;
			fishParams[i][j]=0.0f;
			fishRects[i][j]=0.0f;
			}
	for(int i=0;i<7;++i)
		{
		for(int j=0;j<4;++j)
			{
			abyssSprRectA[i][j]=0.0f;
			abyssSprRectB[i][j]=0.0f;
			}
		abyssSprBlend[i]=0.0f;
		abyssSprDissolve[i]=1.0f;
		}
	for(int i=0;i<3;++i)
		for(int j=0;j<4;++j)
			{
			gullPositions[i][j]=0.0f;
			gullRects[i][j]=0.0f;
			}

	/* Initialize default water color to blue: */
	waterColor[0]=0.0f;
	waterColor[1]=0.0f;
	waterColor[2]=1.0f;

	/* Initialize default water reflection color to white: */
	waterReflectionColor[0]=1.0f;
	waterReflectionColor[1]=1.0f;
	waterReflectionColor[2]=1.0f;

	/* Initialize default physarum overlay colors to the original shader palette: */
	physarumYoungColor[0]=0.65f;
	physarumYoungColor[1]=1.00f;
	physarumYoungColor[2]=0.16f;
	physarumMatureColor[0]=0.32f;
	physarumMatureColor[1]=0.03f;
	physarumMatureColor[2]=0.55f;
	/* Initialize default reaction-diffusion overlay colors: */
	reactionBodyColor[0]=0.5f;
	reactionBodyColor[1]=0.45f;
	reactionBodyColor[2]=0.6f;
	reactionRimColor[0]=0.9f;
	reactionRimColor[1]=0.8f;
	reactionRimColor[2]=0.4f;
	reactionAccentColor[0]=0.3f;
	reactionAccentColor[1]=0.8f;
	reactionAccentColor[2]=0.7f;

	/* Check if the depth projection matrix retains right-handedness: */
	const PTransform& depthProjection=depthImageRenderer->getDepthProjection();
	Point p1=depthProjection.transform(Point(0,0,0));
	Point p2=depthProjection.transform(Point(1,0,0));
	Point p3=depthProjection.transform(Point(0,1,0));
	Point p4=depthProjection.transform(Point(0,0,1));
	bool depthProjectionInverts=((p2-p1)^(p3-p1))*(p4-p1)<Scalar(0);
	
	/* Calculate the transposed tangent plane depth projection: */
	tangentDepthProjection=Geometry::invert(depthProjection);
	if(depthProjectionInverts)
		tangentDepthProjection*=PTransform::scale(PTransform::Scale(-1,-1,-1));
	
	/* Monitor the external shader source files: */
	fileMonitor.addPath((std::string(CONFIG_SHADERDIR)+std::string("/SurfaceAddContourLines.fs")).c_str(),IO::FileMonitor::Modified,Misc::createFunctionCall(this,&SurfaceRenderer::shaderSourceFileChanged));
	fileMonitor.addPath((std::string(CONFIG_SHADERDIR)+std::string("/SurfaceIlluminate.fs")).c_str(),IO::FileMonitor::Modified,Misc::createFunctionCall(this,&SurfaceRenderer::shaderSourceFileChanged));
	fileMonitor.addPath((std::string(CONFIG_SHADERDIR)+std::string("/SurfaceAddWaterColor.fs")).c_str(),IO::FileMonitor::Modified,Misc::createFunctionCall(this,&SurfaceRenderer::shaderSourceFileChanged));
	fileMonitor.addPath((std::string(CONFIG_SHADERDIR)+std::string("/SurfaceAddShadertoy.fs")).c_str(),IO::FileMonitor::Modified,Misc::createFunctionCall(this,&SurfaceRenderer::shaderSourceFileChanged));
	fileMonitor.addPath((std::string(CONFIG_SHADERDIR)+std::string("/SurfaceAddCrust.fs")).c_str(),IO::FileMonitor::Modified,Misc::createFunctionCall(this,&SurfaceRenderer::shaderSourceFileChanged));
	fileMonitor.addPath((std::string(CONFIG_SHADERDIR)+std::string("/SurfaceAddAbyss.fs")).c_str(),IO::FileMonitor::Modified,Misc::createFunctionCall(this,&SurfaceRenderer::shaderSourceFileChanged));
	fileMonitor.addPath((std::string(CONFIG_SHADERDIR)+std::string("/SurfaceAddReaction.fs")).c_str(),IO::FileMonitor::Modified,Misc::createFunctionCall(this,&SurfaceRenderer::shaderSourceFileChanged));
	fileMonitor.startPolling();
	}

void SurfaceRenderer::initContext(GLContextData& contextData) const
	{
	/* Initialize required OpenGL extensions: */
	GLARBFragmentShader::initExtension();
	GLARBTextureRectangle::initExtension();
	GLARBTextureRg::initExtension();
	GLARBVertexShader::initExtension();
	GLEXTFramebufferObject::initExtension();
	Shader::initExtensions();
	TextureTracker::initExtensions();
	
	/* Create a data item and add it to the context: */
	DataItem* dataItem=new DataItem;
	contextData.addDataItem(this,dataItem);
	
	/* Create the height map render shader: */
	updateSinglePassSurfaceShader(*contextData.getLightTracker(),*contextData.getClipPlaneTracker(),dataItem);
	dataItem->surfaceSettingsVersion=surfaceSettingsVersion;
	dataItem->lightTrackerVersion=contextData.getLightTracker()->getVersion();
	dataItem->clipPlaneTrackerVersion=contextData.getClipPlaneTracker()->getVersion();
	dataItem->clipping=contextData.getClipPlaneTracker()->getNumEnabledClipPlanes()>0;

	/* Load the abyss sprite atlas into a GL texture in this context (the atlas owns the texture object): */
	if(abyssSpriteAtlas!=0)
		{
		abyssSpriteAtlas->initGLTexture();
		dataItem->abyssAtlasTexture=abyssSpriteAtlas->getTextureId();
		}
	}

void SurfaceRenderer::setDrawContourLines(bool newDrawContourLines)
	{
	drawContourLines=newDrawContourLines;
	++surfaceSettingsVersion;
	}

void SurfaceRenderer::setContourLineDistance(GLfloat newContourLineDistance)
	{
	/* Set the new contour line factor: */
	contourLineFactor=1.0f/newContourLineDistance;
	}

void SurfaceRenderer::setElevationColorMap(ElevationColorMap* newElevationColorMap)
	{
	/* Check if setting this elevation color map invalidates the shader: */
	if((newElevationColorMap!=0&&elevationColorMap==0)||(newElevationColorMap==0&&elevationColorMap!=0))
		++surfaceSettingsVersion;
	
	/* Set the elevation color map: */
	elevationColorMap=newElevationColorMap;
	}

void SurfaceRenderer::setDrawDippingBed(bool newDrawDippingBed)
	{
	drawDippingBed=newDrawDippingBed;
	++surfaceSettingsVersion;
	}

void SurfaceRenderer::setDippingBedPlane(const SurfaceRenderer::Plane& newDippingBedPlane)
	{
	/* Set the dipping bed mode to planar: */
	if(dippingBedFolded)
		{
		dippingBedFolded=false;
		++surfaceSettingsVersion;
		}
	
	/* Set the dipping bed's plane equation: */
	dippingBedPlane=newDippingBedPlane;
	}

void SurfaceRenderer::setDippingBedCoeffs(const GLfloat newDippingBedCoeffs[5])
	{
	/* Set the dipping bed mode to folded: */
	if(!dippingBedFolded)
		{
		dippingBedFolded=true;
		++surfaceSettingsVersion;
		}
	
	/* Set the dipping bed's coefficients: */
	for(int i=0;i<5;++i)
		dippingBedCoeffs[i]=newDippingBedCoeffs[i];
	}

void SurfaceRenderer::setDippingBedThickness(GLfloat newDippingBedThickness)
	{
	dippingBedThickness=newDippingBedThickness;
	}

void SurfaceRenderer::setIlluminate(bool newIlluminate)
	{
	illuminate=newIlluminate;
	++surfaceSettingsVersion;
	}

void SurfaceRenderer::setWaterTable(WaterTable2* newWaterTable)
	{
	waterTable=newWaterTable;
	++surfaceSettingsVersion;
	}

void SurfaceRenderer::setCrustField(CrustField* newCrustField)
	{
	crustField=newCrustField;
	++surfaceSettingsVersion;
	}

void SurfaceRenderer::setReactionField(ReactionField* newReactionField)
	{
	reactionField=newReactionField;
	++surfaceSettingsVersion;
	}

void SurfaceRenderer::setReactionColors(const GLfloat body[3],const GLfloat rim[3],const GLfloat accent[3])
	{
	/* Set the reaction-diffusion overlay colors: */
	for(int i=0;i<3;++i)
		{
		reactionBodyColor[i]=body[i];
		reactionRimColor[i]=rim[i];
		reactionAccentColor[i]=accent[i];
		}
	}

void SurfaceRenderer::invertReactionColors(void)
	{
	/* Invert the reaction-diffusion overlay colors: */
	for(int i=0;i<3;++i)
		{
		reactionBodyColor[i]=1.0f-reactionBodyColor[i];
		reactionRimColor[i]=1.0f-reactionRimColor[i];
		reactionAccentColor[i]=1.0f-reactionAccentColor[i];
		}
	}

void SurfaceRenderer::setPhysarumField(PhysarumField* newPhysarumField)
	{
	physarumField=newPhysarumField;
	++surfaceSettingsVersion;
	}

void SurfaceRenderer::setShadertoyAdapter(ShadertoyAdapter* newShadertoyAdapter)
	{
	if(shadertoyAdapter!=newShadertoyAdapter)
		{
		shadertoyAdapter=newShadertoyAdapter;
		++surfaceSettingsVersion;
		}
	}

void SurfaceRenderer::setPhysarumColors(const GLfloat young[3],const GLfloat mature[3])
	{
	for(int i=0;i<3;++i)
		{
		physarumYoungColor[i]=young[i];
		physarumMatureColor[i]=mature[i];
		}
	}

void SurfaceRenderer::setAbyssEnabled(bool newAbyssEnabled)
	{
	if(abyssEnabled!=newAbyssEnabled)
		{
		abyssEnabled=newAbyssEnabled;
		++surfaceSettingsVersion;
		}
	}

void SurfaceRenderer::setCreatures(int count,const GLfloat (*positions)[4],const GLfloat (*params)[4],const GLfloat (*extras)[4])
	{
	numCreatures=count;
	if(numCreatures>8)
		numCreatures=8;
	if(numCreatures<0)
		numCreatures=0;
	for(int i=0;i<numCreatures;++i)
		for(int j=0;j<4;++j)
			{
			creaturePositions[i][j]=positions[i][j];
			creatureParams[i][j]=params[i][j];
			creatureExtras[i][j]=extras[i][j];
			}
	}

void SurfaceRenderer::setFish(int count,const GLfloat (*positions)[4],const GLfloat (*params)[4],const GLfloat (*rects)[4])
	{
	numFish=count;
	if(numFish>24)
		numFish=24;
	if(numFish<0)
		numFish=0;
	for(int i=0;i<numFish;++i)
		for(int j=0;j<4;++j)
			{
			fishPositions[i][j]=positions[i][j];
			fishParams[i][j]=params[i][j];
			fishRects[i][j]=rects[i][j];
			}
	}

void SurfaceRenderer::setTurtleSlot(int slot)
	{
	abyssTurtleSlot=slot;
	}

void SurfaceRenderer::setGulls(int count,const GLfloat (*positions)[4],const GLfloat (*rects)[4])
	{
	numGulls=count;
	if(numGulls>3)
		numGulls=3;
	if(numGulls<0)
		numGulls=0;
	for(int i=0;i<numGulls;++i)
		for(int j=0;j<4;++j)
			{
			gullPositions[i][j]=positions[i][j];
			gullRects[i][j]=rects[i][j];
			}
	}

void SurfaceRenderer::setAbyssSpriteAtlas(AbyssSpriteAtlas* newAbyssSpriteAtlas)
	{
	abyssSpriteAtlas=newAbyssSpriteAtlas;
	}

void SurfaceRenderer::setCreatureSprites(int count,bool useSprites,const GLfloat (*rectA)[4],const GLfloat (*rectB)[4],const GLfloat* blend,const GLfloat* dissolve)
	{
	abyssUseSprites=useSprites;
	numSprites=count;
	if(numSprites>7)
		numSprites=7;
	if(numSprites<0)
		numSprites=0;
	for(int i=0;i<numSprites;++i)
		{
		for(int j=0;j<4;++j)
			{
			abyssSprRectA[i][j]=rectA[i][j];
			abyssSprRectB[i][j]=rectB[i][j];
			}
		abyssSprBlend[i]=blend[i];
		abyssSprDissolve[i]=dissolve[i];
		}
	}

void SurfaceRenderer::setWaterOpacity(GLfloat newWaterOpacity)
	{
	/* Set the new opacity factor: */
	waterOpacity=newWaterOpacity;
	}

void SurfaceRenderer::setWaterColor(const GLfloat newWaterColor[3])
	{
	/* Set the new water color: */
	for(int i=0;i<3;++i)
		waterColor[i]=newWaterColor[i];
	}

void SurfaceRenderer::setWaterReflectionColor(const GLfloat newWaterReflectionColor[3])
	{
	/* Set the new water reflection color: */
	for(int i=0;i<3;++i)
		waterReflectionColor[i]=newWaterReflectionColor[i];
	}

void SurfaceRenderer::setAnimationTime(double newAnimationTime)
	{
	/* Set the new animation time: */
	animationTime=newAnimationTime;

	/* Update color cycling if enabled: */
	if(elevationColorMap!=0&&elevationColorMap->isColorCycling())
		elevationColorMap->updateColorCycle(float(animationTime));

	/* Poll the file monitor: */
	fileMonitor.processEvents();
	}

void SurfaceRenderer::setShockwaves(int count,const GLfloat (*waves)[4],const GLfloat (*colors)[4],GLfloat ringWidth)
	{
	if(count<0)
		count=0;
	if(count>8)
		count=8;
	numShockwaves=count;
	shockwaveRingWidth=ringWidth>1.0e-3f?ringWidth:1.0e-3f;
	for(int i=0;i<count;++i)
		for(int j=0;j<4;++j)
			{
			shockwaves[i][j]=waves[i][j];
			shockwaveColors[i][j]=colors[i][j];
			}
	}

void SurfaceRenderer::setShockwaveBasePlane(const GLfloat plane[4])
	{
	for(int i=0;i<4;++i)
		shockwaveBasePlane[i]=plane[i];
	}

void SurfaceRenderer::renderSinglePass(const SurfaceRenderer::Rect& viewport,const PTransform& projection,const OGTransform& modelview,GLContextData& contextData,TextureTracker& textureTracker) const
	{
	/* Get the data item: */
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);
	
	/* Calculate the required matrices: */
	PTransform projectionModelview=projection;
	projectionModelview*=modelview;
	
	/* Check if contour line rendering is enabled: */
	if(drawContourLines)
		{
		/* Run the first rendering pass to create a half-pixel offset texture of surface elevations: */
		renderPixelCornerElevations(viewport,projectionModelview,contextData,textureTracker,dataItem);
		}
	else if(dataItem->contourLineFramebufferObject!=0)
		{
		/* Delete the contour line rendering frame buffer: */
		glDeleteFramebuffersEXT(1,&dataItem->contourLineFramebufferObject);
		dataItem->contourLineFramebufferObject=0;
		glDeleteRenderbuffersEXT(1,&dataItem->contourLineDepthBufferObject);
		dataItem->contourLineDepthBufferObject=0;
		glDeleteTextures(1,&dataItem->contourLineColorTextureObject);
		dataItem->contourLineColorTextureObject=0;
		}
	
	/* Check if the single-pass surface shader is outdated: */
	if(dataItem->surfaceSettingsVersion!=surfaceSettingsVersion||(illuminate&&dataItem->lightTrackerVersion!=contextData.getLightTracker()->getVersion())||dataItem->clipPlaneTrackerVersion!=contextData.getClipPlaneTracker()->getVersion())
		{
		/* Rebuild the shader: */
		try
			{
			updateSinglePassSurfaceShader(*contextData.getLightTracker(),*contextData.getClipPlaneTracker(),dataItem);
			dataItem->clipping=contextData.getClipPlaneTracker()->getNumEnabledClipPlanes()>0;

			/* Mark the shader as up-to-date only after a successful rebuild, so a failed rebuild is retried next frame instead of being latched with a stale uniform layout: */
			dataItem->surfaceSettingsVersion=surfaceSettingsVersion;
			dataItem->lightTrackerVersion=contextData.getLightTracker()->getVersion();
			dataItem->clipPlaneTrackerVersion=contextData.getClipPlaneTracker()->getVersion();
			}
		catch(const std::runtime_error& err)
			{
			Misc::formattedUserError("SurfaceRenderer::renderSinglePass: Caught exception %s while rebuilding surface shader",err.what());
			}
		}
	
	/* Install the single-pass surface shader: */
	dataItem->heightMapShader.use();
	textureTracker.reset();
	
	/* Bind the current depth image texture: */
	dataItem->heightMapShader.uploadUniform(depthImageRenderer->bindDepthTexture(contextData,textureTracker));
	
	/* Upload the depth projection matrix: */
	depthImageRenderer->uploadDepthProjection(dataItem->heightMapShader);
	
	if(elevationColorMap!=0)
		{
		/* Upload the texture mapping plane equation: */
		elevationColorMap->uploadTexturePlane(dataItem->heightMapShader);
		
		/* Bind the height color map texture: */
		dataItem->heightMapShader.uploadUniform(elevationColorMap->bindTexture(contextData,textureTracker));
		}
	
	if(drawContourLines)
		{
		/* Bind the pixel corner elevation texture: */
		dataItem->heightMapShader.uploadUniform(textureTracker.bindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->contourLineColorTextureObject));
		
		/* Upload the contour line distance factor: */
		dataItem->heightMapShader.uploadUniform(contourLineFactor);
		}
	
	if(drawDippingBed)
		{
		if(dippingBedFolded)
			{
			/* Upload the dipping bed coefficients: */
			dataItem->heightMapShader.uploadUniform1v(5,dippingBedCoeffs);
			}
		else
			{
			/* Upload the dipping bed plane equation: */
			GLfloat planeEq[4];
			for(int i=0;i<3;++i)
				planeEq[i]=dippingBedPlane.getNormal()[i];
			planeEq[3]=-dippingBedPlane.getOffset();
			dataItem->heightMapShader.uploadUniform4v(1,planeEq);
			}
		
		/* Upload the dipping bed thickness: */
		dataItem->heightMapShader.uploadUniform(dippingBedThickness);
		}
	
	if(illuminate||dataItem->clipping)
		{
		/* Upload the modelview matrix: */
		dataItem->heightMapShader.uploadUniform(modelview);
		}
	
	if(illuminate)
		{
		/* Calculate and upload the transposed tangent-plane modelview depth projection matrix: */
		PTransform tangentModelviewDepthProjection=tangentDepthProjection;
		tangentModelviewDepthProjection*=Geometry::invert(modelview);
		const Scalar* tmdpPtr=tangentModelviewDepthProjection.getMatrix().getEntries();
		GLfloat matrix[16];
		GLfloat* mPtr=matrix;
		for(int i=0;i<16;++i,++tmdpPtr,++mPtr)
				*mPtr=GLfloat(*tmdpPtr);
		dataItem->heightMapShader.uploadUniformMatrix4(1,GL_FALSE,matrix);
		}
	
	if(waterTable!=0)
		{
		/* Upload the water table texture coordinate matrix: */
		waterTable->uploadWaterTextureTransform(dataItem->heightMapShader);
		
		/* Bind the bathymetry texture: */
		dataItem->heightMapShader.uploadUniform(waterTable->bindBathymetryTexture(contextData,textureTracker,true));
		
		/* Bind the snow height texture: */
		dataItem->heightMapShader.uploadUniform(waterTable->bindSnowTexture(contextData,textureTracker,true));
		
		/* Bind the conserved quantities texture: */
		dataItem->heightMapShader.uploadUniform(waterTable->bindQuantityTexture(contextData,textureTracker,true));
		
		/* Upload the water grid cell size for normal vector calculation: */
		dataItem->heightMapShader.uploadUniform2v(1,waterTable->getCellSize());
		
		/* Upload the water opacity factor: */
		dataItem->heightMapShader.uploadUniform(waterOpacity);
		
		/* Upload the water animation time: */
		dataItem->heightMapShader.uploadUniform(GLfloat(animationTime));

		/* Upload the water color: */
		dataItem->heightMapShader.uploadUniform3v(1,waterColor);

		/* Upload the water reflection color: */
		dataItem->heightMapShader.uploadUniform3v(1,waterReflectionColor);

		/* Upload the Shadertoy overlay uniforms (matches registration after water uniforms and before gameplay overlays): */
		if(shadertoyAdapter!=0)
			{
			dataItem->heightMapShader.uploadUniform(shadertoyAdapter->bindOutputTexture(contextData,textureTracker,true));

			GLfloat shadertoyWaterGridSize[2]=
				{
				GLfloat(waterTable->getSize()[0]),
				GLfloat(waterTable->getSize()[1])
				};
			dataItem->heightMapShader.uploadUniform2v(1,shadertoyWaterGridSize);

			const ShadertoyAdapter::Config& shadertoyConfig=shadertoyAdapter->getConfig();
			dataItem->heightMapShader.uploadUniform(shadertoyAdapter->isEnabled()?shadertoyConfig.opacity:0.0f);
			dataItem->heightMapShader.uploadUniform(GLint(shadertoyConfig.blendMode));

			typedef ShadertoyAdapter::Config ShadertoyConfig;
			enum
				{
				terrainMaskLowAvailable=sizeof(hasTerrainMaskLow<ShadertoyConfig>(0))==sizeof(char),
				terrainMaskHighAvailable=sizeof(hasTerrainMaskHigh<ShadertoyConfig>(0))==sizeof(char)
				};
			GLfloat shadertoyMaskParams[4]=
				{
				ShadertoyTerrainMask<terrainMaskLowAvailable,terrainMaskHighAvailable>::low(shadertoyConfig),
				ShadertoyTerrainMask<terrainMaskLowAvailable,terrainMaskHighAvailable>::high(shadertoyConfig),
				0.0f,
				0.0f
				};
			dataItem->heightMapShader.uploadUniform4v(1,shadertoyMaskParams);
			}

		/* Bind the crust bloom state texture (matches the crustSampler registration inside the water block): */
		if(crustField!=0)
			dataItem->heightMapShader.uploadUniform(crustField->bindStateTexture(contextData,textureTracker,true));

		/* Upload the abyss creature uniforms (matches the registration order after crustSampler): */
		if(abyssEnabled)
			{
			dataItem->heightMapShader.uploadUniform(GLint(numCreatures));
			dataItem->heightMapShader.uploadUniform4v(8,&creaturePositions[0][0]);
			dataItem->heightMapShader.uploadUniform4v(8,&creatureParams[0][0]);
			dataItem->heightMapShader.uploadUniform4v(8,&creatureExtras[0][0]);
			dataItem->heightMapShader.uploadUniform(GLint(numFish));
			dataItem->heightMapShader.uploadUniform4v(24,&fishPositions[0][0]);
			dataItem->heightMapShader.uploadUniform4v(24,&fishParams[0][0]);

			/* Upload the sprite (bitmap flipbook) path uniforms (matches the registration order after the fish uniforms).
			   The sprite path is only active if the atlas loaded successfully; otherwise force the legacy SDF path. */
			bool atlasReady=abyssSpriteAtlas!=0&&abyssSpriteAtlas->isValid()&&dataItem->abyssAtlasTexture!=0;
			GLint useSprites=(abyssUseSprites&&atlasReady)?1:0;
			if(abyssUseSprites&&!atlasReady&&!abyssSpriteWarned)
				{
				Misc::formattedLogWarning("SurfaceRenderer: abyss sprite atlas unavailable; falling back to SDF creature silhouettes");
				abyssSpriteWarned=true;
				}
			/* Bind the atlas on the next free texture unit and upload its sampler (bound even when the SDF path is active so the sampler always references a valid unit; the shader only samples it when abyssUseSprites==1): */
			dataItem->heightMapShader.uploadUniform(textureTracker.bindTexture(GL_TEXTURE_2D,dataItem->abyssAtlasTexture));
			dataItem->heightMapShader.uploadUniform(useSprites);
			dataItem->heightMapShader.uploadUniform4v(7,&abyssSprRectA[0][0]);
			dataItem->heightMapShader.uploadUniform4v(7,&abyssSprRectB[0][0]);
			dataItem->heightMapShader.uploadUniform1v(7,&abyssSprBlend[0]);
			dataItem->heightMapShader.uploadUniform1v(7,&abyssSprDissolve[0]);

			/* Upload the ambient-fish sprite rects and the gull-shadow uniforms
			   (matches the registration order after the creature sprite uniforms): */
			dataItem->heightMapShader.uploadUniform4v(24,&fishRects[0][0]);
			dataItem->heightMapShader.uploadUniform4v(3,&gullPositions[0][0]);
			dataItem->heightMapShader.uploadUniform4v(3,&gullRects[0][0]);
			dataItem->heightMapShader.uploadUniform(abyssTurtleSlot);
			}

		/* Bind the reaction-diffusion state texture (matches the reactionSampler registration inside the water block, after the abyss creature uniforms): */
		if(reactionField!=0)
			{
			dataItem->heightMapShader.uploadUniform(reactionField->bindStateTexture(contextData,textureTracker,true));
			dataItem->heightMapShader.uploadUniform3v(1,reactionBodyColor);
			dataItem->heightMapShader.uploadUniform3v(1,reactionRimColor);
			dataItem->heightMapShader.uploadUniform3v(1,reactionAccentColor);
			}

		/* Bind the Physarum living-network state texture (matches the physarumSampler registration inside the water block, after the reaction-diffusion overlay): */
		if(physarumField!=0)
			{
			dataItem->heightMapShader.uploadUniform(physarumField->bindStateTexture(contextData,textureTracker,true));
			dataItem->heightMapShader.uploadUniform3v(1,physarumYoungColor);
			dataItem->heightMapShader.uploadUniform3v(1,physarumMatureColor);
			}
		}

	/* Upload the fistbump energy-wave shockwaves: */
	dataItem->heightMapShader.uploadUniform(GLint(numShockwaves));
	dataItem->heightMapShader.uploadUniform4v(8,&shockwaves[0][0]);
	dataItem->heightMapShader.uploadUniform4v(8,&shockwaveColors[0][0]);
	dataItem->heightMapShader.uploadUniform(GLfloat(shockwaveRingWidth));
	dataItem->heightMapShader.uploadUniform4v(1,&shockwaveBasePlane[0]);

	/* Upload the combined projection, modelview, and depth unprojection matrix: */
	PTransform projectionModelviewDepthProjection=projectionModelview;
	projectionModelviewDepthProjection*=depthImageRenderer->getDepthProjection();
	dataItem->heightMapShader.uploadUniform(projectionModelviewDepthProjection);
	
	/* Draw the surface template: */
	depthImageRenderer->renderSurfaceTemplate(contextData);
	}
