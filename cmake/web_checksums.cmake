# SPDX-License-Identifier: GPL-2.0-or-later
# Build-time runtime pairing manifest; release packaging hashes its full tree.
# Run after the Emscripten linker has completed both outputs.
if(NOT DEFINED RUNTIME_DIR OR NOT IS_DIRECTORY "${RUNTIME_DIR}")
  message(FATAL_ERROR "RUNTIME_DIR must name an existing build output directory")
endif()
set(checksums "")
foreach(name IN ITEMS nonpareil_js.js nonpareil_js.wasm)
  set(path "${RUNTIME_DIR}/${name}")
  if(NOT EXISTS "${path}" OR IS_DIRECTORY "${path}")
    file(REMOVE "${RUNTIME_DIR}/SHA256SUMS" "${RUNTIME_DIR}/SHA256SUMS.tmp")
    message(FATAL_ERROR "Missing browser runtime: ${path}")
  endif()
  file(SIZE "${path}" size)
  if(size EQUAL 0)
    file(REMOVE "${RUNTIME_DIR}/SHA256SUMS" "${RUNTIME_DIR}/SHA256SUMS.tmp")
    message(FATAL_ERROR "Empty browser runtime: ${path}")
  endif()
  file(SHA256 "${path}" digest)
  string(APPEND checksums "${digest}  ${name}\n")
endforeach()
# Publish only a complete manifest; never hash the manifest itself.
file(WRITE "${RUNTIME_DIR}/SHA256SUMS.tmp" "${checksums}")
file(RENAME "${RUNTIME_DIR}/SHA256SUMS.tmp" "${RUNTIME_DIR}/SHA256SUMS")
