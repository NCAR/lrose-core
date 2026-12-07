###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/trec/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

lrose_add_app(ctrec)
lrose_add_app(GridForecast)
lrose_add_app(TrecGauge2Spdb)

