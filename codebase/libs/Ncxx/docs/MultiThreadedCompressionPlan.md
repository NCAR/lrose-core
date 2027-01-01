# Plan: multi-threaded netCDF compression in Ncxx, Radx and Mdv

This plan builds on [MultiThreadedCompression.md](MultiThreadedCompression.md),
which explains the technique and gives the measurements. The goal is to
switch on multi-threaded compression for all the netCDF-4 writers in Radx and
Mdv with **no API changes**, controlled by environment variables. It can
become the default once it has been proven in operations, with the
environment variables kept as off switches.

The same technique also works in reverse, for reading: phase 5 below
decompresses the chunks on threads. Faster writing helps the programs that
produce the files (such as RadxCartDP); faster reading helps the programs that
consume them (such as TitanDP, which spends about half of its read time in
decompression).

## Status

**2026-12-31, phase 1 started (branch mdvfix-devel).**

* `NcxxMtCompress` is in Ncxx (`include/Ncxx/NcxxMtCompress.hh`,
  `Ncxx/NcxxMtCompress.cc`), with `NCXX_MT_COMPRESS`,
  `NCXX_MT_COMPRESS_THREADS` and `NCXX_MT_COMPRESS_DEBUG`. The pipeline
  runs across all the compressed variables of a file, so the threads stay
  busy even when each variable has only a few chunks.
* Unit test: `test/mt_compress_test.cc` and `test/mt_compress_test.sh`.
  For netCDF-4 and netCDF-4 classic files (groups, strings, chars, scalars,
  edge chunks, an unchunked variable, a variable named like a dimension, an
  unlimited dimension), the output has the same `ncdump -hs` header as
  netCDF's own compression, `h5diff` finds no data differences, and every
  variable reads back identical to the source. Tested with level 4 without
  shuffle and level 6 with shuffle. netCDF-3 input is refused.
* The Mdv writer uses it (`Mdv2NcfTrans::writeCf`, `NcfFieldData`), so all
  Mdvx NCF output can use it, including RadxCartDP's.
* KFTG volume (27 fields, 800 x 800 x 34, int16, 1.1 GB raw, 364 MB
  compressed), `MdvConvert -netcdf4`, 8 cores:

  | Compression | Total | Compression stage |
  |---|---|---|
  | netCDF (single-threaded) | 23.2 s | |
  | NcxxMtCompress, 1 thread | 23.1 s | 16.3 s |
  | NcxxMtCompress, 2 threads | 15.2 s | 8.5 s |
  | NcxxMtCompress, 4 threads | 12.2 s | 4.7 s |
  | NcxxMtCompress, 8 threads | 10.2 s | 3.4 s |

  The headers are the same apart from the write time, and `h5diff` finds the
  data identical. The files differ in size by 149 bytes. The remaining
  ~6.7 s is reading the input and writing the raw file.
* The Radx writers use it: NcfRadxFile (CfRadial 1), Cf2RadxFile
  (CfRadial 2) and Fm301RadxFile (FM301). The shared code is in RadxFile
  (`_mtCompressInit`, `_mtCompressAddVar`, `_mtCompressAndRename`). Each
  writer's `_setCompression` records the full variable path (with the sweep
  group for Cf2 and FM301) instead of defining deflate, and the rename after
  close goes through `_mtCompressAndRename`. It is active only for netCDF-4
  and netCDF-4 classic output with compression on. Because RadxFile gained
  members, apps must be rebuilt against the new headers: an old RadxConvert
  binary crashes with the new libRadx.
* S-Pol volume (86 MB compressed), `RadxConvert`, 8 cores, total run time:

  | Output | netCDF | NcxxMtCompress | Compression stage (MT) |
  |---|---|---|---|
  | CfRadial 1 (49 fields) | 4.4 s | 2.3 s | 0.6 s |
  | CfRadial 2 (392 sweep fields) | 4.9 s | 2.9 s | 0.6 s |
  | FM301 (392 sweep fields) | 5.0 s | 3.0 s | 0.6 s |

  For each format, the `ncdump -hs` headers and the full `ncdump` data are
  identical apart from the `created` attribute. netCDF-3 output is not
  affected.

**2026-12-31, phase 5 started (branch mdvfix-devel).**

* `NcxxMtDecompress::readVara` is in Ncxx (`include/Ncxx/NcxxMtDecompress.hh`,
  `Ncxx/NcxxMtDecompress.cc`). It is a drop-in for `nc_get_vara` on a
  netCDF-4 file open read-only. It opens the same file with HDF5, finds the
  dataset (group path, and netCDF's `_nc4_non_coord_` prefix), reads the
  stored chunks the request covers with `H5Dread_chunk` on the calling
  thread, and inflates them (deflate, optionally shuffle, honouring the
  per-chunk filter mask) on worker threads, each copying its part into the
  caller's buffer. Unwritten chunks get the dataset's fill value. It
  declines (returns 1, and the caller uses `nc_get_vara`) for anything else:
  other filters, unchunked or uncompressed data, non-native byte order, a
  type conversion, a file open for writing, requests under 256 KB, or any
  HDF5 error. Needs HDF5 1.10.5 (`H5Dget_chunk_info_by_coord`).
* Controlled by `NCXX_MT_DECOMPRESS` (default `FALSE`) and
  `NCXX_MT_DECOMPRESS_DEBUG`; the thread count is shared with
  `NCXX_MT_COMPRESS_THREADS`.
* Test: `test/mt_decompress_test.cc`. `-make` writes a synthetic file (edge
  chunks, shuffle, unwritten chunks with a fill value, int8/int16/int64/
  float/double, a variable named like a dimension, a group, big-endian and
  unchunked variables). For each variable it compares whole-variable, first
  and last slab, and interior hyperslab reads with `nc_get_vara`, byte for
  byte. It passes on the synthetic file, KFTG Cartesian volumes and CfRadial
  1 and 2 files.
* KFTG volume (800 x 800 x 34 fields, chunks of one plane), whole-variable
  reads of all fields: `nc_get_vara` 2.4 s; `readVara` 2.4 s with 1 thread,
  1.3 s with 2, 0.77 s with 4, 0.62 s with 8.
* The Mdv reader uses it: `Ncf2MdvField::_readVolume` tries `readVara` first.
  `PrintMdv -data` output on a KFTG volume is identical with it on and off.
  TitanDP, KFTG busy window (2015-06-26 04:00-06:00): 71.5 s off, 46.9 s on
  (8 threads), storms and tracks files identical apart from `file_time`.
* The Radx CfRadial 1 reader uses it: `NcfRadxFile`'s `_add*FieldToRays`
  try `readVara` first, through a file-static helper (no header change).
  CfRadial 1 fields (`n_points`, about 8 chunks per field in the S-Pol
  files) gain per variable: 0.71 s to 0.39 s for all the fields of one
  volume. `RadxPrint -data` output is identical with it on and off, and
  `RadxConvert -cf_classic` on an S-Pol volume goes from 3.8 s to 3.6 s
  (the write dominates), with identical output.
* CfRadial 2 and FM301 readers are not wired in. Their sweep fields are one chunk each,
  so a per-variable read gains nothing; they would need a batch call that
  reads many variables through one pipeline. That is not a priority
  (decided 2026-12-31).

## Guiding principles

1. **Same output, faster.** Turning the feature on must not change what a file
   contains: the same variables, attributes, dimensions, chunk shapes,
   compression level and shuffle setting as the writer produces today. Only
   the time taken changes. Then `h5diff` and `ncdump -hs` comparisons are a
   complete test.
2. **One implementation, in Ncxx.** Radx and Mdv both already link Ncxx
   (`Radx` links `Ncxx`, and the Mdv netCDF code uses `Ncxx/Nc3xFile.hh`). The
   threading, HDF5 and zlib code lives in one class there. Each writer gains
   only a few lines.
3. **Fail safe.** If anything unexpected happens (a netCDF-3 file, an
   unsupported type, an HDF5 error), the writer still produces a correct file
   and logs a warning.
4. **Off by default** until it has been tested in operations.

## The approach for phase 1: compress on copy

Of the variants in MultiThreadedCompression.md, phase 1 should use
**compress on copy** (variant b):

1. The writer works as now but **skips `nc_def_var_deflate`**, so it writes
   an uncompressed netCDF-4 file to its temporary path. That is fast (0.33 s
   for 346 MB in the tests).
2. After the writer has closed the file, one call does the rest:
   `NcxxMtCompress::compressFile(tmpPath, compressedTmpPath, ...)`. It copies
   the file, compressing the large variables on threads.
3. The writer renames the compressed file to the final path, as it does now.

Why this approach rather than deferring the direct chunk writes inside the
writers (the "recommended approach" in the technique document, which avoids
the temporary file):

* **It works the same way for every writer.** The netCDF writers use three
  different interfaces:
  * `NcxxVar` (Cf2RadxFile, Fm301RadxFile, LeoCf2RadxFile)
  * `Nc3xFile`/`Nc3Var`, plus direct `nc_def_var_deflate` calls
    (NcfRadxFile, ForayNcRadxFile, Mdv `NcfFieldData`)
  * `nc_*` C calls mixed in with both

  Deferring writes would mean intercepting every `put`/`putVal` in both
  wrapper layers, including partial (start/count) writes, and holding the
  data until the file is closed. Compress on copy needs none of that, and it
  handles groups (CfRadial2 sweeps) without extra work.
* **Most writers already write to a temporary file and rename it:**
  `NcfRadxFile_write.cc:364/491`, `Cf2RadxFile_write.cc:350/477`, and Fm301
  the same way. The new step goes between the close and the rename.
* **The extra cost is small.** Writing and reading the uncompressed file
  takes far less time than compressing it. Phase 1 logs the time of each
  stage, so we can measure whether phase 2 is worth doing.

## Phase 1 in detail

### 1. Ncxx: a new class `NcxxMtCompress`

Files: `include/Ncxx/NcxxMtCompress.hh` and `Ncxx/NcxxMtCompress.cc`, added to
the explicit `SRCS` list in `src/CMakeLists.txt`.

```cpp
class NcxxMtCompress {
public:

  // Settings from the environment (read once, cached).
  static bool isEnabled();     // NCXX_MT_COMPRESS=TRUE, and HDF5 >= 1.10.3
  static int  getNThreads();   // NCXX_MT_COMPRESS_THREADS, 0 or unset = auto
  static bool getDebug();      // NCXX_MT_COMPRESS_DEBUG=TRUE

  // Copy srcPath (netCDF-4, written uncompressed) to dstPath, applying
  // shuffle/deflate to the listed variables. Variable names are full
  // paths, e.g. "/DBZ" or "/sweep_0001/DBZ".
  // If compressVars is empty, compress every numeric variable of at least
  // minBytes.
  // dstPath is written via dstPath + ".tmp" and renamed, so readers never
  // see a partly written file.
  // Returns 0 on success, -1 on failure (errStr says why; dstPath is not
  // created).
  static int compressFile(const std::string &srcPath,
                          const std::string &dstPath,
                          int deflateLevel,
                          bool shuffle,
                          const std::vector<std::string> &compressVars,
                          std::string &errStr,
                          int nThreads = 0,          // 0 = getNThreads()
                          size_t minBytes = 65536);
};
```

How `compressFile` works:

1. **Open the source** with `nc_open`. Find its format
   (`nc_inq_format`). If it isn't `NC_FORMAT_NETCDF4` or
   `NC_FORMAT_NETCDF4_CLASSIC`, return -1.
2. **Define the destination** with `nc_create`, using the same format flags
   (`NC_NETCDF4`, plus `NC_CLASSIC_MODEL` when the source has it) and
   `NC_NOFILL`. Copy recursively, in creation order: groups, dimensions
   (keeping unlimited ones unlimited), global and variable attributes
   (`nc_copy_att`), and variable definitions.
   * For a variable to be compressed: keep the source's chunk shape if it is
     chunked (Mdv sets one plane per chunk). Otherwise let netCDF choose its
     default chunk shape by calling only `nc_def_var_deflate`, which is
     exactly what happens today when the writer compresses. Then read the
     chosen shape back with `nc_inq_var_chunking`.
   * User-defined types (compound, vlen, enum, opaque) aren't used by the
     LROSE writers. If one turns up, return -1 so the caller falls back.
3. **Copy the small and non-compressed variables through netCDF**
   (`nc_get_vara` and `nc_put_vara`), including `NC_STRING` and `NC_CHAR`.
   * If a variable to be compressed has an unlimited dimension, also copy it
     through netCDF with deflate on. This is single-threaded but correct, and
     none of the current writers use unlimited dimensions. It can be added to
     the fast path later with `H5Dset_extent`.
4. `nc_close` the destination. `H5Fopen` it, read-write.
5. **For each compressed variable, run a three-stage pipeline:**
   * The **main thread** reads one chunk-sized region at a time from the
     source (`nc_get_vara` with the file type, so no conversion happens). If
     the source is chunked in the same shape, it uses `H5Dread_chunk`
     instead.
   * A **bounded queue** (about 4 × nThreads chunks) feeds the
     **worker threads**. Each pads edge chunks with the fill value, applies
     shuffle, and runs `compress2`.
   * The **main thread** writes the finished chunks with
     `H5Dwrite_chunk(..., filter_mask = 0, ...)`.

   All netCDF and HDF5 calls stay on the main thread. Memory use stays at
   about (queue + threads) × chunk size, whatever the size of the variable.
6. `H5Fclose`, rename `dstPath.tmp` to `dstPath`, close the source.
7. Debug output: the time for each stage and each variable, the number of
   bytes in and out, and the compression ratio.

Compile-time guard: if `!H5_VERSION_GE(1,10,3)`, `isEnabled()` always
returns false. That keeps Mamba, macOS and old system builds working.

### 2. Environment variables

These are read in Ncxx and shared by all the writers. Their style follows the
existing `MDV_WRITE_FORMAT`, `MDV_NCF_COMPRESS` and so on: values are
`TRUE`/`FALSE`, case-insensitive.

| Variable | Default (phase 1) | Meaning |
|---|---|---|
| `NCXX_MT_COMPRESS` | `FALSE` | Use multi-threaded compression for netCDF-4 output that would have been compressed anyway. |
| `NCXX_MT_COMPRESS_THREADS` | `0` = auto: `min(hardware_concurrency, 8)` | Number of compression threads. When several processes share a machine (for example 4 RadxCartDP jobs on 8 cores), set this to about cores ÷ processes. |
| `NCXX_MT_COMPRESS_DEBUG` | `FALSE` | Print timing and size per variable to stderr. |

These variables only change **how** compression is done. **Whether** to
compress, and at what level, still comes from the existing controls:
`RadxFile::setCompressionLevel`/`_writeCompressed`, `MDV_NCF_COMPRESS` and
`MDV_NCF_COMPRESSION_LEVEL`, and the apps' TDRP parameters. So turning the
feature on never changes which files are compressed.

### 3. The change in each writer

Every writer follows the same pattern:

```cpp
// at the start of the write
bool mtCompress = NcxxMtCompress::isEnabled() && _writeCompressed
                  && (format is NETCDF4 or NETCDF4_CLASSIC);
std::vector<std::string> mtVars;

// in _setCompression(var):
if (mtCompress) {
  mtVars.push_back(fullVarName);   // e.g. "/" + name, or "/sweep_0001/" + name
  return 0;                        // don't call nc_def_var_deflate
}

// after the file is closed, before the rename:
if (mtCompress) {
  std::string ctmp = _tmpPath + ".mtc";
  std::string err;
  if (NcxxMtCompress::compressFile(_tmpPath, ctmp, _compressionLevel,
                                   shuffle, mtVars, err) == 0) {
    unlink(_tmpPath.c_str());
    _tmpPath = ctmp;
  } else {
    cerr << "WARNING - multi-threaded compression failed, "
         << "writing uncompressed: " << err << endl;
  }
}
rename(_tmpPath, _pathInUse);
```

`shuffle` is whatever the writer uses today: `0` in NcfRadxFile and the Mdv
NcfFieldData, `false` in the `NcxxVar::setCompression` callers. Keeping it
the same keeps the output the same.

| Library | File | Hook | Notes |
|---|---|---|---|
| Radx | `Ncf/NcfRadxFile_write.cc` | `_setCompression` (l. 3858), close/rename (l. 491) | CfRadial1; the most widely used. Do this one first. |
| Radx | `Cf2/Cf2RadxFile_write.cc` | `_setCompression` (l. 3305), rename (l. 477) | CfRadial2: variables are in sweep groups; use full paths. |
| Radx | `Fm301/Fm301RadxFile_write.cc` | `_setCompression` (l. 3400) | Same as Cf2. |
| Radx | `ForayNc/ForayNcRadxFile_write.cc` | `_setCompression` (l. 1860) | Low priority. |
| Mdv | `NcfMdv/NcfFieldData.cc` | `_setCompression` (l. 563) | Records variable names on the translator. |
| Mdv | `NcfMdv/Mdv2NcfTrans.cc` | `_openNcFile`/`_closeNcFile` (l. 546/581) | It currently writes **directly to the final path**. In MT mode, open `path + ".mtc_raw.tmp"` instead, and call `compressFile(raw, path)` after closing. `compressFile` writes atomically, so as a side effect readers no longer see partly written NCF files. Both `Mdvx::_writeAsNcf` and `_writeToNcfBuf` go through `writeCf`, so both benefit. |

The Nc3x helper `Nc3xFile::setCompression` (Ncxx `Nc3xFile.cc:1613`) and
`NcxxVar::setCompression` stay as they are. The decision is made in the
writers, which know the file path and when the file is closed. That keeps
low-level Ncxx behaviour unchanged for other users.

### 4. Testing in phase 1

1. **A unit test** in `libs/Ncxx/test`, extending `mt_deflate_test.cc`. It
   runs `compressFile` on files containing groups, strings, 1-D/2-D/3-D
   variables, edge chunks, classic-model files and an unlimited dimension,
   and checks the result with `h5diff` and `nc_get_var`.
2. **Comparison of each writer's output.** For each writer, write the same
   data with `NCXX_MT_COMPRESS` unset and set:
   * `RadxConvert -cfradial`, `-cfradial2`, `-fm301`
   * Mdvx NCF output (for example RadxCartDP / Radx2Grid with MDV→NCF)

   Then compare. The test passes when:
   * `h5diff` reports no differences
   * `ncdump -hs` headers are the same, apart from `_NCProperties`/superblock
   * the file sizes are within a few kB
   * RadxPrint, PrintMdv and Titan read both files the same way
3. **Timing.** Run with `NCXX_MT_COMPRESS_THREADS` = 1, 2, 4, 8 on a realistic
   RadxCartDP volume, with `NCXX_MT_COMPRESS_DEBUG` on to get the time for
   each stage. That tells us how much time the temporary file costs.

## Phase 2: operational trial

* Set `NCXX_MT_COMPRESS=TRUE` in a parallel or shadow pipeline, for example
  the TitanDP KFTG reprocessing and one real-time radar. Leave production
  unchanged.
* Every day, compare a sample of output files against the production files
  with `h5diff`. Watch CPU, memory and disk use (the uncompressed temporary
  file needs ~3–5× the final size, briefly, in the output directory). Watch
  for warnings that the code fell back to uncompressed output.
* Choose the default thread count from what we see. A machine running several
  processes needs a lower default than one running a single process.

## Phase 3: make it the default

**Decided 2026-12-31:** control stays with the environment variables, and
the library APIs stay as they are. No new API calls or TDRP parameters.

* For now, test with the environment variables set (`NCXX_MT_COMPRESS`,
  `NCXX_MT_DECOMPRESS`).
* If the testing holds up, change the defaults of `NCXX_MT_COMPRESS` and
  `NCXX_MT_DECOMPRESS` to `TRUE`. The variables then stay as off switches
  (`FALSE`) for anyone who wants the single-threaded behaviour, and
  `NCXX_MT_COMPRESS_THREADS` still sets the thread count.
* Optional, separate decision: turn on **shuffle** for float fields. It
  usually improves float compression noticeably and speeds up deflate. It
  changes the output (still readable everywhere), so it deserves its own
  switch and its own test.

## Phase 4 (only if phase 1 timings justify it): direct write without the temporary file

If the temporary file is a significant share of the write time for large
volumes, add deferred compression to `NcxxFile`/`NcxxVar`, and to `Nc3xFile`
if needed:

* Variables marked for MT compression are defined with chunking + deflate +
  `NC_NOFILL`.
* Their `put` calls copy the data into a buffer held for the file.
* On `close()`, the file is closed with netCDF, opened with HDF5, and the
  buffered data is compressed and written with `H5Dwrite_chunk` (the
  "recommended approach" in the technique document).

This is more work, because every put overload and partial writes have to be
handled, so it should be done only for the writers that need it. They can use
the same `compressFile` worker pipeline.

Separately, `H5Dread_chunk` + `H5Dwrite_chunk` make it cheap to merge
per-process files (the `NcxxWriteMult.cc` idea), because chunks are copied
without being decompressed. That is worth doing if multi-process writing is
ever pursued.

## Phase 5: multi-threaded decompression on read

Phases 1 to 4 make files faster to **write**. They don't make them faster to
**read**: the files hold the same compressed chunks, and every reader still
inflates them one at a time on one thread. For programs that read many large
compressed volumes, that is now the main cost.

**Why it matters.** The TitanDP threading review
(`docs/titan/TitanDP_threading_review.md`, 2026-12-31) sampled TitanDP on the
KFTG case, reading the CF netCDF volumes that RadxCartDP writes. About 95% of
the run time was in reading the input volumes, and about half of that was
HDF5 reading chunks and zlib inflating them. (Most of the rest was repeated
min/max scans in `MdvxField`, a separate fix in libs/Mdv; once that is fixed,
decompression becomes an even larger share.) The same applies to any program
that reads compressed netCDF-4 through Mdvx or Radx.

**The approach: the read-side mirror of compress on copy.** All HDF5 calls
stay on one thread, as in phase 1; only zlib runs on worker threads.

1. Open the file with HDF5, read-only, and find the variable's dataset. Check
   its filter pipeline (`H5Pget_filter2` on the creation property list). Use
   the threaded path only for deflate, with or without shuffle. Anything else
   (szip, fletcher32, unknown filters), an unchunked or uncompressed dataset,
   or any HDF5 error goes back to the normal `nc_get_vara` read.
2. The **main thread** reads each chunk the request covers with
   `H5Dread_chunk`, which returns the stored, still compressed bytes and the
   chunk's filter mask. It uses `H5Dget_chunk_info` to skip chunks that were
   never written, which hold the fill value.
3. A **bounded queue** (about 4 × nThreads chunks) feeds the worker threads.
   Each inflates its chunk with zlib (`uncompress`), undoes shuffle if it was
   used, honours the per-chunk filter mask (a chunk stored unfiltered is only
   copied), and copies the part of the chunk that the request covers into the
   caller's array. Edge chunks are cropped to the variable's size. Each worker
   writes to a part of the array no other worker touches, so no locking is
   needed beyond the queue.
4. Byte order: convert if the stored type is not native, as netCDF does.

**Where it goes.** A new reading entry point in Ncxx, next to
`NcxxMtCompress`, for example
`NcxxMtDecompress::readVar(path, varName, start, count, buf, nThreads)`, plus
one call in each of the readers that matter:

* Mdv: `Ncf2MdvField::_setGridData`, which today reads each field with
  `Nc3Var::get` (that is, `nc_get_vara`, single-threaded).
* Radx: the CfRadial readers' `NcxxVar::getVal` calls for the large field
  variables.

Controlled the same way as the writing side: `NCXX_MT_DECOMPRESS` (default
`FALSE` until proven), sharing `NCXX_MT_COMPRESS_THREADS` for the thread
count.

**Questions to settle first.**

* **Finding the dataset.** netCDF-C doesn't expose the HDF5 dataset handle of
  an open variable. Two options: open the file a second time with `H5Fopen`
  read-only (HDF5 shares the open file inside one process), or do the whole
  variable read with HDF5. Either way the dataset name must follow netCDF's
  naming, including its `_nc4_non_coord_` prefix for a variable named like a
  dimension, and groups.
* **The gain.** This is worth doing only if inflate dominates over the serial
  `H5Dread_chunk` calls. First measure the split on the KFTG volumes, for
  example with a small test program like the phase 1 one. In the TitanDP
  samples, inflate was about two thirds of the HDF5 time (43 of 67 samples).
* **Exactness.** The data read must be identical to `nc_get_vara`'s,
  including the fill value and missing chunks. Test against it, variable by
  variable, on real files.
* **Order.** Do this after the libs/Mdv min/max fix, so that the
  measurements show what's left.

## Risks and open questions

* **Disk space for the temporary file.** The uncompressed file is briefly
  ~3–5× the final size. If that is a problem on small real-time disks, add an
  optional `NCXX_MT_COMPRESS_TMP_DIR` (for example `/dev/shm`), bearing in
  mind that `/dev/shm` uses RAM.
* **HDF5 version on the target systems.** Version 1.10.3 or later is needed.
  RHEL 8/9, Ubuntu 20.04+ and conda all have it. Older systems quietly fall
  back to normal compression.
* **Thread oversubscription.** With several processes on one machine, the
  auto thread count can oversubscribe the CPUs. That costs throughput, not
  correctness. The phase 2 trial should settle the default.
* **Identical output, as measured.** In the test, the size of the multi-threaded
  file differed from netCDF's own output by 0.05 %, from metadata
  layout. The data was identical. Exact byte-for-byte equality of the files
  isn't expected and shouldn't be used as the test; `h5diff` should.
