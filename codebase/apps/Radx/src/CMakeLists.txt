###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/Radx/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

lrose_add_app(Ascii2Radx)
lrose_add_app(CartBeamBlock)
lrose_add_app(Dsr2Radx)
lrose_add_app(FixCfradialPaths)
lrose_add_app(FixFieldVals)
lrose_add_app(FixRadxPointing)
lrose_add_app(FixRadxValues)
lrose_add_app(GroundEchoStats)
lrose_add_app(Radx2Dsr)
lrose_add_app(Radx2Fmq)
lrose_add_app(Radx2Grid)
lrose_add_app(RadxBeamBlock)
lrose_add_app(RadxBufr)
lrose_add_app(RadxCalUpdate)
lrose_add_app(RadxCartDP)
lrose_add_app(RadxCheck)
lrose_add_app(RadxClutMon)
lrose_add_app(RadxClutter)
lrose_add_app(RadxConvert)
lrose_add_app(RadxCov2Mom)
lrose_add_app(RadxCreateVol)
lrose_add_app(RadxDiffFields)
lrose_add_app(RadxDiffVol)
lrose_add_app(RadxDwellCombine)
lrose_add_app(RadxEvad)
lrose_add_app(RadxFilter)
lrose_add_app(RadxHca)
lrose_add_app(RadxKdp)
lrose_add_app(RadxMergeFields)
lrose_add_app(RadxMergeVols)
lrose_add_app(RadxMesoCyclone)
lrose_add_app(RadxModelQc)
lrose_add_app(RadxMon)
lrose_add_app(RadxPartRain)
lrose_add_app(RadxPid)
lrose_add_app(RadxPrint)
lrose_add_app(RadxQc)
lrose_add_app(RadxQpe)
lrose_add_app(RadxRate)
lrose_add_app(RadxSim)
lrose_add_app(RadxSunMon)
lrose_add_app(RadxStats)
lrose_add_app(RadxTest)
lrose_add_app(RadxTimeStats)
lrose_add_app(RadxVolTimingStats)
lrose_add_app(TestRadxMsg)

