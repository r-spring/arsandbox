/* EggTriggers.h — pure-logic terrain predicates + egg state engine.
   No Vrui/OpenGL includes: unit-testable with plain g++. */
#ifndef EGGTRIGGERS_INCLUDED
#define EGGTRIGGERS_INCLUDED

#include <vector>
#include <utility>

namespace Eggs {

struct GridView // Non-owning view of a row-major float grid
	{
	int width,height;
	const float* data;
	float at(int x,int y) const
		{
		return data[size_t(y)*size_t(width)+size_t(x)];
		}
	bool inBounds(int x,int y) const
		{
		return x>=0&&x<width&&y>=0&&y<height;
		}
	};

struct Peak
	{
	int x,y;
	float elev;
	float prominence;
	};

std::vector<Peak> findPeaks(const GridView& elev,float minProminence,int minSeparationCells);

struct CraterParams
	{
	int rimRadiusCells;
	float minDepth;
	float minRelief;
	};

struct CraterHit
	{
	int cx,cy;
	float rimElev,floorElev;
	};

bool detectCrater(const GridView& elev,const CraterParams& p,CraterHit& out);

struct TwinPeaksParams
	{
	float minProminence;
	float maxElevDiff;
	int minSeparationCells,maxSeparationCells;
	};

struct TwinPeaksHit
	{
	Peak a,b;
	};

bool detectTwinPeaks(const GridView& elev,const TwinPeaksParams& p,TwinPeaksHit& out);

struct LagoonParams
	{
	float minDepth;
	int minAreaCells,maxAreaCells;
	};

struct LagoonHit
	{
	float cx,cy;
	int areaCells;
	std::vector<std::pair<int,int> > shore;
	};

bool detectLagoon(const GridView& waterDepth,const LagoonParams& p,LagoonHit& out);

struct FlatParams
	{
	float maxRange;
	int borderMarginCells;
	};

bool detectFlat(const GridView& elev,const FlatParams& p);

struct DeepDigHit
	{
	int x,y;
	float elev;
	};

bool detectDeepDig(const GridView& elev,float elevThreshold,DeepDigHit& out);

}

#endif
