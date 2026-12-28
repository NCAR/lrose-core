// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
// ** Copyright UCAR (c) 1990 - 2026
// ** University Corporation for Atmospheric Research (UCAR)
// ** National Center for Atmospheric Research (NCAR)
// ** Boulder, Colorado, USA
// ** BSD licence applies - redistribution and use in source and binary
// ** forms, with or without modification, are permitted provided that
// ** the following conditions are met:
// ** 1) If the software is modified to produce derivative works,
// ** such modified software should be clearly marked, so as not
// ** to confuse it with the version available from UCAR.
// ** 2) Redistributions of source code must retain the above copyright
// ** notice, this list of conditions and the following disclaimer.
// ** 3) Redistributions in binary form must reproduce the above copyright
// ** notice, this list of conditions and the following disclaimer in the
// ** documentation and/or other materials provided with the distribution.
// ** 4) Neither the name of UCAR nor the names of its contributors,
// ** if any, may be used to endorse or promote products derived from
// ** this software without specific prior written permission.
// ** DISCLAIMER: THIS SOFTWARE IS PROVIDED "AS IS" AND WITHOUT ANY EXPRESS
// ** OR IMPLIED WARRANTIES, INCLUDING, WITHOUT LIMITATION, THE IMPLIED
// ** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
/////////////////////////////////////////////////////////////
// Measure.cc
//
// M5 measurements (design §4.8): write a synthetic day of storms and
// tracks the way TitanDP will in real time, and record the per-scan
// storms append time, the tracks rewrite time as the day grows, the
// file sizes against the data they hold, and the process memory.
//
// The rows are copied from a real file (-titan_nc), cycled, so the
// value distributions, detail counts (runs per storm in particular)
// and so the compression are realistic. Floats get a little noise,
// and each storm's runs a random shift, so deflate can't exploit the
// repeats. The track structure is generated: a fixed number of storm
// slots per scan; a track ends with probability interval/lifetime and
// is replaced by a new track that is a split from a neighbour, a
// merge with another track that ended in the same scan (complex
// tracks merged, as Titan does), or a new complex track.
//
// Not measured here: the time to retrack a day, which needs the
// tracking code (plan M7/M9).
/////////////////////////////////////////////////////////////

#include "TestSupport.hh"
#include "Tests.hh"

#include <titan/dp/StormsFile.hh>
#include <titan/dp/TracksFile.hh>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <random>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace tdtest {

namespace {

using Clock = std::chrono::steady_clock;

double secsSince(Clock::time_point t0)
{
  return std::chrono::duration<double>(Clock::now() - t0).count();
}

double fileMb(const std::string &path)
{
  struct stat st;
  if (stat(path.c_str(), &st) != 0) {
    return 0.0;
  }
  return (double) st.st_size / 1.0e6;
}

// resident set size and its peak, MB, from /proc/self/status
void rssMb(double &rss, double &peak)
{
  rss = peak = 0.0;
  std::ifstream in("/proc/self/status");
  std::string line;
  while (std::getline(in, line)) {
    double kb = 0.0;
    if (sscanf(line.c_str(), "VmRSS: %lf kB", &kb) == 1) {
      rss = kb / 1000.0;
    } else if (sscanf(line.c_str(), "VmHWM: %lf kB", &kb) == 1) {
      peak = kb / 1000.0;
    }
  }
}

// Noise on every float of a row (relative, 1e-3), so cycled template
// rows don't repeat bit for bit. Missing values stay missing; ints are
// kept, since they are counts, flags and numbers.
template <class Row>
void jitter(Row &row, std::mt19937 &rng)
{
  std::uniform_real_distribution<float> u(-1.0e-3f, 1.0e-3f);
  auto one = [&](float &x) {
    if (x != kMissingFloat && x != 0.0f && std::isfinite(x)) {
      x *= 1.0f + u(rng);
    }
  };
  forEachField<Row>([&](const FieldInfo &, auto acc) {
    using V = typename decltype(acc)::value_type;
    if constexpr (std::is_same_v<V, float>) {
      one(acc(row));
    } else if constexpr (!std::is_arithmetic_v<V>) {
      for (auto &x : acc(row)) {
        if constexpr (std::is_same_v<std::decay_t<decltype(x)>, float>) {
          one(x);
        }
      }
    }
  });
}

// One real storm, with its details, used as a template.
struct StormTemplate {
  GpropsRow gprops;
  std::vector<LayerRow> layers;
  std::vector<HistRow> hist;
  std::vector<RunRow> runs;
  std::vector<RunRow> projRuns;
};

struct Templates {
  ScanRow scan;
  StormParams stormParams;
  TrackingParams trackingParams;
  std::vector<StormTemplate> storms;
  std::vector<EntryRow> entries;
  std::vector<SimpleTrackRow> simples;
  std::vector<ComplexTrackRow> complexes;
};

bool loadTemplates(const std::string &path, double runsFrac, Templates &t)
{
  Dataset ds(100000);
  StormsFileReader::Options ropts;
  ropts.details = StormsFileReader::Details::kAll;
  StormsFileReader sr;
  if (sr.read(path, ds, ropts) != 0) {
    printf("  cannot read %s: %s\n", path.c_str(), sr.errStr().c_str());
    return false;
  }
  TrackSet ts;
  TracksFileReader tr;
  if (tr.read(path, ts) != 0) {
    printf("  cannot read tracks from %s: %s\n", path.c_str(), tr.errStr().c_str());
    return false;
  }
  if (ds.nStorms() == 0 || ts.nSimple() == 0 || ts.nComplex() == 0) {
    printf("  %s has no storms or tracks to use as templates\n", path.c_str());
    return false;
  }
  t.scan = ds.scan(0);
  t.stormParams = ds.params();
  t.trackingParams = ts.params();
  for (int64_t is = 0; is < ds.nStorms(); is++) {
    StormTemplate st;
    st.gprops = ds.storm(is);
    Span<const LayerRow> lay = ds.layers(is);
    Span<const HistRow> hist = ds.hist(is);
    Span<const RunRow> runs = ds.runs(is);
    Span<const RunRow> proj = ds.projRuns(is);
    st.layers.assign(lay.begin(), lay.end());
    st.hist.assign(hist.begin(), hist.end());
    size_t nRuns = (size_t) std::lround((double) runs.size() * runsFrac);
    st.runs.assign(runs.begin(), runs.begin() + std::min(nRuns, (size_t) runs.size()));
    st.projRuns.assign(proj.begin(), proj.end());
    t.storms.push_back(std::move(st));
    if (ts.hasEntry(is)) {
      t.entries.push_back(ts.entry(is));
    }
  }
  for (int i = 0; i < ts.nSimple(); i++) {
    t.simples.push_back(ts.simple(i));
  }
  for (int num : ts.complexTrackNums()) {
    t.complexes.push_back(ts.complex(num));
  }
  return !t.entries.empty();
}

// Builds the day scan by scan into a Dataset and TrackSet, as
// identification and tracking would.
class DayBuilder {
public:
  DayBuilder(const Templates &t, const MeasureOptions &m, Dataset &ds, TrackSet &ts)
    : _t(t), _m(m), _ds(ds), _ts(ts), _rng(12345)
  {
    _ds.params() = t.stormParams;
    _ts.params() = t.trackingParams;
    const char *names[] = {"zdr_mean", "kdp_max", "rhohv_mean", "hail_prob"};
    for (const char *name : names) {
      _ext.push_back(_ds.gpropsExt().addColumn(name, "", "synthetic dual-pol column"));
    }
  }

  void addScan(int iscan)
  {
    ScanRow hdr = _t.scan;
    hdr.time = kDayStart + (int64_t) iscan * _m.intervalSecs;
    _ds.beginScan(hdr);
    if (iscan == 0) {
      _slots.resize(_m.nStorms);
      for (int k = 0; k < _m.nStorms; k++) {
        _slots[k] = _newComplexTrack();
      }
    } else {
      _advanceTracks();
    }
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    std::uniform_int_distribution<int> shift(0, 400);
    for (int k = 0; k < _m.nStorms; k++) {
      const StormTemplate &st = _t.storms[_nextStorm++ % _t.storms.size()];
      GpropsRow gp = st.gprops;
      jitter(gp, _rng);
      std::vector<LayerRow> layers = st.layers;
      for (LayerRow &row : layers) {
        jitter(row, _rng);
      }
      std::vector<RunRow> runs = st.runs;
      std::vector<RunRow> proj = st.projRuns;
      int dx = shift(_rng), dy = shift(_rng);
      for (RunRow &r : runs) {
        r.run_ix += dx;
        r.run_iy += dy;
      }
      for (RunRow &r : proj) {
        r.run_ix += dx;
        r.run_iy += dy;
      }
      int64_t idx = _ds.addStorm(gp, layers, st.hist, runs, proj);
      for (size_t c : _ext) {
        _ds.gpropsExt().value(c, idx) = u(_rng);
      }
      EntryRow entry = _t.entries[_nextEntry++ % _t.entries.size()];
      jitter(entry, _rng);
      entry.time = hdr.time;
      entry.scan_num = iscan;
      entry.storm_num = k;
      entry.simple_track_num = _slots[k];
      entry.complex_track_num = _ts.simple(_slots[k]).complex_track_num;
      _ts.setEntry(idx, entry);
    }
    _ds.endScan();
  }

  int nSplits = 0, nMerges = 0;

private:
  int _newSimple()
  {
    int num = _ts.addSimple();
    SimpleTrackRow row = _t.simples[num % _t.simples.size()];
    jitter(row, _rng);
    row.simple_track_num = num;
    _ts.simple(num) = row;
    return num;
  }

  int _newComplexTrack()
  {
    int num = _newSimple();
    ComplexTrackRow &row = _ts.addComplex(num);
    row = _t.complexes[num % _t.complexes.size()];
    jitter(row, _rng);
    row.complex_track_num = num;
    row.n_simple_tracks = 0;
    _ts.addSimpleToComplex(num, num);
    return num;
  }

  // Merge complex track 'from' into 'into': its simple tracks, and
  // their entries so far, move to 'into' (as TrConsolidate does).
  void _mergeComplex(int from, int into)
  {
    std::vector<int32_t> simples(_ts.simplesForComplex(from).begin(),
                                 _ts.simplesForComplex(from).end());
    _ts.removeComplex(from);
    for (int32_t s : simples) {
      _ts.addSimpleToComplex(s, into);
      for (int64_t is : _ts.stormsForSimple(s)) {
        _ts.entry(is).complex_track_num = into;
      }
    }
  }

  void _advanceTracks()
  {
    std::uniform_real_distribution<double> u(0.0, 1.0);
    double pEnd = (double) _m.intervalSecs / _m.lifetimeSecs;
    int lastEnded = -1;
    for (int k = 0; k < _m.nStorms; k++) {
      if (u(_rng) >= pEnd) {
        continue;
      }
      int ended = _slots[k];
      double kind = u(_rng);
      int neighbour = _slots[(k + 1) % _m.nStorms];
      if (kind < 0.15 && neighbour != ended) {
        // split: a new track descending from a neighbour, in its
        // complex track
        int num = _newSimple();
        _ts.addLink(neighbour, num);
        _ts.addSimpleToComplex(num, _ts.simple(neighbour).complex_track_num);
        _slots[k] = num;
        nSplits++;
      } else if (kind < 0.25 && lastEnded >= 0) {
        // merge: a new track descending from this track and the last
        // one that ended in this scan
        int num = _newSimple();
        _ts.addLink(ended, num);
        _ts.addLink(lastEnded, num);
        int c1 = _ts.simple(ended).complex_track_num;
        int c2 = _ts.simple(lastEnded).complex_track_num;
        int into = std::min(c1, c2);
        if (c1 != c2) {
          _mergeComplex(std::max(c1, c2), into);
        }
        _ts.addSimpleToComplex(num, into);
        _slots[k] = num;
        nMerges++;
      } else {
        _slots[k] = _newComplexTrack();
      }
      lastEnded = ended;
    }
  }

  const Templates &_t;
  const MeasureOptions &_m;
  Dataset &_ds;
  TrackSet &_ts;
  std::mt19937 _rng;
  std::vector<size_t> _ext;
  std::vector<int> _slots;   // simple track of each storm slot
  size_t _nextStorm = 0, _nextEntry = 0;
};

// bytes of the data held, as stored rows (no file overhead, no
// compression)
double stormsDataMb(const Dataset &ds)
{
  double b = (double) ds.nScans() * sizeof(ScanRow)
    + (double) ds.nStorms() * (sizeof(GpropsRow) + 4.0 * ds.gpropsExt().nColumns())
    + (double) ds.sumLayers() * sizeof(LayerRow)
    + (double) ds.sumHist() * sizeof(HistRow)
    + (double) (ds.sumRuns() + ds.sumProjRuns()) * sizeof(RunRow);
  return b / 1.0e6;
}

double tracksDataMb(const TrackSet &ts)
{
  double b = (double) ts.nEntries() * sizeof(EntryRow)
    + (double) ts.nSimple() * (sizeof(SimpleTrackRow) + sizeof(ComplexTrackRow))
    + 4.0 * (double) (ts.nParentLinks() + ts.nChildLinks() + ts.nSimple());
  return b / 1.0e6;
}

} // namespace

/////////////////////////////////////////////////////////////
// -synthetic: the M5 measurements

int runMeasure(const Options &opts, const MeasureOptions &m)
{
  printf("M5 measurement: %d scans x %d storms, %d s interval, "
         "track lifetime %d s, runs x %.2f\n",
         m.nScans, m.nStorms, m.intervalSecs, m.lifetimeSecs, m.runsFrac);
  Templates t;
  if (!loadTemplates(opts.titanNc, m.runsFrac, t)) {
    return 1;
  }
  double meanRuns = 0.0;
  for (const StormTemplate &st : t.storms) {
    meanRuns += (double) st.runs.size();
  }
  meanRuns /= (double) t.storms.size();
  printf("  templates: %zu storms (mean %.0f runs), %zu entries, from %s\n",
         t.storms.size(), meanRuns, t.entries.size(), opts.titanNc.c_str());

  std::string dir = opts.workDir + "/M5";
  mkdir(dir.c_str(), 0755);
  Dataset ds;
  TrackSet ts;
  DayBuilder builder(t, m, ds, ts);
  StormsFileWriter sw(dir);
  TracksFileWriter tw(dir);

  int every = m.tracksEvery > 0 ? m.tracksEvery : std::max(1, m.nScans / 24);
  double sumAppend = 0.0, maxAppend = 0.0, blockAppend = 0.0, blockMax = 0.0;
  double lastTracks = 0.0, maxTracks = 0.0, sumBuild = 0.0;
  int blockN = 0;
  printf("\n   scan   storms   build_s  append_s(mean/max)  tracks_s  "
         "storms_MB(file/data)  tracks_MB(file/data)  rss_MB\n");
  for (int iscan = 0; iscan < m.nScans; iscan++) {
    Clock::time_point t0 = Clock::now();
    builder.addScan(iscan);
    sumBuild += secsSince(t0);

    t0 = Clock::now();
    if (sw.append(ds) != 0) {
      printf("  append failed at scan %d: %s\n", iscan, sw.errStr().c_str());
      return 1;
    }
    double dt = secsSince(t0);
    sumAppend += dt;
    maxAppend = std::max(maxAppend, dt);
    blockAppend += dt;
    blockMax = std::max(blockMax, dt);
    blockN++;

    bool last = iscan == m.nScans - 1;
    if ((iscan + 1) % every == 0 || last) {
      t0 = Clock::now();
      if (tw.write(ts, ds, sw.commitInfo()) != 0) {
        printf("  tracks write failed at scan %d: %s\n", iscan, tw.errStr().c_str());
        return 1;
      }
      lastTracks = secsSince(t0);
      maxTracks = std::max(maxTracks, lastTracks);
      double rss, peak;
      rssMb(rss, peak);
      printf("  %5d  %7lld  %8.3f  %8.3f / %6.3f  %8.3f  %10.1f / %7.1f  %10.1f / %7.1f  %6.0f\n",
             iscan, (long long) ds.nStorms(), sumBuild / (iscan + 1),
             blockAppend / blockN, blockMax, lastTracks,
             fileMb(sw.path()), stormsDataMb(ds), fileMb(tw.path()), tracksDataMb(ts), rss);
      blockAppend = blockMax = 0.0;
      blockN = 0;
    }
  }

  double rss, peak;
  rssMb(rss, peak);
  double gpropsMb = (double) ds.nStorms() * sizeof(GpropsRow) / 1.0e6;
  double extMb = 4.0 * ds.gpropsExt().nColumns() * (double) ds.nStorms() / 1.0e6;
  double entriesMb = (double) ts.nEntries() * (sizeof(EntryRow) + 1 + 8) / 1.0e6;
  double tracksMb = (double) ts.nSimple() *
    (sizeof(SimpleTrackRow) + sizeof(ComplexTrackRow) + 4 * 24 + 1) / 1.0e6;
  printf("\n  summary\n");
  printf("    storms: %lld storms, %d simple tracks, %d complex, %d splits, %d merges\n",
         (long long) ds.nStorms(), ts.nSimple(), ts.nComplex(),
         builder.nSplits, builder.nMerges);
  printf("    storms append: mean %.3f s, max %.3f s (%.2f%% / %.2f%% of the interval)\n",
         sumAppend / m.nScans, maxAppend,
         100.0 * sumAppend / m.nScans / m.intervalSecs, 100.0 * maxAppend / m.intervalSecs);
  printf("    tracks rewrite at the end of the day: %.3f s (%.2f%% of the interval;"
         " criterion 10%%)\n", lastTracks, 100.0 * lastTracks / m.intervalSecs);
  printf("    storms file: %.1f MB for %.1f MB of data (%.2f)\n",
         fileMb(sw.path()), stormsDataMb(ds), fileMb(sw.path()) / stormsDataMb(ds));
  printf("    tracks file: %.1f MB for %.1f MB of data (%.2f)\n",
         fileMb(tw.path()), tracksDataMb(ts), fileMb(tw.path()) / tracksDataMb(ts));
  printf("    memory: rss %.0f MB, peak %.0f MB; model, approx: gprops %.0f MB,"
         " ext columns %.0f MB, entries %.0f MB, track tables %.0f MB\n",
         rss, peak, gpropsMb, extMb, entriesMb, tracksMb);
  printf("    (synthetic scan building, not part of TitanDP: mean %.3f s per scan)\n",
         sumBuild / m.nScans);
  return 0;
}

} // namespace tdtest
