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

/* ---- "maui" scene (the default; "natural" is an alias): one island modelled on Maui ----
   West Maui's old, deeply cut volcano is joined by a low isthmus (Kahului Bay to
   the north, Maalaea Bay to the south) to Haleakala, the big shield whose summit
   crater opens north (Koolau Gap) and south (Kaupo Gap). Gulches cut its wet
   north-east side; its dry south-west side stays smooth. Molokini sits offshore.
   North is +y. The sea is shallow to the west and south-west (the old Maui Nui
   shelf) and deep to the north and east. Dry sand stands at about 30-35 degrees
   (angle of repose, typically ~34), so the finished terrain is held to
   SAND_MAX_SLOPE_DEG everywhere; the perimeter wall stands for the box's wooden
   wall and is exempt. Deterministic: the same stream every run. */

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

static const double SAND_MAX_SLOPE_DEG=30.0;           // steepest slope dry sand holds, with margin
static const double MAUI_LON0=-156.335,MAUI_LAT0=20.80; // center of the island's bounding box
static const double MAUI_SCALE=1.05;                    // sandbox cm per km

struct MauiPt
	{
	double x,y; // cm, x east, y north
	};

static MauiPt mauiCm(double lon,double lat)
	{
	MauiPt p={(lon-MAUI_LON0)*104.1*MAUI_SCALE,(lat-MAUI_LAT0)*110.7*MAUI_SCALE};
	return p;
	}

/* Coastline (lon, lat), clockwise from Nakalele Point; rounded by Chaikin subdivision at first use. */
static const double MAUI_COAST[][2]=
	{
	{-156.590,21.030},{-156.560,21.015},{-156.545,21.005},{-156.520,20.975},{-156.500,20.945}, // West Maui north coast
	{-156.488,20.915},{-156.478,20.898},{-156.465,20.893},{-156.440,20.903},{-156.410,20.910}, // Kahului Bay
	{-156.380,20.915},{-156.355,20.935},{-156.330,20.938},{-156.290,20.932},{-156.230,20.912}, // Paia to Huelo
	{-156.185,20.885},{-156.150,20.868},{-156.100,20.835},{-156.050,20.805},{-156.020,20.790}, // Keanae to Waianapanapa
	{-155.985,20.760},{-155.983,20.720},{-156.020,20.690},{-156.070,20.660},{-156.130,20.635}, // Hana to Kaupo
	{-156.180,20.620},{-156.230,20.600},{-156.300,20.585},{-156.370,20.583},{-156.415,20.583}, // south coast
	{-156.425,20.598},{-156.445,20.628},{-156.447,20.665},{-156.445,20.700},{-156.452,20.740}, // Makena to Kihei
	{-156.460,20.770},{-156.480,20.790},{-156.510,20.792},{-156.528,20.778},{-156.550,20.785}, // Maalaea Bay
	{-156.590,20.795},{-156.625,20.810},{-156.660,20.840},{-156.680,20.872},{-156.690,20.910}, // Olowalu to Lahaina
	{-156.695,20.930},{-156.685,20.965},{-156.670,20.995},{-156.640,21.015},                   // Kaanapali to Honolua
	};

static double segmentDistance(double x,double y,MauiPt a,MauiPt b,double* along=0)
	{
	double ex=b.x-a.x,ey=b.y-a.y;
	double t=std::max(0.0,std::min(1.0,((x-a.x)*ex+(y-a.y)*ey)/(ex*ex+ey*ey)));
	if(along!=0)
		*along=t;
	return std::hypot(x-a.x-t*ex,y-a.y-t*ey);
	}

static double mauiCoastDistance(double x,double y) // cm to the shore, positive on land
	{
	static std::vector<MauiPt> poly;
	if(poly.empty())
		{
		for(const auto& c:MAUI_COAST)
			poly.push_back(mauiCm(c[0],c[1]));
		for(int pass=0;pass<3;++pass) // Chaikin: cut every corner, three times
			{
			std::vector<MauiPt> next;
			for(size_t i=0;i<poly.size();++i)
				{
				const MauiPt &a=poly[i],&b=poly[(i+1)%poly.size()];
				next.push_back({0.75*a.x+0.25*b.x,0.75*a.y+0.25*b.y});
				next.push_back({0.25*a.x+0.75*b.x,0.25*a.y+0.75*b.y});
				}
			poly.swap(next);
			}
		}
	double best=1e9;
	bool inside=false;
	for(size_t i=0,j=poly.size()-1;i<poly.size();j=i++)
		{
		const MauiPt &a=poly[j],&b=poly[i];
		if((a.y>y)!=(b.y>y)&&x<a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y))
			inside=!inside;
		best=std::min(best,segmentDistance(x,y,a,b));
		}
	return inside?best:-best;
	}

/* 1 along a valley floor, 0 beyond halfWidth; fades out toward the segment's far end. */
static double mauiTrench(double x,double y,MauiPt a,MauiPt b,double halfWidth)
	{
	double along;
	double d=segmentDistance(x,y,a,b,&along);
	return (1.0-smootherStep(d/halfWidth))*(1.0-smootherStep((along-0.6)/0.4));
	}

/* Radial gulches around a summit: 1 in a gulch, 0 between them. */
static double mauiGulch(double x,double y,MauiPt s,int seed)
	{
	double a=std::atan2(y-s.y,x-s.x),r=std::hypot(x-s.x,y-s.y);
	double n=natFbm(std::cos(a)*3.5,std::sin(a)*3.5+r/16.0,seed);
	return 1.0-smootherStep(std::fabs(n)/0.22); // rounded valley floors, no sharp creases
	}

/* Distance that grows only by lambda per cm along a rift zone, so the volcano's
   height reaches out along it as a ridge. */
static double mauiRift(double x,double y,MauiPt a,MauiPt b,double lambda)
	{
	double along;
	double d=segmentDistance(x,y,a,b,&along);
	return d+lambda*along*std::hypot(b.x-a.x,b.y-a.y);
	}

static double mauiRaw(double x,double y)
	{
	/* A small smooth wobble keeps the shore from tracing the outline exactly: */
	double d=mauiCoastDistance(x+0.7*natFbm(x/6.0,y/6.0,61),y+0.7*natFbm(x/6.0+9.1,y/6.0+3.7,67));

	if(d<0.0)
		{
		double out=-d;
		double deep=smootherStep((0.6*x+0.8*y+18.0)/45.0); // 0 toward the south-west channels, 1 north-east
		double e=-(3.0+6.5*deep)*smootherStep(out/(8.0+10.0*deep));
		e+=0.3*smootherStep(out/5.0)*natFbm(x/14.0,y/14.0,71);
		/* Molokini: a drowned crater rim, a crescent open to the north-east. */
		MauiPt m=mauiCm(-156.496,20.633);
		double mr=std::hypot(x-m.x,y-m.y),ma=std::atan2(y-m.y,x-m.x);
		double open=smootherStep((std::cos(ma-0.8)-0.35)/0.4); // 1 inside the gap
		double rim=1.0-smootherStep(std::fabs(mr-1.6)/1.0);
		return std::max(e,e+(0.9-e)*rim*(1.0-open));
		}

	/* Each volcano tops out along a crest, not at a point: Haleakala's runs round the
	   crater from Puu Ulaula, West Maui's north from Puu Kukui. Haleakala's rift
	   zones reach south-west toward La Perouse and east toward Hana as ridges. */
	MauiPt sh=mauiCm(-156.253,20.709),shEast=mauiCm(-156.135,20.714);
	MauiPt sw=mauiCm(-156.592,20.872),swNorth=mauiCm(-156.566,20.945);
	double rh=std::min({segmentDistance(x,y,sh,shEast),
	                    mauiRift(x,y,sh,mauiCm(-156.420,20.612),0.55),
	                    mauiRift(x,y,shEast,mauiCm(-156.012,20.748),0.55)});
	double rw=segmentDistance(x,y,sw,swNorth);
	double th=d/(d+rh),tw=d/(d+rw); // 1 on the crest, 0 at the shore

	/* Haleakala: broad shield, gulches on the wet north-east side, summit crater and its two gaps. */
	double ah=std::atan2(y-sh.y,x-sh.x);
	double windward=smootherStep((0.45*std::cos(ah)+0.9*std::sin(ah)+0.2)/0.9);
	double eh=6.6*std::pow(th,1.2);
	eh*=1.0-(0.03+0.16*windward)*mauiGulch(x,y,sh,73)*4.0*th*(1.0-th);
	eh*=1.0-0.28*mauiTrench(x,y,mauiCm(-156.165,20.722),mauiCm(-156.150,20.862),4.0*MAUI_SCALE); // Koolau Gap to Keanae
	eh*=1.0-0.28*mauiTrench(x,y,mauiCm(-156.140,20.700),mauiCm(-156.128,20.642),3.5*MAUI_SCALE); // Kaupo Gap
	MauiPt c=mauiCm(-156.190,20.713);
	double q=std::hypot((x-c.x)/(5.5*MAUI_SCALE),(y-c.y)/(2.6*MAUI_SCALE));
	eh-=0.8*(1.0-smootherStep(q)); // the crater, a broad shallow bowl

	/* West Maui: older and lower, cut all round by deep valleys, Iao Valley the deepest. */
	double ew=4.0*std::pow(tw,1.15);
	ew*=1.0-0.25*mauiGulch(x,y,sw,79)*4.0*tw*(1.0-tw);
	ew*=1.0-0.35*mauiTrench(x,y,mauiCm(-156.568,20.886),mauiCm(-156.500,20.889),3.0*MAUI_SCALE);

	return std::max(eh,ew)+0.15*smootherStep(d/0.6); // max: the isthmus is the low saddle between them
	}

/* Lower v wherever it stands more than k*distance above another cell, measured along
   paths of 16 directions (knight moves included, so cut cones stay round), repeating
   the two raster passes until nothing changes. */
static void mauiCutToSlope(std::vector<double>& v,int w,int h,double k)
	{
	static const int off[8][2]={{-1,0},{-1,-1},{0,-1},{1,-1},{-1,-2},{1,-2},{-2,-1},{2,-1}}; // already visited in raster order
	double step[8];
	for(int j=0;j<8;++j)
		step[j]=k*std::hypot(off[j][0]*SX,off[j][1]*SY);
	for(bool changed=true;changed;)
		{
		changed=false;
		for(int dir=0;dir<2;++dir)
			for(int i=0;i<w*h;++i)
				{
				int idx=dir==0?i:w*h-1-i,x=idx%w,y=idx/w,s=dir==0?1:-1;
				double best=v[idx];
				for(int j=0;j<8;++j)
					{
					int nx=x+s*off[j][0],ny=y+s*off[j][1];
					if(nx>=0&&nx<w&&ny>=0&&ny<h)
						best=std::min(best,v[size_t(ny)*w+nx]+step[j]);
					}
				if(best<v[idx]-1e-9)
					{
					v[idx]=best;
					changed=true;
					}
				}
		}
	}

static std::vector<double> buildMaui()
	{
	const int w=W,h=ACTIVE_H;
	std::vector<double> land(size_t(w)*h),sea(size_t(w)*h);
	for(int y=0;y<h;++y)
		for(int x=0;x<w;++x)
			{
			double e=mauiRaw(depthPixelXToCm(x),depthPixelYToCm(y+ACTIVE_Y0));
			land[size_t(y)*w+x]=std::max(e,0.0);
			sea[size_t(y)*w+x]=-std::min(e,0.0); // as depth, so cutting it fills the sea floor
			}

	/* Dry sand slumps past its angle of repose: cut the land down and fill the sea floor
	   up, each measured from the shore, so no slope is steeper than the limit. Slopes
	   between the 16 path directions can run up to 2.75% steeper, hence the divisor. */
	double k=std::tan(SAND_MAX_SLOPE_DEG*M_PI/180.0)/1.0275;
	mauiCutToSlope(land,w,h,k);
	mauiCutToSlope(sea,w,h,k);

	/* Gaussian blur (sigma 3 px, about 0.6 cm) rounds cone tips and creases; an average of
	   slope-limited terrain stays within the same limit. */
	std::vector<double> e(size_t(w)*h),tmp(size_t(w)*h);
	for(size_t i=0;i<e.size();++i)
		e[i]=land[i]-sea[i];
	double kern[19],ksum=0.0;
	for(int i=-9;i<=9;++i)
		ksum+=kern[i+9]=std::exp(-i*i/18.0);
	for(int pass=0;pass<2;++pass)
		{
		for(int y=0;y<h;++y)
			for(int x=0;x<w;++x)
				{
				double s=0.0;
				for(int i=-9;i<=9;++i)
					{
					int xx=pass==0?std::max(0,std::min(w-1,x+i)):x,yy=pass==0?y:std::max(0,std::min(h-1,y+i));
					s+=kern[i+9]*e[size_t(yy)*w+xx];
					}
				tmp[size_t(y)*w+x]=s/ksum;
				}
		e.swap(tmp);
		}

	/* Self-check: steepest slope inside the perimeter wall. */
	double maxSlope=0.0,top=-1e9;
	for(int y=1;y<h-1;++y)
		for(int x=1;x<w-1;++x)
			{
			double xc=depthPixelXToCm(x),yc=depthPixelYToCm(y+ACTIVE_Y0);
			if(std::min(BOX_W/2.0-std::fabs(xc),BOX_D/2.0-std::fabs(yc))<ISL_WALL_CREST+ISL_WALL_RAMP)
				continue;
			size_t i=size_t(y)*w+x;
			double gx=(e[i+1]-e[i-1])/(2.0*SX),gy=(e[i+w]-e[i-w])/(2.0*SY);
			maxSlope=std::max(maxSlope,std::atan(std::hypot(gx,gy))*180.0/M_PI);
			top=std::max(top,e[i]);
			}
	fprintf(stderr,"maui: summit %.1f cm, steepest slope %.1f deg (dry sand limit %.0f)\n",top,maxSlope,SAND_MAX_SLOPE_DEG);
	if(maxSlope>SAND_MAX_SLOPE_DEG+0.05)
		{
		fprintf(stderr,"maui: terrain steeper than dry sand can hold; not writing it\n");
		exit(1);
		}
	return e;
	}

static double mauiElevation(int x,int y)
	{
	static std::vector<double> grid=buildMaui();
	return std::max(grid[size_t(y-ACTIVE_Y0)*W+x],perimeterWall(depthPixelXToCm(x),depthPixelYToCm(y),-10.0));
	}

/* ---- "maui2" scene: a looser, more dramatic take on Maui (1 cm per km, heights exaggerated) ----
   Built from coastlines and erosion, not domes: each volcano's coast is a
   radius-per-direction table around an off-centre summit, the flank profile
   is steep up top and flat at the coast, and carved valleys cut the flanks.
   West: old West Maui Mountains, deep radial valleys (Iao to the east).
   Middle: the low isthmus between Kahului Bay (north) and Maalaea Bay (south).
   East: Haleakala, a broad shield with long SW and E rift ridges, an
   elongated summit crater and the Keanae (north) and Kaupo (south-east)
   gaps draining it. Offshore: Kahoolawe to the SW and the Molokini crescent.
   Slopes are NOT held to the dry-sand limit (unlike "maui"): it is a look,
   not something you could shape in real sand. North is +y. Deterministic. */
static double maui2Smax(double a,double b,double k)
	{
	double h=std::max(k-std::fabs(a-b),0.0)/k;
	return std::max(a,b)+h*h*k*0.25;
	}

static double maui2Smin(double a,double b,double k)
	{
	return -maui2Smax(-a,-b,k);
	}

static double maui2SegDist(double px,double py,double ax,double ay,double bx,double by,double& t)
	{
	double dx=bx-ax,dy=by-ay;
	t=std::max(0.0,std::min(1.0,((px-ax)*dx+(py-ay)*dy)/(dx*dx+dy*dy)));
	double ex=px-(ax+t*dx),ey=py-(ay+t*dy);
	return std::sqrt(ex*ex+ey*ey);
	}

struct Maui2Volcano
	{
	double cx,cy;      // summit (cm)
	double peak;       // summit elevation above sea level (cm)
	double concave;    // >0: steeper summit, flatter coast
	double coast[24];  // summit-to-coast distance every 15 degrees, from east, counter-clockwise (cm)
	};

/* Land height above sea level: positive inland, negative offshore, smooth through the coast: */
static double maui2VolcanoHeight(double xc,double yc,const Maui2Volcano& v)
	{
	double dx=xc-v.cx,dy=yc-v.cy;
	double a=std::atan2(dy,dx)*12.0/M_PI; // 0..24 table steps
	if(a<0.0)
		a+=24.0;
	int i1=int(a)%24;
	double f=a-std::floor(a);
	double p0=v.coast[(i1+23)%24],p1=v.coast[i1],p2=v.coast[(i1+1)%24],p3=v.coast[(i1+2)%24];
	double R=p1+0.5*f*(p2-p0+f*(2.0*p0-5.0*p1+4.0*p2-p3+f*(3.0*(p1-p2)+p3-p0))); // Catmull-Rom
	double r=std::sqrt(dx*dx+dy*dy)/R;
	double c=v.concave;
	double g=r<=1.0?(1.0-r)*(1.0+c*(1.0-r))/(1.0+c):-(r-1.0)/(1.0+c)-4.0*(r-1.0)*(r-1.0);
	return v.peak*g;
	}

/* Valley from A (head) to B (mouth): floor falls from fa to fb, walls rise at wallSlope beyond the half width: */
static double maui2Carve(double h,double xc,double yc,double ax,double ay,double bx,double by,double fa,double fb,double halfWidth,double wallSlope)
	{
	double t;
	double d=maui2SegDist(xc,yc,ax,ay,bx,by,t);
	double floorE=fa+(fb-fa)*t;
	return maui2Smin(h,floorE+wallSlope*std::max(0.0,d-halfWidth),0.5);
	}

static double maui2Elevation(int x,int y)
	{
	double x0=depthPixelXToCm(x),y0=depthPixelYToCm(y);
	/* Bend everything a little so coasts and valleys are not ruler-straight: */
	double xc=x0+1.1*natFbm(x0/8.0,y0/8.0,71);
	double yc=y0+1.1*natFbm(x0/8.0+19.1,y0/8.0+7.7,71);
	
	static const Maui2Volcano haleakala={12.0,-4.0,11.0,0.25,
		{25.0,22.0,18.0,15.0,14.0,12.5,11.5,12.0,13.0,15.5,19.0,18.5,18.0,18.5,19.5,23.0,18.5,16.0,14.5,14.5,15.0,17.0,20.0,23.0}};
	static const Maui2Volcano westMaui={-26.5,7.0,7.0,0.35,
		{9.0,9.3,9.8,10.5,11.3,12.0,12.3,12.0,11.8,11.3,10.5,10.0,10.0,10.5,11.5,12.5,13.0,12.5,12.0,11.2,10.3,9.5,9.0,9.0}};
	double h=maui2VolcanoHeight(xc,yc,haleakala);
	h=maui2Smax(h,maui2VolcanoHeight(xc,yc,westMaui),1.5);
	
	/* Isthmus: a low plain between the two volcanoes, bitten by two bays: */
	double t;
	double di=maui2SegDist(xc,yc,-20.0,0.8,-5.0,-0.5,t);
	h=maui2Smax(h,1.3-0.9*std::max(0.0,di-4.3),1.0);
	double bk=std::sqrt((xc+12.0)*(xc+12.0)+(yc-8.8)*(yc-8.8)); // Kahului Bay
	h=maui2Smin(h,-1.0+0.7*std::max(0.0,bk-2.6),0.8);
	double bm=std::sqrt((xc+15.0)*(xc+15.0)+(yc+6.8)*(yc+6.8)); // Maalaea Bay
	h=maui2Smin(h,-1.0+0.7*std::max(0.0,bm-3.0),0.8);
	
	/* West Maui: deep radial valleys between knife ridges (head near the summit, mouth at the coast): */
	static const double wmValleys[][4]=
		{
		{-25.0, 6.5,-16.5, 5.5}, // Iao
		{-25.0, 9.0,-18.0,14.0}, // Waihee
		{-26.0,10.0,-24.0,18.5}, // Kahakuloa
		{-28.0, 9.5,-31.5,17.0}, // Honokohau
		{-29.0, 7.5,-37.5, 9.0}, // Honokowai
		{-29.0, 5.0,-36.5, 0.0}, // Launiupoko
		{-28.0, 3.5,-33.0,-4.5}, // Olowalu
		{-26.5, 3.0,-27.5,-5.5}, // Ukumehame
		{-25.0, 4.0,-19.5,-2.5}, // Waikapu
		};
	for(const double* v:wmValleys)
		h=maui2Carve(h,xc,yc,v[0],v[1],v[2],v[3],v==wmValleys[0]?2.2:3.2,-0.1,v==wmValleys[0]?0.9:0.5,1.3);
	
	/* Haleakala summit crater: an elongated basin east of the summit, flat floor at 6.5 cm: */
	double ex=(xc-15.0)/5.5,ey=(yc+4.3)/2.1;
	double er=std::sqrt(ex*ex+ey*ey);
	h=maui2Smin(h,6.5+3.5*std::max(0.0,er-1.0),0.6);
	/* ... drained by the Keanae gap (north) and the Kaupo gap (south-east): */
	h=maui2Carve(h,xc,yc,15.5,-2.5,18.5,8.0,6.5,-0.4,1.3,0.9);
	h=maui2Carve(h,xc,yc,17.5,-6.0,21.5,-17.5,6.5,-0.4,1.2,0.9);
	/* Windward gulches on the north and east flanks: */
	for(int g=0;g<7;++g)
		{
		double ang=(-10.0+g*16.0)*M_PI/180.0;
		double r0=6.0,r1=haleakala.coast[int(std::floor((ang<0?ang+2*M_PI:ang)*12.0/M_PI))%24]+0.5;
		double ax=12.0+r0*std::cos(ang),ay=-4.0+r0*std::sin(ang);
		double bx=12.0+r1*std::cos(ang),by=-4.0+r1*std::sin(ang);
		double hA=maui2VolcanoHeight(ax,ay,haleakala);
		h=maui2Carve(h,xc,yc,ax,ay,bx,by,hA-0.8,-0.3,0.25,1.0);
		}
	/* Cinder cones strung along the south-west rift: */
	for(int c=0;c<4;++c)
		{
		double s=0.25+0.17*c;
		double cxc=12.0+s*(-16.5),cyc=-4.0+s*(-16.5);
		double d=std::sqrt((xc-cxc)*(xc-cxc)+(yc-cyc)*(yc-cyc));
		h+=0.7*std::max(0.0,1.0-d/1.3);
		}
	
	/* Kahoolawe: low, dry, longer east-west than north-south: */
	{
	double kx=xc+19.0,ky=yc+27.5;
	double ca=std::cos(0.35),sa=std::sin(0.35);
	double u=(kx*ca+ky*sa)/8.5,v=(-kx*sa+ky*ca)/4.2;
	double r=std::sqrt(u*u+v*v);
	double kh=r<=1.0?2.4*(1.0-r)*(1.0+0.6*(1.0-r))/1.6:-2.4*((r-1.0)/1.6+4.0*(r-1.0)*(r-1.0));
	h=maui2Smax(h,kh,1.0);
	}
	
	/* Molokini: a drowned crater rim, a crescent open to the south: */
	{
	double mx=x0+8.5,my=y0+21.5; // unwarped, so the crescent stays crisp
	double d=std::fabs(std::sqrt(mx*mx+my*my)-1.1);
	double open=std::max(0.0,std::sin(std::atan2(my,mx)) * -1.0); // 1 at due south
	double rim=0.9-1.4*d-2.5*open*open;
	h=maui2Smax(h,rim,0.3);
	}
	
	/* Sea floor, then rough slopes that grow with height: */
	double e=maui2Smax(h,-10.0,2.0);
	e+=0.35*std::min(std::max(e,0.0)/8.0,1.0)*natFbm(x0/3.5,y0/3.5,97); // land only: the sea floor stays smooth
	
	return std::max(e,perimeterWall(x0,y0,-10.0));
	}

int main(int argc,char** argv)
	{
	int seconds=argc>=2?atoi(argv[1]):60;
	const char* prefix=argc>=3?argv[2]:"tools/synth";
	const char* scene=argc>=4?argv[3]:"ramp"; // "ramp" (static slope), "abyss" (timed dig), "islands" (walled basin + 3 islands), "islandmorph" (3 islands morph into 2 over the whole stream), "volcano" (huge central caldera mountain in a sea moat), "crater" (EGG-1 Volcano test), "twinpeaks" (EGG-2 test), "flat" (EGG-4 test), "deeppit" (EGG-5 test), "maui" (one island modelled on Maui; "natural" is an alias), or "maui2" (a looser Maui with Kahoolawe and Molokini, steeper than sand holds)
	bool abyssScene=strcmp(scene,"abyss")==0;
	bool islandsScene=strcmp(scene,"islands")==0;
	bool islandMorphScene=strcmp(scene,"islandmorph")==0;
	bool volcanoScene=strcmp(scene,"volcano")==0;
	bool craterScene=strcmp(scene,"crater")==0;
	bool twinPeaksScene=strcmp(scene,"twinpeaks")==0;
	bool flatScene=strcmp(scene,"flat")==0;
	bool deepPitScene=strcmp(scene,"deeppit")==0;
	bool mauiScene=strcmp(scene,"maui")==0||strcmp(scene,"natural")==0;
	bool maui2Scene=strcmp(scene,"maui2")==0;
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
				        :mauiScene?mauiElevation(x,y)
				        :maui2Scene?maui2Elevation(x,y):hillElevation(x,y);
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
