###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/titan/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

lrose_add_app(AcPosnAscii2Spdb)
lrose_add_app(CaseStats)
lrose_add_app(ClutterAuto)
lrose_add_app(ClutterCompute)
lrose_add_app(DistFit)
lrose_add_app(EchoTops)
lrose_add_app(EsdAcIngest)
lrose_add_app(FilterStorms)
lrose_add_app(HailKE)
lrose_add_app(HailKEswath)
lrose_add_app(OpticalFlow)
lrose_add_app(PartialProps)
lrose_add_app(PrintTitanFiles)
lrose_add_app(PrintTitanServer)
lrose_add_app(Radx2Esd)
lrose_add_app(RdasSim)
lrose_add_app(RdasSimTest)
lrose_add_app(RdasTest)
lrose_add_app(Rview REQUIRES X11)
lrose_add_app(ScaleSep)
lrose_add_app(SeedTable2CaseTracks)
lrose_add_app(StormInit2Field)
lrose_add_app(StormInitBdry)
lrose_add_app(StormInitClimatology)
lrose_add_app(StormInitDetect)
lrose_add_app(StormInitFieldExtract)
lrose_add_app(StormInitLocDump)
lrose_add_app(StormInitLocation)
lrose_add_app(StormModel)
lrose_add_app(Storms2Xml)
lrose_add_app(Storms2Xml2)
lrose_add_app(TimeHist REQUIRES X11)
lrose_add_app(TimeProps)
lrose_add_app(Titan)
lrose_add_app(TitanSelect)
lrose_add_app(TitanVectors2Mdv)
lrose_add_app(TrackGridStats)
lrose_add_app(TrackMatch)
lrose_add_app(TrackProps)
lrose_add_app(Tracks2Ascii)
lrose_add_app(TstormTemporalSmooth)
lrose_add_app(Tstorms2GenPoly)
lrose_add_app(Tstorms2NetCDF)
lrose_add_app(Tstorms2Shapefile)
lrose_add_app(Tstorms2Spdb)
lrose_add_app(Tstorms2Xml)
lrose_add_app(UpdateStormFields)
lrose_add_app(UpdateStormSpeeds)
lrose_add_app(VerifyTracks)
lrose_add_app(grid_forecast)
lrose_add_app(latlon2xy)
lrose_add_app(storms_to_ascii)
lrose_add_app(storms_to_tifs)
lrose_add_app(test_tserver)
lrose_add_app(titan_print)
lrose_add_app(track_print)
lrose_add_app(tstorm_refl_fcst)
lrose_add_app(verify_day)
lrose_add_app(verify_tracks)

