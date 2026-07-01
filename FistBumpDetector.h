/***********************************************************************
FistBumpDetector - State machine that recognizes a fistbump from tracked
hands: two fist-confident hands closing on each other above a speed
threshold and then making contact (or merging into one blob). Pure logic,
no Vrui/OpenGL dependency. Part of the SARndbox fistbump energy-wave
feature. Copyright (c) 2026. GNU GPL v2 or later.
***********************************************************************/

#ifndef FISTBUMP_DETECTOR_INCLUDED
#define FISTBUMP_DETECTOR_INCLUDED

#include <vector>

#include "FistBumpTypes.h"

namespace FistBump {

class FistBumpDetector
	{
	/* Embedded classes: */
	public:
	struct Config
		{
		double minFistConfidence; // Both hands must have fistConfidence >= this
		double minClosingSpeed;   // Min closing speed (world units (cm)/s) along the line joining the hands
		double contactDistFactor; // Contact when center distance <= factor*(r1+r2)
		double cooldown;          // Seconds to suppress further bumps near a recent one
		double cooldownRadius;    // Spatial cooldown suppression radius (world units (cm))
		double maxStrengthSpeed;  // Closing speed (world units (cm)/s) that maps to strength==1
		double mergeWindow;       // Seconds: two closing fists lost together => bump
		Config(void); // Sets sensible defaults (see FistBumpDetector.cpp)
		};

	/* Elements: */
	private:
	Config config;
	struct Fire // A recent bump, for cooldown suppression
		{
		Vec2 pos;
		double time;
		};
	std::vector<Fire> recentFires_;
	/* Snapshot of the previous frame's tracks, for merge detection: */
	std::vector<TrackedHand> prevTracks_;
	double prevTime_;
	bool hasPrev_;

	/* Private methods: */
	bool onCooldown(const Vec2& p,double time) const;
	void recordFire(const Vec2& p,double time);

	/* Constructors and destructors: */
	public:
	explicit FistBumpDetector(const Config& cfg=Config());

	/* Methods: */
	/* Consume this frame's tracks (must include recently-lost ones, i.e. the
	   HandTracker::tracks() list) and the timestamp. Returns any bumps fired
	   this frame (usually empty). */
	std::vector<BumpEvent> update(const std::vector<TrackedHand>& tracks,double time);
	const Config& getConfig(void) const {return config;}
	void reset(void);
	};

} // namespace FistBump

#endif
