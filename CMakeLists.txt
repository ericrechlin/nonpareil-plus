# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.20)
# The application version comes from ./VERSION (Android's
# build.gradle reads it too). Generates np_version.h, the Windows manifest and the page's version.js.
include(cmake/np_version.cmake)
project(NonpareilNative VERSION ${NP_VERSION_DOTTED} LANGUAGES C)
include_directories("${NP_VERSION_DIR}")
# Compiler cache: every checkout otherwise compiles the same sources from
# scratch. ccache is used when it is installed, unless a launcher is already
# chosen (-DCMAKE_C_COMPILER_LAUNCHER=... or the environment variable of that
# name) or -DNP_NO_CCACHE=ON. With ccache 4.8 or later base_dir is this source
# tree, so ccache hashes paths inside it relative to the build directory and
# checkouts with the same build layout share cache entries. Checked with the
# host, MinGW cross, Emscripten and Android NDK builds (identical outputs).
option(NP_NO_CCACHE "Do not use ccache even when it is installed" OFF)
if(NOT NP_NO_CCACHE AND NOT CMAKE_C_COMPILER_LAUNCHER AND "$ENV{CMAKE_C_COMPILER_LAUNCHER}" STREQUAL "")
  find_program(NP_CCACHE_PROGRAM ccache)
  if(NP_CCACHE_PROGRAM)
    # ccache 4.8 and later take settings before the compiler (ccache KEY=VALUE cc ...).
    execute_process(COMMAND "${NP_CCACHE_PROGRAM}" --version OUTPUT_VARIABLE np_ccache_version ERROR_QUIET)
    string(REGEX MATCH "version ([0-9]+\\.[0-9]+)" np_ccache_version "${np_ccache_version}")
    if(CMAKE_MATCH_1 VERSION_GREATER_EQUAL 4.8)
      # Android already maps its build and source directories below. Keep
      # absolute compiler arguments so cached and uncached debug builds see
      # the same __FILE__ strings and produce the same ELF build ID.
      if(ANDROID)
        set(CMAKE_C_COMPILER_LAUNCHER "${NP_CCACHE_PROGRAM};base_dir=")
      else()
        set(CMAKE_C_COMPILER_LAUNCHER "${NP_CCACHE_PROGRAM};base_dir=${CMAKE_SOURCE_DIR}")
      endif()
    else()
      set(CMAKE_C_COMPILER_LAUNCHER "${NP_CCACHE_PROGRAM}")
    endif()
    get_property(np_languages GLOBAL PROPERTY ENABLED_LANGUAGES)
    if("CXX" IN_LIST np_languages AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
      set(CMAKE_CXX_COMPILER_LAUNCHER "${CMAKE_C_COMPILER_LAUNCHER}")
    endif()
    message(STATUS "Compiler cache: ${CMAKE_C_COMPILER_LAUNCHER} (-DNP_NO_CCACHE=ON to turn off)")
  endif()
endif()
# mold links the host build's ~200 test and tool executables in a fraction of
# GNU ld's time: a one-file change relinks every one of them. Host builds only.
# The Linux package sets NP_FAST_LINKER=OFF so installing mold cannot change it.
option(NP_FAST_LINKER "Link host builds with mold when it is installed" ON)
if(NP_FAST_LINKER AND NOT CMAKE_CROSSCOMPILING AND NOT ANDROID AND NOT EMSCRIPTEN AND NOT WIN32)
  include(CheckLinkerFlag)
  check_linker_flag(C "-fuse-ld=mold" NP_HAVE_MOLD)
  if(NP_HAVE_MOLD)
    add_link_options(-fuse-ld=mold)
    message(STATUS "Linker: mold (-DNP_FAST_LINKER=OFF to turn off)")
  endif()
endif()
# Checks in headers such as stb_truetype.h retain __FILE__ even in releases.
# Map both trees in C and C++ without passing compiler flags to windres.
foreach(lang C CXX)
  add_compile_options(
    "$<$<COMPILE_LANG_AND_ID:${lang},GNU,Clang,AppleClang>:-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.>"
    "$<$<COMPILE_LANG_AND_ID:${lang},GNU,Clang,AppleClang>:-ffile-prefix-map=${CMAKE_BINARY_DIR}=./build>")
endforeach()
# Android's linker hashes debug data into the build ID before Gradle strips it.
if(ANDROID)
  add_compile_options(-fdebug-compilation-dir=.)
endif()
if(MINGW)
  add_link_options(-Wl,--no-insert-timestamp)
endif()
set(CMAKE_C_STANDARD 11)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
option(NP_WARNINGS "Enable compiler warnings for C sources" OFF)
option(NP_ADVISORY_WARNINGS "Also report format, shadow and conversion diagnostics" OFF)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  if(NP_WARNINGS OR NP_ADVISORY_WARNINGS)
    add_compile_options("$<$<COMPILE_LANGUAGE:C>:-Wall;-Wextra>")
  endif()
  if(NP_ADVISORY_WARNINGS)
    add_compile_options("$<$<COMPILE_LANGUAGE:C>:-Wformat=2;-Wshadow;-Wconversion>")
  endif()
endif()

option(NP_SANITIZE "Instrument host executables with ASan and UBSan" OFF)
if(NP_SANITIZE)
  add_compile_options("$<$<COMPILE_LANGUAGE:C>:-fsanitize=address,undefined;-fno-omit-frame-pointer>")
  add_link_options(-fsanitize=address,undefined)
endif()

option(NP_RAW_IMAGES "Use the legacy precomposited RGBA assets" OFF)
option(NP_SMALL_BUILD "Remove unused code and strip Windows release symbols" OFF)
if(NP_SMALL_BUILD)
  add_compile_options(-ffunction-sections -fdata-sections)
  if(APPLE)
    add_link_options(-Wl,-dead_strip)
  else()
    add_link_options(-Wl,--gc-sections)
  endif()
  if(WIN32)
    add_link_options(-s)
  endif()
endif()
if(EMSCRIPTEN AND NOT CMAKE_BUILD_TYPE)
 set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
# Darwin: Homebrew's bison and flex are keg-only, Qt 6 lives in qtbase, and libxml2 comes from the SDK.
include(cmake/np_homebrew.cmake)
if(APPLE)
  add_custom_target(brew-deps
    COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_SOURCE_DIR}/cmake/brew_deps.cmake"
    COMMENT "Installing Homebrew packages (already-present formulae stay installed)"
    VERBATIM)
endif()
option(NP_FETCH_XML "Build a pinned libxml2 for cross compilation" OFF)
if(NP_FETCH_XML)
  include(FetchContent)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  foreach(opt PROGRAMS TESTS PYTHON ICONV ICU LZMA ZLIB HTTP FTP TRIO)
    set(LIBXML2_WITH_${opt} OFF CACHE BOOL "" FORCE)
  endforeach()
  if(EMSCRIPTEN)
    # The browser has no system XML catalogs. The default path would name the build SDK.
    set(LIBXML2_WITH_CATALOG OFF CACHE BOOL "" FORCE)
  endif()
  if(NP_SMALL_BUILD)
    foreach(opt C14N CATALOG DEBUG HTML MODULES PATTERN READER REGEXPS SCHEMAS SCHEMATRON VALID XINCLUDE XPATH XPTR)
      set(LIBXML2_WITH_${opt} OFF CACHE BOOL "" FORCE)
    endforeach()
    # The full web app has read ISO-8859 state files since 1.0.
    # Keep the converters there, leaving the standalone Lite pages as small as before.
    if(EMSCRIPTEN AND NOT NP_LITE_BUILD)
      set(LIBXML2_WITH_ISO8859X ON CACHE BOOL "" FORCE)
    else()
      set(LIBXML2_WITH_ISO8859X OFF CACHE BOOL "" FORCE)
    endif()
  endif()
  set(np_xml_vendor "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libxml2")
  if(EXISTS "${np_xml_vendor}/CMakeLists.txt")
    add_subdirectory("${np_xml_vendor}" "${CMAKE_CURRENT_BINARY_DIR}/_deps/libxml2-build" EXCLUDE_FROM_ALL)
  else()
    set(np_xml_url https://download.gnome.org/sources/libxml2/2.12/libxml2-2.12.10.tar.xz)
    set(np_xml_hash SHA256=c3d8c0c34aa39098f66576fe51969db12a5100b956233dc56506f7a8679be995)
    # A download cache shared by build trees and checkouts (six trees per release
    # each downloaded the same tarball): NP_DOWNLOAD_CACHE, or the environment
    # variable HP_DOWNLOAD_CACHE. The hash is checked on every use either way.
    set(NP_DOWNLOAD_CACHE "$ENV{HP_DOWNLOAD_CACHE}" CACHE PATH "Directory of verified third-party downloads (empty: none)")
    if(NP_DOWNLOAD_CACHE)
      set(np_xml_cached "${NP_DOWNLOAD_CACHE}/libxml2-2.12.10.tar.xz")
      file(MAKE_DIRECTORY "${NP_DOWNLOAD_CACHE}")
      file(LOCK "${NP_DOWNLOAD_CACHE}/.lock" GUARD PROCESS TIMEOUT 600)
      if(EXISTS "${np_xml_cached}")
        file(SHA256 "${np_xml_cached}" np_xml_have)
        string(REGEX REPLACE "^SHA256=" "" np_xml_want "${np_xml_hash}")
        if(NOT np_xml_have STREQUAL np_xml_want)
          file(REMOVE "${np_xml_cached}")
        endif()
      endif()
      if(NOT EXISTS "${np_xml_cached}")
        file(DOWNLOAD "${np_xml_url}" "${np_xml_cached}.part" EXPECTED_HASH ${np_xml_hash} STATUS np_xml_status)
        list(GET np_xml_status 0 np_xml_code)
        if(np_xml_code EQUAL 0)
          file(RENAME "${np_xml_cached}.part" "${np_xml_cached}")
        else()
          file(REMOVE "${np_xml_cached}.part")
        endif()
      endif()
      file(LOCK "${NP_DOWNLOAD_CACHE}/.lock" RELEASE)
      if(EXISTS "${np_xml_cached}")
        set(np_xml_url "${np_xml_cached}")
      endif()
    endif()
    FetchContent_Declare(libxml2 URL "${np_xml_url}" URL_HASH ${np_xml_hash})
    FetchContent_MakeAvailable(libxml2)
  endif()
else()
  find_package(LibXml2 REQUIRED)
endif()
find_package(BISON REQUIRED)
find_package(FLEX REQUIRED)
BISON_TARGET(Kml src/kml_y.y ${CMAKE_CURRENT_BINARY_DIR}/kml_y.c DEFINES_FILE ${CMAKE_CURRENT_BINARY_DIR}/kml_y.h)
FLEX_TARGET(KmlLexer src/kml_l.l ${CMAKE_CURRENT_BINARY_DIR}/kml_l.c)
ADD_FLEX_BISON_DEPENDENCY(KmlLexer Kml)
set(core util xmlutil arch platform calcdef chip proc debug_record digit_ops proc_classic proc_cricket proc_woodstock crc pick proc_nut coconut_lcd phineas hyster helios helios_chargen hepax voyager_lcd mod1_file dis_dialect dis_woodstock dis_nut dis_classic kml state_read state_write proc_capricorn hp75/hp75 hp75/hp75_symbols dis_capricorn hp75/capricorn hp75/hp75_hpil hp75/hp75_lcd_font hp75/hp75_ildev hp75/hp75_ilper hp75/hp75_pod ilvideo/ilvideo ilvideo/vid80_display ilvideo/render)
list(TRANSFORM core PREPEND src/)
list(TRANSFORM core APPEND .c)
if(WIN32)
 add_compile_definitions(MS_WINDOWS MINGW)
 list(APPEND core native/time_windows.c)
else()
 list(APPEND core src/elapsed_time_us_posix.c)
endif()
if(EMSCRIPTEN OR ANDROID)
 set(np_png_encoder_default OFF)
else()
 set(np_png_encoder_default ON)
endif()
option(NP_PNG_ENCODER "Compile the LodePNG encoder (PNG paper export)" ${np_png_encoder_default})
# The Web frontend's paper export calls it (native/web.c, npw_paper_save_png):
# a WebAssembly build always has it, whatever an older build directory cached.
if(EMSCRIPTEN)
 set(NP_PNG_ENCODER ON)
endif()
add_library(nonpareil_core STATIC ${core} ${BISON_Kml_OUTPUTS} ${FLEX_KmlLexer_OUTPUTS} native/platform.c native/skin_switch.c native/app.c native/keymap.c native/program_loader.c native/program_listing.c native/program_notes.c native/program_listing_import.c native/program_memory.c native/program_editor.c native/program_formats.c native/display_value.c native/resample.c native/icon_raster.c native/paper_text.c native/segment_coverage.c native/face.c native/face_raster.c native/dm_font.c native/dm_display.c native/dm_steps.c native/dm_errors.c native/stack_y.c native/dm41.c native/hp41_font.c native/user_registers.c native/overlay.c native/paper_render.c native/debug.c native/debug_view.c native/debug_capricorn.c native/user_step.c native/trace.c native/breakpoint.c native/v41_format.c native/memory_edit.c native/nut_ram.c native/flag_info.c native/hp65_card.c native/state.c native/state_save.c native/file_claim.c native/peripherals.c native/hp41_program.c native/hp41_listing.c native/hp41_dump.c native/hp41_lod.c native/module_info.c native/hp41_ports.c native/hp41_rom.c native/hp41_module_browser.c native/hp41_module_browser_data.c native/hp41_power.c native/hp41_wand.c native/back_diagram.c native/back_art.c native/path_raster.c native/back_fonts.c native/card_vector.c native/card_fonts.c native/hp41_keyboard_fonts.c native/audio.c native/hpil.c native/hpil_tcp.c native/hpil_serial.c native/infrared.c native/infrared_udp.c native/thermal_serial.c native/firmware.c native/headless.c native/hp75_ports.c native/hp75_hpil.c native/hp75_load.c third_party/emu71plus-lif/lif.c native/hp75_screen_fonts.c native/hp75_screen_font_data.c native/hp_docs.c native/hp_docs_data.c)
# native/face.c paints a phone's other orientation ahead on a thread (Linux and
# Android; Android's libc has the threads).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
 find_package(Threads REQUIRED)
 target_link_libraries(nonpareil_core PUBLIC Threads::Threads)
endif()
# Panamatik's Low Power boards run the calculator (native/panamatik.c,
# native/lp_pic16.c, native/lp_board.c): the Woodstock board with its firmware
# 1.11 and flash image, and the Spice board with its own firmware 1.10 and flash
# image. The firmware's program words come from the published Intel hex file:
# little-endian byte pairs from byte address 0 (its configuration words at
# 0x8007 stay out), a word the file leaves out reads 0x3fff. The flash image
# is the published binary. Nothing of either is changed here.
set(LP_PANAMATIK "${CMAKE_SOURCE_DIR}/third_party/panamatik/LPConnKit/HP25LP108")
# Sets LP_PREFIX_FIRMWARE_WORDS, LP_PREFIX_FLASH_BYTES, LP_PREFIX_FIRMWARE and
# LP_PREFIX_FLASH for a pair of published files; the data file is generated
# from cmake/lp_panamatik_data.c.in.
function(np_lp_board_data prefix hexfile binfile out)
  file(READ "${LP_PANAMATIK}/${hexfile}" lp_hex)
  string(REPLACE "\r" "" lp_hex "${lp_hex}")
  string(REPLACE "\n" ";" lp_hex "${lp_hex}")
  set(lp_upper "0000")
  foreach(line IN LISTS lp_hex)
    if(line STREQUAL "")
      continue()
    endif()
    string(SUBSTRING "${line}" 7 2 lp_kind)
    if(lp_kind STREQUAL "04")
      # Extended address: the file's configuration words lie past program memory.
      string(SUBSTRING "${line}" 9 4 lp_upper)
      continue()
    endif()
    if(NOT lp_kind STREQUAL "00" OR NOT lp_upper STREQUAL "0000")
      continue()
    endif()
    string(SUBSTRING "${line}" 1 2 lp_count)
    string(SUBSTRING "${line}" 3 4 lp_address)
    math(EXPR lp_count "0x${lp_count} / 2")
    math(EXPR lp_address "0x${lp_address} / 2")
    foreach(k RANGE 1 ${lp_count})
      math(EXPR lp_offset "9 + 4 * (${k} - 1)")
      string(SUBSTRING "${line}" ${lp_offset} 2 lp_low)
      math(EXPR lp_offset "${lp_offset} + 2")
      string(SUBSTRING "${line}" ${lp_offset} 2 lp_high)
      set(lp_word_${lp_address} "0x${lp_high}${lp_low},")
      math(EXPR lp_address "${lp_address} + 1")
    endforeach()
  endforeach()
  set(LP_FIRMWARE_WORDS "")
  foreach(a RANGE 0 32767)
    if(DEFINED lp_word_${a})
      string(APPEND LP_FIRMWARE_WORDS "${lp_word_${a}}")
    else()
      string(APPEND LP_FIRMWARE_WORDS "0x3fff,")
    endif()
    math(EXPR lp_wrap "${a} % 16")
    if(lp_wrap STREQUAL 15)
      string(APPEND LP_FIRMWARE_WORDS "\n")
    endif()
  endforeach()
  file(READ "${LP_PANAMATIK}/${binfile}" LP_FLASH_BYTES HEX)
  string(REGEX REPLACE "(..)" "0x\\1," LP_FLASH_BYTES "${LP_FLASH_BYTES}")
  string(REGEX REPLACE "((0x..,){16})" "\\1\n" LP_FLASH_BYTES "${LP_FLASH_BYTES}")
  file(SHA256 "${LP_PANAMATIK}/${hexfile}" LP_FIRMWARE)
  file(SHA256 "${LP_PANAMATIK}/${binfile}" LP_FLASH)
  set(LP_SYMBOL_PREFIX "${prefix}")
  configure_file(cmake/lp_panamatik_data.c.in "${out}" @ONLY)
endfunction()
np_lp_board_data(lp "HP25LP111.hex" "FlashWLP108_Sr0000.bin" "${CMAKE_BINARY_DIR}/lp_panamatik_data.c")
np_lp_board_data(lp_spice "HP34SLP110.hex" "FlashSLP109_Sr0000.bin" "${CMAKE_BINARY_DIR}/lp_panamatik_spice_data.c")
target_sources(nonpareil_core PRIVATE native/lp_pic16.c native/lp_board.c native/panamatik.c
  "${CMAKE_BINARY_DIR}/lp_panamatik_data.c" "${CMAKE_BINARY_DIR}/lp_panamatik_spice_data.c")
# Adaptive faces must rasterize identically everywhere (native == WASM ==
# Android): no fused multiply-add contraction in their floating point.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
 set_source_files_properties(native/face.c PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
 # The face painter is the whole cost of a resize frame;
 # -O2 paints it about a third faster than the size-optimized default. IEEE
 # arithmetic without contraction rounds the same at any optimization level;
 # 32-bit Windows keeps its default, since x87 rounds where values spill.
 if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
  set_source_files_properties(native/face_raster.c PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
 else()
  set_source_files_properties(native/face_raster.c PROPERTIES
    COMPILE_OPTIONS "-ffp-contract=off;$<$<NOT:$<CONFIG:Debug>>:-O2>")
 endif()
endif()
if(NP_RAW_IMAGES)
 target_compile_definitions(nonpareil_core PRIVATE NP_RAW_IMAGES)
else()
 target_sources(nonpareil_core PRIVATE native/image_png.c native/png_crc.c third_party/lodepng/lodepng.c)
 target_include_directories(nonpareil_core PRIVATE third_party/lodepng)
 target_compile_definitions(nonpareil_core PRIVATE LODEPNG_NO_COMPILE_ANCILLARY_CHUNKS LODEPNG_NO_COMPILE_ERROR_TEXT LODEPNG_NO_COMPILE_CRC)
 # The PNG encoder serves the paper export of Win32 and Web (and the host
 # tests); Android only decodes skins.
 if(NP_PNG_ENCODER)
  target_sources(nonpareil_core PRIVATE native/paper_png.c)
  target_compile_definitions(nonpareil_core PUBLIC NP_PNG_ENCODER)
 else()
  target_compile_definitions(nonpareil_core PRIVATE LODEPNG_NO_COMPILE_ENCODER)
 endif()
endif()
target_include_directories(nonpareil_core PUBLIC src native ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(nonpareil_core PUBLIC NP_NATIVE HAS_DEBUGGER)
target_link_libraries(nonpareil_core PUBLIC LibXml2::LibXml2)
if(NOT WIN32)
 target_link_libraries(nonpareil_core PUBLIC m)
else()
 target_link_libraries(nonpareil_core PUBLIC ws2_32)
endif()
target_sources(nonpareil_core PRIVATE native/card_slot.c native/card_library.c native/hp41_card.c native/card_presentation.c native/card_text.c native/program_library.c native/program_translate.c native/program_mnemonic_catalog.c src/sha-256.c)
if(NOT WIN32 AND NOT EMSCRIPTEN AND NOT ANDROID)
 add_executable(np-stamp-card tools/stamp_card.c)
 target_link_libraries(np-stamp-card PRIVATE nonpareil_core)
 add_executable(np-pac-listing-print tests/pac_listing_print.c)
 add_executable(np-pac-outputs tests/pac_outputs.c)
 target_link_libraries(np-pac-outputs PRIVATE nonpareil_core)
 target_link_libraries(np-pac-listing-print PRIVATE nonpareil_core)
 # The HP-67 <-> HP-97 keycode table, keyed on each ROM (Users' Library books print either).
 add_executable(np-hp6797-keycodes tests/hp6797_keycodes.c)
 target_link_libraries(np-hp6797-keycodes PRIVATE nonpareil_core)
endif()
add_executable(np-card-library-test tests/card_library.c)
target_link_libraries(np-card-library-test PRIVATE nonpareil_core)

add_executable(np-smoke tests/smoke.c)
target_link_libraries(np-smoke PRIVATE nonpareil_core)
enable_testing()
# A source distribution builds only the Default faces. Core tests that also
# run with a Default face can keep their coverage with that model's KML.
set(NP_TEST_MODEL_SUFFIX "")
if(EXISTS "${CMAKE_SOURCE_DIR}/nui/stock-art-omitted.txt")
  set(NP_TEST_MODEL_SUFFIX "-adaptive")
endif()

# Batches, the representative sample and the release-only tests (NP_RELEASE_TESTS).
include(cmake/np_test_batches.cmake)

# A test that reads prepared files. np_prepared_test(<name> <input> COMMAND ...) is add_test, except on a
# checkout with nothing prepared: there the test skips, naming what it needs. With calculators prepared but
# <input> missing it runs, and fails. prepared-inputs-registered fails if the files were prepared after
# this configure, so that no test stays skipped.
function(np_skip_unprepared name input)
  file(RELATIVE_PATH input "${CMAKE_SOURCE_DIR}" "${input}")
  add_test(NAME ${name} COMMAND "${CMAKE_COMMAND}" -E echo
    "SKIP ${name}: ${input} is not prepared (tools/prepare_all.py)")
  set_tests_properties(${name} PROPERTIES SKIP_REGULAR_EXPRESSION "^SKIP ")
endfunction()
# Tests this machine has no tool for: they stand in the list as skipped, so the check is not complete
# (tools/check_result.py), instead of being absent from it. np_no_tool(<what is missing> <name>...)
function(np_no_tool missing)
  foreach(name IN LISTS ARGN)
    add_test(NAME ${name} COMMAND "${CMAKE_COMMAND}" -E echo "SKIP ${name}: ${missing}")
    set_tests_properties(${name} PROPERTIES SKIP_REGULAR_EXPRESSION "^SKIP ")
  endforeach()
endfunction()
function(np_prepared_test name input)
  if(EXISTS "${input}" OR EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators")
    add_test(NAME ${name} ${ARGN})
  else()
    np_skip_unprepared(${name} "${input}")
  endif()
endfunction()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
  add_executable(np-state-interchange-regressions tests/state_interchange_regressions.c)
  target_link_libraries(np-state-interchange-regressions PRIVATE nonpareil_core)
  foreach(scenario mixed-memory relocated-module classic-recall busy-card raw-extension firmware-header native-flags raw dump card)
    set(scratch "${CMAKE_CURRENT_BINARY_DIR}/state-interchange/${scenario}")
    file(MAKE_DIRECTORY "${scratch}")
    np_prepared_test(state-interchange-${scenario} "${CMAKE_SOURCE_DIR}/build/all-calculators" COMMAND np-state-interchange-regressions
      "${scenario}" "${CMAKE_SOURCE_DIR}/build/all-calculators")
    set_tests_properties(state-interchange-${scenario} PROPERTIES WORKING_DIRECTORY "${scratch}")
  endforeach()
endif()
add_executable(np-card-text-test tests/card_text.c)
target_link_libraries(np-card-text-test PRIVATE nonpareil_core)
add_test(NAME card-text-layout COMMAND np-card-text-test)
add_executable(np-card-presentation-test tests/card_presentation.c)
target_link_libraries(np-card-presentation-test PRIVATE nonpareil_core)
add_test(NAME card-presentation-geometry COMMAND np-card-presentation-test)
foreach(model 41cx 97)
  np_prepared_test(card-band-cache-${model} "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml"
    COMMAND np-card-presentation-test --cache "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
endforeach()
set(NP_CARD_CONTOUR_TEST "${CMAKE_CURRENT_BINARY_DIR}/card-contour")
configure_file(tests/fixtures/card-contour.face "${NP_CARD_CONTOUR_TEST}/card-contour.face" COPYONLY)
configure_file(pacs/adaptive/faces/65-adaptive/NonpareilHeros-65.ttf
  "${NP_CARD_CONTOUR_TEST}/NonpareilHeros-65.ttf" COPYONLY)
add_test(NAME card-presentation-contour COMMAND np-card-presentation-test --contour
  "${NP_CARD_CONTOUR_TEST}/card-contour.face")
add_executable(np-card-holder-ink-test tests/card_holder_ink.c)
target_link_libraries(np-card-holder-ink-test PRIVATE nonpareil_core)
add_test(NAME card-holder-ink COMMAND np-card-holder-ink-test
  "${CMAKE_CURRENT_SOURCE_DIR}/pacs/card-vector/cards-hp65-ee2.cards"
  "${CMAKE_CURRENT_SOURCE_DIR}/pacs/card-vector/cards-hp65-math2.cards"
  "${CMAKE_CURRENT_SOURCE_DIR}/pacs/card-vector/cards-hp67-97-standard.cards")
add_executable(np-card-library-ink-test tests/card_library_ink.c)
target_link_libraries(np-card-library-ink-test PRIVATE nonpareil_core)
if(WIN32)
  target_link_libraries(np-card-library-ink-test PRIVATE gdi32 user32 comctl32 comdlg32)
  target_link_options(np-card-library-ink-test PRIVATE -static -static-libgcc)
endif()
# HP-65/67/97 card bands: design pitch, rounding either side of half
# and integer scales, rotated phones and known window regressions. Check
# the printed card window when present (--sweep).
find_package(Python3 COMPONENTS Interpreter QUIET)
foreach(pair 65:classic 67:classic 97:topcat)
  string(REPLACE ":" ";" pair "${pair}")
  list(GET pair 0 model)
  list(GET pair 1 family)
  set(face "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${model}-adaptive/${model}.face")
  np_batch(card-band ${model}-adaptive-sizes COMMAND np-card-presentation-test --face "${face}" ${model})
  set(kml "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
  if(EXISTS "${kml}")   # the default face: it names no "window" colour (its card slot is card_slot)
    np_release_batch(card-band ${model}-default-sweep COMMAND np-card-presentation-test --sweep "${kml}")
  endif()
endforeach()
add_executable(np-card-geometry tools/card_geometry.c)
target_link_libraries(np-card-geometry PRIVATE nonpareil_core)

add_executable(np-card-library-unit-test tests/card_library.c)
target_compile_definitions(np-card-library-unit-test PRIVATE NP_CARD_LIBRARY_UNIT_TEST)
target_link_libraries(np-card-library-unit-test PRIVATE nonpareil_core)
add_test(NAME card-library-unit COMMAND np-card-library-unit-test)
if(NOT WIN32 AND NOT EMSCRIPTEN AND NOT ANDROID)
 add_executable(np-card-catalog-test tests/card_catalog.c)
 target_link_libraries(np-card-catalog-test PRIVATE nonpareil_core)
 find_package(Python3 COMPONENTS Interpreter QUIET)
 if(Python3_Interpreter_FOUND)
  add_test(NAME web-build-checksums COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/test_web_checksums.py")
  # web/app.js type-checks (// @ts-check, web/tsconfig.json); skips without node/npx or network.
  add_test(NAME web-typecheck COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_web_typecheck.py")
  set_tests_properties(web-typecheck PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
  include(tests/android/lifecycle/host-tests.cmake)
  # Release evidence (including build/ records) must not match .gitignore.
  add_test(NAME evidence-not-ignored COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/test_evidence_not_ignored.py")
  set_tests_properties(evidence-not-ignored PROPERTIES SKIP_RETURN_CODE 77)
  # Card credits name Teenix and Greendyk as transcribers, never as copyright holders.
  add_test(NAME pac-credits COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_pac_credits.py")
  # The bundled HP-41 modules are the files their provenance records; the third-party ones come from hp41.org.
  add_test(NAME hp41-module-sources COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_hp41_module_sources.py")
  # doc/native/pac-gaps.md must match the pac and card-art records.
  add_test(NAME pac-gaps-doc COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/pac_gaps_report.py" --check)
  # Every card side carries its printed name ("BD1-04A", "BD1-04A-2").
  add_test(NAME card-names COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/card_names.py" --check)
  # Every skin models.json offers (stock, variant, adaptive) ships in the Web
  # and Windows ZIPs; on prepared assets, the packagers' payloads are dry-run.
  add_test(NAME package-skins COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_package_skins.py")
  # The core packages never carry David Hicks's photographs (tools/core_photos.py).
  add_test(NAME package-core-photos COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_core_photos.py")
  # The Android build's asset completeness gate (tools/verify_android_assets.py): its catalog,
  # models.json variants and card/program inventories, on isolated fixtures. Named so the
  # card-|pac-|program|package families' runs include it.
  add_test(NAME package-android-assets COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_android_assets.py")
  add_test(NAME app-icons COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_app_icons.py")
  set_tests_properties(app-icons PROPERTIES SKIP_RETURN_CODE 77)
  # The packagers, release only (they package the real pacs; about 4 minutes and 1 minute):
  # the card libraries ship whole and unchanged in the Windows, Web and Android packages
  # (tools/card_pac_assets.py), and the Web ZIP's page names its files by hash.
  np_release_batch(packaging card-pacs COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_card_pac_packaging.py")
  find_program(NP_DPKG_DEB dpkg-deb)
  find_program(NP_FAKEROOT fakeroot)
  if(NP_DPKG_DEB AND NP_FAKEROOT)
   add_test(NAME package-linux COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_package_linux.py")
  else()
   np_no_tool("no dpkg-deb or no fakeroot" package-linux)
  endif()
  if(APPLE)   # no skipped test elsewhere: the DMG can only be made on a Mac
   add_test(NAME package-macos COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_package_macos.py")
  endif()
  np_release_batch(packaging web COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_package_web.py")
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/models.json")
   add_test(NAME package-skins-prepared COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tools/check_package_skins.py" --calculators "${CMAKE_SOURCE_DIR}/build/all-calculators")
  endif()
  add_test(NAME card-visual-staging COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/test_prepare_card_visual.py")
  set_tests_properties(card-visual-staging PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME card-font-fallback COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/test_card_font_fallback.py" "${CMAKE_C_COMPILER}")
  # HP-01 ROM import, reproducible generated skin, legible LED chart and
  # shift legends.
  add_test(NAME hp01-assets COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_hp01_assets.py")
  set_tests_properties(hp01-assets PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME card-art-corpus COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_card_art_corpus.py")
  add_test(NAME card-catalog-native COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tools/test_card_catalog.py" "$<TARGET_FILE:np-card-catalog-test>")
 endif()
endif()
# The card corpora (HP-67/97 pacs, stamped and verified on both models): each batch runs the cases of
# the first program that has any by default; every other program is replayed in the release batch
# card-corpus-release.
function(np_card_case batch program case)
 get_property(chosen GLOBAL PROPERTY NP_CARD_SAMPLE_${batch})
 if(NOT chosen)
  set_property(GLOBAL PROPERTY NP_CARD_SAMPLE_${batch} "${program}")
  set(chosen "${program}")
 endif()
 if(program STREQUAL chosen)
  np_batch(${batch} ${case} ${ARGN})
 else()
  # The release run replays every fourth program (in the order they are registered, a fixed sample); the
  # stamps skip it while the corpus is unchanged.
  get_property(seen GLOBAL PROPERTY NP_CARD_PROGRAMS_${batch})
  if(NOT program IN_LIST seen)
   set_property(GLOBAL APPEND PROPERTY NP_CARD_PROGRAMS_${batch} "${program}")
   list(APPEND seen "${program}")
  endif()
  list(FIND seen "${program}" ordinal)
  math(EXPR keep "${ordinal} % 4")
  if(keep EQUAL 0)
   np_release_batch(card-corpus ${batch}/${case} ${ARGN})
  endif()
 endif()
endfunction()
if(TARGET np-stamp-card AND EXISTS "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml")
 set(business_cards "${CMAKE_SOURCE_DIR}/pacs/cards-hp67-97-business")
 set(clinical_cards "${CMAKE_SOURCE_DIR}/pacs/cards-hp67-97-clinical")
 set(clinical_output "${CMAKE_BINARY_DIR}/clinical-output-evidence")
 file(MAKE_DIRECTORY "${clinical_output}")
 foreach(program CL01 CL02 CL04)
  string(REGEX REPLACE "^([A-Z]+)" "\\1-" card_stem "${program}")
  np_card_case(card-stamp-clinical ${program} stamp-${program} COMMAND np-stamp-card
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml"
   "${clinical_cards}/${program}.listing" "${clinical_cards}/${program}.examples" -
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
  foreach(model 67 97)
   np_card_case(card-stamp-clinical ${program} ${program}-${model} COMMAND np-stamp-card --verify
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
    "${clinical_cards}/manifest.xml" "${program},${program}-2" "${clinical_cards}/${program}.examples")
   np_card_case(card-output-clinical ${program} ${program}-${model} COMMAND np-pac-outputs
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
    "${clinical_cards}/${card_stem}.xml" "${clinical_cards}/${card_stem}-2.xml"
    "${clinical_cards}/${program}.outputs" "${clinical_output}/${program}-${model}")
  endforeach()
 endforeach()
 # Manual-derived collections from printed HP-97 listings (pacs/manual-transcription).
 find_package(Python3 COMPONENTS Interpreter QUIET)
 # Every gold (shifted) card label has its LBL a-e in the card's program, read
 # through the HP-97 ROM, or is a reviewed exception.
 if(Python3_Interpreter_FOUND)
  # Reads every card's program through the 97 ROM: release only (the card data changes with the cards).
  np_release_batch(generated-current card-shift-labels COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tools/test_card_shift_labels.py" $<TARGET_FILE:np-pac-listing-print>
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml")
 endif()
 set(stamp97 "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml")
 set(stamp67 "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
 function(manual_listing_collection tag directory)
  foreach(program ${ARGN})
   string(REGEX REPLACE "^([A-Z]+)" "\\1-" card_stem "${program}")
   set(cards "${CMAKE_SOURCE_DIR}/pacs/${directory}")
   set(manifest "${cards}/manifest.xml")
   if(tag STREQUAL "games" AND program STREQUAL "GM17")
    set(manifest "${cards}/bowling-verification.xml")
   endif()
   set(ids "${program}")
   if(EXISTS "${cards}/${card_stem}-2.xml")
    set(ids "${program},${program}-2")
   endif()
   if(Python3_Interpreter_FOUND)
    np_card_case(card-printback-${tag} ${program} ${program} COMMAND "${Python3_EXECUTABLE}"
     "${CMAKE_SOURCE_DIR}/tools/pac_transcription.py" check $<TARGET_FILE:np-pac-listing-print>
     "${stamp97}" "${cards}/${program}.transcription")
   endif()
   np_card_case(card-stamp-${tag} ${program} stamp-${program} COMMAND np-stamp-card "${stamp97}"
    "${cards}/${program}.listing" "${cards}/${program}.examples" - "${stamp67}")
   file(GLOB extra RELATIVE "${cards}" "${cards}/${program}.*.examples")
   list(REMOVE_ITEM extra "${program}.stamp.examples")
   foreach(model 67 97)
    np_card_case(card-stamp-${tag} ${program} ${program}-${model} COMMAND np-stamp-card --verify
     "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
     "${manifest}" "${ids}" "${cards}/${program}.examples")
    file(GLOB plans RELATIVE "${cards}" "${cards}/${program}.outputs" "${cards}/${program}.*.outputs")
    set(side2 "-")
    if(EXISTS "${cards}/${card_stem}-2.xml")
     set(side2 "${cards}/${card_stem}-2.xml")
    endif()
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/pac-output-evidence")
    foreach(plan ${plans})
     np_card_case(card-output-${tag} ${program} ${plan}-${model} COMMAND np-pac-outputs
      "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
      "${cards}/${card_stem}.xml" "${side2}" "${cards}/${plan}"
      "${CMAKE_BINARY_DIR}/pac-output-evidence/${plan}-${model}")
    endforeach()
    foreach(scenario ${extra})
     np_card_case(card-stamp-${tag} ${program} ${scenario}-${model} COMMAND np-stamp-card --verify
      "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
      "${manifest}" "${ids}" "${cards}/${scenario}")
    endforeach()
   endforeach()
  endforeach()
 endfunction()
 manual_listing_collection(nav cards-hp67-97-navigation NAV01 NAV02 NAV03 NAV04 NAV05 NAV06 NAV07 NAV08 NAV08-SD1 NAV08-SD2 NAV08-SD3 NAV08-SD4 NAV08-SD5 NAV08-SD6 NAV09 NAV10 NAV11 NAV12 NAV13 NAV14)
 manual_listing_collection(survey cards-hp67-97-surveying SU01 SU02 SU03 SU04 SU05 SU06 SU07 SU08 SU09 SU10 SU11 SU12 SU13 SU14 SU15 SU16 SU17A SU17B SU18A SU18B SU19A SU19B)
 manual_listing_collection(clin cards-hp67-97-clinical CL03 CL05 CL06 CL07 CL08 CL09 CL10 CL11 CL12 CL13 CL14 CL15 CL16 CL17 CL18 CL19)
 manual_listing_collection(games cards-hp67-97-games GM04 GM05 GM06A GM06B GM10 GM12 GM13 GM15 GM17 GM19)
 # Real card chains: load the first card through the library, then the scenario swaps cards
 # with registers intact (verification-only card command).
 function(manual_chain tag directory ids scenario)
  foreach(model 67 97)
   np_batch(card-stamp-${tag} chain-${scenario}-${model} COMMAND np-stamp-card --verify
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
    "${CMAKE_SOURCE_DIR}/pacs/${directory}/manifest.xml" "${ids}"
    "${CMAKE_SOURCE_DIR}/pacs/${directory}/${scenario}")
  endforeach()
 endfunction()
 manual_chain(clin cards-hp67-97-clinical CL04,CL04-2 CL04.chain-cl05.examples)
 if(Python3_Interpreter_FOUND)
  add_test(NAME card-manual-collections COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tools/test_manual_collections.py" cards-hp67-97-navigation cards-hp67-97-surveying cards-hp67-97-clinical cards-hp67-97-games)
  add_test(NAME card-mnemonic-table COMMAND "${Python3_EXECUTABLE}" -c
   "import subprocess,sys,tempfile,pathlib;d=tempfile.mkdtemp();o=pathlib.Path(d)/'t.tsv';subprocess.run([sys.executable,'${CMAKE_SOURCE_DIR}/tools/pac_mnemonic_table.py',sys.argv[1],'${stamp97}','${CMAKE_SOURCE_DIR}/pacs/manual-transcription/hp97-printer-glyphs.txt',str(o)],check=True);sys.exit(o.read_bytes()!=pathlib.Path('${CMAKE_SOURCE_DIR}/pacs/manual-transcription/hp97-mnemonics.tsv').read_bytes())"
   $<TARGET_FILE:np-pac-listing-print>)
 endif()
 set(ce_cards "${CMAKE_SOURCE_DIR}/pacs/cards-hp67-97-ce1")
 foreach(program CE1-01A CE1-02A1 CE1-03A CE1-04B CE1-05A CE1-06A CE1-07A CE1-08A CE1-09A CE1-10A CE1-11A CE1-12A CE1-13A CE1-14A CE1-15A CE1-16A CE1-17-manual CE1-18A)
  set(ce_ids "${program}")
  if(EXISTS "${ce_cards}/${program}-2.xml")
   set(ce_ids "${program},${program}-2")
  endif()
  if(NOT program STREQUAL "CE1-02A1")
   np_card_case(card-stamp-ce ${program} stamp-${program} COMMAND np-stamp-card
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml"
    "${ce_cards}/${program}.listing" "${ce_cards}/${program}.examples" -
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
  endif()
  foreach(model 67 97)
   np_card_case(card-stamp-ce ${program} ${program}-${model} COMMAND np-stamp-card --verify
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
    "${ce_cards}/manifest.xml" "${ce_ids}" "${ce_cards}/${program}.examples")
  endforeach()
 endforeach()
 set(me_cards "${CMAKE_SOURCE_DIR}/pacs/cards-hp67-97-me1")
 foreach(program ME1-01A1 ME1-02A1 ME1-03A ME1-04A ME1-05A ME1-06A ME1-07A ME1-08A ME1-09A ME1-10A1 ME1-11A ME1-12-manual ME1-13A ME1-14A ME1-15A ME1-16A ME1-17A ME1-18A ME1-19B ME1-20A ME1-21A ME1-22A ME1-23A1)
  set(me_ids "${program}")
  if(EXISTS "${me_cards}/${program}-2.xml")
   set(me_ids "${program},${program}-2")
  endif()
  if(NOT program STREQUAL "ME1-02A1" AND NOT program STREQUAL "ME1-10A1" AND NOT program STREQUAL "ME1-23A1")
  np_card_case(card-stamp-me ${program} stamp-${program} COMMAND np-stamp-card
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml"
   "${me_cards}/${program}.listing" "${me_cards}/${program}.examples" -
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
  endif()
  foreach(model 67 97)
   set(me_examples "${me_cards}/${program}.examples")
   if(model STREQUAL "97" AND EXISTS "${me_cards}/${program}.97.examples")
    set(me_examples "${me_cards}/${program}.97.examples")
   endif()
   np_card_case(card-stamp-me ${program} ${program}-${model} COMMAND np-stamp-card --verify
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
    "${me_cards}/manifest.xml" "${me_ids}" "${me_examples}")
  endforeach()
 endforeach()
 set(stat_cards "${CMAKE_SOURCE_DIR}/pacs/cards-hp67-97-stat1")
 foreach(program ST01A ST02A ST03A ST04A ST05A ST06A ST07A ST08A1 ST09A1 ST10A ST11A ST12A ST13A ST14A1 ST15A ST16A ST17A ST18A ST19A ST20A ST21A)
  string(REGEX REPLACE "^([A-Z]+)" "\\1-" card_stem "${program}")
  set(stat_ids "${program}")
  if(EXISTS "${stat_cards}/${card_stem}-2.xml")
   set(stat_ids "${program},${program}-2")
  endif()
  if(NOT program STREQUAL "ST08A1" AND NOT program STREQUAL "ST09A1" AND NOT program STREQUAL "ST14A1")
  np_card_case(card-stamp-stat ${program} stamp-${program} COMMAND np-stamp-card
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml"
   "${stat_cards}/${program}.listing" "${stat_cards}/${program}.examples" -
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
  endif()
  foreach(model 67 97)
   np_card_case(card-stamp-stat ${program} ${program}-${model} COMMAND np-stamp-card --verify
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
    "${stat_cards}/manifest.xml" "${stat_ids}" "${stat_cards}/${program}.examples")
  endforeach()
 endforeach()
 set(ee_cards "${CMAKE_SOURCE_DIR}/pacs/cards-hp67-97-ee1")
 foreach(program EE1-01A1 EE1-02A EE1-03A EE1-04A EE1-05A EE1-06A EE1-07B EE1-08A EE1-09A1 EE1-10A EE1-11A EE1-12A EE1-13A EE1-14A EE1-15A EE1-16A EE1-17A EE1-18A)
  set(ee_ids "${program}")
  if(EXISTS "${ee_cards}/${program}-2.xml")
   set(ee_ids "${program},${program}-2")
  endif()
  if(NOT program STREQUAL "EE1-01A1" AND NOT program STREQUAL "EE1-18A")
   set(ee_stamp_examples "${ee_cards}/${program}.examples")
   if(program STREQUAL "EE1-09A1")
    set(ee_stamp_examples "${ee_cards}/${program}.stamp.examples")
   endif()
   np_card_case(card-stamp-ee ${program} stamp-${program} COMMAND np-stamp-card
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml"
    "${ee_cards}/${program}.listing" "${ee_stamp_examples}" -
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
  endif()
  foreach(model 67 97)
   np_card_case(card-stamp-ee ${program} ${program}-${model} COMMAND np-stamp-card --verify
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
    "${ee_cards}/manifest.xml" "${ee_ids}" "${ee_cards}/${program}.examples")
  endforeach()
 endforeach()
 np_release_batch(card-corpus card-stamp-ee/stamp-EE1-01-output-manual COMMAND np-stamp-card
  "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml"
  "${ee_cards}/EE1-01-output-manual.listing" "${ee_cards}/EE1-01-output-manual.examples" -
  "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
 set(math_cards "${CMAKE_SOURCE_DIR}/pacs/cards-hp67-97-math")
 foreach(program MA01A MA02A MA03A MA04A MA05A MA06A MA07A MA08A MA09A MA10A MA11A MA12A MA13A MA14A MA15A MA16A MA17A MA18A MA19A)
  set(math_ids "${program},${program}-2")
  if(program STREQUAL "MA09A")
   set(math_ids "${program}")
  endif()
  set(math_stamp_examples "${math_cards}/${program}.examples")
  if(program STREQUAL "MA01A" OR program STREQUAL "MA07A")
   set(math_stamp_examples "${math_cards}/${program}.stamp.examples")
  endif()
  np_card_case(card-stamp-math ${program} stamp-${program} COMMAND np-stamp-card
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml"
   "${math_cards}/${program}.listing" "${math_stamp_examples}" -
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
  foreach(model 67 97)
   np_card_case(card-stamp-math ${program} ${program}-${model} COMMAND np-stamp-card --verify
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
    "${math_cards}/manifest.xml" "${math_ids}" "${math_cards}/${program}.examples")
  endforeach()
 endforeach()
 set(standard_cards "${CMAKE_SOURCE_DIR}/pacs/cards-hp67-97-standard")
 foreach(program SD01A SD02A SD03A SD04A SD05A SD06A SD07A SD08A SD09A SD10A SD11B SD12A SD12A-2 SD13A)
  set(standard_ids "${program},${program}-2")
  if(program MATCHES "^SD12A")
   set(standard_ids "${program}")
  endif()
  set(standard_stamp "${standard_cards}/${program}.examples")
  if(EXISTS "${standard_cards}/${program}.status.examples")
   # Restamped with the manual SET STATUS (pacs/card-status-audit).
   set(standard_stamp "${standard_cards}/${program}.status.examples")
  endif()
  np_card_case(card-stamp-standard ${program} stamp-${program} COMMAND np-stamp-card
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml"
   "${standard_cards}/${program}.listing" "${standard_stamp}" -
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
  foreach(model 67 97)
   np_card_case(card-stamp-standard ${program} ${program}-${model} COMMAND np-stamp-card --verify
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
    "${standard_cards}/manifest.xml" "${standard_ids}" "${standard_cards}/${program}.examples")
  endforeach()
 endforeach()
 find_package(Python3 COMPONENTS Interpreter QUIET)
 if(Python3_Interpreter_FOUND)
  # The output rejection cases and source hashes need only the committed cards.
  np_batch(card-output-clinical source-and-rejections COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tools/test_clinical_cards.py" "$<TARGET_FILE:np-pac-outputs>"
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml")
  add_test(NAME card-ce-source COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_ce_cards.py"
   "$<TARGET_FILE:np-stamp-card>" "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml")
  add_test(NAME card-me-source COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_me_cards.py"
   $<TARGET_FILE:np-stamp-card> "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml")
  add_test(NAME card-stat-source COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_stat_cards.py"
   $<TARGET_FILE:np-stamp-card> "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml")
  add_test(NAME card-ee-source COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_ee_cards.py"
   $<TARGET_FILE:np-stamp-card> "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml")
  add_test(NAME card-math-source COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tools/test_math_cards.py" $<TARGET_FILE:np-stamp-card>
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml")
  add_test(NAME card-standard-source COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tools/test_standard_cards.py")
  add_test(NAME card-stamp-scratch-hygiene COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tools/test_stamp_card_scratch.py" $<TARGET_FILE:np-stamp-card>
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml"
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
  add_test(NAME card-stamp-rejections COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tools/test_stamp_card.py" $<TARGET_FILE:np-stamp-card>
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml"
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
  add_test(NAME card-teenix-source COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tools/test_teenix_cards.py" $<TARGET_FILE:np-stamp-card>
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml"
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
 endif()
 foreach(program BD01A BD02A BD03A BD04A BD05A BD06A BD07A BD08A BD09A BD10A BD11A BD12A BD13A BD14A BD15A BD16A BD17A BD18A BD19A BD20A BD21A BD22A)
  string(REGEX REPLACE "^([A-Z]+)" "\\1-" card_stem "${program}")
  set(card_ids "${program}")
  if(EXISTS "${business_cards}/${card_stem}-2.xml")
   set(card_ids "${program},${program}-2")
  endif()
  set(business_stamp "${business_cards}/${program}.examples")
  if(EXISTS "${business_cards}/${program}.status.examples")
   # Restamped with the manual SET STATUS (pacs/card-status-audit).
   set(business_stamp "${business_cards}/${program}.status.examples")
  endif()
  np_card_case(card-stamp-business ${program} stamp-${program} COMMAND np-stamp-card
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml"
   "${business_cards}/${program}.listing" "${business_stamp}" -
   "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml")
  foreach(model 67 97)
   np_card_case(card-stamp-business ${program} ${program}-${model} COMMAND np-stamp-card --verify
    "${CMAKE_SOURCE_DIR}/build/stamp-calculators/${model}/${model}.kml"
    "${business_cards}/manifest.xml" "${card_ids}" "${business_cards}/${program}.examples")
  endforeach()
 endforeach()
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/65/65.kml")
 add_test(NAME card-library COMMAND np-card-library-test
  "${CMAKE_SOURCE_DIR}/build/all-calculators/65/65.kml"
  "${CMAKE_SOURCE_DIR}/pacs/cards-hp65-ee1/manifest.xml")
 add_test(NAME card-library-standard COMMAND np-card-library-test
  "${CMAKE_SOURCE_DIR}/build/all-calculators/65/65.kml"
  "${CMAKE_SOURCE_DIR}/pacs/cards-hp65-standard/manifest.xml")
endif()
add_executable(np-layout-test tests/layout_models.c)
target_link_libraries(np-layout-test PRIVATE nonpareil_core)
# The bitmap skins' generated orientation variants (<model>-portrait,
# <model>-landscape) carry state with their stock skin. They are prepared in
# build/all-calculators; the Android copy ships only the adaptive faces since
# 0.16, and each adaptive skin is one skin of two faces.
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-portrait/15c.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv-landscape/41cv.kml")
  # Expected: every portrait/landscape variant the preparation declares
  # (models.json), so a missing variant folder fails. (Not the nui/*.kml
  # count: the 15C-192 and 16C Extended KMLs are firmware of the 15C and 16C
  # now, not prepared models.)
  set(layout_models_json_path "${CMAKE_SOURCE_DIR}/build/all-calculators/models.json")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${layout_models_json_path}")
  file(READ "${layout_models_json_path}" layout_models_json)
  string(JSON layout_models LENGTH "${layout_models_json}" models)
  set(layout_model_count 0)
  math(EXPR layout_last "${layout_models} - 1")
  foreach(layout_i RANGE ${layout_last})
    string(JSON layout_variants ERROR_VARIABLE layout_none LENGTH "${layout_models_json}" models ${layout_i} variants)
    if(layout_none OR layout_variants EQUAL 0)
      continue()
    endif()
    math(EXPR layout_vlast "${layout_variants} - 1")
    foreach(layout_v RANGE ${layout_vlast})
      string(JSON layout_label GET "${layout_models_json}" models ${layout_i} variants ${layout_v} variant)
      if(layout_label STREQUAL "portrait" OR layout_label STREQUAL "landscape")
        math(EXPR layout_model_count "${layout_model_count} + 1")
      endif()
    endforeach()
  endforeach()
  add_test(NAME layout-models COMMAND np-layout-test "${CMAKE_SOURCE_DIR}/build/all-calculators" ${layout_model_count})
endif()
if(WIN32)
 enable_language(RC)
 # The resource compiler embeds these files, but CMake does not scan .rc
 # includes: list them so a regenerated icon (tools/app_icons.py), manifest or
 # printer font always rebuilds into every target using win32.rc.
 set_source_files_properties(native/win32.rc PROPERTIES OBJECT_DEPENDS
   "${CMAKE_SOURCE_DIR}/native/app.ico;${NP_VERSION_DIR}/win32.manifest;${NP_VERSION_DIR}/np_version.h;${CMAKE_SOURCE_DIR}/third_party/hpprinter/HPprinter.ttf;${CMAKE_SOURCE_DIR}/third_party/dejavu/DejaVuSansMono.ttf")
 add_executable(nonpareil WIN32 native/win32.c native/audio_windows.c native/win32.rc)
 target_compile_options(nonpareil PRIVATE -Werror=implicit-function-declaration)
 target_link_libraries(nonpareil PRIVATE nonpareil_core comdlg32 gdi32 user32 winmm comctl32 advapi32 shell32 ole32 oleaut32 uuid)
 target_link_options(nonpareil PRIVATE -static -static-libgcc)
 if(CMAKE_CROSSCOMPILING AND CMAKE_HOST_UNIX)
   find_program(NP_WINE wine NO_CMAKE_FIND_ROOT_PATH)
   if(NP_WINE AND Python3_Interpreter_FOUND)
     np_prepared_test(win32-headless "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-adaptive/15c.kml"
       COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/win32_headless.py"
         "$<TARGET_FILE:nonpareil>" "${CMAKE_SOURCE_DIR}/build/all-calculators")
     set_tests_properties(win32-headless PROPERTIES TIMEOUT 180
       ENVIRONMENT "WINEPREFIX=${CMAKE_CURRENT_BINARY_DIR}/headless-wine;WINEDEBUG=-all")
   else()
     np_no_tool("needs Wine and Python 3" win32-headless)
   endif()
 endif()
 # tests/run_win32_clipboard.ps1 runs tests/win32_clipboard_window.c by hand.
 # It requires a private, noninteractive Windows station with its own clipboard.
 # Opt-in own-HWND GUI acceptance; deliberately not registered with CTest.
 set(card_visual_sources tests/win32_card_visual.c native/win32_cards.h native/card_presentation.c native/card_presentation.h native/card_text.c native/card_text.h native/win32_card_text.h native/card_vector.c native/card_vector.h)
 set(card_visual_hashes "")
 foreach(source IN LISTS card_visual_sources)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/${source}")
  file(SHA256 "${CMAKE_SOURCE_DIR}/${source}" source_hash)
  string(APPEND card_visual_hashes "${source_hash}:")
 endforeach()
 string(SHA256 card_visual_build_id "${card_visual_hashes}")
 add_executable(np-win32-card-visual-test tests/win32_card_visual.c)
 target_compile_definitions(np-win32-card-visual-test PRIVATE NP_CARD_VISUAL_BUILD_ID="${card_visual_build_id}")
 target_link_libraries(np-win32-card-visual-test PRIVATE nonpareil_core comdlg32 gdi32 user32 comctl32)
 target_link_options(np-win32-card-visual-test PRIVATE -static -static-libgcc)
 add_executable(np-win32-card-tray-test tests/win32_card_tray.c)
 target_link_libraries(np-win32-card-tray-test PRIVATE nonpareil_core comdlg32 gdi32 user32 comctl32)
 target_link_options(np-win32-card-tray-test PRIVATE -static -static-libgcc)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/97-adaptive/97.kml")
   add_test(NAME win32-card-tray COMMAND np-win32-card-tray-test
     "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/97-adaptive/97.kml"
     "${CMAKE_SOURCE_DIR}/build/runtime/cards/cards-hp67-97-ee1/manifest.xml")
 endif()
 add_executable(np-win32-card-discovery-test tests/win32_card_discovery.c)
 target_link_libraries(np-win32-card-discovery-test PRIVATE nonpareil_core comdlg32 gdi32 user32 comctl32)
 target_link_options(np-win32-card-discovery-test PRIVATE -static -static-libgcc)
 add_test(NAME win32-card-discovery COMMAND np-win32-card-discovery-test)
 # Windows frontend regressions on an isolated desktop.
 add_executable(np-win32-review-test tests/win32_review.c native/audio_windows.c native/win32.rc)
 target_link_libraries(np-win32-review-test PRIVATE nonpareil_core comdlg32 gdi32 user32 winmm comctl32 advapi32 shell32 ole32 oleaut32 uuid)
 target_link_options(np-win32-review-test PRIVATE -static -static-libgcc)
foreach(review_case close-drafts firmware-draft-80 board-drafts debugger-draft tool-drafts follow-windows startup-responsive menu-start menu-list menu-list-mouse menu-list-slow menu-list-slow-mouse menu-firmware firmware-click firmware-click-mouse firmware-click-right menu-delivery-25 menu-delivery-41cx menu-delivery-75c menu-delivery-97 menu-letters file-menu-41cx compact-97 keymap-15c keymap-25 keymap-41cx keymap-bitmap-35 module-browser module-rom nut-ram-15c-labels realtime-menu recent-calculators tools-15c tools-41cx tools-67 tools-75c doslink-75c reopen-families reopen-last tools-97 view-menu-15c settings-fits-15c windows-fit-67 zoom-menu-15c orientation-lock-25 orientation-lock-15c orientation-memory-25 registers-92 registers-15c-complex rotate-maximized-25 rotate-maximized-15c compact-15c compact-41cx compact-bitmap-35 stack-labels-10 stack-labels-80 register-width-16c register-width-15c register-edit-15c stack-edit-mode-15c matrices-15c timer-55 nut-ram-15c nut-ram-41cx nut-ram-12c nut-ram-16c maximize-proportions program-41 program-95c program-question-41 calculator-question-41 live-registers-25 recent-windows file-names-41 program-load-25 program-restore-25 program-card-67 blank-card read-card-41 program-text program-formats checkpoint paste-repeat console module-resume back-window back-collector modules-choose modules-open wand paper-kept paper-folder-97 paper-question-97 printer-mode-97 printer-mode-41 paper-text-97 paper-text-10 paper-text-41 bitmap-rotate named-variant settings-size blue-print-settings-97 drag-snap-adaptive drag-snap-bitmap turbo-repress paper-wheel overlay-board-41 program-16c program-windows-41 program-windows-65 program-windows-67 program-windows-95c lost-key-25 register-draft-15c state-other-35 state-replaced state-front-25 autosave-files state-dump-41 fresh-start recent-resume state-argument startup-off startup-error defaults close-question-25 change-question-25 running-change-41 close-dont-save-25 close-exit-save-25)
   add_test(NAME win32-review-${review_case} COMMAND $<TARGET_FILE:np-win32-review-test> ${review_case})
   set_tests_properties(win32-review-${review_case} PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
 endforeach()
 set_tests_properties(win32-review-reopen-last PROPERTIES RUN_SERIAL TRUE)   # another case can have the same calculator open
 # Manual window tests on an isolated desktop. Presentation checks Windows
 # side-by-side controls and GDI, and the library test needs a specific
 # program and card collection with its original book counts.
 add_executable(np-win32-presentation-test tests/win32_presentation.c native/audio_windows.c native/win32.rc)
 target_link_libraries(np-win32-presentation-test PRIVATE nonpareil_core comdlg32 gdi32 user32 winmm comctl32 advapi32 shell32 ole32 oleaut32 uuid)
 target_link_options(np-win32-presentation-test PRIVATE -static -static-libgcc)
 add_executable(np-win32-hp41-library-test tests/win32_hp41_library.c native/audio_windows.c native/win32.rc)
 target_link_libraries(np-win32-hp41-library-test PRIVATE nonpareil_core comdlg32 gdi32 user32 winmm comctl32 advapi32 shell32 ole32 oleaut32 uuid)
 target_link_options(np-win32-hp41-library-test PRIVATE -static -static-libgcc)
 # Settings dialog runtime harness (tests/run_win32_settings.ps1). Release gates
 # built it from a hand-copied gcc line until 0.15, which broke when it got
 # OLE picture decoding. Assertions stay on in every build type.
 add_executable(np-win32-settings-test tests/win32_settings_window.c native/audio_windows.c native/win32.rc)
 target_compile_options(np-win32-settings-test PRIVATE -UNDEBUG)
 target_link_libraries(np-win32-settings-test PRIVATE nonpareil_core comdlg32 gdi32 user32 winmm comctl32 advapi32 shell32 ole32 oleaut32 uuid)
 target_link_options(np-win32-settings-test PRIVATE -static -static-libgcc)
endif()
add_executable(np-native-test tests/native.c)
target_link_libraries(np-native-test PRIVATE nonpareil_core)
foreach(model 11c 12c 15c 16c)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/calculators/${model}/${model}.kml")
  add_test(NAME calculator-${model} COMMAND np-native-test "${CMAKE_SOURCE_DIR}/build/calculators/${model}/${model}.kml")
 endif()
endforeach()
if(ANDROID)
 add_library(nonpareil_android SHARED native/android.c native/audio_android.c)
 target_link_libraries(nonpareil_android PRIVATE nonpareil_core jnigraphics log aaudio)
 target_link_options(nonpareil_android PRIVATE -Wl,-z,max-page-size=16384)
endif()
if(EMSCRIPTEN)
 set(CMAKE_EXECUTABLE_SUFFIX ".js")
 # Browser/WASM frontend: same portable core as Win32/Android, exposed
 # through the native/web.c bridge. The JS lives in web/ and is copied
 # beside the build products; serve the build directory over HTTP.
 add_executable(nonpareil_js native/web.c)
 target_link_libraries(nonpareil_js PRIVATE nonpareil_core)
 target_compile_options(nonpareil_js PRIVATE -Werror=return-type)
 target_link_options(nonpareil_js PRIVATE
   "--no-entry"
   "-sMODULARIZE=1"
   "-sEXPORT_NAME=Nonpareil"
   "-sALLOW_MEMORY_GROWTH=1" "-sINITIAL_HEAP=1048576"
   "-sSTACK_SIZE=524288" # ROM card preflight runs two calculator instances through nested loaders.
  "-sEXPORTED_FUNCTIONS=_malloc,_free"
  "-sEXPORTED_RUNTIME_METHODS=UTF8ToString,stringToUTF8,lengthBytesUTF8,FS,HEAPU8,HEAP32"
   "-sENVIRONMENT=web,worker")
 get_filename_component(np_emscripten_dir "${CMAKE_C_COMPILER}" DIRECTORY)
 configure_file("${np_emscripten_dir}/LICENSE"
   "${CMAKE_CURRENT_BINARY_DIR}/emscripten-LICENSE.txt" COPYONLY)
 configure_file("${np_emscripten_dir}/system/lib/libc/musl/COPYRIGHT"
   "${CMAKE_CURRENT_BINARY_DIR}/musl-COPYRIGHT.txt" COPYONLY)
 find_package(Python3 REQUIRED COMPONENTS Interpreter)
 set_property(TARGET nonpareil_js APPEND PROPERTY LINK_DEPENDS
   ${CMAKE_SOURCE_DIR}/cmake/web_checksums.cmake)
 add_custom_command(TARGET nonpareil_js POST_BUILD
   COMMAND ${CMAKE_COMMAND} "-DRUNTIME_DIR=$<TARGET_FILE_DIR:nonpareil_js>"
     -P ${CMAKE_SOURCE_DIR}/cmake/web_checksums.cmake
   COMMENT "Hashing browser glue and WebAssembly" VERBATIM)
 add_custom_target(web_frontend ALL
   COMMAND ${CMAKE_COMMAND} "-DASSETS=${CMAKE_SOURCE_DIR}/build/runtime" "-DWEB=$<TARGET_FILE_DIR:nonpareil_js>"
     -P ${CMAKE_SOURCE_DIR}/cmake/web_assets.cmake
   COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/web $<TARGET_FILE_DIR:nonpareil_js>
   COMMAND ${CMAKE_COMMAND} -E copy ${NP_VERSION_DIR}/version.js $<TARGET_FILE_DIR:nonpareil_js>/version.js
   COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/native/nonpareil.ico $<TARGET_FILE_DIR:nonpareil_js>/favicon.ico
   COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/native/icons/192.png $<TARGET_FILE_DIR:nonpareil_js>/icon-192.png
   COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/native/icons/512.png $<TARGET_FILE_DIR:nonpareil_js>/icon-512.png
   COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/release_notices.py"
     web "$<TARGET_FILE_DIR:nonpareil_js>" --web-build "${CMAKE_CURRENT_BINARY_DIR}"
   COMMAND ${CMAKE_COMMAND} "-DRUNTIME_DIR=$<TARGET_FILE_DIR:nonpareil_js>"
     -P ${CMAKE_SOURCE_DIR}/cmake/web_checksums.cmake
   COMMENT "Copying web frontend and refreshing runtime checksums" VERBATIM)
add_dependencies(web_frontend nonpareil_js)
endif()
add_executable(np-render-benchmark EXCLUDE_FROM_ALL tests/benchmark_render.c)
target_compile_definitions(np-render-benchmark PRIVATE NP_BENCH_CACHE)
target_link_libraries(np-render-benchmark PRIVATE nonpareil_core)
# Host-only targets below: the ROM assembly tools must execute natively,
# and the native test suites run on the host or device, not in the page.
if(NOT EMSCRIPTEN)
# Host tools assemble the upstream ROM sources and validate template hashes.
if(NOT ANDROID)
 set(asm_generated)
 foreach(parser asm asm_cond casm wasm nasm)
  BISON_TARGET(${parser} src/${parser}_y.y ${CMAKE_CURRENT_BINARY_DIR}/${parser}_y.c DEFINES_FILE ${CMAKE_CURRENT_BINARY_DIR}/${parser}_y.h)
  FLEX_TARGET(${parser}Lexer src/${parser}_l.l ${CMAKE_CURRENT_BINARY_DIR}/${parser}_l.c)
  ADD_FLEX_BISON_DEPENDENCY(${parser}Lexer ${parser})
  list(APPEND asm_generated ${BISON_${parser}_OUTPUTS} ${FLEX_${parser}Lexer_OUTPUTS})
 endforeach()
 add_executable(uasm src/asm.c src/symtab.c src/asm_cond.c src/wasm.c src/util.c src/arch.c src/release.c ${asm_generated})
 target_include_directories(uasm PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
 add_executable(np-assembler-symbols-test tests/assembler_symbols.c src/symtab.c src/util.c)
 target_include_directories(np-assembler-symbols-test PRIVATE src)
 add_test(NAME assembler-symbols COMMAND np-assembler-symbols-test)
 add_executable(build_ncd src/build_ncd.c src/sha-256.c src/util.c src/arch.c src/release.c)
 target_include_directories(build_ncd PRIVATE src)
 target_link_libraries(build_ncd PRIVATE LibXml2::LibXml2)
 if(NOT CMAKE_CROSSCOMPILING)
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
   add_test(NAME assembler-memory COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/assembler_memory.py" $<TARGET_FILE:uasm>)
   add_test(NAME build-ncd-metadata COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/build_ncd_metadata.py" $<TARGET_FILE:build_ncd>)
   # The reconstructed HP-95C ROM: no uasm diagnostics, no
   # address written twice (tests/rom_95c.py says why uasm alone is not enough).
   add_test(NAME rom-95c-assembly COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/rom_95c.py" $<TARGET_FILE:uasm>)
   # Its key tables are generated from ncd/95c/95c-steps.tsv.
   add_test(NAME rom-95c-tables-current COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tools/gen_95c_tables.py" --check)
   # The PRGM keycode display table is generated from the same file (phase 4).
   add_test(NAME rom-95c-dtab-current COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tools/gen_95c_dtab.py" --check)
   add_test(NAME rom-95c-ptab-current COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tools/gen_95c_ptab.py" --check)
   add_test(NAME rom-95c-lab-current COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tools/gen_95c_lab.py" --check)
   add_test(NAME rom-95c-b3lib-current COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tools/gen_95c_b3lib.py" --check)
  endif()
 endif()
endif()
add_executable(np-model-test tests/model.c)
target_link_libraries(np-model-test PRIVATE nonpareil_core)

add_executable(np-peripheral-test tests/peripherals.c)
target_link_libraries(np-peripheral-test PRIVATE nonpareil_core)
file(GLOB prepared_models "${CMAKE_SOURCE_DIR}/build/all-calculators/*/*.kml")
# Every prepared face (stock and variants: their KMLs pick their own firmware), one batch per family.
foreach(skin IN LISTS prepared_models)
 get_filename_component(folder "${skin}" DIRECTORY)
 get_filename_component(folder_name "${folder}" NAME)
 np_model_family(family "${folder_name}")
 np_batch(model-${family} ${folder_name} FAIL "illegal opcode|unknown ext flag" COMMAND np-model-test "${skin}")
endforeach()
foreach(model 67 97 19c 91 92)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(card-paper ${model} FAIL "PICK printer buffer overflow" COMMAND np-peripheral-test "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()
add_executable(np-extended-input-test tests/extended_input.c)
target_link_libraries(np-extended-input-test PRIVATE nonpareil_core)
# The 16C Extended is a firmware choice of the 16C (NP_TEST_FIRMWARE: tests/firmware_open.h).
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/16c/16c.kml")
 add_test(NAME input-16c COMMAND np-extended-input-test "${CMAKE_SOURCE_DIR}/build/all-calculators/16c/16c.kml")
 add_test(NAME input-16c-extended COMMAND np-extended-input-test "${CMAKE_SOURCE_DIR}/build/all-calculators/16c/16c.kml")
 set_tests_properties(input-16c-extended PROPERTIES ENVIRONMENT "NP_TEST_FIRMWARE=16c-extended")
 add_test(NAME input-16c-plus COMMAND np-extended-input-test "${CMAKE_SOURCE_DIR}/build/all-calculators/16c/16c.kml")
 set_tests_properties(input-16c-plus PROPERTIES ENVIRONMENT "NP_TEST_FIRMWARE=16c-plus")
endif()
add_executable(np-extended-test tests/extended.c)
target_link_libraries(np-extended-test PRIVATE nonpareil_core)
add_executable(np-module-test tests/modules.c)
target_link_libraries(np-module-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME hp41-module-state COMMAND np-module-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/ncd/41c/82143a.mod")
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/16c/16c.kml")
 add_test(NAME extended-16c-capacity COMMAND np-extended-test "${CMAKE_SOURCE_DIR}/build/all-calculators/16c/16c.kml")
 set_tests_properties(extended-16c-capacity PROPERTIES FAIL_REGULAR_EXPRESSION "illegal opcode" ENVIRONMENT "NP_TEST_FIRMWARE=16c-extended")
endif()
add_executable(np-program-test tests/hp41_program.c)
target_link_libraries(np-program-test PRIVATE nonpareil_core)
add_executable(np-hp41-listing tests/hp41_listing.c)
target_link_libraries(np-hp41-listing PRIVATE nonpareil_core)
add_executable(np-hp41-keyed tests/hp41_keyed.c)
target_link_libraries(np-hp41-keyed PRIVATE nonpareil_core)
add_executable(np-hp41-program-memory-test tests/hp41_program_memory.c)
target_link_libraries(np-hp41-program-memory-test PRIVATE nonpareil_core)
add_executable(np-hp41-duplicate-names-test tests/hp41_duplicate_names.c)
target_link_libraries(np-hp41-duplicate-names-test PRIVATE nonpareil_core)
if(NOT WIN32)  # alarm()
 add_executable(np-raw-fuzz-test tests/raw_fuzz.c)
 target_link_libraries(np-raw-fuzz-test PRIVATE nonpareil_core)
 np_prepared_test(raw-fuzz "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml" COMMAND np-raw-fuzz-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml"
  "--kml15=${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml" --quick --rounds=40)
 set_tests_properties(raw-fuzz PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" TIMEOUT 300)
endif()
# A 41CX's clock, and a Time module's, from the computer's clock, read back
# through the ROM's TIME and DATE, also after changing speed and restoring state.
add_executable(np-hp41-host-clock-test tests/hp41_host_clock.c)
target_link_libraries(np-hp41-host-clock-test PRIVATE nonpareil_core)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
 target_compile_definitions(np-hp41-host-clock-test PRIVATE NP_TEST_HOST_CLOCK)
 target_link_options(np-hp41-host-clock-test PRIVATE -Wl,--wrap=gettimeofday)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 add_test(NAME hp41-host-clock COMMAND np-hp41-host-clock-test
  "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml" "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml"
  "${CMAKE_SOURCE_DIR}/build/all-calculators/modules/TIME.MOD" "${CMAKE_SOURCE_DIR}/build/all-calculators/modules/82143a.mod")
 set_tests_properties(hp41-host-clock PROPERTIES TIMEOUT 300 ENVIRONMENT "TZ=EST5")
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME hp41-raw-execution COMMAND np-program-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 # The read-only Program Memory listing, checked
 # line by line against the ROM's own SST display.
 add_test(NAME hp41-program-memory COMMAND np-hp41-program-memory-test
  "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/tests/fixtures/hp41pm"
  "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml" "${CMAKE_SOURCE_DIR}/build/all-calculators/41c/41c.kml")
 if(Python3_Interpreter_FOUND)
  # The HP-41 RAW compiler (mnemonic listing -> RAW): the real ROM lists the compiled program
  # back as the same mnemonics, and the keyboard entry gives the same bytes.
  add_test(NAME hp41-raw-compile COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_hp41_raw_compile.py"
   $<TARGET_FILE:np-hp41-listing> $<TARGET_FILE:np-hp41-keyed> "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 endif()
endif()
add_executable(np-extended15-test tests/extended15.c)
target_link_libraries(np-extended15-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
 add_test(NAME extended-15c-storage COMMAND np-extended15-test "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
 set_tests_properties(extended-15c-storage PROPERTIES ENVIRONMENT "NP_TEST_FIRMWARE=15c-192")
endif()
add_executable(np-complex-recall15-test tests/complex_recall15.c)
target_link_libraries(np-complex-recall15-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
 add_test(NAME complex-recall-15c COMMAND np-complex-recall15-test "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
endif()
add_executable(np-memory-module-test tests/memory_module.c)
target_link_libraries(np-memory-module-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41c/41c.kml")
 add_test(NAME hp41-memory-modules COMMAND np-memory-module-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41c/41c.kml")
endif()
add_executable(np-audio-test tests/audio.c)
target_link_libraries(np-audio-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME hp41-audio COMMAND np-audio-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
endif()
add_executable(np-hpil-test tests/hpil.c)
target_link_libraries(np-hpil-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME hp41-hpil COMMAND np-hpil-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/roms/41-modules/HPIL.MOD")
 set_tests_properties(hp41-hpil PROPERTIES RUN_SERIAL TRUE FAIL_REGULAR_EXPRESSION "illegal opcode")
endif()
add_executable(np-path-trust-test tests/path_trust.c)
target_include_directories(np-path-trust-test PRIVATE native)
add_test(NAME path-trust COMMAND np-path-trust-test)
add_executable(np-hpil-tcp-test tests/hpil_tcp.c)
target_link_libraries(np-hpil-tcp-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME hp41-hpil-tcp COMMAND np-hpil-tcp-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/roms/41-modules/HPIL.MOD")
 set_tests_properties(hp41-hpil-tcp PROPERTIES RUN_SERIAL TRUE TIMEOUT 10)
endif()

add_executable(np-hpil-virtual-test tests/hpil_virtual.c tests/hpil_ildev.c tests/hpil_disc.c)
target_link_libraries(np-hpil-virtual-test PRIVATE nonpareil_core)
if(WIN32)
 target_link_libraries(np-hpil-virtual-test PRIVATE ws2_32)
endif()
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/hpil-virtual")
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME hp41-hpil-virtual COMMAND np-hpil-virtual-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/roms/41-modules/HPIL.MOD" "${CMAKE_BINARY_DIR}/hpil-virtual" "${CMAKE_SOURCE_DIR}/roms/41-modules/HPIL-DEV.MOD")
 set_tests_properties(hp41-hpil-virtual PROPERTIES RESOURCE_LOCK hpil-host-link TIMEOUT 240)
endif()

add_executable(np-state-test tests/state.c)
target_link_libraries(np-state-test PRIVATE nonpareil_core)
if(NP_PNG_ENCODER AND NOT NP_RAW_IMAGES)
 # the test compresses a state as the original Nonpareil did
 target_include_directories(np-state-test PRIVATE third_party/lodepng)
 target_compile_definitions(np-state-test PRIVATE NP_STATE_GZIP_TEST)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME checked-state-restore COMMAND np-state-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
endif()
add_executable(np-states-1-0-test tests/states_1_0.c)
target_link_libraries(np-states-1-0-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME states-1-0 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_states_1_0.py"
  "$<TARGET_FILE:np-states-1-0-test>" "${CMAKE_SOURCE_DIR}/build/all-calculators" "${CMAKE_SOURCE_DIR}/tests/fixtures/states-1.0.zip")
endif()
add_executable(np-changed-test tests/changed.c)
target_link_libraries(np-changed-test PRIVATE nonpareil_core)
if(WIN32)
 target_link_options(np-changed-test PRIVATE -static -static-libgcc)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME changed-by-use COMMAND np-changed-test "${CMAKE_SOURCE_DIR}/build/runtime"
  "${CMAKE_CURRENT_BINARY_DIR}/changed-by-use.nst")
endif()
add_executable(np-infrared-test tests/infrared.c)
target_link_libraries(np-infrared-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME hp41-infrared COMMAND np-infrared-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/roms/41-modules/IR-PRINT.MOD")
 set_tests_properties(hp41-infrared PROPERTIES RUN_SERIAL TRUE TIMEOUT 20)
endif()
add_executable(np-lod-test tests/lod.c)
target_link_libraries(np-lod-test PRIVATE nonpareil_core)
foreach(model 41c 41cv 41cx)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(hp41-checks lod-${model} COMMAND np-lod-test "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()

add_executable(np-module-placement-test tests/module_placement.c)
target_link_libraries(np-module-placement-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME module-placement COMMAND np-module-placement-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
endif()

add_executable(np-timer-test tests/timer.c)
target_link_libraries(np-timer-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 add_test(NAME timer-continuity COMMAND np-timer-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 set_tests_properties(timer-continuity PROPERTIES RUN_SERIAL TRUE)
endif()

add_executable(np-debugger-test tests/debugger.c)
target_link_libraries(np-debugger-test PRIVATE nonpareil_core)
foreach(skin IN LISTS prepared_models)
 get_filename_component(folder "${skin}" DIRECTORY)
 get_filename_component(folder_name "${folder}" NAME)
 np_model_family(family "${folder_name}")
 # Capricorn has its own debugger test (hp75-debug).
 if(family STREQUAL "hp75")
  continue()
 endif()
 np_batch(debugger-${family} ${folder_name} FAIL "illegal opcode|unknown ext flag" COMMAND np-debugger-test "${skin}")
endforeach()

# Disassembly and mnemonic-dialect tests.
add_executable(np-mnemonics-test tests/mnemonics.c)
target_link_libraries(np-mnemonics-test PRIVATE nonpareil_core)
foreach(model 35 25 55 65 67 10c 11c 12c 15c 16c 41c 41cv 41cx)   # 35-early: a firmware of the 35 now
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(debugger-checks mnemonics-${model} COMMAND np-mnemonics-test "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()

# The reconstructed HP-95C, phase 2 behaviour (tests/hp95c.c).
add_executable(np-hp95c-test tests/hp95c.c)
target_link_libraries(np-hp95c-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/95c-adaptive/95c.kml")
 add_test(NAME hp95c-phase2 COMMAND np-hp95c-test "${CMAKE_SOURCE_DIR}/build/all-calculators/95c-adaptive/95c.kml")
 set_tests_properties(hp95c-phase2 PROPERTIES FAIL_REGULAR_EXPRESSION "illegal opcode;unknown ext flag")
endif()
# Phase 4: PRINT A (the printer, bank 3): all 256 mnemonics, decoded from the paper.
add_executable(np-hp95c-print-test tests/hp95c_print.c)
target_link_libraries(np-hp95c-print-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/95c-adaptive/95c.kml")
 add_test(NAME hp95c-print COMMAND np-hp95c-print-test "${CMAKE_SOURCE_DIR}/build/all-calculators/95c-adaptive/95c.kml"
    "${CMAKE_SOURCE_DIR}/ncd/95c/95c-steps.tsv"
    "${CMAKE_SOURCE_DIR}/pacs/programs-95c/hp95c-applications/05 Complex Operations.txt")
 set_tests_properties(hp95c-print PROPERTIES FAIL_REGULAR_EXPRESSION "illegal opcode;unknown ext flag" TIMEOUT 1500)
endif()
# Every sample printout of the OH, decoded from the paper (tests/hp95c_oh.c).
add_executable(np-hp95c-oh-test tests/hp95c_oh.c)
target_link_libraries(np-hp95c-oh-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/95c-adaptive/95c.kml")
 add_test(NAME hp95c-oh COMMAND np-hp95c-oh-test
  "${CMAKE_SOURCE_DIR}/build/all-calculators/95c-adaptive/95c.kml" "${CMAKE_SOURCE_DIR}/tests/hp95c_oh_cases.txt")
 add_test(NAME hp95c-handbook-display COMMAND np-hp95c-oh-test "${CMAKE_SOURCE_DIR}/build/all-calculators/95c-adaptive/95c.kml"
    --display "${CMAKE_SOURCE_DIR}/tests/hp95c_handbook_display.txt")
 if(Python3_Interpreter_FOUND)
  np_release_batch(hp95c-handbook matrix FAIL "illegal opcode|unknown ext flag" COMMAND "${Python3_EXECUTABLE}"
     "${CMAKE_SOURCE_DIR}/tests/hp95c_handbook_matrix.py"
     $<TARGET_FILE:np-hp95c-oh-test> "${CMAKE_SOURCE_DIR}/build/all-calculators/95c-adaptive/95c.kml")
 endif()
 set_tests_properties(hp95c-oh hp95c-handbook-display PROPERTIES FAIL_REGULAR_EXPRESSION "illegal opcode;unknown ext flag" TIMEOUT 1500)
endif()
# Phase 4: the PRGM-mode keycode display of all 256 steps (bank 2; generated ncd/95c/95c-dtab.asm).
add_executable(np-hp95c-display-test tests/hp95c_display.c)
target_link_libraries(np-hp95c-display-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/95c-adaptive/95c.kml")
 add_test(NAME hp95c-display COMMAND np-hp95c-display-test "${CMAKE_SOURCE_DIR}/build/all-calculators/95c-adaptive/95c.kml" "${CMAKE_SOURCE_DIR}/ncd/95c/95c-steps.tsv")
 set_tests_properties(hp95c-display PROPERTIES FAIL_REGULAR_EXPRESSION "illegal opcode;unknown ext flag")
endif()
add_executable(np-hp65-test tests/hp65.c)
target_link_libraries(np-hp65-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/65/65.kml")
 add_test(NAME hp65-program COMMAND np-hp65-test "${CMAKE_SOURCE_DIR}/build/all-calculators/65/65.kml")
 set_tests_properties(hp65-program PROPERTIES FAIL_REGULAR_EXPRESSION "illegal opcode;unknown ext flag")
endif()

add_executable(np-hp65-rom-audit tools/hp65_rom_audit.c)
target_link_libraries(np-hp65-rom-audit PRIVATE nonpareil_core)
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING AND NOT EMSCRIPTEN)
 add_test(NAME hp65-card-verdicts COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tools/hp65_card_verdicts.py")
endif()
add_executable(np-hp65-translate-test tests/hp65_translate.c)
target_link_libraries(np-hp65-translate-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/65/65.kml" AND
   EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/67/67.kml" AND
   EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/97/97.kml")
 add_test(NAME hp65-translate COMMAND np-hp65-translate-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators/65/65.kml"
   "${CMAKE_SOURCE_DIR}/build/all-calculators/67/67.kml"
   "${CMAKE_SOURCE_DIR}/build/all-calculators/97/97.kml"
   "${CMAKE_SOURCE_DIR}/pacs/cards-hp65-ee1/EE1-04A.prog"
   "${CMAKE_SOURCE_DIR}/pacs/cards-hp65-navigation/NAV1-21A.prog"
   "${CMAKE_SOURCE_DIR}/pacs/cards-hp65-math1/Math1-37A.prog")
endif()

add_executable(np-card-slot-test tests/card_slot.c)
target_link_libraries(np-card-slot-test PRIVATE nonpareil_core)
foreach(model 65 67 97)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  set(collection cards-hp67-97-standard)
  set(card SD12A-2)
  if(model STREQUAL "65")
   set(collection cards-hp65-aviation)
   set(card AV1-01A)
  endif()
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/card-slot-${model}")
  add_test(NAME card-slot-${model} COMMAND np-card-slot-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml"
   "${CMAKE_SOURCE_DIR}/build/cards/${collection}/manifest.xml" "${card}" "${CMAKE_SOURCE_DIR}/build/cards")
  set_tests_properties(card-slot-${model} PROPERTIES WORKING_DIRECTORY
   "${CMAKE_CURRENT_BINARY_DIR}/card-slot-${model}" LABELS cards)
 endif()
endforeach()
if(Python3_Interpreter_FOUND)
 np_batch(model-classic import-65 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_hp65_import.py")
endif()
if(UNIX AND Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
 np_batch(hp41-checks timer-driver COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_v41_timer_driver.py")
 np_batch(hp41-checks wand-constants COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_wand_constants.py")
endif()

add_executable(np-hp65-card-test tests/hp65_card.c)
target_link_libraries(np-hp65-card-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/65/65.kml")
 add_test(NAME hp65-card COMMAND np-hp65-card-test "${CMAKE_SOURCE_DIR}/build/all-calculators/65/65.kml" "${CMAKE_SOURCE_DIR}/doc/package/doc/hp65-cards.md")
 set_tests_properties(hp65-card PROPERTIES FAIL_REGULAR_EXPRESSION "illegal opcode;unknown ext flag")
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/11c/11c.kml")
 add_test(NAME hp65-card-refusal COMMAND np-hp65-card-test "${CMAKE_SOURCE_DIR}/build/all-calculators/11c/11c.kml")
endif()

add_executable(np-held-key-state-test tests/held_key_state.c)
target_link_libraries(np-held-key-state-test PRIVATE nonpareil_core)
if(WIN32)
 target_link_options(np-held-key-state-test PRIVATE -static -static-libgcc)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/75c-adaptive/75c.kml")
 add_test(NAME held-key-state COMMAND np-held-key-state-test "${CMAKE_SOURCE_DIR}/build/runtime"
   "${CMAKE_CURRENT_BINARY_DIR}/held-key-state.nst")
endif()

add_executable(np-display-value-test tests/display_value.c)
target_link_libraries(np-display-value-test PRIVATE nonpareil_core)
add_test(NAME display-value-parser COMMAND np-display-value-test)
add_executable(np-display-text-mirror-test tests/display_text_mirror.c)
target_link_libraries(np-display-text-mirror-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
 add_test(NAME display-text-mirror COMMAND np-display-text-mirror-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/12c/12c.kml")
 add_test(NAME display-value-locale-12c COMMAND np-display-value-test "${CMAKE_SOURCE_DIR}/build/all-calculators/12c/12c.kml" --locale)
endif()
add_executable(np-paste-open-entry-test tests/paste_open_entry.c)
target_link_libraries(np-paste-open-entry-test PRIVATE nonpareil_core m)
add_executable(np-paste-exact-test tests/paste_exact.c)
target_link_libraries(np-paste-exact-test PRIVATE nonpareil_core m)
file(GLOB value_fixtures "${CMAKE_SOURCE_DIR}/build/all-calculators/*/*.kml")
foreach(value_fixture ${value_fixtures})
 get_filename_component(value_model "${value_fixture}" NAME_WE)
 get_filename_component(value_directory "${value_fixture}" DIRECTORY)
 get_filename_component(value_directory "${value_directory}" NAME)
 # One face for each model; the HP-10 and the HP-95C have only their Default one.
 if(value_directory STREQUAL "95c-adaptive")
  np_model_family(family "${value_model}")
  np_batch(paste-exact-${family} ${value_model} COMMAND np-paste-exact-test "${value_fixture}")
 endif()
 if(NOT value_model STREQUAL value_directory AND NOT value_directory STREQUAL "10-adaptive")
  continue()
 endif()
 np_model_family(family "${value_model}")
 if(NOT value_model MATCHES "^(10|75c)$")   # the HP-10 has no Paste, the HP-75C pastes text
  np_batch(paste-open-entry-${family} ${value_model} COMMAND np-paste-open-entry-test "${value_fixture}")
  np_batch(paste-exact-${family} ${value_model} COMMAND np-paste-exact-test "${value_fixture}")
 endif()
 # Entry checks also assert the pre-entry numeric display. HP-41 ALPHA
 # starts from a different keyboard state, so it keeps a separate smoke case.
 if(value_model MATCHES "^(01|10|16c.*|41c|41cv|41cx)$")
  np_batch(display-value-${family} smoke-${value_model} COMMAND np-display-value-test "${value_fixture}" --display-smoke)
 endif()
 if(value_model MATCHES "^(22|37e|38c|38e|70|80|92)$")
  np_batch(display-value-${family} financial-${value_model} COMMAND np-display-value-test "${value_fixture}" "1234.56")
 endif()
 if(value_model MATCHES "^41(c|cv|cx)$")
  np_batch(display-value-${family} entry-${value_model} COMMAND np-display-value-test "${value_fixture}")
 elseif(NOT value_model MATCHES "^(01|10|16c.*)$")
  if(value_model MATCHES "^(10c|19c|22|37e|38c|38e|70|80|92)$")
   set(value_input "-1.25")
  else()
   set(value_input "-1.25E-3")
  endif()
  np_batch(display-value-${family} entry-${value_model} COMMAND np-display-value-test "${value_fixture}" "${value_input}")
 endif()
endforeach()
if(NP_PNG_ENCODER AND NOT NP_RAW_IMAGES)
 # The vector cards: one side painted to PNG (gallery and tests).
 add_executable(np-card-vector-band-test tests/card_vector_band.c)
target_link_libraries(np-card-vector-band-test PRIVATE nonpareil_core m)
target_include_directories(np-card-vector-band-test PRIVATE native)
add_test(NAME card-vector-band COMMAND np-card-vector-band-test "${CMAKE_SOURCE_DIR}/pacs/card-vector/cards-hp67-97-standard.cards" SD12A SD12A-2)
add_test(NAME card-vector-band-heat-exchangers COMMAND np-card-vector-band-test
  "${CMAKE_SOURCE_DIR}/pacs/card-vector/cards-hp67-97-me1.cards" ME1-23A2 ME1-23A2-2 opposed-titles)
foreach(model 67 97)
  add_test(NAME card-vector-band-manual-${model} COMMAND np-card-vector-band-test
    "${CMAKE_SOURCE_DIR}/pacs/card-vector/cards-hp${model}-standard.cards" STD12-1 STD12-2)
endforeach()
add_executable(np-card-vector-render tests/card_vector_render.c)
 target_link_libraries(np-card-vector-render PRIVATE nonpareil_core m)
 target_include_directories(np-card-vector-render PRIVATE native third_party/lodepng)
 if(Python3_Interpreter_FOUND)
  # Each drawn card measured against its scan's card-art anchors (labels where the
  # card prints them, ID, title, contrast), with a planted violation.
  set(np_scan_command "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_card_vector.py"
   "$<TARGET_FILE:np-card-vector-render>")
  add_test(NAME card-vector-scans COMMAND ${np_scan_command} --sample)
  # Every HP-67/97 side's pac: and card: (the code its white squares print) match its pac.
  add_test(NAME card-vector-codes COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/card_vector.py" codes)
  np_release_batch(card-corpus vector-scans COMMAND ${np_scan_command} --remaining)
  # The Aviation Pac's printed asterisk, whole beside key A's
  # label (the manual's initialize reminder), not the old mark a row above it.
  add_test(NAME card-vector-star COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_card_star.py"
   "$<TARGET_FILE:np-card-vector-render>")
  set_tests_properties(card-vector-star PROPERTIES SKIP_RETURN_CODE 77)
  # The HP-65/67/97 cards' HP logo is his
  # card emblem (U+E000 in the cards' font, and the badge as drawn), with planted mutations.
  add_test(NAME card-vector-logo COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_card_logo.py"
   "$<TARGET_FILE:np-card-vector-render>")
 endif()
 add_executable(np-paper-png-test tests/paper_png.c)
 target_link_libraries(np-paper-png-test PRIVATE nonpareil_core)
 target_include_directories(np-paper-png-test PRIVATE third_party/lodepng)
 add_test(NAME paper-png-synthetic COMMAND np-paper-png-test)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/97/97.kml")
  add_test(NAME paper-png-97 COMMAND np-paper-png-test "${CMAKE_SOURCE_DIR}/build/all-calculators/97/97.kml")
 endif()
endif()
add_executable(np-make-icon tools/make_icon.c)
target_link_libraries(np-make-icon PRIVATE nonpareil_core)
target_include_directories(np-make-icon PRIVATE third_party/lodepng)
add_executable(np-icon-raster-test tests/icon_raster.c)
target_link_libraries(np-icon-raster-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/35/35.kml")
 add_test(NAME icon-raster COMMAND np-icon-raster-test
  "${CMAKE_SOURCE_DIR}/build/all-calculators/35/35.kml" "${CMAKE_SOURCE_DIR}/native/nonpareil.ico")
else()
 add_test(NAME icon-raster COMMAND np-icon-raster-test)
endif()
add_executable(np-control-at-test tests/control_at.c)
target_link_libraries(np-control-at-test PRIVATE nonpareil_core)
if(MSVC)
 target_compile_options(np-control-at-test PRIVATE /UNDEBUG)
else()
 target_compile_options(np-control-at-test PRIVATE -UNDEBUG)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/35/35.kml" AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/10-adaptive/10.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-adaptive/15c.kml")
 add_test(NAME control-at COMMAND np-control-at-test "${CMAKE_SOURCE_DIR}/build/all-calculators/35/35.kml"
  "${CMAKE_SOURCE_DIR}/build/all-calculators/10-adaptive/10.kml" "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-adaptive/15c.kml")
else()
add_test(NAME control-at COMMAND np-control-at-test)
 set_tests_properties(control-at PROPERTIES SKIP_RETURN_CODE 77)
endif()
add_executable(np-hp45-stopwatch-test tests/hp45_stopwatch.c)
target_link_libraries(np-hp45-stopwatch-test PRIVATE nonpareil_core m)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/45/45.kml")
  add_test(NAME hp45-stopwatch COMMAND np-hp45-stopwatch-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
add_executable(np-hp55-timer-test tests/hp55_timer.c)
target_link_libraries(np-hp55-timer-test PRIVATE nonpareil_core m)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/55/55.kml")
  add_test(NAME hp55-timer COMMAND np-hp55-timer-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
add_executable(np-classic-rollover-test tests/classic_rollover.c)
target_link_libraries(np-classic-rollover-test PRIVATE nonpareil_core m)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/35/35.kml" AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/65/65.kml")
  add_test(NAME classic-rollover COMMAND np-classic-rollover-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
# Three quick keys reach the calculator, taps and typing rollover, one model per family.
add_executable(np-fast-keys-test tests/fast_keys.c)
target_link_libraries(np-fast-keys-test PRIVATE nonpareil_core m)
add_test(NAME headless-names COMMAND ${Python3_EXECUTABLE} -I "${CMAKE_SOURCE_DIR}/tests/headless_names.py")
add_executable(np-headless-test tests/headless.c)
target_link_libraries(np-headless-test PRIVATE nonpareil_core m)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
  add_test(NAME fast-keys COMMAND np-fast-keys-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx-adaptive/41cx.kml" OR
   EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
  add_test(NAME headless COMMAND np-headless-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
add_executable(np-aspect-sizing-test tests/aspect_sizing.c)
target_include_directories(np-aspect-sizing-test PRIVATE native)
if(NOT WIN32)
 target_link_libraries(np-aspect-sizing-test PRIVATE m)
endif()
add_test(NAME aspect-sizing COMMAND np-aspect-sizing-test)
# Where the Back Label window opens (native/back_window.h).
add_executable(np-back-window-test tests/back_window.c)
target_include_directories(np-back-window-test PRIVATE native)
if(NOT WIN32)
 target_link_libraries(np-back-window-test PRIVATE m)
endif()
add_test(NAME back-window COMMAND np-back-window-test)
add_executable(np-paper-text-test tests/paper_text.c)
target_link_libraries(np-paper-text-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/97/97.kml" AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/19c/19c.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/10-adaptive/10.kml" AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/91/91.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/92/92.kml" AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/95c-adaptive/95c.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" AND EXISTS "${CMAKE_SOURCE_DIR}/ncd/41c/82143a.mod")
 add_test(NAME paper-text COMMAND np-paper-text-test
  "${CMAKE_SOURCE_DIR}/build/all-calculators/97/97.kml" "${CMAKE_SOURCE_DIR}/build/all-calculators/19c/19c.kml"
  "${CMAKE_SOURCE_DIR}/build/all-calculators/10-adaptive/10.kml" "${CMAKE_SOURCE_DIR}/build/all-calculators/91/91.kml"
  "${CMAKE_SOURCE_DIR}/build/all-calculators/92/92.kml" "${CMAKE_SOURCE_DIR}/build/all-calculators/95c-adaptive/95c.kml"
  "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/ncd/41c/82143a.mod")
endif()
# Printer paper as plain text: the ROMs' known printouts (tests/fixtures/paper-text)
# and the documented character tables (doc/native/printer-text.md).
add_executable(np-paper-export-test tests/paper_export.c)
target_link_libraries(np-paper-export-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/97/97.kml" AND EXISTS "${CMAKE_SOURCE_DIR}/ncd/41c/82143a.mod")
 add_test(NAME paper-export COMMAND np-paper-export-test check "${CMAKE_SOURCE_DIR}/build/all-calculators"
  "${CMAKE_SOURCE_DIR}/ncd/41c/82143a.mod" "${CMAKE_SOURCE_DIR}/tests/fixtures/paper-text" "${CMAKE_SOURCE_DIR}/doc/native/printer-text.md"
  "${CMAKE_SOURCE_DIR}/pacs/manual-transcription/hp97-printer-glyphs.txt")
endif()
add_executable(np-known-resume-test tests/known_resume.c)
target_link_libraries(np-known-resume-test PRIVATE nonpareil_core)
add_test(NAME known-resume COMMAND np-known-resume-test)
# The host scan fixture stages an adaptive-only tree using POSIX symlinks.
if(UNIX AND NOT EMSCRIPTEN)
 add_executable(np-known-scan-test tests/known_scan.c)
 target_link_libraries(np-known-scan-test PRIVATE nonpareil_core)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-adaptive/15c.kml")
  add_test(NAME known-scan COMMAND np-known-scan-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
 endif()
endif()
add_executable(np-menu-separators-test tests/menu_separators.c)
target_include_directories(np-menu-separators-test PRIVATE native)
add_test(NAME menu-separators COMMAND np-menu-separators-test)
add_executable(np-win32-ctrl-copy-test tests/win32_ctrl_copy.c)
target_link_libraries(np-win32-ctrl-copy-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 add_test(NAME win32-ctrl-copy COMMAND np-win32-ctrl-copy-test
  "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml" "${CMAKE_SOURCE_DIR}/tests/fixtures/win32-copy-cases.txt")
endif()
# The Android emulator gate must run the same shared cases.
if(Python3_EXECUTABLE AND EXISTS "${CMAKE_SOURCE_DIR}/tests/android/KeysCopyGateTest.java")
 add_test(NAME ctrl-copy-shared-cases COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_ctrl_copy_cases.py")
 add_test(NAME pac-library-name COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_pac_library_name.py")
add_test(NAME pac-text-spacing COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_pac_text_spacing.py")
# 150 (b1e04e86): reads the prepared models.json, so it is registered only when that is prepared (a tier-0 clean checkout failed it).
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/models.json")
 add_test(NAME menu-names COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_menu_names.py" "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
endif()
add_executable(np-win32-paste-policy-test tests/win32_paste_policy.c)
target_link_libraries(np-win32-paste-policy-test PRIVATE nonpareil_core)
foreach(model 35 67 97 41cv 15c 12c 19c)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(win32-paste policy-${model} COMMAND np-win32-paste-policy-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()
add_executable(np-paste-special-models-test tests/paste_special_models.c)
target_link_libraries(np-paste-special-models-test PRIVATE nonpareil_core)
if(WIN32)
 target_link_options(np-paste-special-models-test PRIVATE -static -static-libgcc)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/runtime/calculators/16c/16c-extended.ncd")
 add_test(NAME paste-special-models COMMAND np-paste-special-models-test "${CMAKE_SOURCE_DIR}/build/runtime")
endif()
add_executable(np-win32-paste-timing-test tests/win32_paste_timing.c)
target_link_libraries(np-win32-paste-timing-test PRIVATE nonpareil_core)
foreach(model 35 65 67 97 19c 41cv 15c 12c)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(win32-paste timing-${model} COMMAND np-win32-paste-timing-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()
add_executable(np-display-text-test tests/display_text.c)
target_link_libraries(np-display-text-test PRIVATE nonpareil_core)
add_test(NAME display-text-decoder COMMAND np-display-text-test)
foreach(model 41c 41cv 41cx)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(hp41-checks display-text-${model} COMMAND np-display-text-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()

# Verify the generated Voyager DM Style font and every pixel in its source sheets.
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
 execute_process(COMMAND "${Python3_EXECUTABLE}" -c "from PIL import Image"
  RESULT_VARIABLE np_dm_pillow OUTPUT_QUIET ERROR_QUIET)
 if(np_dm_pillow STREQUAL "0")
  add_test(NAME dm-font-table COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tools/dm_font.py" --check)
 else()
  message(STATUS "Pillow unavailable: dm-font-table test is disabled")
 endif()
endif()

# The generated names of the Voyagers' program steps follow their legend tables and
# the keycodes each ROM stores.
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
 add_test(NAME dm-steps-table COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_SOURCE_DIR}/tools/dm_steps.py" --check)
endif()

# The error conditions of the Voyagers come from their back labels (the HP-12C's from
# its handbook), shortened to the width of the DM Style upper line.
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
 add_test(NAME dm-errors-table COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_SOURCE_DIR}/tools/dm_errors.py" --check)
endif()

if(NOT CMAKE_CROSSCOMPILING)
 add_executable(np-dm-display-test tests/dm_display.c)
 target_link_libraries(np-dm-display-test PRIVATE nonpareil_core)
 add_test(NAME dm-display COMMAND np-dm-display-test "${CMAKE_SOURCE_DIR}/tests/dm-style")

 add_executable(np-user-registers-test tests/user_registers.c)
 target_link_libraries(np-user-registers-test PRIVATE nonpareil_core)
 add_executable(np-paused-x-test tests/paused_x.c)
 target_link_libraries(np-paused-x-test PRIVATE nonpareil_core)
 add_executable(np-memory-division-test tests/memory_division.c)
 target_link_libraries(np-memory-division-test PRIVATE nonpareil_core)
 add_executable(np-register-set-test tests/register_set.c)
 target_link_libraries(np-register-set-test PRIVATE nonpareil_core)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/95c-adaptive/95c.kml")
  add_test(NAME user-registers-rom COMMAND np-user-registers-test "${CMAKE_SOURCE_DIR}/build/runtime/faceplates")
  add_test(NAME stack-x-while-paused COMMAND np-paused-x-test "${CMAKE_SOURCE_DIR}/build/runtime/faceplates")
  add_test(NAME memory-division COMMAND np-memory-division-test "${CMAKE_SOURCE_DIR}/build/runtime/faceplates")
  add_test(NAME register-set COMMAND np-register-set-test "${CMAKE_SOURCE_DIR}/build/runtime/faceplates")
 endif()

 add_executable(np-mode-switch-test tests/mode_switch.c)
 target_link_libraries(np-mode-switch-test PRIVATE nonpareil_core)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/19c-adaptive/19c.kml" AND
    EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/19c/19c.kml")
  add_test(NAME mode-switch COMMAND np-mode-switch-test "${CMAKE_SOURCE_DIR}/build/runtime/faceplates"
   "${CMAKE_SOURCE_DIR}/build/all-calculators/19c/19c.kml")
 endif()

 add_executable(np-dm41-test tests/dm41.c)
 target_link_libraries(np-dm41-test PRIVATE nonpareil_core)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx-dmstyle/41cx.kml" AND
    EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
  add_test(NAME dm41-lines COMMAND np-dm41-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx-dmstyle/41cx.kml"
    "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml" "${CMAKE_SOURCE_DIR}/ncd/41c/82143a.mod")
 endif()
 add_executable(np-stack-y-test tests/stack_y.c)
 target_link_libraries(np-stack-y-test PRIVATE nonpareil_core)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/10c/10c.kml"
    AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/11c/11c.kml"
    AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/12c/12c.kml"
    AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml"
    AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/16c/16c.kml")
  add_test(NAME dm-stack-y COMMAND np-stack-y-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
 endif()

 add_executable(np-dm-steps-test tests/dm_steps.c)
 target_link_libraries(np-dm-steps-test PRIVATE nonpareil_core)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/16c-dmstyle/16c.kml")
  set(dm_steps_driver)
  if(Python3_Interpreter_FOUND)
   set(dm_steps_driver "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/dm_step_pixels.py")
  endif()
  add_test(NAME dm-steps COMMAND ${dm_steps_driver} $<TARGET_FILE:np-dm-steps-test> "${CMAKE_SOURCE_DIR}/build/all-calculators"
   "${CMAKE_SOURCE_DIR}/tests/dm-style")
 endif()

 add_executable(np-dm-errors-test tests/dm_errors.c)
 target_link_libraries(np-dm-errors-test PRIVATE nonpareil_core)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/16c-dmstyle/16c.kml")
  add_test(NAME dm-errors COMMAND np-dm-errors-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
 endif()

 add_executable(np-dm-skin-test tests/dm_skin.c)
 target_link_libraries(np-dm-skin-test PRIVATE nonpareil_core)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-dmstyle/15c.kml")
  add_test(NAME face-voyager-dm-style COMMAND np-dm-skin-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
 endif()

 add_executable(np-dm-annunciators-test tests/dm_annunciators.c)
 target_link_libraries(np-dm-annunciators-test PRIVATE nonpareil_core)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-dmstyle/15c.kml")
  add_test(NAME dm-annunciators COMMAND np-dm-annunciators-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
 endif()

endif()

add_executable(np-trace-test tests/trace.c)
target_link_libraries(np-trace-test PRIVATE nonpareil_core)
foreach(model 01 35 25 41cv 65)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  add_test(NAME trace-${model} COMMAND np-trace-test "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  set_tests_properties(trace-${model} PROPERTIES RUN_SERIAL TRUE)
 endif()
endforeach()

add_executable(np-breakpoint-test tests/breakpoint.c)
target_link_libraries(np-breakpoint-test PRIVATE nonpareil_core)
foreach(model 35 25 67 41cv 41cx)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(debugger-checks breakpoints-${model} COMMAND np-breakpoint-test "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()

add_executable(np-debug-flow-test tests/debug_flow.c)
target_link_libraries(np-debug-flow-test PRIVATE nonpareil_core)
foreach(model 35 25 97 15c 41cx 01)
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
    np_batch(debugger-checks flow-${model} COMMAND np-debug-flow-test "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  endif()
endforeach()

add_executable(np-program-flow-test tests/program_debugger_flow.c)
target_link_libraries(np-program-flow-test PRIVATE nonpareil_core)
add_executable(np-step-through-test tests/program_step_through.c)
target_link_libraries(np-step-through-test PRIVATE nonpareil_core)
add_executable(np-program-debugger-test tests/program_debugger.c)
target_link_libraries(np-program-debugger-test PRIVATE nonpareil_core)
function(np_add_program_debugger model dir)
  set(kml "${CMAKE_SOURCE_DIR}/build/all-calculators/${dir}/${model}.kml")
  if(EXISTS "${kml}")
    if(model MATCHES "^41")
      np_batch(program-debugger flow-${model} COMMAND np-program-flow-test "${kml}" "${CMAKE_SOURCE_DIR}/build/all-calculators/modules/MATH.MOD")
    elseif(model MATCHES "^(65|67|97|19c|29c|33c|33e|34c|95c|11c|15c|16c)$")
      np_batch(program-debugger flow-${model} COMMAND np-program-flow-test "${kml}")
    endif()
    np_batch(program-debugger ${model} COMMAND np-program-debugger-test "${kml}")
    if(NOT model STREQUAL "41cv")
      np_batch(program-step-through ${model} COMMAND np-step-through-test "${CMAKE_SOURCE_DIR}/build/all-calculators" ${model})
    endif()
  endif()
endfunction()
foreach(model 25 25c 55 65 67 97 19c 29c 33e 33c 34c 38e 38c 41c 41cv 41cx 10c 11c 12c 15c 16c)
  np_add_program_debugger(${model} ${model})
endforeach()
np_add_program_debugger(95c 95c-adaptive)

function(np_add_program_firmware model firmware)
  set(dir "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}")
  if(EXISTS "${dir}/${model}.kml" AND EXISTS "${dir}/${firmware}.ncd")
    np_batch(program-debugger ${firmware} COMMAND np-program-debugger-test "${dir}/${model}.kml" "${firmware}")
    np_batch(program-step-through ${firmware} COMMAND np-step-through-test "${CMAKE_SOURCE_DIR}/build/all-calculators" ${model} ${firmware})
  endif()
endfunction()
np_add_program_firmware(12c 12c-improved)
np_add_program_firmware(15c 15c-ce)
np_add_program_firmware(15c 15c-192)
np_add_program_firmware(16c 16c-plus)
np_add_program_firmware(16c 16c-extended)

add_executable(np-debug-user-step-test tests/debug_user_steps.c)
target_link_libraries(np-debug-user-step-test PRIVATE nonpareil_core)
foreach(model 25 25c 67 97 15c 41c 41cv 41cx)
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
    np_batch(debugger-checks user-step-${model} COMMAND np-debug-user-step-test "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  endif()
endforeach()
foreach(firmware 15c-ce 15c-192)
  set(dir "${CMAKE_SOURCE_DIR}/build/all-calculators/15c${NP_TEST_MODEL_SUFFIX}")
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/${firmware}.ncd")
    np_batch(debugger-checks user-step-${firmware} COMMAND np-debug-user-step-test "${dir}/15c.kml" "${firmware}")
  endif()
endforeach()

add_executable(np-memory-edit-test tests/memory_edit.c)
target_link_libraries(np-memory-edit-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 add_test(NAME memory-edit-41cx COMMAND np-memory-edit-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 set_tests_properties(memory-edit-41cx PROPERTIES TIMEOUT 60)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
 add_test(NAME memory-edit-unsupported COMMAND np-memory-edit-test "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
 set_tests_properties(memory-edit-unsupported PROPERTIES TIMEOUT 60)
endif()

add_executable(np-nut-ram-test tests/nut_ram.c)
target_link_libraries(np-nut-ram-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/41cx-adaptive/41cx.kml")
 add_test(NAME nut-ram COMMAND np-nut-ram-test "${CMAKE_SOURCE_DIR}/build/runtime/faceplates"
          "${CMAKE_SOURCE_DIR}/roms/41-modules/HEPAX.MOD")
 set_tests_properties(nut-ram PROPERTIES TIMEOUT 120)
endif()

add_executable(np-module-info-test tests/module_info.c)
target_link_libraries(np-module-info-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME module-info COMMAND np-module-info-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/roms/41-modules/HPIL.MOD")
 set_tests_properties(module-info PROPERTIES TIMEOUT 60)
endif()

add_executable(np-dump-test tests/hp41_dump.c)
target_link_libraries(np-dump-test PRIVATE nonpareil_core)
foreach(model 41c 41cv 41cx 15c)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(debugger-checks dump-${model} COMMAND np-dump-test "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()

add_executable(np-thermal-udp-test tests/thermal_udp.c)
target_link_libraries(np-thermal-udp-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME thermal-printer-udp COMMAND np-thermal-udp-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/ncd/41c/82143a.mod")
 set_tests_properties(thermal-printer-udp PROPERTIES RUN_SERIAL TRUE TIMEOUT 60)
endif()

add_executable(np-hpil-serial-test tests/hpil_serial.c)
target_link_libraries(np-hpil-serial-test PRIVATE nonpareil_core)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
 target_compile_definitions(np-hpil-serial-test PRIVATE NP_SERIAL_TEST_IO)
 target_link_options(np-hpil-serial-test PRIVATE -Wl,--wrap=write -Wl,--wrap=clock_gettime)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME hp41-hpil-serial COMMAND np-hpil-serial-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/roms/41-modules/HPIL.MOD")
 set_tests_properties(hp41-hpil-serial PROPERTIES RESOURCE_LOCK hpil-host-link TIMEOUT 60)
endif()

add_executable(np-thermal-serial-test tests/thermal_serial.c)
target_link_libraries(np-thermal-serial-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME thermal-printer-serial COMMAND np-thermal-serial-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/ncd/41c/82143a.mod")
 set_tests_properties(thermal-printer-serial PROPERTIES RUN_SERIAL TRUE TIMEOUT 60)
endif()

# The Woodstock ROM bank 2 (arch_variant 64; hp95c-spec D28), on a bare ACT.
add_executable(np-woodstock-bank2-test tests/woodstock_bank2.c)
target_link_libraries(np-woodstock-bank2-test PRIVATE nonpareil_core)
add_test(NAME woodstock-bank2 COMMAND np-woodstock-bank2-test)
# Without the variant, opcode 01510 is still reported as the illegal opcode it always was.
set_tests_properties(woodstock-bank2 PROPERTIES PASS_REGULAR_EXPRESSION "illegal opcode 1510 at 02000")
# The second overlay, bank 3 (hp95c-spec D36), on a bare ACT.
add_executable(np-woodstock-bank3-test tests/woodstock_bank3.c)
target_link_libraries(np-woodstock-bank3-test PRIVATE nonpareil_core)
add_test(NAME woodstock-bank3 COMMAND np-woodstock-bank3-test)
set_tests_properties(woodstock-bank3 PROPERTIES PASS_REGULAR_EXPRESSION "illegal opcode 0200 at 02000")
add_executable(np-ncd-errors-test tests/ncd_errors.c)
target_link_libraries(np-ncd-errors-test PRIVATE nonpareil_core)
# Needs the prepared 15C (prepare_models.py); unguarded it failed on clean checkouts.
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
 add_test(NAME ncd-errors COMMAND np-ncd-errors-test "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
endif()
add_executable(np-kml-commands-test tests/kml_commands.c)
target_link_libraries(np-kml-commands-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
 add_test(NAME kml-commands COMMAND np-kml-commands-test "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
endif()

if(NOT NP_RAW_IMAGES)
 add_executable(np-skin-preflight-test tests/skin_preflight.c)
 target_link_libraries(np-skin-preflight-test PRIVATE nonpareil_core)
 add_test(NAME skin-preflight COMMAND np-skin-preflight-test)
endif()

add_executable(np-module-corpus-test tests/module_corpus.c)
target_link_libraries(np-module-corpus-test PRIVATE nonpareil_core)

add_executable(np-module-persistence-test tests/module_persistence.c)
target_link_libraries(np-module-persistence-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME module-title-timer-persistence COMMAND np-module-persistence-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 set_tests_properties(module-title-timer-persistence PROPERTIES RUN_SERIAL TRUE)
endif()

add_executable(np-state-writer-test tests/state_writer.c)
target_link_libraries(np-state-writer-test PRIVATE nonpareil_core)
if(APPLE)
 add_library(np-state-writer-hooks SHARED tests/state_writer_hooks.c)
 target_include_directories(np-state-writer-hooks PRIVATE tests)
 target_include_directories(np-state-writer-test PRIVATE tests)
 target_link_libraries(np-state-writer-test PRIVATE np-state-writer-hooks)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR ANDROID)
 target_compile_definitions(np-state-writer-test PRIVATE NP_WRITER_IO_TEST)
 target_link_options(np-state-writer-test PRIVATE -Wl,--wrap=fwrite -Wl,--wrap=fflush -Wl,--wrap=fsync -Wl,--wrap=fclose -Wl,--wrap=rename)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME streaming-state-writer COMMAND np-state-writer-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
endif()

add_executable(np-hepax-rambox-interop tests/hepax_rambox_interop.c)
target_link_libraries(np-hepax-rambox-interop PRIVATE nonpareil_core)

add_executable(np-hepax-rambox-test tests/hepax_rambox.c)
target_link_libraries(np-hepax-rambox-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME hepax-rambox COMMAND np-hepax-rambox-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
endif()

add_executable(np-rambox-test tests/rambox.c)
target_link_libraries(np-rambox-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME rambox COMMAND np-rambox-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
endif()

# Opt-in actual V41 reference roundtrip harness (not a default CTest).
add_executable(np-rambox-interop tests/rambox_interop.c)
target_link_libraries(np-rambox-interop PRIVATE nonpareil_core)

add_executable(np-cricket-test tests/cricket.c)
target_link_libraries(np-cricket-test PRIVATE nonpareil_core)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/hp01-model/01.ncd ${CMAKE_BINARY_DIR}/hp01-model/01p.ncd
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/hp01-model
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/import_hp01.py
          ${CMAKE_SOURCE_DIR}/roms/hp01/HP01.obj
          ${CMAKE_SOURCE_DIR}/roms/hp01/HP01p.obj
          --output ${CMAKE_BINARY_DIR}/hp01-model/01.ncd
  COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/import_hp01.py
          ${CMAKE_SOURCE_DIR}/roms/hp01/HP01.obj
          ${CMAKE_SOURCE_DIR}/roms/hp01/HP01p.obj --patent
          --output ${CMAKE_BINARY_DIR}/hp01-model/01p.ncd
  DEPENDS tools/import_hp01.py roms/hp01/HP01.obj roms/hp01/HP01p.obj)
add_custom_target(hp01-models DEPENDS ${CMAKE_BINARY_DIR}/hp01-model/01.ncd ${CMAKE_BINARY_DIR}/hp01-model/01p.ncd)
add_test(NAME cricket-release
  COMMAND np-cricket-test ${CMAKE_BINARY_DIR}/hp01-model/01.ncd)
set_tests_properties(cricket-release PROPERTIES
  DEPENDS hp01-models RUN_SERIAL TRUE TIMEOUT 120)
add_test(NAME cricket-patent
  COMMAND np-cricket-test ${CMAKE_BINARY_DIR}/hp01-model/01p.ncd)
set_tests_properties(cricket-patent PROPERTIES
  DEPENDS hp01-models RUN_SERIAL TRUE TIMEOUT 120)

add_executable(np-cricket-hardware-test tests/cricket_hardware.c)
target_link_libraries(np-cricket-hardware-test PRIVATE nonpareil_core)

add_dependencies(np-cricket-test hp01-models)
# OFF/ON power switches move only by a slide.
add_executable(np-power-switch-test tests/power_switch.c)
target_link_libraries(np-power-switch-test PRIVATE nonpareil_core)
target_compile_options(np-power-switch-test PRIVATE -UNDEBUG)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/35/35.kml")
  add_test(NAME power-switch-slide COMMAND np-power-switch-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
add_executable(np-hp25c-test tests/hp25c.c)
target_link_libraries(np-hp25c-test PRIVATE nonpareil_core)
foreach(model 25 25c)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  add_test(NAME continuous-memory-${model} COMMAND np-hp25c-test "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()

add_executable(np-pick-state-test tests/pick_state.c)
target_link_libraries(np-pick-state-test PRIVATE nonpareil_core)
foreach(model 19c 91 92 97)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(card-paper pick-state-${model} COMMAND np-pick-state-test "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()

add_executable(np-kml-errors-test tests/kml_errors.c)
target_link_libraries(np-kml-errors-test PRIVATE nonpareil_core)
add_test(NAME kml-errors COMMAND np-kml-errors-test)
set_tests_properties(kml-errors PROPERTIES TIMEOUT 30)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT NP_RAW_IMAGES
   AND EXISTS "${CMAKE_SOURCE_DIR}/tools/data/photo-faceplates-blobs.json")
  add_executable(np-photo-faceplate-test tests/photo_faceplate.c)
  target_link_libraries(np-photo-faceplate-test PRIVATE nonpareil_core)
  target_include_directories(np-photo-faceplate-test PRIVATE third_party/lodepng)
  target_link_options(np-photo-faceplate-test PRIVATE -Wl,--wrap=sim_key)
  if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME photo-provenance COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/release_stamp.py"
             run photo-provenance -- "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_photo_provenance.py")
    set_tests_properties(photo-provenance PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  endif()
endif()

add_executable(np-layout-render-test tests/layout_render.c)
target_link_libraries(np-layout-render-test PRIVATE nonpareil_core)
# The prepared tree the automatic refresh keeps current (tools/prepare_all.py)
# and the prepared-assets fixture checks. It used to be the Android assets copy,
# which nothing refreshed: a stale copy hid a broken HP-35 landscape layout.
# (A new cache name, so existing build directories do not keep the old path.)
set(NP_LAYOUT_ASSETS "${CMAKE_SOURCE_DIR}/build/all-calculators" CACHE PATH "Prepared canonical and opposite-orientation layouts to compare")
set(NP_LAYOUT_ASSET_ROOT "${NP_LAYOUT_ASSETS}")
file(GLOB_RECURSE layout_render_catalog "${CMAKE_SOURCE_DIR}/nui/*.kml")
# The 15C Max, 16C Extended, 35-early and 45-early stock skins are not
# prepared (firmware of their models, not models: the Q2 and the early 35 and 45).
list(FILTER layout_render_catalog EXCLUDE REGEX "/(15c-192|16c-extended|35-early|45-early)\\.kml$")
# An adaptive-only model (the reconstructed HP-95C) has a stock KML with no
# background image and so no stock layout (tools/prepare_models.py, the same
# test as tools/layouts.py GLOBAL_IMAGE).
foreach(skin IN LISTS layout_render_catalog)
 file(STRINGS "${skin}" skin_image REGEX "^[ \t]*image[ \t]+\"[^\"]+\"")
 if(NOT skin_image)
  list(REMOVE_ITEM layout_render_catalog "${skin}")
 endif()
endforeach()
list(LENGTH layout_render_catalog layout_render_expected)
if(EXISTS "${NP_LAYOUT_ASSET_ROOT}/15c/15c.kml")
 add_test(NAME layout-render COMMAND np-layout-render-test "${NP_LAYOUT_ASSET_ROOT}" "${layout_render_expected}")
 set_tests_properties(layout-render PROPERTIES TIMEOUT 180 FAIL_REGULAR_EXPRESSION "illegal opcode;PICK key buffer overflow;PICK printer buffer overflow")
endif()

add_executable(np-skin-switch-test tests/skin_switch.c)
target_link_libraries(np-skin-switch-test PRIVATE nonpareil_core)
if(EXISTS "${NP_LAYOUT_ASSET_ROOT}/41cv-landscape/41cv.kml" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/roms/41-modules/HPIL.MOD")
 add_test(NAME skin-switch COMMAND np-skin-switch-test
  "${NP_LAYOUT_ASSET_ROOT}/41cv/41cv.kml"
  "${NP_LAYOUT_ASSET_ROOT}/41cv-landscape/41cv.kml"
  "${NP_LAYOUT_ASSET_ROOT}/15c/15c.kml"
  "${CMAKE_CURRENT_SOURCE_DIR}/roms/41-modules/HPIL.MOD")
endif()

add_executable(np-hp10-test tests/hp10.c)
target_link_libraries(np-hp10-test PRIVATE nonpareil_core)
add_executable(np-hp10-manual-test tests/hp10_manual.c)
target_link_libraries(np-hp10-manual-test PRIVATE nonpareil_core)
set(hp10_skin "${CMAKE_SOURCE_DIR}/build/all-calculators/10-adaptive/10.kml")
if(NOT EXISTS "${hp10_skin}")
 set(hp10_skin "${CMAKE_BINARY_DIR}/all-calculators/10-adaptive/10.kml")
endif()
if(EXISTS "${hp10_skin}")
 add_test(NAME hp10-runtime COMMAND np-hp10-test "${hp10_skin}")
 add_test(NAME hp10-manual COMMAND np-hp10-manual-test "${hp10_skin}" "${CMAKE_SOURCE_DIR}/tests/hp10-manual.tsv")
 add_test(NAME hp10-state COMMAND np-state-test "${hp10_skin}")
 set_tests_properties(hp10-runtime hp10-manual hp10-state PROPERTIES
  FAIL_REGULAR_EXPRESSION "illegal opcode;unknown ext flag;invalid set p")
endif()

add_executable(np-keymap-test tests/keymap.c)
target_link_libraries(np-keymap-test PRIVATE nonpareil_core)
add_test(NAME keymap-tables COMMAND np-keymap-test "${CMAKE_SOURCE_DIR}/nui")
add_test(NAME keymap-generated COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/keymap.py" --check)
add_executable(np-hp19c-display-test tests/hp19c_display.c)
target_link_libraries(np-hp19c-display-test PRIVATE nonpareil_core)
foreach(face 19c 19c-adaptive)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${face}/19c.kml")
  add_test(NAME hp19c-display-${face} COMMAND np-hp19c-display-test "${CMAKE_SOURCE_DIR}/build/all-calculators/${face}/19c.kml")
 endif()
endforeach()
add_executable(np-keymap-selftest tests/keymap_selftest.c)
target_link_libraries(np-keymap-selftest PRIVATE nonpareil_core)
foreach(model 15c 11c)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  add_test(NAME keymap-selftest-${model} COMMAND np-keymap-selftest "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()
add_test(NAME back-art-generated COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/back_art.py check)
add_executable(np-hp16c-back-label-test tests/hp16c_back_label.c)
target_link_libraries(np-hp16c-back-label-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/calculators/16c/16c.kml")
  add_test(NAME hp16c-back-label COMMAND np-hp16c-back-label-test "${CMAKE_SOURCE_DIR}/build/calculators")
endif()
add_executable(np-hp12c-back-label-test tests/hp12c_back_label.c)
target_link_libraries(np-hp12c-back-label-test PRIVATE nonpareil_core m)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/calculators/12c/12c.kml")
  add_test(NAME hp12c-back-label COMMAND np-hp12c-back-label-test "${CMAKE_SOURCE_DIR}/build/calculators")
endif()
add_executable(np-panamatik-test tests/panamatik.c)
target_link_libraries(np-panamatik-test PRIVATE nonpareil_core)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
 target_compile_definitions(np-panamatik-test PRIVATE NP_TEST_HOST_CLOCK)
 target_link_options(np-panamatik-test PRIVATE -Wl,--wrap=time -Wl,--wrap=clock_gettime)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/25-adaptive/25.kml")
 # The default sample as three parts, each running every third section.
 # The release run adds other models, guises, library checks and sleep intervals.
 foreach(np_part 0 1 2)
  math(EXPR np_part_no "${np_part} + 1")
  add_test(NAME panamatik-lp-${np_part_no} COMMAND np-panamatik-test "${CMAKE_SOURCE_DIR}/build/runtime/faceplates"
   "${CMAKE_CURRENT_BINARY_DIR}/panamatik-roundtrip-${np_part_no}.nst" --sample --part ${np_part}/3)
  set_tests_properties(panamatik-lp-${np_part_no} PROPERTIES TIMEOUT 900 ENVIRONMENT "TZ=EST5")
 endforeach()
 np_release_batch(panamatik-lp remaining COMMAND np-panamatik-test "${CMAKE_SOURCE_DIR}/build/runtime/faceplates"
  "${CMAKE_CURRENT_BINARY_DIR}/panamatik-roundtrip-release.nst" --remaining)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/programs/library.xml")
  add_test(NAME panamatik-active-program-tools COMMAND np-panamatik-test
    "${CMAKE_SOURCE_DIR}/build/runtime/faceplates" --tools "${CMAKE_SOURCE_DIR}/build/programs/library.xml"
    "${CMAKE_SOURCE_DIR}/pacs" sample)
  set_tests_properties(panamatik-active-program-tools PROPERTIES LABELS "programs" TIMEOUT 120)
 endif()
endif()
add_executable(np-firmware-test tests/firmware.c)
target_link_libraries(np-firmware-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c-ce.ncd")
 add_test(NAME voyager-firmware COMMAND np-firmware-test "${CMAKE_SOURCE_DIR}/build/all-calculators"
  "${CMAKE_SOURCE_DIR}/pacs/programs-hpcalc/hp15c-partial-fractions/01 Partial Fraction Expansion.txt")
endif()
add_executable(np-voyager-plus-test tests/voyager_plus.c)
target_link_libraries(np-voyager-plus-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/16c/16c-plus.ncd")
 add_test(NAME voyager-16c-plus COMMAND np-voyager-plus-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
 set_tests_properties(voyager-16c-plus PROPERTIES TIMEOUT 600)
endif()
add_executable(np-voyager-12c-improved-test tests/voyager_12c_improved.c)
target_link_libraries(np-voyager-12c-improved-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/12c/12c-improved.ncd")
 add_test(NAME voyager-12c-improved COMMAND np-voyager-12c-improved-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
 set_tests_properties(voyager-12c-improved PROPERTIES TIMEOUT 600)
endif()
add_executable(np-voyager-selftest-test tests/voyager_selftest.c)
target_link_libraries(np-voyager-selftest-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
 add_test(NAME voyager-selftest COMMAND np-voyager-selftest-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
add_executable(np-pgf-tool tests/pgf_tool.c)
target_link_libraries(np-pgf-tool PRIVATE nonpareil_core)
add_executable(np-program-loader-test tests/program_loader.c)
target_link_libraries(np-program-loader-test PRIVATE nonpareil_core)
add_executable(np-realtime-speed-test tests/realtime_speed.c)
target_link_libraries(np-realtime-speed-test PRIVATE nonpareil_core)
if(NOT CMAKE_CROSSCOMPILING)
 add_executable(np-program-library-review tests/program_library_review.c)
 target_link_libraries(np-program-library-review PRIVATE nonpareil_core)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
  foreach(probe editor-tail hp55-goto listing-hash printer-size failed-load-clear failed-load-top
         guard-digits guard-nop guard-exit flag-two double-point heat-exchanger card-mode-67 card-mode-97
         user-mode)
   np_batch(program-review ${probe} COMMAND "${CMAKE_COMMAND}" -E chdir "${CMAKE_SOURCE_DIR}"
    $<TARGET_FILE:np-program-library-review> ${probe})
  endforeach()
 endif()
endif()
add_executable(np-program-library-test tests/program_library.c)
target_link_libraries(np-program-library-test PRIVATE nonpareil_core)
# the HP-75 worked examples (pacs/programs-ul-75/<book>/<program>.script) are not staged
target_compile_definitions(np-program-library-test PRIVATE NP_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
if(NOT CMAKE_CROSSCOMPILING AND NOT EMSCRIPTEN)
 add_executable(np-program-listing-audit EXCLUDE_FROM_ALL tools/program_listing_audit.c)
 target_include_directories(np-program-listing-audit PRIVATE tests)
 target_link_libraries(np-program-listing-audit PRIVATE nonpareil_core)
 add_executable(np-program-listing-convert EXCLUDE_FROM_ALL tools/program_listing_convert.c)
 target_link_libraries(np-program-listing-convert PRIVATE nonpareil_core)
endif()
add_executable(np-program-formats-test tests/program_formats.c)
target_link_libraries(np-program-formats-test PRIVATE nonpareil_core)
add_test(NAME program-formats COMMAND np-program-formats-test)
add_test(NAME program-formats-jrpn-16c COMMAND np-program-formats-test --jrpn "${CMAKE_SOURCE_DIR}/tests/jrpn-16c-towers.txt")
add_test(NAME program-formats-pasted COMMAND np-program-formats-test --pasted
  "${CMAKE_SOURCE_DIR}/pacs/programs-hpcalc/hp15c-aviation/source/Aviation_HP15C_Listing.lst"
  "${CMAKE_SOURCE_DIR}/pacs/programs-hpcalc/hp15c-aviation/source/Break_HP15C_Listing.lst")
if(Python3_Interpreter_FOUND)
  np_prepared_test(program-formats-library "${CMAKE_SOURCE_DIR}/build/programs/library.xml" COMMAND np-program-formats-test
    "${CMAKE_SOURCE_DIR}/build/programs/library.xml")
  set_tests_properties(program-formats-library PROPERTIES LABELS "programs")
endif()
add_executable(np-program-memory-test tests/program_memory.c)
target_link_libraries(np-program-memory-test PRIVATE nonpareil_core)
if(NOT CMAKE_CROSSCOMPILING AND Python3_Interpreter_FOUND)
 add_test(NAME lite-card-pack COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/tests/test_lite_card_pack.py")
 add_executable(np-lite-library-test lite/check_library.c)
 target_link_libraries(np-lite-library-test PRIVATE nonpareil_core)
 set(lite_library_calculators "${CMAKE_SOURCE_DIR}/build/all-calculators")
 if(EXISTS "${lite_library_calculators}/19c/19c.kml")
  add_test(NAME lite-program-library
   COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_library.py"
    "$<TARGET_FILE:np-lite-library-test>" "${lite_library_calculators}")
  set_tests_properties(lite-program-library PROPERTIES LABELS programs TIMEOUT 30)
  if(NP_RELEASE_TESTS)
   add_test(NAME lite-program-library-release
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_library.py"
     "$<TARGET_FILE:np-lite-library-test>" "${lite_library_calculators}" --release)
   set_tests_properties(lite-program-library-release PROPERTIES LABELS "programs;release" TIMEOUT 600)
  endif()
 endif()
endif()
add_executable(np-program-mnemonic-catalog-test tests/program_mnemonic_catalog.c)
target_link_libraries(np-program-mnemonic-catalog-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
 add_test(NAME program-mnemonic-catalog COMMAND np-program-mnemonic-catalog-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
else()
 add_test(NAME program-mnemonic-catalog COMMAND np-program-mnemonic-catalog-test)
endif()
if(Python3_Interpreter_FOUND AND TARGET np-hp6797-keycodes
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/19c/19c.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/29c/29c.kml")
 add_test(NAME hp19c29c-keycodes COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/hp6797_keycodes.py" check
  $<TARGET_FILE:np-hp6797-keycodes> "${CMAKE_SOURCE_DIR}/build/all-calculators/19c/19c.kml"
  "${CMAKE_SOURCE_DIR}/build/all-calculators/29c/29c.kml" --pair 19c-29c)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/25/25.kml")
 add_test(NAME program-memory COMMAND np-program-memory-test "${CMAKE_SOURCE_DIR}/build/all-calculators" "${CMAKE_SOURCE_DIR}/pacs")
endif()
if(NOT CMAKE_CROSSCOMPILING)
 add_executable(np-program-pair-audit tools/program_pair_audit.c)
 target_link_libraries(np-program-pair-audit PRIVATE nonpareil_core)
 add_executable(np-program-command-xref tools/program_command_xref.c)
 target_link_libraries(np-program-command-xref PRIVATE nonpareil_core)
 # Every eighth command/model translation pair by default, every pair at release.
 np_batch(program-command-parity sample COMMAND np-program-command-xref --verify-sample)
 np_release_batch(program-command-parity every COMMAND np-program-command-xref --verify)
 if(Python3_Interpreter_FOUND)
  add_test(NAME program-command-xref COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_program_command_xref.py"
    $<TARGET_FILE:np-program-command-xref>
    "${CMAKE_SOURCE_DIR}/doc/native/program-command-cross-reference.tsv")
 endif()
endif()
add_executable(np-step-coverage tests/step_coverage.c)
target_link_libraries(np-step-coverage PRIVATE nonpareil_core)
add_executable(np-program-library-memory-test tests/program_library_memory.c)
target_link_libraries(np-program-library-memory-test PRIVATE nonpareil_core)
if(Python3_Interpreter_FOUND)
 # Run the manifest and refusal checks on one staged copy. ROM tests only
 # read the prepared library, so CTest can schedule them independently.
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/29c/29c.kml")
  add_test(NAME program-library COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_program_library.py"
   "$<TARGET_FILE:np-program-library-test>" "${CMAKE_SOURCE_DIR}/build/all-calculators" --catalog-only)
  set_tests_properties(program-library PROPERTIES FIXTURES_SETUP program-library-catalog)
  # Shards are one-based. After the sample (index 0 mod 32) take odd
  # indices, then 2 mod 4, 4 mod 8 and so on. Each load runs once.
  # The HP-75 stream includes BASIC, plot replay and LEX in the sample.
  set(np_rom_args "${CMAKE_SOURCE_DIR}/build/all-calculators" "${CMAKE_SOURCE_DIR}/build/programs/library.xml")
  np_batch(program-library-rom sample FIXTURE program-library-catalog
   COMMAND np-program-library-test ${np_rom_args} --rom-shard 1 32)
  # The release run takes the two smallest shards (1/16 and 1/32 of the loads, besides the sample's 1/32): the
  # corpus changes rarely and tools/release_stamp.py skips the sweep when nothing it reads has changed.
  foreach(total 16 32)
   math(EXPR shard "1 + ${total} / 2")
   np_release_batch(program-library-rom shard-${shard}-of-${total} FIXTURE program-library-catalog
    COMMAND np-program-library-test ${np_rom_args} --rom-shard ${shard} ${total})
  endforeach()
 else()
  add_test(NAME program-library COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_program_library.py")
 endif()
 set_tests_properties(program-library PROPERTIES LABELS "programs")
# The HP-41 Program Library fits books to the memory the 41 has (a 41C with 0-4 82106A modules, 41CV, 41CX):
# the rule against the emulated calculator's own room, every program's verdict, and the "why nothing" line.
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41c/41c.kml" AND EXISTS "${CMAKE_SOURCE_DIR}/build/programs/library.xml")
 add_test(NAME program-library-41-memory COMMAND np-program-library-memory-test
  "${CMAKE_SOURCE_DIR}/build/all-calculators" "${CMAKE_SOURCE_DIR}/build/programs/library.xml")
 set_tests_properties(program-library-41-memory PROPERTIES TIMEOUT 300 LABELS "programs")
endif()
# Two HP-41 programs with one global label (the real firmware's rule, the library's replace).
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41c/41c.kml" AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/programs/library.xml")
 add_test(NAME hp41-duplicate-names COMMAND np-hp41-duplicate-names-test
  "${CMAKE_SOURCE_DIR}/build/all-calculators" "${CMAKE_SOURCE_DIR}/build/programs/library.xml")
 set_tests_properties(hp41-duplicate-names PROPERTIES TIMEOUT 300 LABELS "programs")
endif()
# Key, verify and run the Voyager books once. The same readback builds the
# pointer map and the same example supplies step coverage (157).
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/12c/12c.kml")
 set(voyager_root "${CMAKE_SOURCE_DIR}/pacs/programs-voyager")
 file(GLOB voyager_sources LIST_DIRECTORIES false "${voyager_root}/*/*.txt")
 # Keep the original six paths even if a whole book goes missing.
 set(voyager_books "")
 foreach(required hp11c-solutions hp12c-leasing hp12c-realestate hp12c-solutions hp15c-applications hp16c-ieee)
  list(APPEND voyager_books "${voyager_root}/${required}")
 endforeach()
 foreach(listing IN LISTS voyager_sources)
  get_filename_component(book "${listing}" DIRECTORY)
  list(APPEND voyager_books "${book}")
 endforeach()
 list(REMOVE_DUPLICATES voyager_books)
 add_test(NAME step-coverage-voyager COMMAND np-step-coverage "${CMAKE_SOURCE_DIR}/build/all-calculators"
  ${voyager_books} -o "${CMAKE_BINARY_DIR}/uncovered-steps.md")
 set_tests_properties(step-coverage-voyager PROPERTIES TIMEOUT 600 LABELS "programs")
endif()
# The HP-95C Applications and HP-55 books (225/226; pacs/programs-95c, pacs/programs-hp55):
# each book folder with a listing is a test like the Voyager books'.
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/55/55.kml")
 file(GLOB nine5_books LIST_DIRECTORIES true "${CMAKE_SOURCE_DIR}/pacs/programs-95c/*")
 foreach(book ${nine5_books})
  if(IS_DIRECTORY "${book}")
   get_filename_component(book_name "${book}" NAME)
   np_batch(program-books 95c-${book_name} COMMAND np-program-loader-test "${CMAKE_SOURCE_DIR}/build/all-calculators" --listings "${book}")
  endif()
 endforeach()
 file(GLOB hp55_books LIST_DIRECTORIES true "${CMAKE_SOURCE_DIR}/pacs/programs-hp55/*")
 foreach(book ${hp55_books})
  if(IS_DIRECTORY "${book}")
   get_filename_component(book_name "${book}" NAME)
   np_batch(program-books hp55-${book_name} COMMAND np-program-loader-test "${CMAKE_SOURCE_DIR}/build/all-calculators" --listings "${book}")
  endif()
 endforeach()
endif()
# Community programs from the HP Calculator Archive (pacs/programs-hpcalc):
# every shipped book's listings key in and verify, and their scripts give the guides'
# examples (or the independent maths each script cites); each listing keyed in
# reproduces its author's memory image register for register.
# The 15C-192 listings run on the 15C with its Max firmware (the retired
# 15c-192 model, opened through tests/firmware_open.h).
if(TARGET np-program-loader-test AND TARGET np-pgf-tool AND Python3_Interpreter_FOUND
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/12c/12c.kml")
 set(hpcalc "${CMAKE_SOURCE_DIR}/pacs/programs-hpcalc")
 np_batch(program-books hpcalc-examples COMMAND np-program-loader-test "${CMAKE_SOURCE_DIR}/build/all-calculators" --listings
  "${hpcalc}/hp12c-black-scholes" "${hpcalc}/hp15c-finance" "${hpcalc}/hp15c-aviation" "${hpcalc}/hp15c-stopwatch"
  "${hpcalc}/hp15c-dsp-windows" "${hpcalc}/hp15c-audio-eq" "${hpcalc}/hp15c-partial-fractions")
 foreach(pair
   "hp12c-black-scholes/01 Black-Scholes.txt|hp12c-black-scholes/source/Black&Scholes.hp12"
   "hp15c-finance/verification/01 Finance Pac-image.txt|hp15c-finance/source/FinancePac"
   "hp15c-stopwatch/01 Stopwatch and Countdown Timer.txt|hp15c-stopwatch/source/stopwatch_countdown_timer.mem"
   "hp15c-dsp-windows/01 Windowing Functions.txt|hp15c-dsp-windows/source/dsp_windows.mem"
   "hp15c-dsp-windows/02 Windowing Functions smaller.txt|hp15c-dsp-windows/source/dsp_windows_smaller.mem"
   "hp15c-audio-eq/01 Audio EQ Cookbook.txt|hp15c-audio-eq/source/audio_eq_cookbook.mem"
   "hp15c-partial-fractions/01 Partial Fraction Expansion.txt|hp15c-partial-fractions/source/pf.mem")
  string(REPLACE "|" ";" parts "${pair}")
  list(GET parts 0 listing)
  list(GET parts 1 image)
  get_filename_component(name "${image}" NAME)
  string(MAKE_C_IDENTIFIER "${name}" case)
  np_batch(program-books hpcalc-image-${case} COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/hpcalc_programs.py"
   --tools "$<TARGET_FILE_DIR:np-pgf-tool>" --calculators "${CMAKE_SOURCE_DIR}/build/all-calculators"
   verify "${hpcalc}/${listing}" "${hpcalc}/${image}")
 endforeach()
 endif()
endif()
# HP-67/97 Users' Library Solutions books: each book's listings load
# and verify on both models and its worked examples pass (tools/ul_6797.py check
# --verify, which also requires the committed twins to be current). Slow: the
# examples run the programs in real emulated time.
if(Python3_Interpreter_FOUND AND TARGET np-program-loader-test
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/67/67.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/97/97.kml")
 file(GLOB ul6797_books LIST_DIRECTORIES true RELATIVE "${CMAKE_SOURCE_DIR}/pacs/programs-ul-6797"
      "${CMAKE_SOURCE_DIR}/pacs/programs-ul-6797/*")
 set(np_ul6797_default teststat aero)
 set(np_ul6797_release taxes cogo control games pmbonds optics)
 foreach(book IN LISTS ul6797_books)
  if(IS_DIRECTORY "${CMAKE_SOURCE_DIR}/pacs/programs-ul-6797/${book}")
   # Eight of the 43 books: the two of the default run and, in the release run, six more (a book of each kind of
   # program: statistics, navigation, finance, geometry, engineering, science); tools/release_stamp.py skips even
   # those while the files are unchanged.
   if(book IN_LIST np_ul6797_default)
    np_batch(programs-ul6797 ${book} COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/ul_6797.py"
     check ${book} --verify --build "${CMAKE_BINARY_DIR}")
   elseif(book IN_LIST np_ul6797_release)
    np_release_batch(programs-ul6797 ${book} COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/ul_6797.py"
     check ${book} --verify --build "${CMAKE_BINARY_DIR}")
   endif()
  endif()
 endforeach()
endif()
# The HP-67/97 Users' Library Solutions books as card collections (#125): pacs/cards-hp67-97-ul-<book> are
# current with the books' listings and scripts, each card records the form's SET STATUS; the second test reads every
# card back into a fresh HP-97 and HP-67 and runs its examples (np-stamp-card --verify). The second is slow.
if(Python3_Interpreter_FOUND AND TARGET np-stamp-card
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/stamp-calculators/67/67.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml")
 add_test(NAME ul-pacs-current COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/ul_pacs.py" check)
 set_tests_properties(ul-pacs-current PROPERTIES TIMEOUT 600)
 # Every fourth book (a fixed sample of the sorted list: the three calculators' worth of kinds are spread
 # through it); tools/release_stamp.py skips the corpus while its files are unchanged.
 set(ul_pacs_dirs)
 foreach(book IN LISTS ul6797_books)
  if(IS_DIRECTORY "${CMAKE_SOURCE_DIR}/pacs/programs-ul-6797/${book}")
   list(APPEND ul_pacs_dirs ${book})
  endif()
 endforeach()
 np_every_nth(ul_pacs_sample 4 ${ul_pacs_dirs})
 np_release_batch(program-corpora ul-pacs-cards COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/ul_pacs.py" verify --jobs 2
  --stamp "$<TARGET_FILE:np-stamp-card>" ${ul_pacs_sample})
endif()
# The 18 HP-41 application pacs' worked examples: every script under
# pacs/pacs-hp41-applications/<pac> runs on an emulated 41 with the pac module plugged in. One
# grouped test; a failure names the pac and the script. Slow: real emulated time.
if(Python3_Interpreter_FOUND AND TARGET np-program-loader-test
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 file(GLOB hp41_pac_dirs LIST_DIRECTORIES true RELATIVE "${CMAKE_SOURCE_DIR}/pacs/pacs-hp41-applications"
      "${CMAKE_SOURCE_DIR}/pacs/pacs-hp41-applications/*")
 list(SORT hp41_pac_dirs)
 set(hp41_pacs)
 foreach(dir IN LISTS hp41_pac_dirs)
  if(IS_DIRECTORY "${CMAKE_SOURCE_DIR}/pacs/pacs-hp41-applications/${dir}")
   list(APPEND hp41_pacs ${dir})
  endif()
 endforeach()
 np_every_nth(hp41_pac_sample 4 ${hp41_pacs})
 np_release_batch(program-corpora hp41-pacs COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/run_hp41_pacs.py"
  $<TARGET_FILE:np-program-loader-test> "${CMAKE_SOURCE_DIR}/build/all-calculators"
  "${CMAKE_SOURCE_DIR}/pacs/pacs-hp41-applications" ${hp41_pac_sample} --jobs 2)
endif()
# The HP-41 Users' Library books: each listing under pacs/programs-ul-41 is assembled to temporary RAW,
# reads back from the real ROM as its mnemonic listing, compiles to the same bytes through keyed entry, and its
# worked-example scripts run. One grouped test; a failure names the book and the lines. Slow.
if(Python3_Interpreter_FOUND AND TARGET np-program-loader-test AND TARGET np-hp41-listing AND TARGET np-hp41-keyed
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 file(GLOB hp41_ul_dirs LIST_DIRECTORIES true RELATIVE "${CMAKE_SOURCE_DIR}/pacs/programs-ul-41"
      "${CMAKE_SOURCE_DIR}/pacs/programs-ul-41/*")
 list(SORT hp41_ul_dirs)
 set(hp41_ul_books)
 foreach(dir IN LISTS hp41_ul_dirs)
  if(IS_DIRECTORY "${CMAKE_SOURCE_DIR}/pacs/programs-ul-41/${dir}")
   list(APPEND hp41_ul_books ${dir})
  endif()
 endforeach()
 np_every_nth(hp41_ul_sample 4 ${hp41_ul_books})
 np_release_batch(program-corpora hp41-ul-books COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/run_ul41_books.py"
  --jobs 2 --tools "$<TARGET_FILE_DIR:np-hp41-keyed>" ${hp41_ul_sample})
endif()
# The HP-67 <-> HP-97 keycode table (Users' Library listings print either):
# regenerated from both ROMs in parallel, it must equal the committed table.
if(Python3_Interpreter_FOUND AND TARGET np-hp6797-keycodes
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/67/67.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/97/97.kml")
 np_release_batch(generated-current hp6797-keycodes COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/hp6797_keycodes.py" check
  $<TARGET_FILE:np-hp6797-keycodes> "${CMAKE_SOURCE_DIR}/build/all-calculators/67/67.kml"
  "${CMAKE_SOURCE_DIR}/build/all-calculators/97/97.kml")
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/25/25.kml")
 add_test(NAME realtime-speed COMMAND np-realtime-speed-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
 add_test(NAME program-loader COMMAND np-program-loader-test "${CMAKE_SOURCE_DIR}/build/all-calculators" "${CMAKE_SOURCE_DIR}/tests/fixtures/programs")
 add_test(NAME program-translation-capacity COMMAND np-program-loader-test "${CMAKE_SOURCE_DIR}/build/all-calculators" "${CMAKE_SOURCE_DIR}/tests/fixtures/programs" --translation-capacity)
 # Each model loads its full-memory program of multi-key steps at the shipped
 # pacing (the worst case: storing gets slower as memory fills).
 add_test(NAME program-loader-full-memory COMMAND np-program-loader-test "${CMAKE_SOURCE_DIR}/build/all-calculators" "${CMAKE_SOURCE_DIR}/tests/fixtures/programs" --full-memory)
 # A label in every program register block is found (34C, 29C, 19C): the
 # 34C's label search missed its even registers below 0x10 (upstream hack in
 # proc_woodstock.c; doc/native/upstream-notes/woodstock-p-double-increment.md).
 add_test(NAME program-loader-label-search COMMAND np-program-loader-test "${CMAKE_SOURCE_DIR}/build/all-calculators" "${CMAKE_SOURCE_DIR}/tests/fixtures/programs" --label-search)
 # HP-38E: the bank select belongs to the banked ROM and is back at bank 0
 # outside it (src/proc_woodstock.h AV_BANK_SELECT_IN_ROM).
 add_test(NAME program-loader-spice-38e COMMAND np-program-loader-test "${CMAKE_SOURCE_DIR}/build/all-calculators" "${CMAKE_SOURCE_DIR}/tests/fixtures/programs" --spice-38e)
 # Every Spice model passes its own ROM self-test (STO ENTER): the 1820-2162
 # CPU ROM (32E, 34C, 38C) failed it with Error 9 until uasm's ".check" emitted
 # the right check word (src/wasm.c).
 add_test(NAME spice-rom-selftests COMMAND np-program-loader-test "${CMAKE_SOURCE_DIR}/build/all-calculators" "${CMAKE_SOURCE_DIR}/tests/fixtures/programs" --spice-selftest)
endif()
# Teenix transcriptions of the HP application books: each
# program regenerates from the bundled archive identically and keys in to
# exactly Teenix's program-memory dump.
if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/25/25.kml")
 np_batch(program-teenix hp25-applications COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/teenix_books.py"
  convert hp25-applications --check --tools "$<TARGET_FILE_DIR:np-pgf-tool>"
  --calculators "${CMAKE_SOURCE_DIR}/build/all-calculators"
  --output "${CMAKE_SOURCE_DIR}/pacs/programs-teenix/hp25-applications")
 # Every listing keys in and verifies; its .script runs the book's published
 # examples (np_script_run).
 np_batch(program-teenix hp25-applications-examples COMMAND np-program-loader-test
  "${CMAKE_SOURCE_DIR}/build/all-calculators" --listings "${CMAKE_SOURCE_DIR}/pacs/programs-teenix/hp25-applications")
endif()
if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/29c/29c.kml"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/19c/19c.kml")
 foreach(book applications civil electrical finance games math mechanical navigation statistics student-engineering)
  np_sweep_in(${book} "applications" program-teenix hp19c29c-${book} COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/teenix_books.py"
   convert hp19c29c-${book} --check --tools "$<TARGET_FILE_DIR:np-pgf-tool>"
   --calculators "${CMAKE_SOURCE_DIR}/build/all-calculators"
   --output "${CMAKE_SOURCE_DIR}/pacs/programs-teenix/hp19c29c-${book}")
  # The book's published examples on the HP-29C listings (np_script_run).
  np_sweep_in(${book} "applications;math" program-teenix hp19c29c-${book}-examples COMMAND np-program-loader-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators" --listings "${CMAKE_SOURCE_DIR}/pacs/programs-teenix/hp19c29c-${book}/29c")
  # The same examples on the HP-19C listings (scripts translated from the
  # 29C ones), with the book's printed 19C tapes checked where it shows one.
  np_sweep_in(${book} "applications;math" program-teenix hp19c29c-${book}-examples-19c COMMAND np-program-loader-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators" --listings "${CMAKE_SOURCE_DIR}/pacs/programs-teenix/hp19c29c-${book}/19c")
  list(APPEND teenix_29c_script_dirs "${CMAKE_SOURCE_DIR}/pacs/programs-teenix/hp19c29c-${book}/29c")
 endforeach()
 # Every 19C script keys exactly the translation of its 29C script, adding
 # only print mode, PRTx presses and tape checks (tools/teenix_19c_scripts.py).
 np_batch(program-teenix hp19c-scripts COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/teenix_19c_scripts.py"
  --check ${teenix_29c_script_dirs})
endif()
# Spice application books (33E, 34C, 38E): program memory compared digit for
# digit except the few non-program digits listed in PROGRAM_DIGITS.
foreach(book 33e-applications 33e-mathematics 33e-statistics 33e-student-engineering 33e-surveying
             34c-mathematics 34c-statistics 34c-surveying
             38e-lending 38e-marketing 38e-personal-finance 38e-real-estate)
 string(SUBSTRING "${book}" 0 3 spice_model)
 if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${spice_model}/${spice_model}.kml")
  np_sweep_in(${book} "34c-mathematics;38e-lending;33e-statistics" program-teenix hp${book} COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/teenix_books.py"
   convert hp${book} --check --tools "$<TARGET_FILE_DIR:np-pgf-tool>"
   --calculators "${CMAKE_SOURCE_DIR}/build/all-calculators"
   --output "${CMAKE_SOURCE_DIR}/pacs/programs-teenix/hp${book}")
  # Every listing keys in and verifies; the .script files run the book's
  # published examples (np_script_run).
  file(GLOB spice_scripts "${CMAKE_SOURCE_DIR}/pacs/programs-teenix/hp${book}/*.script")
  if(spice_scripts)
   np_sweep_in(${book} "34c-mathematics;38e-lending;33e-statistics" program-teenix hp${book}-examples COMMAND np-program-loader-test
    "${CMAKE_SOURCE_DIR}/build/all-calculators" --listings "${CMAKE_SOURCE_DIR}/pacs/programs-teenix/hp${book}")
  endif()
 endif()
endforeach()
add_executable(np-rollover-test tests/rollover.c)
target_link_libraries(np-rollover-test PRIVATE nonpareil_core)
foreach(model 41c 41cv 41cx)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(hp41-checks rollover-${model} COMMAND np-rollover-test "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()
# cricket-watch-keys also chooses the 01's other firmware, the patent
# microcode (01-patent.ncd beside 01.ncd: tools/prepare_models.py FIRMWARE).
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/01/01.kml" AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/01/01-patent.ncd")
 add_test(NAME cricket-watch-keys COMMAND np-cricket-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators/01/01.ncd"
   "${CMAKE_SOURCE_DIR}/build/all-calculators/01/01.kml")
 set_tests_properties(cricket-watch-keys PROPERTIES RUN_SERIAL TRUE TIMEOUT 60)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/01/01.kml")
 add_test(NAME cricket-hardware COMMAND np-cricket-hardware-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators/01/01.kml"
   "${CMAKE_CURRENT_BINARY_DIR}/cricket-hardware-state.xml")
 set_tests_properties(cricket-hardware PROPERTIES RUN_SERIAL TRUE TIMEOUT 60)
endif()

add_executable(np-register-validation-test tests/register_validation.c)
target_link_libraries(np-register-validation-test PRIVATE nonpareil_core)
# The validation oracle performs checked reads/writes inside assertions.
if(MSVC)
 target_compile_options(np-register-validation-test PRIVATE /UNDEBUG)
else()
 target_compile_options(np-register-validation-test PRIVATE -UNDEBUG)
endif()
set(NP_REGISTER_VALIDATION_MODELS "${CMAKE_SOURCE_DIR}/build/all-calculators" CACHE PATH
    "Prepared model root for register setter validation tests")
if(EXISTS "${NP_REGISTER_VALIDATION_MODELS}/97/97.kml" AND
   EXISTS "${NP_REGISTER_VALIDATION_MODELS}/19c/19c.kml" AND
   EXISTS "${NP_REGISTER_VALIDATION_MODELS}/41cv/41cv.kml")
 add_test(NAME register-setter-validation COMMAND np-register-validation-test
   "${NP_REGISTER_VALIDATION_MODELS}/97/97.kml"
   "${NP_REGISTER_VALIDATION_MODELS}/19c/19c.kml"
   "${NP_REGISTER_VALIDATION_MODELS}/41cv/41cv.kml")
endif()

add_executable(np-register-rows-test tests/register_rows.c)
target_link_libraries(np-register-rows-test PRIVATE nonpareil_core)
file(GLOB register_skins "${CMAKE_SOURCE_DIR}/build/all-calculators/*/*.kml")
set(register_canonical)
foreach(skin ${register_skins})
 get_filename_component(model "${skin}" NAME_WE)
 get_filename_component(folder "${skin}" DIRECTORY)
 get_filename_component(folder "${folder}" NAME)
 if(model STREQUAL folder)
  list(APPEND register_canonical "${skin}")
 endif()
endforeach()
if(register_canonical)
 add_test(NAME register-rows-all COMMAND np-register-rows-test ${register_canonical})
 if(EXISTS "${CMAKE_SOURCE_DIR}/roms/41-modules/HPIL.MOD")
  set_tests_properties(register-rows-all PROPERTIES ENVIRONMENT "NP_REGISTER_TEST_MODULE=${CMAKE_SOURCE_DIR}/roms/41-modules/HPIL.MOD")
 endif()
endif()
endif()

add_executable(np-embedded-paper-test tests/embedded_paper.c)
target_link_libraries(np-embedded-paper-test PRIVATE nonpareil_core)
add_test(NAME embedded-paper-metadata COMMAND np-embedded-paper-test)

# Android draws a face only when it is marked: no change may go unmarked, on any family.
add_executable(np-dirty-mark-test tests/dirty_mark.c)
target_link_libraries(np-dirty-mark-test PRIVATE nonpareil_core)
# One face for each way a face is drawn (an LED, a Voyager LCD, the Spice and Panamatik LP firmware, the
# HP-41 alphanumeric LCD, the HP-75 screen, the Topcat printing desktops, the watch): the other models share
# these display paths and differ only in their face file (tools/ctest_areas.md, "Default and release runs").
foreach(model 01 10c 35 41cx 75c 97 33c)
  set(kml "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
  if(EXISTS "${kml}")
    if(model STREQUAL "33c")
      add_test(NAME dirty-mark-33c-lp COMMAND np-dirty-mark-test "${kml}" 33c-lp)
    else()
      add_test(NAME dirty-mark-${model} COMMAND np-dirty-mark-test "${kml}")
    endif()
  endif()
endforeach()

# Cached named-color display coverage: standalone allocation-failure oracle and
# real production rendering/lifecycle checks for every prepared skin.
# Adaptive faces (doc/native/adaptive-skins.md).
add_executable(np-face-test tests/face.c)
target_link_libraries(np-face-test PRIVATE nonpareil_core)
target_compile_options(np-face-test PRIVATE -UNDEBUG)
# A face's declared background: opaque by default, its alpha kept for a build
# that defines NP_FACE_BACKGROUND_ALPHA (a web view).
foreach(kind opaque alpha)
  add_executable(np-face-${kind}-background-test tests/face_alpha.c native/face.c native/face_raster.c)
  target_include_directories(np-face-${kind}-background-test PRIVATE native third_party/stb)
  target_compile_definitions(np-face-${kind}-background-test PRIVATE NP_FACE_EMBED)
  if(NOT MSVC AND NOT WIN32)
    target_link_libraries(np-face-${kind}-background-test PRIVATE m)
  endif()
  if(NOT CMAKE_CROSSCOMPILING)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/face-${kind}-background")
    add_test(NAME face-${kind}-background COMMAND np-face-${kind}-background-test
      "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/35-adaptive/NonpareilHeros-35.ttf"
      WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/face-${kind}-background")
    set_tests_properties(face-${kind}-background PROPERTIES LABELS faces)
  endif()
endforeach()
target_compile_definitions(np-face-alpha-background-test PRIVATE NP_FACE_BACKGROUND_ALPHA)
# Turned text ("angle") and caps that move with their keys ("cap").
add_executable(np-face-motion-test tests/face_motion.c native/face.c native/face_raster.c)
target_include_directories(np-face-motion-test PRIVATE native third_party/stb)
target_compile_definitions(np-face-motion-test PRIVATE NP_FACE_EMBED)
if(NOT MSVC AND NOT WIN32)
  target_link_libraries(np-face-motion-test PRIVATE m)
endif()
if(NOT CMAKE_CROSSCOMPILING)
  file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/face-motion")
  add_test(NAME face-motion COMMAND np-face-motion-test
    "${CMAKE_SOURCE_DIR}/third_party/jost/Jost[wght].ttf"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/face-motion")
  set_tests_properties(face-motion PROPERTIES LABELS faces)
endif()
# The renderer is C89, for Visual C++ 6 (tools/check_face_c89.py).
if(NOT CMAKE_CROSSCOMPILING AND Python3_Interpreter_FOUND AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  add_test(NAME face-c89 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/check_face_c89.py"
    --cc "${CMAKE_C_COMPILER}")
  set_tests_properties(face-c89 PROPERTIES LABELS faces)
endif()
add_executable(np-adaptive-exponents-test tests/adaptive_exponents.c)
target_link_libraries(np-adaptive-exponents-test PRIVATE nonpareil_core)
if(NOT CMAKE_CROSSCOMPILING AND Python3_Interpreter_FOUND)
  add_test(NAME card-library-ink COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_card_library_ink.py" "$<TARGET_FILE:np-card-library-ink-test>"
    "${CMAKE_SOURCE_DIR}/build")
  set_tests_properties(card-library-ink PROPERTIES SKIP_RETURN_CODE 77)
  # The committed faces are the built-in default faces, byte for byte and in their variant order.
  add_test(NAME default-faces
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_default_faces.py" "${CMAKE_SOURCE_DIR}/build/all-calculators")
  set_tests_properties(default-faces PROPERTIES SKIP_RETURN_CODE 77)
  # Every Adaptive KML is titled with its model's descriptive name, as the bundled Adaptive skins are.
  add_test(NAME face-adaptive-titles
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_adaptive_titles.py")
  set_tests_properties(face-adaptive-titles PROPERTIES SKIP_RETURN_CODE 77)
  # The Woodstock, 19C and HP-10 display glass has no lighter strip above the digits.
  add_test(NAME face-adaptive-woodstock-glass
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_adaptive_woodstock_glass.py")
  set_tests_properties(face-adaptive-woodstock-glass PROPERTIES SKIP_RETURN_CODE 77)
  # The parentheses of every Adaptive (i) stand on the i's baseline.
  add_test(NAME face-adaptive-parentheses
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_adaptive_parentheses.py")
  set_tests_properties(face-adaptive-parentheses PROPERTIES SKIP_RETURN_CODE 77)
  # The Topcats' key travel, turned arrows, bold x, y and Σ, and the HP-92 switch rules.
  add_test(NAME face-adaptive-topcat-legends
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_adaptive_topcat_legends.py")
  set_tests_properties(face-adaptive-topcat-legends PROPERTIES SKIP_RETURN_CODE 77)
  # Every HP-35 version prints the traced, curved π, the same outline at the same place on the key.
  add_test(NAME face-adaptive-hp35-pi
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_adaptive_hp35_pi.py")
  set_tests_properties(face-adaptive-hp35-pi PROPERTIES SKIP_RETURN_CODE 77)
  # The words on the top four rows of the HP-35 Version 4 have one size.
  add_test(NAME face-adaptive-hp35-legends
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_adaptive_hp35_legends.py")
  # The keys stretch with the face; their legends keep their proportions.
  np_prepared_test(face-adaptive-stretch-keys "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/41cx-adaptive/41cx.kml"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_adaptive_stretch_keys.py"
      "$<TARGET_FILE:np-face-test>" "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/41cx-adaptive/41cx.kml")
  set_tests_properties(face-adaptive-stretch-keys PROPERTIES SKIP_RETURN_CODE 77)
  # The HP-75C face: the photographed keys with Emu75's key codes, every legend, the matrix.
  add_test(NAME face-adaptive-hp75
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_adaptive_hp75.py"
      "$<TARGET_FILE:np-face-test>")
  set_tests_properties(face-adaptive-hp75 PROPERTIES SKIP_RETURN_CODE 77)
endif()
if(NOT CMAKE_CROSSCOMPILING AND Python3_Interpreter_FOUND AND
   EXISTS "${NP_LAYOUT_ASSET_ROOT}/19c/19c.ncd")
  add_test(NAME face-adaptive-exponents
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_adaptive_exponents.py"
      "$<TARGET_FILE:np-adaptive-exponents-test>" "${NP_LAYOUT_ASSET_ROOT}")
  set_tests_properties(face-adaptive-exponents PROPERTIES SKIP_RETURN_CODE 77)
endif()
# The printed paper is kept per model between sessions (np_paper_file).
add_executable(np-paper-file-test tests/paper_file.c)
target_link_libraries(np-paper-file-test PRIVATE nonpareil_core)
if(EXISTS "${NP_LAYOUT_ASSET_ROOT}/97/97.kml")
  add_test(NAME paper-file COMMAND np-paper-file-test "${NP_LAYOUT_ASSET_ROOT}/97/97.kml"
    "${CMAKE_CURRENT_BINARY_DIR}")
endif()
# Android opens adaptive faces as a thumbnail and paints them once at the view's size.
add_executable(np-face-open-preview-test tests/face_open_preview.c)
target_link_libraries(np-face-open-preview-test PRIVATE nonpareil_core)
if(EXISTS "${NP_LAYOUT_ASSET_ROOT}/97-adaptive/97.kml")
  add_test(NAME face-open-preview COMMAND np-face-open-preview-test
    "${NP_LAYOUT_ASSET_ROOT}/97-adaptive/97.kml" "${NP_LAYOUT_ASSET_ROOT}/97/97.kml")
endif()
add_executable(np-topcat-paper-test tests/topcat_paper_advance.c)
target_link_libraries(np-topcat-paper-test PRIVATE nonpareil_core)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
  target_compile_definitions(np-topcat-paper-test PRIVATE NP_TEST_FRAME_CLOCK)
  target_link_options(np-topcat-paper-test PRIVATE -Wl,--wrap=get_elapsed_time_us)
endif()
if(NOT CMAKE_CROSSCOMPILING AND EXISTS "${NP_LAYOUT_ASSET_ROOT}/19c/19c.ncd")
  # default-faces already compares the prepared faces with a fresh install.
  foreach(model 91 92 95c 97 19c 10)
    np_sweep_in("${model}" "97;10" topcat-paper-advance ${model} FIXTURE prepared-assets
      COMMAND np-topcat-paper-test "${NP_LAYOUT_ASSET_ROOT}/${model}-adaptive/${model}.kml"
      "${NP_LAYOUT_ASSET_ROOT}/${model}/${model}.ncd")
  endforeach()
endif()
function(np_add_classic_press_test skin model)
  set(kml "${CMAKE_SOURCE_DIR}/build/all-calculators/${skin}/${model}.kml")
  if(EXISTS "${kml}")
    np_sweep(${skin} face-pressed ${skin} COMMAND np-face-test classic-pressed "${kml}")
  endif()
endfunction()
# The stock bitmap skins of the same five, whose press shades the KML button
# rectangle (native/app.c stock_press_shade).
np_add_classic_press_test(35 35)
np_add_classic_press_test(35-later 35)
np_add_classic_press_test(35-landscape 35)
np_add_classic_press_test(45 45)
np_add_classic_press_test(45-landscape 45)
np_add_classic_press_test(55 55)
np_add_classic_press_test(55-landscape 55)
np_add_classic_press_test(70 70)
np_add_classic_press_test(70-landscape 70)
np_add_classic_press_test(80 80)
np_add_classic_press_test(80-landscape 80)
add_test(NAME face-switch-syntax COMMAND np-face-test switch-syntax)
set(NP_FACE_ANCHOR_TEST "${CMAKE_CURRENT_BINARY_DIR}/face-anchors")
configure_file(tests/fixtures/face-anchors.face "${NP_FACE_ANCHOR_TEST}/face-anchors.face" COPYONLY)
configure_file(pacs/adaptive/faces/41c-adaptive/NonpareilHeros-41c.ttf
  "${NP_FACE_ANCHOR_TEST}/NonpareilHeros-41c.ttf" COPYONLY)
add_test(NAME face-anchors COMMAND np-face-test anchors "${NP_FACE_ANCHOR_TEST}/face-anchors.face")
# Review regressions can be run directly until the underlying rendering fixes land.
if(NOT CMAKE_CROSSCOMPILING)
  add_executable(np-render-display-regressions tests/render_display_regressions.c)
  target_link_libraries(np-render-display-regressions PRIVATE nonpareil_core)
  foreach(case matrix fix-near-zero fix-overflow leading-zero show-bin rad-only)
    np_prepared_test(review-render-${case} "${CMAKE_SOURCE_DIR}/build/all-calculators" COMMAND np-render-display-regressions ${case}
      "${CMAKE_SOURCE_DIR}/build/all-calculators")
  endforeach()
  if(Python3_Interpreter_FOUND)
    add_test(NAME face-font-validation COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/tests/test_face_font_validation.py" $<TARGET_FILE:np-face-test>)
    foreach(case wide-path transparent-stop literal-colour gradient-edit inline-edit comparison-edges)
      add_test(NAME review-render-${case} COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/tests/test_face_format_regressions.py" ${case} $<TARGET_FILE:np-face-test>)
    endforeach()
  endif()
endif()

# Every switch keeps its interaction test. The pixel sweep already visits
# every switch in the face, so run it only in the first switch's test.
function(np_add_face_switch_test name model sw sweep_switch)
  if(sw STREQUAL sweep_switch)
    set(scope --sweep)
  else()
    set(scope --interaction-only)
  endif()
  # The switch artwork, targets and label taps.
  set(kml "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
  if(EXISTS "${kml}")
    if(scope STREQUAL "--sweep")
      np_sweep_in(${model} "25;10" face-switch ${name} COMMAND np-face-test switch "${kml}" ${sw} ${scope})
    else()
      np_batch(face-switch-interaction ${name} COMMAND np-face-test switch "${kml}" ${sw} ${scope})
    endif()
  endif()
endfunction()
# The default faces' switches: their images and sizes come with the layout (native/face.c), so a moved switch
# draws whole (0.94; the pressed-art layout move had left them sized 0).
foreach(pair 21:0 25c:1 29c:1 55:1)
  string(REPLACE ":" ";" pair "${pair}")
  list(GET pair 0 model)
  list(GET pair 1 sw)
  set(kml "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
  if(EXISTS "${kml}")
    np_batch(face-switch-interaction default-${model}-${sw} COMMAND np-face-test switch "${kml}" ${sw} --interaction-only)
  endif()
endforeach()

# View > Magnify Display: every prepared skin (adaptive
# defaults and bitmap variants) grows its digits inside the glass with the
# annunciators intact, and returns to the declared geometry when off.
# Compact mode on every Default face, and none on bitmap skins.
if(UNIX AND NOT EMSCRIPTEN)
 add_executable(np-face-compact-test tests/face_compact.c)
 target_link_libraries(np-face-compact-test PRIVATE nonpareil_core)
 np_batch(face-compact sample SKIP 77 COMMAND np-face-compact-test "${CMAKE_SOURCE_DIR}/build/all-calculators"
   35 25 67 97 34c 15c 41cx 01 10 75c)
 np_release_batch(face-compact every SKIP 77 COMMAND np-face-compact-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
add_executable(np-display-magnify-test tests/display_magnify.c)
target_link_libraries(np-display-magnify-test PRIVATE nonpareil_core)
target_compile_options(np-display-magnify-test PRIVATE -UNDEBUG)
file(GLOB magnify_skins "${CMAKE_SOURCE_DIR}/build/all-calculators/*/*.kml")
# Magnify display (off unless chosen) on the default HP-10 and Spice faces: the HP-10's 2x cells are not
# 34x60, and the Spice landscape faces' magnified digits neither fill the taller glass nor grow
# 20% in both dimensions. Their look is approved as it is (0.94), so they are left out until it changes.
set(magnify_approved 10-adaptive 31e-adaptive 32e-adaptive 33c-adaptive 33e-adaptive 34c-adaptive
    37e-adaptive 38c-adaptive 38e-adaptive)
foreach(skin IN LISTS magnify_skins)
 get_filename_component(folder "${skin}" DIRECTORY)
 get_filename_component(folder_name "${folder}" NAME)
 if(NOT folder_name IN_LIST magnify_approved)
  np_sweep(${folder_name} display-magnify ${folder_name} COMMAND np-display-magnify-test "${skin}")
 endif()
endforeach()
# One face per Voyager model (the 15C Max and 16C Extended are firmware of the 15C and 16C).
# Display of 5, 8 and 11 after the app test's key sequence, per model.
set(NP_FACE_MODELS 10c 11c 12c 15c 16c)
set(NP_FACE_APP_10c 10c "5.0000" "8.0000" "11.0000")
set(NP_FACE_APP_11c 11c "5.0000" "8.0000" "11.0000")
set(NP_FACE_APP_12c 12c "5.00" "8.00" "11.00")
set(NP_FACE_APP_15c 15c "5.0000" "8.0000" "11.0000")
set(NP_FACE_APP_16c 16c "5 h" "8 h" "b h")
if(EMSCRIPTEN)
  target_link_options(np-face-test PRIVATE -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1)
endif()
foreach(model IN LISTS NP_FACE_MODELS)
  set(face_dir "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${model}-adaptive")
  np_batch(face-resolve ${model} COMMAND np-face-test resolve "${face_dir}/${model}.face")
  # Golden pixels: native and WASM must both match (identical rasterization).
  np_sweep(${model} face-pixels ${model} COMMAND np-face-test hashes "${face_dir}/${model}.face"
    "${CMAKE_SOURCE_DIR}/tests/face-${model}-pixels.txt")
  if(Python3_Interpreter_FOUND)
    np_sweep(${model} face-assets ${model} SKIP 77 COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/tests/test_face_legends.py" ${model})
    if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
      # np_render frames the web canvas must reproduce (tools/test_web_adaptive.py).
      np_sweep(${model} face-render ${model} COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/tests/test_face_render.py" $<TARGET_FILE:np-face-test>
        "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml"
        "${CMAKE_SOURCE_DIR}/tests/face-${model}-render.txt")
    endif()
  endif()
endforeach()
# Portrait faces, generated beside the landscape face:
# resolve properties and golden pixels at the PoC sizes scaled to the face.
set(NP_FACE_PORTRAIT_MODELS 15c)
foreach(model IN LISTS NP_FACE_PORTRAIT_MODELS)
  set(face "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${model}-adaptive/${model}-portrait.face")
  np_batch(face-resolve ${model}-portrait COMMAND np-face-test resolve "${face}")
  np_sweep(${model}-portrait face-pixels ${model}-portrait COMMAND np-face-test hashes "${face}"
    "${CMAKE_SOURCE_DIR}/tests/face-${model}-portrait-pixels.txt")
endforeach()
# The HP-19C's landscape face: the printer, display and switches on the left half, the
# keys and nameplate on the right. Resolve and golden pixels.
np_batch(face-resolve 19c-landscape COMMAND np-face-test resolve
  "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/19c-adaptive/19c-landscape.face")
np_sweep(19c-landscape face-pixels 19c-landscape COMMAND np-face-test hashes
  "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/19c-adaptive/19c-landscape.face"
  "${CMAKE_SOURCE_DIR}/tests/face-19c-landscape-pixels.txt")
# Annunciator boxes hold their text's ink at every window size and ratio (the 41's PRGM and USER were cut off; the Voyagers' g). Non-interactive:
# np-face-test annunciators sweeps the sizes (tests/face.c).
set(NP_FACE_ANN_41)
foreach(model IN ITEMS 41c 41cv 41cx)
  list(APPEND NP_FACE_ANN_41 "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${model}-adaptive/${model}.face")
endforeach()
list(APPEND NP_FACE_ANN_41 "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/41c-adaptive/41c-landscape.face")
add_test(NAME face-annunciators-41 COMMAND np-face-test annunciators ${NP_FACE_ANN_41})
set(NP_FACE_ANN_VOYAGER)
foreach(model IN ITEMS 10c 11c 12c 15c 16c)
  list(APPEND NP_FACE_ANN_VOYAGER "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${model}-adaptive/${model}.face")
endforeach()
list(APPEND NP_FACE_ANN_VOYAGER
  "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/10c-adaptive/10c-portrait.face"
  "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/11c-adaptive/11c-portrait.face"
  "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/12c-adaptive/12c-portrait.face"
  "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/15c-adaptive/15c-portrait.face"
  "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/16c-adaptive/16c-portrait.face")
add_test(NAME face-annunciators-voyager COMMAND np-face-test annunciators ${NP_FACE_ANN_VOYAGER})
# tools/face-svg: every shipped face to SVG and back, byte for byte; the
# SVG's own attributes rebuild the same face; each rebuilt face loads in the app's
# loader; the stretch rules at design size. The browser render comparison
# (tools/face-svg/tests/test_render.py, 4 minutes) is opt-in and not here.
# By default ten faces across the families and orientations; every face at release.
if(NOT EMSCRIPTEN)
  add_test(NAME face-svg COMMAND "${Python3_EXECUTABLE}" -m unittest test_roundtrip test_stretch
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/tools/face-svg/tests")
  set_tests_properties(face-svg PROPERTIES
    ENVIRONMENT "NP_FACE_TEST=$<TARGET_FILE:np-face-test>;NONPAREIL_REPO=${CMAKE_SOURCE_DIR};FACE_SVG_SAMPLE=35,35-landscape,25-old,67,97,15c-portrait,41c-blanknut,34c,10,19c-landscape")
  np_release_batch(face-svg every COMMAND "${CMAKE_COMMAND}" -E chdir "${CMAKE_SOURCE_DIR}/tools/face-svg/tests"
    "${CMAKE_COMMAND}" -E env "NP_FACE_TEST=$<TARGET_FILE:np-face-test>" "NONPAREIL_REPO=${CMAKE_SOURCE_DIR}"
    "${Python3_EXECUTABLE}" -m unittest test_roundtrip test_stretch)
endif()
# Every piece of a legend keeps its design spacing
# from the others at any stretch (one test walks every shipped adaptive face,
# and plants a plain script piece to check that it is caught).
file(GLOB NP_LEGEND_UNIT_FACES
  "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/*/*.face")
add_test(NAME face-legend-units COMMAND np-face-test legend-units ${NP_LEGEND_UNIT_FACES})
foreach(model 10c 11c 12c 15c 16c)
  list(GET NP_FACE_APP_${model} 0 parent)
  list(SUBLIST NP_FACE_APP_${model} 1 3 shown)
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
    np_sweep(${model} face-app ${model} COMMAND np-face-test app
      "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml"
      "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${parent}-adaptive" ${shown})
    # It times a 1920x1080 resize; run it alone like resample-performance.
  endif()
endforeach()
# Adaptive Classic and Woodstock faces
# the HP-35 as the press photograph's
# version 4 and the 35-early as the red-dot version 1, then the other
# Classics and the Woodstocks. Per model: its face directory, the display of
# 5, 8 and 11, its keys (no ON key; ON,CLEAR,2,ENTER,3,+) and its switches.
set(NP_CW_FACES 35 45 55 70 80 21 22 25 25c 27 29c 19c 91 92 97)
set(NP_CW_DIR_35 classic/35)
set(NP_CW_DIR_45 classic/45)
set(NP_CW_DIR_55 classic/55)
set(NP_CW_DIR_70 classic/70)
set(NP_CW_DIR_80 classic/80)
set(NP_CW_DIR_21 woodstock/21)
set(NP_CW_DIR_22 woodstock/22)
set(NP_CW_DIR_25 woodstock/25)
set(NP_CW_DIR_25c woodstock/25)
set(NP_CW_DIR_27 woodstock/27)
set(NP_CW_DIR_29c woodstock/29c)
set(NP_CW_DIR_19c sting/19c)
set(NP_CW_DIR_91 topcat/91)
set(NP_CW_DIR_92 topcat/92)
set(NP_CW_DIR_97 topcat/97)
foreach(model IN LISTS NP_CW_FACES)
  string(REGEX MATCH "^[a-z]+" family "${NP_CW_DIR_${model}}")
  if(model MATCHES "^35")
    set(shown " 5." " 8." " 11.")
    set(keys -1,15,73,41,74,61)
  elseif(model STREQUAL "19c")
    set(shown " 5.00" " 8.00" " 11.00")
    set(keys -1,24,53,21,54,41)
  elseif(family STREQUAL "topcat")        # CL x, 2, ENTER, 3, + on the right block
    set(shown " 5.00" " 8.00" " 11.00")
    set(keys -1,-51,-53,-21,-54,-55)
  elseif(model STREQUAL "70")             # CLEAR is CLX (84): 44 is the 70's M+
    set(shown " 5.00" " 8.00" " 11.00")
    set(keys -1,84,73,41,74,61)
  elseif(family STREQUAL "classic")
    set(shown " 5.00" " 8.00" " 11.00")
    set(keys -1,44,73,41,74,61)
  else()
    set(shown " 5.00" " 8.00" " 11.00")
    set(keys -1,34,63,31,64,51)
  endif()
  if(model MATCHES "^(55|21|22|25|25c|29c)$")
    set(switches 0 1)
  elseif(model STREQUAL "19c")
    set(switches 0 2)
  elseif(model MATCHES "^(91|97)$")
    set(switches 0 1 2)
  elseif(model STREQUAL "92")
    set(switches 0 1 2 3)
  else()
    set(switches 0)
  endif()
  set(face_dir "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${model}-adaptive")
  np_batch(face-resolve ${model} COMMAND np-face-test resolve "${face_dir}/${model}.face")
  np_sweep(${model} face-pixels ${model} COMMAND np-face-test hashes "${face_dir}/${model}.face"
    "${CMAKE_SOURCE_DIR}/tests/face-${model}-pixels.txt")
  if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
    np_sweep_in(${model} "35" face-assets ${model} SKIP 77 COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/tests/test_face_legends.py" ${model})
  endif()
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
    np_sweep(${model} face-app ${model} COMMAND np-face-test app
      "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml" "${face_dir}" ${shown} ${keys})
  endif()
  # The switches as face switches: OFF/ON a
  # power switch, the others plain.
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
    list(GET switches 0 sweep_switch)
    foreach(sw IN LISTS switches)
      if(sw EQUAL 0)
        set(name face-switch-${model})
      else()
        set(name face-switch-${model}-${sw})
      endif()
      np_add_face_switch_test(${name} ${model} ${sw} ${sweep_switch})
    endforeach()
  endif()
endforeach()
# The 35's versions 1 to 3: resolve, and the pixels of 2 and 3.
foreach(version v1 v2 v3)
  set(face "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/35-adaptive/35-${version}.face")
  np_batch(face-resolve 35-${version} COMMAND np-face-test resolve "${face}")
  if(EXISTS "${CMAKE_SOURCE_DIR}/tests/face-35-${version}-pixels.txt")
    np_sweep(35-${version} face-pixels 35-${version} COMMAND np-face-test hashes
      "${face}" "${CMAKE_SOURCE_DIR}/tests/face-35-${version}-pixels.txt")
  endif()
endforeach()
# "hole" rings (the roundel counters, native/face.c): the 19C face loads with its counter,
# and a hole moved before its segment is refused.
add_test(NAME face-holes COMMAND np-face-test holes "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/19c-adaptive/19c.face")
# The Woodstocks' two screens by manufacturing date: the base face is the NEW screen; the OLD screen is each model's one appearance variant,
# resolve and pixels.
foreach(base 21 22 25 25c 27 29c)
  foreach(variant old)
    set(wood_variant "${base}-${variant}")
    set(wood_dir "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${base}-adaptive")
    np_batch(face-resolve ${wood_variant} COMMAND np-face-test resolve "${wood_dir}/${wood_variant}.face")
    np_sweep(${wood_variant} face-pixels ${wood_variant} COMMAND np-face-test hashes "${wood_dir}/${wood_variant}.face"
      "${CMAKE_SOURCE_DIR}/tests/face-${wood_variant}-pixels.txt")
  endforeach()
endforeach()
# HP-41C, 41CV and 41CX: resolve, pixel goldens, the legends
# against tests/faces/41c-legends.tsv, and 2 ENTER 3 + through the face's keys
# (ON is 01, ← 44; the HP-41 paced by np_tick).
foreach(model 41c 41cv 41cx)
  set(face_dir "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${model}-adaptive")
  np_batch(face-resolve ${model} COMMAND np-face-test resolve "${face_dir}/${model}.face")
  np_sweep(${model} face-pixels ${model} COMMAND np-face-test hashes "${face_dir}/${model}.face"
    "${CMAKE_SOURCE_DIR}/tests/face-${model}-pixels.txt")
  if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
    np_sweep(${model} face-assets ${model} SKIP 77 COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/tests/test_face_legends.py" ${model})
  endif()
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
    np_sweep(${model} face-app ${model} COMMAND np-face-test app
      "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml" "${face_dir}"
      5.0000 8.0000 11.0000 1,44,73,41,74,61)
  endif()
  # np_render frames the web canvas must reproduce (tools/test_web_adaptive.py);
  # the 41 starts switched on, so after it has run (MEMORY LOST).
  if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
    np_sweep(${model} face-render ${model} COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/tests/test_face_render.py" $<TARGET_FILE:np-face-test>
      "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml"
      "${CMAKE_SOURCE_DIR}/tests/face-${model}-render.txt" --run)
  endif()
endforeach()
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
  # The unused-paper box behind the printer is the
  # darker grey, and the Topcats' paper area reaches the calculator's top.
  add_test(NAME face-paper-window
           COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_paper_window.py" $<TARGET_FILE:np-face-test>)
  set_tests_properties(face-paper-window PROPERTIES SKIP_RETURN_CODE 77)
  # Every default face's switch-label tap targets - no two
  # targets of a switch overlap, none touches the knob or a key, the twins
  # name the same positions, and each target is a usable tap.
  add_test(NAME face-switch-labels COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_switch_labels.py")
  set_tests_properties(face-switch-labels PROPERTIES SKIP_RETURN_CODE 77)
endif()
# HP-01: resolve, pixel goldens, the legends against tests/faces/01-legends.tsv, and C 2 + 3 + = 5. through
# the face's keys (no ON key; C 57, + 31 doing ENTER's work in the algebraic chain).
set(face_dir "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/01-adaptive")
np_batch(face-resolve 01 COMMAND np-face-test resolve "${face_dir}/01.face")
foreach(face 01 01-silver)
  np_sweep(${face} face-pixels ${face} COMMAND np-face-test hashes "${face_dir}/${face}.face"
    "${CMAKE_SOURCE_DIR}/tests/face-${face}-pixels.txt")
endforeach()
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
  np_sweep(01 face-assets 01 SKIP 77 COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_face_legends.py" 01)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/01/01.kml")
  np_sweep(01 face-app 01 COMMAND np-face-test app
    "${CMAKE_SOURCE_DIR}/build/all-calculators/01/01.kml" "${face_dir}"
    " 5." " 8." " 11." -1,57,12,31,11,31)
endif()
# np_render frames the web canvas must reproduce (tools/test_web_adaptive.py):
# the watch starts in its calculator showing 0. (not the time of day).
if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/01-adaptive/01.kml")
  np_sweep(01 face-render 01 COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_face_render.py" $<TARGET_FILE:np-face-test>
    "${CMAKE_SOURCE_DIR}/build/all-calculators/01-adaptive/01.kml"
    "${CMAKE_SOURCE_DIR}/tests/face-01-render.txt" --run)
endif()
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
  # The 65/67 Default faces show the other Classics' digits.
  add_test(NAME faces-6567-digits COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_6567_digits.py")
  # The digits are as large in landscape as in portrait, on every skin with both.
  np_prepared_test(face-digit-size-orientations "${CMAKE_SOURCE_DIR}/build/all-calculators" COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_digit_size_orientations.py" "${CMAKE_SOURCE_DIR}/build/all-calculators")
  # The 65 and 67 resize at arbitrary ratios (offscreen renders).
  foreach(model 65 67)
    set(kml "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
    if(EXISTS "${kml}")
      np_batch(face-resize ${model} COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/tests/test_6567_resize.py" $<TARGET_FILE:np-face-test> "${kml}"
        "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${model}-adaptive/${model}.face")
    endif()
  endforeach()
endif()
# Adaptive HP-10, HP-65 and HP-67
# (the default faces): with the press
# photographs' case, brand and (65, 67) narrower − + × ÷, their switches as
# face switches, and the HP-10's paper as the face's own. Display of 5, 8 and
# 11 (65, 67: CLx 2 ENTER 3 +; 10: CE 2 += 3 +=); OFF/ON slides, the others
# click; the browser canvas checks against face-<model>-render.txt
# (tools/test_web_adaptive.py).
set(NP_MODEL_ADAPTIVE_DIR_10 kiss)
set(NP_MODEL_ADAPTIVE_DIR_65 classic)
set(NP_MODEL_ADAPTIVE_DIR_67 classic)
set(NP_MODEL_ADAPTIVE_KEYS_10 " 5." " 8." " 11." -1,15,52,54,53,54)
set(NP_MODEL_ADAPTIVE_KEYS_65 " 5.00" " 8.00" " 11.00" -1,44,73,41,74,61)
set(NP_MODEL_ADAPTIVE_KEYS_67 ${NP_MODEL_ADAPTIVE_KEYS_65})
set(NP_MODEL_ADAPTIVE_SWITCHES_10 1 2)
set(NP_MODEL_ADAPTIVE_SWITCHES_65 0 1)
set(NP_MODEL_ADAPTIVE_SWITCHES_67 0 1)
foreach(model 10 65 67)
  set(face_dir "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${model}-adaptive")
  np_batch(face-resolve ${model} COMMAND np-face-test resolve "${face_dir}/${model}.face")
  np_sweep(${model} face-pixels ${model} COMMAND np-face-test hashes "${face_dir}/${model}.face"
    "${CMAKE_SOURCE_DIR}/tests/face-${model}-pixels.txt")
  if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
    np_sweep_in(${model} "67" face-assets ${model} SKIP 77 COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/tests/test_face_legends.py" ${model})
  endif()
  set(other_skin "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  if(model STREQUAL "10")                 # it has no bitmap skin
    set(other_skin "${CMAKE_SOURCE_DIR}/build/all-calculators/10-adaptive/10.kml")
  endif()
  if(EXISTS "${other_skin}")
    np_sweep(${model} face-app ${model} COMMAND np-face-test app "${other_skin}" "${face_dir}"
      ${NP_MODEL_ADAPTIVE_KEYS_${model}})
  endif()
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
    list(GET NP_MODEL_ADAPTIVE_SWITCHES_${model} 0 sweep_switch)
    foreach(sw IN LISTS NP_MODEL_ADAPTIVE_SWITCHES_${model})
      np_add_face_switch_test(face-switch-${model}-${sw} ${model} ${sw} ${sweep_switch})
    endforeach()
    if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
      np_sweep(${model} face-render ${model} COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/tests/test_face_render.py" $<TARGET_FILE:np-face-test>
        "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml"
        "${CMAKE_SOURCE_DIR}/tests/face-${model}-render.txt" --run)
    endif()
  endif()
endforeach()
# The HP-10's portrait face resizes at arbitrary ratios
# as well - it declared "aspect 1 1" where its landscape face, the 65 and the
# 67 stretch - by the same offscreen check.
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/10-adaptive/10.kml")
  np_batch(face-resize 10 COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_6567_resize.py" $<TARGET_FILE:np-face-test>
    "${CMAKE_SOURCE_DIR}/build/all-calculators/10-adaptive/10.kml"
    "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/10-adaptive/10.face")
endif()
# Adaptive Spice faces:
# legends read back against the independent transcriptions, CLx 2 ENTER 3 +
# by pointer, OFF/ON (switch 0) slides, the second switch clicks; the browser
# canvas checks against face-<model>-render.txt (tools/test_web_adaptive.py).
foreach(pair 31e:31e 32e:32e 33e:33 33c:33 34c:34c 37e:37e 38e:38 38c:38)
  string(REPLACE ":" ";" pair "${pair}")
  list(GET pair 0 model)
  list(GET pair 1 dir)
  set(face_dir "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${model}-adaptive")
  np_batch(face-resolve ${model} COMMAND np-face-test resolve "${face_dir}/${model}.face")
  np_sweep(${model} face-pixels ${model} COMMAND np-face-test hashes "${face_dir}/${model}.face"
    "${CMAKE_SOURCE_DIR}/tests/face-${model}-pixels.txt")
  if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
    np_sweep(${model} face-assets ${model} SKIP 77 COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/tests/test_face_legends.py" ${model})
  endif()
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
    np_sweep(${model} face-app ${model} COMMAND np-face-test app
      "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml" "${face_dir}"
      " 5." " 8." " 11." -1,34,63,31,64,51)
  endif()
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
    set(switches 0 1)
    if(model STREQUAL "31e" OR model STREQUAL "32e")
      set(switches 0)
    endif()
    list(GET switches 0 sweep_switch)
    foreach(sw IN LISTS switches)
      np_add_face_switch_test(face-switch-${model}-${sw} ${model} ${sw} ${sweep_switch})
    endforeach()
    if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
      np_sweep(${model} face-render ${model} COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/tests/test_face_render.py" $<TARGET_FILE:np-face-test>
        "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml"
        "${CMAKE_SOURCE_DIR}/tests/face-${model}-render.txt" --run)
    endif()
  endif()
endforeach()
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
  add_test(NAME face-assets-historic-emblems COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_hp_emblems.py")
  # The models of a family have the same keyboard; the Woodstocks also the HP-21's case. What the Woodstocks'
  # Compact views show.
  add_test(NAME faces-woodstock-family COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_woodstock_family.py")
  # What the Classic faces' Compact views show (the HP-55, 65 and 67).
  add_test(NAME faces-classic-compact COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_classic_compact.py")
  # The rotate-and-click press: the cap pivots on its front edge, the front legends stretched and
  # the cap shaded while pressed, no border line across the front (Woodstock, 19C, Spice, 65, 67,
  # Classic, Voyager and HP-41 default faces).
  # One face of each cap kind by default (the planted mutants always). The release run takes two faces
  # of each kind (four kinds of cap), every key of the four EVERY faces, and the pressed fronts of the same faces
  # (a pressed key's front stays darker than its top: tests/test_key_fronts.py, run by the same test).
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators")
    np_batch(face-key-pivot sample FIXTURE prepared-assets COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_key_pivot.py"
      $<TARGET_FILE:np-face-test> "${CMAKE_SOURCE_DIR}/build/all-calculators" 25-adaptive,35-adaptive,41cx-adaptive,10-adaptive
      15c-adaptive,41c-adaptive)
  else()
    np_skip_unprepared(face-key-pivot "${CMAKE_SOURCE_DIR}/build/all-calculators")
  endif()
  np_release_batch(face-key-pivot sample-of-each-kind FIXTURE prepared-assets COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_key_pivot.py"
    $<TARGET_FILE:np-face-test> "${CMAKE_SOURCE_DIR}/build/all-calculators"
    25-adaptive,34c-adaptive,35-adaptive,45-adaptive,10c-adaptive,15c-adaptive,41cx-adaptive,10-adaptive
    --every-key)
endif()
# The HP-10 prints into the face's paper (native/face.c "paper").
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
  np_prepared_test(embedded-paper-10-adaptive "${CMAKE_SOURCE_DIR}/build/all-calculators" COMMAND np-embedded-paper-test
    "${CMAKE_SOURCE_DIR}/build/all-calculators/10-adaptive/10.kml")
endif()
# The adaptive HP-19C too (its printer above the display).
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/19c-adaptive/19c.kml")
  add_executable(np-hp19c-error-display-test tests/hp19c_error_display.c)
  target_link_libraries(np-hp19c-error-display-test PRIVATE nonpareil_core)
  add_test(NAME hp19c-error-display COMMAND np-hp19c-error-display-test
    "${CMAKE_SOURCE_DIR}/build/all-calculators/19c-adaptive/19c.kml")
  if(Python3_Interpreter_FOUND)
    add_test(NAME embedded-paper-19c-adaptive COMMAND np-embedded-paper-test
      "${CMAKE_SOURCE_DIR}/build/all-calculators/19c-adaptive/19c.kml")
  endif()
endif()
# The 95C is adaptive-only and uses different key codes from the other Topcats.
set(face_95c "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/95c-adaptive/95c.face")
add_test(NAME face-pixels-95c COMMAND np-face-test hashes "${face_95c}"
  "${CMAKE_SOURCE_DIR}/tests/face-95c-pixels.txt")
# The adaptive HP-97's card band: from its A-E keys, as
# the web and Win32 compute it, clear of every key, switch and the display.
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/97-adaptive/97.kml")
  add_test(NAME card-band-97-adaptive COMMAND np-card-presentation-test --kml
    "${CMAKE_SOURCE_DIR}/build/all-calculators/97-adaptive/97.kml")
  if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
    np_sweep(97-default face-render 97-default COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/tests/test_face_render.py" $<TARGET_FILE:np-face-test>
      "${CMAKE_SOURCE_DIR}/build/all-calculators/97-adaptive/97.kml"
      "${CMAKE_SOURCE_DIR}/tests/face-97-render.txt")
  endif()
endif()
# The adaptive Topcats: the printer's paper in the face;
# the HP-95C too, through its own listing.
foreach(model 91 92 95c 97)
  if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
    np_prepared_test(embedded-paper-${model}-adaptive "${CMAKE_SOURCE_DIR}/build/all-calculators" COMMAND np-embedded-paper-test
      "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
  endif()
endforeach()
# The Default Topcat faces in Compact mode, which crops the top half of the paper: the paper
# inside the view, a printout's ink in it, the new line at the print line.
foreach(model 91 97)
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
    add_test(NAME embedded-paper-${model}-compact COMMAND np-embedded-paper-test --compact
      "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
  endif()
endforeach()
# The faceplate kept from the size left and the one painted ahead for
# the other orientation give a fresh paint's pixels; a paint ahead is waited for, stopped, bounded.
foreach(model 25c 41cx)
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
    add_test(NAME face-paint-ahead-${model} COMMAND np-face-test ahead
      "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml")
    # A paint ahead running while the UI thread presses keys, rotates, magnifies, shows the
    # keyboard mappings, changes the skin (the Android SIGSEGV: np_select_skin freed the faces it
    # painted) and stops it; more rounds by hand under NP_SANITIZE or TSan.
    add_test(NAME face-paint-ahead-stress-${model} COMMAND np-face-test ahead-stress
      "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}-adaptive/${model}.kml" 20)
  endif()
endforeach()
# Two faces in one KML: picking by window shape, rotation
# in place, mismatched pairs refused, with a synthetic portrait face and the 15C's own.
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml")
  add_test(NAME face-pair-15c COMMAND np-face-test pair
    "${CMAKE_SOURCE_DIR}/build/all-calculators/15c/15c.kml"
    "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/15c-adaptive")
endif()
# np_show_orientation, the orientation a calculator is reopened in.
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-adaptive/15c.kml")
  add_test(NAME face-show-orientation-15c COMMAND np-face-test show-orientation
    "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-adaptive/15c.kml")
endif()
# Every HP-65/67 card band lies inside the face's printed card window
# (stock and landscape, 100 % and 75 %), by the production band geometry.
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/67-landscape/67.kml")
  add_test(NAME card-window COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/check_card_window.py"
    --calculators "${CMAKE_SOURCE_DIR}/build/all-calculators" --sheet $<TARGET_FILE:np-card-geometry>)
endif()
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
  # Face design rules on fonts, glyphs and the HP-01 display
  # (doc/native/face-design-rules.md #2, #4, #5, #19): measured on the committed
  # face fonts and faces against the source fonts, each with its planted
  # violations, which must all be caught.
  foreach(rule heros keycap-symbols hp01-display hp01-jost)
    add_test(NAME face-rule-${rule} COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/tests/test_face_rules_fonts.py" ${rule})
    set_tests_properties(face-rule-${rule} PROPERTIES SKIP_RETURN_CODE 77)
  endforeach()
  # The e of eˣ is an e, not the DSE key's D.
  add_test(NAME face-legend-e COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_legend_e.py")
  # ≤ and ≥ with the equals bar parallel to the stroke above it.
  add_test(NAME face-le-ge-glyph COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_le_ge_glyph.py")
  # The 67's R↑/R↓ are the x≷y chevrons, not regular arrows.
  add_test(NAME face-67-arrows COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_67_arrows.py")
  # Compact mode hides the HP-65's, HP-67's and HP-55 landscape's chrome ring.
  add_test(NAME face-compact-chrome-ring COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_compact_chrome_ring.py" "${CMAKE_SOURCE_DIR}/build/all-calculators")
  # The Classics' landscape Compact views are symmetric about their key columns.
  add_test(NAME face-compact-classics COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_compact_classics.py" "${CMAKE_SOURCE_DIR}/build/all-calculators")
  # The Spice Compact views end above the nameplate bar.
  add_test(NAME face-compact-spice COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_compact_spice.py" "${CMAKE_SOURCE_DIR}/build/all-calculators")
  # The Woodstock landscape Compact views end short of the case's curved edge.
  add_test(NAME face-compact-woodstock COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_compact_woodstock.py" "${CMAKE_SOURCE_DIR}/build/all-calculators")
  # The 19C's portrait Compact view has room under the keys and no part of the memory script.
  add_test(NAME face-compact-19c COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_compact_19c.py" "${CMAKE_SOURCE_DIR}/build/all-calculators")
  set_tests_properties(face-le-ge-glyph face-67-arrows face-compact-chrome-ring face-compact-classics face-compact-spice face-compact-woodstock face-compact-19c PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME face-97-print-row COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_97_print_row.py")
  add_test(NAME face-80-compute-bold COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_80_compute_bold.py")
  # The HP-10's wider ⇧, centred arithmetic labels, M+ / M- signs.
  add_test(NAME face-10-keys COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_10_keys.py" $<TARGET_FILE:np-face-test>)
  foreach(model 35 45 55 70 80)
    np_sweep(${model}-landscape face-pixels ${model}-landscape COMMAND np-face-test hashes
      "${CMAKE_SOURCE_DIR}/pacs/adaptive/faces/${model}-adaptive/${model}-landscape.face"
      "${CMAKE_SOURCE_DIR}/tests/face-${model}-landscape-pixels.txt")
  endforeach()
endif()
add_executable(np-segment-coverage-test tests/segment_coverage.c native/segment_coverage.c)
target_include_directories(np-segment-coverage-test PRIVATE native)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR ANDROID)
 target_compile_definitions(np-segment-coverage-test PRIVATE NP_COVERAGE_ALLOC_FAILURE)
 target_link_options(np-segment-coverage-test PRIVATE -Wl,--wrap=calloc)
endif()
add_test(NAME segment-coverage COMMAND np-segment-coverage-test)
add_executable(np-display-coverage-test tests/display_coverage.c)
target_link_libraries(np-display-coverage-test PRIVATE nonpareil_core)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR ANDROID)
 target_compile_definitions(np-display-coverage-test PRIVATE NP_COVERAGE_ALLOC_FAILURE)
 target_link_options(np-display-coverage-test PRIVATE -Wl,--wrap=calloc)
endif()
foreach(skin IN LISTS prepared_models)
 get_filename_component(folder "${skin}" DIRECTORY)
 get_filename_component(folder_name "${folder}" NAME)
 np_model_family(family "${folder_name}")
 np_batch(display-coverage-${family} ${folder_name} COMMAND np-display-coverage-test "${skin}")
endforeach()
add_executable(np-coverage-prototype EXCLUDE_FROM_ALL tools/prototype_segment_coverage.c)
target_link_libraries(np-coverage-prototype PRIVATE nonpareil_core)
# These oracles use assertions for checked operations even in release builds.
foreach(target np-segment-coverage-test np-display-coverage-test np-coverage-prototype)
 if(MSVC)
  target_compile_options(${target} PRIVATE /UNDEBUG)
 else()
  target_compile_options(${target} PRIVATE -UNDEBUG)
 endif()
endforeach()

add_executable(np-v41-time-applications-test tests/v41_time_applications.c)
target_link_libraries(np-v41-time-applications-test PRIVATE nonpareil_core m)
# 41CX built-in Time ROM needs no third-party module; C/CV run with V41's
# TIME.MOD through tools/test_v41_time_applications.py.
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 foreach(case tone catalog pastdue interrupting noninterrupting timer setaf correct)
  np_batch(hp41-checks time-application-41cx-${case} COMMAND "${CMAKE_COMMAND}" -E env NP_CX_CATALOG=1
   $<TARGET_FILE:np-v41-time-applications-test> "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml" ${case} builtin)
 endforeach()
endif()
add_executable(np-v41-xmemory-applications-test tests/v41_xmemory_applications.c)
target_link_libraries(np-v41-xmemory-applications-test PRIVATE nonpareil_core m)
add_executable(np-v41-format-test tests/v41_format.c)
target_link_libraries(np-v41-format-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 add_test(NAME v41-debugger-presentation COMMAND np-v41-format-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
endif()
add_executable(np-module-utf8-test tests/module_utf8.c)
target_link_libraries(np-module-utf8-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME module-info-utf8 COMMAND np-module-utf8-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
endif()
# Tool for tools/compare_v41_placement.py (V41 first-fit vs physical ports).
add_executable(np-module-placement-probe tests/module_placement_probe.c)
target_link_libraries(np-module-placement-probe PRIVATE nonpareil_core)
add_executable(np-module-order-test tests/module_order.c)
target_link_libraries(np-module-order-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 add_test(NAME module-order-explicit-pages COMMAND np-module-order-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
endif()
add_executable(np-v41-examples-test tests/v41_examples.c)
target_link_libraries(np-v41-examples-test PRIVATE nonpareil_core)

add_executable(np-v41-cpu-conformance-test tests/v41_cpu_conformance.c)
target_link_libraries(np-v41-cpu-conformance-test PRIVATE nonpareil_core)
target_compile_options(np-v41-cpu-conformance-test PRIVATE -UNDEBUG)
foreach(model 41c 41cv 41cx)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(hp41-checks cpu-conformance-${model} COMMAND np-v41-cpu-conformance-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
 endif()
endforeach()
# Host-only test (POSIX mkdtemp); not built in the MinGW cross build.
if(NOT WIN32)
add_executable(np-v41-card-wand-test tests/v41_card_wand.c)
target_link_libraries(np-v41-card-wand-test PRIVATE nonpareil_core)
target_compile_options(np-v41-card-wand-test PRIVATE -UNDEBUG)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 np_batch(hp41-checks wand-duplicate COMMAND np-v41-card-wand-test duplicate
  "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml"
  "${CMAKE_SOURCE_DIR}/roms/41-modules/COUNTRIES.MOD" "${CMAKE_SOURCE_DIR}/roms/41-modules/WAND.MOD"
  "${CMAKE_SOURCE_DIR}/roms/41-modules/CARD-RDR.MOD")
endif()
foreach(model 41c 41cv 41cx)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(hp41-checks card-wand-${model} COMMAND np-v41-card-wand-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml"
   "${CMAKE_SOURCE_DIR}/roms/41-modules/CARD-RDR.MOD" "${CMAKE_SOURCE_DIR}/roms/41-modules/WAND.MOD")
 endif()
endforeach()
endif()

add_executable(np-hp41-card-reader-test tests/hp41_card_reader.c)
target_link_libraries(np-hp41-card-reader-test PRIVATE nonpareil_core)
foreach(model 41c 41cv 41cx)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(hp41-checks card-reader-${model} COMMAND np-hp41-card-reader-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml"
   "${CMAKE_SOURCE_DIR}/roms/41-modules/CARD-RDR.MOD"
   "${CMAKE_SOURCE_DIR}/tests/fixtures/hp41pm/unnamed.raw"
   "${CMAKE_SOURCE_DIR}/pacs/cards-hp67-standard/STD-01-1.xml"
   "${CMAKE_SOURCE_DIR}/pacs/cards-hp67-standard/STD-01-2.xml"
   "${CMAKE_SOURCE_DIR}/build/all-calculators/67/67.kml"
   "${CMAKE_SOURCE_DIR}/pacs/cards-hp65-aviation/manifest.xml"
   "${CMAKE_SOURCE_DIR}/pacs/cards-hp67-97-math/manifest.xml")
 endif()
endforeach()

add_executable(np-hp41-prgm-card-test tests/hp41_prgm_card.c)
target_link_libraries(np-hp41-prgm-card-test PRIVATE nonpareil_core)
foreach(model 41cv 41cx)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  np_batch(hp41-checks prgm-card-${model} COMMAND np-hp41-prgm-card-test
   "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml"
   "${CMAKE_SOURCE_DIR}/roms/41-modules/CARD-RDR.MOD")
 endif()
endforeach()

add_executable(np-hp41-card-table-test tests/hp41_card_table.c)
target_link_libraries(np-hp41-card-table-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml")
 set(np_card_table_args
  "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/ncd/41c/82104a.mod"
  "${CMAKE_SOURCE_DIR}/build/all-calculators/67/67.kml" "${CMAKE_SOURCE_DIR}/build/all-calculators/97/97.kml"
  "${CMAKE_SOURCE_DIR}/tests/fixtures/hp41-card-table.tsv")
 add_test(NAME hp41-card-table COMMAND np-hp41-card-table-test ${np_card_table_args} --sample)
 set_tests_properties(hp41-card-table PROPERTIES LABELS "hp41;programs" TIMEOUT 300)
 np_release_batch(hp41-card-table remaining COMMAND np-hp41-card-table-test ${np_card_table_args} --remaining)
endif()

add_executable(np-paused-display-test tests/paused_display_restore.c)
target_link_libraries(np-paused-display-test PRIVATE nonpareil_core)
file(GLOB_RECURSE paused_display_skins "${CMAKE_SOURCE_DIR}/build/all-calculators/*.kml")
foreach(skin ${paused_display_skins})
 get_filename_component(folder "${skin}" DIRECTORY)
 get_filename_component(model "${skin}" NAME_WE)
 get_filename_component(folder "${folder}" NAME)
 if(folder STREQUAL model OR folder STREQUAL "10-adaptive")   # the HP-10 has only its Default face
  np_model_family(family "${model}")
  np_batch(paused-display-${family} ${model} COMMAND np-paused-display-test "${skin}")
 endif()
endforeach()
if(UNIX AND NOT EMSCRIPTEN)
 add_executable(np-v41-timer-application-test tests/v41_timer_application.c)
 target_link_libraries(np-v41-timer-application-test PRIVATE nonpareil_core)
 # The alarm uses simulated time. tools/test_v41_timer_native.py also
 # measures host pacing and suspension, which need an idle machine.
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
  add_test(NAME v41-timer-alarm COMMAND np-v41-timer-application-test
    "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml" builtin message-alarm)
 endif()
endif()

# tools/test_v41_41z_native.py needs a specific 41Z ROM absent from this tree.
add_executable(np-v41-41z-application-test tests/v41_41z_application.c)
target_link_libraries(np-v41-41z-application-test PRIVATE nonpareil_core)
add_executable(np-time-closure-test tests/time_closure.c)
target_link_libraries(np-time-closure-test PRIVATE nonpareil_core)
add_executable(np-win32-timer-delta-test tests/win32_timer_delta.c)
target_link_libraries(np-win32-timer-delta-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 add_test(NAME time-closure-30-day COMMAND np-time-closure-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 add_test(NAME win32-timer-delta COMMAND np-win32-timer-delta-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
endif()
find_program(NP_JAVAC javac)
find_program(NP_JAVA java)
# macOS ships /usr/bin/javac and /usr/bin/java stubs that fail until a JDK is installed.
if(APPLE AND NP_JAVAC)
 execute_process(COMMAND "${NP_JAVAC}" -version RESULT_VARIABLE np_javac_ok OUTPUT_QUIET ERROR_QUIET)
 if(NOT np_javac_ok EQUAL 0)
  set(NP_JAVAC "NP_JAVAC-NOTFOUND" CACHE FILEPATH "Java compiler" FORCE)
 endif()
endif()
if(APPLE AND NP_JAVA)
 execute_process(COMMAND "${NP_JAVA}" -version RESULT_VARIABLE np_java_ok OUTPUT_QUIET ERROR_QUIET)
 if(NOT np_java_ok EQUAL 0)
  set(NP_JAVA "NP_JAVA-NOTFOUND" CACHE FILEPATH "Java runtime" FORCE)
 endif()
endif()
if(NP_JAVAC AND NP_JAVA AND Python3_EXECUTABLE)
 add_test(NAME android-time-continuity-policy COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_time_continuity.py")
 # When the Android app saves the calculator in front: after a quiet moment, not while a program runs.
 add_test(NAME android-quiet-save COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_android_quiet_save.py")
 add_test(NAME android-state-backups COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_android_state_backups.py")
 add_test(NAME android-paper-cells COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_android_paper_cells.py")
elseif(Python3_EXECUTABLE AND NOT CMAKE_CROSSCOMPILING)
 np_no_tool("no JDK (javac and java)" android-time-continuity-policy android-quiet-save android-state-backups android-paper-cells)
endif()
if(NOT CMAKE_CROSSCOMPILING AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/models.json")
 find_program(NP_NODE_EXECUTABLE node)
 if(NP_NODE_EXECUTABLE)
  add_test(NAME web-dm-style-selection COMMAND "${NP_NODE_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/dm_web_selection.cjs" "${CMAKE_SOURCE_DIR}/web/app.js"
   "${CMAKE_SOURCE_DIR}/build/runtime")
 else()
  np_no_tool("no node" web-dm-style-selection)
 endif()
endif()
if(NOT CMAKE_CROSSCOMPILING)
 find_program(NP_NODE_EXECUTABLE node)
 if(NP_NODE_EXECUTABLE)
  # Two tabs on one model; the second keeps nothing over the first.
  add_test(NAME web-keeper COMMAND "${NP_NODE_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/web_keeper.cjs" "${CMAKE_SOURCE_DIR}/web/app.js")
  # The browser's whole frame time reaches the core, so the HP-41 and HP-75 clocks catch up.
  add_test(NAME web-frame-elapsed COMMAND "${NP_NODE_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/web_frame_elapsed.cjs" "${CMAKE_SOURCE_DIR}/web/app.js")
  # "Clock from the computer" is one setting for the HP-41 and the HP-75.
  add_test(NAME web-host-clock COMMAND "${NP_NODE_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/web_host_clock.cjs" "${CMAKE_SOURCE_DIR}/web/app.js")
  # A tap on a page that stood still does not latch its key; a real long press does.
  add_test(NAME web-long-press COMMAND "${NP_NODE_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/web_long_press.cjs" "${CMAKE_SOURCE_DIR}/web/app.js")
  # A module file with spaces or brackets in its name loads, under a plain name of the page's own.
  add_test(NAME web-module-names COMMAND "${NP_NODE_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/web_module_names.cjs" "${CMAKE_SOURCE_DIR}/web/app.js")
  # Sound created on a touch (no gesture yet) or suspended by the phone starts at the next gesture.
  add_test(NAME web-audio-resume COMMAND "${NP_NODE_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/web_audio_resume.cjs" "${CMAKE_SOURCE_DIR}/web/app.js")
  # When the web version keeps its session: after a quiet moment, never while a program runs or a key is held.
  add_test(NAME web-session-timer COMMAND "${NP_NODE_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/web_session_timer.cjs" "${CMAKE_SOURCE_DIR}/web/app.js")
 else()
  np_no_tool("no node" web-keeper web-frame-elapsed web-host-clock web-long-press web-module-names web-audio-resume web-session-timer)
 endif()
endif()
if(NOT CMAKE_CROSSCOMPILING AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/models.json")
 if(NP_JAVAC AND NP_JAVA AND Python3_Interpreter_FOUND)
  add_test(NAME android-dm-style-selection COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/test_dm_android.py" "${CMAKE_SOURCE_DIR}/build/all-calculators"
   "${NP_JAVAC}" "${NP_JAVA}")
 elseif(Python3_Interpreter_FOUND)
  np_no_tool("no JDK (javac and java)" android-dm-style-selection)
 endif()
endif()
add_executable(np-timer-catchup-test tests/timer_catchup.c)
target_link_libraries(np-timer-catchup-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 add_test(NAME timer-elapsed-catchup COMMAND np-timer-catchup-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
endif()

# Assertion-based test oracles must stay active in MinSizeRel/Release builds;
# with NDEBUG their checks (and any work inside assert()) would silently vanish.
foreach(target np-assembler-symbols-test np-module-info-test np-rollover-test
        np-register-rows-test np-model-test np-win32-presentation-test
        np-trace-test np-win32-paste-policy-test np-paste-special-models-test np-menu-separators-test
        np-paper-png-test np-icon-raster-test np-aspect-sizing-test np-back-window-test
        np-paper-text-test np-known-resume-test np-win32-paste-timing-test)
 if(TARGET ${target})
  if(MSVC)
   target_compile_options(${target} PRIVATE /UNDEBUG)
  else()
   target_compile_options(${target} PRIVATE -UNDEBUG)
  endif()
 endif()
endforeach()

# Dependency-free resampler tests exercise the same implementation as Win32.
add_executable(np-resample-test tests/resample.c native/resample.c)
target_include_directories(np-resample-test PRIVATE native)
if(NOT WIN32)
 target_link_libraries(np-resample-test PRIVATE m)
endif()
if(MSVC)
 target_compile_options(np-resample-test PRIVATE /UNDEBUG)
else()
 target_compile_options(np-resample-test PRIVATE -UNDEBUG)
endif()
add_test(NAME resample-quality COMMAND np-resample-test quality)
add_test(NAME resample-incremental COMMAND np-resample-test incremental)
add_test(NAME resample-performance COMMAND np-resample-test performance)
set_tests_properties(resample-performance PROPERTIES TIMEOUT 20 RUN_SERIAL TRUE)
if(NOT WIN32 AND NOT ANDROID AND NOT EMSCRIPTEN)
 add_executable(np-win32-scaling-settings-test tests/win32_scaling_settings.c)
 target_link_libraries(np-win32-scaling-settings-test PRIVATE nonpareil_core)
 target_compile_options(np-win32-scaling-settings-test PRIVATE -UNDEBUG)
 add_test(NAME win32-scaling-settings COMMAND np-win32-scaling-settings-test)
endif()
# 0.14 Win32 UX policy (portable headers; host checks, no window).
# The ROM-less skin fixture uses a POSIX shell and mkdtemp.
if(UNIX AND NOT EMSCRIPTEN)
 add_executable(np-win32-ux-policy-test tests/win32_ux_policy.c)
 target_link_libraries(np-win32-ux-policy-test PRIVATE nonpareil_core)
 target_compile_options(np-win32-ux-policy-test PRIVATE -UNDEBUG)
 target_compile_definitions(np-win32-ux-policy-test PRIVATE NP_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
 add_executable(np-win32-settings-policy-test tests/win32_settings_policy.c)
 target_link_libraries(np-win32-settings-policy-test PRIVATE nonpareil_core)
 target_compile_options(np-win32-settings-policy-test PRIVATE -UNDEBUG)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
  add_test(NAME win32-ux-policy COMMAND np-win32-ux-policy-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
  # Paired rotations need both stock orientations of the 35, 67 and 97.
  add_test(NAME win32-settings-policy COMMAND np-win32-settings-policy-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
 endif()
endif()
add_executable(np-pause-notice-test tests/pause_notice.c)
target_link_libraries(np-pause-notice-test PRIVATE nonpareil_core)
target_compile_options(np-pause-notice-test PRIVATE -UNDEBUG)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 add_test(NAME pause-notice COMMAND np-pause-notice-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
# 0.16: loads an external (old or upstream) skin onto a packaged
# adaptive calculator; tools/external_skins.py drives it (no CTest: the skins
# come from the upstream release tags, not from this tree).
add_executable(np-skin-load tests/skin_load.c)
target_link_libraries(np-skin-load PRIVATE nonpareil_core)
# Bars of a 0.78/0.79 skin are drawn at the size the skin gives.
add_executable(np-skin-bars-test tests/skin_bars.c)
target_link_libraries(np-skin-bars-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/35/35.kml")
 add_test(NAME skin-bars COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_skin_bars.py"
          $<TARGET_FILE:np-skin-bars-test> "${CMAKE_SOURCE_DIR}/build/all-calculators/35/35.kml")
endif()
# Every switch position a 0.78/0.79 skin places on the picture can be clicked.
add_executable(np-switch-positions-test tests/switch_positions.c)
target_link_libraries(np-switch-positions-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/35/35.kml")
 add_test(NAME switch-positions COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_switch_positions.py"
          $<TARGET_FILE:np-switch-positions-test> "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
# The HP-67 blinks its decimal point during -x-; pauses and errors look as before.
add_executable(np-pause-point-test tests/pause_point.c)
target_link_libraries(np-pause-point-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/67/67.kml")
 add_test(NAME pause-point COMMAND np-pause-point-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
# The shared KML parser accepts the Nonpareil 0.78/0.79 grammar.
add_executable(np-kml-grammar-test tests/kml_grammar.c)
target_link_libraries(np-kml-grammar-test PRIVATE nonpareil_core)
target_compile_options(np-kml-grammar-test PRIVATE -UNDEBUG)
add_test(NAME kml-grammar COMMAND np-kml-grammar-test)
add_executable(np-back-diagram-test tests/back_diagram.c)
target_link_libraries(np-back-diagram-test PRIVATE nonpareil_core m)
# The back label as Windows paints it at a client size (the live check,
# tools/compare_win32_back.py).
# Help > Show Keyboard Mappings on every painted face of the prepared tree: the
# Default faces and every variant of theirs (DM-style, Blank Nut, old, the 35's versions, the
# HP-01's colors, the HP-75C's Large Screen ...), the names from the input path; a board's own keys
# (the Laitram XQ2). Not offered where there are no keys (the HP-75C's collapsed Large Screen,
# named here so that no other face can drop out unseen) or on a bitmap skin.
add_executable(np-keymap-labels-test tests/keymap_labels.c)
target_link_libraries(np-keymap-labels-test PRIVATE nonpareil_core m)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-adaptive/15c.kml")
  set(np_keyless_kmls "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-large-collapsed/75c.kml")
  file(GLOB np_variant_kmls "${CMAKE_SOURCE_DIR}/build/all-calculators/*-*/*.kml")
  set(np_painted_kmls)
  set(np_keyless_args)
  foreach(kml IN LISTS np_variant_kmls)
    file(STRINGS "${kml}" np_face_line REGEX "^[ \t]*face[ \t]+\"" LIMIT_COUNT 1)
    if(NOT np_face_line)
      continue()                     # a bitmap skin
    endif()
    if(kml IN_LIST np_keyless_kmls)
      list(APPEND np_keyless_args --none "${kml}")
    else()
      list(APPEND np_painted_kmls "${kml}")
    endif()
  endforeach()
  list(SORT np_painted_kmls)
  add_test(NAME keymap-labels COMMAND np-keymap-labels-test ${np_painted_kmls} ${np_keyless_args})
  set(np_keymap_unlabelled)
  if(NOT NP_TEST_MODEL_SUFFIX)
    list(APPEND np_keymap_unlabelled --none "${CMAKE_SOURCE_DIR}/build/all-calculators/35/35.kml")
  endif()
  add_test(NAME keymap-labels-board COMMAND np-keymap-labels-test
    --board "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv-adaptive/41cv.kml"
            "${CMAKE_SOURCE_DIR}/nui/overlays/41/3rd-party/laitram-xq2.nov"
    ${np_keymap_unlabelled})
endif()
add_executable(np-overlay-test tests/overlay.c)
target_link_libraries(np-overlay-test PRIVATE nonpareil_core m)
target_compile_options(np-overlay-test PRIVATE -UNDEBUG)
# The overlays are files, listed by this index (tools/overlay_library.py).
target_compile_definitions(np-overlay-test PRIVATE NP_OVERLAY_INDEX="${CMAKE_SOURCE_DIR}/nui/overlays/overlays.xml")
# The overlay format, every built-in overlay on every 41 face, and the app's View > Overlay choices.
set(NP_OVERLAY_FACES)
foreach(m IN ITEMS 41c 41cv 41cx)
  foreach(v IN ITEMS adaptive blanknut)
    set(folder "${CMAKE_SOURCE_DIR}/build/all-calculators/${m}-${v}")
    file(GLOB faces "${folder}/*.face")
    list(APPEND NP_OVERLAY_FACES ${faces})
  endforeach()
endforeach()
add_test(NAME overlay-parse COMMAND np-overlay-test parse)
set(NP_OVERLAY_SCALE_TEST "${CMAKE_CURRENT_BINARY_DIR}/overlay-scale")
configure_file(tests/fixtures/overlay-scale.face "${NP_OVERLAY_SCALE_TEST}/overlay-scale.face" COPYONLY)
configure_file(pacs/adaptive/faces/41c-adaptive/NonpareilHeros-41c.ttf
  "${NP_OVERLAY_SCALE_TEST}/NonpareilHeros-41c.ttf" COPYONLY)
# A keyboard font without the 41's keycap glyphs: an overlay's legend falls back to the app's own.
configure_file(pacs/adaptive/faces/65-adaptive/NonpareilHeros-Medium-65.ttf "${NP_OVERLAY_SCALE_TEST}/NonpareilHeros-Medium-65.ttf" COPYONLY)
add_test(NAME overlay-scale COMMAND np-overlay-test scale "${NP_OVERLAY_SCALE_TEST}/overlay-scale.face")
np_prepared_test(overlay-builtins "${CMAKE_SOURCE_DIR}/build/all-calculators" COMMAND np-overlay-test builtins ${NP_OVERLAY_FACES})
if(EXISTS "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/41c-adaptive/41c.face")
  add_test(NAME overlay-frames COMMAND np-overlay-test frames
    "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/41c-adaptive/41c.face"
    "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/41c-adaptive/41c-landscape.face")
endif()
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
  np_prepared_test(overlay-app-41cx "${CMAKE_SOURCE_DIR}/build/all-calculators" COMMAND np-overlay-test app "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx-adaptive/41cx.kml"
    "${CMAKE_SOURCE_DIR}/roms/41-modules/ADVANTAGE.MOD" "${CMAKE_SOURCE_DIR}/roms/41-modules/SERVICE.MOD")
  # The Voyagers' overlays on the 15C's faces and on the app.
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-adaptive/15c.kml")
    add_test(NAME overlay-voyager COMMAND np-overlay-test voyager
      "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-adaptive/15c.kml"
      "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-adaptive/15c.face"
      "${CMAKE_SOURCE_DIR}/build/all-calculators/15c-adaptive/15c-portrait.face")
  endif()
  # The Laitram XQ2, an overlay with a board of its own (16 buttons over the whole keyboard),
  # pressed through the app with its module; on the Default HP-41CV.
  if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv-adaptive/41cv.kml")
    add_test(NAME overlay-board COMMAND np-overlay-test board
      "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv-adaptive/41cv.kml"
      "${CMAKE_SOURCE_DIR}/roms/41-modules/Laitram-XQ2.mod")
  endif()
  # A user's index: an overlay added to it shows up and is read when chosen; a bad index is refused.
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/overlay-library")
  np_prepared_test(overlay-library "${CMAKE_SOURCE_DIR}/build/all-calculators" COMMAND np-overlay-test library "${CMAKE_CURRENT_BINARY_DIR}/overlay-library"
    "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx-adaptive/41cx.kml")
endif()
if(Python3_Interpreter_FOUND)
  # Skipped, saying so, when the interpreter has no numpy or fontTools for the generators.
  np_release_batch(generated-current overlay-sources SKIP 77 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_overlays.py")
  # Every built-in overlay fits the 41's layouts.
  # Four of the twelve 41 layouts (a plain, a landscape, a blank-nut and a blank-nut landscape one, across the
  # three models); overlay-builtins runs every one by default.
  set(NP_OVERLAY_FIT_FACES)
  foreach(face IN ITEMS 41c-adaptive/41c 41cv-adaptive/41cv-landscape 41cx-blanknut/41cx-blanknut
      41cv-blanknut/41cv-blanknut-landscape)
    list(APPEND NP_OVERLAY_FIT_FACES "${CMAKE_SOURCE_DIR}/build/all-calculators/${face}.face")
  endforeach()
  np_release_batch(overlay overlay-fit COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_overlay_fit.py"
    "$<TARGET_FILE:np-overlay-test>" ${NP_OVERLAY_FIT_FACES})
  add_test(NAME overlay-boxes COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_overlay_boxes.py"
    "$<TARGET_FILE:np-overlay-test>")
  set_tests_properties(overlay-boxes PROPERTIES SKIP_RETURN_CODE 77)
endif()
add_executable(np-overlay-dump tests/overlay_dump.c)
target_link_libraries(np-overlay-dump PRIVATE nonpareil_core m)
add_executable(np-back-dump EXCLUDE_FROM_ALL tests/back_dump.c)
target_link_libraries(np-back-dump PRIVATE nonpareil_core m)
target_compile_options(np-back-diagram-test PRIVATE -UNDEBUG)
target_compile_definitions(np-back-diagram-test PRIVATE NP_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME back-diagram COMMAND np-back-diagram-test)
set_tests_properties(back-diagram PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
add_executable(np-hp41-ports-test tests/hp41_ports.c)
target_link_libraries(np-hp41-ports-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/modules/QUADMEM.MOD")
 add_test(NAME hp41-ports COMMAND np-hp41-ports-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
# Help > HP Documentation's entries for a model, a card and modules.
add_executable(np-hp-docs-test tests/hp_docs.c)
target_link_libraries(np-hp-docs-test PRIVATE nonpareil_core)
target_compile_options(np-hp-docs-test PRIVATE -UNDEBUG)
add_test(NAME hp-docs COMMAND np-hp-docs-test)
# The 82184A Plotter Module: without HP-IL, on an empty loop, and with an HP 7470A on it.
add_executable(np-hp41-plotter-test tests/hp41_plotter.c tests/hpil_ildev.c tests/hpil_disc.c)
target_link_libraries(np-hp41-plotter-test PRIVATE nonpareil_core)
if(WIN32)
 target_link_libraries(np-hp41-plotter-test PRIVATE ws2_32)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/modules/PLOTTER.MOD")
 foreach(np_plotter none.41cx empty.41cx empty.41cv plotter.41cx)
  string(REPLACE "." ";" np_plotter_case "${np_plotter}")
  list(GET np_plotter_case 0 np_plotter_mode)
  list(GET np_plotter_case 1 np_plotter_model)
  add_test(NAME hp41-plotter-${np_plotter_mode}-${np_plotter_model} COMMAND np-hp41-plotter-test ${np_plotter_mode}
   "${CMAKE_SOURCE_DIR}/build/all-calculators/${np_plotter_model}/${np_plotter_model}.kml" "${CMAKE_SOURCE_DIR}/build/all-calculators/modules")
  set_tests_properties(hp41-plotter-${np_plotter_mode}-${np_plotter_model} PROPERTIES TIMEOUT 300)
 endforeach()
endif()
# The HP-41 Modules Browser catalog, drop-downs and recents.
add_executable(np-hp41-module-browser-test tests/hp41_module_browser.c)
target_link_libraries(np-hp41-module-browser-test PRIVATE nonpareil_core)
target_compile_options(np-hp41-module-browser-test PRIVATE -UNDEBUG)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/modules/QUADMEM.MOD")
 add_test(NAME hp41-module-browser COMMAND np-hp41-module-browser-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
add_executable(np-hp41-module-run-test tests/hp41_module_run.c)
target_link_libraries(np-hp41-module-run-test PRIVATE nonpareil_core m)
target_compile_options(np-hp41-module-run-test PRIVATE -UNDEBUG)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/modules/CCD.MOD")
 add_test(NAME hp41-module-run COMMAND np-hp41-module-run-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv${NP_TEST_MODEL_SUFFIX}/41cv.kml"
  "${CMAKE_SOURCE_DIR}/build/all-calculators/modules")
 set_tests_properties(hp41-module-run PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
if(Python3_EXECUTABLE)
  add_test(NAME hp41-module-browser-catalog COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/hp41_module_browser.py" --check)
  # Native/hp_docs_data.c is current with doc/hp-documentation.tsv, and every row names real models, pacs and modules.
  add_test(NAME hp-docs-table COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/hp_docs.py" --check)
  # The modules converted from .ROM images convert again to the bundled files.
  add_test(NAME hp41-rom2mod COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/hp41_rom2mod.py" --check)
endif()
# A .ROM image picked with "From file..." is converted (native/hp41_rom.c) and loads.
add_executable(np-hp41-rom-load-test tests/hp41_rom_load.c)
target_link_libraries(np-hp41-rom-load-test PRIVATE nonpareil_core m)
target_compile_options(np-hp41-rom-load-test PRIVATE -UNDEBUG -Wno-format-truncation)
if(Python3_EXECUTABLE AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/modules/SANDBOX.MOD")
 add_test(NAME hp41-rom-load COMMAND np-hp41-rom-load-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv${NP_TEST_MODEL_SUFFIX}/41cv.kml"
  "${CMAKE_SOURCE_DIR}/build/all-calculators/modules" "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/hp41_rom2mod.py"
  "${CMAKE_BINARY_DIR}/hp41-rom-load")
 set_tests_properties(hp41-rom-load PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
# Every bundled third-party module validates, plugs in and comes out.
add_executable(np-hp41-module-load-test tests/hp41_module_load.c)
target_link_libraries(np-hp41-module-load-test PRIVATE nonpareil_core m)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/modules/CCD.MOD")
 add_test(NAME hp41-module-load COMMAND np-hp41-module-load-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cv${NP_TEST_MODEL_SUFFIX}/41cv.kml"
  "${CMAKE_SOURCE_DIR}/build/all-calculators/modules")
 set_tests_properties(hp41-module-load PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
add_executable(np-continuous-memory-test tests/continuous_memory.c)
target_link_libraries(np-continuous-memory-test PRIVATE nonpareil_core)
target_compile_options(np-continuous-memory-test PRIVATE -UNDEBUG)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/29c/29c.kml")
 add_test(NAME continuous-memory-first-start COMMAND np-continuous-memory-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
 set_tests_properties(continuous-memory-first-start PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
add_executable(np-hp41-module-memory-test tests/hp41_module_memory.c)
target_link_libraries(np-hp41-module-memory-test PRIVATE nonpareil_core m)
target_compile_options(np-hp41-module-memory-test PRIVATE -UNDEBUG)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/modules/QUADMEM.MOD")
 add_test(NAME hp41-module-memory COMMAND np-hp41-module-memory-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
endif()
# The printer paper keeps its contents across module
# changes, Open State and File/New (the paper is the printer's, not the core's).
add_executable(np-hp41-module-paper-test tests/hp41_module_paper.c)
target_link_libraries(np-hp41-module-paper-test PRIVATE nonpareil_core m)
target_compile_options(np-hp41-module-paper-test PRIVATE -UNDEBUG)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/modules/QUADMEM.MOD")
 add_test(NAME hp41-module-paper COMMAND np-hp41-module-paper-test "${CMAKE_SOURCE_DIR}/build/all-calculators")
 set_tests_properties(hp41-module-paper PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
# The 34 third-party HP-41 modules bundled first on the real 41C, 41CV
# and 41CX, one module and model per process (a module's own ROM code runs when
# the calculator is turned on with it in).
add_executable(np-hp41-module-catalog-test tests/hp41_module_catalog.c)
target_link_libraries(np-hp41-module-catalog-test PRIVATE nonpareil_core m)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/modules/PPC.MOD" AND Python3_Interpreter_FOUND)
 # One per mode plus both known illegal opcodes. Across both tiers every
 # catalog fixture runs once on each of the 41C, CV and CX.
 set(np_catalog_sample PPC.MOD CCD.MOD SMATH44_4x4.MOD OSX_BS4X.MOD LIBRARY4.MOD AECROM.MOD 41Z_BS_2X2.MOD)
 set(np_catalog_command "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_hp41_module_catalog.py"
  --binary $<TARGET_FILE:np-hp41-module-catalog-test> --models "${CMAKE_SOURCE_DIR}/build/all-calculators")
 if(NP_TEST_MODEL_SUFFIX)
   list(APPEND np_catalog_command --default-faces)
 endif()
 np_batch(hp41-module-catalog sample COMMAND ${np_catalog_command} --only ${np_catalog_sample})
 np_release_batch(hp41-module-catalog remaining COMMAND ${np_catalog_command} --exclude ${np_catalog_sample})
endif()
add_executable(np-hp41-program-catalog-test tests/hp41_program_catalog.c)
target_link_libraries(np-hp41-program-catalog-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 add_test(NAME hp41-program-catalog COMMAND np-hp41-program-catalog-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 set_tests_properties(hp41-program-catalog PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()

# Under AddressSanitizer/UBSan the longest HP-67/97 games-pac stamp oracle
# (GM12) took 914 s alone and 1427-1800+ s under parallel load, against the
# 1800 s default the gates pass to ctest. Sanitizer builds only.
if(CMAKE_C_FLAGS MATCHES "-fsanitize" AND TEST card-stamp-games-GM12)
 set_tests_properties(card-stamp-games-GM12 PROPERTIES TIMEOUT 3600)
endif()

# CPU and peripheral regression tests with prepared calculator models.
foreach(np_case crc_card_resume hyster_card_resume classic_latch_resume phineas_read_resume
                hp19c_bank_breakpoint classic_installed_ram hp41_final_data_track
                hpil_pending_idy voyager_blink_resume voyager_display_map)
 string(REPLACE "_" "-" np_name "${np_case}")
 add_executable(np-${np_name}-test tests/${np_case}.c)
 target_link_libraries(np-${np_name}-test PRIVATE nonpareil_core)
endforeach()
function(np_core_regression name target kml)
 np_prepared_test(${name} "${CMAKE_SOURCE_DIR}/build/all-calculators/${kml}.kml" COMMAND np-${target}-test
  "${CMAKE_SOURCE_DIR}/build/all-calculators/${kml}.kml" ${ARGN})
endfunction()
np_core_regression(crc-card-protect crc-card-resume 97${NP_TEST_MODEL_SUFFIX}/97 protect)
np_core_regression(crc-card-resume crc-card-resume 97${NP_TEST_MODEL_SUFFIX}/97 resume)
np_core_regression(crc-card-power crc-card-resume 97-adaptive/97 power)
np_core_regression(classic-ram-resume classic-latch-resume 55${NP_TEST_MODEL_SUFFIX}/55 ram)
np_core_regression(classic-key-resume classic-latch-resume 55${NP_TEST_MODEL_SUFFIX}/55 key)
# HP-55 holes are read-only in the inspector, with legacy words preserved on disk.
np_core_regression(classic-installed-ram classic-installed-ram 55${NP_TEST_MODEL_SUFFIX}/55)
np_core_regression(classic-legacy-ram classic-installed-ram 55${NP_TEST_MODEL_SUFFIX}/55 legacy)
np_core_regression(phineas-read-resume phineas-read-resume 41cx${NP_TEST_MODEL_SUFFIX}/41cx)
np_core_regression(voyager-blink-resume voyager-blink-resume 15c${NP_TEST_MODEL_SUFFIX}/15c)
np_core_regression(voyager-display-map voyager-display-map 15c${NP_TEST_MODEL_SUFFIX}/15c "${CMAKE_SOURCE_DIR}/build/all-calculators/10c${NP_TEST_MODEL_SUFFIX}/10c.kml")
np_core_regression(hyster-card-resume hyster-card-resume 41cx${NP_TEST_MODEL_SUFFIX}/41cx "${CMAKE_SOURCE_DIR}/ncd/41c/82104a.mod")
np_core_regression(hp41-final-data-track hp41-final-data-track 41cx${NP_TEST_MODEL_SUFFIX}/41cx "${CMAKE_SOURCE_DIR}/ncd/41c/82104a.mod")
np_core_regression(hp19c-bank-breakpoint hp19c-bank-breakpoint 19c${NP_TEST_MODEL_SUFFIX}/19c)
np_core_regression(hpil-pending-idy hpil-pending-idy 41cx${NP_TEST_MODEL_SUFFIX}/41cx "${CMAKE_SOURCE_DIR}/roms/41-modules/HPIL.MOD")

# Give every test a private working directory. Many oracles write fixed-name
# scratch files (e.g. rollover-test.nst) into the current directory, and the
# per-model instances of one executable race on them under parallel CTest.
get_property(np_all_tests DIRECTORY PROPERTY TESTS)
foreach(np_test IN LISTS np_all_tests)
 get_test_property(${np_test} WORKING_DIRECTORY np_test_wd)
 if(NOT np_test_wd)
  set(np_test_wd "${CMAKE_BINARY_DIR}/test-work/${np_test}")
  file(MAKE_DIRECTORY "${np_test_wd}")
  set_tests_properties(${np_test} PROPERTIES WORKING_DIRECTORY "${np_test_wd}")
 endif()
endforeach()
# RUN_SERIAL is kept only for tests that need the machine to themselves:
# wall-clock budgets (resample-performance, trace-*), the HP-01
# watch's real-time clock (cricket-*), and host sockets, pseudo-terminals and
# timers (hp41-hpil, -tcp, -mass-storage and -dev-scope, whose peer thread serves frames on
# wall time; hp41-infrared, thermal-printer-*, timer-continuity,
# module-title-timer-persistence). hp41-hpil-virtual and hp41-hpil-serial run the emulation by
# cycles against an in-process peer on an ephemeral loopback port or a private pseudo-terminal:
# they take the hpil-host-link lock (so they never run together) instead of the whole machine. Every other test runs deterministic
# emulation in its private directory above; the RUN_SERIAL marks they carried
# from before these directories existed held CTest to one test at a time for
# about two thirds of the suite's wall time. Face app resize budgets use
# thread CPU time. For strict benchmarking on a quiet host, run
# NP_PERF_STRICT=1 ctest --test-dir <build> -j1 -R '^face-app-'.
# Host-only: it drives an HP-IL TCP peer with BSD sockets and select(), which
# the WASM core compiles out (like np-hpil-tcp-test in the host-only block).
if(NOT EMSCRIPTEN)
add_executable(np-hpil-mass-storage-test tests/hpil_mass_storage.c tests/hpil_disc.c)
target_link_libraries(np-hpil-mass-storage-test PRIVATE nonpareil_core)
target_include_directories(np-hpil-mass-storage-test PRIVATE tests)
find_package(Threads REQUIRED)
target_link_libraries(np-hpil-mass-storage-test PRIVATE Threads::Threads)
if(WIN32)
 target_link_libraries(np-hpil-mass-storage-test PRIVATE ws2_32)
endif()
find_program(NP_LIFUTILS lifutils)
if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 set(np_lifutils_arg)
 if(NP_LIFUTILS)
  set(np_lifutils_arg --lifutils "${NP_LIFUTILS}")
 endif()
 add_test(NAME hp41-hpil-mass-storage COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_hpil_mass_storage.py"
  --binary $<TARGET_FILE:np-hpil-mass-storage-test> --kml "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml"
  --module "${CMAKE_SOURCE_DIR}/roms/41-modules/HPIL.MOD" --output "${CMAKE_BINARY_DIR}/hpil-mass-storage" ${np_lifutils_arg})
 set_tests_properties(hp41-hpil-mass-storage PROPERTIES RUN_SERIAL TRUE TIMEOUT 600)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/hpil-dev-scope")
 add_test(NAME hp41-hpil-dev-scope COMMAND np-hpil-mass-storage-test "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml"
  "${CMAKE_SOURCE_DIR}/roms/41-modules/HPIL.MOD" "${CMAKE_BINARY_DIR}/hpil-dev-scope" "${CMAKE_SOURCE_DIR}/roms/41-modules/HPIL-DEV.MOD")
 set_tests_properties(hp41-hpil-dev-scope PROPERTIES RUN_SERIAL TRUE TIMEOUT 300 PASS_REGULAR_EXPRESSION "hpil dev scope: PASS")
endif()
endif()
add_executable(np-hepax-memory-test tests/hepax_memory.c)
target_link_libraries(np-hepax-memory-test PRIVATE nonpareil_core)
set(NP_V41_MODULES "" CACHE PATH "Optional V41 R9O MOD directory for the HEPAX memory test")
if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/41cx/41cx.kml")
 set(hepax_test_modules "${CMAKE_SOURCE_DIR}/build/all-calculators/modules")
 if(NP_V41_MODULES)
  set(hepax_test_modules "${NP_V41_MODULES}")
 endif()
 add_test(NAME hepax-memory-modules COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_hepax_memory.py"
  --binary $<TARGET_FILE:np-hepax-memory-test> --models "${CMAKE_SOURCE_DIR}/build/all-calculators"
  --modules "${hepax_test_modules}" --output "${CMAKE_BINARY_DIR}/hepax-memory")
 set_tests_properties(hepax-memory-modules PROPERTIES TIMEOUT 900)
endif()
if(NOT WIN32 AND NOT EMSCRIPTEN)  # host sockets and select(), as above
 add_executable(np-hpil-poll-cost EXCLUDE_FROM_ALL tests/hpil_poll_cost.c)
 target_link_libraries(np-hpil-poll-cost PRIVATE nonpareil_core Threads::Threads)
endif()

# Prepared calculator trees (build/calculators, build/all-calculators,
# build/stamp-calculators) that many tests read. tools/prepare_all.py refreshes
# them; the prepared-assets target runs it whenever an input changes (cheap
# when nothing did: one stamp file), and the prepared-assets-current test, a
# fixture of every test, fails with "run tools/prepare_all.py" when they are
# stale instead of letting later tests fail on old assets. See README.md.
option(NP_PREPARE_ASSETS "Refresh the prepared calculator trees when their inputs change" ON)
if(NP_PREPARE_ASSETS AND NOT CMAKE_CROSSCOMPILING AND NOT EMSCRIPTEN AND Python3_Interpreter_FOUND
   AND TARGET uasm AND TARGET build_ncd)
 # Use the digest's input list, including the face generators' transitive
 # imports. A changed script can introduce new imports, so reconfigure then.
 execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/prepare_all.py" --input-roots
  OUTPUT_VARIABLE np_prepare_roots OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
 string(REPLACE "\n" ";" np_prepare_roots "${np_prepare_roots}")
 set(np_prepare_inputs)
 foreach(np_path IN LISTS np_prepare_roots)
  if(IS_DIRECTORY "${np_path}")
   file(GLOB_RECURSE np_tree CONFIGURE_DEPENDS "${np_path}/*")
   list(FILTER np_tree EXCLUDE REGEX "/__pycache__/|[.]pyc$")
   list(APPEND np_prepare_inputs ${np_tree})
  else()
   list(APPEND np_prepare_inputs "${np_path}")
   if(np_path MATCHES "[.]py$")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${np_path}")
   endif()
  endif()
 endforeach()
 add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/prepared-assets.stamp"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/prepare_all.py" --tools "$<TARGET_FILE_DIR:uasm>"
  COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_BINARY_DIR}/prepared-assets.stamp"
  DEPENDS ${np_prepare_inputs} uasm build_ncd
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
  COMMENT "Preparing calculators: inputs changed (tools/prepare_all.py)" USES_TERMINAL VERBATIM)
 add_custom_target(prepared-assets ALL DEPENDS "${CMAKE_BINARY_DIR}/prepared-assets.stamp")
endif()
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING AND NOT EMSCRIPTEN)
 add_test(NAME prepared-assets-current COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_SOURCE_DIR}/tools/prepare_all.py" --check --absent-ok)
 set_tests_properties(prepared-assets-current PROPERTIES FIXTURES_SETUP prepared-assets)
 # Preparation removes files the generators no longer make, and --check names
 # strays (tools/prepared_tree.py); in a temporary directory only.
 add_test(NAME prepared-trees-prune COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_SOURCE_DIR}/tests/test_prepared_tree.py" "${CMAKE_BINARY_DIR}")
endif()

# Most tests above are registered behind if(EXISTS <prepared input>), so an input
# that stops being prepared would drop its tests without failing anything.
# tests/prepared-inputs.txt lists every prepared input the guards read; the
# prepared-inputs-registered test fails, naming the guards and tests, when a
# prepared tree lacks one or this configure ran before it was prepared
# (tools/prepared_inputs_guard.py). Record what exists now for that comparison.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/tests/prepared-inputs.txt")
file(STRINGS "${CMAKE_SOURCE_DIR}/tests/prepared-inputs.txt" np_prepared_lines REGEX "^[a-z]")
set(np_prepared_now "")
foreach(np_line IN LISTS np_prepared_lines)
 string(REPLACE " " "/" np_input "${np_line}")
 string(REPLACE "build/all-calculators/" "android/app/src/main/assets/calculators/" np_android "${np_input}")
 foreach(np_path IN ITEMS "${np_input}" "${np_android}")
  if(EXISTS "${CMAKE_SOURCE_DIR}/${np_path}")
   string(APPEND np_prepared_now "${np_path}\n")
  endif()
 endforeach()
endforeach()
file(WRITE "${CMAKE_BINARY_DIR}/np-prepared-inputs-at-configure.txt" "${np_prepared_now}")
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING AND NOT EMSCRIPTEN)
 add_test(NAME prepared-inputs-registered COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_SOURCE_DIR}/tools/prepared_inputs_guard.py" check "${CMAKE_BINARY_DIR}")
 set_tests_properties(prepared-inputs-registered PROPERTIES SKIP_RETURN_CODE 77)
 # Repository policy, needing nothing prepared: no script under tools/ or tests/
 # takes over the user's mouse, keyboard or focus (tools/check_no_input_hijack.py),
 # and planted violations of the guard above and of the clean-checkout gate's
 # committed minimum (tests/clean-checkout-minimum.tsv) fail.
 add_test(NAME public-copy COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_public_copy.py")
 add_test(NAME repo-policy COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_repo_policy.py")
 add_test(NAME apk-signer COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_apk_signer.py")
 # The privacy check reads the .deb and the AppImage, and the checksums name every release file.
 add_test(NAME lite-pages COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_lite_pages.py")
 add_test(NAME release-tools COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_release_tools.py")
 set_tests_properties(apk-signer release-tools PROPERTIES SKIP_RETURN_CODE 77)
 add_test(NAME check-result COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_check_result.py")
 add_test(NAME release-stamps COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_release_stamps.py")
 # What the public source archive leaves out, and its font notices (tools/source_policy.py).
 if(NOT EXISTS "${CMAKE_SOURCE_DIR}/nui/stock-art-omitted.txt")
  add_test(NAME source-policy COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_source_policy.py")
  set_tests_properties(source-policy PROPERTIES SKIP_RETURN_CODE 77)
 endif()
 add_test(NAME release-package-privacy COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_SOURCE_DIR}/tools/check_package_privacy.py")
 add_test(NAME release-package-notices COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_SOURCE_DIR}/tools/check_package_notices.py")
 # Every program source declares its license (LICENSING.md, tools/license_inventory.py).
 add_test(NAME tool-inputs COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_tool_inputs.py")
 add_test(NAME license-inventory COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_license_inventory.py")
 # A release version may not reuse another published build's name or versionCode.
 add_test(NAME version-check COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_check_version.py")
endif()

# Published examples of the pacs and modules, and small checks of the tools that make them.
if(Python3_EXECUTABLE AND UNIX AND NOT CMAKE_CROSSCOMPILING AND NOT EMSCRIPTEN)
 set(np_models "${CMAKE_SOURCE_DIR}/build/all-calculators")
 foreach(test test_card_catalog_packaging test_led_digit_gap test_v41_live_examples)
  np_batch(tool-checks ${test} COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/${test}.py")
 endforeach()
 foreach(test test_fetch_pac_manuals test_hp65_hpp test_hp65_listing_check)
  np_batch(tool-checks ${test} COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/${test}.py")
 endforeach()
 np_batch(tool-checks test_program_pair_audit COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_SOURCE_DIR}/tests/test_program_pair_audit.py" $<TARGET_FILE:np-program-pair-audit>)
 find_program(NP_NODE_EXECUTABLE node)
 if(NP_NODE_EXECUTABLE)
  np_batch(tool-checks card_capacity_web COMMAND "${NP_NODE_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/card_capacity_web.cjs")
 else()
  np_no_tool("no node" card-capacity-web)
 endif()
 np_batch(tool-checks card_catalog_capacity COMMAND "${Python3_EXECUTABLE}"
  "${CMAKE_SOURCE_DIR}/tests/run_card_catalog_capacity.py" "${CMAKE_BINARY_DIR}")
 if(NP_JAVAC AND NP_JAVA)
  np_batch(tool-checks test_android_bundle COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_android_bundle.py")
 else()
  np_no_tool("no JDK (javac and java)" android-bundle)
 endif()
 if(EXISTS "${np_models}/models.json")
  np_batch(tool-checks test_generated_layout_geometry COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tools/test_generated_layout_geometry.py" "${np_models}")
  add_executable(np-hp80_host_chs-test tests/hp80_host_chs.c)
  target_link_libraries(np-hp80_host_chs-test PRIVATE nonpareil_core)
  foreach(face 80 80-adaptive)
   np_batch(tool-checks hp80_host_chs-${face} COMMAND np-hp80_host_chs-test "${np_models}/${face}/80.kml")
  endforeach()
  foreach(test test_hp65_conflict_rule test_hp65_ee2_18a_trace test_hp65_standard_examples test_hp65_ee1_examples
    test_hp65_pac_examples)
   np_batch(published-hp65 ${test} COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/${test}.py"
    "${CMAKE_BINARY_DIR}" "${np_models}/65/65.kml")
  endforeach()
  np_batch(published-modules test_v41_examples COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_v41_examples.py"
   --binary $<TARGET_FILE:np-v41-examples-test> --models "${np_models}" --modules "${CMAKE_SOURCE_DIR}/roms/41-modules" --output @NEW@)
  foreach(test test_v41_time_applications test_v41_xmemory_applications)
   string(REGEX REPLACE "^test_(.*)$" "np-\\1-test" program "${test}")
   string(REPLACE "_" "-" program "${program}")
   np_batch(published-modules ${test} COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tools/${test}.py" --binary $<TARGET_FILE:${program}>
    --models "${np_models}" --modules "${CMAKE_SOURCE_DIR}/roms/41-modules" --output @NEW@)
  endforeach()
  if(TARGET np-stamp-card)
   np_batch(published-cards test_standard_identities COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/test_standard_identities.py" --build "${CMAKE_BINARY_DIR}" --calculators "${np_models}" --output @NEW@)
   # Minutes each: release run only, and not again while the cards and the core are unchanged.
   foreach(test test_standard_common test_games_cards)
    np_release_batch(card-corpus ${test} COMMAND "${Python3_EXECUTABLE}"
     "${CMAKE_SOURCE_DIR}/tests/${test}.py" --build "${CMAKE_BINARY_DIR}" --calculators "${np_models}" --output @NEW@)
   endforeach()
   np_release_batch(card-corpus test_hp65_math2_examples COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tools/test_hp65_math2_examples.py" "${CMAKE_BINARY_DIR}" "${np_models}/65/65.kml")
  endif()
  np_release_batch(card-corpus test_module_corpus COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_module_corpus.py"
   $<TARGET_FILE:np-module-corpus-test> "${np_models}/41cv/41cv.kml" "${CMAKE_SOURCE_DIR}/roms/41-modules" @NEW@)
 endif()
endif()

# Every batch above becomes one test here (cmake/np_test_batches.cmake); no batch after this.
np_batch_finish()

add_executable(np-hp41-listing-text-test tests/hp41_listing_text.c)
target_link_libraries(np-hp41-listing-text-test PRIVATE nonpareil_core)
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
 add_test(NAME hp41-library-text COMMAND "${Python3_EXECUTABLE}"
   "${CMAKE_SOURCE_DIR}/tests/test_hp41_listing_text.py" "$<TARGET_FILE:np-hp41-listing-text-test>")
endif()

# The HP-75C (Capricorn, from J-F Garnier's Emu75): the core alone, then the
# model in the app, with the ROMs in roms/hp75. hp75-roms checks those against
# their pinned SHA-256 (tools/hp75_roms.py, roms/hp75/README.md).
add_test(NAME hp75-roms COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/hp75_roms.py")
add_executable(np-hp75-core-test tests/hp75_core.c src/hp75/hp75.c src/hp75/hp75_symbols.c src/hp75/capricorn.c src/hp75/hp75_hpil.c src/hp75/hp75_pod.c src/ilvideo/ilvideo.c src/ilvideo/vid80_display.c)
target_include_directories(np-hp75-core-test PRIVATE src)
add_test(NAME hp75-core COMMAND np-hp75-core-test)
set_tests_properties(hp75-core PROPERTIES SKIP_RETURN_CODE 77
  ENVIRONMENT "HP75_ROM_DIR=${CMAKE_SOURCE_DIR}/roms/hp75")
# Keys as far apart as they were typed, on a host that stood still too.
add_executable(np-hp75-typing-test tests/hp75_typing.c)
target_link_libraries(np-hp75-typing-test PRIVATE nonpareil_core m)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-adaptive/75c.kml")
  add_test(NAME hp75-typing COMMAND np-hp75-typing-test
    "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-adaptive/75c.kml")
endif()
if(NOT WIN32)  # fork() and mkdtemp()
add_executable(np-hp75-app-test tests/hp75_app.c)
target_link_libraries(np-hp75-app-test PRIVATE nonpareil_core)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
  target_compile_definitions(np-hp75-app-test PRIVATE NP_TEST_BLINK_CLOCK NP_TEST_HOST_CLOCK)
  target_link_options(np-hp75-app-test PRIVATE -Wl,--wrap=get_elapsed_time_us -Wl,--wrap=time -Wl,--wrap=gettimeofday)
endif()
target_compile_definitions(np-hp75-app-test PRIVATE NP_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-adaptive/75c.kml")
  add_test(NAME hp75-app COMMAND np-hp75-app-test
    "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-adaptive/75c.kml")
  set_tests_properties(hp75-app PROPERTIES SKIP_RETURN_CODE 77)
endif()
# Closed while it writes to a disc, and opened again.
add_executable(np-hp75-disc-closed-test tests/hp75_disc_closed.c)
target_link_libraries(np-hp75-disc-closed-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-adaptive/75c.kml")
  add_test(NAME hp75-disc-closed COMMAND np-hp75-disc-closed-test
    "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-adaptive/75c.kml")
  set_tests_properties(hp75-disc-closed PROPERTIES SKIP_RETURN_CODE 77)
endif()
endif()
# The Capricorn disassembler against HP's own listing (no ROMs needed).
add_executable(np-capricorn-dis-test tests/dis_capricorn.c src/dis_capricorn.c)
target_include_directories(np-capricorn-dis-test PRIVATE src)
add_test(NAME capricorn-disassembler COMMAND np-capricorn-dis-test)
# The Internal Debugger on the HP-75C's Capricorn CPU (tests/hp75_debug.c).
add_executable(np-hp75-debug-test tests/hp75_debug.c)
target_link_libraries(np-hp75-debug-test PRIVATE nonpareil_core)
if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-adaptive/75c.kml")
  add_test(NAME hp75-debug COMMAND np-hp75-debug-test
    "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-adaptive/75c.kml")
  set_tests_properties(hp75-debug PROPERTIES SKIP_RETURN_CODE 77)
endif()
# The Large Screen variant: the HP-IL video interface's screen.
if(NOT WIN32 AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-large/75c.kml")
  add_test(NAME hp75-app-large-screen COMMAND np-hp75-app-test
    "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-large/75c.kml")
  set_tests_properties(hp75-app-large-screen PROPERTIES SKIP_RETURN_CODE 77)
endif()
# The collapsed Large Screen: no face keys, typed input only.
if(NOT WIN32 AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-large-collapsed/75c.kml")
  add_test(NAME hp75-app-large-collapsed COMMAND np-hp75-app-test
    "${CMAKE_SOURCE_DIR}/build/all-calculators/75c-large-collapsed/75c.kml")
  set_tests_properties(hp75-app-large-collapsed PROPERTIES SKIP_RETURN_CODE 77)
endif()
# The application source archive omits the stock bitmap fixtures. Tests
# registered behind a prepared stock KML are already gated by that input.
if(NP_TEST_MODEL_SUFFIX)
  foreach(target np-state-interchange-regressions np-hp41-ports-test np-hp41-module-memory-test
                 np-hp41-module-paper-test np-firmware-test np-voyager-plus-test
                 np-voyager-12c-improved-test np-panamatik-test)
    if(TARGET ${target})
      target_compile_definitions(${target} PRIVATE NP_TEST_DEFAULT_FACES)
    endif()
  endforeach()
  foreach(name android-compact-skin known-scan face-open-preview hp01-assets
               face-assets-historic-emblems face-rule-hp01-display
               prepared-trees-prune)
    if(TEST ${name})
      set_property(TEST ${name} PROPERTY DISABLED TRUE)
    endif()
  endforeach()
endif()

# The core library's checks (stb_truetype's STBTT_assert, native/strict_assert.h) abort in every test,
# whatever the build type: a release-configured tree defines NDEBUG, which compiles assert() out, so
# its test runs never saw them. Every test of this directory runs with NP_STRICT_ASSERTS=1;
# strict-asserts checks that it does, and that a failed check then aborts.
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
  add_test(NAME strict-asserts COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_strict_asserts.py"
    $<TARGET_FILE:np-face-test>)
endif()

# The Nonpareil-Lite pages build the core's sources with definitions of their own, and only a release
# builds the pages. This links all of that library here, so that a name defined twice or not at all shows
# in the default tests. Each page has a keymap table of its own; native/keymap.c stands in for it.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID AND NOT CMAKE_CROSSCOMPILING AND NOT NP_RAW_IMAGES)
  include(lite/core.cmake)
  np_add_lite_core()
  add_executable(np-lite-core-link-test tests/lite_core_link.c native/keymap.c)
  target_link_libraries(np-lite-core-link-test PRIVATE
    -Wl,--whole-archive nonpareil_lite_core -Wl,--no-whole-archive)
  add_test(NAME lite-core-link COMMAND np-lite-core-link-test)
endif()

# The card pac replays keep their "pacs" label; the prepared assets come first. Keep this block
# last so it sees every test.
get_property(np_all_tests DIRECTORY PROPERTY TESTS)
foreach(np_test IN LISTS np_all_tests)
 if(np_test MATCHES "^card-(output|stamp)-")
  set_property(TEST ${np_test} APPEND PROPERTY LABELS pacs)
 endif()
 if(TEST prepared-assets-current AND NOT np_test STREQUAL "prepared-assets-current")
  set_property(TEST ${np_test} APPEND PROPERTY FIXTURES_REQUIRED prepared-assets)
 endif()
endforeach()

# Per-area labels (ctest -L classic, woodstock, spice, ...; tools/ctest_areas.md).
include(cmake/np_test_labels.cmake)

if(np_all_tests)
  set_property(TEST ${np_all_tests} APPEND PROPERTY ENVIRONMENT NP_STRICT_ASSERTS=1)
endif()

# The Qt 6 front end (native/qt/): Linux and macOS, off by default so no other build needs Qt. The Windows
# front end stays native/win32.c.
option(NP_QT "Build the Qt 6 front end (nonpareil-plus)" OFF)
if(NP_QT)
 enable_language(CXX)
 set(NP_QT_FACES "${CMAKE_SOURCE_DIR}/build/all-calculators" CACHE PATH "Folder of prepared calculators the Qt tests open")
 enable_testing()
 add_subdirectory(native/qt)
endif()
