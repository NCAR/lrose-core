###############################################################
#
# CMakeLists.txt file for cmake
#
# app name: Mdv2Image
#
# dir: lrose-core/codebase/apps/mdv_utils/src/Mdv2Image
#
# Qt app: uses QtCore and QtGui (QImage) only, no widgets,
# so it runs without a display. Colour scales from libqtplot.
###############################################################

project (Mdv2Image)

# source files

set (SRCS
      Params.cc
      Args.cc
      Mdv2Image.cc
      TiffWriter.cc
      Main.cc
    )

# Finding Qt: Qt6 if present, else Qt5; Core and Gui only

if(APPLE)
  if (DEFINED MAMBA_BUILD)
    set(Qt6_NO_OPENGL TRUE)
    set(CMAKE_DISABLE_FIND_PACKAGE_OpenGL TRUE)
  endif(DEFINED MAMBA_BUILD)
endif(APPLE)
find_package (Qt6 COMPONENTS Core Gui QUIET)
if (Qt6_FOUND)
  message(STATUS "Mdv2Image - found Qt6: ${Qt6_VERSION}")
  set (MDV2IMAGE_QT_LIBS Qt6::Core Qt6::Gui)
else()
  find_package (Qt5 COMPONENTS Core Gui REQUIRED)
  message(STATUS "Mdv2Image - found Qt5: ${Qt5_VERSION}")
  set (MDV2IMAGE_QT_LIBS Qt5::Core Qt5::Gui)
endif()

# include directories

include_directories (../../../../libs/FiltAlg/src/include)
include_directories (../../../../libs/FiltAlgVirtVol/src/include)
include_directories (../../../../libs/Fmq/src/include)
include_directories (../../../../libs/Mdv/src/include)
include_directories (../../../../libs/Ncxx/src/include)
include_directories (../../../../libs/Radx/src/include)
include_directories (../../../../libs/Refract/src/include)
include_directories (../../../../libs/Solo/src/include)
include_directories (../../../../libs/Spdb/src/include)
include_directories (../../../../libs/advect/src/include)
include_directories (../../../../libs/cidd/src/include)
include_directories (../../../../libs/contour/src/include)
include_directories (../../../../libs/dataport/src/include)
include_directories (../../../../libs/didss/src/include)
include_directories (../../../../libs/dsdata/src/include)
include_directories (../../../../libs/dsserver/src/include)
include_directories (../../../../libs/euclid/src/include)
include_directories (../../../../libs/grib/src/include)
include_directories (../../../../libs/grib2/src/include)
include_directories (../../../../libs/hydro/src/include)
include_directories (../../../../libs/kd/src/include)
include_directories (../../../../libs/physics/src/include)
include_directories (../../../../libs/qtplot/src/include)
include_directories (../../../../libs/radar/src/include)
include_directories (../../../../libs/rapformats/src/include)
include_directories (../../../../libs/rapmath/src/include)
include_directories (../../../../libs/rapplot/src/include)
include_directories (../../../../libs/shapelib/src/include)
include_directories (../../../../libs/tdrp/src/include)
include_directories (../../../../libs/titan/src/include)
include_directories (../../../../libs/toolsa/src/include)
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
set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib")
# link directories

if (DEFINED MAMBA_BUILD)
# MAMBA builds ignore system libs, use mamba libs
  link_directories (${MAMBA_LIBRARY_PATH})
else()
  if (DEFINED netCDF_LIB_DIR)
    link_directories (${netCDF_LIB_DIR})
  elseif (DEFINED netCDF_INSTALL_PREFIX)
    link_directories (${netCDF_INSTALL_PREFIX}/lib)
  endif()
  if (DEFINED HDF5_LIBRARY_DIR)
    link_directories (${HDF5_LIBRARY_DIR})
  endif()
# add serial, for odd Debian hdf5 install
  if(IS_DIRECTORY /usr/lib/x86_64-linux-gnu/hdf5/serial)
    link_directories(/usr/lib/x86_64-linux-gnu/hdf5/serial)
  endif()
  if(IS_DIRECTORY /usr/local/lib)
    link_directories (/usr/local/lib)
  endif()
  if(IS_DIRECTORY /usr/lib64)
    link_directories (/usr/lib64)
  endif()
  if(IS_DIRECTORY /usr/lib)
    link_directories (/usr/lib)
  endif()

endif(DEFINED MAMBA_BUILD)

# link libs

link_libraries (qtplot)
link_libraries (Mdv)
link_libraries (rapformats)
link_libraries (dsserver)
link_libraries (didss)
link_libraries (euclid)
link_libraries (rapmath)
link_libraries (toolsa)
link_libraries (dataport)
link_libraries (tdrp)
link_libraries (Radx)
link_libraries (Ncxx)
link_libraries (physics)
link_libraries (pthread)
link_libraries (netcdf)
link_libraries (hdf5_hl)
link_libraries (hdf5)
link_libraries (z)
link_libraries (bz2)
link_libraries (m)

# libtiff, to write TIFFs with GeoTIFF tags. Optional: without it
# TIFFs are written through the Qt imageformats plugins, untagged.

find_package (TIFF QUIET)
if (TIFF_FOUND)
  message(STATUS "Mdv2Image - found libtiff: GeoTIFF tags supported")
else()
  message(STATUS "Mdv2Image - libtiff not found: GeoTIFF tags not supported")
endif()

# If needed, generate TDRP Params.cc and Params.hh files
# from their associated paramdef.<app> file

makeTdrpParams()

# application

add_executable (Mdv2Image ${SRCS})

# the imported Qt targets bring their include dirs and flags (-fPIC)
target_link_libraries (Mdv2Image ${MDV2IMAGE_QT_LIBS})

if (TIFF_FOUND)
  target_compile_definitions (Mdv2Image PRIVATE HAVE_LIBTIFF)
  target_link_libraries (Mdv2Image TIFF::TIFF)
endif()

# add tdrp_gen as a dependency
add_dependencies(${PROJECT_NAME} tdrp_gen)

# install

install(
    TARGETS Mdv2Image
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)
