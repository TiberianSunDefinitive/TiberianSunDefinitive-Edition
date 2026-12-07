add_executable(SpeechPrepTest
    "${CMAKE_CURRENT_SOURCE_DIR}/speechpreptest.cpp"
)

target_compile_features(SpeechPrepTest PRIVATE cxx_std_20)

target_include_directories(SpeechPrepTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(SpeechPrepTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(SpeechPrepTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(SpeechPrepTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME speechprep COMMAND SpeechPrepTest)
