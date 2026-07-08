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

}
