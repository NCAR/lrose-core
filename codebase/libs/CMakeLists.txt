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

