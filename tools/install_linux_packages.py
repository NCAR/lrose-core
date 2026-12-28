#!/usr/bin/env python3

#===========================================================================
#
# Install linux package dependencies for LROSE
#
#===========================================================================

from __future__ import print_function
import os
import sys
import shutil
import subprocess
from optparse import OptionParser
import time
from datetime import datetime
from datetime import date
from datetime import timedelta
import glob
from sys import platform

def main():

    # globals

    global thisScriptName
    thisScriptName = os.path.basename(__file__)

    global options
    global osType, osVersion

    # parse the command line

    usage = "usage: %prog [options]"
    homeDir = os.environ['HOME']
    prefixDefault = '/usr/local/lrose'

    parser = OptionParser(usage)
    parser.add_option('--debug',
                      dest='debug', default=False,
                      action="store_true",
                      help='Set debugging on')
    parser.add_option('--verbose',
                      dest='verbose', default=False,
                      action="store_true",
                      help='Set verbose debugging on')
    parser.add_option('--osFile',
                      dest='osFile', default="/etc/os-release",
                      help='OS file path')

    (options, args) = parser.parse_args()
    if (options.verbose):
        options.debug = True
    
    # runtime

    now = time.gmtime()
    nowTime = datetime(now.tm_year, now.tm_mon, now.tm_mday,
                       now.tm_hour, now.tm_min, now.tm_sec)
    dateStr = nowTime.strftime("%Y%m%d")
    timeStr = nowTime.strftime("%Y%m%d%H%M%S")
    dateTimeStr = nowTime.strftime("%Y/%m/%d-%H:%M:%S")

    # get the OS type and version
    
    getOsType()

    # let users know what we are doing

    print("****************************************************", file=sys.stderr)
    print("Running", thisScriptName, file=sys.stderr)
    print(" ", dateTimeStr, file=sys.stderr)
    print("  OS file: ", options.osFile, file=sys.stderr)
    print("  Installing dependencies for LROSE", file=sys.stderr)
    print("  OS type: ", osType, file=sys.stderr)
    print("  OS version: ", osVersion, file=sys.stderr)
    print("****************************************************", file=sys.stderr)

    # install the relevant packages

    if (osType == "almalinux"):
        print("=====>> OS type: ", osType, file=sys.stderr)
        if (int(osVersion) == 8):
            installPackagesRh8()
        elif (int(osVersion) == 9):
            installPackagesRh9()
        else:
            installPackagesRh10()
    elif (osType == "rockylinux"):
        print("=====>> OS type: ", osType, file=sys.stderr)
        if (int(osVersion) == 8):
            installPackagesRh8()
        elif (int(osVersion) == 9):
            installPackagesRh9()
        else:
            installPackagesRocky10()
    elif (osType == "fedora"):
        print("=====>> OS type: ", osType, file=sys.stderr)
        installPackagesFedora()
    elif (osType == "debian"):
        print("=====>> OS type: ", osType, file=sys.stderr)
        if (int(osVersion) >= 13):
            installPackagesDebian13Plus()
        elif (int(osVersion) == 12):
            installPackagesDebian12()
        else:
            installPackagesDebian()
    elif (osType == "ubuntu"):
        print("=====>> OS type: ", osType, file=sys.stderr)
        if (osVersion >= 22):
            installPackagesDebian12()
        else:
            installPackagesDebian()
    elif (osType == "suse"):
        print("=====>> OS type: ", osType, file=sys.stderr)
        installPackagesSuse()
    elif (osType == "oracle"):
        print("=====>> OS type: ", osType, file=sys.stderr)
        if (int(osVersion) == 8):
            installPackagesOracle8()
        elif (int(osVersion) == 9):
            installPackagesOracle9()
        else:
            installPackagesOracle10()
    else:
        print("ERROR - unsupported OS type: ", osType, " version: ", osVersion, file=sys.stderr)
            
    # done
    
    print("****************************************************", file=sys.stderr)
    print("Done", file=sys.stderr)
    print("****************************************************", file=sys.stderr)

    sys.exit(0)

########################################################################
# install packages for RH 8

def installPackagesRh8():

    print("====>> running installPackagesRh8()", file=sys.stderr)

    # install epel

    shellCmd("dnf install -y epel-release python2 python3")
    shellCmd("dnf install -y 'dnf-command(config-manager)'")
    shellCmd("dnf config-manager --set-enabled powertools")
    shellCmd("alternatives --set python /usr/bin/python3")

    # install main packages
    # break this up into pieces so it does not crash inside docker

    shellCmd("dnf install -y --allowerasing " +
             "tcsh wget git " +
             "emacs rsync perl python2 python3 mlocate " +
             "python2-devel platform-python-devel " +
             "m4 make cmake libtool autoconf automake " +
             "gcc gcc-c++ gcc-gfortran glibc-devel")

    shellCmd("dnf install -y --allowerasing " +
             "libX11-devel libXext-devel libcurl-devel " +
             "libpng-devel libtiff-devel zlib-devel libzip-devel " +
             "eigen3-devel armadillo-devel " +
             "expat-devel libcurl-devel openmpi-devel " +
             "flex-devel fftw3-devel ")

    shellCmd("dnf install -y --allowerasing " +
             "bzip2-devel qt5-qtbase-devel qt5-qtdeclarative-devel " +
             "hdf5-devel netcdf-devel proj proj-devel " +
             "xorg-x11-xauth xorg-x11-apps " +
             "rpm-build redhat-rpm-config " +
             "rpm-devel rpmdevtools")


    # create link for qtmake

    shellCmd("cd /usr/bin; ln -f -s qmake-qt5 qmake")
    
########################################################################
# install packages for RH 9 and above

def installPackagesRh9():

    print("====>> running installPackagesRh9()", file=sys.stderr)

    # install epel

    shellCmd("dnf install -y epel-release python")
    shellCmd("dnf install -y 'dnf-command(config-manager)'")

    # install main packages
    # break this up into pieces so it does not crash inside docker

    shellCmd("dnf install -y " +
             "tcsh wget git " +
             "emacs rsync perl python mlocate " +
             "python-devel platform-python-devel " +
             "m4 make cmake libtool autoconf automake " +
             "gcc gcc-c++ gcc-gfortran glibc-devel")

    shellCmd("dnf install -y --allowerasing " +
             "libX11-devel libXext-devel libcurl-devel " +
             "libpng-devel libtiff-devel zlib-devel libzip " +
             "expat-devel libcurl-devel openmpi-devel " +
             "flex fftw3-devel ")

    # Add these in later:
    # "armadillo-devel " +
    # "eigen3-devel " +
    
    shellCmd("dnf install -y --allowerasing " +
             "bzip2-devel qt6-qtbase-devel qt6-qtdeclarative-devel " +
             "hdf5-devel netcdf-devel " +
             "xorg-x11-xauth " +
             "rpm-build redhat-rpm-config " +
             "rpm-devel rpmdevtools")


    installPackagesProjRh()

    # create link for qtmake

    if (os.path.exists("/usr/bin/qmake-qt6")):
        shellCmd("cd /usr/bin; /bin/rm -f qmake; ln -f -s qmake-qt6 qmake")
    elif (os.path.exists("/usr/bin/qmake6")):
        shellCmd("cd /usr/bin; /bin/rm -f qmake; ln -f -s qmake6 qmake")
    
########################################################################
# install packages for RH 10 and above

def installPackagesRh10():

    print("====>> running installPackagesRh10()", file=sys.stderr)

    # install epel

    shellCmd("dnf install -y epel-release python")
    shellCmd("dnf install -y 'dnf-command(config-manager)'")

    # install main packages
    # break this up into pieces so it does not crash inside docker

    shellCmd("dnf install -y " +
             "tcsh wget git " +
             "emacs rsync perl python " +
             "python-devel platform-python-devel " +
             "m4 make cmake libtool autoconf automake " +
             "gcc gcc-c++ gcc-gfortran glibc-devel")

    shellCmd("dnf install -y --allowerasing " +
             "libX11-devel libXext-devel libcurl-devel " +
             "libpng-devel libtiff-devel zlib-devel libzip " +
             "expat-devel libcurl-devel openmpi-devel " +
             "flex fftw3-devel eigen3-devel armadillo-devel ")

    shellCmd("dnf install -y --allowerasing " +
             "bzip2-devel qt6-qtbase-devel qt6-qtdeclarative-devel " +
             "hdf5-devel netcdf-devel " +
             "xorg-x11-xauth " +
             "rpm-build redhat-rpm-config " +
             "rpm-devel rpmdevtools")

    installPackagesProjRh()

    # create link for qtmake

    if (os.path.exists("/usr/bin/qmake-qt6")):
        shellCmd("cd /usr/bin; /bin/rm -f qmake; ln -f -s qmake-qt6 qmake")
    elif (os.path.exists("/usr/bin/qmake6")):
        shellCmd("cd /usr/bin; /bin/rm -f qmake; ln -f -s qmake6 qmake")
    
########################################################################
# install packages for Rocky 10 and above

def installPackagesRocky10():

    print("====>> running installPackagesRocky10()", file=sys.stderr)

    # install epel

    shellCmd("dnf install -y epel-release python")
    shellCmd("dnf install -y 'dnf-command(config-manager)'")

    # install main packages
    # break this up into pieces so it does not crash inside docker

    shellCmd("dnf install -y " +
             "tcsh wget git " +
             "emacs rsync perl python " +
             "python-devel platform-python-devel " +
             "m4 make cmake libtool autoconf automake " +
             "gcc gcc-c++ gcc-gfortran glibc-devel")

    shellCmd("dnf install -y --allowerasing " +
             "libX11-devel libXext-devel libcurl-devel " +
             "libpng-devel libtiff-devel zlib-devel libzip " +
             "expat-devel libcurl-devel openmpi-devel " +
             "flex fftw3-devel")

    shellCmd("dnf install -y --allowerasing " +
             "bzip2-devel qt6-qtbase-devel qt6-qtdeclarative-devel " +
             "hdf5-devel netcdf-devel " +
             "xorg-x11-xauth " +
             "rpm-build redhat-rpm-config " +
             "rpm-devel rpmdevtools")

    installPackagesProjRh()

    # create link for qtmake

    if (os.path.exists("/usr/bin/qmake-qt6")):
        shellCmd("cd /usr/bin; /bin/rm -f qmake; ln -f -s qmake-qt6 qmake")
    elif (os.path.exists("/usr/bin/qmake6")):
        shellCmd("cd /usr/bin; /bin/rm -f qmake; ln -f -s qmake6 qmake")
    
########################################################################
# install packages for FEDORA

def installPackagesFedora():

    print("====>> running installPackagesFedora()", file=sys.stderr)

    # install main packages
    # break this up into pieces so it does not crash inside docker

    shellCmd("dnf install -y " +
             "tcsh wget git " +
             "emacs rsync perl python " +
             "m4 make cmake libtool autoconf automake " +
             "python-devel " +
             "gcc gcc-c++ gcc-gfortran glibc-devel " +
             "libX11-devel libXext-devel " +
             "libpng-devel libtiff-devel zlib-devel libzip-devel " +
             "eigen3-devel armadillo-devel ")
    shellCmd("dnf install -y " +
             "expat-devel libcurl-devel openmpi-devel " +
             "flex-devel fftw3-devel " +
             "bzip2-devel qt6-qtbase-devel qt6-qtdeclarative-devel " +
             "hdf5-devel netcdf-devel proj proj-devel " +
             "xorg-x11-xauth " +
             "x11perf xclock xclipboard " +
             "xcursorgen xeyes xfontsel xload xlogo xmag " +
             "xmessage xvidtune xwd xwud xterm " +
             "rpm-build redhat-rpm-config " +
             "rpm-devel rpmdevtools")


    # create link for qtmake

    shellCmd("cd /usr/bin; ln -f -s qmake6 qmake")

########################################################################
# install packages for ORACLE 8

def installPackagesOracle8():

    print("====>> running installPackagesOracle8()", file=sys.stderr)

    # install epel

    shellCmd("dnf install -y oracle-epel-release-el8 python2 python3")
    shellCmd("dnf install -y 'dnf-command(config-manager)'")
    shellCmd("alternatives --set python /usr/bin/python3")

    # install main packages
    # break this up into pieces so it does not crash inside docker

    shellCmd("dnf install -y --allowerasing " +
             "tcsh wget git " +
             "emacs rsync perl python2 python3 mlocate " +
             "python2-devel platform-python-devel " +
             "m4 make cmake libtool autoconf automake " +
             "gcc gcc-c++ gcc-gfortran glibc-devel")

    shellCmd("dnf install -y --allowerasing " +
             "libX11-devel libXext-devel libcurl-devel " +
             "libpng-devel libtiff-devel zlib-devel libzip-devel " +
             "expat-devel libcurl-devel openmpi-devel " +
             "flex fftw3-devel ")

    shellCmd("dnf install -y --allowerasing " +
             "bzip2-devel qt5-qtbase-devel qt5-qtdeclarative-devel " +
             "hdf5-devel netcdf-devel proj proj-devel " +
             "xorg-x11-xauth " +
             "rpm-build redhat-rpm-config " +
             "rpm-devel rpmdevtools")

    # create link for qtmake

    shellCmd("cd /usr/bin; ln -f -s qmake-qt5 qmake")
    
########################################################################
# install packages for ORACLE 9

def installPackagesOracle9():

    print("====>> running installPackagesOracle9()", file=sys.stderr)

    # install epel

    shellCmd("dnf install -y epel-release python")
    shellCmd("dnf install -y 'dnf-command(config-manager)'")

    # install main packages
    # break this up into pieces so it does not crash inside docker

    shellCmd("dnf install -y " +
             "tcsh wget git " +
             "emacs rsync perl python mlocate " +
             "python-devel platform-python-devel " +
             "m4 make cmake libtool autoconf automake " +
             "gcc gcc-c++ gcc-gfortran glibc-devel")

    shellCmd("dnf install -y --allowerasing " +
             "libX11-devel libXext-devel libcurl-devel " +
             "libpng-devel libtiff-devel zlib-devel libzip " +
             "expat-devel libcurl-devel openmpi-devel " +
             "flex fftw3-devel ")

    shellCmd("dnf install -y --allowerasing " +
             "bzip2-devel qt6-qtbase-devel qt6-qtdeclarative-devel " +
             "hdf5-devel netcdf-devel " +
             "xorg-x11-xauth " +
             "rpm-build redhat-rpm-config " +
             "rpm-devel rpmdevtools")

    installPackagesProjRh()

    # create link for qtmake

    if (os.path.exists("/usr/bin/qmake-qt6")):
        shellCmd("cd /usr/bin; /bin/rm -f qmake; ln -f -s qmake-qt6 qmake")
    elif (os.path.exists("/usr/bin/qmake6")):
        shellCmd("cd /usr/bin; /bin/rm -f qmake; ln -f -s qmake6 qmake")
    
########################################################################
# install packages for Oracle 10

def installPackagesOracle10():

    print("====>> running installPackagesOracle10()", file=sys.stderr)

    # install epel

    shellCmd("dnf install -y python")
    shellCmd("dnf install -y oracle-epel-release-el10")
    shellCmd("dnf install -y 'dnf-command(config-manager)'")

    # install main packages
    # break this up into pieces so it does not crash inside docker

    shellCmd("dnf install -y " +
             "tcsh wget git " +
             "emacs rsync perl python " +
             "python-devel platform-python-devel " +
             "m4 make cmake libtool autoconf automake " +
             "gcc gcc-c++ gcc-gfortran glibc-devel")

    shellCmd("dnf install -y --allowerasing " +
             "libX11-devel libXext-devel libcurl-devel " +
             "libpng-devel libtiff-devel zlib-devel libzip " +
             "expat-devel libcurl-devel openmpi-devel " +
             "flex fftw3-devel ")

    # Add these in later:
    # "armadillo-devel " +
    # "eigen3-devel " +
    
    shellCmd("dnf install -y --allowerasing " +
             "bzip2-devel qt6-qtbase-devel qt6-qtdeclarative-devel " +
             "hdf5-devel netcdf-devel " +
             "xorg-x11-xauth " +
             "rpm-build redhat-rpm-config " +
             "rpm-devel rpmdevtools")

    installPackagesProjRh()

    # create link for qtmake

    if (os.path.exists("/usr/bin/qmake-qt6")):
        shellCmd("cd /usr/bin; /bin/rm -f qmake; ln -f -s qmake-qt6 qmake")
    elif (os.path.exists("/usr/bin/qmake6")):
        shellCmd("cd /usr/bin; /bin/rm -f qmake; ln -f -s qmake6 qmake")
    
########################################################################
# install packages for Debian

def installPackagesDebian():

    print("====>> running installPackagesDebian()", file=sys.stderr)

    # set the environment

    os.environ["DEBIAN_FRONTEND"] = "noninteractive"

    # install main packages
    
    shellCmd("apt-get -y update")
    shellCmd("apt-get install -y " +
             "tcsh git gcc g++ gfortran rsync chrpath " +
             "automake make cmake mlocate libtool pkg-config python python3 " +
             "libcurl3-dev curl " +
             "libfl-dev libbz2-dev libx11-dev libpng-dev " +
             "libfftw3-dev libexpat1-dev " +
             "qtbase5-dev qtdeclarative5-dev " +
             "libeigen3-dev libzip-dev " +
             "libarmadillo-dev libopenmpi-dev " +
             "libnetcdf-dev libhdf5-dev hdf5-tools proj-bin libproj-dev " +
             "libcurl4-openssl-dev")

    # create link for qmake

    shellCmd("cd /usr/bin; " +
             "/bin/rm -f qmake qmake-qt5; " +
             "ln -f -s /usr/lib/x86_64-linux-gnu/qt5/bin/qmake qmake; " +
             "ln -f -s /usr/lib/x86_64-linux-gnu/qt5/bin/qmake qmake-qt5")


########################################################################
# install packages for Debian 12

def installPackagesDebian12():

    print("====>> running installPackagesDebian12()", file=sys.stderr)

    # set the environment

    os.environ["DEBIAN_FRONTEND"] = "noninteractive"

    # install main packages
    
    shellCmd("apt-get -y update")
    shellCmd("apt-get install -y " +
             "tcsh git gcc g++ gfortran rsync chrpath " +
             "automake make cmake libtool pkg-config python3 " +
             "libcurl3-dev curl " +
             "libfl-dev libbz2-dev libx11-dev libpng-dev " +
             "libfftw3-dev libexpat1-dev " +
             "qt6-base-dev qt6-declarative-dev " +
             "libeigen3-dev libzip-dev " +
             "libarmadillo-dev libopenmpi-dev " +
             "libnetcdf-dev libhdf5-dev hdf5-tools proj-bin libproj-dev " +
             "libcurl4-openssl-dev")

    # create link for qmake

    shellCmd("cd /usr/bin; " +
             "/bin/rm -f python; ln -s python3 python; " +
             "/bin/rm -f qmake; " +
             "ln -f -s qmake6 qmake; ")


########################################################################
# install packages for Debian 13 plus

def installPackagesDebian13Plus():

    print("====>> running installPackagesDebian13Plus()", file=sys.stderr)

    # set the environment

    os.environ["DEBIAN_FRONTEND"] = "noninteractive"

    # install main packages
    
    shellCmd("apt-get -y update")
    shellCmd("apt-get install -y " +
             "tcsh git gcc g++ gfortran rsync chrpath " +
             "automake make cmake libtool pkg-config python3 " +
             "libcurl3-dev curl " +
             "libfl-dev libbz2-dev libx11-dev libxext-dev libpng-dev " +
             "libfftw3-dev libexpat1-dev " +
             "qt6-base-dev qt6-declarative-dev " +
             "libeigen3-dev libzip-dev " +
             "libarmadillo-dev libopenmpi-dev " +
             "libnetcdf-dev libhdf5-dev hdf5-tools proj-bin libproj-dev " +
             "libcurl4-openssl-dev")

    # create link for qmake

    shellCmd("cd /usr/bin; " +
             "/bin/rm -f python; ln -s python3 python; " +
             "/bin/rm -f qmake; " +
             "ln -f -s qmake6 qmake; ")


########################################################################
# install packages for suse

def installPackagesSuse():

    print("====>> running installPackagesSuse()", file=sys.stderr)

    # install main packages

    shellCmd("zypper install -y tcsh wget git " +
             "emacs rsync perl python docker " +
             "m4 make cmake libtool autoconf automake " +
             "gcc gcc-c++ gcc-fortran glibc-devel " +
             "libX11-devel libXext-devel " +
             "libpng-devel libtiff-devel zlib-devel " +
             "libexpat-devel libcurl-devel " +
             "flex fftw3-devel ")

    shellCmd("zypper install -y tcsh wget git " +
             "libbz2-devel libzip-devel " +
             "libqt5-qtbase-devel libqt5-qtdeclarative-devel " +
             "openmpi-devel rpm-build rpm-devel")

#    shellCmd("zypper install -y tcsh wget git " +
#             "libbz2-devel libzip-devel " +
#             "libqt5-qtbase-devel libqt5-qtdeclarative-devel " +
#             "eigen3-devel " +
#             "hdf5-devel netcdf-devel " +
#             "armadillo-devel openmpi-devel " +
#             "xorg-x11-xauth " +
#             "rpm-build rpm-devel rpmdevtools")

    installPackagesProjSuse()

    # create link for qtmake

    shellCmd("cd /usr/bin; ln -f -s qmake-qt5 qmake")
    shellCmd("cd /usr/bin; ln -f -s python3 python")
    
########################################################################
# install PROJ for Enterprise Linux 9 and later
#
# proj-devel is in CodeReady Builder, which is not enabled by default.
# Enable it for this install only, so no other packages come from it.

def installPackagesProjRh():

    repo = "crb"
    if (osType == "oracle"):
        repo = "ol%d_codeready_builder" % int(osVersion)
    shellCmd("dnf install -y --enablerepo=" + repo + " proj proj-devel")

########################################################################
# install PROJ for SUSE
#
# openSUSE Leap has proj and proj-devel; SLES has them only with SUSE
# Package Hub. Install them on their own, and warn instead of stopping
# if they are missing: shellCmd() would end the script, and with PROJ
# in the main zypper command nothing else would be installed either.

def installPackagesProjSuse():

    cmd = "zypper install -y proj proj-devel"
    if (subprocess.call(cmd, shell=True) != 0):
        print("WARNING - PROJ (proj, proj-devel) was not installed.", file=sys.stderr)
        print("  On SLES, enable SUSE Package Hub, then run: " + cmd, file=sys.stderr)

########################################################################
# get the OS type from the /etc/os-release file in linux

def getOsType():

    global osType, osVersion

    # Mac OSX?

    if (platform == "darwin"):
        osType = "OSX"
        osVersion = 10
        return

    # not linux?

    if (platform.find("linux") < 0):
        osType = "unknown"
        osVersion = 0
        return

    # get os info from /etc/os-release file
  
    _file = open(options.osFile, "rt")
    lines = _file.readlines()
    _file.close()

    osType = "unknown"
    for line in lines:

        line.strip()
        
        if (line.find("NAME") == 0):
          nameline = line.lower()
          if (nameline.find("almalinux") >= 0):
            osType = "almalinux"
          elif (nameline.find("rocky") >= 0):
            osType = "rockylinux"
          elif (nameline.find("fedora") >= 0):
            osType = "fedora"
          elif (nameline.find("debian") >= 0):
            osType = "debian"
          elif (nameline.find("ubuntu") >= 0):
            osType = "ubuntu"
          elif (nameline.find("suse") >= 0):
            osType = "suse"
          elif (nameline.find("sles") >= 0):
            osType = "suse"
          elif (nameline.find("oracle") >= 0):
            osType = "oracle"
            
        if (line.find("VERSION_ID") == 0):
          lineParts = line.split('=')
          print("  lineParts: ", lineParts, file=sys.stderr)
          if (lineParts[1].find('"') >= 0):
            subParts = lineParts[1].split('"')
            print("  subParts: ", subParts, file=sys.stderr)
            osVersion = float(subParts[1])
          else:
            osVersion = float(lineParts[1])

          return

########################################################################
# Run a command in a shell, wait for it to complete

def shellCmd(cmd):

    if (options.debug):
        print("running cmd:", cmd, " .....", file=sys.stderr)
    
    try:
        retcode = subprocess.check_call(cmd, shell=True)
        if retcode != 0:
            print("Child exited with code: ", retcode, file=sys.stderr)
            sys.exit(1)
        else:
            if (options.verbose):
                print("Child returned code: ", retcode, file=sys.stderr)
    except OSError as e:
        print("Execution failed:", e, file=sys.stderr)
        sys.exit(1)

    if (options.debug):
        print(".... done", file=sys.stderr)
    
########################################################################
# Run - entry point

if __name__ == "__main__":
    main()
