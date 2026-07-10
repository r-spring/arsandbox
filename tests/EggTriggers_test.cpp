/* tests/EggTriggers_test.cpp — pure logic, no Vrui/GL. */
#include <cstdio>
#include <cmath>
#include <vector>

#include "EggTriggers.h"

using namespace Eggs;

static int g_failures=0;
#define CHECK(cond) do{ if(!(cond)){ std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#cond); ++g_failures; } }while(0)
#define CHECK_NEAR(a,b,tol) do{ double _a=(a),_b=(b); if(std::fabs(_a-_b)>(tol)){ std::printf("FAIL %s:%d: %s ~= %s (%.6f vs %.6f)\n",__FILE__,__LINE__,#a,#b,_a,_b); ++g_failures; } }while(0)

/* Build a WxH grid filled with `base`. */
static std::vector<float> flat(int w,int h,float base)
	{
	return std::vector<float>(size_t(w)*size_t(h),base);
	}

/* Stamp a cone of height `h` and base radius `r` centered at (cx,cy). */
static void stampCone(std::vector<float>& g,int w,int h_,int cx,int cy,float r,float peak)
	{
	for(int y=0;y<h_;++y)
		for(int x=0;x<w;++x)
			{
			float d=std::sqrt(float((x-cx)*(x-cx)+(y-cy)*(y-cy)));
			float v=peak*(1.0f-d/r);
			if(v>0.0f)
				{
				float& c=g[size_t(y)*size_t(w)+size_t(x)];
				if(v>c) c=v;
				}
			}
	}

static void testFindPeaks(void)
	{
	int W=64,H=48;
	std::vector<float> g=flat(W,H,0.0f);
	stampCone(g,W,H,16,24,12.0f,10.0f);
	stampCone(g,W,H,48,24,12.0f,8.0f);
	GridView v; v.width=W; v.height=H; v.data=g.data();
	std::vector<Peak> ps=findPeaks(v,4.0f,8);
	CHECK(ps.size()==2);
	if(ps.size()==2)
		{
		CHECK(ps[0].x==16&&ps[0].y==24);      /* tallest first */
		CHECK(ps[1].x==48&&ps[1].y==24);
		CHECK_NEAR(ps[0].elev,10.0f,1e-4);
		CHECK(ps[0].prominence>4.0f);
		}
	/* Flat grid: no peaks. */
	std::vector<float> f=flat(W,H,2.0f);
	GridView vf; vf.width=W; vf.height=H; vf.data=f.data();
	CHECK(findPeaks(vf,0.5f,8).empty());
	}

static void testFindPeaksBorderMargin(void)
	{
	int W=64,H=48;
	/* True summit 4 cells from the left edge — mirrors the observed live
	   false trigger (TwinPeaks fired at grid x=4 on a 639-wide grid; sand
	   piled against the box wall). */
	std::vector<float> g=flat(W,H,0.0f);
	stampCone(g,W,H,4,24,12.0f,10.0f);
	GridView v; v.width=W; v.height=H; v.data=g.data();
	CHECK(findPeaks(v,4.0f,8,0).size()==1);   /* no margin: still a real peak */
	CHECK(findPeaks(v,4.0f,8,12).empty());    /* margin=12: x=4 rejected */
	/* Same peak shape, safely clear of every edge: accepted under the same margin. */
	std::vector<float> g2=flat(W,H,0.0f);
	stampCone(g2,W,H,40,24,12.0f,10.0f);
	GridView v2; v2.width=W; v2.height=H; v2.data=g2.data();
	std::vector<Peak> ps=findPeaks(v2,4.0f,8,12);
	CHECK(ps.size()==1);
	if(ps.size()==1) CHECK(ps[0].x==40&&ps[0].y==24);
	}

static void testGridView(void)
	{
	std::vector<float> g=flat(8,6,1.0f);
	g[3*8+5]=7.5f; /* (x=5,y=3) */
	GridView v;
	v.width=8; v.height=6; v.data=g.data();
	CHECK(v.inBounds(0,0));
	CHECK(v.inBounds(7,5));
	CHECK(!v.inBounds(8,5));
	CHECK(!v.inBounds(7,6));
	CHECK(!v.inBounds(-1,0));
	CHECK_NEAR(v.at(5,3),7.5f,1e-6);
	CHECK_NEAR(v.at(0,0),1.0f,1e-6);
	}

static void testDetectCrater(void)
	{
	int W=64,H=48;
	CraterParams cp; cp.rimRadiusCells=6; cp.minDepth=2.0f; cp.minRelief=2.0f;
	CraterHit hit;
	/* Volcano: cone with a dip at the summit. */
	std::vector<float> g=flat(W,H,0.0f);
	stampCone(g,W,H,32,24,16.0f,12.0f);
	for(int y=0;y<H;++y)
		for(int x=0;x<W;++x)
			{
			float d=std::sqrt(float((x-32)*(x-32)+(y-24)*(y-24)));
			if(d<4.0f) g[size_t(y)*size_t(W)+size_t(x)]-=4.0f*(1.0f-d/4.0f)+3.0f;
			}
	GridView v; v.width=W; v.height=H; v.data=g.data();
	CHECK(detectCrater(v,cp,hit));
	CHECK(std::abs(hit.cx-32)<=2&&std::abs(hit.cy-24)<=2);
	CHECK(hit.rimElev-hit.floorElev>=cp.minDepth);
	/* Plain cone (no dip): no crater. */
	std::vector<float> g2=flat(W,H,0.0f);
	stampCone(g2,W,H,32,24,16.0f,12.0f);
	GridView v2; v2.width=W; v2.height=H; v2.data=g2.data();
	CHECK(!detectCrater(v2,cp,hit));
	/* Pit in flat ground (no relief): no crater. */
	std::vector<float> g3=flat(W,H,6.0f);
	for(int y=0;y<H;++y)
		for(int x=0;x<W;++x)
			{
			float d=std::sqrt(float((x-32)*(x-32)+(y-24)*(y-24)));
			if(d<4.0f) g3[size_t(y)*size_t(W)+size_t(x)]-=5.0f*(1.0f-d/4.0f);
			}
	GridView v3; v3.width=W; v3.height=H; v3.data=g3.data();
	CHECK(!detectCrater(v3,cp,hit));
	}

static void testDetectCraterPicksDeepest(void)
	{
	int W=64,H=48;
	CraterParams cp; cp.rimRadiusCells=6; cp.minDepth=2.0f; cp.minRelief=2.0f;
	CraterHit hit;
	/* Left volcano with a shallow summit dip. */
	std::vector<float> g=flat(W,H,0.0f);
	stampCone(g,W,H,16,24,16.0f,12.0f);
	for(int y=0;y<H;++y)
		for(int x=0;x<W;++x)
			{
			float d=std::sqrt(float((x-16)*(x-16)+(y-24)*(y-24)));
			if(d<4.0f) g[size_t(y)*size_t(W)+size_t(x)]-=4.0f*(1.0f-d/4.0f)+3.0f;
			}
	GridView v; v.width=W; v.height=H; v.data=g.data();
	/* Sanity: the shallow crater qualifies on its own. */
	CHECK(detectCrater(v,cp,hit));
	CHECK(std::abs(hit.cx-16)<=2&&std::abs(hit.cy-24)<=2);
	float shallowDepth=hit.rimElev-hit.floorElev;
	CHECK(shallowDepth>=cp.minDepth);
	/* Add a right volcano with a clearly deeper summit dip; it must win
	   even though the left crater is encountered first in scan order. */
	stampCone(g,W,H,48,24,16.0f,12.0f);
	for(int y=0;y<H;++y)
		for(int x=0;x<W;++x)
			{
			float d=std::sqrt(float((x-48)*(x-48)+(y-24)*(y-24)));
			if(d<4.0f) g[size_t(y)*size_t(W)+size_t(x)]-=4.0f*(1.0f-d/4.0f)+5.0f;
			}
	CHECK(detectCrater(v,cp,hit));
	CHECK(std::abs(hit.cx-48)<=2&&std::abs(hit.cy-24)<=2);
	CHECK(hit.rimElev-hit.floorElev>shallowDepth);
	}

static void testDetectTwinPeaks(void)
	{
	int W=64,H=48;
	TwinPeaksParams tp; tp.minProminence=3.0f; tp.maxElevDiff=1.5f;
	tp.minSeparationCells=10; tp.maxSeparationCells=40;
	tp.peakBorderMarginCells=0; /* not under test here */
	TwinPeaksHit hit;
	std::vector<float> g=flat(W,H,0.0f);
	stampCone(g,W,H,20,24,10.0f,9.0f);
	stampCone(g,W,H,44,24,10.0f,8.2f);
	GridView v; v.width=W; v.height=H; v.data=g.data();
	CHECK(detectTwinPeaks(v,tp,hit));
	CHECK(hit.a.elev>=hit.b.elev);
	CHECK(hit.a.x==20&&hit.b.x==44);
	/* Unequal heights: no twin. */
	std::vector<float> g2=flat(W,H,0.0f);
	stampCone(g2,W,H,20,24,10.0f,9.0f);
	stampCone(g2,W,H,44,24,10.0f,4.0f);
	GridView v2; v2.width=W; v2.height=H; v2.data=g2.data();
	CHECK(!detectTwinPeaks(v2,tp,hit));
	/* Single peak: no twin. */
	std::vector<float> g3=flat(W,H,0.0f);
	stampCone(g3,W,H,32,24,10.0f,9.0f);
	GridView v3; v3.width=W; v3.height=H; v3.data=g3.data();
	CHECK(!detectTwinPeaks(v3,tp,hit));
	}

static void testDetectLagoon(void)
	{
	int W=64,H=48;
	LagoonParams lp; lp.minDepth=0.2f; lp.minAreaCells=20; lp.maxAreaCells=2000;
	LagoonHit hit;
	/* Enclosed pool at center. */
	std::vector<float> d=flat(W,H,0.0f);
	for(int y=20;y<28;++y)
		for(int x=28;x<38;++x)
			d[size_t(y)*size_t(W)+size_t(x)]=1.0f;
	GridView v; v.width=W; v.height=H; v.data=d.data();
	CHECK(detectLagoon(v,lp,hit));
	CHECK(hit.areaCells==80);
	CHECK_NEAR(hit.cx,32.5,0.6);
	CHECK_NEAR(hit.cy,23.5,0.6);
	CHECK(!hit.shore.empty()&&hit.shore.size()<=16);
	/* Pool touching the border: not enclosed. */
	std::vector<float> d2=flat(W,H,0.0f);
	for(int y=0;y<8;++y)
		for(int x=10;x<20;++x)
			d2[size_t(y)*size_t(W)+size_t(x)]=1.0f;
	GridView v2; v2.width=W; v2.height=H; v2.data=d2.data();
	CHECK(!detectLagoon(v2,lp,hit));
	/* Too small. */
	std::vector<float> d3=flat(W,H,0.0f);
	d3[24*W+32]=1.0f; d3[24*W+33]=1.0f;
	GridView v3; v3.width=W; v3.height=H; v3.data=d3.data();
	CHECK(!detectLagoon(v3,lp,hit));
	}

static void testFlatAndDeep(void)
	{
	int W=64,H=48;
	FlatParams fp; fp.maxRange=0.5f; fp.borderMarginCells=4;
	std::vector<float> g=flat(W,H,3.0f);
	GridView v; v.width=W; v.height=H; v.data=g.data();
	CHECK(detectFlat(v,fp));
	g[24*W+32]=4.2f; /* a bump breaks flatness */
	CHECK(!detectFlat(v,fp));
	/* border junk inside margin is ignored */
	std::vector<float> g2=flat(W,H,3.0f);
	g2[1*W+1]=9.0f;
	GridView v2; v2.width=W; v2.height=H; v2.data=g2.data();
	CHECK(detectFlat(v2,fp));

	DeepDigHit hit;
	std::vector<float> g3=flat(W,H,3.0f);
	CHECK(!detectDeepDig(v2,-2.0f,hit));
	g3[30*W+40]=-2.5f;
	GridView v3; v3.width=W; v3.height=H; v3.data=g3.data();
	CHECK(detectDeepDig(v3,-2.0f,hit));
	CHECK(hit.x==40&&hit.y==30);
	CHECK_NEAR(hit.elev,-2.5f,1e-5);

	/* Degenerate grid: width<=2*margin leaves no interior window. */
	std::vector<float> gd=flat(8,H,3.0f);
	GridView vd; vd.width=8; vd.height=H; vd.data=gd.data();
	CHECK(!detectFlat(vd,fp));

	/* detectDeepDig scans the full grid, including border cells. */
	std::vector<float> g4=flat(W,H,3.0f);
	g4[0*W+0]=-3.0f;
	GridView v4; v4.width=W; v4.height=H; v4.data=g4.data();
	CHECK(detectDeepDig(v4,-2.0f,hit));
	CHECK(hit.x==0&&hit.y==0);
	}

static void testEngineVolcanoLifecycle(void)
	{
	int W=64,H=48;
	EggEngineConfig ec;
	ec.cooldown[EggVolcano]=30.0;
	ec.rearmClear[EggVolcano]=5.0;
	ec.crater.rimRadiusCells=6; ec.crater.minDepth=2.0f; ec.crater.minRelief=2.0f;
	EggEngine eng(ec);
	/* crater grid from testDetectCrater */
	std::vector<float> g=flat(W,H,0.0f);
	stampCone(g,W,H,32,24,16.0f,12.0f);
	for(int y=0;y<H;++y)
		for(int x=0;x<W;++x)
			{
			float d=std::sqrt(float((x-32)*(x-32)+(y-24)*(y-24)));
			if(d<4.0f) g[size_t(y)*size_t(W)+size_t(x)]-=4.0f*(1.0f-d/4.0f)+3.0f;
			}
	GridView v; v.width=W; v.height=H; v.data=g.data();
	std::vector<float> f=flat(W,H,0.0f);
	GridView vflat0; vflat0.width=W; vflat0.height=H; vflat0.data=f.data();

	std::vector<EggEvent> ev=eng.evaluate(v,0,100.0);
	bool volcanoFired=false;
	for(size_t i=0;i<ev.size();++i) if(ev[i].id==EggVolcano) volcanoFired=true;
	CHECK(volcanoFired);
	/* Immediately again: cooldown, no fire. */
	ev=eng.evaluate(v,0,101.0);
	for(size_t i=0;i<ev.size();++i) CHECK(ev[i].id!=EggVolcano);
	/* After cooldown but crater still present: still no fire (waiting-clear). */
	ev=eng.evaluate(v,0,131.0);
	for(size_t i=0;i<ev.size();++i) CHECK(ev[i].id!=EggVolcano);
	/* Crater removed for >=5s, then rebuilt: fires again. */
	eng.evaluate(vflat0,0,132.0);
	eng.evaluate(vflat0,0,138.0);
	ev=eng.evaluate(v,0,140.0);
	volcanoFired=false;
	for(size_t i=0;i<ev.size();++i) if(ev[i].id==EggVolcano) volcanoFired=true;
	CHECK(volcanoFired);
	}

static void testEngineFlatHold(void)
	{
	int W=64,H=48;
	EggEngineConfig ec;
	ec.flatHold=8.0;
	ec.flat.maxRange=0.5f; ec.flat.borderMarginCells=4;
	/* Disable others so a flat grid doesn't trip DeepDig etc. */
	for(int i=0;i<NumEggs;++i) if(i!=EggFlat) ec.enabled[i]=false;
	EggEngine eng(ec);
	std::vector<float> f=flat(W,H,3.0f);
	GridView v; v.width=W; v.height=H; v.data=f.data();
	CHECK(eng.evaluate(v,0,10.0).empty());   /* starts holding */
	CHECK(eng.evaluate(v,0,14.0).empty());   /* still holding */
	std::vector<EggEvent> ev=eng.evaluate(v,0,18.5); /* >=8s held */
	CHECK(ev.size()==1&&ev[0].id==EggFlat);
	}

int main(void)
	{
	testGridView();
	testFindPeaks();
	testFindPeaksBorderMargin();
	testDetectCrater();
	testDetectCraterPicksDeepest();
	testDetectTwinPeaks();
	testDetectLagoon();
	testFlatAndDeep();
	testEngineVolcanoLifecycle();
	testEngineFlatHold();
	if(g_failures!=0)
		{
		std::printf("%d FAILURES\n",g_failures);
		return 1;
		}
	std::printf("OK\n");
	return 0;
	}
