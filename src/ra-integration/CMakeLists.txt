cmake_minimum_required(VERSION 3.25)
project(ra_core_session_kernel LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(DUSK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(RCHEEVOS_ROOT "${DUSK_ROOT}/third_party/rcheevos")

if(NOT APPLE OR NOT EXISTS "${RCHEEVOS_ROOT}/include/rc_api_user.h")
  message(FATAL_ERROR "ra-core session kernel requires pinned rcheevos on macOS")
endif()

add_library(rcheevos_session STATIC
  "${RCHEEVOS_ROOT}/src/rc_compat.c"
  "${RCHEEVOS_ROOT}/src/rc_util.c"
  "${RCHEEVOS_ROOT}/src/rapi/rc_api_common.c"
  "${RCHEEVOS_ROOT}/src/rapi/rc_api_user.c"
)
target_compile_options(rcheevos_session PRIVATE -ffunction-sections -fdata-sections)
target_include_directories(rcheevos_session PRIVATE
  "${RCHEEVOS_ROOT}/include"
  "${RCHEEVOS_ROOT}/src"
  "${RCHEEVOS_ROOT}/src/rapi"
)

add_library(ra_core_session STATIC
  mods/ra_core/src/protocol/rcheevos_protocol.cpp
  mods/ra_core/src/session_core.cpp
)
target_compile_options(ra_core_session PRIVATE -ffunction-sections -fdata-sections)
target_include_directories(ra_core_session PUBLIC mods/ra_core/src)
target_include_directories(ra_core_session PRIVATE
  "${RCHEEVOS_ROOT}/include"
  "${RCHEEVOS_ROOT}/src"
  "${RCHEEVOS_ROOT}/src/rapi"
)
target_link_libraries(ra_core_session PRIVATE rcheevos_session)

add_executable(ra_core_session_test tests/session_core_test.cpp)
target_link_libraries(ra_core_session_test PRIVATE ra_core_session rcheevos_session)
target_link_options(ra_core_session_test PRIVATE -Wl,-dead_strip)

enable_testing()
add_test(NAME ra-core-session-kernel COMMAND ra_core_session_test)
