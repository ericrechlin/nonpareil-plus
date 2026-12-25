#!/bin/sh -e
# SPDX-License-Identifier: GPL-2.0-or-later
# Start the desktop calculator from the tree `make` built.
# Called as make_run.sh, extra arguments go to the program. Called under a
# model name, that calculator opens, as with the per-model wrappers. An
# explicit leading model argument wins over the symlink name, so a caller
# can pin the model no matter which name points here. A state or KML file may
# stand in its place; its path counts from the caller's folder.
#
#   tools/make_run.sh
#   tools/make_run.sh 15c
#   ln -sf `pwd`/tools/make_run.sh ~/.local/bin/15c ; 15c
name=$(basename "$0")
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
root=$(cd "$(dirname "$script")/.." && pwd)
faces=$root/build/all-calculators
os=$(uname -s)

launch() {
  exe=$1
  shift
  if [ ! -x "$exe" ]; then
    echo "make run: $exe is not built; run make" >&2
    exit 1
  fi
  # The Qt program is told that a bare name is a calculator's: in the caller's folder the symlink itself has that name.
  case $os:$name in
    *:make_run.sh|*:make_run)       exec "$exe" "$@" ;;
    Linux:*[./]*|Darwin:*[./]*)     exec "$exe" "$name" "$@" ;;
    Linux:*|Darwin:*)               exec "$exe" --model "$name" "$@" ;;
    *)                              exec "$exe" "$name" "$@" ;;
  esac
}

case $os in
  Darwin)
    launch "$root/build/qt-macos/native/qt/nonpareil-plus" --faceplates "$faces" "$@"
    ;;
  Linux)
    for exe in \
      "$root/build/native-small/native/qt/nonpareil-plus" \
      "$root/build/linux/native/qt/nonpareil-plus" \
      "$root"/build/*/native/qt/nonpareil-plus
    do
      [ -x "$exe" ] && launch "$exe" --faceplates "$faces" "$@"
    done
    echo "make run: no Qt nonpareil-plus in $root/build; \`make run\` builds it" >&2
    exit 1
    ;;
  MINGW*|MSYS*|CYGWIN*|Windows_NT)
    if [ -x "$root/build/native-small/nonpareil.exe" ]; then
      launch "$root/build/native-small/nonpareil.exe" "$@"
    fi
    launch "$root/build/native-small/nonpareil" "$@"
    ;;
  *)
    echo "make run: no desktop frontend for $os" >&2
    exit 1
    ;;
esac
