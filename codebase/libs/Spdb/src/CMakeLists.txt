###############################################################
#
# CMakeLists.txt - auto generated from Makefile
#
# library name: Spdb
#
# written by script createCMakeLists.lib.py
#
# dir: lrose-core/codebase/libs/Spdb/src
###############################################################

project (libSpdb)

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
      ./DsSpdb/DsSpdb.cc
      ./DsSpdb/DsSpdbInput.cc
      ./DsSpdb/DsSpdbThreaded.cc
      ./DsSpdb/DsSpdbMsg.cc
      ./DsSymprodServer/DsSymprodServer.cc
      ./FltRoute/FltRoute.cc
      ./FltRoute/PosnRpt.cc
      ./FltRoute/WayPoint.cc
      ./FirLoc/FirLoc.cc
      ./ltg/LtgSpdbBuffer.cc
      ./Sounding/Sounding.cc
      ./Sounding/SoundingUtils.cc
      ./Sounding/SoundingGet.cc
      ./Sounding/SoundingPut.cc
      ./Spdb/Spdb.cc
      ./StationLoc/StationLoc.cc
      ./StormThresholds/ThresholdBiasMapping.cc
      ./StormThresholds/MultiThreshBiasMapping.cc
      ./Symprod/Symprod.cc
      ./Symprod/Symprod_add.cc
      ./Symprod/Symprod_be.cc
      ./Symprod/Symprod_print.cc
      ./Symprod/Symprod_transform.cc
      ./Symprod/SymprodObj.cc
      ./WxHazards/ConvRegionHazard.cc
      ./WxHazards/ConvRegionHazardExt.cc
      ./WxHazards/WxHazard.cc
      ./WxHazards/WxHazardBuffer.cc
      ./WxHazards/WxHazardFactory.cc
   )

if(APPLE)
# for apple, force static build
  add_library (Spdb STATIC ${SRCS})
else(APPLE)
# build shared library
  add_library (Spdb SHARED ${SRCS})
endif(APPLE)

# libraries this library calls; see ../../CMakeLists.txt
target_link_libraries (Spdb PRIVATE dataport didss dsserver euclid rapformats rapmath toolsa)

# install

install(
    TARGETS Spdb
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
