/* PhysarumSim.cpp - see PhysarumSim.h. Pure CPU logic, no Vrui/OpenGL. */
#include "PhysarumSim.h"

#include <algorithm>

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

} // namespace Physarum
