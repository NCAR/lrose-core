###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/didss/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

lrose_add_app(DataFileName)
lrose_add_app(Dsr2titanAscii)
lrose_add_app(Dsr2UF)
lrose_add_app(Dsr2Vol)
lrose_add_app(File2Dsr)
lrose_add_app(Fmq2Fmq)
lrose_add_app(Fmq2MultMsgFmq)
lrose_add_app(FmqMon)
lrose_add_app(FmqTest)
lrose_add_app(GenPt2Spdb)
lrose_add_app(Hiq2Dsr)
lrose_add_app(InputWatcher)
lrose_add_app(Janitor)
lrose_add_app(LdataInformer)
lrose_add_app(LdataWatcher)
lrose_add_app(LdataMultWatcher)
lrose_add_app(LdataWriter)
lrose_add_app(Mdv2Dsr)
lrose_add_app(MultMsgFmq2Fmq)
lrose_add_app(RadMon)
lrose_add_app(Rapic2Dsr)
lrose_add_app(Scout)
lrose_add_app(Socket2File)
lrose_add_app(Test2Dsr)
lrose_add_app(TimeCalc)
lrose_add_app(VerifyGrid)
lrose_add_app(fmq_print)
lrose_add_app(ltgSpdb2GenPt)
lrose_add_app(nprtLtg2Spdb)
lrose_add_app(wsi_ingest)
lrose_add_app(wsim2mdv)

