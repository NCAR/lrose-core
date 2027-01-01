# SPDB code review

Branch `spdb-devel`, from master 5c309ea67, 2027-01-01. Paths are relative to
`codebase/` unless they say otherwise.

This review supports the SPDB upgrade plan ([SpdbUpgradePlan.md](SpdbUpgradePlan.md)).
It covers the core storage layer in detail. It summarizes the two companion
documents:

* [SpdbServerReview.md](SpdbServerReview.md): the wire protocol, `DsSpdb`,
  `DsSpdbServer`, the Symprod translators and the security findings.
* [SpdbDataTypes.md](SpdbDataTypes.md): a catalogue of every product ID, its
  payload layout, its users and a proposed NetCDF mapping.

Nothing here was run. The findings come from reading the code, plus index
statistics gathered from SPDB data on local disk (section 3).

---

## 1. What SPDB is

SPDB (Symbolic Product Data Base) stores non-gridded products: station
observations, soundings, lightning, aircraft positions, TITAN storms, polygons,
SIGMETs, XML monitoring records and more. The library does not interpret any
product. It stores *chunks*: opaque byte buffers, each tagged with:

| Field | Type on disk | Meaning |
|---|---|---|
| `valid_time` | `ti32` | Primary key; chunks are kept sorted on it |
| `expire_time` | `ti32` | End of validity, used by VALID gets |
| `data_type` | `si32` | Secondary key: station ID hash, callsign hash, subtype, or lead time |
| `data_type2` | `si32` | Tertiary key |
| `write_time` | `ti32` (aux) | When the chunk was stored; supports "as of" gets |
| `compression` | `ui32` (aux) | Stored compression (none, gzip, bzip2) |
| `tag` | `char[24]` (aux) | Free text |

Products are encoded and decoded by classes in `libs/rapformats` and
`libs/Spdb` (`WxObs`, `Sndg`, `GenPt`, `GenPoly`, `LTG`, `ac_posn`,
`tstorm_spdb` and about 40 others). By convention every payload is big-endian.

### 1.1 Layers

| Layer | Code | Role |
|---|---|---|
| Storage | `libs/Spdb/src/Spdb/Spdb.cc` (4289 lines) | Day files, locking, put modes, get modes, type filtering |
| Client | `libs/Spdb/src/DsSpdb/DsSpdb.cc` | Subclass of `Spdb`. Works locally, or sends `DsSpdbMsg` to a server, depending on the URL |
| Wire | `libs/Spdb/src/DsSpdb/DsSpdbMsg.cc` | PUT/GET/RETURN messages |
| Threaded client | `DsSpdbThreaded` | pthread wrapper, used only by `SpdbQuery` |
| Input iterator | `DsSpdbInput` | Archive and real-time time iteration |
| Servers | `apps/dsserver/src/DsSpdbServer`, 21 `*2Symprod` translators | Native gets, puts and forwarding; conversion to Symprod vector graphics for displays |
| Product classes | `libs/rapformats`, `libs/Spdb/src/*` | Encode and decode payloads |

A database is a directory holding one product (one `prod_id` and label), a
`_latest_data_info` file, a `_lock` file, optional per-directory server param
files, and one pair of files per UTC day.

---

## 2. On-disk format (version 1.1)

**SPDB already uses daily files**: `YYYYMMDD.indx` and `YYYYMMDD.data`
(`Spdb.cc:2090-2100`). The upgrade keeps that split and only changes what is
inside each file.

### 2.1 Index file

| Section | Size | Content |
|---|---|---|
| `header_t` | 6144 bytes | `prod_label[64]`; 80 `si32`: version, `prod_id`, `n_chunks`, `nbytes_frag`, `nbytes_data`, `max_duration`, start/end of day, start/end valid, `earliest_valid`, `latest_expire`, `lead_time_storage`, 66 spares; then `minute_posn[1440]` |
| `chunk_ref_t[n]` | 24 bytes each | valid, expire, data_type, data_type2, `ui32 offset`, `ui32 len` |
| `aux_ref_t[n]` | 48 bytes each | write_time, compression, 4 spares, `tag[24]` |

Everything except the label and tags is stored big-endian.

### 2.2 Data file

This is the chunk payloads, appended. An overwrite reuses the old slot if the
new chunk fits; otherwise it appends and the old slot becomes "fragmented"
bytes. On close, the writer defragments if there is more than 10 kB of
fragmentation and it is over 5%, or if fragmentation is over 30%
(`Spdb.cc:4107`).

### 2.3 Time lookup

`minute_posn[m]` holds the position of the first chunk in minute `m` of the
day, or -1. A time search reads the whole index, jumps to the minute and scans
forward. A day's index is small (24 + 48 bytes per chunk), so this is fast. The
cost that matters is elsewhere (section 4.2).

### 2.4 Locking

There is one `_lock` file per directory, locked with `fcntl` (shared for
readers, exclusive for writers) plus `flockfile` (`Spdb.cc:2547`). Every get
and put holds the lock for its whole duration. Readers open `_lock` with
`"w+"`, so **a reader needs write permission on the directory**.

---

## 3. What real databases look like

These are index statistics for SPDB directories on local disk, produced by a
small script that reads the `.indx` files:

| Directory | Product | Days | Chunks/day (mean / max) | Chunk bytes (mean / max) | data_type values | Fragmented bytes |
|---|---|---|---|---|---|---|
| `mexico/spdb/tstorms` | TITAN_STORMS 20020 | 218 | 100 / 368 | 1076 / 7668 | 1 | 0 |
| `mexico/spdb/ac_posn` | AC_POSN 20001 | 109 | 1280 / 5881 | 24 / 24 | 1 | 0 |
| `titan/data/spdb/ac_posn` | AC_POSN 20001 | 3 | 6502 / 16873 | 96 / 96 | 4 | 0 |
| `pecan/spdb/sounding/ruc` | SNDG 301 | 104 | 513 / 624 | 1572 / 2848 | 26 | 12.8 MB |
| `convstrat/spdb/ltg/nldn` | LTG 200 | 103 | 1343 / 1417 | 13021 / 75360 | 1 | 224 kB |
| `spol_temp` | STATION_REPORT 101 | 9 | 113 / 147 | 371 / 390 | 1 | 127 kB |

What this shows:

* **Per-chunk overhead is large for small products.** An `ac_posn` chunk is 24
  bytes of payload and 72 bytes of index.
* **Lightning chunks batch many strikes** (one buffer per write, ~13 kB). The
  natural NetCDF record is the strike, not the chunk.
* **Soundings are overwritten often**, so fragmentation adds up: 12.8 MB in
  the RUC directory.
* One NLDN directory has a `19700101.indx`: a chunk was stored with time 0.
  Nothing validates times on put.
* No directory uses stored chunk compression.

---

## 4. Findings in the storage layer (`Spdb.cc`)

Severity: **H** = data loss, corruption or a crash in normal use;
**M** = wrong results or a significant performance cost; **L** = minor.

### 4.1 Correctness and robustness

| # | Sev | Finding |
|---|---|---|
| C1 | H | **Lock failures are ignored.** `put()`, `erase()` and every `get*()` call `_setLock()` and discard the return (`Spdb.cc:398, 447, 476, …`). `_setLock` opens `dir/_lock` *before* `_openFiles` creates the directory, so the first put into a new directory always runs unlocked. A reader in a read-only directory also runs unlocked, so `SPDB_ALLOW_NO_LOCK` has no real effect. |
| C2 | H | **fcntl locks do not exclude within one process.** Two `Spdb` objects in the same process (threads, or `DsSpdbThreaded`) get no mutual exclusion from `fcntl`. Worse, POSIX releases *all* of a process's locks on a file when *any* descriptor for it is closed. `flockfile` only serializes stdio on one `FILE*`. |
| C3 | H | **No crash safety.** The index is rewritten in place at close (`_writeIndxFile`, `Spdb.cc:2480`) with no temp file, no rename and no `fsync`. A crash or kill during a put can leave an index whose refs point at data that was never written, or a truncated ref array. `_readChunkRefs` trims `n_chunks` to what it could read (`:3403`), which recovers a truncated file, but not one with inconsistent refs. |
| C4 | H | **Defrag drops chunks without fixing the header.** If `_readChunk` fails for a chunk, `_defrag` leaves that chunk out of the new ref buffers but does not reduce `_hdr.n_chunks`, `nbytes_data` or `minute_posn` (`Spdb.cc:4150-4205`). `_writeIndxFile` then writes `n_chunks` refs from a shorter buffer: it reads past the end of the buffer, and the minute index is wrong from then on. The rename of the new data file also happens before the index is written, so a crash between the two leaves every offset wrong. |
| C5 | M | **`_setEarliestValid` creates empty future files.** For any chunk whose expire time is on a later day, it opens up to 3 following days in `WriteMode` (`Spdb.cc:3580`). That *creates* empty `.indx`/`.data` pairs for future days. It does this once per chunk, so a batch put of many long-lived chunks opens several files for each one. |
| C6 | M | **`getLatest` with a data type only looks back one day.** `_getLastValid` takes the latest time from `_latest_data_info` and searches `[latest − 1 day, latest]` for the type (`Spdb.cc:1267`). A station that last reported 25 hours ago is reported as having no data. |
| C7 | M | **VALID misses products when the request day has no file.** `_getValid` takes `earliest_valid` from the request day's header and returns 0 chunks if that day's file does not exist (`Spdb.cc:1683`). A product valid from yesterday into today is found only if something was also written today. The look-back is also capped at 3 days (C5). |
| C8 | M | **One bad chunk fails the whole get.** A failed seek or short read in `_readChunk` aborts `_getInterval`/`_getValid` with -1 and throws away everything already read. |
| C9 | M | **Stored compression is detected by sniffing the payload.** `_readChunk` decompresses whenever `ta_is_compressed(chunk)` is true (`Spdb.cc:3550`), regardless of `aux.compression`. A payload that happens to begin with a toolsa compression magic number is "decompressed". |
| C10 | M | **No validation of index values.** `n_chunks`, `offset` and `len` come straight from the file and size allocations and reads (`_readChunkRefs`, `_readChunk`). A corrupt or hostile index can trigger a 4 GB allocation. |
| C11 | M | **No validation of put times.** Time 0 (see section 3), negative times and far-future times are accepted. `valid_time % 86400` for a negative time gives a negative minute index, which is an out-of-bounds write to `minute_posn`. |
| C12 | L | `chunk.tag = aux->tag` (`Spdb.cc:1945`) reads past the 24-byte field when the tag has no NUL. |
| C13 | L | `_setLock` leaks the `FILE*` when `fopen` succeeds but locking fails (`Spdb.cc:2566-2580`). In a long-running server that leaks one descriptor per failed request. |
| C14 | L | A failed `rb+` open falls back to read-only with a `cerr` message, then the put fails later with a less clear error (`Spdb.cc:2201`). |
| C15 | L | `setProdId()` is documented as a get filter but is not implemented (see also the server review). |

### 4.2 Performance

| # | Sev | Finding |
|---|---|---|
| P1 | M | **Every INTERVAL, VALID and LATEST get scans the whole directory.** `_getFirstAndLastTimes` runs `readdir` over the directory, `stat`s the index and data file for every day, then opens the first and last day files (`Spdb.cc:1083`). It runs on *every* get, so a 10-year directory costs about 7300 `stat` calls per request. This is probably the biggest avoidable cost in SPDB reads. |
| P2 | M | **INTERVAL walks empty days from the requested start, not the first data day.** `_getInterval` clamps `time1` but starts its loop at `start_time` (`Spdb.cc:1607`). A request from 1970 to now tries to open about 20,000 day files. |
| P3 | M | **Every put rewrites the whole index**, and a batch put that alternates between days closes and rewrites each day's index on every change of day (`_checkOpen`, `Spdb.cc:2396`). |
| P4 | L | `_getValid` scans to the end of each day instead of stopping at `valid_time > request_time`. |
| P5 | L | Inserting a chunk out of order shifts the ref arrays and the minute index: O(n) per insert, O(n²) for an unsorted batch. |

### 4.3 32-bit limits

| Item | Limit | Where |
|---|---|---|
| All times (`valid`, `expire`, `write`, header times) | signed 32-bit: January 2038 | `Spdb_typedefs.hh`, `DsSpdbMsg` |
| Chunk `offset` and `len` | `ui32`: 4 GiB per day file and per chunk | `chunk_ref_t` |
| `nbytes_data`, `nbytes_frag`, `n_chunks` | `si32`: 2 GiB per day file | `header_t` |
| `chunk_t::len`, `addPutChunk(int chunk_len)`, `int` offsets in the get buffers | 2 GiB | `Spdb.hh` |
| Server reply lengths, `int dataLen` sums | 2 GiB | `DsSpdbServer.cc` (server review §4) |
| `TIME_LIST_PART` | `si32[]` times | `DsSpdbMsg` |
| Payload times | mostly `si32`/`ti32` | most rapformats structs (data-type catalogue §3) |
| Fixed strings | callsign 12, station label 8, tag 24, prod label 64 | various |

The public API exposes the on-disk structs directly: `getChunkRefs()` and
`getAuxRefs()` return `chunk_ref_t*` and `aux_ref_t*`. Any caller that uses
them inherits the 32-bit layout. Moving to 64 bits therefore needs a new
in-memory ref type and a way to migrate those callers. The usage survey (§7)
counts them.

### 4.4 Design observations

* The get-mode logic (closest, first-before/after, unique, type filters, write
  time) is mixed into the file-access code. A second backend is only practical
  if the file access is pulled out behind an interface first.
* `minute_posn` is redundant with a sorted `valid_time` array. A binary search
  is as fast and needs no maintenance.
* Fragmentation and defrag exist only because the design updates in place. A
  write-once day file (rewritten whole, then renamed into place) removes the
  problem along with C3 and C4.

---

## 5. Server and wire protocol (summary)

Full detail: [SpdbServerReview.md](SpdbServerReview.md). The points that matter
most:

* **Memory-safety holes in PUT handling.** `DsSpdbMsg::disassemble` copies the
  ref, aux and data parts without checking them against `info.n_chunks` or
  against each other. `DsSpdb::doMsgPut` then passes the wire `n_chunks` and
  the chunk offsets and lengths to `_addPutChunks` (`DsSpdb.cc:443-462`). A
  malformed PUT reads past the server's buffers and **writes server heap
  memory into the database**, where a later GET can read it back. Forwarding
  reaches a second overflow in `assemble()`. Decompression trusts the embedded
  length header. I confirmed the missing checks in the code.
* **Remote command execution path.** A URL can name an absolute param file.
  That file overrides the server params, including `localfile_command`, which
  the server runs through `safe_system` (`DsSpdbServer.cc:140-157, 1010`). I
  confirmed this path in the code. Combined with any way to place a file on
  the server (for example `DsFCopyServer`), it is remote execution as the
  server user. GETs are never path-confined: `urlIsSecure` is checked only on
  PUT.
* **Correctness bugs.**
  * `assembleGetFirstAfter` never sends `respect_zero_types`, so local and
    remote FIRST_AFTER can give different answers.
  * The translators return an empty TIME_LIST. Lucid works around this.
  * The server's min/max `data_type_select` crashes the child process on an
    empty result.
  * A refs-only GET to a translator crashes.
  * Forwarded puts report success before they are written.
* **Thread-safety bugs in `DsSpdbThreaded`.**
* **The contract a new backend must keep** is listed in server review §6. The
  upgrade plan adopts it as its compatibility requirement.

## 6. Data types (summary)

Full detail: [SpdbDataTypes.md](SpdbDataTypes.md).

* There are about 60 product IDs in `Product_defines.hh`. **About half have no
  writer in lrose-core** or belong to finished projects (WSDDM, Wyndemere,
  Taiwan, UAE). All IDs are kept (plan §12, decision 6); those without a
  codec are stored through the generic raw-bytes path.
* The high-value types fit CF well:
  * station reports and `WxObs`: `timeSeries`
  * lightning: `point`
  * aircraft position and georef: `trajectory`
  * soundings (301/302): `profile`
  * `GenPt`: `point` or `profile`
  * `GenPoly`, SIGMET/AIRMET and boundaries: CF geometries
  * TITAN storms: `point` plus a polygon geometry
* XML and ASCII products (ID 55 is the most widely written, by the monitoring
  apps), TAF, METAR text and Symprod are best stored as text or opaque bytes.
* **The payload does not always hold its own time or ID.** `ac_posn_t` has no
  time field, and many products rely on `valid_time` or on `data_type` holding
  a hashed station ID or callsign. Every NetCDF schema must keep the chunk
  header columns.
* `data_type` hashes: `hash4CharsToInt32` and `hash5CharsToInt32` can be
  reversed (with truncation to 4 or 5 characters). The `ac_data` and `PosnRpt`
  hashes cannot.
* Almost no payload has a version number. Formats changed by adding spare
  fields, discriminators (cookies, message IDs, XML-or-struct detection) or
  new product IDs.
* ID 301 (`SNDG`) is marked deprecated but `SoundingPut` still writes it from
  11 app directories.

## 7. Usage across the code base (summary)

Full detail: [SpdbUsage.md](SpdbUsage.md).

* **153 apps use SPDB.** By directory: ingest 34, dsserver 25, radar 23,
  spdb_utils 20, titan 20, Radx 11, others 20. About 65 only write, about 59
  only read (22 of those are Symprod translators), and 28 do both.
* **Every file access goes through `Spdb`.** `DsSpdb` reads locally or sends
  a message, depending on the URL, and both server types end up in `Spdb`
  through `DsSpdb::doMsgGet`/`doMsgPut`. Nothing outside `libs/Spdb` opens
  `.indx`/`.data` files (I checked this with grep as well). The only script
  that knows the file names is `apps/scripts/src/push_spdb_files_ftp.py`.
* **The API leaks the disk layout.** 14 files outside the library use
  `getChunkRefs()`/`getAuxRefs()`, which return the 32-bit on-disk structs;
  65 use `getChunks()`.
* **About 60 writers rely on the default overwrite mode**, and about 60 apps
  hash station IDs into `data_type`.
* **The biggest modern use** is the radar monitoring and calibration apps,
  which write XML chunks (ID 55) and read them back with `getClosest`.
* **Display clients.** Lucid and CIDD go through Symprod translators, using
  getValid, getFirstBefore, getInterval and compileTimeList. HawkEye does not
  use SPDB. Jazz has its own Java implementation of `DsSpdbMsg`. It assumes
  32-bit times, does not parse the aux parts, and decodes METAR, TAF, PIREP,
  GenPt and sounding chunks itself. A file-format change does not affect
  Jazz; a wire change does.
* **`apps/spdb_utils`.** 19 apps are built. `spdb_merge` has real bugs: it
  writes in overwrite mode, so chunks with the same time and types collapse
  to one; it takes the product ID from the second input even when that input
  is empty; and it drops the aux data. There is no tool to delete, repair or
  defragment a database. The main generic reader, `SpdbQuery`, lives in
  `apps/dsserver`.
* `DsTimeListTrigger` decides that a URL is SPDB if its path contains
  `/spdb/`.
