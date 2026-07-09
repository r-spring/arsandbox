# Easter Eggs First Five (TriggerWatcher + EGG-1..5) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A TriggerWatcher subsystem that detects five sculpted-terrain "easter egg" conditions (crater volcano, twin peaks, enclosed lagoon,全-box flatness, deepest dig) on the live sandbox terrain and fires reversible visual payoffs through existing actuators.

**Architecture:** A pure-logic core (`EggTriggers.{h,cpp}`: grid predicates + an arm/fire/cooldown engine) with zero Vrui/GL dependencies, unit-tested via the existing `tests/run_tests.sh` harness. `Sandbox` wires it in with its own throttled GPU grid readback (clone of the physarum `GridRequest` pattern), ticks the engine at ~1-2 Hz inside `frame()`, and maps fired events to payoffs built ONLY from existing calls (`ShockwaveManager::spawn`, `CrustField::setBand`, `ReactionField::seed`, `ElevationColorMap::setColorCycling`, `AbyssGame::spawnKraken`, `worldLabel`). No new shaders, no new uniforms — the 33-uniform lockstep is untouched.

**Tech Stack:** C++17 (repo style: tabs, Kreylos brace style), Misc::ConfigurationFile knobs, plain-g++ ASan unit tests, synthetic Kinect scenes for E2E.

## Global Constraints

- Product rule: eggs must NEVER add water (`~/src` CLAUDE.md:59). Payoffs are visual/creature only.
- All payoff calls happen on the foreground thread inside `Sandbox::frame()` — same threading model as the control-pipe dispatcher (Sandbox.cpp:2572-2573). Never call them from FrameFilter/HandExtractor callbacks.
- Do not modify any shader or the uniform registration/upload lists (`SurfaceRenderer.cpp:488/541/1140`).
- Unit tests run from THIS checkout: `tests/run_tests.sh` (plain g++, ASan/UBSan, no Vrui).
- Full builds require the space-free checkout: `make config && make -j12 VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make` (path with spaces breaks Vrui make).
- Grid coordinates & radii in config are expressed in CELLS of the water grid (default 640×480; bathymetry vertex grid is (w−1)×(h−1) = 639×479). No world-unit conversion in v1.
- Branch: create `feat/easter-eggs-first5` from the current branch before Task 1. Commit after every task. Pushing is user-gated — do not push.
- Repo indentation is TABS (see any existing file). Keep it.

---

### Task 1: EggTriggers scaffolding + GridView + harness wiring

**Files:**
- Create: `EggTriggers.h`, `EggTriggers.cpp`
- Create: `tests/EggTriggers_test.cpp`
- Modify: `tests/run_tests.sh:17` (SRCS) and `:22` (TESTS)
- Modify: `makefile` — add `EggTriggers.cpp` to `SARNDBOX_SOURCES` (makefile:184 region)

**Interfaces:**
- Produces: `namespace Eggs { struct GridView; }` with `float at(int x,int y) const`, `bool inBounds(int x,int y) const`, members `int width,height; const float* data;` (row-major `data[y*width+x]`).

- [ ] **Step 1: Write the failing test**

```cpp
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

int main(void)
	{
	testGridView();
	if(g_failures!=0)
		{
		std::printf("%d FAILURES\n",g_failures);
		return 1;
		}
	std::printf("OK\n");
	return 0;
	}
```

- [ ] **Step 2: Wire the harness and run to verify it fails**

In `tests/run_tests.sh` change line 17 and line 22:

```bash
SRCS="HandTracker.cpp FistBumpDetector.cpp Shockwave.cpp PhysarumSim.cpp EggTriggers.cpp"
TESTS="HandTracker FistBumpDetector Shockwave PhysarumSim EggTriggers"
```

Run: `tests/run_tests.sh`
Expected: `BUILD FAILED: EggTriggers_test` (EggTriggers.h does not exist yet).

- [ ] **Step 3: Write minimal implementation**

```cpp
/* EggTriggers.h — pure-logic terrain predicates + egg state engine.
   No Vrui/OpenGL includes: unit-testable with plain g++. */
#ifndef EGGTRIGGERS_INCLUDED
#define EGGTRIGGERS_INCLUDED

#include <vector>

namespace Eggs {

struct GridView // Non-owning view of a row-major float grid
	{
	int width,height;
	const float* data;
	float at(int x,int y) const
		{
		return data[size_t(y)*size_t(width)+size_t(x)];
		}
	bool inBounds(int x,int y) const
		{
		return x>=0&&x<width&&y>=0&&y<height;
		}
	};

}

#endif
```

```cpp
/* EggTriggers.cpp */
#include "EggTriggers.h"

namespace Eggs {
/* Implementation arrives with the predicates in Tasks 2-6. */
}
```

Also add `EggTriggers.cpp` to `SARNDBOX_SOURCES` in the makefile (one line, next to `Shockwave.cpp` / `PhysarumSim.cpp` entries near makefile:184).

- [ ] **Step 4: Run tests to verify they pass**

Run: `tests/run_tests.sh`
Expected: `=== Running EggTriggers_test ===` then `OK`, final line `ALL TESTS PASSED`.

- [ ] **Step 5: Commit**

```bash
git checkout -b feat/easter-eggs-first5
git add EggTriggers.h EggTriggers.cpp tests/EggTriggers_test.cpp tests/run_tests.sh makefile
git commit -m "feat(eggs): EggTriggers scaffolding + GridView + test harness wiring"
```

---

### Task 2: Peak finder

**Files:**
- Modify: `EggTriggers.h`, `EggTriggers.cpp`, `tests/EggTriggers_test.cpp`

**Interfaces:**
- Produces: `struct Peak { int x,y; float elev; float prominence; };`
  `std::vector<Peak> findPeaks(const GridView& elev,float minProminence,int minSeparationCells);`
  Peaks are strict local maxima of a (2r+1)² window with r=minSeparationCells/2 (min 1); `prominence` = elev − min elevation sampled on the 16-point ring of radius minSeparationCells (ring points outside the grid are skipped; if ALL are outside, the candidate is dropped). Result sorted by descending elev.

- [ ] **Step 1: Write the failing tests** (append to `tests/EggTriggers_test.cpp`; call from `main`)

```cpp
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
```

- [ ] **Step 2: Run to verify failure** — `tests/run_tests.sh` → `BUILD FAILED: EggTriggers_test` ("findPeaks not declared").

- [ ] **Step 3: Implement**

In `EggTriggers.h` (inside `namespace Eggs`, after GridView):

```cpp
struct Peak
	{
	int x,y;
	float elev;
	float prominence;
	};

std::vector<Peak> findPeaks(const GridView& elev,float minProminence,int minSeparationCells);
```

In `EggTriggers.cpp`:

```cpp
#include <cmath>
#include <algorithm>

namespace Eggs {

namespace {
const int kRingSamples=16;
const double kPi=3.14159265358979323846;
}

std::vector<Peak> findPeaks(const GridView& g,float minProminence,int minSeparationCells)
	{
	std::vector<Peak> result;
	int r=minSeparationCells/2;
	if(r<1) r=1;
	for(int y=0;y<g.height;++y)
		for(int x=0;x<g.width;++x)
			{
			float c=g.at(x,y);
			bool isMax=true;
			for(int dy=-r;dy<=r&&isMax;++dy)
				for(int dx=-r;dx<=r&&isMax;++dx)
					{
					if(dx==0&&dy==0) continue;
					if(!g.inBounds(x+dx,y+dy)) continue;
					if(g.at(x+dx,y+dy)>=c) isMax=false;
					}
			if(!isMax) continue;
			/* Prominence: elev - min on the 16-point ring at minSeparationCells. */
			float ringMin=c;
			int seen=0;
			for(int k=0;k<kRingSamples;++k)
				{
				double a=2.0*kPi*double(k)/double(kRingSamples);
				int sx=x+int(std::lround(std::cos(a)*minSeparationCells));
				int sy=y+int(std::lround(std::sin(a)*minSeparationCells));
				if(!g.inBounds(sx,sy)) continue;
				++seen;
				float s=g.at(sx,sy);
				if(s<ringMin) ringMin=s;
				}
			if(seen==0) continue;
			float prom=c-ringMin;
			if(prom>=minProminence)
				{
				Peak p; p.x=x; p.y=y; p.elev=c; p.prominence=prom;
				result.push_back(p);
				}
			}
	std::sort(result.begin(),result.end(),[](const Peak& a,const Peak& b){return a.elev>b.elev;});
	return result;
	}

}
```

- [ ] **Step 4: Run to verify pass** — `tests/run_tests.sh` → `ALL TESTS PASSED`.

- [ ] **Step 5: Commit** — `git add -A && git commit -m "feat(eggs): findPeaks with ring prominence"`

---

### Task 3: Crater predicate (EGG-1 Volcano)

**Files:**
- Modify: `EggTriggers.h`, `EggTriggers.cpp`, `tests/EggTriggers_test.cpp`

**Interfaces:**
- Produces:
  `struct CraterParams { int rimRadiusCells; float minDepth; float minRelief; };`
  `struct CraterHit { int cx,cy; float rimElev,floorElev; };`
  `bool detectCrater(const GridView& elev,const CraterParams& p,CraterHit& out);`
  Semantics: a cell that is the minimum of its (2R+1)² window, whose 16-point ring at radius R is EVERYWHERE ≥ floor+minDepth (enclosed rim; any ring point off-grid disqualifies), and whose rim mean exceeds the ring mean at 2R by ≥ minRelief (the crater tops a mound — not a pit in flat ground; 2R points off-grid are skipped, ≥8 required). Returns the deepest qualifying crater.

- [ ] **Step 1: Failing tests** (append; call from `main`)

```cpp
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
```

- [ ] **Step 2: Run to verify failure** — `tests/run_tests.sh` → build failure ("detectCrater not declared").

- [ ] **Step 3: Implement**

Header additions:

```cpp
struct CraterParams
	{
	int rimRadiusCells;
	float minDepth;
	float minRelief;
	};

struct CraterHit
	{
	int cx,cy;
	float rimElev,floorElev;
	};

bool detectCrater(const GridView& elev,const CraterParams& p,CraterHit& out);
```

Implementation:

```cpp
bool detectCrater(const GridView& g,const CraterParams& p,CraterHit& out)
	{
	bool found=false;
	float bestDepth=0.0f;
	int R=p.rimRadiusCells;
	for(int y=R;y<g.height-R;++y)
		for(int x=R;x<g.width-R;++x)
			{
			float c=g.at(x,y);
			/* Window minimum check (cheap reject via 4 direct neighbors first): */
			if(g.at(x-1,y)<c||g.at(x+1,y)<c||g.at(x,y-1)<c||g.at(x,y+1)<c) continue;
			bool isMin=true;
			for(int dy=-R;dy<=R&&isMin;++dy)
				for(int dx=-R;dx<=R&&isMin;++dx)
					{
					if(dx==0&&dy==0) continue;
					if(g.inBounds(x+dx,y+dy)&&g.at(x+dx,y+dy)<c) isMin=false;
					}
			if(!isMin) continue;
			/* Rim ring at R: fully enclosed and high enough. */
			float rimMin=3.4e38f,rimSum=0.0f;
			bool enclosed=true;
			for(int k=0;k<kRingSamples;++k)
				{
				double a=2.0*kPi*double(k)/double(kRingSamples);
				int sx=x+int(std::lround(std::cos(a)*R));
				int sy=y+int(std::lround(std::sin(a)*R));
				if(!g.inBounds(sx,sy)) { enclosed=false; break; }
				float s=g.at(sx,sy);
				rimSum+=s;
				if(s<rimMin) rimMin=s;
				}
			if(!enclosed||rimMin-c<p.minDepth) continue;
			float rimMean=rimSum/float(kRingSamples);
			/* Relief: rim mean well above the 2R surroundings. */
			float outSum=0.0f;
			int outSeen=0;
			for(int k=0;k<kRingSamples;++k)
				{
				double a=2.0*kPi*double(k)/double(kRingSamples);
				int sx=x+int(std::lround(std::cos(a)*2*R));
				int sy=y+int(std::lround(std::sin(a)*2*R));
				if(!g.inBounds(sx,sy)) continue;
				outSum+=g.at(sx,sy);
				++outSeen;
				}
			if(outSeen<8) continue;
			if(rimMean-outSum/float(outSeen)<p.minRelief) continue;
			float depth=rimMin-c;
			if(!found||depth>bestDepth)
				{
				found=true; bestDepth=depth;
				out.cx=x; out.cy=y; out.rimElev=rimMean; out.floorElev=c;
				}
			}
	return found;
	}
```

- [ ] **Step 4: Run to verify pass** — `tests/run_tests.sh` → `ALL TESTS PASSED`.
- [ ] **Step 5: Commit** — `git add -A && git commit -m "feat(eggs): crater predicate (EGG-1)"`

---

### Task 4: Twin-peaks predicate (EGG-2)

**Files:**
- Modify: `EggTriggers.h`, `EggTriggers.cpp`, `tests/EggTriggers_test.cpp`

**Interfaces:**
- Produces:
  `struct TwinPeaksParams { float minProminence; float maxElevDiff; int minSeparationCells,maxSeparationCells; };`
  `struct TwinPeaksHit { Peak a,b; };`
  `bool detectTwinPeaks(const GridView& elev,const TwinPeaksParams& p,TwinPeaksHit& out);`
  Semantics: the two tallest peaks from `findPeaks(elev,p.minProminence,p.minSeparationCells)` whose elevation difference ≤ maxElevDiff and whose center distance lies in [min,max] cells. `out.a` is the taller.

- [ ] **Step 1: Failing tests**

```cpp
static void testDetectTwinPeaks(void)
	{
	int W=64,H=48;
	TwinPeaksParams tp; tp.minProminence=3.0f; tp.maxElevDiff=1.5f;
	tp.minSeparationCells=10; tp.maxSeparationCells=40;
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
```

- [ ] **Step 2: Verify failure** — `tests/run_tests.sh` → build failure.

- [ ] **Step 3: Implement**

Header: the two structs + declaration as in Interfaces. Implementation:

```cpp
bool detectTwinPeaks(const GridView& g,const TwinPeaksParams& p,TwinPeaksHit& out)
	{
	std::vector<Peak> ps=findPeaks(g,p.minProminence,p.minSeparationCells);
	for(size_t i=0;i<ps.size();++i)
		for(size_t j=i+1;j<ps.size();++j)
			{
			if(ps[i].elev-ps[j].elev>p.maxElevDiff) break; /* sorted: later j only worse */
			float dx=float(ps[i].x-ps[j].x),dy=float(ps[i].y-ps[j].y);
			float d=std::sqrt(dx*dx+dy*dy);
			if(d>=float(p.minSeparationCells)&&d<=float(p.maxSeparationCells))
				{
				out.a=ps[i]; out.b=ps[j];
				return true;
				}
			}
	return false;
	}
```

- [ ] **Step 4: Verify pass** — `tests/run_tests.sh` → `ALL TESTS PASSED`.
- [ ] **Step 5: Commit** — `git commit -am "feat(eggs): twin-peaks predicate (EGG-2)"`

---

### Task 5: Enclosed-lagoon predicate (EGG-3)

**Files:**
- Modify: `EggTriggers.h`, `EggTriggers.cpp`, `tests/EggTriggers_test.cpp`

**Interfaces:**
- Produces:
  `struct LagoonParams { float minDepth; int minAreaCells,maxAreaCells; };`
  `struct LagoonHit { float cx,cy; int areaCells; std::vector<std::pair<int,int> > shore; };`
  `bool detectLagoon(const GridView& waterDepth,const LagoonParams& p,LagoonHit& out);`
  Semantics: 4-connected components of cells with depth>minDepth; a lagoon is a component touching NO grid border, area within [min,max]. Output: area centroid and up to 16 evenly-sampled shore cells (wet cells with ≥1 dry 4-neighbor). Largest qualifying component wins.

- [ ] **Step 1: Failing tests**

```cpp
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
```

- [ ] **Step 2: Verify failure** — build failure expected.

- [ ] **Step 3: Implement**

```cpp
bool detectLagoon(const GridView& g,const LagoonParams& p,LagoonHit& out)
	{
	const int W=g.width,H=g.height;
	std::vector<signed char> label(size_t(W)*size_t(H),0); /* 0 unvisited, 1 wet-visited */
	std::vector<int> stack;
	bool found=false;
	int bestArea=0;
	for(int y0=0;y0<H;++y0)
		for(int x0=0;x0<W;++x0)
			{
			size_t i0=size_t(y0)*size_t(W)+size_t(x0);
			if(label[i0]!=0||g.data[i0]<=p.minDepth) continue;
			/* Flood-fill this wet component. */
			std::vector<int> cells;
			bool touchesBorder=false;
			label[i0]=1;
			stack.push_back(int(i0));
			while(!stack.empty())
				{
				int i=stack.back(); stack.pop_back();
				cells.push_back(i);
				int x=i%W,y=i/W;
				if(x==0||x==W-1||y==0||y==H-1) touchesBorder=true;
				const int nx[4]={x-1,x+1,x,x},ny[4]={y,y,y-1,y+1};
				for(int k=0;k<4;++k)
					{
					if(!g.inBounds(nx[k],ny[k])) continue;
					size_t ni=size_t(ny[k])*size_t(W)+size_t(nx[k]);
					if(label[ni]==0&&g.data[ni]>p.minDepth)
						{
						label[ni]=1;
						stack.push_back(int(ni));
						}
					}
				}
			int area=int(cells.size());
			if(touchesBorder||area<p.minAreaCells||area>p.maxAreaCells) continue;
			if(found&&area<=bestArea) continue;
			/* Qualifying lagoon: centroid + sampled shore. */
			found=true; bestArea=area;
			double sx=0.0,sy=0.0;
			std::vector<std::pair<int,int> > shoreAll;
			for(size_t c=0;c<cells.size();++c)
				{
				int x=cells[c]%W,y=cells[c]/W;
				sx+=x; sy+=y;
				bool isShore=false;
				const int nx[4]={x-1,x+1,x,x},ny[4]={y,y,y-1,y+1};
				for(int k=0;k<4&&!isShore;++k)
					if(g.inBounds(nx[k],ny[k])&&g.at(nx[k],ny[k])<=p.minDepth)
						isShore=true;
				if(isShore) shoreAll.push_back(std::make_pair(x,y));
				}
			out.areaCells=area;
			out.cx=float(sx/double(area));
			out.cy=float(sy/double(area));
			out.shore.clear();
			size_t step=shoreAll.size()<=16?1:shoreAll.size()/16;
			for(size_t s=0;s<shoreAll.size()&&out.shore.size()<16;s+=step)
				out.shore.push_back(shoreAll[s]);
			}
	return found;
	}
```

Header: structs + declaration as in Interfaces (include `<utility>`).

- [ ] **Step 4: Verify pass** — `tests/run_tests.sh` → `ALL TESTS PASSED`.
- [ ] **Step 5: Commit** — `git commit -am "feat(eggs): enclosed-lagoon predicate (EGG-3)"`

---

### Task 6: Flatness (EGG-4) + deepest-dig (EGG-5) predicates

**Files:**
- Modify: `EggTriggers.h`, `EggTriggers.cpp`, `tests/EggTriggers_test.cpp`

**Interfaces:**
- Produces:
  `struct FlatParams { float maxRange; int borderMarginCells; };`
  `bool detectFlat(const GridView& elev,const FlatParams& p);`  (interior max−min ≤ maxRange)
  `struct DeepDigHit { int x,y; float elev; };`
  `bool detectDeepDig(const GridView& elev,float elevThreshold,DeepDigHit& out);`  (grid-min cell if its elevation ≤ threshold)

- [ ] **Step 1: Failing tests**

```cpp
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
	}
```

- [ ] **Step 2: Verify failure**, then **Step 3: Implement**

```cpp
bool detectFlat(const GridView& g,const FlatParams& p)
	{
	int m=p.borderMarginCells;
	if(g.width<=2*m||g.height<=2*m) return false;
	float lo=3.4e38f,hi=-3.4e38f;
	for(int y=m;y<g.height-m;++y)
		for(int x=m;x<g.width-m;++x)
			{
			float v=g.at(x,y);
			if(v<lo) lo=v;
			if(v>hi) hi=v;
			if(hi-lo>p.maxRange) return false;
			}
	return true;
	}

bool detectDeepDig(const GridView& g,float elevThreshold,DeepDigHit& out)
	{
	bool found=false;
	for(int y=0;y<g.height;++y)
		for(int x=0;x<g.width;++x)
			{
			float v=g.at(x,y);
			if(v<=elevThreshold&&(!found||v<out.elev))
				{
				found=true;
				out.x=x; out.y=y; out.elev=v;
				}
			}
	return found;
	}
```

- [ ] **Step 4: Verify pass** — `tests/run_tests.sh` → `ALL TESTS PASSED`.
- [ ] **Step 5: Commit** — `git commit -am "feat(eggs): flatness + deep-dig predicates (EGG-4/5)"`

---

### Task 7: EggEngine state machine

**Files:**
- Modify: `EggTriggers.h`, `EggTriggers.cpp`, `tests/EggTriggers_test.cpp`

**Interfaces:**
- Produces (all in `namespace Eggs`):

```cpp
enum EggId { EggVolcano=0,EggTwinPeaks,EggLagoon,EggFlat,EggDeepDig,NumEggs };

struct EggEvent
	{
	EggId id;
	float x,y;      /* primary location, grid cells (Flat: grid center) */
	float x2,y2;    /* secondary location (TwinPeaks peak b), else 0 */
	float value;    /* crater depth / lagoon area / min elev / 0 */
	float value2;   /* Volcano only: rim elevation (crust band center), else 0 */
	std::vector<std::pair<int,int> > shore; /* Lagoon only */
	};

struct EggEngineConfig
	{
	bool enabled[NumEggs];          /* default all true */
	double cooldown[NumEggs];       /* sec after fire before re-arm check; default 120 */
	double rearmClear[NumEggs];     /* sec predicate must be FALSE to re-arm; default 10 */
	double flatHold;                /* sec flatness must persist to fire; default 8 */
	CraterParams crater;            /* defaults: {6,1.5f,2.0f} */
	TwinPeaksParams twins;          /* defaults: {2.5f,1.0f,60,300} */
	LagoonParams lagoon;            /* defaults: {0.3f,400,40000} */
	FlatParams flat;                /* defaults: {1.0f,40} */
	float deepDigThreshold;         /* elevation units; default -8.0f */
	EggEngineConfig(void);          /* fills the defaults above */
	};

class EggEngine
	{
	public:
	EggEngine(const EggEngineConfig& cfg);
	/* waterDepth may be null (water sim off): Lagoon is skipped. */
	std::vector<EggEvent> evaluate(const GridView& elev,const GridView* waterDepth,double now);
	const char* stateName(EggId id) const; /* "armed"|"cooldown"|"waiting-clear"|"holding"|"disabled" */
	void setEnabled(EggId id,bool enabled);
	private:
	EggEngineConfig config;
	enum State { Armed,Cooldown,WaitingClear } state[NumEggs];
	double stateTime[NumEggs];      /* Cooldown: until; WaitingClear: clear-since */
	double flatSince;               /* <0 = not currently flat */
	};
```

  Lifecycle per egg: `Armed` → (predicate true → emit event) → `Cooldown` until `now≥stateTime` → `WaitingClear` (predicate must stay false for `rearmClear` continuous seconds) → `Armed`. Flat additionally requires the predicate true continuously for `flatHold` before firing.

- [ ] **Step 1: Failing tests**

```cpp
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
```

- [ ] **Step 2: Verify failure**, then **Step 3: Implement**

`EggEngineConfig::EggEngineConfig` fills every default from the Interfaces block. `EggEngine::evaluate` skeleton:

```cpp
EggEngineConfig::EggEngineConfig(void)
	{
	for(int i=0;i<NumEggs;++i)
		{
		enabled[i]=true;
		cooldown[i]=120.0;
		rearmClear[i]=10.0;
		}
	flatHold=8.0;
	crater.rimRadiusCells=6; crater.minDepth=1.5f; crater.minRelief=2.0f;
	twins.minProminence=2.5f; twins.maxElevDiff=1.0f;
	twins.minSeparationCells=60; twins.maxSeparationCells=300;
	lagoon.minDepth=0.3f; lagoon.minAreaCells=400; lagoon.maxAreaCells=40000;
	flat.maxRange=1.0f; flat.borderMarginCells=40;
	deepDigThreshold=-8.0f;
	}

EggEngine::EggEngine(const EggEngineConfig& cfg)
	:config(cfg),flatSince(-1.0)
	{
	for(int i=0;i<NumEggs;++i)
		{
		state[i]=Armed;
		stateTime[i]=0.0;
		}
	}

std::vector<EggEvent> EggEngine::evaluate(const GridView& elev,const GridView* waterDepth,double now)
	{
	std::vector<EggEvent> fired;
	for(int i=0;i<NumEggs;++i)
		{
		EggId id=EggId(i);
		if(!config.enabled[i]) continue;
		/* Evaluate this egg's predicate: */
		bool hit=false;
		EggEvent e;
		e.id=id; e.x=e.y=e.x2=e.y2=0.0f; e.value=0.0f;
		switch(id)
			{
			case EggVolcano:
				{
				CraterHit h;
				if(detectCrater(elev,config.crater,h))
					{
					hit=true;
					e.x=float(h.cx); e.y=float(h.cy);
					e.value=h.rimElev-h.floorElev;
					e.value2=h.rimElev;
					}
				break;
				}
			case EggTwinPeaks:
				{
				TwinPeaksHit h;
				if(detectTwinPeaks(elev,config.twins,h))
					{
					hit=true;
					e.x=float(h.a.x); e.y=float(h.a.y);
					e.x2=float(h.b.x); e.y2=float(h.b.y);
					}
				break;
				}
			case EggLagoon:
				{
				LagoonHit h;
				if(waterDepth!=0&&detectLagoon(*waterDepth,config.lagoon,h))
					{
					hit=true;
					e.x=h.cx; e.y=h.cy;
					e.value=float(h.areaCells);
					e.shore=h.shore;
					}
				break;
				}
			case EggFlat:
				{
				if(detectFlat(elev,config.flat))
					{
					if(flatSince<0.0) flatSince=now;
					if(now-flatSince>=config.flatHold)
						{
						hit=true;
						e.x=float(elev.width)*0.5f;
						e.y=float(elev.height)*0.5f;
						}
					}
				else
					flatSince=-1.0;
				break;
				}
			case EggDeepDig:
				{
				DeepDigHit h;
				if(detectDeepDig(elev,config.deepDigThreshold,h))
					{
					hit=true;
					e.x=float(h.x); e.y=float(h.y);
					e.value=h.elev;
					}
				break;
				}
			default:
				break;
			}
		/* Advance the lifecycle: */
		switch(state[i])
			{
			case Armed:
				if(hit)
					{
					fired.push_back(e);
					state[i]=Cooldown;
					stateTime[i]=now+config.cooldown[i];
					if(id==EggFlat) flatSince=-1.0;
					}
				break;
			case Cooldown:
				if(now>=stateTime[i])
					{
					state[i]=WaitingClear;
					stateTime[i]=now;
					}
				break;
			case WaitingClear:
				if(hit)
					stateTime[i]=now; /* still present: reset clear timer */
				else if(now-stateTime[i]>=config.rearmClear[i])
					state[i]=Armed;
				break;
			}
		}
	return fired;
	}

const char* EggEngine::stateName(EggId id) const
	{
	if(!config.enabled[id]) return "disabled";
	switch(state[id])
		{
		case Armed: return id==EggFlat&&flatSince>=0.0?"holding":"armed";
		case Cooldown: return "cooldown";
		case WaitingClear: return "waiting-clear";
		}
	return "?";
	}

void EggEngine::setEnabled(EggId id,bool enabled)
	{
	config.enabled[id]=enabled;
	}
```

- [ ] **Step 4: Verify pass** — `tests/run_tests.sh` → `ALL TESTS PASSED` (all 5 test binaries).
- [ ] **Step 5: Commit** — `git commit -am "feat(eggs): EggEngine arm/fire/cooldown/re-arm state machine"`

---

### Task 8: Sandbox wiring — cfg, readback, tick, pipe commands (log-only payoffs)

**Files:**
- Modify: `Sandbox.h` (members, after the physarum block ~Sandbox.h:317)
- Modify: `Sandbox.cpp` (cfg parse ~:914-931 region; alloc ~:1466 region; frame tick after the physarum readback block ~:2532-2562; display drain next to the physarum drain ~:3397-3415; pipe parser new branches in the :2650-3287 chain)
- Modify: `etc/SARndbox.cfg` (commented eggs knobs, next to the physarum block ~:108)

**Interfaces:**
- Consumes: `Eggs::EggEngine`, `Eggs::EggEngineConfig`, `Eggs::GridView`, `Eggs::EggEvent` (Task 7).
- Produces: members used by Task 9: `Eggs::EggEngine* eggEngine`, `GLfloat* eggBathymetry`, `GLfloat* eggWaterLevel`, `GLfloat* eggWaterDepth`, `GridRequest eggGridRequest`, `double eggNextScanTime`, `bool eggGridsFresh`, `double eggScanInterval`, `void dispatchEggPayoff(const Eggs::EggEvent&)` (log-only in this task).

- [ ] **Step 1: Members** (`Sandbox.h`, include `"EggTriggers.h"`, after physarum members):

```cpp
	/* Easter-egg trigger watcher: */
	Eggs::EggEngine* eggEngine; // Egg trigger engine; null if disabled
	double eggScanInterval; // Seconds between egg readback/evaluations
	mutable GridRequest eggGridRequest; // One-in-flight readback for egg grids
	GLfloat* eggBathymetry; // (w-1)x(h-1) vertex-centered elevation for egg predicates
	GLfloat* eggWaterLevel; // w*h water surface height
	GLfloat* eggWaterDepth; // (w-1)x(h-1) water depth derived on drain
	double eggNextScanTime; // Next application time to request grids / evaluate
	bool eggGridsFresh; // True when a completed readback awaits evaluation
	void dispatchEggPayoff(const Eggs::EggEvent& event); // Fire an egg's visual payoff
```

- [ ] **Step 2: Config parse + construction** (`Sandbox.cpp` constructor; follow the physarum knob pattern at :901-914 and apply pattern at :1453-1466):

```cpp
	/* Easter-egg watcher configuration: */
	bool eggsEnabled=cfg.retrieveValue<bool>("./eggsEnabled",false);
	eggScanInterval=cfg.retrieveValue<double>("./eggScanInterval",0.75);
	Eggs::EggEngineConfig eggCfg;
	eggCfg.crater.rimRadiusCells=cfg.retrieveValue<int>("./eggCraterRimRadius",6);
	eggCfg.crater.minDepth=GLfloat(cfg.retrieveValue<double>("./eggCraterMinDepth",1.5));
	eggCfg.crater.minRelief=GLfloat(cfg.retrieveValue<double>("./eggCraterMinRelief",2.0));
	eggCfg.deepDigThreshold=GLfloat(cfg.retrieveValue<double>("./eggDeepDigThreshold",-8.0));
	eggCfg.flatHold=cfg.retrieveValue<double>("./eggFlatHold",8.0);
```

and in the "apply" region (only when the water table exists, mirroring physarum buffer allocation at :1464-1466):

```cpp
	eggEngine=0;
	eggBathymetry=eggWaterLevel=eggWaterDepth=0;
	eggNextScanTime=0.0;
	eggGridsFresh=false;
	if(eggsEnabled&&waterTable!=0)
		{
		const WaterTable2::Size& wsize=waterTable->getSize();
		eggBathymetry=new GLfloat[(wsize[0]-1)*(wsize[1]-1)];
		eggWaterLevel=new GLfloat[wsize[0]*wsize[1]];
		eggWaterDepth=new GLfloat[(wsize[0]-1)*(wsize[1]-1)];
		eggEngine=new Eggs::EggEngine(eggCfg);
		}
```

(Use the exact same size accessor the physarum allocations at Sandbox.cpp:1464-1466 use — copy their expressions verbatim; free all four in the destructor next to the physarum frees.)

- [ ] **Step 3: Frame tick** (in `Sandbox::frame()`, immediately after the physarum readback block that ends near :2562, using its throttle idiom from :2538-2541):

```cpp
	/* Easter-egg watcher: request grids and evaluate on a slow cadence: */
	if(eggEngine!=0)
		{
		double now=Vrui::getApplicationTime();
		if(eggGridsFresh)
			{
			eggGridsFresh=false;
			const WaterTable2::Size& wsize=waterTable->getSize();
			Eggs::GridView elev;
			elev.width=int(wsize[0]-1);
			elev.height=int(wsize[1]-1);
			elev.data=eggBathymetry;
			Eggs::GridView depth;
			depth.width=elev.width;
			depth.height=elev.height;
			depth.data=eggWaterDepth;
			std::vector<Eggs::EggEvent> fired=eggEngine->evaluate(elev,&depth,now);
			for(std::vector<Eggs::EggEvent>::iterator fIt=fired.begin();fIt!=fired.end();++fIt)
				dispatchEggPayoff(*fIt);
			}
		if(now>=eggNextScanTime)
			{
			if(eggGridRequest.requestGrids(eggBathymetry,eggWaterLevel,0,0,0))
				eggNextScanTime=now+eggScanInterval;
			}
		}
```

(Match `requestGrids`'s real signature from Sandbox.h:156 — same call shape as the physarum request at :2540, with no callback; instead the drain sets `eggGridsFresh`, next step.)

- [ ] **Step 4: Display drain** (next to the physarum drain at :3397-3415; identical structure):

```cpp
	{
	GridRequest::Request req=eggGridRequest.getRequest();
	if(req.isValid())
		{
		waterTable->readBathymetryTexture(contextData,...,eggBathymetry);
		waterTable->readQuantityTexture(contextData,...,GL_RED,eggWaterLevel);
		/* Derive per-vertex water depth exactly as the physarum drain does at :3415: */
		...copy the :3404-3420 conversion loop, writing eggWaterDepth...
		eggGridsFresh=true;
		}
	}
```

Copy the physarum drain block verbatim (argument lists included) and substitute the egg buffers + `eggGridsFresh=true;` for the physarum completion callback. The `...` above MUST be resolved by copying :3400-3420 — the drain is deliberately a clone, not new logic.

- [ ] **Step 5: Log-only dispatch + pipe commands.** Add to `Sandbox.cpp`:

```cpp
void Sandbox::dispatchEggPayoff(const Eggs::EggEvent& event)
	{
	static const char* names[Eggs::NumEggs]={"Volcano","TwinPeaks","Lagoon","Flat","DeepDig"};
	Misc::formattedLogNote("Sandbox: easter egg %s fired at (%.1f, %.1f), value %.2f",names[event.id],event.x,event.y,event.value);
	}
```

Pipe branches (append to the parser chain before its final else, near :3287, following the crust on|off shape at :3061):

```cpp
				else if(isToken(tokens[0],"eggs"))
					{
					if(tokens.size()==2&&eggEngine!=0)
						for(int i=0;i<Eggs::NumEggs;++i)
							eggEngine->setEnabled(Eggs::EggId(i),isToken(tokens[1],"on"));
					}
				else if(isToken(tokens[0],"eggStatus"))
					{
					if(eggEngine!=0)
						{
						static const char* names[Eggs::NumEggs]={"Volcano","TwinPeaks","Lagoon","Flat","DeepDig"};
						for(int i=0;i<Eggs::NumEggs;++i)
							Misc::formattedLogNote("Sandbox: egg %s: %s",names[i],eggEngine->stateName(Eggs::EggId(i)));
						}
					}
				else if(isToken(tokens[0],"eggFire"))
					{
					if(tokens.size()==2&&eggEngine!=0)
						{
						int id=atoi(tokens[1].c_str());
						if(id>=0&&id<Eggs::NumEggs)
							{
							Eggs::EggEvent e;
							e.id=Eggs::EggId(id);
							e.x=320.0f; e.y=240.0f; e.x2=e.y2=0.0f; e.value=0.0f;
							dispatchEggPayoff(e);
							}
						}
					}
```

Add commented knobs to `etc/SARndbox.cfg` next to the physarum block:

```
	# Easter-egg trigger watcher (off by default):
	# eggsEnabled true
	# eggScanInterval 0.75
	# eggCraterRimRadius 6
	# eggCraterMinDepth 1.5
	# eggCraterMinRelief 2.0
	# eggDeepDigThreshold -8.0
	# eggFlatHold 8.0
```

- [ ] **Step 6: Unit tests still pass** — `tests/run_tests.sh` → `ALL TESTS PASSED`.

- [ ] **Step 7: Full build** (space-free checkout): `make -j12 VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make`
Expected: clean build. Then smoke: `tools/run-synth.sh` with `eggsEnabled true` in cfg, `echo eggStatus > bin/pipe.fifo`, expect five `egg ...: armed` log lines.

- [ ] **Step 8: Commit** — `git add -A && git commit -m "feat(eggs): Sandbox wiring — cfg, throttled readback, engine tick, pipe commands"`

---

### Task 9: Real payoffs with cached-prior-state reverts

**Files:**
- Modify: `Sandbox.h` (revert members), `Sandbox.cpp` (payoff dispatch + revert ticks + two pipe-branch caches)

**Interfaces:**
- Consumes: all Task 8 members; existing actuators: `shockwaveManager->spawn(FistBump::BumpEvent,double)` (programmatic-injection example Sandbox.cpp:2820-2824), `rdWipeAtWorld` (:2825), `reactionField->seed(x,y,r)` (:3081), `crustField->setBand(c,w)` (:3031) / `setBloomTime(t)` (:3041), `elevationColorMap->setColorCycling(b,s)` (:2800), `abyssGame->spawnWhale/spawnKraken` (:3203/:3208), the worldLabel block (:2875-2882).
- Produces: fully working EGG-1..5 payoffs; members `double eggVolcanoRevertTime, eggFlatRevertTime, eggKrakenDespawnTime, eggPulseNextTime; int eggPulseCount; float eggPulseAx,eggPulseAy,eggPulseBx,eggPulseBy; float lastCrustBandCenter,lastCrustBandWidth; bool lastColorCycleOn; float lastColorCycleSpeed;`

- [ ] **Step 1: Cache prior state in the two pipe branches.** In the `crustBand` branch (:3024-3031), after the successful `setBand` call add `lastCrustBandCenter=...; lastCrustBandWidth=...;` (the same two values just passed). In the `colorCycle` branch (:2785-2800), after `setColorCycling` add `lastColorCycleOn=...; lastColorCycleSpeed=...;`. Initialize all four in the constructor to the values those systems start with (crust: the cfg-applied band from :1433-1436; colorCycle: `false, 0`).

- [ ] **Step 2: Payoff implementations.** Replace the log-only `dispatchEggPayoff` body with a switch. Shared helper first:

```cpp
namespace {

/* Convert egg-grid cell coords to the same world position construction the
   waveBurst command uses (Sandbox.cpp:2820): lerp the water-table domain by
   the cell fraction. Copy the domain accessor exactly as :2820 obtains it. */
FistBump::BumpEvent makeEggBump(WaterTable2* waterTable,float gx,float gy,int gw,int gh,float strength)
	{
	FistBump::BumpEvent e;
	/* ...copy the :2820-2824 construction, replacing the domain-center
	   fractions (0.5,0.5) with (gx+0.5f)/gw and (gy+0.5f)/gh, and the
	   default strength with `strength`... */
	return e;
	}

}
```

(The `...` is resolved by transplanting the literal :2820-2824 statements — the helper exists so all five payoffs share one verified coordinate path.)

Dispatch (each case ends with the worldLabel pattern of :2875-2882 with the shown text and 7.0 s):

```cpp
void Sandbox::dispatchEggPayoff(const Eggs::EggEvent& event)
	{
	double now=Vrui::getApplicationTime();
	const WaterTable2::Size& wsize=waterTable->getSize();
	int gw=int(wsize[0]-1),gh=int(wsize[1]-1);
	switch(event.id)
		{
		case Eggs::EggVolcano:
			{
			shockwaveManager->spawn(makeEggBump(waterTable,event.x,event.y,gw,gh,1.0f),now);
			if(crustField!=0)
				{
				crustField->setBand(event.value2,2.0f); /* ember band at the crater rim elevation */
				crustField->setBloomTime(4.0f);
				eggVolcanoRevertTime=now+30.0;
				}
			/* worldLabel "The mountain awakens" */
			break;
			}
		case Eggs::EggTwinPeaks:
			{
			eggPulseAx=event.x; eggPulseAy=event.y;
			eggPulseBx=event.x2; eggPulseBy=event.y2;
			eggPulseCount=6;
			eggPulseNextTime=now;
			if(reactionField!=0)
				{
				reactionField->seed(event.x,event.y,4.0f);
				reactionField->seed(event.x2,event.y2,4.0f);
				}
			/* worldLabel "The twin summits answer" */
			break;
			}
		case Eggs::EggLagoon:
			{
			if(reactionField!=0)
				for(size_t i=0;i<event.shore.size();++i)
					reactionField->seed(GLfloat(event.shore[i].first),GLfloat(event.shore[i].second),2.0f);
			if(crustField!=0)
				crustField->setBloomTime(3.0f);
			/* worldLabel "Atoll discovered" */
			break;
			}
		case Eggs::EggFlat:
			{
			lastColorCycleOnBeforeEgg=lastColorCycleOn;      /* see Step 3 members */
			lastColorCycleSpeedBeforeEgg=lastColorCycleSpeed;
			elevationColorMap->setColorCycling(true,0.05f);
			eggFlatRevertTime=now+60.0;
			shockwaveManager->spawn(makeEggBump(waterTable,event.x,event.y,gw,gh,0.3f),now);
			/* worldLabel "Stillness" */
			break;
			}
		case Eggs::EggDeepDig:
			{
			shockwaveManager->spawn(makeEggBump(waterTable,event.x,event.y,gw,gh,0.8f),now);
			if(abyssGame!=0)
				{
				abyssGame->spawnKraken();
				eggKrakenDespawnTime=now+20.0;
				}
			/* worldLabel "...something stirs below..." */
			break;
			}
		default:
			break;
		}
	}
```

The two `...` blocks are close-range fill-ins with everything needed in scope: volcano band center is `event carries value=rimElev-floorElev` and the bathymetry min at (x,y) — pass rim elevation through `EggEvent` by ALSO storing `e.value2=rimElev` (add `float value2;` to `EggEvent` in Task 7's header now if missed — keep types consistent). `crustField->setBand(e.value2,2.0f)`.

- [ ] **Step 3: Revert ticks.** Members per Interfaces plus `bool lastColorCycleOnBeforeEgg; float lastColorCycleSpeedBeforeEgg;`. In `frame()` right after the egg tick block:

```cpp
		if(eggVolcanoRevertTime>0.0&&now>=eggVolcanoRevertTime)
			{
			eggVolcanoRevertTime=0.0;
			if(crustField!=0)
				crustField->setBand(lastCrustBandCenter,lastCrustBandWidth);
			}
		if(eggFlatRevertTime>0.0&&now>=eggFlatRevertTime)
			{
			eggFlatRevertTime=0.0;
			elevationColorMap->setColorCycling(lastColorCycleOnBeforeEgg,lastColorCycleSpeedBeforeEgg);
			}
		if(eggKrakenDespawnTime>0.0&&now>=eggKrakenDespawnTime)
			{
			eggKrakenDespawnTime=0.0;
			if(abyssGame!=0)
				abyssGame->setCounts(/* the configured whale count from the cfg block at :923-931 */,0);
			}
		if(eggPulseCount>0&&now>=eggPulseNextTime)
			{
			bool a=(eggPulseCount%2)==0;
			shockwaveManager->spawn(makeEggBump(waterTable,a?eggPulseAx:eggPulseBx,a?eggPulseAy:eggPulseBy,gw,gh,0.4f),now);
			--eggPulseCount;
			eggPulseNextTime=now+1.0;
			}
```

(Verify `setCounts`'s parameter names at AbyssGame.h:96 — restore the cfg-configured whale count and zero krakens; trim happens in `AbyssGame::update` at AbyssGame.cpp:2178.)

- [ ] **Step 4: Verify.** `tests/run_tests.sh` (still green) + full build in the space-free checkout + synth smoke: `SYNTH_SCENE=islands tools/run-synth.sh`, then `echo "eggFire 0" > bin/pipe.fifo` — expect shockwave + label on screen and the log line.

- [ ] **Step 5: Commit** — `git add -A && git commit -m "feat(eggs): real payoffs for EGG-1..5 with cached-state reverts"`

---

### Task 10: Synthetic scenes + E2E runbook

**Files:**
- Modify: `tools/synth-kinect.cpp` (scene fns near :232-294; selector bools :295-297; routing :358-360; comment :294)
- Modify: `tools/run-synth.sh:36-38` (scene list comment/default)
- Modify: `AR-Sandbox-KnowledgeBase.md` §5 (three pipe commands) and `CLAUDE.md:27-32` pipe list (one line: `eggs on|off`, `eggStatus`, `eggFire <0-4>`)

**Interfaces:**
- Consumes: scene-function pattern `static double islandsElevation(int x,int y)` (synth-kinect.cpp:232).

- [ ] **Step 1: Add four scene functions** (same units/ranges as `islandsElevation` — copy its amplitude conventions):

```cpp
static double craterElevation(int x,int y)
	{
	/* Big central cone with a summit dip — must satisfy the default
	   CraterParams {rim 6 cells, depth 1.5, relief 2.0} after depth mapping. */
	double dx=double(x)-320.0,dy=double(y)-240.0;
	double d=std::sqrt(dx*dx+dy*dy);
	double h=(1.0-d/180.0);
	if(h<0.0) h=0.0;
	double e=h*10.0;
	if(d<24.0) e-=(1.0-d/24.0)*4.0;
	return e;
	}

static double twinPeaksElevation(int x,int y)
	{
	double e1=(1.0-std::sqrt((x-200.0)*(x-200.0)+(y-240.0)*(y-240.0))/120.0)*9.0;
	double e2=(1.0-std::sqrt((x-440.0)*(x-440.0)+(y-240.0)*(y-240.0))/120.0)*8.6;
	double e=e1>e2?e1:e2;
	return e>0.0?e:0.0;
	}

static double flatElevation(int,int)
	{
	return 2.0;
	}

static double deepPitElevation(int x,int y)
	{
	double dx=double(x)-320.0,dy=double(y)-240.0;
	double d=std::sqrt(dx*dx+dy*dy);
	return d<30.0?-10.0*(1.0-d/30.0):0.0;
	}
```

- [ ] **Step 2: Route them.** Add bools next to :295-297 (`bool crater=strcmp(scene,"crater")==0;` etc. — copy the existing pattern exactly) and extend the baseRaw selection at :358-360 with the four scenes. Update the scene-list comments (synth-kinect.cpp:294, run-synth.sh:36).

- [ ] **Step 3: Docs.** KB §5: add the three commands with one-line semantics; CLAUDE.md pipe list: append `eggs`/`eggStatus`/`eggFire` to the existing command enumeration (the KB edit auto-regenerates the .odt via the PostToolUse hook — do not touch the .odt).

- [ ] **Step 4: E2E verification** (space-free checkout):

```bash
SYNTH_SCENE=crater tools/run-synth.sh      # expect "easter egg Volcano fired" in log within ~30 s
SYNTH_SCENE=twinpeaks tools/run-synth.sh   # expect TwinPeaks fire + alternating pulses
SYNTH_SCENE=flat tools/run-synth.sh        # expect Flat fire after ~8 s hold, colorCycle revert after 60 s
SYNTH_SCENE=deeppit tools/run-synth.sh     # expect DeepDig fire (+ kraken if abyss on)
echo eggStatus > bin/pipe.fifo             # expect cooldown/waiting-clear states after fires
```

Lagoon E2E needs poured water: run `SYNTH_SCENE=crater`, use the rain tool to fill the crater, expect Lagoon fire (the crater bowl is an enclosed pool).

- [ ] **Step 5: Commit** — `git add -A && git commit -m "feat(eggs): synth scenes + docs for egg E2E testing"`

---

## Self-review notes (already applied)

- `EggEvent.value2` (volcano rim elevation) is defined in Task 7 and consumed by Task 9's `setBand(event.value2,2.0f)` — consistent.
- `waterTable->getSize()` appears in Tasks 8/9 as shorthand — the authoritative instruction is Task 8 Step 2: copy the size expressions the physarum allocations use at Sandbox.cpp:1464-1466 verbatim, whatever the accessor is named.
- Two deliberate copy-don't-invent blocks (Task 8 Step 4 drain, Task 9 `makeEggBump`) transplant verified code (Sandbox.cpp:3400-3420 and :2820-2824) rather than restating it here — line refs were independently verified this session (.ultra/eggs-first5/t2.out, overseer-passed).
- Grid dims: predicates run on the (w−1)×(h−1) bathymetry vertex grid; reaction seeds take water-grid texel coords — the ±half-cell offset is visually irrelevant at 640×480.
- EGG-4's cached colorCycle only tracks pipe-set state; a GUI-set cycle would be reverted to the last pipe value (acceptable v1 caveat, noted here deliberately).
