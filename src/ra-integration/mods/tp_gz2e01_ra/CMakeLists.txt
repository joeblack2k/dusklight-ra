add_library(tp_provider_core STATIC
    src/detectors.cpp
    src/provider_core.cpp
    ../ra_core/src/sha256.cpp
)
target_include_directories(tp_provider_core PUBLIC src)
ra_core_restricted_target(tp_provider_core)

if(RA_DUSK_MODERN_SDK)
    add_mod(tp-gz2e01-ra
        FEATURES game
        SOURCES src/mod.cpp
        MOD_JSON mod.json
    )
else()
    add_mod(tp-gz2e01-ra
        SOURCES src/mod.cpp
        MOD_JSON mod.json
    )
endif()
target_include_directories(tp-gz2e01-ra PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../include"
    "${CMAKE_CURRENT_LIST_DIR}/src"
)
target_link_libraries(tp-gz2e01-ra PRIVATE tp_provider_core)
ra_core_restricted_target(tp-gz2e01-ra)
