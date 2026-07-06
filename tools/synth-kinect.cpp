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
static const double CAM_H=100.0; // camera height above the flat sandbox (cm)
static const double BOX_W=100.0; // sandbox width covered by the frame (cm)
static const double BOX_D=83.0;  // sandbox depth covered (cm), ~ 512:424 aspect
static const double SX=BOX_W/double(W); // cm per pixel, x
static const double SY=BOX_D/double(H); // cm per pixel, y
static const double CX=double(W)/2.0;   // frame center px
static const double CY=double(H)/2.0;   // frame center py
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

int main(int argc,char** argv)
	{
	int seconds=argc>=2?atoi(argv[1]):60;
	const char* prefix=argc>=3?argv[2]:"tools/synth";
	const char* scene=argc>=4?argv[3]:"ramp"; // "ramp" (static slope) or "abyss" (whale-vs-kraken test w/ timed channel dig)
	bool abyssScene=strcmp(scene,"abyss")==0;
	const int fps=30;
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
			double e=abyssScene?abyssElevation(x,y,0.0):hillElevation(x,y);
			baseRaw[size_t(y)*W+x]=int((CAM_H-e)*10.0+0.5);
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
					baseRaw[size_t(y)*W+x]=int((CAM_H-abyssElevation(x,y,ts))*10.0+0.5);
			}

		/* Depth frame: hill + small per-pixel sensor noise (~+-2mm). */
		FrameBuffer depth(depthSize,size_t(W)*H*sizeof(FrameSource::DepthPixel));
		depth.timeStamp=ts;
		FrameSource::DepthPixel* dp=depth.getData<FrameSource::DepthPixel>();
		for(size_t i=0;i<size_t(W)*H;++i)
			{
			int rv=baseRaw[i];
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
		double inset=8.0;
		/* VIEW_SCALE widens the emitted box corners around the center so
		   SARndbox's reset-navigation (which frames the box quadrilateral,
		   in a tilted perspective view) shows the WHOLE terrain: at 1.0 the
		   view over-zooms and crops the peaks and the deep end off-screen.
		   Tuned empirically on the 960x720 4:3 window (white peak and deep
		   navy both visible at 1.96). Synth-only: real hardware frames via
		   the calibrated BoxLayout + projector calibration. */
		const double VIEW_SCALE=1.96;
		double xL=(inset-CX)*SX*VIEW_SCALE, xR=(double(W)-1.0-inset-CX)*SX*VIEW_SCALE;
		double yLo=(inset-CY)*SY*VIEW_SCALE, yHi=(double(H)-1.0-inset-CY)*SY*VIEW_SCALE;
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
