add_executable(BgfxRecoveryTest
    "${CMAKE_CURRENT_SOURCE_DIR}/bgfxrecoverytest.cpp"
)

target_compile_features(BgfxRecoveryTest PRIVATE cxx_std_20)

target_include_directories(BgfxRecoveryTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(BgfxRecoveryTest PRIVATE WIN32 _WINDOWS _MBCS)

target_compile_options(BgfxRecoveryTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(BgfxRecoveryTest PRIVATE kernel32 user32 shell32)

set_target_properties(BgfxRecoveryTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME bgfxrecovery COMMAND BgfxRecoveryTest)
