add_executable(SpeechDefeatTest
    "${CMAKE_CURRENT_SOURCE_DIR}/speechdefeattest.cpp"
)

target_compile_features(SpeechDefeatTest PRIVATE cxx_std_20)

target_include_directories(SpeechDefeatTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SpeechDefeatTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME speechdefeat COMMAND SpeechDefeatTest)
