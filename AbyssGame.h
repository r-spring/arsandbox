/***********************************************************************
AbyssGame - Whale-vs-kraken creature simulation for the Into the Deep
AR Sandbox feature (Phase 3). Owns creature state and game logic:
whales spawn in shallows and descend toward krakens via NavField
gradient-following; krakens lurk in deep basins; contact triggers a
fight whose outcome is tilted by how the crowd has sculpted the terrain.
Pure CPU logic, no Vrui/OpenGL dependency. Part of the SARndbox
Into the Deep feature.
Copyright (c) 2026.

This file is part of the Augmented Reality Sandbox (SARndbox).

The Augmented Reality Sandbox is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the
License, or (at your option) any later version.

The Augmented Reality Sandbox is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License along
with the Augmented Reality Sandbox; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA
***********************************************************************/

#ifndef ABYSSGAME_INCLUDED
#define ABYSSGAME_INCLUDED

#include <random>
#include <vector>

/* Forward declaration — full definition in NavField.h */
class NavField;

class AbyssGame
	{
	/* Embedded classes: */
	public:
	static const int maxCreatures=7; // One whale plus up to six squids

	struct Creature
		{
		int   species;    // 0 = whale, 1 = kraken
		float x,y;        // nav-grid coordinates
		float heading;    // radians, 0 = +X direction
		float animPhase;  // accumulates with speed; drives shader animation
		float scale;      // render scale multiplier (1.0 = nominal)
		float glow;       // 0..1; raised when highlighted or fighting
		float fightFlash; // 0..1; pulses at ~4 Hz during FIGHT state
		float mouth;      // 0..1 jaw opening (whale only): yawns on the tail-slap
		                  // display, gapes on dive-hunts and fight bites; drives
		                  // the shader's jaw carve + teeth accents
		float fightPhase; // 0..1 progress through the current bite/grapple/swallow fight
		float ingest;     // 0..1 squid swallow progress (squid only)
		float grapple;    // 0..1 squid tentacle-grapple reach (squid only)
		float wormPressure; // 0..1 RD worm pressure; makes squids avoid and swim harder
		int   state;      // internal state enum, exposed for debugging/telemetry
		};

	struct Fish
		{
		float x,y;       // nav-grid coordinates
		float heading;   // radians, 0 = +X direction
		float animPhase; // tail beat / shimmer phase
		float scale;     // render scale multiplier
		float glow;      // 0..1 luminance
		};

	/* Creature state enum values (stored in Creature::state): */
	enum WhaleState
		{
		WHALE_WANDER    = 0,
		WHALE_DESCEND   = 1,
		WHALE_DIG_HINT  = 2,
		WHALE_ENGAGE    = 3,
		WHALE_FIGHT     = 4,
		WHALE_RESPAWN   = 5
		};

	enum KrakenState
		{
		KRAKEN_LURK     = 10,
		KRAKEN_REVEALED = 11,
		KRAKEN_FIGHT    = 12,
		KRAKEN_RESPAWN  = 13
		};

	/* Constructors and destructors: */
	explicit AbyssGame(unsigned int randomSeed);

	/* Methods: */

	/* Set the desired creature counts; clamped so total <= maxCreatures. */
	void setCounts(int newNumWhales,int newNumKrakens);

	/* Return the current desired whale count (as set by setCounts and grown by spawnWhale). */
	int getNumWhales(void) const;

	/* Despawn all creatures and respawn them at default positions. */
	void reset(void);

	/* Advance the simulation by timeStep seconds.
	   Calls navField.setSources() with current kraken positions and
	   navField.recompute() as needed, then drives creature state machines. */
	void update(double timeStep,NavField& navField);

	/* Creature read-back: */
	int             getNumCreatures(void) const;
	const Creature& getCreature(int index) const;
	int             getNumFish(void) const;
	const Fish&     getFish(int index) const;

	/* Sonar-ping hook: returns true exactly once per frame when a fight
	   strike occurs this frame, writing the nav-grid position of the strike
	   into pingX/pingY (caller should forward to waveBurst). */
	bool pollSonarPing(float& pingX,float& pingY);

		/* Manual spawn helpers (called from control-pipe handlers): */
		void spawnWhale(void);
		void spawnKraken(void);
		bool triggerWormCapture(int squidIndex); // RD worm caught a squid; send a whale to swallow it without the fight beats
		void setKrakenWormPressure(int squidIndex,float x,float y,float radius,float strength); // Slight avoidance/render pressure from the RD worm tip

	/* Deep-Hunt ecosystem tuning (cm / seconds / counts / probability). */
	void setEcologyParams(float squidDepthThresholdCm,int cellsPerSquidCells,int maxSquidsCount,float squidAreaPerSquidCm2,
	                      float huntIntervalMinS,float huntIntervalMaxS,
	                      float squidRespawnMinS,float squidRespawnMaxS,
	                      float huntEscapeChanceProb);
	void setWhaleControl(float dirX,float dirY); // Player joystick steer; holds the whale in manual mode briefly, then it reverts to autonomous

	/* Optional terrain elevation hint (nav-grid resolution, row-major).
	   Call alongside navField.updateTerrain() when terrain changes.
	   Used to bias whale spawns toward shallow edges and kraken spawns
	   toward the deepest basins.  If never called, placement falls back
	   to navigability-mask heuristics. */
	void setTerrainHint(const float* elevations,int w,int h,float cellAreaCm2);

	/* Elements: */
	private:

	/* ---- per-creature internal state (parallel to creatures[]) ---- */
	struct CreaturePriv
		{
		double fightTimer;   // seconds remaining in FIGHT state
		double fightDuration;// total duration of the current fight (for phase math)
		double respawnTimer; // counts down to respawn
		int    fightPartner; // index of the opponent during FIGHT/RESPAWN
		float  wanderAngle;  // current wander-turn target (radians)
		double wanderTimer;  // seconds until next wander direction change
		float  hintX,hintY; // cached DIG_HINT position
		float  spawnX,spawnY;// home spawn point (re-used on respawn)

		/* Fight choreography (upgrade 1): cached orbit centre at fight start
		   and this creature's own orbital phase (radians). The two combatants
		   are seeded half a turn apart so they circle on opposite sides. */
		float  orbitCx,orbitCy;
		float  orbitAngle;

		/* Victory lap (upgrade 2): >0 while the winner performs its
		   celebratory tight circle after a resolved fight. Drives elevated
		   speed/glow inside the whale WANDER / kraken LURK handlers. Purely
		   internal — no public state enum value is added. */
		double victoryTimer;

		/* Idle micro-behaviour (upgrade 3): countdown to the next whale
		   tail-slap / kraken tentacle-flare, plus the remaining duration of an
		   in-progress micro-event (0 when none is active). */
		double microTimer;
		double microActive;

		/* Stuck watchdog (whale pathing): reference position sampled every few
		   seconds; too little net movement earns a strike, and repeated strikes
		   relocate the whale to fresh water. */
		float  stuckRefX,stuckRefY;
		double stuckTimer;
		int    stuckStrikes;

		/* Dig-hint nose bump (upgrade 4): free-running phase accumulator that
		   drives the small oscillation toward/away from the gap. */
		float  bumpPhase;

		/* Deep-Hunt ecosystem: whale hunt cadence + squid capture ink. */
		double huntTimer;      // whale: seconds until the next dive-hunt
		double telegraphTimer; // whale: pre-dive surface-spout countdown
		double inkTimer;       // squid: ink-puff timer after capture (render hook)
			double holdTimer;      // bite hit-stop; freezes only the fighting pair
			bool   bitePingFired;  // one-shot shockwave/RD wipe at jaw contact
			bool   wormCapture;    // squid was caught by RD worm; whale skips straight to swallow on contact
			float  wormAvoidX,wormAvoidY; // nav-grid RD worm tip to avoid
			float  wormAvoidRadius; // nav-grid radius over which avoidance fades out
			float  wormAvoidStrength; // 0..1 pressure used by movement and tentacle animation
			double chasePulseTimer; // seconds until next squid prey-directed kick
			double chasePulseActive; // >0 while a prey-directed kick is active
			float  chasePulseDistance; // nav-grid distance to travel during this kick
			float  chasePulseTravel; // nav-grid distance already travelled this kick
			float  chaseDirX,chaseDirY; // normalized direction picked at pulse start
			double eatTimer;     // seconds until this squid may snatch a school fish again
			double strikeTimer;  // >0 while the tentacle-strike visual plays (drives Creature::grapple)
			};

	struct FishPriv
		{
		float vx,vy; // nav-grid velocity
		};

	/* ---- members ---- */
	int numWhales;
	int numKrakens;

	/* Deep-Hunt ecosystem tuning + derived state (squid == species 1): */
	float squidDepthThreshold; // cm below sea level a cell must be to count as "deep water"
	int   cellsPerSquid;       // deep cells needed per squid (population scaling)
	int   maxSquids;           // hard cap on squid count
	int   targetSquids;        // derived from terrain each hint update: desired squid count
	float terrainCellAreaCm2;  // physical area of one terrain-hint cell, used for squid density cap
	float squidAreaPerSquidCm2; // minimum deep-band area per squid
	double squidRegenTimer;    // seconds until the next missing squid is added
	float huntIntervalMin,huntIntervalMax; // whale seconds between dive-hunts
	float squidRespawnMin,squidRespawnMax; // squid respawn seconds after capture
	float huntEscapeChance;    // 0 = whale always catches its target
	/* Manual joystick control of the whale (reverts to autonomous when it lapses): */
	double manualTimer;          // seconds of manual control left; >0 = player-driven
	float manualDirX,manualDirY; // last commanded steer direction (nav-grid axes, ~-1..1)

	std::vector<Creature>     creatures;   // flat array, whales first
	std::vector<CreaturePriv> priv;        // same indexing as creatures[]
	std::vector<Fish>         fish;        // small prey boids chased by squid
	std::vector<FishPriv>     fishPriv;    // same indexing as fish[]

	std::mt19937 rng;

	/* Terrain hint (nav-grid resolution): */
	int             hintW,hintH;
	std::vector<float> terrainHint; // empty until setTerrainHint() is called

	/* Sonar ping: set by update(), consumed by pollSonarPing(). */
	bool  pendingPing;
	float pingX_,pingY_;

	/* True when kraken positions have changed and navField needs recompute. */
	bool navDirty;

	/* False until the first population happened with a usable nav field;
	   creatures placed before any terrain arrived are re-homed once. */
	bool spawnsValid;

	/* Kraken source cells passed to NavField last frame (cell-snapped keys);
	   setSources is skipped while these are unchanged. */
	std::vector<int> lastSrcCells;

	/* ---- private helpers ---- */

	/* Derive targetSquids from the terrain hint (count of cells deeper than
	   squidDepthThreshold, scaled by cellsPerSquid, capped at maxSquids; 0 when
	   no cell is deep enough). Called from setTerrainHint. */
	void computeSquidTarget(void);

	/* Place a new creature in the array, choosing an appropriate spawn point. */
	void initWhale(int index,NavField& navField);
	void initKraken(int index,NavField& navField);
	void initFish(int index,NavField& navField);
	void updateFish(double dt,NavField& navField);
	bool nearestFish(float x,float y,float& outX,float& outY,float& outDist2) const;
	int  nearestFishIndex(float x,float y,float& outDist2) const; // -1 if none
	void eatFish(int index); // removes a fish (school auto-replenishes elsewhere)

	/* Find a spawn position in the navigable shallows (high elevation
	   navigable cell near a non-navigable region boundary).
	   Returns false if the nav field has no navigable cells. */
	bool findShallowSpawn(NavField& navField,float& outX,float& outY);

	/* Find a spawn position in the deep basins (maximally distant navigable
	   cell from all edges, or lowest elevation cell if terrain hint present). */
	bool findDeepSpawn(NavField& navField,float& outX,float& outY);

	/* Compute whale fighting strength: f(channel bottleneck + depth drop). */
	float whaleStrength(int wIdx,NavField& navField) const;

	/* Compute kraken fighting strength: f(lair depth + enclosure fraction). */
	float krakenStrength(int kIdx,NavField& navField) const;

	/* Resolve fight between whale wIdx and kraken kIdx.
	   Kills one, schedules respawn for the other. */
	void resolveFight(int wIdx,int kIdx,NavField& navField);

	/* Advance creature `i`'s circling-duel orbit + lunge motion for this
	   frame and write its fightFlash envelope. Shared by the whale and kraken
	   FIGHT handlers so both bank around the cached orbit centre in lockstep.
	   Relaxes navigability like ENGAGE but clamps to the grid. */
	void stepFightOrbit(int i,double dt,NavField& navField);

	/* Update a single whale creature given index. */
	void updateWhale(int i,double dt,NavField& navField);

	/* Update a single kraken creature given index. */
	void updateKraken(int i,double dt,NavField& navField);
	};

#endif
