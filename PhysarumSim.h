/***********************************************************************
PhysarumSim - Pure CPU logic for the Physarum living-network overlay. No
Vrui/OpenGL dependency (see tests/PhysarumSim_test.cpp / run_tests.sh).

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

#ifndef PHYSARUMSIM_INCLUDED
#define PHYSARUMSIM_INCLUDED

#include <vector>
#include <cstdint>

namespace Physarum
{

struct Vec2
	{
	double x,y;
	};

struct Node // A food/attractant source (a dug basin, optionally water-amplified)
	{
	Vec2 pos; // Grid cell-space position (0..width, 0..height)
	double strength; // Basin depth * (1 + waterAmplify * waterDepthAtCentroid)
	};

struct Config
	{
	int width,height; // Trail grid dimensions (cell-centered, matches the water grid)
	unsigned int numAgents; // Number of simulated agents
	double decayPerSecond; // Trail density decay rate: density *= max(0, 1 - decayPerSecond*dt)
	double diffusePerSecond; // Blend-toward-neighbor-average rate per second
	double depositPerSecond; // Trail density added per agent per second while moving
	double sensorAngle; // Radians, offset of the left/right sensors from heading
	double sensorDist; // Cells, distance of sensor probes ahead of the agent
	double turnRatePerSecond; // Max heading change per second (radians)
	double speedPerSecond; // Cells moved per second when unobstructed
	double slopeCostWeight; // Steering penalty scale for uphill slope
	double crustSuppress; // Default crust->slime suppression strength for callers that opt into coupling
	double elevMin,elevMax; // Walkable elevation band (world units, e.g. cm*sf)
	double wetDepthThreshold; // Water depth (world units) at/above which a cell is blocked
	double ageGrowPerSecond; // Age channel growth rate while density stays above settledThreshold
	double ageDecayPerSecond; // Age channel decay rate once density drops back down
	double settledThreshold; // Density level above which a cell counts as "settled" for aging
	int maxNodes; // Cap on simultaneously-active nodes
	double bloomThreshold; // Density level at a node's own cell that triggers one bloom event
	double bloomDuration; // Seconds a bloom event stays in getActiveBlooms() before expiring
	unsigned int rngSeed; // Seed for the agent RNG (deterministic for tests)

	Config(void)
		:width(1),height(1),numAgents(0),
		 decayPerSecond(0.5),diffusePerSecond(0.6),depositPerSecond(1.0),
		 sensorAngle(0.5),sensorDist(6.0),turnRatePerSecond(2.0),speedPerSecond(6.0),
		 slopeCostWeight(4.0),crustSuppress(1.0),elevMin(0.0),elevMax(1.0),wetDepthThreshold(2.0),
		 ageGrowPerSecond(0.5),ageDecayPerSecond(0.25),settledThreshold(0.15),
		 maxNodes(16),bloomThreshold(0.5),bloomDuration(3.0),rngSeed(1)
		{
		}
	};

struct Basin // A connected component of below-threshold terrain found by findBasins()
	{
	Vec2 centroid; // Cell-space centroid of the basin
	double depth; // Deepest point's distance below the threshold
	int cellCount; // Number of cells in the connected component
	};

struct BloomEvent // A brief bloom pulse triggered when a node's own cell first crosses bloomThreshold
	{
	Vec2 pos;
	double startTime; // Sim::simTime at the moment the bloom fired
	};

/* Keeps the maxCount strongest nodes (by Node::strength, descending); returns
   all of them if there are fewer than maxCount; returns empty if maxCount<=0. */
std::vector<Node> capNodes(const std::vector<Node>& in,int maxCount);

/* Returns true if a cell at the given elevation/water depth is enterable:
   elevMin < elevation < elevMax, and waterDepth < wetDepthThreshold. */
bool isWalkable(float elevation,float waterDepth,double elevMin,double elevMax,double wetDepthThreshold);

/* Finds 4-connected components of cells with elevation < depthThreshold.
   Returns one Basin per component with cellCount>=minCellCount. Elevation
   array is row-major, w*h floats, cell-centered (same layout as the water
   quantity grid). */
std::vector<Basin> findBasins(const float* elevation,int w,int h,float depthThreshold,int minCellCount);

/* Diffuses (blends each cell toward its 4-neighbor average, scaled by
   diffusePerSecond*dt, clamped to [0,1] blend weight) and decays (multiplies
   by max(0, 1 - decayPerSecond*dt)) a density grid in place. Row-major, w*h. */
void diffuseAndDecay(float* density,float* scratch,int w,int h,double diffusePerSecond,double decayPerSecond,double dt);

/* Grows age toward 1 at growPerSecond*dt where density>=settledThreshold,
   decays it toward 0 at decayPerSecond*dt elsewhere. Clamped to [0,1] in place. */
void updateAge(float* age,const float* density,int w,int h,double settledThreshold,double growPerSecond,double decayPerSecond,double dt);

/* Deterministic single-agent turn decision (no RNG jitter — callers add their
   own if desired). Returns the NEW heading (currentHeading plus a turn of
   magnitude turnRatePerSecond*dt, or 0 turn if centerSense is the largest of
   the three). If leftSense==rightSense and both beat centerSense, turns right
   (a fixed, documented tie-break). Turning "left" decreases heading by the
   turn magnitude; turning "right" increases it. */
double steerHeading(double centerSense,double leftSense,double rightSense,double currentHeading,double turnRatePerSecond,double dt);

class Sim
	{
	/* Elements: */
	private:
	Config config;
	std::vector<float> density; // width*height, current trail density (R channel)
	std::vector<float> age; // width*height, current network age (G channel)
	std::vector<float> diffuseScratch; // width*height scratch buffer reused by diffuseAndDecay every step (avoids a per-frame heap alloc)
	std::vector<unsigned char> walkableMask; // width*height cached walkable mask (1=walkable,0=blocked); rebuilt only when terrain changes
	bool maskValid; // Whether walkableMask reflects the current terrain (false forces a rebuild on the next step())
	std::vector<Vec2> agentPos; // numAgents positions, cell-space
	std::vector<double> agentHeading; // numAgents headings, radians
	std::vector<Node> nodes; // Currently active nodes (already capped)
	std::vector<float> attraction; // width*height summed node attraction at each cell center; rebuilt by setNodes() (all zeros with no nodes)
	std::uint64_t rngState; // xorshift64 state, seeded from config.rngSeed
	double simTime; // Accumulated dt across all step() calls
	double lastNodeChangeTime; // simTime at the last setNodes() call that actually changed the node list
	std::vector<bool> nodeBloomed; // Parallel to `nodes`: has this node already fired its one bloom?
	std::vector<BloomEvent> blooms; // Currently-active bloom events (pruned of expired ones each step)

	/* Private methods: */
	double nextRandom(void); // Returns a value in [0,1); advances rngState
	float sampleElevation(const float* elevation,int elevW,int elevH,double x,double y) const;
	float sampleWater(const float* waterDepth,int waterW,int waterH,double x,double y) const;
	float sampleReaction(const float* reactionSnapshot,int reactionW,int reactionH,double x,double y) const;

	/* Constructors and destructors: */
	public:
	explicit Sim(const Config& cfg);

	/* Methods: */
	void setNodes(const std::vector<Node>& newNodes); // Replaces the active node list (caller pre-caps via capNodes, or Sim caps internally to config.maxNodes)
	void setLookParams(unsigned int numAgents,double sensorAngle,double sensorDist,
	                   double turnRatePerSecond,double speedPerSecond,double depositPerSecond,
	                   double decayPerSecond,double diffusePerSecond); // Live-swap the visual params (terrain band untouched); resizes agents if count changes
	void step(double dt,const float* elevation,int elevW,int elevH,const float* waterDepth,int waterW,int waterH,bool terrainChanged,const float* crustBloom=0,double crustSuppress=0.0,const float* reactionSnapshot=0,int reactionW=0,int reactionH=0,double reactionSenseWeight=0.0); // Advances agents + trail field by dt seconds
	const float* getDensity(void) const { return &density[0]; }
	const float* getAge(void) const { return &age[0]; }
	int getWidth(void) const { return config.width; }
	int getHeight(void) const { return config.height; }
	void clear(void); // Zeroes density+age, re-scatters agents at random walkable-agnostic positions
	double getIdleSeconds(void) const // Returns seconds since the node list last actually changed
		{
		return simTime-lastNodeChangeTime;
		}
	const std::vector<BloomEvent>& getActiveBlooms(void) const // Returns currently-active (non-expired) bloom events
		{
		return blooms;
		}
	};

} // namespace Physarum

#endif
