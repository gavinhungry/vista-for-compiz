# Writes the git commit being built to OUTPUT as VISTA_VERSION, leaving the
# file alone if it hasn't changed so nothing rebuilds needlessly.

execute_process (
  COMMAND git describe --always --dirty
  WORKING_DIRECTORY ${SOURCE_DIR}
  OUTPUT_VARIABLE version
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET)
if (NOT version)
  set (version "unknown")
endif ()

set (content "#define VISTA_VERSION \"${version}\"\n")
if (EXISTS ${OUTPUT})
  file (READ ${OUTPUT} old)
endif ()
if (NOT "${old}" STREQUAL "${content}")
  file (WRITE ${OUTPUT} "${content}")
endif ()
