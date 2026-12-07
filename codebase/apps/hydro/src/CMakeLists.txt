###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/hydro/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

lrose_add_app(BasinGenPt2Symprod)
lrose_add_app(BasinPrecip)
lrose_add_app(BasinPrecipSpdb2Xml)
lrose_add_app(PrecipAccum)
lrose_add_app(RainGage)
lrose_add_app(RateAccum)

