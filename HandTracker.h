/***********************************************************************
HandTracker - Assigns persistent identities to per-frame hand detections
and estimates each hand's velocity and "fist confidence". Pure logic, no
Vrui/OpenGL dependency. Part of the SARndbox fistbump energy-wave feature.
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

#ifndef HANDTRACKER_INCLUDED
#define HANDTRACKER_INCLUDED

#include <vector>

#include "FistBumpTypes.h"

namespace FistBump {

class HandTracker
	{
	/* Embedded classes: */
	public:
	struct Config
		{
		double maxMatchDist; // Max distance (world units) to associate a sample with an existing track
		double velSmoothing; // EMA factor 0..1 for velocity (0 = raw, ->1 = heavily smoothed)
		double fistSmoothing;// EMA factor 0..1 for fist confidence
		int fistMaxFingers;  // fingerCount <= this is treated as a fist (raw value 1.0) this frame
		double lostLinger;   // Seconds to retain an unmatched track as recently-lost (lost==true)
		Config(void); // Sets sensible defaults (see HandTracker.cpp)
		};

	/* Elements: */
	private:
	Config config;
	std::vector<TrackedHand> tracks_; // All live and recently-lost tracks
	std::vector<TrackedHand> active_; // Subset with lost==false; returned by update()
	int nextId_;                      // Next id to hand out
	double lastTime_;                 // Time of previous update()
	bool hasLastTime_;                // Whether lastTime_ is valid

	/* Constructors and destructors: */
	public:
	explicit HandTracker(const Config& cfg=Config());

	/* Methods: */
	/* Advance one frame. 'samples' are this frame's detections; 'time' is a
	   monotonic timestamp in seconds. Returns the currently-active tracks
	   (lost==false) in a stable order. */
	const std::vector<TrackedHand>& update(const std::vector<HandSample>& samples,double time);
	/* All tracks including recently-lost ones still within lostLinger. Used by
	   the detector to recognize the "two fists merged into one blob" case. */
	const std::vector<TrackedHand>& tracks(void) const {return tracks_;}
	const Config& getConfig(void) const {return config;}
	void reset(void);
	};

} // namespace FistBump

#endif
