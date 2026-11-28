#
# Recursive make - makes the subdirectory code
#

include $(LROSE_CORE_DIR)/build/make_include/lrose_make_macros

TARGETS = $(GENERAL_TARGETS) $(INSTALL_TARGETS)

SUB_DIRS = \
	ASCII2Sounding \
	AcPolygonStats \
	AdvectPolygon \
	Airep2Spdb \
	extractStationLocationList \
	FixStationAltitudes \
	GenPoly2Mdv \
	GenPolyStats2Ascii \
	NetCDF2Spdb \
	PrintGenPt1D \
	PrintHydroStation \
        PrintSigAirMet \
        PrintSpdbMetar \
	Rhi2Spdb \
	SpdbMultSim \
	SpdbSim \
	SpdbXmlPut \
	spdb_merge \
        Taf2Spdb \
	WxStn2Table \
	simStations

include $(LROSE_CORE_DIR)/build/make_include/lrose_make_recursive_dir_targets

