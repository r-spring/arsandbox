/***********************************************************************
NavField - Coarse CPU navigation grid for the whale-vs-kraken game.
See NavField.h for design notes. Pure logic, no Vrui/OpenGL dependency.
Part of the SARndbox Into the Deep feature.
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

#include "NavField.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

/***************************
Methods of class NavField:
***************************/

/* Helper: clamp a float nav-grid X coordinate to a valid column index. */
int NavField::clampX(float x) const
	{
	int ix=static_cast<int>(x);
	if(ix<0)        ix=0;
	if(ix>=width)   ix=width-1;
	return ix;
	}

/* Helper: clamp a float nav-grid Y coordinate to a valid row index. */
int NavField::clampY(float y) const
	{
	int iy=static_cast<int>(y);
	if(iy<0)        iy=0;
	if(iy>=height)  iy=height-1;
	return iy;
	}

NavField::NavField(void)
	:width(128),height(96),seaLevel(0.0f),whaleDraft(5.0f),borderCells(0),dirty(true)
	{
	int n=width*height;
	mask.assign(n,false);
	dist.assign(n,-1.0f);
	}

void NavField::resize(int newWidth,int newHeight)
	{
	if(newWidth==width&&newHeight==height)
		return;
	width  =newWidth;
	height =newHeight;
	int n=width*height;
	mask.assign(n,false);
	dist.assign(n,-1.0f);
	/* Elevation cache is now stale — empty it so every cell reads as
	   non-navigable until updateTerrain() is called again. */
	elev.clear();
	dirty=true;
	}

void NavField::setBorderCells(int n)
	{
	if(n<0) n=0;
	if(n!=borderCells)
		{
		borderCells=n;
		dirty=true;
		}
	}

void NavField::setSeaLevel(float newSeaLevel,float newWhaleDraft)
	{
	if(newSeaLevel!=seaLevel||newWhaleDraft!=whaleDraft)
		{
		seaLevel   =newSeaLevel;
		whaleDraft =newWhaleDraft;
		dirty=true;
		}
	}

void NavField::updateTerrain(const float* elevations,int sourceWidth,int sourceHeight)
	{
	/* Box-resample the source elevation grid (sourceWidth x sourceHeight) down
	   to the nav grid (width x height).  Each nav cell averages all source
	   texels that fall within its footprint.  Integer division gives exact
	   non-overlapping boxes when source dims are integer multiples of nav dims
	   (the common case: 640/128=5, 480/96=5). For non-multiples we use a
	   simple floor-mapping: nav cell (nx,ny) covers source columns
	   [floor(nx*scaleX) .. floor((nx+1)*scaleX)-1] and similarly for rows. */

	if(!elevations||sourceWidth<=0||sourceHeight<=0)
		return;

	int n=width*height;
	if(static_cast<int>(elev.size())!=n)
		elev.resize(n);

	float scaleX=static_cast<float>(sourceWidth) /static_cast<float>(width);
	float scaleY=static_cast<float>(sourceHeight)/static_cast<float>(height);

	for(int ny=0;ny<height;++ny)
		{
		int sy0=static_cast<int>(ny*scaleY);
		int sy1=static_cast<int>((ny+1)*scaleY);
		if(sy1>sourceHeight) sy1=sourceHeight;
		if(sy1<=sy0)         sy1=sy0+1; // always at least one row

		for(int nx=0;nx<width;++nx)
			{
			int sx0=static_cast<int>(nx*scaleX);
			int sx1=static_cast<int>((nx+1)*scaleX);
			if(sx1>sourceWidth) sx1=sourceWidth;
			if(sx1<=sx0)        sx1=sx0+1;

			float sum =0.0f;
			int   cnt =0;
			for(int sy=sy0;sy<sy1;++sy)
				for(int sx=sx0;sx<sx1;++sx)
					{
					sum+=elevations[sy*sourceWidth+sx];
					++cnt;
					}
			elev[ny*width+nx]=(cnt>0)?(sum/cnt):0.0f;
			}
		}

	dirty=true;
	}

void NavField::setSources(const float* positions,int numSources)
	{
	srcX.resize(numSources);
	srcY.resize(numSources);
	for(int i=0;i<numSources;++i)
		{
		srcX[i]=positions[2*i+0];
		srcY[i]=positions[2*i+1];
		}
	dirty=true;
	}

/* Rebuild the navigable mask from the cached elevation grid. */
void NavField::rebuildMask(void)
	{
	float threshold=seaLevel-whaleDraft;
	int   n=width*height;

	if(static_cast<int>(elev.size())==n)
		{
		for(int i=0;i<n;++i)
			mask[i]=(elev[i]<threshold);
		}
	else
		{
		/* No terrain data yet — mark everything non-navigable. */
		mask.assign(n,false);
		}

	/* Forced non-navigable rim: clear a border of `borderCells` cells around all
	   four edges so whales and squids can never reach the box boundary (and so
	   the flood/gradient steering keeps them well inside the visible area),
	   regardless of how deep the terrain runs out to the edge. */
	if(borderCells>0)
		{
		int b=borderCells;
		if(b*2>=width)  b=(width-1)/2;   // never mask the whole field away
		if(b*2>=height) b=(height-1)/2;
		if(b>0)
			for(int y=0;y<height;++y)
				for(int x=0;x<width;++x)
					if(x<b||x>=width-b||y<b||y>=height-b)
						mask[idx(x,y)]=false;
		}
	}

/* Multi-source Dijkstra flood across navigable cells.
   Cardinal moves cost 1.0; diagonal moves cost sqrt(2).
   Cells with no navigable source reach remain at -1.0. */
void NavField::floodFill(void)
	{
	int n=width*height;
	dist.assign(n,-1.0f);

	/* Min-heap: (cost, linearIndex). */
	typedef std::pair<float,int> Entry;
	std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry> > pq;

	/* Seed from each source position, snapped to the nearest navigable cell. */
	for(int s=0;s<static_cast<int>(srcX.size());++s)
		{
		/* Try the cell under the source first, then an expanding ring up
		   to a small radius if the cell itself is non-navigable (kraken
		   might sit on a non-navigable deep pocket — keep it simple). */
		int bx=clampX(srcX[s]);
		int by=clampY(srcY[s]);

		/* Search a 5x5 neighbourhood for the nearest navigable seed cell. */
		int    bestIdx=-1;
		float  bestD =std::numeric_limits<float>::max();
		for(int dy=-2;dy<=2;++dy)
			for(int dx=-2;dx<=2;++dx)
				{
				int nx=bx+dx, ny=by+dy;
				if(!inBounds(nx,ny)) continue;
				if(!mask[idx(nx,ny)]) continue;
				float d=static_cast<float>(dx*dx+dy*dy);
				if(d<bestD) { bestD=d; bestIdx=idx(nx,ny); }
				}

		if(bestIdx>=0&&(dist[bestIdx]<0.0f||dist[bestIdx]>0.0f))
			{
			dist[bestIdx]=0.0f;
			pq.push(Entry(0.0f,bestIdx));
			}
		}

	/* 8-connected neighbour offsets and costs. */
	static const int   dxOff[8]={-1, 0, 1,-1, 1,-1, 0, 1};
	static const int   dyOff[8]={-1,-1,-1, 0, 0, 1, 1, 1};
	static const float costs[8]={
		1.41421356f,1.0f,1.41421356f,
		1.0f,             1.0f,
		1.41421356f,1.0f,1.41421356f};

	while(!pq.empty())
		{
		Entry top=pq.top();
		pq.pop();
		float cost =top.first;
		int   ci   =top.second;

		/* Stale entry check (Dijkstra lazy-deletion). */
		if(dist[ci]>=0.0f&&cost>dist[ci]+1e-5f)
			continue;

		int cx=ci%width;
		int cy=ci/width;

		for(int k=0;k<8;++k)
			{
			int nx=cx+dxOff[k];
			int ny=cy+dyOff[k];
			if(!inBounds(nx,ny))   continue;
			int ni=idx(nx,ny);
			if(!mask[ni])          continue;

			float nc=cost+costs[k];
			if(dist[ni]<0.0f||nc<dist[ni])
				{
				dist[ni]=nc;
				pq.push(Entry(nc,ni));
				}
			}
		}
	}

void NavField::recompute(void)
	{
	if(!dirty)
		return;
	rebuildMask();
	floodFill();
	dirty=false;
	}

bool NavField::isNavigable(float x,float y) const
	{
	return mask[idx(clampX(x),clampY(y))];
	}

float NavField::getDistance(float x,float y) const
	{
	return dist[idx(clampX(x),clampY(y))];
	}

bool NavField::getGradient(float x,float y,float& gradX,float& gradY) const
	{
	/* Nearest-neighbour gradient: sample the 8 neighbours and pick the
	   direction that yields the steepest descent in the distance field.
	   Returns false when the current cell is unreachable. */
	int cx=clampX(x);
	int cy=clampY(y);
	float d0=dist[idx(cx,cy)];
	if(d0<0.0f)
		{
		gradX=0.0f;
		gradY=0.0f;
		return false;
		}
	if(d0==0.0f)
		{
		/* Already at a kraken seed — no motion (the neighbour scan below
		   would otherwise point toward a HIGHER-distance neighbour): */
		gradX=0.0f;
		gradY=0.0f;
		return true;
		}

	static const int   dxOff[8]={-1, 0, 1,-1, 1,-1, 0, 1};
	static const int   dyOff[8]={-1,-1,-1, 0, 0, 1, 1, 1};
	static const float costs[8]={
		1.41421356f,1.0f,1.41421356f,
		1.0f,             1.0f,
		1.41421356f,1.0f,1.41421356f};

	float bestDrop=-1e30f;
	float bestDx  = 0.0f;
	float bestDy  = 0.0f;

	for(int k=0;k<8;++k)
		{
		int nx=cx+dxOff[k];
		int ny=cy+dyOff[k];
		if(!inBounds(nx,ny)) continue;
		float dn=dist[idx(nx,ny)];
		if(dn<0.0f) continue;
		/* drop per unit step (comparable across diagonal vs cardinal) */
		float drop=(d0-dn)/costs[k];
		if(drop>bestDrop)
			{
			bestDrop=drop;
			bestDx  =static_cast<float>(dxOff[k]);
			bestDy  =static_cast<float>(dyOff[k]);
			}
		}

	if(bestDrop<=-1e29f)
		{
		/* Current cell is a seed (distance==0) or all neighbours are
		   unreachable — we are already at the kraken; no motion needed. */
		gradX=0.0f;
		gradY=0.0f;
		return true; // reachable but at destination
		}

	/* Normalise to a unit vector. */
	float len=std::sqrt(bestDx*bestDx+bestDy*bestDy);
	gradX=bestDx/len;
	gradY=bestDy/len;
	return true;
	}

bool NavField::findNearestGap(float x,float y,float& gapX,float& gapY) const
	{
	/* "Dig here" hint algorithm:
	   A gap cell is a non-navigable cell (mask==false, i.e. sand above the
	   cut-off) that:
	     (a) is adjacent (8-connected) to at least one navigable cell that
	         has dist>=0 (reachable by the whale from its current side), AND
	     (b) is adjacent to at least one navigable cell that has dist>=0 but
	         is in a region disconnected from the whale — equivalently, the
	         simplest correct check: any adjacent navigable cell whose dist
	         is strictly less than d0 (closer to a kraken than the whale's
	         nearest reachable cell), covering the case where the gap borders
	         a kraken-side basin.
	   We additionally accept any non-navigable cell that sits between a
	   navigable reachable cell and a navigable kraken-reachable (dist>=0)
	   cell that is unreachable from the whale (i.e. it lives in a separate
	   connected component that the whale cannot reach because the only path
	   is through this non-navigable gap).
	   Practical simplification used here:
	     Scan a BFS from the whale's cell (within navigable+reachable cells
	     only).  Any non-navigable neighbour encountered during that BFS is
	     a frontier candidate.  Among those candidates, prefer the one whose
	     non-navigable cell itself is adjacent to a navigable cell with
	     dist>=0 but which is NOT reachable from the whale (separate island).
	     If no such ideal candidate exists, return the nearest frontier cell
	     (closest to the whale's start cell) regardless — so the whale always
	     gets a hint.
	   The BFS is bounded to the reachable navigable region so it terminates
	   quickly on typical nav grids. */

	int startX=clampX(x);
	int startY=clampY(y);

	/* Whale must be on a navigable cell; its component is typically
	   DISCONNECTED from every kraken (dist<0 throughout) — that is exactly
	   when a dig hint is needed, so reachability is not required here. */
	if(!mask[idx(startX,startY)])
		return false;

	int n=width*height;

	static const int dxOff[8]={-1, 0, 1,-1, 1,-1, 0, 1};
	static const int dyOff[8]={-1,-1,-1, 0, 0, 1, 1, 1};

	/* Pass 1: BFS the whale's full connected component of navigable cells,
	   so component membership is complete BEFORE any frontier is judged
	   (judging during the walk would depend on traversal order). Note the
	   component is defined by the mask alone: a whale idling at a barrier
	   has dist<0 under it, so requiring dist>=0 here would kill the hint
	   exactly when it is needed. */
	std::vector<unsigned char> inComp(n,0);
	std::queue<int> bfsQ;
	bfsQ.push(idx(startX,startY));
	inComp[idx(startX,startY)]=1;
	while(!bfsQ.empty())
		{
		int ci=bfsQ.front();
		bfsQ.pop();
		int cx=ci%width;
		int cy=ci/width;
		for(int k=0;k<8;++k)
			{
			int nx=cx+dxOff[k];
			int ny=cy+dyOff[k];
			if(!inBounds(nx,ny)) continue;
			int ni=idx(nx,ny);
			if(mask[ni]&&!inComp[ni])
				{
				inComp[ni]=1;
				bfsQ.push(ni);
				}
			}
		}

	/* Pass 2: scan non-navigable neighbours of the component. A frontier
	   cell is IDEAL when it also borders a navigable kraken-reachable cell
	   (dist>=0) OUTSIDE the whale's component — digging it opens a path.
	   Prefer the nearest ideal candidate; fall back to the nearest plain
	   frontier cell so the whale always gets a hint. */
	bool  foundIdeal=false;
	float bestDistSq=std::numeric_limits<float>::max();
	int   bestGapX  =-1;
	int   bestGapY  =-1;

	for(int ci=0;ci<n;++ci)
		{
		if(!inComp[ci])
			continue;
		int cx=ci%width;
		int cy=ci/width;
		for(int k=0;k<8;++k)
			{
			int nx=cx+dxOff[k];
			int ny=cy+dyOff[k];
			if(!inBounds(nx,ny)) continue;
			int ni=idx(nx,ny);
			if(mask[ni])
				continue;

			bool ideal=false;
			for(int j=0;j<8;++j)
				{
				int mx=nx+dxOff[j];
				int my=ny+dyOff[j];
				if(!inBounds(mx,my)) continue;
				int mi=idx(mx,my);
				if(mask[mi]&&dist[mi]>=0.0f&&!inComp[mi])
					{ ideal=true; break; }
				}

			float ddx=static_cast<float>(nx-startX);
			float ddy=static_cast<float>(ny-startY);
			float dsq=ddx*ddx+ddy*ddy;

			if(ideal&&!foundIdeal)
				{
				foundIdeal=true;
				bestDistSq=dsq;
				bestGapX  =nx;
				bestGapY  =ny;
				}
			else if(ideal==foundIdeal&&dsq<bestDistSq)
				{
				bestDistSq=dsq;
				bestGapX  =nx;
				bestGapY  =ny;
				}
			}
		}

	if(bestGapX<0)
		return false;

	gapX=static_cast<float>(bestGapX);
	gapY=static_cast<float>(bestGapY);
	return true;
	}

float NavField::rayClearance(float x,float y,float dirX,float dirY,float maxCells) const
	{
	/* Normalize the direction; degenerate input probes nothing: */
	float len=std::sqrt(dirX*dirX+dirY*dirY);
	if(len<1.0e-6f||maxCells<=0.0f)
		return 0.0f;
	dirX/=len;
	dirY/=len;

	/* March in half-cell steps until the ray leaves navigable water. The
	   half-cell step cannot tunnel through single-cell barriers at the
	   resolutions this grid uses (whales are several cells long). */
	const float step=0.5f;
	float traveled=0.0f;
	while(traveled<maxCells)
		{
		float px=x+dirX*(traveled+step);
		float py=y+dirY*(traveled+step);
		if(px<0.0f||py<0.0f||px>float(width-1)||py>float(height-1))
			break;
		if(!isNavigable(px,py))
			break;
		traveled+=step;
		}
	return traveled;
	}
