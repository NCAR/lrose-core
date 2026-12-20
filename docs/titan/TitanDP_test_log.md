# TitanDP test log

A dated record of the checks run during TitanDP development: what was
run, on which commit, and the result. It is for checks that are not
(yet) a script in the repo, and for the results of each script run
that a change depended on. How to run the repeatable tests is in
[TitanDP_tests.md](TitanDP_tests.md); milestone status is in
[TitanDP_implementation_plan.md](TitanDP_implementation_plan.md).

Entries are newest first. Each gives the date, the commit the check
was run on (or "before" a commit, when it checked the change that
commit holds), what was run, and the result. The log starts at M10;
earlier results are in the plan (M0 to M9) and the tests doc.

Conventions: "debug build" is `build/debug`. "Test days" are the KFTG
days 2015-06-25 and 2015-06-26 (plan D6). "Parity run" is
`run_titandp_parity.sh` over the test days with
`PARITY_AUTO_RESTART=1`, against the v5 baseline in
`~/data/TitanDP/titan/v5_days`. Scratch output was in the session
scratchpad and is not kept.

---

## 2026-12-20: v5 server, step 3 (before the step 3 commit)

- New script `parity/compare_tserver.sh` (tests doc section 10), run
  on the parity run of the test days, with the installed build of
  2026-12-16 as the v5 reference:
  `TITANDP_TSERVER_REF_BIN=~/lrose-debug/bin/PrintTitanServer
  TITANDP_TSERVER_REF_LIB=~/lrose-debug/lib`. Result: OK. All 17
  requests agree v5 against TitanDP (only the expected differences)
  and remote against local; the three mixed-format reads fail with
  their messages; the 17 v5 outputs are byte for byte the same as
  the reference build's. About 12 s.
- First run: two findings, neither from the TitanDP code.
  `fail_bad_track` (single track 99999): v5 serving crashes (exit
  139), in the reference build too; TitanDP serving fails with "No
  such complex track". `ltime` through `DsTitanServer`: `dirInUse`
  is empty in the reply, for the v5 dir and the reference build
  too, so the script leaves `dirInUse` out of the remote check.
- Remote URL form that works: `titanp:://localhost:<port>:<abs dir>`
  (`titanp://...` fails to resolve).

---

## 2026-12-20: v5 server, step 2 (before `da4d24c90`)

`TitanServer` reading TitanDP files (design
[TitanDP_v5_server_design.md](TitanDP_v5_server_design.md), §9 step 2).

- **Server output against v5.** `PrintTitanServer` on the v5 baseline
  storms dir and on the parity run's storms dir, same request, outputs
  diffed and the differing fields tallied. Requests:
  - closest 2015-06-26 20:00, all in file, `-lprops -hist -runs
    -proj_runs` (929,103 lines);
  - first before 2015-06-25 21:00 (busiest time, 8 tracks): all at
    time with `-runs`; with `-lprops -hist`; with no details; current
    entries with `-runs`; all in file with `-runs`;
  - latest; latest time (`ltime`); next scan from 2015-06-25 23:59
    and previous scan from 2015-06-26 00:10 (across the day
    boundary); closest 2015-06-26 00:00:30 with `-runs`; interval
    2015-06-25 20:00 to 21:00; single track 5 with `-lprops`; first
    before 2015-06-26 23:30 (in the data gap).

  Result: every request returned the same time, scan and line count
  as v5. The only differing fields were `dirInUse`,
  `stormPathInUse`, `trackPathInUse` and the entry offsets
  (`first/prev/this/next_entry_offset`), all expected (design §7).
  The first run also differed in `nbytes_char` (scan header and grid,
  0 against 96): fixed in the server, then rerun clean.
- **Timing** (debug build, `/usr/bin/time` of `PrintTitanServer`):
  see the table in the design doc §6. Before the one-open details
  read: 1.0 s (Rview request), 0.97 s (TimeHist), 2.23 s (all in
  file with runs). After: 0.19, 0.15, 0.27 s.
- **Mixed formats.** A scratch dir with symlinks to the v5 files of
  the 25th and the TitanDP files of the 26th: closest 2015-06-26
  01:00 fails, exit 255, with "Both v5 and TitanDP storm files among
  the days read" and the file; latest fails with "Both v5 and TitanDP
  storm files in dir". With the v5 files of the 26th added too:
  "Both v5 and TitanDP storm files for one day", naming both files.
- **v5 serving unchanged.** `PrintTitanServer` on the v5 dir, the
  installed binary (`~/lrose-debug`, built 2026-12-16, run with its
  own `lib`) against the new build, six requests (latest; closest
  across midnight with runs; all in file with all details; current
  entries; interval; single track by next scan): all byte for byte
  identical.
  Found: the old binary run with the new `libtitan.so` crashes
  (`TitanServer` layout changed); apps must be rebuilt with the
  library.
- Rview, TimeHist, DsTitanServer, TitanSelect, Tstorms2Xml,
  Storms2Xml, PrintTitanDP, TitanDP build. `TitanDPTest`: 9 tests, 0
  failed (243 checks). `check_includes.sh`: OK.

## 2026-12-20: v5 server, step 1 (before `fbf051ef1`)

`TitanDPToV5` moved from `PrintTitanDP`'s `V5Printer` to `libs/titan`.

- `PrintTitanDP -v5` dumps of both test days: md5 of the existing
  parity-run dumps taken, `run_titandp_parity.sh -c` rerun with the
  new binary (dumps rewritten, timestamps checked): all four dumps
  byte for byte identical. Parity comparisons OK, print diffs OK.
- `check_includes.sh`: OK. `TitanDPTest`: 9 tests, 0 failed.

## 2026-12-20: TitanDP rejects unknown arguments (before `78b3fe052`)

- `TitanDP ... -print_params` with: `-gen "..."` (error, exit 255);
  a stray word `foo` (error); `-mode` with no value (error); `-mode
  RETRACK -tag "" -tracks_dir /x/y -instance abc -odir /o/d` (all
  applied, shown in the printed params); `-start/-end` with no
  `-mode` (`mode = ARCHIVE`); `-v --print_params short`;
  `-mode RETRACK -f a.nc b.nc -tag t -print_params norm`. All as
  expected.
- Real retrack, the `measure_retrack.sh` form (`-mode RETRACK -tag ""
  -f <copy of 20150626.storms.nc>`): tracks file identical to the
  real-time one (`compare_tracks_files.py`).
- `TitanDPTest`: 9 tests, 0 failed.

## 2026-12-19: M10 second pass (before `e3b85f23b`)

Consolidation quirks fixed, FORECAST mode dropped.

- Parity run: exact (0 values differing within tolerance, all
  tracks matched with the same numbers, print diffs OK); TitanDP 591
  s.
- Consolidations exercised: retrack of both days with `-v`, 87
  "Consolidating complex tracks" lines; retracked tracks files
  identical to the real-time ones.
- `TitanDPTest`: 9 tests, 0 failed.
- Incident: checking that `-gen` was gone, `TitanDP -gen "..."` was
  run with no params file. Unknown arguments were then ignored, so it
  started in REALTIME mode with the defaults; stopped after about 2
  minutes. Its default output dir (`$DATA_DIR/titan/storms`) was
  checked: nothing written. Led to the change above.

## 2026-12-19: M10 first pass (before `c86e9fc83`)

Unused input fields no longer read; `InputMdv` fixes.

- Profile (gdb sampling, case 1) before the change: most time in
  reading the input volume (`MdvxField::computeMinAndMax`,
  `Mdvx::_readNcf`, `_int16_to_float32`, `_check_finite`), for ZDR,
  KDP, PID and QPE as well as DBZ and VEL.
- Parity run after the field change: exact; TitanDP 591 s (was 1297
  s; v5 569 s). After the remaining `InputMdv` and param changes:
  exact again, 596 s.
- `vel_available = TRUE` with `vel_field_name = ""` (parity params
  edited), archive run of 2015-06-26 00:00 to 00:10: each scan fails
  with "vel_available is set, but cannot find vel field", no crash.
- `TitanDPTest`: 9 tests, 0 failed.
