###############################################################
#
# CMakeLists.txt - auto generated from Makefile
#
# library name: Fmq
#
# written by script createCMakeLists.lib.py
#
# dir: lrose-core/codebase/libs/Fmq/src
###############################################################

project (libFmq)

# include directories

include_directories (./include)
include_directories (../../FiltAlg/src/include)
include_directories (../../FiltAlgVirtVol/src/include)
include_directories (../../Fmq/src/include)
include_directories (../../Mdv/src/include)
include_directories (../../Ncxx/src/include)
include_directories (../../Radx/src/include)
include_directories (../../Refract/src/include)
include_directories (../../Solo/src/include)
include_directories (../../Spdb/src/include)
include_directories (../../advect/src/include)
include_directories (../../cidd/src/include)
include_directories (../../contour/src/include)
include_directories (../../dataport/src/include)
include_directories (../../didss/src/include)
include_directories (../../dsdata/src/include)
include_directories (../../dsserver/src/include)
include_directories (../../euclid/src/include)
include_directories (../../grib/src/include)
include_directories (../../grib2/src/include)
include_directories (../../hydro/src/include)
include_directories (../../kd/src/include)
include_directories (../../physics/src/include)
include_directories (../../qtplot/src/include)
include_directories (../../radar/src/include)
include_directories (../../rapformats/src/include)
include_directories (../../rapmath/src/include)
include_directories (../../rapplot/src/include)
include_directories (../../shapelib/src/include)
include_directories (../../tdrp/src/include)
include_directories (../../titan/src/include)
include_directories (../../toolsa/src/include)
include_directories (${CMAKE_INSTALL_PREFIX}/include)
if (DEFINED MAMBA_BUILD)
# MAMBA builds ignore system libs, use mamba libs
  include_directories (${MAMBA_INCLUDE_PATH})
else()
  if (DEFINED netCDF_INCLUDE_DIR)
    include_directories (${netCDF_INCLUDE_DIR})
  elseif (DEFINED netCDF_INSTALL_PREFIX)
    include_directories (${netCDF_INSTALL_PREFIX}/include)
  endif()
  if (DEFINED HDF5_C_INCLUDE_DIRS)
    include_directories (${HDF5_C_INCLUDE_DIRS})
  elseif (DEFINED HDF5_INCLUDE_DIRS)
    include_directories (${HDF5_INCLUDE_DIRS})
  endif()
  if(IS_DIRECTORY /usr/include/hdf5/serial)
    include_directories (/usr/include/hdf5/serial)
  endif()
  if(IS_DIRECTORY /usr/local/include)
    include_directories (/usr/local/include)
  endif()
  # NOTE: cannot add /usr/include using include_directories()
  #add_compile_options(-I/usr/include)
  
endif(DEFINED MAMBA_BUILD)
# source files

set (SRCS
      ./DrawQueue/DrawQueue.cc
      ./DsFmq/DsFmq.cc
      ./DsFmq/DsFmqMsg.cc
      ./DsRadarQueue/DsRadarQueue.cc
      ./Fmq/Fmq.cc
      ./Fmq/FmqDevice.cc
      ./Fmq/FmqDeviceFile.cc
      ./Fmq/FmqDeviceShmem.cc
      ./GenericQueue/GenericQueue.cc
      ./NowcastQueue/NowcastProcess.cc
      ./NowcastQueue/NowcastQueue.cc
      ./RemoteUIQueue/RemoteUIQueue.cc
   )

if(APPLE)
# for apple, force static build
  add_library (Fmq STATIC ${SRCS})
else(APPLE)
# build shared library
  add_library (Fmq SHARED ${SRCS})
endif(APPLE)

# libraries this library calls; see ../../CMakeLists.txt
target_link_libraries (Fmq PRIVATE dataport didss dsserver rapformats toolsa)

# install

install(
    TARGETS Fmq
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/include")
  install(
      DIRECTORY include/
      DESTINATION include
      PATTERN "*.h"
      PATTERN "*.hh"
      PATTERN "*.hpp"
  )
endif()
