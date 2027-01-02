# LROSE server layer – code review findings

Date: 2027-01-01. Branch: `server-devel`.

This is the factual basis for [ServerUpgradePlan.md](ServerUpgradePlan.md).
It summarizes a read-only review of:

* `libs/toolsa/src/sockutil` – sockets, framing, HTTP wrapper
* `libs/didss` – DsMessage, DsURL, LdataInfo, RapDataDir (and the Fmq base
  classes on `ldatainfo-devel`; on `server-devel` they are still in `libs/Fmq`
  until that branch is merged)
* `libs/dsserver` – DsClient, DsLocator, DsProcessServer, DsServerMsg, DsLdataInfo,
  DsFileCopy, DmapAccess
* `libs/dsdata` – DsTrigger family
* `libs/Mdv`, `libs/Spdb`, `libs/Fmq` – DsMdvx, DsSpdb, DsFmq clients and messages
* `libs/Radx` – RadxMsg, RadxFile (currently file based only)
* `apps/dsserver` – DsMdvServer, DsSpdbServer, DsFmqServer, DsFCopyServer,
  DsLdataServer, DsTitanServer, DsServerMgr, DataMapper, DsProxyServer,
  DsFileDist, the `*2Symprod` servers
* Display clients: HawkEye, Lucid (lrose-core), Jazz (lrose-jazz, Java).
  CIDD is end-of-life and no longer compiles; it is used only as a source of use cases.

Line numbers are indicative only. Some areas were reviewed on the
`ldatainfo-devel` tree, where the Fmq base classes have moved to `libs/didss`.

---

## 1. Architecture as it stands

```
 client app                                    server host
 ----------                                    -----------
 DsMdvx / DsSpdb / DsTitan / DsFileCopy
        |  DsLocator.resolve(url)  -- local host, no port? --> direct disk I/O
        v
 DsClient::communicateAutoFwd
        |  (on failure) DsSvrMgrSocket -> DsServerMgr:5435 -> fork/exec server
        v
 toolsa Socket  ---- TCP [cookie|id|len|seq][DsMessage] ---->  DsProcessServer
        |                                                       fork per connection
        +-- optional HTTP/1.0 POST wrapper                      one request / connection
            (tunnel_url / proxy_url / use_http)                 handleDataCommand()

 DsFmq, DsLdataInfo  -> raw ThreadSocket, persistent stateful connection
 DmapAccess          -> DataMapper:5434, a new connection for each registration
```

### 1.1 URLs and ports

* The URL form is `<proto>p:<translator>:<paramfile>//<host>:<port>:<dir>?args`,
  for example `mdvp:://radarhost::mdv/radar`.
* The base port is 5430. `DS_BASE_PORT` shifts all ports.

| Port | Server |
|---|---|
| 5433 | procmap (toolsa PMU; `PROCMAP_PORT` overrides) |
| 5434 | DataMapper |
| 5435 | DsServerMgr |
| 5440 | DsMdvServer |
| 5441 | DsSpdbServer |
| 5442 | DsProxyServer |
| 5443 | DsFmqServer |
| 5445 | DsFCopyServer |
| 5446 | DsTitanServer |
| 5447 | DsLdataServer |
| 5450 and up | `*2Symprod` translators |

* **Local or remote** (`DsLocator::resolve`):

  | URL | Behaviour |
  |---|---|
  | Port unspecified, local host, no translator or param file | Local disk I/O |
  | Port 0 | Always goes through DsServerMgr |
  | Port `default` | Uses the default port and skips the manager |
  | Explicit port | Connects directly |
  | Empty host | Looked up in DataMapper |

* **procmap** is not a Ds server, but it is a network service on the same
  port range. It runs on every host, and every LROSE app registers with the
  procmap on its own host through toolsa PMU; it is the basis of the
  reliability layer (auto-restart). Its status can be queried from any host,
  so a whole system can be monitored from one point, but registrations
  should come only from local processes; see S10.
* Because of this logic, **the same client API works locally and remotely**.
  That is the most valuable property to keep.

### 1.2 Framing and the message container

* **Socket frame:** an 8-byte magic cookie, then id/len/seq.
  * The 32-bit form uses cookie `0xf0f0f0f0`.
  * The 64-bit form uses cookie `0xf6f6f6f6` and applies when len ≥ INT_MAX.
  * The frame is big-endian.
* **DsMessage** is big-endian:
  * A 64-byte `DsMsgHdr_t`: type, subType, mode, flags, versions, serial,
    category, error, nParts, partsAre64Bit.
  * Part headers of 24 bytes, or 48 bytes for 64-bit messages.
  * Part data padded to 8 bytes.
* **Version fields exist but are never read.** The protocol has evolved by
  adding new part IDs and sending both old and new layouts. For example, Mdvx
  sends 32-bit and 64-bit header parts side by side, and Fmq tells its 32-bit
  and 64-bit info apart by part length.
* **Compression is per payload:** Mdv field compression, Spdb data-buffer
  gzip/bzip2, Fmq per-message `ta_compress`.
* **Whole messages are built in memory.** This means about three copies of the
  payload, and there is no streaming.

### 1.3 Protocols in use

| Class | Requests | Parameter encoding | Payload |
|---|---|---|---|
| DsMdvxMsg | READ_ALL_HDRS, READ_VOLUME, READ_VSECTION, WRITE_TO_DIR/PATH, COMPILE_TIME_LIST, COMPILE_TIME_HEIGHT | ~30 packed BE structs (32+64 dual), some XML | MDV headers + per-field (compressed) volumes; single MDV buffer; whole NetCDF file; XML |
| DsSpdbMsg | PUT (5 modes), GET (9 modes) | BE structs (`ti32` times), aux XML | chunk_ref/aux_ref arrays + one chunk buffer (opt. gzip/bzip2) |
| DsFmqMsg | INIT, SET_*, SEEK, READ, WRITE, CLOSE – stateful session | BE structs, 32/64 by length | batched slots, per-message compression |
| DsLdataMsg | OPEN, SET_* ×8, READ, WRITE, CLOSE | **XML** (already text) | ldata XML |
| DsFileCopyMsg | ENQUIRE_FOR_PUT, PUT_AFTER_ENQUIRE, PUT_FORCED | BE struct (`si32` size), ldata XML | whole file |
| DsTitanMsg | READ_REQUEST | BE struct | storm/track params, complex tracks, entries |
| DmapMessage | REG_*, REQ_*, DELETE | fixed `DMAP_info_t` | info arrays |
| DsServerMsg | IS_ALIVE, GET_NUM_CLIENTS, SHUTDOWN | – | – |

DsLdataMsg already uses XML for every parameter, and DsMdvxMsg and DsSpdbMsg
already carry XML parts. These show that text-encoded requests can work
alongside binary payloads.

**Dead protocol code.** Nothing calls the DsMdvx subtypes READ_NCF, READ_RADX,
CONVERT_NCF_TO_MDV or CONSTRAIN_NCF, and no server handles them.
DsLdataServerMsg overlaps DsLdataMsg's ID range and is used only by
DsProxyServer.

### 1.4 Server processes

* **DsProcessServer** forks one child per connection, and each child handles one
  request. The listening socket is bound to `INADDR_ANY` with a backlog of 5. The
  server exits after `qmax` seconds idle, and `max_clients` limits the number of
  children.
* **DsThreadedServer** (DsServerMgr, DataMapper) creates one pthread per connection.
* **DsServerMgr** starts servers on demand. It pings the server and, if there is
  no answer, runs `system("snuff ...")` and then fork+`execvp`.
* **DsFmqServer and DsLdataServer** keep state for each connection or client.
* **Symprod servers** (`DsSymprodServer`) perform a DsSpdb get locally, then
  call `convertToSymprod()` on each chunk. The conversion to display graphics
  happens on the server.
* **DsMdvServer** holds the most logic (~3,400 lines): vertical sections
  (including sections from RHI data), time-height, composites, derived fields,
  climatology, decimation, auto-remap, failover URLs, and server-side overrides
  taken from per-directory parameter files.
* **DsMdvServer already serves polar data, with losses.** `Mdvx::readVolume`
  recognizes CfRadial and other Radx files by name and converts them into MDV
  polar grids. This remaps gate geometry and drops per-ray metadata.

### 1.5 Real-time triggering

* **Everything polls.**
  * `LdataInfo::readBlocking` sleeps between reads.
  * `DsLdataInfo::readBlocking` does a full TCP round trip for every poll.
  * Remote `DsFmq::readMsgBlocking` polls every 500 ms.
  * DsInputPath scans the directory every 5 s, or uses inotify.
* **The FMQ inside LdataInfo** lets readers see every update in order. That
  ordering is what a remote notification channel must keep.
* **DataMapper is informational only.** It is used for monitoring and for host
  lookup, and no trigger depends on it.

### 1.6 File distribution

DsFileDist pushes files to DsFCopyServer:

* It watches directories, fans out to many hosts, and applies an overwrite rule
  based on file age.
* The server writes a temporary file and renames it into place.
* The server then regenerates `_latest_data_info`, so triggers fire on the
  receiving host.

A replacement must keep the atomic rename and the regeneration of
latest-data-info.

---

## 2. Security findings

**There is no authentication, authorization or encryption in any part of the
layer.** The client sends its user, host and IP, and the server takes them on
trust.

| # | Finding | Where | Status |
|---|---|---|---|
| S1 | **Remote command execution via DsServerMgr.** The URL translator string is used verbatim as the executable name (`DsLocator::getServerName`), passed to `system("snuff \"" + name + " ...\"")`, then to `execvp(name)`. No check is made against the server table; an unknown name just gets port -1. The stock client library refuses unknown translators, but a hand-made client sending the request straight to port 5435 is not stopped. Shell command substitution in the translator (`$(...)`) runs as the DsServerMgr user, and names in the table such as `procmap` are started on request. | `libs/dsserver/src/DsLocator/DsLocator.cc` `getServerName`; `apps/dsserver/src/DsServerMgr/DsServerMgr.cc` `spawnServer` | **Confirmed at runtime** (2027-01-01, a crafted URL ran `touch` on the manager's host); **fixed** on `server-devel` (plan phase 0) |
| S2 | **Message lengths taken from the wire are trusted.** `Socket::readMessage` does `new ui08[len]` with no upper limit; a 64-bit header can request about 2^62 bytes. `stripHttpHeader` is unbounded. | `toolsa/sockutil/Socket.cc` | From code |
| S3 | **Part bounds are checked only when `msg_len` is passed.** DsMessage part offsets and lengths are not checked against the buffer by default. | `didss/DsMsgPart.cc` | From code |
| S4 | **Client-side overreads** from counts and offsets on the wire: DsSpdb `n_chunks` and chunk `offset`; DsFmq `msgLen` against the data part; unchecked `memcpy` of fixed structs in DsSpdbMsg; string parts assumed to be NUL-terminated. | `DsSpdb.cc`, `Spdb.cc`, `DsFmq.cc`, `DsSpdbMsg.cc` | From code |
| S5 | **RadxMsg deserialization is not hardened.** It reads part offsets and lengths with no bounds check; `clearParts` uses `delete[]` on memory from `new`; `_copy` is broken; RadxField `dataType` and `byteWidth` can disagree (an 8× overread); a zero-length XML part causes `xml[-1]`; assemble pads by reading past the buffer. Some of these can be reached by any FMQ producer. | `libs/Radx/src/Radx/RadxMsg.cc`, `RadxField.cc`, `RadxRay.cc` | From code |
| S6 | **DsLdataServer ignores `-secure` and `run_read_only`.** A remote client can write `_latest_data_info` to any path, and the server creates the directories. | `apps/dsserver/src/DsLdataServer` | From code |
| S7 | **"Secure" mode only confines paths.** It rejects absolute paths and `..`, and is applied only in the Mdv, Spdb, Fmq and FCopy servers. It does not cover absolute param-file paths from the client, and it is off by default. Without it, DsFCopyServer writes to absolute paths. | `DsServerMsg::urlIsSecure` | From code |
| S8 | **Resource exhaustion.** The timeout applies to each read chunk, not the whole request, so a slow client can hold a connection open. `select()` with `FD_SET` is undefined for fd ≥ 1024. Neither server model handles slow or malicious clients. | sockutil | From code |
| S9 | **Information leak.** The HTTP `Referer` header carries `$USER@hostname`. | `DsURL.cc` | From code |
| S10 | **procmap and DataMapper accept registrations from any host.** Both are local services: processes register with the procmap and DataMapper on their own host. But both accept registration (and unregistration, deletion) messages from any host that can reach ports 5433 and 5434, so a remote host could register, unregister or delete entries. Their status queries are meant to be open, so that a whole system can be monitored from one host. | `apps/procmap/src/procmap/Procmap.cc`, `apps/dsserver/src/DataMapper/DmapServer.cc` | From code; **fixed** on `server-devel`: local registration, open requests for status (plan phase 0, Q13, Q18) |
| S11 | **Predictable temporary files in `/tmp`.** To convert MDV to and from a NetCDF buffer, Mdvx writes `/tmp/Mdvx_writeToNcfBuf_<time>_<pid>.nc` and `/tmp/Mdvx_readFromNcfBuf_<time>_<pid>.nc`. The names are predictable and `/tmp` is shared, so another local user can plant a symlink under that name and the process (a server, or any client) then overwrites the file it points to, with its own permissions. | `libs/Mdv/src/Mdvx/Mdvx_ncf.cc` (around lines 764 and 894) | From code |

**Privilege.** Since `f5cb53374` (also on master as `5c309ea67`), every server
built on `DsProcessServer` (and so `DsThreadedServer`) or `ProcessServer` calls
`uprivilege_require_unprivileged()` (toolsa `umisc/uprivilege.cc`) in its
constructor. The server exits if any real, effective or saved uid or gid is 0,
if it is setuid or setgid, or (Linux) if `CapEff` or `CapPrm` is non-zero. On
Linux it then sets `PR_SET_NO_NEW_PRIVS`. There is no override.

This covers the `apps/dsserver` servers and two radar apps built on
`ProcessServer`: `HsrlSim` and `TsFmq2Tcp`. Apps that open their own listening
sockets are **not** covered: `ChillSdbServer`, `GtsSockIngest`, `RdasSim`,
`SpolS2DAngles`, the server modes of `TsPrint` and `IpsTsPrint`, and `procmap`.

## 3. Correctness bugs and dated code (not security)

* **DsFmq** calls through a NULL `_socket` after any comm error. The reconnect
  function `_checkClientSocket` is never called. There is no comm timeout
  (wait is -1), and no HTTP forwarding.
* **DsMdvxThreaded and DsSpdbThreaded** override communicate functions that
  are non-virtual in the base classes, so the overrides are never reached.
  Progress stays at 0, and `cancelThread` blocks until the request finishes.
* **DsSpdb "threaded put"** is actually `fork`. Errors from the child process go
  only to stderr.
* **DsClient retries once after any failure**, including a timeout after the
  write succeeded. This can send a non-idempotent PUT twice.
* **HTTP wrapper problems:**
  * `Content-length` is always `len+20`, which is wrong for 64-bit frames.
  * The server reply has no Content-Length.
  * `HttpSocket` accepts only the 32-bit cookie.
  * A 404 is detected by a substring match.
  * The DsServerTunnel (mod_perl) is not in the tree.
* **DsLdataInfo:**
  * `readForced` drops `update_prev_mod_time` on the local path.
  * `setNoRegIfLatestTimeInPast` also skips the local file write.
  * The DataMapper throttle never takes effect, because a new DmapAccess is
    created for every write.
  * A remote trigger returns a path that only exists on the server.
* **RapDataDir::fillPath** throws if `DATA_DIR` is set but empty.
* **IPv4 only:** `gethostbyname` is not thread-safe.
* **SIGPIPE** is not ignored in client libraries, and `MSG_NOSIGNAL` is not used.
* **DsServerMgr** calls `fork()` and `system()` from a multithreaded process.
* **RadxMsg:**
  * `msgLen` is never set.
  * There is no version field.
  * Deserializing a volume is O(nRays²).
* **32-bit limits in the wire formats:**
  * `ti32` times (Y2038) in Spdb info, chunk refs and aux refs, Spdb and Mdv
    time lists, and the Mdv latest-valid-mod-time.
  * Spdb chunk offset/len are `ui32`, and `getChunkDataLen()` returns int.
  * `Mdvx::setNcfBuffer(..., int)`.
  * FileCopy `size` and FileIo offsets are `si32`.
* **Apparently dead code:**
  * DsServer (compiled, but has no subclasses).
  * DsAccess/IPAddress, AcarsDataPoint.
  * Several DsTrigger subclasses with no users.
  * The DsMdvx NCF/RADX message subtypes.
  * DsLdataServerMsg.
  * Many entries in the DsLocator table have no app in the tree.
  * IcingAirmet2Symprod's default port clashes with Tstorms2Symprod's.

## 4. Radx today

* **RadxFile is local-path only.** It has no URL, HTTP or object-store access.
* **RadxMsg** (2017) is a self-contained header + part container with 64-bit
  offsets.
  * The writer uses its native byte order; a cookie tells the reader whether to swap.
  * Each object serializes as XML metadata, a fixed binary numbers struct, and
    binary data, with nested RadxMsg for child objects.
  * It has no version, compression or checksum.
  * It is used only as an FMQ payload: Ts2Moments (default), HcrTs2Moments,
    Radx2Fmq, the Hcr combine apps, and Iq2Dsr (optional).
  * IwrfMomReader accepts both RadxMsg and DsRadarMsg, so RadxMsg over FMQ is
    taking over from DsRadarMsg.
* **RadxFile's read controls map almost one-to-one onto a request schema.**
  The controls are: fields, fixed-angle and sweep-number limits, max range,
  interval/first/last/closest modes, aggregate/preserve sweeps, metadata-only
  and times-only. Together with RadxTimeList, they cover what a remote polar
  service needs.

## 5. Display clients

### 5.1 HawkEye (polar radar)

**Data sources:**
* **Real-time rays** come from `IwrfMomReaderFmq`, which accepts both
  DsRadarMsg and RadxMsg, or from `IwrfMomReaderTcp`, which reads a raw IWRF
  stream. The FMQ can be remote (`fmqp://`). In that case DsFmq polls every
  500 ms, with one request/reply per batch.
* **Archive PPI/RHI, BSCAN and the spreadsheet** use `RadxTimeList` and
  `RadxFile`, and work on **local directories only**.

**How it reads:**
* **Archive reads block the GUI thread**, with no timeout and no way to cancel.
* **PPI/RHI reads the whole volume** (all sweeps, rays and gates for every
  display field) and then plots one sweep. A NEXRAD-sized volume with 8 fields
  is about 300 MB.
* **BSCAN reads a ray-time interval with dwell averaging inside `RadxFile`.**
  That averaging is already a natural operation for the server to do.
* **FMQ reconnect has no backoff.**

**HawkEye has no MDV, Spdb, Symprod or TITAN input.**

### 5.2 Lucid (grids, products, TITAN)

**Grids:**
* **One `MdvReader` per field**, each using `DsMdvx::readVolume` with one
  plane (or a server-side composite) per request.
* **Vertical sections** use `DsMdvx::readVsection` and are computed on the server.
* **Winds, terrain, basemap and images** are also MDV.
* **Polar CfRadial data** arrives through the lossy `_readRadx` conversion to
  MDV, which regularizes the ray angles (azimuth for PPIs, elevation for RHIs)
  and drops per-ray metadata. Native Radx support is planned (plan Q14).

**Products, TITAN and static files:**
* **Symprod** uses `DsSpdb` with `getInterval`, `getFirstBefore`, `getValid` and
  `compileTimeList`, and a server-side translator such as `spdbp:Rhi2Symprod`.
* **TITAN** reads titan_dp NetCDF storm and track files directly, **local only**.
  It does not use DsTitan or Spdb.
* **Maps and color scales** are fetched over plain HTTP with `HTTPgetURL`. HTTPS
  works only when `use_curl_for_downloads` is set.

**Threading:**
* **One QThread per request.** Stale results are dropped by generation number,
  but there is no real cancellation.
* **Reads run one at a time.** The global `netcdfLibraryMutex` (NetcdfLock) is
  held for the **whole** `DsMdvx` call, network I/O included. The same lock is
  taken by TITAN reads. One slow server therefore stalls every other read. The
  lock is only needed around local NetCDF decoding.

**Requests and timeouts:**
* **Defaults request the full horizontal domain at full resolution,
  uncompressed.** Clip-to-zoom, decimation and compression are all off by default.
* **Updates are polled.** An unconditional reload runs every `update_interval`
  (120 s). There is no latest-data notification.
* **Movie caches are built one frame at a time**, so build time is
  N × (RTT + transfer).
* **`data_timeout_secs` does not apply to DsMdvx or DsSpdb.** They use the
  DsClient default of 30 s.
* **Stale tunnel defaults.** The `http_tunnel_url` and `http_proxy_url`
  defaults in `paramdef.Lucid` still point at rap.ucar.edu and webcache.ucar.edu,
  which are almost certainly gone.

### 5.3 Jazz (Java)

Jazz lives in the `lrose-jazz` repository. Its last commit was in 2022, a sync
from RAL CVS. **Jazz is still deployed**, and newer code exists in RAL CVS; it
will be imported into `lrose-jazz` as a separate task. This section reflects
the 2022 sync and must be re-checked after the import. Its project configs date from field campaigns between 2008 and
2019. It is deployed as a standalone jar with the Getdown auto-updater; earlier
versions used Java Web Start.

**It has its own Java implementation of the protocol**, in about 150 files:

| Package | What it holds |
|---|---|
| `didss/` | DsMessage, DsMsgPart, DsUrl |
| `dsserver/` | DsServerMsg, Communicator, DsLocator, ServerMgr, Ldata and FileIo messages |
| `mdv/exts/msg/` | the MDV messages |
| `spdb/msg/` | the Spdb messages |

**All traffic goes through one method, `Communicator._sendRequestMsg`.** The
display code only sees typed request and reply objects.

What Jazz uses:
* **mdvp:**
  * READ_VOLUME
  * READ_VSECTION, which is also used for Skew-T soundings
  * COMPILE_TIME_LIST
  * READ_ALL_HDRS
  * COMPILE_TIME_HEIGHT, for time-height and time plots, with single-buffer
    replies
  * a conditional "send only if newer" read, using latest-valid-mod-time
* **Sent in both 32-bit and 64-bit layouts:** the FileSearch, Remap and
  TimeListOptions parts. Replies may use either 32-bit or 64-bit MDV headers.
* **Never requested:** the XML and NetCDF read formats.
* **spdbp:** LATEST, INTERVAL, CLOSEST, FIRST_BEFORE and VALID, with horizontal
  limits, INFO2 and AUX_XML. Used by the Symprod translators (Tstorms, GenPoly,
  Vergrid, Rhi, Metar, Ltg, GenPt, AcTrack) and by native METAR/TAF/PIREP
  decoders.
* **DsServerMgr lookups (port 0):** still relied on for Symprod.
* **ldatap:** writes only, from image-generator mode.

**Transport options:**
* raw TCP;
* a tunnel POST through `java.net.URLConnection`, where the backend host:port
  travels in the **User-Agent** header. This would work over HTTPS if
  `tunnel_url` were an `https://` URL;
* `use_http`, where the `http://` scheme is hard-coded (`DsUrl.java:361`);
* `proxy_url`, which throws `UnsupportedOperationException`.

**Changes that would break Jazz:**
* a larger DsMsg header, or moved header fields;
* 64-bit part headers (`partsAre64Bit` is read as a spare; only reached with
  messages over 2 GB);
* dropping the `_64` MDV parts;
* **bzip2** compression in MDV fields or Spdb replies (Jazz decodes only
  NONE/GZIP/GZIP_VOL/ZLIB/RLE);
* removing DsServerMgr or the tunnel while configs still use port 0 or
  `tunnel_url`.

**Changes Jazz tolerates:** the socket cookie values, which it does not check.

**Jazz bugs:**
* `CHUNK_HEADER_FILE_PART_64` has the same ID as the 32-bit part.
* `CLIMO_DATA_RANGE_PART_64` has the same ID as `FILE_SEARCH_PART_64`.
* The tunnel and HTTP paths pass the connect and read timeouts in swapped
  order.

**Configs** (19 in `lrose-displays/jazz`) contain 1341 `mdvp:` and 238 `spdbp:`
layer URLs. Many `mdvp` URLs point at CfRadial directories, which means the
server converts polar data to MDV.

### 5.4 CIDD (end of life – use cases only)

CIDD no longer compiles. Its source is in `deprecated/apps/cidd/src/CIDD` in
lrose-core, and its params are in `lrose-displays`. It is reviewed only for
its use cases, which are:
* plan-view grids:
  * closest, first-before/after and specified-forecast reads;
  * a single vlevel, a vlevel range, or a composite;
  * horizontal limits with global wrap;
  * decimation to screen size;
  * optional compression;
* vertical sections along waypoints, route winds (u/v, turbulence, icing
  along a route), and RHI;
* time lists in valid, gen and lead modes, and climatology movies;
* wind vectors;
* terrain and land use for cross-section profiles;
* Symprod products (AcTrack, Ltg, Metar, Rhi, Tstorms), using interval, valid
  and first-before reads with a data_type filter and horizontal limits;
* maps and color scales over HTTP;
* remote UI commands over an FMQ, and image outputs with DsLdataInfo.

These are merged into the use-case table in the plan, section 2.
