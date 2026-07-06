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

	if(g_failures){ std::printf("PhysarumSim_test: %d FAILURE(S)\n",g_failures); return 1; }
	std::printf("PhysarumSim_test: OK\n");
	return 0;
	}
