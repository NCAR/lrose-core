###############################################################
#
# LroseSelect.cmake - choose which libraries and apps are built
#
# The manifests call lrose_add_lib() and lrose_add_app() instead of
# add_subdirectory(). Each call adds the directory only if it is
# selected, and otherwise records why it was left out. A summary is
# printed at the end of configure by lrose_selection_summary().
#
# Selection, evaluated in this order:
#
#   LROSE_LIBS, LROSE_APPS   Allowlists. When set, only the listed
#                            libraries / apps are added. Empty: all.
#   LROSE_EXCLUDE_APPS       Apps to leave out.
#   REQUIRES <group> ...     Dependency groups a target needs, e.g.
#                            QT, X11. A group is usable when
#                            LROSE_USE_<group> is true; the reason it
#                            is not is in LROSE_<group>_REASON. Both
#                            are set in codebase/CMakeLists.txt.
#
# Library dependencies are not resolved: an allowlist must name every
# library the selected apps link.
#
###############################################################

set(LROSE_LIBS "" CACHE STRING
  "Libraries to build (semicolon-separated). Empty: all.")
set(LROSE_APPS "" CACHE STRING
  "Apps to build (semicolon-separated). Empty: all.")
set(LROSE_EXCLUDE_APPS "" CACHE STRING
  "Apps to leave out (semicolon-separated).")
option(LROSE_SELECTION_VERBOSE
  "List every target left out by an allowlist, not just the count" OFF)

# record a target that was left out

function(lrose_skip kind name reason)
  set_property(GLOBAL APPEND PROPERTY LROSE_SKIPPED "${kind}|${name}|${reason}")
endfunction()

# common selection logic for libs and apps

function(_lrose_add kind name allowlist allowvar)
  cmake_parse_arguments(T "" "" "REQUIRES" ${ARGN})
  set_property(GLOBAL APPEND PROPERTY LROSE_SEEN_${kind} "${name}")
  if(allowlist AND NOT name IN_LIST allowlist)
    lrose_skip(${kind} ${name} "not in ${allowvar}")
    return()
  endif()
  if(kind STREQUAL "app" AND name IN_LIST LROSE_EXCLUDE_APPS)
    lrose_skip(${kind} ${name} "in LROSE_EXCLUDE_APPS")
    return()
  endif()
  foreach(req IN LISTS T_REQUIRES)
    if(NOT LROSE_USE_${req})
      lrose_skip(${kind} ${name} "needs ${req}: ${LROSE_${req}_REASON}")
      return()
    endif()
  endforeach()
  set_property(GLOBAL APPEND PROPERTY LROSE_ADDED_${kind} "${name}")
  add_subdirectory(${name})
endfunction()

# lrose_add_lib(<dir> [REQUIRES <group> ...])

function(lrose_add_lib name)
  _lrose_add(lib ${name} "${LROSE_LIBS}" LROSE_LIBS ${ARGN})
endfunction()

# lrose_add_app(<dir> [REQUIRES <group> ...])

function(lrose_add_app name)
  _lrose_add(app ${name} "${LROSE_APPS}" LROSE_APPS ${ARGN})
endfunction()

# print what was built and what was left out, and check the
# allowlists for names that match no library or app

function(lrose_selection_summary)

  get_property(added_libs GLOBAL PROPERTY LROSE_ADDED_lib)
  get_property(added_apps GLOBAL PROPERTY LROSE_ADDED_app)
  get_property(skipped GLOBAL PROPERTY LROSE_SKIPPED)
  list(LENGTH added_libs n_libs)
  list(LENGTH added_apps n_apps)
  list(LENGTH skipped n_skipped)

  message(STATUS "")
  message(STATUS "LROSE build selection: ${n_libs} libraries, ${n_apps} apps, ${n_skipped} left out")

  # group skipped targets by reason

  set(reasons "")
  foreach(entry IN LISTS skipped)
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 2 reason)
    list(APPEND reasons "${reason}")
  endforeach()
  list(REMOVE_DUPLICATES reasons)

  foreach(reason IN LISTS reasons)
    set(names "")
    foreach(entry IN LISTS skipped)
      string(REPLACE "|" ";" parts "${entry}")
      list(GET parts 0 kind)
      list(GET parts 1 name)
      list(GET parts 2 r)
      if(r STREQUAL reason)
        list(APPEND names "${name}(${kind})")
      endif()
    endforeach()
    list(LENGTH names n)
    if(reason MATCHES "^not in LROSE_" AND NOT LROSE_SELECTION_VERBOSE)
      message(STATUS "  left out, ${reason}: ${n}")
    else()
      string(REPLACE ";" " " joined "${names}")
      message(STATUS "  left out, ${reason}: ${joined}")
    endif()
  endforeach()
  message(STATUS "")

  # allowlist entries must name a real library or app

  foreach(kind lib app)
    if(kind STREQUAL "lib")
      set(var LROSE_LIBS)
    else()
      set(var LROSE_APPS)
    endif()
    get_property(seen GLOBAL PROPERTY LROSE_SEEN_${kind})
    foreach(name IN LISTS ${var})
      if(NOT name IN_LIST seen)
        message(SEND_ERROR "${var} names '${name}', which is not in any manifest")
      endif()
    endforeach()
  endforeach()
  get_property(seen_apps GLOBAL PROPERTY LROSE_SEEN_app)
  foreach(name IN LISTS LROSE_EXCLUDE_APPS)
    if(NOT name IN_LIST seen_apps)
      message(WARNING "LROSE_EXCLUDE_APPS names '${name}', which is not in any manifest")
    endif()
  endforeach()

  _lrose_check_lib_links()

endfunction()

# collect the targets defined in a directory and its subdirectories

function(_lrose_collect_targets dir outvar)
  get_property(targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
  get_property(subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
  foreach(sub IN LISTS subdirs)
    _lrose_collect_targets("${sub}" sub_targets)
    list(APPEND targets ${sub_targets})
  endforeach()
  set(${outvar} "${targets}" PARENT_SCOPE)
endfunction()

# Every LROSE library that a built target links must be built here
# too. The targets link libraries by bare name, with the install
# prefix on the link path, so a library left out of the build would
# otherwise be linked silently from an earlier install.

function(_lrose_check_lib_links)
  get_property(lrose_libs GLOBAL PROPERTY LROSE_SEEN_lib)
  _lrose_collect_targets("${CMAKE_CURRENT_SOURCE_DIR}" targets)
  set(missing "")
  foreach(tgt IN LISTS targets)
    get_target_property(type ${tgt} TYPE)
    if(type STREQUAL "UTILITY" OR type STREQUAL "INTERFACE_LIBRARY")
      continue()
    endif()
    get_target_property(links ${tgt} LINK_LIBRARIES)
    if(NOT links)
      continue()
    endif()
    foreach(lib IN LISTS links)
      if(lib IN_LIST lrose_libs AND NOT TARGET ${lib})
        list(APPEND missing "${tgt} -> ${lib}")
      endif()
    endforeach()
  endforeach()
  if(missing)
    list(REMOVE_DUPLICATES missing)
    string(REPLACE ";" "\n  " joined "${missing}")
    message(SEND_ERROR
      "These targets link LROSE libraries that are not in this build:\n"
      "  ${joined}\n"
      "Add the libraries to LROSE_LIBS, or leave the targets out, e.g. with "
      "LROSE_APPS, LROSE_EXCLUDE_APPS or a REQUIRES tag in the manifest.")
  endif()
endfunction()
