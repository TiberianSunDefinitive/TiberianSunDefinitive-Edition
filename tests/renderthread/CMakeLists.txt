add_executable(RenderThreadTest
    "${CMAKE_CURRENT_SOURCE_DIR}/renderthreadtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/renderthread.cpp"
)

target_compile_features(RenderThreadTest PRIVATE cxx_std_20)

target_include_directories(RenderThreadTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_compile_definitions(RenderThreadTest PRIVATE WIN32 _WINDOWS _MBCS)

target_compile_options(RenderThreadTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
)

target_link_libraries(RenderThreadTest PRIVATE kernel32 user32 shell32)

set_target_properties(RenderThreadTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME renderthread COMMAND RenderThreadTest)
