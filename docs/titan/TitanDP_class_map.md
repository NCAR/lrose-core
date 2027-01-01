# TitanDP class map

The diagrams were first drawn at storm-properties step S2 (repository
revision `5d8daa5c2`) and were brought up to date on 2026-12-30, after
steps S3 to S6 and the layer dominant-PID columns (`051f3e671`). App classes live in
[`apps/titan/src/TitanDP`](../../codebase/apps/titan/src/TitanDP).
The reusable `titan_dp` types live under
[`include/titan/dp`](../../codebase/libs/titan/src/include/titan/dp).
A filled diamond marks ownership. A dashed arrow marks a call or dependency.

## How TitanDP stores storms

TitanDP keeps a day's storm information in a `Dataset`. Each scan row
records the scan time and grid and points to a contiguous range of storm
rows. Each storm row holds summary properties such as volume, centroid,
and fields for dual-pol measurements. Larger details, including vertical
layers, histograms, and storm footprints, live in separate tables and are
kept in memory for a limited window. Configurable properties use
extension columns.

For each scan, TitanDP appends the new rows to the day's
`YYYYMMDD.titandp.storms.nc` file. A shared schema maps C++ fields to NetCDF
variables, so each property is written as a column. Once the scan is
written, the writer updates the committed scan count so readers know
which scans they can use. Tracking results go into a separate
`YYYYMMDD.titandp.tracks.nc` file, which is replaced as a complete snapshot and
records which storm-file commit it came from.

## From radar volume to storm rows

```mermaid
classDiagram
    TitanDP *-- Args
    TitanDP *-- Params
    TitanDP *-- FileLock
    TitanDP ..> StormIdent : ARCHIVE and REALTIME
    TitanDP ..> StormTrack : RETRACK
    StormIdent *-- InputMdv
    StormIdent *-- ModelProfile
    StormIdent *-- Identify
    StormIdent ..> DataTimes : scan times and restart timing
    StormIdent *-- Dataset
    StormIdent *-- StormsFileWriter
    StormIdent ..> StormTrack : creates for a run
    InputMdv *-- DsMdvx
    InputMdv *-- DpFields
    InputMdv *-- TempGrid
    DpFields ..> DsMdvx : borrows field buffers
    DpFields ..> DpParams : settings and class tables
    Identify *-- ClumpingMgr
    Identify *-- Props
    Identify *-- Verify
    Identify --> StormsFileWriter : borrows
    Identify ..> OutputMdv : optional gridded output
    Identify ..> Dataset : appends scan and storm rows
    Props *-- Area
    Area *-- Boundary
    Props *-- DpAccumulator
    Props ..> ModelProfile : legacy temperature properties
    Props ..> StormRows : computes
    DpAccumulator *-- DpColumns
    DpAccumulator ..> DpFields : via InputMdv
    DpAccumulator ..> TempGrid : via InputMdv
    DpAccumulator ..> DpProps : finish output parameter
    DpAccumulator ..> ExtColumnSet : gprops and layer values
```

- `TitanDP` loads command-line arguments and TDRP parameters and dispatches
  the run mode. `DataTimes` supplies scan times to `StormIdent`.
  `Worker` is the common base for app helpers such as `StormIdent`,
  `InputMdv`, `Identify`, `Props`, and `StormTrack`.
- `InputMdv` owns the active volume. `DpFields` selects fields by role
  and exposes views into that volume following the grid checks. Those views
  expire when the volume is replaced. `DpFields` also fills the
  `DpParams` settings for the day file, including the PID class table
  (`pid_class_code`, `pid_class_label` and the group flags) and the
  PID group table (`pid_group_code`, `pid_group_label`). `TempGrid`
  holds, per grid column, the heights of the freezing level, -20 C
  and the divergence level, computed once per scan by `InputMdv`.
  `ModelProfile` provides profiles for the legacy temperature
  calculations (the v5 hail metrics) and the early-motion wind override.
- `Identify` uses `ClumpingMgr` to identify connected storm regions.
  `Props` computes per-storm summaries and detail rows. `StormRows` stages
  the summary, layers, histograms, voxel runs and projected runs before
  `Identify` commits the scan to the day dataset and storms file.
- `DpAccumulator` visits the storm-cell intervals alongside the v5
  calculations and fills the compiled `DpProps` (the `dp_` columns:
  temperature levels and fractions, precip flux, terrain, model winds,
  PID and echo type fractions) and the gprops and layer extension
  columns (PID class fractions, histograms, field statistics, model
  wind profiles, and per-layer means and fractions, including
  `pid_dominant`, `pid_dominant_frac` and `pid_dominant_group`).
  `DpColumns` finds the ZDR and KDP columns by clumping in 3-D.
  (At S2 it only counted valid samples; that skeleton now runs only
  at `DEBUG_EXTRA`.)

## Tracking, the in-memory model and file output

```mermaid
classDiagram
    StormTrack --> Dataset : borrows storm rows
    StormTrack --> ModelProfile : borrows profiles
    StormTrack *-- TrackSet
    StormTrack *-- TracksFileWriter
    StormTrack *-- TrScan
    StormTrack *-- TrStorm : previous and current scan
    TrScan --> Dataset : scan-indexed view
    TrStorm *-- TrTrack
    StormTrack ..> TrOverlaps : overlap calculation
    StormTrack ..> TrConsolidate : consolidates tracks
    StormTrack ..> TrForecast : motion and forecasts
    Dataset *-- ScanRow
    Dataset *-- GpropsRow
    Dataset *-- ScanDetails
    Dataset *-- DpParams
    Dataset *-- ExtColumnSet : storm columns and layer schema
    GpropsRow *-- DpProps
    ScanDetails *-- ExtColumnSet : layer data
    TrackSet *-- EntryRow
    TrackSet *-- SimpleTrackRow
    TrackSet *-- ComplexTrackRow
    EntryRow ..> GpropsRow : common storm index
    StormsFileWriter ..> Dataset
    TracksFileWriter ..> TrackSet
    TracksFileWriter ..> Dataset : scan coverage
```

- `Dataset` holds day-level scan and storm summary rows. `ScanDetails`
  holds layers, histograms and runs in a bounded window during processing.
  Older details can be loaded from the storms file. `DpParams` records
  settings that define the enhanced properties. `ExtColumnSet` stores
  additional scalar or fixed-width columns.
- `StormTrack` matches detections across scans and updates tracks.
  `TrStorm` carries the matching state. `TrackSet` stores entries and the
  simple and complex track topology. RETRACK reuses `StormTrack` with a
  dataset loaded from an existing storms file.
- `StormsFileWriter` appends to `YYYYMMDD.titandp.storms.nc` with a committed-scan
  marker. `TracksFileWriter` publishes `YYYYMMDD.titandp.tracks.nc` by writing a
  temporary file and renaming it. The track file records which storms
  commit it was built from. The row schema in `Fields.hh` and `Fields.cc`
  drives serialization through the NetCDF helpers in `NcSchemaIo.hh`.

## Reading files and serving v5 clients

```mermaid
classDiagram
    PairReader ..> StormsFileReader
    PairReader ..> TracksFileReader
    StormsFileReader ..> Dataset
    TracksFileReader ..> TrackSet
    TitanServer *-- TitanDPDay : per-day state
    TitanDPDay ..> PairReader
    TitanDPDay *-- Dataset
    TitanDPDay *-- TrackSet
    TitanDPDay *-- TitanDPToV5
    PrintTitanDP ..> PairReader
    PrintTitanDP ..> V5Printer : v5 text mode
    V5Printer *-- TitanDPToV5
    TitanDPToV5 --> Dataset : borrows rows
    TitanDPToV5 --> TrackSet : borrows tracks
    DsTitan ..> TitanServer : local or via DsTitanServer
    Rview ..> DsTitan
    TimeHist ..> DsTitan
```

`PairReader` coordinates reads of the two files and limits output to their
common committed coverage. `TitanDPDay` retains a day's summaries and
loads requested storm details on demand. `TitanDPToV5` converts rows and
track data into the legacy structures used by the server and v5 print mode.
`PrintTitanDP` also has a native field view for inspecting DP settings and
columns (`FieldsPrint.hh`).

Lucid (`apps/displays/src/Lucid`) reads the files natively, not through
`TitanServer`: `TitanReadThread` reads a day's pair with `PairReader`
in a worker thread, `TitanSnapshot` holds the loaded days and the scan
list, `TitanManager` coordinates loading and real-time polling, and
`TitanRenderer`, `TitanSelectedTracks` (`TitanSelection.hh`),
`TitanTrackHistory` (`TitanHistory.hh`) and `TitanHistWindow` draw the
plan view and the time histories. See
[TitanDP_plan.md](TitanDP_plan.md) §4.

## Library internals

The implementation in
[`libs/titan/src/TitanDP`](../../codebase/libs/titan/src/TitanDP)
is organized into `model`, `schema`, and `io`. The public headers
for all three layers are in `include/titan/dp`.

### Model

```mermaid
classDiagram
    Dataset *-- StormParams
    Dataset *-- DpParams
    DpParams *-- DpParam : named values
    Dataset *-- ScanRow : one per volume
    ScanRow *-- Grid
    ScanRow --> GpropsRow : offset and storm count
    Dataset *-- GpropsRow : one per storm
    GpropsRow *-- DpProps
    Dataset *-- ScanDetails : retained scans
    ScanDetails *-- LayerRow
    ScanDetails *-- HistRow
    ScanDetails *-- RunRow : voxel and projected runs
    Dataset *-- ExtColumnSet : storm values and layer schema
    ScanDetails *-- ExtColumnSet : layer values
    ExtColumnSet *-- ExtColumn
    Dataset ..> Span : returns borrowed row ranges
    TrackSet *-- TrackingParams
    TrackSet *-- EntryRow : indexed by storm
    TrackSet *-- SimpleTrackRow
    TrackSet *-- ComplexTrackRow
    EntryRow --> GpropsRow : shared storm index
    EntryRow --> SimpleTrackRow : simple track number
    SimpleTrackRow --> ComplexTrackRow : complex track number
    EntryRow *-- FcastProps : rates of change
    ComplexTrackRow *-- Contingency : verification
```

`Dataset` owns the storm rows and uses scan offsets to expose ranges
through the non-owning `Span` type. `ScanDetails` owns variable-length
detail tables for retained scans. Each `ExtColumn` has a scalar or
fixed-width value per row. `TrackSet` owns the per-simple-track lists
of entries, parents, and children, as well as the simple tracks grouped
by complex track. The arrows between rows denote indices or track
numbers. [Model sources](../../codebase/libs/titan/src/TitanDP/model)

### Field schema

```mermaid
classDiagram
    class Field~Row~
    class Embed~Row_Sub~
    class LeafField~Sub~
    Field ..> Embed : descriptor for an embedded member
    Embed ..> LeafField : points to the embedded type's leaf table
    FieldWalker ..> Field : fieldsOf selects the row's table
    FieldWalker ..> LeafField : expands embedded fields
    FieldWalker ..> FieldInfo : supplies column metadata
    FieldWalker ..> DirectAccess : accesses a direct member
    FieldWalker ..> NestedAccess : accesses an embedded member
    NcColumnIo ..> FieldWalker : defines and transfers columns
```

`FieldWalker` represents the `forEachField` and `visitFields`
function templates. `NcColumnIo` represents the column functions in
`NcSchemaIo.hh`. The descriptors pair C++ members with NetCDF names,
units, and long names. Embedded types such as `Grid` and `DpProps`
have their own leaf tables. The walker flattens those members into
columns, applying prefixes such as `dp_`. Runtime extension columns
and `DpParams` have separate serializers. [Field descriptors](../../codebase/libs/titan/src/include/titan/dp/Fields.hh) · [Field tables](../../codebase/libs/titan/src/TitanDP/schema/Fields.cc)

### NetCDF I/O and file consistency

```mermaid
classDiagram
    class NcFile["nc::File"]
    class NcTable["nc::Table"]
    PairReader ..> StormsFileReader : reads committed storms
    PairReader ..> TracksFileReader : reads tracks first
    PairReader *-- CommitInfo : stores both snapshots
    StormsFileReader ..> Dataset : loads selected detail ranges
    StormsFileWriter ..> Dataset : appends scan rows
    TracksFileReader ..> TrackSet : loads topology and entries
    TracksFileWriter ..> TrackSet : writes a new snapshot
    TracksFileWriter ..> Dataset : scan coverage and row mapping
    TracksFileWriter ..> CommitInfo : records source storms commit
    StormsFileReader ..> NcFile
    StormsFileWriter ..> NcFile
    TracksFileReader ..> NcFile
    TracksFileWriter ..> NcFile
    StormsFileReader ..> NcTable
    StormsFileWriter ..> NcTable
    TracksFileReader ..> NcTable
    TracksFileWriter ..> NcTable
```

`nc::File` manages the NetCDF handle for an I/O operation. `nc::Table`
describes a group's row dimension and optional fixed-width dimensions.
`FileLayout.hh` holds the on-disk names and commit-scalar helpers.
`CommitInfo` records the committed scan count, write-in-progress flag,
and modification counter. `PairReader` checks the storms snapshot
against the source commit recorded in the tracks file and exposes
their common scan coverage. [I/O sources](../../codebase/libs/titan/src/TitanDP/io)

## Planned additions

Status 2026-12-30: `TempGrid` (S3a) and the Lucid display (stage 3,
L1 to L6 done, L7 in progress) are built and shown above. The others
are not built: lightning (S7) and rotation (S8) are deferred, and
cross-day tracking is stage 4.

| Type or consumer | Planned relationship |
| --- | --- |
| `TempGrid` | Built (S3a): supplies the radar-grid crossing heights to the enhanced property calculations. Temperature from `model_data_url` (S9) is not built. |
| `LtgCounter` | Runs after a scan's storms have been identified and assigns strikes to storms (S7, deferred). |
| `TrackDpProps` | Computes motion-dependent properties during tracking (S8, deferred). |
| Lucid | Built: displays native storm and track properties, including the extension columns. |
| Cross-day tracking | Extends tracking and file readers with previous-day links (stage 4). Current runs use the v5 overlap restart. |

See the [storm properties plan](TitanDP_storm_properties_plan.md), the
[v5 server design](TitanDP_v5_server_design.md), and the
[day boundary design](TitanDP_day_boundary_design.md).
