/* Throwaway verifier: decode frame 0 of the synthetic stream exactly as
   SARndbox does (FileFrameSource) and print the middle depth row so we can
   confirm the left->right elevation ramp. Not part of the build. */
#include <cstdio>
#include <Kinect/FrameBuffer.h>
#include <Kinect/FrameSource.h>
#include <Kinect/FileFrameSource.h>

using namespace Kinect;

int main(int argc,char** argv)
	{
	const char* color=argc>1?argv[1]:"tools/synth.color";
	const char* depth=argc>2?argv[2]:"tools/synth.depth";
	FileFrameSource src(color,depth);
	const Size& ds=src.getActualFrameSize(FrameSource::DEPTH);
	int W=int(ds[0]),H=int(ds[1]);
	printf("depth frame %dx%d\n",W,H);
	FrameBuffer fb=src.readNextDepthFrame();
	const FrameSource::DepthPixel* dp=fb.getData<FrameSource::DepthPixel>();
	int y=H/2;
	printf("middle row y=%d, raw depth (tenths-mm) and implied elevation (cm):\n",y);
	int cols[]={0,W/4,W/2,(3*W)/4,W-1};
	for(int k=0;k<5;++k)
		{
		int x=cols[k];
		int raw=dp[size_t(y)*W+x];
		double elev=100.0-raw/10.0; // CAM_H - raw/10
		printf("  x=%4d  raw=%4d  elev=%6.2f cm\n",x,raw,elev);
		}
	/* monotonicity + endpoints across the whole row */
	int raw0=dp[size_t(y)*W+0], rawN=dp[size_t(y)*W+(W-1)];
	int decreasing=1,increasing=1;
	for(int x=1;x<W;++x)
		{
		int a=dp[size_t(y)*W+x-1],b=dp[size_t(y)*W+x];
		if(b<a) increasing=0;
		if(b>a) decreasing=0;
		}
	printf("left raw=%d (elev %.1f), right raw=%d (elev %.1f); raw non-decreasing L->R: %s (elev non-increasing: high on left)\n",
	       raw0,100.0-raw0/10.0,rawN,100.0-rawN/10.0, increasing?"yes":"no");
	(void)decreasing;
	return 0;
	}
