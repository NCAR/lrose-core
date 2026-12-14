###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/spdb_utils/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

lrose_add_app(ASCII2Sounding REQUIRES X11)
lrose_add_app(AcPolygonStats)
lrose_add_app(AdvectPolygon)
lrose_add_app(Airep2Spdb)
lrose_add_app(extractStationLocationList)
lrose_add_app(FixStationAltitudes)
lrose_add_app(GenPoly2Mdv)
lrose_add_app(GenPolyStats2Ascii)
lrose_add_app(NetCDF2Spdb)
lrose_add_app(PrintGenPt1D)
lrose_add_app(PrintHydroStation)
lrose_add_app(PrintSigAirMet)
lrose_add_app(PrintSpdbMetar)
lrose_add_app(Rhi2Spdb)
lrose_add_app(SpdbSim)
lrose_add_app(SpdbXmlPut)
lrose_add_app(spdb_merge)
lrose_add_app(WxStn2Table)
lrose_add_app(simStations)

