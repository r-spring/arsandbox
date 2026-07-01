/* Unit tests for HandTracker. Pure logic, no Vrui/GL.
   Independent oracle: asserts the exact behavior specified to the implementor. */
#include <cstdio>
#include <cmath>
#include <cstddef>
#include <vector>

#include "HandTracker.h"

using namespace FistBump;

static int g_failures=0;
#define CHECK(cond) do{ if(!(cond)){ std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#cond); ++g_failures; } }while(0)

static HandSample mk(double x,double y,double r,int fingers)
	{
	HandSample s; s.center=Vec2(x,y); s.radius=r; s.fingerCount=fingers; return s;
	}

static HandTracker::Config cfg(void)
	{
	HandTracker::Config c;
	c.maxMatchDist=5.0; c.velSmoothing=0.5; c.fistSmoothing=0.5;
	c.fistMaxFingers=1; c.lostLinger=0.25;
	return c;
	}

int main(void)
	{
	/* Stable id across frames + velocity converges toward true value (1.0/s). */
	{
	HandTracker t(cfg());
	std::vector<HandSample> s;
	s.push_back(mk(0,0,1,0));
	const std::vector<TrackedHand>& a0=t.update(s,0.0);
	CHECK(a0.size()==std::size_t(1));
	int id=a0[0].id;
	s.clear(); s.push_back(mk(1,0,1,0)); t.update(s,1.0);
	s.clear(); s.push_back(mk(2,0,1,0)); t.update(s,2.0);
	s.clear(); s.push_back(mk(3,0,1,0));
	const std::vector<TrackedHand>& a3=t.update(s,3.0);
	CHECK(a3.size()==std::size_t(1));
	CHECK(a3[0].id==id);              /* id stayed stable */
	CHECK(a3[0].velocity.x>0.8);      /* EMA 0.5: 0.5,0.75,0.875 -> >0.8 */
	CHECK(a3[0].velocity.x<1.01);
	}

	/* Fist confidence rises when a closed hand (fingerCount<=1) persists. */
	{
	HandTracker t(cfg());
	std::vector<HandSample> s;
	s.push_back(mk(0,0,1,5)); t.update(s,0.0);   /* open hand: conf starts 0 */
	s.clear(); s.push_back(mk(0,0,1,0)); t.update(s,1.0);
	s.clear(); s.push_back(mk(0,0,1,0)); t.update(s,2.0);
	s.clear(); s.push_back(mk(0,0,1,0));
	const std::vector<TrackedHand>& a=t.update(s,3.0);
	CHECK(a[0].fistConfidence>0.8);
	}

	/* Two separated hands get two distinct stable ids. */
	{
	HandTracker t(cfg());
	std::vector<HandSample> s; s.push_back(mk(0,0,1,0)); s.push_back(mk(20,0,1,0));
	const std::vector<TrackedHand>& a=t.update(s,0.0);
	CHECK(a.size()==std::size_t(2));
	CHECK(a[0].id!=a[1].id);
	}

	/* Unmatched track becomes recently-lost, then is dropped after lostLinger. */
	{
	HandTracker t(cfg());
	std::vector<HandSample> s; s.push_back(mk(0,0,1,0)); t.update(s,0.0);
	std::vector<HandSample> empty;
	t.update(empty,0.1);                  /* lost but within linger (0.1<=0.25) */
	CHECK(t.tracks().size()==std::size_t(1));
	bool anyActive=false;
	for(std::size_t i=0;i<t.tracks().size();++i) if(!t.tracks()[i].lost) anyActive=true;
	CHECK(!anyActive);
	t.update(empty,0.5);                  /* 0.5 > 0.25 -> removed */
	CHECK(t.tracks().empty());
	}

	/* A sample beyond maxMatchDist does not snap to an existing track. */
	{
	HandTracker t(cfg());
	std::vector<HandSample> s; s.push_back(mk(0,0,1,0));
	const std::vector<TrackedHand>& a0=t.update(s,0.0);
	int id0=a0[0].id;
	std::vector<HandSample> s2; s2.push_back(mk(10,0,1,0)); /* 10 > maxMatchDist 5 */
	const std::vector<TrackedHand>& a1=t.update(s2,1.0);
	bool foundNew=false;
	for(std::size_t i=0;i<a1.size();++i) if(a1[i].id!=id0) foundNew=true;
	CHECK(foundNew);
	}

	/* Reacquiring a track after a multi-frame dropout must NOT inflate velocity
	   (regression for the global-dt bug). */
	{
	HandTracker::Config c2; c2.maxMatchDist=10; c2.velSmoothing=0.0;
	c2.fistSmoothing=0.5; c2.fistMaxFingers=1; c2.lostLinger=100.0;
	HandTracker t(c2);
	std::vector<HandSample> s; s.push_back(mk(0,0,1,0)); t.update(s,0.0);
	std::vector<HandSample> empty;
	t.update(empty,1.0); t.update(empty,2.0); t.update(empty,3.0); /* lost, lingering */
	s.clear(); s.push_back(mk(1,0,1,0));
	const std::vector<TrackedHand>& a=t.update(s,4.0);             /* moved 1 over 4s */
	CHECK(a.size()==std::size_t(1));
	CHECK(a[0].velocity.x<0.5);   /* true avg speed 0.25; pre-fix reported 1.0 */
	}

	if(g_failures){ std::printf("HandTracker_test: %d FAILURE(S)\n",g_failures); return 1; }
	std::printf("HandTracker_test: OK\n");
	return 0;
	}
