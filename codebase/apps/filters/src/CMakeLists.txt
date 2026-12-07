###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/filters/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

lrose_add_app(ApRemoval)
lrose_add_app(BrightBand)
lrose_add_app(ClutterRemove)
lrose_add_app(LogFilter)
lrose_add_app(NoiseFilter)
lrose_add_app(stratiform_filter)
lrose_add_app(tops_filter)

