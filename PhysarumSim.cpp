/***********************************************************************
PhysarumSim - see PhysarumSim.h. Pure CPU logic, no Vrui/OpenGL.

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

#include "PhysarumSim.h"

#include <algorithm>
#include <vector>
#include <cmath>
#include <cstdint>

namespace Physarum
{

std::vector<Node> capNodes(const std::vector<Node>& in,int maxCount)
	{
	if(maxCount<=0)
		return std::vector<Node>();

	std::vector<Node> sorted=in;
	std::sort(sorted.begin(),sorted.end(),[](const Node& a,const Node& b)
		{
		return a.strength>b.strength;
		});

	if(int(sorted.size())>maxCount)
		sorted.resize(std::size_t(maxCount));

	return sorted;
	}

bool isWalkable(float elevation,float waterDepth,double elevMin,double elevMax,double wetDepthThreshold)
	{
	if(double(elevation)<=elevMin||double(elevation)>=elevMax)
		return false;
	if(double(waterDepth)>=wetDepthThreshold)
		return false;
	return true;
	}

std::vector<Basin> findBasins(const float* elevation,int w,int h,float depthThreshold,int minCellCount)
	{
	std::vector<Basin> result;
	if(w<=0||h<=0)
		return result;

	std::vector<bool> visited(std::size_t(w)*std::size_t(h),false);
	std::vector<int> stackX,stackY;

	for(int y0=0;y0<h;++y0)
		for(int x0=0;x0<w;++x0)
			{
			std::size_t idx0=std::size_t(y0)*std::size_t(w)+std::size_t(x0);
			if(visited[idx0]||elevation[idx0]>=depthThreshold)
				continue;

			/* Flood-fill this component (4-connected): */
			stackX.clear();
			stackY.clear();
			stackX.push_back(x0);
			stackY.push_back(y0);
			visited[idx0]=true;

			double sumX=0.0,sumY=0.0;
			float minElev=elevation[idx0];
			int count=0;

			while(!stackX.empty())
				{
				int x=stackX.back(); stackX.pop_back();
				int y=stackY.back(); stackY.pop_back();
				std::size_t idx=std::size_t(y)*std::size_t(w)+std::size_t(x);

				sumX+=double(x);
				sumY+=double(y);
				if(elevation[idx]<minElev)
					minElev=elevation[idx];
				++count;

				const int dx[4]={1,-1,0,0};
				const int dy[4]={0,0,1,-1};
				for(int d=0;d<4;++d)
					{
					int nx=x+dx[d],ny=y+dy[d];
					if(nx<0||nx>=w||ny<0||ny>=h)
						continue;
					std::size_t nidx=std::size_t(ny)*std::size_t(w)+std::size_t(nx);
					if(visited[nidx]||elevation[nidx]>=depthThreshold)
						continue;
					visited[nidx]=true;
					stackX.push_back(nx);
					stackY.push_back(ny);
					}
				}

			if(count>=minCellCount)
				{
				Basin b;
				b.centroid=Vec2{sumX/double(count),sumY/double(count)};
				b.depth=double(depthThreshold)-double(minElev);
				b.cellCount=count;
				result.push_back(b);
				}
			}

	return result;
	}

void diffuseAndDecay(float* density,float* scratch,int w,int h,double diffusePerSecond,double decayPerSecond,double dt)
	{
	if(w<=0||h<=0)
		return;

	float blend=float(std::min(std::max(diffusePerSecond*dt,0.0),1.0));
	float decayFactor=float(std::max(1.0-decayPerSecond*dt,0.0));

	std::copy(density,density+std::size_t(w)*std::size_t(h),scratch);
	const float* src=scratch;

	for(int y=0;y<h;++y)
		for(int x=0;x<w;++x)
			{
			std::size_t idx=std::size_t(y)*std::size_t(w)+std::size_t(x);
			float s=src[idx],sum=0.0f;
			int n=0;
			if(x>0)   { sum+=src[idx-1]; ++n; }
			if(x<w-1) { sum+=src[idx+1]; ++n; }
			if(y>0)   { sum+=src[idx-std::size_t(w)]; ++n; }
			if(y<h-1) { sum+=src[idx+std::size_t(w)]; ++n; }
			float neighborAvg=n>0?sum/float(n):s; // n==0 only on a 1x1 grid
			density[idx]=(s+(neighborAvg-s)*blend)*decayFactor;
			}
	}

static inline float agedValue(float age,float density,double settledThreshold,double growPerSecond,double decayPerSecond,double dt) // One cell of updateAge(); shared with Sim::step's fused age/mask pass
	{
	double a=double(age)+(double(density)>=settledThreshold?growPerSecond*dt:-decayPerSecond*dt);
	return float(std::min(std::max(a,0.0),1.0));
	}

void updateAge(float* age,const float* density,int w,int h,double settledThreshold,double growPerSecond,double decayPerSecond,double dt)
	{
	if(w<=0||h<=0)
		return;

	for(std::size_t idx=0;idx<std::size_t(w)*std::size_t(h);++idx)
		age[idx]=agedValue(age[idx],density[idx],settledThreshold,growPerSecond,decayPerSecond,dt);
	}

double steerHeading(double centerSense,double leftSense,double rightSense,double currentHeading,double turnRatePerSecond,double dt)
	{
	double turn=turnRatePerSecond*dt;

	if(centerSense>=leftSense&&centerSense>=rightSense)
		return currentHeading; // Straight ahead is at least as good as either side

	if(leftSense>rightSense)
		return currentHeading-turn; // Left strictly better -> turn left
	else
		return currentHeading+turn; // Right strictly better, or an exact tie -> turn right (tie-break)
	}

Sim::Sim(const Config& cfg)
	:config(cfg),
	 density(std::size_t(cfg.width)*std::size_t(cfg.height),0.0f),
	 age(std::size_t(cfg.width)*std::size_t(cfg.height),0.0f),
	 diffuseScratch(std::size_t(cfg.width)*std::size_t(cfg.height),0.0f),
	 walkableMask(std::size_t(cfg.width)*std::size_t(cfg.height),1),
	 maskValid(false),
	 agentPos(cfg.numAgents),
	 agentHeading(cfg.numAgents),
	 attraction(std::size_t(cfg.width)*std::size_t(cfg.height),0.0f),
	 rngState(cfg.rngSeed!=0?cfg.rngSeed:1),
	 simTime(0.0),lastNodeChangeTime(0.0)
	{
	for(unsigned int i=0;i<cfg.numAgents;++i)
		{
		agentPos[i]=Vec2{nextRandom()*double(cfg.width),nextRandom()*double(cfg.height)};
		agentHeading[i]=nextRandom()*2.0*M_PI;
		}
	}

double Sim::nextRandom(void)
	{
	/* xorshift64: deterministic, no <random> dependency, good enough for
	   agent scatter/jitter (not cryptographic). */
	rngState^=rngState<<13;
	rngState^=rngState>>7;
	rngState^=rngState<<17;
	return double(rngState>>11)*(1.0/9007199254740992.0); // 2^53, -> [0,1)
	}

float Sim::sampleElevation(const float* elevation,int elevW,int elevH,double x,double y) const
	{
	/* Elevation is vertex-centered ((width-1) x (height-1) relative to the
	   density/age cell-centered grid); average the 4 surrounding vertices,
	   matching ReactionUpdateShader.fs's bathymetry sampling convention. */
	int ix=int(x),iy=int(y);
	if(ix<0)ix=0; else if(ix>=elevW)ix=elevW-1;   // clamp: off-grid sensor probes must not index out of bounds
	if(iy<0)iy=0; else if(iy>=elevH)iy=elevH-1;
	int x0=ix>0?ix-1:0, x1=ix;
	int y0=iy>0?iy-1:0, y1=iy;
	double sum=0.0;
	sum+=double(elevation[std::size_t(y0)*std::size_t(elevW)+std::size_t(x0)]);
	sum+=double(elevation[std::size_t(y0)*std::size_t(elevW)+std::size_t(x1)]);
	sum+=double(elevation[std::size_t(y1)*std::size_t(elevW)+std::size_t(x0)]);
	sum+=double(elevation[std::size_t(y1)*std::size_t(elevW)+std::size_t(x1)]);
	return float(sum*0.25);
	}

float Sim::sampleWater(const float* waterDepth,int waterW,int waterH,double x,double y) const
	{
	/* Water depth is cell-centered, same layout as density/age -> direct lookup. */
	int ix=x<0?0:(x>=double(waterW)?waterW-1:int(x));
	int iy=y<0?0:(y>=double(waterH)?waterH-1:int(y));
	return waterDepth[std::size_t(iy)*std::size_t(waterW)+std::size_t(ix)];
	}

float Sim::sampleReaction(const float* reactionSnapshot,int reactionW,int reactionH,double x,double y) const
	{
	if(reactionSnapshot==0||reactionW<=0||reactionH<=0)
		return 0.0f;

	int ix=x<0?0:(x>=double(config.width)?config.width-1:int(x));
	int iy=y<0?0:(y>=double(config.height)?config.height-1:int(y));
	int rx=int((double(ix)+0.5)*double(reactionW)/double(config.width));
	int ry=int((double(iy)+0.5)*double(reactionH)/double(config.height));
	if(rx<0)rx=0; else if(rx>=reactionW)rx=reactionW-1;
	if(ry<0)ry=0; else if(ry>=reactionH)ry=reactionH-1;
	return reactionSnapshot[std::size_t(ry)*std::size_t(reactionW)+std::size_t(rx)];
	}

static bool nodesEqual(const std::vector<Node>& a,const std::vector<Node>& b)
	{
	/* Compare by TOPOLOGY (count + position) only - deliberately NOT strength.
	   Node strength is water-amplified and re-fed every rescan (see Sandbox::frame's
	   basin re-scan), so it jitters continuously even over a perfectly static basin;
	   treating strength-only changes as "different" would defeat both the one-shot
	   bloom latch and the idle-breathing clock on every rescan. */
	if(a.size()!=b.size())
		return false;
	for(std::size_t i=0;i<a.size();++i)
		{
		if(std::fabs(a[i].pos.x-b[i].pos.x)>1e-9||std::fabs(a[i].pos.y-b[i].pos.y)>1e-9)
			return false;
		}
	return true;
	}

void Sim::setNodes(const std::vector<Node>& newNodes)
	{
	std::vector<Node> capped=capNodes(newNodes,config.maxNodes);

	/* Sort the capped (strongest-N) set by position so index order is stable
	   across rescans that land on the same position set, even if per-rescan
	   water-jittered strengths would otherwise reorder them: */
	std::sort(capped.begin(),capped.end(),[](const Node& a,const Node& b)
		{
		if(a.pos.y!=b.pos.y)
			return a.pos.y<b.pos.y;
		return a.pos.x<b.pos.x;
		});

	if(!nodesEqual(capped,nodes))
		{
		lastNodeChangeTime=simTime;
		nodeBloomed.assign(capped.size(),false); // only clear the per-node bloom latch when the node set truly changes
		}
	nodes=capped;

	/* Rebuild the attraction grid every call (strengths jitter even when the
	   topology is unchanged); step() then reads it per sensor instead of
	   summing over all nodes per agent per sensor. */
	std::fill(attraction.begin(),attraction.end(),0.0f);
	for(const Node& n:nodes)
		for(int y=0;y<config.height;++y)
			{
			float* row=&attraction[std::size_t(y)*std::size_t(config.width)];
			float dy=float(n.pos.y)-(float(y)+0.5f),strength=float(n.strength);
			for(int x=0;x<config.width;++x)
				{
				float dx=float(n.pos.x)-(float(x)+0.5f);
				row[x]+=strength/(1.0f+0.15f*std::sqrt(dx*dx+dy*dy)); // Long-range falloff so distant agents still feel a gradient toward the node
				}
			}
	}

void Sim::setLookParams(unsigned int numAgents,double sensorAngle,double sensorDist,
	double turnRatePerSecond,double speedPerSecond,double depositPerSecond,
	double decayPerSecond,double diffusePerSecond)
	{
	config.sensorAngle=sensorAngle; config.sensorDist=sensorDist;
	config.turnRatePerSecond=turnRatePerSecond; config.speedPerSecond=speedPerSecond;
	config.depositPerSecond=depositPerSecond; config.decayPerSecond=decayPerSecond;
	config.diffusePerSecond=diffusePerSecond;
	if(numAgents!=config.numAgents)
		{
		unsigned int old=config.numAgents;
		agentPos.resize(numAgents); agentHeading.resize(numAgents);
		for(unsigned int i=old;i<numAgents;++i)
			{
			agentPos[i]=Vec2{nextRandom()*double(config.width),nextRandom()*double(config.height)};
			agentHeading[i]=nextRandom()*2.0*M_PI;
			}
		config.numAgents=numAgents;
		}
	}

void Sim::step(double dt,const float* elevation,int elevW,int elevH,const float* waterDepth,int waterW,int waterH,bool terrainChanged,const float* crustBloom,double crustSuppress,const float* reactionSnapshot,int reactionW,int reactionH,double reactionSenseWeight)
	{
	double activeCrustSuppress=crustBloom!=0&&crustSuppress>0.0?crustSuppress:0.0;
	double ca=std::cos(config.sensorAngle),sa=std::sin(config.sensorAngle);

	for(unsigned int i=0;i<config.numAgents;++i)
		{
		Vec2& pos=agentPos[i];
		double& heading=agentHeading[i];

		/* If this agent is on an unwalkable cell (it may have spawned in deep
		   water / off a peak, since the constructor scatters without elevation
		   knowledge), relocate it and skip this tick — the network must never
		   deposit trail in blocked terrain. */
		float curElev=sampleElevation(elevation,elevW,elevH,pos.x,pos.y);
		float curWater=sampleWater(waterDepth,waterW,waterH,pos.x,pos.y);
		int cix=pos.x<0?0:(pos.x>=double(config.width)?config.width-1:int(pos.x));
		int ciy=pos.y<0?0:(pos.y>=double(config.height)?config.height-1:int(pos.y));
		std::size_t cidx=std::size_t(ciy)*std::size_t(config.width)+std::size_t(cix);
		double crustHere=crustBloom?double(crustBloom[cidx]):0.0;
		if(crustHere<0.0) crustHere=0.0;
		if(crustHere>1.0) crustHere=1.0;
		if(!isWalkable(curElev,curWater,config.elevMin,config.elevMax,config.wetDepthThreshold)||
		   (activeCrustSuppress>0.0&&crustHere>0.6))
			{
			pos=Vec2{nextRandom()*double(config.width),nextRandom()*double(config.height)};
			heading=nextRandom()*2.0*M_PI;
			continue;
			}

		/* Sense center/left/right: trail density (bilinear-free nearest lookup)
		   plus node attraction, minus an uphill-slope cost. */
		double hc=config.sensorDist*std::cos(heading),hs=config.sensorDist*std::sin(heading);
		double cx=pos.x+hc,cy=pos.y+hs;
		double lx=pos.x+hc*ca+hs*sa,ly=pos.y+hs*ca-hc*sa; // rotate by -sensorAngle
		double rx=pos.x+hc*ca-hs*sa,ry=pos.y+hs*ca+hc*sa; // rotate by +sensorAngle

		auto senseAt=[&](double sx,double sy)->double
			{
			int ix=sx<0?0:(sx>=double(config.width)?config.width-1:int(sx));
			int iy=sy<0?0:(sy>=double(config.height)?config.height-1:int(sy));
			std::size_t sidx=std::size_t(iy)*std::size_t(config.width)+std::size_t(ix);
			double trail=double(density[sidx]);
			double reaction=0.6*reactionSenseWeight*double(sampleReaction(reactionSnapshot,reactionW,reactionH,sx,sy));
			double thereElev=double(sampleElevation(elevation,elevW,elevH,sx,sy));
			double slopeCost=config.slopeCostWeight*std::max(0.0,thereElev-double(curElev));
			double crustThere=crustBloom?double(crustBloom[sidx]):0.0;
			if(crustThere<0.0) crustThere=0.0;
			if(crustThere>1.0) crustThere=1.0;
			/* Union of both coupling streams: reaction attraction (prey) and
			   crust-bloom avoidance, on top of trail/node/slope sensing. */
			return trail+double(attraction[sidx])+reaction-slopeCost-activeCrustSuppress*crustThere;
			};

		double centerSense=senseAt(cx,cy);
		double leftSense=senseAt(lx,ly);
		double rightSense=senseAt(rx,ry);

		heading=steerHeading(centerSense,leftSense,rightSense,heading,config.turnRatePerSecond,dt);
		heading+=(nextRandom()-0.5)*0.2*dt; // small jitter so agents don't lock into perfectly straight lines

		double moveDist=config.speedPerSecond*dt;
		double newX=pos.x+moveDist*std::cos(heading);
		double newY=pos.y+moveDist*std::sin(heading);

		float newElev=sampleElevation(elevation,elevW,elevH,newX,newY);
		float newWater=sampleWater(waterDepth,waterW,waterH,newX,newY);

		if(newX>=0.0&&newX<double(config.width)&&newY>=0.0&&newY<double(config.height)&&
		   isWalkable(newElev,newWater,config.elevMin,config.elevMax,config.wetDepthThreshold))
			{
			pos.x=newX;
			pos.y=newY;
			}
		else
			{
			/* Blocked: hold position, deflect heading along the boundary
			   rather than reversing (this is what produces the
			   shoreline/peak-hugging look). */
			heading+=M_PI*0.5*(nextRandom()<0.5?1.0:-1.0);
			}

		/* Deposit trail at the (possibly-unchanged) position: */
		int dix=pos.x<0?0:(pos.x>=double(config.width)?config.width-1:int(pos.x));
		int diy=pos.y<0?0:(pos.y>=double(config.height)?config.height-1:int(pos.y));
		std::size_t didx=std::size_t(diy)*std::size_t(config.width)+std::size_t(dix);
		double inhib=crustBloom?activeCrustSuppress*double(crustBloom[didx]):0.0;
		if(inhib<0.0) inhib=0.0;
		if(inhib>1.0) inhib=1.0;
		density[didx]=float(double(density[didx])+config.depositPerSecond*dt*(1.0-inhib));
		}

	diffuseAndDecay(&density[0],&diffuseScratch[0],config.width,config.height,config.diffusePerSecond,config.decayPerSecond,dt);

	/* Enforce the walkable band on the field itself: diffusion can bleed a
	   trace of density into blocked cells from walkable neighbours, but the
	   network must be strictly absent from deep water / peaks. The expensive
	   4-tap elevation/water sampling only needs to run when the terrain has
	   actually changed (or on the very first call) - the mask is cached and
	   reused every other frame; zeroing blocked cells from the mask is cheap
	   and still happens every frame, fused with the age update. */
	if(terrainChanged||!maskValid)
		{
		for(int y=0;y<config.height;++y)
			for(int x=0;x<config.width;++x)
				{
				float e=sampleElevation(elevation,elevW,elevH,double(x)+0.5,double(y)+0.5);
				float w=sampleWater(waterDepth,waterW,waterH,double(x)+0.5,double(y)+0.5);
				std::size_t idx=std::size_t(y)*std::size_t(config.width)+std::size_t(x);
				walkableMask[idx]=isWalkable(e,w,config.elevMin,config.elevMax,config.wetDepthThreshold)?1:0;
				}
		maskValid=true;
		}
	for(std::size_t idx=0;idx<density.size();++idx)
		{
		if(walkableMask[idx]==0)
			density[idx]=age[idx]=0.0f;
		else
			age[idx]=agedValue(age[idx],density[idx],config.settledThreshold,config.ageGrowPerSecond,config.ageDecayPerSecond,dt);
		}

	simTime+=dt;

	/* Bloom detection: reads density AFTER the walkable-band masking loop
	   above, so a node sitting in a blocked cell (density forced to 0) will
	   correctly never bloom. */
	for(std::size_t i=0;i<nodes.size();++i)
		{
		if(nodeBloomed[i])
			continue;
		int nx=int(nodes[i].pos.x+0.5);
		int ny=int(nodes[i].pos.y+0.5);
		nx=nx<0?0:(nx>=config.width?config.width-1:nx);
		ny=ny<0?0:(ny>=config.height?config.height-1:ny);
		if(double(density[std::size_t(ny)*std::size_t(config.width)+std::size_t(nx)])>=config.bloomThreshold)
			{
			BloomEvent b;
			b.pos=nodes[i].pos;
			b.startTime=simTime;
			blooms.push_back(b);
			nodeBloomed[i]=true;
			}
		}

	blooms.erase(std::remove_if(blooms.begin(),blooms.end(),[this](const BloomEvent& b){ return simTime-b.startTime>=config.bloomDuration; }),blooms.end());
	}

void Sim::clear(void)
	{
	std::fill(density.begin(),density.end(),0.0f);
	std::fill(age.begin(),age.end(),0.0f);
	maskValid=false; // Terrain-independent, but safe: force a mask rebuild on the next step()
	for(unsigned int i=0;i<config.numAgents;++i)
		{
		agentPos[i]=Vec2{nextRandom()*double(config.width),nextRandom()*double(config.height)};
		agentHeading[i]=nextRandom()*2.0*M_PI;
		}
	}

} // namespace Physarum
