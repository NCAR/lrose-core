# TitanDP threading review

2026-12-31. lrose-core `titandp-devel` at `b9e681f53`, release build,
KFTG case with every enhanced property group on.

## Conclusion

**Threading the storm property computation would save under 2% of
the run time, so it isn't worth doing.** About 95% of TitanDP's time
goes into reading and decoding the input volumes. Storm property code
(`Props`, `Area`, `DpAccumulator`) didn't show up in any of 263 stack
samples, even in the busiest part of the case, at about 12 storms per
scan.

If speed matters, work on the input read instead (best first):

1. Run separate processes over different scans when reprocessing
   archives, then retrack once.
2. Fix the min/max test in `libs/Mdv` (`MdvxField::computeMinAndMax`),
   and remove the min/max scans that repeat on unchanged data. They
   are about a third of the read time.
3. Make RadxCartDP's intermediate files cheaper to decode.
4. Skip DataMapper registration in archive runs (small).

This updates the expectation in the storm properties plan, §9.2
("Performance, later"), that per-storm threading would pay off: the
reads, not the properties, are the cost.

## 1. How it was measured

No code was changed. `eu-stack` attached to a running TitanDP and
recorded its call stack every 0.7 to 1.5 s of wall-clock time, so each
sample shows what the program was doing at that moment, waiting on
the disk included.

| Run | Period | Storms | Samples |
|---|---|---|---|
| Quiet | The 48-hour rerun, around 2015-06-25 19:00 UTC | 1 to 5 per scan | 120 |
| Busy | 2015-06-26 04:00 to 06:00 UTC: 23 scans in 102 s, about 4.4 s per scan | 280, about 12 per scan (the case's peak is 16) | 143 |

The busy run used the KFTG params with `storm_data_dir` set to a
scratch directory and `auto_restart = FALSE`, so that it ran only the
two hours.

The debug-build timings in `TitanDP_test_log.md` point the same way:
about 1.1 to 1.2 s per scan with the options off, about 8.9 s with
every group on, and about 0.7 to 1.1 s per scan to decode each extra
field.

## 2. Where the time goes

| Stage | Quiet (120) | Busy (143) |
|---|---|---|
| Reading and decoding the input volume (`InputMdv::read`) | 112 | 136 |
| Writing the storms and tracks files | 0 | 3 |
| Clumping and identification | 0 | 2 |
| Tracking | 1 | 1 |
| Latest data info and DataMapper (DNS lookup) | 4 | 1 |
| Inside HDF5, stack too deep to see the caller | 3 | 0 |
| **Storm properties** (`Props`, `Area`, `DpAccumulator`) | **0** | **0** |

With 0 hits in 143 samples, storm properties take at most about 2% of
the run, at 95% confidence. Perfect 8-way threading would save no more
than that.

## 3. Inside the read

The 136 busy-run samples in `InputMdv::read` (the call chain is
`DsMdvx::readVolume`, then `Ncf2MdvTrans`, then the netCDF and HDF5
libraries), grouped by their innermost recognisable function:

| Part | Samples | Share |
|---|---|---|
| HDF5 chunk read and zlib inflate | 67 | 49% |
| Min/max scans (`MdvxField::computeMinAndMax`, `_check_finite`) | 48 | 35% |
| Type conversion and copies (int16 to float, memset, memcpy) | 19 | 14% |
| `TempGrid` (temperature levels per grid column) | 2 | 1% |

The min/max scans run several times for every field of every scan:
when `Ncf2MdvField` builds the `MdvxField`, again in `convertType`
under `_apply_read_constraints`, and again in `convertType` from
`Mdvx::_readNcf`. Each scan also calls `_check_finite`, which tests
every value for NaN or infinity.

## 4. A long-standing bug defeats the min/max skip

`MdvxField::computeMinAndMax` (`libs/Mdv/src/MdvxField/MdvxField.cc`,
about line 6380) is meant to return early, unless forced, when the
field already has a min and max:

```cpp
// don't do it if already done

if (!force) {
  if ((_fhdr.min_value != 0.0 || _fhdr.max_value != 0.0) &&
      (_fhdr.min_value != _fhdr.max_value) &&
      !std::isfinite(_fhdr.min_value) &&   // should be isfinite
      !std::isfinite(_fhdr.max_value)) {   // should be isfinite
    return 0;
  }
}
```

The test requires both values to be *not* finite, which is the reverse
of what's intended, so the skip almost never happens and every call
rescans the whole volume. It has been like this since the CVS import
(2016); the 2022 change only added the `std::` qualifier.

Some callers pass `force = true` and would still scan, so a full fix
would also remove the scans that repeat on unchanged data.

This is shared Mdv library code, used by many applications. A fix
needs a careful review of callers that may rely on the recompute, and
its own branch, not `titandp-devel`.

## 5. Why not thread the read

- The system HDF5 (1.12.1) is built with thread safety off
  (`h5cc -showconfig`: "Threadsafety: no"), and netCDF is not
  thread-safe either. Reading several fields at once in one process
  would just take turns on HDF5's global lock.
- Overlapping the read of the next scan with processing the current
  one can save at most the roughly 5% that isn't the read.
- Parallel reads need separate processes, each reading different
  files.

## 6. What would pay off, best first

1. **Separate processes over different scans, for archive
   reprocessing.** Identification is independent from scan to scan;
   only tracking is sequential, and `-mode RETRACK` already rebuilds
   tracks from storms files. Each worker would identify a time range
   into its own storms file, then the tracks would be rebuilt once over
   the whole period. With 8 cores a 48-hour case could run several
   times faster. It would need a way to join the per-range storms
   files, and a check of storms at the range boundaries. Real-time
   doesn't need it: about 4.4 s per scan is well inside a 5-minute
   volume interval.
2. **Fix the min/max test and the repeated scans in `libs/Mdv`**
   (§4). This targets about a third of the read time, with no
   threading. Every application that reads CF NetCDF through Mdvx
   would benefit.
3. **Make RadxCartDP's intermediate files cheaper to decode.** A lower
   deflate level, no compression, or native MDV would cut the roughly
   half of the read that is HDF5 decompression, at the cost of disk
   space.
4. **Skip DataMapper registration in archive runs.** For every scan,
   `StormIdent::_writeLdataInfo` calls `DsLdataInfo::write`, which
   registers with the DataMapper; `DmapAccess::regLatestInfo` constructs
   `GetHost`, which does a DNS lookup. That was 1 of 143 busy samples
   and 4 of 120 quiet ones: small, but wasted in archive runs.

## 7. If properties are ever threaded

The loop is already shaped for it. `Identify::_processClumps` computes
each clump into its own `StormRows`, collects them in `_pending`, then
adds them to the dataset one by one after the loop. A parallel version
would give each thread its own `Props` object, since `Props` holds
per-storm work arrays (`_layer`, `_dbzHist`, the `DpAccumulator` work
grid), and would keep the final add and the storm numbering in clump
order.

Not checked in this review: whether the shared objects `Props` reads,
such as `ModelProfile` (temperature profiles) and `Verify`, are safe to
use from several threads at once.

## 8. Caveats

- Sampling is wall-clock and coarse, so the percentages are
  approximate. The conclusion about storm properties doesn't depend on
  the exact figures: they never appeared.
- The busy-window run competed with the 48-hour run for the disk,
  which could inflate the read's share a little. It cannot hide a
  property cost.
- The read breakdown groups samples by their innermost recognisable
  function. The HDF5 group includes reading and copying chunks as well
  as zlib inflate.
