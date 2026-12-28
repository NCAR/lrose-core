###############################################################
#
# Top-level CMakeLists file for lrose-core
#
# dir: lrose-core
#
# written by script createCMakeLists.py
#
###############################################################

cmake_minimum_required(VERSION 3.16)

# In-source builds are not supported: they write a Makefile into
# every source directory, overwriting the legacy Makefiles.

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR
    "In-source builds are not supported. Configure out of source, e.g.:\n"
    "  cmake -S . -B build/default\n"
    "Then remove CMakeCache.txt and CMakeFiles/ from this directory.")
endif()

project (lrose-core)

add_subdirectory(codebase)

