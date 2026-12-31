add_executable(HudAnimCameoTest
    "${CMAKE_CURRENT_SOURCE_DIR}/hudanimcameotest.cpp"
    "${CMAKE_SOURCE_DIR}/code/zstdfile.cpp"
)

target_compile_features(HudAnimCameoTest PRIVATE cxx_std_20)

target_include_directories(HudAnimCameoTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(HudAnimCameoTest PRIVATE zstd)

target_compile_definitions(HudAnimCameoTest PRIVATE
    WIN32 _WINDOWS _MBCS NOMINMAX
    SOURCE_ROOT="${CMAKE_SOURCE_DIR}"
)

target_compile_options(HudAnimCameoTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(HudAnimCameoTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hudanimcameo COMMAND HudAnimCameoTest)
