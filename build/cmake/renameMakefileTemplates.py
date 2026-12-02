#!/usr/bin/env python3

#===========================================================================
#
# Rename the __makefile.template files to ._makefile_.legacy
#
#===========================================================================

from __future__ import print_function
import os
import sys
import shutil
import subprocess
from optparse import OptionParser
from datetime import datetime
from pathlib import Path

def main():

    global options
    global coreDir
    global codebaseDir
    global dependDirs
    global thisScriptName
    thisScriptName = os.path.basename(__file__)

    global nTotal
    nTotal = 0

    # We will be executing some sibling scripts. Get our path so that
    # the sibling scripts from the same path can be executed explicitly.
    global thisScriptDir
    thisScriptDir = os.path.dirname(os.path.abspath(__file__))

    # parse the command line

    usage = "usage: %prog [options]"
    homeDir = os.environ['HOME']
    coreDirDefault = os.path.join(thisScriptDir, "../..")
    parser = OptionParser(usage)
    parser.add_option('--debug',
                      dest='debug', default=True,
                      action="store_true",
                      help='Set debugging on')
    parser.add_option('--verbose',
                      dest='verbose', default=True,
                      action="store_true",
                      help='Set verbose debugging on')
    parser.add_option('--coreDir',
                      dest='coreDir', default=coreDirDefault,
                      help='Path of lrose-core top level directory, default is: ' +
                      coreDirDefault)
    
    (options, args) = parser.parse_args()

    if (options.verbose):
        options.debug = True
         
    os.chdir(options.coreDir)
    coreDir = os.getcwd()
    codebaseDir = os.path.join(coreDir, "codebase")
    libsDir =  os.path.join(codebaseDir, "libs")
    appsDir =  os.path.join(codebaseDir, "apps")


    if (options.debug):
        print("=============================================", file=sys.stderr)
        print("Running %s      :" % thisScriptName, file=sys.stderr)
        print("  coreDir       : ", coreDir, file=sys.stderr)
        print("  codebaseDir   : ", codebaseDir, file=sys.stderr)
        print("  libs dir      : ", libsDir, file=sys.stderr)
        print("  apps dir      : ", appsDir, file=sys.stderr)
        print("=============================================", file=sys.stderr)

    # go to the top level codebase directory

    os.chdir(codebaseDir)

    # process the dirs recursively

    processDir(codebaseDir)
    
    # debug print
    
    if (options.debug):
        print("=============================================", file=sys.stderr)
        print("==>> __makefile.template files found", file=sys.stderr)
        print("==>>   nTotal  : ", nTotal, file=sys.stderr)
    
    sys.exit(0)

########################################################################
# process dir, recursively

def processDir(dir):

    if (options.verbose):
        print("==>> processing dir: ", dir, file=sys.stderr)
    
    global nTotal
    
    # check if this dir has a makefile or Makefile

    os.chdir(dir)

    # templatePath = os.path.join(dir, "__makefile.template")
    templatePath = os.path.join(".", "__makefile.template")
    if (os.path.exists(templatePath)):
            nTotal = nTotal + 1
            if (options.debug):
                    print("Found template, path: ", templatePath, file=sys.stderr)
            cmd = "git mv " + templatePath + " ._makefile_.legacy"
            runCommand(cmd)

    # find subdirs

    target_dir = Path(".")
    subdirPaths = [d for d in target_dir.iterdir() if d.is_dir()]

    subdirStrings = []
    for sdir in subdirPaths:
        processDir(os.path.join(dir, sdir))

########################################################################
# find makefile template

def getMakefilePath(dir):

    # get Makefile and template
    
    templateMakefilePath = os.path.join(dir, '__makefile.template')
    upperMakefilePath = os.path.join(dir, 'Makefile')
    lowerMakefilePath = os.path.join(dir, 'makefile')

    # read the upper-case Makefile and template
    # file contents as strings

    templateContents = ""
    upperContents = ""
    try:
        templateFp = open(templateMakefilePath, 'r')
        templateContents = templateFp.read()
        templateFp.close()
    except IOError as e:
        print("  no __makefileTemplate, dir: ", dir, file=sys.stderr)
    try:
        upperMakefileFp = open(upperMakefilePath, 'r')
        upperContents = upperMakefileFp.read()
        upperMakefileFp.close()
    except IOError as e:
        print("  no Makefile, dir: ", dir, file=sys.stderr)
        
    # update the template from Makefile if needed
    # or vice versa
    
    if (upperContents.find("lrose_make_macros") > 0):
        if (templateContents != upperContents):
            shutil.copy(upperMakefilePath, templateMakefilePath)
            print("  copying Makefile to template, dir: ", dir, file=sys.stderr)
            print("  upperMakefilePath: ", upperMakefilePath, file=sys.stderr)
            print("  templateMakefilePath: ", templateMakefilePath, file=sys.stderr)
    elif (templateContents.find("lrose_make_macros") > 0):
        shutil.copy(templateMakefilePath, upperMakefilePath)
        print("  copying template to Makefile, dir: ", dir, file=sys.stderr)
        print("  templateMakefilePath: ", templateMakefilePath, file=sys.stderr)
        print("  upperMakefilePath: ", upperMakefilePath, file=sys.stderr)

    # use lower case makefile if it exists
    
    makefilePath = lowerMakefilePath
    if (os.path.exists(lowerMakefilePath)):
        makefilePath = lowerMakefilePath
        print("  using lower-case makefile, dir: ", dir, file=sys.stderr)
    else:
        makefilePath = upperMakefilePath

    if (os.path.exists(makefilePath) == False):
        if (options.debug):
            print("-->> Makefile not found, dir: ", dir, file=sys.stderr)
        return 'not-found'

    return makefilePath

########################################################################
# Run a command in a shell, wait for it to complete

def runCommand(cmd):

    if (options.debug):
        print("running cmd:",cmd, file=sys.stderr)

    try:
        retcode = subprocess.check_call(cmd, shell=True)
        if retcode != 0:
            print("Child exited with code: ", retcode, file=sys.stderr)
            sys.exit(1)
        else:
            if (options.verbose):
                print("Child returned code: ", retcode, file=sys.stderr)
    except OSError as e:
        print("Execution failed:", e, retcode, file=sys.stderr)
        sys.exit(1)

########################################################################
# Run - entry point

if __name__ == "__main__":
   main()
 
