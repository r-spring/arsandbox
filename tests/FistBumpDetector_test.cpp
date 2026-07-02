/* Unit tests for FistBumpDetector. Pure logic, no Vrui/GL.
   Independent oracle: asserts the exact behavior specified to the implementor. */
#include <cstdio>
#include <cmath>
#include <cstddef>
#include <vector>

#include "FistBumpDetector.h"

using namespace FistBump;

static int g_failures=0;
#define CHECK(cond) do{ if(!(cond)){ std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#cond); ++g_failures; } }while(0)
#define CHECK_NEAR(a,b,tol) do{ double _a=(a),_b=(b); if(std::fabs(_a-_b)>(tol)){ std::printf("FAIL %s:%d: %s ~= %s (%.6f vs %.6f)\n",__FILE__,__LINE__,#a,#b,_a,_b); ++g_failures; } }while(0)

static TrackedHand th(int id,double x,double y,double vx,double vy,double r,double fist)
	{
	TrackedHand h;
	h.id=id; h.center=Vec2(x,y); h.velocity=Vec2(vx,vy); h.radius=r;
	h.fistConfidence=fist; h.lost=false; h.lastSeenTime=0.0; h.fingerCount=0;
	h.matchedFrames=3; /* mature by default so tests exercise geometry, not age gating */
	return h;
	}

static FistBumpDetector::Config cfg(void)
	{
	FistBumpDetector::Config c;
	c.minFistConfidence=0.5; c.minClosingSpeed=5.0; c.contactDistFactor=1.5;
	c.cooldown=1.0; c.cooldownRadius=10.0; c.maxStrengthSpeed=20.0; c.mergeWindow=0.2;
	return c;
	}

int main(void)
	{
	/* Two fists, closing fast, within contact distance -> one bump at midpoint. */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t;
	t.push_back(th(0, 0.0,0.0,  10,0, 1,1.0));
	t.push_back(th(1, 2.5,0.0, -10,0, 1,1.0));   /* dist 2.5 <= 1.5*(1+1)=3 */
	std::vector<BumpEvent> ev=d.update(t,0.0);
	CHECK(ev.size()==std::size_t(1));
	if(ev.size()==std::size_t(1))
		{
		CHECK_NEAR(ev[0].position.x,1.25,1e-6);
		CHECK_NEAR(ev[0].position.y,0.0,1e-6);
		CHECK_NEAR(ev[0].strength,1.0,1e-6);     /* closing 20 / maxStrengthSpeed 20 */
		}
	}

	/* Not fists (low confidence) -> no bump. */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t;
	t.push_back(th(0, 0.0,0.0,  10,0, 1,0.2));
	t.push_back(th(1, 2.5,0.0, -10,0, 1,0.2));
	CHECK(d.update(t,0.0).empty());
	}

	/* Fists but too far apart -> no bump. */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t;
	t.push_back(th(0, 0.0,0.0,  10,0, 1,1.0));
	t.push_back(th(1,10.0,0.0, -10,0, 1,1.0));   /* dist 10 > contact 3 */
	CHECK(d.update(t,0.0).empty());
	}

	/* Fists in contact but moving too slowly -> no bump. */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t;
	t.push_back(th(0, 0.0,0.0,  1,0, 1,1.0));
	t.push_back(th(1, 2.5,0.0, -1,0, 1,1.0));    /* closing 2 < minClosingSpeed 5 */
	CHECK(d.update(t,0.0).empty());
	}

	/* Strength scales with closing speed (clamped at maxStrengthSpeed). */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t;
	t.push_back(th(0, 0.0,0.0,  5,0, 1,1.0));
	t.push_back(th(1, 2.5,0.0, -5,0, 1,1.0));    /* closing 10 -> strength 0.5 */
	std::vector<BumpEvent> ev=d.update(t,0.0);
	CHECK(ev.size()==std::size_t(1));
	if(ev.size()==std::size_t(1)) CHECK_NEAR(ev[0].strength,0.5,1e-6);
	}

	/* Cooldown suppresses a repeat bump at the same place within the window. */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t;
	t.push_back(th(0, 0.0,0.0,  10,0, 1,1.0));
	t.push_back(th(1, 2.5,0.0, -10,0, 1,1.0));
	CHECK(d.update(t,0.0).size()==std::size_t(1));
	CHECK(d.update(t,0.1).empty());              /* within cooldown 1.0 & radius 10 */
	}

	/* Merge case: two closing fists (not yet in contact) both vanish next frame. */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t1;
	t1.push_back(th(0, 0.0,0.0,  15,0, 1,1.0));
	t1.push_back(th(1, 3.5,0.0, -15,0, 1,1.0));  /* dist 3.5: > contact 3, <= merge gate 1.3*3=3.9 */
	CHECK(d.update(t1,0.0).empty());
	std::vector<TrackedHand> empty;
	std::vector<BumpEvent> ev=d.update(empty,0.1); /* both ids gone; reach 3+30*0.1=6 >= 3.5 */
	CHECK(ev.size()==std::size_t(1));
	if(ev.size()==std::size_t(1)) CHECK_NEAR(ev[0].position.x,1.75,1e-6);
	}

	/* Two spatially-distinct simultaneous bumps must BOTH fire even with a wide
	   cooldown radius (regression for intra-frame cooldown suppression). */
	{
	FistBumpDetector::Config c2=cfg(); c2.cooldownRadius=1000.0;
	FistBumpDetector d(c2);
	std::vector<TrackedHand> t;
	t.push_back(th(0,  0.0,0.0,  10,0, 1,1.0));
	t.push_back(th(1,  2.5,0.0, -10,0, 1,1.0));   /* pair A ~ x=1.25 */
	t.push_back(th(2, 50.0,0.0,  10,0, 1,1.0));
	t.push_back(th(3, 52.5,0.0, -10,0, 1,1.0));   /* pair B ~ x=51.25 */
	CHECK(d.update(t,0.0).size()==std::size_t(2));
	}

	/* Three fists mutually touching collapse to a single event (shared-hand dedupe). */
	{
	FistBumpDetector::Config c2=cfg(); c2.cooldownRadius=0.0; /* disable spatial cooldown */
	FistBumpDetector d(c2);
	std::vector<TrackedHand> t;
	t.push_back(th(0, 0.0,0.0,  8,0, 1,1.0));
	t.push_back(th(1, 2.0,0.0, -8,0, 1,1.0));
	t.push_back(th(2, 1.0,2.0,  0,-8, 1,1.0));   /* all within contact, all closing */
	CHECK(d.update(t,0.0).size()==std::size_t(1));
	}

	/* MERGE with ONE surviving track at the midpoint (real blob merge): the
	   survivor sits near the prior midpoint AND has grown into a bigger blob. */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t1;
	t1.push_back(th(0, 0.0,0.0,  15,0, 1,1.0));
	t1.push_back(th(1, 3.5,0.0, -15,0, 1,1.0));   /* closing, not yet in contact (3 < 3.5 <= 3.9) */
	CHECK(d.update(t1,0.0).empty());
	std::vector<TrackedHand> t2;                    /* id1 gone; id0 survives at the merged centroid, */
	t2.push_back(th(0, 1.75,0.0, 0,0, 1.45,1.0));  /* grown: radius 1.45 >= 1.2*max(1,1) */
	std::vector<BumpEvent> ev=d.update(t2,0.1);
	CHECK(ev.size()==std::size_t(1));
	if(ev.size()==std::size_t(1)) CHECK_NEAR(ev[0].position.x,1.75,1e-6);
	}

	/* One fist merely LEAVES the frame: the stationary survivor keeps its old
	   radius (no blob growth) and is off the midpoint -> no merge bump (feint). */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t1;
	t1.push_back(th(0, 0.0,0.0,  15,0, 1,1.0));
	t1.push_back(th(1, 3.5,0.0, -15,0, 1,1.0));
	CHECK(d.update(t1,0.0).empty());
	std::vector<TrackedHand> t2;                    /* id1 gone; id0 survives unchanged at (0,0), radius 1 */
	t2.push_back(th(0, 0.0,0.0, 0,0, 1,1.0));
	CHECK(d.update(t2,0.1).empty());
	}

	/* BOTH-VANISH reachability gate: a closing pair whose gap exceeds
	   contactDist+closingSpeed*dt cannot have touched between frames, so a
	   glitched frame that drops all tracks must NOT fire a phantom bump. */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t1;
	t1.push_back(th(0, 0.0,0.0,  3,0, 1,1.0));
	t1.push_back(th(1, 3.8,0.0, -3,0, 1,1.0));    /* dist 3.8 <= merge gate 3.9; closing 6 */
	CHECK(d.update(t1,0.0).empty());
	std::vector<TrackedHand> empty;
	CHECK(d.update(empty,0.1).empty());            /* reach 3+6*0.1=3.6 < 3.8 -> unreachable */
	}

	/* BOTH-VANISH within reach: same speed, smaller gap -> the merge fires. */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t1;
	t1.push_back(th(0, 0.0,0.0,  3,0, 1,1.0));
	t1.push_back(th(1, 3.4,0.0, -3,0, 1,1.0));    /* dist 3.4 > contact 3; closing 6 */
	CHECK(d.update(t1,0.0).empty());
	std::vector<TrackedHand> empty;
	std::vector<BumpEvent> ev=d.update(empty,0.1); /* reach 3+6*0.1=3.6 >= 3.4 -> fires */
	CHECK(ev.size()==std::size_t(1));
	if(ev.size()==std::size_t(1)) CHECK_NEAR(ev[0].position.x,1.7,1e-6);
	}

	/* Recently-lost tracks are not bump candidates even in contact geometry. */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t;
	t.push_back(th(0, 0.0,0.0,  10,0, 1,1.0)); t.back().lost=true;
	t.push_back(th(1, 2.5,0.0, -10,0, 1,1.0)); t.back().lost=true;
	CHECK(d.update(t,0.0).empty());
	}

	/* Rearm/hysteresis: fists held together past the cooldown must NOT re-fire
	   until they separate beyond the contact distance and close again. */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t;
	t.push_back(th(0, 0.0,0.0,  10,0, 1,1.0));
	t.push_back(th(1, 2.5,0.0, -10,0, 1,1.0));
	CHECK(d.update(t,0.0).size()==std::size_t(1));  /* fires */
	CHECK(d.update(t,2.0).empty());                 /* past cooldown 1.0, still touching -> suppressed */
	std::vector<TrackedHand> apart;
	apart.push_back(th(0, 0.0,0.0, 0,0, 1,1.0));
	apart.push_back(th(1,10.0,0.0, 0,0, 1,1.0));    /* dist 10 > contact 3 -> rearms the pair */
	CHECK(d.update(apart,2.5).empty());
	CHECK(d.update(t,3.0).size()==std::size_t(1));  /* rearmed -> fires again */
	}

	/* Brand-new tracks (matchedFrames==1) are not yet bump-eligible. */
	{
	FistBumpDetector d(cfg());
	std::vector<TrackedHand> t;
	t.push_back(th(0, 0.0,0.0,  10,0, 1,1.0)); t.back().matchedFrames=1;
	t.push_back(th(1, 2.5,0.0, -10,0, 1,1.0)); t.back().matchedFrames=1;
	CHECK(d.update(t,0.0).empty());
	}

	if(g_failures){ std::printf("FistBumpDetector_test: %d FAILURE(S)\n",g_failures); return 1; }
	std::printf("FistBumpDetector_test: OK\n");
	return 0;
	}
