###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/tdrp/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

lrose_add_app(TdrpRecurse)
lrose_add_app(TdrpSingleton)
lrose_add_app(TdrpTest)
lrose_add_app(TdrpThreaded)
lrose_add_app(tdrp_gen)
lrose_add_app(tdrp_test)

