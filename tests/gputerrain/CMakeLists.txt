add_executable(GpuTerrainTest
    "${CMAKE_CURRENT_SOURCE_DIR}/gputerrain_test.cpp"
)

target_compile_features(GpuTerrainTest PRIVATE cxx_std_20)

target_include_directories(GpuTerrainTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_compile_definitions(GpuTerrainTest PRIVATE WIN32 _WINDOWS _MBCS)

target_compile_options(GpuTerrainTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
)

target_link_libraries(GpuTerrainTest PRIVATE kernel32 user32 shell32)

set_target_properties(GpuTerrainTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME gputerrain COMMAND GpuTerrainTest)
