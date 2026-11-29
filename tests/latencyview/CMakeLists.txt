# The smoothing, bands and text are header-only.
add_executable(LatencyViewContract
    "${CMAKE_CURRENT_SOURCE_DIR}/latencyviewcontract.cpp"
)

target_compile_features(LatencyViewContract PRIVATE cxx_std_20)

target_include_directories(LatencyViewContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(LatencyViewContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(LatencyViewContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME latencyview COMMAND LatencyViewContract)
