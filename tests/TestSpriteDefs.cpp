#include "AbyssSpriteDefs.h"

namespace AbyssSprites {
const Frame frames[] = {
	{0.00f,0.00f,0.05f,0.05f},
	{0.10f,0.00f,0.15f,0.05f},
	{0.20f,0.00f,0.25f,0.05f},
	{0.30f,0.00f,0.35f,0.05f},
	{0.00f,0.10f,0.05f,0.15f},
	{0.10f,0.10f,0.15f,0.15f},
	{0.20f,0.10f,0.25f,0.15f},
	{0.00f,0.20f,0.05f,0.25f},
	{0.10f,0.20f,0.15f,0.25f},
	{0.00f,0.30f,0.05f,0.35f}
};
const int numFrames = 10;
const Clip clips[NUM_CLIPS] = {
	{0,4,8.0f},
	{4,3,10.0f},
	{7,2,14.0f},
	{9,1,12.0f}
};
}
