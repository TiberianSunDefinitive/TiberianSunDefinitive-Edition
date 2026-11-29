# The fingerprint ring has no engine dependencies and is compiled straight into the harness.
add_executable(SyncPrintContract
    "${CMAKE_CURRENT_SOURCE_DIR}/syncprintcontract.cpp"
    "${CMAKE_SOURCE_DIR}/code/syncprint.cpp"
)

target_compile_features(SyncPrintContract PRIVATE cxx_std_20)

target_include_directories(SyncPrintContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(SyncPrintContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(SyncPrintContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME syncprint COMMAND SyncPrintContract)
