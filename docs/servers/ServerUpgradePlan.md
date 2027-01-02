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

The diagram shows the **external** deployment profile. The proxy is optional
in a closed system; see section 3.1.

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
        |  plain HTTP over a Unix domain socket (preferred) or a
        |  restricted TCP link, with X-Remote-User and X-Request-Id
        |  headers set by the proxy (see D1)
        v
  +-------------------------------+
  | LroseDataServer instance(s)   |  one binary; domains per instance (Q3)
  |  /lrose/v2/mdv/...            |  reuses Mdvx, HandleMdvx logic
  |  /lrose/v2/spdb/...           |  reuses Spdb, DsSymprodServer transforms
  |  /lrose/v2/radx/...           |  new: RadxFile + RadxTimeList
  |  /lrose/v2/fmq/...            |  streaming reads and writes
  |  /lrose/v2/ldata/...          |  latest data, SSE notifications
  |  /lrose/v2/titan/...          |  titan_dp files
  |  /lrose/v2/files/...          |  file push (replaces FCopy)
  |  /lrose/v1/dsmsg/...          |  legacy DsMessage over HTTP (phase 1, Q19)
  |  /health, /metrics            |
  +-------------------------------+
        |
     DATA_DIR (sandboxed: every path is resolved, then checked to be under DATA_DIR)
```

### 3.1 Deployment profiles

The service always speaks the same plain-HTTP API, with the same endpoints,
JSON requests and bundles. The proxy adds only TLS, authentication and
routing. A client uses the same code path whether it reaches
`https://gateway/lrose/v2/mdv/...` through a proxy or
`http://datahost:8080/lrose/v2/mdv/...` directly; only the scheme, host and
credentials differ. So running without a proxy is not a second protocol.

| Profile | Proxy | Transport | Authorization |
|---|---|---|---|
| **Closed** | none | plain HTTP on an internal network | by client network: an ACL maps CIDR ranges to read or read/write per directory prefix |
| **Closed, encrypted** | optional small local proxy (e.g. Caddy with `tls internal`) | HTTPS with an internal CA, or mTLS between hosts | network ACL, or certificate subject |
| **External** | required | HTTPS | user identity from the proxy, plus the network ACL |

* **Closed** is the direct successor of today's setup, which also has no
  authentication. It gains the network ACL, the central path sandbox and the
  parser hardening. It is a supported configuration, not a degraded one:
  closed real-time systems need remote writes (Spdb put fan-out, MDV writes,
  file push, ldata), and the network ACL allows them.
* **Closed, encrypted** adds TLS cheaply. Caddy is a single static binary;
  a closed-system config is about five lines: listen on the internal
  interface, `tls internal` (Caddy runs its own CA), and forward to the
  service's Unix socket. Copy the CA certificate to each client host. An
  nginx equivalent is about twenty lines. Both are shipped as templates.
* **External** is the diagram above.
* A closed system that later needs outside access adds the proxy; the
  service, clients and data paths do not change.
* **Local** access (plain paths, local `mdvp` URLs with no port) does not
  use the service at all, as today.

### Key decisions (proposed; to be confirmed)

**D1. TLS and user authentication terminate at a standard reverse proxy,
when they are needed.**
* A proxy is **required** for access from outside the trusted network and
  for per-user authentication. It is **optional** in a closed system
  (section 3.1).
* LROSE code does not implement TLS on the server side (but see Q21). Behind
  a proxy, the service trusts the identity headers the proxy sets. Without
  one, it authorizes by client network.
* Reasons: TLS and authentication are a security-critical commodity; sites
  already run nginx or Apache; and certificate management (ACME) comes for free.
* **Trusting the identity header.** The service acts on `X-Remote-User`, so
  nothing but the proxy may be able to set it:
  * The proxy **removes** any `X-Remote-User` (and other trusted headers) that
    arrive from the client, then sets its own from the authenticated identity:
    the user name for token, OIDC or basic auth, or the certificate subject
    for mTLS. The deployment examples must show this explicitly.
  * The proxy talks to the service over a **Unix domain socket** by default.
    The socket file is owned by the service user and readable only by the
    proxy's group. A localhost TCP port is not enough: any local user could
    connect to it and forge the header.
  * If the service must listen on TCP (the proxy on another host), it accepts
    connections only from configured proxy addresses, and preferably over
    mTLS between proxy and service.
  * The service trusts `X-Remote-User` **only** when it is configured as
    being behind a proxy, and then only on the proxy's socket or from the
    proxy's addresses. Otherwise it ignores the header.
* **Safe defaults without a proxy.**
  * With no network ACL configured, the service listens on localhost (or
    its Unix socket) only.
  * To listen on another interface without a proxy, a network ACL is
    required. The service logs a warning at startup that the traffic is
    unencrypted and unauthenticated beyond the client network.
  * Requests from addresses not in the ACL are refused (403).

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
* **Phase 1 is the exception.** The v1 endpoint can be served in one of
  three ways, and the choice is Q20:
  * **Interim, via DsProxyServer (preferred interim).** DsProxyServer
    already accepts any request/reply DsMessage, takes the URL out of the
    message (translator included), and forwards it to the right legacy
    server. Only DsProxyServer gets an HTTP/1.1 front end; the legacy
    servers are unchanged and are reached over localhost. Because the
    translator travels inside the message, Q19 reduces to an optional host
    alias. It needs:
    * a minimal, bounded HTTP/1.1 parser (one request per connection,
      `Content-Length` required, size limits) in place of `HttpSocket`;
    * an allow-list check on the protocol and translator from the message;
    * a host-alias → target-host map (today it forwards to one
      `target_host`);
    * a bind-address option for the legacy servers, so they listen on
      localhost only (they bind `INADDR_ANY` today);
    * the S1 fix in DsServerMgr, or systemd-started legacy servers.
  * **Interim, in every server.** Each legacy server app gets the HTTP
    front end itself. More places to change, and the parser is still
    throw-away.
  * **Direct:** the new daemon (D3's library and thread pool) hosts
    `/lrose/v1/dsmsg` from the start, calling the handler code refactored
    out of the apps. More work up front, but nothing is thrown away.

  The recommendation is **direct** if the handler refactor (section 6) is
  started in phase 1 anyway; otherwise the DsProxyServer interim.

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
* **Change detection on the server.** inotify is the primary source, but it
  only sees changes made on the local host. Where DATA_DIR is on NFS (or
  another network file system) and is written from other hosts, inotify sees
  nothing. The service therefore also polls the watched `_latest_data_info`
  files (a cheap `stat` per directory, default every 1 s, configurable). It
  uses polling alone for directories configured as network mounts, or when
  an inotify watch cannot be added. Either way, one server-side watcher per
  directory feeds all the SSE subscribers, instead of every client polling.

**D7. Replace DsServerMgr and DsProxyServer with standard components.**

The legacy pair does two jobs:
* **DsProxyServer** is a single entry point that routes requests. It takes
  the URL out of any request/reply DsMessage and forwards the message to the
  right server's default port on one `target_host` (translators included;
  FMQ refused).
* **DsServerMgr** starts servers on demand. On a failed connection the client
  (or DsProxyServer) asks it to start the server, then retries. Servers exit
  after `qmax` seconds idle.

So the legacy layer is already one front door, many single-purpose back
ends, started lazily. In the new layer:
* **Routing moves to the reverse proxy** (path prefix → back end, including
  back ends on other hosts), or, in a closed system or a combined instance,
  to the service's in-process router.
* **Start-up and supervision move to systemd.** systemd **socket
  activation** is the direct replacement for DsServerMgr: systemd owns the
  listening socket and starts the service on the first connection; the
  service may exit when idle (like `qmax`) and systemd restarts it on the
  next request; it also restarts on failure and applies resource limits.
  This removes the custom manager and S1 with it. Containers simply keep
  the services running.
* The legacy DsServerMgr stays for legacy clients until phase 6. It gets the
  S1 fix in phase 0. DsProxyServer may serve as the phase-1 v1 endpoint
  (D3), then retires in phase 6.

**D9. One server binary; which domains run in which instance is
configuration (answers Q3).**

`LroseDataServer --domains mdv,spdb,...` is a single executable, with an
in-process router. The shared machinery (HTTP, auth, ACLs, limits, logging,
bundles) lives in a library, `libs/lrosesvc`.

| | One daemon, everything in-process | One daemon per domain | **One binary, instances by config** |
|---|---|---|---|
| Deployment | simplest: one unit, one socket | one unit per domain | one unit for small sites; split for large ones |
| Crash isolation | a bad Radx file, an old translator or an MDV compute bug takes down everything | confined to one domain | as per-domain, once split |
| Contention | heavy vertical sections compete with ldata notifications and FMQ streams | per-service `MemoryMax`, `CPUQuota` | as per-domain, once split |
| Workload mix | long-lived streams and short CPU-bound reads share one thread pool | each tuned separately | as per-domain, once split |
| Upgrades | one restart restarts everything | independent | independent, once split |
| Dependencies | links Mdv, Spdb, Radx, Titan and every translator | a site deploys only what it uses | one build; the site picks domains |

* **Small or closed sites** run one instance with every domain enabled.
* **Busy or real-time sites** split, typically into:
  * `mdv`: heavy compute, with its own pre-forked workers (Q4);
  * `spdb` + `symprod`: the translators are old code, worth isolating;
  * `fmq` + `ldata` + `radx` streams: long-lived connections;
  * `files`: writes.
* Moving between the two is a change of systemd units and proxy routes
  (or client `LROSE_SERVER_MAP` entries, without a proxy), not of code.
* This keeps the legacy split of one process per domain, with routing given
  to the proxy, start-up and supervision to systemd, and combining made a
  deployment choice.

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
    environment variable `LROSE_SERVER_TRANSPORT=legacy|http` (or a DsURL
    query arg). This follows the env-var approach used for MT compression.
    With `http`, the client maps
    `mdvp:://host::dir` → `https://host/lrose/v2/mdv/dir`.
  * **The scheme** is `https` by default. `LROSE_SERVER_MAP` can give a
    host a plain `http://` base URL (and port), for closed systems without
    a proxy (section 3.1).
* **New URLs can be given directly:**
  `https://host[:port]/lrose/v2/mdv/<dir relative to DATA_DIR>`, or
  `http://...` in a closed system.
  DsURL learns to parse these, and DsLocator treats them as remote.
* **Local behaviour does not change.** Plain paths and local `mdvp` URLs with
  no port still mean disk I/O.
* **Server base URL mapping** (when several hosts sit behind one proxy, or
  the service is not at `/lrose`): configured with `LROSE_SERVER_MAP`, a small
  file that maps host → base URL. Open, see Q7.
* **Mapping each part of a legacy URL.** For
  `<proto>p:<translator>:<paramfile>//<host>:<port>:<dir>?<args>`:

  | Legacy part | v2 mapping |
  |---|---|
  | protocol (`mdvp`, `spdbp`, ...) | the path prefix: `/lrose/v2/mdv`, `/lrose/v2/spdb`, ... |
  | translator (`Rhi2Symprod`) | `/lrose/v2/spdb/<dir>/symprod/<translator>` (section 6); other translators are rejected unless configured |
  | param file | not passed by name. The server applies its own per-directory override files, as DsMdvServer does today. A client-named param file is rejected, because it is a path the client chooses (S7) |
  | host | the URL host, or the base URL given for that host in `LROSE_SERVER_MAP` |
  | port | ignored in the mapping: legacy ports name legacy servers. An HTTPS port, if not 443, comes from `LROSE_SERVER_MAP` |
  | port `0` (DsServerMgr) | same as no port |
  | dir, relative | relative to the server's DATA_DIR, as today |
  | dir, absolute | allowed only if it resolves to a path under DATA_DIR, which is then stripped; otherwise rejected (403) |
  | `?args` | passed through as query parameters where the v2 endpoint defines them; unknown args are ignored, with a warning in the client log |
  | empty host (DataMapper lookup) | not supported in v2; the client reports an error naming the URL |

### 4.2 Requests

Each operation is an HTTP method plus a path.

* **GET with query parameters** for reads whose parameters fit in a URL:
  time lists, latest data, headers only, and simple plane reads (one or two
  fields, a level, a time, optional bounding box). GET responses can be
  cached by the proxy and by clients, and support conditional requests.
* **POST with a JSON body** for reads whose parameters are large or nested
  (vertical-section waypoints, remap projections, batches), and for all
  writes.
* A GET request and the equivalent POST request give the same response.

Example of a POST: a Lucid plane read with full options.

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

* **Conditional fetch (U21).** Replaces the latest-valid-mod-time part with
  standard HTTP:
  * Every data response carries `Last-Modified` (the data file's mod time)
    and an `ETag` (derived from the file identity, mod time and the request
    parameters).
  * A client that already has the data sends `If-None-Match` or
    `If-Modified-Since`. If nothing has changed the server answers
    `304 Not Modified`, with no body.
  * This works for GET directly. For POST, the client sends the same
    headers and the server honours them; proxies will not cache POSTs, but
    the 304 still saves the transfer.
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
* **Idempotency.** Reads may always be retried. Writes are retried only if
  they are idempotent by nature, as declared per operation in the API
  schema:
  * idempotent, retried: MDV write to a path, Spdb put in overwrite mode,
    ldata write, file push with the same name;
  * not idempotent, never retried automatically: Spdb put in add or append
    modes, FMQ write.

  This fixes the DsClient double-PUT without a key store on the server. An
  `Idempotency-Key` header can be added later if a non-idempotent write
  needs safe retries.
* **Schemas** are published in `docs/servers/api/` as OpenAPI 3.1, covering
  all endpoints, and are generated or tested in CI.

### 4.3 Batch requests (U19)

Remote movie builds today cost N × (round trip + transfer). A batch request
fetches N items in one round trip:

```http
POST /lrose/v2/mdv/radar/cart/kftg/batch HTTP/1.1
Content-Type: application/json

{
  "api": "lrose.mdv.batch/2",
  "common": { "fields": ["DBZ"], "vlevel": {"limits": [2.0, 2.0]},
              "horiz_limits": {...}, "encoding": {...} },
  "items": [
    {"id": "f0", "search": {"mode": "closest", "time": "2015-06-26T21:00:00Z"}},
    {"id": "f1", "search": {"mode": "closest", "time": "2015-06-26T21:06:00Z"}},
    ...
  ]
}
```

* `common` holds parameters shared by every item; each item adds or
  overrides its own. An item has the same schema as a single read.
* The response is a bundle stream (section 4.4) with **one frame per item**.
  Each frame's manifest carries the item's `id`, its own `status`, `meta`
  and `parts`. One item failing (for example `NO_DATA`) does not fail the
  batch: its frame has the error status and no parts.
* The server may process items in parallel and sends each frame as soon as
  it is ready, so frames may arrive in any order (matched by `id`). The
  client can display frame 0 while later frames are still being read. A
  final frame with no parts reports the overall status.
* Limits: a maximum number of items and a maximum total response size per
  batch, set on the server and reported in the error body when exceeded.
* Batches for Spdb (several products or times) follow the same pattern. A
  batch of mixed data types is not supported; the client sends one batch per
  endpoint.

### 4.4 Responses: the LROSE bundle

A minimal container that is self-describing and can be streamed. A response
is a sequence of one or more **frames**. A simple response has exactly one.

```
 frame:
   magic   "LRBNDL01"               8 bytes ("01" is the format version)
   u32     flags (little-endian)    bit 0: more frames follow
   u32     reserved, 0
   u64     json_len (little-endian)
   u64     data_len (little-endian) total bytes of the part area
   JSON    manifest (UTF-8)         json_len bytes
   pad     to 8 bytes, with zeros
   part area                        data_len bytes:
     part 0 bytes, pad to 8
     part 1 bytes, pad to 8
     ...
```

Rules, which a reader must enforce (the lesson of S2 and S3):

* **Offsets** in the manifest are relative to the start of the frame's part
  area. Every part must satisfy `offset + length <= data_len`, with no
  overflow, and parts must not overlap. A part's `offset` is a multiple of 8.
* **Size limits.** The reader rejects a frame whose `json_len` exceeds a
  maximum (default 16 MiB) or whose `data_len` exceeds the maximum response
  size it was configured for, **before** allocating anything.
* **Manifest first, always.** Each frame's manifest comes before its data,
  and lists only that frame's parts. This replaces the idea of a trailing
  manifest: a server that does not know all part lengths up front sends
  several frames instead, one per part or per item, each with its own
  manifest. A final frame with `"status"` in its manifest and no parts may
  end a stream, for example to report an error after data has been sent.
* **Checksums.** Each part entry may carry `"crc32c": <value>` over the
  stored (compressed) bytes. The server sets it for writes and for
  responses read from disk; the reader verifies it when present.
* **Unknown fields** in the manifest are ignored. An unknown magic, a
  different format version, or non-zero reserved bits are errors.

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
* **Streaming.** Each frame is complete in itself, so the server can send
  frames as they become ready (HTTP/1.1 chunked encoding or HTTP/2 data
  frames), and the client can use each one as it arrives. See the frame
  rules above; this settles Q8.
* **Transfer compression.** `Content-Encoding` (gzip or zstd) at the HTTP
  level, or per-part compression for data that is already stored compressed.
  The server never compresses twice.

### 4.5 Payload formats by data type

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
  * bearer token from `LROSE_TOKEN` or a file;
  * plain `http://` allowed (closed systems), but the client **refuses to
    send a bearer token, password or client key over plain http**.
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
   * route on the URL path (`/lrose/v1/dsmsg/...`, form to be settled in
     Q19) instead of the User-Agent header;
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
    per-directory override files that DsMdvServer uses today;
  * the set of domains this instance serves (D9), whether it is behind a
    proxy (D1), and the network ACL;
  * systemd socket activation supported, with optional exit when idle (D7).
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
* **Authorization.** One optional ACL file, with two kinds of rule, each
  giving read or read/write per directory prefix:
  * **network rules:** client CIDR ranges. These are the only rules in a
    closed system without a proxy, and may also restrict proxied requests;
  * **user rules:** users or groups from `X-Remote-User`, used only behind a
    trusted proxy (D1).

  Behind a proxy, the proxy also handles coarse authorization by path.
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
  currently use shorter forms. If v1 is served by DsProxyServer (D3), the
  protocol and translator already travel inside the message, and the path
  needs only an optional host alias.
* `ldatap` and `fmqp` are stateful and are not in v1; see D8.
* v1 is served by DsProxyServer with an HTTP front end (interim), by every
  legacy server (interim), or by the new daemon directly. See D3 and Q20.
* Client: the libcurl path in DsClient, selected by URL or environment.
* Reverse proxy: configuration examples for nginx and Apache in
  `docs/servers/deploy/`, plus the closed profile without a proxy
  (section 3.1).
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
* **Deployment recipes**, one per profile (section 3.1):
  * closed: no proxy, network ACL, systemd units with socket activation;
  * closed, encrypted: the minimal Caddy config (`tls internal`) or nginx
    equivalent, and distributing the CA certificate to clients;
  * external: nginx with Let's Encrypt, header stripping, systemd units;
  * single-instance and split-instance layouts (D9);
  * container image (Q16).
* **Rollout.** Dual stack, with legacy ports firewalled to internal networks as
  soon as phase 1 is deployed.

---

## 9. Open questions

| # | Question |
|---|---|
| Q1 | Authentication scheme(s) to support first: mTLS (good for machine-to-machine RT links), bearer tokens (simple), OIDC via the proxy (web/SSO)? |
| Q2 | Embedded HTTP server library: cpp-httplib (simple, header-only, thread pool, HTTP/1.1 only), Boost.Beast (powerful but verbose, pulls Boost), CivetWeb (C, mature), Drogon (async, heavier)? |
| Q3 | ~~One daemon for everything vs one per domain?~~ Proposed answer in D9: one binary, with the domains per instance set by configuration; combined for small sites, split for busy ones. |
| Q4 | Keep fork-per-request isolation for the heavy MDV compute (a crash in a handler cannot take down the server) or use a thread pool (faster, shared caches)? Possible hybrid: a pre-forked worker pool. |
| Q5 | JSON library: nlohmann/json vs RapidJSON; or reuse TaXml and choose XML after all? |
| Q6 | Is JSON acceptable for *metadata* in payload responses (MDV master/field headers), or should binary headers be kept for C++ clients with JSON as optional? |
| Q7 | URL mapping: transport switch via env var vs new URL scheme (`mdvs://`) vs plain `https://` URLs in params. |
| Q8 | ~~Streamed responses: manifest first or trailing manifest?~~ Proposed answer in section 4.4: every frame has its manifest first; streams are sequences of frames. |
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
| Q19 | The v1 path form: how it carries the protocol, the Symprod translator and the backend host (see phase 1). Mostly moot if DsProxyServer serves v1 (Q20). |
| Q20 | Phase 1 server: DsProxyServer with an HTTP front end, an HTTP front end in every legacy server, or the new daemon directly (D3)? |
| Q21 | Should the service also terminate TLS itself, for sites that want encryption but no proxy? Cheap with cpp-httplib plus OpenSSL, but it puts certificate handling in LROSE code, which D1 set out to avoid. Leaning no: use the minimal Caddy config instead. |
