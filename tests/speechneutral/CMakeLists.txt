add_executable(SpeechNeutralTest
    "${CMAKE_CURRENT_SOURCE_DIR}/speechneutraltest.cpp"
)

target_compile_features(SpeechNeutralTest PRIVATE cxx_std_20)

target_include_directories(SpeechNeutralTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SpeechNeutralTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME speechneutral COMMAND SpeechNeutralTest)
