#!/usr/bin/env bash
###############################################################################
# Builds and runs the pure-logic unit tests for the fistbump energy-wave
# feature. These have no Vrui/OpenGL dependency and run on a vanilla compiler.
#
# Usage: SARndbox-fork/tests/run_tests.sh
###############################################################################
set -euo pipefail

# Move to the SARndbox-fork directory (parent of this script).
cd "$(dirname "$0")/.."

CXX="${CXX:-g++}"
FLAGS="-std=c++17 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -I."

# All pure-logic translation units. None define main(); the *_test.cpp files do.
SRCS="HandTracker.cpp FistBumpDetector.cpp Shockwave.cpp PhysarumSim.cpp EggTriggers.cpp"

mkdir -p tests/build

# Each existing test links against all five components (cheap, avoids per-test wiring).
TESTS="HandTracker FistBumpDetector Shockwave PhysarumSim EggTriggers AbyssSprites NavClearance"

fail=0
for t in $TESTS; do
	echo "=== Building ${t}_test ==="
	if [ "$t" = "AbyssSprites" ]; then
		if ! $CXX $FLAGS -Itests -ffunction-sections -fdata-sections AbyssSpriteAtlas.cpp tests/TestSpriteDefs.cpp tests/TestAbyssSprites.cpp -Wl,--gc-sections -o tests/build/TestAbyssSprites; then
			echo "BUILD FAILED: TestAbyssSprites"
			fail=1
			continue
		fi
		echo "=== Running TestAbyssSprites ==="
		if ! ./tests/build/TestAbyssSprites; then
			echo "TEST FAILED: TestAbyssSprites"
			fail=1
		fi
		continue
	fi
	if [ "$t" = "NavClearance" ]; then
		if ! $CXX $FLAGS NavField.cpp tests/TestNavClearance.cpp -o tests/build/TestNavClearance; then
			echo "BUILD FAILED: TestNavClearance"
			fail=1
			continue
		fi
		echo "=== Running TestNavClearance ==="
		if ! ./tests/build/TestNavClearance; then
			echo "TEST FAILED: TestNavClearance"
			fail=1
		fi
		continue
	fi
	if ! $CXX $FLAGS $SRCS "tests/${t}_test.cpp" -o "tests/build/${t}_test"; then
		echo "BUILD FAILED: ${t}_test"
		fail=1
		continue
	fi
	echo "=== Running ${t}_test ==="
	if ! "./tests/build/${t}_test"; then
		echo "TEST FAILED: ${t}_test"
		fail=1
	fi
done

if [ "$fail" -ne 0 ]; then
	echo "SOME TESTS FAILED"
	exit 1
fi
echo "ALL TESTS PASSED"
