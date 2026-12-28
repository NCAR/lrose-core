# Multi-threaded compression for netCDF-4 files

## The problem

netCDF-4 compression is done by the HDF5 filter pipeline. When `nc_put_var*`
writes a variable that uses `nc_def_var_deflate()`, HDF5 shuffles and deflates
the chunks one at a time on the calling thread. Neither netCDF-C nor HDF5 can
be called from more than one thread (our HDF5 build doesn't define
`H5_HAVE_THREADSAFE`, and even a thread-safe build just holds one global lock).
So compression runs on one core, and it usually takes most of the time spent
writing a file.

This document shows how to do the compression on many threads and still
produce a standard netCDF-4 file. Any netCDF reader can open it with no plugins
and no special code.

## Overview

HDF5 can read and write a chunk's stored bytes directly, without going
through the filter pipeline:

| Function | Since | Purpose |
|---|---|---|
| `H5Dwrite_chunk(dset, dxpl, filter_mask, offset, nbytes, buf)` | 1.10.3 (was `H5DOwrite_chunk` in libhdf5_hl from 1.8.11) | writes bytes you have already filtered as one chunk |
| `H5Dread_chunk(dset, dxpl, offset, &filter_mask, buf)` | 1.10.3 | reads a chunk's stored bytes, still compressed |
| `H5Dget_num_chunks`, `H5Dget_chunk_info`, `H5Dget_chunk_storage_size` | 1.10.5 | list the chunks that exist and their sizes |

Our build has HDF5 1.12.1 and netCDF 4.8.1, which provide all of these.

The HDF5 filters that netCDF uses are simple and fully documented, so we can
produce their output ourselves:

* **Deflate** (`H5Z_FILTER_DEFLATE`, id 1) stores the output of zlib's
  `compress2(dst, &dlen, src, slen, level)`: a standard zlib stream with header
  and adler32 checksum.
* **Shuffle** (`H5Z_FILTER_SHUFFLE`, id 2) is a byte transpose. Byte `j` of
  element `i` goes to `out[j*nelem + i]`, where `nelem` is the number of
  elements in a full chunk.
* The pipeline order on write is shuffle, then deflate, which is the order in
  which `nc_def_var_deflate` adds them.

The compression itself (gather, shuffle, `compress2`) is plain CPU work with no
library state, so it can run on any number of threads. Only the
`H5Dwrite_chunk` calls have to be serialized, and they are cheap because each
one just writes bytes to the file.

## Recommended approach: define with netCDF, write the chunks with HDF5

You don't need a temporary uncompressed file.

1. **Define the file with netCDF** as usual: dimensions, variables, attributes,
   groups. For each large variable to be compressed:
   * set chunking explicitly: `nc_def_var_chunking(ncid, varid, NC_CHUNKED, chunks)`
   * set the filters: `nc_def_var_deflate(ncid, varid, shuffle, 1, level)`
   * turn off fill: `nc_def_var_fill(ncid, varid, 1, NULL)`, or call
     `nc_set_fill(ncid, NC_NOFILL, ...)`. With no fill, HDF5 allocates no
     chunk until one is written.

   Write the small variables (coordinates, time, scalars, strings) through
   netCDF as usual. **Don't write the large variables. Close the file with
   `nc_close()`.**

   The file now contains all netCDF metadata (dimension scales,
   `_Netcdf4Dimid`, `_NCProperties`, attributes) and each large dataset's
   filter pipeline, but no chunks for the large variables.

2. **Reopen the file with HDF5**: `H5Fopen(path, H5F_ACC_RDWR, H5P_DEFAULT)`,
   then `H5Dopen2(fid, varName, H5P_DEFAULT)` for each large variable.
   Variables in subgroups have the path `"/group/var"`.

3. **Compress the chunks on worker threads.** For each chunk, copy it out of
   the in-memory array into a full-size chunk buffer, then shuffle it and run
   `compress2` on it.

4. **Write the chunks from one thread** with
   `H5Dwrite_chunk(dset, H5P_DEFAULT, 0, offset, nbytes, buf)`. A filter mask
   of `0` means that every filter in the dataset's pipeline was applied. The
   `offset` is in element coordinates and must be a multiple of the chunk
   shape.

5. Close the datasets and the file with `H5Dclose` and `H5Fclose`. The result
   is an ordinary netCDF-4 file.

### Core code

```cpp
// HDF5 shuffle filter, byte-for-byte as H5Z_filter_shuffle
static void shuffle(const uint8_t *in, uint8_t *out, size_t nelem, size_t esize) {
  for (size_t i = 0; i < nelem; i++)
    for (size_t j = 0; j < esize; j++)
      out[j * nelem + i] = in[i * esize + j];
}

struct Chunk { hsize_t off[3]; std::vector<uint8_t> data; };

// arr is the full [NZ][NY][NX] float array; chunk shape is CZ x CY x CX
void writeVarDirect(hid_t dset, const float *arr, int nthreads, int level) {
  std::vector<Chunk> chunks;
  for (hsize_t z = 0; z < NZ; z += CZ)
    for (hsize_t y = 0; y < NY; y += CY)
      for (hsize_t x = 0; x < NX; x += CX)
        chunks.push_back(Chunk{{z, y, x}, {}});

  std::atomic<size_t> next(0);
  auto worker = [&]() {
    const size_t nelem = CZ * CY * CX, nbytes = nelem * sizeof(float);
    std::vector<float> raw(nelem);
    std::vector<uint8_t> shuf(nbytes);
    for (size_t k; (k = next++) < chunks.size(); ) {
      Chunk &c = chunks[k];
      // edge chunks are stored at full chunk size: pad the part outside the array
      std::fill(raw.begin(), raw.end(), fillValue);
      for (size_t z = 0; z < CZ && c.off[0] + z < NZ; z++)
        for (size_t y = 0; y < CY && c.off[1] + y < NY; y++)
          memcpy(&raw[(z * CY + y) * CX],
                 &arr[((c.off[0] + z) * NY + c.off[1] + y) * NX + c.off[2]],
                 std::min<size_t>(CX, NX - c.off[2]) * sizeof(float));
      shuffle((const uint8_t *) raw.data(), shuf.data(), nelem, sizeof(float));
      uLongf clen = compressBound(nbytes);
      c.data.resize(clen);
      compress2(c.data.data(), &clen, shuf.data(), nbytes, level);  // check == Z_OK
      c.data.resize(clen);
    }
  };
  std::vector<std::thread> pool;
  for (int t = 0; t < nthreads; t++) pool.emplace_back(worker);
  for (auto &t : pool) t.join();

  // all HDF5 calls on this thread
  for (auto &c : chunks)
    H5Dwrite_chunk(dset, H5P_DEFAULT, 0, c.off, c.data.size(), c.data.data());
}
```

To keep memory down, overlap the two stages instead of compressing a whole
variable first: workers push finished chunks onto a bounded queue, and the
main thread writes them as they arrive. HDF5 doesn't care what order the
chunks are written in.

## Your colleague's variant: write uncompressed, then compress into a new file

As described to us, the scheme writes the file uncompressed through netCDF,
closes it, reopens it with HDF5, and compresses the data. Two HDF5 facts
decide how that can work:

* **A dataset's filter pipeline can't be changed after it is created.** The
  dataset creation property list (chunking and filters) is fixed. If the
  uncompressed file was written with no deflate defined, writing deflated
  bytes into it would produce chunks that readers can't decode. The filters
  have to be defined when the variable is created.
* **Compressing in place doesn't make the file smaller.** HDF5 lets you write
  unfiltered chunks into a dataset that has a deflate pipeline, by passing a
  filter mask that marks the filters as skipped (`0x3` for shuffle +
  deflate). Readers honour the per-chunk mask, so netCDF reads such a file
  correctly. Each chunk can then be read back, compressed on threads, and
  rewritten with mask 0. But HDF5 puts the rewritten chunks in new space and
  never shrinks the file. Tested: 566 MB raw, **564 MB** after compressing in
  place.
* **`h5repack` reclaims the space quickly.** With no filter options,
  `h5repack` copies chunks as they are stored, without decompressing and
  compressing them again. That gets the file back to 119 MB in **0.1 s**
  (0.46 s with `-L`), with the data identical (checked with `h5diff`) and the
  netCDF header unchanged. Compare that with using `h5repack -f SHUF -f GZIP=4`
  as the compressor itself, which takes 9.8 s (`nccopy -d4 -s`: 8.1 s), all
  on one thread. The 0.1 s was measured with the files in the page cache; on
  a cold cache it is about the time to write the compressed file to disk.
  Without `-L`, `h5repack` writes HDF5 superblock version 0 instead of 2.
  netCDF reads both, but use `h5repack -L` to keep the newer format.

So there are two workable temporary-file variants:

**(a) Compress in place, then repack.** Define the large variables with
chunking + deflate + no fill, write their chunks uncompressed with
`H5Dwrite_chunk(..., 0x3, ...)` (fast), compress them on threads and rewrite
them in place, then `h5repack -L tmp.nc final.nc`. The repack is a fast
copy. It works, but it writes the uncompressed data to disk and then copies
the file, compared with the recommended approach above, which only writes the
compressed data.

**(b) Write a second, new file:**

1. Write a temporary uncompressed file with the existing, unchanged writer.
   This is fast.
2. Create the final file with netCDF. Copy the header (dimensions,
   attributes, groups, variable definitions, as `nccopy` does) and add
   chunking + `nc_def_var_deflate` + `NC_NOFILL` to the large variables.
   Copy the small variables through netCDF, then close.
3. Reopen the final file with HDF5. For each large variable, read the data
   from the temporary file (with `nc_get_vara`, or `H5Dread_chunk` if its
   chunk shape is the same), compress on threads, and write it with
   `H5Dwrite_chunk`.
4. Delete the temporary file.

Variant (b) is useful as a **post-processing step that works on any writer's
output**: in effect a multi-threaded `nccopy -d<level> -s`, needing no
changes to the code that produced the file. It costs one extra write and read
of the uncompressed data. For code we control, the recommended approach above
avoids that.

We don't have the colleague's code. The above is our own reconstruction,
based on the HDF5 API and tested as described below.

## Prototype and measurements

The test program wrote 6 float fields of 40 x 600 x 600 (346 MB in memory)
with 1 x 256 x 256 chunks, shuffle, and deflate level 4. The 256 chunks don't
divide 600 evenly, so the edge padding was tested too. The machine has 8
cores, and **4 RadxCartDP jobs were running at the same time (load average
~10)**, so the timings above 4 threads understate the gain.

| Method | Time | File size |
|---|---|---|
| `nc_put_var`, no compression | 0.33 s | 566.5 MB (padded edge chunks) |
| `nc_put_var`, shuffle + deflate 4 | 13.05 s | 118.8 MB |
| direct chunk write, 1 thread | 6.37 s | 118.8 MB |
| direct chunk write, 2 threads | 4.50 s | 118.8 MB |
| direct chunk write, 4 threads | 2.41 s | 118.8 MB |
| direct chunk write, 8 threads | 1.87 s | 118.8 MB |

Checks on the direct-write files:

* `nc_get_var_float` reads back every field identical to the original.
* `ncdump -hs` shows `_ChunkSizes = 1, 256, 256 ; _DeflateLevel = 4 ;
  _Shuffle = "true"`, and `ncdump -k` reports `netCDF-4`.
* `h5dump -p` shows `PREPROCESSING SHUFFLE / COMPRESSION DEFLATE { LEVEL 4 }`.
* `nccopy` reads the file without errors.
* The compressed size equals netCDF's own deflate output (zlib gives the same
  bytes for the same level).

Even on one thread, the direct path was about 2x faster than netCDF's own
deflated write. That probably comes from overhead in the netCDF/HDF5 write
path (data type conversion and the chunk cache), but we haven't profiled it,
and the machine was busy.

The prototype is `test/mt_deflate_test.cc`. It isn't part of the libNcxx
build. Build and run it by hand from `libs/Ncxx/test`:

```
g++ -O2 -std=c++17 -o mt_deflate_test mt_deflate_test.cc \
    $(nc-config --cflags) $(nc-config --libs) -lhdf5 -lz -lpthread
./mt_deflate_test outdir            # timing + verification
./mt_deflate_test outdir inplace    # in-place re-compression test
```

## Rules and caveats

* **Chunk shape decides how much parallelism you get.** Each variable needs
  at least as many chunks as there are threads; it's better to have several
  times more. A good shape for gridded radar fields is one vertical level per
  chunk (`1 x NY x NX`), or a tile of it for large grids. HDF5 recommends
  chunks between roughly 64 kB and 4 MB. Small variables aren't worth it:
  write them through netCDF as usual.
* **Edge chunks are stored at full size.** Pad the part of the chunk outside
  the array before shuffling and compressing. Readers never see the padding;
  using the fill value makes the chunk compress well.
* **The buffer must hold the file type, in file byte order.** No type
  conversion is done on this path. If the netCDF variable is `NC_SHORT` with
  `scale_factor`/`add_offset`, pack to `int16` before compressing. netCDF
  creates files in native order (`_Endianness = "little"` on x86), so a
  native-order buffer is correct unless the variable was given a non-native
  `nc_def_var_endian`.
* **Only use filters you reproduce exactly.** Shuffle and deflate are easy.
  Avoid `fletcher32`, szip and netCDF 4.9 `quantize` on these variables
  unless you implement them too: quantize changes the data before the
  filters, so you would apply it to the buffer yourself. The filter mask
  passed to `H5Dwrite_chunk` must say which filters were applied.
* **Unlimited dimensions.** If a variable has an unlimited dimension, call
  `H5Dset_extent` before writing chunks beyond the current size, and keep
  that dimension's coordinate variable the same length. Fixed dimensions are
  simpler, and Cartesian grids normally use them.
* **One HDF5 library.** netCDF-C and the code that calls `H5Fopen` must use
  the same libhdf5. Linking `-lhdf5` next to `-lnetcdf` ensures that. Call
  `nc_close` before `H5Fopen`; it closes the HDF5 file underneath.
* **Memory.** Compressing a whole variable before writing it keeps both the
  uncompressed and the compressed copy in memory. Use the bounded queue
  described above when memory is tight, for example when several RadxCartDP
  processes run at once.
* **Faster codecs that produce the same format.** `libdeflate`
  (`libdeflate_zlib_compress`) and `zlib-ng` both produce standard zlib
  streams, so the deflate filter decodes them. They are typically 2–4x faster
  per core than zlib. We haven't tested them here (`libdeflate` isn't
  installed).
* **Reading can use the same trick.** `H5Dread_chunk` and `uncompress` on
  threads make decompression parallel too.

## Possible Ncxx integration

1. **Deferred compression in `NcxxFile`.** Mark variables for deferred
   compression when they are defined (`NcxxVar::setDeferredCompression(level,
   shuffle, nthreads)`, which sets chunking + deflate + no fill). Queue their
   data instead of writing it. On `close()`: `nc_close`, then `H5Fopen`,
   write the queued chunks in parallel, and `H5Fclose`. Existing callers
   change only how they define their variables.
2. **A post-processing utility,** `Ncxx::compressFile(src, dst, level,
   nthreads)`, implementing the temporary-file variant for files written by
   code we don't want to change. It could also be a small app (a
   multi-threaded `nccopy -d`).
3. **Merging files written in separate processes** (the idea sketched in
   `src/Ncxx/NcxxWriteMult.cc`). With `H5Dread_chunk` and `H5Dwrite_chunk`,
   already-compressed chunks can be copied from the per-process files into
   the merged file without decompressing and compressing them again, provided
   the chunk shape and filters are the same. That makes the merge step cheap.

## References

* HDF5 `H5Dwrite_chunk`, `H5Dread_chunk`, `H5Dget_chunk_info`: the comments
  in `/usr/include/H5Dpublic.h` (HDF5 1.12.1)
* HDF5 deflate and shuffle filters: `H5Zdeflate.c` and `H5Zshuffle.c` in the
  HDF5 source
* netCDF-C `nc_def_var_deflate`, `nc_def_var_chunking`, `nc_def_var_fill`:
  the netCDF-C API docs
