/***********************************************************************
AbyssGame - Whale-vs-kraken creature simulation for the Into the Deep
AR Sandbox feature. See AbyssGame.h for design notes.
Pure CPU logic, no Vrui/OpenGL dependency. Part of the SARndbox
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

#include "AbyssGame.h"

#include "NavField.h"

#include <algorithm>
#include <cmath>
#include <limits>

/* ====================================================================
   Movement / timing tuning constants — edit these to tune feel without
   touching the logic below.
   ==================================================================== */
static const float WHALE_SPEED_DESCEND   = 6.0f;  // nav-cells / s in DESCEND
static const float WHALE_SPEED_WANDER    = 2.0f;  // nav-cells / s in WANDER
static const float WHALE_SPEED_ENGAGE    = 8.0f;  // nav-cells / s closing in ENGAGE
static const float KRAKEN_SPEED_DRIFT    = 0.5f;  // nav-cells / s drift in LURK/REVEALED
static const float ENGAGE_RADIUS         = 4.0f;  // nav-cells; triggers ENGAGE from DESCEND
static const float FIGHT_RADIUS          = 2.0f;  // nav-cells; triggers FIGHT from ENGAGE
static const float FIGHT_DURATION_MIN    = 3.0f;  // seconds minimum fight lock
static const float FIGHT_DURATION_MAX    = 6.0f;  // seconds maximum fight lock
static const float FIGHT_FLASH_FREQ      = 4.0f;  // Hz; fightFlash pulse frequency
static const float RESPAWN_DELAY         = 5.0f;  // seconds before loser respawns
static const float WANDER_TURN_INTERVAL  = 2.5f;  // seconds between wander direction changes
static const float WANDER_TURN_RANGE     = 0.8f;  // radians, half-range of random turn
static const float DIG_HINT_GLOW         = 0.7f;  // glow intensity when in DIG_HINT state
static const float REVEALED_GLOW         = 0.85f; // glow intensity when kraken is REVEALED
static const float FIGHT_GLOW            = 1.0f;  // glow during FIGHT
static const float WANDER_GLOW           = 0.2f;  // baseline glow when wandering
static const float DESCEND_GLOW          = 0.5f;  // glow when descending

/* Fight formula weights: */
static const float WHALE_BOTTLENECK_WEIGHT = 0.5f;  // contribution of channel bottleneck
static const float WHALE_DEPTH_WEIGHT      = 0.5f;  // contribution of descent depth drop
static const float KRAKEN_DEPTH_WEIGHT     = 0.6f;  // contribution of lair depth
static const float KRAKEN_ENCLOSURE_WEIGHT = 0.4f;  // contribution of lair enclosure
static const float FIGHT_RNG_SCALE         = 0.3f;  // max drama-RNG additive to loser score

/* Enclosure scan radius around kraken lair (nav cells): */
static const int   ENCLOSURE_RADIUS        = 3;

/***************************
Methods of class AbyssGame:
***************************/

AbyssGame::AbyssGame(unsigned int randomSeed)
	:numWhales(1),numKrakens(1),rng(randomSeed),
	 hintW(0),hintH(0),
	 pendingPing(false),pingX_(0.0f),pingY_(0.0f),
	 navDirty(true),spawnsValid(false)
	{
	}

void AbyssGame::setCounts(int newNumWhales,int newNumKrakens)
	{
	if(newNumWhales<0)  newNumWhales=0;
	if(newNumKrakens<0) newNumKrakens=0;
	int total=newNumWhales+newNumKrakens;
	if(total>maxCreatures)
		{
		/* Scale down proportionally, keeping at least 1 of each if requested. */
		float scale=static_cast<float>(maxCreatures)/static_cast<float>(total);
		newNumWhales =static_cast<int>(newNumWhales *scale);
		newNumKrakens=static_cast<int>(newNumKrakens*scale);
		if(newNumWhales +newNumKrakens>maxCreatures)
			newNumKrakens=maxCreatures-newNumWhales;
		}
	numWhales =newNumWhales;
	numKrakens=newNumKrakens;
	}

/* ---------------------------------------------------------------
   Spawn helpers
   --------------------------------------------------------------- */

bool AbyssGame::findShallowSpawn(NavField& navField,float& outX,float& outY)
	{
	int w=navField.getWidth();
	int h=navField.getHeight();
	if(w<=0||h<=0)
		return false;

	/* Strategy 1: terrain hint present — find navigable cell with highest
	   elevation (shallowest depth below sea level). */
	if(!terrainHint.empty()&&hintW>0&&hintH>0)
		{
		float bestElev=-std::numeric_limits<float>::max();
		int   bestX=-1,bestY=-1;
		float scaleX=static_cast<float>(hintW)/static_cast<float>(w);
		float scaleY=static_cast<float>(hintH)/static_cast<float>(h);
		for(int ny=0;ny<h;++ny)
			for(int nx=0;nx<w;++nx)
				{
				if(!navField.isNavigable(static_cast<float>(nx),static_cast<float>(ny)))
					continue;
				/* Sample hint grid at corresponding cell. */
				int hx=static_cast<int>(nx*scaleX);
				int hy=static_cast<int>(ny*scaleY);
				if(hx>=hintW) hx=hintW-1;
				if(hy>=hintH) hy=hintH-1;
				float elev=terrainHint[hy*hintW+hx];
				if(elev>bestElev)
					{
					bestElev=elev;
					bestX=nx;
					bestY=ny;
					}
				}
		if(bestX>=0)
			{
			outX=static_cast<float>(bestX);
			outY=static_cast<float>(bestY);
			return true;
			}
		}

	/* Strategy 2: navigable-mask heuristic — prefer navigable cells that
	   have at least one non-navigable neighbour (they sit at the edge of the
	   navigable region, i.e. the shallow boundary). */
	static const int dxOff[8]={-1, 0, 1,-1, 1,-1, 0, 1};
	static const int dyOff[8]={-1,-1,-1, 0, 0, 1, 1, 1};

	std::vector<int> edgeCells;
	edgeCells.reserve(256);
	for(int ny=0;ny<h;++ny)
		for(int nx=0;nx<w;++nx)
			{
			if(!navField.isNavigable(static_cast<float>(nx),static_cast<float>(ny)))
				continue;
			bool edge=false;
			for(int k=0;k<8&&!edge;++k)
				{
				int ex=nx+dxOff[k];
				int ey=ny+dyOff[k];
				if(ex<0||ex>=w||ey<0||ey>=h) { edge=true; break; }
				if(!navField.isNavigable(static_cast<float>(ex),static_cast<float>(ey)))
					edge=true;
				}
			if(edge)
				edgeCells.push_back(ny*w+nx);
			}

	if(!edgeCells.empty())
		{
		std::uniform_int_distribution<int> pick(0,static_cast<int>(edgeCells.size())-1);
		int chosen=edgeCells[pick(rng)];
		outX=static_cast<float>(chosen%w);
		outY=static_cast<float>(chosen/w);
		return true;
		}

	/* Strategy 3: any navigable cell. */
	for(int ny=0;ny<h;++ny)
		for(int nx=0;nx<w;++nx)
			if(navField.isNavigable(static_cast<float>(nx),static_cast<float>(ny)))
				{
				outX=static_cast<float>(nx);
				outY=static_cast<float>(ny);
				return true;
				}

	return false;
	}

bool AbyssGame::findDeepSpawn(NavField& navField,float& outX,float& outY)
	{
	int w=navField.getWidth();
	int h=navField.getHeight();
	if(w<=0||h<=0)
		return false;

	/* Strategy 1: terrain hint — navigable cell with lowest elevation. */
	if(!terrainHint.empty()&&hintW>0&&hintH>0)
		{
		float bestElev=std::numeric_limits<float>::max();
		int   bestX=-1,bestY=-1;
		float scaleX=static_cast<float>(hintW)/static_cast<float>(w);
		float scaleY=static_cast<float>(hintH)/static_cast<float>(h);
		for(int ny=0;ny<h;++ny)
			for(int nx=0;nx<w;++nx)
				{
				if(!navField.isNavigable(static_cast<float>(nx),static_cast<float>(ny)))
					continue;
				int hx=static_cast<int>(nx*scaleX);
				int hy=static_cast<int>(ny*scaleY);
				if(hx>=hintW) hx=hintW-1;
				if(hy>=hintH) hy=hintH-1;
				float elev=terrainHint[hy*hintW+hx];
				if(elev<bestElev)
					{
					bestElev=elev;
					bestX=nx;
					bestY=ny;
					}
				}
		if(bestX>=0)
			{
			outX=static_cast<float>(bestX);
			outY=static_cast<float>(bestY);
			return true;
			}
		}

	/* Strategy 2: navigable-mask heuristic — find navigable cell maximally
	   distant from non-navigable cells (interior of deep basin).  Approximate
	   by collecting all navigable cells that have NO non-navigable neighbours. */
	static const int dxOff[8]={-1, 0, 1,-1, 1,-1, 0, 1};
	static const int dyOff[8]={-1,-1,-1, 0, 0, 1, 1, 1};

	std::vector<int> interior;
	interior.reserve(256);
	for(int ny=0;ny<h;++ny)
		for(int nx=0;nx<w;++nx)
			{
			if(!navField.isNavigable(static_cast<float>(nx),static_cast<float>(ny)))
				continue;
			bool allNav=true;
			for(int k=0;k<8&&allNav;++k)
				{
				int ex=nx+dxOff[k];
				int ey=ny+dyOff[k];
				if(ex<0||ex>=w||ey<0||ey>=h) continue;
				if(!navField.isNavigable(static_cast<float>(ex),static_cast<float>(ey)))
					allNav=false;
				}
			if(allNav)
				interior.push_back(ny*w+nx);
			}

	if(!interior.empty())
		{
		/* Pick the cell nearest the grid centre of navigable interior cells
		   (biases toward a single deep basin rather than a random interior cell). */
		float cx=0.0f,cy=0.0f;
		for(int idx : interior)
			{ cx+=static_cast<float>(idx%w); cy+=static_cast<float>(idx/w); }
		cx/=static_cast<float>(interior.size());
		cy/=static_cast<float>(interior.size());

		int   bestIdx=interior[0];
		float bestD2=std::numeric_limits<float>::max();
		for(int idx : interior)
			{
			float dx=static_cast<float>(idx%w)-cx;
			float dy=static_cast<float>(idx/w)-cy;
			float d2=dx*dx+dy*dy;
			if(d2<bestD2) { bestD2=d2; bestIdx=idx; }
			}
		outX=static_cast<float>(bestIdx%w);
		outY=static_cast<float>(bestIdx/w);
		return true;
		}

	/* Strategy 3: any navigable cell. */
	for(int ny=h-1;ny>=0;--ny)
		for(int nx=0;nx<w;++nx)
			if(navField.isNavigable(static_cast<float>(nx),static_cast<float>(ny)))
				{
				outX=static_cast<float>(nx);
				outY=static_cast<float>(ny);
				return true;
				}

	return false;
	}

/* ---------------------------------------------------------------
   Creature initialisation
   --------------------------------------------------------------- */

void AbyssGame::initWhale(int index,NavField& navField)
	{
	Creature c;
	c.species=0;
	c.scale   =1.0f;
	c.glow    =WANDER_GLOW;
	c.fightFlash=0.0f;
	c.animPhase =0.0f;

	CreaturePriv p;
	p.fightTimer  =0.0;
	p.respawnTimer=0.0;
	p.fightPartner=-1;
	p.hintX=0.0f;
	p.hintY=0.0f;

	std::uniform_real_distribution<float> angleDist(0.0f,
	    2.0f*3.14159265358979f);
	c.heading=angleDist(rng);

	std::uniform_real_distribution<float> turnDist(-WANDER_TURN_RANGE,
	    WANDER_TURN_RANGE);
	p.wanderAngle=c.heading+turnDist(rng);
	std::uniform_real_distribution<double> timerDist(0.5,WANDER_TURN_INTERVAL);
	p.wanderTimer=timerDist(rng);

	float sx=static_cast<float>(navField.getWidth())/2.0f;
	float sy=static_cast<float>(navField.getHeight())/2.0f;
	findShallowSpawn(navField,sx,sy);

	/* Jitter slightly so multiple whales don't stack — but never off the
	   navigable region (a whale on non-navigable sand can never descend): */
	std::uniform_real_distribution<float> jit(-1.5f,1.5f);
	float jx=jit(rng),jy=jit(rng);
	if(navField.isNavigable(sx+jx,sy+jy))
		{
		sx+=jx;
		sy+=jy;
		}

	c.x=sx;
	c.y=sy;
	p.spawnX=sx;
	p.spawnY=sy;
	c.state=WHALE_WANDER;

	if(index<static_cast<int>(creatures.size()))
		{ creatures[index]=c; priv[index]=p; }
	else
		{ creatures.push_back(c); priv.push_back(p); }
	}

void AbyssGame::initKraken(int index,NavField& navField)
	{
	Creature c;
	c.species=1;
	c.scale   =1.3f;
	c.glow    =0.1f;
	c.fightFlash=0.0f;
	c.animPhase =0.0f;

	CreaturePriv p;
	p.fightTimer  =0.0;
	p.respawnTimer=0.0;
	p.fightPartner=-1;
	p.hintX=0.0f;
	p.hintY=0.0f;

	std::uniform_real_distribution<float> angleDist(0.0f,
	    2.0f*3.14159265358979f);
	c.heading=angleDist(rng);
	p.wanderAngle=c.heading;
	std::uniform_real_distribution<double> timerDist(1.0,3.0);
	p.wanderTimer=timerDist(rng);

	float kx=static_cast<float>(navField.getWidth())/2.0f;
	float ky=static_cast<float>(navField.getHeight())/2.0f;
	findDeepSpawn(navField,kx,ky);

	/* Jitter, but never off the navigable region: */
	std::uniform_real_distribution<float> jit(-1.0f,1.0f);
	float jx=jit(rng),jy=jit(rng);
	if(navField.isNavigable(kx+jx,ky+jy))
		{
		kx+=jx;
		ky+=jy;
		}

	c.x=kx;
	c.y=ky;
	p.spawnX=kx;
	p.spawnY=ky;
	c.state=KRAKEN_LURK;

	if(index<static_cast<int>(creatures.size()))
		{ creatures[index]=c; priv[index]=p; }
	else
		{ creatures.push_back(c); priv.push_back(p); }
	}

/* ---------------------------------------------------------------
   Fight strength heuristics
   --------------------------------------------------------------- */

float AbyssGame::whaleStrength(int wIdx,NavField& navField) const
	{
	/* Estimate channel bottleneck width by counting navigable cells in a
	   small cross-shaped sample around the whale's current position and
	   comparing the minimum channel count across cardinal axes.
	   Normalise to [0..1] over expected range 1..5 cells. */
	float wx=creatures[wIdx].x;
	float wy=creatures[wIdx].y;

	int navW=navField.getWidth();
	int navH=navField.getHeight();

	/* Count navigable cells in each cardinal direction up to 5 steps. */
	int minCount=5;
	static const int axDx[4]={ 1,-1, 0, 0};
	static const int axDy[4]={ 0, 0, 1,-1};
	for(int ax=0;ax<4;++ax)
		{
		int cnt=0;
		for(int step=1;step<=5;++step)
			{
			float tx=wx+static_cast<float>(axDx[ax]*step);
			float ty=wy+static_cast<float>(axDy[ax]*step);
			if(tx<0||tx>=static_cast<float>(navW)) break;
			if(ty<0||ty>=static_cast<float>(navH)) break;
			if(!navField.isNavigable(tx,ty)) break;
			++cnt;
			}
		if(cnt<minCount) minCount=cnt;
		}
	float bottleneck=static_cast<float>(minCount)/5.0f; // 0..1

	/* Descent quality: NavField distance at whale position (higher = whale
	   navigated a longer path, meaning deeper penetration). Normalise over
	   half the nav diagonal. */
	float d=navField.getDistance(wx,wy);
	float navDiag=std::sqrt(static_cast<float>(
	    navField.getWidth()*navField.getWidth()+
	    navField.getHeight()*navField.getHeight()));
	float descent=(d>0.0f)?(d/(navDiag*0.5f)):0.0f;
	if(descent>1.0f) descent=1.0f;

	return WHALE_BOTTLENECK_WEIGHT*bottleneck + WHALE_DEPTH_WEIGHT*descent;
	}

float AbyssGame::krakenStrength(int kIdx,NavField& navField) const
	{
	float kx=creatures[kIdx].x;
	float ky=creatures[kIdx].y;

	/* Lair depth: NavField reports distance from krakens; a kraken at
	   distance 0 is a source (itself).  Use terrain hint elevation if
	   available; otherwise proxy via max distance of any neighbour cell
	   (deeper basins have higher surrounding distances — inverted proxy). */
	float depthScore=0.0f;
	if(!terrainHint.empty()&&hintW>0&&hintH>0)
		{
		float scaleX=static_cast<float>(hintW)/static_cast<float>(navField.getWidth());
		float scaleY=static_cast<float>(hintH)/static_cast<float>(navField.getHeight());
		int hx=static_cast<int>(kx*scaleX);
		int hy=static_cast<int>(ky*scaleY);
		if(hx>=hintW) hx=hintW-1;
		if(hy>=hintH) hy=hintH-1;
		if(hx<0) hx=0;
		if(hy<0) hy=0;
		float elev=terrainHint[hy*hintW+hx];
		/* Lower elevation = deeper = stronger; normalise over [-40..0] cm range. */
		depthScore=(elev< -40.0f)?1.0f:(elev>0.0f?0.0f:(-elev/40.0f));
		}
	else
		{
		/* Proxy: average distance of navigable neighbours — large = deep basin. */
		float sum=0.0f; int cnt=0;
		static const int dxOff[4]={ 1,-1, 0, 0};
		static const int dyOff[4]={ 0, 0, 1,-1};
		for(int k=0;k<4;++k)
			{
			float nx=kx+static_cast<float>(dxOff[k]);
			float ny=ky+static_cast<float>(dyOff[k]);
			float nd=navField.getDistance(nx,ny);
			if(nd>0.0f) { sum+=nd; ++cnt; }
			}
		float navDiag=std::sqrt(static_cast<float>(
		    navField.getWidth()*navField.getWidth()+
		    navField.getHeight()*navField.getHeight()));
		depthScore=(cnt>0)?(sum/cnt)/(navDiag*0.3f):0.0f;
		if(depthScore>1.0f) depthScore=1.0f;
		}

	/* Enclosure: fraction of cells within ENCLOSURE_RADIUS that are
	   non-navigable (sand walls around the lair make the kraken stronger). */
	int totalCells=0,nonNavCells=0;
	for(int dy=-ENCLOSURE_RADIUS;dy<=ENCLOSURE_RADIUS;++dy)
		for(int dx=-ENCLOSURE_RADIUS;dx<=ENCLOSURE_RADIUS;++dx)
			{
			if(dx==0&&dy==0) continue;
			float nx=kx+static_cast<float>(dx);
			float ny=ky+static_cast<float>(dy);
			if(nx<0||nx>=static_cast<float>(navField.getWidth())) continue;
			if(ny<0||ny>=static_cast<float>(navField.getHeight())) continue;
			++totalCells;
			if(!navField.isNavigable(nx,ny)) ++nonNavCells;
			}
	float enclosure=(totalCells>0)?(static_cast<float>(nonNavCells)/
	    static_cast<float>(totalCells)):0.0f;

	return KRAKEN_DEPTH_WEIGHT*depthScore + KRAKEN_ENCLOSURE_WEIGHT*enclosure;
	}

/* ---------------------------------------------------------------
   Fight resolution
   --------------------------------------------------------------- */

void AbyssGame::resolveFight(int wIdx,int kIdx,NavField& navField)
	{
	float ws=whaleStrength(wIdx,navField);
	float ks=krakenStrength(kIdx,navField);

	/* Add drama RNG to the loser's side (randomises without swamping skill). */
	std::uniform_real_distribution<float> drama(0.0f,FIGHT_RNG_SCALE);
	float rndW=drama(rng);
	float rndK=drama(rng);
	ws+=rndW;
	ks+=rndK;

	/* Emit sonar ping at the fight location. */
	pendingPing=true;
	pingX_=(creatures[wIdx].x+creatures[kIdx].x)*0.5f;
	pingY_=(creatures[wIdx].y+creatures[kIdx].y)*0.5f;

	if(ws>=ks)
		{
		/* Whale wins: kraken respawns. */
		creatures[kIdx].state=KRAKEN_RESPAWN;
		creatures[kIdx].glow =0.0f;
		priv[kIdx].respawnTimer=RESPAWN_DELAY;
		priv[kIdx].fightPartner=-1;

		creatures[wIdx].state=WHALE_WANDER;
		creatures[wIdx].glow =WANDER_GLOW;
		creatures[wIdx].fightFlash=0.0f;
		priv[wIdx].fightPartner=-1;
		/* Whale wanders victorious at the fight site — natural. */
		}
	else
		{
		/* Kraken wins: whale respawns. */
		creatures[wIdx].state=WHALE_RESPAWN;
		creatures[wIdx].glow =0.0f;
		creatures[wIdx].fightFlash=0.0f;
		priv[wIdx].respawnTimer=RESPAWN_DELAY;
		priv[wIdx].fightPartner=-1;

		creatures[kIdx].state=KRAKEN_LURK;
		creatures[kIdx].glow =0.1f;
		creatures[kIdx].fightFlash=0.0f;
		priv[kIdx].fightPartner=-1;
		}
	}

/* ---------------------------------------------------------------
   Per-creature update routines
   --------------------------------------------------------------- */

void AbyssGame::updateWhale(int i,double dt,NavField& navField)
	{
	Creature&     c=creatures[i];
	CreaturePriv& p=priv[i];

	static const float TWO_PI=6.28318530717959f;

	switch(c.state)
		{
		case WHALE_RESPAWN:
			{
			/* Count down the respawn timer; creature is invisible (glow=0). */
			p.respawnTimer-=dt;
			if(p.respawnTimer<=0.0)
				{
				/* Re-home: find a new shallow position. */
				float sx=p.spawnX,sy=p.spawnY;
				findShallowSpawn(navField,sx,sy);
				c.x=sx;
				c.y=sy;
				p.spawnX=sx;
				p.spawnY=sy;
				std::uniform_real_distribution<float> angleDist(0.0f,TWO_PI);
				c.heading=angleDist(rng);
				c.glow   =WANDER_GLOW;
				c.state  =WHALE_WANDER;
				std::uniform_real_distribution<double> timerDist(0.5,WANDER_TURN_INTERVAL);
				p.wanderTimer=timerDist(rng);
				}
			return;
			}

		case WHALE_FIGHT:
			{
			/* Guard against a vanished/invalid partner (e.g. after a
			   layout repartition or count change): */
			if(p.fightPartner<0||p.fightPartner>=static_cast<int>(creatures.size())||
			   creatures[p.fightPartner].species!=1)
				{
				c.state=WHALE_WANDER;
				c.glow =WANDER_GLOW;
				c.fightFlash=0.0f;
				p.fightPartner=-1;
				return;
				}

			/* Stay locked to fight partner until timer expires. */
			p.fightTimer-=dt;
			float phase=static_cast<float>(p.fightTimer*FIGHT_FLASH_FREQ);
			c.fightFlash=0.5f+0.5f*std::sin(phase*TWO_PI);
			c.glow=FIGHT_GLOW;
			c.animPhase+=static_cast<float>(WHALE_SPEED_ENGAGE*dt);

			if(p.fightTimer<=0.0)
				resolveFight(i,p.fightPartner,navField);
			return;
			}

		case WHALE_WANDER:
			{
			/* Check whether any navigable path to a kraken now exists. */
			if(navField.getDistance(c.x,c.y)>=0.0f)
				{
				c.state=WHALE_DESCEND;
				c.glow =DESCEND_GLOW;
				return;
				}

			/* Check proximity to any kraken for ENGAGE (in case nav field
			   has them reachable through a gap we haven't detected yet). */
			for(int k=numWhales;k<numWhales+numKrakens;++k)
				{
				if(creatures[k].state==KRAKEN_RESPAWN) continue;
				float dx=creatures[k].x-c.x;
				float dy=creatures[k].y-c.y;
				float dist2=dx*dx+dy*dy;
				if(dist2<ENGAGE_RADIUS*ENGAGE_RADIUS)
					{
					c.state=WHALE_ENGAGE;
					c.glow =WANDER_GLOW;
					p.fightPartner=k;
					return;
					}
				}

			/* Meander: steer toward wanderAngle, update direction occasionally. */
			p.wanderTimer-=dt;
			if(p.wanderTimer<=0.0)
				{
				std::uniform_real_distribution<float> turnDist(
				    -WANDER_TURN_RANGE,WANDER_TURN_RANGE);
				p.wanderAngle=c.heading+turnDist(rng);
				std::uniform_real_distribution<double> timerDist(
				    WANDER_TURN_INTERVAL*0.5,WANDER_TURN_INTERVAL*1.5);
				p.wanderTimer=timerDist(rng);
				}

			/* Smoothly turn heading toward wanderAngle. */
			float diff=p.wanderAngle-c.heading;
			while(diff> 3.14159265f) diff-=TWO_PI;
			while(diff<-3.14159265f) diff+=TWO_PI;
			float turnRate=2.0f;
			c.heading+=turnRate*static_cast<float>(dt)*diff;

			/* Move, staying on navigable cells (a whale drifting onto sand
			   is hidden by the shader's darkness gate and can strand): */
			float speed=WHALE_SPEED_WANDER;
			float nx=c.x+std::cos(c.heading)*speed*static_cast<float>(dt);
			float ny=c.y+std::sin(c.heading)*speed*static_cast<float>(dt);
			/* Clamp to grid. */
			float maxX=static_cast<float>(navField.getWidth() -1);
			float maxY=static_cast<float>(navField.getHeight()-1);
			if(nx<0.0f) nx=0.0f;
			if(nx>maxX) nx=maxX;
			if(ny<0.0f) ny=0.0f;
			if(ny>maxY) ny=maxY;
			if(navField.isNavigable(nx,ny)||!navField.isNavigable(c.x,c.y))
				{
				c.x=nx;
				c.y=ny;
				}
			else
				{
				/* Blocked by sand — pick a fresh wander direction. */
				std::uniform_real_distribution<float> angleDist(0.0f,TWO_PI);
				p.wanderAngle=angleDist(rng);
				}
			c.animPhase+=speed*static_cast<float>(dt);
			c.glow=WANDER_GLOW;
			return;
			}

		case WHALE_DESCEND:
			{
			/* Recheck reachability. */
			float d=navField.getDistance(c.x,c.y);
			if(d<0.0f)
				{
				/* Lost connectivity — switch to DIG_HINT. */
				float hx=c.x,hy=c.y;
				if(navField.findNearestGap(c.x,c.y,hx,hy))
					{
					p.hintX=hx;
					p.hintY=hy;
					}
				else
					{
					p.hintX=c.x;
					p.hintY=c.y;
					}
				c.state=WHALE_DIG_HINT;
				c.glow =DIG_HINT_GLOW;
				return;
				}

			/* Check for ENGAGE range with any kraken. */
			for(int k=numWhales;k<numWhales+numKrakens;++k)
				{
				if(creatures[k].state==KRAKEN_RESPAWN) continue;
				float dx=creatures[k].x-c.x;
				float dy=creatures[k].y-c.y;
				if(dx*dx+dy*dy<ENGAGE_RADIUS*ENGAGE_RADIUS)
					{
					c.state=WHALE_ENGAGE;
					c.glow =DESCEND_GLOW;
					p.fightPartner=k;
					return;
					}
				}

			/* Follow gradient toward nearest kraken. */
			float gx=0.0f,gy=0.0f;
			if(navField.getGradient(c.x,c.y,gx,gy)&&
			   (gx!=0.0f||gy!=0.0f))
				{
				c.heading=std::atan2(gy,gx);
				float speed=WHALE_SPEED_DESCEND;
				c.x+=gx*speed*static_cast<float>(dt);
				c.y+=gy*speed*static_cast<float>(dt);
				/* Clamp to grid. */
				float maxX=static_cast<float>(navField.getWidth() -1);
				float maxY=static_cast<float>(navField.getHeight()-1);
				if(c.x<0.0f) c.x=0.0f;
				if(c.x>maxX) c.x=maxX;
				if(c.y<0.0f) c.y=0.0f;
				if(c.y>maxY) c.y=maxY;
				c.animPhase+=speed*static_cast<float>(dt);
				}
			c.glow=DESCEND_GLOW;
			return;
			}

		case WHALE_DIG_HINT:
			{
			/* Check whether a path has opened. */
			if(navField.getDistance(c.x,c.y)>=0.0f)
				{
				c.state=WHALE_DESCEND;
				c.glow =DESCEND_GLOW;
				return;
				}

			/* Pulse glow to attract attention (animPhase accumulates over
			   time below; dt alone would be a constant, not a pulse). */
			float pulse=0.5f+0.5f*std::sin(c.animPhase*5.0f);
			c.glow=DIG_HINT_GLOW*(0.7f+0.3f*pulse);
			/* Subtle drift toward hint position. */
			float dx=p.hintX-c.x;
			float dy=p.hintY-c.y;
			float d2=dx*dx+dy*dy;
			if(d2>0.25f)
				{
				float d=std::sqrt(d2);
				float speed=WHALE_SPEED_WANDER*0.3f;
				c.x+=dx/d*speed*static_cast<float>(dt);
				c.y+=dy/d*speed*static_cast<float>(dt);
				c.heading=std::atan2(dy,dx);
				}
			/* Periodically refresh hint. */
			p.wanderTimer-=dt;
			if(p.wanderTimer<=0.0)
				{
				float hx=c.x,hy=c.y;
				navField.findNearestGap(c.x,c.y,hx,hy);
				p.hintX=hx;
				p.hintY=hy;
				p.wanderTimer=2.0;
				}
			c.animPhase+=WHALE_SPEED_WANDER*0.3f*static_cast<float>(dt);
			return;
			}

		case WHALE_ENGAGE:
			{
			/* Validate partner still alive. */
			if(p.fightPartner<0||p.fightPartner>=(int)creatures.size()||
			   creatures[p.fightPartner].state==KRAKEN_RESPAWN)
				{
				c.state=WHALE_WANDER;
				c.glow =WANDER_GLOW;
				p.fightPartner=-1;
				return;
				}

			const Creature& target=creatures[p.fightPartner];
			float dx=target.x-c.x;
			float dy=target.y-c.y;
			float d2=dx*dx+dy*dy;

			if(d2<FIGHT_RADIUS*FIGHT_RADIUS)
				{
				/* Trigger FIGHT on both sides. */
				std::uniform_real_distribution<float> fightDurDist(
				    FIGHT_DURATION_MIN,FIGHT_DURATION_MAX);
				double dur=fightDurDist(rng);
				c.state=WHALE_FIGHT;
				c.glow =FIGHT_GLOW;
				p.fightTimer=dur;

				int k=p.fightPartner;
				creatures[k].state=KRAKEN_FIGHT;
				creatures[k].glow =FIGHT_GLOW;
				priv[k].fightTimer=dur;
				priv[k].fightPartner=i;
				return;
				}

			/* Close in. */
			float d=std::sqrt(d2);
			if(d>0.0f)
				{
				c.heading=std::atan2(dy,dx);
				float speed=WHALE_SPEED_ENGAGE;
				c.x+=dx/d*speed*static_cast<float>(dt);
				c.y+=dy/d*speed*static_cast<float>(dt);
				c.animPhase+=speed*static_cast<float>(dt);
				}
			c.glow=DESCEND_GLOW;
			return;
			}

		default:
			return;
		}
	}

void AbyssGame::updateKraken(int i,double dt,NavField& navField)
	{
	Creature&     c=creatures[i];
	CreaturePriv& p=priv[i];

	static const float TWO_PI=6.28318530717959f;

	switch(c.state)
		{
		case KRAKEN_RESPAWN:
			{
			p.respawnTimer-=dt;
			if(p.respawnTimer<=0.0)
				{
				/* Respawn in a fresh deep basin. */
				float kx=p.spawnX,ky=p.spawnY;
				findDeepSpawn(navField,kx,ky);
				c.x=kx;
				c.y=ky;
				p.spawnX=kx;
				p.spawnY=ky;
				c.glow =0.1f;
				c.fightFlash=0.0f;
				c.state=KRAKEN_LURK;
				navDirty=true; // kraken moved, nav needs recompute
				}
			return;
			}

		case KRAKEN_FIGHT:
			{
			p.fightTimer-=dt;
			float phase=static_cast<float>(p.fightTimer*FIGHT_FLASH_FREQ);
			c.fightFlash=0.5f+0.5f*std::sin(phase*TWO_PI);
			c.glow=FIGHT_GLOW;
			/* Fight resolution is handled by the whale side to avoid double-call. */
			return;
			}

		case KRAKEN_LURK:
		case KRAKEN_REVEALED:
			{
			/* Check whether any whale is nearby to REVEAL. */
			bool anyNearby=false;
			for(int w=0;w<numWhales;++w)
				{
				if(creatures[w].state==WHALE_RESPAWN) continue;
				float dx=creatures[w].x-c.x;
				float dy=creatures[w].y-c.y;
				if(dx*dx+dy*dy<ENGAGE_RADIUS*ENGAGE_RADIUS*4.0f)
					{ anyNearby=true; break; }
				}

			if(anyNearby&&c.state==KRAKEN_LURK)
				{ c.state=KRAKEN_REVEALED; }
			else if(!anyNearby&&c.state==KRAKEN_REVEALED)
				{ c.state=KRAKEN_LURK; }

			float targetGlow=(c.state==KRAKEN_REVEALED)?REVEALED_GLOW:0.1f;
			/* Smooth glow transition. */
			c.glow+=(targetGlow-c.glow)*static_cast<float>(dt)*2.0f;

			/* Slow drift within basin. */
			p.wanderTimer-=dt;
			if(p.wanderTimer<=0.0)
				{
				std::uniform_real_distribution<float> angleDist(0.0f,TWO_PI);
				p.wanderAngle=angleDist(rng);
				std::uniform_real_distribution<double> timerDist(1.5,4.0);
				p.wanderTimer=timerDist(rng);
				}

			float diff=p.wanderAngle-c.heading;
			while(diff> 3.14159265f) diff-=TWO_PI;
			while(diff<-3.14159265f) diff+=TWO_PI;
			c.heading+=2.0f*static_cast<float>(dt)*diff;

			/* Drift, but keep within navigable cells when possible. */
			float speed=KRAKEN_SPEED_DRIFT;
			float nx=c.x+std::cos(c.heading)*speed*static_cast<float>(dt);
			float ny=c.y+std::sin(c.heading)*speed*static_cast<float>(dt);
			float maxX=static_cast<float>(navField.getWidth() -1);
			float maxY=static_cast<float>(navField.getHeight()-1);
			if(nx<0.0f) nx=0.0f;
			if(nx>maxX) nx=maxX;
			if(ny<0.0f) ny=0.0f;
			if(ny>maxY) ny=maxY;
			/* Only move if staying navigable or if nav field is empty. */
			if(navField.isNavigable(nx,ny)||
			   !navField.isNavigable(c.x,c.y))
				{
				bool moved=(nx!=c.x||ny!=c.y);
				c.x=nx;
				c.y=ny;
				if(moved) navDirty=true;
				}
			c.animPhase+=speed*static_cast<float>(dt);
			return;
			}

		default:
			return;
		}
	}

/* ---------------------------------------------------------------
   Public interface implementations
   --------------------------------------------------------------- */

void AbyssGame::reset(void)
	{
	creatures.clear();
	priv.clear();
	pendingPing=false;
	navDirty=true;
	}

void AbyssGame::update(double timeStep,NavField& navField)
	{
	/* If the initial population was placed before any terrain arrived
	   (nav field fully non-navigable), re-home everyone once terrain shows
	   up so creatures don't idle at the grid centre forever: */
	if(!spawnsValid)
		{
		/* Terrain may have arrived since last frame; the early-idle return
		   below skips the recompute in the sources block, so refresh the
		   nav mask here (no-op when nothing is dirty): */
		navField.recompute();
		float probeX,probeY;
		if(findShallowSpawn(navField,probeX,probeY))
			{
			spawnsValid=true;
			creatures.clear();
			priv.clear();
			}
		}

	/* Populate/trim to the desired per-species counts. spawnWhale() can
	   grow numWhales while krakens already occupy the whales-first layout,
	   so count by species instead of trusting index ranges: */
	int actualWhales=0,actualKrakens=0;
	for(std::vector<Creature>::const_iterator cIt=creatures.begin();cIt!=creatures.end();++cIt)
		{
		if(cIt->species==0)
			++actualWhales;
		else
			++actualKrakens;
		}
	for(int i=static_cast<int>(creatures.size())-1;
	    i>=0&&(actualWhales>numWhales||actualKrakens>numKrakens);--i)
		{
		if(creatures[i].species==0&&actualWhales>numWhales)
			{
			creatures.erase(creatures.begin()+i);
			priv.erase(priv.begin()+i);
			--actualWhales;
			}
		else if(creatures[i].species==1&&actualKrakens>numKrakens)
			{
			creatures.erase(creatures.begin()+i);
			priv.erase(priv.begin()+i);
			--actualKrakens;
			}
		}
	while(actualWhales<numWhales)
		{
		initWhale(static_cast<int>(creatures.size()),navField);
		++actualWhales;
		}
	while(actualKrakens<numKrakens)
		{
		initKraken(static_cast<int>(creatures.size()),navField);
		++actualKrakens;
		}

	/* No usable terrain yet: idle in place with animation only. Running the
	   full state machines here would fight the bogus center-stacked
	   placement (instant ENGAGE/FIGHT between creatures at the fallback
	   spawn) before the real terrain arrives: */
	if(!spawnsValid)
		{
		for(int i=0;i<static_cast<int>(creatures.size());++i)
			{
			Creature& c=creatures[i];
			c.state=(c.species==0)?int(WHALE_WANDER):int(KRAKEN_LURK);
			c.glow=(c.species==0)?WANDER_GLOW:0.1f;
			c.fightFlash=0.0f;
			c.animPhase+=static_cast<float>(timeStep);
			priv[i].fightPartner=-1;
			}
		pendingPing=false;
		return;
		}

	/* Restore the whales-first ordering the index ranges below rely on;
	   reordering invalidates fightPartner indices, so abort any in-flight
	   engagements when it happens (rare — only right after a spawn): */
	bool ordered=true;
	for(int i=0;i<static_cast<int>(creatures.size());++i)
		if((creatures[i].species==0)!=(i<numWhales))
			{
			ordered=false;
			break;
			}
	if(!ordered)
		{
		std::vector<Creature>     nc;
		std::vector<CreaturePriv> np;
		nc.reserve(creatures.size());
		np.reserve(priv.size());
		for(int pass=0;pass<2;++pass)
			for(int i=0;i<static_cast<int>(creatures.size());++i)
				if((creatures[i].species==0)==(pass==0))
					{
					nc.push_back(creatures[i]);
					np.push_back(priv[i]);
					}
		creatures.swap(nc);
		priv.swap(np);
		for(int i=0;i<static_cast<int>(creatures.size());++i)
			{
			Creature& c=creatures[i];
			priv[i].fightPartner=-1;
			if(c.state==WHALE_ENGAGE||c.state==WHALE_FIGHT)
				{
				c.state=WHALE_WANDER;
				c.glow =WANDER_GLOW;
				c.fightFlash=0.0f;
				}
			else if(c.state==KRAKEN_FIGHT)
				{
				c.state=KRAKEN_LURK;
				c.glow =0.1f;
				c.fightFlash=0.0f;
				}
			}
		}

	/* Update NavField sources only when a kraken's cell actually changed
	   (setSources always dirties the field, and the drift is sub-cell most
	   frames — skipping identical seeds avoids a full flood per frame): */
	{
	std::vector<float> srcPositions;
	std::vector<int>   srcCells;
	srcPositions.reserve(numKrakens*2);
	srcCells.reserve(numKrakens);
	for(int k=numWhales;k<numWhales+numKrakens;++k)
		{
		if(creatures[k].state!=KRAKEN_RESPAWN)
			{
			srcPositions.push_back(creatures[k].x);
			srcPositions.push_back(creatures[k].y);
			srcCells.push_back(static_cast<int>(creatures[k].y)*navField.getWidth()
			                   +static_cast<int>(creatures[k].x));
			}
		}
	if(srcCells!=lastSrcCells)
		{
		navField.setSources(srcPositions.empty()?0:&srcPositions[0],
		    static_cast<int>(srcPositions.size())/2);
		lastSrcCells.swap(srcCells);
		}
	navField.recompute(); // no-op unless sources or terrain marked it dirty
	navDirty=false;
	}

	/* Update creatures. */
	pendingPing=false;
	for(int i=0;i<numWhales;++i)
		updateWhale(i,timeStep,navField);
	for(int i=numWhales;i<numWhales+numKrakens;++i)
		updateKraken(i,timeStep,navField);
	}

int AbyssGame::getNumCreatures(void) const
	{
	return static_cast<int>(creatures.size());
	}

const AbyssGame::Creature& AbyssGame::getCreature(int index) const
	{
	return creatures[index];
	}

bool AbyssGame::pollSonarPing(float& pingX,float& pingY)
	{
	if(!pendingPing)
		return false;
	pingX=pingX_;
	pingY=pingY_;
	pendingPing=false;
	return true;
	}

void AbyssGame::spawnWhale(void)
	{
	/* If we are under the whale cap, increment count and append;
	   otherwise find the first respawning whale and kick its timer. */
	int total=numWhales+numKrakens;
	if(total<maxCreatures)
		{
		++numWhales;
		/* The creature will be initialised on the next update() call
		   when creatures.size() < numWhales+numKrakens is detected. */
		}
	else
		{
		/* Try to find an existing respawning whale and wake it early. */
		for(int i=0;i<numWhales&&i<static_cast<int>(creatures.size());++i)
			if(creatures[i].state==WHALE_RESPAWN)
				{ priv[i].respawnTimer=0.0; break; }
		}
	}

void AbyssGame::spawnKraken(void)
	{
	int total=numWhales+numKrakens;
	if(total<maxCreatures)
		{
		++numKrakens;
		navDirty=true;
		}
	else
		{
		for(int i=numWhales;i<numWhales+numKrakens&&
		    i<static_cast<int>(creatures.size());++i)
			if(creatures[i].state==KRAKEN_RESPAWN)
				{ priv[i].respawnTimer=0.0; break; }
		}
	}

void AbyssGame::setTerrainHint(const float* elevations,int w,int h)
	{
	if(!elevations||w<=0||h<=0)
		return;
	hintW=w;
	hintH=h;
	terrainHint.assign(elevations,elevations+w*h);
	}
