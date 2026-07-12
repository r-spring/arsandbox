/***********************************************************************
AbyssSpriteAtlas - Sprite atlas texture and animation helpers for the
Into the Deep abyss creatures.
Copyright (c) 2026.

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

#ifndef ABYSSSPRITEATLAS_INCLUDED
#define ABYSSSPRITEATLAS_INCLUDED

#include <string>
#include <GL/gl.h>

#include "AbyssSpriteDefs.h"

class AbyssSpriteAtlas
	{
	/* Constructors and destructors: */
	public:
	/* Create an atlas loader for the given PNG image path. */
	explicit AbyssSpriteAtlas(const std::string& sAtlasPath);
	~AbyssSpriteAtlas(void);

	/* Methods: */

	/* Map an AbyssGame creature state enum value to a sprite clip. */
	static AbyssSprites::ClipId clipForState(int creatureState);

	/* Return two atlas frame rectangles and the interpolation factor for a clip phase. */
	static void frameRects(AbyssSprites::ClipId clip,float phaseFrames,AbyssSprites::Frame& rectA,AbyssSprites::Frame& rectB,float& blend);

	/* Advance a clip phase by the clip's frames-per-second value. */
	static float advancePhase(float phase,AbyssSprites::ClipId clip,float dtSeconds);

	/* Load the atlas PNG into a GL_TEXTURE_2D texture object. */
	void initGLTexture(void) const;

	/* Return the OpenGL texture object name; zero means no texture is available. */
	GLuint getTextureId(void) const;

	/* Return true if the atlas image was loaded and uploaded successfully. */
	bool isValid(void) const;

	/* Elements: */
	private:
	std::string atlasPath;
	mutable GLuint textureId;
	mutable bool valid;
	};

#endif
