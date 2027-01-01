# SPDB usage survey

Companion to [SpdbReview.md](SpdbReview.md) and [SpdbUpgradePlan.md](SpdbUpgradePlan.md).
Covers lrose-core, Lucid, HawkEye, CIDD and lrose-jazz. The survey is grep-based, so product IDs taken from param files are not counted.

Repos surveyed:
- lrose-core `codebase` (branch `spdb-devel`, HEAD 5c309ea67)
- `deprecated/apps/cidd/src/CIDD` (CIDD, end-of-life)
- `~/git/lrose-jazz/codebase/java` (master)
- Spot checks: `~/git/lrose-titan`, `~/git/lrose-displays/params`, `~/git/lrose-projects-eolbase`

All paths below are relative to `codebase/` unless they say otherwise.

## 0. Key architectural facts (these set the migration scope)

1. **Every file access goes through one class, `Spdb` (libs/Spdb/src/Spdb/Spdb.cc, 4289 lines).**
   `DsSpdb` (libs/Spdb/src/DsSpdb/DsSpdb.cc) calls `DsLOCATOR.resolve()` (DsSpdb.cc:1756-1763). It then
   either calls the local `Spdb` methods (`_isLocal`) or sends a `DsSpdbMsg` to a server.
   Both servers do their work through the same local code path:
   - `DsSpdbServer` (apps/dsserver/src/DsSpdbServer/DsSpdbServer.cc:265, 688, 905) uses `DsSpdb::doMsgGet` and `DsSpdb::doMsgPut`.
   - `DsSymprodServer` (libs/Spdb/src/DsSymprodServer/DsSymprodServer.cc:~280) uses `DsSpdb::doMsgGet`.

   So replacing the `Spdb` backend covers: all client apps, both server types, and every remote client
   (Lucid, CIDD, Jazz). No app outside libs/Spdb opens `.indx` or `.data` files itself (details in section 3).
2. **Definition of "local":** a URL with no protocol, or `spdbp:://localhost::dir` with no port or translator, is read
   directly from disk through `Spdb`. A URL with a translator (`spdbp:Metar2Symprod:...`) or a remote host goes to a server.
   Most apps are therefore "both": the URL in the param file decides.
3. **The on-disk layout is also the public layout seen through the API:**
   - Daily files `YYYYMMDD.indx` and `YYYYMMDD.data` (Spdb.cc:65-66, 2093).
   - `header_t` has `minute_posn[1440]`, `max_duration`, `earliest_valid` and `latest_expire` (Spdb_typedefs.hh:96-122).
   - `chunk_ref_t` holds `ti32 valid/expire`, `si32 data_type`/`data_type2`, and `ui32 offset`/`len` (Spdb_typedefs.hh:136-141).
   - `aux_ref_t` holds `write_time`, `compression` and `tag[24]` (Spdb_typedefs.hh:~150-155).

   After a get, `chunk_ref_t.offset` is rewritten to be an offset into the in-memory data buffer (Spdb.cc:3482, 2017).
   The same struct therefore serves as the on-disk index entry, the in-memory ref, and the wire format.
4. **The default put mode is `putModeOver`** (Spdb.cc:84). About 60 writers never call `setPutMode()`, so they
   depend on Over semantics. Over replaces the first stored entry with the same (valid_time, data_type, data_type2),
   and reuses the data slot in place if the new chunk fits (Spdb.cc:3683-3725).

## 1. Inventory of apps using SPDB

Method: grep for `#include <Spdb/...>`, and for the lib wrappers that reach SPDB indirectly
(`radar/TempProfile`, `dsdata/TstormMgr`, `FiltAlgVirtVol/ShapePolygons`, `Sounding{Get,Put}`, `DsTimeListTrigger`). For each hit I
extracted the get/put calls and the `SPDB_*_ID` constants, then corrected entries by hand.

Some apps include the headers but do not use SPDB (dead includes), so they are left out of the table:
- titan/Storms2Xml, titan/Tstorms2NetCDF, titan/HailKEswath, radar/Mpd2Radx, hydro/RateAccum.
- Also left out: RadxCartDP and TitanDP (they use the TempProfile type only, with a model profile), RadxQpe and RefractCalib
  (DsUrlTrigger with `isSpdb=false`), and Colide (compileTimeList is DsMdvx).

Columns:
- **R/W:** R = read, W = write.
- **IDs:** `SPDB_*_ID` without the prefix or suffix.
- **Get:** the get modes used.
- **Put:** the put modes. "default(Over)" means `setPutMode` is never called.

Product IDs are those named literally in the code. Many apps take the ID from params (e.g. SpdbXmlPut, spdb_merge), so the ID can be empty.

### Summary counts

| Group | # apps |
|---|---|
| ingest | 34 |
| dsserver (22 symprod servers + DsSpdbServer, DsProxyServer, SpdbQuery, SpdbXml2Table) | 25 (+1 symprod server in hydro) |
| radar | 23 |
| spdb_utils (19 built + SpdbMultSim not built) | 20 |
| titan | 20 |
| Radx | 11 |
| didss, hydro, mdv_utils (4 each), spol (3), awc/interp/physics/refractt/trec (1 each) | 20 |
| **Total** | **153** |

- Split by access: about 65 write-only, about 59 read-only (22 of these are symprod servers), 28 read+write, 1 proxy.
- Libraries that use SPDB internally: libs/radar (`TempProfile`, getClosest for soundings), libs/dsdata (`TstormMgr`, `DsUrlTriggerArchive`,
  `SpdbTimeListHandler`/`DsTimeListTrigger`, `AcarsDataPoint`), libs/FiltAlg (`Boundaries` with getFirstAfter, put and **erase**; `Info`
  writes XML with Over), libs/FiltAlgVirtVol (`ShapePolygons`, GenPoly with Add), and libs/titan (`TitanSpdb`, tstorm struct packing only).
- Unused library classes: `DsSpdbInput`, `LtgSpdbBuffer`. The orphan header `include/Spdb/DsSpdbServer.hh` has no
  implementation in libs; the real class lives in apps/dsserver/src/DsSpdbServer.

### Full table

| Dir | App | R/W | Class(es) | Product IDs | Get modes | Put modes |
|---|---|---|---|---|---|---|
| spdb_utils | ASCII2Sounding | W | SoundingPut | SNDG |  | Over (SoundingPut default) |
| spdb_utils | AcPolygonStats | R | DsSpdb |  | Interval |  |
| spdb_utils | AdvectPolygon | R/W | DsSpdb | GENERIC_POLYLINE | Interval | AddUnique |
| spdb_utils | Airep2Spdb | W | DsSpdb | ASCII, PIREP |  | Over |
| spdb_utils | FixStationAltitudes | R/W | DsSpdb | STATION_REPORT | Interval | default(Over) |
| spdb_utils | GenPoly2Mdv | R | DsSpdb Spdb |  | Interval |  |
| spdb_utils | GenPolyStats2Ascii | R | DsSpdb | GENERIC_POLYLINE | Interval |  |
| spdb_utils | NetCDF2Spdb | W | DsSpdb | AC_POSN, AC_POSN_WMOD, LTG |  | default(Over) |
| spdb_utils | PrintGenPt1D | R | DsSpdb |  | Interval |  |
| spdb_utils | PrintHydroStation | R | DsSpdb |  | Interval |  |
| spdb_utils | PrintSigAirMet | R | DsSpdb |  | Interval Valid setCheckWriteTimeOnGet |  |
| spdb_utils | PrintSpdbMetar | R | DsSpdb | ASCII, RAW_METAR, STATION_REPORT | Closest Exact FirstAfter FirstBefore Interval Latest Valid |  |
| spdb_utils | Rhi2Spdb | W | DsSpdb | GENERIC_POINT |  | default(Over) |
| spdb_utils | SpdbMultSim (NOT BUILT) | R/W | DsSpdb Spdb |  | FirstAfter | Add |
| spdb_utils | SpdbSim | R/W | DsSpdb Spdb | AC_DATA, AC_GEOREF, AC_POSN, AC_POSN_WMOD, GENERIC_POINT, GENERIC_POLYLINE, LTG, SIGAIRMET, SIGMET, SNDG, SNDG_PLUS, STATION_REPORT | Interval | Add |
| spdb_utils | SpdbXmlPut | W | DsSpdb |  |  | Over |
| spdb_utils | WxStn2Table | R | DsSpdb |  | Interval |  |
| spdb_utils | extractStationLocationList | R | DsSpdb |  | Interval |  |
| spdb_utils | simStations | W | DsSpdb | STATION_REPORT |  | default(Over) |
| spdb_utils | spdb_merge | R/W | DsSpdb |  | Interval | Over |
| Radx | FixFieldVals | R/W | DsSpdb | XML | Closest | default(Over) |
| Radx | RadxCalUpdate | R | DsSpdb |  | Closest |  |
| Radx | RadxClutMon | W | DsSpdb | XML |  | default(Over) |
| Radx | RadxCov2Mom | R/W | DsSpdb | XML | Closest | default(Over) |
| Radx | RadxDiffFields | W | DsSpdb | XML |  | default(Over) |
| Radx | RadxEvad | W | SoundingPut | SNDG |  | Over |
| Radx | RadxHca | R | DsSpdb, TempProfile | SNDG (TempProfile), XML | Closest |  |
| Radx | RadxMesoCyclone | W | FiltAlgVirtVol::ShapePolygons | GENERIC_POLYLINE |  | Add |
| Radx | RadxPartRain | R/W | DsSpdb, TempProfile | SNDG (TempProfile), XML | Closest | default(Over) |
| Radx | RadxQc | R | DsSpdb, TempProfile | SNDG (TempProfile), XML | Closest |  |
| Radx | RadxSunMon | R/W | DsSpdb | XML | Closest | default(Over) |
| awc | LtgSpdb2Mdv | R | DsSpdb | GENERIC_POINT, LTG_GROUP | Interval |  |
| didss | GenPt2Spdb | W | DsSpdb | GENERIC_POINT |  | default(Over) |
| didss | VerifyGrid | W | Spdb (direct) | VERGRID_REGION |  | default(Over) |
| didss | ltgSpdb2GenPt | R/W | DsSpdb Spdb | GENERIC_POINT | Closest Exact FirstAfter FirstBefore Interval Latest Valid | default(Over) |
| didss | nprtLtg2Spdb | W | DsSpdb | LTG |  | default(Over) |
| dsserver | AcTrack2Symprod | R (server) | DsSymprodServer + Spdb (extra local reads) | AC_POSN, AC_POSN_WMOD, AC_DATA -> SYMPROD | client-driven + Interval (track history) |  |
| dsserver | Acars2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | ACARS, SYMPROD -> SYMPROD | client-driven (all) |  |
| dsserver | Bdry2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | BDRY -> SYMPROD | client-driven (all) |  |
| dsserver | DsProxyServer | proxy | DsSpdbMsg (URL part only) | any | pass-through |  |
| dsserver | DsSpdbServer | R/W (server) | own DsSpdbServer class; DsSpdb::doMsgGet/doMsgPut -> local Spdb | any | all modes incl. TimeList, refs-only, unique, h/v limits | Over Add Once AddUnique Erase; forwarding |
| dsserver | FltPath2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | FLT_PATH -> SYMPROD | client-driven (all) |  |
| dsserver | GenPoly2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | GENERIC_POLYLINE -> SYMPROD | client-driven (all) |  |
| dsserver | GenPt2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | COMBO_POINT, GENERIC_POINT -> SYMPROD | client-driven (all) |  |
| dsserver | GenPtField2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | GENERIC_POINT -> SYMPROD | client-driven (all) |  |
| dsserver | HydroStation2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | HYDRO_STATION -> SYMPROD | client-driven (all) |  |
| dsserver | IcingAirmet2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | XML -> SYMPROD | client-driven (all) |  |
| dsserver | Ltg2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | LTG -> SYMPROD | client-driven (all) |  |
| dsserver | Mad2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | MAD, XML -> SYMPROD | client-driven (all) |  |
| dsserver | Metar2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | STATION_REPORT -> SYMPROD | client-driven (all) |  |
| dsserver | Pirep2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | PIREP, SYMPROD, XML -> SYMPROD | client-driven (all) |  |
| dsserver | PosnRpt2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | POSN_RPT -> SYMPROD | client-driven (all) |  |
| dsserver | Rhi2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | GENERIC_POINT -> SYMPROD | client-driven (all) |  |
| dsserver | SigAirMet2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | SIGAIRMET -> SYMPROD | client-driven (all) |  |
| dsserver | SpdbQuery | R | DsSpdb / DsSpdbThreaded | any (decodes ~50 IDs) | Exact Closest Interval Valid Latest FirstBefore FirstAfter Times TimeList; unique; h/v limits; lwrite; refs_only; aux XML |  |
| dsserver | SpdbXml2Table | R | DsSpdb |  | Interval |  |
| dsserver | SunCal2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | XML -> SYMPROD | client-driven (all) |  |
| dsserver | TrecGauge2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | TREC_PT_FORECAST -> SYMPROD | client-driven (all) |  |
| dsserver | Tstorms2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | ASCII, TSTORMS, XML -> SYMPROD | client-driven (all) |  |
| dsserver | Vergrid2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | VERGRID_REGION -> SYMPROD | client-driven (all) |  |
| dsserver | WxHazards2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | WX_HAZARDS -> SYMPROD | client-driven (all) |  |
| hydro | BasinGenPt2Symprod | R (server) | DsSymprodServer (DsSpdb::doMsgGet) | GENERIC_POINT -> SYMPROD | client-driven (all) |  |
| hydro | BasinPrecip | W | DsSpdb | GENERIC_POINT |  | Add |
| hydro | BasinPrecipSpdb2Xml | R | DsSpdb |  | Closest |  |
| hydro | PrecipAccum | R | DsSpdb |  | FirstBefore |  |
| ingest | AcData2Spdb | W | DsSpdb | AC_POSN, AC_POSN_WMOD, ASCII |  | default(Over) |
| ingest | AcTrack2Polygon | R/W | DsSpdb | GENERIC_POLYLINE | Interval | AddUnique |
| ingest | AcarsNc2GenPt | W | DsSpdb | GENERIC_POINT |  | AddUnique |
| ingest | Amdar2Spdb | W | DsSpdb | AMDAR, ASCII |  | default(Over) |
| ingest | ArgentineAwsIngest | W | DsSpdb | STATION_REPORT |  | Over |
| ingest | Awos2Spdb | W | DsSpdb | STATION_REPORT |  | Add |
| ingest | Aws2Spdb | W | DsSpdb | STATION_REPORT |  | Add |
| ingest | BomAws2Spdb | W | DsSpdb | STATION_REPORT |  | default(Over) |
| ingest | BomSounding2Spdb | W | SoundingPut | SNDG |  | Over |
| ingest | CsuSounding2Spdb | W | SoundingPut | SNDG |  | Over |
| ingest | CwbAws2Spdb | W | DsSpdb | STATION_REPORT |  | default(Over) |
| ingest | CwbObs2Spdb | W | DsSpdb | STATION_REPORT |  | default(Over) |
| ingest | EolMobileKml2Spdb | W | DsSpdb | AC_POSN_WMOD |  | default(Over) |
| ingest | GoesRGLM2Spdb | W | DsSpdb | LTG |  | default(Over) |
| ingest | KSMesonet2Spdb | W | DsSpdb | STATION_REPORT |  | default(Over) |
| ingest | Ltg2Spdb | W | DsSpdb | KAV_LTG, LTG |  | Add AddUnique Once Over |
| ingest | Mesonet2Spdb | W | DsSpdb | STATION_REPORT |  | default(Over) |
| ingest | Metar2Spdb | W | DsSpdb | ASCII, STATION_REPORT |  | default(Over) |
| ingest | MetarCsv2Spdb | W | DsSpdb | STATION_REPORT |  | AddUnique |
| ingest | NWSsoundingIngest | R/W | SoundingGet, SoundingPut | SNDG | FirstBefore | Over |
| ingest | NcarAcPosn2Spdb | W | DsSpdb | AC_POSN, AC_POSN_WMOD, ASCII |  | default(Over) |
| ingest | NidsVad2Spdb | W | SoundingPut | SNDG |  | Over |
| ingest | PirepCsv2Spdb | W | DsSpdb | XML |  | AddUnique |
| ingest | SatOrbit2AcPosn | W | DsSpdb Spdb | AC_POSN |  | default(Over) |
| ingest | ShipObsIngest | W | DsSpdb Spdb | ASCII, STATION_REPORT |  | default(Over) |
| ingest | SigAirMet2Spdb | R/W | DsSpdb | ASCII, SIGAIRMET | Interval Valid | default(Over) |
| ingest | SynopObsIngest | W | DsSpdb Spdb | ASCII, STATION_REPORT |  | default(Over) |
| ingest | Taf2Spdb | R/W | DsSpdb | ASCII, SIGAIRMET, TAF | Exact Interval | Add AddUnique Over |
| ingest | UAEMesonet2Spdb | W | DsSpdb | STATION_REPORT |  | default(Over) |
| ingest | Usgs2Spdb | W | DsSpdb Spdb | USGS |  | default(Over) |
| ingest | classIngest | W | SoundingPut | SNDG |  | Over |
| ingest | madis2Spdb | W | DsSpdb | STATION_REPORT |  | default(Over) |
| ingest | noaaportLtg2Spdb | W | DsSpdb Spdb | LTG |  | default(Over) |
| ingest | sndgIngest | W | DsSpdb | SNDG_PLUS |  | AddUnique |
| interp | SurfInterp | R | DsSpdb |  | Interval |  |
| mdv_utils | Mdv2AsciiContour | W | DsSpdb | GENERIC_POLYLINE |  | default(Over) |
| mdv_utils | Mdv2SoundingSpdb | W | SoundingPut | SNDG |  | Over |
| mdv_utils | MdvContour | W | DsSpdb | GENERIC_POLYLINE |  | Add |
| mdv_utils | MdvPointExtract | W | DsSpdb, SoundingPut | STATION_REPORT, SNDG |  | default(Over) |
| physics | ShearForLeadingEdge | R/W | DsSpdb | BDRY | Closest | Add |
| radar | AcGeoref2Spdb | W | DsSpdb | AC_GEOREF |  | default(Over) |
| radar | AcGeorefCompare | R | DsSpdb | AC_GEOREF | Interval |  |
| radar | AltCpCompute | R/W | DsSpdb | XML | Closest Interval | default(Over) |
| radar | HcrTempRxGain | R/W | DsSpdb | XML | Interval | default(Over) |
| radar | HcrTs2Moments | R | DsSpdb |  | Closest |  |
| radar | HcrVelCorrect | W | DsSpdb | XML |  | default(Over) |
| radar | Hsrl2Radx | R | DsSpdb | AC_GEOREF | Closest |  |
| radar | Iq2Dsr | R | DsSpdb |  | Closest Interval |  |
| radar | Lucid | R (via symprod servers) | DsSpdb | SYMPROD (embedded STATION_REPORT[_ARRAY] chunks) | Valid FirstBefore Interval(+UniqueLatest) TimeList; h/v limits; gzip |  |
| radar | Mdv2Vad | W | SoundingPut | SNDG |  | Over |
| radar | NoiseMon | W | DsSpdb | XML |  | default(Over) |
| radar | PidZdrStats | R/W | DsSpdb | XML | Closest | default(Over) |
| radar | PowerInfo2Spdb | W | DsSpdb | DS_RADAR_POWER |  | default(Over) |
| radar | QpeVerify | R | DsSpdb |  | Interval |  |
| radar | RadarMdvCompare | W | DsSpdb | XML |  | default(Over) |
| radar | RadxDealias | R | SoundingGet | SNDG | FirstBefore |  |
| radar | SpectraPrint | W | DsSpdb | RADAR_SPECTRA |  | default(Over) |
| radar | SunCal | R/W | DsSpdb | XML | Closest | default(Over) |
| radar | SweepInfo2Spdb | W | DsSpdb | DS_RADAR_SWEEP |  | default(Over) |
| radar | Ts2Moments | R | DsSpdb |  | Closest Interval |  |
| radar | TsRefract2Dsr | R | DsSpdb |  | Interval |  |
| radar | TsStatusMonitor | W | DsSpdb | XML |  | Add AddUnique Once Over |
| radar | VertCompute | W | DsSpdb | XML |  | default(Over) |
| refractt | CalcMoisture | R | DsSpdb |  | Closest |  |
| spol | SpolDishTemp2Spdb | W | DsSpdb | STATION_REPORT |  | default(Over) |
| spol | SpolTsMonitor | W | DsSpdb | XML |  | default(Over) |
| spol | SpolWarnSms | R/W | DsSpdb | ASCII | Latest | default(Over) |
| titan | AcPosnAscii2Spdb | W | Spdb (direct) | AC_POSN |  | default(Over) |
| titan | EsdAcIngest | W | DsSpdb | AC_POSN, AC_POSN_WMOD, ASCII |  | default(Over) |
| titan | FilterStorms | R/W | TstormMgr | TSTORMS | FirstBefore | Add |
| titan | Rview | R | DsSpdb | AC_POSN_WMOD, STATION_REPORT_ARRAY, STATION_REPORT | Closest FirstAfter FirstBefore Interval Valid setUniqueLatest |  |
| titan | StormInit2Field | R | DsSpdb |  | Interval |  |
| titan | StormInitBdry | R | DsSpdb |  | Interval |  |
| titan | StormInitClimatology | R | DsSpdb |  | Interval |  |
| titan | StormInitDetect | W | DsSpdb | GENERIC_POINT |  | default(Over) |
| titan | StormInitFieldExtract | R | DsSpdb |  | Interval |  |
| titan | StormInitLocDump | R | DsSpdb |  | Interval |  |
| titan | StormInitLocation | R/W | DsSpdb | GENERIC_POINT | Exact | default(Over) |
| titan | Titan | R | TempProfile | SNDG | Closest |  |
| titan | TitanVectors2Mdv | R | TstormMgr | TSTORMS | FirstBefore |  |
| titan | TstormTemporalSmooth | R/W | TstormMgr | TSTORMS | FirstBefore | Add |
| titan | Tstorms2GenPoly | R/W | DsSpdb, TstormMgr | TSTORMS -> GENERIC_POLYLINE | FirstBefore | Add |
| titan | Tstorms2Spdb | W | DsSpdb | TSTORMS |  | default(Over) |
| titan | Tstorms2Xml | W | DsSpdb | TSTORMS, XML |  | default(Over) |
| titan | UpdateStormFields | R/W | DsSpdb | TSTORMS | Closest | Over |
| titan | UpdateStormSpeeds | R/W | TstormMgr | TSTORMS | FirstBefore | Add |
| titan | tstorm_refl_fcst | R | DsSpdb |  | Exact FirstAfter |  |
| trec | TrecGauge2Spdb | R/W | DsSpdb | TREC_GAUGE | compileTimeList Interval TimeList | default(Over) |

Notes on the table:
- Radar monitoring and calibration apps (RadxSunMon, SunCal, NoiseMon, TsStatusMonitor, SpolTsMonitor, HcrTempRxGain, AltCpCompute,
  PidZdrStats, VertCompute, RadxClutMon, RadxDiffFields, RadarMdvCompare, FixFieldVals, RadxCov2Mom, RadxPartRain) all write
  `SPDB_XML_ID` chunks with Over. Several read them back with **getClosest** (calibration and ZDR-bias lookup). This is the
  largest modern SPDB use case and is pure XML, so it is a natural first target for NetCDF.
- Sounding readers go through `TempProfile::getTempProfile` (libs/radar/src/pid/TempProfile.cc:336, **getClosest**; the
  location name is hashed with hash4/hash5) or through `SoundingGet` (**getFirstBefore**, libs/Spdb/src/Sounding/SoundingGet.cc:154).
  Sounding writers go through `SoundingPut` (SNDG_ID, default Over; SoundingPut.hh:120).
- TITAN storms: TstormMgr readers and writers use **getFirstBefore** and **putModeAdd** (libs/dsdata/src/Tstorm/TstormMgr.cc:75, 143).
  Tstorms2Spdb writes TSTORMS with default Over. UpdateStormFields reads with Closest and rewrites with Over.

## 2. apps/spdb_utils in detail

Built per apps/spdb_utils/src/CMakeLists.txt: 19 apps. **SpdbMultSim is present but not in CMakeLists** (not built).

| App | Purpose | R/W | Status / issues |
|---|---|---|---|
| ASCII2Sounding | One-off converter for "Rong's temperature profiles" (`.prof` files, see `runConversion` csh) to SNDG via SoundingPut. | W | Project-specific; obsolete candidate. CMake has `REQUIRES X11` and links X11 with no need. It reads the input before loading params. |
| AcPolygonStats | ASCII stats for time series of related GenPoly objects (Nov 2006). | R (Interval) | Niche, GenPoly-specific. |
| AdvectPolygon | Advects GenPolys by the mean wind around the centroid and writes GenPoly (AddUnique). DsTrigger (can be an SPDB time-list trigger). | R/W | Niche. |
| Airep2Spdb | ASCII AIREP to PIREP/ASCII chunks, Over. | W | Legacy ingest. It is an ingest app and belongs in apps/ingest. |
| FixStationAltitudes | Rewrites lat/lon/alt of METAR STATION_REPORTs from a station file (Interval read, then put to a multi-URL list via `addUrl`). | R/W | One-off repair tool. |
| GenPoly2Mdv | Grids GenPoly into MDV. Triggers on LdataInfo of `trigger_dir`. | R | OK. |
| GenPolyStats2Ascii | Prints GenPoly statistics DB to stdout. | R | Generic-ish printer for GenPoly. |
| NetCDF2Spdb | Reads met data (aircraft posn, lightning) in netCDF, writes AC_POSN / AC_POSN_WMOD / LTG (default Over). | W | Name collides conceptually with the planned NetCDF backend; consider renaming. |
| PrintGenPt1D | CLI: prints one GenPt field over an Interval. | R | Arg parsing reads `argv[i]` after `i++` without a bounds check, so it crashes if `-url` etc. is the last arg (PrintGenPt1D/Main.cc:40-90). |
| PrintHydroStation | CLI printer for HydroStation chunks (Interval). | R | Same ad-hoc arg parsing. |
| PrintSigAirMet | Prints SIGMET/AIRMET chunks, with an option to follow a CIDD shared-memory click point. Uses `setCheckWriteTimeOnGet(_coordShmem->latestValidWriteTime)` (PrintSigAirMet.cc:355). | R | The CIDD coord-shmem coupling is obsolete. Depends on aux `write_time`. |
| PrintSpdbMetar | METAR printer. Supports every get mode (Exact/Closest/Interval/Valid/Latest/FirstBefore/FirstAfter). | R | Useful generic station printer. |
| Rhi2Spdb | Writes a GenPt describing each RHI (from Radx/MDV). | W | Feeds Rhi2Symprod. |
| SpdbMultSim | Legacy multi-DB realtime simulator. | R/W (FirstAfter, Add) | **Not built**; superseded by SpdbSim. Delete. |
| SpdbSim | New (header dated "Nov 2026") realtime simulator. Reads an Interval, retimes chunks and payloads (`PayloadRetimer` knows about 12 product IDs), writes Add and preserves `data_type2`, tag, compression and lead-time storage (SpdbSim.cc:360-420). | R/W | Modern. It is the only app that passes **tags** through. It depends on product payload formats for retiming. |
| SpdbXmlPut | Writes XML chunks from the CLI or from delimited files (Over). Used by scripts, e.g. lrose-projects-eolbase `cal/scripts/SpolAmbientTemp2Spdb.py:191`, which writes XML under `-spdb_id 101` (STATION_REPORT), i.e. a mislabeled ID. | W | Possible out-of-range index: if a `yyyymmddhhmmss` or unix-time column exists but fails to parse on a line, the code falls through to `cols[yearCol]` etc. with index -1 (SpdbXmlPut.cc:393-415). |
| WxStn2Table | STATION_REPORT to text table (Apr 2017). | R | Generic, modern; keep. |
| extractStationLocationList | Extracts a station list from METAR SPDB. | R | The file header comment is copy-pasted from FixStationAltitudes (wrong description). |
| simStations | Generates fake STATION_REPORTs for simulation (2006). | W | Test tool. |
| spdb_merge | Merges two DBs into a third over a time range in 1-hour spans, Over. | R/W | **Bugs** (see below). |

Bugs in **spdb_merge** (apps/spdb_utils/src/spdb_merge/spdb_merge.cc):
- It writes with `putModeOver`. Chunks that share (valid_time, data_type, data_type2) collapse to the last one. That includes
  duplicates *within* one input, e.g. lightning or other add-mode DBs where data_type is 0, so the merge is lossy.
- `pr_id` and `pr_label` are taken from input2 even when input2 returned no data (id 0, empty label).
- Aux info (tag, write_time, chunk compression) and lead-time storage are dropped.
- `addUrl(output)` followed by `put(output_url, ...)` is redundant.

### Generic SPDB tools, wherever they live

| Tool | Location | Notes |
|---|---|---|
| **SpdbQuery** | apps/dsserver/src/SpdbQuery | The main generic reader. Modes: exact, closest, interval, valid, latest, first_before, first_after, times, timelist. Options: `-unique`, `-hlimits`/`-vlimits`, `-refs_only`, `-respect_zero`, `-last_n`, `-reverse`, `-lwrite` (write-time filter), `-threaded` (DsSpdbThreaded), `-compress`, `-as_xml`, `-xml` (aux XML). `-data_type` accepts int or 4/5-char strings (hash4/hash5, Args.cc). Decodes about 50 product IDs (Print.cc, XmlPrint.cc); prints `write_time` and `tag`. |
| SpdbXml2Table | apps/dsserver/src/SpdbXml2Table | XML chunks to text table (Interval). Generic. |
| WxStn2Table, PrintSpdbMetar, PrintSigAirMet, PrintGenPt1D, PrintHydroStation, GenPolyStats2Ascii | spdb_utils | Product-specific printers. |
| BasinPrecipSpdb2Xml, StormInitLocDump, ltgSpdb2GenPt | hydro, titan, didss | Product-specific dumps and converters. |
| SpdbXmlPut | spdb_utils | Generic XML writer for scripts. |
| SpdbSim | spdb_utils | Generic realtime replay. |
| spdb_merge | spdb_utils | Generic merge (buggy). |

- Not present in codebase: no Spdb2Ascii, SpdbDelete, SpdbRepair, print_spdb_index or SpdbQueryTimes. `SpdbQuery -mode times|timelist`
  covers the last.
- Deprecated copies exist in `deprecated/apps`: `symprod/src/{print_spdb,print_spdb_index,spdb_repair,load_spdb,spdb_repeat_day}`,
  `spdb_utils/src/{spdb_repair,spdbIntervalCount,spdbLatencies,Spdb2netCDF,SpdbCollate,SpdbCollector}`, and
  `dsserver/src/{XSpdbQuery,File2Spdb,TestSpdb}`.
- **There is no tool to delete or erase.** `DsSpdb::erase()` is called only by libs/FiltAlg/src/FiltAlg/Boundaries.cc:564.
  `PUT_MODE_ERASE` is handled by DsSpdbServer.
- **There is no defrag/repair tool** for the `nbytes_frag` that Over leaves behind. Defrag is internal to Spdb.cc (~4160).

## 3. Direct file access versus server access

- **Direct reads of `.indx`/`.data` outside libs/Spdb:** none in C++. grep for `.indx`, `"indx"` and `"data"` in apps and libs finds only
  Spdb.cc. The only other consumer is the Python script `apps/scripts/src/push_spdb_files_ftp.py:87-119`. It reads `_latest_data_info`
  (ldata.py), builds `<day>.data` and `<day>.indx` from `data_subdir()`, and FTPs both files (`.data` first, then `.indx`, with a
  temp-name-then-rename pattern). A deprecated copy is `push_spdb_files_rcp.py`.
- **Apps that use the `Spdb` class directly, bypassing DsSpdb** (local only, cannot use a remote URL):
  - didss/VerifyGrid (RegionCont.cc:178, MapCont.cc:177)
  - titan/AcPosnAscii2Spdb (Filter.cc:118)
  - dsserver/AcTrack2Symprod (Server.cc:294: an extra local read for track history, then `transformData` on refs and buffer)
  - ingest/AcarsNc2GenPt (takes `Spdb&`, passed a DsSpdb)
- **Server side:** DsSpdbServer and all `*2Symprod` servers go through DsSpdb::doMsgGet/doMsgPut, then Spdb.
  The `transformData()` virtual receives `chunk_refs_in[i].offset` into `chunk_data_in`. That pattern is used in Metar2Symprod
  Server.cc:238/304, Tstorms2Symprod:144, IcingAirmet2Symprod:146 and AcTrack2Symprod:496-542, plus the base
  DsSpdbServer.cc:304-315. This is an in-memory contract, so a NetCDF backend must still produce refs and a contiguous buffer.
- **Directory scans:** only inside Spdb: `_getFirstAndLastTimes()` (Spdb.cc:1083-1163), called by getTimes, the getLatest
  fallback, and compileTimeList. It opendirs and matches the `YYYYMMDD.indx` name pattern. Janitor (apps/didss/src/Janitor/Directory.cc:815)
  treats `YYYYMMDD.*` as date-only filenames for deletion and compression.
- **`_latest_data_info`:**
  - Written by every Spdb put through `DsLdataInfo` (Spdb.cc:1008-1030). It sets `dataFileExt="indx"`,
    `relDataPath=YYYYMMDD.indx` and `dataType="spdb"`, sets `isFcast`/lead time when lead-time storage is used, and notifies DataMapper.
  - Read by `Spdb::_getLastValid` (Spdb.cc:1237) for **getLatest** and last-valid, with a dir scan if ldata is missing.
  - Realtime triggers on SPDB dirs use it: DsLdataTrigger-based triggers in AcTrack2Polygon and AdvectPolygon, GenPoly2Mdv `trigger_dir`, and
    StormInit2Field/StormInitLocation `triggerDir`.
  - `DsSpdbServer::_writeMsgBufToFile` writes `ds_spdbp_*.msg` files plus LdataInfo for "localfile" forwarding
    (DsSpdbServer.cc:923-1020). **Nothing in codebase consumes `ds_spdbp_*.msg` any more** (File2Spdb is deprecated; DsFileDist only
    handles `ds_fcopyp`). This is dead functionality.
- **DataMapper:** gets `"spdb"` as the data type through DsLdataInfo. Its default list includes `spdb` (apps/dsserver/src/DataMapper/Args.cc:229).
- **Inferring SPDB from the path:** `DsTimeListTrigger` decides the URL is SPDB when it contains `"/spdb/"`
  (libs/dsdata/src/DsTrigger/DsTimeListTrigger.cc:110), then uses SpdbTimeListHandler (compileTimeList).
- **Callers of `Spdb::hash4CharsToInt32` / `hash5CharsToInt32`** (station and callsign IDs as data_type):
  - Radx: FixFieldVals, RadxCov2Mom, RadxEvad, RadxHca, RadxPartRain, RadxQc, RadxSunMon
  - dsserver: Metar2Symprod, SpdbQuery (plus dehash in Print/XmlPrint)
  - ingest: AcData2Spdb, AcTrack2Polygon, Amdar2Spdb, ArgentineAwsIngest, Awos2Spdb, BomAws2Spdb, CsuSounding2Spdb, CwbAws2Spdb,
    CwbObs2Spdb, EolMobileKml2Spdb, KSMesonet2Spdb, Mesonet2Spdb, Metar2Spdb, MetarCsv2Spdb, NWSsoundingIngest, NcarAcPosn2Spdb,
    SatOrbit2AcPosn, ShipObsIngest, SigAirMet2Spdb, Taf2Spdb, UAEMesonet2Spdb, Usgs2Spdb, classIngest, sndgIngest
  - mdv_utils: Mdv2SoundingSpdb, MdvPointExtract
  - radar: AcGeoref2Spdb, AltCpCompute, Mdv2Vad, NoiseMon, PidZdrStats, RadxDealias, SunCal, VertCompute
  - others: refractt/CalcMoisture; spdb_utils AdvectPolygon, FixStationAltitudes, NetCDF2Spdb, PrintSigAirMet, PrintSpdbMetar, Rhi2Spdb,
    SpdbXmlPut, extractStationLocationList, simStations; spol/SpolDishTemp2Spdb; titan AcPosnAscii2Spdb, EsdAcIngest, Rview;
    trec/TrecGauge2Spdb
  - libs: libs/radar TempProfile; CIDD fields_pu_proc.cc:355

  The hash is a stable integer and must be kept bit-exact as the NetCDF `data_type` (it can also be stored as a decoded string).

## 4. Display clients

| Client | How | Products | Get modes |
|---|---|---|---|
| **Lucid** (apps/displays/src/Lucid) | `ProductMgr.cc:87-171` runs a worker-thread `DsSpdb` per product. URLs are `spdbp:<Translator>:<param>//host:port:dir` (Csyprod/Params help), so requests normally go to **symprod servers** and return `SYMPROD_ID` chunks. Those are rendered by SymprodRender*.cc. `OBJ_CHUNK` objects embed raw `STATION_REPORT`/`STATION_REPORT_ARRAY` chunks, which are decoded in SymprodRenderObj.cc:858-871. Translator and param are stripped for the time-list request (ProductMgr.cc:84-86), so the time list goes to plain DsSpdbServer or local files. | Products seen in lrose-titan params: Metar2Symprod (most common), AcTrack2Symprod, Ltg2Symprod, Tstorms2Symprod, Rhi2Symprod. | `getValid` (GET_VALID, GET_VALID_AT_FRAME_TIME), `getFirstBefore` (FIRST_BEFORE_FRAME_TIME), `getInterval` with `setUniqueLatest` (LATEST_IN_FRAME) or without unique, `compileTimeList`. Also `setHorizLimits`/`setVertLimits`, `setUniqueOff`, gzip transfer. The TITAN panels do not use SPDB (TITAN server); the freezing-level trace comes from TITAN data. |
| **HawkEye** | No SPDB use. It only links libSpdb (CMakeLists/qmake.pro). Its "Boundaries" are its own files. | none | none |
| **CIDD** (deprecated/apps/cidd/src/CIDD) | `Product.cc:351-425` uses `DsSpdbThreaded` (data_io.cc:642-653, data_gather.cc:396) against spdbp symprod URLs, with the same render-type mapping as Lucid (Lucid's Product code was ported from it). `fields_pu_proc.cc:355` hashes data_type strings. Satellite tools (SoundingChart, StationStripChart, MetarSelect, EdrSelect, GenPolyInput, etc.) read native SPDB directly with DsSpdb. | Symprod products; soundings; METARs | Valid, FirstBefore, Interval, compileTimeList |
| **Rview** (apps/displays/src/Rview, legacy X TITAN display) | Native DsSpdb, not symprod. | AC_POSN_WMOD, STATION_REPORT[_ARRAY] | Closest, FirstBefore, FirstAfter, Interval, Valid, UniqueLatest |
| **Jazz** (lrose-jazz) | Its own Java implementation of the DsSpdbMsg wire protocol, always talking to a server (spdbp URLs through DsServerMgr/DsLocator). Symprod layers use `spdbp:<Translator>:` URLs. Some layers fetch **native** chunks and decode them in Java: METAR/station report, TAF, PIREP, GenPt (meteorogram), soundings, SIGAIRMET, etc. (`edu/ucar/rap/spdbFormats/*.java`). | Symprod; STATION_REPORT (SpdbMetarRetriever, SpdbUtils); TAF (SpdbTafRetriever); PIREP; GenPt (MeteorogramRetriever, spdbFormats/GenPt.java:446); soundings (SoundingTextTableTool) | SpdbRetrieverImpl.java:186-236: Closest, FirstBefore, Interval, Valid (uses the end time), and **Latest as the default** (line 231). SpdbTemporalFinderServerHelper.java:161-177 uses Interval for available times. GenPt uses FirstBefore(300s). GetTimeListMsg exists. |

### Jazz DsSpdbMsg implementation (files under `lrose-jazz/codebase/java/src/edu/ucar/rap/`)

- `spdb/msg/SpdbMsg.java`: constants (MESSAGE_TYPE 77000; PUT/GET 77200-77203; modes 77300-77311; parts 77500-77511). It does
  not define PUT_MODE_ADD_UNIQUE (77298) or PUT_MODE_ERASE (77299), which are defined in DsSpdbMsg.hh:215-216. Parsing methods:
  `getInfo` :383, `getInfo2` :413, chunk refs and data :447-525 (decompresses **GZIP only**), errors :593.
- `spdb/msg/SpdbCommunicator.java` (socket send/receive, DsServerMgr port lookup, `getData` :302). `OldSpdbCommunicator.java` is unused.
- `spdb/msg/{GetMsg, GetExactMsg, GetClosestMsg, GetIntervalMsg, GetValidMsg, GetLatestMsg, GetFirstBeforeMsg, GetFirstAfterMsg, GetTimesMsg, GetTimeListMsg, GetReturnMsg, PutMsg, PutReturnMsg}.java`
  - GetTimesMsg uses mode GET_MODE_EXACT (GetTimesMsg.java:45), which looks like a bug.
- Parts: `spdb/msg/{SpdbInfo.java (info_t: readUnixDate32 for times :359-362, refsOnly, respectZeroTypes), SpdbInfo2Part.java, SpdbUrlPart.java, SpdbHorizLimitsPart.java, SpdbXMLPart.java, ChunkReferencePart.java, ChunkDataPart.java (getData(offset,len) :157), ErrorStringPart.java}`
- `spdb/ChunkReference.java:143-176`: `readUnixDate32` valid/expire, then int dataType, prodId(!), offset, length. This is the wire layout of chunk_ref_t, with data_type2 sitting in the prodId slot. **There is no aux_ref or aux XML parsing.**
- `spdb/Chunk.java`, `spdb/SpdbDataProvider.java`; `dsserver/{DsLocator, DsServerMsg, Communicator}.java`; `didss/DsUrl.java`.
- Consumers: `jade/extensions/spdb/model/*Retriever*.java`, `jade/extensions/spdb/model/symprod/SpdbSymprodRetriever.java`, `jadeite/extensions/handlers/{SymprodLayerHandler, MeteorogramHandler}.java`, `jade/view/tool/availableTimes/AvailableTimesGUI.java`.
- **Implication:** Jazz is insulated from the file format as long as the server keeps emitting the same DsSpdbMsg: 32-bit times, refs with
  offset/len into one data part, GZIP or none. Changing the wire protocol (64-bit times, no offsets, BZIP2 transfer) would break Jazz.

## 5. Scripts and other languages

- `apps/scripts/src/push_spdb_files_ftp.py`: the **only** non-C++ code in lrose-core that knows the `.indx`/`.data` naming (see section 3).
  Deprecated siblings: `deprecated/apps/scripts/src/push_spdb_files_rcp.py`, `setupRapDataDirs.py`, `daily_backup.pl`, `tarDataSets.pl`.
- `apps/ingest/src/Usgs2Spdb/theyokeVA.pm`, `apps/ingest/src/UAEMesonet2Spdb/UAERainCsv2SfcCsv.py`: produce *input* for ingesters. They only
  reference `$RAP_DATA_DIR/spdb/...` paths.
- `libs/python/src` and `libs/perl5`: no SPDB readers. (`ldata.py` reads `_latest_data_info`, which push_spdb_files_ftp.py uses.)
- lrose-projects-eolbase: `cal/scripts/SpolAmbientTemp2Spdb.py` and `qc/scripts/SpolAmbientTemp2Spdb.pecan.py` shell out to `SpdbXmlPut`.
  `PlotSunScans.py` reads a text dump that was produced from SPDB.
- lrose-titan, lrose-displays: no `.indx` readers. They only hold param files with spdbp URLs.
- Jazz (Java): protocol only (section 4). It never reads files.

## 6. Patterns relevant to a backend change

| Dependency | Where | Impact for NetCDF |
|---|---|---|
| **Daily `YYYYMMDD.indx`/`.data` naming** | Spdb.cc:1134, 2093 (path build); `_getFirstAndLastTimes` dir scan; ldata `relDataPath`; push_spdb_files_ftp.py; Janitor date-only parsing | Daily `YYYYMMDD.spdb.nc` fits the Janitor and day logic. Update the dir scan, the ldata ext/relpath and the FTP script. Janitor **compression** of old files: Spdb transparently reads `.gz`/`.bz2` (ta_stat_uncompress, Spdb.cc:1140, 2109). A NetCDF backend must either handle compressed files or the Janitor must not compress them. Mixed directories (old indx plus new nc) need a reader that handles both during the transition. |
| **`_latest_data_info` / DataMapper** | Spdb.cc:1008-1030 (write), 1237 (read for getLatest); realtime DsLdataTrigger users; DataMapper type "spdb"; lead-time `isFcast` | Keep writing it with the same semantics (valid time, or gen time when lead-time storage is used). Only the ext and relpath change. |
| **32-bit times** | `ti32` in header_t, chunk_ref_t, aux_ref_t (Spdb_typedefs.hh; port_types.h:58 `int32_t`); DsSpdbMsg info_t; Jazz `readUnixDate32` | The NetCDF backend can use int64 on disk, but the wire and in-memory refs stay 32-bit unless the protocol is versioned. 2038 applies to the protocol, not the files. |
| **Refs (offset/len)** | In-memory refs returned by `getChunkRefs()`, `getChunkData()`; symprod `transformData`; DsSpdbServer reply assembly; Jazz ChunkDataPart offsets; `Spdb::chunk_t.data` pointers | The NetCDF backend must synthesize refs with offsets into a contiguous MemBuf. On-disk offsets are never exposed to apps (no app seeks in `.data`). |
| **Chunk order** | Spdb returns chunks sorted by valid_time, and in insertion order for equal times. SpdbQuery `-reverse`/`-last_n`; `UniqueLatest`/`UniqueEarliest` (Spdb.cc ~2979) keep the last/first per data_type; Lucid/CIDD draw order; Over replaces the *first* match | Preserve a stable sort by valid_time with insertion order as the tiebreak. |
| **Put modes** | Default Over (about 60 writers rely on it). Add: MdvContour, TstormMgr, Tstorms2GenPoly, BasinPrecip, Awos2Spdb, Aws2Spdb, ShapePolygons, SpdbSim, ShearForLeadingEdge, FiltAlg. AddUnique (memcmp against stored data, Spdb.cc:4018-4050): MetarCsv2Spdb, PirepCsv2Spdb, AcarsNc2GenPt, AcTrack2Polygon, AdvectPolygon, sndgIngest, Ltg2Spdb (param). Once: Ltg2Spdb, TsStatusMonitor (params). Erase: DsSpdbServer via message | A NetCDF daily file needs in-place replace, or a rewrite of the day file, for Over; dedup by (valid, dt, dt2, expire, len, bytes) for AddUnique; reject for Once. Over of a shorter chunk leaves `nbytes_frag`, which is irrelevant to NetCDF. |
| **Erase** | `DsSpdb::erase(url,time)` used only by libs/FiltAlg Boundaries.cc:564; PUT_MODE_ERASE in DsSpdbServer | Small surface; implement as a delete-by-valid-time rewrite. |
| **getValid / multi-day lookback** | `earliest_valid`, `latest_expire`, `max_duration` header fields. Used by Lucid/CIDD GET_VALID*, Jazz VALID, PrintSigAirMet, SigAirMet2Spdb, Rview, PrintSpdbMetar | The NetCDF day file needs equivalent global attributes so getValid can find products from previous days that are still valid. |
| **Fast time lookup** | `minute_posn[1440]` index | Replace with a binary search on a sorted valid_time variable. |
| **Aux info** | `write_time` (the `setCheckWriteTimeOnGet` users are SpdbQuery `-lwrite` and PrintSigAirMet), `compression` (chunk compress on put: Metar2Spdb, MetarCsv2Spdb, PirepCsv2Spdb, ShipObsIngest, SynopObsIngest, TsStatusMonitor, SpolTsMonitor, SpdbSim), `tag[24]` (set only by SpdbSim; printed by SpdbQuery) | Store as per-chunk variables. Compressed chunks must round-trip (stored_compression versus current_compression). |
| **Aux XML (request-side)** | DsSpdbMsg AUX_XML_PART: sent only by SpdbQuery `-xml`, consumed by AcTrack2Symprod (Server.cc:102) and Metar2Symprod | Protocol only, independent of the backend. |
| **Lead-time storage** | LEAD_TIME_IN_DATA_TYPE/2 in header and ldata. Only SpdbSim sets it explicitly (and it is honored through the server) | Store as a global attribute. |
| **data_type hashing** | About 60 apps (section 3) | Keep the int32 values exactly. |
| **respect_zero_types** | SpdbQuery `-respect_zero`; DsSpdbMsg info field | Matching semantic in the backend's match function. |
| **Horiz/vert limits** | Sent by Lucid/CIDD/SpdbQuery; applied only in symprod server transforms (DsSymprodServer, Acars2Symprod, AcTrack2Symprod) | Backend-independent. |
| **"/spdb/" path inference** | DsTimeListTrigger.cc:110 | Keep the directory naming convention, or fix the heuristic. |
| **Multi-URL put / forwarding** | `addUrl` in nprtLtg2Spdb, noaaportLtg2Spdb, FixStationAltitudes, FiltAlg, ShapePolygons, spdb_merge; DsSpdbServer `forward` and `localfile` message files | Backend-independent. The ds_spdbp msg-file path is dead. |
| **Product-payload format (not file format)** | Big-endian structs and XML in chunks (rapformats, Symprod); SpdbSim PayloadRetimer; Jazz Java decoders | Unchanged by the NetCDF move if chunks stay opaque blobs. A later "native NetCDF variables per product" step would touch every decoder, including Jazz. |

### Suggested staging (from the above)

1. Implement the backend behind the `Spdb` private file layer only (`_openFiles`, `_readChunk`, `_storeChunk`, `_getFirstAndLastTimes`,
   `_getLastValid`, header handling). This covers about 150 apps, both servers, Lucid, CIDD and Jazz with no code change.
2. Support read-both during the transition: day by day, prefer `.nc` and fall back to `.indx`.
3. Update push_spdb_files_ftp.py, the Janitor compression guidance, and the LdataInfo ext and relpath.
4. Clean up: delete SpdbMultSim and the orphan DsSpdbServer.hh; drop DsSpdbInput, LtgSpdbBuffer and the ds_spdbp localfile path;
   fix spdb_merge. Add tools for the gaps: an `SpdbConvert` (indx to nc), plus an erase/dump CLI, which could be SpdbQuery options.
5. Leave the DsSpdbMsg protocol unchanged until Jazz can be updated (32-bit times, refs, GZIP only).
