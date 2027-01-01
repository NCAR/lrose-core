// mt_compress_test.cc
//
// Test for NcxxMtCompress::compressFile().
//
// Writes, for each of netCDF-4 and netCDF-4 classic model:
//   <dir>/<kind>_src.nc  - written uncompressed
//   <dir>/<kind>_ref.nc  - the same, compressed by netCDF itself
//   <dir>/<kind>_mtc.nc  - src compressed by NcxxMtCompress
// and checks that every variable in mtc reads back identical to src.
// The headers and data of ref and mtc are then compared by
// mt_compress_test.sh (ncdump -hs, h5diff).
//
// Build from libs/Ncxx/test (see mt_compress_test.sh):
//   g++ -O2 -std=c++17 -o mt_compress_test mt_compress_test.cc \
//     -I../src/include -L<build>/codebase/libs/Ncxx/src -lNcxx \
//     $(nc-config --cflags) $(nc-config --libs) -lhdf5 -lz -lpthread

#include <Ncxx/NcxxMtCompress.hh>
#include <netcdf.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace std;

#define CHECK(x) do { int _r = (x); if (_r != NC_NOERR) { \
  fprintf(stderr, "line %d: %s: %s\n", __LINE__, #x, nc_strerror(_r)); \
  exit(1); } } while (0)

// names of the variables to compress
static vector<string> compressVars(bool classic)
{
  vector<string> vars = { "/float3d", "/short2d", "/byte3d", "/x2", "/rec" };
  if (!classic) {
    vars.push_back("/sweep_0001/DBZ");
  }
  return vars;
}

static bool isListed(const string &name, bool classic)
{
  for (const auto &vv : compressVars(classic)) {
    if (vv == name) return true;
  }
  return false;
}

// write the test file; if compress, use netCDF's own deflate on the
// listed variables
static void writeFile(const string &path, bool classic, bool compress,
                      int level, bool shuffle)
{

  int cmode = NC_NETCDF4 | NC_CLOBBER | (classic ? NC_CLASSIC_MODEL : 0);
  int nc;
  CHECK(nc_create(path.c_str(), cmode, &nc));

  auto deflate = [&](int grp, int var, const string &name) {
    if (compress && isListed(name, classic)) {
      CHECK(nc_def_var_deflate(grp, var, shuffle ? 1 : 0, 1, level));
    }
  };

  const size_t NZ = 5, NY = 301, NX = 257, NREC = 3, NS = 3, NC2 = 40;

  int dTime, dZ, dY, dX, dS, dC, dX2;
  CHECK(nc_def_dim(nc, "time", NC_UNLIMITED, &dTime));
  CHECK(nc_def_dim(nc, "z", NZ, &dZ));
  CHECK(nc_def_dim(nc, "y", NY, &dY));
  CHECK(nc_def_dim(nc, "x", NX, &dX));
  CHECK(nc_def_dim(nc, "nstr", NS, &dS));
  CHECK(nc_def_dim(nc, "nchar", NC2, &dC));
  CHECK(nc_def_dim(nc, "x2", 600, &dX2));

  CHECK(nc_put_att_text(nc, NC_GLOBAL, "title", 4, "test"));
  int ival = 42;
  CHECK(nc_put_att_int(nc, NC_GLOBAL, "answer", NC_INT, 1, &ival));

  // 3-D float, chunked with edge chunks
  int vF3;
  int dims3[3] = { dZ, dY, dX };
  CHECK(nc_def_var(nc, "float3d", NC_FLOAT, 3, dims3, &vF3));
  size_t ch3[3] = { 1, 128, 128 };
  CHECK(nc_def_var_chunking(nc, vF3, NC_CHUNKED, ch3));
  float ffill = -9999.0f;
  CHECK(nc_def_var_fill(nc, vF3, 0, &ffill));
  CHECK(nc_put_att_text(nc, vF3, "units", 3, "dBZ"));
  deflate(nc, vF3, "/float3d");

  // 2-D short, not chunked by the writer
  int vS2;
  int dims2[2] = { dY, dX };
  CHECK(nc_def_var(nc, "short2d", NC_SHORT, 2, dims2, &vS2));
  float sf = 0.01f;
  CHECK(nc_put_att_float(nc, vS2, "scale_factor", NC_FLOAT, 1, &sf));
  deflate(nc, vS2, "/short2d");

  // 3-D byte
  int vB3;
  CHECK(nc_def_var(nc, "byte3d", NC_BYTE, 3, dims3, &vB3));
  size_t chb[3] = { 2, 100, 100 };
  CHECK(nc_def_var_chunking(nc, vB3, NC_CHUNKED, chb));
  deflate(nc, vB3, "/byte3d");

  // a variable named like a dimension, not its coordinate variable
  int vX2;
  int dimsX2[2] = { dY, dX2 };
  CHECK(nc_def_var(nc, "x2", NC_DOUBLE, 2, dimsX2, &vX2));
  deflate(nc, vX2, "/x2");

  // variable with an unlimited dimension
  int vRec;
  int dimsRec[2] = { dTime, dX };
  CHECK(nc_def_var(nc, "rec", NC_INT, 2, dimsRec, &vRec));
  deflate(nc, vRec, "/rec");

  // small coordinate variable, not compressed
  int vXc;
  CHECK(nc_def_var(nc, "x", NC_DOUBLE, 1, &dX, &vXc));

  // chars, scalar
  int vChar;
  int dimsC[2] = { dS, dC };
  CHECK(nc_def_var(nc, "names", NC_CHAR, 2, dimsC, &vChar));
  int vScalar;
  CHECK(nc_def_var(nc, "scalar", NC_INT, 0, NULL, &vScalar));

  // strings and a group, netCDF-4 only
  int vStr = -1, grp = -1, vDbz = -1;
  if (!classic) {
    CHECK(nc_def_var(nc, "strs", NC_STRING, 1, &dS, &vStr));
    CHECK(nc_def_grp(nc, "sweep_0001", &grp));
    CHECK(nc_put_att_text(grp, NC_GLOBAL, "sweep_mode", 3, "ppi"));
    int gdims[2] = { dY, dX };
    CHECK(nc_def_var(grp, "DBZ", NC_FLOAT, 2, gdims, &vDbz));
    size_t chg[2] = { 64, 257 };
    CHECK(nc_def_var_chunking(grp, vDbz, NC_CHUNKED, chg));
    deflate(grp, vDbz, "/sweep_0001/DBZ");
  }

  CHECK(nc_enddef(nc));

  // data

  vector<float> f3(NZ * NY * NX);
  for (size_t ii = 0; ii < f3.size(); ii++) {
    f3[ii] = (ii % 97 == 0) ? ffill : (float) (30.0 * sin(ii * 0.001));
  }
  CHECK(nc_put_var_float(nc, vF3, f3.data()));

  vector<short> s2(NY * NX);
  for (size_t ii = 0; ii < s2.size(); ii++) s2[ii] = (short) ((ii * 7) % 3000);
  CHECK(nc_put_var_short(nc, vS2, s2.data()));

  vector<signed char> b3(NZ * NY * NX);
  for (size_t ii = 0; ii < b3.size(); ii++) b3[ii] = (signed char) (ii % 50);
  CHECK(nc_put_var_schar(nc, vB3, b3.data()));

  vector<double> x2(NY * 600);
  for (size_t ii = 0; ii < x2.size(); ii++) x2[ii] = ii * 0.5;
  CHECK(nc_put_var_double(nc, vX2, x2.data()));

  vector<int> rec(NREC * NX);
  for (size_t ii = 0; ii < rec.size(); ii++) rec[ii] = (int) ii;
  size_t start[2] = { 0, 0 }, count[2] = { NREC, NX };
  CHECK(nc_put_vara_int(nc, vRec, start, count, rec.data()));

  vector<double> xc(NX);
  for (size_t ii = 0; ii < NX; ii++) xc[ii] = ii;
  CHECK(nc_put_var_double(nc, vXc, xc.data()));

  char names[NS][NC2];
  memset(names, 0, sizeof(names));
  strcpy(names[0], "alpha"); strcpy(names[1], "beta"); strcpy(names[2], "gamma");
  CHECK(nc_put_var_text(nc, vChar, &names[0][0]));
  int sc = 7;
  CHECK(nc_put_var_int(nc, vScalar, &sc));

  if (!classic) {
    const char *strs[NS] = { "one", "two", "three" };
    CHECK(nc_put_var_string(nc, vStr, strs));
    vector<float> dbz(NY * NX);
    for (size_t ii = 0; ii < dbz.size(); ii++) dbz[ii] = (float) (ii % 60);
    CHECK(nc_put_var_float(grp, vDbz, dbz.data()));
  }

  CHECK(nc_close(nc));

}

// compare every variable of two files, recursively
static int compareGroup(int g1, int g2, const string &path)
{
  int nbad = 0;
  int nvars;
  CHECK(nc_inq_varids(g1, &nvars, NULL));
  vector<int> ids(nvars);
  if (nvars > 0) CHECK(nc_inq_varids(g1, &nvars, ids.data()));
  for (int v1 : ids) {
    char name[NC_MAX_NAME + 1];
    nc_type type;
    int nd;
    int dims[NC_MAX_VAR_DIMS];
    CHECK(nc_inq_var(g1, v1, name, &type, &nd, dims, NULL));
    int v2;
    if (nc_inq_varid(g2, name, &v2) != NC_NOERR) {
      fprintf(stderr, "MISSING variable %s%s\n", path.c_str(), name);
      nbad++;
      continue;
    }
    size_t nelem = 1;
    for (int ii = 0; ii < nd; ii++) {
      size_t len;
      CHECK(nc_inq_dimlen(g1, dims[ii], &len));
      nelem *= len;
    }
    size_t esize;
    CHECK(nc_inq_type(g1, type, NULL, &esize));
    vector<char> b1(nelem * esize + 1), b2(nelem * esize + 1);
    CHECK(nc_get_var(g1, v1, b1.data()));
    CHECK(nc_get_var(g2, v2, b2.data()));
    bool same;
    if (type == NC_STRING) {
      same = true;
      char **s1 = (char **) b1.data(), **s2 = (char **) b2.data();
      for (size_t ii = 0; ii < nelem; ii++) {
        if (strcmp(s1[ii], s2[ii])) same = false;
      }
      nc_free_string(nelem, s1);
      nc_free_string(nelem, s2);
    } else {
      same = (memcmp(b1.data(), b2.data(), nelem * esize) == 0);
    }
    printf("  %-20s %s\n", (path + name).c_str(), same ? "same" : "DIFFERENT");
    if (!same) nbad++;
  }
  int ngrps;
  CHECK(nc_inq_grps(g1, &ngrps, NULL));
  vector<int> grps(ngrps);
  if (ngrps > 0) CHECK(nc_inq_grps(g1, &ngrps, grps.data()));
  for (int s1 : grps) {
    char name[NC_MAX_NAME + 1];
    CHECK(nc_inq_grpname(s1, name));
    int s2;
    if (nc_inq_grp_ncid(g2, name, &s2) != NC_NOERR) {
      fprintf(stderr, "MISSING group %s%s\n", path.c_str(), name);
      nbad++;
      continue;
    }
    nbad += compareGroup(s1, s2, path + name + "/");
  }
  return nbad;
}

int main(int argc, char **argv)
{

  if (argc < 2) {
    fprintf(stderr, "usage: %s outdir [level] [shuffle 0/1]\n", argv[0]);
    return 2;
  }
  string dir = argv[1];
  int level = (argc > 2) ? atoi(argv[2]) : 4;
  bool shuffle = (argc > 3) ? atoi(argv[3]) != 0 : false;

  int nbad = 0;
  for (int classic = 0; classic < 2; classic++) {
    string kind = classic ? "classic" : "nc4";
    string src = dir + "/" + kind + "_src.nc";
    string ref = dir + "/" + kind + "_ref.nc";
    string mtc = dir + "/" + kind + "_mtc.nc";
    writeFile(src, classic, false, level, shuffle);
    writeFile(ref, classic, true, level, shuffle);
    string err;
    if (NcxxMtCompress::compressFile(src, mtc, level, shuffle,
                                     compressVars(classic), err, 4)) {
      fprintf(stderr, "compressFile failed: %s\n", err.c_str());
      return 1;
    }
    int n1, n2;
    CHECK(nc_open(src.c_str(), NC_NOWRITE, &n1));
    CHECK(nc_open(mtc.c_str(), NC_NOWRITE, &n2));
    printf("%s: src vs mtc\n", kind.c_str());
    nbad += compareGroup(n1, n2, "/");
    nc_close(n1);
    nc_close(n2);
  }

  // failure case: netCDF-3 input must be refused
  {
    string nc3 = dir + "/nc3_src.nc";
    int nc;
    CHECK(nc_create(nc3.c_str(), NC_CLOBBER, &nc));
    int d, v;
    CHECK(nc_def_dim(nc, "x", 10, &d));
    CHECK(nc_def_var(nc, "v", NC_FLOAT, 1, &d, &v));
    CHECK(nc_close(nc));
    string err;
    int iret = NcxxMtCompress::compressFile(nc3, dir + "/nc3_mtc.nc", level,
                                            shuffle, {}, err, 2);
    printf("netCDF-3 input refused: %s (%s)\n",
           iret != 0 ? "yes" : "NO", err.c_str());
    if (iret == 0) nbad++;
  }

  printf("%s\n", nbad == 0 ? "PASS" : "FAIL");
  return nbad == 0 ? 0 : 1;

}
