###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/libs/Spdb
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

add_subdirectory (src)

# Tests - hand-added, keep if this file is regenerated.
# Off by default; see test/README.md.

option(LROSE_BUILD_TESTS "Build the library tests" OFF)
if (LROSE_BUILD_TESTS)
  add_subdirectory (test)
endif()

