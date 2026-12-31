# TitanDP - NetCDF IO layer design notes

Draft, 2026-12-07; updated 2026-12-16 from the review in
[TitanDP_implementation_plan.md](./TitanDP_implementation_plan.md)
(Part 1), and 2026-12-18 for the model data: winds for early motion
and temperature, replacing `Sounding` (§3.6). Status notes added
2026-12-30 (marked with that date) for what was built since: the
enhanced storm properties (storm properties plan S1 to S6), the v5
server and the Lucid display. Based on a review of:

- `libs/titan` binary IO: `TitanStormFile`, `TitanTrackFile`, `storm_v5.h`, `track_v5.h`
- the existing NetCDF work in `libs/titan`: `TitanData.hh/.cc` and `TitanFile.hh/.cc` (May-Aug 2025)
- `apps/titan/src/Tstorms2NetCDF`
- *TITAN Data Model - Storm and Track Properties in NetCDF* (2025/08/12)
- Dixon & Wiener (1993), JTECH 10, 785-797

---

## 1. Ground rules and prior art

**Ground rule:** the existing Titan headers, APIs, classes, libraries
and apps stay exactly as they are. TitanDP is entirely new code: new
classes and new apps. The new classes live in the existing `libs/titan`
library, in their own directories and namespace (§3.0), so there is no
extra library to build and install. Nothing existing in `libs/titan` is
merged, refactored or extended. The existing code is treated as prior
art: algorithms and ideas may be copied from it, but the TitanDP code
does not call it or include its headers.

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
classes in the TitanDP part of `libs/titan` (§3), described by the
schema (§3.2).
`TitanData` is a useful template for what those classes need to hold.

---

## 2. Lessons from the current `TitanFile`

None of these need fixing in `libs/titan`. They are pitfalls for the
new TitanDP code to avoid.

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

- The lock also works the other way: a reader that keeps the file open
  holds a lock, and the writer's next open for writing fails. Python is
  the common case. xarray caches open file handles, so a notebook that
  has opened today's storms file can stall real-time TitanDP
  indefinitely.

For real-time use, this decides the design more than anything else.
§4 addresses it by splitting storms and tracks into separate files:
the storms file is append-only with a commit marker, and the tracks
file is rewritten whole and renamed into place each scan. §4.3 adds a
writer policy for the lock, and guidance for readers.

### 2.6 Smaller issues

- Offsets and counts in gprops are created as `nc_INT`
  ([TitanFile.cc:966-994](../../codebase/libs/titan/src/file_io/TitanFile.cc:966)),
  but the data model document says `int64`. `getScanEntryOffset()` and
  `writeTrackEntry()` also return `int`. In TitanDP, define such
  variables explicitly as `nc_INT64`, and convert through `long long`
  in one helper: on LP64 systems `int64_t` is `long`, and the type in
  the file should not depend on the platform.
- `N_POLY_SIDES` (72), `MAX_PARENTS` / `MAX_CHILDREN` (8) and
  `MAX_NWEIGHTS_FORECAST` (10) are compile-time sizes. That is fine as
  NetCDF dimensions, but readers should take them from the file, not
  from the headers.
- The legacy/NetCDF branch in every method doubles the size of each
  function. That is the right call for a transition tool, but the new
  library has no legacy format to support (see §3.5).

---

## 3. Proposed architecture

### 3.0 New code in `libs/titan`, and new apps

The TitanDP classes go into the existing `libs/titan` library, not a
separate `libs/titandp`. That keeps the number of libraries down. The
code is still entirely new and kept apart from the v5 code by
directory, namespace and include rules (below).

| New piece | Suggested location | Depends on |
|---|---|---|
| TitanDP data/IO classes | `codebase/libs/titan/src/TitanDP/`, headers in `codebase/libs/titan/src/include/titan/dp/`, included as `<titan/dp/...>` | Ncxx, toolsa, dataport; Mdv only if it needs the projection classes |
| TitanDP app | `codebase/apps/titan/src/TitanDP/` | `titan` (DP classes only), plus input libraries (Mdv/Radx) |
| Print/dump utility | `codebase/apps/titan/src/PrintTitanDP/` | `titan` (DP classes only) |

Library sources may be split further under `src/TitanDP/` (for example
`model/`, `schema/`, `io/`) to follow the layers in §3.0.1.

Retracking is TitanDP's RETRACK mode, not a separate app (§4.4). The
tracking classes stay in the TitanDP app: a separate
`TitanDPRetrack` was built and dropped (plan M9), as it needed the
tracking code moved into the library for a single user.

- **Language standard: C++17.** The CMake build compiles all targets
  as C++17 (and the legacy fall-back build requires it too), so the
  TitanDP code can use C++17 freely with no special build settings.
  C++17 provides `std::variant` and `inline` variables
  (used by the field tables, §3.2), plus `std::optional`,
  `std::string_view` and `std::filesystem`. `std::span` is C++20, so
  use a small span class or pointer plus count.
- **No v5 IO.** Neither the TitanDP classes nor the TitanDP apps read
  or write v5 files (§3.5).
- **Guardrails** that keep the new code separate while sharing the
  library:
  - *Separate directories.* All new sources under `src/TitanDP/`, all
    new headers under `include/titan/dp/`. No new code goes into the
    existing directories (`file_io`, `include/titan/*.h[h]`, etc.), and
    no existing file is edited apart from adding the new directories to
    the library build.
  - *Namespace.* Everything is in `namespace titan_dp { ... }`. The v5
    code defines `TitanData`, `TitanFile` and many C symbols
    (`storm_file_*`, `track_*`) in the global namespace; the namespace
    avoids clashes at link time. It is lower case on purpose: the
    TitanDP app already has a global `class TitanDP` (its driver
    class, `TitanDP.hh`), and a namespace of the same name would not
    compile alongside it. A lower-case namespace can't collide with
    LROSE class names, which are CamelCase and often named after the
    app (`TitanDP`, `PrintTitanDP`, ...).
  - *No macros that collide.* A namespace does not protect against
    preprocessor macros. The v5 headers define `MAX_PARENTS`,
    `MAX_CHILDREN`, `N_POLY_SIDES`, `MISSING_VALUE` and others, so the
    TitanDP code uses `constexpr` constants with distinct names
    (`kNPolySides`, `kMaxParentsDefault`, `kMissingFloat`, ...) and
    defines no unprefixed macros. Any macro it does need is prefixed
    `TITANDP_`.
  - *New headers never include old ones.* No header under `titan/dp/`
    includes `storm.h`, `track.h`, `storm_v5.h`, `track_v5.h`,
    `TitanStormFile.hh`, `TitanTrackFile.hh`, `TitanData.hh`,
    `TitanFile.hh` or any other v5 header, and TitanDP sources don't
    either. This rule matters most, because it keeps the v5 macros out
    of TitanDP translation units entirely.
  - *Enforce it.* A check script,
    `libs/titan/src/TitanDP/check_includes.sh`, run by the unit tests,
    fails on three things in `src/TitanDP/` and `include/titan/dp/`:
    an `#include` of a titan header outside `<titan/dp/...>`; a macro
    not prefixed `TITANDP_`; and any identifier that a v5 header
    defines as a macro. The last one matters while the TitanDP app
    includes v5 and TitanDP headers together during the port: v5
    `track.h` defines `FORECAST_BY_TREND`, for example, which would
    silently rewrite a TitanDP enumerator of that name. So TitanDP
    enumerators are named `kForecastByTrend` and so on.
  - *Retiring v5 later* then means deleting the old source directories
    and headers from `libs/titan`; the TitanDP code is unaffected.
- **Link cost.** Apps that use only the DP classes still link the whole
  `libs/titan` archive, but a static link pulls in only the objects
  they reference, so the overhead is negligible.
- **Algorithm code** for TitanDP (identification, properties, tracking,
  forecast) starts as a copy of the Titan app's classes, rewritten
  against the new in-memory model. The Titan app itself is untouched.
- **Build:** CMake is the build; the legacy Makefiles are kept as a
  fall-back (see `CLAUDE.md`). Add the new library sources to the
  explicit `SRCS` list in `codebase/libs/titan/src/CMakeLists.txt`, and
  to `codebase/libs/titan/src/Makefile.legacy` so the legacy build
  still matches. Register each new app with `lrose_add_app()` in
  `codebase/apps/titan/src/CMakeLists.txt`, and add it to `SUB_DIRS` in
  that directory's `Makefile.legacy`. No new library target is needed.
  (As of 2026-12-16, `TitanDP` itself is in the CMake list but missing
  from `apps/titan/src/Makefile.legacy`.) *2026-12-30:* the legacy
  build has not been maintained since 2026-12-22, and the
  `Makefile.legacy` files moved to `deprecated/build/legacy_makefiles`
  (`dd56e2555`); only the CMake lists are kept up to date.
- **Unit tests** live in a small program, `TitanDPTest`
  (`codebase/apps/titan/src/TitanDPTest/`), registered like any app and
  returning non-zero on failure. The CMake build has no CTest setup, and
  adding one would be a separate build-system decision.

### 3.0.1 Layers inside the TitanDP classes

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
| entries (one per storm, same order as gprops) | tracks | n_storms (row = `this_entry_offset`) | `scan_num`, `storm_num`, `simple_track_num`, `complex_track_num`; each simple track keeps a vector of its entry rows (prev/next offsets are not held in memory, see below) |
| simple tracks | tracks | n_simple (row = `simple_track_num`) | `first_entry_offset`, `duration_in_scans`, ragged parents/children (§5.1) |
| complex tracks | tracks | n_simple, sparse (row = `complex_track_num`, as in TitanData) | `complex_track_nums`, `simples_per_complex` |

*2026-12-30:* the names above are from the design. In the files as
built (`io/FileLayout.hh`, `schema/Fields.cc`) the row dimensions are
`n_scans`, `n_storms` (gprops), `n_layers`, `n_hist`, `n_runs`,
`n_proj_runs`, `n_simple`, `max_complex` and `n_entries`; the storm
navigation columns are `layer_props_offset`/`n_layers`,
`dbz_hist_offset`/`n_dbz_intervals`, `runs_offset`/`n_runs` and
`proj_runs_offset`/`n_proj_runs`; and the complex-track lists are
`complex_track_nums`, `n_simples_per_complex`,
`simples_per_complex_offsets` and `simples_per_complex`.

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

**Entry linked-list offsets.** `prev_entry_offset`,
`next_entry_offset` and `next_scan_entry_offset` (and
`this_entry_offset`, which equals the row index) are not stored in the
in-memory model. Each simple track holds a `std::vector<int64_t>` of
its entry rows, in scan order. The serializer derives the offsets when
it writes the tracks file, so the file still has the TitanData.pdf
entry variables (§5). The TitanDP reader ignores them and rebuilds the
per-track lists from `simple_track_num` and scan order. The algorithm
code has no linked lists to maintain.

**Detail tables are kept for a window of scans.** Whole-day `scans`
and `gprops`, and the track tables, stay in memory. On a large-mosaic
day (about 2.2M storms, §4.4), whole-day `runs`, `proj_runs`, `layers`
and `hist` could take several GB, and tracking doesn't need them:

- `TrForecast::_regression_forecast` reads `layers` and `hist` only for
  storms in the current scan.
- `TrStorm` reads `proj_runs` for overlaps, for the current and
  previous scans.
- Everything else uses gprops, scan headers and the track state.

So the dataset keeps the detail tables only for a window of recent
scans, by default the current one and the previous one. Detail rows
leave memory once they are committed to the storms file and are no
longer in the window. The navigation API (`layers(stormIndex)`,
`runs(stormIndex)`) doesn't change, and it asserts if a caller reaches
outside the window. Retracking and `PrintTitanDP` load detail
tables per scan from the file through the same API.

**Grid.** The storms file needs the grid (projection, origin,
dx/dy/dz, nx/ny/nz) to resolve units tokens such as `UNITS_HORIZ`
(§3.2) and to interpret runs. The model defines a plain
`titan_dp::Grid` struct, set by the app from the input `Mdvx`
projection, rather than using `titan_grid_t` from `rapformats`.

### 3.2 [B] The schema: ordinary structs plus a field table

Each table's row type is a plain struct. Alongside it, a field table
lists every member once, with its NetCDF name, units and description,
using C++17 member pointers:

```cpp
struct StormGprops {
  float   vol_centroid_x = kMissingFloat;
  float   dbz_max = kMissingFloat;
  float   volume = kMissingFloat;
  int32_t top_missing = 0;
  std::array<float, kNPolySides> proj_area_polygon{};
  // ...
};

using GpropsMember = std::variant<float StormGprops::*,
                                  int32_t StormGprops::*,
                                  int64_t StormGprops::*,
                                  std::array<float, kNPolySides> StormGprops::*>;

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

As implemented (M1, `include/titan/dp/Rows.hh`, `Fields.hh`, and
`src/TitanDP/schema/Fields.cc`), the sketch above changes in a few
ways:

- Each table is returned by a function (`gpropsFields()`), built on
  first use, rather than an `inline` variable, so there are no static
  initialization order problems and the tables stay out of the headers.
- Members are zero-initialized, like the v5 structs that Titan clears
  with `memset`; missing values are set by the algorithms.
- Small structs embedded in rows (`Grid` in scans, `FcastProps` for
  `dval_dt` and the forecast bias and RMSE, `Contingency`) have their
  own tables, and a row table includes them with an `Embed` entry and a
  name prefix (`entry_dval_dt_`, `forecast_bias_`). Embedding is one
  level deep. Embedded rates of change get per-hour units
  automatically (`km` becomes `km/hr`, `m3/s` becomes `(m3/s)/hr`).
  A leaf flagged `keepUnits` keeps its own units and long name even
  there: `smoothed_speed` (km/hr) and `smoothed_direction` (deg) in
  `dval_dt` hold the storm's speed and direction of motion, which the
  tracker stores there, not rates (corrected 2026-12-27; they were
  labelled `(km/hr)/hr` and `deg/hr`).
- Units tokens are `@horiz` (km or deg) and `@speed` (km/hr or
  deg/hr), resolved from the grid by `resolveUnits()`.
- Generic code walks a table with `forEachField<Row>(f)`, which gives
  `f` the field's name, units and long name, and an accessor that
  returns a reference to the field in any row (for whole-column IO),
  or with `visitFields(row, f)` for the values of one row.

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
written. Three things catch that quickly:

- `PrintTitanDP` output is driven by the same table, so a missing field
  is visible in the first print of a file.
- Row members are ordered so the structs have no padding between
  members (`int64_t`/`double` first, then 4-byte types, then arrays
  and embedded structs of 4-byte types). The only padding allowed is
  at the end of a struct, less than its alignment: some rows have an
  odd number of 4-byte members, and filling that with a dummy member
  would mean a dummy variable in the file. The unit tests
  `static_assert(sizeof(Row) == expected)`, so adding a member forces
  an edit in the test, next to the field table. (Comparing `sizeof`
  against the sum of field sizes while allowing for padding would not
  be enough: a missing 4-byte field can hide in the padding.)
- A byte-coverage test fills a row with `0xAB` bytes, sets every field
  to zero through the field table, and fails if any byte before the
  tail padding is still `0xAB`. Together with the `sizeof` check this
  is exact.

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

*As built (2026-12-30; storm properties plan §4.2, S1 to S6):*

- `ExtColumn` (`ExtColumns.hh`) holds float values, 1-D or 2-D: a
  2-D column has a `width` and a second dimension `dimName`, and is
  written as `name(n_storms, dim)`, for example
  `pid_vol_frac(n_storms, n_pid_classes)`, `zdr_hist_vol(n_storms,
  n_zdr_hist_bins)`, `model_u_profile(n_storms, n_grid_levels)`.
- Extension columns exist on two tables: gprops (`Dataset::gpropsExt`)
  and layers (`ScanDetails::layersExt`, which follows the detail
  window, with the schema in `Dataset::layersExtSchema`). Layer
  columns may be 2-D, but those written now are 1-D, for example `temp_mean`, `pid_vol_frac_liquid`,
  `pid_dominant`, `pid_dominant_frac`, `pid_dominant_group`,
  `zdr_mean`.
- The second dimensions are defined in the `storms` group, so gprops,
  layers and `dp_params` share them (`n_pid_classes`, `n_pid_groups`,
  `n_echo_types`, `n_storm_stats`, the `n_<field>_hist_bins`, and
  `n_grid_levels`).
- Extension columns have no prefix; compiled DP properties (`DpProps`,
  embedded in `GpropsRow`) are written with the prefix `dp_`.
- The settings that define the columns are in a `storms/dp_params`
  group (`DpParams`): the field names used, switches, thresholds,
  histogram bin edges, the column list of the field statistics
  (`storm_stats_column`, `_field`, `_stat`, `_region`), the echo type
  table, the PID class table (`pid_class_code`, `pid_class_label` and
  the `pid_class_is_liquid`, `_ice`, `_mixed`, `_graupel`, `_hail`
  flags, dimension `n_pid_classes`, weather classes only), and the
  PID group table (`pid_group_code`, `pid_group_label`, dimension
  `n_pid_groups`: 1 liquid, 2 ice, 3 mixed, 4 graupel, 5 hail; added
  2026-12-30 with the dominant-PID layer columns, `051f3e671`). The
  writer refuses to append to a day file whose `dp_params` differ
  from the run's, unless it rewrites the file from its first scan.
- The params are `dp_storm_stats` (field, statistic, region) and
  `dp_histograms`, with the PID and echo type tables in `pid_classes`
  and `echo_types`, rather than the sketch above.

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
  version number. (Built: version 1, `kDataModelVersion`; the other
  global attributes are `Conventions`, `file_type` = `storms` or
  `tracks`, `file_state`, `day` and `source`.)
- **Explicit types:** each descriptor states its NetCDF type, so the
  `nc_INT` vs `int64` mismatch can't recur.
- **CF ragged arrays:** the offset/count pairs are CF "contiguous
  ragged arrays". Add `sample_dimension = "n_runs"` (and so on) to the
  count variables, so CF-aware tools in Python, MATLAB and
  Panoply-style viewers can follow them. It's a small change and worth
  citing in the paper. (Built: `n_layers`, `n_dbz_intervals`,
  `n_runs`, `n_proj_runs`, `nparents`, `nchildren` and
  `n_simples_per_complex` carry it.)

### 3.5 No legacy v5 support

The TitanDP classes read and write only their own NetCDF files. They have no
`_isLegacyV5Format` branches and no knowledge of v5 structs.

Converting legacy v5 files to TitanDP files is not a requirement, and
no design decisions depend on it. If it is ever wanted, it can be a
separate app that reads v5 with the existing `libs/titan` classes and
writes with the TitanDP classes; the namespace and naming rules (§3.0)
make that possible without changes to either set of classes. (Such an
app would be the one place where old and new headers meet, so it would
be exempt from the include check.)

Comparing TitanDP with Titan (§6.2) doesn't need a converter either:
it works from Titan's own output, converted to NetCDF by the existing
Tstorms2NetCDF, and from print output.

### 3.6 Input volumes and model data

TitanDP's input is dual-polarization Cartesian volumes, which can also
contain model fields on the same grid: **U** and **V** winds and
**temperature**. TitanDP uses model data in two ways:

- **Temperature**, for the freezing level and the hail metrics. This
  replaces Titan's `Sounding` class (a profile typed into the params,
  read from SPDB, or averaged from model data), removed 2026-12-18.
- **Winds**, for a first guess of storm motion while a track is young,
  before it has enough history for a valid extrapolation forecast.
  This replaces Titan's `override_early_storm_motion_using_field_tracker`
  option, which read motion from a separate field tracker (OpticalFlow,
  ctrec) at run time.

Both are implemented in the copied app, before the port, in the
`ModelProfile` class (winds `3253ba7d7`, `41076656d`; temperature and
the shared source 2026-12-18).

**Model data source** (shared by winds and temperature):

- `use_model_data_from_input_volume`: TRUE for the fields in the input
  volume, FALSE for separate model data at `model_data_url`.
- From the input volume: the volume in memory for the scan being
  processed. Scans that are tracked again (restart, retrack) read U and
  V from `input_url` for the scan time, on the same vertical levels.
  The temperature is only needed at identification, when the volume is
  always in memory.
- From `model_data_url`: the file closest in time within
  `model_data_search_margin_secs` (3600), read again only when the
  closest file changes. In realtime mode the app waits for it up to
  `model_data_realtime_wait_secs`.
- Field names `model_u_field_name`, `model_v_field_name`,
  `model_temp_field_name`. Levels must be heights in km MSL. The
  temperature is in C, or K if the field units say so.

**Temperature** (`use_model_temperature`, default off):

- **Scan profile:** the mean temperature per level over the model grid
  points inside the radar grid (the column at the grid centre if none
  falls inside). It sets `ht_of_freezing` in the scan header, which is
  kept for now and will be retired, since a full temperature field is
  more informative than one freezing level per scan.
- **Per storm:** the hail metrics (FOKR, Waldvogel, hail mass aloft,
  and the NEXRAD HDA SHI, POSH and MEHS) use the freezing level and the
  height of -20 C from the model column closest to the storm's volume
  centroid. If that column does not give both heights, the scan
  profile is used.
- **Fallback:** with the option off, or if the temperature is not
  available for a scan, the profile is the ICAO standard atmosphere,
  the same four points as Titan's default sounding. TitanDP then gives
  exactly Titan's freezing level and hail metrics, so parity is
  unaffected.
- Temperature only affects stored storm properties, so retracking does
  not need it.

**Winds** (`override_early_storm_motion_using_model_winds`, default
off):

- **Steering wind:** the mean U and V over the levels from
  `model_winds_min_altitude_km` to `model_winds_max_altitude_km` (4 and
  6), at the grid point closest to the storm's projected area
  centroid. If no level falls in the layer, the level closest to its
  middle is used.
- **Blending:** as in the field-tracker version: the model wind alone
  for `model_winds_initial_period_secs` (900), then a linear blend to
  the Titan motion over `model_winds_transition_period_secs` (600). In
  a scan where the winds are used, spatial smoothing of the motion is
  skipped, as before.
- **Matching:** a storm younger than 5 scans is always a feasible
  match, unless its motion was set from the model winds (a per-storm
  flag); then its forecast is checked like an older storm's.
- **Fallback:** if the fields or data are missing, or a storm is off
  the model grid, the storm keeps its Titan motion. A run with no
  winds found gives exactly the tracks of a run with the override off.

Checked on case 1 (KFTG, 2026-12-18):

- With both options off, storms and tracks match the v5 baseline.
- Winds: U and V from the input volume and from the hourly RUC files
  agree within 1-2 km/h for the same storms; retracking reproduces the
  original tracks for both sources.
- Temperature: the scan freezing level is 4.92 km (2.31 km in the
  standard atmosphere); only it and the hail metrics change. `TEMP`
  from the input volume and `TMP` from RUC give the same hail metrics.
  Per-storm RUC columns give freezing levels of 4.77-4.98 km over the
  hour. A missing field or URL falls back to the standard atmosphere,
  and the storms then match v5.

**Reproducibility (§4.4).** Tracking reads the winds from the input
volumes or model data, not from the storms file. Retracking reproduces
the real-time tracks only while that data is still available and
unchanged. A planned improvement is to store the per-storm wind with
the storm properties, optionally, so that retracking needs only the
storms file. For example, gprops columns:

| Name | Units | Description |
|---|---|---|
| `model_u_mean` | m/s | layer-mean model U at the grid point closest to the projected area centroid: the value tracking used |
| `model_v_mean` | m/s | model V, same |

When the columns are present, tracking would use them instead of
reading the model data. Per-layer U and V in the layers table would
allow other steering definitions later (volume mean, mass-weighted),
without rerunning identification.

*2026-12-30:* stored in storm properties step S3b (`0104fd6b3`,
switch `store_model_winds`): the compiled columns `dp_model_u_mean`
and `dp_model_v_mean` (the steering-layer mean, as tracking computes
it), `dp_shear_0_6km_u`/`_v`, and the profiles `model_u_profile` and
`model_v_profile` as 2-D gprops extension columns
(`n_grid_levels`), rather than per-layer columns. Tracking does not
use the stored values yet; it still reads the model data, so the
reproducibility exception below still holds.

*2026-12-30:* for the enhanced properties, the temperature comes from
`TempGrid` (storm properties S3a): per grid column, from the 3-D model
temperature in the input volume. `ModelProfile` still supplies the
temperature for the v5 hail metrics and `ht_of_freezing`.

For the Phase 1 parity tests (§6.2) both options are off: Titan v5
has no equivalent of the model winds, and its baseline used the
standard atmosphere.

---

## 4. Write strategy: separate storms and tracks files

### 4.1 What Titan changes after a scan is written

Traced from the Titan app (`StormTrack`, `TrTrack`, `TrUpdate`,
`TrConsolidate`). Nothing outside Titan modifies the files afterwards.

| Data | After it is first written |
|---|---|
| scans, gprops, layers, hist, runs, proj_runs | **Never changed**, except truncation at the last good scan on restart. |
| Track entries (one per storm) | Appended. At a merge, `TrConsolidate` rewrites `complex_track_num` in every past entry of the absorbed complex track. (The v5 linked-list "next" pointers are also patched. TitanDP doesn't hold them in memory; the serializer writes them as derived values, §3.1.) |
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
| Storms file, e.g. `YYYYMMDD.titandp.storms.nc` | root/scan info, `scans`, `storms` with `gprops`, `layers`, `hist`, `runs`, `proj_runs` | Large (runs dominate) | **Append in place** |
| Tracks file, e.g. `YYYYMMDD.titandp.tracks.nc` | `tracks` with `simple`, `complex` and `entries`, as in TitanData.pdf | Grows with the number of storms (entries dominate) | **Rewrite whole file** to a temp file then `rename()`, initially. The layout also allows in-place update (§4.4) |

Both files carry the same `day` global attribute, and the tracks
file records the storms file's `n_scans_committed` and `modify_code`
it was built from (root variables `storms_n_scans_committed` and
`storms_modify_code`), so a reader can confirm the two belong
together (§4.5). (Corrected 2026-12-30: `start_time` is a root
variable of the storms file only, not an attribute.)

File names (since 2026-12-28, `c4a6b4a0f`): `YYYYMMDD.titandp.storms.nc`
and `YYYYMMDD.titandp.tracks.nc`, and `YYYYMMDD.titandp.tracks.<tag>.nc`
for a tagged retrack.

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
  overwrite the stale rows. A realtime restart keeps the stored scans
  whose times match the input data, and drops the rest. If the file
  is missing, cannot be read, or has other storm params, the app
  starts new files, as v5 does (plan M7).
- **Day boundary, like v5.** The files are named by the day the run
  starts (the `Dataset` file time). A restart's overlap scans from
  before midnight become the first scans of the new day's files, and
  the previous day's files are not rewritten. So a file's first scans
  may be from the day before its `day` attribute.
- **Chunking:** choose chunk sizes on the append dimensions
  deliberately, for example about 1k rows for storm-level groups and
  64k rows for runs. Deflate works per chunk, so appending compressed
  data is fine.
- **Writer lock policy** (§2.5). If the open for writing fails because
  a reader holds the file, retry with backoff for a bounded time (for
  example 25% of the scan interval). If that fails, log an error and
  carry on. Unwritten scans stay in memory and are appended at the next
  successful open; the commit counts make a late append safe. A test
  early in Phase 1a confirms the locking behaviour with the HDF5 and
  netCDF versions on the target systems, and sets the retry time.
  Result (plan M2, HDF5 1.12.1, netCDF 4.8.1): the lock works both
  ways (a reader blocks the writer, and the writer blocks readers),
  and a locked open fails with `NC_EHDFERR`. Writer and readers both
  retry with backoff, for 30 s by default (`lockWaitSecs`).
  `TitanServer`, which a display waits on, uses 2 s per open and about
  5 s in all (`TitanDPDay.cc`).
- **Reader guidance.** Open, read, close: don't hold the live file
  open. In Python, open with `cache=False` in xarray, or use
  `netCDF4.Dataset` in a `with` block.
- **Fallback.** If the lock can't be handled reliably, write the storm
  data as one small file per scan (temp + rename), and have
  `TitanDPFinalize` (§4.7) build the day file. The in-memory model and
  serializer API are the same either way.

### 4.4 Tracks file: rewrite whole first, designed for in-place update

TitanDP keeps the complete track state in memory (§3.1). The writing
strategy for the tracks file is internal to the serializer: TitanDP's
algorithms only touch the in-memory model, so the strategy can change
without touching algorithm code.

**Initial strategy: rewrite whole.** After each scan, write the whole
tracks file to `name.tmp` and rename it. This means:

- The simplest writer: serialize the in-memory state; nothing in the
  file is ever patched.
- The tracks file on disk is always complete and consistent. A crash
  loses at most the current scan's track update.
- Readers never see a half-written tracks file, and the HDF5 file-lock
  problem (§2.5) doesn't arise, because the writer never has the live
  file open.
- Dimensions are exact: no gaps, no stale rows.
- Ragged arrays (parents/children, `simples_per_complex`) are always
  written compact.

**The cost grows with the number of storms.** Entries are one per
storm, about 150 bytes each in the TitanData model (including the
entry offsets and `dval_dt` values), and they dominate the file. Rough
estimates, made before M5 (measured in §4.8: 8.6 MB and 275 MB of
tracks data, rewritten in 0.13 s and 4.2 s):

| Domain | Scans/day | Storms/scan | Entries/day | Entries data |
|---|---|---|---|---|
| Single radar, 5-min volumes | 288 | ~200 | ~58k | ~9 MB |
| Large mosaic, 2-min updates | 720 | ~3000 | ~2.2M | ~330 MB |

For a single radar, rewriting a few MB per scan is negligible. For a
large mosaic, rewriting hundreds of MB every 2 minutes late in the day
is not, and almost all of it is unchanged past entries.

**The layout keeps in-place update possible.** The tracks file follows
the TitanData model (§5), whose arrays already allow a dimension to be
longer than the logical length. Under an in-place writer, each scan
would do:

| Table / array | Row index | In-place update, each scan |
|---|---|---|
| `entries` | `this_entry_offset` = global storm index (same order as gprops) | append the new scan's rows. Patch two kinds of old rows: `next_entry_offset` of each active track's previous entry (derived from the in-memory entry list, §3.1), and, at merges, `complex_track_num` of the absorbed track's entries |
| `simple` | `simple_track_num` (contiguous) | overwrite rows of active tracks; append new tracks |
| `complex` | `complex_track_num` (sparse, logical length `n_simple_tracks`, as in TitanData) | overwrite rows of active complex tracks; clear absorbed ones; set new ones |
| `complex_track_nums` | 0 .. `n_complex_tracks` - 1 | rewrite the variable (it is small); logical length `n_complex_tracks` |
| `simples_per_complex`, `parents`, `children` (ragged, §5.1) | flat arrays with per-track offset + count | **relocate on growth:** when a list grows, append the whole new list at the end of the flat array and update that track's offset and count. The old slice becomes unused space |

So in-place update needs only bounded patches of old rows, plus
relocation of the few ragged lists that change at a merge or split.
Unused slices are small, because lists only grow at merges and splits,
and `TitanDPFinalize` compacts them (§4.7).

The tracks file also has the same commit scalars as the storms file
(`n_scans_committed`, `write_in_progress`, `modify_code`), written from
the start even though rewrite-whole doesn't strictly need them. Readers
therefore already follow the commit protocol if the writer changes,
and already use the stored offsets and counts rather than assuming
arrays are compact.

**Switch criterion.** Measure (§4.8) at single-radar and large-mosaic
sizes. If rewriting the tracks file near the end of the busiest day
takes more than a modest fraction of the scan interval (say 10%),
switch that deployment to the in-place writer. Both writers can
coexist, selected by a parameter.

**The tracks file is entirely derived.** Tracking reads only the
storms file and the tracking parameters, and writes only the tracks
file. It never modifies the storms file. Consequences:

- **Restart uses retracking.** At restart, TitanDP rebuilds its
  in-memory track state by retracking from the committed storm data,
  rather than also having a "reload from the tracks file" path. One
  code path to test instead of two. This replaces Titan's restart
  state file (`StormTrack::_saveCurrentState`, `_readPrevState`,
  `_removeCurrentStateFile`). The storm-file truncation on restart
  (`TruncateHeaderFile`, `TruncateDataFile` in `StormIdent`) becomes
  setting the committed counts back (§4.3). Done in plan M7:
  `StormIdent` matches the stored scan times against the input data
  times, keeps the matching scans, and `StormTrack::TrackAll` tracks
  them again before processing continues.
- **Retracking is fast.** It repeats none of the expensive work (no
  reading of input volumes, no identification, no property
  computation). It reads gprops, runs and the per-storm motion inputs
  from the storms file and redoes the matching: a small fraction of
  the original processing time for a day.
- **Retracking for research.** A day, or a whole archive, can be
  retracked with different tracking parameters without touching the
  storms files. Several tracks files can exist for one storms file,
  for example `YYYYMMDD.titandp.tracks.<tag>.nc`, which is useful for
  sensitivity studies. This is TitanDP's RETRACK mode (plan M9):
  `TitanDP -params <real-time params> -mode RETRACK -tag <tag>`, for
  the days from `-start` to `-end` or the storms files given with
  `-f`. With the real-time params it gives the real-time tracks file
  again, apart from the file time and the write counter.

**Reproducibility requirement:** retracking must give the same result
as the real-time run. So tracking may depend only on the storms file
and the tracking parameters, never on data read from elsewhere at run
time. The model steering winds used for early storm motion (§3.6) are
for now an exception: tracking reads them from the input volumes or
model data, so retracking is exact only while that data is unchanged.
Storing them per storm in the storms file (planned, §3.6) removes the
exception. The tracks file records the tracking parameters it was
produced with.

In v5 this came for free, because tracking always re-read storm
properties from the file. In TitanDP, real-time tracking reads from
memory, so two rules apply:

- Row structs use **the same types as the file** (`float` where the
  file has `float`), with no `double` members that are rounded only
  on write.
- Real-time tracking reads the rows that the serializer writes, after
  any value conversion. Any computed quantity that tracking uses must
  be a stored column.

The retracking test checks this: a retracked tracks file must be
identical to the real-time one, apart from its creation time, not just
equal within a tolerance.

### 4.5 Reader consistency

A reader that wants storms and tracks together:

1. reads the tracks file. With the rewrite-whole writer it is always
   consistent. With the in-place writer, the reader checks
   `write_in_progress` and `modify_code` before and after reading, and
   retries if either changed, because simple and complex rows are
   overwritten in place.
2. opens the storms file and reads `n_scans_committed`, retrying if
   `write_in_progress` is set or the open fails
3. uses only scans up to the smaller of the two files'
   `n_scans_committed`

The tracks file records the storms file's `n_scans_committed` and
`modify_code` it was built from, so a reader can tell whether the
storms file has moved on by one scan, and ignore the newer scan.

**Real-time notification.** Titan writes `_latest_data_info`
(LdataInfo) after each scan (`StormIdent.cc`), and downstream real-time
tools trigger on it. TitanDP keeps it, and writes it only after **both**
files are committed for the scan, so a triggered reader always finds a
consistent pair.

### 4.6 Crash safety and recovery

- The **tracks file** is crash-safe with the rewrite-whole writer
  (temp + rename). With the in-place writer it has the same exposure
  as the storms file, but a damaged tracks file is quick to rebuild by
  retracking, so the risk is acceptable.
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
- compacts the ragged arrays (parents/children, `simples_per_complex`)
  if an in-place tracks writer left unused slices
- compresses, and reclaims space: HDF5 does not reuse space freed when
  compressed chunks are rewritten, so a live storms file grows somewhat
  beyond its data
- writes the final files via temp + rename, optionally merging storms
  and tracks into a single day file matching the published data model

Mark files with a global attribute, `file_state = live` or `final`. The
tolerant TitanDP reader handles both, so applications see the
same navigation API either way.

*2026-12-30:* not built. The writers set `file_state = "live"`, and
the measurements (§4.8) found finalize is not needed for size.

### 4.8 Measurements

Measured in milestone M5 (2026-12-17) with `TitanDPTest -synthetic`
(see `TitanDP_tests.md`): a synthetic day written the way TitanDP will
write it in real time, one storms append per scan, with rows copied
from the KFTG test case (about 1570 runs per storm on its 0.5 km
grid), a little noise added so the compression is realistic, and a
generated track structure (mean simple-track lifetime 40 min, with
splits and merges). Deflate level 4, as the writers use. Machine: an
8-core Intel i7-1165G7 laptop, 62 GB, NVMe disk; the files fit in the
page cache, and the writers sync to the OS, not to disk.

| | Single radar | Large mosaic, ~1 km grid | Large mosaic, KFTG-size storms |
|---|---|---|---|
| Scans x storms per scan, interval | 288 x 200, 5 min | 720 x 3000, 2 min | 720 x 3000, 2 min |
| Runs per storm (mean) | 1568 | 392 (`-runs_frac 0.25`) | 1568 |
| Storms append per scan, mean / max | 0.095 / 0.112 s | 0.32 / 0.39 s | 0.87 / 0.98 s |
| as % of the interval (max) | 0.04% | 0.33% | 0.81% |
| Tracks rewrite at the end of the day | 0.13 s | 4.2 s | 4.3 s |
| as % of the interval (criterion 10%) | 0.04% | 3.5% | 3.5% |
| Storms file / its data | 297 MB / 1.6 GB (0.18) | 4.3 GB / 19.7 GB (0.22) | 10.2 GB / 60.3 GB (0.17) |
| Tracks file / its data | 3.2 MB / 8.6 MB (0.37) | 112 MB / 275 MB (0.41) | 112 MB / 275 MB (0.41) |
| Memory at the end of the day: resident / peak | 161 MB / 161 MB | 2.3 GB / 3.3 GB | 2.3 GB / 3.4 GB |

Findings:

- **The tracks file can stay rewrite-whole.** Its rewrite time grows
  linearly with the entries (about 2 µs per entry), and at the end of
  a 2.2-million-storm mosaic day it is 3.5% of the 2-minute interval,
  well under the 10% criterion (§4.4). The in-place tracks writer is
  not needed for these sizes, and is not built. It would be needed
  only at about three times the mosaic's storms per day, or with a
  much shorter interval.
- **The storms append is cheap and constant through the day**: it
  depends on the scan's data, not on the size of the file. From the
  two mosaic runs (same storms, a quarter of the runs), writing the
  runs is about 56% of it on a 1 km grid and 83% with KFTG-size
  storms; the rest, about 0.14 s for 3000 storms, is the other
  tables.
- **Runs dominate the storms file.** The whole file compresses to
  0.17-0.22 of its data (the runs are written with shuffle and
  deflate). Storing runs as `int16` is not
  needed.
- **A live storms file does not grow beyond its data**, apart from
  the stale rows a restart leaves past the committed counts (at most
  the detail window, §4.3): appends never rewrite rows, and the
  sizes above are for the live files. `TitanDPFinalize` (§4.7) is not
  needed for size.
- **Memory is dominated by the day's gprops**, which `Dataset` keeps
  for every scan (568 bytes per storm: 1.2 GB for the mosaic day), then
  the track entries (0.26 GB). The detail tables are windowed (R5),
  and stay small. The peak is about 1 GB above the resident size,
  most likely the column buffers of the tracks rewrite. For a single radar
  memory is not a concern; for a mosaic, a few GB is acceptable on a
  server, and the gprops could be windowed too if it is not.
- Retrack time (plan M9, 2026-12-19, debug build): a KFTG day (326
  scans, 3 storms per scan) retracks in 4.4 s, against about 11
  minutes to process it. Larger days, made by tiling that day
  (`TitanDPTest -tile`): 190 storms per scan, 24 s; 760 per scan,
  856 s, 0.7 GB. The time grows about as n^2.7 in storms per scan,
  mostly in the v5 matching (`umax_wt_bip` on the full cost matrix of
  a scan pair). At 3000 storms per scan that is about 100 s per scan,
  which would also limit real-time tracking of a large mosaic. Not a
  problem at single-radar sizes; for mosaics, see plan M9.

The measurement plan, as written before M5: on a busy day, at both
single-radar and large-mosaic sizes (§4.4), measure:

- per-scan append time for the storms file
- per-scan rewrite time for the tracks file, near the end of the day
  when it is largest, against the 10% switch criterion (§4.4)
- how much a live storms file grows beyond its data before cleanup
- in-memory size of the dataset and track state, with the detail-table
  window (§3.1)
- time to retrack a full busy day from the storms file (§4.4)

If runs make the storms file too large, store runs as `int16` (ix, iy,
iz and len all fit in a grid dimension) with `shuffle` + deflate,
roughly halving the size.

---

## 5. Data model

**Decision:** TitanDP follows the data model in *TITAN Data Model -
Storm and Track Properties in NetCDF* (TitanData.pdf, 2025/08/12), as
implemented in `TitanData`, with the changes below. The group
structure, variable names, the offset + count navigation, and the
track entry, simple and complex track variables stay as documented.

Adding new **properties** (for example the model U/V steering winds,
§3.6, or DP statistics, §3.3) is consistent with keeping the model:
they are new variables in existing groups. What stays fixed is the
**structure**.

Changes from TitanData.pdf:

1. **Two files per day** (§4.2). The storms file holds the root,
   `scans` and `storms` groups; the tracks file holds the `tracks`
   group. Inside each file, groups and variables follow TitanData.pdf.
   `TitanDPFinalize` can merge them into a single day file with exactly
   the TitanData.pdf layout, if wanted (§7).
2. **Parents and children as ragged arrays** instead of `parent[8]` and
   `child[8]`. Details in §5.1. This is the one structural change, so
   the existing `TitanFile` and `PrintTitanFiles` would not read
   parents and children from TitanDP files. That doesn't matter for
   TitanDP's own tools, which use the TitanDP classes.
3. **Commit scalars** (`n_scans_committed`, `write_in_progress`,
   `modify_code`) in both files, and a `file_state` attribute (§4.3,
   §4.7). These are additions; nothing in the model changes meaning.
4. **Offsets and counts as `int64`**, as TitanData.pdf specifies (the
   existing `TitanFile` writes some as `int32`, §2.6).

Not a change: the track entry offset variables (`prev_entry_offset`,
`this_entry_offset`, `next_entry_offset`, `next_scan_entry_offset`)
stay in the file as documented. TitanDP writes them as values derived
from its in-memory entry lists, and its own reader doesn't use them
(§3.1).

Deferred until after the initial implementation:

5. **Generalized histograms** (per-field histograms with stored bin
   edges, instead of dBZ only) and
6. **Generalized layer properties** (per-field layer statistics).
   Both are worth doing for dual-pol if they can be supported without
   undue complication. Phase 1 keeps the TitanData `hist` and `layers`
   groups as they are. To avoid closing the door, the in-memory model
   and field tables (§3.2) should not assume that DBZ is the only field
   or that there is only one histogram per storm; revisit in Phase 2.
7. **Provenance of input fields** (input field names, thresholds, and
   any DP-based identification criteria, as attributes on the `storms`
   group). Add when it makes sense, most likely with the first DP
   fields in Phase 2.

*2026-12-30:* items 5 to 7 were done in stage 2, without changing the
`hist` and `layers` groups: per-field fixed-bin histograms are 2-D
gprops extension columns with the bin edges in `dp_params` (S6c);
per-field layer statistics are layer extension columns (S6b); and the
field names and settings are variables in the `storms/dp_params`
group, not attributes (§3.3).

### 5.1 Parents and children as ragged arrays

**The limit of 8 is an algorithm limit, not only a file limit.**
`TrMatch.cc` (around lines 680-715) deletes the smallest-overlap
matches until a storm has at most `MAX_CHILDREN` children and
`MAX_PARENTS` parents. So changing the storage alone doesn't stop
extras being discarded. In TitanDP the limit becomes a tracking
parameter (`max_parents`, `max_children`), default 8 for Phase 1
parity. With ragged storage the file format has no limit, so the
parameter can be raised later without a format change.

**Layout.** The parents of every simple track are concatenated into
one flat array, with a per-track offset and count; children likewise.
This replaces `nparents`/`parent[8]` and `nchildren`/`child[8]` and
uses the same offset + count pattern as the rest of the model.

Example: track 0 splits into tracks 1 and 2; later, tracks 1 and 3
merge into track 4.

```
          0
         / \
        1   2     3
         \       /
          \     /
             4
```

| simple track | parents | children |
|---|---|---|
| 0 | – | 1, 2 |
| 1 | 0 | 4 |
| 2 | 0 | – |
| 3 | – | 4 |
| 4 | 1, 3 | – |

```
nparents        = [0, 1, 1, 0, 2]      // per simple track
parents_offset  = [0, 0, 1, 2, 2]
parents         = [0, 0, 1, 3]         // track1->{0}, track2->{0}, track4->{1,3}

nchildren       = [2, 1, 0, 1, 0]
children_offset = [0, 2, 3, 3, 4]
children        = [1, 2, 4, 4]         // track0->{1,2}, track1->{4}, track3->{4}
```

The parents of track `t` are
`parents[parents_offset[t] : parents_offset[t] + nparents[t]]`.

In the tracks file (CDL), `nparents` and `nchildren` keep their
TitanData names:

```
group: simple {
  dimensions:
    n_simple = 5 ;
    n_parent_links = 4 ;
    n_child_links = 4 ;
  variables:
    // ... other simple-track variables, as in TitanData.pdf ...
    int   nparents(n_simple) ;
          nparents:sample_dimension = "n_parent_links" ;
    int64 parents_offset(n_simple) ;
    int   parents(n_parent_links) ;
          parents:long_name = "simple track numbers of parents" ;
    int   nchildren(n_simple) ;
          nchildren:sample_dimension = "n_child_links" ;
    int64 children_offset(n_simple) ;
    int   children(n_child_links) ;
          children:long_name = "simple track numbers of children" ;
}
```

CF needs only the count variable with `sample_dimension` (the CF
"contiguous ragged array" convention), since offsets are a cumulative
sum of counts. Storing the offsets too gives direct access, and is
needed for in-place update, where slices may be relocated (§4.4).

**In memory**, each simple track holds `std::vector<int32_t> parents`
and `children`. A single function adds a link and updates both sides,
so parents and children can't disagree:

```cpp
void addLink(int32_t parentSimple, int32_t childSimple);
```

Where Titan v5 reads, modifies and rewrites an old parent's `child[]`
array at a split or merge (`TrUpdate.cc`), TitanDP calls `addLink()`.

**Writing.** The rewrite-whole writer flattens the per-track vectors
into compact arrays. An in-place writer relocates a track's list to the
end of the flat array when it grows (§4.4); finalize compacts.

The navigation API returns slices:

```cpp
Span<const int32_t> parentsOf(int simpleNum) const;
Span<const int32_t> childrenOf(int simpleNum) const;
```

Reading in Python:

```python
g = xr.open_dataset(path, group="tracks/simple")
o, n = int(g.parents_offset[t]), int(g.nparents[t])
parents_of_t = g.parents.values[o:o+n]
```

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

1. Which Titan features to carry over (§6.1).
2. Parity tolerances and the comparison method (§6.2).

The file format is decided: the TitanData model with the changes in §5.

### Phase 1a: TitanDP classes in `libs/titan`, and `PrintTitanDP`

1. **Library skeleton.** Field tables (§3.2), in-memory dataset and
   navigation API (§3.1), columnar serializer with tolerant reader
   (§3.4). Build in the DP extension points that cost little now:
   extension columns (§3.3) and multiple input fields. Keep the
   TitanData `hist` and `layers` groups; generalizing them is deferred
   (§5 items 5-6).
2. **Unit tests** (`TitanDPTest`, §3.0) that round-trip a synthetic
   dataset through write and read, including missing and unknown
   variables. Include the size and byte-coverage checks for each field
   table (§3.2), and a test of the file lock with a reader holding the
   storms file open (§4.3).
3. **`PrintTitanDP`**, with output generated from the field tables. Its
   detailed mode should follow PrintTitanFiles' labels, order and
   number formats for the carried-over properties, so the two outputs
   can be diffed (§6.2).
4. **Two-file writer** (§4): storms file appended in place with the
   commit protocol, tracks file rewritten via temp + rename,
   using the TitanData layout (§5), which keeps in-place update
   possible (§4.4). Include tests that interrupt a write and confirm
   readers still see the last committed scan, and tests that readers
   use stored offsets and counts rather than assuming compact arrays.
5. **Measure** (§4.8) with a synthetic dataset sized like the busiest
   day available, at single-radar and large-mosaic sizes: per-scan
   storms append, per-scan tracks rewrite, and live-file growth. The
   in-place tracks writer is built only if the 10% criterion (§4.4) is
   exceeded. Done in M5: the criterion is met (3.5% for a mosaic), so
   the in-place writer is not built.
6. **`TitanDPFinalize`** (§4.7) can follow later; live files are
   readable without it.

### Phase 1b: `apps/titan/src/TitanDP`, reflectivity only

1. **Copy, don't redesign.** (Done in two steps: the app first
   writes the storms file alongside the v5 storm file, so tracking
   still runs on v5 (plan M6), and then moves to `Dataset` (plan M7).)
   Copy the Titan app's classes (`Identify`,
   `StormIdent`, `Props`, `Area`, `StormTrack`, `TrTrack`, `TrUpdate`,
   `TrConsolidate`, `TrMatch`, `TrOverlaps`, `TrForecast`, and the
   rest) and change only their IO, to use `titan_dp::Dataset`. Keep the
   algorithms identical until parity is reached.
2. **Port only the features on the keep list** (§6.1).
3. **Run parity tests** (§6.2) on a set of test days: quiet, busy,
   mergers and splits, range-limited storms, restarts mid-day.
   Run Titan with the field-tracker override off, and TitanDP with the
   model-wind override off, since they have no equivalent (§3.6).
4. **Refactor after parity.** Once outputs match, clean up the copied
   code, using the parity tests as a regression suite.
5. **Run side by side.** Rview, CIDD and the SPDB tools won't read
   TitanDP files, so real-time use and visual checks still depend on
   Titan running alongside TitanDP until new readers exist.
   *2026-12-30:* Rview and TimeHist now read TitanDP days through
   `TitanServer` (2026-12-20,
   [TitanDP_v5_server_design.md](TitanDP_v5_server_design.md)); CIDD
   and the SPDB tools still do not.
6. **Retracking**: check that retracking a day reproduces the
   real-time tracks file exactly (§4.4). Done in plan M9
   (2026-12-19), as TitanDP's RETRACK mode rather than a separate
   `TitanDPRetrack` app.

### Phase 2: dual-pol

1. Add DP input fields to the TitanDP params and input handling.
   The field-name params (`zdr/kdp/pid/qpe_field_name`) exist, but
   the fields are not read yet. Read each one only when a property or
   option needs it: reading every field roughly doubled the run time
   (implementation plan, M10). *2026-12-30:* done in S2: the
   `ancillary_input_fields` registry, by role, replaced those params,
   and `DpFields` reads only the fields the enabled groups need.
2. Add DP properties as extension columns first (§3.3), driven by
   (field × statistic) params. Move the ones that prove useful into the
   structs and field tables (§3.2).
3. Add per-field histograms and layer statistics for DP fields.
4. Consider DP-based identification criteria (for example, PID-based
   masks) as options, keeping reflectivity-only identification as the
   default so the Phase 1 parity tests still pass.
5. Store the per-storm model U and V with the storm properties
   (optional), so retracking does not need the input or model data
   (§3.6). Evaluate the model-wind early motion against Titan's
   behaviour without it.

Planned in detail 2026-12-23, widened to model, terrain, ECCO and
lightning properties:
[TitanDP_storm_properties_plan.md](TitanDP_storm_properties_plan.md).
That plan extends the extension columns of §3.3 to 2-D columns (a
class or bin dimension) and to the layers table, and stores the
settings that define them in a `dp_params` group. Status 2026-12-30:
items 1 to 3 and 5 are done (S1 to S6); item 4 (DP-based
identification) is not in stage 2; lightning, rotation and external
sources (S7 to S9) are deferred. The step status is kept in that
plan, §9.

### Phase 3: consumers

Decide which displays and servers need TitanDP support (§7) and build
them as new readers on the TitanDP classes. Python/xarray can read the NetCDF
directly in the meantime.

*2026-12-30:* `TitanServer` serves TitanDP days as v5 structs to
Rview, TimeHist and the other `DsTitan` clients
([TitanDP_v5_server_design.md](TitanDP_v5_server_design.md)), and the
Lucid TITAN display reads the files natively with `PairReader`,
showing the new properties ([TitanDP_plan.md](TitanDP_plan.md) §4,
stage 3).

### 6.1 Feature keep/drop list (to be decided)

Candidate features from the Titan params, grouped by `paramdef.Titan`
section. Mark each one **keep**, **drop**, or **later**. Commit
`b330c82a9` (2026-12-16) already removed some from
`paramdef.TitanDP`; those are marked below. The implementation plan
(Part 2, D4) proposes defaults for the rest.

| Feature | Titan params / code | Keep? |
|---|---|---|
| Realtime, archive and auto-restart modes | `mode`, `auto_restart`, `restart_*`, `DataTimes`, `FileLock` | |
| FORECAST mode (Titan run on model output, by generate time) | `mode = FORECAST`, `-gen` | **drop** (2026-12-19, M10) |
| Field numbers in input field specs | `dbz_field.num`, `vel_field.num` | **drop**: fields are given by name only (`dbz_field_name`, `vel_field_name`) |
| Column-max dBZ input | `use_column_max_dbz`, `column_*_ht_km` | **drop** |
| Radial velocity properties | `vel_available`, `vel_field` | |
| Remap Z to constant spacing | `remap_z_to_constant_grid` | |
| Tops threshold | `set_dbz_threshold_for_tops` | |
| Convectivity threshold (Ecco) | `apply_convectivity_threshold` | |
| Convective regions in place | `identify_convective_regions`, `ConvectionFinder` | **drop**: use the convectivity threshold on a field from the input instead |
| Dual thresholds | `use_dual_threshold`, `create_dual_threshold_files` | |
| Range-limit and second-trip checks | `check_range_limits`, `check_second_trip` | |
| Precip computation modes, Z-R | `precip_computation_mode`, `zr` | |
| Sounding / model freezing level | `sounding_*`, `model_*`, `Sounding` | **replaced** (2026-12-18): `Sounding` and its params removed; model temperature from the input volume or model data through `ModelProfile`, per storm for the hail metrics, standard atmosphere as the fallback (§3.6). SPDB soundings and profiles in the params are no longer supported |
| Hail metrics (FOKR, Waldvogel, NEXRAD HDA) | `hail_*` | **changed** (2026-12-26): both sets computed and stored for every storm; `hail_detection_mode` removed |
| Lightning count fields (`ltg_count`, `ltg_count_time`, `ltg_count_margin_km`) | Stored in the v5 storm file but not computed by Titan itself; only `TitanSelect` reads them | |
| Store runs | `store_storm_runs` | |
| Verification files | `create_verification_files`, `Verify` | |
| MDV output | `OutputMdv` | |
| Forecast types (trend, parabola, regression) | `tracking_forecast_type` | |
| Forecast smoothing | `tracking_smooth*`, `smoothing_*` | |
| Speed-change limits | `tracking_limit_rel_speed_change` | |
| Field-tracker override of early motion | `override_early_storm_motion_using_field_tracker` | **replaced** (2026-12-18) by the model-wind override, `override_early_storm_motion_using_model_winds` and `model_winds_*` (§3.6) |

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
and nothing in the TitanDP classes has to read v5 data.

---

## 7. Open decisions

- **Feature list.** The keep/drop decisions in §6.1.
- **Single or split final files.** Live files are split into storms
  and tracks (§4.2). Should `TitanDPFinalize` merge them into one day
  file matching the published data model, or keep them split?
- **Parent/child limits.** Keep `max_parents` / `max_children` at 8
  after Phase 1 parity, or raise them (§5.1)? The file format no longer
  imposes a limit.
- **Steering wind.** Settled for now (2026-12-18): the layer mean at
  the grid point closest to the centroid, blended as before (§3.6).
  Still open: when to store it per storm, and whether to try other
  definitions. (*2026-12-30:* stored per storm since S3b; still open:
  tracking from the stored value, and other definitions.)
- **Checkpointing.** Is rerunning a day from input an acceptable
  recovery for a damaged storms file (§4.6), or is a periodic
  checkpoint copy needed from the start?
- **Consumers.** Which existing displays and servers (Rview, CIDD,
  TitanServer) need to show TitanDP output, and when? (*2026-12-30:*
  `TitanServer`, and through it Rview and TimeHist, done 2026-12-20;
  the new display is Lucid (stage 3). CIDD and the SPDB tools are not
  decided.)
