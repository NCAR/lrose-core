# TitanDP: tracking across the day boundary

Design, 2026-12-21. Status: proposed; the decisions in §9 are open.
Scheduled after the DP properties and the Lucid displays: stage 4 of
[TitanDP_plan.md](TitanDP_plan.md). Still not started on 2026-12-30:
stage 2 has S1 to S6 done (S7 to S9 deferred), and stage 3, the Lucid
TITAN display, is in testing (L7).

Related: [TitanDP_netcdf_io_design.md](TitanDP_netcdf_io_design.md)
(§4.3, the "Day boundary, like v5" item, which this replaces),
[TitanDP_implementation_plan.md](TitanDP_implementation_plan.md),
[TitanDP_v5_server_design.md](TitanDP_v5_server_design.md).

## 1. Aims (user, 2026-12-21)

- A day's storms file holds the storms of that day only.
- Tracking carries on across the day boundary: a storm that crosses
  midnight is tracked as if there were no boundary.
- Simple and complex track numbers start again at 0 each day.
- A track that continues from the previous day is linked to its track
  in that day: each track can carry two identities, its number in this
  day and, where there is one, its number in the previous day.
- Tracks that cross two day boundaries need no special care. For
  convective storms they are very unlikely.

## 2. Now: the v5 overlap restart

TitanDP copies Titan v5 (`auto_restart`, `restart_time`,
`restart_overlap_period`, default 3600 s):

- At `restart_time` (default 00:00 UTC) the run ends the day's files
  and starts new ones. The new day's files start with the last hour of
  the previous day: those scans are identified again from the input
  data, written again, and tracked from scratch.
- In real time the program returns from `StormIdent::runRealtime` at
  the restart time and starts again. In archive mode `TitanDP` runs
  one `StormIdent` per day, each from `start - overlap`.

What this costs:

- **Duplicate scans.** About 12 scans a day (5-minute volumes) are in
  two files, with storms identified twice. Readers have to skip them:
  `TitanServer` keeps only times later than the previous day's last.
- **Two versions of the same hour.** The new day's tracks for
  23:00-24:00 start with no history, so their numbers, forecasts and
  histories differ from the previous day's tracks for the same scans.
- **History cut at the boundary.** A track older than the overlap
  starts the new day with at most an hour of history.
  `history_in_secs`, forecast validity (`min_history_for_valid_forecast`)
  and forecast scaling then differ from continuous tracking.
- **No link.** A storm that crosses midnight becomes two unrelated
  tracks, one in each file. Nothing says they are the same storm.

## 3. Proposal

### 3.1 Days and files

- A day runs from `day_start` to `day_start + 24 h`, half open: a scan
  at exactly `day_start` belongs to the new day. `day_start` comes from
  the `restart_time` parameter (renamed, §7), default 00:00 UTC. The
  files are named by the day, as now.
- **The storms file holds only the day's scans.** No overlap, no scans
  identified twice. Its schema does not change.
- **The tracks file holds only the day's tracks,** numbered from 0,
  with links to the previous day (§4).

### 3.2 Tracking crosses the boundary unchanged

The first scan of day N is matched against the last scan of day N-1,
by the same code that matches any two scans, with the full track state
of the previous scan (the history kept in `TrTrack::status_t`). Only
the bookkeeping differs:

- Every storm of the first scan that matches into the previous day
  starts a **new simple track, numbered in day N**, as the start of a
  day must.
- Its tracking state is what continuous tracking would give:
  - a **continuation** (one storm to one storm) copies the previous
    track's status: the history arrays, `history_in_scans`,
    `history_in_secs`, `smoothed_history_in_secs`, `time_origin`;
  - a **merger or split** combines the parents' histories with the
    code that already does this for children (`TrUpdate`), with the
    parents taken from the previous day.
- The link is recorded (§4.1): the continued track, or the parents.
- Storms of the previous day's last scan that continue into the same
  previous-day complex track go into one new complex track, so a
  family stays a family. Unmatched storms start new tracks as usual.
- A gap over midnight longer than `tracking_max_delta_time` gives no
  matches, as within a day: day N then starts with no links.

So, apart from the numbers and the per-day fields (§4.1), TitanDP's
tracking over several days is the same as one continuous run with no
restart. That is the property to test (§8).

The tracking decisions use only the history fields, not the
`duration_*` or `start_*` fields (checked in `TrMatch`, `TrForecast`,
`TrUpdate`, `TrConsolidate`), so those can be per day without changing
any result.

## 4. The tracks file

### 4.1 Simple tracks: new columns

| Column | Type | Meaning |
|---|---|---|
| `prev_day_simple_track_num` | int32 | The simple track in the previous day's file that this track continues, one to one; -1 if none. |
| `prev_day_parents` | ragged int32 | For a track started at the first scan by a merger or split of previous-day tracks: those tracks' numbers in the previous day. Empty otherwise. |

A track has at most one of the two. Neither is ever set after the
first scan of the day, since only that scan matches into the previous
day. `parents` and `children` (within the day) are unchanged; a track
with previous-day parents has no same-day parents.

The other fields:

| Field | Value for a track continued from the previous day |
|---|---|
| `start_time`, `start_scan`, `end_*`, `duration_*` | within the day |
| `history_in_scans`, `history_in_secs`, `time_origin` | carried, as in continuous tracking |
| `scan_origin` | -1 if the origin is in the previous day (scan numbers are per day); `time_origin` always holds the time |

Entries change in the same way: `history_*` and `time_origin` carried,
`scan_origin` -1 when the origin is in the previous day.

### 4.2 Complex tracks

| Column | Type | Meaning |
|---|---|---|
| `prev_day_complex_track_nums` | ragged int32 | The previous day's complex tracks this family continues. Usually one; more if families joined at the first scan, or if two linked families merge later in the day (consolidation takes the union). Empty for a family that started this day. |

This is derived from the simple links, but storing it lets a reader see
whether a complex track started before midnight without opening the
previous day's files. Numbering stays as now: a complex track takes the
number of its first simple track, in this day.

### 4.3 Root attributes

| Attribute | Meaning |
|---|---|
| `prev_day_linked` | 1 if tracking started from the previous day's state, else 0 (no previous file, other storm params, or the run started fresh). |
| `prev_day_storms_file`, `prev_day_modify_code`, `prev_day_last_scan_time` | The previous day's storms data used: its file, its commit identity when linked, and the time of its last scan. |
| `prev_day_tracks_file`, `prev_day_tracks_modify_code` | The previous day's tracks file whose numbers the links use, and its commit identity. |

A reader can then check that the previous day's files are the ones the
links refer to: if the previous day has been retracked since, its
modify code differs. A linked track's last entry in the previous day
is always at that day's last scan, which is a second check.

### 4.4 No forward links

A day's tracks file is final when its day ends, and the next day never
rewrites it. "Where did this track go after midnight?" is answered by
reading the next day's backward links, which are few: at most the
storms of one scan. Writing forward links would mean rewriting the
previous day's file after the first scan of the next day, and for a
RETRACK of one day, writing into a file of another day (and tag). See
§9, D2.

### 4.5 Older files

Readers key on which variables are present (`Constants.hh`), so files
without the new columns read as having no links. Older files may still
hold overlap scans; `TitanServer` already skips them, and so does the
Lucid TITAN display (`TitanSnapshot`, since 2026-12-27), when the
previous day is loaded.

## 5. The modes

### 5.1 Archive

`TitanDP` keeps one tracking state for the whole `-start` to `-end`
range. At each day boundary it closes day N-1's files, opens day N's,
and goes on tracking with the previous scan in memory. Each scan is
identified once. The per-day `StormIdent` loop in `TitanDP::_runArchive`
goes.

The first day of a run is linked to the day before if that day's
storms file exists, has the same storm params, and its last scan is
within `tracking_max_delta_time` of the first scan; the state is
rebuilt by retracking (§5.3). Otherwise the first day starts fresh.

### 5.2 Real time

The run no longer returns at the restart time. When the first scan of
a new day arrives it switches files as in §5.1 and carries on.

A start or restart on day D (M7: keep the committed scans that match
the input data, rebuild the tracks) first rebuilds the state at the
end of day D-1 (§5.3), then retracks day D's kept scans from it, then
carries on.

### 5.3 Rebuilding the previous day's state

A restart on day D, or a RETRACK whose range starts on day D, needs
the state at the end of day D-1, and that state must give the same
simple track numbers as the day D-1 tracks file the links will point
into.

Retracking day D-1 from its start with no state is not enough. Its
tracks that came over from day D-2 would start with no history, so
their forecasts are invalid for the first part of the day, the
matches can differ, and a different match shifts the number of every
simple track started later that day. Links built from it would point
at the wrong tracks. The v5 overlap restart has the same weakness, for
the hour it retracks.

Proposed: **retrack day D-2 from its start with no state, then day D-1
from the state at the end of D-2.** Day D-1 is then tracked exactly as
the live run tracked it, unless a family crossed two boundaries, into
day D-2 and on into day D-1: its state at the end of D-2 came from a
fresh start, so it can differ. By §1 such families need no care, but
one of them can still shift day D-1's numbers if it is tracked
differently there; the checks of §4.3 would show the mismatch.

If day D-2 has no storms file, day D-1 is retracked from its start; if
day D-1 has none, day D starts fresh.

This keeps one code path (the tracks are derived data, rebuilt by
retracking, as decided for M7), and the tracks files stay a function of
the storms files and the params.

Cost: two days' retrack, about 8 s for the test days at single-radar
size. For mosaic-sized days retracking is not yet fast enough (tests
doc §9: about a day for a busy 3000-storm day), and neither is
real-time tracking. When that is fixed, the alternative is to store
the state at each day's last scan in its tracks file and read it back
(D3), which is exact and costs nothing to read.

### 5.4 RETRACK

Days are retracked in order with the state carried in memory. The
first day of the range is linked to the day before, with the state
rebuilt as in §5.3. So RETRACK of one day gives the same tracks as the
real-time run, apart from the families of §5.3. A tagged tracks file
(`.titandp.tracks.<tag>.nc`) is tracked with the tag's params, so its links
refer to the previous day's file with the same tag, which a RETRACK
of the range writes; with other params the numbers in the untagged
file are different.

## 6. Readers

- **`TitanServer` (v5 view for Rview and TimeHist):** nothing needs to
  change. The links have no v5 field and are left out; `scan_origin`
  -1 is passed on. One visible change: just after midnight, past track
  positions in Rview and the TimeHist plots of a track start at
  midnight, where the v5 overlap showed the hour before. The server
  could join the previous day's part of a linked track for display
  (D5); the full view belongs in Lucid, which can follow the links.
- **Following a track across days** (Lucid, the parity comparison):
  open both days' tracks files and use the links. A library helper for
  this waits for its first real user. In Lucid (stage 3, 2026-12-27)
  all the day-file handling is in `TitanSnapshot`, which until then
  drops the overlap scans and shows a track crossing midnight as two
  tracks (plan display D9); that is the one place to change there
  (plan §5).
- **`Tstorms2NetCDF`-style single files and the later consumers:** the
  links are a few more columns.

## 7. Parameters

| Now | Proposed |
|---|---|
| `auto_restart` (forced TRUE in real time) | removed: day files always |
| `restart_time` | renamed `day_start_time` |
| `restart_overlap_period` | removed |
| | `link_to_previous_day` (default TRUE): FALSE starts each run's first day fresh |

The `restart/` and parity scripts set the old parameters, and change
with them. TDRP warns about unknown parameters in old params files.

## 8. Testing

- **Continuous reference.** A Titan v5 ARCHIVE run over both test days
  with `auto_restart = FALSE` writes one file covering both days, with
  continuous tracking: the reference for the new behaviour. (Running
  it means writing to `~/data/TitanDP`, so it is the user's call; it
  could go in `~/data/TitanDP/titan/v5_continuous`.)
- **Parity.** `compare_titan_titandp.py` learns to compare TitanDP's
  day files with the one v5 file. Storms scan by scan, and track entries
  storm by storm, with v5 tracks mapped to TitanDP tracks across
  midnight through `prev_day_simple_track_num` and `prev_day_parents`.
  The result must be exact apart from the numbers and the per-day
  fields.
- **Storms files:** each day's scans all lie within the day, and the
  two days hold every scan once.
- **Retrack:** RETRACK of day 2 alone gives day 2's real-time tracks
  file (§5.4); RETRACK of both days gives both.
- **Restart (`restart/`):** the M7 scenarios, plus a restart just after
  midnight and one in the middle of day 2; each must give the
  uninterrupted run's files. `check_overlap.py` goes.
- **Server:** `compare_tserver.sh` compares v5 and TitanDP outputs
  request by request. Against the continuous v5 file, the day-2
  requests differ in track numbers by design, so the comparison maps
  them, or keeps v5 parity for day 1 and checks day 2 against the
  TitanDP files directly. The midnight requests (`next_over_midnight`,
  `closest_midnight`, `overlap_hour`) stay.
- **Unit tests:** the new columns written and read; older files read
  as unlinked.

## 9. Decisions

- **D1. How the links are held.** Proposed: a scalar for the one-to-one
  continuation and a ragged list for previous-day parents, as within a
  day continuation and parentage are different things, plus the
  complex-level list. Alternative: one ragged list of previous-day
  tracks with a link type.
- **D2. Forward links.** Proposed: none stored; a reader finds them in
  the next day's backward links (§4.4). Alternative: rewrite the
  previous day's tracks file once, after the first scan of the new day.
- **D3. State for a restart or a RETRACK.** Proposed: retrack the two
  previous days, the first from its start (§5.3). Alternative: store
  the state at each day's last scan in its tracks file and read it
  back. That is exact and cheap at any size, but it is a second path
  that has to agree with the first, and a RETRACK with other params
  could not use the state the real-time run stored.
- **D4. The v5 overlap.** Proposed: remove it, with `auto_restart` and
  `restart_overlap_period`; TitanDP always writes day files. The
  current parity results against `v5_days` stay in the test log as a
  record.
- **D5. Display across midnight in Rview and TimeHist.** Proposed: no
  change now (tracks start at midnight there); Lucid follows the
  links. Alternative: `TitanServer` joins the previous day's part of a
  linked track.
- **D6. The continuous v5 reference run** (§8), into
  `~/data/TitanDP/titan/v5_continuous`.

## 10. Steps

1. Schema: the new columns and attributes in `TrackSet` and the rows,
   the reader and the writer; unit tests, including older files.
2. Archive mode across days: one tracking state for the run, the file
   switch at the boundary, the carried state for continuations and
   previous-day parents (`TrUpdate`, `StormTrack`), the parameter
   changes. Check that the previous scan's storms do not refer into
   the closed day's `Dataset`.
3. The continuous v5 reference (D6) and the parity comparison across
   days (§8): exact.
4. Real time and RETRACK: the in-process day switch, the rebuild of
   the previous day's state from the two days before (§5.3), linking
   the first day; the restart and retrack tests. With only two test
   days, §5.3 with a real day D-2 needs a third day of data, or a
   test-only short "day".
5. Readers: `TitanServer` check, `compare_tserver.sh` (§8); D5 if
   chosen.
6. Docs: the NetCDF design §4.3, the plan (stage 4 of
   [TitanDP_plan.md](TitanDP_plan.md)), the tests doc, the test log.

## 11. Not covered

- Tracks that cross two boundaries get no special handling beyond
  §5.3.
- To confirm in step 2: the first scan of a day numbers its simple
  tracks the same with or without the previous day's state
  (`_updateTracks` gives each storm one track, in storm order), so
  only different matches later in the day change the numbers.
- Forecast verification (deferred, implementation plan D4) needs
  later scans, which for the last scans of a day are in the next
  day's files.
- Mosaic-size performance of retracking and tracking (tests doc §9).
