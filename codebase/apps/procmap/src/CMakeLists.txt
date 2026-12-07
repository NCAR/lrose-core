###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/procmap/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

lrose_add_app(print_procmap)
lrose_add_app(procmap)
lrose_add_app(procmap_register)
lrose_add_app(procmap_unregister)
lrose_add_app(test_procmap)

