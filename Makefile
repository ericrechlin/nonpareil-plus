# SPDX-License-Identifier: GPL-2.0-or-later
# Convenience targets; the build itself is CMake (README.md, RELEASING.md).
.PHONY: all check check-full check-quick clean run dmg deploy
UNAME_S := $(shell uname -s)

all:
	cmake -S . -B build/native-small -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DNP_SMALL_BUILD=ON $(NP_FRONTEND)
	cmake --build build/native-small -j $${NP_JOBS:-2}
ifeq ($(UNAME_S),Darwin)
	grep -qs '^CMAKE_BUILD_TYPE:STRING=.' build/qt-macos/CMakeCache.txt || \
	  cmake -S . -B build/qt-macos -G Ninja -DNP_QT=ON -DCMAKE_BUILD_TYPE=Release
	cmake --build build/qt-macos -j $${NP_JOBS:-2}
endif

check:
	tools/check.sh

check-full:
	tools/check.sh --full

check-quick:
	tools/check.sh --quick

clean:
	cmake --build build/native-small --target clean
ifeq ($(UNAME_S),Darwin)
	test ! -f build/qt-macos/CMakeCache.txt || cmake --build build/qt-macos --target clean
endif

# On Linux the desktop program is the Qt one, which `make` alone leaves out.
# build/native-small remembers it: a later `make` builds the Qt program too.
ifeq ($(UNAME_S),Linux)
run: NP_FRONTEND = -DNP_QT=ON
endif
run: all
	tools/make_run.sh $(ARGS)

ifeq ($(UNAME_S),Darwin)
dmg:
	tools/macos_packages.sh

deploy:
	tools/macos_packages.sh --deploy
endif
