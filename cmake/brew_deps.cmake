# SPDX-License-Identifier: GPL-2.0-or-later
# Install the Homebrew packages a macOS host build and the Qt front end need.
#   cmake -P cmake/brew_deps.cmake
#   cmake --build BUILD --target brew-deps
# pillow is for Homebrew's python: tools/macos_iconset.py draws the icon's sizes with it.
# brew install is idempotent: a formula that is already present stays installed.

set(np_brew_formulae cmake ninja bison flex libxml2 python pillow pkgconf qtbase qtmultimedia)

find_program(NP_BREW brew HINTS /opt/homebrew/bin /usr/local/bin)
if(NOT NP_BREW)
  message(FATAL_ERROR "Homebrew (brew) is not installed")
endif()

message(STATUS "brew install ${np_brew_formulae}")
execute_process(
  COMMAND "${NP_BREW}" install ${np_brew_formulae}
  RESULT_VARIABLE np_brew_status
)
if(NOT np_brew_status EQUAL 0)
  message(FATAL_ERROR "brew install failed (${np_brew_status})")
endif()
