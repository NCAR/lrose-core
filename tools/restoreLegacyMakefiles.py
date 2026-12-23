#!/usr/bin/env python3

#===========================================================================
#
# Restore or remove the legacy Makefiles, for testing the legacy
# make build alongside the cmake build during the transition.
#
# The legacy Makefiles are stored in git as Makefile.legacy, in a
# tree that mirrors lrose-core, under deprecated/build/legacy_makefiles.
# E.g. deprecated/build/legacy_makefiles/codebase/libs/toolsa/src/
# Makefile.legacy is restored to codebase/libs/toolsa/src/Makefile.
# Keeping them out of codebase means the cmake build and its
# maintenance never see them. Makefile.legacy files that sit beside
# the code under deprecated/apps and deprecated/libs are restored in
# place.
#
#   --restore  copy each Makefile.legacy to its Makefile
#   --clean    delete each Makefile that is identical to its
#              Makefile.legacy. Makefiles that differ are kept
#              and listed, so local edits are never lost.
#   --status   report how many Makefiles are restored, missing
#              or differ from their Makefile.legacy
#
# The restored Makefiles are ignored by git (see .gitignore).
#
# Build cmake out of source (e.g. cmake -S . -B build/default). An in-source
# cmake build writes its own Makefile into every source directory,
# overwriting the legacy ones.
#
#===========================================================================

import os
import sys
import shutil
import filecmp
import argparse

legacySuffix = ".legacy"
legacyNames = ["Makefile" + legacySuffix, "makefile" + legacySuffix]
skipDirs = [".git", "build", "_build", "CMakeFiles"]

# where the legacy Makefiles are stored, relative to coreDir
storeDirRel = os.path.join("deprecated", "build", "legacy_makefiles")

def main():

    thisScriptDir = os.path.dirname(os.path.abspath(__file__))
    coreDirDefault = os.path.abspath(os.path.join(thisScriptDir, ".."))

    parser = argparse.ArgumentParser(
        description="Restore (copy Makefile.legacy to Makefile) or clean "
        "the legacy Makefiles.")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--restore", action="store_true",
                      help="Copy each Makefile.legacy to Makefile")
    mode.add_argument("--clean", action="store_true",
                      help="Delete Makefiles identical to their "
                      "Makefile.legacy")
    mode.add_argument("--status", action="store_true",
                      help="Report the state of the Makefiles")
    parser.add_argument("--coreDir", default=coreDirDefault,
                        help="lrose-core top dir, default: %(default)s")
    parser.add_argument("--dirs", default="codebase,deprecated",
                        help="Comma-separated dirs, relative to coreDir, "
                        "default: %(default)s")
    parser.add_argument("--force", action="store_true",
                        help="With --restore, overwrite Makefiles that "
                        "differ. With --clean, delete them.")
    parser.add_argument("--verbose", action="store_true",
                        help="List every file acted on")
    options = parser.parse_args()

    coreDir = os.path.abspath(options.coreDir)
    dirs = [d.strip() for d in options.dirs.split(",") if d.strip()]

    storeDir = os.path.join(coreDir, storeDirRel)
    pairs = []
    noTargetDir = []
    for d in dirs:
        top = os.path.join(coreDir, d)
        if not os.path.isdir(top):
            print("WARNING - dir not found, skipping: " + top, file=sys.stderr)
            continue
        # from the store, e.g. for codebase
        storeTop = os.path.join(storeDir, d)
        if os.path.isdir(storeTop):
            found, missing = findLegacyMakefiles(storeTop, top)
            pairs.extend(found)
            noTargetDir.extend(missing)
        # in place, e.g. for deprecated/apps; the store itself is
        # skipped, since its files are not Makefiles for their own dir
        found, missing = findLegacyMakefiles(top, top, skip=storeDir)
        pairs.extend(found)
        noTargetDir.extend(missing)

    if len(pairs) == 0:
        print("No Makefile.legacy files found under: " + ", ".join(dirs))
        return 1

    nSame = nMissing = nCopied = nRemoved = 0
    differ = []
    caseConflicts = []

    for legacy, target, exact in pairs:
        rel = os.path.relpath(target, coreDir)
        if not exact and os.path.lexists(target):
            # case-insensitive file system, and a file differing only
            # in case exists, e.g. a 'makefile' left by the old
            # package builds (installPackageMakefiles.py, now in
            # deprecated/build/scripts). Never touch it.
            caseConflicts.append(rel)
            continue
        if not exact:
            nMissing += 1
            if options.restore:
                shutil.copy2(legacy, target)
                nCopied += 1
                if options.verbose:
                    print("  restored: " + rel)
            continue
        same = (os.path.isfile(target) and not os.path.islink(target) and
                filecmp.cmp(legacy, target, shallow=False))
        if same:
            nSame += 1
            if options.clean:
                os.remove(target)
                nRemoved += 1
                if options.verbose:
                    print("  removed: " + rel)
            continue
        differ.append(rel)
        if options.force:
            if options.restore:
                os.remove(target)
                shutil.copy2(legacy, target)
                nCopied += 1
                if options.verbose:
                    print("  overwritten: " + rel)
            elif options.clean:
                os.remove(target)
                nRemoved += 1
                if options.verbose:
                    print("  removed (differed): " + rel)

    # report

    print("Legacy Makefiles under %s: %d" % (", ".join(dirs), len(pairs)))
    if options.status:
        print("  restored, identical : %d" % nSame)
        print("  not restored        : %d" % nMissing)
        print("  differ from .legacy : %d" % len(differ))
    elif options.restore:
        print("  copied              : %d" % nCopied)
        print("  already identical   : %d" % nSame)
    else:
        print("  removed             : %d" % nRemoved)
        print("  not present         : %d" % nMissing)

    if noTargetDir:
        print("")
        print("%d stored Makefile.legacy files have no source dir to "
              "restore to (dir moved or removed); skipped:" %
              len(noTargetDir))
        for legacy in noTargetDir:
            print("  " + os.path.relpath(legacy, coreDir))

    if caseConflicts:
        print("")
        print("%d dirs have a makefile whose name differs only in case "
              "from the legacy one; left unchanged:" % len(caseConflicts))
        for rel in caseConflicts:
            print("  " + rel)

    if differ:
        if options.force:
            print("  differed, %s anyway: %d" %
                  ("overwritten" if options.restore else "removed",
                   len(differ)))
        else:
            print("")
            print("%d Makefiles differ from their Makefile.legacy and were "
                  "left unchanged:" % len(differ))
            for rel in differ:
                print("  " + rel)
            if not options.status:
                print("Copy any edits you want to keep into Makefile.legacy, "
                      "or use --force.")
                return 2

    return 0

########################################################################
# Find the Makefile.legacy files under legacyTop, without following
# symlinks. Each one is restored to the matching dir under targetTop
# (the same dir, when legacyTop == targetTop). Dir skip, if given,
# is not searched.
#
# Returns (pairs, missing):
#   pairs:   (legacy, target, exact) tuples; exact is True if a file
#            with exactly the target name (case included) exists
#   missing: legacy files whose target dir does not exist

def findLegacyMakefiles(legacyTop, targetTop, skip=None):

    pairs = []
    missing = []
    for root, dirs, files in os.walk(legacyTop):
        dirs[:] = sorted(d for d in dirs if d not in skipDirs and
                         os.path.join(root, d) != skip)
        for name in files:
            if name not in legacyNames:
                continue
            legacy = os.path.join(root, name)
            targetName = name[:-len(legacySuffix)]
            targetDir = os.path.join(targetTop,
                                     os.path.relpath(root, legacyTop))
            if not os.path.isdir(targetDir):
                missing.append(legacy)
                continue
            target = os.path.join(targetDir, targetName)
            exact = targetName in os.listdir(targetDir)
            pairs.append((legacy, target, exact))
    return pairs, missing

if __name__ == "__main__":
    sys.exit(main())
