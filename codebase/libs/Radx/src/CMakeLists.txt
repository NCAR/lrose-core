###############################################################
#
# CMakeLists.txt - auto generated from Makefile
#
# library name: Radx
#
# written by script createCMakeLists.lib.py
#
# dir: lrose-core/codebase/libs/Radx/src
###############################################################

project (libRadx)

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
      ./Bufr/BufrFile.cc
      ./Bufr/BufrRadxFile.cc
      ./Bufr/BufrProduct.cc
      ./Bufr/BufrProductGeneric.cc
      ./Bufr/BufrProduct_204_31_X.cc
      ./Bufr/BufrProduct_gsi.cc
      ./Bufr/TableMapKey.cc
      ./Bufr/TableMapElement.cc
      ./Bufr/TableMap.cc
      ./Bufr/BufrTables.cc
      ./Cf2/Cf2RadxFile.cc
      ./Cf2/Cf2RadxFile_read.cc
      ./Cf2/Cf2RadxFile_write.cc
      ./Cfarr/CfarrNcRadxFile.cc
      ./DOE/DoeNcRadxFile.cc
      ./D3R/D3rNcRadxFile.cc
      ./Dorade/DoradeData.cc
      ./Dorade/DoradeRadxFile.cc
      ./EEC/EdgeNcRadxFile.cc
      ./Fm301/Fm301RadxFileParams.cc
      ./Fm301/Fm301RadxFile.cc
      ./Fm301/Fm301RadxFile_read.cc
      ./Fm301/Fm301RadxFile_write.cc
      ./Fm301/RadxFm301Str.cc
      ./ForayNc/ForayNcRadxFile.cc
      ./ForayNc/ForayNcRadxFile_read.cc
      ./ForayNc/ForayNcRadxFile_write.cc
      ./Gamic/GamicHdf5RadxFile.cc
      ./Gematronik/GemBlob.cc
      ./Gematronik/GemRadxFile.cc
      ./Gematronik/GemInputField.cc
      ./Gematronik/GemSweepField.cc
      ./HaloPhotonics/HaloRadxFile.cc
      ./Hrd/HrdRadxFile.cc
      ./Leosphere/LeoRadxFile.cc
      ./Leosphere/LeoCf2RadxFile.cc
      ./Ncf/NcfRadxFile.cc
      ./Ncf/NcfRadxFile_read.cc
      ./Ncf/NcfRadxFile_write.cc
      ./Ncf/RadxNcfStr.cc
      ./Nexrad/NexradCmdRadxFile.cc
      ./Nexrad/NexradData.cc
      ./Nexrad/NexradLoc.cc
      ./Nexrad/NexradRadxFile.cc
      ./Nexrad/NexradVcp.cc
      ./Nexrad/NidsData.cc
      ./Nexrad/NidsRadxFile.cc
      ./NoaaFsl/NoaaFslRadxFile.cc
      ./Noxp/NoxpNcRadxFile.cc
      ./NsslMrd/NsslMrdRadxFile.cc
      ./Odim/OdimHdf5RadxFile.cc
      ./Radx/ByteOrder.cc
      ./Radx/PseudoRhi.cc
      ./Radx/Radx.cc
      ./Radx/RadxAngleHist.cc
      ./Radx/RadxAzElev.cc
      ./Radx/RadxBuf.cc
      ./Radx/RadxComplex.cc
      ./Radx/RadxCfactors.cc
      ./Radx/RadxEvent.cc
      ./Radx/RadxField.cc
      ./Radx/RadxFile.cc
      ./Radx/RadxFuzzyF.cc
      ./Radx/RadxFuzzy2d.cc
      ./Radx/RadxGeoref.cc
      ./Radx/RadxMsg.cc
      ./Radx/RadxPacking.cc
      ./Radx/RadxPath.cc
      ./Radx/RadxPlatform.cc
      ./Radx/RadxRangeGeom.cc
      ./Radx/RadxRay.cc
      ./Radx/RadxRcalib.cc
      ./Radx/RadxReadDir.cc
      ./Radx/RadxRemap.cc
      ./Radx/RadxSweep.cc
      ./Radx/RadxStatusXml.cc
      ./Radx/RadxStr.cc
      ./Radx/RadxTime.cc
      ./Radx/RadxTimeList.cc
      ./Radx/RadxVol.cc
      ./Radx/RadxXml.cc
      ./Radx/RayxData.cc
      ./Radx/RayxMapping.cc
      ./Rapic/Linebuff.cc
      ./Rapic/PPIField.cc
      ./Rapic/RapicRadxFile.cc
      ./Rapic/RapicRay.cc
      ./Rapic/ScanParams.cc
      ./Rapic/sRadl.cc
      ./Raxpol/RaxpolNcRadxFile.cc
      ./Sigmet/SigmetRadxFile.cc
      ./Tdwr/TdwrLoc.cc
      ./Tdwr/TdwrRadxFile.cc
      ./Twolf/TwolfRadxFile.cc
      ./Uf/UfData.cc
      ./Uf/UfRadxFile.cc
   )

if(APPLE)
# for apple, force static build
  add_library (Radx STATIC ${SRCS})
else(APPLE)
# build shared library
  add_library (Radx SHARED ${SRCS})
endif(APPLE)

# Radx calls tdrp (Fm301RadxFileParams is TDRP-generated). Recording
# that in libRadx.so means programs outside lrose-core (vortrac,
# samurai) link with just -lRadx, in any library order. Without it,
# linkers using --as-needed (Debian, Ubuntu) drop libtdrp when it is
# listed before libRadx. PUBLIC because Radx headers include tdrp.h.
# INSTALL_RPATH $ORIGIN: libtdrp.so is installed beside libRadx.so, and
# a program's own RUNPATH is not searched for its libraries' dependencies.
target_link_libraries (Radx PUBLIC tdrp)
set_target_properties (Radx PROPERTIES INSTALL_RPATH "$ORIGIN")

# install

install(
    TARGETS Radx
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
