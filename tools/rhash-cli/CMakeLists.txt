cmake_minimum_required(VERSION 3.25)
project(rhash_cli LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(DUSK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(RCHEEVOS_ROOT "${DUSK_ROOT}/third_party/rcheevos")
set(NOD_ROOT "${DUSK_ROOT}/third_party/nod")
set(NOD_MANIFEST "${NOD_ROOT}/nod-ffi/Cargo.toml")
set(NOD_LIBRARY "${CMAKE_BINARY_DIR}/cargo/release/libnod.a")

if(NOT EXISTS "${RCHEEVOS_ROOT}/include/rc_hash.h" OR NOT EXISTS "${NOD_MANIFEST}")
  message(FATAL_ERROR "Run scripts/bootstrap.sh before configuring rhash-cli")
endif()

find_program(CARGO_EXECUTABLE cargo REQUIRED)
add_custom_command(
  OUTPUT "${NOD_LIBRARY}"
  COMMAND "${CARGO_EXECUTABLE}" build --offline --locked --release --no-default-features
          --features compress-bzip2-static,compress-lzma-static,compress-zlib-static,compress-zstd-static,threading
          --manifest-path "${NOD_MANIFEST}"
          --target-dir "${CMAKE_BINARY_DIR}/cargo"
  WORKING_DIRECTORY "${NOD_ROOT}"
  DEPENDS "${NOD_MANIFEST}" "${NOD_ROOT}/Cargo.lock"
  VERBATIM
)
add_custom_target(nod_ffi DEPENDS "${NOD_LIBRARY}")
add_library(nod STATIC IMPORTED GLOBAL)
set_target_properties(nod PROPERTIES IMPORTED_LOCATION "${NOD_LIBRARY}")
add_dependencies(nod nod_ffi)

add_library(rcheevos_hash STATIC
  "${RCHEEVOS_ROOT}/src/rc_compat.c"
  "${RCHEEVOS_ROOT}/src/rc_util.c"
  "${RCHEEVOS_ROOT}/src/rhash/cdreader.c"
  "${RCHEEVOS_ROOT}/src/rhash/hash.c"
  "${RCHEEVOS_ROOT}/src/rhash/hash_disc.c"
  "${RCHEEVOS_ROOT}/src/rhash/md5.c"
)
target_compile_definitions(rcheevos_hash PRIVATE
  RC_HASH_NO_ENCRYPTED
  RC_HASH_NO_ROM
  RC_HASH_NO_ZIP
)
target_include_directories(rcheevos_hash PRIVATE
  "${RCHEEVOS_ROOT}/include"
  "${RCHEEVOS_ROOT}/src"
  "${RCHEEVOS_ROOT}/src/rhash"
)

add_library(logical_disc STATIC "${DUSK_ROOT}/src/ra-integration/disc/logical_disc.cpp")
target_include_directories(logical_disc PUBLIC
  "${DUSK_ROOT}/src/ra-integration/disc"
  "${RCHEEVOS_ROOT}/include"
)
target_link_libraries(logical_disc PUBLIC rcheevos_hash)

add_executable(rhash-cli main.cpp nod_disc.cpp)
target_include_directories(rhash-cli PRIVATE
  "${DUSK_ROOT}/src/ra-integration/disc"
  "${NOD_ROOT}/nod-ffi/include"
)
target_link_libraries(rhash-cli PRIVATE logical_disc nod)

add_executable(rhash-disc-test "${DUSK_ROOT}/tests/unit/rhash_disc_test.cpp")
target_include_directories(rhash-disc-test PRIVATE "${DUSK_ROOT}/src/ra-integration/disc")
target_link_libraries(rhash-disc-test PRIVATE logical_disc)

enable_testing()
add_test(NAME rhash-disc-test COMMAND rhash-disc-test)
