###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/refractt/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

lrose_add_app(CalcMoisture)
lrose_add_app(Chill2netCDFSweep)
lrose_add_app(CleanupRvp8Data)
lrose_add_app(DsrAddSnr)
lrose_add_app(MdvAddSnr)
lrose_add_app(NexradA1ToRefract)
lrose_add_app(PhaseDiff)
lrose_add_app(RefractColorScales)
lrose_add_app(RefractCalib)
lrose_add_app(RefractCompute)
lrose_add_app(RefractParams2Tdrp)
lrose_add_app(RefrMerge)

