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

if(RA_DUSK_NO_BUNDLE_LOADER AND RA_DUSK_MODERN_SDK AND APPLE)
    # Older Apple linkers reject the SDK's version-independent stub when it has no LC_UUID.
    # Game symbols remain unresolved until Dusklight loads the module.
    get_target_property(_ra_link_options tp-gz2e01-ra LINK_OPTIONS)
    set(_ra_dynamic_lookup_options "")
    foreach(_ra_link_option IN LISTS _ra_link_options)
        if(_ra_link_option STREQUAL "-Xlinker" OR
           _ra_link_option STREQUAL "-bundle_loader" OR
           _ra_link_option MATCHES "stub-macos")
            continue()
        endif()
        list(APPEND _ra_dynamic_lookup_options "${_ra_link_option}")
    endforeach()
    list(APPEND _ra_dynamic_lookup_options -undefined dynamic_lookup)
    set_target_properties(tp-gz2e01-ra PROPERTIES LINK_OPTIONS
        "${_ra_dynamic_lookup_options}")
endif()

target_include_directories(tp-gz2e01-ra PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../include"
    "${CMAKE_CURRENT_LIST_DIR}/src"
)
target_link_libraries(tp-gz2e01-ra PRIVATE tp_provider_core)
ra_core_restricted_target(tp-gz2e01-ra)
