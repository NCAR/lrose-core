# SPDB upgrade plan: NetCDF backend, 64-bit, CF conventions

Status: **draft for iteration**, branch `spdb-devel`, 2027-01-01. The first
round of open questions was settled on 2027-01-01 (§12).
Supporting documents: [SpdbReview.md](SpdbReview.md),
[SpdbServerReview.md](SpdbServerReview.md), [SpdbDataTypes.md](SpdbDataTypes.md),
[SpdbUsage.md](SpdbUsage.md). The server-layer plan is in `docs/servers` on
branch `server-devel`.

---

## 1. Goals

1. **Replace the binary `.indx`/`.data` backend with NetCDF-4 files**,
   following CF 1.14 wherever the product allows it.
2. **Remove the 32-bit limits**: times (2038), chunk offsets and lengths
   (4 GiB), day-file byte counts (2 GiB) and buffer sizes.
3. **Keep fast time lookup**, then filtering on `data_type`/`data_type2`.
4. **Keep daily files**, so files stay searchable and sizes stay bounded.
5. **Change nothing for the ~150 apps, the servers and the display clients**
   during the transition. Apps keep calling `Spdb`/`DsSpdb`, and the wire
   protocol is unchanged until the server upgrade replaces it.
6. Fix the correctness, robustness and security problems found in the review.
7. Make SPDB data usable outside LROSE. A CF discrete-sampling-geometry day
   file can be opened in xarray, cf-python, Panoply or ncdump, and served by
   THREDDS or ERDDAP without LROSE code.

Non-goals for this plan: redesigning the wire protocol (that belongs to the
server plan; see §10), replacing Symprod, and changing product classes' public
APIs.

---

## 2. Facts that shape the design

From the review and the surveys:

* **All file access goes through one class.** No code outside `libs/Spdb`
  opens `.indx` or `.data` files. `DsSpdbServer` and the Symprod translators
  read and write through `DsSpdb::doMsgGet`/`doMsgPut`, which call `Spdb`. So
  a backend swap inside `Spdb` reaches every app, both server types, Lucid,
  CIDD and Jazz at once. The only other code that knows the file names is
  `apps/scripts/src/push_spdb_files_ftp.py` (and Janitor, which compresses
  old files generically).
* **SPDB already uses daily files** (`YYYYMMDD.indx` + `YYYYMMDD.data`). The
  plan changes only what is inside a day.
* **Some payloads do not carry their own time or identity.** `ac_posn_t` has
  no time field, and many products rely on `valid_time` or on `data_type`
  holding a hashed station ID or callsign. So the chunk header fields
  (valid, expire, write time, data_type, data_type2, tag) must be stored for
  every chunk, whatever the payload mapping.
* **Chunk shapes vary a lot.** From real directories:
  * aircraft positions: up to 17,000 chunks a day of 24–96 bytes
  * lightning: ~1,300 chunks a day of ~13 kB, each holding many strikes
  * soundings: ~500 chunks a day of ~1.5 kB, often overwritten
  * TITAN storms: ~100 chunks a day of ~1–8 kB
* **About 60 writers rely on the default overwrite mode**, and about 60 apps
  hash station IDs into `data_type`. Both behaviours must be kept exactly.
* **Half of the ~60 product IDs have no writer in lrose-core.** Whatever
  replaces the backend must still store *any* product ID, because outside
  projects write their own.
* **The public API exposes the on-disk structs.** `getChunkRefs()` and
  `getAuxRefs()` return `chunk_ref_t*`/`aux_ref_t*`, which have 32-bit times
  and offsets. 14 files outside the library use them; 65 use the friendlier
  `getChunks()`.

---

## 3. Architecture

```
  apps ──► DsSpdb ──(local URL)──► Spdb (modes, filters, unique, put logic)
             │                          │
             └─(remote)─► DsSpdbServer ─┘        SpdbStore (interface)
                          *2Symprod                 ├── SpdbStoreLegacy  (.indx/.data, read + write)
                                                    └── SpdbStoreNc      (NetCDF day file + journal)
                                                             └── codec registry (per prod_id)
```

### 3.1 Split `Spdb` into logic and storage

`Spdb` keeps everything callers see, plus all the query semantics: the get
modes, the type-filter rules (`respect_zero_types`, 0 as a wildcard), unique
latest/earliest, the put modes, `check_write_time_on_get`, lead-time storage
and the `_latest_data_info` writes. The file access moves behind a small
interface, roughly:

```c++
class SpdbStore {
 public:
  // directory-level
  virtual int listDays(vector<int> &days) = 0;             // days with data
  virtual int readSummary(SpdbDirSummary &sum) = 0;        // first/last times, max_duration
  // day-level, read
  virtual int readDayIndex(int day, SpdbDayIndex &idx) = 0;   // all refs for the day
  virtual int readChunks(int day, const vector<size_t> &rows,
                         SpdbChunkSet &out) = 0;               // payloads, in row order
  // day-level, write (caller holds the write lock)
  virtual int applyPuts(int day, const vector<SpdbPutOp> &ops) = 0;
};
```

`SpdbDayIndex` is a struct of arrays with 64-bit fields: `valid_time`,
`expire_time` and `write_time` as `int64`, `data_type` and `data_type2` as
`int32`, `compression`, `tag`, and the payload length as `int64`. All the mode
logic runs on this in memory, the same way it runs on `chunk_ref_t` arrays
today. The legacy backend builds it from `chunk_ref_t` + `aux_ref_t`; the
NetCDF backend reads it from the index variables (§4.2).

This split is the first deliverable. It carries no format change, and it is
what lets both backends be tested against the same mode logic.

### 3.2 Backend selection

* **Reading is automatic, per day.** If `YYYYMMDD.spdb.nc` exists, read it (plus
  its journal); otherwise read the legacy pair. One directory can hold legacy
  days and NetCDF days together, so conversion can be gradual and archives
  never have to be converted.
* **Writing follows the directory, then the environment.** A directory
  summary file `_spdb_info.json` (§5.6) records the directory's write format.
  If there is none, `SPDB_WRITE_FORMAT=NETCDF|LEGACY` decides, the same way
  `MDV_WRITE_FORMAT` does for Mdv. The default stays `LEGACY` until phase 5.
  A day is never split between formats: a write to a day that exists in
  legacy form goes to legacy until the day is converted.

---

## 4. The NetCDF day file

### 4.1 Overview

One file per directory per UTC day: `dir/YYYYMMDD.spdb.nc`, NetCDF-4 (HDF5)
format. The `.spdb.nc` suffix keeps day files distinct from any other NetCDF
files in the tree, for automatic format detection, Janitor rules and the
`_latest_data_info` extension. NetCDF-4 is needed for `int64`, `string` and compression. Each file is
a self-contained CF dataset (`Conventions = "CF-1.14 SPDB-1.0"`) with two
layers:

Everything is in the **root group**, because ERDDAP, THREDDS and most DSG
readers look only there. The SPDB index variables carry an `spdb_` prefix so
they cannot clash with the CF payload variables (`time`, `lat`, …).

1. **The chunk index.** One row per SPDB chunk, sorted by `spdb_valid_time`, with
   insertion order kept for equal times. This is what gives fast lookup, and
   it is the same for every product.
2. **The payload.** Stored in one of four tiers (§4.3), chosen per product
   by a codec. The index says where each chunk's payload is.

Files are **written once and replaced whole** by compaction (§5). They are
never modified in place. So the writer knows every dimension length in
advance: no unlimited dimensions, well-chosen HDF5 chunking, and good
compression. There is no fragmentation, so there is no defrag.

### 4.2 The chunk index (every file)

```
dimensions:
  chunk = 1343 ;
variables:
  int64 spdb_valid_time(chunk) ;
    spdb_valid_time:standard_name = "time" ;
    spdb_valid_time:units = "nanoseconds since 2015-04-14T00:00:00Z" ;   // start of this file's day
    spdb_valid_time:calendar = "standard" ;
  int64 spdb_expire_time(chunk) ;        // same units
  int64 spdb_write_time(chunk) ;         // same units
  int   spdb_data_type(chunk) ;
  int   spdb_data_type2(chunk) ;
  string spdb_tag(chunk) ;
  byte  spdb_payload_tier(chunk) ;       // 1 CF, 2 table, 3 text, 4 bytes (§4.3)
  byte  spdb_payload_variant(chunk) ;    // codec-defined, e.g. SNDG 301 vs 302 (§4.4)
  int64 spdb_payload_start(chunk) ;      // first row in the payload dimension
  int64 spdb_payload_count(chunk) ;      // rows in the payload dimension (0 = empty chunk)

// global attributes
  :Conventions = "CF-1.14 SPDB-1.0" ;
  :featureType = "point" ;                 // when tier 1 is used; see §4.4
  :spdb_prod_id = 200 ;
  :spdb_prod_label = "Lightning Data" ;
  :spdb_codec = "LtgCodec 1" ;
  :spdb_day_start = "2015-04-14T00:00:00Z" ;
  :spdb_earliest_valid = ... ; :spdb_latest_expire = ... ; :spdb_max_duration = ... ;
  :spdb_lead_time_storage = 0 ;
  :spdb_journal_generation = 17 ;          // §5.2
```

Notes:

* **Times are `int64` nanoseconds since the start of the file's UTC day**
  (§4.7). Every time variable in the file (index and payload) uses the same
  units string.
* **Lookup is a binary search on `spdb_valid_time`**, which replaces
  `minute_posn`. Reading the index for a large day (17,000 aircraft positions)
  means reading about 400 kB of columns, compressed. That is the same order as
  today's index read, and it can be cached per open file in the servers.
* `data_type`/`data_type2` stay `int32` with exactly today's meaning. Where a
  codec can recover a real identifier, the payload also stores it as a string
  (`station_id`, `callsign`) at full length. The hashes stay the search key,
  so no caller changes.
* The header's `earliest_valid`, `latest_expire` and `max_duration` become
  global attributes. They drive VALID searches across days (§5.7).
* The chunk-level stored compression (`aux.compression`) disappears from
  disk. NetCDF compresses every variable. Chunks are returned uncompressed
  and, if a caller asks for compression on put, it applies only to the wire.

### 4.3 Payload tiers: the answer to "binary blobs in NetCDF"

Storing each chunk as a raw blob would work, but it would give up most of the
benefit of NetCDF: nobody could read the data without LROSE, and column-wise
compression would not apply. Instead the plan uses four tiers, and every
product uses the richest tier its codec supports:

| Tier | Storage | For | Readable without LROSE? |
|---|---|---|---|
| **1. CF** | CF discrete sampling geometry (ch. 9) and/or CF geometry (§7.6) variables | Station obs, lightning, soundings, aircraft, GenPt, GenPoly, SIGMET/AIRMET, boundaries, TITAN storms | Yes: standard CF tools understand the features |
| **2. Table** | Fixed-layout structs flattened into one variable per field along a `record` dimension, with `units`/`long_name`/fill values. CF-valid variables, but not a CF feature type | Fixed records without a natural geometry: radar sweep and power stats, VerGrid regions, etc. | Yes: ncdump, xarray |
| **3. Text** | A `string` variable, one element per chunk (UTF-8) | XML (ID 55, used by the monitoring apps), ASCII, raw METAR, TAF | Yes |
| **4. Bytes** | One contiguous `ubyte` array holding all chunk bytes; `spdb_payload_start`/`spdb_payload_count` give each chunk's byte range | Any product without a codec: Symprod, radar spectra, legacy and external product IDs | Container only; the bytes are labelled but opaque |

Why tier 4 is a contiguous `ubyte` array rather than NetCDF `VLEN` or
`OPAQUE` types:

* CF 1.14 §2.2 allows only the atomic types for data variables.
* netCDF-C cannot apply compression filters to VLEN variables.
* VLEN and OPAQUE are poorly supported by other tools.
* The ragged `ubyte` layout is the same start/count pattern the other tiers
  use. It compresses well, and reading one chunk is a single hyperslab read.

A `spdb_payload_format` attribute on the byte array names the product class
and layout (for example `"rapformats::GenPoly, big-endian, v1"`) so the bytes
are at least documented.

**Tier 4 is also the safety net.** Every product ID can be stored in tier 4
from the first day, so the new backend supports everything the old one did
before any codec exists. A codec can also reject a single chunk it does not
recognise (an unknown variant, a bad length). That chunk is then stored in
tier 4 in the same file, with `spdb_payload_tier` saying so. Data is never lost
because a codec is incomplete.

### 4.4 How chunks map to CF features

In a CF DSG, the *element* (an observation) and the *instance* (a station, a
trajectory, a profile) are the units. An SPDB chunk maps to one of them in one
of three patterns. The chunk index records which rows belong to each chunk in
all three:

| Pattern | Chunk is… | Examples | Index link |
|---|---|---|---|
| **A. chunk = element** | one observation | station report, aircraft position, PIREP | the chunk dimension *is* the observation dimension; `spdb_payload_start = i`, `spdb_payload_count = 1` |
| **B. chunk = instance** | one feature | one sounding (profile), one polygon (geometry) | the chunk dimension *is* the instance dimension; CF `row_size`/`node_count` are indexed by chunk |
| **C. chunk = batch** | many elements | a lightning buffer (N strikes), a TITAN scan (N storms) | elements along `obs`; `spdb_payload_start`/`spdb_payload_count` give the range |

**Ragged arrays (CF §9.3).** The sketches below name a CF layout as well as
a pattern. The two answer different questions: the pattern says how an SPDB
chunk maps onto CF; the layout says how the rows are organised into features.

Features such as stations have different numbers of observations: in one day
DEN might report 288 times, a buoy 24 times and a manual site 6 times. A
rectangular `air_temperature(station, time)` would pad every row with fill
values out to the longest one, and drawn as a table the real data has a
jagged, "ragged" right-hand edge. CF calls a layout that stores only the real
values, in one 1-D observation dimension with bookkeeping for which rows
belong to which feature, a **ragged array**. There are two kinds:

* **Contiguous ragged:** each feature's observations are stored together,
  and `row_size(station)` says how many rows each has. Finding station k
  means summing the earlier counts.

  ```
  obs:      DEN DEN DEN ... DEN | BUOY BUOY ... | SITE SITE ...
  row_size: 288, 24, 6, ...
  ```

* **Indexed ragged:** observations are in any order, and each carries the
  index of its feature, in `station_index(obs)` with
  `instance_dimension = "station"`.

  ```
  obs:            DEN  BUOY DEN  SITE DEN  BUOY ...   (time order)
  station_index:   0    1    0    2    0    1   ...
  ```

SPDB searches on time first and `data_type` second, so station reports and
aircraft positions use **indexed ragged**. The rows stay in time order across
all stations, a time-range query is one binary search and one contiguous
read, and the station filter is an in-memory test on `station_index` over the
matching rows, which is what `data_type` does today. Late or out-of-order
reports are just more rows (§5.3); nothing is regrouped by station. A
contiguous layout would split the time-ordered rows into a block per
station, and an interval query would search and read every block.

| Data | Pattern | CF layout | Why |
|---|---|---|---|
| Station reports, aircraft | A: chunk = one observation, so chunk *is* the obs dimension | indexed ragged | many stations or callsigns interleaved in time order |
| Soundings | B: chunk = one profile | contiguous ragged | a sounding's levels sit together; `row_size` equals `spdb_payload_count` |
| Lightning, TITAN | C: chunk = a batch | `point` | strikes and storms have no station or track to group by |

Sketches for the main types follow. Full per-type detail is in
[SpdbDataTypes.md](SpdbDataTypes.md) §4.

**Lightning, ID 200: `point`, pattern C.**

```
dimensions: chunk = 1343 ; obs = 487211 ;
  int64 time(obs) ; float lat(obs) ; float lon(obs) ;      // time includes LTG_extended nanosecs
  float amplitude(obs) ; short type(obs) ;
  float altitude(obs) ; short n_sensors(obs) ; ...  // LTG_extended only; fill values for LTG_strike
  ... index variables (§4.2) with spdb_payload_start/count into obs
  :featureType = "point" ;
```

Both `LTG_strike` and `LTG_extended` buffers normalise to the extended schema.
The codec re-encodes each chunk in its original variant, which is recorded per
chunk.

**Station reports / WxObs, ID 101: `timeSeries`, indexed ragged, pattern A.**
All stations share one observation dimension, kept in time order, because
SPDB searches on time first. The station filter (today's `data_type`) is then
an in-memory test on `station_index` over the rows that match in time. The
other CF layout, with each station's observations stored together, would make
a time-range search touch every station's block.

```
dimensions: chunk = 2712 ; station = 38 ;
  string station_id(station) ; double lat(station) ; double lon(station) ; float alt(station) ;
    station_id:cf_role = "timeseries_id" ;
  int station_index(chunk) ;  station_index:instance_dimension = "station" ;
  int64 time(chunk) ;                       // nanoseconds since the day start (§4.7)
  float air_temperature(chunk) ; float air_pressure(chunk) ; float relative_humidity(chunk) ;
  float wind_speed(chunk) ; float wind_from_direction(chunk) ; ...
  :featureType = "timeSeries" ;
```

**Soundings, IDs 301/302: `profile`, contiguous ragged, pattern B.**
One profile schema, based on 302 (`Sndg`), the richer format. Each chunk's
original format is kept in `spdb_payload_variant`, so a 301 directory still
returns SNDG structs to the apps that read it. Moving `SoundingPut` (11 app
directories) from 301 to 302 is separate cleanup in phase 7.

```
dimensions: chunk = 513 ; obs = 41200 ;
  int64 time(chunk) ; double lat(chunk) ; double lon(chunk) ; string site_id(chunk) ;
  int row_size(chunk) ;  row_size:sample_dimension = "obs" ;
  float pressure(obs) ; float altitude(obs) ; float air_temperature(obs) ; ...
  :featureType = "profile" ;
```

Here the CF `row_size` and `spdb_payload_count` are the same values; the
file keeps both, because `spdb_payload_count` is in every file.

**Aircraft positions, IDs 20001/20003/20004: `trajectory`, indexed ragged, pattern A.**
One trajectory per callsign, with `trajectory_index(chunk)`. The
`data_type` hash stays as is and `callsign(trajectory)` holds the full string.

**GenPoly, SIGMET/AIRMET (203), boundaries (300): CF geometry, pattern B.**
A geometry container with `geometry_type = "polygon"` or `"line"`,
`node_count(chunk)`, `part_node_count` for multipart boundaries, and node
coordinates `x(node)`, `y(node)`. Per-polygon values and text (the SIGMET
text, for example) are variables along `chunk`. Forecast positions in
SIGMET/AIRMET and BDRY become extra parts or a second geometry container.
Working out those details is phase 4 work.

**TITAN storms, ID 20020: `point` plus polygon geometry, pattern C.**
One element per storm: centroid, properties and forecast vectors, plus a
72-vertex polygon geometry for the storm shape.

**GenPt, ID 60: `point` or `profile`.** GenPt carries its own field list, so
the codec uses the union of the fields seen in the day, with fill values where
a chunk lacks a field. Only when the union is very wide (more than about 64
fields) does the codec fall back to tier 2 with a long-format
`(field_name, value)` layout.

**XML, ID 55: tier 3 first.** Later, a per-schema codec could pull the numeric
tags of the monitoring XML into `timeSeries` columns. That would make
calibration and monitoring records directly analysable.

### 4.5 Round-trip requirement

The servers and the wire still deliver legacy chunk bytes, so the NetCDF
backend must rebuild them: `decode(encode(chunk))` must give back a chunk that
the product class disassembles to identical values. Where practical it should
be byte-identical. Known exceptions (spare fields, struct padding,
uninitialised bytes) must be listed per codec. Each codec ships with a
round-trip test over real data (§8), and a codec that cannot guarantee this
for a variant sends that variant to tier 4 (§4.3).

The standard is **the same values after `disassemble`**, not byte identity.
Codecs zero spare fields and padding when encoding.

**Consequence for `putModeAddUnique`.** Today AddUnique skips a put when the
stored bytes match the new chunk exactly (`memcmp` in `_checkStored`). After
a NetCDF round trip, stored chunks come back normalized, so a raw `memcmp`
against an incoming chunk would miss real duplicates and store them again.
AddUnique therefore compares **normalized** forms: the incoming chunk is
passed through the codec (encode, then decode) before the comparison, and
chunks still in the journal are normalized the same way. For tier 3 and 4
products normalization is the identity. This matters: AddUnique is used by
`Ltg2Spdb`, `MetarCsv2Spdb`, `PirepCsv2Spdb`, `Taf2Spdb`, `sndgIngest`,
`AcarsNc2GenPt`, `TsStatusMonitor` and others.

### 4.6 Metadata and compression

* **Standard names.** Codecs set CF `standard_name` wherever one exists
  (`air_temperature`, `wind_speed`, `air_pressure`, …), and `long_name` plus
  `units` everywhere else. No new standard names will be proposed to CF for
  now. Later, users will be able to set or override the standard name (and
  `long_name`/`units`) per variable, through a mapping that the writer reads
  per directory or from its params.
* **Compression.** zlib level 4 with shuffle on every variable. This works
  with netCDF 4.8.1 (the version here). zstd would need netCDF 4.9 or later
  and plugins. Multi-threaded compression is not needed at current day sizes;
  revisit it if a product's day files grow past about 100 MB.

### 4.7 Time representation

Every time in a day file is an `int64` count of **nanoseconds since the start
of that file's UTC day**, for example
`units = "nanoseconds since 2025-03-21T00:00:00Z"`:

* **One variable, one sort key.** Seconds and sub-seconds are not split
  across two variables, so comparisons and sorting use a single integer. CF
  also expects a time coordinate to be one variable.
* **Enough precision for every product.** Nanoseconds cover lightning
  (`LTG_extended` carries a nanosecond field) with no separate variable.
* **Enough range.** `int64` nanoseconds span about ±292 years from the day
  start, so expire and write times on other days fit too.
* **The file stands alone.** A value of 0 is midnight of the file's day,
  which makes the raw numbers easy to read in `ncdump`.
* **Readers must apply the units.** The reference time differs from file to
  file. CF tools do this already: xarray decodes each file's units exactly,
  into pandas nanosecond datetimes. The LROSE reader converts to `time_t`
  plus nanoseconds.
* `calendar = "standard"`, with leap seconds ignored, as UNIX time ignores
  them. The CF `utc` calendar, which counts leap seconds, must not be used.

---

## 5. Writing, concurrency and reading

### 5.1 Why not update the NetCDF file in place

Appending to an open NetCDF-4/HDF5 file after every put has three problems:

* A crash during a write can corrupt the *whole* file, not just the last
  record. Today's failure mode (C3) is a damaged index; in HDF5 it would be
  an unreadable day.
* netCDF-C does not support HDF5 single-writer/multiple-reader mode, so a
  reader can see inconsistent metadata while a writer appends.
* Unlimited dimensions with small appends give poor HDF5 chunking and
  compression.

Rewriting the whole day file on every put avoids all three, but costs
O(day size) per put. For NLDN lightning (~1,300 puts and ~17 MB a day) that is
about 12 GB of writing per day, which is too much.

### 5.2 Day file plus journal

The plan combines an immutable day file with an append-only journal:

* **`YYYYMMDD.spdb.nc`** is immutable. It is only ever replaced whole: write a
  temp file, `fsync`, `rename`.
* **`YYYYMMDD.spdb.jnl`** is an append-only journal of operations not yet
  compacted into the `.spdb.nc`. Each record is framed with a magic number, a
  version, a 64-bit length and a CRC32C, and holds one put (mode, 64-bit
  times, types, tag, payload bytes) or one erase.
* **A put** takes the directory write lock, appends one record per chunk to
  the journal, calls `fdatasync` (by default; a parameter can relax this to a
  time interval for busy directories or NFS), updates the summary, writes
  `_latest_data_info`, and releases the lock. This is O(chunk size).
* **Compaction** (done by a writer, holding the lock) reads the day file and the
  journal and replays the operations in order, applying the put-mode
  semantics exactly as today. It writes a new day file (with the generation
  number incremented) and starts a new, empty journal carrying the same
  generation number. **The writer compacts**: when the journal passes about
  1,000 records, 16 MB or 10 minutes, and when a day is finished. The
  `SpdbCompact` tool handles directories whose writer has stopped. There is
  no separate daemon; this is to be reviewed once real-time trials have run.
  A journal that is never compacted is still fully readable, so compaction
  affects speed, not correctness. The order of the compaction steps, and
  recovery from a crash at any point, are in §5.9.
* **A reader needs no lock.** It opens the day file, reads the journal records
  whose generation matches, and stops at the first incomplete or bad-CRC
  record (a write in progress). If the day file was replaced while it was
  reading (the inode changed), it starts again. Because every file change is
  an append or an atomic rename, a reader never sees a half-written file.

This fixes C1–C4 and P3 from the review. Readers no longer need write
permission on the directory, so read-only archive mounts work. Late data for
past days is just a journal entry on that day, compacted later.

Journal records hold legacy payload bytes. So the journal is also where
codecs are applied: at compaction time, not on the real-time put path. A
codec bug can therefore never lose a put.

### 5.3 Time order within a day: sorted part plus tail

Observations do not always arrive in time order, but reads search on time.
The design handles both without a separate index:

* **The storage order is the index.** A day's rows are kept sorted by
  `spdb_valid_time`, with ties in arrival order. A read binary-searches the
  time variable, and then reads each data variable as **one contiguous
  slice** `[i0, i1)`: one call per variable, decompressing only the HDF5
  blocks that overlap it. This covers EXACT, CLOSEST, FIRST_BEFORE,
  FIRST_AFTER and INTERVAL.
* **New data goes into an unsorted tail**, in arrival order. With the journal
  (§5.2), the tail is the journal. With the alternative in §5.4, it is the end
  of the file's arrays: rows `[spdb_n_sorted, n)`, where the global attribute
  `spdb_n_sorted` marks where the sorted part ends.
* **A read also scans the tail** (small, contiguous, read in one go), picks
  out the matches in memory, and merges them with the sorted results by time.
  With the journal, the tail holds operations, not just rows, so the merge
  replays them with the put-mode rules (§5.8).
* **Compaction folds the tail in**: it rewrites the day fully sorted, with an
  empty tail, when the tail passes a threshold (about 1,000 rows) and at the
  end of the day. Most data arrives nearly in order, so the tail stays short.

**Why not a permutation index** (a variable such as `time_order(obs)`
listing row positions in time order, plus a sorted copy of the times)?

* Every out-of-order insert rewrites the whole index. The index is small
  (17,000 rows are about 70 kB), so this is tolerable.
* The data reads become scattered, which is the real cost. netCDF-C has no
  "read these positions" call: either one call per value, or whole variables
  read and picked over in memory. A sorted layout always gives one slice.

An index is only worth having if the physical order can never be rewritten.
Here it can be.

**Sizes make this forgiving.** A station or aircraft day is roughly 100 kB of
times and 70 kB per data variable, and scanning a whole time array linearly
takes well under a millisecond. Sorting matters most for large days (a
lightning day can hold about 500,000 strikes, 4 MB of times) and for keeping
interval reads to one slice per variable.

### 5.4 Alternative: appending into the day file

If appending each observation directly to the day file's arrays is
preferred to a separate journal, the NetCDF-4 (HDF5) problems in §5.1 apply:
every append to a compressed variable recompresses and rewrites that
variable's last HDF5 block (and HDF5 often does not reuse the old space), a
crash can leave the whole file unreadable, and readers need a lock. Two ways
to append safely:

* **Classic-format file for the current day.** Write the current day as a
  CDF-5 file (classic NetCDF with 64-bit offsets and `int64`). Classic
  NetCDF appends records cheaply and safely: it writes the data first, then
  the record count in the header, so a crash loses at most the last record.
  CDF-5 has no compression, no `string` type (strings become `char` arrays)
  and no groups. At the end of the day, and whenever the tail passes its
  threshold, compaction writes a sorted, compressed NetCDF-4 file. New rows
  go in the tail as in §5.3.
* **Uncompressed NetCDF-4 with small HDF5 blocks, under a lock**, compressed
  at the end of the day. This works, but keeps the crash risk for the current
  day.

**Decided (decision 14): the binary journal (§5.2), not this alternative.**
The journal confines crash damage to the last record, keeps codecs off the
real-time put path, is not constrained by NetCDF structure, and needs no
reader locks. The cost is that the last few minutes are not readable by CF
tools until compaction. This section is kept as the record of the option.

### 5.5 Locking

* **Writers** serialise on `dir/_lock` with `fcntl`, *plus* an in-process
  mutex keyed by directory path. The mutex fixes C2: `fcntl` does not exclude
  within one process. Lock failure is an error: the put fails instead of
  continuing unlocked (C1). The directory is created before the lock.
* **Readers** take no lock (§5.2).
* The legacy backend gets the C1/C2 fixes too (phase 0).

### 5.6 Directory summary

`dir/_spdb_info.json` is rewritten atomically by writers. It holds the format
version, `prod_id` and label, the write format, the first and last day, the
last valid time, and the maximum `max_duration` over all days. Readers use it
instead of scanning the directory on every get (P1). If it is missing or
stale, they fall back to a directory scan and (if they are writers) rewrite
it. This helps the legacy backend as much as the new one.

### 5.7 Reads

* **EXACT, CLOSEST, INTERVAL, FIRST_BEFORE, FIRST_AFTER, LATEST**: binary
  search on `spdb_valid_time` in each day's index, then read only the needed
  payload rows. The interval loop runs over days that exist (from the
  summary), not over every calendar day (P2).
* **LATEST with a data type** walks back day by day until it finds a match,
  up to a configurable limit (fixes C6).
* **VALID** walks back from the request day over `max_duration` from the
  summary, checking each day's `spdb_latest_expire` before reading its index.
  It no longer depends on the request day having a file, and it is no longer
  capped at 3 days (fixes C5, C7).
* **TIMES/TIME_LIST** come from the summary and the index columns only.
* One unreadable chunk produces a warning and is skipped, not a failed get
  (C8).
* **Outside LROSE** (Python and other CF tools), compacted `.spdb.nc` files
  are read directly, for example with xarray. A journal holds only the last
  few minutes, so the documentation will say to run `SpdbCompact` before
  analysis. No Python journal reader is planned; the journal format is simple
  enough to add one later if users ask.

### 5.8 Reading the day file and the journal together

In real time the journal holds the last few minutes of puts, and clients need
that data as soon as the put returns. So **every get reads both the day file
and that day's journal** and builds one response. Nothing waits for
compaction, and the client cannot tell which file a chunk came from.

**There is no time boundary between the two files.** The journal holds the
last few minutes of *arrivals*, not of *valid times*. A report arriving now
with a valid time two hours ago goes into the journal, so journal times
overlap day-file times, and every read checks the journal whatever time it
asks for.

**A read, for each day the request covers** (a query spanning midnight reads
two day-file/journal pairs):

1. **Day file:** binary-search `spdb_valid_time` and read the matching rows,
   one slice per variable (§5.3).
2. **Journal:** read it whole (a few hundred records at most), skip records
   from an old generation, stop at the first incomplete or bad-CRC record,
   and keep the records whose valid time is in the requested window.
3. **Replay** those journal records, in order, over the day-file results,
   with the same put-mode rules compaction uses:
   * Add appends a row;
   * Over replaces rows with the same `(valid_time, data_type, data_type2)`
     (subject to `respect_zero_types`, as today);
   * Once adds only if no such row exists;
   * AddUnique adds unless an identical normalized chunk exists;
   * Erase removes matching rows.

   Every mode matches on `(valid_time, data_type, data_type2)`, so a journal
   record can only affect rows at its own valid time. Replaying only the
   records inside the window is therefore exact.
4. **Apply the get mode** (EXACT, CLOSEST, INTERVAL, FIRST_BEFORE,
   FIRST_AFTER, LATEST, VALID) to the combined set. In real time, LATEST is
   usually answered from the journal.
5. **Return `chunk_t`s.** Day-file rows are re-encoded by the codec into
   legacy chunk bytes. Journal payloads are legacy bytes already and are
   returned as they are.

The same rule applies to the index-only paths: TIMES and TIME_LIST combine
the day-file index with the journal's times, and the directory summary
(§5.6) is updated on every put, so the last valid time includes journal
data.

**Consistency.** If compaction replaces the day file during a read, the
reader sees the inode change and starts again. Compaction starts a new,
empty journal with the new generation number, so no record is counted twice
and none is missed.

**Cost and caching.** Parsing a few hundred records per get is well under a
millisecond. A long-running reader (DsSpdbServer, a display) keeps the
parsed journal per open day: because the journal is append-only, it reads
only the bytes beyond its last offset on each get, and it drops the cache
when the generation or the day file's inode changes.

**With the §5.4 alternative** (appending into a CDF-5 day file), the tail
rows would need the same information: each tail row carries its put mode,
and Erase becomes a tail row with no payload. The replay above is then the
same.

---

### 5.9 Crash recovery

Until compaction succeeds, the journal is the durable copy of recent puts,
and every read already combines it with the day file (§5.8). So recovery
never has to merge files to save data. It only has to make sure that any
crash leaves a state that readers can read and a writer can compact safely.

**Compaction order.** Each step is atomic or detectable:

1. Write the new day file to a temp file (`YYYYMMDD.spdb.nc.tmp.<pid>`),
   with generation N+1, and `fsync` it.
2. `rename` it over `YYYYMMDD.spdb.nc`, then `fsync` the directory.
3. Write an empty journal carrying generation N+1 to a temp file, `fsync`
   it, `rename` it over `YYYYMMDD.spdb.jnl`, and `fsync` the directory.

**What each crash leaves, and the fix:**

| Crash during | State left | Recovery |
|---|---|---|
| A put's append | A torn record at the end of the journal | Readers stop at the first incomplete or bad-CRC record, so they are unaffected. The next writer **truncates the journal back to the last good record** before appending. This is required: records appended after the garbage would be invisible, because readers stop there. The put was never acknowledged, so the client sees a failure and can retry. |
| Compaction, before the day-file rename | A stray temp file; the old day file and journal are intact | The next writer deletes stale temp files and compacts again. Nothing is lost. |
| Between the day-file rename and the journal reset | The new day file at generation N+1; the old journal still at generation N | Readers ignore journal records whose generation does not match the day file: those records are already in the day file. The next writer sees the mismatch and replaces the journal with an empty one at generation N+1. This is what the generation number is for. |
| Corruption inside the journal (a disk fault, not a crash) | A bad record followed by good ones | Readers stop at the bad record and log a warning. `SpdbCheck` reports it. `SpdbCompact --salvage` resynchronises on the record magic number and length, recovers the good records after it, and compacts. |
| Corrupt or missing day file with a journal | Journal records of the day file's generation with no readable day file | Only possible from a disk fault or manual deletion, since a day file is replaced only by an `fsync`ed rename. Readers return the journal data and warn. `SpdbCheck` reports it; `SpdbCompact --salvage` builds a day file from the journal alone. |

**When recovery runs:**

* **Automatically, in the writer.** Whenever a writer takes the directory
  write lock for a day, before its first put or compaction on that day, it
  deletes stale temp files, validates and truncates the journal tail, and
  resolves any generation mismatch. This costs a directory listing and a
  read of the journal tail.
* **Never in readers.** Readers hold no lock and may be on read-only mounts,
  so they only tolerate the states above; they do not repair them.
* **By tool.** `SpdbCheck` checks a directory without changing it.
  `SpdbCompact` repairs and compacts directories whose writer has stopped,
  with `--salvage` for the corruption cases.

The crash tests (§8, item 3) kill writers at each of these points, with
readers running, and check that no reader fails and no acknowledged put is
lost or applied twice.

## 6. 64-bit

| Item | Today | After |
|---|---|---|
| Times on disk | `ti32` | `int64` nanoseconds since the start of the file's day (§4.7) |
| Payload offsets and lengths on disk | `ui32` | `int64` |
| Day-file byte counts | `si32` | none needed (dimension lengths) |
| In-memory refs | `chunk_ref_t` (32-bit) | new `Spdb::ChunkRef64`; `chunk_t` with `int64` times and `size_t` len |
| `addPutChunk(int chunk_len)` | `int` | `size_t` overload; the `int` version stays |
| `getChunkRefs()`/`getAuxRefs()` | return the 32-bit structs | stay for compatibility (values checked and clamped, with a warning); `getChunkRefs64()` added; the 14 callers migrated |
| Wire (`DsSpdbMsg`) | `ti32` refs, `si32` time list | 64-bit ref and time-list parts added, written **only when the values do not fit** in the legacy layout. This is the approach of the LdataInfo work on `ldatainfo-devel`, which is built on the 64-bit FMQ now in master: `GenericQueue` writes the pre-64-bit trigger layout when the values fit (f2957d4ba). Old clients, including Jazz, keep working until 2038 |
| Payload structs | mostly `si32` times | unchanged in the legacy bytes. NetCDF stores the times as `int64`. New 64-bit payload variants are per-product work, needed only where a product must outlive 2038 in binary form |

`data_type`/`data_type2` stay `int32`. They are keys, not quantities, and
changing them would break every hash user.

---

## 7. What the upgrade touches, by area

From [SpdbUsage.md](SpdbUsage.md):

| Area | Change |
|---|---|
| `libs/Spdb` `Spdb.cc` | split into logic + `SpdbStore`; legacy backend; NetCDF backend; codec registry |
| `libs/Spdb`, `libs/rapformats` product classes | codecs for the tier-1/2 types (new files; the product classes stay as they are) |
| `DsSpdbMsg` | hardening (phase 0); 64-bit parts (phase 6) |
| `DsSpdbServer`, translators | bug fixes (phase 0); otherwise unchanged, because they call `Spdb` |
| ~150 apps | none |
| `SpdbQuery`, `spdb_merge` and other tools | `spdb_merge` fixes; new `SpdbConvert`, `SpdbCompact`, `SpdbCheck` |
| Janitor | must not gzip `.spdb.nc` day files (they are already compressed) and must treat `.spdb.nc` + `.spdb.jnl` as a pair |
| `push_spdb_files_ftp.py` | learn the new file names |
| Jazz | none until the wire changes; it must learn the 64-bit parts before 2038 or before the server upgrade replaces the protocol |
| Lucid, CIDD | none (they go through translators) |

---

## 8. Testing strategy

### 8.1 Test corpus

Real archives are the reference. A read-only corpus of legacy SPDB
directories is kept at `/data/dixon/spdb_test_corpus` (2.6 GB, 30 sets,
built 2027-01-01, deduplicated from the 115 SPDB directories found on local
disk). Tests find it through `SPDB_TEST_CORPUS`; tests that need it are
skipped when it is unset, so the repository never holds large data. The
corpus `MANIFEST` (also in `codebase/libs/Spdb/test/corpus_MANIFEST.tsv`)
lists every set with its source, product, days, sizes, chunk counts, type
counts and aux use. A set is copied elsewhere before anything writes to it.

| Set(s) | ID | Days | What it exercises |
|---|---|---|---|
| `ltg/nldn_convstrat` | 200 | 103 (2015), 1.8 GB | Batch pattern C; chunks mean 12.5 kB, max 47 kB; real-time put rate (~1,400 puts/day); a `19700101` file with a time-0 chunk |
| `ltg/nldn_lucid_test`, `ltg/gcc_uaerep`, `ltg/lucid_precip` | 200 | 1 each | Other networks and chunk sizes. All four lightning sets are `LTG_extended` |
| `stn/gauge_lucid` | 101 | 1, 112 MB | 163,000 chunks/day, 1,139 stations; **every chunk has stored compression and a tag** (the only set that exercises the aux fields); index size and performance |
| `stn/surface_lucid` | 101 | 1 | 94,000 chunks, 660 stations, compressed and tagged |
| `stn/metar_lucid_test` (2015), `stn/metar_lucid` (2022) | 101 | 1 each | The 2015 set **mixes compressed and uncompressed chunks** |
| `stn/spol_temp` | 101 | 9 | Small, simple, several consecutive days |
| `sndg/ruc_pecan` | 301 | 104 | 26 sites; overwrites (12.8 MB fragmented); **22 time-0 chunks** in `19700101`; an empty day file |
| `sndg/gfs_uaerep`, `sndg/uae`, `sndg/era5_*`, `sndg/vad_leosphere` | 301 | 1–4 | Other sources; varying level counts (UAE); VAD profile |
| `acposn/mexico` | 20001 | 109 (1996–98) | 24-byte `ac_posn_t`; uses `data_type2` |
| `acposn/titan`, `acposn/uaerep`, `acposn/projdir` | 20001 | 1–3 | **96-byte `ac_posn_wmod_t` stored under ID 20001**: the codec must detect the variant from the length; up to 17,000 chunks/day |
| `ascii/ac_posn_titan`, `ascii/ac_posn_uaerep` | 50 | 1–3 | Tier 3 text |
| `tstorms/mexico` | 20020 | 218 (1996–98) | Old TITAN era; an empty day file |
| `tstorms/uae`, `tstorms/uae_merge`, `tstorms/titan_2025`, `tstorms/titan_mosaic`, `tstorms/refl_fcst_test` | 20020 | 1–2 | Current TITAN; merged and mosaic products; the in-repo test data |
| `genpt/spol_rhi` | 60 | 1 | The only GenPt set |
| `spectra/kftg`, `spectra/koun` | 20602 | 1 each, 109 and 369 MB | Tier 4 bytes stress: 300–470 kB chunks, one `data_type2` per ray |

Two sets of days are complete displays for Lucid testing:
`lucid/precip` 2022-06-08 (gauge, surface, METAR, lightning, GenPt) and
`uaerep` 2026-10-15 (aircraft, lightning, GFS soundings, two TITAN sets).

### 8.2 Corpus gaps: data sets still to find

No local data exists for these products. Each needs at least one real day
(ideally several consecutive days, from a real-time system) before its
codec can be tested:

| Product | ID | Why it matters | Likely source |
|---|---|---|---|
| XML | 55 | Tier 3 first; monitoring and calibration records; the XML-to-`timeSeries` codec later | `TsStatusMonitor`, radar status or calibration monitoring on an operational radar |
| GenPoly | 80 | CF polygon geometry (pattern B), many writers | polygon products, `AdvectPolygon`, precip or threat areas |
| SIGMET/AIRMET | 203 | Geometry plus text; forecast positions as extra parts | aviation weather ingest (`Sigmet2Spdb` and similar) |
| Boundaries (BDRY) | 300 | Multipart lines, forecast positions | `Colide` or boundary detection output |
| Sounding 302 (`Sndg`) | 302 | The target sounding schema (decision 7); no 302 data exists locally at all | any `Sndg` writer; radiosonde ingest on a newer system |
| `LTG_strike` | 200 | The older lightning variant; every local lightning set is `LTG_extended` | an older lightning archive |
| `ac_posn_wmod` under its own ID | 20003 | The same struct as the 96-byte 20001 chunks, under the intended ID | aircraft tracking with weather-modification fields |
| `ac_georef` | 20004 | Trajectory with 64-bit times; none in the corpus | aircraft or mobile radar georeference output (e.g. from `Iwrf` or CfRadial georef streams) |
| PIREP/AIREP | 20010 (`Airep2Spdb` also writes here) | Pattern A point reports with text | aviation report ingest |
| TAF | 205 | Tier 3 text | aviation ingest |
| Hydro stations | 500 | Station time series with a different struct | hydrology projects |
| Radar power and sweep statistics | 20601, 20600 | Tier 2 table | radar monitoring |
| VerGrid regions | 20500 | Tier 2 table | verification runs |
| Symprod stored in SPDB | various | Tier 4 bytes; checks that stored Symprod is returned byte-for-byte | any product stored already rendered |
| Forecast data with `lead_time_storage` set | any | Lead time in `data_type` or `data_type2`; no corpus set uses it | model-derived products (e.g. soundings or GenPt from a forecast) |

The search for these is with the user (2027-01-01). New sets are added to
the corpus with the inventory tool and recorded in the `MANIFEST`.

### 8.3 Test layers

1. **Synthetic tests in the repository** (`codebase/libs/Spdb/test`, built
   with `-DLROSE_BUILD_TESTS=ON`, run by `ctest`): `SpdbTestLocal` and
   `SpdbTestServer`, extended in every phase. The golden mode test below
   joins them.
2. **Golden mode test (`SpdbModeTest`)** before any backend work. It
   generates deterministic chunks covering every put mode (duplicates,
   overwrite smaller and larger, once, add-unique (including duplicates that
   differ only in spare or padding bytes, §4.5), erase by type and by
   wildcard), then runs every get mode with every type-filter, unique and
   write-time combination. The expected results are recorded from the
   current code. The same test then runs against each backend, locally and
   through `DsSpdbServer` and one translator.
3. **Read regression on the corpus** (`spdb_regress.py`): `SpdbQuery` from a
   reference install and a candidate install, over every corpus set and
   every get mode (times, header, time lists, latest; for three sample days
   interval with and without refs-only, `data_type`, `data_type2` and
   unique, exact, closest, before, after with `respect_zero`, valid, latest
   with a type; midnight-crossing windows; epoch-day cases), with request
   times and types taken from real chunks. Every difference must be
   explained by an intended change. This is run for every phase, and once
   NetCDF exists it compares legacy directories with their converted copies:
   **the same reads must give the same answers on both formats.**
4. **Codec round trips** on the corpus: convert legacy → NetCDF → legacy and
   compare chunk by chunk, with an allow-list of known differences per
   codec. `SpdbCheck` runs on every converted directory.
5. **Servers and translators**: the read regression through
   `DsSpdbServer`, and Symprod output compared old against new for
   `Tstorms2Symprod`, `AcTrack2Symprod`, `Ltg2Symprod` and the station and
   sounding translators.
6. **Real-time replay, crash and concurrency tests**: a replay tool puts an
   archived day with its original timing, sped up 10–100× (NLDN, gauges,
   aircraft), while readers poll with LATEST and INTERVAL, compaction runs,
   and writers are killed at each point in §5.9. Pass: no reader errors,
   and no acknowledged put lost or applied twice.
7. **CF compliance**: run the CF checker (`cfchecks`/`compliance-checker`)
   on one day file per codec, and open each in xarray.
8. **Performance**: bytes on disk, index read, interval and LATEST gets, put
   rate and compaction time, legacy versus NetCDF, on the gauge and NLDN
   days, spectra and aircraft.
9. **Displays**: Lucid on the two display days (§8.1), first reading legacy
   files through the new code, then NetCDF.

### 8.4 Phase 0 result (2027-01-01)

`spdb_regress.py` with master (`~/lrose`) as the reference and
`spdb-devel` (`~/lrose-spdb`) as the candidate: 868 cases over the 30
sets, 826 identical. All 42 differences are intended:

* **12 time lists with a minimum interval** (C11): the master outputs match
  the old per-day rule exactly and the new outputs match the new rule,
  checked by recomputing both from the full time lists.
* **30 `-mode header` cases**: `Spdb::printHeader()` never set its
  directory, so `SpdbQuery -mode header` always failed on master. Found by
  this regression and fixed on `spdb-devel`.

Error output was identical for every case, and total run time was the same
(100 s against 98 s). The corpus has no case where the new `getLatest`
look-back (C6) changes an answer, because every sample type also occurs
within a day of the latest time.

---

## 9. Phases

| Phase | Content | Format change? |
|---|---|---|
| **0. Legacy fixes** | Security fixes in `DsSpdbMsg::disassemble` and `doMsgPut` (validate `n_chunks`, offsets and lengths against the parts; bounded decompression); reject absolute or `..` param paths and stop param files from setting commands; path confinement on GET. Storage fixes C1, C2, C4, C5, C6, C10, C11, C12, C13. Server bugs: FIRST_AFTER `respect_zero_types`, translator TIME_LIST, `data_type_select` crash, refs-only translator crash. `spdb_merge` fixes. Like the server privilege fix, small fixes can be cherry-picked to master. | No |
| **1. Refactor and tests** | `SpdbModeTest`; split `Spdb` into logic + `SpdbStore`; legacy backend behind it; 64-bit in-memory refs; `_spdb_info.json` summary; the P1/P2 fixes. Must pass the golden test unchanged. | No |
| **2. NetCDF container** | `SpdbStoreNc` with the chunk index, tier 3 and tier 4 only, journal and compaction, automatic reading, `SPDB_WRITE_FORMAT`, and `SpdbConvert` (both directions), `SpdbCompact` and `SpdbCheck`. **Every product can now be stored in NetCDF.** | Opt-in |
| **3. Real-time trial** | Run NetCDF writers in parallel with legacy ones on real feeds (for example the 48-hour KFTG setup used for TitanDP, plus lightning and station feeds); compare; measure. Janitor and script updates. | Opt-in |
| **4. CF codecs** | Tier 1 and 2 codecs in priority order: station reports/WxObs, lightning, soundings, aircraft, TITAN storms, GenPt, GenPoly, SIGMET/AIRMET, BDRY; then the monitoring XML. Each has its own round-trip and CF-checker tests. | Codec by codec |
| **5. Default switch** | `SPDB_WRITE_FORMAT` default becomes `NETCDF`. The legacy writer stays available through `SPDB_WRITE_FORMAT=LEGACY` for one release, then is removed. **The legacy reader stays permanently** for archives. | Default |
| **6. Wire 64-bit** | 64-bit `DsSpdbMsg` parts (only when needed); Jazz update. Or, if the server upgrade lands first, fold this into its new protocol. | Wire |
| **7. Cleanup** | Move `SoundingPut` from SNDG 301 to 302. Remove the orphan `DsSpdbServer.hh`, `SpdbMultSim`, and the forwarding `ds_spdbp_*.msg` files nothing reads. | No |

Phases 0 and 1 are worth doing even if the NetCDF work were to stop there.

---

## 10. Relation to the server upgrade

* The server plan replaces `DsSpdbMsg` with a new request format. With
  NetCDF day files, the new server could offer typed records (JSON) or NetCDF
  subsets directly, not just legacy chunk bytes. Clients like Jazz could then
  stop decoding binary payloads.
* The Symprod translators keep working unchanged through phases 0–5. Whether
  Symprod itself should be replaced (for example by GeoJSON) is a separate
  question for the server plan.
* The security fixes in phase 0 are needed whatever happens to the protocol,
  because the current servers will run for years yet.

---

## 11. Alternatives considered

| Option | Why not (as the primary design) |
|---|---|
| Opaque blobs only, in NetCDF | Simple, but the data stays unreadable without LROSE and compresses poorly. Kept as tier 4 and as the phase 2 starting point |
| NetCDF-4 updated in place | Crash corruption of whole files, no safe concurrent reads, poor chunking (§5.1). Appending in the file is still possible with a classic-format file for the current day (§5.4) |
| Whole-file rewrite per put | Correct, but O(day) per put: ~12 GB/day of writes for NLDN. It remains a sensible mode for low-rate products, and the journal design reduces to it when the compaction threshold is one record |
| SQLite (index or whole store) | Good concurrency and queries, but a new dependency and a format the LROSE community does not otherwise use; not CF |
| Zarr | Cloud-friendly, but immature C/C++ support in LROSE's stack. Could be added later as a third `SpdbStore` |
| CF aggregation (§2.8) as the on-disk structure | Useful as an *optional* multi-day view for external users (an `SpdbAggregate` tool), but not needed for SPDB's own access |

---

## 12. Decisions and open questions

### 12.1 Settled, 2027-01-01

| # | Question | Decision |
|---|---|---|
| 1 | File names | `YYYYMMDD.spdb.nc` day files, `YYYYMMDD.spdb.jnl` journals (§4.1, §5.2) |
| 2 | Root group or `/spdb` group | Root group; SPDB index variables prefixed `spdb_` (§4.1, §4.2) |
| 3 | Journal `fsync` | `fdatasync` after every put by default; a parameter can relax it to an interval (§5.2) |
| 4 | Who compacts | The writer, at thresholds (~1,000 records, 16 MB, 10 minutes) and at day end; `SpdbCompact` for stopped writers; no daemon. To be reviewed after the real-time trials (§5.2) |
| 5 | Byte identity | Same values after `disassemble` is enough; spare and padding bytes are zeroed. AddUnique compares normalized chunks (§4.5) |
| 6 | Product IDs to retire | None. All existing IDs stay, including those with no current writer (see below) |
| 7 | SNDG 301 vs 302 | One profile schema based on 302; each chunk's original format is kept so 301 readers still get 301; `SoundingPut` moves to 302 in phase 7 (§4.4) |
| 8 | GenPt mixed fields | Union of fields, with fill values; long format only above ~64 fields (§4.4) |
| 9 | CF standard names | Use them where they exist; eventually users can set or override them per variable (§4.6) |
| 10 | Compression | zlib level 4 + shuffle; no zstd for now (§4.6) |
| 11 | Python access | Read compacted files directly; no Python journal reader for now (§5.7) |
| 12 | Legacy writer | Available via `SPDB_WRITE_FORMAT=LEGACY` for one release after the default switch, then removed; legacy reader kept permanently (§9) |
| 13 | Time representation | One `int64` per time, in nanoseconds since the start of the file's UTC day (for example `nanoseconds since 2025-03-21T00:00:00Z`), for index and payload times alike (§4.7) |
| 14 | Recent data before compaction | A separate binary journal, `YYYYMMDD.spdb.jnl` (§5.2), not a CDF-5 current-day file (§5.4). Reads combine the day file and journal with put-mode replay (§5.8); crash recovery as in §5.9 |

**No product IDs are retired** (decision 6). Every ID in
`Product_defines.hh` stays, used or not: each one documents a product that
was useful in the past, and the list is too short for removal to simplify
anything. An ID without a codec is stored in tier 4 (§4.3), so keeping it
costs nothing.

### 12.2 Still open

1. **Time-0 chunks in archives.** Real directories hold chunks with
   `valid_time` 0 in a `19700101` day file (22 in `sndg/ruc_pecan`, 1 in
   `ltg/nldn_convstrat`, §8.1). Phase 0 rejects new puts at time 0, but
   reads still return them. Conversion needs a rule: convert them as they
   are into a `19700101.spdb.nc` and have `SpdbCheck` report them
   (suggested), or drop them with a report.

The former open question, where new data goes before compaction, was
settled as decision 14 (binary journal).
