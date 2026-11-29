# The checksum parts and the Tiberium digest are header-only and have no engine dependencies.
add_executable(SyncPartsContract
    "${CMAKE_CURRENT_SOURCE_DIR}/syncpartscontract.cpp"
)

target_compile_features(SyncPartsContract PRIVATE cxx_std_20)

target_include_directories(SyncPartsContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(SyncPartsContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(SyncPartsContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME syncparts COMMAND SyncPartsContract)
