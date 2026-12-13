###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/libs
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# Each library links the libraries it calls (target_link_libraries in
# its CMakeLists.txt), so its .so records them and a program outside
# lrose-core can link with just, say, -lradar, in any library order.
# Linkers using --as-needed (Debian, Ubuntu) otherwise drop a library
# that is listed before the libraries that call it.
#
# The links are PRIVATE, so the link lines of the apps here, which list
# every library themselves, are unchanged. The libraries form no
# cycles, which shared libraries require.
#
# Settings here are inherited by every library directory below:
#   - where to find the external libraries the libraries call, the
#     same directories the apps use;
#   - INSTALL_RPATH $ORIGIN: the lrose libraries are installed in one
#     directory, and a program's own RUNPATH is not searched for the
#     dependencies of its libraries, so each library carries its own.

if (DEFINED MAMBA_BUILD)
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
  # Debian and Ubuntu install the HDF5 libraries here
  if (IS_DIRECTORY /usr/lib/x86_64-linux-gnu/hdf5/serial)
    link_directories (/usr/lib/x86_64-linux-gnu/hdf5/serial)
  endif()
  if (DEFINED X11_LIB_DIR)
    link_directories (${X11_LIB_DIR})
  endif()
  if (IS_DIRECTORY /usr/local/lib)
    link_directories (/usr/local/lib)
  endif()
endif(DEFINED MAMBA_BUILD)

set (CMAKE_INSTALL_RPATH "$ORIGIN")

# subdirectories

lrose_add_lib(FiltAlg)
lrose_add_lib(FiltAlgVirtVol)
lrose_add_lib(Fmq)
lrose_add_lib(Mdv)
lrose_add_lib(Ncxx)
lrose_add_lib(Radx)
lrose_add_lib(Refract)
lrose_add_lib(Solo)
lrose_add_lib(Spdb)
lrose_add_lib(advect)
lrose_add_lib(cidd REQUIRES X11)
lrose_add_lib(contour)
lrose_add_lib(dataport)
lrose_add_lib(didss)
lrose_add_lib(dsdata)
lrose_add_lib(dsserver)
lrose_add_lib(euclid)
lrose_add_lib(grib)
lrose_add_lib(grib2)
lrose_add_lib(hydro)
lrose_add_lib(kd)
lrose_add_lib(physics)
lrose_add_lib(qtplot REQUIRES QT)
lrose_add_lib(radar)
lrose_add_lib(rapformats)
lrose_add_lib(rapmath)
lrose_add_lib(rapplot REQUIRES X11)
lrose_add_lib(shapelib)
lrose_add_lib(tdrp)
lrose_add_lib(titan)
lrose_add_lib(toolsa)

