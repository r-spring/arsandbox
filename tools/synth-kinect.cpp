/***********************************************************************
synth-kinect - Generates a fully SYNTHETIC Kinect 3D-video stream (a
<prefix>.color + <prefix>.depth file pair, in the exact format written by
Kinect::FrameSaver) so SARndbox can be run WITHOUT a physical Kinect and
WITHOUT calibration, via:  SARndbox -f <prefix>

The synthetic scene is a straight-down depth camera looking at a sandbox:
a single central hill that declines smoothly to 0 elevation at the box
edges. It is a real multi-frame stream at 30 fps (with realistic per-pixel
sensor noise), NOT a static frame, so the water sim / frame averaging run
as with a live sensor. Also emits a matching BoxLayout so the geometry is
self-consistent.

Usage: synth-kinect [seconds=60] [prefix=tools/synth]
Copyright (c) 2026. GNU GPL v2 or later.
***********************************************************************/

#include <cmath>
#include <cstdlib>
#include <cstdio>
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
static const double PEAK=27.0;   // hill peak (cm): a small amount above the +25 colormap top (white), so only a small central cap exceeds it
static const double EDGE=-6.0;   // frame-edge elevation (cm): a thin blue rim below sea level, so the whole colormap range shows as a shallow grade
static const double RMAX=double(H)/2.0; // hill reaches EDGE elevation at this radius (px)
static const double PI=3.14159265358979323846;
/* Depth encoding: rawDepth (tenths of a mm) = (CAM_H - elevation)*10.
   depthProjection maps (px,py,rawDepth) -> camera (x,y,z) cm with z = -rawDepth/10.
   Flat sand (elev 0) -> rawDepth 1000 -> z=-100; a +25cm hill -> rawDepth 750 -> z=-75. */

static double hillElevation(int x,int y)
	{
	double dx=double(x)-CX;
	double dy=double(y)-CY;
	double r=std::sqrt(dx*dx+dy*dy);
	double t=r/RMAX;
	if(t>=1.0)
		return EDGE;
	/* Raised-cosine dome: PEAK at center, EDGE at r==RMAX — gives a shallow
	   full-range grade so all colormap bands show, with only a small central
	   cap above the +25 cm white line. */
	return EDGE+(PEAK-EDGE)*0.5*(1.0+std::cos(PI*t));
	}

int main(int argc,char** argv)
	{
	int seconds=argc>=2?atoi(argv[1]):60;
	const char* prefix=argc>=3?argv[2]:"tools/synth";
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

	/* Precompute the static hill's base raw-depth per pixel. */
	std::vector<int> baseRaw(size_t(W)*H);
	for(int y=0;y<H;++y)
		for(int x=0;x<W;++x)
			baseRaw[size_t(y)*W+x]=int((CAM_H-hillElevation(x,y))*10.0+0.5);

	/* Emit the frames. */
	unsigned int seed=2463534242u;
	for(int f=0;f<nframes;++f)
		{
		double ts=double(f)/double(fps);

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
		double xL=(inset-CX)*SX, xR=(double(W)-1.0-inset-CX)*SX;
		double yLo=(inset-CY)*SY, yHi=(double(H)-1.0-inset-CY)*SY;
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
