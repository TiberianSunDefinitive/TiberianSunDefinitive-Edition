add_executable(PsoCacheTest
    "${CMAKE_CURRENT_SOURCE_DIR}/psocachetest.cpp"
    "${CMAKE_SOURCE_DIR}/code/psocache.cpp"
)

target_compile_features(PsoCacheTest PRIVATE cxx_std_20)

target_include_directories(PsoCacheTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_compile_definitions(PsoCacheTest PRIVATE WIN32 _WINDOWS _MBCS)

target_compile_options(PsoCacheTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
)

target_link_libraries(PsoCacheTest PRIVATE kernel32 user32 shell32)

set_target_properties(PsoCacheTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME psocache COMMAND PsoCacheTest)
