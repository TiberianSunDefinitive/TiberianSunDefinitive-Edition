# WebVTT caption reader contract test
add_executable(CaptionVtt
    "${CMAKE_CURRENT_SOURCE_DIR}/captionvtttest.cpp"
    "${CMAKE_SOURCE_DIR}/code/captionvtt.cpp"
)

target_compile_features(CaptionVtt PRIVATE cxx_std_20)

target_include_directories(CaptionVtt PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(CaptionVtt PRIVATE WIN32 _WINDOWS _MBCS)

target_compile_options(CaptionVtt PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(CaptionVtt PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME captionvtt COMMAND CaptionVtt)
