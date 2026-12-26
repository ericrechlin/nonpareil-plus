# SPDX-License-Identifier: GPL-2.0-or-later
# On Darwin, find the keg-only Homebrew tools the host and Qt builds use.
# Included from CMakeLists.txt before find_package(LibXml2), BISON and FLEX.

if(NOT APPLE)
  return()
endif()

find_program(NP_BREW brew HINTS /opt/homebrew/bin /usr/local/bin)
if(NOT NP_BREW)
  return()
endif()

execute_process(
  COMMAND "${NP_BREW}" --prefix
  OUTPUT_VARIABLE np_brew_prefix
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET
)
if(NOT np_brew_prefix)
  return()
endif()

function(np_brew_keg formula out_prefix)
  execute_process(
    COMMAND "${NP_BREW}" --prefix "${formula}"
    OUTPUT_VARIABLE prefix
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
    RESULT_VARIABLE status
  )
  if(status EQUAL 0 AND IS_DIRECTORY "${prefix}")
    set(${out_prefix} "${prefix}" PARENT_SCOPE)
  else()
    set(${out_prefix} "" PARENT_SCOPE)
  endif()
endfunction()

np_brew_keg(bison np_bison_prefix)
np_brew_keg(flex np_flex_prefix)
np_brew_keg(qtbase np_qtbase_prefix)
np_brew_keg(qtmultimedia np_qtmultimedia_prefix)

if(np_bison_prefix AND EXISTS "${np_bison_prefix}/bin/bison")
  set(BISON_EXECUTABLE "${np_bison_prefix}/bin/bison" CACHE FILEPATH "Bison from Homebrew" FORCE)
endif()
if(np_flex_prefix AND EXISTS "${np_flex_prefix}/bin/flex")
  set(FLEX_EXECUTABLE "${np_flex_prefix}/bin/flex" CACHE FILEPATH "Flex from Homebrew" FORCE)
endif()

# Homebrew libxml2 2.15 emptied SAX.h; this tree still includes that header.
# Darwin therefore uses the Command Line Tools SDK libxml2. Do not put the
# Homebrew prefix on CMAKE_PREFIX_PATH: that prefix also holds libxml2.
# NP_QT_ROOT, when set, is the Qt kit the configure must use (the universal
# package build points it at the official macOS kit). Otherwise use Homebrew Qt.
# Qt 6 finds add-on modules with NO_DEFAULT_PATH, so CMAKE_PREFIX_PATH alone
# does not reach Multimedia in the separate qtmultimedia keg.
if(NP_QT_ROOT)
  set(CMAKE_PREFIX_PATH "${NP_QT_ROOT}" CACHE STRING "CMake prefix path" FORCE)
  set(QT_ADDITIONAL_PACKAGES_PREFIX_PATH "" CACHE STRING "Additional Qt package prefixes" FORCE)
elseif(np_qtbase_prefix)
  set(CMAKE_PREFIX_PATH "${np_qtbase_prefix};${np_qtmultimedia_prefix}" CACHE STRING "CMake prefix path" FORCE)
  set(QT_ADDITIONAL_PACKAGES_PREFIX_PATH "${np_qtmultimedia_prefix}" CACHE STRING "Additional Qt package prefixes" FORCE)
endif()
execute_process(
  COMMAND xcrun --show-sdk-path
  OUTPUT_VARIABLE np_sdk
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET
)
if(np_sdk AND EXISTS "${np_sdk}/usr/include/libxml2/libxml/SAX.h")
  set(LIBXML2_INCLUDE_DIR "${np_sdk}/usr/include/libxml2" CACHE PATH "SDK libxml2 headers" FORCE)
  set(LIBXML2_LIBRARY "${np_sdk}/usr/lib/libxml2.tbd" CACHE FILEPATH "SDK libxml2" FORCE)
  if(EXISTS "${np_sdk}/usr/bin/xmllint")
    set(LIBXML2_XMLLINT_EXECUTABLE "${np_sdk}/usr/bin/xmllint" CACHE FILEPATH "SDK xmllint" FORCE)
  elseif(EXISTS "/usr/bin/xmllint")
    set(LIBXML2_XMLLINT_EXECUTABLE "/usr/bin/xmllint" CACHE FILEPATH "SDK xmllint" FORCE)
  endif()
endif()

set(np_pkg_paths "")
if(np_qtbase_prefix AND IS_DIRECTORY "${np_qtbase_prefix}/lib/pkgconfig")
  list(APPEND np_pkg_paths "${np_qtbase_prefix}/lib/pkgconfig")
endif()
if(np_pkg_paths)
  string(REPLACE ";" ":" np_pkg_joined "${np_pkg_paths}")
  if(DEFINED ENV{PKG_CONFIG_PATH} AND NOT "$ENV{PKG_CONFIG_PATH}" STREQUAL "")
    set(ENV{PKG_CONFIG_PATH} "${np_pkg_joined}:$ENV{PKG_CONFIG_PATH}")
  else()
    set(ENV{PKG_CONFIG_PATH} "${np_pkg_joined}")
  endif()
endif()

if(np_bison_prefix)
  message(STATUS "Homebrew bison: ${BISON_EXECUTABLE}")
endif()
if(np_flex_prefix)
  message(STATUS "Homebrew flex: ${FLEX_EXECUTABLE}")
endif()
if(np_qtbase_prefix)
  message(STATUS "Homebrew qtbase: ${np_qtbase_prefix}")
endif()
if(np_qtmultimedia_prefix)
  message(STATUS "Homebrew qtmultimedia: ${np_qtmultimedia_prefix}")
endif()
