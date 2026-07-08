/* EggTriggers.cpp */
#include "EggTriggers.h"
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

}
