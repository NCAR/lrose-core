# lrose-core line count

Snapshot of 2026-12-15, at commit `be143655f` on master.

## Method

Counted with [tools/linecount.py](../tools/linecount.py); run it
again to compare with this snapshot.

- Tracked files only (`git ls-files`), in `codebase/libs`,
  `codebase/apps` and `deprecated`.
- Source files by extension: C/C++ (`.c .h .cc .hh .cpp .hpp .cxx .C`),
  Fortran (`.f .F .f90 .F90`), Python, Perl (`.pl .pm`), Java.
- **Code lines** exclude blank lines and comments. **All lines** count
  every line.
- TDRP-generated parameter classes (`Params.cc`/`.hh` and similar,
  written by `tdrp_gen`) are counted separately, and left out of the
  totals.
- Not counted: test data, parameter files, documentation, build files
  and other non-code files.

## Summary

| Tree | Source files | Code lines | All lines | TDRP-generated (code lines) |
|---|---:|---:|---:|---:|
| `codebase/libs` | 3,105 | **748,000** | 1,334,000 | 9,000 (31 files) |
| `codebase/apps` | 5,248 | **832,000** | 1,515,000 | 353,000 (1,004 files) |
| **codebase total** | 8,353 | **1,580,000** | 2,849,000 | 362,000 (1,035 files) |
| `deprecated` | 7,191 | **1,152,000** | 1,990,000 | 155,000 (524 files) |

## Code lines by language

| | C/C++ | Fortran | Python | Perl | Java |
|---|---:|---:|---:|---:|---:|
| `codebase/libs` | 717,000 | 22,400 | 2,300 | 6,500 | – |
| `codebase/apps` | 810,000 | 2,300 | 12,600 | 1,200 | 5,600 |
| `deprecated` | 1,117,000 | 3,100 | 8,600 | 23,700 | – |

## Notes

- About 97% of the hand-written code in `codebase/` is C/C++.
- The generated TDRP classes add about 43% on top of the hand-written
  application code (353,000 against 832,000 code lines).
- `deprecated/` (code no longer built) is about 70% the size of the
  active codebase.
