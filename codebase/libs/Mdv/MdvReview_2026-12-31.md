# libs/Mdv code review, 2026-12-31

This review was done before adding multi-threaded compression and
decompression (see `libs/Ncxx/docs/MultiThreadedCompressionPlan.md`). It covers
all of `libs/Mdv/src` (about 91,000 lines) on branch mdvfix-devel at
55ba52909. Each finding was checked by reading the code. The ones marked
(✓) were also checked again separately. Line numbers are relative to
`codebase/libs/Mdv/src/`.

Fixed on the branch already: 94d225538. Since 55ba52909, CfRadial fields
converted to int8/int16 in `_addFieldCfRadial` kept their float min/max.
They are now recomputed.

## A. Bugs: wrong results or undefined behaviour

### A1. Mdvx core

1. **`Mdvx::readFromBuffer` keeps only the last field** (✓)
   (Mdvx/Mdvx_read.cc:1967-2039).
   - The 64-bit rewrite (84008d8a6c) left the create/addField block
     after the two validation loops, so a multi-field buffer
     (`DsMdvxMsg::_getSingleBuffer`, `readUsingBuf`) produces a single
     field.
   - The 32-bit branch steps through the headers using the 64-bit
     sizes, `sizeof(field_header_t)` and `sizeof(vlevel_header_t)`.
   - The length checks use `(int) buf.getLen()`.
2. **A read changes the read request.** With no fields requested,
   `_readVolumeMdv` fills `_readFieldNums` and `_readChunkNums` with all
   the fields and chunks, and never restores them (Mdvx_read.cc:3016-3060;
   Mdvx_xml.cc:1033, 1509-1545).
   - The next read on the same object then loses fields, or fails
     with "out of range".
   - `setReadNoChunks()` applies only to the first read.
   - DsMdvx sends the changed list to the server.
3. **The XML read ignores field and chunk selection**, and appends to
   `_fhdrsFile`, `_vhdrsFile` and `_chdrsFile` without clearing them
   (Mdvx_xml.cc:690-810).
4. **The Mdvx copy constructor leaves `_heartbeatFunc` uninitialised**
   (Mdvx.cc:72-79). `_copy()` also drops `_is64Bit`,
   `_ifForecastWriteAsForecast`, `_overwriteValidTimeByGenTime` and
   `_genTimeForOverwrite`.
5. **`nz` is never checked against the vlevel array size.**
   - On read: Mdvx_read.cc:2831, Mdvx_xml.cc:1354, `dzIsConstant`.
   - `_copyVlevelHeader64to32` silently drops levels from 122 up, and
     `writeToPath` does not force NCF when nz > 122.
6. `_readFieldHeader` fills in missing vlevel types from `_mhdr`
   instead of `_mhdrFile` (about line 2565).
7. `updateMasterHeader` computes the master vlevel type from the last
   field only (Mdvx.cc:717-726).
8. The 64-to-32-bit header copy uses `memcpy` on names into smaller
   fields without a terminator (Mdvx.cc:1218-1229).
9. Data-set-info strings are assumed to be NUL-terminated
   (Mdvx_read.cc:2874).

### A2. MdvxField and the lookup tables

1. **Decompress fails for planes or volumes of 2 GiB or more.** The
   byte-count checks cast to `(int)` (MdvxField.cc:6135, 6153, 6246,
   6264, 6321).
2. **`compress()` truncates plane offsets to 32 bits** (5815-5860).
   `compress64()` is never called. When it is, its `volume_size` leaves
   out the 8-byte `flags64` prefix (5987).
3. **`setPlanePtrs()` writes to vectors after `reserve()`** (UB), so
   `size()` stays 0 and `_copy` never rebuilds the plane pointers. The
   compressed branch also ignores the index header (3961-3985).
4. **`MdvxVsectLut` never computes weights after offsets.**
   `_geometryChanged()` serves both, so a later interpolating field reads
   `_weights` out of bounds (MdvxVsectLut.cc:363). There is also an
   over-read at the grid edge: `xx <= nx-1` (:220).
5. `constrainVertical()` shifts `_vhdr.level[]` but not `_vhdr.type[]`,
   and ignores the return value of `_decompressGzipVol()` (4661-4720).
6. If compression fails, the data is left byte-swapped. `_write_volume`
   ignores the return value of `compressIfRequested()` (5808, 5830,
   6885).
7. The single-plane copy constructor keeps `volume_size` at the size of
   the full volume (192-230). Only MdvxContour uses it, and it never
   writes.
8. Decompress byte-swaps the index in place and trusts its contents. A
   failure part-way through leaves it swapped. There is no length check
   before reading the index.

### A3. NcfMdv (CF netCDF) and Radx

1. **Time-coordinate values ignore the units multiplier** (✓)
   (Ncf2MdvTrans.cc:851).
   - Files with "hours since" or "days since" time axes (most model
     output) get wrong valid times.
   - time_bounds (715-722) also ignores the units.
2. **A variable with no time dimension reads the wrong hyperslab.**
   `_findTimeDim` falls back to the default time dimension, so a
   (z,y,x) variable reads only level 0 (Ncf2MdvField.cc:1058, 1181,
   1328, 1454, 1569; Ncf2MdvTrans.cc:1285).
3. **ASIS int16/int8 packing is off by one** (✓)
   (NcfFieldData.cc:299, 323).
   - The writer uses `bias - shortMin*scale`, while the reader uses
     `offset - 32768*scale`.
   - The MDV maximum (65535 or 255) wraps to `_FillValue`, so it
     becomes missing when written ASIS.
4. **Inverted `loadFromMdvx` test in the CfRadial writer** (✓)
   (Mdv2NcfTrans.cc:2018, 2292).
   - `loadFromMdvx` returns 0 on success, so the radar parameters
     (sweep mode, PRT, Nyquist, nsamples) are never written.
5. **Stack or member overrun when nz > 122.**
   - `_addFieldCfRadial` (2031-2039) has no limit on sweeps.
   - `Ncf2MdvField::_setZAxis` (897-921) does not clamp nz.
   - The memcpy in `NcfVlevelInfo` (NcfVlevelInfo.cc:63) overruns.
6. Specified packing divides by zero on a constant field
   (NcfFieldData.cc:304, 328). `_minOut`/`_maxOut` are taken from a
   stale copy of the header (:176).
7. A local `_projTypeStr` shadows the member (Ncf2MdvField.cc:274), and
   an unknown `grid_mapping_name` is read silently as lat/lon.
8. The byte-read fallback reads one plane at any rank. In the four ndims==4
   blocks, the "tVar/zVar NULL" error text is placed in the success
   branch (Ncf2MdvField.cc:1066-1078).
9. `MdvRadxFile::printNative` never calls `setReadPath` (MdvRadxFile.cc:397).
10. Vsection write: a leak on failure, and an over-read after the 32-bit
    sample-points failure (Mdv2NcfTrans.cc:419-441).
11. SIGMA_Z is written as `atmosphere_sigma_coordinate`, which the reader
    maps to SIGMA_P (NcfVlevelInfo.cc:117).

### A4. DsMdvx, time lists and the URL watcher

1. **`MdvxTimeList::_compileLast` reads through `rend()`** (✓)
   (MdvxTimeList.cc:867). It should use `rbegin()`. This affects every
   "last" time-list request.
2. **`DsMdvxThreaded::_communicate` is never called** (✓). It is not
   virtual and has a different signature, so progress reporting and
   `cancelThread()` do nothing.
   - The pthread use is also wrong: the mutex is unlocked from a
     different thread, and the thread can be joined twice.
   - Flags are raced, members are uninitialised, and the destructor
     does not join the thread.
3. `DsMdvx::_communicate` takes `int msgLen`, which truncates messages
   over 2 GB (DsMdvx.hh:385).
4. `compile()` shifts `_startTime`, `_endTime` and `_searchTime` in
   place, so each call shifts them again (MdvxTimeList.cc:449-456).
5. `_getVolNum` throws on sweep file names that lack `_v`, and
   `_makeSweepVolumesUnique` drops volume 0 (MdvxTimeList.cc:2108, 2148).
6. `_addBestForecast` can return a rejected future forecast (:1794).
7. `DsMdvxTimes::setArchiveFcst` returns `false`, which means success,
   on an internal error (✓) (DsMdvxTimes.cc:198).
8. `DsMdvxInput::reset()` does not rewind in ARCHIVE_FCST mode (:579).
9. `MdvxUrlWatcher`:
   - the forecast constructors never set `_good`;
   - `lt_hours[1]` is read without a size check;
   - non-blocking realtime mode reports new data with `_time = 0`;
   - it calls `exit()` inside the library.
10. `.RAW` file times lose their seconds (MdvxTimeList.cc:1344).
11. In the message protocol, file-header parts are matched by position,
    so they go to the wrong field when only some fields have file
    headers (msg_assemble.cc:2065-2150; msg_get.cc:1926-1985).
12. The time-list URL is taken from the first DS_URL part, which is the
    read URL (msg_get.cc:1687).

### A5. MdvxProj, MdvxPjg, contouring and the climo finders

1. **Heap overrun in `MdvxContour::computeTriangles`** (✓).
   - It appends `max_value`, but the equal-spacing shortcut in
     `_computeIndex` still applies, and its result is not capped.
   - Lucid's WorldPlot reaches this.
2. **`computeLines`/`computeSegments` never draw the top contour level**
   (`_computeIndex` returns nn-1 for `val >= vals[nn-1]`).
3. The MdvxContour copy constructor and `operator=` copy nothing, and
   the constructor leaves members uninitialised.
4. **The MdvxPjg oblique-stereo parameters come from the wrong slots**
   (✓) (MdvxPjg.cc:304): `[1]`/`[2]` should be `[0]`/`[1]`.
5. **MdvxPjg::syncToHdrs uses `max_nx` for `max_ny` and `max_nz`** (✓)
   (MdvxPjg.cc:876-877).
6. **The 18-21 climo bin ends at hour 18 instead of 20** (✓)
   (ThreeHourly*FileFinder.cc:182, 290, 183, 294).
7. The diurnal climo finders call `setMonth` before `setDay`, so a
   search on the 31st rolls into the next month. `DailyFileFinder` has
   the same problem with `setYear` on Feb 29.
8. `ExternalDiurnalFileFinder` does not wrap at midnight and does not
   check for empty lists.
9. `MdvxProj::xy2xyIndex(int&)` truncates toward zero, so points
   slightly below the low edge are accepted. `xy2xyIndex(double&)`
   checks y differently from x (MdvxProj.cc:1100, 1218, 1233). Fixing
   this changes results for about 47 callers.
10. `MdvxProj::initFromProjStr` maps ups to the oblique overload. It has
    no callers, so fix or remove it.
11. `_initFromCoords` resets unhandled projections to a 1x1 lat/lon grid.
    The MdvxPjg `operator=` does not copy `_dataOrdering`.

### A6. oldMdv: the parts still in use

1. `mdv_write.c:438, 571-580`: the fixed stack arrays `[MDV_MAX_VLEVELS]`
   (122) overflow when nz > 122 (✓).
2. `mdv_read.c:1216-1239`: `field_plane` is sized from `max_nz`, but the
   loop runs to each field's `nz`, which is never checked.
3. `mdv_write.c:670`: the return value of `fclose` is ignored before the
   temp file is renamed into place, so a truncated file can be published.
4. `mdv_utils.c:623, 631`: the chunk byte-swap does not check the chunk
   size.

## B. Matters for the multi-threaded compression work

- **The toolsa compress routines are reentrant** (zlib or bzip2 on a
  local stream; the LZO static `Wrkmem` is not used on these paths). So
  compressing or decompressing *separate* MdvxField objects at the same
  time is safe.
- **`const` methods change the object** (`decompress`, `compress`,
  `isCompressed`, `computeMinAndMax`, `_write_volume`), so a field must
  belong to exactly one thread.
- **`_write_volume` undoes any earlier compression:** it calls
  `computeMinAndMax(true)`, which decompresses, then `compressIfRequested`.
  To compress in parallel and then write serially:
  - skip those steps for fields that are already compressed;
  - compute min/max before compressing;
  - keep the file writes serial (the offsets depend on the compressed
    sizes).
- The same compression loop appears in **six places** in
  `msg_assemble.cc` (909, 922, 2015, 2033, 2104, 2136).
  `assembleCompileTimeHeightReturn` duplicates `_addHdrsAndData`.
  Combining them leaves one loop to parallelise.
- DsMdvx messages copy the whole volume twice each way (`MemBuf` then
  `addPart`; `tmpbuf` then `MdvxField`). `_addFieldData` and
  `_addFieldData64` are identical.
- **Shared state on the read path:**
  - one `TaFile`;
  - the remap and vsection lookup tables, which cache lazily without
    locks;
  - `TaPjg::setEarthRadius()`, a global set from `Ncf2MdvField`;
  - `Nc3Error::ncopts` (a static);
  - `Nc3Var::the_cur`;
  - the `umalloc` tracking tables, at debug levels of 1 or more.
- **NCF temporary file names collide:**
  `/tmp/Mdvx_{read,write}NcfBuf_<time to the second>_<pid>.nc` is the
  same for two threads, or two objects, within one second. The name is
  predictable, and the file is not removed on failure
  (Mdvx_ncf.cc:763-779, 893-897).
- **The netCDF read is O(T²) for files with several times:**
  `_setGridData` reads every time step for each time index. It should
  read `[_timeIndex, ...]` only.
- **The netCDF compression level is forced to 4** whenever a field has
  `requested_compression` set, and the readers always set it, so
  `_ncfCompressionLevel` and "off" are ignored for data read from netCDF
  (Mdv2NcfTrans.cc:496-503; Ncf2MdvField.cc:174).
- The write path computes full nx*ny lat/lon arrays even for lat/lon
  grids (NcfGridInfo.cc:132), and NcfFieldData scans min/max three times.
- `_heartbeatFunc` is called from the field loops. It must stay on the
  coordinating thread.
- **Native MDV writes need `MDV_WRITE_FORMAT=FORMAT_MDV`.** Otherwise
  `_checkEnvBeforeWrite` switches the format to NCF (a deliberate 2024
  change), so MDV-format compression matters mainly when reading old
  files and in DsMdvx buffers.

## C. Cleanup and dead code

- **oldMdv:**
  - The old C++ API (16 classes, 8,183 lines) has no users outside
    libs/Mdv (✓).
  - 5,580 lines of C and Fortran are unused: mdv_client, composite,
    convert, radar, print_grid, and the `*_f.c` files.
  - The C API is still used by 9 apps (StormModel, VerifyGrid,
    Test2Dsr, NidsRadial2Mdv, NidsRaster2Mdv, ReadDEM, ReadRUCDEM,
    UpdateMdvFieldNames, mdv_repeat_day). Most of them need only
    read_all or write_all.
  - `libs/titan/src/mdv/RfReadMDV.c` and `RfWriteMdv.c` are dead.
  - The Mdvx code does not depend on oldMdv.
- ClimoStatCalc (19 files) has no users. Neither do HourlyByYear and
  the three TwoHourly* file finders. The remaining finders are heavily
  duplicated, which is the source of bug A5.6.
- `compress`/`compress64` and `decompress`/`_decompress64` are about 100
  duplicated lines each.
- The dead `Mdv2NcfTrans::_addRadarGlobalAttributes` duplicates other
  code.
- `MdvxUrlWatcher::_slow_fcst_getdata` is dead, and `_logDebug` prints
  even with debug off.
- There are `sleep(1)` debug leftovers in MdvxContour (494, 835).
- `#ifdef NOTNOW`/`JUNK` blocks appear in msg_disassemble.cc and
  DsMdvx.hh.
- `MdvxPjg` duplicates `MdvxProj` with less projection support; about
  20 apps use it.
