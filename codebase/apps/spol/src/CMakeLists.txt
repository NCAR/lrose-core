###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/spol/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

add_subdirectory (SpolAngles2Fmq)
add_subdirectory (SpolCal2Xml)
add_subdirectory (SpolDishTemp2Spdb)
add_subdirectory (SpolS2DAngles)
add_subdirectory (SpolSysconRelay)
add_subdirectory (SpolTsMonitor)
add_subdirectory (SpolTs2Fmq)
add_subdirectory (SpolWarnSms)

