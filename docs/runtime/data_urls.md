# LROSE DATA URLS

LROSE applications locate data with URLs of their own form. They are
not web URLs. The same URL can read data from local disk or from a data
server (DsMdvServer, DsSpdbServer and so on), depending on how it is
written. The parsing is in `libs/didss/src/DsURL`, and the decision to
contact a server is in `libs/dsserver/src/DsLocator`.

--------------------------------------

## FORM

```
protocol:server_name:param_name//host:port:directory?args
```

For example:

```
mdvp:://localhost::mdv/radarCart/kftg
mdvp:://myhost::/data/project/mdv/radarCart/kftg
spdbp:Ltg2Symprod:test//myhost::spdb/ltg
mdvp:://localhost:0:mdv/relief
```

Every delimiter must be present, even when a part is empty: the colon
after the protocol, the colon after the server name, `//` after the
param name, and the colons after the host and the port. A string with
no colon at all is a plain path, read from local disk.

| Part | Meaning |
| --- | --- |
| `protocol` | The kind of data: `mdvp` (MDV gridded data), `spdbp` (SPDB point and product data), `titanp` (Titan storm data); also `fmqp`, `filep`, `ldatap`. It must end in `p`. |
| `server_name` | Optional. The server to use. If missing, it is inferred from the protocol (`mdvp` to DsMdvServer, `spdbp` to DsSpdbServer, `titanp` to DsTitanServer). Set it to use another server for the protocol, such as a `2Symprod` server (`spdbp:Ltg2Symprod:...`), which translates stored data into display products. |
| `param_name` | Optional. Names a parameter file for the server; see [Server parameter files](#server-parameter-files). |
| `host` | The data host. If missing, `localhost` is assumed. |
| `port` | Optional. If missing, the server's well-known port is used; see [Ports](#ports). `0` forces server access on the well-known port. |
| `directory` | The data directory; see [Directories](#directories). |
| `args` | Optional `name=value` pairs joined by `&`, for forwarding through a tunnel or proxy (`tunnel_url`, `proxy_url`, `forward_url`). |

Some applications add a field or product name after the URL. For
example, CIDD accepts `landuse_url` and `terrain_url`, and Lucid
`background_url` and `terrain_url`, as `URL&field_name`. That suffix belongs to the application, not to the
URL.

--------------------------------------

## LOCAL OR SERVER ACCESS

A request is read directly from local disk, with no server, only if
all of these are true:

* the host is local (`localhost`, empty, or a name or address of this
  machine);
* the port is missing;
* no server name is given;
* no param name is given.

Otherwise the request goes to a server. That happens if:

* a param name is given;
* a server name is given;
* the host is not local;
* the host is local but a port is given, including `0`.

The port decides how the server is reached:

| Port | Action |
| --- | --- |
| missing | Server access only if one of the conditions above requires it; then the well-known port, through DsServerMgr. |
| `0` | Server access is forced. The well-known port is looked up, and DsServerMgr is asked to start the server if needed. Use this to test a server on the local host. |
| `default` | Server access is forced, on the well-known port, without contacting DsServerMgr: the server must already be running. |
| a number | Server access on that port, as given. |

--------------------------------------

## SERVERS AND DsServerMgr

DsServerMgr runs on each data host, on port 5435. A client that needs
a server asks DsServerMgr, which starts the server named by the URL if
it is not already running. Starting DsServerMgr is enough; the other
servers start as they are needed:

```
DsServerMgr >& /dev/null &
```

The servers run as the user who started DsServerMgr, and inherit its
environment, including `DATA_DIR`, `RAP_DATA_DIR`, `DS_PARAMS_DIR` and
`LD_LIBRARY_PATH`.

--------------------------------------

## PORTS

The well-known ports are in the table in
`libs/dsserver/src/include/dsserver/DsLocator.hh`. The main ones are:

| Server | Port | Protocol |
| --- | --- | --- |
| DsServerMgr | 5435 | |
| DsMdvServer | 5440 | `mdvp` |
| DsSpdbServer | 5441 | `spdbp` |
| DsFmqServer | 5443 | `fmqp` |
| DsTitanServer | 5446 | `titanp` |
| `*2Symprod` servers | 5450 and up | `spdbp` |

The ports are offsets from a base port of 5430. To run a second set of
servers on one host, set the environment variable `DS_BASE_PORT`; every
port then moves by the difference between `DS_BASE_PORT` and 5430. The
clients and the servers must use the same value.

--------------------------------------

## DIRECTORIES

The directory part is resolved on the machine that reads the data: the
client for local access, or the server's host for server access.

* A directory starting with `/` or `.` is used as given.
* Any other directory is relative to `$RAP_DATA_DIR`, or `$DATA_DIR` if
  that is not set, or the current directory if neither is.

So `mdvp:://myhost::mdv/radar` reads `$DATA_DIR/mdv/radar` as the
server on `myhost` sees it.

--------------------------------------

## SERVER PARAMETER FILES

A server can take parameters for a request from a file in the data
directory. The server looks for the file named:

```
_<server_name>.<param_name>
```

For example, with `mdvp::test//myhost::mdv/radar`, DsMdvServer looks
for `$DATA_DIR/mdv/radar/_DsMdvServer.test`. If the file is not in the
data directory, the server looks in `$DS_PARAMS_DIR`, if set.

* If the param name starts with `/`, it is a full path to the file.
* If no param name is given and the request reaches a server anyway,
  the server looks for `_<server_name>.params`, for example
  `_DsMdvServer.params`.
* If no file is found, the server uses the parameters it was started
  with.

The parameters are those the server prints with `-print_params`. For
DsMdvServer they cover, for example, field renaming, climatology and
derived fields.
