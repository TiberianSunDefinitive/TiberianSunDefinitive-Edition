# The timing arithmetic is header-only; the validity rules it must satisfy are compiled in.
add_executable(NetTimingContract
    "${CMAKE_CURRENT_SOURCE_DIR}/nettimingcontract.cpp"
    "${CMAKE_SOURCE_DIR}/code/netsemantic.cpp"
)

target_compile_features(NetTimingContract PRIVATE cxx_std_20)

target_include_directories(NetTimingContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(NetTimingContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(NetTimingContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME nettiming COMMAND NetTimingContract)
