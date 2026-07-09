/***********************************************************************
Shockwave - Value type for a single expanding energy ring plus a manager
holding the small pool of currently-active rings. Pure logic, no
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

#include "Shockwave.h"

#include <algorithm>
#include <cstddef>

namespace FistBump {

/**************************
Methods of struct Shockwave:
**************************/

double Shockwave::radiusAt(double t) const
	{
	double age=t-startTime;
	if(age<=0)
		return 0.0;
	double r=speed*age;
	return r<maxRadius?r:maxRadius;
	}

double Shockwave::amplitudeAt(double t) const
	{
	double age=t-startTime;
	if(age<0.0||age>=lifetime)
		return 0.0;
	double frac=age/lifetime;
	return baseAmplitude*(1.0-frac);
	}

bool Shockwave::expiredAt(double t) const
	{
	/* The wave lives for its full lifetime; maxRadius only caps expansion (see
	   radiusAt), so a ring that reaches the rim persists and fades instead of
	   vanishing the instant it peaks. */
	return (t-startTime)>=lifetime;
	}

/*****************************************
Methods of class ShockwaveManager::Config:
*****************************************/

ShockwaveManager::Config::Config(void)
	:speed(30.0),maxRadius(50.0),ringWidth(3.0),baseAmplitude(1.0),lifetime(2.0),
	 maxActive(8)
	{
	color[0]=0.3f;
	color[1]=0.6f;
	color[2]=1.0f;
	}

/*********************************
Methods of class ShockwaveManager:
*********************************/

ShockwaveManager::ShockwaveManager(const Config& cfg)
	:config(cfg)
	{
	}

void ShockwaveManager::spawn(const BumpEvent& e,double time,bool waterless)
	{
	double s=e.strength;
	if(s<0.0)
		s=0.0;
	if(s>1.0)
		s=1.0;

	/* Ignore zero-strength bumps; an invisible wave would still evict a live ring from the pool: */
	if(s<=0.0)
		return;

	Shockwave w;
	w.origin=e.position;
	w.startTime=time;
	w.speed=config.speed;
	w.maxRadius=config.maxRadius;
	w.ringWidth=config.ringWidth;
	w.baseAmplitude=config.baseAmplitude*s;
	w.lifetime=config.lifetime;
	w.color[0]=config.color[0];
	w.color[1]=config.color[1];
	w.color[2]=config.color[2];
	w.waterless=waterless;

	if(active_.size()<config.maxActive)
		{
		active_.push_back(w);
		}
	else
		{
		/* Pool is full: replace the wave with the smallest startTime (the oldest). */
		if(active_.empty())
			return;
		std::size_t oldest=0;
		for(std::size_t i=1;i<active_.size();++i)
			if(active_[i].startTime<active_[oldest].startTime)
				oldest=i;
		active_[oldest]=w;
		}
	}

void ShockwaveManager::update(double time)
	{
	active_.erase(std::remove_if(active_.begin(),active_.end(),
	                             [time](const Shockwave& w){return w.expiredAt(time);}),
	              active_.end());
	}

void ShockwaveManager::reset(void)
	{
	active_.clear();
	}

} // namespace FistBump
