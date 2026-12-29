# LdataInfo: removing toolsa/fmq (plan)

Plan, 2026-12-28. Review of `LdataInfo` (`libs/didss`), the toolsa FMQ
C code (`libs/toolsa/src/fmq`) and the 64-bit `Fmq` library
(`libs/Fmq`, merged into master as `1d67ca095`), with recommendations
for cleaning up `LdataInfo` and removing toolsa/fmq. Decisions for the
user are marked **Decision** and listed in §7.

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

The aim: remove the toolsa FMQ code, which has the 32-bit limits the
`Fmq` library had before the 64-bit work, without making `didss`
depend on `libs/Fmq`; and stop writing the out-of-date ASCII file.

## 2. What the review found

### 2.1 Users of toolsa/fmq

The C API is `FMQ_*` in `toolsa/fmq.h`. Outside `libs/toolsa` and
`deprecated/` (not built) there are three users:

| User | Use | Removal |
|---|---|---|
| `libs/didss` `LdataInfo` | the latest-data-info queue | this plan (§4) |
| `apps/dsserver/src/DsFileDist` | a private error queue between its own threads, in a file in `tmp_dir` (`DsFileDist.cc`: created in the constructor, written by the put threads, read in the main loop) | port to `libs/Fmq`: an app, so no dependency problem (§5) |
| `apps/didss/src/fmq_print` | prints a toolsa queue's stats and slots | retire, or port its ~80 lines to `libs/Fmq` (§5). It cannot read V64 queues |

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

Not used: blocking reads and writes, server mode, heartbeats, typed
reads, precompressed writes, `FMQ_fraction_used`, `FMQ_clear`, the
print functions. Most of toolsa/fmq's 6,400 lines are not needed by
`LdataInfo`.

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
  also overflows in 2038; it goes when the ASCII output goes (§3).

So, for `LdataInfo`, the gain is mainly one FMQ implementation and
file layout in the tree instead of two, and readiness for 2038; there
is no failure today.

### 2.5 The on-disk formats

| | Stat cookie | Read by toolsa | Read by `libs/Fmq` | Written by `libs/Fmq` |
|---|---|---|---|---|
| V32 (toolsa layout) | 88008801 | yes | yes | when appending to an existing V32 queue |
| V64 | 88008803 | no | yes | new queues |

The buf cookie (88008802) and the entry layout (cookie, slot number,
message, pad, ID) are shared; V64 pads entries to 8 bytes, V32 to 4.
`libs/Fmq` detects the layout from the stat cookie when the queue is
opened (`Fmq::_detect_format`).

An old (toolsa) writer that finds a V64 queue: `fmq_open_rdwr` reads
the stat as V32, so its file size check will most likely fail, and
`LdataInfo` then calls `FMQ_open_create`, which recreates the queue as
V32, losing its entries. (Inferred from `fmq_open_rdwr` ->
`fmq_check_file_sizes`; to be confirmed in testing, §6.) New readers
see the size change and reopen.

### 2.6 Dependencies: why not use libs/Fmq

`Fmq` links `dataport didss dsserver rapformats toolsa`
(`libs/Fmq/src/CMakeLists.txt`), and the core class registers with
the DataMapper through `DmapAccess` (`dsserver`, `Fmq.cc`,
`regLatestInfo`). So `didss` -> `Fmq` would be a circular dependency
(`didss` -> `Fmq` -> `didss`), not only a link-order problem.

## 3. Step 1: stop writing the ASCII file

Separate from the queue work, and low risk.

- `_useAscii` false by default for writing. Keep reading the ASCII
  file as the last fallback for a release or two, then drop it.
- The queue message becomes XML only; current readers already decode
  that (§2.2), and so do old releases: the check for XML at the start
  of the message is in the earliest git history of `LdataInfo.cc`
  (2016). (To confirm on the oldest release still in use at sites,
  §6.)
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

## 4. Step 2: a private queue class in didss

Replace toolsa/fmq in `LdataInfo` with a small C++ class, for example
`LdataQueue`, in `libs/didss/src/LdataInfo/` with a private header
(not installed under `include/didss`).

- **Files only** (no shared memory), and only the operations of §2.2:
  create, open for write (create if absent or invalid), open
  read-only, write one message (zlib compressed), read next, seek
  start / last / back / to ID, message ID, close.
- **The `libs/Fmq` file layout and behaviour:** read V32 and V64,
  detected from the stat cookie; append to an existing queue in its
  own layout; create new queues as V64 (but see **Decision Q1**). So
  the two FMQ implementations in the tree agree on the file format,
  and the `libs/Fmq` tools (`FmqMon`, `Fmq2Fmq`) can read the
  latest-data-info queues, which partly replaces `fmq_print`.
- **Source of the logic:** the layout and the buffer management (the
  insert and append free regions, wrap-around, slot reuse, checksums,
  byte swapping) taken from the 64-bit `Fmq.cc`, recently reviewed,
  rather than from the toolsa C.
- **Locking:** unchanged: writers serialized by the `.lock` file in
  `LdataInfo::write()`; readers take no lock, and rely on the
  checksums and IDs, as now.
- **Size:** about 600 to 900 lines, against 6,400 in toolsa/fmq.
- `LdataInfo.hh` no longer includes `toolsa/fmq.h`; the
  `FMQ_handle_t` member becomes a pointer to the private class (or a
  `std::unique_ptr`), so the public header carries no queue details.
  The public methods (`setUseFmq`, `setFmqNSlots`, `writeFmq`,
  `setReadFmqFromStart`, `setSaveLatestReadInfo`) are unchanged.
- The ID stored by `setSaveLatestReadInfo` (`FMQ_id:<n>`) keeps its
  form, so state files written by old readers still work.

## 5. Step 3: remove toolsa/fmq

1. `DsFileDist`: replace the toolsa calls with `Fmq` (create in the
   constructor, open read-write in the put threads, read in the main
   loop); add `Fmq` to its link libraries. The queue is private to
   the process, so its format does not matter.
2. `fmq_print`: retire it (`FmqMon` and the `libs/Fmq` tools cover
   most of it), or port `print_stats.cc` and `print_slots.cc` to
   `Fmq` (**Decision Q3**).
3. Delete `libs/toolsa/src/fmq`, `toolsa/fmq.h` and
   `toolsa/fmq_private.h`, and their entries in the toolsa
   `CMakeLists.txt`. The deprecated apps that include `fmq.h` are not
   built.
4. Release note: toolsa/fmq removed; outside code that used the `FMQ_*`
   C API should move to `libs/Fmq`.

## 6. Tests

- **Interop:**
  - new writer, old (toolsa) reader, on an existing V32 queue;
  - old writer, new reader, V32 and (after Q1) V64;
  - old writer on a V64 queue: confirm the recreation of §2.5;
  - `FmqMon` reading a queue written by `LdataQueue`, V32 and V64.
- **Wrap-around:** a small queue (`LDATA_FMQ_NSLOTS=8`), many writes,
  a reader keeping up and one falling behind by more than the queue.
- **Resume:** `setSaveLatestReadInfo` and seek to ID across a reader
  restart, including a state file written by an old build.
- **IDs:** wrap at 1e9 (a test that starts the queue near the wrap).
- **Concurrency:** a reader polling while a writer writes as fast as
  it can; several writers through the `.lock` file.
- **Fallbacks:** queue removed while a reader runs; queue files
  resized (`LDATA_FMQ_NSLOTS` changed); XML only (`LDATA_FMQ_ACTIVE=
  false`); the missed-update fix of §3.
- **XML-only messages** read by the oldest release still in use.
- The existing `LdataWriter`, `LdataWatcher`, `LdataMultWatcher` and
  `InputWatcher` runs, by hand, as a regression check.

## 7. Decisions for the user

- **Q1. Layout of new queues.** Sites often run builds of different
  ages against the same directories. If a new writer creates a V64
  queue, old readers cannot open it and fall back to the XML file (so
  they lose the see-every-update guarantee), and old writers probably
  recreate it as V32 (§2.5). Options:
  - (a) create V64, as `libs/Fmq` does, with an env var (for example
    `LDATA_FMQ_FORMAT=32`) to create V32 at mixed sites.
    **Recommended**;
  - (b) create V32 for one release, then switch to V64.
- **Q2. ASCII reading:** how long to keep reading the ASCII file
  after it is no longer written (one release, two, or until a
  specific site has moved).
- **Q3. `fmq_print`:** retire it, or port it to `libs/Fmq`.
- **Q4. Order:** step 1 (ASCII) on its own first, as a small change,
  then steps 2 and 3 together. **Recommended.**

## 8. Considered and not recommended

- **didss uses `libs/Fmq` directly:** circular dependency (§2.6).
- **Move the core `Fmq` class below didss** (into toolsa or a new
  library), with the DataMapper registration supplied through a hook
  instead of `DmapAccess`: one FMQ implementation for the whole tree,
  but it moves about 7,000 lines (`Fmq.cc`, the file and shared-memory
  devices), and changes the includes and link lines of every `Fmq`
  user. Not worth it for `LdataInfo` alone; possible later if another
  low-level library needs a queue.
- **Keep toolsa/fmq and fix its 32-bit fields:** a second 64-bit
  implementation to maintain, beside `libs/Fmq`.
