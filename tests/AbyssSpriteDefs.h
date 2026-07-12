#pragma once

namespace AbyssSprites {
struct Frame { float u0, v0, u1, v1; };
struct Clip { int firstFrame, frameCount; float fps; };
enum ClipId { WHALE_SWIM=0, KRAKEN_IDLE=1, KRAKEN_ATTACK=2, KRAKEN_DEATH=3, NUM_CLIPS=4 };
extern const Frame frames[];
extern const int numFrames;
extern const Clip clips[NUM_CLIPS];
}
