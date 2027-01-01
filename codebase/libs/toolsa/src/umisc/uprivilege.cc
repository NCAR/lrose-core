// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
// ** Copyright UCAR (c) 1990 - 2016
// ** University Corporation for Atmospheric Research (UCAR)
// ** National Center for Atmospheric Research (NCAR)
// ** Boulder, Colorado, USA
// ** BSD licence applies - redistribution and use in source and binary
// ** forms, with or without modification, are permitted provided that
// ** the following conditions are met:
// ** 1) If the software is modified to produce derivative works,
// ** such modified software should be clearly marked, so as not
// ** to confuse it with the version available from UCAR.
// ** 2) Redistributions of source code must retain the above copyright
// ** notice, this list of conditions and the following disclaimer.
// ** 3) Redistributions in binary form must reproduce the above copyright
// ** notice, this list of conditions and the following disclaimer in the
// ** documentation and/or other materials provided with the distribution.
// ** 4) Neither the name of UCAR nor the names of its contributors,
// ** if any, may be used to endorse or promote products derived from
// ** this software without specific prior written permission.
// ** DISCLAIMER: THIS SOFTWARE IS PROVIDED "AS IS" AND WITHOUT ANY EXPRESS
// ** OR IMPLIED WARRANTIES, INCLUDING, WITHOUT LIMITATION, THE IMPLIED
// ** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
///////////////////////////////////////////////////////////////
// uprivilege.cc
//
// Checks that a process is running without privilege.
// See toolsa/uprivilege.hh.
//
// Mike Dixon, EOL, NCAR, POBox 3000, Boulder, CO, 80307, USA
//
// Jan 2027
//
///////////////////////////////////////////////////////////////

#include <toolsa/uprivilege.hh>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>
#include <unistd.h>
#include <sys/types.h>

#ifdef __linux__
#include <sys/prctl.h>
#endif

using namespace std;

#ifdef __linux__

///////////////////////////////////////////////////////////////
// Read a capability set (e.g. "CapEff") from /proc/self/status.
// Returns 0 on success, -1 if not found.

static int _readCapSet(const char *name, unsigned long long &caps)
{
  FILE *fp = fopen("/proc/self/status", "r");
  if (fp == NULL) {
    return -1;
  }
  size_t nameLen = strlen(name);
  char line[256];
  int iret = -1;
  while (fgets(line, sizeof(line), fp) != NULL) {
    if (strncmp(line, name, nameLen) == 0 && line[nameLen] == ':') {
      if (sscanf(line + nameLen + 1, "%llx", &caps) == 1) {
        iret = 0;
      }
      break;
    }
  }
  fclose(fp);
  return iret;
}

#endif

///////////////////////////////////////////////////////////////
// Check whether the process is privileged.
// Returns 0 if unprivileged, -1 if privileged.

int uprivilege_check(string &reason)
{

  reason.clear();
  ostringstream why;
  bool privileged = false;

#ifdef __linux__

  uid_t ruid, euid, suid;
  gid_t rgid, egid, sgid;
  if (getresuid(&ruid, &euid, &suid) != 0 ||
      getresgid(&rgid, &egid, &sgid) != 0) {
    why << "  Cannot determine process uid/gid." << endl;
    reason = why.str();
    return -1;
  }
  if (ruid == 0 || euid == 0 || suid == 0) {
    why << "  Running as root: uid (real/effective/saved) = "
        << ruid << "/" << euid << "/" << suid << endl;
    privileged = true;
  }
  if (rgid == 0 || egid == 0 || sgid == 0) {
    why << "  Running with root group: gid (real/effective/saved) = "
        << rgid << "/" << egid << "/" << sgid << endl;
    privileged = true;
  }

#else

  uid_t ruid = getuid(), euid = geteuid();
  gid_t rgid = getgid(), egid = getegid();
  if (ruid == 0 || euid == 0) {
    why << "  Running as root: uid (real/effective) = "
        << ruid << "/" << euid << endl;
    privileged = true;
  }
  if (rgid == 0 || egid == 0) {
    why << "  Running with root group: gid (real/effective) = "
        << rgid << "/" << egid << endl;
    privileged = true;
  }

#endif

  if (ruid != euid) {
    why << "  Running setuid: real uid " << ruid
        << " != effective uid " << euid << endl;
    privileged = true;
  }
  if (rgid != egid) {
    why << "  Running setgid: real gid " << rgid
        << " != effective gid " << egid << endl;
    privileged = true;
  }

#ifdef __linux__
  unsigned long long capEff = 0, capPrm = 0;
  if (_readCapSet("CapEff", capEff) == 0 && capEff != 0) {
    why << "  Process has effective capabilities: CapEff = 0x"
        << hex << capEff << dec << endl;
    privileged = true;
  }
  if (_readCapSet("CapPrm", capPrm) == 0 && capPrm != 0) {
    why << "  Process has permitted capabilities: CapPrm = 0x"
        << hex << capPrm << dec << endl;
    privileged = true;
  }
#endif

  reason = why.str();
  return privileged ? -1 : 0;

}

///////////////////////////////////////////////////////////////
// Require that the process is unprivileged.
// If privileged, print an error and exit(1).

void uprivilege_require_unprivileged(const char *prog_name)
{

  string reason;
  if (uprivilege_check(reason)) {
    cerr << "ERROR - " << (prog_name ? prog_name : "server") << endl;
    cerr << "  Refusing to run with privilege." << endl;
    cerr << reason;
    cerr << "  LROSE servers must be run as an ordinary, unprivileged user."
         << endl;
    exit(1);
  }

#if defined(__linux__) && defined(PR_SET_NO_NEW_PRIVS)
  // ensure neither this process nor its children can gain privilege
  // through exec (setuid binaries, file capabilities)
  if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) {
    cerr << "WARNING - " << (prog_name ? prog_name : "server") << endl;
    cerr << "  Cannot set PR_SET_NO_NEW_PRIVS: " << strerror(errno) << endl;
  }
#endif

}
