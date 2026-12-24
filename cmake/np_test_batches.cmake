# SPDX-License-Identifier: GPL-2.0-or-later
# Test batches and the representative sample (doc: tools/ctest_areas.md, "Default and release runs").
#
# A batch is one CTest entry that runs many small commands through tools/ctest_batch.py and reports
# each by name. Cheap per-model or per-card checks keep their full coverage as one batch; costly
# per-face sweeps run on NP_TEST_SAMPLE by default, the rest in a release batch.
#
#   np_batch(<batch> <case> [FAIL <regex>] [SKIP <code>] [FIXTURE <name>] COMMAND <command> <args>...)
#       Adds <case> to the default batch <batch> (a FIXTURE is required by the whole batch).
#   np_sweep(<id> <batch> <case> [FAIL ...] [SKIP ...] COMMAND ...)
#       As np_batch when <id> (a model or a prepared-face folder) is sampled; otherwise the case
#       goes to the release batch <batch>-release.
#   np_sweep_in(<id> <ids> <batch> <case> ...)
#       As np_sweep, with the default cases named by the list <ids>.
#   np_release_batch(<batch> <case> ...)
#       Adds <case> to the release batch <batch>-release.
#   np_test_sampled(<var> <id>)
#       Sets <var> to TRUE when <id> is sampled.
#   np_batch_finish()
#       Registers every batch; called once, after the last test.
#
# Release batches (label "release") exist only with -DNP_RELEASE_TESTS=ON, so a plain `ctest`
# never runs them. tools/check.sh --full turns it on for a release.
option(NP_RELEASE_TESTS "Also register the release-only sweeps (CTest label release)" OFF)

# One model per family and CPU (Classic, Woodstock and its card reader, Topcat, 95C, Spice, Voyager,
# HP-41, Cricket, Kiss, HP-75), then one face of each other kind: bitmap landscape and portrait, the
# 35's early ROM, a Woodstock old screen, DM style, the blank 41, a Cricket guise, the 75's large
# screen. A sampled model also samples its adaptive face, "<model>-adaptive".
set(NP_TEST_SAMPLE 35 25 67 97 95c 34c 15c 41cx 01 10 75c
    25-landscape 15c-portrait 35-v1 25-old 15c-dmstyle 41c-blanknut 01-gold 75c-large)

# The CPU family of a model or face folder, as cmake/np_test_labels.cmake names them, so a batch named
# "<check>-<family>" keeps its family label (ctest -L woodstock); the HP-10 and HP-75 have none there.
function(np_model_family var id)
  string(REGEX REPLACE "-.*$" "" model "${id}")
  if(model MATCHES "^(35|45|55|65|70|80)$")
    set(family classic)
  elseif(model MATCHES "^(19c|21|22|25|25c|27|29c|67)$")
    set(family woodstock)
  elseif(model MATCHES "^(91|92|97)$")
    set(family topcat)
  elseif(model STREQUAL "95c")
    set(family 95c)
  elseif(model MATCHES "^(31e|32e|33c|33e|34c|37e|38c|38e)$")
    set(family spice)
  elseif(model MATCHES "^(10c|11c|12c|15c|16c)$")
    set(family voyager)
  elseif(model MATCHES "^41")
    set(family hp41)
  elseif(model STREQUAL "01")
    set(family hp01)
  elseif(model STREQUAL "10")
    set(family kiss)
  elseif(model STREQUAL "75c")
    set(family hp75)
  else()
    set(family other)
  endif()
  set(${var} ${family} PARENT_SCOPE)
endfunction()

# The release run of a per-face sweep in NP_RELEASE_PARTIAL takes the default sample (NP_TEST_SAMPLE) and these
# models and faces as well: one of each family, cap kind and display path the sample leaves out (a second
# Classic, a second Voyager, the early Spice and Woodstock, the HP-41C). A change to the code
# that paints them reaches every sweep that
# reads it through tools/release_stamp.py, and these are the faces the release run still renders. Each face's
# legends are read on every model (face-assets).
set(NP_RELEASE_EXTRA 45 12c 38e 41c 21 91 65)
set(NP_RELEASE_PARTIAL face-pixels face-app face-pressed face-render display-magnify face-switch)

# Every <n>th of the arguments, in order (a fixed sample of a sorted list), from the first.
function(np_every_nth var n)
  set(out)
  set(i 0)
  foreach(item IN LISTS ARGN)
    math(EXPR r "${i} % ${n}")
    if(r EQUAL 0)
      list(APPEND out "${item}")
    endif()
    math(EXPR i "${i} + 1")
  endforeach()
  set(${var} ${out} PARENT_SCOPE)
endfunction()

function(np_release_skips var id batch)
  string(REGEX REPLACE "-adaptive$" "" base "${id}")
  if(batch IN_LIST NP_RELEASE_PARTIAL AND NOT id IN_LIST NP_RELEASE_EXTRA AND NOT base IN_LIST NP_RELEASE_EXTRA)
    set(${var} TRUE PARENT_SCOPE)
  else()
    set(${var} FALSE PARENT_SCOPE)
  endif()
endfunction()

function(np_test_sampled var id)
  string(REGEX REPLACE "-adaptive$" "" base "${id}")
  if(id IN_LIST NP_TEST_SAMPLE OR base IN_LIST NP_TEST_SAMPLE)
    set(${var} TRUE PARENT_SCOPE)
  else()
    set(${var} FALSE PARENT_SCOPE)
  endif()
endfunction()

function(np_batch_case batch release name)
  cmake_parse_arguments(B "" "FAIL;SKIP;FIXTURE" "COMMAND" ${ARGN})
  if(NOT B_COMMAND)
    message(FATAL_ERROR "np_batch ${batch} ${name}: no COMMAND")
  endif()
  if(release)
    if(NOT NP_RELEASE_TESTS)
      return()
    endif()
    set(batch "${batch}-release")
  endif()
  list(POP_FRONT B_COMMAND program)
  if(TARGET ${program})
    set(program "$<TARGET_FILE:${program}>")
  endif()
  if(NOT DEFINED B_FAIL)
    set(B_FAIL "-")
  endif()
  if(NOT DEFINED B_SKIP)
    set(B_SKIP "-")
  endif()
  string(JOIN "\t" line "${name}" "${B_FAIL}" "${B_SKIP}" "${program}" ${B_COMMAND})
  set_property(GLOBAL APPEND PROPERTY NP_BATCH_LINES_${batch} "${line}")
  set_property(GLOBAL APPEND PROPERTY NP_BATCH_NAMES "${batch}")
  if(B_FIXTURE)
    set_property(GLOBAL APPEND PROPERTY NP_BATCH_FIXTURES_${batch} "${B_FIXTURE}")
  endif()
  if(release)
    set_property(GLOBAL PROPERTY NP_BATCH_RELEASE_${batch} TRUE)
  endif()
endfunction()

function(np_batch batch name)
  np_batch_case(${batch} FALSE ${name} ${ARGN})
endfunction()
function(np_release_batch batch name)
  np_batch_case(${batch} TRUE ${name} ${ARGN})
endfunction()
function(np_sweep id batch name)
  np_test_sampled(sampled "${id}")
  if(sampled)
    np_batch_case(${batch} FALSE ${name} ${ARGN})
  else()
    np_release_skips(skip "${id}" ${batch})
    if(NOT skip)
      np_batch_case(${batch} TRUE ${name} ${ARGN})
    endif()
  endif()
endfunction()

# As np_sweep, with the default cases named: <ids> (a list) instead of NP_TEST_SAMPLE, where one or two
# cases already cover the code (one face generator, one kind of switch).
function(np_sweep_in id ids batch name)
  if(id IN_LIST ids)
    np_batch_case(${batch} FALSE ${name} ${ARGN})
  else()
    np_release_skips(skip "${id}" ${batch})
    if(NOT skip)
      np_batch_case(${batch} TRUE ${name} ${ARGN})
    endif()
  endif()
endfunction()

function(np_batch_finish)
  find_package(Python3 COMPONENTS Interpreter QUIET)
  file(REMOVE_RECURSE "${CMAKE_BINARY_DIR}/ctest-batches")
  get_property(batches GLOBAL PROPERTY NP_BATCH_NAMES)
  if(NOT batches)
    return()
  endif()
  list(REMOVE_DUPLICATES batches)
  foreach(batch IN LISTS batches)
    get_property(lines GLOBAL PROPERTY NP_BATCH_LINES_${batch})
    get_property(release GLOBAL PROPERTY NP_BATCH_RELEASE_${batch})
    get_property(fixtures GLOBAL PROPERTY NP_BATCH_FIXTURES_${batch})
    if(fixtures)
      list(REMOVE_DUPLICATES fixtures)
    endif()
    string(JOIN "\n" content ${lines})
    set(manifest "${CMAKE_BINARY_DIR}/ctest-batches/${batch}.tsv")
    file(GENERATE OUTPUT "${manifest}" CONTENT "${content}\n")
    if(Python3_Interpreter_FOUND)
      add_test(NAME ${batch} COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/ctest_batch.py" "${manifest}")
      set_tests_properties(${batch} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 3600)
      if(fixtures)
        set_property(TEST ${batch} APPEND PROPERTY FIXTURES_REQUIRED ${fixtures})
      endif()
      if(release)
        # Release cases are whole sweeps and corpora (the UL books, every key of every face): an hour
        # each at most, ten for the batch, on a loaded machine.
        set_property(TEST ${batch} APPEND PROPERTY LABELS release)
        set_tests_properties(${batch} PROPERTIES TIMEOUT 36000 ENVIRONMENT NP_BATCH_CASE_TIMEOUT=3600)
      endif()
    else()
      # No Python: each case as its own test (the same commands, fewer reports).
      foreach(line IN LISTS lines)
        string(REPLACE "\t" ";" fields "${line}")
        list(POP_FRONT fields name fail skip)
        add_test(NAME ${batch}--${name} COMMAND ${fields})
        if(NOT fail STREQUAL "-")
          string(REPLACE "|" ";" fail "${fail}")
          set_tests_properties(${batch}--${name} PROPERTIES FAIL_REGULAR_EXPRESSION "${fail}")
        endif()
        if(NOT skip STREQUAL "-")
          set_tests_properties(${batch}--${name} PROPERTIES SKIP_RETURN_CODE ${skip})
        endif()
        if(release)
          set_property(TEST ${batch}--${name} APPEND PROPERTY LABELS release)
        endif()
        if(fixtures)
          set_property(TEST ${batch}--${name} APPEND PROPERTY FIXTURES_REQUIRED ${fixtures})
        endif()
      endforeach()
    endif()
  endforeach()
endfunction()
