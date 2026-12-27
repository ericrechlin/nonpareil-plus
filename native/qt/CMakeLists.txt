# SPDX-License-Identifier: GPL-2.0-or-later
# The Qt 6 front end (Linux and macOS). Included by the top CMakeLists.txt only with -DNP_QT=ON. Everything
# that is Qt is in this folder; the core is reached through qt_bridge.h alone.
enable_language(CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)   # paper_font.qrc: the HP printer font, embedded
find_package(Qt6 REQUIRED COMPONENTS Widgets Network Multimedia)

# The face is drawn with its own transparency: a face's declared background and the parts outside its silhouette keep their
# alpha (the web and Android front ends build the face this way), so a translucent window shows the desktop through them.
# Only these two files differ from the core's; their objects come first in the link, so the core's own are not used.
add_library(npq_face_alpha OBJECT ${CMAKE_SOURCE_DIR}/native/face.c ${CMAKE_SOURCE_DIR}/native/face_raster.c)
target_compile_definitions(npq_face_alpha PRIVATE $<TARGET_PROPERTY:nonpareil_core,COMPILE_DEFINITIONS> NP_FACE_TRANSLUCENT_WINDOW NP_FACE_BACKGROUND_ALPHA)
target_include_directories(npq_face_alpha PRIVATE $<TARGET_PROPERTY:nonpareil_core,INCLUDE_DIRECTORIES>)
target_compile_options(npq_face_alpha PRIVATE $<TARGET_PROPERTY:nonpareil_core,COMPILE_OPTIONS>)
# Source options are local to a CMake directory. Keep the core's floating-point
# and optimization settings when compiling the translucent copies here.
foreach(source IN ITEMS face.c face_raster.c)
  set(path "${CMAKE_SOURCE_DIR}/native/${source}")
  get_source_file_property(options "${path}" DIRECTORY "${CMAKE_SOURCE_DIR}" COMPILE_OPTIONS)
  if(options)
    set_source_files_properties("${path}" PROPERTIES COMPILE_OPTIONS "${options}")
  endif()
endforeach()
add_dependencies(npq_face_alpha nonpareil_core)

add_library(npq_bridge STATIC qt_bridge.c audio.cpp $<TARGET_OBJECTS:npq_face_alpha>)
target_link_libraries(npq_bridge PUBLIC nonpareil_core Qt6::Multimedia)
target_include_directories(npq_bridge PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(npq_ui STATIC instance.cpp settings.cpp face_widget.cpp host_keys.cpp main_window.cpp x11_window.cpp program_memory_window.cpp stack_window.cpp paper_window.cpp modules_window.cpp memory_windows.cpp card_library_window.cpp program_library_window.cpp debugger_window.cpp link_window.cpp hp75_windows.cpp back_label_window.cpp paper_font.cpp paper_font.qrc)
target_link_libraries(npq_ui PUBLIC npq_bridge Qt6::Widgets Qt6::Network)
target_include_directories(npq_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(icon_dir "${CMAKE_SOURCE_DIR}/native/icons")
  file(GLOB app_icons CONFIGURE_DEPENDS "${icon_dir}/[0-9]*.png")
  qt_add_resources(npq_ui app_icons PREFIX "/icons" BASE "${icon_dir}" FILES ${app_icons})
endif()
# Under X11 the window asks the X server for the size it really has. libxcb is what Qt itself talks to it with;
# without its development files the program is built without that.
if(NOT APPLE)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(XCB IMPORTED_TARGET xcb)
  if(XCB_FOUND)
    target_link_libraries(npq_ui PUBLIC PkgConfig::XCB)
    target_compile_definitions(npq_ui PRIVATE NPQ_XCB)
  endif()
endif()

add_executable(nonpareil-plus main.cpp)
target_link_libraries(nonpareil-plus PRIVATE npq_ui)
if(APPLE)
  # icon.png is the master. The iconset, qrc and .icns are build products.
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(np_macos_icon_out ${CMAKE_CURRENT_BINARY_DIR}/macos-icon)
  set(np_macos_icon_qrc ${np_macos_icon_out}/macos_icon.qrc)
  set(np_macos_icon_outputs ${np_macos_icon_qrc} ${np_macos_icon_out}/Nonpareil+.icns)
  foreach(np_macos_icon_png
      icon_16x16.png icon_16x16@2x.png icon_32x32.png icon_32x32@2x.png
      icon_128x128.png icon_128x128@2x.png icon_256x256.png icon_256x256@2x.png
      icon_512x512.png icon_512x512@2x.png)
    list(APPEND np_macos_icon_outputs ${np_macos_icon_out}/Nonpareil+.iconset/${np_macos_icon_png})
  endforeach()
  add_custom_command(
    OUTPUT ${np_macos_icon_outputs}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/macos_iconset.py --out ${np_macos_icon_out}
    DEPENDS ${CMAKE_SOURCE_DIR}/native/macos/icon.png ${CMAKE_SOURCE_DIR}/tools/macos_iconset.py
    COMMENT "Generating the macOS icon set from native/macos/icon.png"
    VERBATIM)
  add_custom_target(np-macos-icon DEPENDS ${np_macos_icon_outputs})
  add_dependencies(nonpareil-plus np-macos-icon)
  set_source_files_properties(${np_macos_icon_qrc} PROPERTIES GENERATED TRUE)
  target_sources(nonpareil-plus PRIVATE ${np_macos_icon_qrc})
endif()
# A packaged Linux program finds Qt through the system's (or the AppImage's) library path, never one named by the
# build machine: no run path in the executable. The macOS build tree keeps the run path so Homebrew Qt is found.
if(NOT APPLE)
  set_target_properties(nonpareil-plus PROPERTIES SKIP_BUILD_RPATH ON)
endif()

# Headless tests (QT_QPA_PLATFORM=offscreen): they open a calculator, press keys and look at the display
# and at a face render.
add_executable(npq-ui-test ${CMAKE_SOURCE_DIR}/tests/qt/ui_test.cpp ${CMAKE_SOURCE_DIR}/tests/qt/running_41.c)
target_link_libraries(npq-ui-test PRIVATE npq_ui)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_options(npq-ui-test PRIVATE -Wl,--wrap=npq_audio_start)
  # Only the test build observes the sink's state transitions.
  add_executable(npq-audio-test ${CMAKE_SOURCE_DIR}/tests/qt/audio_test.cpp audio.cpp)
  target_compile_definitions(npq-audio-test PRIVATE NPQ_AUDIO_TEST)
  target_link_libraries(npq-audio-test PRIVATE npq_bridge)
  add_test(NAME qt-audio COMMAND npq-audio-test)
  set_tests_properties(qt-audio PROPERTIES LABELS "qt" SKIP_RETURN_CODE 77 TIMEOUT 40)
endif()
target_compile_definitions(npq-ui-test PRIVATE NP_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME qt-ui COMMAND npq-ui-test ${NP_QT_FACES})
set_tests_properties(qt-ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" LABELS "qt" SKIP_RETURN_CODE 77)
add_test(NAME qt-startup COMMAND npq-ui-test ${NP_QT_FACES} --only-startup)
add_test(NAME qt-startup-programs COMMAND npq-ui-test ${NP_QT_FACES} --only-startup-programs)
set_tests_properties(qt-startup qt-startup-programs PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" LABELS "qt")
add_test(NAME qt-cli COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tests/qt/cli_test.py $<TARGET_FILE:nonpareil-plus> ${NP_QT_FACES})
set_tests_properties(qt-cli PROPERTIES LABELS "qt" SKIP_RETURN_CODE 77)
add_test(NAME qt-instance COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tests/qt/instance_test.py $<TARGET_FILE:nonpareil-plus> ${NP_QT_FACES})
set_tests_properties(qt-instance PROPERTIES LABELS "qt" SKIP_RETURN_CODE 77)
if(NOT APPLE)
  add_test(NAME qt-x11-resize COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tests/qt/x11_resize_test.py $<TARGET_FILE:nonpareil-plus> ${NP_QT_FACES})
  set_tests_properties(qt-x11-resize PROPERTIES LABELS "qt" SKIP_RETURN_CODE 77)
endif()

# CMake lists tests per directory. Give the Qt tests the same setup as the parent tests.
get_property(np_qt_tests DIRECTORY PROPERTY TESTS)
if("prepared-assets-current" IN_LIST np_all_tests)
  set_property(TEST ${np_qt_tests} APPEND PROPERTY FIXTURES_REQUIRED prepared-assets)
endif()
set_property(TEST ${np_qt_tests} APPEND PROPERTY ENVIRONMENT NP_STRICT_ASSERTS=1)
