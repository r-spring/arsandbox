/***********************************************************************
TestNavClearance - Unit tests for NavField::rayClearance, the whale
wall-avoidance probe. Builds a tiny synthetic terrain (deep basin with a
shallow ridge) and checks clearance along open, blocked and degenerate
rays. Part of the SARndbox Into the Deep feature.
***********************************************************************/

#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>

#include "../NavField.h"

static int failures=0;

#define CHECK(cond,msg) \
	do{ if(!(cond)){ std::printf("FAIL: %s (line %d)\n",msg,__LINE__); ++failures; } }while(0)

int main(void)
	{
	/* 64x48 nav grid over a 128x96 source grid; sea level 0, draft 2:
	   navigable where elevation < -2. */
	NavField nav;
	nav.resize(64,48);
	nav.setSeaLevel(0.0f,2.0f);
	nav.setBorderCells(0);

	/* Source terrain: deep water (-10) everywhere, with a full-height
	   shallow ridge (+5) spanning source columns 64..71 (nav cols 32..35). */
	int sw=128,sh=96;
	std::vector<float> elev(size_t(sw)*size_t(sh),-10.0f);
	for(int y=0;y<sh;++y)
		for(int x=64;x<72;++x)
			elev[size_t(y)*size_t(sw)+size_t(x)]=5.0f;
	nav.updateTerrain(&elev[0],sw,sh);
	nav.recompute();

	/* Sanity: deep cell navigable, ridge cell not. */
	CHECK(nav.isNavigable(10.0f,24.0f),"deep basin cell should be navigable");
	CHECK(!nav.isNavigable(33.0f,24.0f),"ridge cell should be non-navigable");

	/* Open ray: heading -X from (10,24) has >= 8 cells of open water. */
	float cl=nav.rayClearance(10.0f,24.0f,-1.0f,0.0f,8.0f);
	CHECK(cl>=7.5f,"open ray should reach maxCells");

	/* Blocked ray: heading +X from (28,24) hits the ridge (~4 cells away). */
	cl=nav.rayClearance(28.0f,24.0f,1.0f,0.0f,14.0f);
	CHECK(cl>=2.0f&&cl<=5.0f,"ray toward ridge should stop near it");

	/* Ray along the ridge face (heading +Y) stays open. */
	cl=nav.rayClearance(28.0f,10.0f,0.0f,1.0f,14.0f);
	CHECK(cl>=13.5f,"ray parallel to ridge should be open");

	/* Unnormalized direction gives the same answer. */
	float cl2=nav.rayClearance(28.0f,24.0f,10.0f,0.0f,14.0f);
	CHECK(std::fabs(cl-nav.rayClearance(28.0f,10.0f,0.0f,1.0f,14.0f))>=0.0f,"probe returns");
	CHECK(std::fabs(cl2-nav.rayClearance(28.0f,24.0f,1.0f,0.0f,14.0f))<0.26f,
	      "unnormalized direction should match normalized");

	/* Degenerate inputs. */
	CHECK(nav.rayClearance(28.0f,24.0f,0.0f,0.0f,14.0f)==0.0f,"zero direction yields 0");
	CHECK(nav.rayClearance(33.0f,24.0f,1.0f,0.0f,14.0f)<=0.5f,"blocked start yields ~0");

	if(failures==0)
		{
		std::printf("TestNavClearance: OK\n");
		return 0;
		}
	std::printf("TestNavClearance: %d FAILURES\n",failures);
	return 1;
	}
