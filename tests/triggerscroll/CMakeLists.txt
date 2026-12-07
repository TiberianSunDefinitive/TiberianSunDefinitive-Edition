add_executable(TriggerScrollTest
    "${CMAKE_CURRENT_SOURCE_DIR}/triggerscrolltest.cpp"
)

target_compile_features(TriggerScrollTest PRIVATE cxx_std_20)

target_include_directories(TriggerScrollTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(TriggerScrollTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(TriggerScrollTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(TriggerScrollTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME triggerscroll COMMAND TriggerScrollTest)
