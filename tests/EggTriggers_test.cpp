/* tests/EggTriggers_test.cpp — pure logic, no Vrui/GL. */
#include <cstdio>
#include <cmath>
#include <vector>

#include "EggTriggers.h"

using namespace Eggs;

static int g_failures=0;
#define CHECK(cond) do{ if(!(cond)){ std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#cond); ++g_failures; } }while(0)
#define CHECK_NEAR(a,b,tol) do{ double _a=(a),_b=(b); if(std::fabs(_a-_b)>(tol)){ std::printf("FAIL %s:%d: %s ~= %s (%.6f vs %.6f)\n",__FILE__,__LINE__,#a,#b,_a,_b); ++g_failures; } }while(0)

/* Build a WxH grid filled with `base`. */
static std::vector<float> flat(int w,int h,float base)
	{
	return std::vector<float>(size_t(w)*size_t(h),base);
	}

static void testGridView(void)
	{
	std::vector<float> g=flat(8,6,1.0f);
	g[3*8+5]=7.5f; /* (x=5,y=3) */
	GridView v;
	v.width=8; v.height=6; v.data=g.data();
	CHECK(v.inBounds(0,0));
	CHECK(v.inBounds(7,5));
	CHECK(!v.inBounds(8,5));
	CHECK(!v.inBounds(7,6));
	CHECK(!v.inBounds(-1,0));
	CHECK_NEAR(v.at(5,3),7.5f,1e-6);
	CHECK_NEAR(v.at(0,0),1.0f,1e-6);
	}

int main(void)
	{
	testGridView();
	if(g_failures!=0)
		{
		std::printf("%d FAILURES\n",g_failures);
		return 1;
		}
	std::printf("OK\n");
	return 0;
	}
