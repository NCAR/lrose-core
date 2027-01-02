# LROSE server layer upgrade – plan

Status: **DRAFT for iteration; open questions decided except Q5 and Q16.** Date: 2027-01-01. Branch: `server-devel`.

The findings behind this plan are in [ServerLayerReview.md](ServerLayerReview.md).
Section numbers such as "S1" refer to the security table in that document.

---

## 1. Goals and non-goals

### Goals

1. **Secure transport.**
   * HTTPS with real authentication and authorization.
   * Fix the critical findings (S1–S11) in the legacy code now, whatever the
     new design turns out to be.
2. **Self-describing requests; efficient metadata.**
   * Read and write **request details** in a text encoding (XML via TaXml,
     or JSON; to be decided, Q5) that can be logged, versioned and
     validated, instead of packed big-endian structs.
   * **Heavy metadata** in responses (MDV master, field and vlevel headers;
     Radx volume, sweep, ray and field components) stays in network-byte-order
     binary structs. A JSON rendering is optional, on request (D4, Q6).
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
   * Standard process supervision (systemd; containers deferred, Q16) and standard
     reverse proxies, instead of DsServerMgr spawning servers on demand.
   * Standard logging and health checks.

### Non-goals (for now)

* Rewriting the server-side compute logic of DsMdvServer: vertical sections,
  remap, composites, derived fields and climatology. That logic is reused as it
  is.
* Replacing MDV, Spdb or FMQ as storage formats.
* A browser display. The design should not rule one out, though: the optional JSON
  rendering of the metadata plus documented binary payloads make a
  JavaScript client feasible.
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
| U14 | Polar volume inventory and read/subset (Radx) | local files only | HawkEye (new), Lucid (native, Q14; today via lossy MDV) |
| U15 | TITAN storms and tracks | DsTitan (legacy), local titan_dp files | Lucid (local only), Rview |
| U16 | Push files to many hosts, atomically, with ldata update | DsFileDist → DsFCopyServer | RT systems |
| U17 | Static resources: maps, color scales, params | plain HTTP / local | Lucid, Jazz, CIDD |
| U18 | Data set inventory and monitoring | DataMapper (kept as is, Q13) | SysView, PrintDataMap |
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
  |  - authentication             |  HTTP Basic (Q1); mTLS, OIDC later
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
  |  /lrose/v1/dsmsg[/<backend>]  |  legacy DsMessage over HTTP (phase 1, via DsProxyServer)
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
* **LROSE code does no certificate handling (Q21).** The service never
  terminates TLS; wherever certificates are needed (server certificates,
  client certificates for mTLS, an internal CA), a proxy does it. Behind
  a proxy, the service trusts the identity headers the proxy sets. Without
  one, it authorizes by client network.
* Reasons: TLS and authentication are a security-critical commodity; sites
  already run nginx or Apache; and certificate management (ACME) comes for free.
* **Authentication scheme (answers Q1): HTTP Basic authentication at the
  proxy, over HTTPS**, for now.
  * One account per person or per machine (a field site pushing data home
    gets its own account), in an `htpasswd` file on the proxy. nginx,
    Apache and Caddy all check it with no extra modules. The proxy passes
    the account name in `X-Remote-User`, and the service's ACL gives read
    or write per directory prefix.
  * Each account's password is a **long random token** made by a small
    LROSE tool (`LroseToken`, working name), which also prints the
    `htpasswd` line. So Basic auth gives token strength with a scheme every
    proxy understands. Revoking an account is deleting its line.
  * Clients: libcurl reads credentials from `~/.netrc`; Java (Jazz) and
    Python support Basic auth natively.
  * Costs to accept: the tokens are shared secrets stored on client hosts
    (file permissions matter), and they do not expire unless rotated; the
    tool makes rotation quick.
  * Later, without changing LROSE: mTLS client certificates (checked by the
    proxy) where a site requires them, and OIDC/SSO through a gateway such
    as oauth2-proxy if a browser client appears. Both end in the same
    `X-Remote-User` header.
  * Closed systems without a proxy use the network ACL and no credentials
    (section 3.1).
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
    connections only from configured proxy addresses. If that link also
    needs encryption, a second proxy next to the service terminates it
    (or an ssh tunnel is used); the service itself still speaks plain
    HTTP.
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

**D3. The server uses cpp-httplib, an embedded HTTP/1.1 server library with
a thread pool (answers Q2).**
* **cpp-httplib** (header-only, MIT licence) was chosen over Boost.Beast,
  CivetWeb and Drogon, provided it does the job. It covers what the design
  needs:
  * plain HTTP/1.1 only, which is all the service speaks: TLS is the
    proxy's job (D1; decided in Q21), and the proxy can offer HTTP/2 to clients while
    talking HTTP/1.1 to the service;
  * listening on a Unix domain socket as well as TCP (D1);
  * streamed responses with chunked encoding, for bundle frames, batches
    and SSE (sections 4.3, 4.4, D6);
  * streamed request bodies, for large writes;
  * request size limits and read/write timeouts.
* **Limits to design around:**
  * **One pool thread per open connection.** Long-lived connections (SSE
    subscribers, FMQ and ray streams) each hold a pool thread for as long
    as they stay open. At LROSE's scale (tens of displays per server) a
    larger pool is enough. For more, put the streaming domains in their own
    instance (D9), with its own pool size.
  * **No WebSocket** is assumed. The plan uses SSE and chunked streaming
    only (D6).
  * **Per-request deadlines** (as opposed to per-read timeouts) are
    implemented in LROSE code.
  * **systemd socket activation** (D7) needs the server to adopt a socket
    it did not open. To verify; if cpp-httplib cannot, the units run the
    service continuously instead, which loses only start-on-demand.
  * **Security updates.** Pin the version in the tree and track upstream
    releases; the proxy in front reduces exposure in the external profile.
* If cpp-httplib turns out not to do the job, CivetWeb is the fallback:
  mature, C, with its own thread pool and WebSocket support.
* It replaces fork-per-connection `DsProcessServer` for the new endpoints.
  The HTTP side (connections, parsing, streaming the response) runs in the
  thread pool; the data work runs in a forked child (D10).

**D10. Data requests run in a forked child, one per request (answers Q4).**

Fork per request is kept from the legacy servers: a crash, leak or runaway
in a handler (a bad Radx file, an old Symprod translator, an MDV compute bug)
kills only that child. The parent and every other request carry on.

* **Fork from a single-threaded fork server, not from the threaded
  parent.** After `fork()` in a multi-threaded process, only the calling
  thread exists in the child, and any lock another thread held at that
  moment stays locked for ever: for example a logging mutex, or the HDF5
  global lock used by NetCDF-4. A child that then touches that library
  hangs. So:
  1. At startup, **before creating any threads**, the service forks a small
     **fork server** process. It loads the params and the Symprod translator
     plugins, then waits on a Unix socket pair.
  2. A pool thread that receives a data request passes the parsed request
     (JSON plus any upload) to the fork server.
  3. The fork server forks a **child per request**. The child is a clean,
     single-threaded copy: it runs the handler (HandleMdvx logic, Spdb get,
     a translator, a Radx read) and writes the response bundle frames back
     over its own socket pair, then exits.
  4. The pool thread streams those frames to the client as they arrive
     (section 4.4), so the extra hop does not delay the first frame.
* **If the child dies** (signal, non-zero exit, or EOF before the final
  frame), the pool thread reports the error: a `500` with a JSON error body
  if nothing was sent yet, or a final error frame if the stream had started.
  The crash is logged with the request id, the signal, and the request
  JSON, so it can be reproduced. Core dumps are optional.
* **Per-child limits**, set in the child before the handler runs:
  * a wall-clock deadline: the fork server kills (`SIGKILL`) a child that
    overruns it, which also ends slow-request abuse (S8);
  * `RLIMIT_AS` (memory) and `RLIMIT_CPU`;
  * a maximum number of concurrent children (like `max_clients` today);
    requests over the limit wait briefly, then get `503`.
* **Which requests fork.** Configurable per domain and operation. Default:
  * **forked:** MDV reads, vertical sections, time-height, writes; Spdb
    gets and puts; Symprod translators; Radx reads; file push;
  * **in a pool thread:** cheap or long-lived requests that do not decode
    data files: `/health`, `/metrics`, time lists served from an index,
    ldata queries, and the SSE, FMQ and ray streams. A crash in these paths
    is a bug in LROSE service code, not in data-dependent handler code.
* **Cost.** A fork is a copy-on-write page-table copy, around a millisecond
  for a process of this size, small next to a data read. Caches built
  inside a child are lost when it exits, exactly as in the legacy servers;
  state loaded once in the fork server (params, plugins) is shared.
* **The legacy servers and the v1 path** (DsProxyServer, D3) already fork per
  connection, so phase 1 keeps the same isolation.
* **Phase 1 is the exception. Decided (Q20): v1 is served by
  DsProxyServer.** The three options considered were:
  * **Via DsProxyServer (chosen).** DsProxyServer
    already accepts any request/reply DsMessage, takes the URL out of the
    message (translator included), and forwards it to the right legacy
    server. Only DsProxyServer gets an HTTP/1.1 front end; the legacy
    servers are unchanged and are reached over localhost. Because the
    translator travels inside the message, the path needs only an optional
    backend alias (Q19, phase 1). It needs:
    * a minimal, bounded HTTP/1.1 parser (one request per connection,
      `Content-Length` required, size limits) in place of `HttpSocket`;
    * an allow-list check on the protocol and translator from the message;
    * to forward only to configured backends, never to a host named in the
      message URL;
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

  DsProxyServer is the quickest route to HTTPS for every request/reply
  client, and the new daemon then takes over in phase 2. DsProxyServer
  retires in phase 6.

**D4. Requests use text; heavy metadata and payloads stay binary (answers
Q6).**
* **Request details** (what to read or write: search mode and times,
  fields, levels, limits, remap, encoding, write options) are text.
* **XML or JSON is decided later (Q5).** The examples in this document use
  JSON for illustration only; the same structure can be written in XML.
  * **XML with TaXml** is a strong option: it keeps things simple and
    readable, TaXml is already in the tree and used by these libraries (no
    new dependency), and XML is already the format of ldata, the Mdvx XML
    headers, Spdb aux XML and the RadxMsg metadata, so one encoding would
    cover everything.
  * **JSON** is what web tooling, Python, Java and JS consume natively, and
    a schema is easy to publish (JSON Schema, OpenAPI); it needs a new
    header-only library (nlohmann/json).
  * Whichever is chosen is also used for the bundle manifest and the
    optional text rendering of the metadata, so there is one text format
    on the wire. Where XML is already the storage format and JSON is
    chosen, the XML is carried as a string field.
* **Heavy metadata stays binary**, in network byte order (big-endian):
  * MDV: the 64-bit master, field and vlevel header structs, as defined in
    `Mdv/mdv/mdv_file.h` and used in MDV files today (the 32-bit headers are
    not sent). Chunk headers likewise.
  * Radx: the RadxMsg serialization of RadxVol, RadxSweep, RadxRay,
    RadxField and their metadata objects, hardened (S5) and written in
    network byte order, not writer-native.
  * Spdb: chunk headers as an array of a new 64-bit chunk-ref struct
    (64-bit times, offsets and lengths), since the wire removes the 32-bit
    limits.
* **Why binary here:** these structs are what the C++ code already holds in
  memory and writes to disk. Converting every header to and from text costs
  CPU and code on both ends, loses nothing in exchange for C++ clients, and
  would have to be kept in step with every header change. The MDV structs
  already carry a struct id and revision, so they identify themselves. Jazz
  already decodes the 64-bit MDV header structs.
* **JSON rendering is optional.** A request may ask for
  `"headers": "json"`. The server then also (or instead) renders the same
  structs as JSON, for Python, JavaScript, web and debugging. The default is
  `"binary"`. The JSON form is generated from the structs by one shared
  function per struct, so it cannot drift from the binary form.
* **The bundle manifest itself stays JSON**: it is small (status, errors,
  the part directory, `path_in_use`), and it is what makes the bundle
  self-describing.
* Library: TaXml for XML, or nlohmann/json for JSON (Q5).

**D5. A single response container, "LROSE bundle", used for every endpoint
that returns binary data.** See section 4.

**D6. Real-time uses streaming HTTP, not client polling.**
* Server-Sent Events (SSE) for notifications: ldata, new files, FMQ "data
  available".
* Chunked streaming for FMQ and ray data (no WebSocket; see D3).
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
  This removes the custom manager and S1 with it. (If containers are
  adopted later, Q16, they simply keep the services running.)
* The legacy DsServerMgr stays for legacy clients until phase 6. It gets the
  S1 fix in phase 0. DsProxyServer may serve as the phase-1 v1 endpoint
  (D3), then retires in phase 6.

**D9. One server binary; which domains run in which instance is
configuration (decided, Q3).**

`LroseDataServer --domains mdv,spdb,...` is a single executable, with an
in-process router. The shared machinery (HTTP, auth, ACLs, limits, logging,
bundles) lives in a library, `libs/lrosesvc`.

| | One daemon, everything in-process | One daemon per domain | **One binary, instances by config** |
|---|---|---|---|
| Deployment | simplest: one unit, one socket | one unit per domain | one unit for small sites; split for large ones |
| Crash isolation | a handler crash kills only its forked child (D10); a crash in the service's own threaded code takes down everything | confined to one domain | child-level always (D10); domain-level once split |
| Contention | heavy vertical sections compete with ldata notifications and FMQ streams | per-service `MemoryMax`, `CPUQuota` | as per-domain, once split |
| Workload mix | long-lived streams and short CPU-bound reads share one thread pool | each tuned separately | as per-domain, once split |
| Upgrades | one restart restarts everything | independent | independent, once split |
| Dependencies | links Mdv, Spdb, Radx, Titan and every translator | a site deploys only what it uses | one build; the site picks domains |

* **Small or closed sites** run one instance with every domain enabled.
* **Busy or real-time sites** split, typically into:
  * `mdv`: heavy compute, with its own child limits (D10);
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

**Decided (Q7): the new layer uses plain `https://` URLs, with request
options as query arguments. No custom scheme (no `mdvs://`) is introduced.**

* **New URLs are plain HTTPS URLs**, used directly in params files:
  `https://host[:port]/lrose/v2/<domain>/<dir relative to DATA_DIR>[?<args>]`,
  for example
  `https://radarhost/lrose/v2/mdv/radar/cart/kftg?compression=zstd&decimate=1200`.
  * The trailing query arguments carry per-URL options that params files
    set today through the legacy URL's `?args` (and some client options),
    using the names defined for the v2 request (section 4.2). A request
    made in code can still set or override any of them.
  * `http://` is allowed for closed systems without a proxy (section 3.1).
  * DsURL learns to parse these URLs, and DsLocator treats them as remote.
* **Existing URLs keep working, as a migration aid.**
  * A `mdvp:://host::dir` URL means the legacy protocol.
  * An environment switch, `LROSE_SERVER_TRANSPORT=legacy|http` (or a DsURL
    query arg), lets old params files use the new transport without being
    edited: with `http`, the client maps
    `mdvp:://host::dir` → `https://host/lrose/v2/mdv/dir` (or to the v1
    endpoint in phase 1). This follows the env-var approach used for MT
    compression. New params should use `https://` URLs directly.
  * **The scheme** is `https` by default. `LROSE_SERVER_MAP` can give a
    host a plain `http://` base URL (and port), for closed systems without
    a proxy (section 3.1).
* **Local behaviour does not change.** Plain paths and local `mdvp` URLs with
  no port still mean disk I/O.
* **Server base URL mapping** (when several hosts sit behind one proxy, or
  the service is not at `/lrose`): configured with `LROSE_SERVER_MAP`, a small
  file that maps host → base URL. It is used only for mapped legacy URLs;
  `https://` URLs already name their base.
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
  "return": {"format": "mdv-native", "headers": "binary"}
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
  "meta": { "path_in_use": "..." },
  "parts": [
    {"name": "master_hdr", "offset": 0, "length": 1024, "type": "mdv-master-hdr-64"},
    {"name": "DBZ_hdr", "offset": 1024, "length": ..., "type": "mdv-field-hdr-64"},
    {"name": "DBZ_vlevels", "offset": ..., "length": ..., "type": "mdv-vlevel-hdr-64"},
    {"name": "DBZ", "offset": ..., "length": 1843200, "type": "mdv-field",
     "encoding": "int16", "compression": "zstd", "byte_order": "big", "uncompressed_length": 7372800},
    ...
  ]
}
```

Header parts are fixed-layout binary structs in network byte order (D4). With
`"headers": "json"`, the manifest's `meta` also carries `"master"`,
`"fields"` and `"vlevels"` objects rendered from the same structs.

* **Why not HTTP multipart?** Multipart boundary scanning is slow for large
  binary parts and awkward in C++. The bundle header lets the client allocate
  buffers up front and read parts with no copying.
* **Why not plain DsMessage?** DsMessage has no self-describing directory,
  and its 32/64-bit duality has to be carried forward. The bundle is what
  DsMessage would be with a JSON directory and 64-bit parts only. Its
  structure is deliberately close to RadxMsg, which already has 64-bit
  offsets.
* **Byte order.** The frame header fields are little-endian. Header parts
  (MDV, Radx, Spdb structs) are always network byte order (D4). Data parts
  declare their byte order; the default is **network byte order** too. That
  matches MDV files, whose field data is stored big-endian, so the server
  can send stored, already-compressed field data without decompressing,
  swapping and recompressing it. Readers swap as they do today.
* **Streaming.** Each frame is complete in itself, so the server can send
  frames as they become ready (HTTP/1.1 chunked encoding or HTTP/2 data
  frames), and the client can use each one as it arrives. See the frame
  rules above (decided, Q8).
* **Transfer compression.** `Content-Encoding` (gzip or zstd) at the HTTP
  level, or per-part compression for data that is already stored compressed.
  The server never compresses twice.

### 4.5 Payload formats by data type

| Data | Default payload (C++ clients) | Interchange alternative (`Accept`) |
|---|---|---|
| MDV grid read | bundle: binary 64-bit MDV headers (network byte order; JSON optional) + one part per field (native encoding, per-part compression) | NetCDF-4/CF (the existing Mdv→Ncf conversion, with MT compression) |
| MDV write | bundle (same as read) | NetCDF-4/CF upload |
| MDV time list / time-height | JSON (times as ISO or epoch arrays) | – |
| Spdb get/put | bundle: binary 64-bit chunk-ref array (times, offsets, lengths, data_type, tag, compression; JSON optional) + one part holding the concatenated chunk bytes (opaque, as today) | JSON, for XML-typed chunks (e.g. station reports as XML) |
| Symprod | same as Spdb; the chunk bodies are Symprod binary (kept, Q9) | under investigation: GeoJSON (section 4.6) |
| Radx volume | bundle: RadxMsg-serialized volume, sweep and ray metadata in network byte order (JSON optional) + one part per field per sweep (native encoding) | CfRadial-1 / CfRadial-2 / FM301 NetCDF-4 (MT compression) |
| Radx ray stream | RadxMsg frames (hardened, with version and msgLen, network byte order) in a chunked stream | – |
| FMQ | a stream of frames `{json msg header}` + raw slot bytes | – |
| ldata | JSON (the ldata XML fields in JSON) | XML (as today) |
| TITAN | the titan_dp NetCDF day files as-is, plus a JSON index/commit info | later: a JSON subset for a time window |
| files (push) | the raw file body + JSON metadata in headers or a small manifest | – |

**NetCDF as a payload (Q10).** The bundle is the default for interactive
use; NetCDF-4 is for interchange and download.

* **Today** `Mdvx_ncf.cc` moves NetCDF through a temporary file in both
  directions: to make a buffer it writes
  `/tmp/Mdvx_writeToNcfBuf_<time>_<pid>.nc`, reads the whole file back and
  deletes it; to decode a received buffer it writes
  `/tmp/Mdvx_readFromNcfBuf_<time>_<pid>.nc` and translates that. So each
  transfer costs two disk writes and two whole-file reads. The predictable
  names in the shared `/tmp` are also a security problem (review S11).
* **Tested (netCDF 4.8.1):** the netCDF-C in-memory API works for
  NetCDF-4 with compression. `nc_create_mem()` + `nc_close_memio()` gives
  the file as a memory buffer, and `nc_open_mem()` reads one back, with no
  file opened at all. The trick of handing netCDF an anonymous file
  (`memfd_create` with a `/proc/self/fd/N` path) does **not** work: HDF5
  resolves the path and fails. So the new design needs no temporary files,
  but Ncxx and the MDV and Radx NetCDF readers and writers, which take
  paths, need memory variants, and the multi-threaded compression path
  (on `mdvfix-devel`) must be checked in that mode.
* **A NetCDF-4 file cannot be streamed.** HDF5 finishes its metadata only
  at close, so the server cannot send a response while writing it, and the
  client cannot decode a partial file. Each NetCDF response is all or
  nothing, with at least the whole file in memory on each end.
* **Hence the decision:** for an interactive plane read the bundle can send
  the first field while later ones are still being read, and Lucid can
  decode as data arrives. NetCDF can do neither, adds HDF5 overhead to each
  small request, and its decoding is serialized by the library lock in the
  displays. For downloads and interchange (Python/xarray users, archives),
  a whole file is what the user wants, so NetCDF-4 (CfRadial, CF) is
  offered through `Accept`, built in memory.

### 4.6 Symprod and GeoJSON (investigation)

**Decision (Q9):** Symprod stays binary for now. Lucid and Jazz already
render it, and the translators produce it. GeoJSON is to be investigated as
a later upgrade, mainly for web and GIS clients (QGIS, Leaflet,
OpenLayers, Python). It would be an additional output, never a replacement
for the binary form.

**Initial notes for the investigation.** Symprod is a *graphics* format: its
objects (`Symprod_typedefs.hh`) mix geographic and screen-space geometry,
with display styling. GeoJSON (RFC 7946) carries only geographic geometry
plus free-form properties, and has no standard styling. A first mapping:

| Symprod object | GeoJSON | Fit |
|---|---|---|
| `OBJ_POLYLINE` | LineString, MultiLineString (pen-up breaks), or Polygon when closed and filled; colour, width, line type and fill as properties | good |
| `OBJ_TEXT` | Point, with text, font, alignment and pixel offset as properties | good (the offset is screen space) |
| `OBJ_NAMED_ICON` | Point with the icon name | good, if the client has the icons |
| `OBJ_RECTANGLE`, `OBJ_ARC` | Polygon or LineString when sized in km; otherwise a Point with the pixel size as properties | partial |
| `OBJ_STROKED_ICON`, `OBJ_ICONLINE` | Point(s) with the pixel-space icon strokes as a property | poor: the shape is not geographic |
| `OBJ_BITMAP_ICON` | Point with the bitmap as a base64 property | poor |
| `OBJ_CHUNK` | no equivalent; omit, or carry as a base64 property | none |

Product-level items (the bounding box, detail levels, times, labels) become
`FeatureCollection` properties. Styling would follow a simple convention
(for example the Mapbox "simplestyle" property names) rather than a full
style language.

**Two approaches to compare:**
1. **Generic converter:** one Symprod → GeoJSON converter applied to the
   output of any translator. Covers every product at once, but loses
   screen-space icons and produces *drawing instructions* rather than
   data.
2. **Native GeoJSON per product:** for the main products (TITAN storms and
   forecasts, lightning, METARs and station reports, aircraft tracks),
   convert the Spdb *data* chunks directly to GeoJSON features with
   data-valued properties (storm speed, flash polarity, temperature).
   Web and GIS clients then do their own styling, which is what they
   expect. More work per product, but far more useful.

The likely outcome is approach 2 for a handful of products, with approach 1
as a fallback for the rest. The endpoint would be
`/lrose/v2/spdb/<dir>/geojson[/<product>]`, with
`Content-Type: application/geo+json`. This work belongs in phase 5, with
the first tranche of translators (section 6.2).

---

## 5. Client-side changes

### 5.1 Shared C++ transport: `libs/dsserver` → new `HttpClient`

* **New class `LroseHttpClient`**, built on libcurl:
  * connection pool per host, timeouts, cancellation hook, retry policy
    (reads only), proxy support from the standard `https_proxy` env var;
  * server certificates are verified by libcurl against the system CA
    bundle (or a CA file named in the config, for an internal CA). LROSE
    code does not inspect or manage certificates (Q21). A client
    certificate for mTLS is only passed through to libcurl as file paths,
    for sites whose proxy requires it;
  * credentials for **HTTP Basic auth** (D1, Q1) from `~/.netrc`, or from a
    netrc-format file named in `LROSE_NETRC`, which must be readable only by
    its owner (the client refuses it otherwise);
  * plain `http://` allowed (closed systems), but the client **refuses to
    send credentials or a client key over plain http**.
* **`DsClient::communicate*` stays the single point every request goes
  through.** It chooses between the legacy Socket path and the HTTP path per
  URL.
  * **Phase 1:** the HTTP path POSTs the existing DsMessage bytes to
    `/lrose/v1/dsmsg[/<backend>]`, served by DsProxyServer. This gives TLS
    and authentication to every request/reply client with no per-protocol
    work.
  * **Phase 2+:** each client class builds JSON requests and parses bundles
    itself: `DsMdvx` → `msg_json.cc`, `DsSpdb`, and so on.
* **DsFmq and DsLdataInfo** use their own sockets today and do not go through
  DsClient. They get streaming HTTP implementations (phase 3).

### 5.2 Per-library

* **Mdv (DsMdvx).** Serialize the Mdvx read/write request state to JSON.
  The field list is in the review, section 1.3, and in the Mdv client review
  notes. Parse the bundle into Mdvx fields, reusing the existing
  big-endian 64-bit header swap code from `DsMdvxMsg`. Keep `DsMdvxThreaded`, fixing the non-virtual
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
8. **Native Radx support for polar data (Q14).** Today Lucid gets CfRadial
   data through the MDV conversion (`_readRadx`), which puts the rays on a
   regular grid in azimuth (PPIs) or elevation (RHIs). That loses detail:
   the true ray angles and spacing, and the per-ray metadata. Instead:
   * read polar data with `RadxFile` (local) or `DsRadx` (remote, phase 4),
     selecting the sweep closest to the requested level, and keep the rays
     at their true angles;
   * render each ray as a polar beam at its real azimuth or elevation and
     width, as HawkEye does (`PolarBeam`). HawkEye's beam code is a
     candidate to move into a shared display library rather than copy;
   * transform gate positions into Lucid's map projection (radar location,
     beam height with the 4/3 earth model), so polar layers overlay
     Cartesian grids, maps and TITAN correctly;
   * keep the MDV path for Jazz and for sites that still point `mdvp:` URLs
     at CfRadial directories; the server-side conversion stays.

   Local native reads do not depend on the server work and can be done
   before phase 4. Vertical sections through polar data keep using the
   server's RHI-derived section code (`READ_VSECTION`) at first.

**HawkEye:**
1. Move archive reads off the GUI thread.
2. Allow an `https://` `archive_data_url` through DsRadx and DsRadxTimeList.
3. Read the selected sweep first, then the rest of the volume.
4. Add an `IwrfMomReaderHttps` (chunked stream) for remote real-time rays.
5. Add backoff when an FMQ reconnect fails.

**Jazz** (Java): see section 5.4.

### 5.4 Jazz

Jazz has its own Java implementation of the protocol. Review section 5.3 lists
what it uses and what would break it.

**Status (Q11, answered):** Jazz is still deployed, and stays a supported
client. We have the Jazz source and can change its server requests to use
the new protocols, so Jazz moves to v2 along with the C++ clients rather
than being held on the legacy protocol.

**Prerequisite: bring lrose-jazz up to date.** The newest Jazz code is in a
RAL CVS repository; `lrose-jazz` holds a 2022 sync. Before any protocol work:
1. Import the latest CVS code into `lrose-jazz` (a separate, upcoming task).
2. Re-check review section 5.3 against it: the messages and parts used, the
   transports, the bugs listed, and the configs. The review was done on the
   2022 sync.
3. Note the Java version Jazz targets. It decides whether the v2 transport
   can use `java.net.http.HttpClient` (Java 11+: HTTP/2, TLS, timeouts) or
   must stay on `URLConnection`.

**Legacy protocol changes that must not happen while deployed Jazz jars
still use the legacy protocol:**
* changing the 64-byte DsMsg header or the 24-byte part header;
* dropping the `_64` MDV parts;
* using bzip2 anywhere in a reply.

**Migration path:**
1. **Phase 1, the cheapest step.** Jazz's tunnel path already POSTs a
   DsMessage with `Content-type: application/dsmessage` through
   `URLConnection`, which handles `https://` transparently. The changes
   needed are:
   * route on the URL path (`/lrose/v1/dsmsg[/<backend>]`, phase 1)
     instead of the User-Agent header;
   * remove the hard-coded `http://` for `use_http`;
   * stop using port-0 DsServerMgr lookups.

   The phase-1 server could also accept the legacy tunnel form (backend in
   User-Agent) for unmodified Jazz jars, but only for an allow-listed set of
   backends.
2. **Phase 2, with the C++ clients.** Add a v2 transport as a second branch
   in `Communicator._sendRequestMsg`. It builds the JSON request and maps v2
   bundles back into the existing `*ReplyMsg` accessors, so nothing above
   that layer changes. This is practical because of the Q6 decision (D4):
   * MDV headers arrive as the 64-bit big-endian structs that Jazz already
     decodes;
   * MDV field payloads keep the MDV per-plane encoding and compression,
     which Jazz also already decodes;
   * only the request side and the bundle framing are new Java code.

   Jazz requests only the compressions it can decode (gzip or zlib, or none)
   in the JSON `encoding` and in `Accept-Encoding`. Adding zstd would need a
   Java library (zstd-jni) and is optional.
3. **Fix the Jazz bugs from review section 5.3 on the way:** the duplicate
   part IDs (`CHUNK_HEADER_FILE_PART_64`, `CLIMO_DATA_RANGE_PART_64`) and the
   swapped connect and read timeouts.
4. **Deployment.** Jazz is distributed with the Getdown auto-updater, so an
   updated jar reaches deployed users without a manual reinstall. The legacy
   protocol and the legacy tunnel form are therefore needed for Jazz only
   through a transition period, not indefinitely (D8, phase 6).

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
    * All the translators stay in the plan (Q12), in priority order; see
      section 6.2.
  * FMQ: the local `Fmq` API, with a reader cursor per stream.
  * Ldata: local `LdataInfo`, with inotify on `_latest_data_info.*` for SSE
    fan-out.
  * Radx: RadxFile + RadxTimeList (new), with the MT decompression read path.
  * Files: the receiving end of the DsFileDist replacement (section 6.1).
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

  There is no override. If containers are used (deferred, Q16), they must
  run as a non-root user.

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
* **DataMapper stays a separate app (Q13).** It is very useful for
  monitoring the state of a real-time system, and is kept as it is: an app
  that collects registrations and can be queried for summaries
  (PrintDataMap, SysView). It is **not** built into `LroseDataServer`, and
  no `/datamap` endpoint is added.
  * Registrations keep coming from `LdataInfo` writes through `DmapAccess`,
    including writes the new service makes on behalf of clients (ldata,
    file push, MDV and Spdb writes), as DsLdataServer and DsFCopyServer do
    today.
  * DataMapper keeps its own protocol on port 5434, with the same rule as
    procmap: **local registration, open requests for status** (phase 0,
    S10). PrintDataMap and SysView can query it from any host in the
    system, directly on its port; it is not routed through the proxy. It
    already inherits the privilege check from `DsThreadedServer`, and the
    phase 0 message hardening (S2, S3) covers its parsing.
  * Worth fixing while there (review section 3): the registration throttle
    in `DsLdataInfo`, which never takes effect because a new `DmapAccess`
    is created for every write.

### 6.1 Replacing DsFileDist and DsFCopyServer (answers Q15)

DsFileDist and DsFCopyServer are exactly the kind of service that draws the
attention of cyber-security staff: an unauthenticated, unencrypted,
custom binary protocol that **writes files** on the receiving host, to
absolute paths unless `-secure` is set (S7), trusting a 32-bit size from the
wire. The replacement keeps what the pair does well and fixes the rest.

**What must be kept (review section 1.6):**
* watching directories for new data (through `_latest_data_info`) and
  pushing each new file to many hosts;
* the age-based overwrite rule;
* atomic delivery: a temporary file renamed into place, so readers never see
  a partial file;
* regenerating `_latest_data_info` on the receiving host, so triggers fire
  there, plus the DataMapper registration.

Three options are considered. **rsync over ssh is preferred**; the other two
suit particular sites.

#### Option A (preferred): rsync over ssh, driven by `LroseFileDist`

rsync is standard, maintained, and already trusted by security staff, and
ssh brings encryption and per-host key authentication. rsync already writes
to a hidden temporary name and renames it into place, so delivery is
atomic, and it sends only what changed.

* **Sender: a new app, `LroseFileDist`** (working name), replacing
  DsFileDist. It keeps DsFileDist's logic and hands the transfer to rsync:
  * watches directories as DsFileDist does (ldata, with inotify or
    polling), and applies the age-based overwrite rule before sending;
  * keeps **one persistent queue per destination, on disk**, so an outage
    delays delivery but loses nothing; retries with backoff;
  * runs `rsync` over `ssh` per file or per batch, reusing one ssh
    connection per destination (`ControlMaster`), with optional
    compression;
  * logs each delivery (file, destination, size, time) for audit.
* **Receiver: no LROSE server at all.**
  * ssh accepts the sender's key, restricted in `authorized_keys` to a
    forced command that allows rsync into the destination tree only
    (`rrsync`, shipped with rsync), with no shell, no port forwarding and no
    pty.
  * `InputWatcher` watches the destination directories (inotify, ignoring
    rsync's hidden temporary files) and runs `LdataWriter` for each new
    file, so `_latest_data_info` is regenerated, triggers fire, and
    DataMapper gets the registration.
  * The receiving account is an ordinary user with write access to
    DATA_DIR only.
* **Limits:** the receiver needs an ssh daemon that accepts the senders;
  some sites restrict inbound ssh. rsync cannot pass metadata, so the data
  time for ldata must be worked out on the receiver, from the file name or
  the file's modification time, and given to `LdataWriter` with `-ltime`.
  `LdataWriter` does not parse file names itself, so a small wrapper (or a
  new `InputWatcher` option) is needed.

#### Option B: HTTPS push (or pull) over the v2 service

For sites that do not allow inbound ssh, or that want everything on one
HTTPS endpoint behind the proxy.

* **Receiver:** a `/lrose/v2/files/<dir>/<name>` endpoint (`PUT`) in
  `LroseDataServer`, in a forked child (D10), inside the path sandbox, with
  size limits.
  * Write access must be explicit: each sending host is authenticated with
    its own Basic-auth account at the proxy (D1; or an mTLS client
    certificate checked by the proxy, never by LROSE code) and authorized
    for write
    by directory prefix in the ACL; without a matching rule it refuses. In
    the closed profile the network ACL does the same by sender address.
  * Writes a temporary file in the destination directory, `fsync`s it,
    checks the size and an optional SHA-256 digest, renames it into place
    and writes ldata (data time and writer sent as request metadata).
  * Applies the age-based overwrite rule (`409` when it refuses), and is
    idempotent: the same name and digest returns success without
    rewriting.
* **Sender:** `LroseFileDist` with an HTTPS transport (libcurl) in place of
  rsync; same queue, retries and audit log.
* **Pull mode.** Security staff generally prefer a receiver that *pulls*,
  because then no host exposes a write endpoint. `LroseFileDist` can run as
  a puller: it subscribes to the source's ldata notifications
  (`/lrose/v2/ldata/<dir>/events`, D6), fetches each new file with a
  read-only `GET`, and writes it locally with the same atomic rename and
  ldata update. Pull suits a home base fetching from a server it can reach;
  push is still needed from field sites behind NAT or outbound-only
  firewalls.

#### Option C: Unidata LDM

The LDM is Unidata's mature, widely deployed system for distributing data
products: a product queue on each host, push (`FEED`) or pull (`REQUEST`)
between hosts, fan-out through relays, and `pqact` to file products and run
commands on arrival. Many sites, and LROSE users, already run it for
NEXRAD and other feeds, and LROSE already ingests from it
(`superResNexradLdmUnzip`).

* **Fit:** a good choice where a site already runs LDM, or where the
  products also need to reach the wider LDM community. On the receiving
  side, a `pqact` `FILE` action writes the product and an `EXEC` action runs
  `LdataWriter`. On the sending side, `pqinsert` (called from
  `LroseFileDist` or an `InputWatcher` script) inserts new files.
* **To check before recommending it:**
  * security: LDM authorizes by host name or address (`ALLOW`/`ACCEPT`) and
    has no encryption or per-user authentication of its own, so on open
    networks it needs a VPN or ssh tunnel; security staff may still find
    it acceptable as a known, maintained package;
  * privilege: its default port, 388, is below 1024, so `ldmd` needs
    privilege to bind it unless it is configured for an unprivileged port
    (the LROSE rule in goal 7 applies to our servers, but sites will ask
    the same question of LDM);
  * products are keyed by an identifier, not a path, so the `pqact`
    patterns have to rebuild the directory layout; and it adds an
    external dependency.

#### Choosing

| | A: rsync over ssh | B: HTTPS push/pull | C: LDM |
|---|---|---|---|
| Transport security | ssh: encryption, per-host keys | TLS, mTLS or tokens per host | none built in; host ACLs; tunnel if needed |
| Receiver runs | sshd + `InputWatcher` | `LroseDataServer` | `ldmd` + `pqact` |
| Inbound port on receiver | 22 | 443 (proxy) | 388 |
| Pull mode | yes (rsync from the source) | yes (ldata events + GET) | yes (`REQUEST`) |
| Fan-out, queue, age rule | `LroseFileDist` | `LroseFileDist` | LDM (queue, relays); age rule in scripts |
| New LROSE code | `LroseFileDist` | endpoint + `LroseFileDist` | glue only |

**Recommendation:** build `LroseFileDist` with rsync over ssh (A) as its
default transport. Add the HTTPS transport (B) where inbound ssh is not
allowed; it can share the queue and watch logic. Document LDM (C) for sites
already in the LDM world.

**Migration.** DsFileDist/DsFCopyServer stay available during the
transition, restricted to internal networks with `-secure` on. They retire
in phase 6.

### 6.2 Symprod translators: priorities (answers Q12)

As with Spdb, **every Symprod translator stays in the plan**. They are
upgraded in priority order, and the ones no longer used may drop off the
list over time, rather than being removed now.

There are 22 translators in the tree: 21 in `apps/dsserver` and
`BasinGenPt2Symprod` in `apps/hydro`.

**First tranche** (upgraded first: plugins for the new service,
hardening, 64-bit times):

| Translator | Notes |
|---|---|
| `Metar2Symprod` | Surface observations. Also to be copied to a new app, **`WxObs2Symprod`**, that reads the newer `WxObs` chunks (rapformats `WxObs`) instead of the legacy `station_report_t`. `Metar2Symprod` stays for existing data. |
| `Ltg2Symprod` | Lightning |
| `Tstorms2Symprod` | TITAN storms and forecasts |
| `SunCal2Symprod` | Sun calibration |
| `Rhi2Symprod` | RHI locations |
| `AcTrack2Symprod` | Aircraft tracks |
| `SigAirMet2Symprod` | SIGMETs and AIRMETs |
| `GenPoly2Symprod` | Generic polygons |
| `GenPt2Symprod` | Generic points |

**Later tranches**, in an order to be set, as needed: `Acars2Symprod`,
`BasinGenPt2Symprod`, `Bdry2Symprod`, `FltPath2Symprod`,
`GenPtField2Symprod`, `HydroStation2Symprod`, `IcingAirmet2Symprod`,
`Mad2Symprod`, `Pirep2Symprod`, `PosnRpt2Symprod`, `TrecGauge2Symprod`,
`Vergrid2Symprod`, `WxHazards2Symprod`.

* Until a translator is upgraded, it keeps running as a legacy server
  (reached through v1, D3), so nothing is lost in the meantime.
* The first tranche is also where the GeoJSON investigation (section 4.6)
  starts: native GeoJSON for lightning, storms, observations and aircraft
  tracks.
* Known issue to fix on the way: `IcingAirmet2Symprod`'s default port
  clashes with `Tstorms2Symprod`'s (review section 3).

---

## 7. Phased roadmap

Each phase can be released on its own, and each keeps the legacy path working.

### Phase 0 – Harden the legacy layer

No protocol change. Do this first, in small commits.

* **Jazz (separate repository):** import the latest Jazz code from RAL CVS
  into `lrose-jazz`, and re-check review section 5.3 against it (section
  5.4). Needed before any Jazz protocol work in phase 1 or 2.

* ~~**Unprivileged-only startup** in DsProcessServer and ProcessServer~~ –
  **done** (section 6). Remaining: add the call to the standalone socket
  servers listed there.
* **S1 – done (on `server-devel`).** DsServerMgr now:
  * starts only servers in the DsLocator table (new
    `DsLOCATOR::isKnownServer()`), whose names are plain program names
    (letters, digits, `_`, `-`), and never the infrastructure or placeholder
    entries in that table (`DsServerMgr`, `DataMapper`, `procmap`,
    `servmap`, `CSpareServer`, `DSpareServer`, `spare_*`); other requests
    get `SERVICE_DENIED` and a warning in the log;
  * no longer runs `system("snuff ...")`. A stale server (this user's
    process with the same executable and `-port N` that did not answer the
    ping) is found through `/proc` and sent `SIGTERM`, then `SIGKILL` after
    a second. On non-Linux systems this step is skipped.

  Tested with a hand-made client against the old and new binaries: the old
  one ran an injected command and started `procmap`; the new one refused
  both, still started `Tstorms2Symprod`, and killed a fake hung server.
  Not changed: DsServerMgr still forks from a multi-threaded process
  (review section 3); `IcingAirmet2Symprod` is not in the DsLocator table,
  so the manager cannot start it, as before.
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
* **S11:** replace the predictable `/tmp` names in `Mdvx_ncf.cc` with
  `mkstemp()` in a private directory (`$TMPDIR` if set); later, the netCDF
  memory API removes the temporary files altogether (section 4.5).
* **S10, procmap and DataMapper (Q13, Q18) – done (`44a15456f`, plus
  `8949a4909` removing `PROCMAP_HOST`).**
  **Rule: local registration, open requests for status.** Only processes
  on the same host may register with (or unregister from, or delete from)
  procmap and DataMapper, but `print_procmap`, `PrintDataMap`, SysView and
  the auto-restart scripts may query them from any host, so that all the
  hosts of a complex system can be monitored from one point.
  * Both servers keep listening on all interfaces, so remote queries work
    as before.
  * A registration is accepted only if the peer address is loopback
    (127.0.0.0/8, `::1`) or one of this host's own interface addresses. A
    TCP peer address cannot be forged without completing the handshake,
    so this reliably separates local processes from remote ones. New
    toolsa function: `SKU_peer_is_local()`; new accessor
    `Socket::getSd()`.
  * procmap: `PROCMAP_REGISTER` and `PROCMAP_UNREGISTER` from a remote
    peer get `PROCMAP_FAILURE` and a warning in the log. `GET_INFO` and
    `GET_INFO_RELAY` are answered as before.
  * DataMapper: `REG_LATEST_DATA_INFO`, `REG_STATUS_INFO`,
    `REG_DATA_SET_INFO`, `REG_FULL_INFO` and `DELETE_INFO` from a remote
    peer get an error reply and a warning in the log. Requests for info,
    including relayed requests, are answered as before.
  * DmapAccess already sends registrations to `localhost`, and SyncDataMap
    registers into its local DataMapper, so DataMapper clients need no
    change.
  * **`PROCMAP_HOST` and `PROCMAP_HOST2` are removed** (`8949a4909`). With
    local-only registration they no longer meant anything. PMU now always
    registers and unregisters with the procmap on `localhost`; if none is
    running, the connection is refused at once and nothing else happens.
    `print_procmap -host`, `ProcmapListKill.py` and `procmap_list_kill`
    default to this host, and `auto_restart -m` is unchanged.
    `PROCMAP_DIR` is unchanged.
  * Tested, using an unprivileged network namespace as the remote host:
    registrations from this host (through `localhost` and through the
    host's own address) were accepted; registrations from the remote
    namespace were refused and logged; `print_procmap -host` and
    `PrintDataMap -host` from the remote namespace worked.
  * **Compatibility, for the release notes:**
    * registering with a procmap on *another* host no longer works, and
      the `PROCMAP_HOST`/`PROCMAP_HOST2` variables that selected it are no
      longer read. Monitor remote hosts by querying their procmap;
    * processes now register with the local procmap even where
      `PROCMAP_HOST` used to be unset to stop them registering (batch
      runs, tests). This is harmless: one refused local connection per
      registration interval, or an extra entry if a procmap is running;
    * leftover `setenv PROCMAP_HOST ...` lines are ignored. Project
      scripts that pass `auto_restart -m $PROCMAP_HOST` still work while
      the variable is set, but should be changed to `-m localhost`.
    * A first version of this fix bound procmap to loopback only; it was
      replaced by this rule before being committed.
* **Bugs:**
  * the DsFmq NULL socket and reconnect;
  * DsClient not retrying a write after it has been sent;
  * the `*Threaded` non-virtual overrides;
  * RapDataDir with an empty DATA_DIR.
* **Lucid:** narrow the lock scope; stale tunnel defaults.
* **Tests:** a small fuzz harness (libFuzzer) for `DsMessage::disassemble`,
  `DsSpdbMsg`, `DsFmqMsg`, `DsMdvxMsg` and `RadxMsg::disassemble`.

### Phase 1 – HTTP(S) transport for the existing protocol ("v1")

* Server: **DsProxyServer with an HTTP/1.1 front end (Q20)**, behind the
  reverse proxy. It accepts a DsMessage body and returns a DsMessage body
  (`application/vnd.lrose.dsmsg`).
* **Path (decided, Q19): `/lrose/v1/dsmsg[/<backend>]`.**
  * The protocol (`mdvp`, `spdbp`, `titanp`, `fcopyp`) and the
    **server-side translator** (`spdbp:Xxx2Symprod`, which Lucid and Jazz
    depend on) are taken from the URL inside the DsMessage, as
    DsProxyServer does today, and checked against an allow-list. They are
    not repeated in the path.
  * `<backend>` is an alias defined in DsProxyServer's params, mapping to a
    host where the legacy servers run, for when one gateway fronts several
    hosts. Without it, the default backend (normally localhost) is used.
    The host named inside the message is never used to choose where to
    forward.
  * Example: `https://gateway/lrose/v1/dsmsg/radar1`, carrying a message
    for `spdbp:Rhi2Symprod://radarhost::spdb/rhi`.
  * On the client, a mapped legacy URL reaches the right gateway and
    backend through `LROSE_SERVER_MAP` (host → `https://gateway/lrose/v1/dsmsg/<backend>`).
* **v1 is kept (Q17)** as the way to get started: it brings HTTPS and
  authentication to all the request/reply clients before any per-protocol
  work, and serves unmodified Jazz jars during their transition.
* `ldatap` and `fmqp` are stateful and are not in v1; see D8.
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
* DataMapper is unchanged (Q13).

### Phase 4 – Radx service

* `/radx/<dir>/times`, `/radx/<dir>/read`, `/radx/<dir>/meta`, `/fmq/<q>/rays`.
* `DsRadx` and `DsRadxTimeList`.
* HawkEye remote archive and remote real-time (HTTPS ray stream).
* Lucid remote polar reads through `DsRadx` (Q14; local native reads can
  come earlier, section 5.3).

### Phase 5 – TITAN, file distribution, Symprod review

* Remote titan_dp for Lucid.
* File distribution (section 6.1): `LroseFileDist` with the rsync-over-ssh
  transport first. It depends on none of the new server work, so it can be
  done at any time, even in phase 0, for sites where DsFileDist is a
  security concern. The HTTPS transport and `/files` endpoint follow the
  phase 2 service (pull mode needs the phase 3 ldata notifications).
  Document the LDM option.
* Upgrade the first tranche of Symprod translators, including the new
  `WxObs2Symprod` (section 6.2); the later tranches follow as needed.
* Investigate GeoJSON output (section 4.6): try the generic converter and
  native GeoJSON for one or two products, then decide.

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
  * external: nginx with Let's Encrypt, Basic auth with an `htpasswd` file
    and the `LroseToken` tool, header stripping, systemd units;
  * single-instance and split-instance layouts (D9);
  * the primary target is a normal install (the LROSE build, with systemd
    units); container images are deferred (Q16).
* **Rollout.** Dual stack, with legacy ports firewalled to internal networks as
  soon as phase 1 is deployed.

---

## 9. Open questions

| # | Question |
|---|---|
| Q1 | ~~Authentication scheme(s) to support first?~~ **Decided, for now:** HTTP Basic authentication at the proxy, over HTTPS, with long random tokens as passwords, one account per person or machine (D1). mTLS and OIDC can be added at the proxy later. |
| Q2 | ~~Embedded HTTP server library?~~ **Decided (D3):** cpp-httplib, if it does the job; CivetWeb as the fallback. To verify: socket activation. |
| Q3 | ~~One daemon for everything vs one per domain?~~ **Decided (D9):** one binary, with the domains per instance set by configuration; combined for small sites, split for busy ones. |
| Q4 | ~~Fork per request or thread pool?~~ **Decided (D10):** fork per request, for crash isolation, from a single-threaded fork server; cheap and streaming requests stay in pool threads. |
| Q5 | Text encoding for requests and the manifest: XML (TaXml) or JSON (nlohmann/json)? **Deferred.** TaXml is favoured for simplicity and readability (D4). |
| Q6 | ~~JSON or binary for metadata in responses?~~ **Decided (D4):** request details in text (JSON or XML, Q5); heavy metadata (MDV headers, Radx components, Spdb chunk refs) in network-byte-order binary structs, with JSON rendering optional on request. |
| Q7 | ~~URL mapping?~~ **Decided:** plain `https://` URLs with query arguments for options; no custom scheme. The env switch stays only as a migration aid for old `mdvp://`-style URLs (section 4.1). |
| Q8 | ~~Streamed responses: manifest first or trailing manifest?~~ **Decided (section 4.4):** every frame has its manifest first; streams are sequences of frames. |
| Q9 | ~~Symprod binary only, or add GeoJSON?~~ **Decided:** keep Symprod binary for now; investigate GeoJSON as a later, additional output (section 4.6, phase 5). |
| Q10 | ~~NetCDF-4 or the bundle as the default payload?~~ **Decided:** the bundle for interactive use; NetCDF-4 for interchange and download, built in memory with the netCDF-C memory API (tested), never through temporary files (section 4.5). |
| Q11 | ~~Jazz: still deployed?~~ **Answered:** yes, still deployed. The latest code will be imported from RAL CVS into lrose-jazz (upcoming task), and Jazz's requests will be upgraded to the new protocols (section 5.4). |
| Q12 | ~~Which Symprod translators are still needed?~~ **Decided:** all stay in the plan, upgraded in priority order; the first tranche is Metar (plus a new WxObs2Symprod), Ltg, Tstorms, SunCal, Rhi, AcTrack, SigAirMet, GenPoly and GenPt (section 6.2). |
| Q13 | ~~DataMapper: keep, replace or retire?~~ **Decided:** keep DataMapper as a separate monitoring app, queried for summaries from any host; registrations only from local processes (section 6, phase 0 S10); not built into the new server. |
| Q14 | ~~Lucid polar data via MDV or native Radx?~~ **Decided:** add native Radx support to Lucid; the MDV conversion regularizes the azimuths (PPI) or elevations (RHI) and loses detail (section 5.3). |
| Q15 | ~~File distribution?~~ **Decided:** replace DsFileDist/DsFCopyServer with a new `LroseFileDist`, using rsync over ssh by default, an HTTPS transport where inbound ssh is not allowed, and LDM documented as an option (section 6.1). |
| Q16 | Packaging: container images for servers? **Deferred.** The plan targets a normal install with systemd units; nothing in the design depends on containers, so images can be added later if a need appears. |
| Q17 | ~~Skip v1 and go straight to v2?~~ **Decided:** keep v1, as the way of getting started (phase 1). |
| Q18 | ~~procmap: in scope?~~ **Decided:** procmap stays as it is, a simple local service for the reliability layer, outside the upgrade. Rule, shared with DataMapper: local registration, open requests for status (phase 0, S10; review S10). |
| Q19 | ~~The v1 path form?~~ **Decided:** `/lrose/v1/dsmsg[/<backend>]`; protocol and translator come from the URL inside the message, checked against an allow-list; `<backend>` is an alias configured in DsProxyServer (phase 1). |
| Q20 | ~~Which server hosts v1 in phase 1?~~ **Decided:** DsProxyServer with an HTTP/1.1 front end (D3). |
| Q21 | ~~Should the service terminate TLS itself?~~ **Decided:** no. No certificate handling in LROSE code; where certificates are needed, use a proxy (D1). Sites that want encryption without a full proxy use the minimal Caddy config (section 3.1). |
