#!/bin/sh -e
# SPDX-License-Identifier: GPL-2.0-or-later
# Start the desktop calculator from the tree `make` built.
# Called as make_run.sh, extra arguments go to the program. Called under a
# model name, that calculator opens, as with the per-model wrappers. An
# explicit leading model argument wins over the symlink name, so a caller
# can pin the model no matter which name points here.
#
#   tools/make_run.sh
#   tools/make_run.sh 15c
#   ln -sf `pwd`/tools/make_run.sh ~/.local/bin/15c ; 15c
name=$(basename "$0")
# An explicit leading model argument wins over the symlink name, so a
# caller can pin the model no matter which name points here (np-run
# always names 41cx).
if [ $# -gt 0 ] && [ "${1#-}" = "$1" ]; then
  name=$1
  shift
fi
script=$0
case $script in
  /*) ;;
  */*) script=$PWD/$script ;;
  *)
    found=$(command -v -- "$script") || found=$script
    case $found in
      /*) script=$found ;;
      *)  script=$PWD/$found ;;
    esac
    ;;
esac
while [ -L "$script" ]; do
  link=$(readlink "$script")
  case $link in
    /*) script=$link ;;
    *)  script=$(dirname "$script")/$link ;;
  esac
done
cd "$(dirname "$script")/.."
faces=$PWD/build/all-calculators
os=$(uname -s)

launch() {
  exe=$1
  shift
  if [ ! -x "$exe" ]; then
    echo "make run: $exe is not built; run make" >&2
    exit 1
  fi
  case $name in
    make_run.sh|make_run) exec "$exe" "$@" ;;
    *)                    exec "$exe" "$name" "$@" ;;
  esac
}

case $os in
  Darwin)
    launch build/qt-macos/native/qt/nonpareil-plus --faceplates "$faces" "$@"
    ;;
  Linux)
    for exe in \
      build/linux/native/qt/nonpareil-plus \
      build/native-small/native/qt/nonpareil-plus \
      build/*/native/qt/nonpareil-plus
    do
      [ -x "$exe" ] && launch "$exe" --faceplates "$faces" "$@"
    done
    echo "make run: no Qt nonpareil-plus in build/; configure with -DNP_QT=ON and make" >&2
    exit 1
    ;;
  MINGW*|MSYS*|CYGWIN*|Windows_NT)
    if [ -x build/native-small/nonpareil.exe ]; then
      launch build/native-small/nonpareil.exe "$@"
    fi
    launch build/native-small/nonpareil "$@"
    ;;
  *)
    echo "make run: no desktop frontend for $os" >&2
    exit 1
    ;;
esac
