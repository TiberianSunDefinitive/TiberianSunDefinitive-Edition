add_executable(HudUnitStatusTest
    "${CMAKE_CURRENT_SOURCE_DIR}/hudunitstatustest.cpp"
)

target_compile_features(HudUnitStatusTest PRIVATE cxx_std_20)

target_include_directories(HudUnitStatusTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(HudUnitStatusTest PRIVATE
    WIN32 _WINDOWS _MBCS NOMINMAX
    SOURCE_ROOT="${CMAKE_SOURCE_DIR}"
)

target_compile_options(HudUnitStatusTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(HudUnitStatusTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hudunitstatus COMMAND HudUnitStatusTest)
