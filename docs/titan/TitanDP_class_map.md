# TitanDP class map

The diagrams describe the implementation through storm-properties step S2
(repository revision `5d8daa5c2`). App classes live in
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
    StormIdent ..> StormTrack : creates for a run
    InputMdv *-- DsMdvx
    InputMdv *-- DpFields
    DpFields ..> DsMdvx : borrows field buffers
    Identify *-- ClumpingMgr
    Identify *-- Props
    Identify *-- Verify
    Identify *-- StormsFileWriter
    Identify ..> OutputMdv : optional gridded output
    Identify ..> Dataset : appends scan and storm rows
    Props *-- Area
    Area *-- Boundary
    Props *-- DpAccumulator
    Props ..> ModelProfile : legacy temperature properties
    Props ..> StormRows : computes
    DpAccumulator ..> DpFields : via InputMdv
    DpAccumulator ..> DpProps : finish output parameter
```

- `TitanDP` loads command-line arguments and TDRP parameters and dispatches
  the run mode. `DataTimes` supplies scan times to `StormIdent`.
  `Worker` is the common base for app helpers such as `StormIdent`,
  `InputMdv`, `Identify`, `Props`, and `StormTrack`.
- `InputMdv` owns the active volume. `DpFields` selects fields by role
  and exposes views into that volume following the grid checks. Those views
  expire when the volume is replaced. `ModelProfile` provides profiles for
  legacy temperature calculations and the early-motion wind override.
- `Identify` uses `ClumpingMgr` to identify connected storm regions.
  `Props` computes per-storm summaries and detail rows. `StormRows` stages
  the summary, layers, histograms, voxel runs and projected runs before
  `Identify` commits the scan to the day dataset and storms file.
- At S2, `DpAccumulator` visits storm-cell intervals and counts valid
  samples for diagnostics. The compiled `DpProps` fields still carry
  their missing values.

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
columns.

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

| Type or consumer | Planned relationship |
| --- | --- |
| `TempGrid` | Supplies radar-grid temperature and crossing heights to the enhanced property calculations. |
| `LtgCounter` | Runs after a scan's storms have been identified and assigns strikes to storms. |
| `TrackDpProps` | Computes motion-dependent properties during tracking. |
| Lucid | Displays native enhanced storm and track properties. |
| Cross-day tracking | Extends tracking and file readers with previous-day links. Current runs use the v5 overlap restart. |

See the [storm properties plan](TitanDP_storm_properties_plan.md), the
[v5 server design](TitanDP_v5_server_design.md), and the
[day boundary design](TitanDP_day_boundary_design.md).
