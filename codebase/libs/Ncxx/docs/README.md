# Ncxx docs

## Contents

| Document | Purpose |
|---|---|
| [MultiThreadedCompression.md](MultiThreadedCompression.md) | Why netCDF-4 compression is slow, the approaches for multi-threading it, and the prototype measurements |
| [MultiThreadedCompressionPlan.md](MultiThreadedCompressionPlan.md) | The implementation plan by phase, with the current status and timings |

## Multi-threaded compression and decompression

Ncxx can compress netCDF-4 data on write (`NcxxMtCompress`) and decompress
it on read (`NcxxMtDecompress`) using several threads. The output files and
the data read are the same as with netCDF alone; only the time taken
changes. Both are off by default and are controlled by environment
variables.

### Environment variables

| Variable | Default | Used by | Effect |
|---|---|---|---|
| `NCXX_MT_COMPRESS` | `FALSE` | writing | Turns on multi-threaded compression when writing netCDF-4 files. |
| `NCXX_MT_DECOMPRESS` | `FALSE` | reading | Turns on multi-threaded decompression when reading netCDF-4 files. |
| `NCXX_MT_COMPRESS_THREADS` | `0` | both | Number of worker threads. `0`, unset or an invalid value means the number of cores, capped at 8. |
| `NCXX_MT_COMPRESS_DEBUG` | `FALSE` | writing | Prints, for each file, the thread count and timings, and for each variable the size before and after compression and the ratio. Output goes to stderr. |
| `NCXX_MT_DECOMPRESS_DEBUG` | `FALSE` | reading | Prints a line for each threaded read (chunk count, bytes, threads, time), and why a variable wasn't read on the threaded path. Output goes to stderr. |

The on/off variables accept `TRUE` or `FALSE` in any case; any other value
is ignored and the default applies. All of them are read once per process,
the first time they are used, so set them before the program starts.

### Where they take effect

**Compression** (`NCXX_MT_COMPRESS`):

* Mdv netCDF output (`Mdv2NcfTrans`).
* Radx CfRadial 1, CfRadial 2 and FM301 writers (`NcfRadxFile`,
  `Cf2RadxFile`, `Fm301RadxFile`).
* Only when the output format is netCDF-4 or netCDF-4 classic and
  compression is requested. netCDF-3 output is unaffected.
* If the multi-threaded step fails, the file is written uncompressed and a
  warning is printed.

**Decompression** (`NCXX_MT_DECOMPRESS`):

* Mdv netCDF reads (`Ncf2MdvField`).
* Radx CfRadial 1 reads (`NcfRadxFile`).
* Only for chunked, deflate-compressed variables (with or without shuffle)
  in native byte order, in files opened read-only. Reads under 256 KB are
  skipped. In every other case the normal netCDF read is used.

Both need HDF5 1.10.5 or later (1.10.3 for compression only); with older
versions they stay off.

### Example

For example, for a TitanDP run (csh):

```
setenv NCXX_MT_COMPRESS TRUE
setenv NCXX_MT_DECOMPRESS TRUE
setenv NCXX_MT_COMPRESS_THREADS 8   # optional
```

If several such processes run on one machine, consider a lower
`NCXX_MT_COMPRESS_THREADS`, so that together they don't ask for more
threads than there are cores.

### Tests

* `libs/Ncxx/test/mt_compress_test.sh` builds and runs
  `mt_compress_test.cc`, and compares its output with netCDF's own
  compression using `ncdump -hs` and `h5diff`.
* `libs/Ncxx/test/mt_decompress_test.cc` compares `NcxxMtDecompress` reads
  with `nc_get_vara`, byte for byte, for every variable in the files given.
  `-make <file>` writes a synthetic test file.
