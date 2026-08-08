add_library(tp_provider_core STATIC
    src/provider_core.cpp
    ../ra_core/src/sha256.cpp
)
target_include_directories(tp_provider_core PUBLIC src)
ra_core_restricted_target(tp_provider_core)
