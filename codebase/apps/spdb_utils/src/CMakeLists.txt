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

add_subdirectory (ASCII2Sounding)
add_subdirectory (AcPolygonStats)
add_subdirectory (AdvectPolygon)
add_subdirectory (Airep2Spdb)
add_subdirectory (extractStationLocationList)
add_subdirectory (FixStationAltitudes)
add_subdirectory (GenPoly2Mdv)
add_subdirectory (GenPolyStats2Ascii)
add_subdirectory (NetCDF2Spdb)
add_subdirectory (PrintGenPt1D)
add_subdirectory (PrintHydroStation)
add_subdirectory (PrintSigAirMet)
add_subdirectory (PrintSpdbMetar)
add_subdirectory (Rhi2Spdb)
add_subdirectory (SpdbMultSim)
add_subdirectory (SpdbSim)
add_subdirectory (SpdbXmlPut)
add_subdirectory (spdb_merge)
add_subdirectory (Taf2Spdb)
add_subdirectory (WxStn2Table)
add_subdirectory (simStations)

