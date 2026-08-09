add_mod(ra-core-test-transport
    SOURCES
        src/mod.cpp
        ../ra_core/src/runtime_core.cpp
        ../ra_core/src/catalog_transport.cpp
    MOD_JSON mod.json
)
target_include_directories(ra-core-test-transport PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../include"
    "${DUSK_DIR}/include"
    "${CMAKE_CURRENT_LIST_DIR}/../ra_core/src"
    "${CMAKE_CURRENT_LIST_DIR}/../../disc"
    "${RCHEEVOS_ROOT}/include"
    "${RCHEEVOS_ROOT}/src"
    "${RCHEEVOS_ROOT}/src/rhash"
)
target_link_libraries(ra-core-test-transport PRIVATE
    dusklight_game_headers
    rcheevos_common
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
)
target_compile_definitions(ra-core-test-transport PRIVATE RA_ENABLE_FAKE_TRANSPORT=1)
ra_core_restricted_target(ra-core-test-transport)
