# SPDX-License-Identifier: GPL-2.0-or-later
# Convenience targets; the build itself is CMake (README.md, RELEASING.md).
.PHONY: all check check-full check-quick clean run

all:
	cmake -S . -B build/native-small -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DNP_SMALL_BUILD=ON
	cmake --build build/native-small -j $${NP_JOBS:-2}

check:
	tools/check.sh

check-full:
	tools/check.sh --full

check-quick:
	tools/check.sh --quick

clean:
	cmake --build build/native-small --target clean

run: all
	tools/make_run.sh $(ARGS)
