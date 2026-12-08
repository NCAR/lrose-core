# TitanDP - NetCDF IO layer design notes

Draft, 2026-12-07. Based on a review of:

- `libs/titan` binary IO: `TitanStormFile`, `TitanTrackFile`, `storm_v5.h`, `track_v5.h`
- the existing NetCDF work in `libs/titan`: `TitanData.hh/.cc` and `TitanFile.hh/.cc` (May-Aug 2025)
- `apps/titan/src/Tstorms2NetCDF`
- *TITAN Data Model - Storm and Track Properties in NetCDF* (2025/08/12)
- Dixon & Wiener (1993), JTECH 10, 785-797

---

## 1. Ground rules and prior art

**Ground rule:** the existing Titan headers, APIs, classes, libraries
and apps stay exactly as they are. TitanDP is entirely new code: a new
library and new apps. Nothing is merged or refactored in `libs/titan`.
The existing code is treated as prior art: algorithms and ideas may be
copied from it, but TitanDP does not link against it or extend it.

Existing NetCDF-related work in `libs/titan`, which TitanDP learns from
but does not build on:

| Piece | Status |
|---|---|
| In-memory C++ model, independent of the binary structs | **Exists**: `TitanData::StormParams`, `ScanHeader`, `StormGprops`, `StormLprops`, `StormDbzHist`, `StormRun`, `TrackHeader`, `SimpleTrackParams`, `ComplexTrackParams`, `TrackEntry`, with `setFromLegacy()` / `convertToLegacy()` |
| NetCDF read/write of the TitanData.pdf model | **Exists**: `TitanFile`, 5400 lines, with a `_isLegacyV5Format` branch in every method |
| Converter | **Exists**: `Tstorms2NetCDF`, built on `TitanFile` for both input (legacy) and output (nc) |
| Consumers of `TitanFile` | `PrintTitanFiles`, `EccoStats`, `TdataServer`, `Tstorms2NetCDF` |
| Titan itself | **Still uses** `TitanStormFile` / `TitanTrackFile` directly (`Area`, `Props`, `Identify`, `StormTrack`, `Tr*`), including friend access to `_header`, `_scan_index`, `_simple_params` |
| `storm_v6.h`, `track_v6.h` | Near-identical copies of v5 (new magic strings and extensions). Included by `storm.h`/`track.h` but **not used anywhere** |

**Recommendation:** don't rename `storm_v6.h` / `track_v6.h` to
`storm_DP.h` / `track_DP.h`. Those headers are C structs designed as
file layouts, and they live in `libs/titan`. Leave them untouched with
everything else. Instead, define the TitanDP in-memory model as new C++
classes in the new library (§3), generated from the schema (§3.2).
`TitanData` is a useful template for what those classes need to hold.

---

## 2. Lessons from the current `TitanFile`

None of these need fixing in `libs/titan`. They are pitfalls for the
new library to avoid.

### 2.1 Adding a property means editing about 8 places

To add one gprops field today you have to change:

1. the `TitanData::StormGprops` member
2. `StormGprops::initialize()` / `print()`
3. `setFromLegacy()` / `convertToLegacy()` (if applicable)
4. a `NcxxVar` member in `TitanFile::StormGpropsVars`
5. a `const std::string` name constant
6. `_setUpVars()` (type, dim, units)
7. `writeStormScan()` (`putVal`)
8. `_readGprops()` (`getVal`)

Each new DP property costs this much, and it is easy to miss a step,
for example by writing a field but never reading it back. This is the
main obstacle to "add properties as needed".

### 2.2 Writes go one element at a time

`writeStormScan()` calls `putVal` once per variable per storm.
`writeStormAux()` calls `putVal` four times per run
([TitanFile.cc:3134](../../codebase/libs/titan/src/file_io/TitanFile.cc:3134)).
These variables are chunked and deflated, so every call goes through
HDF5 chunk lookup and possibly a recompress. For large storms
(thousands of runs) over a busy day, this will dominate run time.
NetCDF IO should write whole columns: one `putVal(start, count, ptr)`
per variable per scan, or per file.

### 2.3 The binary file's layout leaks into the NetCDF model

The NetCDF layer copies the binary format's random-access tricks:

- `prev_entry_offset`, `this_entry_offset`, `next_entry_offset` and
  `next_scan_entry_offset` are linked lists over file positions.
- The API keeps cursor state (`rewindSimpleTrack`, `readTrackEntry`
  with `_first_entry`, `_prevEntryOffset`, `seekTrackEndData`) and
  reuses slots (`reuseComplexSlot`).
- Complex-track arrays are sparse arrays, sized `n_simple_tracks` and
  indexed by `complex_track_num`.

In the NetCDF implementation the entry index is already
`scan_first_offset[scan] + storm_num`
(`getScanEntryOffset()`). **Entry *i* and gprops row *i* refer to the
same storm.** The entries group is therefore a set of per-storm
tracking columns, and the linked-list offsets carry no information
that index arithmetic doesn't already give you.

### 2.4 Unlimited dimensions never shrink

`truncateData()` and `clearComplexSlot()` overwrite rows with fill
values, but the dimension keeps its size. That is why the data model
document has to say "logical length n, the dimension in the file may
be larger". For Python/xarray users this is a trap: they see rows of
fill values and must know to slice by `n_scans` or `sum_storms`.

### 2.5 Concurrent readers and crash safety (the biggest risk)

With the binary files, Rview, TitanServer and CIDD can read the day
files while Titan appends to them, coordinated by lock files.
NetCDF-4/HDF5 doesn't support that:

- HDF5 ≥1.10 takes a file lock when a writer opens the file. A reader
  then fails with "unable to lock file", unless
  `HDF5_USE_FILE_LOCKING=FALSE`, and without that lock a reader can see
  inconsistent metadata.
- If the writer is killed mid-write, the HDF5 file can be left
  unreadable. In a binary file you lose at most the last scan.
- NetCDF has no SWMR (single-writer/multiple-reader) mode.

For real-time use, this decides the design more than anything else.
§4 addresses it by splitting storms and tracks into separate files:
the storms file is append-only with a commit marker, and the tracks
file is rewritten whole and renamed into place each scan.

### 2.6 Smaller issues

- Offsets and counts in gprops are created as `nc_INT`
  ([TitanFile.cc:966-994](../../codebase/libs/titan/src/file_io/TitanFile.cc:966)),
  but the data model document says `int64`. `getScanEntryOffset()` and
  `writeTrackEntry()` also return `int`.
- `N_POLY_SIDES` (72), `MAX_PARENTS` / `MAX_CHILDREN` (8) and
  `MAX_NWEIGHTS_FORECAST` (10) are compile-time sizes. That is fine as
  NetCDF dimensions, but readers should take them from the file, not
  from the headers.
- The legacy/NetCDF branch in every method doubles the size of each
  function. That is the right call for a transition tool, but the new
  library has no legacy format to support (see §3.5).

---

## 3. Proposed architecture

### 3.0 New library and apps

| New piece | Suggested location | Depends on |
|---|---|---|
| TitanDP data/IO library | `codebase/libs/titandp/src/`, headers `<titandp/...>` | Ncxx, toolsa, dataport; Mdv only if it needs the projection classes |
| TitanDP app | `codebase/apps/titan/src/TitanDP/` | `titandp`, plus input libraries (Mdv/Radx) |
| Print/dump utility | `codebase/apps/titan/src/PrintTitanDP/` | `titandp` |
| Retracking app | `codebase/apps/titan/src/TitanDPRetrack/` | `titandp`; reads a storms file, writes a tracks file (§4.4) |

- **Language standard: C++17.** Set it explicitly on the `titandp`
  targets (`target_compile_features(... cxx_std_17)`) rather than
  relying on the compiler default. C++17 provides `std::variant` and
  `inline` variables (used by the field tables, §3.2), plus
  `std::optional`, `std::string_view` and `std::filesystem`.
  `std::span` is C++20, so use a small span class or pointer plus
  count.
- **No dependency on `libs/titan`.** Neither `titandp` nor the TitanDP
  apps read or write v5 files (§3.5).
- **Use a namespace** (`namespace TitanDP { ... }`) for everything in
  the new library, and prefix macros `TITANDP_...`. `libs/titan`
  defines `TitanData`, `TitanFile` and many C symbols and macros
  (`storm_file_*`, `track_*`, `MAX_PARENTS`, `N_POLY_SIDES`). The
  namespace keeps both libraries usable in one program if that is ever
  needed.
- **Algorithm code** for TitanDP (identification, properties, tracking,
  forecast) starts as a copy of the Titan app's classes, rewritten
  against the new in-memory model. The Titan app itself is untouched.
- **Build:** register the new library and apps the same way as other
  targets on whichever branch they land. Once `cmake-legacy-makefiles`
  is merged, that is `lrose_add_lib()` / `lrose_add_app()` in the
  manifests. Since this is new code, it arguably needs no
  `Makefile.legacy` at all: check the cmake transition status doc.

### 3.0.1 Layers inside `titandp`

Three layers, each replaceable:

```
  TitanDP algorithms (copied from Titan, adapted)
        |  uses
  [A] In-memory day dataset (tables + navigation API)
        |  serialized by
  [B] Schema (field tables, single source of truth)
        |  drives
  [C] NetCDF serializer (columnar, tolerant reader)
```

### 3.1 [A] The in-memory model is a set of tables

Each group in the data model is a table with a row dimension:

| Table | File (§4.2) | Row dim | Navigation |
|---|---|---|---|
| scans | storms | n_scans | `scan_gprops_offset`, `scan_nstorms` |
| storms (gprops) | storms | n_storms | `layer_offset/n_layers`, `hist_offset/n_hist`, `runs_offset/n_runs`, `proj_runs_offset/n_proj_runs` |
| layers | storms | n_layers_total | |
| hist | storms | n_hist_total | |
| runs, proj_runs | storms | n_runs_total | |
| entries (one per storm, same order as gprops) | tracks | n_storms | `simple_track_num` |
| simple tracks | tracks | n_simple | entry ranges, parents/children |
| complex tracks | tracks | n_complex | `simples_per_complex` |

The navigation API replaces seek, rewind and cursor state with plain
index arithmetic over vectors:

```cpp
const Scan &scan(int iscan);
Span<StormGprops> storms(int iscan);
Span<StormLprops> layers(int64 stormIndex);
Span<StormRun> runs(int64 stormIndex);
const std::vector<int32_t> &complexTrackNums();
Span<int32_t> simplesForComplex(int complexNum);
Span<int64_t> stormsForSimple(int simpleNum);   // replaces entry linked list
```

Titan's tracking (`TrTrack`, `TrUpdate`, `TrConsolidate`) already
re-reads and rewrites simple and complex params and entries in place.
Against vectors in memory that becomes assignment, with no file
offsets involved.

### 3.2 [B] The schema: ordinary structs plus a field table

Each table's row type is a plain struct. Alongside it, a field table
lists every member once, with its NetCDF name, units and description,
using C++17 member pointers:

```cpp
struct StormGprops {
  float   vol_centroid_x = missingFl32;
  float   dbz_max = missingFl32;
  float   volume = missingFl32;
  int32_t top_missing = 0;
  std::array<float, N_POLY_SIDES> proj_area_polygon{};
  // ...
};

using GpropsMember = std::variant<float StormGprops::*,
                                  int32_t StormGprops::*,
                                  int64_t StormGprops::*,
                                  std::array<float, N_POLY_SIDES> StormGprops::*>;

struct GpropsField {
  const char *name;      // NetCDF variable name
  GpropsMember member;
  const char *units;     // or a token such as UNITS_HORIZ, resolved at runtime
  const char *longName;
};

inline const std::vector<GpropsField> gpropsFields = {
  { "vol_centroid_x",    &StormGprops::vol_centroid_x,    UNITS_HORIZ,  "volume centroid x" },
  { "dbz_max",           &StormGprops::dbz_max,           "dBZ",        "max reflectivity" },
  { "volume",            &StormGprops::volume,            "km3",        "storm volume" },
  { "top_missing",       &StormGprops::top_missing,       "",           "top not sampled flag" },
  { "proj_area_polygon", &StormGprops::proj_area_polygon, "grid_units", "polygon ray lengths" },
  // ...
};
```

Each operation is one generic routine that loops over the table and
uses `std::visit` to handle each member type:

- define the NetCDF variables (type, dims, units, `long_name`,
  `_FillValue`)
- write a column for a whole table in one call
- read a column back
- print (used by `PrintTitanDP`)
- CSV/text output, if wanted

Units such as "km or deg" (`UNITS_HORIZ`) are tokens resolved at
runtime from the grid type, as `_horizGridUnits` is now.

Adding a property means adding the struct member, adding its table
row, and writing the code that computes it. Algorithm code uses the
natural `gp.dbz_max = x;` style, so the copied Titan algorithm classes
port with minimal change.

**Why not X-macros:** they would reduce each property to one line, but
they hide the struct behind macros and work poorly with debuggers and
IDEs. The cost of plain structs is two lines per property instead of
one, and one risk: a member added without a table row is silently not
written. Two things catch that quickly: `PrintTitanDP` output is driven
by the same table, so a missing field is visible in the first print
of a file; and the round-trip unit test (§6, Phase 1a) can compare
`sizeof(Row)` against the sum of the sizes in its field table, which
flags a missing row (allowing for any padding).

**Alternatives considered:**
- *Column store with typed handles* (no struct; code writes
  `dbzMax[i] = x`). One line per property, and it would merge with the
  dynamic extension columns (§3.3) into a single mechanism. But it is a
  bigger change to the copied Titan algorithm code, which works storm
  by storm on structs. Possibly worth revisiting after Phase 1.
- *Generating plain C++ from a schema file*, as TDRP generates
  `Params.cc` from `paramdef`. One source of truth with readable
  output, but it adds a generator to the build for little gain over the
  field table.

### 3.3 Dynamic extension columns for exploratory DP properties

While DP properties are still research, you won't want to recompile
for every new statistic. Give each table, alongside its compiled
fields, a set of extension columns that are created at run time:

```cpp
struct ExtColumn { std::string name, units, longName; std::vector<float> data; };
std::vector<ExtColumn> ext;   // per table
```

Drive them from the TitanDP params as (field × statistic) pairs:

```
dp_storm_stats = {
  { "ZDR",   [MEAN, MAX, P90] },
  { "KDP",   [MEAN, MAX] },
  { "RHOHV", [MIN, MEAN] },
  { "PID",   [CATEGORY_FRACTIONS] }   // -> 2-D var, dim n_pid_classes
}
```

This produces `zdr_mean`, `zdr_max`, `kdp_max` and so on, for gprops
and, optionally, for layers. When a property proves useful, move it
into the struct and its field table. The file layout stays the same either way: the
reader doesn't care whether a column is compiled or dynamic.

### 3.4 [C] The NetCDF serializer

- **Columnar IO:** one `putVal`/`getVal` per variable per table.
- **Tolerant reader:**
  - If a variable is missing from the file, fill the field with the
    missing value. This lets new code read old files.
  - If the file has a variable the schema doesn't know, load it as an
    extension column. This lets old code read new files, and keeps
    unknown columns through a read-modify-write.
- **Versioning:** add a `titan_data_model_version` global attribute.
  Readers should key on which variables are present rather than on the
  version number.
- **Explicit types:** each descriptor states its NetCDF type, so the
  `nc_INT` vs `int64` mismatch can't recur.
- **CF ragged arrays:** the offset/count pairs are CF "contiguous
  ragged arrays". Add `sample_dimension = "n_runs"` (and so on) to the
  count variables, so CF-aware tools in Python, MATLAB and
  Panoply-style viewers can follow them. It's a small change and worth
  citing in the paper.

### 3.5 No legacy v5 support

`titandp` reads and writes only its own NetCDF files. It has no
`_isLegacyV5Format` branches and no knowledge of v5 structs.

Converting legacy v5 files to TitanDP files is not a requirement, and
no design decisions depend on it. If it is ever wanted, it can be a
separate app that reads v5 with `libs/titan` and writes with
`titandp`; the namespace (§3.0) makes that possible without changes to
either library.

Comparing TitanDP with Titan (§6.2) doesn't need a converter either:
it works from Titan's own output, converted to NetCDF by the existing
Tstorms2NetCDF, and from print output.

### 3.6 Input volumes and model steering winds

TitanDP's input is dual-polarization Cartesian volumes that also
contain model **U** and **V** wind fields on the same grid.

The model winds give a first guess of storm motion while a track is
young, before it has enough history for a valid extrapolation
forecast. This replaces Titan's
`override_early_storm_motion_using_field_tracker` option, which read
motion from a separate field tracker at run time. That option is
dropped (§6.1).

To keep retracking reproducible (§4.4), the winds are reduced to
per-storm values during identification and stored in the storms file,
alongside the other storm properties. Tracking then reads them from
there, like everything else. For example, gprops columns:

| Name | Units | Description |
|---|---|---|
| `model_u_mean` | m/s | model U averaged over the storm volume (or mass-weighted, or over a steering layer: to be decided) |
| `model_v_mean` | m/s | model V, same averaging |

Per-layer U and V in the layers table would allow other steering
definitions later, without rerunning identification.

Details to settle when this is implemented:

- How the steering wind is defined (volume mean, reflectivity- or
  mass-weighted, a fixed layer, or a pressure-level mean).
- How it is blended with the track's own motion as history grows (for
  example, weighting by `history_in_scans` against
  `min_history_for_valid_forecast`).
- What happens when U and V are missing from an input volume: fall
  back to Titan's existing behaviour for young tracks.

Because Titan v5 has no equivalent, model-wind early motion is not
part of Phase 1 parity (§6). The U and V properties can still be
computed and stored in Phase 1, so files written then are ready for
it.

---

## 4. Write strategy: separate storms and tracks files

### 4.1 What Titan changes after a scan is written

Traced from the Titan app (`StormTrack`, `TrTrack`, `TrUpdate`,
`TrConsolidate`). Nothing outside Titan modifies the files afterwards.

| Data | After it is first written |
|---|---|
| scans, gprops, layers, hist, runs, proj_runs | **Never changed**, except truncation at the last good scan on restart. |
| Track entries (one per storm) | Appended. At a merge, `TrConsolidate` rewrites `complex_track_num` in every past entry of the absorbed complex track. (The v5 linked-list "next" pointers are also patched; TitanDP drops them.) |
| Simple track params | New rows appended. Rows of active tracks updated every scan (end scan, durations, history). Parents get children added at splits and merges. `complex_track_num` rewritten at consolidation. |
| Complex track params | Active rows updated every scan. The absorbed track's slot is freed at a merge. |
| `complex_track_nums`, `n_simples_per_complex`, `simples_per_complex` | Rewritten every scan, and compacted at merges. |

So the storm data, which is large, is append-only. The track data is
small and is changed throughout, including old rows.

Titan v5 already guards its writes with a commit marker:
`StormTrack::_setHeaderInvalid()` clears `file_valid`, the writes
happen, then `_setHeaderValid()` sets it with a new `modify_code`. A
state file supports restart.

### 4.2 Two files per day

As in v5, which has separate storm and track files (each with a header
and data file), TitanDP writes two NetCDF files per day:

| File | Contents | Size | How it is written each scan |
|---|---|---|---|
| Storms file, e.g. `YYYYMMDD.storms.nc` | root/scan info, `scans`, `storms` with `gprops`, `layers`, `hist`, `runs`, `proj_runs` | Large (runs dominate) | **Append in place** |
| Tracks file, e.g. `YYYYMMDD.tracks.nc` | `tracks` with `simple`, `complex`, `entries` and the per-complex index arrays | Small | **Rewrite whole file**, to a temp file then `rename()` |

Both files carry the same `day` / `start_time` attributes and the
storms file's `modify_code`, so a reader can confirm the two belong
together (§4.5).

### 4.3 Storms file: append in place

- Each scan appends its rows to every storm group, starting at the
  current committed count, with one write call per variable. Earlier
  rows are never touched (apart from HDF5 rewriting the last, partly
  filled chunk).
- **Commit protocol** (the NetCDF form of v5's `file_valid`). Root
  scalars `n_scans_committed`, `write_in_progress` and `modify_code`:
  1. set `write_in_progress = 1`, sync
  2. write the new rows
  3. update the `sum_*` counts and `n_scans_committed`, set a new
     `modify_code`, set `write_in_progress = 0`
  4. sync and close
- **Readers use only committed counts.** Rows beyond them may exist
  (left over from an interrupted write or a restart) and are ignored.
  This is the "sparse file with gaps" compromise: dimensions may be
  longer than the committed data in a live file.
- **Restart** truncates by setting the counts back; later scans
  overwrite the stale rows.
- **Chunking:** choose chunk sizes on the append dimensions
  deliberately, for example about 1k rows for storm-level groups and
  64k rows for runs. Deflate works per chunk, so appending compressed
  data is fine.

### 4.4 Tracks file: rewrite whole each scan

TitanDP keeps the complete track state in memory (§3.1) and, after
each scan, writes the whole tracks file to `name.tmp` and renames it.
Because it is small, this is cheap, and it means:

- Track data can change anywhere (merges, consolidation, children
  added to old tracks) without in-place NetCDF updates.
- The track file on disk is always complete and consistent. A crash
  loses at most the current scan's track update.
- Readers never see a half-written tracks file, and the HDF5 file-lock
  problem (§2.5) doesn't arise, because the writer never has the live
  file open.
- Dimensions are exact: no gaps, no stale rows.
- Derived index arrays such as `simples_per_complex` (§5) cost nothing
  extra to store.

**The tracks file is entirely derived.** Tracking reads only the
storms file and the tracking parameters, and writes only the tracks
file. It never modifies the storms file. Consequences:

- **Restart uses retracking.** At restart, TitanDP rebuilds its
  in-memory track state by retracking from the committed storm data,
  rather than also having a "reload from the tracks file" path. One
  code path to test instead of two.
- **Retracking is fast.** It repeats none of the expensive work (no
  reading of input volumes, no identification, no property
  computation). It reads gprops, runs and the per-storm motion inputs
  from the storms file and redoes the matching: a small fraction of
  the original processing time for a day.
- **Retracking for research.** A day, or a whole archive, can be
  retracked with different tracking parameters without touching the
  storms files. Several tracks files can exist for one storms file,
  for example `YYYYMMDD.tracks.<tag>.nc`, which is useful for
  sensitivity studies. This suggests a small standalone retracking app,
  `TitanDPRetrack` (§3.0), sharing the tracking classes with TitanDP.

**Reproducibility requirement:** retracking must give the same result
as the real-time run. So tracking may depend only on the storms file
and the tracking parameters, never on data read from elsewhere at run
time. In particular, the model steering winds used for early storm
motion (§3.6) must be stored per storm in the storms file, not read
from the input volumes during tracking. The tracks file records the
tracking parameters it was produced with.

### 4.5 Reader consistency

A reader that wants storms and tracks together:

1. reads the tracks file (always consistent)
2. opens the storms file and reads `n_scans_committed`, retrying if
   `write_in_progress` is set or the open fails
3. uses only scans up to the smaller of the two files' last scans

The tracks file records the storms file's `n_scans_committed` and
`modify_code` it was built from, so a reader can tell whether the
storms file has moved on by one scan, and ignore the newer scan.

### 4.6 Crash safety and recovery

- The **tracks file** is crash-safe (temp + rename).
- The **storms file** is updated in place, and HDF5 has no journal. A
  crash while HDF5 is flushing internal metadata could, rarely, make
  the whole storms file unreadable. With v5 binary files the loss was
  at most the last scan.
- **Recovery from a damaged tracks file:** retrack from the storms file
  (§4.4). Quick, and never needs the input volumes.
- **Recovery from a damaged storms file:** the storm data is derived
  from the input volumes, so the remedy is to rerun the day from the
  input; Titan's restart logic already rebuilds a day. The tracks file
  is then regenerated by retracking. If corruption turns out to happen
  in practice, add a periodic checkpoint copy of the storms file
  (every N scans or hourly).
- Because tracking never writes the storms file, the storms file is
  written only by identification, once per scan, which keeps its
  exposure to interrupted writes as small as possible.

### 4.7 Cleanup / finalize step

A separate app (for example `TitanDPFinalize`) runs on completed days,
or on files older than N hours:

- reads the live storms file (committed rows only) and the tracks file
- removes gaps and stale rows, so dimensions are exact
- compresses, and reclaims space: HDF5 does not reuse space freed when
  compressed chunks are rewritten, so a live storms file grows somewhat
  beyond its data
- writes the final files via temp + rename, optionally merging storms
  and tracks into a single day file matching the published data model

Mark files with a global attribute, `file_state = live` or `final`. The
tolerant reader in `titandp` handles both, so applications see the
same navigation API either way.

### 4.8 Still to measure

No measurements yet. On a busy day, measure:

- per-scan append time for the storms file
- per-scan rewrite time for the tracks file, near the end of the day
  when it is largest
- how much a live storms file grows beyond its data before cleanup
- time to retrack a full busy day from the storms file (§4.4)

If runs make the storms file too large, store runs as `int16` (ix, iy,
iz and len all fit in a grid dimension) with `shuffle` + deflate,
roughly halving the size.

---

## 5. Data model refinements to consider for TitanDP

Your call, and good material for the paper. Because TitanDP is new
code with no existing readers, there is no compatibility cost to
adopting any of these. The only question is whether you want TitanDP
files to stay readable by today's `TitanFile` and `PrintTitanFiles`
(see §7).

**Decide these before Phase 1 (§6).** Phase 1 reproduces Titan's
*computed properties*, not its file layout. Changing the file format
after files exist and readers have been written costs far more than
choosing now. Items 5 and 6 should be built into the model in Phase 1,
with DBZ as the only field, so that Phase 2 adds data rather than
restructuring.

1. **Index entries by storm.** Entry *i* is storm *i*. Keep the
   `entries` group in the **tracks file**, with dimension `n_storms` in
   the same order as gprops in the storms file, and drop the four
   linked-list offsets. Don't move the entry columns into gprops:
   `complex_track_num` on old entries changes at merges, so entry data
   belongs in the tracks file, which is rewritten whole each scan (§4).
2. **Store complex tracks densely.** Use dimension `n_complex` with a
   `complex_track_num` column, instead of sparse arrays sized
   `n_simple`. Cheap, because the tracks file is rewritten whole.
3. **Store parents and children as ragged arrays** (offset + count +
   flat list) instead of fixed `[8]`. This removes the "extras are
   discarded" caveat. Also cheap in the rewritten tracks file.
4. **Keep storing `simples_per_complex`** (with `n_simples_per_complex`
   and offsets, as a CF ragged array). It is derivable from each simple
   track's `complex_track_num`, but it is the index every reader uses
   to walk a complex track (Titan's `TrTrack`/`TrConsolidate`,
   TitanServer, TdataServer, Tracks2Ascii, TrackProps, VerifyTracks and
   others). Storing it costs nothing in the rewritten tracks file, and
   saves every reader from rebuilding it.
5. **Generalize histograms.** Instead of dBZ-only histograms, have
   per-field histograms with bin edges stored as coordinate variables,
   for example `hist/ZDR/percent_volume` with `bin_edges`. DP
   distributions such as ZDR, KDP and the PID class mix are likely to
   be central to the paper.
6. **Generalize layer properties.** Allow per-field layer statistics
   (§3.3), so you can show vertical profiles of ZDR and KDP per storm,
   including ZDR and KDP columns relative to the freezing level.
7. **Record provenance of input fields.** Store which input fields were
   used (names, and thresholds such as `low_dbz_threshold` alongside
   any DP-based identification criteria) as attributes on the `storms`
   group.

---

## 6. Phased plan

All of this is new code. Nothing in `libs/titan` or the existing apps
changes.

The strategy: first build a TitanDP that does what Titan v5 does, on
the new data model and library, and show that it matches Titan on
reflectivity-only input. Only then add dual-pol science. Reasons:

- **A clean baseline.** Titan and TitanDP can run on the same input
  and be compared. Any difference in Phase 1 is a bug in the library
  or the port, not a DP effect. Once DP work starts, that clean
  comparison is gone.
- **Separate risks.** Problems with the data model, the write strategy
  (§4) and serialize times show up on familiar data, before new
  science adds noise.
- **Validation for the paper.** "TitanDP reproduces Titan on
  reflectivity-only data, then adds X" is a strong validation section.
- **A path to replacing Titan.** A TitanDP that runs reflectivity-only
  can eventually take over from Titan.

### Phase 0: decisions before writing code

1. File format: TitanData.pdf layout, or "model v2" with the §5
   refinements (§7).
2. Which Titan features to carry over (§6.1).
3. Parity tolerances and the comparison method (§6.2).

### Phase 1a: `libs/titandp` and `PrintTitanDP`

1. **Library skeleton.** Field tables (§3.2), in-memory dataset and
   navigation API (§3.1), columnar serializer with tolerant reader
   (§3.4). Build in the DP extension points now, unused or with DBZ as
   the only field: extension columns (§3.3), multiple input fields,
   per-field histogram and layer tables (§5 items 5-6).
2. **Unit tests** that round-trip a synthetic dataset through write and
   read, including missing and unknown variables. Include the
   `sizeof` check against each field table (§3.2).
3. **`PrintTitanDP`**, with output generated from the field tables. Its
   detailed mode should follow PrintTitanFiles' labels, order and
   number formats for the carried-over properties, so the two outputs
   can be diffed (§6.2).
4. **Two-file writer** (§4): storms file appended in place with the
   commit protocol, tracks file rewritten via temp + rename. Include
   tests that interrupt a write and confirm readers still see the last
   committed scan.
5. **Measure** (§4.8) with a synthetic dataset sized like the busiest
   day available: per-scan storms append, per-scan tracks rewrite, and
   live-file growth.
6. **`TitanDPFinalize`** (§4.7) can follow later; live files are
   readable without it.

### Phase 1b: `apps/titan/src/TitanDP`, reflectivity only

1. **Copy, don't redesign.** Copy the Titan app's classes (`Identify`,
   `StormIdent`, `Props`, `Area`, `StormTrack`, `TrTrack`, `TrUpdate`,
   `TrConsolidate`, `TrMatch`, `TrOverlaps`, `TrForecast`, and the
   rest) and change only their IO, to use `TitanDP::Dataset`. Keep the
   algorithms identical until parity is reached.
2. **Port only the features on the keep list** (§6.1).
3. **Run parity tests** (§6.2) on a set of test days: quiet, busy,
   mergers and splits, range-limited storms, restarts mid-day.
   Run Titan with the field-tracker override off, since TitanDP drops
   it (§3.6).
4. **Refactor after parity.** Once outputs match, clean up the copied
   code, using the parity tests as a regression suite.
5. **Run side by side.** Rview, CIDD and the SPDB tools won't read
   TitanDP files, so real-time use and visual checks still depend on
   Titan running alongside TitanDP until new readers exist.
6. **`TitanDPRetrack`**: factor the tracking classes so TitanDP and
   the retracking app share them, and check that retracking a day
   reproduces the real-time tracks file exactly (§4.4).

### Phase 2: dual-pol

1. Add DP input fields to the TitanDP params and input handling.
2. Add DP properties as extension columns first (§3.3), driven by
   (field × statistic) params. Move the ones that prove useful into the
   structs and field tables (§3.2).
3. Add per-field histograms and layer statistics for DP fields.
4. Consider DP-based identification criteria (for example, PID-based
   masks) as options, keeping reflectivity-only identification as the
   default so the Phase 1 parity tests still pass.
5. Use the stored model U and V for early storm motion on young tracks
   (§3.6), and evaluate it against Titan's existing early-motion
   behaviour.

### Phase 3: consumers

Decide which displays and servers need TitanDP support (§7) and build
them as new readers on `titandp`. Python/xarray can read the NetCDF
directly in the meantime.

### 6.1 Feature keep/drop list (to be decided)

Candidate features from the Titan params, grouped by `paramdef.Titan`
section. Mark each one **keep**, **drop**, or **later**.

| Feature | Titan params / code | Keep? |
|---|---|---|
| Realtime, archive and auto-restart modes | `mode`, `auto_restart`, `restart_*`, `DataTimes`, `FileLock` | |
| Column-max dBZ input | `use_column_max_dbz`, `column_*_ht_km` | |
| Radial velocity properties | `vel_available`, `vel_field` | |
| Remap Z to constant spacing | `remap_z_to_constant_grid` | |
| Tops threshold | `set_dbz_threshold_for_tops` | |
| Convectivity threshold (Ecco) | `apply_convectivity_threshold` | |
| Convective regions in place | `identify_convective_regions`, `ConvectionFinder` | |
| Dual thresholds | `use_dual_threshold`, `create_dual_threshold_files` | |
| Range-limit and second-trip checks | `check_range_limits`, `check_second_trip` | |
| Precip computation modes, Z-R | `precip_computation_mode`, `zr` | |
| Sounding / model freezing level | `sounding_*`, `model_*`, `Sounding` | |
| Hail metrics (FOKR, Waldvogel, NEXRAD HDA) | `hail_detection_mode`, `hail_*` | |
| Lightning count fields (`ltg_count`, `ltg_count_time`, `ltg_count_margin_km`) | Stored in the v5 storm file but not computed by Titan itself; only `TitanSelect` reads them | |
| Store runs | `store_storm_runs` | |
| Verification files | `create_verification_files`, `Verify` | |
| MDV output | `OutputMdv` | |
| Forecast types (trend, parabola, regression) | `tracking_forecast_type` | |
| Forecast smoothing | `tracking_smooth*`, `smoothing_*` | |
| Speed-change limits | `tracking_limit_rel_speed_change` | |
| Field-tracker override of early motion | `override_early_storm_motion_using_field_tracker` | **drop**: replaced by model U/V steering winds from the input volumes (§3.6) |

Dropping features now is much cheaper than carrying them through Phase
1 parity testing. A dropped feature can come back later as new code.

### 6.2 Parity testing

Expect "matches within tolerance", not identical files:

- 64-bit offsets, a different order of float operations, and removing
  the 8-parent/8-child limit all cause small differences.
- Tracking cascades. One storm that differs slightly can change which
  storms match, and renumber every track after it.

Run Titan and TitanDP on the same input, then compare at two levels.

**1. Print-output diffs (the first and most practical check).** This
is the approach already used across versions with RadxPrint, PrintMdv
and PrintTitanFiles: messy, but it finds problems quickly.

- Print Titan's v5 output with PrintTitanFiles and TitanDP's output
  with PrintTitanDP, in their detailed modes.
- PrintTitanDP follows PrintTitanFiles' labels, order and number
  formats for the carried-over properties (§6, Phase 1a), so
  `diff`/`sdiff` lines up. A numeric-tolerant diff (for example
  `numdiff`) separates float noise from real differences.
- Diff scan by scan and storm by storm. Storm order within a scan comes
  from identification, which is unchanged in the port, so these dumps
  should line up closely.
- Track dumps diff less cleanly, because a small difference can
  renumber tracks (see below). Use them to find the first scan where
  tracking diverges, then look closely there.

**2. Scripted comparison (for tolerances and statistics).** Convert
Titan's v5 output to NetCDF with the existing Tstorms2NetCDF, and
compare it with TitanDP's NetCDF in Python/xarray:

- **Storm properties, scan by scan.** Match storms within each scan
  (same scan time, centroid within a small distance) and compare every
  carried-over gprops, layer and histogram value with per-property
  tolerances. Report the first scan where any storm fails.
- **Tracks, matched by storm.** For matched storms, compare parents,
  children, durations and forecasts by following the storm links, not
  by comparing simple/complex track numbers.

The two levels complement each other: print diffs show exactly what
differs in a given storm; the script gives tolerances and statistics
over whole days, and becomes the regression suite for the Phase 1b
refactoring and for Phase 2. Neither needs a v5-to-TitanDP converter,
and nothing in `titandp` has to read v5 data.

---

## 7. Open decisions

- **File format.** Should TitanDP files follow TitanData.pdf closely
  enough that today's `TitanFile` and `PrintTitanFiles` can read them
  (the same model plus new columns)? Or do the §5 refinements justify a
  "model v2" that only `titandp` reads? Because the code is separate,
  this is purely a question about the file format, and it needs to be
  settled before Phase 1a.
- **Feature list.** The keep/drop decisions in §6.1.
- **Single or split final files.** Live files are split into storms
  and tracks (§4.2). Should `TitanDPFinalize` merge them into one day
  file matching the published data model, or keep them split?
- **Steering wind.** How the per-storm model U/V steering wind is
  defined, and how it is blended with track motion as a track ages
  (§3.6).
- **Checkpointing.** Is rerunning a day from input an acceptable
  recovery for a damaged storms file (§4.6), or is a periodic
  checkpoint copy needed from the start?
- **Consumers.** Which existing displays and servers (Rview, CIDD,
  TitanServer) need to show TitanDP output, and when?
