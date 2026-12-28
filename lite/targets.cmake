# SPDX-License-Identifier: GPL-2.0-or-later
# Include with -DCMAKE_PROJECT_INCLUDE=/path/to/lite/targets.cmake.
set(NP_LITE_BUILD ON)
include("${CMAKE_CURRENT_LIST_DIR}/core.cmake")
# Defer until the shared core target and its generated headers exist.
function(np_add_lite_targets)
  if(NOT EMSCRIPTEN)
    return()
  endif()
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  file(GLOB_RECURSE lite_keymap_kmls CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/nui/*.kml")
  np_add_lite_core()
  target_compile_options(nonpareil_lite_core PRIVATE -Oz -flto)
  add_executable(np_lite_wasm "${CMAKE_SOURCE_DIR}/lite/bridge.c")
  target_compile_definitions(np_lite_wasm PRIVATE NP_LITE_PRINTER)
  foreach(kind simple watch keyboard)
    add_executable(np_lite_${kind}_wasm "${CMAKE_SOURCE_DIR}/lite/bridge.c")
  endforeach()
  target_compile_definitions(np_lite_simple_wasm PRIVATE NP_LITE_NO_PROGRAMS)
  target_compile_definitions(np_lite_watch_wasm PRIVATE NP_LITE_WATCH NP_LITE_NO_PROGRAMS)
  add_executable(np_lite_cards_wasm "${CMAKE_SOURCE_DIR}/lite/bridge.c" "${CMAKE_SOURCE_DIR}/lite/cards.c")
  target_compile_definitions(np_lite_cards_wasm PRIVATE NP_LITE_CARDS NP_LITE_PRINTER)
  add_executable(np_lite_voyager_wasm "${CMAKE_SOURCE_DIR}/lite/bridge.c")
  target_compile_definitions(np_lite_voyager_wasm PRIVATE NP_LITE_NUT)
  add_executable(np_lite_hp41_wasm "${CMAKE_SOURCE_DIR}/lite/bridge.c")
  target_compile_definitions(np_lite_hp41_wasm PRIVATE NP_LITE_NUT NP_LITE_HP41 NP_LITE_PRINTER)
  add_executable(np_lite_hp75_wasm "${CMAKE_SOURCE_DIR}/lite/bridge.c")
  target_compile_definitions(np_lite_hp75_wasm PRIVATE NP_LITE_HP75 NP_LITE_NO_PROGRAMS)
  add_dependencies(np_lite_wasm np_lite_cards_wasm np_lite_voyager_wasm np_lite_hp41_wasm np_lite_hp75_wasm
    np_lite_simple_wasm np_lite_watch_wasm np_lite_keyboard_wasm)
  foreach(engine np_lite_wasm np_lite_cards_wasm np_lite_voyager_wasm np_lite_hp41_wasm np_lite_hp75_wasm
    np_lite_simple_wasm np_lite_watch_wasm np_lite_keyboard_wasm)
    set(keymap "${CMAKE_CURRENT_BINARY_DIR}/${engine}_keymap.c")
    add_custom_command(OUTPUT "${keymap}"
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/prepare_keymap.py" "${engine}" "${keymap}"
      DEPENDS "${CMAKE_SOURCE_DIR}/lite/prepare_keymap.py" "${CMAKE_SOURCE_DIR}/lite/models.py"
              "${CMAKE_SOURCE_DIR}/tools/keymap.py" "${CMAKE_SOURCE_DIR}/native/keymaps.txt"
              ${lite_keymap_kmls}
      VERBATIM)
    target_sources(${engine} PRIVATE "${keymap}")
    if(NOT engine MATCHES "^np_lite_(watch|hp75)_wasm$")
      target_sources(${engine} PRIVATE "${CMAKE_SOURCE_DIR}/lite/back.c")
    endif()
    set_target_properties(${engine} PROPERTIES SUFFIX ".js")
    target_link_libraries(${engine} PRIVATE nonpareil_lite_core)
    target_compile_options(${engine} PRIVATE -Oz -flto)
    target_link_options(${engine} PRIVATE --no-entry -Oz -flto
      "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/${engine}.map"
      "-sMODULARIZE=1" "-sEXPORT_NAME=LiteEngine" "-sENVIRONMENT=web"
      "-sALLOW_MEMORY_GROWTH=1" "-sSTACK_SIZE=524288"
      "-sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,UTF8ToString,ccall")
  endforeach()
  get_filename_component(emscripten_dir "${CMAKE_C_COMPILER}" DIRECTORY)
  configure_file("${emscripten_dir}/LICENSE"
    "${CMAKE_CURRENT_BINARY_DIR}/np_lite_emscripten_license.txt" COPYONLY)
  configure_file("${emscripten_dir}/system/lib/libc/musl/COPYRIGHT"
    "${CMAKE_CURRENT_BINARY_DIR}/np_lite_musl_license.txt" COPYONLY)
  set(NP_LITE_HOST_TOOLS "" CACHE PATH "Host uasm and build_ncd directory for the Lite tests")
  if(NP_LITE_HOST_TOOLS)
    set(lite_review "${CMAKE_CURRENT_BINARY_DIR}/lite-review")
    set(lite_reference "${CMAKE_CURRENT_BINARY_DIR}/lite-reference")
    option(NP_LITE_RELEASE_TEST "Pack and replay every Lite model" OFF)
    if(NP_LITE_RELEASE_TEST)
      set(lite_models)
      set(lite_replay_timeout 3600)
    else()
      set(lite_models --models 35 15c 97)
      set(lite_replay_timeout 600)
    endif()
    add_test(NAME lite-package
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/pack.py"
        --tools "${NP_LITE_HOST_TOOLS}" --engines "$<TARGET_FILE_DIR:np_lite_wasm>"
        --output "${lite_review}" --reference-assets "${lite_reference}" ${lite_models})
    set_tests_properties(lite-package PROPERTIES FIXTURES_SETUP lite-files TIMEOUT 180
      ENVIRONMENT "TMPDIR=${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME lite-sizes
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_sizes.py"
        --files "${lite_review}" ${lite_models})
    set_tests_properties(lite-sizes PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 60)
    add_test(NAME lite-icons
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_icons.py"
        --files "${lite_review}" ${lite_models})
    set_tests_properties(lite-icons PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 600)
    add_test(NAME lite-offline
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/replay.py"
        --files "${lite_review}" --reference "${lite_reference}"
        --runtime "$<TARGET_FILE_DIR:nonpareil_js>" ${lite_models})
    set_tests_properties(lite-offline PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT ${lite_replay_timeout}
      ENVIRONMENT "TMPDIR=${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME lite-saved
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_saved.py" --files "${lite_review}")
    set_tests_properties(lite-saved PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 180)
    add_test(NAME lite-focus
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_focus.py" --file "${lite_review}/35.html")
    set_tests_properties(lite-focus PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 180)
    add_test(NAME lite-on-top
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_on_top.py" --file "${lite_review}/15c.html"
        --cards "${lite_review}/97.html")
    set_tests_properties(lite-on-top PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 180)
    add_test(NAME lite-unread
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_unread.py" --file "${lite_review}/15c.html")
    set_tests_properties(lite-unread PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 300)
    if(NOT lite_models OR "75c" IN_LIST lite_models)
      add_test(NAME lite-packed
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_packed.py" --file "${lite_review}/75c.html")
      set_tests_properties(lite-packed PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 300)
    endif()
    if(NOT lite_models OR "41cx" IN_LIST lite_models)
      add_test(NAME lite-running
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_running.py" --file "${lite_review}/41cx.html")
      set_tests_properties(lite-running PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 600)
    endif()
    if(NOT lite_models)   # every model
      add_test(NAME lite-closing
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_closing.py" --files "${lite_review}")
      set_tests_properties(lite-closing PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 600)
    endif()
    add_test(NAME lite-hp97-tray
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_tray.py" "${lite_review}/97.html")
    set_tests_properties(lite-hp97-tray PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 180)
    if(EXISTS "${NP_LITE_HOST_TOOLS}/np-face-test" AND
       EXISTS "${CMAKE_SOURCE_DIR}/build/runtime/models.json")
      add_test(NAME web-card-band
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_web_adaptive_card_band.py"
          --runtime "$<TARGET_FILE_DIR:nonpareil_js>"
          --face-test "${NP_LITE_HOST_TOOLS}/np-face-test"
          --output "${CMAKE_CURRENT_BINARY_DIR}/web-card-band")
      set_tests_properties(web-card-band PROPERTIES TIMEOUT 240)
    endif()
    if(NP_LITE_RELEASE_TEST)
      # The slow-connection check also opens the 15C CE and 16C CE pages.
      add_test(NAME lite-loading
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_loading.py"
          --files "${lite_review}" --pictures "${CMAKE_CURRENT_BINARY_DIR}/lite-loading")
      set_tests_properties(lite-loading PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 180)
      add_test(NAME browser-sessions
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/session_replay.py"
          --files "${lite_review}" --runtime "$<TARGET_FILE_DIR:nonpareil_js>"
          --assets "${CMAKE_SOURCE_DIR}/build/runtime")
      set_tests_properties(browser-sessions PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 360
        ENVIRONMENT "TMPDIR=${CMAKE_CURRENT_BINARY_DIR}")
      add_test(NAME browser-clipboard
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/clipboard_replay.py"
          --files "${lite_review}" --runtime "$<TARGET_FILE_DIR:nonpareil_js>"
          --assets "${CMAKE_SOURCE_DIR}/build/runtime")
      set_tests_properties(browser-clipboard PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 480
        ENVIRONMENT "TMPDIR=${CMAKE_CURRENT_BINARY_DIR}")
      add_test(NAME lite-card-media
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/lite/check_cards.py" --files "${lite_review}")
      set_tests_properties(lite-card-media PROPERTIES FIXTURES_REQUIRED lite-files TIMEOUT 180)
    endif()
  endif()
endfunction()

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  cmake_language(DEFER CALL np_add_lite_targets)
endif()
