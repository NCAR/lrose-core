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

lrose_add_app(SpolAngles2Fmq)
lrose_add_app(SpolCal2Xml)
lrose_add_app(SpolDishTemp2Spdb)
lrose_add_app(SpolS2DAngles)
lrose_add_app(SpolSysconRelay)
lrose_add_app(SpolTsMonitor)
lrose_add_app(SpolTs2Fmq)
lrose_add_app(SpolWarnSms)

