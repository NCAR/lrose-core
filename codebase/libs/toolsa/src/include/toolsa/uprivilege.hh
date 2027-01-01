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
////////////////////////////////////////////////////////////////////
// uprivilege.hh
//
// Checks that a process is running without privilege.
//
// LROSE servers are intended to run only as ordinary, unprivileged
// users. Server base classes call uprivilege_require_unprivileged()
// at startup, so that a server refuses to start if it is privileged.
//
// A process is considered privileged if any of the following hold:
//   * any real, effective or saved uid is 0 (root)
//   * any real, effective or saved gid is 0
//   * real and effective uid or gid differ (setuid / setgid)
//   * (Linux) the permitted or effective capability set is non-empty
//
// Mike Dixon, EOL, NCAR, POBox 3000, Boulder, CO, 80307, USA
//
// Jan 2027
//
////////////////////////////////////////////////////////////////////

#ifndef UPRIVILEGE_HH
#define UPRIVILEGE_HH

#include <string>

// Check whether the process is privileged.
// Returns 0 if unprivileged, -1 if privileged.
// On return, reason describes why the process is considered privileged.

extern int uprivilege_check(std::string &reason);

// Require that the process is unprivileged.
// If privileged, print an error to stderr and exit(1).
// If unprivileged, on Linux also set PR_SET_NO_NEW_PRIVS, so that this
// process and its children can never gain privilege via exec
// (e.g. through setuid binaries or file capabilities).

extern void uprivilege_require_unprivileged(const char *prog_name);

#endif
