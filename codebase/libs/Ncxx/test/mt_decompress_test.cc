/////////////////////////////////////////////////////////////////////////
// mt_decompress_test.cc
//
// Test NcxxMtDecompress::readVara against nc_get_vara.
//
// usage:
//   mt_decompress_test -make <file.nc>     write a synthetic test file
//   mt_decompress_test [-threads n] <file.nc> ...
//
// For every variable in every group, reads the whole variable, the
// first and last slab along the first dimension, and an interior
// hyperslab that cuts through chunks, with nc_get_vara and with
// readVara, and checks they are byte-identical. Prints the time for
// each whole-variable read and a summary.
//
// See libs/Ncxx/docs/MultiThreadedCompressionPlan.md, phase 5.
//
/////////////////////////////////////////////////////////////////////////

#include <Ncxx/NcxxMtDecompress.hh>
#include <netcdf.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace std;

static double now()
{
  return chrono::duration<double>
    (chrono::steady_clock::now().time_since_epoch()).count();
}

#define CHK(call) do { int _r = (call); if (_r) { \
  fprintf(stderr, "%s:%d %s: %s\n", __FILE__, __LINE__, #call, \
          nc_strerror(_r)); exit(1); } } while (0)

/////////////////////////////////////////////////////////////////////
// synthetic file: groups, shuffle, edge chunks, unwritten chunks,
// a variable named like a dimension, big-endian storage, no deflate

static void makeFile(const char *path)
{
  int nc, grp, d[3], gd[2], v;
  CHK(nc_create(path, NC_CLOBBER | NC_NETCDF4, &nc));
  CHK(nc_def_dim(nc, "time", 3, &d[0]));
  CHK(nc_def_dim(nc, "y", 301, &d[1]));
  CHK(nc_def_dim(nc, "x", 257, &d[2]));
  size_t ck[3] = {1, 64, 100};

  // short, deflate, edge chunks
  CHK(nc_def_var(nc, "s16", NC_SHORT, 3, d, &v));
  CHK(nc_def_var_chunking(nc, v, NC_CHUNKED, ck));
  CHK(nc_def_var_deflate(nc, v, 0, 1, 4));
  // float, shuffle + deflate
  CHK(nc_def_var(nc, "f32_shuf", NC_FLOAT, 3, d, &v));
  CHK(nc_def_var_chunking(nc, v, NC_CHUNKED, ck));
  CHK(nc_def_var_deflate(nc, v, 1, 1, 6));
  // double with some chunks never written, fill value set
  CHK(nc_def_var(nc, "f64_partial", NC_DOUBLE, 3, d, &v));
  CHK(nc_def_var_chunking(nc, v, NC_CHUNKED, ck));
  CHK(nc_def_var_deflate(nc, v, 0, 1, 2));
  double dfill = -9999.0;
  CHK(nc_def_var_fill(nc, v, 0, &dfill));
  // byte, deflate
  CHK(nc_def_var(nc, "i8", NC_BYTE, 3, d, &v));
  CHK(nc_def_var_chunking(nc, v, NC_CHUNKED, ck));
  CHK(nc_def_var_deflate(nc, v, 0, 1, 4));
  // int64 with shuffle
  CHK(nc_def_var(nc, "i64", NC_INT64, 3, d, &v));
  CHK(nc_def_var_chunking(nc, v, NC_CHUNKED, ck));
  CHK(nc_def_var_deflate(nc, v, 1, 1, 4));
  // big-endian: readVara should decline
  CHK(nc_def_var(nc, "i32_be", NC_INT, 3, d, &v));
  CHK(nc_def_var_chunking(nc, v, NC_CHUNKED, ck));
  CHK(nc_def_var_deflate(nc, v, 0, 1, 4));
  CHK(nc_def_var_endian(nc, v, NC_ENDIAN_BIG));
  // not compressed: readVara should decline
  CHK(nc_def_var(nc, "f32_plain", NC_FLOAT, 3, d, &v));
  // named like a dimension, not its coordinate variable
  int xd2[2] = {d[1], d[2]};
  CHK(nc_def_var(nc, "x", NC_FLOAT, 2, xd2, &v));
  size_t ck2[2] = {50, 50};
  CHK(nc_def_var_chunking(nc, v, NC_CHUNKED, ck2));
  CHK(nc_def_var_deflate(nc, v, 0, 1, 4));

  // a group with its own dims
  CHK(nc_def_grp(nc, "sweep_0001", &grp));
  CHK(nc_def_dim(grp, "time", 360, &gd[0]));
  CHK(nc_def_dim(grp, "range", 997, &gd[1]));
  CHK(nc_def_var(grp, "DBZ", NC_SHORT, 2, gd, &v));
  CHK(nc_def_var_deflate(grp, v, 0, 1, 4));
  CHK(nc_def_var(grp, "VEL", NC_FLOAT, 2, gd, &v));
  CHK(nc_def_var_deflate(grp, v, 1, 1, 4));
  CHK(nc_enddef(nc));

  size_t n3 = 3 * 301 * 257;
  vector<short> s(n3);
  vector<float> f(n3);
  vector<double> dd(n3);
  vector<signed char> b(n3);
  vector<long long> ll(n3);
  vector<int> ii(n3);
  for (size_t k = 0; k < n3; k++) {
    double val = 30.0 * sin(k * 0.001) + (k % 17);
    s[k] = (short) (val * 100);
    f[k] = (float) val;
    dd[k] = val;
    b[k] = (signed char) ((int) val % 128);
    ll[k] = (long long) k * 1000003LL;
    ii[k] = (int) (k * 7);
  }
  CHK(nc_inq_varid(nc, "s16", &v)); CHK(nc_put_var_short(nc, v, s.data()));
  CHK(nc_inq_varid(nc, "f32_shuf", &v)); CHK(nc_put_var_float(nc, v, f.data()));
  // write only time 1, and only rows 64..191 of it
  CHK(nc_inq_varid(nc, "f64_partial", &v));
  size_t st[3] = {1, 64, 0}, ct[3] = {1, 128, 257};
  CHK(nc_put_vara_double(nc, v, st, ct, dd.data()));
  CHK(nc_inq_varid(nc, "i8", &v)); CHK(nc_put_var_schar(nc, v, b.data()));
  CHK(nc_inq_varid(nc, "i64", &v)); CHK(nc_put_var_longlong(nc, v, ll.data()));
  CHK(nc_inq_varid(nc, "i32_be", &v)); CHK(nc_put_var_int(nc, v, ii.data()));
  CHK(nc_inq_varid(nc, "f32_plain", &v)); CHK(nc_put_var_float(nc, v, f.data()));
  CHK(nc_inq_varid(nc, "x", &v)); CHK(nc_put_var_float(nc, v, f.data()));

  size_t n2 = 360 * 997;
  vector<short> s2(n2);
  vector<float> f2(n2);
  for (size_t k = 0; k < n2; k++) {
    f2[k] = (float) (20.0 * cos(k * 0.0003) + (k % 11));
    s2[k] = (short) (f2[k] * 100);
  }
  CHK(nc_inq_varid(grp, "DBZ", &v)); CHK(nc_put_var_short(grp, v, s2.data()));
  CHK(nc_inq_varid(grp, "VEL", &v)); CHK(nc_put_var_float(grp, v, f2.data()));
  CHK(nc_close(nc));
  printf("wrote %s\n", path);
}

/////////////////////////////////////////////////////////////////////
// compare one hyperslab

struct Stats {
  int nSlabs = 0, nMt = 0, nDeclined = 0, nFail = 0;
  double tNc = 0.0, tMt = 0.0;   // whole-variable reads, when MT ran
};

static void testSlab(int grp, int var, const string &name,
                     const vector<size_t> &start, const vector<size_t> &count,
                     const char *label, int nThreads, Stats &stats,
                     bool timeIt)
{
  nc_type type;
  CHK(nc_inq_vartype(grp, var, &type));
  size_t esize;
  CHK(nc_inq_type(grp, type, NULL, &esize));
  size_t nelem = 1;
  for (size_t c : count) nelem *= c;
  if (nelem == 0) return;
  vector<unsigned char> a(nelem * esize), b(nelem * esize, 0xA5);

  double t0 = now();
  CHK(nc_get_vara(grp, var, start.data(), count.data(), a.data()));
  double t1 = now();
  string reason;
  int iret = NcxxMtDecompress::readVara(grp, var, start.data(), count.data(),
                                        type, b.data(), reason, nThreads, 0);
  double t2 = now();
  stats.nSlabs++;
  if (iret == 1) {
    stats.nDeclined++;
    printf("  %-28s %-8s declined: %s\n", name.c_str(), label, reason.c_str());
    return;
  }
  stats.nMt++;
  bool same = (memcmp(a.data(), b.data(), a.size()) == 0);
  if (!same) {
    stats.nFail++;
  }
  if (timeIt) {
    stats.tNc += t1 - t0;
    stats.tMt += t2 - t1;
  }
  printf("  %-28s %-8s %s  nc %.4f s  mt %.4f s\n", name.c_str(), label,
         same ? "OK  " : "DIFF", t1 - t0, t2 - t1);
}

static void testGroup(int grp, const string &path, int nThreads, Stats &stats)
{
  int nvars;
  CHK(nc_inq_varids(grp, &nvars, NULL));
  vector<int> varids(nvars);
  CHK(nc_inq_varids(grp, NULL, varids.data()));
  for (int var : varids) {
    char name[NC_MAX_NAME + 1];
    int ndims;
    nc_type type;
    CHK(nc_inq_var(grp, var, name, &type, &ndims, NULL, NULL));
    if (ndims < 1 || type == NC_STRING || type == NC_CHAR) continue;
    int dimids[NC_MAX_VAR_DIMS];
    CHK(nc_inq_vardimid(grp, var, dimids));
    vector<size_t> len(ndims);
    for (int ii = 0; ii < ndims; ii++) {
      CHK(nc_inq_dimlen(grp, dimids[ii], &len[ii]));
    }
    string full = path + name;
    size_t nelem = 1;
    for (size_t l : len) nelem *= l;
    if (nelem < 1000) continue;
    // whole variable
    vector<size_t> start(ndims, 0), count(len);
    testSlab(grp, var, full, start, count, "all", nThreads, stats, true);
    // first and last slab along dim 0
    if (len[0] > 1) {
      count[0] = 1;
      testSlab(grp, var, full, start, count, "first", nThreads, stats, false);
      start[0] = len[0] - 1;
      testSlab(grp, var, full, start, count, "last", nThreads, stats, false);
    }
    // interior hyperslab cutting through chunks
    for (int ii = 0; ii < ndims; ii++) {
      start[ii] = len[ii] / 3;
      count[ii] = max((size_t) 1, len[ii] / 2);
    }
    testSlab(grp, var, full, start, count, "interior", nThreads, stats, false);
  }
  int ngrps;
  CHK(nc_inq_grps(grp, &ngrps, NULL));
  vector<int> grps(ngrps);
  CHK(nc_inq_grps(grp, NULL, grps.data()));
  for (int sub : grps) {
    char gname[NC_MAX_NAME + 1];
    CHK(nc_inq_grpname(sub, gname));
    testGroup(sub, path + gname + "/", nThreads, stats);
  }
}

int main(int argc, char **argv)
{
  if (argc == 3 && !strcmp(argv[1], "-make")) {
    makeFile(argv[2]);
    return 0;
  }
  int nThreads = 0;
  int iarg = 1;
  if (argc > 2 && !strcmp(argv[1], "-threads")) {
    nThreads = atoi(argv[2]);
    iarg = 3;
  }
  if (iarg >= argc) {
    fprintf(stderr, "usage: %s -make file.nc\n"
            "       %s [-threads n] file.nc ...\n", argv[0], argv[0]);
    return 2;
  }
  Stats stats;
  for (; iarg < argc; iarg++) {
    int nc;
    CHK(nc_open(argv[iarg], NC_NOWRITE, &nc));
    printf("== %s\n", argv[iarg]);
    testGroup(nc, "/", nThreads, stats);
    CHK(nc_close(nc));
  }
  printf("slabs %d, read by readVara %d, declined %d, differences %d\n",
         stats.nSlabs, stats.nMt, stats.nDeclined, stats.nFail);
  printf("whole-variable reads where readVara ran: "
         "nc_get_vara %.3f s, readVara %.3f s\n", stats.tNc, stats.tMt);
  if (stats.nFail == 0) {
    printf("PASS\n");
    return 0;
  }
  printf("FAIL\n");
  return 1;
}
