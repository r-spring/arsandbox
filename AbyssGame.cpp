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
static const float KRAKEN_SPEED_DRIFT    = 0.75f; // nav-cells / s drift in LURK/REVEALED
static const float KRAKEN_WORM_AVOID_SPEED = 1.65f; // extra nav-cells / s when the RD worm gets close
static const float KRAKEN_CHASE_GLIDE_SPEED = KRAKEN_SPEED_DRIFT; // keep old calm squid drift speed
static const float KRAKEN_CHASE_PULSE_SPEED = KRAKEN_SPEED_DRIFT*2.0f; // 2x speed during prey-directed kicks
static const float KRAKEN_CHASE_PULSE_INTERVAL_MIN = 1.8f; // seconds between kicks
static const float KRAKEN_CHASE_PULSE_INTERVAL_MAX = 3.2f;
static const float KRAKEN_CHASE_PULSE_MIN_CM = 1.0f; // random kick distance in physical cm
static const float KRAKEN_CHASE_PULSE_MAX_CM = 2.5f;
static const float KRAKEN_EAT_RANGE   =3.5f;  // nav cells: tentacle-snatch reach for feeding on school fish
static const double SQUID_REGEN_INTERVAL = 90.0; // seconds per added squid
static const int   FISH_TARGET_COUNT     = 18;
static const float FISH_SPEED            = 1.15f; // nav-cells / s
static const float FISH_NEIGHBOR_RADIUS  = 7.0f;
static const float FISH_SEPARATION_RADIUS= 1.4f;
static const float FISH_SQUID_AVOID_RADIUS=7.0f;
static const float ENGAGE_RADIUS         = 4.0f;  // nav-cells; triggers ENGAGE from DESCEND
static const float FIGHT_RADIUS          = 2.0f;  // nav-cells; triggers FIGHT from ENGAGE
static const float FIGHT_DURATION_MIN    = 6.0f;  // seconds minimum fight lock
static const float FIGHT_DURATION_MAX    = 6.0f;  // fixed: last 3s are three swallow bites
static const float FIGHT_FLASH_FREQ      = 4.0f;  // Hz; fightFlash pulse frequency
static const float RESPAWN_DELAY         = 5.0f;  // seconds before loser respawns
static const float WANDER_TURN_INTERVAL  = 2.5f;  // seconds between wander direction changes
static const float WANDER_TURN_RANGE     = 0.8f;  // radians, half-range of random turn
static const float DIG_HINT_GLOW         = 0.7f;  // glow intensity when in DIG_HINT state
static const float REVEALED_GLOW         = 0.85f; // glow intensity when kraken is REVEALED
static const float FIGHT_GLOW            = 1.0f;  // glow during FIGHT
static const float WANDER_GLOW           = 0.4f;  // baseline glow when wandering (bright enough to read over water)
static const float DESCEND_GLOW          = 0.5f;  // glow when descending

/* ---- Deep-Hunt ecosystem ---- */
static const float WHALE_TELEGRAPH_DURATION = 1.5f; // seconds of surface spout before a dive
static const float SQUID_INK_DURATION       = 1.5f; // seconds the capture ink-puff lingers
static const float WHALE_MANUAL_SPEED       = 7.0f; // nav-cells/s while joystick-steered
static const float WHALE_MANUAL_HOLD        = 1.2f; // seconds of manual control per whaleControl command

/* Fight formula weights: */
static const float WHALE_BOTTLENECK_WEIGHT = 0.5f;  // contribution of channel bottleneck
static const float WHALE_DEPTH_WEIGHT      = 0.5f;  // contribution of descent depth drop
static const float KRAKEN_DEPTH_WEIGHT     = 0.6f;  // contribution of lair depth
static const float KRAKEN_ENCLOSURE_WEIGHT = 0.4f;  // contribution of lair enclosure
static const float FIGHT_RNG_SCALE         = 0.3f;  // max drama-RNG additive to loser score

/* Enclosure scan radius around kraken lair (nav cells): */
static const int   ENCLOSURE_RADIUS        = 3;

/* ---- Fight choreography (upgrade 1) ---- */
static const float FIGHT_ORBIT_RADIUS      = 1.5f;  // nav-cells; circling-duel orbit radius
static const float FIGHT_ORBIT_SPEED_MIN   = 1.2f;  // rad/s; orbital angular speed at fight start
static const float FIGHT_ORBIT_SPEED_MAX   = 4.5f;  // rad/s; orbital angular speed as timer runs out
static const float FIGHT_LUNGE_AMOUNT      = 1.1f;  // nav-cells; peak inward dash toward opponent
static const float FIGHT_LUNGE_WIDTH       = 0.14f; // fraction of duration each lunge envelope spans
/* Lunge trigger points, as fraction of fightTimer remaining (fight duration). */
static const float FIGHT_LUNGE_FRACS[3]    = {0.75f,0.45f,0.15f};
static const float FIGHT_FLASH_LUNGE_GAIN  = 0.6f;  // extra fightFlash added at a lunge peak
static const float FIGHT_FLASH_SHIMMER     = 0.35f; // low-level 4Hz shimmer amplitude between lunges
static const float FIGHT_BEAT_CLASH_END    = 0.20f; // phase split: orbiting telegraph -> bite
static const float FIGHT_BEAT_BITE_END     = 0.32f; // phase split: bite -> grapple
static const float FIGHT_BEAT_GRAPPLE_END  = 0.50f; // swallow starts halfway: 3 bites over 3s
static const float FIGHT_BITE_SNAP_FRAC    = 0.28f; // contact frame for hit-stop + shockwave
static const float FIGHT_HIT_STOP          = 0.15f; // seconds; freezes only the two combatants
static const float FIGHT_WHALE_MOUTH_DIST  = 1.15f; // nav cells in front of whale centre
static const float FIGHT_WHALE_MOUTH_SIDE  = -0.18f;// nav cells below jaw line in heading frame
static const float FIGHT_GRAPPLE_FLANK     = 0.42f; // squid hold distance from whale jaw side
static const float FIGHT_GRAPPLE_JAW_BACK  = 0.22f; // nav cells behind mouth while struggling
static const float FIGHT_SWALLOW_PULL_IN   = 0.85f; // nav cells from mouth back into throat
static const float FIGHT_STRUGGLE_WOBBLE   = 0.25f; // nav cells, grapple thrash amplitude

/* ---- Victory lap (upgrade 2) ---- */
static const float VICTORY_DURATION        = 2.5f;  // seconds of celebratory circling
static const float VICTORY_SPEED           = 4.5f;  // nav-cells/s during the victory lap
static const float VICTORY_TURN_RATE       = 4.0f;  // rad/s heading spin (tight circle)
static const float VICTORY_GLOW            = 0.95f; // elevated glow during the victory lap

/* ---- Idle micro-behaviour (upgrade 3) ---- */
static const float WHALE_SLAP_INTERVAL_MIN = 6.0f;  // seconds; min gap between whale tail slaps
static const float WHALE_SLAP_INTERVAL_MAX =12.0f;  // seconds; max gap between whale tail slaps
static const float WHALE_SLAP_DURATION     = 1.2f;  // seconds; length of a tail-slap + yawn display
static const float WHALE_SLAP_GLOW_PEAK    = 0.6f;  // peak glow blip during a tail slap
static const float WHALE_SLAP_ANIM_SURGE   = 6.0f;  // extra animPhase advance rate during a slap
static const float KRAKEN_FLARE_INTERVAL_MIN=8.0f;  // seconds; min gap between tentacle flares
static const float KRAKEN_FLARE_INTERVAL_MAX=15.0f; // seconds; max gap between tentacle flares
static const float KRAKEN_FLARE_DURATION   = 0.8f;  // seconds; length of a tentacle-flare event
static const float KRAKEN_FLARE_GLOW_PEAK  = 0.8f;  // peak glow during a tentacle flare
static const float KRAKEN_FLARE_GLOW_BASE  = 0.45f; // baseline lurk glow (bright enough the squid school reads clearly in the deep)

/* ---- Dig-hint nose bump (upgrade 4) ---- */
static const float DIG_BUMP_PERIOD         = 2.0f;  // seconds per nudge-and-recoil cycle
static const float DIG_BUMP_AMOUNT         = 1.0f;  // nav-cells; peak nudge toward the gap

/* Shared pi constants (file scope; the per-function TWO_PI locals below
   pre-date this and are left untouched to keep diffs local). */
static const float ABYSS_PI     = 3.14159265358979f;
static const float ABYSS_TWO_PI = 6.28318530717959f;

/***************************
Methods of class AbyssGame:
***************************/

AbyssGame::AbyssGame(unsigned int randomSeed)
	:numWhales(1),numKrakens(0),
	 squidDepthThreshold(-12.0f),cellsPerSquid(24),maxSquids(6),targetSquids(0),
	 terrainCellAreaCm2(0.0f),squidAreaPerSquidCm2(3.0f),squidRegenTimer(SQUID_REGEN_INTERVAL),
	 huntIntervalMin(120.0f),huntIntervalMax(180.0f),
	 squidRespawnMin(90.0f),squidRespawnMax(90.0f),
	 huntEscapeChance(0.0f),
	 manualTimer(0.0),manualDirX(0.0f),manualDirY(0.0f),
	 rng(randomSeed),
	 hintW(0),hintH(0),
	 pendingPing(false),pingX_(0.0f),pingY_(0.0f),
	 navDirty(true),spawnsValid(false)
	{
	}

void AbyssGame::setCounts(int newNumWhales,int newNumKrakens)
	{
	if(newNumWhales<0)  newNumWhales=0;
	if(newNumWhales>1)  newNumWhales=1; // exactly one whale (user spec 2026-07-14)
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

int AbyssGame::getNumWhales(void) const
	{
	return numWhales;
	}

/* ---------------------------------------------------------------
   Spawn helpers
   --------------------------------------------------------------- */


/* Pick the most open swim direction near the current heading: probes candidate
   rays with NavField::rayClearance and scores openness minus turn cost. Used by
   the whale's wander steering to slide along shallow walls instead of bouncing
   randomly (which pinned it against high terrain). */
static float steerBestClearance(const NavField& navField,float x,float y,float heading,bool allowReverse)
	{
	static const float offsets[]={0.0f,0.5f,-0.5f,1.05f,-1.05f,1.75f,-1.75f,3.14159265f};
	const float LOOKAHEAD=14.0f;
	float bestAngle=heading+3.14159265f;
	float bestScore=-1.0f;
	int n=allowReverse?8:7;
	for(int ci=0;ci<n;++ci)
		{
		float a=heading+offsets[ci];
		float cl=navField.rayClearance(x,y,std::cos(a),std::sin(a),LOOKAHEAD);
		float score=cl-std::fabs(offsets[ci])*1.5f;
		if(score>bestScore)
			{
			bestScore=score;
			bestAngle=a;
			}
		}
	return bestAngle;
	}

bool AbyssGame::findShallowSpawn(NavField& navField,float& outX,float& outY)
	{
	int w=navField.getWidth();
	int h=navField.getHeight();
	if(w<=0||h<=0)
		return false;

	/* Strategy 1: terrain hint present — pick a shallow (near-sea-level)
	   navigable cell that is as INTERIOR as possible (farthest from the grid
	   perimeter / walls), so the whale appears in open water in the middle of
	   the basin rather than at whatever single shallowest cell happens to sit
	   against a wall foot. (Distance-to-centre is wrong here: the centre may be
	   an island, with the water in a ring around it.) */
	if(!terrainHint.empty()&&hintW>0&&hintH>0)
		{
		float scaleX=static_cast<float>(hintW)/static_cast<float>(w);
		float scaleY=static_cast<float>(hintH)/static_cast<float>(h);
		/* Pass 1: shallowest navigable elevation anywhere. */
		float bestElev=-std::numeric_limits<float>::max();
		for(int ny=0;ny<h;++ny)
			for(int nx=0;nx<w;++nx)
				{
				if(!navField.isNavigable(static_cast<float>(nx),static_cast<float>(ny)))
					continue;
				int hx=static_cast<int>(nx*scaleX); if(hx>=hintW) hx=hintW-1;
				int hy=static_cast<int>(ny*scaleY); if(hy>=hintH) hy=hintH-1;
				float elev=terrainHint[hy*hintW+hx];
				if(elev>bestElev) bestElev=elev;
				}
		if(bestElev>-std::numeric_limits<float>::max())
			{
			/* Pass 2: among cells within `band` cm of the shallowest, take the
			   MOST INTERIOR one (largest distance to the nearest grid edge). */
			const float band=3.0f;
			int bestX=-1,bestY=-1,bestEdge=-1;
			for(int ny=0;ny<h;++ny)
				for(int nx=0;nx<w;++nx)
					{
					if(!navField.isNavigable(static_cast<float>(nx),static_cast<float>(ny)))
						continue;
					int hx=static_cast<int>(nx*scaleX); if(hx>=hintW) hx=hintW-1;
					int hy=static_cast<int>(ny*scaleY); if(hy>=hintH) hy=hintH-1;
					if(terrainHint[hy*hintW+hx]<bestElev-band) continue;
					int e=std::min(std::min(nx,w-1-nx),std::min(ny,h-1-ny));
					if(e>bestEdge){bestEdge=e;bestX=nx;bestY=ny;}
					}
			if(bestX>=0)
				{
				outX=static_cast<float>(bestX);
				outY=static_cast<float>(bestY);
				return true;
				}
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

	/* Strategy 1: terrain hint. Collect EVERY navigable cell in the deep band
	   (elevation below the squid-depth threshold) and pick one at random, so the
	   school spreads across the whole basin instead of every squid stacking on
	   the single deepest cell (which piled the entire school onto one point).
	   Fall back to the lowest navigable cell if nothing clears the threshold. */
	if(!terrainHint.empty()&&hintW>0&&hintH>0)
		{
		float bestElev=std::numeric_limits<float>::max();
		int   bestX=-1,bestY=-1;
		float scaleX=static_cast<float>(hintW)/static_cast<float>(w);
		float scaleY=static_cast<float>(hintH)/static_cast<float>(h);
		std::vector<int> deep;
		deep.reserve(256);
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
				if(elev<squidDepthThreshold)
					deep.push_back(ny*w+nx);
				if(elev<bestElev)
					{
					bestElev=elev;
					bestX=nx;
					bestY=ny;
					}
				}
		if(!deep.empty())
			{
			/* Keep spawns INSIDE THE EDGES: restrict to deep cells at least
			   `margin` cells from the grid boundary (the walls), then pick one at
			   random so the school spreads across that interior deep water. Fall
			   back to all deep cells only if none clear the margin. */
			int margin=std::min(w,h)/5; // ~20% inset from every edge
			std::vector<int> inside;
			inside.reserve(deep.size());
			for(int idx:deep)
				{
				int nx=idx%w,ny=idx/w;
				int e=std::min(std::min(nx,w-1-nx),std::min(ny,h-1-ny));
				if(e>=margin) inside.push_back(idx);
				}
			std::vector<int>& pool=inside.empty()?deep:inside;
			std::uniform_int_distribution<int> pick(0,static_cast<int>(pool.size())-1);
			int cell=pool[pick(rng)];
			outX=static_cast<float>(cell%w);
			outY=static_cast<float>(cell/w);
			return true;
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
	c.scale   =1.7f; // blue whale: the largest creature
	c.glow    =WANDER_GLOW;
	c.fightFlash=0.0f;
	c.mouth   =0.0f;
	c.fightPhase=0.0f;
	c.ingest  =0.0f;
	c.grapple =0.0f;
	c.wormPressure=0.0f;
	c.animPhase =0.0f;

	CreaturePriv p;
	p.fightTimer   =0.0;
	p.fightDuration=0.0;
	p.respawnTimer =0.0;
	p.fightPartner =-1;
	p.stuckRefX=0.0f;
	p.stuckRefY=0.0f;
	p.stuckTimer=8.0;
	p.stuckStrikes=0;
	p.eatTimer=15.0+double(std::rand()%20);
	p.strikeTimer=0.0;
	p.hintX=0.0f;
	p.hintY=0.0f;
	p.orbitCx=0.0f;
	p.orbitCy=0.0f;
	p.orbitAngle=0.0f;
	p.victoryTimer=0.0;
	p.microActive =0.0;
	p.bumpPhase   =0.0f;

	std::uniform_real_distribution<float> angleDist(0.0f,
	    2.0f*3.14159265358979f);
	c.heading=angleDist(rng);

	std::uniform_real_distribution<float> turnDist(-WANDER_TURN_RANGE,
	    WANDER_TURN_RANGE);
	p.wanderAngle=c.heading+turnDist(rng);
	std::uniform_real_distribution<double> timerDist(0.5,WANDER_TURN_INTERVAL);
	p.wanderTimer=timerDist(rng);

	/* Seed the first tail-slap countdown. */
	std::uniform_real_distribution<double> slapDist(WHALE_SLAP_INTERVAL_MIN,
	    WHALE_SLAP_INTERVAL_MAX);
	p.microTimer=slapDist(rng);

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
	p.telegraphTimer=0.0;
	p.inkTimer     =0.0;
	p.holdTimer    =0.0;
	p.bitePingFired=false;
	p.wormCapture  =false;
	p.wormAvoidX=0.0f;
	p.wormAvoidY=0.0f;
	p.wormAvoidRadius=1.0f;
	p.wormAvoidStrength=0.0f;
	p.chasePulseTimer=0.0;
	p.chasePulseActive=0.0;
	p.chasePulseDistance=0.0f;
	p.chasePulseTravel=0.0f;
	p.chaseDirX=1.0f;
	p.chaseDirY=0.0f;
	std::uniform_real_distribution<double> firstHuntDist(20.0,45.0);
	p.huntTimer=firstHuntDist(rng); // first hunt fires sooner than the steady cadence

	if(index<static_cast<int>(creatures.size()))
		{ creatures[index]=c; priv[index]=p; }
	else
		{ creatures.push_back(c); priv.push_back(p); }
	}

void AbyssGame::initKraken(int index,NavField& navField)
	{
	Creature c;
	c.species=1;
	c.scale   =0.92f; // squid: 20% smaller than the old 1.15 — clearly smaller than the whale
	c.glow    =0.1f;
	c.fightFlash=0.0f;
	c.mouth   =0.0f;
	c.fightPhase=0.0f;
	c.ingest  =0.0f;
	c.grapple =0.0f;
	c.wormPressure=0.0f;
	c.animPhase =0.0f;

	CreaturePriv p;
	p.fightTimer   =0.0;
	p.fightDuration=0.0;
	p.respawnTimer =0.0;
	p.fightPartner =-1;
	p.stuckRefX=0.0f;
	p.stuckRefY=0.0f;
	p.stuckTimer=8.0;
	p.stuckStrikes=0;
	p.eatTimer=15.0+double(std::rand()%20);
	p.strikeTimer=0.0;
	p.hintX=0.0f;
	p.hintY=0.0f;
	p.orbitCx=0.0f;
	p.orbitCy=0.0f;
	p.orbitAngle=0.0f;
	p.victoryTimer=0.0;
	p.microActive =0.0;
	p.bumpPhase   =0.0f;

	std::uniform_real_distribution<float> angleDist(0.0f,
	    2.0f*3.14159265358979f);
	c.heading=angleDist(rng);
	p.wanderAngle=c.heading;
	std::uniform_real_distribution<double> timerDist(1.0,3.0);
	p.wanderTimer=timerDist(rng);

	/* Seed the first tentacle-flare countdown. */
	std::uniform_real_distribution<double> flareDist(KRAKEN_FLARE_INTERVAL_MIN,
	    KRAKEN_FLARE_INTERVAL_MAX);
	p.microTimer=flareDist(rng);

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
	p.telegraphTimer=0.0;
	p.inkTimer     =0.0;
	p.huntTimer    =0.0; // unused for squids
	p.holdTimer    =0.0;
	p.bitePingFired=false;
	p.wormCapture  =false;
	p.wormAvoidX=0.0f;
	p.wormAvoidY=0.0f;
	p.wormAvoidRadius=1.0f;
	p.wormAvoidStrength=0.0f;
	std::uniform_real_distribution<double> chaseDist(KRAKEN_CHASE_PULSE_INTERVAL_MIN,
	    KRAKEN_CHASE_PULSE_INTERVAL_MAX);
	p.chasePulseTimer=chaseDist(rng);
	p.chasePulseActive=0.0;
	p.chasePulseDistance=0.0f;
	p.chasePulseTravel=0.0f;
	p.chaseDirX=std::cos(c.heading);
	p.chaseDirY=std::sin(c.heading);

	if(index<static_cast<int>(creatures.size()))
		{ creatures[index]=c; priv[index]=p; }
	else
		{ creatures.push_back(c); priv.push_back(p); }
	}

void AbyssGame::initFish(int index,NavField& navField)
	{
	Fish f;
	float fx=static_cast<float>(navField.getWidth())*0.5f;
	float fy=static_cast<float>(navField.getHeight())*0.5f;
	findDeepSpawn(navField,fx,fy);

	std::uniform_real_distribution<float> jit(-8.0f,8.0f);
	for(int attempt=0;attempt<12;++attempt)
		{
		float tx=fx+jit(rng);
		float ty=fy+jit(rng);
		if(navField.isNavigable(tx,ty))
			{
			fx=tx;
			fy=ty;
			break;
			}
		}

	std::uniform_real_distribution<float> angleDist(0.0f,2.0f*3.14159265358979f);
	std::uniform_real_distribution<float> scaleDist(0.74f,1.08f);
	std::uniform_real_distribution<float> glowDist(0.55f,0.90f);
	float a=angleDist(rng);
	f.x=fx;
	f.y=fy;
	f.heading=a;
	f.animPhase=angleDist(rng);
	f.scale=scaleDist(rng);
	f.glow=glowDist(rng);

	FishPriv fp;
	fp.vx=std::cos(a)*FISH_SPEED;
	fp.vy=std::sin(a)*FISH_SPEED;

	if(index<static_cast<int>(fish.size()))
		{ fish[index]=f; fishPriv[index]=fp; }
	else
		{ fish.push_back(f); fishPriv.push_back(fp); }
	}

bool AbyssGame::nearestFish(float x,float y,float& outX,float& outY,float& outDist2) const
	{
	bool found=false;
	float best=std::numeric_limits<float>::max();
	for(std::vector<Fish>::const_iterator fIt=fish.begin();fIt!=fish.end();++fIt)
		{
		float dx=fIt->x-x;
		float dy=fIt->y-y;
		float d2=dx*dx+dy*dy;
		if(d2<best)
			{
			best=d2;
			outX=fIt->x;
			outY=fIt->y;
			found=true;
			}
		}
	outDist2=best;
	return found;
	}

int AbyssGame::nearestFishIndex(float x,float y,float& outDist2) const
	{
	int best=-1;
	float bestD2=std::numeric_limits<float>::max();
	for(int i=0;i<static_cast<int>(fish.size());++i)
		{
		float dx=fish[i].x-x;
		float dy=fish[i].y-y;
		float d2=dx*dx+dy*dy;
		if(d2<bestD2)
			{
			bestD2=d2;
			best=i;
			}
		}
	outDist2=bestD2;
	return best;
	}

void AbyssGame::eatFish(int index)
	{
	if(index<0||index>=static_cast<int>(fish.size()))
		return;
	fish.erase(fish.begin()+index);
	fishPriv.erase(fishPriv.begin()+index);
	/* updateFish() replenishes the school to FISH_TARGET_COUNT next tick,
	   spawning the replacement in fresh water — the school lives on. */
	}

void AbyssGame::updateFish(double dt,NavField& navField)
	{
	if(static_cast<int>(fish.size())<FISH_TARGET_COUNT)
		while(static_cast<int>(fish.size())<FISH_TARGET_COUNT)
			initFish(static_cast<int>(fish.size()),navField);
	else if(static_cast<int>(fish.size())>FISH_TARGET_COUNT)
		{
		fish.resize(FISH_TARGET_COUNT);
		fishPriv.resize(FISH_TARGET_COUNT);
		}

	for(int i=0;i<static_cast<int>(fish.size());++i)
		{
		Fish& f=fish[i];
		FishPriv& fp=fishPriv[i];
		float sepX=0.0f,sepY=0.0f,alignX=0.0f,alignY=0.0f,cohX=0.0f,cohY=0.0f;
		int neighbors=0;
		for(int j=0;j<static_cast<int>(fish.size());++j)
			{
			if(i==j) continue;
			const Fish& o=fish[j];
			float dx=o.x-f.x;
			float dy=o.y-f.y;
			float d2=dx*dx+dy*dy;
			if(d2<FISH_NEIGHBOR_RADIUS*FISH_NEIGHBOR_RADIUS)
				{
				++neighbors;
				alignX+=fishPriv[j].vx;
				alignY+=fishPriv[j].vy;
				cohX+=o.x;
				cohY+=o.y;
				if(d2<FISH_SEPARATION_RADIUS*FISH_SEPARATION_RADIUS&&d2>1.0e-4f)
					{
					float inv=1.0f/std::sqrt(d2);
					sepX-=dx*inv;
					sepY-=dy*inv;
					}
				}
			}

		float ax=0.0f,ay=0.0f;
		if(neighbors>0)
			{
			float invN=1.0f/static_cast<float>(neighbors);
			float al=std::sqrt(alignX*alignX+alignY*alignY);
			if(al>1.0e-4f)
				{
				ax+=(alignX/al*FISH_SPEED-fp.vx)*0.75f;
				ay+=(alignY/al*FISH_SPEED-fp.vy)*0.75f;
				}
			ax+=(cohX*invN-f.x)*0.08f;
			ay+=(cohY*invN-f.y)*0.08f;
			ax+=sepX*1.25f;
			ay+=sepY*1.25f;
			}

		for(int k=numWhales;k<numWhales+numKrakens&&k<static_cast<int>(creatures.size());++k)
			{
			if(creatures[k].state==KRAKEN_RESPAWN) continue;
			float dx=f.x-creatures[k].x;
			float dy=f.y-creatures[k].y;
			float d2=dx*dx+dy*dy;
			if(d2<FISH_SQUID_AVOID_RADIUS*FISH_SQUID_AVOID_RADIUS&&d2>1.0e-4f)
				{
				float d=std::sqrt(d2);
				float s=1.0f-d/FISH_SQUID_AVOID_RADIUS;
				ax+=dx/d*s*2.8f;
				ay+=dy/d*s*2.8f;
				}
			}

		fp.vx+=ax*static_cast<float>(dt);
		fp.vy+=ay*static_cast<float>(dt);
		float v=std::sqrt(fp.vx*fp.vx+fp.vy*fp.vy);
		if(v<0.15f)
			{
			std::uniform_real_distribution<float> angleDist(0.0f,2.0f*3.14159265358979f);
			float a=angleDist(rng);
			fp.vx=std::cos(a)*FISH_SPEED;
			fp.vy=std::sin(a)*FISH_SPEED;
			v=FISH_SPEED;
			}
		fp.vx=fp.vx/v*FISH_SPEED;
		fp.vy=fp.vy/v*FISH_SPEED;

		float nx=f.x+fp.vx*static_cast<float>(dt);
		float ny=f.y+fp.vy*static_cast<float>(dt);
		float maxX=static_cast<float>(navField.getWidth() -1);
		float maxY=static_cast<float>(navField.getHeight()-1);
		if(nx<0.0f) nx=0.0f;
		if(nx>maxX) nx=maxX;
		if(ny<0.0f) ny=0.0f;
		if(ny>maxY) ny=maxY;
		if(!navField.isNavigable(nx,ny))
			{
			fp.vx=-fp.vx;
			fp.vy=-fp.vy;
			nx=f.x+fp.vx*static_cast<float>(dt)*0.5f;
			ny=f.y+fp.vy*static_cast<float>(dt)*0.5f;
			if(nx<0.0f) nx=0.0f;
			if(nx>maxX) nx=maxX;
			if(ny<0.0f) ny=0.0f;
			if(ny>maxY) ny=maxY;
			if(!navField.isNavigable(nx,ny))
				findDeepSpawn(navField,nx,ny);
			}
		f.x=nx;
		f.y=ny;
		f.heading=std::atan2(fp.vy,fp.vx);
		f.animPhase+=static_cast<float>(dt)*(5.0f+3.0f*v/FISH_SPEED);
		}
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
	(void)navField;
	/* Emit a fallback sonar ping only if the bite-contact frame did not already
	   fire one. Normally the impact shockwave/RD wipe happens at jaw contact,
	   before the swallow visually finishes. */
	if(!priv[wIdx].bitePingFired)
		{
		pendingPing=true;
		pingX_=(creatures[wIdx].x+creatures[kIdx].x)*0.5f;
		pingY_=(creatures[wIdx].y+creatures[kIdx].y)*0.5f;
		}

	/* The blue whale ALWAYS wins (unless a rare escape is enabled): the squid is
	   caught, inks, and respawns after a couple of minutes; the whale returns to
	   the shallows and schedules its next hunt 2-3 min out. */
	std::uniform_real_distribution<float> escape(0.0f,1.0f);
	bool squidEscapes=(huntEscapeChance>0.0f)&&(escape(rng)<huntEscapeChance);
	if(!squidEscapes)
		{
		creatures[kIdx].state=KRAKEN_RESPAWN;
		creatures[kIdx].glow =0.0f;
		creatures[kIdx].fightPhase=0.0f;
		creatures[kIdx].ingest=0.0f;
		creatures[kIdx].grapple=0.0f;
		std::uniform_real_distribution<float> rsp(squidRespawnMin,squidRespawnMax);
		priv[kIdx].respawnTimer=rsp(rng);
		priv[kIdx].inkTimer=SQUID_INK_DURATION; // ink puff on capture (render hook)
		}
	else
		{
		/* Squid slips back into the deep; no capture this cycle. */
		creatures[kIdx].state=KRAKEN_LURK;
		creatures[kIdx].glow =0.1f;
		creatures[kIdx].fightPhase=0.0f;
		creatures[kIdx].ingest=0.0f;
		creatures[kIdx].grapple=0.0f;
		}
	creatures[kIdx].fightFlash=0.0f;
		priv[kIdx].fightPartner=-1;
		priv[kIdx].holdTimer=0.0;
		priv[kIdx].bitePingFired=false;
		priv[kIdx].wormCapture=false;

	creatures[wIdx].state=WHALE_WANDER;
	creatures[wIdx].glow =VICTORY_GLOW;
	creatures[wIdx].fightFlash=0.0f;
	creatures[wIdx].fightPhase=0.0f;
	creatures[wIdx].ingest=0.0f;
	creatures[wIdx].grapple=0.0f;
	priv[wIdx].fightPartner=-1;
	priv[wIdx].holdTimer=0.0;
	priv[wIdx].bitePingFired=false;
	priv[wIdx].wormCapture=false;
	priv[wIdx].victoryTimer=VICTORY_DURATION; // celebratory circle on the way up
	std::uniform_real_distribution<double> huntDist(huntIntervalMin,huntIntervalMax);
	priv[wIdx].huntTimer=huntDist(rng);
	priv[wIdx].telegraphTimer=0.0;
	}

/* ---------------------------------------------------------------
   Fight-choreography helpers (file-local; no heap, no state)
   --------------------------------------------------------------- */

namespace {

/* Bell-shaped 0..1 envelope centred on `center` with half-width `width`,
   evaluated at `t` (all in the same units, here fraction-of-duration). */
inline float lungeBell(float t,float center,float width)
	{
	if(width<=0.0f) return 0.0f;
	float u=(t-center)/width;
	return std::exp(-u*u);
	}

/* Combined lunge intensity 0..1 at fight-progress fraction `frac01`
   (0 at the start of the fight, 1 at resolution). Peaks near each entry of
   FIGHT_LUNGE_FRACS, which are expressed as fightTimer-remaining fractions
   (so remainingFrac = 1 - frac01). */
inline float lungeIntensity(float frac01)
	{
	float remaining=1.0f-frac01;
	float best=0.0f;
	for(int l=0;l<3;++l)
		{
		float b=lungeBell(remaining,FIGHT_LUNGE_FRACS[l],FIGHT_LUNGE_WIDTH);
		if(b>best) best=b;
		}
	return best;
	}

inline float clamp01(float x)
	{
	if(x<0.0f) return 0.0f;
	if(x>1.0f) return 1.0f;
	return x;
	}

inline float smooth01(float x)
	{
	x=clamp01(x);
	return x*x*(3.0f-2.0f*x);
	}

inline float easeInCubic(float x)
	{
	x=clamp01(x);
	return x*x*x;
	}

inline float easeOutCubic(float x)
	{
	x=1.0f-clamp01(x);
	return 1.0f-x*x*x;
	}

inline void clearFightVisuals(AbyssGame::Creature& c)
	{
	c.fightPhase=0.0f;
	c.ingest=0.0f;
	c.grapple=0.0f;
	}

inline void clampToNav(float& x,float& y,const NavField& navField)
	{
	float maxX=static_cast<float>(navField.getWidth() -1);
	float maxY=static_cast<float>(navField.getHeight()-1);
	if(x<0.0f) x=0.0f;
	if(x>maxX) x=maxX;
	if(y<0.0f) y=0.0f;
	if(y>maxY) y=maxY;
	}

inline void whaleMouthPoint(const AbyssGame::Creature& whale,float& mx,float& my)
	{
	float fwdX=std::cos(whale.heading);
	float fwdY=std::sin(whale.heading);
	float sideX=-fwdY;
	float sideY= fwdX;
	mx=whale.x+fwdX*FIGHT_WHALE_MOUTH_DIST+sideX*FIGHT_WHALE_MOUTH_SIDE;
	my=whale.y+fwdY*FIGHT_WHALE_MOUTH_DIST+sideY*FIGHT_WHALE_MOUTH_SIDE;
	}

} // anonymous namespace

/* ---------------------------------------------------------------
   Circling-duel orbit + lunge motion (shared by both combatants)
   --------------------------------------------------------------- */

void AbyssGame::stepFightOrbit(int i,double dt,NavField& navField)
	{
	Creature&     c=creatures[i];
	CreaturePriv& p=priv[i];

	/* Fight progress in [0,1]: 0 at fight start, 1 at resolution. Guard
	   against a zero/garbage duration (shouldn't happen, but keep robust). */
	float frac01=0.0f;
	if(p.fightDuration>1.0e-4)
		{
		frac01=static_cast<float>(1.0-p.fightTimer/p.fightDuration);
		if(frac01<0.0f) frac01=0.0f;
		if(frac01>1.0f) frac01=1.0f;
		}
	c.fightPhase=frac01;
	c.ingest=0.0f;
	c.grapple=0.0f;

	/* Angular speed ramps up as the fight runs down (frac01 -> 1). The
	   later bite/grapple/swallow beats still use this as a moving base so
	   the pair does not look numerically pinned in place. */
	float omega=FIGHT_ORBIT_SPEED_MIN
	    +(FIGHT_ORBIT_SPEED_MAX-FIGHT_ORBIT_SPEED_MIN)*frac01;
	p.orbitAngle+=omega*static_cast<float>(dt)*(frac01<FIGHT_BEAT_CLASH_END?1.0f:0.35f);
	while(p.orbitAngle> ABYSS_PI) p.orbitAngle-=ABYSS_TWO_PI;
	while(p.orbitAngle<-ABYSS_PI) p.orbitAngle+=ABYSS_TWO_PI;

	/* Lunge pulls the combatant inward toward the opponent (shrinks radius). */
	float lunge=lungeIntensity(frac01);
	float radius=FIGHT_ORBIT_RADIUS-FIGHT_LUNGE_AMOUNT*lunge;
	if(radius<0.0f) radius=0.0f;

	float ca=std::cos(p.orbitAngle);
	float sa=std::sin(p.orbitAngle);
	float orbitX=p.orbitCx+radius*ca;
	float orbitY=p.orbitCy+radius*sa;
	clampToNav(orbitX,orbitY,navField);

	int partner=p.fightPartner;
	Creature* other=(partner>=0&&partner<static_cast<int>(creatures.size()))?&creatures[partner]:0;
	Creature* whale=(c.species==0)?&c:(other!=0&&other->species==0?other:0);
	Creature* squid=(c.species==1)?&c:(other!=0&&other->species==1?other:0);

	if(other==0||whale==0||squid==0)
		{
		c.x=orbitX;
		c.y=orbitY;
		c.heading=std::atan2(sa,ca)+0.5f*ABYSS_PI;
		c.fightFlash=0.0f;
		return;
		}

	/* fightFlash: low-level 4 Hz shimmer between lunges, spiking at each lunge. */
	float phase=static_cast<float>(p.fightTimer*FIGHT_FLASH_FREQ);
	float shimmer=0.5f+FIGHT_FLASH_SHIMMER*std::sin(phase*ABYSS_TWO_PI)-FIGHT_FLASH_SHIMMER;
	float flash=shimmer+FIGHT_FLASH_LUNGE_GAIN*lunge;
	if(flash<0.0f) flash=0.0f;
	if(flash>1.0f) flash=1.0f;

	/* CLASH: the old circling duel, with a wider whale gape as telegraph. */
	if(frac01<FIGHT_BEAT_CLASH_END)
		{
		c.x=orbitX;
		c.y=orbitY;
		c.heading=std::atan2(sa,ca)+0.5f*ABYSS_PI;
		c.fightFlash=flash;
		if(c.species==0)
			c.mouth=0.78f+0.20f*std::sin(frac01*ABYSS_TWO_PI*2.0f);
		}
	else if(frac01<FIGHT_BEAT_BITE_END)
		{
		/* BITE: whale snaps shut while the squid is pulled to the jaw. */
		float biteT=(frac01-FIGHT_BEAT_CLASH_END)/(FIGHT_BEAT_BITE_END-FIGHT_BEAT_CLASH_END);
		biteT=clamp01(biteT);
		float snapFlash=std::exp(-std::pow((frac01-FIGHT_BITE_SNAP_FRAC)/0.035f,2.0f));
		c.fightFlash=std::min(1.0f,flash*0.55f+snapFlash);

		if(c.species==0)
			{
			float dx=other->x-c.x;
			float dy=other->y-c.y;
			float d=std::sqrt(dx*dx+dy*dy);
			if(d>1.0e-4f)
				{
				c.heading=std::atan2(dy,dx);
				float biteLunge=0.55f*easeInCubic(biteT);
				c.x=orbitX+dx/d*biteLunge;
				c.y=orbitY+dy/d*biteLunge;
				clampToNav(c.x,c.y,navField);
				}
			else
				{
				c.x=orbitX;
				c.y=orbitY;
				}
			float closeT=smooth01((frac01-(FIGHT_BITE_SNAP_FRAC-0.035f))/0.09f);
			c.mouth=1.0f-closeT;

			if(!p.bitePingFired&&frac01>=FIGHT_BITE_SNAP_FRAC)
				{
				float mx,my;
				whaleMouthPoint(c,mx,my);
				clampToNav(mx,my,navField);
				pendingPing=true;
				pingX_=mx;
				pingY_=my;
				p.holdTimer=FIGHT_HIT_STOP;
				p.bitePingFired=true;
				if(partner>=0&&partner<static_cast<int>(priv.size()))
					{
					priv[partner].holdTimer=FIGHT_HIT_STOP;
					priv[partner].bitePingFired=true;
					creatures[partner].fightFlash=1.0f;
					}
				c.fightFlash=1.0f;
				}
			}
		else
			{
			float mx,my;
			whaleMouthPoint(*whale,mx,my);
			clampToNav(mx,my,navField);
			float pull=smooth01(biteT);
			c.x=orbitX+(mx-orbitX)*pull;
			c.y=orbitY+(my-orbitY)*pull;
			clampToNav(c.x,c.y,navField);
			float throatX=mx-std::cos(whale->heading)*FIGHT_SWALLOW_PULL_IN;
			float throatY=my-std::sin(whale->heading)*FIGHT_SWALLOW_PULL_IN;
			c.heading=std::atan2(throatY-c.y,throatX-c.x);
			c.glow=FIGHT_GLOW;
			}
		}
	else if(frac01<FIGHT_BEAT_GRAPPLE_END)
		{
		/* GRAPPLE: the squid fights back while held near the whale's jaw. */
		float gripT=(frac01-FIGHT_BEAT_BITE_END)/(FIGHT_BEAT_GRAPPLE_END-FIGHT_BEAT_BITE_END);
		gripT=smooth01(gripT);
		float wob=std::sin(static_cast<float>(p.fightTimer)*ABYSS_TWO_PI*6.0f);
		float fwdX=std::cos(whale->heading);
		float fwdY=std::sin(whale->heading);
		float sideX=-fwdY;
		float sideY= fwdX;
		float side=((squid->x-whale->x)*sideX+(squid->y-whale->y)*sideY)>=0.0f?1.0f:-1.0f;
		float mx,my;
		whaleMouthPoint(*whale,mx,my);
		clampToNav(mx,my,navField);
		float flankX=mx-fwdX*FIGHT_GRAPPLE_JAW_BACK+sideX*side*FIGHT_GRAPPLE_FLANK;
		float flankY=my-fwdY*FIGHT_GRAPPLE_JAW_BACK+sideY*side*FIGHT_GRAPPLE_FLANK;
		flankX+=fwdX*wob*FIGHT_STRUGGLE_WOBBLE*0.45f;
		flankY+=fwdY*std::cos(static_cast<float>(p.fightTimer)*ABYSS_TWO_PI*4.5f)*FIGHT_STRUGGLE_WOBBLE*0.45f;
		clampToNav(flankX,flankY,navField);

		if(c.species==0)
			{
			c.x=whale->x-sideX*side*wob*0.08f+fwdX*wob*0.04f;
			c.y=whale->y-sideY*side*wob*0.08f+fwdY*wob*0.04f;
			clampToNav(c.x,c.y,navField);
			c.mouth=0.18f+0.10f*(0.5f+0.5f*wob);
			c.fightFlash=std::min(1.0f,0.45f+0.45f*gripT+0.25f*std::fabs(wob));
			}
		else
			{
			c.x=flankX;
			c.y=flankY;
			float throatX=mx-fwdX*FIGHT_SWALLOW_PULL_IN;
			float throatY=my-fwdY*FIGHT_SWALLOW_PULL_IN;
			c.heading=std::atan2(throatY-c.y,throatX-c.x);
			c.grapple=gripT;
			c.fightFlash=std::min(1.0f,0.45f+0.55f*gripT);
			}
		}
	else
		{
		/* SWALLOW: three literal bites, one per second. The squid stays
		   anchored at the mouth and loses one third of its body per bite, so
		   the full body no longer overlays the whale while being eaten. */
		float swallowRaw=(frac01-FIGHT_BEAT_GRAPPLE_END)/(1.0f-FIGHT_BEAT_GRAPPLE_END);
		swallowRaw=clamp01(swallowRaw);
		float biteClock=swallowRaw*3.0f;
		if(biteClock>2.999f) biteClock=2.999f;
		float biteIndex=std::floor(biteClock);
		float biteFrac=biteClock-biteIndex;
		float biteClose=smooth01((biteFrac-0.48f)/0.32f);
		float bitePulse=std::exp(-std::pow((biteFrac-0.72f)/0.075f,2.0f));
		float eaten=(biteIndex+biteClose)/3.0f;
		if(swallowRaw>0.985f)
			eaten=1.0f;
		float mx,my;
		whaleMouthPoint(*whale,mx,my);
		clampToNav(mx,my,navField);
		float fwdX=std::cos(whale->heading);
		float fwdY=std::sin(whale->heading);
		float sideX=-fwdY;
		float sideY= fwdX;
		float side=((squid->x-whale->x)*sideX+(squid->y-whale->y)*sideY)>=0.0f?1.0f:-1.0f;
		float outside=0.56f*(1.0f-eaten);
		float jawX=mx-fwdX*(FIGHT_GRAPPLE_JAW_BACK+outside)+sideX*side*FIGHT_GRAPPLE_FLANK*0.45f*(1.0f-eaten);
		float jawY=my-fwdY*(FIGHT_GRAPPLE_JAW_BACK+outside)+sideY*side*FIGHT_GRAPPLE_FLANK*0.45f*(1.0f-eaten);
		float throatX=mx-fwdX*FIGHT_SWALLOW_PULL_IN;
		float throatY=my-fwdY*FIGHT_SWALLOW_PULL_IN;
		if(c.species==0)
			{
			c.mouth=0.08f+0.56f*(1.0f-biteClose);
			if(eaten>=0.999f)
				c.mouth=0.0f;
			c.fightFlash=std::min(1.0f,0.25f+0.75f*bitePulse);
			float dx=mx-c.x;
			float dy=my-c.y;
			if(dx*dx+dy*dy>1.0e-4f)
				c.heading=std::atan2(dy,dx);
			}
		else
			{
			float intoThroat=smooth01(eaten);
			c.x=jawX+(throatX-jawX)*intoThroat;
			c.y=jawY+(throatY-jawY)*intoThroat;
			clampToNav(c.x,c.y,navField);
			c.heading=std::atan2(throatY-c.y,throatX-c.x);
			c.grapple=1.0f-smooth01(swallowRaw/0.30f);
			c.ingest=swallowRaw;
			c.fightFlash=std::min(0.55f,0.10f+0.45f*bitePulse*(1.0f-eaten));
			c.glow=FIGHT_GLOW*(1.0f-0.85f*eaten);
			}
		}

	if(c.heading> ABYSS_PI) c.heading-=ABYSS_TWO_PI;
	if(c.heading<-ABYSS_PI) c.heading+=ABYSS_TWO_PI;
	if(!(c.species==1&&frac01>=FIGHT_BEAT_GRAPPLE_END))
		c.glow=FIGHT_GLOW;
	float animRate=static_cast<float>(WHALE_SPEED_ENGAGE)*(0.5f+lunge);
	if(c.species==1&&frac01>=FIGHT_BEAT_GRAPPLE_END)
		{
		float swallowRaw=(frac01-FIGHT_BEAT_GRAPPLE_END)/(1.0f-FIGHT_BEAT_GRAPPLE_END);
		swallowRaw=clamp01(swallowRaw);
		animRate*=0.08f+0.18f*(1.0f-swallowRaw);
		}
	c.animPhase+=animRate*static_cast<float>(dt);
	}

/* ---------------------------------------------------------------
   Per-creature update routines
   --------------------------------------------------------------- */

void AbyssGame::updateWhale(int i,double dt,NavField& navField)
	{
	Creature&     c=creatures[i];
	CreaturePriv& p=priv[i];

	static const float TWO_PI=6.28318530717959f;

	/* Jaw animation: pick a target opening from behaviour, then ease toward it.
	   The mouth gapes on a dive-hunt (attack run), snaps with the flash pulses
	   in a fight, and yawns along with the periodic tail-slap display — so the
	   teeth show "once in a while" and always when attacking a squid. */
	float mouthTarget=0.0f;
	switch(c.state)
		{
		case WHALE_DESCEND:
			mouthTarget=1.0f;
			break;
		case WHALE_ENGAGE:
			mouthTarget=0.5f;
			break;
		case WHALE_FIGHT:
			mouthTarget=0.4f+0.6f*c.fightFlash;
			break;
		case WHALE_WANDER:
			if(p.microActive>0.0)
				{
				/* Yawn with the tail slap: same triangular envelope. */
				float sprog=1.0f-static_cast<float>(p.microActive/WHALE_SLAP_DURATION);
				sprog=std::min(std::max(sprog,0.0f),1.0f);
				mouthTarget=1.0f-std::fabs(2.0f*sprog-1.0f);
				}
			break;
		default:
			break;
		}
	c.mouth+=(mouthTarget-c.mouth)*std::min(1.0f,static_cast<float>(dt)*8.0f);
	if(c.state!=WHALE_FIGHT)
		clearFightVisuals(c);

	/* Manual joystick control: while a recent whaleControl command keeps
	   manualTimer alive, the player steers the whale directly and the
	   autonomous state machine is suspended. Movement stays on navigable water
	   (the whale can't be driven onto land). */
	if(manualTimer>0.0)
		{
		float mag=std::sqrt(manualDirX*manualDirX+manualDirY*manualDirY);
		if(mag>0.02f)
			{
			float dirX=manualDirX,dirY=manualDirY;
			if(mag>1.0f){ dirX/=mag; dirY/=mag; mag=1.0f; }
			c.heading=std::atan2(dirY,dirX);
			float nx=c.x+dirX*WHALE_MANUAL_SPEED*static_cast<float>(dt);
			float ny=c.y+dirY*WHALE_MANUAL_SPEED*static_cast<float>(dt);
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
			c.animPhase+=WHALE_MANUAL_SPEED*mag*static_cast<float>(dt);
			}
		/* Keep a benign autonomous state to fall back into and show the whale is
		   under control (brighter glow). huntTimer is frozen here (this branch
		   returns before the WANDER hunt logic), so no dive fires mid-steer. */
		c.state =WHALE_WANDER;
		c.glow  =DESCEND_GLOW;
		c.fightFlash=0.0f;
		p.fightPartner=-1;
		return;
		}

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
				clearFightVisuals(c);
				p.fightPartner=-1;
				return;
				}

			if(p.holdTimer>0.0)
				{
				p.holdTimer-=dt;
				if(p.holdTimer<0.0)
					p.holdTimer=0.0;
				c.fightFlash=1.0f;
				return;
				}

			/* Whale owns the fight clock; the squid mirrors this timer in its
			   own FIGHT handler so the pair stays on the same beat. */
			p.fightTimer-=dt;
			priv[p.fightPartner].fightTimer=p.fightTimer;
			priv[p.fightPartner].fightDuration=p.fightDuration;
			stepFightOrbit(i,dt,navField);

			if(p.fightTimer<=0.0)
				resolveFight(i,p.fightPartner,navField);
			return;
			}

		case WHALE_WANDER:
			{
			/* Stranded self-heal: if the whale sits on a non-navigable cell (bad
			   startup placement, or the crowd buried its patch of sea), relocate
			   it to fresh shallow water rather than leaving it wandering
			   invisibly over dry sand. */
			if(!navField.isNavigable(c.x,c.y))
				{
				float rx,ry;
				if(findShallowSpawn(navField,rx,ry))
					{
					c.x=rx;
					c.y=ry;
					}
				}

			/* Stuck watchdog: every 5 s compare net movement to a small
			   threshold. One strike retargets at open water; three strikes in a
			   row relocate the whale (terrain may have boxed it in entirely). */
			p.stuckTimer-=dt;
			if(p.stuckTimer<=0.0)
				{
				float sdx=c.x-p.stuckRefX;
				float sdy=c.y-p.stuckRefY;
				if(sdx*sdx+sdy*sdy<2.5f*2.5f&&p.microActive<=0.0&&p.victoryTimer<=0.0)
					{
					++p.stuckStrikes;
					p.wanderAngle=steerBestClearance(navField,c.x,c.y,c.heading,true);
					p.wanderTimer=2.0;
					if(p.stuckStrikes>=3)
						{
						float rx=c.x,ry=c.y;
						if(findShallowSpawn(navField,rx,ry))
							{
							c.x=rx;
							c.y=ry;
							}
						p.stuckStrikes=0;
						}
					}
				else
					p.stuckStrikes=0;
				p.stuckRefX=c.x;
				p.stuckRefY=c.y;
				p.stuckTimer=5.0;
				}

			/* Victory lap (upgrade 2): a just-won whale circles tightly and
			   brightly for VICTORY_DURATION before resuming normal wandering.
			   This runs before the descend/engage checks so the celebration
			   isn't interrupted by an immediate new engagement. */
			if(p.victoryTimer>0.0)
				{
				p.victoryTimer-=dt;
				c.heading+=VICTORY_TURN_RATE*static_cast<float>(dt);
				while(c.heading> 3.14159265f) c.heading-=TWO_PI;
				while(c.heading<-3.14159265f) c.heading+=TWO_PI;
				float vspeed=VICTORY_SPEED;
				float vnx=c.x+std::cos(c.heading)*vspeed*static_cast<float>(dt);
				float vny=c.y+std::sin(c.heading)*vspeed*static_cast<float>(dt);
				float vmaxX=static_cast<float>(navField.getWidth() -1);
				float vmaxY=static_cast<float>(navField.getHeight()-1);
				if(vnx<0.0f) vnx=0.0f;
				if(vnx>vmaxX) vnx=vmaxX;
				if(vny<0.0f) vny=0.0f;
				if(vny>vmaxY) vny=vmaxY;
				/* Celebration relaxes navigability (like ENGAGE), still clamped. */
				c.x=vnx;
				c.y=vny;
				c.animPhase+=vspeed*static_cast<float>(dt);
				c.glow=VICTORY_GLOW;
				c.fightFlash=0.0f;
				return;
				}

			/* Hunt cadence: the whale patrols the surface and only dives every
			   2-3 min. When the hunt timer expires, if a squid is reachable it
			   telegraphs (a brief surface spout) then descends; if none is
			   reachable (walled off, or no squid exists) it aborts and retries
			   shortly (W3). */
			if(p.huntTimer>0.0)
				p.huntTimer-=dt;
			else
				{
				bool reachable=(navField.getDistance(c.x,c.y)>=0.0f);
				if(reachable)
					{
					if(p.telegraphTimer<=0.0)
						p.telegraphTimer=WHALE_TELEGRAPH_DURATION;
					p.telegraphTimer-=dt;
					/* Surface spout: hold position, bright blip + tail surge. */
					c.glow=WANDER_GLOW+(DESCEND_GLOW-WANDER_GLOW)*0.9f;
					c.animPhase+=WHALE_SLAP_ANIM_SURGE*static_cast<float>(dt);
					if(p.telegraphTimer<=0.0)
						{
						p.telegraphTimer=0.0;
						c.state=WHALE_DESCEND;
						c.glow =DESCEND_GLOW;
						}
					return;
					}
				else
					{
					/* Aborted hunt — retry after a short delay. */
					std::uniform_real_distribution<double> retry(10.0,20.0);
					p.huntTimer=retry(rng);
					p.telegraphTimer=0.0;
					}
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

			/* Idle micro-behaviour (upgrade 3): whale tail slap. Every
			   WHALE_SLAP_INTERVAL_{MIN,MAX} seconds the whale briefly pauses,
			   flicks its tail (animPhase surge) and blips its glow
			   0.2 -> 0.6 -> 0.2 over WHALE_SLAP_DURATION seconds. */
			if(p.microActive>0.0)
				{
				/* Progress 0..1 through the slap; triangular glow envelope. */
				float sprog=1.0f-static_cast<float>(p.microActive/WHALE_SLAP_DURATION);
				if(sprog<0.0f) sprog=0.0f;
				if(sprog>1.0f) sprog=1.0f;
				float tri=1.0f-std::fabs(2.0f*sprog-1.0f); // 0->1->0
				c.glow=WANDER_GLOW+(WHALE_SLAP_GLOW_PEAK-WANDER_GLOW)*tri;
				/* Tail flick: surge animPhase, hold position (the pause). */
				c.animPhase+=WHALE_SLAP_ANIM_SURGE*static_cast<float>(dt);
				p.microActive-=dt;
				if(p.microActive<=0.0)
					{
					p.microActive=0.0;
					std::uniform_real_distribution<double> slapDist(
					    WHALE_SLAP_INTERVAL_MIN,WHALE_SLAP_INTERVAL_MAX);
					p.microTimer=slapDist(rng);
					c.glow=WANDER_GLOW;
					}
				return;
				}
			p.microTimer-=dt;
			if(p.microTimer<=0.0)
				{
				p.microActive=WHALE_SLAP_DURATION;
				return;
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

			/* Wall look-ahead: when open water ahead is running out, retarget
			   the wander angle at the most open nearby ray before the whale
			   ever presses into the shallows. */
			if(navField.rayClearance(c.x,c.y,std::cos(c.heading),std::sin(c.heading),14.0f)<4.0f)
				{
				p.wanderAngle=steerBestClearance(navField,c.x,c.y,c.heading,false);
				if(p.wanderTimer<1.5) p.wanderTimer=1.5;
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
				/* Blocked by sand — swim toward the most open water (reverse
				   allowed) and commit to the new bearing for a moment: */
				p.wanderAngle=steerBestClearance(navField,c.x,c.y,c.heading,true);
				if(p.wanderTimer<2.0) p.wanderTimer=2.0;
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
				/* Target no longer reachable — the squid was caught/despawned or
				   the crowd walled off the deep. Abort the hunt, return to the
				   shallows, and retry shortly (W3). */
				c.state=WHALE_WANDER;
				c.glow =WANDER_GLOW;
				std::uniform_real_distribution<double> retry(10.0,20.0);
				p.huntTimer=retry(rng);
				p.telegraphTimer=0.0;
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

			/* Direction toward the gap (unit vector). */
			float dx=p.hintX-c.x;
			float dy=p.hintY-c.y;
			float d2=dx*dx+dy*dy;
			float ux=1.0f,uy=0.0f;
			if(d2>1.0e-6f)
				{
				float d=std::sqrt(d2);
				ux=dx/d;
				uy=dy/d;
				c.heading=std::atan2(dy,dx);
				}

			/* Nose bump (upgrade 4): oscillate ~DIG_BUMP_AMOUNT cells along the
			   gap direction with period DIG_BUMP_PERIOD, so the whale visibly
			   nudges toward the gap and recoils — 'trying to dig'. Drive it by
			   the phase derivative (velocity) so no anchor point is needed:
			   x(t)=A*sin(w t)  =>  dx/dt = A*w*cos(w t). */
			float omega=ABYSS_TWO_PI/DIG_BUMP_PERIOD;
			p.bumpPhase+=omega*static_cast<float>(dt);
			while(p.bumpPhase>ABYSS_TWO_PI) p.bumpPhase-=ABYSS_TWO_PI;
			float bumpVel=DIG_BUMP_AMOUNT*omega*std::cos(p.bumpPhase);
			float nx=c.x+ux*bumpVel*static_cast<float>(dt);
			float ny=c.y+uy*bumpVel*static_cast<float>(dt);
			/* Clamp to grid; the bump may cross the non-navigable gap edge like
			   a nose poking at sand, so navigability is relaxed here. */
			float maxX=static_cast<float>(navField.getWidth() -1);
			float maxY=static_cast<float>(navField.getHeight()-1);
			if(nx<0.0f) nx=0.0f;
			if(nx>maxX) nx=maxX;
			if(ny<0.0f) ny=0.0f;
			if(ny>maxY) ny=maxY;
			c.x=nx;
			c.y=ny;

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

			/* Opportunistic retarget: with several squids, the nav gradient can
			   deliver the whale to a DIFFERENT kraken than its original partner;
			   fight the one actually reached instead of hovering forever. */
			for(int k=numWhales;k<numWhales+numKrakens&&k<static_cast<int>(creatures.size());++k)
				{
				if(k==p.fightPartner||creatures[k].state==KRAKEN_RESPAWN||creatures[k].state==KRAKEN_FIGHT)
					continue;
				float rdx=creatures[k].x-c.x;
				float rdy=creatures[k].y-c.y;
				float pdx=creatures[p.fightPartner].x-c.x;
				float pdy=creatures[p.fightPartner].y-c.y;
				if(rdx*rdx+rdy*rdy<FIGHT_RADIUS*FIGHT_RADIUS&&rdx*rdx+rdy*rdy<pdx*pdx+pdy*pdy)
					{
					p.fightPartner=k;
					break;
					}
				}

			const Creature& target=creatures[p.fightPartner];
			float dx=target.x-c.x;
			float dy=target.y-c.y;
			float d2=dx*dx+dy*dy;

				if(d2<FIGHT_RADIUS*FIGHT_RADIUS)
					{
					/* Trigger FIGHT on both sides and set up the circling duel:
					   cache the shared orbit centre (their midpoint) and seed each
					   combatant's orbital phase from its bearing to that centre so
					   they start on opposite sides and bank around each other. When
					   the RD worm has already caught the squid, skip the duel beats
					   and enter at the swallow phase. */
					std::uniform_real_distribution<float> fightDurDist(
					    FIGHT_DURATION_MIN,FIGHT_DURATION_MAX);
					double dur=fightDurDist(rng);
					int k=p.fightPartner;
					bool wormCapture=p.wormCapture||priv[k].wormCapture;
					double startFrac=wormCapture?double(FIGHT_BEAT_GRAPPLE_END):0.0;
					double startTimer=dur*(1.0-startFrac);

					float cx=(c.x+creatures[k].x)*0.5f;
					float cy=(c.y+creatures[k].y)*0.5f;

					c.state=WHALE_FIGHT;
					c.glow =FIGHT_GLOW;
					p.fightTimer   =startTimer;
					p.fightDuration=dur;
					p.holdTimer    =0.0;
					p.bitePingFired=wormCapture;
					p.wormCapture  =false;
					p.orbitCx=cx;
					p.orbitCy=cy;
					p.orbitAngle=std::atan2(c.y-cy,c.x-cx);
					c.fightPhase=static_cast<float>(startFrac);
					c.ingest=0.0f;
					c.grapple=0.0f;

					creatures[k].state=KRAKEN_FIGHT;
					creatures[k].glow =FIGHT_GLOW;
					priv[k].fightTimer   =startTimer;
					priv[k].fightDuration=dur;
					priv[k].fightPartner =i;
					priv[k].holdTimer    =0.0;
					priv[k].bitePingFired=wormCapture;
					priv[k].wormCapture  =false;
					priv[k].orbitCx=cx;
					priv[k].orbitCy=cy;
					priv[k].orbitAngle=std::atan2(creatures[k].y-cy,creatures[k].x-cx);
					creatures[k].fightPhase=static_cast<float>(startFrac);
					creatures[k].ingest=0.0f;
					creatures[k].grapple=0.0f;
					return;
				}

			/* Close in — around terrain, not over it. Beyond lunge range the
			   whale follows the kraken flood-field gradient, which threads
			   through navigable water; each step is navigability-guarded, and
			   when pinched it slides along the most open bearing instead.
			   Only the final lunge keeps the old relaxed rule so fights can
			   still trigger against a kraken hugging a basin edge. */
			float d=std::sqrt(d2);
			if(d>0.0f)
				{
				float dirX=dx/d,dirY=dy/d;
				bool lunge=(d<=FIGHT_RADIUS*1.5f);
				float gx,gy;
				if(!lunge&&navField.getGradient(c.x,c.y,gx,gy))
					{
					/* Follow the flood gradient only while it agrees with the
					   bearing to OUR partner — the multi-source field otherwise
					   drags the whale to whichever kraken is nearest. */
					if(gx*dirX+gy*dirY>0.15f)
						{
						dirX=gx;
						dirY=gy;
						}
					}
				float speed=WHALE_SPEED_ENGAGE;
				float nx=c.x+dirX*speed*static_cast<float>(dt);
				float ny=c.y+dirY*speed*static_cast<float>(dt);
				if(lunge||navField.isNavigable(nx,ny)||!navField.isNavigable(c.x,c.y))
					{
					c.x=nx;
					c.y=ny;
					c.heading=std::atan2(dirY,dirX);
					}
				else
					{
					/* Blocked: slide along the most open bearing for now. */
					float a=steerBestClearance(navField,c.x,c.y,std::atan2(dirY,dirX),false);
					nx=c.x+std::cos(a)*speed*static_cast<float>(dt);
					ny=c.y+std::sin(a)*speed*static_cast<float>(dt);
					if(navField.isNavigable(nx,ny))
						{
						c.x=nx;
						c.y=ny;
						c.heading=a;
						}
					}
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
	if(c.state!=KRAKEN_FIGHT)
		clearFightVisuals(c);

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
			/* Guard against a vanished/invalid partner (e.g. after a layout
			   repartition or count change) exactly like the whale FIGHT guard;
			   without a valid whale to orbit, drop back to lurking. */
			if(p.fightPartner<0||p.fightPartner>=static_cast<int>(creatures.size())||
			   creatures[p.fightPartner].species!=0)
				{
				c.state=KRAKEN_LURK;
				c.glow =KRAKEN_FLARE_GLOW_BASE;
				c.fightFlash=0.0f;
				clearFightVisuals(c);
				p.fightPartner=-1;
				return;
				}

			if(p.holdTimer>0.0)
				{
				p.holdTimer-=dt;
				if(p.holdTimer<0.0)
					p.holdTimer=0.0;
				c.fightFlash=1.0f;
				return;
				}

			/* Mirror the whale's choreographed fight phase from the squid's
			   cached orbit phase. Fight resolution and clock decrement are
			   handled by the whale side to avoid double-calling. */
			stepFightOrbit(i,dt,navField);
			return;
			}

		case KRAKEN_LURK:
		case KRAKEN_REVEALED:
			{
			/* Stranded self-heal: if this squid sits on a non-navigable cell
			   (a bad startup placement, or a visitor piled sand on top of it),
			   slip away to fresh deep water instead of lurking invisibly on
			   land forever. */
				if(!navField.isNavigable(c.x,c.y))
					{
					float rx,ry;
					if(findDeepSpawn(navField,rx,ry))
					{
					c.x=rx;
					c.y=ry;
					navDirty=true;
						}
					}

				if(p.wormCapture)
					{
					c.state=KRAKEN_REVEALED;
					c.glow=REVEALED_GLOW;
					c.fightFlash=0.75f;
					c.animPhase+=KRAKEN_SPEED_DRIFT*0.15f*static_cast<float>(dt);
					return;
					}

				/* Victory lap (upgrade 2): a just-won kraken circles tightly and
				   brightly for VICTORY_DURATION before sinking back to lurking.
			   Runs before the reveal/drift logic so it isn't interrupted. */
			if(p.victoryTimer>0.0)
				{
				p.victoryTimer-=dt;
				c.heading+=VICTORY_TURN_RATE*static_cast<float>(dt);
				while(c.heading> 3.14159265f) c.heading-=TWO_PI;
				while(c.heading<-3.14159265f) c.heading+=TWO_PI;
				float vspeed=VICTORY_SPEED;
				float vnx=c.x+std::cos(c.heading)*vspeed*static_cast<float>(dt);
				float vny=c.y+std::sin(c.heading)*vspeed*static_cast<float>(dt);
				float vmaxX=static_cast<float>(navField.getWidth() -1);
				float vmaxY=static_cast<float>(navField.getHeight()-1);
				if(vnx<0.0f) vnx=0.0f;
				if(vnx>vmaxX) vnx=vmaxX;
				if(vny<0.0f) vny=0.0f;
				if(vny>vmaxY) vny=vmaxY;
				bool vmoved=(vnx!=c.x||vny!=c.y);
				c.x=vnx;
				c.y=vny;
				if(vmoved) navDirty=true; // kraken moved, nav needs recompute
				c.animPhase+=vspeed*static_cast<float>(dt);
				c.glow=VICTORY_GLOW;
				c.fightFlash=0.0f;
				return;
				}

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

			float targetGlow=(c.state==KRAKEN_REVEALED)?REVEALED_GLOW:KRAKEN_FLARE_GLOW_BASE;
			/* Smooth glow transition. */
			c.glow+=(targetGlow-c.glow)*static_cast<float>(dt)*2.0f;

			/* Tentacle feeding: the squid loosely shadows the schools via its
			   chase pulses below; when the snack timer expires and a fish is
			   within tentacle reach, it snatches and eats it (the school
			   replenishes elsewhere). strikeTimer drives Creature::grapple so
			   the renderer can play the tentacle-attack clip. */
			p.eatTimer-=dt;
			if(p.strikeTimer>0.0)
				{
				p.strikeTimer-=dt;
				if(p.strikeTimer<0.0) p.strikeTimer=0.0;
				c.grapple=static_cast<float>(p.strikeTimer/0.9);
				c.animPhase+=KRAKEN_SPEED_DRIFT*1.5f*static_cast<float>(dt);
				}
			if(p.eatTimer<=0.0)
				{
				float fd2;
				int fi=nearestFishIndex(c.x,c.y,fd2);
				if(fi>=0&&fd2<KRAKEN_EAT_RANGE*KRAKEN_EAT_RANGE)
					{
					eatFish(fi);
					p.strikeTimer=0.9;
					c.grapple=1.0f;
					std::uniform_real_distribution<double> eatDist(25.0,55.0);
					p.eatTimer=eatDist(rng);
					}
				}

			/* Idle micro-behaviour (upgrade 3): kraken tentacle flare. While
			   lurking (not revealed — a revealed kraken already glows bright),
			   every KRAKEN_FLARE_INTERVAL_{MIN,MAX} seconds the glow pulses
			   KRAKEN_FLARE_GLOW_BASE -> _PEAK -> _BASE over
			   KRAKEN_FLARE_DURATION seconds via a triangular envelope. */
			if(p.microActive>0.0)
				{
				float fprog=1.0f-static_cast<float>(p.microActive/KRAKEN_FLARE_DURATION);
				if(fprog<0.0f) fprog=0.0f;
				if(fprog>1.0f) fprog=1.0f;
				float tri=1.0f-std::fabs(2.0f*fprog-1.0f); // 0->1->0
				float flareGlow=KRAKEN_FLARE_GLOW_BASE
				    +(KRAKEN_FLARE_GLOW_PEAK-KRAKEN_FLARE_GLOW_BASE)*tri;
				/* Only let the flare brighten (never dim a revealed kraken). */
				if(flareGlow>c.glow) c.glow=flareGlow;
				p.microActive-=dt;
				if(p.microActive<=0.0)
					{
					p.microActive=0.0;
					std::uniform_real_distribution<double> flareDist(
					    KRAKEN_FLARE_INTERVAL_MIN,KRAKEN_FLARE_INTERVAL_MAX);
					p.microTimer=flareDist(rng);
					}
				}
			else
				{
				p.microTimer-=dt;
				if(p.microTimer<=0.0&&c.state==KRAKEN_LURK)
					p.microActive=KRAKEN_FLARE_DURATION;
				else if(p.microTimer<=0.0)
					{
					/* Revealed — postpone the flare briefly rather than firing
					   it while already bright. */
					std::uniform_real_distribution<double> flareDist(
					    KRAKEN_FLARE_INTERVAL_MIN,KRAKEN_FLARE_INTERVAL_MAX);
					p.microTimer=flareDist(rng);
					}
				}

			/* Prey pulse: pick the nearest fish only at the start of a kick,
			   then travel a random 1-2.5cm at 2x speed before gliding again. */
			if(p.chasePulseActive<=0.0)
				{
				p.chasePulseTimer-=dt;
				if(p.chasePulseTimer<=0.0)
					{
					float fx,fy,fd2;
					if(nearestFish(c.x,c.y,fx,fy,fd2))
						{
						float dx=fx-c.x;
						float dy=fy-c.y;
						float d=std::sqrt(dx*dx+dy*dy);
						if(d>1.0e-4f)
							{
							p.chaseDirX=dx/d;
							p.chaseDirY=dy/d;
							}
						}
					else
						{
						std::uniform_real_distribution<float> angleDist(0.0f,TWO_PI);
						float a=angleDist(rng);
						p.chaseDirX=std::cos(a);
						p.chaseDirY=std::sin(a);
						}
					float navCellAreaCm2=0.0f;
					if(terrainCellAreaCm2>0.0f&&hintW>0&&hintH>0&&navField.getWidth()>0&&navField.getHeight()>0)
						navCellAreaCm2=terrainCellAreaCm2*float(hintW*hintH)/float(navField.getWidth()*navField.getHeight());
					float navCellCm=navCellAreaCm2>1.0e-6f?std::sqrt(navCellAreaCm2):1.0f;
					std::uniform_real_distribution<float> pulseDist(KRAKEN_CHASE_PULSE_MIN_CM,KRAKEN_CHASE_PULSE_MAX_CM);
					p.chasePulseDistance=pulseDist(rng)/navCellCm;
					p.chasePulseTravel=0.0f;
					p.chasePulseActive=1.0;
					std::uniform_real_distribution<double> timerDist(KRAKEN_CHASE_PULSE_INTERVAL_MIN,
					    KRAKEN_CHASE_PULSE_INTERVAL_MAX);
					p.chasePulseTimer=timerDist(rng);
					}
				}

			float kick=p.chasePulseActive>0.0?1.0f:0.0f;
			float chaseAngle=std::atan2(p.chaseDirY,p.chaseDirX);
			float diff=chaseAngle-c.heading;
			while(diff> 3.14159265f) diff-=TWO_PI;
			while(diff<-3.14159265f) diff+=TWO_PI;
			c.heading+=(1.2f+4.2f*kick)*static_cast<float>(dt)*diff;

			/* Slight RD-worm avoidance: if the reaction runner gets close, the
			   squid turns away and kicks a little harder without becoming a
			   full-speed flee behavior. */
			float wormPressure=0.0f;
			if(p.wormAvoidStrength>0.001f)
				{
				float ax=c.x-p.wormAvoidX;
				float ay=c.y-p.wormAvoidY;
				float ad=std::sqrt(ax*ax+ay*ay);
				float radius=p.wormAvoidRadius>0.25f?p.wormAvoidRadius:0.25f;
				if(ad<radius)
					{
					float s=1.0f-ad/radius;
					s=s*s*(3.0f-2.0f*s);
					wormPressure=p.wormAvoidStrength*s;
					if(ad>1.0e-4f)
						{
						float avoidAngle=std::atan2(ay,ax);
						float avoidDiff=avoidAngle-c.heading;
						while(avoidDiff> 3.14159265f) avoidDiff-=TWO_PI;
						while(avoidDiff<-3.14159265f) avoidDiff+=TWO_PI;
						c.heading+=(1.8f+2.4f*wormPressure)*static_cast<float>(dt)*avoidDiff;
						}
					if(c.glow<KRAKEN_FLARE_GLOW_BASE+0.22f*wormPressure)
						c.glow=KRAKEN_FLARE_GLOW_BASE+0.22f*wormPressure;
					}
				}
			c.wormPressure=wormPressure>c.wormPressure?wormPressure:c.wormPressure;

			/* Glide between fish-directed kicks, with a modest worm-avoid boost. */
			float baseSpeed=kick>0.0f?KRAKEN_CHASE_PULSE_SPEED:KRAKEN_CHASE_GLIDE_SPEED;
			float speed=baseSpeed+KRAKEN_WORM_AVOID_SPEED*wormPressure;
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
			if(kick>0.0f)
				{
				p.chasePulseTravel+=baseSpeed*static_cast<float>(dt);
				if(p.chasePulseTravel>=p.chasePulseDistance)
					p.chasePulseActive=0.0;
				}
			c.animPhase+=speed*(1.0f+1.8f*wormPressure+1.4f*kick)*static_cast<float>(dt);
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
	fish.clear();
	fishPriv.clear();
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
			fish.clear();
			fishPriv.clear();
			}
		}

	/* Deep-Hunt: the squid school capacity is driven by how much deep water
	   exists. If the band shrinks, squids disappear immediately; if capacity
	   grows, one squid regenerates every 90 seconds until the cap is reached. */
	if(spawnsValid)
		{
		int desired=targetSquids;
		int cap=maxCreatures-numWhales;
		if(desired>cap) desired=cap;
		if(desired<0) desired=0;
		if(desired<numKrakens)
			{
			numKrakens=desired;
			squidRegenTimer=SQUID_REGEN_INTERVAL;
			}
		else if(desired>numKrakens)
			{
			squidRegenTimer-=timeStep;
			if(squidRegenTimer<=0.0)
				{
				++numKrakens;
				squidRegenTimer=SQUID_REGEN_INTERVAL;
				}
			}
		else
			squidRegenTimer=SQUID_REGEN_INTERVAL;
		}

	/* Populate/trim to the desired per-species counts. spawnWhale() can
	   grow numWhales while krakens already occupy the whales-first layout,
	   so count by species instead of trusting index ranges: */
	/* No usable terrain yet: DO NOT spawn or trim — any creature placed now
	   would land on phantom/incomplete terrain (the startup race that piled
	   the squid school onto a border corner). Existing creatures (from before
	   a mid-run terrain dropout) just idle in place with animation only: */
	if(!spawnsValid)
		{
		for(int i=0;i<static_cast<int>(creatures.size());++i)
			{
			Creature& c=creatures[i];
			c.state=(c.species==0)?int(WHALE_WANDER):int(KRAKEN_LURK);
			c.glow=(c.species==0)?WANDER_GLOW:0.1f;
			c.fightFlash=0.0f;
			clearFightVisuals(c);
			c.animPhase+=static_cast<float>(timeStep);
			priv[i].fightPartner=-1;
			priv[i].holdTimer=0.0;
			priv[i].bitePingFired=false;
			priv[i].wormCapture=false;
			}
		fish.clear();
		fishPriv.clear();
		pendingPing=false;
		return;
		}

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
			/* A reindexed creature must not carry a stale victory lap into its
			   new slot (it never actually won this frame). */
			priv[i].victoryTimer=0.0;
			if(c.state==WHALE_ENGAGE||c.state==WHALE_FIGHT)
				{
				c.state=WHALE_WANDER;
				c.glow =WANDER_GLOW;
				c.fightFlash=0.0f;
				clearFightVisuals(c);
				}
			else if(c.state==KRAKEN_FIGHT)
				{
				c.state=KRAKEN_LURK;
				c.glow =0.1f;
				c.fightFlash=0.0f;
				clearFightVisuals(c);
				}
				priv[i].holdTimer=0.0;
				priv[i].bitePingFired=false;
				priv[i].wormCapture=false;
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

	/* Manual-control hold decays each frame; when it reaches 0 the whale reverts
	   to autonomous behaviour (see updateWhale). */
	if(manualTimer>0.0)
		manualTimer-=timeStep;

	/* Update prey fish first so squid pulse decisions chase the current school. */
	updateFish(timeStep,navField);

	/* Update creatures. */
	pendingPing=false;
	for(int i=0;i<numWhales;++i)
		updateWhale(i,timeStep,navField);
	for(int i=numWhales;i<numWhales+numKrakens;++i)
		updateKraken(i,timeStep,navField);
	for(int i=numWhales;i<numWhales+numKrakens&&i<static_cast<int>(priv.size());++i)
		{
		priv[i].wormAvoidStrength*=0.84f;
		creatures[i].wormPressure*=0.88f;
		}
	}

int AbyssGame::getNumCreatures(void) const
	{
	return static_cast<int>(creatures.size());
	}

const AbyssGame::Creature& AbyssGame::getCreature(int index) const
	{
	return creatures[index];
	}

int AbyssGame::getNumFish(void) const
	{
	return static_cast<int>(fish.size());
	}

const AbyssGame::Fish& AbyssGame::getFish(int index) const
	{
	return fish[index];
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
	/* Hard cap: exactly ONE whale (user spec 2026-07-14, supersedes 2026-07-10 two-whale cap); over cap falls
	   through to the respawn-timer kick below. */
	if(numWhales<1&&total<maxCreatures)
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
	/* Kraken spawns are limited only by total creature capacity (fixes a
	   pre-existing copy-paste guard that gated krakens on the WHALE count): */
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

bool AbyssGame::triggerWormCapture(int squidIndex)
	{
	if(squidIndex<0||squidIndex>=static_cast<int>(creatures.size()))
		return false;
	if(creatures[squidIndex].species!=1||creatures[squidIndex].state==KRAKEN_RESPAWN||
	   creatures[squidIndex].state==KRAKEN_FIGHT)
		return false;
	if(priv[squidIndex].wormCapture)
		return false;

	int whaleIndex=-1;
	for(int i=0;i<numWhales&&i<static_cast<int>(creatures.size());++i)
		if(creatures[i].species==0&&creatures[i].state!=WHALE_FIGHT)
			{
			whaleIndex=i;
			break;
			}
	if(whaleIndex<0)
		return false;

	Creature& whale=creatures[whaleIndex];
	Creature& squid=creatures[squidIndex];
	CreaturePriv& wp=priv[whaleIndex];
	CreaturePriv& sp=priv[squidIndex];

	if(whale.state==WHALE_RESPAWN)
		{
		whale.x=wp.spawnX;
		whale.y=wp.spawnY;
		}

	float dx=squid.x-whale.x;
	float dy=squid.y-whale.y;
	if(dx*dx+dy*dy>1.0e-6f)
		whale.heading=std::atan2(dy,dx);

	whale.state=WHALE_ENGAGE;
	whale.glow =DESCEND_GLOW;
	whale.fightFlash=0.0f;
	clearFightVisuals(whale);
	wp.fightPartner=squidIndex;
	wp.wormCapture=true;
	wp.huntTimer=0.0;
	wp.telegraphTimer=0.0;
	wp.victoryTimer=0.0;
	wp.holdTimer=0.0;
	wp.bitePingFired=false;

	squid.state=KRAKEN_REVEALED;
	squid.glow =REVEALED_GLOW;
	squid.fightFlash=0.75f;
	clearFightVisuals(squid);
	sp.fightPartner=whaleIndex;
	sp.wormCapture=true;
	sp.holdTimer=0.0;
	sp.bitePingFired=false;
	return true;
	}

void AbyssGame::setKrakenWormPressure(int squidIndex,float x,float y,float radius,float strength)
	{
	if(squidIndex<0||squidIndex>=static_cast<int>(creatures.size()))
		return;
	if(creatures[squidIndex].species!=1)
		return;
	if(radius<0.25f)
		radius=0.25f;
	if(strength<0.0f)
		strength=0.0f;
	else if(strength>1.0f)
		strength=1.0f;
	CreaturePriv& p=priv[squidIndex];
	p.wormAvoidX=x;
	p.wormAvoidY=y;
	p.wormAvoidRadius=radius;
	p.wormAvoidStrength=strength;
	}

void AbyssGame::computeSquidTarget(void)
	{
	/* Count terrain-hint cells deeper than the threshold (deep water). The
	   school capacity is area-limited: at most one squid per configured cm^2
	   of the valid band, capped by maxSquids. If the band disappears, so do
	   the squid. */
	if(terrainHint.empty()||hintW<=0||hintH<=0)
		{ targetSquids=0; return; }
	int deepCells=0;
	for(int i=0;i<hintW*hintH;++i)
		if(terrainHint[i]<squidDepthThreshold)
			++deepCells;
	if(deepCells<=0)
		{ targetSquids=0; return; }
	int t=0;
	if(terrainCellAreaCm2>0.0f&&squidAreaPerSquidCm2>0.0f)
		t=static_cast<int>((float(deepCells)*terrainCellAreaCm2)/squidAreaPerSquidCm2);
	else
		{
		int cps=(cellsPerSquid>0)?cellsPerSquid:1;
		t=deepCells/cps;
		}
	if(t>maxSquids) t=maxSquids;
	int cap=maxCreatures-1; // reserve one slot for the whale
	if(t>cap) t=cap;
	if(t<0) t=0;
	targetSquids=t;
	}

void AbyssGame::setEcologyParams(float squidDepthThresholdCm,int cellsPerSquidCells,int maxSquidsCount,float squidAreaPerSquidCm2Cfg,
                                 float huntIntervalMinS,float huntIntervalMaxS,
                                 float squidRespawnMinS,float squidRespawnMaxS,
                                 float huntEscapeChanceProb)
	{
	squidDepthThreshold=squidDepthThresholdCm;
	if(cellsPerSquidCells>0) cellsPerSquid=cellsPerSquidCells;
	if(maxSquidsCount>0)     maxSquids=maxSquidsCount;
	if(maxSquids>maxCreatures-1) maxSquids=maxCreatures-1;
	if(squidAreaPerSquidCm2Cfg>0.0f) squidAreaPerSquidCm2=squidAreaPerSquidCm2Cfg;
	huntIntervalMin=huntIntervalMinS;
	huntIntervalMax=(huntIntervalMaxS>huntIntervalMinS)?huntIntervalMaxS:huntIntervalMinS;
	squidRespawnMin=squidRespawnMinS;
	squidRespawnMax=(squidRespawnMaxS>squidRespawnMinS)?squidRespawnMaxS:squidRespawnMinS;
	huntEscapeChance=huntEscapeChanceProb;
	computeSquidTarget();
	}

void AbyssGame::setWhaleControl(float dirX,float dirY)
	{
	/* Refresh the manual-control hold; the whale follows (dirX,dirY) until the
	   hold lapses (see update/updateWhale), then resumes autonomous behaviour. */
	manualDirX=dirX;
	manualDirY=dirY;
	manualTimer=WHALE_MANUAL_HOLD;
	}

void AbyssGame::setTerrainHint(const float* elevations,int w,int h,float cellAreaCm2)
	{
	if(!elevations||w<=0||h<=0)
		return;
	hintW=w;
	hintH=h;
	terrainCellAreaCm2=cellAreaCm2>0.0f?cellAreaCm2:0.0f;
	terrainHint.assign(elevations,elevations+w*h);
	computeSquidTarget();
	}
