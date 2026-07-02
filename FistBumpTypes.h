/***********************************************************************
FistBumpTypes - Plain-old-data types shared by the fistbump energy-wave
feature's detection pipeline. Deliberately free of any Vrui/OpenGL
dependency so the gesture logic can be unit-tested with a vanilla
compiler. All positions are in the detection plane (world units;
centimeters in a standard SARndbox calibration) unless noted.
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

#ifndef FISTBUMPTYPES_INCLUDED
#define FISTBUMPTYPES_INCLUDED

#include <cmath>
#include <cstddef>

namespace FistBump {

/* Maximum number of simultaneously-active shockwaves (must match the SurfaceRenderer shader array size). */
const int kMaxShockwaves=8;

/* Minimal 2D vector, value semantics, no external deps. */
struct Vec2
	{
	double x;
	double y;
	Vec2(void):x(0.0),y(0.0){}
	Vec2(double x_,double y_):x(x_),y(y_){}
	Vec2 operator+(const Vec2& o) const {return Vec2(x+o.x,y+o.y);}
	Vec2 operator-(const Vec2& o) const {return Vec2(x-o.x,y-o.y);}
	Vec2 operator*(double s) const {return Vec2(x*s,y*s);}
	double dot(const Vec2& o) const {return x*o.x+y*o.y;}
	double len2(void) const {return x*x+y*y;}
	double len(void) const {return std::sqrt(len2());}
	};

inline double dist(const Vec2& a,const Vec2& b){return (a-b).len();}
inline double dist2(const Vec2& a,const Vec2& b){return (a-b).len2();}

/* One detected hand in a single frame (detection-plane world units). This is
   the decoupled input to the pipeline; the Sandbox adapter fills it from
   HandExtractor::Hand (center, radius) plus the new fingerCount field. */
struct HandSample
	{
	Vec2 center;     // Hand centroid in detection-plane world units (cm)
	double radius;   // Approximate hand radius in detection-plane world units (cm)
	int fingerCount; // Detected finger-tip corners (0..N); ~0 => closed fist
	HandSample(void):radius(0.0),fingerCount(0){}
	};

/* A hand with identity and motion, maintained across frames by HandTracker. */
struct TrackedHand
	{
	int id;                // Stable id across frames; -1 if unset
	Vec2 center;           // Latest centroid (detection-plane world units (cm))
	Vec2 velocity;         // Smoothed velocity (world units/second)
	double radius;         // Latest radius (detection-plane world units (cm))
	int fingerCount;       // Latest raw finger-tip count
	double fistConfidence; // Smoothed 0..1; high => looks like a fist
	bool lost;             // true if not matched this frame (recently-lost)
	double lastSeenTime;   // Time (s) of the last frame this hand was matched
	int matchedFrames;     // Number of frames this track has been matched (age)
	TrackedHand(void):id(-1),radius(0.0),fingerCount(0),fistConfidence(0.0),
	                  lost(false),lastSeenTime(0.0),matchedFrames(0){}
	};

/* Emitted by FistBumpDetector when a bump is recognized. */
struct BumpEvent
	{
	Vec2 position;   // Impact point (detection-plane world units (cm))
	double strength; // Normalized 0..1 intensity (from closing speed)
	double time;     // Detection time (seconds)
	BumpEvent(void):strength(0.0),time(0.0){}
	};

} // namespace FistBump

#endif
