###############################################################
#
# Codebase-level CMakeLists file for lrose-core
#
# dir: lrose-core/codebase
#
# written by script createCMakeLists.py
#
###############################################################

cmake_minimum_required(VERSION 3.7)

# In-source builds are not supported: they write a Makefile into
# every source directory, overwriting the legacy Makefiles.

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR
    "In-source builds are not supported. Configure out of source, e.g.:\n"
    "  cmake -S . -B _build\n"
    "Then remove CMakeCache.txt and CMakeFiles/ from this directory.")
endif()

# Default to Release build type unless specified on command line

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Choose the build type" FORCE)
endif()

# master project name

project (lrose-core)

# set policy CMP0100 so that AUTOMOC finds .hh files
if(${CMAKE_VERSION} VERSION_GREATER "3.17.0")
  cmake_policy(SET CMP0100 NEW)
endif()
if(${CMAKE_VERSION} VERSION_GREATER "3.10.0")
  cmake_policy(SET CMP0071 NEW)
endif()

set(CMAKE_C_COMPILER_NAMES clang gcc icc cc fcc)
set(CMAKE_CXX_COMPILER_NAMES clang++ g++ icpc c++ cxx FCC CC)

# do not scan anaconda directories
set(CMAKE_IGNORE_PREFIX_PATH "$ENV{HOME}/anaconda3;$ENV{HOME}/anaconda2")
message("CMAKE_IGNORE_PREFIX_PATH: ${CMAKE_IGNORE_PREFIX_PATH}")

set(CMAKE_VERBOSE_MAKEFILE OFF)

SET(CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/../build/cmake/"
     CACHE INTERNAL "Location of our custom CMake modules.")

SET(CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/build/cmake")

set(FETCHCONTENT_QUIET false CACHE BOOL "" FORCE)

set(PACKAGE "LROSE-CORE" CACHE STRING "")

# Build selection: lrose_add_lib(), lrose_add_app() and the
# LROSE_LIBS, LROSE_APPS and LROSE_EXCLUDE_APPS options.
# See cmake/LroseSelect.cmake.

include(${CMAKE_CURRENT_LIST_DIR}/../cmake/LroseSelect.cmake)

set(MINIFORGE_ROOT "$ENV{HOME}/miniforge3")
if (DEFINED MINIFORGE_DIR)
  set(MINIFORGE_ROOT "${MINIFORGE_DIR}")
endif()

if (DEFINED MAMBA_BUILD)
# MAMBA builds ignore system includes and libs, use mamba dirs
  set(MAMBA_INCLUDE_PATH ${MINIFORGE_ROOT}/include)
  set(MAMBA_LIBRARY_PATH ${MINIFORGE_ROOT}/lib)
  set(QT_HOST_PATH ${MINIFORGE_ROOT})
  set(CMAKE_FIND_USE_CMAKE_SYSTEM_PATH FALSE)
  set(CMAKE_SYSTEM_IGNORE_PREFIX_PATH "/usr;/usr/local;/usr/lib64;/lib;/lib64;/opt/homebrew")
endif(DEFINED MAMBA_BUILD)

# Dependency groups. Targets tagged REQUIRES <group> in the manifests
# are built only if LROSE_USE_<group> is true. A group is looked for
# only if LROSE_ENABLE_<group> is ON, and is used if it is found.

# X11. Off by default for mamba builds on macOS, where the X11
# dependencies are not handled properly.

if (APPLE AND DEFINED MAMBA_BUILD)
  set(_lrose_x11_default OFF)
else()
  set(_lrose_x11_default ON)
endif()
option(LROSE_ENABLE_X11 "Build the libraries and apps that need X11" ${_lrose_x11_default})

set(LROSE_USE_X11 FALSE)
if (LROSE_ENABLE_X11)
  find_package (X11)
  if (X11_FOUND)
    set(LROSE_USE_X11 TRUE)
    if (DEFINED X11_X11_LIB)
      get_filename_component(X11_LIB_DIR ${X11_X11_LIB} DIRECTORY)
    endif()
  else()
    set(LROSE_X11_REASON "X11 not found")
  endif()
else()
  set(LROSE_X11_REASON "LROSE_ENABLE_X11 is OFF")
endif()

# Qt, 6 preferred, else 5. The Qt targets also use pkg-config.

option(LROSE_ENABLE_QT "Build the libraries and apps that need Qt" ON)

set(LROSE_USE_QT FALSE)
if (LROSE_ENABLE_QT)
  find_package (Qt6 COMPONENTS Core QUIET)
  if (NOT Qt6_FOUND)
    find_package (Qt5 COMPONENTS Core QUIET)
  endif()
  if (Qt5_FOUND)
    message(STATUS "Found Qt5: ${Qt5_VERSION}")
  elseif (Qt6_FOUND)
    message(STATUS "Found Qt6: ${Qt6_VERSION}")
  endif(Qt5_FOUND)
  find_package(PkgConfig)
  if (NOT (Qt5_FOUND OR Qt6_FOUND))
    set(LROSE_QT_REASON "Qt not found")
  elseif (NOT PKG_CONFIG_FOUND)
    set(LROSE_QT_REASON "pkg-config not found")
  else()
    set(LROSE_USE_QT TRUE)
  endif()
else()
  set(LROSE_QT_REASON "LROSE_ENABLE_QT is OFF")
endif()

if(APPLE AND LROSE_USE_QT)
  if (DEFINED MAMBA_BUILD)
# MAMBA builds ignore system libs, use mamba libs
    if (Qt5_FOUND)
      find_path(Qt5_DIR NAMES Qt5Config.cmake qt5-config.cmake HINTS ${MINIFORGE_ROOT} NO_DEFAULT_PATH)
    elseif (Qt6_FOUND)
      find_path(Qt6_DIR NAMES Qt6Config.cmake qt6-config.cmake HINTS ${MINIFORGE_ROOT} NO_DEFAULT_PATH)
    endif(Qt5_FOUND)
  else ()
    if (Qt5_FOUND)
      find_path(Qt5_DIR NAMES Qt5Config.cmake qt5-config.cmake HINTS /usr/local/Cellar/qt/*/lib/cmake/Qt5 /opt/homebrew/Cellar/qt/*/lib/cmake/Qt5 $ENV{HOME}/homebrew/Cellar/qt/*/lib/cmake/Qt5 NO_DEFAULT_PATH)
    elseif (Qt6_FOUND)
      find_path(Qt6_DIR NAMES Qt6Config.cmake qt6-config.cmake HINTS /usr/local/Cellar/qt/*/lib/cmake/Qt6 /opt/homebrew/Cellar/qt/*/lib/cmake/Qt6 $ENV{HOME}/homebrew/Cellar/qt/*/lib/cmake/Qt6 NO_DEFAULT_PATH)
    endif(Qt5_FOUND)
  endif(DEFINED MAMBA_BUILD)
endif(APPLE AND LROSE_USE_QT)

find_package (HDF5 REQUIRED COMPONENTS C)
if (HDF5_C_LIBRARY)
  get_filename_component(HDF5_LIBRARY_DIR "${HDF5_C_LIBRARY}" DIRECTORY)
endif()

message(DEBUG "HDF5_INCLUDE_DIRS: ${HDF5_INCLUDE_DIRS}")
message(DEBUG "HDF5_C_INCLUDE_DIRS: ${HDF5_C_INCLUDE_DIRS}")
message(DEBUG "HDF5_LIBRARY_DIR: ${HDF5_LIBRARY_DIR}")
message(DEBUG "HDF5_C_LIBRARY: ${HDF5_C_LIBRARY}")

foreach(_variableName ${_variableNames})
  if(_variableName MATCHES "^HDF5")
    message(DEBUG "${_variableName}=${${_variableName}}")
  endif()
endforeach()

find_package (NETCDF)
message(DEBUG "netCDF_INCLUDE_DIR: ${netCDF_INCLUDE_DIR}")
message(DEBUG "netCDF_LIB_DIR: ${netCDF_LIB_DIR}")
message(DEBUG "netCDF_INSTALL_PREFIX: ${netCDF_INSTALL_PREFIX}")

foreach(_variableName ${_variableNames})
  if(_variableName MATCHES "^netCDF")
    message(DEBUG "${_variableName}=${${_variableName}}")
  endif()
endforeach()

# find_package (LROSE)
#
message("X11_X11_INCLUDE_PATH: ${X11_X11_INCLUDE_PATH}")
message("X11_LIB_DIR: ${X11_LIB_DIR}")

# If user did not provide CMAKE_INSTALL_PREFIX, use ~/lrose
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
  set(CMAKE_INSTALL_PREFIX "$ENV{HOME}/lrose" CACHE PATH "..." FORCE)
endif()
message(STATUS "CMAKE_INSTALL_PREFIX is ${CMAKE_INSTALL_PREFIX}")

# Function for creating TDRP Params.cc and Params.hh files

function(makeTdrpParams)

  # Add a custom generator for TDRP Params.cc and Params.hh files
  # from their associated paramdef.<app> file

  set(TDRP_EXECUTABLE ${CMAKE_BINARY_DIR}/codebase/apps/tdrp/src/tdrp_gen/tdrp_gen)

  add_custom_command (
    OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/Params.hh ${CMAKE_CURRENT_SOURCE_DIR}/Params.cc
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/paramdef.${PROJECT_NAME}

    # Run tdrp_gen, explicitly using the one from this build instead of
    # any version that may be in the user's path.
    COMMAND export LD_LIBRARY_PATH=${CMAKE_BINARY_DIR}/codebase/libs/tdrp/src &&
      cd ${CMAKE_CURRENT_SOURCE_DIR} &&
      ${CMAKE_BINARY_DIR}/codebase/apps/tdrp/src/tdrp_gen/tdrp_gen
        -c++
        -f paramdef.${PROJECT_NAME}
        -prog ${PROJECT_NAME}
        -add_ncar_copyright
    COMMENT "Generating/updating Params.hh and Params.cc for ${PROJECT_NAME}"
  )

endFunction()

# Function for creating SINGLETON TDRP Params.cc and Params.hh files

function(makeTdrpSingleton)

  # Add a custom generator for TDRP Params.cc and Params.hh files
  # from their associated paramdef.<app> file

  set(TDRP_EXECUTABLE ${CMAKE_BINARY_DIR}/codebase/apps/tdrp/src/tdrp_gen/tdrp_gen)

  add_custom_command (
    OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/Params.hh ${CMAKE_CURRENT_SOURCE_DIR}/Params.cc
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/paramdef.${PROJECT_NAME}

    # Run tdrp_gen, explicitly using the one from this build instead of
    # any version that may be in the user's path.
    COMMAND export LD_LIBRARY_PATH=${CMAKE_BINARY_DIR}/codebase/libs/tdrp/src &&
      cd ${CMAKE_CURRENT_SOURCE_DIR} &&
      ${CMAKE_BINARY_DIR}/codebase/apps/tdrp/src/tdrp_gen/tdrp_gen
        -c++ -singleton
        -f paramdef.${PROJECT_NAME}
        -prog ${PROJECT_NAME}
        -add_ncar_copyright
    COMMENT "Generating/updating Params.hh and Params.cc for ${PROJECT_NAME}"
  )

endFunction()

enable_testing()

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fPIC ")
if (Qt5_FOUND)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fPIC -std=c++11 ")
else()
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fPIC -std=c++17 ")
endif(Qt5_FOUND)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -DNO_JASPER_LIB ")

# Set RPATH so that executablefinds lrose libraries without needing LD_LIBRARY_PATH

set(CMAKE_SKIP_BUILD_RPATH FALSE)
set(CMAKE_BUILD_WITH_INSTALL_RPATH FALSE)
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH FALSE)


if(${CMAKE_SYSTEM_NAME} MATCHES "Linux")
  set(CMAKE_EXE_LINKER_FLAGS "-Wl,--enable-new-dtags")
endif()

add_subdirectory(libs)
add_subdirectory(apps)

lrose_selection_summary()
