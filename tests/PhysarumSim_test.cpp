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

	if(g_failures){ std::printf("PhysarumSim_test: %d FAILURE(S)\n",g_failures); return 1; }
	std::printf("PhysarumSim_test: OK\n");
	return 0;
	}
