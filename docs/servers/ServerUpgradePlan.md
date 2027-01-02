# LROSE server layer upgrade – plan

Status: **DRAFT for iteration.** Date: 2027-01-01. Branch: `server-devel`.

The findings behind this plan are in [ServerLayerReview.md](ServerLayerReview.md).
Section numbers such as "S1" refer to the security table in that document.

---

## 1. Goals and non-goals

### Goals

1. **Secure transport.**
   * HTTPS with real authentication and authorization.
   * Fix the critical findings (S1–S9) in the legacy code now, whatever the
     new design turns out to be.
2. **Self-describing requests and metadata.**
   * Requests and metadata in a text encoding (JSON is proposed) that can be
     logged, versioned and validated, instead of packed big-endian structs.
   * Remove the 32-bit time and size limits **on the wire**. The storage
     formats are a non-goal, so limits stored on disk remain: for example the
     Spdb index keeps `ti32` times (Y2038) and `ui32` chunk offsets and
     lengths. The v2 API uses 64-bit values, so only the storage layer has
     to change later.
3. **A deliberate payload design.**
   * Efficient binary payloads, with streaming for large responses.
   * NetCDF (CF, CfRadial/FM301) where an interchange format helps.
4. **The client APIs stay the same.** Applications keep their current calls:
   * `DsMdvx`, `DsSpdb`, `DsFmq`, `DsLdataInfo`, `DsFileCopy`, `DsTitan`
   * the `DsTrigger` family
   * the existing URL strings in parameter files
   The transport changes underneath them.
5. **Radx access over the network.** Today Radx is file-based only. The new
   layer should support remote polar data: volume inventory, subsetting and
   streaming of rays.
6. **Serve the displays well.** HawkEye, Lucid and Jazz are the main clients.
   Use the CIDD use-case catalog in section 2 as a checklist.
7. **Unprivileged execution, enforced.** No LROSE server is meant to run with
   privilege. Every server built on the dsserver base classes refuses to start
   if it is root, setuid/setgid, or holds any Linux capability. **Done** for
   those servers; see section 6. Apps that open their own listening sockets
   are not yet covered (review section 2).
8. **Simpler operations.**
   * Standard process supervision (systemd or containers) and standard
     reverse proxies, instead of DsServerMgr spawning servers on demand.
   * Standard logging and health checks.

### Non-goals (for now)

* Rewriting the server-side compute logic of DsMdvServer: vertical sections,
  remap, composites, derived fields and climatology. That logic is reused as it
  is.
* Replacing MDV, Spdb or FMQ as storage formats.
* A browser display. The design should not rule one out, though: JSON metadata
  plus documented binary payloads make a JavaScript client feasible.
* Changing CIDD, which is end of life.

---

## 2. Use cases the new layer must cover

| # | Use case | Today | Used by |
|---|---|---|---|
| U1 | Time list for a grid data set (valid / gen / forecast; interval, first-before/after, closest) | DsMdvx COMPILE_TIME_LIST | Lucid, Jazz, CIDD |
| U2 | Read one plane or a composite of one or more fields, with horizontal limits, decimation, remap and encoding/compression | DsMdvx READ_VOLUME | Lucid, Jazz, CIDD |
| U3 | Read a full volume | DsMdvx READ_VOLUME | apps, TitanDP, Jazz |
| U4 | Vertical section along waypoints, including RHI-derived sections | DsMdvx READ_VSECTION | Lucid, Jazz, CIDD |
| U5 | Time-height profile | COMPILE_TIME_HEIGHT | Jazz, CIDD |
| U6 | Read headers only | READ_ALL_HDRS | apps, Jazz |
| U7 | Write grids remotely, with optional forward-on-write | WRITE_TO_DIR/PATH | ingest, RT systems |
| U8 | Get Spdb chunks (9 modes), with data type, unique, bbox and vertical limits | DsSpdb GET | Lucid, Jazz, apps |
| U9 | Get Spdb as rendered Symprod, through a server-side translator | `spdbp:Xxx2Symprod` | Lucid, Jazz, CIDD |
| U10 | Put Spdb chunks (5 modes), with multi-host fan-out | DsSpdb PUT | RT systems |
| U11 | Latest-data query and notification | DsLdataInfo, local polling | triggers, Lucid (missing) |
| U12 | FMQ remote read and write, including blocking reads | DsFmq + DsFmqServer | HawkEye, RT |
| U13 | Real-time ray streaming | FMQ (RadxMsg or DsRadarMsg), IWRF TCP | HawkEye |
| U14 | Polar volume inventory and read/subset (Radx) | local files only | HawkEye (new), Lucid (via lossy MDV) |
| U15 | TITAN storms and tracks | DsTitan (legacy), local titan_dp files | Lucid (local only), Rview |
| U16 | Push files to many hosts, atomically, with ldata update | DsFileDist → DsFCopyServer | RT systems |
| U17 | Static resources: maps, color scales, params | plain HTTP / local | Lucid, Jazz, CIDD |
| U18 | Data set inventory and monitoring | DataMapper | SysView, PrintDataMap |
| U19 | Batch requests: N frames or N fields in one round trip | – | Lucid movies (new) |
| U20 | Point sounding (Skew-T) via a vertical section at one point; route winds (u/v, turbulence, icing along a route) | READ_VSECTION | Jazz, CIDD |
| U21 | Conditional fetch: "return data only if newer than T" | latest-valid-mod-time part | Jazz |
| U22 | Write image products and ldata for them | DsLdataInfo (ldatap write) | Jazz image generator, CIDD |
| U23 | Remote UI control channel | FMQ | CIDD (possibly Lucid later) |

---

## 3. Target architecture

```
  clients (C++ libs, Jazz, scripts, future web)
        |
        |  HTTPS (TLS 1.3), HTTP/1.1 or HTTP/2
        v
  +-------------------------------+
  | reverse proxy                 |  nginx / Apache / Caddy
  |  - TLS termination            |
  |  - authentication             |  mTLS, bearer tokens, OIDC, basic
  |  - coarse authorization       |  per path prefix, read vs write
  |  - rate and size limits       |
  |  - static files (maps, ...)   |  U17
  +-------------------------------+
        |  plain HTTP on localhost or an internal network,
        |  with X-Remote-User and X-Request-Id headers
        v
  +-------------------------------+
  | lrose data service(s)         |  one daemon, or one per domain (Q3)
  |  /lrose/v2/mdv/...            |  reuses Mdvx, HandleMdvx logic
  |  /lrose/v2/spdb/...           |  reuses Spdb, DsSymprodServer transforms
  |  /lrose/v2/radx/...           |  new: RadxFile + RadxTimeList
  |  /lrose/v2/fmq/...            |  streaming reads and writes
  |  /lrose/v2/ldata/...          |  latest data, SSE notifications
  |  /lrose/v2/titan/...          |  titan_dp files
  |  /lrose/v2/files/...          |  file push (replaces FCopy)
  |  /lrose/v1/dsmsg/<proto>      |  legacy DsMessage over HTTP (phase 1)
  |  /health, /metrics            |
  +-------------------------------+
        |
     DATA_DIR (sandboxed: every path is resolved, then checked to be under DATA_DIR)
```

### Key decisions (proposed; to be confirmed)

**D1. TLS and authentication terminate at a standard reverse proxy.**
* LROSE code does not implement TLS on the server side. It trusts the headers
  set by the proxy, and accepts connections only from localhost or a
  configured network.
* Reasons: TLS and authentication are a security-critical commodity; sites
  already run nginx or Apache; and certificate management (ACME) comes for free.

**D2. Clients use libcurl for HTTP(S).**
* libcurl brings TLS, proxies, HTTP/2, timeouts, cancellation (via progress
  callbacks), connection reuse and IPv6.
* It replaces the hand-rolled POST wrapper, the tunnel and the proxy_url logic.
* It is a new build dependency. It is available on every platform LROSE
  supports, and Lucid already shells out to `curl`.

**D3. The server uses a small, well-maintained embedded HTTP/1.1 server library
with a thread pool.**
* Options, see Q2: cpp-httplib (header-only), Boost.Beast, CivetWeb, Drogon.
* It replaces fork-per-connection `DsProcessServer` for the new endpoints.
* Compute-heavy requests can still run in a worker pool, or in a forked worker
  for isolation (Q4).

**D4. Requests and metadata use JSON; payloads stay binary.**
* JSON rather than XML: it is what web tooling, Python, Java and JS consume
  natively; a schema is easy to publish (JSON Schema or OpenAPI); and it is
  terser. XML stays where it is already the storage format (ldata XML, Mdvx
  XML headers, Spdb aux XML), and is carried as a string field.
* Library: nlohmann/json, which is header-only, or RapidJSON if speed matters (Q5).

**D5. A single response container, "LROSE bundle", used for every endpoint
that returns binary data.** See section 4.

**D6. Real-time uses streaming HTTP, not client polling.**
* Server-Sent Events (SSE) for notifications: ldata, new files, FMQ "data
  available".
* Chunked streaming or WebSocket for FMQ and ray data.
* The resume cursor travels as the `Last-Event-ID` header or a `?from=` parameter.

**D7. Drop DsServerMgr spawning servers on demand.**
* Services run under systemd or a container, with fixed endpoints, restart on
  failure, and health checks.
* The legacy DsServerMgr stays for legacy clients until phase 6. It gets the
  S1 fix in phase 0.

**D8. The legacy binary protocol is kept in parallel until Jazz and any field
deployments have moved.**
* This is a dual-stack period: new servers listen on HTTP, and the old
  servers keep running on 5430+.
* **Not encrypted until phase 3.** v1 covers only the request/reply
  protocols. Two stateful paths stay on plaintext legacy sockets until their
  streaming replacements arrive in phase 3:
  * `ldatap` writes, used by the Jazz image generator (U22) and image
    outputs;
  * remote FMQ (`fmqp://`), used by HawkEye real-time rays (U12, U13).

  Until then, sites should limit these to internal networks.

---

## 4. Wire design

### 4.1 Addressing and URLs

* **Existing URLs keep working.**
  * A `mdvp:://host::dir` URL means the legacy protocol.
  * The application chooses the transport with a single switch: the
    environment variable `LROSE_SERVER_TRANSPORT=legacy|https` (or a DsURL
    query arg). This follows the env-var approach used for MT compression.
    With `https`, the client maps
    `mdvp:://host::dir` → `https://host/lrose/v2/mdv/dir`.
* **New URLs can be given directly:**
  `https://host[:port]/lrose/v2/mdv/<dir relative to DATA_DIR>`.
  DsURL learns to parse these, and DsLocator treats them as remote.
* **Local behaviour does not change.** Plain paths and local `mdvp` URLs with
  no port still mean disk I/O.
* **Server base URL mapping** (when several hosts sit behind one proxy, or
  the service is not at `/lrose`): configured with `LROSE_SERVER_MAP`, a small
  file that maps host → base URL. Open, see Q7.

### 4.2 Requests

Each operation is an HTTP method plus a path, with a JSON body (POST) or query
parameters (GET, for simple cases). Example: a Lucid plane read.

```http
POST /lrose/v2/mdv/radar/cart/kftg/read HTTP/1.1
Content-Type: application/json
Accept: application/vnd.lrose.bundle, application/x-netcdf;q=0.5
Accept-Encoding: zstd, gzip

{
  "api": "lrose.mdv.read/2",
  "search": {"mode": "closest", "time": "2015-06-26T21:30:00Z", "margin_s": 600},
  "fields": ["DBZ", "ZDR"],
  "vlevel": {"limits": [2.0, 2.0]},
  "composite": false,
  "horiz_limits": {"lat": [38.5, 41.0], "lon": [-106.0, -102.5]},
  "decimate": {"max_nxy": 1200},
  "remap": null,
  "encoding": {"type": "int16", "compression": "zstd"},
  "return": {"format": "mdv-native", "headers": "json"}
}
```

* **Versioning.** Each request carries `api: "<name>/<major>"`. The server
  rejects majors it does not know, and ignores unknown fields within a major.
  This replaces the unused `majorVersion` fields and the dual-part trick.
* **Times** are ISO-8601 UTC strings or int64 epoch seconds, so there is no
  Y2038 limit.
* **Errors** use the HTTP status (400, 403, 404, 409, 413, 500, 503) plus a JSON
  error body:
  ```json
  {"error": {"code": "NO_DATA", "message": "...", "detail": {...}}}
  ```
  `NO_DATA` is an explicit code, because several clients treat "no files found"
  as a normal outcome.
* **Idempotency.** Reads use GET or POST and may be retried. Writes are
  retried only with an `Idempotency-Key` header. This fixes the DsClient
  double-PUT.
* **Schemas** are published in `docs/servers/api/` as OpenAPI 3.1, covering
  all endpoints, and are generated or tested in CI.

### 4.3 Responses: the LROSE bundle

A minimal container that is self-describing and can be streamed:

```
 magic  "LRBNDL01"                8 bytes
 u64    json_len (little-endian)
 JSON   manifest (UTF-8)          json_len bytes
 pad    to 8 bytes
 part 0 bytes, pad to 8
 part 1 bytes, pad to 8
 ...
```

Example manifest:

```json
{
  "api": "lrose.mdv.read/2",
  "status": "ok",
  "meta": { "master": {...}, "fields": [{...}], "vlevels": [...], "path_in_use": "..." },
  "parts": [
    {"name": "DBZ", "offset": 0, "length": 1843200, "type": "mdv-field",
     "encoding": "int16", "compression": "zstd", "byte_order": "little", "uncompressed_length": 7372800},
    {"name": "ZDR", "offset": 1843200, "length": ..., ...}
  ]
}
```

* **Why not HTTP multipart?** Multipart boundary scanning is slow for large
  binary parts and awkward in C++. The bundle header lets the client allocate
  buffers up front and read parts with no copying.
* **Why not plain DsMessage?** DsMessage has no self-describing metadata,
  forces big-endian, and its 32/64-bit duality has to be carried forward. The
  bundle is what DsMessage would be with a JSON directory. Its structure is
  deliberately close to RadxMsg, which already has 64-bit offsets.
* **Byte order** is declared for each part. The default is little-endian, which
  covers all current hosts: this avoids the swap on both ends. BE is still
  allowed.
* **Streaming.** When the server knows the part lengths up front, it sends the
  manifest first. Otherwise it streams with chunked encoding and a trailing
  manifest (Q8).
* **Transfer compression.** `Content-Encoding` (gzip or zstd) at the HTTP
  level, or per-part compression for data that is already stored compressed.
  The server never compresses twice.

### 4.4 Payload formats by data type

| Data | Default payload (C++ clients) | Interchange alternative (`Accept`) |
|---|---|---|
| MDV grid read | bundle: JSON headers + one part per field (native encoding, per-part compression) | NetCDF-4/CF (the existing Mdv→Ncf conversion, with MT compression) |
| MDV write | bundle (same as read) | NetCDF-4/CF upload |
| MDV time list / time-height | JSON (times as ISO or epoch arrays) | – |
| Spdb get/put | bundle: JSON chunk headers (64-bit offsets, times, data_type, tag, compression) + one part holding the concatenated chunk bytes (opaque, as today) | JSON, for XML-typed chunks (e.g. station reports as XML) |
| Symprod | same as Spdb; the chunk bodies are Symprod binary | later: GeoJSON rendering (Q9) |
| Radx volume | bundle: JSON volume/sweep/ray metadata + one part per field per sweep (native encoding) | CfRadial-1 / CfRadial-2 / FM301 NetCDF-4 (MT compression) |
| Radx ray stream | RadxMsg frames (hardened, with version and msgLen) in a WebSocket or chunked stream | – |
| FMQ | a stream of frames `{json msg header}` + raw slot bytes | – |
| ldata | JSON (the ldata XML fields in JSON) | XML (as today) |
| TITAN | the titan_dp NetCDF day files as-is, plus a JSON index/commit info | later: a JSON subset for a time window |
| files (push) | the raw file body + JSON metadata in headers or a small manifest | – |

> **Alternative to discuss (Q10):** use NetCDF-4 for every MDV and Radx
> payload. That is simpler, with one format and existing readers. It is also
> heavier: NetCDF-4/HDF5 cannot be written to or read from memory efficiently
> without the in-memory (`NC_DISKLESS` / `nc_open_mem`) features, it has
> per-file overhead that hurts single-plane interactive reads, and the
> `netcdfLibraryMutex` serializes decoding in the displays. The recommendation
> is the bundle for interactive use and NetCDF for interchange and download.

---

## 5. Client-side changes

### 5.1 Shared C++ transport: `libs/dsserver` → new `HttpClient`

* **New class `LroseHttpClient`**, built on libcurl:
  * connection pool per host, timeouts, cancellation hook, retry policy
    (reads only), proxy support from the standard `https_proxy` env var;
  * CA bundle and client certificate (`LROSE_TLS_CERT`, `LROSE_TLS_KEY`);
  * bearer token from `LROSE_TOKEN` or a file.
* **`DsClient::communicate*` stays the single point every request goes
  through.** It chooses between the legacy Socket path and the HTTP path per
  URL.
  * **Phase 1:** the HTTP path POSTs the existing DsMessage bytes to
    `/lrose/v1/dsmsg/<proto>`. This gives TLS and authentication to every
    request/reply client with no per-protocol work.
  * **Phase 2+:** each client class builds JSON requests and parses bundles
    itself: `DsMdvx` → `msg_json.cc`, `DsSpdb`, and so on.
* **DsFmq and DsLdataInfo** use their own sockets today and do not go through
  DsClient. They get streaming HTTP implementations (phase 3).

### 5.2 Per-library

* **Mdv (DsMdvx).** Serialize the Mdvx read/write state to JSON. The field list
  is in the review, section 1.3, and in the Mdv client review notes. Parse the
  bundle into Mdvx fields. Keep `DsMdvxThreaded`, fixing the non-virtual
  `_communicate` and cancellation bugs.
* **Spdb (DsSpdb).**
  * Build JSON get/put requests and parse the chunk-header bundle.
  * Replace fork-based "threaded put" with a worker thread that reports errors.
  * Fix `DsSpdbThreaded`.
* **Fmq (DsFmq).**
  * Writes: HTTP POST batches.
  * Reads: a streaming GET that holds the cursor (slot id, or queue id +
    position); fixes the NULL-socket and no-timeout bugs.
  * `DsRadarQueue` is unchanged on top of it.
* **Ldata (DsLdataInfo, DsLdataTrigger).** `readBlocking` subscribes to SSE
  `/ldata/<dir>/events`, with fallback to polling `GET /ldata/<dir>`. The
  client gets the data *URL* as well as the server path (fixes the bug where a
  remote trigger returns a server-side path).
* **Radx (new `DsRadx`).**
  * Mirrors the RadxFile read controls:
    * `addReadField`
    * fixed-angle and sweep-number limits
    * `setReadMaxRangeKm`
    * the read modes (closest, first-before and so on)
    * `setReadRaysInInterval`, with dwell and stats method
    * metadata-only, times-only
  * Adds read controls that do not exist yet: azimuth limits, gate decimation
    and "sweep first, rest later".
  * Plus `DsRadxTimeList`. Local URLs fall through to RadxFile, following the
    DsMdvx local/remote pattern.
* **Titan.** A remote `titan_dp` reader: list days, fetch commit info, fetch day
  files or a window. Lucid's `TitanReadThread` uses it when `titan_data_dir` is
  a URL.

### 5.3 Displays

**Lucid** (independent of the server work; can be done early):
1. Narrow the `netcdfLibraryMutex` scope. Hold it only around local NetCDF
   decoding, not around DsMdvx network I/O (MdvReader.cc ReadVolH and ReadVolV).
2. Apply `data_timeout_secs` to DsMdvx and DsSpdb, and add real cancellation
   through the libcurl abort hook in phase 1 or later.
3. Default to compression, clip-to-zoom and decimation for remote URLs.
4. Batch requests for movie builds (U19).
5. Replace the unconditional `update_interval` reload with ldata notifications.
6. Empty the stale `http_tunnel_url` and `http_proxy_url` defaults in
   `paramdef.Lucid`.
7. Accept a URL for TITAN data.

**HawkEye:**
1. Move archive reads off the GUI thread.
2. Allow an `https://` `archive_data_url` through DsRadx and DsRadxTimeList.
3. Read the selected sweep first, then the rest of the volume.
4. Add an `IwrfMomReaderHttps` (or WebSocket) for remote real-time rays.
5. Add backoff when an FMQ reconnect fails.

**Jazz** (Java): see section 5.4.

### 5.4 Jazz

Jazz has its own Java implementation of the protocol. Review section 5.3 lists
what it uses and what would break it.

**Protocol changes that must not happen while Jazz is supported:**
* changing the 64-byte DsMsg header or the 24-byte part header;
* dropping the `_64` MDV parts;
* using bzip2 anywhere in a reply.

**Migration path:**
1. **Phase 1, the cheapest step.** Jazz's tunnel path already POSTs a
   DsMessage with `Content-type: application/dsmessage` through
   `URLConnection`, which handles `https://` transparently. The changes
   needed are:
   * route on the URL path `/lrose/v1/dsmsg/<proto>/<host-alias>` instead of
     the User-Agent header;
   * remove the hard-coded `http://` for `use_http`;
   * stop using port-0 DsServerMgr lookups.

   The phase-1 server could also accept the legacy tunnel form (backend in
   User-Agent) for unmodified Jazz jars, but only for an allow-listed set of
   backends.
2. **Phase 2+, if Jazz stays in use.** Add a `JsonTransport` as a second branch
   in `Communicator._sendRequestMsg`. It maps v2 bundles back into the existing
   `*ReplyMsg` accessors, so nothing above that layer changes. MDV field
   payloads should keep the MDV per-plane encoding and compression, because
   Jazz already decodes those.
3. **Open:** is Jazz still deployed anywhere? See Q11.

---

## 6. Server-side changes

* **New daemon, `LroseDataServer`** (working name):
  * an embedded HTTP server and router, a thread pool and structured logs;
  * `/health` and `/metrics` (Prometheus text format);
  * TDRP params for endpoints, DATA_DIR, read-only, size limits and the
    per-directory override files that DsMdvServer uses today.
* **Handlers reuse existing code:**
  * MDV: the HandleMdvx logic (vsection, composite, derived fields, climatology,
    remap, overrides). It is refactored out of the DsMdvServer app into a
    library, so that the old server and the new one share one implementation.
  * Spdb: DsSpdb `doMsgGet`/`doMsgPut` logic plus the put-forwarding logic.
  * Symprod translators: the `DsSymprodServer::convertToSymprod` subclasses
    become plugins, loaded as shared libraries or linked in, behind
    `/spdb/<dir>/symprod/<translator>`.
    * There are about 24 translators. Which to keep is open (Q12); the
      candidates are Metar, Rhi, AcTrack, Tstorms and Ltg, which Lucid uses.
  * FMQ: the local `Fmq` API, with a reader cursor per stream.
  * Ldata: local `LdataInfo`, with inotify on `_latest_data_info.*` for SSE
    fan-out.
  * Radx: RadxFile + RadxTimeList (new), with the MT decompression read path.
  * Files: a temp file plus atomic rename plus an ldata write (the same
    semantics as DsFCopyServer), with an age-based overwrite check.
* **Refuse to run privileged. Done for the legacy servers** (`f5cb53374`, on
  master as `5c309ea67`). The toolsa function
  `uprivilege_require_unprivileged()` (`umisc/uprivilege.cc`) is called from
  the `DsProcessServer` constructor (so `DsThreadedServer` too) and the
  `ProcessServer` constructor. The new daemon must call it from `main()`. It
  exits with an error if:
  * any real, effective or saved uid or gid is 0 (real and effective only
    where saved ids are not available);
  * real and effective ids differ (setuid/setgid);
  * (Linux) `CapEff` or `CapPrm` in `/proc/self/status` is non-zero.

  Then, on Linux, it calls `prctl(PR_SET_NO_NEW_PRIVS, 1)`, so no child
  process it execs can gain privilege.

  There is no override. Containers must run as a non-root user.

  Not yet covered: apps that open their own listening sockets
  (`ChillSdbServer`, `GtsSockIngest`, `RdasSim`, `SpolS2DAngles`, the server
  modes of `TsPrint` and `IpsTsPrint`, `procmap`). Each can call the same
  function from `main()`; to do in phase 0.

  The systemd units in `deploy/` add `User=`, `NoNewPrivileges=yes`, an empty
  `CapabilityBoundingSet=` and `ProtectSystem=strict`, with write access only to
  `DATA_DIR`.

  No server needs privilege: all ports are above 1024, and TLS on 443 is the
  reverse proxy's job.
* **Central path sandbox.** Every path is resolved with `realpath`, then
  checked to be under `DATA_DIR`. There is no per-server opt-in.
* **Limits.** Maximum request size, maximum response size and maximum
  concurrent heavy requests; deadlines per request, not per chunk.
* **Authorization.** The proxy handles coarse authorization. The service also
  reads an optional ACL file that maps users or groups from `X-Remote-User` to
  read or write per directory prefix.
* **DataMapper** (Q13): either an in-process registry (`GET /lrose/v2/datamap`),
  fed by the same inotify watchers, or retired. The `/tmp` binary state file
  goes away.

---

## 7. Phased roadmap

Each phase can be released on its own, and each keeps the legacy path working.

### Phase 0 – Harden the legacy layer

No protocol change. Do this first, in small commits.

* ~~**Unprivileged-only startup** in DsProcessServer and ProcessServer~~ –
  **done** (section 6). Remaining: add the call to the standalone socket
  servers listed there.
* **S1:** DsServerMgr only runs executables from the DsLocator table. Replace
  `system("snuff ...")` with a direct signal or kill by PID, and drop the
  translator-as-executable behaviour, or restrict it to a configured allow-list.
* **S2 and S3:**
  * Cap message length in `Socket::readMessage`, with a configurable maximum;
    reject negative lengths.
  * Bound `stripHttpHeader`.
  * In DsMessage, always check parts against the buffer length.
* **S4:** bounds-check the DsSpdb and DsFmq client parsing: `n_chunks`,
  offsets, `msgLen`, string NUL termination, struct part lengths.
* **S5:** harden RadxMsg: bounds checks, `delete` vs `delete[]`, `_copy`,
  `getPart` on an empty message, the field `dataType`/`byteWidth` check, an
  empty XML part, padding on assemble. Set `msgLen` and add a version in a
  spare field.
* **S6:** DsLdataServer honours secure and read-only modes.
* **Bugs:**
  * the DsFmq NULL socket and reconnect;
  * DsClient not retrying a write after it has been sent;
  * the `*Threaded` non-virtual overrides;
  * RapDataDir with an empty DATA_DIR.
* **Lucid:** narrow the lock scope; stale tunnel defaults.
* **Tests:** a small fuzz harness (libFuzzer) for `DsMessage::disassemble`,
  `DsSpdbMsg`, `DsFmqMsg`, `DsMdvxMsg` and `RadxMsg::disassemble`.

### Phase 1 – HTTP(S) transport for the existing protocol ("v1")

* Server: `/lrose/v1/dsmsg/...` accepts a DsMessage body and returns a
  DsMessage body (`application/vnd.lrose.dsmsg`). The routing must carry
  everything the legacy URL carries, not just the protocol:
  * the protocol: `mdvp`, `spdbp`, `titanp`, `fcopyp`;
  * the **server-side translator**, for `spdbp:Xxx2Symprod` requests. Lucid
    and Jazz both depend on these, so v1 is incomplete without them;
  * the backend host, when one proxy fronts several servers.

  **To decide (Q19):** one path form, used in sections 3, 5.4 and here. A
  candidate is `/lrose/v1/dsmsg/<proto>[/<translator>][/<host-alias>]`, for
  example `/lrose/v1/dsmsg/spdbp/Rhi2Symprod/radar1`. Sections 3 and 5.4
  currently use shorter forms.
* `ldatap` and `fmqp` are stateful and are not in v1; see D8.
  * The first version can run inside the existing server apps: DsProcessServer
    gains a proper HTTP/1.1 front end, which replaces `HttpSocket`.
  * Or it can be a thin new daemon that calls the same handler code (Q4).
* Client: the libcurl path in DsClient, selected by URL or environment.
* Reverse proxy: configuration examples for nginx and Apache in
  `docs/servers/deploy/`.
* Remove the hand-rolled tunnel, proxy and `use_http` code paths (or keep them
  behind the legacy switch until phase 6).
* **Result:** HTTPS and authentication for the Mdv, Spdb (including
  Symprod translators), Titan and FileCopy request/reply paths, with no
  change to the payloads.

### Phase 2 – JSON requests and bundles ("v2") for Mdv and Spdb

* OpenAPI specification, the JSON request builders and parsers, the bundle
  reader and writer (in a new small library, `libs/lrosesvc`?), and the Mdv and
  Spdb v2 handlers.
* 64-bit times and sizes end to end.
* The NetCDF/CF alternative via `Accept`.
* A conformance test suite, v1 vs v2: the same request gives the same Mdvx
  fields, compared byte for byte after decoding.

### Phase 3 – Streaming and notifications

* ldata SSE, with DsLdataTrigger on top.
* FMQ streaming read and batched write, with DsFmq on top.
* DataMapper decision (Q13).

### Phase 4 – Radx service

* `/radx/<dir>/times`, `/radx/<dir>/read`, `/radx/<dir>/meta`, `/fmq/<q>/rays`.
* `DsRadx` and `DsRadxTimeList`.
* HawkEye remote archive and remote real-time (HTTPS ray stream).
* Lucid polar reads through Radx instead of the lossy MDV conversion (Q14).

### Phase 5 – TITAN, file distribution, Symprod review

* Remote titan_dp for Lucid.
* `/files` push endpoint plus a DsFileDist option to use it. Alternatively,
  document an rsync-over-ssh plus ldata-regeneration recipe (Q15).
* Decide which Symprod translators to keep.

### Phase 6 – Retire legacy

Once nothing depends on the legacy protocol (Jazz, field systems):

* remove DsServerMgr, DsProxyServer, the HTTP tunnel code, DsLdataServerMsg
  and the dead DsMdvx NCF/RADX subtypes;
* make "legacy" an opt-in build option, then delete it.

---

## 8. Testing and rollout

* **Protocol round-trip tests** for every handler. Compare the legacy and v2
  results on the same data: the KFTG TitanDP test case and S-Pol CfRadial.
* **Fuzzing** of all parsers: DsMessage, bundles, JSON, RadxMsg.
* **Load test.** N Lucid-like clients requesting planes and vertical sections
  against one server, measuring latency percentiles.
* **Deployment recipes.**
  * nginx with Let's Encrypt, plus systemd units.
  * Container image (Q16).
* **Rollout.** Dual stack, with legacy ports firewalled to internal networks as
  soon as phase 1 is deployed.

---

## 9. Open questions

| # | Question |
|---|---|
| Q1 | Authentication scheme(s) to support first: mTLS (good for machine-to-machine RT links), bearer tokens (simple), OIDC via the proxy (web/SSO)? |
| Q2 | Embedded HTTP server library: cpp-httplib (simple, header-only, thread pool, HTTP/1.1 only), Boost.Beast (powerful but verbose, pulls Boost), CivetWeb (C, mature), Drogon (async, heavier)? |
| Q3 | One daemon for everything vs one per domain (mdv, spdb, fmq, radx)? One is simpler to deploy; several isolate failures and allow different resource limits. |
| Q4 | Keep fork-per-request isolation for the heavy MDV compute (a crash in a handler cannot take down the server) or use a thread pool (faster, shared caches)? Possible hybrid: a pre-forked worker pool. |
| Q5 | JSON library: nlohmann/json vs RapidJSON; or reuse TaXml and choose XML after all? |
| Q6 | Is JSON acceptable for *metadata* in payload responses (MDV master/field headers), or should binary headers be kept for C++ clients with JSON as optional? |
| Q7 | URL mapping: transport switch via env var vs new URL scheme (`mdvs://`) vs plain `https://` URLs in params. |
| Q8 | Streamed responses: require the manifest first (buffer on the server) or allow a trailing manifest? |
| Q9 | Symprod: keep the binary Symprod format only, or add GeoJSON output for web/GIS clients? |
| Q10 | NetCDF-4 as the *default* payload for MDV/Radx (simplicity) vs the bundle (speed)? |
| Q11 | Jazz: still deployed? Who maintains it? Is a Phase 1 (HTTPS + legacy DsMessage) update enough? |
| Q12 | Which of the ~24 Symprod translators are still needed? |
| Q13 | DataMapper: keep (as an endpoint), replace with Prometheus metrics, or retire? |
| Q14 | Lucid polar data: keep going through DsMdvx (with the server converting Radx to MDV polar), or add native Radx support in Lucid? |
| Q15 | File distribution: new HTTPS push endpoint vs rsync/ssh + ldata regeneration vs keep DsFileDist/DsFCopyServer on an internal network? |
| Q16 | Packaging: container images for servers? |
| Q17 | Should the v1 (DsMessage over HTTPS) stage be skipped, going directly to v2, if Jazz is not a constraint? |
| Q18 | procmap: in scope for this upgrade (authentication, or bind to localhost only), or left as is on internal networks? |
| Q19 | The v1 path form: how it carries the protocol, the Symprod translator and the backend host (see phase 1). |
