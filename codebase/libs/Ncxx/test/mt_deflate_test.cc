// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
// ** Copyright UCAR (c) 1990 - 2026
// ** University Corporation for Atmospheric Research (UCAR)
// ** National Center for Atmospheric Research (NCAR)
// ** Boulder, Colorado, USA
// ** BSD licence applies - see the LICENSE file in lrose-core
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
//////////////////////////////////////////////////////////////////////
// mt_deflate_test.cc
//
// Prototype and test: multi-threaded deflate for netCDF-4 files via
// HDF5 direct chunk write. See ../docs/MultiThreadedCompression.md.
//
// Not part of the libNcxx build. Build and run by hand:
//
//   g++ -O2 -std=c++17 -o mt_deflate_test mt_deflate_test.cc \
//       $(nc-config --cflags) $(nc-config --libs) -lhdf5 -lz -lpthread
//   ./mt_deflate_test outdir            # timing + verification
//   ./mt_deflate_test outdir inplace    # in-place re-compression + h5repack test
//
// Writes about 1.5 GB of test files into outdir.
//
// Method:
// 1. Define the file with netCDF: dims, vars, attributes, chunking,
//    shuffle+deflate filters, NC_NOFILL. Write no data for the big vars. Close.
// 2. Reopen with H5Fopen. For each var: split the array into chunks, apply
//    shuffle + zlib compress2() in worker threads, then write each compressed
//    chunk with H5Dwrite_chunk() from the main thread (HDF5 is not thread-safe).
// 3. Verify by reading back with nc_get_var_float().
//
// Compare with: (A) nc_put_var with deflate, (B) nc_put_var without deflate.
//////////////////////////////////////////////////////////////////////

#include <netcdf.h>
#include <hdf5.h>
#include <zlib.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include <sys/stat.h>

#define NC_CHECK(x) do { int s_ = (x); if (s_ != NC_NOERR) { \
  fprintf(stderr, "%s:%d netCDF error: %s\n", __FILE__, __LINE__, nc_strerror(s_)); exit(1); } } while (0)
#define H5_CHECK(x) do { if ((x) < 0) { \
  fprintf(stderr, "%s:%d HDF5 error\n", __FILE__, __LINE__); exit(1); } } while (0)

static const size_t NZ = 40, NY = 600, NX = 600;
static const size_t CZ = 1, CY = 256, CX = 256;  // one level per chunk; last-dim chunks below test edges
static const int NFIELDS = 6;
static const int LEVEL = 4;
static const float MISSING = -9999.0f;

static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static long fsize(const char *p) { struct stat st; return stat(p, &st) == 0 ? st.st_size : -1; }

// radar-like field: smooth structure, missing outside echo, quantized
static void makeField(std::vector<float> &a, int f) {
  a.resize(NZ * NY * NX);
  for (size_t z = 0; z < NZ; z++)
    for (size_t y = 0; y < NY; y++)
      for (size_t x = 0; x < NX; x++) {
        double v = 30 + 20 * sin(0.013 * x * (f + 1)) * cos(0.017 * y) - 0.8 * z
                   + 3 * sin(0.37 * x + 0.53 * y + f);
        size_t i = (z * NY + y) * NX + x;
        a[i] = (v < 12) ? MISSING : (float)(std::round(v * 100) / 100);
      }
}

static void defineFile(const char *path, bool deflate, std::vector<int> &varids, int &ncid) {
  NC_CHECK(nc_create(path, NC_NETCDF4 | NC_CLOBBER, &ncid));
  NC_CHECK(nc_set_fill(ncid, NC_NOFILL, nullptr));
  int dims[3];
  NC_CHECK(nc_def_dim(ncid, "z", NZ, &dims[0]));
  NC_CHECK(nc_def_dim(ncid, "y", NY, &dims[1]));
  NC_CHECK(nc_def_dim(ncid, "x", NX, &dims[2]));
  // a small coordinate var, written normally through netCDF
  int zid; NC_CHECK(nc_def_var(ncid, "z", NC_FLOAT, 1, &dims[0], &zid));
  NC_CHECK(nc_put_att_text(ncid, zid, "units", 2, "km"));
  size_t chunks[3] = {CZ, CY, CX};
  varids.clear();
  for (int f = 0; f < NFIELDS; f++) {
    char name[32]; snprintf(name, sizeof(name), "FIELD%d", f);
    int v; NC_CHECK(nc_def_var(ncid, name, NC_FLOAT, 3, dims, &v));
    NC_CHECK(nc_def_var_chunking(ncid, v, NC_CHUNKED, chunks));
    if (deflate) NC_CHECK(nc_def_var_deflate(ncid, v, 1, 1, LEVEL));
    NC_CHECK(nc_def_var_fill(ncid, v, 1, nullptr));  // NOFILL: no chunks allocated until written
    NC_CHECK(nc_put_att_float(ncid, v, "_FillValue_note", NC_FLOAT, 1, &MISSING));
    NC_CHECK(nc_put_att_text(ncid, v, "units", 3, "dBZ"));
    varids.push_back(v);
  }
  NC_CHECK(nc_enddef(ncid));
  std::vector<float> zz(NZ); for (size_t i = 0; i < NZ; i++) zz[i] = 0.5f * (i + 1);
  NC_CHECK(nc_put_var_float(ncid, zid, zz.data()));
}

// HDF5 shuffle filter, byte-for-byte as H5Z_filter_shuffle: byte j of element i -> out[j*n + i]
static void shuffle(const uint8_t *in, uint8_t *out, size_t nelem, size_t esize) {
  for (size_t i = 0; i < nelem; i++)
    for (size_t j = 0; j < esize; j++)
      out[j * nelem + i] = in[i * esize + j];
}

struct Chunk { hsize_t off[3]; std::vector<uint8_t> data; };

// Compress all chunks of one 3D float array with nthreads, then direct-write them.
static void writeVarDirect(hid_t dset, const float *arr, int nthreads) {
  std::vector<Chunk> chunks;
  for (hsize_t z = 0; z < NZ; z += CZ)
    for (hsize_t y = 0; y < NY; y += CY)
      for (hsize_t x = 0; x < NX; x += CX) { Chunk c; c.off[0] = z; c.off[1] = y; c.off[2] = x; chunks.push_back(std::move(c)); }

  std::atomic<size_t> next(0);
  auto worker = [&]() {
    const size_t nelem = CZ * CY * CX, nbytes = nelem * sizeof(float);
    std::vector<float> raw(nelem);
    std::vector<uint8_t> shuf(nbytes);
    for (size_t k; (k = next++) < chunks.size();) {
      Chunk &c = chunks[k];
      // gather the chunk; edge chunks are stored full size, padded (here with 0)
      std::fill(raw.begin(), raw.end(), 0.0f);
      for (size_t z = 0; z < CZ && c.off[0] + z < NZ; z++)
        for (size_t y = 0; y < CY && c.off[1] + y < NY; y++) {
          size_t nx = std::min<size_t>(CX, NX - c.off[2]);
          memcpy(&raw[(z * CY + y) * CX], &arr[((c.off[0] + z) * NY + c.off[1] + y) * NX + c.off[2]], nx * sizeof(float));
        }
      shuffle((const uint8_t *)raw.data(), shuf.data(), nelem, sizeof(float));
      uLongf clen = compressBound(nbytes);
      c.data.resize(clen);
      if (compress2(c.data.data(), &clen, shuf.data(), nbytes, LEVEL) != Z_OK) { fprintf(stderr, "zlib error\n"); exit(1); }
      c.data.resize(clen);
    }
  };
  std::vector<std::thread> pool;
  for (int t = 0; t < nthreads; t++) pool.emplace_back(worker);
  for (auto &t : pool) t.join();

  // HDF5 calls serialized on this thread. filter mask 0 = all pipeline filters were applied.
  for (auto &c : chunks)
    H5_CHECK(H5Dwrite_chunk(dset, H5P_DEFAULT, 0, c.off, c.data.size(), c.data.data()));
}

// In-place variant: write raw (unfiltered) chunks with filter mask 0x3 (shuffle+deflate skipped),
// verify netCDF can read that, then re-write each chunk compressed and look at the file size.
static int inplaceTest(const std::string &dir, std::vector<std::vector<float>> &fields) {
  std::vector<int> vids; int ncid;
  std::string p = dir + "/D_inplace.nc";
  defineFile(p.c_str(), true, vids, ncid);
  NC_CHECK(nc_close(ncid));
  hid_t fid = H5Fopen(p.c_str(), H5F_ACC_RDWR, H5P_DEFAULT); H5_CHECK(fid);
  const size_t nelem = CZ * CY * CX;
  std::vector<float> raw(nelem);
  for (int pass = 0; pass < 2; pass++) {
    for (int f = 0; f < NFIELDS; f++) {
      char name[32]; snprintf(name, sizeof(name), "FIELD%d", f);
      hid_t d = H5Dopen2(fid, name, H5P_DEFAULT); H5_CHECK(d);
      if (pass == 0) {
        for (hsize_t z = 0; z < NZ; z += CZ) for (hsize_t y = 0; y < NY; y += CY) for (hsize_t x = 0; x < NX; x += CX) {
          std::fill(raw.begin(), raw.end(), 0.0f);
          for (size_t yy = 0; yy < CY && y + yy < NY; yy++)
            memcpy(&raw[yy * CX], &fields[f][(z * NY + y + yy) * NX + x], std::min<size_t>(CX, NX - x) * 4);
          hsize_t off[3] = {z, y, x};
          H5_CHECK(H5Dwrite_chunk(d, H5P_DEFAULT, 0x3, off, nelem * 4, raw.data()));
        }
      } else {
        writeVarDirect(d, fields[f].data(), 4);
      }
      H5_CHECK(H5Dclose(d));
    }
    if (pass == 0) {
      H5_CHECK(H5Fclose(fid));
      printf("D  raw chunks, filters masked off  :          %8.1f MB\n", fsize(p.c_str()) / 1e6);
      NC_CHECK(nc_open(p.c_str(), NC_NOWRITE, &ncid));
      std::vector<float> back(NZ * NY * NX); int v; NC_CHECK(nc_inq_varid(ncid, "FIELD3", &v));
      NC_CHECK(nc_get_var_float(ncid, v, back.data()));
      printf("   netCDF read of masked raw chunks: %s\n", memcmp(back.data(), fields[3].data(), back.size()*4) ? "MISMATCH" : "ok");
      NC_CHECK(nc_close(ncid));
      fid = H5Fopen(p.c_str(), H5F_ACC_RDWR, H5P_DEFAULT); H5_CHECK(fid);
    }
  }
  H5_CHECK(H5Fclose(fid));
  printf("D  after compressing in place      :          %8.1f MB\n", fsize(p.c_str()) / 1e6);
  std::string r = dir + "/D_repacked.nc";
  std::string cmd = "h5repack -L " + p + " " + r;
  if (system(cmd.c_str()) == 0) printf("D  after h5repack -L               :          %8.1f MB\n", fsize(r.c_str()) / 1e6);
  return 0;
}

int main(int argc, char **argv) {
  std::string dir = argc > 1 ? argv[1] : ".";
  std::vector<std::vector<float>> fields(NFIELDS);
  for (int f = 0; f < NFIELDS; f++) makeField(fields[f], f);
  if (argc > 2 && std::string(argv[2]) == "inplace") return inplaceTest(dir, fields);
  double mb = NFIELDS * NZ * NY * NX * 4 / 1e6;
  printf("data: %d fields x %zux%zux%zu float = %.0f MB, chunks %zux%zux%zu, shuffle+deflate level %d\n",
         NFIELDS, NZ, NY, NX, mb, CZ, CY, CX, LEVEL);

  std::vector<int> vids; int ncid;
  // (B) no compression
  { std::string p = dir + "/B_nocompress.nc"; double t0 = now();
    defineFile(p.c_str(), false, vids, ncid);
    for (int f = 0; f < NFIELDS; f++) NC_CHECK(nc_put_var_float(ncid, vids[f], fields[f].data()));
    NC_CHECK(nc_close(ncid));
    printf("B  nc_put_var, no compression     : %6.2f s  %8.1f MB\n", now() - t0, fsize(p.c_str()) / 1e6); }
  // (A) netCDF deflate, single-threaded inside HDF5
  { std::string p = dir + "/A_ncdeflate.nc"; double t0 = now();
    defineFile(p.c_str(), true, vids, ncid);
    for (int f = 0; f < NFIELDS; f++) NC_CHECK(nc_put_var_float(ncid, vids[f], fields[f].data()));
    NC_CHECK(nc_close(ncid));
    printf("A  nc_put_var, deflate            : %6.2f s  %8.1f MB\n", now() - t0, fsize(p.c_str()) / 1e6); }
  // (C) define with netCDF, write compressed chunks directly via HDF5
  int maxThreads = std::thread::hardware_concurrency();
  for (int nth : {1, 2, 4, 8}) {
    if (nth > maxThreads) break;
    std::string p = dir + "/C_direct_" + std::to_string(nth) + ".nc"; double t0 = now();
    defineFile(p.c_str(), true, vids, ncid);
    NC_CHECK(nc_close(ncid));
    hid_t fid = H5Fopen(p.c_str(), H5F_ACC_RDWR, H5P_DEFAULT); H5_CHECK(fid);
    for (int f = 0; f < NFIELDS; f++) {
      char name[32]; snprintf(name, sizeof(name), "FIELD%d", f);
      hid_t d = H5Dopen2(fid, name, H5P_DEFAULT); H5_CHECK(d);
      writeVarDirect(d, fields[f].data(), nth);
      H5_CHECK(H5Dclose(d));
    }
    H5_CHECK(H5Fclose(fid));
    printf("C  direct chunk write, %d thread(s): %6.2f s  %8.1f MB\n", nth, now() - t0, fsize(p.c_str()) / 1e6);
    // verify through netCDF
    NC_CHECK(nc_open(p.c_str(), NC_NOWRITE, &ncid));
    std::vector<float> back(NZ * NY * NX);
    for (int f = 0; f < NFIELDS; f++) {
      char name[32]; snprintf(name, sizeof(name), "FIELD%d", f);
      int v; NC_CHECK(nc_inq_varid(ncid, name, &v));
      NC_CHECK(nc_get_var_float(ncid, v, back.data()));
      if (memcmp(back.data(), fields[f].data(), back.size() * 4) != 0) { printf("   VERIFY FAILED %s\n", name); return 1; }
    }
    NC_CHECK(nc_close(ncid));
  }
  printf("all direct-write files verified identical through nc_get_var\n");
  return 0;
}
