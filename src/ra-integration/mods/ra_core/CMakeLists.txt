add_mod(ra-core
    SOURCES
        src/mod.cpp
        src/runtime_core.cpp
        src/catalog_transport.cpp
        src/file_storage.cpp
    MOD_JSON mod.json
)

target_include_directories(ra-core PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../include"
    "${CMAKE_CURRENT_LIST_DIR}/src"
    "${CMAKE_CURRENT_LIST_DIR}/../../disc"
    "${RCHEEVOS_ROOT}/include"
    "${RCHEEVOS_ROOT}/src"
    "${RCHEEVOS_ROOT}/src/rhash"
)
target_compile_options(ra-core PRIVATE -ffunction-sections -fdata-sections -fvisibility=hidden)
target_link_libraries(ra-core PRIVATE ra_core_state ra_core_logical_disc
    ra_core_account_state ra_core_catalog_state ra_core_catalog_protocol
    ra_core_start_session ra_core_session_orchestrator ra_core_intent_store
    ra_core_award_scheduler ra_core_login_transport ra_core_ping_scheduler)

if(NOT RA_DUSK_MODERN_SDK AND APPLE)
    set(ra_core_exports "${CMAKE_CURRENT_BINARY_DIR}/ra-core.exports")
    file(GENERATE OUTPUT "${ra_core_exports}" CONTENT
"_mod_ctx
_mod_get_manifest
_mod_initialize
_mod_update
_mod_shutdown
")
    target_link_options(ra-core PRIVATE
        "-Wl,-exported_symbols_list,${ra_core_exports}"
        -Wl,-dead_strip
    )
elseif(NOT RA_DUSK_MODERN_SDK AND (ANDROID OR UNIX))
    set(ra_core_version_script "${CMAKE_CURRENT_BINARY_DIR}/ra-core.exports.map")
    file(GENERATE OUTPUT "${ra_core_version_script}" CONTENT
"{
  global:
    mod_ctx;
    mod_get_manifest;
    mod_initialize;
    mod_update;
    mod_shutdown;
  local: *;
};
")
    target_link_options(ra-core PRIVATE
        "-Wl,--version-script=${ra_core_version_script}"
        -Wl,--gc-sections
    )
    if(ANDROID)
        target_link_options(ra-core PRIVATE -Wl,--strip-debug)
    endif()
endif()
