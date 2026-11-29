# Scans the engine sources for wall-clock reads, C library random numbers and pointer-keyed
# associative containers, which must not be added to simulation code. Existing uses are recorded in
# baseline.txt, so the test fails only for a new one.
add_executable(SimLint
    "${CMAKE_CURRENT_SOURCE_DIR}/simlint.cpp"
)

target_compile_features(SimLint PRIVATE cxx_std_20)

target_compile_definitions(SimLint PRIVATE
    SIMLINT_SOURCE_DIR="${CMAKE_SOURCE_DIR}/code"
    SIMLINT_BASELINE="${CMAKE_CURRENT_SOURCE_DIR}/baseline.txt"
)

target_compile_options(SimLint PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(SimLint PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME simlint COMMAND SimLint)
