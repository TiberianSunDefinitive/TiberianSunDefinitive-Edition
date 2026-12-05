add_executable(RenderJobsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/renderjobstest.cpp"
    "${CMAKE_SOURCE_DIR}/code/renderjobs.cpp"
)

target_compile_features(RenderJobsTest PRIVATE cxx_std_20)

target_include_directories(RenderJobsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_compile_definitions(RenderJobsTest PRIVATE WIN32 _WINDOWS _MBCS)

target_compile_options(RenderJobsTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
)

target_link_libraries(RenderJobsTest PRIVATE kernel32 user32 shell32)

set_target_properties(RenderJobsTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME renderjobs COMMAND RenderJobsTest)
