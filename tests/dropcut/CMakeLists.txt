# The agreed drop cut-off is header-only.
add_executable(DropCutContract
    "${CMAKE_CURRENT_SOURCE_DIR}/dropcutcontract.cpp"
)

target_compile_features(DropCutContract PRIVATE cxx_std_20)

target_include_directories(DropCutContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(DropCutContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(DropCutContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME dropcut COMMAND DropCutContract)
