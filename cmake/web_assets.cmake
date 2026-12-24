# SPDX-License-Identifier: GPL-2.0-or-later
# Expose the host-prepared, split runtime to the development HTTP server.
# Release packagers independently validate and filter their source assets.
if(NOT EXISTS "${ASSETS}/models.json")
  return()
endif()
if(EXISTS "${WEB}/calculators/models.json" AND NOT IS_SYMLINK "${WEB}/calculators")
  return() # Keep an explicitly prepared legacy development payload together.
endif()
foreach(name calculators faceplates models.json modules cards programs overlays)
  set(dest "${WEB}/${name}")
  if(IS_SYMLINK "${dest}")
    file(READ_SYMLINK "${dest}" current)
    if(current STREQUAL "${ASSETS}/${name}")
      continue()
    endif()
    file(REMOVE "${dest}")
  elseif(EXISTS "${dest}")
    continue() # An explicitly staged local tree.
  endif()
  file(CREATE_LINK "${ASSETS}/${name}" "${dest}" SYMBOLIC)
endforeach()
