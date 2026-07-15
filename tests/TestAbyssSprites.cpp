/* Unit tests for AbyssSpriteAtlas animation helpers. Pure logic, no Vrui/GL. */
#include <cstdio>
#include <cmath>

#include "AbyssSpriteAtlas.h"

static int g_failures=0;
#define CHECK(cond) do{ if(!(cond)){ std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#cond); ++g_failures; } }while(0)
#define CHECK_NEAR(a,b,tol) do{ double _a=(a),_b=(b); if(std::fabs(_a-_b)>(tol)){ std::printf("FAIL %s:%d: %s ~= %s (%.6f vs %.6f)\n",__FILE__,__LINE__,#a,#b,_a,_b); ++g_failures; } }while(0)

static void checkFrame(const AbyssSprites::Frame& got,const AbyssSprites::Frame& want)
	{
	CHECK_NEAR(got.u0,want.u0,1e-4);
	CHECK_NEAR(got.v0,want.v0,1e-4);
	CHECK_NEAR(got.u1,want.u1,1e-4);
	CHECK_NEAR(got.v1,want.v1,1e-4);
	}

static void testClipForState(void)
	{
	for(int state=0;state<=2;++state)
		CHECK(AbyssSpriteAtlas::clipForState(state)==AbyssSprites::WHALE_SWIM);
	CHECK(AbyssSpriteAtlas::clipForState(3)==AbyssSprites::WHALE_ATTACK);
	CHECK(AbyssSpriteAtlas::clipForState(4)==AbyssSprites::WHALE_ATTACK);
	CHECK(AbyssSpriteAtlas::clipForState(5)==AbyssSprites::WHALE_SWIM);
	CHECK(AbyssSpriteAtlas::clipForState(10)==AbyssSprites::KRAKEN_IDLE);
	CHECK(AbyssSpriteAtlas::clipForState(11)==AbyssSprites::KRAKEN_IDLE);
	CHECK(AbyssSpriteAtlas::clipForState(12)==AbyssSprites::KRAKEN_ATTACK);
	CHECK(AbyssSpriteAtlas::clipForState(13)==AbyssSprites::KRAKEN_DEATH);
	CHECK(AbyssSpriteAtlas::clipForState(99)==AbyssSprites::WHALE_SWIM);
	CHECK(AbyssSpriteAtlas::clipForState(-1)==AbyssSprites::WHALE_SWIM);
	}

static void testFrameRectsWrap(void)
	{
	AbyssSprites::Frame a,b;
	float blend=0.0f;
	AbyssSpriteAtlas::frameRects(AbyssSprites::WHALE_SWIM,0.0f,a,b,blend);
	checkFrame(a,AbyssSprites::frames[0]);
	checkFrame(b,AbyssSprites::frames[1]);
	CHECK_NEAR(blend,0.0,1e-4);

	AbyssSpriteAtlas::frameRects(AbyssSprites::WHALE_SWIM,3.25f,a,b,blend);
	checkFrame(a,AbyssSprites::frames[3]);
	checkFrame(b,AbyssSprites::frames[0]);
	CHECK_NEAR(blend,0.25,1e-4);

	AbyssSpriteAtlas::frameRects(AbyssSprites::WHALE_SWIM,4.0f,a,b,blend);
	checkFrame(a,AbyssSprites::frames[0]);
	checkFrame(b,AbyssSprites::frames[1]);
	CHECK_NEAR(blend,0.0,1e-4);

	AbyssSpriteAtlas::frameRects(AbyssSprites::WHALE_SWIM,-1.5f,a,b,blend);
	checkFrame(a,AbyssSprites::frames[2]);
	checkFrame(b,AbyssSprites::frames[3]);
	CHECK(blend>=0.0f&&blend<1.0f);
	}

static void testAdvancePhase(void)
	{
	float phase=AbyssSpriteAtlas::advancePhase(0.0f,AbyssSprites::WHALE_SWIM,0.5f);
	CHECK_NEAR(phase,4.0,1e-4);
	phase=AbyssSpriteAtlas::advancePhase(phase,AbyssSprites::WHALE_SWIM,0.25f);
	CHECK_NEAR(phase,6.0,1e-4);
	}

static void testBlendContinuity(void)
	{
	AbyssSprites::Frame beforeA,beforeB,afterA,afterB;
	float beforeBlend=0.0f,afterBlend=0.0f;
	AbyssSpriteAtlas::frameRects(AbyssSprites::WHALE_SWIM,0.9999f,beforeA,beforeB,beforeBlend);
	AbyssSpriteAtlas::frameRects(AbyssSprites::WHALE_SWIM,1.0001f,afterA,afterB,afterBlend);
	checkFrame(beforeA,AbyssSprites::frames[0]);
	checkFrame(beforeB,AbyssSprites::frames[1]);
	checkFrame(afterA,AbyssSprites::frames[1]);
	checkFrame(afterB,AbyssSprites::frames[2]);
	CHECK_NEAR(beforeBlend,0.9999,1e-4);
	CHECK_NEAR(afterBlend,0.0001,1e-4);
	}

int main(void)
	{
	testClipForState();
	testFrameRectsWrap();
	testAdvancePhase();
	testBlendContinuity();

	if(g_failures){ std::printf("TestAbyssSprites: %d FAILURE(S)\n",g_failures); return 1; }
	std::printf("TestAbyssSprites: OK\n");
	return 0;
	}
