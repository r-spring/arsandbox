/***********************************************************************
FistBumpDetector - State machine that recognizes a fistbump from tracked
hands: two fist-confident hands closing on each other above a speed
threshold and then making contact (or merging into one blob). Pure logic,
no Vrui/OpenGL dependency. Part of the SARndbox fistbump energy-wave
feature.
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

#include "FistBumpDetector.h"

#include <cstddef>
#include <vector>

namespace FistBump {

namespace {

/* Computes the separation distance and closing speed for a hand pair. The
   closing speed is the component of the relative velocity along the line
   joining the two centers, positive when the hands are approaching. Returns
   false for a degenerate (coincident) pair, in which case the pair is to be
   skipped. */
bool pairClosing(const TrackedHand& a,const TrackedHand& b,double& d,double& closingSpeed)
	{
	Vec2 sep=b.center-a.center;
	d=sep.len();
	if(d<1e-9)
		return false;
	Vec2 u=sep*(1.0/d);
	closingSpeed=(a.velocity-b.velocity).dot(u);
	return true;
	}

/* Clamps a value into the [0,1] range. */
double clamp01(double v)
	{
	if(v<0.0)
		return 0.0;
	if(v>1.0)
		return 1.0;
	return v;
	}

} // anonymous namespace

/****************************************
Methods of class FistBumpDetector::Config:
****************************************/

FistBumpDetector::Config::Config(void)
	:minFistConfidence(0.5),
	 minClosingSpeed(25.0), // world units/second (see FistBumpTypes.h); tune on hardware
	 contactDistFactor(1.1),
	 cooldown(1.0),
	 cooldownRadius(10.0),
	 maxStrengthSpeed(120.0), // world units/second mapped to full strength
	 mergeWindow(0.2)
	{
	}

/********************************
Methods of class FistBumpDetector:
********************************/

FistBumpDetector::FistBumpDetector(const Config& cfg)
	:config(cfg),
	 prevTime_(0.0),
	 hasPrev_(false)
	{
	}

bool FistBumpDetector::onCooldown(const Vec2& p,double time) const
	{
	for(std::vector<Fire>::const_iterator fIt=recentFires_.begin();fIt!=recentFires_.end();++fIt)
		{
		if((time-fIt->time)<config.cooldown&&dist(p,fIt->pos)<config.cooldownRadius)
			return true;
		}
	return false;
	}

void FistBumpDetector::recordFire(const Vec2& p,double time)
	{
	recentFires_.push_back(Fire{p,time});
	}

void FistBumpDetector::reset(void)
	{
	recentFires_.clear();
	firedPairs_.clear();
	prevTracks_.clear();
	hasPrev_=false;
	prevTime_=0.0;
	}

std::vector<BumpEvent> FistBumpDetector::update(const std::vector<TrackedHand>& tracks,double time)
	{
	std::vector<BumpEvent> events;

	/* (A) Housekeeping: prune cooldown records that have aged out: */
	{
	std::vector<Fire> kept;
	for(std::vector<Fire>::const_iterator fIt=recentFires_.begin();fIt!=recentFires_.end();++fIt)
		{
		if((time-fIt->time)<config.cooldown)
			kept.push_back(*fIt);
		}
	recentFires_.swap(kept);
	}

	/* Rearm bookkeeping: a fired pair stays suppressed only while both of its
	   hands are still present in the track list (active or recently-lost); a
	   fully vanished id releases the pair. Separation-based rearming happens
	   in the contact loop below. */
	{
	std::vector<std::pair<int,int> > keptPairs;
	for(std::size_t k=0;k<firedPairs_.size();++k)
		{
		bool loPresent=false;
		bool hiPresent=false;
		for(std::size_t i=0;i<tracks.size();++i)
			{
			if(tracks[i].id==firedPairs_[k].first)
				loPresent=true;
			if(tracks[i].id==firedPairs_[k].second)
				hiPresent=true;
			}
		if(loPresent&&hiPresent)
			keptPairs.push_back(firedPairs_[k]);
		}
	firedPairs_.swap(keptPairs);
	}

	/* Candidate bumps found this frame, tagged with the pair's hand ids so that
	   pairs sharing a hand (e.g. three fists touching) collapse to a single
	   event, while spatially-distinct simultaneous bumps both survive. */
	struct Cand
		{
		Vec2 pos;
		double strength;
		int idA;
		int idB;
		};
	std::vector<Cand> cands;

	/* (B) CONTACT candidates: fist pairs in this frame that are closing and in
	   contact. Tracks must be at least two frames old so that a spurious
	   single-frame detection cannot fire a bump. */
	std::vector<std::size_t> candidates;
	for(std::size_t i=0;i<tracks.size();++i)
		{
		const TrackedHand& h=tracks[i];
		if(!h.lost&&h.fistConfidence>=config.minFistConfidence&&h.matchedFrames>=2)
			candidates.push_back(i);
		}
	for(std::size_t ci=0;ci<candidates.size();++ci)
		for(std::size_t cj=ci+1;cj<candidates.size();++cj)
			{
			const TrackedHand& a=tracks[candidates[ci]];
			const TrackedHand& b=tracks[candidates[cj]];
			double d;
			double closingSpeed;
			if(!pairClosing(a,b,d,closingSpeed))
				continue;
			double contactDist=config.contactDistFactor*(a.radius+b.radius);
			/* Rearm/hysteresis: a pair that already fired must separate beyond
			   the contact distance before it may fire again; until then it is
			   suppressed no matter how long the fists stay pressed together. */
			{
			int idLo=a.id<b.id?a.id:b.id;
			int idHi=a.id<b.id?b.id:a.id;
			bool stillTouching=false;
			for(std::vector<std::pair<int,int> >::iterator fpIt=firedPairs_.begin();fpIt!=firedPairs_.end();++fpIt)
				if(fpIt->first==idLo&&fpIt->second==idHi)
					{
					if(d>contactDist)
						firedPairs_.erase(fpIt); /* Separated: rearm the pair */
					else
						stillTouching=true; /* Still touching: no re-fire */
					break;
					}
			if(stillTouching)
				continue;
			}
			if(closingSpeed>=config.minClosingSpeed&&d<=contactDist)
				{
				Cand c;
				c.pos=(a.center+b.center)*0.5;
				c.strength=clamp01(closingSpeed/config.maxStrengthSpeed);
				c.idA=a.id;
				c.idB=b.id;
				cands.push_back(c);
				}
			}

	/* (C) MERGE candidates: two closing fists that both vanished from active
	   tracking this frame within the merge window count as a contact. */
	if(hasPrev_&&(time-prevTime_)<=config.mergeWindow)
		{
		/* Ids still actively tracked this frame (lost==false): */
		std::vector<int> currentActiveIds;
		for(std::size_t i=0;i<tracks.size();++i)
			if(!tracks[i].lost)
				currentActiveIds.push_back(tracks[i].id);

		/* Fist candidates from the previous frame's snapshot: */
		std::vector<std::size_t> prevCandidates;
		for(std::size_t i=0;i<prevTracks_.size();++i)
			{
			const TrackedHand& h=prevTracks_[i];
			if(!h.lost&&h.fistConfidence>=config.minFistConfidence&&h.matchedFrames>=2)
				prevCandidates.push_back(i);
			}

		const double mergeProximityFactor=1.3;
		for(std::size_t ci=0;ci<prevCandidates.size();++ci)
			for(std::size_t cj=ci+1;cj<prevCandidates.size();++cj)
				{
				const TrackedHand& a=prevTracks_[prevCandidates[ci]];
				const TrackedHand& b=prevTracks_[prevCandidates[cj]];
				double d;
				double closingSpeed;
				if(!pairClosing(a,b,d,closingSpeed))
					continue;
				double contactDist=config.contactDistFactor*(a.radius+b.radius);
				if(closingSpeed>=config.minClosingSpeed&&d<=mergeProximityFactor*contactDist)
					{
					/* Merge signature: at least one of the pair is no longer actively
					   tracked. Two fists collapsing into one blob leave at most one
					   surviving track (the merged blob). A hand simply leaving the
					   frame also drops a track, so if exactly one survives it must sit
					   near the prior midpoint to count as a merge, not a departure. */
					bool aActive=false;
					bool bActive=false;
					for(std::vector<int>::const_iterator idIt=currentActiveIds.begin();idIt!=currentActiveIds.end();++idIt)
						{
						if(*idIt==a.id)
							aActive=true;
						if(*idIt==b.id)
							bActive=true;
						}
					if(!aActive||!bActive)
						{
						Vec2 mid=(a.center+b.center)*0.5;
						/* Both vanished: only believable as a merge if the pair
						   could have physically reached contact since the previous
						   frame at its closing speed; otherwise a glitched frame
						   that drops all tracks would fire a phantom bump at a
						   stale midpoint. */
						bool merged=(!aActive&&!bActive)&&d<=contactDist+closingSpeed*(time-prevTime_);
						if(!merged&&(aActive||bActive))
							{
							/* Exactly one survived: a real blob merge leaves the
							   surviving track near the prior midpoint AND grown,
							   since two merged fists form a bigger blob (~sqrt(2)
							   times the equivalent radius); a hand merely leaving
							   the frame leaves an unchanged survivor behind. */
							int survId=aActive?a.id:b.id;
							double maxPrevRadius=a.radius>b.radius?a.radius:b.radius;
							for(std::size_t ti=0;ti<tracks.size();++ti)
								if(!tracks[ti].lost&&tracks[ti].id==survId&&dist(tracks[ti].center,mid)<=0.5*contactDist&&tracks[ti].radius>=1.2*maxPrevRadius)
									{
									merged=true;
									mid=tracks[ti].center;
									}
							}
						if(merged)
							{
							Cand c;
							c.pos=mid;
							c.strength=clamp01(closingSpeed/config.maxStrengthSpeed);
							c.idA=a.id;
							c.idB=b.id;
							cands.push_back(c);
							}
						}
					}
				}
		}

	/* (D) Accept candidates. Reject a candidate if it is within the spatial-
	   temporal cooldown of a bump from a PREVIOUS frame, or if either of its
	   hands has already fired this frame (shared-hand de-duplication). This-
	   frame fires are recorded only after the loop so they do not spatially
	   suppress a distinct simultaneous bump. */
	std::vector<int> usedIds;
	std::vector<Fire> newFires;
	for(std::size_t k=0;k<cands.size();++k)
		{
		const Cand& c=cands[k];
		if(onCooldown(c.pos,time))
			continue;
		bool shared=false;
		for(std::vector<int>::const_iterator idIt=usedIds.begin();idIt!=usedIds.end();++idIt)
			if(*idIt==c.idA||*idIt==c.idB)
				{
				shared=true;
				break;
				}
		if(shared)
			continue;
		BumpEvent ev;
		ev.position=c.pos;
		ev.strength=c.strength;
		ev.time=time;
		events.push_back(ev);
		newFires.push_back(Fire{c.pos,time});
		usedIds.push_back(c.idA);
		usedIds.push_back(c.idB);
		/* Record the normalized pair so it cannot re-fire until it separates: */
		firedPairs_.push_back(std::make_pair(c.idA<c.idB?c.idA:c.idB,c.idA<c.idB?c.idB:c.idA));
		}
	for(std::size_t k=0;k<newFires.size();++k)
		recordFire(newFires[k].pos,newFires[k].time);

	/* (E) Save this frame's snapshot for next-frame merge detection: */
	prevTracks_=tracks;
	prevTime_=time;
	hasPrev_=true;

	return events;
	}

} // namespace FistBump
