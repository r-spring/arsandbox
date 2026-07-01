/***********************************************************************
Shockwave - Value type for a single expanding energy ring plus a manager
holding the small pool of currently-active rings. This is the single
source of truth read by both render halves (the surface-shader glow/warp
and the water-table pulse). Pure logic, no Vrui/OpenGL dependency. Part of
the SARndbox fistbump energy-wave feature.
Copyright (c) 2026. GNU GPL v2 or later.
***********************************************************************/

#ifndef FISTBUMP_SHOCKWAVE_INCLUDED
#define FISTBUMP_SHOCKWAVE_INCLUDED

#include <cstddef>
#include <vector>

#include "FistBumpTypes.h"

namespace FistBump {

struct Shockwave
	{
	Vec2 origin;          // Ring center (detection-plane world units, cm)
	double startTime;     // Spawn time (seconds)
	double speed;         // Ring expansion speed (world units/second)
	double maxRadius;     // Ring stops growing past this radius (world units)
	double ringWidth;     // Half-thickness of the visible wavefront (world units)
	double baseAmplitude; // Peak amplitude at spawn (already scaled by bump strength)
	double lifetime;      // Seconds until fully faded
	float color[3];       // Glow color RGB (0..1)

	/* Current ring radius: speed*age, clamped to maxRadius. */
	double radiusAt(double t) const;
	/* Current amplitude: baseAmplitude decayed over lifetime; 0 outside [start,start+lifetime]. */
	double amplitudeAt(double t) const;
	/* True once the wave has faded (age>=lifetime) or reached maxRadius. */
	bool expiredAt(double t) const;
	};

class ShockwaveManager
	{
	/* Embedded classes: */
	public:
	struct Config
		{
		double speed;         // Default ring expansion speed (world units (cm)/s)
		double maxRadius;     // Default max radius (world units (cm))
		double ringWidth;     // Default wavefront half-thickness (world units (cm))
		double baseAmplitude; // Amplitude for a strength==1 bump
		double lifetime;      // Default lifetime (s)
		float color[3];       // Default glow color
		std::size_t maxActive;// Hard cap on simultaneous waves (matches shader array size)
		Config(void); // Sets sensible defaults (see Shockwave.cpp)
		};

	/* Elements: */
	private:
	Config config;
	std::vector<Shockwave> active_;

	/* Constructors and destructors: */
	public:
	explicit ShockwaveManager(const Config& cfg=Config());

	/* Methods: */
	/* Spawn a wave from a bump. The bump's strength (0..1) scales baseAmplitude.
	   If the pool is full, the oldest wave is replaced. */
	void spawn(const BumpEvent& e,double time);
	/* Retire expired waves. Call once per frame before reading active(). */
	void update(double time);
	const std::vector<Shockwave>& active(void) const {return active_;}
	const Config& getConfig(void) const {return config;}
	void reset(void);
	};

} // namespace FistBump

#endif
