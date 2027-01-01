# SPDB server and network layer review

Companion to [SpdbReview.md](SpdbReview.md) and [SpdbUpgradePlan.md](SpdbUpgradePlan.md).
Branch `spdb-devel`, 2027-01-01. Findings come from reading the code; none were exercised at run time.
All paths below are relative to `codebase/` unless they say otherwise.

The general server-layer findings are already written up in
`docs/servers/ServerLayerReview.md` (S1–S9, section 3) and `ServerUpgradePlan.md`, on
branch `server-devel`. They are not repeated here. Where one of them touches SPDB, this
document cites its ID (for example "see S4") and adds only what is specific to SPDB.

---

## 1. Components in scope

| Component | File(s) | Lines | Role |
|---|---|---|---|
| `DsSpdbMsg` | `libs/Spdb/src/DsSpdb/DsSpdbMsg.cc`, `include/Spdb/DsSpdbMsg.hh` | 1646 | Wire protocol: builds and parses PUT, GET and RETURN messages |
| `DsSpdb` | `libs/Spdb/src/DsSpdb/DsSpdb.cc` | 1808 | Client API (subclass of `Spdb`). Works on local disk or talks to a server. Also holds the server-side `doMsgGet` and `doMsgPut` |
| `DsSpdbThreaded` | `libs/Spdb/src/DsSpdb/DsSpdbThreaded.cc` | 1018 | pthread wrapper around the DsSpdb gets. Only caller is `SpdbQuery` |
| `DsSpdbInput` | `libs/Spdb/src/DsSpdb/DsSpdbInput.cc` | 497 | Time iterator (archive and realtime modes), built on `getInterval(refs only)`, `getTimes` and `_latest_data_info` |
| `DsSymprodServer` | `libs/Spdb/src/DsSymprodServer/DsSymprodServer.cc` | 391 | Base class for all `*2Symprod` translators |
| `DsSpdbServer` (app) | `apps/dsserver/src/DsSpdbServer/DsSpdbServer.cc` | 1348 | The SPDB server. Handles get, failover, search criteria, data-type select, put, and fan-out forwarding |
| `DsSpdbServer.hh` (lib) | `libs/Spdb/src/include/Spdb/DsSpdbServer.hh` | — | **Orphan header.** Nothing implements it and nothing includes it. Its `handleDataCommand(…, int dataSize)` would no longer override the `ssize_t` base method anyway. Delete it. |
| Translators | `apps/dsserver/src/*2Symprod` (21), `apps/hydro/src/BasinGenPt2Symprod` | ~55k | `convertToSymprod()` turns native chunks into Symprod vector graphics |
| Lucid client | `apps/displays/src/Lucid/ProductMgr.cc:80-180` | | Calls `DsSpdb` getValid, getFirstBefore and getInterval, plus compileTimeList, from worker threads |
| Port table | `libs/dsserver/src/include/dsserver/DsLocator.hh:224-283` | | `DsSpdbServer` 5441. Translators 5450–5500 (`spdbp`, translator=true) |

---

## 2. DsSpdbMsg wire format

### 2.1 Framing

Each message is a generic `DsMessage`: a header of 20 `si32`, then part headers, then padded
part bodies. The framing switches to 64-bit part headers once the assembled message is
≥ `SI32_MAX` (`libs/didss/src/DsMessage/DsMessage.cc:342`), so **the framing itself is not
32-bit limited**. The limits come from the SPDB layer above it (section 4).

| Header field | Value |
|---|---|
| `type` | `DS_MESSAGE_TYPE_SPDB = 77000` |
| `subType` | `DS_SPDB_PUT 77200`, `GET 77201`, `PUT_RETURN 77202`, `GET_RETURN 77203` |
| `mode` | put or get mode (below). The reply echoes the request mode. |
| `flags` | 0 = OK, -1 = error. `disassemble` sets `_errorOccurred` if the value is non-zero (`DsSpdbMsg.cc:898`). |
| `category` | `StartPut` / `StartGet` on requests, `EndSeries` on replies. `DsProcessServer` uses `ServerStatus` to pick server commands. |

### 2.2 Parts

| ID | Name | Body | Byte order | Sent in |
|---|---|---|---|---|
| 77500 | `URL_PART` | NUL-terminated URL string | — | PUT, GET (also read by `DsProxyServer::_getUrlStr`, `DsProxyServer.cc:253`) |
| 77501 | `INFO_PART` | `info_t`, 112 bytes: 12×`si32`/`ti32` + `prod_label[64]` | BE on the first 48 bytes | all except the error replies |
| 77502 | `CHUNK_REF_PART` | `chunk_ref_t[n]`, 24 bytes each: `ti32 valid_time, ti32 expire_time, si32 data_type, si32 data_type2, ui32 offset, ui32 len` | BE | PUT, GET_RETURN (data modes) |
| 77503 | `CHUNK_DATA_PART` | concatenated chunk bytes, optionally gzip/bzip2 as one whole buffer | opaque (chunks are BE by convention) | PUT, GET_RETURN (not sent when `get_refs_only`) |
| 77504 | `ERRORSTR_PART` | NUL-terminated string | — | error replies |
| 77505 | `HORIZ_LIMITS_PART` | 6×`fl32`: `min_lat, min_lon, max_lat, max_lon, spare[2]` | BE | GET (optional) |
| 77506 | `VERT_LIMITS_PART` | 4×`fl32`: `min_ht, max_ht, spare[2]` | BE | GET (optional) |
| 77507 | `INFO2_PART` | `info2_t`, 64 bytes: `lead_time_storage, check_write_time_on_get, latest_valid_write_time, data_buf_compression, spare[12]` | BE | PUT, GET, GET_RETURN (data) |
| 77508 | `TIME_LIST_PART` | `si32[n]` valid times | BE | GET_RETURN (TIME_LIST) |
| 77509 | `APP_NAME_PART` | string | — | PUT only (and the generic `assemble()`) |
| 77510 | `AUX_REF_PART` | `aux_ref_t[n]`, 48 bytes each: `ti32 write_time, ui32 compression, ui32 spares[4], char tag[24]` | BE except `tag` | PUT, GET_RETURN |
| 77511 | `AUX_XML_PART` | NUL-terminated XML. The library does not interpret it; only the client and the server agree on its meaning. | — | PUT, GET (optional) |
| DsServerMsg generic | client host / IP / user | strings | — | requests (`addClientHost/Ipaddr/User`) |

Struct definitions: `include/Spdb/DsSpdbMsg.hh:246-282` and `include/Spdb/Spdb_typedefs.hh:136-155`.

Protocol details to note:

* `info_t.data_type` is not used on PUT. The type is carried per chunk in the ref.
* `n_chunks` appears twice: in `info_t` and implicitly as `len/24` of the ref part.
  Nothing checks that the two agree (section 5.1).
* Back-compat was handled by adding parts. `INFO2` and `AUX_REF` were added later, and
  receivers treat them as optional: `_loadChunksFromGet` falls back when the aux count
  does not match (`Spdb.cc:1930-1950`).
* The data-buffer compression state travels in `info2.data_buf_compression`. For a GET it is
  *requested* in the request's INFO2, and it is *applied* and reported in the reply's INFO2.
  `toolsa` adds its own magic header to the compressed bytes.
* Chunk-level (stored) compression is separate. `aux.compression` is set when chunks were
  stored compressed (`setChunkCompressOnPut`). Server-side gets normally decompress stored
  chunks, because `_chunkUncompressOnGet` defaults to true (`Spdb.cc:90`).
* The times in the chunk refs are in **host order once disassembled**, but the chunk *data* is
  never swapped by the library. Every product type is expected to store BE.

### 2.3 PUT modes

| Mode | ID | Server action (`DsSpdb::doMsgPut`, `DsSpdb.cc:406-520`) |
|---|---|---|
| `PUT_MODE_OVER` | 77300 | `Spdb::put`, putModeOver: replace entries with the same valid_time and matching type(s) |
| `PUT_MODE_ADD` | 77301 | putModeAdd: append, duplicates allowed |
| `PUT_MODE_ONCE` | 77302 | putModeOnce: write only if nothing matches already |
| `PUT_MODE_ADD_UNIQUE` | 77298 | putModeAddUnique: add unless an identical entry exists |
| `PUT_MODE_ERASE` | 77299 | `Spdb::erase(dir)` using the refs (valid_time plus types, len 0). Carries `n_chunks` refs and no data. |

PUT also carries `respect_zero_types` and `lead_time_storage` (which controls how
`_latest_data_info` reports gen/forecast time). The reply is `PUT_RETURN`: flags set to 0 or
-1, plus `ERRORSTR`.

### 2.4 GET modes

The request carries INFO + INFO2, and optionally AUX_XML, HORIZ_LIMITS and VERT_LIMITS.
Every data mode also honours `data_type`, `data_type2`, `respect_zero_types`, `get_unique`,
`get_refs_only`, `check_write_time_on_get` and `latest_valid_write_time`, and the compression
request.

| Mode | ID | INFO fields used | Semantics (Spdb core) |
|---|---|---|---|
| `EXACT` | 77303 | request_time | chunks with valid_time == t |
| `CLOSEST` | 77304 | request_time, time_margin | all chunks at the single valid_time nearest t, within ±margin |
| `INTERVAL` | 77305 | start_time, end_time | start ≤ valid_time ≤ end |
| `VALID` | 77306 | request_time | valid_time ≤ t ≤ expire_time. Searches earlier days using `header.earliest_valid` and `max_duration` (`Spdb.cc:1689`) |
| `LATEST` | 77307 | time_margin | interval [latest − margin, latest] |
| `FIRST_BEFORE` | 77308 | request_time, time_margin | all chunks at the last valid_time in [t − margin, t] |
| `FIRST_AFTER` | 77309 | request_time, time_margin | all chunks at the first valid_time in [t, t + margin] |
| `TIMES` ("GET_TIMES") | 77310 | — | The reply INFO holds `start_time` = first, `end_time` = last, and `last_valid_time`. No refs and no data. |
| `TIME_LIST` | 77311 | start_time, end_time, time_margin (= minimum interval) | Reply INFO + `TIME_LIST_PART`. Ignores data_type and get_unique. |

Data-type filter (`Spdb::_acceptRef`, `Spdb.cc:4215-4250`):
* If `respect_zero_types` is set, both types must match exactly.
* Otherwise a type of 0 is a wildcard. `data_type2` is only tested when it is non-zero, and
  only together with `data_type` when both are non-zero.
* `check_write_time_on_get` rejects chunks whose `aux.write_time > latest_valid_write_time`.

Unique (`get_unique`):
* `UniqueLatest` / `UniqueEarliest` keep one chunk per `data_type`.
* Chunks with `data_type == 0` are all kept.

Product ID filter: `Spdb.hh:370-377` documents `setProdId()` as a get filter, but nothing
implements it, and the wire protocol has no field for it. Do not carry it forward.

### 2.5 Transform to Symprod on the server

A translator URL has the form `spdbp:Tstorms2Symprod//host::dir`. `DsLocator` forces server
contact whenever a translator or param file is present (`DsLocator.cc:~262`), so translated
reads never happen locally. `DsSymprodServer::handleDataCommand` (`DsSymprodServer.cc:82-188`)
handles a request as follows:
1. It rejects anything that is not a GET, and calls `setLimitsFromMsg` and `_auxXml = msg.getAuxXml()`.
2. It resolves an optional `_Translator.params` file in the data dir, or an absolute param path
   taken from the URL.
3. `_handleGet` (`:270-357`) runs `DsSpdb::doMsgGet` (the same native read the DsSpdbServer
   uses), then applies the server's own `_unique`. Then, **for every mode except TIMES**, it
   calls `transformData`, which loops over the chunks and calls `convertToSymprod()` (virtual).
4. It replies with `prod_id = SPDB_SYMPROD_ID`, the Symprod label, and the new refs/aux/data
   buffers, compressed as the request asked.

Per-translator behaviour:

| Translator | Overrides | Uses horiz limits | Uses vert limits | Uses aux XML |
|---|---|---|---|---|
| AcTrack2Symprod | `_handleGet`, `_doGet`, `transformData`. Does its own `Spdb::getInterval` over [t − before, t + after], and requires the prod_id to be AC_POSN* | yes | **yes (only one)** | yes |
| Acars2Symprod, Pirep2Symprod | `_setProductId` | yes | no | no |
| GenPt2Symprod | `_handleGet` (daily mode rewrites to INTERVAL from 00Z to `getRefTime()`) | no | no | no |
| IcingAirmet2Symprod, Metar2Symprod, Tstorms2Symprod | `transformData` (Tstorms can split one chunk into one product per storm) | Metar only | no | Metar (filter rules) |
| Ltg2Symprod, SigAirMet2Symprod | — | yes | no | no |
| all others (Bdry, FltPath, GenPoly, GenPtField, HydroStation, Mad, PosnRpt, Rhi, SunCal, TrecGauge, Vergrid, WxHazards, BasinGenPt) | — | no | no | no |

So the bbox and height limits are **hints**. Most translators ignore them, and the plain
`DsSpdbServer` ignores them entirely. `doMsgGet` stores them in `DsSpdb` members that the core
`Spdb` read never consults (`DsSpdb.cc:122-165`).

---

## 3. Server processes

### 3.1 DsSpdbServer request flow (`apps/dsserver/src/DsSpdbServer/DsSpdbServer.cc`)

`DsProcessServer` forks a child for each connection, and each child handles exactly one message
(`libs/dsserver/src/DsServer/DsProcessServer.cc:392-410, 957-1034`). Inside the child:

1. `disassemble(..., delayUncompression=true)` (`:109`). PUT data stays compressed for forwarding.
2. URL check, then `_params = new Params(*_initialParams)`, then `DsLocator.resolveParam`. If
   the param file exists it is loaded and **overrides all server params** (`:134-157`).
3. GET dispatch:
   * `failover_on_read`: try each configured URL, optionally replacing `time_margin`, and
     stop at the first with `n_chunks > 0` (`:361-425`).
   * `use_search_criteria`: append each configured subdir to the URL and set
     `time_margin = minutes × 60` (`:430-494`).
   * otherwise `_handleGetSingle` (`:252-356`): `doMsgGet`, then `_selectGetData`
     (`data_type_select` = ALL / FIRST / LAST / MIN / MAX data_type, `:499-609`), then the
     reply in the requested compression.
4. PUT (`:614-723`):
   * Checks `run_read_only`. Checks `urlIsSecure` when `-secure` is set (S7).
   * With `forward` set, it **replies success first** and then fans out (`:647-681`) to
     `PUT_LOCAL_DIR` (a local `doMsgPut`), `PUT_LOCAL_FILE_MSG` (writes the whole assembled
     message to `localfile_dest_dir/ds_spdbp_<time>_<pid>.msg`, writes `_latest_data_info`,
     and runs `localfile_command` through `safe_system`), or `PUT_TO_SERVER` (fork per
     destination, `DsClient::communicateAutoFwd`).
   * Without `forward`, a local `doMsgPut`.

### 3.2 DsServerMgr and DsLocator for `spdbp`

* `DsLocator::getServerName` (`DsLocator.cc:700-725`):
  * If the URL has a translator, that string is the executable name (S1).
  * Otherwise `spdbp` maps to the first non-translator entry, `DsSpdbServer`.
  * Port = table port + `baseOffset`.
* `DsServerMgr::spawnServer` (`apps/dsserver/src/DsServerMgr/DsServerMgr.cc:550-640`) passes
  `-readOnly` only to `DsSpdbServer`, and only when `-spdbReadOnly` is set. Translators
  hard-code `isSecure=isReadOnly=allowHttp=true` (`DsSymprodServer.cc:67`), but they never
  *check* `_isSecure` (section 5.2, item 6).
* `DsSpdb::_setUrl` (`DsSpdb.cc:1746`) calls `DsLocator.resolve(url, &contactServer, false)`:
  * no protocol, or localhost with no port, translator or param file: **local Spdb I/O**
    (no Symprod, no limits, no server params);
  * otherwise the client contacts the server, and `communicateAutoFwd` handles port 0 via the
    ServerMgr.
* `IcingAirmet2Symprod` is missing from the `DsLocator` table. It cannot be reached by name
  without an explicit port, and its paramdef port (5460) clashes with Tstorms2Symprod (the
  review already notes the clash).
* `DsSpdb::_doRemotePut` resolves the port through `DsSvrMgrSocket::findPortForURL`
  (`DsSpdb.cc:1571-1585`), while the get path uses `communicateAutoFwd`. These are two
  separate port-resolution paths.

---

## 4. 32-bit and 2038 limits specific to SPDB

The review already notes the Y2038 problem with `ti32` times in general. This is the full list
of places for SPDB, with the narrowing sites:

| Item | Type | Where | Effect |
|---|---|---|---|
| `info_t.start_time/end_time/request_time/last_valid_time` | `ti32` | `DsSpdbMsg.hh:250-253` | Setters take `time_t` and narrow silently (`DsSpdbMsg.hh:455-458`). Fails after 2038-01-19. |
| `info2_t.latest_valid_write_time` | plain `si32` | `DsSpdbMsg.hh:268` | same |
| `info_t.time_margin` | `si32` | `:254` | Also carries the `compileTimeList` `size_t min_time_interval` (`DsSpdbMsg.cc:~680`). Fine in range, but narrowed. |
| `chunk_ref_t.valid_time/expire_time` | `ti32` | `Spdb_typedefs.hh:136-137` | On the wire *and* on disk. Products with "far-future" expire times overflow already. |
| `chunk_ref_t.offset/len` | `ui32` | `Spdb_typedefs.hh:140-141` | One reply or put buffer is limited to 4 GiB, and each chunk to 4 GiB. |
| `aux_ref_t.write_time` | `ti32` | `Spdb_typedefs.hh:151` | Write-time filtering breaks after 2038. |
| `TIME_LIST_PART` | `si32[]` | `DsSpdbMsg.cc:703-707` (`times[i] = (int) time_list[i]`), `:960-967` | |
| reply length | `int replyLen = lengthAssembled()` (`ssize_t`) | `DsSpdbServer.cc:339, 410, 479, 661, 706, 955`; `AcTrack2Symprod/Server.cc` `_handleGet` | Truncated above 2 GiB, although the framing supports 64-bit. |
| server data length | `int dataLen += ref.len` | `DsSpdbServer.cc:600-605` (`_selectGetData`) | Overflows to a negative value, which becomes a huge `size_t` in `MemBuf::add`. |
| put data length | `int dataLen` | `Spdb.cc:333-345` (`_addPutChunks`) | Same overflow, and it is reachable from the wire (section 5.1, finding A1). |
| `getChunkDataLen()`, `getNChunks()` | `int` | `DsSpdbMsg.hh:594, 643` | |
| `chunk_t::len`, `_loadChunkData(int chunk_data_len)` | `int` | `Spdb_typedefs.hh:169`, `DsSpdb.cc:1772-1800` | |
| horiz limits | `fl32` | | ≈1.7 m resolution at 180°. Fine. |

A new wire version should use `si64` epoch seconds (or ISO strings in JSON), `ui64`
offsets/lengths, and `size_t` everywhere in the code path. The NetCDF backend should store
times as `int64` "seconds since 1970-01-01" (CF) so it does not reintroduce the limit that the
`.indx` format has.

---

## 5. Bugs, security and thread safety (new findings only)

Severity scale: **H** = memory corruption or RCE reachable from the network, **M** = crash,
DoS or wrong results in normal use, **L** = latent or cosmetic.

### 5.1 Memory safety in the server path

S4 covers *client-side* overreads. The server side is worse, because a single unauthenticated
PUT or GET reaches all of the following:

| # | Sev | Finding | Location |
|---|---|---|---|
| A1 | **H** | **Server PUT trusts `info.n_chunks`, the ref offsets and the lens.** `doMsgPut` passes `n_chunks` from INFO, with the ref and aux pointers, to `_addPutChunks`. That function reads `n_chunks` refs and aux refs with no check against the part lengths, sums `len` into an `int`, and copies `dataLen` bytes from the data part. `Spdb::put` then uses `chunkData + ref->offset` with an unchecked offset. The result is a heap overread on the server, and **the server's heap memory is written into the database**, where a later GET can read it back (an info leak). A negative or overflowed `dataLen` crashes the server. | `DsSpdb.cc:443-462`, `Spdb.cc:322-346`, `Spdb.cc:991` |
| A2 | **H** | **Heap overflow while swapping a forwarded message back to BE.** `DsSpdbMsg::assemble()` copies `_refBuf` and `_auxBuf` (sized from the *wire part lengths*), then swaps `_info.n_chunks` entries in place. If `n_chunks` is larger than the part length, it writes past the buffer. The same pattern exists in `assemblePut` (`:179-182`) and `assembleGetDataSuccessReturn` (`:570-573`). In the server those take counts the server computed itself, but a translator whose `transformData` returns an aux buffer shorter than `n_chunks_out` overflows the same way. | `DsSpdbMsg.cc:800-806`. Reached from `DsSpdbServer.cc:952` and `:1079` (forwarding) |
| A3 | **H** | **Decompression trusts the embedded header.** `uncompressDataBuf` calls `ta_decompress(ptr)` without a length. For "stored-uncompressed" toolsa headers it does `memcpy(decomp, data, hdr.nbytes_uncompressed)` (`libs/toolsa/src/compress/ta_compress.c`, `ta_decompress`), an overread of any size chosen by the client. A large size makes `umalloc` exhaust memory. If INFO2 says "compressed" but there is no data part, it dereferences NULL. This is reachable on PUT (`doMsgPut` → `uncompressDataBuf`, `DsSpdb.cc:439`) and on every client GET reply. | `DsSpdbMsg.cc:1050-1072` |
| A4 | M | Fixed-size `memcpy` of INFO (112), INFO2 (64), HORIZ (24) and VERT (16) bytes with no part-length check. String parts (URL, APP_NAME, ERRORSTR, AUX_XML) and `info_t.prod_label[64]` are assumed to be NUL-terminated. `doMsgPut` binds `const string &prod_label = info.prod_label` (`DsSpdb.cc:447`), which can overread. `aux.tag[24]` is copied with `chunk.tag = aux->tag` (`Spdb.cc:1945`), also an overread. (S4 names the DsSpdbMsg memcpys; the server-side consequences are what is new here.) | `DsSpdbMsg.cc:903-931, 970` |
| A5 | M | `TIME_LIST_PART` is byte-swapped **in place inside the received buffer** (`BE_from_array_32(times, …)` on `part->getBuf()`). A second `disassemble` of the same buffer gives swapped garbage. Use a copy. | `DsSpdbMsg.cc:960-967` |
| A6 | M | `_selectGetData` with `data_type_select` = MIN or MAX reads `chunk_refs_in[0]` even when `n_chunks_in == 0`. The pointer is NULL or stale, so **every empty result crashes the child** and the client sees a comm error instead of "no data". The single-chunk path finds the selected chunk by summing the earlier `len`s instead of using `ref.offset` (this only works if the backend keeps the get buffer contiguous and in ref order; see 6.4). `auxBufOut.add` is called without `free()`. | `DsSpdbServer.cc:530-586` |
| A7 | M | `_logRemoteForwarding` indexes `getChunkRefs()[nchunks-1]`, which is out of bounds when `n_chunks == 0`. | `DsSpdbServer.cc:1328-1330` |
| A8 | M | DsSymprodServer on a **refs-only** GET: `doMsgGet` returns no data (`getChunkData()` is NULL), but `_handleGet` still runs `transformData`, and `convertToSymprod` reads `NULL + offset`, which crashes the child. | `DsSymprodServer.cc:300-330` |
| A9 | L | `Spdb::uncompressGetChunks()` (public, no in-tree callers) `memcpy`s the *uncompressed* bytes over the compressed slot in `_getDataBuf`, a heap overflow, and loops over `_hdr.n_chunks` instead of `_nGetChunks`. Remove it or fix it before anyone calls it. | `Spdb.cc:1966-2047` (`:2015`) |

### 5.2 Security (SPDB-specific beyond S1–S9)

1. **A per-request param override can lead to command execution.** `DsSpdbServer` loads
   any param file the URL names, including absolute paths (`DsLocator.cc` `resolveParam`:
   "Explicit parameter path starts with '/' … use it as is"; `DsSpdbServer.cc:140-157`).
   That param file controls:
   * `forward` and `dest_url_list` (SSRF or data exfiltration to any host);
   * `failover_entries` (read any local SPDB URL);
   * **`localfile_command`**, which runs through `safe_system()` (`:1010-1014`) after a
     PUT with a `localfile` destination.

   Chain: drop a TDRP file (for example with DsFCopyServer, S7), then send one PUT to
   `spdbp::/tmp/x//host::dir`. This is an RCE path that does not go through DsServerMgr.
   Confirmed by reading the code, not at runtime. Fix: reject absolute or `..`
   param specs, and never allow a per-directory override of `forward*`, `localfile_*` or
   `failover_*`.
2. **GETs are never confined.** `urlIsSecure` runs only on PUT (`DsSpdbServer.cc:634`).
   `doMsgGet` passes `url.getFile()` to `RapDataDir.fillPath`, so `..` and absolute dirs
   reach any SPDB DB on the box. Translators set `isSecure=true` but never check it.
3. **Forwarding acknowledges before it writes** (`:647-669`). The client always gets
   success, and errors go only to stderr or `DATA_DISTRIB_LOG_DIR`. Together with the
   DsClient retry-on-failure (review section 3), PUT_MODE_ADD can duplicate entries.
4. `sprintf(cmd, "%s %s", localfile_command, fpath)` into `char[2*MAX_PATH_LEN]`
   (`:1011-1012`) can overflow, though only from the params.
5. `ds_spdbp_<time>_<pid>.msg` (`:973`): two `localfile` destinations in one put, or two puts
   in the same second in no-threads mode, overwrite each other.
6. A Symprod server reply error string includes the full server data path (info leak, low).

### 5.3 Correctness

| # | Sev | Finding | Location |
|---|---|---|---|
| C1 | M | **`assembleGetFirstAfter` never sets `respect_zero_types`.** Every other assembler sets it. Because DsSpdb builds a fresh message, a remote FIRST_AFTER always sends 0, so **remote and local results differ**. | `DsSpdbMsg.cc:461-491` |
| C2 | M | **Symprod servers don't support `TIME_LIST`.** It falls into the `else` branch, so the server runs a data get through `doMsgGet` (which compiled the list and left no chunks), transforms nothing, and returns a data reply with no `TIME_LIST_PART`. The client sees an empty list. Lucid works around this by stripping the translator from the time-list URL (`ProductMgr.cc:84-89`). AcTrack2Symprod also treats TIMES and TIME_LIST as data gets. | `DsSymprodServer.cc:296-332` |
| C3 | M | **Failover and search criteria are broken for TIMES and TIME_LIST.** They stop only on `n_chunks > 0`, which is always 0 in those modes, so every entry is tried and the *last* one's reply is sent. | `DsSpdbServer.cc:394, 463` |
| C4 | M | **`DsSpdbServer` in `no_threads` mode:** `_doPutInChild` skips the `fork` but still runs `_exit(0)` (`:1110-1170`), which kills the server on the first forwarded put. Also, `childPid` stays 0, so `waitpid(0, …)` in `_purgeCompletedPuts` waits on the whole process group. `_params = new Params(...)` leaks on every request (`:134`). | `DsSpdbServer.cc` |
| C5 | M | **Malformed requests get no reply.** An invalid URL or a param-resolve failure makes `handleDataCommand` return 0 without replying (`DsSpdbServer.cc:125-146`, `DsSymprodServer.cc:107-134`), so the client waits for its comm timeout. | |
| C6 | L | `DsSpdbMsg::assemble()` puts `_errorStr` into a second **`URL_PART`** instead of `ERRORSTR_PART`. | `DsSpdbMsg.cc:824-828` |
| C7 | L | `clearData()` does not reset `_info`, `_info2`, the limits flags, `_auxXml` or `_urlStr`. Reusing a `DsSpdbMsg` (the reply in the failover loop; `_readMsg`) carries old fields forward. `setLimitsFromMsg` in DsSymprodServer and AcTrack never clear `_horizLimitsSet`, so in no-threads mode the limits stick across requests. | `DsSpdbMsg.cc:100-109`; `DsSymprodServer.cc:371-390` |
| C8 | L | A remote TIMES reply omits `prod_id` and `prod_label` (`doMsgGet` does not set them, `DsSpdb.cc:1310-1319`), while a local `getTimes` does set them. | |
| C9 | L | Tstorms2Symprod `plot_individual_storms` emits refs with `MEM_zero`ed `valid_time`, `expire_time` and `data_type` (`Tstorms2Symprod/Server.cc:172-181`). Clients that sort or unique by time see epoch 0. `header->n_entries` is not checked against `ref.len` (`:163`). | |
| C10 | L | `_isDebug >= Params::DEBUG_VERBOSE` compares a bool with an enum, so it is always false (`DsSpdbServer.cc:762`). `DsSpdb::_remotePut` checks `_childCount > _maxNChildren`, which is off by one (`DsSpdb.cc:1512`). The "check write time" block is printed twice (`DsSpdbMsg.cc:1187-1196`). | |
| C11 | L | `Spdb::_compileTimeList` tests `i == 0` instead of "first accepted". The minimum interval resets every day, and the function returns an error if no day file exists in the range. | `Spdb.cc:1826-1860` |

### 5.4 Thread safety

The review already says that `DsSpdbThreaded` overrides `_communicateGet`, which is not
virtual. The dead override (`DsSpdbThreaded.cc:606-650`) also falls through to `disassemble`
after a comm error when threads are off, because the `return -1` sits inside
`if (_threadsOn)` (`:629-640`). New findings:

* The mutex is locked with `trylock` in the caller thread (`_prepareThread`, `:510`) and
  unlocked in the worker (`_tidyThread`, `:535`). That is undefined behaviour for a default
  pthread mutex.
* `getThreadDone()` calls `pthread_join` **every time** it is called after completion
  (`:578`), which is a double join. `cancelThread()` cancels or joins a thread that was
  never created, or was already joined (`:592-593`).
* `_threadDone`, `_nbytesDone` and `_nbytesExpected` are plain fields written by one thread
  and read by another, with no atomics.
* Lucid runs a separate `DsSpdb` per worker thread, which is fine for the object. However,
  every instance goes through the shared `DsLocator` singleton and `GetHost`
  (`gethostbyname`, see the review). `DsSpdb::put` with `setPutThreadingOn()` **forks from
  a possibly multithreaded process** (`DsSpdb.cc:1520`). Lucid does not put, but any
  threaded ingest app that uses DsSpdb put threading is exposed.
* `DsSpdbServer` and `DsSymprodServer` keep request state (`_params`, limits, `_auxXml`,
  `_readMsg`) in members. This is safe only because `DsProcessServer` forks per connection.
  Any move to a threaded or HTTP server (the upgrade plan) must make this state per request.

---

## 6. The contract a new backend must preserve

"Unchanged servers and clients" means that `DsSpdb::doMsgGet`, `doMsgPut` and everything
above them keep working. The backend must give the `Spdb` object the following behaviour.

### 6.1 Addressing and layout
* A DB is addressed by **directory** (`url.getFile()`, resolved by `RapDataDir.fillPath`).
  The per-directory extras must stay in place:
  * `_latest_data_info` (and `.xml`), which `DsSpdbInput` realtime mode and Lucid/CIDD
    triggering read;
  * optional `_DsSpdbServer.params` and `_Xxx2Symprod.params` override files.
* One `prod_id` and one `prod_label` per DB, returned in every get reply (AcTrack2Symprod
  rejects any DB whose prod_id is not AC_POSN*; translators switch on it).

### 6.2 Per-chunk metadata (the "ref" and "aux" rows)
| Field | Needed by |
|---|---|
| `valid_time`, `expire_time` | every get mode, VALID across days, time lists, display timing |
| `data_type`, `data_type2` (signed 32-bit; often hashed station IDs or lead times) | filtering, unique, OVER/ONCE matching, lead-time `_latest_data_info` |
| `write_time` | `check_write_time_on_get` (archive replay "as it was known at time T") |
| `compression` (stored) | `setChunkCompressOnPut`, `current_compression` / `stored_compression` in `chunk_t` |
| `tag[24]` | `chunk_t::tag` |
| opaque chunk bytes of any length, in BE, returned byte-identical | all product decoders and translators |

Duplicates at the same valid_time (ADD mode) and several chunks per time (different types)
must both be supported. Ordering within a time must be stable, because unique-latest and
unique-earliest depend on it.

### 6.3 Operations
* Put modes OVER, ADD, ONCE, ADD_UNIQUE and ERASE with the exact matching rules, including
  `respect_zero_types` and the 0-type wildcard.
* Get modes EXACT, CLOSEST, INTERVAL, VALID, LATEST, FIRST_BEFORE, FIRST_AFTER, TIMES and
  TIME_LIST with the semantics in 2.4. Specifically:
  * CLOSEST, FIRST_BEFORE and FIRST_AFTER return **all chunks at the one chosen time**;
  * VALID must find long-lived products written on earlier days (today this uses the
    `earliest_valid` and `max_duration` header fields). A NetCDF design needs an equivalent,
    such as a per-file max-duration attribute or a cross-file index.
* TIMES returns first valid, last valid and `last_valid_time`.
* `get_refs_only` must be cheap: it must not read chunk bodies. `DsSpdbInput` archive mode
  and Lucid availability both rely on it.
* Unique latest/earliest per `data_type`, keeping every type-0 chunk.
* An empty result is **success with 0 chunks**, not an error. Several callers and `DsSpdbServer`
  failover depend on this.
* The `lead_time_storage` flag on put, reflected in `_latest_data_info` gen/forecast time.
* Concurrency: many readers alongside one writer (the server forks readers while ingest writes).
  Today that relies on file locking in `Spdb::_openFiles`; with NetCDF, readers must never see
  a half-written file (write-new-then-rename, or HDF5 SWMR).

### 6.4 In-memory buffer layout after a get
These are implicit contracts of `Spdb::getChunkRefs()`, `getAuxRefs()` and `getChunkData()`
that the servers use directly:
* `refs[i].offset` is an offset into `getChunkData()`; chunks are **contiguous and in ref
  order**, so offset equals the running sum of `len` (`DsSpdbServer.cc:570-573, 600-605`
  depend on this).
* The aux array has the same count as the ref array. `DsSpdbMsg` swaps `n_chunks` aux
  entries without checking (A2).
* After a successful get, `getChunkData()` may be NULL only when `n_chunks == 0` or refs-only.
* Chunk data is returned decompressed by default (`_chunkUncompressOnGet`), with `len`
  updated.

### 6.5 Wire compatibility
Keep the DsSpdbMsg parts, IDs and structs as in 2.2 for v1. **Jazz** implements `spdbp`
LATEST, INTERVAL, CLOSEST, FIRST_BEFORE and VALID, with horizontal limits, INFO2 and AUX_XML,
and gzip only (review 5.3). `DsProxyServer` reads `URL_PART`. Archived
`ds_spdbp_*.msg` files are raw v1 messages. None of this depends on the storage backend,
so the backend swap itself can stay invisible on the wire.

---

## 7. Recommendations (SPDB-specific, sequenced with the plan's phases)

1. **Phase 0 hardening in `DsSpdbMsg::disassemble` (one place fixes most of section 5.1).**
   * Require each fixed struct part to be at least `sizeof`.
   * Require string parts to be NUL-terminated inside the part.
   * Require `ref_len % 24 == 0` and `aux_len % 48 == 0`.
   * Set `n_chunks = ref_len / 24`, or reject a mismatch.
   * Check every `offset + len ≤ data_len` with 64-bit arithmetic.
   * After decompression, check that the size matches what was expected, and cap it at a
     configured maximum.
   * Reject `data_buf_compression != NONE` when there is no data part.
   * Pass a length to a new `ta_decompress_n()`.
2. Fix C1 (a one-line change), A6–A8, C4 and C5. Reject absolute or `..` param specs, and
   forbid overrides of `localfile_*`, `forward*` and `failover*` (5.2 item 1). Apply
   `urlIsSecure` to GETs too.
3. Make translators handle TIME_LIST and TIMES by passing them straight through to the
   native DB (`DsSymprodServer::_handleGet`). Then Lucid's workaround becomes unnecessary and
   any client can ask a translator URL for availability.
4. For the v2 JSON bundle (Plan 4.4), the chunk header should carry:
   * `valid_time` and `expire_time` as int64 or ISO;
   * `write_time`, `data_type`, `data_type2`, `tag`, the stored compression, and 64-bit
     `offset` and `len`.

   The request should carry:
   * mode, times, margin, types, `respect_zero_types`, unique, `refs_only`,
     `write_time_cutoff`, compression (gzip/zstd), bbox, height limits, `aux_xml`;
   * optionally a prod_id filter (which would finally implement what `Spdb.hh:370` claims).

   Return an explicit `n_chunks`, and fail on any inconsistency.
5. Backend abstraction: put a storage interface under `Spdb` that provides:
   * `open(dir)`, `listTimes(range)`;
   * `readRefs(range | exact | closest…)` and `readChunks(refs)`;
   * `write(chunks, mode)`, `erase(refs)`;
   * `firstLastLastValid()`.

   Keep `Spdb` as the single place that implements the mode, type-filter and unique
   semantics, so that `.indx/.data` and NetCDF return identical answers. Add a golden test
   that runs every mode × type-filter × unique combination against both backends, and through
   `DsSpdbServer` and a translator, before the switch.
6. Replace `DsSpdbThreaded`'s own mutex and thread handling with `std::thread`/`std::future`
   plus an atomic progress counter, or drop it. `SpdbQuery` is its only user.
