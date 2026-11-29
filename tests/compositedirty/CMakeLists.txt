add_executable(CompositeDirty
    "${CMAKE_CURRENT_SOURCE_DIR}/compositedirtytest.cpp"
)

target_compile_features(CompositeDirty PRIVATE cxx_std_20)

target_include_directories(CompositeDirty PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_compile_definitions(CompositeDirty PRIVATE WIN32 _WINDOWS _MBCS)

target_compile_options(CompositeDirty PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
)

target_link_libraries(CompositeDirty PRIVATE kernel32 user32 shell32)

set_target_properties(CompositeDirty PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME compositedirty COMMAND CompositeDirty)
