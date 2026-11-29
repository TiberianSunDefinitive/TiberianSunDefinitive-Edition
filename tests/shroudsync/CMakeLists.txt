add_executable(ShroudSync
    "${CMAKE_CURRENT_SOURCE_DIR}/shroudsynctest.cpp"
)

target_compile_features(ShroudSync PRIVATE cxx_std_20)

target_include_directories(ShroudSync PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_compile_definitions(ShroudSync PRIVATE WIN32 _WINDOWS _MBCS)

target_compile_options(ShroudSync PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
)

target_link_libraries(ShroudSync PRIVATE kernel32 user32 shell32)

set_target_properties(ShroudSync PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME shroudsync COMMAND ShroudSync)
