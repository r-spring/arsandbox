#pragma once

namespace AbyssSprites {
struct Frame { float u0, v0, u1, v1; };
struct Clip { int firstFrame, frameCount; float fps; };
enum ClipId { WHALE_SWIM=0, WHALE_ATTACK=1, KRAKEN_IDLE=2, KRAKEN_ATTACK=3, KRAKEN_DEATH=4, NUM_CLIPS=5 };
extern const Frame frames[];
extern const int numFrames;
extern const Clip clips[NUM_CLIPS];
}
