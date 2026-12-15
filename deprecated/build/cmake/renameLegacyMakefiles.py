#!/usr/bin/env python3

#===========================================================================
#
# One-time migration of the legacy make system.
#
#   * Renames every tracked Makefile (and makefile) to Makefile.legacy
#     (makefile.legacy), whether or not it is reached by SUB_DIRS.
#   * Removes the __makefile.template copies, which duplicate the
#     Makefiles.
#
# The changes are staged in git, but not committed. git records the
# renames, so 'git log --follow Makefile.legacy' shows the full
# history of each Makefile.
#
# Package makefiles in _makefiles directories (e.g. makefile.lrose-radx)
# were not renamed. Package builds are no longer supported, and the
# _makefiles directories are now archived in
# deprecated/build/package_makefiles.
#
# To recreate the Makefiles for testing the legacy build, use:
#   build/cmake/restoreLegacyMakefiles.py --restore
#
#===========================================================================

import os
import sys
import argparse
import subprocess

makefileNames = ["Makefile", "makefile"]
templateNames = ["__makefile.template", "__makefile.legacy"]
legacySuffix = ".legacy"

def main():

    thisScriptDir = os.path.dirname(os.path.abspath(__file__))
    coreDirDefault = os.path.abspath(os.path.join(thisScriptDir, "../../.."))

    parser = argparse.ArgumentParser(
        description="Rename all tracked Makefiles to Makefile.legacy, "
        "and remove the __makefile.template files. "
        "Changes are staged in git but not committed.")
    parser.add_argument("--coreDir", default=coreDirDefault,
                        help="lrose-core top dir, default: %(default)s")
    parser.add_argument("--dirs", default="codebase,deprecated",
                        help="Comma-separated dirs, relative to coreDir, "
                        "default: %(default)s")
    parser.add_argument("--dryRun", action="store_true",
                        help="List what would be done, change nothing")
    parser.add_argument("--force", action="store_true",
                        help="Proceed even if the affected files have "
                        "uncommitted changes")
    options = parser.parse_args()

    coreDir = gitOutput(["rev-parse", "--show-toplevel"],
                        cwd=options.coreDir).strip()
    os.chdir(coreDir)
    dirs = [d.strip() for d in options.dirs.split(",") if d.strip()]
    for d in dirs:
        if not os.path.isdir(d):
            fatal("dir not found: " + os.path.join(coreDir, d))

    # find tracked Makefiles and templates

    tracked = gitOutput(["ls-files", "-z", "--"] + dirs).split("\0")
    makefiles = [p for p in tracked if os.path.basename(p) in makefileNames]
    templates = [p for p in tracked if os.path.basename(p) in templateNames]
    renames = [(p, p + legacySuffix) for p in makefiles]

    print("lrose-core dir      : " + coreDir)
    print("dirs                : " + ", ".join(dirs))
    for d in dirs:
        nMake = sum(1 for p in makefiles if p.startswith(d + "/"))
        nTmpl = sum(1 for p in templates if p.startswith(d + "/"))
        print("  %-18s: %5d Makefiles to rename, %4d templates to remove" %
              (d, nMake, nTmpl))

    if len(makefiles) == 0:
        print("No tracked Makefiles found - nothing to do.")
        return 0

    # sanity checks

    problems = []
    for old, new in renames:
        if os.path.lexists(new):
            problems.append("target already exists: " + new)
        if os.path.islink(old) or not os.path.isfile(old):
            problems.append("not a regular file: " + old)
    if problems:
        for p in problems[:20]:
            print("ERROR - " + p, file=sys.stderr)
        fatal("%d problems found, nothing changed" % len(problems))

    if not options.force:
        # staged or unstaged changes, relative to HEAD
        affected = set(makefiles + templates)
        changed = gitOutput(["diff", "--name-only", "-z", "HEAD", "--"] + dirs)
        changed = [c for c in changed.split("\0") if c in affected]
        if changed:
            for c in changed[:20]:
                print("  modified: " + c, file=sys.stderr)
            fatal("%d of the affected files have uncommitted changes. "
                  "Commit or revert them first, or use --force." %
                  len(changed))

    if options.dryRun:
        print("")
        print("Dry run - examples of changes:")
        for old, new in renames[:5]:
            print("  rename %s -> %s" % (old, os.path.basename(new)))
        for p in templates[:5]:
            print("  remove %s" % p)
        print("Nothing changed.")
        return 0

    # rename and remove on disk, then stage everything in one git add

    # keep the template contents, so they can be put back on failure

    templateData = {}
    for p in templates:
        with open(p, "rb") as f:
            templateData[p] = (f.read(), os.stat(p).st_mode)

    for old, new in renames:
        os.rename(old, new)
    for p in templates:
        os.remove(p)

    # -f because some tracked Makefiles are in dirs matched by
    # .gitignore (e.g. 'testing'). Only the listed paths are added.

    staged = makefiles + [new for old, new in renames] + templates
    result = runGit(["add", "-f", "-A",
                     "--pathspec-from-file=-", "--pathspec-file-nul"],
                    input="\0".join(staged))
    if result.returncode != 0:
        # git add updates the index all at once, so nothing was staged.
        # Undo the changes on disk, so the tree is left as it was.
        for old, new in renames:
            if os.path.exists(new) and not os.path.exists(old):
                os.rename(new, old)
        for p, (data, mode) in templateData.items():
            with open(p, "wb") as f:
                f.write(data)
            os.chmod(p, mode)
        fatal("git add failed, changes undone:\n" + result.stderr.strip())

    # verify

    remaining = [p for p in gitOutput(["ls-files", "-z", "--"] + dirs).split("\0")
                 if os.path.basename(p) in makefileNames + templateNames]
    if remaining:
        for p in remaining[:20]:
            print("  still tracked: " + p, file=sys.stderr)
        fatal("%d Makefiles or templates are still tracked" % len(remaining))

    print("")
    print("Renamed %d Makefiles and removed %d templates." %
          (len(renames), len(templates)))
    print("The changes are staged but not committed. To review:")
    print("  git status --short | cut -c1-2 | sort | uniq -c")
    print("  git diff --cached -M --summary | head")
    print("To recreate the Makefiles for the legacy build:")
    print("  build/cmake/restoreLegacyMakefiles.py --restore")
    return 0

########################################################################
# Run git, return stdout. Literal pathspecs, so that file names
# are never treated as glob patterns.

def runGit(args, cwd=None, input=None):

    env = dict(os.environ, GIT_LITERAL_PATHSPECS="1")
    return subprocess.run(["git"] + args, cwd=cwd, input=input,
                          env=env, capture_output=True, text=True)

def gitOutput(args, cwd=None, input=None):

    result = runGit(args, cwd=cwd, input=input)
    if result.returncode != 0:
        fatal("git %s failed:\n%s" % (args[0], result.stderr.strip()))
    return result.stdout

def fatal(msg):
    print("ERROR - %s: %s" % (os.path.basename(__file__), msg),
          file=sys.stderr)
    sys.exit(1)

if __name__ == "__main__":
    sys.exit(main())
