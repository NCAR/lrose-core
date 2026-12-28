# Debugging lrose-core with the CMake debug build

How to build lrose-core for debugging, and how to run a debugging
session. The example used throughout is `RadxConvert`; replace its
category (`Radx`) and name with those of the app you are working on.

This is a working document: add to it as we learn more.

Checked on AlmaLinux 9 (GCC 11, CMake 3.31, gdb 17), December 2026.

## 1. Before you start

- You need `gdb` (Linux). `valgrind` is optional. On macOS, use `lldb`
  instead of gdb (see section 9).
- Make sure `LD_LIBRARY_PATH` does not point at an install directory.
  If it does, programs in the build directory load the installed
  libraries (e.g. `~/lrose/lib`) instead of the ones just built, and you
  debug the wrong code:

  ```
  echo $LD_LIBRARY_PATH          # should be empty, or not include ~/lrose/lib
  unsetenv LD_LIBRARY_PATH       # csh/tcsh  (bash/zsh: unset LD_LIBRARY_PATH)
  ```

  Remove any such setting from `.cshrc` / `.bashrc`. Installed programs
  do not need it.

## 2. Set up the debug build (once)

From the top of the lrose-core checkout:

```
cmake --preset debug
cmake --build build/debug -j 8
```

The `debug` preset (in `CMakePresets.json`) builds with `-g` and no
optimization into `build/debug`, and writes
`build/debug/compile_commands.json` for editors and clangd. Its install
directory is `~/lrose-debug`, so an accidental install does not
overwrite your normal `~/lrose`. You do not need to install to debug.

The preset needs CMake 3.21 or later. Without presets:

```
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug -j 8
```

The full build takes a while. To start debugging sooner, build only the
app you need; this also builds the libraries it links:

```
cmake --build build/debug --target RadxConvert -j 8
```

(about 1.5 minutes from scratch on an 8-core machine).

## 3. The edit / rebuild cycle

Edit in the source tree as usual. The build directory mirrors it:

| Source | Built file |
| --- | --- |
| `codebase/apps/Radx/src/RadxConvert/` | `build/debug/codebase/apps/Radx/src/RadxConvert/RadxConvert` |
| `codebase/libs/Radx/src/` | `build/debug/codebase/libs/Radx/src/libRadx.so` |

After a change, rebuild the app. This also rebuilds any library it uses
that has changed:

```
cmake --build build/debug --target RadxConvert -j 8
```

or run `make` in the app's build directory, as with the old Makefiles:

```
cd build/debug/codebase/apps/Radx/src/RadxConvert
make -j 8
```

If you edit a `paramdef` file, the build regenerates `Params.hh` and
`Params.cc` in the source directory. Commit them with the `paramdef`.
A syntax error in the `paramdef` stops the build and gives the line
number.

## 4. Check which libraries the program loads

```
ldd build/debug/codebase/apps/Radx/src/RadxConvert/RadxConvert | grep -E 'Radx|toolsa'
```

Every LROSE library should come from `build/debug/...`:

```
libRadx.so => /home/.../lrose-core/build/debug/codebase/libs/Radx/src/libRadx.so
libtoolsa.so => /home/.../lrose-core/build/debug/codebase/libs/toolsa/src/libtoolsa.so
```

If you see `~/lrose/lib` here, `LD_LIBRARY_PATH` is set (section 1).

## 5. Run gdb

gdb can run from any directory, because the debug information holds the
full source paths. It is usually most convenient to run it from the
app's source directory, where test parameter files tend to live. The
binary is five levels up, under `build/debug`:

```
cd codebase/apps/Radx/src/RadxConvert
gdb --args ../../../../../build/debug/codebase/apps/Radx/src/RadxConvert/RadxConvert \
    -params Params.test -f /path/to/cfrad.file.nc -debug
```

To save typing, set a variable once per shell:

```
set B = ~/git/lrose-core/build/debug/codebase/apps/Radx/src/RadxConvert/RadxConvert   # csh
gdb --args $B -params Params.test
```

**Warning: stale legacy binaries.** If you used the legacy build, the
source directory may still hold an old `./RadxConvert`, `*.o` files and
a `Makefile` (git ignores them, so `git status` does not show them).
`./RadxConvert` is the old legacy binary, not the one you just built.
Always run the binary under `build/debug`. You can delete the leftovers
with `git clean -fdX codebase/apps/Radx/src/RadxConvert` (this deletes
*all* ignored files in that directory, so check first with `-n`).

### gdb quick reference

| Command | What it does |
| --- | --- |
| `start` | run to the start of `main`, then stop |
| `run` | run (to the next breakpoint, crash or exit) |
| `break RadxConvert.cc:560` | break at a source line |
| `break RadxConvert::_readFile` | break at a function or method |
| `info breakpoints`, `delete N` | list / remove breakpoints |
| `continue` (`c`) | continue to the next breakpoint |
| `next` (`n`), `step` (`s`) | next line; step into a call |
| `finish` | run until the current function returns, and print its return value |
| `bt`, `bt 5` | call stack (backtrace), optionally only the innermost frames |
| `up`, `down`, `frame N` | move between stack frames |
| `print expr` (`p`) | print a variable or expression; methods can be called, e.g. `p vol.getNRays()` |
| `info locals`, `info args` | the current frame's local variables / arguments |
| `watch var` | stop when `var` changes |
| `info sharedlibrary` | which libraries are loaded, and from where |
| `set print pretty on` | easier-to-read structures |

**Breakpoints in libraries.** A breakpoint in a library function
(e.g. `NcfRadxFile::readFromPath` in libRadx) can be set before the
libraries are loaded, but it is easier to `start` first: then the
libraries are loaded, and gdb resolves the breakpoint at once and
completes names with Tab.

## 6. An example session

This session was run as shown (output shortened). It stops in the app,
then in libRadx, and looks at the volume that was read.

```
$ cd codebase/apps/Radx/src/RadxConvert
$ gdb -q --args ../../../../../build/debug/codebase/apps/Radx/src/RadxConvert/RadxConvert \
      -f ~/git/radarqc_scans/cfrad.20161006_190650.891_to_20161006_190707.766_KAMX_SUR.nc \
      -outdir /tmp/rc_out

(gdb) start
Temporary breakpoint 1, main (argc=5, argv=...) at .../RadxConvert/Main.cc:58
58        Prog = new RadxConvert(argc, argv);

(gdb) break RadxConvert::_readFile
Breakpoint 2 at ...: file .../RadxConvert/RadxConvert.cc, line 560.
(gdb) break NcfRadxFile::readFromPath
Breakpoint 3 at ...: file .../libs/Radx/src/Ncf/NcfRadxFile_read.cc, line 69.

(gdb) continue
Breakpoint 2, RadxConvert::_readFile (this=..., readPath="/home/.../cfrad...KAMX_SUR.nc", vol=...)
    at .../RadxConvert/RadxConvert.cc:560

(gdb) bt
#0  RadxConvert::_readFile (...) at .../RadxConvert.cc:560
#1  RadxConvert::_runFilelist (...) at .../RadxConvert.cc:306
#2  RadxConvert::Run (...) at .../RadxConvert.cc:269
#3  main (...) at .../Main.cc:77

(gdb) continue
Breakpoint 3, NcfRadxFile::readFromPath (this=..., path="...", vol=...)
    at .../libs/Radx/src/Ncf/NcfRadxFile_read.cc:69

(gdb) finish
Run till exit from #0  NcfRadxFile::readFromPath (...)
Value returned is $1 = 0

(gdb) print vol.getNSweeps()
$2 = 1
(gdb) print vol.getNRays()
$3 = 720

(gdb) delete
(gdb) continue
[Inferior 1 (process ...) exited normally]
```

The same steps can be put in a file and run without typing them, which
is handy for repeating a session after each rebuild:

```
cat > /tmp/session.gdb << 'EOF'
set pagination off
start
break NcfRadxFile::readFromPath
continue
bt
finish
print vol.getNRays()
continue
EOF
gdb -q -batch -x /tmp/session.gdb --args $B -f file.nc -outdir /tmp/rc_out
```

## 7. Crashes and core dumps

The simplest way: run the program under gdb, and when it crashes, `bt`
shows where.

For a crash outside gdb, on systems that use systemd-coredump (RHEL,
Alma, Rocky, Fedora, recent Ubuntu), the core is saved automatically.
List the saved cores and open the latest one in gdb:

```
coredumpctl list
coredumpctl gdb                      # most recent crash
coredumpctl gdb RadxConvert          # most recent crash of RadxConvert
```

Then use `bt`, `frame N`, `print`, as above. Cores larger than the
limits in `/etc/systemd/coredump.conf` (1 GB here) are not kept; these
show as `missing` in `coredumpctl list`.

Where systemd-coredump is not used, allow core files in the shell
(`limit coredumpsize unlimited` in csh, `ulimit -c unlimited` in bash),
then `gdb <program> core`.

## 8. Memory errors

### valgrind

Slow (about 10-50 times slower), but needs no rebuild. Use the debug
build, so the reports have line numbers:

```
valgrind $B -f file.nc -outdir /tmp/rc_out
valgrind --leak-check=full $B -f file.nc -outdir /tmp/rc_out     # also report leaks
```

(RadxConvert on a single-sweep file: 13 s, no errors.)

### AddressSanitizer

Much faster than valgrind, and finds buffer overruns and use-after-free
errors when they happen. It needs a separate build tree, with the
sanitizer flags on everything:

```
cmake -S . -B build/asan -DCMAKE_BUILD_TYPE=Debug \
  "-DCMAKE_C_FLAGS=-fsanitize=address -fno-omit-frame-pointer" \
  "-DCMAKE_CXX_FLAGS=-fsanitize=address -fno-omit-frame-pointer" \
  "-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address" \
  "-DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=address"
cmake --build build/asan --target RadxConvert -j 8
setenv ASAN_OPTIONS detect_odr_violation=0      # csh; see the known issue below
build/asan/codebase/apps/Radx/src/RadxConvert/RadxConvert -f file.nc -outdir /tmp/rc_out
```

On the first error the program stops and prints a report with a stack
trace. At exit it also reports memory leaks; to turn that off as well,
use `detect_odr_violation=0:detect_leaks=0`.

Known issue: libRadx and libNcxx each compile their own copy of a class
named `ByteOrder` (`libs/Radx/src/Radx/ByteOrder.cc` and
`libs/Ncxx/src/DataPort/ByteOrder.cc`). Without `detect_odr_violation=0`,
any program that links both stops at startup with
`AddressSanitizer: odr-violation: global '_isBigEndian'`. The copies are
identical, so this is harmless in normal runs, but it should be fixed
(e.g. by having Ncxx use the Radx class, or renaming one).

(RadxConvert on a single-sweep file, with ODR checking off: no errors, no leaks.)

## 9. Other cases

- **Qt and X11 apps** (e.g. HawkEye, Lucid) are debugged the same way.
  They need a display; over ssh, use `ssh -X` or `-Y`.
- **Apps that run as servers or in realtime mode**: attach to a running
  process with `gdb -p <pid>` (use `pgrep RadxConvert` to find the pid).
  Detach with `detach`.
- **macOS**: use `lldb -- $B -params Params.test`, and `otool -L` instead
  of `ldd`. The commands are similar (`b`, `r`, `bt`, `p`, `finish`);
  see the lldb "GDB to LLDB command map".
- **Optimized builds**: `build/default` (Release, `-O2`) can also be run
  in gdb, but variables are often shown as `<optimized out>` and lines
  are executed out of order. Use `build/debug` for debugging.

## See also

- [Building lrose-core manually with CMake](../build/LROSE_cmake_build.manual.md),
  section "Developing and debugging".
- [CMake transition status](../cmake/cmake_transition_status.md).
