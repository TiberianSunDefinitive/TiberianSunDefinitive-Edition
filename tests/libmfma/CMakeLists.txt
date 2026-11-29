# Compares the math library's results with and without its FMA3 code paths.
add_executable(LibmFmaContract
    "${CMAKE_CURRENT_SOURCE_DIR}/libmfmacontract.cpp"
)

target_compile_features(LibmFmaContract PRIVATE cxx_std_20)

target_compile_options(LibmFmaContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus /fp:precise>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus /fp:precise>
)

set_target_properties(LibmFmaContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME libmfma COMMAND LibmFmaContract)
