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
***********************************************************************/

#include "AbyssSpriteAtlas.h"

#include <cmath>
#include <stdexcept>
#include <Images/BaseImage.h>
#include <Images/ReadImageFile.h>

#include "AbyssGame.h"

/***********************************
Methods of class AbyssSpriteAtlas:
***********************************/

AbyssSpriteAtlas::AbyssSpriteAtlas(const std::string& sAtlasPath)
	:atlasPath(sAtlasPath),
	 textureId(0),
	 valid(false)
	{
	}

AbyssSpriteAtlas::~AbyssSpriteAtlas(void)
	{
	if(textureId!=0)
		glDeleteTextures(1,&textureId);
	}

AbyssSprites::ClipId AbyssSpriteAtlas::clipForState(int creatureState)
	{
	switch(creatureState)
		{
		case AbyssGame::KRAKEN_LURK:
		case AbyssGame::KRAKEN_REVEALED:
			return AbyssSprites::KRAKEN_IDLE;
		
		case AbyssGame::KRAKEN_FIGHT:
			return AbyssSprites::KRAKEN_ATTACK;
		
		case AbyssGame::KRAKEN_RESPAWN:
			return AbyssSprites::KRAKEN_DEATH;
		
		case AbyssGame::WHALE_ENGAGE:
		case AbyssGame::WHALE_FIGHT:
			return AbyssSprites::WHALE_ATTACK;
		
		case AbyssGame::WHALE_WANDER:
		case AbyssGame::WHALE_DESCEND:
		case AbyssGame::WHALE_DIG_HINT:
		case AbyssGame::WHALE_RESPAWN:
		default:
			return AbyssSprites::WHALE_SWIM;
		}
	}

void AbyssSpriteAtlas::frameRects(AbyssSprites::ClipId clip,float phaseFrames,AbyssSprites::Frame& rectA,AbyssSprites::Frame& rectB,float& blend)
	{
	const AbyssSprites::Clip& c=AbyssSprites::clips[clip];
	float f=std::fmod(phaseFrames+1.0e-5f,float(c.frameCount));
	if(f<0.0f)
		f+=float(c.frameCount);
	
	int frame=int(std::floor(f));
	int nextFrame=(frame+1)%c.frameCount;
	rectA=AbyssSprites::frames[c.firstFrame+frame];
	rectB=AbyssSprites::frames[c.firstFrame+nextFrame];
	blend=f-float(frame);
	}

float AbyssSpriteAtlas::advancePhase(float phase,AbyssSprites::ClipId clip,float dtSeconds)
	{
	return phase+dtSeconds*AbyssSprites::clips[clip].fps;
	}

void AbyssSpriteAtlas::initGLTexture(void) const
	{
	try
		{
		Images::BaseImage image=Images::readGenericImageFile(atlasPath.c_str());
		
		if(textureId==0)
			glGenTextures(1,&textureId);
		glBindTexture(GL_TEXTURE_2D,textureId);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
		image.glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,false);
		glBindTexture(GL_TEXTURE_2D,0);
		
		valid=true;
		}
	catch(const std::runtime_error&)
		{
		if(textureId!=0)
			{
			glDeleteTextures(1,&textureId);
			textureId=0;
			}
		valid=false;
		}
	}

GLuint AbyssSpriteAtlas::getTextureId(void) const
	{
	return textureId;
	}

bool AbyssSpriteAtlas::isValid(void) const
	{
	return valid;
	}
