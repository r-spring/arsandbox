/* EggTriggers.cpp */
#include "EggTriggers.h"
#include <cmath>
#include <algorithm>

namespace Eggs {

namespace {
const int kRingSamples=16;
const double kPi=3.14159265358979323846;
}

std::vector<Peak> findPeaks(const GridView& g,float minProminence,int minSeparationCells,int borderMarginCells)
	{
	std::vector<Peak> result;
	int r=minSeparationCells/2;
	if(r<1) r=1;
	int m=borderMarginCells;
	for(int y=0;y<g.height;++y)
		for(int x=0;x<g.width;++x)
			{
			/* Border-margin reject: sand piled against the physical box walls
			   reads as a false "peak" right at the grid edge (observed live at
			   x=4 on a 639-wide grid). Border cells still contribute to other
			   candidates' isMax/prominence checks below; only their own
			   candidacy is suppressed. */
			if(x<m||x>=g.width-m||y<m||y>=g.height-m) continue;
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
	std::vector<Peak> ps=findPeaks(g,p.minProminence,p.minSeparationCells,p.peakBorderMarginCells);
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

bool detectLagoon(const GridView& g,const LagoonParams& p,LagoonHit& out)
	{
	const int W=g.width,H=g.height;
	std::vector<signed char> label(size_t(W)*size_t(H),0); /* 0 unvisited, 1 wet-visited */
	std::vector<int> stack;
	bool found=false;
	int bestArea=0;
	for(int y0=0;y0<H;++y0)
		for(int x0=0;x0<W;++x0)
			{
			size_t i0=size_t(y0)*size_t(W)+size_t(x0);
			if(label[i0]!=0||g.data[i0]<=p.minDepth) continue;
			/* Flood-fill this wet component. */
			std::vector<int> cells;
			bool touchesBorder=false;
			label[i0]=1;
			stack.push_back(int(i0));
			while(!stack.empty())
				{
				int i=stack.back(); stack.pop_back();
				cells.push_back(i);
				int x=i%W,y=i/W;
				if(x==0||x==W-1||y==0||y==H-1) touchesBorder=true;
				const int nx[4]={x-1,x+1,x,x},ny[4]={y,y,y-1,y+1};
				for(int k=0;k<4;++k)
					{
					if(!g.inBounds(nx[k],ny[k])) continue;
					size_t ni=size_t(ny[k])*size_t(W)+size_t(nx[k]);
					if(label[ni]==0&&g.data[ni]>p.minDepth)
						{
						label[ni]=1;
						stack.push_back(int(ni));
						}
					}
				}
			int area=int(cells.size());
			if(touchesBorder||area<p.minAreaCells||area>p.maxAreaCells) continue;
			if(found&&area<=bestArea) continue;
			/* Qualifying lagoon: centroid + sampled shore. */
			found=true; bestArea=area;
			double sx=0.0,sy=0.0;
			std::vector<std::pair<int,int> > shoreAll;
			for(size_t c=0;c<cells.size();++c)
				{
				int x=cells[c]%W,y=cells[c]/W;
				sx+=x; sy+=y;
				bool isShore=false;
				const int nx[4]={x-1,x+1,x,x},ny[4]={y,y,y-1,y+1};
				for(int k=0;k<4&&!isShore;++k)
					if(g.inBounds(nx[k],ny[k])&&g.at(nx[k],ny[k])<=p.minDepth)
						isShore=true;
				if(isShore) shoreAll.push_back(std::make_pair(x,y));
				}
			out.areaCells=area;
			out.cx=float(sx/double(area));
			out.cy=float(sy/double(area));
			out.shore.clear();
			size_t step=shoreAll.size()<=16?1:shoreAll.size()/16;
			for(size_t s=0;s<shoreAll.size()&&out.shore.size()<16;s+=step)
				out.shore.push_back(shoreAll[s]);
			}
	return found;
	}

bool detectFlat(const GridView& g,const FlatParams& p)
	{
	int m=p.borderMarginCells;
	if(g.width<=2*m||g.height<=2*m) return false;
	float lo=3.4e38f,hi=-3.4e38f;
	for(int y=m;y<g.height-m;++y)
		for(int x=m;x<g.width-m;++x)
			{
			float v=g.at(x,y);
			if(v<lo) lo=v;
			if(v>hi) hi=v;
			if(hi-lo>p.maxRange) return false;
			}
	return true;
	}

bool detectDeepDig(const GridView& g,float elevThreshold,DeepDigHit& out)
	{
	bool found=false;
	for(int y=0;y<g.height;++y)
		for(int x=0;x<g.width;++x)
			{
			float v=g.at(x,y);
			if(v<=elevThreshold&&(!found||v<out.elev))
				{
				found=true;
				out.x=x; out.y=y; out.elev=v;
				}
			}
	return found;
	}

EggEngineConfig::EggEngineConfig(void)
	{
	for(int i=0;i<NumEggs;++i)
		{
		enabled[i]=true;
		cooldown[i]=120.0;
		rearmClear[i]=10.0;
		}
	flatHold=8.0;
	crater.rimRadiusCells=6; crater.minDepth=1.5f; crater.minRelief=2.0f;
	twins.minProminence=2.5f; twins.maxElevDiff=1.0f;
	twins.minSeparationCells=60; twins.maxSeparationCells=300;
	twins.peakBorderMarginCells=12;
	lagoon.minDepth=0.3f; lagoon.minAreaCells=400; lagoon.maxAreaCells=40000;
	flat.maxRange=1.0f; flat.borderMarginCells=40;
	deepDigThreshold=-8.0f;
	}

EggEngine::EggEngine(const EggEngineConfig& cfg)
	:config(cfg),flatSince(-1.0)
	{
	for(int i=0;i<NumEggs;++i)
		{
		state[i]=Armed;
		stateTime[i]=0.0;
		}
	}

std::vector<EggEvent> EggEngine::evaluate(const GridView& elev,const GridView* waterDepth,double now)
	{
	std::vector<EggEvent> fired;
	for(int i=0;i<NumEggs;++i)
		{
		EggId id=EggId(i);
		if(!config.enabled[i]) continue;
		/* Evaluate this egg's predicate: */
		bool hit=false;
		EggEvent e;
		e.id=id; e.x=e.y=e.x2=e.y2=0.0f; e.value=0.0f; e.value2=0.0f;
		switch(id)
			{
			case EggVolcano:
				{
				CraterHit h;
				if(detectCrater(elev,config.crater,h))
					{
					hit=true;
					e.x=float(h.cx); e.y=float(h.cy);
					e.value=h.rimElev-h.floorElev;
					e.value2=h.rimElev;
					}
				break;
				}
			case EggTwinPeaks:
				{
				TwinPeaksHit h;
				if(detectTwinPeaks(elev,config.twins,h))
					{
					hit=true;
					e.x=float(h.a.x); e.y=float(h.a.y);
					e.x2=float(h.b.x); e.y2=float(h.b.y);
					}
				break;
				}
			case EggLagoon:
				{
				LagoonHit h;
				if(waterDepth!=0&&detectLagoon(*waterDepth,config.lagoon,h))
					{
					hit=true;
					e.x=h.cx; e.y=h.cy;
					e.value=float(h.areaCells);
					e.shore=h.shore;
					}
				break;
				}
			case EggFlat:
				{
				if(detectFlat(elev,config.flat))
					{
					if(flatSince<0.0) flatSince=now;
					if(now-flatSince>=config.flatHold)
						{
						hit=true;
						e.x=float(elev.width)*0.5f;
						e.y=float(elev.height)*0.5f;
						}
					}
				else
					flatSince=-1.0;
				break;
				}
			case EggDeepDig:
				{
				DeepDigHit h;
				if(detectDeepDig(elev,config.deepDigThreshold,h))
					{
					hit=true;
					e.x=float(h.x); e.y=float(h.y);
					e.value=h.elev;
					}
				break;
				}
			default:
				break;
			}
		/* Advance the lifecycle: */
		switch(state[i])
			{
			case Armed:
				if(hit)
					{
					fired.push_back(e);
					state[i]=Cooldown;
					stateTime[i]=now+config.cooldown[i];
					if(id==EggFlat) flatSince=-1.0;
					}
				break;
			case Cooldown:
				if(now>=stateTime[i])
					{
					state[i]=WaitingClear;
					stateTime[i]=now;
					}
				break;
			case WaitingClear:
				if(hit)
					stateTime[i]=now; /* still present: reset clear timer */
				else if(now-stateTime[i]>=config.rearmClear[i])
					state[i]=Armed;
				break;
			}
		}
	return fired;
	}

const char* EggEngine::stateName(EggId id) const
	{
	if(!config.enabled[id]) return "disabled";
	switch(state[id])
		{
		case Armed: return id==EggFlat&&flatSince>=0.0?"holding":"armed";
		case Cooldown: return "cooldown";
		case WaitingClear: return "waiting-clear";
		}
	return "?";
	}

void EggEngine::setEnabled(EggId id,bool enabled)
	{
	config.enabled[id]=enabled;
	}

}
