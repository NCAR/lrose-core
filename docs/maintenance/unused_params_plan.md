# Plan: finding unused TDRP parameters across the apps

Status (2026-12-22): `tools/findUnusedParams.py` is written,
calibrated on Lucid, and has the build check (`--buildCheck`). The
radar group has been run with the build check:
[unused_params.md](./unused_params.md) and `unused_params.tsv`. Next:
check the radar candidates by hand (verdicts), then the other groups.

Radar (lrose-core `cfb0aa4b3`): 87 built apps, 3,768 parameters, 134
with no reference in 47 apps. The build check confirmed all 134: each
app builds without them. 3 more are in an unbuilt dir
(`HawkEye/legacy/HawkEyeGl`). The check itself was tested on
CalCompute by also removing two parameters that are read (`debug`,
`wavelength_cm`): it reported both as read.

Some radar candidates look like options that are documented but do
nothing, which may be bugs rather than leftovers. Check these before
removing anything:

- MdvRadarShear `censor_min_value`, `censor_max_value`: with
  `censor_using_thresholds` set, the censor field is read, but the
  thresholds are not.
- Iq2Dsr, Ts2Moments, IpsTs2Moments: the attenuation-correction
  coefficients (`specify_coefficients_for_attenuation_correction` and
  the four `*_attenuation_*` values), and `cal_recheck_period`.
- Hsrl2Radx `apply_speckle_filter`, `speckle_filter_len`.
- NoiseMon `min_elevation`, `min_elevation_deg`.
- CedricPrint `save_to_file`, `save_no_print`, `save_dir`.
- TsSim `clut_power_dbm`, `clut_velocity`, `clut_width`.

Calibration, Lucid at `9467a1667`: 285 parameters (`paramdef.Lucid`
and the `paramdef.Cidd_*` files), 26 reported. All 23 removed in
`de80b69be` are among them, none missed. The other three are also
unread: `dexport_info` (`paramdef.Cidd_draw`, deleted with `Cdraw_P`
in `de80b69be`), and `height_scaler` and `land_use_render_method`
(`paramdef.Cidd_terrain`, read by no code and not translated by
`LegacyParams`). The last two are still in Lucid. None of the
parameters with no effect was reported, as expected.

A first run over all groups (no report written yet): 489 app dirs,
13,956 parameters. Three things found on the way, now handled by the
script:

- A class derived from a TDRP class (`class Parms : public Params`,
  in Colide and RadxBeamBlock) reads the parameters as plain names.
  For such apps the script also counts bare names, and marks the app.
- Some apps only write params files for another app, e.g.
  `refractt/src/RefractParams2Tdrp`, whose `paramdef.Refract` is a
  copy used to write Refract's params. All their parameters are
  reported; the report flags apps where none is read.
- A fixed-size array (`name[N]`) gets the same members as `name[]`
  (`_name`, `name_n`), not a plain `name`. The first version assumed
  otherwise and reported every fixed-size array as unread (in Lucid,
  `product_adjustments`). The build check found it.

## Goal

Find the TDRP parameters, across all the apps in `codebase/apps`, that
nothing reads or that have no effect, and record them in one document
as candidates for cleanup. The document is a list to check, not a list
to delete: every entry needs a person to confirm it before a parameter
is removed.

## Background

Lucid's parameters were cleaned up this way in December 2026
(`codebase/apps/displays/src/Lucid/docs/parameter_status.txt` and review
§4 item 8 in `codebase/apps/displays/src/Lucid/docs/review_2026-12-21.md`).
A survey of `paramdef.Lucid` found 266 parameters, of which 23 were read
by no code; about ten more were read only into state that nothing used.
All were confirmed by hand and removed.

## Size

`codebase/apps` holds 503 paramdef files, with about 14,000 parameters.
By group:

| Group       | paramdef files |
|-------------|---------------:|
| radar       | 97 |
| mdv_utils   | 91 |
| ingest      | 77 |
| Radx        | 48 |
| titan       | 47 |
| dsserver    | 36 |
| didss       | 26 |
| spdb_utils  | 16 |
| refractt    | 12 |
| physics     | 10 |
| cidd        | 10 |
| others      | 33 |

## Scope

- Apps built by CMake, that is, listed with `lrose_add_app()` in their
  category manifest. Six directories with paramdef files are not built,
  and go in a separate section of the output, unchecked:
  `radar/src/Ecco/ResTestEcco`, `displays/src/HawkEye/legacy/HawkEyeGl`,
  `radar/src/HcrVelCorrect/ReadEgm2008`, `radar/src/RadarModelQc`,
  `radar/src/TerrainHtServer` and `spdb_utils/src/SpdbMultSim`.
- Leave out the TDRP test apps in `apps/tdrp` (4 paramdef files).
- Whole parameters only. Unused fields of struct parameters and unused
  enum options are out of scope for this pass; they could be a second
  pass with the same script.

## Method

A script makes the first pass, a build confirms it, and people check
what is left.

1. For each app directory, read the parameter names from its paramdef
   files (`paramdef <type> { ... } name;`, `name[]` and `name[N]` for
   arrays, `name[][]` for 2D arrays). Skip `typedef enum { ... }`,
   `typedef struct { ... }` and `commentdef` blocks, which are not
   parameters. Note the TDRP class each file generates, as an app can
   have several (Lucid had `Params` and the `C*_P` classes for CIDD
   translation).
2. Search the app's own sources for each name, leaving out the
   generated TDRP files (`Params.cc/.hh` and any other `tdrp_gen`
   output). Match member access, not the bare name: `\.name\b` or
   `->name\b`. A bare-name search reports common names (`debug`,
   `mode`, `instance`, `input_dir`, `start_time`, `field_name`) as used
   whenever a local variable or another class's member has the same
   name. Matching the member, not the object, also works whatever the
   Params object is called (`_params`, `params`, `_p`, `pp`). Search for
   every name TDRP generates:
   - scalars: `name`;
   - arrays, fixed-size (`name[N]`) or not: `_name` and `name_n`;
   - 2D arrays: `_name`, `__name`, `name_n1` and `name_n2`.
   Record the matching lines with each hit, so the person checking can
   see what matched.
3. A name with no hits is a candidate. Record it with:
   - the app and paramdef file;
   - a category: **no reference** (no hit at all), or **no effect**
     (read, but only into state that nothing uses; found by hand, not
     by the script);
   - a verdict column, filled in when someone checks it: remove, keep
     (with the reason), or unsure.
4. Confirm the **no reference** candidates by building. For each app,
   remove all its candidates from the paramdef and build that app's
   CMake target. If it builds, no code reads them: this covers shared
   libraries, macros and other directories that include `Params.hh`.
   If it fails, the compiler errors name the parameters that are read;
   put those back, mark them, and build again. One build per app, not
   per parameter. Do this in a scratch git worktree with its own build
   directory: the build regenerates `Params.cc/.hh` in the source tree,
   and a cmake reconfigure has deleted tracked `Params.hh` files
   before. Discard the worktree afterwards; the removal itself is a
   separate step (see "Removal").
5. Calibrate on Lucid first. A pass over Lucid before its cleanup
   (`git show 9467a1667:codebase/apps/displays/src/Lucid/paramdef.Lucid`)
   should find the same 23 parameters, and no others. Explain every
   extra parameter it reports (a false positive) and every one of the
   23 it misses before going on. The roughly ten **no effect**
   parameters are read by code, so the script should not report them.
6. Run one group first (radar or Radx), check a sample of its
   candidates by hand, and fix the script before running the rest.

## Pitfalls

The script can report a parameter as unused when it is not:

- The app passes its `Params` object to code in another directory or a
  shared library, which reads the parameter there. The build check
  (method step 4) catches this.
- An app reuses another app's `Params`, through a shared include
  directory or a paramdef copied from another app. The build check
  catches this too, if the other app is built as well.
- The parameter is read from the params file by something other than
  the app: scripts, or other programs. Operational configurations, the
  scripts in lrose-bootstrap, lrose-displays and project repositories,
  and the user documentation in lrose-docs are not visible from the
  app's sources.

Reading parameters by name through the TDRP table is not a concern:
no app source outside the generated files calls `getTable()`.

It can also report a parameter as used when it has no effect:

- The name appears only in a comment, a string or a debug print.
  Matching member access (method step 2) leaves out most of these.
- The value is copied into a struct or global that nothing reads. In
  Lucid about ten parameters were like this. The script cannot find
  these; they come from reviewing an app by hand, as for Lucid.

The list will therefore undercount parameters with no effect. After
the build check, the **no reference** list should be close to exact
for code in this repository; what remains is use from outside it.

## Removal

- Removing a parameter makes TDRP warn about it in existing params
  files (`warn_on_extra_params.c`, on by default); it does not stop
  the app. Still, many of these apps run in operations, and their
  params files live outside this repository.
- Start with apps under active development. For old operational apps,
  record the candidates and leave the parameters unless the app is
  being worked on.
- Removing a parameter means changing:
  - the paramdef;
  - `Params.cc/.hh`, which are checked in: regenerate them (the CMake
    build does this) and commit them with the paramdef;
  - any code that writes it (for example a legacy translator, as in
    Lucid's `LegacyParams`);
  - the params files checked in under the app (`testing/`, examples).
- Then check the params files. Load each old params file with the new
  app: it should warn about the removed names, and nothing else. Load
  each updated file: it should give no warnings.

## Effort

- Script and calibration on Lucid: about an hour.
- First group (radar, 97 files): one session, including the build
  check and a sample check by hand.
- The raw list is likely to hold hundreds of candidates. Checking them
  by hand is the slow part.

## Output

- `docs/maintenance/unused_params.md`: one section per group, one
  table per app, with the columns parameter, paramdef file, category,
  verdict, notes. Rank the candidates rather than claim certainty: no
  reference anywhere (confirmed by the build) first, then no reference
  in the app but a hit elsewhere. A summary at the top gives counts
  per group and the date and script version of the pass. A last
  section lists the unbuilt directories (see "Scope").
- `docs/maintenance/unused_params.tsv`: the same rows, written by the
  script, so a later pass can be compared with this one. Verdicts are
  kept in the `.md`.
- The script itself goes in `tools/`, as a code-maintenance tool.
