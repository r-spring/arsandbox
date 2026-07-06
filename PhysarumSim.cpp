/* PhysarumSim.cpp - see PhysarumSim.h. Pure CPU logic, no Vrui/OpenGL. */
#include "PhysarumSim.h"

#include <algorithm>
#include <vector>

namespace Physarum
{

std::vector<Node> capNodes(const std::vector<Node>& in,int maxCount)
	{
	if(maxCount<=0)
		return std::vector<Node>();

	std::vector<Node> sorted=in;
	std::sort(sorted.begin(),sorted.end(),[](const Node& a,const Node& b)
		{
		return a.strength>b.strength;
		});

	if(int(sorted.size())>maxCount)
		sorted.resize(std::size_t(maxCount));

	return sorted;
	}

bool isWalkable(float elevation,float waterDepth,double elevMin,double elevMax,double wetDepthThreshold)
	{
	if(double(elevation)<=elevMin||double(elevation)>=elevMax)
		return false;
	if(double(waterDepth)>=wetDepthThreshold)
		return false;
	return true;
	}

std::vector<Basin> findBasins(const float* elevation,int w,int h,float depthThreshold,int minCellCount)
	{
	std::vector<Basin> result;
	if(w<=0||h<=0)
		return result;

	std::vector<bool> visited(std::size_t(w)*std::size_t(h),false);
	std::vector<int> stackX,stackY;

	for(int y0=0;y0<h;++y0)
		for(int x0=0;x0<w;++x0)
			{
			std::size_t idx0=std::size_t(y0)*std::size_t(w)+std::size_t(x0);
			if(visited[idx0]||elevation[idx0]>=depthThreshold)
				continue;

			/* Flood-fill this component (4-connected): */
			stackX.clear();
			stackY.clear();
			stackX.push_back(x0);
			stackY.push_back(y0);
			visited[idx0]=true;

			double sumX=0.0,sumY=0.0;
			float minElev=elevation[idx0];
			int count=0;

			while(!stackX.empty())
				{
				int x=stackX.back(); stackX.pop_back();
				int y=stackY.back(); stackY.pop_back();
				std::size_t idx=std::size_t(y)*std::size_t(w)+std::size_t(x);

				sumX+=double(x);
				sumY+=double(y);
				if(elevation[idx]<minElev)
					minElev=elevation[idx];
				++count;

				const int dx[4]={1,-1,0,0};
				const int dy[4]={0,0,1,-1};
				for(int d=0;d<4;++d)
					{
					int nx=x+dx[d],ny=y+dy[d];
					if(nx<0||nx>=w||ny<0||ny>=h)
						continue;
					std::size_t nidx=std::size_t(ny)*std::size_t(w)+std::size_t(nx);
					if(visited[nidx]||elevation[nidx]>=depthThreshold)
						continue;
					visited[nidx]=true;
					stackX.push_back(nx);
					stackY.push_back(ny);
					}
				}

			if(count>=minCellCount)
				{
				Basin b;
				b.centroid=Vec2{sumX/double(count),sumY/double(count)};
				b.depth=double(depthThreshold)-double(minElev);
				b.cellCount=count;
				result.push_back(b);
				}
			}

	return result;
	}

void diffuseAndDecay(float* density,int w,int h,double diffusePerSecond,double decayPerSecond,double dt)
	{
	if(w<=0||h<=0)
		return;

	double blend=diffusePerSecond*dt;
	if(blend<0.0) blend=0.0;
	if(blend>1.0) blend=1.0;
	double decayFactor=1.0-decayPerSecond*dt;
	if(decayFactor<0.0) decayFactor=0.0;

	std::vector<float> src(density,density+std::size_t(w)*std::size_t(h));

	for(int y=0;y<h;++y)
		for(int x=0;x<w;++x)
			{
			std::size_t idx=std::size_t(y)*std::size_t(w)+std::size_t(x);
			double sum=0.0;
			int n=0;
			if(x>0)   { sum+=double(src[idx-1]); ++n; }
			if(x<w-1) { sum+=double(src[idx+1]); ++n; }
			if(y>0)   { sum+=double(src[idx-std::size_t(w)]); ++n; }
			if(y<h-1) { sum+=double(src[idx+std::size_t(w)]); ++n; }
			double neighborAvg=n>0?sum/double(n):double(src[idx]);
			double blended=double(src[idx])*(1.0-blend)+neighborAvg*blend;
			density[idx]=float(blended*decayFactor);
			}
	}

void updateAge(float* age,const float* density,int w,int h,double settledThreshold,double growPerSecond,double decayPerSecond,double dt)
	{
	if(w<=0||h<=0)
		return;

	for(std::size_t idx=0;idx<std::size_t(w)*std::size_t(h);++idx)
		{
		double a=double(age[idx]);
		if(double(density[idx])>=settledThreshold)
			a+=growPerSecond*dt;
		else
			a-=decayPerSecond*dt;
		if(a<0.0) a=0.0;
		if(a>1.0) a=1.0;
		age[idx]=float(a);
		}
	}

double steerHeading(double centerSense,double leftSense,double rightSense,double currentHeading,double turnRatePerSecond,double dt)
	{
	double turn=turnRatePerSecond*dt;

	if(centerSense>=leftSense&&centerSense>=rightSense)
		return currentHeading; // Straight ahead is at least as good as either side

	if(leftSense>rightSense)
		return currentHeading-turn; // Left strictly better -> turn left
	else
		return currentHeading+turn; // Right strictly better, or an exact tie -> turn right (tie-break)
	}

} // namespace Physarum
