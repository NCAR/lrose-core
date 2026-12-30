# LdataInfo: removing toolsa/fmq, moving the Fmq base class to didss (plan)

Plan, 2026-12-28; revised 2026-12-29 for the user's decision to move
the `Fmq` base class into `libs/didss` (§3).

**Status (2026-12-29): implemented on branch `ldatainfo-devel`, all
in one step; every issue of the Fmq review (§13) fixed; next, the
user's real-time test.** The decisions of §10 were all taken (§12,
with what was tested). Not yet tested: `DsFileDist` end to end, and
the V32 refusal of a message over 2 GB (§13, #6).

Review of `LdataInfo` (`libs/didss`), the toolsa FMQ C code
(`libs/toolsa/src/fmq`) and the 64-bit `Fmq` library (`libs/Fmq`,
merged into master as `1d67ca095`).

## 1. Background

`LdataInfo::write()` writes up to three sets of files in the data
directory, each under the `.lock` file that serializes writers:

| Files | Content | Default | Env var |
|---|---|---|---|
| `_latest_data_info` | old ASCII format | on (`_useAscii`) | `LDATA_AS_ASCII=false` turns it off |
| `_latest_data_info.xml` | XML, readable by users | on (`_useXml`) | `LDATA_AS_XML=false` |
| `_latest_data_info.stat`, `.buf` | toolsa FMQ, each message the serialized info | on (`_useFmq`) | `LDATA_FMQ_ACTIVE=false`; `LDATA_FMQ_NSLOTS` |

The queue is needed because, when data arrives quickly, a busy reader
could miss an update if it only read the latest file; the queue lets
the reader see every update in turn. Its default size is 2500 slots
(`LDATA_NSLOTS_DEFAULT`) of 500 bytes each (`LDATA_BUFSIZE_PER_SLOT`),
a 1.25 MB buffer.

`read()` tries the queue first, then the XML file, then the ASCII
file (§2.3 for a problem with that order).

## 2. What the review found

### 2.1 Users of toolsa/fmq

The C API is `FMQ_*` in `toolsa/fmq.h`. Outside `libs/toolsa` and
`deprecated/` (not built) there are three users:

| User | Use |
|---|---|
| `libs/didss` `LdataInfo` | the latest-data-info queue |
| `apps/dsserver/src/DsFileDist` | a private error queue between its own threads, in a file in `tmp_dir` (`DsFileDist.cc`: created in the constructor, written by the put threads, read in the main loop) |
| `apps/didss/src/fmq_print` | prints a toolsa queue's stats and slots; cannot read V64 queues |

`libs/Fmq` is an independent implementation (a C++ port of the same
design); it does not call toolsa/fmq.

### 2.2 How LdataInfo uses the queue

About 15 of the ~50 toolsa functions:

- **Write** (`_writeFmq`, on every `write()`): `FMQ_init`,
  `FMQ_open_rdwr`, else `FMQ_open_create`; `FMQ_set_compress` with
  `TA_COMPRESSION_ZLIB`; `FMQ_write`; `FMQ_free`. The queue is opened
  and closed on every write.
- **Read** (`_openReadFmq`, `_readFmq`, `_closeReadFmq`): `FMQ_init`,
  `FMQ_open_rdonly`; `FMQ_seek_start` (`setReadFmqFromStart`) or
  `FMQ_seek_last`; `FMQ_read`, `FMQ_msg`, `FMQ_msg_len`,
  `FMQ_msg_id`; `FMQ_close`, `FMQ_free`. The reader reopens the queue
  if the stat or buf file changes size.
- **Seeks:** `FMQ_seek_back` in `readForced()`; `FMQ_seek_to_id` in
  `setSaveLatestReadInfo()`, which keeps the last ID read in a state
  file (`latest_read_info.<label>.<dir>` in the tmp dir) so that a
  reader resumes where it left off after a restart.

The message (`assemble()`) is the XML, preceded by the old binary
`info_t` struct (and a lead time for forecasts) **when `_useAscii` is
on**, the default. `disassemble()` looks for the XML at the start of
the buffer first, then after the binary struct, and only then decodes
the binary struct alone.

### 2.3 Existing problems noted

- **Updates from writers without the queue can be missed.** In
  `read()`, if the queue is usable but has no new message, `read()`
  returns -1 without looking at the XML or ASCII file. So an update
  written only to the ASCII or XML file (for example by
  `libs/python/src/ldata.py`) is not seen by C++ readers while a queue
  exists in the directory.
- `_checkFilesForReading()` applies `max_valid_age` to the XML and
  ASCII files but not to the queue files (the age is checked when the
  queue is opened).

### 2.4 The 32-bit limits, for LdataInfo

- **Buffer offsets and sizes** (`si32`): the queue is 1.25 MB, far
  from 2 GB. No limit in practice.
- **Message IDs:** wrap at 1e9 in both formats, handled.
- **Times** (`si32`): the stat `time_written` and the slot `time`
  overflow in January 2038. `LdataInfo` does not use them: it uses the
  file modify times, and the times in the XML, written with `%ld`
  (64-bit clean).
- **The binary `info_t`** (`ti32 latestTime`) in each queue message
  also overflows in 2038; it goes when the ASCII output goes (§4).

### 2.5 The on-disk formats

| | Stat cookie | Read by toolsa | Read by `Fmq` | Written by `Fmq` |
|---|---|---|---|---|
| V32 (toolsa layout) | 88008801 | yes | yes | when appending to an existing V32 queue |
| V64 | 88008803 | no | yes | new queues (always; no option for V32) |

The buf cookie (88008802) and the entry layout (cookie, slot number,
message, pad, ID) are shared; V64 pads entries to 8 bytes, V32 to 4.
`Fmq` detects the layout from the stat cookie when the queue is opened
(`Fmq::_detect_format`). Opened read-write, an existing queue is
checked, and cleared if invalid (`_check_and_clear`); a missing queue
is created.

An old (toolsa) writer that finds a V64 queue: inferred at first to
recreate it as V32. **Testing showed otherwise** (2026-12-29): the old
`LdataInfo::write` reports `Cannot write fmq` and returns an error
(`LdataWriter` exits non-zero), the XML file is still updated, and the
V64 queue is left intact (its youngest ID unchanged). The new reader
picks such an update up from the XML file, because it now reads the
XML file whenever it is newer than the last update seen (§6).

### 2.6 Dependencies

`Fmq` links `dataport didss dsserver rapformats toolsa`
(`libs/Fmq/src/CMakeLists.txt`), so `didss` cannot use `libs/Fmq` as
it is: `didss` -> `Fmq` -> `didss` would be circular.

The base class itself needs very little of that. `Fmq.cc` and the
device classes include only `dataport` and `toolsa` headers, except
for `dsserver/DmapAccess.hh`:

- `Fmq.cc` uses it in one place, `_doRegisterWithDmap()`, which
  registers the queue with the DataMapper on writes when
  `setRegisterWithDmap(true, ...)` has been called (off by default).
- `FmqDevice.cc` includes it but does not use it.

The rest of `libs/Fmq` (`DsFmq`, `DsFmqMsg`, `DsRadarQueue`,
`GenericQueue`, `NowcastQueue`, `DrawQueue`, `RemoteUIQueue`) uses the
server side (`dsserver`) and `rapformats`, and stays where it is.

## 3. The plan (user, 2026-12-29)

1. Remove toolsa/fmq completely.
2. Move the `Fmq` base class into `libs/didss` (§5).
3. Change `LdataInfo` to use it (§6).
4. Change all other code for the move (§5.4, §7).

So `LdataInfo` uses the tested 64-bit `Fmq` code, with no second
queue implementation and no circular dependency: `didss` still needs
only `dataport` and `toolsa`, and `libs/Fmq` keeps depending on
`didss`.

This replaces the earlier recommendation (2026-12-28) of a small
private queue class in `didss`, which would have duplicated part of
`Fmq.cc` (§11).

Steps, each with a build of everything and its tests (§9):

| Step | Content |
|---|---|
| 1 | Stop writing the ASCII file (§4). Independent of the rest |
| 2 | Move the `Fmq` base class to `didss`; the DataMapper hook; includes and CMake (§5) |
| 3 | `LdataInfo` on `Fmq` (§6) |
| 4 | `DsFileDist` on `Fmq`; `fmq_print`; delete toolsa/fmq (§7) |

## 4. Step 1: stop writing the ASCII file

- `_useAscii` false by default for writing. Keep reading the ASCII
  file as the last fallback for a release or two, then drop it
  (**Decision Q2**).
- The queue message becomes XML only; current readers already decode
  that (§2.2), and so do old releases: the check for XML at the start
  of the message is in the earliest git history of `LdataInfo.cc`
  (2016). (To confirm on the oldest release still in use at sites,
  §9.)
- Keep `setUseAscii()` and the `useAscii` field of `DsLdataMsg`
  (`DsLdataServer` passes it through), as no-ops for writing, so that
  the client/server protocol with older builds does not change.
- `LDATA_AS_ASCII`: kept, default now false; `true` turns the ASCII
  file back on for sites that still read it.
- Callers to change:
  - `libs/python/src/ldata.py` reads and writes the ASCII file: move
    it to the XML file.
  - `apps/scripts/src/push_files_ftp.py`, `push_spdb_files_ftp.py`
    push the ASCII file: push the XML file (and the queue files, if
    the remote side reads them).
  - `apps/scripts/src/rm_latest_data_info_files`,
    `rm_ldata_fmq_files`: check the file names.
  - `docs/runtime/env_vars.md` documents `LDATA_FMQ_ACTIVE`,
    `LDATA_FMQ_NSLOTS` and `LDATA_NO_WRITE`, but not `LDATA_AS_ASCII`
    or `LDATA_AS_XML`: add them.
  - Release note.
- Fix the missed-update problem of §2.3 at the same time: when the
  queue has no new message, still check the XML file's modify time
  against `_prevModTime`, and read it if newer.

## 5. Step 2: move the Fmq base class to didss

### 5.1 What moves

`Fmq.hh` includes `FmqDeviceFile.hh` and `FmqDeviceShmem.hh`, and an
`Fmq` holds an `FmqDevice *`, so the device classes move with it:

| From `libs/Fmq/src/` | To `libs/didss/src/` |
|---|---|
| `include/Fmq/Fmq.hh`, `Fmq/Fmq.cc` | `include/didss/Fmq.hh`, `Fmq/Fmq.cc` |
| `include/Fmq/FmqDevice.hh`, `Fmq/FmqDevice.cc` | `include/didss/FmqDevice.hh`, `Fmq/FmqDevice.cc` |
| `include/Fmq/FmqDeviceFile.hh`, `Fmq/FmqDeviceFile.cc` | `include/didss/FmqDeviceFile.hh`, `Fmq/FmqDeviceFile.cc` |
| `include/Fmq/FmqDeviceShmem.hh`, `Fmq/FmqDeviceShmem.cc` | `include/didss/FmqDeviceShmem.hh`, `Fmq/FmqDeviceShmem.cc` |
| `libs/Fmq/fmq.doc` | `libs/didss/doc/fmq.doc` |

With `git mv`, so the history follows. About 7,000 lines, unchanged
apart from the includes and the hook of §5.2. Their dependencies are
all in `toolsa` (`compress`, `MemBuf`, `MsgLog`, `pmu`, `heartbeat`,
`file_io`, `Path`, `TaStr`, `uusleep`) and `dataport` (`bigend`),
which `didss` already links.

### 5.2 The DataMapper registration

`didss` cannot call `DmapAccess` (`dsserver` depends on `didss`). So:

- In the base class, `_doRegisterWithDmap()` becomes a protected
  virtual method that does nothing; `setRegisterWithDmap()` and its
  settings (`_registerWithDmap`, `_dmapRegIntervalSecs`,
  `_dmapPrevRegTime`) stay in the base class, so callers do not change.
- `DsFmq` (`libs/Fmq`) overrides `_doRegisterWithDmap()` with the
  current code (`DmapAccess::regLatestInfo`, at the set interval).
- Remove the unused `DmapAccess.hh` include from `FmqDevice.cc`.

Who registers today: about 20 apps, through `DsFmq` or `DsRadarQueue`
(a `DsFmq`), which keep working unchanged. The one exception found is
**`DsFmqServer`**, which holds a plain `Fmq _fmq` and calls
`setRegisterWithDmap` for its clients. It changes to a `DsFmq` used on
the local path, or to a small subclass of `Fmq` with the override (to
be settled when coding; the first is simpler if `DsFmq` behaves
exactly as `Fmq` for a plain path). The other plain `Fmq` found,
`TsFmq2Tcp`, does not register.

A side benefit: `LdataInfo`, on the base class, never registers its
queue with the DataMapper; `DsLdataInfo` keeps doing its own
registration as now.

### 5.3 CMake

- `libs/didss/src/CMakeLists.txt`: add the four `.cc` files; the
  headers install with the other `didss` headers. Link libraries
  unchanged (`dataport toolsa`).
- `libs/Fmq/src/CMakeLists.txt`: remove them. `Fmq` keeps linking
  `didss`.
- Apps: every app whose `CMakeLists.txt` mentions `Fmq` already has
  the `didss` include directory and library (checked 2026-12-29), so
  no app CMake file needs to change for the move itself.
  `DsFileDist` uses `Fmq` from `didss` only (§7).

### 5.4 Includes

- In `libs/Fmq`: `DsFmq.hh`, `DsFmqMsg.hh` and the `.cc` files include
  `<didss/Fmq.hh>`; the moved files include `<didss/...>`.
- Apps that include `<Fmq/Fmq.hh>` directly (8 found in lrose-core,
  2026-12-29): `DsFmqServer`, `HsrlSim`, `IpsTsArchive`, `TsFmq2Tcp`,
  `TsSmartSave`, `TsStatusMonitor`, `TsScanInfoMerge`,
  `SpolTsMonitor`. They change to `<didss/Fmq.hh>`.
- Apps that include only `<Fmq/DsFmq.hh>`, `<Fmq/DsRadarQueue.hh>`
  and the other derived classes need no change.
- **Outside lrose-core:** at least `apar`
  (`AparTsArchive.hh` includes `<Fmq/Fmq.hh>`); there may be others
  at sites. **Decision Q5:** keep forwarding headers in
  `libs/Fmq/src/include/Fmq/` (`Fmq.hh`, `FmqDevice*.hh`, each one
  line, `#include <didss/...>`) for a release, so that outside code
  still builds, or none.

### 5.5 Binary compatibility

The `Fmq` symbols move from `libFmq` to `libdidss`. Programs built
outside lrose-core against the shared libraries must be rebuilt;
release note. Source code needs at most the include change of §5.4.

## 6. Step 3: LdataInfo on Fmq

| toolsa | `Fmq` |
|---|---|
| `FMQ_init` + `FMQ_open_rdwr` / `FMQ_open_create` | `initReadWrite(path, ..., nslots, bufSize)` (creates if absent, checks and clears if invalid) |
| `FMQ_set_compress`, `FMQ_set_compression_method(ZLIB)` | `setCompressionMethod(TA_COMPRESSION_ZLIB)` |
| `FMQ_write` | `writeMsg(0, 0, buf, len)` |
| `FMQ_init` + `FMQ_open_rdonly` | `initReadOnly(path, ...)` |
| `FMQ_seek_start` / `_last` / `_back` | `seek(FMQ_SEEK_START / FMQ_SEEK_LAST / FMQ_SEEK_BACK)` |
| `FMQ_seek_to_id` | `seekToId(id)` |
| `FMQ_read` | `readMsg(&gotOne)` |
| `FMQ_msg`, `FMQ_msg_len`, `FMQ_msg_id` | `getMsg()`, `getMsgLen()`, `getMsgId()` |
| `FMQ_close`, `FMQ_free` | `closeMsgQueue()` |

- `LdataInfo.hh` no longer includes `toolsa/fmq.h`: the reader handle
  becomes a pointer to a forward-declared `Fmq` (or a
  `std::unique_ptr<Fmq>`), so the public header carries no queue
  details. The public methods (`setUseFmq`, `setFmqNSlots`,
  `writeFmq`, `setReadFmqFromStart`, `setSaveLatestReadInfo`) are
  unchanged.
- The heartbeat function set to `NULL`: `LdataInfo` never blocks in
  the queue.
- Kept as now: the writer opens the queue on each write, under the
  `.lock` file; the reader reopens the queue when the files change
  size; the resume state (`FMQ_id:<n>`) keeps its form, so state files
  written by old readers still work.
- The format follows `Fmq` (§2.5): existing V32 queues are read and
  appended to as V32, so mixed old and new builds keep working on
  them; new queues are created as V64 (**Decision Q1**).

## 7. Step 4: remove toolsa/fmq

1. `DsFileDist`: replace the toolsa calls with `Fmq` from `didss`
   (create in the constructor, `initReadWrite` in the put threads,
   `readMsg` in the main loop). Its queue is private to the process,
   so the format does not matter.
2. `fmq_print`: retire it (`FmqMon` and the `libs/Fmq` tools cover
   most of it), or port `print_stats.cc` and `print_slots.cc` to
   `Fmq` (**Decision Q3**).
3. Delete `libs/toolsa/src/fmq`, `toolsa/fmq.h` and
   `toolsa/fmq_private.h`, and their entries in the toolsa
   `CMakeLists.txt`. The deprecated apps that include `fmq.h` are not
   built.
4. Release note: toolsa/fmq removed, the `FMQ_*` C API with it; the
   `Fmq` base class now in `didss` (`<didss/Fmq.hh>`); rebuild
   needed (§5.5).

## 8. Order and branch

Step 1 is independent and small. Steps 2 to 4 can be done in one
branch, step 2 first so that the `libs/Fmq` users are checked before
`LdataInfo` changes (**Decision Q4**). The work touches shared
libraries used across lrose-core, so it goes on its own branch from
master, not on `titandp-devel`.

## 9. Tests

- **Build:** a clean CMake build of everything after each step.
- **`libs/Fmq` users, after step 2:** `FmqTest` (local and through
  `DsFmqServer`), `Fmq2Fmq`, `FmqMon`; a `DsRadarQueue` app writing
  and a reader; the shared-memory device; **DataMapper registration**
  from a `DsFmq` and from `DsFmqServer` (`PrintDataMap`).
- **LdataInfo interop, after step 3:**
  - new writer, old (toolsa) reader, on an existing V32 queue;
  - old writer, new reader, V32 and V64;
  - old writer on a V64 queue: see §2.5 (no recreation; queue write fails);
  - `FmqMon` reading a queue written by the new `LdataInfo`.
- **Wrap-around:** a small queue (`LDATA_FMQ_NSLOTS=8`), many writes,
  a reader keeping up and one falling behind by more than the queue.
- **Resume:** `setSaveLatestReadInfo` and seek to ID across a reader
  restart, including a state file written by an old build.
- **IDs:** wrap at 1e9 (a test that starts the queue near the wrap).
- **Concurrency:** a reader polling while a writer writes as fast as
  it can; several writers through the `.lock` file.
- **Fallbacks:** queue removed while a reader runs (done, §14.2); queue files
  resized (`LDATA_FMQ_NSLOTS` changed); XML only (`LDATA_FMQ_ACTIVE=
  false`); the missed-update fix of §4.
- **XML-only messages** read by the oldest release still in use.
- **`DsFileDist`**, after step 4: an error from a put thread reaches
  the main loop.
- The `LdataWriter`, `LdataWatcher`, `LdataMultWatcher` and
  `InputWatcher` runs, by hand, as a regression check.

## 10. Decisions for the user

- **Q1. Layout of new LdataInfo queues.** Sites often run builds of
  different ages against the same directories. If a new writer creates
  a V64 queue, old readers cannot open it and fall back to the XML file
  (so they lose the see-every-update guarantee), and old writers
  fail to write it but still update the XML file (§2.5). Options:
  - (a) create V64, as `Fmq` does, plus an option to create V32 at
    mixed sites (for example `LDATA_FMQ_FORMAT=32`). `Fmq` has no way
    to choose today, so this adds a small public setter to `Fmq`
    (for example `setCreateFormat(FmqFormat::V32)`), usable by any
    queue. **Recommended**;
  - (b) create V64 only, as `Fmq` does now; mixed sites upgrade their
    readers together.
- **Q2. ASCII reading:** how long to keep reading the ASCII file
  after it is no longer written (one release, two, or until a
  specific site has moved).
- **Q3. `fmq_print`:** retire it, or port it to `Fmq`.
- **Q4. Order:** step 1 on its own first, then steps 2 to 4 on one
  branch. **Recommended.**
- **Q5. Forwarding headers** in `libs/Fmq/src/include/Fmq/` for
  outside code, for a release (**recommended**), or none.

## 11. Considered and not recommended

- **A private queue class in didss** (the recommendation of
  2026-12-28): about 600 to 900 lines duplicating part of `Fmq.cc`,
  and a second implementation of the format to keep in step.
  Superseded by the move.
- **didss uses `libs/Fmq` directly:** circular dependency (§2.6).
- **Keep toolsa/fmq and fix its 32-bit fields:** a second 64-bit
  implementation to maintain, beside `Fmq`.

## 12. Implementation (2026-12-29)

Decisions:

- **Q1:** (a). `Fmq::setCreateFormat()` added; `LDATA_FMQ_FORMAT=32`
  makes `LdataInfo` create V32 queues.
- **Q2:** read order confirmed as FMQ, XML, then ASCII. ASCII is now
  neither written nor read (`setUseAscii()` is a no-op), since every
  real-time writer also writes the XML file.
- **Q3:** `fmq_print` ported to `FmqPrint` (`apps/didss`), with
  `-stats` (default) and `-slots`.
- **Q4:** steps 1 to 4 done together on the branch.
- **Q5:** forwarding headers in `libs/Fmq/src/include/Fmq/`.

Also done:

- `Fmq` registration with the DataMapper moved behind a protected
  virtual `_dmapRegLatestInfo()`, a no-op in the base class,
  overridden by `DsFmq` and by `DsFmqServerQueue` in `DsFmqServer`.
- `DsFileDist`'s error queue ported to `Fmq`.
- `ldata.py` reads and writes the XML file.
- When the queue has no new message, the reader reads the XML file if
  it is newer than the last update seen, so updates by writers that
  could not write the queue are not missed.
- Fixes from a review of the V32/V64 handling in `Fmq`: negative slot
  index on an empty queue (heap overflow), `int` byte count in
  `FmqDeviceFile::_write` (writes of 2 GB or more), and reads by the
  object that created the queue failing because its buffer size was
  still 0.

Tested: full CMake build; new and old writers and readers on V32 and
V64 queues; old writer on a V64 queue (§2.5); live polling across the
XML fallback; `ldata.py` round trip; the review fixes on V32 and V64,
compressed and not, under ASAN; DataMapper registration from a local
`DsFmq` (`FmqTest`) and through `DsFmqServer` (`fmqp:` URL), checked
with `PrintDataMap` and the DataMapper log. **Not yet tested:**
`DsFileDist`'s put-thread errors end to end, wrap-around with a small
queue (since done, §14.2), and `setSaveLatestReadInfo` across a
restart (since done, §14.2).

## 13. Issues found in Fmq (review of 2026-12-29; all fixed)

From the review of the V32/V64 handling. The V32/V64 logic itself was
found sound: struct layouts, offsets, swapping, checksums (V32 matches
toolsa exactly) and format tracking. Interleaved toolsa and `Fmq`
writers on one V32 queue, and V64 with wrap, passed with 0 mismatches
under ASAN. The three defects fixed on this branch are listed in §12;
#4 to #9 and the minor items below have all been fixed since.
Line numbers are for `libs/didss/src/Fmq/Fmq.cc` on `ldatainfo-devel`.

| # | Issue | Where | Severity | Suggested fix |
|---|---|---|---|---|
| 4 | **Fixed** (2026-12-29): V32 entries are padded as toolsa did (message padded to 4 bytes, plus 12), matching `fmq.doc`; V64 unchanged. Tested: total stored length for messages of 0, 1, 3, 4, 5 and 38 bytes equals toolsa's; old (toolsa) and new `LdataInfo` writers alternating on a V32 queue, read in full by old and new readers. | `_write_msg` | was: minor | done |
| 5 | **Fixed** (2026-12-29): shared memory now creates segments with the sizes requested by the caller, not sizes left by `check_exists()` from an existing queue; checks a V64 stat segment is large enough before copying the struct; `_open_create` fails if `_prepare_for_writing` does. Tested: a V32 stat segment left with its buf segment removed, then a read-write open: recreated as V64 with the requested sizes, written and read. | `FmqDeviceShmem::_open_create`, `_set_sizes_from_existing_queue`; `Fmq::_open_create` | was: low | done |
| 6 | **Fixed** (2026-12-29): a write to a V32 queue of a message whose uncompressed length exceeds `INT32_MAX` is refused with an error, rather than truncated. (Not tested: needs a 2 GB message.) | `_write_msg` | was: minor | done |
| 7 | **Fixed** (2026-12-29), and wider than the review said: `FmqDeviceFile::update_last_id_read` reopens the stat file by path, so a reader could write into a queue re-created under it, in any layout. The device now locks the file and writes only if its cookie is that of the layout the reader opened; otherwise the read fails, so the reader re-opens. Shared memory checks the cookie too. Writers release the lock while waiting in blocking mode, so this cannot deadlock. Tested: blocking readers on V32 and V64 queues (12 writes through 4 slots, all read), and a queue re-created V64 to V32 under a reader. | `_update_last_id_read`; `FmqDevice*::update_last_id_read` (signature now takes the expected cookie) | was: minor | done |
| 8 | **Fixed** (2026-12-29): a READ_WRITE open of a stat file that is not a queue of either layout (unknown cookie, e.g. zeroed or overwritten, or too short to hold one, e.g. empty) now re-creates the queue with the requested sizes, with a warning, as builds before the 64-bit update effectively did through `_check_and_clear`. Before the fix, `_detect_format` failed and the writer was blocked until the files were removed by hand. Read-only opens still fail and never re-create. Tested with zeroed V32 and V64, random and empty stat files, and with `FmqTest` (`DsFmq`); valid V32 and V64 queues are still appended to. | `_open_rdwr` | was: minor | done |
| 9 | **Fixed** (2026-12-29): `GenericQueue::fireTrigger()` now writes the old 136-byte `trigger_32_t` when the times fit in si32 and `says_who` is under 128 characters, else the 64-bit layout; `nextTrigger()` reads both (with `memcpy` and a terminated name). Before, it always wrote the 528-byte 64-bit layout, which older readers cast to the 136-byte struct without a length check, reading time 0 (1970). | `libs/Fmq/src/GenericQueue/GenericQueue.cc` | was: likely bug, mixed sites | done |

Minor and style, all **fixed** (2026-12-29):

- `FmqPrintStat` (was `print_stat`) showed cookie 88008803 for a V32
  queue; it now prints the cookie stored on disk and the layout.
- `TaStr::AddInt(int)` truncated int64 values in `FmqDeviceFile` and
  `FmqDeviceShmem` error messages; they are now formatted as 64-bit.
- The `DEBUG_PRINT` block in `_write_msg` uses `PRId64` for int64s.
- `_set_sizes_from_existing_queue` copied 128 bytes from a segment
  attached for 56; it now checks the segment holds them (#5).
- `Fmq2Fmq`'s `output_buf_size` is now a TDRP `long` (tested with
  3000000000); `FmqMon`'s byte counters are `int64_t`.
- `_recover`: `slot` was NULL in its first loop, and the search for
  the oldest slot started from ID 0 instead of the youngest ID. Both
  fixed; still unreachable, since `_check_and_recover` is never called.
- Found while testing #7: a blocking-mode reader that opened an empty
  queue printed "Data was skipped even though the fmq is in blocking
  mode" on its first message, as nothing had been read yet. That path
  used to end in the heap overflow fixed in §12. Now suppressed until
  something has been read.

Interop with old builds (behaviour, not defects):

- An old toolsa writer on a V64 queue opens it but every write is
  rejected; no corruption (§2.5). An old toolsa reader reports checksum
  and cookie errors rather than returning wrong data.
- An old C++ `Fmq` writer (pre-64-bit) on a V64 queue: inferred from
  the code, not tested, that its size check fails and `_check_and_clear`
  recreates the queue as V32. New readers then get an error and must
  reopen. `LdataInfo` does: its reader closes on error and reopens on
  the next read, and its writer opens the queue afresh for each write.
  Other writers that never re-init after an error will keep failing
  after a layout change (`Fmq2Fmq` does re-init).

## 14. Starting clean with 64-bit queues: the rm scripts (2026-12-29)

Two scripts in `apps/scripts/src`, installed to `bin`, remove latest
data info files from a data tree. At a real-time site, once every
build reading and writing the tree is new, they let the queues be
recreated in the 64-bit layout: an existing V32 queue otherwise keeps
its layout indefinitely, since `Fmq` appends in the layout it finds.

| Script | Removes | Use |
|---|---|---|
| `rm_ldata_fmq_files` | `_latest_data_info.stat`, `.buf` | while the system runs: writers recreate the queue on their next write (V64, unless `LDATA_FMQ_FORMAT=32`) |
| `rm_latest_data_info_files` | the queue, `.xml`, `.lock`, and the old text file `_latest_data_info` | with the writers stopped: a full clean start, also removing the old text files no longer used |

Usage, both: `[-n] [-a] [-h] [dir ...]`. `-n` lists without removing,
`-a` includes files of all owners, and the default dir is `.`.

### 14.1 Review, and what was changed

- **Both also removed every file named `core`**, undocumented. In a
  data tree that can be a data file, and cleaning core dumps is a
  separate job. Removed from both; noted in the scripts' comments.
- **No directory argument**: they only ran on `.`. Now take any
  number of directories, defaulting to `.`.
- **`-user $USER`**: with `USER` unset (cron, some daemons) `find`
  failed with a missing argument. Now `id -un`. Files of other owners
  are still skipped by default, which hid why some files were left;
  `-a` now removes them where permitted.
- **No dry run**: added `-n`, useful before running on a live tree.
- **Comments**: `rm_latest_data_info_files` said it removed only the
  `.buf` and `.stat` files. Both now say exactly what they remove,
  and when each is safe to run.
- `-exec rm '{}' \;` (one `rm` per file) became `-exec rm -f '{}' +`.
- `rm_latest_data_info_files` removes the `.lock` file: with writers
  running, a writer could take a new lock while another holds the old
  one. Hence "with the writers stopped". `rm_ldata_fmq_files` keeps it.

### 14.2 Running readers when the queue is replaced

Reviewing the clean-start case found two problems in the reader
(`LdataInfo::_readFmq`, `_openReadFmq`), both fixed:

- **Queue replaced between two reads, same sizes**: the reader only
  compared file sizes, so it kept reading the removed files and never
  saw the new queue. Updates still arrived through the XML fallback,
  but without the every-update guarantee, until restart. The reader
  now also compares the device and inode of both files.
- **Duplicate on reopen**: after any reopen (files replaced, resized
  as in a V32 to V64 change, missing for a while, or a read error),
  the update that revealed the change had already been delivered from
  the XML file, and the reopen, seeking to the last entry, delivered
  it again. This was already so on master for the size-change path.
  A reopen after data has been delivered now finds the newest entry
  matching the info last delivered (ignoring `prev_mod_time`, which is
  the reader's own state) and continues after it. If none matches: a
  replaced queue (new inode) holds only entries written since the old
  one was removed, so it is read from the start; the same files (after
  a read error) are read from the end, rather than redeliver entries
  that may be old. `_seekAfterDelivered()`.
- **Duplicate on restart with saved read state** (a regression from the
  XML fallback of §12, found in testing before a real-time run): with
  `setSaveLatestReadInfo`, a restarted reader with nothing new in the
  queue redelivered the last entry from the XML file, because its last
  delivery time was 0. On resume it is now the state file's
  modification time.

Tested with `LdataWriter` and a polling reader: queue replaced
between polls; removed, polled while missing, then recreated (with one
and with two writes before the next poll); replaced, then two writes
before the reopen; V32 replaced by V64; the old-writer XML-only case of
§2.5. Each update is delivered once. Also tested: wrap-around in an
8-slot queue (a reader keeping up gets all 13 entries; one falling
behind gets the newest 8); resume across reader restarts with
`setSaveLatestReadInfo`, including no new data and an XML-only update
while the reader was down; and a zeroed stat file, which the
`LdataInfo` writer recovers from by recreating the queue. **Remaining limit**: if more than one
update is written to the new queue before the reader's next poll, the
reader gets the latest (from the XML file) and skips the earlier ones,
as it would without the queue. Stopping the readers, or running the
script when data is not arriving, avoids it.
