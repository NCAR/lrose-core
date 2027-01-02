###############################################################
#
# CMakeLists.txt for the SPDB library tests
#
# dir: lrose-core/codebase/libs/Spdb/test
#
# Built only with -DLROSE_BUILD_TESTS=ON (see ../CMakeLists.txt).
# Not installed.
#
#   SpdbTestLocal  - local file I/O tests, run by ctest
#   SpdbTestServer - server tests, run by run_server_tests.sh,
#                    which starts its own DsSpdbServers
#
###############################################################

project (SpdbTests)

include_directories (../src/include)
include_directories (../../rapformats/src/include)
include_directories (../../dsserver/src/include)
include_directories (../../didss/src/include)
include_directories (../../toolsa/src/include)
include_directories (../../dataport/src/include)
include_directories (../../tdrp/src/include)

set(TEST_LIBS Spdb rapformats dsserver didss euclid rapmath
    toolsa dataport tdrp physics pthread z bz2 m)

add_executable (SpdbTestLocal SpdbTestLocal.cc)
target_link_libraries (SpdbTestLocal ${TEST_LIBS})

add_executable (SpdbTestServer SpdbTestServer.cc)
target_link_libraries (SpdbTestServer ${TEST_LIBS})

add_test (NAME SpdbTestLocal
          COMMAND SpdbTestLocal ${CMAKE_CURRENT_BINARY_DIR}/SpdbTestLocal_work)

# the server tests need DsSpdbServer from the same build

add_test (NAME SpdbTestServer
          COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run_server_tests.sh
                  $<TARGET_FILE_DIR:DsSpdbServer>
                  $<TARGET_FILE:SpdbTestServer>)
