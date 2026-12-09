/***********************************************************************
SurfaceRenderer - Class to render a surface defined by a regular grid in
depth image space.
Copyright (c) 2012-2023 Oliver Kreylos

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

#ifndef SURFACERENDERER_INCLUDED
#define SURFACERENDERER_INCLUDED

#include <Misc/Rect.h>
#include <IO/FileMonitor.h>
#include <Geometry/ProjectiveTransformation.h>
#include <Geometry/Plane.h>
#include <GL/gl.h>
#include <GL/Extensions/GLARBShaderObjects.h>
#include <GL/GLObject.h>
#include <Kinect/Types.h>
#include <Kinect/FrameBuffer.h>

#include "Types.h"
#include "Shader.h"

/* Forward declarations: */
class TextureTracker;
class DepthImageRenderer;
class ElevationColorMap;
class GLLightTracker;
class GLClipPlaneTracker;
class WaterTable2;
class CrustField;
class ReactionField;
class PhysarumField;
class ShadertoyAdapter;
class AbyssSpriteAtlas;

class SurfaceRenderer:public GLObject
	{
	/* Embedded classes: */
	public:
	typedef Kinect::Size Size;
	typedef Misc::Rect<2> Rect;
	typedef Geometry::Plane<GLfloat,3> Plane; // Type for plane equations
	
	private:
	struct DataItem:public GLObject::DataItem
		{
		/* Elements: */
		public:
		Size contourLineFramebufferSize; // Current width and height of contour line rendering frame buffer
		GLuint contourLineFramebufferObject; // Frame buffer object used to render topographic contour lines
		GLuint contourLineDepthBufferObject; // Depth render buffer for topographic contour line frame buffer
		GLuint contourLineColorTextureObject; // Color texture object for topographic contour line frame buffer
		unsigned int contourLineVersion; // Version number of depth image used for contour line generation
		Shader heightMapShader; // Shader program to render the surface using a height color map
		unsigned int surfaceSettingsVersion; // Version number of surface settings for which the height map shader was built
		unsigned int lightTrackerVersion; // Version number of light tracker state for which the height map shader was built
		unsigned int clipPlaneTrackerVersion; // Version number of clipping plane tracker state for which the height map shader was built
		bool clipping; // Flag if there are enabled clipping planes
		GLuint abyssAtlasTexture; // Abyss sprite atlas GL_TEXTURE_2D object (owned by the AbyssSpriteAtlas, cached here for binding); 0 if unavailable

		/* Constructors and destructors: */
		DataItem(void);
		virtual ~DataItem(void);
		};
	
	/* Elements: */
	const DepthImageRenderer* depthImageRenderer; // Renderer for low-level surface rendering
	Size depthImageSize; // Size of depth image texture
	PTransform tangentDepthProjection; // Transposed depth projection matrix for tangent planes, i.e., homogeneous normal vectors
	IO::FileMonitor fileMonitor; // Monitor to watch the renderer's external shader source files
	
	bool drawContourLines; // Flag if topographic contour lines are enabled
	GLfloat contourLineFactor; // Inverse elevation distance between adjacent topographic contour lines
	
	ElevationColorMap* elevationColorMap; // Pointer to a color map for topographic elevation map coloring
	
	bool drawDippingBed; // Flag to draw a potentially dipping bedding plane
	bool dippingBedFolded; // Flag whether the dipping bed is folded or planar
	Plane dippingBedPlane; // Plane equation of the planar dipping bed
	GLfloat dippingBedCoeffs[5]; // Coefficients of folded dipping bed
	GLfloat dippingBedThickness; // Thickness of dipping bed in camera-space units
	
	bool illuminate; // Flag whether the surface shall be illuminated
	
	WaterTable2* waterTable; // Pointer to the water table object; if NULL, water is ignored
	CrustField* crustField; // Pointer to the crust bloom ("sparkling crustaceans") overlay; if NULL, crust is ignored
	ReactionField* reactionField; // Pointer to the Gray-Scott reaction-diffusion overlay; if NULL, the overlay is ignored
	PhysarumField* physarumField; // Pointer to the Physarum living-network overlay; if NULL, the overlay is ignored
	ShadertoyAdapter* shadertoyAdapter; // Pointer to the Shadertoy offscreen overlay adapter; if NULL, the overlay is ignored
	GLfloat physarumYoungColor[3]; // RGB accent for physarum growing tips
	GLfloat physarumMatureColor[3]; // RGB accent for physarum settled backbone
	GLfloat waterOpacity; // Scaling factor for water opacity
	GLfloat waterColor[3]; // RGB color for water rendering
	GLfloat waterReflectionColor[3]; // RGB color for water reflections
	GLfloat reactionBodyColor[3]; // RGB color for the reaction-diffusion body fill
	GLfloat reactionRimColor[3]; // RGB color for the reaction-diffusion growth rim
	GLfloat reactionAccentColor[3]; // RGB color for reaction-diffusion highlights

	unsigned int surfaceSettingsVersion; // Version number of surface settings to invalidate surface rendering shader on changes
	double animationTime; // Time value for water animation
	int numShockwaves; // Number of active fistbump energy-wave shockwaves (0..8)
	GLfloat shockwaves[8][4]; // xyz=origin (camera space), w=radius
	GLfloat shockwaveColors[8][4]; // rgb=glow color, a=amplitude
	GLfloat shockwaveRingWidth; // Wavefront half-thickness (camera units)
	GLfloat shockwaveBasePlane[4]; // Base plane (nx,ny,nz,-offset), normalized, camera space (cm)
	bool abyssEnabled; // Whether the abyss creature overlay (whale-vs-kraken) composites into the surface shader
	int numCreatures; // Number of active abyss creatures (0..8)
	GLfloat creaturePositions[8][4]; // xy=position (water-grid texel space), z=heading (radians), w=animPhase
	GLfloat creatureParams[8][4]; // x=species (0=whale,1=kraken), y=scale (water-grid cells/body unit), z=glow, w=fightFlash
	GLfloat creatureExtras[8][4]; // x=fightPhase, y=ingest, z=grapple, w=RD worm pressure
	int numFish; // Number of active abyss prey fish (0..24)
	GLfloat fishPositions[24][4]; // xy=position (water-grid texel space), z=heading, w=animPhase
	GLfloat fishParams[24][4]; // x=scale (water-grid cells/body unit), y=glow, zw=spare
	AbyssSpriteAtlas* abyssSpriteAtlas; // Sprite atlas (bitmap flipbook) for the abyss creatures; NULL disables the sprite path
	bool abyssUseSprites; // Whether the sprite (bitmap flipbook) path is requested instead of the SDF silhouettes
	mutable bool abyssSpriteWarned; // Set once the missing/invalid sprite-atlas warning has been logged
	int numSprites; // Number of active abyss creature sprites (0..7; the shader clamps its sprite index to [0,6])
	GLfloat abyssSprRectA[7][4]; // Current-frame atlas UV rect (u0,v0,u1,v1) per creature (half-texel inset pre-applied)
	GLfloat abyssSprRectB[7][4]; // Next-frame atlas UV rect per creature
	GLfloat abyssSprBlend[7]; // A->B crossfade weight per creature (0..1)
	GLfloat abyssSprDissolve[7]; // Dissolve weight per creature (1=solid, 0=gone)
	GLfloat fishRects[24][4]; // Per-ambient-fish sprite atlas UV rect (u0,v0,u1,v1); single frame (no crossfade)
	int numGulls; // Number of active circling-gull shadows (0..3)
	int abyssTurtleSlot; // Fish slot carrying the beach turtle (-1 = none; darkness-gate exempt)
	GLfloat gullPositions[3][4]; // xy=position (water-grid texel space), z=heading (radians), w=scale (water-grid cells)
	GLfloat gullRects[3][4]; // Per-gull sprite atlas UV rect (u0,v0,u1,v1)

	/* Private methods: */
	void shaderSourceFileChanged(const IO::FileMonitor::Event& event); // Callback called when one of the external shader source files is changed
	void updateSinglePassSurfaceShader(const GLLightTracker& lt,const GLClipPlaneTracker& cpt,DataItem* dataItem) const; // Updates the given single-pass surface rendering shader based on current renderer settings
	void renderPixelCornerElevations(const Rect& viewport,const PTransform& projectionModelview,GLContextData& contextData,TextureTracker& textureTracker,DataItem* dataItem) const; // Creates texture containing pixel-corner elevations based on the current depth image
	
	/* Constructors and destructors: */
	public:
	SurfaceRenderer(const DepthImageRenderer* sDepthImageRenderer); // Creates a renderer for the given depth image renderer
	
	/* Methods from class GLObject: */
	virtual void initContext(GLContextData& contextData) const;
	
	/* New methods: */
	void setDrawContourLines(bool newDrawContourLines); // Enables or disables topographic contour lines
	void setContourLineDistance(GLfloat newContourLineDistance); // Sets the elevation distance between adjacent topographic contour lines
	void setElevationColorMap(ElevationColorMap* newElevationColorMap); // Sets an elevation color map
	void setDrawDippingBed(bool newDrawDippingBed); // Sets the dipping bed flag
	void setDippingBedPlane(const Plane& newDippingBedPlane); // Sets the dipping bed plane equation
	void setDippingBedCoeffs(const GLfloat newDippingBedCoeffs[5]); // Sets folding dipping bed's coefficients
	void setDippingBedThickness(GLfloat newDippingBedThickness); // Sets the thickness of the dipping bed in camera-space units
	void setIlluminate(bool newIlluminate); // Sets the illumination flag
	void setWaterTable(WaterTable2* newWaterTable); // Sets the pointer to the water table; NULL disables water handling
	void setCrustField(CrustField* newCrustField); // Sets the pointer to the crust bloom overlay; NULL disables crust handling
	void setReactionField(ReactionField* newReactionField); // Sets the pointer to the reaction-diffusion overlay; NULL disables it
	void setReactionColors(const GLfloat body[3],const GLfloat rim[3],const GLfloat accent[3]); // Sets reaction-diffusion overlay colors
	void invertReactionColors(void); // Inverts the reaction-diffusion overlay colors (1-c per channel)
	void setPhysarumField(PhysarumField* newPhysarumField); // Sets the pointer to the Physarum living-network overlay; NULL disables it
	void setShadertoyAdapter(ShadertoyAdapter* newShadertoyAdapter); // Sets the pointer to the Shadertoy offscreen overlay adapter; NULL disables it
	void setPhysarumColors(const GLfloat young[3],const GLfloat mature[3]); // Sets physarum overlay accent colors
	void setWaterOpacity(GLfloat newWaterOpacity); // Sets the water opacity factor
	void setWaterColor(const GLfloat newWaterColor[3]); // Sets the water color (RGB values 0.0-1.0)
	void setWaterReflectionColor(const GLfloat newWaterReflectionColor[3]); // Sets the water reflection color (RGB values 0.0-1.0)
	void setAnimationTime(double newAnimationTime); // Sets the time for water animation in seconds
	void setShockwaves(int count,const GLfloat (*waves)[4],const GLfloat (*colors)[4],GLfloat ringWidth); // Sets active fistbump energy-wave shockwaves (camera-space origins)
	void setShockwaveBasePlane(const GLfloat plane[4]); // Sets the base plane for in-plane ring distance
	void setAbyssEnabled(bool newAbyssEnabled); // Enables/disables the abyss creature overlay (triggers shader rebuild)
	void setCreatures(int count,const GLfloat (*positions)[4],const GLfloat (*params)[4],const GLfloat (*extras)[4]); // Sets active abyss creatures (water-grid texel space)
	void setFish(int count,const GLfloat (*positions)[4],const GLfloat (*params)[4],const GLfloat (*rects)[4]); // Sets active abyss prey fish (water-grid texel space) with per-fish sprite atlas rects
	void setGulls(int count,const GLfloat (*positions)[4],const GLfloat (*rects)[4]); // Sets circling-gull shadow state (position + sprite atlas rect)
	void setTurtleSlot(int slot); // Marks the fish slot carrying the beach turtle (-1 = none)
	void setAbyssSpriteAtlas(AbyssSpriteAtlas* newAbyssSpriteAtlas); // Sets the sprite atlas for the abyss creature overlay; NULL disables the sprite path
	void setCreatureSprites(int count,bool useSprites,const GLfloat (*rectA)[4],const GLfloat (*rectB)[4],const GLfloat* blend,const GLfloat* dissolve); // Sets per-creature sprite flipbook state (parallels setCreatures order)
	void renderSinglePass(const Rect& viewport,const PTransform& projection,const OGTransform& modelview,GLContextData& contextData,TextureTracker& textureTracker) const; // Renders the surface in a single pass using the current surface settings
	};

#endif
