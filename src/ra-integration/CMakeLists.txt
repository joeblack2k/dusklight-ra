cmake_minimum_required(VERSION 3.25)
project(ra_core_runtime_shell LANGUAGES C CXX)

option(RA_ENABLE_FAKE_TRANSPORT "Build the development-only RA fake transport" OFF)
if(RA_ENABLE_FAKE_TRANSPORT AND CMAKE_BUILD_TYPE STREQUAL "Release")
    message(FATAL_ERROR "RA_ENABLE_FAKE_TRANSPORT is forbidden in Release builds")
endif()
option(RA_DUSK_NO_BUNDLE_LOADER
    "Use macOS dynamic symbol lookup instead of the Dusklight link stub" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(DUSK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../dusklight" CACHE PATH "Dusklight source root")
get_filename_component(DUSK_DIR "${DUSK_DIR}" ABSOLUTE)
get_filename_component(DUSK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(RCHEEVOS_ROOT "${DUSK_ROOT}/third_party/rcheevos" CACHE PATH "Pinned rcheevos source root")

if(EXISTS "${DUSK_DIR}/sdk/include/mods/api.h")
    set(RA_DUSK_MODERN_SDK ON)
    set(DUSK_SDK_DIR "${DUSK_DIR}/sdk")
    set(DUSK_SDK_INCLUDE_DIR "${DUSK_SDK_DIR}/include")
    add_subdirectory("${DUSK_SDK_DIR}" "${CMAKE_BINARY_DIR}/dusklight-sdk" EXCLUDE_FROM_ALL)
else()
    set(RA_DUSK_MODERN_SDK OFF)
    set(DUSK_SDK_DIR "${DUSK_DIR}")
    set(DUSK_SDK_INCLUDE_DIR "${DUSK_DIR}/include")
    include("${DUSK_DIR}/cmake/GameABIConfig.cmake")
    include("${DUSK_DIR}/cmake/ModSDK.cmake")
endif()

if(RA_DUSK_MODERN_SDK)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
endif()

if(NOT EXISTS "${DUSK_SDK_INCLUDE_DIR}/mods/api.h" OR
   NOT EXISTS "${RCHEEVOS_ROOT}/include/rc_hash.h")
    message(FATAL_ERROR "ra-core requires the local pinned Dusklight services and rcheevos")
endif()

# Keep the small compatibility ABI headers visible to every static subtarget as well as the
# packaged mods. The directory order lets them include the host SDK's native header when present.
include_directories(BEFORE "${CMAKE_CURRENT_SOURCE_DIR}/include" "${DUSK_SDK_INCLUDE_DIR}")

function(ra_core_restricted_target target_name)
    target_compile_options(${target_name} PRIVATE
        -ffunction-sections
        -fdata-sections
        -fvisibility=hidden
    )
    set_target_properties(${target_name} PROPERTIES
        C_VISIBILITY_PRESET hidden
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
endfunction()

add_library(rcheevos_common STATIC
    "${RCHEEVOS_ROOT}/src/rc_compat.c"
    "${RCHEEVOS_ROOT}/src/rc_util.c"
)
target_include_directories(rcheevos_common PRIVATE
    "${RCHEEVOS_ROOT}/include"
    "${RCHEEVOS_ROOT}/src"
)
ra_core_restricted_target(rcheevos_common)

add_library(rcheevos_session STATIC
    "${RCHEEVOS_ROOT}/src/rapi/rc_api_common.c"
    "${RCHEEVOS_ROOT}/src/rapi/rc_api_user.c"
)
target_include_directories(rcheevos_session PRIVATE
    "${RCHEEVOS_ROOT}/include"
    "${RCHEEVOS_ROOT}/src"
    "${RCHEEVOS_ROOT}/src/rapi"
)
target_link_libraries(rcheevos_session PUBLIC rcheevos_common)
ra_core_restricted_target(rcheevos_session)

add_library(rcheevos_hash STATIC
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
target_link_libraries(rcheevos_hash PUBLIC rcheevos_common)
ra_core_restricted_target(rcheevos_hash)

add_library(ra_core_state STATIC
    mods/ra_core/src/session_core.cpp
)
target_include_directories(ra_core_state PUBLIC mods/ra_core/src)
target_include_directories(ra_core_state PRIVATE
    "${RCHEEVOS_ROOT}/include"
    "${RCHEEVOS_ROOT}/src"
    "${RCHEEVOS_ROOT}/src/rapi"
)
ra_core_restricted_target(ra_core_state)

add_library(ra_core_account_state STATIC
    mods/ra_core/src/account_state.cpp
)
target_include_directories(ra_core_account_state PUBLIC mods/ra_core/src)
target_include_directories(ra_core_account_state PRIVATE "${DUSK_DIR}/include")
ra_core_restricted_target(ra_core_account_state)

add_library(ra_core_catalog_state STATIC
    mods/ra_core/src/catalog_state.cpp
)
target_include_directories(ra_core_catalog_state PUBLIC mods/ra_core/src)
target_include_directories(ra_core_catalog_state PRIVATE "${DUSK_DIR}/include")
ra_core_restricted_target(ra_core_catalog_state)

add_library(ra_core_intent_store STATIC
    mods/ra_core/src/intent_store.cpp
    mods/ra_core/src/intent_store_confirm.cpp
    mods/ra_core/src/sha256.cpp
)
target_include_directories(ra_core_intent_store PUBLIC mods/ra_core/src)
target_include_directories(ra_core_intent_store PRIVATE "${DUSK_DIR}/include")
ra_core_restricted_target(ra_core_intent_store)

add_library(rcheevos_catalog_protocol STATIC
    "${RCHEEVOS_ROOT}/src/rc_compat.c"
    "${RCHEEVOS_ROOT}/src/rc_util.c"
    "${RCHEEVOS_ROOT}/src/rhash/md5.c"
    "${RCHEEVOS_ROOT}/src/rcheevos/format.c"
    "${RCHEEVOS_ROOT}/src/rcheevos/alloc.c"
    "${RCHEEVOS_ROOT}/src/rcheevos/condition.c"
    "${RCHEEVOS_ROOT}/src/rcheevos/condset.c"
    "${RCHEEVOS_ROOT}/src/rcheevos/memref.c"
    "${RCHEEVOS_ROOT}/src/rcheevos/operand.c"
    "${RCHEEVOS_ROOT}/src/rcheevos/runtime.c"
    "${RCHEEVOS_ROOT}/src/rcheevos/trigger.c"
    "${RCHEEVOS_ROOT}/src/rcheevos/value.c"
    "${RCHEEVOS_ROOT}/src/rapi/rc_api_common.c"
    "${RCHEEVOS_ROOT}/src/rapi/rc_api_runtime.c"
)
target_include_directories(rcheevos_catalog_protocol PRIVATE
    "${RCHEEVOS_ROOT}/include"
    "${RCHEEVOS_ROOT}/src"
    "${RCHEEVOS_ROOT}/src/rapi"
)
ra_core_restricted_target(rcheevos_catalog_protocol)

add_library(ra_core_catalog_protocol STATIC
    mods/ra_core/src/definition_identity.cpp
    mods/ra_core/src/sha256.cpp
    mods/ra_core/src/mapping_definition_gate.cpp
    mods/ra_core/src/protocol/raw_catalog_enums.cpp
    mods/ra_core/src/protocol/catalog_protocol.cpp
)
target_include_directories(ra_core_catalog_protocol PUBLIC mods/ra_core/src)
target_include_directories(ra_core_catalog_protocol PRIVATE
    "${DUSK_DIR}/include"
    "${RCHEEVOS_ROOT}/include"
    "${RCHEEVOS_ROOT}/src"
    "${RCHEEVOS_ROOT}/src/rhash"
    "${RCHEEVOS_ROOT}/src/rapi"
)
target_link_libraries(ra_core_catalog_protocol PUBLIC
    ra_core_catalog_state
    rcheevos_catalog_protocol
)
ra_core_restricted_target(ra_core_catalog_protocol)

add_library(ra_core_rcheevos_protocol STATIC mods/ra_core/src/protocol/rcheevos_protocol.cpp)
target_include_directories(ra_core_rcheevos_protocol PUBLIC mods/ra_core/src)
target_include_directories(ra_core_rcheevos_protocol PRIVATE "${DUSK_DIR}/include" "${RCHEEVOS_ROOT}/include" "${RCHEEVOS_ROOT}/src" "${RCHEEVOS_ROOT}/src/rapi")
target_link_libraries(ra_core_rcheevos_protocol PUBLIC rcheevos_catalog_protocol rcheevos_session)
ra_core_restricted_target(ra_core_rcheevos_protocol)

add_library(ra_core_award_protocol STATIC mods/ra_core/src/protocol/award_protocol.cpp)
target_include_directories(ra_core_award_protocol PUBLIC mods/ra_core/src)
target_include_directories(ra_core_award_protocol PRIVATE
    "${DUSK_DIR}/include"
    "${RCHEEVOS_ROOT}/include"
    "${RCHEEVOS_ROOT}/src"
    "${RCHEEVOS_ROOT}/src/rapi"
)
target_link_libraries(ra_core_award_protocol PUBLIC ra_core_rcheevos_protocol)
ra_core_restricted_target(ra_core_award_protocol)

add_library(ra_core_award_transport STATIC
    mods/ra_core/src/award_transport.cpp)
target_include_directories(ra_core_award_transport PUBLIC mods/ra_core/src)
target_include_directories(ra_core_award_transport PRIVATE "${DUSK_DIR}/include")
target_link_libraries(ra_core_award_transport PUBLIC ra_core_award_protocol)
ra_core_restricted_target(ra_core_award_transport)

add_library(ra_core_award_scheduler STATIC
    mods/ra_core/src/award_scheduler.cpp)
target_include_directories(ra_core_award_scheduler PUBLIC mods/ra_core/src)
target_include_directories(ra_core_award_scheduler PRIVATE "${DUSK_DIR}/include")
target_link_libraries(ra_core_award_scheduler PUBLIC ra_core_award_transport
    ra_core_intent_store)
ra_core_restricted_target(ra_core_award_scheduler)

add_library(ra_core_start_session STATIC
    mods/ra_core/src/start_session_core.cpp
    mods/ra_core/src/start_session_transport.cpp
)
target_include_directories(ra_core_start_session PUBLIC mods/ra_core/src)
target_include_directories(ra_core_start_session PRIVATE
    "${DUSK_DIR}/include"
    "${RCHEEVOS_ROOT}/include"
    "${RCHEEVOS_ROOT}/src"
    "${RCHEEVOS_ROOT}/src/rapi"
)
target_link_libraries(ra_core_start_session PUBLIC ra_core_state ra_core_rcheevos_protocol)
ra_core_restricted_target(ra_core_start_session)

add_library(ra_core_login_protocol STATIC mods/ra_core/src/protocol/login_protocol.cpp)
target_include_directories(ra_core_login_protocol PUBLIC mods/ra_core/src)
target_include_directories(ra_core_login_protocol PRIVATE "${DUSK_DIR}/include" "${RCHEEVOS_ROOT}/include" "${RCHEEVOS_ROOT}/src" "${RCHEEVOS_ROOT}/src/rapi")
target_link_libraries(ra_core_login_protocol PUBLIC ra_core_rcheevos_protocol ra_core_account_state)
ra_core_restricted_target(ra_core_login_protocol)

add_library(ra_core_login_transport STATIC mods/ra_core/src/login_transport.cpp)
target_include_directories(ra_core_login_transport PUBLIC mods/ra_core/src)
target_include_directories(ra_core_login_transport PRIVATE "${DUSK_DIR}/include")
target_link_libraries(ra_core_login_transport PUBLIC ra_core_login_protocol)
ra_core_restricted_target(ra_core_login_transport)

add_library(ra_core_session_orchestrator STATIC
    mods/ra_core/src/session_orchestrator.cpp
)
target_include_directories(ra_core_session_orchestrator PUBLIC mods/ra_core/src)
target_include_directories(ra_core_session_orchestrator PRIVATE "${DUSK_DIR}/include")
target_link_libraries(ra_core_session_orchestrator PUBLIC
    ra_core_account_state
    ra_core_catalog_protocol
    ra_core_start_session
)
ra_core_restricted_target(ra_core_session_orchestrator)

add_library(ra_core_logical_disc STATIC disc/logical_disc.cpp)
target_include_directories(ra_core_logical_disc PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/disc"
)
target_include_directories(ra_core_logical_disc PRIVATE
    "${RCHEEVOS_ROOT}/include"
)
target_link_libraries(ra_core_logical_disc PUBLIC rcheevos_hash)
ra_core_restricted_target(ra_core_logical_disc)

add_subdirectory(mods/ra_core)
add_subdirectory(mods/tp_gz2e01_ra)
if(RA_ENABLE_FAKE_TRANSPORT)
    add_subdirectory(mods/ra_core_test_transport)
endif()

add_library(ra_core_ping_protocol STATIC mods/ra_core/src/protocol/ping_protocol.cpp)
target_include_directories(ra_core_ping_protocol PUBLIC mods/ra_core/src)
target_include_directories(ra_core_ping_protocol PRIVATE "${DUSK_DIR}/include" "${RCHEEVOS_ROOT}/include" "${RCHEEVOS_ROOT}/src" "${RCHEEVOS_ROOT}/src/rapi")
target_link_libraries(ra_core_ping_protocol PUBLIC ra_core_rcheevos_protocol)
ra_core_restricted_target(ra_core_ping_protocol)
add_library(ra_core_ping_transport STATIC mods/ra_core/src/ping_transport.cpp)
target_include_directories(ra_core_ping_transport PUBLIC mods/ra_core/src)
target_include_directories(ra_core_ping_transport PRIVATE "${DUSK_DIR}/include")
target_link_libraries(ra_core_ping_transport PUBLIC ra_core_ping_protocol)
ra_core_restricted_target(ra_core_ping_transport)
add_library(ra_core_ping_scheduler STATIC mods/ra_core/src/ping_scheduler.cpp)
target_include_directories(ra_core_ping_scheduler PUBLIC mods/ra_core/src)
target_include_directories(ra_core_ping_scheduler PRIVATE "${DUSK_DIR}/include")
target_link_libraries(ra_core_ping_scheduler PUBLIC ra_core_ping_transport)
ra_core_restricted_target(ra_core_ping_scheduler)

include(CTest)
if(BUILD_TESTING)
    add_executable(tp_provider_core_test tests/tp_provider_core_test.cpp)
    target_include_directories(tp_provider_core_test PRIVATE mods/tp_gz2e01_ra/src)
    target_link_libraries(tp_provider_core_test PRIVATE tp_provider_core)
    ra_core_restricted_target(tp_provider_core_test)
    add_test(NAME tp-provider-core COMMAND tp_provider_core_test)
    set_tests_properties(tp-provider-core PROPERTIES
        WORKING_DIRECTORY "${DUSK_ROOT}")
    add_test(NAME tp-mapping-coverage
        COMMAND "${DUSK_ROOT}/scripts/check-mapping-coverage.sh" --require-full)
    set_tests_properties(tp-mapping-coverage PROPERTIES
        WORKING_DIRECTORY "${DUSK_ROOT}")

    add_library(ra_core_catalog_test_rcheevos STATIC
        "${RCHEEVOS_ROOT}/src/rcheevos/alloc.c"
        "${RCHEEVOS_ROOT}/src/rcheevos/condition.c"
        "${RCHEEVOS_ROOT}/src/rcheevos/condset.c"
        "${RCHEEVOS_ROOT}/src/rcheevos/memref.c"
        "${RCHEEVOS_ROOT}/src/rcheevos/operand.c"
        "${RCHEEVOS_ROOT}/src/rcheevos/runtime.c"
        "${RCHEEVOS_ROOT}/src/rcheevos/trigger.c"
        "${RCHEEVOS_ROOT}/src/rcheevos/value.c")
    target_include_directories(ra_core_catalog_test_rcheevos PRIVATE
        "${RCHEEVOS_ROOT}/include" "${RCHEEVOS_ROOT}/src")

    add_executable(ra_core_session_test tests/session_core_test.cpp)
    target_include_directories(ra_core_session_test PRIVATE "${DUSK_DIR}/include")
    target_link_libraries(ra_core_session_test PRIVATE ra_core_start_session)
    if(APPLE)
        target_link_options(ra_core_session_test PRIVATE -Wl,-dead_strip)
    elseif(UNIX)
        target_link_options(ra_core_session_test PRIVATE -Wl,--gc-sections)
    endif()

    add_executable(ra_core_runtime_test
        tests/runtime_core_test.cpp
        tests/award_service_c_testmod.c
        mods/ra_core/src/mod.cpp
        mods/ra_core/src/runtime_core.cpp
        mods/ra_core/src/catalog_transport.cpp
        mods/ra_core/src/file_storage.cpp
        tests/account_secret_storage_fake.c
        tests/catalog_persistent_storage_fake.c
    )
    target_compile_definitions(ra_core_runtime_test PRIVATE RA_CORE_HASH_TEST_MODE=1)
    target_include_directories(ra_core_runtime_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/mods/ra_core/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/disc"
        "${RCHEEVOS_ROOT}/include"
        "${RCHEEVOS_ROOT}/src"
    )
    target_link_libraries(ra_core_runtime_test PRIVATE
        dusklight_game_headers
        ra_core_state
        ra_core_logical_disc
        ra_core_account_state
        ra_core_catalog_state
        ra_core_catalog_protocol
        ra_core_start_session
        ra_core_session_orchestrator
        ra_core_intent_store
        ra_core_award_scheduler
        ra_core_login_protocol
        ra_core_login_transport
        ra_core_ping_scheduler
    )
    ra_core_restricted_target(ra_core_runtime_test)
    if(APPLE)
        target_link_options(ra_core_runtime_test PRIVATE -Wl,-dead_strip)
    elseif(UNIX)
        target_link_options(ra_core_runtime_test PRIVATE -Wl,--gc-sections)
    endif()

    add_test(NAME ra-core-session-kernel COMMAND ra_core_session_test)
    add_test(NAME ra-core-runtime-shell COMMAND ra_core_runtime_test)

    add_executable(ra_core_account_state_test
        tests/account_state_test.cpp
        tests/account_secret_storage_fake.c
    )
    target_include_directories(ra_core_account_state_test PRIVATE
        "${DUSK_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/mods/ra_core/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests"
    )
    target_link_libraries(ra_core_account_state_test PRIVATE ra_core_account_state)
    ra_core_restricted_target(ra_core_account_state_test)
    if(APPLE)
        target_link_options(ra_core_account_state_test PRIVATE -Wl,-dead_strip)
    elseif(UNIX)
        target_link_options(ra_core_account_state_test PRIVATE -Wl,--gc-sections)
    endif()

    add_test(NAME ra-core-account-state COMMAND ra_core_account_state_test)

    add_executable(ra_core_catalog_state_test
        tests/catalog_state_test.cpp
        tests/catalog_persistent_storage_fake.c
    )
    target_include_directories(ra_core_catalog_state_test PRIVATE
        "${DUSK_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/mods/ra_core/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests"
    )
    target_link_libraries(ra_core_catalog_state_test PRIVATE ra_core_catalog_state)
    ra_core_restricted_target(ra_core_catalog_state_test)
    if(APPLE)
        target_link_options(ra_core_catalog_state_test PRIVATE -Wl,-dead_strip)
    elseif(UNIX)
        target_link_options(ra_core_catalog_state_test PRIVATE -Wl,--gc-sections)
    endif()

    add_test(NAME ra-core-catalog-state COMMAND ra_core_catalog_state_test)

    add_executable(ra_core_intent_store_test
        tests/intent_store_test.cpp
        tests/catalog_persistent_storage_fake.c)
    target_include_directories(ra_core_intent_store_test PRIVATE
        "${DUSK_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/mods/ra_core/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    target_link_libraries(ra_core_intent_store_test PRIVATE ra_core_intent_store)
    ra_core_restricted_target(ra_core_intent_store_test)
    add_test(NAME ra-core-intent-store COMMAND ra_core_intent_store_test)

    add_executable(ra_core_catalog_protocol_test tests/catalog_protocol_test.cpp)
    target_include_directories(ra_core_catalog_protocol_test PRIVATE
        "${DUSK_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/mods/ra_core/src"
    )
    target_link_libraries(ra_core_catalog_protocol_test PRIVATE ra_core_catalog_protocol)
    ra_core_restricted_target(ra_core_catalog_protocol_test)
    if(APPLE)
        target_link_options(ra_core_catalog_protocol_test PRIVATE -Wl,-dead_strip)
    elseif(UNIX)
        target_link_options(ra_core_catalog_protocol_test PRIVATE -Wl,--gc-sections)
    endif()
    add_test(NAME ra-core-catalog-protocol COMMAND ra_core_catalog_protocol_test)
    set_tests_properties(ra-core-catalog-protocol PROPERTIES WORKING_DIRECTORY "${DUSK_ROOT}")

    add_executable(ra_core_login_protocol_test tests/login_protocol_test.cpp)
    target_include_directories(ra_core_login_protocol_test PRIVATE "${DUSK_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/mods/ra_core/src")
    target_link_libraries(ra_core_login_protocol_test PRIVATE ra_core_login_protocol)
    ra_core_restricted_target(ra_core_login_protocol_test)
    add_test(NAME ra-core-login-protocol COMMAND ra_core_login_protocol_test)

    add_executable(ra_core_login_transport_test tests/login_transport_test.cpp)
    target_include_directories(ra_core_login_transport_test PRIVATE "${DUSK_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/mods/ra_core/src")
    target_link_libraries(ra_core_login_transport_test PRIVATE ra_core_login_transport)
    ra_core_restricted_target(ra_core_login_transport_test)
    add_test(NAME ra-core-login-transport COMMAND ra_core_login_transport_test)

    add_executable(ra_core_award_protocol_test tests/award_protocol_test.cpp)
    target_include_directories(ra_core_award_protocol_test PRIVATE
        "${DUSK_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/mods/ra_core/src"
        "${RCHEEVOS_ROOT}/include"
        "${RCHEEVOS_ROOT}/src"
        "${RCHEEVOS_ROOT}/src/rapi"
    )
    target_link_libraries(ra_core_award_protocol_test PRIVATE ra_core_award_protocol)
    ra_core_restricted_target(ra_core_award_protocol_test)
    if(APPLE)
        target_link_options(ra_core_award_protocol_test PRIVATE -Wl,-dead_strip)
    elseif(UNIX)
        target_link_options(ra_core_award_protocol_test PRIVATE -Wl,--gc-sections)
    endif()
    add_test(NAME ra-core-award-protocol COMMAND ra_core_award_protocol_test)

    add_executable(ra_core_award_transport_test tests/award_transport_test.cpp)
    target_include_directories(ra_core_award_transport_test PRIVATE
        "${DUSK_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/mods/ra_core/src")
    target_link_libraries(ra_core_award_transport_test PRIVATE ra_core_award_transport)
    ra_core_restricted_target(ra_core_award_transport_test)
    if(APPLE)
        target_link_options(ra_core_award_transport_test PRIVATE -Wl,-dead_strip)
    elseif(UNIX)
        target_link_options(ra_core_award_transport_test PRIVATE -Wl,--gc-sections)
    endif()
    add_test(NAME ra-core-award-transport COMMAND ra_core_award_transport_test)

    add_executable(ra_core_award_scheduler_test
        tests/award_scheduler_test.cpp
        tests/catalog_persistent_storage_fake.c)
    target_include_directories(ra_core_award_scheduler_test PRIVATE
        "${DUSK_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/mods/ra_core/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    target_link_libraries(ra_core_award_scheduler_test PRIVATE ra_core_award_scheduler)
    ra_core_restricted_target(ra_core_award_scheduler_test)
    if(APPLE)
        target_link_options(ra_core_award_scheduler_test PRIVATE -Wl,-dead_strip)
    elseif(UNIX)
        target_link_options(ra_core_award_scheduler_test PRIVATE -Wl,--gc-sections)
    endif()
    add_test(NAME ra-core-award-scheduler COMMAND ra_core_award_scheduler_test)

    add_executable(ra_core_ping_protocol_test tests/ping_protocol_test.cpp)
    target_include_directories(ra_core_ping_protocol_test PRIVATE
        "${DUSK_DIR}/include"
        mods/ra_core/src)
    target_link_libraries(ra_core_ping_protocol_test PRIVATE
        ra_core_ping_protocol
        ra_core_catalog_test_rcheevos)
    ra_core_restricted_target(ra_core_ping_protocol_test)
    add_test(NAME ra-core-ping-protocol COMMAND ra_core_ping_protocol_test)

    add_executable(ra_core_ping_transport_test tests/ping_transport_test.cpp)
    target_include_directories(ra_core_ping_transport_test PRIVATE "${DUSK_DIR}/include" mods/ra_core/src)
    target_link_libraries(ra_core_ping_transport_test PRIVATE
        ra_core_ping_transport
        ra_core_catalog_test_rcheevos)
    ra_core_restricted_target(ra_core_ping_transport_test)
    add_test(NAME ra-core-ping-transport COMMAND ra_core_ping_transport_test)

    add_executable(ra_core_ping_scheduler_test tests/ping_scheduler_test.cpp)
    target_include_directories(ra_core_ping_scheduler_test PRIVATE "${DUSK_DIR}/include" mods/ra_core/src)
    target_link_libraries(ra_core_ping_scheduler_test PRIVATE
        ra_core_ping_scheduler
        ra_core_catalog_test_rcheevos)
    ra_core_restricted_target(ra_core_ping_scheduler_test)
    add_test(NAME ra-core-ping-scheduler COMMAND ra_core_ping_scheduler_test)

    add_executable(ra_core_session_orchestrator_test
        tests/session_orchestrator_test.cpp
        tests/account_secret_storage_fake.c
        tests/catalog_persistent_storage_fake.c
    )
    target_include_directories(ra_core_session_orchestrator_test PRIVATE
        "${DUSK_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/mods/ra_core/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests"
    )
    target_link_libraries(ra_core_session_orchestrator_test PRIVATE
        ra_core_session_orchestrator
    )
    ra_core_restricted_target(ra_core_session_orchestrator_test)
    if(APPLE)
        target_link_options(ra_core_session_orchestrator_test PRIVATE -Wl,-dead_strip)
    elseif(UNIX)
        target_link_options(ra_core_session_orchestrator_test PRIVATE -Wl,--gc-sections)
    endif()
    add_test(NAME ra-core-session-orchestrator COMMAND ra_core_session_orchestrator_test)
    set_tests_properties(ra-core-session-orchestrator PROPERTIES
        WORKING_DIRECTORY "${DUSK_ROOT}")

    add_executable(ra_core_catalog_transport_test
        tests/catalog_transport_test.cpp
        tests/account_secret_storage_fake.c
        tests/catalog_persistent_storage_fake.c
        mods/ra_core/src/catalog_transport.cpp)
    target_include_directories(ra_core_catalog_transport_test PRIVATE
        "${DUSK_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/mods/ra_core/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    target_link_libraries(ra_core_catalog_transport_test PRIVATE
        ra_core_session_orchestrator ra_core_catalog_test_rcheevos)
    ra_core_restricted_target(ra_core_catalog_transport_test)
    add_test(NAME ra-core-catalog-transport COMMAND ra_core_catalog_transport_test)
    set_tests_properties(ra-core-catalog-transport PROPERTIES WORKING_DIRECTORY "${DUSK_ROOT}")

    set_tests_properties(
        tp-provider-core
        tp-mapping-coverage
        ra-core-session-kernel
        ra-core-runtime-shell
        ra-core-account-state
        ra-core-catalog-state
        ra-core-catalog-protocol
        ra-core-session-orchestrator
        ra-core-intent-store
        ra-core-ping-protocol
        ra-core-ping-transport
        ra-core-ping-scheduler
        PROPERTIES TIMEOUT 30)
endif()
