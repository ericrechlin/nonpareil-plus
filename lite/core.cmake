# SPDX-License-Identifier: GPL-2.0-or-later
# nonpareil_lite_core, the core library of the Nonpareil-Lite pages: lite/targets.cmake builds the
# pages with it, and CMakeLists.txt links it on Linux (the test lite-core-link).
# Call it when nonpareil_core has all its sources.
function(np_add_lite_core)
  # Use the same sources as the full Web app, with only the stock adaptive
  # calculators supported by the offline packager.
  add_library(nonpareil_lite_core STATIC)
  foreach(prop SOURCES INCLUDE_DIRECTORIES INTERFACE_INCLUDE_DIRECTORIES
               LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
    get_target_property(value nonpareil_core "${prop}")
    if(prop STREQUAL "SOURCES")
      list(FILTER value EXCLUDE REGEX "(^|/)native/(keymap|hp41_wand)[.]c$")
    endif()
    if(value)
      set_property(TARGET nonpareil_lite_core PROPERTY "${prop}" "${value}")
    endif()
  endforeach()
  target_compile_definitions(nonpareil_lite_core PUBLIC NP_NATIVE NP_LITE_CORE)
  # lodepng.c is built with the core's own choices: without its CRC, which native/png_crc.c has.
  # The core's other definitions, such as the debugger, are not for these pages.
  get_target_property(lodepng_choices nonpareil_core COMPILE_DEFINITIONS)
  list(FILTER lodepng_choices INCLUDE REGEX "^LODEPNG_")
  target_compile_definitions(nonpareil_lite_core PRIVATE ${lodepng_choices})
endfunction()
