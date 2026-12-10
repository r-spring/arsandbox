/***********************************************************************
synth-kinect - Generates a fully SYNTHETIC Kinect 3D-video stream (a
<prefix>.color + <prefix>.depth file pair, in the exact format written by
Kinect::FrameSaver) so SARndbox can be run WITHOUT a physical Kinect and
WITHOUT calibration, via:  SARndbox -f <prefix>

The synthetic scene is a straight-down depth camera looking at a sandbox:
a slope tilted across the box — the terrain ramps from +25 cm (colormap top /
white peak) on the left down to -30 cm (colormap bottom / deep navy) on the
right, the same tilt in every row. The grade is a steady piecewise-linear
slope, except the colorful land band between +9 and 0 cm is given DOUBLE the
horizontal width of the rest. It is a real multi-frame stream at
30 fps (with realistic per-pixel sensor noise), NOT a static frame, so the
water sim / frame averaging run as with a live sensor. Also emits a
matching BoxLayout so the geometry is self-consistent.

Usage: synth-kinect [seconds=60] [prefix=tools/synth]
Copyright (c) 2026. GNU GPL v2 or later.
***********************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <Misc/SizedTypes.h>
#include <Misc/Marshaller.h>
#include <IO/File.h>
#include <IO/OpenFile.h>
#include <Geometry/GeometryMarshallers.h>
#include <Kinect/Types.h>
#include <Kinect/FrameBuffer.h>
#include <Kinect/FrameSource.h>
#include <Kinect/ColorFrameWriter.h>
#include <Kinect/DepthFrameWriter.h>

using namespace Kinect;
typedef FrameSource::IntrinsicParameters IP;
typedef IP::PTransform PTransform;

/* Scene geometry (all in centimeters, straight-down camera). */
static const int W=512;          // depth frame width
static const int H=424;          // depth frame height
static const int ACTIVE_W=512;   // fake sandbox width inside the depth frame
static const int ACTIVE_H=384;   // fake sandbox height: 512x384 is exactly 4:3
static const int ACTIVE_Y0=(H-ACTIVE_H)/2; // top padding rows outside fake sandbox
static const double CAM_H=100.0; // camera height above the flat sandbox (cm)
/* Physical sandbox footprint: 40 in long x 30 in wide = 101.6 x 76.2 cm
   (true 4:3), matching the real box and the 4:3 window/screen. The Kinect
   depth stream is 512x424, so the synthetic sandbox occupies a centered
   512x384 active crop and the 20 extra rows above/below are invalid depth. */
static const double BOX_W=101.6; // sandbox long axis covered by the frame (cm) = 40 in
static const double BOX_D=76.2;  // sandbox wide axis covered by the frame (cm) = 30 in
/* DepthImageRenderer places mesh vertices at texel centers (x+0.5,y+0.5).
   Use sample-center spacing so the first and last valid synthetic samples land
   exactly on the fake BoxLayout corners. */
static const double SX=BOX_W/double(ACTIVE_W-1); // cm between active sample centers, x
static const double SY=BOX_D/double(ACTIVE_H-1); // cm between active sample centers, y
static const double CX=double(W)/2.0;   // frame center px
static const double CY=double(H)/2.0;   // frame center py
static const int INVALID_RAW_DEPTH=2047;
/* Real-sandbox profile: the physical box is 10 inches (25.4 cm) deep, so the
   full terrain span is ~25 cm — +15 cm of piled sand above the base plane and
   -10 cm of digging below it (base level raised vs the old +25/-30 fantasy). */
static const double HIGH=15.0;   // left-edge elevation (cm): the colormap top (white peak)
static const double LOW=-10.0;   // right-edge elevation (cm): the colormap bottom (deep navy)
static const double MID_HI=5.4;  // top of the double-width colorful land band
static const double MID_LO=0.0;  // base plane / sea level (green); bottom of the double-width band
/* Depth encoding: rawDepth (tenths of a mm) = (CAM_H - elevation)*10.
   depthProjection maps (px,py,rawDepth) -> camera (x,y,z) cm with z = -rawDepth/10.
   Flat sand (elev 0) -> rawDepth 1000 -> z=-100; a +25cm hill -> rawDepth 750 -> z=-75. */

static double hillElevation(int x,int /*y*/)
	{
	/* Piecewise-linear grade across the box, allocated so LAND (elevation >= 0,
	   HIGH..MID_LO) fills LAND_FRAC of the box width and UNDERWATER (MID_LO..LOW)
	   fills the rest — 2/3 land, 1/3 underwater. Within the land portion the
	   colorful MID_HI(+9)..MID_LO(0) band is given DOUBLE the per-cm width of the
	   +25..+9 range; the underwater range is a single steady (compressed) grade. */
	const double LAND_FRAC=2.0/3.0;  // land (elev>=0) share of the box width
	double t=double(x)/double(W-1);  // 0 at left, 1 at right
	double wTop=(HIGH-MID_HI)*1.0;   // +25 .. +9  (normal per-cm width)
	double wMid=(MID_HI-MID_LO)*2.0; // +9 .. 0    (double per-cm width)
	double wLand=wTop+wMid;          // total land weight
	double xA=(wTop/wLand)*LAND_FRAC;// width fraction at the +9 breakpoint
	double xB=LAND_FRAC;             // width fraction at sea level (land/water line)
	if(t<xA)
		return HIGH+(MID_HI-HIGH)*(t/xA);
	if(t<xB)
		return MID_HI+(MID_LO-MID_HI)*((t-xA)/(xB-xA));
	return MID_LO+(LOW-MID_LO)*((t-xB)/(1.0-xB));
	}

static bool insideSyntheticBox(int x,int y)
	{
	return x>=0&&x<W&&y>=ACTIVE_Y0&&y<ACTIVE_Y0+ACTIVE_H;
	}

static double depthPixelXToCm(int x)
	{
	return (double(x)+0.5-CX)*SX;
	}

static double depthPixelYToCm(int y)
	{
	return (double(y)+0.5-CY)*SY;
	}

/* ---- "abyss" scene: whale-vs-kraken game test (Into the Deep Phase 3) ----
   A shallow shelf on the left (whale zone, below sea level), a sand ridge in
   the middle (above the navigable line: the barrier), and a deep basin on the
   right (kraken lair). A channel through the ridge at mid-height "digs
   itself" between DIG_START and DIG_END seconds, simulating the crowd opening
   a path: the whale should go DIG_HINT -> DESCEND -> ENGAGE -> FIGHT.
   Below-zero terrain also gives the colormap dark low bands, so creatures
   pass the shader's darkness gate. All elevations in cm. */
static const double SHORE_E=8.0;     // left-edge shore elevation
static const double SHELF_E=-8.0;    // whale shelf elevation (navigable at seaLevel 0 / draft 2)
static const double RIDGE_E=6.0;     // barrier ridge elevation (non-navigable)
static const double BASIN_E=-26.0;   // kraken basin floor (keep above the -30 colormap bottom)
static const double CHANNEL_E=-8.0;  // dug channel floor elevation
static const int    SHORE_X0=0,SHORE_X1=60;    // shore ramp band (px)
static const int    RIDGE_X0=200,RIDGE_X1=280; // ridge band (px)
static const int    BASIN_X0=340;              // basin floor from here to the right edge
static const int    CHANNEL_HALF=28;           // channel half-height (px) around the mid row
static const double DIG_START=20.0;  // seconds: channel starts opening
static const double DIG_END=30.0;    // seconds: channel fully open

static double abyssElevation(int x,int y,double t)
	{
	/* Dig progress 0..1: */
	double dig=(t-DIG_START)/(DIG_END-DIG_START);
	if(dig<0.0) dig=0.0;
	if(dig>1.0) dig=1.0;

	if(x<SHORE_X1)
		{
		/* Shore ramp: SHORE_E at the left edge down to SHELF_E: */
		double s=double(x-SHORE_X0)/double(SHORE_X1-SHORE_X0);
		return SHORE_E+(SHELF_E-SHORE_E)*s;
		}
	if(x<RIDGE_X0)
		return SHELF_E; // whale shelf
	if(x<RIDGE_X1)
		{
		/* Ridge band; the channel corridor at mid-height digs down over time: */
		if(std::abs(y-int(CY))<=CHANNEL_HALF)
			return RIDGE_E+(CHANNEL_E-RIDGE_E)*dig;
		return RIDGE_E;
		}
	if(x<BASIN_X0)
		{
		/* Descent from the ridge foot down to the basin floor: */
		double s=double(x-RIDGE_X1)/double(BASIN_X0-RIDGE_X1);
		return SHELF_E+(BASIN_E-SHELF_E)*s;
		}
	return BASIN_E; // kraken basin
	}

/* ---- "islands" scene: raised border ridge, three slope-built islands ----
   The perimeter has a 1cm-wide +14cm crest and then drops steeply to the
   -10cm floor over the next 5cm inward. The three islands peak at +13cm.
   Their shoulders pass through +9cm, then descend to the -10cm floor over
   20cm and round gently into it. Static, no timed changes. Elevations in
   cm; the physical box is 40x30 in = 101.6x76.2 cm. */
static const double ISL_FLOOR          = -10.0; // floor / base level for the islands scene
static const double ISL_WALL_TOP       = 14.0;  // border ridge top (cm)
static const double ISL_WALL_CREST     = 1.0;   // flat ridge width at the edge (cm)
static const double ISL_WALL_RAMP      = 5.0;   // inward drop from ridge top to floor (cm)
static const double ISL_PEAK           = 13.0;  // island summit (cm)
static const double ISL_SHOULDER       = 9.0;   // elevation where the side begins (cm)
static const double ISL_PEAK_RADIUS    = 2.0;   // small rounded summit cap (cm)
static const double ISL_SHOULDER_RADIUS= 7.0;   // shoulder radius at +9cm (cm)
static const double ISL_SIDE_RUN       = 20.0;  // horizontal run from +9cm to -10cm floor
static const double ISL_SIDE_SLOPE     = (ISL_SHOULDER-ISL_FLOOR)/ISL_SIDE_RUN;
static const double ISL_ROUNDOUT_WIDTH = 6.0;   // final easing width into the floor (cm)

static double islandBump(double xc,double yc,double icx,double icy,double peak,double rad)
	{
	double dx=xc-icx, dy=yc-icy;
	return (peak-ISL_FLOOR)*std::exp(-(dx*dx+dy*dy)/(2.0*rad*rad));
	}

static double smootherStep(double x)
	{
	if(x<=0.0)
		return 0.0;
	if(x>=1.0)
		return 1.0;
	return x*x*x*(x*(x*6.0-15.0)+10.0);
	}

static double hermite(double t,double y0,double m0,double y1,double m1)
	{
	double t2=t*t,t3=t2*t;
	return (2.0*t3-3.0*t2+1.0)*y0+(t3-2.0*t2+t)*m0+(-2.0*t3+3.0*t2)*y1+(t3-t2)*m1;
	}

static double islandElevation(double xc,double yc,double icx,double icy)
	{
	double dx=xc-icx, dy=yc-icy;
	double r=std::sqrt(dx*dx+dy*dy);

	if(r<ISL_PEAK_RADIUS)
		return ISL_PEAK;

	if(r<ISL_SHOULDER_RADIUS)
		{
		double s=smootherStep((r-ISL_PEAK_RADIUS)/(ISL_SHOULDER_RADIUS-ISL_PEAK_RADIUS));
		return ISL_PEAK+(ISL_SHOULDER-ISL_PEAK)*s;
		}

	const double floorRadius=ISL_SHOULDER_RADIUS+ISL_SIDE_RUN;
	const double roundStart=floorRadius-ISL_ROUNDOUT_WIDTH;
	if(r<roundStart)
		return ISL_SHOULDER-ISL_SIDE_SLOPE*(r-ISL_SHOULDER_RADIUS);

	if(r<floorRadius)
		{
		double t=(r-roundStart)/ISL_ROUNDOUT_WIDTH;
		double y0=ISL_FLOOR+ISL_SIDE_SLOPE*ISL_ROUNDOUT_WIDTH;
		double m0=-ISL_SIDE_SLOPE*ISL_ROUNDOUT_WIDTH;
		return hermite(t,y0,m0,ISL_FLOOR,0.0);
		}

	return ISL_FLOOR;
	}

/* Perimeter ridge shared by the walled scenes: ISL_WALL_TOP flat crest at the box edge,
   then an ISL_WALL_RAMP inward drop to the given floor elevation; returns -1e9 inside. */
static double perimeterWall(double xc,double yc,double floorE)
	{
	double edge=std::min(BOX_W/2.0-std::fabs(xc),BOX_D/2.0-std::fabs(yc)); // 0 at edge, grows inward
	if(edge>=ISL_WALL_CREST+ISL_WALL_RAMP)
		return -1e9;
	if(edge<ISL_WALL_CREST)
		return ISL_WALL_TOP;
	double s=(edge-ISL_WALL_CREST)/ISL_WALL_RAMP;
	return ISL_WALL_TOP+(floorE-ISL_WALL_TOP)*s;
	}

static double islandsElevation(int x,int y)
	{
	double xc=depthPixelXToCm(x);  // cm from center, matched to rendered texel center
	double yc=depthPixelYToCm(y);  // cm from center, matched to rendered texel center

	double e=ISL_FLOOR;

	e=std::max(e,islandElevation(xc,yc,-27.0, 12.0)); // northwest
	e=std::max(e,islandElevation(xc,yc, 27.0, 12.0)); // northeast
	e=std::max(e,islandElevation(xc,yc,  0.0,-19.0)); // south

	/* Perimeter ridge: +14cm flat crest, then a 5cm inward drop to the floor. */
	return std::max(e,perimeterWall(xc,yc,ISL_FLOOR));
	}

/* ---- "volcano" scene: one huge central mountain with a wide summit
   caldera, ringed by a below-sea-level moat (reads as open sea on the
   colormaps, and holds real poured water) plus the islands scene's
   perimeter ridge. Static. Radial profile from the box center:
     0..VOL_CALDERA_R        flat caldera floor (+1cm)
     ..VOL_RIM_R             climb to the +20cm rim crest
     ..VOL_RIM_R+VOL_RIM_W   flat crest ring
     ..VOL_BASE_R            flank descent to the -10cm sea floor
     >VOL_BASE_R             sea floor (moat rings the whole mountain)
   All transitions smootherStep-eased. Elevations in cm. */
static const double VOL_FLOOR     = -10.0; // sea floor around the mountain
static const double VOL_RIM_TOP   = 20.0;  // caldera rim crest (cm)
static const double VOL_CALDERA_E = 1.0;   // caldera floor elevation (cm)
static const double VOL_CALDERA_R = 6.0;   // caldera floor radius (cm)
static const double VOL_RIM_R     = 11.0;  // radius where the rim crest starts
static const double VOL_RIM_W     = 2.0;   // flat crest ring width (cm)
static const double VOL_BASE_R    = 30.0;  // flank foot: back at the sea floor

static double volcanoElevation(int x,int y)
	{
	double xc=depthPixelXToCm(x),yc=depthPixelYToCm(y);
	double d=std::sqrt(xc*xc+yc*yc);

	double e;
	if(d<VOL_CALDERA_R)
		e=VOL_CALDERA_E;
	else if(d<VOL_RIM_R)
		e=VOL_CALDERA_E+(VOL_RIM_TOP-VOL_CALDERA_E)*smootherStep((d-VOL_CALDERA_R)/(VOL_RIM_R-VOL_CALDERA_R));
	else if(d<VOL_RIM_R+VOL_RIM_W)
		e=VOL_RIM_TOP;
	else if(d<VOL_BASE_R)
		e=VOL_RIM_TOP+(VOL_FLOOR-VOL_RIM_TOP)*smootherStep((d-VOL_RIM_R-VOL_RIM_W)/(VOL_BASE_R-VOL_RIM_R-VOL_RIM_W));
	else
		e=VOL_FLOOR;

	/* Same perimeter ridge as the islands scene, so poured water stays in: */
	return std::max(e,perimeterWall(xc,yc,VOL_FLOOR));
	}

/* ---- "islandmorph" scene: three small islands slowly become two big ones ----
   Over the WHOLE stream (progress p: 0->1), the lower-centre island C drifts
   up and to the left and MERGES with the upper-left island A into one big
   western landmass, while the upper-right island B swells into a big eastern
   one. C's original lower-centre site sinks back beneath the sea as its mass
   migrates, so a walkable-band overlay (Physarum) dies back there and regrows
   along the drift path, bridges the two merging western islands, and thickens
   on the two swelling landmasses. Islands sit in an open deep basin (-10 cm,
   colormap "sea") with NO perimeter wall, so every bit of walkable land is on
   terrain that is actually moving. All elevations in cm. */
static inline double lerp(double a,double b,double s){ return a+(b-a)*s; }

static double islandMorphElevation(int x,int y,double p)
	{
	double xc=depthPixelXToCm(x);  // cm from centre, matched to rendered texel center
	double yc=depthPixelYToCm(y);
	/* Island A (upper-left) grows and drifts down to the western merge point: */
	double axA=lerp(-24.0,-21.0,p), ayA=lerp( 12.0,-2.0,p), pkA=lerp(7.0,12.0,p), rA=lerp(9.0,11.0,p);
	/* Island C (lower-centre) migrates up-left into A -> one big western island: */
	double axC=lerp(  2.0,-14.0,p), ayC=lerp(-22.0,-6.0,p), pkC=lerp(6.0,12.0,p), rC=lerp(8.0,11.0,p);
	/* Island B (upper-right) swells in place into the big eastern island: */
	double axB=lerp( 24.0, 22.0,p), ayB=lerp( 12.0, 2.0,p), pkB=lerp(7.0,13.0,p), rB=lerp(9.0,13.0,p);
	double bump=0.0;
	bump=std::max(bump,islandBump(xc,yc,axA,ayA,pkA,rA));
	bump=std::max(bump,islandBump(xc,yc,axC,ayC,pkC,rC));
	bump=std::max(bump,islandBump(xc,yc,axB,ayB,pkB,rB));
	return ISL_FLOOR+bump;
	}

/* ---- "crater" scene: EGG-1 Volcano test — a big cosmetic cone for the
   human eye, plus a tiny precise caldera dip at the summit for the
   automated CraterParams predicate. detectCrater() (EggTriggers.cpp) scans
   the WATER TABLE's bathymetry grid, not depth-image pixels: Sandbox.cpp
   defaults Size wtSize(640,480), and that grid's domain is the SAME
   101.6x76.2cm box footprint this generator's BoxLayout covers, so the
   water grid is ~25% finer than the 512x384 active depth pixels
   (EGG_CELL_CM below) -- CraterParams' default rimRadiusCells=6 is a
   ~0.95cm-radius feature, NOT a sandbox-scale one. The local dip below
   reuses the exact proportions of EggTriggers_test.cpp's passing
   testDetectCrater case (dip/rim/cone radii 4/6/16 grid cells, rescaled
   from grid cells to cm via EGG_CELL_CM; amplitude 1.5x that test's for
   extra margin) so it clears CraterParams{rimRadiusCells=6,minDepth=1.5,
   minRelief=2.0} with ~3.75cm depth / ~6.75cm relief margins -- verified
   empirically offline against the real detectCrater() by resampling this
   exact function through WaterTable2.cpp's domain/cellSize/bathymetry-
   texel math (scratch harness, not part of the repo). */
static const double EGG_CELL_CM=BOX_W/640.0; // cm per water-grid cell (== BOX_D/480.0: same 4:3 aspect as wtSize(640,480))
static const double CRATER_DIP_CM=4.0*EGG_CELL_CM;    // ~0.64cm: caldera floor radius
static const double CRATER_CONE_CM=16.0*EGG_CELL_CM;  // ~2.54cm: local cone falls to 0
static const double CRATER_LOCAL_PEAK=18.0;  // cm, 1.5x the unit test's stampCone peak (extra margin)
static const double CRATER_BROAD_PEAK=6.0;   // cm: cosmetic mountain (visual only)
static const double CRATER_BROAD_RADIUS=35.0;// cm: cosmetic mountain falloff

static double craterElevation(int x,int y)
	{
	double xc=depthPixelXToCm(x),yc=depthPixelYToCm(y);
	double d=std::sqrt(xc*xc+yc*yc);

	/* Cosmetic mountain: negligible change (<0.2cm) across the local
	   structure's few-cm footprint below, so it can't perturb the check. */
	double broad=CRATER_BROAD_PEAK*(1.0-d/CRATER_BROAD_RADIUS);
	if(broad<0.0) broad=0.0;

	/* Local caldera: rim ring lands at ~6 water cells, outer ring at
	   ~12 water cells, exactly like the unit test's grid-cell version. */
	double cone=CRATER_LOCAL_PEAK*(1.0-d/CRATER_CONE_CM);
	if(cone<0.0) cone=0.0;
	if(d<CRATER_DIP_CM)
		cone-=6.0*(1.0-d/CRATER_DIP_CM)+4.5; // summit dip -> caldera floor (1.5x unit-test's 4.0/3.0)

	return broad+cone;
	}

/* ---- "twinpeaks" scene: EGG-2 test — two near-equal Gaussian summits.
   TwinPeaksParams defaults want minSeparationCells 60..300 water cells
   (9.5..47.6cm) and maxElevDiff<=1.0cm; TWIN_SEP_CM below sits mid-range
   (~139 water cells) and the two peak heights differ by 0.4cm. Unlike the
   crater, this predicate's radii (cm-scale, comparable to the "islands"
   scene's ISL_SHOULDER_RADIUS=7cm) are NOT tiny relative to depth-pixel
   spacing, so plain cm-distance Gaussians (like islandBump above) suffice. */
static const double TWIN_SEP_CM=22.0; // ~139 water-grid cells apart
static const double TWIN_RAD_CM=7.0;
static const double TWIN_PEAK_A=9.0,TWIN_PEAK_B=8.6;

static double twinPeaksElevation(int x,int y)
	{
	double xc=depthPixelXToCm(x),yc=depthPixelYToCm(y);
	double half=TWIN_SEP_CM*0.5;
	double dA=std::sqrt((xc+half)*(xc+half)+yc*yc);
	double dB=std::sqrt((xc-half)*(xc-half)+yc*yc);
	double bumpA=TWIN_PEAK_A*std::exp(-(dA*dA)/(2.0*TWIN_RAD_CM*TWIN_RAD_CM));
	double bumpB=TWIN_PEAK_B*std::exp(-(dB*dB)/(2.0*TWIN_RAD_CM*TWIN_RAD_CM));
	return bumpA>bumpB?bumpA:bumpB;
	}

/* ---- "flat" scene: EGG-4 test — dead flat everywhere, trivially inside
   FlatParams' default maxRange=1.0cm regardless of border margin cells. */
static double flatElevation(int,int)
	{
	return 2.0;
	}

/* ---- "deeppit" scene: EGG-5 test — a small deep pit comfortably past the
   default eggDeepDigThreshold=-8.0cm (floor -12cm; the whole area within
   ~2.67cm of center still reads <=-8cm, so interpolation onto the finer
   water grid can't round it back above threshold). */
static const double DEEPPIT_RADIUS_CM=8.0,DEEPPIT_DEPTH=-12.0;

static double deepPitElevation(int x,int y)
	{
	double xc=depthPixelXToCm(x),yc=depthPixelYToCm(y);
	double d=std::sqrt(xc*xc+yc*yc);
	return d<DEEPPIT_RADIUS_CM?DEEPPIT_DEPTH*(1.0-d/DEEPPIT_RADIUS_CM):0.0;
	}

/* ---- "natural" scene: three natural-looking islands of different sizes ----
   Irregular coastlines (angular lobes), elongated and rotated bodies, rough
   slopes (fractal value noise), a second summit on the big island and a small
   islet beside the low one. Same perimeter ridge as the islands scene so
   poured water stays in. Deterministic: the same stream every run. */
static const double NAT_FLOOR=-10.0; // sea floor (cm)

static double natHash(int ix,int iy,int seed)
	{
	unsigned int h=unsigned(ix)*374761393U+unsigned(iy)*668265263U+unsigned(seed)*2246822519U;
	h=(h^(h>>13))*1274126177U;
	h^=h>>16;
	return double(h&0xffffU)/65535.0*2.0-1.0; // -1..1
	}

static double natValueNoise(double x,double y,int seed)
	{
	int ix=int(std::floor(x)),iy=int(std::floor(y));
	double fx=smootherStep(x-ix),fy=smootherStep(y-iy);
	double a=natHash(ix,iy,seed),b=natHash(ix+1,iy,seed),c=natHash(ix,iy+1,seed),d=natHash(ix+1,iy+1,seed);
	return (a+(b-a)*fx)*(1.0-fy)+(c+(d-c)*fx)*fy;
	}

static double natFbm(double x,double y,int seed) // about -1..1, 4 octaves
	{
	double sum=0.0,amp=0.5;
	for(int o=0;o<4;++o,amp*=0.5,x*=2.03,y*=2.03)
		sum+=amp*natValueNoise(x,y,seed+o*101);
	return sum/0.9375;
	}

struct NatIsland
	{
	double cx,cy;     // center (cm)
	double peak;      // summit elevation (cm)
	double rx,ry;     // base radii along the rotated axes (cm)
	double angle;     // rotation (radians)
	double lobe[3];   // coastline lobe amplitudes for 2, 3 and 5 lobes
	double phase[3];  // lobe phases
	int seed;
	};

static double natIslandElevation(double xc,double yc,const NatIsland& is)
	{
	/* Warp the plane with smooth 2D noise so coastlines and flanks bend without radial streaks: */
	double dx=xc-is.cx+3.0*natFbm(xc/14.0,yc/14.0,is.seed);
	double dy=yc-is.cy+3.0*natFbm(xc/14.0+31.7,yc/14.0+17.3,is.seed);
	double ca=std::cos(is.angle),sa=std::sin(is.angle);
	double u=(dx*ca+dy*sa)/is.rx,v=(-dx*sa+dy*ca)/is.ry;
	double theta=std::atan2(v,u);
	/* Wobble the coastline with low-order lobes: */
	double wobble=1.0+is.lobe[0]*std::cos(2.0*theta+is.phase[0])+is.lobe[1]*std::cos(3.0*theta+is.phase[1])+is.lobe[2]*std::cos(5.0*theta+is.phase[2]);
	double r=std::sqrt(u*u+v*v)/wobble;
	if(r>=1.0)
		return NAT_FLOOR;
	/* Concave flanks, rounded top: */
	double h=std::pow(1.0-r*r,1.6);
	return NAT_FLOOR+(is.peak-NAT_FLOOR)*h;
	}

static double naturalElevation(int x,int y)
	{
	double xc=depthPixelXToCm(x),yc=depthPixelYToCm(y);
	static const NatIsland islands[]=
		{
		{-22.0, 6.0,15.0,26.0,17.0, 0.55,{0.10,0.08,0.05},{0.3,1.9,4.1},11}, // big, west, elongated
		{ 22.0,14.0,12.0,15.0,13.0,-0.40,{0.07,0.12,0.04},{2.2,0.6,3.3},23}, // medium, northeast
		{ 18.0,-17.0,9.5,12.0, 9.0, 1.20,{0.15,0.06,0.07},{1.1,2.8,0.4},37}, // low, southeast
		};
	double e=NAT_FLOOR;
	for(const NatIsland& is:islands)
		e=std::max(e,natIslandElevation(xc,yc,is));
	
	/* Second, lower summit on the big island's northern end, and a small islet off the low island: */
	NatIsland sub={-30.0,15.0,11.0,9.0,7.0,0.2,{0.08,0.05,0.04},{0.9,2.4,1.7},41};
	e=std::max(e,natIslandElevation(xc,yc,sub));
	NatIsland islet={4.0,-24.0,1.5,5.0,3.5,0.8,{0.12,0.10,0.05},{0.2,1.3,2.9},53};
	e=std::max(e,natIslandElevation(xc,yc,islet));
	
	/* Rough slopes: noise grows with height above the floor, so the sea floor stays gentle: */
	double above=(e-NAT_FLOOR)/25.0;
	e+=(0.6+2.4*std::min(above,1.0))*natFbm(xc/9.0,yc/9.0,7);
	
	return std::max(e,perimeterWall(xc,yc,NAT_FLOOR));
	}

int main(int argc,char** argv)
	{
	int seconds=argc>=2?atoi(argv[1]):60;
	const char* prefix=argc>=3?argv[2]:"tools/synth";
	const char* scene=argc>=4?argv[3]:"ramp"; // "ramp" (static slope), "abyss" (timed dig), "islands" (walled basin + 3 islands), "islandmorph" (3 islands morph into 2 over the whole stream), "volcano" (huge central caldera mountain in a sea moat), "crater" (EGG-1 Volcano test), "twinpeaks" (EGG-2 test), "flat" (EGG-4 test), "deeppit" (EGG-5 test), or "natural" (three natural-looking islands)
	bool abyssScene=strcmp(scene,"abyss")==0;
	bool islandsScene=strcmp(scene,"islands")==0;
	bool islandMorphScene=strcmp(scene,"islandmorph")==0;
	bool volcanoScene=strcmp(scene,"volcano")==0;
	bool craterScene=strcmp(scene,"crater")==0;
	bool twinPeaksScene=strcmp(scene,"twinpeaks")==0;
	bool flatScene=strcmp(scene,"flat")==0;
	bool deepPitScene=strcmp(scene,"deeppit")==0;
	bool naturalScene=strcmp(scene,"natural")==0;
	const int fps=30;
	const int ISLMORPH_REFRESH=4; // recompute the morphing terrain every N frames (the morph is slow)
	const int nframes=seconds*fps;
	Size depthSize(W,H);
	const int CW=640,CH=480; // dummy color size; Theora needs multiples of 16
	Size colorSize(CW,CH);

	std::string colorName=std::string(prefix)+".color";
	std::string depthName=std::string(prefix)+".depth";
	IO::FilePtr cf=IO::openFile(colorName.c_str(),IO::File::WriteOnly);
	cf->setEndianness(Misc::LittleEndian);
	IO::FilePtr df=IO::openFile(depthName.c_str(),IO::File::WriteOnly);
	df->setEndianness(Misc::LittleEndian);

	/* ---- Stream headers (mirror Kinect::FrameSaver::initialize) ---- */
	cf->write<Misc::UInt32>(2); // color format version
	df->write<Misc::UInt32>(6); // depth format version
	for(int i=0;i<3;++i)
		df->write<Misc::SInt32>(0); // dummy (invalid) depth correction
	df->write<Misc::UInt8>(0); // lossless depth compression

	/* Build the synthetic intrinsics: a simple affine (orthographic) depth projection. */
	IP ips;
	PTransform::Matrix m;
	for(int i=0;i<4;++i)
		for(int j=0;j<4;++j)
			m(i,j)=0.0;
	m(0,0)=SX; m(0,3)=-CX*SX;
	m(1,1)=SY; m(1,3)=-CY*SY;
	m(2,2)=-0.1;
	m(3,3)=1.0;
	ips.depthProjection=PTransform(m);
	ips.colorProjection=PTransform(m);
	ips.updateTransforms();

	IP::writeLensDistortion(ips.colorLensDistortion,*cf);
	Misc::Marshaller<PTransform>::write(ips.colorProjection,*cf);
	/* Raw (non-Theora) color stream: write size + streamHeaderSize=0, which tells
	   ColorFrameReader to synthesize gray frames from just a per-frame timestamp
	   (no pixel data, no Theora). SARndbox ignores color for the sandbox anyway. */
	cf->write<Misc::UInt32>(Misc::UInt32(colorSize[0]));
	cf->write<Misc::UInt32>(Misc::UInt32(colorSize[1]));
	cf->write<Misc::UInt32>(0);
	IP::writeLensDistortion(ips.depthLensDistortion,*df);
	Misc::Marshaller<PTransform>::write(ips.depthProjection,*df);
	FrameSource::ExtrinsicParameters extrinsics; // identity
	Misc::Marshaller<FrameSource::ExtrinsicParameters>::write(extrinsics,*df);

	/* Depth frame writer (writes its own sub-header). Color is raw (handled above). */
	DepthFrameWriter depthWriter(*df,depthSize);

	/* Precompute the scene's base raw-depth per pixel (t=0 state): */
	std::vector<int> baseRaw(size_t(W)*H);
	for(int y=0;y<H;++y)
		for(int x=0;x<W;++x)
			{
			if(!insideSyntheticBox(x,y))
				baseRaw[size_t(y)*W+x]=INVALID_RAW_DEPTH;
			else
				{
				double e=islandMorphScene?islandMorphElevation(x,y,0.0)
				        :islandsScene?islandsElevation(x,y)
				        :abyssScene?abyssElevation(x,y,0.0)
				        :volcanoScene?volcanoElevation(x,y)
				        :craterScene?craterElevation(x,y)
				        :twinPeaksScene?twinPeaksElevation(x,y)
				        :flatScene?flatElevation(x,y)
				        :deepPitScene?deepPitElevation(x,y)
				        :naturalScene?naturalElevation(x,y):hillElevation(x,y);
				baseRaw[size_t(y)*W+x]=int((CAM_H-e)*10.0+0.5);
				}
			}

	/* Emit the frames. */
	unsigned int seed=2463534242u;
	for(int f=0;f<nframes;++f)
		{
		double ts=double(f)/double(fps);

		/* Abyss scene: the ridge channel digs itself open between DIG_START
		   and DIG_END — refresh just the channel band while it changes: */
		if(abyssScene&&ts>=DIG_START&&ts<=DIG_END+0.5)
			{
			int y0=int(CY)-CHANNEL_HALF,y1=int(CY)+CHANNEL_HALF;
			for(int y=y0;y<=y1;++y)
				for(int x=RIDGE_X0;x<RIDGE_X1;++x)
					if(insideSyntheticBox(x,y))
						baseRaw[size_t(y)*W+x]=int((CAM_H-abyssElevation(x,y,ts))*10.0+0.5);
			}

		/* Island-morph scene: the whole terrain slowly morphs 3 -> 2 islands
		   across the entire stream. Recompute the full frame every few frames
		   (smoothstep-eased progress p = 0..1 over the stream duration): */
		if(islandMorphScene&&(f%ISLMORPH_REFRESH==0))
			{
			double praw=ts/double(seconds); if(praw>1.0) praw=1.0;
			double p=praw*praw*(3.0-2.0*praw); // smoothstep easing
			for(int y=0;y<H;++y)
				for(int x=0;x<W;++x)
					baseRaw[size_t(y)*W+x]=insideSyntheticBox(x,y)
						?int((CAM_H-islandMorphElevation(x,y,p))*10.0+0.5)
						:INVALID_RAW_DEPTH;
			}

		/* Depth frame: hill + small per-pixel sensor noise (~+-2mm). */
		FrameBuffer depth(depthSize,size_t(W)*H*sizeof(FrameSource::DepthPixel));
		depth.timeStamp=ts;
		FrameSource::DepthPixel* dp=depth.getData<FrameSource::DepthPixel>();
		for(size_t i=0;i<size_t(W)*H;++i)
			{
			int rv=baseRaw[i];
			if(rv>=INVALID_RAW_DEPTH)
				{
				dp[i]=FrameSource::DepthPixel(INVALID_RAW_DEPTH);
				continue;
				}
			/* Sparse spot noise (~1.5% of pixels flicker) emulates a live sensor
			   while keeping frames compressible: */
			seed^=seed<<13; seed^=seed>>17; seed^=seed<<5; // xorshift32
			if((seed&0x3Fu)==0u)
				{
				seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
				rv+=int(seed%9)-4; // +-4 tenths-of-mm
				}
			if(rv<1) rv=1;
			if(rv>2046) rv=2046; // stay below invalidDepth (0x7ff==2047)
			dp[i]=FrameSource::DepthPixel(rv);
			}
		depthWriter.writeFrame(depth);

		/* Color frame: raw stream = just the timestamp; the reader synthesizes gray. */
		cf->write<Misc::Float64>(ts);
		}

	df->flush();
	cf->flush();

	/* Emit the matching BoxLayout (base plane + 4 corners at elevation 0, z=-CAM_H). */
	{
	std::string boxName=std::string(prefix)+"-boxlayout.txt";
	FILE* bl=fopen(boxName.c_str(),"w");
	if(bl!=0)
		{
		/* Fake layout for the synthetic stream: derive the corners from the
		   same depth-sample centers that SARndbox renders. The centered
		   512x384 active crop is the real 40x30 inch / 4:3 sandbox footprint;
		   unused Kinect rows outside the crop are invalid depth. */
		double xL=depthPixelXToCm(0), xR=depthPixelXToCm(W-1);
		double yLo=depthPixelYToCm(ACTIVE_Y0), yHi=depthPixelYToCm(ACTIVE_Y0+ACTIVE_H-1);
		double z=-CAM_H;
		fprintf(bl,"(0.0, 0.0, 1.0), %.4f\n",-CAM_H); // base plane: z = -CAM_H
		fprintf(bl,"(%.4f, %.4f, %.4f)\n",xL,yLo,z);   // lower-left
		fprintf(bl,"(%.4f, %.4f, %.4f)\n",xR,yLo,z);   // lower-right
		fprintf(bl,"(%.4f, %.4f, %.4f)\n",xL,yHi,z);   // upper-left
		fprintf(bl,"(%.4f, %.4f, %.4f)\n",xR,yHi,z);   // upper-right
		fclose(bl);
		}
	}

	printf("Wrote %d frames (%ds @ %dfps) to %s.color/.depth and %s-boxlayout.txt\n",
	       nframes,seconds,fps,prefix,prefix);
	return 0;
	}
