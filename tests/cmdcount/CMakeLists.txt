# The command count widening is header-only.
add_executable(CmdCountContract
    "${CMAKE_CURRENT_SOURCE_DIR}/cmdcountcontract.cpp"
)

target_compile_features(CmdCountContract PRIVATE cxx_std_20)

target_include_directories(CmdCountContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(CmdCountContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(CmdCountContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cmdcount COMMAND CmdCountContract)
