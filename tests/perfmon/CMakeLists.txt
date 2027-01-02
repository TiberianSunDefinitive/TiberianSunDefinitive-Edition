add_executable(PerfMonContract
    "${CMAKE_CURRENT_SOURCE_DIR}/perfmontest.cpp"
)

target_compile_features(PerfMonContract PRIVATE cxx_std_20)

target_include_directories(PerfMonContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(PerfMonContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(PerfMonContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME perfmon COMMAND PerfMonContract)
