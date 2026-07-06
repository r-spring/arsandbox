# Physarum Living Network Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add an ambient slime-mold (Physarum) trail-network overlay to SARndbox that grows toward terrain basins (amplified by standing water), is hard-gated out of deep water and off the peaks, and renders as a two-color (chartreuse→violet) duotone by network age.

**Architecture:** A pure-logic simulation class (`Physarum::Sim` — no Vrui/GL dependency, unit-tested like `Shockwave`) owns agents, the trail field, and node detection entirely on the CPU. A thin `GLObject` wrapper (`PhysarumField`) uploads the finished trail buffer to a single GPU texture each frame (no ping-pong, no GPU-side simulation) and exposes it to `SurfaceRenderer` exactly like `ReactionField` does. Terrain elevation and water depth reach the CPU via the same throttled, mutex-guarded `GridRequest`/`WaterTable2::readBathymetryTexture`/`readQuantityTexture` mechanism already proven for the abyss creatures' terrain hint — no new readback pattern, no per-frame stall.

**Tech Stack:** C++17, OpenGL 1.x/ARB extensions (`GL_TEXTURE_RECTANGLE_ARB`, `GL_RGBA32F`), Vrui/GLObject, legacy GLSL 1.10/1.20 (`texture2DRect`, no `#version`).

## Global Constraints

- No compute shaders, no SSBOs, no `#version` in any `.fs`/`.vs` file — legacy GLSL 1.10/1.20 only (`texture2DRect`, decimal float literals).
- `PhysarumSim.h`/`PhysarumSim.cpp` must have **zero Vrui/OpenGL includes** — plain C++17/STL only, so `tests/run_tests.sh` can compile them standalone with `g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined`.
- The app must never call `addWater` or otherwise inject water automatically — Physarum only reads elevation/water depth.
- Elevation gate defaults: `physarumElevMin` = **-1 cm**, `physarumElevMax` tuned per scene (start a few cm below the current peak band) — both expressed in the same `cm * sf` world-unit convention as `rdElevMin`/`rdElevMax`.
- Uniform lockstep: `SurfaceRenderer`'s shared shader `setNumUniforms` is currently **31** with `reactionSampler` as the last-registered uniform inside the water block — Physarum's `physarumSampler` takes the next slot, bumping the count to **32**. Registration order and upload order must match exactly, 1:1.
- Every new pure-logic function gets a real `CHECK`/`CHECK_NEAR`-style test in `tests/`, wired into `tests/run_tests.sh`'s `SRCS`/`TESTS` lists — mirroring `Shockwave.h`/`Shockwave.cpp`/`Shockwave_test.cpp` exactly.
- GL-integration code (texture creation, Sandbox wiring, shader files) has no automated test harness in this codebase (confirmed: `tools/verify-synth.cpp` is a manual-inspection printf tool, not an assertion test) — its verification step is "the full app builds" and, at the end of the plan, a live synth-harness check. Say so explicitly in each such task rather than inventing a fake assertion.

---

## File Structure

| File | Responsibility |
|---|---|
| `PhysarumSim.h` / `PhysarumSim.cpp` (new) | Pure-logic simulation: `Node`/`Basin` types, `capNodes`, `findBasins`, `diffuseAndDecay`, `updateAge`, `steerHeading`, `isWalkable`, and the composing `Sim` class (agents, trail buffers, `step()`). No GL/Vrui. |
| `tests/PhysarumSim_test.cpp` (new) | Unit + small integration tests for everything in `PhysarumSim.*`. |
| `PhysarumField.h` / `PhysarumField.cpp` (new) | `GLObject` wrapper: owns a `Physarum::Sim`, creates/uploads a single `GL_RGBA32F` texture (R=density, G=age), exposes `bindStateTexture()` like `ReactionField`. |
| `share/Shaders/SurfaceAddPhysarum.fs` (new) | Composite shader function `addPhysarumColor()` — duotone palette lookup. |
| `Sandbox.h` (modify) | Forward decl, `physarumField` member, `physarumGridRequest`/buffer members, cfg-derived fields. |
| `Sandbox.cpp` (modify) | cfg reads, construction (mirrors `reactionField`), throttled `GridRequest` issue + drain, per-frame `step()`/`updateTexture()` calls, node-detection tick, control-pipe verbs, destructor cleanup. |
| `SurfaceRenderer.h` / `SurfaceRenderer.cpp` (modify) | `physarumField` member, `setPhysarumField()`, uniform registration/upload, `addPhysarumColor()` composite call. |
| `makefile` (modify) | Add `PhysarumSim.cpp` and `PhysarumField.cpp` to `SARNDBOX_SOURCES`. |
| `etc/SARndbox.cfg` (modify) | New `physarum*` config block. |
| `tests/run_tests.sh` (modify) | Add `PhysarumSim` to `SRCS`/`TESTS`. |

---

### Task 1: `PhysarumSim` core — `Node`, `Config`, `capNodes`, `isWalkable`

**Files:**
- Create: `PhysarumSim.h`
- Create: `PhysarumSim.cpp`
- Test: `tests/PhysarumSim_test.cpp`
- Modify: `tests/run_tests.sh`

**Interfaces:**
- Produces: `namespace Physarum { struct Vec2{double x,y;}; struct Node{Vec2 pos;double strength;}; struct Config{...}; std::vector<Node> capNodes(const std::vector<Node>&,int maxCount); bool isWalkable(float elevation,float waterDepth,double elevMin,double elevMax,double wetDepthThreshold); }` — every later task in this plan calls these exact names/signatures.

- [ ] **Step 1: Write the failing test**

Create `tests/PhysarumSim_test.cpp`:

```cpp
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
```

- [ ] **Step 2: Run test to verify it fails (no header exists yet)**

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -Werror -I. tests/PhysarumSim_test.cpp -o /tmp/pst 2>&1 | head -5`
Expected: FAIL with `fatal error: PhysarumSim.h: No such file or directory`

- [ ] **Step 3: Write the minimal implementation**

Create `PhysarumSim.h`:

```cpp
/* PhysarumSim.h - Pure CPU logic for the Physarum living-network overlay.
   No Vrui/OpenGL dependency (see tests/PhysarumSim_test.cpp / run_tests.sh). */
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
	double elevMin,elevMax; // Walkable elevation band (world units, e.g. cm*sf)
	double wetDepthThreshold; // Water depth (world units) at/above which a cell is blocked
	double ageGrowPerSecond; // Age channel growth rate while density stays above settledThreshold
	double ageDecayPerSecond; // Age channel decay rate once density drops back down
	double settledThreshold; // Density level above which a cell counts as "settled" for aging
	int maxNodes; // Cap on simultaneously-active nodes
	unsigned int rngSeed; // Seed for the agent RNG (deterministic for tests)

	Config(void)
		:width(1),height(1),numAgents(0),
		 decayPerSecond(0.5),diffusePerSecond(0.6),depositPerSecond(1.0),
		 sensorAngle(0.5),sensorDist(6.0),turnRatePerSecond(2.0),speedPerSecond(6.0),
		 slopeCostWeight(4.0),elevMin(0.0),elevMax(1.0),wetDepthThreshold(0.3),
		 ageGrowPerSecond(0.5),ageDecayPerSecond(0.25),settledThreshold(0.15),
		 maxNodes(16),rngSeed(1)
		{
		}
	};

struct Basin // A connected component of below-threshold terrain found by findBasins()
	{
	Vec2 centroid; // Cell-space centroid of the basin
	double depth; // Deepest point's distance below the threshold
	int cellCount; // Number of cells in the connected component
	};

/* Keeps the maxCount strongest nodes (by Node::strength, descending); returns
   all of them if there are fewer than maxCount; returns empty if maxCount<=0. */
std::vector<Node> capNodes(const std::vector<Node>& in,int maxCount);

/* Returns true if a cell at the given elevation/water depth is enterable:
   elevMin < elevation < elevMax, and waterDepth < wetDepthThreshold. */
bool isWalkable(float elevation,float waterDepth,double elevMin,double elevMax,double wetDepthThreshold);

} // namespace Physarum

#endif
```

Create `PhysarumSim.cpp`:

```cpp
/* PhysarumSim.cpp - see PhysarumSim.h. Pure CPU logic, no Vrui/OpenGL. */
#include "PhysarumSim.h"

#include <algorithm>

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

} // namespace Physarum
```

- [ ] **Step 4: Run test to verify it passes**

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -Werror -I. PhysarumSim.cpp tests/PhysarumSim_test.cpp -o /tmp/pst && /tmp/pst`
Expected: `PhysarumSim_test: OK`

- [ ] **Step 5: Wire into `tests/run_tests.sh`**

Modify `tests/run_tests.sh` line 17 and line 22:

```bash
SRCS="HandTracker.cpp FistBumpDetector.cpp Shockwave.cpp PhysarumSim.cpp"
```
```bash
TESTS="HandTracker FistBumpDetector Shockwave PhysarumSim"
```

- [ ] **Step 6: Run the full suite to verify it still passes end to end**

Run: `cd ~/src/arsandbox-5.1 && ./tests/run_tests.sh`
Expected: `ALL TESTS PASSED`

- [ ] **Step 7: Commit**

```bash
git add PhysarumSim.h PhysarumSim.cpp tests/PhysarumSim_test.cpp tests/run_tests.sh
git commit -m "feat: add Physarum node-capping and walkable-band logic"
```

---

### Task 2: `PhysarumSim` — basin/node detection (`findBasins`)

**Files:**
- Modify: `PhysarumSim.h` (append)
- Modify: `PhysarumSim.cpp` (append)
- Modify: `tests/PhysarumSim_test.cpp` (append to `main()`, before the final `if(g_failures)` block)

**Interfaces:**
- Consumes: nothing new from Task 1 (independent free function).
- Produces: `std::vector<Basin> findBasins(const float* elevation,int w,int h,float depthThreshold,int minCellCount);` — Task 9 (Sandbox node-detection tick) calls this exact signature.

- [ ] **Step 1: Write the failing test**

Insert into `tests/PhysarumSim_test.cpp`, immediately before the final `if(g_failures){...}` block:

```cpp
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
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -Werror -I. PhysarumSim.cpp tests/PhysarumSim_test.cpp -o /tmp/pst 2>&1 | head -5`
Expected: FAIL to compile with `error: 'findBasins' was not declared in this scope`

- [ ] **Step 3: Write the minimal implementation**

Append to `PhysarumSim.h`, immediately before the closing `#endif` (after the `isWalkable` declaration):

```cpp
/* Finds 4-connected components of cells with elevation < depthThreshold.
   Returns one Basin per component with cellCount>=minCellCount. Elevation
   array is row-major, w*h floats, cell-centered (same layout as the water
   quantity grid). */
std::vector<Basin> findBasins(const float* elevation,int w,int h,float depthThreshold,int minCellCount);
```

Append to `PhysarumSim.cpp`, after `isWalkable`'s definition:

```cpp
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
```

- [ ] **Step 4: Run test to verify it passes**

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -Werror -I. PhysarumSim.cpp tests/PhysarumSim_test.cpp -o /tmp/pst && /tmp/pst`
Expected: `PhysarumSim_test: OK`

- [ ] **Step 5: Run the full suite**

Run: `cd ~/src/arsandbox-5.1 && ./tests/run_tests.sh`
Expected: `ALL TESTS PASSED`

- [ ] **Step 6: Commit**

```bash
git add PhysarumSim.h PhysarumSim.cpp tests/PhysarumSim_test.cpp
git commit -m "feat: add Physarum basin/node detection (findBasins)"
```

---

### Task 3: `PhysarumSim` — trail diffuse/decay/age update

**Files:**
- Modify: `PhysarumSim.h` (append)
- Modify: `PhysarumSim.cpp` (append)
- Modify: `tests/PhysarumSim_test.cpp` (append)

**Interfaces:**
- Produces: `void diffuseAndDecay(float* density,int w,int h,double diffusePerSecond,double decayPerSecond,double dt);` and `void updateAge(float* age,const float* density,int w,int h,double settledThreshold,double growPerSecond,double decayPerSecond,double dt);` — both operate in-place on caller-owned buffers; `Sim::step()` (Task 5) calls both every tick on its internal buffers.

- [ ] **Step 1: Write the failing test**

Append to `tests/PhysarumSim_test.cpp` (before the final `if(g_failures)` block):

```cpp
	/* diffuseAndDecay: a single hot cell in the middle of a 3x3 all-zero
	   grid spreads into its 4-neighbors and everything decays. */
	{
	const int w=3,h=3;
	float density[9]={0,0,0, 0,1,0, 0,0,0};
	/* diffusePerSecond=1.0, dt=0.5 -> blend 50% toward the 4-neighbor average each call. */
	diffuseAndDecay(density,w,h,/*diffusePerSecond*/1.0,/*decayPerSecond*/0.0,/*dt*/0.5);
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
	diffuseAndDecay(density,w,h,/*diffusePerSecond*/0.0,/*decayPerSecond*/0.5,/*dt*/1.0);
	CHECK_NEAR(density[0],0.5,1e-6); /* 1 * max(0, 1 - 0.5*1.0) */
	}

	/* diffuseAndDecay: decay never drives density negative. */
	{
	const int w=1,h=1;
	float density[1]={1.0f};
	diffuseAndDecay(density,w,h,0.0,/*decayPerSecond*/10.0,/*dt*/1.0);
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
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -Werror -I. PhysarumSim.cpp tests/PhysarumSim_test.cpp -o /tmp/pst 2>&1 | head -5`
Expected: FAIL with `error: 'diffuseAndDecay' was not declared in this scope`

- [ ] **Step 3: Write the minimal implementation**

Append to `PhysarumSim.h`, before `#endif`:

```cpp
/* Diffuses (blends each cell toward its 4-neighbor average, scaled by
   diffusePerSecond*dt, clamped to [0,1] blend weight) and decays (multiplies
   by max(0, 1 - decayPerSecond*dt)) a density grid in place. Row-major, w*h. */
void diffuseAndDecay(float* density,int w,int h,double diffusePerSecond,double decayPerSecond,double dt);

/* Grows age toward 1 at growPerSecond*dt where density>=settledThreshold,
   decays it toward 0 at decayPerSecond*dt elsewhere. Clamped to [0,1] in place. */
void updateAge(float* age,const float* density,int w,int h,double settledThreshold,double growPerSecond,double decayPerSecond,double dt);
```

Append to `PhysarumSim.cpp`:

```cpp
void diffuseAndDecay(float* density,int w,int h,double diffusePerSecond,double decayPerSecond,double dt)
	{
	if(w<=0||h<=0)
		return;

	double blend=diffusePerSecond*dt;
	if(blend<0.0) blend=0.0;
	if(blend>1.0) blend=1.0;
	double decayFactor=1.0-decayPerSecond*dt;
	if(decayFactor<0.0) decayFactor=0.0;

	std::vector<float> src(density,density+std::size_t(w)*std::size_t(h));

	for(int y=0;y<h;++y)
		for(int x=0;x<w;++x)
			{
			std::size_t idx=std::size_t(y)*std::size_t(w)+std::size_t(x);
			double sum=0.0;
			int n=0;
			if(x>0)   { sum+=double(src[idx-1]); ++n; }
			if(x<w-1) { sum+=double(src[idx+1]); ++n; }
			if(y>0)   { sum+=double(src[idx-std::size_t(w)]); ++n; }
			if(y<h-1) { sum+=double(src[idx+std::size_t(w)]); ++n; }
			double neighborAvg=n>0?sum/double(n):double(src[idx]);
			double blended=double(src[idx])*(1.0-blend)+neighborAvg*blend;
			density[idx]=float(blended*decayFactor);
			}
	}

void updateAge(float* age,const float* density,int w,int h,double settledThreshold,double growPerSecond,double decayPerSecond,double dt)
	{
	if(w<=0||h<=0)
		return;

	for(std::size_t idx=0;idx<std::size_t(w)*std::size_t(h);++idx)
		{
		double a=double(age[idx]);
		if(double(density[idx])>=settledThreshold)
			a+=growPerSecond*dt;
		else
			a-=decayPerSecond*dt;
		if(a<0.0) a=0.0;
		if(a>1.0) a=1.0;
		age[idx]=float(a);
		}
	}
```

Add `#include <vector>` is already present in `PhysarumSim.h` (Task 1); `PhysarumSim.cpp` needs it too — add at the top of `PhysarumSim.cpp`, after the existing `#include "PhysarumSim.h"` and `#include <algorithm>`:

```cpp
#include <vector>
```

- [ ] **Step 4: Run test to verify it passes**

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -Werror -I. PhysarumSim.cpp tests/PhysarumSim_test.cpp -o /tmp/pst && /tmp/pst`
Expected: `PhysarumSim_test: OK`

- [ ] **Step 5: Run the full suite**

Run: `cd ~/src/arsandbox-5.1 && ./tests/run_tests.sh`
Expected: `ALL TESTS PASSED`

- [ ] **Step 6: Commit**

```bash
git add PhysarumSim.h PhysarumSim.cpp tests/PhysarumSim_test.cpp
git commit -m "feat: add Physarum trail diffuse/decay and age update"
```

---

### Task 4: `PhysarumSim` — deterministic steering math

**Files:**
- Modify: `PhysarumSim.h` (append)
- Modify: `PhysarumSim.cpp` (append)
- Modify: `tests/PhysarumSim_test.cpp` (append)

**Interfaces:**
- Produces: `double steerHeading(double centerSense,double leftSense,double rightSense,double currentHeading,double turnRatePerSecond,double dt);` — `Sim::step()` (Task 5) calls this per agent per tick, with the caller separately adding any RNG-jitter to the result (this function itself is 100% deterministic, so it's directly testable).

- [ ] **Step 1: Write the failing test**

Append to `tests/PhysarumSim_test.cpp`:

```cpp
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
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -Werror -I. PhysarumSim.cpp tests/PhysarumSim_test.cpp -o /tmp/pst 2>&1 | head -5`
Expected: FAIL with `error: 'steerHeading' was not declared in this scope`

- [ ] **Step 3: Write the minimal implementation**

Append to `PhysarumSim.h`, before `#endif`:

```cpp
/* Deterministic single-agent turn decision (no RNG jitter — callers add their
   own if desired). Returns the NEW heading (currentHeading plus a turn of
   magnitude turnRatePerSecond*dt, or 0 turn if centerSense is the largest of
   the three). If leftSense==rightSense and both beat centerSense, turns right
   (a fixed, documented tie-break). Turning "left" decreases heading by the
   turn magnitude; turning "right" increases it. */
double steerHeading(double centerSense,double leftSense,double rightSense,double currentHeading,double turnRatePerSecond,double dt);
```

Append to `PhysarumSim.cpp`:

```cpp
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
```

- [ ] **Step 4: Run test to verify it passes**

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -Werror -I. PhysarumSim.cpp tests/PhysarumSim_test.cpp -o /tmp/pst && /tmp/pst`
Expected: `PhysarumSim_test: OK`

- [ ] **Step 5: Run the full suite**

Run: `cd ~/src/arsandbox-5.1 && ./tests/run_tests.sh`
Expected: `ALL TESTS PASSED`

- [ ] **Step 6: Commit**

```bash
git add PhysarumSim.h PhysarumSim.cpp tests/PhysarumSim_test.cpp
git commit -m "feat: add Physarum deterministic steering decision"
```

---

### Task 5: `PhysarumSim` — the composing `Sim` class (agents + full step loop)

**Files:**
- Modify: `PhysarumSim.h` (append)
- Modify: `PhysarumSim.cpp` (append)
- Modify: `tests/PhysarumSim_test.cpp` (append)

**Interfaces:**
- Consumes: `Node`, `Config`, `Basin`, `capNodes`, `isWalkable`, `diffuseAndDecay`, `updateAge`, `steerHeading` (all from Tasks 1-4, same file).
- Produces: `class Sim { Sim(const Config&); void setNodes(const std::vector<Node>&); void step(double dt,const float* elevation,int elevW,int elevH,const float* waterDepth,int waterW,int waterH); const float* getDensity() const; const float* getAge() const; int getWidth() const; int getHeight() const; void clear(); };` — `PhysarumField` (Task 6) owns a `Physarum::Sim` and calls exactly these methods.

- [ ] **Step 1: Write the failing test**

Append to `tests/PhysarumSim_test.cpp`:

```cpp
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
		sim.step(/*dt*/0.1,&elev[0],cfg.width,cfg.height,&water[0],cfg.width,cfg.height);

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
		sim.step(0.1,&elev[0],cfg.width,cfg.height,&water[0],cfg.width,cfg.height);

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
		sim.step(0.1,&elev[0],5,5,&water[0],5,5);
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
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -Werror -I. PhysarumSim.cpp tests/PhysarumSim_test.cpp -o /tmp/pst 2>&1 | head -5`
Expected: FAIL with `error: 'Sim' was not declared in this scope`

- [ ] **Step 3: Write the minimal implementation**

Append to `PhysarumSim.h`, before `#endif`:

```cpp
class Sim
	{
	/* Elements: */
	private:
	Config config;
	std::vector<float> density; // width*height, current trail density (R channel)
	std::vector<float> age; // width*height, current network age (G channel)
	std::vector<Vec2> agentPos; // numAgents positions, cell-space
	std::vector<double> agentHeading; // numAgents headings, radians
	std::vector<Node> nodes; // Currently active nodes (already capped)
	std::uint64_t rngState; // xorshift64 state, seeded from config.rngSeed

	/* Private methods: */
	double nextRandom(void); // Returns a value in [0,1); advances rngState
	float sampleElevation(const float* elevation,int elevW,int elevH,double x,double y) const;
	float sampleWater(const float* waterDepth,int waterW,int waterH,double x,double y) const;
	double senseNodeAttraction(double x,double y) const;

	/* Constructors and destructors: */
	public:
	explicit Sim(const Config& cfg);

	/* Methods: */
	void setNodes(const std::vector<Node>& newNodes); // Replaces the active node list (caller pre-caps via capNodes, or Sim caps internally to config.maxNodes)
	void step(double dt,const float* elevation,int elevW,int elevH,const float* waterDepth,int waterW,int waterH); // Advances agents + trail field by dt seconds
	const float* getDensity(void) const { return &density[0]; }
	const float* getAge(void) const { return &age[0]; }
	int getWidth(void) const { return config.width; }
	int getHeight(void) const { return config.height; }
	void clear(void); // Zeroes density+age, re-scatters agents at random walkable-agnostic positions
	};
```

Append to `PhysarumSim.cpp`, after `steerHeading`'s definition (add `#include <cmath>` and `#include <cstdint>` to the top includes alongside the existing ones):

```cpp
Sim::Sim(const Config& cfg)
	:config(cfg),
	 density(std::size_t(cfg.width)*std::size_t(cfg.height),0.0f),
	 age(std::size_t(cfg.width)*std::size_t(cfg.height),0.0f),
	 agentPos(cfg.numAgents),
	 agentHeading(cfg.numAgents),
	 rngState(cfg.rngSeed!=0?cfg.rngSeed:1)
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
	int x0=ix>0?ix-1:0, x1=ix<elevW?ix:elevW-1;
	int y0=iy>0?iy-1:0, y1=iy<elevH?iy:elevH-1;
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

double Sim::senseNodeAttraction(double x,double y) const
	{
	double total=0.0;
	for(std::size_t i=0;i<nodes.size();++i)
		{
		double dx=nodes[i].pos.x-x,dy=nodes[i].pos.y-y;
		double distSq=dx*dx+dy*dy;
		total+=nodes[i].strength/(1.0+distSq); // Simple inverse-square-ish falloff
		}
	return total;
	}

void Sim::setNodes(const std::vector<Node>& newNodes)
	{
	nodes=capNodes(newNodes,config.maxNodes);
	}

void Sim::step(double dt,const float* elevation,int elevW,int elevH,const float* waterDepth,int waterW,int waterH)
	{
	for(unsigned int i=0;i<config.numAgents;++i)
		{
		Vec2& pos=agentPos[i];
		double& heading=agentHeading[i];

		/* Sense center/left/right: trail density (bilinear-free nearest lookup)
		   plus node attraction, minus an uphill-slope cost. */
		double cx=pos.x+config.sensorDist*std::cos(heading);
		double cy=pos.y+config.sensorDist*std::sin(heading);
		double lx=pos.x+config.sensorDist*std::cos(heading-config.sensorAngle);
		double ly=pos.y+config.sensorDist*std::sin(heading-config.sensorAngle);
		double rx=pos.x+config.sensorDist*std::cos(heading+config.sensorAngle);
		double ry=pos.y+config.sensorDist*std::sin(heading+config.sensorAngle);

		auto senseAt=[&](double sx,double sy)->double
			{
			int ix=sx<0?0:(sx>=double(config.width)?config.width-1:int(sx));
			int iy=sy<0?0:(sy>=double(config.height)?config.height-1:int(sy));
			double trail=double(density[std::size_t(iy)*std::size_t(config.width)+std::size_t(ix)]);
			double attraction=senseNodeAttraction(sx,sy);
			double hereElev=double(sampleElevation(elevation,elevW,elevH,pos.x,pos.y));
			double thereElev=double(sampleElevation(elevation,elevW,elevH,sx,sy));
			double slopeCost=config.slopeCostWeight*std::max(0.0,thereElev-hereElev);
			return trail+attraction-slopeCost;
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
		density[didx]=float(double(density[didx])+config.depositPerSecond*dt);
		}

	diffuseAndDecay(&density[0],config.width,config.height,config.diffusePerSecond,config.decayPerSecond,dt);
	updateAge(&age[0],&density[0],config.width,config.height,config.settledThreshold,config.ageGrowPerSecond,config.ageDecayPerSecond,dt);
	}

void Sim::clear(void)
	{
	std::fill(density.begin(),density.end(),0.0f);
	std::fill(age.begin(),age.end(),0.0f);
	for(unsigned int i=0;i<config.numAgents;++i)
		{
		agentPos[i]=Vec2{nextRandom()*double(config.width),nextRandom()*double(config.height)};
		agentHeading[i]=nextRandom()*2.0*M_PI;
		}
	}
```

- [ ] **Step 4: Run test to verify it passes**

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -Werror -I. PhysarumSim.cpp tests/PhysarumSim_test.cpp -o /tmp/pst && /tmp/pst`
Expected: `PhysarumSim_test: OK`

- [ ] **Step 5: Run the full suite**

Run: `cd ~/src/arsandbox-5.1 && ./tests/run_tests.sh`
Expected: `ALL TESTS PASSED`

- [ ] **Step 6: Commit**

```bash
git add PhysarumSim.h PhysarumSim.cpp tests/PhysarumSim_test.cpp
git commit -m "feat: add Physarum Sim class (agents, steering, walkable-band gating)"
```

---

### Task 6: `PhysarumField` — GLObject texture wrapper (no Sandbox wiring yet)

**Files:**
- Create: `PhysarumField.h`
- Create: `PhysarumField.cpp`

**Interfaces:**
- Consumes: `Physarum::Sim`, `Physarum::Config`, `Physarum::Node` (Task 5); `Size` (Vrui/Misc type, same as `ReactionField`'s constructor parameter); `WaterTable2` (forward-declared only, not used yet — the pointer is accepted now for constructor-signature parity with `ReactionField`/`CrustField`, matching this codebase's convention).
- Produces: `PhysarumField(const Size& sSize,const WaterTable2* sWaterTable,const Physarum::Config& simConfig)`, `void setEnabled(bool)`, `bool isEnabled() const`, `void setNodes(const std::vector<Physarum::Node>&)`, `void step(double dt,const float* elevation,int elevW,int elevH,const float* waterDepth,int waterW,int waterH)`, `void updateTexture(GLContextData& contextData) const`, `GLint bindStateTexture(GLContextData&,TextureTracker&,bool linearSampling) const` — Tasks 7-11 (Sandbox/SurfaceRenderer wiring) call exactly these. (No `setElevationRange`: unlike `ReactionField`, the elevation band is part of `Physarum::Config` and fixed at construction — there is no runtime-update call site anywhere in this plan, so exposing a setter would be dead code. If live-updating the band without a rebuild is wanted later, add it back then.)

**No automated test for this task.** This is GL-context code (texture creation happens in `initContext`, which only runs inside a real OpenGL context) — this codebase has no GL-mocking harness, and every existing overlay (`ReactionField`, `CrustField`) is validated the same way: it compiles, and its correctness is checked by running the real app (final Task 15). The verification step below is a build check, not a fabricated assertion.

- [ ] **Step 1: Write `PhysarumField.h`**

```cpp
/* PhysarumField.h - GLObject wrapper around a Physarum::Sim. Owns the CPU
   simulation and uploads its finished trail buffer to a single (non-ping-pong)
   GL_RGBA32F texture each frame for SurfaceRenderer to composite. Unlike
   ReactionField, the simulation itself never touches the GPU - only the
   finished result does, avoiding both the per-agent-scatter-write problem
   and any GPU->CPU readback for the simulation loop itself. */
#ifndef PHYSARUMFIELD_INCLUDED
#define PHYSARUMFIELD_INCLUDED

#include <vector>
#include <GL/gl.h>
#include <GL/GLObject.h>
#include <Geometry/ComponentArray.h>

#include "PhysarumSim.h"

/* Forward declarations: */
class GLContextData;
class TextureTracker;
class WaterTable2;

/* NOTE: ReactionField.h's constructor takes `const Size&` without defining
   Size itself, meaning it comes from a header ReactionField.h already
   includes (likely a shared Vrui/Misc types header, exact one not confirmed
   during planning). Before compiling this file, open ReactionField.h and
   copy its actual Size include/typedef here verbatim instead of the
   reconstruction below - this line is a best-effort placeholder: */
typedef Geometry::ComponentArray<unsigned int,2> Size;

class PhysarumField:public GLObject
	{
	/* Embedded classes: */
	private:
	struct DataItem:public GLObject::DataItem
		{
		/* Elements: */
		public:
		GLuint texture; // Single RGBA32F texture (R=density, G=age); not ping-ponged - the CPU owns simulation state

		/* Constructors and destructors: */
		DataItem(void);
		virtual ~DataItem(void);
		};

	/* Elements: */
	Size size; // Width and height of the trail grid in cells (matches the water table's cell-centered grid)
	const WaterTable2* waterTable; // Reserved for constructor-signature parity with ReactionField/CrustField; not read directly (elevation/water reach this class via step()'s parameters)
	Physarum::Sim sim; // The pure-logic CPU simulation
	std::vector<GLfloat> uploadBuffer; // width*height*4 scratch buffer, packed R=density,G=age,B=0,A=0, reused every upload to avoid per-frame allocation
	bool enabled; // Flag whether the simulation runs and is displayed

	/* Constructors and destructors: */
	public:
	PhysarumField(const Size& sSize,const WaterTable2* sWaterTable,const Physarum::Config& simConfig);
	virtual ~PhysarumField(void);

	/* Methods from class GLObject: */
	virtual void initContext(GLContextData& contextData) const;

	/* New methods: */
	const Size& getSize(void) const // Returns the trail grid size
		{
		return size;
		}
	void setEnabled(bool newEnabled); // Enables or disables the simulation/overlay
	bool isEnabled(void) const // Returns whether the simulation is enabled
		{
		return enabled;
		}
	void setNodes(const std::vector<Physarum::Node>& nodes); // Sets the currently active food/attractant nodes
	void step(double dt,const float* elevation,int elevW,int elevH,const float* waterDepth,int waterW,int waterH); // Advances the CPU simulation; no-op if disabled. Call once per frame from Sandbox::frame()
	void updateTexture(GLContextData& contextData) const; // Uploads the CPU simulation's current buffers into this context's texture. Call once per frame from Sandbox::display(), after step()
	GLint bindStateTexture(GLContextData& contextData,TextureTracker& textureTracker,bool linearSampling) const; // Binds the current state texture to the next available texture unit; returns the used unit's index
	};

#endif
```

- [ ] **Step 2: Write `PhysarumField.cpp`**

```cpp
/* PhysarumField.cpp - see PhysarumField.h. */
#include "PhysarumField.h"

#include <GL/GLContextData.h>
#include <GL/Extensions/GLARBTextureFloat.h>
#include <GL/Extensions/GLARBTextureRectangle.h>
#include <GL/GLTexEnv.h>
#include "TextureTracker.h"

PhysarumField::DataItem::DataItem(void)
	{
	texture=0;
	}

PhysarumField::DataItem::~DataItem(void)
	{
	glDeleteTextures(1,&texture);
	}

PhysarumField::PhysarumField(const Size& sSize,const WaterTable2* sWaterTable,const Physarum::Config& simConfig)
	:size(sSize),waterTable(sWaterTable),
	 sim(simConfig),
	 uploadBuffer(std::size_t(sSize[0])*std::size_t(sSize[1])*4,0.0f),
	 enabled(true)
	{
	}

PhysarumField::~PhysarumField(void)
	{
	}

void PhysarumField::initContext(GLContextData& contextData) const
	{
	/* Initialize required OpenGL extensions: */
	GLARBTextureFloat::initExtension();
	GLARBTextureRectangle::initExtension();

	/* Create a data item and add it to the context: */
	DataItem* dataItem=new DataItem;
	contextData.addDataItem(this,dataItem);

	/* Create the single trail-state texture, initialized to zero: */
	std::vector<GLfloat> initial(std::size_t(size[0])*std::size_t(size[1])*4,0.0f);
	glGenTextures(1,&dataItem->texture);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->texture);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_RECTANGLE_ARB,0,GL_RGBA32F,size[0],size[1],0,GL_RGBA,GL_FLOAT,&initial[0]);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,0);
	}

void PhysarumField::setEnabled(bool newEnabled)
	{
	enabled=newEnabled;
	}

void PhysarumField::setNodes(const std::vector<Physarum::Node>& nodes)
	{
	sim.setNodes(nodes);
	}

void PhysarumField::step(double dt,const float* elevation,int elevW,int elevH,const float* waterDepth,int waterW,int waterH)
	{
	if(!enabled)
		return;
	sim.step(dt,elevation,elevW,elevH,waterDepth,waterW,waterH);
	}

void PhysarumField::updateTexture(GLContextData& contextData) const
	{
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);

	const float* density=sim.getDensity();
	const float* age=sim.getAge();
	std::vector<GLfloat>& buf=const_cast<std::vector<GLfloat>&>(uploadBuffer);
	std::size_t numCells=std::size_t(size[0])*std::size_t(size[1]);
	for(std::size_t i=0;i<numCells;++i)
		{
		buf[i*4+0]=density[i];
		buf[i*4+1]=age[i];
		buf[i*4+2]=0.0f;
		buf[i*4+3]=0.0f;
		}

	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->texture);
	glTexSubImage2D(GL_TEXTURE_RECTANGLE_ARB,0,0,0,size[0],size[1],GL_RGBA,GL_FLOAT,&buf[0]);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,0);
	}

GLint PhysarumField::bindStateTexture(GLContextData& contextData,TextureTracker& textureTracker,bool linearSampling) const
	{
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);
	GLint unit=textureTracker.bindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->texture);
	/* Re-assert the requested filter mode: it persists on the texture object
	   across binds, the same caveat documented for ReactionField's state
	   texture (this mirrors that idiom, not a verbatim copy of its body -
	   confirm against ReactionField.cpp's actual bindStateTexture if the
	   TextureTracker API differs from this reconstruction). */
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MIN_FILTER,linearSampling?GL_LINEAR:GL_NEAREST);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB,GL_TEXTURE_MAG_FILTER,linearSampling?GL_LINEAR:GL_NEAREST);
	return unit;
	}
```

- [ ] **Step 3: Verify it compiles as a standalone translation unit**

This can't fully link yet (it's not in the makefile and nothing calls it), but a syntax/type check catches most mistakes early:

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -I. -I/usr/local/include -fsyntax-only PhysarumField.cpp 2>&1 | head -30`
Expected: no fatal errors about `PhysarumField.h`/`PhysarumSim.h` itself (Vrui/GL header include-path errors are expected and fine here — they'll resolve once this is added to the makefile in Task 7, which uses the project's real include paths).

- [ ] **Step 4: Commit**

```bash
git add PhysarumField.h PhysarumField.cpp
git commit -m "feat: add PhysarumField GLObject texture wrapper"
```

---

### Task 7: Wire into the makefile and `Sandbox` construction/cfg/destructor

**Files:**
- Modify: `makefile`
- Modify: `Sandbox.h`
- Modify: `Sandbox.cpp`

**Interfaces:**
- Consumes: `PhysarumField(const Size&,const WaterTable2*,const Physarum::Config&)`, `setEnabled` (Task 6).

- [ ] **Step 1: Add sources to the makefile**

Modify `makefile`, the `SARNDBOX_SOURCES` list (currently at lines ~181-193). Insert two new lines immediately after `ReactionField.cpp` (line 185):

```makefile
                   ReactionField.cpp \
                   PhysarumSim.cpp \
                   PhysarumField.cpp \
                   PropertyGridCreator.cpp \
```

- [ ] **Step 2: Forward-declare and add the member in `Sandbox.h`**

Modify `Sandbox.h`. Add the forward declaration next to the existing ones (near line 79, alongside `class ReactionField;`):

```cpp
class PhysarumField;
```

Add the member immediately after the `reactionField` declaration (near line 255):

```cpp
	ReactionField* reactionField; // Gray-Scott reaction-diffusion overlay; NULL if water simulation is off
	PhysarumField* physarumField; // Physarum living-network overlay; NULL if water simulation is off
	double physarumReadbackInterval; // Seconds between throttled elevation/water-level readbacks (cfg physarumWaterReadbackInterval); read once in the constructor, used every frame in frame()
	double physarumNodeDepthThreshold; // Elevation threshold for basin detection, already cm*sf-scaled to world units at construction time (raw cfg value is physarumNodeDepthThreshold-cm, local-only in the constructor)
	double physarumNodeWaterAmplify; // Dimensionless node-strength water multiplier (cfg physarumNodeWaterAmplify; no unit scaling needed)
	double physarumNextNodeScanTime; // Wall-clock time of the next basin re-scan (frame()-side throttle, separate from the GL-side readback throttle)
```

- [ ] **Step 3: Read config keys in the `Sandbox` constructor**

Modify `Sandbox.cpp`. Insert immediately after the reaction-diffusion cfg block (after the `rdElevMax` read, near line 911):

```cpp
	/* Physarum living-network overlay parameters: */
	bool physarumEnabled=cfg.retrieveValue<bool>("./physarumEnabled",true);
	unsigned int physarumAgents=cfg.retrieveValue<unsigned int>("./physarumAgents",80000);
	double physarumElevMinCm=cfg.retrieveValue<double>("./physarumElevMin",-1.0);
	double physarumElevMaxCm=cfg.retrieveValue<double>("./physarumElevMax",20.0);
	double physarumWetDepthCm=cfg.retrieveValue<double>("./physarumWetDepthThreshold",0.3);
	double physarumNodeDepthCm=cfg.retrieveValue<double>("./physarumNodeDepthThreshold",3.0);
	double physarumNodeWaterAmplifyCfg=cfg.retrieveValue<double>("./physarumNodeWaterAmplify",2.0);
	int physarumMaxNodes=cfg.retrieveValue<int>("./physarumMaxNodes",16);
	double physarumDecay=cfg.retrieveValue<double>("./physarumDecay",0.5);
	double physarumDiffuse=cfg.retrieveValue<double>("./physarumDiffuse",0.6);
	double physarumSlopeCost=cfg.retrieveValue<double>("./physarumSlopeCost",4.0);
	double physarumAgeGrowRate=cfg.retrieveValue<double>("./physarumAgeGrowRate",0.5);
	double physarumAgeDecayRate=cfg.retrieveValue<double>("./physarumAgeDecayRate",0.25);
	physarumReadbackInterval=cfg.retrieveValue<double>("./physarumWaterReadbackInterval",0.25);
```

- [ ] **Step 4: Construct `physarumField` in the `waterSpeed>0` gate**

Modify `Sandbox.cpp`. Insert immediately after the `reactionField` construction block (after the `reactionField->setNumStepsPerFrame(rdStepsPerFrame);` line, near line 1430, and before the RD auto-seed loop):

```cpp
	/* Create the Physarum living-network overlay, matching the water grid size: */
	Physarum::Config physarumConfig;
	physarumConfig.width=int(wtSize[0]);
	physarumConfig.height=int(wtSize[1]);
	physarumConfig.numAgents=physarumAgents;
	physarumConfig.elevMin=physarumElevMinCm*sf;
	physarumConfig.elevMax=physarumElevMaxCm*sf;
	physarumConfig.wetDepthThreshold=physarumWetDepthCm*sf;
	physarumConfig.maxNodes=physarumMaxNodes;
	physarumConfig.decayPerSecond=physarumDecay;
	physarumConfig.diffusePerSecond=physarumDiffuse;
	physarumConfig.slopeCostWeight=physarumSlopeCost;
	physarumConfig.ageGrowPerSecond=physarumAgeGrowRate;
	physarumConfig.ageDecayPerSecond=physarumAgeDecayRate;
	physarumField=new PhysarumField(wtSize,waterTable,physarumConfig);
	physarumField->setEnabled(physarumEnabled);

	/* Persist the node-detection parameters as members (sf is only in scope
	   here, inside the constructor) for Task 9's frame()-side node scan to use: */
	physarumNodeDepthThreshold=physarumNodeDepthCm*sf;
	physarumNodeWaterAmplify=physarumNodeWaterAmplifyCfg;
```

Add `#include "PhysarumField.h"` near the existing `#include "ReactionField.h"` (line 109).

- [ ] **Step 5: Initialize the pointer in the constructor's member-init list and delete it in the destructor**

Modify `Sandbox.cpp`, the constructor's member-init list (near line 817, alongside `reactionField(0),`):

```cpp
	reactionField(0),physarumField(0),physarumReadbackInterval(0.25),physarumNodeDepthThreshold(0.0),physarumNodeWaterAmplify(0.0),physarumNextNodeScanTime(0.0),
```

Modify `Sandbox.cpp`, the destructor (near line 1654, immediately after `delete reactionField;`):

```cpp
	delete reactionField;
	delete physarumField;
```

- [ ] **Step 6: Verify the full app builds**

Run: `cd ~/src/arsandbox-5.1 && make config && make -j$(nproc) VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make 2>&1 | tail -40`
Expected: builds clean, no errors (warnings about unused `physarumField` composite/render wiring are expected until Tasks 10-11 land — the pointer is constructed and deleted, but nothing samples it yet).

- [ ] **Step 7: Commit**

```bash
git add makefile Sandbox.h Sandbox.cpp
git commit -m "feat: construct PhysarumField alongside the other water-gated overlays"
```

---

### Task 8: Throttled `GridRequest` readback for elevation + water depth

**Files:**
- Modify: `Sandbox.h`
- Modify: `Sandbox.cpp`

**Interfaces:**
- Consumes: `GridRequest`/`GridRequest::Request`/`requestGrids(GLfloat*,GLfloat*,GLfloat*,CallbackFunction,void*)` (existing type, `Sandbox.h:112-178`); `WaterTable2::readBathymetryTexture(GLContextData&,TextureTracker&,GLfloat*)`, `WaterTable2::readQuantityTexture(GLContextData&,TextureTracker&,GLenum,GLfloat*)` (existing methods).
- Produces: `Sandbox::physarumBathymetry` (vertex-centered `(wtSize[0]-1)*(wtSize[1]-1)` buffer), `Sandbox::physarumWaterLevel` (cell-centered `wtSize[0]*wtSize[1]` buffer), `Sandbox::physarumBathymetryReady` (bool flag) — Task 9 reads these exact members.

- [ ] **Step 1: Add members to `Sandbox.h`**

Modify `Sandbox.h`. Add immediately after the existing `mutable GridRequest gridRequest;` (near line 297):

```cpp
	mutable GridRequest physarumGridRequest; // Separate throttled grid-readback request for the Physarum overlay (own instance - GridRequest holds one in-flight request at a time)
	GLfloat* physarumBathymetry; // CPU copy of the bathymetry grid ((w-1)x(h-1), vertex-centered), for Physarum's elevation gating
	GLfloat* physarumWaterLevel; // CPU copy of the water level grid (wxh, cell-centered), for Physarum's wet-block test and node water-amplification
	bool physarumBathymetryReady; // Set true by physarumReadBackCallback once both buffers hold valid data
	double physarumNextReadbackTime; // Wall-clock time of the next throttled readback request
```

Add the static callback declaration alongside `abyssReadBackCallback`'s declaration:

```cpp
	static void physarumReadBackCallback(GLfloat* bathymetryBuffer,GLfloat* waterLevelBuffer,GLfloat* snowHeightBuffer,void* userData);
```

- [ ] **Step 2: Allocate the buffers alongside `physarumField`'s construction**

Modify `Sandbox.cpp`. Insert immediately after the `physarumField->setEnabled(physarumEnabled);` line from Task 7, Step 4:

```cpp
	physarumBathymetry=new GLfloat[std::size_t(wtSize[0]-1)*std::size_t(wtSize[1]-1)];
	physarumWaterLevel=new GLfloat[std::size_t(wtSize[0])*std::size_t(wtSize[1])];
	physarumBathymetryReady=false;
	physarumNextReadbackTime=0.0;
```

Extend the member-init-list entry Task 7 Step 5 added (near line 817) with these four new members. The line becomes:

```cpp
	reactionField(0),physarumField(0),physarumReadbackInterval(0.25),physarumBathymetry(0),physarumWaterLevel(0),physarumBathymetryReady(false),physarumNextReadbackTime(0.0),
```

- [ ] **Step 3: Free the buffers in the destructor**

Modify `Sandbox.cpp`, immediately after `delete physarumField;` (added in Task 7, Step 5):

```cpp
	delete physarumField;
	delete[] physarumBathymetry;
	delete[] physarumWaterLevel;
```

- [ ] **Step 4: Implement the readback callback**

Modify `Sandbox.cpp`. Add immediately after `Sandbox::abyssReadBackCallback`'s definition (near line 1817):

```cpp
void Sandbox::physarumReadBackCallback(GLfloat*,GLfloat*,GLfloat*,void* userData)
	{
	Sandbox* thisPtr=static_cast<Sandbox*>(userData);
	thisPtr->physarumBathymetryReady=true;
	}
```

- [ ] **Step 5: Issue the throttled request from `frame()`**

Modify `Sandbox.cpp`. Add immediately after the abyss terrain-hint request block (the block containing `if(!abyssBathymetryPending&&now>=abyssNextTerrainTime)`, near line 2067), inside the same `frame()` function:

```cpp
	/* Throttled Physarum elevation + water-level readback (mirrors the abyss
	   bathymetry pattern - same GridRequest mechanism, own instance/buffers/
	   cadence so it doesn't collide with the abyss request): */
	if(physarumField!=0&&physarumField->isEnabled())
		{
		double now=Vrui::getApplicationTime();
		if(now>=physarumNextReadbackTime)
			{
			if(physarumGridRequest.requestGrids(physarumBathymetry,physarumWaterLevel,0,&Sandbox::physarumReadBackCallback,this))
				physarumNextReadbackTime=now+physarumReadbackInterval;
			}
		}
```

- [ ] **Step 6: Drain the request in `display()`**

Modify `Sandbox.cpp`. Add immediately after the existing `gridRequest`-draining block (the block spanning the bathymetry/water-level/snow-height checks and `request.complete();`, near lines 2804-2882), inside `display()`:

```cpp
	/* Drain the Physarum grid request (own instance, same pattern as gridRequest above): */
	{
	GridRequest::Request request=physarumGridRequest.getRequest();
	if(request.isActive()&&request.bathymetryBuffer!=0)
		waterTable->readBathymetryTexture(contextData,textureTracker,request.bathymetryBuffer);
	if(request.isActive()&&request.waterLevelBuffer!=0)
		waterTable->readQuantityTexture(contextData,textureTracker,GL_RED,request.waterLevelBuffer);
	if(request.isActive())
		request.complete();
	}
```

- [ ] **Step 7: Verify the full app builds**

Run: `cd ~/src/arsandbox-5.1 && make -j$(nproc) VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make 2>&1 | tail -40`
Expected: builds clean.

- [ ] **Step 8: Commit**

```bash
git add Sandbox.h Sandbox.cpp
git commit -m "feat: throttled elevation/water-level readback for Physarum"
```

---

### Task 9: Step the simulation and upload the texture each frame; detect nodes

**Files:**
- Modify: `Sandbox.cpp`

**Interfaces:**
- Consumes: `physarumField->step(...)`, `physarumField->updateTexture(...)`, `physarumField->setNodes(...)` (Task 6); `Physarum::findBasins`, `Physarum::Node`, `Physarum::Basin` (Task 2); `physarumBathymetry`, `physarumWaterLevel`, `physarumBathymetryReady` (Task 8).

- [ ] **Step 1: Call `step()` from `frame()`, gated on the readback being ready**

Modify `Sandbox.cpp`. Add immediately after the `abyssGame->update(Vrui::getFrameTime(),*navField);` call (near line 2071), inside `frame()`:

```cpp
	/* Advance the Physarum simulation (CPU-only; the GPU texture is refreshed
	   in display() via updateTexture()). Waits for the first readback to land
	   so elevation/water-depth aren't sampled as all-zero on startup. wtSize
	   is a constructor-local (Sandbox.cpp:854) - frame() reads the water
	   table's own size accessor instead, matching this codebase's existing
	   convention (see e.g. the `wts` local in Sandbox::rdWipeAtWorld): */
	if(physarumField!=0&&physarumField->isEnabled()&&physarumBathymetryReady)
		{
		const Size& wts=waterTable->getSize();
		physarumField->step(Vrui::getFrameTime(),
			physarumBathymetry,int(wts[0])-1,int(wts[1])-1,
			physarumWaterLevel,int(wts[0]),int(wts[1]));
		}
```

- [ ] **Step 2: Detect nodes on a slow tick, feeding water-amplified strength**

`physarumNodeDepthThreshold` and `physarumNodeWaterAmplify` are Sandbox members set from cfg in Task 7 (Step 2 declares them, Step 4 assigns them) — no new cfg reads or member declarations needed here.

Add, immediately after the `step()` call from Step 1 above:

```cpp
	/* Re-detect basin nodes on a slow tick (basins don't need per-frame
	   re-scanning - digging/filling happens on human timescales): */
	if(physarumField!=0&&physarumField->isEnabled()&&physarumBathymetryReady)
		{
		double now=Vrui::getApplicationTime();
		if(now>=physarumNextNodeScanTime)
			{
			physarumNextNodeScanTime=now+0.5;

			const Size& wts=waterTable->getSize();
			std::vector<Physarum::Basin> basins=Physarum::findBasins(
				physarumBathymetry,int(wts[0])-1,int(wts[1])-1,
				float(physarumNodeDepthThreshold),/*minCellCount*/4);

			std::vector<Physarum::Node> nodes;
			for(std::size_t i=0;i<basins.size();++i)
				{
				int cx=int(basins[i].centroid.x+0.5);
				int cy=int(basins[i].centroid.y+0.5);
				cx=cx<0?0:(cx>=int(wts[0])?int(wts[0])-1:cx);
				cy=cy<0?0:(cy>=int(wts[1])?int(wts[1])-1:cy);
				float waterHere=physarumWaterLevel[std::size_t(cy)*std::size_t(wts[0])+std::size_t(cx)];

				Physarum::Node n;
				n.pos=Physarum::Vec2{basins[i].centroid.x,basins[i].centroid.y};
				n.strength=basins[i].depth*(1.0+physarumNodeWaterAmplify*double(waterHere));
				nodes.push_back(n);
				}

			physarumField->setNodes(nodes);
			}
		}
```

Note `physarumNodeDepthThreshold` is used here as an absolute elevation threshold (not a "depth below surrounding terrain" relative measure) — this is a deliberate v1 simplification: `findBasins` looks for cells below a fixed elevation, which is exactly what "a dug pit" produces on this terrain (matches the spec's N1 requirement); a relative/local-prominence basin finder is unnecessary complexity for now (YAGNI).

- [ ] **Step 3: Upload the texture from `display()`**

Modify `Sandbox.cpp`. Add immediately after the `reactionField->runSteps(contextData,textureTracker);` call (near line 2890), inside `display()`:

```cpp
	/* Upload the Physarum overlay's CPU-simulated trail state for this context: */
	if(physarumField!=0)
		physarumField->updateTexture(contextData);
```

- [ ] **Step 4: Verify the full app builds**

Run: `cd ~/src/arsandbox-5.1 && make -j$(nproc) VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make 2>&1 | tail -40`
Expected: builds clean. Add `#include "PhysarumSim.h"` to `Sandbox.cpp`'s includes if not already pulled in transitively (it is, via `PhysarumField.h`, but include it directly too since this code calls `Physarum::findBasins`/`Physarum::Node`/`Physarum::Basin` by name).

- [ ] **Step 5: Commit**

```bash
git add Sandbox.h Sandbox.cpp
git commit -m "feat: step Physarum simulation, detect nodes, upload trail texture per frame"
```

---

### Task 10: Composite shader — `share/Shaders/SurfaceAddPhysarum.fs`

**Files:**
- Create: `share/Shaders/SurfaceAddPhysarum.fs`

**Interfaces:**
- Produces: `void addPhysarumColor(in vec2 fragCoord,inout vec4 baseColor)`, `uniform sampler2DRect physarumSampler;` — Task 11 (`SurfaceRenderer` wiring) registers/uploads `physarumSampler` and calls `addPhysarumColor()` with these exact names.

**No automated test.** Shader correctness is only checkable by compiling inside a real GL context — verified when the full app builds and runs in Task 15.

- [ ] **Step 1: Write the shader**

```glsl
#extension GL_ARB_texture_rectangle : enable

/* SurfaceAddPhysarum.fs - Composites the Physarum living-network overlay.
   State texture: R=trail density, G=network age (0=young/growing tip,
   1=settled/mature backbone). Mirrors SurfaceAddReaction.fs's structure:
   privately re-declares waterTexCoord (same texel space as the reaction and
   crust overlays, since PhysarumField's texture is sized to match the water
   grid) rather than taking it as an argument. */

varying vec2 waterTexCoord; // Texture coordinate for water level texture

uniform sampler2DRect physarumSampler; // Physarum state (R=density, G=age)

vec3 physarumPalette(float age)
	{
	vec3 young=vec3(0.60,0.95,0.15);  // Bright chartreuse-yellow-green: actively growing tips
	vec3 mature=vec3(0.27,0.05,0.45); // Deep violet-indigo: settled backbone
	return mix(young,mature,clamp(age,0.0,1.0));
	}

void addPhysarumColor(in vec2 fragCoord,inout vec4 baseColor)
	{
	vec4 state=texture2DRect(physarumSampler,waterTexCoord);
	float density=state.r;
	float age=state.g;
	vec3 col=physarumPalette(age);
	baseColor.rgb=mix(baseColor.rgb,col,clamp(density,0.0,1.0));
	}
```

- [ ] **Step 2: Commit**

```bash
git add share/Shaders/SurfaceAddPhysarum.fs
git commit -m "feat: add Physarum duotone composite shader"
```

---

### Task 11: `SurfaceRenderer` wiring — uniform lockstep + composite call

**Files:**
- Modify: `SurfaceRenderer.h`
- Modify: `SurfaceRenderer.cpp`
- Modify: `Sandbox.cpp` (wire `setPhysarumField` at the same call sites as `setReactionField`)

**Interfaces:**
- Consumes: `PhysarumField::bindStateTexture(GLContextData&,TextureTracker&,bool) const` (Task 6); `SurfaceAddPhysarum.fs`'s `physarumSampler`/`addPhysarumColor` (Task 10).

This is the uniform-lockstep task — the #1 documented fragility in this codebase. **Recount both the registration sequence and the upload sequence after this change and confirm they still match 1:1, in the same relative order, before moving on.**

- [ ] **Step 1: Forward-declare and add the member/setter in `SurfaceRenderer.h`**

Modify `SurfaceRenderer.h`. Add the forward declaration next to `class ReactionField;` (near line 47):

```cpp
class PhysarumField;
```

Add the member immediately after `ReactionField* reactionField;` (near line 102):

```cpp
	ReactionField* reactionField; // Pointer to the Gray-Scott reaction-diffusion overlay; if NULL, the overlay is ignored
	PhysarumField* physarumField; // Pointer to the Physarum living-network overlay; if NULL, the overlay is ignored
```

Add the setter declaration immediately after `setReactionField`'s declaration (near line 145):

```cpp
	void setReactionField(ReactionField* newReactionField); // Sets the pointer to the reaction-diffusion overlay; NULL disables it
	void setPhysarumField(PhysarumField* newPhysarumField); // Sets the pointer to the Physarum living-network overlay; NULL disables it
```

- [ ] **Step 2: Bump `setNumUniforms` and register `physarumSampler`**

Modify `SurfaceRenderer.cpp`. Change the count (line ~477):

```cpp
	shader.setNumUniforms(32);
```

Update the comment immediately above it to note the new widest-path count (was 30, now 31 including `physarumSampler`), and add the registration immediately after `reactionSampler`'s (inside the same water block, before its closing brace, near lines 539-541):

```cpp
			/* Query the reaction-diffusion overlay uniform (registered inside the water block, after the abyss creature uniforms — order matches the uploads in renderSinglePass): */
			if(reactionField!=0)
				shader.setUniformLocation("reactionSampler");

			/* Query the Physarum living-network overlay uniform (registered inside the water block, after the reaction-diffusion overlay — order matches the uploads in renderSinglePass): */
			if(physarumField!=0)
				shader.setUniformLocation("physarumSampler");
			}
```

- [ ] **Step 3: Add the matching upload, immediately after `reactionSampler`'s**

Modify `SurfaceRenderer.cpp` (near lines 1100-1103):

```cpp
		/* Bind the reaction-diffusion state texture (matches the reactionSampler registration inside the water block, after the abyss creature uniforms): */
		if(reactionField!=0)
			dataItem->heightMapShader.uploadUniform(reactionField->bindStateTexture(contextData,textureTracker,true));

		/* Bind the Physarum living-network state texture (matches the physarumSampler registration inside the water block, after the reaction-diffusion overlay): */
		if(physarumField!=0)
			dataItem->heightMapShader.uploadUniform(physarumField->bindStateTexture(contextData,textureTracker,true));
		}
```

- [ ] **Step 4: Add the composite call, immediately after `addReactionColor`'s**

Modify `SurfaceRenderer.cpp` (inside the same `if(waterTable!=0&&dem==0)` block, immediately after the `addReactionColor` block, near lines 447-456):

```cpp
			/* Add the Gray-Scott reaction-diffusion pattern overlay on top of the water color: */
			if(reactionField!=0)
				{
				fragmentDeclarations+="\
					void addReactionColor(in vec2,inout vec4);\n";
				shader.addShader(compileFragmentShader("SurfaceAddReaction"));
				fragmentMain+="\
					/* Add the reaction-diffusion pattern overlay: */\n\
					addReactionColor(gl_FragCoord.xy,baseColor);\n\
					\n";
				}

			/* Add the Physarum living-network overlay on top of the reaction-diffusion pattern: */
			if(physarumField!=0)
				{
				fragmentDeclarations+="\
					void addPhysarumColor(in vec2,inout vec4);\n";
				shader.addShader(compileFragmentShader("SurfaceAddPhysarum"));
				fragmentMain+="\
					/* Add the Physarum living-network overlay: */\n\
					addPhysarumColor(gl_FragCoord.xy,baseColor);\n\
					\n";
				}
			}
```

- [ ] **Step 5: Initialize the member and define the setter**

Modify `SurfaceRenderer.cpp`'s `DataItem`/constructor member-init list (near line 648):

```cpp
	waterTable(0),crustField(0),reactionField(0),physarumField(0),advectWaterTexture(false),waterOpacity(2.0f),
```

Add the setter definition immediately after `setReactionField`'s (near line 852):

```cpp
void SurfaceRenderer::setReactionField(ReactionField* newReactionField)
	{
	reactionField=newReactionField;
	}

void SurfaceRenderer::setPhysarumField(PhysarumField* newPhysarumField)
	{
	physarumField=newPhysarumField;
	}
```

- [ ] **Step 6: Wire it in `Sandbox.cpp` at the same call site as `setReactionField`**

Modify `Sandbox.cpp`, immediately after `rsIt->surfaceRenderer->setReactionField(reactionField);` (near line 1562):

```cpp
			rsIt->surfaceRenderer->setReactionField(reactionField);
			rsIt->surfaceRenderer->setPhysarumField(physarumField);
```

- [ ] **Step 7: Recount the lockstep by hand**

Read through `SurfaceRenderer.cpp`'s uniform registration block (the whole `if(waterTable!=0&&dem==0)` water block plus the `shockwaveCount` registration immediately after it) top to bottom, and separately the upload block in `renderSinglePass`, top to bottom. Confirm every conditionally-registered uniform (`crustSampler`, `creatureCount`/`creaturePos`/`creatureParam`, `reactionSampler`, `physarumSampler`) appears in the exact same relative order in both blocks, and that the widest possible path (every optional overlay enabled) totals exactly 32 including the always-present base uniforms. If it doesn't match, fix the ordering before proceeding — a silent mismatch here fails at runtime, not compile time.

- [ ] **Step 8: Verify the full app builds**

Run: `cd ~/src/arsandbox-5.1 && make -j$(nproc) VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make 2>&1 | tail -40`
Expected: builds clean.

- [ ] **Step 9: Commit**

```bash
git add SurfaceRenderer.h SurfaceRenderer.cpp Sandbox.cpp
git commit -m "feat: composite Physarum overlay into the single-pass surface shader"
```

---

### Task 12: Control-pipe commands

**Files:**
- Modify: `Sandbox.cpp`

**Interfaces:**
- Consumes: `physarumField->setEnabled(bool)`, `physarumField->clear()`-equivalent — actually `Sim` has `clear()` but `PhysarumField` doesn't expose it yet; add `void PhysarumField::clear(void) { sim.clear(); }` to `PhysarumField.h`/`.cpp` as part of this task, since it's only needed here.
- Produces: pipe verbs `physarum on|off`, `physarumClear`, `physarumSeed <x> <y>` (adds a one-shot manual node at the given cell coordinates, for validation without digging).

- [ ] **Step 1: Add `PhysarumField::clear()`**

Modify `PhysarumField.h`, immediately after `setNodes`'s declaration:

```cpp
	void clear(void); // Clears the trail/age state and re-scatters agents (forwards to Sim::clear)
```

Modify `PhysarumField.cpp`, immediately after `setNodes`'s definition:

```cpp
void PhysarumField::clear(void)
	{
	sim.clear();
	}
```

- [ ] **Step 2: Add the pipe verbs**

Modify `Sandbox.cpp`. Add immediately after the `rdSpeed` command block (after line ~2682, before the next unrelated command in the if/else-if chain):

```cpp
			else if(isToken(tokens[0],"physarum"))
				{
				/* physarum on|off */
				if(tokens.size()==2&&physarumField!=0)
					physarumField->setEnabled(isToken(tokens[1],"on"));
				else if(tokens.size()!=2)
					std::cerr<<"Wrong number of arguments for physarum control pipe command (expected on|off)"<<std::endl;
				}
			else if(isToken(tokens[0],"physarumClear"))
				{
				if(physarumField!=0)
					physarumField->clear();
				}
			else if(isToken(tokens[0],"physarumSeed"))
				{
				/* physarumSeed <x> <y> — manual test node at the given cell coordinates */
				if(tokens.size()==3&&physarumField!=0)
					{
					std::vector<Physarum::Node> nodes;
					Physarum::Node n;
					n.pos=Physarum::Vec2{atof(tokens[1].c_str()),atof(tokens[2].c_str())};
					n.strength=10.0;
					nodes.push_back(n);
					physarumField->setNodes(nodes);
					}
				else
					std::cerr<<"Wrong number of arguments for physarumSeed control pipe command (expected <x> <y>)"<<std::endl;
				}
```

- [ ] **Step 3: Verify the full app builds**

Run: `cd ~/src/arsandbox-5.1 && make -j$(nproc) VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make 2>&1 | tail -40`
Expected: builds clean.

- [ ] **Step 4: Commit**

```bash
git add PhysarumField.h PhysarumField.cpp Sandbox.cpp
git commit -m "feat: add physarum control-pipe commands (on/off, clear, seed)"
```

---

### Task 13: Config file block

**Files:**
- Modify: `etc/SARndbox.cfg`

- [ ] **Step 1: Add the cfg block**

Modify `etc/SARndbox.cfg`. Add immediately after the "Gray-Scott reaction-diffusion overlay" block (after the `rdAutoSeed`-related lines, matching the existing section-header comment style):

```
	# --- Physarum living-network overlay ---
	# physarumEnabled: run the CPU trail simulation + duotone overlay
	#   (pipe: physarum on|off, physarumClear, physarumSeed <x> <y>)
	physarumEnabled true
	# physarumAgents: number of simulated agents (60000-120000 is a reasonable range)
	physarumAgents 80000
	# physarumElevMin/physarumElevMax (cm): the walkable band. Below elevMin is
	#   "permanent water territory" the network can never enter (it still feels
	#   attraction from a flooded node right up to this boundary); above elevMax
	#   is the peak, blocked the same way with no special attraction.
	physarumElevMin -1.0
	physarumElevMax 20.0
	# physarumWetDepthThreshold (cm): water depth at/above which a cell blocks
	#   the network regardless of elevation (a shallow puddle still blocks).
	physarumWetDepthThreshold 0.3
	# physarumNodeDepthThreshold (cm): terrain below this elevation counts as a
	#   dug basin and becomes a food node.
	physarumNodeDepthThreshold 3.0
	# physarumNodeWaterAmplify: how much standing water in a basin multiplies
	#   its node strength (0 = water has no effect, 1 = doubles strength at 1cm depth).
	physarumNodeWaterAmplify 2.0
	# physarumMaxNodes: cap on simultaneously-active nodes (strongest kept).
	physarumMaxNodes 16
```

- [ ] **Step 2: Verify the app starts and reads the new keys without error**

Run: `cd ~/src/arsandbox-5.1 && tools/run-synth.sh &` then check stderr for any `cfg` parse errors in the first few seconds, then stop it.
Expected: no cfg-related errors; app starts normally.

- [ ] **Step 3: Commit**

```bash
git add etc/SARndbox.cfg
git commit -m "feat: add physarum config block"
```

---

### Task 14: Juice — shoreline bloom + idle breathing

The approved spec's Technical Design/Rendering section calls for two payoff behaviors on top of the core mechanics: a bloom pulse when the network reaches a node's boundary, and a slow idle-breathing sway when nothing has changed for a while. This task implements both as **self-contained** additions to `PhysarumSim`/`PhysarumField` rather than reusing `FistBump::ShockwaveManager` — that class's construction is gated together with `fistBumpEnabled` at its one confirmed call site, and whether it's safe to spawn shockwaves from an unrelated feature when fistbump is disabled was not confirmed during planning. A self-contained pulse avoids that unverified cross-feature dependency; swapping in the shared shockwave pool later is a drop-in change that doesn't affect any interface committed to in Tasks 6-13.

**Files:**
- Modify: `PhysarumSim.h` (append: `Config` gains two fields, `Sim` gains bloom/idle state and accessors)
- Modify: `PhysarumSim.cpp` (append)
- Modify: `tests/PhysarumSim_test.cpp` (append)
- Modify: `PhysarumField.h` / `PhysarumField.cpp` (`updateTexture()` applies the visual effect — GL-adjacent, build-check only)

**Interfaces:**
- Consumes: `Sim::step()`, `Sim::setNodes()` (Task 5).
- Produces: `Config::bloomThreshold`, `Config::bloomDuration` (new fields); `struct BloomEvent{Vec2 pos;double startTime;};`; `double Sim::getIdleSeconds() const;`; `const std::vector<BloomEvent>& Sim::getActiveBlooms() const;` — `PhysarumField::updateTexture()` calls exactly these two accessors.

- [ ] **Step 1: Write the failing test**

Append to `tests/PhysarumSim_test.cpp`, before the final `if(g_failures)` block:

```cpp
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
	sim.step(1.0,&elev[0],10,10,&water[0],10,10);
	sim.step(1.0,&elev[0],10,10,&water[0],10,10);
	CHECK_NEAR(sim.getIdleSeconds(),2.0,1e-9);

	std::vector<Node> nodes;
	Node n; n.pos=Vec2{5,5}; n.strength=1.0;
	nodes.push_back(n);
	sim.setNodes(nodes); /* first real node list -> resets idle clock */
	CHECK_NEAR(sim.getIdleSeconds(),0.0,1e-9);

	sim.step(1.0,&elev[0],10,10,&water[0],10,10);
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
		sim.step(0.1,&elev[0],10,10,&water[0],10,10);
		if(!sim.getActiveBlooms().empty())
			bloomed=true;
		}
	CHECK(bloomed);
	CHECK(sim.getActiveBlooms().size()==std::size_t(1));

	/* Keep stepping a small amount (within bloomDuration) - still exactly one, not re-triggered: */
	sim.step(0.1,&elev[0],10,10,&water[0],10,10);
	CHECK(sim.getActiveBlooms().size()==std::size_t(1));

	/* Step past bloomDuration - it expires: */
	for(int i=0;i<40;++i)
		sim.step(0.1,&elev[0],10,10,&water[0],10,10); /* +4.0s, past the 2.0s duration */
	CHECK(sim.getActiveBlooms().empty());
	}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -Werror -I. PhysarumSim.cpp tests/PhysarumSim_test.cpp -o /tmp/pst 2>&1 | head -5`
Expected: FAIL with `error: 'class Physarum::Sim' has no member named 'getIdleSeconds'`

- [ ] **Step 3: Write the minimal implementation**

Modify `PhysarumSim.h`'s `Config` struct: add two fields and extend the constructor's initializer list (append `bloomThreshold`/`bloomDuration` immediately after `maxNodes`/before `rngSeed` in both the field list and the initializer list):

```cpp
	int maxNodes; // Cap on simultaneously-active nodes
	double bloomThreshold; // Density level at a node's own cell that triggers one bloom event
	double bloomDuration; // Seconds a bloom event stays in getActiveBlooms() before expiring
	unsigned int rngSeed; // Seed for the agent RNG (deterministic for tests)

	Config(void)
		:width(1),height(1),numAgents(0),
		 decayPerSecond(0.5),diffusePerSecond(0.6),depositPerSecond(1.0),
		 sensorAngle(0.5),sensorDist(6.0),turnRatePerSecond(2.0),speedPerSecond(6.0),
		 slopeCostWeight(4.0),elevMin(0.0),elevMax(1.0),wetDepthThreshold(0.3),
		 ageGrowPerSecond(0.5),ageDecayPerSecond(0.25),settledThreshold(0.15),
		 maxNodes(16),bloomThreshold(0.5),bloomDuration(3.0),rngSeed(1)
		{
		}
```

Add the `BloomEvent` struct immediately after `Basin`'s declaration:

```cpp
struct BloomEvent // A brief bloom pulse triggered when a node's own cell first crosses bloomThreshold
	{
	Vec2 pos;
	double startTime; // Sim::simTime at the moment the bloom fired
	};
```

Add new private members to `Sim` (immediately after `std::vector<Node> nodes;`):

```cpp
	double simTime; // Accumulated dt across all step() calls
	double lastNodeChangeTime; // simTime at the last setNodes() call that actually changed the node list
	std::vector<bool> nodeBloomed; // Parallel to `nodes`: has this node already fired its one bloom?
	std::vector<BloomEvent> blooms; // Currently-active bloom events (pruned of expired ones each step)
```

Add new public methods to `Sim` (immediately after `void clear(void);`):

```cpp
	double getIdleSeconds(void) const // Returns seconds since the node list last actually changed
		{
		return simTime-lastNodeChangeTime;
		}
	const std::vector<BloomEvent>& getActiveBlooms(void) const // Returns currently-active (non-expired) bloom events
		{
		return blooms;
		}
```

Modify `PhysarumSim.cpp`'s `Sim` constructor to initialize the two new members (append to the initializer list, after `rngState(...)`):

```cpp
Sim::Sim(const Config& cfg)
	:config(cfg),
	 density(std::size_t(cfg.width)*std::size_t(cfg.height),0.0f),
	 age(std::size_t(cfg.width)*std::size_t(cfg.height),0.0f),
	 agentPos(cfg.numAgents),
	 agentHeading(cfg.numAgents),
	 rngState(cfg.rngSeed!=0?cfg.rngSeed:1),
	 simTime(0.0),lastNodeChangeTime(0.0)
	{
	for(unsigned int i=0;i<cfg.numAgents;++i)
		{
		agentPos[i]=Vec2{nextRandom()*double(cfg.width),nextRandom()*double(cfg.height)};
		agentHeading[i]=nextRandom()*2.0*M_PI;
		}
	}
```

Replace `Sim::setNodes`'s definition with a version that detects real changes and resets bloom-tracking:

```cpp
static bool nodesEqual(const std::vector<Node>& a,const std::vector<Node>& b)
	{
	if(a.size()!=b.size())
		return false;
	for(std::size_t i=0;i<a.size();++i)
		{
		if(std::fabs(a[i].pos.x-b[i].pos.x)>1e-9||std::fabs(a[i].pos.y-b[i].pos.y)>1e-9||
		   std::fabs(a[i].strength-b[i].strength)>1e-9)
			return false;
		}
	return true;
	}

void Sim::setNodes(const std::vector<Node>& newNodes)
	{
	std::vector<Node> capped=capNodes(newNodes,config.maxNodes);
	if(!nodesEqual(capped,nodes))
		lastNodeChangeTime=simTime;
	nodes=capped;
	nodeBloomed.assign(nodes.size(),false);
	}
```

Modify `Sim::step`'s end (immediately before its closing brace, after the existing `updateAge(...)` call) to advance `simTime`, check for new blooms, and prune expired ones:

```cpp
	diffuseAndDecay(&density[0],config.width,config.height,config.diffusePerSecond,config.decayPerSecond,dt);
	updateAge(&age[0],&density[0],config.width,config.height,config.settledThreshold,config.ageGrowPerSecond,config.ageDecayPerSecond,dt);

	simTime+=dt;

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

	std::vector<BloomEvent> stillActive;
	for(std::size_t i=0;i<blooms.size();++i)
		if(simTime-blooms[i].startTime<config.bloomDuration)
			stillActive.push_back(blooms[i]);
	blooms=stillActive;
	}
```

(This replaces the closing `}` that previously ended `step()` right after the `updateAge` call — the brace shown above is `step()`'s real closing brace.)

Add `#include <cmath>` to `PhysarumSim.cpp`'s includes if not already present from Task 5 (it is — Task 5 already added it for `std::cos`/`std::sin`).

- [ ] **Step 4: Run test to verify it passes**

Run: `cd ~/src/arsandbox-5.1 && g++ -std=c++17 -Wall -Wextra -Werror -I. PhysarumSim.cpp tests/PhysarumSim_test.cpp -o /tmp/pst && /tmp/pst`
Expected: `PhysarumSim_test: OK`

- [ ] **Step 5: Run the full suite**

Run: `cd ~/src/arsandbox-5.1 && ./tests/run_tests.sh`
Expected: `ALL TESTS PASSED`

- [ ] **Step 6: Apply the visual effect in `PhysarumField::updateTexture()`**

No automated test for this step (GL-adjacent, build-check only, same as Task 6).

Modify `PhysarumField.cpp`'s `updateTexture` to add an idle-breathing brightness sway and a bloom highlight on top of the packed density/age values, before uploading:

```cpp
void PhysarumField::updateTexture(GLContextData& contextData) const
	{
	DataItem* dataItem=contextData.retrieveDataItem<DataItem>(this);

	const float* density=sim.getDensity();
	const float* age=sim.getAge();
	std::vector<GLfloat>& buf=const_cast<std::vector<GLfloat>&>(uploadBuffer);
	std::size_t numCells=std::size_t(size[0])*std::size_t(size[1]);

	/* Idle breathing: a slow, subtle brightness sway once nothing has
	   changed for a few seconds. Grace period + ramp keep it from kicking in
	   the instant a node stops changing. */
	double idle=sim.getIdleSeconds();
	double idleGrace=4.0,idleRamp=6.0,idleAmplitude=0.15,idleFrequency=0.5;
	double idleness=(idle-idleGrace)/idleRamp;
	if(idleness<0.0) idleness=0.0;
	if(idleness>1.0) idleness=1.0;
	float breathe=float(1.0+idleness*idleAmplitude*std::sin(idle*idleFrequency));

	for(std::size_t i=0;i<numCells;++i)
		{
		buf[i*4+0]=density[i]*breathe;
		buf[i*4+1]=age[i];
		buf[i*4+2]=0.0f;
		buf[i*4+3]=0.0f;
		}

	/* Shoreline bloom: a brief radial brightness pulse around each active
	   bloom's position, strongest at its center and fading over its lifetime. */
	const std::vector<Physarum::BloomEvent>& blooms=sim.getActiveBlooms();
	for(std::size_t b=0;b<blooms.size();++b)
		{
		int cx=int(blooms[b].pos.x+0.5),cy=int(blooms[b].pos.y+0.5);
		int radius=6;
		for(int dy=-radius;dy<=radius;++dy)
			for(int dx=-radius;dx<=radius;++dx)
				{
				int x=cx+dx,y=cy+dy;
				if(x<0||x>=size[0]||y<0||y>=size[1])
					continue;
				double dist=std::sqrt(double(dx*dx+dy*dy));
				double falloff=dist<double(radius)?(1.0-dist/double(radius)):0.0;
				std::size_t idx=std::size_t(y)*std::size_t(size[0])+std::size_t(x);
				buf[idx*4+0]=buf[idx*4+0]+float(falloff*0.6);
				}
		}

	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,dataItem->texture);
	glTexSubImage2D(GL_TEXTURE_RECTANGLE_ARB,0,0,0,size[0],size[1],GL_RGBA,GL_FLOAT,&buf[0]);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB,0);
	}
```

Add `#include <cmath>` to `PhysarumField.cpp`'s includes.

- [ ] **Step 7: Verify the full app builds**

Run: `cd ~/src/arsandbox-5.1 && make -j$(nproc) VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make 2>&1 | tail -40`
Expected: builds clean.

- [ ] **Step 8: Commit**

```bash
git add PhysarumSim.h PhysarumSim.cpp tests/PhysarumSim_test.cpp PhysarumField.h PhysarumField.cpp
git commit -m "feat: add Physarum shoreline bloom and idle-breathing juice"
```

---

### Task 15: Full build + synth validation (end-to-end, no hardware)

**Files:** none (validation only).

- [ ] **Step 1: Full clean build**

Run: `cd ~/src/arsandbox-5.1 && make -j$(nproc) VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make 2>&1 | tail -60`
Expected: builds clean, `bin/SARndbox` produced.

- [ ] **Step 2: Run the full pure-logic test suite one more time**

Run: `cd ~/src/arsandbox-5.1 && ./tests/run_tests.sh`
Expected: `ALL TESTS PASSED`.

- [ ] **Step 3: Run on the synth stream and confirm the behaviors from the spec's Validation section**

Run: `cd ~/src/arsandbox-5.1 && tools/run-synth.sh`

Confirm, via the control pipe (`bin/pipe.fifo`) and visual inspection:
- A chartreuse-to-violet duotone network is visible somewhere on the terrain within the first ~30-60s (agents scattered randomly should find *some* trail/each other even before a node exists).
- `echo "physarumSeed 300 200" > bin/pipe.fifo` (adjust coordinates to land within the synth scene's walkable band) — confirm a branch visibly grows toward that point over the following seconds.
- Send `addWater 0.8` near a dug/synth-low area, then `echo "physarumClear" > bin/pipe.fifo` followed by observing regrowth — confirm the network avoids the wet cells (rings the boundary rather than entering).
- Confirm the network never appears above the configured `physarumElevMax` band (near the highest hill) or below `physarumElevMin` (in the permanently deep zone of the synth scene, if present).
- `echo "physarum off" > bin/pipe.fifo` then `echo "physarum on" > bin/pipe.fifo` — confirm it stops updating and resumes.
- After `physarumSeed`, watch for a brief brightness bloom around that point once the branch reaches it (Task 14's shoreline bloom).
- Leave the scene completely untouched for ~15-20s after the network has settled — confirm a slow, subtle brightness sway becomes visible (Task 14's idle breathing), and that touching a node (another `physarumSeed` or a dig) makes it stop swaying immediately.
- Leave it running unattended for a few minutes — confirm no crash, no runaway memory growth (a symptom of an unbounded density value — `top`/`ps` memory should stay flat since all buffers are fixed-size), and that old trail continues to fade where untouched (density decay working).

- [ ] **Step 4: Record the outcome**

No commit for this task (it's validation, not a code change) — if any check fails, open a fresh task (not covered by this plan) to fix the specific regression found, following the same TDD discipline for anything fixable in `PhysarumSim`, or a direct fix + rebuild + re-validate for GL-side issues.

---

## Notes on deviations from the approved spec

The spec's "Elevation input (no readback needed)" section assumed Physarum would reuse `SandSculptTool`'s raw CPU depth buffer directly. During planning, exploration of the actual codebase found a cleaner, already-proven mechanism: the abyss creature system's throttled `GridRequest`/`readBathymetryTexture`/`readQuantityTexture` pattern (4Hz, async, mutex-guarded, confirmed to already avoid the CFL-readback-stall problem) can supply **both** elevation and water depth in one combined per-feature request. This plan uses that mechanism (a second, Physarum-owned `GridRequest` instance) instead of the CPU depth buffer, because it: (a) is exactly precedented in this codebase rather than requiring a new raw-depth-to-world-elevation conversion whose exact code wasn't available to verify, (b) returns values already in the same world-space units `ReactionField::setElevationRange` uses (confirmed via `ReactionUpdateShader.fs`'s direct `elevMin` comparison against the same bathymetry texture), and (c) satisfies the spec's actual intent (no new stall) at least as well as the original plan. This is a plan-level implementation refinement, not a behavior change — every locked requirement and behavioral condition in the spec still holds.

The spec's Rendering/Juice section suggested reusing the existing shockwave ring-effect pool for the shoreline bloom. Task 14 instead implements bloom and idle-breathing as self-contained additions to `PhysarumSim`/`PhysarumField`, because `FistBump::ShockwaveManager`'s one confirmed call site gates spawning together with `fistBumpEnabled`, and whether spawning from an unrelated feature while fistbump is disabled is safe wasn't confirmed during planning. The self-contained version delivers the same visual payoff (a bloom pulse on first contact, a slow idle sway) without that unverified dependency, and doesn't foreclose swapping in the shared pool later — no interface any other task depends on would need to change.

Two residual gaps, both explicitly flagged inline rather than silently guessed: `PhysarumField.h`'s `Size` typedef (Task 6) is a reconstruction, not a verbatim copy of whatever header `ReactionField.h` actually gets it from — replace it with the real one before compiling. `PhysarumField::bindStateTexture`'s body (Task 6) mirrors the documented "re-assert the filter mode, it persists across binds" behavior but isn't a verbatim copy of `ReactionField::bindStateTexture` (that exact body wasn't fetched during planning) — functionally equivalent, worth a quick diff against the real one during implementation.
