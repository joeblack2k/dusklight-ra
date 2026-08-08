cmake_minimum_required(VERSION 3.25)
project(ra_catalog LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(DUSK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(RCHEEVOS_ROOT "${DUSK_ROOT}/third_party/rcheevos")

if(NOT EXISTS "${RCHEEVOS_ROOT}/include/rc_api_user.h")
  message(FATAL_ERROR "ra-catalog requires pinned rcheevos")
endif()

find_package(CURL REQUIRED)
set(RA_CORE_SOURCE "${DUSK_ROOT}/src/ra-integration/mods/ra_core/src")

add_library(ra_catalog_common STATIC
  "${RA_CORE_SOURCE}/sha256.cpp"
  "${RA_CORE_SOURCE}/protocol/raw_catalog_enums.cpp"
)
target_compile_options(ra_catalog_common PRIVATE -ffunction-sections -fdata-sections)
target_include_directories(ra_catalog_common PUBLIC "${RA_CORE_SOURCE}")

add_library(rcheevos_catalog STATIC
  "${RCHEEVOS_ROOT}/src/rc_compat.c"
  "${RCHEEVOS_ROOT}/src/rcheevos/format.c"
  "${RCHEEVOS_ROOT}/src/rcheevos/value.c"
  "${RCHEEVOS_ROOT}/src/rc_util.c"
  "${RCHEEVOS_ROOT}/src/rhash/md5.c"
  "${RCHEEVOS_ROOT}/src/rapi/rc_api_common.c"
  "${RCHEEVOS_ROOT}/src/rapi/rc_api_runtime.c"
  "${RCHEEVOS_ROOT}/src/rapi/rc_api_user.c"
)
target_compile_options(rcheevos_catalog PRIVATE -ffunction-sections -fdata-sections)
target_include_directories(rcheevos_catalog PRIVATE
  "${RCHEEVOS_ROOT}/include"
  "${RCHEEVOS_ROOT}/src"
  "${RCHEEVOS_ROOT}/src/rapi"
)

add_library(ra_catalog_lib STATIC catalog.cpp)
target_compile_options(ra_catalog_lib PRIVATE -ffunction-sections -fdata-sections)
target_include_directories(ra_catalog_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(ra_catalog_lib PRIVATE
  "${RCHEEVOS_ROOT}/include"
  "${RCHEEVOS_ROOT}/src"
  "${RCHEEVOS_ROOT}/src/rapi"
)
target_link_libraries(ra_catalog_lib PUBLIC ra_catalog_common rcheevos_catalog CURL::libcurl)

add_library(ra_catalog_test_lib STATIC catalog.cpp)
target_compile_definitions(ra_catalog_test_lib PRIVATE DUSK_RA_CATALOG_TESTING)
target_compile_options(ra_catalog_test_lib PRIVATE -ffunction-sections -fdata-sections)
target_include_directories(ra_catalog_test_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(ra_catalog_test_lib PRIVATE
  "${RCHEEVOS_ROOT}/include"
  "${RCHEEVOS_ROOT}/src"
  "${RCHEEVOS_ROOT}/src/rapi"
)
target_link_libraries(ra_catalog_test_lib PUBLIC ra_catalog_common rcheevos_catalog CURL::libcurl)

add_executable(ra-catalog main.cpp)
target_link_libraries(ra-catalog PRIVATE ra_catalog_lib)
target_link_options(ra-catalog PRIVATE -Wl,-dead_strip)

add_executable(ra-catalog-test "${DUSK_ROOT}/tests/unit/ra_catalog_test.cpp")
target_compile_definitions(ra-catalog-test PRIVATE DUSK_RA_CATALOG_TESTING)
target_link_libraries(ra-catalog-test PRIVATE ra_catalog_test_lib)
target_link_options(ra-catalog-test PRIVATE -Wl,-dead_strip)

enable_testing()
add_test(NAME ra-catalog-test COMMAND ra-catalog-test)
