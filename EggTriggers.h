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

std::vector<Peak> findPeaks(const GridView& elev,float minProminence,int minSeparationCells,int borderMarginCells=0);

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
	int peakBorderMarginCells;      /* exclude peak candidates within N cells of any grid edge; default 12 */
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

enum EggId { EggVolcano=0,EggTwinPeaks,EggLagoon,EggFlat,EggDeepDig,NumEggs };

struct EggEvent
	{
	EggId id;
	float x=0.0f,y=0.0f;      /* primary location, grid cells (Flat: grid center) */
	float x2=0.0f,y2=0.0f;    /* secondary location (TwinPeaks peak b), else 0 */
	float value=0.0f;    /* crater depth / lagoon area / min elev / 0 */
	float value2=0.0f;   /* Volcano only: rim elevation (crust band center), else 0 */
	std::vector<std::pair<int,int> > shore; /* Lagoon only */
	};

struct EggEngineConfig
	{
	bool enabled[NumEggs];          /* default all true */
	double cooldown[NumEggs];       /* sec after fire before re-arm check; default 120 */
	double rearmClear[NumEggs];     /* sec predicate must be FALSE to re-arm; default 10 */
	double flatHold;                /* sec flatness must persist to fire; default 8 */
	CraterParams crater;            /* defaults: {6,1.5f,2.0f} */
	TwinPeaksParams twins;          /* defaults: {2.5f,1.0f,60,300,12} */
	LagoonParams lagoon;            /* defaults: {0.3f,400,40000} */
	FlatParams flat;                /* defaults: {1.0f,40} */
	float deepDigThreshold;         /* elevation units; default -8.0f */
	EggEngineConfig(void);          /* fills the defaults above */
	};

class EggEngine
	{
	public:
	EggEngine(const EggEngineConfig& cfg);
	/* waterDepth may be null (water sim off): Lagoon is skipped. */
	std::vector<EggEvent> evaluate(const GridView& elev,const GridView* waterDepth,double now);
	const char* stateName(EggId id) const; /* "armed"|"cooldown"|"waiting-clear"|"holding"|"disabled" */
	void setEnabled(EggId id,bool enabled);
	private:
	EggEngineConfig config;
	enum State { Armed,Cooldown,WaitingClear } state[NumEggs];
	double stateTime[NumEggs];      /* Cooldown: until; WaitingClear: clear-since */
	double flatSince;               /* <0 = not currently flat */
	};

}

#endif
