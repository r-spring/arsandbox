/* Unit tests for Physarum::Sim's pure-logic pieces. Pure logic, no Vrui/GL.
   Independent oracle: asserts the exact behavior specified to the implementor. */
#include <cstdio>
#include <cmath>
#include <cstddef>

#include "PhysarumSim.h"

using namespace Physarum;

static int g_failures=0;
#define CHECK(cond) do{ if(!(cond)){ std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#cond); ++g_failures; } }while(0)
#define CHECK_NEAR(a,b,tol) do{ double _a=(a),_b=(b); if(std::fabs(_a-_b)>(tol)){ std::printf("FAIL %s:%d: %s ~= %s (%.6f vs %.6f)\n",__FILE__,__LINE__,#a,#b,_a,_b); ++g_failures; } }while(0)

int main(void)
	{
	/* capNodes: keeps the strongest N, drops the rest. */
	{
	std::vector<Node> in;
	Node a; a.pos=Vec2{0,0}; a.strength=1.0; in.push_back(a);
	Node b; b.pos=Vec2{1,1}; b.strength=5.0; in.push_back(b);
	Node c; c.pos=Vec2{2,2}; c.strength=3.0; in.push_back(c);
	Node d; d.pos=Vec2{3,3}; d.strength=0.5; in.push_back(d);
	std::vector<Node> out=capNodes(in,2);
	CHECK(out.size()==std::size_t(2));
	CHECK_NEAR(out[0].strength,5.0,1e-9);   /* strongest first */
	CHECK_NEAR(out[1].strength,3.0,1e-9);   /* second-strongest */
	}

	/* capNodes: fewer nodes than the cap returns all of them, unchanged order-by-strength. */
	{
	std::vector<Node> in;
	Node a; a.pos=Vec2{0,0}; a.strength=2.0; in.push_back(a);
	std::vector<Node> out=capNodes(in,16);
	CHECK(out.size()==std::size_t(1));
	CHECK_NEAR(out[0].strength,2.0,1e-9);
	}

	/* capNodes: maxCount<=0 returns an empty list. */
	{
	std::vector<Node> in;
	Node a; a.pos=Vec2{0,0}; a.strength=2.0; in.push_back(a);
	std::vector<Node> out=capNodes(in,0);
	CHECK(out.empty());
	}

	/* isWalkable: within the elevation band and dry -> walkable. */
	CHECK(isWalkable(5.0f,0.0f,/*elevMin*/0.0,/*elevMax*/20.0,/*wetDepthThreshold*/1.0));

	/* isWalkable: at or below elevMin -> blocked ("permanent water territory"). */
	CHECK(!isWalkable(0.0f,0.0f,0.0,20.0,1.0));
	CHECK(!isWalkable(-2.0f,0.0f,0.0,20.0,1.0));

	/* isWalkable: at or above elevMax -> blocked (near the peak). */
	CHECK(!isWalkable(20.0f,0.0f,0.0,20.0,1.0));
	CHECK(!isWalkable(25.0f,0.0f,0.0,20.0,1.0));

	/* isWalkable: within the elevation band but genuinely wet -> blocked
	   regardless of elevation (a shallow puddle still blocks). */
	CHECK(!isWalkable(10.0f,1.5f,0.0,20.0,1.0));

	/* isWalkable: within the band and just under the wet threshold -> walkable. */
	CHECK(isWalkable(10.0f,0.99f,0.0,20.0,1.0));

	/* findBasins: a flat 5x5 grid with one 2x2 deep pocket in one corner and
	   a single deep cell elsewhere finds two components, deepest-first not
	   required, but centroid/depth/cellCount must be exact. */
	{
	const int w=5,h=5;
	float elev[25];
	for(int i=0;i<25;++i) elev[i]=10.0f; // flat "ground" at 10
	/* 2x2 pocket at (0,0)-(1,1), depth 4 below threshold: */
	elev[0*w+0]=6.0f; elev[0*w+1]=6.0f; elev[1*w+0]=6.0f; elev[1*w+1]=6.0f;
	/* single deep cell at (4,4): */
	elev[4*w+4]=7.0f;
	std::vector<Basin> basins=findBasins(elev,w,h,/*depthThreshold*/9.0f,/*minCellCount*/1);
	CHECK(basins.size()==std::size_t(2));
	/* Find the 4-cell basin (order not guaranteed) and check it: */
	const Basin* big=0;
	const Basin* single=0;
	for(std::size_t i=0;i<basins.size();++i)
		{
		if(basins[i].cellCount==4) big=&basins[i];
		if(basins[i].cellCount==1) single=&basins[i];
		}
	CHECK(big!=0);
	CHECK(single!=0);
	if(big!=0)
		{
		CHECK_NEAR(big->centroid.x,0.5,1e-9); /* average of x=0,0,1,1 */
		CHECK_NEAR(big->centroid.y,0.5,1e-9);
		CHECK_NEAR(big->depth,9.0-6.0,1e-6); /* threshold - min elevation in component */
		}
	if(single!=0)
		{
		CHECK_NEAR(single->centroid.x,4.0,1e-9);
		CHECK_NEAR(single->centroid.y,4.0,1e-9);
		CHECK_NEAR(single->depth,9.0-7.0,1e-6);
		}
	}

	/* findBasins: minCellCount filters out small components. */
	{
	const int w=3,h=3;
	float elev[9]={10,10,10, 10,5,10, 10,10,10}; // one lone deep cell
	std::vector<Basin> basins=findBasins(elev,w,h,9.0f,/*minCellCount*/2);
	CHECK(basins.empty()); /* the single cell doesn't meet the minimum */
	}

	/* findBasins: nothing below threshold -> no basins. */
	{
	const int w=2,h=2;
	float elev[4]={10,10,10,10};
	std::vector<Basin> basins=findBasins(elev,w,h,9.0f,1);
	CHECK(basins.empty());
	}

	/* diffuseAndDecay: a single hot cell in the middle of a 3x3 all-zero
	   grid spreads into its 4-neighbors and everything decays. */
	{
	const int w=3,h=3;
	float density[9]={0,0,0, 0,1,0, 0,0,0};
	std::vector<float> scratch(std::size_t(w)*std::size_t(h));
	/* diffusePerSecond=1.0, dt=0.5 -> blend 50% toward the 4-neighbor average each call. */
	diffuseAndDecay(density,&scratch[0],w,h,/*diffusePerSecond*/1.0,/*decayPerSecond*/0.0,/*dt*/0.5);
	/* Center cell's neighbor average was 0 (all neighbors were 0), so it should
	   have dropped roughly halfway toward 0: */
	CHECK(density[1*w+1]<1.0);
	CHECK(density[1*w+1]>0.0);
	/* Its 4-neighbors should now be >0 (received some of the center's density): */
	CHECK(density[0*w+1]>0.0); /* above */
	CHECK(density[2*w+1]>0.0); /* below */
	CHECK(density[1*w+0]>0.0); /* left */
	CHECK(density[1*w+2]>0.0); /* right */
	/* Corners (not 4-adjacent to the hot cell) stay at 0: */
	CHECK_NEAR(density[0*w+0],0.0,1e-9);
	}

	/* diffuseAndDecay: decayPerSecond alone (no diffusion) multiplies density down. */
	{
	const int w=2,h=1;
	float density[2]={1.0f,1.0f};
	std::vector<float> scratch(std::size_t(w)*std::size_t(h));
	diffuseAndDecay(density,&scratch[0],w,h,/*diffusePerSecond*/0.0,/*decayPerSecond*/0.5,/*dt*/1.0);
	CHECK_NEAR(density[0],0.5,1e-6); /* 1 * max(0, 1 - 0.5*1.0) */
	}

	/* diffuseAndDecay: decay never drives density negative. */
	{
	const int w=1,h=1;
	float density[1]={1.0f};
	std::vector<float> scratch(std::size_t(w)*std::size_t(h));
	diffuseAndDecay(density,&scratch[0],w,h,0.0,/*decayPerSecond*/10.0,/*dt*/1.0);
	CHECK_NEAR(density[0],0.0,1e-9);
	}

	/* updateAge: density above settledThreshold grows age toward 1; clamps at 1. */
	{
	float age[1]={0.0f};
	float density[1]={0.5f};
	updateAge(age,density,1,1,/*settledThreshold*/0.15,/*growPerSecond*/0.5,/*decayPerSecond*/0.25,/*dt*/1.0);
	CHECK_NEAR(age[0],0.5,1e-6);
	updateAge(age,density,1,1,0.15,0.5,0.25,10.0); /* big dt, should clamp at 1 */
	CHECK_NEAR(age[0],1.0,1e-9);
	}

	/* updateAge: density below settledThreshold decays age toward 0; clamps at 0. */
	{
	float age[1]={0.4f};
	float density[1]={0.0f};
	updateAge(age,density,1,1,0.15,0.5,0.25,1.0);
	CHECK_NEAR(age[0],0.15,1e-6); /* 0.4 - 0.25*1.0 */
	updateAge(age,density,1,1,0.15,0.5,0.25,10.0); /* clamps at 0 */
	CHECK_NEAR(age[0],0.0,1e-9);
	}

	/* steerHeading: left sensor strongest -> turns toward it (decreases heading,
	   since "left" is defined as heading-sensorAngle in Sim's convention -
	   steerHeading itself just returns center/left/right as abstract choices:
	   0 = stay straight, -1 = turn toward "left" input, +1 = turn toward "right" input). */
	CHECK_NEAR(steerHeading(/*center*/0.0,/*left*/1.0,/*right*/0.0,/*heading*/0.0,/*turnRate*/1.0,/*dt*/1.0),-1.0,1e-9);
	CHECK_NEAR(steerHeading(0.0,0.0,1.0,0.0,1.0,1.0),1.0,1e-9);

	/* steerHeading: center strongest (or a three-way tie) -> no turn. */
	CHECK_NEAR(steerHeading(1.0,0.0,0.0,0.0,1.0,1.0),0.0,1e-9);
	CHECK_NEAR(steerHeading(1.0,1.0,1.0,0.0,1.0,1.0),0.0,1e-9);

	/* steerHeading: left==right (both beat center) -> defined tie-break of
	   turning right (arbitrary but deterministic and documented). */
	CHECK_NEAR(steerHeading(0.0,1.0,1.0,0.0,1.0,1.0),1.0,1e-9);

	/* steerHeading: turn magnitude is capped by turnRatePerSecond*dt, added to
	   currentHeading (not an absolute value): */
	CHECK_NEAR(steerHeading(0.0,0.0,1.0,/*heading*/2.0,/*turnRate*/0.3,/*dt*/1.0),2.3,1e-9);
	CHECK_NEAR(steerHeading(0.0,1.0,0.0,/*heading*/2.0,/*turnRate*/0.3,/*dt*/2.0),2.0-0.6,1e-9);

	/* Sim integration: a strong node in a fully-walkable 40x30 grid attracts
	   agents; after many steps, density near the node is higher than density
	   far away. Deterministic via a fixed rngSeed. */
	{
	Config cfg;
	cfg.width=40; cfg.height=30; cfg.numAgents=400;
	cfg.elevMin=-100.0; cfg.elevMax=100.0; /* whole grid walkable */
	cfg.wetDepthThreshold=100.0; /* never wet */
	cfg.rngSeed=42;
	Sim sim(cfg);

	std::vector<Node> nodes;
	Node n; n.pos=Vec2{35,15}; n.strength=10.0;
	nodes.push_back(n);
	sim.setNodes(nodes);

	std::vector<float> elev(std::size_t(cfg.width)*std::size_t(cfg.height),0.0f); /* flat, walkable */
	std::vector<float> water(std::size_t(cfg.width)*std::size_t(cfg.height),0.0f); /* dry */

	for(int i=0;i<300;++i)
		sim.step(/*dt*/0.1,&elev[0],cfg.width,cfg.height,&water[0],cfg.width,cfg.height,true);

	const float* density=sim.getDensity();
	/* Sample near the node vs. far from it (opposite corner): */
	float nearNode=density[15*cfg.width+35];
	float farFromNode=density[2*cfg.width+2];
	CHECK(nearNode>farFromNode);
	}

	/* Sim: a hard elevation wall keeps density at ~0 on the wrong side, even
	   with a strong node just across the boundary (agents can't cross). */
	{
	Config cfg;
	cfg.width=20; cfg.height=10; cfg.numAgents=200;
	cfg.elevMin=-100.0; cfg.elevMax=100.0;
	cfg.wetDepthThreshold=100.0;
	cfg.rngSeed=7;
	Sim sim(cfg);

	std::vector<Node> nodes;
	Node n; n.pos=Vec2{18,5}; n.strength=10.0; /* node deep in the blocked region */
	nodes.push_back(n);
	sim.setNodes(nodes);

	/* Right half of the grid (x>=10) is "deep water": elevation forced to a
	   blocked value there. */
	std::vector<float> elev(std::size_t(cfg.width)*std::size_t(cfg.height));
	std::vector<float> water(std::size_t(cfg.width)*std::size_t(cfg.height),0.0f);
	for(int y=0;y<cfg.height;++y)
		for(int x=0;x<cfg.width;++x)
			elev[std::size_t(y)*std::size_t(cfg.width)+std::size_t(x)]=x>=10?-200.0f:0.0f;

	for(int i=0;i<300;++i)
		sim.step(0.1,&elev[0],cfg.width,cfg.height,&water[0],cfg.width,cfg.height,true);

	const float* density=sim.getDensity();
	float deepInsideBlocked=density[5*cfg.width+18]; /* right at the node, but blocked */
	CHECK_NEAR(deepInsideBlocked,0.0,1e-6); /* no agent ever reached it */
	}

	/* Sim: clear() zeroes density and age. */
	{
	Config cfg;
	cfg.width=5; cfg.height=5; cfg.numAgents=50;
	cfg.elevMin=-100.0; cfg.elevMax=100.0; cfg.wetDepthThreshold=100.0;
	Sim sim(cfg);
	std::vector<float> elev(25,0.0f),water(25,0.0f);
	for(int i=0;i<20;++i)
		sim.step(0.1,&elev[0],5,5,&water[0],5,5,true);
	sim.clear();
	const float* density=sim.getDensity();
	const float* age=sim.getAge();
	for(int i=0;i<25;++i)
		{
		CHECK_NEAR(density[i],0.0,1e-9);
		CHECK_NEAR(age[i],0.0,1e-9);
		}
	}

	/* Sim: getWidth/getHeight report the configured grid size. */
	{
	Config cfg;
	cfg.width=8; cfg.height=6; cfg.numAgents=1;
	cfg.elevMin=-1.0; cfg.elevMax=1.0;
	Sim sim(cfg);
	CHECK(sim.getWidth()==8);
	CHECK(sim.getHeight()==6);
	}

	/* getIdleSeconds: starts at 0, grows with simTime, resets to 0 the
	   instant setNodes() is called with a list that actually differs from
	   the current one; an identical setNodes() call does NOT reset it. */
	{
	Config cfg;
	cfg.width=10; cfg.height=10; cfg.numAgents=1;
	cfg.elevMin=-100.0; cfg.elevMax=100.0; cfg.wetDepthThreshold=100.0;
	Sim sim(cfg);
	std::vector<float> elev(100,0.0f),water(100,0.0f);

	CHECK_NEAR(sim.getIdleSeconds(),0.0,1e-9);
	sim.step(1.0,&elev[0],10,10,&water[0],10,10,true);
	sim.step(1.0,&elev[0],10,10,&water[0],10,10,true);
	CHECK_NEAR(sim.getIdleSeconds(),2.0,1e-9);

	std::vector<Node> nodes;
	Node n; n.pos=Vec2{5,5}; n.strength=1.0;
	nodes.push_back(n);
	sim.setNodes(nodes); /* first real node list -> resets idle clock */
	CHECK_NEAR(sim.getIdleSeconds(),0.0,1e-9);

	sim.step(1.0,&elev[0],10,10,&water[0],10,10,true);
	CHECK_NEAR(sim.getIdleSeconds(),1.0,1e-9);

	sim.setNodes(nodes); /* identical list -> does NOT reset */
	CHECK_NEAR(sim.getIdleSeconds(),1.0,1e-9);
	}

	/* getActiveBlooms: a node whose own cell density crosses bloomThreshold
	   fires exactly one bloom event, once, and it expires after bloomDuration. */
	{
	Config cfg;
	cfg.width=10; cfg.height=10; cfg.numAgents=500;
	cfg.elevMin=-100.0; cfg.elevMax=100.0; cfg.wetDepthThreshold=100.0;
	cfg.bloomThreshold=0.05; cfg.bloomDuration=2.0;
	cfg.rngSeed=99;
	Sim sim(cfg);
	std::vector<float> elev(100,0.0f),water(100,0.0f);

	std::vector<Node> nodes;
	Node n; n.pos=Vec2{5,5}; n.strength=20.0; /* strong, close node -> density builds fast at (5,5) */
	nodes.push_back(n);
	sim.setNodes(nodes);

	bool bloomed=false;
	for(int i=0;i<200&&!bloomed;++i)
		{
		sim.step(0.1,&elev[0],10,10,&water[0],10,10,true);
		if(!sim.getActiveBlooms().empty())
			bloomed=true;
		}
	CHECK(bloomed);
	CHECK(sim.getActiveBlooms().size()==std::size_t(1));

	/* Keep stepping a small amount (within bloomDuration) - still exactly one, not re-triggered: */
	sim.step(0.1,&elev[0],10,10,&water[0],10,10,true);
	CHECK(sim.getActiveBlooms().size()==std::size_t(1));

	/* Step past bloomDuration - it expires: */
	for(int i=0;i<40;++i)
		sim.step(0.1,&elev[0],10,10,&water[0],10,10,true); /* +4.0s, past the 2.0s duration */
	CHECK(sim.getActiveBlooms().empty());
	}

	/* Regression: setNodes() called again with an IDENTICAL node list must NOT
	   reset the per-node bloom latch (nodeBloomed). The real caller (basin
	   rescanning) invokes setNodes() every 0.5s even when nothing changed; if
	   the latch were unconditionally cleared, a node whose own cell density is
	   still settled at/above bloomThreshold would re-fire a fresh BloomEvent on
	   the very next step() after every rescan, stacking overlapping blooms
	   (since bloomDuration outlives the 0.5s rescan interval) into a
	   continuous pulse instead of firing exactly once. */
	{
	Config cfg;
	cfg.width=10; cfg.height=10; cfg.numAgents=500;
	cfg.elevMin=-100.0; cfg.elevMax=100.0; cfg.wetDepthThreshold=100.0;
	cfg.bloomThreshold=0.05; cfg.bloomDuration=100.0; /* generous duration: nothing expires mid-test */
	cfg.rngSeed=99;
	Sim sim(cfg);
	std::vector<float> elev(100,0.0f),water(100,0.0f);

	std::vector<Node> nodes;
	Node n; n.pos=Vec2{5,5}; n.strength=20.0; /* strong, close node -> density builds fast and settles >= bloomThreshold */
	nodes.push_back(n);
	sim.setNodes(nodes);

	bool bloomed=false;
	for(int i=0;i<200&&!bloomed;++i)
		{
		sim.step(0.1,&elev[0],10,10,&water[0],10,10,true);
		if(!sim.getActiveBlooms().empty())
			bloomed=true;
		}
	CHECK(bloomed);
	CHECK(sim.getActiveBlooms().size()==std::size_t(1));

	/* Simulate several 0.5s-ish rescans that find a functionally-unchanged
	   node list: build a FRESH vector holding identical values (not the same
	   object, so this genuinely exercises nodesEqual rather than any pointer
	   shortcut) and call setNodes() again between bursts of stepping. The
	   node's cell density is still settled above bloomThreshold, so the bug
	   would re-fire a bloom after every one of these; the fix must leave the
	   latch alone and keep the count at exactly 1. */
	for(int rescan=0;rescan<5;++rescan)
		{
		std::vector<Node> sameNodes;
		Node n2; n2.pos=Vec2{5,5}; n2.strength=20.0;
		sameNodes.push_back(n2);
		sim.setNodes(sameNodes); /* identical list -> must NOT reset nodeBloomed */

		for(int i=0;i<5;++i)
			sim.step(0.1,&elev[0],10,10,&water[0],10,10,true);
		}
	CHECK(sim.getActiveBlooms().size()==std::size_t(1)); /* did NOT stack a second/sixth bloom */
	}

	/* Positive control for the same fix: setNodes() with a genuinely DIFFERENT
	   node list (same node count, but moved to a new position) legitimately
	   changes lastNodeChangeTime and clears the bloom latch, so that node
	   remains free to fire its own bloom once its (new) cell density crosses
	   threshold. This guards against an over-broad "fix" that stops resetting
	   nodeBloomed altogether, which would silence blooms forever. */
	{
	Config cfg;
	cfg.width=10; cfg.height=10; cfg.numAgents=500;
	cfg.elevMin=-100.0; cfg.elevMax=100.0; cfg.wetDepthThreshold=100.0;
	cfg.bloomThreshold=0.05; cfg.bloomDuration=100.0;
	cfg.rngSeed=99;
	Sim sim(cfg);
	std::vector<float> elev(100,0.0f),water(100,0.0f);

	std::vector<Node> nodesA;
	Node a; a.pos=Vec2{5,5}; a.strength=20.0;
	nodesA.push_back(a);
	sim.setNodes(nodesA);

	bool bloomed=false;
	for(int i=0;i<200&&!bloomed;++i)
		{
		sim.step(0.1,&elev[0],10,10,&water[0],10,10,true);
		if(!sim.getActiveBlooms().empty())
			bloomed=true;
		}
	CHECK(bloomed);
	std::size_t countAfterFirst=sim.getActiveBlooms().size();
	CHECK(countAfterFirst==std::size_t(1));

	/* Genuinely different list: same size, node moved to a new position. */
	std::vector<Node> nodesB;
	Node b; b.pos=Vec2{2,2}; b.strength=20.0;
	nodesB.push_back(b);
	sim.setNodes(nodesB);

	bool bloomedAgain=false;
	for(int i=0;i<400&&!bloomedAgain;++i)
		{
		sim.step(0.1,&elev[0],10,10,&water[0],10,10,true);
		if(sim.getActiveBlooms().size()>countAfterFirst)
			bloomedAgain=true;
		}
	CHECK(bloomedAgain); /* the moved node fired its own new bloom */
	}

	/* Fix regression: node STRENGTH jitter alone (no topology change) must not
	   be treated as a "changed" node set. The real caller re-feeds strength
	   every basin rescan (0.25-0.5s) via water-level amplification, so a
	   perfectly static basin still produces a different Node::strength on
	   every rescan even though its position never moves. Before the fix,
	   nodesEqual() compared strength too, so setNodes() would look "changed"
	   on every such rescan: it would reset the bloom latch (re-firing the
	   already-fired bloom) and reset lastNodeChangeTime (idle time could never
	   accrue). After the fix, nodesEqual() ignores strength, so a rescan that
	   keeps the same position but varies strength must: (1) leave
	   getActiveBlooms() at exactly 1 (no re-fire), and (2) let getIdleSeconds()
	   keep growing across every one of those rescans (idle clock preserved). */
	{
	Config cfg;
	cfg.width=10; cfg.height=10; cfg.numAgents=500;
	cfg.elevMin=-100.0; cfg.elevMax=100.0; cfg.wetDepthThreshold=100.0;
	cfg.bloomThreshold=0.05; cfg.bloomDuration=100.0; /* generous duration: nothing expires mid-test */
	cfg.rngSeed=99;
	Sim sim(cfg);
	std::vector<float> elev(100,0.0f),water(100,0.0f);

	std::vector<Node> nodes;
	Node n; n.pos=Vec2{5,5}; n.strength=20.0;
	nodes.push_back(n);
	sim.setNodes(nodes);

	bool bloomed=false;
	for(int i=0;i<200&&!bloomed;++i)
		{
		sim.step(0.1,&elev[0],10,10,&water[0],10,10,true);
		if(!sim.getActiveBlooms().empty())
			bloomed=true;
		}
	CHECK(bloomed);
	CHECK(sim.getActiveBlooms().size()==std::size_t(1));

	/* Water-jittered rescans at the SAME position with DIFFERENT strengths
	   each time (mimicking the node-strength water-amplification term
	   fluctuating every rescan in the real caller): */
	double strengths[4]={20.0,25.0,18.0,30.0};
	double prevIdle=sim.getIdleSeconds();
	for(int rescan=0;rescan<4;++rescan)
		{
		std::vector<Node> jittered;
		Node nj; nj.pos=Vec2{5,5}; nj.strength=strengths[rescan];
		jittered.push_back(nj);
		sim.setNodes(jittered); /* same position, different strength -> must NOT reset the bloom latch or the idle clock */

		for(int i=0;i<5;++i)
			sim.step(0.1,&elev[0],10,10,&water[0],10,10,true);

		double idleNow=sim.getIdleSeconds();
		CHECK(idleNow>prevIdle); /* idle clock kept accruing straight through the strength-only "changes" */
		prevIdle=idleNow;
		}
	CHECK(sim.getActiveBlooms().size()==std::size_t(1)); /* did not re-fire on any strength-only rescan */
	}

	/* step()'s walkability mask is cached and must only be rebuilt when
	   terrainChanged is true (or on the very first step()). A step() called
	   with terrainChanged=false must reuse the stale (all-walkable) mask even
	   if the elevation buffer passed THIS call would newly block a cell that
	   already holds settled density - only once terrainChanged=true does the
	   mask get rebuilt against that same blocking elevation and force the
	   cell to 0. This test fails under either broken variant: rebuilding
	   unconditionally (would zero the cell on the false-case step) or never
	   invalidating (would never zero it even once terrainChanged=true). */
	{
	Config cfg;
	cfg.width=10; cfg.height=10; cfg.numAgents=500;
	cfg.elevMin=-100.0; cfg.elevMax=100.0; cfg.wetDepthThreshold=100.0;
	cfg.rngSeed=99;
	Sim sim(cfg);

	std::vector<float> elev(100,0.0f); /* all-walkable */
	std::vector<float> water(100,0.0f); /* dry */

	std::vector<Node> nodes;
	Node n; n.pos=Vec2{5,5}; n.strength=20.0; /* strong, close node -> density builds fast at cell C=(5,5) */
	nodes.push_back(n);
	sim.setNodes(nodes);

	const std::size_t cIdx=std::size_t(5)*std::size_t(cfg.width)+std::size_t(5); /* cell C, int(5+0.5)=5 both axes */

	/* Build up settled density at C on an all-walkable grid, rebuilding the
	   (all-walkable) mask every step - terrainChanged=true is always safe. */
	for(int i=0;i<250;++i)
		sim.step(0.1,&elev[0],10,10,&water[0],10,10,true);

	float densityBefore=sim.getDensity()[cIdx];
	CHECK(densityBefore>0.05); /* C has settled meaningful density before the terrain "changes" */

	/* An elevation buffer that would block EVERY cell, including C: exactly
	   elevMin is "at or below elevMin -> blocked" per isWalkable. Passed with
	   terrainChanged=false, so the cached mask (built above, all-walkable)
	   must be reused rather than rebuilt against this blocking elevation. */
	std::vector<float> blockingElev(100,float(cfg.elevMin));
	sim.step(0.1,&blockingElev[0],10,10,&water[0],10,10,false);
	float densityAfterStale=sim.getDensity()[cIdx];
	CHECK(densityAfterStale>0.02); /* NOT forced to 0 - the stale cached mask still says walkable */

	/* Same blocking elevation, now with terrainChanged=true: the mask must be
	   rebuilt against it, genuinely blocking C, forcing its density to 0. */
	sim.step(0.1,&blockingElev[0],10,10,&water[0],10,10,true);
	float densityAfterRebuild=sim.getDensity()[cIdx];
	CHECK_NEAR(densityAfterRebuild,0.0,1e-6); /* mask rebuilt -> C is blocked -> forced to 0 */
	}

	if(g_failures){ std::printf("PhysarumSim_test: %d FAILURE(S)\n",g_failures); return 1; }
	std::printf("PhysarumSim_test: OK\n");
	return 0;
	}
