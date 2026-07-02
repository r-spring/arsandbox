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

#include "HandTracker.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace FistBump {

/************************************
Methods of class HandTracker::Config:
************************************/

HandTracker::Config::Config(void)
	:maxMatchDist(8.0),velSmoothing(0.3),fistSmoothing(0.4),
	 fistMaxFingers(1),lostLinger(0.3)
	{
	}

/****************************
Methods of class HandTracker:
****************************/

HandTracker::HandTracker(const Config& cfg)
	:config(cfg),nextId_(0),lastTime_(0.0),hasLastTime_(false)
	{
	}

void HandTracker::reset(void)
	{
	tracks_.clear();
	active_.clear();
	nextId_=0;
	hasLastTime_=false;
	lastTime_=0.0;
	}

const std::vector<TrackedHand>& HandTracker::update(const std::vector<HandSample>& samples,double time)
	{
	/* Step 1 (matching): Greedy nearest-neighbor association between all
	   existing tracks (including recently-lost ones) and this frame's
	   samples, using squared distance with the maxMatchDist threshold. */
	struct Candidate
		{
		std::size_t trackIndex;
		std::size_t sampleIndex;
		double dist2;
		};

	double maxMatchDist2=config.maxMatchDist*config.maxMatchDist;
	std::vector<Candidate> candidates;
	for(std::size_t i=0;i<tracks_.size();++i)
		for(std::size_t j=0;j<samples.size();++j)
			{
			double d2=dist2(tracks_[i].center,samples[j].center);
			if(d2<=maxMatchDist2)
				{
				Candidate c;
				c.trackIndex=i;
				c.sampleIndex=j;
				c.dist2=d2;
				candidates.push_back(c);
				}
			}

	/* Sort candidate pairs by ascending distance, breaking ties by
	   (trackIndex, then sampleIndex) ascending for determinism: */
	std::sort(candidates.begin(),candidates.end(),
		[](const Candidate& a,const Candidate& b)
			{
			if(a.dist2!=b.dist2)
				return a.dist2<b.dist2;
			if(a.trackIndex!=b.trackIndex)
				return a.trackIndex<b.trackIndex;
			return a.sampleIndex<b.sampleIndex;
			});

	/* Walk the sorted candidates, assigning each pair only if neither its
	   track nor its sample has already been claimed: */
	std::vector<bool> trackMatched(tracks_.size(),false);
	std::vector<bool> sampleMatched(samples.size(),false);
	std::vector<std::size_t> sampleToTrack(samples.size(),0);
	for(std::size_t k=0;k<candidates.size();++k)
		{
		const Candidate& c=candidates[k];
		if(!trackMatched[c.trackIndex]&&!sampleMatched[c.sampleIndex])
			{
			trackMatched[c.trackIndex]=true;
			sampleMatched[c.sampleIndex]=true;
			sampleToTrack[c.sampleIndex]=c.trackIndex;
			}
		}

	/* Remember the original track count so that step 3's appends do not
	   disturb the indices used by step 4: */
	std::size_t origTrackCount=tracks_.size();

	/* Step 2 (update matched tracks): Fold each matched sample into its
	   associated track, smoothing velocity and fist confidence: */
	for(std::size_t j=0;j<samples.size();++j)
		{
		if(!sampleMatched[j])
			continue;
		std::size_t i=sampleToTrack[j];
		const HandSample& s=samples[j];
		/* Use the track's OWN last-seen time for the delta so a track reacquired
		   after a dropout gets a correct average velocity, not one inflated by a
		   single frame's dt: */
		double dtTrack=time-tracks_[i].lastSeenTime;
		Vec2 rawVel=(dtTrack>0.0)?(s.center-tracks_[i].center)*(1.0/dtTrack):tracks_[i].velocity;
		tracks_[i].velocity=tracks_[i].velocity*config.velSmoothing+rawVel*(1.0-config.velSmoothing);
		double rawFist=(s.fingerCount<=config.fistMaxFingers)?1.0:0.0;
		tracks_[i].fistConfidence=tracks_[i].fistConfidence*config.fistSmoothing+rawFist*(1.0-config.fistSmoothing);
		tracks_[i].center=s.center;
		tracks_[i].radius=s.radius;
		tracks_[i].fingerCount=s.fingerCount;
		tracks_[i].lost=false;
		tracks_[i].lastSeenTime=time;
		++tracks_[i].matchedFrames;
		}

	/* Step 3 (new tracks): Spawn a fresh track for every unmatched sample: */
	for(std::size_t j=0;j<samples.size();++j)
		{
		if(sampleMatched[j])
			continue;
		TrackedHand h;
		h.id=nextId_++;
		h.center=samples[j].center;
		h.velocity=Vec2(0,0);
		h.radius=samples[j].radius;
		h.fingerCount=samples[j].fingerCount;
		/* Seed the confidence EMA from zero so a brand-new track cannot appear
		   fully fist-confident on its very first frame: */
		double rawFist=(samples[j].fingerCount<=config.fistMaxFingers)?1.0:0.0;
		h.fistConfidence=rawFist*(1.0-config.fistSmoothing);
		h.lost=false;
		h.lastSeenTime=time;
		h.matchedFrames=1;
		tracks_.push_back(h);
		}

	/* Step 4 (unmatched existing tracks): Mark every pre-existing track that
	   was not matched this frame as recently-lost, leaving its motion state
	   untouched. Only original track indices are candidates here. */
	for(std::size_t i=0;i<origTrackCount;++i)
		{
		if(!trackMatched[i])
			tracks_[i].lost=true;
		}

	/* Step 5 (expire): Drop any track whose last sighting is older than the
	   lostLinger window: */
	std::vector<TrackedHand> kept;
	kept.reserve(tracks_.size());
	for(std::size_t i=0;i<tracks_.size();++i)
		{
		if((time-tracks_[i].lastSeenTime)<=config.lostLinger)
			kept.push_back(tracks_[i]);
		}
	tracks_.swap(kept);

	/* Step 6: Rebuild the active subset (lost==false) preserving order: */
	active_.clear();
	for(std::size_t i=0;i<tracks_.size();++i)
		{
		if(!tracks_[i].lost)
			active_.push_back(tracks_[i]);
		}

	/* Step 7: Record this frame's timestamp for the next delta: */
	lastTime_=time;
	hasLastTime_=true;

	return active_;
	}

} // namespace FistBump
