/***********************************************************************
NavField - Coarse CPU navigation grid for the whale-vs-kraken game
(Phase 3 of the Into the Deep feature). Holds a navigable-cell mask
derived from terrain elevation vs. a virtual sea level, plus a
multi-source flood/distance field grown outward from kraken positions
across navigable cells. Provides gradient-follow steering for whales
and a "dig here" frontier hint when a whale is blocked by a thin sand
barrier. Pure logic, no Vrui/OpenGL dependency. Part of the SARndbox
Into the Deep feature.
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

#ifndef NAVFIELD_INCLUDED
#define NAVFIELD_INCLUDED

#include <vector>

class NavField
	{
	/* Elements: */
	private:
	int width;              // Nav-grid columns (default 128)
	int height;             // Nav-grid rows   (default 96)
	float seaLevel;         // Virtual sea level in cm (elevation units)
	float whaleDraft;       // Minimum clearance depth in cm; navigable = elev < seaLevel-whaleDraft
	int borderCells;        // Width (in nav cells) of a forced non-navigable rim around all four
	                        // edges, so creatures can never reach the box boundary (0 = no border)
	bool dirty;             // True when mask or sources have changed since last recompute()

	std::vector<bool>  mask;   // true = navigable; size width*height, row-major
	std::vector<float> dist;   // Flood distance in nav-cell units; -1.0 = unreachable; size width*height
	std::vector<float> elev;   // Box-averaged terrain elevation (cm); empty until updateTerrain()

	/* Source positions in nav-grid space (x,y pairs): */
	std::vector<float> srcX;
	std::vector<float> srcY;

	/* Private helpers: */
	int  idx(int x,int y) const {return y*width+x;}
	bool inBounds(int x,int y) const {return x>=0&&x<width&&y>=0&&y<height;}
	/* Clamp float nav-grid coords to [0,dim-1]: */
	int  clampX(float x) const;
	int  clampY(float y) const;

	/* Rebuild the navigable mask and run the flood fill: */
	void rebuildMask(void);
	void floodFill(void);

	/* Constructors and destructors: */
	public:
	NavField(void);  // Default 128x96

	/* Methods: */
	void resize(int newWidth,int newHeight);
	void setSeaLevel(float newSeaLevel,float newWhaleDraft);  // cm
	/* Force the outer `n` rings of nav cells non-navigable, so water creatures
	   stay inside a software border regardless of terrain (0 disables). */
	void setBorderCells(int n);
	/* Row-major cm elevation grid (water-grid res, e.g. 640x480);
	   box-resampled down to the nav grid; marks field dirty. */
	void updateTerrain(const float* elevations,int sourceWidth,int sourceHeight);
	/* x,y pairs in nav-grid coordinates; marks dirty. */
	void setSources(const float* positions,int numSources);
	/* Rebuild mask + flood if dirty; no-op otherwise. */
	void recompute(void);

	/* Query methods — safe against out-of-range coords (clamp): */
	bool  isNavigable(float x,float y) const;
	/* Flood distance in nav cells; <0 = unreachable or non-navigable. */
	float getDistance(float x,float y) const;
	/* Unit descend-direction toward nearest kraken via gradient of distance
	   field; returns false if cell is unreachable. */
	bool  getGradient(float x,float y,float& gradX,float& gradY) const;
	/* Free-swim clearance: distance (in nav cells, <=maxCells) one can travel
	   from (x,y) along the given direction before hitting a non-navigable
	   cell. Direction need not be normalized; returns 0 on a blocked start. */
	float rayClearance(float x,float y,float dirX,float dirY,float maxCells) const;
	/* "Dig here" hint: nearest non-navigable frontier cell on the boundary
	   between the whale's reachable region and any kraken-reachable region;
	   returns false if no such gap exists. */
	bool  findNearestGap(float x,float y,float& gapX,float& gapY) const;

	int getWidth(void)  const {return width;}
	int getHeight(void) const {return height;}
	};

#endif
