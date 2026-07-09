/* Unit tests for Shockwave / ShockwaveManager. Pure logic, no Vrui/GL.
   Independent oracle: asserts the exact behavior specified to the implementor. */
#include <cstdio>
#include <cmath>
#include <cstddef>

#include "Shockwave.h"

using namespace FistBump;

static int g_failures=0;
#define CHECK(cond) do{ if(!(cond)){ std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#cond); ++g_failures; } }while(0)
#define CHECK_NEAR(a,b,tol) do{ double _a=(a),_b=(b); if(std::fabs(_a-_b)>(tol)){ std::printf("FAIL %s:%d: %s ~= %s (%.6f vs %.6f)\n",__FILE__,__LINE__,#a,#b,_a,_b); ++g_failures; } }while(0)

int main(void)
	{
	/* Shockwave radius / amplitude / time-expiry. */
	{
	Shockwave w;
	w.origin=Vec2(3,4); w.startTime=100; w.speed=10; w.maxRadius=25;
	w.ringWidth=2; w.baseAmplitude=1.0; w.lifetime=4;
	w.color[0]=0; w.color[1]=0; w.color[2]=0;
	CHECK_NEAR(w.radiusAt(100),0.0,1e-9);
	CHECK_NEAR(w.radiusAt(102),20.0,1e-9);
	CHECK_NEAR(w.radiusAt(105),25.0,1e-9);   /* clamped to maxRadius */
	CHECK_NEAR(w.radiusAt(99.5),0.0,1e-9);   /* before start */
	CHECK_NEAR(w.amplitudeAt(100),1.0,1e-9);
	CHECK_NEAR(w.amplitudeAt(102),0.5,1e-9); /* linear fade: 1*(1-2/4) */
	CHECK_NEAR(w.amplitudeAt(99),0.0,1e-9);  /* before start */
	CHECK_NEAR(w.amplitudeAt(104),0.0,1e-9); /* age==lifetime */
	CHECK_NEAR(w.amplitudeAt(105),0.0,1e-9); /* after lifetime */
	CHECK(!w.expiredAt(100));
	CHECK(!w.expiredAt(102));
	CHECK(w.expiredAt(104));                  /* age>=lifetime */
	}

	/* A wave that reaches maxRadius holds and fades over its lifetime rather
	   than vanishing the instant it peaks. */
	{
	Shockwave w;
	w.origin=Vec2(0,0); w.startTime=0; w.speed=10; w.maxRadius=15;
	w.ringWidth=1; w.baseAmplitude=1; w.lifetime=100;
	w.color[0]=0; w.color[1]=0; w.color[2]=0;
	CHECK_NEAR(w.radiusAt(1.0),10.0,1e-9);     /* still growing */
	CHECK_NEAR(w.radiusAt(5.0),15.0,1e-9);     /* clamped at maxRadius */
	CHECK(!w.expiredAt(1.5));                   /* reached rim, lifetime not up */
	CHECK(!w.expiredAt(50.0));                  /* still within lifetime */
	CHECK(w.expiredAt(100.0));                  /* age>=lifetime */
	}

	/* Manager spawn: origin copied, amplitude scaled by strength, color copied. */
	{
	ShockwaveManager::Config c;
	c.speed=10; c.maxRadius=50; c.ringWidth=2; c.baseAmplitude=2.0;
	c.lifetime=10; c.color[0]=0.1f; c.color[1]=0.2f; c.color[2]=0.3f; c.maxActive=3;
	ShockwaveManager m(c);
	BumpEvent e; e.position=Vec2(5,6); e.strength=0.5; e.time=0;
	m.spawn(e,0.0);
	CHECK(m.active().size()==std::size_t(1));
	const Shockwave& w=m.active()[0];
	CHECK_NEAR(w.origin.x,5.0,1e-9);
	CHECK_NEAR(w.origin.y,6.0,1e-9);
	CHECK_NEAR(w.baseAmplitude,1.0,1e-9);     /* 2.0 * 0.5 */
	CHECK_NEAR(w.color[0],0.1,1e-6);
	CHECK_NEAR(w.speed,10.0,1e-9);
	}

	/* Strength clamped to [0,1]; zero/negative-strength bumps are ignored. */
	{
	ShockwaveManager::Config c;
	c.speed=1; c.maxRadius=10; c.ringWidth=1; c.baseAmplitude=1.0;
	c.lifetime=10; c.color[0]=0; c.color[1]=0; c.color[2]=0; c.maxActive=4;
	ShockwaveManager m(c);
	BumpEvent e1; e1.position=Vec2(0,0); e1.strength=2.0; e1.time=0; m.spawn(e1,0);
	CHECK_NEAR(m.active()[0].baseAmplitude,1.0,1e-9);  /* clamped high */
	BumpEvent e2; e2.position=Vec2(0,0); e2.strength=-1.0; e2.time=0; m.spawn(e2,0);
	CHECK(m.active().size()==std::size_t(1));          /* zero/negative-strength spawn is ignored, not pooled */
	}

	/* update() retires expired waves. */
	{
	ShockwaveManager::Config c;
	c.speed=1; c.maxRadius=100; c.ringWidth=1; c.baseAmplitude=1;
	c.lifetime=2; c.color[0]=0; c.color[1]=0; c.color[2]=0; c.maxActive=4;
	ShockwaveManager m(c);
	BumpEvent e; e.position=Vec2(0,0); e.strength=1; e.time=0; m.spawn(e,0);
	m.update(1.0); CHECK(m.active().size()==std::size_t(1));
	m.update(3.0); CHECK(m.active().empty());           /* age 3 > lifetime 2 */
	}

	/* maxActive cap drops the oldest wave. */
	{
	ShockwaveManager::Config c;
	c.speed=1; c.maxRadius=1000; c.ringWidth=1; c.baseAmplitude=1;
	c.lifetime=100; c.color[0]=0; c.color[1]=0; c.color[2]=0; c.maxActive=3;
	ShockwaveManager m(c);
	for(int i=1;i<=5;++i)
		{
		BumpEvent e; e.position=Vec2(double(i),0); e.strength=1; e.time=double(i);
		m.spawn(e,double(i));
		}
	CHECK(m.active().size()==std::size_t(3));
	double mn=1e9;
	for(std::size_t i=0;i<m.active().size();++i)
		if(m.active()[i].startTime<mn) mn=m.active()[i].startTime;
	CHECK_NEAR(mn,3.0,1e-9);   /* startTimes {1,2} dropped, {3,4,5} kept */
	}

	/* Waterless flag: an egg-style spawn(...,true) marks the active entry
	   visual-only; a default spawn does not (fistbump/waveBurst unchanged). */
	{
	ShockwaveManager::Config c;
	c.speed=1; c.maxRadius=10; c.ringWidth=1; c.baseAmplitude=1;
	c.lifetime=10; c.color[0]=0; c.color[1]=0; c.color[2]=0; c.maxActive=4;
	ShockwaveManager m(c);
	BumpEvent e1; e1.position=Vec2(1,1); e1.strength=1; e1.time=0; m.spawn(e1,0);
	BumpEvent e2; e2.position=Vec2(2,2); e2.strength=1; e2.time=0; m.spawn(e2,0,true);
	CHECK(m.active().size()==std::size_t(2));
	CHECK(!m.active()[0].waterless);  /* default spawn: water-coupled, as today */
	CHECK(m.active()[1].waterless);   /* waterless spawn flagged on the active entry */
	}

	if(g_failures){ std::printf("Shockwave_test: %d FAILURE(S)\n",g_failures); return 1; }
	std::printf("Shockwave_test: OK\n");
	return 0;
	}
