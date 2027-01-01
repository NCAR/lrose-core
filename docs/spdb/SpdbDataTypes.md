# SPDB data-type catalogue

Companion to [SpdbReview.md](SpdbReview.md) and [SpdbUpgradePlan.md](SpdbUpgradePlan.md). Branch `spdb-devel`, 2027-01-01.

**Policy (decided 2027-01-01): no product ID is retired.** "Obsolete" below
means only that lrose-core has no current writer. Such IDs stay in
`Product_defines.hh` as a record of past products, and are stored in the
NetCDF backend through the raw-bytes tier (tier 4) unless a codec is written.

Purpose: inventory every SPDB product type and propose a NetCDF storage
mapping (CF 1.14 DSG ch.9, CF geometries 7.6, plain table-like variables, or
opaque/structured blob).

Paths below are relative to `codebase/`. `PD` = `libs/Spdb/src/include/Spdb/Product_defines.hh`,
`RF` = `libs/rapformats/src/include/rapformats`, `SP` = `libs/Spdb/src/include/Spdb`.

"Users" = number of distinct app dirs (plus lib dirs) whose sources reference
the product-ID constant (grep -w over *.cc/*.c/*.hh/*.h, excluding PD itself).
Almost every ID is referenced by `dsserver/SpdbQuery` (a printer), so a count of
1 usually means "SpdbQuery only, no writer in lrose-core".

Mapping codes: **DSG** = CF DSG featureType; **GEOM** = CF 7.6 geometry;
**TAB** = table-like non-CF NetCDF variables (record dimension, one variable per
field); **BLOB** = opaque / structured blob (string or vlen ubyte variable,
one row per chunk, alongside the chunk header columns).

---

## 1. Summary table

| ID | Constant / label | Class / struct | Fixed/var | Users | Proposed mapping |
|---:|---|---|---|---:|---|
| 50 | SPDB_ASCII_ID "ASCII generic data" | raw text (METAR/TAF/SIGMET/AIREP text) | var (NUL-term string) | 14 | BLOB (string var) |
| 51 | SPDB_AUDIO_ID "Audio data" | none | var | 0 | BLOB (obsolete, no users) |
| 55 | SPDB_XML_ID "XML data" | free XML (radar monitoring stats, thresholds, pirepXml, Tstorms XML) | var (XML text) | 26 | BLOB (string var); optional per-app TAB |
| 60 | SPDB_GENERIC_POINT_ID "Generic point data" | GenPt | var (hdr + n_fields*n_levels fl32 + name + field-info + text) | 14 | DSG point (n_levels=1) / profile (n_levels>1) |
| 61 | SPDB_COMBO_POINT_ID "Combination generic point data" | ComboPt (MultBuf of 1D+2D GenPt) | var, nested | 2 | DSG point + profile pair; or BLOB |
| 69 | SPDB_FLT_PATH_ID "Flight Path Data" | FLTPATH_path_t | var | 2 | GEOM line (obsolete) |
| 80 | SPDB_GENERIC_POLYLINE_ID "Generic polyline data" | GenPoly / GenPolyStats | var | 10 | GEOM line/polygon + per-geometry data vars |
| 100 | SPDB_TREC_PT_FORECAST_ID "CTREC Reflectivity Forecast" | trec_gauge_hdr_t + dbz[] (same as 20200) | var | 2 | TAB (obsolete, WSDDM) |
| 101 | SPDB_STATION_REPORT_ID "Mesonet Station Report Data" | station_report_t / WxObs (XML or struct+XML) | fixed 88B, or struct+XML, or XML only | 24 | DSG timeSeries, indexed ragged |
| 102 | SPDB_IRSA_FORECAST_ID "Snow Rate Forecast Data" | none | ? | 0 | BLOB (obsolete, no users) |
| 103 | SPDB_STATION_REPORT_ARRAY_ID | station_report_array_header_t + N reports | var | 2 | used only as Symprod chunk type; not stored |
| 110 | SPDB_RAW_METAR_ID "Raw METAR Text" | text | var | 2 | BLOB (string) |
| 118-128 | SPDB_WAFS_SIGWX_*_ID (6 ids) | decoded BUFR as XML | var XML | 1 each | BLOB (no writer in repo) |
| 130 | SPDB_TAIWAN_AWOS_REPORT_ID | TaiwanAwos | var (hdr + strings + history) | 1 | DSG timeSeries or BLOB (obsolete) |
| 200 | SPDB_LTG_ID / SPDB_KAV_LTG_ID / SPDB_TWN_LTG_ID | LTG_strike_t[] or LTG_extended_t[] (cookie) ; old KAVLTG_strike_t | array of fixed records | 9 (+2 KAV, 0 TWN) | DSG point |
| 201 | SPDB_SIGMET_ID "NWS SIGMET Data" | SIGMET_spdb_t (fos.h) | var (vertices + text) | 2 | GEOM polygon (obsolete, superseded by 203) |
| 202 | SPDB_CONTOUR_ID "Contours" | contour lib | ? | 0 | BLOB (obsolete, no users) |
| 203 | SPDB_SIGAIRMET_ID "SIGMET and AIRMET Data" | SigAirMet (hdr + vertices + forecasts + outlooks + text) | var | 5 | GEOM polygon + TAB forecasts/text |
| 204 | SPDB_LTG_GROUP_ID "Lightning Group Data" | LtgGroup spdb_group_t[] (GLM) | array of fixed | 1 | DSG point |
| 205 | SPDB_TAF_ID "TAF Data" | Taf (XML) | var XML | 2 | BLOB (XML string), keyed by station |
| 300 | SPDB_BDRY_ID "Boundary Data" | BDRY_spdb_product_t / Bdry | var, nested (polylines -> points) | 4 | GEOM line (multipart) + node vars |
| 301 | SPDB_SNDG_ID "Sounding Data" (DEPRECATED) | SNDG_spdb_product_t + SNDG_spdb_point_t[] | var | 4 (SoundingPut used by 11 apps) | DSG profile (contiguous ragged) |
| 302 | SPDB_SNDG_PLUS_ID "Sndg Plus Data" | Sndg header_t + point_t[] | var | 4 | DSG profile (contiguous ragged) |
| 400 | SPDB_ALERT_META_ID | hydro AlertMeta (lib gone) | ? | 0 | BLOB (obsolete, no users) |
| 500 | SPDB_HYDRO_STATION_ID | HydroStation hydro_station_spdb_t | fixed | 1 | DSG timeSeries (obsolete) |
| 600 | SPDB_EDR_POINT_ID | Edr edr_t | fixed | 1 | DSG trajectory/point (no writer) |
| 650 | SPDB_EDR_VER2_POINT_ID | Edr_expanded Edr_t | fixed | 1 | DSG trajectory/point (no writer) |
| 900 | SPDB_SYMPROD_ID "Symbolic Product Data" | Symprod (prod hdr + objects) | var, nested | 5 | do not store (render wire format); BLOB if needed |
| 10000 | SPDB_WX_HAZARDS_ID "Weather Hazards" | WxHazardBuffer + ConvRegionHazard(Ext) | var, nested polymorphic | 2 | GEOM polygon (obsolete) |
| 10001 | SPDB_FLT_ROUTE_ID "Flight Route" | FltRoute + WayPoint[] | var | 1 | GEOM line (no writer app) |
| 10002 | SPDB_POSN_RPT_ID "Aircraft Position Report" | PosnRpt spdb_posn_rpt_t | fixed | 3 | DSG trajectory (obsolete) |
| 20001 | SPDB_AC_POSN_ID "AC_POSN" | ac_posn_t | fixed 24B | 8 | DSG trajectory, indexed ragged |
| 20002 | SPDB_AC_DATA_ID | ac_data_t (+client_data) | var tail | 4 | DSG trajectory + vlen client data |
| 20003 | SPDB_AC_POSN_WMOD_ID "AC_POSN_WMOD" | ac_posn_wmod_t | fixed | 9 | DSG trajectory, indexed ragged |
| 20004 | SPDB_AC_GEOREF_ID "AC_GEOREF" | ac_georef_t | fixed (si64 time) | 5 | DSG trajectory |
| 20005 | SPDB_AC_ROUTE_ID "AC_ROUTE" | ac_route_header_t + ac_route_posn_t[] | var | 1 | GEOM line (no writer) |
| 20010 | SPDB_PIREP_ID "PIREP" | pirep_t (+opt raw text) / Pirep | fixed + opt text | 3 | DSG point |
| 20011 | SPDB_ACARS_ID "ACARS" | acars_t / acarsXml | fixed (+text/XML) | 2 | DSG trajectory/point (no writer) |
| 20012 | SPDB_AMDAR_ID "AMDAR" | Amdar (XML) | var XML | 2 | DSG point/trajectory from XML fields; else BLOB |
| 20020 | SPDB_TSTORMS_ID "TITAN_STORMS" | tstorm_spdb_header_t + entry_t[] (or XML for 102/103) | var | 6 | DSG point (storms) + GEOM polygon |
| 20030 | SPDB_USGS_ID "USGS DATA" | UsgsData usgsData_t | fixed | 2 | DSG point |
| 20100 | SPDB_MAD_ID "MAD Family" | rshape_polygon_t (rsbutil, not in repo) | var | 1 | GEOM polygon (obsolete) |
| 20200 | SPDB_TREC_GAUGE_ID | trec_gauge_hdr_t + dbz[n_forecasts] | var | 2 | TAB / DSG timeSeries w/ forecast dim (obsolete-ish) |
| 20300 | SPDB_ZR_PARAMS_ID | zr_params_t | fixed | 1 | TAB |
| 20400 | SPDB_ZRPF_ID | zrpf_hdr_t + zr_params_t + zrpf_precip_t[] | var | 1 | TAB (ragged forecast dim) |
| 20410 | SPDB_ZVPF_ID | zv_calib_hdr_t + ... (ZVis) | var | 1 | TAB (obsolete) |
| 20420 | SPDB_ZVIS_CAL_ID | ZvisCal (XML) | var XML | 1 | BLOB |
| 20430 | SPDB_ZVIS_FCAST_ID | ZvisFcast (XML) | var XML | 1 | BLOB |
| 20500 | SPDB_VERGRID_REGION_ID | VerGridRegionHdr_t + VerGridRegionData_t[] | var | 3 | TAB (or DSG point w/ radius) |
| 20510 | SPDB_AC_VECTOR_ID | acPosVector header_t + callsign | var (string tail) | 1 | DSG trajectory (2 pts) / TAB (no writer) |
| 20600 | SPDB_DS_RADAR_SWEEP_ID | DsRadarSweep sweep_info_packet_t | fixed | 2 | TAB (or DSG timeSeries, 1 instance) |
| 20601 | SPDB_DS_RADAR_POWER_ID | DsRadarPower power_info_packet_t | fixed | 2 | TAB (or DSG timeSeries) |
| 20602 | SPDB_RADAR_SPECTRA_ID | RadarSpectra header_t + iq[n_gates*n_samples] | var, large | 2 | TAB with ragged/vlen arrays, or group per chunk |
| 20610 | SPDB_NWS_WWA_ID | NWS_WWA nws_wwa_hdr_t(512B) + pts + text | var | 1 | GEOM polygon + text (no writer) |
| 20650 | SPDB_CHECKTIME_ID | ChecktimeReport hdr + fluids[] | var | 1 | TAB (obsolete, WSDDM) |
| (55) | XML via lib classes: ThresholdBiasMapping, MultiThreshBiasMapping, FiltAlg Info | XML | var | — | BLOB |

No current writer in the repo (kept; see the policy above): 51, 69, 100, 102, 103 (not stored),
118-128, 130, 200-TWN/KAV variants, 201, 202, 400, 500, 600, 650, 10000,
10001, 10002, 20005, 20011, 20100, 20200, 20300-20430, 20510, 20610, 20650.

---

## 2. The "chunk" concept, on-disk format and generic header

SPDB stores, per data directory and per UTC day, an index file (`.indx`) and a
data file (`.data`) (`libs/Spdb/src/Spdb/Spdb.cc:65-66`). The payload of each
entry is an opaque byte array (a "chunk"); SPDB itself never interprets it.

* Index header `header_t` (`SP/Spdb_typedefs.hh:76-124`): `prod_label[64]`,
  `major_version`/`minor_version` (file format version, currently 1.1,
  `Spdb.cc:63-64`), `prod_id`, `n_chunks`, `nbytes_frag`, `nbytes_data`,
  `max_duration`, `ti32` day/valid/expire bounds, `lead_time_storage`,
  `spares[66]`, `minute_posn[1440]` (first chunk per minute).
* `chunk_ref_t` (`SP/Spdb_typedefs.hh:134-143`): `ti32 valid_time`,
  `ti32 expire_time`, `si32 data_type`, `si32 data_type2`, `ui32 offset`,
  `ui32 len`.
* `aux_ref_t` (`SP/Spdb_typedefs.hh:150-157`): `ti32 write_time`,
  `ui32 compression` (none/gzip/bzip2, `Spdb_typedefs.hh:66-70`),
  `ui32 spares[4]`, `char tag[24]`.
* In-memory `chunk_t` (`SP/Spdb_typedefs.hh:161-176`) uses `time_t` and `int`.
* Put modes: Over / Add / Once / Erase / AddUnique (`SP/Spdb.hh:113-131`);
  multi-chunk puts via `clearPutChunks()` + `addPutChunk()` (`SP/Spdb.hh:203-230`).
* `data_type`/`data_type2` are the only per-chunk keys besides time. They are
  filter keys on get (0 = all). Conventions:
  * `Spdb::hash4CharsToInt32()` – packs first 4 chars (little-endian byte order
    into an int; never 0) (`libs/Spdb/src/Spdb/Spdb.cc:813-832`).
    Used for station IDs (METAR/WxObs, TAF, sounding site), aircraft callsign
    (ac_posn, ac_georef last-4 chars, AMDAR), SIGMET source, USGS event id.
  * `Spdb::hash5CharsToInt32()` – 6-bit packing of up to 5 chars
    (`Spdb.cc:869-`), non-colliding with the 4-char hash.
  * `ac_data_callsign_hash()` (`libs/rapformats/src/ac_data/ac_data.c:60`) and
    `PosnRpt::calcDataType()` (`libs/Spdb/src/FltRoute/PosnRpt.cc:148-174`) –
    lossy prime-modulus hashes (not reversible).
  * Lead time: `lead_time_storage_t` says if data_type or data_type2 holds the
    forecast lead seconds (`SP/Spdb_typedefs.hh:54-58`).
  * Product-type subcodes: TSTORMS 101/102/103 (`PD:335-337`), MAD 101-103
    (`PD:357-359`), BDRY `BDRY_set_data_type(type,subtype,fcst_period)`
    (`RF/bdry.h:261`), SigAirMet data_type2 = hashed "S"/"A"+id
    (`apps/ingest/src/SigAirMet2Spdb/SigAirMet2Spdb.cc:669-693`).
* There is no `ChunkBuffer` class in the tree; the only hits are a local
  variable in `libs/Spdb/src/Sounding/SoundingGet.cc:584`. "Buffer" helper
  classes that batch chunks are `LtgSpdbBuffer` (`SP/LtgSpdbBuffer.hh:68`)
  and `WxHazardBuffer` (`SP/WxHazardBuffer.hh:75`). The usual pattern is a
  class with `assemble()` -> MemBuf (BE-swapped) and `disassemble(buf,len)`.
* Wire protocol `DsSpdbMsg` (`SP/DsSpdbMsg.hh:~250-286`) also uses `ti32`
  times and `si32` counts.

### NetCDF implication
Every NetCDF layout must preserve, per record: valid_time, expire_time,
write_time, data_type, data_type2, tag, and (for BLOBs) the byte payload.
Several structs (ac_posn_t, ac_posn_wmod_t, ac_data_t, station_report when
time not trusted, tstorm header) rely on the chunk valid_time for their
timestamp – ac_posn_t has *no* time field at all (`RF/ac_posn.h:49-56`).
Proposal: a common "chunk header" variable set on the record/obs dimension
(`valid_time` int64, `expire_time` int64, `write_time` int64, `data_type`
int, `data_type2` int, `tag` string) in every file, plus decoded
hash strings (e.g. `station_id`, `callsign`) where the hash is reversible.

---

## 3. 32-bit limits and versioning

**Times.**
* `ti32` = signed int32 (`libs/dataport/src/include/dataport/port_types.h:58,73,85,100`).
  Index header times, `chunk_ref_t.valid_time/expire_time`, `aux_ref_t.write_time`
  and `DsSpdbMsg` times all overflow on 2038-01-19. This is a core limit
  independent of payload type.
* `si32`/`ti32` payload times (2038): LTG_strike_t.time, LTG_extended_t.time,
  spdb_group_t.time, GenPt/GenPoly header time, tstorm header time,
  BDRY generate/data/forecast/expire, SIGMET start/end, SigAirMet issue/start/
  end/cancel/obs/fcast, SNDG launchTime, Sndg launchTime, Edr time/fileTime,
  ac_route dest/dept/coord times, acars time/eta, pirep time, trec_time,
  zrpf start, zr calib_time, ZVis times, VerGrid forecast_time, acPosVector
  times, UsgsData time, RadarSpectra time_secs, WayPoint eta, PosnRpt time,
  HydroStation report_time, TaiwanAwos valid_time, Symprod prod times.
* `ui32` times (ok to 2106): station_report_t time/accum_start_time,
  sweep_info_packet_t, power_info_packet_t, nws_wwa_hdr_t, checktime_hdr_t.
* 64-bit already: `ac_georef_t.time_secs_utc` si64 (`RF/ac_georef.hh:50`).
* fl32 seconds: FLTPATH_leg_t.time; Sndg point_t.time (secs since launch).

**Offsets/lengths.** `chunk_ref_t.offset/len` ui32 => 4 GiB per day-file.
Payload counts/lengths are si32.

**Fixed strings (truncation risk).** station_label[8] (`RF/station_reports.h:47`),
METAR weather_str[12] (`:131`), ac_posn callsign[12] (`RF/ac_posn.h:45`),
ac_posn_wmod text[16], ac_data callsign[12]/airport[8] (`RF/ac_data.h:54-55`),
ac_route callsign/posname[15], data[10] (`RF/ac_route.h:53-55`), ac_georef
callsign[24], acars flight_number[16], airports[8], pirep callsign[16],
text[64] (`RF/pirep.h:69-70`), Pirep class report_type/acft_id[8], Edr
airport[4] (fixed to 5 in Edr_expanded), BDRY type[16]/desc[80]/label[80]/
line_type[24], SIGMET id[8], region[4], SigAirMet id/source/fir[16],
qualifier/wx[32], Sounding names 80/40/80, Sndg src names, trec_gauge/zrpf
names[16], ZVis name[32], VerGrid name[16], HydroStation name[40], Usgs
names[80]/eventID[11], RadarSpectra radar_name[32]/notes[160], TaiwanAwos
8/8/64, FltRoute id[16], WayPoint label[8], PosnRpt flight/tail[12],
Symprod label[80]/color[32]/font[80], aux_ref tag[24], prod_label[64].
Hashes: 4-char hash drops chars 5+ (e.g. 5-char ship IDs, long callsigns).

**Struct versioning.** Almost no explicit versions; evolution is by
(a) spare fields, (b) new product IDs, (c) discriminator fields:
* Explicit version numbers: Sndg header `version` (`RF/Sndg.hh:82`),
  RadarSpectra `version_num` (`RF/RadarSpectra.hh:64`), ZVis `version_num`
  (`RF/ZVis.hh:58`), ZvisCal XML `<version>`; UsgsData `version` is the event
  revision, not a format version.
* Discriminators: station_report_t `msg_id` (SENSOR/STATION/METAR/PRESSURE/
  METAR_WITH_REMARKS/REPORT_PLUS_*_XML, `RF/station_reports.h:72-80`) plus a
  union `shared`; LTG_extended_t `cookie = 0xfcfcfcfc` (`RF/ltg.h:51`)
  distinguishes extended from short strikes by sniffing; WxObs sniffs XML vs
  struct; sweep/power packets have `id`/`length` headers; ac_data
  `client_data_type/len`; Symprod obj `object_type`; WxHazard
  `hazard_type`.
* New-ID versioning: SNDG(301)->SNDG_PLUS(302); EDR(600)->EDR_VER2(650);
  SIGMET(201)->SIGAIRMET(203); AC_POSN(20001)->AC_POSN_WMOD(20003).
* Spares: station_report Spare1/2 (used for real data in WSDDM,
  `RF/station_reports.h:163-164`), ac_data spare[5], acars spare[13], pirep
  spare1[7]/spare2[3]/spare3[2], tstorm header spare[11]+entry spare,
  BDRY spare_int/float/point/polyline, GenPt/GenPoly spare, Sndg/SNDG spares,
  ac_georef unused[10]+custom[10], RadarSpectra spare[41], NWS_WWA pads to
  512 B, SigAirMet spare[8], HydroStation spares[20], Usgs 4+4, zr spare[2],
  zrpf spare[3], VerGrid spares, DsRadarSweep/Power spare0-3, acPosVector
  spare[5], Edr_expanded 9 ints + 8 floats.

**Byte order.** All binary payloads are stored big-endian. C structs use
`<type>_to_BE/_from_BE` functions (e.g. `LTG_to_BE` `RF/ltg.h:122-131`,
`ac_data_to_BE` `RF/ac_data.h:174-184`, `tstorm_spdb_*_to_BE`
`RF/tstorm_spdb.h:243-277`, `BDRY_spdb_product_to/from_BE` `RF/bdry.h:175,198`,
`SIGMET_spdb_to/from_BE` `RF/fos.h:225,232`, `zr_params_to_BE` `RF/zr.h:79`,
`trec_gauge_to_BE` `RF/trec_gauge.h:129`, `FLTPATH_path_to/from_BE`
`RF/flt_path.h:84,91`, `SNDG_spdb_product_to_BE` via `SoundingPut.cc:397`);
C++ classes do swapping inside `assemble()/disassemble()` using
`BE_from_array_32`/`BE_to_array_32` (dataport). Char arrays are not swapped;
si16/ui08 fields inside structs need 16-bit/none handling (pirep si16 fields,
LTG_strike si16, tstorm si08/ui08 radials). XML/ASCII payloads have no byte
order. NetCDF removes all of this.

---

## 4. Per-type detail

### 4.1 Generic text/XML: SPDB_ASCII_ID 50, SPDB_XML_ID 55, RAW_METAR 110, WAFS_SIGWX 118-128
* Defined `PD:38-51, 96-115`. Payload: NUL-terminated ASCII or XML string.
* ASCII writers (14 dirs): Metar2Spdb, Taf2Spdb, SigAirMet2Spdb, Amdar2Spdb,
  AcData2Spdb, NcarAcPosn2Spdb, ShipObsIngest, SynopObsIngest, Airep2Spdb,
  EsdAcIngest, SpolWarnSms, plus readers SpdbQuery/PrintSpdbMetar/Tstorms2Symprod.
  Typically a parallel "raw text" database alongside the decoded one, with
  `data_type` = 4-char station / callsign hash (e.g.
  `apps/ingest/src/Taf2Spdb/Taf2Spdb.cc:631`).
* XML writers (`put(..SPDB_XML_ID..)` in 21 files): Radx monitoring apps
  (RadxSunMon, RadxClutMon, RadxCov2Mom, RadxDiffFields, RadxPartRain,
  FixFieldVals), radar monitors (NoiseMon, VertCompute, SunCal,
  TsStatusMonitor, SpolTsMonitor, HcrTempRxGain, HcrVelCorrect, AltCpCompute,
  PidZdrStats, RadarMdvCompare), PirepCsv2Spdb (pirepXml), Tstorms2Xml,
  FiltAlg `Info.cc:204`, `ThresholdBiasMapping.cc:194`,
  `MultiThreshBiasMapping.cc:150`, generic SpdbXmlPut (ID from params).
  data_type mostly 0 or 1; these are time series of status/calibration values.
* RAW_METAR: SpdbQuery + PrintSpdbMetar only. WAFS_SIGWX: SpdbQuery only (no writer).
* Mapping: **BLOB** – `payload` string variable on record dimension with
  chunk-header columns. For the Radx/radar monitoring XML (flat key/value
  per time) an optional later step is **TAB**/DSG timeSeries with one
  variable per XML tag (they are effectively single-station time series).

### 4.2 SPDB_AUDIO_ID 51, IRSA_FORECAST 102, CONTOUR 202, ALERT_META 400
No code references (`PD:44,83,164,221`). Obsolete, but kept as IDs; tier 4 if ever stored.

### 4.3 SPDB_GENERIC_POINT_ID 60 – GenPt
* `RF/GenPt.hh:85-98` `header_t`: ti32 time, fl32 lat/lon, si32 n_fields,
  n_levels, name_len, field_info_len, text_len, buf_len, id, type
  (DATA_SURFACE/SOUNDING/MOBILE, `:100-104`), spare. Followed by
  n_fields*n_levels fl32 values, name string, field-info string
  ("name:units,..."), optional text. Variable length, self-describing.
* PD comment "stored in DsMessage format" (`PD:54`) is stale.
* Byte order: swapped in `assemble/disassemble`.
* data_type: app-defined (often id / station hash); GenPt `id` also in payload.
* Users 14: GenPt2Spdb, ltgSpdb2GenPt, AcarsNc2GenPt, Rhi2Spdb, SpdbSim,
  StormInitDetect, StormInitLocation, BasinPrecip, LtgSpdb2Mdv + Symprod servers.
  Header included in 24 dirs.
* Mapping: **DSG point** when n_levels==1; **DSG profile** (contiguous
  ragged, `row_size`=n_levels) when n_levels>1. Fields become variables
  named from field-info with `units`; a database whose chunks have
  heterogeneous field sets needs union-of-fields with _FillValue, or one
  NetCDF group per field-set signature. name/text -> string vars.

### 4.4 SPDB_COMBO_POINT_ID 61 – ComboPt; GenPtArray
* `RF/ComboPt.hh:30` – MultBuf containing one 1D and one 2D GenPt.
  `RF/GenPtArray.hh` – MultBuf array of GenPt (used by ltgSpdb2GenPt).
* Users: GenPt2Symprod, SpdbQuery only.
* Mapping: point + profile pair in two groups sharing a record index, or
  **BLOB**. Low priority.

### 4.5 SPDB_FLT_PATH_ID 69 – FLTPATH_path_t
* `RF/flt_path.h:48-66`: FLTPATH_location_t {fl32 x,y}, leg {location, fl32
  time, fl32 cost}, path {si32 num_pts, legs[]}. BE funcs `:84-91`.
* Users: FltPath2Symprod, SpdbQuery. Wyndemere project. **Obsolete**.
* Mapping: **GEOM line** (x/y are not lat/lon – projection unknown).

### 4.6 SPDB_GENERIC_POLYLINE_ID 80 – GenPoly / GenPolyStats
* `RF/GenPoly.hh:96-120` header_t: ti32 time, si32 n_vertices, n_fields,
  n_levels, name_len, field_info_len, text_len, buf_len, id, closed_flag,
  spare[2]; vertex_t {fl32 lat, lon}. Then vertices, n_fields*n_levels fl32
  values, name, field info, text. Variable. GenPolyStats
  (`RF/GenPolyStats.hh:44`) subclasses GenPoly with stats conventions.
* Users 10: Tstorms2GenPoly, AcTrack2Polygon, MdvContour, Mdv2AsciiContour,
  AdvectPolygon, GenPolyStats2Ascii, SpdbSim, FiltAlgVirtVol ShapePolygons,
  GenPoly2Symprod, SpdbQuery.
* Mapping: **GEOM** (`geometry_type` line or polygon per closed_flag; one
  file may mix -> split by type or store as polygon with a `closed` flag),
  `node_count`; per-geometry data variables on the instance dim (level dim if
  n_levels>1); name/text strings; id as `cf_role`-like id variable.

### 4.7 SPDB_STATION_REPORT_ID 101 (and STATION_REPORT_ARRAY 103) – station_report_t / WxObs
* `RF/station_reports.h:133-203`: ui32 msg_id, time, accum_start_time,
  weather_type (bit flags `:90-117`), fl32 lat, lon, alt, temp, dew_point,
  relhum, windspd, winddir, windgust, pres, liquid_accum, precip_rate,
  visibility, rvr, ceiling; union `shared` (station: liquid_accum2/Spare1/
  Spare2; metar: weather_str[12]; pressure_station; remark_info; user_data);
  char station_label[8]. 88 bytes (`:205-210`). Missing = 262144.0
  (`STATION_NAN`, `:40`).
* Variants by msg_id: STATION_REPORT, METAR_REPORT, PRESSURE_STATION_REPORT,
  METAR_WITH_REMARKS_REPORT, REPORT_PLUS_METAR_XML, REPORT_PLUS_FULL_XML
  (struct followed by XML), or pure XML via `WxObs` (`RF/WxObs.hh:720-780`;
  default `assemble()` is XML, `libs/rapformats/src/station_data/WxObs.cc:148-152`;
  disassemble sniffs format `WxObs.cc:~931-955`). Metar2Spdb selects via
  `output_report_type` param (`apps/ingest/src/Metar2Spdb/paramdef.Metar2Spdb:251-259`).
* STATION_REPORT_ARRAY (103): header {msg_id, num_reports} + reports
  (`station_reports.h:235-238`); used only as a Symprod chunk_type in
  Lucid/Rview (`apps/displays/src/Lucid/SymprodRenderObj.cc:871`), not stored.
* Byte order: `station_report_to_be/from_be` in station_reports.c / WxObs.
* data_type: `Spdb::hash4CharsToInt32(station id)` (e.g.
  `apps/ingest/src/Metar2Spdb/Metar2Spdb.cc:372`).
* Users 24 dirs (most-used binary type): Metar2Spdb, MetarCsv2Spdb,
  madis2Spdb, Awos2Spdb, Aws2Spdb, BomAws2Spdb, CwbAws2Spdb, CwbObs2Spdb,
  KSMesonet2Spdb, Mesonet2Spdb, UAEMesonet2Spdb, ArgentineAwsIngest,
  ShipObsIngest, SynopObsIngest, MdvPointExtract, Lucid, FixStationAltitudes,
  Metar2Symprod, SpdbQuery, ... WxObs.hh is included by 30 dirs.
* Mapping: **DSG timeSeries**, indexed ragged array (`station_index` on obs
  dim, `instance_dimension`) so reports can be appended in arrival order;
  station dim carries `station_id` (cf_role=timeseries_id), lat/lon/alt,
  name. Fields per WxObs field list; weather_type as bitmask int with
  `flag_masks/flag_meanings`; METAR text/remarks as string vars. Ships/mobile
  (ShipObsIngest) -> lat/lon on obs dim, or DSG point.

### 4.8 SPDB_TAIWAN_AWOS_REPORT_ID 130 – TaiwanAwos
* `RF/TaiwanAwos.hh:100-141`: awos_header_t (airport_id[8], awos_id[8],
  info[64], fl32 lat/lon/alt, spares, si32 lengths, spares) + data record
  (ti32 valid_time, ~20 fl32 wind/pressure/rvr fields, history len 10).
* Users: SpdbQuery only. **Obsolete**.
* Mapping: DSG timeSeries, or BLOB.

### 4.9 SPDB_LTG_ID 200 (= KAV_LTG = TWN_LTG) – LTG_strike_t / LTG_extended_t
* `RF/ltg.h:59-66` LTG_strike_t: si32 time, fl32 lat, lon, si16 amplitude,
  si16 type (16 B).
* `RF/ltg.h:68-95` LTG_extended_t: ui32 cookie (0xfcfcfcfc), ti32 time, fl32
  lat/lon/alt/amplitude, si32 type, nanosecs, n_sensors, degrees_freedom,
  fl32 ellipse_angle, semi-major/minor, chi_sq, rise_time, peak_to_zero_time,
  max_rate_of_rise, si32 angle/signal/timing flags, fl32 residual, spare[3].
* Chunk = array of strikes at the same second; n = len/sizeof(struct)
  (`PD:122-131`); old DBs stored one strike per chunk. Extended detected by
  cookie (`libs/rapformats/src/ltg/ltg.c:159,217`, LtgWrapper).
  KAVLTG_strike_t (`RF/kavltg.h:58-65`, lat/lon as si32*1000) and TWNLTG are
  legacy; twnltg.h has no includers.
* BE: `LTG_to_BE/LTG_extended_to_BE` (`RF/ltg.h:118-131`).
* data_type: 0 (`libs/Spdb/src/ltg/LtgSpdbBuffer.cc:194,271`).
* Users 9: Ltg2Spdb, nprtLtg2Spdb, noaaportLtg2Spdb, GoesRGLM2Spdb,
  NetCDF2Spdb, SpdbSim, Ltg2Symprod, SpdbQuery, libs/Spdb; ltg.h in 11 dirs.
* Mapping: **DSG point**, unlimited obs dim, `time` int64 (+nanosecs folded
  into a double or separate var), strike type as flag_values. Very natural CF.

### 4.10 SPDB_LTG_GROUP_ID 204 – LtgGroup spdb_group_t
* `RF/LtgGroup.hh:~175-207`: ti32 time, fl32 lat/lon, ui32 observe_time, fl32
  net_radiance, footprint, ui32 child_count, fl32 glint/oblong index, si32
  grouping_sequence, fl32 spare[2], 6 ui08 indices/flags, ui08 spare[2].
  GLM groups. Array of fixed records per chunk.
* Users: LtgSpdb2Mdv (reader). **DSG point**.

### 4.11 SPDB_SIGMET_ID 201 – SIGMET_spdb_t (fos.h)
* `RF/fos.h:105-122`: ui08 sigmet_id[8], si32 sigmet_type, report_type,
  cancel_flag, start_time, end_time, ui08 forecast_region[4], letter,
  alignment[3], SIGMET_box_t bbox, si32 num_vertices, text_len, text_offset,
  SIGMET_vertex_t {fl32 lat, lon, slope, intercept}[num_vertices], then text.
  BE `:225-232`.
* Users: SpdbQuery, SpdbSim. **Obsolete** (superseded by 203).
* Mapping: **GEOM polygon** + text string.

### 4.12 SPDB_SIGAIRMET_ID 203 – SigAirMet
* `RF/SigAirMet.hh:64-107`: sigairmet_hdr_t (si32 group, action, ti32
  issue/start/end, cancel flag/time, flevels, centroid, fir_set, text_len,
  fl32 movement speed/dirn, si32 n_vertices, n_forecasts, n_outlooks,
  polygon_is_fir_bdry, obs_and_or_fcst, ti32 obs_time, fcast_time, spare[8],
  char id[16], source[16], qualifier[32], wx[32], fir[16]); then
  sigairmet_vertex_t {lat,lon}[n], sigairmet_forecast_t {si32 time, fl32
  lat, lon, si32 id}[n_forecasts + n_outlooks], then text. Binary with
  XML print only (`SigAirMet.cc:351-421`).
* data_type = hash4(source), data_type2 = hash4("S"/"A"+id)
  (`SigAirMet2Spdb.cc:669-693`).
* Users 5: SigAirMet2Spdb, Taf2Spdb (shares code), SigAirMet2Symprod,
  SpdbQuery, SpdbSim.
* Mapping: **GEOM polygon** (instance = advisory) + header columns + text
  string; forecasts/outlooks as a child ragged table (**TAB**,
  count variable per advisory).

### 4.13 SPDB_TAF_ID 205 – Taf
* `RF/Taf.hh:190-211`: assembled as XML string incl. NUL
  (`libs/rapformats/src/taf/Taf.cc:116-122`). Nested forecast periods.
* data_type = hash4(station) (`Taf2Spdb.cc:631`). Users: Taf2Spdb, SpdbQuery.
* Mapping: **BLOB** (XML string) keyed by station (TAF structure is deeply
  nested: periods, BECMG/TEMPO, cloud layers); optional later decode to TAB.

### 4.14 SPDB_BDRY_ID 300 – BDRY_spdb_product_t / Bdry
* `RF/bdry_typedefs.h:~104-196`: product {si32 type, subtype, sequence_num,
  group_id, generate_time, data_time, forecast_time, expire_time, line_type,
  bdry_id, num_polylines, spare_int[1], fl32 motion_direction, motion_speed,
  line_quality_value/thresh, spare_float[4], char type_string[16],
  subtype_string[16], line_type_string[24], desc[80], polylines[]};
  polyline {si32 num_pts, num_secs, spare[2], char object_label[80],
  points[]}; point {fl32 lat, lon, u_comp, v_comp, value, ui32 info_mask,
  spare[2]} optionally followed by BDRY_spdb_point_shear_info_t.
  Lengths `:43-52`. Nested variable. C++ wrapper `RF/Bdry.hh:114-128`.
* BE: `RF/bdry.h:175,198`. data_type = BDRY_set_data_type(type, subtype,
  forecast_period) (`RF/bdry.h:261`).
* Users 4: FiltAlg Boundaries (`libs/FiltAlg/src/FiltAlg/Boundaries.cc:66-68`),
  ShearForLeadingEdge, Bdry2Symprod, SpdbQuery. (Colide/Autonowcaster.)
* Mapping: **GEOM line** multipart (`part_node_count` = polylines,
  `node_count` per product) + node-level u/v/value/info_mask vars on node
  dim (non-CF extension) + per-part label/num_secs vars.

### 4.15 SPDB_SNDG_ID 301 (deprecated) – SNDG_spdb_product_t; SPDB_SNDG_PLUS_ID 302 – Sndg
* 301: `SP/sounding.h:57-91`: point {fl32 pressure, altitude, u, v, w, rh,
  temp, div, spare[2]}; product {si32 launchTime, nPoints, sourceId,
  leadSecs, spareInts[2], fl32 lat, lon, alt, missingVal, spareFloats[2],
  char sourceName[80], sourceFmt[40], siteName[80], points[]}.
  Written by `SoundingPut::writeSounding` (`libs/Spdb/src/Sounding/SoundingPut.cc:268-310`),
  data_type = siteId, data_type2 = caller (lead time). **Despite "deprecated",
  SoundingPut is used by 11 app dirs** (RadxEvad, BomSounding2Spdb,
  CsuSounding2Spdb, NWSsoundingIngest, NidsVad2Spdb, classIngest,
  Mdv2SoundingSpdb, MdvPointExtract, Mdv2Vad, PidZdrStats, RadxDealias,
  ASCII2Sounding) and SoundingGet by 3 (incl. libs/radar).
* 302: `RF/Sndg.hh:69-114`: header_t {si32 launchTime, nPoints, sourceId,
  leadSecs, spareInts, fl32 lat, lon, alt, spareFloats, si32 version, char
  sourceName, sourceFmt, siteName}; point_t {fl32 time (s since launch),
  pressure, altitude, u, v, w, rh, temp, dewpt, windSpeed, windDir,
  ascensionRate, longitude, latitude, 6 QC fields, spareFloats}.
  sndgIngest sets sourceId = hash4(station) (`apps/ingest/src/sndgIngest/DataMgr.cc:507`).
* Mapping: **DSG profile** with contiguous ragged array (`row_size`), or
  **timeSeriesProfile** when keyed by station; drifting sondes (302 has
  per-level lat/lon/time) fit **trajectoryProfile**/profile with per-level
  auxiliary lat/lon. Model/VAD soundings use leadSecs -> forecast_period var.

### 4.16 SPDB_HYDRO_STATION_ID 500 – HydroStation
* `RF/HydroStation.hh:505-528` hydro_station_spdb_t: char station_name[40],
  fl32 lat/lon/alt, ti32 report_time, 12 fl32 met/soil fields, spares[20].
  Fixed. UAE Qualimetrics.
* Users: HydroStation2Symprod, PrintHydroStation. **Obsolete**.
* Mapping: DSG timeSeries.

### 4.17 SPDB_EDR_POINT_ID 600 / SPDB_EDR_VER2_POINT_ID 650 – Edr / Edr_expanded
* `RF/Edr.hh:82-131` edr_t (156 B of 32-bit + strings): si32 time, fileTime,
  fl32 lat/lon/alt, si32 interpLoc, fl32 edrPeak, edrAve, wspd, wdir, sat, QC
  values, fl32 edrAveQcInds[4], si32 peak/ave QC flags[4], mach, rms, ...,
  char aircraftRegNum[16], encoded[16], flightNum[16], orig/destAirport[4],
  airlineId[8], sourceName[80], sourceFmt[40].
* `RF/Edr_expanded.hh:85-133` Edr_t: same + spares (9 ints, 8 floats),
  QcDescriptionBitFlags, isIcing; airport len 5.
* Users: SpdbQuery only (writers outside lrose-core).
* Mapping: **DSG trajectory** keyed by tail number (or point).

### 4.18 SPDB_SYMPROD_ID 900 – Symprod
* `SP/Symprod_typedefs.hh:184-408`: prod_hdr_props_t (si32 generate/
  received/start/expire times, n_objs, offsets, bbox, label[80]), obj_hdr_t
  (object_type OBJ_TEXT..OBJ_ICONLINE `:53-64`, detail level, color[32],
  background, offset), per-object props (text, polyline, stroked/named/bitmap
  icon, arc, rectangle, chunk, iconline).
* This is the *rendering* format produced on the fly by `*2Symprod` servers
  (DsSymprodServer), not normally stored (`PD:248-255`).
* Mapping: **do not store**; if a stored Symprod DB is found, **BLOB**.

### 4.19 SPDB_WX_HAZARDS_ID 10000 – WxHazardBuffer / ConvRegionHazard(Ext)
* `SP/WxHazardBuffer.hh:199-203` {si32 num_hazards, spare}; each hazard
  `SP/WxHazard.hh:82-86` {si32 hazard_type, spare} + type-specific:
  ConvRegionHazard `SP/ConvRegionHazard.hh:191-205` {fl32 top, speed,
  direction, spare, si32 num_polygon_pts, spare} + points; Ext
  `SP/ConvRegionHazardExt.hh:248-267` adds centroid, simple/complex track,
  forecast_seconds.
* Users: WxHazards2Symprod only (OCND). **Obsolete**.
* Mapping: **GEOM polygon** with hazard_type column.

### 4.20 SPDB_FLT_ROUTE_ID 10001 – FltRoute; SPDB_POSN_RPT_ID 10002 – PosnRpt
* FltRoute `SP/FltRoute.hh:139-145` {char id[16], si32 num_way_pts} +
  WayPoint `SP/WayPoint.hh:200-209` {char label[8], ti32 eta, spare, fl32 lat,
  lon}[]. Writer only in lib; readers SpdbQuery.
* PosnRpt `SP/PosnRpt.hh:268-279` {char flight_num[12], tail_num[12], fl32
  lat, lon, ti32 time, spare}; data_type = non-reversible hash
  (`PosnRpt.cc:148-174`).
* **Obsolete**. Mapping: FltRoute -> **GEOM line** + node-level label/eta;
  PosnRpt -> **DSG trajectory**.

### 4.21 Aircraft: AC_POSN 20001, AC_DATA 20002, AC_POSN_WMOD 20003, AC_GEOREF 20004, AC_ROUTE 20005, AC_VECTOR 20510
* ac_posn_t `RF/ac_posn.h:49-56`: fl32 lat, lon, alt, char callsign[12]
  (24 B). **No time field** – time = chunk valid_time.
* ac_posn_wmod_t `RF/ac_posn.h:77-102`: lat/lon/alt, callsign[12], text[16],
  fl32 tas, gs, temp, dew_pt, lw, fssp, rosemount, headingDeg, vertVelMps, rh,
  si32 flare_flags, n_ejectable, n_burn_in_place, spare (seeding aircraft).
* ac_data_t `RF/ac_data.h:117-147`: ui32 alt_type, client_data_type,
  client_data_len, fl32 lat, lon, alt, ground_speed, heading, temperature,
  dew_point, wind_u, wind_v, max/avg_turb, ui32 data_quality, spare[5], char
  callsign[12], origin[8], destination[8], ui08 client_data[] (variable tail).
  data_type = `ac_data_callsign_hash` (`libs/dsdata/src/AcarsDataPoint/AcarsDataPoint.cc:304`).
* ac_georef_t `RF/ac_georef.hh:48-128`: si64 time_secs_utc, time_nano_secs,
  fl64 lon, lat, ~35 fl32 nav/attitude/met fields, unused[10], custom[10],
  callsign[24]. data_type = hash4(last 4 of callsign)
  (`apps/radar/src/AcGeoref2Spdb/AcGeoref2Spdb.cc:243`).
* ac_route `RF/ac_route.h:73-98`: header {route_type, alt_type, si32
  routeSize, destTime, deptTime, fl32 altitude, si32 airSpeed, coordTime,
  spacer, char coordFix[15], aircraftData[10], destination[15],
  departure[15], callsign[15]} + posn {fl32 lat, lon, char name[15]}[].
* acPosVector `RF/acPosVector.hh:62-87`: ti32/fl32 previous and current
  positions, si32 callsign_len, spare[5], + callsign string.
* ac_posn/wmod data_type = hash4(callsign)
  (`apps/ingest/src/AcData2Spdb/AcData2Spdb.cc:302-305`).
* Users: AC_POSN 8 (AcData2Spdb, NcarAcPosn2Spdb, SatOrbit2AcPosn,
  NetCDF2Spdb, EsdAcIngest, SpdbSim, AcTrack2Symprod, SpdbQuery);
  AC_POSN_WMOD 9 (+EolMobileKml2Spdb, Rview); AC_DATA 4; AC_GEOREF 5
  (AcGeoref2Spdb, AcGeorefCompare, Hsrl2Radx); AC_ROUTE 1, AC_VECTOR 1
  (SpdbQuery only).
* Mapping: ac_posn / wmod / ac_data / ac_georef -> **DSG trajectory**,
  indexed ragged (`trajectory_index`) since multiple aircraft interleave in
  time; trajectory dim holds callsign (cf_role=trajectory_id). ac_data
  client_data -> vlen ubyte var + type var. ac_route -> **GEOM line** +
  node-level `name` var. acPosVector -> TAB (2-point segments) or BLOB.

### 4.22 SPDB_PIREP_ID 20010 – pirep_t / Pirep / pirepXml
* `RF/pirep.h:72-105`: ti32 time, fl32 lat, lon, alt, si32 spare1[7], fl32
  temp, visibility, wind_speed, wind_dirn, spare2[3], si16 spare3[2], si16
  turb/icing/sky fl base/top, si08 spare4[4], turb_freq, turb_index, icing_index, sky_index, ..., char callsign[16],
  text[64]. Fixed; optionally followed by raw text (`RF/pirepXml.hh:85-92`)
  or entirely XML (`assembleAsXml`, stored under SPDB_XML_ID by
  PirepCsv2Spdb). Pirep class (`RF/Pirep.hh:368-375`) uses pirep_t.
* data_type 0 (`apps/spdb_utils/src/Airep2Spdb/Airep2Spdb.cc:291`).
* Users 3: Airep2Spdb, Pirep2Symprod, SpdbQuery.
* Mapping: **DSG point** (reports sporadic; callsign as aux string var).

### 4.23 SPDB_ACARS_ID 20011 – acars_t / acarsXml
* `RF/acars.h:51-73`: ti32 time, fl32 lat, lon, alt, spare[13], temp,
  wind_speed, wind_dirn, accel_lateral/vertical, ti32 eta, fl32 fuel_remain,
  char flight_number[16], depart/dest_airport[8]. `SPDB_ACARS_PROD_TYPE 201`.
* Users: Acars2Symprod, SpdbQuery (no writer). Mapping: **DSG trajectory**.

### 4.24 SPDB_AMDAR_ID 20012 – Amdar
* XML string (`libs/rapformats/src/acars/Amdar.cc:202-208`).
  data_type = hash4(aircraft id), data_type2 = hash4(flight phase)
  (`apps/ingest/src/Amdar2Spdb/Amdar2Spdb.cc:538-539`).
* Users: Amdar2Spdb, SpdbQuery.
* Mapping: fields are flat -> **DSG trajectory** (or point); fallback BLOB.

### 4.25 SPDB_TSTORMS_ID 20020 – tstorm_spdb (TITAN)
* `RF/tstorm_spdb.h:49-70` header {si32 time, titan_grid_t grid (projection), fl32
  low_dbz_threshold, si32 n_entries, n_poly_sides, fl32 poly_start_az,
  poly_delta_az, spare[11]}; entry `:78-119` {fl32 lon, lat, direction,
  speed, si32 simple/complex_track_num, fl32 area, darea_dt, top, ellipse
  orientation/minor/major, polygon_scale, algorithm_value, spare, ui08
  polygon_radials[72] (N_POLY_SIDES, `RF/titan_grid.h:49`), si08
  forecast_valid, dbz_max, intensity_trend, size_trend}.
  BE `:243-277`. Loaded via `libs/titan/src/DsTitan/TitanSpdb.cc`.
* data_type: SPDB_TSTORMS_PROD_TYPE 101 (binary), 102 XML, 103 WXML
  (`PD:335-337`; `apps/titan/src/Tstorms2Xml/Tstorms2Xml.cc:550-552`).
* Users 6: Tstorms2Spdb, Tstorms2Xml, UpdateStormFields, dsdata TstormMgr,
  Tstorms2Symprod, SpdbQuery; tstorm_spdb.h in 10 dirs (also Tstorms2NetCDF,
  which already writes NetCDF).
* Mapping: **DSG point** (instance = storm at scan time, centroid) with
  track numbers as ids, plus **GEOM polygon** reconstructed from radials
  (72 nodes/storm, fixed => node_count constant) – or keep radials as a
  [storm, 72] ubyte var with scale (**TAB**) to preserve exactness.
  XML variants -> BLOB.

### 4.26 SPDB_USGS_ID 20030 – UsgsData
* `RF/UsgsData.hh:90-112`: ui32 data_type (volcano/earthquake), si32 time,
  fl32 lat, lon, alt, si32 version, fl32 magnitude, ui32 magnitude_type,
  errors, si32 numStations, numPhases, spares, char sourceName[80],
  eventTitle[80], eventID[11]. Fixed.
* data_type = atoi(id) or hash4(id / last 4) (`Usgs2Spdb.cc:419-480`).
* Mapping: **DSG point**.

### 4.27 SPDB_MAD_ID 20100 – rshape_polygon_t
* Struct copied locally in `apps/dsserver/src/Mad2Symprod/Server.hh:47-70`
  (rsbutil not in repo). data_type = MAD subtypes 101-103.
* **Obsolete**. Mapping: GEOM polygon.

### 4.28 WSDDM / precip: TREC_PT_FORECAST 100, TREC_GAUGE 20200, ZR_PARAMS 20300, ZRPF 20400, ZVPF 20410, ZVIS_CAL 20420, ZVIS_FCAST 20430, CHECKTIME 20650
* trec_gauge_hdr_t `RF/trec_gauge.h:59-73` {fl32 lat, lon, u, v,
  forecast_delta_time, si32 n_forecasts, trec_time, fl32 u/v/wt_surface,
  char name[16]} + fl32 dbz[n_forecasts]. Writer TrecGauge2Spdb.
* zr_params_t `RF/zr.h:53-67` {si32 mode, accum_period, n_valid_pairs,
  z_to_gauge_lag, calib_time, spare[2], fl32 mean_gauge_accum, coeff, expon}.
  Read by hydro/PrecipAccum, RateAccum, titan/HailKEswath (ZR from SPDB).
* zrpf `RF/zrpf.h:53-74` {fl32 gauge lat/lon, si32 n_forecasts,
  forecast_start_time, delta, spare[3], name[16]} + zr_params + {fl32 rate,
  accum}[n].
* ZVis `RF/ZVis.hh:57-96` zv_calib_hdr_t (version_num, times, ~30 fl32,
  name[32]) + arrays. ZvisCal/ZvisFcast are XML (`libs/rapformats/src/zr/ZvisCal.cc:114-126`).
* ChecktimeReport `RF/ChecktimeReport.hh:104-123` hdr {fl32 lat/lon/alt, ui32
  time, num_fluids, buf_len, spare[3]} + fluid {ui32 id, ui08 dilution,
  ui32 fract_failure_time[9], checktime, ui08 status}[] (note: unpacked
  ui08 inside struct -> padding-dependent).
* Users: mostly SpdbQuery only. **Obsolete** except ZR_PARAMS (still read).
* Mapping: zr_params -> **TAB**; trec_gauge/zrpf -> **TAB** (or DSG
  timeSeries of stations with a `forecast_period` ragged dim); ZvisCal/
  ZvisFcast -> BLOB; Checktime -> TAB or BLOB.

### 4.29 SPDB_VERGRID_REGION_ID 20500 – VerGridRegion
* `RF/VerGridRegion.hh:49-80` hdr {si32 n_regions, forecast_time,
  forecast_lead_time, spare[3], fl32 forecast_ht, level limits, truth_ht,
  limits, spare[4]} + data {fl32 lat, lon, radius, percent_covered_forecast,
  percent_covered_truth, spare[3], char name[16]}[n_regions].
* Users: VerifyGrid (writer), Vergrid2Symprod, SpdbQuery.
* Mapping: **TAB** (region dim per record; or DSG point with radius).

### 4.30 Radar: DS_RADAR_SWEEP 20600, DS_RADAR_POWER 20601, RADAR_SPECTRA 20602
* sweep_info_packet_t `RF/DsRadarSweep.hh:73-95`: ui32 id, length,
  time_secs, nano_secs, scan_type, volume_num, sweep_num, fl32 cur_el,
  cur_az, ..., ui32 num_gates, num_samples, transition, spare0-3. Writer
  SweepInfo2Spdb (data_type 0); DsRadarSweep.hh included by 11 dirs (also
  used in DsRadar FMQ).
* power_info_packet_t `RF/DsRadarPower.hh:53-65`: ui32 id, length, utime
  secs/nanos, fl32 xmit_power_h/v, spare0-3. Writer PowerInfo2Spdb.
* RadarSpectra `RF/RadarSpectra.hh:62-109`: header_t {si32 version_num,
  channel, time_secs, fl32 partial_secs, si32 n_samples, n_gates, fl32
  start_range, gate_spacing, elev, az, prt, wavelength, nyquist, noise,
  gain, baseDbz1km, staggered PRT fields, spare[41], char radar_name[32],
  notes[160]} + radar_iq_t {fl32 i, q}[n_gates*n_samples]. Potentially large.
  Readers SpectraPrint, Sprite; no writer found via the ID constant.
* Mapping: sweep/power -> **TAB** (single-platform time series; could be
  DSG timeSeries with one instance). Spectra -> **TAB** with per-record
  ragged (n_gates, n_samples) via vlen or a NetCDF group per chunk; better
  long term: store as Radx/CfRadial time series, not SPDB.

### 4.31 SPDB_NWS_WWA_ID 20610 – NWS_WWA
* `RF/NWS_WWA.hh:138-173` nws_wwa_hdr_t (512 B): enum msg_id, ui32
  issue_time, expire_time, enum hazard_type, sub_type, ui32 num_points,
  text_length, motion_time/dir/kts, enum action, ui32 spares[53], fl32
  lat/lon bounds, motion_lat/lon, fl32 spares[58]; then nws_wwa_wpt_t
  {lat,lon}[num_points] + text. Note C `enum` fields in a wire struct
  (size implementation-defined).
* Users: SpdbQuery only. Mapping: **GEOM polygon** + text.

### 4.32 XML products written via library classes under SPDB_XML_ID
* ThresholdBiasMapping / MultiThreshBiasMapping
  (`libs/Spdb/src/StormThresholds/ThresholdBiasMapping.cc:194`,
  `MultiThreshBiasMapping.cc:150`) – lead-time -> threshold mappings as XML,
  keyed by gen time. FieldThresh/FieldThresh2/TiledMultiThresh (rapformats)
  are the XML element classes.
* FiltAlg `Info` (`libs/FiltAlg/src/FiltAlg/Info.cc:204`).
* Mapping: **BLOB** (XML string); they are small config-like records.

### 4.33 Not SPDB types (for completeness)
* `StationLoc`, `FirLoc` (`SP/StationLoc.hh`, `SP/FirLoc.hh`) – in-memory
  station / FIR location lookups loaded from files; not stored in SPDB.
* `MultBuf` (`RF/MultBuf.hh`) – generic multi-part container used by
  ComboPt/GenPtArray.

---

## 5. Observations for the NetCDF design

1. **Common header columns** (valid/expire/write time as int64, data_type,
   data_type2, tag) on every record, plus decoded `station_id`/`callsign`
   strings where the hash is reversible (hash4/hash5); prime-modulus hashes
   (ac_data, PosnRpt) are not reversible – keep the int.
2. **CF-friendly high-value set** (covers most writers): station reports
   (timeSeries), lightning (point), aircraft tracks ac_posn/wmod/georef
   (trajectory), soundings 301/302 (profile), GenPt (point/profile), GenPoly
   (geometry), SigAirMet / BDRY (geometry), TITAN tstorms (point+geometry).
3. **BLOB bucket**: ASCII, XML (largest by writer count – monitoring apps),
   TAF, WAFS, ZvisCal/Fcast, Symprod. A single generic "text/blob" file
   schema handles all of them.
4. Heterogeneous payloads inside one DB (GenPt with varying fields, WxObs
   with struct vs XML variants, LTG short vs extended) need decoding on
   conversion – the NetCDF writer should normalize (e.g. LTG_strike ->
   extended schema with fill values).
5. Roughly half of the product IDs have no writer in lrose-core and many are
   project-specific legacy (WSDDM, Wyndemere, OCND, UAE, Taiwan). They are
   kept, and supported through the generic BLOB path (tier 4).
