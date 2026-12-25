# SPDX-License-Identifier: GPL-2.0-or-later
# Linux-hosted Android regressions use the production JNI without a device.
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
if(NP_JAVAC AND NP_JAVA AND EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/21-adaptive/21.kml")
 set(classes "${CMAKE_CURRENT_BINARY_DIR}/compact-skin-classes")
 set(test_class "${classes}/org/nonpareil/plus/CompactSkinBundleTest.class")
 set(bundle "${CMAKE_SOURCE_DIR}/android/app/src/main/java/org/nonpareil/plus/CalculatorBundle.java")
 set(test "${CMAKE_SOURCE_DIR}/tests/java/CompactSkinBundleTest.java")
 add_custom_command(OUTPUT "${test_class}"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${classes}"
  COMMAND "${NP_JAVAC}" -d "${classes}" "${bundle}" "${test}" DEPENDS "${bundle}" "${test}" VERBATIM)
 add_custom_target(np-compact-skin-java ALL DEPENDS "${test_class}")
 add_test(NAME android-compact-skin COMMAND "${NP_JAVA}" -cp "${classes}"
  org.nonpareil.plus.CompactSkinBundleTest "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
 set_tests_properties(android-compact-skin PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
elseif(NOT NP_JAVAC OR NOT NP_JAVA)
 np_no_tool("no JDK (javac and java)" android-compact-skin)
endif()

# The SDK comes from ANDROID_HOME (or ANDROID_SDK_ROOT) and is kept in the cache, so a later
# configure without it does not silently drop the tests below.
option(NP_REQUIRE_ANDROID_HOST_TESTS
 "Fail the configure if the Linux-hosted Android tests cannot be registered (tools/check.sh --full)" OFF)
set(NP_ANDROID_SDK "" CACHE PATH "Android SDK for the Linux-hosted Android tests")
if(DEFINED ENV{ANDROID_HOME} AND NOT "$ENV{ANDROID_HOME}" STREQUAL "")
 set(NP_ANDROID_SDK "$ENV{ANDROID_HOME}" CACHE PATH "Android SDK for the Linux-hosted Android tests" FORCE)
elseif(DEFINED ENV{ANDROID_SDK_ROOT} AND NOT "$ENV{ANDROID_SDK_ROOT}" STREQUAL "")
 set(NP_ANDROID_SDK "$ENV{ANDROID_SDK_ROOT}" CACHE PATH "Android SDK for the Linux-hosted Android tests" FORCE)
endif()
set(sdk "${NP_ANDROID_SDK}")
set(ndk_headers "${sdk}/ndk/27.2.12479018/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NP_JAVAC AND EXISTS "${ndk_headers}/android/bitmap.h"
   AND EXISTS "${sdk}/platforms/android-35/android.jar"
   AND EXISTS "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/41cx-adaptive/41cx.kml")
 get_filename_component(javac_path "${NP_JAVAC}" REALPATH)
 get_filename_component(java_bin "${javac_path}" DIRECTORY)
 get_filename_component(jdk "${java_bin}" DIRECTORY)
 add_executable(np-android-trial-audio tests/android/trial_audio_lifetime.c native/android.c)
 target_include_directories(np-android-trial-audio PRIVATE "${jdk}/include" "${jdk}/include/linux")
 target_compile_options(np-android-trial-audio PRIVATE -ffunction-sections -fdata-sections -idirafter "${ndk_headers}")
 target_link_options(np-android-trial-audio PRIVATE -Wl,--gc-sections)
 target_link_libraries(np-android-trial-audio PRIVATE nonpareil_core)
 add_test(NAME android-trial-audio COMMAND np-android-trial-audio
  "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/41cx-adaptive/41cx.kml"
  "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/21-adaptive/21.kml")
 if(NP_SANITIZE)
  add_test(NAME android-activity-session COMMAND "${Python3_EXECUTABLE}" -c
   "print('SKIP: Java cannot load a library built with the sanitizers (NP_SANITIZE)'); raise SystemExit(77)")
 else()
  add_test(NAME android-activity-session COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/release_stamp.py" run android-activity-session --
   "${CMAKE_COMMAND}" -E env "ANDROID_HOME=${sdk}"
   "${CMAKE_SOURCE_DIR}/android/gradlew" -p "${CMAKE_SOURCE_DIR}/tests/android/lifecycle"
   "-PnpCoreDir=${CMAKE_CURRENT_BINARY_DIR}" --project-cache-dir "${CMAKE_CURRENT_BINARY_DIR}/lifecycle-cache"
   --max-workers=2 --console=plain testDebugUnitTest --rerun-tasks)
 endif()
 set_tests_properties(android-activity-session PROPERTIES PROCESSORS 2 SKIP_RETURN_CODE 77)
 # Android lint, only for calls that are newer than the oldest Android the app allows.
 add_test(NAME android-api-level COMMAND "${CMAKE_COMMAND}" -E env "ANDROID_HOME=${sdk}"
  "${CMAKE_SOURCE_DIR}/android/gradlew" -p "${CMAKE_SOURCE_DIR}/tests/android/lifecycle"
  "-PnpCoreDir=${CMAKE_CURRENT_BINARY_DIR}" --project-cache-dir "${CMAKE_CURRENT_BINARY_DIR}/lifecycle-cache"
  --max-workers=2 --console=plain lintDebug)
 set_tests_properties(android-api-level PROPERTIES PROCESSORS 2)
 set_tests_properties(android-activity-session android-api-level PROPERTIES RESOURCE_LOCK android-lifecycle-gradle)
elseif(NOT NP_REQUIRE_ANDROID_HOST_TESTS AND (NOT NP_JAVAC OR NOT EXISTS "${ndk_headers}/android/bitmap.h"
   OR NOT EXISTS "${sdk}/platforms/android-35/android.jar"))
 np_no_tool("no JDK, or no Android SDK with platform 35 and NDK 27.2.12479018 (ANDROID_HOME)"
  android-trial-audio android-activity-session android-api-level)
endif()
if(NP_REQUIRE_ANDROID_HOST_TESTS AND NOT TEST android-activity-session)
 set(missing "")
 if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  list(APPEND missing "a Linux host")
 endif()
 if(NOT NP_JAVAC OR NOT NP_JAVA)
  list(APPEND missing "a JDK (javac and java)")
 endif()
 if(NOT sdk)
  list(APPEND missing "ANDROID_HOME (or ANDROID_SDK_ROOT, or -DNP_ANDROID_SDK=)")
 else()
  if(NOT EXISTS "${ndk_headers}/android/bitmap.h")
   list(APPEND missing "NDK 27.2.12479018 in ${sdk}")
  endif()
  if(NOT EXISTS "${sdk}/platforms/android-35/android.jar")
   list(APPEND missing "platforms/android-35 in ${sdk}")
  endif()
 endif()
 if(NOT EXISTS "${CMAKE_SOURCE_DIR}/build/runtime/faceplates/41cx-adaptive/41cx.kml")
  list(APPEND missing "the prepared calculators in build/runtime (build once, then configure again)")
 endif()
 list(JOIN missing "; " missing)
 message(FATAL_ERROR "The Linux-hosted Android tests (android-activity-session, android-trial-audio) "
  "are required but cannot be registered. Missing: ${missing}")
endif()
