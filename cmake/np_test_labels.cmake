# SPDX-License-Identifier: GPL-2.0-or-later
# Per-area CTest labels: `ctest -L <area>` runs one area, `ctest -L <area> -LE release`
# without the release-only batches. Included last from CMakeLists.txt so every test exists.
# Labels only: no test's command, timeout, fixtures or pass criteria change.
# tools/ctest_areas.md lists each label with its typical time.
#
# Two kinds of label. Topic labels (cards, programs, faces, kml, web, android,
# win32, display, peripherals) go by what the test checks; "core" is every test with no topic
# label. display and peripherals were carved out of core so each area runs in under a minute
# at -j4 (tools/ctest_areas.md).
# Family labels (classic, woodstock, topcat, spice, voyager, hp41, hp01, 95c)
# go by the model named in the test; a test can have several, and card and
# program tests are left out of them so `ctest -L classic` is not 70% pac replays.
# Labels set elsewhere (release on the release-only batches, programs, pacs) are kept.

# (label regex...) matched against the test name; the first element is the label.
set(np_topic_rules
  "cards|^card-|^teenix-|^ul-pacs|^pac-|^hp65-card|^hp6797|^hp41-pacs"
  "programs|^programs?-|^hpcalc-|^voyager-hp|^voyager-book|^hp41-ul-books"
  "faces|^face-|^faces-|^embedded-paper|^aspect-|^segment-coverage|^layout-render|^layout-models|^hp01-assets|^back-|^strict-asserts$"
  "kml|^kml-|^skin-|^package-skins|^keymap|^layout-"
  "web|^web-"
  "android|android"
  "win32|^win32-"
  "display|^display-|^dm-|^paused-display|^review-render|^panamatik|^default-faces"
  "peripherals|^hp41-hpil|^hpil-|^hp41-host-clock|^hp41-infrared|^thermal-|^timer-|^realtime-|^paper-|^topcat-paper")
set(np_family_rules
  "classic|35|35-early|35-later|45|45-early|55|65|70|80|classic"
  "woodstock|19c|21|22|25|25c|27|29c|67|woodstock"
  "topcat|91|92|95c|97|topcat"
  "spice|31e|32e|33|33c|33e|34c|37e|38|38c|38e|spice"
  "voyager|10c|11c|12c|15c|15c-192|16c|16c-extended|16c-plus|voyager"
  "hp41|41|41c|41cv|41cx|hp41|v41|overlay"
  "hp01|01|hp01|cricket"
  "95c|95c|hp95c")

get_property(np_label_tests DIRECTORY PROPERTY TESTS)
foreach(np_test IN LISTS np_label_tests)
  set(np_topic FALSE)
  get_property(np_have TEST ${np_test} PROPERTY LABELS)
  if(np_have MATCHES "(^|;)programs(;|$)")
    set(np_topic TRUE)   # labelled where it is defined; stays out of "core" and the family labels
  endif()
  foreach(np_rule IN LISTS np_topic_rules)
    string(REPLACE "|" ";" np_parts "${np_rule}")
    list(POP_FRONT np_parts np_label)
    foreach(np_pat IN LISTS np_parts)
      if(np_test MATCHES "${np_pat}")
        set_property(TEST ${np_test} APPEND PROPERTY LABELS ${np_label})
        set(np_topic TRUE)
        break()
      endif()
    endforeach()
  endforeach()
  if(NOT np_topic)
    set_property(TEST ${np_test} APPEND PROPERTY LABELS core)
  endif()
  get_property(np_have TEST ${np_test} PROPERTY LABELS)
  if(NOT np_have MATCHES "(^|;)(cards|programs)(;|$)")
    foreach(np_rule IN LISTS np_family_rules)
      string(REPLACE "|" ";" np_parts "${np_rule}")
      list(POP_FRONT np_parts np_label)
      foreach(np_model IN LISTS np_parts)
        if(np_test MATCHES "(^|-)${np_model}(-|$)")
          set_property(TEST ${np_test} APPEND PROPERTY LABELS ${np_label})
          break()
        endif()
      endforeach()
    endforeach()
  endif()
endforeach()
