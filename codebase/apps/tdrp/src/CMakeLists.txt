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

add_subdirectory (TdrpRecurse)
add_subdirectory (TdrpSingleton)
add_subdirectory (TdrpTest)
add_subdirectory (TdrpThreaded)
add_subdirectory (tdrp_gen)
add_subdirectory (tdrp_test)

