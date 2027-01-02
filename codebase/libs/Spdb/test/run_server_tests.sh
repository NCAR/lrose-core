#!/bin/bash
#
# run_server_tests.sh - run SpdbTestServer against live DsSpdbServers
#
# Starts three DsSpdbServers on localhost (plain, secure, and a
# no_threads forwarding server), runs SpdbTestServer, and stops the
# servers it started.
#
# Usage: run_server_tests.sh [bin_dir] [test_exe] [base_port]
#   bin_dir:   dir holding DsSpdbServer (default ~/lrose/bin;
#              for a -devel install, e.g. ~/lrose-spdb/bin)
#   test_exe:  SpdbTestServer executable (default: next to this script
#              in the build tree, else in bin_dir)
#   base_port: first of 3 ports (default 15551)
#
# The servers are given explicit ports and instances, so they do not
# use or disturb a running DsServerMgr.

set -u

binDir=${1:-$HOME/lrose/bin}
testExe=${2:-$(dirname "$0")/SpdbTestServer}
basePort=${3:-15551}
port1=$basePort
port2=$((basePort + 1))
port3=$((basePort + 2))

if [ ! -x "$binDir/DsSpdbServer" ]; then
  echo "ERROR - no DsSpdbServer in $binDir" >&2; exit 2
fi
if [ ! -x "$testExe" ]; then
  echo "ERROR - no test executable: $testExe" >&2; exit 2
fi

work=$(mktemp -d "${TMPDIR:-/tmp}/SpdbTestServer.XXXXXX")
export DATA_DIR=$work/data
mkdir -p "$DATA_DIR"
pids=()
cleanup() {
  for pid in "${pids[@]}"; do kill "$pid" 2>/dev/null; done
  wait 2>/dev/null
  rm -rf "$work"
}
trap cleanup EXIT

# params for the forwarding server

"$binDir/DsSpdbServer" -print_params > "$work/fwd.params" 2>/dev/null
sed -i -e 's/^forward = FALSE;/forward = TRUE;/' \
       -e 's/^no_threads = FALSE;/no_threads = TRUE;/' \
       -e 's/^use_dest_host_list_file = TRUE;/use_dest_host_list_file = FALSE;/' \
       "$work/fwd.params"
python3 - "$work/fwd.params" "$port1" <<'PYEOF'
import re, sys
path, port = sys.argv[1], sys.argv[2]
s = open(path).read()
s = re.sub(r'dest_url_list = \{[^}]*\};',
           'dest_url_list = { "spdbp:://localhost:%s:fwd/db" };' % port, s)
open(path, 'w').write(s)
PYEOF

"$binDir/DsSpdbServer" -port $port1 -qmax 600 -instance test$port1 \
  > "$work/server1.log" 2>&1 &
pids+=($!)
"$binDir/DsSpdbServer" -port $port2 -qmax 600 -instance test$port2 -secure \
  > "$work/server2.log" 2>&1 &
pids+=($!)
"$binDir/DsSpdbServer" -params "$work/fwd.params" -port $port3 -qmax 600 \
  -instance test$port3 > "$work/server3.log" 2>&1 &
pids+=($!)
sleep 2

timeout 120 "$testExe" $port1 $port2 $port3 "$work/absdb"
status=$?

if [ $status -ne 0 ]; then
  for i in 1 2 3; do
    echo "==== server$i.log (tail) ====" >&2
    tail -20 "$work/server$i.log" >&2
  done
fi
exit $status
